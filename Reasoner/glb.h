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


 /** @file glb.h
 *  Reasoner globals.
 *
 */


#ifndef DEFINED_GLB_H
#define DEFINED_GLB_H

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <time.h>
#include <stdio.h>
#include <stdint.h>

#include "types.h"
#include "arithinst.h"


#define NROF_DYNALLOCINITIAL_ELS    10000000

#ifdef __EMSCRIPTEN__

#define NROF_QUEUE_TERMBUF_ELS      40000000 // 40 M of int els
#define NROF_HYPER_TERMBUF_ELS       5000000 // 5 M of int els                             
#define NROF_ACTIVE_TERMBUF_ELS     10000000 // 10 M of int els
#define NROF_GIVEN_TERMBUF_ELS       1000000 // 1 M of gint els
#define NROF_DERIVED_TERMBUF_ELS     1000000 // 1 M of gint els
#define NROF_SIMPLIFIED_TERMBUF_ELS  1000000 // 1 M of gint els

#else

#define NROF_GIVEN_TERMBUF_ELS      10000000 // 10 M of gint els
#define NROF_DERIVED_TERMBUF_ELS    10000000 // 10 M of gint els
#define NROF_SIMPLIFIED_TERMBUF_ELS 10000000 // 10 M of gint els

#ifdef _WIN32
#ifdef _WIN64
#define NROF_QUEUE_TERMBUF_ELS   200000000
#define NROF_HYPER_TERMBUF_ELS   100000000
#define NROF_ACTIVE_TERMBUF_ELS  100000000
#else
#define NROF_QUEUE_TERMBUF_ELS    20000000
#define NROF_HYPER_TERMBUF_ELS    10000000                              
#define NROF_ACTIVE_TERMBUF_ELS   20000000 
#endif
#else
#define NROF_QUEUE_TERMBUF_ELS   200000000  // 200 M of gint els
#define NROF_HYPER_TERMBUF_ELS   100000000  // 100 M of gint els
#define NROF_ACTIVE_TERMBUF_ELS  100000000  // 100 M of gint els
#endif
#endif

#define NROF_CUT_CLVEC_ELS   100
#define NROF_REWRITE_CLVEC_ELS  10000
#define NROF_HYPER_QUEUE_ELS 100000

#define NROF_VARBANKS   6 
#define NROF_VARSINBANK 1000
// bank 4: the rename area of the build (unreal variables)
#define RENAME_VARBANK 4
#define FIRST_UNREAL_VAR_NR (RENAME_VARBANK*NROF_VARSINBANK)
// bank 5: the variables of the discrimination tree (termindex.c); no term
// that the tree is asked about has a variable of this bank
#define TREE_VARBANK 5

#define NROF_WEIGHTQUEUE_ELS 200
#define TERM_ORDER_WEIGHT_LEX 1 // the term ordering coded until 2026-11: weights, then a lexicographic order without weights
#define TERM_ORDER_KBO 2        // the Knuth-Bendix ordering with the same weights and precedence
#define TERM_ORDER_LPO 3        // strategy key term_ordering "lpo": the lexicographic path ordering over the precedence
#define SOS_ORDERING_TODAY 0    // strategy key sos_ordering absent: query_focus uses the ordering only in paramodulation from the given clause
#define SOS_ORDERING_FULL 1     // "full": query_focus uses the ordering as the other strategies do
#define SOS_ORDERING_NONE 2     // "none": query_focus uses the ordering in no place
#define WR_QF_FORCE3(g) ((g)->queryfocus_strat && (g)->sos_ordering!=SOS_ORDERING_FULL) // the places where query_focus sets 3 or leaves out a test
#define KBO_WEIGHTS_EQUAL 0        // strategy key kbo_weights "equal": every symbol, constant and variable 10
#define KBO_WEIGHTS_INVFREQRANK 1  // "invfreqrank" (E): a function symbol by the rank of its frequency, a constant and a variable 1 (times 10)
#define KBO_WEIGHTS_PRECEDENCE 2   // "precedence" (Vampire -kws precedence): the place of the symbol in the precedence (from 1), times 10
#define KBO_PREC_FIELDS_GINT 0     // strategy key kbo_precedence "fields_gint": fewer fields is smaller, then the larger gint is smaller
#define KBO_PREC_INVFREQ 1         // "invfreq" (E): a symbol with more occurrences is smaller; then the arity, then the first occurrence
#define KBO_PREC_INVFREQCONSTMIN 2 // "invfreqconstmin" (E): as invfreq, but the constants below all other symbols
#define KBO_PREC_ARITY 3           // "arity" (Vampire -sp arity, E arity): a higher arity is greater; then more occurrences smaller; then the first occurrence
#define KBO_PREC_UNARY_FIRST 4     // "unary_first" (E PUnaryFirstFreq): the constants smallest, the unary symbols greatest, the others between; then as invfreq
#define KBO_PREC_INVFREQCONJMAX 5  // "invfreqconjmax" (E PByInvFreqConjMax): the symbols of goal and assumption clauses greater; then as invfreq
#define KBO_PREC_OCCURRENCE 7      // "occurrence" (Vampire -sp occurrence): the order in which the symbols were created, a later symbol greater
#define KBO_PREC_FREQ 6            // "freq" (E PByFrequency): the constants smallest; then more occurrences greater; then the arity, the first occurrence
#define KBO_SCHEME_EQUAL 0          // strategy key kbo_scheme "equal": kbo_weights equal, kbo_precedence fields_gint
#define KBO_SCHEME_INVFREQ 1        // "invfreq": invfreqrank with invfreq, the main pair of E
#define KBO_SCHEME_INVFREQCONSTMIN 2 // "invfreqconstmin": invfreqrank with invfreqconstmin
#define KBO_SCHEME_INVFREQCONJMAX 3  // "invfreqconjmax": invfreqrank with invfreqconjmax
#define KBO_SCHEME_UNARY_FIRST 4     // "unary_first": invfreqrank with unary_first
#define KBO_SCHEME_ARITY 5           // "arity": invfreqrank with arity
#define KBO_SCHEME_PRECEDENCE 6      // "precedence": the weights precedence with the precedence invfreq
#define WR_QF_NONE(g) ((g)->queryfocus_strat && (g)->sos_ordering==SOS_ORDERING_NONE)
#define WR_PROP_ON(g) ((g)->instgen_strat || (g)->propgen_strat || (g)->ground_sat) // the tables of the grounder (Reasoner/prop.c) are in use
#define NROF_CLTERM_HASHVEC_ELS       1000000 // was 1000000
#define NROF_ACTIVE_UNIT_HASHVEC_ELS  1000000 // was 1000000
#define NROF_CLTERM_HASHNODESVEC_ELS 10000000 // 10 M used if MALLOC_HASHNODES not set

#define NROF_ATOM_OCCURRENCES_HASHVEC_ELS 1000000



#define TERMHASH_INITIAL_BUCKETSIZE 4
#define ATOMHASH_INITIAL_BUCKETSIZE 4

#define MAX_CLAUSE_LEN 1000
#define INITIAL_SORTVEC_LEN 10
#define INITIAL_CLTMPVEC_LEN 10
#define INITIAL_VARTMPVEC_LEN 10
#define INITIAL_URITMPVEC_LEN 1000

#define INITIAL_ANSWERS_LEN 1000

#define MAX_CLPRIOR 10000 // priorities differentiated in a priority queue for picking clauses
/*
#define NROF_PRIORQUEUES 4
#define GOAL_
*/

#define MALLOC_HASHNODES // if defined, use malloc for hashnodes, else alloc from g->hash_nodes
//#undef MALLOC_HASHNODES

// prop

#define NROF_PROP_VARVALS_ELS 1000000
#define NROF_PROP_CLAUSES_ELS 1000000

// /opt/lingeling/lingeling --verbose=-1 -T 1 /opt/lingeling/tst2.txt > out.txt
// s UNSATISFIABLE
// s SATISFIABLE

#define DEFAULT_PROP_SOLVER_NAME "/opt/gkc/Prop/kissat-rel-3.0.0/build/kissat"
#define DEFAULT_PROP_FILE_NAME "/tmp/gkc_prop_inXXXXXX"
#define DEFAULT_PROP_SOLVER_OUTFILE_NAME "/tmp/gkc_prop_outXXXXXX"

#define MAX_FILENAME_LEN 80

#define MAX_GUIDETEXT_LEN 500

#define SINE_K_VALUES_SIZE 10000000 // bytestring 10 mbyte

// #define SHARED_DERIVED  // if set, keep some clauses over different passes

