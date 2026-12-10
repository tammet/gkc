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

 /** @file derive.c
 * Clause derivation functions.  
 */

/* ====== Includes =============== */


#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"  
#include "../Db/dballoc.h"  // for ACONST_TRUE/FALSE

/* ====== Private defs =========== */

#define HARD_DEPTH_LIMIT 10000
#define HARD_SIZE_LIMIT 10000

//#define NONLENGTHENING_ONLY

//#define GLOBALUNITS

//#define DEBUG
//#undef DEBUG
//#define DEBUGHASH


/* ====== Private headers ======== */

/* ====== Functions ============== */


/*
  Literal hashes of a derived clause. wr_derived_cl_cut_and_subsume computes
  wr_lit_hash of each literal of the half-built clause and keeps the pairs
  (atom, hash) in lithash_atoms and lithash_vals. The removal of cut literals
  and of strong duplicates keeps the order of the other literals, and the
  final clause copies the atoms in that order without a renaming of the
  variables. So wr_lithash_final finds the hash of each literal of the final
  clause, and the final steps need not compute it again.
*/

int wr_lithash_reserve(glb* g, int n) {
  gint *atoms, *vals, *final;
  int size;

  if (n<=(g->lithash_size)) return 1;
  size=(n<16 ? 16 : 2*n);
  atoms=sys_realloc(g->lithash_atoms,size*sizeof(gint));
  if (atoms==NULL) return 0;
  (g->lithash_atoms)=atoms;
  vals=sys_realloc(g->lithash_vals,size*sizeof(gint));
  if (vals==NULL) return 0;
  (g->lithash_vals)=vals;
  final=sys_realloc(g->lithash_final,size*sizeof(gint));
  if (final==NULL) return 0;
  (g->lithash_final)=final;
  (g->lithash_size)=size;
  return 1;
}

/* the hashes of the rpos literals of rptr by position, or NULL if unknown */

static gint* wr_lithash_final(glb* g, gptr rptr, int rpos) {
  int i, j=0;
  gint atom;

  for(i=0;i<rpos;i++) {
    atom=rptr[(i*LIT_WIDTH)+LIT_ATOM_POS];
    while (j<(g->lithash_n) && (g->lithash_atoms)[j]!=atom) j++;
    if (j>=(g->lithash_n)) return NULL;
    (g->lithash_final)[i]=(g->lithash_vals)[j];
    j++;
  }
  return g->lithash_final;
}

/*
  The weight check of the final steps, run on the half-built clause before
  the history record and the final clause are built. Only factoring and
  paramodulation call it: they have no double cut, which can lower the
  weight of a resolvent before the late check. wr_derived_weight_check reads
  the fill level of queue_termbuf, which is lower here than after the copy;
  a higher fill level only adds reasons to drop. So a clause dropped here
  would be dropped by the late check as well, and a clause kept here goes
  the old way: copy, history record, late check. Returns 1 if dropped.
*/

/*
  GKC_WEIGHT_DROP_PLACE (compile time): where the weight
  rules drop a derived clause.
  0 (default): after the cuts, the duplicate removal and (for resolution)
    the double cut, at the late check in wr_process_derived_final, and in
    the early drop of factoring and paramodulation.
  1: in addition, right after the build of the half-built clause (with its
    merge of equal literals and its tautology test), before the unit cut,
    the unit subsumption and the strong cut: the present weight rules and,
    with queue_weight_limit, the queue limit. The later checks stay.
*/

#ifndef GKC_WEIGHT_DROP_PLACE
#define GKC_WEIGHT_DROP_PLACE 0
#endif

#if GKC_WEIGHT_DROP_PLACE==1
/*
  The weight rules on the half-built clause before the cuts. h1, h2: the
  parents that give the queue block. Returns 1 if dropped.
*/

static int wr_derived_weight_drop_precut(glb* g, gptr rptr, int rpos,
                                         int wxatomnr, int wyatomnr, gptr h1, gptr h2) {
  int i, ansnr=0, weight, size, depth, length, ruleflag;
  double avg;

  if ((g->hyperres_strat) || (g->print_derived_cl) || (g->print_derived)) return 0;
  for(i=0;i<rpos;i++) {
    if (wr_answer_lit(g,rptr[(i*LIT_WIDTH)+LIT_ATOM_POS])) ansnr++;
  }
  if (ansnr) return 0; // the final steps may register an answer
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);
  weight=wr_calc_lits_weight(g,ruleflag,rptr[LIT_ATOM_POS],rptr,rpos,&size,&depth,&length);
  if (!wr_derived_weight_check(g,g->avg_kept_weight,weight,size,depth,length,
                               wxatomnr,wyatomnr)) {
    (g->stat_weight_discarded_cl)++;
  } else if ((g->queue_weight_limit) && (g->qwl_active) &&
             wr_qwl_drop_weight(g,wr_qwl_block_from_parents(g,h1,h2),weight,length)) {
    (g->stat_queue_limit_dropped)++;
    if ((g->queue_weight_limit)==4) {
      avg=(g->avg_kept_weight);
      avg+=(weight-avg)/((g->stat_kept_cl)+(g->stat_queue_limit_dropped)+1);
      (g->avg_kept_weight)=avg;
    }
  } else {
    return 0;
  }
  // as the early drop: stat_built_cl and the clause id of the skipped
  // history record
  ++(g->stat_built_cl);
  if (g->store_history) (g->local_clid_next)++;
  return 1;
}
#endif

static int wr_derived_weight_drop_early(glb* g, gptr rptr, int rpos, int ruleflag,
                                        int wxatomnr, int wyatomnr) {
  int i, ansnr=0, weight, size, depth, length;

  // the final steps send these clauses past the weight check or print them
  if ((g->hyperres_strat) || (g->print_derived_cl) || (g->print_derived)) return 0;
  for(i=0;i<rpos;i++) {
    if (wr_answer_lit(g,rptr[(i*LIT_WIDTH)+LIT_ATOM_POS])) ansnr++;
  }
  if (ansnr==rpos) return 0; // an answer: the final steps register it
  weight=wr_calc_lits_weight(g,ruleflag,rptr[LIT_ATOM_POS],rptr,rpos,&size,&depth,&length);
  if (wr_derived_weight_check(g,g->avg_kept_weight,weight,size,depth,length,
                              wxatomnr,wyatomnr)) {
    // kept: the final clause has the same literals, so the final steps reuse
    // these values instead of computing them again
    (g->early_weight)[0]=weight;
    (g->early_weight)[1]=size;
    (g->early_weight)[2]=depth;
    (g->early_weight)[3]=length;
    (g->early_weight_known)=1;
    return 0;
  }
  (g->stat_weight_discarded_cl)++;
  // stat_built_cl counts the clauses that reach the final build or this
  // early weight check, as in the order before the check moved
  ++(g->stat_built_cl);
  // the skipped history record would have taken a clause id
  if (g->store_history) (g->local_clid_next)++;
  return 1;
}

/*
  The half-built clause of a derived clause is built in derived_termbuf. When
  it does not fit, wr_alloc_from_cvec sets derived_build_overflow instead of
  an allocation error, the build returns WG_ILLEGAL, and the caller drops the
  clause as it drops a tautology. wr_derived_build_end counts the drop and,
  when a time limit has passed, sets derived_overflow_timeout: the four
  wr_process_*_result functions then return at once, the inference loops in
  resolve.c end, and wr_genloop stops with its time-limit result.
*/

static void wr_derived_build_begin(glb* g) {
  (g->derived_build_active)=1;
  (g->derived_build_overflow)=0;
  (g->lithash_n)=0; // no literal hash of this clause is known yet
  (g->early_weight_known)=0; // no weight of this clause is known yet
}

/*
  The time limits of wr_genloop (max_run_seconds, max_run_dseconds,
  max_seconds) tested between two given clauses: 1 when one has passed. With
  all three 0 (a run with max_given only) it reads no clock and gives 0.
*/

__attribute__((cold,noinline)) static int wr_time_limit_test(glb* g);

int wr_time_limit_reached(glb* g) {
  if (!(g->max_run_seconds) && !(g->max_run_dseconds) && !(g->max_seconds)) return 0;
  return wr_time_limit_test(g);
}

__attribute__((cold,noinline)) static int wr_time_limit_test(glb* g) {
  clock_t curclock;
  float run_seconds, run_dseconds, total_seconds;

  if (!(g->max_run_seconds) && !(g->max_run_dseconds) && !(g->max_seconds)) return 0;
  curclock=clock();
  run_seconds=(float)(curclock-(g->run_start_clock)) / CLOCKS_PER_SEC;
  run_dseconds=(float)(curclock-(g->run_start_clock)) / ((float)CLOCKS_PER_SEC / 10.0);
  total_seconds=(float)(curclock-(dbmemsegh(g->db)->allruns_start_clock)) / CLOCKS_PER_SEC;
  return (((g->max_run_seconds) && (run_seconds>(g->max_run_seconds))) ||
          ((g->max_run_dseconds) && (run_dseconds>(g->max_run_dseconds))) ||
          ((g->max_seconds) && (total_seconds>(g->max_seconds))));
}

static void wr_derived_build_end(glb* g) {
  if (g->derived_build_overflow) {
    (g->stat_derived_overflow_dropped)++;
    // a drop costs a full derived_termbuf: test the time limits of
    // wr_genloop here, since the inference loops do not test max_seconds
    if (wr_time_limit_reached(g)) (g->derived_overflow_timeout)=1;
  }
  (g->derived_build_active)=0;
  (g->derived_build_overflow)=0;
}

/*
  Final steps of a derived clause, shared by wr_process_resolve_result,
  wr_process_factor_result, wr_process_paramodulate_result and
  wr_process_instgen_result. They start after res and its history are built.

  The flags keep each difference between the four former copies:
    sortflag         sort the literals of res first (instgen)
    doublecutflag    double cut with wr_simplify_doublecut_cl (resolve); a
                     NULL result returns without a rollback of the buffer
    hyperflag        partial hyperresolution clauses go to hyper_queue
                     (resolve, factor, paramodulate)
    weightcheckflag  wr_derived_weight_check with the parent lengths
                     wxatomnr, wyatomnr (resolve, factor with 0,0,
                     paramodulate; instgen has no weight check)
    doublehashflag   wr_add_cl_to_doublehash (resolve, factor, paramodulate)
    propclhashflag   non-unit clauses go to prop_hash_clauses with clhash
                     (instgen)
    propagateflag    unit propagation when g->propagate is set (resolve,
                     instgen)
  unittext, derivedtext and derivedtext2 are the print texts of the caller;
  derivedtext2 is the "from: " or "into: " of paramodulation, else NULL.
  The callers pass constant flags, so the compiler can specialize each call.
*/

