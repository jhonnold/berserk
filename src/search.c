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

#include "search.h"

#include <inttypes.h>
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "attacks.h"
#include "board.h"
#include "eval.h"
#include "history.h"
#include "move.h"
#include "movegen.h"
#include "movepick.h"
#include "nn/accumulator.h"
#include "options.h"
#include "pyrrhic/tbprobe.h"
#include "see.h"
#include "tb.h"
#include "thread.h"
#include "transposition.h"
#include "tune.h"
#include "types.h"
#include "uci.h"
#include "util.h"
#include "zobrist.h"

// arrays to store these pruning cutoffs at specific depths
SearchParams Limits;

static int LMR[2][MAX_SEARCH_PLY][64]; // [noisy][depth][moves]
static int LMP[2][MAX_SEARCH_PLY];
static int STATIC_PRUNE[2][MAX_SEARCH_PLY];

static Score Negamax(Score alpha, Score beta, Depth depth, Bool cutnode, ThreadData* thread, PV* pv, SearchStack* ss);
static Score Quiesce(Score alpha, Score beta, Depth depth, ThreadData* thread, SearchStack* ss);
static void SortRootMoves(ThreadData* thread, int offset);
static Bool ValidRootMove(ThreadData* thread, Move move);

void ResetLimits(void) {
  memset(&Limits, 0, sizeof(Limits));

  Limits.start   = GetTimeMS();
  Limits.max     = INT_MAX;
  Limits.depth   = MAX_SEARCH_PLY - 1;
  Limits.multiPV = 1;
  Limits.hitrate = 1000;
}

void InitPruningAndReductionTables(void) {
  for (Depth depth = 1; depth < MAX_SEARCH_PLY; depth++)
    for (int moves = 1; moves < 64; moves++) {
      LMR[0][depth][moves] = (log(depth) * log(moves) / LMR_DIV + LMR_BASE) * 1024; // in 1/1024 plies
      LMR[1][depth][moves] = (log(depth) * log(moves) / LMR_DIV_NOISY + LMR_BASE_NOISY) * 1024;
    }

  for (int noisy = 0; noisy < 2; noisy++)
    LMR[noisy][0][0] = LMR[noisy][0][1] = LMR[noisy][1][0] = 0;

  for (Depth depth = 0; depth < MAX_SEARCH_PLY; depth++) {
    // LMP has both a improving (more strict) and non-improving evalution
    // parameter for lmp. If the evaluation is getting better we want to check
    // more
    LMP[0][depth] = LMP_BASE + LMP_SCALE * depth * depth;
    LMP[1][depth] = LMP_IMP_BASE + LMP_IMP_SCALE * depth * depth;

    STATIC_PRUNE[0][depth] = -SEE_QUIET * depth * depth; // quiet move cutoff
    STATIC_PRUNE[1][depth] = -SEE_NOISY * depth;         // capture cutoff
  }
}

// Milliseconds spent on this move, on a clock of searched nodes when NodeTime is set
INLINE long Elapsed(void) {
#ifdef SPSA
  if (NODE_TIME)
    return NodesSearched() / NODE_TIME;
#endif
  return GetTimeMS() - Limits.start;
}

INLINE Bool CheckLimits(ThreadData* thread) {
  if (--thread->calls > 0)
    return 0;
  thread->calls = Limits.hitrate;

  if (Threads.ponder)
    return 0;

  long elapsed = Elapsed();
  if ((Limits.timeset && elapsed >= Limits.max) || //
      (Limits.nodes && NodesSearched() >= Limits.nodes)) {
    Threads.stop = 1;
    return 1;
  }

  return 0;
}

// Whole plies from a reduction kept in 1/1024 plies, rounding down (also for negatives)
INLINE int ReductionPlies(int r) {
  return r >> 10;
}

INLINE Score AdjustEvalOnFMR(Board* board, Score eval) {
  return (EVAL_FMR_DIV - board->fmr) * eval / EVAL_FMR_DIV;
}

INLINE int ThreadValue(ThreadData* thread, const Score worstScore) {
  return (thread->rootMoves[0].score - worstScore) * thread->depth;
}

// Static eval of a node not in check. Sets *rawEval to the uncorrected eval (what the TT keeps) and
// ss->staticEval to the corrected one, and returns the eval search prunes with: scaled toward 0 by the
// fifty move counter and, on a TT hit, replaced by a TT score whose bound says it is tighter. Without a
// TT hit the fresh eval is stored in the TT entry.
INLINE Score StaticEval(ThreadData* thread,
                        SearchStack* ss,
                        TTEntry* tt,
                        Bool ttHit,
                        Score ttEval,
                        Score ttScore,
                        HashBound ttBound,
                        Bool ttPv,
                        Score* rawEval) {
  Board* board = &thread->board;

  *rawEval       = ttHit && ttEval != EVAL_UNKNOWN ? ttEval : Evaluate(board, thread);
  ss->staticEval = ClampEval(*rawEval + GetCorrectionScore(board, ss));
  if (MO2_EVAL_DIFF && !ttHit)
    UpdateEvalDiff(ss, thread);
  if ((MO3_EVAL_PIECE || MO4_EVAL_ORDER) && !ttHit)
    UpdatePieceEval(ss, thread);

  if (MO3_EVAL_PAWN && !ttHit)
    UpdatePawnEval(ss, thread);

  Score eval = AdjustEvalOnFMR(board, ss->staticEval);
  if (MO2_EVAL_CONT && !ttHit)
    UpdateEvalContinuation(ss, thread);
  if ((MO3_EVAL_FOLLOW || MO4_EVAL_REPLY) && !ttHit)
    UpdateEvalFollow(ss);

  if (!ttHit)
    TTPut(tt, board->zobrist, -1, UNKNOWN, BOUND_UNKNOWN, NULL_MOVE, ss->ply, *rawEval, ttPv);
  else if (ttScore != UNKNOWN && (ttBound & (ttScore > eval ? BOUND_LOWER : BOUND_UPPER)))
    eval = ttScore;

  return eval;
}

// Whether a quiet move starts to attack a piece worth more than the one moved and is not lost where it lands
static Bool NewThreat(Board* board, Move move) {
  const PieceType pt = TypeOf(Moving(move));
  const Square from = From(move), to = To(move);
  const BitBoard occ = OccBB(board, BOTH);

  if (pt >= QUEEN)
    return 0;

  BitBoard targets = PieceBB(board, QUEEN, board->xstm);
  if (pt < ROOK)
    targets |= PieceBB(board, ROOK, board->xstm);
  if (pt == PAWN)
    targets |= PieceBB(board, KNIGHT, board->xstm) | PieceBB(board, BISHOP, board->xstm);

  if (pt == PAWN)
    targets &= GetPawnAttacks(to, board->stm);
  else
    targets &= GetPieceAttacks(to, occ ^ Bit(from), pt) & ~GetPieceAttacks(from, occ, pt);

  return targets && (!GetBit(board->threatened, to) || SEE(board, move, 0));
}

// Record move on the search stack, count the node and play it
INLINE void PlayMove(ThreadData* thread, SearchStack* ss, Move move) {
  Board* board = &thread->board;

  TTPrefetch(KeyAfter(board, move));
  ss->move = move;
  ss->ch   = &thread->ch[IsCap(move)][Moving(move)][To(move)];
  ss->cont = &thread->contCorrection[Moving(move)][To(move)];
  IncRlx(thread->nodes);
  MakeMove(move, board);
}

// As PlayMove, with the null move's history pointing at the unused [0][WHITE_PAWN][A1] slots
INLINE void PlayNullMove(ThreadData* thread, SearchStack* ss) {
  Board* board = &thread->board;

  TTPrefetch(KeyAfter(board, NULL_MOVE));
  ss->move = NULL_MOVE;
  ss->ch   = &thread->ch[0][WHITE_PAWN][A1];
  ss->cont = &thread->contCorrection[WHITE_PAWN][A1];
  IncRlx(thread->nodes);
  MakeNullMove(board);
}

