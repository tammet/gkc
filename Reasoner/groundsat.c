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
  int sat;        // 1 when the last solve said satisfiable (the model is valid)
  long iglimit;   // instgen 3: the ground clauses at which the next solve comes
  int igsince;    // instgen 3: the given clauses since the last solve
} wr_ground_sat_state;

static wr_ground_sat_state* wr_ground_sat_get(glb* g) {
  wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (st) return st;
  st=(wr_ground_sat_state*)sys_malloc(sizeof(wr_ground_sat_state));
  if (!st) return NULL;
  st->solver=wr_sat_new(1); // with the trace for the clausal core
  if (!st->solver) { sys_free(st); return NULL; }
  st->given=2; st->nsrcs=0; st->capsrcs=1024; st->sat=0; st->iglimit=0; st->igsince=0;
  st->srcs=(gint*)sys_malloc(sizeof(gint)*(st->capsrcs));
  if (!st->srcs) { wr_sat_free(st->solver); sys_free(st); return NULL; }
  (g->ground_sat_state)=(void*)st;
  return st;
}

/* the end of the share of the slice of the run in clock() ticks, or 0: no
   limit known. The share is ground_sat percent of the run limit (max_run_dseconds,
   max_run_seconds, or for a run without one max_seconds); the step runs after the
   search stopped at the rest, so the deadline is the end of the run limit; at the
   check of the input clauses (before the search) the step gets the share itself. */
