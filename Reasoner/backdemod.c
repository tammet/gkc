/*

Copyright (C) Tanel Tammet 2004-2026

Contact: tanel.tammet@gmail.com

This file is part of GKC.

GKC is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

GKC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with GKC.  If not, see <http://www.gnu.org/licenses/>.

*/

 /** @file backdemod.c
 *  Backward demodulation (the strategy key back_demod): the index of the
 *  terms of the active clauses and the rewriting of the active clauses by a
 *  picked positive unit equation.
 */

/* ====== Includes =============== */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"

/*
  The index. Every non-variable subterm t (at depth 1 or more of a literal;
  at most depth 2 with prohibit_deep_para) of every literal of an active
  clause is filed in each bucket of a shape that t has:

    KG   t is ground: the hash of the whole term
    Keq  f(t1,t2,...) with t1 and t2 equal: (f, arity)
    K12  f(t1,t2,...) with t1 and t2 not variables: (f, arity, top(t1), top(t2))
    K1   f(t1,...) with t1 not a variable: (f, arity, top(t1))
    K2   f(t1,t2,...) with t2 not a variable: (f, arity, top(t2))
    K0   f(...): (f, arity)

  A symbol is its gint; a number is a wild card (a number may have more than
  one encoding). An entry of a bucket is a clause with the largest size,
  depth and number of non-variable positions of its terms in the bucket. If
  l matches t (l*sigma = t), every shape of l is a shape of t with the same
  key, and t is not smaller than l in the three measures. A query of the
  side l walks one bucket: the shortest of the shapes of l. A clause also
  has three 64-bit masks: its symbols, its (symbol, argument, top of the
  argument) edges, and its paths of two edges with the pairs (symbol, top of
  argument 1, top of argument 2). A clause whose masks miss a bit of l
  cannot contain an instance of l. The entries of removed clauses are
  dropped from a bucket when a query meets them.
*/

#define BDI_TAG_G 1
#define BDI_TAG_EQ 2
#define BDI_TAG_12 3
#define BDI_TAG_1 4
#define BDI_TAG_2 5
#define BDI_TAG_0 6
#define BDI_TAG_C 7
#define BDI_WILD ((uint64_t)0x9e3779b97f4a7c15ULL)

typedef struct {
  gint cl;           // the offset of the active clause
  uint64_t sym, edge, trip;
} bdi_cl;

typedef struct {
  uint32_t idx;      // the clause in cls
  uint16_t size;
  uint8_t depth, nonvar;
} bdi_ent;

typedef struct {
  uint64_t key;      // 0: an empty slot
  bdi_ent* e;
  uint32_t n, cap;
  uint16_t size;
  uint8_t depth, nonvar;
} bdi_bucket;

typedef struct {
  bdi_cl* cls;
  uint32_t ncl, capcl;
  bdi_bucket* b;
  uint64_t nb, capb;
  uint64_t sym, edge, trip; // the masks of the clause filed now, or of the query
  uint32_t cur;             // the clause filed now
  int ins;                  // 1: file the subterms; 0: only the measures and the masks
  int failed;               // 1: an allocation failed; the index is not used
} wr_bdi_t;

typedef struct {
  int size, depth, nonvar, ground;
  uint64_t gh;
} bdi_info;

/* combines the hash h with the value v (the combine step of boost, then
   the first half of the final mix of MurmurHash3) */

static uint64_t bdi_mix(uint64_t h, uint64_t v) {
  h^=v+UINT64_C(0x9e3779b97f4a7c15)+(h<<6)+(h>>2);
  h^=h>>33; h*=UINT64_C(0xff51afd7ed558ccd); h^=h>>33;
  return h;
}

static uint64_t bdi_key(uint64_t k) { return k|1; } // 0 marks an empty slot

static int bdi_isnumber(gint x) { return issmallint(x) || isfullint(x) || isfulldouble(x); }

/* the symbol of a non-variable x with its arity, or BDI_WILD */

