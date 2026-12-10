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

 /** @file wr_genloop.c
 *  Procedures for reasoner top level search loops: given-clause, usable, sos etc.
 *
 */

/* ====== Includes =============== */


#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif


#ifdef _WIN32
#include "../config-w32.h"
#else
#include "../config.h"
#endif
#include "../Db/dballoc.h"
#include "../Db/dbdata.h"
#include "../Db/dbhash.h"
#include "../Db/dblog.h"
#include "../Db/dbindex.h"
#include "../Db/dbcompare.h"
  
#include "rincludes.h"
#include "groundsat.h"

#ifdef __cplusplus
extern "C" {
#endif
  
/* ====== Private headers and defs ======== */

//#define DEBUG
//#undef DEBUG

//#define DEBUGHASH
//#undef DEBUGHASH

#define QUIET
//#undef QUIET

#define USE_RES_TERMS // loop over active clauses in wr_resolve_binary_all_active
#define GIVEN_INTERVAL_TRACE 1000 // interval at which minimal trace is printed

/* ======= Private protos ================ */



/* ====== Functions ============== */



/*
  Experimental weight limit per queue block (strategy key
  queue_weight_limit): the budget of the coming picks, and a new
  computation of the limits every QWL_UPDATE_PICKS picks.

  Budgets: with max_given, (max_given - given clauses so far) x picks per
  given clause so far, from counters only. With a time limit, from the
  time left of the limit that ends first: value 1, picks so far x time
  left / time spent since the first pick; values 2 to 4, the picks of
  the last tenth of the time limit x time left / the length of that
  stretch. The smaller budget counts. No limit before 10 picks, and no
  time budget before 5% of the time.
*/

#define QWL_UPDATE_PICKS 32
#define QWL_SAMPLES 2048

// g->qwl_samples: QWL_SAMPLES pairs (run seconds, picks), allocated at the
// first run with values 2 to 4; without it the window starts at the first pick

static void wr_qwl_reset(glb* g) {
  if (!(g->qwl_samples) && (g->queue_weight_limit)>=2)
    (g->qwl_samples)=sys_malloc(sizeof(double)*2*QWL_SAMPLES);
  (g->qwl_nsamples)=0;
  (g->qwl_sample_next)=0;
  (g->qwl_first_pick_time)=-1;
  (g->qwl_active)=0;
  (g->qwl_next_update)=0;
}

static void wr_qwl_update(glb* g, float run_seconds, float total_seconds) {
  gint picks=(g->stat_given_candidates);
  double budget=-1, b, limit=0, elapsed=0, left=-1, spent, window, t0;
  gint p0;
  int i, k;

  if ((g->qwl_first_pick_time)<0 && picks>0) (g->qwl_first_pick_time)=run_seconds;
  if (picks<10 || picks<(g->qwl_next_update)) return;
  (g->qwl_next_update)=picks+QWL_UPDATE_PICKS;
  if (g->qwl_samples) {
    (g->qwl_samples)[2*(g->qwl_sample_next)]=run_seconds;
    (g->qwl_samples)[2*(g->qwl_sample_next)+1]=(double)picks;
    (g->qwl_sample_next)=((g->qwl_sample_next)+1)%QWL_SAMPLES;
    if ((g->qwl_nsamples)<QWL_SAMPLES) (g->qwl_nsamples)++;
  }
  // the budget from max_given: counters only
  if ((g->max_given)>0 && (g->stat_given_used)>0) {
    b=(double)((g->max_given)-(g->stat_given_used))*(double)picks/(double)(g->stat_given_used);
    if (b<0) b=0;
    budget=b;
  }
  // the time limit that ends first
  if (g->max_run_seconds) {
    limit=(double)(g->max_run_seconds); elapsed=run_seconds; left=limit-elapsed;
  }
  if ((g->max_run_dseconds) && (left<0 || (g->max_run_dseconds)/10.0-run_seconds<left)) {
    limit=(g->max_run_dseconds)/10.0; elapsed=run_seconds; left=limit-elapsed;
  }
  if ((g->max_seconds) && (left<0 || (double)(g->max_seconds)-total_seconds<left)) {
    limit=(double)(g->max_seconds); elapsed=total_seconds; left=limit-elapsed;
  }
  if (limit>0 && elapsed>=0.05*limit && (g->qwl_first_pick_time)>=0) {
    if (left<0) left=0;
    b=-1;
    if ((g->queue_weight_limit)==1) {
      spent=run_seconds-(g->qwl_first_pick_time);
      if (spent>0) b=(double)picks*left/spent;
    } else {
      // the oldest sample inside the window of a tenth of the limit
      window=0.1*limit;
      t0=(g->qwl_first_pick_time); p0=0;
      for(i=1;i<=(g->qwl_nsamples);i++) {
        k=((g->qwl_sample_next)-i+QWL_SAMPLES)%QWL_SAMPLES;
        if ((g->qwl_samples)[2*k]<run_seconds-window) break;
        t0=(g->qwl_samples)[2*k]; p0=(gint)((g->qwl_samples)[2*k+1]);
        if (i==(g->qwl_nsamples) && (g->qwl_nsamples)<QWL_SAMPLES) { t0=(g->qwl_first_pick_time); p0=0; }
      }
      if (run_seconds-t0>0 && picks>p0) b=(double)(picks-p0)*left/(run_seconds-t0);
    }
    if (b>=0 && (budget<0 || b<budget)) budget=b;
  }
  if (budget<0) { (g->qwl_active)=0; return; }
  wr_qwl_compute(g,rotp(g,g->clpick_queues),budget);
}

/* ======== instgen 3: instance generation guided by the model of PicoSAT ========
   As in iProver (Korovin, Inst-Gen; instantiation_loop.ml): the solver runs on
   the ground set during the search (wr_instgen_solver_check); a given clause
   takes part in the pairs of instances with one literal only, one that is true
   in the latest model (or in the unit values of the grounder); an active clause
   whose selected literal is false in a new model is given again with a new
   selected literal (its first active copy stays). */

static gptr* wr_ig_act=NULL; static int* wr_ig_sel=NULL; static int wr_ig_n=0, wr_ig_cap=0;

/* instgen 5 (the combined form, as iProver's instantiation and superposition
   loops that share their clauses): an active clause takes part in resolution
   with the literals that the strategy selects, and in the instances with the
   literal that is true in the model. The table keeps, by the active clause
   (the pointer itself as the key), the mask of its resolution literals and its
   model literal. */

typedef struct { gptr cl; unsigned long resmask; int sel; } wr_ig5_entry;
static wr_ig5_entry* wr_ig5_tab=NULL; static long wr_ig5_cap=0, wr_ig5_n=0;
unsigned long wr_ig5_gres=0; // the given clause: its resolution literals
int wr_ig5_gsel=-1;          // the given clause: its model literal

static long wr_ig5_slot(gptr cl) {
  unsigned long h=((unsigned long)cl>>3)*11400714819323198485UL;
  return (long)(h%(unsigned long)wr_ig5_cap);
}

static void wr_ig5_put(gptr cl, unsigned long resmask, int sel) {
  long s;
  if (2*(wr_ig5_n+1)>wr_ig5_cap) {
    long oc=wr_ig5_cap, i, nc=(oc ? 2*oc : 4096);
    wr_ig5_entry* old=wr_ig5_tab;
    wr_ig5_tab=(wr_ig5_entry*)sys_malloc(sizeof(wr_ig5_entry)*nc);
    if (!wr_ig5_tab) { wr_ig5_tab=old; return; }
    wr_ig5_cap=nc; wr_ig5_n=0;
    for(i=0;i<nc;i++) wr_ig5_tab[i].cl=NULL;
    for(i=0;i<oc;i++) if (old[i].cl) wr_ig5_put(old[i].cl,old[i].resmask,old[i].sel);
    if (old) sys_free(old);
  }
  for(s=wr_ig5_slot(cl); wr_ig5_tab[s].cl && wr_ig5_tab[s].cl!=cl; s=(s+1)%wr_ig5_cap);
  if (!wr_ig5_tab[s].cl) wr_ig5_n++;
  wr_ig5_tab[s].cl=cl; wr_ig5_tab[s].resmask=resmask; wr_ig5_tab[s].sel=sel;
}

/* instgen 5: the kinds of a pair of the literal i of the given clause and the
   atom yatom of the active clause ycl: 1 the resolvent, 2 the instances */
int wr_ig5_pair_kind(glb* g, int i, gptr ycl, gint yatom) {
  void* db=g->db; int j=0, k, n, kind=0; long s;
  unsigned long ymask=~0UL; int ysel=-1;
  UNUSED(db);
  if (wg_rec_is_rule_clause(db,ycl)) {
    n=wg_count_clause_atoms(db,ycl);
    for(k=0;k<n;k++) if (wg_get_rule_clause_atom(db,ycl,k)==yatom) { j=k; break; }
  }
  if (wr_ig5_cap) {
    for(s=wr_ig5_slot(ycl); wr_ig5_tab[s].cl; s=(s+1)%wr_ig5_cap)
      if (wr_ig5_tab[s].cl==ycl) { ymask=wr_ig5_tab[s].resmask; ysel=wr_ig5_tab[s].sel; break; }
  }
  if ((i>=64 || (wr_ig5_gres>>i)&1UL) && (j>=64 || (ymask>>j)&1UL)) kind|=1;
  if (i==wr_ig5_gsel && j==ysel) kind|=2;
  return kind;
}

/* instgen 5: a pick from ig5_clpick_queues, with its own state of the block cycle */
static gptr wr_ig5_pick(glb* g, gptr metablock) {
  int save=(g->next_pick_given_queue_block_nr);
  gptr cl;
  (g->next_pick_given_queue_block_nr)=(g->ig5_block_nr);
  cl=wr_pick_from_clpick_queues(g,rotp(g,g->ig5_clpick_queues),metablock);
  (g->ig5_block_nr)=(g->next_pick_given_queue_block_nr);
  (g->next_pick_given_queue_block_nr)=save;
  return cl;
}

static void wr_ig_reset(void) {
  wr_ig_dismatch_reset(); // the key instgen_dismatch: the constraints of the run
  if (wr_ig_act) sys_free(wr_ig_act);
  if (wr_ig_sel) sys_free(wr_ig_sel);
  wr_ig_act=NULL; wr_ig_sel=NULL; wr_ig_n=0; wr_ig_cap=0;
  if (wr_ig5_tab) sys_free(wr_ig5_tab);
  wr_ig5_tab=NULL; wr_ig5_cap=0; wr_ig5_n=0; wr_ig5_gres=0; wr_ig5_gsel=-1;
}

static void wr_ig_record(gptr active, int sel) {
  if (wr_ig_n>=wr_ig_cap) {
    int nc=(wr_ig_cap ? 2*wr_ig_cap : 1024);
    gptr* na=(gptr*)sys_realloc(wr_ig_act,sizeof(gptr)*nc);
    int* ns;
    if (!na) return;
    wr_ig_act=na;
    ns=(int*)sys_realloc(wr_ig_sel,sizeof(int)*nc);
    if (!ns) return;
    wr_ig_sel=ns; wr_ig_cap=nc;
  }
  wr_ig_act[wr_ig_n]=active; wr_ig_sel[wr_ig_n]=sel; wr_ig_n++;
}

/* the selected literal of the clause, marked alone in g->tmp_resolvability_vec:
   a true literal, a ground one first, then a positive one; with no true literal
   the first without a value, else the first one */
static int wr_instgen_select(glb* g, gptr cl) {
  void* db=g->db; int len, i, best=-1, bestscore=-1, unk=-1;
  UNUSED(db);
  if (!wg_rec_is_rule_clause(db,cl)) return 0;
  len=wg_count_clause_atoms(db,cl);
  if (len<=1) return 0;
  for(i=0;i<len;i++) {
    int v=wr_instgen_lit_value(g,cl,i);
    if (v==1) {
      gint meta=wg_get_rule_clause_atom_meta(db,cl,i);
      int score=(wr_ground_term(g,wg_get_rule_clause_atom(db,cl,i)) ? 4 : 0)+(wg_atom_meta_is_neg(db,meta) ? 0 : 2);
      if (score>bestscore) { best=i; bestscore=score; }
    } else if (v==0 && unk<0) unk=i;
  }
  if (best<0) best=(unk>=0 ? unk : 0);
  for(i=0;i<len;i++) (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,(i==best ? 1 : 0));
  return best;
}

/* after a new model: the active clauses whose selected literal is false are
   given again with a new selected literal. Returns 2 on a proof, -1 on an error */
static int wr_instgen_reselect(glb* g) {
  void* db=g->db; int k, n=wr_ig_n;
  gint metablock[CLMETABLOCK_ELS];
  UNUSED(db);
  for(k=0;k<n;k++) {
    gptr acl=wr_ig_act[k], gcl, newact; int s=wr_ig_sel[k], t;
    if (s<0 || !acl) continue;
    if (!wg_rec_is_rule_clause(db,acl) || wg_count_clause_atoms(db,acl)<2) continue;
    if (wr_instgen_lit_value(g,acl,s)==1) continue; // still true
    gcl=wr_process_given_cl(g,acl,g->given_termbuf);
    if (!gcl || (gint)gcl==ACONST_TRUE || (gint)gcl==ACONST_FALSE) continue;
    t=wr_instgen_select(g,gcl);
    if (t==s || wr_instgen_lit_value(g,gcl,t)!=1) continue; // no other true literal
    wr_ig_sel[k]=-1;
    wr_calc_clause_meta(g,gcl,metablock);
    newact=wr_add_given_cl_active_list(g,gcl,metablock,1,g->active_termbuf,(g->tmp_resolvability_vec));
    if (!newact) { if (g->alloc_err) return -1; continue; }
    wr_ig_record(newact,t);
    if (g->instgen_dismatch) wr_ig_dismatch_alias(newact,acl); // the constraints stay with the clause
    if (g->instgen_drop_replaced) wr_ig_mark_replaced(acl); // the old record is no partner any more
    (g->stat_instgen_reselected)++;
    if ((g->instgen_strat)==5) { wr_ig5_put(newact,0,t); wr_ig5_gres=0; wr_ig5_gsel=t; }
    wr_resolve_binary_all_active(g,gcl,newact,(g->tmp_resolvability_vec));
    if ((g->proof_found) && wr_enough_answers(g)) return 2;
    if (g->alloc_err) return -1;
  }
  return 0;
}

int wr_genloop(glb* g) {
  void* db=g->db;
  gptr picked_given_cl_cand;
  gptr given_cl_cand; 
  gptr given_cl;  
  //gptr simp_given_cl=NULL;
  gptr given_cl_as_active=NULL;
  //int i;
  //gptr cl;
  //gint clmeta; 
  //int propres;
  gint given_cl_metablock[CLMETABLOCK_ELS];
  clock_t curclock;
  float run_seconds,run_dseconds,total_seconds,fullness; // passed_ratio
  int given_from_hyperqueue_flag,tmp,origlen,simplen;
  int demod_same=0; // demod_source 2: the pick did not change the picked clause
  int igsel=-1; // instgen 3: the selected literal of the given clause

#ifndef USE_RES_TERMS  
  gint ipassive;
  gint iactive;
  gptr activecl;
#endif  
  
#ifndef QUIET    
  wr_printf("========= rwr_genloop starting ========= \n");   
#endif  
  UNUSED(db);

  //wr_print_active_clauses(g);
  //printf("\n** clactivesubsume data from external:\n"); 
  //wr_show_clactivesubsume(r_kb_g(g));

  if (g->order_selftest) {
    wr_order_selftest(g);
    fflush(stdout);
    exit(0);
  }
  if (g->ti_selftest) {
    wr_ti_selftest(g);
    fflush(stdout);
    exit(0);
  }
  (g->run_start_clock)=clock();  
  (g->derived_overflow_timeout)=0;
  //clear_active_cl_list(); // ???
  wr_clear_all_varbanks(g);  
  // loop until no more passive clauses available
  g->proof_found=0;
  g->clqueue_given=CVEC_START;
  wr_ig_reset(); // instgen 3: the selected literals of the active clauses of this run
  if ((g->instgen_strat)==5) {
    // instgen 5: the queues of the resolvents, factors and paramodulants
    (g->ig5_clpick_queues)=wr_create_clpick_queues(g,4);
    (g->ig5_block_nr)=0; (g->ig5_ratio_counter)=0;
  } else (g->ig5_clpick_queues)=(gint)NULL;
  
  (g->stat_given_candidates)=0;
  (g->stat_given_used)=0;

  //wr_make_prop_file(g);
  //propres=wr_prop_solve_current(g);
  //if (propres==2) {
  //    return 0;
  //} 
  //wr_print_strat_flags(g);

  if (g->back_subsume) {
    if ((g->backsubsume_values) && (g->backsubsume_bytes)) {     
      // setup
      memset((g->backsubsume_values),0,(g->backsubsume_bytes));    
    }  
  }  

  if (g->queue_weight_limit) wr_qwl_reset(g);
  for(;;) {
    if (WR_AVATAR(g) && wr_avatar_pending(g)) {
      int branch=wr_avatar_update(g);
      if (branch) return branch>0 ? 0 : 2;
    }
    /*
    if (g->hardnesspref_strat) {
      (g->print_initial_given_cl)=1;
      (g->print_final_given_cl)=1;
      printf("(g->stat_given_candidates) %d\n",(g->stat_given_candidates));
      if ((g->stat_given_used)>200) break;
    }
    */

    //printf("\n %d %d %d %d\n",(g->queryfocus_strat), (g->res_shortarglen_limit),(g->negpref_strat),(g->pospref_strat));
    // first check time
    curclock=clock();
    run_seconds = (float)(curclock - (g->run_start_clock)) / CLOCKS_PER_SEC;
    run_dseconds = (float)(curclock - (g->run_start_clock)) / ((float)CLOCKS_PER_SEC / 10.0);
    total_seconds = (float)(curclock - (dbmemsegh(db)->allruns_start_clock)) / CLOCKS_PER_SEC;
    if ((g->max_run_seconds) && (run_seconds>(g->max_run_seconds))) return 2;
    if ((g->max_run_dseconds) && (run_dseconds>(g->max_run_dseconds))) return 2;
    if ((g->ground_sat) && !(g->ground_sat_exp) && !(g->ground_sat_input_only) && !(g->ground_sat_done) && wr_ground_sat_active(g)) {
      // the key ground_sat: the share of the slice of the run is kept for the
      // ground step after the loop (Reasoner/groundsat.c)
      double keep=(100.0-(double)(g->ground_sat))/100.0;
      if ((g->max_run_seconds) && run_seconds>keep*(double)(g->max_run_seconds)) { (g->stat_ground_sat_share_stops)++; return 2; }
      if ((g->max_run_dseconds) && run_dseconds>keep*(double)(g->max_run_dseconds)) { (g->stat_ground_sat_share_stops)++; return 2; }
      // a run without its own limit (one strategy, total_seconds): the share of the total limit
      if (!(g->max_run_seconds) && !(g->max_run_dseconds) && (g->max_seconds) &&
          total_seconds>keep*(double)(g->max_seconds)) { (g->stat_ground_sat_share_stops)++; return 2; }
    }
    if ((g->max_seconds) && (total_seconds>(g->max_seconds))) return 2;
    // stop after max_given given clauses with the return code of a time limit
    if ((g->max_given)>0 && (g->stat_given_used)>=(g->max_given)) return 2;
    if (g->max_run_dseconds) {
      if (g->max_run_dseconds) g->passed_ratio=(float)run_dseconds / (float)(g->max_run_dseconds);
      else g->passed_ratio=0; 
    } else {  
      if (g->max_run_seconds) g->passed_ratio=(float)run_seconds / (float)(g->max_run_seconds);
      else g->passed_ratio=0; 
    }
    
    //printf("\n run_seconds %f total_seconds %f (g->max_run_seconds) %d (g->max_seconds) %d g->passed_ratio %f\n",
    //  (float)run_seconds,total_seconds,(g->max_run_seconds),(g->max_seconds),g->passed_ratio);
    /*  
    printf("(g->pick_given_queue_ratio) %ld (g->res_shortarglen_limit) %ld (g->res_arglen_limit) %ld\n", 
      (g->pick_given_queue_ratio), (g->res_shortarglen_limit), (g->res_arglen_limit));
    printf("(g->stat_given_candidates) %ld (g->stat_para_derived_cl) %ld\n",
      (g->stat_given_candidates),(g->stat_para_derived_cl));  
    */  
    // change strategy for endgame
    /*
    if ((g->stat_given_used)>=1050) {
      printf("\n (g->stat_given_used) %d\n", (g->stat_given_used));
      (g->print_level_flag)=50;
    }
    */
    if (g->queue_weight_limit) wr_qwl_update(g,run_seconds,total_seconds);
    float endgcoeff=1.0;
    if ((g->instgen_strat) &&  (int)((g->queue_termbuf)[0])<(int)((g->queue_termbuf)[1]+1000000)) {
       return 1;
    } else if (((g->passed_ratio)>(0.9*endgcoeff)) && !(g->endgame_mode)) {
               //&& (g->max_run_seconds)>3) {
      if (g->print_given_interval_trace) {
        wr_printf("\nfork %d: passed time ratio %.2f",g->current_fork_nr,g->passed_ratio);
      }
      (g->res_arglen_limit)=1;           
      (g->endgame_mode)=1;
      (g->stat_given_candidates_at_endgame)=(g->stat_given_candidates);
      (g->stat_given_used_at_endgame)=(g->stat_given_used);
    } else if (((g->passed_ratio)>(0.85*endgcoeff)) &&  (g->res_shortarglen_limit)!=1) {
      if (g->print_given_interval_trace) {
        wr_printf("\nfork %d: passed time ratio %.2f",g->current_fork_nr,g->passed_ratio);
      }
      (g->res_shortarglen_limit)=1;
    } else if (((g->passed_ratio)>(0.7*endgcoeff)) && 
               (!(g->res_shortarglen_limit) || (g->res_shortarglen_limit)>2) ) {
      if (g->print_given_interval_trace) {
        wr_printf("\nfork %d: passed time ratio %.2f",g->current_fork_nr,g->passed_ratio);      
      }
      (g->res_shortarglen_limit)=2;
    } else if (((g->passed_ratio)>(0.5*endgcoeff)) &&  (g->pick_given_queue_ratio)!=100) {
      if (g->print_given_interval_trace) {
        wr_printf("\nfork %d: passed time ratio %.2f",g->current_fork_nr,g->passed_ratio);      
      }
      (g->pick_given_queue_ratio)=100;

      // exp_2
      /*
      if (!(g->hardnesspref_strat)) {
        (g->negpref_strat)=0;
        (g->pospref_strat)=0;
        (g->hardnesspref_strat)=1;
      }
      (g->posunitpara_strat)=1;
      */ 
    }    

#ifdef DEBUG
    wr_printf("wr_genloop for loop beginning queue is\n");
    //wr_show_clqueue(g);
    //printf("queue ended\n");
#endif     
    if (g->alloc_err) {
      wr_alloc_err(g,"Unhandled alloc_err detected in the main wr_genloop\n");
      return -1;
    }         
    //wr_show_clactive(g);
    //picked_given_cl_cand=wr_pick_given_cl(g,given_cl_metablock); 
    if ((g->unit_propagate) || (g->unit_backsubsume)) {
      // unit propagation of the units kept since the last pick
      wr_up_run(g);
      if (g->alloc_err) return -1;
      if ((g->proof_found) && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
    }
    given_from_hyperqueue_flag=0;  
    if ((g->instgen_strat)>=3 && (g->ground_sat)) {
      // instgen 3: the solver on the ground set, and the active clauses whose
      // selected literal is false in a new model get a new one
      int igr=wr_instgen_solver_check(g,0);
      if (igr==2) return 0;
      if (igr==1) {
        igr=wr_instgen_reselect(g);
        if (igr==2) return 0;
        if (igr<0) return -1;
      }
    }

    //if ((g->print_level_flag)==50) CP0;

    // back_demod: the kept rewritten clauses are picked first
    picked_given_cl_cand=((g->bd_queue) ? wr_bd_queue_pop(g) : NULL);
    if (picked_given_cl_cand!=NULL) {
      if (!wg_in_attached_kb(picked_given_cl_cand)) wr_calc_clause_meta(g,picked_given_cl_cand,given_cl_metablock);
    } else if ((picked_given_cl_cand=wr_pick_from_hyper_queue(g,(g->hyper_queue),given_cl_metablock))==NULL) {
      //printf("\ncandidate NOT from hyper_queue:\n");
      if ((g->instgen_strat)==5 && (g->ig5_clpick_queues)) {
        // instgen 5: instgen_ratio clauses of clpick_queues (the instances and the
        // input clauses) for each clause of ig5_clpick_queues (the resolvents);
        // when one side is empty, the other
        picked_given_cl_cand=NULL;
        if ((g->ig5_ratio_counter)>=(g->instgen_ratio)) {
          picked_given_cl_cand=wr_ig5_pick(g,given_cl_metablock);
          if (picked_given_cl_cand) { (g->ig5_ratio_counter)=0; (g->stat_ig5_given_res)++; }
        }
        if (!picked_given_cl_cand) {
          picked_given_cl_cand=wr_pick_from_clpick_queues(g,rotp(g,g->clpick_queues),given_cl_metablock);
          if (picked_given_cl_cand) { (g->ig5_ratio_counter)++; (g->stat_ig5_given_inst)++; }
        }
        if (!picked_given_cl_cand) {
          picked_given_cl_cand=wr_ig5_pick(g,given_cl_metablock);
          if (picked_given_cl_cand) { (g->ig5_ratio_counter)=0; (g->stat_ig5_given_res)++; }
        }
      } else
      picked_given_cl_cand=wr_pick_from_clpick_queues(g,rotp(g,g->clpick_queues),given_cl_metablock);
    } else {
      //printf("\ncandidate from hyper_queue:\n");
      given_from_hyperqueue_flag=1;
      (g->stat_given_candidates_hyper)++;
    }
    //if ((g->print_level_flag)==50) CP1;
    if (!picked_given_cl_cand && !(g->stat_given_candidates)) {
       if ((g->print_flag) && (g->print_runs)) wr_printf("No candidate clauses found.\n");
       if (wr_have_answers(g)) return 0;
       else return 2; // code for no candidates at all.
    }
    // given_kept_flag will now indicate whether to add to active list or not
    if (g->print_initial_given_cl) {    
      wr_printf("\n**** given candidate %d: ",(g->stat_given_candidates));
      if (g->print_flag) {
        //wr_print_clause_name_history(g,wr_get_history(g,picked_given_cl_cand));
        wr_print_clause(g,picked_given_cl_cand);               
      }  
    }       
    //if ((g->print_level_flag)==50) CP2;
    if (picked_given_cl_cand==NULL) {
      if ((g->instgen_strat)>=3 && (g->ground_sat)) {
        // instgen 3: the queue is empty: a solve on the whole ground set and
        // the selections checked against its model; new kept clauses continue
        // the loop
        int kept=(g->stat_kept_cl), igr=wr_instgen_solver_check(g,1);
        if (igr==2) return 0;
        if (igr==1) {
          igr=wr_instgen_reselect(g);
          if (igr==2) return 0;
          if (igr<0) return -1;
          if ((g->stat_kept_cl)>kept) continue;
        }
      }
      return 1;
    }
    if (WR_AVATAR(g) && !wr_avatar_pick(g,picked_given_cl_cand)) continue;
    if ((g->res_arglen_limit) && (wg_rec_is_rule_clause(db,picked_given_cl_cand))) {
      if (wr_count_cl_nonans_atoms(g,picked_given_cl_cand) > (g->res_arglen_limit)) {
        continue;
      }
    }
    if ((g->endgame_mode) && (wr_count_cl_nonans_atoms(g,picked_given_cl_cand)>1)) {
      continue;
    }
    //if ((g->print_level_flag)==50) CP3;
    (g->stat_given_candidates)++; //stats 
    if (wr_tautology_cl(g,picked_given_cl_cand)) {
      continue;
    }
    /*
    handling picked given_cl_cand:
      maybe should not happen: check if True or False: either drop or proof found
      demodulate, calculate and cut/subsume result with hash units:
        if True or subsumed, drop
        else if any of demod/calc/cut succeeds, create a fully new clause with history        
          and use that in the following
      fully subsume with active clauses: if subsumed, drop      
    */  
    if ((g->back_subsume) && !(g->endgame_mode) && wr_get_cl_backsubsumed(g,picked_given_cl_cand)) {
      //printf("\n given is blocked\n");
      continue;
    } else if (WR_BD_DEAD(g,picked_given_cl_cand)) {
      // a queue copy of an active clause that back_demod removed
      continue;
    } else if ((g->propagate) && wg_rec_is_blocked_clause(db,picked_given_cl_cand)) {     
      //printf("\n given is blocked\n");
      continue;      
    } else if ((g->up_index) && wr_up_unusable(g,picked_given_cl_cand)) {
      // made unusable by unit propagation: its shorter clause takes its place
      gptr r=picked_given_cl_cand; int steps=0;
      while(r && wr_up_unusable(g,r) && steps<64) { r=wr_up_get_repl(g,r); steps++; }
      if (!r || wr_up_unusable(g,r)) continue;
      picked_given_cl_cand=r;
    }
    origlen=wg_count_clause_atoms(db,picked_given_cl_cand);
    //if ((g->print_level_flag)==50) CP4;
    wr_process_given_cl_setupsubst(g,g->given_termbuf,1,1); // !!!!! new try      
    /*
    printf("\nbefore ");
    wr_print_clause(g,picked_given_cl_cand);
    printf("\nhardn ");
    wr_print_clause_hardnesses(g,picked_given_cl_cand);
    */
    if (!wg_in_attached_kb(picked_given_cl_cand)) { // never sort a shared kb clause in place
      wr_sort_cl(g, picked_given_cl_cand);
    }
    /*
    printf("\nafter ");
    wr_print_clause(g,picked_given_cl_cand);
    printf("\n");
    */
    //if ((g->print_level_flag)==50) CP5;
    // demod_source 2: the picked clause is a filed demodulator itself; it
    // must not rewrite itself (into s=s) at the pick
    if ((g->demod_source)==2) {
      (g->rewrite_self)=picked_given_cl_cand;
      given_cl_cand=wr_simplify_cl(g, picked_given_cl_cand, given_cl_metablock);
      (g->rewrite_self)=NULL;
      demod_same=(given_cl_cand==picked_given_cl_cand);
    } else {
      given_cl_cand=wr_simplify_cl(g, picked_given_cl_cand, given_cl_metablock);
    }
    if (g->pick_full_simplify) {
      // the simplification repeated until nothing changes (at most 8 rounds)
      gptr prevcl=picked_given_cl_cand;
      int rounds=0;
      while (given_cl_cand!=NULL && given_cl_cand!=prevcl && rounds<8 &&
             !(g->proof_found) && !(g->alloc_err)) {
        prevcl=given_cl_cand;
        if ((g->demod_source)==2) (g->rewrite_self)=picked_given_cl_cand;
        given_cl_cand=wr_simplify_cl(g, prevcl, given_cl_metablock);
        (g->rewrite_self)=NULL;
        rounds++;
        if (given_cl_cand!=prevcl) (g->stat_pick_rounds)++;
      }
    }
    //if ((g->print_level_flag)==50) CP6;
    //wr_print_cl_literals_meta(g, picked_given_cl_cand);
    //wg_print_record(db,picked_given_cl_cand);
    wr_process_given_cl_cleanupsubst(g);   
    //if ((g->print_level_flag)==50) CP7;
    if (given_cl_cand==NULL) {
      //printf("\nwr_simplify_cl returned null for given_cl_cand\n");
      if (g->alloc_err) return -1;
      else if (g->proof_found) {
#ifdef DEBUG
        wr_printf("\nproof found, returning 0\n");
#endif         
        if (wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
        else { continue; }
      }
      // otherwise the candidate was subsumed or otherwise useless
      continue; 
    }   
    if (wr_tautology_cl(g,given_cl_cand)) {
      continue;
    }
    simplen=wg_count_clause_atoms(db,given_cl_cand);
    if (!wg_in_attached_kb(given_cl_cand)) { // kb clause metas were stored at build time
      wr_calc_clause_meta(g,given_cl_cand,given_cl_metablock);
    }
    // -- check part 1 starts ---
    if ((gint)given_cl_cand==ACONST_FALSE) {
      wr_printf("\ngiven_cl_cand is ACONST_FALSE\n");
      continue;
    }
    if ((gint)given_cl_cand==ACONST_TRUE) {
      wr_printf("\ngiven_cl_cand is ACONST_TRUE\n");
      continue;
    }
    tmp=wr_prop_truefalsity_clause(g,given_cl_cand);
    if (tmp==1) {        
      continue;
    } else if (tmp==(0-1)) {       
      g->proof_found=1;
      g->proof_history=wr_get_history(g,given_cl_cand);
      wr_register_answer(g,NULL,g->proof_history);
      if (wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
      else { continue; }  
    }     
    // -- check part 1 ends ---

    if (WR_AVATAR(g)) wr_avatar_context(g,given_cl_cand,NULL);
    // instgen 3: no subsumption of the picked clause (as iProver: inst_subs_given false)
    if (!(g->endgame_mode) && (g->instgen_strat)<3 && wr_given_cl_subsumed(g,given_cl_cand,given_cl_metablock)) {      
#ifdef DEBUG
      wr_printf("\ngiven cl is subsumed\n");
#endif    
      (g->stat_given_subsumed)++;
      continue;
    }
    if (WR_AVATAR(g)) {
      int split=wr_avatar_split(g,given_cl_cand);
      if (split<0) return 2;
      if (split>0) continue;
    }
    // clause_split 3: a picked clause with two or more parts is replaced by the clause of
    // names and the definition clauses of new names, which go to the pick queues
    if ((g->clause_split)==3 && wr_csplit_store(g,given_cl_cand)) continue;
    // ground_join: a picked positive unit equation whose sides join in every
    // order of its variables (Reasoner/gjoin.c) is redundant
    if (g->ground_join) {
      if (wr_gj_test(g,given_cl_cand,picked_given_cl_cand,0)) continue;
      if (g->alloc_err) return -1;
    }
    if (g->arith_instantiation && g->use_comp_funs_strat &&
        g->use_comp_arithmetic && g->have_nonground_arithmetic &&
        g->stat_arithinst_probes < g->arith_inst_global_limit) {
      wr_generate_arith_instances(g,given_cl_cand);
      if (g->alloc_err) return -1;
      if (g->proof_found && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
    }
    given_cl=wr_process_given_cl(g,given_cl_cand,g->given_termbuf); 
    if (given_cl==NULL) {
      if (g->alloc_err) return -1;
      continue; 
    }  
    // -- check part 2 starts ---
    if ((gint)given_cl==ACONST_FALSE) {
      //printf("\ngiven cl is ACONST_FALSE\n");
      continue;
    }
    if ((gint)given_cl==ACONST_TRUE) {
      //printf("\ngiven cl is ACONST_TRUE\n");
      continue;
    }

    // -- check part 2 ends ---
#ifdef RECORD_HISTORY_ORDER
    wr_set_history_record_given_order(g,
      rotp(g,wr_get_history(g,given_cl)));  
#endif   
    //if ((g->stat_given_used)>119) exit(0);
    if (g->print_final_given_cl) {
      wr_printf("\n*** given %d: ",(g->stat_given_used));
      wr_print_clause(g,given_cl);   
    } else if (g->print_given_interval_trace) {
      if ((g->stat_given_used)>=10000 &&
          (g->stat_given_used)%(GIVEN_INTERVAL_TRACE*10)==0 && (g->stat_given_used)) {        
        wr_printf("\nfork %d: %d given",g->current_fork_nr,(g->stat_given_used));
        if (((g->queue_termbuf)[1]-1) > 0) {
          fullness=((float)((g->queue_termbuf)[1]-1) / (float)((g->queue_termbuf)[0])); 
          wr_printf(" filled %.0f%% ",100*fullness);
        }
      } else if ((g->stat_given_used)<10000 &&
                (g->stat_given_used)%GIVEN_INTERVAL_TRACE==0 && (g->stat_given_used)) {        
        wr_printf("\nfork %d: %d given",g->current_fork_nr,(g->stat_given_used));
        if (((g->queue_termbuf)[1]-1) > 0) {
          fullness=((float)((g->queue_termbuf)[1]-1) / (float)((g->queue_termbuf)[0])); 
          wr_printf(" filled %.0f%% ",100*fullness);
        }
      }
    }
    //if ((g->stat_given_used)>233) return; //223
    //printf("\nmetablock2 %d %d %d %d \n",*given_cl_metablock,*(given_cl_metablock+1),*(given_cl_metablock+2),*(given_cl_metablock+3));
    // optionally do backsubsumption
    if (!(g->endgame_mode) && (g->back_subsume) && (g->instgen_strat)<3) wr_given_cl_backsubsume(g,given_cl,given_cl_metablock);
    // calculate resolvability: (g->tmp_resolvability_vec)

    // instgen 2: every literal takes part in the pairs of the instances;
    // instgen 3: one literal, true in the model
    if (given_from_hyperqueue_flag) {
      wr_calc_clause_resolvability(g,given_cl,((g->instgen_strat)>=2 && (g->instgen_strat)!=5),1);
    } else {
      wr_calc_clause_resolvability(g,given_cl,((g->instgen_strat)>=2 && (g->instgen_strat)!=5),0);
    }  
    igsel=-1;
    if ((g->instgen_strat)==5 && (g->ground_sat) && !given_from_hyperqueue_flag) {
      // instgen 5: the strategy's literals for resolution, the model's literal
      // for the instances; the index gets both
      int li, ln=(wg_rec_is_rule_clause(db,given_cl) ? wg_count_clause_atoms(db,given_cl) : 1);
      unsigned long rm=0;
      for(li=0;li<ln && li<64;li++) if (ln==1 || (g->tmp_resolvability_vec)[li+1]) rm|=(1UL<<li);
      igsel=wr_instgen_select(g,given_cl);
      for(li=0;li<ln && ln>1;li++)
        if (li==igsel || (li<64 && ((rm>>li)&1UL))) (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,li+1,1);
      wr_ig5_gres=rm; wr_ig5_gsel=igsel;
    } else if ((g->instgen_strat)>=3 && (g->ground_sat) && !given_from_hyperqueue_flag) igsel=wr_instgen_select(g,given_cl);
    if (g->print_initial_given_cl) {
      wr_print_clause_resolvability(g,given_cl);
    }  

    /*
    printf("\nresolvability ");
    wr_print_clause_resolvability(g,given_cl);
    printf("\nhardnesses    ");
    wr_print_clause_hardnesses(g,given_cl); 
    printf("\n");
    */
    if (given_from_hyperqueue_flag) {
      // make an active clause from partial hyper
      //printf("\n from hyperqueue\n");
      wr_process_given_cl_setupsubst(g,g->active_termbuf,2,0); 
      given_cl_as_active=wr_build_calc_cl(g,given_cl);      
      wr_process_given_cl_cleanupsubst(g); 
      if (given_cl_as_active==NULL) {
        if (g->alloc_err) return -1;
        continue; 
      }        
    } else { //if (!(g->endgame_mode)) {
      // add to active list
      //printf("\n from normal queue\n");
      // demod_source 2: the picked clause was filed when it was kept; a
      // clause that the pick changed is a new clause and is filed now
      if ((g->demod_source)==2) {
        (g->demod_skip_active)=demod_same;
        given_cl_as_active=wr_add_given_cl_active_list(g,given_cl,given_cl_metablock,1,
                                      g->active_termbuf,(g->tmp_resolvability_vec));
        (g->demod_skip_active)=0;
      } else {
        given_cl_as_active=wr_add_given_cl_active_list(g,given_cl,given_cl_metablock,1,
                                      g->active_termbuf,(g->tmp_resolvability_vec));
      }
    //printf("\nmetablock3 %d %d %d %d \n",*given_cl_metablock,*(given_cl_metablock+1),*(given_cl_metablock+2),*(given_cl_metablock+3));
    }
    if (given_cl_as_active==NULL) {
      if (g->alloc_err) return -1;
      continue; 
    }    
    if ((g->back_demod) && !given_from_hyperqueue_flag) {
      // back_demod: the active copy is filed in the index of the active terms
      wr_bdi_insert(g,given_cl_as_active);
    }
    if (igsel>=0) wr_ig_record(given_cl_as_active,igsel);
    if ((g->instgen_strat)==5 && igsel>=0) wr_ig5_put(given_cl_as_active,wr_ig5_gres,igsel);
    if ((g->ground_sat) && ((g->ground_inst_kind) || (g->ground_inst_budget_on))) {
      // the key ground_inst_kind: a given clause is grounded again with the
      // limits of an active clause
      int gres;
      (g->ground_kind)=GROUND_KIND_ACTIVE;
      gres=wr_cl_create_propinst(g,given_cl_as_active);
      (g->ground_kind)=-1;
      if (gres==2 && (g->proof_found) && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
    }
    if ((g->unit_propagate) || (g->unit_backsubsume)) {
      // the picked clause leaves the queues; its active copy can be cut
      if (!wr_up_mark(g,picked_given_cl_cand)) { wr_alloc_err(g,"could not mark a picked clause for unit propagation"); return -1; }
      wr_up_register(g,given_cl_as_active);
    }
    if (simplen!=origlen && simplen==2) {
      // insert the active copy: given_cl lies in given_termbuf, which is
      // reused for the next given clause
      wr_add_cl_to_doublehash(g,given_cl_as_active);
    } else if (simplen==2 && given_cl_cand!=picked_given_cl_cand &&
               (((g->double_cut_exact)&1) || (g->double_cut_pick_match))) {
      // double_cut_exact bit 1, double_cut_pick_match: a binary changed at the
      // same length (a rewrite) is filed in its new form; an unchanged pick
      // was filed when it was kept
      wr_add_cl_to_doublehash(g,given_cl_as_active);
      (g->stat_dc_filed_rewritten)++;
    }  
     
    // back_demod: the given unit equation rewrites the active clauses before
    // the inferences (also with prohibit_nested_para; not in the end game)
    if ((g->back_demod) && (g->use_equality) && !(g->endgame_mode) && !(g->sel_counting) &&
        !given_from_hyperqueue_flag) {
      if (wr_back_demod_given(g,given_cl,given_cl_as_active)) {
        if ((g->proof_found) && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
        if (g->alloc_err) return -1;
      }
      if ((g->proof_found) && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
      if (g->alloc_err) return -1;
    }
    if (g->unit_resulting_resolution) {
      wr_urr_generate(g,given_cl_as_active);
      if (g->alloc_err) return -1;
      if (g->proof_found && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
    }
    // do factorizations with the given clause
    // instgen 3: no factoring (the ground solver takes the place of the factors)
    if (((g->instgen_strat)<3 || (g->instgen_strat)==5) && (!(g->hyperres_strat) || (g->relaxed_hyperres_strat) || wr_hyperres_satellite_cl(g,given_cl))) {
      wr_factor(g,given_cl,given_cl_as_active);
    }  
    if (g->alloc_err) return -1;
    // resolve with equality reflexive atom X=X

    if (g->use_equality) {
      wr_resolve_equality_reflexive(g,given_cl,given_cl_as_active); 
    }      
    if ((g->proof_found) && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
    if (g->alloc_err) return -1;  

    // do all resolutions with the given clause
    // normal case: active loop is done inside the wr_resolve_binary_all_active    
    /*
    if (g->endgame_mode) {
      printf("endgame given_cl ");
      wr_print_clause(g,given_cl);
      printf("\n");
    }
    */
    wr_resolve_binary_all_active(g,given_cl,given_cl_as_active,(g->tmp_resolvability_vec)); 
    if ((g->proof_found) && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
    if (g->alloc_err) return -1;        
    // next one blocks para for endgame
    //
    // SWW
    /*
     if ((g->res_arglen_limit) && !(g->res_strict_arglen_limit) && (g->res_arglen_limit)<2) {
      continue;
    } 
    */
    /*
    if ((g->res_arglen_limit) && !(g->res_strict_arglen_limit) && (g->res_arglen_limit)<2) {
      continue;
    }       
    */


    if ((g->use_equality) && (!(g->rewrite_only_strat))) {  
      if (!(g->endgame_mode) && 
          (!(g->prohibit_nested_para) || (wr_get_cl_history_tag(g,given_cl)!=WR_HISTORY_TAG_PARA)) ) {
        wr_paramodulate_from_all_active(g,given_cl,given_cl_as_active,(g->tmp_resolvability_vec));    
        if ((g->proof_found) && wr_enough_answers(g)) {
          if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue;
          //printf("\nrgenloop processing proof found by wr_paramodulate_from_all_active\n");
          return 0;
        }  
        if (g->alloc_err) return -1;                  
        wr_paramodulate_into_all_active(g,given_cl,given_cl_as_active,(g->tmp_resolvability_vec));    
        if ((g->proof_found) && wr_enough_answers(g)) { if (WR_AVATAR(g) && wr_avatar_conflicted(g)) continue; return 0; }
        if (g->alloc_err) return -1;          
      }      
    }       
  }
  // loop ended: either nothing to do or timeout
  if (wr_have_answers(g)) {
    return 0;
  } else { 
    //printf("\nnot found\n");   
    return 1;      
  }
}  


gptr wr_pick_given_cl(glb* g, gptr given_cl_metablock) {
  gptr cl;
  int next;
  
#ifdef DEBUG  
  wr_printf("picking cl nr %d as given\n",g->clqueue_given);
#endif  
  //if (g->clqueue_given>=4) exit(0);
  // first try stack
#ifdef DEBUG  
  wr_printf("trying stack\n");
#endif  

#ifdef DEBUG  
  wr_printf("trying priority queue:\n");
  //wr_print_priorqueue(g,rotp(g,g->clpickpriorqueue));
#endif
  // then try priority queue
  if ((g->pick_given_queue_ratio_counter)<(g->pick_given_queue_ratio)) {
    cl=wr_pick_priorqueue(g, rotp(g,(g->clpickpriorqueue)));
    if (cl!=NULL) {     
      (g->pick_given_queue_ratio_counter)++;
      //printf("\n**** prior *******\n");
      return cl;
    } 
  } else {
    (g->pick_given_queue_ratio_counter)=0;
  }
#ifdef DEBUG  
  wr_printf("trying queue\n");
#endif
  // then try queue
  next=CVEC_NEXT(rotp(g,g->clqueue));
  if (next>(g->clqueue_given)) {
    cl=(gptr)((rotp(g,g->clqueue))[g->clqueue_given]);           
    ++(g->clqueue_given); 
    if (!wg_in_attached_kb(cl)) { // kb clause metas were stored at build time
      wr_calc_clause_meta(g,cl,given_cl_metablock);
    }
    return cl;
  }
  // fndidates for given found 
  return NULL;
}



/*

  buf: new clause will be built in buf: if NULL, wg_create_raw_record used
       standard value to pass for buf is g->given_termbuf

*/

gptr wr_process_given_cl(glb* g, gptr given_cl_cand, gptr buf) {  
  gptr given_cl; 

#ifdef DEBUG
  void* db=g->db;
  wr_printf("\nwr_process_given_cl called with \n");
  wr_printf("int %d type %d\n",(int)given_cl_cand,(int)(wg_get_encoded_type(db,given_cl_cand)));
  wr_print_record(g,given_cl_cand);
  wr_printf("\n");
  wr_print_clause(g,given_cl_cand);  
  wr_printf("\n");
#endif    
#ifdef DEBUG
  wr_printf("\nwr_process_given_cl to do wr_process_given_cl_setupsubst \n");
#endif  
  wr_process_given_cl_setupsubst(g,buf,1,1);
#ifdef DEBUG
  wr_printf("\nwr_process_given_cl to do wr_build_calc_cl \n");
#endif   
  if (g->endgame_mode) (g->build_rewrite)=0; 
  given_cl=wr_build_calc_cl(g,given_cl_cand);
  if (!given_cl) return NULL;
#ifdef DEBUG
  wr_printf("\nwr_process_given_cl got a given_cl \n");
  wr_print_clause(g,given_cl); 
  wr_printf("\n");
#endif    

  // -- check 3 starts --
  if ((gint)given_cl==ACONST_FALSE) {
    //printf("\nrebuilt as false\n");
    return given_cl;
  } 
  if ((gint)given_cl==ACONST_TRUE) {
    //printf("\nrebuilt as true\n");
    return (gptr)ACONST_TRUE;
  } 
  if (given_cl==NULL) {
    //printf("\nrebuilt as NULL\n");
    return given_cl;
  }
  //printf("\nrebuilt as \n");
  //wr_print_record(g,given_cl);
  //wr_print_clause(g,given_cl);    
  
  // -- check 3 ends --

  wr_process_given_cl_cleanupsubst(g);
  if (given_cl==NULL) return NULL; // could be memory err  
  //wr_print_varbank(g,g->varbanks);
#ifdef DEBUG
  wr_printf("\nrebuilt as \n");
  wr_print_record(g,given_cl);
  wr_printf("\n");
  wr_print_clause(g,given_cl);  
  wr_printf("\n");
#endif  
  return given_cl;
} 

/*
  if subsflag==0, do not add to active subsumption structures (used for query focus)
*/

gptr wr_add_given_cl_active_list(glb* g, gptr given_cl, gptr given_cl_metablock, 
    int subsflag, gptr build_buffer, cvec resolvability) {  
  gptr active_cl;
  int hashadded;

#ifdef DEBUG
  void* db=g->db;
  wr_printf("\nwr_add_given_cl_active_list called with \n");
  wr_printf("int %d type %d\n",(int)given_cl,(int)(wg_get_encoded_type(db,given_cl)));
  wr_printf("\nwg_rec_is_fact_clause(db,rec): %d \n",wg_rec_is_fact_clause(g->db,given_cl));
  wr_printf("\nwg_count_clause_atoms(db,clause): %d \n",wg_count_clause_atoms(g->db,given_cl));
  wr_print_record(g,given_cl);
  wr_printf("\n");
  wr_print_clause(g,given_cl);  
  wr_printf("\n");
#endif          
  wr_process_given_cl_setupsubst(g,build_buffer,2,0); 
  active_cl=wr_build_calc_cl(g,given_cl);
  if (!active_cl) return NULL;
  wr_process_given_cl_cleanupsubst(g); 
  if (active_cl==NULL) return NULL; // could be memory err
  if (WR_AVATAR(g)) wr_avatar_active(g,active_cl);
#ifdef DEBUG
  wr_printf("\nwr_add_given_cl_active_list generated for storage \n");
  wr_printf("int %d type %d\n",(int)given_cl,(int)(wg_get_encoded_type(db,active_cl)));
  wr_print_record(g,active_cl);
  wr_printf("\n");
  wr_print_clause(g,active_cl);
  wr_printf("\n");
#endif    
  // add to a list of all active clauses
 
  if ((g->clactive)!=(gint)NULL) {
#ifdef DEBUG  
    wr_printf("\npushing to clactive pos %d\n",(int)((rotp(g,g->clactive))[1]));    
#endif     
    (g->clactive)=rpto(g,wr_cvec_push(g,rotp(g,(g->clactive)),(gint)active_cl));
  }  
  // add ground units to unithash  
  if (1) {  //(subsflag) {
    // only add to active subsumption structures if subsflag==1 (ie not for queryfocus big sos list)
    hashadded=wr_add_cl_to_active_unithash(g,active_cl);
    if (!hashadded && subsflag && (g->clactivesubsume)!=(gint)NULL) {    
#ifdef USE_LIT_HASH64
      gint fsipos=CVEC_NEXT(rotp(g,(g->clactivesubsume))); // position of this meta block
#endif
  #ifdef DEBUG  
      wr_printf("\npushing to clactivesubsume pos %d\n",(int)((rotp(g,g->clactivesubsume))[1]));
  #endif  
      (g->clactivesubsume)=rpto(g,wr_cvec_push(g,rotp(g,(g->clactivesubsume)),given_cl_metablock[0]));
      (g->clactivesubsume)=rpto(g,wr_cvec_push(g,rotp(g,(g->clactivesubsume)),given_cl_metablock[1]));
      (g->clactivesubsume)=rpto(g,wr_cvec_push(g,rotp(g,(g->clactivesubsume)),given_cl_metablock[2]));
      (g->clactivesubsume)=rpto(g,wr_cvec_push(g,rotp(g,(g->clactivesubsume)),given_cl_metablock[3]));
      (g->clactivesubsume)=rpto(g,wr_cvec_push(g,rotp(g,(g->clactivesubsume)),given_cl_metablock[4]));
      (g->clactivesubsume)=rpto(g,wr_cvec_push(g,rotp(g,(g->clactivesubsume)),
          rpto(g,(gint)active_cl))); 
#ifdef USE_LIT_HASH64
      wr_fsi_insert(g,active_cl,fsipos);
#endif
      //printf("\n cl offset stored in (g->clactivesubsume): %ld", rpto(g,(gint)active_cl));     
    }  
  }
  //wr_show_clactivesubsume(g);

  //  store neg and pos preds to hash_neg/pos_atoms and store para terms 
  wr_cl_store_res_terms(g,active_cl,resolvability);
  if (g->unit_resulting_resolution) wr_urr_index_clause(g,active_cl);
  if (!(g->endgame_mode) && (g->use_equality) && (g->use_equality_strat)) {   
    wr_cl_store_para_terms(g,active_cl,resolvability);
  } 
  (g->stat_given_used)++;  // stats   
  return active_cl;
} 


int wr_add_cl_to_active_unithash(glb* g, gptr cl) {
  void* db;
  int len;
  gint clmeta;
  gptr xatom;
  gint hash;  
  int ruleflag;

  db=g->db;   
  UNUSED(db);
 
  ruleflag=wg_rec_is_rule_clause(db,cl);
  if (ruleflag) len = wg_count_clause_atoms(db, cl);
  else len=1;
#ifdef DEBUGHASH
  wr_printf("\nwr_add_cl_to_active_unithash:\n");
  wr_print_clause(g,cl);
  wr_printf("\nlen %d ruleflag %d\n",len,ruleflag);
#endif
  if (len==1) { 
    if (ruleflag) {
      xatom=rotp(g,wg_get_rule_clause_atom(db,cl,0));        
      clmeta=wg_get_rule_clause_atom_meta(db,cl,0);
      // unit_tree_units 2: every active unit enters its unit tree (ground or not)
      if ((g->unit_tree_units)==2 && ((g->unit_cut_match) || (g->unit_subsume_match) || (g->pick_full_simplify)))
        wr_ucm_insert(g,cl,xatom,wg_atom_meta_is_neg(db,clmeta) ? 1 : 0);
/* 
#ifdef DEBUGHASH
      printf("\nNB! NB! len==1, is rule clause, meta: %ld, is ground: %d\n",
        clmeta,wg_atom_meta_is_ground(db,clmeta));
#endif      
*/
      if (!wg_atom_meta_is_ground(db,clmeta)) return 0;
    } else {
      // not a rule clause
      xatom=cl; 
      if ((g->unit_tree_units)==2 && ((g->unit_cut_match) || (g->unit_subsume_match) || (g->pick_full_simplify)))
        wr_ucm_insert(g,cl,xatom,0);
      //xatom=encode_record(db,cl);           
    }   
    hash=wr_lit_hash_unit(g,rpto(g,xatom),wr_lit_hash(g,rpto(g,xatom))); // the hash of the unit tables
    //printf("\nhash for storing is %d\n",(int)hash);
    if (ruleflag && wg_atom_meta_is_neg(db,clmeta)) {
      //printf("\nneg\n");
      wr_push_termhash(g,rotp(g,g->hash_neg_active_groundunits),hash,xatom,cl);
      //wr_print_termhash(g,rotp(g,g->hash_neg_groundunits));
    } else {
      //printf("\npos\n");
      wr_push_termhash(g,rotp(g,g->hash_pos_active_groundunits),hash,xatom,cl); 
      //wr_print_termhash(g,rotp(g,g->hash_pos_groundunits));
    }    
/*
#ifdef DEBUGHASH    
    wr_printf("\ng->hash_neg_active_groundunits after adding:");      
    wr_print_termhash(g,rotp(g,g->hash_neg_active_groundunits));
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_neg_groundunits));
    wr_printf("\ng->hash_pos_active_groundunits after adding:");   
    wr_print_termhash(g,rotp(g,g->hash_pos_active_groundunits));   
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_pos_groundunits));
#endif
*/
    return 1;
  }
  return 0;
}

void wr_process_given_cl_setupsubst(glb* g, gptr buf, gint banknr, int reuseflag) {
  g->build_rewrite=0;   // default is no rewriting during building
  g->build_subst=0;     // subst var values into vars
  g->build_calc=0;      // do fun and pred calculations
  g->build_dcopy=0;     // copy nonimmediate data (vs return ptr)
  //g->build_buffer=NULL; // build everything into tmp buffer (vs main area)
  if (reuseflag && buf!=NULL) buf[1]=2; // reuse given_termbuf
  g->build_buffer=buf;
  g->build_rename=1;   // do var renaming
  g->build_rename_maxseenvnr=-1; // tmp var for var renaming
  g->build_rename_vc=0;    // tmp var for var renaming 
  g->build_rename_banknr=banknr; // nr of bank of created vars
  // points to bank of created vars
  g->build_rename_bank=(g->varbanks)+((g->build_rename_banknr)*NROF_VARSINBANK);  
  g->tmp_unify_vc=((gptr)(g->varstack))+1;
}

void wr_process_given_cl_cleanupsubst(glb* g) {
  
  wr_clear_varstack(g,g->varstack);
  //for(i=0;i<g->build_rename_vc;i++) {
  //  (g->build_rename_bank)[i]=UNASSIGNED;
  //}  
}  



#ifdef __cplusplus
}
#endif
