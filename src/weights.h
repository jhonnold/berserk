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

#ifndef WEIGHTS_H
#define WEIGHTS_H

#include "board.h"
#include "types.h"
#include "util.h"

// S() packs an mg and eg pair; a macro so the weight tables can use it as a constant
#define S(mg, eg) ((int) ((unsigned int) (eg) << 16) + (mg))

INLINE Score ScoreMG(TaperedScore s) {
  return (int16_t) (uint16_t) (unsigned) s;
}

INLINE Score ScoreEG(TaperedScore s) {
  return (int16_t) (uint16_t) ((unsigned) (s + 0x8000) >> 16);
}

// index into the 32 square (left/right mirrored) weight tables
INLINE int PsqtIdx(Square sq) {
  return (Rank(sq) << 2) + (File(sq) > 3 ? File(sq) ^ 7 : File(sq));
}

extern const int MIRROR[64];
extern TaperedScore PSQT[12][2][64];
extern TaperedScore KNIGHT_POSTS[2][64];
extern TaperedScore BISHOP_POSTS[2][64];

extern const TaperedScore MATERIAL_VALUES[7];
extern const TaperedScore BISHOP_PAIR;

extern const TaperedScore PAWN_PSQT[2][32];
extern const TaperedScore KNIGHT_PSQT[2][32];
extern const TaperedScore BISHOP_PSQT[2][32];
extern const TaperedScore ROOK_PSQT[2][32];
extern const TaperedScore QUEEN_PSQT[2][32];
extern const TaperedScore KING_PSQT[2][32];

extern const TaperedScore KNIGHT_POST_PSQT[12];
extern const TaperedScore BISHOP_POST_PSQT[12];

extern const TaperedScore KNIGHT_MOBILITIES[9];
extern const TaperedScore BISHOP_MOBILITIES[14];
extern const TaperedScore ROOK_MOBILITIES[15];
extern const TaperedScore QUEEN_MOBILITIES[28];
extern const TaperedScore KING_MOBILITIES[9];

extern const TaperedScore MINOR_BEHIND_PAWN;
extern const TaperedScore KNIGHT_OUTPOST_REACHABLE;
extern const TaperedScore BISHOP_OUTPOST_REACHABLE;
extern const TaperedScore BISHOP_TRAPPED;
extern const TaperedScore ROOK_TRAPPED;
extern const TaperedScore BAD_BISHOP_PAWNS;
extern const TaperedScore DRAGON_BISHOP;
extern const TaperedScore ROOK_OPEN_FILE_OFFSET;
extern const TaperedScore ROOK_OPEN_FILE;
extern const TaperedScore ROOK_SEMI_OPEN;
extern const TaperedScore ROOK_TO_OPEN;
extern const TaperedScore QUEEN_OPPOSITE_ROOK;
extern const TaperedScore QUEEN_ROOK_BATTERY;

extern const TaperedScore DEFENDED_PAWN;
extern const TaperedScore DOUBLED_PAWN;
extern const TaperedScore ISOLATED_PAWN[4];
extern const TaperedScore OPEN_ISOLATED_PAWN;
extern const TaperedScore BACKWARDS_PAWN;
extern const TaperedScore CONNECTED_PAWN[4][8];
extern const TaperedScore CANDIDATE_PASSER[8];
extern const TaperedScore CANDIDATE_EDGE_DISTANCE;

extern const TaperedScore PASSED_PAWN[8];
extern const TaperedScore PASSED_PAWN_ADVANCE_DEFENDED[5];
extern const TaperedScore PASSED_PAWN_EDGE_DISTANCE;
extern const TaperedScore PASSED_PAWN_KING_PROXIMITY;
extern const TaperedScore PASSED_PAWN_ENEMY_SLIDER_BEHIND;
extern const TaperedScore PASSED_PAWN_SQ_RULE;
extern const TaperedScore PASSED_PAWN_UNSUPPORTED;
extern const TaperedScore PASSED_PAWN_OUTSIDE_V_KNIGHT;

extern const TaperedScore KNIGHT_THREATS[6];
extern const TaperedScore BISHOP_THREATS[6];
extern const TaperedScore ROOK_THREATS[6];
extern const TaperedScore KING_THREAT;
extern const TaperedScore PAWN_THREAT;
extern const TaperedScore PAWN_PUSH_THREAT;
extern const TaperedScore PAWN_PUSH_THREAT_PINNED;
extern const TaperedScore HANGING_THREAT;
extern const TaperedScore KNIGHT_CHECK_QUEEN;
extern const TaperedScore BISHOP_CHECK_QUEEN;
extern const TaperedScore ROOK_CHECK_QUEEN;

extern const Score SPACE;

extern const TaperedScore IMBALANCE[5][5];

extern const TaperedScore PAWN_SHELTER[4][8];
extern const TaperedScore PAWN_STORM[4][8];
extern const TaperedScore BLOCKED_PAWN_STORM[8];
extern const TaperedScore CAN_CASTLE;

extern const Score COMPLEXITY_PAWNS;
extern const Score COMPLEXITY_PAWNS_BOTH_SIDES;
extern const Score COMPLEXITY_OFFSET;

extern const Score KS_ATTACKER_WEIGHTS[5];
extern const Score KS_PINNED;
extern const Score KS_WEAK_SQS;
extern const Score KS_KNIGHT_CHECK;
extern const Score KS_BISHOP_CHECK;
extern const Score KS_ROOK_CHECK;
extern const Score KS_QUEEN_CHECK;
extern const Score KS_UNSAFE_CHECK;
extern const Score KS_ENEMY_QUEEN;
extern const Score KS_KNIGHT_DEFENSE;

extern const Score TEMPO;

void InitPSQT(void);

#endif
