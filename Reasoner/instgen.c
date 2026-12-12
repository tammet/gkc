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

 
 /** @file instgen.c
 *  The dismatching constraints of Inst-Gen (key instgen_dismatch), the partner
 *  literals of one pass (instgen_group) and the old records of re-selected clauses
 *  (instgen_drop_replaced). wr_process_instgen_result stays in derive.c. Split from derive.c.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"  
#include "../Db/dballoc.h"  // for ACONST_TRUE/FALSE


/* ======== the key instgen_dismatch: dismatching constraints (as iProver) ========
   When the instance of a clause C under a substitution s is made, C gets the
   constraint s; a later unifier t for C is not used when t is an instance of a
   stored s (then the instance of C under t is an instance of the instance under
   s, made already). A constraint is the tuple of the values of the variables of C
   (in the order of their first occurrence in C), kept as the symbols of the
   terms in preorder: a pair (kind, value) per symbol, kind 0 a variable (value
   its number by first occurrence in the tuple), 1 an atomic term (value the
   gint), 2 a compound term (value its argument count; the next pair is its
   function symbol). The test of t against s is a match of the arrays: a
   variable of s binds to the subterm of t at its place, a second occurrence
   must meet an equal subterm. The constraints of a clause live in a table by
   the clause pointer (the clause record cannot grow), freed at the start of a
   run. The cost of a test: the stored constraints of the clause times the
   length of the arrays. */

typedef struct { gptr cl; int n, cap; gint** cons; int* lens; gptr root; int* next; int vhead; } wr_dm_entry; // root: a re-selected copy uses the entry of its first record
/* the index of the constraints of a clause by the first symbol of the value of
   its first variable: a constraint whose first value is a variable is in the
   list vhead (it can match any tuple); the others are in a bucket of the global
   table wr_dmb by (the clause record, the kind and the symbol; not the entry,
   which moves when the table grows); next links a list. A
   tuple is tested against vhead and the bucket of its own first symbol. */
typedef struct { void* e; gint kind, sym; int head; } wr_dmb_entry;
static wr_dmb_entry* wr_dmb=NULL; static long wr_dmb_cap=0, wr_dmb_n=0;
/* a ground constraint (no variable in its values) can match only an equal tuple:
   these are kept in a hash by (the clause record, the hash of the whole array) */
typedef struct { void* cl; unsigned long h; int idx; } wr_dmg_entry;
static wr_dmg_entry* wr_dmg=NULL; static long wr_dmg_cap=0, wr_dmg_n=0;
static int wr_dm_ground(gint* t, int n) { int i; for(i=0;i<n;i+=2) if (t[i]==0) return 0; return 1; }
static unsigned long wr_dm_hash(gint* t, int n) { unsigned long h=1469598103934665603UL; int i; for(i=0;i<n;i++) { h^=(unsigned long)t[i]; h*=1099511628211UL; } return h; }
/* puts the ground constraint idx of the clause record cl, with the hash h of
   its array, into the hash wr_dmg; the table doubles when half full (first
   4096). -1 when the memory runs out. */
static int wr_dmg_add(void* cl, unsigned long h, int idx) {
  long s;
  if (2*(wr_dmg_n+1)>wr_dmg_cap) {
    long nc=(wr_dmg_cap ? 2*wr_dmg_cap : 4096), i; wr_dmg_entry* nt=(wr_dmg_entry*)sys_malloc(sizeof(wr_dmg_entry)*nc);
    if (!nt) return -1;
    for(i=0;i<nc;i++) nt[i].cl=NULL;
    for(i=0;i<wr_dmg_cap;i++) if (wr_dmg[i].cl) { unsigned long hh=wr_dmg[i].h ^ ((unsigned long)wr_dmg[i].cl)*31UL; long t=(long)(hh%(unsigned long)nc); while (nt[t].cl) t=(t+1)%nc; nt[t]=wr_dmg[i]; }
    if (wr_dmg) sys_free(wr_dmg);
    wr_dmg=nt; wr_dmg_cap=nc;
  }
  for(s=(long)((h ^ ((unsigned long)cl)*31UL)%(unsigned long)wr_dmg_cap); wr_dmg[s].cl; s=(s+1)%wr_dmg_cap) {}
  wr_dmg[s].cl=cl; wr_dmg[s].h=h; wr_dmg[s].idx=idx; wr_dmg_n++;
  return 0;
}
static wr_dm_entry* wr_dm_tab=NULL; static long wr_dm_cap=0, wr_dm_n=0;

