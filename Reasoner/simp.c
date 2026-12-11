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
 *  Simplification of clauses.
 *
 */

/* ====== Includes =============== */


#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"
#include "../Db/dballoc.h"  // for ACONST_TRUE/FALSE
  
/* ====== Private headers and defs ======== */

//#define DEBUG
//#undef DEBUG
#define QUIET
//#undef QUIET

#define USE_RES_TERMS // loop over active clauses in wr_resolve_binary_all_active

/* ======= Private protos ================ */


/* ====== Functions ============== */


/* pick_full_simplify: a picked fact clause (one positive literal) whose
   atom a stored negative unit covers (equal or more general) is cut to the
   empty clause: a proof, with the cutter and the demodulators as parents */

static int wr_pick_fact_cut(glb* g, gptr cl, gint atom) {
  cvec fb=NULL;
  if (!(g->pick_full_simplify)) return 0;
  if ((int)((g->cut_clvec)[0])<=2) return 0; // no room for the cut, as in the rule branch
  if (wr_atom_cut_and_subsume(g,atom,0,&fb,0)!=1) return 0; // a positive literal, no subsumption
  (g->cut_clvec)[1]=(gint)fb;
  (g->cut_clvec)[2]=(gint)NULL;
  g->proof_found=1;
  g->proof_history=wr_build_simplify_history(g,cl,g->cut_clvec,g->rewrite_clvec);
  wr_register_answer(g,NULL,g->proof_history);
  return 1;
}

/* the rewriting of the picked clause (in queue_termbuf) has the limits of
   demod_derived: WR_DEMOD_RW_LIMIT rewrites, and under LPO WR_DEMOD_WORDS_LPO
   words of the buffer. At the limit of rewrites the clause is kept as far as
   it was rewritten. At the LPO word cap the clause is kept as it was: a term
   kept at the cap could be millions of words, the given clause, and the
   start of further rounds of the pick (pick_full_simplify) that each add as
   many words. A full buffer during this rewriting is no allocation error
   either: wr_alloc_from_cvec sets pick_rewrite_overflow, and the picked clause
   is kept as it was (wr_pick_rewrite_overflow) */

static int pick_capped=0; // 1: the rewriting of the pick stopped at the LPO word cap

static gint pick_lensave=0; // test_rewrite_buffer_words: the length of the buffer to restore

static void wr_pick_rewrite_begin(glb* g) {
  pick_lensave=wr_test_buffer_lower(g,g->build_buffer);
  wr_rewrite_watch_begin(g,g->build_buffer);
  (g->pick_rewrite_active)=1;
  (g->pick_rewrite_overflow)=0;
}

static void wr_pick_rewrite_end(glb* g) {
  if (pick_lensave) { CVEC_LEN(g->build_buffer)=pick_lensave; pick_lensave=0; }
  if ((g->demod_rw_hit)==1 || (g->demod_rw_hit)==2) (g->stat_pick_rw_limit)++;
  pick_capped=((g->demod_rw_hit)==2);
  wr_rewrite_watch_end(g,g->build_buffer);
  (g->demod_rw_hit)=0;
  (g->pick_rewrite_active)=0;
}

/* after a full buffer in the rewriting of the picked clause: the buffer
   position goes back to the mark (nothing built after it is kept), the
   demodulators and cuts recorded for the abandoned rewriting are dropped, and
   the caller returns the picked clause unchanged; the caller of wr_simplify_cl
   clears the variable stack */

static void wr_pick_rewrite_overflow(glb* g, gint mark) {
  CVEC_NEXT(g->build_buffer)=mark;
  (g->build_rewrite)=0;
  (g->pick_rewrite_overflow)=0;
  (g->rewrite_clvec)[1]=2;
  (g->cut_clvec)[1]=(gint)NULL;
  (g->tmp_rewrites)=0;
  if (!pick_capped) (g->stat_pick_rw_overflow)++;
  pick_capped=0;
}

