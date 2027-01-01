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

#include "history.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "eval.h"
#include "move.h"
#include "util.h"

CorrectionHistory Correction;

void UpdateHistories(SearchStack* ss,
                     ThreadData* thread,
                     Move bestMove,
                     Depth depth,
                     Move quiets[],
                     int nQ,
                     Move captures[],
                     int nC) {
  Board* board = &thread->board;
  Color stm    = board->stm;

  int16_t inc = HistoryBonus(depth);

  if (!IsCap(bestMove)) {
    if (PromoPT(bestMove) != QUEEN) {
      AddKillerMove(ss, bestMove);

      if ((ss - 1)->move)
        AddCounterMove(thread, bestMove, (ss - 1)->move);
    }

    // Only increase the best move history when it
    // wasn't trivial. This idea was first thought of
    // by Alayan in Ethereal
    if (nQ > 1 || depth > HIST_UPDATE_DEPTH) {
      AddHistoryHeuristic(&HH(thread, stm, bestMove, board->threatened), inc);
      UpdateCH(ss, bestMove, inc);
    }
  } else {
    Piece piece        = Moving(bestMove);
    Square to          = To(bestMove);
    int defended       = !GetBit(board->threatened, to);
    PieceType captured = IsEP(bestMove) ? PAWN : TypeOf(board->squares[to]);

    AddHistoryHeuristic(&TH(thread, piece, to, defended, captured), inc);
    if (MO2_CAP_REPLY && (ss - 1)->move)
      AddHistoryHeuristic(CaptureReply(ss, thread, bestMove), inc);
  }

  // Update quiets
  if (!IsCap(bestMove)) {
    const int malus = Min(0, -inc + HIST_MALUS_SCALE * (nQ - 1));

    for (int i = 0; i < nQ; i++) {
      Move m = quiets[i];
      if (m == bestMove)
        continue;

      AddHistoryHeuristic(&HH(thread, stm, m, board->threatened), malus);
      UpdateCH(ss, m, malus);
    }
  }

  // Update captures
  for (int i = 0; i < nC; i++) {
    Move m = captures[i];
    if (m == bestMove)
      continue;

    Piece piece        = Moving(m);
    Square to          = To(m);
    int defended       = !GetBit(board->threatened, to);
    PieceType captured = IsEP(m) ? PAWN : TypeOf(board->squares[to]);

    AddHistoryHeuristic(&TH(thread, piece, to, defended, captured), -inc);
    if (MO2_CAP_REPLY && (ss - 1)->move)
      AddHistoryHeuristic(CaptureReply(ss, thread, m), -inc);
  }
}

// The quiet move that led to this node learns how it changed the mover's static eval. The median quiet
// lowers it by about 80, so that is the neutral point. The entry is the one the parent reads: its threats.
void UpdateEvalDiff(SearchStack* ss, ThreadData* thread) {
  const Board* board = &thread->board;
  const Move move    = (ss - 1)->move;

  if (!move || IsCap(move) || IsPromo(move) || (ss - 1)->staticEval == EVAL_UNKNOWN)
    return;

  const BitBoard threatened = board->history[board->histPly - 1].threatened;
  const int diff            = -(ss->staticEval + (ss - 1)->staticEval);
  AddHistoryHeuristic(&HH(thread, board->xstm, move, threatened), MO2_EVAL_DIFF * Max(-600, Min(600, 6 * (diff + 80))));
}

// The quiet move that led to this node learns how it changed the mover's static eval, in a small table of its own
// by piece, square and threats. The median quiet lowers the eval by 90, so that is the neutral point.
void UpdatePieceEval(SearchStack* ss, ThreadData* thread) {
  const Board* board = &thread->board;
  const Move move    = (ss - 1)->move;

  if (!move || IsCap(move) || IsPromo(move) || (ss - 1)->staticEval == EVAL_UNKNOWN)
    return;

  const BitBoard threatened = board->history[board->histPly - 1].threatened;
  const int diff            = -(ss->staticEval + (ss - 1)->staticEval);
  AddHistoryHeuristic(&PEH(thread, move, threatened), Max(-1200, Min(1200, 12 * (diff + 90))));
}