static void wr_process_derived_final(glb* g, gptr res, gint* lithash, gint history,
      gint initial_queue_termbuf_next, gptr xcl_as_active,
      int sortflag, int doublecutflag, int hyperflag,
      int weightcheckflag, int wxatomnr, int wyatomnr,
      int doublehashflag, int propclhashflag, gint clhash, int propagateflag,
      char* unittext, char* derivedtext, char* derivedtext2) {
  int tmp;
  gint resmeta, hash;
  int weight;
  double avg;
  gint cl_metablock[CLMETABLOCK_ELS];
  int size,depth,length;

  UNUSED(unittext);
  if (sortflag) {
    wr_sort_cl(g,res);
    lithash=NULL; // the literal order may have changed
  }
  // check if result contains only ans predicates
  tmp=wr_cl_derived_is_answer(g,res);
  if (tmp>0) {
    wr_register_answer(g,res,history);
    g->proof_found=1;
    g->proof_history=history;
    WR_BD_REASON(g,WR_BD_R_PROOF);
    return;
  }
  if (doublecutflag && (!WR_AVATAR(g) || ((g->avatar_simp)&2))) {
    gptr simp2=NULL;
    gint cl_metablock2[CLMETABLOCK_ELS];
    int savecurrent=(g->dc_current);
    long dc0=(g->stat_lit_hash_cut_ok);
    // double_cut_exact bit 2: the literal metadata of res is still that of its
    // parents (refreshed at the keep below), so the check confirms the atoms only
    if ((g->double_cut_exact)&2) (g->dc_current)=1;
    simp2=wr_simplify_doublecut_cl(g,res,cl_metablock2,lithash);
    (g->dc_current)=savecurrent;
    if (((g->double_cut_exact)&2) && (g->stat_lit_hash_cut_ok)!=dc0) (g->stat_dc_derived)++;
    if (!simp2) {
      return;
    }
    if (simp2!=res) {
      res=simp2;
      lithash=NULL; // a literal was cut: positions changed
    }
  }
  // start storing to queues and hashes
  if (hyperflag && (g->hyperres_strat) &&  !wr_hyperres_satellite_cl(g,res)) {
    // hyperresolution case: not a finished clause yet, must cut off some
    ++(g->stat_hyperres_partial_cl);
    ++(g->stat_derived_partial_hyper_cl);
    if (g->print_partial_derived_cl) {
      wr_printf("\n+ partial derived by mp: ");
      wr_print_clause(g,res);
    }
    weight=wr_calc_clause_weight(g,res,&size,&depth,&length);
    tmp=wr_push_cl_hyper_queue(g,(g->hyper_queue),res,weight);
    if (!tmp) {
      WR_BD_REASON(g,WR_BD_R_BUFFER);
      wr_alloc_err(g,"could not store into hyper_queue in wr_process_resolve_result ");
      return; // could not alloc memory, could not store clause
    }
    WR_BD_REASON(g,WR_BD_R_KEPT); // a partial hyperresolution clause
  } else {
    // ordinary case (not partial hyperres): resulting clause is finished
#ifdef GLOBALUNITS
    if (unittext) {
      int rflag=wg_rec_is_rule_clause(db,res);
      int rlen;
      if (rflag) rlen = wg_count_clause_atoms(db,res);
      else rlen=1;
      if (rlen==1) {
        wr_printf("%s",unittext);
        wr_print_clause(g,res);
      }
    }
#endif
    if (g->print_derived_cl) {
      wr_printf("%s",derivedtext);
      if (derivedtext2) wr_printf("%s",derivedtext2);
      wr_print_clause(g,res);
    } else if (g->print_derived) {
      wr_print_clause_via_buf(g,res);
    }
    if (g->early_weight_known) {
      // the early weight check computed these on the same literals
      weight=(g->early_weight)[0];
      size=(g->early_weight)[1];
      depth=(g->early_weight)[2];
      length=(g->early_weight)[3];
      (g->early_weight_known)=0;
    } else {
      weight=wr_calc_clause_weight(g,res,&size,&depth,&length);
    }
    avg=(g->avg_kept_weight);
    if (weightcheckflag &&
        !wr_derived_weight_check(g,avg,weight,size,depth,length,wxatomnr,wyatomnr)) {
      (g->stat_weight_discarded_cl)++;
      CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
      if (g->print_derived_cl) wr_printf("\nw discarded overweight");
      return;
    }
    // experimental: the clause lies beyond the reach of its queue block
    if ((g->queue_weight_limit) && weightcheckflag && !(g->bd_open) && wr_qwl_drop(g,res,weight)) {
      (g->stat_queue_limit_dropped)++;
      WR_BD_REASON(g,WR_BD_R_QUEUE);
      if ((g->queue_weight_limit)==4) {
        // the mean weight of the fill-level rule counts this clause as kept
        avg+=(weight-avg)/((g->stat_kept_cl)+(g->stat_queue_limit_dropped)+1);
        (g->avg_kept_weight)=avg;
      }
      CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
      if (g->print_derived_cl) wr_printf("\nw discarded beyond the queue limit");
      return;
    }
    // ground_join 2: a derived positive unit equation whose sides join in
    // every order of its variables is redundant; after the cheap discards
    // (subsumption, the weight limits), so that the test runs on clauses
    // that would be kept
    if ((g->ground_join)==2 && wr_gj_test(g,res,NULL,1)) {
      WR_BD_REASON(g,WR_BD_R_REDUNDANT);
      CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
      return;
    }
    // avatar_split_keep: a clause with parts that share no variable becomes a
    // SAT clause over the components of the parts and is not stored
    if (WR_AVATAR(g) && (g->avatar_split_keep) && !(g->bd_open) && wr_avatar_split_kept(g,res)) return;
    // clause_split 2: a kept clause with two or more parts that are not ground
    // gives the clause of names and the definition clauses of new names
    if ((g->clause_split)==2 && !(g->bd_open) && wr_csplit_store(g,res)) return;
    ++(g->stat_kept_cl);
    if ((g->para_into_ordered)==3 && wg_rec_is_rule_clause(db,res) && wg_count_clause_atoms(db,res)==1 &&
        wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,res,0)) &&
        wr_equality_atom(g,wg_get_rule_clause_atom(db,res,0)) && wr_ground_term(g,wg_get_rule_clause_atom(db,res,0)))
      (g->stat_ground_neg_unit_eq_kept)++; // para_into_ordered 3: the kept ground negative unit equations
    WR_BD_REASON(g,WR_BD_R_KEPT);
    if ((g->queue_weight_limit)==4) avg+=(weight-avg)/((g->stat_kept_cl)+(g->stat_queue_limit_dropped)+1);
    else avg+=(weight-avg)/((g->stat_kept_cl)+1);
    (g->avg_kept_weight)=avg;
    resmeta=wr_calc_clause_meta(g,res,cl_metablock);
    hash=wr_add_cl_to_unithash_h(g,res,resmeta,lithash);
    if (doublehashflag) wr_add_cl_to_doublehash_h(g,res,lithash);
    if (propclhashflag && hash<0) {
      // nonunit clause: add to clause hash
      wr_push_prop_clausehash(g,rotp(g,g->prop_hash_clauses),clhash,res);
    }
    if (propagateflag) {
      if (g->propagate) {
        if (hash>=0)  {
          // unit, propagate
          wr_propagate_unit(g,res,resmeta,hash,xcl_as_active);
          if (g->proof_found || g->alloc_err) {
            return;
          }
        } else {
          // nonunit, store occurrences
          wr_store_atom_occurrences(g,res);
        }
      }
#ifdef DEBUG
      wr_print_atomhash(g,rotp(g,(g->hash_atom_occurrences)));
#endif
    }
    if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,res);
    if (g->deriv_depth_weight) {
      // deriv_depth_weight W: the pick weight gets W times the derivation depth;
      // the weight checks above and the mean kept weight use the weight without it
      int ddepth=wr_history_depth(g,history);
      weight+=(g->deriv_depth_weight)*ddepth;
      (g->stat_deriv_depth_sum)+=ddepth;
      if (ddepth>(g->stat_deriv_depth_max)) (g->stat_deriv_depth_max)=ddepth;
    }
    if ((g->bd_open) && wr_bd_queue_push(g,res)) {
      // back_demod: the rewritten form of an active clause is picked next
    } else if ((g->instgen_strat)==5 && (g->ig5_clpick_queues) && wr_get_cl_history_tag(g,res)!=WR_HISTORY_TAG_INSTGEN) {
      // instgen 5: a resolvent, factor or paramodulant goes to the queues of its own
      wr_push_cl_clpick_queues(g,(g->ig5_clpick_queues),res,weight);
    } else {
      wr_push_cl_clpick_queues(g,(g->clpick_queues),res,weight);
    }
    if ((g->demod_source)==2) wr_demod_file_kept(g,res); // the kept clause is a demodulator now
    tmp=wr_cl_create_propinst(g,res);
    if (tmp==2) {  return;  }
  }
}

/* 

  Process binary res result

*/

/*

Where is the clause built / data blocks used:

the initial temp clause is built in: g->derived_termbuf
the final kept clause is built in:   g->queue_termbuf

* first phase, temp clause building in g->derived_termbuf

  wr_process_resolve_result_setupsubst(g); is set up for the next step only:

  first 
    wr_process_resolve_result_aux 
  is called for both parent clauses, it calls wr_build_calc_term for each lit        

* second phase is creating the final kept clause in g->queue_termbuf

  wr_process_resolve_result_setupquecopy(g); is set up for this step
 
  clause building is done in
    wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag) 
  which again uses
    wr_build_calc_term(g,rptr[tmp+LIT_ATOM_POS]);

* third phase is storing the clause (not copying) to differen queues, hashes, lists etc.

*/


/*
  Experimental: a derived clause dropped before its build by the lower
  bound of queue_weight_bound. It takes the clause id of the history
  record that it skips, as the early weight drop does.
*/

static void wr_qwb_dropped(glb* g) {
  (g->stat_queue_bound_dropped)++;
  if (g->store_history) (g->local_clid_next)++;
}

void wr_process_resolve_result
      (glb* g, gint xatom, gptr xcl, gint yatom, gptr ycl, gptr xcl_as_active) {
  int xisrule,yisrule,xatomnr,yatomnr;
  int rlen;
  int tmp,tmp2;
  gptr rptr;
  int rpos,cutpos1=0,cutpos2=0;
  gptr res;  
  gint history;
  int ruleflag;
  gint initial_queue_termbuf_next=0;
  
#ifdef DEBUG
  wr_printf("\n+++ wr_process_resolve_result called\n");
  wr_print_clause(g,xcl); wr_printf(" : ");wr_print_term(g,xatom);
  wr_printf("\n");
  wr_print_clause(g,ycl);  wr_printf(" : ");wr_print_term(g,yatom);
  wr_printf("\n");
  wr_print_vardata(g);  
#endif  
  if (WR_USE_LITERAL_SELECTION(g)) {
    if (!wr_instance_literal_allowed(g,xcl,xatom) || !wr_instance_literal_allowed(g,ycl,yatom)) return;
  }
  if (g->sel_counting) { wr_sel_count_hit(g); return; } // fewest_inferences: a count, no clause
  if (g->derived_overflow_timeout) return; // time limit passed at a drop
  if (WR_AVATAR(g)) wr_avatar_context(g,xcl_as_active,ycl);
  ++(g->stat_derived_cl);
  ++(g->stat_binres_derived_cl);  
  // get basic info about clauses
  xisrule=wg_rec_is_rule_clause(db,xcl);
  yisrule=wg_rec_is_rule_clause(db,ycl);
  if (xisrule) xatomnr=wg_count_clause_atoms(db,xcl);
  else xatomnr=1;
  if (yisrule) yatomnr=wg_count_clause_atoms(db,ycl);
  else yatomnr=1;
  // reserve sufficient space in derived_termbuf for simple sequential store of atoms:
  // no top-level meta kept
  rlen=(xatomnr+yatomnr-2)*LIT_WIDTH;
  if (rlen==0) {
    g->proof_found=1;
    g->proof_history=wr_build_resolve_history(g,xcl_as_active,ycl,0,0,NULL);
    wr_register_answer(g,NULL,g->proof_history);
    return;
  }  
  // experimental: a lower bound of the weight above the queue limit
  if ((g->queue_weight_bound) && (g->qwl_active) &&
      wr_qwb_drop(g,xcl,xatom,-1,ycl,yatom,-1,xcl_as_active,ycl)) {
    wr_qwb_dropped(g);
    return;
  }
  (g->derived_termbuf)[1]=2; // init termbuf
  rptr=wr_alloc_from_cvec(g,g->derived_termbuf,rlen); 
  if (rptr==NULL) {
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc first buffer in wr_process_resolve_result ");
    return; // could not alloc memory, could not store clause
  }  
  //printf("xisrule %d yisrule %d xatomnr %d yatomnr %d rlen %d\n",
  //        xisrule,yisrule,xatomnr,yatomnr,rlen);
  // set up var rename params
  wr_process_resolve_result_setupsubst(g);  
  wr_derived_build_begin(g);
  // store all ready-built atoms sequentially, excluding duplicates
  // and looking for tautology: only for rule clauses needed    
  rpos=0;
  if (xatomnr>1) {
    tmp=wr_process_resolve_result_aux(g,xcl,xatom,xatomnr,rptr,&rpos,&cutpos1,-1,0);
    if (!tmp) {
      wr_process_resolve_result_cleanupsubst(g);       
      wr_derived_build_end(g);
      return; 
    }  
  }
  if (yatomnr>1) { 
    tmp=wr_process_resolve_result_aux(g,ycl,yatom,yatomnr,rptr,&rpos,&cutpos2,-1,0);
    if (!tmp) {
      wr_process_resolve_result_cleanupsubst(g);   
      wr_derived_build_end(g);
      return;
    }  
  }
  wr_process_resolve_result_cleanupsubst(g);  
  wr_derived_build_end(g);
  if (rpos==0) {
    g->proof_found=1;     
    g->proof_history=wr_build_resolve_history(g,xcl_as_active,ycl,cutpos1,cutpos2,NULL);
    wr_register_answer(g,NULL,g->proof_history);
    return;
  } 

  // check subsumption and cutoff
  if (g->print_derived_precut_cl) {
    wr_printf("\nc pre-cut derived by mp: ");
    wr_print_halfbuilt_clause(g,rptr,rpos);
  }
  // demod_derived: rewrite the half-built clause before the cuts; a partial
  // hyperresolution result is not rewritten
#ifdef USE_DEMOD_INDEX
  if (g->demod_derived) {
    (g->demod_this_clause)=0;
    if (!((g->hyperres_strat) && !wr_hyperres_satellite_tmpres(g,rptr,rpos)) &&
        wr_demod_derived(g,rptr,rpos)<0) return;
    // the repair of the literals after the rewriting; an empty clause is a proof
    if ((g->demod_this_clause) && wr_demod_repair(g,rptr,&rpos)<0) return;
    if (rpos==0) {
      wr_demod_add_rewriters(g,0); // the demodulators as parents
      g->proof_found=1;
      g->proof_history=wr_build_resolve_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec);
      wr_register_answer(g,NULL,g->proof_history);
      return;
    }
  }
#endif
#if GKC_WEIGHT_DROP_PLACE==1
  if (wr_derived_weight_drop_precut(g,rptr,rpos,xatomnr,yatomnr,xcl_as_active,ycl)) return;
