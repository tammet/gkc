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

 
 /** @file cutindex.c
 *  The two cut indexes of the picked and derived clauses: the double cut on the
 *  current literals of a picked clause (keys double_cut_exact, double_cut_pick_match)
 *  and the index of the unit clauses for the strong cut. Split from subsume.c.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <string.h>
#include "rincludes.h"  


/* ---- the double cut on the current literals of a picked clause ----

  double_cut_exact bit 1 and double_cut_pick_match. The literals are given as
  an array lits of n literals of LIT_WIDTH (meta, atom) as they stand after
  rewriting, calculation and unit cuts. One literal is cut: the first literal
  p (in order) for which a stored binary cutter has a literal of the other
  sign equal to (exact) or matching (double_cut_pick_match) the atom of p,
  and its other literal equal to or matching, with the same bindings, the
  atom of another literal q of the same sign. Exact cutters come from the
  buckets of the double cut; matching cutters from hash_doublepreds. Its key
  holds, for each literal of the pair, the predicate symbol, the sign and the
  top symbols of the first DCM_NARGS arguments. A variable argument of a
  cutter is filed as 0 (any symbol). The lookup tries, at each argument place
  of the target, its top symbol and 0; a variable of the target is a
  constant that only a cutter variable matches, so it tries 0 only. Each
  entry has a filing number, and the lookup takes the earliest filed cutter
  that matches: the same cutter as a walk of all binaries with the two
  predicate symbols in filing order. The matcher keeps the bindings of the
  cutter's variables in a local array: the target's variables are
  constants, so the two clauses are apart whatever their variable banks, and
  a failed candidate leaves nothing behind. */

#define DCM_MAXVARS 64
#define DCM_NARGS 2   // the argument places of an atom in the key

typedef struct { gint var[DCM_MAXVARS]; gint val[DCM_MAXVARS]; int n; } wr_dcm_map;

/* mixes x into the hash key k */
static uint64_t wr_dcm_mix(uint64_t k, uint64_t x) {
  k^=x+UINT64_C(0x9E3779B97F4A7C15)+(k<<6)+(k>>2);
  k*=UINT64_C(0xBF58476D1CE4E5B9); k^=k>>29;
  return k;
}

/* the key of an ordered pair of literals: the predicate symbol, the sign and
   the top argument symbols t[0..DCM_NARGS-1] of each */
static uint64_t wr_dcm_key(gint s1, int n1, gint* t1, gint s2, int n2, gint* t2) {
  uint64_t k=UINT64_C(0x243F6A8885A308D3);
  int i;
  k=wr_dcm_mix(k,(((uint64_t)s1)<<1)|(n1 ? 1 : 0));
  for(i=0;i<DCM_NARGS;i++) k=wr_dcm_mix(k,(uint64_t)t1[i]);
  k=wr_dcm_mix(k,(((uint64_t)s2)<<1)|(n2 ? 1 : 0));
  for(i=0;i<DCM_NARGS;i++) k=wr_dcm_mix(k,(uint64_t)t2[i]);
  k^=k>>31;
  return k;
}

/* the predicate symbol of an atom (the atom itself when it is not a record) */
static gint wr_dcm_sym(glb* g, gint atom) {
  if (!isdatarec(atom)) return atom;
  return ((gptr)decode_record(g->db,atom))[RECORD_HEADER_GINTS+(g->unify_funpos)];
}

/* the top symbol of an argument: the function symbol of a compound term, the
   gint of a constant, 0 for a variable */
static gint wr_dcm_top(glb* g, gint t) {
  gint s;
  if (isvar(t)) return 0;
  if (!isdatarec(t)) return t;
  s=((gptr)decode_record(g->db,t))[RECORD_HEADER_GINTS+(g->unify_funpos)];
  return (isvar(s) ? 0 : s);
}

/* the top symbols of the first DCM_NARGS arguments of an atom; 0 for an absent place */
static void wr_dcm_tops(glb* g, gint atom, gint* top) {
  gptr ap;
  int i, len;
  for(i=0;i<DCM_NARGS;i++) top[i]=0;
  if (!isdatarec(atom)) return;
  ap=decode_record(g->db,atom);
  len=get_record_len(ap);
  for(i=0;i<DCM_NARGS && (g->unify_funarg1pos)+i<len;i++)
    top[i]=wr_dcm_top(g,ap[RECORD_HEADER_GINTS+(g->unify_funarg1pos)+i]);
}

#ifdef GKC_DC_CHECK
/* the check build: every filed binary of the current run, for an exhaustive scan at each
   pick (a process-wide list, emptied while the run has filed nothing: with -parallel 0 one
   process runs many strategies, and the clauses of the earlier runs are gone) */
