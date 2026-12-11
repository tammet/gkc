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

 /** @file strat.c
 *  Derivation strategy implementations/filters.
 *
 */

/* ====== Includes =============== */


#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"
#include "eqpreproc.h" // wr_eqp_run_list: the clause list of the run
#ifdef GKC_SEL_TIMING
#include <time.h>
#endif
 

/* ====== Private headers and defs ======== */

//#define DEBUG
//#undef DEBUG
//#define EQORDER_DEBUG
#define QUIET
//#undef QUIET

#define NORMAL_CONSTANT_ORDER
#define EQ_ORDER_VAR_WEIGHT 10 // should be minimal value of any const/funs weight

#define SUBLISTS_FIXED // if defined, important june fix used
//#define OCC_LEX_ORDER // if defined, lex ordering is based on occurrences
//#define KB_WEIGHTS_ORDER // if defined, kb weights are based on occurrences
//#define KB_WEIGHTS_ORDER_REVERSE

//#define EQ_PREFER // experimental testing

/* ======= Private protos ================ */


// term ordering for equality

static int wr_order_eqterms_occurs_in(glb* g, gint x, gint y, gptr vb);
static int wr_order_eqterms_const_weight(glb* g, gint a);
static int wr_order_eqterms_weight_vars(glb* g, gint x, gptr vars, gptr vb);
static int wr_order_eqterms_lex_order(glb* g, gint x, gint y, gptr vb);
static int wr_order_eqterms_const_lex_smaller(glb* g, gint x, gint y);
static int wr_order_eqterms_kbo(glb* g, gint a, gint b, gptr vb);
static int wr_order_eqterms_lpo(glb* g, gint a, gint b, gptr vb);

/* ====== Functions ============== */


int wr_cl_is_goal(glb* g, gptr cl) {
  gint hist, prior, decprior;
  gptr histptr;
  int htype;

  
  //printf("\n wr_cl_is_goal:");
  //wr_print_clause(g,cl);
  //printf("\n");
  
  hist=wr_get_history(g,cl);
  if (hist) {
    htype=wg_get_encoded_type(g->db,hist);  
    if (htype!=WG_RECORDTYPE) return 0;
    histptr=rotp(g,hist);
    prior=wr_get_history_record_field(g,histptr,HISTORY_PRIORITY_POS);
    if (!prior) return 0;
    decprior=wr_decode_priority(g,prior);
    if (decprior==WR_HISTORY_GOAL_ROLENR) {
      //printf("\n is goal!\n");
      return 1;
    } else {
      //printf("\n not marked given\n");
      return 0;
    }
  }
  return 0;
}

int wr_cl_is_assumption(glb* g, gptr cl) {
  gint hist, prior, decprior;
  gptr histptr;
  int htype;

  /*
  wr_printf("\n wr_cl_is_assumptionl:");
  wr_print_clause(g,cl);
  wr_printf("\n");
  */

  hist=wr_get_history(g,cl); // !!! was wrong: hist was uninitialized
  if (hist) {
    htype=wg_get_encoded_type(g->db,hist);  
    if (htype!=WG_RECORDTYPE) return 0;
    histptr=rotp(g,hist);
    prior=wr_get_history_record_field(g,histptr,HISTORY_PRIORITY_POS);
    if (!prior) return 0;
    decprior=wr_decode_priority(g,prior);
    if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) {
      //printf("\n is assumption!\n");
      return 1;
    } else {
      //printf("\n not marked given\n");
      return 0;
    }
  }
  return 0;
}

int wr_cl_is_extaxiom(glb* g, gptr cl) {
  gint hist, prior, decprior;
  gptr histptr;
  int htype;

  /*
  wr_printf("\n wr_cl_is_assumptionl:");
  wr_print_clause(g,cl);
  wr_printf("\n");
  */

  hist=wr_get_history(g,cl); // !!! was wrong: hist was uninitialized
  if (hist) {
    htype=wg_get_encoded_type(g->db,hist);  
    if (htype!=WG_RECORDTYPE) return 0;
    histptr=rotp(g,hist);
    prior=wr_get_history_record_field(g,histptr,HISTORY_PRIORITY_POS);
    if (!prior) return 0;
    decprior=wr_decode_priority(g,prior);
    if (decprior==WR_HISTORY_EXTAXIOM_ROLENR) {

      //wr_printf("\n");
      //wr_print_clause(g,cl);
      //printf(" is extaxiom!\n");

      return 1;
    } else {
      //printf("\n not marked given\n");
      return 0;
    }
  }
  return 0;
}

int wr_is_unit_cl(glb* g, gptr cl, int ruleflag, int len) {
  void* db;  
  int i, anscount;
  gint atom;

  UNUSED(db);
  if (!ruleflag) return 1;
  if (len<2) return 1;      
  anscount=0;
  db=g->db; 
  for(i=0; i<len; i++) {          
    atom=wg_get_rule_clause_atom(db,cl,i);
    if (wr_answer_lit(g,atom)) anscount++;
  }
  if ((len-anscount)<2) return 1;
  return 0;  
}

int wr_isunit_cl(glb* g, gptr cl) {
  void* db=g->db;  
  int i, anscount;
  gint atom;
  int len;

  UNUSED(db);
  if (!wg_rec_is_rule_clause(db,cl)) return 1;
  len=wg_count_clause_atoms(db,cl);
  if (len<2) return 1;      
  anscount=0; 
  for(i=0; i<len; i++) {          
    atom=wg_get_rule_clause_atom(db,cl,i);
    if (wr_answer_lit(g,atom)) anscount++;
  }
  if ((len-anscount)<2) return 1;
  return 0;  
}

int wr_count_cl_nonans_atoms(glb* g, gptr cl) {
  void* db=g->db;  
  int i, anscount;
  gint atom;
  int len;

  UNUSED(db);
  if (!wg_rec_is_rule_clause(db,cl)) return 1;
  len=wg_count_clause_atoms(db,cl);
  if (len<2) return len;      
  anscount=0; 
  for(i=0; i<len; i++) {          
    atom=wg_get_rule_clause_atom(db,cl,i);
    if (wr_answer_lit(g,atom)) anscount++;
  }
  return len-anscount;  
}

int wr_initial_select_active_cl(glb* g, gptr cl) {
  void* db=g->db;
  int ruleflag, len, i;
  int negcount=0, poscount=0, anscount=0;
  gint meta, atom;
  int res;
  gint history,priority,decpriority;
  int htype;

#ifdef DEBUG  
  dp("\ncheck initial cl: ");
  wr_print_clause(g,cl);
  dprintf("\n");
  wr_printf("\n(g->queryfocusneg_strat): %d\n",(g->queryfocusneg_strat));
#endif

  history=wr_get_history(g,cl); 
  if (!history) return 1;
  htype=wg_get_encoded_type(db,history);  
  if (htype!=WG_RECORDTYPE) return 1;

  if (g->unit_active_strat) {
    if (wr_count_cl_nonans_atoms(g,cl)<2) return 1;
  }

  priority=wr_get_history_record_field(g,otp(db,history),HISTORY_PRIORITY_POS);
  decpriority=WR_HISTORY_NODEPTH(wg_decode_int(db,priority)); // without the depth of deriv_depth_weight

  if ((g->cl_pick_queue_strategy)==2) {
      // make non-included axioms assumptions and positive conjecture part assumptions
      if (decpriority==WR_HISTORY_GOAL_ROLENR && wr_is_positive_unit_cl(g,cl)) 
        decpriority=WR_HISTORY_ASSUMPTION_ROLENR;        
      else if (decpriority==WR_HISTORY_AXIOM_ROLENR && (g->parse_is_included_file))
        decpriority=WR_HISTORY_ASSUMPTION_ROLENR;       
  } else if ((g->cl_pick_queue_strategy)==3) {
    // only fully negative clauses of goal made goal and no assumptions (ie made axioms)
    if (decpriority==WR_HISTORY_GOAL_ROLENR && !wr_is_negative_cl(g,cl))
      decpriority=WR_HISTORY_AXIOM_ROLENR;  
    else if (decpriority==WR_HISTORY_ASSUMPTION_ROLENR)  
      decpriority=WR_HISTORY_AXIOM_ROLENR; // !! wrong had no effect
  } 

  if (!(g->queryfocusneg_strat)) {
    if (decpriority==WR_HISTORY_EXTAXIOM_ROLENR) {
      //printf("\n returning 1, case 1\n");
      return 1;
    } else if (decpriority==WR_HISTORY_AXIOM_ROLENR && (g->cl_pick_queue_strategy)==1) {
      //printf("\n returning 1, case 2\n");
      return 1;
    } else if (decpriority==WR_HISTORY_AXIOM_ROLENR && (g->cl_pick_queue_strategy)==2) {
      //printf("\n returning 0, case 3\n");
      return 0;  
    } else if (decpriority==WR_HISTORY_AXIOM_ROLENR && (g->cl_pick_queue_strategy)==3) {
      //printf("\n returning 1, case 4\n");
      return 1;  
    } else if (decpriority==WR_HISTORY_ASSUMPTION_ROLENR && (g->cl_pick_queue_strategy)==3) {
      //printf("\n returning 1, case 5\n");
      return 1;   
    } else if (decpriority==WR_HISTORY_GOAL_ROLENR  && (g->cl_pick_queue_strategy)==3 &&
             !wr_is_negative_cl(g,cl)) {
      //printf("\n returning 1, case 6\n");         
      return 1;       
    } else {
      //printf("\n returning 0\n");
      return 0;         
    }  
  }
  // here we have queryfocusneg_strat 
 
  ruleflag=wg_rec_is_rule_clause(db,cl);
  //printf("\n ruleflag: %d\n",ruleflag);
  if (!ruleflag) {
    len=1;  
    poscount=1;
    if ((g->cl_pick_queue_strategy)==1)
    return 0;
  } else {
    len = wg_count_clause_atoms(db, cl);
    for(i=0; i<len; i++) {          
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      if (wg_atom_meta_is_neg(db,meta)) negcount++;
      else {
        atom=wg_get_rule_clause_atom(db,cl,i);
        if (wr_answer_lit(g,atom)) anscount++; 
        else poscount++;
      } 
    }
  }  
  if (anscount>0 || negcount==len)  res=0;
  else res=1;

  return res;
}

/*
 
  resolvability ordering

*/

static int wr_select_ordered_literals(glb* g, gptr cl, int len);

static int wr_calc_clause_resolvability_base(glb* g, gptr cl, int allowall, int hyperpartial);

int wr_calc_clause_resolvability(glb* g, gptr cl, int allowall, int hyperpartial) {
  int res=wr_calc_clause_resolvability_base(g,cl,allowall,hyperpartial);
  // clause_split: no inference on a positive name while a literal that is not a name is left
  if ((g->clause_split) && res) wr_csplit_select(g,cl);
  return res;
}