static wr_dm_entry* wr_dm_get(gptr cl, int create);

/* a re-selected clause gets a new record in the active list; it uses the
   constraints of the first record of the clause (as iProver, where the
   constraints stay with the clause when its selection changes).
   wr_dm_root follows the links from a record to that first record (at most
   64 steps). */

static gptr wr_dm_root(gptr key) {
  wr_dm_entry* e;
  int guard=0;
  while ((e=wr_dm_get(key,0)) && e->root && guard++<64) key=e->root;
  return key;
}

/* the record newact of a re-selected clause uses the constraints of the
   first record of oldact; nothing when the memory runs out */
void wr_ig_dismatch_alias(gptr newact, gptr oldact) {
  gptr r=wr_dm_root(oldact); wr_dm_entry* e;
  if (r==newact) return;
  e=wr_dm_get(newact,1);
  if (e) e->root=r;
}

/* ---- the key instgen_group: the partner literals met in one pass of the given
   clause, as the symbols in preorder (wr_dm_put, the variables numbered by first
   occurrence), with the literal of the given clause; equal up to the names of
   the variables means equal arrays. A literal met again gives the given clause
   the same instance (up to renaming), so only the partner gets its instance. */
static int wr_dm_put(glb* g, gint t, gint* out, int* n, int cap, gint* vmap, int* nv);
typedef struct { unsigned long h; gint xatom; long off; int len; } wr_gp_entry;
static wr_gp_entry* wr_gp_tab=NULL; static long wr_gp_cap=0, wr_gp_n=0;
static gint* wr_gp_pool=NULL; static long wr_gp_pooln=0, wr_gp_poolcap=0;

void wr_ig_group_reset(void) { long i; for(i=0;i<wr_gp_cap;i++) wr_gp_tab[i].len=-1; wr_gp_n=0; wr_gp_pooln=0; }

/* the key instgen_group: 1 when the partner literal yatom (up to the names
   of its variables) was met with the literal xatom of the given clause in
   this pass (reset by wr_ig_group_reset), else 0 and the pair is noted.
   0 also when the literal is too large or the memory runs out. */
int wr_ig_group_seen(glb* g, gint xatom, gint yatom) {
  gint buf[4096], vmap[64]; int n=0, nv=0, k; unsigned long h=1469598103934665603UL; long s;
  if (wr_dm_put(g,yatom,buf,&n,4096,vmap,&nv)<0) return 0;
  for(k=0;k<n;k++) { h^=(unsigned long)buf[k]; h*=1099511628211UL; }
  h^=(unsigned long)xatom; h*=1099511628211UL;
  if (2*(wr_gp_n+1)>wr_gp_cap) {
    long nc=(wr_gp_cap ? 2*wr_gp_cap : 1024), i; wr_gp_entry* nt=(wr_gp_entry*)sys_malloc(sizeof(wr_gp_entry)*nc);
    if (!nt) return 0;
    for(i=0;i<nc;i++) nt[i].len=-1;
    for(i=0;i<wr_gp_cap;i++) if (wr_gp_tab[i].len>=0) { long t=(long)(wr_gp_tab[i].h%(unsigned long)nc); while (nt[t].len>=0) t=(t+1)%nc; nt[t]=wr_gp_tab[i]; }
    if (wr_gp_tab) sys_free(wr_gp_tab);
    wr_gp_tab=nt; wr_gp_cap=nc;
  }
  for(s=(long)(h%(unsigned long)wr_gp_cap); wr_gp_tab[s].len>=0; s=(s+1)%wr_gp_cap) {
    wr_gp_entry* e=&wr_gp_tab[s];
    if (e->h!=h || e->xatom!=xatom || e->len!=n) continue;
    for(k=0;k<n;k++) if (wr_gp_pool[e->off+k]!=buf[k]) break;
    if (k==n) return 1;
  }
  if (wr_gp_pooln+n>wr_gp_poolcap) {
    long nc=(wr_gp_poolcap ? 2*wr_gp_poolcap : 65536); gint* np;
    while (nc<wr_gp_pooln+n) nc*=2;
    np=(gint*)sys_realloc(wr_gp_pool,sizeof(gint)*nc);
    if (!np) return 0;
    wr_gp_pool=np; wr_gp_poolcap=nc;
  }
  for(k=0;k<n;k++) wr_gp_pool[wr_gp_pooln+k]=buf[k];
  wr_gp_tab[s].h=h; wr_gp_tab[s].xatom=xatom; wr_gp_tab[s].off=wr_gp_pooln; wr_gp_tab[s].len=n;
  wr_gp_pooln+=n; wr_gp_n++;
  return 0;
}

