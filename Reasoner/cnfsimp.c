/*
*
* Copyright (c) Tanel Tammet 2019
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

 
 /** @file cnfsimp.c
 *  The simplifications of the input clause list before the search: pure predicates
 *  (cnf_pure), bounded predicate elimination (cnf_pred_elim), equality resolution with
 *  deletion (cnf_eq_res_del), the equality axioms (cnf_eq_axioms) and the input
 *  presaturation (presat). Split from analyze.c.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"   
#include "makeguide.h" 
#include "eqpreproc.h"


/* ============ pure predicates (the key cnf_pure) ============

   cnf_pure 1: a predicate that occurs with one sign only in the input
   clauses makes every clause with it removable; repeated until no clause
   is removed. This keeps satisfiability: a model of the remaining clauses
   is extended by making the pure predicate true (or false) everywhere. An
   unused definition ($df) becomes pure and goes too. Not for equality,
   answer literals and built-in predicates (a name starting with '$', other
   than a definition), and not with an attached KB (the caller checks it).
   A propositional atom $pr(p) counts as the predicate p. Returns the
   number of removed clauses. */

gint wr_encode_priority(glb* g, gint priority); // history.c

/* the predicate symbol of the atom for cnf_pure, or 0 for an atom the rule
   leaves alone (equality, an answer, a built-in predicate) */
static gint wr_pure_key(glb* g, gint atom) {
  void* db=g->db;
  gptr tptr=rotp(g,atom);
  gint fun=tptr[RECORD_HEADER_GINTS+(g->unify_funpos)];
  char* s;
  if (wr_equality_atom(g,atom) || wr_answer_lit(g,atom)) return 0;
  if (wg_get_encoded_type(db,fun)!=WG_URITYPE) return 0;
  s=wg_decode_uri(db,fun);
  if (s && !strcmp(s,"$pr") && get_record_len(tptr)>(g->unify_funpos)+1) {
    // a propositional atom: the argument is the predicate
    fun=tptr[RECORD_HEADER_GINTS+(g->unify_funpos)+1];
    if (wg_get_encoded_type(db,fun)!=WG_URITYPE) return 0;
    s=wg_decode_uri(db,fun);
  }
  if (s && s[0]=='$' && strncmp(s,"$df",3)) return 0; // a built-in predicate
  return fun;
}

/* the slot of key in the open-addressing table keys of size a power of 2:
   its own slot or the first empty one */
static int wr_pure_slot(gint* keys, int size, gint key) {
  int i=(int)(((uint64_t)key*0x9E3779B97F4A7C15ULL)>>40)&(size-1);
  while(keys[i] && keys[i]!=key) i=(i+1)&(size-1);
  return i;
}

/* cnf_pure on the clause list of db (see above). Returns the number of the
   removed clauses; 0 also when there is no memory for the tables. */
int wr_cnf_pure_eliminate(glb* g, void* db) {
  gint cell, prev, atom, meta, key;
  gcell* cellptr;
  gptr rec, *cls=NULL;
  gint *keys=NULL;
  int *masks=NULL, *removed=NULL;
  long ncl=0, nlit=0, i, j, n, total=0, changed;
  int size, s, neg;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    ncl++;
    nlit+=(wg_rec_is_rule_clause(db,rec) ? wg_count_clause_atoms(db,rec) : 1);
  }
  if (!ncl) return 0;
  // the table of the predicates: a power of 2, at least 4 times the literals;
  // masks: bit 1 a positive, bit 2 a negative occurrence
  for(size=16; size<4*nlit+16; size*=2);
  cls=sys_malloc(ncl*sizeof(gptr)); removed=sys_malloc(ncl*sizeof(int));
  keys=sys_malloc(size*sizeof(gint)); masks=sys_malloc(size*sizeof(int));
  if (!cls || !removed || !keys || !masks) {
    if (cls) sys_free(cls);
    if (removed) sys_free(removed);
    if (keys) sys_free(keys);
    if (masks) sys_free(masks);
    return 0;
  }
  i=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cls[i]=offsettoptr(db,cellptr->car); removed[i]=0; i++;
  }
  do {
    changed=0;
    for(j=0;j<size;j++) { keys[j]=0; masks[j]=0; }
    // the signs of each predicate in the clauses still present
    for(i=0;i<ncl;i++) {
      if (removed[i]) continue;
      rec=cls[i];
      n=(wg_rec_is_rule_clause(db,rec) ? wg_count_clause_atoms(db,rec) : 1);
      for(j=0;j<n;j++) {
        if (wg_rec_is_rule_clause(db,rec)) {
          atom=wg_get_rule_clause_atom(db,rec,j); meta=wg_get_rule_clause_atom_meta(db,rec,j);
          neg=wg_atom_meta_is_neg(db,meta);
        } else {
          atom=encode_record(db,rec); neg=0;
        }
        if (!isdatarec(atom)) continue;
        key=wr_pure_key(g,atom);
        if (!key) continue;
        s=wr_pure_slot(keys,size,key);
        keys[s]=key; masks[s]|=(neg ? 2 : 1);
      }
    }
    // the clauses with a pure literal
    for(i=0;i<ncl;i++) {
      if (removed[i]) continue;
      rec=cls[i];
      n=(wg_rec_is_rule_clause(db,rec) ? wg_count_clause_atoms(db,rec) : 1);
      for(j=0;j<n;j++) {
        atom=(wg_rec_is_rule_clause(db,rec) ? wg_get_rule_clause_atom(db,rec,j) : encode_record(db,rec));
        if (!isdatarec(atom)) continue;
        key=wr_pure_key(g,atom);
        if (!key) continue;
        s=wr_pure_slot(keys,size,key);
        if (masks[s]!=3) { removed[i]=1; changed++; break; }
      }
    }
    total+=changed;
  } while(changed);
  if (total) {
    // the list without the removed clauses, in the same order
    i=0; prev=0;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      if (removed[i++]) {
        if (prev) ((gcell*)offsettoptr(db,prev))->cdr=cellptr->cdr;
        else (dbmemsegh(db)->clauselist)=cellptr->cdr;
      } else {
        prev=cell;
      }
    }
    (dbmemsegh(db)->cl_count)-=total;
    if ((dbmemsegh(db)->cl_count)<0) (dbmemsegh(db)->cl_count)=0;
  }
  sys_free(cls); sys_free(removed); sys_free(keys); sys_free(masks);
  return (int)total;
}


/* ============ bounded predicate elimination (the key cnf_pred_elim) ============

   cnf_pred_elim 1: a predicate P (as for cnf_pure: not equality, answer
   or built-in) is removed from the input clauses by all its resolvents,
   when no clause has P twice (so no clause has it with both signs), no
   resolvent is empty, and neither the number of clauses nor the number of
   literals grows. This keeps satisfiability (Davis-Putnam elimination; P
   occurs once per clause, so no factor is needed). Value 1 only for a
   problem without equality: with equality, syntactic unification is not
   enough. Value 2, for a problem with equality (eqsymb its equality
   symbol): the resolvents are flattened (pe_unify_flat). A resolvent gets the history of a
   resolution step from its two parents, so its role follows the parents
   as in the search. Tautologies and repeated literals are removed from a
   resolvent. Several predicates are eliminated in one round when their
   clauses do not overlap; the rounds repeat until none is eliminated.
   Returns the number of eliminated predicates. */

#define PE_VOFF 1000      // the variables of the second parent
#define PE_MAXV 2000
#define PE_MAXPAIRS 4000  // the pairs of a predicate
#define PE_MAXRESLEN 30   // the literals of a resolvent
#define PE_MAXROUNDS 50

typedef struct { gint val; int off; int bound; } pe_bind;
static pe_bind pe_b[PE_MAXV];
static int pe_trail[PE_MAXV];
static int pe_ntrail;

static void pe_undo(void) {
  while(pe_ntrail>0) pe_b[pe_trail[--pe_ntrail]].bound=0;
}

static gint pe_deref(gint t, int* off) {
  int idx;
  while(isvar(t)) {
    idx=decode_var(t)+*off;
    if (idx<0 || idx>=PE_MAXV || !pe_b[idx].bound) return t;
    *off=pe_b[idx].off; t=pe_b[idx].val;
  }
  return t;
}

static int pe_occurs(glb* g, int idx, gint t, int off) {
  gptr tp; int i, len;
  t=pe_deref(t,&off);
  if (isvar(t)) return (decode_var(t)+off)==idx;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (pe_occurs(g,idx,tp[i],off)) return 1;
  return 0;
}

static int pe_unify(glb* g, gint x, int xo, gint y, int yo) {
  gptr xp, yp; int i, len, idx;
  x=pe_deref(x,&xo); y=pe_deref(y,&yo);
  if (isvar(x) && isvar(y) && decode_var(x)+xo==decode_var(y)+yo) return 1;
  if (isvar(x) || isvar(y)) {
    gint v=(isvar(x) ? x : y), t=(isvar(x) ? y : x); int vo=(isvar(x) ? xo : yo), to=(isvar(x) ? yo : xo);
    idx=decode_var(v)+vo;
    if (idx<0 || idx>=PE_MAXV) return 0;
    if (pe_occurs(g,idx,t,to)) return 0;
    pe_b[idx].val=t; pe_b[idx].off=to; pe_b[idx].bound=1; pe_trail[pe_ntrail++]=idx;
    return 1;
  }
  if (!isdatarec(x) || !isdatarec(y)) return x==y; // a constant has one encoding
  xp=decode_record(g->db,x); yp=decode_record(g->db,y);
  len=get_record_len(xp);
  if (len!=get_record_len(yp)) return 0;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (!pe_unify(g,xp[i],xo,yp[i],yo)) return 0;
  return 1;
}