static int wr_calc_clause_resolvability_base(glb* g, gptr cl, int allowall, int hyperpartial) {
  void* db=g->db;
  int atomnr,i, polarity, hardness; 
  int max_hardness=MIN_HARDNESS;   
  int max_neg_hardness=MIN_HARDNESS;
  int max_pos_hardness=MIN_HARDNESS;
  gint meta, atom; 
  int poscount=0,negcount=0,anscount=0;
  int allowedflag, tmp;

  UNUSED(db);
  if (!wg_rec_is_rule_clause(db,cl)) {
    (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,1,1);
    return 1;
  }  
  atomnr=wg_count_clause_atoms(db,cl);
  if (atomnr==1) {
    (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,1,1);
    return 1;
  }

  if (!allowall && WR_USE_LITERAL_SELECTION(g)) return wr_select_ordered_literals(g,cl,atomnr);

  // from here clause length at least 2
  if (!allowall && (g->knuthbendixpref_strat)) {
    // use a separate knuthbendix resolvability marker procedure
    tmp=wr_calc_clause_knuthbendix_resolvability(g,cl,(g->varbanks));
    if (!tmp) return 0; // error case
    return 1;
  }

#ifdef EQ_PREFER
  int hasposeq=0;
  for(i=0; i<atomnr; i++) {
    meta=wg_get_rule_clause_atom_meta(db,cl,i);
    atom=wg_get_rule_clause_atom(db,cl,i);
    if (wr_equality_atom(g,atom) && !wg_atom_meta_is_neg(db,meta)) {
      hasposeq=1;
      break;
    }    
  }  
#endif

  if (!allowall && (g->hyperres_strat)) {
    // initially set all literals as allowed
    for(i=0; i<atomnr; i++) {
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
    }  
    // count pos and neg
    poscount=0;    
    anscount=0;
    for(i=0; i<atomnr; i++) {          
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      atom=wg_get_rule_clause_atom(db,cl,i);
      if (wr_answer_lit(g,atom)) anscount++;       
      else if (wg_atom_meta_is_neg(db,meta)) negcount++; 
      else poscount++;           
    }
    // if not hyperpartial and some negative, make positive ones prohibited
    if (negcount && !hyperpartial) {
      for(i=0; i<atomnr; i++) {          
        meta=wg_get_rule_clause_atom_meta(db,cl,i);            
        if (!wg_atom_meta_is_neg(db,meta)) {
          // prohibit pos atoms since there are some negative ones
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);        
        }
      }
      return 1;
    }
    // here either all pos or hyperpartial: use hardness in the next part          
  }  
  // from here cannot be knuthbendix or hyper with some negative literals
  // count neg and pos and hardnesses for polarityorder and queryfocus

  if (!allowall && 
       ( (g->negpref_strat) || (g->pospref_strat) || (g->hyperres_strat) ||
         (g->queryfocus_strat) || (g->hardnesspref_strat))) {  
    // count pos and neg
    for(i=0; i<atomnr; i++) {          
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      atom=wg_get_rule_clause_atom(db,cl,i);
      if (wr_answer_lit(g,atom)) anscount++;       
      else if (wg_atom_meta_is_neg(db,meta)) negcount++; 
      else poscount++;           
    }  

    // hyperres start: does everything for neg-containing non-partial
    if (g->hyperres_strat) {
      // initially set all literals as allowed
      for(i=0; i<atomnr; i++) {
        (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
      }        
      // if not hyperpartial and some negative, make positive ones prohibited
      if (negcount && !hyperpartial) {
        for(i=0; i<atomnr; i++) {          
          meta=wg_get_rule_clause_atom_meta(db,cl,i);            
          if (!wg_atom_meta_is_neg(db,meta)) {
            // prohibit pos atoms since there are some negative ones
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);        
          }
        }
        return 1;
      }
      // here either all pos or hyperpartial: use hardness in the next part          
    }  
    // calc hardnesses 
    for(i=0; i<atomnr; i++) {          
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      atom=wg_get_rule_clause_atom(db,cl,i);
      if (wr_answer_lit(g,atom)) continue;
      if (wr_specialcomp_lit(g,atom)) continue;    
      // count pos/neg
      if (wg_atom_meta_is_neg(db,meta)) {
        // negative lit
        polarity=0;        
        if ((g->negpref_strat) || (g->queryfocus_strat) || (g->hardnesspref_strat) ||
            (g->hyperres_strat)) {
          // for negative literals only needed for negpref and hyper
          hardness=wr_calc_atom_hardness(g,polarity,atom);
          (g->tmp_hardnessinf_vec)=wr_vec_store(g,g->tmp_hardnessinf_vec,i+1,hardness);            
          if (hardness>max_neg_hardness) max_neg_hardness=hardness;
          if (hardness>max_hardness) max_hardness=hardness;
        } else {
          // mark that hardness not calced
          (g->tmp_hardnessinf_vec)=wr_vec_store(g,g->tmp_hardnessinf_vec,i+1,-1000);
        }
      } else {    
        // positive lit 
        polarity=1; 
        if ((g->pospref_strat) || (g->queryfocus_strat) || (g->hardnesspref_strat)) {
          // for positive literals only needed for pospref
          hardness=wr_calc_atom_hardness(g,polarity,atom);
          (g->tmp_hardnessinf_vec)=wr_vec_store(g,g->tmp_hardnessinf_vec,i+1,hardness);             
          if (hardness>max_pos_hardness) max_pos_hardness=hardness;
          if (hardness>max_hardness) max_hardness=hardness;
        } else {
          // mark that hardness not calced
          (g->tmp_hardnessinf_vec)=wr_vec_store(g,g->tmp_hardnessinf_vec,i+1,-1000);
        }  
      }          
    }    
  }
  // TESTING: normal no 0 blocker
  if (!allowall && negcount==0 && ((g->negpref_strat) || (g->hyperres_strat))) { 
    // pure positive for neg order:
    // use a separate knuthbendix resolvability marker procedure
    tmp=wr_calc_clause_knuthbendix_resolvability(g,cl,(g->varbanks));
    if (!tmp) return 0; // error case
    return 1;
  }
  
  // TESTING: normal no 0 blocker
  if (!allowall && poscount==0 && (g->pospref_strat)) {
    // pure negative for pos order:
    // use a separate knuthbendix resolvability marker procedure
    tmp=wr_calc_clause_knuthbendix_resolvability(g,cl,(g->varbanks));
    if (!tmp) return 0; // error case
    return 1;
  }
  // next loop over clause marks allowed and prohibited literals

  allowedflag=0;
  for(i=0;i<atomnr;i++) {
    meta=wg_get_rule_clause_atom_meta(db,cl,i);  
    atom=wg_get_rule_clause_atom(db,cl,i);  
    if (wg_atom_meta_is_neg(db,meta)) polarity=0;
    else polarity=1;            
    if (wr_answer_lit(g,atom)) {
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
      continue;
    } 
    if (wr_specialcomp_lit(g,atom)) {
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
      continue;
    } 
#ifdef EQ_PREFER
    if (hasposeq && (!wr_equality_atom(g,atom) || (wr_equality_atom(g,atom) && wg_atom_meta_is_neg(db,meta)))) {
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
      continue;
    }     
#endif
    if (allowall) {
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
      continue;
    }
    if (g->knuthbendixpref_strat) {
      // order clause by knuth bendix: no hardness
    } else {
      // order clause by pos/neg, using additionally hardness      
      if (g->negpref_strat) {
        if (polarity) {
          // positive lit
          if (negcount>0) {
            // neg is preferred to current atom, prohibit
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          } else {
            // no neg, ok to resolve
            if (g->queryfocus_strat) { // TESTING: normally no 1 enforcer
              // resolve only hardest pos
              if (allowedflag || (((g->tmp_hardnessinf_vec)[i+1])<max_pos_hardness)) {
                // prohibit
                (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
              } else {               
                (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
                allowedflag=1;                
              }
            } else {  
              // here always resolve pos
              (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
              allowedflag=1;
            }  
          }  
        } else {
          // negative: use hardness to determine whether to prohibit
          if (((g->tmp_hardnessinf_vec)[i+1])<max_neg_hardness) {
            // prohibit
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          } else {
            // allow if not already allowed (since may have equal hardnesses)
            if (!allowedflag) {
              (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
              allowedflag=1;
            } else {
              (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
            }
          }
        }               
      } else if (g->pospref_strat) {
        if (!polarity) {
          // negative lit
          if (poscount>0) {
            // pos is preferred to current atom, prohibit
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          } else {
            // no pos, ok to resolve
            if (g->queryfocus_strat) { // TESTING: normally no 1 enforcer
              // resolve only hardest neg
              if (allowedflag || (((g->tmp_hardnessinf_vec)[i+1])<max_neg_hardness)) {
                // prohibit
                (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
              } else {                 
                (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
                allowedflag=1;                
              }
            } else {  
              // always resolve neg
              (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
              allowedflag=1;
            }
          }  
        } else {
          // positive: use hardness to determine whether to prohibit
          if (((g->tmp_hardnessinf_vec)[i+1])<max_pos_hardness) {
            // prohibit
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          } else {
            // allow if not already allowed (since may have equal hardnesses)
            if (!allowedflag) {
              (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
              allowedflag=1; 
            } else {
              (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
            }
          }
        }       
      } else if (g->queryfocus_strat) {
        // pure queryfocus: use just hardness
        if (((g->tmp_hardnessinf_vec)[i+1])<max_hardness) {
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);      
        } else {
          if (!allowedflag) {
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
            allowedflag=1;   
          } else {
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          }    
        }  
      } else if ((g->hyperres_strat) &&  hyperpartial && negcount) {
        // here we assume some negative present
        // use just hardness for negative, prohibit positive
        if (!wg_atom_meta_is_neg(db,meta)) {
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
        } else if (((g->tmp_hardnessinf_vec)[i+1])<max_neg_hardness) {
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);      
        } else {
          if (!allowedflag) {
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
            allowedflag=1;   
          } else {
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          }    
        }                          
      } else if (g->hardnesspref_strat) {
        // use just hardness
        if (((g->tmp_hardnessinf_vec)[i+1])<max_hardness) {
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);      
        } else {
          if (!allowedflag) {
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
            allowedflag=1;   
          } else {
            (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          }    
        }                 
      } else {
        // no known ordering: allow all literals except ans
        (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);

      }
    }   
  }
  return 1;
} 


void wr_print_clause_resolvability(glb* g, gptr cl) {
  int len,i;

  wr_printf("\nresolvability for ");
  wr_print_clause(g,cl);
  wr_printf("\n");  
  if (!wg_rec_is_rule_clause(db,cl)) {
    wr_printf("1, since fact clause\n");
  } else {
    len=wg_count_clause_atoms(db,cl);
    for(i=0;i<len;i++) {
      wr_printf("%ld ",(g->tmp_resolvability_vec)[i+1]);
    }
    wr_printf("\n");
  }
}

void wr_print_clause_hardnesses(glb* g, gptr cl) {
  int len,i;

  wr_printf("\nhardness for ");
  wr_print_clause(g,cl);
  wr_printf("\n");  
  if (!wg_rec_is_rule_clause(db,cl)) {
    wr_printf("fact clause\n");
  } else {
    len=wg_count_clause_atoms(db,cl);
    for(i=0;i<len;i++) {
      wr_printf("%ld ",(g->tmp_hardnessinf_vec)[i+1]);
    }
    wr_printf("\n");
  }
}

/*

 hardness 

*/

int wr_calc_clause_hardnesses(glb* g, gptr cl, 
      int* max_pos_hardness, int* max_neg_hardness) {
  void* db=g->db;
  int atomnr,i, polarity,hardness;  
  int max_hardness=MIN_HARDNESS;
  gint meta, atom; 

  UNUSED(db);
  if (!wg_rec_is_rule_clause(db,cl)) return MIN_HARDNESS;
  /*
  wr_printf("\nwr_calc_clause_hardnesses for \n");  
  wr_print_clause(g,cl);
  wr_printf("\n");
  */
  atomnr=wg_count_clause_atoms(db,cl);
  for(i=0;i<atomnr;i++) {
    meta=wg_get_rule_clause_atom_meta(db,cl,i);  
    atom=wg_get_rule_clause_atom(db,cl,i);  
    if (wg_atom_meta_is_neg(db,meta)) polarity=0;
    else polarity=1;
    
    
    if (wr_answer_lit(g,atom) || wr_specialcomp_lit(g,atom)) hardness=MIN_HARDNESS;
    else hardness=wr_calc_atom_hardness(g,polarity,atom);

    //printf("\n  atom ");
    //wr_print_term(g,atom);
    //printf("\n  hardness %d\n",hardness);
    
    //hardness=0;

    (g->tmp_hardnessinf_vec)=wr_vec_store(g,g->tmp_hardnessinf_vec,i+1,hardness);
    if (hardness>max_hardness) max_hardness=hardness;
    if (!polarity) {if (hardness>(*max_neg_hardness)) (*max_neg_hardness)=hardness;}
    else {if (hardness>(*max_pos_hardness)) (*max_pos_hardness)=hardness;}

    //printf("%d\n",hardness);
  }
  return max_hardness;
}


int wr_calc_atom_hardness(glb* g, int polarity, gint atom) {
  //void* db=g->db;  
  int vc_tmp;
  atom_hardnesscalc hdata;
  int hardness=0;

  /*
  wr_printf("\n wr_calc_atom_hardness for ");
  wr_print_atom_otter(g,atom,1);
  wr_printf("\n");
  */
  /*
  if (g->hardnesspref_strat){
    wr_printf("\n wr_calc_atom_hardness for ");
    wr_print_atom_otter(g,atom,1);
    wr_printf("\n");
  }
  */

  hdata.size=0;
  hdata.maxdepth=0;
  hdata.newvars=0;
  hdata.repvars=0;
  hdata.atomposocc=0;
  hdata.atomnegocc=0;
  hdata.internposocc=0;
  hdata.internnegocc=0;  

  vc_tmp=*(g->tmp_unify_vc);
  wr_calc_atom_hardness_aux(g,atom,0,0,&hdata,polarity,0);
  if (vc_tmp!=*(g->tmp_unify_vc)) {
    wr_clear_varstack_topslice(g,g->varstack,vc_tmp);
  }  

  hardness=(hdata.size-hdata.newvars)*5;

/*  
defshardness1 and defshardness2: no new proofs found
  // ---
  gint x,start;
  char* str; 
  gptr xptr;
  void* db=g->db;
  gint oldhardness=hardness;
  xptr=decode_record(db,atom);
  start=wr_term_unify_startpos(g);
  x=xptr[start];
  if (islongstr(x)) {
    str = wg_decode_uri(g->db,x);    
    if (str[0]=='$' && str[1]=='d' && str[2]=='f') {
      hardness=hardness*10;
    } else {
      //return 10;
    }  
  }
  //printf("\nstr %s oldhardness %ld hardness %d\n",str,oldhardness,hardness);
*/
  // ----

  //printf("result hardness cp0 %d\n",hardness);
  if (polarity) {
    // positive
    if (!hdata.atomnegocc) {
      hardness=100*hardness; 
    } else hardness-=(int)(round(log10((double)hdata.atomnegocc)));
    if (!hdata.internnegocc) {
      //hardness+=5;
    } else hardness-=(int)(round(log10((double)hdata.internnegocc)/(double)4));  
  } else {
    // negative
    if (!hdata.atomposocc) {
      hardness=100*hardness; 
    } else hardness-=(int)(round(log10((double)hdata.atomposocc)));
    if (!hdata.internposocc) {
      //hardness+=5;
    } else hardness-=(int)(round(log10((double)hdata.internposocc)/(double)4));
  }
  /*
  wr_printf("\nresult hardness %d polarity %d maxdepth %d size %d newvars %d repvars %d\n",
    hardness, polarity,hdata.maxdepth,hdata.size,hdata.newvars,hdata.repvars);
  wr_printf("\n       atomposocc %ld,atomnegocc %ld,internposocc %ld,internnegocc %ld;\n",
    hdata.atomposocc,hdata.atomnegocc,hdata.internposocc,hdata.internnegocc); 
  */
  /*
  if (g->hardnesspref_strat){
    wr_printf("\nresult hardness %d polarity %d maxdepth %d size %d newvars %d repvars %d\n",
      hardness, polarity,hdata.maxdepth,hdata.size,hdata.newvars,hdata.repvars);
    wr_printf("\n       atomposocc %ld,atomnegocc %ld,internposocc %ld,internnegocc %ld;\n",
      hdata.atomposocc,hdata.atomnegocc,hdata.internposocc,hdata.internnegocc);
  }
  */
  
  return hardness;
}

int wr_calc_atom_hardness_aux(glb* g, gint x, int depth, int pos,
      atom_hardnesscalc* hptr, int polarity, int haveextdb) {
  void* db;
  gptr xptr;
  int i, start, end, apos;
  int w, dtype;
  gint ucount, ucountpos, ucountneg;

  /*
  wr_printf("wr_calc_atom_hardness_aux called with x %d type %d depth %d size %d maxdepth %d\
         newvars,repvars\n",
         x,wg_get_encoded_type(g->db,x),depth,size,maxdepth,newvars,repvars);
  wr_print_term(g,x);
  wr_printf("\n");
  */

  if (!isdatarec(x)) {
    // now we have a simple value  
    (hptr->size)++;
    if (!isvar(x)) {
      db=g->db;
      dtype=wg_get_encoded_type(db,x);
      
      if (dtype==WG_URITYPE && !haveextdb) {    

        //printf("\nuri: ");
        //printf(" %s \n", wg_decode_unistr(db,x,WG_URITYPE));

        ucount=wg_decode_uri_count(db,x);
        ucountpos=ucount >> URI_COUNT_POSCOUNT_SHIFT;
        if (ucountpos>30000) ucountpos=30000;
        ucountneg=ucount & URI_COUNT_NEGCOUNT_MASK;
        if (ucountneg>10000) ucountneg=10000;

        if (depth==1 && pos==0) {
          (hptr->atomposocc)=ucountpos;
          (hptr->atomnegocc)=ucountneg;
        } else {
          (hptr->internposocc)+=ucountpos;
          (hptr->internnegocc)+=ucountneg;
        }
        /*
        wr_printf("\npolarity %d depth %d ucountpos %ld ucountneg %ld\n",polarity,depth,ucountpos,ucountneg);
        wr_printf("\n(hptr->atomposocc) %d (hptr->atomnegocc) %d \n",
          (hptr->atomposocc),(hptr->atomnegocc));
        */
      }
      return 10;
    }  
    // here x is a var    
    if (VARVAL_DIRECT(x,(g->varbanks))==UNASSIGNED) {
      // a new var 
      (hptr->newvars)++;
      //printf("\n a new var %ld where *(g->tmp_unify_vc) %ld\n",x,*(g->tmp_unify_vc));
      SETVAR(x,encode_smallint(1),g->varbanks,g->varstack,g->tmp_unify_vc);
      //printf("\n after setvar *(g->tmp_unify_vc) %ld\n",*(g->tmp_unify_vc));
      //printf("\n new var\n");
      return 1;
    } else {
      (hptr->repvars)++;
      // a var seen before
      //printf("\n old var\n");
      //printf("\n an old var %ld\n",x);
      return 2;
    }       
  }   
  // now we have a datarec
  db=g->db;
  xptr=decode_record(db,x);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,xptr);
  w=0;    
  depth++;
  if (depth>(hptr->maxdepth)) (hptr->maxdepth)=depth;
  apos=0;
  for(i=start;i<end;i++) {
    w=w+wr_calc_atom_hardness_aux(g, xptr[i], depth, apos, hptr, polarity, haveextdb);
    apos++;      
  }   
  return 1;
}


/* -------------

  equality ordering and restrictions 

---------------- */

// result:
//
// 0: none bigger, neither ok for para
// 1: a bigger than b (prohibits b)
// 2: b bigger than a (prohibits a)
// 3: none bigger, both ok for para


int wr_order_eqterms(glb* g, gint a, gint b, gptr vb) {  
  int res=-1;
  //gint aweight, bweight;
  //gptr avars, bvars;
  int xw, yw, lexorder;
  gint tmp; // for VARVAL_F

  //return 3;

#ifdef EQORDER_DEBUG  
  dp("\n *+*+*+*+*+*+*+* wr_order_eqterms called on terms a and b: ");
  wr_print_term(g,a);
  dprintf("\n");
  wr_print_term(g,b);
  dprintf("\n");
#endif

  if ((g->term_ordering)==TERM_ORDER_KBO) return wr_order_eqterms_kbo(g,a,b,vb);
  if ((g->term_ordering)==TERM_ORDER_LPO) return wr_order_eqterms_lpo(g,a,b,vb);

  if (isvar(a) && vb!=NULL) a=VARVAL_F(a,vb);
  if (isvar(b) && vb!=NULL) b=VARVAL_F(b,vb);

  // first analyze simple cases: a or b is a var or constant

  if (isvar(a)) {
    if (isvar(b)) {
      // both are vars
      res=3;
    } else if (isdatarec(b) && wr_order_eqterms_occurs_in(g,a,b,vb)) {
      // b is a function term and a is inside b
      res=2;      
    } else {
      // b is a constant or fun term and a does not occur in b
      res=3;
    }
  } else if (isvar(b)) {
    // b is a var, a is not a var
    if (isdatarec(a) && wr_order_eqterms_occurs_in(g,b,a,vb)) {
      // a is a function term and b is inside a
      res=1;
    } else {
      // a is a constant or fun term and b does not occur in a
      res=3;
    }
  } else if (!isdatarec(a)) {
    // a is a constant
    if (isdatarec(b)) {
      // b is ok, a is prohibited
      res=2;
    } else {
      // b is a constant: use offsets to compare between each other
      //aweight=a; 
      //bweight=b;      
      //if (aweight>bweight) res=1;
      //else if (bweight>aweight) res=2;
      //else res=3; 
      if (wr_order_eqterms_const_lex_smaller(g,a,b)) res=2;
      else if (wr_order_eqterms_const_lex_smaller(g,b,a)) res=1;
      else res=3;         
    } 
  } else if (!isdatarec(b)) {
    // b is a constant
    // here a must be a datarec   
    res=1;  
  }
  if (res>=0) {
#ifdef EQORDER_DEBUG  
    dp("\n wr_order_eqterms returns on simple comparison: %d\n",res); 
#endif    
    return res;
  }

  // here a complex case: both a and b are datarecs
  
  wr_clear_countedvarlist(g,(g->xcountedvarlist));
  xw=wr_order_eqterms_weight_vars(g, a, (g->xcountedvarlist), vb);
#ifdef EQORDER_DEBUG   
  printf("\nxcountedvarlist "); 
  wr_show_countedvarlist(g,(g->xcountedvarlist));
  printf("\n");
#endif 
  wr_clear_countedvarlist(g,(g->ycountedvarlist));
  yw=wr_order_eqterms_weight_vars(g, b, (g->ycountedvarlist), vb);
  // a full list misses variables, so the variable condition cannot be tested
  if ((g->xcountedvarlist)[3] || (g->ycountedvarlist)[3]) return 3;
#ifdef EQORDER_DEBUG    
  printf("\nycountedvarlist ");
  wr_show_countedvarlist(g,(g->ycountedvarlist));
  printf("\n");
#endif   
  
#ifdef EQORDER_DEBUG  
    dp("\n wr_order_eqterms calcs xw and yw: %d %d\n",xw,yw); 
    if (wr_countedvarlist_is_subset(g,(g->xcountedvarlist),(g->ycountedvarlist))) {
      wr_printf(" xlist is a subset of ylist \n");
    } else if (wr_countedvarlist_is_subset(g,(g->ycountedvarlist),(g->xcountedvarlist))) {
      wr_printf(" ylist is a subset of xlist \n");
    } else {
      wr_printf(" xlist and ylist are not subsets of each other\n");
    }
#endif   

  
  if (xw>yw && wr_countedvarlist_is_subset(g,(g->ycountedvarlist),(g->xcountedvarlist))) {
    res=1;
  } else if (yw>xw && wr_countedvarlist_is_subset(g,(g->xcountedvarlist),(g->ycountedvarlist))) {
    res=2;
  } else if (xw==yw) {
    // here sizes are the same
    lexorder=wr_order_eqterms_lex_order(g,a,b,vb);
#ifdef EQORDER_DEBUG    
    wr_printf("\nlexorder result: %d\n",lexorder);
#endif       
    // lexorder:
    // 1 if x is smaller than y
    // 2 if y is smaller than x
    if (lexorder==2 && wr_countedvarlist_is_subset(g,(g->ycountedvarlist),(g->xcountedvarlist))) {
       res=1; // a bigger than b (prohibits b)
    } else if (lexorder==1 && wr_countedvarlist_is_subset(g,(g->xcountedvarlist),(g->ycountedvarlist))) {  
       res=2; // b bigger than a (prohibits a)
    } else {
       res=3;
    }   
  } else {
    res=3;
  }        

  #ifdef EQORDER_DEBUG  
    dp("\n wr_order_eqterms returns on complex comparison: %d\n",res); 
  #endif    

  return res;
}

/* ============== KBO (strategy key term_ordering "kbo") ==============

   The Knuth-Bendix ordering: s > t when every variable occurs in s at least
   as often as in t, and the weight of s is greater, or the weights are equal
   and the head of s is greater in the precedence, or the heads are equal and
   at the first pair of different arguments the argument of s is greater
   (by KBO itself). The weights are the ones of weight_lex: a variable
   EQ_ORDER_VAR_WEIGHT, a symbol or a constant wr_order_eqterms_const_weight.
   The precedence is wr_order_prec_cmp. So the two orderings differ only in
   the step at equal weights. A simple form: the weights and the variables of
   the arguments are counted again at each level of the comparison. */

/* the precedence of two heads, a symbol (or a constant) x with a record of
   len fields and y with ylen fields (0 for a constant): fewer fields is
   smaller, then the larger gint is the smaller symbol. 1: x greater, 2: y
   greater, 0: equal. The one place of the precedence of KBO. */

/* ===== the weights and the precedence of the symbols for KBO (keys kbo_weights, kbo_precedence) =====

   With "invfreqrank" or "invfreq"/"invfreqconstmin" the table g->kbo_symtab
   gives each URI symbol of the local database its weight and its place in
   the precedence, indexed by its id (LONGSTR_ID_POS, a dense counter of the
   database): read without a search. wr_kbo_scheme_init builds it at the start
   of a run from one walk of the input clauses: the occurrences of each
   symbol (as E counts them: every occurrence in every literal, predicates
   included), its largest arity, and the rank of its first occurrence (in
   postorder, as E's ClauseComputeFunctionRanks). The schemes follow E
   (che_to_weightgen.c, che_to_precgen.c):
   * invfreqrank: the symbols with the most occurrences weigh 1, each next
     smaller number of occurrences one more; a constant weighs 1 (E's
     to_const_weight 1 or 0, the values of the 213 definitions of E with
     KBO6, invfreqrank and invfreq); a variable weighs 1. Times
     EQ_ORDER_VAR_WEIGHT, so the variable weight stays 10.
   * invfreq: sorted by the occurrences (more is smaller), then the arity
     (smaller is smaller), then the first occurrence (earlier is smaller).
   * invfreqconstmin: the constants below all other symbols (among them
     fewer occurrences is smaller), the other symbols as invfreq.
   A symbol that is not a URI (a small integer, a built-in anonymous
   constant) weighs EQ_ORDER_VAR_WEIGHT and is below every URI symbol in the
   precedence, ordered among them as fields_gint. A URI symbol created after
   the build (an id beyond the table) does not occur in the input: it gets
   the weight of the least frequent class and a place above the table. */

typedef struct { long weight; long prec; } kbo_symcell;

static long* kbo_sort_freq; static long* kbo_sort_arity; static long* kbo_sort_rank; static int kbo_sort_constmin;
static long* kbo_sort_conj; static int kbo_sort_mode; // KBO_PREC_ARITY, _UNARY_FIRST, _INVFREQCONJMAX, _FREQ; else invfreq

/* the class of a symbol at the top of the order of the precedences arity,
   unary_first, invfreqconjmax and freq (a larger class is greater) */
static long kbo_prec_class(long i) {
  long ar=kbo_sort_arity[i];
  switch(kbo_sort_mode) {
  case KBO_PREC_ARITY: return ar;
  case KBO_PREC_UNARY_FIRST: return (ar==0 ? 0 : (ar==1 ? 2 : 1));
  case KBO_PREC_INVFREQCONJMAX: return (kbo_sort_conj[i] ? 1 : 0);
  case KBO_PREC_FREQ: return (ar==0 ? 0 : 1);
  }
  return 0;
}

static int kbo_prec_qcmp(const void* x, const void* y) {
  long i=*(const long*)x, j=*(const long*)y, a, b;
  // occurrence: the id of the symbol, which grows in the order of creation
  // (the parse order of the input; Skolem symbols and names come later)
  if (kbo_sort_mode==KBO_PREC_OCCURRENCE) return (i<j ? -1 : (i>j));
  if (kbo_sort_mode==KBO_PREC_ARITY || kbo_sort_mode==KBO_PREC_UNARY_FIRST ||
      kbo_sort_mode==KBO_PREC_INVFREQCONJMAX || kbo_sort_mode==KBO_PREC_FREQ) {
    a=kbo_prec_class(i); b=kbo_prec_class(j);
    if (a!=b) return (a<b ? -1 : 1);
    if (kbo_sort_freq[i]!=kbo_sort_freq[j]) {
      if (kbo_sort_mode==KBO_PREC_FREQ) return (kbo_sort_freq[i]<kbo_sort_freq[j] ? -1 : 1); // more is greater
      return (kbo_sort_freq[i]>kbo_sort_freq[j] ? -1 : 1); // more is smaller
    }
    if (kbo_sort_arity[i]!=kbo_sort_arity[j]) return (kbo_sort_arity[i]<kbo_sort_arity[j] ? -1 : 1);
    return (kbo_sort_rank[i]<kbo_sort_rank[j] ? -1 : (kbo_sort_rank[i]>kbo_sort_rank[j]));
  }
  if (kbo_sort_constmin) {
    a=(kbo_sort_arity[i]==0); b=(kbo_sort_arity[j]==0);
    if (a!=b) return (a ? -1 : 1); // the constants first (smallest)
    if (a) { // two constants: fewer occurrences is smaller
      if (kbo_sort_freq[i]!=kbo_sort_freq[j]) return (kbo_sort_freq[i]<kbo_sort_freq[j] ? -1 : 1);
      return (kbo_sort_rank[i]<kbo_sort_rank[j] ? -1 : (kbo_sort_rank[i]>kbo_sort_rank[j]));
    }
  }
  if (kbo_sort_freq[i]!=kbo_sort_freq[j]) return (kbo_sort_freq[i]>kbo_sort_freq[j] ? -1 : 1); // more is smaller
  if (kbo_sort_arity[i]!=kbo_sort_arity[j]) return (kbo_sort_arity[i]<kbo_sort_arity[j] ? -1 : 1);
  return (kbo_sort_rank[i]<kbo_sort_rank[j] ? -1 : (kbo_sort_rank[i]>kbo_sort_rank[j]));
}

static void kbo_count_term(glb* g, gint t, long n, long* freq, long* arity, long* rank, long* nextrank, long* conj, int inconj) {
  void* db=g->db; gptr tp; int i, start, end; gint fun; long id, k;
  if (isvar(t)) return;
  if (!isdatarec(t)) {
    if (wg_get_encoded_type(db,t)!=WG_URITYPE) return;
    id=wg_decode_uri_id(db,t);
    if (id<0 || id>=n) return;
    freq[id]++;
    if (inconj) conj[id]=1;
    if (!rank[id]) rank[id]=(*nextrank)++;
    return;
  }
  tp=decode_record(db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start;i<end;i++) if (i!=RECORD_HEADER_GINTS+(g->unify_funpos)) kbo_count_term(g,tp[i],n,freq,arity,rank,nextrank,conj,inconj);
  fun=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
  if (isdatarec(fun) || wg_get_encoded_type(db,fun)!=WG_URITYPE) return;
  id=wg_decode_uri_id(db,fun);
  if (id<0 || id>=n) return;
  freq[id]++;
  if (inconj) conj[id]=1;
  k=end-start-1; // the number of arguments
  if (k>arity[id]) arity[id]=k;
  if (!rank[id]) rank[id]=(*nextrank)++;
}

/* builds g->kbo_symtab for the keys kbo_weights and kbo_precedence; with an
   attached KB the keys are refused (the ids of the KB come from another
   counter) and the default scheme of KBO is used. 0: ok or not needed. */

int wr_kbo_scheme_init(glb* g, int haskb) {
  void* db=g->db;
  long n, i, k, m, nextrank=1, cls, lastfreq, *freq, *arity, *rank, *idx, *conj;
  gint cell, atom; gcell* cellptr; gptr rec; int j, len, inconj;
  kbo_symcell* tab;
  int lpo=((g->term_ordering)==TERM_ORDER_LPO);
  if (g->kbo_symtab) { wr_free(g,g->kbo_symtab); (g->kbo_symtab)=NULL; (g->kbo_symtab_n)=0; }
  // the key kbo_scheme gives the parts that kbo_weights and kbo_precedence do not set
  if (!(g->kbo_weights_set))
    (g->kbo_weights)=((g->kbo_scheme)==KBO_SCHEME_EQUAL ? KBO_WEIGHTS_EQUAL :
                      ((g->kbo_scheme)==KBO_SCHEME_PRECEDENCE ? KBO_WEIGHTS_PRECEDENCE : KBO_WEIGHTS_INVFREQRANK));
  if (!(g->kbo_precedence_set)) {
    switch(g->kbo_scheme) {
    case KBO_SCHEME_INVFREQ: case KBO_SCHEME_PRECEDENCE: (g->kbo_precedence)=KBO_PREC_INVFREQ; break;
    case KBO_SCHEME_INVFREQCONSTMIN: (g->kbo_precedence)=KBO_PREC_INVFREQCONSTMIN; break;
    case KBO_SCHEME_INVFREQCONJMAX: (g->kbo_precedence)=KBO_PREC_INVFREQCONJMAX; break;
    case KBO_SCHEME_UNARY_FIRST: (g->kbo_precedence)=KBO_PREC_UNARY_FIRST; break;
    case KBO_SCHEME_ARITY: (g->kbo_precedence)=KBO_PREC_ARITY; break;
    default: (g->kbo_precedence)=KBO_PREC_FIELDS_GINT;
    }
    // LPO without a precedence key and without kbo_scheme: invfreqconstmin
    if (lpo && !(g->kbo_scheme_set)) (g->kbo_precedence)=KBO_PREC_INVFREQCONSTMIN;
  }
  if ((g->term_ordering)!=TERM_ORDER_KBO && !lpo) return 0;
  if (lpo) (g->kbo_weights)=KBO_WEIGHTS_EQUAL; // LPO has no weights
  if ((g->kbo_weights)==KBO_WEIGHTS_EQUAL && (g->kbo_precedence)==KBO_PREC_FIELDS_GINT) return 0;
  if (haskb) {
    if (g->print_flag) wr_printf("\nkbo_weights and kbo_precedence are not used with an attached KB: equal weights and the precedence fields_gint\n");
    (g->kbo_weights)=KBO_WEIGHTS_EQUAL; (g->kbo_precedence)=KBO_PREC_FIELDS_GINT;
    return 0;
  }
  n=dbmemsegh(db)->longstr_count;
  if (n<=0) return 0;
  freq=wr_calloc(g,5*n,sizeof(long));
  tab=wr_malloc(g,n*sizeof(kbo_symcell));
  if (!freq || !tab) {
    if (freq) wr_free(g,freq);
    if (tab) wr_free(g,tab);
    (g->kbo_weights)=KBO_WEIGHTS_EQUAL; (g->kbo_precedence)=KBO_PREC_FIELDS_GINT;
    return 0;
  }
  arity=freq+n; rank=freq+2*n; idx=freq+3*n; conj=freq+4*n;
  // the clause list of the run, after presat: a symbol of a clause with the
  // role goal or assumption is a symbol of the goal (invfreqconjmax)
  for(cell=wr_eqp_run_list(g,db); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    rec=offsettoptr(db,cellptr->car);
    inconj=(wr_cl_is_goal(g,rec) || wr_cl_is_assumption(g,rec));
    if (wg_rec_is_rule_clause(db,rec)) {
      len=wg_count_clause_atoms(db,rec);
      for(j=0;j<len;j++) {
        atom=wg_get_rule_clause_atom(db,rec,j);
        kbo_count_term(g,atom,n,freq,arity,rank,&nextrank,conj,inconj);
      }
    } else {
      kbo_count_term(g,encode_record(db,rec),n,freq,arity,rank,&nextrank,conj,inconj);
    }
  }
  // the precedence: the symbols that occur, sorted; the place is the precedence (larger is greater)
  for(i=0,m=0;i<n;i++) if (freq[i]>0) idx[m++]=i;
  kbo_sort_freq=freq; kbo_sort_arity=arity; kbo_sort_rank=rank; kbo_sort_conj=conj;
  kbo_sort_constmin=((g->kbo_precedence)==KBO_PREC_INVFREQCONSTMIN);
  kbo_sort_mode=(g->kbo_precedence);
  qsort(idx,m,sizeof(long),kbo_prec_qcmp);
  kbo_sort_mode=KBO_PREC_INVFREQ;
  for(i=0;i<n;i++) { tab[i].prec=m+1+i; tab[i].weight=EQ_ORDER_VAR_WEIGHT; } // a symbol that does not occur
  for(k=0;k<m;k++) tab[idx[k]].prec=k+1;
  // the weights: the classes of the occurrences, from the most frequent (1) on
  if ((g->kbo_weights)==KBO_WEIGHTS_PRECEDENCE) {
    // the place in the precedence (from 1), times the variable weight; a symbol that does not occur: m+1
    for(k=0;k<m;k++) tab[idx[k]].weight=(k+1)*EQ_ORDER_VAR_WEIGHT;
    (g->kbo_unseen_weight)=(m+1)*EQ_ORDER_VAR_WEIGHT;
    for(i=0;i<n;i++) if (freq[i]==0) tab[i].weight=(g->kbo_unseen_weight);
  } else if ((g->kbo_weights)==KBO_WEIGHTS_INVFREQRANK) {
    // sort by the occurrences, more first (the order of invfreq without the constants rule)
    kbo_sort_constmin=0;
    qsort(idx,m,sizeof(long),kbo_prec_qcmp);
    cls=0; lastfreq=-1;
    for(k=0;k<m;k++) {
      if (freq[idx[k]]!=lastfreq) { cls++; lastfreq=freq[idx[k]]; }
      tab[idx[k]].weight=(arity[idx[k]]==0 ? 1 : cls)*EQ_ORDER_VAR_WEIGHT;
    }
    (g->kbo_unseen_weight)=(cls+1)*EQ_ORDER_VAR_WEIGHT;
    for(i=0;i<n;i++) if (freq[i]==0) tab[i].weight=(g->kbo_unseen_weight);
  } else {
    (g->kbo_unseen_weight)=EQ_ORDER_VAR_WEIGHT;
  }
  wr_free(g,freq);
  (g->kbo_symtab)=tab; (g->kbo_symtab_n)=n;
  // admissibility: no symbol of weight 0 and no constant lighter than a variable
  for(i=0;i<n;i++) {
    if (tab[i].weight<EQ_ORDER_VAR_WEIGHT) {
      wr_errprint("kbo_weights: a weight below the variable weight; the equal weights are used");
      wr_free(g,g->kbo_symtab); (g->kbo_symtab)=NULL; (g->kbo_symtab_n)=0;
      (g->kbo_weights)=KBO_WEIGHTS_EQUAL; (g->kbo_precedence)=KBO_PREC_FIELDS_GINT;
      return 1;
    }
  }
  return 0;
}

/* the weight of a symbol or a constant under the scheme of kbo_weights */

static long wr_kbo_sym_weight(glb* g, gint a) {
  long id;
  if (!(g->kbo_symtab) || ((g->kbo_weights)!=KBO_WEIGHTS_INVFREQRANK && (g->kbo_weights)!=KBO_WEIGHTS_PRECEDENCE)) return EQ_ORDER_VAR_WEIGHT;
  if (isdatarec(a) || wg_get_encoded_type(g->db,a)!=WG_URITYPE) return EQ_ORDER_VAR_WEIGHT;
  id=wg_decode_uri_id(g->db,a);
  if (id>=0 && id<(g->kbo_symtab_n)) return ((kbo_symcell*)(g->kbo_symtab))[id].weight;
  return (g->kbo_unseen_weight);
}

/* the place of a URI symbol in the precedence of kbo_precedence; 0 for a symbol that is not a URI */

static long wr_kbo_sym_prec(glb* g, gint a) {
  long id;
  if (isdatarec(a) || wg_get_encoded_type(g->db,a)!=WG_URITYPE) return 0;
  id=wg_decode_uri_id(g->db,a);
  if (id>=0 && id<(g->kbo_symtab_n)) return ((kbo_symcell*)(g->kbo_symtab))[id].prec;
  return (g->kbo_symtab_n)+1+id;
}

static int wr_order_prec_cmp(glb* g, gint x, int xlen, gint y, int ylen) {
  long px, py;
  if ((g->kbo_symtab) && (g->kbo_precedence)!=KBO_PREC_FIELDS_GINT &&
      ((g->term_ordering)==TERM_ORDER_KBO || (g->term_ordering)==TERM_ORDER_LPO)) {
    px=wr_kbo_sym_prec(g,x); py=wr_kbo_sym_prec(g,y);
    if (px!=py) return (px>py ? 1 : 2);
    if (px!=0) { // the same URI symbol: the number of fields
      if (xlen<ylen) return 2;
      if (ylen<xlen) return 1;
      return 0;
    }
    // two symbols that are not URIs: as fields_gint
  }
  if (xlen<ylen) return 2;
  if (ylen<xlen) return 1;
  if (x==y) return 0;
  if (wr_order_eqterms_const_lex_smaller(g,x,y)) return 2;
  return 1;
}

/* 0: equal, 1: a greater, 2: b greater, 3: not comparable */

/* ground_join: the order of the variables of a tested equation (g->gj_ranks,
   NULL outside a test; Reasoner/gjoin.h). The comparison then holds for
   every ground substitution that agrees with the order: a variable is
   compared with a variable by its rank; a term that is not a variable is
   greater than a variable x when it contains a variable of rank at least
   that of x; a variable is not greater than a term that is not a variable.
   A variable without a rank takes the comparison of today. */

int wr_gj_rank(glb* g, gint v) {
  gj_ranks_t* r=(gj_ranks_t*)(g->gj_ranks);
  int i;
  if (!r) return -1;
  for(i=0;i<r->n;i++) if (r->var[i]==v) return r->rank[i];
  (g->stat_gj_norank)++; // must not occur: every variable of a tested instance has a rank
  return -1;
}

/* two variables x!=y with ranks: 1 x greater, 2 y greater; 0 when a rank is missing */

static int wr_gj_var_order(glb* g, gint x, gint y) {
  int rx=wr_gj_rank(g,x), ry=wr_gj_rank(g,y);
  if (rx<0 || ry<0 || rx==ry) return 0;
  return (rx>ry ? 1 : 2);
}

/* the variable condition of KBO for a > b under the ranks: for every rank k,
   a has at least as many occurrences of variables of rank k or higher as b
   (the lists of wr_order_eqterms_weight_vars: pairs of a variable and its
   count from index 4 to list[1]); 1 holds, 0 fails, -1 a variable without a
   rank (the caller then takes the condition of today) */

static int wr_gj_vars_ge(glb* g, cvec alist, cvec blist) {
  long ca[GJ_MAXVARS], cb[GJ_MAXVARS], sa=0, sb=0;
  int i, k;
  for(k=0;k<GJ_MAXVARS;k++) { ca[k]=0; cb[k]=0; }
  for(i=4;i<alist[1];i+=2) {
    k=wr_gj_rank(g,alist[i]);
    if (k<0 || k>=GJ_MAXVARS) return -1;
    ca[k]+=alist[i+1];
  }
  for(i=4;i<blist[1];i+=2) {
    k=wr_gj_rank(g,blist[i]);
    if (k<0 || k>=GJ_MAXVARS) return -1;
    cb[k]+=blist[i+1];
  }
  for(k=GJ_MAXVARS-1;k>=0;k--) {
    sa+=ca[k]; sb+=cb[k];
    if (sa<sb) return 0;
  }
  return 1;
}

static int wr_kbo_cmp(glb* g, gint a, gint b, gptr vb) {
  void* db=g->db;
  gptr aptr, bptr;
  gint tmp; // for VARVAL_F
  int aw, bw, asub, bsub, alen, blen, c, i, start, end;
  if (isvar(a) && vb!=NULL) a=VARVAL_F(a,vb);
  if (isvar(b) && vb!=NULL) b=VARVAL_F(b,vb);
  if (a==b) return 0;
  if (isvar(a) && isvar(b) && (g->gj_ranks)) {
    int c=wr_gj_var_order(g,a,b);
    if (c) return c;
  }
  if (isvar(a)) {
    if (isdatarec(b) && wr_order_eqterms_occurs_in(g,a,b,vb)) return 2;
    return 3;
  }
  if (isvar(b)) {
    if (isdatarec(a) && wr_order_eqterms_occurs_in(g,b,a,vb)) return 1;
    return 3;
  }
  if (!isdatarec(a) && !isdatarec(b)) {
    // two constants: the weights, then the precedence
    aw=wr_order_eqterms_const_weight(g,a); bw=wr_order_eqterms_const_weight(g,b);
    if (aw>bw) return 1;
    if (bw>aw) return 2;
    return wr_order_prec_cmp(g,a,0,b,0);
  }
  wr_clear_countedvarlist(g,(g->xcountedvarlist));
  aw=wr_order_eqterms_weight_vars(g,a,(g->xcountedvarlist),vb);
  wr_clear_countedvarlist(g,(g->ycountedvarlist));
  bw=wr_order_eqterms_weight_vars(g,b,(g->ycountedvarlist),vb);
  // a full list misses variables, so the variable condition cannot be tested
  if ((g->xcountedvarlist)[3] || (g->ycountedvarlist)[3]) {
    if (g->gj_ranks) (g->stat_gj_incomplete)++;
    return 3;
  }
  // the variable conditions, before the comparison of the arguments reuses the lists
  bsub=-1; asub=-1;
  if (g->gj_ranks) {
    // ground_join: the condition under the order of the variables
    bsub=wr_gj_vars_ge(g,(g->xcountedvarlist),(g->ycountedvarlist));
    asub=wr_gj_vars_ge(g,(g->ycountedvarlist),(g->xcountedvarlist));
  }
  if (bsub<0 || asub<0) {
    bsub=wr_countedvarlist_is_subset(g,(g->ycountedvarlist),(g->xcountedvarlist)); // needed for a > b
    asub=wr_countedvarlist_is_subset(g,(g->xcountedvarlist),(g->ycountedvarlist)); // needed for b > a
  }
  if (aw>bw) return (bsub ? 1 : 3);
  if (bw>aw) return (asub ? 2 : 3);
  // equal weights and a constant against a compound term: the precedence of
  // the heads decides. With the weights equal and invfreqrank a constant
  // weighs EQ_ORDER_VAR_WEIGHT and a compound term at least twice that, so the
  // case does not occur; with the weights precedence a constant can weigh as
  // much as a compound term.
  if (!isdatarec(a) || !isdatarec(b)) {
    gint ha=a, hb=b; int la=0, lb=0;
    if (isdatarec(a)) { aptr=decode_record(db,a); ha=aptr[RECORD_HEADER_GINTS+(g->unify_funpos)]; la=get_record_len(aptr); }
    if (isdatarec(b)) { bptr=decode_record(db,b); hb=bptr[RECORD_HEADER_GINTS+(g->unify_funpos)]; lb=get_record_len(bptr); }
    c=wr_order_prec_cmp(g,ha,la,hb,lb);
    if (c==1) return (bsub ? 1 : 3);
    if (c==2) return (asub ? 2 : 3);
    return 3;
  }
  aptr=decode_record(db,a); bptr=decode_record(db,b);
  alen=get_record_len(aptr); blen=get_record_len(bptr);
  c=wr_order_prec_cmp(g,aptr[RECORD_HEADER_GINTS+(g->unify_funpos)],alen,
                        bptr[RECORD_HEADER_GINTS+(g->unify_funpos)],blen);
  if (c==1) return (bsub ? 1 : 3);
  if (c==2) return (asub ? 2 : 3);
  // equal heads: the first pair of different arguments
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,aptr);
  for(i=start;i<end;i++) {
    if (i==RECORD_HEADER_GINTS+(g->unify_funpos)) continue;
    c=wr_kbo_cmp(g,aptr[i],bptr[i],vb);
    if (c==0) continue;
    if (c==1) return (bsub ? 1 : 3);
    if (c==2) return (asub ? 2 : 3);
    return 3;
  }
  return 0;
}

/* ===== the lexicographic path ordering (term_ordering "lpo") =====

   The comparison of Loechner's clpo, as Vampire's LPO.cpp (compare, clpo,
   cMA, cLMA, cAA, alpha, and the one-directional lpo, lexMAE, majo): one pass
   decides greater, less, equal or incomparable. The heads are compared by
   wr_order_prec_cmp, the precedence of KBO (the table of kbo_precedence, or
   fields_gint): one strict total order of the symbols for a run. Variables
   are dereferenced through vb at each node; s is greater than a variable x
   when x occurs in s and s is not x (wr_order_eqterms_occurs_in, as KBO).
   Terms are not shared: two equal terms are found equal by the walk.
   A cap on the depth of the recursion (LPO_MAX_DEPTH, as E's
   LPORecursionDepthLimit) and on the steps of one comparison
   (LPO_MAX_STEPS): past either the top-level call gives incomparable, in
   both directions, whatever the inner calls gave. The counters are set at the
   start of each top-level call (wr_lpo_cmp). */

#define LPO_MAX_DEPTH 1000
#define LPO_MAX_STEPS 50000L
#define LPO_EQ 0
#define LPO_GT 1
#define LPO_LT 2
#define LPO_INC 3

static int lpo_depth=0, lpo_capped=0;
static long lpo_steps=0;

static int lpo_reverse(int r) { return (r==LPO_GT ? LPO_LT : (r==LPO_LT ? LPO_GT : r)); }

/* the head of a term (the symbol of a record, or the constant) and its fields (0 for a constant) */
static gint lpo_head(glb* g, gint t, int* len) {
  gptr tp;
  if (!isdatarec(t)) { *len=0; return t; }
  tp=decode_record(g->db,t);
  *len=get_record_len(tp);
  return tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
}

/* the arguments of a record t: a pointer to the first and their number; the
   symbol is the field at start (unify_funpos equals unify_firstuseterm, as in
   the walks of okr_gt) and the arguments follow it (no copy) */
static gint* lpo_args(glb* g, gint t, int* n) {
  gptr tp; int start, end;
  if (!isdatarec(t)) { *n=0; return NULL; }
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  *n=end-start-1;
  return tp+start+1;
}

/* one more step and one more level: 0 when a cap is passed (the caller then
   returns at once, without the matching lpo_depth--) */
static int lpo_enter(void) {
  if (lpo_capped) return 0;
  lpo_steps++;
  lpo_depth++;
  if (lpo_steps>LPO_MAX_STEPS || lpo_depth>LPO_MAX_DEPTH) { lpo_capped=1; lpo_depth--; return 0; }
  return 1;
}

static int lpo_cmp(glb* g, gint s, gint t, gptr vb);
static int lpo_ge(glb* g, gint s, gint t, gptr vb);

/* some argument of sl (n of them) is greater than or equal to t: LPO_GT, else LPO_INC */
static int lpo_alpha(glb* g, gint* sl, int n, gint t, gptr vb) {
  int i;
  for(i=0;i<n;i++) if (lpo_ge(g,sl[i],t,vb)!=LPO_INC) return LPO_GT;
  return LPO_INC;
}

/* s greater than each of the arguments tl (n), given that the head of s is greater: as Vampire's cMA */
static int lpo_cma(glb* g, gint s, gint t, gint* tl, int n, gptr vb) {
  int i, r;
  for(i=0;i<n;i++) {
    r=lpo_cmp(g,s,tl[i],vb);
    if (r==LPO_EQ || r==LPO_LT) return LPO_LT;
    if (r==LPO_INC) return lpo_reverse(lpo_alpha(g,tl+i+1,n-i-1,s,vb));
  }
  return LPO_GT;
}

static int lpo_caa(glb* g, gint s, gint t, gint* sl, gint* tl, int n, gptr vb) {
  if (lpo_alpha(g,sl,n,t,vb)==LPO_GT) return LPO_GT;
  return lpo_reverse(lpo_alpha(g,tl,n,s,vb));
}

/* the same head: the arguments from the left */
static int lpo_clma(glb* g, gint s, gint t, gint* sl, gint* tl, int n, gptr vb) {
  int i, r;
  for(i=0;i<n;i++) {
    r=lpo_cmp(g,sl[i],tl[i],vb);
    if (r==LPO_EQ) continue;
    if (r==LPO_GT) return lpo_cma(g,s,t,tl+i+1,n-i-1,vb);
    if (r==LPO_LT) return lpo_reverse(lpo_cma(g,t,s,sl+i+1,n-i-1,vb));
    return lpo_caa(g,s,t,sl+i+1,tl+i+1,n-i-1,vb);
  }
  return LPO_EQ;
}

/* s and t not variables */
static int lpo_clpo(glb* g, gint s, gint t, gptr vb) {
  gint sh, th, *sl, *tl;
  int slen, tlen, sn, tn, c;
  sh=lpo_head(g,s,&slen); th=lpo_head(g,t,&tlen);
  sl=lpo_args(g,s,&sn); tl=lpo_args(g,t,&tn);
  c=wr_order_prec_cmp(g,sh,slen,th,tlen);
  if (c==0) return lpo_clma(g,s,t,sl,tl,sn,vb);
  if (c==1) return lpo_cma(g,s,t,tl,tn,vb);
  return lpo_reverse(lpo_cma(g,t,s,sl,sn,vb));
}

/* the full comparison: LPO_EQ, LPO_GT, LPO_LT or LPO_INC */
static int lpo_cmp(glb* g, gint s, gint t, gptr vb) {
  gint tmp; // for VARVAL_F
  int r;
  if (!lpo_enter()) return LPO_INC;
  if (isvar(s) && vb!=NULL) s=VARVAL_F(s,vb);
  if (isvar(t) && vb!=NULL) t=VARVAL_F(t,vb);
  if (s==t) r=LPO_EQ;
  else if (isvar(s) && isvar(t) && (g->gj_ranks) && wr_gj_var_order(g,s,t)) r=wr_gj_var_order(g,s,t); // LPO_GT 1, LPO_LT 2
  else if (isvar(s)) r=((isdatarec(t) && wr_order_eqterms_occurs_in(g,s,t,vb)) ? LPO_LT : LPO_INC);
  else if (isvar(t)) r=((isdatarec(s) && wr_order_eqterms_occurs_in(g,t,s,vb)) ? LPO_GT : LPO_INC);
  else r=lpo_clpo(g,s,t,vb);
  lpo_depth--;
  return r;
}

/* s greater than each of the arguments tl (n): LPO_GT, else LPO_INC */
static int lpo_majo(glb* g, gint s, gint* tl, int n, gptr vb) {
  int i;
  for(i=0;i<n;i++) if (lpo_ge(g,s,tl[i],vb)!=LPO_GT) return LPO_INC;
  return LPO_GT;
}

static int lpo_lexmae(glb* g, gint s, gint t, gint* sl, gint* tl, int n, gptr vb) {
  int i, r;
  for(i=0;i<n;i++) {
    r=lpo_ge(g,sl[i],tl[i],vb);
    if (r==LPO_EQ) continue;
    if (r==LPO_GT) return lpo_majo(g,s,tl+i+1,n-i-1,vb);
    return lpo_alpha(g,sl+i+1,n-i-1,t,vb);
  }
  return LPO_EQ;
}

/* one direction: s greater than or equal to t: LPO_EQ, LPO_GT, else LPO_INC */
static int lpo_ge(glb* g, gint s, gint t, gptr vb) {
  gint tmp; // for VARVAL_F
  gint sh, th, *sl, *tl;
  int slen, tlen, sn, tn, c, r;
  if (!lpo_enter()) return LPO_INC;
  if (isvar(s) && vb!=NULL) s=VARVAL_F(s,vb);
  if (isvar(t) && vb!=NULL) t=VARVAL_F(t,vb);
  if (s==t) r=LPO_EQ;
  else if (isvar(s) && isvar(t) && (g->gj_ranks) && wr_gj_var_order(g,s,t)==1) r=LPO_GT;
  else if (isvar(s)) r=LPO_INC;
  else if (isvar(t)) r=((isdatarec(s) && wr_order_eqterms_occurs_in(g,t,s,vb)) ? LPO_GT : LPO_INC);
  else {
    sh=lpo_head(g,s,&slen); th=lpo_head(g,t,&tlen);
    sl=lpo_args(g,s,&sn); tl=lpo_args(g,t,&tn);
    c=wr_order_prec_cmp(g,sh,slen,th,tlen);
    if (c==0) r=lpo_lexmae(g,s,t,sl,tl,sn,vb);
    else if (c==1) r=lpo_majo(g,s,tl,tn,vb);
    else r=lpo_alpha(g,sl,sn,t,vb);
  }
  lpo_depth--;
  return r;
}

/* the top-level comparison: 0 equal, 1 a greater, 2 b greater, 3 incomparable
   (also when a cap was passed) */
static int wr_lpo_cmp(glb* g, gint a, gint b, gptr vb) {
  int r;
  lpo_depth=0; lpo_steps=0; lpo_capped=0;
  r=lpo_cmp(g,a,b,vb);
  if (lpo_capped) {
    r=LPO_INC;
    if (g->gj_ranks) (g->stat_gj_incomplete)++;
  }
  lpo_depth=0; lpo_steps=0; lpo_capped=0;
  return r;
}

/* the comparison of two terms or atoms under the term ordering of the run
   (KBO or LPO): 0 equal, 1 a greater, 2 b greater, 3 incomparable */
static int wr_term_cmp(glb* g, gint a, gint b, gptr vb) {
  if ((g->term_ordering)==TERM_ORDER_LPO) return wr_lpo_cmp(g,a,b,vb);
  return wr_kbo_cmp(g,a,b,vb);
}

/* Superposition literal order. Predicate atoms are above proper equalities
   (as in iProver). For equations use the multiset extension of KBO on the
   two sides, repeating both sides of a disequality. */
static int wr_sel_eq_sides(glb* g, gint atom, gint* sides) {
  gptr rec=rotp(g,atom);
  if (!wr_equality_atom(g,atom) || get_record_len(rec)<=g->unify_funarg2pos) return 0;
  sides[0]=rec[RECORD_HEADER_GINTS+g->unify_funarg1pos];
  sides[1]=rec[RECORD_HEADER_GINTS+g->unify_funarg2pos];
  return 1;
}

static int wr_literal_greater(glb* g, gint a, int neg_a, gint b, int neg_b, gptr vb) {
  gint x[4],y[4];
  int eq_a=wr_sel_eq_sides(g,a,x), eq_b=wr_sel_eq_sides(g,b,y);
  int nx=neg_a ? 4 : 2, ny=neg_b ? 4 : 2;
  int i,j,c,used_x=0,used_y=0;
  if (eq_a!=eq_b) return eq_b;
  if (!eq_a) {
    c=wr_term_cmp(g,a,b,vb);
    return c==1 || (c==0 && neg_a && !neg_b);
  }
  x[2]=x[0]; x[3]=x[1]; y[2]=y[0]; y[3]=y[1];
  /* Cancel equal elements with multiplicity. Each remaining element of
     y must be strictly dominated by some remaining element of x. */
  for(i=0;i<nx;i++) for(j=0;j<ny;j++) {
    if (!(used_y & (1<<j)) && wr_term_cmp(g,x[i],y[j],vb)==0) {
      used_x|=1<<i; used_y|=1<<j; break;
    }
  }
  if (used_x==((1<<nx)-1)) return 0;
  for(j=0;j<ny;j++) {
    if (used_y & (1<<j)) continue;
    for(i=0;i<nx;i++) {
      if (!(used_x & (1<<i)) && wr_term_cmp(g,x[i],y[j],vb)==1) break;
    }
    if (i==nx) return 0;
  }
  return 1;
}

static int wr_literal_maximal(glb* g, gptr cl, int pos, int len, gptr vb) {
  gint a=wg_get_rule_clause_atom(g->db,cl,pos);
  int neg=!!wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,pos));
  int j;
  for(j=0;j<len;j++) {
    gint b;
    int other_neg;
    if (j==pos) continue;
    b=wg_get_rule_clause_atom(g->db,cl,j);
    if (wr_answer_lit(g,b) || wr_specialcomp_lit(g,b)) continue;
    other_neg=!!wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,j));
    if (wr_literal_greater(g,b,other_neg,a,neg,vb)) return 0;
  }
  return 1;
}

static int wr_unique_max_explicit(glb* g, gptr cl, int len);

/* Called under the unifier. A selected negative remains eligible under
   substitution. Every other ordinary literal used here came from maximals,
   except in the modes single_best and fewest_inferences, which select one
   literal of either sign explicitly: it stays eligible. In
   unique_max_or_complex a literal admitted as maximal (the clause has no
   negative or at most one maximal literal) is checked again, of either
   sign; a negative selected by the ranking stays eligible. */
int wr_instance_literal_allowed(glb* g, gptr cl, gint atom) {
  int i,len;
  if (!wg_rec_is_rule_clause(g->db,cl)) return 1;
  len=wg_count_clause_atoms(g->db,cl);
  if (len<=1 || wr_specialcomp_lit(g,atom)) return 1;
  if (g->literal_selection==WR_SEL_SINGLE_BEST || g->literal_selection==WR_SEL_FEWEST) return 1;
  for(i=0;i<len;i++) if (wg_get_rule_clause_atom(g->db,cl,i)==atom) {
    if (g->literal_selection==WR_SEL_UNIQUE_MAX) {
      if (wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,i)) &&
          wr_unique_max_explicit(g,cl,len)) return 1;
      return wr_literal_maximal(g,cl,i,len,g->varbanks);
    }
    if (g->literal_selection!=WR_SEL_MAXIMAL &&
        wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,i))) return 1;
    return wr_literal_maximal(g,cl,i,len,g->varbanks);
  }
  return 0;
}

