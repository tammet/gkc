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


 /** @file rmain.h
 *  Reasoner top level: initialisation and startup.
 *
 */


#ifndef DEFINED_RMAIN_H
#define DEFINED_RMAIN_H


#include "glb.h" 

/*
#define PROOF_FOUND_SIGNAL SIGUSR1
void sig_usr(int signo, siginfo_t *sinfo, void *context);
*/

/* the print token (Reasoner/rmain.c) */
extern int wr_print_token_fd;
int wr_take_print_token(void);
/* 1 in a helper of the special block with a print token; 2 in a helper
   without a valid one (it prints nothing) */
extern int wr_helper_mode;
extern int wr_helper_stage;
void wr_helper_quiet(void);
/* the wall time of the start of the call (Main/gkc.c) */
#include <time.h>
extern time_t wr_call_start_time;
extern int wr_call_mbsize;

int wg_run_reasoner(void *db, char* inputname, char* stratfile, int informat,  
                    char* outfilename, char* guidestr);
int wg_run_converter(void *db, char* inputname, char* stratfile, int informat, 
                     char* outfilename, char* guidestr);                    
int wr_print_all_clauses(glb* g, void* child_db);
void wr_print_clausify_counts(void* db);
extern char* wr_addkeys_text;
int wr_set_clausify_keys(char* text); // guide.c
int wr_set_clausify_keys_file(char* filename); // guide.c
extern int wr_cnf_pure; // the key cnf_pure (Parser/dbclausify.c)
extern int wr_cnf_eq_res_del; // the switch cnf_eq_res_del (Parser/dbclausify.c)
extern int wr_cnf_pred_elim; // the key cnf_pred_elim (Parser/dbclausify.c)
/*
int wg_run_reasoner_onestrat(
  void* db, int pid, char* outfilename, int iter, cJSON *guide, int givenguide, char *guidebuf, char* filename,
  void* kb_db, void *child_db, glb *kb_g, glb *rglb, glb* analyze_g, int* guideres);
*/
int wg_import_otter_file(void *db, char* filename, int iskb, int* informat);
int wg_import_otter_string(void *db, char* instr, int iskb, int* informat);
int wg_import_prolog_file(void *db, char* filename);
glb* wg_init_reasoner(void *db, int argc, char **argv);
int wr_init_active_passive_lists_from_one(glb* g, void* db, void* kb_db);

void wr_activate_from_termhash(glb* g, gint* hasharr);

void wr_show_stats(glb* g, int show_local_complex);
/* Reasoner/rstats.c: the print settings by the print level */
void wr_set_no_printout(glb* g);
void wr_set_tiny_printout(glb* g);
void wr_set_tiny_extra_printout(glb* g);
void wr_set_tiny_runs_printout(glb* g);
void wr_set_low_printout(glb* g);
void wr_set_normal_printout(glb* g);
void wr_set_medium_printout(glb* g);
void wr_set_detailed_printout(glb* g);
void wr_set_detailed_plus_printout(glb* g);

void print_datastructs(glb* g);
void wr_print_active_clauses(glb* g);

#endif
