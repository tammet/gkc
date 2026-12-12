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

 /** @file history.h
 * Procedures for managing clause history.
 */

#ifndef DEFINED_HISTORY_H
#define DEFINED_HISTORY_H

#ifdef _WIN32
#include "../config-w32.h"
#else
#include "../config.h"
#endif

#include "../Db/dballoc.h"
#include "../Db/dbmpool.h"

#include "types.h"
#include "glb.h"

/*

history structure for input, factorial, resolve, para:

priority     name 
priority     name          tag  parent1  cut1                .... cutn 
priority     name          tag  parent1  parent2       cut1                .... cutn 
priority     name          tag  path     para_parent1  para_parent2 cut1  .... cutn 
 history_prefix_len  | 

where 

*/

#define RECORD_HISTORY_ORDER

#ifdef RECORD_HISTORY_ORDER

//#define SHOW_HISTORY_ORDER

#define HISTORY_PRIORITY_POS 0
#define HISTORY_NAME_POS 1
#define HISTORY_CLID_POS 2
#define HISTORY_DERIVED_ORDER_POS 3
#define HISTORY_GIVEN_ORDER_POS 4

#define HISTORY_PREFIX_LEN 5
#define HISTORY_DERIVATION_TAG_POS HISTORY_PREFIX_LEN+0

#define HISTORY_PARENT1_POS HISTORY_PREFIX_LEN+1
#define HISTORY_PARENT2_POS HISTORY_PREFIX_LEN+2

#define HISTORY_PATH_POS HISTORY_PREFIX_LEN+1
#define HISTORY_PARA_PARENT1_POS HISTORY_PREFIX_LEN+2
#define HISTORY_PARA_PARENT2_POS HISTORY_PREFIX_LEN+3

#else

#undef SHOW_HISTORY_ORDER
#define HISTORY_PRIORITY_POS 0
#define HISTORY_NAME_POS 1
#define HISTORY_CLID_POS 2

#define HISTORY_PREFIX_LEN 3
#define HISTORY_DERIVATION_TAG_POS HISTORY_PREFIX_LEN+0

#define HISTORY_PARENT1_POS HISTORY_PREFIX_LEN+1
#define HISTORY_PARENT2_POS HISTORY_PREFIX_LEN+2

#define HISTORY_PATH_POS HISTORY_PREFIX_LEN+1
#define HISTORY_PARA_PARENT1_POS HISTORY_PREFIX_LEN+2
#define HISTORY_PARA_PARENT2_POS HISTORY_PREFIX_LEN+3

#endif


#define WR_HISTORY_TAG_RESOLVE 1
#define WR_HISTORY_TAG_FACTORIAL 2
#define WR_HISTORY_TAG_PARA 3
#define WR_HISTORY_TAG_EQUALITY_REFLEXIVE 4
#define WR_HISTORY_TAG_SIMPLIFY 5
#define WR_HISTORY_TAG_PROPAGATE 6
#define WR_HISTORY_TAG_PROPINST 7
#define WR_HISTORY_TAG_INSTGEN 8
#define WR_HISTORY_TAG_EXTPROP 9
#define WR_HISTORY_TAG_ARITHINST 10
#define WR_HISTORY_TAG_GROUNDSAT 11 // the key ground_sat: the empty clause from the ground clauses of a clausal core
#define WR_HISTORY_TAG_GROUNDSPLIT 12 // the key ground_split: C1 | S(V) from a clause and a definition clause
#define WR_HISTORY_TAG_GROUNDSPLITDEF 13 // the key ground_split: the definition clause ~S(V) | C2 of a new predicate S
#define WR_HISTORY_TAG_GROUNDCC 14 // the key ground_cc: a conflict clause of the congruence closure (valid in logic with equality)
#define WR_HISTORY_TAG_GOALDEF 15 // the key flatten_goal: the definition t = $gfK of a new symbol (Reasoner/eqpreproc.c)
#define WR_HISTORY_TAG_INEQDEF 17 // the key ineq_split: a definition clause -p(X) | X = t or p(X) | X != t of a new predicate p (Reasoner/eqpreproc.c)
#define WR_HISTORY_TAG_AVATAR 18 // the key avatar: a split or a propositional step of the SAT refutation (Reasoner/avatar.c)

