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

 /** @file dbclausify.c
 *  Formula clausifier.
 *
 */


/* ====== Includes =============== */


#ifdef __cplusplus
extern "C" {
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <ctype.h>

#include "../Db/dbdata.h"
#include "../Db/dbmem.h"
#include "../Db/dballoc.h"
#include "../Db/dbdata.h"
#include "../Db/dbmpool.h"
#include "../Printer/dbotterprint.h"
#include "../Reasoner/clterm.h"
#include "dbparse.h"
#include "dbgenparse.h"
#include "dbotterparse.h"
#include "dbprologparse.h"

#include "dbparse.h"
#include "dbclausify.h"
               
/* ====== Private headers and defs ======== */


//#undef DEBUG
//#define DEBUG
//#define TDEBUG

//static void* show_clausify_error(glb* g, char* format, ...);
static void* show_clausify_warning(glb* g, char* format, ...);

#define VARCOLLECT_SIZE 1000

#define MAKEDEF_COMPLEXITY_THRESHOLD 10 // NORMAL 10, TESTING 100

#define PRINTERR

/* ======== Data ========================= */



/* ====== Private protos ======== */



/* ====== Functions ============== */

/* ======== the definitional clausification of the key cnf_naming ========

   cnf_naming N (0: off, the clausification as before): before the negation
   is pushed in, a bottom-up pass estimates for each subformula F the number
   of clauses of F and of its negation (a
   conjunction adds the clauses of its parts, a disjunction multiplies them,
   an equivalence A <=> B gives nA*pB + pA*nB, each capped at
   CNF_COUNT_CAP). When a count that the context multiplies reaches N + 1,
   the part with the largest count is replaced by a new predicate
   $dfK(free variables of the part), and a definition is added: d => F for a
   positive occurrence, F => d for a negative one, both under an
   equivalence. Equal parts (the same formula up to the names of the
   variables) share one definition. The formula and the definitions are
   then clausified as before, without the old definitions of the
   distribution phase. The key is read before the input is parsed
   (wr_set_clausify_keys). */

int wr_cnf_naming=24; // the key cnf_naming, set before the import; 24 the default, 0 off
int wr_cnf_pure=0;   // the key cnf_pure (Reasoner/analyze.c), set before the import
int wr_cnf_pred_elim=0; // the key cnf_pred_elim (Reasoner/analyze.c), set before the import
int wr_cnf_eq_res_del=1; // the switch cnf_eq_res_del (Reasoner/analyze.c), set before the import; 1 the default, 0 off
int wr_cnf_neg_eqv=0; // the switch cnf_neg_eqv: 1 a negated equivalence as (A | B) & (~A | ~B)
int wr_cnf_def_onedir=0; // the switch cnf_def_onedir: 1 the old definitions in one direction, ~def | part

#define CNF_COUNT_CAP 1000000L
#define CNF_CANON_MAX 4000
#define CNF_MAXOPS 1000

typedef struct cnf_shared_s {
  char* canon;     // the formula with the variables numbered by first occurrence
  void* name;      // the predicate symbol of the definition
  int pols;        // the directions added: 1 d => F, 2 F => d
  struct cnf_shared_s* next;
} cnf_shared;

/* the stored step name of the formula being clausified and its role: the
   definitions of the distribution (wr_clausify_makedef) are stored under it */
static void* cnf_def_skname=NULL;
static void* cnf_def_role=NULL;

/* the proof print: the definition of the predicate dname, the closed
   equivalence eq, stored as <formula name>_<dname> in the list of input
   formulas (dbmemsegh(db)->infrmlist), as the skolemized formulas are */

/* the pool of the objects that outlive the clausification of one formula,
   when the formula is clausified in a pool of its own (wr_preprocess_tptp_fof_clause
   in dbparse.c): the table of shared definitions (cnf_define), the names of the
   definitions, the stored steps of infrmlist, and the result (copied there by the
   caller). NULL: one pool for all, as the clausification of a formula without it */
void* wr_cnf_keep_mpool=NULL;
#define CNF_KEEP(mpool) (wr_cnf_keep_mpool ? wr_cnf_keep_mpool : (mpool))

/* the atoms of the pool tmp already copied by wr_clausify_copy_out: an open
   addressing table from the old address to the copy */
typedef struct { void** from; void** to; gint size; gint n; } cnf_atom_map;

static void* cnf_copy_atom(glb* g, void* keep, void* tmp, void* x, cnf_atom_map* m) {
  void* db=g->db;
  gint i, j;
  void* y;
  if (!wg_mpool_contains(db,tmp,x)) return x; // an atom of another pool stays
  if (2*(m->n+1)>m->size) { // a larger table
    gint nsize=(m->size ? 2*m->size : 1024);
    void** nf=calloc(nsize,sizeof(void*));
    void** nt=calloc(nsize,sizeof(void*));
    if (!nf || !nt) { free(nf); free(nt); return NULL; }
    for(i=0;i<m->size;i++) if (m->from[i]) {
      for(j=(((size_t)(m->from[i]))>>1)&(nsize-1); nf[j]; j=(j+1)&(nsize-1)) {}
      nf[j]=m->from[i]; nt[j]=m->to[i];
    }
    free(m->from); free(m->to);
    m->from=nf; m->to=nt; m->size=nsize;
  }
  for(i=(((size_t)x)>>1)&(m->size-1); m->from[i]; i=(i+1)&(m->size-1))
    if (m->from[i]==x) return m->to[i];
  y=wg_mkatom(db,keep,wg_atomtype(db,x),wg_atomstr1(db,x),wg_atomstr2(db,x));
  if (!y) return NULL;
  m->from[i]=x; m->to[i]=y; m->n++;
  return y;
}

static void* cnf_copy_out_aux(glb* g, void* keep, void* tmp, void* x, cnf_atom_map* m) {
  void* db=g->db;
  void *res=NULL, *last=NULL, *cell, *el, *y;
  if (!x) return NULL;
  if (wg_isatom(db,x)) return cnf_copy_atom(g,keep,tmp,x,m);
  // the list: its cells in a loop, its elements by recursion
  for(; x; x=wg_rest(db,x)) {
    if (wg_isatom(db,x)) { // a tail that is an atom
      y=cnf_copy_atom(g,keep,tmp,x,m);
      if (!y) return NULL;
      wg_replacepair_rest(db,last,y);
      break;
    }
    el=wg_first(db,x);
    if (el) {
      y=(wg_ispair(db,el) ? cnf_copy_out_aux(g,keep,tmp,el,m) : cnf_copy_atom(g,keep,tmp,el,m));
      if (!y) return NULL;
    } else y=NULL;
    cell=wg_mkpair(db,keep,y,NULL);
    if (!cell) return NULL;
    if (last) wg_replacepair_rest(db,last,cell); else res=cell;
    last=cell;
  }
  return res;
}

/* x copied from the pool tmp into the pool keep: every pair, and every atom that
   lies in tmp (an atom met twice gets one copy, so a shared atom stays shared);
   an atom of another pool is not copied. NULL when keep is full. */
void* wr_clausify_copy_out(glb* g, void* keep, void* tmp, void* x) {
  cnf_atom_map m;
  void* res;
  if (!x) return NULL;
  m.from=NULL; m.to=NULL; m.size=0; m.n=0;
  res=cnf_copy_out_aux(g,keep,tmp,x,&m);
  free(m.from); free(m.to);
  if (!res) return show_clausify_warning(g,"memory pool full in copying a clausified formula");
  return res;
}

static int cnf_infrm_store(glb* g, void* stored);

static void cnf_store_definition(glb* g, void* mpool, void* skname, void* role, void* dname, void* eq) {
#ifdef STORE_SKOLEM_STEPS
  void* db=g->db;
  char nb[1000];
  char *sks, *ds;
  int sl;
  void* stored;
  gint cell;
  if (!(g->store_fof_skolem_steps) || !skname || !dname || !eq) return;
  sks=wg_atomstr1(db,skname); ds=wg_atomstr1(db,dname);
  if (!sks || !ds) return;
  sl=strlen(sks);
  if (sl<=4 || sl>=900) return;
  snprintf(nb,999,"%.*s_%s",sl-4,sks,ds); // the name of the formula (without _$sk), then _$dfK
  if (wr_cnf_keep_mpool) { eq=wr_clausify_copy_out(g,wr_cnf_keep_mpool,mpool,eq); if (!eq) return; }
  stored=wg_mklist4(db,CNF_KEEP(mpool),NULL,wg_mkatom(db,CNF_KEEP(mpool),WG_URITYPE,nb,NULL),role,eq);
  if (!stored) return;
  (void)cell;
  cnf_infrm_store(g,stored);
#endif
}

static cnf_shared* cnf_table=NULL;
static void* cnf_table_mpool=NULL;
static void* cnf_eqdefs=NULL; // the new definitions of the formula as equivalences, for the proof print

/* the head of the table of shared definitions, kept and put back by the undo of a
   clausification (dbparse.c): the entries of a try are at its front */
void* wr_cnf_table_head(void) { return (void*)cnf_table; }
void wr_cnf_set_table_head(void* h) { cnf_table=(cnf_shared*)h; }

/* the log of the in-place replacements of wr_clausify_replace_vars while
   wr_cnf_undo_on: each replaced cell and its old value, so that a clausification
   can be undone (dbparse.c). cnf_undo_failed: the log could not grow */
static int wr_cnf_undo_on=0, cnf_undo_failed=0;
static void** cnf_undo_cell=NULL;
static void** cnf_undo_val=NULL;
static gint cnf_undo_n=0, cnf_undo_cap=0;

/* the stores into infrmlist of a try, made only when the try is kept
   (wr_cnf_undo_flush), in their order: the list cells of the db are then allocated
   in the same order as without a try, and a try that is undone allocates none */
static void** cnf_pending=NULL;
static gint cnf_pending_n=0, cnf_pending_cap=0;
/* the old directions (pols) of the entries of the table that a try changed */
static cnf_shared** cnf_undo_entry=NULL;
static int* cnf_undo_pols=NULL;
static gint cnf_undo_pn=0, cnf_undo_pcap=0;
/* the global state of the clausification at the start of a try */
static int cnf_saved_naming=0, cnf_saved_newpred=0;
static void *cnf_saved_skname=NULL, *cnf_saved_role=NULL;

void wr_cnf_undo_begin(glb* g) {
  wr_cnf_undo_on=1; cnf_undo_failed=0; cnf_undo_n=0; cnf_pending_n=0; cnf_undo_pn=0;
  cnf_saved_naming=wr_cnf_naming; cnf_saved_newpred=(g->parse_newpred_strat);
  cnf_saved_skname=cnf_def_skname; cnf_saved_role=cnf_def_role;
}
void wr_cnf_undo_end(void) { wr_cnf_undo_on=0; cnf_undo_n=0; cnf_pending_n=0; cnf_undo_pn=0; }
int wr_cnf_undo_ok(void) { return !cnf_undo_failed; }

static int cnf_infrm_store_now(glb* g, void* stored) {
  void* db=g->db;
  gint cell=alloc_listcell(db);
  if (!cell) return 0;
  ((gcell*)offsettoptr(db,cell))->car=(gint)stored;
  ((gcell*)offsettoptr(db,cell))->cdr=(dbmemsegh(db)->infrmlist);
  (dbmemsegh(db)->infrmlist)=cell;
  return 1;
}

/* a stored step into infrmlist: now, or at the end of a try that is kept */
static int cnf_infrm_store(glb* g, void* stored) {
  if (!wr_cnf_undo_on) return cnf_infrm_store_now(g,stored);
  if (cnf_pending_n>=cnf_pending_cap) {
    gint ncap=(cnf_pending_cap ? 2*cnf_pending_cap : 256);
    void** np=realloc(cnf_pending,ncap*sizeof(void*));
    if (!np) { cnf_undo_failed=1; return cnf_infrm_store_now(g,stored); }
    cnf_pending=np; cnf_pending_cap=ncap;
  }
  cnf_pending[cnf_pending_n++]=stored;
  return 1;
}

/* the try is kept: its stores into infrmlist, in their order */
int wr_cnf_undo_flush(glb* g) {
  gint i;
  for(i=0;i<cnf_pending_n;i++) if (!cnf_infrm_store_now(g,cnf_pending[i])) { cnf_pending_n=0; return 0; }
  cnf_pending_n=0;
  return 1;
}

static void cnf_undo_log_pols(cnf_shared* e) {
  if (cnf_undo_pn>=cnf_undo_pcap) {
    gint ncap=(cnf_undo_pcap ? 2*cnf_undo_pcap : 256);
    cnf_shared** ne=realloc(cnf_undo_entry,ncap*sizeof(cnf_shared*));
    int* np;
    if (!ne) { cnf_undo_failed=1; return; }
    cnf_undo_entry=ne;
    np=realloc(cnf_undo_pols,ncap*sizeof(int));
    if (!np) { cnf_undo_failed=1; return; }
    cnf_undo_pols=np; cnf_undo_pcap=ncap;
  }
  cnf_undo_entry[cnf_undo_pn]=e; cnf_undo_pols[cnf_undo_pn]=e->pols; cnf_undo_pn++;
}

static void cnf_undo_log(void* cell, void* old) {
  if (cnf_undo_n>=cnf_undo_cap) {
    gint ncap=(cnf_undo_cap ? 2*cnf_undo_cap : 4096);
    void** nc=realloc(cnf_undo_cell,ncap*sizeof(void*));
    void** nv;
    if (!nc) { cnf_undo_failed=1; return; }
    cnf_undo_cell=nc;
    nv=realloc(cnf_undo_val,ncap*sizeof(void*));
    if (!nv) { cnf_undo_failed=1; return; }
    cnf_undo_val=nv; cnf_undo_cap=ncap;
  }
  cnf_undo_cell[cnf_undo_n]=cell; cnf_undo_val[cnf_undo_n]=old; cnf_undo_n++;
}

/* a try that hit the limit but cannot be undone (the log could not grow): the pool
   is not rolled back (a replacement that is not logged may point into it), the
   global state of the clausification is put back, the stores of the try are not
   made, and the formula is a clausification error, as a full pool */
void wr_cnf_undo_abort(glb* g) {
  wr_cnf_naming=cnf_saved_naming; (g->parse_newpred_strat)=cnf_saved_newpred;
  cnf_def_skname=cnf_saved_skname; cnf_def_role=cnf_saved_role;
  cnf_eqdefs=NULL;
  cnf_pending_n=0; cnf_undo_n=0; cnf_undo_pn=0;
  show_clausify_warning(g,"memory pool full: the clausification could not be undone");
}

/* the try undone: the logged replacements and directions, the last first, the
   stores not made, the global state of the clausification back */
void wr_cnf_undo_apply(glb* g) {
  void* db=g->db;
  gint i;
  for(i=cnf_undo_n-1; i>=0; i--) wg_replacepair_first(db,cnf_undo_cell[i],cnf_undo_val[i]);
  cnf_undo_n=0;
  for(i=cnf_undo_pn-1; i>=0; i--) cnf_undo_entry[i]->pols=cnf_undo_pols[i];
  cnf_undo_pn=0;
  cnf_pending_n=0;
  wr_cnf_naming=cnf_saved_naming; (g->parse_newpred_strat)=cnf_saved_newpred;
  cnf_def_skname=cnf_saved_skname; cnf_def_role=cnf_saved_role;
  cnf_eqdefs=NULL;
}

static long cnf_add(long a, long b) { long c=a+b; return (c>CNF_COUNT_CAP ? CNF_COUNT_CAP : c); }
static long cnf_mul(long a, long b) {
  if (a>=CNF_COUNT_CAP || b>=CNF_COUNT_CAP) return CNF_COUNT_CAP;
  if (a && b>CNF_COUNT_CAP/a) return CNF_COUNT_CAP;
  return a*b;
}

static int cnf_isvar(glb* g, void* x) {
  void* db=g->db;
  char* s;
  if (!x || !wg_isatom(db,x)) return 0;
  if (wg_atomtype(db,x)==WG_VARTYPE) return 1;
  if (wg_atomtype(db,x)!=WG_URITYPE || wg_atomstr2(db,x)!=NULL) return 0;
  s=wg_atomstr1(db,x);
  if (!s) return 0;
  if ((g->parse_caps_as_var) && isupper((unsigned char)s[0])) return 1;
  if ((g->parse_question_as_var) && s[0]=='?') return 1;
  return 0;
}

/* the printed form of frm with every variable numbered by its first occurrence
   (names in vnames, nv of them); the free variables (not bound by a quantifier
   inside frm) are collected in fvars in the order of first occurrence. 0 when
   the form does not fit the buffer. */

static int cnf_canon(glb* g, void* frm, char* buf, int* pos, char** vnames, int* nv, int maxv,
                     void** fvars, int* nf, char** bound, int nb) {
  void* db=g->db;
  void *part, *op;
  int k, i;
  char* s;
  if (*pos>CNF_CANON_MAX-80) return 0;
  if (!frm) { *pos+=sprintf(buf+*pos,"()"); return 1; }
  if (wg_isatom(db,frm)) {
    if (cnf_isvar(g,frm)) {
      s=wg_atomstr1(db,frm);
      if (!s) return 0;
      for(k=0;k<*nv;k++) if (!strcmp(vnames[k],s)) break;
      if (k==*nv) {
        if (*nv>=maxv) return 0;
        vnames[(*nv)++]=s;
        for(i=nb-1;i>=0;i--) if (!strcmp(bound[i],s)) break;
        if (i<0) { if (*nf>=maxv) return 0; fvars[(*nf)++]=frm; }
      }
      *pos+=sprintf(buf+*pos," V%d",k);
      return 1;
    }
    s=wg_atomstr1(db,frm);
    if (wg_atomtype(db,frm)==WG_URITYPE || wg_atomtype(db,frm)==WG_STRTYPE) {
      if (!s || strlen(s)>60) return 0;
      *pos+=sprintf(buf+*pos," %c%s",(wg_atomtype(db,frm)==WG_URITYPE ? 'u' : 's'),s);
    } else if (wg_islogconnective(db,frm)) {
      *pos+=sprintf(buf+*pos," L%s",(s ? s : "?"));
    } else {
      // a number or another constant: its type and its printed value
      if (!s || strlen(s)>60) return 0;
      *pos+=sprintf(buf+*pos," t%d:%s",wg_atomtype(db,frm),s);
    }
    return 1;
  }
  op=wg_first(db,frm);
  *pos+=sprintf(buf+*pos," (");
  if (wg_isatom(db,op) && (wg_islogall(db,op) || wg_islogexists(db,op))) {
    // the bound variables are numbered here; they are bound inside. Their list
    // is on the heap: the recursion is as deep as the nesting of the formula, and
    // 8 kB in each frame would fill the 5 MB stack of the wasm build
    void* vars=wg_first(db,wg_rest(db,frm));
    char** nbound=(char**)malloc(sizeof(char*)*VARCOLLECT_SIZE);
    int nnb=nb, ok=1;
    if (!nbound) return 0;
    for(i=0;i<nb && i<VARCOLLECT_SIZE;i++) nbound[i]=bound[i];
    *pos+=sprintf(buf+*pos," L%s",(wg_islogall(db,op) ? "all" : "ex"));
    *pos+=sprintf(buf+*pos," (");
    for(part=vars; part; part=wg_rest(db,part)) {
      void* v=wg_first(db,part);
      if (!cnf_isvar(g,v) || nnb>=VARCOLLECT_SIZE) { ok=0; break; }
      s=wg_atomstr1(db,v);
      nbound[nnb++]=s;
      for(k=0;k<*nv;k++) if (!strcmp(vnames[k],s)) break;
      if (k==*nv) { if (*nv>=maxv) { ok=0; break; } vnames[(*nv)++]=s; }
      *pos+=sprintf(buf+*pos," V%d",k);
    }
    if (ok) {
      *pos+=sprintf(buf+*pos," )");
      ok=cnf_canon(g,wg_first(db,wg_rest(db,wg_rest(db,frm))),buf,pos,vnames,nv,maxv,fvars,nf,nbound,nnb);
    }
    free(nbound);
    if (!ok) return 0;
  } else {
    for(part=frm; part; part=wg_rest(db,part)) {
      if (!cnf_canon(g,wg_first(db,part),buf,pos,vnames,nv,maxv,fvars,nf,bound,nb)) return 0;
    }
  }
  *pos+=sprintf(buf+*pos," )");
  return (*pos<CNF_CANON_MAX-80);
}

/* the definition of a renamed part frm at the polarity pol (1, -1 or 0):
   returns the atom that replaces frm; the definition formulas go to *defs (a
   list) */

static void* cnf_define(glb* g, void* mpool, void* frm, int pol, void** defs) {
  void* db=g->db;
  // static: cnf_define does not call itself, and a compiler that inlines it into
  // the recursion of cnf_name would otherwise put 20 kB into each frame of it
  static char buf[CNF_CANON_MAX];
  static char* vnames[VARCOLLECT_SIZE];
  static void* fvars[VARCOLLECT_SIZE];
  int pos=0, nv=0, nf=0, i, need, have=0, ok;
  void *name=NULL, *atom, *args, *vlist, *dfrm;
  char nbuf[40];
  cnf_shared* e=NULL;
  // the table of the shared definitions belongs to one memory pool; the
  // printed form of frm (cnf_canon) finds a definition made before, whose
  // name is used again (need, have: the directions 1 and 2 as bits)
  if (cnf_table_mpool!=CNF_KEEP(mpool)) { cnf_table=NULL; cnf_table_mpool=CNF_KEEP(mpool); }
  ok=cnf_canon(g,frm,buf,&pos,vnames,&nv,VARCOLLECT_SIZE,fvars,&nf,NULL,0);
  need=(pol>0 ? 1 : (pol<0 ? 2 : 3));
  if (ok) {
    for(e=cnf_table; e; e=e->next) if (!strcmp(e->canon,buf)) break;
  } else {
    // no form: the free variables by the parser's collector, no sharing
    int flag=0;
    void* fl=wr_parse_freeoccs(g,mpool,NULL,frm,&flag);
    nf=0;
    for(; fl && nf<VARCOLLECT_SIZE; fl=wg_rest(db,fl)) fvars[nf++]=wg_first(db,fl);
  }
  if (e) {
    name=e->name; have=e->pols;
  } else {
    (dbmemsegh(db)->parse_newpred_nr)++;
    snprintf(nbuf,39,"%s%d",g->parse_newpred_prefix,dbmemsegh(db)->parse_newpred_nr);
    name=wg_mkatom(db,CNF_KEEP(mpool),WG_URITYPE,nbuf,NULL); // also in the table
    if (!name) return NULL;
    { // the definition as an equivalence (printed as an introduced definition)
      void *eargs=NULL, *eatom, *evl=NULL, *eq;
      for(i=nf-1;i>=0;i--) { eargs=wg_mkpair(db,mpool,fvars[i],eargs); evl=wg_mkpair(db,mpool,fvars[i],evl); }
      eatom=(eargs ? wg_mkpair(db,mpool,name,eargs) : name);
      eq=wg_mklist3(db,mpool,wg_makelogeqv(db,mpool),wr_clausify_copy(g,mpool,eatom),wr_clausify_copy(g,mpool,frm));
      if (eq && evl) eq=wg_mklist3(db,mpool,wg_makelogall(db,mpool),evl,eq);
      if (eq) cnf_eqdefs=wg_mkpair(db,mpool,wg_mklist2(db,mpool,name,eq),cnf_eqdefs);
    }
    if (ok) {
      { // the pool gives any address (a string before may have an odd length):
        // the entry starts at the next multiple of the size of a pointer
        char* raw=wg_alloc_mpool(db,CNF_KEEP(mpool),sizeof(cnf_shared)+sizeof(void*));
        e=(raw ? (cnf_shared*)(raw+((sizeof(void*)-((size_t)raw)%sizeof(void*))%sizeof(void*))) : NULL);
      }
      if (e) {
        e->canon=wg_alloc_mpool(db,CNF_KEEP(mpool),strlen(buf)+1);
        if (e->canon) {
          strcpy(e->canon,buf); e->name=name; e->pols=0; e->next=cnf_table; cnf_table=e;
        } else e=NULL;
      }
    }
  }
  // the atom: the name with the free variables of this occurrence
  args=NULL;
  for(i=nf-1;i>=0;i--) { args=wg_mkpair(db,mpool,fvars[i],args); if (!args) return NULL; }
  atom=(args ? wg_mkpair(db,mpool,name,args) : name);
  if (!atom) return NULL;
  vlist=NULL;
  for(i=nf-1;i>=0;i--) { vlist=wg_mkpair(db,mpool,fvars[i],vlist); if (!vlist) return NULL; }
  // the missing directions; each formula gets its own copies of the atom and
  // of the part, because the skolemization replaces variables in place
  if ((need&1) && !(have&1)) {
    dfrm=wg_mklist3(db,mpool,wg_makelogimp(db,mpool),wr_clausify_copy(g,mpool,atom),wr_clausify_copy(g,mpool,frm));
    if (dfrm && vlist) dfrm=wg_mklist3(db,mpool,wg_makelogall(db,mpool),vlist,dfrm);
    if (!dfrm) return NULL;
    *defs=wg_mkpair(db,mpool,dfrm,*defs);
  }
  if ((need&2) && !(have&2)) {
    dfrm=wg_mklist3(db,mpool,wg_makelogimp(db,mpool),wr_clausify_copy(g,mpool,frm),wr_clausify_copy(g,mpool,atom));
    if (dfrm && vlist) dfrm=wg_mklist3(db,mpool,wg_makelogall(db,mpool),vlist,dfrm);
    if (!dfrm) return NULL;
    *defs=wg_mkpair(db,mpool,dfrm,*defs);
  }
  if (e) {
    if (wr_cnf_undo_on && (e->pols|need)!=e->pols) cnf_undo_log_pols(e);
    e->pols|=need;
  }
  return atom;
}

/* the arrays of one chain node of cnf_name, on the heap: the recursion of cnf_name
   is as deep as the nesting of & and | in the formula, more than a hundred levels
   on some problems, and 32 kB in each frame would overflow the stack */
typedef struct {
  void* ops[CNF_MAXOPS];
  long ps[CNF_MAXOPS];
  long ns[CNF_MAXOPS];
  void* stack[CNF_MAXOPS];
} cnf_chain_work;

static void* cnf_name(glb* g, void* mpool, void* frm, int pol, int top, long* p, long* n, void** defs);

/* cnf_name on a chain of &, or of | and =>, with the arrays in *w */
static void* cnf_name_chain(glb* g, void* mpool, void* frm, void* op, int pol, int top, long* p, long* n,
                            void** defs, cnf_chain_work* w) {
  void* db=g->db;
  void *a, *b, *res;
  // a chain of the same connective is one node: its operands, with an
  // implication A => B as the disjunction of ~A and B
  void** ops=w->ops;
  long *ps=w->ps, *ns=w->ns;
  int isand=wg_islogand(db,op), nops=0, i, best, ctop, cpol;
  void** stack=w->stack;
  int sp=0;
  long tp, tn, mx;
  stack[sp++]=frm;
  while(sp>0) {
    void* x=stack[--sp];
    void* xop=(wg_ispair(db,x) ? wg_first(db,x) : NULL);
    if (x && wg_ispair(db,x) && wg_list_len(db,x)==3 && xop && wg_isatom(db,xop) &&
        ((isand && wg_islogand(db,xop)) || (!isand && (wg_islogor(db,xop) || wg_islogimp(db,xop)))) &&
        sp+2<CNF_MAXOPS) {
      a=wg_first(db,wg_rest(db,x));
      b=wg_first(db,wg_rest(db,wg_rest(db,x)));
      if (!isand && wg_islogimp(db,xop)) {
        a=wg_mklist2(db,mpool,wg_makelogneg(db,mpool),a);
        if (!a) return NULL;
      }
      stack[sp++]=b; stack[sp++]=a;
    } else {
      // more than CNF_MAXOPS operands: the chain stays as it is (its counts
      // stay 1, as cnf_name set them)
      if (nops>=CNF_MAXOPS) return frm;
      ops[nops++]=x;
    }
  }
  // the operands: the context of an operand is additive only for a
  // conjunction at a positive top (or a disjunction at a negative top)
  ctop=(top && ((isand && pol>0) || (!isand && pol<0)));
  cpol=pol;
  for(i=0;i<nops;i++) {
    ops[i]=cnf_name(g,mpool,ops[i],cpol,ctop,&ps[i],&ns[i],defs);
    if (!ops[i]) return NULL;
  }
  // the counts of the chain: for & the clauses of the operands added and
  // those of their negations multiplied, for | the reverse. While a count at
  // the polarity of the chain is above cnf_naming (and the chain is not a
  // top-level & at a positive or a | at a negative polarity), the operand with
  // the largest count is named (cnf_define) and counts 1
  for(;;) {
    tp=(isand ? 0 : 1); tn=(isand ? 1 : 0);
    for(i=0;i<nops;i++) {
      if (isand) { tp=cnf_add(tp,ps[i]); tn=cnf_mul(tn,ns[i]); }
      else { tp=cnf_mul(tp,ps[i]); tn=cnf_add(tn,ns[i]); }
    }
    best=-1; mx=1;
    if (pol>=0 && tp>wr_cnf_naming && !(top && isand)) {
      for(i=0;i<nops;i++) if (ps[i]>mx) { mx=ps[i]; best=i; }
      if (best>=0) {
        ops[best]=cnf_define(g,mpool,ops[best],(pol>0 ? 1 : 0),defs);
        if (!ops[best]) return NULL;
        ps[best]=1; ns[best]=1;
        continue;
      }
    }
    if (pol<=0 && tn>wr_cnf_naming && !(top && !isand)) {
      best=-1; mx=1;
      for(i=0;i<nops;i++) if (ns[i]>mx) { mx=ns[i]; best=i; }
      if (best>=0) {
        ops[best]=cnf_define(g,mpool,ops[best],(pol<0 ? -1 : 0),defs);
        if (!ops[best]) return NULL;
        ps[best]=1; ns[best]=1;
        continue;
      }
    }
    break;
  }
  *p=tp; *n=tn;
  // the chain again, binary from the right
  res=ops[nops-1];
  for(i=nops-2;i>=0;i--) {
    res=wg_mklist3(db,mpool,(isand ? wg_makelogand(db,mpool) : wg_makelogor(db,mpool)),ops[i],res);
    if (!res) return NULL;
  }
  return res;
}

/* the naming pass: frm at the polarity pol (1, -1, 0 for both); top: the
   clauses of this occurrence go into the clause set without other literals.
   Returns the rewritten formula and its counts *p (clauses of frm) and *n
   (clauses of its negation). */

static void* cnf_name(glb* g, void* mpool, void* frm, int pol, int top, long* p, long* n, void** defs) {
  void* db=g->db;
  void *op, *a, *b, *res;
  long pa, na, pb, nb;
  int len;
  *p=1; *n=1;
  if (g->parse_errflag || !frm || wg_isatom(db,frm)) return frm;
  op=wg_first(db,frm);
  len=wg_list_len(db,frm);
  if (wg_ispair(db,op) && len<2) return cnf_name(g,mpool,op,pol,top,p,n,defs);
  if (!wg_isatom(db,op) || !wg_islogconnective(db,op)) return frm; // an atom
  if (wg_islogneg(db,op) && len==2) {
    a=cnf_name(g,mpool,wg_first(db,wg_rest(db,frm)),-pol,top,&pa,&na,defs);
    if (!a) return NULL;
    *p=na; *n=pa;
    return wg_mklist2(db,mpool,op,a);
  }
  if ((wg_islogall(db,op) || wg_islogexists(db,op)) && len==3) {
    a=cnf_name(g,mpool,wg_first(db,wg_rest(db,wg_rest(db,frm))),pol,top,p,n,defs);
    if (!a) return NULL;
    return wg_mklist3(db,mpool,op,wg_first(db,wg_rest(db,frm)),a);
  }
  if (wg_islogeqv(db,op) && len==3) {
    int nm;
    a=cnf_name(g,mpool,wg_first(db,wg_rest(db,frm)),0,0,&pa,&na,defs);
    b=cnf_name(g,mpool,wg_first(db,wg_rest(db,wg_rest(db,frm))),0,0,&pb,&nb,defs);
    if (!a || !b) return NULL;
    for(nm=0;nm<2;nm++) {
      *p=cnf_add(cnf_mul(na,pb),cnf_mul(pa,nb));
      *n=cnf_add(cnf_mul(pa,pb),cnf_mul(na,nb));
      if (!((pol>=0 && *p>wr_cnf_naming) || (pol<=0 && *n>wr_cnf_naming))) break;
      // the side with the larger count is named, with both directions
      if ((pa>na ? pa : na)>=(pb>nb ? pb : nb) && (pa>1 || na>1)) {
        a=cnf_define(g,mpool,a,0,defs); pa=1; na=1;
      } else if (pb>1 || nb>1) {
        b=cnf_define(g,mpool,b,0,defs); pb=1; nb=1;
      } else break;
      if (!a || !b) return NULL;
    }
    *p=cnf_add(cnf_mul(na,pb),cnf_mul(pa,nb));
    *n=cnf_add(cnf_mul(pa,pb),cnf_mul(na,nb));
    return wg_mklist3(db,mpool,op,a,b);
  }
  if ((wg_islogand(db,op) || wg_islogor(db,op) || wg_islogimp(db,op)) && len==3) {
    cnf_chain_work* w=malloc(sizeof(cnf_chain_work));
    if (!w) return NULL;
    res=cnf_name_chain(g,mpool,frm,op,pol,top,p,n,defs,w);
    free(w);
    return res;
  }
  return frm;
}

/* two terms of the clausified formula are equal: the same structure, atoms
   with the same type and printed value (a variable by its name) */

static int cnf_term_equal(void* db, void* x, void* y) {
  char *sx, *sy;
  if (x==y) return 1;
  if (!x || !y) return 0;
  if (wg_isatom(db,x) || wg_isatom(db,y)) {
    if (!wg_isatom(db,x) || !wg_isatom(db,y)) return 0;
    if (wg_atomtype(db,x)!=wg_atomtype(db,y)) return 0;
    if (wg_islogconnective(db,x) || wg_islogconnective(db,y))
      return wg_islogconnective(db,x) && wg_islogconnective(db,y) &&
             wg_islogneg(db,x)==wg_islogneg(db,y) && wg_islogand(db,x)==wg_islogand(db,y) &&
             wg_islogor(db,x)==wg_islogor(db,y);
    sx=wg_atomstr1(db,x); sy=wg_atomstr1(db,y);
    if (!sx || !sy || strcmp(sx,sy)) return 0;
    sx=wg_atomstr2(db,x); sy=wg_atomstr2(db,y);
    if ((sx==NULL)!=(sy==NULL)) return 0;
    return (!sx || !strcmp(sx,sy));
  }
  for(; x && y; x=wg_rest(db,x), y=wg_rest(db,y)) {
    if (!cnf_term_equal(db,wg_first(db,x),wg_first(db,y))) return 0;
  }
  return (x==NULL && y==NULL);
}

/* a literal: 1 positive, 0 negative; *atom its atom */

static int cnf_literal(void* db, void* lit, void** atom) {
  if (wg_ispair(db,lit) && wg_isatom(db,wg_first(db,lit)) && wg_islogneg(db,wg_first(db,lit))) {
    *atom=wg_first(db,wg_rest(db,lit));
    return 0;
  }
  *atom=lit;
  return 1;
}

static int cnf_collect_lits(void* db, void* frm, void** lits, int* n, int max) {
  if (frm && wg_ispair(db,frm) && wg_list_len(db,frm)==3 && wg_isatom(db,wg_first(db,frm)) &&
      wg_islogor(db,wg_first(db,frm))) {
    return cnf_collect_lits(db,wg_first(db,wg_rest(db,frm)),lits,n,max) &&
           cnf_collect_lits(db,wg_first(db,wg_rest(db,wg_rest(db,frm))),lits,n,max);
  }
  if (*n>=max) return 0;
  lits[(*n)++]=frm;
  return 1;
}

/* the clauses of the clausified formula frm (a conjunction of disjunctions)
   without tautologies and without repeated literals; a clause that is a
   tautology is left out (*removed counts them); NULL when every clause is a
   tautology */

static int cnf_is_and(void* db, void* frm) {
  return frm && wg_ispair(db,frm) && wg_list_len(db,frm)==3 && wg_isatom(db,wg_first(db,frm)) &&
         wg_islogand(db,wg_first(db,frm));
}

static void* cnf_clean_clause(glb* g, void* mpool, void* frm, int* removed);

/* The & chain of the definitions is nested on the left (all & one, in the naming
   of wr_clausify_formula) and has one level per definition, more than a thousand
   on some problems: the left side is walked in a loop (an array on the heap holds
   the & nodes of the left spine), only the right sides recurse, and the array of
   the literals is in cnf_clean_clause, not in the frames of the recursion. The
   result is the same as that of the recursion on both sides. */
static void* cnf_clean(glb* g, void* mpool, void* frm, int* removed) {
  void* db=g->db;
  void *a, *b, *x, **spine;
  long n=0, i;
  if (!frm) return NULL;
  if (!cnf_is_and(db,frm)) return cnf_clean_clause(g,mpool,frm,removed);
  for(x=frm; cnf_is_and(db,x); x=wg_first(db,wg_rest(db,x))) n++;
  spine=malloc(n*sizeof(void*));
  if (!spine) return frm; // no memory: as it is
  for(i=0,x=frm; i<n; i++,x=wg_first(db,wg_rest(db,x))) spine[i]=x;
  a=cnf_clean_clause(g,mpool,x,removed); // x: the leftmost part, not an &
  for(i=n-1; i>=0; i--) {
    b=cnf_clean(g,mpool,wg_first(db,wg_rest(db,wg_rest(db,spine[i]))),removed);
    if (!a) a=b;
    else if (b) a=wg_mklist3(db,mpool,wg_first(db,spine[i]),a,b);
  }
  free(spine);
  return a;
}

/* cnf_clean on a part that is not an &: one clause */
static void* cnf_clean_clause(glb* g, void* mpool, void* frm, int* removed) {
  void* db=g->db;
  void *lits[VARCOLLECT_SIZE], *res, *ai, *aj;
  int n=0, i, j, k, si, sj;
  if (!frm) return NULL;
  if (!cnf_collect_lits(db,frm,lits,&n,VARCOLLECT_SIZE)) return frm; // too long: as it is
  for(i=0;i<n;i++) {
    si=cnf_literal(db,lits[i],&ai);
    for(j=i+1;j<n;j++) {
      sj=cnf_literal(db,lits[j],&aj);
      if (si!=sj && cnf_term_equal(db,ai,aj)) { (*removed)++; return NULL; }
    }
  }
  // the repeated literals
  for(i=0,k=0;i<n;i++) {
    for(j=0;j<k;j++) if (cnf_term_equal(db,lits[i],lits[j])) break;
    if (j==k) lits[k++]=lits[i];
  }
  if (k==n) return frm;
  res=lits[k-1];
  for(i=k-2;i>=0;i--) {
    res=wg_mklist3(db,mpool,wg_makelogor(db,mpool),lits[i],res);
    if (!res) return frm;
  }
  return res;
}

void* wr_clausify_formula(glb* g, void* mpool, void* frm, 
      void* clrole, void* skname) {
  void* db=g->db;
  void* head;
  void* res;
  void* defs=NULL;
  int varnr=0;
  void* op;
  void* skclause;
  gint cell;
  gcell *cellptr;
  int clauseflag=0;
  void* freevars=NULL;

#ifdef TDEBUG   
  printf("wr_clausify_formula starting with frm\n");  
  wg_mpool_print(db,frm); 
  printf("\n");
  wg_tptp_print(db,frm); 
  printf("\n");
#endif  
  if (g->parse_errflag) return NULL;
  if (wg_isatom(db,frm)) {
    // constant
    return frm;
  }  
  head=wg_first(db,frm);
  if (!wg_ispair(db,head) && !wg_islogconnective(db,head)) {
    // nonlogical term
    return frm;
  }
  // collect freevars
  freevars=wr_parse_freeoccs(g,mpool,NULL,frm,&clauseflag);
  /*
  printf("\nfreevars\n");
  wg_mpool_print(db,freevars);
  printf("\n");
  */
  if (freevars) frm=wg_mklist3(db,mpool,wg_makelogall(db,mpool),freevars,frm); 
  if (!wg_isatom(db,head)) {
    // first el is a list itself
    if (!wg_rest(db,frm)) {
      // pointless parenthesis around formula: lift up
      return wr_clausify_formula(g,mpool,head,clrole,skname);
    } else {
      // seems to be wrong syntax
      return show_clausify_warning(g,"formula has a complex term leading a term");     
    }
  }
  // here we have a logical formula with head being connector
  if (wr_cnf_naming>0) {
    // the definitional clausification: name, then clausify the formula and
    // each definition as before, without the old definitions
    void *ndefs=NULL, *part, *one, *all;
    long cp, cn;
    int oldnewpred=(g->parse_newpred_strat);
    void* named;
    cnf_eqdefs=NULL;
    named=cnf_name(g,mpool,frm,1,1,&cp,&cn,&ndefs);
    if (!named) return show_clausify_warning(g,"memory pool full in naming");
    (g->parse_newpred_strat)=0;
    wr_cnf_naming=-wr_cnf_naming; // the definitions and the formula are not named again
#ifdef STORE_SKOLEM_STEPS
    if ((g->store_fof_skolem_steps) && skname) {
      // the proof print: each new definition is stored as name_$dfK, the
      // equivalence of its atom and its part; the step name_$sk (the named
      // formula, stored by the call below) cites the definitions it contains
      void* dp;
      for(dp=cnf_eqdefs; dp; dp=wg_rest(db,dp))
        cnf_store_definition(g,mpool,skname,clrole,wg_first(db,wg_first(db,dp)),wg_first(db,wg_rest(db,wg_first(db,dp))));
    }
#endif
    all=wr_clausify_formula(g,mpool,named,clrole,skname);
    for(part=ndefs; part && all; part=wg_rest(db,part)) {
      one=wr_clausify_formula(g,mpool,wg_first(db,part),clrole,NULL);
      if (!one) { all=NULL; break; }
      all=wg_mklist3(db,mpool,wg_makelogand(db,mpool),all,one);
    }
    wr_cnf_naming=-wr_cnf_naming;
    (g->parse_newpred_strat)=oldnewpred;
    if (!all) return show_clausify_warning(g,"memory pool full in naming");
    { // the tautologies and the repeated literals
      int removed=0;
      void* cleaned=cnf_clean(g,mpool,all,&removed);
      if (cleaned) all=cleaned;
    }
    return all;
  }
  res=wr_clausify_negpush(g,mpool,frm,1);
  if (g->parse_errflag) return NULL;
#ifdef TDEBUG  
  printf("\nwr_clausify_negpush ending with res\n");  
  wg_mpool_print(db,res); 
  printf("\n\n");
#endif
  res=wr_clausify_miniscope(g,mpool,res);
  if (g->parse_errflag) return NULL;
#ifdef TDEBUG  
  printf("\nwr_clausify_miniscope ending with res\n");  
  wg_mpool_print(db,res); 
  printf("\n\n");
#endif 
  //exit(0);
  res=wr_clausify_skolemize(g,mpool,res,NULL,&varnr);
  if (g->parse_errflag) return NULL;
#ifdef STORE_SKOLEM_STEPS  
  if (g->store_fof_skolem_steps) {
    if (res && skname) {
      void* sres=(wr_cnf_keep_mpool ? wr_clausify_copy_out(g,wr_cnf_keep_mpool,mpool,res) : res);
      if (!sres) return NULL;
      skclause=wg_mklist4(db,CNF_KEEP(mpool),NULL,skname,clrole,sres);         
      if (g->parse_errflag) return NULL;
      (void)cell; (void)cellptr;
      if (!cnf_infrm_store(g,skclause)) return NULL;
    }
  }  
#endif  
#ifdef TDEBUG  
  printf("\nwr_clausify_skolemize ending with res and varnr %d sknr %d\n",
     varnr,dbmemsegh(db)->parse_skolem_nr);  
  wg_mpool_print(db,res); 
  printf("\nstarting to distribute\n");
#endif
  { void *oldsk=cnf_def_skname, *oldrole=cnf_def_role;
    if (skname) { cnf_def_skname=skname; cnf_def_role=clrole; }
    res=wr_clausify_distribute(g,mpool,res,&defs,0);
    cnf_def_skname=oldsk; cnf_def_role=oldrole;
  }
  if (g->parse_errflag) return NULL;
#ifdef TDEBUG
  printf("\nwr_clausify_formula ending with res\n");  
  wg_mpool_print(db,res); 
  printf("\n\n");
  printf("\nand defs\n");  
  wg_mpool_print(db,defs); 
  printf("\n\n");
#endif  
  if (res && defs) {
    op=wg_makelogand(db,mpool);
    res=wg_mklist3(db,mpool,op,res,defs);
    if (!op || !res) return show_clausify_warning(g,"cannot create a new list");
  }
#ifdef TDEBUG
  printf("\nfinal res\n");  
  wg_mpool_print(db,res); 
  printf("\n\n");
  wg_tptp_print(db,res); 
  printf("\n");
#endif    
  return res;  
}


/* 
   Push negation in and convert 
     implication -> 
     equivalence <->
     xor +
   to disjunctions and conjunctions.
   Takes:
      frm: a tree like ["-",["&",["&",["->","a",2],"a"],["-",2]]]
      sign: true or false 
   Returns:
      a new tree containing only & and V and the negation pushed to variables.
*/

void* wr_clausify_negpush(glb* g, void* mpool, void* frm, int sign) {
  void* db=g->db;
  void *res, *op, *newop, *newop2;
  void *part, *tmp;
  void *arg, *arg1, *arg2, *arg1cp, *arg2cp; 
  void *res1, *res2, *res3, *res4, *res5, *res6; 
  int len;  

  //printf("wr_clausify_negpush starting with sign %d and frm\n",sign);  
  //wg_mpool_print(db,frm); 
  //printf("\n");

  if (wg_isatom(db,frm)) {
    // constant
    if (sign) return frm;
    else return wg_mklist2(db,mpool,wg_makelogneg(db,mpool),frm);
  }  
  op=wg_first(db,frm);
  if (wg_ispair(db,op) && !wg_rest(db,frm)) {
    // pointless parenthesis around formula: lift up
    return wr_clausify_negpush(g,mpool,op,sign);
  }  
  if (!wg_islogconnective(db,op)) {
    // nonlogical term
    if (sign) return frm;
    else return wg_mklist2(db,mpool,wg_makelogneg(db,mpool),frm);
  } 
  // frm is a logical term
  len=wg_list_len(db,frm);
  // must have at least one arg
  if (len<2) return show_clausify_warning(g,"formula contains op with no args");
  if (wg_islogneg(db,op)) {
    arg1=wg_first(db,wg_rest(db,frm));
    if (wg_isatom(db,arg1) || 
        (wg_ispair(db,arg1) && 
         wg_isatom(db,wg_first(db,arg1)) &&
         !wg_islogconnective(db,wg_first(db,arg1))) ) {
      // nonlogical argument to negation
      if (sign) return frm;
      else return arg1;
    } else {      
      // logical argument to negation
      return wr_clausify_negpush(g,mpool,arg1,!sign);
    }  
  }  
  // we have a binary operator: must have at least two args
  if (len<3) return show_clausify_warning(g,"binary op in a formula has less than 2 args");
  if (wg_islogand(db,op) || wg_islogor(db,op)) {
    // op is and / or 
    // newop changes if negative sign
    if (sign) newop=op;
    else if (wg_islogand(db,op)) newop=wg_makelogor(db,mpool);
    else newop=wg_makelogand(db,mpool);
    res=NULL;
    for(part=wg_rest(db,frm); part!=NULL; part=wg_rest(db,part)) {
      arg=wg_first(db,part);
      tmp=wr_clausify_negpush(g,mpool,arg,sign);
      res=wg_mkpair(db,mpool,tmp,res);
      if (!tmp || !res) return show_clausify_warning(g,"memory pool full in negation push");
    }
    res=wg_mkpair(db,mpool,newop,res);
    if (!newop || !res) return show_clausify_warning(g,"memory pool full in negation push");
    return res;
  } else if (wg_islogimp(db,op)) {
    // op is =>
    if (sign) newop=wg_makelogor(db,mpool);
    else newop=wg_makelogand(db,mpool);   
    res1=NULL;
    for(part=wg_rest(db,frm); part!=NULL; part=wg_rest(db,part)) {
      arg=wg_first(db,part);
      if (!wg_rest(db,part)) {
        // last elem: implication result
        tmp=wr_clausify_negpush(g,mpool,arg,sign);
        res1=wg_mkpair(db,mpool,tmp,res1);         
      } else {
        // not a last elem: implication argument
        tmp=wr_clausify_negpush(g,mpool,arg,!sign);        
        res1=wg_mkpair(db,mpool,tmp,res1);
        if (!tmp || !res1) return show_clausify_warning(g,"memory pool full in negation push");             
      }     
    }  
    res=wg_mkpair(db,mpool,newop,res1);
    if (!newop || !tmp || !res || !res1) return show_clausify_warning(g,"memory pool full in negation push");
    return res;
  } else if (wg_islogall(db,op) || wg_islogexists(db,op)) {
    // op is a quantifer all or exists
    if (len!=3) return show_clausify_warning(g,"quantifier in a formula does not have 2 args");
    if (sign) newop=op;
    else if (wg_islogall(db,op)) newop=wg_makelogexists(db,mpool);
    else newop=wg_makelogall(db,mpool);
    arg1=wg_first(db,wg_rest(db,frm));
    arg2=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    res1=wr_clausify_negpush(g,mpool,arg2,sign);
    res=wg_mklist3(db,mpool,newop,arg1,res1);
    if (!newop || !res1 || !res) return show_clausify_warning(g,"memory pool full in negation push");
    return res;  
  } else if (wg_islogeqv(db,op)) {
    // op is <=>
    if (len!=3) return show_clausify_warning(g,"equivalence op in a formula does not have 2 args");
    //in positive case:
    //res=["&",["V",formula_negpush(frm[1],false),
    //               formula_negpush(frm[2],true)],
    //          ["V",formula_negpush(frm[1],true),
    //               formula_negpush(frm[2],false)] ];
    if (sign || wr_cnf_neg_eqv) {     
      newop=wg_makelogand(db,mpool);
      newop2=wg_makelogor(db,mpool);      
    } else {
      newop=wg_makelogor(db,mpool);
      newop2=wg_makelogand(db,mpool);
    }  
    arg1=wg_first(db,wg_rest(db,frm));
    arg2=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    arg1cp=wr_clausify_copy(g,mpool,arg1);
    arg2cp=wr_clausify_copy(g,mpool,arg2);
    if (!arg1cp || !arg2cp) return show_clausify_warning(g,"memory pool full in negation push");
    if (!sign && wr_cnf_neg_eqv) {
      // the switch cnf_neg_eqv: ~(A <=> B) as (A | B) & (~A | ~B), with no
      // disjunction of conjunctions for the distribution
      res1=wr_clausify_negpush(g,mpool,arg1,1);
      res2=wr_clausify_negpush(g,mpool,arg2,1);
      res3=wr_clausify_negpush(g,mpool,arg1cp,0);
      res4=wr_clausify_negpush(g,mpool,arg2cp,0);
    } else {
      res1=wr_clausify_negpush(g,mpool,arg1,!sign);
      res2=wr_clausify_negpush(g,mpool,arg2,sign);
      res3=wr_clausify_negpush(g,mpool,arg1cp,sign);
      res4=wr_clausify_negpush(g,mpool,arg2cp,!sign);
    }
    res5=wg_mklist3(db,mpool,newop2,res1,res2);
    res6=wg_mklist3(db,mpool,newop2,res3,res4);
    res=wg_mklist3(db,mpool,newop,res5,res6);
    if (!newop || !newop2 || !res1 || !res2 || !res3 || !res4 || !res5 || !res6 || !res) {
      return show_clausify_warning(g,"memory pool full in negation push");
    }  
    return res; 
  } 
  // should not happen
  return show_clausify_warning(g,"unexpected formula structure at a negpush phase");
}

void* wr_clausify_copy(glb* g, void* mpool, void* term) {
  void* db=g->db;
  void *el, *part;
  void *res, *tmp;

#ifdef DEBUG
  printf("\nwr_clausify_copy starting with term\n");  
  wg_mpool_print(db,term); 
  printf("\n");
#endif
  if (!term) return term;
  if (wg_isatom(db,term)) {
    res=term;   
  } else { 
    res=NULL;    
    for(part=term; part!=NULL; part=wg_rest(db,part)) {
      el=wg_first(db,part);    
      if (wg_isatom(db,el)) {
        res=wg_mkpair(db,mpool,el,res);
        if (res==NULL) return show_clausify_warning(g,"failed to copy term");
      } else {
        tmp=wr_clausify_copy(g,mpool,el);
        if (tmp==NULL) return show_clausify_warning(g,"failed to copy term");
        res=wg_mkpair(db,mpool,tmp,res);      
        if (res==NULL) return show_clausify_warning(g,"failed to copy term");
      }
    }
    res=wg_reverselist(db,mpool,res);
  }  
#ifdef DEBUG
  printf("\nwr_clausify_copy ending with res\n");  
  wg_mpool_print(db,res); 
  printf("\n");
#endif  
  return res;  
}  



/* 
   Miniscope: 
     build a new res with quantifiers pushed as far inside as possible
     (all [X,..,Y] frm) and (exists [X,...,Y] frm)   
   Assumes negation has been previously pushed inside, but distribution
   and skolemization not done. 

  fof(main,axiom,(
    ! [x] : ? [z] : (p(x,z) | q(x,z))  )).
  gives 
    ! [x] : ((? [z] : p(x,z)) | (? [z] : q(x,z))) 
   p(x,sk1(x)) | q(x,sk2(x)) 

  fof(main,axiom,(
    ! [x,y] : ? [z] : (p(z) | q(x,y))  )).
  gives
    ((? [z] : p(z)) | q(x,y)) 
    ((? [z] : p(z)) | (! [x,y] : q(x,y))) 
    p(sk) | q(x,y)

*/

void* wr_clausify_miniscope(glb* g, void* mpool, void* frm) {
  void* db=g->db;
  void *res, *op, *op3_1;
  void *arg2, *arg3, *arg3_1, *arg3_2;
  void *vars3_1, *vars3_2;
  void *res1, *res2; 
  int len;  
  void *newvars;

#ifdef DEBUG
  printf("wr_clausify_miniscope starting on\n");  
  wg_mpool_print(db,frm); 
  printf("\n");
#endif  

  if (wg_isatom(db,frm)) {
    // simple atom
    return frm;
  }  
  op=wg_first(db,frm);
  len=wg_list_len(db,frm);
  if (wg_ispair(db,op) && len<2) {
    // pointless parenthesis around formula: lift up
    return wr_clausify_miniscope(g,mpool,op);
  }
  if (wg_ispair(db,op)) {
    // should not happen
    return show_clausify_warning(g,"nonatomic head detected in a miniscope phase");
  }
  if (!wg_islogconnective(db,op) || wg_islogneg(db,op)) {
    // simple nonlogical term or a negated atom
    return frm;
  }
  if (wg_islogall(db,op) || wg_islogexists(db,op)) {
    arg2=wg_first(db,wg_rest(db,frm));
    arg3=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    //newvars=wr_clausify_append_vars(g,mpool,vars,arg2,1,varnr);
#ifdef DEBUG
    printf("newvars for forall became \n");  
    wg_mpool_print(db,newvars); 
    printf("\n");
#endif     
    arg3=wr_clausify_miniscope(g,mpool,arg3);
    if (!wg_ispair(db,arg3)) {
      return arg3;
    } else {
      op3_1=wg_first(db,arg3);
      if (wg_islogand(db,op3_1) || wg_islogor(db,op3_1)) {
        // distribute over or and and
        arg3_1=wg_first(db,wg_rest(db,arg3));
        arg3_2=wg_first(db,wg_rest(db,wg_rest(db,arg3)));
        vars3_1=wr_miniscope_freeoccs(g,mpool,arg2,arg3_1);
        vars3_2=wr_miniscope_freeoccs(g,mpool,arg2,arg3_2);
        if (vars3_1==NULL && vars3_2==NULL) {
          res=arg3;
        } else if (vars3_1==NULL) {
          res1=wg_mklist3(db,mpool,op,vars3_2,arg3_2);
          res=wg_mklist3(db,mpool,op3_1,arg3_1,res1);
        } else if (vars3_2==NULL) {
          res1=wg_mklist3(db,mpool,op,vars3_1,arg3_1);
          res=wg_mklist3(db,mpool,op3_1,res1,arg3_2);
        } else if ((wg_islogand(db,op3_1) && wg_islogall(db,op)) ||
                   (wg_islogor(db,op3_1) && wg_islogexists(db,op)) ) {          
          // can always distribute
          res1=wg_mklist3(db,mpool,op,vars3_1,arg3_1);
          res2=wg_mklist3(db,mpool,op,vars3_2,arg3_2);    
          res=wg_mklist3(db,mpool,op3_1,res1,res2);
        } else {          
          // cannot distribute
          // remove not-occurring vars from quantifier
          newvars=wr_add_freeoccs(g,mpool,vars3_1,vars3_2);         
          if (newvars==NULL) res=arg3;
          else res=wg_mklist3(db,mpool,op,newvars,arg3);
        } 
      } else {
        // connective after quantifier was not or or and
        // remove not-occurring vars from quantifier
        newvars=wr_miniscope_freeoccs(g,mpool,arg2,arg3);
        if (newvars==NULL) res=arg3;
        else res=wg_mklist3(db,mpool,op,newvars,arg3);
      }
      return res;
    }
  } else {
    // connective but not all or exists
    if (len!=3) return frm;
    arg2=wg_first(db,wg_rest(db,frm));
    arg3=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    res1=wr_clausify_miniscope(g,mpool,arg2);
    res2=wr_clausify_miniscope(g,mpool,arg3);   
    res=wg_mklist3(db,mpool,op,res1,res2);
    return res;
  }  
}  

void *wr_miniscope_freeoccs(glb* g, void* mpool, void* vars, void* frm) {
  void *db=g->db;
  void *res, *arg2, *arg3;
  void *op, *newvars, *termoccs, *freeoccs;
  void *term, *termpart;
  int len;

  //printf("\nwr_miniscope_freeoccs on ");
  //wg_mpool_print(db,frm);
  //printf("\n");

  if (vars==NULL) return NULL;
  if (wg_isatom(db,frm)) {
    // simple atom
    //return wg_mkpair(db,mpool,frm,NULL);
    if (wr_freeoccs_invars(g,mpool,vars,frm)) {
      res=wg_mkpair(db,mpool,frm,NULL);
      return res;
    } else {
      return NULL;
    }    
  }  
  op=wg_first(db,frm);
  len=wg_list_len(db,frm);
  if (wg_ispair(db,op) && len<2) {
    // pointless parenthesis around formula: lift up
    return wr_miniscope_freeoccs(g,mpool,vars,op);
  }
  if (wg_ispair(db,op)) {
    // should not happen
    return show_clausify_warning(g,"nonatomic head detected in a miniscope phase");
  }
  if (wg_islogall(db,op) || wg_islogexists(db,op)) {
    // quantifier
    arg2=wg_first(db,wg_rest(db,frm));
    arg3=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    newvars=wr_miniscope_varssubset(g,mpool,vars,arg2);
    termoccs=wr_miniscope_freeoccs(g,mpool,newvars,arg3);
    return termoccs;  
  } else {
    // logical or a nonlogical term: loop over
    freeoccs=NULL;
    if (wg_islogconnective(db,op)) {
      termpart=wg_rest(db,frm);
    } else {
      termpart=frm;
    }  
    for(; termpart!=NULL; termpart=wg_rest(db,termpart)) {
      term=wg_first(db,termpart);
      termoccs=wr_miniscope_freeoccs(g,mpool,vars,term);
      //printf("\ntermoccs ");
      //wg_mpool_print(db,termoccs);
      //printf("\n");
      if (termoccs) freeoccs=wr_add_freeoccs(g,mpool,freeoccs,termoccs);      
    }
    return freeoccs;
  } 
}

int wr_freeoccs_invars(glb* g, void* mpool, void* vars, void* frm) {  
  void* db;
  void *boundvar, *boundpart;
  char* str;

  if (vars==NULL) return 0;
  db=g->db;
  str=wg_atomstr1(db,frm);
  for(boundpart=vars; boundpart!=NULL; boundpart=wg_rest(db,boundpart)) {
    boundvar=wg_first(db,boundpart); 
    if (!strcmp(str,wg_atomstr1(db,boundvar))) {
      // same vars      
      return 1;
    }  
  }
  return 0;
}

void* wr_miniscope_varssubset(glb* g, void* mpool, void* vars, void* boundvars) {
  void* db=g->db;
  void *res=NULL, *part, *boundpart, *var, *boundvar;
  int found=0;

  if (vars==NULL) return NULL;
  if (boundvars==NULL) return vars;
  for(part=vars; part!=NULL; part=wg_rest(db,part)) { 
    var=wg_first(db,part); 
    for(boundpart=boundvars; boundpart!=NULL; boundpart=wg_rest(db,boundpart)) {
      boundvar=wg_first(db,boundpart); 
      if (!strcmp(wg_atomstr1(db,var),wg_atomstr1(db,boundvar))) {
        // same vars
        if (wg_rest(db,vars)==NULL) return NULL; // no other vars
        found=1;
        break;
      }  
    }
    if (found) break;  
  }
  if (!found) return vars;  
  // overlap found, construct the subset
  for(part=vars; part!=NULL; part=wg_rest(db,part)) { 
    var=wg_first(db,part); 
    found=0;
    for(boundpart=boundvars; boundpart!=NULL; boundpart=wg_rest(db,boundpart)) {
      boundvar=wg_first(db,boundpart); 
      if (!strcmp(wg_atomstr1(db,var),wg_atomstr1(db,boundvar))) {
        // same vars
        found=1;
        break;
      }  
    }
    if (!found) {
      // add to the ok subset
      res=wg_mkpair(db,mpool,var,res);
    }
  }
  return res;
}

void* wr_add_freeoccs(glb* g, void* mpool, void* vars, void* termoccs) {
  void* db=g->db;
  void *res, *part, *boundpart, *var, *boundvar;
  int found=0;

  if (termoccs==NULL) return vars;
  if (vars==NULL) return termoccs; 
  res=vars;
  for(part=termoccs; part!=NULL; part=wg_rest(db,part)) { 
    var=wg_first(db,part); 
    // check if already present in vars
    found=0;
    for(boundpart=vars; boundpart!=NULL; boundpart=wg_rest(db,boundpart)) {
      boundvar=wg_first(db,boundpart); 
      if (!strcmp(wg_atomstr1(db,var),wg_atomstr1(db,boundvar))) {
        // same vars
        found=1;
        break;
      }  
    }
    if (!found) {
      // add to the ok subset
      res=wg_mkpair(db,mpool,var,res);
    }
  }
  return res;
}

/* 
   Skolemize: 
     destructively convert
     (all [X,..,Y] frm) and (exists [X,...,Y] frm)
     renaming and skolemizing as necessary:
     resulting frm has vars and constants and no quantifiers.
   Terms are converted by replacing vars/atoms in-place,
   formula layer around is built anew (i.e. nondestructively).
   Assumes negation has been previously pushed inside, but distribution
   not done.  
*/

void* wr_clausify_skolemize(glb* g, void* mpool, void* frm, void* vars, int* varnr) {
  void* db=g->db;
  void *res, *op;
  void *arg2, *arg3;
  void *res2, *res3; 
  int len;  
  void *newvars;

#ifdef DEBUG
  printf("wr_clausify_skolemize starting on\n");  
  wg_mpool_print(db,frm); 
  printf("\n");
#endif 

  if (wg_isatom(db,frm)) {
    // simple atom
    return frm;
  }  
  op=wg_first(db,frm);
  len=wg_list_len(db,frm);
  if (wg_ispair(db,op) && len<2) {
    // pointless parenthesis around formula: lift up
    return wr_clausify_skolemize(g,mpool,op,vars,varnr);
  }
  if (wg_ispair(db,op)) {
    // should not happen
    return show_clausify_warning(g,"nonatomic head detected in a skolemize phase");
  }
  if (!wg_islogconnective(db,op) || wg_islogneg(db,op)) {
    // simple nonlogical term or a negated atom
    // destructively replace
    wr_clausify_replace_vars(g,mpool,vars,frm);
    return frm;
  }
  if (wg_islogall(db,op)) {
    arg2=wg_first(db,wg_rest(db,frm));
    arg3=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    newvars=wr_clausify_append_vars(g,mpool,vars,arg2,1,varnr);
#ifdef DEBUG
    printf("newvars for forall became \n");  
    wg_mpool_print(db,newvars); 
    printf("\n");
#endif     
    res=wr_clausify_skolemize(g,mpool,arg3,newvars,varnr);
    return res;
  } else if (wg_islogexists(db,op)) {
    arg2=wg_first(db,wg_rest(db,frm));
    arg3=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    newvars=wr_clausify_append_vars(g,mpool,vars,arg2,0,varnr);
#ifdef DEBUG
    printf("newvars for exists became \n");  
    wg_mpool_print(db,newvars); 
    printf("\n");
#endif    
    res=wr_clausify_skolemize(g,mpool,arg3,newvars,varnr);
    return res;
  } else {
    // conventional logical term: here we assume two args
    if (len!=3) return show_clausify_warning(g,"non-not logical op should have two arguments");
    arg2=wg_first(db,wg_rest(db,frm));
    arg3=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    res2=wr_clausify_skolemize(g,mpool,arg2,vars,varnr);
    res3=wr_clausify_skolemize(g,mpool,arg3,vars,varnr);
    res=wg_mklist3(db,mpool,op,res2,res3);
    if (!res || !res2 || !res3) return show_clausify_warning(g,"clausification of subformula failed");
    return res;
  }
}  

void* wr_clausify_append_vars
        (glb* g, void* mpool, void* assoc, void* varlist, int allflag, int *varnr) {
  void* db=g->db;        
  void *var, *val, *pair, *apart;
  void *fun, *term, *newassoc;
  int type;
  char buf[20]; // new fun name / var value buffer

#ifdef DEBUG
  printf("\nwr_clausify_append_vars starting on\n");  
  printf("assoc \n");
  wg_mpool_print(db,assoc); 
  printf("\nvarlist \n");
  wg_mpool_print(db,varlist); 
  printf("\n allflag %d varnr %d \n",allflag,*varnr);
#endif    
  if (!varlist) return assoc;
  newassoc=assoc;
  for(; varlist!=NULL; varlist=wg_rest(db,varlist)) {
    var=wg_first(db,varlist);
    if (!wg_isatom(db,var)) return show_clausify_warning(g,"nonatomic var found");
    type=wg_atomtype(db,var);
    if (type!=WG_URITYPE && type!=WG_VARTYPE) 
      return show_clausify_warning(g,"abnormal var found 1");    
    if (wg_atomstr2(db,var)!=NULL) 
      return show_clausify_warning(g,"abnormal var found 2");
    if (allflag) {
      // universal quantifier: 
      // pick a fresh var name
      (*varnr)++;
      snprintf(buf,19,"%s%d",NEWVAR_PREFIX,*varnr);      
      val=wg_mkatom(db,mpool,WG_VARTYPE,buf,NULL);      
      pair=wg_mkpair(db,mpool,var,val);
      newassoc=wg_mkpair(db,mpool,pair,newassoc);      
    } else {
      // existential quantifier:
      // pick a fresh skolem name and create a skolem fun
      (dbmemsegh(db)->parse_skolem_nr)++;      
      snprintf(buf,19,"%s%d",g->parse_skolem_prefix,dbmemsegh(db)->parse_skolem_nr);      
      fun=wg_mkatom(db,mpool,WG_URITYPE,buf,NULL);
      term=NULL;
      // find universal vars in outer scope
      for(apart=assoc; apart!=NULL; apart=wg_rest(db,apart)) {
        pair=wg_first(db,apart);
        if (wg_atomtype(db,wg_rest(db,pair))==WG_VARTYPE) {
          // universal quantifier found
          term=wg_mkpair(db,mpool,wg_rest(db,pair),term); // append univ var to skolem term
        }
      }
      if (!term) val=fun;
      else val=wg_mkpair(db,mpool,fun,term);
      pair=wg_mkpair(db,mpool,var,val);
      newassoc=wg_mkpair(db,mpool,pair,newassoc);
    }
  }
  return newassoc;
}

void wr_clausify_replace_vars(glb* g, void* mpool, void* assoc, void* term) {
  void* db=g->db;
  void *el, *part, *apart, *ael, *avar;
  int type;

  //printf("wr_clausify_replace_vars called with\n");  
  //wg_mpool_print(db,assoc);   
  //printf("\n");
  //wg_mpool_print(db,term);   
  //printf("\n");
  if (!assoc) return;
  if (!term) return;
  if (wg_isatom(db,term)) {
    // simple atom, should not happen
    show_clausify_warning(g,"wr_clausify_replace_vars called on atom");
    return;   
  }  
  for(part=term; part!=NULL; part=wg_rest(db,part)) {
    el=wg_first(db,part);    
    if (!wg_isatom(db,el)) {
      // not an atom: pair
      wr_clausify_replace_vars(g,mpool,assoc,el);
    } else {
      // here is atom
      type=wg_atomtype(db,el);
      if (type!=WG_URITYPE && type!=WG_VARTYPE) continue;
      if (wg_atomstr2(db,el)!=NULL) continue;
      for(apart=assoc; apart!=NULL; apart=wg_rest(db,apart)) {
        ael=wg_first(db,apart);
        avar=wg_first(db,ael);
        if (wg_atomtype(db,avar)==type &&
            !strcmp(wg_atomstr1(db,avar),wg_atomstr1(db,el)) ) {
          // var found in assoc, replace
          if (wr_cnf_undo_on) cnf_undo_log(part,el);
          wg_replacepair_first(db,part,wg_rest(db,ael));
          break;
        }            
      }
    }
  }
}  



/* 
  Convert formula to CNF (clause normal form) assuming
  formula has negation pushed to literals and contains
  otherwise only operators & and V.
  Essentially, each V is pushed inside so that all 
  V arguments are literals.
  Also, all & arguments in the result are either literals
  or disjunctions (V) of literals (i.e. nested &-s are
  flattened).
  Conversion uses only distribution laws: no new variables
  are introduced, tautologies are not removed nor any 
  other optimizations attempted.  

(v a (v b c)) kept as is
(& a (v b c) d) kept as is
(v (& a b) c) -> (& (v a c) (v b c))
(v (& a b) (& c d)) -> (& (v a c) (v a d) (v b c) (v b d))
(v (& a (& b d)) c) -> (& (v a c) (v (& b d) c)) -> 
    (& (v a c)  (& (v b c) (v d c)))
*/

void* wr_clausify_distribute(glb* g, void* mpool, void* frm, void **defs, int indef) {
  void* db=g->db;
  void *res, *op, *logand, *logor;
  void *arg1, *arg2, *arg3, *arg4;
  void *res1, *res2, *res3, *res4, *res5, *res6, *res7, *res8; 
  void *def1=NULL, *def2=NULL;
  int len, and1flag, and2flag, hardcount;

#ifdef DEBUG
  printf("wr_clausify_distribute called on frm\n");  
  wg_mpool_print(db,frm); 
  printf("\n");
#endif
  if (g->parse_errflag) return NULL;
  if (wg_isatom(db,frm)) {
    // simple atom
    return frm;  
  }  
  op=wg_first(db,frm);
  len=wg_list_len(db,frm);
  if (wg_ispair(db,op) && len<2) {
    // pointless parenthesis around formula: lift up
    return wr_clausify_distribute(g,mpool,op,defs,indef);
  }
  if (wg_ispair(db,op)) {
    // should not happen
    return show_clausify_warning(g,"nonatomic head detected in a distr phase");
  }
  if (!wg_islogconnective(db,op)) {
    // simple nonlogical term
    return frm;
  }
  if (wg_islogneg(db,op)) {
    // negation, we assume at the atom 
    return frm;
  }
  if (len!=3) 
    return show_clausify_warning(g,"wrong subformula length in a distr phase: %d",len);
  if (wg_islogand(db,op)) {
    // this should stay at the top level
    res1=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,frm)),defs,indef);
    if (!res1) return show_clausify_warning(g,"memory pool full in simple distribution");
    res2=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,wg_rest(db,frm))),defs,indef);
    if (!res2) return show_clausify_warning(g,"memory pool full in simple distribution");
    res=wg_mklist3(db,mpool,op,res1,res2);
    if (!res1 || !res2 || !res) return show_clausify_warning(g,"memory pool full in simple distribution");
    return res;
  }
  if (wg_islogor(db,op)) {
    //printf("wr_clausify_distribute  logor case on frm\n");  
    //wg_mpool_print(db,frm); 
    //printf("\n");
    and1flag=0;
    and2flag=0;
    // this should be distributed lower if & is found below
    res1=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,frm)),defs,indef);
    if (!res1) return show_clausify_warning(g,"memory pool full in simple distribution");
    res2=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,wg_rest(db,frm))),defs,indef);    
    /* 
    printf("wr_clausify_distribute subres res1\n");  
    wg_mpool_print(db,res1); 
    printf("\n");
    printf("wr_clausify_distribute subres res2\n");  
    wg_mpool_print(db,res2); 
    printf("\n");
    */
    if (!res1 || !res2) return show_clausify_warning(g,"memory pool full in simple distribution");
    // here res1 and res2 may contain & only at top layers
    if (wg_ispair(db,res1) && wg_islogand(db,wg_first(db,res1))) {
      // res1 top level is &, must distribute
      and1flag=1;      
    }
    if (wg_ispair(db,res2) && wg_islogand(db,wg_first(db,res2))) {
      // res2 top level is &, must distribute
      and2flag=1;
    }
    logand=wg_makelogand(db,mpool);
    logor=op;
    if (!and1flag && !and2flag) {
      // none of res1 and res2 is an &-clause, no distribution needed
      res=wg_mklist3(db,mpool,logor,res1,res2);
      if (!res) return show_clausify_warning(g,"memory pool full in simple distribution");
    } else if ((and1flag && !and2flag) || (!and1flag && and2flag)) {
      // res1 is an & clause, res2 is not or vice versa
      // (v (& a b) c) -> (& (v a c) (v b c))
      if (and1flag && !and2flag) {
        // create def or distribute?
        //def1=wr_clausify_makedef(g,mpool,res1,defs);
        // parts 
        arg1=wg_nth(db,res1,1); // arg1 is an &-clause (& a b)     
        arg2=wg_nth(db,res1,2);    
        arg3=res2;              // arg3 is not an &-clause c 
      } else {
        //  create def or distribute?
        //def1=wr_clausify_makedef(g,mpool,res2,defs);
        // parts
        arg1=wg_nth(db,res2,2); // arg1 is an &-clause (& a b)     
        arg2=wg_nth(db,res2,1); 
        arg3=res1;              // arg3 is not an &-clause c 
      }      
      // new part with def created
      if (def1!=NULL) res=def1;      
      else {
        // old part
        res3=wg_mklist3(db,mpool,logor,arg1,arg3);  // (v a c)
        if (!res3) return show_clausify_warning(g,"memory pool full");
        res4=wg_mklist3(db,mpool,logor,arg2,arg3);  // (v b c)
        if (!res3 || !res4) return show_clausify_warning(g,"memory pool full");
        // normalize newly created res5 and res6
        res3=wr_clausify_distribute(g,mpool,res3,defs,indef);
        if (!res3) return show_clausify_warning(g,"memory pool full");
        res4=wr_clausify_distribute(g,mpool,res4,defs,indef);
        // build a final result
        res=wg_mklist3(db,mpool,logand,res3,res4); // (& (v a c) (v b c))
        if (!res3 || !res4 || !res) {
          return show_clausify_warning(g,"memory pool full");
        }       
      }  
    } else {
      // both res1 and res2 are &-clauses
      //(v (& a b) (& c d)) -> (& (v a c) (v a d) (v b c) (v b d))
      //(v (& a b) (& c d)) -> (& (v a c) (& (v a d) (& (v b c) (v b d))))
      // parts
      arg1=wg_nth(db,res1,1); // a      
      arg2=wg_nth(db,res1,2); // b      
      arg3=wg_nth(db,res2,1); // c      
      arg4=wg_nth(db,res2,2); // d
      // create defs
      hardcount=0;
      //printf("\nCP0\n");
      
      if ((g->parse_newpred_strat) && !indef) {
        hardcount+=wr_clausify_dist_complexity(g,arg1,0);
        hardcount+=wr_clausify_dist_complexity(g,arg2,0);
        hardcount+=wr_clausify_dist_complexity(g,arg3,0);
        hardcount+=wr_clausify_dist_complexity(g,arg4,0);
      }
      
      //printf("\nCP4\n");
      //printf("\nwr_clausify_distribute case hardcount %d on frm\n", hardcount);  
      //wg_mpool_print(db,frm); 
      //printf("\n");

      if ((g->parse_newpred_strat) && 
          //(hardcount>=MAKEDEF_COMPLEXITY_THRESHOLD) ) {
          (indef ||  (hardcount>=MAKEDEF_COMPLEXITY_THRESHOLD)) ) {
          //!indef && (hardcount>=MAKEDEF_COMPLEXITY_THRESHOLD)) {
        // introduce new pred as definition
        //printf("\nhardcount %d\n",hardcount);
        def1=wr_clausify_makedef(g,mpool,res1,defs);
        if (!def1) return show_clausify_warning(g,"memory pool full while making a new def");
        def2=wr_clausify_makedef(g,mpool,res2,defs);
        if (!def1 || !def2) {
          return show_clausify_warning(g,"could not create a def pair in a distr phase");
        } 
        res=wg_mklist3(db,mpool,logor,def1,def2);
        if (!res) return show_clausify_warning(g,"memory pool full in a distr phase");
      } else {        
        // build new v clauses
        res3=wg_mklist3(db,mpool,logor,arg1,arg3);  // (v a c)
        if (!res3) return show_clausify_warning(g,"memory pool full in a distr phase");
        res4=wg_mklist3(db,mpool,logor,arg1,arg4);  // (v a d)
        if (!res4) return show_clausify_warning(g,"memory pool full in a distr phase");
        res5=wg_mklist3(db,mpool,logor,arg2,arg3);  // (v b c)
        if (!res5) return show_clausify_warning(g,"memory pool full in a distr phase");
        res6=wg_mklist3(db,mpool,logor,arg2,arg4);  // (v b d)
        if (!res6) return show_clausify_warning(g,"memory pool full in a distr phase");
        // normalize new v clauses
        res3=wr_clausify_distribute(g,mpool,res3,defs,indef);
        if (!res3) return show_clausify_warning(g,"memory pool full in a distr phase");
        res4=wr_clausify_distribute(g,mpool,res4,defs,indef);
        if (!res4) return show_clausify_warning(g,"memory pool full in a distr phase");
        res5=wr_clausify_distribute(g,mpool,res5,defs,indef);
        if (!res5) return show_clausify_warning(g,"memory pool full in a distr phase");
        res6=wr_clausify_distribute(g,mpool,res6,defs,indef);
        if (!res6) return show_clausify_warning(g,"memory pool full in a distr phase");
        // build a final result
        // (& (v a c) (& (v a d) (& (v b c) (v b d))))
        res7=wg_mklist3(db,mpool,logand,res5,res6);
        if (!res7) return show_clausify_warning(g,"memory pool full in a distr phase");
        res8=wg_mklist3(db,mpool,logand,res4,res7);
        res=wg_mklist3(db,mpool,logand,res3,res8);
        if (!res3 || !res4 || !res5 || !res6 || !res7 || !res8 || !res) {
          return show_clausify_warning(g,"memory pool full in a distr phase");
        }      
      }  
    }  
