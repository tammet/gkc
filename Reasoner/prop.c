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

 /** @file prop.c
 * Propositional reasoning functions.  
 */

/* ====== Includes =============== */


#ifdef __cplusplus
extern "C" {
#endif

#include <time.h>
#include "rincludes.h"  
#include "eqpreproc.h" // wr_eqp_run_list: the clause list of the run
#include "groundsat.h"


/* ====== Private defs =========== */

#define PROP_CL_VARSTART RECORD_HEADER_GINTS+CLAUSE_EXTRAHEADERLEN

//#define DEBUG


/* ====== Private headers ======== */

/* ====== Functions ============== */


/*
  
  create all (one or more) prop instances (integer vecs) of cl 
  and store them in

  return:
     -1 : error: cannot allocate
     0: all ok
     1: was discarded as tautology or subsumed
     2: contradiction found
 */

/* ======== the key ground_sat: a hash set of the ground clauses of a run ========
   The literals of a ground clause are sorted (by the signed number of the
   propositional variable), so two equal ground clauses have equal arrays. The
   set keeps the indexes in g->prop_clauses. */

static int wr_ground_lit_cmp(const void* a, const void* b) {
  gint x=*(const gint*)a, y=*(const gint*)b;
  return (x<y) ? -1 : ((x>y) ? 1 : 0);
}

static unsigned long wr_ground_cl_hash(gint* lits, int n) {
  unsigned long h=1469598103934665603UL; int i;
  for(i=0;i<n;i++) { h^=(unsigned long)lits[i]; h*=1099511628211UL; }
  return h;
}

static int wr_ground_clset_equal(glb* g, int idx, gint* lits, int n) {
  void* db=g->db; cvec clauses=rotp(g,g->prop_clauses); gptr rec=rotp(g,clauses[idx]); int i;
  UNUSED(db);
  if (wg_count_prop_clause_atoms(db,rec)!=n) return 0;
  for(i=0;i<n;i++) if (wg_get_prop_clause_atom(db,rec,i)!=lits[i]) return 0;
  return 1;
}

/* sorts lits[0..n-1]; 1 when the same ground clause is in the set, else 0 */
int wr_ground_clset_find(glb* g, gint* lits, int n) {
  unsigned long h; int s;
  qsort(lits,n,sizeof(gint),wr_ground_lit_cmp);
  if (!(g->ground_clset)) return 0;
  h=wr_ground_cl_hash(lits,n)%(unsigned long)(g->ground_clset_slots);
  for(s=(int)h; (g->ground_clset)[s]>=0; s=(s+1)%(g->ground_clset_slots))
    if (wr_ground_clset_equal(g,(g->ground_clset)[s],lits,n)) return 1;
  return 0;
}

static gint* wr_ground_putbuf=NULL; static int wr_ground_putcap=0; // the literals of a clause put into the set

static void wr_ground_clset_put(glb* g, int idx) {
  void* db=g->db; cvec clauses=rotp(g,g->prop_clauses); gptr rec=rotp(g,clauses[idx]);
  gint* lits; int n, i, s;
  UNUSED(db);
  n=wg_count_prop_clause_atoms(db,rec);
  if (n+1>wr_ground_putcap) {
    int nc=(n+1>2*wr_ground_putcap ? n+1 : 2*wr_ground_putcap);
    gint* nb=(gint*)sys_realloc(wr_ground_putbuf,sizeof(gint)*nc);
    if (!nb) return;
    wr_ground_putbuf=nb; wr_ground_putcap=nc;
  }
  lits=wr_ground_putbuf;
  for(i=0;i<n;i++) lits[i]=wg_get_prop_clause_atom(db,rec,i);
  s=(int)(wr_ground_cl_hash(lits,n)%(unsigned long)(g->ground_clset_slots));
  while ((g->ground_clset)[s]>=0) s=(s+1)%(g->ground_clset_slots);
  (g->ground_clset)[s]=idx;
  (g->ground_clset_n)++;
}

/* adds the ground clause with the index idx of g->prop_clauses */
void wr_ground_clset_add(glb* g, int idx) {
  int i;
  if (!(g->ground_clset) || 2*((g->ground_clset_n)+1)>(g->ground_clset_slots)) {
    // a new table of twice the size, the entries again
    int nslots=((g->ground_clset_slots) ? 2*(g->ground_clset_slots) : 4096);
    int* old=(g->ground_clset); int oldslots=(g->ground_clset_slots);
    int* nt=(int*)sys_malloc(sizeof(int)*nslots);
    if (!nt) return;
    for(i=0;i<nslots;i++) nt[i]=-1;
    (g->ground_clset)=nt; (g->ground_clset_slots)=nslots; (g->ground_clset_n)=0;
    if (old) {
      for(i=0;i<oldslots;i++) if (old[i]>=0) wr_ground_clset_put(g,old[i]);
      sys_free(old);
    }
  }
  wr_ground_clset_put(g,idx);
}

/* ======== several instances per clause, and the order of the constants (the key ground_sat) ========

   The ordered list of constants of the run (g->ground_consts): every
   constant (a symbol without arguments at an argument place, a Skolem
   constant included) of the input clauses, with its number of occurrences
   and whether it occurs in a question clause (the role goal) or an
   assumption clause. The order is the key ground_const_order. */

typedef struct { gint c; int count; int first; int inq; int ina; } wr_gc_entry;
typedef struct { wr_gc_entry* e; int n; int cap; int* slots; int nslots; } wr_gc_table;

static int wr_gc_slot(wr_gc_table* t, gint c) {
  // open addressing on the gint of the constant (a constant has one encoding)
  unsigned long h=((unsigned long)c*2654435761UL)%(unsigned long)(t->nslots);
  while (t->slots[h]>=0 && t->e[t->slots[h]].c!=c) h=(h+1)%(unsigned long)(t->nslots);
  return (int)h;
}

static int wr_gc_add(wr_gc_table* t, gint c, int inq, int ina) {
  int s=wr_gc_slot(t,c), i;
  if (t->slots[s]<0) {
    if (t->n>=t->cap || 2*(t->n+1)>t->nslots) return 0; // full: the constant is left out
    i=t->n++;
    t->e[i].c=c; t->e[i].count=0; t->e[i].first=i; t->e[i].inq=0; t->e[i].ina=0;
    t->slots[s]=i;
  }
  i=t->slots[s];
  t->e[i].count++;
  if (inq) t->e[i].inq=1;
  if (ina) t->e[i].ina=1;
  return 1;
}

static void wr_gc_walk(glb* g, wr_gc_table* t, gint x, int inq, int ina) {
  gptr xp; int i, len, start;
  if (isvar(x)) return;
  if (!isdatarec(x)) { wr_gc_add(t,x,inq,ina); return; }
  xp=decode_record(g->db,x); len=get_record_len(xp);
  start=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
  for(i=start+1; i<RECORD_HEADER_GINTS+len; i++) wr_gc_walk(g,t,xp[i],inq,ina); // the symbol is left out
}

static int wr_gc_cmp_freq;  // 1: by decreasing count, -1: by increasing count; then by the first occurrence
static wr_gc_entry* wr_gc_base;
static int wr_gc_cmp(const void* a, const void* b) {
  const wr_gc_entry* x=&wr_gc_base[*(const int*)a]; const wr_gc_entry* y=&wr_gc_base[*(const int*)b];
  if (x->count!=y->count) return wr_gc_cmp_freq*((x->count<y->count) ? 1 : -1);
  return x->first-y->first;
}

/* 1 for a propositional atom: the record $pr(p) of the parser, whose argument
   is the name of the atom and no constant (only an argument of a predicate or
   a function is a constant of the list) */
static int wr_gc_prop_atom(glb* g, gint a) {
  gptr ap; gint fun; char* s;
  if (!isdatarec(a)) return 1;
  ap=decode_record(g->db,a);
  if (get_record_len(ap)<=(g->unify_funpos)) return 0;
  fun=ap[RECORD_HEADER_GINTS+(g->unify_funpos)];
  if (wg_get_encoded_type(g->db,fun)!=WG_URITYPE) return 0;
  s=wg_decode_uri(g->db,fun);
  return (s && !strcmp(s,"$pr")) ? 1 : 0;
}

int wr_ground_make_consts(glb* g) {
  void* db=g->db;
  wr_gc_table t;
  gint cell, prio, h;
  gcell* cellptr;
  gptr cl;
  int i, m, k, n, *byfreq=NULL, *list=NULL, *used=NULL, nl=0, inq, ina, dec;
  if (g->ground_consts) return g->ground_nconsts;
  t.cap=100000; t.n=0; t.nslots=2*t.cap+1;
  t.e=(wr_gc_entry*)sys_malloc(sizeof(wr_gc_entry)*t.cap);
  t.slots=(int*)sys_malloc(sizeof(int)*t.nslots);
  if (!t.e || !t.slots) { if (t.e) sys_free(t.e); if (t.slots) sys_free(t.slots); return 0; }
  for(i=0;i<t.nslots;i++) t.slots[i]=-1;
  long ci=0;
  for(cell=wr_eqp_run_list(g,db); cell; cell=cellptr->cdr,ci++) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=wr_ground_input_original(g,offsettoptr(db,cellptr->car),ci); // the copy made before the forks, if any
    h=wr_get_history(g,cl);
    prio=((h && isdatarec(h)) ? wr_get_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS) : 0);
    dec=(prio ? wr_decode_priority(g,prio) : 0);
    inq=(dec==WR_HISTORY_GOAL_ROLENR); ina=(dec==WR_HISTORY_ASSUMPTION_ROLENR);
    if (wg_rec_is_rule_clause(db,cl)) {
      m=wg_count_clause_atoms(db,cl);
      for(k=0;k<m;k++) {
        gint a=wg_get_rule_clause_atom(db,cl,k);
        if (!wr_gc_prop_atom(g,a)) wr_gc_walk(g,&t,a,inq,ina);
      }
    } else if (!wr_gc_prop_atom(g,encode_record(db,cl))) wr_gc_walk(g,&t,encode_record(db,cl),inq,ina);
  }
  n=t.n;
  byfreq=(int*)sys_malloc(sizeof(int)*(n+1)); list=(int*)sys_malloc(sizeof(int)*(n+1)); used=(int*)sys_malloc(sizeof(int)*(n+1));
  if (!byfreq || !list || !used) n=0;
  for(i=0;i<n;i++) { byfreq[i]=i; used[i]=0; }
  wr_gc_base=t.e; wr_gc_cmp_freq=1;
  if (n) qsort(byfreq,n,sizeof(int),wr_gc_cmp);
  if ((g->ground_const_order)==GROUND_ORDER_RAREST_CONJ) {
    // the constants of the question, the rarest first (E's rule), then the rest by frequency
    int* byrare=(int*)sys_malloc(sizeof(int)*(n+1));
    if (byrare) {
      for(i=0;i<n;i++) byrare[i]=i;
      wr_gc_cmp_freq=-1;
      if (n) qsort(byrare,n,sizeof(int),wr_gc_cmp);
      for(i=0;i<n;i++) if (t.e[byrare[i]].inq) { list[nl++]=byrare[i]; used[byrare[i]]=1; }
      sys_free(byrare);
    }
    for(i=0;i<n;i++) if (!used[byfreq[i]]) { list[nl++]=byfreq[i]; used[byfreq[i]]=1; }
  } else {
    // the most frequent constant, then the question, then the assumptions (each by frequency)
    if (n) { list[nl++]=byfreq[0]; used[byfreq[0]]=1; }
    for(i=0;i<n;i++) if (t.e[byfreq[i]].inq && !used[byfreq[i]]) { list[nl++]=byfreq[i]; used[byfreq[i]]=1; }
    for(i=0;i<n;i++) if (t.e[byfreq[i]].ina && !used[byfreq[i]]) { list[nl++]=byfreq[i]; used[byfreq[i]]=1; }
    if ((g->ground_const_order)==GROUND_ORDER_FQA_REST)
      for(i=0;i<n;i++) if (!used[byfreq[i]]) { list[nl++]=byfreq[i]; used[byfreq[i]]=1; }
  }
  (g->ground_consts)=(gint*)sys_malloc(sizeof(gint)*(nl+1));
  if (g->ground_consts) {
    for(i=0;i<nl;i++) (g->ground_consts)[i]=t.e[list[i]].c;
    (g->ground_nconsts)=nl;
  }
  if (byfreq) sys_free(byfreq);
  if (list) sys_free(list);
  if (used) sys_free(used);
  sys_free(t.e); sys_free(t.slots);
  return (g->ground_nconsts);
}

static void wr_gv_walk(glb* g, gint x, int* nums, int* lits, int* nv, int* seen, int litnr);

/* the size of the full grounding of the input clauses: the sum over the
   clauses of C^v, C the number of constants of the grounder's list (the same
   walk as wr_ground_make_consts: no propositional atom counts as a constant;
   with no constant at all C is 1, since the grounder then puts one constant for
   every variable) and v the number of distinct variables of the clause. The
   count stops above cap and returns cap+1; -1 when no memory is left. */
long wr_ground_full_size(glb* g, long cap) {
  void* db=g->db;
  wr_gc_table t;
  gint cell; gcell* cellptr; gptr cl;
  int i, m, k, nums[GROUND_MAX_VARS], lits[GROUND_MAX_VARS], seen[GROUND_MAX_VARS], nv;
  long c, size=0, term;
  t.cap=100000; t.n=0; t.nslots=2*t.cap+1;
  t.e=(wr_gc_entry*)sys_malloc(sizeof(wr_gc_entry)*t.cap);
  t.slots=(int*)sys_malloc(sizeof(int)*t.nslots);
  if (!t.e || !t.slots) { if (t.e) sys_free(t.e); if (t.slots) sys_free(t.slots); return -1; }
  for(i=0;i<t.nslots;i++) t.slots[i]=-1;
  for(cell=wr_eqp_run_list(g,db); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    if (wg_rec_is_rule_clause(db,cl)) {
      m=wg_count_clause_atoms(db,cl);
      for(k=0;k<m;k++) {
        gint a=wg_get_rule_clause_atom(db,cl,k);
        if (!wr_gc_prop_atom(g,a)) wr_gc_walk(g,&t,a,0,0);
      }
    } else if (!wr_gc_prop_atom(g,encode_record(db,cl))) wr_gc_walk(g,&t,encode_record(db,cl),0,0);
  }
  c=(t.n>0 ? t.n : 1);
  sys_free(t.e); sys_free(t.slots);
  for(cell=wr_eqp_run_list(g,db); cell && size<=cap; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    nv=0;
    if (wg_rec_is_rule_clause(db,cl)) {
      m=wg_count_clause_atoms(db,cl);
      for(k=0;k<m;k++) wr_gv_walk(g,wg_get_rule_clause_atom(db,cl,k),nums,lits,&nv,seen,k);
    } else wr_gv_walk(g,encode_record(db,cl),nums,lits,&nv,seen,0);
    for(term=1,k=0;k<nv && term<=cap;k++) term*=c;
    size+=term;
  }
  return (size>cap ? cap+1 : size);
}

/* the variables of a clause: their numbers, and in how many literals each occurs */

static void wr_gv_walk(glb* g, gint x, int* nums, int* lits, int* nv, int* seen, int litnr) {
  gptr xp; int i, len, v, j;
  if (isvar(x)) {
    v=decode_var(x);
    for(j=0;j<*nv;j++) if (nums[j]==v) break;
    if (j==*nv) { if (*nv>=GROUND_MAX_VARS) return; nums[j]=v; lits[j]=0; seen[j]=-1; (*nv)++; }
    if (seen[j]!=litnr) { lits[j]++; seen[j]=litnr; }
    return;
  }
  if (!isdatarec(x)) return;
  xp=decode_record(g->db,x); len=get_record_len(xp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++) wr_gv_walk(g,xp[i],nums,lits,nv,seen,litnr);
}

/* the term of a substitution for the history: the constant of one variable,
   or $subst(c1,...,ck) with the constants in the order of the variable numbers */

static gint wr_ground_subst_term(glb* g, int* nums, int nv) {
  gptr rp; int i, j, k, ord[GROUND_MAX_VARS];
  if (nv==1) return (g->prop_subst)[0];
  if (!(g->ground_subst_symbol)) (g->ground_subst_symbol)=wg_encode_uri(g->db,"$subst",NULL);
  if (!(g->ground_subst_symbol)) return (g->prop_constant);
  for(i=0;i<nv;i++) ord[i]=i;
  for(i=0;i<nv;i++) for(j=i+1;j<nv;j++) if (nums[ord[j]]<nums[ord[i]]) { k=ord[i]; ord[i]=ord[j]; ord[j]=k; }
  rp=wr_create_term(g,nv+1); // the symbol, then the constants
  if (!rp) return (g->prop_constant);
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  wr_set_term_subterm(g,rp,0,(g->ground_subst_symbol));
  for(i=0;i<nv;i++) wr_set_term_subterm(g,rp,i+1,(g->prop_subst)[ord[i]]);
  return encode_record(g->db,rp);
}

/* the ground instances of a clause: one (wr_cl_create_propinst1) unless option
   limits of ground_inst_* are 1; else the tuples of constants from g->ground_consts: L for
   one variable; L1 for the variable of two that occurs in more literals (on a
   tie the smaller number) and L2 for the other; lk for each of three and more;
   the tuples in the order of their largest index, at most ground_inst_cap.
   Returns as wr_cl_create_propinst1 (2: a contradiction, -1: an error; else 0) */

// the cap ground_sat_clauses of the key ground_sat alone is reached (as in wr_cl_create_propinst1)
#define WR_GROUND_CAP_REACHED(g) ((g)->ground_sat && !((g)->instgen_strat) && !((g)->propgen_strat) && \
  ((g)->ground_sat_clauses)>0 && ((g)->stat_prop_inst_derived_cl)>=((g)->ground_sat_clauses))

static int wr_ground_kind_share=100; // the key ground_inst_kind: the share of the limits for the clause being grounded
static int wr_ground_in_split=0;      // the key ground_split: 1 while the pieces of a split are grounded
static int wr_ground_split_bkind=-1;  // the key ground_inst_budget: the kind of the clause whose pieces are grounded
static long wr_ground_deadline=0;     // the experiment mode: clock() at which the grounding stops, or 0
static int wr_ground_deadline_hit=0;  // 1 when the grounding stopped at the deadline

void wr_ground_set_deadline(long deadline) { wr_ground_deadline=deadline; wr_ground_deadline_hit=0; }

int wr_ground_deadline_passed(void) { return wr_ground_deadline_hit; }

static int wr_ground_past_deadline(void) {
  if (wr_ground_deadline>0 && (long)clock()>=wr_ground_deadline) wr_ground_deadline_hit=1;
  return wr_ground_deadline_hit;
}

/* the kind of a clause (GROUND_KIND_*): the caller's g->ground_kind, else from
   the history: an input clause (no derivation tag) of the role goal or
   assumption, another input clause, or a derived clause (passive) */
static int wr_ground_clause_kind(glb* g, gptr cl) {
  void* db=g->db; gint h, prio; int dec;
  if ((g->ground_kind)>=0) return (g->ground_kind);
  h=wr_get_history(g,cl);
  if (h && isdatarec(h) && wg_get_record_len(db,rotp(g,h))<=HISTORY_DERIVATION_TAG_POS) {
    prio=wr_get_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS);
    dec=(prio ? wr_decode_priority(g,prio) : 0);
    return ((dec==WR_HISTORY_GOAL_ROLENR || dec==WR_HISTORY_ASSUMPTION_ROLENR) ? GROUND_KIND_QA : GROUND_KIND_INPUT);
  }
  return GROUND_KIND_PASSIVE;
}

int wr_ground_budget_kind(glb* g, gptr cl) {
  void* db=g->db; gint h, prio; int dec;
  h=wr_get_history(g,cl);
  if (h && isdatarec(h) && wg_get_record_len(db,rotp(g,h))<=HISTORY_DERIVATION_TAG_POS) {
    prio=wr_get_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS);
    dec=(prio ? wr_decode_priority(g,prio) : 0);
    if (dec==WR_HISTORY_GOAL_ROLENR) return GROUND_BUDGET_QUESTION;
    if (dec==WR_HISTORY_ASSUMPTION_ROLENR) return GROUND_BUDGET_ASSUMPTION;
    return GROUND_BUDGET_INPUT;
  }
  return ((g->ground_kind)==GROUND_KIND_ACTIVE ? GROUND_BUDGET_ACTIVE : GROUND_BUDGET_PASSIVE);
}

/* the kind of a clause of the input clause list: as wr_ground_budget_kind, but
   a clause with the history of a step (cnf_eq_res_del makes such clauses
   before the search) is an input clause too, of the role of its history */
int wr_ground_input_kind(glb* g, gptr cl) {
  void* db=g->db; gint h, prio; int dec;
  h=wr_get_history(g,cl);
  if (!h || !isdatarec(h) || wg_get_record_len(db,rotp(g,h))<=HISTORY_PRIORITY_POS) return GROUND_BUDGET_INPUT;
  prio=wr_get_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS);
  dec=(prio ? wr_decode_priority(g,prio) : 0);
  if (dec==WR_HISTORY_GOAL_ROLENR) return GROUND_BUDGET_QUESTION;
  if (dec==WR_HISTORY_ASSUMPTION_ROLENR) return GROUND_BUDGET_ASSUMPTION;
  return GROUND_BUDGET_INPUT;
}

