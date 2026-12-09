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
#include "../cjson/cjson.h"

extern int wr_eq_unfold;    // -clausify: the key eq_unfold of the top level (0, 1, 2), read before the input is parsed
extern int wr_flatten_goal; // -clausify: the key flatten_goal of the top level (0, 1, 2), read before the input is parsed
extern int wr_eqpre_auto;   // the key eqpre_auto (0, 1; default 1): eq_unfold and flatten_goal in the automatic schedule (Reasoner/analyze.c)

typedef struct {
  int defs;        // eq_unfold: definitions unfolded
  int unused;      // eq_unfold: definitions removed with no other occurrence of their symbol
  int rewritten;   // eq_unfold: clauses rewritten
  int tautologies; // eq_unfold: rewritten clauses removed as tautologies
  int gdefs;       // flatten_goal: definitions made
  int gfolded;     // flatten_goal: goal clauses folded
  int isplit;      // ineq_split: goal clauses split (0 or 1)
} wr_eqp_stats;

int wr_cnf_eq_unfold(glb* g, void* db, gint eqsymb, int mode, wr_eqp_stats* st);
int wr_cnf_flatten_goal(glb* g, void* db, gint eqsymb, int mode, wr_eqp_stats* st, gint** syms, int* nsyms);
void wr_eqp_preprocess(glb* g, void* db, int print);
void wr_eqp_reset(void);
int wr_eqp_prepare(glb* g, void* db, cJSON* guide, int print);
int wr_eqp_variant(glb* g);
gint wr_eqp_run_list(glb* g, void* db);
gint wr_eqp_variant_list(int k);
gint* wr_eqp_variant_syms(int k, int* n);
int wr_cl_is_goaldef(glb* g, gptr cl);
void wr_eqp_sine_inherit(glb* g, void* db);
int wr_eqp_has_flat_cand(glb* g, void* db);
int wr_cnf_ineq_split(glb* g, void* db, gint eqsymb, int k, wr_eqp_stats* st);
int wr_eqp_variant_split(glb* g);

#endif
