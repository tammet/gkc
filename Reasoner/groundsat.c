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
  return res==WR_SAT_UNSATISFIABLE ? 2 : 0;
}
