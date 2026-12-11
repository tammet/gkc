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

 /** @file guide.c
 *  Conf and strategy selection parameters, parsing guide file.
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
#include "sine.h"
#include "makeguide.h"
#ifndef _WIN32
#include <sys/stat.h>
#endif
 
// #include "../cjson/cjson.h"

/* ====== Private headers and defs ======== */

//#define DEBUG
#undef DEBUG
#define QUIET
//#undef QUIET

#define json_get(obj,name) cJSON_GetObjectItemCaseSensitive(obj,name)
#define json_isstring(name) cJSON_IsString(name)
#define json_isnumber(name) cJSON_IsNumber(name)
#define json_isarray(name) cJSON_IsArray(name)
#define json_isobject(name) cJSON_IsObject(name)
#define json_key(obj) ((obj)->string)
#define json_valuestring(obj) ((obj)->valuestring)
#define json_valueint(obj) ((obj)->valueint)


#define DEFAULT_GUIDE "{\"print\":1, " \
  "\"print_level\": 15, " \
  "\"strategy\":\"negative_pref\" } " \

  

/* ======= Private protos ================ */


/* ====== Functions ============== */


cJSON* wr_parse_guide_file(char* stratfile, char** guidebuf) { 
  char* filename=NULL;  
  char* buf=NULL;
  FILE* fp=NULL;  
  cJSON *guide=NULL;
  int len;

  if (!stratfile) {
    // default case: no guide file

    len=strlen(DEFAULT_GUIDE);
    buf = (char*)sys_malloc(len+10);
    *guidebuf=buf;
    if (!buf) {
      wr_errprint("failed to allocate memory for the built guide str");
      return NULL;
    }
    //strncpy(buf,DEFAULT_GUIDE,len+10);     
    strcpy(buf,DEFAULT_GUIDE);
    guide=wr_parse_guide_str(buf);
    printf("Using default strategy.");
    return guide;
  } 
  // file case
  filename=stratfile;  
#ifdef _WIN32
  if(fopen_s(&fp, filename, "rb")) {
#else
  if(!(fp = fopen(filename, "rb"))) {
#endif    
    wr_errprint2("cannot open strategy file", filename);
    return NULL;
  }   
  // get the length
  fseek(fp, 0, SEEK_END);
  len = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  // read and proceed
  buf = (char*)sys_malloc(len + 10);
  *guidebuf=buf;
  if (!buf) {
    wr_errprint2("failed to allocate memory for the strategy file", filename);
    return NULL;
  }
  if (fread(buf, 1, len, fp)<len) {
    fclose(fp);
    wr_errprint2("cannot read the strategy file", filename);
    return NULL;
  }
  buf[len] = '\0';
  if (fp!=NULL) fclose(fp);
  guide=wr_parse_guide_str(buf);
  //printf("Using strategy from %s.\n",filename);
  return guide; 
}


cJSON* wr_parse_guide_str(char* buf) {
  cJSON *guide=NULL;
  char *errorptr=NULL;
  int i;

  guide=cJSON_Parse(buf);
  if (guide==NULL) {
    errorptr=(char*)cJSON_GetErrorPtr();
    if (errorptr!=NULL) {
      for(i=0;errorptr[i]!=0;i++) {
        if (errorptr[i]=='"') errorptr[i]='\'';
      }
    }  
    if (errorptr!=NULL) {      
      wr_errprint2("Incorrect json in strategy before",errorptr);
      return NULL;
    }    
    wr_errprint("Empty guide");
    return NULL;
  }  
  return guide;
}

int wr_parse_guide_section(glb* g, cJSON *guide, int runnr, char** outstr, int seqnr) {  
  cJSON *elem=NULL, *run=NULL;
  char *key, *errstr; //, *valuestr;
  int i,tmp; // valueint
  int runcount=0, runfound=0, has_total_seconds=0;
  char* out;

  if (json_isarray(guide)) {
    if (runnr>=0) {
      *outstr=NULL;
      wr_warn(g,"top-level strategy must be an object; put run objects in a runs array");
      return -1;
    }
    out=cJSON_PrintUnformatted(guide);
    *outstr=out;
    return 10;
  } else if (!json_isobject(guide)) {    
    errstr=cJSON_Print(guide);
    wr_warn2(g,"misunderstood section in the strategy:\n ", errstr);
    if (errstr) wr_free(g,errstr);
    return -1;
  }
  // total_seconds wins regardless of its position relative to total_dseconds.
  for(elem=guide->child; elem; elem=elem->next) {
    key=json_key(elem);
    if (key && !strcmp(key,"total_seconds")) {
      has_total_seconds=1;
      break;
    }
  }
  //(g->cl_maxkeep_depthlimit)=2;
  elem=guide->child;
  while(elem) {
    key=json_key(elem);        
    if (key==NULL) { elem=elem->next; continue; }
    //printf("\nkey is %s\n",elem->string); 

    if (!strncmp(key,"print",5) && strlen(key)==5) {
      //printf("print %d\n", json_valueint(elem));
      (g->print_flag)=json_valueint(elem);
    } else if (!strcmp(key,"print_json")) {
      //printf("print_level %d\n", json_valueint(elem));
      (g->print_json)=json_valueint(elem);     
      if (json_valueint(elem)) {
        (g->print_clauses_json)=1;
      }
    } else if (!strcmp(key,"print_tptp")) {
      //printf("print_tptp %d\n", json_valueint(elem));
      (g->print_tptp)=json_valueint(elem);   
      if (json_valueint(elem)==0) {
        // remove fof source storage and printout
        (g->print_fof_conversion_proof)=0;
        (g->store_fof_source)=0;
        (g->store_fof_skolem_steps)=0;
        (g->print_clauses_tptp)=0;
        (g->print_proof_tptp)=0;
        (g->use_comp_arithmetic)=1;
      } else {
        (g->print_fof_conversion_proof)=1;
        (g->store_fof_source)=1;
        (g->store_fof_skolem_steps)=1;
        (g->print_clauses_tptp)=1;
        (g->print_proof_tptp)=1;
        (g->use_comp_arithmetic)=0;
      }
    } else if (!strcmp(key,"print_level")) {
      //printf("print_level %d\n", json_valueint(elem));
      (g->print_level_flag)=json_valueint(elem);

    } else if (!strcmp(key,"max_answers")) {
      //printf("print_level %d\n", json_valueint(elem));
      (g->required_answer_nr)=json_valueint(elem);
    }   

    else if (!strcmp(key,"max_seconds")) {
      //printf("\nmax_run_seconds %d\n", json_valueint(elem));
      (g->max_run_seconds)=json_valueint(elem);

      // TESTING: commented out. NORMALLY: active
      if ((g->strong_cut_strat)<0) {
        // the rule of the strong cut when the key strong_cut is absent
        if ((g->max_run_seconds) && (g->max_run_seconds)<2) {
          (g->use_strong_unit_cutoff)=1;
        } else {
          (g->use_strong_unit_cutoff)=0;
        }
      }

      //(g->use_strong_unit_cutoff)=1;

    } else if (!strcmp(key,"total_seconds")) {
      //printf("\nmax_seconds %d\n", json_valueint(elem));
      (g->max_seconds)=json_valueint(elem);
    } 
    
    else if (!strcmp(key,"max_dseconds")) {
      //printf("\nmax_run_dseconds %d\n", json_valueint(elem));
      (g->max_run_dseconds)=json_valueint(elem);
      //(g->max_run_dseconds)=150;

      // TESTING: commented out. NORMALLY: active
      if ((g->strong_cut_strat)<0) {
        // the rule of the strong cut when the key strong_cut is absent
        if ((g->max_run_dseconds) && (g->max_run_dseconds)<20) {
          (g->use_strong_unit_cutoff)=1;
        } else {
          (g->use_strong_unit_cutoff)=0;
        }
      }

      //(g->use_strong_unit_cutoff)=1;

    } else if (!strcmp(key,"max_given")) {
      // stop the run after this many given clauses; 0 means no limit
      (g->max_given)=json_valueint(elem);
    } else if (!strcmp(key,"queue_weight_bound")) {
      // experimental: with queue_weight_limit, a lower bound before the build
      (g->queue_weight_bound)=json_valueint(elem);
    } else if (!strcmp(key,"demod_derived")) {
      // 1 (the default, also when the key is missing): a derived clause is
      // rewritten with the demodulators before the cuts; 0: only the picked
      // clause is rewritten
      (g->demod_derived)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"avatar")) {
      if (!cJSON_IsNumber(elem) || (json_valueint(elem)!=0 && json_valueint(elem)!=1))
        wr_errprint("avatar requires 0 or 1");
      else g->avatar=json_valueint(elem);
    } else if (!strcmp(key,"avatar_split_keep") || !strcmp(key,"avatar_cond_reduce") ||
               !strcmp(key,"avatar_kept_reduce") || !strcmp(key,"avatar_min_model")) {
      // the options of the key avatar, each 0 or 1 (Doc/strategy_reference.md)
      if (!cJSON_IsNumber(elem) || (json_valueint(elem)!=0 && json_valueint(elem)!=1)) {
        wr_errprint2("the value must be 0 or 1 for the key",key);
      } else if (!strcmp(key,"avatar_split_keep")) {
        g->avatar_split_keep=json_valueint(elem);
      } else if (!strcmp(key,"avatar_cond_reduce")) {
        g->avatar_cond_reduce=json_valueint(elem);
      } else if (!strcmp(key,"avatar_kept_reduce")) {
        g->avatar_kept_reduce=json_valueint(elem);
      } else {
        g->avatar_min_model=json_valueint(elem);
      }
    } else if (!strcmp(key,"clause_split")) {
      // 1 input clauses, 2 also kept derived clauses, 3 input clauses and the
      // picked clause: the parts that share no variable get names (avatar.c,
      // Doc/strategy_reference.md)
      if (!cJSON_IsNumber(elem) || json_valueint(elem)<0 || json_valueint(elem)>3)
        wr_errprint("clause_split requires 0, 1, 2 or 3");
      else g->clause_split=json_valueint(elem);
    } else if (!strcmp(key,"clause_split_ground")) {
      // 1: with clause_split, one part that is not ground and ground literals also split
      if (!cJSON_IsNumber(elem) || (json_valueint(elem)!=0 && json_valueint(elem)!=1))
        wr_errprint("clause_split_ground requires 0 or 1");
      else g->clause_split_ground=json_valueint(elem);
    } else if (!strcmp(key,"avatar_simp")) {
      // bits: 1 matched unit cut and unit subsumption, 2 double cut, 4 unit-resulting resolution
      if (!cJSON_IsNumber(elem) || json_valueint(elem)<0 || json_valueint(elem)>7)
        wr_errprint("avatar_simp requires a number from 0 to 7");
      else g->avatar_simp=json_valueint(elem);
    } else if (!strcmp(key,"demod_unoriented")) {
      // 1: an unorientable positive unit equation is filed with both sides,
      // and a side rewrites a term when the instance is oriented under the
      // bindings of the match; 0 or a missing key: not used for rewriting
      (g->demod_unoriented)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"back_demod")) {
      // 1: a picked positive unit equation l=r with l>r rewrites the active
      // clauses that contain an instance of l, and these clauses are removed;
      // 2: also an unorientable equation when the instance is oriented;
      // 0 or a missing key: off
      if (!json_isnumber(elem) || json_valueint(elem)<0 || json_valueint(elem)>2) {
        wr_errprint2("the value must be 0, 1 or 2 for the key ",key);
        return -1;
      }
      (g->back_demod)=json_valueint(elem);
    } else if (!strcmp(key,"ground_join")) {
      // 1: a picked positive unit equation whose two sides join in every
      // order of its variables is discarded; 2: also a derived one before it
      // is kept; 0 or a missing key: off (no effect under weight_lex)
      if (!json_isnumber(elem) || json_valueint(elem)<0 || json_valueint(elem)>2) {
        wr_errprint2("the value must be 0, 1 or 2 for the key ",key);
        return -1;
      }
      (g->ground_join)=json_valueint(elem);
    } else if (!strcmp(key,"demod_source")) {
      // 1: an equation becomes a demodulator when picked (as today); 2: when kept
      (g->demod_source)=(json_valueint(elem)==2 ? 2 : 1);
    } else if (!strcmp(key,"tree_compress")) {
      // 1 (the default in a 64-bit build): the discrimination trees have
      // compressed paths (the same answers); 0: paths of one symbol per node
      (g->tree_compress)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"unit_cut_match")) {
      // 1 (the default in a 64-bit build): a stored unit of the opposite sign
      // that matches a literal cuts it, after the unit tables; 2: the tree in
      // place of the local unit tables; 0: only the unit tables cut
      (g->unit_cut_match)=(json_valueint(elem)==2 ? 2 : (json_valueint(elem) ? 1 : 0));
    } else if (!strcmp(key,"unit_subsume_match")) {
      // 1: a stored unit of the same sign that matches a literal subsumes the
      // clause, after the unit tables; 2: the tree in place of the local unit tables
      (g->unit_subsume_match)=(json_valueint(elem)==2 ? 2 : (json_valueint(elem) ? 1 : 0));
    } else if (!strcmp(key,"double_cut_exact")) {
      (g->double_cut_exact)=((json_valueint(elem)>=0 && json_valueint(elem)<=3) ? json_valueint(elem) : 0);
    } else if (!strcmp(key,"double_cut_pick_match")) {
      (g->double_cut_pick_match)=((json_valueint(elem)>=0 && json_valueint(elem)<=2) ? json_valueint(elem) : 0);
    } else if (!strcmp(key,"pick_full_simplify")) {
      // 1 (the default in a 64-bit build): the picked clause is cut also by
      // a more general stored unit (the unit tree after the tables), a picked
      // fact clause too, and the simplification of the pick is repeated until
      // nothing changes; 0: one simplification by the unit tables
      (g->pick_full_simplify)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"unit_tree_units")) {
      // the units of the unit trees: 1 every kept unit (at keep time), 2 (the
      // default) the active units only (filed when the clause becomes active)
      (g->unit_tree_units)=(json_valueint(elem)==2 ? 2 : 1);
    } else if (!strcmp(key,"unit_match_equal")) {
      // 1: the unit trees accept only what the unit tables accept (an equal
      // atom, or a variant with unit_variant_hash): the same search as the tables
      (g->unit_match_equal)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"cnf_naming") || !strcmp(key,"cnf_pure") || !strcmp(key,"cnf_pred_elim") ||
               !strcmp(key,"cnf_eq_res_del") || !strcmp(key,"cnf_neg_eqv") || !strcmp(key,"cnf_def_onedir") ||
               !strcmp(key,"eqpre_auto") || !strcmp(key,"lpo_auto") || !strcmp(key,"back_demod_auto") ||
               !strcmp(key,"sine_auto") || !strcmp(key,"long_auto") || !strcmp(key,"gj_auto") || !strcmp(key,"urr_auto") || !strcmp(key,"compactstrats") ||
               !strcmp(key,"eqw_auto") || !strcmp(key,"special_block") || !strcmp(key,"special_exe") ||
               !strcmp(key,"helper_fd") || !strcmp(key,"helper_stage") ||
               !strcmp(key,"presat") || !strcmp(key,"presat_min_clauses") || !strcmp(key,"cnf_eq_axioms")) {
      // read before the input is parsed (wr_set_clausify_keys); no effect here
    } else if (!strcmp(key,"eq_unfold") || !strcmp(key,"flatten_goal")) {
      // run keys (Reasoner/eqpreproc.c): 0, 1 or 2. eq_unfold
      // and flatten_goal choose a clause list made before the forks; with -clausify
      // the first two are read before the input is parsed
      if (!json_isnumber(elem) || json_valueint(elem)<0 || json_valueint(elem)>2) {
        wr_errprint2("the value must be 0, 1 or 2 for the key ",key);
        return -1;
      }
      if (!strcmp(key,"eq_unfold")) (g->eqp_unfold)=json_valueint(elem);
      else (g->eqp_flatten)=json_valueint(elem);
    } else if (!strcmp(key,"ineq_split")) {
      // run key (Reasoner/eqpreproc.c): K at least 0; with K>0 a goal s != t
      // with a ground side of at least K symbols is split into p(t) and -p(s)
      // in a clause list made before the forks; 0 off (the default)
      if (!json_isnumber(elem) || json_valueint(elem)<0) {
        wr_errprint2("the value must be a number 0 or more for the key ",key);
        return -1;
      }
      (g->eqp_ineq_split)=json_valueint(elem);
    } else if (!strcmp(key,"deriv_depth_weight")) {
      // W from 0 to 1000: the pick weight of a derived clause gets W times its
      // derivation depth (0 for an input clause, one more than the deepest
      // parent; a simplification keeps the depth; at most 255); 0 off (the default)
      if (!json_isnumber(elem) || json_valueint(elem)<0 || json_valueint(elem)>1000 ||
          elem->valuedouble!=json_valueint(elem)) {
        wr_errprint2("the value must be a number from 0 to 1000 for the key ",key);
        return -1;
      }
      (g->deriv_depth_weight)=json_valueint(elem);
    } else if (!strcmp(key,"kbo_scheme")) {
      // a short form of kbo_weights and kbo_precedence: "equal" (equal,
      // fields_gint; the default), "invfreq" (invfreqrank, invfreq: the main
      // pair of E), "invfreqconstmin", "invfreqconjmax", "unary_first", "arity"
      // (invfreqrank with that precedence), "precedence" (the weights
      // precedence, the precedence invfreq); kbo_weights or kbo_precedence go
      // before it for their part. With term_ordering lpo only its precedence is used.
      const char* v=(json_isstring(elem) ? json_valuestring(elem) : NULL);
      if (v && !strcmp(v,"equal")) (g->kbo_scheme)=KBO_SCHEME_EQUAL;
      else if (v && !strcmp(v,"invfreq")) (g->kbo_scheme)=KBO_SCHEME_INVFREQ;
      else if (v && !strcmp(v,"invfreqconstmin")) (g->kbo_scheme)=KBO_SCHEME_INVFREQCONSTMIN;
      else if (v && !strcmp(v,"invfreqconjmax")) (g->kbo_scheme)=KBO_SCHEME_INVFREQCONJMAX;
      else if (v && !strcmp(v,"unary_first")) (g->kbo_scheme)=KBO_SCHEME_UNARY_FIRST;
      else if (v && !strcmp(v,"arity")) (g->kbo_scheme)=KBO_SCHEME_ARITY;
      else if (v && !strcmp(v,"precedence")) (g->kbo_scheme)=KBO_SCHEME_PRECEDENCE;
      else {
        wr_errprint("unknown value of kbo_scheme in the strategy: use equal, invfreq, invfreqconstmin, invfreqconjmax, unary_first, arity or precedence");
        return -1;
      }
      (g->kbo_scheme_set)=1;
    } else if (!strcmp(key,"kbo_weights")) {
      // the weights of KBO (only with term_ordering kbo; lpo has no weights and
      // ignores the key): "equal" (every symbol, constant and variable the same
      // weight), "invfreqrank" (E's scheme) or "precedence" (the place in the precedence)
      if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"equal")) {
        (g->kbo_weights)=KBO_WEIGHTS_EQUAL; (g->kbo_weights_set)=1;
      } else if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"invfreqrank")) {
        (g->kbo_weights)=KBO_WEIGHTS_INVFREQRANK; (g->kbo_weights_set)=1;
      } else if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"precedence")) {
        (g->kbo_weights)=KBO_WEIGHTS_PRECEDENCE; (g->kbo_weights_set)=1;
      } else {
        wr_errprint("unknown value of kbo_weights in the strategy: use equal, invfreqrank or precedence");
        return -1;
      }
    } else if (!strcmp(key,"kbo_precedence") || !strcmp(key,"term_precedence")) {
      // the precedence of KBO and of LPO; term_precedence is the same key:
      // "fields_gint", "invfreq", "invfreqconstmin", "invfreqconjmax",
      // "unary_first", "arity", "freq" or "occurrence". Both keys with different values are an error.
      const char* v=(json_isstring(elem) ? json_valuestring(elem) : NULL);
      int prec=-1;
      if (v && !strcmp(v,"fields_gint")) prec=KBO_PREC_FIELDS_GINT;
      else if (v && !strcmp(v,"invfreq")) prec=KBO_PREC_INVFREQ;
      else if (v && !strcmp(v,"invfreqconstmin")) prec=KBO_PREC_INVFREQCONSTMIN;
      else if (v && !strcmp(v,"invfreqconjmax")) prec=KBO_PREC_INVFREQCONJMAX;
      else if (v && !strcmp(v,"unary_first")) prec=KBO_PREC_UNARY_FIRST;
      else if (v && !strcmp(v,"arity")) prec=KBO_PREC_ARITY;
      else if (v && !strcmp(v,"freq")) prec=KBO_PREC_FREQ;
      else if (v && !strcmp(v,"occurrence")) prec=KBO_PREC_OCCURRENCE;
      if (prec<0) {
        if (!strcmp(key,"kbo_precedence"))
          wr_errprint("unknown value of kbo_precedence in the strategy: use fields_gint, invfreq, invfreqconstmin, invfreqconjmax, unary_first, arity, freq or occurrence");
        else
          wr_errprint("unknown value of term_precedence in the strategy: use fields_gint, invfreq, invfreqconstmin, invfreqconjmax, unary_first, arity, freq or occurrence");
        return -1;
      }
      if ((g->kbo_precedence_set) && (g->kbo_precedence)!=prec) {
        wr_errprint("kbo_precedence and term_precedence with different values in the strategy");
        return -1;
      }
      (g->kbo_precedence)=prec; (g->kbo_precedence_set)=1;
    } else if (!strcmp(key,"sos_ordering")) {
      // the term ordering with the strategy query_focus (set of support): a
      // missing key: as until 2026-11 (only paramodulation from the given clause
      // uses it); "full": as in the other strategies (the stored sides,
      // demodulators, both directions of paramodulation); "none": in no place
      if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"full")) {
        (g->sos_ordering)=SOS_ORDERING_FULL;
      } else if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"none")) {
        (g->sos_ordering)=SOS_ORDERING_NONE;
      } else {
        wr_errprint("unknown value of sos_ordering in the strategy: use full or none");
        return -1;
      }
    } else if (!strcmp(key,"literal_selection")) {
      static const char* const modes[]={"default","superposition","first_negative",
        "smallest_negative","largest_negative","complex","avoid_positive_predicate",
        "best_negative","lookahead","complex_horn","single_best","unique_max_or_complex",
        "fewest_inferences"};
      int mode;
      for(mode=WR_SEL_DEFAULT; mode<=WR_SEL_FEWEST; mode++) {
        if (json_isstring(elem) && !strcmp(json_valuestring(elem),modes[mode])) break;
      }
      if (mode>WR_SEL_FEWEST) {
        wr_errprint("unknown literal_selection strategy");
        return -1;
      }
      g->literal_selection=mode;
    } else if (!strcmp(key,"term_ordering")) {
      // the term ordering of the equations (wr_order_eqterms) and of the
      // literals: "kbo" (the default, also when the key is absent), "lpo" (the
      // lexicographic path ordering) or "weight_lex" (the ordering coded until
      // 2026-11); another value is an error of the strategy
      if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"kbo")) {
        (g->term_ordering)=TERM_ORDER_KBO;
      } else if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"lpo")) {
        (g->term_ordering)=TERM_ORDER_LPO;
      } else if (json_isstring(elem) && json_valuestring(elem) && !strcmp(json_valuestring(elem),"weight_lex")) {
        (g->term_ordering)=TERM_ORDER_WEIGHT_LEX;
      } else {
        wr_errprint("unknown value of term_ordering in the strategy: use kbo, lpo or weight_lex");
        return -1;
      }
    } else if (!strcmp(key,"test_rewrite_buffer_words")) {
      // test only: a rewriting (a literal of demod_derived, the picked clause)
      // finds its build buffer full after this many words (Test/ordering/)
      (g->test_rewrite_buffer_words)=json_valueint(elem);
    } else if (!strcmp(key,"order_selftest")) {
      // 1: the self test of the term ordering (wr_order_eqterms) on the input
      // clauses ord(A,B,R), term(T), ctx(C,H), then stop (Test/ordering/)
      (g->order_selftest)=json_valueint(elem);
    } else if (!strcmp(key,"ti_selftest")) {
      // 1: the self test of the term index on the input clauses, then stop;
      // 2: the same with the atoms of the unit clauses as stored terms
      (g->ti_selftest)=json_valueint(elem);
    } else if (!strcmp(key,"para_into_ordered")) {
      // 1: paramodulation into the given clause also tests the ordering after the
      // substitution (the "from" side, for an unorientable equation); 2: also the
      // test of the "into" literal, in both directions (the default); 3: as 2, but
      // the test of the "into" literal is left out when that literal is a ground
      // negative equation of a unit clause; 0: none of them
      tmp=json_valueint(elem);
      (g->para_into_ordered)=((tmp==2 || tmp==3) ? tmp : (tmp ? 1 : 0));
    } else if (!strcmp(key,"unit_resulting_resolution")) {
      if (!json_isnumber(elem) || json_valueint(elem)<0 || json_valueint(elem)>2 ||
          elem->valuedouble!=json_valueint(elem)) {
        wr_errprint2("the value must be 0, 1 or 2 for the key ",key);
        return -1;
      }
      g->unit_resulting_resolution=json_valueint(elem);
    } else if (!strcmp(key,"urr_suppress") || !strcmp(key,"urr_search") ||
               !strcmp(key,"urr_equality") || !strcmp(key,"urr_budget") || !strcmp(key,"urr_width")) {
      int width=!strcmp(key,"urr_width");
      int max=(width ? WR_URR_MAX_LITS : (!strcmp(key,"urr_budget") ? 65536 : 2));
      int value=json_valueint(elem);
      if (!json_isnumber(elem) || value<0 || value>max || (width && value==1) ||
          elem->valuedouble!=value) {
        wr_errprint2("invalid integer value for ",key);
        return -1;
      }
      if (!strcmp(key,"urr_suppress")) g->urr_suppress=value;
      else if (!strcmp(key,"urr_search")) g->urr_search=value;
      else if (!strcmp(key,"urr_equality")) g->urr_equality=value;
      else if (width) g->urr_width=value;
      else g->urr_budget=value;
    } else if (!strcmp(key,"unit_propagate")) {
      // unit propagation: 0 off, 1 cut two-literal clauses, 2 cut all clauses
      (g->unit_propagate)=json_valueint(elem);
      if ((g->unit_propagate)<0 || (g->unit_propagate)>2) (g->unit_propagate)=0;
    } else if (!strcmp(key,"unit_backsubsume")) {
      // 1: a kept unit makes the clauses with an equal literal of the same sign unusable
      (g->unit_backsubsume)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"unit_variant_hash")) {
      // 1: the unit tables hash a literal with per-literal variable numbers and test a variant
      (g->unit_variant_hash)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"strong_cut")) {
      // 0: no strong cut, 1: strong cut; absent: the rule of max_seconds and max_dseconds
      (g->strong_cut_strat)=(json_valueint(elem) ? 1 : 0);
      (g->use_strong_unit_cutoff)=(g->strong_cut_strat);
    } else if (!strcmp(key,"eq_side_weight")) {
      // an equality atom weighs w(=) + M*max(wl,wr) + min(wl,wr); a value below 1 counts as 1
      tmp=json_valueint(elem);
      (g->eq_side_weight)=(tmp<1 ? 1 : tmp);
    } else if (!strcmp(key,"eq_rule_div")) {
      // the divisor of the weight of an oriented positive unit equation: 4, 2 or 1; another value counts as 4
      tmp=json_valueint(elem);
      (g->eq_rule_div)=((tmp==1 || tmp==2) ? tmp : 4);
    } else if (!strcmp(key,"queue_weight_limit")) {
      // experimental: drop a new clause that its queue block would not reach
      (g->queue_weight_limit)=json_valueint(elem);
    } else if (!strcmp(key,"total_dseconds")) {
      (g->max_dseconds)=json_valueint(elem);
      if (!has_total_seconds) {
        tmp=(g->max_dseconds);
        (g->max_seconds)=(tmp>0) ? ((tmp/10)+((tmp%10)!=0)) : tmp;
      }
    } 

    /*
    else if (!strcmp(key,"max_forks")) {
      //printf("\nmax_forks %d\n", json_valueint(elem));
      (g->max_forks)=json_valueint(elem);
    }
    */
    else if (!strcmp(key,"given_queue_ratio")) {
      //printf("\nmax_seconds %d\n", json_valueint(elem));
      (g->pick_given_queue_ratio)=json_valueint(elem);
    } else if (!strcmp(key,"sine")) {
      //printf("\nsine_strat %d\n", json_valueint(elem));
      (g->sine_strat)=json_valueint(elem);   
    } else if (!strcmp(key,"sine_v2") || !strcmp(key,"sine_tol") || !strcmp(key,"sine_depth") ||
               !strcmp(key,"sine_g") || !strcmp(key,"sine_max_occ") ||
               !strcmp(key,"sine_scope") || !strcmp(key,"sine_max_clauses")) {
      int value=json_valueint(elem);
      if (!json_isnumber(elem) || elem->valuedouble!=(double)value || value<0 ||
          ((!strcmp(key,"sine_v2") || !strcmp(key,"sine_scope")) && value>2) ||
          (!strcmp(key,"sine_tol") && value && value<10) ||
          (!strcmp(key,"sine_depth") && value>20)) {
        wr_errprint2("invalid integer value for",key);
        return -1;
      }
      if (!strcmp(key,"sine_v2")) g->sine_v2=value;
      else if (!strcmp(key,"sine_tol")) g->sine_tol=value;
      else if (!strcmp(key,"sine_depth")) g->sine_depth=value;
      else if (!strcmp(key,"sine_g")) g->sine_g=value;
      else if (!strcmp(key,"sine_max_occ")) g->sine_max_occ=value;
      else if (!strcmp(key,"sine_scope")) g->sine_scope=value;
      else g->sine_max_clauses=value;
    } else if (!strcmp(key,"pre_sine") || !strcmp(key,"pre_sine_tol") || !strcmp(key,"pre_sine_depth") ||
               !strcmp(key,"pre_sine_g") || !strcmp(key,"pre_sine_scope")) {
      // Input-wide selection was configured before parsing.
    }


    else if (!strcmp(key,"max_weight")) {
      //printf("\nmax_weight %d\n", json_valueint(elem));
      (g->cl_maxkeep_weightlimit)=json_valueint(elem);
    } else if (!strcmp(key,"max_size")) {
      //printf("\nmax_size %d\n", json_valueint(elem));
      (g->cl_maxkeep_sizelimit)=json_valueint(elem);
    } else if (!strcmp(key,"max_depth")) {
      //printf("\nmax_depth %d\n", json_valueint(elem));
      (g->cl_maxkeep_depthlimit)=json_valueint(elem);
    } else if (!strcmp(key,"max_length")) {
      //printf("max_length %d\n", json_valueint(elem));
      (g->cl_maxkeep_lengthlimit)=json_valueint(elem);

    } else if (!strcmp(key,"depth_penalty")) {
      //printf("depth_penalty %d\n", json_valueint(elem));
      (g->cl_depth_penalty)=json_valueint(elem);
    } else if (!strcmp(key,"length_penalty")) {
      //printf("length_penalty %d\n", json_valueint(elem));
      (g->cl_length_penalty)=json_valueint(elem);  
    } else if (!strcmp(key,"var_weight")) {
      //printf("var_weight %d\n", json_valueint(elem));
      (g->var_weight)=json_valueint(elem);   
    } else if (!strcmp(key,"repeat_var_weight")) {
      //printf("repeat_var_weight %d\n", json_valueint(elem));
      (g->repeat_var_weight)=json_valueint(elem);     
  
      


    } else if (!strcmp(key,"equality")) {
      //printf("equality %d\n", json_valueint(elem));
      (g->use_equality_strat)=json_valueint(elem);  
    } else if (!strcmp(key,"rewrite")) {
      //printf("rewrite %d\n", json_valueint(elem));
      (g->use_rewrite_terms_strat)=json_valueint(elem);    
    } else if (!strcmp(key,"weight_select_ratio")) {
      //printf("weight_select_ratio %d\n", json_valueint(elem));
      (g->pick_given_queue_ratio)=json_valueint(elem);          
    } else if (!strcmp(key,"reverse_clauselist")) {
      //printf("weight_select_ratio %d\n", json_valueint(elem));
      (g->reverse_clauselist_strat)=json_valueint(elem);  
    } else if (!strcmp(key,"query_preference")) {
      //printf("query_preference %d\n", json_valueint(elem));
      (g->cl_pick_queue_strategy)=json_valueint(elem);
    } else if (!strcmp(key,"instgen")) {
      //printf("query_preference %d\n", json_valueint(elem));
      (g->instgen_strat)=json_valueint(elem);  
    } else if (!strcmp(key,"arith_instantiation")) {
      (g->arith_instantiation)=json_valueint(elem);
    } else if (!strcmp(key,"arith_inst_max_vars")) {
      (g->arith_inst_max_vars)=json_valueint(elem);
      (g->arith_inst_explicit_mask)|=1u;
    } else if (!strcmp(key,"arith_inst_candidate_limit")) {
      (g->arith_inst_candidate_limit)=json_valueint(elem);
      (g->arith_inst_explicit_mask)|=2u;
    } else if (!strcmp(key,"arith_inst_probe_limit")) {
      (g->arith_inst_probe_limit)=json_valueint(elem);
      (g->arith_inst_explicit_mask)|=4u;
    } else if (!strcmp(key,"arith_inst_keep_limit")) {
      (g->arith_inst_keep_limit)=json_valueint(elem);
      (g->arith_inst_explicit_mask)|=8u;
    } else if (!strcmp(key,"arith_inst_depth_limit")) {
      (g->arith_inst_depth_limit)=json_valueint(elem);
      (g->arith_inst_explicit_mask)|=16u;
    } else if (!strcmp(key,"arith_inst_global_limit")) {
      (g->arith_inst_global_limit)=json_valueint(elem);
      (g->arith_inst_explicit_mask)|=32u;
    } else if (!strcmp(key,"propgen")) {
      //printf("query_preference %d\n", json_valueint(elem));
      (g->propgen_strat)=json_valueint(elem);  
    } else if (!strcmp(key,"ground_sat")) {
      // the share of the time slice (percent) for the ground step with PicoSAT
      int v=json_valueint(elem);
      (g->ground_sat)=(v<0 ? 0 : (v>90 ? 90 : v));
    } else if (!strcmp(key,"ground_sat_min_slice")) {
      (g->ground_sat_min_slice)=json_valueint(elem);
    } else if (!strcmp(key,"ground_sat_clauses")) {
      (g->ground_sat_clauses)=json_valueint(elem);
    } else if (!strcmp(key,"ground_sat_decisions")) {
      (g->ground_sat_decisions)=json_valueint(elem);
    } else if (!strcmp(key,"ground_inst_l")) {
      (g->ground_inst_l)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_inst_l1")) {
      (g->ground_inst_l1)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_inst_l2")) {
      (g->ground_inst_l2)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_inst_lk")) {
      (g->ground_inst_lk)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_sat_slice")) {
      (g->ground_sat_slice)=(json_valueint(elem)<0 ? 0 : json_valueint(elem));
    } else if (!strcmp(key,"ground_sat_max_len")) {
      (g->ground_sat_max_len)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_sat_input_only")) {
      (g->ground_sat_input_only)=json_valueint(elem);
    } else if (!strcmp(key,"ground_sat_input_ms")) {
      (g->ground_sat_input_ms)=(json_valueint(elem)<0 ? 0 : json_valueint(elem));
    } else if (!strcmp(key,"ground_cc")) {
      (g->ground_cc)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_cc_check")) {
      (g->ground_cc_check)=json_valueint(elem);
    } else if (!strcmp(key,"ground_cc_conflicts")) {
      (g->ground_cc_conflicts)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_match")) {
      (g->ground_match)=((json_valueint(elem)>=0 && json_valueint(elem)<=7) ? json_valueint(elem) : 0);
    } else if (!strcmp(key,"ground_reach_depth")) {
      (g->ground_reach_depth)=(json_valueint(elem)>0 ? json_valueint(elem) : 0);
    } else if (!strcmp(key,"ground_match_new_only")) {
      (g->ground_match_new_only)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_check_reverse")) {
      (g->ground_check_reverse)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_sat_phase")) {
      (g->ground_sat_phase)=((json_valueint(elem)>=0 && json_valueint(elem)<=3) ? json_valueint(elem) : -1);
    } else if (!strcmp(key,"ground_trig_free")) {
      (g->ground_trig_free)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_check_all")) {
      (g->ground_check_all)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_check_run")) {
      (g->ground_check_run)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_block")) {
      // read by the schedule builder (before the runs); nothing in a run
    } else if (!strcmp(key,"conj_sym_weight")) {
      // >10: a symbol of the goal and assumption clauses weighs 100/conj_sym_weight
      // in place of 10 (Reasoner/conjweight.c); 20 the default (Reasoner/glb.c); 0: off
      (g->conj_sym_weight)=(json_valueint(elem)>10 ? (json_valueint(elem)>100 ? 100 : json_valueint(elem)) : 0);
    } else if (!strcmp(key,"ground_eq_res")) {
      (g->ground_eq_res)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_seed_ground_only")) {
      (g->ground_seed_ground_only)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_trig_order")) {
      (g->ground_trig_order)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_trig_noskolem")) {
      (g->ground_trig_noskolem)=((json_valueint(elem)>=0 && json_valueint(elem)<=2) ? json_valueint(elem) : 0);
    } else if (!strcmp(key,"ground_trig_multi")) {
      (g->ground_trig_multi)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_match_steps")) {
      (g->ground_match_steps)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"instgen_group")) {
      (g->instgen_group)=json_valueint(elem);
    } else if (!strcmp(key,"instgen_drop_replaced")) {
      (g->instgen_drop_replaced)=json_valueint(elem);
    } else if (!strcmp(key,"instgen_runs")) {
      (g->instgen_runs)=json_valueint(elem);
    } else if (!strcmp(key,"instgen_dismatch")) {
      (g->instgen_dismatch)=json_valueint(elem);
    } else if (!strcmp(key,"instgen_ratio")) {
      (g->instgen_ratio)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_sat_exp")) {
      (g->ground_sat_exp)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_pure")) {
      (g->ground_pure)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_const_pos")) {
      (g->ground_const_pos)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_split")) {
      (g->ground_split)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_stages")) {
      (g->ground_stages)=(json_valueint(elem) ? 1 : 0);
    } else if (!strcmp(key,"ground_inst_kind")) {
      // 0 off; 1, 2, 3: the shares of GROUND_KIND_SHARES (Reasoner/prop.h)
      (g->ground_inst_kind)=((json_valueint(elem)>=0 && json_valueint(elem)<=3) ? json_valueint(elem) : 1);
    } else if (!strcmp(key,"ground_inst_budget")) {
      // five numbers: the instances of a clause of the question, of an
      // assumption, of another input clause, of an active and of a passive clause
      if (json_isarray(elem)) {
        cJSON* e; int k;
        for(k=0;k<5;k++) (g->ground_inst_budget)[k]=0;
        for(k=0,e=elem->child; e && k<5; k++, e=e->next) (g->ground_inst_budget)[k]=(json_valueint(e)<0 ? 0 : json_valueint(e));
        (g->ground_inst_budget_on)=1;
      }
    } else if (!strcmp(key,"ground_inst_cap")) {
      (g->ground_inst_cap)=(json_valueint(elem)<1 ? 1 : json_valueint(elem));
    } else if (!strcmp(key,"ground_const_order")) {
      // the order of the list of constants of the ground step
      if (cJSON_IsString(elem) && !strcmp(elem->valuestring,"freq_question_assumption")) (g->ground_const_order)=GROUND_ORDER_FQA;
      else if (cJSON_IsString(elem) && !strcmp(elem->valuestring,"freq_question_assumption_rest")) (g->ground_const_order)=GROUND_ORDER_FQA_REST;
      else if (cJSON_IsString(elem) && !strcmp(elem->valuestring,"rarest_conjecture")) (g->ground_const_order)=GROUND_ORDER_RAREST_CONJ;
      else { wr_errprint("the value of ground_const_order must be freq_question_assumption, freq_question_assumption_rest or rarest_conjecture"); return -1; }
    } else if (!strcmp(key,"strategy")) {    
      wr_parse_guide_strategy(g,elem);
    } 

    else if (!strcmp(key,"runs")) {
      //CP1
      //printf("\nmax_seconds %d\n", json_valueint(elem));
      if (runnr<0) {
        wr_warn(g,"do not use nested runs sections in strategy");
      } else {  
        if (json_isnumber(elem)) {
          elem=elem->next;
          continue;
        }
        if (!json_isarray(elem)) {        
          wr_warn(g,"runs value in strategy must be an array or 0");        
          return -1;
        }
        // loop over runs, find and use the runnr section
        run=elem->child;        
        for(i=0; run; i++, run=run->next) {
          //CP2
          if (i==runnr) {
            runfound=1;
            if (seqnr>=0) {
              cJSON *seqrun=(run->child);
              int curseqnr=0;
              while(seqrun!=NULL) {
                CP3
                if (seqnr==curseqnr) {
                  //out=cJSON_Print(seqrun);
                  //printf("curseqnr %d %s \n",curseqnr,out);
                  CP4
                  tmp=wr_parse_guide_section(g,seqrun,-1,outstr,seqnr);
                  if (tmp<0) return -1; 
                  return 0;
                }   
                curseqnr++;
                seqrun=seqrun->next;
              }
              return -1;              
            } else {
              tmp=wr_parse_guide_section(g,run,-1,outstr,seqnr);
              //printf("\n wr_parse_guide_section: \n");
              //out=cJSON_Print(run);
              if (*outstr) free(*outstr); // free the string set by the recursive call before overwriting
              out=cJSON_PrintUnformatted(run);
              *outstr=out;
              if (tmp==10) return 10;
              if (tmp<0) return -1;
            }
          } 
        }
        runcount=i;          
      }    
    } else {
      wr_warn2(g,"unknown setting in the strategy: ", key);
    }    
    elem=elem->next;
  }

  //printf("\n runfound %d runnr %d guide not null: %d \n",runfound,runnr,guide!=NULL);  
  if (runfound && runnr<0 && guide!=NULL) {
    out=NULL; 
    *outstr=NULL;    
    return -1;
  } else if (!runfound && runnr<0 && guide!=NULL) {
    out=cJSON_Print(guide); 
    *outstr=out;    
  } else if (!runfound && runnr>=0 && guide!=NULL) {
    out=NULL; //cJSON_Print(guide); 
    *outstr=NULL;    
    //return -1;
  }

  return runcount;
}