static gptr* wr_dc_all=NULL; static long wr_dc_nall=0, wr_dc_capall=0;
/* adds cl to the list of the check build, once; nothing when the memory runs out */
static void wr_dc_check_file(gptr cl) {
  long i;
  for(i=0;i<wr_dc_nall;i++) if (wr_dc_all[i]==cl) return;
  if (wr_dc_nall>=wr_dc_capall) {
    long nc=(wr_dc_capall ? 2*wr_dc_capall : 1024); gptr* na=(gptr*)realloc(wr_dc_all,sizeof(gptr)*nc);
    if (!na) return;
    wr_dc_all=na; wr_dc_capall=nc;
  }
  wr_dc_all[wr_dc_nall++]=cl;
}
#endif

/* file a two-literal clause into hash_doublepreds, in both orientations. An
   entry is three gints: the key, the filing number and the clause */
void wr_push_doublepred(glb* g, gptr cl) {
  void* db=g->db;
  gint* hasharr; gint a0, a1, m0, m1, s0, s1, idx, bucket, nbucket, seq; cvec vec; int o, n0, n1;
  gint t0[DCM_NARGS], t1[DCM_NARGS];
  uint64_t key;
  UNUSED(db);
  if (!(g->hash_doublepreds) || (g->inkb)) return;
#ifdef GKC_DC_CHECK
  if (!(g->dc_filed_seq)) wr_dc_nall=0; // the first filing of a run
  wr_dc_check_file(cl);
#endif
  hasharr=rotp(g,g->hash_doublepreds);
  a0=wg_get_rule_clause_atom(db,cl,0); a1=wg_get_rule_clause_atom(db,cl,1);
  m0=wg_get_rule_clause_atom_meta(db,cl,0); m1=wg_get_rule_clause_atom_meta(db,cl,1);
  s0=wr_dcm_sym(g,a0); s1=wr_dcm_sym(g,a1);
  n0=(wg_atom_meta_is_neg(db,m0) ? 1 : 0); n1=(wg_atom_meta_is_neg(db,m1) ? 1 : 0);
  wr_dcm_tops(g,a0,t0); wr_dcm_tops(g,a1,t1);
  seq=(g->dc_filed_seq)++;
  for(o=0;o<2;o++) {
    key=(o==0 ? wr_dcm_key(s0,n0,t0,s1,n1,t1) : wr_dcm_key(s1,n1,t1,s0,n0,t0));
    idx=1+(gint)(key%(uint64_t)(hasharr[0]-1));
    bucket=hasharr[idx];
    if (!bucket) {
      vec=wr_cvec_new(g,6);
      if (vec==NULL) { (g->alloc_err)=1; return; }
      bucket=rpto(g,vec); hasharr[idx]=bucket;
    }
    // the literals of a clause can be reordered in place when it is picked
    // (wr_sort_cl), so the entry holds the clause only; the lookup tries both
    // of its literals
    vec=wr_cvec_push(g,rotp(g,bucket),(gint)key);
    if (vec!=NULL) vec=wr_cvec_push(g,vec,seq);
    if (vec!=NULL) vec=wr_cvec_push(g,vec,rpto(g,cl));
    if (vec==NULL) { (g->alloc_err)=1; return; }
    nbucket=rpto(g,vec);
    if (nbucket!=bucket) hasharr[idx]=nbucket;
  }
}

/* one-way match of the cutter term pat onto the target term inst, with the
   bindings in m; the target's variables are constants */
static int wr_dcm_match(glb* g, gint pat, gint inst, wr_dcm_map* m) {
  gptr pp, ip; int i, plen, ilen;
  if (isvar(pat)) {
    for(i=0;i<m->n;i++) if (m->var[i]==pat) return wr_equal_term(g,m->val[i],inst,1);
    if (m->n>=DCM_MAXVARS) return 0;
    m->var[m->n]=pat; m->val[m->n]=inst; (m->n)++;
    return 1;
  }
  if (!isdatarec(pat)) return pat==inst;
  if (!isdatarec(inst)) return 0;
  pp=decode_record(g->db,pat); ip=decode_record(g->db,inst);
  plen=get_record_len(pp); ilen=get_record_len(ip);
  if (plen!=ilen) return 0;
  for(i=(g->unify_firstuseterm); i<plen; i++)
    if (!wr_dcm_match(g,pp[RECORD_HEADER_GINTS+i],ip[RECORD_HEADER_GINTS+i],m)) return 0;
  return 1;
}

