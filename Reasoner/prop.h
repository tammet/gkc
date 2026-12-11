/*
*
* Copyright (c) Tanel Tammet 2004-2019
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

 /** @file prop.h
 * Propositional reasoning
 */

/* ====== Includes =============== */


#ifndef DEFINED_PROP_H
#define DEFINED_PROP_H

//#include "rincludes.h"  
#include "glb.h"

int wr_cl_create_propinst(glb* g, gptr cl);
gint wr_make_get_propvar(glb* g, gint atom);
gint wr_make_get_propvar_eq(glb* g, gint atom);
gint wr_prop_ground_term(glb* g, gint t, int isatom);

#define GROUND_SAT_MAX_LEN 30 // the default of the key ground_sat_max_len: a longer clause is not grounded

// the key ground_const_order: the order of the list of constants
#define GROUND_ORDER_FQA 0           // "freq_question_assumption": the most frequent, then the question, then the assumptions
#define GROUND_ORDER_RAREST_CONJ 1   // "rarest_conjecture": the constants of the question, the rarest first (E), then the rest
#define GROUND_ORDER_FQA_REST 2      // "freq_question_assumption_rest": FQA, then the other constants by frequency
// several instances per clause are on: ground_stages, or some limit ground_inst_* above 1
#define GROUND_INST_ON(g) ((g)->ground_sat && ((g)->ground_stages || (g)->ground_inst_budget_on || (g)->ground_inst_l>1 || (g)->ground_inst_l1>1 || (g)->ground_inst_l2>1 || (g)->ground_inst_lk>1))

/* the five kinds of the key ground_inst_budget, in the order of priority */
#define GROUND_BUDGET_QUESTION 0
#define GROUND_BUDGET_ASSUMPTION 1
#define GROUND_BUDGET_INPUT 2
#define GROUND_BUDGET_ACTIVE 3
#define GROUND_BUDGET_PASSIVE 4

/* the kind of a clause for the key ground_inst_budget (GROUND_BUDGET_*): an
   input clause by its role, a derived clause by g->ground_kind (active or
   passive; passive when not set) */
int wr_ground_budget_kind(glb* g, gptr cl);
int wr_ground_input_kind(glb* g, gptr cl);
int wr_ground_clause_has_var(glb* g, gptr cl); // 1 when a literal of the clause has a variable
int wr_ground_sat_input_pending(glb* g); // Reasoner/rmain.c: the check of the input clauses is still to come in this process // a clause of the input list, also one changed by cnf_eq_res_del
long wr_ground_full_size(glb* g, long cap); // the size of the full grounding of the input clauses, cap+1 when above cap
#define GROUND_MAX_VARS 64           // several instances: a clause with more variables gets one instance
// the key ground_inst_kind: the kinds of a clause and the share of the limits ground_inst_*
// for each, in percent; 0: one instance. The shares are here, in one place, so that
// they can become key values.
#define GROUND_KIND_QA 0        // an input clause of the question or of an assumption
#define GROUND_KIND_INPUT 1     // another input clause
#define GROUND_KIND_ACTIVE 2    // a given (active) clause
#define GROUND_KIND_PASSIVE 3   // a kept clause not yet given (passive)
#define GROUND_KIND_NONE (-1)  // a share: no instance at all
// the shares of the values 1, 2 and 3 of ground_inst_kind (by the kinds above): 1 the first
// form; 2 full limits, passive none; 3 halves for other input and active, passive none
#define GROUND_KIND_SHARES {{100, 50, 50, 0}, {100, 100, 100, GROUND_KIND_NONE}, {100, 50, 50, GROUND_KIND_NONE}}
int wr_cl_create_propinst1(glb* g, gptr cl);
int wr_ground_add_stage(glb* g, int stage);

/* instgen 3 (Reasoner/rgenloop.c): the variable of the one-constant grounding
   of an atom, or 0; the value of a literal of a clause (1, -1, 0) */
