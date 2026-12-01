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

 /** @file groundsat.h
 * The ground step of the key ground_sat: the ground clauses that the
 * grounder of Reasoner/prop.c makes are given to PicoSAT
 * (Reasoner/satsolver.h); an unsatisfiable set is a proof.
 */

#ifndef DEFINED_GROUNDSAT_H
#define DEFINED_GROUNDSAT_H

#include "glb.h"

/* the three operations on the state of a run (g->ground_sat_state, made at
   the first call): give the solver the ground clauses made since the last
   call (returns their number, -1 on an error); solve within the decision
   limit (WR_SAT_UNSATISFIABLE, WR_SAT_SATISFIABLE or WR_SAT_UNKNOWN; on
   WR_SAT_UNSATISFIABLE the proof is registered); end (frees the state) */
int wr_ground_sat_add(glb* g);
int wr_ground_sat_solve(glb* g, int decision_limit);
int wr_ground_sat_solve_once(glb* g, int decision_limit); // without the repeats within the share

/* the experiment mode (the key ground_sat_exp): the grounding for at most N
   seconds after a slice of N seconds, then the solver for at most N seconds */
int wr_ground_sat_exp_step(glb* g);
void wr_ground_sat_end(glb* g);

/* the step of a run: add, then solve with g->ground_sat_decisions. Returns
   2 when a proof was found, 0 when not, -1 on an error. */
int wr_ground_sat_step(glb* g);

/* 1 when the step runs in this run: the key is on and the slice of the run
   is not shorter than ground_sat_min_slice */
int wr_ground_sat_active(glb* g);

/* the value of a variable in the model of the last solve (1, -1; 0 when the
   last solve did not say satisfiable); instgen 3: the solver check during the
   search (2 a proof, 1 a new model, 0 no solve or no model) */
int wr_ground_sat_value(glb* g, int var);
/* the key ground_cc: the state of the closure freed; the median and the
   largest length of the conflict clauses of the run */
void wr_ground_cc_reset(void);
void wr_ground_cc_lens(int* median, int* largest);
/* the key ground_match 5: 1 when the classes of the last closure are complete;
   the matches of the trigger terms trig[0..ntrig-1] (with the clause variables
   nums[0..nv-1]) modulo the classes. For each match the variables are bound in
   g->varbanks and cb(g,ctx,1) is called; cb(g,ctx,0) is asked now and then
   whether to stop (nonzero: stop). Returns -1 when the classes are not
   ready, 1 when cb stopped it, else 0. */
int wr_ground_cc_ready(void);
/* 1 when a compound ground term or atom of the closure has the symbol sym, 0
   when none has, -1 when the classes are not ready */
int wr_ground_cc_has_sym(gint sym);
int wr_ground_cc_ematch(glb* g, gint* trig, int ntrig, int* nums, int nv, int (*cb)(glb*,void*,int), void* ctx);
int wr_instgen_solver_check(glb* g, int force);

/* the check of the input clauses with its own time: every input clause
   grounded (2 a contradiction found, -1 an error, else 0) */
int wr_ground_sat_input_all(glb* g);

/* the key ground_eq_res: the clause that the check reads for the input clause
   cl at the position i of the clause list (a copy after equality resolution
   with deletion, or cl) */
gptr wr_ground_input_clause(glb* g, gptr cl, long i);
long wr_ground_copy_input(glb* g, void* db);
long wr_ground_copy_bytes(void);
gptr wr_ground_input_original(glb* g, gptr cl, long i);

/* the key ground_check_run: the state of the check kept in the process (the
   closure, the matching, the copies, the counters) made empty */
void wr_ground_check_reset(glb* g);

/* the end of the share of the slice of the run in clock() ticks, or 0 */
long wr_ground_sat_deadline(glb* g);

#endif
