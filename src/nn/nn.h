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

#ifndef NN_H
#define NN_H

// The network architecture is picked at compile time: make NN_ARCH=<folder> EVALFILE=<network>.
// Each folder is self contained and has a network.h with the interface the engine uses.
#if defined(NN_ARCH_v6)
#include "v6/network.h"
#elif defined(NN_ARCH_v7)
#include "v7/network.h"
#elif defined(NN_ARCH_v8)
#include "v8/network.h"
#elif defined(NN_ARCH_v9)
#include "v9/network.h"
#elif defined(NN_ARCH_v10)
#include "v10/network.h"
#elif defined(NN_ARCH_v11)
#include "v11/network.h"
#elif defined(NN_ARCH_v12)
#include "v12/network.h"
#elif defined(NN_ARCH_v14)
#include "v14/network.h"
#elif defined(NN_ARCH_main)
#include "main/network.h"
#else
#error "unknown NN_ARCH"
#endif

#endif
