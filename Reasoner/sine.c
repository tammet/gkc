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

/** @file sine.c
 *  The SInE selection of formulas by their symbols (Hoder and Voronkov,
 *  2011), in two uses. The run key sine_v2 (with sine_tol, sine_depth,
 *  sine_g, sine_max_occ, sine_scope and sine_max_clauses) gives each input
 *  clause of a run the depth of its formula: 1 uses the depths as the key
 *  sine does, 2 orders the initial clauses by depth
 *  (wr_sine_select_clauses, wr_sine_order_initial). The input key pre_sine
 *  drops the formulas that are not selected before the clausification
 *  (wr_sine_select_input).
 *
 *  A symbol triggers a formula when it occurs in at most G formulas (the
 *  key pre_sine_g or sine_g), or when it occurs in at most tol/10 times as
 *  many formulas as the rarest symbol of the formula (and, with sine_max_occ,
 *  in at most that many formulas). The seeds have depth 0; a formula
 *  triggered by a symbol of a formula of depth d gets depth d+1.
 */

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "rincludes.h"
#include "eqpreproc.h"
#include "sine.h"
#include "../Db/dbmpool.h"
#include "../Parser/dbparse.h"

#define SINE_MAX_RANK 120

int wr_pre_sine=0;
/* the keys pre_sine_tol (tenths, default 15), pre_sine_depth (default 3, 0
   unbounded), pre_sine_g (default 0) and pre_sine_scope (1, the default: the
   conjectures, hypotheses and assumptions are the seeds; 2: also every formula
   not read from an included file) of the selection of pre_sine */
int wr_pre_sine_tol=15, wr_pre_sine_depth=3, wr_pre_sine_g=0, wr_pre_sine_scope=1;

struct sine_formula {
  size_t first, end, clauses;
  int seed, depth;
};

struct sine_symbol {
  size_t occurrence, last_formula, first_trigger, end_trigger;
  unsigned char active;
};

struct sine_graph {
  struct sine_formula* formulas;
  struct sine_symbol* symbols;
  size_t* occurrences;
  size_t count, nsyms, nsymbol_slots, nocc, occurrence_capacity;
  size_t kept_formulas, kept_clauses;
  int max_depth, capped;
};

struct sine_input_clause {
  gptr clause;
  const char* name;
  gint id;
  int included, seed;
};

/* The graph belongs to one selection and has no writes to the input database
   during a clause-level run. Occurrences are unique within each formula. */
static void sine_free(struct sine_graph* graph) {
  free(graph->formulas);
  free(graph->symbols);
  free(graph->occurrences);
}

/* grows the array old to at least need items (first 64, then doubling),
   the new items set to 0; NULL when the memory runs out (old stays) */
static void* sine_grow(void* old, size_t* capacity, size_t need, size_t item_size) {
  size_t old_capacity=*capacity;
  size_t new_capacity=old_capacity ? old_capacity : 64;
  void* mem;
  if (need>SIZE_MAX/item_size) return NULL;
  while (new_capacity<need) {
    if (new_capacity>SIZE_MAX/item_size/2) { new_capacity=need; break; }
    new_capacity*=2;
  }
  mem=realloc(old,new_capacity*item_size);
  if (!mem) return NULL;
  memset((char*)mem+old_capacity*item_size,0,(new_capacity-old_capacity)*item_size);
  *capacity=new_capacity;
  return mem;
}

/* notes an occurrence of the symbol uri in the formula that is being read
   (the formula graph->count), once per formula; 0 when the memory runs out */
static int sine_add_symbol(glb* g, struct sine_graph* graph, gint uri) {
  size_t index, marker=graph->count;
  gint id=wg_decode_uri_id(g->db,uri);
  struct sine_symbol* symbol;
  if (id<0) return 0;
  index=(size_t)id;
  if (index>=graph->nsymbol_slots) {
    void* mem=sine_grow(graph->symbols,&graph->nsymbol_slots,index+1,sizeof(*symbol));
    if (!mem) return 0;
    graph->symbols=mem;
  }
  symbol=graph->symbols+index;
  if (symbol->last_formula==marker) return 1;
  if (graph->nocc==graph->occurrence_capacity) {
    void* mem=sine_grow(graph->occurrences,&graph->occurrence_capacity,
                        graph->nocc+1,sizeof(*graph->occurrences));
    if (!mem) return 0;
    graph->occurrences=mem;
  }
  if (graph->nsyms<=index) graph->nsyms=index+1;
  symbol->last_formula=marker;
  symbol->occurrence++;
  graph->occurrences[graph->nocc++]=index;
  return 1;
}

