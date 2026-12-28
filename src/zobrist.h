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

#ifndef ZOBRIST_H
#define ZOBRIST_H

#include "board.h"
#include "move.h"
#include "types.h"
#include "util.h"

extern Key ZOBRIST_PIECES[12][64];
extern Key ZOBRIST_EP_KEYS[64];
extern Key ZOBRIST_CASTLE_KEYS[16];
extern Key ZOBRIST_SIDE_KEY;

void InitZobristKeys(void);
Key Zobrist(Board* board);
Key PawnZobrist(Board* board);
Key NonPawnZobrist(Board* board, Color color);
Key MinorZobrist(Board* board);
Key MajorZobrist(Board* board);

INLINE Key KeyAfter(Board* board, const Move move) {
  if (!move)
    return board->zobrist ^ ZOBRIST_SIDE_KEY;

  const Square from  = From(move);
  const Square to    = To(move);
  const Piece moving = Moving(move);

  Key newKey = board->zobrist ^ ZOBRIST_SIDE_KEY ^ ZOBRIST_PIECES[moving][from] ^ ZOBRIST_PIECES[moving][to];

  if (board->squares[to] != NO_PIECE)
    newKey ^= ZOBRIST_PIECES[board->squares[to]][to];

  return newKey;
}

#endif