/* cnf_pred_elim 2, a problem with equality: the arguments of P(s1..sn) and
   P(t1..tn) are matched pair by pair: a pair with a variable side (that
   does not occur in the other side) is bound, an equal pair is dropped,
   and every other pair stays as a disequality si != ti of the resolvent
   (the flattening of Khasidashvili
   and Korovin); no pair is decomposed. The pairs are in pe_dx..pe_dyo. */

#define PE_MAXDIS 32
static gint pe_dx[PE_MAXDIS], pe_dy[PE_MAXDIS];
static int pe_dxo[PE_MAXDIS], pe_dyo[PE_MAXDIS], pe_ndis;
static gint pe_eqsymb=0; // the equality symbol of the problem

static int pe_equal(glb* g, gint x, int xo, gint y, int yo);

static int pe_unify_flat(glb* g, gint x, int xo, gint y, int yo) {
  gptr xp, yp; int i, len;
  pe_ndis=0;
  if (!isdatarec(x) || !isdatarec(y)) return x==y;
  xp=decode_record(g->db,x); yp=decode_record(g->db,y);
  len=get_record_len(xp);
  if (len!=get_record_len(yp)) return 0;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) {
    gint a=xp[i], b=yp[i]; int ao=xo, bo=yo;
    a=pe_deref(a,&ao); b=pe_deref(b,&bo);
    if (pe_equal(g,a,ao,b,bo)) continue;
    if ((isvar(a) && !pe_occurs(g,decode_var(a)+ao,b,bo)) || (isvar(b) && !pe_occurs(g,decode_var(b)+bo,a,ao))) {
      if (!pe_unify(g,a,ao,b,bo)) return 0;
      continue;
    }
    if (pe_ndis>=PE_MAXDIS) return 0;
    pe_dx[pe_ndis]=a; pe_dxo[pe_ndis]=ao; pe_dy[pe_ndis]=b; pe_dyo[pe_ndis]=bo; pe_ndis++;
  }
  return 1;
}

/* two terms are equal under the bindings */
static int pe_equal(glb* g, gint x, int xo, gint y, int yo) {
  gptr xp, yp; int i, len;
  x=pe_deref(x,&xo); y=pe_deref(y,&yo);
  if (isvar(x) || isvar(y)) return isvar(x) && isvar(y) && decode_var(x)+xo==decode_var(y)+yo;
  if (!isdatarec(x) || !isdatarec(y)) return x==y;
  xp=decode_record(g->db,x); yp=decode_record(g->db,y);
  len=get_record_len(xp);
  if (len!=get_record_len(yp)) return 0;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (!pe_equal(g,xp[i],xo,yp[i],yo)) return 0;
  return 1;
}

/* the term under the bindings, built as new records; the variables numbered again from 0 */
static gint pe_build(glb* g, gint t, int off, int* renum, int* nnew, int isatom) {
  gptr tp, rp; int i, len, n, idx;
  gint v;
  t=pe_deref(t,&off);
  if (isvar(t)) {
    idx=decode_var(t)+off;
    if (idx<0 || idx>=PE_MAXV) return WG_ILLEGAL;
    if (renum[idx]<0) renum[idx]=(*nnew)++;
    return encode_var(renum[idx]);
  }
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  n=len-(g->unify_firstuseterm)-(g->unify_footerlen);
  rp=(isatom ? wr_create_atom(g,n) : wr_create_term(g,n));
  if (!rp) return WG_ILLEGAL;
  for(i=RECORD_HEADER_GINTS; i<RECORD_HEADER_GINTS+(g->unify_firstuseterm); i++) rp[i]=tp[i];
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  for(i=0;i<n;i++) {
    v=pe_build(g,tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i],off,renum,nnew,0);
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    if (isatom) wr_set_atom_subterm(g,rp,i,v); else wr_set_term_subterm(g,rp,i,v);
  }
  return encode_record(g->db,rp);
}

/* the largest variable number of a term, -1 when it has none */
static int pe_maxvar_term(glb* g, gint t) {
  gptr tp; int i, len, m=-1, k;
  if (isvar(t)) return decode_var(t);
  if (!isdatarec(t)) return -1;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++) {
    k=pe_maxvar_term(g,tp[i]); if (k>m) m=k;
  }
  return m;
}

static int pe_nlits(void* db, gptr cl) { return wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1; }
static gint pe_atom(void* db, gptr cl, int i) { return wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,i) : encode_record(db,cl); }
static int pe_isneg(void* db, gptr cl, int i) { return wg_rec_is_rule_clause(db,cl) ? wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,cl,i)) : 0; }

/* the resolvent of c (literal ci) and d (literal di) under the current
   bindings: *len its literals; 0 a tautology. With build, the clause is
   made (*res) with the history of the step. */
static int pe_resolvent(glb* g, gptr c, int ci, gptr d, int di, int* len, int build, gptr* res) {
  void* db=g->db;
  gint atoms[2*PE_MAXRESLEN]; int offs[2*PE_MAXRESLEN], negs[2*PE_MAXRESLEN];
  int n=0, i, j, k, renum[PE_MAXV], nnew=0;
  gptr rec; gint a, h;
  for(k=0;k<2;k++) {
    gptr cl=(k ? d : c); int skip=(k ? di : ci), m=pe_nlits(db,cl);
    for(i=0;i<m;i++) {
      if (i==skip) continue;
      a=pe_atom(db,cl,i);
      // a repeated literal is left out; a complementary one makes a tautology
      for(j=0;j<n;j++) if (pe_equal(g,atoms[j],offs[j],a,(k ? PE_VOFF : 0))) break;
      if (j<n) {
        if (negs[j]!=pe_isneg(db,cl,i)) return 0;
        continue;
      }
      if (n>=2*PE_MAXRESLEN) { *len=PE_MAXRESLEN+1; return 1; }
      atoms[n]=a; offs[n]=(k ? PE_VOFF : 0); negs[n]=pe_isneg(db,cl,i); n++;
    }
  }
  *len=n+pe_ndis; // the disequalities of cnf_pred_elim 2 (pe_ndis is 0 otherwise)
  if (*len>PE_MAXRESLEN) return 1;
  if (!build) return 1;
  for(i=0;i<PE_MAXV;i++) renum[i]=-1;
  rec=wr_create_rule_clause(g,n+pe_ndis);
  if (!rec) return -1;
  for(i=0;i<n;i++) {
    a=pe_build(g,atoms[i],offs[i],renum,&nnew,1);
    if (a==WG_ILLEGAL) return -1;
    wr_set_rule_clause_atom_meta(g,rec,i,(negs[i] ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,i,a);
  }
  for(i=0;i<pe_ndis;i++) {
    // the disequality s != t: an atom with the equality symbol of the problem
    gptr ap=wr_create_atom(g,3);
    gint sx, sy;
    if (!ap) return -1;
    sx=pe_build(g,pe_dx[i],pe_dxo[i],renum,&nnew,0);
    sy=pe_build(g,pe_dy[i],pe_dyo[i],renum,&nnew,0);
    if (sx==WG_ILLEGAL || sy==WG_ILLEGAL) return -1;
    wr_set_atom_subterm(g,ap,0,pe_eqsymb);
    wr_set_atom_subterm(g,ap,1,sx);
    wr_set_atom_subterm(g,ap,2,sy);
    wr_set_rule_clause_atom_meta(g,rec,n+i,ATOM_META_NEG);
    wr_set_rule_clause_atom(g,rec,n+i,encode_record(g->db,ap));
  }
  h=wr_build_resolve_history(g,c,d,ci,di,NULL);
  wr_set_history(g,rec,h);
  { // the role of an input resolvent of two axioms is the class of its parents
    // (extaxiom when both are, else axiom), not "from axioms": the initial
    // selection of query_focus puts an extaxiom into the active set and a
    // clause from axioms into the set of support, so the set of support stays
    // as without the elimination. With a goal or an assumption as a parent the
    // rule of the search (wr_calc_history_priority2) stays.
    gint p1=wr_get_history_record_field(g,rotp(g,wr_get_history(g,c)),HISTORY_PRIORITY_POS);
    gint p2=wr_get_history_record_field(g,rotp(g,wr_get_history(g,d)),HISTORY_PRIORITY_POS);
    gint d1=(p1 ? wr_decode_priority(g,p1) : WR_HISTORY_AXIOM_ROLENR), d2=(p2 ? wr_decode_priority(g,p2) : WR_HISTORY_AXIOM_ROLENR);
    int ax1=(d1==WR_HISTORY_AXIOM_ROLENR || d1==WR_HISTORY_EXTAXIOM_ROLENR);
    int ax2=(d2==WR_HISTORY_AXIOM_ROLENR || d2==WR_HISTORY_EXTAXIOM_ROLENR);
    if (h && isdatarec(h) && ax1 && ax2)
      wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,
        wr_encode_priority(g,(d1==WR_HISTORY_EXTAXIOM_ROLENR && d2==WR_HISTORY_EXTAXIOM_ROLENR) ?
                             WR_HISTORY_EXTAXIOM_ROLENR : WR_HISTORY_AXIOM_ROLENR));
  }
  *res=rec;
  return 1;
}

/* cnf_pred_elim on the clause list of db (see above); eqsymb: the equality
   symbol for the value 2, else 0. Returns the number of eliminated predicates. */