#endif
  tmp=wr_derived_cl_cut_and_subsume(g,rptr,rpos,NULL);
  if (tmp<0) {
    // clause was subsumed
#ifdef DEBUG      
    wr_printf("\nwr_process_resolve_result was subsumed with new subsumer\n");
#endif    
    if (g->print_derived_subsumed_cl) {
      wr_printf("\n- subsumed derived by mp: ");
      wr_print_halfbuilt_clause(g,rptr,rpos);
    }
    return;    
  } else {
    tmp2=0;
    if ((g->use_strong_unit_cutoff) && rpos) {
      tmp2=wr_derived_cl_strong_cut(g,rptr,rpos,tmp);
    }
#ifdef USE_DEMOD_INDEX
    if (g->demod_this_clause) wr_demod_add_rewriters(g,tmp+tmp2); // the demodulators as parents
#endif
    if (tmp>0 || tmp2>0) {
      // there were cuts
      if (g->print_derived_precut_cl) {
        wr_printf("\nc post-cut derived by mp: ");
        wr_print_halfbuilt_clause(g,rptr,rpos);
      }

      
      //printf("\ntmp %d tmp2 %d\n",tmp,tmp2);
      //CP0

      wr_process_resolve_result_remove_cuts(g,rptr,&rpos,tmp+tmp2);
      (g->stat_derived_cut)++;
      if (rpos==0) {
        g->proof_found=1;    
        g->proof_history=wr_build_resolve_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec); 
        wr_register_answer(g,NULL,g->proof_history);
        return;
      } 
    }  
  }
  // remove strong duplicates  
  //printf("\nrpos starts with %d\n",rpos);
  if ((rpos>1) && (g->use_strong_duplicates)) {    
    //printf("\nrpos before %d\n",rpos);
    wr_find_strong_duplicates(g,rptr,&rpos);
    //printf("\nrpos after %d\n",rpos);
  }  
  /* 
  } else if (tmp>0) {
    // there were cuts
    if (g->print_derived_precut_cl) {
      wr_printf("\nc post-cut derived by mp ");
      wr_print_halfbuilt_clause(g,rptr,rpos);
    }
    wr_process_resolve_result_remove_cuts(g,rptr,&rpos,tmp);
    (g->stat_derived_cut)++;
    if (rpos==0) {
      g->proof_found=1;    
      g->proof_history=wr_build_resolve_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec); 
      wr_register_answer(g,NULL,g->proof_history);
      return;
    } 
  } else {
    if (g->use_strong_unit_cutoff) wr_derived_cl_strong_cut(g,rptr,rpos); 
  }
  */

  // now we have stored all subst-into and renamed metas/atoms into rptr: build clause  

  //printf("filled meta/atom new vec, rpos %d\n",rpos);          

  // check whether should be stored as a ruleclause or not
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);  
  // create new record
  if ((g->hyperres_strat) &&  !wr_hyperres_satellite_tmpres(g,rptr,rpos)){
    // must still cut something off: not fully finished hyperres
    //partialresflag=1;      
    wr_process_resolve_result_setuphypercopy(g); // use g->queue_hyperbuf as g->build_buffer
    initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used
  } else {
    // fully formed, storable result
    //partialresflag=0;
    wr_process_resolve_result_setupquecopy(g); // use g->queue_termbuf as g->build_buffer
    initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used
  }  

  history=wr_build_resolve_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec);
  res=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag,history);

  //CP1  
  //printf("\nres\n");
  //wr_print_clause(g,res);

  if (!history || !res) {
    // allocation failed
    return;
  }  

  wr_process_derived_final(g,res,wr_lithash_final(g,rptr,rpos),history,initial_queue_termbuf_next,xcl_as_active,
    0,1,1, 1,xatomnr,yatomnr, 1,0,0,1, "\n+ unit by mp: ","\n+ derived by mp: ",NULL);
}  


/* Only completed UR inferences reach the usual derived-unit checks. The
   resolution search has cleared its bindings and owns the input atom. */
void wr_urr_derive(glb* g, gint atom, gint meta, gptr const* parents, int n) {
  void* db=g->db;
  int rpos=0, cuts=0;
  gint history, first;
  gptr result, rptr=NULL;
  gptr cut_parents=NULL;
  UNUSED(db);

  if (WR_AVATAR(g)) wr_avatar_context_n(g,parents,n); // avatar_simp 4: the support of all parents
  g->stat_derived_cl++;
  if (atom) g->stat_urr_unit++;
  else g->stat_urr_empty++;
  if (atom) {
    CVEC_NEXT(g->derived_termbuf)=2;
    wr_derived_build_begin(g);
    rptr=wr_alloc_from_cvec(g,g->derived_termbuf,LIT_WIDTH);
    wr_process_given_cl_setupsubst(g,g->derived_termbuf,3,0);
    g->use_comp_funs=0;
    if (rptr) atom=wr_build_calc_term(g,atom);
    wr_clear_varstack(g,g->varstack);
    wr_derived_build_end(g);
    if (!rptr || atom==WG_ILLEGAL) return;
    rptr[LIT_META_POS]=meta;
    rptr[LIT_ATOM_POS]=atom;
    rpos=1;
#ifdef USE_DEMOD_INDEX
    g->demod_this_clause=0;
    if (g->demod_derived) {
      if (wr_demod_derived(g,rptr,rpos)<0) return;
      if (g->demod_this_clause && wr_demod_repair(g,rptr,&rpos)<0) return;
    }
#endif
    if (rpos) {
      cuts=wr_derived_cl_cut_and_subsume(g,rptr,rpos,NULL);
      if (cuts<0) return;
      if (g->use_strong_unit_cutoff) cuts+=wr_derived_cl_strong_cut(g,rptr,rpos,cuts);
      if (cuts) {
        wr_process_resolve_result_remove_cuts(g,rptr,&rpos,cuts);
        g->stat_derived_cut++;
      }
    }
#ifdef USE_DEMOD_INDEX
    if (g->demod_this_clause) {
      wr_demod_add_rewriters(g,cuts);
      cut_parents=g->cut_clvec;
    }
#endif
    if (cuts) cut_parents=g->cut_clvec;
  }
  wr_process_resolve_result_setupquecopy(g);
  first=CVEC_NEXT(g->build_buffer);
  history=wr_build_urr_history(g,parents,n,cut_parents);
  if (!history) return;
  if (!rpos) {
    g->proof_found=1;
    g->proof_history=history;
    wr_register_answer(g,NULL,history);
    return;
  }
  int rule=wr_process_resolve_result_isrulecl(g,rptr,rpos);
  result=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,rule,history);
  if (!result) return;
  wr_process_derived_final(g,result,wr_lithash_final(g,rptr,rpos),history,
    first,parents[0],0,0,0,1,wg_count_clause_atoms(db,parents[0]),1,0,0,0,1,
    "\n+ unit by UR: ","\n+ derived by UR: ",NULL);
}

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

/* a re-selected clause gets a new record in the active list; it uses the
   constraints of the first record of the clause (as iProver, where the
   constraints stay with the clause when its selection changes) */
static wr_dm_entry* wr_dm_get(gptr cl, int create);

static gptr wr_dm_root(gptr key) {
  wr_dm_entry* e;
  int guard=0;
  while ((e=wr_dm_get(key,0)) && e->root && guard++<64) key=e->root;
  return key;
}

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

/* the key instgen_dismatch: the tuple of the values of the variables of cl
   under the present unifier (built as the instance is built); returns 1 when a
   stored constraint of cl blocks it, else keeps it aside (wr_dm_last) and
   returns 0. wr_dm_store_last stores it as a constraint of cl: only when the
   instance is kept or subsumed, since an instance dropped by the limits of the
   strategy is not in the set and must not block its own instances. */
static gint wr_dm_last[4096]; static int wr_dm_lastn=0; static gptr wr_dm_lastcl=NULL;

static int wr_dm_check(glb* g, gptr cl, gptr key, int atomnr) {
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

static void wr_dm_store_last(glb* g) {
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

void wr_process_instgen_result
      (glb* g, gint xatom, gptr xcl, gint yatom, gptr ycl, gptr xcl_as_active, int usexcl) {
  int isrule,atomnr;
  int rlen;
  int tmp;
  gptr cl;
  gint atom;
  gptr rptr;
  int rpos,cutpos1=0,cutpos2=0;
  gptr res;  
  gint history;
  int ruleflag;
  gint initial_queue_termbuf_next=0;
  gint clhash;
  
#ifdef DEBUG
  wr_printf("\n+++ wr_process_instgen_result called\n");
  wr_print_clause(g,xcl); wr_printf(" : ");wr_print_term(g,xatom);
  wr_printf("\n");
  wr_print_clause(g,ycl);  wr_printf(" : ");wr_print_term(g,yatom);
  wr_printf("\n");
  wr_print_vardata(g);  
#endif    
  if (usexcl) {
    cl=xcl;
    atom=xatom;    
  } else {
    cl=ycl;
    atom=yatom;
  }  
  if (wr_ground_term(g,atom)) return;
  if (g->derived_overflow_timeout) return; // time limit passed at a drop
  ++(g->stat_derived_cl);
  ++(g->stat_instgen_derived_cl); 
  // get basic info about clauses
  isrule=wg_rec_is_rule_clause(db,cl); 
  if (isrule) atomnr=wg_count_clause_atoms(db,cl);
  else atomnr=1; 
  // reserve sufficient space in derived_termbuf for simple sequential store of atoms:
  // no top-level meta kept
  rlen=(atomnr)*LIT_WIDTH;  
  (g->derived_termbuf)[1]=2; // init termbuf
  rptr=wr_alloc_from_cvec(g,g->derived_termbuf,rlen); 
  if (rptr==NULL) {
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc first buffer in wr_process_instgen_result ");
    return; // could not alloc memory, could not store clause
  }  
  //printf("xisrule %d yisrule %d xatomnr %d yatomnr %d rlen %d\n",
  //        xisrule,yisrule,xatomnr,yatomnr,rlen);
  // set up var rename params
  wr_process_resolve_result_setupsubst(g);  
  wr_derived_build_begin(g);
  wr_dm_lastcl=NULL;
  // the constraints are kept by the persistent record of the clause: the given
  // clause xcl is a copy in the buffer of the given clause (its address is used
  // again for later given clauses), xcl_as_active its record in the active list
  if ((g->instgen_dismatch) && (g->instgen_strat)>=2 &&
      wr_dm_check(g,cl,(usexcl ? (xcl_as_active ? xcl_as_active : xcl) : ycl),atomnr)) {
    // the key instgen_dismatch: a stored constraint of the clause blocks the instance
    wr_process_resolve_result_cleanupsubst(g);
    wr_derived_build_end(g);
    --(g->stat_derived_cl); --(g->stat_instgen_derived_cl);
    return;
  }
  // store all ready-built atoms sequentially, excluding duplicates
  // and looking for tautology: only for rule clauses needed    
  rpos=0;
  tmp=wr_process_instgen_result_aux(g,cl,atom,atomnr,rptr,&rpos,&cutpos1,-1,0);
  if (!tmp) {
    wr_process_resolve_result_cleanupsubst(g);       
    wr_derived_build_end(g);
    return; 
  }
  wr_process_resolve_result_cleanupsubst(g);  
  wr_derived_build_end(g);
  if (rpos==0) {
    g->proof_found=1;   
    if (usexcl) g->proof_history=wr_build_instgen_history(g,xcl_as_active,ycl,cutpos1,cutpos2,NULL);
    else g->proof_history=wr_build_instgen_history(g,ycl,xcl_as_active,cutpos2,cutpos1,NULL);
    wr_register_answer(g,NULL,g->proof_history);
    return;
  } 

  // check subsumption and cutoff
  
  if (g->print_derived_precut_cl) {
    wr_printf("\nc pre-cut derived by instgen: ");
    wr_print_halfbuilt_clause(g,rptr,rpos);
  }
  tmp=wr_derived_cl_cut_and_subsume(g,rptr,rpos,&clhash);
  
  /* 
  printf("\nhalfbuilt clause:\n");
  wr_print_halfbuilt_clause(g,rptr,rpos);
  printf("\n");
  */

  if (tmp<0) {
    wr_dm_store_last(g); // the key instgen_dismatch: a subsumed instance is covered
    // clause was subsumed
#ifdef DEBUG      
    wr_printf("\nwr_process_instgen_result was subsumed with new subsumer\n");
#endif    
    if (g->print_derived_subsumed_cl) {
      wr_printf("\n- subsumed derived by instgen: ");
      wr_print_halfbuilt_clause(g,rptr,rpos);
    }
    return;    
  } else if (tmp>0) {
    // there were cuts
    if (g->print_derived_precut_cl) {
      wr_printf("\nc post-cut derived by instgen: ");
      wr_print_halfbuilt_clause(g,rptr,rpos);
    }
    wr_process_resolve_result_remove_cuts(g,rptr,&rpos,tmp);
    (g->stat_derived_cut)++;
    if (rpos==0) {
      g->proof_found=1;   
      if (usexcl) g->proof_history=wr_build_instgen_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec);
      else g->proof_history=wr_build_instgen_history(g,ycl,xcl_as_active,cutpos2,cutpos1,g->cut_clvec); 
      wr_register_answer(g,NULL,g->proof_history);
      return;
    } 
  }


  // now we have stored all subst-into and renamed metas/atoms into rptr: build clause  

  //printf("filled meta/atom new vec, rpos %d\n",rpos);          

  // check whether should be stored as a ruleclause or not
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);  
  // create new record
 
  wr_process_resolve_result_setupquecopy(g); // use g->queue_termbuf as g->build_buffer
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used    
  
  if (usexcl) history=wr_build_instgen_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec);
  else history=wr_build_instgen_history(g,ycl,xcl_as_active,cutpos2,cutpos1,g->cut_clvec); 
  res=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag,history);
  if (!history || !res) {
    // allocation failed
    return;
  }  
  {
    long kept0=(g->stat_kept_cl);
    wr_process_derived_final(g,res,wr_lithash_final(g,rptr,rpos),history,initial_queue_termbuf_next,xcl_as_active,
      1,0,0, 0,0,0, 0,1,clhash,1, NULL,"\n+ derived by instgen: ",NULL);
    if ((g->stat_kept_cl)>kept0) wr_dm_store_last(g); // the key instgen_dismatch: only a kept instance
  }
}  


/* 

  Process factorization and equality reflexive resolution result 
  (in the latter case y == -1 and yatom == 0)

*/