/* the distinct variables of a term, added to vars (at most DCM_MAXVARS) */
static void wr_dcm_vars(glb* g, gint t, gint* vars, int* n) {
  gptr tp; int i, len;
  if (isvar(t)) {
    for(i=0;i<*n;i++) if (vars[i]==t) return;
    if (*n<DCM_MAXVARS) vars[(*n)++]=t;
    return;
  }
  if (!isdatarec(t)) return;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=(g->unify_firstuseterm); i<len; i++) wr_dcm_vars(g,tp[RECORD_HEADER_GINTS+i],vars,n);
}

/* the bindings form a variant: distinct variables, onto the variables of the two target atoms */
static int wr_dcm_variant(glb* g, wr_dcm_map* m, gint ap, gint aq) {
  gint tv[DCM_MAXVARS]; int tn=0, i, j;
  for(i=0;i<m->n;i++) {
    if (!isvar(m->val[i])) return 0;
    for(j=0;j<i;j++) if (m->val[j]==m->val[i]) return 0;
  }
  wr_dcm_vars(g,ap,tv,&tn); wr_dcm_vars(g,aq,tv,&tn);
  return tn==m->n;
}

/* the exact cut of literal p through the bucket of its atom: the companion
   of the cutter equals a literal q != p of the same sign. Returns the cutter
   or NULL */
static gptr wr_dc_exact_at(glb* g, gptr lits, int n, int p, gptr skipcl) {
  void* db=g->db;
  gint atom=lits[p*LIT_WIDTH+LIT_ATOM_POS], meta=lits[p*LIT_WIDTH+LIT_META_POS];
  int negp=(wg_atom_meta_is_neg(db,meta) ? 1 : 0), j, i, q;
  gint bucket; gptr b;
  UNUSED(db);
  if (!isdatarec(atom)) return NULL;
  bucket=wr_find_offset_termbucket(g,rotp(g,(negp ? g->hash_pos_grounddoubles : g->hash_neg_grounddoubles)),
                                   rotp(g,atom),wr_lit_hash(g,atom));
  if (!bucket) return NULL;
  b=rotp(g,bucket);
  for(j=2;j<b[0] && j<b[1]; j=j+2) {
    gptr ycl=rotp(g,b[j+1]);
    if (ycl==skipcl || WR_BD_DEAD(g,ycl)) continue; // WR_BD_DEAD: removed by back_demod
    (g->stat_dc_pick_cands)++;
    for(i=0;i<2;i++) {
      gint ya=wg_get_rule_clause_atom(db,ycl,i), ym=wg_get_rule_clause_atom_meta(db,ycl,i);
      gint za=wg_get_rule_clause_atom(db,ycl,1-i), zm=wg_get_rule_clause_atom_meta(db,ycl,1-i);
      if ((wg_atom_meta_is_neg(db,ym) ? 1 : 0)==negp) continue;
      if (!wr_equal_term(g,ya,atom,1)) continue;
      for(q=0;q<n;q++) {
        if (q==p) continue;
        if ((wg_atom_meta_is_neg(db,lits[q*LIT_WIDTH+LIT_META_POS]) ? 1 : 0)!=(wg_atom_meta_is_neg(db,zm) ? 1 : 0)) continue;
        if (wr_equal_term(g,za,lits[q*LIT_WIDTH+LIT_ATOM_POS],1)) return ycl;
      }
    }
  }
  return NULL;
}

/* does the binary ycl cut the target literal ap (sign negp) with the companion aq (sign negq)?
   0: no; 1: by a variant; 2: by a match that is not a variant (only for mode 2) */
static int wr_dcm_try(glb* g, gptr ycl, gint ap, int negp, gint aq, int negq, int mode) {
  void* db=g->db;
  int o;
  gint ya, ym, za, zm;
  wr_dcm_map m;
  UNUSED(db);
  for(o=0;o<2;o++) {
    ya=wg_get_rule_clause_atom(db,ycl,o); ym=wg_get_rule_clause_atom_meta(db,ycl,o);
    za=wg_get_rule_clause_atom(db,ycl,1-o); zm=wg_get_rule_clause_atom_meta(db,ycl,1-o);
    if ((wg_atom_meta_is_neg(db,ym) ? 1 : 0)==negp || (wg_atom_meta_is_neg(db,zm) ? 1 : 0)!=negq) continue;
    if (wr_dcm_sym(g,ya)!=wr_dcm_sym(g,ap) || wr_dcm_sym(g,za)!=wr_dcm_sym(g,aq)) continue;
    m.n=0;
    if (!wr_dcm_match(g,ya,ap,&m)) continue;
    if (!wr_dcm_match(g,za,aq,&m)) continue;
    if (wr_dcm_variant(g,&m,ap,aq)) return 1;
    if (mode>=2) return 2;
  }
  return 0;
}