#ifdef DEBUG
    printf("wr_clausify_distribute returns\n");  
    wg_mpool_print(db,res); 
    printf("\n");
#endif
    return res;
  } else {
    // should not happen
    return show_clausify_warning(g,"unexpected formula structure at a distr phase");
  }
  // should not happen
  return show_clausify_warning(g,"unexpected error at a distr phase");
}  

int wr_clausify_isliteral(glb* g, void* frm) {
  void* db=g->db;
  void *op;
  if (frm==NULL) return 1;
  if (wg_isatom(db,frm)) return 1;
  op=wg_first(db,frm);
  if (!wg_islogconnective(db,op)) return 1;
  if (wg_islogneg(db,op)) return 1;
  return 0;
}

int wr_clausify_dist_complexity(glb* g, void* term, int reverses) {
  void* db=g->db;
  void *op;
  int len,tmp1,tmp2;

  //printf("wr_clausify_dist_complexity on term\n");  
  //wg_mpool_print(db,term); 
  //printf("\n");

  if (!term) return 0;  
  if (wg_isatom(db,term)) return 0;

  //printf("\nCP0\n");

  op=wg_first(db,term);
  len=wg_list_len(db,term);
  if (wg_ispair(db,op) && len<2) {
    // pointless parenthesis around formula: lift up
    return wr_clausify_dist_complexity(g,op,reverses);
  }
  if (wg_ispair(db,op)) {
    // should not happen
    return 0;
  }
  if (!wg_islogconnective(db,op)) {
    // simple nonlogical term
    return 0;
  }
  if (wg_islogneg(db,op)) {
    // negation, we assume at the atom 
    return 0;
  }
  if (len!=3) {
    return 0;
  }  
  //printf("\nCP1\n");
  if (wg_islogand(db,op)) { 
    tmp1=wr_clausify_dist_complexity(g,wg_first(db,wg_rest(db,term)),reverses);
    tmp2=wr_clausify_dist_complexity(g,wg_first(db,wg_rest(db,wg_rest(db,term))),reverses);
    //printf("\n res %d\n",1+tmp1+tmp2);
    return 1+tmp1+tmp2;    
  }
  if (wg_islogor(db,op)) {
    tmp1=wr_clausify_dist_complexity(g,wg_first(db,wg_rest(db,term)),reverses);
    tmp2=wr_clausify_dist_complexity(g,wg_first(db,wg_rest(db,wg_rest(db,term))),reverses);
    //printf("\n res %d\n",1+tmp1+tmp2);
    return 1+tmp1+tmp2;    
  }
  //printf("\n should not happen res\n");
  return 0;
}

