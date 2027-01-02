// Berserk is a UCI compliant chess engine written in C
// Copyright (C) 2026 Jay Honnold

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include "movepick.h"

#include <limits.h>
#include <stdio.h>

#include "attacks.h"
#include "bits.h"
#include "board.h"
#include "eval.h"
#include "history.h"
#include "move.h"
#include "movegen.h"
#include "see.h"
#include "transposition.h"
#include "tune.h"
#include "types.h"
#include "zobrist.h"

// A capture of the piece that just made a quiet move: ordered 600 ahead of its score
INLINE int LastMoverBonus(MovePicker* picker, Move move) {
  const Move prev = (picker->ss - 1)->move;
  return 600 * (prev && !IsCap(prev) && To(prev) == To(move));
}

INLINE Move Best(ScoredMove* current, ScoredMove* end) {
  ScoredMove* orig = current;
  ScoredMove* max  = current;

  while (++current < end)
    if (current->score > max->score)
      max = current;

  ScoredMove temp = *orig;
  *orig           = *max;
  *max            = temp;

  return orig->move;
}

// From depth 4: whether the TT entry of the position after the move says that it does not beat alpha, from a search at
// most 3 plies shallower than the one it would get now
static Bool Refuted(MovePicker* picker, Board* board, Move move) {
  if (picker->depth < 4 || !move)
    return 0;

  Bool hit, pv = 0;
  Move reply;
  Score score, eval;
  Depth depth;
  HashBound bound;
  TTProbe(KeyAfter(board, move), picker->ss->ply + 1, &hit, &reply, &score, &eval, &depth, &bound, &pv);

  return hit && score != UNKNOWN && (bound & BOUND_LOWER) && -score <= picker->alpha && depth >= picker->depth - 4;
}

// A killer or counter that loses material here gets no stage of its own: it is played among the other quiets
INLINE void DropLosing(Board* board, Move* special) {
  if (GetBit(board->threatened, To(*special)) && IsPseudoLegal(*special, board) && !SEE(board, *special, 0))
    *special = NULL_MOVE;
}

// Once quiets are skipped: the next one left that gives direct check from a square where it is not lost
static Move NextSafeCheck(MovePicker* picker, Board* board) {
  const Square king     = LSB(PieceBB(board, KING, board->xstm));
  const BitBoard diag   = GetBishopAttacks(king, OccBB(board, BOTH));
  const BitBoard line   = GetRookAttacks(king, OccBB(board, BOTH));
  const BitBoard from[] = {GetPawnAttacks(king, board->xstm), GetKnightAttacks(king), diag, line, diag | line, 0};

  while (picker->current != picker->end) {
    const Move move = (picker->current++)->move;

    if (GetBit(from[TypeOf(Moving(move))], To(move)) && move != picker->hashMove && move != picker->killer1 &&
        move != picker->killer2 && move != picker->counter && SEE(board, move, 0))
      return move;
  }

  return NULL_MOVE;
}

// The squares from which a pawn, knight, bishop or rook of the side to move attacks a piece worth more than itself
static void ThreatSquares(Board* board, BitBoard from[4]) {
  const Color xstm   = board->xstm;
  const BitBoard occ = OccBB(board, BOTH);
  BitBoard queens    = PieceBB(board, QUEEN, xstm);
  BitBoard majors    = queens | PieceBB(board, ROOK, xstm);
  BitBoard pieces    = majors | PieceBB(board, KNIGHT, xstm) | PieceBB(board, BISHOP, xstm);

  from[PAWN] = ShiftPawnCapE(pieces, xstm) | ShiftPawnCapW(pieces, xstm);

  while (majors) {
    const Square sq = PopLSB(&majors);
    from[KNIGHT] |= GetKnightAttacks(sq);
    from[BISHOP] |= GetBishopAttacks(sq, occ);
  }

  while (queens)
    from[ROOK] |= GetRookAttacks(PopLSB(&queens), occ);
}

INLINE BitBoard Step(BitBoard bb, const int step) {
  return step > 0 ? bb << step : bb >> -step;
}

// The squares that the rays in one direction from all the pieces reach, with the first occupied square of each.
// reachable leaves out the file on which a ray that wraps around the board would arrive
INLINE BitBoard Rays(BitBoard pieces, BitBoard empty, const int step, const BitBoard reachable) {
  empty &= reachable;
  pieces |= empty & Step(pieces, step);
  empty &= Step(empty, step);
  pieces |= empty & Step(pieces, 2 * step);
  empty &= Step(empty, 2 * step);
  pieces |= empty & Step(pieces, 4 * step);

  return reachable & Step(pieces, step);
}

