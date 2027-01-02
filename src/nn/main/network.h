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

#include "accumulator.h"
#include "evaluate.h"
#include "threats.h"

INLINE void InitNetwork(void) {
  InitThreats();
}

// MakeMoveUpdate's record of the threats a move changes; without an update it goes to scratch
INLINE DirtyThreatList BeginThreats(Board* board, uint32_t* scratch, Bool update) {
  DirtyThreatList list = {update ? board->accumulators->dirty : scratch, 0};

  if (update) {
    board->accumulators->pawns[0][WHITE] = PieceBB(board, PAWN, WHITE);
    board->accumulators->pawns[0][BLACK] = PieceBB(board, PAWN, BLACK);
  }

  return list;
}

INLINE void EndThreats(Board* board, const DirtyThreatList* list) {
  board->accumulators->nDirty          = list->n;
  board->accumulators->pawns[1][WHITE] = PieceBB(board, PAWN, WHITE);
  board->accumulators->pawns[1][BLACK] = PieceBB(board, PAWN, BLACK);
}

#endif