void* wr_clausify_makedef(glb* g, void* mpool, void* frm, void **defs) {
  void* db=g->db;
  void *def, *negdef, *negfrm, *res1, *res2; //, *res2d;
  void *logand, *logor; //, *logneg;
  int count,i,check;  
  void *fun, *term, *deflst, *tmp;
  char buf[20]; // new fun name / var value buffer
  gptr vars[VARCOLLECT_SIZE]; // collected vars

#ifdef DEBUG
  printf("wr_clausify_makedef called on frm\n");  
  wg_mpool_print(db,frm); 
  printf("\n");
#endif
  if (g->parse_errflag) return NULL;
  logand=wg_makelogand(db,mpool);
  logor=wg_makelogor(db,mpool);
  if (!logand || !logor) {
    return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  }
  // make new def atom
  (dbmemsegh(db)->parse_newpred_nr)++;
  snprintf(buf,19,"%s%d",g->parse_newpred_prefix,dbmemsegh(db)->parse_newpred_nr);   
  fun=wg_mkatom(db,mpool,WG_URITYPE,buf,NULL);
  if (!fun) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  term=NULL;
  // build term as as a list of vars
  count=0;
  check=wr_clausify_collect_vars(g,frm,vars,&count,VARCOLLECT_SIZE-1); 
  if (check<0) return show_clausify_warning(g,"could not create full varlist in wr_clausify_makedef");
  term=NULL;
  for(i=0;i<count;i++) {
    term=wg_mkpair(db,mpool,(void*)(vars[i]),term);
    if (!term) return show_clausify_warning(g,"could not create extend vars wr_clausify_makedef");
  }
  if (!term) def=fun;
  else def=wg_mkpair(db,mpool,fun,term);
  if (!def) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  if (cnf_def_skname) {
    // the proof print: the definition as the closed equivalence of its atom and the part
    void *eq=wg_mklist3(db,mpool,wg_makelogeqv(db,mpool),wr_clausify_copy(g,mpool,def),wr_clausify_copy(g,mpool,frm));
    if (eq && term) eq=wg_mklist3(db,mpool,wg_makelogall(db,mpool),wr_clausify_copy(g,mpool,term),eq);
    if (eq) cnf_store_definition(g,mpool,cnf_def_skname,cnf_def_role,fun,eq);
  }
  negdef=wr_clausify_negpush(g,mpool,def,0);
  if (!negdef) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  // res1: -def | (andarg1 & andarg2)
  res1=wg_mklist3(db,mpool,logor,negdef,frm); 
  if (!res1) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");

  res1=wr_clausify_distribute(g,mpool,res1,defs,1);

  if (!res1) return show_clausify_warning(g,"could not subdist 1 in wr_clausify_makedef");
  if (wr_cnf_def_onedir) {
    // the switch cnf_def_onedir: the definition atom stands only in positive
    // places (the distribution runs after the negation push), so ~def | part is
    // enough (Plaisted and Greenbaum); def | ~part and its nested definitions
    // are left out. The stored equivalence of the proof print stays: the
    // clauses follow from it.
    deflst=res1;
  } else {
  
  // res2: def | -andarg1 | -andarg2
  negfrm=wr_clausify_negpush(g,mpool,frm,0);
  if (!negfrm) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  /* 
  res2d=wr_clausify_distribute(g,mpool,negfrm,NULL,1);
  if (!res2d) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  // res2: def | -andarg1 | -andarg2
  res2=wg_mklist3(db,mpool,logor,def,res2d);
  res2=wr_clausify_distribute(g,mpool,res2,defs,1);
  */
   
  // negfrm: neg pushed inside for:  -(andarg1 & andarg2)
  if (!negfrm) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  // res2: def | -andarg1 | -andarg2
  res2=wg_mklist3(db,mpool,logor,def,negfrm);
  // res2: def | (neg pushed inside for:  -(andarg1 & andarg2))
  if (!res2) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  /* 
  printf("\nstarting to distr in makedef for\n");
  wg_mpool_print(db,res2); 
  printf("\n");
  */
  res2=wr_clausify_distribute(g,mpool,res2,defs,1);
  /* 
  printf("\nended distr in makedef for\n");
  wg_mpool_print(db,res2); 
  printf("\n");
  */
  if (!res2) return show_clausify_warning(g,"could not subdist 2 in wr_clausify_makedef");
  deflst=wg_mklist3(db,mpool,logand,res1,res2);
  }

  //deflst=res1;
  if (!deflst) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
  if (*defs==NULL) {
    *defs=deflst;
  } else {
    tmp=wg_mklist3(db,mpool,logand,*defs,deflst);
    if (!tmp) return show_clausify_warning(g,"could not create elem wr_clausify_makedef");
    *defs=tmp;
  }
#ifdef DEBUG
  printf("wr_clausify_makedef creates\n");  
  wg_mpool_print(db,res1); 
  printf("\n");
  wg_mpool_print(db,res2); 
  printf("\n");
  printf("and defs\n");  
  wg_mpool_print(db,*defs); 
  printf("and returns\n");  
  wg_mpool_print(db,def); 
  printf("\n\n");
#endif
  return def;
}