void UpdateCorrection(Score raw, Score real, Depth depth, Board* board) {
  const int16_t correction = Min(CORR_MAX, Max(-CORR_MAX, CORR_UPDATE * (real - raw) * depth));
  int16_t* pawnCorrection  = &Correction.pawn[board->pawnZobrist & CORRECTION_MASK];
  AddHistoryHeuristic(pawnCorrection, correction);

  int16_t* whiteCorrection = &Correction.nonPawn[WHITE][board->nonPawnZobrist[WHITE] & CORRECTION_MASK];
  AddHistoryHeuristic(whiteCorrection, correction);
  int16_t* blackCorrection = &Correction.nonPawn[BLACK][board->nonPawnZobrist[BLACK] & CORRECTION_MASK];
  AddHistoryHeuristic(blackCorrection, correction);

  if (MO2_CORR_PIECES) {
    AddHistoryHeuristic(PiecesCorrection(board, 0), correction);
    AddHistoryHeuristic(PiecesCorrection(board, 1), correction);
  }
}

// The quiet move that led to this node learns how it changed the mover's static eval under the pawn structure it
// was played in. The median quiet lowers the eval by about 80, so that is the neutral point.
void UpdatePawnEval(SearchStack* ss, ThreadData* thread) {
  const Board* board = &thread->board;
  const Move move    = (ss - 1)->move;

  if (!move || IsCap(move) || IsPromo(move) || (ss - 1)->staticEval == EVAL_UNKNOWN)
    return;

  const Key pawns = board->history[board->histPly - 1].pawnZobrist;
  const int diff  = -(ss->staticEval + (ss - 1)->staticEval);
  AddHistoryHeuristic(&PAH(thread, pawns, move), Max(-1200, Min(1200, 12 * (diff + 80))));
}

void UpdateContCorrection(Score raw, Score real, Depth depth, SearchStack* ss) {
  if (!(ss - 1)->move)
    return;

  const int16_t correction = Min(CONT_CORR_MAX, Max(-CONT_CORR_MAX, CONT_CORR_UPDATE * (real - raw) * depth));
  const Piece moving       = Moving((ss - 1)->move);
  const Square to          = To((ss - 1)->move);

  if ((ss - 2)->move)
    AddHistoryHeuristic(&(*(ss - 2)->cont)[moving][to], correction);

  if ((ss - 3)->move)
    AddHistoryHeuristic(&(*(ss - 3)->cont)[moving][to], correction);

  for (int i = 0; MO2_CORR_CONT46 && i < 2; i++)
    if ((ss - 4 - 2 * i)->move)
      AddHistoryHeuristic(&CORR_CONT46((ss - 1)->move, (ss - 4 - 2 * i)->move, i), correction);
}

// The quiet reply that led to this node learns how it changed the mover's static eval, by the move it
// answered. The median quiet lowers the eval by about 80, so that is the neutral point.
void UpdateEvalContinuation(SearchStack* ss, ThreadData* thread) {
  const Move reply = (ss - 1)->move;

  if (!reply || !(ss - 2)->move || IsCap(reply) || IsPromo(reply) || (ss - 1)->staticEval == EVAL_UNKNOWN)
    return;

  const int diff = -(ss->staticEval + (ss - 1)->staticEval);
  AddHistoryHeuristic(&ECH(thread, (ss - 2)->move, reply), Max(-1200, Min(1200, 12 * (diff + 80))));
}

// As above, in the continuation histories themselves: of the move it answered and of the mover's own move before that.
// MO4_EVAL_REPLY writes the first only.
void UpdateEvalFollow(SearchStack* ss) {
  const Move move = (ss - 1)->move;

  if (!move || IsCap(move) || IsPromo(move) || (ss - 1)->staticEval == EVAL_UNKNOWN)
    return;

  const int diff  = -(ss->staticEval + (ss - 1)->staticEval);
  const int bonus = (MO3_EVAL_FOLLOW + MO4_EVAL_REPLY) * Max(-600, Min(600, 6 * (diff + 80)));
  for (int i = 2; i <= (MO3_EVAL_FOLLOW ? 3 : 2); i++)
    if ((ss - i)->move)
      AddHistoryHeuristic(&(*(ss - i)->ch)[Moving(move)][To(move)], bonus);
}

// Zero this thread's slice of the shared tables
void CorrectionClearPart(int idx, int count) {
  const uint64_t begin = idx * CORRECTION_SIZE / count;
  const uint64_t end   = (idx + 1) * CORRECTION_SIZE / count;
  const uint64_t bytes = (end - begin) * sizeof(int16_t);

  if (!idx)
    memset(Correction.cont46, 0, sizeof(Correction.cont46));

  memset(Correction.pawn + begin, 0, bytes);
  memset(Correction.nonPawn[WHITE] + begin, 0, bytes);
  memset(Correction.nonPawn[BLACK] + begin, 0, bytes);
  memset(Correction.pieces[0] + begin, 0, bytes);
  memset(Correction.pieces[1] + begin, 0, bytes);
}