/* the matching cut of literal p (mode 1 variant, 2 any match). Returns the cutter or NULL; *proper is
   set to 1 for a match that is not a variant. For each companion q it probes the keys of every choice
   of a top symbol or 0 at the argument places, and takes the earliest filed cutter that cuts */
static gptr wr_dc_match_at(glb* g, gptr lits, int n, int p, gptr skipcl, int mode, int* proper) {
  void* db=g->db;
  gint ap=lits[p*LIT_WIDTH+LIT_ATOM_POS], mp=lits[p*LIT_WIDTH+LIT_META_POS];
  int negp=(wg_atom_meta_is_neg(db,mp) ? 1 : 0), q, k, c, i, skip, r, bestr;
  gint* hasharr; uint64_t key; gint bucket, sp, sq, bestseq; gptr vec, ycl, best;
  gint tp[DCM_NARGS], tq[DCM_NARGS], kp[DCM_NARGS], kq[DCM_NARGS];
  UNUSED(db);
  if (!(g->hash_doublepreds) || !isdatarec(ap)) return NULL;
  hasharr=rotp(g,g->hash_doublepreds);
  sp=wr_dcm_sym(g,ap);
  wr_dcm_tops(g,ap,tp);
  for(q=0;q<n;q++) {
    gint aq, mq; int negq;
    if (q==p) continue;
    aq=lits[q*LIT_WIDTH+LIT_ATOM_POS]; mq=lits[q*LIT_WIDTH+LIT_META_POS];
    if (!isdatarec(aq)) continue;
    negq=(wg_atom_meta_is_neg(db,mq) ? 1 : 0);
    sq=wr_dcm_sym(g,aq);
    wr_dcm_tops(g,aq,tq);
    best=NULL; bestseq=0; bestr=0;
    for(c=0;c<(1<<(2*DCM_NARGS));c++) {
      // bit i of c: place i of p as 0; bit DCM_NARGS+i: place i of q as 0. A place that is
      // already 0 (a variable or no argument) has the one choice 0
      skip=0;
      for(i=0;i<DCM_NARGS;i++) {
        if (c&(1<<i)) { if (!tp[i]) { skip=1; break; } kp[i]=0; } else kp[i]=tp[i];
        if (c&(1<<(DCM_NARGS+i))) { if (!tq[i]) { skip=1; break; } kq[i]=0; } else kq[i]=tq[i];
      }
      if (skip) continue;
      key=wr_dcm_key(sp,!negp,kp,sq,negq,kq);
      bucket=hasharr[1+(gint)(key%(uint64_t)(hasharr[0]-1))];
      if (!bucket) continue;
      vec=rotp(g,bucket);
      // the entries of a bucket stand in filing order
      for(k=2;k<vec[1];k+=3) {
        if (best && vec[k+1]>=bestseq) break;
        if (vec[k]!=(gint)key) continue;
        ycl=rotp(g,vec[k+2]);
        if (ycl==skipcl || WR_BD_DEAD(g,ycl)) continue; // WR_BD_DEAD: removed by back_demod
        (g->stat_dc_pick_cands)++;
        r=wr_dcm_try(g,ycl,ap,negp,aq,negq,mode);
        if (r) { best=ycl; bestseq=vec[k+1]; bestr=r; break; }
      }
    }
    if (best) { *proper=(bestr==2); return best; }
  }
  return NULL;
}

#ifdef GKC_DC_CHECK
/* the check build: does some filed binary cut a literal of lits (mode: as the key, exact
   cutters included as variants)? An exhaustive scan with the same per-candidate test */
