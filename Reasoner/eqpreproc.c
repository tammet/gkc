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

 /** @file eqpreproc.c
 *  The run keys eq_unfold, flatten_goal and ineq_split on the input clauses
 *  with equality. Before the forks, wr_eqp_prepare makes once, for each
 *  triple (eq_unfold, flatten_goal, ineq_split) of the runs, a clause list
 *  of its own: a copy of the list of cells, unfolded, split, then flattened.
 *  The clause list of the database stays; a run takes the list of its
 *  triple (wr_eqp_run_list). -clausify applies eq_unfold and flatten_goal
 *  of the top level of the strategy to the clause list (wr_eqp_preprocess).
 *  Nothing is made with an attached kb, without equality, or with
 *  arithmetic.
 *
 *  eq_unfold 1 (E's unfolding of equational definitions): a positive unit
 *  equation f(X1,...,Xn) = r of an axiom or an assumption, with distinct
 *  variables Xi, every variable of r among them, and f not in r, is a
 *  definition of f when f has the arity n and is no predicate everywhere,
 *  and r is at most EQP_MAXDELTA nodes larger than f(X1,...,Xn). A constant
 *  c = d of two constants is a definition of c too. A definition whose
 *  symbol occurs in no other clause is removed. Otherwise every occurrence
 *  of f in every other clause is replaced, bottom-up, by r with the
 *  arguments for the Xi, and the definition is removed: only when all
 *  occurrences can be replaced (the growth occurrences*delta at most
 *  EQP_MAXGROWTH, each clause at most EQP_MAXSIZE nodes after). A rewritten
 *  clause has the history of a simplification from the clause before it
 *  and the definition, and keeps its role; a rewritten clause with a
 *  literal t = t is removed. The passes repeat (at most EQP_MAXPASSES)
 *  while a definition applies. Not for more than EQP_MAXCLAUSES clauses.
 *  eq_unfold 2: also no curried definition (n at least 2, the right side
 *  h(...) with the binary h at the top of an argument), the growth at most
 *  EQP_MAXDELTA2 and EQP_MAXGROWTH2, at most EQP_MAXREWR2 clauses rewritten
 *  by one definition and EQP_MAXTOTAL2 in all.
 *
 *  flatten_goal 1 or 2: in a goal clause (a negated conjecture, no answer
 *  literal) each ground compound subterm t gets, bottom-up, a new constant
 *  $gfK and the unit equation t = $gfK, an axiom with the history of an
 *  introduced definition. Equal subterms share one constant; at most
 *  EQP_MAXDEFS definitions. 1: the goal clauses stay (E's goal definitions);
 *  2: they are also replaced by the folded ones (Twee's flattened goal), each
 *  with the history of a simplification from the goal clause and the
 *  definitions it uses, keeping its role.
 *
 *  ineq_split K (K at least 1): when the goal is one unit clause s != t (a
 *  negated conjecture, the only goal clause) and a side is ground with at
 *  least K symbols, the goal is replaced by two units p(t) and -p(s) with a
 *  new predicate p (the name ineq_splitN). t is the ground side; when both
 *  sides are ground, the larger by symbol count (the first side at a tie).
 *  Both units keep the role of the goal. A proof prints the definition of p
 *  as two clauses -p(X) | X = t and p(X) | X != t with the role definition;
 *  p(t) is derived from the second and -p(s) from the goal and the first.
 *  The two definition clauses are not in the search. The split runs after
 *  eq_unfold and before flatten_goal: with flatten_goal the ground compound
 *  subterms of p(t) and -p(s) are folded as those of any goal clause.
 */

#include "rincludes.h"
#include "eqpreproc.h"

int wr_eq_unfold=0;
int wr_flatten_goal=0;
/* the key eqpre_auto (read before the input is parsed, from the top level of a
   strategy text or of -addkeys): 1 (the default) puts eq_unfold and
   flatten_goal into the automatic schedule (make_auto_guide,
   Reasoner/analyze.c); 0 leaves the schedule as it was */
int wr_eqpre_auto=1;

#define EQP_MAXDELTA 20       // the growth of a definition: size(r) - (n+1) (E's eqdef_incrlimit)
#define EQP_MAXGROWTH 200     // occurrences * delta of a definition
#define EQP_MAXSIZE 2000      // the nodes of a clause after unfolding
#define EQP_MAXCLAUSES 20000  // eq_unfold: not for more input clauses (E's eqdef_maxclauses)
#define EQP_MAXPASSES 16
#define EQP_MAXV 2000         // the variable numbers of a definition
#define EQP_MAXDEFS 2000      // flatten_goal: the definitions of a problem
#define EQP_MAXDELTA2 10      // eq_unfold 2: the growth of a definition
#define EQP_MAXGROWTH2 40     // eq_unfold 2: occurrences * delta
#define EQP_MAXREWR2 50       // eq_unfold 2: the clauses that one definition rewrites
#define EQP_MAXTOTAL2 500     // eq_unfold 2: the clauses rewritten in all

/* ---- clauses and terms ---- */

static int eqp_nlits(void* db, gptr cl) { return wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1; }
static gint eqp_atom(void* db, gptr cl, int i) { return wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,i) : encode_record(db,cl); }
static int eqp_isneg(void* db, gptr cl, int i) { return wg_rec_is_rule_clause(db,cl) ? wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,cl,i)) : 0; }

/* the number of subterms of a record (the symbol first, then the arguments) */
static int eqp_nsub(glb* g, gptr tp) { return get_record_len(tp)-(g->unify_firstuseterm)-(g->unify_footerlen); }
static gint eqp_sub(glb* g, gptr tp, int i) { return tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i]; }

/* a symbol of the user: a URI whose name does not start with $ */
static int eqp_usersym(glb* g, gint s) {
  char* name;
  if (isvar(s) || isdatarec(s) || wg_get_encoded_type(g->db,s)!=WG_URITYPE) return 0;
  name=wg_decode_uri(g->db,s);
  return name && name[0] && name[0]!='$';
}

/* a symbol that flatten_goal leaves alone: a $ name other than $sk and $gf */
static int eqp_builtin(glb* g, gint s) {
  char* name;
  if (wg_get_encoded_type(g->db,s)!=WG_URITYPE) return 0;
  name=wg_decode_uri(g->db,s);
  return name && name[0]=='$' && strncmp(name,"$sk",3) && strncmp(name,"$gf",3);
}

/* the nodes of a term: a symbol, a constant or a variable is one node */
static long eqp_size(glb* g, gint t) {
  gptr tp; int i, n; long s=1;
  if (!isdatarec(t)) return 1;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  for(i=1;i<n;i++) s+=eqp_size(g,eqp_sub(g,tp,i));
  return s;
}

/* 1 when s occurs in t (also as the symbol of a record) */
static int eqp_occurs(glb* g, gint s, gint t) {
  gptr tp; int i, n;
  if (t==s) return 1;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  for(i=0;i<n;i++) if (eqp_occurs(g,s,eqp_sub(g,tp,i))) return 1;
  return 0;
}

/* 1 when t has a variable */
static int eqp_hasvar(glb* g, gint t) {
  gptr tp; int i, n;
  if (isvar(t)) return 1;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  for(i=1;i<n;i++) if (eqp_hasvar(g,eqp_sub(g,tp,i))) return 1;
  return 0;
}