void wr_process_factor_result
      (glb* g, gptr xcl, int len, int x, gint xatom, int y, gint yatom, gptr xcl_as_active) {
  //void* db;
  int rlen;
  int tmp,tmp2;
  gptr rptr;
  int rpos, cutpos1=0;
  gptr res;
  gint history;
  int ruleflag;
  gint initial_queue_termbuf_next=0;
  
#ifdef DEBUG
  wr_printf("+++ wr_process_factor_result called\n");
  wr_print_clause(g,xcl); wr_printf(" %d, %d : ",x,y);
  wr_print_term(g,xatom);
  wr_printf("\n");
  wr_print_term(g,yatom);
  wr_printf("\n");
  wr_print_vardata(g);
#endif  

  if (g->sel_counting) { wr_sel_count_hit(g); return; } // fewest_inferences: a count, no clause
  if (g->derived_overflow_timeout) return; // time limit passed at a drop
  if (WR_AVATAR(g)) wr_avatar_context(g,xcl_as_active,NULL);
  ++(g->stat_derived_cl);
  ++(g->stat_factor_derived_cl);
  // reserve sufficient space in derived_termbuf for simple sequential store of atoms:
  // no top-level meta kept
  rlen=(len-1)*LIT_WIDTH;
  if (rlen==0) {     
    g->proof_found=1;    
    g->proof_history=wr_build_factorial_history(g,xcl_as_active,x,y,NULL);
    wr_register_answer(g,NULL,g->proof_history);
    return;
  }  
  // experimental: a lower bound of the weight above the queue limit
  if ((g->queue_weight_bound) && (g->qwl_active) &&
      wr_qwb_drop(g,xcl,0,y,NULL,0,-1,xcl_as_active,NULL)) {
    wr_qwb_dropped(g);
    return;
  }
  (g->derived_termbuf)[1]=2; // init termbuf
  rptr=wr_alloc_from_cvec(g,g->derived_termbuf,rlen); 
  if (rptr==NULL) {
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc first buffer in wr_process_resolve_result ");
    return; // could not alloc memory, could not store clause
  }  
  // set up var rename params
  wr_process_resolve_result_setupsubst(g);  
  wr_derived_build_begin(g);
  // store all ready-built atoms sequentially, excluding duplicates
  // and looking for tautology: only for rule clauses needed    
  rpos=0;
  tmp=wr_process_resolve_result_aux(g,xcl,xatom,len,rptr,&rpos, &cutpos1,-1,0);
  if (!tmp) {
    wr_process_resolve_result_cleanupsubst(g);       
    wr_derived_build_end(g);
    return; 
  }    
  wr_process_resolve_result_cleanupsubst(g);
  wr_derived_build_end(g);
  if (rpos==0) { 
    g->proof_found=1; 
    g->proof_history=wr_build_factorial_history(g,xcl_as_active,x,y,NULL);
    wr_register_answer(g,NULL,g->proof_history);
    return; 
  } 

  // check subsumption and cutoff

  if (g->print_derived_precut_cl) {
    wr_printf("\nc pre-cut derived by merge: ");
    wr_print_halfbuilt_clause(g,rptr,rpos);
  }
  /* 
  tmp=wr_derived_cl_cut_and_subsume(g,rptr,rpos,NULL);
  if (tmp<0) {
    // clause was subsumed
#ifdef DEBUG    
    wr_printf("\nwr_process_resolve_result was subsumed with new subsumer\n");
#endif    
    if (g->print_derived_subsumed_cl) {
      wr_printf("\n- subsumed derived by merge ");
      wr_print_halfbuilt_clause(g,rptr,rpos);
    }
    return;    
  } else if (tmp>0) {
    // there were cuts
    if (g->print_derived_precut_cl) {
      wr_printf("\nc post-cut derived by merge ");
      wr_print_halfbuilt_clause(g,rptr,rpos);
    }
    wr_process_resolve_result_remove_cuts(g,rptr,&rpos,tmp);
    (g->stat_derived_cut)++;
    if (rpos==0) {
      g->proof_found=1; 
      g->proof_history=wr_build_factorial_history(g,xcl_as_active,x,y,g->cut_clvec);    
      wr_register_answer(g,NULL,g->proof_history);
      return;
    } 
  }
  */

  // demod_derived: rewrite the half-built clause before the cuts; a partial
  // hyperresolution result is not rewritten
#ifdef USE_DEMOD_INDEX
  if (g->demod_derived) {
    (g->demod_this_clause)=0;
    if (!((g->hyperres_strat) && !wr_hyperres_satellite_tmpres(g,rptr,rpos)) &&
        wr_demod_derived(g,rptr,rpos)<0) return;
    // the repair of the literals after the rewriting; an empty clause is a proof
    if ((g->demod_this_clause) && wr_demod_repair(g,rptr,&rpos)<0) return;
    if (rpos==0) {
      wr_demod_add_rewriters(g,0); // the demodulators as parents
      g->proof_found=1;
      g->proof_history=wr_build_factorial_history(g,xcl_as_active,x,y,g->cut_clvec);
      wr_register_answer(g,NULL,g->proof_history);
      return;
    }
  }
#endif
#if GKC_WEIGHT_DROP_PLACE==1
  if (wr_derived_weight_drop_precut(g,rptr,rpos,0,0,xcl_as_active,NULL)) return;
#endif
  tmp=wr_derived_cl_cut_and_subsume(g,rptr,rpos,NULL);
  if (tmp<0) {
    // clause was subsumed
#ifdef DEBUG      
    wr_printf("\nwr_process_factor_result was subsumed with new subsumer\n");
#endif    
    if (g->print_derived_subsumed_cl) {
      wr_printf("\n- subsumed derived by merge: ");
      wr_print_halfbuilt_clause(g,rptr,rpos);
    }
    return;    
  } else {
    tmp2=0;
    if ((g->use_strong_unit_cutoff) && rpos) {
      tmp2=wr_derived_cl_strong_cut(g,rptr,rpos,tmp);
    }
#ifdef USE_DEMOD_INDEX
    if (g->demod_this_clause) wr_demod_add_rewriters(g,tmp+tmp2); // the demodulators as parents
#endif
    if (tmp>0 || tmp2>0) {
      // there were cuts
      if (g->print_derived_precut_cl) {
        wr_printf("\nc post-cut derived by merge: ");
        wr_print_halfbuilt_clause(g,rptr,rpos);
      }
      wr_process_resolve_result_remove_cuts(g,rptr,&rpos,tmp+tmp2);
      (g->stat_derived_cut)++;
      if (rpos==0) {
        g->proof_found=1;    
        g->proof_history=wr_build_factorial_history(g,xcl_as_active,x,y,g->cut_clvec);  
        wr_register_answer(g,NULL,g->proof_history);
        return;
      } 
    }  
  }




  // now we have stored all subst-into and renamed metas/atoms into rptr: build clause  
  //printf("filled meta/atom new vec, rpos %d\n",rpos);          
  // check whether should be stored as a ruleclause or not
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);  
  // create new record  
  wr_process_resolve_result_setupquecopy(g); // use g->queue_termbuf as g->build_buffer
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used 
  if (wr_derived_weight_drop_early(g,rptr,rpos,ruleflag,0,0)) return;

  history=wr_build_factorial_history(g,xcl_as_active,x,y,g->cut_clvec);
  res=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag,history);
  if (!history || !res) {
    // allocation failed
    return;
  }
  wr_process_derived_final(g,res,wr_lithash_final(g,rptr,rpos),history,initial_queue_termbuf_next,xcl_as_active,
    0,0,1, 1,0,0, 1,0,0,0, "\n+ unit by factor: ","\n+ derived by merge: ",NULL);
}  

/*

 combine and store equality-containing clause with another clause 
 after successful equality/subterm unification as a paramodulation result 

 xatom: equality literal
 xcl: clause containing equality
 yatom: literal substituted into
 ycl: clause containing literal substituted into
 xcl_as_active: equality clause as stored in the active list
 aterm: equality arg used for unification: here used only for printing
 bterm: other arg of equality: term substituted as as replacement into yatom
 path:  already decoded int 
        use as repllitnr=wr_decode_para_termpath_litnr(g,replpath); replpos=wr_decode_para_termpath_pos(g,replpath);  
 leftflag: which eq arg used for unification: non-0 if left eq arg, 0 if right eq arg
 

*/

void wr_process_paramodulate_result
      (glb* g, gint xatom, gptr xcl, gint yatom, gptr ycl, gptr xcl_as_active, 
      gint aterm, gint bterm, gint path, int leftflag, int fromflag) {
  int xisrule,yisrule,xatomnr,yatomnr;
  int rlen;
  int tmp,tmp2;
  gptr rptr;
  int rpos,cutpos1=0,cutpos2=0;
  gptr res;  
  gint history;
  int ruleflag;
  gint initial_queue_termbuf_next=0;
    
#ifdef DEBUG
  wr_printf("\n+++ wr_process_paramodulate_result called\n");
  wr_print_clause(g,xcl); wr_printf(" : ");wr_print_term(g,xatom);
  wr_printf("\n");
  wr_print_clause(g,ycl);  //printf(" : ");wr_print_term(g,yatom);
  wr_printf("\naterm:");
  wr_print_term(g,aterm);  wr_printf("\nbterm:");
  wr_print_term(g,bterm);  wr_printf("\npath: %d\n",path); 
  wr_printf("\leftflag: %d\n",leftflag); 
  wr_print_vardata(g);
#endif  
  if (WR_USE_LITERAL_SELECTION(g) && !(g->bd_open)) { // back_demod: not limited by the selection
    gint target=yatom;
    if (!target && wg_rec_is_rule_clause(g->db,ycl))
      target=wg_get_rule_clause_atom(g->db,ycl,wr_decode_para_termpath_litnr(g,path));
    if (!wr_instance_literal_allowed(g,xcl,xatom) || !wr_instance_literal_allowed(g,ycl,target)) {
      WR_BD_REASON(g,WR_BD_R_SELECTION);
      return;
    }
  }
  if (g->sel_counting) { wr_sel_count_hit(g); return; } // fewest_inferences: a count, no clause
  if (g->derived_overflow_timeout) { WR_BD_REASON(g,WR_BD_R_TIME); return; } // time limit passed at a drop
  if (WR_AVATAR(g)) wr_avatar_context(g,xcl_as_active,fromflag ? ycl : xcl);
  ++(g->stat_derived_cl);
  ++(g->stat_para_derived_cl);
  // get basic info about clauses
  xisrule=wg_rec_is_rule_clause(db,xcl);
  yisrule=wg_rec_is_rule_clause(db,ycl);
  if (xisrule) xatomnr=wg_count_clause_atoms(db,xcl);
  else xatomnr=1;
  if (yisrule) yatomnr=wg_count_clause_atoms(db,ycl);
  else yatomnr=1;
  // reserve sufficient space in derived_termbuf for simple sequential store of atoms:
  // no top-level meta kept
  rlen=(xatomnr+yatomnr-1)*LIT_WIDTH;
  if (rlen==0) {
    g->proof_found=1;
    WR_BD_REASON(g,WR_BD_R_PROOF);
    printf("\nwr_process_paramodulate_result found proof1\n");
    printf("xcl ");
    wr_print_clause(g,xcl);
    printf("\nxcl_as_active ");
    wr_print_clause(g,xcl_as_active);
    printf("\nycl ");
    wr_print_clause(g,ycl);
    printf("\n");
    if (fromflag) {
      printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);     
      g->proof_history=wr_build_para_history(g,xcl_as_active,ycl,0,0,NULL,path,leftflag,fromflag);
    } else {
      printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);
      g->proof_history=wr_build_para_history(g,xcl,xcl_as_active,0,0,NULL,path,leftflag,fromflag);  
    }   
    wr_register_answer(g,NULL,g->proof_history);
    //g->proof_history=wr_build_para_history(g,xcl_as_active,ycl,0,0,NULL,path,leftflag,fromflag);
    return;
  }  
  // experimental: a lower bound of the weight above the queue limit
  if ((g->queue_weight_bound) && (g->qwl_active) && !(g->bd_open) &&
      wr_qwb_drop(g,xcl,xatom,-1,ycl,0,wr_decode_para_termpath_litnr(g,path),
                                (fromflag ? xcl_as_active : xcl),(fromflag ? ycl : xcl_as_active))) {
    wr_qwb_dropped(g);
    WR_BD_REASON(g,WR_BD_R_QUEUE);
    return;
  }
  (g->derived_termbuf)[1]=2; // init termbuf
  rptr=wr_alloc_from_cvec(g,g->derived_termbuf,rlen); 
  if (rptr==NULL) {
    ++(g->stat_internlimit_discarded_cl);
    WR_BD_REASON(g,WR_BD_R_BUFFER);
    wr_alloc_err(g,"could not alloc first buffer in wr_process_paramodulate_result ");
    return; // could not alloc memory, could not store clause
  }  
  //printf("xisrule %d yisrule %d xatomnr %d yatomnr %d rlen %d\n",
  //        xisrule,yisrule,xatomnr,yatomnr,rlen);
  // set up var rename params
  wr_process_resolve_result_setupsubst(g);  
  wr_derived_build_begin(g);
  // store all ready-built atoms sequentially, excluding duplicates
  // and looking for tautology: only for rule clauses needed    
  rpos=0;
  if (xatomnr>1) {    
    tmp=wr_process_resolve_result_aux(g,xcl,xatom,xatomnr,rptr,&rpos,&cutpos1,-1,0);    
    if (!tmp) {
      wr_process_resolve_result_cleanupsubst(g);       
      wr_derived_build_end(g);
      return; 
    }  
  }
  //if (yatomnr>1) { // ???
  tmp=wr_process_resolve_result_aux(g,ycl,0,yatomnr,rptr,&rpos,&cutpos2,path,bterm);
  if (!tmp) {
    wr_process_resolve_result_cleanupsubst(g);   
    wr_derived_build_end(g);
    return;
  }  
  //}
  wr_process_resolve_result_cleanupsubst(g);  
  wr_derived_build_end(g);
  if (rpos==0) {
    g->proof_found=1; 
    WR_BD_REASON(g,WR_BD_R_PROOF);
    if (fromflag) {
      //printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);
      g->proof_history=wr_build_para_history(g,xcl_as_active,ycl,cutpos1,cutpos2,NULL,path,leftflag,fromflag);
    } else {
      //printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);
      g->proof_history=wr_build_para_history(g,xcl,xcl_as_active,cutpos2,cutpos1,NULL,path,leftflag,fromflag);  
    }   
    wr_register_answer(g,NULL,g->proof_history);
    //g->proof_history=wr_build_para_history(g,xcl_as_active,ycl,cutpos1,cutpos2,NULL,path,leftflag,fromflag);
    return;
  } 
  /*
  wr_printf("\nin wr_process_paramodulate_result we got halfbuilt:\n");
  wr_print_halfbuilt_clause(g,rptr,rpos);
  wr_printf("\n");
  */
  // check subsumption and cutoff
  if (g->print_derived_precut_cl) {    
    wr_printf("\nc pre-cut derived by =: ");

    //wr_printf("\n+++ wr_process_paramodulate_result called\n");
    wr_printf("\nxcl and term:\n");
    wr_print_clause(g,xcl); wr_printf(" : ");wr_print_term(g,xatom);
    wr_printf("\nycl:\n");
    wr_print_clause(g,ycl);  //printf(" : ");wr_print_term(g,yatom);
    wr_printf("\naterm:");
    wr_print_term(g,aterm);  wr_printf("\nbterm:");
    wr_print_term(g,bterm);  wr_printf("\npath: %ld\n",path); 
    wr_printf("\nleftflag: %d\n",leftflag); 
    //wr_print_vardata(g);

    if (fromflag) {
      wr_printf("from: ");
    } else {
      wr_printf("into: ");
    }
    wr_printf("\nhalfbuilt res:\n");
    wr_print_halfbuilt_clause(g,rptr,rpos);
  }

  // --
  // demod_derived: rewrite the half-built clause before the cuts; a partial
  // hyperresolution result is not rewritten
