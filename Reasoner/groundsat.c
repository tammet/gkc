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
  long slices0;   // the slices of the solver counted in stat_ground_sat_slices
  long iglimit;   // instgen 3: the ground clauses at which the next solve comes
  int igsince;    // instgen 3: the given clauses since the last solve
} wr_ground_sat_state;

/* the state of the ground step of g, made at the first call: a solver with
   the trace for the clausal core, the phase and slice of the keys, and the
   table srcs of 1024 entries. NULL when the memory runs out. Freed by
   wr_ground_sat_end. */
static wr_ground_sat_state* wr_ground_sat_get(glb* g) {
  wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (st) return st;
  st=(wr_ground_sat_state*)sys_malloc(sizeof(wr_ground_sat_state));
  if (!st) return NULL;
  st->solver=wr_sat_new(1); // with the trace for the clausal core
  if (st->solver && (g->ground_sat_phase)>=0) wr_sat_set_phase(st->solver,g->ground_sat_phase); // the test key ground_sat_phase
  if (st->solver) wr_sat_set_slice(st->solver,(long)(g->ground_sat_slice));
  if (!st->solver) { sys_free(st); return NULL; }
  st->given=2; st->nsrcs=0; st->capsrcs=1024; st->sat=0; st->iglimit=0; st->igsince=0; st->slices0=0;
  st->srcs=(gint*)sys_malloc(sizeof(gint)*(st->capsrcs));
  if (!st->srcs) { wr_sat_free(st->solver); sys_free(st); return NULL; }
  (g->ground_sat_state)=(void*)st;
  return st;
}

static int wr_ground_input_late_counted=0; // the check of the input clauses: its stop at the deadline is counted

/* the key ground_eq_res: the check of the input clauses reads copies of the
   input clauses after equality resolution with deletion (cnf_eq_res_del on one
   clause, Reasoner/cnfsimp.c); each copy has the history of its steps from the
   original, so the proof prints; the clause list and the search keep the
   original clauses. The copies are made once, in the order of the clause
   list; with cnf_eq_res_del on for the problem the key does nothing. */
static gptr* wr_ground_eqc=NULL; static long wr_ground_neqc=-1;
extern int wr_cnf_eq_res_del;

/* the key ground_check_run: the state of the check that lives in the process
   and not in the run (the closure, the matcher, the tables and sources of the
   matching, the copies of ground_eq_res, the counters) made empty, so that a
   check does not depend on a check or a step made earlier in the process, and
   leaves nothing for the runs after it */
void wr_ground_check_reset(glb* g) {
  wr_ground_cc_reset();
  wr_ground_match_reset(g);
  if (wr_ground_eqc) sys_free(wr_ground_eqc);
  wr_ground_eqc=NULL; wr_ground_neqc=-1;
  wr_ground_input_late_counted=0;
  wr_ground_set_deadline(0);
}

/* the copies of the input clauses made before the forks (wr_ground_copy_input):
   a search sorts the literals of a clause it picks in place (wr_sort_cl), so a
   check that runs after a search in the same process would read the input
   clauses in another order. A copy has the fields of the clause, its history
   included, so a proof prints it as the input clause itself. The copies are in
   the order of the clause list (an empty cell has none). */
static gptr* wr_ground_pre=NULL; static long wr_ground_npre=0, wr_ground_pre_bytes=0, wr_ground_pre_copied=0;
long wr_ground_copy_bytes(void) { return wr_ground_pre_bytes; }

/* the copies; called once, before the forks, when the block of the schedule
   has a check run (Reasoner/analyze.c). Returns the number of clauses copied,
   -1 on an error (then the check reads the clause list) */
long wr_ground_copy_input(glb* g, void* db) {
  gint cell; gcell* cellptr; long n=0, k=0, copied=0; gptr cl, rec; int len, i;
  if (wr_ground_pre) return wr_ground_pre_copied;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) { cellptr=(gcell*)offsettoptr(db,cell); n++; }
  wr_ground_pre=(gptr*)sys_malloc(sizeof(gptr)*(n+1));
  if (!wr_ground_pre) return -1;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr,k++) {
    cellptr=(gcell*)offsettoptr(db,cell);
    wr_ground_pre[k]=NULL;
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    // a fact clause and a clause of one literal are never reordered
    if (!wg_rec_is_rule_clause(db,cl) || wg_count_clause_atoms(db,cl)<2) continue;
    len=get_record_len(cl);
    rec=wg_create_raw_record(db,len);
    if (!rec) { sys_free(wr_ground_pre); wr_ground_pre=NULL; wr_ground_npre=0; return -1; }
    rec[RECORD_META_POS]=cl[RECORD_META_POS];
    for(i=0;i<len;i++) rec[RECORD_HEADER_GINTS+i]=cl[RECORD_HEADER_GINTS+i];
    wr_ground_pre[k]=rec;
    wr_ground_pre_bytes+=(long)sizeof(gint)*(RECORD_HEADER_GINTS+len);
    copied++;
  }
  wr_ground_npre=n;
  wr_ground_pre_bytes+=(long)sizeof(gptr)*(n+1);
  wr_ground_pre_copied=copied;
  UNUSED(g);
  return copied;
}

/* the input clause number i of the clause list (cl itself) as the check reads
   it: its copy made before the forks, if there is one */
gptr wr_ground_input_original(glb* g, gptr cl, long i) {
  UNUSED(g);
  if (wr_ground_pre && i>=0 && i<wr_ground_npre && wr_ground_pre[i]) return wr_ground_pre[i];
  return cl;
}

/* the input clause number i (cl itself) as the check grounds it: its copy
   from before the forks, and with ground_eq_res its copy after equality
   resolution with deletion (all copies made at the first call) */
gptr wr_ground_input_clause(glb* g, gptr cl, long i) {
  void* db=g->db;
  cl=wr_ground_input_original(g,cl,i);
  if (!(g->ground_eq_res) || wr_cnf_eq_res_del) return cl;
  if (wr_ground_neqc<0) {
    // the copies, made at the first call
    gint cell; gcell* cellptr; long n=0, k=0; int nlits=0;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) { cellptr=(gcell*)offsettoptr(db,cell); n++; }
    wr_ground_eqc=(gptr*)sys_malloc(sizeof(gptr)*(n+1));
    if (!wr_ground_eqc) { wr_ground_neqc=0; return cl; }
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr,k++) {
      gptr c, r;
      cellptr=(gcell*)offsettoptr(db,cell);
      wr_ground_eqc[k]=NULL;
      if (!(cellptr->car)) continue;
      c=wr_ground_input_original(g,offsettoptr(db,cellptr->car),k);
      r=wr_cnf_eq_res_clause(g,c,&nlits);
      wr_ground_eqc[k]=(r ? r : c);
    }
    wr_ground_neqc=n;
    (g->stat_ground_eq_res_lits)=nlits;
  }
  if (i<0 || i>=wr_ground_neqc || !wr_ground_eqc[i]) return cl;
  return wr_ground_eqc[i];
}

/* the check of the input clauses with its own time: every input clause of
   the clause list is grounded, also one that the loading of the first run left
   out (a weight or a size over the limits of the strategy, SInE); a ground
   clause made at the loading is a repeat and is dropped
   (the order of the clause list, or with ground_check_reverse from its
   end). Returns 2 for a contradiction found by the grounding, -1 on an
   error, else 0 (also at the deadline or the cap ground_sat_clauses). */
int wr_ground_sat_input_all(glb* g) {
  void* db=g->db; gint cell; gcell* cellptr; int r;
  long dl=((g->ground_sat_in_input) ? (g->ground_sat_input_deadline) : 0);
  // the grounding stops at the deadline of the check, as its solves
  wr_ground_input_late_counted=0;
  wr_ground_set_deadline(dl);
  long ci=0, nrev=0, ri;
  gint* rev=NULL;
  if (g->ground_check_reverse) {
    // the test key ground_check_reverse: the clause list from its end
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) { cellptr=(gcell*)offsettoptr(db,cell); nrev++; }
    rev=(gint*)sys_malloc(sizeof(gint)*(nrev+1));
    if (rev) { ri=0; for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) { cellptr=(gcell*)offsettoptr(db,cell); rev[ri++]=cell; } }
  }
  for(cell=(dbmemsegh(db)->clauselist), ri=nrev-1; (rev ? ri>=0 : cell!=0); ) {
    if (rev) { cell=rev[ri]; ci=ri; }
    cellptr=(gcell*)offsettoptr(db,cell);
    if (rev) ri--; else { cell=cellptr->cdr; ci++; }
    if (!(cellptr->car)) continue;
    r=wr_cl_create_propinst(g,wr_ground_input_clause(g,offsettoptr(db,cellptr->car),(rev ? ci : ci-1)));
    if (r==2 || (g->proof_found)) { if (rev) sys_free(rev); wr_ground_set_deadline(0); return 2; }
    if (r<0) { if (rev) sys_free(rev); wr_ground_set_deadline(0); return -1; }
    if (dl>0 && (wr_ground_deadline_passed() || (long)clock()>=dl)) { (g->stat_ground_sat_input_timeouts)++; wr_ground_input_late_counted=1; break; }
    if ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)) { (g->stat_ground_sat_skipped)++; break; } // the cap
  }
  if (rev) sys_free(rev);
  wr_ground_set_deadline(0);
  return 0;
}

/* the end of the share of the slice of the run in clock() ticks, or 0: no
   limit known. The share is ground_sat percent of the run limit (max_run_dseconds,
   max_run_seconds, or for a run without one max_seconds); the step runs after the
   search stopped at the rest, so the deadline is the end of the run limit; at the
   check of the input clauses (before the search) the step gets the share itself. */