static uint64_t bdi_sym(glb* g, gint x) {
  gptr ptr;
  gint fun;
  int start, len;
  if (!isdatarec(x)) return bdi_isnumber(x) ? BDI_WILD : (uint64_t)x;
  ptr=decode_record(g->db,x);
  len=get_record_len(ptr);
  start=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
  fun=ptr[start];
  if (isdatarec(fun) || isvar(fun) || bdi_isnumber(fun)) return BDI_WILD;
  return bdi_mix((uint64_t)fun,(uint64_t)(RECORD_HEADER_GINTS+len-start));
}

/* a measure cut to the size of its field in bdi_ent */

static int bdi_clamp8(int v) { return v>255 ? 255 : v; }
static int bdi_clamp16(int v) { return v>65535 ? 65535 : v; }

/* the bucket of key in the open-addressing table of buckets (linear
   probing); with create, a missing bucket is made, and the table (first
   4096 slots) doubles when it would be more than half full. Returns NULL
   when the bucket is missing (create 0) or an allocation failed (then
   x->failed is set). */

static bdi_bucket* bdi_find(wr_bdi_t* x, uint64_t key, int create) {
  uint64_t i, j;
  key=bdi_key(key);
  if (!(x->b)) {
    if (!create) return NULL;
    x->capb=1<<12;
    x->b=sys_malloc(sizeof(bdi_bucket)*(x->capb));
    if (!(x->b)) { x->failed=1; return NULL; }
    memset(x->b,0,sizeof(bdi_bucket)*(x->capb));
    x->nb=0;
  }
  i=key&(x->capb-1);
  while(x->b[i].key) {
    if (x->b[i].key==key) return &(x->b[i]);
    i=(i+1)&(x->capb-1);
  }
  if (!create) return NULL;
  if (2*((x->nb)+1)>x->capb) {
    bdi_bucket* ob=x->b; uint64_t oc=x->capb;
    bdi_bucket* nbk=sys_malloc(sizeof(bdi_bucket)*oc*2);
    if (!nbk) { x->failed=1; return NULL; }
    memset(nbk,0,sizeof(bdi_bucket)*oc*2);
    x->b=nbk; x->capb=oc*2;
    for(j=0;j<oc;j++) if (ob[j].key) {
      i=ob[j].key&(x->capb-1);
      while(nbk[i].key) i=(i+1)&(x->capb-1);
      nbk[i]=ob[j];
    }
    sys_free(ob);
    i=key&(x->capb-1);
    while(x->b[i].key) i=(i+1)&(x->capb-1);
  }
  x->b[i].key=key; (x->nb)++;
  return &(x->b[i]);
}

/* files the clause x->cur in the bucket of key with the measures of one of
   its terms; a clause has one entry per bucket (the entries of the clause
   filed now are last), which keeps the largest measures. The bucket keeps
   the largest measures of all its entries. */

static void bdi_put(wr_bdi_t* x, uint64_t key, int size, int depth, int nonvar) {
  bdi_bucket* b=bdi_find(x,key,1);
  bdi_ent* e;
  int sz=bdi_clamp16(size), dp=bdi_clamp8(depth), nv=bdi_clamp8(nonvar);
  if (!b) return;
  if (b->n>0 && b->e[b->n-1].idx==x->cur) {
    // the clause is in the bucket: the largest measures
    e=&(b->e[b->n-1]);
    if (sz>e->size) e->size=sz;
    if (dp>e->depth) e->depth=dp;
    if (nv>e->nonvar) e->nonvar=nv;
  } else {
    if (b->n>=b->cap) {
      bdi_ent* ne=sys_realloc(b->e,sizeof(bdi_ent)*(b->cap ? 2*b->cap : 4));
      if (!ne) { x->failed=1; return; }
      b->e=ne; b->cap=(b->cap ? 2*b->cap : 4);
    }
    e=&(b->e[b->n++]);
    e->idx=x->cur; e->size=sz; e->depth=dp; e->nonvar=nv;
  }
  if (sz>b->size) b->size=sz;
  if (dp>b->depth) b->depth=dp;
  if (nv>b->nonvar) b->nonvar=nv;
}

/* is a term at depth filed: not the atom itself (depth 0), and with
   prohibit_deep_para at most depth 2, as paramodulation into it */

