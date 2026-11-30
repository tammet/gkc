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

struct wr_satsolver {
  PicoSAT* ps;
  int core;        // 1: the trace for the clausal core is on
  int nclauses;    // clauses added
  long bytes;      // bytes held now
  long maxbytes;   // bytes held at most
  long deadline;   // clock() at which a solve is interrupted, or 0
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

static void* wr_sat_realloc(void* state, void* ptr, size_t oldsize, size_t newsize) {
  wr_satsolver* s=(wr_satsolver*)state;
  void* p=sys_realloc(ptr,newsize);
  if (p || !newsize) {
    s->bytes+=(long)newsize-(long)oldsize;
    if (s->bytes>s->maxbytes) s->maxbytes=s->bytes;
  }
  return p;
}

static void wr_sat_mfree(void* state, void* ptr, size_t size) {
  wr_satsolver* s=(wr_satsolver*)state;
  if (!ptr) return;
  s->bytes-=(long)size;
  sys_free(ptr);
}

wr_satsolver* wr_sat_new(int core) {
  wr_satsolver* s=(wr_satsolver*)sys_malloc(sizeof(wr_satsolver));
  if (!s) return NULL;
  s->core=0; s->nclauses=0; s->bytes=0; s->maxbytes=0; s->deadline=0;
  s->ps=picosat_minit(s,wr_sat_malloc,wr_sat_realloc,wr_sat_mfree);
  if (!s->ps) { sys_free(s); return NULL; }
  // the trace must be switched on before any clause is added; it works only
  // when picosat.c is compiled with -DTRACE (the build scripts do it)
  if (core) s->core=(picosat_enable_trace_generation(s->ps) ? 1 : 0);
  return s;
}

int wr_sat_add_clause(wr_satsolver* s, int* lits, int n) {
  int i, idx=-1;
  for(i=0;i<n;i++) if (!lits[i]) return -1;
  for(i=0;i<n;i++) picosat_add(s->ps,lits[i]);
  idx=picosat_add(s->ps,0); // the index of the clause, from 0 on
  s->nclauses++;
  return idx;
}

int wr_sat_solve(wr_satsolver* s, int decision_limit) {
  int res=picosat_sat(s->ps,decision_limit);
  if (res==PICOSAT_UNSATISFIABLE) return WR_SAT_UNSATISFIABLE;
  if (res==PICOSAT_SATISFIABLE) return WR_SAT_SATISFIABLE;
  return WR_SAT_UNKNOWN;
}

int wr_sat_value(wr_satsolver* s, int var) {
  if (var<=0 || var>picosat_variables(s->ps)) return 0;
  return picosat_deref(s->ps,var);
}

int wr_sat_in_core(wr_satsolver* s, int clause_index) {
  if (!s->core) return -1;
  if (clause_index<0 || clause_index>=picosat_added_original_clauses(s->ps)) return 0;
  return picosat_coreclause(s->ps,clause_index) ? 1 : 0;
}

int wr_sat_clause_count(wr_satsolver* s) { return s->nclauses; }

int wr_sat_var_count(wr_satsolver* s) { return picosat_variables(s->ps); }

long wr_sat_bytes(wr_satsolver* s) { return s->bytes; }

long wr_sat_max_bytes(wr_satsolver* s) { return s->maxbytes; }

void wr_sat_set_deadline(wr_satsolver* s, long deadline) {
  s->deadline=deadline;
  picosat_set_interrupt(s->ps,(deadline>0 ? (void*)s : NULL),(deadline>0 ? wr_sat_interrupted : NULL));
}

long wr_sat_get_deadline(wr_satsolver* s) { return s->deadline; }

void wr_sat_free(wr_satsolver* s) {
  if (!s) return;
  if (s->ps) picosat_reset(s->ps);
  sys_free(s);
}