int wr_clausify_collect_vars(glb* g, void* term, gptr* vars, int *count, int max) {
  void* db=g->db;
  void *part, *el;
  int type,i, check;  
#ifdef DEBUG
  printf("\n wr_clausify_collect_vars called with count %d on term\n",*count);  
  wg_mpool_print(db,term); 
  printf("\n");
#endif
  if (!term) return 1;  
  if (wg_isatom(db,term)) {
    type=wg_atomtype(db,term);
    if (type!=WG_VARTYPE) return 1;
    // do we have this var already?
    for(i=0;i<*count;i++) {
      if ((void*)(vars[i])==term) return 1;
    }
    // new var: add
    if (*count>=max) {
      show_clausify_warning(g,"too many vars found by wr_clausify_makedef");
      return -1;
    }
#ifdef DEBUG
    printf("\n wr_clausify_collect_vars count %d found var\n",*count);  
    wg_mpool_print(db,term); 
    printf("\n");
#endif
    vars[*count]=term;    
    (*count)++;
    return 1;
  }
  for(part=term; part!=NULL; part=wg_rest(db,part)) {
    el=wg_first(db,part); 
    check=wr_clausify_collect_vars(g,el,vars,count,max);
    if (check<0) return -1;  
  }  
  return 1;   
}  