INLINE void InitRootMove(RootMove* rm, Move move) {
  rm->move = move;

  rm->previousScore = rm->score = rm->avgScore = -CHECKMATE;

  rm->pv.moves[0] = move;
  rm->pv.count    = 1;

  rm->nodes = 0;
}

static void SetupMainThread(Board* board) {
  ThreadData* mainThread = Threads.threads[0];
  mainThread->calls      = Limits.hitrate;
  mainThread->nodes      = 0;
  mainThread->tbhits     = 0;
  mainThread->nmpMinPly  = 0;

  memcpy(&mainThread->board, board, offsetof(Board, accumulators));

  if (Limits.searchMoves) {
    for (int i = 0; i < Limits.searchable.count; i++)
      InitRootMove(&mainThread->rootMoves[i], Limits.searchable.moves[i]);

    mainThread->numRootMoves = Limits.searchable.count;
  } else {
    SimpleMoveList ml[1];
    TBRootMoves(ml, board);

    if (!ml->count)
      RootMoves(ml, board);

    for (int i = 0; i < ml->count; i++)
      InitRootMove(&mainThread->rootMoves[i], ml->moves[i]);

    mainThread->numRootMoves = ml->count;
  }
}

static void SetupOtherThreads(Board* board) {
  ThreadData* mainThread = Threads.threads[0];

  for (int i = 1; i < Threads.count; i++) {
    ThreadData* thread = Threads.threads[i];
    thread->calls      = Limits.hitrate;
    thread->nodes      = 0;
    thread->tbhits     = 0;
    thread->nmpMinPly  = 0;

    for (int j = 0; j < mainThread->numRootMoves; j++)
      InitRootMove(&thread->rootMoves[j], mainThread->rootMoves[j].move);

    thread->numRootMoves = mainThread->numRootMoves;

    memcpy(&thread->board, board, offsetof(Board, accumulators));
  }
}

void StartSearch(Board* board, uint8_t ponder) {
  if (Threads.searching)
    ThreadWaitUntilSleep(Threads.threads[0]);

  Threads.stopOnPonderHit = 0;
  Threads.stop            = 0;
  Threads.ponder          = ponder;

  // Setup Threads
  SetupMainThread(board);
  SetupOtherThreads(board);

  Threads.searching = 1;
  ThreadWake(Threads.threads[0], THREAD_SEARCH);
}

void MainSearch(void) {
  ThreadData* mainThread = Threads.threads[0];
  Board* board           = &mainThread->board;

  TTUpdate();

  for (int i = 1; i < Threads.count; i++)
    ThreadWake(Threads.threads[i], THREAD_SEARCH);
  Search(mainThread);

  pthread_mutex_lock(&Threads.lock);
  if (!Threads.stop && (Threads.ponder || Limits.infinite)) {
    Threads.sleeping = 1;
    pthread_mutex_unlock(&Threads.lock);
    ThreadWait(mainThread, &Threads.stop);
  } else {
    pthread_mutex_unlock(&Threads.lock);
  }

  Threads.stop = 1;

  for (int i = 1; i < Threads.count; i++)
    ThreadWaitUntilSleep(Threads.threads[i]);

  int voteMap[64 * 64];
  Score worstScore = UNKNOWN;

  for (int i = 0; i < Threads.count; i++) {
    ThreadData* thread                         = Threads.threads[i];
    worstScore                                 = Min(worstScore, thread->rootMoves[0].score);
    voteMap[FromTo(thread->rootMoves[0].move)] = 0;
  }

  for (int i = 0; i < Threads.count; i++) {
    ThreadData* thread = Threads.threads[i];
    voteMap[FromTo(thread->rootMoves[0].move)] += ThreadValue(thread, worstScore);
  }

  ThreadData* bestThread = mainThread;
  Score bestScore        = bestThread->rootMoves[0].score;
  int bestVoteScore      = voteMap[FromTo(bestThread->rootMoves[0].move)];

  for (int i = 1; i < Threads.count; i++) {
    ThreadData* curr  = Threads.threads[i];
    Score currScore   = curr->rootMoves[0].score;
    int currVoteScore = voteMap[FromTo(curr->rootMoves[0].move)];

    // Always choose the fastest mate or longest avoidance of mate
    if (abs(bestScore) >= TB_WIN_BOUND) {
      if (currScore > bestScore)
        bestThread = curr, bestScore = currScore, bestVoteScore = currVoteScore;
    }

    // If this move avoids mate, choose it if:
    //   It's strictly better in terms of voting
    //   or if it's equal in voting and it's individual score is stronger
    //   when considering if this move was a FH or FL in the window
    //   This logic originates verbatim in SF ThreadPool::get_best_thread()
    else if (currScore > -TB_WIN_BOUND &&
             (currVoteScore > bestVoteScore ||
              (currVoteScore == bestVoteScore &&
               (ThreadValue(curr, worstScore) * (curr->rootMoves[0].pv.count > 2)) >
                 (ThreadValue(bestThread, worstScore) * (bestThread->rootMoves[0].pv.count > 2)))))
      bestThread = curr, bestScore = currScore, bestVoteScore = currVoteScore;
  }

  if (bestThread != mainThread || MINIMAL)
    PrintUCI(bestThread, bestThread->completedDepth, -CHECKMATE, CHECKMATE, board);

  if (bestThread != mainThread) {
    // / If a new thread is best, make it the main thread
    mainThread->idx                  = bestThread->idx;
    Threads.threads[mainThread->idx] = mainThread;

    bestThread->idx    = 0;
    Threads.threads[0] = bestThread;
  }

  bestThread->previousScore = bestThread->rootMoves[0].score;

  Move bestMove   = bestThread->rootMoves[0].move;
  Move ponderMove = NULL_MOVE;
  if (bestThread->rootMoves[0].pv.count > 1)
    ponderMove = bestThread->rootMoves[0].pv.moves[1];
  else {
    // Pull ponder move from the TT if PV doesn't have one.
    MakeMove(bestMove, board);
    Bool ttHit = 0, ttPv = 0;
    Score ttScore, ttEval;
    Depth ttDepth;
    HashBound ttBound;
    TTProbe(board->zobrist, 0, &ttHit, &ponderMove, &ttScore, &ttEval, &ttDepth, &ttBound, &ttPv);

    // Set to NULL if not legal
    if (!(ttHit && IsPseudoLegal(ponderMove, board) && IsLegal(ponderMove, board)))
      ponderMove = NULL_MOVE;

    UndoMove(bestMove, board);
  }

#ifdef SPSA
  // the last info line counts the nodes of completed iterations only
  printf("info nodes %" PRIu64 "\n", NodesSearched());
#endif

  PrintBestMove(bestMove, ponderMove, board);
}