/* Generated Skolem functions, definitions and grounding names are not
   relevance signals. Real function and constant symbols inside them are. */
static int sine_symbol_name(const char* name) {
  if (!name || !*name || !strcmp(name,"=") || !strcmp(name,"$pr") ||
      !strcmp(name,"$ans") || !strcmp(name,"$true") || !strcmp(name,"$false")) return 0;
  if (name[0]=='$') {
    const char* number=NULL;
    if (!strncmp(name,"$subst",6)) number=name+6;
    else if (!strncmp(name,"$sk",3) || !strncmp(name,"$df",3) ||
             !strncmp(name,"$gf",3) || !strncmp(name,"$gs",3)) number=name+3;
    if (number && isdigit((unsigned char)*number) &&
        number[strspn(number,"0123456789")]=='\0') return 0;
  }
  return 1;
}

/* notes the symbols of a term or an atom; 0 when the memory runs out */
static int sine_walk_term(glb* g, struct sine_graph* graph, gint term) {
  void* db=g->db;
  gptr rec;
  int i, end;
  if (!isdatarec(term)) {
    if (wg_get_encoded_type(db,term)!=WG_URITYPE ||
        !sine_symbol_name(wg_decode_uri(db,term))) return 1;
    return sine_add_symbol(g,graph,term);
  }
  rec=rotp(g,term);
  end=wr_term_unify_endpos(g,rec);
  for (i=wr_term_unify_startpos(g);i<end;i++)
    if (!sine_walk_term(g,graph,rec[i])) return 0;
  return 1;
}

/* notes the symbols of a clause; 0 when the memory runs out */
static int sine_walk_clause(glb* g, struct sine_graph* graph, gptr clause) {
  void* db=g->db;
  int i, n;
  UNUSED(db);
  if (!wg_rec_is_rule_clause(db,clause)) return sine_walk_term(g,graph,rpto(g,clause));
  n=wg_count_clause_atoms(db,clause);
  for (i=0;i<n;i++)
    if (!sine_walk_term(g,graph,wg_get_rule_clause_atom(db,clause,i))) return 0;
  return 1;
}

/* notes the symbols of a parsed input formula; 0 on an error */
static int sine_walk_input(glb* g, struct sine_graph* graph, void* node) {
  void* db=g->db;
  while (wg_ispair(db,node)) {
    if (!sine_walk_input(g,graph,wg_first(db,node))) return 0;
    node=wg_rest(db,node);
  }
  if (wg_isatom(db,node) && wg_atomtype(db,node)==WG_URITYPE &&
      sine_symbol_name(wg_atomstr1(db,node))) {
    gint uri=wg_encode_uri(db,wg_atomstr1(db,node),wg_atomstr2(db,node));
    if (uri==WG_ILLEGAL) return 0;
    return sine_add_symbol(g,graph,uri);
  }
  return 1;
}

/* 1 when a symbol in occurrence formulas triggers a formula whose rarest
   symbol is in rarest formulas: at most floor formulas, or (at most ceiling,
   0 no limit) at most tolerance/10 times rarest */
static int sine_triggers(size_t occurrence, size_t rarest, int tolerance, int floor, int ceiling) {
  return occurrence<=(size_t)floor ||
    ((!ceiling || occurrence<=(size_t)ceiling) && 10*(uint64_t)occurrence<=(uint64_t)tolerance*rarest);
}

/* the edges from a symbol to the formulas it triggers. With edges NULL it
   only counts them in end_trigger; with edges it fills them from
   first_trigger on (the caller sets end_trigger=first_trigger before). */
static void sine_trigger_edges(struct sine_graph* graph, int tolerance, int floor, int ceiling,
                               size_t* edges) {
  size_t i, j;
  for (i=0;i<graph->count;i++) {
    struct sine_formula* f=graph->formulas+i;
    size_t rarest=SIZE_MAX;
    if (f->seed || f->first==f->end) continue;
    for (j=f->first;j<f->end;j++) {
      size_t count=graph->symbols[graph->occurrences[j]].occurrence;
      if (count<rarest) rarest=count;
    }
    for (j=f->first;j<f->end;j++) {
      struct sine_symbol* s=graph->symbols+graph->occurrences[j];
      if (!sine_triggers(s->occurrence,rarest,tolerance,floor,ceiling)) continue;
      if (edges) edges[s->end_trigger]=i;
      s->end_trigger++;
    }
  }
}

