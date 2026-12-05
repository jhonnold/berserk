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
  FLOAT(LMR_BASE, 0.8807, 0.0000, 1.7614)      \
  FLOAT(LMR_DIV, 1.9620, 1.0000, 3.9240)         \
  FLOAT(LMR_BASE_NOISY, 0.4231, 0.0000, 0.8462) \
  FLOAT(LMR_DIV_NOISY, 2.0592, 1.0000, 4.1184)   \
  FLOAT(LMP_BASE, 1.4933, 0.0000, 2.9866)        \
  FLOAT(LMP_SCALE, 0.2188, 0.0000, 0.4376)       \
  FLOAT(LMP_IMP_BASE, 1.7281, 0.0000, 3.4562)    \
  FLOAT(LMP_IMP_SCALE, 0.8510, 0.0000, 1.7020)   \
  FLOAT(SEE_QUIET, 12.7290, 0.0000, 25.4580)     \
  FLOAT(SEE_NOISY, 100.7433, 0.0000, 201.4866)   \
                                                 \
  /* time management */                          \
  FLOAT(TM_ALLOC_TIME, 0.3547, 0.0000, 0.7094)   \
  FLOAT(TM_ALLOC_TOTAL, 0.0531, 0.0000, 0.1062)  \
  FLOAT(TM_MAX_TIME, 0.8692, 0.0000, 0.9500)     \
  FLOAT(TM_MAX_ALLOC, 6.7597, 0.0000, 13.5194)   \
  FLOAT(TM_STABILITY_BASE, 1.2009, 0.0000, 2.4018) \
  FLOAT(TM_STABILITY_SCALE, 0.0426, 0.0000, 0.0852) \
  FLOAT(TM_SCORE_BASE, 0.1118, 0.0000, 0.2236)   \
  FLOAT(TM_SCORE_SEARCH, 0.0263, 0.0000, 0.0526) \
  FLOAT(TM_SCORE_PREV, 0.0240, 0.0000, 0.0480)   \
  FLOAT(TM_SCORE_MIN, 0.4455, 0.0000, 0.8910)    \
  FLOAT(TM_SCORE_MAX, 1.5330, 0.0000, 3.0660)    \
  FLOAT(TM_NODES_MIN, 0.5936, 0.0000, 1.1872)    \
  FLOAT(TM_NODES_SCALE, 2.7613, 0.0000, 5.5226)  \
  FLOAT(TM_NODES_BASE, 0.5345, 0.0000, 1.0690)   \
                                                 \
  /* search */                                   \
  INT(EVAL_FMR_DIV, 233, 101, 465)               \
  INT(ASP_DELTA, 8, 1, 15)                       \
  INT(ASP_GROWTH, 13, 0, 26)                     \
  INT(IIR_DEPTH, 2, 0, 4)                        \
  INT(DECLINE_MARGIN, 78, 0, 157)                \
  INT(RFP_DEPTH, 8, 0, 17)                       \
  INT(RFP_MARGIN, 73, 0, 146)                    \
  INT(RFP_MARGIN_SQ, 0, -2, 6)                   \
  INT(RFP_IMPROVING, 160, 0, 319)                \
  INT(RFP_DECLINING, 23, 0, 45)                  \
  INT(RFP_HISTORY, 11926, 0, 23852)              \
  INT(RAZOR_DEPTH, 5, 0, 9)                      \
  INT(RAZOR_MARGIN, 146, 0, 292)                 \
  INT(NMP_DEPTH, 5, 0, 9)                        \
  INT(NMP_BASE, 5, 0, 11)                        \
  INT(NMP_DEPTH_SCALE, 381, 0, 761)              \
  INT(NMP_EVAL_SCALE, 9, 0, 18)                  \
  INT(NMP_EVAL_MAX, 3, 0, 5)                     \
  INT(NMP_VERIFY_DEPTH, 14, 0, 27)               \
  INT(NMP_SE_ON, 0, 0, 1)                        \
  INT(NMP_SE_BASE, 200, 100, 400)                \
  INT(NMP_SE_DEPTH, 20, 8, 36)                   \
  INT(LMR_MIN_DEPTH, 0, 0, 1)                    \
  INT(PROBCUT_DEPTH, 6, 0, 12)                   \
  INT(PROBCUT_MARGIN, 152, 0, 305)               \
  INT(LMR_HISTORY, 6693, 0, 13387)               \
  INT(LMR_NOISY_HASH, 1107, -3000, 3000)         \
  INT(LMR_NOT_PV, 1999, -3000, 3000)             \
  INT(LMR_NOT_IMPROVING, 1375, -3000, 3000)      \
  INT(LMR_KILLER, 1984, -3000, 3000)             \
  INT(LMR_CHECK, 1317, -3000, 3000)              \
  INT(LMR_CUTNODE, 1268, -3000, 3000)            \
  INT(LMR_CUTNODE_QUIET, 1179, -3000, 3000)      \
  INT(LMR_TT_DEPTH, 796, -3000, 3000)            \
  INT(LMR_MOVE, 0, -20, 100)                     \
  INT(LMR_NOT_PV_NOISY, 105, -3000, 3000)        \
  INT(LMR_CUTNODE_NOISY, 88, -3000, 3000)        \
  INT(HP_DEPTH, 4, 0, 8)                         \
  INT(HP_MARGIN, 2900, 0, 5801)                  \
  INT(FP_DEPTH, 10, 0, 20)                       \
  INT(FP_BASE, 57, 0, 113)                       \
  INT(FP_SCALE, 43, 0, 85)                       \
  INT(SE_DEPTH, 6, 0, 12)                        \
  INT(SE_MARGIN, 6, 0, 12)                       \
  INT(SE_TRIPLE_MARGIN, 46, 0, 91)               \
  INT(SE_TRIPLE_LIMIT, 6, 0, 12)                 \
  INT(SE_DOUBLE_MARGIN, 12, 0, 25)               \
  INT(SE_DOUBLE_LIMIT, 6, 0, 12)                 \
  INT(DEEPER_MARGIN, 64, 0, 129)                 \
  INT(HIST_BETA_MARGIN, 84, 0, 168)              \
  INT(QS_FUTILITY, 69, 0, 137)                   \
  INT(QS_SEE_MARGIN, 0, -40, 80)                 \
  INT(QS_MOVE_LIMIT, 32, 3, 32)                  \
  INT(QS_CHECK_PLIES, 2, 0, 2)                   \
  INT(SEE_PAWN, 74, 0, 149)                      \
  INT(SEE_KNIGHT, 326, 0, 652)                   \
  INT(SEE_BISHOP, 360, 0, 720)                   \
  INT(SEE_ROOK, 559, 0, 1118)                    \
  INT(SEE_QUEEN, 1114, 0, 2227)                  \
                                                 \
  /* history */                                  \
  INT(HIST_BONUS_QUAD, 4, 0, 9)                  \
  INT(HIST_BONUS_LINEAR, 174, 0, 348)            \
  INT(HIST_BONUS_BASE, -110, -220, 220)          \
  INT(HIST_BONUS_MAX, 1539, 0, 3077)             \
  INT(HIST_MALUS_SCALE, 38, 0, 77)               \
  INT(HIST_UPDATE_DEPTH, 5, 0, 10)               \
  INT(CORR_UPDATE, 4, 0, 8)                      \
  INT(CONT_CORR_UPDATE, 5, 0, 9)                 \
  INT(CORR_MAX, 4448, 0, 8895)                   \
  INT(CONT_CORR_MAX, 4314, 0, 8629)              \
  INT(CORR_PAWN, 30, 0, 59)                      \
  INT(CORR_NON_PAWN, 29, 0, 58)                  \
  INT(CORR_CONT1, 16, 0, 31)                     \
  INT(CORR_CONT2, 43, 0, 86)                     \
                                                 \
  /* move ordering */                            \
  INT(MO_HH, 24, 0, 48)                          \
  INT(MO_CH1, 37, 0, 74)                         \
  INT(MO_CH2, 36, 0, 73)                         \
  INT(MO_CH4, 20, 0, 41)                         \
  INT(MO_CH6, 15, 0, 29)                         \
  INT(MO_THREAT_FROM, 17769, 0, 35539)           \
  INT(MO_THREAT_TO, 14300, 0, 28600)             \
  INT(MO_CAPHIST, 17, 0, 34)                     \
  INT(MO_GOOD_CAPTURE, 34, 0, 68)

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