#ifdef USE_DEMOD_INDEX
  if (g->demod_derived) {
    (g->demod_this_clause)=0;
    if (!((g->hyperres_strat) && !wr_hyperres_satellite_tmpres(g,rptr,rpos)) &&
        wr_demod_derived(g,rptr,rpos)<0) return;
    // the repair of the literals after the rewriting; an empty clause is a proof
    if ((g->demod_this_clause) && wr_demod_repair(g,rptr,&rpos)<0) return;
    if (rpos==0) {
      wr_demod_add_rewriters(g,0); // the demodulators as parents
      g->proof_found=1;
      WR_BD_REASON(g,WR_BD_R_PROOF);
      if (fromflag) {
        g->proof_history=wr_build_para_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec,path,leftflag,fromflag);
      } else {
        g->proof_history=wr_build_para_history(g,xcl,xcl_as_active,cutpos2,cutpos1,g->cut_clvec,path,leftflag,fromflag);
      }
      wr_register_answer(g,NULL,g->proof_history);
      return;
    }
  }
#endif
#if GKC_WEIGHT_DROP_PLACE==1
  if (!(g->bd_open) && wr_derived_weight_drop_precut(g,rptr,rpos,xatomnr,yatomnr,
                                    (fromflag ? xcl_as_active : xcl),(fromflag ? ycl : xcl_as_active))) {
    WR_BD_REASON(g,WR_BD_R_WEIGHT);
    return;
  }
#endif
  tmp=wr_derived_cl_cut_and_subsume(g,rptr,rpos,NULL);
  if (tmp<0) {
    // clause was subsumed
    WR_BD_REASON(g,WR_BD_R_REDUNDANT);
#ifdef DEBUG      
    wr_printf("\nwr_process_paramodulate_result was subsumed with new subsumer\n");
#endif    
    if (g->print_derived_subsumed_cl) {
      wr_printf("\n- subsumed derived by = ");
      if (fromflag) {
        wr_printf("from: ");
      } else {
        wr_printf("into: ");
      } wr_print_halfbuilt_clause(g,rptr,rpos);
    } 
    return;    
  } else {
    tmp2=0;
    if ((g->use_strong_unit_cutoff) && rpos && !(g->bd_open)) { // back_demod: no cut by kept units
      tmp2=wr_derived_cl_strong_cut(g,rptr,rpos,tmp);
    }
#ifdef USE_DEMOD_INDEX
    if (g->demod_this_clause) wr_demod_add_rewriters(g,tmp+tmp2); // the demodulators as parents
#endif
    if (tmp>0 || tmp2>0) {
      // there were cuts
      if (g->print_derived_precut_cl) {
        wr_printf("\nc post-cut derived by =: ");
        if (fromflag) {
          wr_printf("from: ");
        } else {
          wr_printf("into: ");
        } 
        printf("\n(g->cut_clvec)[0]: %ld\n",(g->cut_clvec)[0]);
        wr_print_clause(g,(gptr)((g->cut_clvec)[1]));
        printf("\n");        
        wr_print_halfbuilt_clause(g,rptr,rpos);
      }
      wr_process_resolve_result_remove_cuts(g,rptr,&rpos,tmp+tmp2);
      (g->stat_derived_cut)++;
      if (rpos==0) {
        g->proof_found=1;  
        WR_BD_REASON(g,WR_BD_R_PROOF);
        if (fromflag) {
          //printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);
          g->proof_history=wr_build_para_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec,path,leftflag,fromflag);
        } else {
          //printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);
          g->proof_history=wr_build_para_history(g,xcl,xcl_as_active,cutpos2,cutpos1,g->cut_clvec,path,leftflag,fromflag);  
        }
        wr_register_answer(g,NULL,g->proof_history);
        //g->proof_history=wr_build_para_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec,path,leftflag,fromflag); 
        return;
      }
    }  
  }
  // --
  

  // remove strong duplicates  
  //printf("\nrpos starts with %d\n",rpos);
  if ((rpos>1) && (g->use_strong_duplicates)) {    
    //printf("\nrpos before %d\n",rpos);
    wr_find_strong_duplicates(g,rptr,&rpos);
    //printf("\nrpos after %d\n",rpos);
  } 

  // now we have stored all subst-into and renamed metas/atoms into rptr: build clause  

  //printf("filled meta/atom new vec, rpos %d\n",rpos);          
  // check whether should be stored as a ruleclause or not
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);  
  // create new record
  // fully formed, storable result
  //partialresflag=0;      
  wr_process_resolve_result_setupquecopy(g); // use g->queue_termbuf as g->build_buffer  
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used
  if (wr_derived_weight_drop_early(g,rptr,rpos,ruleflag,xatomnr,yatomnr)) return;
  if (fromflag) {
    //printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);
    /*
    wr_print_clause(g,xcl_as_active);
    wr_printf("\n");
    wr_print_clause(g,ycl);
    wr_printf("\n");
    */
    history=wr_build_para_history(g,xcl_as_active,ycl,cutpos1,cutpos2,g->cut_clvec,path,leftflag,fromflag);
  } else {
    //printf("\n fromflag %d cutpos1 %d cutpos2 %d leftflag %d\n",fromflag,cutpos1,cutpos2,leftflag);
    history=wr_build_para_history(g,xcl,xcl_as_active,cutpos2,cutpos1,g->cut_clvec,path,leftflag,fromflag);  
  }
  res=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag,history);
  if (!history || !res) {
    // allocation failed
    WR_BD_REASON(g,WR_BD_R_BUFFER);
    return;
  }  
  wr_process_derived_final(g,res,wr_lithash_final(g,rptr,rpos),history,initial_queue_termbuf_next,xcl_as_active,
    0,0,1, 1,xatomnr,yatomnr, 1,0,0,0, "\n+ unit by factor: ","\n+ derived by = ",
    (fromflag ? "from: " : "into: "));
}  

/* -----------

new clause builders 

-------------- */


int wr_process_resolve_result_aux
      (glb* g, gptr cl, gint cutatom, int atomnr, gptr rptr, int* rpos, int* cutpos, 
       gint replpath, gint replterm){
  void *db=g->db;
  int i,j;
  int ruleflag,posfoundflag;
  gint meta,atom,newatom,rmeta;
  int repllitnr=-1,replpos;
  int termpath;

#ifdef DEBUG
  wr_printf("\nwr_process_resolve_result_aux called on atomnr %d with clause and term:\n",atomnr);
  wr_print_clause(g,cl);
  wr_print_term(g,cutatom);
  wr_printf("\n and atomnr %d *rpos %d *cutpos %d replpath %d and replterm:\n",atomnr,*rpos,*cutpos,replpath);
  wr_print_term(g,replterm);
#endif        
  (g->tmp3)++;
  ruleflag=wg_rec_is_rule_clause(db,cl);      
  if (replpath>=0) {
    repllitnr=wr_decode_para_termpath_litnr(g,replpath);  
    *cutpos=repllitnr;
  }  
  for(i=0;i<atomnr;i++) {
    if (!ruleflag) {
      meta=4; // dummy!!!
      atom=encode_record(db,cl);
    } else {
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      atom=wg_get_rule_clause_atom(db,cl,i);
    }  
    if (atom==cutatom) {
      *cutpos=i;
      continue; // drop cut atoms
    }  
    // subst into xatom 
    if (i==repllitnr) {
      replpos=wr_decode_para_termpath_pos(g,replpath);
      termpath=0;
      newatom=wr_build_calc_term_replace(g,atom,replpos,replterm,&termpath);
    } else {
      newatom=wr_build_calc_term(g,atom);
    }  
    if (!meta) {
      // check that no meta is actual 0: we will mark cutoff literals with meta being actual 0
      wr_printf("\n!! unexpected error: atom meta in wr_process_resolve_result_aux is 0\n ");
      WR_BD_REASON(g,WR_BD_R_BUFFER);
      return 0;     
    }  
#ifdef DEBUG
    wr_printf("\nwr_process_resolve_result_aux loop i %d built meta %d and term\n",i,(int)meta);    
    wr_print_term(g,newatom);          
#endif
    if (newatom==WG_ILLEGAL) {
      ++(g->stat_internlimit_discarded_cl);
      WR_BD_REASON(g,WR_BD_R_BUFFER);
      //wr_alloc_err(g,"could not build subst newatom in wr_process_resolve_result ");
      return 0; // could not alloc memory, could not store clause
    }  
    if (newatom==ACONST_TRUE) {
      if (wg_atom_meta_is_neg(db,meta)) continue;
      else { WR_BD_REASON(g,WR_BD_R_REDUNDANT); return 0; } // a true literal, for example s=s
    } 
    if (newatom==ACONST_FALSE) {
      if (wg_atom_meta_is_neg(db,meta)) { WR_BD_REASON(g,WR_BD_R_REDUNDANT); return 0; }
      else continue;      
    }      
    posfoundflag=0;

    // check if xatom present somewhere earlier      
    for(j=0;j < *rpos;j++){
#ifdef DEBUG          
          wr_printf("\nlooking for equal term at pos j %d for newatom: ",j);
          wr_print_term(g,newatom);
          wr_printf(" and atom at pos j %d: ",j);
          wr_print_term(g,rptr[(j*LIT_WIDTH)+LIT_ATOM_POS]);
          wr_printf("\n");
#endif       
      (g->tmp1)++;
      if (wr_equal_term(g,newatom,rptr[(j*LIT_WIDTH)+LIT_ATOM_POS],1)) {        
        rmeta=rptr[(j*LIT_WIDTH)+LIT_META_POS];
        if (!litmeta_negpolarities(meta,rmeta)) {
          //same sign, drop lit
          posfoundflag=1;          
#ifdef DEBUG          
          wr_printf("\nequals found:\n");
          wr_print_term(g,newatom);
          wr_printf("\n");
          wr_print_term(g,rptr[(j*LIT_WIDTH)+LIT_ATOM_POS]);
          wr_printf("\n");
#endif          
          break;                                
        } else {
#ifdef DEBUG           
          wr_printf("\nin wr_process_resolve_result_aux return 0\n");
#endif           
          // negative sign, tautology, drop clause          
          (g->stat_tautologies_discarded)++;
          WR_BD_REASON(g,WR_BD_R_REDUNDANT);
          return 0;
        }            
      }         
    }
    if (!posfoundflag) {  
      // store lit
      rptr[((*rpos)*LIT_WIDTH)+LIT_META_POS]=meta;
      rptr[((*rpos)*LIT_WIDTH)+LIT_ATOM_POS]=newatom;
      ++(*rpos);      
    }       
  }     
 

  return 1; // 1 means clause is still ok. 0 return means: drop clause 
}  

int wr_tautology_cl(glb* g, gptr cl){
  void *db=g->db;
  int i,j,len,xisneg; 
  gint xmeta,xatom,ymeta,yatom;
  
  UNUSED(db); 
  //return 0;
#ifdef DEBUG
  wr_printf("\nwr_tautology_cl called on clause:\n");
  wr_print_clause(g,cl);
  wr_printf("\n"); 
#endif        
  if (cl==NULL) return 0;
  if (!wg_rec_is_rule_clause(db,cl)) return 0;
  len=wg_count_clause_atoms(db,cl);  
  for(i=0;i<len-1;i++) {   
    xmeta=wg_get_rule_clause_atom_meta(db,cl,i);
    xatom=wg_get_rule_clause_atom(db,cl,i);
    xisneg=wg_atom_meta_is_neg(g->db,xmeta);
    //printf("\nxmeta %ld\n",xmeta);
    //printf("\nxmeta masked %ld\n",xmeta&(ATOM_META_CANSUBS_MASK<<SMALLINTSHFT));
    for(j=i+1;j<len;j++) {     
      ymeta=wg_get_rule_clause_atom_meta(db,cl,j);
      //printf("\nymeta %ld\n",ymeta); 
      //printf("\nymeta masked %ld\n",ymeta&(ATOM_META_CANSUBS_MASK<<SMALLINTSHFT));  
      if ((xmeta&(ATOM_META_CANSUBS_MASK<<SMALLINTSHFT))!=(ymeta&(ATOM_META_CANSUBS_MASK<<SMALLINTSHFT))) {
        continue;
      } 
      if ((xisneg && wg_atom_meta_is_neg(g->db,ymeta)) ||
          (!xisneg && !wg_atom_meta_is_neg(g->db,ymeta)))
        continue;
      yatom=wg_get_rule_clause_atom(db,cl,j);  
      if (wr_equal_term(g,xatom,yatom,1)) {
        //printf("\ntautology!!\n");
        return 1; 
      }   
    }
  }  
  return 0; // 0 means clause is ok, 1: tautology
} 


// check if xatom can subsume another atom without instantiating repeating vars
// if yes, drop the atom
// example 1: p(c,X) | p(c,Y) | r(X)  gives  p(c,X) | r(X)
// example 2: p(c,d) | p(c,Y) | r(X)  gives  p(c,d) | r(X)