void Search(ThreadData* thread) {
  Board* board    = &thread->board;
  Bool mainThread = !thread->idx;

  thread->depth          = 0;
  thread->leadAge        = 0;
  thread->completedDepth = 0;
  ResetAccumulator(board->accumulators, board, WHITE);
  ResetAccumulator(board->accumulators, board, BLACK);
  SetContempt(thread->contempt, board->stm);

  PV nullPv;
  Score scores[MAX_SEARCH_PLY];
  int searchStability   = 0;
  Move previousBestMove = NULL_MOVE;
  Score lastScore       = 0;
  Score volatility      = 0; // running mean of the score's change from one iteration to the next
  Score lastDelta       = 0; // window size at the end of the last iteration
  Score acceptLow       = 0; // extra room below the score after an iteration that ended on a fail high

  enum {
    searchOffset = 6
  };
  SearchStack searchStack[MAX_SEARCH_PLY + searchOffset];
  SearchStack* ss = searchStack + searchOffset;
  memset(searchStack, 0, (searchOffset + 1) * sizeof(SearchStack));
  for (size_t i = 0; i < MAX_SEARCH_PLY; i++)
    (ss + i)->ply = i, (ss + i)->reduction = 0;
  for (size_t i = 1; i <= searchOffset; i++) {
    (ss - i)->ch        = &thread->ch[0][WHITE_PAWN][A1];
    (ss - i)->cont      = &thread->contCorrection[WHITE_PAWN][A1];
    (ss - i)->reduction = 0;
  }

  while (++thread->depth < MAX_SEARCH_PLY) {
    if (Limits.depth && mainThread && thread->depth > Limits.depth)
      break;

    for (int i = 0; i < thread->numRootMoves; i++)
      thread->rootMoves[i].previousScore = thread->rootMoves[i].score;

    for (thread->multiPV = 0; thread->multiPV < Limits.multiPV; thread->multiPV++) {
      Score alpha       = -CHECKMATE;
      Score beta        = CHECKMATE;
      Score delta       = CHECKMATE;
      Depth searchDepth = thread->depth;
      Score score       = thread->rootMoves[thread->multiPV].avgScore;
      const Move lead   = thread->rootMoves[thread->multiPV].move;

      thread->seldepth = 0;

      // One at depth 5 or later, start search at a reduced window
      if (thread->depth >= 5) {
        delta = (OT2_ASP_VOLATILITY ? 4 + OT2_ASP_VOLATILITY * volatility / 4 : ASP_DELTA) +
                OT_ASP_SWING * abs(thread->rootMoves[thread->multiPV].previousScore - score);
        if (OT2_ASP_PERSIST)
          delta = Max(delta, OT2_ASP_PERSIST * lastDelta / 8);
        // one in three iterations after an accepted fail high fails low, against one in five after an exact score
        alpha     = Max(score - delta - acceptLow, -CHECKMATE);
        acceptLow = 0;
        beta      = Min(score + delta, CHECKMATE);

        // a fail high of the leading move ends the iteration, so a low upper edge costs nothing
        if (OT3_ACCEPT_TIGHT)
          beta = Min(beta, score + OT3_ACCEPT_TIGHT);
      }

      while (1) {
        // Go checkmate hunting once our eval is at the edge of it's bounds (-2045, 2045)
        if (alpha < -2000)
          alpha = -CHECKMATE;

        if (beta > 2000)
          beta = CHECKMATE;

        // search!
        score = Negamax(alpha, beta, Max(1, searchDepth), 0, thread, &nullPv, ss);

        // the score cannot be trusted, leave the root moves as the last completed iteration
        if (LoadRlx(Threads.stop))
          break;

        SortRootMoves(thread, thread->multiPV);

        if (mainThread && !MINIMAL && (score <= alpha || score >= beta) && Limits.multiPV == 1 &&
            GetTimeMS() - Limits.start >= 2500)
          PrintUCI(thread, thread->depth, alpha, beta, board);

        if (score <= alpha) {
          // adjust beta downward when failing low
          beta = (alpha + beta) / 2;
          // a second fail low costs a search of every root move, so go down further at once
          alpha = Max(alpha - delta * (1 + OT3_ASP_LOW_STEP), -CHECKMATE);

          // as after a fail high, a ply less: another root move takes over in one of nine of these re-searches
          searchDepth = thread->depth - OT3_LOW_DEPTH;
          if (mainThread)
            Threads.stopOnPonderHit = 0;
        } else if (score >= beta) {
          // the move that led before is better than expected at full depth: nothing to decide, so the next
          // iteration starts around the new score. With OT3_ACCEPT_ANY whichever move it is: it is searched first then
          if ((OT3_ACCEPT_ANY || ((OT2_ASP_ACCEPT || OT3_ACCEPT_TIGHT || OT3_ACCEPT_LOW) &&
                                  thread->rootMoves[thread->multiPV].move == lead)) &&
              searchDepth == thread->depth && abs(score) < TB_WIN_BOUND) {
            thread->rootMoves[thread->multiPV].avgScore = score;
            acceptLow                                   = OT3_ACCEPT_LOW;
            break;
          }

          beta = Min(beta + delta, CHECKMATE);

          // with the option at 1 an iteration loses one ply at most, at 2 none
          if (abs(score) < TB_WIN_BOUND && (!OT2_ASP_FH_DEPTH || searchDepth > thread->depth - 2 + OT2_ASP_FH_DEPTH))
            searchDepth--;
        } else
          break;

        // delta x 1.25
        delta += ASP_GROWTH * delta / 64;
      }

      if (LoadRlx(Threads.stop))
        break;

      SortRootMoves(thread, 0);
      thread->leadAge = thread->rootMoves[thread->multiPV].move == lead ? thread->leadAge + 1 : 0;

      if (OT2_ASP_PERSIST && thread->depth >= 5)
        lastDelta = delta;

      // Print if final multipv or time elapsed
      if (mainThread && !MINIMAL && (thread->multiPV + 1 == Limits.multiPV || GetTimeMS() - Limits.start >= 2500))
        PrintUCI(thread, thread->depth, -CHECKMATE, CHECKMATE, board);
    }

    if (LoadRlx(Threads.stop))
      break;

    thread->completedDepth = thread->depth;

    if (OT2_ASP_VOLATILITY) {
      const Score newScore = thread->rootMoves[0].score;
      if (thread->depth > 1)
        volatility = (2 * volatility + Min(200, abs(newScore - lastScore)) + 1) / 3;
      lastScore = newScore;
    }

    if (!mainThread)
      continue;

    Move bestMove   = thread->rootMoves[0].move;
    Score bestScore = thread->rootMoves[0].score;

    // Found mate?
    if (Limits.mate && CHECKMATE - abs(bestScore) <= 2 * abs(Limits.mate))
      break;

    if (Limits.softNodes && NodesSearched() >= Limits.softNodes)
      break;

    // Time Management stuff
    long elapsed = Elapsed();

    // Soft TM checks
    if (Limits.timeset && thread->depth >= 5 && !Threads.stopOnPonderHit) {
      Bool sameBestMove      = bestMove == previousBestMove;                    // same move?
      searchStability        = sameBestMove ? Min(10, searchStability + 1) : 0; // increase how stable our best move is
      double stabilityFactor = TM_STABILITY_BASE - TM_STABILITY_SCALE * searchStability;

      Score searchScoreDiff = scores[thread->depth - 3] - bestScore;
      Score prevScoreDiff   = thread->previousScore - bestScore;

      // if we don't know the previous score, work only on the searchscore
      if (thread->previousScore == UNKNOWN)
        searchScoreDiff *= 2, prevScoreDiff = 0;

      double scoreChangeFactor = TM_SCORE_BASE +                                             //
                                 TM_SCORE_SEARCH * searchScoreDiff * (searchScoreDiff > 0) + //
                                 TM_SCORE_PREV * prevScoreDiff * (prevScoreDiff > 0);
      scoreChangeFactor = Max(TM_SCORE_MIN, Min(TM_SCORE_MAX, scoreChangeFactor));

      uint64_t bestMoveNodes = thread->rootMoves[0].nodes;
      double pctNodesNotBest = 1.0 - (double) bestMoveNodes / thread->nodes;
      double nodeCountFactor = Max(TM_NODES_MIN, pctNodesNotBest * TM_NODES_SCALE + TM_NODES_BASE);
      if (bestScore >= TB_WIN_BOUND)
        nodeCountFactor = 0.5;

      if (elapsed > Limits.alloc * stabilityFactor * scoreChangeFactor * nodeCountFactor) {
        if (Threads.ponder)
          Threads.stopOnPonderHit = 1;
        else
          break;
      }
    }

    previousBestMove      = bestMove;
    scores[thread->depth] = bestScore;
  }
}

// A safe quiet move that starts to attack a piece worth more than the mover, or an undefended piece other than a pawn
static Bool MakesThreat(Board* board, Move move) {
  const PieceType pt = TypeOf(Moving(move));
  const Color xstm   = board->xstm;
  if (pt == KING)
    return 0;

  // knights and bishops count as equal
  BitBoard targets =
    OccBB(board, xstm) & ~(board->threatened | PieceBB(board, PAWN, xstm) | PieceBB(board, KING, xstm));
  for (PieceType p = pt == KNIGHT ? ROOK : pt + 1; p < KING; p++)
    targets |= PieceBB(board, p, xstm);

  const BitBoard occ = OccBB(board, BOTH) ^ Bit(From(move)) ^ Bit(To(move));
  const BitBoard before =
    pt == PAWN ? GetPawnAttacks(From(move), board->stm) : GetPieceAttacks(From(move), OccBB(board, BOTH), pt);
  const BitBoard after = pt == PAWN ? GetPawnAttacks(To(move), board->stm) : GetPieceAttacks(To(move), occ, pt);

  return (after & ~before & targets) && SEE(board, move, 0);
}