/* the counters of the ground clauses made, by the kind of their clause */
static void wr_ground_count_kind(glb* g, gptr cl, int made) {
  if (made<=0) return;
  switch (wr_ground_clause_kind(g,cl)) {
    case GROUND_KIND_QA: (g->stat_ground_inst_qa)+=made; break;
    case GROUND_KIND_INPUT: (g->stat_ground_inst_input)+=made; break;
    case GROUND_KIND_ACTIVE: (g->stat_ground_inst_active)+=made; break;
    default: (g->stat_ground_inst_passive)+=made; break;
  }
}

int wr_cl_create_propinst(glb* g, gptr cl);
static int wr_cl_create_propinst_all(glb* g, gptr cl);

/* ======== the key ground_const_pos: constants by argument places ========
   The structural constraints of Schulz (FLAIRS 2002): a variable at argument i
   of a predicate P in a literal of one sign gets only the constants at argument
   i of P in the input literals of the other sign; a variable or a compound term
   there removes the restriction of the place; a variable at several places gets
   the intersection. Equality atoms and variables inside a function term are not
   restricted. A table of the places of the input clauses (one per run): an entry
   per (P, i, sign of the literals), with the constants found there. */

typedef struct { gint pred; int arg; int neg; int open; int n; int cap; gint* c; } wr_gp_entry;
typedef struct { wr_gp_entry* e; int n; int cap; int* slots; int nslots; } wr_gp_table;

static int wr_gp_slot(wr_gp_table* t, gint pred, int arg, int neg) {
  unsigned long h=(((unsigned long)pred*2654435761UL)^((unsigned long)arg*40503UL)^(unsigned long)neg)%(unsigned long)(t->nslots);
  while (t->slots[h]>=0) {
    wr_gp_entry* x=&(t->e[t->slots[h]]);
    if (x->pred==pred && x->arg==arg && x->neg==neg) break;
    h=(h+1)%(unsigned long)(t->nslots);
  }
  return (int)h;
}

static wr_gp_entry* wr_gp_get(wr_gp_table* t, gint pred, int arg, int neg, int create) {
  int s=wr_gp_slot(t,pred,arg,neg), i;
  if (t->slots[s]>=0) return &(t->e[t->slots[s]]);
  if (!create || t->n>=t->cap || 2*(t->n+1)>t->nslots) return NULL;
  i=t->n++;
  t->e[i].pred=pred; t->e[i].arg=arg; t->e[i].neg=neg; t->e[i].open=0; t->e[i].n=0; t->e[i].cap=0; t->e[i].c=NULL;
  t->slots[s]=i;
  return &(t->e[i]);
}

static void wr_gp_note(wr_gp_entry* x, gint t) {
  int i;
  if (!x || x->open) return;
  if (isvar(t) || isdatarec(t)) { x->open=1; return; } // a variable or a compound term: no restriction
  for(i=0;i<x->n;i++) if (x->c[i]==t) return;
  if (x->n>=x->cap) {
    int nc=(x->cap ? 2*x->cap : 8);
    gint* nn=(gint*)sys_realloc(x->c,sizeof(gint)*nc);
    if (!nn) { x->open=1; return; }
    x->c=nn; x->cap=nc;
  }
  x->c[x->n++]=t;
}

static wr_gp_table* wr_ground_pos_table(glb* g) {
  void* db=g->db;
  wr_gp_table* t=(wr_gp_table*)(g->ground_pos_table);
  gint cell, a; gcell* cellptr; gptr cl, ap;
  int m, k, i, len, neg;
  if (t) return t;
  t=(wr_gp_table*)sys_malloc(sizeof(wr_gp_table));
  if (!t) return NULL;
  t->cap=50000; t->n=0; t->nslots=2*t->cap+1;
  t->e=(wr_gp_entry*)sys_malloc(sizeof(wr_gp_entry)*t->cap);
  t->slots=(int*)sys_malloc(sizeof(int)*t->nslots);
  if (!t->e || !t->slots) { if (t->e) sys_free(t->e); if (t->slots) sys_free(t->slots); sys_free(t); return NULL; }
  for(i=0;i<t->nslots;i++) t->slots[i]=-1;
  long ci=0;
  for(cell=wr_eqp_run_list(g,db); cell; cell=cellptr->cdr,ci++) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=wr_ground_input_original(g,offsettoptr(db,cellptr->car),ci); // the copy made before the forks, if any
    m=(wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1);
    for(k=0;k<m;k++) {
      a=(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,k) : encode_record(db,cl));
      neg=(wg_rec_is_rule_clause(db,cl) ? (wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,cl,k)) ? 1 : 0) : 0);
      if (!isdatarec(a) || wr_equality_atom(g,a)) continue;
      ap=rotp(g,a); len=get_record_len(ap);
      for(i=RECORD_HEADER_GINTS+(g->unify_funpos)+1; i<RECORD_HEADER_GINTS+len; i++)
        wr_gp_note(wr_gp_get(t,ap[RECORD_HEADER_GINTS+(g->unify_funpos)],i,neg,1),ap[i]);
    }
  }
  (g->ground_pos_table)=(void*)t;
  return t;
}

void wr_ground_pos_free(glb* g) {
  wr_gp_table* t=(wr_gp_table*)(g->ground_pos_table);
  int i;
  if (!t) return;
  for(i=0;i<t->n;i++) if (t->e[i].c) sys_free(t->e[i].c);
  sys_free(t->e); sys_free(t->slots); sys_free(t);
  (g->ground_pos_table)=NULL;
}

/* the candidates of the variable number v of the clause cl: the constants of the
   ordered list allowed at all its argument places, in the order of the list,
   into cand (at most max); returns their number, or -1: no restriction */
static int wr_ground_pos_cands(glb* g, gptr cl, int v, gint* cand, int max) {
  void* db=g->db;
  wr_gp_table* t=wr_ground_pos_table(g);
  int m, k, i, len, neg, restricted=0, nc=0, j, q, ok;
  gint a; gptr ap;
  wr_gp_entry* places[64]; int np=0;
  if (!t || !wg_rec_is_rule_clause(db,cl)) return -1;
  UNUSED(db); // the clause macros do not use it
  m=wg_count_clause_atoms(db,cl);
  for(k=0;k<m;k++) {
    a=wg_get_rule_clause_atom(db,cl,k);
    neg=(wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,cl,k)) ? 1 : 0);
    if (!isdatarec(a) || wr_equality_atom(g,a)) continue;
    ap=rotp(g,a); len=get_record_len(ap);
    for(i=RECORD_HEADER_GINTS+(g->unify_funpos)+1; i<RECORD_HEADER_GINTS+len; i++) {
      if (!isvar(ap[i]) || decode_var(ap[i])!=v) continue;
      { // the literals of the other sign at this place
        wr_gp_entry* x=wr_gp_get(t,ap[RECORD_HEADER_GINTS+(g->unify_funpos)],i,!neg,0);
        if (!x) {
          // a predicate not in the input (a new predicate of ground_split): no
          // restriction; a predicate of the input without literals of the other
          // sign at this place: no constant
          if (!wr_gp_get(t,ap[RECORD_HEADER_GINTS+(g->unify_funpos)],i,neg,0)) continue;
          if (np<64) places[np++]=NULL;
          restricted=1;
          continue;
        }
        if (x->open) continue;
        if (np<64) places[np++]=x;
        restricted=1;
      }
    }
  }
  if (!restricted) return -1;
  for(j=0;j<(g->ground_nconsts) && nc<max;j++) {
    gint c=(g->ground_consts)[j];
    ok=1;
    for(q=0;q<np && ok;q++) {
      int r, found=0;
      if (!places[q]) { ok=0; break; }
      for(r=0;r<places[q]->n;r++) if (places[q]->c[r]==c) { found=1; break; }
      if (!found) ok=0;
    }
    if (ok) cand[nc++]=c;
  }
  return nc;
}

/* ======== the key ground_split: non-ground splitting before grounding ========
   The algorithm of Tammet (2003, section 3): a clause C with three and more
   variables is split over the smallest set V of variables such that the
   literals fall into two parts C1, C2 whose other variables are disjoint:
   C1 | S(V) and ~S(V) | C2 with a new predicate S, each with fewer variables
   than C; the split is repeated on the two new clauses. Of several parts, C1 is
   the one with the fewest variables (Paradox's rule, the least connected
   part); a literal whose variables are all in V goes to C2. The definition of
   S is S(V) <=> ![W]: C2 (W: the other variables of C2): the clause
   ~S(V) | C2 follows from it, and C1 | S(V) from C and it. */

#define GROUND_SPLIT_MAXV 20  // a clause with more variables is not split
#define GROUND_SPLIT_MAXN 3   // the largest joining set tried
#define GROUND_SPLIT_MAXOUT 64

static int wr_ground_split_symcount=0;

static void wr_gs_litvars(glb* g, gint x, int* nums, int nv, unsigned long* mask) {
  gptr xp; int i, len, v;
  if (isvar(x)) {
    v=decode_var(x);
    for(i=0;i<nv;i++) if (nums[i]==v) { *mask|=(1UL<<i); return; }
    return;
  }
  if (!isdatarec(x)) return;
  xp=decode_record(g->db,x); len=get_record_len(xp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++) wr_gs_litvars(g,xp[i],nums,nv,mask);
}

static int wr_gs_bits(unsigned long m) { int n=0; while (m) { n+=(int)(m&1UL); m>>=1; } return n; }

/* a new clause of the literals of cl in sel (a bit per literal), with the extra
   literal extra (0: none) first; NULL on an error */
static gptr wr_gs_make(glb* g, gptr cl, unsigned long sel, gint extra, int extraneg) {
  void* db=g->db; int len=wg_count_clause_atoms(db,cl), n=wr_gs_bits(sel)+(extra ? 1 : 0), i, k=0;
  gptr rec=wr_create_rule_clause(g,n);
  UNUSED(db); // the clause macros do not use it
  if (!rec) return NULL;
  if (extra) {
    wr_set_rule_clause_atom_meta(g,rec,k,(extraneg ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,k,extra); k++;
  }
  for(i=0;i<len;i++) if (sel & (1UL<<i)) {
    wr_set_rule_clause_atom_meta(g,rec,k,wg_get_rule_clause_atom_meta(db,cl,i));
    wr_set_rule_clause_atom(g,rec,k,wg_get_rule_clause_atom(db,cl,i)); k++;
  }
  return rec;
}

/* splits cl as far as it goes; the pieces into out[*nout]. Returns 1 when cl
   was split, 0 when not, -1 on an error. */
static int wr_ground_split_clause(glb* g, gptr cl, gptr* out, int* nout) {
  void* db=g->db;
  int nums[GROUND_MAX_VARS], lits[GROUND_MAX_VARS], seen[GROUND_MAX_VARS];
  unsigned long lm[64], allv, vset, c1, comp[64], used;
  int nv=0, len, i, j, k, n, ncomp, best, comb[GROUND_SPLIT_MAXN+1];
  if (!wg_rec_is_rule_clause(db,cl)) return 0;
  len=wg_count_clause_atoms(db,cl);
  if (len<2 || len>63) return 0;
  for(i=0;i<len;i++) {
    gint a=wg_get_rule_clause_atom(db,cl,i);
    if (wr_answer_lit(g,a)) return 0;
    wr_gv_walk(g,a,nums,lits,&nv,seen,i);
  }
  if (nv<3 || nv>GROUND_SPLIT_MAXV) return 0;
  for(i=0;i<len;i++) { lm[i]=0; wr_gs_litvars(g,wg_get_rule_clause_atom(db,cl,i),nums,nv,&lm[i]); }
  allv=(nv==64 ? ~0UL : ((1UL<<nv)-1));
  for(n=0; n<=GROUND_SPLIT_MAXN && n<nv-1; n++) {
    for(i=0;i<n;i++) comb[i]=i;
    for(;;) {
      vset=0;
      for(i=0;i<n;i++) vset|=(1UL<<comb[i]);
      // the parts: literals joined when they share a variable outside V
      ncomp=0; used=0;
      for(i=0;i<len;i++) {
        unsigned long cv;
        if (!(lm[i] & ~vset) || (used & (1UL<<i))) continue;
        c1=(1UL<<i); cv=lm[i] & ~vset; used|=(1UL<<i);
        for(;;) {
          int grew=0;
          for(j=0;j<len;j++) if (!(used & (1UL<<j)) && (lm[j] & cv)) {
            c1|=(1UL<<j); cv|=(lm[j] & ~vset); used|=(1UL<<j); grew=1;
          }
          if (!grew) break;
        }
        comp[ncomp++]=c1;
      }
      if (ncomp>=2) {
        // C1: the part with the fewest variables; C2: all other literals
        unsigned long c2=0, v1=0;
        int bv=999;
        best=0;
        for(k=0;k<ncomp;k++) {
          unsigned long vk=0; int b;
          for(i=0;i<len;i++) if (comp[k] & (1UL<<i)) vk|=lm[i];
          b=wr_gs_bits(vk & ~vset);
          if (b<bv) { bv=b; best=k; v1=vk; }
        }
        c1=comp[best];
        for(i=0;i<len;i++) if (!(c1 & (1UL<<i))) c2|=(1UL<<i);
        UNUSED(v1); UNUSED(allv);
        {
          // the atom S(V) of a new predicate
          char sname[40]; gint sym, satom; gptr sp, a, b, c2cl; int si=0;
          int vn[GROUND_SPLIT_MAXN+1], vc=0, t;
          for(i=0;i<nv;i++) if (vset & (1UL<<i)) vn[vc++]=nums[i];
          for(i=0;i<vc;i++) for(j=i+1;j<vc;j++) if (vn[j]<vn[i]) { t=vn[i]; vn[i]=vn[j]; vn[j]=t; }
          snprintf(sname,39,"$gs%d",++wr_ground_split_symcount);
          sym=wg_encode_uri(db,sname,NULL);
          if (!sym) return -1;
          sp=wr_create_atom(g,vc+1);
          if (!sp) return -1;
          sp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
          wr_set_atom_subterm(g,sp,si++,sym);
          for(i=0;i<vc;i++) wr_set_atom_subterm(g,sp,si++,encode_var(vn[i]));
          satom=encode_record(db,sp);
          b=wr_gs_make(g,cl,c2,satom,1);          // ~S(V) | C2, the definition clause
          c2cl=wr_gs_make(g,cl,c2,0,0);           // C2 alone, for the print of the definition
          a=wr_gs_make(g,cl,c1,satom,0);          // S(V) | C1
          if (!a || !b || !c2cl) return -1;
          wr_set_history(g,c2cl,wr_get_history(g,cl));
          wr_set_history(g,b,wr_build_groundsplitdef_history(g,c2cl,cl));
          wr_set_history(g,a,wr_build_groundsplit_history(g,cl,b));
          (g->stat_ground_splits)++;
          if (wr_ground_split_clause(g,a,out,nout)==0 && *nout<GROUND_SPLIT_MAXOUT) out[(*nout)++]=a;
          if (wr_ground_split_clause(g,b,out,nout)==0 && *nout<GROUND_SPLIT_MAXOUT) out[(*nout)++]=b;
          return 1;
        }
      }
      // the next set V of n variables
      if (n==0) break;
      for(i=n-1;i>=0 && comb[i]==nv-n+i;i--);
      if (i<0) break;
      comb[i]++;
      for(j=i+1;j<n;j++) comb[j]=comb[j-1]+1;
    }
  }
  return 0;
}

/* the key ground_sat: the ground instances of a clause, with the counters of
   the ground clauses made by the kind of the clause */

static int wr_prop_has_var(glb* g, gint t);

/* 1 when a literal of the clause has a variable */
int wr_ground_clause_has_var(glb* g, gptr cl) {
  void* db=g->db; int k, n;
  if (!wg_rec_is_rule_clause(db,cl)) return wr_prop_has_var(g,encode_record(db,cl));
  n=wg_count_clause_atoms(db,cl);
  for(k=0;k<n;k++) if (wr_prop_has_var(g,wg_get_rule_clause_atom(db,cl,k))) return 1;
  return 0;
}

int wr_cl_create_propinst(glb* g, gptr cl) {
  int before=(g->stat_prop_inst_derived_cl), res;
  if ((g->ground_sat) && (g->ground_sat_exp) && !(g->ground_exp_grounding)) return 0; // the experiment mode: only after the search
  if ((g->ground_sat) && (g->ground_sat_input_only) && !(g->ground_sat_in_input)) return 0; // only the check of the input clauses grounds
  if ((g->ground_sat) && wr_ground_sat_input_pending(g)) return 0; // the check to come grounds the input clauses
  // ground_seed_ground_only: a clause with variables gets its instances from the
  // matching only, also at the loading of the search and in its steps
  // (ground_match 7 always starts from the ground clauses only)
  if ((g->ground_sat) && ((g->ground_seed_ground_only) || (g->ground_match)==7) && wr_ground_clause_has_var(g,cl)) return 0;
  res=wr_cl_create_propinst_all(g,cl);
  if (g->ground_sat) wr_ground_count_kind(g,cl,(g->stat_prop_inst_derived_cl)-before);
  return res;
}

/* the stages: the instances of stage s (the tuples whose largest
   index is s) of every source clause. Returns 2 when the grounding found a
   contradiction, -1 on an error, 1 when the stage made nothing (the list of
   constants or the cap ground_sat_clauses is used up), else 0. */

int wr_ground_add_stage(glb* g, int stage) {
  int i, res=0, before=(g->stat_prop_inst_derived_cl);
  if (stage>=(g->ground_nconsts)) return 1;
  if ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)) return 1;
  (g->ground_stage_now)=stage;
  for(i=0;i<(g->ground_nsources) && res!=2 && res>=0;i++) {
    if (wr_ground_past_deadline()) break;
    res=wr_cl_create_propinst(g,(gptr)((g->ground_sources)[i]));
    if ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)) break;
  }
  (g->ground_stage_now)=0;
  if (res==2 || res<0) return res;
  return ((g->stat_prop_inst_derived_cl)==before ? 1 : 0);
}


/* ======== the key ground_match: instances by matching against the ground atom set ========
   The clause form of the semi-naive grounding of the ASP grounders (gringo,
   DLV): in a round, a literal L of a source clause is matched against a
   ground atom made in the last round that occurs in the ground set with the
   other sign; the match binds variables of L. With the value 1 the variables
   that stay free take the list of constants; with 2 all literals but at most
   one must match an atom of the set (of any round) with the other sign; with
   3 all literals must match (hyper-linking, Lee and Plaisted 1992); with 4
   the trigger form of cvc5 (E-matching without congruence): the minimal
   compound terms of a clause that contain its variables are matched against
   the ground terms of the ground set (an atom other than an equality is a
   term too, of the sort Bool); a term with all variables of the clause
   is a single trigger, else a set of terms that together have them all is a
   multi-trigger (cvc5's default selection, Reasoner notes in the memo 13.2.4a).
   Every
   instance is an instance of a clause of the run, made by
   wr_cl_create_propinst1 with g->prop_subst, as the other instances. The
   instances of one clause in one round stop at the budget of its kind
   (ground_inst_budget, else ground_inst_cap). Equality atoms match in both
   orientations. */

static int wr_prop_has_var(glb* g, gint t);
static void wr_gr_reset(void);

typedef struct { gint sym; int pv; } wr_gm_entry;
static wr_gm_entry* wr_gm_all=NULL; static int wr_gm_nall=0;  // the atoms with a sign, by symbol
static wr_gm_entry* wr_gm_new=NULL; static int wr_gm_nnew=0;  // the atoms new in the last round, by symbol
static unsigned char* wr_gm_sign=NULL; static int wr_gm_signcap=0; // 1: positive in the set, 2: negative
static int wr_gm_atoms_done=1;        // the atoms 1 .. wr_gm_atoms_done-1 were new in an earlier round
static int wr_gm_clauses_done=CVEC_START; // the ground clauses whose signs are read
static gptr* wr_gm_src=NULL; static int* wr_gm_srckind=NULL; static int wr_gm_nsrc=0; // the source clauses
typedef struct { gint sym; gint t; } wr_gm_tentry;
static wr_gm_tentry* wr_gm_tall=NULL; static long wr_gm_ntall=0, wr_gm_captall=0; // value 4: the ground compound terms, by the top symbol
static unsigned char* wr_gm_tadded=NULL; static int wr_gm_taddedcap=0; // value 4: 1 for an atom whose terms are in wr_gm_tall
static wr_gm_tentry* wr_gm_tnew=NULL; static long wr_gm_ntnew=0, wr_gm_captnew=0; // value 4: those of the atoms new in the last round

static int wr_gm_cmp(const void* a, const void* b) {
  const wr_gm_entry* x=(const wr_gm_entry*)a; const wr_gm_entry* y=(const wr_gm_entry*)b;
  if (x->sym<y->sym) return -1;
  if (x->sym>y->sym) return 1;
  return (x->pv<y->pv) ? -1 : (x->pv>y->pv);
}