long wr_ground_sat_deadline(glb* g) {
  double lim=0, used;
  clock_t start;
  // the check of the input clauses with its own time (ground_sat_input_ms)
  if ((g->ground_sat_in_input) && (g->ground_sat_input_ms)>0) return (g->ground_sat_input_deadline);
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

/* 1 when the ground step runs in this run: ground_sat is set and the run
   slice is not below ground_sat_min_slice */
int wr_ground_sat_active(glb* g) {
  if (!(g->ground_sat)) return 0;
  if ((g->ground_sat_min_slice)>0 && (g->max_run_dseconds)>0 &&
      (g->max_run_dseconds)<(g->ground_sat_min_slice)) return 0;
  return 1;
}

/* the literals of a ground clause for the solver: a buffer that grows, so a
   ground clause of any length reaches the solver (the grounder itself skips a
   clause longer than the key ground_sat_max_len unless instgen is on) */
static int* wr_gs_lits=NULL; static int wr_gs_litscap=0;

/* the literal buffer with room for len+1 literals; NULL when it cannot grow.
   The buffer lives in the process and is overwritten by the next call. */
static int* wr_gs_litbuf(int len) {
  if (len+1>wr_gs_litscap) {
    int nc=(len+1>2*wr_gs_litscap ? len+1 : 2*wr_gs_litscap);
    int* nb=(int*)sys_realloc(wr_gs_lits,sizeof(int)*nc);
    if (!nb) return NULL;
    wr_gs_lits=nb; wr_gs_litscap=nc;
  }
  return wr_gs_lits;
}

static int wr_ground_sat_input_late(glb* g);

/* the key ground_pure: the solver is made again from all ground clauses of the
   run, without the clauses that the repeated pure-literal filter removes (a
   clause with a literal whose variable occurs with one sign only among the
   clauses left; repeated until no clause is removed), the unit clauses first
   and then the others by length (as eground). Returns the clauses given, -1 on
   an error. */
static int wr_ground_sat_add_pure(glb* g, wr_ground_sat_state* st) {
  // the repeated pure-literal filter as a work list: the clauses with a variable
  // of one sign, found through the occurrence lists of the variables, so each
  // clause is looked at again only when a count of one of its variables drops
  // to 0; then the clauses left, the unit clauses first and the others by
  // length (one counting pass). The deadline of the check of the input clauses
  // stops the filter (the clauses left go to the solver).
  void* db=g->db;
  cvec clauses=rotp(g,g->prop_clauses);
  int n=clauses[1]-2, i, j, len, nvars=(int)(g->prop_counter)+1, given=0, removed=0, maxlen=0, late=0;
  int *alive=NULL, *pos=NULL, *neg=NULL, *ostart=NULL, *occ=NULL, *fill=NULL, *queue=NULL, *inq=NULL, *order=NULL, *lcount=NULL;
  long nocc=0, steps=0;
  int qh=0, qt=0;
  int* lits;
  gptr rec;
  UNUSED(db);
  if (n<=0) return 0;
  alive=(int*)sys_malloc(sizeof(int)*n); inq=(int*)sys_malloc(sizeof(int)*n); queue=(int*)sys_malloc(sizeof(int)*n);
  pos=(int*)sys_malloc(sizeof(int)*nvars); neg=(int*)sys_malloc(sizeof(int)*nvars);
  ostart=(int*)sys_malloc(sizeof(int)*(2*nvars+1)); fill=(int*)sys_malloc(sizeof(int)*(2*nvars+1));
  if (!alive || !inq || !queue || !pos || !neg || !ostart || !fill) goto FAIL;
  for(i=0;i<nvars;i++) { pos[i]=0; neg[i]=0; }
  // the counts, and the occurrence lists: slot 2v for +v, 2v+1 for -v
  for(i=0;i<n;i++) {
    rec=rotp(g,clauses[i+2]);
    len=(rec ? wg_count_prop_clause_atoms(db,rec) : 0);
    alive[i]=(len>0); inq[i]=0;
    if (!alive[i]) continue;
    if (len>maxlen) maxlen=len;
    for(j=0;j<len;j++) {
      gint x=wg_get_prop_clause_atom(db,rec,j);
      if (x>0 && x<nvars) pos[x]++; else if (x<0 && -x<nvars) neg[-x]++;
    }
  }
  ostart[0]=0;
  for(i=0;i<nvars;i++) { ostart[2*i+1]=ostart[2*i]+pos[i]; ostart[2*i+2]=ostart[2*i+1]+neg[i]; }
  nocc=ostart[2*nvars];
  occ=(int*)sys_malloc(sizeof(int)*(nocc+1));
  if (!occ) goto FAIL;
  for(i=0;i<2*nvars;i++) fill[i]=ostart[i];
  for(i=0;i<n;i++) {
    if (!alive[i]) continue;
    rec=rotp(g,clauses[i+2]); len=wg_count_prop_clause_atoms(db,rec);
    for(j=0;j<len;j++) {
      gint x=wg_get_prop_clause_atom(db,rec,j);
      if (x>0 && x<nvars) occ[fill[2*x]++]=i; else if (x<0 && -x<nvars) occ[fill[2*(-x)+1]++]=i;
    }
    queue[qt++]=i; inq[i]=1;
  }
  while (qh<qt) {
    int c=queue[qh++], pure=0;
    inq[c]=0;
    if (((++steps)&4095)==0 && wr_ground_sat_input_late(g)) { late=1; break; }
    if (!alive[c]) continue;
    rec=rotp(g,clauses[c+2]); len=wg_count_prop_clause_atoms(db,rec);
    for(j=0;j<len;j++) {
      gint x=wg_get_prop_clause_atom(db,rec,j);
      int v=(int)(x>0 ? x : -x);
      if (v>=nvars) continue;
      if ((x>0 && neg[v]==0) || (x<0 && pos[v]==0)) { pure=1; break; }
    }
    if (!pure) continue;
    alive[c]=0; removed++;
    for(j=0;j<len;j++) {
      gint x=wg_get_prop_clause_atom(db,rec,j);
      int v=(int)(x>0 ? x : -x), o, e;
      if (v>=nvars) continue;
      if (x>0) { if (--pos[v]!=0) continue; o=2*v+1; } // +v gone: the clauses with -v may have a pure literal now
      else { if (--neg[v]!=0) continue; o=2*v; }
      for(e=ostart[o]; e<ostart[o+1]; e++) {
        int d=occ[e];
        if (alive[d] && !inq[d]) {
          // the queue holds each clause at most once at a time, and n slots
          // suffice: a clause is pushed again only after it was taken out
          if (qt==n) { int m=0, q; for(q=qh;q<qt;q++) queue[m++]=queue[q]; qt=m; qh=0; }
          queue[qt++]=d; inq[d]=1;
        }
      }
    }
  }
  UNUSED(late); // after the deadline the clauses still alive go to the solver unfiltered
  // the clauses left by length (a counting sort), unit clauses first
  lcount=(int*)sys_malloc(sizeof(int)*(maxlen+2)); order=(int*)sys_malloc(sizeof(int)*(n+1));
  if (!lcount || !order) goto FAIL;
  for(i=0;i<=maxlen+1;i++) lcount[i]=0;
  for(i=0;i<n;i++) if (alive[i]) { rec=rotp(g,clauses[i+2]); lcount[wg_count_prop_clause_atoms(db,rec)+1]++; }
  for(i=1;i<=maxlen+1;i++) lcount[i]+=lcount[i-1];
  for(i=0;i<n;i++) if (alive[i]) { rec=rotp(g,clauses[i+2]); order[lcount[wg_count_prop_clause_atoms(db,rec)]++]=i; }
  // a new solver (the slices of the old one counted first)
  if (st->solver) (g->stat_ground_sat_slices)+=(int)(wr_sat_slices(st->solver)-st->slices0);
  st->slices0=0;
  wr_sat_free(st->solver);
  st->solver=wr_sat_new(1);
  st->nsrcs=0;
  if (!st->solver) goto FAIL;
  if ((g->ground_sat_phase)>=0) wr_sat_set_phase(st->solver,g->ground_sat_phase);
  wr_sat_set_slice(st->solver,(long)(g->ground_sat_slice));
  lits=wr_gs_litbuf(maxlen);
  if (!lits) goto FAIL;
  {
    int nalive=lcount[maxlen], k;
    for(k=0;k<nalive;k++) {
      int idx;
      // the deadline of the check: the clauses not given yet stay out of the solver
      if ((k&4095)==4095 && wr_ground_sat_input_late(g)) break;
      i=order[k];
      rec=rotp(g,clauses[i+2]); len=wg_count_prop_clause_atoms(db,rec);
      for(j=0;j<len;j++) lits[j]=(int)wg_get_prop_clause_atom(db,rec,j);
      idx=wr_sat_add_clause(st->solver,lits,len);
      if (idx<0) continue; // a literal 0: not added
      // srcs maps the index of the solver clause to the ground clause, for the core
      if (idx>=st->capsrcs) {
        gint* ns=(gint*)sys_realloc(st->srcs,sizeof(gint)*2*(st->capsrcs));
        if (!ns) goto FAIL;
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
  sys_free(alive); sys_free(inq); sys_free(queue); sys_free(pos); sys_free(neg); sys_free(ostart); sys_free(fill);
  sys_free(occ); sys_free(lcount); sys_free(order);
  return given;
 FAIL:
  if (alive) sys_free(alive);
  if (inq) sys_free(inq);
  if (queue) sys_free(queue);
  if (pos) sys_free(pos);
  if (neg) sys_free(neg);
  if (ostart) sys_free(ostart);
  if (fill) sys_free(fill);
  if (occ) sys_free(occ);
  if (lcount) sys_free(lcount);
  if (order) sys_free(order);
  return -1;
}

/* 1 when the check of the input clauses has its own time and its deadline has
   passed */
static int wr_ground_sat_input_late(glb* g) {
  return ((g->ground_sat_in_input) && (g->ground_sat_input_ms)>0 &&
          (long)clock()>=(g->ground_sat_input_deadline)) ? 1 : 0;
}

/* gives the ground clauses made since the last call (from st->given on) to
   the solver, and notes the ground clause of each solver clause in srcs
   (for the proof). With ground_pure the solver is made again instead. The
   deadline of the check of the input clauses stops it. Returns the number
   of clauses given, -1 on an error. */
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
    if (((i-st->given)&4095)==4095 && wr_ground_sat_input_late(g)) break; // the deadline of the check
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


/* ======== the key ground_cc: congruence closure on the model of PicoSAT ========
   The lazy form of DPLL(T) for the theory of equality: the solver and the
   closure in a loop (see Nieuwenhuis and Oliveras, "Fast congruence closure and extensions", 2007). After a solve that says
   satisfiable, the true equality atoms of the model are closed under congruence
   over the ground terms of the ground set. A conflict is a false equality s = t
   whose sides are in one class, or a true and a false atom P(s..) and P(t..)
   whose arguments are pairwise in one class. The explanation of a conflict (the
   true equalities that put the two terms into one class, from the proof forest)
   gives a ground clause ~e1 | ... | ~ek | s = t, or ~e1 | ... | ~ek | ~P(s..) |
   P(t..), valid in logic with equality; it goes to the ground set and to the
   solver, which then solves again. A variable of a stored atom (one-constant
   grounding) stands for the constant of its grounding. */

typedef struct { gint sym; int n; long args; } cc_term_t;  // n arguments at argpool[args..]
static cc_term_t* cc_t=NULL; static int cc_nt=0, cc_capt=0;
static int* cc_ap=NULL; static long cc_nap=0, cc_capap=0;    // the argument ids
static int* cc_hc=NULL; static long cc_caphc=0;               // hash-consing: slot -> term id, -1 empty
static int* cc_atom=NULL; static int cc_capatom=0;            // propvar -> the term id of its atom (-2 not made, -1 none)
static int* cc_eqs=NULL; static int* cc_eqt=NULL;             // propvar -> the two side ids of an equality atom, else -1
static int* cc_uses=NULL; static long cc_nuses=0, cc_capuses=0; // the use lists: pairs (term id, next index)
static int* cc_ufirst=NULL; static int cc_capuff=0;            // term id -> first use index, -1 none
// per closure
static int *cc_par=NULL, *cc_size=NULL, *cc_next=NULL, *cc_pfp=NULL, *cc_pfl=NULL, *cc_stamp=NULL; static int cc_capuf=0;
static int *cc_pa=NULL, *cc_pb=NULL; static int cc_npairs=0, cc_cappa=0, cc_cappb=0; // the congruence reasons
static int *cc_sig=NULL; static long cc_capsig=0;               // signature table: slot -> term id
static long cc_nsig=0; static int cc_sig_rebuilding=0;          // used slots (entries and removed marks); 1 during a rebuild
static int *cc_sigpos=NULL;                                      // term id -> its slot in the signature table, -1 none
static int *cc_q=NULL; static int cc_nq=0, cc_capq=0;           // the pending merges: triples (a, b, reason)
static int cc_curstamp=0;
static int *cc_lens=NULL; static int cc_nlens=0, cc_caplens=0;  // the lengths of the conflict clauses
static int *cc_xpar=NULL, *cc_xst=NULL; static int cc_capx=0, cc_xstamp=0; // the explained pairs (cc_explain)

static void wr_ground_cc_em_reset(void);

/* frees the closure, its tables and the matcher (the state that lives in
   the process, not in the run); the lengths of the conflict clauses stay */
void wr_ground_cc_reset(void) {
  // the lengths of the conflict clauses stay for the statistics of the process
  int** a[]={&cc_ap,&cc_hc,&cc_atom,&cc_eqs,&cc_eqt,&cc_uses,&cc_ufirst,&cc_par,&cc_size,&cc_next,&cc_pfp,&cc_pfl,&cc_stamp,&cc_pa,&cc_pb,&cc_sig,&cc_q,&cc_xpar,&cc_xst,&cc_sigpos};
  unsigned i;
  if (cc_t) sys_free(cc_t);
  cc_t=NULL;
  for(i=0;i<sizeof(a)/sizeof(a[0]);i++) { if (*a[i]) sys_free(*a[i]); *a[i]=NULL; }
  cc_nt=0; cc_capt=0; cc_nap=0; cc_capap=0; cc_caphc=0; cc_capatom=0; cc_nuses=0; cc_capuses=0;
  cc_capuf=0; cc_npairs=0; cc_cappa=0; cc_cappb=0; cc_capuff=0; cc_capsig=0; cc_nsig=0; cc_nq=0; cc_capq=0; cc_curstamp=0; cc_capx=0; cc_xstamp=0;
  wr_ground_cc_em_reset();
}

/* grows the int array *a to at least need entries (first 1024, then
   doubling), the new entries set to fill; 0 also when it is large enough,
   -1 when the memory runs out */
static int cc_grow(int** a, int* cap, long need, int fill) {
  long nc; int* na; long i;
  if (need<=*cap) return 0;
  nc=(*cap ? 2L*(*cap) : 1024); while (nc<need) nc*=2;
  na=(int*)sys_realloc(*a,sizeof(int)*nc);
  if (!na) return -1;
  for(i=*cap;i<nc;i++) na[i]=fill;
  *a=na; *cap=(int)nc;
  return 0;
}

static unsigned long cc_hash(gint sym, int n, int* ids) {
  unsigned long h=1469598103934665603UL^(unsigned long)sym; int i;
  h*=1099511628211UL; h^=(unsigned long)n;
  for(i=0;i<n;i++) { h*=1099511628211UL; h^=(unsigned long)(ids[i]+1); }
  return h;
}

static int cc_rehash(void);

/* the id of the term sym(ids[0..n-1]) (a constant: n 0), made when new */
static int cc_lookup(gint sym, int n, int* ids) {
  unsigned long h; long s; int i, id;
  if (2L*(cc_nt+1)>cc_caphc && cc_rehash()<0) return -1;
  h=cc_hash(sym,n,ids);
  for(s=(long)(h%(unsigned long)cc_caphc); cc_hc[s]>=0; s=(s+1)%cc_caphc) {
    cc_term_t* t=&cc_t[cc_hc[s]];
    if (t->sym!=sym || t->n!=n) continue;
    for(i=0;i<n;i++) if (cc_ap[t->args+i]!=ids[i]) break;
    if (i==n) return cc_hc[s];
  }
  if (cc_nt>=cc_capt) {
    int nc=(cc_capt ? 2*cc_capt : 4096);
    cc_term_t* nt=(cc_term_t*)sys_realloc(cc_t,sizeof(cc_term_t)*nc);
    if (!nt) return -1;
    cc_t=nt; cc_capt=nc;
  }
  if (cc_nap+n>cc_capap) {
    long nc=(cc_capap ? 2*cc_capap : 8192); int* na;
    while (nc<cc_nap+n) nc*=2;
    na=(int*)sys_realloc(cc_ap,sizeof(int)*nc);
    if (!na) return -1;
    cc_ap=na; cc_capap=nc;
  }
  id=cc_nt++;
  cc_t[id].sym=sym; cc_t[id].n=n; cc_t[id].args=cc_nap;
  for(i=0;i<n;i++) cc_ap[cc_nap++]=ids[i];
  cc_hc[s]=id;
  // the use lists: this term uses each of its arguments
  if (cc_grow(&cc_ufirst,&cc_capuff,id+1,-1)<0) return -1;
  cc_ufirst[id]=-1;
  for(i=0;i<n;i++) {
    if (cc_nuses+2>cc_capuses) {
      long nc=(cc_capuses ? 2*cc_capuses : 8192); int* nu=(int*)sys_realloc(cc_uses,sizeof(int)*nc);
      if (!nu) return -1;
      cc_uses=nu; cc_capuses=nc;
    }
    cc_uses[cc_nuses]=id; cc_uses[cc_nuses+1]=cc_ufirst[ids[i]];
    cc_ufirst[ids[i]]=(int)cc_nuses; cc_nuses+=2;
  }
  return id;
}

/* the hash-consing table at twice its size (first 8192), every term
   inserted again; -1 when the memory runs out */
static int cc_rehash(void) {
  long nc=(cc_caphc ? 2*cc_caphc : 8192), s; int i;
  int* nh=(int*)sys_malloc(sizeof(int)*nc);
  if (!nh) return -1;
  for(s=0;s<nc;s++) nh[s]=-1;
  for(i=0;i<cc_nt;i++) {
    cc_term_t* t=&cc_t[i];
    unsigned long h=cc_hash(t->sym,t->n,cc_ap+t->args);
    for(s=(long)(h%(unsigned long)nc); nh[s]>=0; s=(s+1)%nc);
    nh[s]=i;
  }
  if (cc_hc) sys_free(cc_hc);
  cc_hc=nh; cc_caphc=nc;
  return 0;
}

static int cc_late(void);

/* the id of a ground term or atom; a variable stands for gconst; -2 at the
   deadline (a deep term can have very many subterms) */
static int cc_term_id(glb* g, gint t, gint gconst) {
  gptr tp; int i, n, ids[64];
  if (cc_late()) return -2;
  if (isvar(t)) t=gconst;
  if (!isdatarec(t)) return cc_lookup(t,0,NULL);
  tp=decode_record(g->db,t);
  n=get_record_len(tp)-(g->unify_firstuseterm)-(g->unify_footerlen)-1; // the arguments
  if (n<0) n=0;
  if (n>64) return -1;
  for(i=0;i<n;i++) {
    ids[i]=cc_term_id(g,tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1+i],gconst);
    if (ids[i]<0) return ids[i];
  }
  return cc_lookup(tp[RECORD_HEADER_GINTS+(g->unify_funpos)],n,ids);
}

/* the deadline of the closure (the solver's): checked every 4096 calls */
static long cc_deadline=0; static long cc_calls=0; static int cc_late_hit=0;
static int cc_late(void) {
  if (cc_late_hit) return 1;
  if (cc_deadline>0 && ((++cc_calls)&4095)==0 && (long)clock()>=cc_deadline) cc_late_hit=1;
  return cc_late_hit;
}

/* the ids of the atoms of the propositional variables 1..nv-1 */
static int cc_atoms(glb* g, int nv) {
  cvec gr=rotp(g,g->prop_groundings); int pv, old=cc_capatom;
  if (cc_grow(&cc_atom,&cc_capatom,nv+1,-2)<0) return -1;
  { int c1=old, c2=old; if (cc_grow(&cc_eqs,&c1,nv+1,-1)<0 || cc_grow(&cc_eqt,&c2,nv+1,-1)<0) return -1; }
  for(pv=1;pv<nv;pv++) {
    gint a, gc;
    if (cc_late()) return -2;
    if (cc_atom[pv]!=-2) continue;
    cc_atom[pv]=-1;
    if (2*pv+1>=(int)(gr[0])) continue;
    a=gr[2*pv]; gc=gr[2*pv+1];
    if (!a || !isdatarec(a)) continue; // the number has no atom (0 is null)
    if (wr_equality_atom(g,a)) {
      gptr ap=decode_record(g->db,a);
      int s=cc_term_id(g,ap[RECORD_HEADER_GINTS+(g->unify_funarg1pos)],gc);
      int t=cc_term_id(g,ap[RECORD_HEADER_GINTS+(g->unify_funarg2pos)],gc);
      if (s==-2 || t==-2) { cc_atom[pv]=-2; return -2; } // the deadline: this atom again at the next check
      if (s<0 || t<0) return -1;
      cc_eqs[pv]=s; cc_eqt[pv]=t;
    } else {
      int id=cc_term_id(g,a,gc);
      if (id==-2) { cc_atom[pv]=-2; return -2; } // the deadline: this atom again at the next check
      if (id<0) return -1;
      cc_atom[pv]=id;
    }
  }
  return 0;
}

static int cc_find(int a) { while (cc_par[a]!=a) { cc_par[a]=cc_par[cc_par[a]]; a=cc_par[a]; } return a; }

/* queues the merge of the terms a and b with its reason (a propositional
   variable, or -(k+1) for the congruence pair k); -1 on no memory */
static int cc_push(int a, int b, int reason) {
  if (cc_grow(&cc_q,&cc_capq,cc_nq+3,0)<0) return -1;
  cc_q[cc_nq++]=a; cc_q[cc_nq++]=b; cc_q[cc_nq++]=reason;
  return 0;
}

// the signature of a compound term under the classes; 1 when another term of the class differs and has it
static int cc_sig_check(int u);

/* the signature table holds at most one term for each current signature
   (slot -1 empty, -2 a removed entry). A merge removes the entries of the terms
   whose signature it changes and inserts them again after the union (as
   Downey, Sethi and Tarjan); an entry under an old signature would match the
   new signature of its term and hide a congruent term of another class.
   With half of the slots used, the table is made again: twice the size when
   the terms in it need it, every term inserted once. */
static int cc_sig_rebuild(void) {
  long s, live=0, nc; int i, *ns;
  for(i=0;i<cc_nt;i++) if (cc_sigpos[i]>=0) live++;
  nc=(8*live+16>cc_capsig ? 2*cc_capsig : cc_capsig);
  ns=(int*)sys_malloc(sizeof(int)*nc);
  if (!ns) return -1;
  sys_free(cc_sig); cc_sig=ns; cc_capsig=nc; cc_nsig=0;
  for(s=0;s<cc_capsig;s++) cc_sig[s]=-1;
  for(i=0;i<cc_nt;i++) cc_sigpos[i]=-1;
  cc_sig_rebuilding=1;
  for(i=0;i<cc_nt;i++) if (cc_t[i].n>0 && cc_sig_check(i)<0) { cc_sig_rebuilding=0; return -1; }
  cc_sig_rebuilding=0;
  return 0;
}

/* puts the compound term u into the signature table under its signature
   (its symbol and the classes of its arguments); when another term of
   another class has that signature, the two are congruent: the pair is
   noted as a reason and their merge queued. -1 on no memory. */
static int cc_sig_check(int u) {
  cc_term_t* t=&cc_t[u]; unsigned long h; long s; int i, ids[64];
  if (t->n==0 || t->n>64) return 0;
  if (!cc_sig_rebuilding && 2*(cc_nsig+1)>cc_capsig && cc_sig_rebuild()<0) return -1;
  for(i=0;i<t->n;i++) ids[i]=cc_find(cc_ap[t->args+i]);
  h=cc_hash(t->sym,t->n,ids);
  for(s=(long)(h%(unsigned long)cc_capsig); cc_sig[s]!=-1; s=(s+1)%cc_capsig) {
    int v=cc_sig[s]; cc_term_t* tv;
    if (v<0) continue; // a removed entry
    if (v==u) return 0; // u is in the table under its current signature
    tv=&cc_t[v];
    if (tv->sym!=t->sym || tv->n!=t->n) continue;
    for(i=0;i<t->n;i++) if (cc_find(cc_ap[tv->args+i])!=ids[i]) break;
    if (i<t->n) continue;
    if (cc_find(v)!=cc_find(u)) {
      if (cc_grow(&cc_pa,&cc_cappa,cc_npairs+1,0)<0) return -1;
      if (cc_grow(&cc_pb,&cc_cappb,cc_npairs+1,0)<0) return -1;
      cc_pa[cc_npairs]=u; cc_pb[cc_npairs]=v;
      if (cc_push(u,v,-(cc_npairs+1))<0) return -1;
      cc_npairs++;
    }
    return 0;
  }
  cc_sig[s]=u; cc_sigpos[u]=(int)s; cc_nsig++;
  return 0;
}

// the proof forest: make a the root of its tree, then add the edge a -> b with the reason
static void cc_pf_add(int a, int b, int reason) {
  int prev=-1, prevl=0, x=a;
  while (x>=0) { int nx=cc_pfp[x], nl=cc_pfl[x]; cc_pfp[x]=prev; cc_pfl[x]=prevl; prev=x; prevl=nl; x=nx; }
  cc_pfp[a]=b; cc_pfl[a]=reason;
}

/* the union of the classes of a and b (the smaller into the larger), with
   the edge a -> b of the proof forest; the terms that use a member of the
   smaller class get their new signatures. 0, -1 on no memory, -2 at the
   deadline. */
static int cc_merge(int a, int b, int reason) {
  int ra=cc_find(a), rb=cc_find(b), m, k;
  if (ra==rb) return 0;
  cc_pf_add(a,b,reason);
  if (cc_size[ra]>cc_size[rb]) { int x=ra; ra=rb; rb=x; }
  // ra (the smaller class) goes into rb; the terms that use a member of ra get
  // a new signature: their entries are removed, and after the union checked again
  for(m=ra;;m=cc_next[m]) {
    for(k=cc_ufirst[m]; k>=0; k=cc_uses[k+1]) {
      int u=cc_uses[k];
      if (cc_sigpos[u]>=0) { cc_sig[cc_sigpos[u]]=-2; cc_sigpos[u]=-1; }
    }
    if (cc_next[m]==ra) break;
  }
  cc_par[ra]=rb; cc_size[rb]+=cc_size[ra];
  for(m=ra;;m=cc_next[m]) {
    for(k=cc_ufirst[m]; k>=0; k=cc_uses[k+1]) {
      if (cc_late()) return -2; // the deadline: the state is built anew at the next check
      if (cc_sig_check(cc_uses[k])<0) return -1;
    }
    if (cc_next[m]==ra) break;
  }
  { int x=cc_next[ra]; cc_next[ra]=cc_next[rb]; cc_next[rb]=x; } // join the member rings
  return 0;
}

/* the union-find of the pairs already explained in one explanation:
   an equality that they imply is not explained again;
   reset by a stamp per explanation */
static int cc_xfind(int a) {
  while (1) {
    if (cc_xst[a]!=cc_xstamp) { cc_xst[a]=cc_xstamp; cc_xpar[a]=a; }
    if (cc_xpar[a]==a) return a;
    a=cc_xpar[a];
  }
}

/* the explanation of a = b (same class): the propositional variables of the
   true equalities, into out (without repeats) */
static int cc_explain(int a, int b, int* out, int* nout, int cap) {
  int stack[4096], ns=0;
  if (cc_nt+1>cc_capx) {
    int c=cc_capx; if (cc_grow(&cc_xpar,&c,cc_nt+1,0)<0) return -1;
    c=cc_capx; if (cc_grow(&cc_xst,&c,cc_nt+1,0)<0) return -1;
    cc_capx=c;
  }
  cc_xstamp++;
  stack[ns++]=a; stack[ns++]=b;
  while (ns>0) {
    int y=stack[--ns], x=stack[--ns], z, w, side;
    if (x==y) continue;
    if (cc_xfind(x)==cc_xfind(y)) continue; // implied by the pairs explained so far
    // the nearest common ancestor in the proof forest
    cc_curstamp++;
    for(z=x; z>=0; z=cc_pfp[z]) cc_stamp[z]=cc_curstamp;
    for(w=y; w>=0 && cc_stamp[w]!=cc_curstamp; w=cc_pfp[w]);
    if (w<0) return -1;
    // the edges on the paths from x and from y up to w
    for(side=0;side<2;side++) {
      for(z=(side ? y : x); z!=w; z=cc_pfp[z]) {
        int l=cc_pfl[z];
        if (cc_xfind(z)==cc_xfind(cc_pfp[z])) continue;
        cc_xpar[cc_xfind(z)]=cc_xfind(cc_pfp[z]);
        if (l>0) { int i; for(i=0;i<*nout;i++) if (out[i]==l) break; if (i==*nout) { if (*nout>=cap) return -1; out[(*nout)++]=l; } }
        else if (l<0) {
          cc_term_t* tu=&cc_t[cc_pa[-l-1]]; cc_term_t* tv=&cc_t[cc_pb[-l-1]]; int i;
          for(i=0;i<tu->n;i++) { if (ns+2>4096) return -1; stack[ns++]=cc_ap[tu->args+i]; stack[ns++]=cc_ap[tv->args+i]; }
        }
      }
    }
  }
  return 0;
}

/* a conflict clause into the ground set (the solver gets it with the next add) */
static int cc_add_clause(glb* g, int* expl, int ne, int* extra, int nx) {
  void* db=g->db; gptr rec, tmpb=(g->build_buffer); cvec vecptr, tmp; int i, len=ne+nx;
  gint history;
  UNUSED(db);
  (g->build_buffer)=(g->queue_termbuf);
  rec=wr_create_raw_record(g,CLAUSE_EXTRAHEADERLEN+(len*PROP_LIT_WIDTH),RECORD_META_PROP_CLAUSE,g->queue_termbuf);
  if (!rec) { (g->build_buffer)=tmpb; return -1; }
  for(i=0;i<ne;i++) wg_set_prop_clause_atom(db,rec,i,(gint)(-expl[i]));
  for(i=0;i<nx;i++) wg_set_prop_clause_atom(db,rec,ne+i,(gint)extra[i]);
  history=wr_build_groundcc_history(g);
  wr_set_history(g,rec,history);
  vecptr=rotp(g,g->prop_clauses);
  tmp=wr_cvec_push(g,vecptr,rpto(g,rec));
  (g->build_buffer)=tmpb;
  if (!tmp) return -1;
  if (vecptr!=tmp) (g->prop_clauses)=rpto(g,tmp);
  (g->stat_ground_cc_conflicts)++;
  if (cc_grow(&cc_lens,&cc_caplens,cc_nlens+1,0)==0) cc_lens[cc_nlens++]=len;
  return 0;
}

static int cc_valid=0, cc_gen=0; // 1: the merges of the last closure ended; the number of the closure

/* the key ground_cc_check: a naive closure of the true equalities, apart
   from the closure above (its own union-find; each round builds a fresh table
   of the signatures and merges the terms of equal signatures; the rounds end
   when a round merges nothing). The class counts of the two closures are
   compared; the closure above merges only congruent terms, so equal counts
   mean equal classes. */
static int cc_nfind(int* nf, int a) { while (nf[a]!=a) { nf[a]=nf[nf[a]]; a=nf[a]; } return a; }

/* the naive closure described above; the difference of the class counts is
   added to stat_ground_cc_check_diff */
static void wr_ground_cc_naive_check(glb* g, wr_satsolver* solver, int nv) {
  int *nf, *tb, i, pv, k, changed, nn=0, nc=0, ids[64];
  long cap=4L*cc_nt+16, s;
  nf=(int*)sys_malloc(sizeof(int)*(cc_nt+1)); tb=(int*)sys_malloc(sizeof(int)*cap);
  if (!nf || !tb) { if (nf) sys_free(nf); if (tb) sys_free(tb); return; }
  for(i=0;i<cc_nt;i++) nf[i]=i;
  for(pv=1;pv<nv;pv++)
    if (cc_eqs[pv]>=0 && wr_sat_value(solver,pv)==1) {
      int a=cc_nfind(nf,cc_eqs[pv]), b=cc_nfind(nf,cc_eqt[pv]);
      if (a!=b) nf[a]=b;
    }
  do {
    changed=0;
    for(s=0;s<cap;s++) tb[s]=-1;
    for(i=0;i<cc_nt;i++) {
      cc_term_t* t=&cc_t[i]; unsigned long h;
      if (t->n==0 || t->n>64) continue;
      for(k=0;k<t->n;k++) ids[k]=cc_nfind(nf,cc_ap[t->args+k]);
      h=cc_hash(t->sym,t->n,ids);
      for(s=(long)(h%(unsigned long)cap); tb[s]>=0; s=(s+1)%cap) {
        cc_term_t* tv=&cc_t[tb[s]];
        if (tv->sym!=t->sym || tv->n!=t->n) continue;
        for(k=0;k<t->n;k++) if (cc_nfind(nf,cc_ap[tv->args+k])!=ids[k]) break;
        if (k==t->n) break;
      }
      if (tb[s]<0) tb[s]=i;
      else {
        int a=cc_nfind(nf,i), b=cc_nfind(nf,tb[s]);
        if (a!=b) { nf[a]=b; changed=1; }
      }
    }
  } while (changed);
  for(i=0;i<cc_nt;i++) { if (cc_nfind(nf,i)==i) nn++; if (cc_find(i)==i) nc++; }
  (g->stat_ground_cc_checks)++;
  (g->stat_ground_cc_check_diff)+=(nn>nc ? nn-nc : nc-nn);
  sys_free(nf); sys_free(tb);
}

/* the closure on the model of the last solve; the conflict clauses (at most
   cap) into the ground set. Returns their number, -1 on an error, -2 at the
   deadline (the classes are then not complete and cc_valid stays 0). */
static int cc_check(glb* g, wr_satsolver* solver, int cap) {
  int nv=wr_sat_var_count(solver)+1, pv, i, nconf=0, expl[4096], ne, r;
  long s;
  if (nv>(int)(g->prop_counter)) nv=(int)(g->prop_counter);
  cc_deadline=wr_sat_get_deadline(solver); cc_calls=0; cc_late_hit=0;
  cc_valid=0;
  r=cc_atoms(g,nv);
  if (r<0) return r;
  // the closure state for all term ids
  if (cc_nt+1>cc_capuf) {
    int c, k; int** arrs[]={&cc_par,&cc_size,&cc_next,&cc_pfp,&cc_pfl,&cc_stamp,&cc_sigpos};
    for(k=0;k<7;k++) { c=cc_capuf; if (cc_grow(arrs[k],&c,cc_nt+1,0)<0) return -1; }
    cc_capuf=c;
  }
  for(i=0;i<cc_nt;i++) { cc_par[i]=i; cc_size[i]=1; cc_next[i]=i; cc_pfp[i]=-1; cc_pfl[i]=0; cc_stamp[i]=0; cc_sigpos[i]=-1; }
  cc_curstamp=0; cc_npairs=0; cc_nq=0;
  if (cc_capsig<2L*cc_nt+16) {
    if (cc_sig) sys_free(cc_sig);
    cc_capsig=4L*cc_nt+16; cc_sig=(int*)sys_malloc(sizeof(int)*cc_capsig);
    if (!cc_sig) { cc_capsig=0; return -1; }
  }
  for(s=0;s<cc_capsig;s++) cc_sig[s]=-1;
  cc_nsig=0;
  for(i=0;i<cc_nt;i++) { if (cc_late()) return -2; if (cc_t[i].n>0 && cc_sig_check(i)<0) return -1; }
  // the true equalities
  for(pv=1;pv<nv;pv++) if (cc_eqs[pv]>=0 && wr_sat_value(solver,pv)==1) if (cc_push(cc_eqs[pv],cc_eqt[pv],pv)<0) return -1;
  for(i=0;i<cc_nq;i+=3) {
    if (cc_late()) return -2;
    r=cc_merge(cc_q[i],cc_q[i+1],cc_q[i+2]);
    if (r<0) return r;
  }
  cc_valid=1; cc_gen++; // the classes of this model are complete
  if (g->ground_cc_check) wr_ground_cc_naive_check(g,solver,nv);
  // the false equalities with both sides in one class
  for(pv=1;pv<nv && nconf<cap;pv++) {
    if (cc_late()) return nconf;
    if (cc_eqs[pv]<0 || wr_sat_value(solver,pv)!=-1) continue;
    if (cc_find(cc_eqs[pv])!=cc_find(cc_eqt[pv])) continue;
    ne=0;
    if (cc_explain(cc_eqs[pv],cc_eqt[pv],expl,&ne,4096)<0) continue;
    if (cc_add_clause(g,expl,ne,&pv,1)<0) return -1;
    nconf++;
  }
  // a true and a false atom of one class
  {
    int *tr=NULL, *fa=NULL, c1=0, c2=0;
    if (cc_grow(&tr,&c1,cc_nt,0)<0 || cc_grow(&fa,&c2,cc_nt,0)<0) { if (tr) sys_free(tr); if (fa) sys_free(fa); return -1; }
    for(i=0;i<cc_nt;i++) { tr[i]=0; fa[i]=0; }
    for(pv=1;pv<nv && nconf<cap;pv++) {
      int r, v;
      if (cc_atom[pv]<0) continue;
      v=wr_sat_value(solver,pv);
      if (!v) continue;
      r=cc_find(cc_atom[pv]);
      if (v==1 && !tr[r]) tr[r]=pv;
      if (v==-1 && !fa[r]) fa[r]=pv;
      if (tr[r] && fa[r] && tr[r]>0 && fa[r]>0) {
        int ex[2]; ex[0]=-tr[r]; ex[1]=fa[r];
        ne=0;
        if (cc_explain(cc_atom[tr[r]],cc_atom[fa[r]],expl,&ne,4096)==0) {
          if (cc_add_clause(g,expl,ne,ex,2)<0) { sys_free(tr); sys_free(fa); return -1; }
          nconf++;
        }
        tr[r]=-1; fa[r]=-1; // one conflict per class and model
      }
    }
    sys_free(tr); sys_free(fa);
  }
  return nconf;
}

/* ---- the key ground_match 5: triggers modulo the classes of the closure ----
   E-matching over the term ids of the closure of the last model (as de Moura
   and Bjorner, "Efficient E-matching for SMT solvers"): a variable is bound to
   a class; a compound pattern f(p1..pn) matches a class through each member
   f(t1..tn) of it, and pi then matches the class of ti; a ground pattern
   matches the class of its term. A trigger starts at the terms of its symbol
   with an entry in the signature table (one per signature); a later trigger of
   a multi-trigger with a bound variable as an argument starts only at the
   terms in the use lists of the members of that class. An instance takes for
   each class a gkc term built from its smallest member. */
static gint* cc_gt=NULL; static int cc_capgt=0;                   // term id -> a gkc term of it (0 not made)
static int *cc_mm=NULL, *cc_mmst=NULL; static int cc_capmm=0;     // root -> its smallest member, valid for the closure cc_mmst
static int* cc_sx=NULL; static int cc_nsx=0, cc_sxgen=-1;         // the compound term ids with a signature entry, by symbol
static gint em_trig[32]; static int em_ntrig=0; static int* em_nums=NULL; static int em_nv=0;
static int em_B[64];                                               // the clause variable i -> a term id of its class, -1 free
static gint em_gp[4096]; static int em_gc[4096];                   // the pending goals: a pattern and a term id
static int (*em_cb)(glb*,void*,int)=NULL; static void* em_ctx=NULL; static long em_steps=0;
/* ground_match 6, the linear rule of cvc5's multi-triggers: in one matching of
   a clause (one call), a ground term that served at a trigger position in a
   made instance is not used at that position again; and a cap of the steps of
   the call (ground_match_steps) */
static int em_linear=0; static long em_cap=0, em_steps0=0; static int em_cur[32];
static unsigned long* em_used=NULL; static long em_usedcap=0, em_usedn=0;
static unsigned long em_ukey(int j, int u) { return ((unsigned long)(j+1)<<40) ^ (unsigned long)(u+1); }
/* the linear rule: did the term u serve at the trigger position j in a
   made instance (a table of keys (j,u), open addressing) */
static int em_is_used(int j, int u) {
  unsigned long k=em_ukey(j,u); long s;
  if (!em_usedcap) return 0;
  for(s=(long)((k*1099511628211UL)%(unsigned long)em_usedcap); em_used[s]; s=(s+1)%em_usedcap) if (em_used[s]==k) return 1;
  return 0;
}
/* notes that the term u served at the trigger position j; the table
   doubles when half full (first 1024); on no memory nothing is noted */
static void em_mark_used(int j, int u) {
  unsigned long k=em_ukey(j,u); long s;
  if (2*(em_usedn+1)>em_usedcap) {
    long nc=(em_usedcap ? 2*em_usedcap : 1024), i; unsigned long* nt=(unsigned long*)sys_malloc(sizeof(unsigned long)*nc);
    if (!nt) return;
    for(i=0;i<nc;i++) nt[i]=0;
    for(i=0;i<em_usedcap;i++) if (em_used[i]) { long t=(long)((em_used[i]*1099511628211UL)%(unsigned long)nc); while (nt[t]) t=(t+1)%nc; nt[t]=em_used[i]; }
    if (em_used) sys_free(em_used);
    em_used=nt; em_usedcap=nc;
  }
  for(s=(long)((k*1099511628211UL)%(unsigned long)em_usedcap); em_used[s]; s=(s+1)%em_usedcap) if (em_used[s]==k) return;
  em_used[s]=k; em_usedn++;
}
static glb* em_g=NULL;

/* frees the tables of the E-matching (the linear rule, the gkc terms, the
   smallest members, the index by symbol) */
static void wr_ground_cc_em_reset(void) {
  if (em_used) sys_free(em_used);
  em_used=NULL; em_usedcap=0; em_usedn=0;
  if (cc_gt) sys_free(cc_gt);
  if (cc_mm) sys_free(cc_mm);
  if (cc_mmst) sys_free(cc_mmst);
  if (cc_sx) sys_free(cc_sx);
  cc_gt=NULL; cc_mm=NULL; cc_mmst=NULL; cc_sx=NULL; cc_capgt=0; cc_capmm=0; cc_nsx=0; cc_sxgen=-1; cc_valid=0;
}

int wr_ground_cc_ready(void) { return cc_valid && cc_nt>0; }

// the id of a ground gkc term, without making one (-1 when the closure has no such term)
static int cc_lookup_only(gint sym, int n, int* ids) {
  unsigned long h; long s; int i;
  if (!cc_hc || cc_caphc<=0) return -1;
  h=cc_hash(sym,n,ids);
  for(s=(long)(h%(unsigned long)cc_caphc); cc_hc[s]>=0; s=(s+1)%cc_caphc) {
    cc_term_t* t=&cc_t[cc_hc[s]];
    if (t->sym!=sym || t->n!=n) continue;
    for(i=0;i<n;i++) if (cc_ap[t->args+i]!=ids[i]) break;
    if (i==n) return cc_hc[s];
  }
  return -1;
}

/* the term id of the ground gkc term t, without making one; -1 when the
   closure has no such term or t has a variable */
static int cc_id_only(glb* g, gint t) {
  gptr tp; int i, n, ids[64];
  if (isvar(t)) return -1;
  if (!isdatarec(t)) return cc_lookup_only(t,0,NULL);
  tp=decode_record(g->db,t);
  n=get_record_len(tp)-(g->unify_firstuseterm)-(g->unify_footerlen)-1;
  if (n<0) n=0;
  if (n>64) return -1;
  for(i=0;i<n;i++) { ids[i]=cc_id_only(g,tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1+i]); if (ids[i]<0) return -1; }
  return cc_lookup_only(tp[RECORD_HEADER_GINTS+(g->unify_funpos)],n,ids);
}

// a gkc term of the term id (built once and kept)
static gint cc_gterm(glb* g, int id) {
  gptr rp; int i, n;
  if (cc_capgt<cc_nt) {
    int nc=2*cc_nt+16; gint* na=(gint*)sys_realloc(cc_gt,sizeof(gint)*nc);
    if (!na) return 0;
    for(i=cc_capgt;i<nc;i++) na[i]=0;
    cc_gt=na; cc_capgt=nc;
  }
  if (cc_gt[id]) return cc_gt[id];
  n=cc_t[id].n;
  if (n==0) { cc_gt[id]=cc_t[id].sym; return cc_gt[id]; }
  rp=(gptr)wr_create_term(g,n+1);
  if (!rp) return 0;
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  wr_set_term_subterm(g,rp,0,cc_t[id].sym);
  for(i=0;i<n;i++) { gint a=cc_gterm(g,cc_ap[cc_t[id].args+i]); if (!a) return 0; wr_set_term_subterm(g,rp,i+1,a); }
  cc_gt[id]=encode_record(g->db,rp);
  return cc_gt[id];
}

// the smallest member of the class of the term id
static int cc_minmember(int id) {
  int r=cc_find(id), m, best;
  if (cc_capmm<cc_nt) {
    int c1=cc_capmm, c2=cc_capmm;
    if (cc_grow(&cc_mm,&c1,cc_nt+1,0)<0 || cc_grow(&cc_mmst,&c2,cc_nt+1,-1)<0) return r;
    cc_capmm=c1;
  }
  if (cc_mmst[r]==cc_gen) return cc_mm[r];
  best=r; m=r;
  do { if (m<best) best=m; m=cc_next[m]; } while (m!=r);
  cc_mm[r]=best; cc_mmst[r]=cc_gen;
  return best;
}

/* the order of the index cc_sx: by symbol, then by term id */
static int cc_sxcmp(const void* a, const void* b) {
  gint x=cc_t[*(const int*)a].sym, y=cc_t[*(const int*)b].sym;
  if (x<y) return -1;
  if (x>y) return 1;
  return (*(const int*)a<*(const int*)b) ? -1 : (*(const int*)a>*(const int*)b);
}

/* the first position of sym in the sorted index cc_sx (binary search) */
static int cc_sxfirst(gint sym) {
  int lo=0, hi=cc_nsx;
  while (lo<hi) { int m=(lo+hi)/2; if (cc_t[cc_sx[m]].sym<sym) lo=m+1; else hi=m; }
  return lo;
}

/* the number of the clause variable p in em_nums, or -1 */
static int em_var(gint p) {
  int i;
  for(i=0;i<em_nv;i++) if (em_nums[i]==decode_var(p)) return i;
  return -1;
}

/* 1 when the pattern p has a variable */
static int em_hasvar(glb* g, gint p) {
  gptr tp; int i, len;
  if (isvar(p)) return 1;
  if (!isdatarec(p)) return 0;
  tp=decode_record(g->db,p); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) if (em_hasvar(g,tp[i])) return 1;
  return 0;
}

static int em_trigger(int j);

/* a full match: binds each clause variable to a gkc term of its class (the
   smallest member) and calls the callback with 1 (make the instance); the
   bindings are cleared after. Returns the result of the callback (1 stops). */
static int em_emit(void) {
  glb* g=em_g; int i, r;
  for(i=0;i<em_nv;i++) {
    gint v=UNASSIGNED;
    if (em_B[i]>=0) { v=cc_gterm(g,cc_minmember(em_B[i])); if (!v) { int k; for(k=0;k<i;k++) (g->varbanks)[em_nums[k]]=UNASSIGNED; return 0; } }
    (g->varbanks)[em_nums[i]]=v;
  }
  { long made0=(g->stat_prop_inst_derived_cl);
    r=em_cb(g,em_ctx,1);
    for(i=0;i<em_nv;i++) (g->varbanks)[em_nums[i]]=UNASSIGNED;
    // the linear rule: the terms of a match that made a new instance are used (a
    // repeat uses nothing, so a later round can match them with other terms)
    if (em_linear && (g->stat_prop_inst_derived_cl)>made0) { int j; for(j=0;j<em_ntrig;j++) em_mark_used(j,em_cur[j]); } }
  return r;
}

// the goals 0..ng-1 (the last first); then the trigger j+1
static int em_goals(int j, int ng) {
  glb* g=em_g; gint p; int c, r=0;
  if (((++em_steps)&1023)==0 && em_cb(g,em_ctx,0)) return 1;
  if (em_cap>0 && em_steps-em_steps0>em_cap) return 1; // the cap of the steps of this matching
  if (ng==0) return em_trigger(j+1);
  p=em_gp[ng-1]; c=em_gc[ng-1];
  if (isvar(p)) {
    int i=em_var(p);
    if (i>=0) {
      if (em_B[i]>=0) { if (cc_find(em_B[i])==cc_find(c)) r=em_goals(j,ng-1); }
      else { em_B[i]=c; r=em_goals(j,ng-1); em_B[i]=-1; }
    }
  } else if (!isdatarec(p) || !em_hasvar(g,p)) {
    int id=cc_id_only(g,p);
    if (id>=0 && cc_find(id)==cc_find(c)) r=em_goals(j,ng-1);
  } else {
    gptr tp=decode_record(g->db,p); gint f=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
    int n=get_record_len(tp)-(g->unify_firstuseterm)-(g->unify_footerlen)-1, root=cc_find(c), m=root, i;
    if (n>=0 && ng-1+n<=4096) {
      do {
        if (cc_t[m].sym==f && cc_t[m].n==n) {
          for(i=0;i<n;i++) { em_gp[ng-1+i]=tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1+i]; em_gc[ng-1+i]=cc_ap[cc_t[m].args+i]; }
          r=em_goals(j,ng-1+n);
          if (r) break;
        }
        m=cc_next[m];
      } while (m!=root);
    }
  }
  em_gp[ng-1]=p; em_gc[ng-1]=c;
  return r;
}