// Attacked by a less valuable piece, or attacked and undefended
static Bool IsHanging(Board* board, Square sq) {
  return GetBit(board->threatened, sq) &&
         (GetBit(OpponentsEasyCaptures(board), sq) ||
          !(AttacksToSquare(board, sq, OccBB(board, BOTH)) & OccBB(board, board->stm)));
}

// A legal move other than the hash move whose child has a TT entry that proves a fail high here, from no less depth
// than the move would be searched with. Sets *score to what the entry proves.
static Move ChildProof(MovePicker* mp, Board* board, Score beta, Depth depth, Ply ply, Move hashMove, Score* score) {
  const ScoredMove* const end = AddQuietMoves(AddNoisyMoves(mp->moves, board), board);

  for (const ScoredMove* m = mp->moves; m < end; m++)
    TTPrefetch(KeyAfter(board, m->move));

  for (const ScoredMove* m = mp->moves; m < end; m++) {
    TTEntry* const child = TTPeek(KeyAfter(board, m->move));
    if (!child || !(TTBound(child) & BOUND_UPPER) || child->score == UNKNOWN || TTDepth(child) < depth - 1)
      continue;

    *score = -TTScore(child, ply + 1);
    if (*score >= beta && m->move != hashMove && IsLegal(m->move, board))
      return m->move;
  }

  return NULL_MOVE;
}

