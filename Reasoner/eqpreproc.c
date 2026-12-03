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
 *  Two preprocessing keys of the input clauses with equality, read before the
 *  input is parsed (like cnf_eq_res_del) and run after cnf_eq_res_del,
 *  cnf_pure and cnf_pred_elim, before the analysis of the clauses. Both do
 *  nothing with an attached kb, without equality, or with arithmetic.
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
 *
 *  flatten_goal (Twee's --flatten-goal): in a goal clause (a negated
 *  conjecture, no answer literal) each compound subterm t is replaced,
 *  bottom-up, by a new constant $gfK, and the unit equation t = $gfK is
 *  added as an axiom with the history of an introduced definition. Equal
 *  subterms share one constant. 1: only ground subterms, and not for a
 *  problem of at most 5 clauses; 2: as 1 for every problem; 3: also a
 *  subterm with the variables V1..Vr (in the order of their first
 *  occurrence), as $gfK(V1,...,Vr), when it has more than r+1 nodes, and
 *  not for a problem of at most 5 clauses. At most EQP_MAXDEFS definitions.
 *  The folded goal clause has the history of a simplification from the
 *  goal clause and the definitions it uses, and keeps its role.
 */

#include "rincludes.h"
#include "eqpreproc.h"

int wr_eq_unfold=0;
int wr_flatten_goal=0;

#define EQP_MAXDELTA 20       // the growth of a definition: size(r) - (n+1) (E's eqdef_incrlimit)
#define EQP_MAXGROWTH 200     // occurrences * delta of a definition
#define EQP_MAXSIZE 2000      // the nodes of a clause after unfolding
#define EQP_MAXCLAUSES 20000  // eq_unfold: not for more input clauses (E's eqdef_maxclauses)
#define EQP_MAXPASSES 16
#define EQP_MAXV 2000         // the variable numbers of a definition
#define EQP_MAXDEFS 2000      // flatten_goal: the definitions of a problem
#define EQP_SMALLGOAL 5       // flatten_goal 1 and 3: not for at most this many clauses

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

static int eqp_occurs(glb* g, gint s, gint t) {
  gptr tp; int i, n;
  if (t==s) return 1;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  for(i=0;i<n;i++) if (eqp_occurs(g,s,eqp_sub(g,tp,i))) return 1;
  return 0;
}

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

/* 1 when the positive unit equation l = r is a definition of the symbol of
   l (the conditions of eq_unfold); fills d */
static int eqp_is_def(glb* g, eqp_symtab* t, gint l, gint r, eqp_def* d) {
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
  if (eqp_delta(d)>EQP_MAXDELTA) return 0;
  return 1;
}

int wr_cnf_eq_unfold(glb* g, void* db, gint eqsymb, wr_eqp_stats* st) {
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
        if (eqp_is_def(g,&tab,(o ? b : a),(o ? a : b),d) && !eqp_row(&touched,d->f,0)) found=1;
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
      if (occ*(delta>0 ? delta : 0)>EQP_MAXGROWTH) continue;
      // the sizes after unfolding: every clause or none
      {
        int ok=1, m, l;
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
        }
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
  gint key[EQP_MAXDEFS];   // the subterm with its variables numbered 0.. in the order of first occurrence
  gint sym[EQP_MAXDEFS];   // its constant or function symbol $gfK
  int nv[EQP_MAXDEFS];     // its number of variables
  gptr def[EQP_MAXDEFS];   // the definition clause
  int n;
  long next;               // the number of the next $gfK
  int mode;
  gint eqsymb;
  void* db;
  gptr used[EQP_MAXDEFS];  // the definitions used by the goal clause in work
  int nused;
} eqp_flat;

/* the variables of t in the order of first occurrence (at most 64) */
static int eqp_vars(glb* g, gint t, int* vs, int* nv) {
  gptr tp; int i, n, x;
  if (isvar(t)) {
    x=decode_var(t);
    for(i=0;i<*nv;i++) if (vs[i]==x) return 1;
    if (*nv>=64) return 0;
    vs[(*nv)++]=x;
    return 1;
  }
  if (!isdatarec(t)) return 1;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  for(i=1;i<n;i++) if (!eqp_vars(g,eqp_sub(g,tp,i),vs,nv)) return 0;
  return 1;
}

/* t with the variables vs[i] as variable i, as new records */
static gint eqp_renum(glb* g, gint t, int* vs, int nv) {
  gptr tp, rp; int i, n; gint v;
  if (isvar(t)) {
    for(i=0;i<nv;i++) if (vs[i]==decode_var(t)) return encode_var(i);
    return WG_ILLEGAL;
  }
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  rp=eqp_newrec(g,tp,n,0);
  if (!rp) return WG_ILLEGAL;
  eqp_setsub(g,rp,0,eqp_sub(g,tp,0),0);
  for(i=1;i<n;i++) {
    v=eqp_renum(g,eqp_sub(g,tp,i),vs,nv);
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    eqp_setsub(g,rp,i,v,0);
  }
  return encode_record(g->db,rp);
}

/* the term $gfK or $gfK(V1,...,Vr) with the variables vs */
static gint eqp_gfterm(glb* g, gint sym, int* vs, int nv, int renumbered) {
  gptr rp; int i;
  if (!nv) return sym;
  rp=eqp_newrec(g,NULL,nv+1,0);
  if (!rp) return WG_ILLEGAL;
  eqp_setsub(g,rp,0,sym,0);
  for(i=0;i<nv;i++) eqp_setsub(g,rp,i+1,encode_var(renumbered ? i : vs[i]),0);
  return encode_record(g->db,rp);
}