gptr wr_simplify_cl(glb* g, gptr cl, gptr cl_metablock) {
#ifdef USE_LIT_HASH64
  gint pairhashbuf[DOUBLEPAIR_MAXLEN]; // literal hashes of xcl for the pair table
  int pairhashes_ready=0, k;
#endif
  
  //void* db=g->db;
  gptr res;
  gint history; //resmeta,
  gint initial_queue_termbuf_next;
  int i;
  int len, rlen;
  int tmp, tmp2, cuts, calccuts, doublecut_found=0, rewritten_atoms=0;
  cvec foundbucket;
  cvec foundbucket2;
  gptr rptr;
  int rpos;
  int ruleflag;
  gptr xcl;
  gint xatom,yatom;
  gint xmeta;  
  gint prev_rewrites=0;
   
#ifdef DEBUG
  wr_printf("\nwr_simplify_cl called with ");
  wr_print_clause(g,cl); 
  wr_printf("\n"); 
#endif

  if (WR_AVATAR(g)) wr_avatar_context(g,cl,NULL);
  (g->tmp_rewrites)=0;
  (g->ucm_pick_self)=cl; // the unit trees leave the picked clause out
  // do not process non-rule clauses for now
  if (! wg_rec_is_rule_clause(db,cl)) {

    // not a ruleclause 

    len=1;
    // here we could only find a contradiction or calc tautology
    // first try to compute
    (g->cut_clvec)[1]=(gint)NULL;    
    (g->rewrite_clvec)[1]=2; // no demodulator of an earlier clause in a history
    (g->build_buffer)=g->queue_termbuf;

    //meta=RECORD_META_FACT_CLAUSE;
    //blt=wr_build_calc_term(g,rptr[LIT_ATOM_POS]);
    if ((g->use_rewrite_terms_strat) && (g->have_rewrite_terms)) (g->build_rewrite)=1;
    if ((g->build_rewrite) ||
        ((g->use_comp_funs) && wr_computable_termptr(g,cl)) ) {
      // can rewrite    
      (g->rewrite_clvec)[1]=2; // first free elem 
      initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer);
      prev_rewrites=(g->tmp_rewrites); // to check later if rewrites were done
      wr_pick_rewrite_begin(g);
      yatom=wr_build_calc_term(g,rpto(g,cl));      
      wr_pick_rewrite_end(g);
      (g->build_rewrite)=0;
      if ((g->pick_rewrite_overflow) || pick_capped) {
        // a build cut by the full buffer or the LPO word cap is never kept
        wr_pick_rewrite_overflow(g,initial_queue_termbuf_next);
        if (wr_pick_fact_cut(g,cl,rpto(g,cl))) return NULL;
        return cl;
      }
      if (g->print_litterm_selection) {                
        wr_printf("\nrewritten to: ");
        wr_print_term(g,yatom);       
      }   
      //CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored ??
      if (yatom==WG_ILLEGAL) {
        ++(g->stat_internlimit_discarded_cl);
        wr_alloc_err(g,"could not alloc first buffer in wr_simplify_cl ");
        CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
        return NULL;
      } else if (yatom==ACONST_TRUE) {
        // do not use, tautologically true          
        CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
        return NULL; 
      } else if (yatom==ACONST_FALSE) {
        // should cut
        //printf("\n proof founy \n");
        g->proof_found=1;    
        history=wr_build_simplify_history(g,cl,NULL,g->rewrite_clvec);
        g->proof_history=history; 
        wr_register_answer(g,NULL,g->proof_history);
        return NULL;     
      } 
      if (prev_rewrites==(g->tmp_rewrites)) {
        // no rewrites done
        CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
        if (wr_pick_fact_cut(g,cl,rpto(g,cl))) return NULL;
        return cl;
      } else {
        // rewrites done
        if (wr_pick_fact_cut(g,cl,yatom)) return NULL;
        res=rotp(g,yatom);        
        history=wr_build_simplify_history(g,cl,g->cut_clvec,g->rewrite_clvec);
        wr_set_history(g,res,history); 
        //resmeta=wr_calc_clause_meta(g,res,cl_metablock);
        //wr_add_cl_to_unithash(g,res,resmeta);
        return res;       
      } 
    } else {
      // no rewrites possible
      if (wr_pick_fact_cut(g,cl,rpto(g,cl))) return NULL;
      return cl; 
    }    
  } else {
    len=wg_count_clause_atoms(db,cl);
  } 

  // ruleclause

  // reserve sufficient space in termbuf for simple sequential store of atoms:
  // no top-level meta kept
  rlen=len*LIT_WIDTH;  
  (g->derived_termbuf)[1]=2; // init termbuf
  // rptr will hold the new, simplified (shorter) clause
  rptr=wr_alloc_from_cvec(g,g->derived_termbuf,rlen); 
  if (rptr==NULL) {
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc first buffer in wr_simplify_cl ");
    return NULL; // could not alloc memory, could not store clause
  }  
  rpos=0;
  // init vector for storing cutters and rewriters
  (g->cut_clvec)[1]=(gint)NULL;  
  (g->rewrite_clvec)[1]=2; // first free elem
  cuts=0; // by units
  calccuts=0; // by calc
  // set up subs parameters
  wr_process_resolve_result_setupquecopy(g);
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used
  if (g->use_comp_funs_strat) g->use_comp_funs=1;  
  
  // loop over literals, storing the results of cuts as we go
  xcl=cl;  
  for(i=0; i<len; i++) { 
    //printf("\ni %d",i);   
    xmeta=wg_get_rule_clause_atom_meta(db,xcl,i);
    xatom=wg_get_rule_clause_atom(db,xcl,i);        
    foundbucket=NULL;

    //printf("\nxatom before rewrite/compute\n");
    //wr_print_term(g,xatom);
    //printf("\n");
    
    // first try to rewrite and compute
    if ((g->use_rewrite_terms_strat) && (g->have_rewrite_terms)) (g->build_rewrite)=1;
    if ((g->build_rewrite) ||
        ((g->use_comp_funs) && wr_computable_termptr(g,rotp(g,xatom))) ) {
      prev_rewrites=(g->tmp_rewrites); // to check later if rewrites were done
      wr_pick_rewrite_begin(g);
      yatom=wr_build_calc_term(g,xatom);
      wr_pick_rewrite_end(g);
      if ((g->pick_rewrite_overflow) || pick_capped) {
        // a build cut by the full buffer or the LPO word cap is never kept
        wr_pick_rewrite_overflow(g,initial_queue_termbuf_next);
        return cl;
      }

      //printf("\nyatom after rewrite/compute %ld\n",yatom);
      //if (yatom) wr_print_term(g,yatom);
      //printf("\n");
     
      (g->build_rewrite)=0;
      //if (prev_rewrites==(g->tmp_rewrites)) {
      //  CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
      //}       
      if (yatom==WG_ILLEGAL) {
        ++(g->stat_internlimit_discarded_cl);
        wr_alloc_err(g,"could not alloc first buffer in wr_simplify_cl ");        
        return NULL;
      } else if (yatom==ACONST_TRUE) {       
        if (wg_atom_meta_is_neg(db,xmeta)) {
          calccuts++;  
          continue;
        } else {
          CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
          return NULL;        
        }  
      } else if (yatom==ACONST_FALSE) {
        if (!wg_atom_meta_is_neg(db,xmeta)) {
          calccuts++;  
          continue;
        } else {
          CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
          return NULL;            
        }  
      }        
    } else {
      yatom=xatom;
    }
    // second, try to cut and subsume with units
    // nb! should not subsume unit cl-s, otherwise cancel out
    /*
    wr_printf("\nhash_neg_groundunits\n");
    wr_print_termhash(g,rotp(g,g->hash_neg_groundunits));
    wr_printf("\nhash_pos_groundunits\n");
    wr_print_termhash(g,rotp(g,g->hash_pos_groundunits));
    */
    if (len<2 && (prev_rewrites==(g->tmp_rewrites))) 
      tmp=wr_atom_cut_and_subsume(g,yatom,xmeta,&foundbucket,0); // block subsume
    else 
      tmp=wr_atom_cut_and_subsume(g,yatom,xmeta,&foundbucket,1); // allow subsume
#ifdef DEBUG
    wr_printf("\nyatom searched for cut:\n");
    wr_print_term(g,yatom);
    wr_printf("\ntmp returned by wr_atom_cut_and_subsume: %d\n",tmp); 
#endif
    //printf("\ntmp %d len %d\n",tmp,len);
    if (tmp==0 && !doublecut_found && len>1 && (!WR_AVATAR(g) || ((g->avatar_simp)&2))) {
      // attempt double cut
#ifdef USE_LIT_HASH64
      // the literal hashes of xcl for the pair table; the cut position uses
      // the hash of yatom (it can be rewritten)
      if (len<=DOUBLEPAIR_MAXLEN && (g->hash_doublepairs)) {
        gint savedhash, yhash;
        if (!pairhashes_ready) {
          for(k=0;k<len;k++) pairhashbuf[k]=wr_lit_hash(g,wg_get_rule_clause_atom(db,xcl,k));
          pairhashes_ready=1;
        }
        savedhash=pairhashbuf[i];
        if (yatom!=wg_get_rule_clause_atom(db,xcl,i)) pairhashbuf[i]=wr_lit_hash(g,yatom);
        yhash=pairhashbuf[i];
        tmp2=wr_atom_doublecut_hp(g,yatom,xmeta,xcl,len,i,&foundbucket2,yhash,pairhashbuf);
        pairhashbuf[i]=savedhash;
      } else
#endif
      tmp2=wr_atom_doublecut(g,yatom,xmeta,xcl,i,&foundbucket2); 
    } else {
      tmp2=2;
    }

    if (tmp<0) {
      // subsumed
      CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
      return NULL;
    } else if (tmp==1) {
      // cut
      //printf("\n cut found (g->cut_clvec)[0] is %d, cuts is %d \n",(g->cut_clvec)[0],cuts);
      /*
      printf("\nscut found with\n");
      wr_print_clause(g,foundbucket); 
      printf("\ncuts %d\n",cuts);
      */
      cuts++;
      if ((int)((g->cut_clvec)[0])>cuts+2) {
        (g->cut_clvec)[cuts]=(gint)foundbucket;
        (g->cut_clvec)[cuts+1]=(gint)NULL;
      }  
      (g->stat_lit_hash_cut_ok)++;
    } else if (tmp2==1) {
      // double cut
      //printf("*");
      /*
      printf("\ndcut simplified from\n");
      wr_print_clause(g,cl); 
      printf("\nusing double\n");
      wr_print_clause(g,foundbucket2); 
      printf("\ncuts %d\n",cuts);
      */
      //printf("\n double cut found (g->cut_clvec)[0] is %d, cuts is %d \n",(g->cut_clvec)[0],cuts);
      doublecut_found=1;
      if (WR_AVATAR(g)) wr_avatar_join(g,foundbucket2); // the result depends on the support of the double clause
      cuts++;
      if ((int)((g->cut_clvec)[0])>cuts+2) {
        (g->cut_clvec)[cuts]=(gint)foundbucket2;
        (g->cut_clvec)[cuts+1]=(gint)NULL;
      }  
      (g->stat_lit_hash_cut_ok)++;  
      (g->stat_dc_pick_legacy)++;
    } else if (prev_rewrites!=(g->tmp_rewrites)) {
      // rewrites done
      //printf("\n rewrites done (g->cut_clvec)[0] is %d, cuts is %d \n",(g->cut_clvec)[0],cuts);
      //printf("\nrewrites done\n");      
      rewritten_atoms++;
      rptr[(rpos*LIT_WIDTH)+LIT_META_POS]=xmeta;
      rptr[(rpos*LIT_WIDTH)+LIT_ATOM_POS]=yatom;      
      //printf("\nyatom stored:\n");      
      //wr_print_term(g,rptr[(rpos*LIT_WIDTH)+LIT_ATOM_POS]);      
      ++rpos;         
    } else {
      // atom preserved intact store lit
      /*
      printf("\atom stored at rpos %d",rpos);
      wr_print_term(g,yatom);
      printf("\n");
      */
      rptr[(rpos*LIT_WIDTH)+LIT_META_POS]=xmeta;
      rptr[(rpos*LIT_WIDTH)+LIT_ATOM_POS]=yatom;
      /*
      wr_printf("\nxatom:\n");
      wr_print_term(g,xatom);
      wr_print_term(g,rptr[(rpos*LIT_WIDTH)+LIT_ATOM_POS]);
      */
      ++rpos;   
    }
  } 
  
  //printf("\n(g->tmp_rewrites) %d\n",(g->tmp_rewrites));  
  //if (!rewritten_atoms) {
  //    CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
  //}   

  // double_cut_exact bit 1 and double_cut_pick_match: the double cut on the
  // literals as they stand now (after rewriting, calculation and unit cuts);
  // the exact check runs only when the pick changed the clause (the loop
  // above checked an unchanged clause on the same literals), the matching
  // check always; one cut, as the loop
  if (!doublecut_found && rpos>=2 &&
      (((g->double_cut_exact)&1) || (g->double_cut_pick_match))) {
    gptr dcutter=NULL;
    int changed=(cuts || calccuts || rewritten_atoms);
    int dpos=wr_dc_current_cut(g,rptr,rpos,cl,changed,(g->double_cut_pick_match),&dcutter);
    if (dpos>=0) {
      int k2;
      for(k2=dpos; k2<rpos-1; k2++) {
        rptr[(k2*LIT_WIDTH)+LIT_META_POS]=rptr[((k2+1)*LIT_WIDTH)+LIT_META_POS];
        rptr[(k2*LIT_WIDTH)+LIT_ATOM_POS]=rptr[((k2+1)*LIT_WIDTH)+LIT_ATOM_POS];
      }
      rpos--;
      doublecut_found=1;
      cuts++;
      if ((int)((g->cut_clvec)[0])>cuts+2) {
        (g->cut_clvec)[cuts]=(gint)dcutter;
        (g->cut_clvec)[cuts+1]=(gint)NULL;
      }
      (g->stat_lit_hash_cut_ok)++;
    }
  }

  // if no cuts and rewrites, return the unchanged original clause
  if (!cuts && !calccuts && !rewritten_atoms) {
    //printf("\nno cuts or rewrites found\n");
    CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
    return cl;
  }

  // from now on we found some cuts or rewrites and will build and store a new clause

  (g->stat_simplified)++;
  if (cuts || calccuts) (g->stat_derived_cut)++;
  if (g->tmp_rewrites) (g->stat_derived_rewritten)++;
  (g->build_buffer)=g->queue_termbuf;
  if (rpos==0) {
    //printf("\n proof founx \n");
    g->proof_found=1;    
    history=wr_build_simplify_history(g,cl,g->cut_clvec,g->rewrite_clvec);
    g->proof_history=history; 
    wr_register_answer(g,NULL,g->proof_history);
    return NULL;
  }
  // check whether should be stored as a ruleclause or not
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);
  // set up var rename params ?????
  //wr_process_resolve_result_setupsubst(g)
  wr_process_simp_setupquecopy(g);  
  // build history and a new clause
  history=wr_build_simplify_history(g,cl,g->cut_clvec,g->rewrite_clvec);
  // set up building params
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used

  //printf("\nrpos %d",rpos);

  res=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag,history);
  /*
  printf("\nres\n");
  wr_print_clause(g,res); 
  printf("\n");
  */
  if (!history || !res) {
    // allocation failed
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc while building a simplified clause");
    return NULL;
  }  
  tmp=wr_cl_derived_is_answer(g,res);
  if (tmp>0) {
    wr_register_answer(g,res,history);
    //wr_printf("\n\nfound pure answer: ");
    //wr_print_clause(g,res);
    g->proof_found=1;   
    g->proof_history=history;    
    return NULL;
  }  
  if (g->print_litterm_selection) {                
    wr_printf("\nsimplified to: ");
    wr_print_clause(g,res);       
  }  
  //resmeta=wr_calc_clause_meta(g,res,cl_metablock);
  //wr_add_cl_to_unithash(g,res,resmeta);
  return res;
} 