// The squares from which each piece type attacks an undefended piece or pawn, or the piece that just made a quiet move.
// Found for all of them at once, as there are often six or more
static void LesserThreatSquares(Board* board, Move prev, BitBoard from[6]) {
  const Color xstm     = board->xstm;
  const BitBoard empty = ~OccBB(board, BOTH);
  BitBoard targets     = OccBB(board, xstm) & ~board->threatened;

  if (prev && !IsCap(prev))
    SetBit(targets, To(prev));
  targets &= ~PieceBB(board, KING, xstm);

  const BitBoard beside = ShiftE(targets) | ShiftW(targets);
  const BitBoard two    = ShiftE(ShiftE(targets)) | ShiftW(ShiftW(targets));
  const BitBoard row    = targets | beside;

  from[PAWN]   = ShiftPawnCapE(targets, xstm) | ShiftPawnCapW(targets, xstm);
  from[KNIGHT] = ShiftN(ShiftN(beside) | two) | ShiftS(ShiftS(beside) | two);
  from[BISHOP] = Rays(targets, empty, N + E, ~A_FILE) | Rays(targets, empty, S + E, ~A_FILE) |
                 Rays(targets, empty, N + W, ~H_FILE) | Rays(targets, empty, S + W, ~H_FILE);
  from[ROOK] = Rays(targets, empty, N, ALL) | Rays(targets, empty, S, ALL) | Rays(targets, empty, E, ~A_FILE) |
               Rays(targets, empty, W, ~H_FILE);
  from[QUEEN] = from[BISHOP] | from[ROOK];
  from[KING]  = beside | ShiftN(row) | ShiftS(row);
}

// Ordering term from the TT entry of the position after a quiet move. One that already beats alpha goes first and one
// that failed from about the same depth goes late. Otherwise the child's static eval says what the move did to ours:
// 140 per point, and less for having an entry, as most moves with one were tried before and failed.
static int ChildTTScore(MovePicker* picker, Board* board, Move move) {
  TTEntry* const tt = TTPeek(KeyAfter(board, move));
  if (!tt)
    return 0;

  const Score score     = TTScore(tt, picker->ss->ply + 1);
  const Score eval      = TTEval(tt);
  const Depth depth     = TTDepth(tt);
  const HashBound bound = TTBound(tt);

  const Score staticEval = picker->ss->staticEval;
  int order              = 0;
  if (score != UNKNOWN && (bound & BOUND_UPPER) && -score > picker->alpha)
    return 100000;
  if (score != UNKNOWN && (bound & BOUND_LOWER) && -score <= picker->alpha && depth >= picker->depth - 3)
    order -= 40000;
  if (eval != EVAL_UNKNOWN && staticEval != EVAL_UNKNOWN)
    order += 140 * Max(-250, Min(250, 80 - eval - staticEval)) - 15000;

  return order;
}

// Whether the TT entry of the position after the move says that it already beats alpha, from whatever depth
INLINE Bool ChildBeatsAlpha(MovePicker* picker, Board* board, Move move) {
  TTEntry* const tt = TTPeek(KeyAfter(board, move));

  return tt && (TTBound(tt) & BOUND_UPPER) && tt->score != UNKNOWN && -TTScore(tt, picker->ss->ply + 1) > picker->alpha;
}