int wr_cnf_pred_eliminate(glb* g, void* db, gint eqsymb) {
  gint cell, prev, key, atom;
  gcell* cellptr;
  gptr *cls=NULL, rec;
  gint *keys=NULL;
  int *cnt=NULL, *twice=NULL, *removed=NULL, *touched=NULL, *done=NULL, *occlit=NULL;
  long *occstart=NULL, *occcl=NULL;
  long ncl, nlit, i, j, k, m, total=0, round, elim, nadded=0;
  int size, s;
  pe_eqsymb=eqsymb;
  for(round=0; round<PE_MAXROUNDS; round++) {
    // the clauses of the list
    ncl=0; nlit=0;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      ncl++; nlit+=pe_nlits(db,offsettoptr(db,cellptr->car));
    }
    if (!ncl) break;
    for(size=16; size<4*nlit+16; size*=2);
    cls=sys_malloc(ncl*sizeof(gptr)); removed=sys_calloc(ncl,sizeof(int)); touched=sys_calloc(ncl,sizeof(int));
    keys=sys_calloc(size,sizeof(gint)); cnt=sys_calloc(size,sizeof(int)); twice=sys_calloc(size,sizeof(int));
    done=sys_calloc(size,sizeof(int));
    if (!cls || !removed || !touched || !keys || !cnt || !twice || !done) break;
    i=0;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      cls[i++]=offsettoptr(db,cellptr->car);
    }
    // the occurrences of each predicate; a predicate twice in a clause is not eliminated
    for(i=0;i<ncl;i++) {
      int hasans=0;
      m=pe_nlits(db,cls[i]);
      for(j=0;j<m;j++) { atom=pe_atom(db,cls[i],j); if (isdatarec(atom) && wr_answer_lit(g,atom)) hasans=1; }
      for(j=0;j<m;j++) {
        atom=pe_atom(db,cls[i],j);
        if (!isdatarec(atom) || !(key=wr_pure_key(g,atom))) continue;
        s=wr_pure_slot(keys,size,key); keys[s]=key; cnt[s]++;
        // a predicate of a question (a clause with an answer literal) is not
        // eliminated: its resolvents would be answers found before the search
        if (hasans) twice[s]=1;
        for(k=0;k<j;k++) { gint a2=pe_atom(db,cls[i],k); if (isdatarec(a2) && wr_pure_key(g,a2)==key) twice[s]=1; }
      }
    }
    // the occurrences of each predicate in clause order: a list per slot, so a
    // candidate reads only its own clauses (a scan of all clauses per candidate
    // took 11 s on 21,819 clauses)
    if (occstart) sys_free(occstart);
    if (occcl) sys_free(occcl);
    if (occlit) sys_free(occlit);
    occstart=sys_calloc(size+1,sizeof(long)); occcl=sys_malloc((nlit+1)*sizeof(long)); occlit=sys_malloc((nlit+1)*sizeof(int));
    if (!occstart || !occcl || !occlit) break;
    for(s=0;s<size;s++) occstart[s+1]=occstart[s]+cnt[s];
    {
      long *fill=sys_malloc((size+1)*sizeof(long));
      if (!fill) break;
      for(s=0;s<size;s++) fill[s]=occstart[s];
      for(i=0;i<ncl;i++) {
        m=pe_nlits(db,cls[i]);
        for(j=0;j<m;j++) {
          atom=pe_atom(db,cls[i],j);
          if (!isdatarec(atom) || !(key=wr_pure_key(g,atom))) continue;
          s=wr_pure_slot(keys,size,key);
          occcl[fill[s]]=i; occlit[fill[s]]=j; fill[s]++;
        }
      }
      sys_free(fill);
    }
    elim=0; nadded=0;
    for(s=0;s<size;s++) {
      // a candidate: its positive and negative clauses, none touched in this round.
      // reject 1: the predicate is not eliminated, and the loop goes on with the
      // next predicate; err 1: no memory in the elimination, which ends the loop
      // over the predicates of this round
      int np=0, nn=0, pairs, reject=0, err=0, nres=0, rlits=0, olits=0, len, r;
      long *pc, *nc; int *pl, *nl;
      if (!keys[s] || twice[s] || done[s] || cnt[s]>2*PE_MAXPAIRS) continue;
      key=keys[s];
      pc=sys_malloc(cnt[s]*sizeof(long)); nc=sys_malloc(cnt[s]*sizeof(long));
      pl=sys_malloc(cnt[s]*sizeof(int)); nl=sys_malloc(cnt[s]*sizeof(int));
      if (!pc || !nc || !pl || !nl) { if (pc) sys_free(pc); if (nc) sys_free(nc); if (pl) sys_free(pl); if (nl) sys_free(nl); continue; }
      for(k=occstart[s];k<occstart[s+1] && !reject;k++) {
        i=occcl[k]; j=occlit[k];
        if (removed[i]) continue;
        m=pe_nlits(db,cls[i]);
        {
          if (touched[i]) { reject=1; break; }
          { // a parent with a variable number of PE_VOFF or more would clash with the
            // offset of the second parent: the predicate is not eliminated
            int q, mm2=pe_nlits(db,cls[i]);
            for(q=0;q<mm2;q++) if (pe_maxvar_term(g,pe_atom(db,cls[i],q))>=PE_VOFF) reject=1;
            if (reject) break;
          }
          if (pe_isneg(db,cls[i],j)) { nc[nn]=i; nl[nn]=j; nn++; } else { pc[np]=i; pl[np]=j; np++; }
          olits+=m;
        }
      }
      pairs=np*nn;
      if (reject || !np || !nn || pairs>PE_MAXPAIRS) { sys_free(pc); sys_free(nc); sys_free(pl); sys_free(nl); continue; }
      // count the resolvents
      for(i=0;i<np && !reject;i++) for(j=0;j<nn && !reject;j++) {
        pe_ntrail=0; pe_ndis=0;
        if ((eqsymb ? pe_unify_flat(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF)
                    : pe_unify(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF))) {
          r=pe_resolvent(g,cls[pc[i]],pl[i],cls[nc[j]],nl[j],&len,0,NULL);
          if (r==1) {
            // an empty resolvent is left to the search; a long one is not made
            if (len==0 || len>PE_MAXRESLEN) reject=1;
            nres++; rlits+=len;
          }
        }
        pe_undo();
      }
      // no more clauses and no more literals than the parents
      if (!reject && nres<=np+nn && rlits<=olits) {
        // eliminate: the resolvents into the list, the parents out
        for(i=0;i<np && !err;i++) for(j=0;j<nn && !err;j++) {
          gptr res=NULL;
          pe_ntrail=0; pe_ndis=0;
          if ((eqsymb ? pe_unify_flat(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF)
                      : pe_unify(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF))) {
            r=pe_resolvent(g,cls[pc[i]],pl[i],cls[nc[j]],nl[j],&len,1,&res);
            if (r<0) err=1;
            else if (r==1 && res) {
              gint nc2=alloc_listcell(db);
              if (!nc2) err=1;
              else {
                gcell* cp2=(gcell*)offsettoptr(db,nc2);
                nadded++; // only a clause that is in the list
                cp2->car=ptrtooffset(db,res); cp2->cdr=(dbmemsegh(db)->clauselist);
                (dbmemsegh(db)->clauselist)=nc2; (dbmemsegh(db)->cl_count)++;
              }
            }
          }
          pe_undo();
        }
        // no memory for a resolvent: the parents stay, since a lost resolvent
        // would make the list weaker (the resolvents made so far are sound)
        if (!err) {
          for(i=0;i<np;i++) { removed[pc[i]]=1; touched[pc[i]]=1; }
          for(i=0;i<nn;i++) { removed[nc[i]]=1; touched[nc[i]]=1; }
          elim++;
          // every predicate of the parents (so every predicate of the new
          // resolvents, which this round has not counted) waits for the next round
          for(i=0;i<np+nn;i++) {
            long ci=(i<np ? pc[i] : nc[i-np]); int mm=pe_nlits(db,cls[ci]);
            for(j=0;j<mm;j++) {
              gint a3=pe_atom(db,cls[ci],j), k3;
              if (isdatarec(a3) && (k3=wr_pure_key(g,a3))) done[wr_pure_slot(keys,size,k3)]=1;
            }
          }
        }
      }
      sys_free(pc); sys_free(nc); sys_free(pl); sys_free(nl);
      if (err) break;
    }
    // the removed clauses out of the list (the new ones are at its head)
    if (elim) {
      // the list is: the nadded new clauses, then the clauses of cls in order
      i=0; k=0; prev=0;
      for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
        cellptr=(gcell*)offsettoptr(db,cell);
        if (!(cellptr->car)) continue;
        if (k<nadded) { k++; prev=cell; continue; }
        rec=offsettoptr(db,cellptr->car);
        if (i<ncl && cls[i]==rec && removed[i++]) {
          if (prev) ((gcell*)offsettoptr(db,prev))->cdr=cellptr->cdr;
          else (dbmemsegh(db)->clauselist)=cellptr->cdr;
          (dbmemsegh(db)->cl_count)--;
        } else prev=cell;
      }
    }
    sys_free(cls); sys_free(removed); sys_free(touched); sys_free(keys); sys_free(cnt); sys_free(twice); sys_free(done);
    cls=NULL; removed=NULL; touched=NULL; keys=NULL; cnt=NULL; twice=NULL; done=NULL;
    total+=elim;
    if (!elim) break;
  }
  // a round that stopped on no memory leaves its arrays here
  if (cls) sys_free(cls);
  if (removed) sys_free(removed);
  if (touched) sys_free(touched);
  if (keys) sys_free(keys);
  if (cnt) sys_free(cnt);
  if (twice) sys_free(twice);
  if (done) sys_free(done);
  if (occstart) sys_free(occstart);
  if (occcl) sys_free(occcl);
  if (occlit) sys_free(occlit);
  return (int)total;
}

/* The switch cnf_eq_res_del: equality resolution with deletion on the input
   clauses. In a
   clause, the first negative equation with a variable side X that does not
   occur in the other side t is removed, and t is put for X in the other
   literals; this repeats until no such literal is left. Each step is a new
   clause with the history of an equality reflexive step from the clause before
   it, and the role of the input clause. A clause of one such literal stays (the
   search refutes it at once), and so does a clause with an answer literal.
   The new clause replaces the old one in the clause list. Returns the number
   of clauses changed; *nlits gets the number of literals removed. */

