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

#include <string.h>

#include "attacks.h"
#include "bench.h"
#include "datagen.h"
#include "random.h"
#include "search.h"
#include "see.h"
#include "thread.h"
#include "transposition.h"
#include "tuner/tune.h"
#include "uci.h"
#include "util.h"
#include "weights.h"
#include "zobrist.h"

// Welcome to berserk
int main(int argc, char** argv) {
  SeedRandom(0);

  InitPSQT();
  InitZobristKeys();
  InitPruningAndReductionTables();
#ifdef SPSA
  InitSeeValues();
#endif
  InitAttacks();
  InitCuckoo();

  ThreadsInit();
  TTInit(16);
  ThreadsClearTT();

  // Compliance for OpenBench
  if (argc > 1 && !strncmp(argv[1], "bench", 5)) {
    Depth depth = DEFAULT_BENCH_DEPTH;
    if (argc > 2)
      depth = Max(1, atoi(argv[2]));

    Bench(depth);
  } else if (argc > 1 && !strncmp(argv[1], "genfens", 7)) {
    Genfens(argv[1]);
#ifdef TUNE
  } else if (argc > 1 && !strncmp(argv[1], "tune", 4)) {
    Tune();
#endif
  } else {
    UCILoop();
  }

  return 0;
}
