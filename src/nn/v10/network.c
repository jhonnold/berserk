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

#include "network.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../bits.h"
#include "../../board.h"
#include "../../move.h"
#include "../../movegen.h"
#include "../../util.h"

#define INCBIN_PREFIX
#define INCBIN_STYLE INCBIN_STYLE_CAMEL
#include "../../incbin.h"

INCBIN(Embed, EVALFILE);

static const int QUANTIZATION_PRECISION_IN  = 16;
static const int QUANTIZATION_PRECISION_OUT = 512;

static int16_t INPUT_WEIGHTS[N_FEATURES * N_HIDDEN] ALIGN;
static int16_t INPUT_BIASES[N_HIDDEN] ALIGN;
static int16_t OUTPUT_WEIGHTS[2 * N_HIDDEN] ALIGN;
static int32_t OUTPUT_BIAS;

#if defined(__AVX512F__)
#define UNROLL 512
#elif defined(__AVX2__)
#define UNROLL 256
#else
#define UNROLL 128
#endif

static const uint16_t KING_BUCKETS[64] = {15, 15, 14, 14, 14, 14, 15, 15, //
                                          15, 15, 14, 14, 14, 14, 15, 15, //
                                          13, 13, 12, 12, 12, 12, 13, 13, //
                                          13, 13, 12, 12, 12, 12, 13, 13, //
                                          11, 10, 9,  8,  8,  9,  10, 11, //
                                          11, 10, 9,  8,  8,  9,  10, 11, //
                                          7,  6,  5,  4,  4,  5,  6,  7,  //
                                          3,  2,  1,  0,  0,  1,  2,  3};

INLINE Bool MoveRequiresRefresh(Piece piece, Square from, Square to) {
  if (TypeOf(piece) != KING)
    return 0;

  if ((from & 4) != (to & 4))
    return 1;
  return KING_BUCKETS[from] != KING_BUCKETS[to];
}

INLINE int FeatureIdx(Piece piece, Square sq, Square kingsq, const Color view) {
  int oP     = 6 * ((piece ^ view) & 0x1) + TypeOf(piece);
  Square oK  = (7 * !(kingsq & 4)) ^ (56 * view) ^ kingsq;
  Square oSq = (7 * !(kingsq & 4)) ^ (56 * view) ^ sq;

  return KING_BUCKETS[oK] * 12 * 64 + oP * 64 + oSq;
}

typedef struct {
  int nr, na;
  int removals[2];
  int additions[2];
} NNUpdate;

INLINE void AddRemoval(int f, NNUpdate* updates) {
  updates->removals[updates->nr++] = f;
}

INLINE void AddAddition(int f, NNUpdate* updates) {
  updates->additions[updates->na++] = f;
}

// The features step's move changes, as the release gathered them while making the move
INLINE void MoveUpdates(NNUpdate* updates, const Accumulator* step, Board* board, const Color view) {
  const Move move   = step->move;
  const Color stm   = Moving(move) & 1;
  const Square king = LSB(PieceBB(board, KING, view));

  updates->nr = updates->na = 0;

  AddRemoval(FeatureIdx(Moving(move), From(move), king, view), updates);
  AddAddition(FeatureIdx(IsPromo(move) ? PromoPiece(move, stm) : Moving(move), To(move), king, view), updates);

  if (IsCap(move)) {
    const Square capSq = IsEP(move) ? To(move) - PawnDir(stm) : To(move);
    AddRemoval(FeatureIdx(step->captured, capSq, king, view), updates);
  }

  if (IsCas(move)) {
    AddRemoval(FeatureIdx(MakePiece(ROOK, stm), board->cr[CASTLING_ROOK[To(move)]], king, view), updates);
    AddAddition(FeatureIdx(MakePiece(ROOK, stm), CASTLE_ROOK_DEST[To(move)], king, view), updates);
  }
}

INLINE void ApplyFeature(acc_t* dest, acc_t* src, int f, const int add) {
  for (size_t c = 0; c < N_HIDDEN; c += UNROLL)
    for (size_t i = 0; i < UNROLL; i++)
      dest[i + c] = src[i + c] + (2 * add - 1) * INPUT_WEIGHTS[f * N_HIDDEN + i + c];
}

// Resets an accumulator from pieces on the board
void ResetAccumulator(Accumulator* dest, Board* board, const Color perspective) {
  const Square kingSq = LSB(PieceBB(board, KING, perspective));
  acc_t* values       = dest->values[perspective];

  memcpy(values, INPUT_BIASES, sizeof(acc_t) * N_HIDDEN);

  BitBoard occ = OccBB(board, BOTH);
  while (occ) {
    Square sq         = PopLSB(&occ);
    Piece pc          = board->squares[sq];
    const int feature = FeatureIdx(pc, sq, kingSq, perspective);

    for (int i = 0; i < N_HIDDEN; i++)
      values[i] += INPUT_WEIGHTS[feature * N_HIDDEN + i];
  }

  dest->correct[perspective] = 1;
}

void ResetRefreshTable(AccumulatorKingState* refreshTable) {
  for (size_t b = 0; b < 2 * 2 * N_KING_BUCKETS; b++) {
    AccumulatorKingState* state = refreshTable + b;

    memcpy(state->values, INPUT_BIASES, sizeof(acc_t) * N_HIDDEN);
    memset(state->pcs, 0, sizeof(BitBoard) * 12);
  }
}

