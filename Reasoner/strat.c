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