#define MAX_BLOCKED_LITNR 40

int wr_find_strong_duplicates(glb* g, gptr rptr, int* rpos) {
  void* db;
  int varoccs,x,y,maxpos,foundunique;
  int blockedcount,keepcount,shift,newpos;
  gptr vx,maxpt;
  gint mres,maxnr,xatom,xmeta,yatom,ymeta; //lit1,lit2;
  char blocked[MAX_BLOCKED_LITNR];
    
  UNUSED(db);   
  maxpos=*rpos; 
  wr_clear_varstack(g,g->varstack);
  //vb=g->varbanks; // start from the beginning of varbanks
  g->tmp_unify_vc=((gptr)(g->varstack))+1;
  // first mark repeated vars    
  varoccs=0;
  //wr_print_vardata(g);
  for(x=0; x<maxpos; x++) {
    xatom=rptr[(x*LIT_WIDTH)+LIT_ATOM_POS];
    varoccs+=wr_mark_repeated_vars(g,xatom);
  }
  //wr_print_vardata(g);
  // check if there were any vars
  //printf("\nvaroccs %d\n",varoccs);
  if (!varoccs) {
    // no vars, nothing to clean
    return 0;
  }
   
  // now all non-repeated vars are set to NULL
  // check if there were any nonrepeated vars 
  foundunique=0;  
  vx=(g->varstack);
  ++vx;
  maxnr= *vx;
  //printf("\nmaxnr %d\n",maxnr);
  if (maxnr>2) {    
    maxpt=(g->varstack)+maxnr;    
    for(++vx; vx<maxpt; ++vx) { 
      //printf("\n vx %d var %d val %d ",vx,*vx,decode_var(*vx),*((gptr)(*vx)));
      //wr_print_term(g,*((gptr)(*vx)));
      //printf("\n");       
      if(*((gptr)(*vx))==(gint)NULL) {
        foundunique=1;
        break;
      }      
    }  
  }
  //printf("\nfoundunique %d\n",foundunique);  
  if (!foundunique) {
    wr_clear_varstack(g,g->varstack);
    return 0;
  }
  // now there were some unique vars
  // loop over atoms
   
  // zero blocked array
  memset(blocked,0,MAX_BLOCKED_LITNR);
  blockedcount=0;
  db=g->db;
  // loop over atoms, trying to mark them as blocked to be dropped later
  for(x=0; (x < maxpos) && (x < MAX_BLOCKED_LITNR) ;x++){  
    if (blocked[x]) continue;  
    xmeta=rptr[(x*LIT_WIDTH)+LIT_META_POS];
    xatom=rptr[(x*LIT_WIDTH)+LIT_ATOM_POS];
    //lit1=rpto(g,xatom);
    for(y=x+1; (y < maxpos) && (y < MAX_BLOCKED_LITNR); y++) {
      if (blocked[y]) continue;
      ymeta=rptr[(y*LIT_WIDTH)+LIT_META_POS];      
      if (wg_atom_meta_is_neg(db,xmeta)==wg_atom_meta_is_neg(db,ymeta)) {
        yatom=rptr[(y*LIT_WIDTH)+LIT_ATOM_POS];
        //lit2=rpto(g,yatom);      
        mres=wr_nomatch_term_uniquevars(g,xatom,yatom,1); // uniquestrflag=1
        //printf("\n mres1 %d\n",mres);
        // mres=0 if success, 1 if fails because of vars, 2 if fails because of const/fun
        if (!mres) {
          // match successful, lit1 is more general, drop lit1          
          blocked[x]=(char)1;
          blockedcount++;
        } else if (mres==1) {
          // failed because of vars: try another way
          mres=wr_nomatch_term_uniquevars(g,yatom,xatom,1);
          //printf("\n mres2 %d\n",mres);
          if (!mres) {
            // match successful, lit2 is more general, drop lit2
            blocked[y]=(char)1;
            blockedcount++;
          }  
        } else {
          // failed because of const/fun: do not try more
        }
      }                 
    }
  }  
  wr_clear_varstack(g,g->varstack);
  if (!blockedcount) {
    return 0;
  } 
  /*
  printf("\nfound blockedcount %d and blocked els:\n",blockedcount);
  for(x=0;x<*rpos;x++) {
    printf("el %d blocked %d\n",x,(int)(blocked[x]));
  }
  printf("for halfbuilt cl:\n");
  wr_print_halfbuilt_clause(g,rptr,*rpos);
  printf("\n");
  */

  // here we found a blocked lit
  keepcount=0;
  shift=0;
  for(x=0; (x < *rpos) ; x++){
    if ((x < MAX_BLOCKED_LITNR) && blocked[x]) {
      shift++;
    } else {
      keepcount++;
      if (shift) {
        newpos=x-shift;
        rptr[(newpos*LIT_WIDTH)+LIT_META_POS]=rptr[(x*LIT_WIDTH)+LIT_META_POS];
        rptr[(newpos*LIT_WIDTH)+LIT_ATOM_POS]=rptr[(x*LIT_WIDTH)+LIT_ATOM_POS];
      } 
    }
  }  
  // finally change count
  //*rpos=(*rpos)-blockedcount;
  *rpos=keepcount;
  /*
  printf("simplified halfbuilt cl with *rpos %d:\n",*rpos);
  wr_print_halfbuilt_clause(g,rptr,*rpos);
  printf("\n");
  */
  return blockedcount;  
}

/*
    push all vars to (g->varstack)
    mark repeated vars in as having themselves as value
    mark non-repeated vars as having NULL as value
    return nr of overall var occurrences (0 if none)

    *vc is a pointer to stack counter var
*/

int wr_mark_repeated_vars(glb* g, gint x) {
  void* db;
  gptr xptr;
  int i, start, end, varoccs;  
  gint tmp; // used by VARVAL_F
  gint val;  

#ifdef DEBUG
  wr_printf("wr_mark_repeated_vars called with x %ld ",x);
  wr_print_term(g,x);
  wr_printf("\n");
#endif      
  if (!isdatarec(x)) {
    // now we have a simple value     
    if (isvar(x)) {
      val=(g->varbanks)[decode_var(x)];
      if (val==UNASSIGNED) {
        // var has not been seen before
        // initially, vars are set UNASSIGNED 
        // set it to NULL and push to stack
        SETVAR(x,(gint)NULL,(g->varbanks),(g->varstack),(g->tmp_unify_vc)); 
      } else {
        // var has been seen before
        // set it to itself and do not push to stack
        (g->varbanks)[decode_var(x)]=x;         
#ifdef DEBUG        
        wr_printf("\nvar %d %d marked as repeated\n",x,decode_var(x));            
#endif        
      }
      return 1; // if var found, return 1 
    } 
    return 0;  // no var found
  }   
  // now we have a datarec
  db=g->db;
  xptr=decode_record(db,x);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,xptr); 
  varoccs=0;
  for(i=start;i<end;i++) {
    tmp=wr_mark_repeated_vars(g,xptr[i]);      
    varoccs=varoccs+tmp;
  }
  return varoccs;
} 


int wr_process_instgen_result_aux
      (glb* g, gptr cl, gint cutatom, int atomnr, gptr rptr, int* rpos, int* cutpos, 
       gint replpath, gint replterm){
  void *db=g->db;
  int i,j;
  int ruleflag,posfoundflag;
  gint meta,atom,newatom,rmeta;
  int repllitnr=-1,replpos;
  int termpath;

#ifdef DEBUG
  wr_printf("\nwr_process_instgen_result_aux called on atomnr %d with clause and term:\n",atomnr);
  wr_print_clause(g,cl);
  wr_print_term(g,cutatom);
  wr_printf("\n and atomnr %d *rpos %d *cutpos %d replpath %d and replterm:\n",atomnr,*rpos,*cutpos,replpath);
  wr_print_term(g,replterm);
#endif        
  (g->tmp3)++;
  ruleflag=wg_rec_is_rule_clause(db,cl);      
  if (replpath>=0) {
    repllitnr=wr_decode_para_termpath_litnr(g,replpath);  
    *cutpos=repllitnr;
  }  
  for(i=0;i<atomnr;i++) {
    if (!ruleflag) {
      meta=4; // dummy!!!
      atom=encode_record(db,cl);
    } else {
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      atom=wg_get_rule_clause_atom(db,cl,i);
    }  
    // subst into xatom 
    if (i==repllitnr) {
      replpos=wr_decode_para_termpath_pos(g,replpath);
      termpath=0;
      newatom=wr_build_calc_term_replace(g,atom,replpos,replterm,&termpath);
    } else {
      newatom=wr_build_calc_term(g,atom);
    }  
    if (!meta) {
      // check that no meta is actual 0: we will mark cutoff literals with meta being actual 0
      wr_printf("\n!! unexpected error: atom meta in wr_process_instgen_result_aux is 0\n ");
      return 0;     
    }  
#ifdef DEBUG
    wr_printf("\nwr_process_instgen_result_aux loop i %d built meta %d and term\n",i,(int)meta);    
    wr_print_term(g,newatom);          
#endif
    if (newatom==WG_ILLEGAL) {
      ++(g->stat_internlimit_discarded_cl);
      //wr_alloc_err(g,"could not build subst newatom in wr_process_resolve_result ");
      return 0; // could not alloc memory, could not store clause
    }  
    if (newatom==ACONST_TRUE) {
      if (wg_atom_meta_is_neg(db,meta)) {
        if (g->arith_inst_probe_active) ++(g->tmp_arithinst_deleted_lits);
        continue;
      } else {
        if (g->arith_inst_probe_active) g->tmp_arithinst_tautology=1;
        return 0;
      }
    } 
    if (newatom==ACONST_FALSE) {
      if (wg_atom_meta_is_neg(db,meta)) {
        if (g->arith_inst_probe_active) g->tmp_arithinst_tautology=1;
        return 0;
      } else {
        if (g->arith_inst_probe_active) ++(g->tmp_arithinst_deleted_lits);
        continue;
      }
    }      
    posfoundflag=0;

    // check if xatom present somewhere earlier      
    for(j=0;j < *rpos;j++){
#ifdef DEBUG          
          wr_printf("\nlooking for equal term at pos j %d for newatom: ",j);
          wr_print_term(g,newatom);
          wr_printf(" and atom at pos j %d: ",j);
          wr_print_term(g,rptr[(j*LIT_WIDTH)+LIT_ATOM_POS]);
          wr_printf("\n");
#endif       
      (g->tmp1)++;
      if (wr_equal_term(g,newatom,rptr[(j*LIT_WIDTH)+LIT_ATOM_POS],1)) {        
        rmeta=rptr[(j*LIT_WIDTH)+LIT_META_POS];
        if (!litmeta_negpolarities(meta,rmeta)) {
          //same sign, drop lit
          posfoundflag=1;          
#ifdef DEBUG          
          wr_printf("\nequals found:\n");
          wr_print_term(g,newatom);
          wr_printf("\n");
          wr_print_term(g,rptr[(j*LIT_WIDTH)+LIT_ATOM_POS]);
          wr_printf("\n");
#endif          
          break;                                
        } else {
#ifdef DEBUG           
          wr_printf("\nin wr_process_resolve_result_aux return 0\n");
#endif           
          // negative sign, tautology, drop clause          
          (g->stat_tautologies_discarded)++;
          if (g->arith_inst_probe_active) g->tmp_arithinst_tautology=1;
          return 0;
        }            
      }         
    }
    if (!posfoundflag) {  
      // store lit
      rptr[((*rpos)*LIT_WIDTH)+LIT_META_POS]=meta;
      rptr[((*rpos)*LIT_WIDTH)+LIT_ATOM_POS]=newatom;
      ++(*rpos);      
    }       
  }     
  
  return 1; // 1 means clause is still ok. 0 return means: drop clause 
}  


void wr_process_resolve_result_remove_cuts(glb* g, gptr rptr, int* rpos, int cuts) {
  int i,storepos,tmp;
  gint xatom,xatommeta;

  #ifdef DEBUG
    wr_printf("\nwr_process_resolve_result_remove_cuts called with %d cuts\n",cuts);
  #endif        
          
  storepos=0;        
  for(i=0; i < *rpos; i++) { 
    tmp=i*LIT_WIDTH;
    xatom=rptr[tmp+LIT_ATOM_POS];
    xatommeta=rptr[tmp+LIT_META_POS];    

    if (xatommeta==0) {
      // marked as cut, do nothing  
    } else {
      // not marked as cut
      if (i!=storepos) {
        // shift
        rptr[(storepos*LIT_WIDTH)+LIT_ATOM_POS]=xatom;
        rptr[(storepos*LIT_WIDTH)+LIT_META_POS]=xatommeta;
      }
      storepos++;
    }  
  }
  // store a shorter vec info
  *rpos = *rpos - cuts;
  return;
}



