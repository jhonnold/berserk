// Berserk is a UCI compliant chess engine written in C
// Copyright (C) 2024 Jay Honnold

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

#ifndef PAWNS_H
#define PAWNS_H

#include "eval.h"
#include "types.h"

typedef struct {
  TaperedScore s;
  uint64_t hash;
  BitBoard passedPawns;
} PawnHashEntry;

#ifdef TUNE
#define PAWN_TABLE_MASK (0x1)
#define PAWN_TABLE_SIZE (1ULL << 1)
#else
#define PAWN_TABLE_MASK (0xFFFF)
#define PAWN_TABLE_SIZE (1ULL << 16)
#endif

PawnHashEntry* TTPawnProbe(uint64_t hash, ThreadData* thread);
void TTPawnPut(uint64_t hash, TaperedScore s, BitBoard passedPawns, ThreadData* thread);

TaperedScore PawnEval(Board* board, EvalData* data, int side);
TaperedScore PasserEval(Board* board, EvalData* data, int side);

#endif