int wr_prop_find_var(glb* g, gint atom);

/* the key ground_match (the experiment mode): a round of instances by matching
   against the ground set (2 a contradiction, -1 an error, 1 nothing new, 0
   else); the state is reset at the start of the step of a run */
int wr_ground_match_round(glb* g, int round);
void wr_ground_match_reset(glb* g);
int wr_instgen_lit_value(glb* g, gptr cl, int i);

/* the experiment mode (ground_sat_exp): a deadline in clock() ticks for the
   grounding (0: none); the grounder stops at it, and wr_ground_deadline_passed
   then returns 1 until the next wr_ground_set_deadline */
void wr_ground_set_deadline(long deadline);
int wr_ground_deadline_passed(void);
int wr_ground_clset_find(glb* g, gint* lits, int n);

/* shared by Reasoner/prop.c and Reasoner/groundmatch.c (the key ground_match) */
extern int wr_ground_deadline_hit; // 1 when the grounding stopped at the deadline
int wr_ground_past_deadline(void); // 1 when the deadline has passed (also sets wr_ground_deadline_hit)
void wr_gv_walk(glb* g, gint x, int* nums, int* lits, int* nv, int* seen, int litnr);
gint wr_ground_subst_term(glb* g, int* nums, int nv);
void wr_ground_count_kind(glb* g, gptr cl, int made);
int wr_prop_has_var(glb* g, gint t);
void wr_ground_pos_free(glb* g);
void wr_ground_clset_add(glb* g, int idx);
int wr_ground_make_consts(glb* g);

void wr_free_prop_clauses(glb* g, gptr arr);

gint* wr_push_prop_termhash(glb* g, gint* hasharr, int hash, gptr term, gint gconst, gint pvar);
gint* wr_push_offset_prop_termhash(glb* g, gint* hasharr, int hash, gptr term, gint gconst, gint pvar);
gint wr_find_prop_termhash(glb* g, gint* hasharr, gptr term, int hash, gint gconst);
gint wr_find_offset_prop_termhash(glb* g, gint* hasharr, gptr term, int hash, gint gconst);
void wr_free_prop_termhash(glb* g, gint* hasharr);
void wr_free_offset_prop_termhash(glb* g, gint* hasharr);
void wr_print_prop_termhash(glb* g, gint* hasharr);
void wr_print_offset_prop_termhash(glb* g, gint* hasharr);

gint* wr_push_prop_clausehash(glb* g, gint* hasharr, int hash, gptr term);
gint* wr_push_offset_prop_clausehash(glb* g, gint* hasharr, int hash, gptr term);
int wr_find_prop_clausehash(glb* g, gint* hasharr, gptr rptr, int rpos, int hash);
int wr_find_offset_prop_clausehash(glb* g, gint* hasharr, gptr rptr, int rpos, int hash);
void wr_free_prop_clausehash(glb* g, gint* hasharr);
void wr_free_offset_prop_clausehash(glb* g, gint* hasharr);
void wr_print_prop_clausehash(glb* g, gint* hasharr);
void wr_print_offset_prop_clausehash(glb* g, gint* hasharr);

int wr_equal_instgen_halfblt_queue_clause(glb* g, gptr rptr, int rpos, gptr queuecl);
int wr_equal_instgen_clauses(glb* g, gptr xcl, gptr ycl);
gint wr_equal_grounded_term(glb* g, gint x, gint y, gint xg, gint yg, int uniquestrflag);
//gint wr_equal_grounded_term(glb* g, gint x, gint y, gint xg, gint yg, int uniquestrflag);

int wr_prop_solve_current(glb* g);
int wr_make_prop_file(glb* g, char* fname);
int wr_fprint_prop_clause(glb* g, FILE* fptr, gint* rec);
int wr_fprint_prop_clause_atom_term(glb* g, FILE* fptr, gint* rec);

#endif