/* ======== Structures ========== */

/** glb contains global values for requests.
* 
* requests should use a single global variable g, which
* is a pointer to glb structure.
* 
*/

typedef struct glb {
  
  void* db;             /**< mem database used as a base for offset: either kb_db or child_db here */
  void* kb_db;          /**< shared-mem knowledge base */
  void* child_db;       /**< local child db: if kb_db present, then child_db->kb_db is set to this */
  gint db_offset;       /**< offset of the db ptr */
  gint inkb;            /**< 1 if g struct is inside shared kb, 0 otherwise */
  void* kb_g;            /**< if external shared mem kb_db is present, then the g ptr inside kb_db, else NULL */ 
  void* local_db;        /** this will be set to local db in any case in rmain.c */  
  char* filename;       /**< input filename */
  char* outfilename;       /**< output filename */

  /* === shared data block === */
  
  gint initial_cl_list; /**< offset of the initial clause list in a shared db */
  gint shared_clid_next; /** next id of the clause */

  cveco clbuilt;        /**< vector containing built clauses, newest last. 0: vec len, 1: index of next unused vec elem */
  cveco clactive;      /**< vector containing active clauses, newest last.  */
  cveco clactivesubsume; /**< vector containing active clauses with metainfo for subsumption */
  
  cveco clpickstack;   /**< vector containing built clause stack to be selected as given before using queue (hyperres eg) */
  cveco clqueue;        /**< vector containing kept clauses, newest last. 0: vec len, 1: index of next unused vec elem */
  gint clqueue_given;  /**< index of next clause to be taken from clqueue */     
  gint clpickpriorqueue;  /**< priority queue for picking clauses as as given, maybe interleaved with clqueue */

  gint clpick_queues;   /**< vec of several queue structures */
  gint clpick_given;    /**< index of next queue to be taken from vec of queues */

#ifdef SHARED_DERIVED    
  cveco shared_clbuilt;   /**< vector containing shared built clauses, newest last. 0: vec len, 1: index of next unused vec elem */
  gint shared_hash_neg_groundunits; /**< shared hash structure for cutting off with negative ground unit clauses */
  gint shared_hash_pos_groundunits; /**< shared hash structure for cutting off with positive ground unit clauses */
#endif

  gint hash_neg_groundunits; /**< hash structure for cutting off with negative ground unit clauses */
  gint hash_pos_groundunits; /**< hash structure for cutting off with positive ground unit clauses */

  gint hash_neg_grounddoubles; /**< hash structure for cutting off with negative ground double clauses */
  gint hash_pos_grounddoubles; /**< hash structure for cutting off with positive ground double clauses */
  gint hash_doublepairs; /**< two-literal clauses keyed by a pair of literals, for the double cut (64-bit hash builds) */
  gint doublepair_seq;   /**< insertion number of the next two-literal clause in hash_doublepairs */

  gint hash_neg_active_groundunits; /**< hash structure for subsuming with negative ground unit clauses in active */
  gint hash_pos_active_groundunits; /**< hash structure for subsuming with positive ground unit clauses in active */

  gint hash_atom_occurrences; /**< hash structure for atom occurrences, used for unit propagation */

  //veco clweightqueue;
  veco hash_neg_atoms;  /**< hash structure for all negative literals in active clauses inside all clauses  */
  veco hash_pos_atoms;  /**< hash structure for all positive literals in active clauses inside all clauses  */
  veco hash_neg_units;  /**< hash structure for all negative literals in unit active clauses  */
  veco hash_pos_units;  /**< hash structure for all positive literals in unit active clauses  */
  //veco hash_units;      /**< hash structure for: initialized, but not really used */
  veco hash_para_terms; /**< hash structure for paramodulating from: terms here will be unified with newly given eq clauses */
  veco hash_eq_terms;   /**< hash structure for paramodulation into: equality args here will be unified with given clause subterms */
  veco hash_rewrite_terms; /**< hash structure for left sides of rewrite rules (oriented equalities) */
 
#ifndef MALLOC_HASHNODES  
  cvec hash_nodes;      /**< area for allocating hash nodes from **/
#endif

  /* prop reasoning stuff */

  gint prop_counter; // set to the next prop integer to take: max prop var + 1
  int use_prop_constant; // normally set to 0: else 1 to use prop const for all vars
  gint prop_constant; // the constant to replace all vars for instantiation iff use_prop_constant!=0

  veco prop_hash_atoms; // hash struct for keeping ints corresponding to grounded atoms 
  veco prop_hash_clauses; // hash struct for keeping all derived clauses for equal-clause subsumption
  cveco prop_varvals; // array for assigned prop values (0 unknown, 1 true, -1 false)
  cveco prop_groundings; // array or atom / term pairs for all prop vars
  cveco prop_clauses; // array for all prop clauses worth keeping
  cveco prop_varval_clauses; // array for clauses for all assigned prop values, at same indexes

  char* prop_file_name; // file name to dump prop vars to
  char* prop_solver_name; // solver name to call
  char* prop_solver_outfile_name; // file name for solver to store the redil

  /* == local data block === */
       
  gint local_clid_next; /** next id of the clause */     
  gint proof_found;
  gptr proof_answer;
  gint proof_history;
  gint alloc_err; // set to 1 in case of alloc errors: should cancel search  
  
  vec varbanks; // 0: input (passive), 1: given clause renamed, 
                // 2: active clauses, 3: derived clauses, 
                // 4: tmp rename area (vals always UNASSIGNED, never set to other vals!)
  cvec varstack;                  

  cvec xcountedvarlist;
  cvec ycountedvarlist;
    
  //int tmp_build_weight;
  //vec tmp1_cl_vec;
  //vec tmp2_cl_vec;
  
  vec tmp_litinf_vec;  // used by subsumption and by prop instantiation
  vec tmp_hardnessinf_vec; // used by hardness calc
  vec tmp_resolvability_vec; // used for resolvability of literals
  vec tmp_sort_vec; // used for sorting the initial clause list

  cvec given_termbuf;
  cvec simplified_termbuf;
  cvec derived_termbuf;    
  cvec queue_termbuf;
  cvec hyper_termbuf;
  cvec active_termbuf;

  cvec cut_clvec; // used for storing cutters of a derived clause
  cvec rewrite_clvec; // used for storing rewriters of a clause
  cvec hyper_queue; // storing partially derived clauses during hyperres for picking as given
  cvec answers; // storing answer/proof pairs
  char* sine_k_values; // k-values bytestring indexed by clause id: each byte contains k 
  gint sine_k_bytes; // length of sine_k_values bytestring
  char* backsubsume_values;
  gint backsubsume_bytes; //
  char* sine_uri_k_values; // k-values bytestring indexed by uri id: each byte contains k 
  gint sine_uri_k_bytes; // length of sine_uri_k_values bytestring


  cvec tmp_clinfo; // used for storing additional clause info while ordering for knuth-bendix
  cvec tmp_varinfo; // used for storing additional var info while ordering for knuth-bendix 
  cvec tmp_uriinfo; // used for storing uri info in a clause while doing sine

  /* parser configuration */
  
  int parse_caps_as_var;
  int parse_question_as_var;
  int parse_newpred_strat; // introduce new predicates during distribution phase of clausification?
  int store_fof_skolem_steps; 
  int store_fof_source; 

  /* parser temporary vars set by parser */

  int parse_is_included_file;
  char* parse_skolem_prefix;  
  //int parse_skolem_nr; // moved to dballoc.h
  char* parse_newpred_prefix; 
  //int int parse_newpred_nr; // moved to dballoc.h
  char* parse_errmsg;
  int parse_errflag;
  
  /* unification/matching configuration */
  
  int unify_samelen;      // 1 if unifiable terms need not have same length, 0 otherwise
  int unify_maxuseterms;  // max nr of rec elems unified one after another: t1,t2,t3 gives 3
                          // 0 if no limit 
  int unify_firstuseterm; // rec pos where we start to unify 
  int unify_funpos;       // rec pos of a fun/pred uri
  int unify_funarg1pos;   // rec pos of a fun/pred first arg
  int unify_funarg2pos;   // rec pos of a fun/pred second arg
  int unify_footerlen;    // obligatory amount of unused gints to add to end of each created term 
  
  /* strategy selection */
  
  //int max_forks;
  int sine_strat; // 0 if none, 1 if weak, 2 if strong
  int sine_strat_used; // 0 if not actually used, 1 if used: set automatically by analyze if sine_strat!=0
  int sine_order_strat; // 0 if none, 1 if on
  int required_answer_nr;
  int pick_given_queue_ratio;
  int pick_given_queue_ratio_counter;
  int next_pick_given_queue_block_nr;

  int cl_depth_penalty;
  int cl_length_penalty;
  int var_weight;
  int repeat_var_weight;
  int atom_poseq_penalty;
  int use_max_ground_weight;
  int use_max_weight;  

  int cl_maxkeep_weightlimit;
  int cl_maxkeep_sizelimit;
  int cl_maxkeep_depthlimit;
  int cl_maxkeep_lengthlimit;

  int cl_pick_queue_strategy; // how to spread clauses between different queues: 0 
                              // 0: one only,
                              // 1: exactly as marked, 
                              // 2: make non-included axioms assumptions and positive conjecture part assumptions
                              // 3: only fully negative clauses of goal made goal and no assumptions (ie made axioms)

  int use_hornpref;
  int use_posweightdoublepref;
  int use_negweightdoublepref;

  /* dynamically changed limits */

  int max_run_seconds;
  int max_seconds;
  int max_run_dseconds;
  int max_dseconds;
  int max_given; // stop a run after this many given clauses, 0: no limit
  int queue_weight_bound; // experimental: with queue_weight_limit, drop a clause before its build by a lower bound of its weight
  int queue_weight_limit; // experimental weight limit per queue block: 0 off, 1 estimate from all picks, 2 from the recent picks, 3 as 2 but no unit is dropped, 4 as 3 and no two-literal clause, limit drops count in avg_kept_weight
  int eq_side_weight; // strategy key eq_side_weight M: an equality atom weighs w(=) + M*max(wl,wr) + min(wl,wr); 1: the sum of the sides, the default
  int eq_rule_div; // strategy key eq_rule_div: the divisor of the weight of an oriented positive unit equation: 4 (two halvings, the default), 2 (one halving after the penalties) or 1 (none)
  int cl_keep_weightlimit;
  int cl_keep_sizelimit;
  int cl_keep_depthlimit;
  int cl_keep_lengthlimit;
  
  int reverse_clauselist_strat; // initially reverse clause list, do not sort (only for non-query)
  int conj_sym_weight; // >10: a query symbol weighs 100/conj_sym_weight in place of 10 (Reasoner/conjweight.c)
  int eqp_unfold; // the run key eq_unfold: 0 off, 1 or 2 the clause list unfolded before the forks (Reasoner/eqpreproc.c)
  int eqp_flatten; // the run key flatten_goal: 0 off, 1 the goal definitions added, 2 also the goal clauses folded (Reasoner/eqpreproc.c)
  int eqp_ineq_split; // the run key ineq_split: 0 off, K>0 a ground goal s != t with a side of at least K symbols split into p(t) and -p(s) (Reasoner/eqpreproc.c)
  int queryfocus_strat;
  int queryfocusneg_strat;
  int unit_resulting_resolution;
  int urr_suppress; // 1 without binary resolution, 2 also without paramodulation
  int urr_search; // 1 Horn and dual-Horn heads, 2 one match when bindings cannot differ
  int urr_equality; // 1 syntactic equality axioms, 2 native symmetric matching
  int urr_budget; // 0 uses the standard per-activation candidate bound
  int urr_width; // 0 uses the standard nucleus width bound
  vec urr_index[2][2];  // unit or nucleus, then polarity

  int hyperres_strat;
  int relaxed_hyperres_strat;
  int goalweight_normal_strat; // if 1, normal initial weights are applied, else special low weights
  int unit_active_strat;    // if 1, make all units active for sos strategies
  int weightorder_strat;          // clause ordering for resolvability of literals
  int negpref_strat;          // clause ordering for resolvability of literals
  int pospref_strat;          // clause ordering for resolvability of literals
  int knuthbendixpref_strat;  // clause ordering for resolvability of literals
  int hardnesspref_strat;     // clause ordering for resolvability of literals
  int res_shortarglen_limit; // max non-ans len of the shortest res argument (generalization of unit)
  int res_arglen_limit; // if non-zero, do not resolve upon longer clauses and do not ever para
  int res_strict_arglen_limit; // if non-zero,  do para on units if res_arglen_limit<2
  int posunitpara_strat;
  int rewrite_only_strat; // if non-zero, do not store para terms: only store demodulators
  int instgen_strat;
  int propgen_strat;
  int ground_sat;           // strategy key ground_sat: the share of the time slice (percent) for the ground step with PicoSAT (Reasoner/groundsat.c); 0 off
  int ground_sat_min_slice; // strategy key ground_sat_min_slice: no ground step in a run whose slice is shorter (tenths of a second); 0: every run
  int ground_sat_clauses;   // strategy key ground_sat_clauses: the most ground clauses of one run (a cap of the grounding)
  int ground_sat_decisions; // strategy key ground_sat_decisions: the decision limit of the solver in one step
  void* ground_sat_state;   // the state of the ground step (Reasoner/groundsat.c), or NULL
  int ground_sat_done;      // 1 when the ground step of this run has run
  gint* prop_subst;         // the grounder (Reasoner/prop.c): a constant per variable of the clause (see prop_subst_vars), or NULL: g->prop_constant for every variable
  int prop_subst_len;       // the entries of prop_subst
  int* prop_subst_vars;     // the variable numbers of the entries of prop_subst (prop_subst[i] is the constant of the variable prop_subst_vars[i])
  int ground_inst_l;        // strategy key ground_inst_l: the constants of the variable of a clause with one variable (several instances per clause)
  int ground_inst_l1;       // strategy key ground_inst_l1: two variables: the constants of the variable in more literals
  int ground_inst_l2;       // strategy key ground_inst_l2: two variables: the constants of the other variable
  int ground_inst_lk;       // strategy key ground_inst_lk: three and more variables: the constants of each variable
  int ground_inst_cap;      // strategy key ground_inst_cap: the most ground instances of one clause
  int ground_const_order;   // strategy key ground_const_order: GROUND_ORDER_* (Reasoner/prop.h)
  gint* ground_consts;      // the ordered list of constants of the run (Reasoner/prop.c), or NULL
  int ground_nconsts;       // the entries of ground_consts
  gint ground_subst_symbol; // the symbol of the term that records a substitution of several constants in a history
  gint prop_subst_term;    // the grounder: the term of the substitution for the history of an instance (a constant or a $subst term), or 0: g->prop_constant
  int ground_inst_kind;     // strategy key ground_inst_kind: 1 the limits ground_inst_* by the kind of a clause
  int ground_inst_budget[5]; // strategy key ground_inst_budget: the ground instances of one clause by its kind (question, assumption, other input, active, passive); 0 none
  int ground_inst_budget_on; // 1 when the key ground_inst_budget is given
  int ground_kind;          // the kind of the clause the caller grounds (GROUND_KIND_*), or -1: from its history
  int ground_stages;        // strategy key ground_stages: 1 the instances by stages of the largest index, until ground_sat_clauses
  int ground_stage_now;     // the stage being made (0: the instance of a new clause)
  gint* ground_sources;     // ground_stages: the clauses grounded so far (pointers as gint), for the later stages
  int ground_nsources;      // the entries of ground_sources
  int ground_capsources;    // the size of ground_sources
  int* ground_clset;        // the key ground_sat: a hash set of the ground clauses of the run (indexes of prop_clauses), or NULL
  int ground_clset_slots;   // the size of ground_clset
  int ground_clset_n;       // the entries of ground_clset
  int ground_split;         // strategy key ground_split: 1 a clause of three and more variables is split before grounding (non-ground splitting)
  int stat_ground_splits;   // the splits made by ground_split
  int ground_const_pos;     // strategy key ground_const_pos: 1 the constants of a variable restricted by its argument places
  void* ground_pos_table;   // ground_const_pos: the constants at each argument place of the input (Reasoner/prop.c), or NULL
  int stat_ground_pos_restricted; // ground_const_pos: the variables whose constants were restricted by their places
  int ground_pure;          // strategy key ground_pure: 1 the repeated pure-literal filter on the ground clauses, units first
  int stat_ground_pure_removed;   // ground_pure: the ground clauses left out by the filter in the last solve
  int stat_ground_sat_input_proofs; // the ground step: a proof at the check of the input clauses
  int stat_ground_sat_run_proofs;   // the ground step: a proof at the end of the run
  int stat_ground_sat_unknown;      // the ground step: solves that reached the decision limit
  int stat_ground_sat_share_stops;  // the ground step: the search stopped for the share of the slice
  int stat_ground_sat_input_timeouts; // the grounding of the check of the input clauses stopped at its deadline
  int stat_ground_max_vars;    // the most variables of a clause grounded with several instances (after ground_split: of a piece)
  int ground_sat_max_len;      // strategy key ground_sat_max_len: a clause with more literals is not grounded (default GROUND_SAT_MAX_LEN, 30)
  int stat_ground_sat_skipped_len; // the instances not made for the length limit ground_sat_max_len
  int ground_sat_slice;        // strategy key ground_sat_slice: the propagations of one slice of a solve with a deadline (0: the default, 2 million)
  int ground_match_steps;      // strategy key ground_match_steps: ground_match 6, the most steps of the join for one clause and round
  int ground_trig_noskolem;    // strategy key ground_trig_noskolem: 1: a term with a Skolem function is a trigger only when the other terms leave a variable uncovered; 2: the same for a term with a symbol of no ground term (decided in each round)
  int ground_trig_multi;       // strategy key ground_trig_multi: 1: a clause with single triggers also takes the multi-trigger of its other terms
  int ground_trig_order;       // strategy key ground_trig_order: 1: the terms of a multi-trigger by the most new variables first, not by the order of the literals
  int ground_seed_ground_only; // strategy key ground_seed_ground_only: 1: the check of the input clauses grounds only the ground input clauses; a clause with variables gets its instances from the matching
  int stat_ground_eq_res_lits; // ground_eq_res: the literals removed in the copies that the check reads
  int ground_reach_depth;       // strategy key ground_reach_depth: ground_match 7 with function symbols: 0 does nothing on a clause with a function symbol; N>0: an atom whose terms are deeper than N is not reachable
  int ground_match_new_only;   // strategy key ground_match_new_only: 1: the budget of a clause in a round of the matching counts the new instances only; the instances tried are bounded by ground_match_steps (if set) or 16 times the budget
  int ground_check_reverse;    // strategy key ground_check_reverse: 1: the check of the input clauses reads the clause list from its end (its seed and the sources of the matching); a run of the block of ground_block
  int ground_sat_phase;        // test key ground_sat_phase: PicoSAT's default phase (0 false, 1 true, 2 Jeroslow-Wang, 3 random); -1 PicoSAT's own default
  int ground_trig_free;        // strategy key ground_trig_free: 1: a variable in no trigger term takes the constants of the list (else the clause gets no instance)
  int ground_check_all;        // test key ground_check_all: 1: a check run (ground_check_run) that finds a proof prints its line and ends without the result of a proof, so the next run follows
  int ground_check_run;        // strategy key ground_check_run: 1: the run is a check of the input clauses only (in this run and process, no search, from a clean state)
  int ground_eq_res;           // strategy key ground_eq_res: 1: the check of the input clauses reads copies of the input clauses after equality resolution with deletion; the search keeps its clauses
  long stat_ground_match_steps; // the steps of the trigger joins modulo the classes (values 5 and 6)
  int stat_ground_sat_slices;  // the calls of the solver made by solves with a deadline
  int stat_ground_sat_ms;           // the ground step: the CPU time of the steps of the run (milliseconds)
  int stat_ground_sat_resolves;     // the ground step: solves again with a ten times larger decision limit
  int ground_sat_exp;       // strategy key ground_sat_exp: 1 the experiment mode of the ground step (the search a whole slice of N s, then the grounding at most N s, then the solver at most N s)
  int ground_exp_grounding; // the experiment mode: 1 while the grounding of the step runs (no ground clause during the search)
  int stat_ground_exp_ground_ms;    // the experiment mode: the time of the grounding (milliseconds)
  int stat_ground_exp_ground_limit; // the experiment mode: 1 when the grounding ended at its limit
  int stat_ground_exp_solve_ms;     // the experiment mode: the time of the solver (milliseconds)
  int stat_ground_exp_solve_limit;  // the experiment mode: 1 when the solver ended at its limit without an answer
  int back_subsume;
  int forward_subsume_derived;
  int propagate;
  int use_equality_strat; // general strategy
  int use_equality; // current principle
  int use_comp_funs_strat; // general strategy
  int use_comp_funs; // current principle
  int use_comp_arithmetic; // current principle for arithmetic
  int arith_instantiation; // 0 off, 1 conservative, 2 stronger
  int arith_inst_max_vars;
  int arith_inst_candidate_limit;
  int arith_inst_probe_limit;
  int arith_inst_keep_limit;
  int arith_inst_depth_limit;
  int arith_inst_global_limit;
  unsigned int arith_inst_explicit_mask;
  int have_nonground_arithmetic;
  int use_rewrite_terms_strat; // general strategy
  int have_rewrite_terms; // observation  
  int use_strong_unit_cutoff; 
  int strong_cut_strat; // strategy key strong_cut: -1 absent (the rule of max_seconds and max_dseconds), 0 off, 1 on
  int unit_variant_hash; // strategy key unit_variant_hash: 1 the unit tables hash with per-literal variable numbers and test a variant
  int use_strong_duplicates; // iff 1, then unique var based duplicate removal
  int prohibit_nested_para;  
  int prohibit_unordered_para;
  int prohibit_deep_para;


  int max_proofs;
  int store_history;
  int endgame_mode; 

  /*  printout configuration */
  

  int print_flag;
  int print_json;
  int print_tptp;
  int print_clauses_json;
  int print_clauses_tptp;
  int print_proof_tptp;
  int print_level_flag;
  int print_derived;
  int print_clause_history;
  int print_history_extra;  
  int print_fof_conversion_proof;
  
  int parser_print_level;
  int print_initial_parser_result;
  int print_generic_parser_result;
  
  int print_initial_active_list;
  int print_initial_passive_list;
  
  int print_given_interval_trace;
  int print_initial_given_cl;
  int print_final_given_cl;
  int print_active_cl;
  int print_litterm_selection;
  int print_partial_derived_cl;
  int print_derived_cl;
  int print_derived_subsumed_cl;
  int print_derived_precut_cl;
  
  int print_clause_detaillevel;
  int print_runs;
  int print_stats;
  int print_datastructs;
  int print_sine;
  
  /* tmp variables */
  
  gint* tmp_unify_vc;       // var count in unification
  gint  tmp_unify_occcheck; // occcheck necessity in unification (changes)
  gint  tmp_unify_do_occcheck;
  gint  tmp_rewrites; // count of rewrites during one clause simplification
  char* tmp_printbuf; // temporary buffer for printing, malloced as needed
  int arith_inst_probe_active;
  int tmp_arithinst_calc_count;
  int tmp_arithinst_deleted_lits;
  int tmp_arithinst_tautology;

  int arith_inst_global_candidate_count;
  wr_arith_value arith_inst_global_candidates[WR_ARITH_MAX_GLOBAL_VALUES];
  wr_arith_cache_entry* arith_inst_cache;
  int arith_inst_cache_size;
  int arith_inst_cache_saturated;

  /* build control: changed in code */
  
  int  build_rewrite; // current switch: to rewrite or not during building
  gint build_subst;    // subst var values into vars
  gint build_calc;     // do fun and pred calculations
  gint build_dcopy;    // copy nonimmediate data (vs return ptr)
  gptr build_buffer;   // build everything into tmp buffer (vs main area)
                       // points to NULL or given_termbuf, derived_termbuf etc
  
  gint build_rename;   // do var renaming
  gint build_rename_maxseenvnr; // tmp var for var renaming
  gint build_rename_vc;    // tmp var for var renaming
  gptr build_rename_bank;  // points to bank of created vars
  gint build_rename_banknr; // nr of bank of created vars  

  /* statistics */
  
  int stat_wr_mallocs;
  int stat_wr_callocs;
  int stat_wr_reallocs;
  int stat_wr_frees;
  gint stat_wr_malloc_bytes;
  gint stat_wr_calloc_bytes;
  gint stat_wr_realloc_bytes;
  gint stat_wr_realloc_freebytes;
  
  int stat_built_cl;
  int stat_derived_cl;
  int stat_derived_partial_hyper_cl;
  int stat_binres_derived_cl;
  int stat_instgen_derived_cl;
  int stat_instgen_solves;     // instgen 3: the solver calls during the search
  int stat_instgen_reselected; // instgen 3: active clauses whose selected literal became false in a new model and got a new one
  int instgen_dismatch;        // strategy key instgen_dismatch: 1 dismatching constraints of the Inst-Gen instances (as iProver)
  int instgen_runs;            // strategy key instgen_runs: k>1 the instgen keys only in the runs 0, k, 2k, ... (a test switch)
  int instgen_group;           // strategy key instgen_group: 1 the given clause gets one instance per distinct partner literal of a pass
  int instgen_drop_replaced;   // strategy key instgen_drop_replaced: 1 a re-selected clause's old record is no partner any more
  int stat_instgen_group_skipped; // the instances of the given clause not made for a partner literal met in the pass
  int stat_instgen_replaced_skipped; // the partners skipped as old records of re-selected clauses
  int stat_instgen_dismatch_blocked; // the instances blocked by a dismatching constraint
  int stat_instgen_dismatch_stored;  // the dismatching constraints stored
  gint ig5_clpick_queues;     // instgen 5: the pick queues of the resolvents, factors and paramodulants (the instances and the input clauses are in clpick_queues)
  int ig5_block_nr;           // instgen 5: the block of the next pick from ig5_clpick_queues
  int instgen_ratio;          // strategy key instgen_ratio: instgen 5 gives k clauses of clpick_queues for each clause of ig5_clpick_queues (default 1)
  int ig5_ratio_counter;      // instgen 5: the picks from clpick_queues since the last pick from ig5_clpick_queues
  int stat_ig5_given_inst;    // instgen 5: the given clauses from clpick_queues
  int stat_ig5_given_res;     // instgen 5: the given clauses from ig5_clpick_queues
  int ground_match;             // strategy key ground_match: the matching rounds of the experiment mode (1 one literal, 2 all but one, 3 all literals against the ground atoms; 4 triggers against the ground terms; 7 the negative literals against the reachable atoms)
  int stat_ground_match_rounds;  // the matching rounds
  int stat_ground_reach_capped;  // ground_match 7: the matches whose variables in no negative literal had too many tuples (no instance)
  int stat_ground_reach_atoms;   // ground_match 7: the reachable atoms (with a positive sign in the ground set)
  int stat_ground_reach_deep;    // ground_match 7 with ground_reach_depth: the atoms with a positive sign deeper than the bound (not reachable)
  int stat_ground_match_made;    // the instances made by the matching rounds
  int stat_ground_match_matches; // the matches of a literal or a trigger with a new ground atom or term
  int ground_cc;               // strategy key ground_cc: 1 congruence closure on the model of the ground solver
  int ground_cc_conflicts;     // strategy key ground_cc_conflicts: the most conflict clauses from one model (default 1000)
  int stat_ground_cc_solves;   // the solves after conflict clauses of the closure
  int stat_ground_cc_conflicts; // the conflict clauses of the closure
  int stat_ground_cc_ms;       // the time of the closure loop (milliseconds)
  int stat_ground_cc_closure_ms; // the time of the closures alone (milliseconds); the rest of stat_ground_cc_ms is the solver
  int ground_cc_check;         // strategy key ground_cc_check: 1 compares each closure with a naive closure (a test)
  int stat_ground_cc_checks;   // the closures compared
  int stat_ground_cc_check_diff; // the sum of the differences of the class counts (0: no difference)
  int ground_sat_input_ms;     // strategy key ground_sat_input_ms: the time of the check of the input clauses (milliseconds; 0: the share of the first run)
  int ground_sat_in_input;     // 1 while the check of the input clauses runs
  int ground_sat_input_only;   // strategy key ground_sat_input_only: 1 only the check of the input clauses (the runs neither ground nor make the step)
  long ground_sat_input_deadline; // the deadline of the check of the input clauses (clock())
  int stat_arithinst_clauses_scanned;
  int stat_arithinst_frontiers;
  int stat_arithinst_candidates;
  int stat_arithinst_probes;
  int stat_arithinst_calculated;
  int stat_arithinst_rejected_no_progress;
  int stat_arithinst_rejected_tautology;
  int stat_arithinst_rejected_cache;
  int stat_arithinst_rejected_budget;
  int stat_arithinst_truncated;
  int stat_arithinst_kept;
  int stat_arithinst_proofs;
  int stat_prop_inst_derived_cl;
  int stat_ground_sat_steps;      // ground steps with PicoSAT
  int stat_ground_sat_given;      // ground clauses given to PicoSAT
  int stat_ground_sat_skipped;    // ground clauses not made: the cap ground_sat_clauses
  int stat_ground_sat_repeated;   // ground clauses dropped: the same ground clause was made before
  int stat_ground_inst_qa;        // ground clauses made from input clauses of the question or an assumption
  int stat_ground_inst_input;     // ground clauses made from other input clauses
  int stat_ground_inst_active;    // ground clauses made from given (active) clauses
  int stat_ground_inst_passive;   // ground clauses made from kept clauses (passive)
  int stat_propagated_derived_cl;
  int stat_factor_derived_cl;
  int stat_para_derived_cl;
  int stat_kept_cl;
  int stat_made_rewriters;
  
  long stat_urr_candidates;
  long stat_urr_unit;
  long stat_urr_empty;
  long stat_urr_budget;
  int stat_hyperres_partial_cl;
  int stat_tautologies_discarded;
  int stat_weight_discarded_building;
  int stat_weight_discarded_cl;
  int stat_internlimit_discarded_cl;
  int stat_derived_overflow_dropped; // derived clauses dropped: did not fit into derived_termbuf
  int stat_queue_limit_dropped; // derived clauses dropped by the weight limit of their queue block
  int stat_queue_bound_dropped; // derived clauses dropped before their build by queue_weight_bound
  int derived_build_active;  // 1 while a wr_process_*_result builds its half-built clause
  int derived_build_overflow; // 1 when derived_termbuf overflowed during that build
  int derived_overflow_timeout; // 1 when the time limit passed at a drop: derivation stops
  gint* lithash_atoms; // atoms of the current derived clause whose literal hash is known
  gint* lithash_vals;  // their hashes, computed once in wr_derived_cl_cut_and_subsume
  gint* lithash_final; // the hashes by literal position of the final clause
  int lithash_n;       // number of pairs in lithash_atoms and lithash_vals
  int lithash_size;    // capacity of the three arrays
  int early_weight_known; // 1 when early_weight holds the weight values of the current clause
  int early_weight[4];    // weight, size, depth and length from the early weight check
  int stat_internlimit_discarded_para;
  gint hash_eq_varsides;   // the variable sides of the active positive equations (X = t, X not in t; X = Y): a hash list of one bucket, or 0
  long stat_varside_filed;      // variable sides filed for paramodulation into the given clause
  long stat_varside_tried;      // steps from a variable side tried (a unification made)
  long stat_varside_skip_lit;   // variable sides left out: the variable occurs in another literal of its clause
  long stat_varside_skip_order; // steps from a variable side left out: the instance of the variable is the smaller side
  long stat_varside_steps;      // steps from a variable side made (the results built)
  long stat_varside_given;      // variable sides of given clauses used for paramodulation into the active clauses
  gint para_terms_buckets;      // a cvec of the numbers of the buckets of hash_para_terms that have an entry, or 0
  int stat_given_candidates;
  int stat_given_candidates_hyper;
  int stat_given_candidates_at_endgame; 
  int stat_given_used;  
  int stat_given_used_at_endgame; 
  int stat_simplified;
  int stat_simplified_given;
  int stat_simplified_derived;
  int stat_backward_subsumed;
  int stat_propagated_subsumed;
  int stat_forward_subsumed;
  long stat_given_subsumed;     // picked clauses dropped as subsumed by an active clause
  int stat_derived_cut;
  int stat_derived_rewritten;
  int stat_clsubs_attempted;
  gint stat_clsubs_top_meta_attempted;
  gint stat_clsubs_top_meta_failed;
  gint stat_clsubs_top_meta_nonpref_attempted;
  gint stat_clsubs_top_meta_nonpref_succeeded;
  gint stat_clsubs_top_meta_pref_attempted;
  gint stat_clsubs_top_meta_pref_succeeded;
  gint stat_clsubs_top_meta_pref1_succeeded;
  gint stat_clsubs_top_meta_pref2_succeeded;
  gint stat_clsubs_top_meta_pref3_succeeded;  
  int stat_clsubs_meta_attempted;
  int stat_clsubs_meta_failed;
  int stat_clsubs_predsymbs_attempted;
  int stat_clsubs_unit_attempted;
  int stat_clsubs_full_attempted;
  int stat_clsubs_fact_groundunit_found;
  int stat_clsubs_rule_groundunit_found;
  int stat_forwardsubs_attempted;
  int stat_lit_hash_added;
  int stat_lit_hash_computed;
  int stat_lit_hash_match_found;
  int stat_lit_hash_match_miss;
  int stat_prop_hash_match_miss;
  int stat_lit_hash_cut_ok;  
  int stat_lit_strong_cut_ok;
  int stat_lit_hash_subsume_ok;
  int stat_atom_hash_added;
  int stat_atom_hash_computed;
  int stat_atom_hash_match_found;
  int stat_atom_hash_match_miss;
  
  int log_level;

  int tmp1;
  int tmp2;
  int tmp3;
  int tmp4;
  int tmp5;

  int tmp6;
  int tmp7;
  int tmp8;
  int tmp9;

  /* input clause set analysis */

  int in_has_fof;
  int in_has_nonground_arithmetic;

  int in_clause_count;
  int in_rule_clause_count;
  int in_fact_clause_count;
  int in_answer_clause_count;
  int in_ground_clause_count;
  int in_unit_clause_count;
  int in_horn_clause_count;
  int in_pos_clause_count;
  int in_neg_clause_count;
  int in_poseq_clause_count;
  int in_negeq_clause_count;
  int in_unitposeq_clause_count;
  int in_chain_clause_count;
  int in_min_length;
  int in_max_length;
  int in_min_depth;
  int in_max_depth;
  int in_min_size;
  int in_max_size;
  int in_min_vars;
  int in_max_vars;
  float in_average_length;
  float in_average_depth;
  int in_predicate_count;
  int in_funsymb_count;
  int in_extaxiom_count;
  int in_axiom_count;
  int in_assumption_count;
  int in_goal_count;
  int in_neg_goal_count;
  int in_pos_goal_count;
  int in_posunit_goal_count;
  int in_max_const_ucount;
  gint in_max_occ_const;

  int sin_clause_count;
  int sin_rule_clause_count;
  int sin_fact_clause_count;
  int sin_answer_clause_count;
  int sin_ground_clause_count;
  int sin_unit_clause_count;
  int sin_horn_clause_count;
  int sin_pos_clause_count;
  int sin_neg_clause_count;
  int sin_poseq_clause_count;
  int sin_negeq_clause_count;
  int sin_unitposeq_clause_count;
  int sin_chain_clause_count;
  int sin_min_length;
  int sin_max_length;
  int sin_min_depth;
  int sin_max_depth;
  int sin_min_size;
  int sin_max_size;
  int sin_min_vars;
  int sin_max_vars;
  float sin_average_length;
  float sin_average_depth;
  int sin_predicate_count;
  int sin_funsymb_count;
  int sin_extaxiom_count;
  int sin_axiom_count;
  int sin_assumption_count;
  int sin_goal_count;
  int sin_neg_goal_count;
  int sin_pos_goal_count;
  int sin_posunit_goal_count;
  int sin_max_const_ucount;
  gint sin_max_occ_const;
  int sin_has_nonground_arithmetic;

  /* run averages and measures */
  
  int current_run_nr;
  int current_fork_nr;
  double avg_kept_weight;
  float passed_ratio;
  int qwl_active;          // 1 when qwl_weight and qwl_fifo_reach hold limits
  int qwl_weight[4];       // weight limit of each queue block, -1: none
  gint qwl_fifo_reach[4];  // first-in positions below this are reached
  gint qwl_next_update;    // pick count of the next computation of the limits
  double* qwl_samples;     // ring of (run seconds, picks) pairs for the recent pick rate, or NULL
  int qwl_nsamples;        // pairs in qwl_samples
  int qwl_sample_next;     // next pair to write in qwl_samples
  double qwl_first_pick_time; // run seconds at the first pick, -1 before it
  void* qwb_cache;         // literal weights of the parent clauses for queue_weight_bound, or NULL
  void* fsi_index;         // index of clactivesubsume for the forward subsumption of the picked clause, or NULL
  void* sci_index;         // index of the stored units for the strong cut, NULL, or 1 after a failed allocation
  clock_t allruns_start_clock;
  //clock_t allruns_end_clock;
  clock_t run_start_clock;
  //clock_t run_end_clock;  
  char guidetext[MAX_GUIDETEXT_LEN];

  /* unit propagation; at the end of the struct, so that the
     offsets of the fields above stay as before */
  int unit_propagate; // strategy key unit_propagate: 0 off, 1 cut two-literal clauses, 2 cut all clauses
  int unit_backsubsume; // strategy key unit_backsubsume: 1 a kept unit makes clauses with an equal literal of the same sign unusable
  int stat_up_cut; // unit propagation: clauses cut
  int stat_up_derived; // unit propagation: shorter clauses built
  int stat_up_backsubsumed; // unit propagation: clauses made unusable by backward subsumption
  void* up_index;          // tables of unit propagation, or NULL
  int para_into_ordered;   // strategy key para_into_ordered: 1 the ordering test after the substitution also for paramodulation into the given clause; 2 also the test of the "into" literal, both directions; 3 as 2, without the test of the "into" literal when it is a ground negative equation of a unit clause
  long stat_para_from_order_skip; // para_into_ordered: steps into the given clause left out by the test of the "from" side
  long stat_para_lit_order_skip;  // para_into_ordered 2: steps left out by the test of the "into" literal
  long stat_ground_neg_unit_eq_kept; // para_into_ordered 3: kept derived clauses that are ground negative unit equations
  long stat_para_lit_exempt; // para_into_ordered 3: steps into a ground negative unit equation made without the test of the "into" literal
  long stat_para_lit_exempt_new; // para_into_ordered 3: of these, the steps that the test would have left out
  int deriv_depth_weight; // strategy key deriv_depth_weight W: the pick weight of a derived clause gets W times its derivation depth; 0 off
  long stat_deriv_depth_sum; // deriv_depth_weight: the sum of the derivation depths of the kept derived clauses
  long stat_deriv_depth_max; // deriv_depth_weight: the largest derivation depth of a kept derived clause
  void* dmi_index;         // index of the demodulators of hash_rewrite_terms, NULL, or 1 after a failed allocation
  int avatar;
  struct wr_avatar_state* avatar_state;
  int avatar_split_keep;   // strategy key avatar_split_keep: 1 a clause is split when it is kept (input clauses too), not only at its pick
  int avatar_cond_reduce;  // strategy key avatar_cond_reduce: 1 a cut or rewrite by a clause outside the support gives the result the joined support
  int avatar_kept_reduce;  // strategy key avatar_kept_reduce: 1 a kept clause reduces before its pick
  int avatar_simp;         // strategy key avatar_simp: bits 1 matched unit cut and unit subsumption, 2 double cut, 4 unit-resulting resolution
  int avatar_min_model;    // strategy key avatar_min_model: 1 a component that the SAT model makes true is asserted only when a SAT clause needs it
  int clause_split_ground; // strategy key clause_split_ground: 1 with clause_split, a clause with one part that is not ground and at least one ground literal also splits
  int clause_split;        // strategy key clause_split: 1 an input clause with two or more parts that share no variable becomes a clause of names and the definitions of the parts, 2 also a kept derived clause, 3 the input clauses and the picked clause
  int demod_unoriented;    // strategy key demod_unoriented: 1 unorientable unit equations rewrite with their oriented instances
  gint hash_rewrite_terms_u; // demod_unoriented: the hash list of the sides of unorientable equations (the nodes of the tree), or 0
  void* dmu_index;         // demod_unoriented: the tree of the sides of unorientable equations, NULL, or 1 after a failure
  gptr dmu_perm;           // demod_unoriented: the set of the hash-list nodes of permutation equations, or NULL
  gint dmu_perm_n;         // demod_unoriented: the nodes in dmu_perm
  long stat_dmu_filed;     // demod_unoriented: sides of unorientable equations filed in their tree
  long stat_dmu_tests;     // demod_unoriented: matches whose instance was tested with the ordering
  long stat_dmu_rewrites;  // demod_unoriented: rewrites with an oriented instance
  int ground_join;         // strategy key ground_join: 0 off, 1 a picked positive unit equation that is ground joinable is discarded, 2 also a derived one before it is kept
  int gj_active;           // ground_join: 1 during a test (the tree of unorientable equations is then used), else 0
  void* gj_ranks;          // ground_join: the order of the variables of the tested instance (gj_ranks_t), NULL outside a test
  gint gj_top_x;           // ground_join: the side whose top lookup has the condition of the test, or 0
  gint gj_top_v;           // ground_join: the other side of the tested instance
  int gj_top_vgu;          // ground_join: 1 when gj_top_v is greater than gj_top_x under the order
  int gj_top_check;        // ground_join: 1 during the top lookup of gj_top_x
  gint gj_top_orig;        // ground_join: the side of the tested equation before equal variables were merged
  int gj_have_dmu;         // ground_join: 1 when an unorientable equation was filed in dmu_index
  int gj_overflow;         // ground_join: 1 when the buffer of the test was full
  cvec gj_termbuf;         // ground_join: the buffer of the instances and normal forms of a test, or NULL
  long stat_gj_tests;      // ground_join: equations tested
  long stat_gj_tests_keep; // ground_join: of these, derived equations before the keep
  long stat_gj_discarded_pick; // ground_join: picked equations discarded
  long stat_gj_discarded_keep; // ground_join: derived equations discarded before the keep
  long stat_gj_discarded_bd; // ground_join: of the discards before the keep, rewritten forms of back_demod
  long stat_gj_orders;     // ground_join: orders of the variables tried
  long stat_gj_steps;      // ground_join: rewrite steps of the tests
  long stat_gj_skipped;    // ground_join: equations over the limit of variables or symbols
  long stat_gj_budget;     // ground_join: tests ended by the step budget
  long stat_gj_bound;      // ground_join: tests not run: a variable of the equation was bound or the variable stack not empty
  long stat_gj_norank;     // ground_join: comparisons that met a variable without a rank
  long stat_gj_incomplete; // ground_join: comparisons under ranks that a full variable list or an LPO cap ended as incomparable
  long stat_gj_dmu_rewrites; // ground_join: rewrites with an unorientable equation in the tests
  long stat_gj_top_i;      // ground_join: top rewrites allowed as the other side is greater than the side
  long stat_gj_top_ii;     // ground_join: top rewrites allowed as the other side is greater than the result
  long stat_gj_top_iii;    // ground_join: top rewrites allowed as the side before the merge is a proper instance of the left side
  long stat_gj_nontree;    // ground_join: lookups in the tests that the trees could not answer (no rewrite then)
  long stat_gj_usec;       // ground_join: the time of the tests in microseconds
  int back_demod;          // strategy key back_demod: 0 off, 1 a picked oriented positive unit equation rewrites the active clauses, 2 also an unorientable one with an oriented instance
  void* bd_set;            // back_demod: the set of the history values of the removed active clauses, or NULL
  gint bd_n;               // back_demod: the number of removed clauses in bd_set (0: no clause is removed)
  void* bd_index;          // back_demod: the index of the terms of the active clauses (Reasoner/backdemod.c), or NULL
  gptr bd_queue;           // back_demod: the FIFO of the kept rewritten clauses, picked before the queues (offsets), or NULL
  gint bd_queue_first;     // back_demod: the first element of bd_queue to pick
  gint bd_queue_next;      // back_demod: the next free element of bd_queue
  gint bd_queue_cap;       // back_demod: the elements of bd_queue
  long stat_bd_requeued;   // back_demod: kept rewritten clauses put into bd_queue
  long stat_bd_candidates; // back_demod: clauses of the index tested by the walk of their terms
  long stat_bd_unlinked;   // back_demod: hash-list nodes of removed clauses unlinked
  long stat_bd_demods;     // back_demod: picked unit equations that were used as rewriters of the active clauses
  long stat_bd_scanned;    // back_demod: the hash-list nodes of the active terms scanned by these equations
  long stat_bd_unify_ok;   // back_demod: unifications of a side with an active term
  long stat_bd_matches;    // back_demod: unifications that were matches (no variable of the active clause bound)
  long stat_bd_encomp_skip; // back_demod: matches left to paramodulation by the encompassment test
  long stat_bd_deleted;    // back_demod: active clauses removed after a rewriting
  int bd_open;             // back_demod: 1 while the rewritten form of a removed clause is processed
  int bd_reason;           // back_demod: how the processing of the rewritten form ended (WR_BD_R_*)
  long stat_bd_restored;   // back_demod: removed clauses made active again when the rewritten clause was dropped by a limit
  long stat_bd_restored_weight;    // back_demod: restored, the rewritten form over the weight limit
  long stat_bd_restored_limit;     // back_demod: restored, over a size, depth or length limit
  long stat_bd_restored_queue;     // back_demod: restored, by the queue space or a queue weight limit
  long stat_bd_restored_selection; // back_demod: restored, not allowed by the literal selection
  long stat_bd_restored_time;      // back_demod: restored, by the time-dependent limits or the time limit
  long stat_bd_restored_buffer;    // back_demod: restored, a buffer was full or an allocation failed
  long stat_bd_restored_other;     // back_demod: restored, no reason recorded
  long stat_bd_proofs;     // back_demod: proofs found by a rewritten clause
  int rewrite_guard;       // 1: wr_rewrite_term does not use a demodulator that matches by a renaming
  gptr rewrite_self;       // a clause that wr_rewrite_term does not use as a demodulator, or NULL
  int ti_selftest;          // strategy key ti_selftest: 1 the self test of the term index on the input, then stop
  int order_selftest;       // strategy key order_selftest: 1 the self test of the term ordering on the input, then stop
  int kbo_weights;          // strategy key kbo_weights: KBO_WEIGHTS_EQUAL or KBO_WEIGHTS_INVFREQRANK (only with term_ordering kbo)
  int kbo_precedence;       // strategy key kbo_precedence: KBO_PREC_FIELDS_GINT, KBO_PREC_INVFREQ, KBO_PREC_INVFREQCONSTMIN
  int kbo_scheme;           // strategy key kbo_scheme: KBO_SCHEME_EQUAL (default), _INVFREQ, _INVFREQCONSTMIN: a pair of kbo_weights and kbo_precedence
  int kbo_weights_set;      // 1 when the strategy has the key kbo_weights (it goes before kbo_scheme)
  int kbo_precedence_set;   // 1 when the strategy has the key kbo_precedence (it goes before kbo_scheme)
  int kbo_scheme_set;       // 1 when the strategy has the key kbo_scheme (with term_ordering lpo the precedence then comes from it)
  void* kbo_symtab;         // the weight and the precedence of each symbol, indexed by the URI id (wr_kbo_scheme_init), or NULL
  long kbo_symtab_n;        // the number of entries of kbo_symtab
  long kbo_unseen_weight;   // the weight of a symbol that does not occur in the input
  int sos_ordering;         // strategy key sos_ordering: SOS_ORDERING_TODAY (absent), _FULL ("full"), _NONE ("none")
  int term_ordering;        // strategy key term_ordering: TERM_ORDER_KBO (default, "kbo") or TERM_ORDER_WEIGHT_LEX ("weight_lex")
  int stat_dmi_tree_stopped; // the tree of the demodulators stopped: 1 no memory or too many variables in an insert, 2 no memory in a lookup, 3 unify settings
  int demod_derived;       // strategy key demod_derived: 1 (default) a derived clause is rewritten with the demodulators before the cuts, 0 only the picked clause
  int demod_source;        // strategy key demod_source: 1 (absent) an equation becomes a demodulator when picked, 2 when kept
  int demod_skip_active;   // 1: the activation of the picked clause does not file it as a demodulator again (demod_source 2)
  int demod_this_clause;   // 1: the derived clause in work was rewritten; its demodulators are in rewrite_clvec
  long stat_demod_derived_checked;   // demod_derived: derived clauses tested
  long stat_demod_derived_rewritten; // demod_derived: derived clauses with a literal rewritten
  long stat_demod_derived_dropped;   // demod_derived: rewritten clauses dropped (s=s, or the buffer full)
  long stat_demod_filed_kept;        // demod_source 2: demodulators filed when kept
  gint demod_rw_stop;      // demod_derived: wr_rewrite_term stops at this count of tmp_rewrites, 0: no limit
  int demod_rw_hit;        // 1: the limit of rewrites stopped the rewriting of the clause in work
  long stat_demod_rw_limit; // demod_derived: literals that reached the limit of rewrites (a long chain on a large literal)
  int rw_base;             // 0, or the stack position above which wr_rewrite_term binds and clears (the rewriting of a derived clause)
  int demod_oldform;       // the check build of the one-pass normalisation: 1 the full rebuild
  gptr dmi_rhsbuf;         // the chunks of the right-side copies of the demodulator tree, or NULL
  long stat_dmi_rhs_not_filed; // demodulators not filed in the tree: a variable of the right side not in the left side
  long stat_dmi_rhs_bytes; // the bytes of the right-side copies in the tree bank
  long stat_demod_parents_lost; // demod_derived: derivation records without their demodulators (no room in cut_clvec)
  long stat_demod_neg_trivial;  // demod_derived: rewritten derived clauses with a negative literal s!=s
  long stat_demod_neg_trivial_unit; // the same, as the only literal (an empty clause)
  long stat_demod_lits_merged;  // demod_derived: literals that the rewriting made equal to an earlier one, merged
  long stat_demod_tautologies;  // demod_derived: rewritten clauses dropped, a literal and its negation
  long stat_demod_neg_removed;  // demod_derived: literals s!=s removed after the rewriting
  long stat_demod_empty;        // demod_derived: rewritten clauses that became empty (a proof)
  int unit_cut_match;      // strategy key unit_cut_match: 1 a stored unit of the opposite sign that matches a literal cuts it (the default with the unit tree)
  int unit_subsume_match;  // strategy key unit_subsume_match: 1 a stored unit of the same sign that matches a literal subsumes the clause
  int unit_match_equal;    // strategy key unit_match_equal: 1 the unit trees accept only what the unit tables accept
  int unit_tree_units;     // strategy key unit_tree_units: 1 the unit trees hold every kept unit, 2 the active units only (the default with the unit tree)
  int pick_full_simplify;  // strategy key pick_full_simplify: 1 the picked clause is cut by a more general unit too, repeated (the default with the unit tree)
  void* ucm_pos;           // the tree of the positive stored units, NULL, or 1 after a failure
  void* ucm_neg;           // the tree of the negative stored units, NULL, or 1 after a failure
  gptr ucm_scratch;        // a record for the swapped sides of an equality literal
  int ucm_scratch_cap;     // its size in gints
  long stat_ucm_cut;       // unit_cut_match: literals cut by a unit that the tables did not find
  long stat_usm_subsumed;  // unit_subsume_match: clauses subsumed by a unit that the tables did not find
  long stat_ucm_pick_cut;      // unit_cut_match 2: literals of picked clauses cut by the tree
  long stat_usm_pick_subsumed; // unit_subsume_match 2: picked clauses subsumed by the tree
  long stat_pick_rounds;        // pick_full_simplify: repeated simplifications of a picked clause that changed it again
  int double_cut_exact;         // strategy key double_cut_exact: 1 the double cut on the current literals of a picked clause; 2 the derived double cut without the stale literal metadata check; 3 both
  int double_cut_pick_match;    // strategy key double_cut_pick_match: 1 a picked clause is also cut by a binary that matches it as a variant, 2 by any one-way match (after exact misses)
  int dc_current;               // internal: 1 while the derived double cut runs without the literal metadata check (double_cut_exact bit 2)
  gint hash_doublepreds;        // double_cut_pick_match: the two-literal clauses by the predicate symbols, signs and top argument symbols of their literals
  gint dc_filed_seq;            // double_cut_pick_match: the number of the next entry filed into hash_doublepreds
  long stat_dc_pick_probes;     // double cut on the current literals of a picked clause: the passes run
  long stat_dc_pick_cands;      // ... the candidate binaries compared
  long stat_dc_pick_exact;      // ... cuts by an exact binary
  long stat_dc_pick_variant;    // ... cuts by a variant of a binary (double_cut_pick_match)
  long stat_dc_pick_instance;   // ... cuts by a binary that matches with a proper instance (double_cut_pick_match 2)
  long stat_dc_derived;         // derived double cuts while double_cut_exact bit 2 is on
  long stat_dc_pick_legacy;     // double cuts of picked clauses by the legacy check (counted with the keys)
  long stat_dc_filed_rewritten; // picked binaries filed after a same-length change
  long stat_dc_check_mismatch;  // check build (GKC_DC_CHECK): picks where the exhaustive scan and the indexed lookup disagree
  long stat_dc_miss_usec;       // counting build (GKC_DC_COUNT): microseconds of the passes that cut nothing
  gptr ucm_pick_self;         // the picked clause during its simplification (the trees leave it out)
  long stat_ucm_inserted;  // units filed in the two trees
  long stat_ucm_lookups;   // walks of the unit trees (two for an equality literal without a match)
  int stat_ucm_stopped;    // the unit trees stopped: 1 no memory, 3 unify settings
  int tree_compress;       // strategy key tree_compress: 1 the discrimination trees have compressed paths (the default with the unit tree)
  long stat_sci_match_lookups; // the strong cut on the tree: lookups by matching
  long stat_sci_match_found;   // ... that found a cutter
  long stat_sci_unify_lookups; // the strong cut on the tree: lookups by unification (the filter)
  long stat_sci_unify_cands;   // ... candidates of the filter
  long stat_sci_unify_tests;   // ... candidates tested with wr_unify_term
  long stat_sci_unify_ok;      // ... tests that passed
  int literal_selection;
  int sel_counting;        // fewest_inferences: 1 while the inference loops count candidates for a selection
  long sel_count;          // ... the candidates counted for the literal under test
  long sel_count_limit;    // ... the count stops above this limit (the best count so far); -1 no limit
  long stat_sel_choices;       // literal_selection: selections on a clause with two or more ordinary literals
  long stat_sel_fi_choices;    // fewest_inferences: selections with two or more candidate literals
  long stat_sel_fi_literals;   // ... literals whose candidates were counted
  long stat_sel_fi_candidates; // ... candidates examined (unified with a literal under test)
  long stat_sel_fi_cutoffs;    // ... counts stopped above the best count so far
  long stat_sel_fi_usec;       // ... time in the selection, in microseconds (instrumentation build only)
  long stat_sel_check_mismatch; // the check build of fewest_inferences: selections that differ from the full count
  // the limits of rewriting (rewrite.c, simp.c); at the end of the struct, so that the fields above keep their offsets
  int test_rewrite_buffer_words; // strategy key test_rewrite_buffer_words (test only): a rewriting may use this many buffer words, 0: no limit
  gint demod_rw_wordstop;  // LPO: wr_rewrite_term stops when the build buffer reaches this position, 0: no cap
  int rw_depth;            // the nesting of the normalisation of right sides of rewrite steps
  long stat_demod_lpo_cap; // LPO: literals whose rewriting stopped at the cap of buffer words
  long stat_demod_depth_limit; // rewrites not done at the depth limit of nested rewriting
  int pick_rewrite_active; // 1 while wr_simplify_cl rewrites the picked clause in queue_termbuf
  int pick_rewrite_overflow; // 1 when queue_termbuf overflowed during that rewriting
  long stat_pick_rw_overflow; // picked clauses kept unrewritten after a buffer overflow of their rewriting
  long stat_pick_rw_limit;  // picked clauses whose rewriting reached the limit of rewrites or the LPO cap
  gint rw_test_at;         // the rewriting in work takes its slow test at this count of tmp_rewrites
  gint rw_word_test_at;    // or at this position of its build buffer
  gint rw_watch_rew0;      // tmp_rewrites at the start of the rewriting in work
  gint rw_watch_word0;     // the position of its build buffer at its start
  gint rw_work;            // the work of rewritings since the last time test (words plus 64 per rewrite)
  int sine_v2, sine_tol, sine_depth, sine_g, sine_max_occ, sine_scope, sine_max_clauses;
  void* sine_parse_input; // temporary collector of raw formulas for pre_sine
} glb;

