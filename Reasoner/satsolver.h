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

 /** @file satsolver.h
 * The interface of gkc to a propositional solver (PicoSAT, Picosat/).
 * No other file of gkc calls PicoSAT.
 */

#ifndef DEFINED_SATSOLVER_H
#define DEFINED_SATSOLVER_H

#include <stdio.h>

#define WR_SAT_UNKNOWN 0        // the decision limit was reached
#define WR_SAT_SATISFIABLE 10
#define WR_SAT_UNSATISFIABLE 20

/* one solver: a set of propositional clauses over the variables 1, 2, ...
   (a literal is a variable or its negation, as in DIMACS) */
typedef struct wr_satsolver wr_satsolver;

/* a new solver; with core 1 the solver keeps the trace that wr_sat_in_core
   needs. NULL when no memory is left. */
wr_satsolver* wr_sat_new(int core);

/* add the clause lits[0..n-1]; returns the index of the clause (0, 1, ...,
   in the order of adding) or -1 for a literal 0 */
int wr_sat_add_clause(wr_satsolver* s, int* lits, int n);

/* solve the clauses added so far; a negative decision limit is no limit.
   Returns WR_SAT_UNSATISFIABLE, WR_SAT_SATISFIABLE or WR_SAT_UNKNOWN. */
int wr_sat_solve(wr_satsolver* s, int decision_limit);

/* after WR_SAT_SATISFIABLE: 1 when the variable is true in the model,
   -1 when it is false, 0 when it has no value */
int wr_sat_value(wr_satsolver* s, int var);

/* after WR_SAT_UNSATISFIABLE of a solver made with core 1: 1 when the
   clause with this index is in the clausal core (a set of the added clauses
   that is unsatisfiable by itself), else 0; -1 when the solver has no trace */
int wr_sat_in_core(wr_satsolver* s, int clause_index);

/* The final UNSAT certificate, with its RUP header and learned rows. */
int wr_sat_write_rup(wr_satsolver* s, FILE* trace);

/* the number of clauses added and of variables used */
int wr_sat_clause_count(wr_satsolver* s);
int wr_sat_var_count(wr_satsolver* s);

/* the bytes of memory the solver holds now and at most */
long wr_sat_bytes(wr_satsolver* s);
long wr_sat_max_bytes(wr_satsolver* s);

/* a deadline in CPU time (clock()); a solve that passes it ends as
   WR_SAT_UNKNOWN; 0: no deadline */
void wr_sat_set_deadline(wr_satsolver* s, long deadline);

long wr_sat_get_deadline(wr_satsolver* s); // the deadline set, or 0

/* the calls of PicoSAT made by solves with a deadline (a solve with a deadline
   goes in slices of a bounded number of propagations) */
long wr_sat_slices(wr_satsolver* s);
void wr_sat_set_slice(wr_satsolver* s, long propagations); // 0: the default

/* PicoSAT's default phase of a decision variable: 0 false, 1 true, 2
   Jeroslow-Wang (PicoSAT's default), 3 random */
void wr_sat_set_phase(wr_satsolver* s, int phase);

/* free the solver and all its memory */
void wr_sat_free(wr_satsolver* s);

#endif