static Score Negamax(Score alpha, Score beta, Depth depth, Bool cutnode, ThreadData* thread, PV* pv, SearchStack* ss) {
  Board* board = &thread->board;

  PV childPv;
  pv->count = 0;

  Bool isPV       = beta - alpha != 1; // pv node when doing a full window
  Bool isRoot     = !ss->ply;          //
  Score score     = -CHECKMATE;        // initially assume the worst case
  Score bestScore = -CHECKMATE;        //
  Score maxScore  = CHECKMATE;         // best possible
  Score origAlpha = alpha;             // remember first alpha for tt storage
  Bool inCheck    = !!board->checkers;
  Bool improving  = 0;
  Score eval      = ss->staticEval;
  Score rawEval   = eval;

  Move bestMove = NULL_MOVE;
  Move hashMove = NULL_MOVE;
  Move move     = NULL_MOVE;

  if (!isRoot && board->fmr >= 3 && alpha < 0 && HasCycle(board, ss->ply)) {
    alpha = 2 - (thread->nodes & 0x3);
    if (alpha >= beta)
      return alpha;
  }

  // drop into noisy moves only
  if (depth <= 0)
    return Quiesce(alpha, beta, 0, thread, ss);

  if (LoadRlx(Threads.stop) || (!thread->idx && CheckLimits(thread)))
    return 0;

  if (isPV && thread->seldepth < ss->ply + 1)
    thread->seldepth = ss->ply + 1;

  if (!isRoot) {
    // draw
    if (IsDraw(board, ss->ply))
      return 2 - (thread->nodes & 0x3);

    // Prevent overflows
    if (ss->ply >= MAX_SEARCH_PLY - 1)
      return inCheck ? 0 : Evaluate(board, thread);

    // Mate distance pruning
    alpha = Max(alpha, -CHECKMATE + ss->ply);
    beta  = Min(beta, CHECKMATE - ss->ply - 1);
    if (alpha >= beta)
      return alpha;
  }

  // check the transposition table for previous info
  // we ignore the tt on singular extension searches
  Bool ttHit        = 0;
  Score ttScore     = UNKNOWN;
  Score ttEval      = EVAL_UNKNOWN;
  Depth ttDepth     = DEPTH_OFFSET;
  HashBound ttBound = BOUND_UNKNOWN;
  Bool ttPv         = isPV;

  TTEntry* tt =
    ss->skip ? NULL : TTProbe(board->zobrist, ss->ply, &ttHit, &hashMove, &ttScore, &ttEval, &ttDepth, &ttBound, &ttPv);
  hashMove = isRoot ? thread->rootMoves[thread->multiPV].move : hashMove;

  // if the TT has a value that fits our position and has been searched to an
  // equal or greater depth, then we accept this score and prune
  if (!isPV && ttScore != UNKNOWN && ttDepth >= depth && (cutnode || ttScore <= alpha) &&
      (ttBound & (ttScore >= beta ? BOUND_LOWER : BOUND_UPPER)))
    return ttScore;

  // at a cut node a lower bound from up to 4 plies less is enough when it beats beta by 50 per missing ply
  if (NP_TT_MARGIN && cutnode && (ttBound & BOUND_LOWER) && ttDepth < depth && ttDepth >= depth - 4 &&
      abs(ttScore) < TB_WIN_BOUND && ttScore >= beta + 50 * (depth - ttDepth))
    return ttScore;

  // tablebase - we do not do this at root
  if (!isRoot && !ss->skip) {
    unsigned tbResult = TBProbe(board);

    if (tbResult != TB_RESULT_FAILED) {
      IncRlx(thread->tbhits);

      score           = tbResult == TB_WIN ? TB_WIN_SCORE - ss->ply : tbResult == TB_LOSS ? -TB_WIN_SCORE + ss->ply : 0;
      HashBound bound = tbResult == TB_WIN ? BOUND_LOWER : tbResult == TB_LOSS ? BOUND_UPPER : BOUND_EXACT;

      // if the tablebase gives us what we want, then we accept it's score and
      // return
      if ((bound == BOUND_EXACT) || (bound == BOUND_LOWER ? score >= beta : score <= alpha)) {
        TTPut(tt, board->zobrist, depth, score, bound, NULL_MOVE, ss->ply, ttEval, ttPv);
        return score;
      }

      // for pv node searches we adjust our a/b search accordingly
      if (isPV) {
        if (bound == BOUND_LOWER) {
          bestScore = score;
          alpha     = Max(alpha, score);
        } else
          maxScore = score;
      }
    }
  }

  if (inCheck) {
    rawEval = eval = ss->staticEval = EVAL_UNKNOWN;
  } else {
    // a singular search (ss->skip) has no TT entry and keeps the eval of the node it re-searches
    if (ttHit || !ss->skip)
      eval = StaticEval(thread, ss, tt, ttHit, ttEval, ttScore, ttBound, ttPv, &rawEval);

    // Improving
    improving = ss->ply >= 2 && (ss->staticEval > (ss - 2)->staticEval || (ss - 2)->staticEval == EVAL_UNKNOWN);
  }

  // reset moves to moves related to 1 additional ply
  (ss + 1)->skip       = NULL_MOVE;
  (ss + 1)->killers[0] = NULL_MOVE;
  (ss + 1)->killers[1] = NULL_MOVE;
  ss->de               = (ss - 1)->de;

  if (OT_LMR_CHILD_CUTOFFS)
    (ss + 1)->cutoffs = 0;

  // IIR by Ed Schroder
  // http://talkchess.com/forum3/viewtopic.php?f=7&t=74769&sid=64085e3396554f0fba414404445b3120
  // Not at a cut node whose TT entry failed low: it has no move because none was good, and it needs its depth
  const Bool noIIR = NP_IIR_UPPER && cutnode && ttBound == BOUND_UPPER && ttScore <= alpha;
  if (!(ss->skip || inCheck || noIIR)) {
    if ((isPV || cutnode) && depth >= IIR_DEPTH && !hashMove)
      depth--;
  }

  // A cut node whose noisy TT move already failed high clear of beta nearly always does so again a ply shallower
  if (NP_CUT_NOISY && cutnode && !inCheck && depth >= 6 && (IsCap(hashMove) || IsPromo(hashMove)) &&
      ttBound == BOUND_LOWER && ttScore != UNKNOWN && ttScore >= beta + 30)
    depth--;

  MovePicker mp;
  if (!isPV && !inCheck) {
    const Bool opponentHasEasyCapture = !!OpponentsEasyCaptures(board);
    const Bool opponentDeclining      = ss->staticEval + (ss - 1)->staticEval > 1;

    if ((ss - 1)->reduction >= 3 && !opponentDeclining)
      depth++;

    // a parent reduction of 1 is no reduction, and after a large one a second ply can go
    if ((ss - 1)->reduction >= 1 + NP_HIND_RED && depth >= 2 && ss->staticEval + (ss - 1)->staticEval > DECLINE_MARGIN)
      depth -= 1 + (NP_HIND_RED && (ss - 1)->reduction >= 3 && depth >= 6);

    // an expected all node far below alpha and not improving fails low in 93% of the cases, a ply less shows it too
    if (OT2_NODE_ALL_DEPTH && !cutnode && depth >= 5 && !improving && !ss->skip && alpha - ss->staticEval >= 200)
      depth--;

    // RFP errs most below a move the parent did not reduce and least below one it reduced a lot
    const int rfpParent = NP_RFP_PARENT ? 60 * Min(Max((ss - 1)->reduction, 1), 5) - 120 : 0;

    // RFP is wrong far more often where a fail low is expected than at cut nodes
    const int rfpNode = NP_RFP_ALL ? (cutnode ? 40 : -100) : 0;

    // the search result moves further in the direction of the eval correction than the correction itself
    const int rfpCorrection = NP_RFP_CORR ? 2 * (ss->staticEval - rawEval) : 0;

    // the improving bonus follows the size of the gain over two plies, and turns negative without one
    int rfpImproving = RFP_IMPROVING * improving;
    if (NP_RFP_IMP && ss->ply >= 2) {
      const int gain = (ss - 2)->staticEval == EVAL_UNKNOWN ? 120 : ss->staticEval - (ss - 2)->staticEval;
      rfpImproving   = Min(250, Max(-100, 2 * gain - 20));
    }

    // a correction that raised the eval does not count for RFP, or counts against it
    const int rfpRaised = PR2_RFP_RAW * Max(0, ss->staticEval - rawEval);

    // a heavily reduced move is at a small depth already: more margin for each ply from the third to the fifth
    const int rfpReduced = PR2_RFP_REDUCED * Min(3, Max(0, (ss - 1)->reduction - 2));

    // Reverse Futility Pruning
    // i.e. the static eval is so far above beta we prune
    if (depth <= RFP_DEPTH && !ss->skip && eval < TB_WIN_BOUND && eval >= beta &&
        eval - RFP_MARGIN * depth + rfpImproving * !opponentHasEasyCapture + RFP_DECLINING * opponentDeclining +
            rfpParent + rfpNode + rfpCorrection - rfpRaised - rfpReduced >=
          beta &&
        (!hashMove || GetHistory(ss, thread, hashMove) > RFP_HISTORY))
      return (eval + beta) / 2;

    // Razoring
    if (depth <= RAZOR_DEPTH && eval + RAZOR_MARGIN * depth <= alpha) {
      score = Quiesce(alpha, beta, 0, thread, ss);

      if (LoadRlx(Threads.stop))
        return 0;

      if (score <= alpha)
        return score;
    }

    // At a cut node that stands below beta, a qsearch that still reaches beta is right as often as the full search
    if (NP_QS_CUT && cutnode && depth >= 3 && eval < beta && !ss->skip) {
      score = Quiesce(alpha, beta, 0, thread, ss);

      if (LoadRlx(Threads.stop))
        return 0;

      if (score >= beta)
        return score;
    }

    // Null move pruning
    // i.e. Our position is so good we can give our opponnent a free move and
    // they still can't catch up (this is usually countered by captures or mate
    // threats)
    if (depth >= NMP_DEPTH && (ss - 1)->move != NULL_MOVE && !ss->skip && !opponentHasEasyCapture && eval >= beta &&
        HasNonPawn(board, board->stm) && (ss->ply >= thread->nmpMinPly || board->stm != thread->npmColor)) {
      Depth R = NMP_BASE + NMP_DEPTH_SCALE * depth / 1024 + Min(NMP_EVAL_SCALE * (eval - beta) / 1024, NMP_EVAL_MAX);

      PlayNullMove(thread, ss);

      score = -Negamax(-beta, -beta + 1, depth - R, !cutnode, thread, &childPv, ss + 1);

      UndoNullMove(board);

      if (LoadRlx(Threads.stop))
        return 0;

      if (score >= beta) {
        if (score >= TB_WIN_BOUND)
          score = beta;

        if (thread->nmpMinPly || (abs(beta) < TB_WIN_BOUND && depth < NMP_VERIFY_DEPTH))
          return score;

        thread->nmpMinPly = ss->ply + 3 * (depth - R) / 4;
        thread->npmColor  = board->stm;

        Score verify = Negamax(beta - 1, beta, depth - R, 0, thread, pv, ss);

        thread->nmpMinPly = 0;

        if (LoadRlx(Threads.stop))
          return 0;

        if (verify >= beta)
          return score;
      }
    }

    // ProbCut with the TT move, quiet or not: where it failed high before, a search 4 plies shallower that clears
    // beta by 50 ends a cut node
    if (NP_PC_TT_MOVE && cutnode && depth >= 6 && !ss->skip && (ttBound & BOUND_LOWER) && ttScore >= beta + 20 &&
        abs(ttScore) < TB_WIN_BOUND && IsPseudoLegal(hashMove, board) && IsLegal(hashMove, board)) {
      PlayMove(thread, ss, hashMove);
      score = -Negamax(-beta - 50, -beta - 49, depth - 4, 0, thread, pv, ss + 1);
      UndoMove(hashMove, board);

      if (LoadRlx(Threads.stop))
        return 0;

      if (score >= beta + 50) {
        if (ttDepth < depth - 3)
          TTPut(tt, board->zobrist, depth - 3, score, BOUND_LOWER, hashMove, ss->ply, rawEval, ttPv);
        return score;
      }
    }

    // Prob cut
    // If a relatively deep search from our TT doesn't say this node is
    // less than beta + margin, then we run a shallow search to look
    Score probBeta = beta + PROBCUT_MARGIN;
    if (depth >= PROBCUT_DEPTH && !ss->skip && abs(beta) < TB_WIN_BOUND &&
        !(ttHit && ttDepth >= depth - 3 && ttScore < probBeta)) {
      InitPCMovePicker(&mp, thread, Max(0, probBeta - ss->staticEval));
      while ((move = NextMove(&mp, board, 1))) {
        if (!IsLegal(move, board))
          continue;

        PlayMove(thread, ss, move);

        // qsearch to quickly check
        score = -Quiesce(-probBeta, -probBeta + 1, 0, thread, ss + 1);

        // if it's still above our cutoff, revalidate
        if (score >= probBeta)
          score = -Negamax(-probBeta, -probBeta + 1, depth - 4, !cutnode, thread, pv, ss + 1);

        UndoMove(move, board);

        if (LoadRlx(Threads.stop))
          return 0;

        if (score >= probBeta) {
          TTPut(tt, board->zobrist, depth - 3, score, BOUND_LOWER, move, ss->ply, rawEval, ttPv);
          return score;
        }
      }
    }

    // One child that the TT already knows to fail low from enough depth ends the node. 91% of these proofs are found
    // where the eval reaches beta, the others are not worth the lookups
    if (PR3_CHILD_PROOF && depth >= 6 && !ss->skip && eval >= beta) {
      const Move proof = ChildProof(&mp, board, beta, depth, ss->ply, hashMove, &score);

      if (proof) {
        TTPut(tt, board->zobrist, depth, score, BOUND_LOWER, proof, ss->ply, rawEval, ttPv);
        return score;
      }
    }
  }

  int numQuiets = 0, numCaptures = 0;
  Move quiets[64], captures[32];

  Move runnerUp  = NULL_MOVE;
  int legalMoves = 0, playedMoves = 0, skipQuiets = 0;
  InitNormalMovePicker(&mp, hashMove, thread, ss);
  mp.alpha   = alpha;
  mp.depth   = depth;
  mp.cutOrPV = cutnode || isPV;
  if (MO2_ROOT_NODES && isRoot && thread->depth > 1)
    InitRootMovePicker(&mp, thread);

  while ((move = NextMove(&mp, board, skipQuiets))) {
    if (ss->skip == move)
      continue;
    if (isRoot && !ValidRootMove(thread, move))
      continue;
    if (!isRoot && !IsLegal(move, board))
      continue;

    uint64_t startingNodeCount = thread->nodes;

    legalMoves++;

    Depth extension      = 0;
    Bool killerOrCounter = move == mp.killer1 || move == mp.killer2 || move == mp.counter || move == runnerUp;
    int history          = GetHistory(ss, thread, move);

    // reduction in 1/1024 plies
    int R = LMR[IsCap(move) || PromoPT(move) == QUEEN][Min(depth, 63)][Min(legalMoves, 63)];
    R -= LMR_HISTORY * history / 65536;                           // adjust reduction based on historical score
    R += LMR_NOISY_HASH * (IsCap(hashMove) || IsPromo(hashMove)); // increase reduction if hash move is noisy

    // the picker still returns safe checks when quiets are skipped
    const Bool safeCheck = MP_SAFE_CHECKS && skipQuiets;

    if (bestScore > -TB_WIN_BOUND) {
      // fewer moves when the eval is below alpha, more when it is above
      int lmpMoves = LMP[improving][depth];
      if (MP_LMP_EVAL && !inCheck)
        lmpMoves += lmpMoves * Max(-50, Min(100, eval - alpha)) / 150;
      // only more moves, up to three times as many (at strength 4) when the eval is 100 above alpha
      if (PR2_LMP_ABOVE && !inCheck)
        lmpMoves += lmpMoves * PR2_LMP_ABOVE * Max(0, Min(100, eval - alpha)) / 200;
      // only fewer moves, down to a third (at strength 4) when the eval is 100 below alpha
      if (PR2_LMP_BELOW > 0 && !inCheck)
        lmpMoves += lmpMoves * PR2_LMP_BELOW * Max(-100, Min(0, eval - alpha)) / 600;
      // stop sooner at a quiet with bad history, later at one with good history
      if (MP_LMP_HIST && !IsCap(move))
        lmpMoves += lmpMoves * Max(-4096, Min(4096, history)) / 10240;

      // a late quiet that makes a new threat raises alpha four times as often: the count does not stop the quiets at it
      const Bool lateThreat = PR2_NEW_THREAT && !isRoot && !inCheck && !skipQuiets && legalMoves >= lmpMoves &&
                              !IsCap(move) && PromoPT(move) != QUEEN && MakesThreat(board, move);
      // a late move of a hanging piece raises alpha three times as often: the count does not stop the quiets at it
      const Bool lateRescue = PR2_LMP_HANGING && !isRoot && !inCheck && !skipQuiets && legalMoves >= lmpMoves &&
                              !IsCap(move) && PromoPT(move) != QUEEN && IsHanging(board, From(move));

      if (!isRoot && legalMoves >= lmpMoves && !lateThreat && !lateRescue)
        skipQuiets = 1;

      if (!IsCap(move) && PromoPT(move) != QUEEN) {
        Depth lmrDepth = Max(1, depth - ReductionPlies(R));

        if (!killerOrCounter && !safeCheck && lmrDepth < HP_DEPTH && history < -HP_MARGIN * (depth - 1)) {
          skipQuiets = 1;
          continue;
        }

        // a move of an attacked piece raises alpha two to four times as often at the same margin
        const Score fpThreat = MP_FP_THREAT && GetBit(board->threatened, From(move)) ? 64 : 0;
        const Score fpValue =
          eval + FP_BASE + FP_SCALE * lmrDepth + MP_FP_HIST * Max(-128, Min(128, history / 64)) + fpThreat;
        // a new threat is worth 96 more here
        if (!inCheck && lmrDepth < FP_DEPTH && fpValue <= alpha &&
            !(PR2_NEW_THREAT && !skipQuiets && fpValue + 96 > alpha && MakesThreat(board, move)))
          skipQuiets = 1;
        // the quiets skipped here could score about the futility value, which is closer than what was searched
        if (MP_FP_RAISE && !inCheck && lmrDepth < FP_DEPTH && eval + FP_BASE + FP_SCALE * lmrDepth <= alpha)
          bestScore = Max(bestScore, eval + FP_BASE + FP_SCALE * lmrDepth);

        // a quiet move that loses a piece almost never raises alpha, however deep its search would be
        Score seeMargin = STATIC_PRUNE[0][lmrDepth];
        if (MP_SEE_QUIET_CAP && !isRoot && lmrDepth <= 12)
          seeMargin = Max(seeMargin, -200);

        // from this reduced depth on, a quiet that gives up material is left to the search
        const Bool seeDeep = PR2_SEE_DEEP && lmrDepth >= PR2_SEE_DEEP;
        if (!seeDeep && !SEE(board, move, seeMargin))
          continue;
      } else {
        // losing captures come last; at depth they help no more often than the quiets skipped before them
        if (MP_BAD_NOISY_OFF && skipQuiets && mp.phase == PLAY_BAD_NOISY && depth >= 6 && !inCheck && !isRoot)
          break;

        if (!SEE(board, move, STATIC_PRUNE[1][depth]))
          continue;
      }
    }

    playedMoves++;

    if (isRoot && !thread->idx && GetTimeMS() - Limits.start > 2500)
      PrintCurrMove(thread->depth, move, playedMoves + thread->multiPV, board);

    if (!IsCap(move) && numQuiets < 64)
      quiets[numQuiets++] = move;
    else if (IsCap(move) && numCaptures < 32)
      captures[numCaptures++] = move;

    // singular extension
    // if one move is better than all the rest, then we consider this singular
    // and look at it more (extend). Singular is determined by checking all
    // other moves at a shallow depth on a nullwindow that is somewhere below
    // the tt evaluation implemented using "skip move" recursion like in SF
    // (allows for reductions when doing singular search)
    if (!isRoot && ss->ply < thread->depth * 2) {
      // ttHit is implied for move == hashMove to ever be true
      if (depth >= SE_DEPTH && move == hashMove && ttDepth >= depth - 3 && (ttBound & BOUND_LOWER) &&
          abs(ttScore) < TB_WIN_BOUND) {
        Score sBeta  = Max(ttScore - SE_MARGIN * depth / 8, -CHECKMATE);
        Depth sDepth = (depth - 1) / 2;

        ss->runnerUp = NULL_MOVE;

        ss->skip = move;
        score    = Negamax(sBeta - 1, sBeta, sDepth, cutnode, thread, pv, ss);
        ss->skip = NULL_MOVE;

        if (LoadRlx(Threads.stop))
          return 0;

        // no score failed above sBeta, so this is singular
        if (score < sBeta) {
          if (!isPV && score < sBeta - SE_TRIPLE_MARGIN && ss->de <= SE_TRIPLE_LIMIT && !IsCap(move)) {
            extension = 3;
            ss->de    = (ss - 1)->de + 1;
          } else if (!isPV && score < sBeta - SE_DOUBLE_MARGIN && ss->de <= SE_DOUBLE_LIMIT) {
            extension = 2;
            ss->de    = (ss - 1)->de + 1;
          } else {
            extension = 1;
          }
        } else if (sBeta >= beta)
          return sBeta;
        else if (OT_SE_BETA_CUT && cutnode && score >= beta && abs(score) < TB_WIN_BOUND)
          return (3 * beta + score) / 4;
        // two moves near a TT score above beta: the node fails high in 98.6% of the cases, whatever the reduction
        else if (OT2_SE_TT_CUT && cutnode && ttScore >= beta)
          return (beta + ttScore) / 2;
        else if (ttScore >= beta)
          extension = -2 + isPV;
        else if (cutnode)
          extension = -2;
        else if (ttScore <= alpha)
          extension = -1;

        // another move came close to the TT score: it is the one to play when the TT move fails, so a quiet one
        // becomes the first killer, and any is reduced like a killer
        if (OT2_SE_RUNNER_UP && score >= sBeta && ss->runnerUp) {
          runnerUp = ss->runnerUp;
          if (!IsCap(runnerUp) && PromoPT(runnerUp) != QUEEN && runnerUp != mp.killer1) {
            mp.killer2 = mp.killer1;
            mp.killer1 = runnerUp;
          }
        }
      }
    }

    // increase reduction for a late move that loses material
    if (OT_LMR_LOSES_MATERIAL && depth > 1 && legalMoves > 1 && !SEE(board, move, 0))
      R += 768;

    // reduce a quiet that makes a new threat less
    if (MO3_LMR_THREAT && depth > 1 && legalMoves > 1 && !IsCap(move) && NewThreat(board, move))
      R -= 1024;

    PlayMove(thread, ss, move);

    // apply extensions
    Depth newDepth = depth + extension;

    // Late move reductions
    if (depth > 1 && legalMoves > 1 && (OT_LMR_PV_CAPTURES || !(isPV && IsCap(move)))) {
      // increase reduction on non-pv
      if (!ttPv)
        R += LMR_NOT_PV + LMR_NOT_PV_NOISY * (IsCap(move) || PromoPT(move) == QUEEN);

      // increase reduction with the distance of the static eval below alpha
      if (OT_LMR_BELOW_ALPHA && !inCheck && ss->staticEval < alpha)
        R += 3 * Min(256, alpha - ss->staticEval);

      // increase reduction if our eval is declining, which is not known in check
      if (!improving && !(OT2_LMR_EVASIONS && inCheck))
        R += LMR_NOT_IMPROVING;

      // reduce less when the correction raised the static eval, more when it lowered it
      if (OT_LMR_CORRECTION_SIGN)
        R -= 3 * Max(-128, Min(128, ss->staticEval - rawEval));

      // the child's static eval, when the TT has it, says what this quiet does to ours. Quiets with an entry mostly
      // failed before, so it takes a gain of 20 to reduce one less
      if (MO3_LMR_CHILD_EVAL && !IsCap(move) && !inCheck && !board->checkers) {
        Bool childHit, childTTPv = 0;
        Move reply;
        Score childScore, childEval;
        Depth childDepth;
        HashBound childBound;
        TTProbe(board->zobrist,
                ss->ply + 1,
                &childHit,
                &reply,
                &childScore,
                &childEval,
                &childDepth,
                &childBound,
                &childTTPv);

        if (childHit && childEval != EVAL_UNKNOWN)
          R -= 4 * MO3_LMR_CHILD_EVAL * Max(-200, Min(200, -childEval - ss->staticEval - 20));
      }

      // reduce these special quiets less
      if (killerOrCounter)
        R -= LMR_KILLER;

      // increase reduction of late replies to a capture
      if (OT_LMR_AFTER_CAPTURE && !isPV && IsCap((ss - 1)->move))
        R += 384;

      // move GAVE check
      if (board->checkers)
        R -= LMR_CHECK;

      // Reduce more on expected cut nodes
      // idea from komodo/sf, explained by Don Daily here
      // https://talkchess.com/forum3/viewtopic.php?f=7&t=47577&start=10#p519741
      // and https://www.chessprogramming.org/Node_Types
      if (cutnode)
        R +=
          LMR_CUTNODE + LMR_CUTNODE_QUIET * !IsCap(move) + LMR_CUTNODE_NOISY * (IsCap(move) || PromoPT(move) == QUEEN);

      // increase reduction at expected all nodes with the number of moves already refuted
      if (OT_LMR_CHILD_CUTOFFS && !isPV && !cutnode)
        R += 56 * Min(10, (ss + 1)->cutoffs);

      if (ttDepth >= depth)
        R -= LMR_TT_DEPTH;

      // increase reduction at expected all nodes when a deeper search already gave an upper bound
      if (OT_LMR_TT_UPPER && !isPV && !cutnode && ttDepth > depth && ttBound == BOUND_UPPER)
        R += 512;

      // reduce the other root moves more the longer the same move has led
      if (OT3_ROOT_STABLE && isRoot)
        R += 16 * OT3_ROOT_STABLE * Min(8, thread->leadAge);

      // prevent dropping into QS, extending, or reducing all extensions
      R = Min(newDepth, Max(ReductionPlies(R), 1));

      // a quiet whose TT entry fails to beat alpha from one ply (up to MO4_LMR_REFUTED) less than it would get now
      // gets the depth of that entry, which ends its search at once. It is searched again once more plies are due
      if (MO4_LMR_REFUTED && !isPV && depth >= 6 && !IsCap(move)) {
        TTEntry* const child = TTPeek(board->zobrist);
        if (child && (TTBound(child) & BOUND_LOWER) && child->score != UNKNOWN &&
            -TTScore(child, ss->ply + 1) <= alpha && TTDepth(child) < newDepth - R &&
            TTDepth(child) >= newDepth - R - MO4_LMR_REFUTED)
          R = newDepth - TTDepth(child);
      }

      ss->reduction = R;

      Depth lmrDepth = newDepth - R;
      score          = -Negamax(-alpha - 1, -alpha, lmrDepth, 1, thread, &childPv, ss + 1);

      ss->reduction = 0;

      if (score > alpha && R > 1) {
        // Credit to Viz (and lonfom) for the following modification of the zws
        // re-search depth. They can be found in SF as doDeeperSearch + doShallowerSearch
        newDepth += (score > bestScore + DEEPER_MARGIN);
        newDepth -= (score < bestScore + newDepth);

        if (newDepth - 1 > lmrDepth)
          score = -Negamax(-alpha - 1, -alpha, newDepth - 1, !cutnode, thread, &childPv, ss + 1);

        int bonus = score <= alpha ? -HistoryBonus(newDepth - 1) : score >= beta ? HistoryBonus(newDepth - 1) : 0;
        UpdateCH(ss, move, bonus);
      }
    } else if (!isPV || playedMoves > 1) {
      score = -Negamax(-alpha - 1, -alpha, newDepth - 1, !cutnode, thread, &childPv, ss + 1);
    }

    // the re-search may be shallower in the zero window only
    if (OT_PV_FULL_DEPTH)
      newDepth = Max(newDepth, depth + extension);

    if (isPV && (playedMoves == 1 || (score > alpha && (isRoot || score < beta))))
      score = -Negamax(-beta, -alpha, newDepth - 1, 0, thread, &childPv, ss + 1);

    UndoMove(move, board);

    // if a stop occurred the score cannot be trusted, so return immediately without
    // updating the best move, pv, root moves, histories or tt
    if (LoadRlx(Threads.stop))
      return 0;

    if (isRoot) {
      RootMove* rm = thread->rootMoves;
      for (int i = 1; i < thread->numRootMoves; i++)
        if (thread->rootMoves[i].move == move) {
          rm = &thread->rootMoves[i];
          break;
        }

      rm->nodes += thread->nodes - startingNodeCount;
      rm->avgScore = rm->avgScore == -CHECKMATE ? score : (rm->avgScore + score) / 2;

      if (playedMoves == 1 || score > alpha) {
        rm->score    = score;
        rm->seldepth = thread->seldepth;

        rm->pv.count    = childPv.count + 1;
        rm->pv.moves[0] = move;
        memcpy(rm->pv.moves + 1, childPv.moves, childPv.count * sizeof(Move));
      } else {
        rm->score = -CHECKMATE;
      }
    }

    if (score > bestScore) {
      bestScore = score;

      if (isPV && !isRoot && score > alpha) {
        pv->count    = childPv.count + 1;
        pv->moves[0] = move;
        memcpy(pv->moves + 1, childPv.moves, childPv.count * sizeof(Move));
      }

      if (score > alpha) {
        bestMove = move;
        alpha    = score;

        if (alpha < beta && score > -TB_WIN_BOUND)
          depth -= (depth >= 2 && depth <= 11);
      }

      // we're failing high
      if (alpha >= beta) {
        if (OT_LMR_CHILD_CUTOFFS)
          ss->cutoffs++;

        UpdateHistories(ss,
                        thread,
                        move,
                        depth + (bestScore > beta + HIST_BETA_MARGIN),
                        quiets,
                        numQuiets,
                        captures,
                        numCaptures);
        break;
      }
    }
  }

  // Checkmate detection using movecount
  if (!legalMoves)
    return ss->skip ? alpha : inCheck ? -CHECKMATE + ss->ply : 0;

  if (OT2_SE_RUNNER_UP && ss->skip)
    ss->runnerUp = bestMove;

  // don't let our score inflate too high (tb)
  bestScore = Min(bestScore, maxScore);

  // prevent saving when in singular search
  HashBound bound = bestScore >= beta ? BOUND_LOWER : bestScore <= origAlpha ? BOUND_UPPER : BOUND_EXACT;
  if (!ss->skip && !(isRoot && thread->multiPV > 0))
    TTPut(tt, board->zobrist, depth, bestScore, bound, bestMove, ss->ply, rawEval, ttPv);

  if (!inCheck && !IsCap(bestMove) && (bound & (bestScore >= ss->staticEval ? BOUND_LOWER : BOUND_UPPER))) {
    UpdateCorrection(ss->staticEval, bestScore, depth, board);
    UpdateContCorrection(ss->staticEval, bestScore, depth, ss);
  }

  return bestScore;
}