/*
void* orig_wr_clausify_distribute(glb* g, void* mpool, void* frm, void* defs) {
  void* db=g->db;
  void *res, *op, *logand, *logor;
  void *arg1, *arg2, *arg3, *arg4;
  void *res1, *res2, *res3, *res4, *res5, *res6, *res7, *res8; 
  int len, and1flag, and2flag;

  printf("wr_clausify_distribute called on frm\n");  
  wg_mpool_print(db,frm); 
  printf("\n");

  if (wg_isatom(db,frm)) {
    // simple atom
    return frm;  
  }  
  op=wg_first(db,frm);
  len=wg_list_len(db,frm);
  if (wg_ispair(db,op) && len<2) {
    // pointless parenthesis around formula: lift up
    return wr_clausify_distribute(g,mpool,op,defs);
  }
  if (wg_ispair(db,op)) {
    // should not happen
    return show_clausify_warning(g,"nonatomic head detected in a distr phase");
  }
  if (!wg_islogconnective(db,op)) {
    // simple nonlogical term
    return frm;
  }
  if (wg_islogneg(db,op)) {
    // negation, we assume at the atom 
    return frm;
  }
  if (len!=3) 
    return show_clausify_warning(g,"wrong subformula length in a distr phase: %d",len);
  if (wg_islogand(db,op)) {
    // this should stay at the top level
    res1=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,frm)),defs);
    res2=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,wg_rest(db,frm))),defs);
    res=wg_mklist3(db,mpool,op,res1,res2);
    if (!res1 || !res2 || !res) return show_clausify_warning(g,"memory pool full");
    return res;
  }
  if (wg_islogor(db,op)) {
    and1flag=0;
    and2flag=0;
    // this should be distributed lower if & is found below
    res1=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,frm)),defs);
    res2=wr_clausify_distribute(g,mpool,wg_first(db,wg_rest(db,wg_rest(db,frm))),defs);
    if (!res1 || !res2) return show_clausify_warning(g,"memory pool full");
    // here res1 and res2 may contain & only at top layers
    if (wg_ispair(db,res1) && wg_islogand(db,wg_first(db,res1))) {
      // res1 top level is &, must distribute
      and1flag=1;      
    }
    if (wg_ispair(db,res2) && wg_islogand(db,wg_first(db,res2))) {
      // res2 top level is &, must distribute
      and2flag=1;
    }
    logand=wg_makelogand(db,mpool);
    logor=op;
    if (!and1flag && !and2flag) {
      // none of res1 and res2 is an &-clause, no distribution needed
      res=wg_mklist3(db,mpool,logor,res1,res2);
      if (!res) return show_clausify_warning(g,"memory pool full");
    } else if ((and1flag && !and2flag) || (!and1flag && and2flag)) {
      // res1 is an & clause, res2 is not or vice versa
      // (v (& a b) c) -> (& (v a c) (v b c))
      if (and1flag && !and2flag) {
        arg1=wg_nth(db,res1,1); // arg1 is an &-clause (& a b)     
        arg2=wg_nth(db,res1,2);    
        arg3=res2;              // arg3 is not an &-clause c 
      } else {
        arg1=wg_nth(db,res2,2); // arg1 is an &-clause (& a b)     
        arg2=wg_nth(db,res2,1); 
        arg3=res1;              // arg3 is not an &-clause c 
      }
      res3=wg_mklist3(db,mpool,logor,arg1,arg3);  // (v a c)
      res4=wg_mklist3(db,mpool,logor,arg2,arg3);  // (v b c)
      if (!res3 || !res4) return show_clausify_warning(g,"memory pool full");
      // normalize newly created res5 and res6
      res3=wr_clausify_distribute(g,mpool,res3,defs);
      res4=wr_clausify_distribute(g,mpool,res4,defs);
      // build a final result
      res=wg_mklist3(db,mpool,logand,res3,res4); // (& (v a c) (v b c))
      if (!res3 || !res4 || !res) {
        return show_clausify_warning(g,"memory pool full");
      }       
    } else {
      // both res1 and res2 are &-clauses
      //(v (& a b) (& c d)) -> (& (v a c) (v a d) (v b c) (v b d))
      //(v (& a b) (& c d)) -> (& (v a c) (& (v a d) (& (v b c) (v b d))))
      arg1=wg_nth(db,res1,1); // a      
      arg2=wg_nth(db,res1,2); // b      
      arg3=wg_nth(db,res2,1); // c      
      arg4=wg_nth(db,res2,2); // d
      // build new v clauses
      res3=wg_mklist3(db,mpool,logor,arg1,arg3);  // (v a c)
      res4=wg_mklist3(db,mpool,logor,arg1,arg4);  // (v a d)
      res5=wg_mklist3(db,mpool,logor,arg2,arg3);  // (v b c)
      res6=wg_mklist3(db,mpool,logor,arg2,arg4);  // (v b d)
      // normalize new v clauses
      res3=wr_clausify_distribute(g,mpool,res3,defs);
      res4=wr_clausify_distribute(g,mpool,res4,defs);
      res5=wr_clausify_distribute(g,mpool,res5,defs);
      res6=wr_clausify_distribute(g,mpool,res6,defs);
      // build a final result
      // (& (v a c) (& (v a d) (& (v b c) (v b d))))
      res7=wg_mklist3(db,mpool,logand,res5,res6);
      res8=wg_mklist3(db,mpool,logand,res4,res7);
      res=wg_mklist3(db,mpool,logand,res3,res8);
      if (!res3 || !res4 || !res5 || !res6 || !res7 || !res8 || !res) {
        return show_clausify_warning(g,"memory pool full in a distr phase");
      }      
    }  

    printf("wr_clausify_distribute returns\n");  
    wg_mpool_print(db,res); 
    printf("\n");

    return res;
  } else {
    // should not happen
    return show_clausify_warning(g,"unexpected formula structure at a distr phase");
  }
  // should not happen
  return show_clausify_warning(g,"unexpected error at a distr phase");
}  

*/

