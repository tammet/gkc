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

 /** @file groundsat.c
 * The ground step of the key ground_sat. The grounder of Reasoner/prop.c
 * (wr_cl_create_propinst) makes a ground instance of every input clause and
 * of every kept clause, with one constant for all variables, and stores it in
 * g->prop_clauses; the unit simplification of the grounder stays. This file
 * gives these clauses to PicoSAT through Reasoner/satsolver.h and, when they
 * are unsatisfiable, registers a proof whose parents are the ground clauses
 * of the clausal core.
 */

#include <time.h>
#include "rincludes.h"
#include "satsolver.h"
#include "groundsat.h"

/* the state of a run */
typedef struct {
  wr_satsolver* solver;
  int given;      // the next index of g->prop_clauses to give (from 2 on)
  gint* srcs;     // srcs[k]: the ground clause (an offset) of solver clause k
  int nsrcs;      // the solver clauses
  int capsrcs;    // the size of srcs
} wr_ground_sat_state;

static wr_ground_sat_state* wr_ground_sat_get(glb* g) {
  wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (st) return st;
  st=(wr_ground_sat_state*)sys_malloc(sizeof(wr_ground_sat_state));
  if (!st) return NULL;
  st->solver=wr_sat_new(1); // with the trace for the clausal core
  if (!st->solver) { sys_free(st); return NULL; }
  st->given=2; st->nsrcs=0; st->capsrcs=1024;
  st->srcs=(gint*)sys_malloc(sizeof(gint)*(st->capsrcs));
  if (!st->srcs) { wr_sat_free(st->solver); sys_free(st); return NULL; }
  (g->ground_sat_state)=(void*)st;
  return st;
}

int wr_ground_sat_active(glb* g) {
  if (!(g->ground_sat)) return 0;
  if ((g->ground_sat_min_slice)>0 && (g->max_run_dseconds)>0 &&
      (g->max_run_dseconds)<(g->ground_sat_min_slice)) return 0;
  return 1;
}

/* the key ground_pure: the solver is made again from all ground clauses of the
   run, without the clauses that the repeated pure-literal filter removes (a
   clause with a literal whose variable occurs with one sign only among the
   clauses left; repeated until no clause is removed), the unit clauses first
   and then the others by length (as eground). Returns the clauses given, -1 on
   an error. */