/* the pass on one clause: the clause after the steps (a new clause with the
   history of the steps), or the clause itself when no step applies; NULL when
   no memory is left. *nlits is increased by the literals removed. */
gptr wr_cnf_eq_res_clause(glb* g, gptr cl, int* nlits) {
  void* db=g->db;
  gint atom, a, b, x, t, h, prio;
  gptr rec, tptr;
  int i, j, k, m, idx, found, renum[PE_MAXV], nnew;
  if (!wg_rec_is_rule_clause(db,cl)) return cl; // a fact has no negative literal
  m=pe_nlits(db,cl);
  for(i=0;i<m;i++) {
    atom=pe_atom(db,cl,i);
    if (!isdatarec(atom) || wr_answer_lit(g,atom) || pe_maxvar_term(g,atom)>=PE_MAXV) return cl;
  }
  // the parent's role: a step keeps it (the default of the history is "from axioms")
  prio=wr_get_history(g,cl);
  prio=((prio && isdatarec(prio)) ? wr_get_history_record_field(g,rotp(g,prio),HISTORY_PRIORITY_POS) : 0);
  rec=cl;
  for(;;) {
    m=pe_nlits(db,rec);
    if (m<2) break;
    found=-1; x=0; t=0;
    for(i=0;i<m && found<0;i++) {
      if (!pe_isneg(db,rec,i)) continue;
      atom=pe_atom(db,rec,i);
      if (!wr_equality_atom(g,atom)) continue;
      tptr=rotp(g,atom);
      if (get_record_len(tptr)<(g->unify_firstuseterm)+3) continue;
      a=tptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
      b=tptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
      pe_ntrail=0;
      if (isvar(a) && !pe_occurs(g,decode_var(a),b,0)) { found=i; x=a; t=b; }
      else if (isvar(b) && !pe_occurs(g,decode_var(b),a,0)) { found=i; x=b; t=a; }
    }
    if (found<0) break;
    // bind X to t and build the other literals
    idx=decode_var(x);
    pe_ntrail=0;
    pe_b[idx].val=t; pe_b[idx].off=0; pe_b[idx].bound=1; pe_trail[pe_ntrail++]=idx;
    for(k=0;k<PE_MAXV;k++) renum[k]=-1;
    nnew=0;
    {
      gptr nrec=wr_create_rule_clause(g,m-1);
      if (!nrec) { pe_undo(); return NULL; }
      for(j=0,k=0;j<m;j++) {
        if (j==found) continue;
        a=pe_build(g,pe_atom(db,rec,j),0,renum,&nnew,1);
        if (a==WG_ILLEGAL) { pe_undo(); return NULL; }
        wr_set_rule_clause_atom_meta(g,nrec,k,(pe_isneg(db,rec,j) ? ATOM_META_NEG : 0));
        wr_set_rule_clause_atom(g,nrec,k,a);
        k++;
      }
      pe_undo();
      h=wr_build_factorial_history(g,rec,found,-1,NULL);
      if (h && isdatarec(h) && prio) wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,prio);
      wr_set_history(g,nrec,h);
      rec=nrec;
      (*nlits)++;
    }
  }
  return rec;
}

int wr_cnf_eq_res_delete(glb* g, void* db, int* nlits) {
  gint cell, maxid=-1, id;
  gcell* cellptr;
  gptr cl, rec;
  int changed=0;
  *nlits=0;
  // the new clauses get clause ids above those of the clause list: SInE
  // (wr_analyze_sine) stores its values by clause id
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    id=wr_get_clid(g,offsettoptr(db,cellptr->car));
    if (id>maxid) maxid=id;
  }
  if ((g->local_clid_next)<=maxid) (g->local_clid_next)=maxid+1;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    rec=wr_cnf_eq_res_clause(g,cl,nlits);
    if (!rec) return changed;
    if (rec!=cl) {
      cellptr->car=ptrtooffset(db,rec);
      changed++;
    }
  }
  return changed;
}

/* the equality symbol of an equality atom of the input clauses, 0 when there is none */
gint wr_cnf_has_equality(glb* g, void* db) {
  gint cell; gcell* cellptr; gptr rec; int i, n; gint a;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    n=pe_nlits(db,rec);
    for(i=0;i<n;i++) {
      a=pe_atom(db,rec,i);
      if (isdatarec(a) && wr_equality_atom(g,a)) return ((gptr)rotp(g,a))[RECORD_HEADER_GINTS+(g->unify_funpos)];
    }
  }
  return 0;
}

/* 1 when a term of the input clauses has arithmetic: a number, or a built-in
   function symbol (+ - * / or a $ name other than gkc's own $pr, $sk, $df,
   $ans; a name in quotes, such as '+', is no built-in symbol): predicate elimination needs syntactic unification and is not used
   then (1+1 and 2 do not unify) */

static int wr_cnf_term_arith(glb* g, gint t) {
  void* db=g->db; gptr tp; int i, len; char* s;
  if (isvar(t)) return 0;
  if (!isdatarec(t)) {
    if (issmallint(t) || isfullint(t) || isfulldouble(t)) return 1;
    if (wg_get_encoded_type(db,t)==WG_URITYPE) {
      // a name written in quotes ('+', "a") has a prefix and is a plain symbol
      if (wg_decode_uri_prefix(db,t)) return 0;
      s=wg_decode_uri(db,t);
      if (s && (!strcmp(s,"+") || !strcmp(s,"-") || !strcmp(s,"*") || !strcmp(s,"/"))) return 1;
      if (s && s[0]=='$' && strncmp(s,"$pr",3) && strncmp(s,"$sk",3) && strncmp(s,"$df",3) && strcmp(s,"$ans")) return 1;
    }
    return 0;
  }
  tp=decode_record(db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (wr_cnf_term_arith(g,tp[i])) return 1;
  return 0;
}

/* the number of commutativity axioms of the clause list of the database: a
   clause of one positive equality literal f(X,Y)=f(Y,X), with f the same
   binary symbol and X, Y two different variables. No allocation. */
int wr_cnf_comm_count(glb* g, void* db) {
  gint cell, atom, a, b; gcell* cellptr; gptr rec, ap, sa, sb; int n=0, pos=(g->unify_funarg1pos);
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    if (pe_nlits(db,rec)!=1 || pe_isneg(db,rec,0)) continue;
    atom=pe_atom(db,rec,0);
    if (!isdatarec(atom) || !wr_equality_atom(g,atom)) continue;
    ap=decode_record(db,atom);
    if (get_record_len(ap)!=pos+2) continue;
    a=ap[RECORD_HEADER_GINTS+pos]; b=ap[RECORD_HEADER_GINTS+pos+1];
    if (!isdatarec(a) || !isdatarec(b)) continue;
    sa=decode_record(db,a); sb=decode_record(db,b);
    if (get_record_len(sa)!=pos+2 || get_record_len(sb)!=pos+2) continue;
    if (sa[RECORD_HEADER_GINTS+(g->unify_funpos)]!=sb[RECORD_HEADER_GINTS+(g->unify_funpos)]) continue;
    a=sa[RECORD_HEADER_GINTS+pos]; b=sa[RECORD_HEADER_GINTS+pos+1];
    if (!isvar(a) || !isvar(b) || a==b) continue;
    if (sb[RECORD_HEADER_GINTS+pos]!=b || sb[RECORD_HEADER_GINTS+pos+1]!=a) continue;
    n++;
  }
  return n;
}

int wr_cnf_has_arith(glb* g, void* db) {
  gint cell; gcell* cellptr; gptr rec; int i, n; gint a;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    n=pe_nlits(db,rec);
    for(i=0;i<n;i++) { a=pe_atom(db,rec,i); if (isdatarec(a) && wr_cnf_term_arith(g,a)) return 1; }
  }
  return 0;
}

/* ======== the key cnf_eq_axioms: the equality axioms for the runs with instgen ========
   As iProver does for its instantiation part (iprover.ml, Eq_axioms.eq_axiom_list):
   reflexivity, symmetry, transitivity, and for each function symbol and each
   predicate symbol of the input clauses the congruence one argument at a time
   (iProver's eq_ax_congr_red). A run with instgen builds them at its start in
   its own buffer (g->queue_termbuf) and adds them to its input clauses
   (Reasoner/rmain.c); they are not in the clause list of the database, so a run
   without instgen has the same search as without the key. Each axiom has an
   input history with one of the names of wr_cnf_eq_axioms_prepare. */

int wr_cnf_eq_axioms=0; // the key cnf_eq_axioms (0 or 1)
static gint eqax_names[4]; // $eqax_reflexivity, _symmetry, _transitivity, _congruence (encoded once)

typedef struct { gint sym; int ar; int pred; } eqax_entry;
static eqax_entry* eqax_e=NULL; static long eqax_n=0, eqax_cap=0;
static gptr* eqax_out=NULL; static int eqax_nout=0, eqax_capout=0;

/* the names of the axioms, encoded once before the runs (an encoding of a
   string allocates in the database) */
void wr_cnf_eq_axioms_prepare(glb* g, void* db) {
  UNUSED(g);
  eqax_names[0]=wg_encode_str(db,"$eqax_reflexivity",NULL);
  eqax_names[1]=wg_encode_str(db,"$eqax_symmetry",NULL);
  eqax_names[2]=wg_encode_str(db,"$eqax_transitivity",NULL);
  eqax_names[3]=wg_encode_str(db,"$eqax_congruence",NULL);
}

