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

 
 /** @file rstats.c
 *  The print settings of a run (wr_set_*_printout), the statistics printed at
 *  the end of a run (wr_show_stats), and the print of the clauses (-clausify,
 *  -convert, the active clauses). Split from rmain.c.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include "../Builtparser/dbparse.h"
#else
#ifdef __EMSCRIPTEN__
#include "../Builtparser/dbparse.h"
#else
#include "../Parser/dbparse.h"
#endif
#include <sys/wait.h> 
#include <unistd.h> 
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#ifdef __linux__
#include <sys/prctl.h>
#else
#include <signal.h> 
#endif
#endif
#include "rincludes.h"  
#include "sine.h"
#include "groundsat.h"
#include "conjweight.h"
#include "eqpreproc.h"
#include "makeguide.h"
#include "../cjson/cjson.h"
#include "../Db/dballoc.h"  // for ACONST_TRUE/FALSE
#include "../Db/dbmpool.h"

/* the parts of the statistics that wr_show_stats prints */

#define SHOW_SUBSUME_STATS
#define SHOW_MEM_STATS
#define SHOW_HASH_CUT_STATS


/* ------------------------

  Printout settings 
  
 -------------------------- */

void wr_set_no_printout(glb* g) {
  (g->print_flag)=0;
  
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=0;
  
  (g->print_initial_active_list)=0;
  (g->print_initial_passive_list)=0;
  
  (g->print_given_interval_trace)=0;
  (g->print_initial_given_cl)=0;
  (g->print_final_given_cl)=0;
  (g->print_active_cl)=0;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=0;
  (g->print_derived_cl)=0;
  (g->print_derived_subsumed_cl)=0;
  (g->print_derived_precut_cl)=0;

  (g->print_clause_detaillevel)=0;
  (g->print_runs)=0;
  (g->print_stats)=0;
  (g->print_datastructs)=0;
  (g->print_history_extra)=0; 
  
}

void wr_set_tiny_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=0;
  
  (g->print_initial_active_list)=0;
  (g->print_initial_passive_list)=0;
  
  (g->print_given_interval_trace)=0;
  (g->print_initial_given_cl)=0;
  (g->print_final_given_cl)=0;
  (g->print_active_cl)=0;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=0;
  (g->print_derived_cl)=0;
  (g->print_derived_subsumed_cl)=0;
  (g->print_derived_precut_cl)=0;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=0;
  (g->print_stats)=0;
  (g->print_history_extra)=0;
  
}

void wr_set_tiny_extra_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=0;
  
  (g->print_initial_active_list)=0;
  (g->print_initial_passive_list)=0;
  
  (g->print_given_interval_trace)=0;
  (g->print_initial_given_cl)=0;
  (g->print_final_given_cl)=0;
  (g->print_active_cl)=0;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=0;
  (g->print_derived_cl)=0;
  (g->print_derived_subsumed_cl)=0;
  (g->print_derived_precut_cl)=0;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=0;
  (g->print_stats)=0;
  (g->print_history_extra)=1;
  
}

void wr_set_tiny_runs_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=0;
  
  (g->print_initial_active_list)=0;
  (g->print_initial_passive_list)=0;
  
  (g->print_given_interval_trace)=0;
  (g->print_initial_given_cl)=0;
  (g->print_final_given_cl)=0;
  (g->print_active_cl)=0;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=0;
  (g->print_derived_cl)=0;
  (g->print_derived_subsumed_cl)=0;
  (g->print_derived_precut_cl)=0;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=1;
  (g->print_stats)=0;
  (g->print_history_extra)=1;
  
}

void wr_set_low_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=0;
  
  (g->print_initial_active_list)=0;
  (g->print_initial_passive_list)=0;
  
  (g->print_given_interval_trace)=0;
  (g->print_initial_given_cl)=0;
  (g->print_final_given_cl)=0;
  (g->print_active_cl)=0;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=0;
  (g->print_derived_cl)=0;
  (g->print_derived_subsumed_cl)=0;
  (g->print_derived_precut_cl)=0;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=1;
  (g->print_stats)=1;
  (g->print_datastructs)=0;
  (g->print_history_extra)=1;
  
}

void wr_set_normal_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=0;
  
  (g->print_initial_active_list)=0;
  (g->print_initial_passive_list)=0;
  
  (g->print_given_interval_trace)=0;
  (g->print_initial_given_cl)=0;
  (g->print_final_given_cl)=1;
  (g->print_active_cl)=0;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=0;
  (g->print_derived_cl)=0;
  (g->print_derived_subsumed_cl)=0;
  (g->print_derived_precut_cl)=0;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=1;
  (g->print_stats)=1;
  (g->print_datastructs)=0;
  (g->print_history_extra)=1;
  
}  

void wr_set_medium_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=0;
  
  (g->print_initial_active_list)=1;
  (g->print_initial_passive_list)=1;
  
  (g->print_given_interval_trace)=0;
  (g->print_initial_given_cl)=1;
  (g->print_final_given_cl)=1;
  (g->print_active_cl)=0;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=0;
  (g->print_derived_cl)=1;
  (g->print_derived_subsumed_cl)=0;
  (g->print_derived_precut_cl)=0;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=1;
  (g->print_stats)=1;
  (g->print_datastructs)=0;
  (g->print_history_extra)=1;
  
}

void wr_set_detailed_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=1;
  (g->print_initial_parser_result)=1;
  (g->print_generic_parser_result)=1;
  
  (g->print_initial_active_list)=1;
  (g->print_initial_passive_list)=1;
  
  (g->print_initial_given_cl)=1;
  (g->print_final_given_cl)=1;
  (g->print_active_cl)=1;
  (g->print_litterm_selection)=0;
  (g->print_partial_derived_cl)=1;
  (g->print_derived_cl)=1;
  (g->print_derived_subsumed_cl)=1;
  (g->print_derived_precut_cl)=1;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=1;
  (g->print_stats)=1;
  (g->print_datastructs)=0;
  (g->print_history_extra)=1;
  
}

void wr_set_detailed_plus_printout(glb* g) {
  (g->print_flag)=1;
  
  (g->parser_print_level)=1;
  (g->print_initial_parser_result)=1;
  (g->print_generic_parser_result)=1;
  
  (g->print_initial_active_list)=1;
  (g->print_initial_passive_list)=1;
  
  (g->print_initial_given_cl)=1;
  (g->print_final_given_cl)=1;
  (g->print_active_cl)=1;
  (g->print_litterm_selection)=1;
  (g->print_partial_derived_cl)=1;
  (g->print_derived_cl)=1;
  (g->print_derived_subsumed_cl)=1;
  (g->print_derived_precut_cl)=1;
  
  (g->print_clause_detaillevel)=1;
  (g->print_runs)=1;
  (g->print_stats)=1;  
  (g->print_datastructs)=1;
  (g->print_history_extra)=1;
}



/* -----------------------------------------------

   Some funs for statistics 
   ----------------------------------------------- */