static int wr_ground_sat_add_pure(glb* g, wr_ground_sat_state* st) {
  void* db=g->db;
  cvec clauses=rotp(g,g->prop_clauses);
  int n=clauses[1]-2, i, j, len, nvars=(int)(g->prop_counter)+1, changed, given=0, l, removed=0;
  int *alive=NULL, *pos=NULL, *neg=NULL;
  int lits[GROUND_SAT_MAX_LEN+1];
  gptr rec;
  UNUSED(db);
  if (n<=0) return 0;
  alive=(int*)sys_malloc(sizeof(int)*n);
  pos=(int*)sys_malloc(sizeof(int)*nvars); neg=(int*)sys_malloc(sizeof(int)*nvars);
  if (!alive || !pos || !neg) { if (alive) sys_free(alive); if (pos) sys_free(pos); if (neg) sys_free(neg); return -1; }
  for(i=0;i<nvars;i++) { pos[i]=0; neg[i]=0; }
  for(i=0;i<n;i++) {
    rec=rotp(g,clauses[i+2]);
    len=(rec ? wg_count_prop_clause_atoms(db,rec) : 0);
    alive[i]=(len>0 && len<=GROUND_SAT_MAX_LEN);
    if (!alive[i]) continue;
    for(j=0;j<len;j++) {
      gint x=wg_get_prop_clause_atom(db,rec,j);
      if (x>0 && x<nvars) pos[x]++; else if (x<0 && -x<nvars) neg[-x]++;
    }
  }
  do {
    changed=0;
    for(i=0;i<n;i++) {
      if (!alive[i]) continue;
      rec=rotp(g,clauses[i+2]); len=wg_count_prop_clause_atoms(db,rec);
      for(j=0;j<len;j++) {
        gint x=wg_get_prop_clause_atom(db,rec,j);
        int v=(int)(x>0 ? x : -x);
        if (v>=nvars) continue;
        if ((x>0 && neg[v]==0) || (x<0 && pos[v]==0)) break; // a pure literal
      }
      if (j<len) {
        alive[i]=0; changed=1; removed++;
        for(j=0;j<len;j++) {
          gint x=wg_get_prop_clause_atom(db,rec,j);
          if (x>0 && x<nvars) pos[x]--; else if (x<0 && -x<nvars) neg[-x]--;
        }
      }
    }
  } while (changed);
  // a new solver: the unit clauses first, then the others by length
  wr_sat_free(st->solver);
  st->solver=wr_sat_new(1);
  st->nsrcs=0;
  if (!st->solver) { sys_free(alive); sys_free(pos); sys_free(neg); return -1; }
  for(l=1; l<=GROUND_SAT_MAX_LEN; l++) {
    for(i=0;i<n;i++) {
      int idx;
      if (!alive[i]) continue;
      rec=rotp(g,clauses[i+2]); len=wg_count_prop_clause_atoms(db,rec);
      if (len!=l) continue;
      for(j=0;j<len;j++) lits[j]=(int)wg_get_prop_clause_atom(db,rec,j);
      idx=wr_sat_add_clause(st->solver,lits,len);
      if (idx<0) continue;
      if (idx>=st->capsrcs) {
        gint* ns=(gint*)sys_realloc(st->srcs,sizeof(gint)*2*(st->capsrcs));
        if (!ns) { sys_free(alive); sys_free(pos); sys_free(neg); return -1; }
        st->srcs=ns; st->capsrcs=2*(st->capsrcs);
      }
      st->srcs[idx]=clauses[i+2];
      if (idx>=st->nsrcs) st->nsrcs=idx+1;
      given++;
    }
  }
  st->given=clauses[1];
  (g->stat_ground_pure_removed)=removed;
  (g->stat_ground_sat_given)+=given;
  sys_free(alive); sys_free(pos); sys_free(neg);
  return given;
}

int wr_ground_sat_add(glb* g) {
  void* db=g->db;
  wr_ground_sat_state* st=wr_ground_sat_get(g);
  cvec clauses;
  gptr rec;
  int i, j, len, n=0, idx;
  int lits[GROUND_SAT_MAX_LEN+1];
  UNUSED(db);
  if (!st) return -1;
  if (!(g->prop_clauses)) return 0;
  if (g->ground_pure) return wr_ground_sat_add_pure(g,st);
  clauses=rotp(g,g->prop_clauses);
  for(i=st->given; i<clauses[1]; i++) {
    rec=rotp(g,clauses[i]);
    if (!rec) continue;
    len=wg_count_prop_clause_atoms(db,rec);
    if (len<=0 || len>GROUND_SAT_MAX_LEN) continue;
    for(j=0;j<len;j++) lits[j]=(int)wg_get_prop_clause_atom(db,rec,j);
    idx=wr_sat_add_clause(st->solver,lits,len);
    if (idx<0) continue;
    if (idx>=st->capsrcs) {
      gint* ns=(gint*)sys_realloc(st->srcs,sizeof(gint)*2*(st->capsrcs));
      if (!ns) return -1;
      st->srcs=ns; st->capsrcs=2*(st->capsrcs);
    }
    st->srcs[idx]=clauses[i];
    if (idx>=st->nsrcs) st->nsrcs=idx+1;
    n++;
  }
  st->given=i;
  (g->stat_ground_sat_given)+=n;
  return n;
}