// Refreshes an accumulator using a diff from the last known board state
// with proper king bucketing
void RefreshAccumulator(Accumulator* dest, Board* board, const Color perspective) {
  Square kingSq  = LSB(PieceBB(board, KING, perspective));
  int pBucket    = perspective == WHITE ? 0 : 2 * N_KING_BUCKETS;
  int kingBucket = KING_BUCKETS[kingSq ^ (56 * perspective)] + N_KING_BUCKETS * (File(kingSq) > 3);

  AccumulatorKingState* state = &board->refreshTable[pBucket + kingBucket];

  for (Piece pc = WHITE_PAWN; pc <= BLACK_KING; pc++) {
    BitBoard curr = board->pieces[pc];
    BitBoard prev = state->pcs[pc];

    BitBoard rem = prev & ~curr;
    BitBoard add = curr & ~prev;

    while (rem) {
      Square sq = PopLSB(&rem);
      ApplyFeature(state->values, state->values, FeatureIdx(pc, sq, kingSq, perspective), SUB);
    }

    while (add) {
      Square sq = PopLSB(&add);
      ApplyFeature(state->values, state->values, FeatureIdx(pc, sq, kingSq, perspective), ADD);
    }

    state->pcs[pc] = curr;
  }

  // Copy in state
  memcpy(dest->values[perspective], state->values, sizeof(acc_t) * N_HIDDEN);
  dest->correct[perspective] = 1;
}

static void ApplyUpdates(Accumulator* dest, Accumulator* step, Board* board, const Color view) {
  NNUpdate updates[1];
  MoveUpdates(updates, step, board, view);

  acc_t* output = dest->values[view];
  acc_t* prev   = step->values[view];

  ApplyFeature(output, prev, updates->removals[0], SUB);
  for (int i = 1; i < updates->nr; i++)
    ApplyFeature(output, output, updates->removals[i], SUB);

  for (int i = 0; i < updates->na; i++)
    ApplyFeature(output, output, updates->additions[i], ADD);
}

void ApplyLazyUpdates(Accumulator* live, Board* board, const Color view) {
  Accumulator* curr = live;
  while (!(--curr)->correct[view])
    ; // go back to the latest correct accumulator

  do {
    ApplyUpdates(curr + 1, curr, board, view);
    (curr + 1)->correct[view] = 1;
  } while (++curr != live);
}

Bool CanEfficientlyUpdate(Accumulator* live, const Color view) {
  Accumulator* curr = live;

  while (1) {
    curr--;

    Square from = From(curr->move) ^ (56 * view); // invert for black
    Square to   = To(curr->move) ^ (56 * view);   // invert for black
    Piece piece = Moving(curr->move);

    if ((piece & 1) == view && MoveRequiresRefresh(piece, from, to))
      return 0; // refresh only necessary for our view
    if (curr->correct[view])
      return 1;
  }
}

static int OutputLayer(acc_t* stm, acc_t* xstm) {
  int result = OUTPUT_BIAS;

  for (size_t c = 0; c < N_HIDDEN; c += UNROLL)
    for (size_t i = 0; i < UNROLL; i++)
      result += Max(stm[c + i], 0) * OUTPUT_WEIGHTS[c + i];

  for (size_t c = 0; c < N_HIDDEN; c += UNROLL)
    for (size_t i = 0; i < UNROLL; i++)
      result += Max(xstm[c + i], 0) * OUTPUT_WEIGHTS[c + i + N_HIDDEN];

  return result / QUANTIZATION_PRECISION_IN / QUANTIZATION_PRECISION_OUT;
}

int OutputBucket(Board* board) {
  (void) board;

  return 0;
}

Score Propagate(Accumulator* accumulator, const Color stm, const int bucket) {
  (void) bucket;

  return OutputLayer(accumulator->values[stm], accumulator->values[!stm]);
}

static const size_t NETWORK_SIZE = sizeof(int16_t) * N_FEATURES * N_HIDDEN + // input weights
                                   sizeof(int16_t) * N_HIDDEN +              // input biases
                                   sizeof(int16_t) * 2 * N_HIDDEN +          // output weights
                                   sizeof(int32_t);                          // output bias

INLINE void CopyData(const unsigned char* in) {
  size_t offset = 0;

  memcpy(INPUT_WEIGHTS, &in[offset], N_FEATURES * N_HIDDEN * sizeof(int16_t));
  offset += N_FEATURES * N_HIDDEN * sizeof(int16_t);
  memcpy(INPUT_BIASES, &in[offset], N_HIDDEN * sizeof(int16_t));
  offset += N_HIDDEN * sizeof(int16_t);
  memcpy(OUTPUT_WEIGHTS, &in[offset], 2 * N_HIDDEN * sizeof(int16_t));
  offset += 2 * N_HIDDEN * sizeof(int16_t);
  memcpy(&OUTPUT_BIAS, &in[offset], sizeof(int32_t));
}

void LoadDefaultNN(void) {
  if ((size_t) EmbedSize != NETWORK_SIZE) {
    fprintf(stderr,
            "embedded network is %u bytes, this engine reads %zu: build with EVALFILE=<network>\n",
            (unsigned) EmbedSize,
            NETWORK_SIZE);
    exit(1);
  }

  CopyData(EmbedData);
}

int LoadNetwork(char* path) {
  FILE* fin = fopen(path, "rb");
  if (fin == NULL) {
    printf("info string Unable to read file at %s\n", path);
    return 0;
  }

  uint8_t* data     = malloc(NETWORK_SIZE + 1);
  const size_t read = fread(data, sizeof(uint8_t), NETWORK_SIZE + 1, fin);
  fclose(fin);

  if (read != NETWORK_SIZE) {
    printf("info string Error reading file at %s\n", path);
    free(data);
    return 0;
  }

  CopyData(data);
  free(data);

  return 1;
}