/* keeps the formula f at depth and queues its symbols not yet active */
static void sine_visit(struct sine_graph* graph, struct sine_formula* f, int depth,
                        size_t* queue, size_t* tail) {
  size_t i;
  f->depth=depth;
  graph->kept_formulas++;
  graph->kept_clauses+=f->clauses;
  for (i=f->first;i<f->end;i++) {
    size_t symbol=graph->occurrences[i];
    if (graph->symbols[symbol].active) continue;
    graph->symbols[symbol].active=1;
    queue[(*tail)++]=symbol;
  }
}

/* the selection: the seeds (and the formulas without a symbol) at depth 0,
   then a breadth-first walk through the trigger edges up to max_depth (0 no
   limit). The walk stops before a new depth when max_clauses (0 no limit)
   clauses are kept; capped is then set when a formula was left out. Without
   a seed every formula is kept at depth 0. 0 when the memory runs out. */
static int sine_select(struct sine_graph* graph, int tolerance, int max_depth,
                        int floor, int ceiling, int max_clauses) {
  size_t *edges, *queue, i, j, tail=0, head=0, nedges=0;
  int depth=0, anchored=0;
  for (i=0;i<graph->count;i++) if (graph->formulas[i].seed) { anchored=1; break; }
  if (!anchored) {
    /* Axiom-only inputs have no relevance query. */
    for (i=0;i<graph->count;i++) {
      graph->formulas[i].depth=0;
      graph->kept_clauses+=graph->formulas[i].clauses;
    }
    graph->kept_formulas=graph->count;
    return 1;
  }
  sine_trigger_edges(graph,tolerance,floor,ceiling,NULL);
  for (i=0;i<graph->nsyms;i++) {
    struct sine_symbol* s=graph->symbols+i;
    size_t count=s->end_trigger;
    s->first_trigger=s->end_trigger=nedges;
    nedges+=count;
  }
  edges=malloc((nedges ? nedges : 1)*sizeof(*edges));
  queue=malloc((graph->nsyms ? graph->nsyms : 1)*sizeof(*queue));
  if (!edges || !queue) { free(edges); free(queue); return 0; }
  sine_trigger_edges(graph,tolerance,floor,ceiling,edges);
  for (i=0;i<graph->count;i++) {
    struct sine_formula* f=graph->formulas+i;
    f->depth=-1;
    if (f->seed || f->first==f->end) sine_visit(graph,f,0,queue,&tail);
  }
  while (head<tail && (!max_depth || depth<max_depth)) {
    size_t end=tail;
    if (max_clauses && graph->kept_clauses>=(size_t)max_clauses) {
      for (i=head;i<end && !graph->capped;i++) {
        struct sine_symbol* s=graph->symbols+queue[i];
        for (j=s->first_trigger;j<s->end_trigger;j++) {
          if (graph->formulas[edges[j]].depth<0) { graph->capped=1; break; }
        }
      }
      break;
    }
    depth++;
    for (;head<end;head++) {
      struct sine_symbol* s=graph->symbols+queue[head];
      for (j=s->first_trigger;j<s->end_trigger;j++) {
        struct sine_formula* f=graph->formulas+edges[j];
        if (f->depth>=0) continue;
        sine_visit(graph,f,depth,queue,&tail);
        graph->max_depth=depth;
      }
    }
  }
  free(queue);
  free(edges);
  return 1;
}

/* Follow the same first-parent chain used by the clausification printer.
   Presaturation and the per-run equation transforms may replace input clauses. */
static const char* sine_formula_name(glb* g, gptr clause, int* included, int* seed) {
  void* db=g->db;
  size_t steps;
  *included=wr_cl_is_extaxiom(g,clause);
  *seed=wr_cl_is_goal(g,clause) || wr_cl_is_goaldef(g,clause) ||
        (g->sine_scope && wr_cl_is_assumption(g,clause));
  for (steps=0;steps<1000;steps++) {
    gint history=wr_get_history(g,clause), name, head, parent;
    gptr hp;
    int tag;
    if (!history || !isdatarec(history)) break;
    hp=rotp(g,history);
    name=wr_get_history_record_field(g,hp,HISTORY_NAME_POS);
    if (name) {
      *included=wr_cl_is_extaxiom(g,clause);
      *seed|=wr_cl_is_goal(g,clause) || (g->sine_scope && wr_cl_is_assumption(g,clause));
      return wg_decode_str(db,name);
    }
    if (wg_get_record_len(db,hp)<=HISTORY_PARENT1_POS) break;
    head=wr_get_history_record_field(g,hp,HISTORY_DERIVATION_TAG_POS);
    if (!head || wg_get_encoded_type(db,head)!=WG_INTTYPE) break;
    tag=wr_get_history_tag(g,wg_decode_int(db,head));
    if (tag!=WR_HISTORY_TAG_SIMPLIFY && tag!=WR_HISTORY_TAG_EQUALITY_REFLEXIVE) break;
    parent=wr_get_history_record_field(g,hp,HISTORY_PARENT1_POS);
    if (!parent || !isdatarec(parent)) break;
    clause=rotp(g,parent);
  }
  return 0;
}