/*
  
  (& a b) ->       ( (a)
                     (b))
  (& p(1) r(2)) -> ( ((p 1))
                     ((r 2)) )
  (v p(1) r(2)) -> ( ((p 1)(r 2)) )

  (v p(1) (v r(2) s(3))) -> ( ((p 1)(r 2)(s 3)) )

  (& k(e)  (v p(1) r(2))  ->  ( ((k e))
                                ((p 1)(r 2)) )                   
   
*/

void* wr_flatten_logclause(glb* g,void* mpool, void* cl) {
  void* db=g->db;
  void *op, *arg1, *arg2;
  void *res1, *res2, *res;

  //printf("\nwr_flatten_logclause starts with:\n");
  //wg_mpool_print(db,cl); 
  //printf("\n");

  if (!cl) return NULL;
  if (!wg_ispair(db,cl)) {

    //printf("\n in wr_flatten_logclause !wg_ispair(db,cl):\n");
    //wg_mpool_print(db,cl); 
    //printf("\n");

    res1=wr_flatten_logclause_or(g,mpool,cl);
    res=wg_mklist1(db,mpool,res1);
   
    //printf("\n in wr_flatten_logclause !wg_ispair(db,cl) gave res:\n");
    //wg_mpool_print(db,res); 
    //printf("\n");

    if (!res1 || !res) 
      return show_clausify_warning(g,"memory pool full in a flatten phase");
    return res;  
  }    
  op=wg_first(db,cl);
  if (wg_ispair(db,op) && !wg_rest(db,cl)) {
    res=wr_flatten_logclause(g,mpool,op);
  } else if (wg_islogor(db,op)) {
    res1=wr_flatten_logclause_or(g,mpool,cl);
    res=wg_mklist1(db,mpool,res1);   
    if (!res1) 
      return show_clausify_warning(g,"memory pool full in a flatten phase");
  } else if (wg_islogand(db,op)) {
    arg1=wg_first(db,wg_rest(db,cl));
    arg2=wg_first(db,wg_rest(db,wg_rest(db,cl)));
    res1=wr_flatten_logclause(g,mpool,arg1);
    res2=wr_flatten_logclause(g,mpool,arg2);
    res=wg_appendlist(db,mpool,res1,res2);
    if (!res1 || !res2 || !res) 
     return show_clausify_warning(g,"memory pool full in a flatten phase");
  } else {
    res1=wr_flatten_logclause_or(g,mpool,cl);
    res=wg_mklist1(db,mpool,res1);
    if (!res1) 
      return show_clausify_warning(g,"memory pool full in a flatten phase");
  }   
  if (!res) 
     return show_clausify_warning(g,"memory pool full in a flatten phase");

  //printf("\n in wr_flatten_logclause gave res:\n");
  //wg_mpool_print(db,res); 
  //printf("\n");

  return res;
}


