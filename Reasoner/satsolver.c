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

 /** @file satsolver.c
 * The interface of gkc to PicoSAT (Picosat/picosat.c, version 965, MIT
 * licence, Armin Biere). Every call of PicoSAT is in this file. PicoSAT
 * gets its memory through the functions below, which use the memory
 * functions of gkc (Reasoner/mem.h) and count the bytes.
 */

#include <stdlib.h>
#include <stddef.h>
#include <time.h>
#include "mem.h"
#include "satsolver.h"
#include "../Picosat/picosat.h"

#define WR_SAT_PLAIN_VARS 1000000 // with a deadline and more variables, no failed-literal probing
#define WR_SAT_SLICE 2000000ULL // the propagations of one slice of a solve with a deadline (the default of the key ground_sat_slice)

struct wr_satsolver {
  PicoSAT* ps;
  int core;        // 1: the trace for the clausal core is on
  int nclauses;    // clauses added
  long bytes;      // bytes held now
  long maxbytes;   // bytes held at most
  long deadline;   // clock() at which a solve is interrupted, or 0
  long slices;     // the calls of PicoSAT made by solves with a deadline
  long slice;      // the propagations of one slice
};

/* the interrupt of PicoSAT (checked after some decisions): the deadline passed */
static int wr_sat_interrupted(void* state) {
  wr_satsolver* s=(wr_satsolver*)state;
  return (s->deadline>0 && (long)clock()>=s->deadline) ? 1 : 0;
}

/* the memory functions of PicoSAT: the state is the solver */

static void* wr_sat_malloc(void* state, size_t size) {
  wr_satsolver* s=(wr_satsolver*)state;
  void* p=sys_malloc(size);
  if (p) {
    s->bytes+=(long)size;
    if (s->bytes>s->maxbytes) s->maxbytes=s->bytes;
  }
  return p;
}

/* the realloc of PicoSAT: the count changes by newsize-oldsize (also for a
   reallocation to size 0) */
static void* wr_sat_realloc(void* state, void* ptr, size_t oldsize, size_t newsize) {
  wr_satsolver* s=(wr_satsolver*)state;
  void* p=sys_realloc(ptr,newsize);
  if (p || !newsize) {
    s->bytes+=(long)newsize-(long)oldsize;
    if (s->bytes>s->maxbytes) s->maxbytes=s->bytes;
  }
  return p;
}

/* the free of PicoSAT: size is the size PicoSAT allocated */
static void wr_sat_mfree(void* state, void* ptr, size_t size) {
  wr_satsolver* s=(wr_satsolver*)state;
  if (!ptr) return;
  s->bytes-=(long)size;
  sys_free(ptr);
}

/* a new solver with the memory functions above; core 1 switches on the
   trace for the clausal core and the RUP proof. NULL when the memory runs
   out. The caller frees it with wr_sat_free. */
wr_satsolver* wr_sat_new(int core) {
  wr_satsolver* s=(wr_satsolver*)sys_malloc(sizeof(wr_satsolver));
  if (!s) return NULL;
  s->core=0; s->nclauses=0; s->bytes=0; s->maxbytes=0; s->deadline=0; s->slices=0; s->slice=(long)WR_SAT_SLICE;
  s->ps=picosat_minit(s,wr_sat_malloc,wr_sat_realloc,wr_sat_mfree);
  if (!s->ps) { sys_free(s); return NULL; }
  // the trace must be switched on before any clause is added; it works only
  // when picosat.c is compiled with -DTRACE (the build scripts do it)
  if (core) s->core=(picosat_enable_trace_generation(s->ps) ? 1 : 0);
  return s;
}

/* adds the clause of the n nonzero literals lits (variables from 1 on);
   returns its index (from 0 on, in the order of the adds), or -1 for a
   literal 0. Allowed also between solves (the solver is incremental). */
int wr_sat_add_clause(wr_satsolver* s, int* lits, int n) {
  int i, idx=-1;
  for(i=0;i<n;i++) if (!lits[i]) return -1;
  for(i=0;i<n;i++) picosat_add(s->ps,lits[i]);
  idx=picosat_add(s->ps,0); // the index of the clause, from 0 on
  s->nclauses++;
  return idx;
}

/* a solve with a deadline goes in slices of WR_SAT_SLICE propagations: PicoSAT
   asks the interrupt only once per 1024 decisions, and on a large set these take
   seconds; the propagation limit ends a slice, the clock is read, and the solve
   goes on while time is left. PicoSAT keeps its learned clauses and its trace
   between the calls. The decision limit counts over all slices. */