// the trigger j at the term u
static int em_top(int j, int u, gptr tp, int n) {
  int i;
  if (n>4096) return 0;
  if (em_linear && em_is_used(j,u)) return 0; // the linear rule: u served at position j already
  em_cur[j]=u;
  for(i=0;i<n;i++) { em_gp[i]=tp[RECORD_HEADER_GINTS+(em_g->unify_firstuseterm)+1+i]; em_gc[i]=cc_ap[cc_t[u].args+i]; }
  return em_goals(j,n);
}

/* matches the trigger j (and then the later ones): at the terms that use a
   member of the class of a bound variable argument, or else at every term of
   its symbol in the index. 1 when the matching must stop. */
static int em_trigger(int j) {
  glb* g=em_g; gptr tp; gint f; int n, i, bc=-1, r, e;
  if (j==em_ntrig) return em_emit();
  if (!isdatarec(em_trig[j])) return 0;
  tp=decode_record(g->db,em_trig[j]); f=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
  n=get_record_len(tp)-(g->unify_firstuseterm)-(g->unify_footerlen)-1;
  if (n<=0) return 0;
  for(i=0;i<n;i++) {
    gint a=tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1+i]; int vi;
    if (isvar(a) && (vi=em_var(a))>=0 && em_B[vi]>=0) { bc=cc_find(em_B[vi]); break; }
  }
  if (bc>=0) {
    // a bound variable as an argument: the terms that use a member of its class
    int m=bc, k;
    do {
      for(k=cc_ufirst[m]; k>=0; k=cc_uses[k+1]) {
        int u=cc_uses[k];
        if (cc_t[u].sym!=f || cc_t[u].n!=n || (n<=64 && cc_sigpos[u]<0)) continue;
        r=em_top(j,u,tp,n);
        if (r) return r;
      }
      m=cc_next[m];
    } while (m!=bc);
    return 0;
  }
  for(e=cc_sxfirst(f); e<cc_nsx && cc_t[cc_sx[e]].sym==f; e++) {
    int u=cc_sx[e];
    if (cc_t[u].n!=n) continue;
    r=em_top(j,u,tp,n);
    if (r) return r;
  }
  return 0;
}