static int eqax_cmp(const void* a, const void* b) {
  const eqax_entry* x=(const eqax_entry*)a; const eqax_entry* y=(const eqax_entry*)b;
  if (x->pred!=y->pred) return x->pred-y->pred;
  if (x->sym!=y->sym) return (x->sym<y->sym) ? -1 : 1;
  return x->ar-y->ar;
}

static int eqax_push(gint sym, int ar, int pred) {
  if (eqax_n>=eqax_cap) {
    long nc=(eqax_cap ? 2*eqax_cap : 4096);
    eqax_entry* ne=(eqax_entry*)sys_realloc(eqax_e,sizeof(eqax_entry)*nc);
    if (!ne) return -1;
    eqax_e=ne; eqax_cap=nc;
  }
  eqax_e[eqax_n].sym=sym; eqax_e[eqax_n].ar=ar; eqax_e[eqax_n].pred=pred; eqax_n++;
  return 0;
}

// the function symbols of the arguments of a term or an atom
static int eqax_walk(glb* g, gint t, int isatom, gint eqsymb) {
  gptr tp; int i, len, n;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  n=len-(g->unify_firstuseterm)-(g->unify_footerlen); // the symbol and the arguments
  if (n<1) return 0;
  if (isatom) {
    gint s=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
    if (s!=eqsymb && n>1 && eqax_push(s,n-1,1)<0) return -1;
  } else if (n>1) {
    if (eqax_push(tp[RECORD_HEADER_GINTS+(g->unify_funpos)],n-1,0)<0) return -1;
  }
  for(i=1;i<n;i++) if (eqax_walk(g,tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i],0,eqsymb)<0) return -1;
  return 0;
}

static gint eqax_eq(glb* g, gint eqsymb, gint a, gint b) {
  gptr ap;
  if (a==WG_ILLEGAL || b==WG_ILLEGAL) return WG_ILLEGAL;
  ap=wr_create_atom(g,3);
  if (!ap) return WG_ILLEGAL;
  wr_set_atom_subterm(g,ap,0,eqsymb);
  wr_set_atom_subterm(g,ap,1,a);
  wr_set_atom_subterm(g,ap,2,b);
  return encode_record(g->db,ap);
}

// With other=1, replace one argument by Xn or all arguments by Xn,...,X2n-1.
static gint eqax_app(glb* g, gint sym, int ar, int place, int other, int isatom) {
  gptr rp=(isatom ? wr_create_atom(g,ar+1) : wr_create_term(g,ar+1)); int k;
  if (!rp) return WG_ILLEGAL;
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  if (isatom) wr_set_atom_subterm(g,rp,0,sym); else wr_set_term_subterm(g,rp,0,sym);
  for(k=0;k<ar;k++) {
    gint v=encode_var(other && place<0 ? ar+k : (k==place && other ? ar : k));
    if (isatom) wr_set_atom_subterm(g,rp,k+1,v); else wr_set_term_subterm(g,rp,k+1,v);
  }
  return encode_record(g->db,rp);
}

// the input history of an axiom, with an encoded name (as wr_build_input_history)
static gint eqax_history(glb* g, gint encname) {
  gptr rec;
  if (!(g->store_history)) return wg_encode_int(g->db,1);
  rec=wr_create_raw_history_record(g,HISTORY_PREFIX_LEN,g->build_buffer);
  if (rec==NULL) return wg_encode_null(g->db,NULL);
  wr_set_input_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_encode_priority(g,WR_HISTORY_AXIOM_ROLENR));
  wr_set_history_record_field(g,rec,HISTORY_NAME_POS,encname);
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(g->db,rec);
}

static int eqax_add(glb* g, gint* atoms, int* negs, int n, int nameidx) {
  gptr rec; int i;
  for(i=0;i<n;i++) if (atoms[i]==WG_ILLEGAL) return -1;
  rec=wr_create_rule_clause(g,n);
  if (!rec) return -1;
  for(i=0;i<n;i++) {
    wr_set_rule_clause_atom_meta(g,rec,i,(negs[i] ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,i,atoms[i]);
  }
  wr_set_history(g,rec,eqax_history(g,eqax_names[nameidx]));
  if (eqax_nout>=eqax_capout) {
    int nc=(eqax_capout ? 2*eqax_capout : 1024);
    gptr* no=(gptr*)sys_realloc(eqax_out,sizeof(gptr)*nc);
    if (!no) return -1;
    eqax_out=no; eqax_capout=nc;
  }
  eqax_out[eqax_nout++]=rec;
  return 1;
}

/* A single congruence nucleus lets UR resolve all the changed arguments and
   the original predicate fact in one inference. */
static int eqax_add_joint_congruence(glb* g, gint eqsymb, eqax_entry e) {
  gint atoms[WR_URR_MAX_LITS];
  int negs[WR_URR_MAX_LITS];
  int n=e.ar;
  for (int k=0; k<n; k++) {
    atoms[k]=eqax_eq(g,eqsymb,encode_var(k),encode_var(n+k));
    negs[k]=1;
  }
  gint original=eqax_app(g,e.sym,n,-1,0,e.pred);
  gint replacement=eqax_app(g,e.sym,n,-1,1,e.pred);
  if (e.pred) {
    atoms[n]=original; negs[n++]=1;
    atoms[n]=replacement;
  } else {
    atoms[n]=eqax_eq(g,eqsymb,original,replacement);
  }
  negs[n++]=0;
  return eqax_add(g,atoms,negs,n,3);
}

/* the axioms for the input clauses of db, built in g->build_buffer; *out gets
   the array of the clauses. Returns their number, -1 on an error. */
int wr_cnf_make_eq_axioms(glb* g, void* db, gint eqsymb, gptr** out) {
  gint cell; gcell* cellptr; gptr rec; long i, j; int k, n;
  gint at[3]; int ng[3];
  eqax_n=0; eqax_nout=0; *out=NULL;
  if (!eqsymb || !eqax_names[0]) return 0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    n=pe_nlits(db,rec);
    for(k=0;k<n;k++) if (eqax_walk(g,pe_atom(db,rec,k),1,eqsymb)<0) return -1;
  }
  qsort(eqax_e,eqax_n,sizeof(eqax_entry),eqax_cmp);
  // reflexivity, symmetry, transitivity
  at[0]=eqax_eq(g,eqsymb,encode_var(0),encode_var(0)); ng[0]=0;
  if (eqax_add(g,at,ng,1,0)<0) return -1;
  at[0]=eqax_eq(g,eqsymb,encode_var(0),encode_var(1)); ng[0]=1;
  at[1]=eqax_eq(g,eqsymb,encode_var(1),encode_var(0)); ng[1]=0;
  if (eqax_add(g,at,ng,2,1)<0) return -1;
  at[0]=eqax_eq(g,eqsymb,encode_var(0),encode_var(1)); ng[0]=1;
  at[1]=eqax_eq(g,eqsymb,encode_var(1),encode_var(2)); ng[1]=1;
  at[2]=eqax_eq(g,eqsymb,encode_var(0),encode_var(2)); ng[2]=0;
  if (eqax_add(g,at,ng,3,2)<0) return -1;
  // the congruence of each symbol, one argument at a time: X = Y at the place k
  for(i=0;i<eqax_n;i=j) {
    eqax_entry e=eqax_e[i];
    for(j=i+1;j<eqax_n && eqax_e[j].pred==e.pred && eqax_e[j].sym==e.sym && eqax_e[j].ar==e.ar;j++);
    int urr_width=(g->urr_width ? g->urr_width : WR_URR_DEFAULT_LITS);
    if (g->urr_equality==1 && e.ar>1 && e.ar+(e.pred ? 2 : 1)<=urr_width) {
      if (eqax_add_joint_congruence(g,eqsymb,e)<0) return -1;
      continue;
    }
    for(k=0;k<e.ar;k++) {
      at[0]=eqax_eq(g,eqsymb,encode_var(k),encode_var(e.ar)); ng[0]=1;
      if (e.pred) {
        at[1]=eqax_app(g,e.sym,e.ar,k,0,1); ng[1]=1;
        at[2]=eqax_app(g,e.sym,e.ar,k,1,1); ng[2]=0;
        if (eqax_add(g,at,ng,3,3)<0) return -1;
      } else {
        at[1]=eqax_eq(g,eqsymb,eqax_app(g,e.sym,e.ar,k,0,0),eqax_app(g,e.sym,e.ar,k,1,0)); ng[1]=0;
        if (eqax_add(g,at,ng,2,3)<0) return -1;
      }
    }
  }
  *out=eqax_out;
  return eqax_nout;
}

/* ============ input presaturation (the key presat) ============

   The default is 2; {"presat":0} turns it off.
   presat 1: the input clauses after cnf_eq_res_del, cnf_pure and
   cnf_pred_elim, before the analysis, in at most PS_MAXPASSES passes:
   - a clause with a literal u = u or with a literal and its complement is
     removed (a tautology); a repeated literal is removed;
   - a clause with a literal that is an instance of an input unit of the same
     sign is removed (unit subsumption); a unit that is an instance of another
     unit is removed (of two variants the later one);
   - a literal whose complement is an instance of an input unit is removed
     (unit cut); a clause that becomes a unit is a unit for the next pass.
   presat 2 (only with equality and without arithmetic): before that, in at
   most PS_MAXROUNDS rounds, the clauses are rewritten by the input unit
   equalities l = r with size(l) > size(r) and no variable more often in r
   than in l (a demodulator, at most PS_MAXDEMODS); then u = u removes the
   clause, u != u is removed, cnf_eq_res_del is made on the clause (when the
   key is on), and the passes of presat 1 follow.
   Matching is one way (the variables of the unit or of the demodulator are
   bound); an equality literal matches in both orders of its arguments. A
   changed clause is a new clause with the history of a simplification from
   the old one (the units of the cuts and the demodulators as the other
   parents) and the strongest role of the old one and of the goal and
   assumption clauses among those parents. A clause of a goal or an assumption
   (its role) is never removed, only shortened; the last literal of a clause
   is never cut (the empty clause is left to the search). Clauses with an
   answer literal or with variable numbers from PE_MAXV on are not changed
   and are no units. Nothing with an attached kb (the caller).
   Each step keeps the clause list equivalent: a clause that rewrites, cuts,
   subsumes or removes another clause is in the list at that moment in the
   form that is used. A changed clause is a new record, so a demodulator
   saved at the start of a round is used only while its clause still has
   that record (two unit equations l = r1 and l' = r2 with l' a variant of l
   rewrite each other only once: one of them keeps l).
   Nothing is done for fewer than presat_min_clauses (default 50) or more
   than 20000 clauses, for more than PS_MAXCLAUSES_NOEQ clauses without
   equality, or when every clause is a unit equality or a unit disequality.
   Three limits of match checks, each with its own count: the removal of a
   unit that is an instance of another unit (PS_MAXUNITCHECKS), the unit
   subsumption and the unit cut of the other clauses (PS_MAXCHECKS, also
   tested inside the loop over the units of one literal), and the rewriting
   of presat 2 (PS_MAXDEMODCHECKS). A limit ends only its own step. */