/* prints the statistics of a run (when print_stats is set by the print level): the counts of
   the search, then one group for each method whose key is on (a group of a
   key that is off is not printed); with SHOW_MEM_STATS and
   show_local_complex also the fill of the clause lists and term buffers */
void wr_show_stats(glb* g, int show_local_complex) {
  
  if (!(g->print_stats)) return;
  wr_printf("\nrun %d fork %d statistics:\n",(g->current_run_nr)+1,g->current_fork_nr);
  wr_printf("----------------------------------\n");
  wr_printf("this run seconds: %f\n",
    (float)(clock() - (g->run_start_clock)) / (float)CLOCKS_PER_SEC);
  wr_printf("total seconds: %f\n",
   (float)(clock() - (g->allruns_start_clock)) / (float)CLOCKS_PER_SEC);
  wr_printf("stat_given_used: %d\n",g->stat_given_used);
  if (g->ground_sat) {
    wr_printf("stat_ground_sat_steps: %d\n",g->stat_ground_sat_steps);
    wr_printf("stat_ground_sat_given: %d\n",g->stat_ground_sat_given);
    wr_printf("stat_ground_sat_skipped: %d\n",g->stat_ground_sat_skipped);
    wr_printf("stat_ground_sat_repeated: %d\n",g->stat_ground_sat_repeated);
    wr_printf("stat_ground_inst_qa: %d\n",g->stat_ground_inst_qa);
    wr_printf("stat_ground_inst_input: %d\n",g->stat_ground_inst_input);
    wr_printf("stat_ground_inst_active: %d\n",g->stat_ground_inst_active);
    wr_printf("stat_ground_inst_passive: %d\n",g->stat_ground_inst_passive);
    wr_printf("stat_ground_splits: %d\n",g->stat_ground_splits);
    wr_printf("stat_ground_pos_restricted: %d\n",g->stat_ground_pos_restricted);
    wr_printf("stat_ground_pure_removed: %d\n",g->stat_ground_pure_removed);
    wr_printf("stat_ground_sat_input_proofs: %d\n",g->stat_ground_sat_input_proofs);
    wr_printf("stat_ground_sat_run_proofs: %d\n",g->stat_ground_sat_run_proofs);
    wr_printf("stat_ground_sat_unknown: %d\n",g->stat_ground_sat_unknown);
    wr_printf("stat_ground_sat_share_stops: %d\n",g->stat_ground_sat_share_stops);
    wr_printf("stat_ground_sat_input_timeouts: %d\n",g->stat_ground_sat_input_timeouts);
    wr_printf("stat_ground_max_vars: %d\n",g->stat_ground_max_vars);
    wr_printf("stat_ground_sat_skipped_len: %d\n",g->stat_ground_sat_skipped_len);
    wr_printf("stat_ground_sat_slices: %d\n",g->stat_ground_sat_slices);
    wr_printf("stat_ground_sat_ms: %d\n",g->stat_ground_sat_ms);
    wr_printf("stat_ground_sat_resolves: %d\n",g->stat_ground_sat_resolves);
    if (g->ground_cc) {
      int med, big;
      wr_ground_cc_lens(&med,&big);
      wr_printf("stat_ground_cc_solves: %d\n",g->stat_ground_cc_solves);
      wr_printf("stat_ground_cc_conflicts: %d\n",g->stat_ground_cc_conflicts);
      wr_printf("stat_ground_cc_ms: %d\n",g->stat_ground_cc_ms);
      wr_printf("stat_ground_cc_closure_ms: %d\n",g->stat_ground_cc_closure_ms);
      wr_printf("stat_ground_cc_len_median: %d\n",med);
      wr_printf("stat_ground_cc_len_max: %d\n",big);
      if (g->ground_cc_check) {
        wr_printf("stat_ground_cc_checks: %d\n",g->stat_ground_cc_checks);
        wr_printf("stat_ground_cc_check_diff: %d\n",g->stat_ground_cc_check_diff);
      }
    }
    if ((g->instgen_strat)>=2) {
      wr_printf("stat_instgen_derived_cl: %d\n",g->stat_instgen_derived_cl);
      wr_printf("stat_instgen_solves: %d\n",g->stat_instgen_solves);
      wr_printf("stat_instgen_reselected: %d\n",g->stat_instgen_reselected);
      wr_printf("stat_instgen_dismatch_blocked: %d\n",g->stat_instgen_dismatch_blocked);
      wr_printf("stat_instgen_dismatch_stored: %d\n",g->stat_instgen_dismatch_stored);
      wr_printf("stat_instgen_group_skipped: %d\n",g->stat_instgen_group_skipped);
      wr_printf("stat_instgen_replaced_skipped: %d\n",g->stat_instgen_replaced_skipped);
      if ((g->instgen_strat)==5) {
        wr_printf("stat_ig5_given_inst: %d\n",g->stat_ig5_given_inst);
        wr_printf("stat_ig5_given_res: %d\n",g->stat_ig5_given_res);
      }
    }
    if (g->ground_sat_exp) {
      wr_printf("stat_ground_exp_ground_ms: %d\n",g->stat_ground_exp_ground_ms);
      wr_printf("stat_ground_exp_ground_limit: %d\n",g->stat_ground_exp_ground_limit);
      wr_printf("stat_ground_exp_solve_ms: %d\n",g->stat_ground_exp_solve_ms);
      wr_printf("stat_ground_exp_solve_limit: %d\n",g->stat_ground_exp_solve_limit);
      if (g->ground_match) {
        wr_printf("stat_ground_match_rounds: %d\n",g->stat_ground_match_rounds);
        wr_printf("stat_ground_match_made: %d\n",g->stat_ground_match_made);
        wr_printf("stat_ground_match_matches: %d\n",g->stat_ground_match_matches);
      }
    }
    wr_printf("stat_ground_sat_made: %d\n",g->stat_prop_inst_derived_cl);
    if ((g->ground_match)==7) {
      wr_printf("stat_ground_match_rounds: %d\n",g->stat_ground_match_rounds);
      wr_printf("stat_ground_reach_atoms: %d\n",g->stat_ground_reach_atoms);
      wr_printf("stat_ground_reach_capped: %d\n",g->stat_ground_reach_capped);
      if (g->ground_reach_depth) wr_printf("stat_ground_reach_deep: %d\n",g->stat_ground_reach_deep);
    }
    if (g->ground_eq_res) wr_printf("stat_ground_eq_res_lits: %d\n",g->stat_ground_eq_res_lits);
    if ((g->ground_match)>=5) wr_printf("stat_ground_match_steps: %ld\n",g->stat_ground_match_steps);
  }
  wr_printf("stat_given_used_at_endgame: %d\n",g->stat_given_used_at_endgame);
  wr_printf("stat_given_candidates:   %d\n",g->stat_given_candidates); 
  wr_printf("stat_given_candidates_at_endgame: %d\n",g->stat_given_candidates_at_endgame);
  wr_printf("stat_given_candidates_h: %d\n",g->stat_given_candidates_hyper); 
  //printf("stat_derived_cl: %d\n",g->stat_derived_cl);
  wr_printf("stat_binres_derived_cl:   %d\n",g->stat_binres_derived_cl);
  wr_printf("stat_binres_derived_cl_h: %d\n",g->stat_derived_partial_hyper_cl);
  //wr_printf("stat_instgen_derived_cl:   %d\n",g->stat_instgen_derived_cl);
  //wr_printf("stat_prop_inst_derived_cl:   %d\n",g->stat_prop_inst_derived_cl);
  //wr_printf("stat_propagated_derived_cl: %d\n",g->stat_propagated_derived_cl);
  wr_printf("stat_factor_derived_cl: %d\n",g->stat_factor_derived_cl);
  wr_printf("stat_para_derived_cl: %d\n",g->stat_para_derived_cl);
  if (g->arith_instantiation) {
    wr_printf("arithinst: scanned=%d frontiers=%d candidates=%d probes=%d calculated=%d\n",
              g->stat_arithinst_clauses_scanned,g->stat_arithinst_frontiers,
              g->stat_arithinst_candidates,g->stat_arithinst_probes,
              g->stat_arithinst_calculated);
    wr_printf("arithinst: kept=%d proofs=%d rejected(no-progress=%d tautology=%d cache=%d)\n",
              g->stat_arithinst_kept,g->stat_arithinst_proofs,
              g->stat_arithinst_rejected_no_progress,
              g->stat_arithinst_rejected_tautology,
              g->stat_arithinst_rejected_cache);
    wr_printf("arithinst: rejected(budget=%d) truncated=%d\n",
              g->stat_arithinst_rejected_budget,g->stat_arithinst_truncated);
  }
  wr_printf("stat_tautologies_discarded: %d\n",g->stat_tautologies_discarded);
  wr_printf("stat_forward_subsumed: %d\n",g->stat_forward_subsumed);   
  wr_printf("stat_derived_cut: %d\n",g->stat_derived_cut);  
  wr_printf("stat_derived_rewritten: %d\n",g->stat_derived_rewritten); 
  wr_printf("stat_weight_discarded_building: %d\n",g->stat_weight_discarded_building);
  wr_printf("stat_weight_discarded_cl: %d\n",g->stat_weight_discarded_cl);
  wr_printf("stat_internlimit_discarded_cl: %d\n",g->stat_internlimit_discarded_cl);
  wr_printf("stat_derived_overflow_dropped: %d\n",g->stat_derived_overflow_dropped);
  wr_printf("stat_pick_rw_limit: %ld\n",g->stat_pick_rw_limit);
  wr_printf("stat_pick_rw_overflow: %ld\n",g->stat_pick_rw_overflow);
  wr_printf("stat_queue_limit_dropped: %d\n",g->stat_queue_limit_dropped);
  wr_printf("stat_queue_bound_dropped: %d\n",g->stat_queue_bound_dropped);
  wr_printf("stat_simplified:  %d simplified %d derived %d given\n",
         g->stat_simplified, g->stat_simplified_derived, g->stat_simplified_given);  
  wr_printf("stat_kept_cl: %d\n",g->stat_kept_cl);       
  wr_printf("stat_built_cl: %d\n",g->stat_built_cl); 
  if (g->pick_full_simplify) {
    wr_printf("stat_ucm_pick_cut: %ld\n",g->stat_ucm_pick_cut);
    wr_printf("stat_pick_rounds: %ld\n",g->stat_pick_rounds);
  }
  if ((g->double_cut_exact) || (g->double_cut_pick_match)) {
    wr_printf("stat_dc_pick_probes: %ld\n",g->stat_dc_pick_probes);
    wr_printf("stat_dc_pick_cands: %ld\n",g->stat_dc_pick_cands);
    wr_printf("stat_dc_pick_exact: %ld\n",g->stat_dc_pick_exact);
    wr_printf("stat_dc_pick_variant: %ld\n",g->stat_dc_pick_variant);
    wr_printf("stat_dc_pick_instance: %ld\n",g->stat_dc_pick_instance);
    wr_printf("stat_dc_derived: %ld\n",g->stat_dc_derived);
    wr_printf("stat_dc_pick_legacy: %ld\n",g->stat_dc_pick_legacy);
#ifdef GKC_DC_CHECK
    wr_printf("stat_dc_check_mismatch: %ld\n",g->stat_dc_check_mismatch);
#endif
#ifdef GKC_DC_COUNT
    wr_printf("stat_dc_miss_usec: %ld\n",g->stat_dc_miss_usec);
#endif
    wr_printf("stat_dc_filed_rewritten: %ld\n",g->stat_dc_filed_rewritten);
  }
  if (g->unit_resulting_resolution) {
    wr_printf("stat_urr_candidates: %ld\n",g->stat_urr_candidates);
    wr_printf("stat_urr_unit: %ld\n",g->stat_urr_unit);
    wr_printf("stat_urr_empty: %ld\n",g->stat_urr_empty);
    wr_printf("stat_urr_budget: %ld\n",g->stat_urr_budget);
  }
  wr_printf("stat_hyperres_partial_cl: %d\n",g->stat_hyperres_partial_cl);
  wr_printf("stat_made_rewriters: %d\n", g->stat_made_rewriters);
  wr_printf("stat_backward_subsumed: %d\n",g->stat_backward_subsumed);
  wr_printf("stat_given_subsumed: %ld\n",g->stat_given_subsumed);  
  wr_printf("stat_propagated_subsumed: %d\n",g->stat_propagated_subsumed);
  
#ifdef SHOW_SUBSUME_STATS  
  wr_printf("stat_clsubs_attempted:           %15d\n",g->stat_clsubs_attempted);  
  wr_printf("stat_clsubs_fact_groundunit_found: %13d\n",g->stat_clsubs_fact_groundunit_found);
  wr_printf("stat_clsubs_rule_groundunit_found: %13d\n",g->stat_clsubs_rule_groundunit_found);
  wr_printf("stat_clsubs_top_meta_attempted:    %15ld\n",g->stat_clsubs_top_meta_attempted);
  wr_printf("stat_clsubs_top_meta_failed:       %15ld\n",g->stat_clsubs_top_meta_failed);

  wr_printf("stat_clsubs_top_meta_nonpref_attempted:     %15ld\n",g->stat_clsubs_top_meta_nonpref_attempted);
  wr_printf("stat_clsubs_top_meta_nonpref_succeeded:     %15ld\n",g->stat_clsubs_top_meta_nonpref_succeeded);
  wr_printf("stat_clsubs_top_meta_pref_attempted:        %15ld\n",g->stat_clsubs_top_meta_pref_attempted);  
  wr_printf("stat_clsubs_top_meta_pref1_succeeded:       %15ld\n",g->stat_clsubs_top_meta_pref1_succeeded);
  wr_printf("stat_clsubs_top_meta_pref2_succeeded:       %15ld\n",g->stat_clsubs_top_meta_pref2_succeeded);
  wr_printf("stat_clsubs_top_meta_pref3_succeeded:       %15ld\n",g->stat_clsubs_top_meta_pref3_succeeded);
  wr_printf("stat_clsubs_top_meta_pref_succeeded:        %15ld\n",g->stat_clsubs_top_meta_pref_succeeded);

  wr_printf("stat_clsubs_meta_attempted:      %15d\n",g->stat_clsubs_meta_attempted);
  wr_printf("stat_clsubs_meta_failed:         %15d\n",g->stat_clsubs_meta_failed);
  wr_printf("stat_clsubs_predsymbs_attempted: %15d\n",g->stat_clsubs_predsymbs_attempted);
  wr_printf("stat_clsubs_unit_attempted:      %15d\n",g->stat_clsubs_unit_attempted);
  wr_printf("stat_clsubs_full_attempted:      %15d\n",g->stat_clsubs_full_attempted);
  wr_printf("stat_forwardsubs_attempted:      %15d\n",g->stat_forwardsubs_attempted);
#endif 
#ifdef SHOW_HASH_CUT_STATS  
  wr_printf("stat_lit_hash_added:        %15d\n",g->stat_lit_hash_added);
  wr_printf("stat_lit_hash_computed:     %15d\n",g->stat_lit_hash_computed);  
  wr_printf("stat_lit_hash_match_found:  %15d\n",g->stat_lit_hash_match_found);
  wr_printf("stat_lit_hash_match_miss:   %15d\n",g->stat_lit_hash_match_miss); 
  wr_printf("stat_lit_hash_cut_ok:       %15d\n",g->stat_lit_hash_cut_ok); 
  wr_printf("stat_dmi_tree_stopped:      %15d\n",g->stat_dmi_tree_stopped);
  if ((g->stat_sci_match_lookups) || (g->stat_sci_unify_lookups)) {
    // the cut indexes of cutindex.c, when they were used
    wr_printf("stat_sci_match_lookups:       %13ld\n",g->stat_sci_match_lookups);
    wr_printf("stat_sci_match_found:         %13ld\n",g->stat_sci_match_found);
    wr_printf("stat_sci_unify_lookups:       %13ld\n",g->stat_sci_unify_lookups);
    wr_printf("stat_sci_unify_cands:         %13ld\n",g->stat_sci_unify_cands);
    wr_printf("stat_sci_unify_tests:         %13ld\n",g->stat_sci_unify_tests);
    wr_printf("stat_sci_unify_ok:            %13ld\n",g->stat_sci_unify_ok);
  }
  if (g->literal_selection) {
    wr_printf("stat_sel_choices:             %13ld\n",g->stat_sel_choices);
  }
  if (g->conj_sym_weight) {
    wr_printf("stat_conj_symbols:            %13ld\n",wr_conj_sym_count());
    wr_printf("stat_conj_input_symbols:      %13ld\n",wr_conj_sym_inputsyms());
  }
  if ((g->literal_selection)==WR_SEL_FEWEST) {
    wr_printf("stat_sel_fi_choices:          %13ld\n",g->stat_sel_fi_choices);
    wr_printf("stat_sel_fi_literals:         %13ld\n",g->stat_sel_fi_literals);
    wr_printf("stat_sel_fi_candidates:       %13ld\n",g->stat_sel_fi_candidates);
    wr_printf("stat_sel_fi_cutoffs:          %13ld\n",g->stat_sel_fi_cutoffs);
#ifdef GKC_SEL_TIMING
    wr_printf("stat_sel_fi_usec:             %13ld\n",g->stat_sel_fi_usec);
#endif
#ifdef GKC_SEL_CHECK
    wr_printf("stat_sel_check_mismatch:      %13ld\n",g->stat_sel_check_mismatch);
#endif
  }
  if ((g->unit_cut_match) || (g->unit_subsume_match)) {
    wr_printf("stat_ucm_cut:                 %13ld\n",g->stat_ucm_cut);
    wr_printf("stat_usm_subsumed:            %13ld\n",g->stat_usm_subsumed);
    wr_printf("stat_ucm_pick_cut:            %13ld\n",g->stat_ucm_pick_cut);
    wr_printf("stat_usm_pick_subsumed:       %13ld\n",g->stat_usm_pick_subsumed);
    wr_printf("stat_ucm_inserted:            %13ld\n",g->stat_ucm_inserted);
    wr_printf("stat_ucm_lookups:             %13ld\n",g->stat_ucm_lookups);
#ifdef GKC_UCM_WALK_CHECK
    { extern long ucm_walk_check_lookups, ucm_walk_check_diff;
      wr_printf("UCM_WALK_CHECK lookups %ld differences %ld\n",ucm_walk_check_lookups,ucm_walk_check_diff); }
#endif
#ifdef GKC_UCM_CHECK
    { extern long ucm_check_lookups, ucm_check_miss;
      wr_printf("UCM_CHECK lookups %ld missed_by_tree %ld\n",ucm_check_lookups,ucm_check_miss); }
#endif
    wr_printf("stat_ucm_stopped:             %13d\n",g->stat_ucm_stopped);
#ifdef USE_TERM_INDEX
    {
      ti_stat sp, sn; long nodes=0, bytes=0, steps=0;
      if ((g->ucm_pos) && (g->ucm_pos)!=(void*)1) { ti_stats((ti_index*)(g->ucm_pos),&sp); nodes+=sp.nodes; bytes+=sp.bytes; steps+=sp.steps; }
      if ((g->ucm_neg) && (g->ucm_neg)!=(void*)1) { ti_stats((ti_index*)(g->ucm_neg),&sn); nodes+=sn.nodes; bytes+=sn.bytes; steps+=sn.steps; }
      wr_printf("stat_ucm_nodes:               %13ld\n",nodes);
      wr_printf("stat_ucm_bytes:               %13ld\n",bytes);
      wr_printf("stat_ucm_walk_steps:          %13ld\n",steps);
    }
#endif
  }
  if (g->ground_join) {
    wr_printf("stat_gj_tests:                %13ld\n",g->stat_gj_tests);
    wr_printf("stat_gj_tests_keep:           %13ld\n",g->stat_gj_tests_keep);
    wr_printf("stat_gj_discarded_pick:       %13ld\n",g->stat_gj_discarded_pick);
    wr_printf("stat_gj_discarded_keep:       %13ld\n",g->stat_gj_discarded_keep);
    wr_printf("stat_gj_discarded_bd:         %13ld\n",g->stat_gj_discarded_bd);
    wr_printf("stat_gj_orders:               %13ld\n",g->stat_gj_orders);
    wr_printf("stat_gj_steps:                %13ld\n",g->stat_gj_steps);
    wr_printf("stat_gj_skipped:              %13ld\n",g->stat_gj_skipped);
    wr_printf("stat_gj_budget:               %13ld\n",g->stat_gj_budget);
    wr_printf("stat_gj_bound:                %13ld\n",g->stat_gj_bound);
    wr_printf("stat_gj_norank:               %13ld\n",g->stat_gj_norank);
    wr_printf("stat_gj_incomplete:           %13ld\n",g->stat_gj_incomplete);
    wr_printf("stat_gj_dmu_rewrites:         %13ld\n",g->stat_gj_dmu_rewrites);
    wr_printf("stat_gj_top_i:                %13ld\n",g->stat_gj_top_i);
    wr_printf("stat_gj_top_ii:               %13ld\n",g->stat_gj_top_ii);
    wr_printf("stat_gj_top_iii:              %13ld\n",g->stat_gj_top_iii);
    wr_printf("stat_gj_nontree:              %13ld\n",g->stat_gj_nontree);
    wr_printf("stat_gj_usec:                 %13ld\n",g->stat_gj_usec);
  }
  if ((g->demod_unoriented) || (g->ground_join)) {
    wr_printf("stat_dmu_filed:               %13ld\n",g->stat_dmu_filed);
    wr_printf("stat_dmu_tests:               %13ld\n",g->stat_dmu_tests);
    wr_printf("stat_dmu_rewrites:            %13ld\n",g->stat_dmu_rewrites);
  }
  if (g->back_demod) {
    wr_printf("stat_bd_demods:               %13ld\n",g->stat_bd_demods);
    wr_printf("stat_bd_scanned:              %13ld\n",g->stat_bd_scanned);
    wr_printf("stat_bd_unify_ok:             %13ld\n",g->stat_bd_unify_ok);
    wr_printf("stat_bd_matches:              %13ld\n",g->stat_bd_matches);
    wr_printf("stat_bd_encomp_skip:          %13ld\n",g->stat_bd_encomp_skip);
    wr_printf("stat_bd_deleted:              %13ld\n",g->stat_bd_deleted);
    wr_printf("stat_bd_restored:             %13ld\n",g->stat_bd_restored);
    wr_printf("stat_bd_restored_weight:      %13ld\n",g->stat_bd_restored_weight);
    wr_printf("stat_bd_restored_limit:       %13ld\n",g->stat_bd_restored_limit);
    wr_printf("stat_bd_restored_queue:       %13ld\n",g->stat_bd_restored_queue);
    wr_printf("stat_bd_restored_selection:   %13ld\n",g->stat_bd_restored_selection);
    wr_printf("stat_bd_restored_time:        %13ld\n",g->stat_bd_restored_time);
    wr_printf("stat_bd_restored_buffer:      %13ld\n",g->stat_bd_restored_buffer);
    wr_printf("stat_bd_restored_other:       %13ld\n",g->stat_bd_restored_other);
    wr_printf("stat_bd_requeued:             %13ld\n",g->stat_bd_requeued);
    wr_printf("stat_bd_candidates:           %13ld\n",g->stat_bd_candidates);
    wr_printf("stat_bd_unlinked:             %13ld\n",g->stat_bd_unlinked);
    wr_printf("stat_bd_proofs:               %13ld\n",g->stat_bd_proofs);
  }
  if (g->para_into_ordered) {
    wr_printf("stat_para_from_order_skip:    %13ld\n",g->stat_para_from_order_skip);
    wr_printf("stat_para_lit_order_skip:     %13ld\n",g->stat_para_lit_order_skip);
  }
  if (g->eqp_ineq_split)
    wr_printf("stat_ineq_split:              %13d\n",wr_eqp_variant_split(g)); // ineq_split: 1 when the goal of this run was split
  if (g->deriv_depth_weight) {
    wr_printf("stat_deriv_depth_sum:         %13ld\n",g->stat_deriv_depth_sum);
    wr_printf("stat_deriv_depth_max:         %13ld\n",g->stat_deriv_depth_max);
  }
  if ((g->para_into_ordered)==3) {
    wr_printf("stat_ground_neg_unit_eq_kept: %13ld\n",g->stat_ground_neg_unit_eq_kept);
    wr_printf("stat_para_lit_exempt:         %13ld\n",g->stat_para_lit_exempt);
    wr_printf("stat_para_lit_exempt_new:     %13ld\n",g->stat_para_lit_exempt_new);
  }
  if ((g->stat_varside_filed) || (g->stat_varside_given) || (g->stat_varside_skip_lit)) {
    // paramodulation with a variable side of an equation
    wr_printf("stat_varside_filed:           %13ld\n",g->stat_varside_filed);
    wr_printf("stat_varside_given:           %13ld\n",g->stat_varside_given);
    wr_printf("stat_varside_skip_lit:        %13ld\n",g->stat_varside_skip_lit);
    wr_printf("stat_varside_tried:           %13ld\n",g->stat_varside_tried);
    wr_printf("stat_varside_skip_order:      %13ld\n",g->stat_varside_skip_order);
    wr_printf("stat_varside_steps:           %13ld\n",g->stat_varside_steps);
  }
  if ((g->demod_derived) || (g->demod_source)==2) {
    wr_printf("stat_demod_derived_checked:   %13ld\n",g->stat_demod_derived_checked);
    wr_printf("stat_demod_derived_rewritten: %13ld\n",g->stat_demod_derived_rewritten);
    wr_printf("stat_demod_derived_dropped:   %13ld\n",g->stat_demod_derived_dropped);
    wr_printf("stat_demod_filed_kept:        %13ld\n",g->stat_demod_filed_kept);
    wr_printf("stat_demod_rw_limit:          %13ld\n",g->stat_demod_rw_limit);
    wr_printf("stat_demod_lpo_cap:           %13ld\n",g->stat_demod_lpo_cap);
    wr_printf("stat_demod_depth_limit:       %13ld\n",g->stat_demod_depth_limit);
    wr_printf("stat_demod_parents_lost:      %13ld\n",g->stat_demod_parents_lost);
    wr_printf("stat_demod_neg_trivial:       %13ld\n",g->stat_demod_neg_trivial);
    wr_printf("stat_demod_neg_trivial_unit:  %13ld\n",g->stat_demod_neg_trivial_unit);
    wr_printf("stat_demod_lits_merged:       %13ld\n",g->stat_demod_lits_merged);
    wr_printf("stat_demod_tautologies:       %13ld\n",g->stat_demod_tautologies);
    wr_printf("stat_demod_neg_removed:       %13ld\n",g->stat_demod_neg_removed);
    wr_printf("stat_demod_empty:             %13ld\n",g->stat_demod_empty);
#ifdef USE_TERM_INDEX
    if ((g->dmi_index) && (g->dmi_index)!=(void*)1) {
      ti_stat st;
      ti_stats((ti_index*)(g->dmi_index),&st);
      wr_printf("stat_dmi_nodes:               %13ld\n",st.nodes);
      wr_printf("stat_dmi_entries:             %13ld\n",st.entries);
      wr_printf("stat_dmi_bytes:               %13ld\n",st.bytes);
      wr_printf("stat_dmi_walk_steps:          %13ld\n",st.steps);
      wr_printf("stat_dmi_rhs_bytes:           %13ld\n",g->stat_dmi_rhs_bytes);
      wr_printf("stat_dmi_rhs_not_filed:       %13ld\n",g->stat_dmi_rhs_not_filed);
      wr_printf("stat_dmi_query_tree_vars:     %13ld\n",ti_query_tree_vars((ti_index*)(g->dmi_index)));
    }
#endif
  }
  wr_printf("stat_lit_strong_cut_ok:     %15d\n",g->stat_lit_strong_cut_ok); 
  if ((g->unit_propagate) || (g->unit_backsubsume)) {
    wr_printf("stat_up_cut:                %15d\n",g->stat_up_cut);
    wr_printf("stat_up_derived:            %15d\n",g->stat_up_derived);
    wr_printf("stat_up_backsubsumed:       %15d\n",g->stat_up_backsubsumed);
  }
  wr_printf("stat_lit_hash_subsume_ok:   %15d\n",g->stat_lit_hash_subsume_ok); 
#endif
#ifdef SHOW_MEM_STATS
  
  if (show_local_complex) {
    //if ((g->clbuilt)!=(gint)NULL) 
    //  wr_printf("clbuilt els %d used %d\n",
    //         (rotp(g,g->clbuilt))[0],(rotp(g,g->clbuilt))[1]-1);
    if ((g->clqueue)!=(gint)NULL) 
      wr_printf("clqueue els %d used %d\n",
            (int)((rotp(g,g->clqueue))[0]),(int)((rotp(g,g->clqueue))[1]-1));
    if ((g->clactive)!=(gint)NULL) 
      wr_printf("clactive els %d used %d\n",
            (int)((rotp(g,g->clactive))[0]),(int)((rotp(g,g->clactive))[1]-1));
    if ((g->clactivesubsume)!=(gint)NULL) 
      wr_printf("clactivesubsume els %d used %d\n",
            (int)((rotp(g,g->clactivesubsume))[0]),(int)((rotp(g,g->clactivesubsume))[1]-1));           
    //if ((g->clweightqueue)!=(gint)NULL) 
    //  wr_printf("clweightqueue els %d used %d\n",((gptr)(g->clweightqueue))[0],((gptr)(g->clweightqueue))[1]-1);
    
    if ((g->queue_termbuf)!=NULL) 
      wr_printf("queue_termbuf els %d used %d\n",(int)((g->queue_termbuf)[0]),(int)((g->queue_termbuf)[1]-1));
    if ((g->hyper_termbuf)!=NULL) 
      wr_printf("hyper_termbuf els %d used %d\n",(int)((g->hyper_termbuf)[0]),(int)((g->hyper_termbuf)[1]-1));  
    if ((g->active_termbuf)!=NULL) 
      wr_printf("active_termbuf els %d used %d\n",(int)((g->active_termbuf)[0]),(int)((g->active_termbuf)[1]-1));
    if ((g->varstack)!=NULL) 
      wr_printf("varstack els %d last used %d\n",(int)((g->varstack)[0]),(int)((g->varstack)[1]-1));
    if ((g->given_termbuf)!=NULL) 
      wr_printf("given_termbuf els %d last used %d\n",(int)((g->given_termbuf)[0]),(int)((g->given_termbuf)[1]-1));
    if ((g->simplified_termbuf)!=NULL) 
      wr_printf("simplified_termbuf els %d last used %d\n",(int)((g->simplified_termbuf)[0]),(int)((g->simplified_termbuf)[1]-1));  
    if ((g->derived_termbuf)!=NULL) 
      wr_printf("derived_termbuf els %d last used %d\n",(int)((g->derived_termbuf)[0]),(int)((g->derived_termbuf)[1]-1));
  }

  wr_printf("wr_mallocs: %d\n",(g->stat_wr_mallocs));
  wr_printf("wr_callocs: %d\n",(g->stat_wr_callocs));
  wr_printf("wr_reallocs: %d\n",(g->stat_wr_reallocs));
  wr_printf("wr_frees: %d\n",(g->stat_wr_frees));
  wr_printf("wr_malloc_bytes: %ld\n",(g->stat_wr_malloc_bytes));
  wr_printf("wr_calloc_bytes: %ld\n",(g->stat_wr_calloc_bytes));
  wr_printf("wr_realloc_bytes: %ld\n",(g->stat_wr_realloc_bytes));
  wr_printf("wr_realloc_freebytes: %ld\n",(g->stat_wr_realloc_freebytes));
  /*
  wr_printf("tmp1: %d\n",(g->tmp1));
  wr_printf("tmp2: %d\n",(g->tmp2));
  wr_printf("tmp3: %d\n",(g->tmp3));
  wr_printf("tmp4: %d\n",(g->tmp4));
  wr_printf("tmp5: %d\n",(g->tmp5));
  */ 
#endif  
  wr_printf("----------------------------------\n");

  if (g->print_datastructs) print_datastructs(g);
  fflush(stdout);
}  


