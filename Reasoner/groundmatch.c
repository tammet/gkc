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

 
 /** @file groundmatch.c
 *  Grounding by matching against the ground atom set (strategy key ground_match),
 *  and the grounding over the reachable atoms (ground_match 7). Split from prop.c.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include <time.h>
#include "rincludes.h"  
#include "groundsat.h"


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
   multi-trigger (cvc5's default selection). Value 5 matches the triggers
   modulo the classes of the congruence closure when it is ready
   (groundsat.c; else as value 4), value 6 adds
   the linear rule of cvc5's multi-triggers and the step cap
   ground_match_steps, and value 7 grounds over the reachable atoms (the
   functions wr_gr_* below). Every instance is an instance of a clause of the
   run, made by
   wr_cl_create_propinst1 with g->prop_subst, as the other instances. The
   instances of one clause in one round stop at the budget of its kind
   (ground_inst_budget, else ground_inst_cap). Equality atoms match in both
   orientations. */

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

/* the order of the atom table: by predicate symbol, then by atom number */
static int wr_gm_cmp(const void* a, const void* b) {
  const wr_gm_entry* x=(const wr_gm_entry*)a; const wr_gm_entry* y=(const wr_gm_entry*)b;
  if (x->sym<y->sym) return -1;
  if (x->sym>y->sym) return 1;
  return (x->pv<y->pv) ? -1 : (x->pv>y->pv);
}

/* frees the tables of the matching (atoms, signs, sources, terms) and of
   value 7; they live in the process, so a check or a run starts empty */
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

/* the order of the term table: by function symbol, then by term */
static int wr_gm_tcmp(const void* a, const void* b) {
  const wr_gm_tentry* x=(const wr_gm_tentry*)a; const wr_gm_tentry* y=(const wr_gm_tentry*)b;
  if (x->sym<y->sym) return -1;
  if (x->sym>y->sym) return 1;
  return (x->t<y->t) ? -1 : (x->t>y->t);
}

/* appends (sym, t) to a term table, which doubles when full (first 4096);
   -1 when the memory runs out */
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

static int wr_gr_signs(glb* g);

/* the signs of the ground clauses made since the last call, and the two
   indexes: all atoms with a sign, and those new since the last round.
   Returns the number of the new atoms; 0 also when the deadline of the step
   passed (no round), -1 on an error. */