/* ---- the key instgen_drop_replaced: the old records of re-selected clauses */
static gptr* wr_rp_tab=NULL; static long wr_rp_cap=0, wr_rp_n=0;
/* notes rec as the old record of a re-selected clause (a set of pointers,
   open addressing); nothing is noted when the memory runs out */
void wr_ig_mark_replaced(gptr rec) {
  long s;
  if (2*(wr_rp_n+1)>wr_rp_cap) {
    long nc=(wr_rp_cap ? 2*wr_rp_cap : 4096), i; gptr* nt=(gptr*)sys_malloc(sizeof(gptr)*nc);
    if (!nt) return;
    for(i=0;i<nc;i++) nt[i]=NULL;
    for(i=0;i<wr_rp_cap;i++) if (wr_rp_tab[i]) { long t=(long)((((unsigned long)wr_rp_tab[i])>>3)%(unsigned long)nc); while (nt[t]) t=(t+1)%nc; nt[t]=wr_rp_tab[i]; }
    if (wr_rp_tab) sys_free(wr_rp_tab);
    wr_rp_tab=nt; wr_rp_cap=nc;
  }
  for(s=(long)((((unsigned long)rec)>>3)%(unsigned long)wr_rp_cap); wr_rp_tab[s]; s=(s+1)%wr_rp_cap) if (wr_rp_tab[s]==rec) return;
  wr_rp_tab[s]=rec; wr_rp_n++;
}
/* 1 when rec was noted by wr_ig_mark_replaced */
int wr_ig_is_replaced(gptr rec) {
  long s;
  if (!wr_rp_cap) return 0;
  for(s=(long)((((unsigned long)rec)>>3)%(unsigned long)wr_rp_cap); wr_rp_tab[s]; s=(s+1)%wr_rp_cap) if (wr_rp_tab[s]==rec) return 1;
  return 0;
}

// the key of the bucket of a tuple: kind 0 (a variable first: no bucket), 1 a constant, 2 a function symbol with its arity
static void wr_dmb_key(gint* t, gint* kind, gint* sym) {
  *kind=t[0];
  if (t[0]==2) *sym=t[3]*64+t[1]; else *sym=t[1];
}
/* the slot of the bucket (e, kind, sym) in wr_dmb; with create a new empty
   bucket when there is none (the table doubles when half full, first
   4096). -1 when there is no such bucket or no memory. */
static long wr_dmb_slot(void* e, gint kind, gint sym, int create) {
  unsigned long h=((unsigned long)e)*1099511628211UL ^ (unsigned long)kind*31UL ^ (unsigned long)sym*7919UL; long s;
  if (create && 2*(wr_dmb_n+1)>wr_dmb_cap) {
    long nc=(wr_dmb_cap ? 2*wr_dmb_cap : 4096), i; wr_dmb_entry* nt=(wr_dmb_entry*)sys_malloc(sizeof(wr_dmb_entry)*nc);
    if (!nt) return -1;
    for(i=0;i<nc;i++) nt[i].e=NULL;
    for(i=0;i<wr_dmb_cap;i++) if (wr_dmb[i].e) {
      unsigned long hh=((unsigned long)wr_dmb[i].e)*1099511628211UL ^ (unsigned long)wr_dmb[i].kind*31UL ^ (unsigned long)wr_dmb[i].sym*7919UL;
      long t=(long)(hh%(unsigned long)nc); while (nt[t].e) t=(t+1)%nc; nt[t]=wr_dmb[i]; }
    if (wr_dmb) sys_free(wr_dmb);
    wr_dmb=nt; wr_dmb_cap=nc;
  }
  if (!wr_dmb_cap) return -1;
  for(s=(long)(h%(unsigned long)wr_dmb_cap); wr_dmb[s].e; s=(s+1)%wr_dmb_cap)
    if (wr_dmb[s].e==e && wr_dmb[s].kind==kind && wr_dmb[s].sym==sym) return s;
  if (!create) return -1;
  wr_dmb[s].e=e; wr_dmb[s].kind=kind; wr_dmb[s].sym=sym; wr_dmb[s].head=-1; wr_dmb_n++;
  return s;
}