static int bdi_fileable(glb* g, int depth) {
  return depth>=1 && (!(g->prohibit_deep_para) || depth<=2);
}

/* the measures of the term t at depth depth; files t (x->ins) and sets the
   masks */

static bdi_info bdi_walk(glb* g, wr_bdi_t* x, gint t, int depth) {
  bdi_info r, c, c1, c2;
  gptr ptr, aptr;
  gint arg, a1=0, a2=0, sub;
  int start, len, k, i, j, alen, astart;
  uint64_t hf, ha, haj;
  memset(&r,0,sizeof(r));
  memset(&c1,0,sizeof(c1)); memset(&c2,0,sizeof(c2));
  if (isvar(t)) { r.size=1; r.depth=1; return r; }
  if (!isdatarec(t)) {
    hf=bdi_sym(g,t);
    x->sym|=UINT64_C(1)<<(hf&63);
    r.size=1; r.depth=1; r.nonvar=1; r.ground=1; r.gh=bdi_mix(BDI_TAG_C,hf);
    if (x->ins && bdi_fileable(g,depth)) bdi_put(x,bdi_mix(BDI_TAG_G,r.gh),1,1,1);
    return r;
  }
  ptr=decode_record(g->db,t);
  len=get_record_len(ptr);
  start=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
  k=RECORD_HEADER_GINTS+len-start-1;
  hf=bdi_sym(g,t);
  x->sym|=UINT64_C(1)<<(hf&63);
  r.size=1; r.depth=1; r.nonvar=1; r.ground=1; r.gh=bdi_mix(hf,(uint64_t)k);
  for(i=1;i<=k;i++) {
    arg=ptr[start+i];
    c=bdi_walk(g,x,arg,depth+1);
    if (i==1) { c1=c; a1=arg; } else if (i==2) { c2=c; a2=arg; }
    r.size+=c.size;
    if (c.depth+1>r.depth) r.depth=c.depth+1;
    r.nonvar+=c.nonvar;
    r.ground=r.ground && c.ground;
    if (r.ground) r.gh=bdi_mix(r.gh,c.gh);
    if (!isvar(arg)) {
      ha=bdi_sym(g,arg);
      x->edge|=UINT64_C(1)<<(bdi_mix(bdi_mix(hf,(uint64_t)i),ha)&63);
      if (isdatarec(arg)) {
        aptr=decode_record(g->db,arg);
        alen=get_record_len(aptr);
        astart=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
        for(j=1;j<RECORD_HEADER_GINTS+alen-astart;j++) {
          sub=aptr[astart+j];
          if (isvar(sub)) continue;
          haj=bdi_sym(g,sub);
          x->trip|=UINT64_C(1)<<(bdi_mix(bdi_mix(bdi_mix(hf,(uint64_t)i),bdi_mix(ha,(uint64_t)j)),haj)&63);
        }
      }
    }
  }
  if (k>=2 && !isvar(a1) && !isvar(a2))
    x->trip|=UINT64_C(1)<<(bdi_mix(bdi_mix(hf,bdi_sym(g,a1)),bdi_sym(g,a2))&63);
  if (!r.ground) r.gh=0;
  if (x->ins && bdi_fileable(g,depth)) {
    if (k==0 || r.ground) bdi_put(x,bdi_mix(BDI_TAG_G,r.gh),r.size,r.depth,r.nonvar);
    if (k>=1) {
      bdi_put(x,bdi_mix(BDI_TAG_0,hf),r.size,r.depth,r.nonvar);
      if (!isvar(a1)) bdi_put(x,bdi_mix(bdi_mix(BDI_TAG_1,hf),bdi_sym(g,a1)),r.size,r.depth,r.nonvar);
      if (k>=2 && !isvar(a2)) bdi_put(x,bdi_mix(bdi_mix(BDI_TAG_2,hf),bdi_sym(g,a2)),r.size,r.depth,r.nonvar);
      if (k>=2 && !isvar(a1) && !isvar(a2))
        bdi_put(x,bdi_mix(bdi_mix(bdi_mix(BDI_TAG_12,hf),bdi_sym(g,a1)),bdi_sym(g,a2)),r.size,r.depth,r.nonvar);
      if (k>=2 && c1.size==c2.size && c1.depth==c2.depth && c1.nonvar==c2.nonvar &&
          c1.ground==c2.ground && c1.gh==c2.gh && wr_equal_term(g,a1,a2,1))
        bdi_put(x,bdi_mix(BDI_TAG_EQ,hf),r.size,r.depth,r.nonvar);
    }
  }
  return r;
}