void wr_ground_match_reset(glb* g) {
  UNUSED(g);
  if (wr_gm_all) sys_free(wr_gm_all);
  if (wr_gm_new) sys_free(wr_gm_new);
  if (wr_gm_sign) sys_free(wr_gm_sign);
  if (wr_gm_src) sys_free(wr_gm_src);
  if (wr_gm_srckind) sys_free(wr_gm_srckind);
  wr_gm_all=NULL; wr_gm_new=NULL; wr_gm_sign=NULL; wr_gm_src=NULL; wr_gm_srckind=NULL;
  wr_gm_nall=0; wr_gm_nnew=0; wr_gm_signcap=0; wr_gm_nsrc=0;
  wr_gm_atoms_done=1; wr_gm_clauses_done=CVEC_START;
  if (wr_gm_tadded) sys_free(wr_gm_tadded);
  wr_gm_tadded=NULL; wr_gm_taddedcap=0;
  if (wr_gm_tall) sys_free(wr_gm_tall);
  if (wr_gm_tnew) sys_free(wr_gm_tnew);
  wr_gm_tall=NULL; wr_gm_tnew=NULL; wr_gm_ntall=0; wr_gm_ntnew=0; wr_gm_captall=0; wr_gm_captnew=0;
  wr_gr_reset();
}

static int wr_gm_tcmp(const void* a, const void* b) {
  const wr_gm_tentry* x=(const wr_gm_tentry*)a; const wr_gm_tentry* y=(const wr_gm_tentry*)b;
  if (x->sym<y->sym) return -1;
  if (x->sym>y->sym) return 1;
  return (x->t<y->t) ? -1 : (x->t>y->t);
}

static int wr_gm_tpush(wr_gm_tentry** arr, long* n, long* cap, gint sym, gint t) {
  if (*n>=*cap) {
    long nc=(*cap ? 2*(*cap) : 4096);
    wr_gm_tentry* na=(wr_gm_tentry*)sys_realloc(*arr,sizeof(wr_gm_tentry)*nc);
    if (!na) return -1;
    *arr=na; *cap=nc;
  }
  (*arr)[*n].sym=sym; (*arr)[*n].t=t; (*n)++;
  return 0;
}

/* value 4: the compound subterms of a ground term (an argument of an atom) */
static int wr_gm_tcollect(glb* g, gint t, int isnew) {
  gptr tp; int i, len;
  UNUSED(isnew);
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  // the terms of an atom new to the table: into wr_gm_tnew, merged into wr_gm_tall after the sort;
  // the deadline is read every 4096 terms (an atom can have very many subterms)
  if (wr_gm_tpush(&wr_gm_tnew,&wr_gm_ntnew,&wr_gm_captnew,tp[RECORD_HEADER_GINTS+(g->unify_funpos)],t)<0) return -1;
  if ((wr_gm_ntnew&4095)==4095 && wr_ground_past_deadline()) return -2;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) {
    int r=wr_gm_tcollect(g,tp[i],isnew);
    if (r<0) return r;
  }
  return 0;
}

/* the source clauses in the order of the kinds: the input clauses by role
   (question, assumption, other), then the given clauses, then the kept ones;
   a given or kept input clause is taken once */
static int wr_gm_make_sources(glb* g) {
  void* db=g->db; gint cell; gcell* cellptr; cvec v; int cap=1024, pass, i, n=0;
  wr_gm_src=(gptr*)sys_malloc(sizeof(gptr)*cap); wr_gm_srckind=(int*)sys_malloc(sizeof(int)*cap);
  if (!wr_gm_src || !wr_gm_srckind) return -1;
  for(pass=0; pass<5; pass++) {
    if (pass<3) {
      long ci=0;
      for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr,ci++) {
        gptr cl;
        cellptr=(gcell*)offsettoptr(db,cell);
        if (!(cellptr->car)) continue;
        cl=wr_ground_input_clause(g,offsettoptr(db,cellptr->car),ci); // ground_eq_res: the copy
        if (wr_ground_input_kind(g,cl)!=pass) continue;
        if (n>=cap) { cap*=2; wr_gm_src=(gptr*)sys_realloc(wr_gm_src,sizeof(gptr)*cap); wr_gm_srckind=(int*)sys_realloc(wr_gm_srckind,sizeof(int)*cap); if (!wr_gm_src || !wr_gm_srckind) return -1; }
        wr_gm_src[n]=cl; wr_gm_srckind[n]=pass; n++;
      }
      if (g->ground_check_reverse) {
        // the test key ground_check_reverse: the sources of this pass from the end of the clause list
        int a, b; for(b=n-1, a=b; a>0 && wr_gm_srckind[a-1]==pass; a--);
        for(; a<b; a++, b--) { gptr t=wr_gm_src[a]; wr_gm_src[a]=wr_gm_src[b]; wr_gm_src[b]=t; }
      }
    } else {
      gint vec=(pass==3 ? (g->clactive) : (g->clqueue));
      if (!vec) continue;
      v=rotp(g,vec);
      (g->ground_kind)=(pass==3 ? GROUND_KIND_ACTIVE : GROUND_KIND_PASSIVE);
      for(i=CVEC_START;i<CVEC_NEXT(v);i++) {
        gptr cl=(gptr)(v[i]);
        if (wr_ground_budget_kind(g,cl)<GROUND_BUDGET_ACTIVE) continue; // an input clause: taken above
        if (n>=cap) { cap*=2; wr_gm_src=(gptr*)sys_realloc(wr_gm_src,sizeof(gptr)*cap); wr_gm_srckind=(int*)sys_realloc(wr_gm_srckind,sizeof(int)*cap); if (!wr_gm_src || !wr_gm_srckind) { (g->ground_kind)=-1; return -1; } }
        wr_gm_src[n]=cl; wr_gm_srckind[n]=pass; n++;
      }
      (g->ground_kind)=-1;
    }
  }
  wr_gm_nsrc=n;
  return n;
}

/* the predicate symbol of an atom (a record), or 0 */
static gint wr_gm_sym(glb* g, gint atom) {
  if (!isdatarec(atom)) return 0;
  return ((gptr)decode_record(g->db,atom))[RECORD_HEADER_GINTS+(g->unify_funpos)];
}

/* the signs of the ground clauses made since the last call, and the two
   indexes: all atoms with a sign, and those new since the last round */
static int wr_gm_update(glb* g) {
  void* db=g->db; cvec clauses=rotp(g,g->prop_clauses), gr=rotp(g,g->prop_groundings);
  int i, k, n, top=(int)(g->prop_counter), cnt;
  UNUSED(db);
  if (top+1>wr_gm_signcap) {
    int nc=2*top+1024;
    unsigned char* ns=(unsigned char*)sys_realloc(wr_gm_sign,nc);
    if (!ns) return -1;
    for(i=wr_gm_signcap;i<nc;i++) ns[i]=0;
    wr_gm_sign=ns; wr_gm_signcap=nc;
  }
  for(i=wr_gm_clauses_done;i<CVEC_NEXT(clauses);i++) {
    gptr rec=rotp(g,clauses[i]);
    n=wg_count_prop_clause_atoms(db,rec);
    for(k=0;k<n;k++) {
      gint l=wg_get_prop_clause_atom(db,rec,k);
      if (l>0 && l<top) wr_gm_sign[l]|=1; else if (l<0 && -l<top) wr_gm_sign[-l]|=2;
    }
  }
  wr_gm_clauses_done=CVEC_NEXT(clauses);
  // the index of all atoms with a sign; an atom with a variable (from a clause
  // grounded with g->prop_constant) is left out
  if (wr_gm_all) sys_free(wr_gm_all);
  if (wr_gm_new) sys_free(wr_gm_new);
  wr_gm_all=(wr_gm_entry*)sys_malloc(sizeof(wr_gm_entry)*(top+1));
  wr_gm_new=(wr_gm_entry*)sys_malloc(sizeof(wr_gm_entry)*(top+1));
  if (!wr_gm_all || !wr_gm_new) return -1;
  wr_gm_nall=0; wr_gm_nnew=0;
  for(i=1;i<top;i++) {
    gint a;
    if (!wr_gm_sign[i]) continue;
    if (2*i>=(int)(gr[0])) break;
    a=gr[2*i];
    if (!isdatarec(a) || wr_prop_has_var(g,a)) continue;
    wr_gm_all[wr_gm_nall].sym=wr_gm_sym(g,a); wr_gm_all[wr_gm_nall].pv=i; wr_gm_nall++;
    if (i>=wr_gm_atoms_done) { wr_gm_new[wr_gm_nnew].sym=wr_gm_sym(g,a); wr_gm_new[wr_gm_nnew].pv=i; wr_gm_nnew++; }
  }
  if (wr_ground_past_deadline()) return 0; // the deadline of the step: no round
  qsort(wr_gm_all,wr_gm_nall,sizeof(wr_gm_entry),wr_gm_cmp);
  qsort(wr_gm_new,wr_gm_nnew,sizeof(wr_gm_entry),wr_gm_cmp);
  if ((g->ground_match)==4 || ((g->ground_match)>=5 && !wr_ground_cc_ready())) {
    // (value 5 with a complete closure matches through the closure's own index of
    // terms, so the table is made only for value 4 or when the closure is not
    // complete; an atom not collected is collected when the table is needed)
    // the ground compound terms of the atoms, kept between the rounds: the terms
    // of the atoms not yet in the table (new, or with a sign only now) are
    // collected into wr_gm_tnew, sorted, and merged into the sorted wr_gm_tall
    long e, a, b, k2;
    wr_gm_tentry* merged;
    if (top+1>wr_gm_taddedcap) {
      int nc=2*top+1024; unsigned char* na=(unsigned char*)sys_realloc(wr_gm_tadded,nc);
      if (!na) return -1;
      for(i=wr_gm_taddedcap;i<nc;i++) na[i]=0;
      wr_gm_tadded=na; wr_gm_taddedcap=nc;
    }
    wr_gm_ntnew=0;
    for(e=0;e<wr_gm_nall;e++) {
      int pv=wr_gm_all[e].pv; gint at; gptr ap; int al, ai;
      if ((e&15)==15 && wr_ground_past_deadline()) return 0; // the deadline of the step
      if (wr_gm_tadded[pv]) continue;
      wr_gm_tadded[pv]=1;
      at=gr[2*pv]; ap=decode_record(g->db,at); al=get_record_len(ap);
      // an atom other than an equality is a term too (of the sort Bool, as in cvc5)
      if (!wr_equality_atom(g,at) && wr_gm_tpush(&wr_gm_tnew,&wr_gm_ntnew,&wr_gm_captnew,wr_gm_all[e].sym,at)<0) return -1;
      for(ai=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; ai<RECORD_HEADER_GINTS+al; ai++) {
        int r=wr_gm_tcollect(g,ap[ai],1);
        if (r==-2) return 0; // the deadline: no round
        if (r<0) return -1;
      }
    }
    if (wr_ground_past_deadline()) return 0;
    qsort(wr_gm_tnew,wr_gm_ntnew,sizeof(wr_gm_tentry),wr_gm_tcmp);
    if (wr_gm_ntnew>0) {
      merged=(wr_gm_tentry*)sys_malloc(sizeof(wr_gm_tentry)*(wr_gm_ntall+wr_gm_ntnew+1));
      if (!merged) return -1;
      a=0; b=0; k2=0;
      while (a<wr_gm_ntall || b<wr_gm_ntnew) {
        if (b>=wr_gm_ntnew || (a<wr_gm_ntall && wr_gm_tcmp(&wr_gm_tall[a],&wr_gm_tnew[b])<=0)) merged[k2++]=wr_gm_tall[a++];
        else merged[k2++]=wr_gm_tnew[b++];
      }
      if (wr_gm_tall) sys_free(wr_gm_tall);
      wr_gm_tall=merged; wr_gm_ntall=k2; wr_gm_captall=wr_gm_ntall+wr_gm_ntnew+1;
    }
  }
  cnt=wr_gm_nnew;
  wr_gm_atoms_done=top;
  return cnt;
}

/* the first entry with the symbol sym, or n */
static int wr_gm_first(wr_gm_entry* e, int n, gint sym) {
  int lo=0, hi=n;
  while (lo<hi) { int m=(lo+hi)/2; if (e[m].sym<sym) lo=m+1; else hi=m; }
  return lo;
}

/* match the literal atom (pattern) against the ground atom a: 1 when it
   matches, the bindings on g->varstack; on 0 the bindings are cleared */
static int wr_gm_match(glb* g, gint atom, gint a) {
  int mark=(int)((g->varstack)[1]);
  if (wr_match_term(g,atom,a,1)) return 1;
  wr_clear_varstack_topslice(g,g->varstack,mark);
  if (wr_equality_atom(g,atom) && wr_equality_atom(g,a)) {
    gptr p=decode_record(g->db,atom), q=decode_record(g->db,a);
    if (wr_match_term(g,p[RECORD_HEADER_GINTS+(g->unify_funarg1pos)],q[RECORD_HEADER_GINTS+(g->unify_funarg2pos)],1) &&
        wr_match_term(g,p[RECORD_HEADER_GINTS+(g->unify_funarg2pos)],q[RECORD_HEADER_GINTS+(g->unify_funarg1pos)],1))
      return 1;
    wr_clear_varstack_topslice(g,g->varstack,mark);
  }
  return 0;
}

/* the state of the grounding of one clause in a round */
typedef struct {
  gptr cl; int len; gint* atoms; int* neg; int* hasvar; // len entries (the buffers of wr_gm_state_bufs)
  int nv; int nums[GROUND_MAX_VARS]; int budget; int count; int mode; int res;
  long attempts; long maxatt; // ground_match_new_only: the instances tried, and their bound
} wr_gm_state;

static long wr_gm_tuples=0;

/* the instance under the bindings: the free variables take the tuples of the
   list of constants (in the order of the largest index) within the budget */
static void wr_gm_emit(glb* g, wr_gm_state* s) {
  gint subst[GROUND_MAX_VARS]; int free[GROUND_MAX_VARS], idx[GROUND_MAX_VARS], nf=0, i, stage, m, maxlim;
  gptr savesubst=(g->prop_subst); int savelen=(g->prop_subst_len); gint saveterm=(g->prop_subst_term); int* savevars=(g->prop_subst_vars);
  for(i=0;i<s->nv;i++) {
    gint val=(g->varbanks)[s->nums[i]];
    if (val==UNASSIGNED) { free[nf++]=i; subst[i]=(g->ground_consts)[0]; }
    else subst[i]=val;
  }
  (g->prop_subst)=subst; (g->prop_subst_len)=s->nv; (g->prop_subst_vars)=s->nums;
  maxlim=(nf ? (g->ground_nconsts) : 1);
  for(stage=0; stage<maxlim && s->count<s->budget && s->res!=2 && s->res>=0; stage++) {
    // the tuples whose largest index is the stage, each made once (as in the
    // grounder: the first position p with the index s, before it 0..s-1,
    // after it 0..s); without free variables one instance
    int p, np=(nf ? nf : 1), stop=0;
    for(p=0;p<np && !stop;p++) {
      if (nf && p>0 && stage==0) break;
      for(i=0;i<nf;i++) idx[i]=(i==p ? stage : 0);
      for(;;) {
        for(i=0;i<nf;i++) subst[free[i]]=(g->ground_consts)[idx[i]];
        (g->prop_subst_term)=wr_ground_subst_term(g,s->nums,s->nv);
        { long before=(g->stat_prop_inst_derived_cl);
          m=wr_cl_create_propinst1(g,s->cl);
          (g->stat_ground_match_made)++;
          // ground_match_new_only: the budget counts the instances added to the
          // set (not a repeat, a true or a tautological instance), and the
          // instances tried have their own bound
          if (!(g->ground_match_new_only) || (g->stat_prop_inst_derived_cl)>before) (s->count)++;
          if ((g->ground_match_new_only) && ++(s->attempts)>=(s->maxatt)) s->count=s->budget;
        }
        if (m==2 || m<0) { s->res=m; stop=1; break; }
        if (s->count>=s->budget) { stop=1; break; }
        if (wr_ground_past_deadline()) { stop=1; break; } // an instance of deep terms can take long
        for(i=nf-1;i>=0;i--) {
          if (i==p) continue;
          idx[i]++;
          if (idx[i]<(i<p ? stage : stage+1)) break;
          idx[i]=0;
        }
        if (i<0) break;
      }
    }
    if (!nf) break;
  }
  (g->prop_subst)=savesubst; (g->prop_subst_len)=savelen; (g->prop_subst_term)=saveterm; (g->prop_subst_vars)=savevars;
}

/* the literals from position j on, with the literal k matched against a new
   atom already; unmatched: the literals left without a match so far */
static void wr_gm_join(glb* g, wr_gm_state* s, int j, int k, int unmatched) {
  int e, mark;
  if (s->count>=s->budget || s->res==2 || s->res<0) return;
  if (((++wr_gm_tuples)&1023)==0 && wr_ground_past_deadline()) return;
  if (j==s->len) { wr_gm_emit(g,s); return; }
  if (j==k) { wr_gm_join(g,s,j+1,k,unmatched); return; }
  if (s->mode==1) { wr_gm_join(g,s,s->len,k,unmatched); return; } // one literal is enough
  mark=(int)((g->varstack)[1]);
  {
    gint sym=wr_gm_sym(g,s->atoms[j]);
    int want=(s->neg[j] ? 1 : 2), found=0;
    for(e=wr_gm_first(wr_gm_all,wr_gm_nall,sym); e<wr_gm_nall && wr_gm_all[e].sym==sym; e++) {
      int pv=wr_gm_all[e].pv;
      if (!(wr_gm_sign[pv]&want)) continue;
      if (!wr_gm_match(g,s->atoms[j],(rotp(g,g->prop_groundings))[2*pv])) continue;
      found=1;
      wr_gm_join(g,s,j+1,k,unmatched);
      wr_clear_varstack_topslice(g,g->varstack,mark);
      if (s->count>=s->budget || s->res==2 || s->res<0 || wr_ground_deadline_hit) return;
    }
    UNUSED(found);
  }
  // with the value 2 one literal may stay without a match
  if (s->mode==2 && unmatched==0) wr_gm_join(g,s,j+1,k,1);
}

/* ---- value 4: triggers ---- */

#define GM_MAXTRIG 32

static long wr_gm_tfirst(wr_gm_tentry* e, long n, gint sym) {
  long lo=0, hi=n;
  while (lo<hi) { long m=(lo+hi)/2; if (e[m].sym<sym) lo=m+1; else hi=m; }
  return lo;
}

// the set of the clause variables (by their index in s->nums) of a term, as bits
static unsigned long wr_gm_tvars(glb* g, gint t, wr_gm_state* s) {
  gptr tp; int i, len; unsigned long m=0;
  if (isvar(t)) {
    for(i=0;i<s->nv && i<64;i++) if (s->nums[i]==decode_var(t)) return (1UL<<i);
    return 0;
  }
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) m|=wr_gm_tvars(g,tp[i],s);
  return m;
}

/* 1 when the term is or contains a term with a Skolem function ($sk...) */
static int wr_gm_has_skolem(glb* g, gint t) {
  gptr tp; gint f; int i, len;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  f=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
  if (!isdatarec(f) && wg_get_encoded_type(g->db,f)==WG_URITYPE) {
    char* nm=wg_decode_uri(g->db,f);
    if (nm && !strncmp(nm,"$sk",3)) return 1;
  }
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) if (wr_gm_has_skolem(g,tp[i])) return 1;
  return 0;
}

/* the key ground_trig_noskolem: the candidates leave out the terms with a
   Skolem function (value 1), or the terms with a symbol of which no ground term
   or atom is in the table now (value 2, decided in each round: a symbol that an
   instance gives a ground term is allowed again). Such a term has no ground
   instance before an instance of the clause makes one, so as a trigger it
   blocks the clause; cvc5 has no Skolem term (its nested quantifier stays a
   literal), and with --multi-trigger-when-single it adds a multi-trigger of
   the other terms */
static long wr_gm_tfirst(wr_gm_tentry* e, long n, gint sym);
static int wr_gm_nosk=0, wr_gm_modcc=0;

/* 1 when the term is or contains a term with a symbol that has no ground term
   or atom in the table: the closure's (value 5 with ready classes) or the
   table of the matching */
static int wr_gm_has_unground(glb* g, gint t) {
  gptr tp; gint f; int i, len;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  f=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
  if (wr_gm_modcc) { if (wr_ground_cc_has_sym(f)==0) return 1; }
  else { long e=wr_gm_tfirst(wr_gm_tall,wr_gm_ntall,f); if (!(e<wr_gm_ntall && wr_gm_tall[e].sym==f)) return 1; }
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) if (wr_gm_has_unground(g,tp[i])) return 1;
  return 0;
}

/* the candidates: the compound terms with variables (not the atoms); a term
   is left out when one of its subterms has the same variables (cvc5's min) */