/* the print of the clauses (moved from rmain.c) */

/* the count line of the clausification: the input clauses of the database,
   their literals, and the predicates introduced as definitions */

void wr_print_clausify_counts(void* db) {
  gint cell; gcell* cellptr; gptr rec; long ncl=0, nlit=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    ncl++;
    nlit+=(wg_rec_is_rule_clause(db,rec) ? wg_count_clause_atoms(db,rec) : 1);
  }
  printf("%% clausified: clauses %ld literals %ld definitions %d\n",ncl,nlit,(int)(dbmemsegh(db)->parse_newpred_nr));
}

/* the name of a clause for the clausify print: a clause changed by
   cnf_eq_res_del, presat, eq_unfold or flatten_goal has a history of
   reflexivity or simplification steps without a name; its name is the name
   of the input clause at the start of these steps (the first parent of each;
   0: none) */
static gint wr_print_clause_name(glb* g, void* db, gint history) {
  gptr hptr;
  gint name, head, parent;
  int steps;
  for(steps=0; steps<1000 && history && isdatarec(history); steps++) {
    hptr=otp(db,history);
    name=wr_get_history_record_field(g,hptr,HISTORY_NAME_POS);
    if (name) return name;
    if (wg_get_record_len(db,hptr)<=HISTORY_PARENT1_POS) return 0;
    head=wr_get_history_record_field(g,hptr,HISTORY_DERIVATION_TAG_POS);
    if (!head) return 0;
    if (wr_get_history_tag(g,wg_decode_int(db,head))!=WR_HISTORY_TAG_EQUALITY_REFLEXIVE &&
        wr_get_history_tag(g,wg_decode_int(db,head))!=WR_HISTORY_TAG_SIMPLIFY) return 0;
    parent=wr_get_history_record_field(g,hptr,HISTORY_PARENT1_POS);
    if (!parent || !isdatarec(parent)) return 0;
    history=wr_get_history(g,otp(db,parent));
  }
  return 0;
}

