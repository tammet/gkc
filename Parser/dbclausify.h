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

 /** @file dbclausify.h
 *  Top level/generic headers and defs for the clausifier
 *
 */

#ifndef DEFINED_DBCLAUSIFY_H
#define DEFINED_DBCLAUSIFY_H

#include "../Db/dballoc.h"
#include "../Reasoner/mem.h"
#include "../Reasoner/glb.h" 

#define NEWVAR_PREFIX "X"

void* wr_clausify_formula(glb* g, void* mpool, void* frm, void* clrole, void* skname);
extern int wr_cnf_pred_elim; // the key cnf_pred_elim: 1 bounded predicate elimination, without equality
extern int wr_cnf_pure; // the key cnf_pure: 1 the removal of clauses with a pure predicate
extern int wr_cnf_eq_res_del; // the switch cnf_eq_res_del: 1 equality resolution with deletion on the input clauses
extern int wr_cnf_neg_eqv; // the switch cnf_neg_eqv: 1 a negated equivalence in conjunctive form
extern int wr_cnf_def_onedir; // the switch cnf_def_onedir: 1 the old definitions in one direction
extern int wr_cnf_naming; // the key cnf_naming: 0 off, N the naming threshold (set before the import)
void* wr_clausify_negpush(glb* g, void* mpool, void* frm, int sign);
void* wr_clausify_copy(glb* g, void* mpool, void* term);
void* wr_clausify_copy_out(glb* g, void* keep, void* tmp, void* x);
extern void* wr_cnf_keep_mpool;
void* wr_cnf_table_head(void);
void wr_cnf_set_table_head(void* h);
void wr_cnf_undo_begin(glb* g);
int wr_cnf_undo_flush(glb* g);
void wr_cnf_undo_end(void);
int wr_cnf_undo_ok(void);
void wr_cnf_undo_apply(glb* g);
void wr_cnf_undo_abort(glb* g);

void* wr_clausify_miniscope(glb* g, void* mpool, void* frm);
void *wr_miniscope_freeoccs(glb* g, void* mpool, void* vars, void* frm);
int wr_freeoccs_invars(glb* g, void* mpool, void* vars, void* frm);
void* wr_miniscope_varssubset(glb* g, void* mpool, void* vars, void* boundvars);
void* wr_add_freeoccs(glb* g, void* mpool, void* vars, void* termoccs);

void* wr_clausify_skolemize(glb* g, void* mpool, void* frm, void* vars, int* varnr);
void* wr_clausify_append_vars
        (glb* g, void* mpool, void* assoc, void* varlist, int allflag, int *varnr);
void wr_clausify_replace_vars(glb* g, void* mpool, void* assoc, void* term);
void* wr_clausify_distribute(glb* g, void* mpool, void* frm, void **defs, int indef);
int wr_clausify_dist_complexity(glb* g, void* term, int reverses);
int wr_clausify_isliteral(glb* g, void* frm);
int wr_clausify_collect_vars(glb* g, void* term, gptr* vars, int *count, int max);
void* wr_clausify_makedef(glb* g, void* mpool, void* frm, void **defs); 

void* wr_flatten_logclause(glb* g,void* mpool, void* cl);
int wr_is_logtruth(glb* g, void* cl);
int wr_is_logconst(glb* g, void* cl);
void* wr_flatten_logclause_or(glb* g,void* mpool, void* cl);

//void* wr_clausify_clauselist(glb* g,void* mpool,cvec clvec,void* clauselist);

#endif