/* the index needs the term layout of the unification (unify_samelen, no
   unify_maxuseterms limit); otherwise it is marked failed and not used */

static int bdi_usable(glb* g) {
  return (g->unify_samelen) && !(g->unify_maxuseterms);
}

/* file the terms of the active clause cl */

void wr_bdi_insert(glb* g, gptr cl) {
  void* db=g->db;
  wr_bdi_t* x=(wr_bdi_t*)(g->bd_index);
  gint atom, yi;
  gptr ptr;
  int len, i, f, start, end;
  if (!(g->back_demod) || wg_in_attached_kb(cl)) return;
  if (!x) {
    x=sys_malloc(sizeof(wr_bdi_t));
    if (!x) return;
    memset(x,0,sizeof(wr_bdi_t));
    (g->bd_index)=x;
    if (!bdi_usable(g)) x->failed=1;
  }
  if (x->failed) return;
  if (x->ncl>=x->capcl) {
    bdi_cl* nc=sys_realloc(x->cls,sizeof(bdi_cl)*(x->capcl ? 2*x->capcl : 1024));
    if (!nc) { x->failed=1; return; }
    x->cls=nc; x->capcl=(x->capcl ? 2*x->capcl : 1024);
  }
  x->cur=x->ncl; x->ins=1; x->sym=0; x->edge=0; x->trip=0;
  len=(wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1);
  for(i=0;i<len;i++) {
    atom=(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,i) : encode_record(db,cl));
    if (!isdatarec(atom) || wr_answer_lit(g,atom)) continue;
    ptr=decode_record(db,atom);
    start=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
    end=RECORD_HEADER_GINTS+get_record_len(ptr);
    for(f=start;f<end;f++) {
      yi=ptr[f];
      if (f==start && !isdatarec(yi)) continue; // the predicate symbol
      bdi_walk(g,x,yi,1);
    }
  }
  x->cls[x->ncl].cl=pto(db,cl);
  x->cls[x->ncl].sym=x->sym; x->cls[x->ncl].edge=x->edge; x->cls[x->ncl].trip=x->trip;
  (x->ncl)++;
}

/* frees the index of g, its buckets and its clause list */

void wr_bdi_free(glb* g) {
  wr_bdi_t* x=(wr_bdi_t*)(g->bd_index);
  uint64_t i;
  if (!x) return;
  if (x->b) {
    for(i=0;i<x->capb;i++) if (x->b[i].key && x->b[i].e) sys_free(x->b[i].e);
    sys_free(x->b);
  }
  if (x->cls) sys_free(x->cls);
  sys_free(x);
  (g->bd_index)=NULL;
}

/* ------- the rewriting ------- */

/* is the match on the variable stack a renaming: every variable of l bound
   to a variable, no two to the same one */

static int bd_is_variant(glb* g) {
  gptr vs=g->varstack;
  gint k, j, n=vs[1], v;
  for(k=2;k<n;k++) {
    v=*((gptr)(vs[k]));
    if (!isvar(v)) return 0;
    for(j=2;j<k;j++) if (*((gptr)(vs[j]))==v) return 0;
  }
  return 1;
}

/* the encompassment condition when ycl is a positive unit equation u=v and
   the matched term is its whole side (isleft: u): ycl is removed only when
   the match is not a renaming, or the matched side is the smaller side, or
   the other side is greater than the instance of r */

static int bd_encompassment_ok(glb* g, gint yatom, int isleft, gint r) {
  gptr ptr=decode_record(g->db,yatom);
  gint u=ptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)], v=ptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
  int ord;
  if (!bd_is_variant(g)) return 1;
  ord=wr_order_eqterms(g,u,v,NULL);
  if ((isleft && ord==2) || (!isleft && ord==1)) return 1;
  return wr_order_eqterms(g,(isleft ? v : u),r,(g->varbanks))==1;
}