static Score Quiesce(Score alpha, Score beta, Depth depth, ThreadData* thread, SearchStack* ss) {
  Board* board = &thread->board;

  Score score     = -CHECKMATE;
  Score futility  = -CHECKMATE;
  Score bestScore = -CHECKMATE + ss->ply;
  Bool isPV       = beta - alpha != 1;
  Bool inCheck    = !!board->checkers;
  Score eval      = ss->staticEval;
  Score rawEval   = eval;

  Move hashMove = NULL_MOVE;
  Move bestMove = NULL_MOVE;
  Move move     = NULL_MOVE;

  if (LoadRlx(Threads.stop) || (!thread->idx && CheckLimits(thread)))
    return 0;

  // draw check
  if (IsDraw(board, ss->ply))
    return 0;

  // prevent overflows
  if (ss->ply >= MAX_SEARCH_PLY - 1)
    return inCheck ? 0 : Evaluate(board, thread);

  // check the transposition table for previous info
  Bool ttHit        = 0;
  Score ttScore     = UNKNOWN;
  Score ttEval      = EVAL_UNKNOWN;
  Depth ttDepth     = DEPTH_OFFSET;
  HashBound ttBound = BOUND_UNKNOWN;
  Bool ttPv         = isPV;

  TTEntry* tt = TTProbe(board->zobrist, ss->ply, &ttHit, &hashMove, &ttScore, &ttEval, &ttDepth, &ttBound, &ttPv);

  // TT score pruning, ttHit implied with adjusted score
  if (!isPV && ttScore != UNKNOWN && (ttBound & (ttScore >= beta ? BOUND_LOWER : BOUND_UPPER)))
    return ttScore;

  if (inCheck) {
    rawEval = eval = ss->staticEval = EVAL_UNKNOWN;
  } else {
    eval = StaticEval(thread, ss, tt, ttHit, ttEval, ttScore, ttBound, ttPv, &rawEval);

    // stand pat, blended toward beta unless the TT score replaced the static eval
    if (eval >= beta)
      return eval == AdjustEvalOnFMR(board, ss->staticEval) ? (eval + beta) / 2 : eval;

    if (eval > alpha)
      alpha = eval;

    bestScore = eval;

    futility = bestScore + QS_FUTILITY;
  }

  (ss + 1)->killers[0] = NULL_MOVE;
  (ss + 1)->killers[1] = NULL_MOVE;

  int numQuiets = 0, numCaptures = 0;
  Move quiets[64], captures[32];

  MovePicker mp;
  if (!inCheck)
    InitQSMovePicker(&mp, thread, depth >= -1);
  else
    InitQSEvasionsPicker(&mp, hashMove, thread, ss);

  int legalMoves = 0, skipQuiets = !inCheck;

  while ((move = NextMove(&mp, board, skipQuiets))) {
    if (!IsLegal(move, board))
      continue;

    legalMoves++;

    if (bestScore > -TB_WIN_BOUND) {
      // an even trade needs less margin when its capture history is good
      Score futile = futility;
      if (MP_QS_CAP_HIST && !inCheck && mp.phase != QS_PLAY_QUIET_CHECKS)
        futile += Max(-QS_FUTILITY, GetCaptureHistory(thread, move) / 32);

      // an even trade of pieces beats the margin more often the larger they are
      if (PR2_QS_TRADE && !inCheck && mp.phase != QS_PLAY_QUIET_CHECKS)
        futile += PR2_QS_TRADE * (SEE_VALUE[TypeOf(board->squares[To(move)])] - SEE_VALUE[PAWN]) / 8;

      if (!inCheck && mp.phase != QS_PLAY_QUIET_CHECKS && futile <= alpha && !SEE(board, move, 1)) {
        bestScore = Max(bestScore, futile);
        continue;
      }

      if (!SEE(board, move, 0))
        continue;

      // the further alpha is above the eval, the more material a capture has to win
      if (MP_QS_GAIN && !inCheck && mp.phase != QS_PLAY_QUIET_CHECKS && alpha > eval + 150 &&
          !SEE(board, move, Min(500, 3 * (alpha - eval - 150) / 8))) {
        bestScore = Max(bestScore, futility);
        continue;
      }
    }

    if (!IsCap(move) && numQuiets < 64)
      quiets[numQuiets++] = move;
    else if (IsCap(move) && numCaptures < 32)
      captures[numCaptures++] = move;

    PlayMove(thread, ss, move);

    score = -Quiesce(-beta, -alpha, depth - 1, thread, ss + 1);

    UndoMove(move, board);

    if (LoadRlx(Threads.stop))
      return 0;

    if (score > -TB_WIN_BOUND)
      skipQuiets = 1;

    if (score > bestScore) {
      bestScore = score;

      if (score > alpha) {
        bestMove = move;
        alpha    = score;
      }

      // failed high
      if (alpha >= beta) {
        UpdateHistories(ss, thread, move, 1, quiets, numQuiets, captures, numCaptures);
        break;
      }
    }
  }

  if (!legalMoves && inCheck)
    return -CHECKMATE + ss->ply;

  if (bestScore >= beta && abs(bestScore) < TB_WIN_BOUND)
    bestScore = (bestScore + beta) / 2;

  HashBound bound = bestScore >= beta ? BOUND_LOWER : BOUND_UPPER;
  TTPut(tt, board->zobrist, 0, bestScore, bound, bestMove, ss->ply, rawEval, ttPv);

  return bestScore;
}