/* the index by symbol of the compound terms with an entry in the signature
   table, made again after a change of the closure; -1 when no memory is left */
static int cc_sx_build(void) {
  int i;
  if (cc_sxgen==cc_gen) return 0;
  if (cc_sx) sys_free(cc_sx);
  cc_sx=(int*)sys_malloc(sizeof(int)*(cc_nt+1)); cc_nsx=0;
  if (!cc_sx) return -1;
  for(i=0;i<cc_nt;i++) if (cc_t[i].n>0 && (cc_t[i].n>64 || cc_sigpos[i]>=0)) cc_sx[cc_nsx++]=i;
  qsort(cc_sx,cc_nsx,sizeof(int),cc_sxcmp);
  cc_sxgen=cc_gen;
  return 0;
}

/* 1 when the closure has a compound term of sym with a signature entry, 0 when
   not, -1 when the closure is not ready or the index cannot be built */
int wr_ground_cc_has_sym(gint sym) {
  int e;
  if (!wr_ground_cc_ready()) return -1;
  if (cc_sx_build()<0) return -1;
  e=cc_sxfirst(sym);
  return (e<cc_nsx && cc_t[cc_sx[e]].sym==sym) ? 1 : 0;
}

/* E-matching of the ntrig triggers (at most 32) with the nv clause variables
   nums (at most 64) over the classes of the last closure. cb(g,ctx,1) makes
   an instance from the bindings in g->varbanks; cb(g,ctx,0) asks whether to
   stop (the deadline); a result 1 of cb stops the matching. ground_match 6
   adds the linear rule and the step cap ground_match_steps. Returns 1 when
   stopped, -1 when the closure is not ready or the arguments are out of
   range, else 0. */