static int wr_dc_scan(glb* g, gptr lits, int n, gptr skipcl, int mode) {
  void* db=g->db; long c; int p, q, o;
  wr_dcm_map m;
  UNUSED(db);
  for(c=0;c<wr_dc_nall;c++) {
    gptr ycl=wr_dc_all[c];
    if (ycl==skipcl || WR_BD_DEAD(g,ycl)) continue;
    for(o=0;o<2;o++) {
      gint ya=wg_get_rule_clause_atom(db,ycl,o), ym=wg_get_rule_clause_atom_meta(db,ycl,o);
      gint za=wg_get_rule_clause_atom(db,ycl,1-o), zm=wg_get_rule_clause_atom_meta(db,ycl,1-o);
      for(p=0;p<n;p++) for(q=0;q<n;q++) {
        gint ap=lits[p*LIT_WIDTH+LIT_ATOM_POS], aq=lits[q*LIT_WIDTH+LIT_ATOM_POS];
        if (p==q || !isdatarec(ap) || !isdatarec(aq)) continue;
        if ((wg_atom_meta_is_neg(db,ym) ? 1 : 0)==(wg_atom_meta_is_neg(db,lits[p*LIT_WIDTH+LIT_META_POS]) ? 1 : 0)) continue;
        if ((wg_atom_meta_is_neg(db,zm) ? 1 : 0)!=(wg_atom_meta_is_neg(db,lits[q*LIT_WIDTH+LIT_META_POS]) ? 1 : 0)) continue;
        m.n=0;
        if (!wr_dcm_match(g,ya,ap,&m) || !wr_dcm_match(g,za,aq,&m)) continue;
        if (mode>=2 || wr_dcm_variant(g,&m,ap,aq)) return 1;
      }
    }
  }
  return 0;
}
#endif

static int wr_dc_current_cut_aux(glb* g, gptr lits, int n, gptr skipcl, int exact, int mode, gptr* cutter);

/* the double cut on the current literals: returns the position of the cut
   literal (and the cutter in *cutter) or -1. exact: try the exact cut; mode:
   the value of double_cut_pick_match; skipcl: a clause that is not used as a
   cutter (the picked clause itself). With GKC_DC_COUNT the time of a miss is
   counted; with GKC_DC_CHECK the answer is compared with a full scan. */
int wr_dc_current_cut(glb* g, gptr lits, int n, gptr skipcl, int exact, int mode, gptr* cutter) {
  int r;
#ifdef GKC_DC_COUNT
  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC,&t0);
#endif
  r=wr_dc_current_cut_aux(g,lits,n,skipcl,exact,mode,cutter);
#ifdef GKC_DC_COUNT
  clock_gettime(CLOCK_MONOTONIC,&t1);
  if (r<0) (g->stat_dc_miss_usec)+=(long)((t1.tv_sec-t0.tv_sec)*1000000L+(t1.tv_nsec-t0.tv_nsec)/1000);
#endif
#ifdef GKC_DC_CHECK
  if (!(g->dc_filed_seq)) wr_dc_nall=0; // no filing yet in this run: the list of the run is empty
  // the indexed matching lookup against the scan (the exact path needs a changed clause, so it
  // is compared only through the matching modes)
  if (mode && n>=2 && ((r>=0)!=wr_dc_scan(g,lits,n,skipcl,mode))) (g->stat_dc_check_mismatch)++;
#endif
  return r;
}

/* the work of wr_dc_current_cut: the exact cut for each literal in order,
   then the matching cut for each literal in order */
static int wr_dc_current_cut_aux(glb* g, gptr lits, int n, gptr skipcl, int exact, int mode, gptr* cutter) {
  int p, proper=0;
  gptr ycl;
  if (n<2) return -1;
  (g->stat_dc_pick_probes)++;
  if (exact) {
    for(p=0;p<n;p++) {
      ycl=wr_dc_exact_at(g,lits,n,p,skipcl);
      if (ycl) { *cutter=ycl; (g->stat_dc_pick_exact)++; return p; }
    }
  }
  if (mode) {
    for(p=0;p<n;p++) {
      ycl=wr_dc_match_at(g,lits,n,p,skipcl,mode,&proper);
      if (ycl) {
        *cutter=ycl;
        if (proper) (g->stat_dc_pick_instance)++; else (g->stat_dc_pick_variant)++;
        return p;
      }
    }
  }
  return -1;
}



/* ====================================================

  index of the unit clauses for the strong cut

  With the key strong_cut at 1, the units of the strong cut are also filed
  in two trees of the module termindex.c, one per sign, beside the lists
  of hash_pos_units and hash_neg_units (see the comment at wr_sci_insert
  below). The lookup by the tree gives the cutter that the lists give.

  The lists stay filled: they answer without the key, in a 32-bit build,
  after a failed allocation, and with unify_samelen 0 or unify_maxuseterms
  set.

================================================ */

#ifdef USE_SCUT_INDEX

#ifdef GKC_SCUT_CHECK
/* the check build: both lookups, the answer of the lists, the differences on stderr */
long sci_check_calls=0, sci_check_answer_diff=0, sci_check_cutter_diff=0, sci_check_dirty=0;
/* prints the counts of the check build to stderr */
static void sci_check_report(void) {
  fprintf(stderr,"SCI_CHECK lookups %ld answer_differences %ld cutter_differences %ld dirty_varstack %ld\n",
          sci_check_calls,sci_check_answer_diff,sci_check_cutter_diff,sci_check_dirty);
}
__attribute__((constructor)) static void sci_check_init(void) { atexit(sci_check_report); }
/* prints the counts of the check build at the end of a run and sets them to 0 */
static void sci_check_run_end(void) {
  sci_check_report();
  sci_check_calls=0; sci_check_answer_diff=0; sci_check_cutter_diff=0; sci_check_dirty=0;
}
#endif