typedef struct {
  gint l, r, xatom;     // the side, the other side, the atom of the given clause
  gptr xcl, xcl_as_active;
  int bdord, leftflag;
  uint64_t lsym;        // bdi_sym of l
  gptr ycl;
  gint yatom;           // the atom of ycl when ycl is a positive unit equation, else 0
  int litnr;
  int done;             // 1: ycl was handled (removed or restored)
} bd_ctx;

/* the processing of the rewritten form of ycl at path; returns 1 when the
   search must stop */

static int bd_rewrite(glb* g, bd_ctx* c, gint path) {
  int proof0=(g->proof_found), save_dd, r;
  if (!wr_bd_mark(g,c->ycl)) return 0;
  save_dd=(g->demod_derived);
  (g->demod_derived)=1;
  (g->bd_open)=1; (g->bd_reason)=WR_BD_R_NONE;
  wr_process_paramodulate_result(g,c->xatom,c->xcl,0,c->ycl,c->xcl_as_active,c->l,c->r,path,c->leftflag,1);
  r=(g->bd_reason);
  (g->bd_open)=0; (g->bd_reason)=WR_BD_R_NONE;
  (g->demod_derived)=save_dd;
  // the removal stays when the rewritten form was kept, redundant (a
  // tautology, a true literal such as s=s, subsumed by an active clause) or
  // a proof; a hard limit (buffer, time) undoes it
  if (!(WR_AVATAR(g) && wr_avatar_conflicted(g)) &&
      (r==WR_BD_R_KEPT || r==WR_BD_R_REDUNDANT || r==WR_BD_R_PROOF || ((g->proof_found) && !proof0))) {
    (g->stat_bd_deleted)++;
    if ((g->proof_found) && !proof0) (g->stat_bd_proofs)++;
  } else {
    wr_bd_unmark(g,c->ycl);
    (g->stat_bd_restored)++;
    if (r==WR_BD_R_WEIGHT) (g->stat_bd_restored_weight)++;
    else if (r==WR_BD_R_LIMIT) (g->stat_bd_restored_limit)++;
    else if (r==WR_BD_R_QUEUE) (g->stat_bd_restored_queue)++;
    else if (r==WR_BD_R_SELECTION) (g->stat_bd_restored_selection)++;
    else if (r==WR_BD_R_TIME) (g->stat_bd_restored_time)++;
    else if (r==WR_BD_R_BUFFER) (g->stat_bd_restored_buffer)++;
    else (g->stat_bd_restored_other)++;
  }
  c->done=1;
  if ((g->proof_found) && wr_enough_answers(g)) return 1;
  if ((g->alloc_err) || (g->derived_overflow_timeout)) return 1;
  return 0;
}

/* the terms of a literal of ycl in the order and with the positions of
   wr_cl_store_para_subterms (the term itself before its arguments): the
   first instance of l that passes the tests is rewritten. Returns 1 when
   the search must stop. */

static int bd_walk_term(glb* g, bd_ctx* c, gint t, int depth, int* termpath) {
  gptr ptr;
  gint yi;
  int orig=*termpath, len, istart, ilimit, i;
  if (c->done) return 0;
  if (*termpath>PARA_TERMPATH_MAXPOS) return 0;
  if (isvar(t)) return 0;
  if (bdi_fileable(g,depth) && bdi_sym(g,t)==c->lsym) {
    if (wr_match_term(g,c->l,t,1)) { // uniquestrflag=1; binds the variables of l only
      (g->stat_bd_matches)++;
      if (c->bdord==3 && wr_order_eqterms(g,c->l,c->r,(g->varbanks))!=1) {
        // back_demod 2: the instance of the unorientable equation is not oriented
      } else if (c->yatom && depth==1 && !bd_encompassment_ok(g,c->yatom,orig==1,c->r)) {
        (g->stat_bd_encomp_skip)++;
      } else {
        int stop=bd_rewrite(g,c,wr_encode_para_termpath(g,c->litnr,orig));
        wr_clear_varstack(g,g->varstack);
        return stop;
      }
    }
    wr_clear_varstack(g,g->varstack);
  }
  if (!isdatarec(t)) return 0;
  ptr=decode_record(g->db,t);
  len=get_record_len(ptr);
  istart=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
  ilimit=RECORD_HEADER_GINTS+len;
  for(i=istart;i<ilimit && !(c->done);i++) {
    yi=ptr[i];
    if (i==istart && !isdatarec(yi)) continue; // the function symbol
    (*termpath)++;
    if (bd_walk_term(g,c,yi,depth+1,termpath)) return 1;
  }
  return 0;
}

