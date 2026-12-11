/*
*
* Copyright (c) Tanel Tammet 2004-2026
*
* Contact: tanel.tammet@gmail.com
*
* This file is part of GKC
*
* GKC is free software: you can redistribute it and/or modify
* it under the terms of the GNU Affero General Public License as published by
* the Free Software Foundation, either version 3 of the License, or
* (at your option) any later version.
*
* GKC is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU Affero General Public License
* along with GKC.  If not, see <http://www.gnu.org/licenses/>.
*
*/

#ifndef DEFINED_SINE_H
#define DEFINED_SINE_H

#include <stddef.h>
#include "glb.h"

struct wr_sine_input_formula {
  void* item;
  int included;
  char* file; // the file of the formula (g->filename when it was read)
};

extern int wr_pre_sine;
extern int wr_pre_sine_tol, wr_pre_sine_depth, wr_pre_sine_g, wr_pre_sine_scope;
int wr_sine_select_clauses(glb* g, void* db);
const char* wr_sine_input_name(glb* g, gptr clause);
void wr_sine_order_initial(glb* g, gptr vec, size_t count);
int wr_sine_select_input(glb* g, const struct wr_sine_input_formula* input,
                         size_t count, unsigned char* keep);

#endif