/* frees all tables of this file (constraints, buckets, the ground hash, the
   old records, the partner pairs); called at the start of a run */
void wr_ig_dismatch_reset(void) {
  if (wr_dmg) sys_free(wr_dmg);
  wr_dmg=NULL; wr_dmg_cap=0; wr_dmg_n=0;
  if (wr_dmb) sys_free(wr_dmb);
  wr_dmb=NULL; wr_dmb_cap=0; wr_dmb_n=0;
  if (wr_rp_tab) sys_free(wr_rp_tab);
  wr_rp_tab=NULL; wr_rp_cap=0; wr_rp_n=0;
  wr_ig_group_reset();
  long i; int j;
  for(i=0;i<wr_dm_cap;i++) if (wr_dm_tab[i].cl) {
    for(j=0;j<wr_dm_tab[i].n;j++) sys_free(wr_dm_tab[i].cons[j]);
    if (wr_dm_tab[i].next) sys_free(wr_dm_tab[i].next);
    if (wr_dm_tab[i].cons) sys_free(wr_dm_tab[i].cons);
    if (wr_dm_tab[i].lens) sys_free(wr_dm_tab[i].lens);
  }
  if (wr_dm_tab) sys_free(wr_dm_tab);
  wr_dm_tab=NULL; wr_dm_cap=0; wr_dm_n=0;
}

/* the entry of the clause record cl in wr_dm_tab; with create a new empty
   entry when there is none. The table doubles when half full (first 4096),
   so a returned pointer is valid only until the next call with create.
   NULL when there is no entry or no memory. */
static wr_dm_entry* wr_dm_get(gptr cl, int create) {
  long h, i;
  if (create && 2*(wr_dm_n+1)>wr_dm_cap) {
    long nc=(wr_dm_cap ? 2*wr_dm_cap : 4096), k;
    wr_dm_entry* nt=(wr_dm_entry*)sys_malloc(sizeof(wr_dm_entry)*nc);
    if (!nt) return NULL;
    for(k=0;k<nc;k++) nt[k].cl=NULL;
    for(k=0;k<wr_dm_cap;k++) if (wr_dm_tab[k].cl) {
      long s=(long)((((unsigned long)wr_dm_tab[k].cl)>>3)%(unsigned long)nc);
      while (nt[s].cl) s=(s+1)%nc;
      nt[s]=wr_dm_tab[k];
    }
    if (wr_dm_tab) sys_free(wr_dm_tab);
    wr_dm_tab=nt; wr_dm_cap=nc;
  }
  if (!wr_dm_cap) return NULL;
  h=(long)((((unsigned long)cl)>>3)%(unsigned long)wr_dm_cap);
  for(i=h; wr_dm_tab[i].cl; i=(i+1)%wr_dm_cap) if (wr_dm_tab[i].cl==cl) return &wr_dm_tab[i];
  if (!create) return NULL;
  wr_dm_tab[i].cl=cl; wr_dm_tab[i].n=0; wr_dm_tab[i].cap=0; wr_dm_tab[i].cons=NULL; wr_dm_tab[i].lens=NULL; wr_dm_tab[i].root=NULL;
  wr_dm_tab[i].next=NULL; wr_dm_tab[i].vhead=-1;
  wr_dm_n++;
  return &wr_dm_tab[i];
}

