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

#ifndef EVAL_H
#define EVAL_H

#include <stdlib.h>

#include "types.h"
#include "util.h"
#include "weights.h"

#define EVAL_UNKNOWN 2046

// TUNE builds also count each eval term into C for the tuner
#ifdef TUNE
#define TUNING 1
#else
#define TUNING 0
#endif

// HCE scores are already on a 100cp scale, so printing leaves them as they are
INLINE double Normalize(Score s) {
  return s;
}

INLINE Score ClampEval(Score eval) {
  return Min(EVAL_UNKNOWN - 1, Max(-EVAL_UNKNOWN + 1, eval));
}

typedef struct {
  BitBoard passedPawns;
  BitBoard openFiles;
  int kingSq[2];
  BitBoard kingArea[2];
  BitBoard attacks[2][6];
  BitBoard allAttacks[2];
  BitBoard twoAttacks[2];
  Score ksAttackWeight[2];
  int ksAttackerCount[2];
  BitBoard mobilitySquares[2];
  BitBoard outposts[2];
} EvalData;

// eval term counts for the coefficient based tuner, filled when built with TUNE
typedef struct {
  int8_t pieces[5];
  int8_t psqt[6][2][32];
  int8_t bishopPair;

  int8_t knightPostPsqt[12];
  int8_t bishopPostPsqt[12];

  int8_t knightMobilities[9];
  int8_t bishopMobilities[14];
  int8_t rookMobilities[15];
  int8_t queenMobilities[28];
  int8_t kingMobilities[9];

  int8_t minorBehindPawn;
  int8_t knightPostReachable;
  int8_t bishopPostReachable;
  int8_t bishopTrapped;
  int8_t rookTrapped;
  int8_t badBishopPawns;
  int8_t dragonBishop;
  int8_t rookOpenFileOffset;
  int8_t rookOpenFile;
  int8_t rookSemiOpen;
  int8_t rookToOpen;
  int8_t queenOppositeRook;
  int8_t queenRookBattery;

  int8_t defendedPawns;
  int8_t doubledPawns;
  int8_t isolatedPawns[4];
  int8_t openIsolatedPawns;
  int8_t backwardsPawns;
  int8_t connectedPawn[4][8];
  int8_t candidatePasser[8];
  int8_t candidateEdgeDistance;

  int8_t passedPawn[8];
  int8_t passedPawnEdgeDistance;
  int8_t passedPawnKingProximity;
  int8_t passedPawnAdvance[5];
  int8_t passedPawnEnemySliderBehind;
  int8_t passedPawnSqRule;
  int8_t passedPawnUnsupported;
  int8_t passedPawnOutsideVKnight;

  int8_t knightThreats[6];
  int8_t bishopThreats[6];
  int8_t rookThreats[6];
  int8_t kingThreat;
  int8_t pawnThreat;
  int8_t pawnPushThreat;
  int8_t pawnPushThreatPinned;
  int8_t hangingThreat;
  int8_t knightCheckQueen;
  int8_t bishopCheckQueen;
  int8_t rookCheckQueen;

  int16_t space;

  int16_t imbalance[5][5];

  int8_t pawnShelter[4][8];
  int8_t pawnStorm[4][8];
  int8_t blockedPawnStorm[8];
  int8_t castlingRights;

  int8_t complexPawns;
  int8_t complexPawnsBothSides;
  int8_t complexOffset;

  int ks;
  int danger[2];
  int8_t ksAttackerCount[2];
  int8_t ksAttackerWeights[2][5];
  int8_t ksWeakSqs[2];
  int8_t ksPinned[2];
  int8_t ksKnightCheck[2];
  int8_t ksBishopCheck[2];
  int8_t ksRookCheck[2];
  int8_t ksQueenCheck[2];
  int8_t ksUnsafeCheck[2];
  int8_t ksEnemyQueen[2];
  int8_t ksKnightDefense[2];

  int8_t ss;
} EvalCoeffs;

extern EvalCoeffs C;
extern const int cs[2]; // +1 for white, -1 for black, the sign of a side's coefficients

extern const int PHASE_VALUES[6];
extern const int MAX_SCALE;

extern const int STATIC_MATERIAL_VALUE[7];

int Scale(Board* board, Color ss);
int GetPhase(Board* board);

TaperedScore MaterialValue(Board* board, Color side);
void SetContempt(Score* dest, Color stm);
Score Evaluate(Board* board, ThreadData* thread);
void EvaluateTrace(Board* board);

#endif
