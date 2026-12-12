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

 /** @file conjweight.c
 *  The key conj_sym_weight.
 *
 *  conj_sym_weight W (W>10, at most 100; 20 the default, 0 off): a predicate,
 *  function or constant symbol of a goal or assumption clause (the answer
 *  predicate and equality left out) weighs 100/W in wr_calc_term_weight and
 *  wr_calc_term_weight_novars in place of 10; every other weight stays. With
 *  W=20 the query symbols weigh 5 and all other symbols 10. Clause weights only
 *  go down, so the weight limits keep their meaning. It applies to input and
 *  derived clauses. The table of query symbols is made once per process from
 *  the input clauses; the weights of a run are a byte table by URI id, made
 *  again when W differs from the last run.
 */

#include "rincludes.h"
#include "conjweight.h"
#include "eqpreproc.h"

static unsigned char* conj_tab=NULL;  // 1: a query symbol, by URI id
static unsigned char* conj_w=NULL;    // the weight of a query symbol in this run, 0 for other symbols
static long conj_n=0, conj_marked=0, conj_inputsyms=0;
static int conj_done=0, conj_last_w=-1;

/* the clause lists of eq_unfold and flatten_goal (Reasoner/eqpreproc.c): list k
   has its own table of query symbols, made on its first run: the query symbols
   of the clause list, the symbols of the goal and assumption clauses of list k
   (unfolded or folded), and its new symbols $gfK */
#define CONJ_MAXVAR 10
static unsigned char* conj_vtab[CONJ_MAXVAR];
static long conj_vmarked[CONJ_MAXVAR];
static int conj_last_k=-1;
static long conj_cur_marked=0;

/* mode 0: mark a query symbol; mode 1: count a symbol of the input clauses
   (seen: the table of the symbols counted) */
static void walk_term(glb* g, gint x, int mode, unsigned char* seen) {
  gptr xptr;
  int i, end;
  long id;
  if (isvar(x)) return;
  if (!isdatarec(x)) {
    if (wg_get_encoded_type(g->db,x)==WG_URITYPE) {
      id=(long)wg_decode_uri_id(g->db,x);
      if (id<0 || id>=conj_n) return;
      if (mode==0) {
        if (!conj_tab[id]) { conj_tab[id]=1; conj_marked++; }
      } else if (!seen[id]) {
        seen[id]=1; conj_inputsyms++;
      }
    }
    return;
  }
  xptr=decode_record(g->db,x);
  end=wr_term_unify_endpos(g,xptr);
  for(i=RECORD_HEADER_GINTS+(g->unify_funpos);i<end;i++) walk_term(g,xptr[i],mode,seen);
}

/* walk_term on the predicate symbol (not of an equality) and the arguments of
   an atom; an answer literal is left out */
static void walk_atom(glb* g, gint atom, int mode, unsigned char* seen) {
  gptr aptr;
  int i, end;
  if (!isdatarec(atom) || wr_answer_lit(g,atom)) return;
  aptr=decode_record(g->db,atom);
  end=wr_term_unify_endpos(g,aptr);
  if (!wr_equality_atom(g,atom)) walk_term(g,aptr[RECORD_HEADER_GINTS+(g->unify_funpos)],mode,seen);
  for(i=RECORD_HEADER_GINTS+(g->unify_funarg1pos);i<end;i++) walk_term(g,aptr[i],mode,seen);
}

/* walk_atom on each literal of a clause */
static void walk_clause(glb* g, void* db, gptr rec, int mode, unsigned char* seen) {
  int i, n;
  if (wg_rec_is_rule_clause(db,rec)) {
    n=wg_count_clause_atoms(db,rec);
    for(i=0;i<n;i++) walk_atom(g,wg_get_rule_clause_atom(db,rec,i),mode,seen);
  } else {
    walk_atom(g,encode_record(db,rec),mode,seen);
  }
}

/* the tables, once per process; 1 when they are there. conj_tab marks the
   symbols of the goal and assumption clauses; conj_inputsyms counts the symbols
   of all input clauses (for the statistics) */