static void SortRootMoves(ThreadData* thread, int offset) {
  for (int i = offset; i < thread->numRootMoves; i++) {
    int best = i;

    for (int j = i + 1; j < thread->numRootMoves; j++)
      if (thread->rootMoves[j].score > thread->rootMoves[best].score)
        best = j;

    if (best != i) {
      RootMove temp           = thread->rootMoves[best];
      thread->rootMoves[best] = thread->rootMoves[i];
      thread->rootMoves[i]    = temp;
    }
  }
}

static Bool ValidRootMove(ThreadData* thread, Move move) {
  for (int i = thread->multiPV; i < thread->numRootMoves; i++)
    if (move == thread->rootMoves[i].move)
      return 1;

  return 0;
}

void SearchClearThread(ThreadData* thread) {
  memset(&thread->counters, 0, sizeof(thread->counters));
  memset(&thread->hh, 0, sizeof(thread->hh));
  memset(&thread->ech, 0, sizeof(thread->ech));
  memset(&thread->pieceEval, 0, sizeof(thread->pieceEval));
  memset(&thread->pawnEval, 0, sizeof(thread->pawnEval));
  memset(&thread->ch, 0, sizeof(thread->ch));
  memset(&thread->caph, 0, sizeof(thread->caph));
  memset(&thread->capReply, 0, sizeof(thread->capReply));
  CorrectionClearPart(thread->idx, Threads.count);
  memset(&thread->contCorrection, 0, sizeof(thread->contCorrection));

  thread->board.accumulators = thread->accumulators;
  thread->previousScore      = UNKNOWN;
}