/* equal terms: the same gint, or records with equal subterms */
static int eqp_equal(glb* g, gint x, gint y) {
  gptr xp, yp; int i, n;
  if (x==y) return 1;
  if (!isdatarec(x) || !isdatarec(y)) return 0;
  xp=decode_record(g->db,x); yp=decode_record(g->db,y);
  n=eqp_nsub(g,xp);
  if (n!=eqp_nsub(g,yp)) return 0;
  for(i=0;i<n;i++) if (!eqp_equal(g,eqp_sub(g,xp,i),eqp_sub(g,yp,i))) return 0;
  return 1;
}

/* a new record with the header of tp and n subterms (the symbol first) */
static gptr eqp_newrec(glb* g, gptr tp, int n, int isatom) {
  gptr rp=(isatom ? wr_create_atom(g,n) : wr_create_term(g,n));
  int i;
  if (!rp) return NULL;
  if (tp) for(i=RECORD_HEADER_GINTS; i<RECORD_HEADER_GINTS+(g->unify_firstuseterm); i++) rp[i]=tp[i];
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  return rp;
}

/* sets the subterm i of the new atom or term rp to v */
static int eqp_setsub(glb* g, gptr rp, int i, gint v, int isatom) {
  return isatom ? wr_set_atom_subterm(g,rp,i,v) : wr_set_term_subterm(g,rp,i,v);
}

/* a copy of a term as new records */
static gint eqp_copy(glb* g, gint t, int isatom) {
  gptr tp, rp; int i, n; gint v;
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  rp=eqp_newrec(g,tp,n,isatom);
  if (!rp) return WG_ILLEGAL;
  for(i=0;i<n;i++) {
    v=(i ? eqp_copy(g,eqp_sub(g,tp,i),0) : eqp_sub(g,tp,i));
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    eqp_setsub(g,rp,i,v,isatom);
  }
  return encode_record(g->db,rp);
}

/* the role field of the history of a clause (0: none) */
static gint eqp_priority(glb* g, gptr cl) {
  gint h=wr_get_history(g,cl);
  if (!h || !isdatarec(h)) return 0;
  return wr_get_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS);
}

/* the history of a simplification of cl by the clauses of defs (n of them);
   the step keeps the role of cl */
static gint eqp_simp_history(glb* g, gptr cl, gptr* defs, int n) {
  gint *vec, h, prio;
  int i;
  vec=(gint*)sys_malloc(sizeof(gint)*(n+2));
  if (!vec) return 0;
  vec[0]=n+2; vec[1]=n+2;
  for(i=0;i<n;i++) vec[i+2]=(gint)(defs[i]);
  h=wr_build_simplify_history(g,cl,NULL,vec);
  sys_free(vec);
  prio=eqp_priority(g,cl);
  if (h && isdatarec(h) && prio) wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,prio);
  return h;
}

/* the clauses of the list in an array (*n of them); NULL when there is no memory */
static gptr* eqp_clauses(void* db, long* n) {
  gint cell; gcell* cellptr; gptr* cls; long k=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (cellptr->car) k++;
  }
  cls=(gptr*)sys_malloc(sizeof(gptr)*(k+1));
  if (!cls) return NULL;
  k=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (cellptr->car) cls[k++]=offsettoptr(db,cellptr->car);
  }
  *n=k;
  return cls;
}

/* the list from the array: the clauses in the same order, NULL ones removed */
static void eqp_store(void* db, gptr* cls, long n) {
  gint cell, prev=0; gcell* cellptr; long i=0, removed=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    if (i<n && !cls[i]) {
      if (prev) ((gcell*)offsettoptr(db,prev))->cdr=cellptr->cdr;
      else (dbmemsegh(db)->clauselist)=cellptr->cdr;
      removed++;
    } else {
      if (i<n) cellptr->car=ptrtooffset(db,cls[i]);
      prev=cell;
    }
    i++;
  }
  (dbmemsegh(db)->cl_count)-=removed;
  if ((dbmemsegh(db)->cl_count)<0) (dbmemsegh(db)->cl_count)=0;
}

/* a new clause at the head of the list; 0 when there is no memory */
static int eqp_push(void* db, gptr cl) {
  gint nc=alloc_listcell(db);
  gcell* cp;
  if (!nc) return 0;
  cp=(gcell*)offsettoptr(db,nc);
  cp->car=ptrtooffset(db,cl); cp->cdr=(dbmemsegh(db)->clauselist);
  (dbmemsegh(db)->clauselist)=nc; (dbmemsegh(db)->cl_count)++;
  return 1;
}

/* ---- a table of symbols by gint (open addressing) ---- */

typedef struct { gint sym; int arity; long occ; int bad; } eqp_symrow;
typedef struct { eqp_symrow* rows; long size; } eqp_symtab;

/* the row of the symbol s; with add a new row when there is none, else
   NULL. The table has room for every symbol: the caller makes it large
   enough, and the loop needs a free row. */
static eqp_symrow* eqp_row(eqp_symtab* t, gint s, int add) {
  // a 64-bit multiplicative hash also where unsigned long has 32 bits (the wasm build)
  long i=(long)((((unsigned long long)s)*0x9E3779B97F4A7C15ULL)>>40)&(t->size-1);
  while(t->rows[i].sym) {
    if (t->rows[i].sym==s) return &(t->rows[i]);
    i=(i+1)&(t->size-1);
  }
  if (!add) return NULL;
  t->rows[i].sym=s; t->rows[i].arity=-1; t->rows[i].occ=0; t->rows[i].bad=0;
  return &(t->rows[i]);
}

/* count a symbol with its arity; a second arity or a use as a predicate makes it bad */
static void eqp_count(eqp_symtab* t, gint s, int arity, int ispred) {
  eqp_symrow* r=eqp_row(t,s,1);
  if (ispred) { r->bad=1; return; }
  if (r->arity<0) r->arity=arity;
  else if (r->arity!=arity) r->bad=1;
  r->occ++;
}

/* counts the function symbols and the URI constants of x into t */
static void eqp_count_term(glb* g, eqp_symtab* t, gint x) {
  gptr tp; int i, n;
  if (isvar(x)) return;
  if (!isdatarec(x)) {
    if (wg_get_encoded_type(g->db,x)==WG_URITYPE) eqp_count(t,x,0,0);
    return;
  }
  tp=decode_record(g->db,x); n=eqp_nsub(g,tp);
  eqp_count(t,eqp_sub(g,tp,0),n-1,0);
  for(i=1;i<n;i++) eqp_count_term(g,t,eqp_sub(g,tp,i));
}

/* counts the symbols of cl into t; a predicate symbol is marked bad */
static void eqp_count_clause(glb* g, eqp_symtab* t, gptr cl) {
  void* db=g->db; gint atom; gptr ap; int i, j, m, n;
  m=eqp_nlits(db,cl);
  for(i=0;i<m;i++) {
    atom=eqp_atom(db,cl,i);
    if (!isdatarec(atom)) continue;
    ap=decode_record(db,atom); n=eqp_nsub(g,ap);
    if (!wr_equality_atom(g,atom)) eqp_count(t,eqp_sub(g,ap,0),n-1,1);
    for(j=1;j<n;j++) eqp_count_term(g,t,eqp_sub(g,ap,j));
  }
}

