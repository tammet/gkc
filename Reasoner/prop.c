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
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr,ci++) {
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
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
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
  for(cell=(dbmemsegh(db)->clauselist); cell && size<=cap; cell=cellptr->cdr) {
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

void wr_gv_walk(glb* g, gint x, int* nums, int* lits, int* nv, int* seen, int litnr) {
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

gint wr_ground_subst_term(glb* g, int* nums, int nv) {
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
int wr_ground_deadline_hit=0;  // 1 when the grounding stopped at the deadline

void wr_ground_set_deadline(long deadline) { wr_ground_deadline=deadline; wr_ground_deadline_hit=0; }

int wr_ground_deadline_passed(void) { return wr_ground_deadline_hit; }

int wr_ground_past_deadline(void) {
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
void wr_ground_count_kind(glb* g, gptr cl, int made) {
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
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr,ci++) {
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

static void wr_gs_litvars(glb* g, gint x, int* nums, int nv, uint64_t* mask) {
  gptr xp; int i, len, v;
  if (isvar(x)) {
    v=decode_var(x);
    for(i=0;i<nv;i++) if (nums[i]==v) { *mask|=((uint64_t)1<<i); return; }
    return;
  }
  if (!isdatarec(x)) return;
  xp=decode_record(g->db,x); len=get_record_len(xp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++) wr_gs_litvars(g,xp[i],nums,nv,mask);
}

static int wr_gs_bits(uint64_t m) { int n=0; while (m) { n+=(int)(m&1UL); m>>=1; } return n; }

/* a new clause of the literals of cl in sel (a bit per literal), with the extra
   literal extra (0: none) first; NULL on an error */
static gptr wr_gs_make(glb* g, gptr cl, uint64_t sel, gint extra, int extraneg) {
  void* db=g->db; int len=wg_count_clause_atoms(db,cl), n=wr_gs_bits(sel)+(extra ? 1 : 0), i, k=0;
  gptr rec=wr_create_rule_clause(g,n);
  UNUSED(db); // the clause macros do not use it
  if (!rec) return NULL;
  if (extra) {
    wr_set_rule_clause_atom_meta(g,rec,k,(extraneg ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,k,extra); k++;
  }
  for(i=0;i<len;i++) if (sel & ((uint64_t)1<<i)) {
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
  uint64_t lm[64], allv, vset, c1, comp[64], used;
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
  // lm[i]: the variables of the literal i as bits of their places in nums
  for(i=0;i<len;i++) { lm[i]=0; wr_gs_litvars(g,wg_get_rule_clause_atom(db,cl,i),nums,nv,&lm[i]); }
  allv=(nv==64 ? ~(uint64_t)0 : (((uint64_t)1<<nv)-1));
  // the sets V of n variables, n from 0 up, each n in the order of comb: the
  // first V that gives two or more parts is used
  for(n=0; n<=GROUND_SPLIT_MAXN && n<nv-1; n++) {
    for(i=0;i<n;i++) comb[i]=i;
    for(;;) {
      vset=0;
      for(i=0;i<n;i++) vset|=((uint64_t)1<<comb[i]);
      // the parts: literals joined when they share a variable outside V
      ncomp=0; used=0;
      for(i=0;i<len;i++) {
        uint64_t cv;
        if (!(lm[i] & ~vset) || (used & ((uint64_t)1<<i))) continue;
        c1=((uint64_t)1<<i); cv=lm[i] & ~vset; used|=((uint64_t)1<<i);
        for(;;) {
          int grew=0;
          for(j=0;j<len;j++) if (!(used & ((uint64_t)1<<j)) && (lm[j] & cv)) {
            c1|=((uint64_t)1<<j); cv|=(lm[j] & ~vset); used|=((uint64_t)1<<j); grew=1;
          }
          if (!grew) break;
        }
        comp[ncomp++]=c1;
      }
      if (ncomp>=2) {
        // C1: the part with the fewest variables; C2: all other literals
        uint64_t c2=0, v1=0;
        int bv=999;
        best=0;
        for(k=0;k<ncomp;k++) {
          uint64_t vk=0; int b;
          for(i=0;i<len;i++) if (comp[k] & ((uint64_t)1<<i)) vk|=lm[i];
          b=wr_gs_bits(vk & ~vset);
          if (b<bv) { bv=b; best=k; v1=vk; }
        }
        c1=comp[best];
        for(i=0;i<len;i++) if (!(c1 & ((uint64_t)1<<i))) c2|=((uint64_t)1<<i);
        UNUSED(v1); UNUSED(allv);
        {
          // the atom S(V) of a new predicate
          char sname[40]; gint sym, satom; gptr sp, a, b, c2cl; int si=0;
          int vn[GROUND_SPLIT_MAXN+1], vc=0, t;
          for(i=0;i<nv;i++) if (vset & ((uint64_t)1<<i)) vn[vc++]=nums[i];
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
          // the two new clauses are split further; a clause that does not
          // split is a piece (at most GROUND_SPLIT_MAXOUT pieces)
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

/* 1 when a literal of the clause has a variable */
int wr_ground_clause_has_var(glb* g, gptr cl) {
  void* db=g->db; int k, n;
  if (!wg_rec_is_rule_clause(db,cl)) return wr_prop_has_var(g,encode_record(db,cl));
  n=wg_count_clause_atoms(db,cl);
  for(k=0;k<n;k++) if (wr_prop_has_var(g,wg_get_rule_clause_atom(db,cl,k))) return 1;
  return 0;
}

/* the ground instances of the clause cl for the propositional methods
   (wr_cl_create_propinst_all), except when a later step grounds: the
   experiment mode of ground_sat grounds only after the search,
   ground_sat_input_only only in the check of the input clauses. With
   ground_sat the instances are counted by the kind of cl. Returns 2 when the
   grounding found a contradiction, -1 on an error, else 0 or 1. */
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


/* the key ground_inst_kind: 1 when the clause of this kind gets no instance */
static int wr_ground_kind_none(glb* g, gptr cl) {
  static const int shares[3][4]=GROUND_KIND_SHARES;
  int kind;
  if (!(g->ground_sat) || !(g->ground_inst_kind)) return 0;
  if ((g->ground_inst_budget_on) && !(g->ground_stages)) return 0; // the budget decides
  kind=wr_ground_clause_kind(g,cl);
  return (kind>=0 && kind<4 && shares[(g->ground_inst_kind)-1][kind]==GROUND_KIND_NONE);
}

/* the ground instances of cl. Without the instance keys (GROUND_INST_ON)
   one instance under g->prop_constant (wr_cl_create_propinst1); else the
   tuples of the list of constants for the variables of cl, within the limits
   of each variable (ground_inst_l, _l1, _l2, _lk), the share of the kind of
   cl, the budget, the stages, the cap and the deadline. With ground_split the
   pieces of a split of cl are grounded in its place. Returns as
   wr_cl_create_propinst. */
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
  // the variables of cl (nums) and the number of literals each occurs in (lits)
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
  if (nv>=GROUND_MAX_VARS) return wr_cl_create_propinst1(g,cl); // too many variables: one instance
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
  // the limits scaled by the share of the kind, at most the list of constants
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

/* 1 when the term t has a variable */

int wr_prop_has_var(glb* g, gint t) {
  gptr tp; int i, len;
  if (isvar(t)) return 1;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (wr_prop_has_var(g,tp[i])) return 1;
  return 0;
}

/* the grounder with a constant per variable (g->prop_subst, set): the ground
   instance of a term or an atom as a new record (in g->build_buffer); a
   subterm without variables is shared. A variable without an entry gets
   g->prop_constant. With g->prop_subst NULL the grounder does not call it:
   the atom table then compares the atom under g->prop_constant, as before. */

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
    // the vector itself: store can point to the old one when the last
    // wr_vec_store grew it
    int r=wr_ground_clset_find(g,(g->tmp_litinf_vec)+1,length);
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