int wr_ground_cc_ematch(glb* g, gint* trig, int ntrig, int* nums, int nv, int (*cb)(glb*,void*,int), void* ctx) {
  int i, r;
  if (!wr_ground_cc_ready() || ntrig<1 || ntrig>32 || nv<1 || nv>64) return -1;
  if (cb(g,ctx,0)) return 1; // the deadline (asked through the callback) before the index is built
  if (cc_sx_build()<0) return -1;
  em_g=g; em_ntrig=ntrig; for(i=0;i<ntrig;i++) em_trig[i]=trig[i];
  em_nums=nums; em_nv=nv; for(i=0;i<nv;i++) em_B[i]=-1;
  em_cb=cb; em_ctx=ctx;
  em_linear=((g->ground_match)==6); em_cap=((g->ground_match)==6 ? (long)(g->ground_match_steps) : 0); em_steps0=em_steps;
  if (em_linear && em_usedn>0) { long k; for(k=0;k<em_usedcap;k++) em_used[k]=0; em_usedn=0; }
  r=em_trigger(0);
  (g->stat_ground_match_steps)+=(em_steps-em_steps0);
  return r;
}

/* the loop of the solver and the closure after a satisfiable solve: returns
   the last result of the solver */
static int wr_ground_cc_loop(glb* g, wr_ground_sat_state* st, int decision_limit, int res) {
  clock_t t0=clock();
  while (res==WR_SAT_SATISFIABLE) {
    long dl=wr_sat_get_deadline(st->solver);
    int n;
    if (dl>0 && (long)clock()>=dl) break;
    { clock_t c0=clock();
      n=cc_check(g,st->solver,(g->ground_cc_conflicts));
      (g->stat_ground_cc_closure_ms)+=(int)(1000.0*(double)(clock()-c0)/(double)CLOCKS_PER_SEC); }
    if (n<=0) break; // no conflict (a model modulo equality of the ground set), the deadline, or an error
    if (cc_late_hit) { if (wr_ground_sat_add(g)>=0) {} break; }
    if (wr_ground_sat_add(g)<0) break;
    (g->stat_ground_cc_solves)++;
    res=wr_sat_solve(st->solver,decision_limit);
  }
  (g->stat_ground_cc_ms)+=(int)(1000.0*(double)(clock()-t0)/(double)CLOCKS_PER_SEC);
  return res;
}