INLINE void ScoreMoves(MovePicker* picker, Board* board, const int type) {
  ScoredMove* current = picker->current;
  ThreadData* thread  = picker->thread;
  SearchStack* ss     = picker->ss;

  const BitBoard pawnThreats  = board->threatenedBy[PAWN];
  const BitBoard minorThreats = pawnThreats | board->threatenedBy[KNIGHT] | board->threatenedBy[BISHOP];
  const BitBoard rookThreats  = minorThreats | board->threatenedBy[ROOK];
  const BitBoard threats[3]   = {pawnThreats, minorThreats, rookThreats};

  BitBoard newThreats[4] = {0};
  if (MO2_NEW_THREAT && type == ST_QUIET)
    ThreatSquares(board, newThreats);

  const Bool lesserThreats = MO5_LESSER_THREAT && type == ST_QUIET && picker->depth >= 4;
  BitBoard lesserThreat[6] = {0};
  if (lesserThreats)
    LesserThreatSquares(board, (ss - 1)->move, lesserThreat);

  // MO4_CHILD_DEEP is the lowest depth that looks at the children's entries
  // MO4_CHILD_CUT: only at PV and expected cut nodes, where the order decides how soon the node ends
  const Bool childTT  = type == ST_QUIET && ((MO3_CHILD_TT && picker->depth >= 4) ||
                                            (MO4_CHILD_DEEP > 0 && picker->depth >= MO4_CHILD_DEEP) ||
                                            (MO4_CHILD_CUT && picker->depth >= 4 && picker->cutOrPV));
  const Bool childWin = MO4_CHILD_WIN && !childTT && type == ST_QUIET && picker->depth >= 4;
  for (ScoredMove* m = current; (childTT || childWin) && m < picker->end; m++)
    TTPrefetch(KeyAfter(board, m->move));

  while (current < picker->end) {
    const Move move          = current->move;
    const Square from        = From(move);
    const Square to          = To(move);
    const Piece pc           = Moving(move);
    const PieceType pt       = TypeOf(pc);
    const PieceType captured = IsEP(move) ? PAWN : TypeOf(board->squares[to]);

    if (type == ST_QUIET || type == ST_EVASION_QT) {
      current->score = ((int) HH(thread, board->stm, move, board->threatened) * MO_HH + //
                        (int) (*(ss - 1)->ch)[pc][to] * MO_CH1 +                        //
                        (int) (*(ss - 2)->ch)[pc][to] * MO_CH2 +                        //
                        (MO2_EVAL_CONT ? 20 * ECH(thread, (ss - 1)->move, move) : 0) +  //
                        (int) (*(ss - 4)->ch)[pc][to] * MO_CH4 +                        //
                        (int) (*(ss - 6)->ch)[pc][to] * MO_CH6) /
                       16;

      if (childTT)
        current->score += ChildTTScore(picker, board, move);
      if (childWin && ChildBeatsAlpha(picker, board, move))
        current->score += 100000;

      // a safe move that starts to attack a more valuable piece
      if (MO2_NEW_THREAT && pt < QUEEN && GetBit(newThreats[pt], to) && !GetBit(newThreats[pt], from) &&
          (!GetBit(board->threatened, to) || SEE(board, move, 0)))
        current->score += 20000;

      // a safe move that starts to attack something undefended or the piece that just moved. It is not safe where a
      // lesser piece attacks, which spares nearly half of the SEE calls
      else if (lesserThreats && GetBit(lesserThreat[pt], to) && !GetBit(lesserThreat[pt], from) &&
               (!GetBit(board->threatened, to) ||
                ((pt == PAWN || !GetBit(threats[Max(0, Min(pt, QUEEN) - BISHOP)], to)) && SEE(board, move, 0))))
        current->score += 4000;

      // MO4_EVAL_ORDER uses it for the order only, not for reductions and pruning
      if (MO3_EVAL_PIECE || MO4_EVAL_ORDER)
        current->score += 28 * PEH(thread, move, board->threatened) / 16;

      if (pt != PAWN && pt != KING) {
        const BitBoard danger = threats[Max(0, pt - BISHOP)];

        if (GetBit(danger, from))
          current->score += MO_THREAT_FROM;
        if (GetBit(danger, to))
          current->score -= MO_THREAT_TO;
      }

      if (MO3_EVAL_PAWN)
        current->score += 34 * PAH(thread, board->pawnZobrist, move) / 16;

      // moves that lose material on a square the threat terms above accept (pawns, equal and king attackers)
      if (MO2_SEE_LOSS && type == ST_QUIET && GetBit(board->threatened, to) &&
          (pt == PAWN || pt == KING || !GetBit(threats[Max(0, pt - BISHOP)], to)) && !SEE(board, move, 0))
        current->score -= 30000;
    } else if (type == ST_CAPTURE)
      current->score = MO_CAPHIST *
                         (MO2_CAP_REPLY && picker->phase == GEN_NOISY_MOVES ? GetCaptureReplyHistory(ss, thread, move) :
                                                                              GetCaptureHistory(picker->thread, move)) /
                         256 +
                       SEE_VALUE[TypeOf(board->squares[To(move)])];

    else if (type == ST_EVASION_CAP)
      current->score = 1e7 + SEE_VALUE[captured];

    else if (type == ST_MVV)
      current->score = SEE_VALUE[captured] + 2000 * IsPromo(move);

    if (MO2_LAST_MOVER && type == ST_CAPTURE && picker->phase == GEN_NOISY_MOVES)
      current->score += LastMoverBonus(picker, move);

    current++;
  }
}