/* The units of the strong cut in two trees of the module termindex.c (one
   per sign, the uncompressed form), filled where the lists are filled,
   only with the key strong_cut at 1 (the rule of the default runs keeps
   the lists: the cheaper inserts of the lists gave the same time there).
   Each entry is a unit (its atom and clause) with its place in the order of
   the lists: the units with a shorter prefix first, the newest first.

   Matching (usematch: the clause has more than one literal with
   variables): the perfect walk of the module decides. The slots of a
   stored unit are bound and compared in the walk, and the rank of an entry
   is its place in the order of the lists, so the walk gives the first unit
   of the lists that matches (ti_match_best).

   Unification (at most one literal with variables): a filter. The module
   gives the candidates (a walk that binds nothing: ti_candidates); they are
   sorted in the order of the lists and get the test of the lists
   (wr_unify_term with its occurs check), and the first that passes is the
   cutter. */

typedef struct { gint atom, cl; uint64_t order; } wr_sci_entry;
typedef struct {
  ti_index* t[2];                          // the trees of the positive and the negative units
  wr_sci_entry* ents; int32_t encnt, encap;
  uint64_t* cand; int32_t ccnt, ccap;      // candidates: the order key of each
  int32_t* candent;                        // candidates: the entry of each
  uint64_t seq;
  gint skipatom, skipcl;                   // a unit that the lookup leaves out (tested before with the bindings)
} wr_sci_t;

#define SCI_SEQMAX ((UINT64_C(1)<<48)-1)
#define SCI_RANKMAX (1<<28)

/* frees the index of the run; the mark (void*)1 (the lists answer) is
   cleared too, so the next run starts without an index */
void wr_sci_free(glb* g) {
  wr_sci_t* x=(wr_sci_t*)(g->sci_index);
#ifdef GKC_SCUT_CHECK
  sci_check_run_end();
#endif
  if (!x) return;
  if (x==(void*)1) { (g->sci_index)=NULL; return; }
  if (x->t[0]) ti_free(x->t[0]);
  if (x->t[1]) ti_free(x->t[1]);
  if (x->ents) sys_free(x->ents);
  if (x->cand) sys_free(x->cand);
  if (x->candent) sys_free(x->candent);
  sys_free(x);
  (g->sci_index)=NULL;
}

/* frees the index and marks it as failed: the lists answer for the rest of the run */
static void wr_sci_fail(glb* g) {
  wr_sci_free(g);
  (g->sci_index)=(void*)1; // the lists answer for the rest of the run
}

/* a new empty index, stored in g->sci_index at once. NULL when a part could
   not be made; the caller then calls wr_sci_fail, which frees the parts. */
static wr_sci_t* wr_sci_make(glb* g) {
  wr_sci_t* x=sys_malloc(sizeof(wr_sci_t));
  if (!x) return NULL;
  memset(x,0,sizeof(wr_sci_t));
  x->encap=1<<10; x->ccap=1<<8;
  x->ents=sys_malloc(sizeof(wr_sci_entry)*x->encap);
  x->cand=sys_malloc(sizeof(uint64_t)*x->ccap);
  x->candent=sys_malloc(sizeof(int32_t)*x->ccap);
  x->t[0]=ti_new((g->varbanks)+TREE_VARBANK*NROF_VARSINBANK,0);
  x->t[1]=ti_new((g->varbanks)+TREE_VARBANK*NROF_VARSINBANK,0);
  (g->sci_index)=x;
  if (!x->ents || !x->cand || !x->candent || !x->t[0] || !x->t[1]) return NULL;
  return x;
}

/* file a unit of the lists: atom of the clause cl, its sign and its prefix length */