static void wr_gm_tcands(glb* g, gint t, wr_gm_state* s, gint* cands, unsigned long* cmask, int* nc) {
  gptr tp; int i, len, sub=0; unsigned long m;
  if (!isdatarec(t)) return;
  if (wr_gm_nosk==1 && wr_gm_has_skolem(g,t)) return; // its subterms with a Skolem term too
  if (wr_gm_nosk==2 && wr_gm_has_unground(g,t)) return;
  m=wr_gm_tvars(g,t,s);
  if (!m) return;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++)
    if (isdatarec(tp[i]) && wr_gm_tvars(g,tp[i],s)==m) sub=1;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) wr_gm_tcands(g,tp[i],s,cands,cmask,nc);
  if (!sub && *nc<GM_MAXTRIG) { cands[*nc]=t; cmask[*nc]=m; (*nc)++; }
}

// the match of the trigger terms from position j on (the term k matched a new term)
static void wr_gm_tjoin(glb* g, wr_gm_state* s, gint* trig, int ntrig, int j, int k) {
  long e; int mark;
  if (s->count>=s->budget || s->res==2 || s->res<0) return;
  if (((++wr_gm_tuples)&1023)==0 && wr_ground_past_deadline()) return;
  if (j==ntrig) { wr_gm_emit(g,s); return; }
  if (j==k) { wr_gm_tjoin(g,s,trig,ntrig,j+1,k); return; }
  mark=(int)((g->varstack)[1]);
  {
    gint sym=((gptr)decode_record(g->db,trig[j]))[RECORD_HEADER_GINTS+(g->unify_funpos)];
    for(e=wr_gm_tfirst(wr_gm_tall,wr_gm_ntall,sym); e<wr_gm_ntall && wr_gm_tall[e].sym==sym; e++) {
      if (!wr_match_term(g,trig[j],wr_gm_tall[e].t,1)) { wr_clear_varstack_topslice(g,g->varstack,mark); continue; }
      wr_gm_tjoin(g,s,trig,ntrig,j+1,k);
      wr_clear_varstack_topslice(g,g->varstack,mark);
      if (s->count>=s->budget || s->res==2 || s->res<0 || wr_ground_deadline_hit) return;
    }
  }
}

/* value 5: one match modulo the classes of the closure (emit 1), or the
   question whether to stop (emit 0) */
static int wr_gm_cc_cb(glb* g, void* ctx, int emit) {
  wr_gm_state* s=(wr_gm_state*)ctx;
  if (emit) { (g->stat_ground_match_matches)++; wr_gm_emit(g,s); if (wr_ground_past_deadline()) return 1; }
  else if (wr_ground_past_deadline()) return 1;
  return (s->count>=s->budget || s->res==2 || s->res<0 || wr_ground_deadline_hit) ? 1 : 0;
}

/* the triggers of a clause and their matches with at least one new term
   (value 4); with the value 5 all matches modulo the classes of the closure of
   the last model (Reasoner/groundsat.c), or as 4 when no closure is complete */
static void wr_gm_triggers(glb* g, wr_gm_state* s) {
  gint cands[GM_MAXTRIG], trig[GM_MAXTRIG]; unsigned long cmask[GM_MAXTRIG], all, have;
  int nc=0, k, i, ntrig, single=0, modcc=((g->ground_match)>=5 && wr_ground_cc_ready());
  all=(s->nv>=64 ? ~0UL : ((1UL<<s->nv)-1));
  wr_gm_modcc=modcc;
  // with ground_trig_noskolem first without the Skolem terms (or the terms of
  // symbols without a ground term); when these leave a variable uncovered, all
  // terms as before
  for(wr_gm_nosk=(g->ground_trig_noskolem); ; wr_gm_nosk=0) {
    unsigned long cover=0;
    nc=0;
    for(k=0;k<s->len;k++) {
      gptr ap; int al, ai;
      if (!isdatarec(s->atoms[k])) continue;
      if (!wr_equality_atom(g,s->atoms[k])) { wr_gm_tcands(g,s->atoms[k],s,cands,cmask,&nc); continue; } // the atom and its subterms
      ap=decode_record(g->db,s->atoms[k]); al=get_record_len(ap);
      for(ai=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; ai<RECORD_HEADER_GINTS+al; ai++) wr_gm_tcands(g,ap[ai],s,cands,cmask,&nc);
    }
    for(i=0;i<nc;i++) cover|=cmask[i];
    if (!wr_gm_nosk || cover==all) break;
  }
  wr_gm_nosk=0;
  for(i=0;i<nc;i++) if (cmask[i]==all) single=1;
  if (single) {
    // each single trigger alone
    for(i=0;i<nc && s->count<s->budget && s->res!=2 && s->res>=0;i++) {
      gint sym; long e;
      if (cmask[i]!=all) continue;
      if (modcc) { if (wr_ground_cc_ematch(g,&cands[i],1,s->nums,s->nv,wr_gm_cc_cb,s)>=0) continue; }
      sym=((gptr)decode_record(g->db,cands[i]))[RECORD_HEADER_GINTS+(g->unify_funpos)];
      for(e=wr_gm_tfirst(wr_gm_tnew,wr_gm_ntnew,sym); e<wr_gm_ntnew && wr_gm_tnew[e].sym==sym; e++) {
        int mark=(int)((g->varstack)[1]);
        if (wr_match_term(g,cands[i],wr_gm_tnew[e].t,1)) { (g->stat_ground_match_matches)++; wr_gm_emit(g,s); }
        wr_clear_varstack_topslice(g,g->varstack,mark);
        if (s->count>=s->budget || s->res==2 || s->res<0 || wr_ground_deadline_hit) break;
      }
    }
    if (!(g->ground_trig_multi)) return;
    // ground_trig_multi: also the multi-trigger of the other terms (as cvc5's
    // --multi-trigger-when-single); it shares the budget of the clause
    if (s->count>=s->budget || s->res==2 || s->res<0 || wr_ground_deadline_hit) return;
    for(i=0,k=0;i<nc;i++) if (cmask[i]!=all) { cands[k]=cands[i]; cmask[k]=cmask[i]; k++; }
    nc=k;
  }
  // a multi-trigger: the candidates in order while they add a variable; with
  // ground_trig_order the candidate with the most new variables first (the
  // first of equals), so that the order of the literals does not decide
  ntrig=0; have=0;
  if (g->ground_trig_order) {
    while (have!=all && ntrig<GM_MAXTRIG) {
      int best=-1, bn=0, c;
      for(i=0;i<nc;i++) { c=__builtin_popcountl(cmask[i]&~have); if (c>bn) { bn=c; best=i; } }
      if (best<0) break;
      trig[ntrig++]=cands[best]; have|=cmask[best];
    }
  } else {
    for(i=0;i<nc && have!=all;i++) if ((cmask[i]&~have)!=0) { trig[ntrig++]=cands[i]; have|=cmask[i]; }
  }
  if (have!=all) {
    // some variable is in no compound term: no trigger (as cvc5); with
    // ground_trig_free the terms found are the trigger and the variables they
    // leave free take the constants of the list (wr_gm_emit), within the budget
    // of the clause; with no term at all the clause gets those instances alone
    if (!(g->ground_trig_free)) return;
    if (ntrig==0) { wr_gm_emit(g,s); return; }
  }
  if (modcc && wr_ground_cc_ematch(g,trig,ntrig,s->nums,s->nv,wr_gm_cc_cb,s)>=0) return;
  for(k=0;k<ntrig && s->count<s->budget && s->res!=2 && s->res>=0;k++) {
    gint sym=((gptr)decode_record(g->db,trig[k]))[RECORD_HEADER_GINTS+(g->unify_funpos)]; long e;
    for(e=wr_gm_tfirst(wr_gm_tnew,wr_gm_ntnew,sym); e<wr_gm_ntnew && wr_gm_tnew[e].sym==sym; e++) {
      int mark=(int)((g->varstack)[1]);
      if (wr_match_term(g,trig[k],wr_gm_tnew[e].t,1)) { (g->stat_ground_match_matches)++; wr_gm_tjoin(g,s,trig,ntrig,0,k); }
      wr_clear_varstack_topslice(g,g->varstack,mark);
      if (s->count>=s->budget || s->res==2 || s->res<0 || wr_ground_deadline_hit) break;
    }
  }
}

/* the buffers of the literals of the clause being matched, for clauses of up
   to ground_sat_max_len literals */
static gint* wr_gm_atbuf=NULL; static int* wr_gm_negbuf=NULL; static int* wr_gm_hvbuf=NULL; static int wr_gm_bufcap=0;
static int wr_gm_state_bufs(glb* g, wr_gm_state* s) {
  int need=(g->ground_sat_max_len)+1;
  if (need>wr_gm_bufcap) {
    gint* a=(gint*)sys_realloc(wr_gm_atbuf,sizeof(gint)*need);
    int* n; int* h;
    if (!a) return -1;
    wr_gm_atbuf=a;
    n=(int*)sys_realloc(wr_gm_negbuf,sizeof(int)*need);
    if (!n) return -1;
    wr_gm_negbuf=n;
    h=(int*)sys_realloc(wr_gm_hvbuf,sizeof(int)*need);
    if (!h) return -1;
    wr_gm_hvbuf=h; wr_gm_bufcap=need;
  }
  s->atoms=wr_gm_atbuf; s->neg=wr_gm_negbuf; s->hasvar=wr_gm_hvbuf;
  return 0;
}

/* one round. Returns 2 when the grounding found a contradiction, -1 on an
   error, 1 when no new atom was there to match, else 0 */
static int wr_gr_round(glb* g, wr_gm_state* s, int round);

int wr_ground_match_round(glb* g, int round) {
  void* db=g->db; int nnew, c, k, e, i, made0=(g->stat_ground_match_made);
  wr_gm_state s;
  if (wr_gm_state_bufs(g,&s)<0) return -1;
  if (!(g->ground_consts)) wr_ground_make_consts(g);
  if ((g->ground_match)==7) {
    if (!wr_gm_src && wr_gm_make_sources(g)<0) return -1;
    return wr_gr_round(g,&s,round);
  }
  if ((g->ground_nconsts)<1) return 1;
  if (!wr_gm_src && wr_gm_make_sources(g)<0) return -1;
  nnew=wr_gm_update(g);
  if (nnew<0) return -1;
  if (nnew==0) return 1;
  (g->stat_ground_match_rounds)++;
  for(c=0;c<wr_gm_nsrc;c++) {
    gptr cl=wr_gm_src[c]; int seen[GROUND_MAX_VARS], lits[GROUND_MAX_VARS];
    if (wr_ground_past_deadline()) break;
    if ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)) break;
    s.cl=cl; s.mode=(g->ground_match); s.res=0; s.count=0; s.nv=0; s.attempts=0;
    s.budget=((g->ground_inst_budget_on) ? (g->ground_inst_budget)[wr_gm_srckind[c]] : (g->ground_inst_cap));
    if (s.budget<=0) continue;
    s.maxatt=((g->ground_match_steps)>0 ? (long)(g->ground_match_steps) : 16L*(long)(s.budget));
    s.len=(wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1);
    if (s.len>(g->ground_sat_max_len)) continue;
    for(k=0;k<s.len;k++) {
      int before=s.nv;
      if (wg_rec_is_rule_clause(db,cl)) {
        s.atoms[k]=wg_get_rule_clause_atom(db,cl,k);
        s.neg[k]=wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,cl,k)) ? 1 : 0;
      } else { s.atoms[k]=encode_record(db,cl); s.neg[k]=0; }
      wr_gv_walk(g,s.atoms[k],s.nums,lits,&(s.nv),seen,k);
      s.hasvar[k]=(s.nv>before || wr_prop_has_var(g,s.atoms[k]));
    }
    if (s.nv==0 || s.nv>=GROUND_MAX_VARS) continue; // a ground clause is in the set already
    if (wr_gm_srckind[c]>=GROUND_BUDGET_ACTIVE) (g->ground_kind)=(wr_gm_srckind[c]==GROUND_BUDGET_ACTIVE ? GROUND_KIND_ACTIVE : GROUND_KIND_PASSIVE);
    if ((g->ground_match)>=4) {
      int before=(g->stat_prop_inst_derived_cl);
      wr_gm_triggers(g,&s);
      wr_ground_count_kind(g,cl,(g->stat_prop_inst_derived_cl)-before);
    } else {
      int before=(g->stat_prop_inst_derived_cl);
      for(k=0;k<s.len && s.count<s.budget && s.res!=2 && s.res>=0;k++) {
        gint sym; int want;
        if (!s.hasvar[k]) continue;
        sym=wr_gm_sym(g,s.atoms[k]); want=(s.neg[k] ? 1 : 2);
        for(e=wr_gm_first(wr_gm_new,wr_gm_nnew,sym); e<wr_gm_nnew && wr_gm_new[e].sym==sym; e++) {
          int pv=wr_gm_new[e].pv, mark=(int)((g->varstack)[1]);
          if (!(wr_gm_sign[pv]&want)) continue;
          if (!wr_gm_match(g,s.atoms[k],(rotp(g,g->prop_groundings))[2*pv])) continue;
          (g->stat_ground_match_matches)++;
          wr_gm_join(g,&s,0,k,0);
          wr_clear_varstack_topslice(g,g->varstack,mark);
          if (s.count>=s.budget || s.res==2 || s.res<0 || wr_ground_deadline_hit) break;
        }
      }
      wr_ground_count_kind(g,cl,(g->stat_prop_inst_derived_cl)-before);
    }
    (g->ground_kind)=-1;
    if (s.res==2) return 2;
    if (s.res<0) return -1;
    if (wr_ground_deadline_hit) break;
  }
  if ((g->print_flag) && (g->print_level_flag)>15) // above the default level of -tptp
    wr_printf("%% ground_match round %d: %d new atoms, %d instances\n",round,nnew,(g->stat_ground_match_made)-made0);
  UNUSED(i);
  return 0;
}

/* ---- value 7: grounding over the reachable atoms ----

   A clause is a rule: its negative literals are the conditions, its positive
   literals the conclusions. An atom is reachable when it has a positive sign
   in the ground set: the ground clauses of the input (the start), and every
   instance made. A round matches the negative literals of every source clause
   against the reachable atoms, with at least one of them matched against an
   atom whose positive sign is new since the round before (the semi-naive
   rule); the next literal to match is the one with the most bound arguments,
   and its candidates come from an index by predicate, argument place and
   constant (the gint of the constant). A variable in no negative literal takes
   every constant of the list, unless the tuples of such variables are more
   than GROUND_REACH_FREE_CAP (then the match gives no instance and is
   counted). A clause without a negative literal gets all its tuples in the
   first round. A negative equation also matches c = c for every constant.
   There is no limit per clause; the cap ground_sat_clauses and the deadline
   stop the rounds. The rounds end when no atom gets a positive sign. An
   instance that is not made has a condition whose atom is not reachable;
   with every such atom false, it is true, so without equality, with no clause
   left out, no capped match and the rounds ended, the set made is satisfiable
   exactly when the full grounding is (the reachable atoms do not follow the
   equations). With a function symbol of arity 1 or
   more in a source clause the value does nothing. */

#define GROUND_REACH_FREE_CAP 2000

typedef struct { gint sym; gint val; int pos; int pv; } wr_gr_aentry;
static unsigned char* wr_gr_seen=NULL; static int wr_gr_seencap=0; // 1: the atom had a positive sign in an earlier round
static wr_gm_entry* wr_gr_all=NULL; static int wr_gr_nall=0;   // the reachable atoms, by symbol
static wr_gm_entry* wr_gr_new=NULL; static int wr_gr_nnew=0;   // the atoms whose positive sign is new, by symbol
static wr_gr_aentry* wr_gr_arg=NULL; static long wr_gr_narg=0, wr_gr_argcap=0; // the reachable atoms by symbol, argument place and constant
static int* wr_gr_rem=NULL; static int wr_gr_remcap=0;          // the negative literals of a clause still to match
static int wr_gr_fun=-1;                                         // 1: a source clause has a function symbol
static gint* wr_gr_terms=NULL; static long wr_gr_nterms=0, wr_gr_termscap=0; // ground_reach_depth: the ground compound terms of the reachable atoms
static glb* wr_gr_g=NULL;                                        // the glb of the structural compare in qsort

static void wr_gr_reset(void) {
  if (wr_gr_seen) sys_free(wr_gr_seen);
  if (wr_gr_all) sys_free(wr_gr_all);
  if (wr_gr_new) sys_free(wr_gr_new);
  if (wr_gr_arg) sys_free(wr_gr_arg);
  if (wr_gr_rem) sys_free(wr_gr_rem);
  wr_gr_seen=NULL; wr_gr_all=NULL; wr_gr_new=NULL; wr_gr_arg=NULL; wr_gr_rem=NULL;
  wr_gr_seencap=0; wr_gr_nall=0; wr_gr_nnew=0; wr_gr_narg=0; wr_gr_argcap=0; wr_gr_remcap=0;
  wr_gm_clauses_done=CVEC_START; // the signs are read again from the first ground clause
  wr_gr_fun=-1;
  if (wr_gr_terms) sys_free(wr_gr_terms);
  wr_gr_terms=NULL; wr_gr_nterms=0; wr_gr_termscap=0;
}

static int wr_gr_acmp(const void* a, const void* b) {
  const wr_gr_aentry* x=(const wr_gr_aentry*)a; const wr_gr_aentry* y=(const wr_gr_aentry*)b;
  if (x->sym!=y->sym) return (x->sym<y->sym) ? -1 : 1;
  if (x->pos!=y->pos) return (x->pos<y->pos) ? -1 : 1;
  if (x->val!=y->val) return (x->val<y->val) ? -1 : 1;
  return (x->pv<y->pv) ? -1 : (x->pv>y->pv);
}

/* the first entry with the symbol, the place and the value, or n */
static long wr_gr_afirst(gint sym, int pos, gint val) {
  long lo=0, hi=wr_gr_narg;
  wr_gr_aentry key; key.sym=sym; key.pos=pos; key.val=val; key.pv=0;
  while (lo<hi) { long m=(lo+hi)/2; if (wr_gr_acmp(&wr_gr_arg[m],&key)<0) lo=m+1; else hi=m; }
  return lo;
}

/* the signs of the ground clauses made since the last call (as in
   wr_gm_update, without its lists) */
static int wr_gr_signs(glb* g) {
  void* db=g->db; cvec clauses=rotp(g,g->prop_clauses);
  int i, k, n, top=(int)(g->prop_counter);
  UNUSED(db);
  if (top+1>wr_gm_signcap) {
    int nc=2*top+1024;
    unsigned char* ns=(unsigned char*)sys_realloc(wr_gm_sign,nc);
    if (!ns) return -1;
    for(i=wr_gm_signcap;i<nc;i++) ns[i]=0;
    wr_gm_sign=ns; wr_gm_signcap=nc;
  }
  for(i=wr_gm_clauses_done;i<CVEC_NEXT(clauses);i++) {
    gptr rec=rotp(g,clauses[i]);
    n=wg_count_prop_clause_atoms(db,rec);
    for(k=0;k<n;k++) {
      gint l=wg_get_prop_clause_atom(db,rec,k);
      if (l>0 && l<top) wr_gm_sign[l]|=1; else if (l<0 && -l<top) wr_gm_sign[-l]|=2;
    }
  }
  wr_gm_clauses_done=CVEC_NEXT(clauses);
  return 0;
}

/* merge the sorted array add (na entries) into the sorted array *arr (*n
   entries, room *cap), entries of size sz compared by cmp */
static int wr_gr_merge(void** arr, long* n, long* cap, void* add, long na, size_t sz, int (*cmp)(const void*, const void*)) {
  char *a, *b, *out;
  long i=0, j=0, k=0;
  if (na==0) return 0;
  out=(char*)sys_malloc(sz*(*n+na+1));
  if (!out) return -1;
  a=(char*)(*arr); b=(char*)add;
  while (i<*n || j<na) {
    if (j>=na || (i<*n && cmp(a+i*sz,b+j*sz)<=0)) { memcpy(out+k*sz,a+i*sz,sz); i++; }
    else { memcpy(out+k*sz,b+j*sz,sz); j++; }
    k++;
  }
  if (*arr) sys_free(*arr);
  *arr=out; *n=k; *cap=k+1;
  return 0;
}

/* ground_reach_depth: the depth of a term under the bindings (a constant
   and a free variable 0, f(...) one more than its deepest argument) and of an
   atom (its deepest argument) */
static int wr_gr_tdepth(glb* g, gint t) {
  gptr tp; int p, len, d=0, x;
  if (isvar(t)) { gint v=(g->varbanks)[decode_var(t)]; return (v==UNASSIGNED) ? 0 : wr_gr_tdepth(g,v); }
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(p=(g->unify_funarg1pos); p<len; p++) { x=wr_gr_tdepth(g,tp[RECORD_HEADER_GINTS+p]); if (x>d) d=x; }
  return d+1;
}

static int wr_gr_adepth(glb* g, gint atom) {
  gptr ap; int p, len, d=0, x;
  if (!isdatarec(atom)) return 0;
  ap=decode_record(g->db,atom); len=get_record_len(ap);
  for(p=(g->unify_funarg1pos); p<len; p++) { x=wr_gr_tdepth(g,ap[RECORD_HEADER_GINTS+p]); if (x>d) d=x; }
  return d;
}

