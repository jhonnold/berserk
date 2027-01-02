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

#ifndef THREATS_H
#define THREATS_H

#include "../../attacks.h"
#include "../../bits.h"
#include "../../board.h"
#include "../../types.h"
#include "../../util.h"
#include "defs.h"

// from | to << 8 | attacker << 16 | victim << 20 | add << 31
INLINE Square DirtyFrom(uint32_t d) {
  return d & 63;
}

INLINE Square DirtyTo(uint32_t d) {
  return (d >> 8) & 63;
}

INLINE Piece DirtyAttacker(uint32_t d) {
  return (d >> 16) & 15;
}

INLINE Piece DirtyVictim(uint32_t d) {
  return (d >> 20) & 15;
}

INLINE Bool DirtyAdd(uint32_t d) {
  return d >> 31;
}

extern int8_t THREAT_WEIGHTS[N_THREATS * N_HIDDEN];

extern int32_t THREAT_PAIR[10][12];
extern uint16_t THREAT_OFFSET[10][64];
extern BitBoard THREAT_EMPTY[10][64];
extern BitBoard PAIR_BAND[64];
extern int32_t PAIR_TRI[96];

void InitThreats(void);

int ActiveThreats(Board* board, const Color view, int* indices);

INLINE int ThreatIdx(Piece attacker, Square from, Piece victim, Square to, const Color view, const int flip) {
  const int block = 5 * ((attacker ^ view) & 1) + (attacker >> 1);
  const int rel   = 6 * ((victim ^ view) & 1) + (victim >> 1);
  const int32_t e = THREAT_PAIR[block][rel];

  from ^= flip;
  to ^= flip;

  if (e < 0 || ((e & 1) && from < to))
    return -1;

  return (e >> 1) + THREAT_OFFSET[block][from] + BitCount(THREAT_EMPTY[block][from] & (Bit(to) - 1));
}

// A pawn's id among the 96: colour relative to the view, square in its frame
INLINE int PairId(Color colour, Square sq, const Color view, const int flip) {
  return 48 * (colour ^ view) + (sq ^ flip) - 8;
}

INLINE int PairIdx(int a, int b) {
  return a > b ? PAIR_TRI[a] + b : PAIR_TRI[b] + a;
}

typedef struct {
  uint32_t* dirty;
  int n;
} DirtyThreatList;

INLINE void Push(DirtyThreatList* list, Piece attacker, Square from, Piece victim, Square to, Bool add) {
  list->dirty[list->n++] = from | (to << 8) | (attacker << 16) | (victim << 20) | ((uint32_t) add << 31);
}

// GetPieceAttacks plus pawns; never called for a king
INLINE BitBoard PieceAttacks(Piece pc, Square sq, BitBoard occ) {
  return TypeOf(pc) == PAWN ? GetPawnAttacks(sq, pc & 1) : GetPieceAttacks(sq, occ, TypeOf(pc));
}

// MAP as bitboards: the pieces a pt can threaten, and the pieces that can threaten a pt
INLINE BitBoard FeatureVictims(Board* board, PieceType pt) {
  const BitBoard queens = PieceBB(board, QUEEN, WHITE) | PieceBB(board, QUEEN, BLACK);
  if (pt == PAWN)
    return PieceBB(board, KNIGHT, WHITE) | PieceBB(board, KNIGHT, BLACK) | PieceBB(board, ROOK, WHITE) |
           PieceBB(board, ROOK, BLACK);
  if (pt == BISHOP || pt == ROOK)
    return ~queens;
  return ~0ULL;
}

INLINE BitBoard FeatureAttackers(Board* board, PieceType pt) {
  if (pt == PAWN || pt == BISHOP)
    return ~(PieceBB(board, PAWN, WHITE) | PieceBB(board, PAWN, BLACK));
  if (pt == QUEEN)
    return PieceBB(board, KNIGHT, WHITE) | PieceBB(board, KNIGHT, BLACK) | PieceBB(board, QUEEN, WHITE) |
           PieceBB(board, QUEEN, BLACK);
  return ~0ULL;
}

// The threats a piece on s takes part in, pushed as add. Neither the piece on s
// nor its occupancy bit changes the result, so this runs on either side of the flip.
// Not inlined: it has eight call sites in MakeMoveUpdate.
void PieceThreats(Board* board, DirtyThreatList* list, Piece pc, Square s, Bool add);

// A capture: occupancy is unchanged, so no lines open or close
INLINE void SwapThreats(Board* board, DirtyThreatList* list, Piece old, Piece new, Square s) {
  const BitBoard occ   = OccBB(board, BOTH);
  const BitBoard kings = board->pieces[WHITE_KING] | board->pieces[BLACK_KING];

  const BitBoard in = AttacksToSquare(board, s, occ) & ~kings;

  BitBoard out = PieceAttacks(old, s, occ) & occ & ~kings & FeatureVictims(board, TypeOf(old));
  while (out) {
    const Square to = PopLSB(&out);
    Push(list, old, s, board->squares[to], to, SUB);
  }

  BitBoard inOld = in & FeatureAttackers(board, TypeOf(old));
  while (inOld) {
    const Square from = PopLSB(&inOld);
    Push(list, board->squares[from], from, old, s, SUB);
  }

  if (TypeOf(new) != KING) {
    BitBoard inNew = in & FeatureAttackers(board, TypeOf(new));
    while (inNew) {
      const Square from = PopLSB(&inNew);
      Push(list, board->squares[from], from, new, s, ADD);
    }

    out = PieceAttacks(new, s, occ) & occ & ~kings & FeatureVictims(board, TypeOf(new));
    while (out) {
      const Square to = PopLSB(&out);
      Push(list, new, s, board->squares[to], to, ADD);
    }
  }
}

#endif
