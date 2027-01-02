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

static const int QUANTIZATION_PRECISION_IN  = 32;
static const int QUANTIZATION_PRECISION_OUT = 512;

static int16_t INPUT_WEIGHTS[N_FEATURES * N_HIDDEN] ALIGN;
static int16_t INPUT_BIASES[N_HIDDEN] ALIGN;
static int16_t OUTPUT_WEIGHTS[2 * N_HIDDEN] ALIGN;
static int32_t OUTPUT_BIAS;

static const int8_t PSQT[] = {0,  1,  2,  3,  3,  2,  1,  0,  4,  5,  6,  7,  7,  6,  5,  4,  8,  9,  10, 11, 11, 10,
                              9,  8,  12, 13, 14, 15, 15, 14, 13, 12, 16, 17, 18, 19, 19, 18, 17, 16, 20, 21, 22, 23,
                              23, 22, 21, 20, 24, 25, 26, 27, 27, 26, 25, 24, 28, 29, 30, 31, 31, 30, 29, 28};

INLINE int KingIdx(Square k, Square s) {
  return (k & 4) == (s & 4);
}

INLINE Bool MoveRequiresRefresh(Piece piece, Square from, Square to) {
  return TypeOf(piece) == KING && (from & 4) != (to & 4);
}

INLINE int FeatureIdx(Piece piece, Square sq, Square kingsq, const Color view) {
  const int pc = TypeOf(piece) + 6 * ((piece & 1) != view);

  return pc * 64 + KingIdx(kingsq, sq) * 32 + PSQT[sq ^ (view == WHITE ? 56 : 0)];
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

// There is no refresh table, a refresh is a full reset
void ResetRefreshTable(AccumulatorKingState* refreshTable) {
  (void) refreshTable;
}

void RefreshAccumulator(Accumulator* dest, Board* board, const Color perspective) {
  ResetAccumulator(dest, board, perspective);
}

static void ApplyUpdates(Accumulator* dest, const Accumulator* step, Board* board, const Color view) {
  NNUpdate updates[1];
  MoveUpdates(updates, step, board, view);

  acc_t* output     = dest->values[view];
  const acc_t* prev = step->values[view];

  for (int j = 0; j < N_HIDDEN; j++)
    output[j] = prev[j] - INPUT_WEIGHTS[updates->removals[0] * N_HIDDEN + j];

  for (int i = 1; i < updates->nr; i++)
    for (int j = 0; j < N_HIDDEN; j++)
      output[j] -= INPUT_WEIGHTS[updates->removals[i] * N_HIDDEN + j];

  for (int i = 0; i < updates->na; i++)
    for (int j = 0; j < N_HIDDEN; j++)
      output[j] += INPUT_WEIGHTS[updates->additions[i] * N_HIDDEN + j];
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

#if defined(__AVX2__)
static const size_t WIDTH  = sizeof(__m256i) / sizeof(int16_t);
static const size_t CHUNKS = N_HIDDEN / WIDTH;

static int OutputLayer(acc_t* stmAccumulator, acc_t* xstmAccumulator) {
  int result = OUTPUT_BIAS * QUANTIZATION_PRECISION_IN;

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
  int result = OUTPUT_BIAS * QUANTIZATION_PRECISION_IN;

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
  int result = OUTPUT_BIAS * QUANTIZATION_PRECISION_IN;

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

// The file is a 12 byte header and then float weights, which are quantised here
static const size_t HEADER_SIZE  = 12;
static const size_t NETWORK_SIZE = 12 +                                    // header
                                   sizeof(float) * N_FEATURES * N_HIDDEN + // input weights
                                   sizeof(float) * N_HIDDEN +              // input biases
                                   sizeof(float) * 2 * N_HIDDEN +          // output weights
                                   sizeof(float);                          // output bias

INLINE int32_t LoadWeight(float v, int precision) {
  return round(v * precision);
}

static void CopyData(const unsigned char* in) {
  const float* data = (const float*) (in + HEADER_SIZE);

  for (int j = 0; j < N_FEATURES * N_HIDDEN; j++)
    INPUT_WEIGHTS[j] = LoadWeight(*data++, QUANTIZATION_PRECISION_IN);

  for (int j = 0; j < N_HIDDEN; j++)
    INPUT_BIASES[j] = LoadWeight(*data++, QUANTIZATION_PRECISION_IN);

  for (int j = 0; j < N_HIDDEN * 2; j++)
    OUTPUT_WEIGHTS[j] = LoadWeight(*data++, QUANTIZATION_PRECISION_OUT);

  OUTPUT_BIAS = round(*data++ * QUANTIZATION_PRECISION_OUT);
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
