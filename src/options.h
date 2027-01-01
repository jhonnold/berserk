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

#ifndef OPTIONS_H
#define OPTIONS_H

// UCI options read outside the UCI layer
extern int SHOW_WDL;
extern int CHESS_960;
extern int CONTEMPT;
extern int MINIMAL;
extern int NORMALIZE;

#ifdef SPSA
extern int NODE_TIME; // nodes per millisecond of the clock, 0 for real time
#endif

#endif