static int wr_gm_update(glb* g) {
  void* db=g->db; cvec gr=rotp(g,g->prop_groundings);
  int i, top=(int)(g->prop_counter), cnt;
  UNUSED(db);
  if (wr_gr_signs(g)<0) return -1;
  // the index of all atoms with a sign; an atom with a variable (from a clause
  // grounded with g->prop_constant) is left out
  if (wr_gm_all) sys_free(wr_gm_all);
  if (wr_gm_new) sys_free(wr_gm_new);
  wr_gm_all=(wr_gm_entry*)sys_malloc(sizeof(wr_gm_entry)*(top+1));
  wr_gm_new=(wr_gm_entry*)sys_malloc(sizeof(wr_gm_entry)*(top+1));
  if (!wr_gm_all || !wr_gm_new) return -1;
  wr_gm_nall=0; wr_gm_nnew=0;
  // gr[2*i]: the atom of the propositional variable i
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

/* the first position of sym in the sorted term table e (binary search) */
static long wr_gm_tfirst(wr_gm_tentry* e, long n, gint sym) {
  long lo=0, hi=n;
  while (lo<hi) { long m=(lo+hi)/2; if (e[m].sym<sym) lo=m+1; else hi=m; }
  return lo;
}

/* the number of 1 bits of a mask of variables */
#if defined(__GNUC__) || defined(__clang__)
#define wr_gm_popcount(x) __builtin_popcountll(x)
#else
static int wr_gm_popcount(uint64_t x) { int n=0; while (x) { x&=x-1; n++; } return n; }
#endif

// the set of the clause variables (by their index in s->nums) of a term, as bits
static uint64_t wr_gm_tvars(glb* g, gint t, wr_gm_state* s) {
  gptr tp; int i, len; uint64_t m=0;
  if (isvar(t)) {
    for(i=0;i<s->nv && i<64;i++) if (s->nums[i]==decode_var(t)) return ((uint64_t)1<<i);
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
static void wr_gm_tcands(glb* g, gint t, wr_gm_state* s, gint* cands, uint64_t* cmask, int* nc) {
  gptr tp; int i, len, sub=0; uint64_t m;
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
  gint cands[GM_MAXTRIG], trig[GM_MAXTRIG]; uint64_t cmask[GM_MAXTRIG], all, have;
  int nc=0, k, i, ntrig, single=0, modcc=((g->ground_match)>=5 && wr_ground_cc_ready());
  all=(s->nv>=64 ? ~(uint64_t)0 : (((uint64_t)1<<s->nv)-1));
  wr_gm_modcc=modcc;
  // with ground_trig_noskolem first without the Skolem terms (or the terms of
  // symbols without a ground term); when these leave a variable uncovered, all
  // terms as before
  for(wr_gm_nosk=(g->ground_trig_noskolem); ; wr_gm_nosk=0) {
    uint64_t cover=0;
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
  // cands: the candidate terms of the clause, cmask: the variables of each as
  // bits; a single trigger is a candidate with all variables of the clause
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
      for(i=0;i<nc;i++) { c=wr_gm_popcount(cmask[i]&~have); if (c>bn) { bn=c; best=i; } }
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
  // the term k of the trigger matched with a new term, the others with all
  // terms (wr_gm_tjoin): each match has at least one new term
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
/* sets the literal buffers of s, grown to ground_sat_max_len+1 entries;
   -1 when the memory runs out */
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

static int wr_gr_round(glb* g, wr_gm_state* s, int round);

/* one round of the key ground_match (value 7: wr_gr_round). Returns 2 when
   the grounding found a contradiction, -1 on an error, 1 when no new atom
   was there to match, else 0 */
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
  // each source clause: its budget of instances (ground_inst_budget by its
  // kind, else ground_inst_cap) and of match attempts (ground_match_steps,
  // else 16 times the budget)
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
      // values 1 to 3: a literal with a variable against the new atoms that
      // occur with the other sign (want: bit 1 positive, bit 2 negative); the
      // other literals then against all atoms (wr_gm_join)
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
  if ((g->print_flag) && (g->print_level_flag)>15) // print level 16 and above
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

/* frees the tables of value 7 (the reachable atoms and terms) */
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

/* the order of the argument table: by symbol, place, value, then atom */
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

/* the signs of the ground clauses made since the last call: bit 1 for a
   positive, bit 2 for a negative occurrence of an atom (wr_gm_update also
   builds its lists from them) */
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

/* the depth of an atom: its deepest argument under the bindings (wr_gr_tdepth) */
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
  // the new atoms with a positive sign: wr_gr_new by the symbol, argnew by
  // the symbol, the place and the value of an argument that is not compound;
  // with ground_reach_depth and a function symbol in a source clause also
  // the ground terms of the arguments (termnew)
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
        if (!na) { if (argnew) sys_free(argnew); if (termnew) sys_free(termnew); return -1; }
        argnew=na; argnewcap=nc;
      }
      if (isdatarec(ap[RECORD_HEADER_GINTS+p])) continue; // a compound term is not shared: no index by it
      argnew[nargnew].sym=sym; argnew[nargnew].pos=p;
      argnew[nargnew].val=ap[RECORD_HEADER_GINTS+p]; argnew[nargnew].pv=i; nargnew++;
    }
  }
  // sorted, and merged into the indexes of all reachable atoms
  qsort(wr_gr_new,wr_gr_nnew,sizeof(wr_gm_entry),wr_gm_cmp);
  if (argnew) qsort(argnew,nargnew,sizeof(wr_gr_aentry),wr_gr_acmp);
  nall=wr_gr_nall; capall=0; nnew=wr_gr_nnew;
  if (wr_gr_merge((void**)&wr_gr_all,&nall,&capall,wr_gr_new,nnew,sizeof(wr_gm_entry),wr_gm_cmp)<0) { if (argnew) sys_free(argnew); if (termnew) sys_free(termnew); return -1; }
  wr_gr_nall=(int)nall;
  cap2=wr_gr_argcap;
  if (wr_gr_merge((void**)&wr_gr_arg,&wr_gr_narg,&cap2,argnew,nargnew,sizeof(wr_gr_aentry),wr_gr_acmp)<0) { if (argnew) sys_free(argnew); if (termnew) sys_free(termnew); return -1; }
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

/* the number of arguments of atom that have a value now (wr_gr_value) */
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

static int wr_gr_round_match(glb* g, wr_gm_state* s, int round, int nnew, int made0);

/* one round of value 7. Returns 2 for a contradiction, -1 on an error, 1 when
   no atom got a positive sign (or the value does nothing), else 0 */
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
  if ((g->print_flag) && (g->print_level_flag)>15) // print level 16 and above
    wr_printf("%% ground_match round %d: %d atoms with a new positive sign, %d reachable, %d instances\n",
      round,nnew,wr_gr_nall,(g->stat_ground_match_made)-made0);
  return 0;
}


#ifdef __cplusplus
}
#endif