/* the name of the input formula of a clause, or NULL (for the print of
   print_level above 15 in rmain.c) */
const char* wr_sine_input_name(glb* g, gptr clause) {
  int included=0, seed=0;
  return sine_formula_name(g,clause,&included,&seed);
}

/* the order of the input clauses: by the name of the formula (no name
   last), the formulas of included files after the others, then by clause id */
static int sine_compare_clauses(const void* left, const void* right) {
  const struct sine_input_clause *a=left, *b=right;
  int cmp;
  if (a->name && b->name) {
    cmp=strcmp(a->name,b->name);
    if (cmp) return cmp;
  } else if (a->name || b->name) {
    return a->name ? 1 : -1;
  }
  if (a->included!=b->included) return a->included-b->included;
  return (a->id>b->id)-(a->id<b->id);
}

/* the key sine_v2: groups the input clauses of the run by their formula,
   selects, and stores for each clause its depth+1 (at most SINE_MAX_RANK;
   0 for a clause of a formula not selected) in g->sine_k_values. Returns 1
   when the values are set, 0 when not (no history, an attached kb, an id out
   of range, no memory). */
int wr_sine_select_clauses(glb* g, void* db) {
  struct sine_graph graph={0};
  struct sine_input_clause* input=NULL;
  gcell* link;
  gint cell, list=wr_eqp_run_list(g,db);
  size_t i, j, count=0;
  int ok=0;

  if (g->db!=db || g->kb_g || g->inkb || !g->store_history || !g->sine_k_values) return 0;
  for (cell=list;cell;cell=link->cdr) {
    link=(gcell*)offsettoptr(db,cell);
    if (link->car) count++;
  }
  if (!count) return 0;
  input=calloc(count,sizeof(*input));
  graph.formulas=calloc(count,sizeof(*graph.formulas));
  if (!input || !graph.formulas) goto done;
  // each input clause with the name of its formula and its seed flag
  // (sine_scope 2: a clause not from an included file is a seed)
  for (cell=list,i=0;cell;cell=link->cdr) {
    gint history;
    link=(gcell*)offsettoptr(db,cell);
    if (!link->car) continue;
    input[i].clause=offsettoptr(db,link->car);
    history=wr_get_history(g,input[i].clause);
    if (!history || !isdatarec(history)) goto done;
    input[i].id=wr_get_clid(g,input[i].clause);
    if (input[i].id<0 || input[i].id>=g->sine_k_bytes) goto done;
    input[i].name=sine_formula_name(g,input[i].clause,&input[i].included,&input[i].seed);
    if (g->sine_scope==2 && !input[i].included) input[i].seed=1;
    i++;
  }
  // the formulas: the clauses of one name (and the same included flag) are
  // next to each other after the sort and form one formula of the graph
  qsort(input,count,sizeof(*input),sine_compare_clauses);
  for (i=0;i<count;) {
    struct sine_formula* f=graph.formulas+graph.count++;
    f->first=graph.nocc;
    j=i;
    do {
      f->seed|=input[j].seed;
      if (!sine_walk_clause(g,&graph,input[j].clause)) goto done;
      j++;
    } while (j<count && input[i].name && input[j].name && !strcmp(input[i].name,input[j].name) &&
             input[i].included==input[j].included);
    f->end=graph.nocc;
    f->clauses=j-i;
    i=j;
  }
  if (!sine_select(&graph,g->sine_tol ? g->sine_tol : 15,g->sine_depth,
                   g->sine_g,g->sine_max_occ,g->sine_max_clauses)) goto done;
  // the rank of each clause: the depth of its formula plus 1 (0: not selected)
  memset(g->sine_k_values,0,g->sine_k_bytes);
  for (i=0,j=0;i<graph.count;i++) {
    struct sine_formula* f=graph.formulas+i;
    int rank=f->depth>=SINE_MAX_RANK ? SINE_MAX_RANK : f->depth+1;
    size_t end=j+f->clauses;
    for (;j<end;j++) g->sine_k_values[input[j].id]=(char)rank;
  }
  if (g->print_sine || g->print_level_flag>=15) {
    wr_printf("stat_sine_v2_formulas_in: %ld\n",(long)graph.count);
    wr_printf("stat_sine_v2_formulas_kept: %ld\n",
              (long)(g->sine_v2==2 ? graph.count : graph.kept_formulas));
    wr_printf("stat_sine_v2_formulas_selected: %ld\n",(long)graph.kept_formulas);
    wr_printf("stat_sine_v2_clauses_in: %ld\n",(long)count);
    wr_printf("stat_sine_v2_clauses_kept: %ld\n",
              (long)(g->sine_v2==2 ? count : graph.kept_clauses));
    wr_printf("stat_sine_v2_clauses_selected: %ld\n",(long)graph.kept_clauses);
    wr_printf("stat_sine_v2_max_depth: %d\n",graph.max_depth);
    wr_printf("stat_sine_v2_clause_cap: %d\n",graph.capped);
  }
  ok=1;
done:
  free(input);
  sine_free(&graph);
  return ok;
}