gptr wr_derived_build_cl_from_initial_cl(glb* g, gptr rptr, int rpos, int ruleflag, gint history) {
  gint meta;
  gptr res;
  int i,datalen,tmp;
  gint blt;
  void* db;

  db=g->db;
  if (ruleflag) {   
    // resulting clause was a rule    

    meta=RECORD_META_RULE_CLAUSE;
    datalen=rpos*LIT_WIDTH;
    res=wr_create_raw_record(g,CLAUSE_EXTRAHEADERLEN+datalen,meta,g->build_buffer);
    if (res==NULL) {
      ++(g->stat_internlimit_discarded_cl);
      wr_alloc_err(g,"could not alloc raw record in wr_process_resolve_result ");
      return NULL;
    }  
    for(i=RECORD_HEADER_GINTS;i<(RECORD_HEADER_GINTS+CLAUSE_EXTRAHEADERLEN);i++) {
      res[i]=0;     
    }       
    for(i=0;i<rpos;i++) { 
      tmp=i*LIT_WIDTH; 
      res[tmp+RECORD_HEADER_GINTS+CLAUSE_EXTRAHEADERLEN+LIT_META_POS]=rptr[tmp+LIT_META_POS];
      blt=wr_build_calc_term(g,rptr[tmp+LIT_ATOM_POS]);
      if (blt==WG_ILLEGAL) {
        ++(g->stat_internlimit_discarded_cl);       
        wr_alloc_err(g,"could not build new atom blt in wr_process_resolve_result ");
        return NULL;
      }
      res[tmp+RECORD_HEADER_GINTS+CLAUSE_EXTRAHEADERLEN+LIT_ATOM_POS]=blt;  
      wr_set_history(g,res,history);               
    }
    ++(g->stat_built_cl);    
  } else {
    // resulting clause was not a rule

    /*
    wr_printf("\nwr_derived_build_cl_from_initial_cl notrule case \n");
    wr_print_term_otter(g,rptr[LIT_ATOM_POS],1000);
    wr_printf("\n");
    //wg_print_record(db,rptr[LIT_ATOM_POS]);
    wr_printf("\n");
    */

    meta=RECORD_META_FACT_CLAUSE;
    blt=wr_build_calc_term(g,rptr[LIT_ATOM_POS]);

    /*
    wr_printf("\nwr_derived_build_cl_from_initial_cl notrule case built blt\n");
    wr_print_term_otter(g,blt,1000);
    wr_printf("\n");
    //wg_print_record(db,rptr[LIT_ATOM_POS]);
    wr_printf("\n");
    */

    if (blt==WG_ILLEGAL) {
      ++(g->stat_internlimit_discarded_cl);
      wr_alloc_err(g,"could not build new atom blt in wr_process_resolve_result ");
      return NULL;
    }
    res=otp(db,blt);
    wr_set_history(g,res,history); 
    res[RECORD_META_POS]=meta;
    ++(g->stat_built_cl);

    /*
    wr_printf("\nwr_derived_build_cl_from_initial_cl notrule case built res\n");
    wr_print_clause(g,res) ;
    wr_printf("\n");
    //wg_print_record(db,rptr[LIT_ATOM_POS]);
    wr_printf("\n");
    */

  } 
  return res;
}

/* -----------

helpers

-------------- */


/* ---------------------

 checks

 ------------------------ */


int wr_derived_weight_check(glb* g, double avg, int weight,  int size, int depth, int length, int xatomnr, int yatomnr) {
  //int res=1;
  // first immediate weight limits
  //printf(" avg %f ",avg);
  //printf("\n weight %d size %d depth %d length %d \n",weight,size,depth,length);

  if (depth>HARD_DEPTH_LIMIT) { WR_BD_REASON(g,WR_BD_R_LIMIT); return 0; }
  if (size>HARD_SIZE_LIMIT) { WR_BD_REASON(g,WR_BD_R_LIMIT); return 0; }
  // back_demod: the rewritten form of an active clause is smaller than the
  // clause in the ordering; only the hard limits above drop it
  if (g->bd_open) return 1;

  if ((g->cl_keep_weightlimit) && weight>(g->cl_keep_weightlimit)) { WR_BD_REASON(g,WR_BD_R_WEIGHT); return 0; }
  if ((g->cl_keep_sizelimit) && size>(g->cl_keep_sizelimit)) { WR_BD_REASON(g,WR_BD_R_LIMIT); return 0; }
  if ((g->cl_keep_depthlimit) && depth>(g->cl_keep_depthlimit)) { WR_BD_REASON(g,WR_BD_R_LIMIT); return 0; }
  if ((g->cl_keep_lengthlimit) && length>(g->cl_keep_lengthlimit)) { WR_BD_REASON(g,WR_BD_R_LIMIT); return 0; }

  //printf("\npassed 1\n");
  // next dynamic extra limits from space use

  
  // if more than half of the space used, do not store big clauses
  if (((g->queue_termbuf)[1]-1) * 2 > ((g->queue_termbuf)[0]) ) {      
    if ( ((g->queue_termbuf)[1]-1) > ((g->queue_termbuf)[0]) * (7.0/8.0) ) {
      // if more than 7/8 used, do not store anything
      if (1) {
        //printf("\n--- cur %d restored %d c %d lim %f \n",CVEC_NEXT(g->build_buffer),initial_queue_termbuf_next,((g->queue_termbuf)[0]),((g->queue_termbuf)[0]) * (7.0/8.0)); 
        WR_BD_REASON(g,WR_BD_R_QUEUE);
        return 0;
      }     
    } else if ( ((g->queue_termbuf)[1]-1) > ((g->queue_termbuf)[0]) * (3.0/4.0) ) {
      // if more than 3/4 used, store only twice smaller than average weight
      if (weight*2>=avg) {
        //printf("\n-- cur %d restored %d c %d lim %f \n",CVEC_NEXT(g->build_buffer),initial_queue_termbuf_next,((g->queue_termbuf)[0]),((g->queue_termbuf)[0]) * (3.0/4.0)); 
        WR_BD_REASON(g,WR_BD_R_QUEUE);
        return 0;     
      }
    } else if (weight>=avg) {
      // more than half but less than 3/4 used: store only smaller than average height
      //printf("\n- cur %d restored %d \n",CVEC_NEXT(g->build_buffer),initial_queue_termbuf_next); 
      WR_BD_REASON(g,WR_BD_R_QUEUE);
      return 0;
    } 
  }
  
  //printf("\npassed 2\n");
  // similarly, do not store if little time left
  
  //printf(" pratio %f ",g->passed_ratio);

#ifdef NONLENGTHENING_ONLY
// EXPERIMENTAL TEMPORARY!!!
    if ((g->passed_ratio)>0) {
      if (xatomnr && yatomnr) {        
        if ((g->passed_ratio)>0.5) { 
          //wr_printf(" over 0.5 ");          
          if (length>xatomnr || length>yatomnr) {
            (g->stat_weight_discarded_cl)++;
            if (g->print_derived_cl) wr_printf("\n -lengthlimit for over 0.5 %d by parents %d %d ",length,xatomnr,yatomnr);       
            return 0;
          }
        } else if ((g->passed_ratio)>0.1) { 
          //wr_printf(" over 0.1 "); 
          if (length>xatomnr && length>yatomnr) {
            (g->stat_weight_discarded_cl)++;
            if (g->print_derived_cl) wr_printf("\n -lengthlimit for over 0.1  %d by parents %d %d ",length,xatomnr,yatomnr);       
            return 0;
          }
        }      
      }    
    }
    /*
    if (length>xatomnr && length>yatomnr & xatomnr & yatomnr) {
      (g->stat_weight_discarded_cl)++;
      if (g->print_derived_cl) wr_printf("\n -lengthlimit %d by parents %d %d ",length,xatomnr,yatomnr);       
      return;
    } 
    */ 
#endif
  float endgcoeff=1.0;

  if ((g->passed_ratio)>0) {
    if ((g->passed_ratio)<(0.5*endgcoeff)) { 
      //wr_printf(" less than 0.5 "); 
      return 1; 
    }
    /*
    if (length>xatomnr && length>yatomnr & xatomnr & yatomnr) {
      (g->stat_weight_discarded_cl)++;
      if (g->print_derived_cl) wr_printf("\n -lengthlimit %d by parents %d %d ",length,xatomnr,yatomnr);       
      return;
    }  
    */
    if ((g->passed_ratio)>(0.90*endgcoeff)) { 
      //wr_printf(" over 90 %f ",(g->passed_ratio)); 
      WR_BD_REASON(g,WR_BD_R_TIME);
      return 0; 
    }
    if ((g->passed_ratio)>(0.7*endgcoeff) && (weight*2>=avg)) { 
      //wr_printf(" over 0.7 %f ",(g->passed_ratio)); 
      WR_BD_REASON(g,WR_BD_R_TIME);
      return 0;
    }
    if ((g->passed_ratio)>(0.5*endgcoeff) && (weight>=avg)) { 
      //wr_printf(" over 0.5 %f ",(g->passed_ratio)); 
      WR_BD_REASON(g,WR_BD_R_TIME);
      return 0; 
    }
  }
  //printf("\npassed 3\n");
  return 1; 
}  


/* unit propagation: the clause ycl without its literal k, which the unit
   ucl cuts (equal or a variant, so no substitution is needed); it goes
   through the forward checks and the final steps of a derived clause, with
   the history of a resolution of ucl and ycl */

void wr_up_derive_shorter(glb* g, gptr ucl, gptr ycl, int k) {
  void* db=g->db;
  UNUSED(db);
  int ylen, i, rpos, tmp, ruleflag;
  gptr rptr, res;
  gint history, initial_queue_termbuf_next;
  ylen=wg_count_clause_atoms(db,ycl);
  (g->derived_termbuf)[1]=2; // init termbuf
  rptr=wr_alloc_from_cvec(g,g->derived_termbuf,(ylen-1)*LIT_WIDTH);
  if (rptr==NULL) {
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc first buffer in wr_up_derive_shorter ");
    return;
  }
  rpos=0;
  for(i=0;i<ylen;i++) {
    if (i==k) continue;
    rptr[rpos*LIT_WIDTH+LIT_META_POS]=wg_get_rule_clause_atom_meta(db,ycl,i);
    rptr[rpos*LIT_WIDTH+LIT_ATOM_POS]=wg_get_rule_clause_atom(db,ycl,i);
    rpos++;
  }
  tmp=wr_derived_cl_cut_and_subsume(g,rptr,rpos,NULL);
  if (tmp<0) return; // subsumed
  if (tmp>0) {
    wr_process_resolve_result_remove_cuts(g,rptr,&rpos,tmp);
    if (rpos==0) {
      g->proof_found=1;
      g->proof_history=wr_build_resolve_history(g,ucl,ycl,0,k,g->cut_clvec);
      wr_register_answer(g,NULL,g->proof_history);
      return;
    }
  }
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);
  wr_process_resolve_result_setupquecopy(g); // use g->queue_termbuf as g->build_buffer
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used
  history=wr_build_resolve_history(g,ucl,ycl,0,k,g->cut_clvec);
  res=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag,history);
  if (!history || !res) return;
  (g->stat_up_derived)++;
  { int kept0=(g->stat_kept_cl);
  // no weight check: the longer clause passed it, it is unusable now, and
  // the shorter clause is not heavier
  wr_process_derived_final(g,res,wr_lithash_final(g,rptr,rpos),history,initial_queue_termbuf_next,ucl,
    0,1,0, 0,1,ylen, 1,0,0,0, "\n+ unit by propagation: ","\n+ derived by propagation: ",NULL);
  if ((g->stat_kept_cl)>kept0) wr_up_set_repl(g,ycl,res); }
}

gint wr_add_cl_to_unithash(glb* g, gptr cl, gint clmeta) {
  return wr_add_cl_to_unithash_h(g,cl,clmeta,NULL);
}

/* wr_add_cl_to_unithash; lithash: the literal hashes of cl by position, or NULL */

gint wr_add_cl_to_unithash_h(glb* g, gptr cl, gint clmeta, gint* lithash) {
  int len;
  gptr xatom;
  gint hash;
  void* db;

  db=g->db;   
  UNUSED(db);
  if (wg_rec_is_fact_clause(db,cl)) len=1;
  else len=wg_count_clause_atoms(db,cl);
  
  //printf("\nwr_add_cl_to_unithash:\n");
  //wr_print_clause(g,cl);
  //printf("\nlen %d wg_rec_is_rule_clause %d\n",len,wg_rec_is_rule_clause(db,cl));

  if (len==1) { //} && wg_atom_meta_is_ground(db,clmeta)) { //} && wg_rec_is_rule_clause(db,cl)) {
    if (wg_rec_is_rule_clause(db,cl)) {
      xatom=rotp(g,wg_get_rule_clause_atom(db,cl,0));        
    } else {
      xatom=cl;
    }  
    if (lithash) hash=lithash[0];
    else hash=wr_lit_hash(g,rpto(g,xatom));
    hash=wr_lit_hash_unit(g,rpto(g,xatom),hash); // the hash of the unit tables
    if ((g->unit_propagate) || (g->unit_backsubsume)) wr_up_unit(g,cl);
    if (((g->unit_cut_match) || (g->unit_subsume_match) || (g->pick_full_simplify)) && (g->unit_tree_units)!=2)
      wr_ucm_insert(g,cl,xatom,wg_atom_meta_is_neg(db,clmeta) ? 1 : 0);
    //printf("\nhash for storing is %d\n",(int)hash);
    if (wg_atom_meta_is_neg(db,clmeta)) {
      //printf("\nneg\n");
      wr_push_termhash(g,rotp(g,g->hash_neg_groundunits),hash,xatom,cl);
#ifdef SHARED_DERIVED      
      printf("\nstarting to copy,cl is:\n");
      wr_print_clause(g,cl);
      wg_print_record(db,cl);
      gptr newcl,newxatom,tmp_buffer;
      tmp_buffer=g->build_buffer;
      g->build_buffer=NULL;
      newcl=rotp(g,wr_copy_record(g,rpto(g,cl))); 
      printf("\ncopied, result is:\n");
      wr_print_clause(g,newcl);
      printf("\n");
      wg_print_record(db,newcl);
      printf("\n");
      g->build_buffer=tmp_buffer;
      if (wg_rec_is_rule_clause(db,newcl)) {
        newxatom=rotp(g,wg_get_rule_clause_atom(db,newcl,0));        
      } else {
        newxatom=newcl;
      } 
      printf("\nstarting to push to termhash\n"); 
      wr_push_termhash(g,rotp(g,g->shared_hash_neg_groundunits),hash,newxatom,newcl);
      printf("\npushed to termhash\n"); 
      wr_print_termhash(g,rotp(g,g->shared_hash_neg_groundunits));
      printf("\nsharing finished ok\n");
#endif      
      //wr_print_termhash(g,rotp(g,g->hash_neg_groundunits));
    } else {
      //printf("\npos\n");
      wr_push_termhash(g,rotp(g,g->hash_pos_groundunits),hash,xatom,cl); 
#ifdef SHARED_DERIVED      
      //wr_push_termhash(g,rotp(g,g->shared_hash_pos_groundunits),hash,xatom,cl);
#endif      
      //wr_print_termhash(g,rotp(g,g->hash_pos_groundunits));      
    }      
#ifdef DEBUGHASH    
    wr_printf("\ng->hash_neg_groundunits after adding:");      
    wr_print_termhash(g,rotp(g,g->hash_neg_groundunits));
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_neg_groundunits));
    wr_printf("\ng->hash_pos_groundunits after adding:");   
    wr_print_termhash(g,rotp(g,g->hash_pos_groundunits));   
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_pos_groundunits));
#ifdef SHARED_DERIVED    
    wr_printf("\ng->shared_hash_neg_groundunits after adding:");      
    wr_print_termhash(g,rotp(g,g->shared_hash_neg_groundunits));
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_neg_groundunits));
    wr_printf("\ng->shared_hash_pos_groundunits after adding:");   
    wr_print_termhash(g,rotp(g,g->shared_hash_pos_groundunits));   
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_pos_groundunits));
#endif    
#endif
    // for pushed units return hash of the unit
    return hash;
  }
  // if not pushed, i.e. not unit, return -1 to mark this
  return -1;
}



