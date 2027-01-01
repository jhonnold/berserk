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
  FLOAT(LMR_BASE, 0.7907, 0.0, 1.5814)           \
  FLOAT(LMR_DIV, 2.6064, 1.0, 5.2128)            \
  FLOAT(LMR_BASE_NOISY, 0.3769, 0.0, 0.7538)     \
  FLOAT(LMR_DIV_NOISY, 2.7987, 1.0, 5.5974)      \
  FLOAT(LMP_BASE, 1.8624, 0.0, 3.7248)           \
  FLOAT(LMP_SCALE, 0.2911, 0.0, 0.5822)          \
  FLOAT(LMP_IMP_BASE, 2.0862, 0.0, 4.1724)       \
  FLOAT(LMP_IMP_SCALE, 0.8862, 0.0, 1.7724)      \
  FLOAT(SEE_QUIET, 14.4216, 0.0, 28.8432)        \
  FLOAT(SEE_NOISY, 111.7628, 0.0, 223.5256)      \
                                                 \
  /* time management */                          \
  FLOAT(TM_ALLOC_TIME, 0.3767, 0.0, 0.7534)      \
  FLOAT(TM_ALLOC_TOTAL, 0.0476, 0.0, 0.0952)     \
  FLOAT(TM_MAX_TIME, 0.9350, 0.0, 0.9500)        \
  FLOAT(TM_MAX_ALLOC, 5.8018, 0.0, 11.6036)      \
  FLOAT(TM_STABILITY_BASE, 1.3950, 0.0, 2.7900)  \
  FLOAT(TM_STABILITY_SCALE, 0.0455, 0.0, 0.0910) \
  FLOAT(TM_SCORE_BASE, 0.1379, 0.0, 0.2758)      \
  FLOAT(TM_SCORE_SEARCH, 0.0279, 0.0, 0.0558)    \
  FLOAT(TM_SCORE_PREV, 0.0222, 0.0, 0.0444)      \
  FLOAT(TM_SCORE_MIN, 0.5207, 0.0, 1.0414)       \
  FLOAT(TM_SCORE_MAX, 1.3075, 0.0, 2.6150)       \
  FLOAT(TM_NODES_MIN, 0.5128, 0.0, 1.0256)       \
  FLOAT(TM_NODES_SCALE, 2.9729, 0.0, 5.9458)     \
  FLOAT(TM_NODES_BASE, 0.4370, 0.0, 0.8740)      \
                                                 \
  /* search */                                   \
  INT(EVAL_FMR_DIV, 262, 101, 524)               \
  INT(ASP_DELTA, 9, 1, 18)                       \
  INT(ASP_GROWTH, 15, 0, 30)                     \
  INT(IIR_DEPTH, 2, 0, 4)                        \
  INT(DECLINE_MARGIN, 63, 0, 126)                \
  INT(RFP_DEPTH, 9, 0, 18)                       \
  INT(RFP_MARGIN, 68, 0, 136)                    \
  INT(RFP_IMPROVING, 123, 0, 246)                \
  INT(RFP_DECLINING, 22, 0, 44)                  \
  INT(RFP_HISTORY, 9666, 0, 19332)               \
  INT(RAZOR_DEPTH, 4, 0, 8)                      \
  INT(RAZOR_MARGIN, 158, 0, 316)                 \
  INT(NMP_DEPTH, 6, 0, 12)                       \
  INT(NMP_BASE, 4, 0, 8)                         \
  INT(NMP_DEPTH_SCALE, 392, 0, 784)              \
  INT(NMP_EVAL_SCALE, 11, 0, 22)                 \
  INT(NMP_EVAL_MAX, 2, 0, 4)                     \
  INT(NMP_VERIFY_DEPTH, 15, 0, 30)               \
  INT(PROBCUT_DEPTH, 6, 0, 12)                   \
  INT(PROBCUT_MARGIN, 185, 0, 370)               \
  INT(LMR_HISTORY, 5768, 0, 11536)               \
  INT(LMR_NOISY_HASH, 1194, 0, 2388)             \
  INT(LMR_NOT_PV, 1354, 0, 2708)                 \
  INT(LMR_NOT_IMPROVING, 1387, 0, 2774)          \
  INT(LMR_KILLER, 1846, 0, 3692)                 \
  INT(LMR_CHECK, 1291, 0, 2582)                  \
  INT(LMR_CUTNODE, 892, 0, 1784)                 \
  INT(LMR_CUTNODE_QUIET, 1257, 0, 2514)          \
  INT(LMR_TT_DEPTH, 789, 0, 1578)                \
  INT(LMR_NOT_PV_NOISY, 410, 0, 820)             \
  INT(LMR_CUTNODE_NOISY, -116, -232, 232)        \
  INT(HP_DEPTH, 4, 0, 8)                         \
  INT(HP_MARGIN, 2951, 0, 5902)                  \
  INT(FP_DEPTH, 11, 0, 22)                       \
  INT(FP_BASE, 43, 0, 86)                        \
  INT(FP_SCALE, 43, 0, 86)                       \
  INT(SE_DEPTH, 5, 0, 10)                        \
  INT(SE_MARGIN, 9, 0, 18)                       \
  INT(SE_TRIPLE_MARGIN, 46, 0, 92)               \
  INT(SE_TRIPLE_LIMIT, 7, 0, 14)                 \
  INT(SE_DOUBLE_MARGIN, 13, 0, 26)               \
  INT(SE_DOUBLE_LIMIT, 6, 0, 12)                 \
  INT(DEEPER_MARGIN, 70, 0, 140)                 \
  INT(HIST_BETA_MARGIN, 66, 0, 132)              \
  INT(QS_FUTILITY, 71, 0, 142)                   \
  INT(SEE_PAWN, 65, 0, 130)                      \
  INT(SEE_KNIGHT, 330, 0, 660)                   \
  INT(SEE_BISHOP, 428, 0, 856)                   \
  INT(SEE_ROOK, 697, 0, 1394)                    \
  INT(SEE_QUEEN, 1180, 0, 2360)                  \
                                                 \
  /* history */                                  \
  INT(HIST_BONUS_QUAD, 5, 0, 10)                 \
  INT(HIST_BONUS_LINEAR, 170, 0, 340)            \
  INT(HIST_BONUS_BASE, -98, -196, 196)           \
  INT(HIST_BONUS_MAX, 1457, 0, 2914)             \
  INT(HIST_MALUS_SCALE, 40, 0, 80)               \
  INT(HIST_UPDATE_DEPTH, 6, 0, 12)               \
  INT(CORR_UPDATE, 3, 0, 6)                      \
  INT(CONT_CORR_UPDATE, 4, 0, 8)                 \
  INT(CORR_MAX, 3023, 0, 6046)                   \
  INT(CONT_CORR_MAX, 3654, 0, 7308)              \
  INT(CORR_PAWN, 29, 0, 58)                      \
  INT(CORR_NON_PAWN, 34, 0, 68)                  \
  INT(CORR_CONT1, 17, 0, 34)                     \
  INT(CORR_CONT2, 38, 0, 76)                     \
                                                 \
  /* move ordering */                            \
  INT(MO_HH, 22, 0, 44)                          \
  INT(MO_CH1, 39, 0, 78)                         \
  INT(MO_CH2, 39, 0, 78)                         \
  INT(MO_CH4, 25, 0, 50)                         \
  INT(MO_CH6, 16, 0, 32)                         \
  INT(MO_THREAT_FROM, 13117, 0, 26234)           \
  INT(MO_THREAT_TO, 16670, 0, 33340)             \
  INT(MO_CAPHIST, 20, 0, 40)                     \
  INT(MO_GOOD_CAPTURE, 43, 0, 86)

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

// Candidate changes, all off by default: constants in a normal build, UCI options with SPSA=1
#define ARENA(n, v, lo, hi) TUNE_INT(n, v, lo, hi)
#include "arena.def"
#undef ARENA

#undef TUNE_INT
#undef TUNE_FLOAT

#endif
