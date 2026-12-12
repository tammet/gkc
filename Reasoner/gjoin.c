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

 /** @file gjoin.c
 *  Ground joinability of positive unit equations (the strategy key ground_join).
 *
 *  A positive unit equation s=t is ground joinable when for every ground
 *  substitution the two instances of its sides rewrite to the same term
 *  with the demodulators and with the oriented instances of the
 *  unorientable active equations, each step by an equation instance
 *  smaller than the tested instance. Such an equation is redundant and is
 *  discarded. The test covers all ground substitutions with the orders of
 *  the variables: for an order, the variables of equal rank are merged into
 *  one, and the comparison of terms (Reasoner/order.c) holds for every
 *  ground substitution that agrees with the order (g->gj_ranks).
 *
 *  The orders: rank vectors over the variables in their preorder of first
 *  occurrence, each onto 0..k-1 (541 for 5 variables). First the identity
 *  (all variables different), then all variables equal, then the others in
 *  lexicographic order of the vector. The test ends at the first order that
 *  fails, at the step budget GJ_BUDGET, or at a full buffer, and the
 *  equation is then kept.
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"

#define GJ_BUF_GINTS (1<<20) // the buffer of the instances and normal forms of a test

/* the symbols of t in preorder (each field of a record, the function symbol
   included) added to *syms up to cap, and the distinct variables in their
   order of first occurrence into vs (n of them); 0 when a limit is passed */

static int gj_scan(glb* g, gint t, gint* vs, int* n, long* syms, long cap) {
  gptr tp;
  int i, j, start, end;
  if (isvar(t)) {
    (*syms)++;
    for(j=0;j<*n;j++) if (vs[j]==t) break;
    if (j==*n) {
      if (*n>=GJ_MAXVARS) return 0;
      vs[(*n)++]=t;
    }
    return (*syms<=cap);
  }
  if (!isdatarec(t)) { (*syms)++; return (*syms<=cap); }
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,tp);
  for(i=start;i<end;i++) {
    if (isdatarec(tp[i]) || isvar(tp[i])) {
      if (!gj_scan(g,tp[i],vs,n,syms,cap)) return 0;
    } else {
      (*syms)++;
      if (*syms>cap) return 0;
    }
  }
  return 1;
}

/* the instance of t with each variable vs[i] replaced by rep[i], in the
   build buffer (the buffer of the test) */

static gint gj_inst(glb* g, gint t, gint* vs, gint* rep, int n) {
  gptr xp, yp;
  gint xlen, c;
  int i, j;
  if (isvar(t)) {
    for(j=0;j<n;j++) if (vs[j]==t) return rep[j];
    return t;
  }
  if (!isdatarec(t)) return t;
  xp=decode_record(g->db,t);
  xlen=get_record_len(xp);
  yp=wr_alloc_from_cvec(g,g->build_buffer,(RECORD_HEADER_GINTS+xlen));
  if (yp==NULL) return WG_ILLEGAL;
  for(i=0;i<RECORD_HEADER_GINTS+(g->unify_firstuseterm);i++) yp[i]=xp[i];
  for(;i<RECORD_HEADER_GINTS+xlen;i++) {
    if (isdatarec(xp[i]) || isvar(xp[i])) {
      c=gj_inst(g,xp[i],vs,rep,n);
      if (c==WG_ILLEGAL) return WG_ILLEGAL;
      yp[i]=c;
    } else {
      yp[i]=xp[i];
    }
  }
  return encode_record(g->db,yp);
}

/* the next rank vector of n elements in lexicographic order over 0..n-1;
   0 after the last */

static int gj_next(int* r, int n) {
  int i;
  for(i=n-1;i>=0;i--) {
    if (r[i]<n-1) { r[i]++; return 1; }
    r[i]=0;
  }
  return 0;
}

/* 1 when the ranks of r are onto 0..k-1 for some k: an order of the
   variables with ties; and the kind: 1 the identity, 2 all equal */

static int gj_onto(int* r, int n, int* kind) {
  int seen[GJ_MAXVARS], i, k=0, id=1, eq=1;
  for(i=0;i<n;i++) seen[i]=0;
  for(i=0;i<n;i++) {
    seen[r[i]]=1;
    if (r[i]>k) k=r[i];
    if (r[i]!=i) id=0;
    if (r[i]!=0) eq=0;
  }
  for(i=0;i<=k;i++) if (!seen[i]) return 0;
  *kind=(id ? 1 : (eq ? 2 : 0));
  return 1;
}

/* one order r of the n variables vs of a=b: 1 the instance joins, 0 not,
   -1 the test ends with the equation kept (the step budget, a full buffer,
   a time limit) */

