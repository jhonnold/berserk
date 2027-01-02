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

#include "threats.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../attacks.h"
#include "../../board.h"
#include "../../util.h"
#include "features.h"

int8_t THREAT_WEIGHTS[N_THREATS * N_HIDDEN] ALIGN;

int32_t THREAT_PAIR[10][12];
uint16_t THREAT_OFFSET[10][64];
BitBoard THREAT_EMPTY[10][64];

static BitBoard RAY_PASS[64][64];

BitBoard PAIR_BAND[64];
int32_t PAIR_TRI[96];

// Pawn on pawn is left to the pawn pairs
static const int MAP[5][6] = {
  {-1, 0, -1, 1, -1, -1}, // P
  {0, 1, 2, 3, 4, -1},    // N
  {0, 1, 2, 3, -1, -1},   // B
  {0, 1, 2, 3, -1, -1},   // R
  {0, 1, 2, 3, 4, -1},    // Q
};

static const int TARGETS[5] = {4, 10, 8, 8, 10};

static BitBoard EmptyAttacks(Color colour, PieceType pt, Square sq) {
  switch (pt) {
    case PAWN: return (sq >= 8 && sq < 56) ? GetPawnAttacks(sq, colour) : 0;
    case KNIGHT: return GetKnightAttacks(sq);
    case BISHOP: return GetBishopAttacks(sq, 0);
    case ROOK: return GetRookAttacks(sq, 0);
    default: return GetQueenAttacks(sq, 0);
  }
}

void InitThreats(void) {
  int next = 0;

  for (Color colour = 0; colour < 2; colour++) {
    for (PieceType pt = PAWN; pt <= QUEEN; pt++) {
      const int block = 5 * colour + pt;

      int pairs = 0;
      for (Square sq = 0; sq < 64; sq++) {
        THREAT_EMPTY[block][sq]  = EmptyAttacks(colour, pt, sq);
        THREAT_OFFSET[block][sq] = pairs;
        pairs += BitCount(THREAT_EMPTY[block][sq]);
      }

      for (int vc = 0; vc < 2; vc++) {
        for (PieceType vt = PAWN; vt <= KING; vt++) {
          const int class = MAP[pt][vt];
          if (class < 0) {
            THREAT_PAIR[block][6 * vc + vt] = -1;
            continue;
          }

          const int first                 = next + (vc * (TARGETS[pt] / 2) + class) * pairs;
          const Bool mutual               = pt == vt;
          THREAT_PAIR[block][6 * vc + vt] = (first << 1) | mutual;
        }
      }

      next += TARGETS[pt] * pairs;
    }
  }

  if (next != N_PIECE_THREATS) {
    fprintf(stderr, "threat layout has %d features, expected %d\n", next, N_PIECE_THREATS);
    exit(1);
  }

  for (Square sq = 0; sq < 64; sq++) {
    const BitBoard file = 0x0101010101010101ULL << (sq & 7);
    const BitBoard band = file | ((file << 1) & ~0x0101010101010101ULL) | ((file >> 1) & ~0x8080808080808080ULL);
    PAIR_BAND[sq]       = band & 0x00FFFFFFFFFFFF00ULL & ~Bit(sq);
  }

  for (int id = 0; id < 96; id++)
    PAIR_TRI[id] = N_PIECE_THREATS + id * (id - 1) / 2;

  for (int a = 0; a < 64; a++) {
    for (Square s = 0; s < 64; s++) {
      RAY_PASS[a][s] = 0;
      if (a == s)
        continue;

      const int dr = (s >> 3) - (a >> 3), df = (s & 7) - (a & 7);
      if (dr && df && abs(dr) != abs(df))
        continue;

      const int stepR = (dr > 0) - (dr < 0), stepF = (df > 0) - (df < 0);
      for (int r = (s >> 3) + stepR, f = (s & 7) + stepF; r >= 0 && r < 8 && f >= 0 && f < 8; r += stepR, f += stepF)
        RAY_PASS[a][s] |= Bit(8 * r + f);
    }
  }
}