Move NextMove(MovePicker* picker, Board* board, Bool skipQuiets) {
  switch (picker->phase) {
    case HASH_MOVE:
      picker->phase = GEN_NOISY_MOVES;
      if (IsPseudoLegal(picker->hashMove, board))
        return picker->hashMove;
      // fallthrough
    case GEN_NOISY_MOVES:
      picker->current = picker->endBad = picker->moves;
      picker->end                      = AddNoisyMoves(picker->current, board);

      ScoreMoves(picker, board, ST_CAPTURE);

      picker->phase = PLAY_GOOD_NOISY;
      // fallthrough
    case PLAY_GOOD_NOISY:
      while (picker->current != picker->end) {
        Move move = Best(picker->current, picker->end);
        int score = picker->current->score;
        picker->current++;

        // the bonus is for the order only, what counts as a good capture stays the same
        if (MO2_LAST_MOVER)
          score -= LastMoverBonus(picker, move);

        if (move == picker->hashMove)
          continue;

        // a refuted capture waits with the bad ones
        else if (!(MO3_CHILD_REFUTED && Refuted(picker, board, move)) &&
                 SEE(board, move, -score * MO_GOOD_CAPTURE / 64)) {
          if (!MO2_LATE_CAPTURE || score <= 0 || SEE(board, move, 0))
            return move;

          // it loses material and only its history makes it good: marked to wait for the killers and the counter
          (picker->current - 1)->score = INT_MAX;
        }

        *picker->endBad++ = *(picker->current - 1);
      }

      picker->phase = PLAY_KILLER_1;
      // fallthrough
    case PLAY_KILLER_1:
      picker->phase = PLAY_KILLER_2;
      // refuted killers and counters lose their place and are played among the other quiets
      if (MO3_CHILD_REFUTED && Refuted(picker, board, picker->killer1))
        picker->killer1 = NULL_MOVE;
      if (MO3_SPECIAL_SEE && !skipQuiets)
        DropLosing(board, &picker->killer1);
      if (!skipQuiets && picker->killer1 != picker->hashMove && IsPseudoLegal(picker->killer1, board))
        return picker->killer1;
      // fallthrough
    case PLAY_KILLER_2:
      picker->phase = PLAY_COUNTER;
      if (MO3_CHILD_REFUTED && Refuted(picker, board, picker->killer2))
        picker->killer2 = NULL_MOVE;
      if (MO3_SPECIAL_SEE && !skipQuiets)
        DropLosing(board, &picker->killer2);
      if (!skipQuiets && picker->killer2 != picker->hashMove && IsPseudoLegal(picker->killer2, board))
        return picker->killer2;
      // fallthrough
    case PLAY_COUNTER:
      picker->phase = GEN_QUIET_MOVES;
      if (MO3_CHILD_REFUTED && Refuted(picker, board, picker->counter))
        picker->counter = NULL_MOVE;
      if (MO3_SPECIAL_SEE && !skipQuiets)
        DropLosing(board, &picker->counter);
      if (!skipQuiets && picker->counter != picker->hashMove && picker->counter != picker->killer1 &&
          picker->counter != picker->killer2 && IsPseudoLegal(picker->counter, board))
        return picker->counter;
      // fallthrough
    case GEN_QUIET_MOVES:
      // the marked captures; the hash move in their place makes the bad noisy phase skip them
      for (ScoredMove* late = picker->moves; MO2_LATE_CAPTURE && late != picker->endBad; late++)
        if (late->score == INT_MAX) {
          const Move move = late->move;
          *late           = (ScoredMove) {.score = 0, .move = picker->hashMove};
          return move;
        }

      if (!skipQuiets) {
        picker->current = picker->endBad;
        picker->end     = AddQuietMoves(picker->current, board);

        ScoreMoves(picker, board, ST_QUIET);
      } else if (MP_SAFE_CHECKS && !board->checkers) {
        picker->current = picker->endBad;
        picker->end     = AddQuietCheckMoves(picker->current, board);
      }

      picker->phase = PLAY_QUIETS;
      // fallthrough
    case PLAY_QUIETS:
      while (picker->current != picker->end && !skipQuiets) {
        Move move = Best(picker->current++, picker->end);

        if (move != picker->hashMove && //
            move != picker->killer1 &&  //
            move != picker->killer2 &&  //
            move != picker->counter)
          return move;
      }

      if (MP_SAFE_CHECKS && skipQuiets && !board->checkers) {
        const Move move = NextSafeCheck(picker, board);
        if (move)
          return move;
      }

      picker->current = picker->moves;
      picker->end     = picker->endBad;

      picker->phase = PLAY_BAD_NOISY;
      // fallthrough
    case PLAY_BAD_NOISY:
      while (picker->current != picker->end) {
        Move move = (picker->current++)->move;

        if (move != picker->hashMove)
          return move;
      }

      picker->phase = NO_MORE_MOVES;
      return NULL_MOVE;

    // Probcut MP Steps
    case PC_GEN_NOISY_MOVES:
      picker->current = picker->endBad = picker->moves;
      picker->end                      = AddNoisyMoves(picker->current, board);

      ScoreMoves(picker, board, ST_MVV);

      picker->phase = PC_PLAY_GOOD_NOISY;
      // fallthrough
    case PC_PLAY_GOOD_NOISY:
      while (picker->current != picker->end) {
        Move move = Best(picker->current++, picker->end);

        if (SEE(board, move, picker->seeCutoff))
          return move;
      }

      picker->phase = NO_MORE_MOVES;
      return NULL_MOVE;

    // QSearch MP Steps
    case QS_GEN_NOISY_MOVES:
      picker->current = picker->moves;
      picker->end     = AddNoisyMoves(picker->current, board);

      ScoreMoves(picker, board, ST_CAPTURE);

      picker->phase = QS_PLAY_NOISY_MOVES;
      // fallthrough
    case QS_PLAY_NOISY_MOVES:
      if (picker->current != picker->end)
        return Best(picker->current++, picker->end);

      if (!picker->genChecks) {
        picker->phase = NO_MORE_MOVES;
        return NULL_MOVE;
      }

      picker->phase = QS_GEN_QUIET_CHECKS;

      // fallthrough
    case QS_GEN_QUIET_CHECKS:
      picker->current = picker->moves;
      picker->end     = AddQuietCheckMoves(picker->current, board);

      picker->phase = QS_PLAY_QUIET_CHECKS;

      // fallthrough
    case QS_PLAY_QUIET_CHECKS:
      if (picker->current != picker->end)
        return (picker->current++)->move;

      picker->phase = NO_MORE_MOVES;
      return NULL_MOVE;

    // QSearch Evasion Steps
    case QS_EVASION_HASH_MOVE:
      picker->phase = QS_EVASION_GEN_NOISY;
      if (IsPseudoLegal(picker->hashMove, board))
        return picker->hashMove;
      // fallthrough
    case QS_EVASION_GEN_NOISY:
      picker->current = picker->moves;
      picker->end     = AddNoisyMoves(picker->current, board);

      ScoreMoves(picker, board, ST_EVASION_CAP);

      picker->phase = QS_EVASION_PLAY_NOISY;

      // fallthrough
    case QS_EVASION_PLAY_NOISY:
      while (picker->current != picker->end) {
        Move move = Best(picker->current++, picker->end);

        if (move != picker->hashMove)
          return move;
      }

      picker->phase = QS_EVASION_GEN_QUIET;

      // fallthrough
    case QS_EVASION_GEN_QUIET:
      if (!skipQuiets) {
        picker->current = picker->moves;
        picker->end     = AddQuietMoves(picker->current, board);

        ScoreMoves(picker, board, ST_EVASION_QT);
      }

      picker->phase = QS_EVASION_PLAY_QUIET;

      // fallthrough
    case QS_EVASION_PLAY_QUIET:
      while (picker->current != picker->end && !skipQuiets) {
        Move move = Best(picker->current++, picker->end);

        if (move != picker->hashMove)
          return move;
      }

      picker->phase = NO_MORE_MOVES;
      return NULL_MOVE;

    case PERFT_MOVES:
      if (picker->current != picker->end)
        return (picker->current++)->move;

      picker->phase = NO_MORE_MOVES;
      return NULL_MOVE;

    case ROOT_MOVES:
      while (picker->current != picker->end) {
        Move move = Best(picker->current++, picker->end);

        if (!skipQuiets || IsCap(move) || PromoPT(move) == QUEEN)
          return move;
      }

      picker->phase = NO_MORE_MOVES;
      return NULL_MOVE;
    default: return NULL_MOVE;
  }
}