static int gj_order(glb* g, gint a, gint b, gint* vs, int* r, int n, gint* budget) {
  gj_ranks_t ranks;
  gint rep[GJ_MAXVARS], u, v, nu, nv, rew0;
  int i, j, hit;
  // the representative of a class of equal variables: its first variable
  ranks.n=0;
  for(i=0;i<n;i++) {
    for(j=0;j<i;j++) if (r[j]==r[i]) break;
    rep[i]=vs[j];
    if (j==i) { ranks.var[ranks.n]=vs[i]; ranks.rank[ranks.n]=r[i]; ranks.n++; }
  }
  if (ranks.n<n) {
    u=gj_inst(g,a,vs,rep,n);
    v=(u==WG_ILLEGAL ? WG_ILLEGAL : gj_inst(g,b,vs,rep,n));
    if (v==WG_ILLEGAL) return -1;
  } else {
    u=a; v=b;
  }
  if (wr_equal_term(g,u,v,1)) return 1;
  if (*budget<=0) { (g->stat_gj_budget)++; return -1; }
  (g->gj_ranks)=&ranks;
  rew0=(g->tmp_rewrites);
  wr_gj_watch_begin(g,g->build_buffer,*budget);
  nu=wr_gj_side_norm(g,u,v,a);
  nv=(nu==WG_ILLEGAL ? WG_ILLEGAL : wr_gj_side_norm(g,v,u,b));
  hit=(g->demod_rw_hit);
  wr_rewrite_watch_end(g,g->build_buffer);
  (g->demod_rw_hit)=0;
  (g->gj_ranks)=NULL;
  *budget-=((g->tmp_rewrites)-rew0);
  if (hit==1) { (g->stat_gj_budget)++; return -1; }
  if (hit || nu==WG_ILLEGAL || nv==WG_ILLEGAL || (g->gj_overflow) || (g->alloc_err)) return -1;
  return (wr_equal_term(g,nu,nv,1) ? 1 : 0);
}

/* the test of the clause cl at the pick (keep 0) or before the keep of a
   derived clause (keep 1): 1 when cl is a ground joinable positive unit
   equation (the caller discards it), else 0. self is a clause that the
   rewriting must not use (the filed picked clause), or NULL. Nothing of the
   test is written to a clause, a tree, a hash or a cache; the state of the
   rewriting is restored. */

