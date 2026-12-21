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

#ifndef TYPES_H
#define TYPES_H

#include <inttypes.h>
#include <limits.h>

#define MAX_SEARCH_PLY 201 // effective max depth 250
#define MAX_MOVES      128

// pawn structure history buckets per thread (power of two)
#define PAWN_HISTORY_SIZE 1024
// starting value of an entry not yet updated in its pawn structure
#define PAWN_HISTORY_FILL -2048

typedef uint64_t BitBoard;
typedef uint64_t Key; // zobrist hash
typedef uint32_t Move;

// Plain int aliases that name what a value holds; the compiler treats them all as int
typedef int Square;    // A8 = 0 .. H1 = 63
typedef int Color;     // WHITE, BLACK
typedef int Piece;     // WHITE_PAWN .. BLACK_KING, colour in the low bit
typedef int PieceType; // PAWN .. KING
typedef int Score;     // search and eval score, centipawn-ish
typedef int Depth;     // remaining search depth
typedef int Ply;       // distance from the root (or game start)
typedef int Bool;      // 0 or 1

// defined in board.h, nn/defs.h and thread.h; most headers only need pointers
typedef struct Board Board;
typedef struct Accumulator Accumulator;
typedef struct AccumulatorKingState AccumulatorKingState;
typedef struct ThreadData ThreadData;

enum {
  WHITE,
  BLACK,
  BOTH
};

// clang-format off
enum {
  A8, B8, C8, D8, E8, F8, G8, H8,
  A7, B7, C7, D7, E7, F7, G7, H7,
  A6, B6, C6, D6, E6, F6, G6, H6,
  A5, B5, C5, D5, E5, F5, G5, H5,
  A4, B4, C4, D4, E4, F4, G4, H4,
  A3, B3, C3, D3, E3, F3, G3, H3,
  A2, B2, C2, D2, E2, F2, G2, H2,
  A1, B1, C1, D1, E1, F1, G1, H1,
};
// clang-format on

enum {
  N  = -8,
  E  = 1,
  S  = 8,
  W  = -1,
  NE = -7,
  SE = 9,
  SW = 7,
  NW = -9
};

enum {
  WHITE_PAWN,
  BLACK_PAWN,
  WHITE_KNIGHT,
  BLACK_KNIGHT,
  WHITE_BISHOP,
  BLACK_BISHOP,
  WHITE_ROOK,
  BLACK_ROOK,
  WHITE_QUEEN,
  BLACK_QUEEN,
  WHITE_KING,
  BLACK_KING
};

enum {
  PAWN,
  KNIGHT,
  BISHOP,
  ROOK,
  QUEEN,
  KING
};

#endif
