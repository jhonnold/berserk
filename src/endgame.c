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

#include "endgame.h"

#include <assert.h>
#include <stdlib.h>

#include "bits.h"
#include "board.h"
#include "eval.h"
#include "search.h"
#include "util.h"

static const uint8_t kpkResults[2 * 64 * 64 * 24 / 8] = {
#include "kpk.h"
};

static const int WINNING_ENDGAME = 10000;

// The following KPK code is modified for my use from Cheng (as is the dataset)
static uint8_t GetKPKBit(uint32_t bit) {
  return (uint8_t) (kpkResults[bit >> 3] & (1U << (bit & 7)));
}

static uint32_t KPKIndex(Square ssKing, Square wsKing, Square p, Color stm) {
  int f = File(p);
  int x = f > 3 ? 7 : 0;

  ssKing ^= x;
  wsKing ^= x;
  p ^= x;
  f ^= x;

  uint32_t pawn = (((p & 0x38) - 8) >> 1) | f;

  return (uint32_t) ssKing | ((uint32_t) wsKing << 6) | ((uint32_t) stm << 12) | ((uint32_t) pawn << 13);
}

static uint8_t KPKDraw(Color ss, Square ssKing, Square wsKing, Square p, Color stm) {
  uint32_t x   = (ss == WHITE) ? 0u : 0x38u;
  uint32_t idx = KPKIndex(ssKing ^ x, wsKing ^ x, p ^ x, ss ^ stm);

  return GetKPKBit(idx);
}

// Returns an offset for getting king's close
// and pushing to corner
static int Push(Board* board, Color ss) {
  int s = 0;

  int ssKingSq = LSB(PieceBB(board, KING, ss));
  int wsKingSq = LSB(PieceBB(board, KING, 1 - ss));

  s -= Distance(ssKingSq, wsKingSq) * 25;

  int wsKingRank = Rank(wsKingSq) > 3 ? 7 - Rank(wsKingSq) : Rank(wsKingSq);
  s -= wsKingRank * 15;

  int wsKingFile = File(wsKingSq) > 3 ? 7 - File(wsKingSq) : File(wsKingSq);
  s -= wsKingFile * 15;

  return s;
}

static int StaticMaterialScore(Color side, Board* board) {
  int s = 0;
  for (int p = MakePiece(PAWN, side); p <= MakePiece(QUEEN, side); p += 2)
    s += BitCount(board->pieces[p]) * STATIC_MATERIAL_VALUE[TypeOf(p)];

  return s;
}

Score EvaluateKXK(Board* board) {
  if (board->pieces[WHITE_QUEEN] | board->pieces[BLACK_QUEEN] | board->pieces[WHITE_ROOK] | board->pieces[BLACK_ROOK]) {
    int ss = (board->pieces[WHITE_QUEEN] | board->pieces[WHITE_ROOK]) ? WHITE : BLACK;
    return ss == board->stm ? WINNING_ENDGAME + Push(board, ss) : -WINNING_ENDGAME - Push(board, ss);
  } else if (board->pieces[WHITE_PAWN] | board->pieces[BLACK_PAWN]) {
    int eval = WINNING_ENDGAME - 1000; // don't want the engine to not queen
    int ss   = board->pieces[WHITE_PAWN] ? WHITE : BLACK;

    int ssKingSq = LSB(PieceBB(board, KING, ss));
    int wsKingSq = LSB(PieceBB(board, KING, 1 - ss));
    int pawnSq   = LSB(PieceBB(board, PAWN, ss));

    if (KPKDraw(ss, ssKingSq, wsKingSq, pawnSq, board->stm))
      return 0;

    // offset eval based on how far king is away from queen sq/pawn distance from queen sq
    int queenSq = ss == WHITE ? File(pawnSq) : File(pawnSq) + A1;
    eval -= 10 * Distance(pawnSq, queenSq);
    eval -= Distance(ssKingSq, queenSq);

    return ss == board->stm ? eval : -eval;
  }

  return UNKNOWN;
}

Score EvaluateMaterialOnlyEndgame(Board* board) {
  int whiteMaterial   = StaticMaterialScore(WHITE, board);
  int whitePieceCount = BitCount(OccBB(board, WHITE));

  int blackMaterial   = StaticMaterialScore(BLACK, board);
  int blackPieceCount = BitCount(OccBB(board, BLACK));

  int ss = whiteMaterial >= blackMaterial ? WHITE : BLACK;

  if (!whiteMaterial || !blackMaterial) {
    return ss == board->stm ? WINNING_ENDGAME + Push(board, ss) : -WINNING_ENDGAME - Push(board, ss);
  } else {
    int ssMaterial   = ss == WHITE ? whiteMaterial : blackMaterial;
    int wsMaterial   = ss == WHITE ? blackMaterial : whiteMaterial;
    int ssPieceCount = ss == WHITE ? whitePieceCount : blackPieceCount;
    int wsPieceCount = ss == WHITE ? blackPieceCount : whitePieceCount;

    int materialDiff = ssMaterial - wsMaterial;
    int eval         = materialDiff + Push(board, ss);

    if (ssPieceCount <= wsPieceCount + 1 && materialDiff <= STATIC_MATERIAL_VALUE[BISHOP]) {
      if (ssMaterial >= STATIC_MATERIAL_VALUE[ROOK] + STATIC_MATERIAL_VALUE[BISHOP])
        eval /= 4;
      else
        eval /= 8;
    }

    return ss == board->stm ? eval : -eval;
  }
}