/* the order of ground terms by their structure (a compound term is not
   shared, so two equal terms are two records; they are walked) */
static int wr_gr_tcmp(glb* g, gint a, gint b) {
  gptr pa, pb; int la, lb, i, c, ra=isdatarec(a), rb=isdatarec(b);
  if (a==b) return 0;
  if (!ra || !rb) { if (ra!=rb) return ra ? 1 : -1; return (a<b) ? -1 : 1; }
  pa=decode_record(g->db,a); pb=decode_record(g->db,b); la=get_record_len(pa); lb=get_record_len(pb);
  if (la!=lb) return (la<lb) ? -1 : 1;
  for(i=(g->unify_firstuseterm); i<la; i++) { c=wr_gr_tcmp(g,pa[RECORD_HEADER_GINTS+i],pb[RECORD_HEADER_GINTS+i]); if (c) return c; }
  return 0;
}

static int wr_gr_tqcmp(const void* a, const void* b) { return wr_gr_tcmp(wr_gr_g,*(const gint*)a,*(const gint*)b); }

/* the ground compound subterms of t, of depth at most the bound, into the list */
static int wr_gr_tpush(glb* g, gint t, gint** arr, long* n, long* cap) {
  gptr tp; int p, len;
  if (!isdatarec(t)) return 0;
  if (wr_gr_tdepth(g,t)<=(g->ground_reach_depth)) {
    if (*n>=*cap) {
      long nc=(*cap ? 2*(*cap) : 1024); gint* na=(gint*)sys_realloc(*arr,sizeof(gint)*nc);
      if (!na) return -1;
      *arr=na; *cap=nc;
    }
    (*arr)[(*n)++]=t;
  }
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(p=(g->unify_funarg1pos); p<len; p++) if (wr_gr_tpush(g,tp[RECORD_HEADER_GINTS+p],arr,n,cap)<0) return -1;
  return 0;
}

/* the atoms whose positive sign is new since the last call, merged into the
   indexes of the reachable atoms. Returns their number, -1 on an error */
static int wr_gr_update(glb* g) {
  cvec gr;
  int i, top, len, p;
  long nall, capall, nnew, cap2, nargnew=0, argnewcap=0, ntermnew=0, termnewcap=0;
  wr_gr_aentry* argnew=NULL;
  gint* termnew=NULL;
  if (wr_gr_signs(g)<0) return -1;
  gr=rotp(g,g->prop_groundings); top=(int)(g->prop_counter);
  if (top+1>wr_gr_seencap) {
    int nc=2*top+1024; unsigned char* ns=(unsigned char*)sys_realloc(wr_gr_seen,nc);
    if (!ns) return -1;
    for(i=wr_gr_seencap;i<nc;i++) ns[i]=0;
    wr_gr_seen=ns; wr_gr_seencap=nc;
  }
  if (wr_gr_new) sys_free(wr_gr_new);
  wr_gr_new=(wr_gm_entry*)sys_malloc(sizeof(wr_gm_entry)*(top+1));
  if (!wr_gr_new) return -1;
  wr_gr_nnew=0;
  for(i=1;i<top && i<wr_gm_signcap;i++) {
    gint a, sym; gptr ap;
    if (!(wr_gm_sign[i]&1) || wr_gr_seen[i]) continue;
    if (2*i>=(int)(gr[0])) break;
    a=gr[2*i];
    if (!isdatarec(a) || wr_prop_has_var(g,a)) continue;
    wr_gr_seen[i]=1;
    // ground_reach_depth: an atom deeper than the bound is not reachable
    if ((g->ground_reach_depth) && wr_gr_adepth(g,a)>(g->ground_reach_depth)) { (g->stat_ground_reach_deep)++; continue; }
    if ((g->ground_reach_depth) && wr_gr_fun==1) {
      int p2, l2; gptr ap2=decode_record(g->db,a); l2=get_record_len(ap2);
      for(p2=(g->unify_funarg1pos); p2<l2; p2++)
        if (wr_gr_tpush(g,ap2[RECORD_HEADER_GINTS+p2],&termnew,&ntermnew,&termnewcap)<0) { if (argnew) sys_free(argnew); if (termnew) sys_free(termnew); return -1; }
    }
    sym=wr_gm_sym(g,a);
    wr_gr_new[wr_gr_nnew].sym=sym; wr_gr_new[wr_gr_nnew].pv=i; wr_gr_nnew++;
    if (wr_equality_atom(g,a)) continue; // an equation matches in both orientations, by its symbol
    ap=decode_record(g->db,a); len=get_record_len(ap);
    for(p=(g->unify_funarg1pos); p<len; p++) {
      if (nargnew>=argnewcap) {
        long nc=(argnewcap ? 2*argnewcap : 1024);
        wr_gr_aentry* na=(wr_gr_aentry*)sys_realloc(argnew,sizeof(wr_gr_aentry)*nc);
        if (!na) { if (argnew) sys_free(argnew); return -1; }
        argnew=na; argnewcap=nc;
      }
      if (isdatarec(ap[RECORD_HEADER_GINTS+p])) continue; // a compound term is not shared: no index by it
      argnew[nargnew].sym=sym; argnew[nargnew].pos=p;
      argnew[nargnew].val=ap[RECORD_HEADER_GINTS+p]; argnew[nargnew].pv=i; nargnew++;
    }
  }
  qsort(wr_gr_new,wr_gr_nnew,sizeof(wr_gm_entry),wr_gm_cmp);
  if (argnew) qsort(argnew,nargnew,sizeof(wr_gr_aentry),wr_gr_acmp);
  nall=wr_gr_nall; capall=0; nnew=wr_gr_nnew;
  if (wr_gr_merge((void**)&wr_gr_all,&nall,&capall,wr_gr_new,nnew,sizeof(wr_gm_entry),wr_gm_cmp)<0) { if (argnew) sys_free(argnew); return -1; }
  wr_gr_nall=(int)nall;
  cap2=wr_gr_argcap;
  if (wr_gr_merge((void**)&wr_gr_arg,&wr_gr_narg,&cap2,argnew,nargnew,sizeof(wr_gr_aentry),wr_gr_acmp)<0) { if (argnew) sys_free(argnew); return -1; }
  wr_gr_argcap=cap2;
  if (argnew) sys_free(argnew);
  if (termnew) {
    // the new ground terms, sorted by structure, merged without repeats
    long t1, t2, k3=0;
    gint* m3;
    wr_gr_g=g;
    qsort(termnew,ntermnew,sizeof(gint),wr_gr_tqcmp);
    m3=(gint*)sys_malloc(sizeof(gint)*(wr_gr_nterms+ntermnew+1));
    if (!m3) { sys_free(termnew); return -1; }
    for(t1=0,t2=0; t1<wr_gr_nterms || t2<ntermnew; ) {
      gint x;
      if (t2>=ntermnew || (t1<wr_gr_nterms && wr_gr_tcmp(g,wr_gr_terms[t1],termnew[t2])<=0)) x=wr_gr_terms[t1++]; else x=termnew[t2++];
      if (k3>0 && wr_gr_tcmp(g,m3[k3-1],x)==0) continue;
      m3[k3++]=x;
    }
    if (wr_gr_terms) sys_free(wr_gr_terms);
    wr_gr_terms=m3; wr_gr_nterms=k3; wr_gr_termscap=k3+1;
    sys_free(termnew);
  }
  (g->stat_ground_reach_atoms)=wr_gr_nall;
  return wr_gr_nnew;
}

/* the value of an argument of a pattern: a constant, the binding of a bound
   variable, or 0 for a free variable */
static gint wr_gr_value(glb* g, gint x) {
  if (isvar(x)) { gint v=(g->varbanks)[decode_var(x)]; return (v==UNASSIGNED) ? 0 : v; }
  return x;
}

static int wr_gr_nbound(glb* g, gint atom) {
  gptr ap=decode_record(g->db,atom); int p, len=get_record_len(ap), n=0;
  for(p=(g->unify_funarg1pos); p<len; p++) if (wr_gr_value(g,ap[RECORD_HEADER_GINTS+p])) n++;
  return n;
}

/* the instance with the bindings made; the variables in no negative literal
   take the constants of the list (wr_gm_emit), within GROUND_REACH_FREE_CAP */
static void wr_gr_emit(glb* g, wr_gm_state* s) {
  int i; double n=1;
  for(i=0;i<s->nv;i++)
    if ((g->varbanks)[s->nums[i]]==UNASSIGNED) {
      n*=(double)(g->ground_nconsts);
      if (n>GROUND_REACH_FREE_CAP) { (g->stat_ground_reach_capped)++; return; }
    }
  wr_gm_emit(g,s);
}

static void wr_gr_join(glb* g, wr_gm_state* s, int nrem);

#define WR_GR_STOP(s) ((s)->res==2 || (s)->res<0 || wr_ground_deadline_hit || \
  ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)))

/* a negative equation a = b against c = c: the two sides take the same constant */
static void wr_gr_refl(glb* g, wr_gm_state* s, gint atom, int nrem) {
  gptr ap=decode_record(g->db,atom);
  gint a=ap[RECORD_HEADER_GINTS+(g->unify_funarg1pos)], b=ap[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
  gint va=wr_gr_value(g,a), vb=wr_gr_value(g,b);
  int mark=(int)((g->varstack)[1]), i;
  if (va && vb) { if (va==vb) wr_gr_join(g,s,nrem); return; }
  if (va || vb) {
    if (wr_match_term(g,(va ? b : a),(va ? va : vb),1)) wr_gr_join(g,s,nrem);
    wr_clear_varstack_topslice(g,g->varstack,mark);
    return;
  }
  for(i=0;i<(g->ground_nconsts);i++) {
    gint c=(g->ground_consts)[i];
    if (wr_match_term(g,a,c,1) && wr_match_term(g,b,c,1)) wr_gr_join(g,s,nrem);
    wr_clear_varstack_topslice(g,g->varstack,mark);
    if (WR_GR_STOP(s)) return;
  }
}

/* match the negative literals wr_gr_rem[0..nrem-1] against the reachable atoms */
static void wr_gr_join(glb* g, wr_gm_state* s, int nrem) {
  int i, best=0, bb=-1, k, t, mark;
  gint atom, sym;
  if (WR_GR_STOP(s)) return;
  if (((++wr_gm_tuples)&1023)==0 && wr_ground_past_deadline()) return;
  if (nrem==0) { wr_gr_emit(g,s); return; }
  for(i=0;i<nrem;i++) { int b=wr_gr_nbound(g,s->atoms[wr_gr_rem[i]]); if (b>bb) { bb=b; best=i; } }
  k=wr_gr_rem[best]; wr_gr_rem[best]=wr_gr_rem[nrem-1]; wr_gr_rem[nrem-1]=k; // the chosen literal last
  atom=s->atoms[k]; sym=wr_gm_sym(g,atom); mark=(int)((g->varstack)[1]);
  if (wr_equality_atom(g,atom)) {
    int e;
    for(e=wr_gm_first(wr_gr_all,wr_gr_nall,sym); e<wr_gr_nall && wr_gr_all[e].sym==sym; e++) {
      if (wr_gm_match(g,atom,(rotp(g,g->prop_groundings))[2*wr_gr_all[e].pv])) { wr_gr_join(g,s,nrem-1); wr_clear_varstack_topslice(g,g->varstack,mark); }
      if (WR_GR_STOP(s)) break;
    }
    if (!WR_GR_STOP(s)) wr_gr_refl(g,s,atom,nrem-1);
  } else {
    gptr ap=decode_record(g->db,atom); int p, len=get_record_len(ap), pos=-1; gint val=0;
    for(p=(g->unify_funarg1pos); p<len; p++) { val=wr_gr_value(g,ap[RECORD_HEADER_GINTS+p]); if (val && !isdatarec(val)) { pos=p; break; } }
    if (pos>=0) {
      long e;
      for(e=wr_gr_afirst(sym,pos,val); e<wr_gr_narg && wr_gr_arg[e].sym==sym && wr_gr_arg[e].pos==pos && wr_gr_arg[e].val==val; e++) {
        if (wr_match_term(g,atom,(rotp(g,g->prop_groundings))[2*wr_gr_arg[e].pv],1)) wr_gr_join(g,s,nrem-1);
        wr_clear_varstack_topslice(g,g->varstack,mark);
        if (WR_GR_STOP(s)) break;
      }
    } else {
      int e;
      for(e=wr_gm_first(wr_gr_all,wr_gr_nall,sym); e<wr_gr_nall && wr_gr_all[e].sym==sym; e++) {
        if (wr_match_term(g,atom,(rotp(g,g->prop_groundings))[2*wr_gr_all[e].pv],1)) wr_gr_join(g,s,nrem-1);
        wr_clear_varstack_topslice(g,g->varstack,mark);
        if (WR_GR_STOP(s)) break;
      }
    }
  }
  t=wr_gr_rem[nrem-1]; wr_gr_rem[nrem-1]=wr_gr_rem[best]; wr_gr_rem[best]=t; // back in place
}

/* 1 when the term has a compound subterm (a function symbol of arity 1 or more) */
static int wr_gr_has_fun(glb* g, gint atom) {
  gptr ap; int p, len;
  if (!isdatarec(atom)) return 0;
  ap=decode_record(g->db,atom); len=get_record_len(ap);
  for(p=(g->unify_funarg1pos); p<len; p++) if (isdatarec(ap[RECORD_HEADER_GINTS+p])) return 1;
  return 0;
}

/* one round of value 7. Returns 2 for a contradiction, -1 on an error, 1 when
   no atom got a positive sign (or the value does nothing), else 0 */
static int wr_gr_round_match(glb* g, wr_gm_state* s, int round, int nnew, int made0);

static int wr_gr_round(glb* g, wr_gm_state* s, int round) {
  void* db=g->db; int nnew, c, k, made0=(g->stat_ground_match_made);
  if (wr_gr_fun<0) {
    // a function symbol in a source clause: the value does nothing
    wr_gr_fun=0;
    for(c=0;c<wr_gm_nsrc && !wr_gr_fun;c++) {
      gptr cl=wr_gm_src[c]; int n=(wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1);
      for(k=0;k<n && !wr_gr_fun;k++)
        if (wr_gr_has_fun(g,(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,k) : encode_record(db,cl)))) wr_gr_fun=1;
    }
  }
  if (wr_gr_fun && !(g->ground_reach_depth)) return 1;
  if ((g->ground_nconsts)<1 && !wr_gr_fun) {
    // no constant: the grounder puts its one constant for every variable, so
    // the full grounding is one instance of every clause, made in the first round
    int r;
    if (round>1) return 1;
    (g->stat_ground_match_rounds)++;
    for(c=0;c<wr_gm_nsrc;c++) {
      if ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)) break;
      r=wr_cl_create_propinst1(g,wr_gm_src[c]);
      (g->stat_ground_match_made)++;
      if (r==2) return 2;
      if (r<0) return -1;
    }
    return 0;
  }
  nnew=wr_gr_update(g);
  if (nnew<0) return -1;
  if (nnew==0 && round>1) return 1;
  if (wr_gr_fun) {
    // ground_reach_depth: a variable in no negative literal takes the
    // constants of the list and the ground compound terms of the reachable
    // atoms (wr_gr_terms), as the list of the round
    gint* sc=(g->ground_consts); int sn=(g->ground_nconsts), r;
    long i2, n2=(long)sn+wr_gr_nterms;
    gint* all=(gint*)sys_malloc(sizeof(gint)*(n2+1));
    if (!all) return -1;
    for(i2=0;i2<sn;i2++) all[i2]=sc[i2];
    for(i2=0;i2<wr_gr_nterms;i2++) all[sn+i2]=wr_gr_terms[i2];
    if (n2==0) { all[0]=(g->prop_constant); n2=1; } // no constant: the grounder's constant
    (g->ground_consts)=all; (g->ground_nconsts)=(int)n2;
    r=wr_gr_round_match(g,s,round,nnew,made0);
    (g->ground_consts)=sc; (g->ground_nconsts)=sn;
    sys_free(all);
    return r;
  }
  return wr_gr_round_match(g,s,round,nnew,made0);
}

/* the matching of one round of value 7 (wr_gr_round) */
static int wr_gr_round_match(glb* g, wr_gm_state* s, int round, int nnew, int made0) {
  void* db=g->db; int c, k, j, nneg;
  if ((g->ground_sat_max_len)+1>wr_gr_remcap) {
    int* nr=(int*)sys_realloc(wr_gr_rem,sizeof(int)*((g->ground_sat_max_len)+1));
    if (!nr) return -1;
    wr_gr_rem=nr; wr_gr_remcap=(g->ground_sat_max_len)+1;
  }
  (g->stat_ground_match_rounds)++;
  // (the vector of groundings can move when an instance makes a new atom, so
  // it is read again at every use)
  for(c=0;c<wr_gm_nsrc;c++) {
    gptr cl=wr_gm_src[c]; int seen[GROUND_MAX_VARS], lits[GROUND_MAX_VARS];
    if (wr_ground_past_deadline()) break;
    if ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)) break;
    s->cl=cl; s->mode=7; s->res=0; s->count=0; s->nv=0; s->attempts=0; s->maxatt=0;
    s->budget=0x3fffffff; // no limit per clause
    s->len=(wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1);
    if (s->len>(g->ground_sat_max_len)) continue;
    for(k=0;k<s->len;k++) {
      int before=s->nv;
      if (wg_rec_is_rule_clause(db,cl)) {
        s->atoms[k]=wg_get_rule_clause_atom(db,cl,k);
        s->neg[k]=wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,cl,k)) ? 1 : 0;
      } else { s->atoms[k]=encode_record(db,cl); s->neg[k]=0; }
      wr_gv_walk(g,s->atoms[k],s->nums,lits,&(s->nv),seen,k);
      s->hasvar[k]=(s->nv>before || wr_prop_has_var(g,s->atoms[k]));
    }
    if (s->nv==0 || s->nv>=GROUND_MAX_VARS) continue; // a ground clause is in the set already
    nneg=0;
    for(k=0;k<s->len;k++) if (s->neg[k] && isdatarec(s->atoms[k])) wr_gr_rem[nneg++]=k;
    if (nneg==0) {
      // no condition: all tuples, in the first round
      if (round==1) wr_gr_emit(g,s);
    } else {
      // one condition against an atom whose positive sign is new, the others against all
      for(j=0;j<nneg && !WR_GR_STOP(s);j++) {
        int e, mark=(int)((g->varstack)[1]), t;
        gint atom, sym;
        k=wr_gr_rem[j]; wr_gr_rem[j]=wr_gr_rem[nneg-1]; wr_gr_rem[nneg-1]=k;
        atom=s->atoms[k]; sym=wr_gm_sym(g,atom);
        for(e=wr_gm_first(wr_gr_new,wr_gr_nnew,sym); e<wr_gr_nnew && wr_gr_new[e].sym==sym; e++) {
          if (wr_gm_match(g,atom,(rotp(g,g->prop_groundings))[2*wr_gr_new[e].pv])) { wr_gr_join(g,s,nneg-1); wr_clear_varstack_topslice(g,g->varstack,mark); }
          if (WR_GR_STOP(s)) break;
        }
        // c = c is reachable from the start: in the first round a negative
        // equation can take it as its new atom
        if (round==1 && wr_equality_atom(g,atom) && !WR_GR_STOP(s)) wr_gr_refl(g,s,atom,nneg-1);
        t=wr_gr_rem[nneg-1]; wr_gr_rem[nneg-1]=wr_gr_rem[j]; wr_gr_rem[j]=t;
      }
    }
    if (s->res==2) return 2;
    if (s->res<0) return -1;
    if (wr_ground_deadline_hit) break;
  }
  if ((g->print_flag) && (g->print_level_flag)>15) // above the default level of -tptp
    wr_printf("%% ground_match round %d: %d atoms with a new positive sign, %d reachable, %d instances\n",
      round,nnew,wr_gr_nall,(g->stat_ground_match_made)-made0);
  return 0;
}

/* 1 when the clause has no variable */
int wr_ground_clause_is_ground(glb* g, gptr cl) {
  void* db=g->db; int k, len;
  if (!wg_rec_is_rule_clause(db,cl)) return !wr_prop_has_var(g,encode_record(db,cl));
  len=wg_count_clause_atoms(db,cl);
  for(k=0;k<len;k++) if (wr_prop_has_var(g,wg_get_rule_clause_atom(db,cl,k))) return 0;
  return 1;
}

/* the key ground_inst_kind: 1 when the clause of this kind gets no instance */
static int wr_ground_kind_none(glb* g, gptr cl) {
  static const int shares[3][4]=GROUND_KIND_SHARES;
  int kind;
  if (!(g->ground_sat) || !(g->ground_inst_kind)) return 0;
  if ((g->ground_inst_budget_on) && !(g->ground_stages)) return 0; // the budget decides
  kind=wr_ground_clause_kind(g,cl);
  return (kind>=0 && kind<4 && shares[(g->ground_inst_kind)-1][kind]==GROUND_KIND_NONE);
}