#define HISTORY_ARITH_PARENT_POS (HISTORY_PREFIX_LEN+1)
#define HISTORY_ARITH_SUBST_COUNT_POS (HISTORY_PREFIX_LEN+2)
#define HISTORY_ARITH_SUBST_START_POS (HISTORY_PREFIX_LEN+3)
#define HISTORY_ARITH_VAR_POS(n) (HISTORY_ARITH_SUBST_START_POS+((n)*2))
#define HISTORY_ARITH_VALUE_POS(n) (HISTORY_ARITH_SUBST_START_POS+((n)*2)+1)
#define HISTORY_ARITH_CUT_COUNT_POS(n) (HISTORY_ARITH_SUBST_START_POS+((n)*2))
#define HISTORY_ARITH_CUT_START_POS(n) (HISTORY_ARITH_CUT_COUNT_POS(n)+1)

#define WR_HISTORY_TAG_SHIFT 20
#define WR_HISTORY_EXTRA_SHIFT 16
#define WR_HISTORY_POS1_SHIFT 8
#define WR_HISTORY_TAG_URR 16 // the tags 1 to 18 are in use (see the list above); a new tag takes 19 or more, at most WR_HISTORY_TAG_BITS
#define WR_HISTORY_TAG_BITS 31
#define WR_HISTORY_POS_BITS 255 // a resolved position: the encoders clamp pos1 and pos2 to 8 bits
#define WR_HISTORY_EXTRA_BITS 15

#define WR_HISTORY_USED_BIT_POS  8                // if this bit is set (after decoding!) cl is marked used / given
// the key deriv_depth_weight: the derivation depth of a clause in the bits 16 to 23 of the
// decoded priority (the role uses the bits 0 to 3, the used bit is bit 8); written only when
// the key is above 0, so with the key 0 the field is as without it
#define WR_HISTORY_DEPTH_SHIFT 16
#define WR_HISTORY_DEPTH_MAX 255
#define WR_HISTORY_DEPTH_OF(decprio) ((int)(((decprio)>>WR_HISTORY_DEPTH_SHIFT)&WR_HISTORY_DEPTH_MAX))
#define WR_HISTORY_NODEPTH(decprio) ((decprio)&((((gint)1)<<WR_HISTORY_DEPTH_SHIFT)-1))
#define WR_HISTORY_GOAL_ROLENR 1                  // original goal
#define WR_HISTORY_ASSUMPTION_ROLENR 2            // original assumption
#define WR_HISTORY_FROMGOALASSUMPTION_ROLENR 3    // parents are both from goals and assumptions
#define WR_HISTORY_FROMGOAL_ROLENR 4              // some parents are goals, some are assumptions or axioms
#define WR_HISTORY_FROMASSUMPTION_ROLENR 5        // some parents are assumptions, some are axioms 
#define WR_HISTORY_AXIOM_ROLENR 10                // original axiom
#define WR_HISTORY_FROMAXIOM_ROLENR 11            // parents are only axioms
#define WR_HISTORY_EXTAXIOM_ROLENR 12             // direct axiom from external file

typedef struct {  
  int len;  // buf length
  int pos;     // next pos in buf to print
  char* buf;   // char array to print into
} printstr;

gint wr_build_input_history(glb* g, gptr cl1, char* name, gint priority);
gint wr_build_resolve_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2, gptr cut_clvec);
gint wr_build_instgen_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2, gptr cut_clvec);
gint wr_build_arithinst_history(glb* g, gptr parent, int subst_count,
                                const int* variables, const gint* values,
                                gptr cut_clvec);
gint wr_build_propagate_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2);
gint wr_build_factorial_history(glb* g, gptr cl, int pos1, int pos2, gptr cut_clvec);
gint wr_build_propinst_history(glb* g, gptr cl1, gint term, gptr cut_clvec);
gint wr_build_extprop_history(glb* g);
gint wr_build_urr_history(glb* g, gptr const* parents, int n, gptr cuts);
int wr_history_depth(glb* g, gint history);
gint wr_build_groundsat_history(glb* g, gptr parents, int n);
gint wr_build_groundsplit_history(glb* g, gptr cl, gptr defcl);
gint wr_build_groundsplitdef_history(glb* g, gptr c2cl, gptr parentcl);
gint wr_build_groundcc_history(glb* g);
gint wr_build_goaldef_history(glb* g);
gint wr_build_ineqdef_history(glb* g);
void wr_groundsplit_vars(glb* g, gint t, int* w, int* wn, int* v, int nv);
gint wr_build_para_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2, gptr cut_clvec,
                           gint path, int leftflag, int fromflag);
