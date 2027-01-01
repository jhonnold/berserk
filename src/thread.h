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

#ifndef THREAD_H
#define THREAD_H

#include <pthread.h>
#include <stdatomic.h>

#include "board.h"
#include "types.h"

// Tracking the principal variation
typedef struct {
  int count;
  Move moves[MAX_SEARCH_PLY];
} PV;

typedef struct {
  Move move;
  Depth seldepth;
  Score score, previousScore, avgScore;
  uint64_t nodes;
  PV pv;
} RootMove;

enum {
  THREAD_SLEEP,
  THREAD_SEARCH,
  THREAD_TT_CLEAR,
  THREAD_SEARCH_CLEAR,
  THREAD_EXIT,
  THREAD_RESUME
};

struct ThreadData {
  int idx, multiPV;
  Depth depth, completedDepth, seldepth;
  atomic_uint_fast64_t nodes, tbhits;

  Ply nmpMinPly;
  Color npmColor;

  Accumulator* accumulators; // base of the per ply stack; board.accumulators walks it

  Board board;

  Score contempt[2];
  Score previousScore;
  int numRootMoves;
  int leadAge; // OT3_ROOT_STABLE: iterations since the leading root move last changed
  RootMove rootMoves[MAX_MOVES];

  Move counters[12][64];         // counter move butterfly table
  int16_t hh[2][2][2][64 * 64];  // history heuristic butterfly table (stm / threatened)
  int16_t ch[2][12][64][12][64]; // continuation move history table
  int16_t caph[12][64][2][7];    // capture history (piece - to - defeneded - captured_type)

  int16_t contCorrection[12][64][12][64];
  int16_t ech[12][64][12][64]; // MO2_EVAL_CONT: what a reply to a move did to the static eval

  int16_t pieceEval[12][64][2][2]; // MO3_EVAL_PIECE: what a quiet did to the static eval (piece - to - threatened)

  int16_t capReply[12][64][12][64]; // MO2_CAP_REPLY: captures by the move they answer

  int16_t pawnEval[1024][12][64]; // MO3_EVAL_PAWN: what a quiet did to the static eval, by pawn structure

  int action, calls;
  pthread_t nativeThread;
  pthread_mutex_t mutex;
  pthread_cond_t sleep;
};

typedef struct {
  ThreadData* threads[2048];
  int count;

  pthread_mutex_t mutex, lock;
  pthread_cond_t sleep;

  uint8_t init, searching, sleeping, stopOnPonderHit;
  atomic_uchar ponder, stop;
} ThreadPool;

extern ThreadPool Threads;

void ThreadWaitUntilSleep(ThreadData* thread);
void ThreadWait(ThreadData* thread, atomic_uchar* cond);
void ThreadWake(ThreadData* thread, int action);
void ThreadsSetNumber(int n);
void ThreadsExit(void);
void ThreadsInit(void);

void ThreadsClearTT(void);
void ThreadsClearSearch(void);
void ThreadsResetRefreshTables(void);
uint64_t NodesSearched(void);
uint64_t TBHits(void);

#endif