void wr_sci_insert(glb* g, gint atom, gptr cl, int neg, int preflen) {
  wr_sci_t* x=(wr_sci_t*)(g->sci_index);
  int32_t e, rank;
  if ((g->strong_cut_strat)!=1) return; // the index only with the key strong_cut at 1
  if (x==(void*)1 || (g->inkb)) return;
  if (preflen<1) return; // the lists do not file it either
  if (!(g->unify_samelen) || (g->unify_maxuseterms)) { wr_sci_fail(g); return; }
  if (!x) {
    x=wr_sci_make(g);
    if (!x) { wr_sci_fail(g); return; }
  }
  if (x->encnt>=x->encap) {
    wr_sci_entry* ne=sys_realloc(x->ents,sizeof(wr_sci_entry)*(x->encap)*2);
    if (!ne) { wr_sci_fail(g); return; }
    x->ents=ne; x->encap*=2;
  }
  e=x->encnt++;
  if (e>=SCI_RANKMAX) { wr_sci_fail(g); return; }
  x->ents[e].atom=atom;
  x->ents[e].cl=pto(g->db,cl);
  (x->seq)++;
  // the lists test the units with a shorter prefix first, the newest first
  x->ents[e].order=(((uint64_t)(preflen-1))<<48)|(SCI_SEQMAX-((x->seq)&SCI_SEQMAX));
  // the same order as a rank of the tree (the higher rank first)
  rank=((3-preflen)<<28)+e; // preflen 1 to 3, e below 2^28
  if (!ti_insert_ranked(g,x->t[neg ? 1 : 0],atom,(gint)e,0,rank) || ti_failed(x->t[neg ? 1 : 0])) wr_sci_fail(g);
}

/* the callback of ti_candidates: notes the entry payload and its order key
   as a candidate. When the arrays cannot grow, the candidate is dropped. */
static void wr_sci_collect(glb* g, void* ctx, gint payload, int32_t nv, gint* vals) {
  wr_sci_t* x=(wr_sci_t*)ctx;
  int32_t e=(int32_t)payload;
  UNUSED(g); UNUSED(nv); UNUSED(vals);
  if (x->ccnt>=x->ccap) {
    int32_t nc=x->ccap*2;
    uint64_t* c=sys_realloc(x->cand,sizeof(uint64_t)*nc);
    int32_t* ce;
    if (!c) return;
    x->cand=c;
    ce=sys_realloc(x->candent,sizeof(int32_t)*nc);
    if (!ce) return;
    x->candent=ce; x->ccap=nc;
  }
  x->cand[x->ccnt]=x->ents[e].order;
  x->candent[x->ccnt]=e;
  (x->ccnt)++;
}

/* the order of two order keys (for qsort) */
static int wr_sci_cmp(const void* a, const void* b) {
  uint64_t x=*(const uint64_t*)a, y=*(const uint64_t*)b;
  return (x<y) ? -1 : ((x>y) ? 1 : 0);
}

/* sort the candidates by their order key: an insertion sort for a few,
   qsort for more (a unification walk can give thousands). The keys are
   unique, and the entry of a key is its insert number minus 1. */

static void wr_sci_sort(wr_sci_t* x) {
  int32_t i, j, e;
  uint64_t o;
  if (x->ccnt>16) {
    qsort(x->cand,(size_t)(x->ccnt),sizeof(uint64_t),wr_sci_cmp);
    for(i=0;i<x->ccnt;i++)
      x->candent[i]=(int32_t)((SCI_SEQMAX-((x->cand[i])&SCI_SEQMAX))-1);
    return;
  }
  for(i=1;i<x->ccnt;i++) {
    o=x->cand[i]; e=x->candent[i];
    for(j=i-1; j>=0 && x->cand[j]>o; j--) { x->cand[j+1]=x->cand[j]; x->candent[j+1]=x->candent[j]; }
    x->cand[j+1]=o; x->candent[j+1]=e;
  }
}

/* the first node of the first non-empty list that the lists test for
   xatom, or 0 */

static gint wr_sci_lists_first(glb* g, gint xatom, vec hashvec) {
  gint prefhashes[ATOM_PREFHASH_MAXLEN+1];
  gint hash;
  int preflen, plen;
  preflen=wr_atom_calc_prefhashes(g,xatom,prefhashes);
  for(plen=0;plen<ATOM_PREFHASH_MAXLEN;plen++) {
    if (preflen==1) hash=WR_HASH_NORM(WR_HASH_ADD(plen,prefhashes[0]),NROF_CLTERM_HASHVEC_ELS);
    else if (preflen==2) hash=WR_HASH_NORM(WR_HASH_ADD(plen,prefhashes[plen==0 ? 0 : 1]),NROF_CLTERM_HASHVEC_ELS);
    else hash=WR_HASH_NORM(WR_HASH_ADD(plen,prefhashes[plen]),NROF_CLTERM_HASHVEC_ELS);
    if (wr_clterm_hashlist_len(g,hashvec,hash)==0) continue;
    return wr_clterm_hashlist_start(g,hashvec,hash);
  }
  return 0;
}