gint wr_build_simplify_history(glb* g, gptr cl, gptr cut_clvec, gptr rewrite_clvec);          

gint wr_calc_history_priority2(glb* g, gptr cl1, gptr cl2);

gint wr_encode_history_resolve(glb* g, int pos1, int pos2);
gint wr_encode_history_instgen(glb* g, int pos1, int pos2);
gint wr_encode_history_arithinst(glb* g);
gint wr_encode_history_propagate(glb* g, int pos1, int pos2);
gint wr_encode_history_factorial(glb* g, int pos1, int pos2);
gint wr_encode_history_propinst(glb* g);
gint wr_encode_history_extprop(glb* g);
gint wr_encode_history_groundsat(glb* g);
gint wr_encode_history_equality_reflexive(glb* g, int pos1);
gint wr_encode_history_para(glb* g, int pos1, int pos2, int leftflag);
gint wr_encode_history_simplify(glb* g);

int wr_get_history_tag(glb* g, gint head);
int wr_get_history_extra(glb* g, gint head);
int wr_get_history_pos1(glb* g, gint head);
int wr_get_history_pos2(glb* g, gint head);

void wr_set_history(glb* g, gptr clause, gint history);
gint wr_get_history(glb* g, gptr clause);

void wr_set_history_record_derived_order(glb* g, gptr rec);
void wr_set_history_record_given_order(glb* g, gptr rec);

void wr_set_input_history_clid(glb* g, gptr rec);
void wr_set_history_clid(glb* g, gptr rec);
gint wr_get_history_clid(glb* g, gptr rec);
gint wr_get_clid(glb* g, gptr clause);

void wr_show_history(glb* g, gint history);
gptr wr_flatten_history(glb* g, void* mpool, gint history, gptr cl, int depth, int* clnr, void **assoc);
int wr_flatten_history_addcl(glb* g, void* mpool, gint cl, int* clnr, void **assoc);
char* wr_print_flat_history(glb* g, void* mpool, int maxclnr, void **assoc);
char* wr_print_one_history
        (glb* g, void* mpool, gint history, gptr cl, char* clns, int maxclnr, void **assoc);
void wr_print_clause_name_history(glb* g, gint history);

int wr_show_result(glb* g, gint history);
char* wr_tptp_quote(const char* name, const char* suffix, int esc_backslash); // a TPTP name (histprint.c)
int wr_strprint_flat_history(glb* g, void* mpool, char** buf, int* blen, int bpos,
                             int maxclnr, void **assoc);
//char** wr_collect_inputs(glb* g,void **assoc, int* inputcountptr);
char** wr_collect_inputs(glb* g,void **assoc, int* inputcountptr);
int wr_strprint_inputs(glb* g, int inputcount, char** inputs, 
      int* skinputcount, char** skinputs,
      char** buf, int* blen, int bpos, void** assoc); 
int wr_strprint_one_history
        (glb* g, void* mpool, char** buf, int* blen, int bpos, 
         gint history, gptr cl, char* clns, int maxclnr, void **assoc,
         int skinputcount, char** skinputs);
int wr_strprint_history_extra(glb* g, char** buf, int* blen, int bpos, gint history);

void wr_set_history_record_field(glb* g, gptr rec, int pos, gint val);
gint wr_get_history_record_field(glb* g, gptr rec, int pos);
gptr wr_create_raw_history_record(glb* g, gint length, gptr buffer);
gptr wr_copy_raw_history_record(glb* g, gptr history, gptr buffer);

gint wr_decode_priority(glb* g, gint encpriority);

int wr_register_answer(glb* g, gptr cl, gint history);
int wr_enough_answers(glb* g);
int wr_have_answers(glb* g);
int wr_same_answers(glb* g, gptr cl1, gptr cl2, int uniquestrflag);

#endif