// the symbols of a term in preorder into out (pairs), the variables numbered by vmap
static int wr_dm_put(glb* g, gint t, gint* out, int* n, int cap, gint* vmap, int* nv) {
  if (*n+4>cap) return -1;
  if (isvar(t)) {
    int k;
    for(k=0;k<*nv;k++) if (vmap[k]==t) break;
    if (k==*nv) { if (*nv>=64) return -1; vmap[(*nv)++]=t; }
    out[(*n)++]=0; out[(*n)++]=k;
    return 0;
  }
  if (!isdatarec(t)) { out[(*n)++]=1; out[(*n)++]=t; return 0; }
  {
    gptr tp=decode_record(g->db,t); int len=get_record_len(tp), i, start=RECORD_HEADER_GINTS+(g->unify_firstuseterm);
    int nargs=len-(g->unify_firstuseterm)-1;
    out[(*n)++]=2; out[(*n)++]=nargs;
    out[(*n)++]=1; out[(*n)++]=tp[start];
    for(i=start+1;i<RECORD_HEADER_GINTS+len;i++) if (wr_dm_put(g,tp[i],out,n,cap,vmap,nv)<0) return -1;
  }
  return 0;
}

// the end of the subterm that starts at the pair i
static int wr_dm_skip(gint* a, int i) {
  if (a[i]!=2) return i+2;
  { int k, nargs=(int)a[i+1]; i+=4; for(k=0;k<nargs;k++) i=wr_dm_skip(a,i); }
  return i;
}

// 1 when the pattern p (a stored constraint) matches the tuple t
static int wr_dm_match(gint* p, int pn, gint* t, int tn) {
  int bs[64], be[64], i=0, j=0, k;
  for(k=0;k<64;k++) bs[k]=-1;
  while (i<pn) {
    if (j>=tn) return 0;
    if (p[i]==0) {
      int v=(int)p[i+1], e=wr_dm_skip(t,j);
      if (v<0 || v>=64) return 0;
      if (bs[v]<0) { bs[v]=j; be[v]=e; }
      else {
        if (be[v]-bs[v]!=e-j) return 0;
        for(k=0;k<e-j;k++) if (t[bs[v]+k]!=t[j+k]) return 0;
      }
      i+=2; j=e; continue;
    }
    if (p[i]!=t[j] || p[i+1]!=t[j+1]) return 0;
    i+=2; j+=2;
  }
  return (j==tn);
}

static gint wr_dm_last[4096]; static int wr_dm_lastn=0; gptr wr_dm_lastcl=NULL;

/* the key instgen_dismatch: the tuple of the values of the variables of cl
   under the present unifier (built as the instance is built); returns 1 when a
   stored constraint of cl blocks it, else keeps it aside (wr_dm_last) and
   returns 0. wr_dm_store_last stores it as a constraint of cl: only when the
   instance is kept or subsumed, since an instance dropped by the limits of the
   strategy is not in the set and must not block its own instances.
   key is the record whose constraints count (wr_dm_root of it is used);
   atomnr is the number of literals of cl. A tuple with more than 64
   variables or longer than 4096 gints is not checked and not stored. */