static int wr_selection_size(glb* g, gint t) {
  gptr rec;
  int i,end,size=0;
  if (!isdatarec(t)) return 1;
  rec=rotp(g,t);
  end=wr_term_unify_endpos(g,rec);
  for(i=wr_term_unify_startpos(g);i<end;i++) size+=wr_selection_size(g,rec[i]);
  return size;
}

static int wr_predicate_also_positive(glb* g, gptr cl, int len, gint atom) {
  int j,head=RECORD_HEADER_GINTS+g->unify_funpos;
  gint pred=rotp(g,atom)[head];
  for(j=0;j<len;j++) {
    if (!wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,j)) &&
        rotp(g,wg_get_rule_clause_atom(g->db,cl,j))[head]==pred) return 1;
  }
  return 0;
}

/* Constant-time bucket lengths estimate resolution partners of a negative.
   No candidate unification or paramodulation enumeration in this estimate. */
static long wr_resolution_candidate_count(glb* g, gint atom) {
  vec index=rotp(g,g->hash_pos_atoms);
#ifdef SIMPLE_ACTIVE_SEARCH_HASH
  return wr_clterm_hashlist_len(g,index,wr_atom_funhash(g,atom));
#else
  gint prefix[ATOM_PREFHASH_MAXLEN+1];
  int len=wr_atom_calc_prefhashes(g,atom,prefix),i;
  long count=0;
  if (len<=0) return 0;
  for(i=0;i<ATOM_PREFHASH_MAXLEN;i++) {
    gint hash=WR_HASH_NORM(WR_HASH_ADD(i,prefix[i<len ? i : len-1]),NROF_CLTERM_HASHVEC_ELS);
    count+=wr_clterm_hashlist_len(g,index,hash);
  }
  return count;
#endif
}