/* the symbols of a clause into the set t (a table used as a set) */
static void eqp_mark_term(glb* g, eqp_symtab* t, gint x) {
  gptr tp; int i, n;
  if (isvar(x)) return;
  if (!isdatarec(x)) { eqp_row(t,x,1); return; }
  tp=decode_record(g->db,x); n=eqp_nsub(g,tp);
  for(i=0;i<n;i++) eqp_mark_term(g,t,eqp_sub(g,tp,i));
}

/* adds every symbol of cl to t */
static void eqp_mark_clause(glb* g, eqp_symtab* t, gptr cl) {
  int i, m=eqp_nlits(g->db,cl);
  for(i=0;i<m;i++) eqp_mark_term(g,t,eqp_atom(g->db,cl,i));
}

/* ---- eq_unfold ---- */

/* the definition in use: f with arity n, the variables of the left side
   (xs), the right side r, the occurrences of each Xi in r (mult) and the
   other nodes of r (rnodes) */
typedef struct {
  gint f; int n; gint r;
  int xs[256];
  long mult[256]; long rnodes;
} eqp_def;

static gint eqp_subst[EQP_MAXV]; // the arguments for the variables of the definition

/* the nodes of r and of each Xi in r */
static void eqp_rcount(glb* g, eqp_def* d, gint t) {
  gptr tp; int i, n;
  if (isvar(t)) {
    for(i=0;i<d->n;i++) if (d->xs[i]==decode_var(t)) { d->mult[i]++; return; }
    return;
  }
  d->rnodes++;
  if (!isdatarec(t)) return;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  for(i=1;i<n;i++) eqp_rcount(g,d,eqp_sub(g,tp,i));
}

/* the nodes of t after the unfolding of d; stops counting above EQP_MAXSIZE */
static long eqp_usize(glb* g, eqp_def* d, gint t) {
  gptr tp; int i, n; long s;
  if (!isdatarec(t)) return (d->n==0 && t==d->f) ? d->rnodes : 1;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  if (eqp_sub(g,tp,0)==d->f && n-1==d->n) {
    s=d->rnodes;
    for(i=0;i<d->n && s<=EQP_MAXSIZE;i++) s+=d->mult[i]*eqp_usize(g,d,eqp_sub(g,tp,i+1));
    return s;
  }
  s=1;
  for(i=1;i<n && s<=EQP_MAXSIZE;i++) s+=eqp_usize(g,d,eqp_sub(g,tp,i));
  return s;
}

/* r with the arguments of eqp_subst for its variables, as new records */
static gint eqp_inst(glb* g, gint t) {
  gptr tp, rp; int i, n, idx; gint v;
  if (isvar(t)) {
    idx=decode_var(t);
    if (idx<0 || idx>=EQP_MAXV || !eqp_subst[idx]) return WG_ILLEGAL;
    return eqp_copy(g,eqp_subst[idx],0);
  }
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  rp=eqp_newrec(g,tp,n,0);
  if (!rp) return WG_ILLEGAL;
  eqp_setsub(g,rp,0,eqp_sub(g,tp,0),0);
  for(i=1;i<n;i++) {
    v=eqp_inst(g,eqp_sub(g,tp,i));
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    eqp_setsub(g,rp,i,v,0);
  }
  return encode_record(g->db,rp);
}

/* t with every occurrence of f unfolded by d, bottom-up, as new records */
static gint eqp_unfold_term(glb* g, eqp_def* d, gint t, int isatom) {
  gptr tp, rp; int i, n; gint v, *args;
  if (!isdatarec(t)) return (d->n==0 && t==d->f && !isatom) ? d->r : t;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  if (!isatom && eqp_sub(g,tp,0)==d->f && n-1==d->n) {
    args=(gint*)sys_malloc(sizeof(gint)*(d->n+1));
    if (!args) return WG_ILLEGAL;
    for(i=0;i<d->n;i++) {
      args[i]=eqp_unfold_term(g,d,eqp_sub(g,tp,i+1),0);
      if (args[i]==WG_ILLEGAL) { sys_free(args); return WG_ILLEGAL; }
    }
    for(i=0;i<d->n;i++) eqp_subst[d->xs[i]]=args[i];
    v=eqp_inst(g,d->r);
    for(i=0;i<d->n;i++) eqp_subst[d->xs[i]]=0;
    sys_free(args);
    return v;
  }
  rp=eqp_newrec(g,tp,n,isatom);
  if (!rp) return WG_ILLEGAL;
  eqp_setsub(g,rp,0,eqp_sub(g,tp,0),isatom);
  for(i=1;i<n;i++) {
    v=eqp_unfold_term(g,d,eqp_sub(g,tp,i),0);
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    eqp_setsub(g,rp,i,v,isatom);
  }
  return encode_record(g->db,rp);
}

/* 1 when every variable of t is one of the variables xs of d */
static int eqp_vars_in(glb* g, eqp_def* d, gint t) {
  gptr tp; int i, n;
  if (isvar(t)) {
    for(i=0;i<d->n;i++) if (d->xs[i]==decode_var(t)) return 1;
    return 0;
  }
  if (!isdatarec(t)) return 1;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  for(i=1;i<n;i++) if (!eqp_vars_in(g,d,eqp_sub(g,tp,i))) return 0;
  return 1;
}

/* the growth of the definition d: size(r) - (n+1) */
static long eqp_delta(eqp_def* d) {
  long s=d->rnodes; int i;
  for(i=0;i<d->n;i++) s+=d->mult[i];
  return s-(d->n+1);
}

/* eq_unfold 2, rule A: r is h(...) with h binary and an argument h(...) (a
   nested application spine, as happ(happ(c,X0),X1) of curried input) */
static int eqp_spine(glb* g, gint r) {
  gptr rp, ap; int i; gint h, a;
  if (!isdatarec(r)) return 0;
  rp=decode_record(g->db,r);
  if (eqp_nsub(g,rp)!=3) return 0;
  h=eqp_sub(g,rp,0);
  for(i=1;i<3;i++) {
    a=eqp_sub(g,rp,i);
    if (!isdatarec(a)) continue;
    ap=decode_record(g->db,a);
    if (eqp_sub(g,ap,0)==h) return 1;
  }
  return 0;
}

/* 1 when the positive unit equation l = r is a definition of the symbol of
   l (the conditions of eq_unfold; mode 2 also rule A and the growth of rule B); fills d */
static int eqp_is_def(glb* g, eqp_symtab* t, gint l, gint r, eqp_def* d, int mode) {
  gptr lp; int i, j, n, x; eqp_symrow* row;
  if (isvar(l)) return 0;
  if (!isdatarec(l)) {
    // a constant c = d of two constants
    if (!eqp_usersym(g,l) || isvar(r) || isdatarec(r) || r==l) return 0;
    d->f=l; d->n=0;
  } else {
    lp=decode_record(g->db,l); n=eqp_nsub(g,lp)-1;
    if (n<1 || n>256 || !eqp_usersym(g,eqp_sub(g,lp,0))) return 0;
    d->f=eqp_sub(g,lp,0); d->n=n;
    for(i=0;i<n;i++) {
      gint a=eqp_sub(g,lp,i+1);
      if (!isvar(a)) return 0;
      x=decode_var(a);
      if (x<0 || x>=EQP_MAXV) return 0;
      for(j=0;j<i;j++) if (d->xs[j]==x) return 0;
      d->xs[i]=x;
    }
  }
  if (eqp_occurs(g,d->f,r) || !eqp_vars_in(g,d,r)) return 0;
  d->r=r; d->rnodes=0;
  for(i=0;i<d->n;i++) d->mult[i]=0;
  eqp_rcount(g,d,r);
  row=eqp_row(t,d->f,0);
  if (!row || row->bad || row->arity!=d->n) return 0;
  if (eqp_delta(d)>(mode==2 ? EQP_MAXDELTA2 : EQP_MAXDELTA)) return 0;
  if (mode==2 && d->n>=2 && eqp_spine(g,r)) return 0;
  return 1;
}