static int wr_cl_create_propinst_all(glb* g, gptr cl) {
  void* db=g->db;
  int nums[GROUND_MAX_VARS], lits[GROUND_MAX_VARS], seen[GROUND_MAX_VARS], lim[GROUND_MAX_VARS], idx[GROUND_MAX_VARS];
  int nv=0, i, k, m, len, res, maxlim, count=0, stage, maxnum=0;
  gint subst[GROUND_MAX_VARS];
  gptr savesubst; int savelen; gint saveterm; int* savevars;
  gint* cands=NULL; int candw=0; // the key ground_const_pos: the candidates of each variable
  long tuples=0; // the tuples looked at, for the check of the deadline
  int budget=-1; // the key ground_inst_budget: the instances of this clause
  if (wr_ground_kind_none(g,cl)) return 0; // a kind without instances (a passive clause)
  if (!GROUND_INST_ON(g)) return wr_cl_create_propinst1(g,cl);
  if ((g->ground_inst_budget_on) && !(g->ground_stages)) {
    int bk=((wr_ground_in_split && wr_ground_split_bkind>=0) ? wr_ground_split_bkind : wr_ground_budget_kind(g,cl));
    budget=(g->ground_inst_budget)[bk];
    if (budget<=0) return 0;
    if (!wr_ground_in_split) wr_ground_split_bkind=bk; // for the pieces of a split of this clause
  }
  if (!(g->ground_consts)) wr_ground_make_consts(g);
  if ((g->ground_nconsts)<1) return wr_cl_create_propinst1(g,cl);
  len=(wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1);
  for(k=0;k<len;k++) {
    gint a=(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,k) : encode_record(db,cl));
    wr_gv_walk(g,a,nums,lits,&nv,seen,k);
  }
  if (nv==0) return wr_cl_create_propinst1(g,cl);
  if ((g->ground_split) && nv>=3 && !wr_ground_in_split) {
    // the key ground_split: the pieces of the split are grounded in place of the
    // clause, with the kind of the clause
    gptr pieces[GROUND_SPLIT_MAXOUT]; int np=0, sres, savekind=(g->ground_kind), r=0;
    gptr savebuf=(g->build_buffer);
    (g->build_buffer)=(g->queue_termbuf);
    sres=wr_ground_split_clause(g,cl,pieces,&np);
    (g->build_buffer)=savebuf;
    if (sres==1 && np>0) {
      if ((g->ground_kind)<0) (g->ground_kind)=wr_ground_clause_kind(g,cl);
      wr_ground_in_split=1;
      for(i=0;i<np && r!=2 && r>=0;i++) r=wr_cl_create_propinst_all(g,pieces[i]);
      wr_ground_in_split=0;
      wr_ground_split_bkind=-1;
      (g->ground_kind)=savekind;
      return r;
    }
  }
  for(i=0;i<nv;i++) if (nums[i]>maxnum) maxnum=nums[i];
  if (nv>(g->stat_ground_max_vars)) (g->stat_ground_max_vars)=nv; // after a split: the variables of a piece
  if (nv>=GROUND_MAX_VARS) return wr_cl_create_propinst1(g,cl);
  if (g->ground_inst_kind) {
    // the key ground_inst_kind: the limits by the kind of the clause
    static const int shares[3][4]=GROUND_KIND_SHARES;
    int kind=wr_ground_clause_kind(g,cl);
    if (kind>=0 && kind<4) wr_ground_kind_share=shares[(g->ground_inst_kind)-1][kind];
  } else wr_ground_kind_share=100;
  if (nv==2) {
    // the variable in more literals first (L1), on a tie the smaller number
    // (with the key ground_inst_budget a limit not given is all constants)
    if (lits[1]>lits[0] || (lits[1]==lits[0] && nums[1]<nums[0])) {
      k=nums[0]; nums[0]=nums[1]; nums[1]=k; k=lits[0]; lits[0]=lits[1]; lits[1]=k;
    }
    lim[0]=(g->ground_inst_l1); lim[1]=(g->ground_inst_l2);
  } else {
    for(i=0;i<nv;i++) lim[i]=(nv==1 ? (g->ground_inst_l) : (g->ground_inst_lk));
  }
  if (budget>0) {
    for(i=0;i<nv;i++) if (lim[i]<=1) lim[i]=(g->ground_nconsts);
    wr_ground_kind_share=100;
  }
  if (g->ground_stages) {
    // the key ground_stages: a new clause gets stage 0 and becomes a source of
    // the later stages; stage s>0: the tuples of the largest index s
    if (!(g->ground_stage_now)) {
      if ((g->ground_nsources)>=(g->ground_capsources)) {
        int nc=((g->ground_capsources) ? 2*(g->ground_capsources) : 1024);
        gint* ns=(gint*)sys_realloc(g->ground_sources,sizeof(gint)*nc);
        if (ns) { (g->ground_sources)=ns; (g->ground_capsources)=nc; }
      }
      if ((g->ground_nsources)<(g->ground_capsources)) (g->ground_sources)[(g->ground_nsources)++]=(gint)cl;
      for(i=0;i<nv;i++) lim[i]=1;
    } else {
      for(i=0;i<nv;i++) lim[i]=(g->ground_stage_now)+1;
    }
    wr_ground_kind_share=100;
  }
  maxlim=0;
  for(i=0;i<nv;i++) {
    if (wr_ground_kind_share<=0) lim[i]=1;
    else if (wr_ground_kind_share<100) { lim[i]=(lim[i]*wr_ground_kind_share)/100; if (lim[i]<1) lim[i]=1; }
    if (lim[i]>(g->ground_nconsts)) lim[i]=(g->ground_nconsts);
    if (lim[i]>maxlim) maxlim=lim[i];
  }
  if (g->ground_const_pos && maxlim>0) {
    // the key ground_const_pos: the candidates of each variable, by its argument places
    cands=(gint*)sys_malloc(sizeof(gint)*nv*maxlim);
    if (cands) {
      int newmax=0;
      candw=maxlim;
      for(i=0;i<nv;i++) {
        int nc=wr_ground_pos_cands(g,cl,nums[i],cands+i*candw,candw);
        if (nc>=0) (g->stat_ground_pos_restricted)++;
        if (nc<0) { // no restriction: the ordered list
          for(k=0;k<candw && k<(g->ground_nconsts);k++) cands[i*candw+k]=(g->ground_consts)[k];
          nc=k;
        }
        if (nc==0) { cands[i*candw]=(g->ground_consts)[0]; nc=1; } // none allowed: the first constant
        if (lim[i]>nc) lim[i]=nc;
        if (lim[i]>newmax) newmax=lim[i];
      }
      maxlim=newmax;
    }
  }
  for(i=0;i<nv;i++) subst[i]=(cands ? cands[i*candw] : (g->ground_consts)[0]);
  savesubst=(g->prop_subst); savelen=(g->prop_subst_len); saveterm=(g->prop_subst_term); savevars=(g->prop_subst_vars);
  (g->prop_subst)=subst; (g->prop_subst_len)=nv; (g->prop_subst_vars)=nums;
  res=0;
  tuples=0;
  // stage s: the tuples whose largest index is s. They are made directly: for
  // each position p that can take s (the first position with the index s), the
  // positions before p take 0..s-1, the position p takes s and the positions
  // after p take 0..s, the last variable fastest; so each tuple of the stage is
  // made once, and no tuple of an earlier stage is visited again
  for(stage=((g->ground_stages) ? (g->ground_stage_now) : 0);
      stage<maxlim && ((g->ground_stages) || count<(budget>0 ? budget : (g->ground_inst_cap))) && res!=2 && res>=0; stage++) {
    int p, hi[GROUND_MAX_VARS], stop=0;
    for(p=0;p<nv && !stop;p++) {
      if (lim[p]<=stage) continue;
      for(i=0;i<nv;i++) {
        if (i<p) hi[i]=(lim[i]<stage ? lim[i] : stage);
        else if (i==p) hi[i]=stage+1;
        else hi[i]=(lim[i]<stage+1 ? lim[i] : stage+1);
        idx[i]=(i==p ? stage : 0);
      }
      for(i=0;i<p;i++) if (hi[i]<=0) break;
      if (i<p) continue; // no index below the stage for a position before p
      for(;;) {
        if (((++tuples)&1023)==0 && wr_ground_past_deadline()) { stop=1; break; } // the time limit
        for(i=0;i<nv;i++) subst[i]=(cands ? cands[i*candw+idx[i]] : (g->ground_consts)[idx[i]]);
        (g->prop_subst_term)=wr_ground_subst_term(g,nums,nv);
        m=wr_cl_create_propinst1(g,cl);
        count++;
        if (m==2 || m<0) { res=m; stop=1; break; }
        if (!(g->ground_stages) && count>=(budget>0 ? budget : (g->ground_inst_cap))) { stop=1; break; }
        if (WR_GROUND_CAP_REACHED(g)) { stop=1; break; } // the cap: no more tuples
        // the next tuple, the last variable fastest; the position p stays at s
        for(i=nv-1;i>=0;i--) {
          if (i==p) continue;
          idx[i]++;
          if (idx[i]<hi[i]) break;
          idx[i]=0;
        }
        if (i<0) break;
      }
    }
    if (wr_ground_deadline_hit) break;
    if ((g->ground_stages) && stop && res!=2 && res>=0) break;
    if (WR_GROUND_CAP_REACHED(g)) break; // the cap
  }
  (g->prop_subst)=savesubst; (g->prop_subst_len)=savelen; (g->prop_subst_term)=saveterm; (g->prop_subst_vars)=savevars;
  if (cands) sys_free(cands);
  return res;
}

/* the grounder with a constant per variable (g->prop_subst, set): the ground
   instance of a term or an atom as a new record (in g->build_buffer); a
   subterm without variables is shared. A variable without an entry gets
   g->prop_constant. With g->prop_subst NULL the grounder does not call it:
   the atom table then compares the atom under g->prop_constant, as before. */

static int wr_prop_has_var(glb* g, gint t) {
  gptr tp; int i, len;
  if (isvar(t)) return 1;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (wr_prop_has_var(g,tp[i])) return 1;
  return 0;
}

gint wr_prop_ground_term(glb* g, gint t, int isatom) {
  gptr tp, rp; int i, len, n, v;
  gint x;
  if (isvar(t)) {
    // the variable numbers of a derived clause can be large (a variable bank):
    // the constant of a variable is found by its number in prop_subst_vars
    v=decode_var(t);
    if ((g->prop_subst) && (g->prop_subst_vars)) {
      int j;
      for(j=0;j<(g->prop_subst_len);j++) if ((g->prop_subst_vars)[j]==v) return (g->prop_subst)[j];
    }
    return (g->prop_constant);
  }
  if (!isdatarec(t) || !wr_prop_has_var(g,t)) return t;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  n=len-(g->unify_firstuseterm)-(g->unify_footerlen);
  rp=(isatom ? wr_create_atom(g,n) : wr_create_term(g,n));
  if (!rp) return WG_ILLEGAL;
  for(i=RECORD_HEADER_GINTS; i<RECORD_HEADER_GINTS+(g->unify_firstuseterm); i++) rp[i]=tp[i];
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  for(i=0;i<n;i++) {
    x=wr_prop_ground_term(g,tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i],0);
    if (x==WG_ILLEGAL) return WG_ILLEGAL;
    if (isatom) wr_set_atom_subterm(g,rp,i,x); else wr_set_term_subterm(g,rp,i,x);
  }
  return encode_record(g->db,rp);
}

int wr_cl_create_propinst1(glb* g, gptr cl) {
  int len;
  gint atom;
  gint meta;
  void* db;  
  int i,j,negflag,storepos,length,noadd, cuts, sign;
  gint propvar, abspropvar, history, value, cutter;
  gptr rec, store, tmp_build_buffer;
  cvec varvals, vecptr, tmp;
    
  if (!WR_PROP_ON(g)) return 0;
  db=g->db;   
  UNUSED(db);
  if ((g->ground_sat) && !(g->instgen_strat) && !(g->propgen_strat)) {
    // the key ground_sat alone: the caps of the grounding (the number of
    // ground clauses of the run, and the length of a clause)
    if ((g->ground_sat_clauses)>0 && (g->stat_prop_inst_derived_cl)>=(g->ground_sat_clauses)) {
      (g->stat_ground_sat_skipped)++;
      return 0;
    }
    if (wg_rec_is_rule_clause(db,cl) && wg_count_clause_atoms(db,cl)>(g->ground_sat_max_len)) {
      (g->stat_ground_sat_skipped_len)++; // the length limit, apart from the cap
      return 0;
    }
  }
  
  if ((g->print_flag) && (g->print_level_flag)>=40) {
    printf("\ncreating propinst for\n");
    wr_print_clause(g,cl);
    printf("\n");
  }  
  //printf("\n sin and in max_const_ucount: %ld %ld \n ",(g->sin_max_const_ucount),(g->in_max_const_ucount));
  if (g->in_max_const_ucount) {
    (g->prop_constant)=(g->in_max_occ_const);   
  } else {
    (g->prop_constant)=encode_smallint(1);
  }
  (g->use_prop_constant)=1;
  
  if (wg_rec_is_fact_clause(db,cl)) len=1;
  else len=wg_count_clause_atoms(db,cl);

  /* 
  printf("\nwr_cl_create_propinst:\n");
  wr_print_clause(g,cl);
  printf("\nlen %d wg_rec_is_rule_clause %d\n",len,wg_rec_is_rule_clause(db,cl));
  printf("\n constant: ");
  wr_print_term(g,(g->prop_constant));
  printf("\n");
  */
  
  tmp_build_buffer=(g->build_buffer);
  (g->build_buffer)=(g->queue_termbuf);
  varvals=rotp(g,g->prop_varvals);
  (g->cut_clvec)[1]=(gint)NULL;
  cuts=0;
  storepos=1;
  for(i=0; i<len; i++) {
    if (len==1 && !(wg_rec_is_rule_clause(db,cl))) {
      atom=rpto(g,cl);
      negflag=0;
    } else {     
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      atom=wg_get_rule_clause_atom(db,cl,i);
      if (wg_atom_meta_is_neg(db,meta)) negflag=1;
      else negflag=0;     
    }     
    if (g->prop_subst) {
      // a constant per variable: the ground atom itself goes to the atom table
      atom=wr_prop_ground_term(g,atom,1);
      if (atom==WG_ILLEGAL) {
        (g->use_prop_constant)=0;
        (g->build_buffer)=tmp_build_buffer;
        return -1;
      }
    }
    if ((g->ground_sat) && wr_equality_atom(g,atom)) {
      // the key ground_sat: a ground t = t makes the clause true, a ground
      // t != t is false and is left out of the clause
      gptr aptr=rotp(g,atom);
      gint s1=aptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
      gint s2=aptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
      if (wr_equal_grounded_term(g,s1,s2,(g->prop_constant),(g->prop_constant),1)) {
        if (!negflag) {
          (g->use_prop_constant)=0;
          (g->build_buffer)=tmp_build_buffer;
          return 1;
        }
        continue;
      }
    }
    propvar=wr_make_get_propvar(g,atom);    
    if (!propvar) {
      // fail to create
      (g->use_prop_constant)=0;
      (g->build_buffer)=tmp_build_buffer;
      return -1;
    }
    abspropvar=propvar;
    varvals=rotp(g,g->prop_varvals); // a new atom may have moved the vector
    value=varvals[(int)propvar];
    if (negflag) { sign=0-1; propvar=0-propvar; }
    else { sign=1; }
    //printf("\n for atom in pos %d created propvar %ld\n",i,propvar);
    // check value
    if (value) {
      // variable already assigned
      if (value==sign) {
        // already true
        (g->use_prop_constant)=0;
        (g->build_buffer)=tmp_build_buffer;
        return 1;
      } else {
        // contradiction, cut off      
        cuts++;      
        vecptr=rotp(g,g->prop_varval_clauses);
        cutter=vecptr[abspropvar];
        if ((g->cut_clvec)[0]>cuts+1) {
          (g->cut_clvec)[cuts]=(gint)(rotp(g,cutter));
          (g->cut_clvec)[cuts+1]=(gint)NULL;
        }  
        continue;      
      }
    }  
    // check if already present or tautology 
    store=(g->tmp_litinf_vec);  
    noadd=0;  
    for(j=1;j<storepos;j++) {
      //printf("\n propvar %ld storepos %d j %d store[j] %ld equal %d\n",propvar,storepos,j,store[j],(store[j]==propvar));
      if (store[j]==propvar) {
        // already present
        noadd=1;
        break;
      } else if (store[j]==(0-propvar)) {
        // tautology
        (g->use_prop_constant)=0;
        (g->build_buffer)=tmp_build_buffer;
        return 1;
      }
    }
    if (noadd) continue;
    // store
    (g->tmp_litinf_vec)=wr_vec_store(g,g->tmp_litinf_vec,storepos,propvar);
    if ((g->tmp_litinf_vec)==NULL) {
      (g->use_prop_constant)=0;
      (g->build_buffer)=tmp_build_buffer;
      return -1;
    }     
    storepos++;  
  } 
  (g->use_prop_constant)=0;
  // create a new record
  length=storepos-1;
  if (!length) {
    //printf("\nfound prop contradiction\n");
    //wr_print_term_otter(g,(g->prop_constant),(g->print_clause_detaillevel));
    //printf("\n");
    g->proof_found=1;
    g->proof_history=wr_build_propinst_history(g,cl,((g->prop_subst_term) ? (g->prop_subst_term) : (g->prop_constant)),g->cut_clvec);
    wr_register_answer(g,NULL,g->proof_history);
    (g->build_buffer)=tmp_build_buffer;
    return 2;    
  }  
  if (g->ground_sat) {
    // the key ground_sat: the literals sorted, and a ground clause made before is
    // dropped (a given clause is grounded again as an active clause, and its
    // first tuple comes twice); a dropped clause is not counted
    int r=wr_ground_clset_find(g,store+1,length);
    if (r>0) {
      (g->stat_ground_sat_repeated)++;
      (g->build_buffer)=tmp_build_buffer;
      return 1;
    }
  }
  rec=wr_create_raw_record(g,CLAUSE_EXTRAHEADERLEN+(length*PROP_LIT_WIDTH),
                           RECORD_META_PROP_CLAUSE,g->queue_termbuf);
  if (rec==NULL) {
    (g->build_buffer)=tmp_build_buffer;
    return -1; // error   
  }                         
  store=(g->tmp_litinf_vec);                           
  for(i=1;i<storepos;i++) {
    wg_set_prop_clause_atom(db,rec,i-1,store[i]);    
  }  
  history=wr_build_propinst_history(g,cl,((g->prop_subst_term) ? (g->prop_subst_term) : (g->prop_constant)),g->cut_clvec);  
  wr_set_history(g,rec,history);
  
  if ((g->print_flag) && (g->print_level_flag)>=40) {
    printf("\ncreated prop clause:\n");
    wr_print_clause(g,rec);
    //printf("\nhistory:\n");
    //wg_print_record(g->db,rotp(g,history));
    printf("\n");
  }    

  // store propclause
  vecptr=rotp(g,g->prop_clauses);
  tmp=wr_cvec_push(g,vecptr,rpto(g,rec));
  if (tmp==NULL) return -1;
  if (vecptr!=tmp) (g->prop_clauses)=rpto(g,tmp);
  if (g->ground_sat) wr_ground_clset_add(g,(int)(tmp[1]-1));
  if (storepos==2) {
    // unit clause, store value and corresponding clause
    vecptr=rotp(g,g->prop_varvals);
    value=store[1];
    if (value<0) { propvar=0-value; vecptr[propvar]=0-1; }
    else  { propvar=value; vecptr[propvar]=1; }     
  
    vecptr=rotp(g,g->prop_varval_clauses);
    tmp=wr_cvec_store(g,vecptr,propvar,rpto(g,rec));
    if (tmp==NULL) {
      (g->build_buffer)=tmp_build_buffer;  
      return -1;
    }  
    if (vecptr!=tmp) (g->prop_varval_clauses)=rpto(g,tmp);
  }
  ++(g->stat_prop_inst_derived_cl);
  // normal clause
  (g->build_buffer)=tmp_build_buffer;
  return 0;
}

/* the key ground_sat: the propositional variable of a ground equation, the
   same for both orders of its sides. The hash does not depend on the order
   (the sum of the hashes of the two sides under the grounding), and a stored
   equation matches when its sides are equal in either order. */