/* the literals of ycl (at most PARA_TERMPATH_MAXLITNR+1, answer literals
   skipped), each walked by bd_walk_term until ycl is handled; c->yatom is
   set for a positive unit equation, for the encompassment condition.
   Returns 1 when the search must stop. */

static int bd_walk_clause(glb* g, bd_ctx* c) {
  void* db=g->db;
  gptr ycl=c->ycl, ptr;
  gint atom, yi;
  int ruleflag=wg_rec_is_rule_clause(db,ycl), len, i, f, start, end, termpath, positive;
  len=(ruleflag ? wg_count_clause_atoms(db,ycl) : 1);
  c->done=0;
  for(i=0;i<len && i<=PARA_TERMPATH_MAXLITNR && !(c->done);i++) {
    atom=(ruleflag ? wg_get_rule_clause_atom(db,ycl,i) : encode_record(db,ycl));
    if (!isdatarec(atom) || wr_answer_lit(g,atom)) continue;
    positive=(ruleflag ? !wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,ycl,i)) : 1);
    c->yatom=((len==1 && positive && wr_equality_atom(g,atom)) ? atom : 0);
    c->litnr=i;
    ptr=decode_record(db,atom);
    start=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
    end=RECORD_HEADER_GINTS+get_record_len(ptr);
    termpath=0;
    for(f=start;f<end && !(c->done);f++) {
      yi=ptr[f];
      if (f==start && !isdatarec(yi)) continue; // the predicate symbol
      termpath++;
      if (bd_walk_term(g,c,yi,1,&termpath)) return 1;
    }
  }
  return 0;
}

/* the rewriting of the active clauses with the side l of the given equation
   (the other side r); returns 1 when the search must stop */

