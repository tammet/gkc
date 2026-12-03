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

 /** @file eqpreproc.h
 *  Two preprocessing keys of the input clauses with equality: eq_unfold (the
 *  unfolding of equational definitions) and flatten_goal (the subterms of the
 *  goal clauses as new constants with defining equations).
 */

#ifndef DEFINED_EQPREPROC_H
#define DEFINED_EQPREPROC_H

#include "glb.h"

extern int wr_eq_unfold;    // the key eq_unfold: 0 off, 1 on (read before the input is parsed)
extern int wr_flatten_goal; // the key flatten_goal: 0 off, 1 ground (more than 5 clauses), 2 ground, 3 also with variables (more than 5 clauses)

typedef struct {
  int defs;        // eq_unfold: definitions unfolded
  int unused;      // eq_unfold: definitions removed with no other occurrence of their symbol
  int rewritten;   // eq_unfold: clauses rewritten
  int tautologies; // eq_unfold: rewritten clauses removed as tautologies
  int gdefs;       // flatten_goal: definitions made
  int gfolded;     // flatten_goal: goal clauses folded
} wr_eqp_stats;

int wr_cnf_eq_unfold(glb* g, void* db, gint eqsymb, wr_eqp_stats* st);
int wr_cnf_flatten_goal(glb* g, void* db, gint eqsymb, wr_eqp_stats* st);
void wr_eqp_preprocess(glb* g, void* db, int print);

#endif