/* eq_unfold with the value mode (1 or 2) on the clause list of the
   database (see the top of the file); the counts go to st. Returns the
   number of the definitions found (used or not), -1 on no memory. */
int wr_cnf_eq_unfold(glb* g, void* db, gint eqsymb, int mode, wr_eqp_stats* st) {
  gptr *cls=NULL, *newcls=NULL, cl;
  char* modified=NULL;
  long ncl, i, j, pass, size;
  int applied;
  eqp_symtab tab={NULL,0}, touched={NULL,0};
  eqp_def* d=NULL;
  UNUSED(eqsymb);
  d=(eqp_def*)sys_malloc(sizeof(eqp_def));
  if (!d) return -1;
  for(i=0;i<EQP_MAXV;i++) eqp_subst[i]=0;
  // the passes: each counts the symbols once; a definition whose symbol a
  // change of this pass touched waits for the next pass (touched); the passes
  // end when one applies no definition
  for(pass=0; pass<EQP_MAXPASSES; pass++) {
    cls=eqp_clauses(db,&ncl);
    if (!cls) break;
    if (ncl>EQP_MAXCLAUSES || ncl<1) { sys_free(cls); cls=NULL; break; }
    newcls=(gptr*)sys_malloc(sizeof(gptr)*(ncl+1));
    modified=(char*)sys_malloc(ncl+1);
    // the symbols: one row per distinct symbol, at most the nodes of the clauses
    size=0;
    for(i=0;i<ncl;i++) { int m=eqp_nlits(db,cls[i]), k; for(k=0;k<m;k++) size+=eqp_size(g,eqp_atom(db,cls[i],k)); }
    for(tab.size=64; tab.size<2*size+64; tab.size*=2);
    touched.size=tab.size;
    tab.rows=(eqp_symrow*)sys_malloc(sizeof(eqp_symrow)*tab.size);
    touched.rows=(eqp_symrow*)sys_malloc(sizeof(eqp_symrow)*touched.size);
    if (!newcls || !modified || !tab.rows || !touched.rows) {
      sys_free(cls);
      if (newcls) sys_free(newcls);
      if (modified) sys_free(modified);
      if (tab.rows) sys_free(tab.rows);
      if (touched.rows) sys_free(touched.rows);
      sys_free(d);
      return -1;
    }
    memset(tab.rows,0,sizeof(eqp_symrow)*tab.size);
    memset(touched.rows,0,sizeof(eqp_symrow)*touched.size);
    memset(modified,0,ncl+1);
    for(i=0;i<ncl;i++) eqp_count_clause(g,&tab,cls[i]);
    applied=0;
    // a candidate: a positive unit equation, not a goal, with a side f(X1..Xn)
    // that is a definition of the other side (eqp_is_def)
    for(i=0;i<ncl;i++) {
      gint atom, a, b; gptr ap; int o, found=0; long occ, delta;
      cl=cls[i];
      if (!cl || modified[i]) continue;
      if (eqp_nlits(db,cl)!=1 || eqp_isneg(db,cl,0)) continue;
      atom=eqp_atom(db,cl,0);
      if (!isdatarec(atom) || !wr_equality_atom(g,atom) || wr_answer_lit(g,atom)) continue;
      if (wr_cl_is_goal(g,cl)) continue;
      ap=decode_record(db,atom);
      a=eqp_sub(g,ap,1); b=eqp_sub(g,ap,2);
      for(o=0;o<2 && !found;o++) {
        if (eqp_is_def(g,&tab,(o ? b : a),(o ? a : b),d,mode) && !eqp_row(&touched,d->f,0)) found=1;
      }
      if (!found) continue;
      occ=eqp_row(&tab,d->f,0)->occ-1; // without the left side of the definition
      delta=eqp_delta(d);
      if (occ==0) {
        // no other occurrence: the definition is removed
        cls[i]=NULL; modified[i]=1;
        eqp_row(&touched,d->f,1);
        st->unused++; applied++;
        continue;
      }
      // the growth: the other occurrences times the size gain of one unfolding
      if (occ*(delta>0 ? delta : 0)>(mode==2 ? EQP_MAXGROWTH2 : EQP_MAXGROWTH)) continue;
      // the sizes after unfolding: every clause or none
      {
        int ok=1, m, l; long nrw=0;
        for(j=0;j<ncl && ok;j++) {
          long s=0;
          if (j==i || !cls[j]) { newcls[j]=NULL; continue; }
          m=eqp_nlits(db,cls[j]);
          for(l=0;l<m;l++) if (eqp_occurs(g,d->f,eqp_atom(db,cls[j],l))) break;
          if (l==m) { newcls[j]=NULL; continue; }
          if (modified[j]) { ok=0; break; } // changed in this pass: the counts are not exact
          for(l=0;l<m && s<=EQP_MAXSIZE;l++) s+=eqp_usize(g,d,eqp_atom(db,cls[j],l));
          if (s>EQP_MAXSIZE || m>=MAX_CLAUSE_LEN) ok=0;
          newcls[j]=cls[j]; // to be rewritten
          nrw++;
        }
        if (ok && mode==2 && (nrw>EQP_MAXREWR2 || st->rewritten+nrw>EQP_MAXTOTAL2)) ok=0; // rules B and C
        if (!ok) continue;
      }
      // the rewritten clauses
      {
        int ok=1, m, l, taut;
        gptr defs[1];
        defs[0]=cl;
        for(j=0;j<ncl && ok;j++) {
          gptr nrec; gint na;
          if (!newcls[j]) continue;
          m=eqp_nlits(db,cls[j]);
          nrec=wr_create_rule_clause(g,m);
          if (!nrec) { ok=0; break; }
          taut=0;
          for(l=0;l<m;l++) {
            na=eqp_unfold_term(g,d,eqp_atom(db,cls[j],l),1);
            if (na==WG_ILLEGAL) { ok=0; break; }
            wr_set_rule_clause_atom_meta(g,nrec,l,(eqp_isneg(db,cls[j],l) ? ATOM_META_NEG : 0));
            wr_set_rule_clause_atom(g,nrec,l,na);
            if (!eqp_isneg(db,cls[j],l) && wr_equality_atom(g,na)) {
              gptr np=decode_record(db,na);
              if (eqp_equal(g,eqp_sub(g,np,1),eqp_sub(g,np,2))) taut=1;
            }
          }
          if (!ok) break;
          wr_set_history(g,nrec,eqp_simp_history(g,cls[j],defs,1));
          newcls[j]=(taut ? NULL : nrec);
          if (taut) st->tautologies++;
        }
        if (!ok) {
          // no memory: nothing is changed (the new records stay unused)
          sys_free(cls); sys_free(newcls); sys_free(modified); sys_free(tab.rows); sys_free(touched.rows); sys_free(d);
          return -1;
        }
        // the new clauses in place of the old ones; their symbols are touched
        eqp_row(&touched,d->f,1);
        for(j=0;j<ncl;j++) {
          if (j==i || !cls[j]) continue;
          m=eqp_nlits(db,cls[j]);
          for(l=0;l<m;l++) if (eqp_occurs(g,d->f,eqp_atom(db,cls[j],l))) break;
          if (l==m) continue;
          eqp_mark_clause(g,&touched,cls[j]);
          if (newcls[j]) eqp_mark_clause(g,&touched,newcls[j]);
          cls[j]=newcls[j]; modified[j]=1;
          st->rewritten++;
        }
        cls[i]=NULL; modified[i]=1;
        st->defs++; applied++;
      }
    }
    eqp_store(db,cls,ncl);
    sys_free(cls); sys_free(newcls); sys_free(modified); sys_free(tab.rows); sys_free(touched.rows);
    cls=NULL; newcls=NULL; modified=NULL; tab.rows=NULL; touched.rows=NULL;
    if (!applied) break;
  }
  sys_free(d);
  return st->defs+st->unused;
}