gptr wr_simplify_doublecut_cl(glb* g, gptr cl, gptr cl_metablock, gint* lithash) {
#ifdef USE_LIT_HASH64
  gint pairhashbuf[DOUBLEPAIR_MAXLEN]; // literal hashes of cl for the pair table
  gint* pairhashes=NULL;
#endif
  
  //void* db=g->db;
  gptr res;
  gint history; //resmeta,
  gint initial_queue_termbuf_next;
  int i;
  int len, rlen;
  int tmp, tmp2, cuts, doublecut_found=0;
  cvec foundbucket2;
  gptr rptr;
  int rpos;
  int ruleflag;
  gptr xcl;
  gint xatom,yatom;
  gint xmeta;  
   
 
#ifdef DEBUG
  wr_printf("\nwr_simplify_doublecut_cl called with ");
  wr_print_clause(g,cl); 
  wr_printf("\n"); 
#endif
  
  //return cl;
  if (! wg_rec_is_rule_clause(db,cl)) return cl;
  len=wg_count_clause_atoms(db,cl);
  if (len<2) return cl;

  // reserve sufficient space in termbuf for simple sequential store of atoms:
  // no top-level meta kept
  rlen=len*LIT_WIDTH;  
  (g->derived_termbuf)[1]=2; // init termbuf
  // rptr will hold the new, simplified (shorter) clause
  rptr=wr_alloc_from_cvec(g,g->derived_termbuf,rlen); 
  if (rptr==NULL) {
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc first buffer in wr_simplify_cl ");
    return NULL; // could not alloc memory, could not store clause
  }  
  rpos=0;
  // init vector for storing cutters and rewriters
  (g->cut_clvec)[1]=(gint)NULL;  
  (g->rewrite_clvec)[1]=2; // first free elem
  cuts=0; // by double cuts
  // set up subs parameters
  wr_process_resolve_result_setupquecopy(g);
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used
 
  // loop over literals, storing the results of cuts as we go
  xcl=cl;  
#ifdef USE_LIT_HASH64
  // the literal hashes for the pair table of the double cut
  if (len<=DOUBLEPAIR_MAXLEN && (g->hash_doublepairs)) {
    if (lithash) pairhashes=lithash;
    else {
      for(i=0;i<len;i++) pairhashbuf[i]=wr_lit_hash(g,wg_get_rule_clause_atom(db,xcl,i));
      pairhashes=pairhashbuf;
    }
  }
#endif
  for(i=0; i<len; i++) {    
    xmeta=wg_get_rule_clause_atom_meta(db,xcl,i);
    xatom=wg_get_rule_clause_atom(db,xcl,i);            
    yatom=xatom;
    if (!doublecut_found) {
      // attempt double cut; lithash: the literal hashes of cl by position, or NULL
#ifdef USE_LIT_HASH64
      if (pairhashes) tmp2=wr_atom_doublecut_hp(g,yatom,xmeta,xcl,len,i,&foundbucket2,pairhashes[i],pairhashes);
      else
#endif
      if (lithash) tmp2=wr_atom_doublecut_h(g,yatom,xmeta,xcl,i,&foundbucket2,lithash[i]);
      else tmp2=wr_atom_doublecut(g,yatom,xmeta,xcl,i,&foundbucket2); 
    } else {
      tmp2=2;
    }

    if (tmp2==1) {
      // double cut
      //printf("+");
      //printf("\n double cut found (g->cut_clvec)[0] is %d, cuts is %d \n",(g->cut_clvec)[0],cuts);
      /*
      printf("\ndouble cut found with \n");
      wr_print_clause(g,foundbucket2);
      printf("\n");
      */
      doublecut_found=1;
      if (WR_AVATAR(g)) wr_avatar_join(g,foundbucket2); // the result depends on the support of the double clause
      cuts++;
      if ((int)((g->cut_clvec)[0])>cuts+2) {
        (g->cut_clvec)[cuts]=(gint)foundbucket2;
        (g->cut_clvec)[cuts+1]=(gint)NULL;
      }  
      (g->stat_lit_hash_cut_ok)++;       
    } else {
      // atom preserved intact store lit
      rptr[(rpos*LIT_WIDTH)+LIT_META_POS]=xmeta;
      rptr[(rpos*LIT_WIDTH)+LIT_ATOM_POS]=yatom;
      /*
      wr_printf("\nxatom:\n");
      wr_print_term(g,xatom);
      wr_print_term(g,rptr[(rpos*LIT_WIDTH)+LIT_ATOM_POS]);
      */
      ++rpos;   
    }
  } 
  
  //printf("\n(g->tmp_rewrites) %d\n",(g->tmp_rewrites));  
  //if (!rewritten_atoms) {
  //    CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
  //}   

  // if no cuts and rewrites, return the unchanged original clause
  if (!cuts) {   
    CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
    return cl;
  }

  // from now on we found some cuts or rewrites and will build and store a new clause

  (g->stat_simplified)++;
  if (cuts) (g->stat_derived_cut)++;  
  (g->build_buffer)=g->queue_termbuf;
  if (rpos==0) {
    //printf("\n proof founx \n");
    g->proof_found=1;    
    history=wr_build_simplify_history(g,cl,g->cut_clvec,g->rewrite_clvec);
    g->proof_history=history; 
    wr_register_answer(g,NULL,g->proof_history);
    return NULL;
  }
  // check whether should be stored as a ruleclause or not
  ruleflag=wr_process_resolve_result_isrulecl(g,rptr,rpos);
  // set up var rename params ?????
  //wr_process_resolve_result_setupsubst(g)
  wr_process_simp_setupquecopy(g);  
  // build history and a new clause
  history=wr_build_simplify_history(g,cl,g->cut_clvec,g->rewrite_clvec);
  // set up building params
  initial_queue_termbuf_next=CVEC_NEXT(g->build_buffer); // to be restored if not actually used
  res=wr_derived_build_cl_from_initial_cl(g,rptr,rpos,ruleflag,history);

  /*
  wr_printf("\nwr_simplify_doublecut_cl called with ");
  wr_print_clause(g,cl); 
  wr_printf("\n");  
  printf("\ndouble cut made res \n");
  wr_print_clause(g,res);
  printf("\n");
  */

  if (!history || !res) {
    // allocation failed
    ++(g->stat_internlimit_discarded_cl);
    wr_alloc_err(g,"could not alloc while building a double simplified clause");
    return NULL;
  }  
  tmp=wr_cl_derived_is_answer(g,res);
  if (tmp>0) {
    wr_register_answer(g,res,history);
    //wr_printf("\n\nfound pure answer: ");
    //wr_print_clause(g,res);
    g->proof_found=1;   
    g->proof_history=history;    
    return NULL;
  }  
  if (g->print_litterm_selection) {                
    wr_printf("\ndouble simplified to: ");
    wr_print_clause(g,res);       
  }  
  //resmeta=wr_calc_clause_meta(g,res,cl_metablock);
  //wr_add_cl_to_unithash(g,res,resmeta);
  return res;
} 



#ifdef __cplusplus
}
#endif