/*
  
  1  -> (1)

  (p 1) -> ((p 1))

  (v (p 1) (r 2)) ->  ((p 1)(r 2)) 

  (v (p 1) (v (r 2) (s 3))) ->  ((p 1)(r 2)(s 3)) 
 
  

*/
void* wr_flatten_logclause_or(glb* g,void* mpool, void* cl) {
  void* db=g->db;
  void *op, *arg1, *arg2;
  void *res1, *res2, *res;
  int truth1, truth2;

#ifdef DEBUG
  printf("\n in wr_flatten_logclause_or cl:\n");
  wg_mpool_print(db,cl); 
  printf("\n");
#endif

  if (!cl) return NULL;
  if (!wg_ispair(db,cl)) {
    res=wg_mklist1(db,mpool,cl);
    if (!res) return show_clausify_warning(g,"memory pool full in a flatten phase");
    return res;
  }  
  op=wg_first(db,cl);
  if (wg_ispair(db,op) && !wg_rest(db,cl)) {
    /*
    truth1=wr_is_logtruth(g,op);
    if (!truth1) {
      res=wr_flatten_logclause_or(g,mpool,op);
    } else if (truth1==1) {      
      show_clausify_warning(g,"const true clause found in flatten phase");
      return NULL;
    } else if (truth1==-1) {
      show_clausify_warning(g,"const false clause found in flatten phase");
      return NULL;
    }
    */
    res=wr_flatten_logclause_or(g,mpool,op);
  } else if (wg_islogor(db,op)) {
    arg1=wg_first(db,wg_rest(db,cl));
    arg2=wg_first(db,wg_rest(db,wg_rest(db,cl)));
  
    truth1=wr_is_logtruth(g,arg1);
    truth2=wr_is_logtruth(g,arg2);

    if (!truth1 && !truth2) {
      res1=wr_flatten_logclause_or(g,mpool,arg1);
      res2=wr_flatten_logclause_or(g,mpool,arg2);
      if (wg_islogtrue(db,res1)) return res1;
      if (wg_islogtrue(db,res2)) return res2;
      res=wg_appendlist(db,mpool,res1,res2);
      if (!res1 || !res2 || !res) 
      return show_clausify_warning(g,"memory pool full in a flatten phase");
    } else if (truth1==1 || truth2==1) {
      //show_clausify_warning(g,"const true clause found in flatten phase");
      return wg_makelogtrue(db,mpool);
    } else if (truth1==-1) {
      res=wr_flatten_logclause_or(g,mpool,arg2);
    } else if (truth2==-1) {
       res=wr_flatten_logclause_or(g,mpool,arg1);
    } else {
      return show_clausify_warning(g,"error case in flatten phase");
    }
    /*
    res1=wr_flatten_logclause_or(g,mpool,arg1);
    res2=wr_flatten_logclause_or(g,mpool,arg2);
    res=wg_appendlist(db,mpool,res1,res2);
    if (!res1 || !res2 || !res) 
     return show_clausify_warning(g,"memory pool full in a flatten phase");
    */ 
  } else {
    res=wg_mklist1(db,mpool,cl);
  }
  if (!res) 
     return show_clausify_warning(g,"memory pool full in a flatten phase");
  return res;
}