/* the lengths of the conflict clauses: the median and the largest */
void wr_ground_cc_lens(int* median, int* largest) {
  int i, j, m=0;
  *median=0; *largest=0;
  if (!cc_nlens) return;
  for(i=0;i<cc_nlens;i++) if (cc_lens[i]>m) m=cc_lens[i];
  *largest=m;
  // the median by a count (the lengths are small)
  {
    int half=(cc_nlens+1)/2, c=0;
    for(j=0;j<=m;j++) { for(i=0;i<cc_nlens;i++) if (cc_lens[i]==j) c++; if (c>=half) { *median=j; break; } }
  }
}

static int wr_ground_sat_solve_core(glb* g, int decision_limit, int repeat);

int wr_ground_sat_solve_once(glb* g, int decision_limit) { return wr_ground_sat_solve_core(g,decision_limit,0); }

int wr_ground_sat_solve(glb* g, int decision_limit) { return wr_ground_sat_solve_core(g,decision_limit,1); }

/* one solve of the ground set; with repeat, at the decision limit the solve
   goes on with a ten times larger limit until the deadline of the step. With
   ground_cc the closure loop follows a satisfiable solve. Unsatisfiable: the
   empty clause with the ground clauses of the clausal core as parents is
   registered as the answer. Returns WR_SAT_SATISFIABLE, _UNSATISFIABLE or
   _UNKNOWN. */