/* 1 for a TPTP lower word: a lower-case letter, then letters, digits and _ */
static int wr_tptp_lower_word(const char* s) {
  int i;
  if (!s || s[0]<'a' || s[0]>'z') return 0;
  for(i=1;s[i];i++)
    if (!((s[i]>='a' && s[i]<='z') || (s[i]>='A' && s[i]<='Z') || (s[i]>='0' && s[i]<='9') || s[i]=='_')) return 0;
  return 1;
}

int wr_print_all_clauses(glb* g, void* child_db) {
  void* db=child_db;
  void *rec=NULL; 
  gcell *cellptr2; 
  gint cell2;
  int i,n;  
  char namebuf[1000];  
  //char orderbuf[80];
  char* buf;
  int blen, bpos;
  gint history, name;
  int objflag, nameflag, clnr;
  gptr historyptr;
  char* namestr;
  char* priorstr;
  gint priority,decprior,enctype;
  
  cell2=(dbmemsegh(child_db)->clauselist);
  n=0;
  while(cell2) {
    cellptr2=(gcell *) offsettoptr(child_db, cell2);   
    if (cellptr2->car) {
      (g->tmp_sort_vec)=wr_vec_store(g,g->tmp_sort_vec,n+1,(gint)(cellptr2->car)); 
    }  
    /*
    rec=offsettoptr(child_db,cellptr2->car);
    wr_print_clause(g,rec);
    printf("\n");
    */
    cell2=cellptr2->cdr;      
    n++;
  } 
  if (!n) return 0;  
   // create buf for printing
  //namebuf[0]=0;
  blen=1000;
  bpos=0;
  buf=wr_malloc(g,blen);
  if (buf==NULL) {   
    return -1;
  }   
  if (g->print_json) {
    printf("[");
  }
  clnr=0;
  for(i=n; i; i--) {   
    clnr++;
    cell2=(g->tmp_sort_vec)[i];   
    rec=offsettoptr(child_db,cell2);

    bpos=0;  
    if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) {
      if (buf) wr_free(g,buf);
      return -1;
    }
    
    history=wr_get_history(g,rec);
    //len=wg_get_record_len(db,otp(db,history));
    historyptr=otp(db,history);    
    name = wr_get_history_record_field(g,historyptr,HISTORY_NAME_POS);
    if (!name && (wr_cnf_eq_res_del || wr_presat || wr_eq_unfold || wr_flatten_goal)) name=wr_print_clause_name(g,db,history);
    priority = wr_get_history_record_field(db,historyptr,HISTORY_PRIORITY_POS);
    decprior=wr_decode_priority(g,priority);
     
    if (decprior==WR_HISTORY_AXIOM_ROLENR) priorstr="axiom";
    else if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) priorstr="assumption";   
    else if (decprior==WR_HISTORY_GOAL_ROLENR) priorstr="negated_conjecture"; 
    else priorstr="axiom";

    nameflag=0; // if this is 1, original name is used
    namestr=NULL;
    enctype=0;
    if (name) {
      // check for json only: original name or not
      enctype=wg_get_encoded_type(db,name);
      if (enctype==WG_URITYPE || enctype==WG_STRTYPE) {       
        namestr=wg_decode_str(db,name);
        if (namestr[0] && strncmp(namestr,"cl_",3)) {
          // name is NOT cl_, i.e. it is originally present: invent a cl_-prefixed name            
          nameflag=1;          
        }                 
      }     
    }
    if (!namestr || !namestr[0]) {
      sprintf(namebuf,"cl_%d",clnr);
      namestr=namebuf;
    }  
    //printf("\nnamebuf %s namestr %s nameflag %d enctype %ld\n",namebuf,namestr,nameflag,enctype);
    objflag=0;
    if (g->print_json) {
      if ((nameflag && namestr[0]) && (decprior && decprior!=WR_HISTORY_AXIOM_ROLENR)) {        
        if (wg_contains_dquote(namestr)) {
          bpos+=snprintf(buf+bpos,blen-bpos,"\n{\"@name\":");
          bpos+=wg_print_dquoted(&buf,blen,bpos,namestr,0,0);
          bpos+=snprintf(buf+bpos,blen-bpos,",\"@role\":\"%s\",\"@logic\":",priorstr);
        } else {
          bpos+=snprintf(buf+bpos,blen-bpos,"\n{\"@name\":\"%s\",\"@role\":\"%s\",\"@logic\":",
                        namestr,priorstr);
        }  
        objflag=1;
        //bpos+=snprintf(buf+bpos,blen-bpos,"\n{\"name\":\"%s\",\"role\":\"%s\",\"logic\":",namestr,priorstr);
        //objflag=1;
      } else if (nameflag && namestr[0]) {
         if (wg_contains_dquote(namestr)) {
          bpos+=snprintf(buf+bpos,blen-bpos,"\n{\"@name\":");
          bpos+=wg_print_dquoted(&buf,blen,bpos,namestr,0,0);
          bpos+=snprintf(buf+bpos,blen-bpos,",\"@logic\":");
        } else {
          bpos+=snprintf(buf+bpos,blen-bpos,"\n{\"@name\":\"%s\",\"@logic\":",namestr);
        }  
        objflag=1;
        //bpos+=snprintf(buf+bpos,blen-bpos,"\n{\"name\":\"%s\",\"logic\":",namestr);
        //objflag=1;
      } else if (decprior && decprior!=WR_HISTORY_AXIOM_ROLENR) {
        bpos+=snprintf(buf+bpos,blen-bpos,"\n{\"@role\":\"%s\",\"@logic\":",priorstr);
        objflag=1;
      }
      if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) {
        if (buf) wr_free(g,buf);
        return -1;        
      }     
      if (!objflag) {        
        bpos+=snprintf(buf+bpos,blen-bpos,"\n");
      }       
      bpos=wr_strprint_clause(g,rec,&buf,&blen,bpos);  
      if (bpos<0) return -1;       
      if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) {
        if (buf) wr_free(g,buf);
        return -1;        
      }
      if (objflag) {        
        bpos+=snprintf(buf+bpos,blen-bpos,"}");
      } else {
        //bpos+=snprintf(buf+bpos,blen-bpos,"\n");
      }
      if (i>1) {
        bpos+=snprintf(buf+bpos,blen-bpos,",");
      }
    } else if (g->print_proof_tptp) {
      if (clnr!=1) {
        bpos+=snprintf(buf+bpos,blen-bpos,"\n");
      } 
      if (nameflag && (wg_should_quote(namestr) || !wr_tptp_lower_word(namestr))) {
        // a name of the input that is not a plain lower-case word (Abc, _x and
        // 007 read as variables or are invalid): escaped as in a TPTP proof
        char* q=wr_tptp_quote(namestr,NULL,0);
        if (!wr_str_guarantee_space(g,&buf,&blen,bpos+strlen(q)+100)) {
          if (buf) wr_free(g,buf);
          return -1;
        }
        bpos+=snprintf(buf+bpos,blen-bpos,"cnf(%s,%s,",q,priorstr);
      } else {
        bpos+=snprintf(buf+bpos,blen-bpos,"cnf(%s,%s,",namestr,priorstr);
      }
      bpos=wr_strprint_clause(g,rec,&buf,&blen,bpos);
      if (bpos<0) return -1;
      if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) {
        if (buf) wr_free(g,buf);
        return -1;
      }
      bpos+=snprintf(buf+bpos,blen-bpos,").");   
    } else {      
      bpos=wr_strprint_clause(g,rec,&buf,&blen,bpos);
      if (bpos<0) return -1;
      bpos+=snprintf(buf+bpos,blen-bpos,"\n");  
    }  
    printf("%s",buf);
  }
  if (g->print_json) {
    printf("\n]\n");
  } else if (g->print_proof_tptp) {
    printf("\n");
  }
  return n;       
}