typedef struct { int priority; long weight; } wr_literal_quality;

static int wr_quality_better(wr_literal_quality a, wr_literal_quality b) {
  return a.priority>b.priority || (a.priority==b.priority && a.weight>b.weight);
}

static wr_literal_quality wr_selection_quality(glb* g, gptr cl, int len, gint atom, gint meta) {
  wr_literal_quality q={0,0};
  gint sides[2];
  int eq,size;
  switch(g->literal_selection) {
  case WR_SEL_LOOKAHEAD:
    q.weight=-wr_resolution_candidate_count(g,atom);
    break;
  case WR_SEL_FIRST_NEG:
    break;
  case WR_SEL_AVOID_POS:
    q.priority=!wr_predicate_also_positive(g,cl,len,atom);
    q.weight=wr_selection_size(g,atom);
    break;
  case WR_SEL_COMPLEX:
  case WR_SEL_COMPLEX_HORN:
    eq=wr_sel_eq_sides(g,atom,sides);
    if (eq && isvar(sides[0]) && isvar(sides[1])) q.priority=2;
    else if (wg_atom_meta_is_ground(g->db,meta)) {
      q.priority=1; q.weight=-wr_selection_size(g,atom);
    } else if (eq) {
      q.weight=abs(wr_selection_size(g,sides[0])-wr_selection_size(g,sides[1]));
    } else q.weight=wr_selection_size(g,atom)-1; /* predicate = true */
    break;
  default:
    size=wr_selection_size(g,atom);
    if (g->literal_selection==WR_SEL_BEST_NEGATIVE)
      q.priority=wg_atom_meta_is_neg(g->db,meta) && wr_sel_eq_sides(g,atom,sides);
    q.weight=(g->literal_selection==WR_SEL_MIN_NEG ? -size : size);
  }
  return q;
}

/* A unique maximal Horn head can generate useful equations immediately. */
static int wr_unique_maximal_head(glb* g, gptr cl, int len) {
  int i,head=-1;
  for(i=0;i<len;i++) {
    gint a=wg_get_rule_clause_atom(g->db,cl,i);
    if (wr_answer_lit(g,a) || wr_specialcomp_lit(g,a)) continue;
    if (!wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,i))) {
      if (head>=0) return 0;
      head=i;
    }
  }
  if (head<0) return 0;
  for(i=0;i<len;i++) {
    gint a=wg_get_rule_clause_atom(g->db,cl,i);
    if (i==head || wr_answer_lit(g,a) || wr_specialcomp_lit(g,a)) continue;
    if (!wr_literal_greater(g,wg_get_rule_clause_atom(g->db,cl,head),0,a,1,NULL)) return 0;
  }
  return 1;
}


/* ---- the selectors single_best, unique_max_or_complex and fewest_inferences ---- */

static int wr_sel_ordinary(glb* g, gint atom) {
  return !wr_answer_lit(g,atom) && !wr_specialcomp_lit(g,atom);
}

static int wr_sel_neg(glb* g, gptr cl, int i) {
  return !!wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,i));
}

/* single_best: one ordinary literal of either sign. A negative equality
   first, then the larger symbol count, then the negative sign; the first in
   the clause on a tie. A positive or a literal that is not maximal can win. */

static int wr_single_best_literal(glb* g, gptr cl, int len) {
  int i,best=-1,bp=0,bs=0,bn=0,p,sz,n;
  gint atom,sides[2];
  for(i=0;i<len;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (!wr_sel_ordinary(g,atom)) continue;
    n=wr_sel_neg(g,cl,i);
    p=(n && wr_sel_eq_sides(g,atom,sides));
    sz=wr_selection_size(g,atom);
    if (best<0 || p>bp || (p==bp && (sz>bs || (sz==bs && n>bn)))) { best=i; bp=p; bs=sz; bn=n; }
  }
  return best;
}

/* The standard term weight of E: 2 for a symbol (a function symbol, a
   constant, a string or a number), 1 for a variable. */

static long wr_sel_std_weight(glb* g, gint t) {
  gptr rec;
  int i,end;
  long w=0;
  if (isvar(t)) return 1;
  if (!isdatarec(t)) return 2;
  rec=rotp(g,t);
  end=wr_term_unify_endpos(g,rec);
  for(i=wr_term_unify_startpos(g);i<end;i++) w+=wr_sel_std_weight(g,rec[i]);
  return w;
}

/* unique_max_or_complex, the case with a negative and at least two maximal
   literals: 1 when the clause is in it. The maximal literals are those of
   the selection (no substitution); with stop the count ends at two. */

static int wr_unique_max_explicit(glb* g, gptr cl, int len) {
  int i,nneg=0,nmax=0;
  gint atom;
  for(i=0;i<len;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (wr_sel_ordinary(g,atom) && wr_sel_neg(g,cl,i)) { nneg=1; break; }
  }
  if (!nneg) return 0;
  for(i=0;i<len && nmax<2;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (wr_sel_ordinary(g,atom) && wr_literal_maximal(g,cl,i,len,NULL)) nmax++;
  }
  return nmax>=2;
}

/* unique_max_or_complex (E's SelectMaxLComplexAvoidPosPred): mask holds the
   maximal flags of the ordinary literals. With no negative or at most one
   maximal literal the maximal set stays. Otherwise one negative: the least
   of (w1, w2, w3), the first in the clause on a tie: w1 = 100 if not
   maximal, +10 if not a disequality of two variables, +1 if not ground; w2 =
   minus (100*|l-r| + l + r) with the standard weights of the two sides (a
   predicate atom against a truth constant of weight 2); w3 = the positive
   literals of the clause with the same predicate (for an equality: the
   positive equalities). */

static void wr_unique_max_or_complex(glb* g, gptr cl, int len, gptr mask) {
  int i,j,nneg=0,nmax=0,best=-1,eq,eqj;
  long w1,w2,w3,b1=0,b2=0,b3=0,l,r;
  gint atom,meta,sides[2],sj[2],head,pred;
  for(i=0;i<len;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (!wr_sel_ordinary(g,atom)) continue;
    if (mask[i+1]) nmax++;
    if (wr_sel_neg(g,cl,i)) nneg++;
  }
  if (!nneg || nmax<=1) return;
  head=RECORD_HEADER_GINTS+g->unify_funpos;
  for(i=0;i<len;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (!wr_sel_ordinary(g,atom) || !wr_sel_neg(g,cl,i)) continue;
    meta=wg_get_rule_clause_atom_meta(g->db,cl,i);
    eq=wr_sel_eq_sides(g,atom,sides);
    w1=(mask[i+1] ? 0 : 100);
    if (!(eq && isvar(sides[0]) && isvar(sides[1]))) w1+=10;
    if (!wg_atom_meta_is_ground(g->db,meta)) w1+=1;
    if (eq) { l=wr_sel_std_weight(g,sides[0]); r=wr_sel_std_weight(g,sides[1]); }
    else { l=wr_sel_std_weight(g,atom); r=2; }
    w2=-(100*(l>r ? l-r : r-l)+l+r);
    pred=rotp(g,atom)[head];
    w3=0;
    for(j=0;j<len;j++) {
      gint aj=wg_get_rule_clause_atom(g->db,cl,j);
      if (!wr_sel_ordinary(g,aj) || wr_sel_neg(g,cl,j)) continue;
      eqj=wr_sel_eq_sides(g,aj,sj);
      if (eq ? eqj : (!eqj && rotp(g,aj)[head]==pred)) w3++;
    }
    if (best<0 || w1<b1 || (w1==b1 && (w2<b2 || (w2==b2 && w3<b3)))) {
      best=i; b1=w1; b2=w2; b3=w3;
    }
  }
  for(i=0;i<len;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (wr_sel_ordinary(g,atom)) mask[i+1]=(i==best);
  }
}