/* ---- flatten_goal ---- */

typedef struct {
  gint key[EQP_MAXDEFS];   // the ground subterm
  gint sym[EQP_MAXDEFS];   // its constant $gfK
  gptr def[EQP_MAXDEFS];   // the definition clause
  int n;
  long next;               // the number of the next $gfK
  int mode;
  gint eqsymb;
  void* db;
  gptr used[EQP_MAXDEFS];  // the definitions used by the goal clause in work
  int nused;
} eqp_flat;


/* notes that the goal clause in work uses the definition def, once */
static void eqp_use(eqp_flat* fl, gptr def) {
  int i;
  for(i=0;i<fl->nused;i++) if (fl->used[i]==def) return;
  if (fl->nused<EQP_MAXDEFS) fl->used[fl->nused++]=def;
}

/* 1 when t has a subterm that flatten_goal replaces: a ground compound term
   (no record is made before this check, so a goal clause with nothing to
   fold leaves the database as it was) */
static int eqp_flat_cand(glb* g, gint t) {
  gptr tp; int i, n;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  if (eqp_builtin(g,eqp_sub(g,tp,0))) return 0;
  for(i=1;i<n;i++) if (eqp_flat_cand(g,eqp_sub(g,tp,i))) return 1;
  return !eqp_hasvar(g,t);
}

/* t flattened bottom-up: a new term (records), WG_ILLEGAL when there is no memory */
static gint eqp_flatten(glb* g, eqp_flat* fl, gint t, wr_eqp_stats* st) {
  gptr tp, rp; int i, n, k; gint v, tflat, key, sym, gf;
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  if (eqp_builtin(g,eqp_sub(g,tp,0))) return eqp_copy(g,t,0);
  rp=eqp_newrec(g,tp,n,0);
  if (!rp) return WG_ILLEGAL;
  eqp_setsub(g,rp,0,eqp_sub(g,tp,0),0);
  for(i=1;i<n;i++) {
    v=eqp_flatten(g,fl,eqp_sub(g,tp,i),st);
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    eqp_setsub(g,rp,i,v,0);
  }
  tflat=encode_record(g->db,rp);
  if (eqp_hasvar(g,tflat)) return tflat; // only ground subterms
  key=tflat;
  for(k=0;k<fl->n;k++) {
    if (eqp_equal(g,fl->key[k],key)) {
      eqp_use(fl,fl->def[k]);
      return fl->sym[k];
    }
  }
  if (fl->n>=EQP_MAXDEFS) return tflat;
  {
    // a new symbol $gfK and its definition key = $gfK(V0,...)
    char name[40]; gptr ap, dcl; gint rhs, lhs;
    snprintf(name,39,"$gf%ld",fl->next++);
    sym=wg_encode_uri(fl->db,name,NULL);
    if (!sym) return WG_ILLEGAL;
    rhs=sym;
    lhs=eqp_copy(g,key,0);
    if (rhs==WG_ILLEGAL || lhs==WG_ILLEGAL) return WG_ILLEGAL;
    ap=eqp_newrec(g,NULL,3,1);
    if (!ap) return WG_ILLEGAL;
    eqp_setsub(g,ap,0,fl->eqsymb,1);
    eqp_setsub(g,ap,1,lhs,1);
    eqp_setsub(g,ap,2,rhs,1);
    dcl=wr_create_rule_clause(g,1);
    if (!dcl) return WG_ILLEGAL;
    wr_set_rule_clause_atom_meta(g,dcl,0,0);
    wr_set_rule_clause_atom(g,dcl,0,encode_record(g->db,ap));
    wr_set_history(g,dcl,wr_build_goaldef_history(g));
    if (!eqp_push(fl->db,dcl)) return WG_ILLEGAL;
    fl->key[fl->n]=key; fl->sym[fl->n]=sym; fl->def[fl->n]=dcl; fl->n++;
    st->gdefs++;
    eqp_use(fl,dcl);
    gf=sym;
    return gf;
  }
}

/* the number after $gf of the existing symbols $gfK, so that a new one is new */
static long eqp_gf_next(void* db) {
  gint cell, uri; gcell* cellptr; long next=0, k; char* s;
  for(cell=(dbmemsegh(db)->urilist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    uri=cellptr->car;
    s=wg_decode_uri(db,uri);
    if (s && !strncmp(s,"$gf",3) && s[3]>='0' && s[3]<='9') {
      k=atol(s+3);
      if (k>=next) next=k+1;
    }
  }
  return next;
}

/* 1 when flatten_goal has something to fold in the clause list of the
   database: a goal clause without an answer literal with a ground compound
   subterm in an argument of an atom (the check of wr_cnf_flatten_goal). No
   allocation. */
int wr_eqp_has_flat_cand(glb* g, void* db) {
  gint cell, atom;
  gcell* cellptr;
  gptr cl, ap;
  int m, l, k, n;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    if (!wr_cl_is_goal(g,cl)) continue;
    m=eqp_nlits(db,cl);
    for(l=0;l<m;l++) if (wr_answer_lit(g,eqp_atom(db,cl,l))) break;
    if (l<m) continue;
    for(l=0;l<m;l++) {
      atom=eqp_atom(db,cl,l);
      if (!isdatarec(atom)) continue;
      ap=decode_record(db,atom); n=eqp_nsub(g,ap);
      for(k=1;k<n;k++) if (eqp_flat_cand(g,eqp_sub(g,ap,k))) return 1;
    }
  }
  return 0;
}

/* flatten_goal with the value mode (1 or 2) on the clause list of the
   database (see the top of the file); the counts go to st, and with syms
   the new constants to *syms (memory of the caller to free) and *nsyms.
   Returns the number of the goal clauses folded, -1 on no memory. */