int wr_conj_sym_ready(glb* g, void* db) {
  gint cell, uri;
  gcell* cellptr;
  gptr rec;
  long maxid=-1, id;
  unsigned char* seen;
  if (conj_done) return conj_tab!=NULL;
  conj_done=1;
  for(cell=(dbmemsegh(db)->urilist);cell;cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    uri=cellptr->car;
    id=(long)wg_decode_uri_id(db,uri);
    if (id>maxid) maxid=id;
  }
  conj_tab=calloc(maxid+2,1);
  conj_w=calloc(maxid+2,1);
  seen=calloc(maxid+2,1);
  if (!conj_tab || !conj_w || !seen) {
    free(conj_tab); free(conj_w); free(seen);
    conj_tab=NULL; conj_w=NULL;
    return 0;
  }
  conj_n=maxid+1;
  for(cell=(dbmemsegh(db)->clauselist);cell;cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    rec=offsettoptr(db,cellptr->car);
    walk_clause(g,db,rec,1,seen);
    if (!wr_cl_is_goal(g,rec) && !wr_cl_is_assumption(g,rec)) continue;
    walk_clause(g,db,rec,0,seen);
  }
  free(seen);
  return 1;
}

/* the table of query symbols of list k of eqpreproc (1..), made once */
static unsigned char* conj_variant_tab(glb* g, int k) {
  void* db=g->db;
  unsigned char *tab, *save;
  long savem, id;
  gint cell, *syms;
  gcell* cellptr;
  gptr rec;
  int i, n;
  if (k<1 || k>=CONJ_MAXVAR) return conj_tab;
  if (conj_vtab[k]) return conj_vtab[k];
  tab=malloc(conj_n+1);
  if (!tab) return conj_tab;
  memcpy(tab,conj_tab,conj_n);
  save=conj_tab; savem=conj_marked;
  conj_tab=tab;
  for(cell=wr_eqp_variant_list(k);cell;cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    if (!wr_cl_is_goal(g,rec) && !wr_cl_is_assumption(g,rec)) continue;
    walk_clause(g,db,rec,0,NULL);
  }
  syms=wr_eqp_variant_syms(k,&n);
  for(i=0;i<n;i++) {
    if (!islongstr(syms[i]) || wg_get_encoded_type(db,syms[i])!=WG_URITYPE) continue;
    id=(long)wg_decode_uri_id(db,syms[i]);
    if (id>=0 && id<conj_n && !tab[id]) { tab[id]=1; conj_marked++; }
  }
  conj_vtab[k]=tab; conj_vmarked[k]=conj_marked;
  conj_tab=save; conj_marked=savem;
  return tab;
}

/* the weight of a query symbol for conj_sym_weight of this run, in conj_w; made
   again when W or the clause list (eq_unfold, flatten_goal) differs from the last run */
void wr_conj_sym_prepare_weights(glb* g) {
  long id;
  int w, k;
  unsigned char* tab;
  if (!conj_tab || !conj_w || g->conj_sym_weight<=10) return;
  k=wr_eqp_variant(g);
  if (g->conj_sym_weight==conj_last_w && k==conj_last_k) return;
  tab=(k ? conj_variant_tab(g,k) : conj_tab);
  conj_last_w=g->conj_sym_weight; conj_last_k=k;
  conj_cur_marked=((k && tab!=conj_tab) ? conj_vmarked[k] : conj_marked);
  w=100/(g->conj_sym_weight);
  if (w<1) w=1;
  if (w>9) w=9;
  for(id=0;id<conj_n;id++) conj_w[id]=(tab[id] ? (unsigned char)w : 0);
}

/* the weight of x in this run if x is a query symbol, else 0 */
int wr_conj_sym_weight(glb* g, gint x) {
  long id;
  if (!conj_w || !islongstr(x) || wg_get_encoded_type(g->db,x)!=WG_URITYPE) return 0;
  id=(long)wg_decode_uri_id(g->db,x);
  return (id>=0 && id<conj_n) ? conj_w[id] : 0;
}

/* the tables and counts back to their start, at the start of each problem
   (wg_run_reasoner): a wasm instance runs several problems in one process */

void wr_conj_sym_reset(void) {
  int k;
  free(conj_tab); free(conj_w);
  conj_tab=NULL; conj_w=NULL;
  conj_n=0; conj_marked=0; conj_inputsyms=0;
  conj_done=0; conj_last_w=-1; conj_last_k=-1; conj_cur_marked=0;
  for(k=0;k<CONJ_MAXVAR;k++) { if (conj_vtab[k]) free(conj_vtab[k]); conj_vtab[k]=NULL; conj_vmarked[k]=0; }
}

long wr_conj_sym_count(void) { return conj_last_k>0 ? conj_cur_marked : conj_marked; }
long wr_conj_sym_inputsyms(void) { return conj_inputsyms; }