int wr_ground_sat_solve(glb* g, int decision_limit) {
  wr_ground_sat_state* st=wr_ground_sat_get(g);
  int res, k, ncore=0;
  gptr parents;
  gint history;
  if (!st) return WR_SAT_UNKNOWN;
  (g->stat_ground_sat_steps)++;
  res=wr_sat_solve(st->solver,decision_limit);
  if (res==WR_SAT_UNKNOWN) (g->stat_ground_sat_unknown)++;
  if (res!=WR_SAT_UNSATISFIABLE) return res;
  // the proof: the empty clause from the ground clauses of the clausal core
  for(k=0;k<st->nsrcs;k++) if (wr_sat_in_core(st->solver,k)==1) ncore++;
  parents=(gptr)sys_malloc(sizeof(gint)*(ncore+1));
  if (!parents) return WR_SAT_UNKNOWN;
  ncore=0;
  for(k=0;k<st->nsrcs;k++) if (wr_sat_in_core(st->solver,k)==1) parents[ncore++]=st->srcs[k];
  history=wr_build_groundsat_history(g,parents,ncore);
  sys_free(parents);
  (g->proof_found)=1;
  (g->proof_history)=history;
  wr_register_answer(g,NULL,history);
  return res;
}

void wr_ground_sat_end(glb* g) {
  wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (!st) return;
  wr_sat_free(st->solver);
  sys_free(st->srcs);
  sys_free(st);
  (g->ground_sat_state)=NULL;
}

int wr_ground_sat_step(glb* g) {
  int res;
  clock_t t0=clock();
  if (!wr_ground_sat_active(g)) return 0;
  if (wr_ground_sat_add(g)<0) return -1;
  res=wr_ground_sat_solve(g,g->ground_sat_decisions);
  if ((g->ground_stages) && res!=WR_SAT_UNSATISFIABLE && !(g->proof_found)) {
    // the key ground_stages: the later stages, each followed by a solve, until a proof, the
    // cap ground_sat_clauses or the end of the list of constants
    int stage, sres;
    for(stage=1; ; stage++) {
      sres=wr_ground_add_stage(g,stage);
      if (sres==2) return 2;     // a contradiction found by the grounding
      if (sres!=0) break;
      if (wr_ground_sat_add(g)<0) return -1;
      res=wr_ground_sat_solve(g,g->ground_sat_decisions);
      if (res==WR_SAT_UNSATISFIABLE) break;
    }
  }
  (g->ground_sat_done)=1;
  if ((g->print_flag) && (g->print_level_flag)>=20) {
    wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
    if (GROUND_INST_ON(g)) {
      int ci;
      if (!(g->ground_consts)) wr_ground_make_consts(g);
      printf("%% ground_sat: %d constants in the list:",(g->ground_nconsts));
      for(ci=0; ci<(g->ground_nconsts) && ci<20; ci++) { printf(" "); wr_print_term(g,(g->ground_consts)[ci]); }
      if ((g->ground_nconsts)>20) printf(" ...");
      printf("\n");
    }
    printf("%% ground_sat: the constant ");
    wr_print_term(g,(g->in_max_const_ucount) ? (g->in_max_occ_const) : encode_smallint(1));
    printf(" (counted occurrences %d)\n",(int)(g->in_max_const_ucount));
    printf("%% ground_sat: %d ground clauses, %d atoms, %s, solver memory at most %ld bytes\n",
      st ? wr_sat_clause_count(st->solver) : 0, st ? wr_sat_var_count(st->solver) : 0,
      res==WR_SAT_UNSATISFIABLE ? "unsatisfiable" : (res==WR_SAT_SATISFIABLE ? "satisfiable" : "unknown"),
      st ? wr_sat_max_bytes(st->solver) : 0L);
  }
  (g->stat_ground_sat_ms)+=(int)(1000.0*(double)(clock()-t0)/(double)CLOCKS_PER_SEC);
  return (res==WR_SAT_UNSATISFIABLE || (g->proof_found)) ? 2 : 0;
}