static void eqp_use(eqp_flat* fl, gptr def) {
  int i;
  for(i=0;i<fl->nused;i++) if (fl->used[i]==def) return;
  if (fl->nused<EQP_MAXDEFS) fl->used[fl->nused++]=def;
}

/* 1 when t has a subterm that flatten_goal replaces: a ground compound term,
   or with mode 3 a compound term with r variables and more than r+1 nodes
   (no record is made before this check, so a goal clause with nothing to
   fold leaves the database as it was) */
static int eqp_flat_cand(glb* g, int mode, gint t) {
  gptr tp; int i, n, vs[64], nv=0;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); n=eqp_nsub(g,tp);
  if (eqp_builtin(g,eqp_sub(g,tp,0))) return 0;
  for(i=1;i<n;i++) if (eqp_flat_cand(g,mode,eqp_sub(g,tp,i))) return 1;
  if (!eqp_hasvar(g,t)) return 1;
  if (mode!=3 || !eqp_vars(g,t,vs,&nv)) return 0;
  return eqp_size(g,t)>nv+1;
}

/* t flattened bottom-up: a new term (records), WG_ILLEGAL when there is no memory */
static gint eqp_flatten(glb* g, eqp_flat* fl, gint t, wr_eqp_stats* st) {
  gptr tp, rp; int i, n, vs[64], nv=0, k; gint v, tflat, key, sym, gf;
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
  if (eqp_hasvar(g,tflat)) {
    if (fl->mode!=3) return tflat;
    if (!eqp_vars(g,tflat,vs,&nv)) return tflat;
    if (eqp_size(g,tflat)<=nv+1) return tflat; // a flat linear term f(X,Y)
    key=eqp_renum(g,tflat,vs,nv);
    if (key==WG_ILLEGAL) return WG_ILLEGAL;
  } else {
    key=tflat;
  }
  for(k=0;k<fl->n;k++) {
    if (fl->nv[k]==nv && eqp_equal(g,fl->key[k],key)) {
      eqp_use(fl,fl->def[k]);
      return eqp_gfterm(g,fl->sym[k],vs,nv,0);
    }
  }
  if (fl->n>=EQP_MAXDEFS) return tflat;
  {
    // a new symbol $gfK and its definition key = $gfK(V0,...)
    char name[40]; gptr ap, dcl; gint rhs, lhs;
    snprintf(name,39,"$gf%ld",fl->next++);
    sym=wg_encode_uri(fl->db,name,NULL);
    if (!sym) return WG_ILLEGAL;
    rhs=eqp_gfterm(g,sym,vs,nv,1);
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
    fl->key[fl->n]=key; fl->sym[fl->n]=sym; fl->nv[fl->n]=nv; fl->def[fl->n]=dcl; fl->n++;
    st->gdefs++;
    eqp_use(fl,dcl);
    gf=eqp_gfterm(g,sym,vs,nv,0);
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

int wr_cnf_flatten_goal(glb* g, void* db, gint eqsymb, wr_eqp_stats* st) {
  gptr *cls, cl, nrec;
  long ncl, i;
  int m, l, changed;
  gint atom, na;
  eqp_flat* fl;
  cls=eqp_clauses(db,&ncl);
  if (!cls) return -1;
  if ((wr_flatten_goal==1 || wr_flatten_goal==3) && ncl<=EQP_SMALLGOAL) { sys_free(cls); return 0; }
  fl=(eqp_flat*)sys_malloc(sizeof(eqp_flat));
  if (!fl) { sys_free(cls); return -1; }
  fl->n=0; fl->mode=wr_flatten_goal; fl->eqsymb=eqsymb; fl->db=db;
  fl->next=eqp_gf_next(db);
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
      for(k=1;k<n;k++) if (eqp_flat_cand(g,fl->mode,eqp_sub(g,ap,k))) break;
      if (k<n) break;
    }
    if (l==m) continue;
    // the atoms: the arguments of each are flattened
    fl->nused=0; changed=0;
    nrec=wr_create_rule_clause(g,m);
    if (!nrec) break;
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
      wr_set_rule_clause_atom_meta(g,nrec,l,(eqp_isneg(db,cl,l) ? ATOM_META_NEG : 0));
      wr_set_rule_clause_atom(g,nrec,l,na);
    }
    if (changed<0) break;
    if (!fl->nused) continue; // nothing folded: the goal clause stays
    wr_set_history(g,nrec,eqp_simp_history(g,cl,fl->used,fl->nused));
    cls[i]=nrec;
    st->gfolded++;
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
  sys_free(fl); sys_free(cls);
  return st->gfolded;
}

/* ---- both keys, before the analysis of the clauses ---- */

void wr_eqp_preprocess(glb* g, void* db, int print) {
  gint eqsymb;
  wr_eqp_stats st={0,0,0,0,0,0};
  if (!wr_eq_unfold && !wr_flatten_goal) return;
  eqsymb=wr_cnf_has_equality(g,db);
  if (!eqsymb || wr_cnf_has_arith(g,db)) return;
  if (wr_eq_unfold) {
    wr_cnf_eq_unfold(g,db,eqsymb,&st);
    if (print) printf("%% eq_unfold: %d defs (%d unused), %d clauses rewritten, %d tautologies removed\n",
                      st.defs+st.unused,st.unused,st.rewritten,st.tautologies);
  }
  if (wr_flatten_goal) {
    wr_cnf_flatten_goal(g,db,eqsymb,&st);
    if (print) printf("%% flatten_goal: %d defs, %d goal clauses folded\n",st.gdefs,st.gfolded);
  }
}