/* fewest_inferences: the count of the generating inferences of the literal
   i of the given clause cl with the active clauses, before the clause is
   built: equality resolution, binary resolution, and both directions of
   paramodulation when the run uses them, as in the given-clause loop
   (wr_genloop). The inference loops run with a mask of the literal i alone
   and with g->sel_counting set: the result functions count a candidate and
   build nothing (wr_sel_count_hit). The count stops above limit (-1: no
   limit): derived_overflow_timeout ends every loop, as at a time limit, and
   is restored afterwards. kinds: 1 resolution, 2 equality resolution, 4
   paramodulation. Every unification is undone by the loops. */

static long wr_fewest_count(glb* g, gptr cl, int len, int i, long limit, int kinds) {
  gptr mask=g->tmp_resolvability_vec;
  int k,savedtimeout=(g->derived_overflow_timeout);
  int savedsel=(g->print_litterm_selection), savedact=(g->print_active_cl);
  for(k=0;k<len;k++) mask[k+1]=(k==i);
  (g->print_litterm_selection)=0; (g->print_active_cl)=0;
  (g->sel_count)=0; (g->sel_count_limit)=limit; (g->sel_counting)=1;
  if ((kinds&2) && (g->use_equality)) wr_resolve_equality_reflexive(g,cl,NULL);
  if ((kinds&1) && !(g->derived_overflow_timeout)) wr_resolve_binary_all_active(g,cl,NULL,mask);
  if ((kinds&4) && !(g->derived_overflow_timeout) && (g->use_equality) && !(g->rewrite_only_strat) &&
      !(g->endgame_mode) &&
      (!(g->prohibit_nested_para) || wr_get_cl_history_tag(g,cl)!=WR_HISTORY_TAG_PARA)) {
    wr_paramodulate_from_all_active(g,cl,NULL,mask);
    if (!(g->derived_overflow_timeout)) wr_paramodulate_into_all_active(g,cl,NULL,mask);
  }
  (g->sel_counting)=0;
  (g->derived_overflow_timeout)=savedtimeout;
  (g->print_litterm_selection)=savedsel; (g->print_active_cl)=savedact;
  (g->stat_sel_fi_literals)++;
  return (g->sel_count);
}

/* called by the result functions while counting */

void wr_sel_count_hit(glb* g) {
  (g->sel_count)++;
  (g->stat_sel_fi_candidates)++;
  if ((g->sel_count_limit)>=0 && (g->sel_count)>(g->sel_count_limit)) (g->derived_overflow_timeout)=1;
}

static void wr_sel_vars(glb* g, gint t, gint* vs, int* n, int max) {
  gptr rec;
  int i,end,k;
  if (isvar(t)) {
    for(k=0;k<*n;k++) if (vs[k]==t) return;
    if (*n<max) vs[(*n)++]=t;
    return;
  }
  if (!isdatarec(t)) return;
  rec=rotp(g,t);
  end=wr_term_unify_endpos(g,rec);
  for(i=wr_term_unify_startpos(g);i<end;i++) wr_sel_vars(g,rec[i],vs,n,max);
}

/* the tie order of fewest_inferences after the count, as in the reference:
   not a positive equality, fewer variables at the top level, fewer
   distinct variables; 1 if literal i comes before literal j */

static int wr_fewest_tie_better(glb* g, gptr cl, int i, int j) {
  gint a=wg_get_rule_clause_atom(g->db,cl,i), b=wg_get_rule_clause_atom(g->db,cl,j);
  gint sides[2], vs[64];
  int pa,pb,ta=0,tb=0,dva=0,dvb=0,k,end;
  gptr rec;
  pa=(!wr_sel_neg(g,cl,i) && wr_sel_eq_sides(g,a,sides));
  pb=(!wr_sel_neg(g,cl,j) && wr_sel_eq_sides(g,b,sides));
  if (pa!=pb) return pa<pb;
  rec=rotp(g,a); end=wr_term_unify_endpos(g,rec);
  for(k=RECORD_HEADER_GINTS+g->unify_funarg1pos;k<end;k++) ta+=!!isvar(rec[k]);
  rec=rotp(g,b); end=wr_term_unify_endpos(g,rec);
  for(k=RECORD_HEADER_GINTS+g->unify_funarg1pos;k<end;k++) tb+=!!isvar(rec[k]);
  if (ta!=tb) return ta<tb;
  wr_sel_vars(g,a,vs,&dva,64);
  dvb=0;
  wr_sel_vars(g,b,vs+dva,&dvb,64-dva);
  return dva<dvb;
}

#ifdef GKC_SEL_CHECK
/* the check build: the resolution candidates of the literal i by a walk over
   every bucket of the active atoms of the opposite sign, with the partner
   tests of wr_resolve_binary_all_active; compared with the count of the
   loop, which reads only the buckets of the prefix hashes of the atom. An
   atom is filed in a bucket per prefix length, so the walk collects the
   pairs (clause, atom), sorts them and unifies each distinct pair once. */
static int wr_sel_pair_cmp(const void* a, const void* b) {
  const gint* x=(const gint*)a; const gint* y=(const gint*)b;
  if (x[0]!=y[0]) return x[0]<y[0] ? -1 : 1;
  if (x[1]!=y[1]) return x[1]<y[1] ? -1 : 1;
  return 0;
}
static long wr_fewest_res_exhaustive(glb* g, gptr cl, int len, int i) {
  void* db=g->db;
  gint xatom=wg_get_rule_clause_atom(db,cl,i), yatom, node, ycl;
  vec hashvec=rotp(g,wr_sel_neg(g,cl,i) ? g->hash_pos_atoms : g->hash_neg_atoms);
  gptr yclp;
  gint* pairs=NULL;
  long n=0, np=0, cap=0, k2;
  int k, nonanslen=wr_count_cl_nonans_atoms(g,cl), upon=((g->up_index)!=NULL);
  UNUSED(len);
  for(k=1;k<VEC_LEN(hashvec);k++) {
    if (!hashvec[k]) continue;
    for(node=wr_clterm_hashlist_start(g,hashvec,k); node; node=wr_clterm_hashlist_next(g,hashvec,node)) {
      yatom=(otp(db,node))[CLTERM_HASHNODE_TERM_POS];
      ycl=(otp(db,node))[CLTERM_HASHNODE_CL_POS];
      if (np>=cap) {
        gint* q=realloc(pairs,sizeof(gint)*2*(cap ? cap*2 : 64));
        if (!q) { free(pairs); return -1; }
        pairs=q; cap=(cap ? cap*2 : 64);
      }
      pairs[2*np]=ycl; pairs[2*np+1]=yatom; np++;
    }
  }
  if (np) qsort(pairs,np,2*sizeof(gint),wr_sel_pair_cmp);
  for(k2=0;k2<np;k2++) {
    if (k2>0 && pairs[2*k2]==pairs[2*k2-2] && pairs[2*k2+1]==pairs[2*k2-1]) continue;
    yclp=otp(db,pairs[2*k2]); yatom=pairs[2*k2+1];
    if (upon && wr_up_unusable(g,yclp)) continue;
    if (WR_BD_DEAD(g,yclp)) continue; // removed by back_demod
    if ((g->back_subsume) && wr_get_cl_backsubsumed(g,yclp)) continue;
    if ((g->res_arglen_limit) && wg_rec_is_rule_clause(db,yclp) &&
        wr_count_cl_nonans_atoms(g,yclp)>(g->res_arglen_limit)) continue;
    if ((g->res_shortarglen_limit) && nonanslen>(g->res_shortarglen_limit) &&
        wr_count_cl_nonans_atoms(g,yclp)>(g->res_shortarglen_limit)) continue;
    if (wr_unify_term(g,xatom,yatom,1)) n++;
    wr_clear_varstack(g,g->varstack);
  }
  free(pairs);
  return n;
}
#endif

/* fewest_inferences: the ordinary literal with the fewest generating
   inferences at activation, of either sign; ties as wr_fewest_tie_better,
   then the first in the clause. Every literal is counted, also a variant of
   another literal: the count depends on the rest of the clause (a variable
   side of an equation that occurs in another literal is not used). Every
   count stops above the best count so far, so a tie is still counted in
   full. */

static int wr_fewest_literal(glb* g, gptr cl, int len) {
  int i,best=-1,n=0;
  long c,bestc=-1;
  gint atom;
#ifdef GKC_SEL_TIMING
  struct timespec t0,t1;
  clock_gettime(CLOCK_MONOTONIC,&t0);
#endif
  for(i=0;i<len;i++) if (wr_sel_ordinary(g,wg_get_rule_clause_atom(g->db,cl,i))) { n++; best=i; }
  if (n<=1) return best;
  best=-1;
  (g->stat_sel_fi_choices)++;
  for(i=0;i<len;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (!wr_sel_ordinary(g,atom)) continue;
    c=wr_fewest_count(g,cl,len,i,bestc,7);
    if (g->print_litterm_selection) wr_printf("\nfewest count nr %d: %ld%s",i,c,(bestc>=0 && c>bestc) ? " (stopped)" : "");
    if (bestc>=0 && c>bestc) { (g->stat_sel_fi_cutoffs)++; continue; }
    if (best<0 || c<bestc || wr_fewest_tie_better(g,cl,i,best)) { best=i; bestc=c; }
  }
#ifdef GKC_SEL_CHECK
  {
    /* the full counts without the stop, the choice made from them, the
       resolution part against the walk over every bucket, and no binding
       left on the variable stack */
    int fb=-1;
    long fc=-1;
    for(i=0;i<len;i++) {
      atom=wg_get_rule_clause_atom(g->db,cl,i);
      if (!wr_sel_ordinary(g,atom)) continue;
      c=wr_fewest_count(g,cl,len,i,-1,7);
      if (fb<0 || c<fc || (c==fc && wr_fewest_tie_better(g,cl,i,fb))) { fb=i; fc=c; }
      {
        long lr=wr_fewest_count(g,cl,len,i,-1,1), er=wr_fewest_res_exhaustive(g,cl,len,i);
        if (lr!=er) {
          (g->stat_sel_check_mismatch)++;
          wr_printf("\nSEL_CHECK resolution: literal %d loop %ld walk %ld in ",i,lr,er);
          wr_print_clause(g,cl);
        }
      }
      if ((g->varstack)[1]!=2) {
        (g->stat_sel_check_mismatch)++;
        wr_printf("\nSEL_CHECK bindings left: %ld",(long)((g->varstack)[1]));
      }
    }
    if (fc!=bestc || fb!=best) {
      (g->stat_sel_check_mismatch)++;
      wr_printf("\nSEL_CHECK choice: stopped count %ld literal %d, full count %ld literal %d",bestc,best,fc,fb);
    }
  }
#endif
#ifdef GKC_SEL_TIMING
  clock_gettime(CLOCK_MONOTONIC,&t1);
  (g->stat_sel_fi_usec)+=(long)((t1.tv_sec-t0.tv_sec)*1000000L+(t1.tv_nsec-t0.tv_nsec)/1000);
#endif
  return best;
}

static int wr_select_ordered_literals(glb* g, gptr cl, int len) {
  int i,neg=-1,has_worst=0,use_neg=0;
  gint atom,meta;
  wr_literal_quality best={0,0},worst={0,0},q;
  gptr mask=wr_vec_store(g,g->tmp_resolvability_vec,len,0);
  if (!mask) return 0;
  g->tmp_resolvability_vec=mask;
  {
    int nord=0;
    for(i=0;i<len && nord<2;i++) nord+=wr_sel_ordinary(g,wg_get_rule_clause_atom(g->db,cl,i));
    if (nord>=2) (g->stat_sel_choices)++;
  }
  if (g->literal_selection==WR_SEL_SINGLE_BEST || g->literal_selection==WR_SEL_FEWEST) {
    int one=(g->literal_selection==WR_SEL_SINGLE_BEST ? wr_single_best_literal(g,cl,len) : wr_fewest_literal(g,cl,len));
    mask=g->tmp_resolvability_vec;
    for(i=0;i<len;i++) {
      atom=wg_get_rule_clause_atom(g->db,cl,i);
      if (wr_answer_lit(g,atom)) mask[i+1]=0;
      else if (wr_specialcomp_lit(g,atom)) mask[i+1]=1;
      else mask[i+1]=(i==one);
    }
    return 1;
  }
  if (g->literal_selection==WR_SEL_UNIQUE_MAX) {
    for(i=0;i<len;i++) {
      atom=wg_get_rule_clause_atom(g->db,cl,i);
      if (wr_answer_lit(g,atom)) mask[i+1]=0;
      else if (wr_specialcomp_lit(g,atom)) mask[i+1]=1;
      else mask[i+1]=wr_literal_maximal(g,cl,i,len,NULL);
    }
    wr_unique_max_or_complex(g,cl,len,mask);
    return 1;
  }
  if (g->literal_selection!=WR_SEL_MAXIMAL &&
      !(g->literal_selection==WR_SEL_COMPLEX_HORN && wr_unique_maximal_head(g,cl,len))) {
    for(i=0;i<len;i++) {
      atom=wg_get_rule_clause_atom(g->db,cl,i);
      meta=wg_get_rule_clause_atom_meta(g->db,cl,i);
      if (!wg_atom_meta_is_neg(g->db,meta) || wr_answer_lit(g,atom) || wr_specialcomp_lit(g,atom)) continue;
      q=wr_selection_quality(g,cl,len,atom,meta);
      if (neg<0 || wr_quality_better(q,best)) { neg=i; best=q; }
      if (g->literal_selection==WR_SEL_FIRST_NEG) break;
    }
  }
  use_neg=(neg>=0 && g->literal_selection!=WR_SEL_BEST_NEGATIVE);
  for(i=0;i<len;i++) {
    atom=wg_get_rule_clause_atom(g->db,cl,i);
    if (wr_answer_lit(g,atom)) mask[i+1]=0;
    else if (wr_specialcomp_lit(g,atom)) mask[i+1]=1;
    else if (use_neg) mask[i+1]=(i==neg);
    else {
      mask[i+1]=wr_literal_maximal(g,cl,i,len,NULL);
      if (neg>=0 && mask[i+1]) {
        meta=wg_get_rule_clause_atom_meta(g->db,cl,i);
        q=wr_selection_quality(g,cl,len,atom,meta);
        if (!has_worst || wr_quality_better(worst,q)) worst=q;
        has_worst=1;
      }
    }
  }
  /* Prefer the best negative when its quality equals that of the worst maximal literal. */
  if (neg>=0 && !use_neg && has_worst && !wr_quality_better(worst,best)) {
    for(i=0;i<len;i++) mask[i+1]=(i==neg || wr_specialcomp_lit(g,wg_get_rule_clause_atom(g->db,cl,i)));
  }
  return 1;
}

/* KBO with the results of wr_order_eqterms: 1 a greater, 2 b greater, 3 neither (also equal) */

static int wr_order_eqterms_kbo(glb* g, gint a, gint b, gptr vb) {
  int c=wr_kbo_cmp(g,a,b,vb);
  return (c==0 ? 3 : c);
}

static int wr_order_eqterms_lpo(glb* g, gint a, gint b, gptr vb) {
  int c=wr_lpo_cmp(g,a,b,vb);
  return (c==0 ? 3 : c);
}

static int wr_order_eqterms_const_weight(glb* g, gint a) {
  // the weights of the key kbo_weights (KBO only; weight_lex keeps 10)
  if ((g->kbo_symtab) && (g->term_ordering)==TERM_ORDER_KBO) return (int)wr_kbo_sym_weight(g,a);
#ifdef KB_WEIGHTS_ORDER
  void* db=g->db;
  gint dtypex=wg_get_encoded_type(db,a);
  if (dtypex==WG_URITYPE) {    
    
    gint ucountx=wg_decode_uri_count(db,a);
    gint ucountposx=ucountx >> URI_COUNT_POSCOUNT_SHIFT;
    if (ucountposx>30000) ucountposx=30000;
    gint ucountnegx=ucountx & URI_COUNT_NEGCOUNT_MASK;
    if (ucountnegx>10000) ucountnegx=10000;
    gint ucountallx=ucountposx+ucountnegx; 
    /*
    printf("\nx uri weight for %s ucountallx %ld id %ld: ",
      wg_decode_unistr(db,a,WG_URITYPE),
      ucountallx,
      wg_decode_uri_id(db,a));
    */  
#ifdef KB_WEIGHTS_ORDER_REVERSE    
    ucountallx=(1000000-ucountallx);
    if (ucountallx<=0) ucountallx=30;
    return ucountallx+20;   
#else
    if (ucountallx<=0) ucountallx=30;
    return ucountallx+20;   
#endif    
  } else {
    return 10;
  }  
#else
  return 10;
#endif  
}


void wr_clear_countedvarlist(glb* g, cvec varlist) {
  UNUSED(g);
  varlist[1]=4;
  varlist[2]=-1;
  varlist[3]=0;
}

/*

  varlist[0]: size of cvec
  varlist[1]: ptr to next free, initially 4, increased by 2
  varlist[2]: max var stored, initially -1
  varlist[3]: 1 when a variable could not be stored (the list was full), set by
              wr_record_varocc; 0 after wr_clear_countedvarlist
  varlist[4]: first var stored
  varlist[5]: count of first var stored (initially 1)
  ...

*/

void wr_record_varocc(glb* g, gint x, cvec varlist) {
  int i, nxt;  

  UNUSED(g);
  if (x<=varlist[2]) {
    // possibly already added
    for(i=4; i<varlist[1]; i=i+2) {
      if (varlist[i]==x) {
        (varlist[i+1])++; // increase count
        return;
      }  
    }
  }  
  // here var was not found
  nxt=varlist[1];
  if ((nxt+1)>=varlist[0]) {
    // not enough space, do not store: the list is incomplete
    varlist[3]=1;
    return;
  }
  if (x>varlist[2]) varlist[2]=x; // update max var if needed 
  varlist[nxt]=x;   // store var itself
  varlist[nxt+1]=(gint)1; // store count: initially 1
  varlist[1]=nxt+2; // increase freeptr
}

void wr_show_countedvarlist(glb* g, cvec varlist) {
  int i;
  
  if (varlist==NULL) {
    wr_printf("\nvarlist is NULL\n");
    return;
  }
  wr_printf("varlist len %d min var ",(int)((varlist[1]-4)/2));
  if (varlist[2]>=0) wr_print_term(g,varlist[2]);
  else wr_printf(" none");
  wr_printf(" vars ");
  for(i=4; i<varlist[1]; i=i+2) {
    wr_print_term(g,(gint)(varlist[i]));
    wr_printf(": %d, ",(int)(varlist[i+1]));
  }
}

static int wr_order_eqterms_occurs_in(glb* g, gint x, gint y, gptr vb) { 
  void* db=g->db;
  gptr yptr;
  gint yi;
  int ylen,ilimit,i,rx=-1;
  gint tmp; // used by VARVAL_F
  // ground_join: y contains a variable of rank at least that of x
  if ((g->gj_ranks) && isvar(x)) rx=wr_gj_rank(g,x);
    
#ifdef DEBUG
  wr_printf("wr_order_eqterms_occurs_in called with x %ld ",x);
  wr_print_term(g,x);
  wr_printf(" and y %ld ",y);
  wr_print_term(g,y);
  wr_printf("\n");
#endif 
  yptr=decode_record(db,y);
  ylen=get_record_len(yptr);
  
  if (g->unify_maxuseterms) {
    if (((g->unify_maxuseterms)+(g->unify_firstuseterm))<ylen) 
      ylen=(g->unify_firstuseterm)+(g->unify_maxuseterms);
  }    
  ilimit=RECORD_HEADER_GINTS+ylen;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<ilimit; i++) {     
    yi=*(yptr+i);
    if (isvar(yi) && vb!=NULL) yi=VARVAL_F(yi,vb);    
    if (x==yi) return 1;
    if (rx>=0 && isvar(yi) && wr_gj_rank(g,yi)>=rx) return 1;
    if (isdatarec(yi)) {
      if (wr_order_eqterms_occurs_in(g,x,yi,vb)) return 1;
    }
  }      
  // passed vector ok, not finding x inside  
  return 0;    
}  


