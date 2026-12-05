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
  FLOAT(LMR_BASE, 0.8807, -0.5, 2.5)           \
  FLOAT(LMR_DIV, 1.9635, 1.5, 2.6)               \
  FLOAT(LMR_BASE_NOISY, 0.4228, -1.0, 2.0)    \
  FLOAT(LMR_DIV_NOISY, 2.0598, 1.5, 3.0)         \
  FLOAT(LMP_BASE, 1.4923, 0.5, 2.5)              \
  FLOAT(LMP_SCALE, 0.2182, 0.05, 0.6)            \
  FLOAT(LMP_IMP_BASE, 1.7281, 1.0, 3.0)          \
  FLOAT(LMP_IMP_SCALE, 0.8509, 0.5, 1.4)         \
  FLOAT(SEE_QUIET, 12.7337, 8.0, 20.0)           \
  FLOAT(SEE_NOISY, 100.4159, 60.0, 160.0)        \
                                                 \
  /* time management */                          \
  FLOAT(TM_ALLOC_TIME, 0.3536, 0.0, 0.8386)      \
  FLOAT(TM_ALLOC_TOTAL, 0.0531, 0.0, 0.1150)     \
  FLOAT(TM_MAX_TIME, 0.8728, 0.0, 0.9500)        \
  FLOAT(TM_MAX_ALLOC, 6.8101, 0.0, 11.8560)      \
  FLOAT(TM_STABILITY_BASE, 1.1863, 0.0, 2.6220)  \
  FLOAT(TM_STABILITY_SCALE, 0.0429, 0.0, 0.1066) \
  FLOAT(TM_SCORE_BASE, 0.1113, 0.0, 0.2254)      \
  FLOAT(TM_SCORE_SEARCH, 0.0264, 0.0, 0.0524)    \
  FLOAT(TM_SCORE_PREV, 0.0240, 0.0, 0.0522)      \
  FLOAT(TM_SCORE_MIN, 0.4459, 0.0, 1.0056)       \
  FLOAT(TM_SCORE_MAX, 1.5250, 0.0, 3.3122)       \
  FLOAT(TM_NODES_MIN, 0.5946, 0.0, 1.1260)       \
  FLOAT(TM_NODES_SCALE, 2.7703, 0.0, 4.5338)     \
  FLOAT(TM_NODES_BASE, 0.5345, 0.0, 0.8998)      \
                                                 \
  /* search */                                   \
  INT(EVAL_FMR_DIV, 233, 101, 400)               \
  INT(ASP_DELTA, 8, 1, 16)                       \
  INT(ASP_GROWTH, 13, 0, 32)                     \
  INT(IIR_DEPTH, 2, 0, 6)                        \
  INT(DECLINE_MARGIN, 78, 40, 120)               \
  INT(RFP_DEPTH, 8, 5, 15)                       \
  INT(RFP_MARGIN, 73, 50, 130)                   \
  INT(RFP_MARGIN_SQ, 0, -2, 6)                   \
  INT(RFP_IMPROVING, 159, 80, 240)               \
  INT(RFP_DECLINING, 22, 0, 60)                  \
  INT(RFP_HISTORY, 11936, 5000, 16000)           \
  INT(RAZOR_DEPTH, 5, 2, 8)                      \
  INT(RAZOR_MARGIN, 146, 60, 400)                \
  INT(NMP_DEPTH, 5, 2, 7)                        \
  INT(NMP_BASE, 5, 3, 10)                        \
  INT(NMP_DEPTH_SCALE, 382, 250, 600)            \
  INT(NMP_EVAL_SCALE, 9, 4, 16)                  \
  INT(NMP_EVAL_MAX, 3, 0, 7)                     \
  INT(NMP_VERIFY_DEPTH, 14, 10, 20)              \
  INT(NMP_SE_ON, 1, 0, 1)                        \
  INT(NMP_SE_BASE, 200, 100, 400)                \
  INT(NMP_SE_DEPTH, 21, 8, 36)                   \
  INT(LMR_MIN_DEPTH, 0, 0, 1)                    \
  INT(PROBCUT_DEPTH, 6, 3, 9)                    \
  INT(PROBCUT_MARGIN, 152, 80, 220)              \
  INT(LMR_HISTORY, 6682, 4000, 10000)            \
  INT(LMR_NOISY_HASH, 1111, 500, 1600)           \
  INT(LMR_NOT_PV, 1998, 1000, 3500)              \
  INT(LMR_NOT_IMPROVING, 1375, 500, 2500)        \
  INT(LMR_KILLER, 1987, 0, 3000)                 \
  INT(LMR_CHECK, 1315, 0, 2048)                  \
  INT(LMR_CUTNODE, 1258, 0, 4500)                \
  INT(LMR_CUTNODE_QUIET, 1171, 0, 2048)          \
  INT(LMR_TT_DEPTH, 795, 0, 2048)                \
  INT(LMR_MOVE, 4, -20, 100)                     \
  INT(LMR_NOT_PV_NOISY, 110, -1500, 1500)        \
  INT(LMR_CUTNODE_NOISY, 82, -2500, 1000)        \
  INT(HP_DEPTH, 4, 2, 8)                         \
  INT(HP_MARGIN, 2904, 1500, 3500)               \
  INT(FP_DEPTH, 10, 8, 16)                       \
  INT(FP_BASE, 57, 30, 100)                      \
  INT(FP_SCALE, 43, 20, 70)                      \
  INT(SE_DEPTH, 6, 4, 8)                         \
  INT(SE_MARGIN, 6, 3, 10)                       \
  INT(SE_TRIPLE_MARGIN, 46, 20, 70)              \
  INT(SE_TRIPLE_LIMIT, 6, 3, 12)                 \
  INT(SE_DOUBLE_MARGIN, 12, 5, 20)               \
  INT(SE_DOUBLE_LIMIT, 6, 3, 10)                 \
  INT(DEEPER_MARGIN, 64, 30, 100)                \
  INT(HIST_BETA_MARGIN, 84, 40, 110)             \
  INT(QS_FUTILITY, 69, 40, 120)                  \
  INT(QS_SEE_MARGIN, 0, -40, 80)                 \
  INT(QS_MOVE_LIMIT, 29, 3, 32)                  \
  INT(QS_CHECK_PLIES, 2, 0, 2)                   \
  INT(SEE_PAWN, 75, 0, 172)                      \
  INT(SEE_KNIGHT, 327, 0, 652)                   \
  INT(SEE_BISHOP, 358, 0, 788)                   \
  INT(SEE_ROOK, 563, 0, 1186)                    \
  INT(SEE_QUEEN, 1116, 0, 2094)                  \
                                                 \
  /* history */                                  \
  INT(HIST_BONUS_QUAD, 4, 0, 8)                  \
  INT(HIST_BONUS_LINEAR, 172, 0, 382)            \
  INT(HIST_BONUS_BASE, -111, -236, 236)          \
  INT(HIST_BONUS_MAX, 1532, 0, 3416)             \
  INT(HIST_MALUS_SCALE, 38, 0, 72)               \
  INT(HIST_UPDATE_DEPTH, 5, 0, 10)               \
  INT(CORR_UPDATE, 4, 0, 10)                     \
  INT(CONT_CORR_UPDATE, 5, 0, 8)                 \
  INT(CORR_MAX, 4432, 0, 8192)                   \
  INT(CONT_CORR_MAX, 4311, 0, 8192)              \
  INT(CORR_PAWN, 29, 0, 62)                      \
  INT(CORR_NON_PAWN, 29, 0, 52)                  \
  INT(CORR_CONT1, 15, 0, 34)                     \
  INT(CORR_CONT2, 43, 0, 92)                     \
                                                 \
  /* move ordering */                            \
  INT(MO_HH, 24, 0, 52)                          \
  INT(MO_CH1, 37, 0, 72)                         \
  INT(MO_CH2, 36, 0, 70)                         \
  INT(MO_CH4, 20, 0, 38)                         \
  INT(MO_CH6, 15, 0, 34)                         \
  INT(MO_THREAT_FROM, 17831, 0, 33726)           \
  INT(MO_THREAT_TO, 14236, 0, 27910)             \
  INT(MO_CAPHIST, 17, 0, 32)                     \
  INT(MO_GOOD_CAPTURE, 34, 0, 64)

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