int wr_presat=2; // the key presat (default 2)
int wr_presat_min_clauses=50; // the key presat_min_clauses

#define PS_MAXPASSES 8
#define PS_MAXCHECKS 2000000L   // match checks of the unit subsumption and the unit cut, over all passes
#define PS_MAXUNITCHECKS 500000L // match checks of the removal of a unit that is an instance of another unit, over all passes
#define PS_MAXCUTS 60           // units of the cuts of one clause
#define PS_MAXROUNDS 4
#define PS_MAXDEMODS 500
#define PS_MAXDEMODSTEPS 50000L // rewrite steps of presat 2
#define PS_MAXDEMODCHECKS 5000000L // match checks of the rewriting of presat 2; the passes keep their own limits
#define PS_MAXSIZE 2000         // the nodes of a rewritten clause
#define PS_MAXCLAUSES_NOEQ 5000 // the clauses of a problem without equality

typedef struct { long cut, subsumed, unitdel, taut, dup, rewritten, steps, eqres, checks, uchecks, rchecks; } ps_stats;
static ps_stats ps_st;

static gint ps_b[PE_MAXV];
static int ps_tr[PE_MAXV];
static int ps_ntr=0;
static void ps_undo(void) { while(ps_ntr>0) ps_b[ps_tr[--ps_ntr]]=0; }

static int ps_nsub(glb* g, gptr tp) { return get_record_len(tp)-(g->unify_firstuseterm)-(g->unify_footerlen); }
static gint ps_sub(glb* g, gptr tp, int i) { return tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i]; }

/* one-way matching: p (bound variables) onto t (its variables are constants) */
static int ps_match(glb* g, gint p, gint t) {
  gptr pp, tp; int i, n, k;
  if (isvar(p)) {
    k=decode_var(p);
    if (k<0 || k>=PE_MAXV) return 0;
    if (ps_b[k]) return wr_equal_term(g,ps_b[k],t,1);
    ps_b[k]=t; ps_tr[ps_ntr++]=k;
    return 1;
  }
  if (!isdatarec(p)) return p==t;
  if (!isdatarec(t)) return 0;
  pp=decode_record(g->db,p); tp=decode_record(g->db,t);
  n=ps_nsub(g,pp);
  if (n!=ps_nsub(g,tp)) return 0;
  for(i=0;i<n;i++) if (!ps_match(g,ps_sub(g,pp,i),ps_sub(g,tp,i))) return 0;
  return 1;
}

/* 1 when the atom u matches the atom l, for equality also with the arguments of l swapped */
static int ps_match_atom(glb* g, gint u, gint l) {
  int r;
  gptr up, lp;
  ps_undo();
  r=ps_match(g,u,l); ps_undo();
  if (r) return 1;
  if (!wr_equality_atom(g,u) || !wr_equality_atom(g,l)) return 0;
  up=rotp(g,u); lp=rotp(g,l);
  if (get_record_len(up)<(g->unify_firstuseterm)+3 || get_record_len(lp)<(g->unify_firstuseterm)+3) return 0;
  r=ps_match(g,up[RECORD_HEADER_GINTS+(g->unify_funarg1pos)],lp[RECORD_HEADER_GINTS+(g->unify_funarg2pos)]) &&
    ps_match(g,up[RECORD_HEADER_GINTS+(g->unify_funarg2pos)],lp[RECORD_HEADER_GINTS+(g->unify_funarg1pos)]);
  ps_undo();
  return r;
}

static gint ps_pred(glb* g, gint atom) { return isdatarec(atom) ? rotp(g,atom)[RECORD_HEADER_GINTS+(g->unify_funpos)] : atom; }

static int ps_eqargs(glb* g, gint atom, gint* a, gint* b) {
  gptr tp;
  if (!isdatarec(atom) || !wr_equality_atom(g,atom)) return 0;
  tp=rotp(g,atom);
  if (get_record_len(tp)<(g->unify_firstuseterm)+3) return 0;
  *a=tp[RECORD_HEADER_GINTS+(g->unify_funarg1pos)]; *b=tp[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
  return 1;
}

static long ps_size(glb* g, gint t) {
  gptr tp; int i, n; long s=1;
  if (!isdatarec(t)) return 1;
  tp=decode_record(g->db,t); n=ps_nsub(g,tp);
  for(i=1;i<n;i++) s+=ps_size(g,ps_sub(g,tp,i));
  return s;
}

/* the clauses of the list and what presat knows of them */
typedef struct {
  gcell* cell; gptr cl; int n; int del; int keep; // keep: a goal or an assumption, never removed
  int fixed;                                      // an answer literal or a large variable number: not changed
} ps_cl;
typedef struct { gint pred; int neg; int ci; gint atom; } ps_unit;

static int ps_unit_cmp(const void* a, const void* b) {
  const ps_unit *x=a, *y=b;
  if (x->pred!=y->pred) return (x->pred<y->pred ? -1 : 1);
  if (x->neg!=y->neg) return x->neg-y->neg;
  return x->ci-y->ci;
}

/* the first unit of the key (pred, neg) in the sorted list, n when none */
static int ps_unit_find(ps_unit* u, int n, gint pred, int neg) {
  int lo=0, hi=n, mid;
  while(lo<hi) {
    mid=(lo+hi)/2;
    if (u[mid].pred<pred || (u[mid].pred==pred && u[mid].neg<neg)) lo=mid+1; else hi=mid;
  }
  return lo;
}

static gint ps_prio(glb* g, gptr cl) {
  gint h=wr_get_history(g,cl);
  return ((h && isdatarec(h)) ? wr_get_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS) : 0);
}

/* the role of a clause changed by the clause d: the role of d when d is a
   goal or an assumption and stronger than the role prio (a lower number), else
   prio. A clause cut or rewritten by a goal unit becomes a goal, so the goal
   content keeps its role (the set of support, the goal queue, in_goal_count). */
static gint ps_stronger_role(glb* g, gint prio, gptr d) {
  gint pd=ps_prio(g,d);
  int dd=(pd ? wr_decode_priority(g,pd) : WR_HISTORY_AXIOM_ROLENR);
  int dp=(prio ? wr_decode_priority(g,prio) : WR_HISTORY_AXIOM_ROLENR);
  if ((dd==WR_HISTORY_GOAL_ROLENR || dd==WR_HISTORY_ASSUMPTION_ROLENR) && dd<dp) return pd;
  return prio;
}

/* a new clause of the literals atoms/negs of cl, with the history of a
   simplification from cl (cut: the units of the cuts, NULL-terminated from 1;
   rw: the demodulators from 2, rw[1] the next free place). Its role is the
   strongest of the roles of cl and of the goal and assumption clauses among
   the cut units and the demodulators (ps_stronger_role); an axiom unit
   changes no role. */
static gptr ps_newcl(glb* g, gptr cl, gint* atoms, int* negs, int k, gint* cut, gint* rw) {
  gptr rec; gint h, prio; int i;
  rec=wr_create_rule_clause(g,k);
  if (!rec) return NULL;
  for(i=0;i<k;i++) {
    wr_set_rule_clause_atom_meta(g,rec,i,(negs[i] ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,i,atoms[i]);
  }
  prio=ps_prio(g,cl);
  if (cut) for(i=1; i<(int)(cut[0]) && cut[i]; i++) prio=ps_stronger_role(g,prio,(gptr)(cut[i]));
  if (rw) for(i=2; i<(int)(rw[1]); i++) prio=ps_stronger_role(g,prio,(gptr)(rw[i]));
  h=wr_build_simplify_history(g,cl,(gptr)cut,(gptr)rw);
  if (h && isdatarec(h) && prio) wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,prio);
  wr_set_history(g,rec,h);
  return rec;
}

static int ps_isfixed(glb* g, gptr cl) {
  void* db=g->db; int i, m=pe_nlits(db,cl);
  for(i=0;i<m;i++) {
    gint a=pe_atom(db,cl,i);
    if (!isdatarec(a) || wr_answer_lit(g,a) || pe_maxvar_term(g,a)>=PE_MAXV) return 1;
  }
  return 0;
}

static int ps_iskeep(glb* g, gptr cl) {
  gint p=ps_prio(g,cl);
  int d=(p ? wr_decode_priority(g,p) : WR_HISTORY_AXIOM_ROLENR);
  return d<WR_HISTORY_AXIOM_ROLENR;
}

