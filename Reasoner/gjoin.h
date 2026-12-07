/*

Copyright (C) Tanel Tammet 2004-2026

Contact: tanel.tammet@gmail.com

This file is part of GKC.

GKC is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

GKC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with GKC.  If not, see <http://www.gnu.org/licenses/>.

*/

 /** @file gjoin.h
 *  Ground joinability of positive unit equations (the strategy key ground_join).
 */

#ifndef DEFINED_GJOIN_H
#define DEFINED_GJOIN_H

#include "glb.h"

#define GJ_MAXVARS 5        // an equation with more variables is not tested
#define GJ_MAXSYMS 2048     // nor one with a side of more symbols
#define GJ_BUDGET 10000     // the rewrite steps of the test of one equation, over all its orders
/* a rewrite at the top of an unchanged side u of the tested instance u=v by
   an instance u=r is allowed when v>u, or v>r, or (GJ_TOP_INSTANCE 1) the
   side before equal variables are merged is a proper instance of the left
   side of the rewriting equation (the closure of the more general left side
   is smaller); 0 leaves the first two cases only */
#define GJ_TOP_INSTANCE 1

/* the order of the variables of a tested equation: g->gj_ranks points to
   it during a test, NULL otherwise. Distinct variables have distinct ranks
   (equal variables are merged in the instance); a greater rank is a
   greater variable. */

typedef struct {
  int n;
  gint var[GJ_MAXVARS];
  int rank[GJ_MAXVARS];
} gj_ranks_t;

int wr_gj_rank(glb* g, gint v);
int wr_gj_test(glb* g, gptr cl, gptr self, int keep);

#endif