// returns 0 if not known truth value, 1 if true, -1 if false

int wr_is_logtruth(glb* g, void* cl) {
  void* db=g->db;
  void *op, *rest, *arg;
  int sign=1,tmp,res;

#ifdef DEBUG
  printf("\n in wr_is_logtruth cl:\n");
  wg_mpool_print(db,cl); 
  printf("\n");
#endif

  if (wg_ispair(db,cl)) {
    op=wg_first(db,cl);
    if (wg_islogneg(db,op)) {
      sign=-1;
      rest=wg_rest(db,cl);
      if (!rest) return 0;
      arg=wg_first(db,rest);
    } else {
      return 0;
    }
  } else {
    arg=cl;
  }  
  tmp=wr_is_logconst(g,arg);
  if (!tmp) {
    res=0;
  } else if (tmp==sign) {
    res=1;
  } else res=-1;

#ifdef DEBUG
  printf("\n wr_is_logtruth returns %d:\n",res);
#endif
  return res;
}

// returns 0 if not a logconst, 1 if true, -1 if false

int wr_is_logconst(glb* g, void* arg) {
  void* db=g->db;
  //void *op, *rest;

#ifdef DEBUG
  printf("\n in wr_is_logconst cl:\n");
  wg_mpool_print(db,arg); 
  printf("\n");
#endif  
  /*
  if (!wg_ispair(db,cl)) return 0;
  op=wg_first(db,cl);
  if (!wg_isatom(db,op)) return 0;
  if (strcmp(wg_atomstr1(db,op),"$p")) return 0;
  rest=wg_rest(db,cl);
  if (!rest) return 0;
  arg=wg_first(db,rest);
  */
  if (!wg_isatom(db,arg)) return 0;
  if (wg_atomtype(db,arg)!=WG_URITYPE) return 0;
  if (!strcmp(wg_atomstr1(db,arg),"$true")) return 1;
  if (!strcmp(wg_atomstr1(db,arg),"$false")) return -1;
  return 0;    
}

/* ------------ errors ---------------- */

/*
void* show_clausify_error(glb* g, char* format, ...) {
  int tmp1,tmp2;
  va_list args;
  va_start (args, format);
#ifdef PRINTERR   
  //printf("*** Clausify error: ");
  //vprintf (format, args);
#endif  
  if (g->parse_errflag) return NULL;
  (g->parse_errflag)=1;  
  if (g->parse_errmsg) return NULL;
  (g->parse_errmsg)=wr_malloc(g,1000);
  if (!(g->parse_errmsg)) return NULL;
  tmp1=snprintf((g->parse_errmsg),50,"{\"error\": \"clausification hard error: ");
  tmp2=vsnprintf((g->parse_errmsg)+tmp1,800,format,args);
  snprintf((g->parse_errmsg)+tmp1+tmp2,50,"\"}");
  va_end (args);
  wr_free(g,malloc);
  return NULL;
}
*/

void* show_clausify_warning(glb* g, char* format, ...) {
  int tmp1,tmp2;
  va_list args;
  va_start (args, format);
#ifdef PRINTERR  
  //printf("*** Clausify warning: ");
  //vprintf (format, args);
#endif    
  if (g->parse_errflag) return NULL;
  (g->parse_errflag)=1;  
  if (g->parse_errmsg) return NULL;
  (g->parse_errmsg)=wr_malloc(g,1000);
  if (!(g->parse_errmsg)) return NULL;
  {
    /* the message as an escaped json string */
    char plain[800];
    vsnprintf(plain,sizeof(plain),format,args);
    tmp1=snprintf((g->parse_errmsg),50,"{\"error\": \"clausification error: ");
    tmp2=wg_json_escape((g->parse_errmsg)+tmp1,1000-tmp1-3,plain);
    snprintf((g->parse_errmsg)+tmp1+tmp2,3,"\"}");
  }
  va_end (args);
  //if (g && format && !strncmp(format,"could",5)) (g->parse_errflag)=1;
  //printf("\n(g->parse_errflag) %d\n",(g->parse_errflag));
  //printf("\n");
  return NULL;
}

/*
void* show_clausify_warning(glb* g, char* format, ...) {
  va_list args;
  va_start (args, format);
#ifdef PRINTERR  
  printf("*** Clausify warning: ");
  vprintf (format, args);
#endif  
  va_end (args);
  if (g && format && !strncmp(format,"could",5)) (g->parse_errflag)=1;
  //printf("\n(g->parse_errflag) %d\n",(g->parse_errflag));
  printf("\n");
  return NULL;
}
*/