enum wr_literal_selection {
  WR_SEL_DEFAULT, WR_SEL_MAXIMAL, WR_SEL_FIRST_NEG, WR_SEL_MIN_NEG, WR_SEL_MAX_NEG,
  WR_SEL_COMPLEX, WR_SEL_AVOID_POS, WR_SEL_BEST_NEGATIVE, WR_SEL_LOOKAHEAD, WR_SEL_COMPLEX_HORN,
  WR_SEL_SINGLE_BEST, WR_SEL_UNIQUE_MAX, WR_SEL_FEWEST
};

/* Hyperresolution and model-guided instantiation own their selection masks.
   A prebuilt KB has already indexed its active literals with another guide. */
#define WR_USE_LITERAL_SELECTION(g) ((g)->literal_selection && !(g)->hyperres_strat && \
  !(g)->instgen_strat && !(g)->inkb && !(g)->kb_g)



/* === Protos for funs in glb.c === */


glb* wr_glb_new_full(void* db);
glb* wr_glb_new_simple(void* db);

int wr_glb_free(glb* g);

int wr_glb_init_simple(glb* g);

int wr_glb_init_shared_simple(glb* g);
int wr_glb_init_shared_complex(glb* g);
int wr_glb_init_seq_shared_complex(glb* g);
int wr_glb_free_shared_simple(glb* g);
int wr_glb_free_shared_complex(glb* g);

int wr_glb_init_local_simple(glb* g);
int wr_glb_init_local_complex(glb* g);
int wr_glb_init_seq_local_complex(glb* g);
int wr_glb_free_local_simple(glb* g);
int wr_glb_free_local_complex(glb* g);

void wr_print_glb_memarea(glb* g, gptr p);
void wr_check_cl_memarea(glb* g, gptr xptr);

void wr_hashlists_explore(glb* g);

#endif