static wr_sci_t* sci_current=NULL; // the index of the present lookup, for wr_sci_accept

/* the filter of the perfect walk: 0 for the unit that was tested before with
   the bindings and for a unit removed by back_demod, else 1 */
static int wr_sci_accept(glb* g, gint payload) {
  wr_sci_t* x=sci_current;
  UNUSED(g);
  if (x->skipcl && x->ents[payload].atom==x->skipatom && x->ents[payload].cl==x->skipcl) return 0;
  if (WR_BD_DEAD(g,otp(g->db,x->ents[payload].cl))) return 0; // removed by back_demod
  return 1;
}

/* the cutter of xatom among the units of one sign (neg: negative units,
   hashvec: their lists), or NULL; *used is 0 when the lists have to answer.

   The caller can leave bindings on the variable stack (in resolution the
   unifier of the parents). The lists test their first unit under these
   bindings and clear the stack after every test, so the later tests are
   without them. The tree does the same: with bindings on the stack it
   tests the first unit of the lists first and leaves it out of its walk,
   and whenever the lists would test a unit it clears the stack at the
   end. */

gptr wr_sci_cut_atom(glb* g, gint xatom, int neg, int usematch, int* used, vec hashvec) {
  wr_sci_t* x=(wr_sci_t*)(g->sci_index);
  void* db=g->db;
  ti_index* t;
  int32_t n, i;
  gint yatom, fnode, payload, aux, *vals;
  int32_t nv;
  int ures;
  gptr res=NULL;
  *used=0;
  if (x==(void*)1) return NULL;
  *used=1;
  if (!x) return NULL; // no unit filed yet
  t=x->t[neg ? 1 : 0];
  x->skipatom=0; x->skipcl=0;
  fnode=wr_sci_lists_first(g,xatom,hashvec);
  if (!fnode) return NULL; // the lists test nothing; no unit of the tree can pass
  if (CVEC_NEXT(g->varstack)>2 && WR_BD_DEAD(g,otp(db,(otp(db,fnode))[CLTERM_HASHNODE_CL_POS]))) {
    // removed by back_demod: the lists clear the bindings at this unit, as
    // after a failed test; the tree is walked without them
    wr_clear_varstack(g,g->varstack);
  } else if (CVEC_NEXT(g->varstack)>2) {
    yatom=(otp(db,fnode))[CLTERM_HASHNODE_TERM_POS];
    if (usematch) ures=wr_match_term(g,yatom,xatom,1);
    else ures=wr_unify_term(g,xatom,yatom,1); // uniquestrflag=1
    wr_clear_varstack(g,g->varstack);
    if (ures) return otp(db,(otp(db,fnode))[CLTERM_HASHNODE_CL_POS]);
    x->skipatom=yatom; x->skipcl=(otp(db,fnode))[CLTERM_HASHNODE_CL_POS];
  }
  n=ti_preorder(g,t,xatom);
  if (n<0) { wr_sci_fail(g); *used=0; return NULL; }
  if (usematch) {
    sci_current=x;
    (g->stat_sci_match_lookups)++;
    if (ti_match_best(g,t,0,n,wr_sci_accept,0,&payload,&aux,&nv,&vals)) {
      res=otp(db,x->ents[payload].cl);
      (g->stat_sci_match_found)++;
    }
    wr_clear_varstack(g,g->varstack); // as after the tests of the lists
    return res;
  }
  // unification: the candidates of the filter in the order of the lists
  x->ccnt=0;
  ti_candidates(g,t,0,n,1,wr_sci_collect,x);
  (g->stat_sci_unify_lookups)++;
  (g->stat_sci_unify_cands)+=x->ccnt;
  if (x->ccnt>1) wr_sci_sort(x);
  for(i=0;i<x->ccnt;i++) {
    if (x->skipcl && x->ents[x->candent[i]].atom==x->skipatom && x->ents[x->candent[i]].cl==x->skipcl) continue;
    if (WR_BD_DEAD(g,otp(db,x->ents[x->candent[i]].cl))) continue; // removed by back_demod
    yatom=x->ents[x->candent[i]].atom;
    (g->stat_sci_unify_tests)++;
    ures=wr_unify_term(g,xatom,yatom,1); // uniquestrflag=1
    wr_clear_varstack(g,g->varstack);
    if (ures) { (g->stat_sci_unify_ok)++; return otp(db,x->ents[x->candent[i]].cl); }
  }
  wr_clear_varstack(g,g->varstack); // as after the tests of the lists
  return NULL;
}

#else

void wr_sci_free(glb* g) { UNUSED(g); }

#endif



#ifdef __cplusplus
}
#endif