/* the passes of presat 1; the number of clauses changed or removed */
static int ps_passes(glb* g, ps_cl* c, long ncl) {
  void* db=g->db;
  ps_unit* u;
  long i;
  int nu, pass, changed, total=0, j, l, m, k, s, taut, sub, ncut, keepn;
  gint atoms[PE_MAXRESLEN*4], a, b, cut[PS_MAXCUTS+2];
  int negs[PE_MAXRESLEN*4], keep[PE_MAXRESLEN*4];
  u=sys_malloc(sizeof(ps_unit)*(ncl+1));
  if (!u) return 0;
  for(pass=0; pass<PS_MAXPASSES && ps_st.checks<PS_MAXCHECKS; pass++) {
    changed=0;
    // the units, sorted by the predicate and the sign for ps_unit_find
    nu=0;
    for(i=0;i<ncl;i++) {
      if (c[i].del || c[i].fixed || c[i].n!=1) continue;
      u[nu].atom=pe_atom(db,c[i].cl,0); u[nu].pred=ps_pred(g,u[nu].atom);
      u[nu].neg=(pe_isneg(db,c[i].cl,0) ? 1 : 0); u[nu].ci=(int)i; nu++;
    }
    qsort(u,nu,sizeof(ps_unit),ps_unit_cmp);
    // a unit that is an instance of another unit (its own limit of checks, so
    // that the clauses below still get theirs)
    for(j=0;j<nu && ps_st.uchecks<PS_MAXUNITCHECKS;j++) {
      ps_cl* x=&c[u[j].ci];
      if (x->del || x->keep) continue;
      for(s=ps_unit_find(u,nu,u[j].pred,u[j].neg);
          s<nu && u[s].pred==u[j].pred && u[s].neg==u[j].neg && ps_st.uchecks<PS_MAXUNITCHECKS; s++) {
        if (s==j || c[u[s].ci].del) continue;
        ps_st.uchecks++;
        if (!ps_match_atom(g,u[s].atom,u[j].atom)) continue;
        if (u[s].ci>u[j].ci && ps_match_atom(g,u[j].atom,u[s].atom)) continue; // variants: the first one stays
        x->del=1; ps_st.unitdel++; changed++;
        break;
      }
    }
    // the other clauses
    for(i=0;i<ncl && ps_st.checks<PS_MAXCHECKS;i++) {
      ps_cl* x=&c[i];
      if (x->del || x->fixed || x->n<2) continue;
      m=x->n;
      if (m>PE_MAXRESLEN*4) continue;
      for(l=0;l<m;l++) { atoms[l]=pe_atom(db,x->cl,l); negs[l]=(pe_isneg(db,x->cl,l) ? 1 : 0); keep[l]=1; }
      // a repeated literal is left out (keep 0); a tautology (t=t, or a
      // literal with both signs) is removed unless the clause is kept
      taut=0;
      for(l=0;l<m && !taut;l++) {
        if (!negs[l] && ps_eqargs(g,atoms[l],&a,&b) && wr_equal_term(g,a,b,1)) taut=1;
        for(k=l+1;k<m && !taut;k++) {
          if (!keep[k] || !wr_equal_term(g,atoms[l],atoms[k],1)) continue;
          if (negs[l]==negs[k]) { keep[k]=0; ps_st.dup++; }
          else taut=1;
        }
      }
      if (taut) {
        if (!x->keep) { x->del=1; ps_st.taut++; changed++; }
        continue;
      }
      // subsumed by a unit
      sub=0;
      for(l=0;l<m && !sub && !x->keep;l++) {
        if (!keep[l]) continue;
        gint p=ps_pred(g,atoms[l]);
        for(s=ps_unit_find(u,nu,p,negs[l]); s<nu && u[s].pred==p && u[s].neg==negs[l] && ps_st.checks<PS_MAXCHECKS; s++) {
          if (c[u[s].ci].del) continue;
          ps_st.checks++;
          if (ps_match_atom(g,u[s].atom,atoms[l])) { sub=1; break; }
        }
      }
      if (sub) { x->del=1; ps_st.subsumed++; changed++; continue; }
      // the literals cut by a unit of the other sign (at most PS_MAXCUTS); cut
      // holds the cutting units for the history of the new clause
      ncut=0; cut[0]=PS_MAXCUTS+2; cut[1]=0;
      for(l=0;l<m;l++) {
        if (!keep[l] || ncut>=PS_MAXCUTS) continue;
        for(keepn=0,k=0;k<m;k++) keepn+=keep[k];
        if (keepn<2) break; // the last literal stays
        gint p=ps_pred(g,atoms[l]);
        for(s=ps_unit_find(u,nu,p,!negs[l]); s<nu && u[s].pred==p && u[s].neg==!negs[l] && ps_st.checks<PS_MAXCHECKS; s++) {
          if (c[u[s].ci].del) continue;
          ps_st.checks++;
          if (ps_match_atom(g,u[s].atom,atoms[l])) {
            keep[l]=0; ps_st.cut++;
            cut[++ncut]=(gint)(c[u[s].ci].cl); cut[ncut+1]=0;
            break;
          }
        }
      }
      // a literal left out or cut: the clause is made again in its list cell
      for(keepn=0,k=0;k<m;k++) keepn+=keep[k];
      if (keepn<m) {
        gptr rec;
        for(k=0,l=0;l<m;l++) if (keep[l]) { atoms[k]=atoms[l]; negs[k]=negs[l]; k++; }
        rec=ps_newcl(g,x->cl,atoms,negs,k,(ncut ? cut : NULL),NULL);
        if (!rec) break;
        x->cl=rec; x->n=k; x->cell->car=ptrtooffset(db,rec);
        x->keep=ps_iskeep(g,rec); // a goal or an assumption now (a goal unit cut it)
        changed++;
      }
    }
    total+=changed;
    if (!changed) break;
  }
  sys_free(u);
  return total;
}

/* ---- presat 2: the demodulators ---- */

typedef struct { gint top; gint l; gint r; gptr cl; int ci; } ps_demod;
static ps_demod* ps_dm=NULL;
static ps_cl* ps_dmcl=NULL; // the clauses: a demodulator of a removed or changed clause is not used
static int ps_ndm=0;
static int ps_cnt[PE_MAXV];
static int ps_cnt_tr[2*PE_MAXV+2]; // a variable can be touched twice: first by l, again when its count is back at 0
static int ps_ncnt=0;

static void ps_count_vars(glb* g, gint t, int add) {
  gptr tp; int i, n, k;
  if (isvar(t)) {
    k=decode_var(t);
    if (k<0 || k>=PE_MAXV) return;
    if (!ps_cnt[k] && ps_ncnt<2*PE_MAXV+2) ps_cnt_tr[ps_ncnt++]=k;
    ps_cnt[k]+=add;
    return;
  }
  if (!isdatarec(t)) return;
  tp=decode_record(g->db,t); n=ps_nsub(g,tp);
  for(i=1;i<n;i++) ps_count_vars(g,ps_sub(g,tp,i),add);
}

/* 1 when no variable occurs more often in r than in l */
static int ps_vars_ok(glb* g, gint l, gint r) {
  int i, ok=1;
  ps_count_vars(g,l,1);
  ps_count_vars(g,r,-1);
  for(i=0;i<ps_ncnt;i++) { if (ps_cnt[ps_cnt_tr[i]]<0) ok=0; ps_cnt[ps_cnt_tr[i]]=0; }
  ps_ncnt=0; // a variable of r that is not in l has a negative count
  return ok;
}

static gint ps_top(glb* g, gint t) { return isdatarec(t) ? rotp(g,t)[RECORD_HEADER_GINTS+(g->unify_funpos)] : t; }

static int ps_dm_cmp(const void* a, const void* b) {
  const ps_demod *x=a, *y=b;
  if (x->top!=y->top) return (x->top<y->top ? -1 : 1);
  return x->ci-y->ci;
}

/* t under the bindings of ps_b (every variable of t is bound), as new records */
static gint ps_inst(glb* g, gint t) {
  gptr tp, rp; int i, n; gint v;
  if (isvar(t)) { int k=decode_var(t); return (k>=0 && k<PE_MAXV && ps_b[k]) ? ps_b[k] : t; }
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); n=ps_nsub(g,tp);
  rp=wr_create_term(g,n);
  if (!rp) return WG_ILLEGAL;
  for(i=RECORD_HEADER_GINTS; i<RECORD_HEADER_GINTS+(g->unify_firstuseterm); i++) rp[i]=tp[i];
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  for(i=0;i<n;i++) {
    v=(i==0 ? ps_sub(g,tp,0) : ps_inst(g,ps_sub(g,tp,i)));
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    wr_set_term_subterm(g,rp,i,v);
  }
  return encode_record(g->db,rp);
}

/* t rewritten innermost first by the demodulators (not by those of the clause
   self); the demodulators used are added to rw (from 2, rw[1] the next free
   place, at most rwmax); WG_ILLEGAL when there is no memory */
