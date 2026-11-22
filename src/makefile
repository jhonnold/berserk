# General
EXE      = berserk
SRC      = attacks.c bench.c berserk.c bits.c board.c datagen.c endgame.c eval.c history.c move.c movegen.c movepick.c options.c \
		   pawns.c perft.c random.c search.c see.c tb.c thread.c transposition.c tune.c uci.c util.c weights.c zobrist.c \
		   tuner/tune.c tuner/util.c pyrrhic/tbprobe.c
CC       = clang
VERSION  = 20261114-hce
DEFS     = -DVERSION=\"$(VERSION)\" -DNDEBUG

# SPSA=1 turns the tunables in tune.h into UCI options (set the default to 1 on a tuning branch)
SPSA     ?= 0
ifeq ($(SPSA), 1)
	DEFS += -DSPSA
endif

# TUNE=1 builds the gradient descent eval tuner behind "./berserk tune"
TUNE     ?= 0
ifeq ($(TUNE), 1)
	DEFS += -DTUNE -fopenmp
endif

# Flags
STD    = -std=gnu11
LIBS   = -pthread -lm
WARN   = -Wall -Wextra -Wshadow -Wstrict-prototypes -Wwrite-strings -Wvla -Wcast-qual

FLAGS   = $(STD) $(WARN) -g -O3 -flto $(PGOFLAGS) $(DEFS)
M64     = -m64 -mpopcnt
MSSE41  = $(M64) -msse -msse2 -mssse3 -msse4.1
MAVX2   = $(MSSE41) -mbmi -mfma -mavx2
MAVX512 = $(MAVX2) -mavx512f -mavx512bw
MVNNI   = $(MAVX512) -mavx512vl -mavx512vnni -mavx512vbmi2
ARM64   = -arch arm64

XCRUN   =

STACK   = 8388608

# Detecting windows
ifeq ($(shell echo "test"), "test")
	FLAGS += -static -Wl,--stack,$(STACK)
endif

# Detecting Mac
KERNEL := $(shell uname -s)
ifeq ($(KERNEL),Darwin)
	XCRUN = xcrun
endif

# musl (alpine) defaults stacks to 128KB, which the search overflows
ifeq ($(KERNEL),Linux)
	LIBS += -Wl,-z,stack-size=$(STACK)
endif

# Detecting Apple Silicon (ARM64)
UNAME := $(shell uname -m)
ifeq ($(UNAME), arm64)
    ARCH = arm64
endif

# Setup arch
ifeq ($(ARCH), )
   ARCH = native
endif

ifeq ($(ARCH), native)
	CFLAGS = $(FLAGS) -march=native
else ifeq ($(ARCH), arm64)
	CFLAGS = $(FLAGS) $(ARM64)
else ifeq ($(findstring x86-64, $(ARCH)), x86-64)
	CFLAGS = $(FLAGS) $(M64)
else ifeq ($(findstring sse41, $(ARCH)), sse41)
	CFLAGS = $(FLAGS) $(MSSE41)
else ifeq ($(findstring avx2, $(ARCH)), avx2)
	CFLAGS = $(FLAGS) $(MAVX2)
else ifeq ($(findstring avx512vnni, $(ARCH)), avx512vnni)
	CFLAGS = $(FLAGS) $(MVNNI)
else ifeq ($(findstring avx512, $(ARCH)), avx512)
	CFLAGS = $(FLAGS) $(MAVX512)
endif

openbench:
	$(MAKE) ARCH=avx2 pgo

build:
	$(MAKE) ARCH=$(ARCH) all

pgo:
ifeq ($(findstring gcc, $(CC)), gcc)
	$(MAKE) ARCH=$(ARCH) PGOFLAGS="-fprofile-generate=pgo" all

	./$(EXE) bench 13 > pgo.out 2>&1
	grep Results pgo.out

	$(MAKE) ARCH=$(ARCH) PGOFLAGS="-fprofile-use=pgo" all

	@rm -rf pgo pgo.out
else ifeq ($(findstring clang, $(CC)), clang)
	$(MAKE) ARCH=$(ARCH) PGOFLAGS="-fprofile-instr-generate" all

	./$(EXE) bench 13 > pgo.out 2>&1
	grep Results pgo.out

	$(XCRUN) llvm-profdata merge -output=berserk.profdata *.profraw
	$(MAKE) ARCH=$(ARCH) PGOFLAGS="-fprofile-instr-use=berserk.profdata" all

	@rm -rf pgo pgo.out berserk.profdata *.profraw
else
	@echo "PGO builds not supported for $(CC)"
endif

all:
	$(CC) $(CFLAGS) $(SRC) $(LIBS) -o $(EXE)

clean:
	rm -f $(EXE)