gint wr_make_get_propvar_eq(glb* g, gint atom) {
  gptr aptr=rotp(g,atom), bucket_asp, vecptr, tmp;
  gint s1=aptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
  gint s2=aptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
  gint gconst=(g->prop_constant), bucket, propvar;
  gint* hasharr=rotp(g,g->prop_hash_atoms);
  gint hash;
  int j, h;
  hash=(wr_lit_hash(g,s1)+wr_lit_hash(g,s2)+wr_lit_hash(g,aptr[RECORD_HEADER_GINTS+(g->unify_funpos)]))%(NROF_CLTERM_HASHVEC_ELS-2);
  h=(int)(hash<0 ? -hash : hash);
  if (h+1>=hasharr[0]) h=h%(hasharr[0]-1);
  bucket=hasharr[h+1];
  if (bucket) {
    bucket_asp=rotp(g,bucket);
    for(j=2;j<bucket_asp[0] && j<bucket_asp[1]; j=j+3) {
      gint b=bucket_asp[j], bg=bucket_asp[j+1];
      gptr bptr;
      gint t1, t2;
      if (!isdatarec(b) || !wr_equality_atom(g,b)) continue;
      bptr=rotp(g,b);
      t1=bptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
      t2=bptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
      if ((wr_equal_grounded_term(g,s1,t1,gconst,bg,1) && wr_equal_grounded_term(g,s2,t2,gconst,bg,1)) ||
          (wr_equal_grounded_term(g,s1,t2,gconst,bg,1) && wr_equal_grounded_term(g,s2,t1,gconst,bg,1)))
        return bucket_asp[j+2];
    }
  }
  propvar=(g->prop_counter);
  (g->prop_counter)++;
  tmp=wr_push_prop_termhash(g,rotp(g,g->prop_hash_atoms),(int)h,aptr,gconst,propvar);
  if (tmp==NULL) return 0;
  vecptr=rotp(g,g->prop_varvals);
  tmp=wr_cvec_store(g,vecptr,propvar,0);
  if (tmp==NULL) return 0;
  if (vecptr!=tmp) (g->prop_varvals)=rpto(g,tmp);
  vecptr=rotp(g,g->prop_groundings);
  tmp=wr_cvec_store(g,vecptr,(propvar*2)+1,gconst);
  if (tmp==NULL) return 0;
  // the store above may move the vector: the atom goes to the new one
  if (vecptr!=tmp) (g->prop_groundings)=rpto(g,tmp);
  wr_cvec_store(g,tmp,(propvar*2),atom);
  return propvar;
}

/* instgen 3: the variable of the atom grounded with the constant of the
   grounder (as wr_cl_create_propinst1 makes it), or 0 when it has none */
int wr_prop_find_var(glb* g, gint atom) {
  gint savec=(g->prop_constant), pv=0;
  int saveuse=(g->use_prop_constant);
  if (!(g->prop_hash_atoms) || !isdatarec(atom)) return 0;
  (g->prop_constant)=((g->in_max_const_ucount) ? (g->in_max_occ_const) : encode_smallint(1));
  (g->use_prop_constant)=1;
  if ((g->ground_sat) && wr_equality_atom(g,atom)) {
    gptr aptr=rotp(g,atom), bucket_asp;
    gint s1=aptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
    gint s2=aptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
    gint gconst=(g->prop_constant), bucket, hash;
    gint* hasharr=rotp(g,g->prop_hash_atoms);
    int j, h;
    hash=(wr_lit_hash(g,s1)+wr_lit_hash(g,s2)+wr_lit_hash(g,aptr[RECORD_HEADER_GINTS+(g->unify_funpos)]))%(NROF_CLTERM_HASHVEC_ELS-2);
    h=(int)(hash<0 ? -hash : hash);
    if (h+1>=hasharr[0]) h=h%(hasharr[0]-1);
    bucket=hasharr[h+1];
    if (bucket) {
      bucket_asp=rotp(g,bucket);
      for(j=2;j<bucket_asp[0] && j<bucket_asp[1] && !pv; j=j+3) {
        gint b=bucket_asp[j], bg=bucket_asp[j+1];
        gptr bptr; gint t1, t2;
        if (!isdatarec(b) || !wr_equality_atom(g,b)) continue;
        bptr=rotp(g,b);
        t1=bptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
        t2=bptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
        if ((wr_equal_grounded_term(g,s1,t1,gconst,bg,1) && wr_equal_grounded_term(g,s2,t2,gconst,bg,1)) ||
            (wr_equal_grounded_term(g,s1,t2,gconst,bg,1) && wr_equal_grounded_term(g,s2,t1,gconst,bg,1)))
          pv=bucket_asp[j+2];
      }
    }
  } else {
    pv=wr_find_prop_termhash(g,rotp(g,g->prop_hash_atoms),rotp(g,atom),wr_lit_hash(g,atom),(g->prop_constant));
  }
  (g->prop_constant)=savec; (g->use_prop_constant)=saveuse;
  return (int)pv;
}

/* instgen 3: the value of the literal i of the clause in the unit values of
   the grounder and else in the model of the last solve: 1 true, -1 false, 0
   no value */
int wr_instgen_lit_value(glb* g, gptr cl, int i) {
  void* db=g->db; gint atom, meta; int neg=0, pv, v;
  cvec varvals;
  if (wg_rec_is_rule_clause(db,cl)) {
    atom=wg_get_rule_clause_atom(db,cl,i);
    meta=wg_get_rule_clause_atom_meta(db,cl,i);
    neg=(wg_atom_meta_is_neg(db,meta) ? 1 : 0);
  } else atom=encode_record(db,cl);
  pv=wr_prop_find_var(g,atom);
  if (pv<=0) return 0;
  varvals=rotp(g,g->prop_varvals);
  v=((pv<(int)(varvals[0])) ? (int)(varvals[pv]) : 0);
  if (!v) v=wr_ground_sat_value(g,pv);
  if (!v) return 0;
  return (neg ? -v : v);
}

gint wr_make_get_propvar(glb* g, gint atom) {
  gint hash; 
  gint propvar;
  gint gconst;
  gptr atomptr;
  gptr tmp, vecptr;
  
  atomptr=rotp(g,atom);
  gconst=(g->prop_constant);
  if ((g->ground_sat) && wr_equality_atom(g,atom)) {
    // the key ground_sat: a = b and b = a get one propositional variable
    return wr_make_get_propvar_eq(g,atom);
  }
  hash=wr_lit_hash(g,atom);  
  /* 
  printf("\n wr_make_get_propvar atom and gconst and hash:\n");
  wr_print_term(g,atom);
  printf(" ");
  wr_print_term(g,gconst);
  printf(" %ld \n",hash);
  */
  propvar=wr_find_prop_termhash(g,rotp(g,g->prop_hash_atoms),atomptr,hash,gconst);  
  if (propvar) {
    //printf("\n !!! found existing propvar %ld\n",propvar);
    return propvar;
  } else {
    propvar=(g->prop_counter);
    (g->prop_counter)++;
    tmp=wr_push_prop_termhash(g,rotp(g,g->prop_hash_atoms),hash,atomptr,gconst,propvar); 
    if (tmp==NULL) return 0;    
    //wr_print_prop_termhash(g,rotp(g,g->prop_hash_atoms));
    // set value initially to 0
    vecptr=rotp(g,g->prop_varvals);
    tmp=wr_cvec_store(g,vecptr,propvar,0);
    if (tmp==NULL) return 0;
    if (vecptr!=tmp) (g->prop_varvals)=rpto(g,tmp); 
    // set term/const pair
    vecptr=rotp(g,g->prop_groundings);
    tmp=wr_cvec_store(g,vecptr,(propvar*2)+1,gconst);
    if (tmp==NULL) return 0;
    // the store above may move the vector: the atom goes to the new one
    // (position propvar*2 is below propvar*2+1, so no move here)
    if (vecptr!=tmp) (g->prop_groundings)=rpto(g,tmp);
    wr_cvec_store(g,tmp,(propvar*2),atom);
    // set atom/term pair
    return propvar;
  }
}


/* =========== clauses for prop ============== */


void wr_free_prop_clauses(glb* g, gptr arr) {
  //int i;

  if (arr==NULL) return;
  /* 
  for(i=1;i<arr[0] && i<arr[1];i++) {
    //if (arr[i]) wr_free(g,rotp(g,(arr[i])));
  }
  */
  wr_free(g,arr);
}


/* ===== hash for prop ========= */


/* =====================================================

  prop_hash_atoms: for storing prop atoms and their pvar numbers
  
  hashes are 0...maxhash
  hasharr is vec 0...maxhash+1 (len is maxhash+2) with hasrharr[0]==len
  hashkey k is stored as hasharr[k+1]
   
  say, hashes are 0...2 then maxhash=2 and vec has 4 els and vec[0]=4

  and N els, each el an offset to cvec where: 
    arr is a  cvec (i.e. el 0 length and el 1 next free)  
    els are pairs of term,clause: ie in a cvec we have:
     0: cvec len
     1: cvec next free

     2: terma
     3: terma_groundconst
     3: pvara

     4: termb
     5: termb_groundconst
     6: pvarb
     ...
    
    if no more space to add a new el, array is realloced

element equality:
  if gconst-s are equal,terms must be equal modulo var names
  if gconst-s are different, terms must be must be compared with appropriate gconst-s for each

====================================================== */


/*

store a prop atom in a termhash

*/

gint* wr_push_prop_termhash(glb* g, gint* hasharr, int hash, gptr term, gint gconst, gint pvar) {
  
  return wr_push_offset_prop_termhash(g,hasharr,hash,term,gconst,pvar);
  
}


/*

store a term in termhash using only offsets

*/

gint* wr_push_offset_prop_termhash(glb* g, gint* hasharr, int hash, gptr term, gint gconst, gint pvar) {
  cvec nvec;
  gint bucket,nbucket;
  int arrsize;
  //gint oterm;

  (g->stat_lit_hash_added)++;
  // negative hashes not ok: make positive
  if (hash<0) hash=0-hash;
  // too big hashes are recalculated
  if (hash+1 >= hasharr[0]) {
    hash=hash % (hasharr[0]-1);
  }
  bucket=hasharr[hash+1];  
  if (!bucket) {
    // el is empty: create a new cvec
    arrsize=TERMHASH_INITIAL_BUCKETSIZE;
    nvec=wr_cvec_new(g,arrsize);
    if (nvec==NULL) {
      (g->alloc_err)=1;    
      wr_alloc_err2int(g,"Cannot allocate memory for a termhash bucket with length",arrsize);
      return NULL;
    }
    bucket=rpto(g,nvec);
    hasharr[hash+1]=bucket;
  }
  // store to bucket: both term, gconst and pvar
  /* 
  oterm=rpto(g,term);
  printf("\n adding oterm %ld: \n",oterm);
  wr_print_term(g,oterm);
  printf("\n");
  */
  nvec=wr_cvec_push(g,rotp(g,bucket),rpto(g,term));
  if (nvec==NULL) {
    (g->alloc_err)=1;    
    wr_alloc_err2int(g,"Cannot realloc a termhash bucket with old length",(rotp(g,bucket))[0]);
    return NULL;
  }
  nvec=wr_cvec_push(g,nvec,gconst);
  if (nvec==NULL) {
    (g->alloc_err)=1;    
    wr_alloc_err2int(g,"Cannot realloc a termhash bucket with old length",(rotp(g,bucket))[0]);
    return NULL;
  }
  nvec=wr_cvec_push(g,nvec,pvar);
  if (nvec==NULL) {
    (g->alloc_err)=1;    
    wr_alloc_err2int(g,"Cannot realloc a termhash bucket with old length",(rotp(g,bucket))[0]);
    return NULL;
  }
  nbucket=rpto(g,nvec);
  if (bucket!=nbucket) hasharr[hash+1]=nbucket;
  return hasharr;
}


gint wr_find_prop_termhash(glb* g, gint* hasharr, gptr term, int hash, gint gconst) {

  return wr_find_offset_prop_termhash(g,hasharr,term,hash,gconst);
}


gint wr_find_offset_prop_termhash(glb* g, gint* hasharr, gptr term, int hash, gint gconst) {
  int j;  
  cvec bucket_asp;
  gint bucket;
  gint oterm; // offset of term

  /* 
  wr_printf("\nfind from termhash with length %d and hash %d the term: \n",hasharr[0],hash);
  wr_print_term(g,rpto(g,term));
  wr_printf("\n");
  */
 
  // negative hashes not ok: make positive
  if (hash<0) hash=0-hash;
  // too big hashes are recalculated
  if (hash+1 >= hasharr[0]) {
    hash=hash % (hasharr[0]-1);
  }

  bucket=hasharr[hash+1];  
  if (!bucket) {
    //printf("\n no bucket found for hash\n");
    (g->stat_prop_hash_match_miss)++;
    return 0;
  }  
  oterm=rpto(g,term);
  //printf("bucket for hash %d size %d next free %d\n",hash,bucket[0],bucket[1]);
  bucket_asp=rotp(g,bucket);
  for(j=2;j<bucket_asp[0] && j<bucket_asp[1]; j=j+3) {
    
    /*
    wr_printf("j; %ld, nr corr to j: %d ",j,(j-2)/3);
    //wr_print_term(g,rpto(g,bucket[j]));
    printf("\n bucket_asp[j] %ld\n",bucket_asp[j]);
    wr_print_term(g,bucket_asp[j]);
    wr_printf(" grounder ");
    wr_print_term(g,bucket_asp[j+1]);
    wr_printf(" propvar %ld\n",bucket_asp[j+2]);
    */

    if (wr_equal_grounded_term(g,oterm,bucket_asp[j],gconst,bucket_asp[j+1],1)) {
      //printf("equal term found in  wr_find_termhash !\n");
      //(g->stat_lit_hash_match_found)++;
      return bucket_asp[j+2];
    }
  }
  (g->stat_prop_hash_match_miss)++;
  return 0;
}


/*

free a termhash

*/

void wr_free_prop_termhash(glb* g, gint* hasharr) {

  wr_free_offset_prop_termhash(g,hasharr);
}

void wr_free_offset_prop_termhash(glb* g, gint* hasharr) {
  int i;
  for(i=1;i<hasharr[0];i++) {
    if (hasharr[i]) wr_free(g,rotp(g,(hasharr[i])));
  }
  wr_free(g,hasharr);
}

/*

print a termhash

*/

void wr_print_prop_termhash(glb* g, gint* hasharr) {

  wr_print_offset_prop_termhash(g,hasharr);
}


void wr_print_offset_prop_termhash(glb* g, gint* hasharr) {
  int i,j;
  cvec bucket;
 
  //printf("\nhashvec len %ld ptr %lx and els:\n",hasharr[0],(unsigned long int)hasharr);  
  wr_printf("\nhashvec len %ld els:\n",hasharr[0]);  
  for(i=1;i<hasharr[0];i++) {    
    if (hasharr[i]) {
      bucket=rotp(g,(hasharr[i]));
      //printf("\nhashslot i %d node %ld size %ld next free %ld\n",
      //        i,hasharr[i],bucket[0],bucket[1]);
      wr_printf("\nhashslot i %d size %ld next free %ld\n",i,bucket[0],bucket[1]);        
      if (1) {
        for(j=2;j<bucket[0] && j<bucket[1]; j=j+3) {
          wr_printf("term ");
          wr_print_term(g,bucket[j]);
          //printf(" path %d in cl ",0);
          //CP1
          //printf("\nj %d bucket[j+1] %ld \n",j,bucket[j+1]);
          //CP2          
          wr_printf(" grounder ");
          wr_print_term(g,bucket[j+1]);          
          wr_printf(" prop var %ld \n",bucket[j+2]);       
        }
      }  
    }
  }
}


/* ================ clause hash ============= */



/*

store a prop atom in a clausehash

*/

gint* wr_push_prop_clausehash(glb* g, gint* hasharr, int hash, gptr term) {
  gint* tmp;
  /* 
  printf("\nbefore really doing wr_push_prop_clausehash\n");
  wr_print_prop_clausehash(g,hasharr);  
  printf("\nabout to call wr_push_prop_clausehash with clause\n");
  wr_print_clause(g,term);
  printf("\n");
  */
  tmp=wr_push_offset_prop_clausehash(g,hasharr,hash,term);
  
  //printf("\nafter really doing wr_push_prop_clausehash\n");  
  //wr_print_prop_clausehash(g,hasharr);  
  
  return tmp;  
}


/*

store a term in clausehash using only offsets

*/

gint* wr_push_offset_prop_clausehash(glb* g, gint* hasharr, int hash, gptr term) {
  cvec nvec;
  gint bucket,nbucket;
  int arrsize;
  //gint oterm;

  //(g->stat_lit_hash_added)++;
  // negative hashes not ok: make positive
  if (hash<0) hash=0-hash;
  // too big hashes are recalculated
  if (hash+1 >= hasharr[0]) {
    hash=hash % (hasharr[0]-1);
  }
  bucket=hasharr[hash+1];  
  if (!bucket) {
    // el is empty: create a new cvec
    arrsize=TERMHASH_INITIAL_BUCKETSIZE;
    nvec=wr_cvec_new(g,arrsize);
    if (nvec==NULL) {
      (g->alloc_err)=1;    
      wr_alloc_err2int(g,"Cannot allocate memory for a clausehash bucket with length",arrsize);
      return NULL;
    }
    bucket=rpto(g,nvec);
    hasharr[hash+1]=bucket;
  }
  // store to bucket: both term, gconst and pvar
  /* 
  oterm=rpto(g,term);
  printf("\n adding oterm %ld: \n",oterm);
  wr_print_term(g,oterm);
  printf("\n");
  */
  //CP0  
  //wr_print_prop_clausehash(g,hasharr);  
  nvec=wr_cvec_push(g,rotp(g,bucket),rpto(g,term));  
  if (nvec==NULL) {
    (g->alloc_err)=1;    
    wr_alloc_err2int(g,"Cannot realloc a clausehash bucket with old length",(rotp(g,bucket))[0]);
    return NULL;
  }
  nbucket=rpto(g,nvec);
  if (bucket!=nbucket) { hasharr[hash+1]=nbucket; } //CP4; }
  //CP2  
  //wr_print_prop_clausehash(g,hasharr); 
  return hasharr;
}

int wr_find_prop_clausehash(glb* g, gint* hasharr, gptr rptr, int rpos, int hash) {

  return wr_find_offset_prop_clausehash(g,hasharr,rptr,rpos,hash);
}


int wr_find_offset_prop_clausehash(glb* g, gint* hasharr, gptr rptr, int rpos, int hash) {
  int j;  
  cvec bucket_asp;
  gint bucket;
  
#ifdef DEBUG
  wr_printf("\nfind from clausehash with length %d and hash %d the half-built clause: \n",hasharr[0],hash);
  wr_print_halfbuilt_clause(g,rptr,rpos);
  printf("\n");
#endif
 
  // negative hashes not ok: make positive
  if (hash<0) hash=0-hash;
  // too big hashes are recalculated
  if (hash+1 >= hasharr[0]) {
    hash=hash % (hasharr[0]-1);
  }

  bucket=hasharr[hash+1];  
  if (!bucket) {
    //printf("\n no bucket found for hash\n");
    //(g->stat_prop_hash_match_miss)++;
    return 0;
  }    
 
  bucket_asp=rotp(g,bucket);
  //printf("bucket_asp for hash %d size %ld next free %ld\n",hash,bucket_asp[0],bucket_asp[1]);
  for(j=2;j<bucket_asp[0] && j<bucket_asp[1]; j++) {
    

    //if (0) { // (wr_equal_instgen_clause(g,term,rotp(g,bucket_asp[j]))) {
#ifdef DEBUG
    printf("\nchecking equality in clausehash bucket:\n");
    wr_print_clause(g,rotp(g,bucket_asp[j]));
    printf("\n");    
#endif      
    if (wr_equal_instgen_halfblt_queue_clause(g,rptr,rpos,rotp(g,bucket_asp[j]))) {
#ifdef DEBUG
      printf("\nequal term found in  wr_find_clausehash:\n");
      wr_print_clause(g,rotp(g,bucket_asp[j]));
      printf("\n");
#endif      
      //(g->stat_lit_hash_match_found)++;
      return 1;
    }
  }
  //(g->stat_prop_hash_match_miss)++;
  return 0;
}


/*

free a clausehash

*/

void wr_free_prop_clausehash(glb* g, gint* hasharr) {

  wr_free_offset_prop_clausehash(g,hasharr);
}

void wr_free_offset_prop_clausehash(glb* g, gint* hasharr) {
  int i;
  for(i=1;i<hasharr[0];i++) {
    if (hasharr[i]) wr_free(g,rotp(g,(hasharr[i])));
  }
  wr_free(g,hasharr);
}

/*

print a clausehash

*/

void wr_print_prop_clausehash(glb* g, gint* hasharr) {

  wr_print_offset_prop_clausehash(g,hasharr);
}


void wr_print_offset_prop_clausehash(glb* g, gint* hasharr) {
  int i,j;
  cvec bucket;
 
  //printf("\nhashvec len %ld ptr %lx and els:\n",hasharr[0],(unsigned long int)hasharr);  
  wr_printf("\nhashvec len %ld els:\n",hasharr[0]);  
  for(i=1;i<hasharr[0];i++) {    
    if (hasharr[i]) {
      bucket=rotp(g,(hasharr[i]));
      //printf("\nhashslot i %d node %ld size %ld next free %ld\n",
      //        i,hasharr[i],bucket[0],bucket[1]);
      wr_printf("\nhashslot i %d size %ld next free %ld\n",i,bucket[0],bucket[1]);        
      if (1) {
        for(j=2;j<bucket[0] && j<bucket[1]; j++) {
          //wr_printf("\nclause offs %ld ptr %ld ",(gint)bucket[j],rotp(g,bucket[j]));
          printf("\n");
          wr_print_clause(g,rotp(g,bucket[j]));              
        }
      }
      printf("\n------");  
    }
  }
}


