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

#ifndef NO_THREATS_H
#define NO_THREATS_H

#include "../types.h"
#include "../util.h"

// MakeMoveUpdate's threat hooks, for the architectures without threat inputs

#define MAX_DIRTY_THREATS 1

enum {
  SUB = 0,
  ADD = 1
};

typedef struct {
  int n;
} DirtyThreatList;

INLINE DirtyThreatList BeginThreats(Board* board, uint32_t* scratch, Bool update) {
  (void) board, (void) scratch, (void) update;

  return (DirtyThreatList) {0};
}

INLINE void EndThreats(Board* board, const DirtyThreatList* list) {
  (void) board, (void) list;
}

INLINE void PieceThreats(Board* board, DirtyThreatList* list, Piece pc, Square s, Bool add) {
  (void) board, (void) list, (void) pc, (void) s, (void) add;
}

INLINE void SwapThreats(Board* board, DirtyThreatList* list, Piece old, Piece new, Square s) {
  (void) board, (void) list, (void) old, (void) new, (void) s;
}

#endif