int wr_sat_solve(wr_satsolver* s, int decision_limit) {
  int res;
  if (s->deadline<=0) res=picosat_sat(s->ps,decision_limit);
  else {
    // the probing of failed literals that PicoSAT makes before its search reads
    // no interrupt and no propagation limit; on a set of millions of variables
    // its sort alone takes seconds (8 s on 8.3 million), so with a deadline and
    // more than WR_SAT_PLAIN_VARS variables the solve is plain (no probing)
    if (picosat_variables(s->ps)>WR_SAT_PLAIN_VARS) picosat_set_plain(s->ps,1);
    unsigned long long d0=picosat_decisions(s->ps);
    for(;;) {
      int dl=decision_limit;
      unsigned long long p0=picosat_propagations(s->ps);
      if (decision_limit>=0) {
        unsigned long long used=picosat_decisions(s->ps)-d0;
        if (used>=(unsigned long long)decision_limit) { res=PICOSAT_UNKNOWN; break; }
        dl=decision_limit-(int)used;
      }
      picosat_set_propagation_limit(s->ps,p0+(unsigned long long)(s->slice));
      res=picosat_sat(s->ps,dl);
      picosat_set_propagation_limit(s->ps,~0ULL);
      s->slices++;
      if (res!=PICOSAT_UNKNOWN) break;
      if ((long)clock()>=s->deadline) break;
      if (picosat_propagations(s->ps)<p0+(unsigned long long)(s->slice)) break; // the decision limit or the interrupt ended it
    }
  }
  if (res==PICOSAT_UNSATISFIABLE) return WR_SAT_UNSATISFIABLE;
  if (res==PICOSAT_SATISFIABLE) return WR_SAT_SATISFIABLE;
  return WR_SAT_UNKNOWN;
}

/* the value of var in the model of the last satisfiable solve: 1 true,
   -1 false, 0 unknown or out of range */
int wr_sat_value(wr_satsolver* s, int var) {
  if (var<=0 || var>picosat_variables(s->ps)) return 0;
  return picosat_deref(s->ps,var);
}

/* after an unsatisfiable solve: 1 when the clause of clause_index is in
   the clausal core, 0 when not, -1 without the trace */
int wr_sat_in_core(wr_satsolver* s, int clause_index) {
  if (!s->core) return -1;
  if (clause_index<0 || clause_index>=picosat_added_original_clauses(s->ps)) return 0;
  return picosat_coreclause(s->ps,clause_index) ? 1 : 0;
}

/* after an unsatisfiable solve with the trace: writes the RUP proof to
   trace and rewinds it for the reader (wr_rup_replay); 0 on a failure */
int wr_sat_write_rup(wr_satsolver* s, FILE* trace) {
  if (!trace || !s->core || picosat_res(s->ps)!=PICOSAT_UNSATISFIABLE) return 0;
  picosat_write_rup_trace(s->ps,trace);
  return fflush(trace)==0 && !ferror(trace) && fseek(trace,0,SEEK_SET)==0;
}

/* the counts and limits of the solver: clauses added, variables, bytes
   held now and at most, the deadline (clock() value, 0 none), the slices,
   the default phase (0-3, as picosat_set_global_default_phase) and the
   propagations of a slice (0 or less: the default WR_SAT_SLICE) */
int wr_sat_clause_count(wr_satsolver* s) { return s->nclauses; }

int wr_sat_var_count(wr_satsolver* s) { return picosat_variables(s->ps); }

long wr_sat_bytes(wr_satsolver* s) { return s->bytes; }

long wr_sat_max_bytes(wr_satsolver* s) { return s->maxbytes; }

/* sets the deadline of the next solves (a clock() value, 0 for none) and
   the interrupt that PicoSAT checks */
void wr_sat_set_deadline(wr_satsolver* s, long deadline) {
  s->deadline=deadline;
  picosat_set_interrupt(s->ps,(deadline>0 ? (void*)s : NULL),(deadline>0 ? wr_sat_interrupted : NULL));
}

long wr_sat_get_deadline(wr_satsolver* s) { return s->deadline; }

long wr_sat_slices(wr_satsolver* s) { return s->slices; }

void wr_sat_set_phase(wr_satsolver* s, int phase) { if (s && s->ps && phase>=0 && phase<=3) picosat_set_global_default_phase(s->ps,phase); }

void wr_sat_set_slice(wr_satsolver* s, long propagations) { s->slice=(propagations>0 ? propagations : (long)WR_SAT_SLICE); }

/* frees the solver and all memory of PicoSAT; s may be NULL */
void wr_sat_free(wr_satsolver* s) {
  if (!s) return;
  if (s->ps) picosat_reset(s->ps);
  sys_free(s);
}