static int wr_order_eqterms_weight_vars(glb* g, gint x, gptr vars, gptr vb) {
  void* db;
  gptr xptr;
  int i, start, end;  
  int w;
  gint tmp; // used by VARVAL_F

#ifdef DEBUG
  wr_printf("wr_order_eqterms_weight_vars called with x %ld ",x);
  wr_print_term(g,x);
  wr_printf("\n");
#endif     

  if (isvar(x) && vb!=NULL) x=VARVAL_F(x,vb);
  if (!isdatarec(x)) {
    // now we have a simple value     
    if (isvar(x)) {
      // store var and return 0 as weight
      wr_record_varocc(g,x,vars);
      return EQ_ORDER_VAR_WEIGHT; 
    } else {
      return wr_order_eqterms_const_weight(g,x);   
    }  
  }   
  // now we have a datarec
  db=g->db;
  xptr=decode_record(db,x);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,xptr);
  w=0;    
  for(i=start;i<end;i++) {
    //----    
    /*
    // eqtermweightarity1 eqtermweightarity2    
    if ((end-start)<6) {
      w=w+((6-(end-start))*wr_order_eqterms_weight_vars(g,xptr[i],vars,vb));    
    }  
    //----
    */
    //normal:
    w=w+wr_order_eqterms_weight_vars(g,xptr[i],vars,vb);      
  }   
  return w;
} 

/*

  return 1 iff xlist is a counted subset of ylist.
  else return 0

*/

int wr_countedvarlist_is_subset(glb* g, cvec xlist, cvec ylist) {
  int i, j, var, found;  

  UNUSED(g);

#ifdef EQORDER_DEBUG  
  printf("\nxlist\n");
  if (xlist) {
    for(i=0; i<xlist[1]; i=i+1) {
      printf("xlist i %d: %ld\n",i,xlist[i]);
    }
  }
  printf("\nylist\n");
  if (ylist) {
    for(i=0; i<ylist[1]; i=i+1) {
      printf("ylist i %d: %ld\n",i,ylist[i]);
    }
  }
#endif
  // NULL cases are for atom knuth bendix: for para cases no NULLs here
  if (xlist==NULL) return 1; // no xlist
  if (ylist==NULL) { // no ylist
    if (xlist[1]==4) return 1; // xlist also empty, xlist is sublist
    else return 0; // xlist not empty, xlist cannot be sublist
  }  
  // if xlist empty, then xlist is a sublist:
  if (xlist[1]==4) return 1;
  // else if only ylist is empty, then xlist cannot be a sublist
  if (ylist[1]==4) return 0;
  // here both xlist and ylist are nonempty

  // longer cannot be a subset of shorter:
  if (xlist[1]>ylist[1]) return 0;
  // max of shorter list cannot be bigger than max of longer list
  if (xlist[2]>ylist[2]) return 0;
  // outer loop over shorter, i.e. xlist
  for(i=4; i<xlist[1]; i=i+2) {
    var=xlist[i];
    found=0;
    // inner loop over longer. i.e. ylist
    for(j=4; j<ylist[1]; j=j+2) {
      if (var==ylist[j]) {
        // var found
#ifdef SUBLISTS_FIXED
        // this is correct, fixed in june
        if (xlist[i+1]>ylist[j+1]) return 0; // too many occs in xlist
#else 
        // this is old and incorrect
        if (xlist[i+1]>ylist[i+1]) return 0; // too many occs in xlist
#endif        
        
        else {
          found=1;
          break;
        }
      }
    }
    if (!found) return 0;
  }
  return 1;
}

/* 

  returns:
    0 if terms are lex-equal
    1 if x is smaller than y
    2 if y is smaller than x
    3 if terms are not lex-comparable

*/


/* the lexicographic part of wr_order_eqterms on its own: 1 if x is smaller
   than y, 2 if y is smaller than x, 0 if equal (see wr_order_eqterms) */
int wr_order_eqterms_lex(glb* g, gint x, gint y, gptr vb) {
  return wr_order_eqterms_lex_order(g,x,y,vb);
}

static int wr_order_eqterms_lex_order(glb* g, gint x, gint y, gptr vb) {
  void* db;
  gptr xptr,yptr;
  //int i, start, end;  
  //int w;
  gint encx,ency,tmp; // used by VARVAL_F
  int xlen,ylen,uselen,ilimit,i;

#ifdef EQORDER_DEBUG
  wr_printf("wr_order_eqterms_lex_order called with x %ld and y %ld: ",x,y);
  wr_print_term(g,x);
  wr_printf("\n");
  wr_print_term(g,y);
  wr_printf("\n");
#endif     

  if (x==y) return 0; // equal
  if (vb!=NULL) {
    if (isvar(x)) x=VARVAL_F(x,vb);
    if (isvar(y)) y=VARVAL_F(y,vb);
    if (x==y) return 0; // equal
  } 
  if (isvar(x) || isvar(y)) return 3; // not comparable
  // here none can be a var   
  if (!isdatarec(x)) {
    // now x has a have a simple value     
    if (!isdatarec(y)) {
      if (wr_order_eqterms_const_lex_smaller(g,x,y)) return 1;
      else return 2;      
    } else {
      // consider function terms as lex bigger than constants
      return 1; 
    }
  } else if (!isdatarec(y)) {
    // x is a function term and y is a constant
    return 2;
  }
  // x and y are both complex terms     
  db=g->db;
  xptr=decode_record(db,x);
  yptr=decode_record(db,y);
  xlen=get_record_len(xptr);
  ylen=get_record_len(yptr);
  // let smaller-arity funs be lex-smaller 
  // normal in May 2020  
#ifdef NORMAL_CONSTANT_ORDER  
  /*
  //lexarglenonepref
  // wr_print_term(g,x);
  // wr_printf("\n");
  // wr_print_term(g,y);
  // wr_printf("\n");
  // printf("\nxlen %d ylen %d\n",xlen,ylen);
  if (xlen==3 && ylen>3) return 2;
  if (ylen==3 && xlen>3) return 1;
  */
  if (xlen<ylen) return 1;
  else if (ylen<xlen) return 2;   
#else  
  // TESTING 
  if (xlen>ylen) return 1;
  else if (ylen>xlen) return 2;  
#endif  

  // here the arities are same
  uselen=xlen;
  if (g->unify_maxuseterms) {
    if (((g->unify_maxuseterms)+(g->unify_firstuseterm))<uselen) 
      uselen=(g->unify_firstuseterm)+(g->unify_maxuseterms);
  }    
  ilimit=RECORD_HEADER_GINTS+uselen;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<ilimit; i++) {
    encx=*(xptr+i);
    ency=*(yptr+i);    
    if (encx==ency) continue;
    tmp=wr_order_eqterms_lex_order(g,encx,ency,vb);
    if (tmp==0) continue;
    else return tmp;   
  }      
  return 0;        
}        

/* 

  returns:
    0 if terms are lex-equal
    1 if x is smaller than y
    2 if y is smaller than x
    3 if terms are not lex-comparable

*/
/*

static int wr_order_eqterms_lex_order2(glb* g, gint x, gint y, gptr vb) {
  void* db;
  gptr xptr,yptr;
  //int i, start, end;  
  //int w;
  gint encx,ency,tmp; // used by VARVAL_F
  int xlen,ylen,uselen,ilimit,i;

#ifdef EQORDER_DEBUG
  wr_printf("wr_order_eqterms_lex_order2 called with x %ld and y %ld: ",x,y);
  wr_print_term(g,x);
  wr_printf("\n");
  wr_print_term(g,y);
  wr_printf("\n");
#endif     

  if (x==y) return 0; // equal
  if (vb!=NULL) {
    if (isvar(x)) x=VARVAL_F(x,vb);
    if (isvar(y)) y=VARVAL_F(y,vb);
    if (x==y) return 0; // equal
  } 
  if (isvar(x) || isvar(y)) return 3; // not comparable
  // here none can be a var   
  if (!isdatarec(x)) {
    // now x has a have a simple value     
    if (!isdatarec(y)) {
      if (wr_order_eqterms_const_lex_smaller(g,x,y)) return 1;
      else return 2;      
    } else {
      // consider function terms as lex bigger than constants
      return 1; 
    }
  } else if (!isdatarec(y)) {
    // x is a function term and y is a constant
    return 2;
  }
  // x and y are both complex terms     
  db=g->db;
  xptr=decode_record(db,x);
  yptr=decode_record(db,y);
  xlen=get_record_len(xptr);
  ylen=get_record_len(yptr);
  // let smaller-arity funs be lex-smaller 
  // normal in May 2020
#ifdef NORMAL_CONSTANT_ORDER  
  if (xlen<ylen) return 1;
  else if (ylen<xlen) return 2;   
#else  
  // TESTING 
  if (xlen>ylen) return 1;
  else if (ylen>xlen) return 2;  
#endif  

  // here the arities are same
  uselen=xlen;
  if (g->unify_maxuseterms) {
    if (((g->unify_maxuseterms)+(g->unify_firstuseterm))<uselen) 
      uselen=(g->unify_firstuseterm)+(g->unify_maxuseterms);
  }    
  ilimit=RECORD_HEADER_GINTS+uselen;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<ilimit; i++) {
    encx=*(xptr+i);
    ency=*(yptr+i);    
    if (encx==ency) continue;
    tmp=wr_order_eqterms_lex_order(g,encx,ency,vb);
    if (tmp==0) continue;
    else return tmp;   
  }      
  return 0;        
}        
*/

static int wr_order_eqterms_const_lex_smaller(glb* g, gint x, gint y) {
  //if (x<y) return 1;  // TESTING
  if (x>y) return 1; // Normal in may 2020
  else return 0; 
}



/* ============== the self test of the term ordering ==============

   Strategy key order_selftest 1 (Test/ordering/). The input clauses are
   ord(A,B,R): wr_order_eqterms(A,B) must give R (1: A greater, 2: B greater,
   3: neither); term(T): a further term for the property tests; ctx(C,H): a
   context, the term C with the hole H (a variable of C). The terms of the
   property tests are every argument of ord and term and all their subterms.
   Printed: the cases and their wrong results; then per property the
   instances tested and the failures, with the first failures named. */

#define OT_MAXT 400
static gint ot_t[OT_MAXT];
static int ot_n=0;
static long ot_fail_shown=0;

static void ot_add(glb* g, gint t) {
  int i, start, end;
  gptr tp;
  for(i=0;i<ot_n;i++) if (ot_t[i]==t || wr_equal_term(g,ot_t[i],t,1)) break;
  if (i==ot_n && ot_n<OT_MAXT) ot_t[ot_n++]=t;
  if (!isdatarec(t)) return;
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start+1;i<end;i++) ot_add(g,tp[i]); // the arguments (the symbol is field start)
}

static void ot_show(glb* g, char* what, gint a, gint b, int r, int r2) {
  if (ot_fail_shown>=30) return;
  ot_fail_shown++;
  wr_printf("ORD_FAIL %s: ",what); wr_print_term(g,a); wr_printf(" vs "); wr_print_term(g,b);
  wr_printf(" gives %d (%d)\n",r,r2);
}

static int ot_ground(glb* g, gint t) {
  int i, start, end; gptr tp;
  if (isvar(t)) return 0;
  if (!isdatarec(t)) return 1;
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start;i<end;i++) if (!ot_ground(g,tp[i])) return 0;
  return 1;
}

/* the term t with every occurrence of the variable v replaced by s, built in the database */
static gint ot_replace(glb* g, gint t, gint v, gint s) {
  int i, start, end, len, changed=0; gptr tp, np; gint nf[64];
  if (t==v) return s;
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  if (end-start>64) return t;
  for(i=start;i<end;i++) { nf[i-start]=ot_replace(g,tp[i],v,s); if (nf[i-start]!=tp[i]) changed=1; }
  if (!changed) return t;
  len=get_record_len(tp);
  np=wr_create_raw_record(g,len,tp[RECORD_META_POS],NULL);
  if (!np) return t;
  for(i=RECORD_HEADER_GINTS;i<RECORD_HEADER_GINTS+len;i++) np[i]=tp[i];
  for(i=start;i<end;i++) np[i]=nf[i-start];
  return encode_record(g->db,np);
}

static void ot_vars(glb* g, gint t, gint* vs, int* n, int max) {
  int i, k, start, end; gptr tp;
  if (isvar(t)) { for(k=0;k<*n;k++) if (vs[k]==t) return; if (*n<max) vs[(*n)++]=t; return; }
  if (!isdatarec(t)) return;
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start;i<end;i++) ot_vars(g,tp[i],vs,n,max);
}

static int ot_proper_subterm(glb* g, gint s, gint t) {
  int i, start, end; gptr tp;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start+1;i<end;i++) if (tp[i]==s || wr_equal_term(g,tp[i],s,1) || ot_proper_subterm(g,s,tp[i])) return 1;
  return 0;
}

/* the reference of the self test under KBO: the definition written directly,
   with its own walks and an unbounded count of the variables. The weights
   and the precedence come from the same two functions as in wr_kbo_cmp. */

static gint okr_deref(glb* g, gint t, gptr vb) {
  gint tmp;
  if (isvar(t) && vb!=NULL) t=VARVAL_F(t,vb);
  return t;
}

static long okr_weight(glb* g, gint t, gptr vb) {
  gptr tp; int i, start, end; long w=0;
  t=okr_deref(g,t,vb);
  if (isvar(t)) return EQ_ORDER_VAR_WEIGHT;
  if (!isdatarec(t)) return wr_order_eqterms_const_weight(g,t);
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start;i<end;i++) w+=okr_weight(g,tp[i],vb); // the symbol and the arguments
  return w;
}

static long okr_count(glb* g, gint v, gint t, gptr vb) {
  gptr tp; int i, start, end; long n=0;
  t=okr_deref(g,t,vb);
  if (t==v) return 1;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start;i<end;i++) n+=okr_count(g,v,tp[i],vb);
  return n;
}

/* every variable of t occurs in s at least as often */
static int okr_varcond(glb* g, gint s, gint t, gint whole, gptr vb) {
  gptr tp; int i, start, end;
  t=okr_deref(g,t,vb);
  if (isvar(t)) return okr_count(g,t,s,vb)>=okr_count(g,t,whole,vb);
  if (!isdatarec(t)) return 1;
  tp=decode_record(g->db,t);
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,tp);
  for(i=start;i<end;i++) if (!okr_varcond(g,s,tp[i],whole,vb)) return 0;
  return 1;
}

static int okr_equal(glb* g, gint s, gint t, gptr vb) {
  gptr sp, tp; int i, start, end;
  s=okr_deref(g,s,vb); t=okr_deref(g,t,vb);
  if (s==t) return 1;
  if (!isdatarec(s) || !isdatarec(t)) return 0;
  sp=decode_record(g->db,s); tp=decode_record(g->db,t);
  if (get_record_len(sp)!=get_record_len(tp)) return 0;
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,sp);
  for(i=start;i<end;i++) if (!okr_equal(g,sp[i],tp[i],vb)) return 0;
  return 1;
}

/* s >kbo t */
static int okr_gt(glb* g, gint s, gint t, gptr vb) {
  gptr sp, tp; int i, start, end, c; long ws, wt; gint shead, thead; int slen, tlen;
  s=okr_deref(g,s,vb); t=okr_deref(g,t,vb);
  if (isvar(s)) return 0;
  if (isvar(t)) return okr_count(g,t,s,vb)>0 && !okr_equal(g,s,t,vb);
  if (!okr_varcond(g,s,t,t,vb)) return 0;
  ws=okr_weight(g,s,vb); wt=okr_weight(g,t,vb);
  if (ws>wt) return 1;
  if (ws<wt) return 0;
  sp=(isdatarec(s) ? decode_record(g->db,s) : NULL); tp=(isdatarec(t) ? decode_record(g->db,t) : NULL);
  shead=(sp ? sp[RECORD_HEADER_GINTS+(g->unify_funpos)] : s); slen=(sp ? get_record_len(sp) : 0);
  thead=(tp ? tp[RECORD_HEADER_GINTS+(g->unify_funpos)] : t); tlen=(tp ? get_record_len(tp) : 0);
  c=wr_order_prec_cmp(g,shead,slen,thead,tlen);
  if (c==1) return 1;
  if (c==2) return 0;
  if (!sp) return 0; // the same constant
  start=wr_term_unify_startpos(g); end=wr_term_unify_endpos(g,sp);
  for(i=start;i<end;i++) {
    if (i==RECORD_HEADER_GINTS+(g->unify_funpos)) continue;
    if (okr_equal(g,sp[i],tp[i],vb)) continue;
    return okr_gt(g,sp[i],tp[i],vb);
  }
  return 0;
}

static int okr_cmp(glb* g, gint s, gint t, gptr vb) {
  if (okr_gt(g,s,t,vb)) return 1;
  if (okr_gt(g,t,s,vb)) return 2;
  return 3;
}

/* the reference of the self test under LPO: the textbook definition, with its
   own walks (exponential, for the small terms of the tests only). s > t when
   s is not a variable and: t is a variable of s; or an argument of s is t or
   greater than t; or the head of s is greater and s is greater than every
   argument of t; or the heads are equal, s is greater than every argument of
   t, and the first different argument of s is greater. The precedence is
   wr_order_prec_cmp, as in wr_lpo_cmp. */
static int olr_gt(glb* g, gint s, gint t, gptr vb) {
  gptr sp, tp; int i, start, sendp, tend, slen, tlen, c; gint sh, th;
  s=okr_deref(g,s,vb); t=okr_deref(g,t,vb);
  if (isvar(s)) return 0;
  if (isvar(t)) return okr_count(g,t,s,vb)>0;
  sp=(isdatarec(s) ? decode_record(g->db,s) : NULL); tp=(isdatarec(t) ? decode_record(g->db,t) : NULL);
  start=wr_term_unify_startpos(g);
  sendp=(sp ? wr_term_unify_endpos(g,sp) : 0); tend=(tp ? wr_term_unify_endpos(g,tp) : 0);
  if (sp) for(i=start+1;i<sendp;i++) if (okr_equal(g,sp[i],t,vb) || olr_gt(g,sp[i],t,vb)) return 1;
  sh=(sp ? sp[RECORD_HEADER_GINTS+(g->unify_funpos)] : s); slen=(sp ? get_record_len(sp) : 0);
  th=(tp ? tp[RECORD_HEADER_GINTS+(g->unify_funpos)] : t); tlen=(tp ? get_record_len(tp) : 0);
  c=wr_order_prec_cmp(g,sh,slen,th,tlen);
  if (c==2) return 0;
  if (tp) for(i=start+1;i<tend;i++) if (!olr_gt(g,s,tp[i],vb)) return 0;
  if (c==1) return 1;
  if (!sp) return 0; // the same constant
  for(i=start+1;i<sendp;i++) {
    if (okr_equal(g,sp[i],tp[i],vb)) continue;
    return olr_gt(g,sp[i],tp[i],vb);
  }
  return 0;
}

static int olr_cmp(glb* g, gint s, gint t, gptr vb) {
  if (olr_gt(g,s,t,vb)) return 1;
  if (olr_gt(g,t,s,vb)) return 2;
  return 3;
}

static const char* wr_kbo_prec_name(int p) {
  switch(p) {
  case KBO_PREC_INVFREQ: return "invfreq";
  case KBO_PREC_INVFREQCONSTMIN: return "invfreqconstmin";
  case KBO_PREC_ARITY: return "arity";
  case KBO_PREC_UNARY_FIRST: return "unary_first";
  case KBO_PREC_INVFREQCONJMAX: return "invfreqconjmax";
  case KBO_PREC_FREQ: return "freq";
  case KBO_PREC_OCCURRENCE: return "occurrence";
  }
  return "fields_gint";
}