/* Within one depth, preserve the normal weight order. Unselected clauses
   follow the deepest selected clauses in the initial age order. */
void wr_sine_order_initial(glb* g, gptr vec, size_t count) {
  size_t next[SINE_MAX_RANK+1]={0}, i, sum=0;
  gint* ordered;
  int rank;
  if (!count) return;
  ordered=malloc(2*count*sizeof(*ordered));
  if (!ordered) return;
  for (i=0;i<count;i++) {
    rank=wr_get_cl_sine_k(g,(gptr)vec[2*i+2]);
    next[rank ? rank-1 : SINE_MAX_RANK]++;
  }
  for (i=0;i<=SINE_MAX_RANK;i++) {
    size_t n=next[i];
    next[i]=sum;
    sum+=n;
  }
  for (i=0;i<count;i++) {
    size_t j;
    rank=wr_get_cl_sine_k(g,(gptr)vec[2*i+2]);
    j=next[rank ? rank-1 : SINE_MAX_RANK]++;
    ordered[2*j]=vec[2*i+1];
    ordered[2*j+1]=vec[2*i+2];
  }
  memcpy(vec+1,ordered,2*count*sizeof(*ordered));
  free(ordered);
}

/* This input-wide option uses a hypothesis cone of the keys pre_sine_tol,
   pre_sine_depth, pre_sine_g and pre_sine_scope (by default depth three,
   tolerance 1.5). It is independent of every per-run SInE profile. */
int wr_sine_select_input(glb* g, const struct wr_sine_input_formula* input,
                         size_t count, unsigned char* keep) {
  struct sine_graph graph={0};
  void* db=g->db;
  size_t i;
  int ok=0;
  graph.formulas=calloc(count,sizeof(*graph.formulas));
  if (!graph.formulas) return 0;
  for (i=0;i<count;i++) {
    void* item=input[i].item;
    struct sine_formula* f=graph.formulas+graph.count++;
    void* kind=wg_ispair(db,item) ? wg_first(db,item) : NULL;
    void* body=item;
    f->clauses=1;
    f->first=graph.nocc;
    if (wg_islog_uri(db,kind,"fof") || wg_islog_uri(db,kind,"cnf")) {
      void* role=wg_nth(db,item,2);
      f->seed=wg_islog_uri(db,role,"conjecture") || wg_islog_uri(db,role,"negated_conjecture") ||
              wg_islog_uri(db,role,"hypothesis") || wg_islog_uri(db,role,"assumption") ||
              (wr_pre_sine_scope==2 && !input[i].included);
      body=wg_nth(db,item,3);
    } else {
      f->seed=1;
    }
    if (!sine_walk_input(g,&graph,body)) goto done;
    f->end=graph.nocc;
  }
  if (!sine_select(&graph,wr_pre_sine_tol,wr_pre_sine_depth,wr_pre_sine_g,0,0)) goto done;
  for (i=0;i<count;i++) keep[i]=(graph.formulas[i].depth>=0);
  if (g->print_flag && (dbmemsegh(db)->printlevel)>=15 && !(dbmemsegh(db)->json))
    wr_printf("%% pre_sine: %ld of %ld input formulas kept\n",(long)graph.kept_formulas,(long)count);
  ok=1;
done:
  sine_free(&graph);
  return ok;
}