static gint ps_rewrite(glb* g, gint t, int self, gint* rw, int rwmax, int isatom) {
  gptr tp, rp=NULL; int i, k, n, s, j;
  gint v, top;
  if (isvar(t)) return t;
  if (isdatarec(t)) {
    // the arguments rewritten; the new record is made at the first changed
    // argument (no array in the frame: the depth of a term has no bound)
    tp=decode_record(g->db,t); n=ps_nsub(g,tp);
    for(i=1;i<n;i++) {
      v=ps_rewrite(g,ps_sub(g,tp,i),self,rw,rwmax,0);
      if (v==WG_ILLEGAL) return WG_ILLEGAL;
      if (v==ps_sub(g,tp,i) && !rp) continue;
      if (!rp) {
        rp=(isatom ? wr_create_atom(g,n) : wr_create_term(g,n));
        if (!rp) return WG_ILLEGAL;
        for(k=RECORD_HEADER_GINTS; k<RECORD_HEADER_GINTS+(g->unify_firstuseterm); k++) rp[k]=tp[k];
        rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
        for(k=0;k<i;k++) { if (isatom) wr_set_atom_subterm(g,rp,k,ps_sub(g,tp,k)); else wr_set_term_subterm(g,rp,k,ps_sub(g,tp,k)); }
      }
      if (isatom) wr_set_atom_subterm(g,rp,i,v); else wr_set_term_subterm(g,rp,i,v);
    }
    if (rp) t=encode_record(g->db,rp);
  }
  if (isatom) return t;
  // the term itself
  top=ps_top(g,t);
  if (ps_ndm && ps_st.steps<PS_MAXDEMODSTEPS && ps_st.rchecks<PS_MAXDEMODCHECKS) {
    // the demodulators are sorted by the top symbol of l: a binary search for the first
    int lo=0, hi=ps_ndm;
    while(lo<hi) { int mid=(lo+hi)/2; if (ps_dm[mid].top<top) lo=mid+1; else hi=mid; }
    for(s=lo; s<ps_ndm && ps_dm[s].top==top; s++) {
      // not the clause itself; not a removed clause; not a clause changed in
      // this round (its record is new, and the saved l = r is gone from the list)
      if (ps_dm[s].ci==self ||
          (ps_dmcl && (ps_dmcl[ps_dm[s].ci].del || ps_dmcl[ps_dm[s].ci].cl!=ps_dm[s].cl))) continue;
      ps_st.rchecks++;
      ps_undo();
      if (!ps_match(g,ps_dm[s].l,t)) { ps_undo(); continue; }
      v=ps_inst(g,ps_dm[s].r);
      ps_undo();
      if (v==WG_ILLEGAL) return WG_ILLEGAL;
      ps_st.steps++;
      for(j=2;j<rw[1];j++) if (rw[j]==(gint)(ps_dm[s].cl)) break;
      if (j==rw[1] && rw[1]<rwmax) rw[rw[1]++]=(gint)(ps_dm[s].cl);
      return ps_rewrite(g,v,self,rw,rwmax,0);
    }
  }
  return t;
}

/* the rounds of presat 2; the number of clauses changed or removed */
static int ps_demod_rounds(glb* g, ps_cl* c, long ncl) {
  void* db=g->db;
  long i;
  int round, changed, total=0, l, m, k, taut;
  gint atoms[PE_MAXRESLEN*4], a, b, na, rw[PS_MAXDEMODS+2];
  int negs[PE_MAXRESLEN*4];
  ps_dm=sys_malloc(sizeof(ps_demod)*PS_MAXDEMODS);
  if (!ps_dm) return 0;
  ps_dmcl=c;
  for(round=0; round<PS_MAXROUNDS; round++) {
    changed=0;
    // the demodulators of this round: the positive unit equations with one
    // side larger, whose variables occur in it at least as often as in the other
    ps_ndm=0;
    for(i=0;i<ncl && ps_ndm<PS_MAXDEMODS;i++) {
      long sl, sr;
      if (c[i].del || c[i].fixed || c[i].n!=1 || pe_isneg(db,c[i].cl,0)) continue;
      if (!ps_eqargs(g,pe_atom(db,c[i].cl,0),&a,&b)) continue;
      sl=ps_size(g,a); sr=ps_size(g,b);
      if (sl>sr && !isvar(a) && ps_vars_ok(g,a,b)) { ps_dm[ps_ndm].l=a; ps_dm[ps_ndm].r=b; }
      else if (sr>sl && !isvar(b) && ps_vars_ok(g,b,a)) { ps_dm[ps_ndm].l=b; ps_dm[ps_ndm].r=a; }
      else continue;
      ps_dm[ps_ndm].top=ps_top(g,ps_dm[ps_ndm].l); ps_dm[ps_ndm].cl=c[i].cl; ps_dm[ps_ndm].ci=(int)i;
      ps_ndm++;
    }
    if (!ps_ndm) break;
    qsort(ps_dm,ps_ndm,sizeof(ps_demod),ps_dm_cmp);
    // each clause rewritten (rw: the demodulators used, for the history); a
    // changed clause is made again, then the passes of presat 1 follow
    for(i=0;i<ncl && ps_st.steps<PS_MAXDEMODSTEPS && ps_st.rchecks<PS_MAXDEMODCHECKS;i++) {
      ps_cl* x=&c[i];
      long size=0;
      int ch=0;
      gptr rec;
      if (x->del || x->fixed) continue;
      m=x->n;
      if (m>PE_MAXRESLEN*4) continue;
      rw[0]=PS_MAXDEMODS+2; rw[1]=2;
      for(l=0;l<m;l++) {
        atoms[l]=pe_atom(db,x->cl,l); negs[l]=(pe_isneg(db,x->cl,l) ? 1 : 0);
        na=ps_rewrite(g,atoms[l],(int)i,rw,PS_MAXDEMODS+2,1);
        if (na==WG_ILLEGAL) { sys_free(ps_dm); ps_dm=NULL; ps_ndm=0; ps_dmcl=NULL; return total; }
        if (na!=atoms[l]) { atoms[l]=na; ch=1; }
        size+=ps_size(g,atoms[l]);
      }
      if (!ch || size>PS_MAXSIZE) continue;
      // u = u: a tautology; u != u: the literal goes
      taut=0;
      for(l=0,k=0;l<m;l++) {
        if (ps_eqargs(g,atoms[l],&a,&b) && wr_equal_term(g,a,b,1)) {
          if (!negs[l]) { taut=1; break; }
          if (m>1) { ps_st.eqres++; continue; }
        }
        atoms[k]=atoms[l]; negs[k]=negs[l]; k++;
      }
      if (taut) {
        if (!x->keep) { x->del=1; ps_st.taut++; changed++; }
        continue;
      }
      // all m>1 literals became u != u: the first literal of the old clause stays
      if (k==0) { atoms[0]=pe_atom(db,x->cl,0); negs[0]=(pe_isneg(db,x->cl,0) ? 1 : 0); k=1; }
      rec=ps_newcl(g,x->cl,atoms,negs,k,NULL,rw);
      if (!rec) break;
      ps_st.rewritten++;
      if (wr_cnf_eq_res_del) {
        int nl=0;
        gptr r2=wr_cnf_eq_res_clause(g,rec,&nl);
        if (r2) rec=r2;
      }
      x->cl=rec; x->n=pe_nlits(db,rec); x->cell->car=ptrtooffset(db,rec);
      x->fixed=ps_isfixed(g,rec); x->keep=ps_iskeep(g,rec);
      changed++;
    }
    total+=changed;
    total+=ps_passes(g,c,ncl);
    if (!changed) break;
  }
  sys_free(ps_dm); ps_dm=NULL; ps_ndm=0; ps_dmcl=NULL;
  return total;
}

/* presat on the clause list of db (the key presat, mode 1 or 2); the number
   of clauses changed or removed. print: a line of counts. */
int wr_presat_clauses(glb* g, void* db, int mode, int print) {
  gint cell, prev, maxid=-1, id;
  gcell* cellptr;
  ps_cl* c;
  long ncl=0, i, removed=0;
  int total=0;
  memset(&ps_st,0,sizeof(ps_st));
  ps_ntr=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    ncl++;
    id=wr_get_clid(g,offsettoptr(db,cellptr->car));
    if (id>maxid) maxid=id;
  }
  if (ncl<2 || ncl<wr_presat_min_clauses || ncl>20000) return 0;
  if (ncl>PS_MAXCLAUSES_NOEQ && !wr_cnf_has_equality(g,db)) return 0;
  // nothing for unit equality: every clause a unit equality or disequality
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    gptr cl; gint a, b;
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    if (pe_nlits(db,cl)!=1 || !ps_eqargs(g,pe_atom(db,cl,0),&a,&b)) break;
  }
  if (!cell) return 0;
  // the new clauses get clause ids above those of the input clauses
  if ((g->local_clid_next)<=maxid) (g->local_clid_next)=maxid+1;
  c=sys_malloc(sizeof(ps_cl)*ncl);
  if (!c) return 0;
  i=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    c[i].cell=cellptr; c[i].cl=offsettoptr(db,cellptr->car);
    c[i].n=pe_nlits(db,c[i].cl); c[i].del=0;
    c[i].keep=ps_iskeep(g,c[i].cl); c[i].fixed=ps_isfixed(g,c[i].cl);
    i++;
  }
  if (mode==2 && wr_cnf_has_equality(g,db) && !wr_cnf_has_arith(g,db)) total+=ps_demod_rounds(g,c,ncl);
  total+=ps_passes(g,c,ncl);
  // the removed clauses leave the list
  prev=0; i=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) { prev=cell; continue; }
    if (c[i++].del) {
      if (prev) ((gcell*)offsettoptr(db,prev))->cdr=cellptr->cdr;
      else (dbmemsegh(db)->clauselist)=cellptr->cdr;
      removed++;
    } else {
      prev=cell;
    }
  }
  (dbmemsegh(db)->cl_count)-=removed;
  if ((dbmemsegh(db)->cl_count)<0) (dbmemsegh(db)->cl_count)=0;
  sys_free(c);
  if (print) printf("%% presat %d: %d clauses changed or removed (%ld removed: %ld subsumed, %ld units, %ld tautologies); "
                    "%ld literals cut, %ld repeated literals; %ld clauses rewritten in %ld steps, %ld u != u; "
                    "%ld unit checks, %ld checks, %ld rewrite checks\n",
                    mode,total,removed,ps_st.subsumed,ps_st.unitdel,ps_st.taut,ps_st.cut,ps_st.dup,ps_st.rewritten,
                    ps_st.steps,ps_st.eqres,ps_st.uchecks,ps_st.checks,ps_st.rchecks);
  return total;
}

#ifdef __cplusplus
}
#endif