static int bd_side(glb* g, bd_ctx* c) {
  void* db=g->db;
  wr_bdi_t* x=(wr_bdi_t*)(g->bd_index);
  bdi_info li;
  bdi_bucket* b, *best=NULL;
  uint64_t keys[5], hf, lsymm, ledge, ltrip;
  int nk=0, k, lsz, ldp, lnv, ar;
  uint32_t i;
  gptr ptr, ycl;
  gint a1=0, a2=0, xh=wr_get_history(g,c->xcl_as_active);
  if (isvar(c->l)) return 0;
  // the measures and the masks of l
  x->ins=0; x->sym=0; x->edge=0; x->trip=0;
  li=bdi_walk(g,x,c->l,1);
  lsymm=x->sym; ledge=x->edge; ltrip=x->trip;
  lsz=bdi_clamp16(li.size); ldp=bdi_clamp8(li.depth); lnv=bdi_clamp8(li.nonvar);
  c->lsym=bdi_sym(g,c->l);
  if (li.ground) {
    keys[nk++]=bdi_mix(BDI_TAG_G,li.gh);
  } else {
    ptr=decode_record(db,c->l);
    ar=RECORD_HEADER_GINTS+get_record_len(ptr)-(RECORD_HEADER_GINTS+(g->unify_firstuseterm))-1;
    hf=c->lsym;
    if (ar>=1) a1=ptr[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1];
    if (ar>=2) a2=ptr[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+2];
    if (ar>=2 && wr_equal_term(g,a1,a2,1)) keys[nk++]=bdi_mix(BDI_TAG_EQ,hf);
    if (ar>=2 && !isvar(a1) && !isvar(a2)) keys[nk++]=bdi_mix(bdi_mix(bdi_mix(BDI_TAG_12,hf),bdi_sym(g,a1)),bdi_sym(g,a2));
    if (ar>=1 && !isvar(a1)) keys[nk++]=bdi_mix(bdi_mix(BDI_TAG_1,hf),bdi_sym(g,a1));
    if (ar>=2 && !isvar(a2)) keys[nk++]=bdi_mix(bdi_mix(BDI_TAG_2,hf),bdi_sym(g,a2));
    keys[nk++]=bdi_mix(BDI_TAG_0,hf);
  }
  // every key of l must have a bucket: the shortest one is walked
  for(k=0;k<nk;k++) {
    b=bdi_find(x,keys[k],0);
    if (!b || !(b->n) || b->size<lsz || b->depth<ldp || b->nonvar<lnv) return 0;
    if (!best || b->n<best->n) best=b;
  }
  (g->stat_bd_demods)++;
  for(i=0;i<best->n;i++) {
    bdi_ent e=best->e[i];
    (g->stat_bd_scanned)++;
    if (e.size<lsz || e.depth<ldp || e.nonvar<lnv) continue;
    ycl=otp(db,x->cls[e.idx].cl);
    if (WR_BD_DEAD(g,ycl)) {
      // removed for good: dropped from the bucket
      best->e[i]=best->e[best->n-1]; (best->n)--; i--;
      continue;
    }
    if ((lsymm & ~(x->cls[e.idx].sym)) || (ledge & ~(x->cls[e.idx].edge)) || (ltrip & ~(x->cls[e.idx].trip))) continue;
    if (ycl==c->xcl_as_active || wr_get_history(g,ycl)==xh) continue;
    if (WR_AVATAR(g) && !wr_avatar_subsumes(g,c->xcl_as_active,ycl)) continue;
    if ((g->up_index) && wr_up_unusable(g,ycl)) continue;
    if ((g->back_subsume) && wr_get_cl_backsubsumed(g,ycl)) continue;
    (g->stat_bd_candidates)++;
    c->ycl=ycl;
    if (bd_walk_clause(g,c)) return 1;
    if (c->done && wr_time_limit_reached(g)) return 1;
  }
  return 0;
}

/* the backward demodulation step of the given clause: when given_cl is a
   positive unit equation with an oriented side (or, with back_demod 2, an
   unorientable one), the active clauses with an instance of the greater
   side are rewritten. Called after the activation of the given clause and
   before the inferences. Returns 1 when the search must stop. */

int wr_back_demod_given(glb* g, gptr given_cl, gptr given_cl_as_active) {
  void* db=g->db;
  wr_bdi_t* x=(wr_bdi_t*)(g->bd_index);
  gint atom, a, b;
  gptr tptr;
  int ord;
  bd_ctx c;
  if (!x || x->failed || !(x->ncl)) return 0;
  if (wg_rec_is_rule_clause(db,given_cl)) {
    if (wg_count_clause_atoms(db,given_cl)!=1) return 0;
    if (wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,given_cl,0))) return 0;
    atom=wg_get_rule_clause_atom(db,given_cl,0);
  } else {
    atom=encode_record(db,given_cl);
  }
  if (!isdatarec(atom) || !wr_equality_atom(g,atom)) return 0;
  tptr=decode_record(db,atom);
  if (get_record_len(tptr)<(g->unify_firstuseterm)+3) return 0;
  a=tptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
  b=tptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
  ord=wr_order_eqterms(g,a,b,NULL);
  memset(&c,0,sizeof(c));
  c.xatom=atom; c.xcl=given_cl; c.xcl_as_active=given_cl_as_active;
  if (ord==1 || (ord==3 && (g->back_demod)==2)) {
    c.l=a; c.r=b; c.bdord=ord; c.leftflag=1;
    if (bd_side(g,&c)) return 1;
  }
  if (ord==2 || (ord==3 && (g->back_demod)==2)) {
    c.l=b; c.r=a; c.bdord=(ord==2 ? 1 : 3); c.leftflag=0;
    if (bd_side(g,&c)) return 1;
  }
  return 0;
}

#ifdef __cplusplus
}
#endif