int wr_cnf_flatten_goal(glb* g, void* db, gint eqsymb, int mode, wr_eqp_stats* st, gint** syms, int* nsyms) {
  gptr *cls, cl, nrec;
  long ncl, i;
  int m, l, changed;
  gint atom, na;
  eqp_flat* fl;
  cls=eqp_clauses(db,&ncl);
  if (!cls) return -1;
  fl=(eqp_flat*)sys_malloc(sizeof(eqp_flat));
  if (!fl) { sys_free(cls); return -1; }
  fl->n=0; fl->mode=mode; fl->eqsymb=eqsymb; fl->db=db;
  fl->next=eqp_gf_next(db);
  // the goal clauses without an answer literal. changed -1: no memory in a
  // clause; the loop ends there and the clauses folded before it stay
  for(i=0;i<ncl;i++) {
    cl=cls[i];
    if (!wr_cl_is_goal(g,cl)) continue;
    m=eqp_nlits(db,cl);
    for(l=0;l<m;l++) if (wr_answer_lit(g,eqp_atom(db,cl,l))) break;
    if (l<m) continue;
    // nothing to fold: no record is made
    for(l=0;l<m;l++) {
      gptr ap; int k, n;
      atom=eqp_atom(db,cl,l);
      if (!isdatarec(atom)) continue;
      ap=decode_record(db,atom); n=eqp_nsub(g,ap);
      for(k=1;k<n;k++) if (eqp_flat_cand(g,eqp_sub(g,ap,k))) break;
      if (k<n) break;
    }
    if (l==m) continue;
    // the atoms: the arguments of each are flattened
    fl->nused=0; changed=0;
    nrec=NULL;
    if (mode==2) { nrec=wr_create_rule_clause(g,m); if (!nrec) break; } // mode 1 keeps the goal clause
    for(l=0;l<m;l++) {
      gptr ap, rp; int k, n;
      atom=eqp_atom(db,cl,l);
      if (!isdatarec(atom)) { na=atom; }
      else {
        ap=decode_record(db,atom); n=eqp_nsub(g,ap);
        rp=eqp_newrec(g,ap,n,1);
        if (!rp) { changed=-1; break; }
        eqp_setsub(g,rp,0,eqp_sub(g,ap,0),1);
        for(k=1;k<n;k++) {
          gint v=eqp_flatten(g,fl,eqp_sub(g,ap,k),st);
          if (v==WG_ILLEGAL) { changed=-1; break; }
          eqp_setsub(g,rp,k,v,1);
        }
        if (changed<0) break;
        na=encode_record(db,rp);
      }
      if (nrec) {
        wr_set_rule_clause_atom_meta(g,nrec,l,(eqp_isneg(db,cl,l) ? ATOM_META_NEG : 0));
        wr_set_rule_clause_atom(g,nrec,l,na);
      }
    }
    if (changed<0) break;
    if (!fl->nused) continue; // nothing folded: the goal clause stays
    st->gfolded++;
    if (mode==1) continue; // mode 1: the definitions only, the goal clause stays
    wr_set_history(g,nrec,eqp_simp_history(g,cl,fl->used,fl->nused));
    cls[i]=nrec;
  }
  // the folded goal clauses in place of the old ones (the definitions are at the head of the list)
  {
    gint cell; gcell* cellptr; long k=0, skip=fl->n;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      if (skip>0) { skip--; continue; }
      if (k<ncl) cellptr->car=ptrtooffset(db,cls[k]);
      k++;
    }
  }
  if (syms && nsyms) {
    // the new symbols $gfK (for the query symbols of conj_sym_weight)
    *nsyms=0; *syms=NULL;
    if (fl->n) {
      *syms=(gint*)sys_malloc(sizeof(gint)*fl->n);
      if (*syms) { for(i=0;i<fl->n;i++) (*syms)[i]=fl->sym[i]; *nsyms=fl->n; }
    }
  }
  sys_free(fl); sys_free(cls);
  return st->gfolded;
}

/* ---- ineq_split ---- */

/* the number after ineq_split of the existing symbols ineq_splitN, so that a new one is new */
static long eqp_is_next(void* db) {
  gint cell, uri; gcell* cellptr; long next=0, k; char* s;
  for(cell=(dbmemsegh(db)->urilist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    uri=cellptr->car;
    s=wg_decode_uri(db,uri);
    if (s && !strncmp(s,"ineq_split",10) && s[10]>='0' && s[10]<='9') {
      k=atol(s+10);
      if (k>=next) next=k+1;
    }
  }
  return next;
}

/* an atom psym(arg), a new record */
static gint eqp_patom(glb* g, gint psym, gint arg) {
  gptr ap=eqp_newrec(g,NULL,2,1);
  if (!ap) return WG_ILLEGAL;
  eqp_setsub(g,ap,0,psym,1);
  eqp_setsub(g,ap,1,arg,1);
  return encode_record(g->db,ap);
}

/* an atom x = y, a new record */
static gint eqp_eqatom(glb* g, gint eqsymb, gint x, gint y) {
  gptr ap=eqp_newrec(g,NULL,3,1);
  if (!ap) return WG_ILLEGAL;
  eqp_setsub(g,ap,0,eqsymb,1);
  eqp_setsub(g,ap,1,x,1);
  eqp_setsub(g,ap,2,y,1);
  return encode_record(g->db,ap);
}

/* a rule clause of n literals (n 1 or 2): the atoms a[i], negative when neg[i] */
static gptr eqp_ruleclause(glb* g, int n, gint* a, int* neg) {
  gptr cl; int i;
  for(i=0;i<n;i++) if (a[i]==WG_ILLEGAL) return NULL;
  cl=wr_create_rule_clause(g,n);
  if (!cl) return NULL;
  for(i=0;i<n;i++) {
    wr_set_rule_clause_atom_meta(g,cl,i,(neg[i] ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,cl,i,a[i]);
  }
  return cl;
}

/* the split of the goal (see the top of the file); 1 when the goal was split,
   0 when not, -1 when there is no memory */
int wr_cnf_ineq_split(glb* g, void* db, gint eqsymb, int k, wr_eqp_stats* st) {
  gint cell, goalcell=0, atom, s, t, psym, var, a[2];
  gcell* cellptr;
  gptr cl, goal=NULL, ap, def1, def2, upos, uneg;
  int ngoals=0, sg, tg, neg[2];
  long ss, ts;
  char name[40];
  if (k<1) return 0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    if (!wr_cl_is_goal(g,cl)) continue;
    ngoals++; goal=cl; goalcell=cell;
  }
  if (ngoals!=1 || !goal) return 0;
  if (eqp_nlits(db,goal)!=1 || !eqp_isneg(db,goal,0)) return 0;
  atom=eqp_atom(db,goal,0);
  if (!isdatarec(atom) || wr_answer_lit(g,atom)) return 0;
  ap=decode_record(db,atom);
  if (eqp_nsub(g,ap)!=3 || eqp_sub(g,ap,0)!=eqsymb) return 0;
  s=eqp_sub(g,ap,1); t=eqp_sub(g,ap,2);
  sg=!eqp_hasvar(g,s); tg=!eqp_hasvar(g,t);
  ss=eqp_size(g,s); ts=eqp_size(g,t);
  // t: the ground side; both ground: the larger, the first side at a tie
  if (sg && (!tg || ss>=ts)) { gint x=s; s=t; t=x; ts=ss; }
  else if (!tg) return 0;
  if (ts<k) return 0;
  snprintf(name,39,"ineq_split%ld",eqp_is_next(db));
  psym=wg_encode_uri(db,name,NULL);
  if (!psym) return -1;
  var=wg_encode_var(db,0);
  // the definition clauses -p(X) | X = t and p(X) | X != t: for the proof print only
  a[0]=eqp_patom(g,psym,var); a[1]=eqp_eqatom(g,eqsymb,var,eqp_copy(g,t,0)); neg[0]=1; neg[1]=0;
  def1=eqp_ruleclause(g,2,a,neg);
  if (!def1) return -1;
  wr_set_history(g,def1,wr_build_ineqdef_history(g));
  a[0]=eqp_patom(g,psym,var); a[1]=eqp_eqatom(g,eqsymb,var,eqp_copy(g,t,0)); neg[0]=0; neg[1]=1;
  def2=eqp_ruleclause(g,2,a,neg);
  if (!def2) return -1;
  wr_set_history(g,def2,wr_build_ineqdef_history(g));
  // p(t) from the second definition clause, with the role of the goal
  a[0]=eqp_patom(g,psym,eqp_copy(g,t,0)); neg[0]=0;
  upos=eqp_ruleclause(g,1,a,neg);
  if (!upos) return -1;
  { gint h=eqp_simp_history(g,def2,NULL,0), prio=eqp_priority(g,goal);
    if (h && isdatarec(h) && prio) wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,prio);
    wr_set_history(g,upos,h); }
  // -p(s) from the goal and the first definition clause
  a[0]=eqp_patom(g,psym,eqp_copy(g,s,0)); neg[0]=1;
  uneg=eqp_ruleclause(g,1,a,neg);
  if (!uneg) return -1;
  wr_set_history(g,uneg,eqp_simp_history(g,goal,&def1,1));
  ((gcell*)offsettoptr(db,goalcell))->car=ptrtooffset(db,uneg);
  if (!eqp_push(db,upos)) return -1;
  st->isplit=1;
  return 1;
}