int wr_parse_guide_strategy(glb* g, cJSON *obj) {
  cJSON *elem=NULL;

  if (json_isstring(obj) && json_valuestring(obj)!=NULL) {
    //printf("\nstrat %s\n",json_valuestring(obj));
    wr_parse_guide_strategy_set(g,json_valuestring(obj));
  } else if (json_isarray(obj)) {
    cJSON_ArrayForEach(elem, obj) {
      if (json_isstring(elem) && json_valuestring(elem)!=NULL) {
        //printf("\nstrat elem %s\n",json_valuestring(elem));
        wr_parse_guide_strategy_set(g,json_valuestring(elem));
      }  
    }  
  }
  return 0;
}

int wr_parse_guide_strategy_set(glb* g, char* stratname) {
  
  if (!strcmp(stratname,"negative_pref")) {
    (g->negpref_strat)=1;
  } else if (!strcmp(stratname,"positive_pref")) {
    (g->pospref_strat)=1;
  } else if (!strcmp(stratname,"hyper")) {
    (g->hyperres_strat)=1;  
  } else if (!strcmp(stratname,"unit")) {
    (g->res_shortarglen_limit)=1;  
  } else if (!strcmp(stratname,"double")) {
    (g->res_shortarglen_limit)=2;      
  } else if (!strcmp(stratname,"triple")) {
    (g->res_shortarglen_limit)=3;   
  } else if (!strcmp(stratname,"hardness_pref")) {
    (g->hardnesspref_strat)=1;       
  } else if (!strcmp(stratname,"query_focus")) {
    (g->queryfocus_strat)=1;   
  } else if (!strcmp(stratname,"knuthbendix_pref")) {
    (g->knuthbendixpref_strat)=1;     
  } else if (!strcmp(stratname,"prohibit_nested_para")) {
    (g->prohibit_nested_para)=1;    
  } else if (!strcmp(stratname,"prohibit_unordered_para")) {
    (g->prohibit_unordered_para)=1;
  } else if (!strcmp(stratname,"prohibit_deep_para")) {
    (g->prohibit_deep_para)=1;  
  } else if (!strcmp(stratname,"posunitpara")) {
    (g->posunitpara_strat)=1;     
  } else if (!strcmp(stratname,"max_ground_weight")) {
    (g->use_max_ground_weight)=1;  
  } else if (!strcmp(stratname,"max_weight")) {
    (g->use_max_weight)=1;   
  } else if (!strcmp(stratname,"pure_unit")) {
    (g->res_arglen_limit)=1;
    (g->res_strict_arglen_limit)=1;
  } else if (!strcmp(stratname,"hornpref")) {
    (g->use_hornpref)=1;    
  } else if (!strcmp(stratname,"posweightdoublepref")) {
    (g->use_posweightdoublepref)=1;    
  } else if (!strcmp(stratname,"negweightdoublepref")) {
    (g->use_negweightdoublepref)=1;   
  

  } else {
    wr_warn2(g,"unknown strategy: ", stratname);
  }

  return 0;
}