int wr_dm_check(glb* g, gptr cl, gptr key, int atomnr) {
  void* db=g->db; gint vars[64], vmap[64]; gint* buf=wr_dm_last; int nvars=0, nv=0, n=0, i, k;
  wr_dm_entry* e;
  wr_dm_lastcl=NULL; wr_dm_lastn=0;
  // the variables of cl in the order of their first occurrence
  for(i=0;i<atomnr;i++) {
    gint atom=(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,i) : encode_record(db,cl));
    gint stack[256]; int sp=0;
    stack[sp++]=atom;
    while (sp>0) {
      gint t=stack[--sp];
      if (isvar(t)) {
        for(k=0;k<nvars;k++) if (vars[k]==t) break;
        if (k==nvars) { if (nvars>=64) return 0; vars[nvars++]=t; }
      } else if (isdatarec(t)) {
        gptr tp=decode_record(db,t); int len=get_record_len(tp), j;
        for(j=RECORD_HEADER_GINTS+len-1; j>RECORD_HEADER_GINTS+(g->unify_firstuseterm); j--) { if (sp>=256) return 0; stack[sp++]=tp[j]; }
      }
    }
  }
  if (!nvars) return 0;
  for(k=0;k<nvars;k++) {
    gint val=wr_build_calc_term(g,vars[k]);
    if (val==WG_ILLEGAL) return 0;
    if (wr_dm_put(g,val,buf,&n,4096,vmap,&nv)<0) return 0; // too large: no constraint
  }
  key=wr_dm_root(key);
  e=wr_dm_get(key,0);
  if (e && n>0) {
    // the constraints with a variable first, then the bucket of the first symbol of the tuple
    gint kind, sym; long s;
    for(i=e->vhead; i>=0; i=e->next[i]) if (wr_dm_match(e->cons[i],e->lens[i],buf,n)) { (g->stat_instgen_dismatch_blocked)++; return 1; }
    if (wr_dmg_cap && wr_dm_ground(buf,n)) {
      // a ground tuple: the equal ground constraint by the hash
      unsigned long h=wr_dm_hash(buf,n); long t; int k2;
      for(t=(long)((h ^ ((unsigned long)(e->cl))*31UL)%(unsigned long)wr_dmg_cap); wr_dmg[t].cl; t=(t+1)%wr_dmg_cap) {
        int ci=wr_dmg[t].idx;
        if (wr_dmg[t].cl!=(void*)(e->cl) || wr_dmg[t].h!=h || e->lens[ci]!=n) continue;
        for(k2=0;k2<n;k2++) if (e->cons[ci][k2]!=buf[k2]) break;
        if (k2==n) { (g->stat_instgen_dismatch_blocked)++; return 1; }
      }
    }
    wr_dmb_key(buf,&kind,&sym);
    if (kind!=0 && (s=wr_dmb_slot((void*)(e->cl),kind,sym,0))>=0)
      for(i=wr_dmb[s].head; i>=0; i=e->next[i]) if (wr_dm_match(e->cons[i],e->lens[i],buf,n)) { (g->stat_instgen_dismatch_blocked)++; return 1; }
  }
  wr_dm_lastcl=key; wr_dm_lastn=n;
  return 0;
}

/* stores the tuple kept by the last wr_dm_check as a constraint of its
   clause: in the list vhead (a variable first), the ground hash, or the
   bucket of its first symbol. Nothing when no tuple is kept or the memory
   runs out. */
void wr_dm_store_last(glb* g) {
  wr_dm_entry* e; int k, n=wr_dm_lastn; gint* buf=wr_dm_last;
  if (!wr_dm_lastcl || n<=0) return;
  e=wr_dm_get(wr_dm_lastcl,1);
  wr_dm_lastcl=NULL;
  if (!e) return;
  if (e->n>=e->cap) {
    int nc=(e->cap ? 2*e->cap : 4);
    gint** ncons=(gint**)sys_realloc(e->cons,sizeof(gint*)*nc); int* nlens;
    if (!ncons) return;
    e->cons=ncons;
    nlens=(int*)sys_realloc(e->lens,sizeof(int)*nc);
    if (!nlens) return;
    e->lens=nlens;
    { int* nn=(int*)sys_realloc(e->next,sizeof(int)*nc); if (!nn) return; e->next=nn; }
    e->cap=nc;
  }
  e->cons[e->n]=(gint*)sys_malloc(sizeof(gint)*n);
  if (!e->cons[e->n]) return;
  for(k=0;k<n;k++) e->cons[e->n][k]=buf[k];
  e->lens[e->n]=n;
  {
    // into the list of a variable first, or into the bucket of the first symbol
    gint kind, sym; long s;
    wr_dmb_key(buf,&kind,&sym);
    if (kind==0) { e->next[e->n]=e->vhead; e->vhead=e->n; }
    else if (wr_dm_ground(buf,n) && wr_dmg_add((void*)(e->cl),wr_dm_hash(buf,n),e->n)==0) { e->next[e->n]=-1; } // a ground constraint: the hash
    else {
      s=wr_dmb_slot((void*)(e->cl),kind,sym,1);
      if (s<0) { e->next[e->n]=e->vhead; e->vhead=e->n; } // no memory for the bucket: the list that is always tested
      else { e->next[e->n]=wr_dmb[s].head; wr_dmb[s].head=e->n; }
    }
  }
  e->n++;
  (g->stat_instgen_dismatch_stored)++;
}


#ifdef __cplusplus
}
#endif