/* ---- -clausify: the keys of the top level, on the clause list ---- */

void wr_eqp_preprocess(glb* g, void* db, int print) {
  gint eqsymb;
  wr_eqp_stats st={0,0,0,0,0,0,0};
  if (!wr_eq_unfold && !wr_flatten_goal) return;
  eqsymb=wr_cnf_has_equality(g,db);
  if (!eqsymb || wr_cnf_has_arith(g,db)) return;
  if (wr_eq_unfold) {
    wr_cnf_eq_unfold(g,db,eqsymb,wr_eq_unfold,&st);
    if (print) printf("%% eq_unfold: %d defs (%d unused), %d clauses rewritten, %d tautologies removed\n",
                      st.defs+st.unused,st.unused,st.rewritten,st.tautologies);
  }
  if (wr_flatten_goal) {
    wr_cnf_flatten_goal(g,db,eqsymb,wr_flatten_goal,&st,NULL,NULL);
    if (print) printf("%% flatten_goal: %d defs, %d goal clauses %s\n",st.gdefs,st.gfolded,
                      (wr_flatten_goal==1 ? "with definitions (kept)" : "folded"));
  }
}

/* ---- the search: a clause list per triple (eq_unfold, flatten_goal, ineq_split) ----

   Before the forks, wr_eqp_prepare reads the runs of the strategy (the key of
   a run, else of the top level, else 0; -addkeys is already in the guide).
   For each triple other than (0,0,0) it makes, once, a list of cells of its
   own: a copy of the clause list, then unfolded, split and flattened.
   The clause list of the database stays as it was; the records of the
   clauses are never changed. A run takes the list of its triple
   (wr_eqp_run_list) and the new symbols of that list (wr_eqp_variant_syms).
   Nothing is made with an attached kb, without equality or with arithmetic:
   then every run takes the clause list. */

#define EQP_MAXVAR 9
typedef struct { int u, f, s; gint list; gint* syms; int nsyms; wr_eqp_stats st; } eqp_variant; // s: ineq_split
static eqp_variant eqp_vars_tab[EQP_MAXVAR];
static int eqp_nvar=0;
static int eqp_nover=0; // the triples over EQP_MAXVAR: their runs take the clause list

/* forgets the lists of the triples and frees their symbol arrays */
void wr_eqp_reset(void) {
  int i;
  for(i=0;i<eqp_nvar;i++) if (eqp_vars_tab[i].syms) sys_free(eqp_vars_tab[i].syms);
  eqp_nvar=0;
  eqp_nover=0;
}

/* the value 0, 1 or 2 of the key in obj, else dflt */
static int eqp_keyval(cJSON* obj, char* key, int dflt) {
  cJSON* it=cJSON_GetObjectItem(obj,key);
  if (it && cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<=2) return it->valueint;
  return dflt;
}

/* the key ineq_split: a number K, at least 0 */
static int eqp_splitval(cJSON* obj, int dflt) {
  cJSON* it=cJSON_GetObjectItem(obj,"ineq_split");
  if (it && cJSON_IsNumber(it) && it->valueint>=0) return it->valueint;
  return dflt;
}

/* the triples (eq_unfold, flatten_goal, ineq_split) of the runs, each once */
static void eqp_add_pair(int u, int f, int sp, int* pairs, int* np) {
  int i;
  if (!u && !f && !sp) return;
  for(i=0;i<*np;i++) if (pairs[3*i]==u && pairs[3*i+1]==f && pairs[3*i+2]==sp) return;
  if (*np<EQP_MAXVAR) { pairs[3*(*np)]=u; pairs[3*(*np)+1]=f; pairs[3*(*np)+2]=sp; (*np)++; }
  else eqp_nover++;
}

/* the triples of a run object or of an array of runs; tu, tf and ts are
   the values of the top level */
static void eqp_run_pairs(cJSON* run, int tu, int tf, int ts, int* pairs, int* np) {
  cJSON* s;
  if (cJSON_IsObject(run)) eqp_add_pair(eqp_keyval(run,"eq_unfold",tu),eqp_keyval(run,"flatten_goal",tf),
                                        eqp_splitval(run,ts),pairs,np);
  else if (cJSON_IsArray(run)) for(s=run->child; s; s=s->next) eqp_run_pairs(s,tu,tf,ts,pairs,np);
}

/* before the forks: a clause list for each triple of the strategy guide
   (see above); with print a line per list. Returns the number of lists. */