#ifdef __cplusplus
}
#endif


/* the keys of the clausification, read from the top level of a strategy text
   (or of -addkeys) before the input is parsed: cnf_naming N (0 off, N the
   naming threshold of the definitional clausification), cnf_pure 1 (the
   removal of clauses with a pure predicate, Reasoner/analyze.c). 0: ok, -1: an error
   of the strategy (printed). */

int wr_set_clausify_keys(char* text) {
  cJSON *obj, *it;
  int res=0;
  extern int wr_cnf_naming, wr_cnf_pure, wr_cnf_pred_elim, wr_cnf_eq_res_del, wr_cnf_neg_eqv, wr_cnf_def_onedir, wr_cnf_eq_axioms;
  extern int wr_eq_unfold, wr_flatten_goal, wr_eqpre_auto, wr_lpo_auto, wr_back_demod_auto, wr_sine_auto, wr_long_auto, wr_gj_auto, wr_urr_auto, wr_eqw_auto;
  extern int wr_presat, wr_presat_min_clauses;
  if (!text) return 0;
  obj=cJSON_Parse(text);
  if (!obj) return 0; // not json here: the strategy parser reports it
  if (cJSON_IsObject(obj)) {
    it=cJSON_GetObjectItem(obj,"cnf_naming");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<1000000) wr_cnf_naming=it->valueint;
      else { wr_errprint("the value of cnf_naming must be a number from 0 on"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"cnf_pure");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valueint==0 || it->valueint==1)) wr_cnf_pure=it->valueint;
      else { wr_errprint("the value of cnf_pure must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"cnf_pred_elim");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<=2) wr_cnf_pred_elim=it->valueint;
      else { wr_errprint("the value of cnf_pred_elim must be 0, 1 or 2"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"cnf_eq_axioms");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valueint==0 || it->valueint==1)) wr_cnf_eq_axioms=it->valueint;
      else { wr_errprint("the value of cnf_eq_axioms must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"cnf_eq_res_del");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valueint==0 || it->valueint==1)) wr_cnf_eq_res_del=it->valueint;
      else { wr_errprint("the value of cnf_eq_res_del must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"presat");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<=2) wr_presat=it->valueint;
      else { wr_errprint("the value of presat must be 0, 1 or 2"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"presat_min_clauses");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<1000000000) wr_presat_min_clauses=it->valueint;
      else { wr_errprint("the value of presat_min_clauses must be a number from 0 on"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"cnf_neg_eqv");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valueint==0 || it->valueint==1)) wr_cnf_neg_eqv=it->valueint;
      else { wr_errprint("the value of cnf_neg_eqv must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"cnf_def_onedir");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valueint==0 || it->valueint==1)) wr_cnf_def_onedir=it->valueint;
      else { wr_errprint("the value of cnf_def_onedir must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"eq_unfold");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<=2) wr_eq_unfold=it->valueint;
      else { wr_errprint("the value of eq_unfold must be 0, 1 or 2"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"flatten_goal");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<=2) wr_flatten_goal=it->valueint;
      else { wr_errprint("the value of flatten_goal must be 0, 1 or 2"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"eqpre_auto");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valueint==0 || it->valueint==1)) wr_eqpre_auto=it->valueint;
      else { wr_errprint("the value of eqpre_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"lpo_auto");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valueint==0 || it->valueint==1)) wr_lpo_auto=it->valueint;
      else { wr_errprint("the value of lpo_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"back_demod_auto");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<=1) wr_back_demod_auto=it->valueint;
      else { wr_errprint("the value of back_demod_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"pre_sine");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valuedouble==0 || it->valuedouble==1)) wr_pre_sine=it->valueint;
      else { wr_errprint("the value of pre_sine must be 0 or 1"); res=-1; }
    }
    {
      const char* pk[4]={"pre_sine_tol","pre_sine_depth","pre_sine_g","pre_sine_scope"};
      int* pv[4]={&wr_pre_sine_tol,&wr_pre_sine_depth,&wr_pre_sine_g,&wr_pre_sine_scope};
      int pmax[4]={1000,20,1000,2}, pmin[4]={1,0,0,1}, k;
      for(k=0;k<4;k++) {
        it=cJSON_GetObjectItem(obj,pk[k]);
        if (!it) continue;
        if (cJSON_IsNumber(it) && it->valueint>=pmin[k] && it->valueint<=pmax[k]) *(pv[k])=it->valueint;
        else { wr_errprint("the value of a pre_sine key is out of range"); res=-1; }
      }
    }
    it=cJSON_GetObjectItem(obj,"sine_auto");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valuedouble==0 || it->valuedouble==1)) wr_sine_auto=it->valueint;
      else { wr_errprint("the value of sine_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"long_auto");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valuedouble==0 || it->valuedouble==1)) wr_long_auto=it->valueint;
      else { wr_errprint("the value of long_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"gj_auto");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valuedouble==0 || it->valuedouble==1)) wr_gj_auto=it->valueint;
      else { wr_errprint("the value of gj_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"special_block");
    if (it) {
      if (cJSON_IsNumber(it) && it->valueint>=0 && it->valueint<=2) wr_special_block=it->valueint;
      else { wr_errprint("the value of special_block must be 0, 1 or 2"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"special_exe");
    if (it) {
      if (cJSON_IsString(it) && it->valuestring[0]) wr_special_exe=strdup(it->valuestring);
      else { wr_errprint("the value of special_exe must be a file name"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"helper_fd");
    if (it) {
      // a helper of the special block (Reasoner/rmain.c): the descriptor of the
      // print token of its call; not a pipe: the helper prints nothing
      wr_helper_mode=2;
#ifndef _WIN32
      struct stat sb;
      if (cJSON_IsNumber(it) && it->valueint>2 && !fstat(it->valueint,&sb) && S_ISFIFO(sb.st_mode)) {
        wr_print_token_fd=it->valueint;
        wr_helper_mode=1;
      }
#endif
    }
    it=cJSON_GetObjectItem(obj,"helper_stage");
    if (it && cJSON_IsNumber(it) && it->valueint>0) wr_helper_stage=it->valueint;
    it=cJSON_GetObjectItem(obj,"eqw_auto");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valuedouble==0 || it->valuedouble==1)) wr_eqw_auto=it->valueint;
      else { wr_errprint("the value of eqw_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"urr_auto");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valuedouble==0 || it->valuedouble==1)) wr_urr_auto=it->valueint;
      else { wr_errprint("the value of urr_auto must be 0 or 1"); res=-1; }
    }
    it=cJSON_GetObjectItem(obj,"compactstrats");
    if (it) {
      if (cJSON_IsNumber(it) && (it->valuedouble==0 || it->valuedouble==1)) wr_compactstrats=it->valueint;
      else { wr_errprint("the value of compactstrats must be 0 or 1"); res=-1; }
    }
  }
  cJSON_Delete(obj);
  return res;
}

/* the keys of the clausification from a strategy file (-strategy FILE) */

int wr_set_clausify_keys_file(char* filename) {
  FILE* fp;
  long len;
  char* buf;
  int res;
  if (!filename) return 0;
  fp=fopen(filename,"rb");
  if (!fp) return 0; // the strategy parser reports a missing file
  fseek(fp,0,SEEK_END); len=ftell(fp); fseek(fp,0,SEEK_SET);
  if (len<0 || len>10000000) { fclose(fp); return 0; }
  buf=malloc(len+1);
  if (!buf) { fclose(fp); return 0; }
  len=(long)fread(buf,1,len,fp); buf[len]=0;
  fclose(fp);
  res=wr_set_clausify_keys(buf);
  free(buf);
  return res;
}