static int wr_ground_sat_solve_core(glb* g, int decision_limit, int repeat) {
  wr_ground_sat_state* st=wr_ground_sat_get(g);
  int res, k, ncore=0;
  gptr parents;
  gint history;
  if (!st) return WR_SAT_UNKNOWN;
  (g->stat_ground_sat_steps)++;
  st->sat=0;
  {
    // the deadline of the step holds for the first solve too (with the check
    // of the input clauses and its own time the solve has no decision limit)
    long dl0=(repeat ? wr_ground_sat_deadline(g) : 0);
    if (dl0>0) wr_sat_set_deadline(st->solver,dl0);
    res=wr_sat_solve(st->solver,decision_limit);
    if (dl0>0) wr_sat_set_deadline(st->solver,0);
  }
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
  if ((g->ground_cc) && res==WR_SAT_SATISFIABLE) {
    // the key ground_cc: the closure on the model and the conflict clauses, until
    // a model modulo equality, a refutation, or the deadline (the share of the
    // slice in the normal step; the experiment mode has set the solver's own)
    long dl=(repeat ? wr_ground_sat_deadline(g) : 0);
    if (dl>0) wr_sat_set_deadline(st->solver,dl);
    res=wr_ground_cc_loop(g,st,decision_limit,res);
    if (dl>0) wr_sat_set_deadline(st->solver,0);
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

/* the value of the atom var in the model of the last satisfiable solve: 1,
   -1, or 0 (unknown, no model) */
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

/* frees the state of the ground step of g and (with ground_cc) the closure */
void wr_ground_sat_end(glb* g) {
  wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
  if (g->ground_cc) wr_ground_cc_reset();
  if (!st) return;
  wr_sat_free(st->solver);
  sys_free(st->srcs);
  sys_free(st);
  (g->ground_sat_state)=NULL;
}


/* the milliseconds from the clock value a to b */
static long wr_exp_ms(clock_t a, clock_t b) { return (long)(1000.0*(double)(b-a)/(double)CLOCKS_PER_SEC); }

/* the experiment mode: grounds the input clauses, the active and the
   passive clauses until the deadline; 1 when the deadline ended it */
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
      if (budget && wr_ground_input_kind(g,offsettoptr(db,cellptr->car))!=pass) continue;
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

/* the experiment mode: gives the new clauses to the solver and solves until
   an answer or the deadline (the decision limit ten times larger after each
   solve that ends at it); the result of the last solve, -1 on an error */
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

/* the experiment mode (the key ground_sat_exp): after a slice of N seconds
   without a proof, the grounding for at most N seconds (the input clauses, the
   given clauses as active ones, the kept clauses as passive ones, with the
   options that are set), then the solver for at most N seconds (the decision
   limit ten times larger after each solve that ends at it). With ground_stages
   the stages alternate with the solves: the grounding of each stage takes its
   time from the N seconds of the grounding, each solve from the N seconds of
   the solver; the step ends when one of them is used up. Returns 2 when a proof
   was found, 0 when not, -1 on an error. */
int wr_ground_sat_exp_step(glb* g) {
  double n=0;
  clock_t t0, gdl, sdl, a;
  long gms=0, sms=0;
  int res=WR_SAT_UNKNOWN, stage, hit=0;
  if (!wr_ground_sat_active(g)) return 0;
  // N: the time limit of the run (max_dseconds, else the seconds of the run,
  // else of the call), at least 1 s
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
      if (sres!=0) break; // the stage made nothing, or an error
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

/* the ground step of a run (after the search, or as the check of the input
   clauses): the new clauses to the solver, a solve within the share of the
   slice, then the stages (ground_stages) or the matching rounds
   (ground_match), each followed by a solve. Returns 2 on a proof, -1 on an
   error, else 0. */
int wr_ground_sat_step(glb* g) {
  int res;
  clock_t t0=clock();
  // the check of the input clauses with its own time: no decision limit, its
  // deadline stops the solves
  int dec=(((g->ground_sat_in_input) && (g->ground_sat_input_ms)>0) ? -1 : (g->ground_sat_decisions));
  if (!wr_ground_sat_active(g)) return 0;
  if (wr_ground_sat_add(g)<0) return -1;
  if (wr_ground_sat_input_late(g)) {
    // the deadline passed while the clauses went to the solver: no solve (a
    // check counted once in stat_ground_sat_input_timeouts)
    if (!wr_ground_input_late_counted) (g->stat_ground_sat_input_timeouts)++;
    wr_ground_input_late_counted=1;
    (g->ground_sat_done)=1;
    (g->stat_ground_sat_ms)+=(int)(1000.0*(double)(clock()-t0)/(double)CLOCKS_PER_SEC);
    return 0;
  }
  res=wr_ground_sat_solve(g,dec);
  if ((g->ground_stages) && res!=WR_SAT_UNSATISFIABLE && !(g->proof_found)) {
    // the key ground_stages: the later stages, each followed by a solve, until a proof, the
    // cap ground_sat_clauses or the end of the list of constants
    int stage, sres;
    for(stage=1; ; stage++) {
      sres=wr_ground_add_stage(g,stage);
      if (sres==2) return 2;     // a contradiction found by the grounding
      if (sres!=0) break;
      if (wr_ground_sat_add(g)<0) return -1;
      res=wr_ground_sat_solve(g,dec);
      if (res==WR_SAT_UNSATISFIABLE) break;
    }
  }
  if ((g->ground_match) && !(g->ground_stages) && res!=WR_SAT_UNSATISFIABLE && !(g->proof_found)) {
    // the key ground_match in the normal step (also the check of the input
    // clauses): the matching rounds, each followed by a solve, within the share
    long dl=wr_ground_sat_deadline(g), dlm=dl;
    int round, mres, reach=((g->ground_match)==7);
    // ground_match 7: one solve after the rounds; the rounds take at most four
    // fifths of the time left, so that the solve has the rest
    if (reach && dl>0 && dl>(long)clock()) dlm=(long)clock()+(dl-(long)clock())*4/5;
    wr_ground_match_reset(g);
    for(round=1; ; round++) {
      if (dlm>0 && (long)clock()>=dlm) break;
      wr_ground_set_deadline(dlm);
      mres=wr_ground_match_round(g,round);
      wr_ground_set_deadline(0);
      if (mres==2 || (g->proof_found)) { wr_ground_match_reset(g); (g->ground_sat_done)=1; return 2; }
      if (mres!=0) break;
      if (wr_ground_sat_add(g)<0) break;
      if (reach) continue;
      {
        // the solve within the deadline of the step (a solve of the share would
        // take a new share from the present time at each round)
        wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
        if (st && dl>0) wr_sat_set_deadline(st->solver,dl);
        res=wr_ground_sat_solve_once(g,(dl>0 ? -1 : g->ground_sat_decisions));
        if (st && dl>0) wr_sat_set_deadline(st->solver,0);
      }
      if (res==WR_SAT_UNSATISFIABLE || (g->proof_found)) break;
    }
    if (reach && !(g->proof_found) && wr_ground_sat_add(g)>=0) {
      // ground_match 7: the solve of the instances made, in the time left
      wr_ground_sat_state* st=(wr_ground_sat_state*)(g->ground_sat_state);
      clock_t ts=clock();
      if (st && dl>0) wr_sat_set_deadline(st->solver,dl);
      res=wr_ground_sat_solve_once(g,(dl>0 ? -1 : g->ground_sat_decisions));
      if (st && dl>0) wr_sat_set_deadline(st->solver,0);
      if ((g->print_flag) && (g->print_level_flag)>15)
        printf("%% ground_match 7: the rounds %ld ms, the solve %ld ms, %s\n",
          (long)(((double)(ts-t0)*1000.0)/CLOCKS_PER_SEC),(long)(((double)(clock()-ts)*1000.0)/CLOCKS_PER_SEC),
          (res==WR_SAT_UNSATISFIABLE ? "unsatisfiable" : (res==WR_SAT_SATISFIABLE ? "satisfiable" : "unknown")));
    }
    wr_ground_match_reset(g);
  }
  (g->ground_sat_done)=1;
  // the slices of the solves of this step to stat_ground_sat_slices
  { wr_ground_sat_state* sst=(wr_ground_sat_state*)(g->ground_sat_state);
    if (sst && sst->solver) { long sl=wr_sat_slices(sst->solver); (g->stat_ground_sat_slices)+=(int)(sl-sst->slices0); sst->slices0=sl; } }
  if ((g->print_flag) && (g->print_level_flag)>=20) {
    // print level 20: the constants of the grounding and the size of the solver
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