long wr_ground_sat_deadline(glb* g) {
  double lim=0, used;
  clock_t start;
  if (g->max_run_dseconds) lim=(g->max_run_dseconds)/10.0;
  else if (g->max_run_seconds) lim=(double)(g->max_run_seconds);
  if (lim>0) {
    start=(g->run_start_clock);
  } else if (g->max_seconds) {
    lim=(double)(g->max_seconds);
    start=(clock_t)(dbmemsegh(g->db)->allruns_start_clock);
  } else return 0;
  used=(double)(clock()-start)/(double)CLOCKS_PER_SEC;
  if (!(g->ground_sat_done) && used<(1.0-(double)(g->ground_sat)/100.0)*lim) {
    // before the search (the check of the input clauses): the share alone
    return (long)(clock()+(clock_t)(((double)(g->ground_sat)/100.0)*lim*(double)CLOCKS_PER_SEC));
  }
  return (long)(start+(clock_t)(lim*(double)CLOCKS_PER_SEC));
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

/* the literals of a ground clause for the solver: a buffer that grows, so a
   ground clause of any length reaches the solver (the grounder itself skips a
   clause longer than GROUND_SAT_MAX_LEN unless instgen is on) */
static int* wr_gs_lits=NULL; static int wr_gs_litscap=0;

static int* wr_gs_litbuf(int len) {
  if (len+1>wr_gs_litscap) {
    int nc=(len+1>2*wr_gs_litscap ? len+1 : 2*wr_gs_litscap);
    int* nb=(int*)sys_realloc(wr_gs_lits,sizeof(int)*nc);
    if (!nb) return NULL;
    wr_gs_lits=nb; wr_gs_litscap=nc;
  }
  return wr_gs_lits;
}

static int wr_ground_sat_add_pure(glb* g, wr_ground_sat_state* st) {
  void* db=g->db;
  cvec clauses=rotp(g,g->prop_clauses);
  int n=clauses[1]-2, i, j, len, nvars=(int)(g->prop_counter)+1, changed, given=0, l, removed=0;
  int *alive=NULL, *pos=NULL, *neg=NULL, maxlen=0;
  int* lits;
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
    alive[i]=(len>0);
    if (!alive[i]) continue;
    if (len>maxlen) maxlen=len;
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
  lits=wr_gs_litbuf(maxlen);
  if (!lits) { sys_free(alive); sys_free(pos); sys_free(neg); return -1; }
  for(l=1; l<=maxlen; l++) {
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
  int* lits;
  UNUSED(db);
  if (!st) return -1;
  if (!(g->prop_clauses)) return 0;
  if (g->ground_pure) return wr_ground_sat_add_pure(g,st);
  clauses=rotp(g,g->prop_clauses);
  for(i=st->given; i<clauses[1]; i++) {
    rec=rotp(g,clauses[i]);
    if (!rec) continue;
    len=wg_count_prop_clause_atoms(db,rec);
    if (len<=0) continue;
    lits=wr_gs_litbuf(len);
    if (!lits) return -1;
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

static int wr_ground_sat_solve_core(glb* g, int decision_limit, int repeat);

int wr_ground_sat_solve_once(glb* g, int decision_limit) { return wr_ground_sat_solve_core(g,decision_limit,0); }

int wr_ground_sat_solve(glb* g, int decision_limit) { return wr_ground_sat_solve_core(g,decision_limit,1); }

static int wr_ground_sat_solve_core(glb* g, int decision_limit, int repeat) {
  wr_ground_sat_state* st=wr_ground_sat_get(g);
  int res, k, ncore=0;
  gptr parents;
  gint history;
  if (!st) return WR_SAT_UNKNOWN;
  (g->stat_ground_sat_steps)++;
  st->sat=0;
  res=wr_sat_solve(st->solver,decision_limit);
  if (res==WR_SAT_UNKNOWN) (g->stat_ground_sat_unknown)++;
  {
    // the share of the slice: at the decision limit, solve again with a ten
    // times larger limit until an answer or the end of the share (the deadline
    // interrupts a solve)
    long deadline=(repeat ? wr_ground_sat_deadline(g) : 0);
    long limit=decision_limit;
    if (deadline>0) {
      wr_sat_set_deadline(st->solver,deadline);
      while (res==WR_SAT_UNKNOWN && (long)clock()<deadline && limit>0 && limit<1000000000L) {
        limit*=10;
        (g->stat_ground_sat_resolves)++;
        res=wr_sat_solve(st->solver,(int)(limit>2000000000L ? -1 : limit));
      }
      wr_sat_set_deadline(st->solver,0);
    }
  }
  if (res==WR_SAT_SATISFIABLE) st->sat=1;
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

int wr_ground_sat_value(glb* g, int var) {
  wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (!st || !(st->sat) || var<=0 || var>wr_sat_var_count(st->solver)) return 0;
  return wr_sat_value(st->solver,var);
}

/* instgen 3: solve when the ground clauses passed 2 n + 1 of the last solve
   (n: their number then) or after 1400 given clauses, as iProver does, or
   always with force (the queue is empty).
   Returns 2 on a proof, 1 after a solve that gave a new model, else 0. */
int wr_instgen_solver_check(glb* g, int force) {
  wr_ground_sat_state* st=wr_ground_sat_get(g);
  long n=(long)(g->stat_prop_inst_derived_cl);
  int res;
  if (!st) return 0;
  (st->igsince)++;
  if (!force && n<=st->iglimit && st->igsince<1400) return 0;
  st->iglimit=2*n+1; st->igsince=0;
  if (wr_ground_sat_add(g)<0) return 0;
  (g->stat_instgen_solves)++;
  {
    // no decision limit, as iProver: the selection needs a model; the end of
    // the slice of the run stops a long solve (then no model, as at a limit)
    double lim=0; clock_t start=(g->run_start_clock);
    if (g->max_run_dseconds) lim=(g->max_run_dseconds)/10.0;
    else if (g->max_run_seconds) lim=(double)(g->max_run_seconds);
    else if (g->max_seconds) { lim=(double)(g->max_seconds); start=(clock_t)(dbmemsegh(g->db)->allruns_start_clock); }
    if (lim>0) wr_sat_set_deadline(st->solver,(long)(start+(clock_t)(lim*(double)CLOCKS_PER_SEC)));
    res=wr_ground_sat_solve_once(g,-1);
    wr_sat_set_deadline(st->solver,0);
  }
  if (res==WR_SAT_UNSATISFIABLE) { (g->stat_ground_sat_run_proofs)++; return 2; }
  return (res==WR_SAT_SATISFIABLE) ? 1 : 0;
}

void wr_ground_sat_end(glb* g) {
  wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (!st) return;
  wr_sat_free(st->solver);
  sys_free(st->srcs);
  sys_free(st);
  (g->ground_sat_state)=NULL;
}

/* the experiment mode (the key ground_sat_exp): after a slice of N seconds
   without a proof, the grounding for at most N seconds (the input clauses, the
   given clauses as active ones, the kept clauses as passive ones, with the
   options that are set), then the solver for at most N seconds (the decision
   limit ten times larger after each solve that ends at it). With ground_stages
   the stages alternate with the solves: the grounding of each stage takes its
   time from the N seconds of the grounding, each solve from the N seconds of
   the solver; the step ends when one of them is used up. Returns 2 when a proof
   was found, 0 when not, -1 on an error. */

static long wr_exp_ms(clock_t a, clock_t b) { return (long)(1000.0*(double)(b-a)/(double)CLOCKS_PER_SEC); }

static int wr_ground_exp_ground(glb* g, clock_t deadline) {
  // the clauses of the run: 1 when the deadline ended it
  void* db=g->db;
  gint cell; gcell* cellptr; cvec v; int i, r, pass;
  int budget=(g->ground_inst_budget_on) && !(g->ground_stages);
  (g->ground_exp_grounding)=1;
  wr_ground_set_deadline((long)deadline);
  // the input clauses; with the key ground_inst_budget in the order of the
  // kinds: the question, the assumptions, the other input clauses
  for(pass=0; pass<(budget ? 3 : 1); pass++) {
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      if (budget && wr_ground_budget_kind(g,offsettoptr(db,cellptr->car))!=pass) continue;
      if (clock()>=deadline || wr_ground_deadline_passed()) { wr_ground_set_deadline(0); (g->ground_exp_grounding)=0; return 1; }
      r=wr_cl_create_propinst(g,offsettoptr(db,cellptr->car));
      if (r==2 || (g->proof_found)) { wr_ground_set_deadline(0); (g->ground_exp_grounding)=0; return 0; }
    }
  }
  if (g->clactive) {
    v=rotp(g,g->clactive);
    (g->ground_kind)=GROUND_KIND_ACTIVE;
    for(i=CVEC_START;i<CVEC_NEXT(v);i++) {
      if (clock()>=deadline || wr_ground_deadline_passed()) { wr_ground_set_deadline(0); (g->ground_kind)=-1; (g->ground_exp_grounding)=0; return 1; }
      if (budget && wr_ground_budget_kind(g,(gptr)(v[i]))<GROUND_BUDGET_ACTIVE) continue; // an input clause: grounded above
      r=wr_cl_create_propinst(g,(gptr)(v[i]));
      if (r==2 || (g->proof_found)) break;
    }
    (g->ground_kind)=-1;
  }
  if (g->clqueue && !(g->proof_found)) {
    v=rotp(g,g->clqueue);
    (g->ground_kind)=GROUND_KIND_PASSIVE;
    for(i=CVEC_START;i<CVEC_NEXT(v);i++) {
      if (clock()>=deadline || wr_ground_deadline_passed()) { wr_ground_set_deadline(0); (g->ground_kind)=-1; (g->ground_exp_grounding)=0; return 1; }
      if (budget && wr_ground_budget_kind(g,(gptr)(v[i]))<GROUND_BUDGET_ACTIVE) continue; // an input clause: grounded above
      r=wr_cl_create_propinst(g,(gptr)(v[i]));
      if (r==2 || (g->proof_found)) break;
    }
    (g->ground_kind)=-1;
  }
  (g->ground_exp_grounding)=0;
  i=wr_ground_deadline_passed();
  wr_ground_set_deadline(0);
  return i;
}

static int wr_ground_exp_solve(glb* g, clock_t deadline) {
  // the solver until an answer or the deadline
  wr_ground_sat_state* st;
  int res;
  long limit=(g->ground_sat_decisions);
  if (wr_ground_sat_add(g)<0) return -1;
  st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (!st) return -1;
  wr_sat_set_deadline(st->solver,(long)deadline);
  res=wr_ground_sat_solve_once(g,(int)limit);
  while (res==WR_SAT_UNKNOWN && clock()<deadline && limit<1000000000L) {
    limit*=10;
    (g->stat_ground_sat_resolves)++;
    res=wr_ground_sat_solve_once(g,(int)limit);
  }
  wr_sat_set_deadline(st->solver,0);
  return res;
}

int wr_ground_sat_exp_step(glb* g) {
  double n=0;
  clock_t t0, gdl, sdl, a;
  long gms=0, sms=0;
  int res=WR_SAT_UNKNOWN, stage, hit=0;
  if (!wr_ground_sat_active(g)) return 0;
  if (g->max_run_dseconds) n=(g->max_run_dseconds)/10.0;
  else if (g->max_run_seconds) n=(double)(g->max_run_seconds);
  else if (g->max_seconds) n=(double)(g->max_seconds);
  if (n<=0) n=1;
  t0=clock();
  gdl=t0+(clock_t)(n*(double)CLOCKS_PER_SEC);
  hit=wr_ground_exp_ground(g,gdl);
  a=clock(); gms+=wr_exp_ms(t0,a);
  if (g->proof_found) { (g->stat_ground_exp_ground_ms)=(int)gms; (g->ground_sat_done)=1; return 2; }
  sdl=a+(clock_t)(n*(double)CLOCKS_PER_SEC);
  res=wr_ground_exp_solve(g,sdl);
  sms+=wr_exp_ms(a,clock());
  if ((g->ground_match) && res!=WR_SAT_UNSATISFIABLE && !(g->proof_found)) {
    // the key ground_match: rounds of instances by matching against the ground
    // set, each followed by a solve; the grounding of a round from the rest of
    // the grounding time, its solve from the rest of the solver time
    int round, mres;
    wr_ground_match_reset(g);
    for(round=1; !hit && res!=WR_SAT_UNSATISFIABLE && !(g->proof_found); round++) {
      clock_t b=clock(), gend=b+(clock_t)((n-gms/1000.0)*(double)CLOCKS_PER_SEC), send;
      if (gms>=(long)(n*1000)) { hit=1; break; }
      (g->ground_exp_grounding)=1;
      wr_ground_set_deadline((long)gend);
      mres=wr_ground_match_round(g,round);
      if (wr_ground_deadline_passed()) hit=1;
      wr_ground_set_deadline(0);
      (g->ground_exp_grounding)=0;
      gms+=wr_exp_ms(b,clock());
      if (mres==2 || (g->proof_found)) break;
      if (mres!=0) break; // nothing new to match, or an error
      if (sms>=(long)(n*1000)) break;
      b=clock(); send=b+(clock_t)((n-sms/1000.0)*(double)CLOCKS_PER_SEC);
      res=wr_ground_exp_solve(g,send);
      sms+=wr_exp_ms(b,clock());
    }
    wr_ground_match_reset(g);
  }
  if ((g->ground_stages) && !(g->ground_match) && res!=WR_SAT_UNSATISFIABLE && !(g->proof_found)) {
    // the stages: the grounding of a stage from the rest of the grounding time,
    // its solve from the rest of the solver time
    for(stage=1; !hit && res!=WR_SAT_UNSATISFIABLE && !(g->proof_found); stage++) {
      clock_t b=clock(), gend=b+(clock_t)((n-gms/1000.0)*(double)CLOCKS_PER_SEC), send;
      int sres;
      if (gms>=(long)(n*1000)) { hit=1; break; }
      (g->ground_exp_grounding)=1;
      wr_ground_set_deadline((long)gend);
      sres=wr_ground_add_stage(g,stage);
      if (wr_ground_deadline_passed()) hit=1;
      wr_ground_set_deadline(0);
      (g->ground_exp_grounding)=0;
      gms+=wr_exp_ms(b,clock());
      if (clock()>=gend) hit=1;
      if (sres==2 || (g->proof_found)) break;
      if (sres!=0) break;
      if (sms>=(long)(n*1000)) break;
      b=clock(); send=b+(clock_t)((n-sms/1000.0)*(double)CLOCKS_PER_SEC);
      res=wr_ground_exp_solve(g,send);
      sms+=wr_exp_ms(b,clock());
    }
  }
  (g->stat_ground_exp_ground_ms)=(int)gms;
  (g->stat_ground_exp_ground_limit)=hit;
  (g->stat_ground_exp_solve_ms)=(int)sms;
  // the solver ended at its limit: the last solve without an answer, or (with
  // the stages) the N seconds of the solver used up
  (g->stat_ground_exp_solve_limit)=((res==WR_SAT_UNKNOWN || sms>=(long)(n*1000)) ? 1 : 0);
  (g->stat_ground_sat_ms)=(int)(gms+sms);
  (g->ground_sat_done)=1;
  return (res==WR_SAT_UNSATISFIABLE || (g->proof_found)) ? 2 : 0;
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
