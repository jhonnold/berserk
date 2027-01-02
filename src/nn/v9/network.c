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

#if defined(__SSE2__)
#include <immintrin.h>
#endif

static const int QUANTIZATION_PRECISION_IN  = 16;
static const int QUANTIZATION_PRECISION_OUT = 512;

static int16_t INPUT_WEIGHTS[N_FEATURES * N_HIDDEN] ALIGN;
static int16_t INPUT_BIASES[N_HIDDEN] ALIGN;
static int16_t OUTPUT_WEIGHTS[2 * N_HIDDEN] ALIGN;
static int32_t OUTPUT_BIAS;

static const uint16_t KING_BUCKETS[64] = {
  7, 7, 7, 7, 7, 7, 7, 7, //
  7, 7, 7, 7, 7, 7, 7, 7, //
  6, 6, 6, 6, 6, 6, 6, 6, //
  6, 6, 6, 6, 6, 6, 6, 6, //
  5, 5, 4, 4, 4, 4, 5, 5, //
  5, 5, 4, 4, 4, 4, 5, 5, //
  3, 2, 1, 0, 0, 1, 2, 3, //
  3, 2, 1, 0, 0, 1, 2, 3, //
};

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

INLINE void ApplyFeature(int16_t* dest, int16_t* src, int f, const int add) {
  for (int i = 0; i < N_HIDDEN; i++)
    dest[i] = src[i] + (2 * add - 1) * INPUT_WEIGHTS[f * N_HIDDEN + i];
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

#if defined(__AVX512F__)
static const size_t WIDTH  = sizeof(__m512i) / sizeof(int16_t);
static const size_t CHUNKS = N_HIDDEN / WIDTH;

static int OutputLayer(acc_t* stmAccumulator, acc_t* xstmAccumulator) {
  int result = OUTPUT_BIAS;

  const __m512i zero = _mm512_setzero_si512();
  __m512i s0         = _mm512_setzero_si512();
  __m512i s1         = _mm512_setzero_si512();

  __m512i* stm     = (__m512i*) stmAccumulator;
  __m512i* xstm    = (__m512i*) xstmAccumulator;
  __m512i* weights = (__m512i*) OUTPUT_WEIGHTS;

  for (size_t j = 0; j < CHUNKS; j++) {
    const __m512i ac0 = _mm512_max_epi16(stm[j], zero);
    const __m512i ac1 = _mm512_max_epi16(xstm[j], zero);

    s0 = _mm512_add_epi32(s0, _mm512_madd_epi16(ac0, weights[j]));
    s1 = _mm512_add_epi32(s1, _mm512_madd_epi16(ac1, weights[j + CHUNKS]));
  }

  const __m512i r16 = _mm512_add_epi32(s0, s1);
  const __m256i r8  = _mm256_add_epi32(_mm512_castsi512_si256(r16), _mm512_extracti32x8_epi32(r16, 1));
  const __m128i r4  = _mm_add_epi32(_mm256_castsi256_si128(r8), _mm256_extractf128_si256(r8, 1));
  const __m128i r2  = _mm_add_epi32(r4, _mm_srli_si128(r4, 8));
  const __m128i r1  = _mm_add_epi32(r2, _mm_srli_si128(r2, 4));

  result += _mm_cvtsi128_si32(r1);
  return result / QUANTIZATION_PRECISION_IN / QUANTIZATION_PRECISION_OUT;
}
#elif defined(__AVX2__)
static const size_t WIDTH  = sizeof(__m256i) / sizeof(int16_t);
static const size_t CHUNKS = N_HIDDEN / WIDTH;

static int OutputLayer(acc_t* stmAccumulator, acc_t* xstmAccumulator) {
  int result = OUTPUT_BIAS;

  const __m256i zero = _mm256_setzero_si256();
  __m256i s0         = _mm256_setzero_si256();
  __m256i s1         = _mm256_setzero_si256();

  __m256i* stm     = (__m256i*) stmAccumulator;
  __m256i* xstm    = (__m256i*) xstmAccumulator;
  __m256i* weights = (__m256i*) OUTPUT_WEIGHTS;

  for (size_t j = 0; j < CHUNKS; j++) {
    const __m256i ac0 = _mm256_max_epi16(stm[j], zero);
    const __m256i ac1 = _mm256_max_epi16(xstm[j], zero);

    s0 = _mm256_add_epi32(s0, _mm256_madd_epi16(ac0, weights[j]));
    s1 = _mm256_add_epi32(s1, _mm256_madd_epi16(ac1, weights[j + CHUNKS]));
  }

  const __m256i r8 = _mm256_add_epi32(s0, s1);
  const __m128i r4 = _mm_add_epi32(_mm256_castsi256_si128(r8), _mm256_extractf128_si256(r8, 1));
  const __m128i r2 = _mm_add_epi32(r4, _mm_srli_si128(r4, 8));
  const __m128i r1 = _mm_add_epi32(r2, _mm_srli_si128(r2, 4));

  result += _mm_cvtsi128_si32(r1);
  return result / QUANTIZATION_PRECISION_IN / QUANTIZATION_PRECISION_OUT;
}
#elif defined(__SSE2__)
static const size_t WIDTH  = sizeof(__m128i) / sizeof(int16_t);
static const size_t CHUNKS = N_HIDDEN / WIDTH;

static int OutputLayer(acc_t* stmAccumulator, acc_t* xstmAccumulator) {
  int result = OUTPUT_BIAS;

  const __m128i zero = _mm_setzero_si128();
  __m128i s0         = _mm_setzero_si128();
  __m128i s1         = _mm_setzero_si128();

  __m128i* stm     = (__m128i*) stmAccumulator;
  __m128i* xstm    = (__m128i*) xstmAccumulator;
  __m128i* weights = (__m128i*) OUTPUT_WEIGHTS;

  for (size_t j = 0; j < N_HIDDEN / 8; j++) {
    const __m128i ac0 = _mm_max_epi16(stm[j], zero);
    const __m128i ac1 = _mm_max_epi16(xstm[j], zero);

    s0 = _mm_add_epi32(s0, _mm_madd_epi16(ac0, weights[j]));
    s1 = _mm_add_epi32(s1, _mm_madd_epi16(ac1, weights[j + CHUNKS]));
  }

  const __m128i r4 = _mm_add_epi32(s0, s1);
  const __m128i r2 = _mm_add_epi32(r4, _mm_srli_si128(r4, 8));
  const __m128i r1 = _mm_add_epi32(r2, _mm_srli_si128(r2, 4));

  result += _mm_cvtsi128_si32(r1);
  return result / QUANTIZATION_PRECISION_IN / QUANTIZATION_PRECISION_OUT;
}
#else
static int OutputLayer(acc_t* stm, acc_t* xstm) {
  int result = OUTPUT_BIAS;

  for (int i = 0; i < N_HIDDEN; i++) {
    result += Max(stm[i], 0) * OUTPUT_WEIGHTS[i];
    result += Max(xstm[i], 0) * OUTPUT_WEIGHTS[i + N_HIDDEN];
  }

  return result / QUANTIZATION_PRECISION_IN / QUANTIZATION_PRECISION_OUT;
}
#endif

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
