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
 *  The key conj_sym_weight and the schedule key conj_sym_weight_alt.
 *
 *  conj_sym_weight W (W>10, at most 100): a predicate, function or constant
 *  symbol of a goal or assumption clause (the answer predicate and equality left
 *  out) weighs 100/W in wr_calc_term_weight and wr_calc_term_weight_novars in
 *  place of 10; every other weight stays. With W=20 the query symbols weigh 5 and
 *  all other symbols 10. Clause weights only go down, so the weight limits keep
 *  their meaning. It applies to input and derived clauses. The table of query
 *  symbols is made once per process from the input clauses; the weights of a run
 *  are a byte table by URI id, made again when W differs from the last run.
 *
 *  conj_sym_weight_alt W (in -addkeys): the runs of the odd iterations of the
 *  automatic schedule (1, 3, 5: 0.1 s, 5 s, 125 s per run; 5 s, 250 s, ... on a
 *  very large input) get conj_sym_weight W, the runs of the even iterations (1 s,
 *  25 s) and of the ground block (in iteration 2) none. The iteration of a run is
 *  read from the schedule text: make_auto_guide writes one run per line and an
 *  empty line between two iterations.
 */

#include "rincludes.h"
#include "conjweight.h"

int wr_conj_sym_weight_alt=0;

static unsigned char* conj_tab=NULL;  // 1: a query symbol, by URI id
static unsigned char* conj_w=NULL;    // the weight of a query symbol in this run, 0 for other symbols
static long conj_n=0, conj_marked=0, conj_inputsyms=0;
static int conj_done=0, conj_last_w=-1;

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

static void walk_atom(glb* g, gint atom, int mode, unsigned char* seen) {
  gptr aptr;
  int i, end;
  if (!isdatarec(atom) || wr_answer_lit(g,atom)) return;
  aptr=decode_record(g->db,atom);
  end=wr_term_unify_endpos(g,aptr);
  if (!wr_equality_atom(g,atom)) walk_term(g,aptr[RECORD_HEADER_GINTS+(g->unify_funpos)],mode,seen);
  for(i=RECORD_HEADER_GINTS+(g->unify_funarg1pos);i<end;i++) walk_term(g,aptr[i],mode,seen);
}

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

/* the weight of a query symbol for conj_sym_weight of this run, in conj_w; made
   again when W differs from the last run */
void wr_conj_sym_prepare_weights(glb* g) {
  long id;
  int w;
  if (!conj_tab || !conj_w || g->conj_sym_weight<=10) return;
  if (g->conj_sym_weight==conj_last_w) return;
  conj_last_w=g->conj_sym_weight;
  w=100/(g->conj_sym_weight);
  if (w<1) w=1;
  if (w>9) w=9;
  for(id=0;id<conj_n;id++) conj_w[id]=(conj_tab[id] ? (unsigned char)w : 0);
}

/* the weight of x in this run if x is a query symbol, else 0 */
int wr_conj_sym_weight(glb* g, gint x) {
  long id;
  if (!conj_w || !islongstr(x) || wg_get_encoded_type(g->db,x)!=WG_URITYPE) return 0;
  id=(long)wg_decode_uri_id(g->db,x);
  return (id>=0 && id<conj_n) ? conj_w[id] : 0;
}

long wr_conj_sym_count(void) { return conj_marked; }
long wr_conj_sym_inputsyms(void) { return conj_inputsyms; }

/* conj_sym_weight_alt: the runs of the odd iterations of the automatic schedule
   get conj_sym_weight w. guidebuf is the text of make_auto_guide, guide its parse.
   Returns the number of runs tagged, -1 when the runs of the text and of the parse
   do not agree (nothing is tagged then). */
int wr_conj_sym_alt_tag(cJSON* guide, char* guidebuf, int w, int printlevel) {
  cJSON *runs, *run;
  char *p, *line;
  int it=1, k=0, n, tagged=0, i, counts[2][16];
  int* its;
  if (!guide || !guidebuf || w<=10) return 0;
  runs=cJSON_GetObjectItem(guide,"runs");
  if (!runs || !cJSON_IsArray(runs)) return 0;
  n=cJSON_GetArraySize(runs);
  p=strstr(guidebuf,"\"runs\":[");
  if (!p || n<=0) return -1;
  its=malloc(n*sizeof(int));
  if (!its) return -1;
  p=strchr(p,'\n');
  // each line: an empty line ends an iteration, a line that starts with { is a run
  while (p && *p) {
    line=p+1;
    p=strchr(line,'\n');
    while (*line==' ' || *line=='\t') line++;
    if (*line=='\n' || *line=='\0') { if (p) it++; continue; }
    if (*line=='{') {
      if (k>=n) { k=n+1; break; }
      its[k++]=it;
    }
  }
  if (k!=n) {
    printf("%% conj_sym_weight_alt: %d runs in the schedule text, %d in its parse: no run tagged\n",k,n);
    free(its);
    return -1;
  }
  for(i=0;i<16;i++) { counts[0][i]=0; counts[1][i]=0; }
  for(i=0;i<n;i++) {
    run=cJSON_GetArrayItem(runs,i);
    if (!run || !cJSON_IsObject(run)) continue;
    if (its[i]%2==1) {
      if (cJSON_GetObjectItem(run,"conj_sym_weight")) cJSON_DeleteItemFromObject(run,"conj_sym_weight");
      cJSON_AddNumberToObject(run,"conj_sym_weight",w);
      tagged++;
      if (its[i]<16) counts[1][its[i]]++;
    } else if (its[i]<16) counts[0][its[i]]++;
  }
  free(its);
  if (printlevel>12) {
    for(i=1;i<16;i++) {
      if (counts[1][i]) printf("%% conj_sym_weight_alt: iteration %d: %d runs with conj_sym_weight %d\n",i,counts[1][i],w);
      if (counts[0][i]) printf("%% conj_sym_weight_alt: iteration %d: %d runs without conj_sym_weight\n",i,counts[0][i]);
    }
  }
  return tagged;
}