int wr_gj_test(glb* g, gptr cl, gptr self, int keep) {
  void* db=g->db;
  gint atom, meta, a, b, vs[GJ_MAXVARS], start, budget;
  gptr tp;
  int n=0, i, res, kind, r[GJ_MAXVARS];
  long syms;
#ifdef _WIN32
  clock_t t0, t1; // MSVC has no clock_gettime
#else
  struct timespec t0, t1;
#endif
  // the saved state of the rewriting
  int s_subst, s_rename, s_rewrite, s_comp, s_guard, s_rwbase, s_oldform, s_depth;
  gint s_calc;
  gint s_clvec1, s_tmprew, s_rwstop, s_wordstop, s_testat, s_wordtestat, s_rew0, s_word0;
  long s_dmut, s_dmur;
  int s_hit;
  gptr s_buffer, s_self;

  if (!(g->ground_join) || (keep && (g->ground_join)<2)) return 0;
  if ((g->term_ordering)!=TERM_ORDER_KBO && (g->term_ordering)!=TERM_ORDER_LPO) return 0;
  if ((g->dmi_index)==(void*)1) return 0; // the tree failed: off for the rest of the run
  if (!(g->dmi_index) && (!(g->dmu_index) || (g->dmu_index)==(void*)1)) return 0; // nothing rewrites
  if ((g->alloc_err) || (g->proof_found)) return 0;
  // a positive unit equation
  if (wg_rec_is_rule_clause(db,cl)) {
    if (wg_count_clause_atoms(db,cl)!=1) return 0;
    meta=wg_get_rule_clause_atom_meta(db,cl,0);
    if (wg_atom_meta_is_neg(db,meta)) return 0;
    atom=wg_get_rule_clause_atom(db,cl,0);
  } else {
    atom=encode_record(db,cl);
  }
  if (!isdatarec(atom) || !wr_equality_atom(g,atom)) return 0;
  tp=rotp(g,atom);
  if (get_record_len(tp)<(g->unify_firstuseterm)+3) return 0;
  a=tp[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
  b=tp[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
  // the limits
  syms=0;
  if (!gj_scan(g,a,vs,&n,&syms,GJ_MAXSYMS)) { (g->stat_gj_skipped)++; return 0; }
  syms=0;
  if (!gj_scan(g,b,vs,&n,&syms,GJ_MAXSYMS)) { (g->stat_gj_skipped)++; return 0; }
  // the variables of the equation are free (the comparison reads their cells)
  for(i=0;i<n;i++) {
    if (VARVAL_DIRECT(vs[i],(g->varbanks))!=UNASSIGNED) { (g->stat_gj_bound)++; return 0; }
  }
  if (!(g->gj_termbuf)) {
    (g->gj_termbuf)=wr_cvec_new(g,GJ_BUF_GINTS);
    if (!(g->gj_termbuf)) return 0;
    CVEC_NEXT(g->gj_termbuf)=2;
  }
  (g->stat_gj_tests)++;
  if (keep) (g->stat_gj_tests_keep)++;
#ifdef _WIN32
  t0=clock();
#else
  clock_gettime(CLOCK_MONOTONIC,&t0);
#endif
  // save the state of the rewriting
  s_subst=(g->build_subst); s_rename=(g->build_rename); s_rewrite=(g->build_rewrite);
  s_calc=(g->build_calc); s_comp=(g->use_comp_funs); s_buffer=(g->build_buffer);
  s_guard=(g->rewrite_guard); s_rwbase=(g->rw_base); s_oldform=(g->demod_oldform);
  s_depth=(g->rw_depth); s_self=(g->rewrite_self);
  s_clvec1=(g->rewrite_clvec)[1]; s_tmprew=(g->tmp_rewrites);
  s_rwstop=(g->demod_rw_stop); s_wordstop=(g->demod_rw_wordstop); s_hit=(g->demod_rw_hit);
  s_testat=(g->rw_test_at); s_wordtestat=(g->rw_word_test_at);
  s_rew0=(g->rw_watch_rew0); s_word0=(g->rw_watch_word0);
  s_dmut=(g->stat_dmu_tests); s_dmur=(g->stat_dmu_rewrites);
  // the build of the test: rewriting only, in the buffer of the test; the
  // bindings of a rewrite step go above the bindings on the stack (at the
  // keep: the unifier of the parents), and the right sides are normalised by
  // the full rebuild
  (g->build_subst)=0; (g->build_rename)=0; (g->build_calc)=0; (g->use_comp_funs)=0;
  (g->build_rewrite)=1;
  (g->build_buffer)=(g->gj_termbuf);
  (g->rw_base)=(g->varstack)[1];
  (g->demod_oldform)=1;
  (g->rewrite_guard)=0;
  (g->rewrite_self)=self;
  (g->gj_overflow)=0;
  (g->gj_active)=1;
  start=CVEC_NEXT(g->gj_termbuf);
  budget=GJ_BUDGET;
  res=1;
  // the identity, then all variables equal, then the other orders: every
  // rank vector that is onto (an order with ties), the two done first left
  // out (kind). The first order that does not join (0) or ends the test (-1)
  // keeps the equation
  for(i=0;i<n;i++) r[i]=i;
  res=gj_order(g,a,b,vs,r,n,&budget);
  (g->stat_gj_orders)++;
  if (res==1 && n>1) {
    CVEC_NEXT(g->gj_termbuf)=start;
    for(i=0;i<n;i++) r[i]=0;
    res=gj_order(g,a,b,vs,r,n,&budget);
    (g->stat_gj_orders)++;
  }
  if (res==1 && n>1) {
    for(i=0;i<n;i++) r[i]=0;
    while (res==1 && gj_next(r,n)) {
      if (!gj_onto(r,n,&kind) || kind) continue;
      CVEC_NEXT(g->gj_termbuf)=start;
      res=gj_order(g,a,b,vs,r,n,&budget);
      (g->stat_gj_orders)++;
    }
  }
  // restore
  CVEC_NEXT(g->gj_termbuf)=start;
  (g->gj_active)=0;
  (g->gj_ranks)=NULL;
  (g->gj_top_x)=0;
  (g->gj_top_check)=0;
  (g->stat_gj_steps)+=(g->tmp_rewrites)-s_tmprew;
  (g->build_subst)=s_subst; (g->build_rename)=s_rename; (g->build_rewrite)=s_rewrite;
  (g->build_calc)=s_calc; (g->use_comp_funs)=s_comp; (g->build_buffer)=s_buffer;
  (g->rewrite_guard)=s_guard; (g->rw_base)=s_rwbase; (g->demod_oldform)=s_oldform;
  (g->rw_depth)=s_depth; (g->rewrite_self)=s_self;
  (g->rewrite_clvec)[1]=s_clvec1; (g->tmp_rewrites)=s_tmprew;
  (g->demod_rw_stop)=s_rwstop; (g->demod_rw_wordstop)=s_wordstop; (g->demod_rw_hit)=s_hit;
  (g->rw_test_at)=s_testat; (g->rw_word_test_at)=s_wordtestat;
  (g->rw_watch_rew0)=s_rew0; (g->rw_watch_word0)=s_word0;
  (g->stat_dmu_tests)=s_dmut; (g->stat_dmu_rewrites)=s_dmur;
#ifdef _WIN32
  t1=clock();
  (g->stat_gj_usec)+=(long)((double)(t1-t0)*1000000.0/CLOCKS_PER_SEC);
#else
  clock_gettime(CLOCK_MONOTONIC,&t1);
  (g->stat_gj_usec)+=(long)((t1.tv_sec-t0.tv_sec)*1000000L+(t1.tv_nsec-t0.tv_nsec)/1000);
#endif
  if (res!=1) return 0;
  if (keep) (g->stat_gj_discarded_keep)++;
  else (g->stat_gj_discarded_pick)++;
  if (keep && (g->bd_open)) (g->stat_gj_discarded_bd)++;
  if ((g->print_level_flag)>=40 || (g->print_derived_cl)) {
    wr_printf("\nground_join discarded: ");
    wr_print_clause(g,cl);
    wr_printf("\n");
  }
  return 1;
}

#ifdef __cplusplus
}
#endif