void wr_order_selftest(glb* g) {
  void* db=g->db;
  gint cell, atom, a, b, r, sym;
  gcell* cellptr;
  gptr rec, ap;
  int i, j, k, cases=0, wrong=0, res, res2;
  gint ctxc[64], ctxh[64]; int nctx=0;
  long anti_n=0, anti_f=0, refl_n=0, refl_f=0, tr_n=0, tr_f=0, sub_n=0, sub_f=0, gt_n=0, gt_f=0;
  long st_n=0, st_f=0, ag_n=0, ag_f=0, mo_n=0, mo_f=0, kr_n=0, kr_f=0, krb_n=0, krb_f=0;
  int kbo=((g->term_ordering)==TERM_ORDER_KBO), lpo=((g->term_ordering)==TERM_ORDER_LPO);
  long lr_n=0, lr_f=0, lrb_n=0, lrb_f=0;
  static int ord[OT_MAXT][OT_MAXT];
  gint vs[64]; int nv=0, ng=0; gint gr[24];
  char* str;
  ot_n=0; ot_fail_shown=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    rec=offsettoptr(db,cellptr->car);
    if (wg_rec_is_rule_clause(db,rec)) {
      if (wg_count_clause_atoms(db,rec)!=1) continue;
      if (wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,rec,0))) continue;
      atom=wg_get_rule_clause_atom(db,rec,0);
    } else {
      atom=encode_record(db,rec);
    }
    if (!isdatarec(atom)) continue;
    ap=decode_record(db,atom);
    sym=ap[RECORD_HEADER_GINTS+(g->unify_funpos)];
    if (wg_get_encoded_type(db,sym)!=WG_URITYPE) continue;
    str=wg_decode_uri(db,sym);
    if (((((!strcmp(str,"ord") && !lpo) ||
           (!strcmp(str,"ordw") && (g->term_ordering)==TERM_ORDER_WEIGHT_LEX) ||
           (!strcmp(str,"ordk") && (g->term_ordering)==TERM_ORDER_KBO)) && !(g->kbo_symtab)) ||
         (!strcmp(str,"ordf") && (g->kbo_symtab) && (g->kbo_weights)==KBO_WEIGHTS_INVFREQRANK &&
          (g->kbo_precedence)==KBO_PREC_INVFREQ && kbo) ||
         (!strcmp(str,"ordl") && lpo)) &&
        get_record_len(ap)==(g->unify_funpos)+4) {
      a=ap[RECORD_HEADER_GINTS+(g->unify_funpos)+1];
      b=ap[RECORD_HEADER_GINTS+(g->unify_funpos)+2];
      r=ap[RECORD_HEADER_GINTS+(g->unify_funpos)+3];
      cases++;
      res=wr_order_eqterms(g,a,b,NULL);
      if (!issmallint(r) || res!=wg_decode_int(db,r)) {
        wrong++;
        wr_printf("ORD_WRONG: "); wr_print_term(g,a); wr_printf(" vs "); wr_print_term(g,b);
        wr_printf(" gives %d, expected ",res); wr_print_term(g,r); wr_printf("\n");
      }
      ot_add(g,a); ot_add(g,b);
    } else if ((!strcmp(str,"ord") || !strcmp(str,"ordw") || !strcmp(str,"ordk") || !strcmp(str,"ordf") || !strcmp(str,"ordl")) &&
               get_record_len(ap)==(g->unify_funpos)+4) {
      // a case of another ordering or another scheme of KBO: its terms only
      ot_add(g,ap[RECORD_HEADER_GINTS+(g->unify_funpos)+1]); ot_add(g,ap[RECORD_HEADER_GINTS+(g->unify_funpos)+2]);
    } else if (!strcmp(str,"ordnot3") && get_record_len(ap)==(g->unify_funpos)+3 && !(g->kbo_symtab) && !lpo) {
      // a pair decided by the order of two symbols (their gints): 1 or 2, not 3
      a=ap[RECORD_HEADER_GINTS+(g->unify_funpos)+1];
      b=ap[RECORD_HEADER_GINTS+(g->unify_funpos)+2];
      cases++;
      res=wr_order_eqterms(g,a,b,NULL);
      if (res==3) {
        wrong++;
        wr_printf("ORD_WRONG: "); wr_print_term(g,a); wr_printf(" vs "); wr_print_term(g,b);
        wr_printf(" gives 3, expected 1 or 2\n");
      }
      ot_add(g,a); ot_add(g,b);
    } else if (!strcmp(str,"term") && get_record_len(ap)==(g->unify_funpos)+2) {
      ot_add(g,ap[RECORD_HEADER_GINTS+(g->unify_funpos)+1]);
    } else if (!strcmp(str,"ctx") && get_record_len(ap)==(g->unify_funpos)+3 && nctx<64) {
      ctxc[nctx]=ap[RECORD_HEADER_GINTS+(g->unify_funpos)+1];
      ctxh[nctx]=ap[RECORD_HEADER_GINTS+(g->unify_funpos)+2];
      nctx++;
    }
  }
  // the table of all pairs
  for(i=0;i<ot_n;i++) for(j=0;j<ot_n;j++) ord[i][j]=wr_order_eqterms(g,ot_t[i],ot_t[j],NULL);
  // KBO: the production function against the reference on all pairs
  if (kbo) for(i=0;i<ot_n;i++) for(j=0;j<ot_n;j++) {
    kr_n++;
    res=okr_cmp(g,ot_t[i],ot_t[j],NULL);
    if (res!=ord[i][j]) { kr_f++; ot_show(g,"kbo reference",ot_t[i],ot_t[j],ord[i][j],res); }
  }
  // LPO: the production function against the textbook reference on all pairs
  if (lpo) for(i=0;i<ot_n;i++) for(j=0;j<ot_n;j++) {
    lr_n++;
    res=olr_cmp(g,ot_t[i],ot_t[j],NULL);
    if (res!=ord[i][j]) { lr_f++; ot_show(g,"lpo reference",ot_t[i],ot_t[j],ord[i][j],res); }
  }
  for(i=0;i<ot_n;i++) {
    refl_n++;
    if (ord[i][i]!=3) { refl_f++; ot_show(g,"reflexive",ot_t[i],ot_t[i],ord[i][i],3); }
    for(j=0;j<ot_n;j++) {
      if (i==j) continue;
      anti_n++;
      if ((ord[i][j]==1) != (ord[j][i]==2) || (ord[i][j]==3) != (ord[j][i]==3)) {
        anti_f++; ot_show(g,"antisymmetry",ot_t[i],ot_t[j],ord[i][j],ord[j][i]);
      }
      if (ot_ground(g,ot_t[i]) && ot_ground(g,ot_t[j])) {
        gt_n++;
        if (ord[i][j]==3) { gt_f++; ot_show(g,"ground total",ot_t[i],ot_t[j],3,0); }
      }
      if (ot_proper_subterm(g,ot_t[j],ot_t[i])) {
        sub_n++;
        if (ord[i][j]!=1) { sub_f++; ot_show(g,"subterm",ot_t[i],ot_t[j],ord[i][j],1); }
      }
      if (ord[i][j]!=1) continue;
      for(k=0;k<ot_n;k++) {
        if (ord[j][k]!=1) continue;
        tr_n++;
        if (ord[i][k]!=1) { tr_f++; ot_show(g,"transitivity",ot_t[i],ot_t[k],ord[i][k],1); }
      }
    }
  }
  // substitutions: one variable of the terms bound to one ground term of the terms
  for(i=0;i<ot_n;i++) ot_vars(g,ot_t[i],vs,&nv,64);
  for(i=0;i<ot_n && ng<8;i++) if (ot_ground(g,ot_t[i]) && isdatarec(ot_t[i])) gr[ng++]=ot_t[i];
  for(i=0;i<ot_n && ng<10;i++) if (!isdatarec(ot_t[i]) && !isvar(ot_t[i])) gr[ng++]=ot_t[i];
  // and terms with variables (a binding is skipped when its term has the variable itself)
  { int ngv=0; for(i=0;i<ot_n && ng<16 && ngv<5;i++) if (isdatarec(ot_t[i]) && !ot_ground(g,ot_t[i])) { gr[ng++]=ot_t[i]; ngv++; } }
  for(i=0;i<ot_n && ng<16;i++) if (isvar(ot_t[i])) { gr[ng++]=ot_t[i]; break; }
  for(k=0;k<nv;k++) {
    int q;
    for(q=0;q<ng;q++) {
      for(i=0;i<ot_n;i++) for(j=0;j<ot_n;j++) {
        gint ai, bj;
        gptr vc=((gptr)(g->varstack))+1;
        if (i==j || gr[q]==vs[k]) continue;
        { gint tv[64]; int ntv=0, z, occ=0; ot_vars(g,gr[q],tv,&ntv,64); for(z=0;z<ntv;z++) if (tv[z]==vs[k]) occ=1; if (occ) continue; }
        ai=ot_replace(g,ot_t[i],vs[k],gr[q]); bj=ot_replace(g,ot_t[j],vs[k],gr[q]);
        res2=wr_order_eqterms(g,ai,bj,NULL);
        // the same comparison under a binding of the variable
        SETVAR(vs[k],gr[q],g->varbanks,g->varstack,vc);
        res=wr_order_eqterms(g,ot_t[i],ot_t[j],g->varbanks);
        if (kbo) {
          krb_n++;
          res2=okr_cmp(g,ot_t[i],ot_t[j],g->varbanks);
          if (res2!=res) { krb_f++; ot_show(g,"kbo reference with a binding",ot_t[i],ot_t[j],res,res2); }
          res2=wr_order_eqterms(g,ai,bj,NULL);
        }
        if (lpo) {
          lrb_n++;
          res2=olr_cmp(g,ot_t[i],ot_t[j],g->varbanks);
          if (res2!=res) { lrb_f++; ot_show(g,"lpo reference with a binding",ot_t[i],ot_t[j],res,res2); }
          res2=wr_order_eqterms(g,ai,bj,NULL);
        }
        wr_clear_varstack(g,g->varstack);
        ag_n++;
        if (res!=res2) { ag_f++; ot_show(g,"binding against instance",ai,bj,res,res2); }
        if (ord[i][j]==1) {
          st_n++;
          if (res2!=1) { st_f++; ot_show(g,"stability",ai,bj,res2,1); }
        }
      }
    }
  }
  // monotony: a greater pair in each context
  for(k=0;k<nctx;k++) {
    for(i=0;i<ot_n;i++) for(j=0;j<ot_n;j++) {
      gint ci, cj;
      if (ord[i][j]!=1) continue;
      ci=ot_replace(g,ctxc[k],ctxh[k],ot_t[i]); cj=ot_replace(g,ctxc[k],ctxh[k],ot_t[j]);
      mo_n++;
      res=wr_order_eqterms(g,ci,cj,NULL);
      if (res!=1) { mo_f++; ot_show(g,"monotony",ci,cj,res,1); }
    }
  }
  // more distinct variables than the counted variable lists hold (NROF_VARSINBANK):
  // b has the variables 0..NROF_VARSINBANK (one more than a list holds), a has
  // 0..NROF_VARSINBANK-1 and two constants, so a is heavier but lacks a variable
  // of b: the right result is 3
  {
    int n=NROF_VARSINBANK, fp=(g->unify_funpos);
    gptr ra=wr_create_raw_record(g,fp+1+n+2,0,NULL), rb=wr_create_raw_record(g,fp+1+n+1,0,NULL);
    if (ra && rb && ot_n>0 && isdatarec(ot_t[0])) {
      gint symb=((gptr)decode_record(db,ot_t[0]))[RECORD_HEADER_GINTS+fp];
      for(i=RECORD_HEADER_GINTS;i<RECORD_HEADER_GINTS+fp;i++) { ra[i]=0; rb[i]=0; }
      ra[RECORD_HEADER_GINTS+fp]=symb; rb[RECORD_HEADER_GINTS+fp]=symb;
      for(i=0;i<n;i++) { ra[RECORD_HEADER_GINTS+fp+1+i]=encode_var(i); rb[RECORD_HEADER_GINTS+fp+1+i]=encode_var(i); }
      rb[RECORD_HEADER_GINTS+fp+1+n]=encode_var(n);
      ra[RECORD_HEADER_GINTS+fp+1+n]=encode_smallint(1); ra[RECORD_HEADER_GINTS+fp+2+n]=encode_smallint(1);
      res=wr_order_eqterms(g,encode_record(db,ra),encode_record(db,rb),NULL);
      cases++;
      if (res!=3) wrong++;
      wr_printf("ORD_MANYVARS a term with %d distinct variables against a heavier term without the last one: result %d (right: 3)%s\n",
                n+1,res,(res!=3 ? " WRONG" : ""));
    }
  }
  if (lpo && ot_n>0 && isdatarec(ot_t[0])) {
    // the caps of LPO: s=f(f(...f(a)...)) and t=f(f(...f(b)...)) of depth 3000 (past LPO_MAX_DEPTH),
    // and u=h(u1,u1), u1=h(u2,u2), ... of 40 levels against the same term with another leaf (past
    // LPO_MAX_STEPS on its shared subterms): each comparison ends and gives 3 (incomparable)
    int fp=(g->unify_funpos), d, ok=1;
    gint symb=((gptr)decode_record(db,ot_t[0]))[RECORD_HEADER_GINTS+fp];
    gint s1=encode_smallint(1), s2=encode_smallint(2), u1=encode_smallint(1), u2=encode_smallint(2);
    for(d=0;d<3000 && ok;d++) {
      gptr r1=wr_create_raw_record(g,fp+2,0,NULL), r2=wr_create_raw_record(g,fp+2,0,NULL);
      if (!r1 || !r2) { ok=0; break; }
      for(i=RECORD_HEADER_GINTS;i<RECORD_HEADER_GINTS+fp;i++) { r1[i]=0; r2[i]=0; }
      r1[RECORD_HEADER_GINTS+fp]=symb; r2[RECORD_HEADER_GINTS+fp]=symb;
      r1[RECORD_HEADER_GINTS+fp+1]=s1; r2[RECORD_HEADER_GINTS+fp+1]=s2;
      s1=encode_record(db,r1); s2=encode_record(db,r2);
    }
    for(d=0;d<40 && ok;d++) {
      gptr r1=wr_create_raw_record(g,fp+3,0,NULL), r2=wr_create_raw_record(g,fp+3,0,NULL);
      if (!r1 || !r2) { ok=0; break; }
      for(i=RECORD_HEADER_GINTS;i<RECORD_HEADER_GINTS+fp;i++) { r1[i]=0; r2[i]=0; }
      r1[RECORD_HEADER_GINTS+fp]=symb; r2[RECORD_HEADER_GINTS+fp]=symb;
      r1[RECORD_HEADER_GINTS+fp+1]=u1; r1[RECORD_HEADER_GINTS+fp+2]=u1;
      r2[RECORD_HEADER_GINTS+fp+1]=u2; r2[RECORD_HEADER_GINTS+fp+2]=u2;
      u1=encode_record(db,r1); u2=encode_record(db,r2);
    }
    if (ok) {
      int rd=wr_order_eqterms(g,s1,s2,NULL), rd2=wr_order_eqterms(g,s2,s1,NULL);
      int rs=wr_order_eqterms(g,u1,u2,NULL), rs2=wr_order_eqterms(g,u2,u1,NULL);
      cases+=2;
      if (rd!=3 || rd2!=3) wrong++;
      if (rs!=3 || rs2!=3) wrong++;
      wr_printf("ORD_LPO_CAP depth 3000: %d %d; shared 40 levels: %d %d (right: 3 3; 3 3)%s\n",
                rd,rd2,rs,rs2,((rd!=3 || rd2!=3 || rs!=3 || rs2!=3) ? " WRONG" : ""));
    }
  }
  // ground_join: the comparison under an order of the variables (g->gj_ranks).
  // For pairs of the terms with at most GJ_MAXVARS variables and sampled
  // strict orders: a pair greater without ranks stays greater; and when the
  // comparison says a>b, ground instances that agree with the order (the
  // variables bound to ground terms of the set, increasing with the rank)
  // give a>b in the plain ordering
  if (kbo || lpo) {
    long rk_pairs=0, rk_orders=0, rk_gt=0, rk_new=0, rk_inst=0, rk_f=0, rk_mono=0, rk_monof=0;
    gint pool[16], tv[64], ai, bj, tmpg;
    int np=0, ntv, o, q, z, perm[GJ_MAXVARS], idx[GJ_MAXVARS], pick[16];
    unsigned long seed=12345;
    gj_ranks_t rt;
#define OT_RAND() (seed=seed*6364136223846793005UL+1442695040888963407UL, (int)((seed>>33)&0x7fffffff))
    // the ground terms of the set, distinct, sorted from the smallest
    for(i=0;i<ot_n && np<16;i++) {
      if (!ot_ground(g,ot_t[i])) continue;
      for(z=0;z<np;z++) if (wr_equal_term(g,pool[z],ot_t[i],1)) break;
      if (z==np) pool[np++]=ot_t[i];
    }
    for(i=1;i<np;i++) for(z=i;z>0 && wr_order_eqterms(g,pool[z-1],pool[z],NULL)==1;z--) {
      tmpg=pool[z]; pool[z]=pool[z-1]; pool[z-1]=tmpg;
    }
    for(i=0;i<ot_n;i++) for(j=0;j<ot_n;j++) {
      if (i==j) continue;
      ntv=0;
      ot_vars(g,ot_t[i],tv,&ntv,64); ot_vars(g,ot_t[j],tv,&ntv,64);
      if (ntv==0 || ntv>GJ_MAXVARS) continue;
      rk_pairs++;
      for(o=0;o<3;o++) {
        // a strict order: a random permutation of the ranks
        for(z=0;z<ntv;z++) perm[z]=z;
        for(z=ntv-1;z>0;z--) { q=OT_RAND()%(z+1); k=perm[z]; perm[z]=perm[q]; perm[q]=k; }
        rt.n=ntv;
        for(z=0;z<ntv;z++) { rt.var[z]=tv[z]; rt.rank[z]=perm[z]; }
        (g->gj_ranks)=&rt;
        res=wr_order_eqterms(g,ot_t[i],ot_t[j],NULL);
        (g->gj_ranks)=NULL;
        rk_orders++;
        if (ord[i][j]==1) {
          rk_mono++;
          if (res!=1) { rk_monof++; ot_show(g,"greater without ranks, not under ranks",ot_t[i],ot_t[j],res,1); }
        }
        if (res!=1) continue;
        rk_gt++;
        if (ord[i][j]!=1) rk_new++;
        if (np<ntv) continue;
        for(q=0;q<3;q++) {
          // ntv increasing ground terms of the pool for the ranks 0..ntv-1
          for(z=0;z<np;z++) pick[z]=0;
          for(z=0;z<ntv;) { k=OT_RAND()%np; if (!pick[k]) { pick[k]=1; z++; } }
          for(z=0,k=0;k<np;k++) if (pick[k]) idx[z++]=k;
          ai=ot_t[i]; bj=ot_t[j];
          for(z=0;z<ntv;z++) {
            ai=ot_replace(g,ai,tv[z],pool[idx[perm[z]]]);
            bj=ot_replace(g,bj,tv[z],pool[idx[perm[z]]]);
          }
          rk_inst++;
          res2=wr_order_eqterms(g,ai,bj,NULL);
          if (res2!=1) { rk_f++; ot_show(g,"rank order against a ground instance",ai,bj,res2,1); }
        }
      }
    }
#undef OT_RAND
    wr_printf("ORD_RANKS pairs %ld orders %ld; greater without ranks %ld failures %ld;",rk_pairs,rk_orders,rk_mono,rk_monof);
    wr_printf(" greater under ranks %ld (of these not greater without ranks %ld); ground instances %ld failures %ld; ground terms %d\n",
              rk_gt,rk_new,rk_inst,rk_f,np);
  }
  wr_printf("ORD_TEST cases %d wrong %d; terms %d; antisymmetry %ld failures %ld; reflexive %ld failures %ld;",
            cases,wrong,ot_n,anti_n,anti_f,refl_n,refl_f);
  wr_printf(" transitivity %ld failures %ld; subterm %ld failures %ld; ground total %ld failures %ld;",
            tr_n,tr_f,sub_n,sub_f,gt_n,gt_f);
  wr_printf(" stability %ld failures %ld; binding against instance %ld failures %ld; monotony %ld failures %ld\n",
            st_n,st_f,ag_n,ag_f,mo_n,mo_f);
  if (g->kbo_symtab) {
    // the scheme of the weights and the precedence: admissibility and the symbols of the terms
    gint syms[256]; int nsym=0, z, adm=1;
    for(i=0;i<ot_n;i++) {
      gint t=ot_t[i], hd; gptr tp;
      hd=(isdatarec(t) ? (tp=decode_record(db,t))[RECORD_HEADER_GINTS+(g->unify_funpos)] : t);
      if (isvar(hd) || isdatarec(hd) || wg_get_encoded_type(db,hd)!=WG_URITYPE) continue;
      for(z=0;z<nsym;z++) if (syms[z]==hd) break;
      if (z==nsym && nsym<256) syms[nsym++]=hd;
    }
    // sorted by the precedence
    for(i=0;i<nsym;i++) for(j=i+1;j<nsym;j++) if (wr_kbo_sym_prec(g,syms[j])<wr_kbo_sym_prec(g,syms[i])) { gint t=syms[i]; syms[i]=syms[j]; syms[j]=t; }
    for(i=0;i<(g->kbo_symtab_n);i++) if (((kbo_symcell*)(g->kbo_symtab))[i].weight<EQ_ORDER_VAR_WEIGHT) adm=0;
    wr_printf("ORD_KBO_SCHEME weights %s precedence %s; variable weight %d; admissible %d; symbols:",
              ((g->kbo_weights)==KBO_WEIGHTS_INVFREQRANK ? "invfreqrank" :
               ((g->kbo_weights)==KBO_WEIGHTS_PRECEDENCE ? "precedence" : "equal")),
              wr_kbo_prec_name(g->kbo_precedence),EQ_ORDER_VAR_WEIGHT,adm);
    for(i=0;i<nsym;i++) wr_printf(" %s:%ld",wg_decode_uri(db,syms[i]),wr_kbo_sym_weight(g,syms[i]));
    wr_printf(" (from the smallest in the precedence, symbol:weight)\n");
  }
  wr_printf("ORD_ORDERING %s",(kbo ? "kbo" : (lpo ? "lpo" : "weight_lex")));
  if (kbo) wr_printf("; kbo reference %ld failures %ld; kbo reference with a binding %ld failures %ld",kr_n,kr_f,krb_n,krb_f);
  if (lpo) wr_printf("; lpo reference %ld failures %ld; lpo reference with a binding %ld failures %ld",lr_n,lr_f,lrb_n,lrb_f);
  wr_printf("\n");
}