/* === clause equality of a half-built clause with a queue clause in clause hash ====== */


int wr_equal_instgen_halfblt_queue_clause(glb* g, gptr rptr, int rpos, gptr queuecl) {
  void* db=g->db;
  int i,j,foundcount,foundflag,tmp;
  gint xatom,xatommeta;
  gint yatom,yatommeta; 
  int ylen;
  
#ifdef DEBUG
  /* 
  printf("\ncalling wr_equal_instgen_halfblt_queue_clause on rptr/rpos\n");
  wr_print_halfbuilt_clause(g,rptr,rpos);
  printf("\n and queuecl\n");
  wr_print_clause(g,queuecl);
  printf("\n");
  */
#endif  
  UNUSED(db);
  if (wg_rec_is_fact_clause(db,queuecl)) return 0;
  else ylen=wg_count_clause_atoms(db,queuecl);
  if (ylen<=1) return 0;
  if (rpos<ylen) return 0;
  foundcount=0;
  for(i=0;i<rpos;i++) { 
    tmp=i*LIT_WIDTH;
    xatommeta=rptr[tmp+LIT_META_POS]; 
    if (!xatommeta) continue;    
    xatom=rptr[tmp+LIT_ATOM_POS];    
    foundflag=0; 
    for(j=0;j<ylen;j++) {      
      yatom=wg_get_rule_clause_atom(db,queuecl,j);
      yatommeta=wg_get_rule_clause_atom_meta(db,queuecl,j);
#ifdef DEBUG
      /* 
      printf("\n i %d j %d\n",i,j);
      wr_print_term(g,xatom);
      printf("\n");
      wr_print_term(g,yatom);
      printf("\n");
      */
#endif
      if (wg_atom_meta_is_neg(db,xatommeta)!=(wg_atom_meta_is_neg(db,yatommeta))) {        
        //printf("i %d polarity failed\n",i);
        continue;
      }
      if (!wr_equal_mod_vars_term(g,xatom,yatom,1)) {
  #ifdef DEBUG  
        /* 
        printf("i %d atom equality failed on xatom and yatom\n",i);
        wr_print_term(g,xatom);
        printf("\n");
        wr_print_term(g,yatom);
        printf("\n");
        */
  #endif      
        continue;
      }      
      foundflag=1;
      break;
    }
    if (!foundflag) return 0;  
    else foundcount++;
  }
#ifdef DEBUG  
  //printf("\nrpos %d foundcount %d\n",rpos,foundcount);
#endif
  if (foundcount==ylen) return 1;
  return 0;  
}




int wr_equal_instgen_clauses(glb* g, gptr xcl, gptr ycl) {
  void* db=g->db;
  int i,j,foundcount,foundflag;
  gint xatom,xatommeta;
  gint yatom,yatommeta;  
  int xlen,ylen; 

#ifdef DEBUG
  /* 
  printf("\ncalling wr_equal_instgen_halfblt_queue_clause on rptr/rpos\n");
  wr_print_halfbuilt_clause(g,rptr,rpos);
  printf("\n and queuecl\n");
  wr_print_clause(g,queuecl);
  printf("\n");
  */
#endif  
  UNUSED(db);
  if (wg_rec_is_fact_clause(db,xcl)) return 0;
  if (wg_rec_is_fact_clause(db,ycl)) return 0;
  xlen=wg_count_clause_atoms(db,xcl);
  ylen=wg_count_clause_atoms(db,ycl);
  if (xlen!=ylen) return 0;
  foundcount=0;
  for(i=0;i<xlen;i++) { 
    xatom=wg_get_rule_clause_atom(db,xcl,i);
    xatommeta=wg_get_rule_clause_atom_meta(db,xcl,i);   
    foundflag=0; 
    for(j=0;j<ylen;j++) {      
      yatom=wg_get_rule_clause_atom(db,ycl,j);
      yatommeta=wg_get_rule_clause_atom_meta(db,ycl,j);
#ifdef DEBUG
      /* 
      printf("\n i %d j %d\n",i,j);
      wr_print_term(g,xatom);
      printf("\n");
      wr_print_term(g,yatom);
      printf("\n");
      */
#endif
      if (wg_atom_meta_is_neg(db,xatommeta)!=(wg_atom_meta_is_neg(db,yatommeta))) {        
        //printf("i %d polarity failed\n",i);
        continue;
      }
      if (!wr_equal_mod_vars_term(g,xatom,yatom,1)) {
  #ifdef DEBUG  
        /* 
        printf("i %d atom equality failed on xatom and yatom\n",i);
        wr_print_term(g,xatom);
        printf("\n");
        wr_print_term(g,yatom);
        printf("\n");
        */
  #endif      
        continue;
      }      
      foundflag=1;
      break;
    }
    if (!foundflag) return 0;  
    else foundcount++;
  }
#ifdef DEBUG  
  //printf("\nrpos %d foundcount %d\n",rpos,foundcount);
#endif
  if (foundcount==ylen) return 1;
  return 0;  
}

/* ============== term equality with a grounding term =================== */



/** Plain term equality check using g->unify_samelen and g->unify_maxuseterms
*
*  Metainfo is not filtered out. Must be exactly the same.  
*
*  NB! For a faster version use macro WR_EQUAL_TERM doing the same thing
*  and assuming the presence of the gint eqencx variable
*/

gint wr_equal_grounded_term(glb* g, gint x, gint y, gint xg, gint yg, int uniquestrflag) {  
  gptr db;
  gint encx,ency;
  gptr xptr,yptr;
  int xlen,ylen,uselen,i,ilimit; 

#ifdef DEBUG
  printf("wr_equal_grounded_term called with x %d and y %d\n",x,y);
  wr_print_term(g,x); printf("\n");
  wr_print_term(g,y); printf("\n");
  wr_print_term(g,xg); printf("\n");
  wr_print_term(g,yg); printf("\n");
#endif

  // first check if immediately same: return 1 if yes 
  if (x==y && xg==yg)  return 1; 
  // replace vars with grounders
  if (isvar(x)) x=xg;
  if (isvar(y)) y=yg;
  if (x==y && ((xg==yg) || !isdatarec(x))) return 1;  
  // handle immediate check cases: for these bit suffixes x is equal to y iff x==y   
  encx=(x&NORMALPTRMASK);
  if ((encx==LONGSTRBITS && uniquestrflag) || encx==SMALLINTBITS || encx==NORMALPTRMASK) return 0; 
  // immediate value: must be unequal since x==y checked before
  if ((!isptr(x) || !isptr(y))) return 0;
  // here both x and y are ptr types
  // quick type check: last two bits
  if (((x)&NONPTRBITS)!=((y)&NONPTRBITS)) return 0;  
  // if one is datarec, the other must be as well
  if (!isdatarec(x)) {
    if (isdatarec(y)) return 0;
    // neither x nor y are datarecs
    // need to check pointed values    
    if (wr_equal_ptr_primitives(g,x,y,uniquestrflag)) return 1;
    else return 0;          
  } else {
    if (!isdatarec(y)) return 0;
    // both x and y are datarecs 
    db=g->db;
    xptr=decode_record(db,x);
    yptr=decode_record(db,y);
    xlen=get_record_len(xptr);
    ylen=get_record_len(yptr);
    if (g->unify_samelen) {
      if (xlen!=ylen) return 0;
#ifdef USE_TERM_META                  
      encx=*(xptr+(RECORD_HEADER_GINTS+TERM_META_POS));
      ency=*(yptr+(RECORD_HEADER_GINTS+TERM_META_POS));  
      if (issmallint(encx) && issmallint(ency)) {        
        if (encx!=ency) {   
#ifdef DEBUG                         
          printf("\n!!! meta-inequal:\n");
          wr_print_term(g,x);
          printf("\n");
          wr_print_term(g,y);
          printf("\n");
#endif          
          return 0;
        }  
      }       
#endif      
      uselen=xlen;      
    } else {
      if (xlen<=ylen) uselen=xlen;
      else uselen=ylen;
    }     
    if (g->unify_maxuseterms) {
      if (((g->unify_maxuseterms)+(g->unify_firstuseterm))<uselen) 
        uselen=(g->unify_firstuseterm)+(g->unify_maxuseterms);
    }
    ilimit=RECORD_HEADER_GINTS+uselen;
    for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<ilimit; i++) {
      encx=*(xptr+i);
      ency=*(yptr+i);
      if (!wr_equal_grounded_term(g,encx,ency,xg,yg,uniquestrflag)) return 0;
      //if (!WR_EQUAL_TERM(g,encx,ency,uniquestrflag)) return 0;
    }           
    return 1;        
  }        
}  



/*

 defined in unify.c

int wr_equal_ptr_primitives(glb* g, gint a, gint b, int uniquestrflag) {
  gint t1,t2;
  gint l1,l2,ol;
  char* s1;
  char* s2;
  
  //printf("equal_ptr_primitives called with %d and %d\n",a,b);
  switch(a&NORMALPTRMASK) {  // last 3 bits
    case FULLINTBITSV0:
    case FULLINTBITSV1:
      if (isfullint(b) && 
          (dbfetch(g->db,decode_fullint_offset(a))==dbfetch(g->db,decode_fullint_offset(b))) )
        return 1;
      else 
        return 0;
    case FULLDOUBLEBITS:
      if (isfulldouble(b) &&
          wg_decode_double(g->db,a)==wg_decode_double(g->db,b) )
        return 1;
      else 
        return 0;
    case SHORTSTRBITS:
      //printf("shortstrbits \n");      
      if (isshortstr(b) &&
          !memcmp((void*)(offsettoptr(g->db,decode_shortstr_offset(a))),
                  (void*)(offsettoptr(g->db,decode_shortstr_offset(b))), 
                  SHORTSTR_SIZE))
        return 1; 
      else
        return 0;
    case LONGSTRBITS:
      if (uniquestrflag) {
        if (a==b) 
          return 1;
        else
          return 0;          
      } else {       
        t1=wg_get_encoded_type(g->db,a);
        t2=wg_get_encoded_type(g->db,b);
        if (t1!=t2) return 0;
        l1=wg_decode_unistr_lang_len(g->db,a,t1);
        l2=wg_decode_unistr_lang_len(g->db,b,t2);
        if (11!=l2) return 0;
        ol=l1;
        l1=wg_decode_unistr_len(g->db,a,t1);
        l2=wg_decode_unistr_len(g->db,b,t2);        
        if (11!=l2) return 0;
        s1=wg_decode_unistr_lang(g->db,a,t1);
        s2=wg_decode_unistr_lang(g->db,b,t2);
        if (s1!=s2 && (s1==NULL || s2==NULL || memcmp(s1,s2,ol))) return 0;
        s1=wg_decode_unistr(g->db,a,t1);
        s2=wg_decode_unistr(g->db,b,t2);
        if (s1!=s2 && (s1==NULL || s2==NULL || memcmp(s1,s2,l1))) return 0;
        return 1;
      }        
  }
  return 0;
}

*/

/* 

// https://faq.cprogramming.com/cgi-bin/smartfaq.cgi?answer=1044654269&id=1043284392


#include <stdlib.h>
int status = system("./foo 1 2 3");



Here's how you specify the arguments in the caller:

const char    *my_argv[64] = {"/foo/bar/baz" , "-foo" , "-bar" , NULL};

Then call the exec_prog function like this:

int rc = exec_prog(my_argv);

Here's the exec_prog function:

#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <stdio.h>

static int exec_prog(const char **argv)
{
    pid_t   my_pid;
    int     status, timeout; // unused ifdef WAIT_FOR_COMPLETION 

    if (0 == (my_pid = fork())) {
            if (-1 == execve(argv[0], (char **)argv , NULL)) {
                    perror("child process execve failed [%m]");
                    return -1;
            }
    }

#ifdef WAIT_FOR_COMPLETION
    timeout = 1000;

    while (0 == waitpid(my_pid , &status , WNOHANG)) {
            if ( --timeout < 0 ) {
                    perror("timeout");
                    return -1;
            }
            sleep(1);
    }

    printf("%s WEXITSTATUS %d WIFEXITED %d [status %d]\n",
            argv[0], WEXITSTATUS(status), WIFEXITED(status), status);

    if (1 != WIFEXITED(status) || 0 != WEXITSTATUS(status)) {
            perror("%s failed, halt system");
            return -1;
    }

#endif
    return 0;
}


// https://stackoverflow.com/questions/70842/execute-program-from-within-a-c-program

#include <sys/types.h>
#include <unistd.h>
#include <stdio.h>

void error(char *s);
char *data = "Some input data\n";

main()
{
  int in[2], out[2], n, pid;
  char buf[255];

  // In a pipe, xx[0] is for reading, xx[1] is for writing 
  if (pipe(in) < 0) error("pipe in");
  if (pipe(out) < 0) error("pipe out");

  if ((pid=fork()) == 0) {
    // This is the child process 

    // Close stdin, stdout, stderr 
    close(0);
    close(1);
    close(2);
    // make our pipes, our new stdin,stdout and stderr 
    dup2(in[0],0);
    dup2(out[1],1);
    dup2(out[1],2);

    // Close the other ends of the pipes that the parent will use, because if
    // we leave these open in the child, the child/parent will not get an EOF
    // when the parent/child closes their end of the pipe.
    //
    close(in[1]);
    close(out[0]);

    // Over-write the child process with the hexdump binary 
    execl("/usr/bin/hexdump", "hexdump", "-C", (char *)NULL);
    error("Could not exec hexdump");
  }

  printf("Spawned 'hexdump -C' as a child process at pid %d\n", pid);

  // This is the parent process 
  // Close the pipe ends that the child uses to read from / write to so
  // the when we close the others, an EOF will be transmitted properly.
  //
  close(in[0]);
  close(out[1]);

  printf("<- %s", data);
  // Write some data to the childs input 
  write(in[1], data, strlen(data));

  // Because of the small amount of data, the child may block unless we
  // close it's input stream. This sends an EOF to the child on it's
  // stdin.
  //
  close(in[1]);

  // Read back any output 
  n = read(out[0], buf, 250);
  buf[n] = 0;
  printf("-> %s",buf);
  exit(0);
}

void error(char *s)
{
  perror(s);
  exit(1);
}

*/

/* ============ solving prop with external prover ============= */



/** making a file and calling ext prover 
 * 
 * return 
 *
 *  -1 : error
 *   0: all ok, nothing found
 *   1: model built
 *   2: contradiction found
 * 
*/

int wr_prop_solve_current(glb* g) {
  int tmp;
  int extres;
  char buf[1000];
  int bytes;
  FILE *outfptr;  
  char* solvername=(g->prop_solver_name);
  char infname[200];
  char outfname[200]; 
  char* spos;
  char* provedstr;
  int provedflag;

  UNUSED(extres);
  if (!(g->instgen_strat) && !(g->propgen_strat)) return 0;

  strncpy(infname,(g->prop_file_name),190);
  strncpy(outfname,(g->prop_solver_outfile_name),190);  
  
  /*
  mktemp(infname);
  mktemp(outfname);
  */
  /*
  infname="/tmp/inprop.txt";
  outfname="/tmp/outprop.txt";
  */

  //printf("\n %s %s \n",infname,outfname);
  //exit(0);

  if (!infname[0] || !outfname[0]) return -1;
  tmp=wr_make_prop_file(g,infname);
  if (tmp<1) return -1;
  bytes=snprintf(buf,900,"%s %s --relaxed --no-binary --unsat --time=1 -n > %s",
    solvername,infname,outfname);     
  if (bytes<0) return -1;  

  printf("\n%s\n",buf);
  extres=system(buf);
  if (extres<0) {
    remove(infname);
    remove(outfname);
    return -1;
  }  
  //printf("\nextres: %d\n",extres);  

  outfptr=fopen(outfname,"r");
  if (outfptr==NULL) return -1;
  provedstr="s UNSATISFIABLE";
  provedflag=0;
  while(fgets(buf, 900, outfptr) != NULL) {
    printf("%s",buf);
    spos=strstr(buf,provedstr);
    if (spos!=NULL) {
      provedflag=1;
      break;
    }
  }
  fclose(outfptr);  

  if (provedflag) {
    g->proof_found=1;
    g->proof_history=wr_build_extprop_history(g);
    wr_register_answer(g,NULL,g->proof_history);
    return 2;
  } else {
    remove(infname);
    remove(outfname);
    return 0;
  }
}


int wr_make_prop_file(glb* g, char* fname) {
  FILE *fptr;
  int clnr,maxvar,i,tmp,bytes;
  cvec varvals, clauses;
  gptr rec;

  if ((g->prop_varvals)==(gint)NULL) return -1;
  if ((g->prop_clauses)==(gint)NULL) return -1;  
  if (fname==NULL) return -1;
  fptr=fopen(fname,"w");
  if (fptr==NULL) return -1;
  
  varvals=rotp(g,g->prop_varvals);
  clauses=rotp(g,g->prop_clauses);
  maxvar=varvals[1]; // max var plus 1; vars at pos 2,3,4,...
  clnr=clauses[1];  // max clause index plus 1
  bytes=0;
  tmp=fprintf(fptr,"c generated by gkc\n"); 
  if (tmp<0) { fclose(fptr); return -1; }
  bytes+=tmp;
  tmp=fprintf(fptr,"p cnf %d %d\n",(int)maxvar,(int)clnr-2); 
  if (tmp<0) { fclose(fptr); return -1; }
  bytes+=tmp;
  for(i=2;i<clnr;i++) {
    rec=rotp(g,clauses[i]);
    tmp=wr_fprint_prop_clause(g,fptr,rec); 
    if (tmp<0) { fclose(fptr); return -1; }
    bytes+=tmp;
  }
  fclose(fptr); 
  return bytes;
}


int wr_fprint_prop_clause(glb* g, FILE* fptr, gint* rec) {
  void* db=g->db;
  gint var;
  //gint meta;
  int i, len, tmp, bytes;

  UNUSEDVAR(db);
  if (rec==NULL) return 0;
  len = wg_count_prop_clause_atoms(db, rec);
  bytes=0;
  for(i=0; i<len; i++) {
    if (i>0 && i<len) {
      tmp=fprintf(fptr," ");
      if (tmp<0) return tmp;
      bytes+=tmp;      
    }  
    //meta=wg_get_rule_clause_atom_meta(db,rec,i);
    var=wg_get_prop_clause_atom(db,rec,i);
    tmp=fprintf(fptr,"%ld",var); 
    if (tmp<0) return tmp;
    bytes+=tmp;
  }
  tmp=fprintf(fptr," 0\n");
  if (tmp<0) return tmp;
  bytes+=tmp;

  //wr_fprint_prop_clause_atom_term(g,fptr,rec);

  return bytes;
}


int wr_fprint_prop_clause_atom_term(glb* g, FILE* fptr, gint* rec) {
  void* db=g->db;
  gint var, absvar;
  //gint meta;
  int i, len, blen, bpos, tmp, isneg;
  gint atom, term;
  char* buf;

  UNUSEDVAR(db);
  blen=1000;
  if (rec==NULL) return 0;
  len = wg_count_prop_clause_atoms(db, rec);
  buf=wr_malloc(g,blen);
  if (buf==NULL) {  return -1; }   
  bpos=0;
  bpos+=snprintf(buf+bpos,blen-bpos,"c "); 
  for(i=0; i<len; i++) {
    if (!wr_str_guarantee_space(g,&buf,&blen,bpos+500)) { wr_free(g,buf); return -1; };
    if (i>0 && i<len) {
      bpos+=snprintf(buf+bpos,blen-bpos," ");        
    }  
    //meta=wg_get_rule_clause_atom_meta(db,rec,i);
    var=wg_get_prop_clause_atom(db,rec,i);    
    bpos+=snprintf(buf+bpos,blen-bpos,"%ld:: ",var);   
   
    if (var<0) {isneg=1; absvar=0-var; }
    else { isneg=0; absvar=var; }
    atom=rotp(g,(g->prop_groundings))[absvar*2];
    term=rotp(g,(g->prop_groundings))[(absvar*2)+1];
    
    if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) { wr_free(g,buf); return -1; }
    bpos=wr_strprint_atom_otter(g,atom,(g->print_clause_detaillevel),&buf,&blen,bpos,isneg);
    if (bpos<0) { wr_free(g,buf); return -1; } 
    if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) { wr_free(g,buf); return -1; }  
    bpos+=snprintf(buf+bpos,blen-bpos," : "); 
    bpos=wr_strprint_term_otter(g,term,(g->print_clause_detaillevel),&buf,&blen,bpos);
    if (bpos<0) { wr_free(g,buf); return -1; } 
  }
  tmp=fprintf(fptr,"%s\n",buf);
  if (tmp<0) { wr_free(g,buf); return -1; }; 
  wr_free(g,buf);
  return 1;
}


#ifdef __cplusplus
}
#endif