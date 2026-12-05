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

#ifndef TUNE_H
#define TUNE_H

// Every SPSA-tunable search constant: INT/FLOAT(NAME, default, min, max).
// Normal builds compile each one to a constant. With SPSA=1 each becomes a
// global variable exposed as a UCI option, and the "spsa" command prints the
// OpenBench SPSA inputs. Ranges are 0..2v (-2|v|..2|v| when negative) unless
// a value must stay inside a bound (divisors > 0, time fractions < 1).
#define TUNABLES(INT, FLOAT)                     \
  /* reduction and pruning tables */             \
  FLOAT(LMR_BASE, 0.8586, -0.5, 2.5)           \
  FLOAT(LMR_DIV, 1.9109, 1.5, 2.6)               \
  FLOAT(LMR_BASE_NOISY, 0.2212, -1.0, 2.0)    \
  FLOAT(LMR_DIV_NOISY, 1.9678, 1.5, 3.0)         \
  FLOAT(LMP_BASE, 1.3715, 0.5, 2.5)              \
  FLOAT(LMP_SCALE, 0.2294, 0.15, 0.6)            \
  FLOAT(LMP_IMP_BASE, 1.7116, 1.0, 3.0)          \
  FLOAT(LMP_IMP_SCALE, 0.8910, 0.5, 1.4)         \
  FLOAT(SEE_QUIET, 13.5612, 8.0, 20.0)           \
  FLOAT(SEE_NOISY, 97.7188, 60.0, 160.0)         \
                                                 \
  /* time management */                          \
  FLOAT(TM_ALLOC_TIME, 0.4193, 0.0, 0.8386)      \
  FLOAT(TM_ALLOC_TOTAL, 0.0575, 0.0, 0.1150)     \
  FLOAT(TM_MAX_TIME, 0.9221, 0.0, 0.9500)        \
  FLOAT(TM_MAX_ALLOC, 5.9280, 0.0, 11.8560)      \
  FLOAT(TM_STABILITY_BASE, 1.3110, 0.0, 2.6220)  \
  FLOAT(TM_STABILITY_SCALE, 0.0533, 0.0, 0.1066) \
  FLOAT(TM_SCORE_BASE, 0.1127, 0.0, 0.2254)      \
  FLOAT(TM_SCORE_SEARCH, 0.0262, 0.0, 0.0524)    \
  FLOAT(TM_SCORE_PREV, 0.0261, 0.0, 0.0522)      \
  FLOAT(TM_SCORE_MIN, 0.5028, 0.0, 1.0056)       \
  FLOAT(TM_SCORE_MAX, 1.6561, 0.0, 3.3122)       \
  FLOAT(TM_NODES_MIN, 0.5630, 0.0, 1.1260)       \
  FLOAT(TM_NODES_SCALE, 2.2669, 0.0, 4.5338)     \
  FLOAT(TM_NODES_BASE, 0.4499, 0.0, 0.8998)      \
                                                 \
  /* search */                                   \
  INT(EVAL_FMR_DIV, 200, 101, 400)               \
  INT(ASP_DELTA, 8, 1, 16)                       \
  INT(ASP_GROWTH, 16, 0, 32)                     \
  INT(IIR_DEPTH, 2, 2, 6)                        \
  INT(DECLINE_MARGIN, 77, 40, 120)               \
  INT(RFP_DEPTH, 9, 7, 15)                       \
  INT(RFP_MARGIN, 74, 50, 130)                   \
  INT(RFP_MARGIN_SQ, 0, 0, 6)                    \
  INT(RFP_IMPROVING, 151, 80, 240)               \
  INT(RFP_DECLINING, 26, 0, 60)                  \
  INT(RFP_HISTORY, 11012, 5000, 16000)           \
  INT(RAZOR_DEPTH, 4, 2, 6)                      \
  INT(RAZOR_MARGIN, 163, 120, 400)               \
  INT(NMP_DEPTH, 4, 3, 7)                        \
  INT(NMP_BASE, 7, 3, 8)                         \
  INT(NMP_DEPTH_SCALE, 416, 250, 600)            \
  INT(NMP_EVAL_SCALE, 9, 4, 16)                  \
  INT(NMP_EVAL_MAX, 3, 2, 7)                     \
  INT(NMP_VERIFY_DEPTH, 14, 10, 20)              \
  INT(NMP_SE_ON, 1, 0, 1)                        \
  INT(NMP_SE_BASE, 219, 100, 400)                \
  INT(NMP_SE_DEPTH, 23, 8, 36)                   \
  INT(LMR_MIN_DEPTH, 1, 0, 1)                    \
  INT(PROBCUT_DEPTH, 6, 3, 7)                    \
  INT(PROBCUT_MARGIN, 163, 80, 220)              \
  INT(LMR_HISTORY, 6912, 4000, 10000)            \
  INT(LMR_NOISY_HASH, 1087, 500, 1600)           \
  INT(LMR_NOT_PV, 2046, 1000, 3500)              \
  INT(LMR_NOT_IMPROVING, 1301, 500, 2500)        \
  INT(LMR_KILLER, 2010, 0, 2500)                 \
  INT(LMR_CHECK, 1186, 0, 2048)                  \
  INT(LMR_CUTNODE, 844, 500, 4500)               \
  INT(LMR_CUTNODE_QUIET, 963, 0, 2048)           \
  INT(LMR_TT_DEPTH, 867, 0, 2048)                \
  INT(LMR_MOVE, 0, 0, 100)                       \
  INT(LMR_NOT_PV_NOISY, -88, -1500, 1500)        \
  INT(LMR_CUTNODE_NOISY, 97, -2500, 1000)        \
  INT(HP_DEPTH, 4, 3, 8)                         \
  INT(HP_MARGIN, 2895, 1500, 3500)               \
  INT(FP_DEPTH, 10, 8, 16)                       \
  INT(FP_BASE, 63, 30, 100)                      \
  INT(FP_SCALE, 45, 20, 70)                      \
  INT(SE_DEPTH, 6, 4, 8)                         \
  INT(SE_MARGIN, 6, 3, 10)                       \
  INT(SE_TRIPLE_MARGIN, 49, 20, 70)              \
  INT(SE_TRIPLE_LIMIT, 6, 3, 12)                 \
  INT(SE_DOUBLE_MARGIN, 12, 5, 20)               \
  INT(SE_DOUBLE_LIMIT, 6, 3, 10)                 \
  INT(DEEPER_MARGIN, 59, 30, 100)                \
  INT(HIST_BETA_MARGIN, 79, 40, 110)             \
  INT(QS_FUTILITY, 77, 40, 120)                  \
  INT(QS_SEE_MARGIN, 3, 0, 80)                   \
  INT(QS_MOVE_LIMIT, 31, 3, 32)                  \
  INT(QS_CHECK_PLIES, 2, 0, 2)                   \
  INT(SEE_PAWN, 86, 0, 172)                      \
  INT(SEE_KNIGHT, 326, 0, 652)                   \
  INT(SEE_BISHOP, 394, 0, 788)                   \
  INT(SEE_ROOK, 593, 0, 1186)                    \
  INT(SEE_QUEEN, 1047, 0, 2094)                  \
                                                 \
  /* history */                                  \
  INT(HIST_BONUS_QUAD, 4, 0, 8)                  \
  INT(HIST_BONUS_LINEAR, 191, 0, 382)            \
  INT(HIST_BONUS_BASE, -118, -236, 236)          \
  INT(HIST_BONUS_MAX, 1708, 0, 3416)             \
  INT(HIST_MALUS_SCALE, 36, 0, 72)               \
  INT(HIST_UPDATE_DEPTH, 5, 0, 10)               \
  INT(CORR_UPDATE, 3, 0, 6)                      \
  INT(CONT_CORR_UPDATE, 4, 0, 8)                 \
  INT(CORR_MAX, 4096, 0, 8192)                   \
  INT(CONT_CORR_MAX, 4096, 0, 8192)              \
  INT(CORR_PAWN, 31, 0, 62)                      \
  INT(CORR_NON_PAWN, 26, 0, 52)                  \
  INT(CORR_CONT1, 17, 0, 34)                     \
  INT(CORR_CONT2, 46, 0, 92)                     \
                                                 \
  /* move ordering */                            \
  INT(MO_HH, 26, 0, 52)                          \
  INT(MO_CH1, 36, 0, 72)                         \
  INT(MO_CH2, 35, 0, 70)                         \
  INT(MO_CH4, 19, 0, 38)                         \
  INT(MO_CH6, 17, 0, 34)                         \
  INT(MO_THREAT_FROM, 16863, 0, 33726)           \
  INT(MO_THREAT_TO, 13955, 0, 27910)             \
  INT(MO_CAPHIST, 16, 0, 32)                     \
  INT(MO_GOOD_CAPTURE, 32, 0, 64)

#ifdef SPSA

#define TUNE_INT(n, v, lo, hi)   extern int n;
#define TUNE_FLOAT(n, v, lo, hi) extern double n;

typedef struct {
  const char* name;
  int isFloat;
  void* value;
  const char *def, *min, *max; // as written in the list, for exact printing
  double defValue, minValue, maxValue;
} Tunable;

extern const Tunable TUNABLES_TABLE[];
extern const int TUNABLES_COUNT;

#else

#define TUNE_INT(n, v, lo, hi) \
  enum {                       \
    n = (v)                    \
  };
#define TUNE_FLOAT(n, v, lo, hi) static const double n = (v);

#endif

TUNABLES(TUNE_INT, TUNE_FLOAT)

#undef TUNE_INT
#undef TUNE_FLOAT

#endif
