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

#ifndef NETWORK_H
#define NETWORK_H

#include "../../board.h"
#include "../../types.h"
#include "../../util.h"
#include "../no_threats.h"

// Berserk 8 and 8.5: 768 -> 512x2 -> 1, mirrored squares split by the side of the board the king is on
#define N_KING_BUCKETS   1
#define N_FEATURES       768
#define N_HIDDEN         512
#define N_OUTPUT_BUCKETS 1

typedef int16_t acc_t;

struct Accumulator {
  uint8_t correct[2];
  uint16_t captured;
  Move move;
  acc_t values[2][N_HIDDEN] ALIGN;
};

// No refresh table, but the engine allocates one
struct AccumulatorKingState {
  acc_t unused;
};

int OutputBucket(Board* board);
Score Propagate(Accumulator* accumulator, const Color stm, const int bucket);

void ResetRefreshTable(AccumulatorKingState* refreshTable);
void ResetAccumulator(Accumulator* dest, Board* board, const Color perspective);
void RefreshAccumulator(Accumulator* dest, Board* board, const Color perspective);
void ApplyLazyUpdates(Accumulator* live, Board* board, const Color view);
Bool CanEfficientlyUpdate(Accumulator* live, const Color view);

void LoadDefaultNN(void);
int LoadNetwork(char* path);

// Nothing to set up before the network is loaded
INLINE void InitNetwork(void) {
}

#endif