/*
 
 ============== literal knuth bendix ordering ================

*/

/* 

  sets (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,1,1) 

  in atom-to-atom comparison res code:

   0: none bigger, neither prohibits other
   1: xatom bigger than yatom (prohibits yatom)
   2: yatom bigger than xatom (prohibits xatom)
   3: none bigger, both ok 

*/

int wr_calc_clause_knuthbendix_resolvability(glb* g, gptr cl, gptr vb) {
  int atomnr,i,j,lexorder,res;
  gint xatom,xw;
  gint yatom,yw;
  cvec xvarlist,yvarlist;    

  atomnr=wr_calc_clause_size_countedvarlist(g,cl,vb);
  if (atomnr<=0) return 0; // error case
  if (atomnr==1) {
    // single literal
    (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,1,1);
    return 1;
  }
  // initially set all literals as allowed
  for(i=0; i<atomnr; i++) {
    (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
  }    
  // TESTING BLOCK for getting foundground
  /*
  int foundground=0;
  for(i=0; i<atomnr; i++) {  
    xvarlist=(gptr)((g->tmp_clinfo)[(i*2)+2+1]); // IFF no vars, xvarlist will be NULL
    if (xvarlist==NULL) {
      foundground=1;
      break;
    }  
  } 
  */ 
  // TESTING BLOCK for getting foundeq
  /*
  int foundeq=0;
  for(i=0; i<atomnr; i++) {  
    xatom=wg_get_rule_clause_atom(db,cl,i);   
    if (wr_equality_atom(g,xatom)) {
      foundeq=1;
      break;
    }  
  }
  */

  // loop over all pairs of literals, setting prohibited to 0
  for(i=0; i<atomnr; i++) {    
    //xmeta=wg_get_rule_clause_atom_meta(db,cl,i);
    xatom=wg_get_rule_clause_atom(db,cl,i);
    xw=(g->tmp_clinfo)[(i*2)+2];   
    if (xw<0) { // marked as ans lit by countedvarlist calc
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
      continue; 
    }  
    xvarlist=(gptr)((g->tmp_clinfo)[(i*2)+2+1]); // IFF no vars, xvarlist will be NULL
    for(j=i+1; j<atomnr; j++) {
      //ymeta=wg_get_rule_clause_atom_meta(db,cl,j);
      if (!(g->tmp_resolvability_vec)[j+1]) {
        // j atom is already marked nonresolvable: no point in comparing
        continue;
      }      
      yatom=wg_get_rule_clause_atom(db,cl,j);
      yw=(g->tmp_clinfo)[(j*2)+2]; 
      if (yw<0) { // marked as ans lit by countedvarlist calc
        (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,j+1,0);
        continue; 
      }  
      yvarlist=(gptr)((g->tmp_clinfo)[(j*2)+2+1]);

#ifdef EQORDER_DEBUG  
      dp("\n wr_calc_clause_knuthbendix_resolvability i %d and j %d\n",i,j);
      wr_printf("xatom\n");
      wr_print_term(g,xatom);
      wr_printf("\nyatom\n");
      wr_print_term(g,yatom);
      dp("\n calcs xw and yw: %ld %ld\n",xw,yw); 
      if (wr_countedvarlist_is_subset(g,xvarlist,yvarlist)) {
        wr_printf(" xvarlist is a subset of yvarlist \n");
      } else if (wr_countedvarlist_is_subset(g,yvarlist,xvarlist)) {
        wr_printf(" yvarlist is a subset of xvarlist \n");
      } else {
        wr_printf(" xvarlist and yvarlist are not subsets of each other\n");
      }
#endif   
      
      
      // TESTING block using foundground
      /*
      if (foundground) {
        if (xvarlist!=NULL && yvarlist==NULL) {
          // xatom prohibited
          //printf("\nxatom prohibited\n");
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          continue;
        } else if (xvarlist==NULL && yvarlist!=NULL) {
          // yatom prohibited
          //printf("\nyatom prohibited\n");
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,j+1,0);
          continue;
        }
      } 
      */    
      // TESTING block using foundeq
      /*
      if (foundeq) {
        if (wr_equality_atom(g,xatom) && !wr_equality_atom(g,yatom)) {
          // xatom prohibited
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
          continue;
        } else if (!wr_equality_atom(g,xatom) && wr_equality_atom(g,yatom)) {
          // yatom prohibited
          (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,j+1,0);
          continue;
        }
      }
      */

      if (xw>yw && wr_countedvarlist_is_subset(g,yvarlist,xvarlist)) {
        res=1;
      } else if (yw>xw && wr_countedvarlist_is_subset(g,xvarlist,yvarlist)) {
        res=2;
      } else if (xw==yw) {
        // here sizes are the same
        lexorder=wr_order_atoms_lex_order(g,xatom,yatom,vb);
  #ifdef EQORDER_DEBUG    
         wr_printf("\nlexorder result: %d\n",lexorder);
  #endif       
        // lexorder:
        // 1 if x is smaller than y
        // 2 if y is smaller than x
        if (lexorder==2 && wr_countedvarlist_is_subset(g,yvarlist,xvarlist))
          res=1; // a bigger than b (prohibits b)
        else if (lexorder==1 && wr_countedvarlist_is_subset(g,xvarlist,yvarlist))   
          res=2; // b bigger than a (prohibits a)
        else 
          res=3;
      } else {
        res=3;
      }
  #ifdef EQORDER_DEBUG  
      dp("\n wr_order_eqterms returns on complex comparison: %d\n",res); 
  #endif    
      if (res==1) {
        // yatom prohibited
        (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,j+1,0);
      } else if (res==2) {
        // xatom prohibited
         (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
      }
    } // loop on j
  } // loop on i
  // try to free here, could not earlier
  //wr_tmp_clinfo_free(g,(g->tmp_clinfo));
  return 1;
}


/*

 build size and countedvarlist for each literal

 result: a vec of two-gint tuples weight, ptr_to_countedvarlist

*/



int wr_calc_clause_size_countedvarlist(glb* g, gptr cl, gptr vb) {
  void* db=g->db;
  int atomnr,i,j,xw;  
  gint meta, atom; 
  cvec gvvec=NULL;
  cvec vvec=NULL;


  UNUSED(db);
  UNUSED(meta);
  if (!wg_rec_is_rule_clause(db,cl)) {
    return 1; // mark no vec created
  }  
  atomnr=wg_count_clause_atoms(db,cl);
  if (atomnr==1) {
    return 1; // mark no vec created
  }

  // from here clause length at least 2
  (g->tmp_clinfo)[1]=2; // initialize
  for(i=0; i<atomnr; i++) {      
    meta=wg_get_rule_clause_atom_meta(db,cl,i);
    atom=wg_get_rule_clause_atom(db,cl,i);
    if (wr_answer_lit(g,atom) || wr_specialcomp_lit(g,atom)) {
      // mark dummy: should not be selected for resolution or comparison      
      (g->tmp_clinfo)=wr_cvec_store(g,(g->tmp_clinfo),(i*2)+2,-1);
      (g->tmp_clinfo)=wr_cvec_store(g,(g->tmp_clinfo),(i*2)+2+1,(gint)NULL);      
      continue;
    }
    wr_clear_countedvarlist(g,(g->xcountedvarlist));
    xw=wr_order_atom_weight_vars(g, atom, (g->xcountedvarlist), vb);
    gvvec=(g->xcountedvarlist);
#ifdef EQORDER_DEBUG    
    wr_printf("\natom nr %d\n",i);
    wr_print_term(g,atom);
    wr_printf("\n size %d \n",xw);
    wr_show_countedvarlist(g,gvvec);
#endif
    // copy size over
    (g->tmp_clinfo)=wr_cvec_store(g,(g->tmp_clinfo),(i*2)+2,xw);
    // copy var vec over
    if (gvvec[2]>3) {      
      // vars present in atom: alloc a cvec and copy over
      //if (vvec) wr_vec_free(g,vvec); // cannot free here, getting heap use after free
      vvec=wr_cvec_new(g,gvvec[1]-2);
      if (vvec==NULL) {
        (g->alloc_err)=1;
        wr_tmp_clinfo_free(g,(g->tmp_clinfo));
        wr_alloc_err2int(g,"Cannot allocate memory for a cvec with length",gvvec[1]-2);    
        return 0; // mark error
      }
      vvec[1]=gvvec[1];
      for(j=2;j<(gvvec[1]);j++) {
        vvec[j]=gvvec[j];
      }
      (g->tmp_clinfo)=wr_cvec_store(g,(g->tmp_clinfo),(i*2)+2+1,(gint)vvec);
    } else {
      (g->tmp_clinfo)=wr_cvec_store(g,(g->tmp_clinfo),(i*2)+2+1,(gint)NULL);
    }                
#ifdef EQORDER_DEBUG 
    wr_printf("\n stored weight and countedvarlist %ld\n",(g->tmp_clinfo)[(i*2)+2]);
    wr_show_countedvarlist(g,(gptr)((g->tmp_clinfo)[(i*2)+2+1]));
    wr_printf("\n after storing (g->tmp_clinfo)[1] is %ld\n",(g->tmp_clinfo)[1]);
#endif
  } 
#ifdef EQORDER_DEBUG 
  wr_printf("\nfinal (g->tmp_clinfo)[0] is %ld and (g->tmp_clinfo)[1] is %ld\n",
    (g->tmp_clinfo)[0],(g->tmp_clinfo)[1]);
#endif    
  return atomnr; // mark vec is created
} 

void wr_tmp_clinfo_free(glb* g, cvec v) {
  int i;

#ifdef EQORDER_DEBUG
  wr_printf("\n wr_tmp_clinfo_free called with v[1] %ld\n",v[1]);
#endif  
  for(i=2;i<v[1];i+=2) {
#ifdef EQORDER_DEBUG    
    wr_printf("\n i %d v[i] %ld v[i+1] %ld \n",i,v[i],v[i+1]);
    wr_show_countedvarlist(g,(gptr)(v[i+1]));
#endif    
    if (v[i+1]!=(gint)NULL) wr_free(g,(gptr)(v[i+1]));
  }
}

int wr_order_atom_weight_vars(glb* g, gint x, gptr vars, gptr vb) {
  void* db;
  gptr xptr;
  int i, start, end, w;  

#ifdef DEBUG
  wr_printf("wr_order_atom_weight_vars called with x %ld ",x);
  wr_print_term(g,x);
  wr_printf("\n");
#endif     

  if (!isdatarec(x)) {
    // now we have a simple value     
    if (isvar(x)) wr_record_varocc(g,x,vars);        
    return 1;
  }   
  // now we have a datarec
  db=g->db;
  xptr=decode_record(db,x);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,xptr);
  w=0;    
  for(i=start;i<end;i++) {
    w=w+wr_order_atom_weight_vars(g,xptr[i],vars,vb);      
  }   
  return w;
} 


/* 

  returns:
    0 if terms are lex-equal
    1 if x is smaller than y
    2 if y is smaller than x
    3 if terms are not lex-comparable

*/


int wr_order_atoms_lex_order(glb* g, gint x, gint y, gptr vb) {
  void* db;
  gptr xptr,yptr;
  gint encx,ency; 
  int xlen,ylen,uselen,ilimit,i,tmp;

#ifdef EQORDER_DEBUG
  wr_printf("wr_order_atoms_lex_order called with x %ld and y %ld: ",x,y);
  wr_print_term(g,x);
  wr_printf("\n");
  wr_print_term(g,y);
  wr_printf("\n");
#endif     

  if (x==y) return 0; // equal 
  if (isvar(x) || isvar(y)) return 3; // not comparable
  // here none can be a var   
  if (!isdatarec(x)) {
    // now x has a have a simple value     
    if (!isdatarec(y)) {
      if (wr_order_atoms_const_lex_smaller(g,x,y)) return 1;
      else return 2;      
    } else {
      // consider function terms as lex bigger than constants
      return 1; 
    }
  } else if (!isdatarec(y)) {
    // x is a function term and y is a constant
    return 2;
  }
  // x and y are both complex terms     
  db=g->db;
  xptr=decode_record(db,x);
  yptr=decode_record(db,y);
  xlen=get_record_len(xptr);
  ylen=get_record_len(yptr);
  // let smaller-arity funs be lex-smaller
  if (xlen<ylen) return 1;
  else if (ylen<xlen) return 2;
  // here the arities are same
  uselen=xlen;
  if (g->unify_maxuseterms) {
    if (((g->unify_maxuseterms)+(g->unify_firstuseterm))<uselen) 
      uselen=(g->unify_firstuseterm)+(g->unify_maxuseterms);
  }    
  ilimit=RECORD_HEADER_GINTS+uselen;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<ilimit; i++) {
    encx=*(xptr+i);
    ency=*(yptr+i);    
    if (encx==ency) continue;
    tmp=wr_order_atoms_lex_order(g,encx,ency,vb);
    if (tmp==0) continue;
    else return tmp;   
  }      
  return 0;        
}        

int wr_order_atoms_const_lex_smaller(glb* g, gint x, gint y) {

#ifdef OCC_LEX_ORDER
  void* db=g->db;
  gint dtypex=wg_get_encoded_type(db,x);
  gint dtypey=wg_get_encoded_type(db,y);
  if (dtypex==WG_URITYPE && dtypey==WG_URITYPE) {    
    
    gint ucountx=wg_decode_uri_count(db,x);
    gint ucountposx=ucountx >> URI_COUNT_POSCOUNT_SHIFT;
    if (ucountposx>30000) ucountposx=30000;
    gint ucountnegx=ucountx & URI_COUNT_NEGCOUNT_MASK;
    if (ucountnegx>10000) ucountnegx=10000;
    gint ucountallx=ucountposx+ucountnegx; 

    gint ucounty=wg_decode_uri_count(db,y);
    gint ucountposy=ucounty >> URI_COUNT_POSCOUNT_SHIFT;
    if (ucountposy>30000) ucountposy=30000;
    gint ucountnegy=ucounty & URI_COUNT_NEGCOUNT_MASK;
    if (ucountnegy>10000) ucountnegy=10000;
    gint ucountally=ucountposx+ucountnegy;
    /*
    printf("\nx uri %s ucountallx %ld id %ld: ",
      wg_decode_unistr(db,x,WG_URITYPE),
      ucountallx,
      wg_decode_uri_id(db,x));
    printf("\ny uri %s ucountally %ld id %ld: ",
      wg_decode_unistr(db,y,WG_URITYPE),
      ucountally,
      wg_decode_uri_id(db,y));  
    */
    if (ucountallx<ucountally) {
      return 1;
    } else if (ucountallx>ucountally) {
      return 0;    
    } else if (wg_decode_uri_id(db,x)<wg_decode_uri_id(db,y)) {
      return 1;
    } else {
      return 0;
    }
  } else {
     if (x>y) return 1;
      else return 0; 
  }  
#else
  /*
  // NORMAL block  
  if (x>y) return 1;
  else return 0; 
  */
  // NEW block june  
  void* db=g->db;
  gint dtypex=wg_get_encoded_type(db,x);
  gint dtypey=wg_get_encoded_type(db,y);
  if (dtypex==WG_URITYPE && dtypey==WG_URITYPE) {    
    //printf("\nid %ld id %ld\n",wg_decode_uri_id(db,x),wg_decode_uri_id(db,y));
    if (wg_decode_uri_id(db,x)<wg_decode_uri_id(db,y)) {
        return 1;
    } else {
        return 0;
    }
  } else {        
    if (x>y) return 1;
    else return 0; 
  }  
#endif  

  // TESTING with count
  /*
  void* db=g->db;
  gint dtypex=wg_get_encoded_type(db,x);
  gint dtypey=wg_get_encoded_type(db,y);
  if (dtypex==WG_URITYPE && dtypey==WG_URITYPE) {    

    //printf("\nuri: ");
    //printf(" %s \n", wg_decode_unistr(db,x,WG_URITYPE));

    gint ucountx=wg_decode_uri_count(db,x);
    gint ucountposx=ucountx >> URI_COUNT_POSCOUNT_SHIFT;
    if (ucountposx>30000) ucountposx=30000;
    gint ucountnegx=ucountx & URI_COUNT_NEGCOUNT_MASK;
    if (ucountnegx>10000) ucountnegx=10000;
    gint ucountallx=ucountposx+ucountnegx; 

    gint ucounty=wg_decode_uri_count(db,y);
    gint ucountposy=ucounty >> URI_COUNT_POSCOUNT_SHIFT;
    if (ucountposy>30000) ucountposy=30000;
    gint ucountnegy=ucounty & URI_COUNT_NEGCOUNT_MASK;
    if (ucountnegy>10000) ucountnegy=10000;
    gint ucountally=ucountposx+ucountnegy;

    if (ucountallx<ucountally) return 1;
    else return 0;
      
  } else {
     if (x>y) return 1;
      else return 0; 
  }
  */
}



/*
 
 ================= printing =========================

*/

void wr_print_strat_flags(glb* g) {

  wr_printf("\nstrategy flags:\n");
  wr_printf("----------------------------------\n");

  wr_printf("pick_given_queue_ratio %d\n", (g->pick_given_queue_ratio));         // this is used for all queues to diff btw priority and simple
  wr_printf("pick_given_queue_ratio_counter %d\n", (g->pick_given_queue_ratio_counter)); // this is not used for queues
  wr_printf("next_pick_given_queue_block_nr %d\n", (g->next_pick_given_queue_block_nr));

  wr_printf("cl_depth_penalty %d\n", (g->cl_depth_penalty));
  wr_printf("cl_length_penalty %d\n", (g->cl_length_penalty));

  /* pre-given limits */
  wr_printf("max_run_seconds %d\n", (g->max_run_seconds)); // one run max seconds
  wr_printf("max_seconds %d\n", (g->max_seconds));     // total max seconds
  wr_printf("max_run_dseconds %d\n", (g->max_run_dseconds)); // one run max dseconds
  wr_printf("max_dseconds %d\n", (g->max_dseconds));     // total max dseconds
  wr_printf("cl_maxkeep_weightlimit %d\n", (g->cl_maxkeep_weightlimit));
  wr_printf("cl_maxkeep_sizelimit %d\n", (g->cl_maxkeep_sizelimit));
  wr_printf("cl_maxkeep_depthlimit %d\n", (g->cl_maxkeep_depthlimit));
  wr_printf("cl_maxkeep_lengthlimit %d\n", (g->cl_maxkeep_lengthlimit));  

  wr_printf("cl_pick_queue_strategy %d\n", (g->cl_pick_queue_strategy)); // default a single 2nd level queue for all
  
  wr_printf("reverse_clauselist_strat %d\n", (g->reverse_clauselist_strat));
  wr_printf("queryfocus_strat %d\n", (g->queryfocus_strat));
  wr_printf("queryfocusneg_strat %d\n", (g->queryfocusneg_strat));  

  wr_printf("hyperres_strat %d\n", (g->hyperres_strat));
  wr_printf("weightorder_strat %d\n", (g->weightorder_strat));  
  wr_printf("negpref_strat %d\n", (g->negpref_strat));
  wr_printf("pospref_strat %d\n", (g->pospref_strat));
  wr_printf("knuthbendixpref_strat %d\n", (g->knuthbendixpref_strat));
  wr_printf("hardnesspref_strat %d\n", (g->hardnesspref_strat));
  wr_printf("res_shortarglen_limit %d\n", (g->res_shortarglen_limit)); // max non-ans len of the shortest res argument (generalization of unit)
  wr_printf("back_subsume %d\n", (g->back_subsume)); // 1 does not work any more
  wr_printf("propagate %d\n", (g->propagate));    // 1 does not work any more
  wr_printf("use_equality_strat %d\n", (g->use_equality_strat)); // general strategy
  wr_printf("use_equality %d\n", (g->use_equality)); // current principle
  wr_printf("posunitpara_strat %d\n", (g->posunitpara_strat)); // only paramodulate from unit equalities
  wr_printf("use_comp_funs_strat %d\n", (g->use_comp_funs_strat));
  wr_printf("use_comp_funs %d\n", (g->use_comp_funs));
  wr_printf("use_rewrite_terms_strat %d\n", (g->use_rewrite_terms_strat)); // general strategy
  wr_printf("have_rewrite_terms %d\n", (g->have_rewrite_terms)); // do we actually have rewrite terms
  
}


#ifdef __cplusplus
}
#endif
