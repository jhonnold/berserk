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

#include "zobrist.h"

#include "bits.h"
#include "random.h"
#include "types.h"

Key ZOBRIST_PIECES[12][64];
Key ZOBRIST_EP_KEYS[64];
Key ZOBRIST_CASTLE_KEYS[16];
Key ZOBRIST_SIDE_KEY;

void InitZobristKeys(void) {
  for (int i = 0; i < 12; i++)
    for (int j = 0; j < 64; j++)
      ZOBRIST_PIECES[i][j] = RandomUInt64();

  for (int i = 0; i < 64; i++)
    ZOBRIST_EP_KEYS[i] = RandomUInt64();

  for (int i = 0; i < 16; i++)
    ZOBRIST_CASTLE_KEYS[i] = RandomUInt64();

  ZOBRIST_SIDE_KEY = RandomUInt64();
}

// Generate a Zobrist key for the current board state
Key Zobrist(Board* board) {
  Key hash = 0ULL;

  for (Piece piece = WHITE_PAWN; piece <= BLACK_KING; piece++) {
    BitBoard pcs = board->pieces[piece];
    while (pcs)
      hash ^= ZOBRIST_PIECES[piece][PopLSB(&pcs)];
  }

  if (board->epSquare)
    hash ^= ZOBRIST_EP_KEYS[board->epSquare];

  hash ^= ZOBRIST_CASTLE_KEYS[board->castling];

  if (board->stm)
    hash ^= ZOBRIST_SIDE_KEY;

  return hash;
}

// Generate a Pawn Zobrist key for the current board state
Key PawnZobrist(Board* board) {
  Key hash = 0ULL;

  for (Piece piece = WHITE_PAWN; piece <= BLACK_PAWN; piece++) {
    BitBoard pcs = board->pieces[piece];
    while (pcs)
      hash ^= ZOBRIST_PIECES[piece][PopLSB(&pcs)];
  }

  if (board->stm)
    hash ^= ZOBRIST_SIDE_KEY;

  return hash;
}

// Generate a Non-Pawn Zobrist key for one color's pieces
Key NonPawnZobrist(Board* board, Color color) {
  Key hash = 0ULL;

  for (Piece piece = WHITE_KNIGHT + color; piece <= BLACK_KING; piece += 2) {
    BitBoard pcs = board->pieces[piece];
    while (pcs)
      hash ^= ZOBRIST_PIECES[piece][PopLSB(&pcs)];
  }

  if (board->stm)
    hash ^= ZOBRIST_SIDE_KEY;

  return hash;
}

// Generate a minor piece Zobrist key, kings included, for both colors
Key MinorZobrist(Board* board) {
  Key hash = 0ULL;

  for (Piece piece = WHITE_KNIGHT; piece <= BLACK_KING; piece++) {
    if (TypeOf(piece) == ROOK || TypeOf(piece) == QUEEN)
      continue;

    BitBoard pcs = board->pieces[piece];
    while (pcs)
      hash ^= ZOBRIST_PIECES[piece][PopLSB(&pcs)];
  }

  if (board->stm)
    hash ^= ZOBRIST_SIDE_KEY;

  return hash;
}

// Generate a major piece Zobrist key, kings included, for both colors
Key MajorZobrist(Board* board) {
  Key hash = 0ULL;

  for (Piece piece = WHITE_ROOK; piece <= BLACK_KING; piece++) {
    BitBoard pcs = board->pieces[piece];
    while (pcs)
      hash ^= ZOBRIST_PIECES[piece][PopLSB(&pcs)];
  }

  if (board->stm)
    hash ^= ZOBRIST_SIDE_KEY;

  return hash;
}