void PieceThreats(Board* board, DirtyThreatList* list, Piece pc, Square s, Bool add) {
  const BitBoard occ     = OccBB(board, BOTH);
  const BitBoard kings   = board->pieces[WHITE_KING] | board->pieces[BLACK_KING];
  const BitBoard queens  = board->pieces[WHITE_QUEEN] | board->pieces[BLACK_QUEEN];
  const BitBoard diagSl  = board->pieces[WHITE_BISHOP] | board->pieces[BLACK_BISHOP] | queens;
  const BitBoard orthoSl = board->pieces[WHITE_ROOK] | board->pieces[BLACK_ROOK] | queens;

  const BitBoard sliders = (GetBishopAttacks(s, occ) & diagSl) | (GetRookAttacks(s, occ) & orthoSl);

  if (TypeOf(pc) != KING) {
    BitBoard out = PieceAttacks(pc, s, occ) & occ & ~kings & FeatureVictims(board, TypeOf(pc));
    while (out) {
      const Square to = PopLSB(&out);
      Push(list, pc, s, board->squares[to], to, add);
    }

    BitBoard in = sliders | (GetKnightAttacks(s) & (board->pieces[WHITE_KNIGHT] | board->pieces[BLACK_KNIGHT])) |
                  (GetPawnAttacks(s, WHITE) & board->pieces[BLACK_PAWN]) |
                  (GetPawnAttacks(s, BLACK) & board->pieces[WHITE_PAWN]);
    in &= FeatureAttackers(board, TypeOf(pc));
    while (in) {
      const Square from = PopLSB(&in);
      Push(list, board->squares[from], from, pc, s, add);
    }
  }

  BitBoard sl = sliders;
  while (sl) {
    const Square from   = PopLSB(&sl);
    const BitBoard past = RAY_PASS[from][s] & occ;
    if (!past)
      continue;

    const Square to      = from < s ? LSB(past) : MSB(past);
    const Piece victim   = board->squares[to];
    const Piece attacker = board->squares[from];
    if (TypeOf(victim) != KING && (TypeOf(victim) != QUEEN || TypeOf(attacker) == QUEEN))
      Push(list, attacker, from, victim, to, !add);
  }
}

int ActiveThreats(Board* board, const Color view, int* indices) {
  const BitBoard occ     = OccBB(board, BOTH);
  const BitBoard targets = occ & ~(PieceBB(board, KING, WHITE) | PieceBB(board, KING, BLACK));
  const int flip         = FeatureFlip(LSB(PieceBB(board, KING, view)), view);

  int n = 0;

  for (Piece pc = WHITE_PAWN; pc <= BLACK_QUEEN; pc++) {
    const BitBoard victims = targets & FeatureVictims(board, TypeOf(pc));

    BitBoard attackers = board->pieces[pc];
    while (attackers) {
      const Square from = PopLSB(&attackers);

      BitBoard t = PieceAttacks(pc, from, occ) & victims;
      while (t) {
        const Square to = PopLSB(&t);
        const int idx   = ThreatIdx(pc, from, board->squares[to], to, view, flip);
        if (idx >= 0) {
          __builtin_prefetch(&THREAT_WEIGHTS[(size_t) idx * N_HIDDEN]);
          indices[n++] = idx;
        }
      }
    }
  }

  const BitBoard black = PieceBB(board, PAWN, BLACK);
  BitBoard rest        = PieceBB(board, PAWN, WHITE) | black;
  while (rest) {
    const int a  = PopLSB(&rest);
    const int ia = PairId((black >> a) & 1, a, view, flip);

    BitBoard partners = PAIR_BAND[a] & rest;
    while (partners) {
      const int b   = PopLSB(&partners);
      const int idx = PairIdx(ia, PairId((black >> b) & 1, b, view, flip));
      __builtin_prefetch(&THREAT_WEIGHTS[(size_t) idx * N_HIDDEN]);
      indices[n++] = idx;
    }
  }

  return n;
}