int wr_eqp_prepare(glb* g, void* db, cJSON* guide, int print) {
  int pairs[3*EQP_MAXVAR], np=0, k, tu, tf, ts;
  cJSON *runs, *r;
  gint eqsymb, head, cell, nc, last;
  gcell *cp, *lp;
  long count;
  wr_eqp_reset();
  if (!guide || !cJSON_IsObject(guide)) return 0;
  tu=eqp_keyval(guide,"eq_unfold",0); tf=eqp_keyval(guide,"flatten_goal",0); ts=eqp_splitval(guide,0);
  runs=cJSON_GetObjectItem(guide,"runs");
  if (runs && cJSON_IsArray(runs)) { for(r=runs->child; r; r=r->next) eqp_run_pairs(r,tu,tf,ts,pairs,&np); }
  else eqp_add_pair(tu,tf,ts,pairs,&np);
  if (!np) return 0;
  eqsymb=wr_cnf_has_equality(g,db);
  if (!eqsymb || wr_cnf_has_arith(g,db)) return 0;
  head=(dbmemsegh(db)->clauselist); count=(dbmemsegh(db)->cl_count);
  { // the new clauses get clause ids above those of the clause list: the SInE
    // values of a run (wr_analyze_sine) are stored by clause id
    gint maxid=-1, id;
    for(cell=head; cell; cell=cp->cdr) {
      cp=(gcell*)offsettoptr(db,cell);
      if (!(cp->car)) continue;
      id=wr_get_clid(g,offsettoptr(db,cp->car));
      if (id>maxid) maxid=id;
    }
    if ((g->local_clid_next)<=maxid) (g->local_clid_next)=maxid+1;
  }
  for(k=0;k<np;k++) {
    eqp_variant* v=&eqp_vars_tab[eqp_nvar];
    memset(v,0,sizeof(eqp_variant));
    v->u=pairs[3*k]; v->f=pairs[3*k+1]; v->s=pairs[3*k+2];
    // a copy of the list of cells, in the same order
    last=0; (dbmemsegh(db)->clauselist)=0;
    for(cell=head; cell; cell=cp->cdr) {
      cp=(gcell*)offsettoptr(db,cell);
      if (!(cp->car)) continue;
      nc=alloc_listcell(db);
      if (!nc) break;
      lp=(gcell*)offsettoptr(db,nc); lp->car=cp->car; lp->cdr=0;
      if (last) ((gcell*)offsettoptr(db,last))->cdr=nc;
      else (dbmemsegh(db)->clauselist)=nc;
      last=nc;
    }
    if (cell) break; // no memory: no more lists
    if (v->u) wr_cnf_eq_unfold(g,db,eqsymb,v->u,&(v->st));
    if (v->s) wr_cnf_ineq_split(g,db,eqsymb,v->s,&(v->st)); // after eq_unfold, before flatten_goal
    if (v->f) wr_cnf_flatten_goal(g,db,eqsymb,v->f,&(v->st),&(v->syms),&(v->nsyms));
    v->list=(dbmemsegh(db)->clauselist);
    eqp_nvar++;
    if (print) printf("%% eq_unfold %d flatten_goal %d: eq_unfold %d defs (%d unused), %d clauses rewritten, "
                      "%d tautologies removed; flatten_goal %d defs, %d goal clauses\n",v->u,v->f,
                      v->st.defs+v->st.unused,v->st.unused,v->st.rewritten,v->st.tautologies,v->st.gdefs,v->st.gfolded);
    if (print && v->s) printf("%% ineq_split %d: goal split %d\n",v->s,v->st.isplit);
  }
  (dbmemsegh(db)->clauselist)=head; (dbmemsegh(db)->cl_count)=count;
  if (print && (eqp_nover || eqp_nvar<np))
    printf("%% eq_unfold, flatten_goal, ineq_split: %d triples get no list (limit %d, %d lists made); "
           "their runs take the clause list\n",eqp_nover+np-eqp_nvar,EQP_MAXVAR,eqp_nvar);
  return eqp_nvar;
}

/* the index of the list of the run g (1..), 0 for the clause list of the database */
int wr_eqp_variant(glb* g) {
  int i;
  if (!(g->eqp_unfold) && !(g->eqp_flatten) && !(g->eqp_ineq_split)) return 0;
  for(i=0;i<eqp_nvar;i++)
    if (eqp_vars_tab[i].u==(g->eqp_unfold) && eqp_vars_tab[i].f==(g->eqp_flatten) && eqp_vars_tab[i].s==(g->eqp_ineq_split)) return i+1;
  return 0;
}

/* the clause list of the run g: the list of its triple, else that of the database */
gint wr_eqp_run_list(glb* g, void* db) {
  int k=wr_eqp_variant(g);
  return k ? eqp_vars_tab[k-1].list : (dbmemsegh(db)->clauselist);
}

/* ineq_split: 1 when the goal of the list of the run g was split */
int wr_eqp_variant_split(glb* g) {
  int k=wr_eqp_variant(g);
  return k ? eqp_vars_tab[k-1].st.isplit : 0;
}

/* the list and the new symbols of list k (1..) */
gint wr_eqp_variant_list(int k) { return (k>0 && k<=eqp_nvar) ? eqp_vars_tab[k-1].list : 0; }
/* the new constants of list k (1..) and their number in *n */
gint* wr_eqp_variant_syms(int k, int* n) {
  if (k<1 || k>eqp_nvar) { *n=0; return NULL; }
  *n=eqp_vars_tab[k-1].nsyms;
  return eqp_vars_tab[k-1].syms;
}

/* 1 when cl is a definition t = $gfK of flatten_goal */
int wr_cl_is_goaldef(glb* g, gptr cl) {
  gint h=wr_get_history(g,cl), head;
  gptr hp;
  if (!h || !isdatarec(h)) return 0;
  hp=rotp(g,h);
  if (wg_get_record_len(g->db,hp)<=HISTORY_DERIVATION_TAG_POS) return 0;
  head=wr_get_history_record_field(g,hp,HISTORY_DERIVATION_TAG_POS);
  if (!head || wg_get_encoded_type(g->db,head)!=WG_INTTYPE) return 0;
  return wr_get_history_tag(g,wg_decode_int(g->db,head))==WR_HISTORY_TAG_GOALDEF;
}

/* SInE (wr_analyze_sine) gives its values to the clauses of the clause list of
   the database. In a run with a list of eq_unfold or flatten_goal, a clause of
   the list without a value takes the value of the clause it comes from (the
   first parent of its simplification or reflexivity steps), and a definition
   t = $gfK the value 1 of a goal clause: the selection of SInE stays that of
   the clause list, and no new clause is dropped for want of a value. */
void wr_eqp_sine_inherit(glb* g, void* db) {
  gint cell, h, head, parent;
  gcell* cellptr;
  gptr rec, hp, src;
  int k, steps, tag;
  if (!wr_eqp_variant(g) || !(g->sine_k_values)) return;
  for(cell=wr_eqp_run_list(g,db); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    if (wr_get_cl_sine_k(g,rec)) continue;
    if (wr_cl_is_goaldef(g,rec)) { wr_set_cl_sine_k(g,rec,1); continue; }
    // ineq_split: the units p(t) and -p(s) are goal clauses
    if ((g->eqp_ineq_split) && wr_cl_is_goal(g,rec)) { wr_set_cl_sine_k(g,rec,1); continue; }
    k=0; src=rec;
    for(steps=0; steps<1000 && !k; steps++) {
      h=wr_get_history(g,src);
      if (!h || !isdatarec(h)) break;
      hp=rotp(g,h);
      if (wg_get_record_len(db,hp)<=HISTORY_PARENT1_POS) break;
      head=wr_get_history_record_field(g,hp,HISTORY_DERIVATION_TAG_POS);
      if (!head || wg_get_encoded_type(db,head)!=WG_INTTYPE) break;
      tag=wr_get_history_tag(g,wg_decode_int(db,head));
      if (tag!=WR_HISTORY_TAG_SIMPLIFY && tag!=WR_HISTORY_TAG_EQUALITY_REFLEXIVE) break;
      parent=wr_get_history_record_field(g,hp,HISTORY_PARENT1_POS);
      if (!parent || !isdatarec(parent)) break;
      src=rotp(g,parent);
      k=wr_get_cl_sine_k(g,src);
    }
    if (k) wr_set_cl_sine_k(g,rec,k);
  }
}