gint wr_add_cl_to_doublehash(glb* g, gptr cl) {
  return wr_add_cl_to_doublehash_h(g,cl,NULL);
}

/* wr_add_cl_to_doublehash; lithash: the literal hashes of cl by position, or NULL */

gint wr_add_cl_to_doublehash_h(glb* g, gptr cl, gint* lithash) {
  int len,pos;
  gptr xatom;
  gint hash;
  gint litmeta;
  void* db;

  db=g->db;   
  UNUSED(db);
#ifdef DEBUG
  // an entry must stay valid for the whole run: given_termbuf and
  // derived_termbuf are reused
  if ((g->given_termbuf && cl>=(g->given_termbuf) &&
       cl<(g->given_termbuf)+CVEC_LEN(g->given_termbuf)) ||
      (g->derived_termbuf && cl>=(g->derived_termbuf) &&
       cl<(g->derived_termbuf)+CVEC_LEN(g->derived_termbuf))) {
    wr_printf("\nerror: wr_add_cl_to_doublehash got a clause in a reused buffer\n");
  }
#endif
  if (wg_rec_is_fact_clause(db,cl)) return -1;
  else len=wg_count_clause_atoms(db,cl);
  
  //printf("\nwr_add_cl_to_doublehash:\n");
  //wr_print_clause(g,cl);
  //printf("\nlen %d wg_rec_is_rule_clause %d\n",len,wg_rec_is_rule_clause(db,cl));

  if (len==2) { //} && wg_atom_meta_is_ground(db,clmeta)) { //} && wg_rec_is_rule_clause(db,cl)) {
    // double_cut_pick_match: the table by predicate symbols and signs
    if (g->double_cut_pick_match) wr_push_doublepred(g,cl);
#ifdef USE_LIT_HASH64
    gint ph[2];   // literal hashes and signs for the pair table
    int pneg[2];
#endif
    for(pos=0; pos<2; pos++) {     
      xatom=rotp(g,wg_get_rule_clause_atom(db,cl,pos));
      litmeta=wg_get_rule_clause_atom_meta(db,cl,pos);
      if (lithash) hash=lithash[pos];
      else hash=wr_lit_hash(g,rpto(g,xatom));
#ifdef USE_LIT_HASH64
      ph[pos]=hash;
      pneg[pos]=wg_atom_meta_is_neg(db,litmeta);
#endif
      //printf("\nhash for storing is %d\n",(int)hash);
      if (wg_atom_meta_is_neg(db,litmeta)) {
        //printf("\nneg\n");
        wr_push_termhash(g,rotp(g,g->hash_neg_grounddoubles),hash,xatom,cl); 
        //wr_print_termhash(g,rotp(g,g->hash_neg_groundunits));
      } else {
        //printf("\npos\n");
        wr_push_termhash(g,rotp(g,g->hash_pos_grounddoubles),hash,xatom,cl); 
  #ifdef SHARED_DERIVED      
        //wr_push_termhash(g,rotp(g,g->shared_hash_pos_groundunits),hash,xatom,cl);
  #endif      
        //wr_print_termhash(g,rotp(g,g->hash_pos_groundunits));      
      }     
    }   
#ifdef DEBUGHASH    
    wr_printf("\ng->hash_neg_grounddoubles after adding:");      
    wr_print_termhash(g,rotp(g,g->hash_neg_grounddoubles));
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_neg_grounddoubles));
    wr_printf("\ng->hash_pos_grounddoubles after adding:");   
    wr_print_termhash(g,rotp(g,g->hash_pos_grounddoubles));   
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_pos_grounddoubles));
#ifdef SHARED_DERIVED    
    wr_printf("\ng->shared_hash_neg_grounddoubles after adding:");      
    wr_print_termhash(g,rotp(g,g->shared_hash_neg_grounddoubles));
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_neg_grounddoubles));
    wr_printf("\ng->shared_hash_pos_grounddoubles after adding:");   
    wr_print_termhash(g,rotp(g,g->shared_hash_pos_grounddoubles));   
    //wr_clterm_hashlist_print(g,rotp(g,g->hash_pos_grounddoubles));
#endif    
#endif
#ifdef USE_LIT_HASH64
    wr_push_doublepair(g,cl,ph[0],pneg[0],ph[1],pneg[1]);
#endif
    // for pushed units return hash of the unit
    return hash;
  }
  // if not pushed, i.e. not unit, return -1 to mark this
  return -1;
}

int wr_process_resolve_result_isrulecl(glb* g, gptr rptr, int rpos) {
  void* db;
  int stopflag,ruleflag, len, i;
  gint meta, atom, term;
  gptr atomptr;
  
  if (rpos!=1) {
    return 1;
  } else {  
    // only clauses of len 1 check further
    db=g->db;
    stopflag=0;
    ruleflag=1;
    meta=rptr[LIT_META_POS];
    atom=rptr[LIT_ATOM_POS];     
    if (isdatarec(atom) && !wg_atom_meta_is_neg(db,meta)) {
      atomptr=decode_record(db,atom);
      len=get_record_len(atomptr);
      for(i=(g->unify_firstuseterm); i<len; i++) {
        term = get_field(atomptr,i);
        if (isdatarec(term) || isvar(term)) {
          stopflag=1;
          break;
        }        
      }
      if (!stopflag) {
        // really factclause 
        ruleflag=0;
      }  
    }
    return ruleflag;
  } 
}  

/**
 return -1 if not pure answer-clause, nr of ans literals otherwise

 */ 

int wr_cl_derived_is_answer(glb* g,gptr cl) {
  int len;
  int i;
  int ansnr;
  gint atom; //,meta;

  if (cl==NULL) return -1;
  ansnr=0;
  if (!wg_rec_is_rule_clause(g->db,cl)) {
    // fact clause
    len=1;
    atom=rpto(g,cl);
    //wr_print_term(g,atom);
    //printf("\n");
    if (wr_answer_lit(g,atom)) ansnr=1;    
  } else {
    // rule clause
    len=wg_count_clause_atoms(g->db,cl);   
    for(i=0;i<len;i++) {
      atom=wg_get_rule_clause_atom(g->db,cl,i);
      if (wr_answer_lit(g,atom)) ansnr++;      
    }
  } 
  if (ansnr==len) return ansnr;
  else return -1;    
}


/**
  satellite is a fully-built hypperesolution result, not temporary result
  
*/

int wr_hyperres_satellite_cl(glb* g,gptr cl) {
  int len;
  int i;
  gint meta;
  
  if (cl==NULL) return 0;
  if (!wg_rec_is_rule_clause(g->db,cl)) {
    // fact clause (hence always positive)
    //if (g->negpref_strat) return 1;
    //else return 0;    
    return 1;
  } else {
    // rule clause: check if contains only non-preferred
    len=wg_count_clause_atoms(g->db,cl);
    for(i=0;i<len;i++) {
      meta=wg_get_rule_clause_atom_meta(g->db,cl,i);
      if (wg_atom_meta_is_neg(g->db,meta)) {
        //if (g->negpref_strat) return 0;
        return 0;
      } else {
        //if (g->pospref_strat) return 0;  
      }        
    }
    //printf("\n wr_hyperres_satellite_cl returns 1\n");
    return 1;    
  }      
} 

/**
  satellite is a fully-built hypperesolution result, not temporary result
  

*/  


int wr_hyperres_satellite_tmpres(glb* g,gptr tmpres, int respos) {
  int i;
  gint tmeta;
    
  for(i=0;i<respos;i++) {
    tmeta=tmpres[(i*LIT_WIDTH)+LIT_META_POS];
    if (wg_atom_meta_is_neg(g->db,tmeta)) {
      //if (g->negpref_strat) return 0;
      return 0;
    } else {
      //if (g->pospref_strat) return 0;  
      //return 1;
    }        
  }
  return 1;    
} 



/* -----------

setups for building

-------------- */

void wr_process_resolve_result_setupsubst(glb* g) {
  g->build_rewrite=0;   // default is no rewriting during building
  g->build_subst=1;     // subst var values into vars
  g->build_calc=0;      // do fun and pred calculations
  g->build_dcopy=0;     // copy nonimmediate data (vs return ptr)
  //g->build_buffer=NULL; // build everything into tmp buffer (vs main area)
  (g->given_termbuf)[1]=2; // reuse given_termbuf
  g->build_buffer=g->derived_termbuf;
  //g->build_buffer=g->queue_termbuf;
  g->build_rename=1;   // do var renaming
  g->build_rename_maxseenvnr=-1; // tmp var for var renaming
  g->build_rename_vc=0;    // tmp var for var renaming 
  g->build_rename_banknr=3; // nr of bank of created vars
  // points to bank of created vars
  g->build_rename_bank=(g->varbanks)+((g->build_rename_banknr)*NROF_VARSINBANK);  
  g->use_comp_funs=g->use_comp_funs_strat;
}

void wr_process_resolve_result_cleanupsubst(glb* g) {
  int i;
  
  for(i=0;i<g->build_rename_vc;i++) {
    (g->build_rename_bank)[i]=UNASSIGNED;
  }  
}  

void wr_process_resolve_result_setupgivencopy(glb* g) {
  g->build_rewrite=0;   // default is no rewriting during building
  g->build_subst=0;     // subst var values into vars
  g->build_calc=0;      // do fun and pred calculations
  g->build_dcopy=0;     // copy nonimmediate data (vs return ptr)
  //g->build_buffer=NULL; // build everything into tmp buffer (vs main area)
  //(g->given_termbuf)[1]=2; // reuse given_termbuf
  //g->build_buffer=g->given_termbuf;
  //g->build_buffer=g->given_termbuf;
  //g->build_buffer=NULL;  // PROBLEM WAS HERE: given_termbuf not ok here  
  g->build_rename=0;   // do var renaming   
  g->use_comp_funs=0;
}


void wr_process_resolve_result_setupquecopy(glb* g) {
  g->build_subst=0;     // subst var values into vars
  g->build_calc=0;      // do fun and pred calculations
  g->build_dcopy=0;     // copy nonimmediate data (vs return ptr)
  //g->build_buffer=NULL; // build everything into tmp buffer (vs main area)
  //(g->given_termbuf)[1]=2; // reuse given_termbuf
  g->build_buffer=g->queue_termbuf;
  g->build_rename=0;   // do var renaming   
  g->use_comp_funs=0;
}

void wr_process_resolve_result_setuphypercopy(glb* g) {
  g->build_rewrite=0;   // default is no rewriting during building
  g->build_subst=0;     // subst var values into vars
  g->build_calc=0;      // do fun and pred calculations
  g->build_dcopy=0;     // copy nonimmediate data (vs return ptr)
  //g->build_buffer=NULL; // build everything into tmp buffer (vs main area)
  //(g->given_termbuf)[1]=2; // reuse given_termbuf
  g->build_buffer=g->hyper_termbuf;
  g->build_rename=0;   // do var renaming   
  g->use_comp_funs=0;
}

void wr_process_resolve_result_setupclpickstackcopy(glb* g) {
  g->build_rewrite=0;   // default is no rewriting during building
  g->build_subst=0;     // subst var values into vars
  g->build_calc=0;      // do fun and pred calculations
  g->build_dcopy=0;     // copy nonimmediate data (vs return ptr)
  //g->build_buffer=NULL; // build everything into tmp buffer (vs main area)
  //(g->given_termbuf)[1]=2; // reuse given_termbuf
  g->build_buffer=g->queue_termbuf;
  g->build_rename=0;   // do var renaming   
  g->use_comp_funs=0;  
}  

void wr_process_simp_setupquecopy(glb* g) {
  g->build_rewrite=0;   // default is no rewriting during building  
  g->build_subst=0;     // subst var values into vars
  g->build_calc=0;      // do fun and pred calculations
  g->build_dcopy=0;     // copy nonimmediate data (vs return ptr)
  //g->build_buffer=NULL; // build everything into tmp buffer (vs main area)
  //(g->given_termbuf)[1]=2; // reuse given_termbuf
  g->build_buffer=g->queue_termbuf;
  g->build_rename=1;   // do var renaming   
  g->use_comp_funs=0;
  /* 
  g->build_rename=1;   // do var renaming
  g->build_rename_maxseenvnr=-1; // tmp var for var renaming
  g->build_rename_vc=0;    // tmp var for var renaming 
  g->build_rename_banknr=3; // nr of bank of created vars
  // points to bank of created vars
  g->build_rename_bank=(g->varbanks)+((g->build_rename_banknr)*NROF_VARSINBANK);
  */
}




#ifdef __cplusplus
}
#endif
