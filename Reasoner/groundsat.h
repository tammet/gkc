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
void wr_ground_sat_end(glb* g);

/* the step of a run: add, then solve with g->ground_sat_decisions. Returns
   2 when a proof was found, 0 when not, -1 on an error. */
int wr_ground_sat_step(glb* g);

/* 1 when the step runs in this run: the key is on and the slice of the run
   is not shorter than ground_sat_min_slice */
int wr_ground_sat_active(glb* g);

#endif