void show_cur_time(void)  {
  time_t rawtime;
  clock_t curclock;
  struct tm * timeinfo;
  float run_seconds;

  time (&rawtime);
  timeinfo = localtime ( &rawtime );
  curclock=clock();
  run_seconds = (float)(curclock) / CLOCKS_PER_SEC;
  printf("run_seconds %f time %s\n", run_seconds,asctime (timeinfo));
}

void print_datastructs(glb* g) {
  //wr_print_priorqueue(g, clpick_queues)
  wr_print_active_clauses(g);
  wr_print_clpick_queues(g, rotp(g,g->clpick_queues));

}

void wr_print_active_clauses(glb* g)  {
  gptr actptr, hasharrpos, hasharrneg, hashvec;
  int dbused;
  gint iactive, iactivelimit;

  wr_printf("\n===== active clauses as used for subsumption =====  \n");
  for(dbused=0; dbused<2; dbused++) {
    if (dbused==0) {
      actptr=rotp(g,g->clactivesubsume); 
      hasharrpos=rotp(g,g->hash_pos_active_groundunits);
      hasharrneg=rotp(g,g->hash_neg_active_groundunits);  
      wr_printf("\n-- in local db: -- \n");         
    } else {       
      if (r_kb_g(g)) {        
        actptr=rotp(g,(r_kb_g(g))->clactivesubsume); 
        hasharrpos=rotp(g,(r_kb_g(g))->hash_pos_active_groundunits);
        hasharrneg=rotp(g,(r_kb_g(g))->hash_neg_active_groundunits);
        wr_printf("\n -- in shared db: -- \n");         
      }  
      else break;      
    }
    // ground units:
    if (1) {
      wr_printf("\npos ground units\n"); 
      wr_print_offset_termhash(g,hasharrpos);
    }
    if (1) {
      wr_printf("\nneg ground units\n"); 
      wr_print_offset_termhash(g,hasharrneg);
    }
    // non-ground-units:
    wr_printf("\nnot ground-units:\n\n");  
    iactivelimit=CVEC_NEXT(actptr);
    for(iactive=CVEC_START; iactive<iactivelimit; iactive+=CLMETABLOCK_ELS) {
      wr_print_clause(g,rotp(g,(actptr[iactive+CLMETABLOCK_CL_POS])));
      wr_printf("\n");
    }  
  }
  wr_printf("\n\n===== end of active clauses as used for subsumption  =====  \n\n");

  wr_printf("\n===== rewriters =====  \n");

  for(dbused=0; dbused<2; dbused++) {            
    if (dbused==0) {         
      hashvec=rotp(g,g->hash_rewrite_terms);           
      wr_printf("\n-- in local db: -- \n"); 
    } else {    
      if (!(r_kb_g(g))) continue;             
      hashvec=rotp(g,r_kb_g(g)->hash_rewrite_terms);       
      wr_printf("\n -- in shared db: -- \n");                   
    }
    wr_clterm_hashlist_print_para(g,hashvec);
  }     

  wr_printf("\n\n===== end of rewriters  =====  \n\n");

  wr_printf("\n===== active clauses in a resolvable literal hash  =====  \n");

  for(dbused=0; dbused<2; dbused++) {
    if (dbused==0) {
      hasharrpos=rotp(g,g->hash_pos_atoms);
      hasharrneg=rotp(g,g->hash_neg_atoms);
      wr_printf("\n-- in local db: -- \n");    
    } else {
      if (r_kb_g(g)) {
        hasharrpos=rotp(g,r_kb_g(g)->hash_pos_atoms);
        hasharrneg=rotp(g,r_kb_g(g)->hash_neg_atoms); 
        wr_printf("\n -- in shared db: -- \n");      
      } else {
        // no external database
        break;
      }       
    }
    wr_printf("pos usable literals :\n"); 
    wr_clterm_hashlist_print(g,hasharrpos); 
    //wr_clterm_hashdata_print(g,hasharrpos);
    wr_printf("\n\nneg usable literals :\n"); 
    wr_clterm_hashlist_print(g,hasharrneg); 
    //wr_clterm_hashdata_print(g,hasharrneg);

    wr_printf("\n\npos doubles :\n"); 
    wr_print_offset_termhash(g,rotp(g,g->hash_pos_grounddoubles)); 
    //wr_clterm_hashdata_print(g,hasharrpos);
    wr_printf("\n\nneg doubles :\n"); 
    wr_print_offset_termhash(g,rotp(g,g->hash_neg_grounddoubles)); 
    //wr_clterm_hashdata_print(g,hasharrneg);
    
  }

  wr_printf("\n\n===== end of active clauses in a resolvable literal hash  =====  \n");


}
/*
void wg_show_db_error(void* db) {
  int err;
  char* msg;
  //char* errmsg;
  
  err=dbmemsegh(db)->errflag;
  if (!err) return;
  if (err==DB_MEMORY_ALLOC_ERROR) msg="DB_MEMORY_ALLOC_ERROR";
  else if (err==DB_MEMORY_ALLOC_ERROR2) msg="DB_MEMORY_ALLOC_ERROR2";
  else if (err==DB_IO_ERROR) msg="DB_IO_ERROR";
  else if (err==DB_IO_ERROR2) msg="DB_IO_ERROR2";
  else if (err==DB_LOG_ERROR) msg="DB_LOG_ERROR";
  else if (err==DB_MPOOL_ERROR) msg="DB_MPOOL_ERROR";
  else if (err==DB_MPOOL_ERROR2) msg="B_MPOOL_ERROR2";
  else if (err==DB_DATA_ERROR) msg="B_DATA_ERROR";
  else if (err==DB_DATA_ERROR2) msg="DB_DATA_ERROR2";
  else if (err==DB_DATA_ERROR3) msg="DB_DATA_ERROR3";
  else if (err==DB_DATA_ERROR4) msg="DB_DATA_ERROR4";
  else msg="unknown db error";
  printf("\n{\"error\": \"uncaught db library error: %s\"}\n",msg);
}
*/

#ifdef __cplusplus
}
#endif
