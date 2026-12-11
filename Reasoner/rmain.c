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

 /** @file rmain.c
 *  Reasoner top level: initialisation and startup.
 *
 */

/* ====== Includes =============== */


#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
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
//#include <sys/signal.h>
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

static int wr_ground_sat_input_checked=0; // the key ground_sat: the input clauses were checked in this process

/* 1 when the check of the input clauses with its own time (ground_sat_input_ms)
   is still to come in this process: the loading of the first run then grounds
   nothing, and the check grounds every input clause in the order of the clause
   list, so the check has the same ground set and the same numbering of atoms
   whatever the run around it loads */
int wr_ground_sat_input_pending(glb* g) {
  return ((g->ground_sat_input_ms) && !(g->ground_sat_exp) && !wr_ground_sat_input_checked &&
          !(g->ground_sat_in_input) && (g->current_fork_nr)==0) ? 1 : 0;
}
#include "../cjson/cjson.h"
#include "../Db/dballoc.h"  // for ACONST_TRUE/FALSE
#include "../Db/dbmpool.h"

#ifdef __cplusplus
extern "C" {
#endif

  
/* ====== Private headers and defs ======== */

static void wr_set_no_printout(glb* g);
static void wr_set_tiny_printout(glb* g);
static void wr_set_tiny_extra_printout(glb* g);
static void wr_set_tiny_runs_printout(glb* g);
static void wr_set_low_printout(glb* g);
static void wr_set_normal_printout(glb* g);
static void wr_set_medium_printout(glb* g);

//static void wg_show_db_error(void* db);
//void wr_set_detailed_printout(glb* g);  

void show_cur_time(void);

int store_units_globally(glb* g);
void wr_store_offset_termhash(glb* g, gint* hasharr, int pos);
//#define GLOBAL_UNITS  // NB! do not enable with a shared kb: the code under
// this define adds clauses into the shared kb's own unit hashes from a query
// process, i.e. writes into the read-only kb segment

#define SHOW_SUBSUME_STATS
#define SHOW_MEM_STATS
#define SHOW_HASH_CUT_STATS

#define SUBSFLAG_CLAUSE_COUNT_LIMIT 10000 // no subs with active clauses if more active clauses
#define SINEORDER  

/* ======= Private protos ================ */

//#define DEBUG
//#undef DEBUG

//#define SHOWTIME
//#undef SHOWTIME

//#define PRINTERR

//#define SHOW_ADDED

//#define WEIGHT_PREFER_GOALS_ASSUMPTIONS 

void* wr_free_analyze_g(glb* g);

/* ====== Functions ============== */


#ifndef _WIN32
// set up signal handling
/*
volatile sig_atomic_t last_received_signal_pid = 0;

void sig_usr(int signo, siginfo_t *sinfo, void *context){
  if(signo == PROOF_FOUND_SIGNAL) {
    last_received_signal_pid=(long)sinfo->si_pid;
    printf("\nSignal %d from proc %ld caught!\n",PROOF_FOUND_SIGNAL,(long)sinfo->si_pid);    
  }
}
*/
#endif

/* The print token: when a call has forks, the parent makes a pipe before the
   forks, writes one byte into it and closes the write end. Every process with a
   result reads from the read end before it prints (wr_take_print_token): the
   kernel gives the one byte to one reader only, the byte does not come back,
   and an empty pipe without a writer returns 0 at once. So one call prints one
   result. The pipe has no name, only the processes of this call have it, and
   the kernel frees it when the last of them ends. -1: no token (no forks) */
int wr_print_token_fd=-1;

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
/* the pipe of the print token; on a failure the call runs without a token */
static void wr_make_print_token(void) {
  int fds[2], fl;
  char c=1;
  ssize_t n;
  wr_print_token_fd=-1;
  if (pipe(fds)) return;
  do { n=write(fds[1],&c,1); } while (n<0 && errno==EINTR);
  close(fds[1]);
  if (fds[0]<3) {
    // a call without standard input gets the read end as descriptor 0, which
    // a helper (a new gkc) treats as its input: move it to 3 or above
    int moved=fcntl(fds[0],F_DUPFD,3);
    close(fds[0]);
    if (moved<0) return;
    fds[0]=moved;
  }
  fl=fcntl(fds[0],F_GETFL);
  // non-blocking: a read can never wait, also if a write end stays open by mistake
  if (n!=1 || fl<0 || fcntl(fds[0],F_SETFL,fl|O_NONBLOCK)<0) { close(fds[0]); return; }
  wr_print_token_fd=fds[0];
}
#endif

/* a helper of the special block writes nothing but its proof: its standard
   output goes to /dev/null (wr_helper_quiet) and comes back when the helper
   gets the print token. -1: the output is not changed */
static int wr_helper_stdout=-1;
static int wr_helper_printing=0; // 1: the helper has the token and its output

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
/* at the exit of a helper: the exit code 0 tells the fork that started it that
   a proof is printed, so a helper without the token never ends with 0 */
static void wr_helper_atexit(void) {
  if (wr_helper_mode && !wr_helper_printing) _exit(1);
}
#endif

void wr_helper_quiet(void) {
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
  int nul;
  atexit(wr_helper_atexit);
  fflush(stdout);
  // above 2: gkc treats a descriptor 0 as its input
  wr_helper_stdout=fcntl(1,F_DUPFD,3);
  if (wr_helper_stdout<0) return;
  nul=open("/dev/null",O_WRONLY);
  if (nul<0 || dup2(nul,1)<0) {
    if (nul>=0) close(nul);
    close(wr_helper_stdout); wr_helper_stdout=-1;
    return;
  }
  close(nul);
#endif
}

/* 1 when this process may print its result: it read the byte of the print
   token, or the call has no token. From here on SIGALRM stays blocked, so that
   a time limit does not cut the print */
int wr_take_print_token(void) {
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
  sigset_t set;
  char c;
  ssize_t n;
  if (wr_print_token_fd<0) return 1;
  // a helper whose saved output is gone could not print: it leaves the token
  if (wr_helper_mode && (wr_helper_stdout<0 || fcntl(wr_helper_stdout,F_GETFD)<0)) return 0;
  sigemptyset(&set);
  sigaddset(&set,SIGALRM);
  sigprocmask(SIG_BLOCK,&set,NULL);
  do { n=read(wr_print_token_fd,&c,1); } while (n<0 && errno==EINTR);
  if (n<0 && errno!=EAGAIN) fprintf(stderr,"print token: read error %d\n",errno);
  if (n==1 && wr_helper_mode) {
    // a helper with the token: its proof goes to the output of the call
    fflush(stdout);
    if (dup2(wr_helper_stdout,1)>=0) wr_helper_printing=1;
    close(wr_helper_stdout);
    wr_helper_stdout=-1;
  }
  return n==1;
#else
  return 1;
#endif
}

int wr_helper_mode=0;
int wr_helper_stage=0; // a helper: its stage of the special block, from 1 (key helper_stage)
time_t wr_call_start_time=0; // set in main (Main/gkc.c), before the input is read
int wr_call_mbsize=0; // -mbsize of the call (Main/gkc.c), passed on to a helper

#ifdef __linux__
/* The special block (Reasoner/makeguide.c): the last fork runs the stages of
   this call one after the other, each in a helper. The fork makes a child; the
   child asks the kernel for SIGKILL when the fork ends (PR_SET_PDEATHSIG, which
   stays after execv), ends at once when the fork has already ended, and
   becomes a new gkc by execv: one process, the same input and print options,
   the strategy text of the stage and the descriptor of the print token, and no
   time limit of its own (its runs have limits; the end of the call ends it
   with the fork). The fork waits for each helper without using the processor.
   Returns 1 when a helper printed a proof (its exit code 0), else 0: also
   when fork or execv fails or a helper crashes; the fork then goes on with its
   own runs. A stage starts only when the call has 20 s left */
#define SPECIAL_MIN_SECONDS_LEFT 20
/* the wall time of all helpers of a call together: each helper gets the rest
   as an alarm before execv; the alarm stays after execv, a helper has no
   handler for it (no -seconds), so it ends without output; it is blocked
   while a helper prints (wr_take_print_token) */
#define SPECIAL_HELPER_SECONDS 20

static int wr_run_special_helpers(void* db, char* inputname) {
  int i, k, st;
  pid_t me=getpid(), c, w;
  char text[SPECIAL_STAGE_MAXTEXT], pl[24], names[4096], *nm;
  char* argv[80];
  const char* exe=(wr_special_exe ? wr_special_exe : "/proc/self/exe");
  char mb[24];
  long maxsec=(long)(dbmemsegh(db)->max_seconds), left;
  time_t start=time(NULL);
  for(i=0;i<special_stage_count();i++) {
    if (!(wr_special_stages & (1<<i))) continue;
    left=SPECIAL_HELPER_SECONDS-(long)(time(NULL)-start);
    if (left<1) {
      if ((dbmemsegh(db)->printlevel)>11) printf("\n%% special stage %d: not started, the %d s of the helpers are used\n",i+1,SPECIAL_HELPER_SECONDS);
      return 0;
    }
    if (maxsec && maxsec-(long)(time(NULL)-wr_call_start_time)<SPECIAL_MIN_SECONDS_LEFT) {
      if ((dbmemsegh(db)->printlevel)>11) printf("\n%% special stage %d: not started, under %d s left\n",i+1,SPECIAL_MIN_SECONDS_LEFT);
      return 0;
    }
    if (special_stage_text(i,text,SPECIAL_STAGE_MAXTEXT,wr_print_token_fd)<0) continue;
    k=0;
    argv[k++]="gkc";
    if (dbmemsegh(db)->tptp) argv[k++]="-tptp";
    if (dbmemsegh(db)->json) argv[k++]="-json";
    argv[k++]="-parallel"; argv[k++]="1";
    if (wr_call_mbsize>0) {
      snprintf(mb,sizeof(mb),"%d",wr_call_mbsize);
      argv[k++]="-mbsize"; argv[k++]=mb;
    }
    snprintf(pl,sizeof(pl),"%d",(int)(dbmemsegh(db)->printlevel));
    argv[k++]="-print"; argv[k++]=pl;
    argv[k++]="-strategytext"; argv[k++]=text;
    if (wr_addkeys_text) { argv[k++]="-addkeys"; argv[k++]=wr_addkeys_text; }
    // the input: gkc joins its input files with spaces (Main/gkc.c)
    if (strlen(inputname)>=sizeof(names)) return 0;
    strcpy(names,inputname);
    for(nm=strtok(names," ");nm && k<78;nm=strtok(NULL," ")) argv[k++]=nm;
    argv[k]=NULL;
    fflush(stdout);
    c=fork();
    if (c<0) return 0;
    if (c==0) {
      if (prctl(PR_SET_PDEATHSIG,SIGKILL)==-1 || getppid()!=me) _exit(1);
      signal(SIGALRM,SIG_DFL);
      alarm((unsigned int)left);
      execv(exe,argv);
      _exit(127);
    }
    do { w=waitpid(c,&st,0); } while (w<0 && errno==EINTR);
    if (w==c && WIFEXITED(st) && WEXITSTATUS(st)==0) return 1;
    if ((dbmemsegh(db)->printlevel)>11) {
      if (w==c && WIFEXITED(st)) printf("\n%% special stage %d: no proof, exit %d\n",i+1,WEXITSTATUS(st));
      else if (w==c && WIFSIGNALED(st)) printf("\n%% special stage %d: no proof, signal %d\n",i+1,WTERMSIG(st));
    }
  }
  return 0;
}
#endif

static int wr_apply_addkeys(cJSON* guide); // the test option -addkeys

/* the input file name into g->filename (a buffer of MAX_FILENAME_LEN bytes
   from wr_glb_init_local_complex): a longer name gets a buffer of its own
   length, so the name is always whole and terminated */

static void wr_set_filename(glb* g, char* filename) {
  size_t n=strlen(filename);
  if (n>=MAX_FILENAME_LEN) {
    char* buf=wr_str_new(g,(int)n+1);
    if (!buf) return;
    wr_str_free(g,(g->filename));
    (g->filename)=buf;
  }
  strcpy((g->filename),filename);
}

int wg_run_reasoner(void *db, char* inputname, char* stratfile, int informat,  
                    char* outfilename, char* guidestr) {
  glb* g;    // our g (globals)
  glb* kb_g; // our copy of the g (globals) of the external shared db 
  glb* rglb=NULL; // ptr to g (globals) of the external shared db 
  void* kb_db;
  void* child_db;
  //void* tmp_db;
  void* local_db; // this will be set to the local db copy in all cases
  int res=1;
  int default_print_level=10;
  int iter,guideres=0,tmp,propres;
  char* guidebuf=NULL;
  cJSON *guide=NULL;
  int clause_count=0;
  //int have_shared_kb=0; // set to 1 if external shared db present
  char* guidetext;
  int exit_on_proof=1; // set to 0 to clean memory and not call exit at end
  int givenguide=0;
  glb* analyze_g;
  char* filename=NULL;  
  int forkslive=0, forkscreated=0, maxforks=2, forknr, err, cpid, i;
  clock_t curclock;
  float total_seconds,total_dseconds;
  int forkpids[64];

  wr_conj_sym_reset(); // the tables of conj_sym_weight are made again for this problem
  wr_eqp_reset(); // and the clause lists of eq_unfold and flatten_goal
  //printf("\n guidestr %s\n",guidestr);
  if (!stratfile && (!guidestr || !strncmp(guidestr,"LTBSPECIAL",10))) {
    //guide=wr_parse_guide_file(argc,argv,&guidebuf);  
    givenguide=0;  
  } else if (stratfile) {
    guide=wr_parse_guide_file(stratfile,&guidebuf);
    givenguide=1;
  } else if (guidestr) {
    guide=wr_parse_guide_str(guidestr);  
    givenguide=1;
  }
  if (guide==NULL && givenguide) {
    if (guidebuf!=NULL) sys_free(guidebuf);
    return -1;
  }
  if (guide && cJSON_IsArray(guide)) {
    wr_errprint("top-level strategy must be an object; put run objects in a runs array");
    if (guidebuf!=NULL) sys_free(guidebuf);
    cJSON_Delete(guide);
    return -1;
  }
  filename=inputname;
#ifdef SHOWTIME
  //wr_printf("Guide parsed.\n");
  //wr_printf("\ndb is %d \n",(int)((gint)db));
  //show_cur_time();
#endif
  // kb_db is set to parent db
  kb_db=db_get_kb_db(db);
  //printf("\nwg_run_reasoner starts now db is %lx and db->kb_db is %lx \n",(unsigned long int)db,(unsigned long int)(dbmemsegh(db)->kb_db));
  if (kb_db) {
    // separate child_db and kb_db
    // from now one var db will point to the parent, i.e. kb_db
#ifdef DEBUG
    wr_printf("\nseparate child_db and kb_db\n");
#endif      
    //printf("\ng_run_reasoner found separate child_db and kb_db\n");
    local_db=db;    
    //have_shared_kb=1;
    child_db=db;
    db=kb_db;    

    rglb=db_rglb(db); // this is the internal g of db
    kb_g=sys_malloc(sizeof(glb)); // this is a new malloced g
    // copy rglb stuff to g
    memcpy(kb_g,rglb,sizeof(glb));
    // now kb_g should contain the same things as rglb
    // set the db ptr of kb_g to the shared db
    (kb_g->db)=kb_db; 
    //printf("\nwg_run_reasoner CP1 now db is %lx and kb_db is %lx \n",(unsigned long int)db,(unsigned long int)kb_db);
#ifdef DEBUG       
    wr_printf("\n** input stats for kb_g ****** \n");
    show_cur_time();
    wr_show_in_stats(kb_g);
    wr_printf("\n");
#endif   
  } else {
    // just one single db 
#ifdef DEBUG
    printf("\njust one single db \n");
#endif 
    //have_shared_kb=0;
    local_db=db;    
    child_db=db;
    kb_db=db;
    kb_g=NULL;
  }
  analyze_g=wr_glb_new_simple(db);
  if (kb_g!=NULL) {
    (analyze_g->kb_g)=kb_g; // points to the copy of globals of the external kb
  }
  (analyze_g->child_db)=child_db;
  (analyze_g->local_db)=child_db;
  (analyze_g->db)=db; 
  (analyze_g->varbanks)=wr_vec_new(analyze_g,NROF_VARBANKS*NROF_VARSINBANK);
  (analyze_g->varstack)=wr_cvec_new(analyze_g,NROF_VARBANKS*NROF_VARSINBANK); 
  (analyze_g->varstack)[1]=2; // first free elem  
  (analyze_g->in_has_fof)=informat;
  if (outfilename) (analyze_g->outfilename)=outfilename;
  //printf("\nto call wr_analyze_clause_list\n");
  if (wr_cnf_eq_res_del && db==child_db && kb_g==NULL) {
    // the switch cnf_eq_res_del: equality resolution with deletion, before cnf_pure
    int nlits=0, ncl=wr_cnf_eq_res_delete(analyze_g,db,&nlits);
    if ((dbmemsegh(db)->printlevel)>15) printf("%% cnf_eq_res_del: %d clauses, %d literals removed\n",ncl,nlits);
  }
  if (wr_cnf_pure && db==child_db && kb_g==NULL) {
    // the key cnf_pure: the clauses with a pure predicate, before the analysis
    int npure=wr_cnf_pure_eliminate(analyze_g,db);
    if ((dbmemsegh(db)->printlevel)>15) printf("%% cnf_pure: removed %d clauses\n",npure);
  }
  if (wr_cnf_pred_elim && db==child_db && kb_g==NULL) {
    // the key cnf_pred_elim: bounded predicate elimination; 1 only for a problem
    // without equality, 2 also with equality (flattened resolvents)
    gint eqsymb=wr_cnf_has_equality(analyze_g,db);
    int nelim=(((!eqsymb || wr_cnf_pred_elim==2) && !wr_cnf_has_arith(analyze_g,db)) ? wr_cnf_pred_eliminate(analyze_g,db,eqsymb) : 0);
    if ((dbmemsegh(db)->printlevel)>15) printf("%% cnf_pred_elim: eliminated %d predicates\n",nelim);
  }
  if (wr_presat && db==child_db && kb_g==NULL) {
    // the key presat: the input presaturation (Reasoner/analyze.c), before the analysis
    wr_presat_clauses(analyze_g,db,wr_presat,(dbmemsegh(db)->printlevel)>15);
  }
  tmp=wr_analyze_clause_list(analyze_g,db,child_db);
  if (wr_cnf_eq_axioms && db==child_db && kb_g==NULL) {
    // the key cnf_eq_axioms: the names of the equality axioms that the runs with
    // instgen make (before the forks: an encoding of a string allocates)
    wr_cnf_eq_axioms_prepare(analyze_g,db);
  }
  if ((dbmemsegh(db)->printlevel)>15) wr_print_clausify_counts(child_db); // above the default level 15
  //printf("\nreturned from wr_analyze_clause_list\n");
  if (!givenguide) {
    if (guidestr && !strncmp(guidestr,"LTBSPECIAL",10)) {
      //(dbmemsegh(db)->max_forks)=2;
      guidebuf=make_auto_guide(analyze_g,kb_g,1);     
      guide=wr_parse_guide_str(guidebuf); 
      if (guide==NULL) {  return -1; } 
      //if (guidebuf!=NULL) wr_free(g,(void*)guidebuf);
      if (guidebuf!=NULL) { sys_free(guidebuf); guidebuf=NULL; }

    } else if (guidestr!=NULL) {      
      guide=wr_parse_guide_str(guidestr);       
      if (guide==NULL) {  return -1; } 
    } else {
      { // the key ground_block of -addkeys, which the schedule builder reads;
        // default 1: the block is in the automatic schedule; the browser
        // build has no prop block
        extern int wr_ground_block;
        cJSON *ak=(wr_addkeys_text ? cJSON_Parse(wr_addkeys_text) : NULL), *gb;
#ifdef __EMSCRIPTEN__
        wr_ground_block=0;
#else
        wr_ground_block=1;
#endif
        if (ak) {
          gb=cJSON_GetObjectItem(ak,"ground_block");
          if (gb && cJSON_IsNumber(gb) && gb->valueint>=0) wr_ground_block=(gb->valueint>2 ? 2 : gb->valueint);
          cJSON_Delete(ak);
        }
      }
      guidebuf=make_auto_guide(analyze_g,kb_g,0);     
      guide=wr_parse_guide_str(guidebuf);       
      if (guide==NULL) {  return -1; } 
      //if (guidebuf!=NULL) wr_free(g,(void*)guidebuf);
      if (guidebuf!=NULL) { sys_free(guidebuf); guidebuf=NULL; }
      { // the key ground_block: when the block has a check run, the input
        // clauses are copied before the forks, and every check reads the copies
        extern int wr_ground_block, wr_ground_block_has_check;
        if (wr_ground_block && wr_ground_block_has_check && db==child_db) {
          clock_t c0=clock();
          long nc=wr_ground_copy_input(analyze_g,db);
          if ((dbmemsegh(db)->printlevel)>15)
            printf("%% ground_block: %ld input clauses copied for the checks, %ld ms, %ld bytes\n",nc,
              (long)(((double)(clock()-c0)*1000.0)/CLOCKS_PER_SEC),wr_ground_copy_bytes());
        }
      }
    }
  }
  if (wr_apply_addkeys(guide)) return -1; // the test option -addkeys
  if (db==child_db && kb_g==NULL) {
    // the run keys eq_unfold and flatten_goal (Reasoner/eqpreproc.c): a clause
    // list for each pair of the runs, once, before the forks
    wr_eqp_prepare(analyze_g,db,guide,(dbmemsegh(db)->printlevel)>15);
  }
  
  int pid=1,stat;
  int special_done=0; // the special block has been run by this fork
  forkscreated=0;
  forkslive=0;  
#if defined(_WIN32) || defined(__EMSCRIPTEN__)
  maxforks=0;
  pid=1;
#else  
  /*
  struct sigaction sa;
  //sa.sa_handler = sig_usr;
  sigemptyset(&sa.sa_mask);
  sigaddset(&sa.sa_mask, PROOF_FOUND_SIGNAL);
  sa.sa_flags = SA_SIGINFO; // | SA_RESETHAND; 
  sa.sa_sigaction = sig_usr;
  */                        

  maxforks=(dbmemsegh(local_db)->max_forks); 
  //printf("\ndbmemsegh(db)->max_forks %ld dbmemsegh(local_db)->max_forks %ld\n",
  //      dbmemsegh(db)->max_forks, dbmemsegh(local_db)->max_forks); 
  if (maxforks>64) maxforks=64;
  if (maxforks==1) maxforks=0;
  if (maxforks>1) wr_make_print_token();
  setbuf(stdout, 0);
  for(forknr=0; forknr<maxforks; forknr++) {
    pid=fork();

    //printf("\nfork pid %d forknr %d\n",pid,forknr);
    //fflush(stdout);

    if (pid<0) {
      // fork fails
      printf("\nerror: fork nr %d fails with pid %d\n",forknr,pid);         
      fflush(stdout);
      break;
    } else if (pid==0) {
      // child
      //printf("\nafter fork nr %d with pid 0 (child)\n",forknr);
#ifdef __linux__      
      // make child to terminate if parent terminates
      tmp = prctl(PR_SET_PDEATHSIG, SIGTERM);
      if (tmp == -1) { printf("\nparent died for fork %d, exiting\n", forknr); exit(1); }
      // test in case the original parent exited just
      // before the prctl() call
      if (getppid() == 1) exit(1);
#endif      
      break;
    } else {
      // parent
      forkpids[forkscreated]=pid;     
      forkscreated++;
      forkslive++;
      /*
      if(sigaction(PROOF_FOUND_SIGNAL, &sa, NULL) == -1) {
        printf("\nSignal %d checking error in parent\n",PROOF_FOUND_SIGNAL);
      } else {
        printf("\nSignal %d checking successful in parent",PROOF_FOUND_SIGNAL);
      } 
      */
    }       
  }
#endif 
 
 
  // forks have been created
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)  
  if (pid && forkscreated) {
    // only parent performs this loop
    while(forkslive) {      
      if (!givenguide && guidestr && !strncmp(guidestr,"LTBSPECIAL",10)) {
        //printf("\n(dbmemsegh(db)->min_strat_timeloop_nr) %ld\n",(dbmemsegh(db)->min_strat_timeloop_nr));
        //fflush(stdout);        
        if ((dbmemsegh(db)->min_strat_timeloop_nr)<3) {
          alarm(60);
        } else {  
          alarm(200);
        }          
      }       
      cpid=waitpid(-1,&stat, 0);

      //printf("\nwaitpid ended for cpid %d\n",cpid);
      //fflush(stdout);

      if (WIFEXITED(stat)) {

        //printf("\nWIFEXITED(stat) true for cpid %d\n",cpid);
        //fflush(stdout);

        err = WEXITSTATUS(stat);

        //printf("Child inside subprocess checking %d terminated with status err: %d\n", cpid, err); 
        //fflush(stdout);

        //printf("last_received_signal_pid: %d\n", last_received_signal_pid);
        forkslive--;  
        // remove cpid from pid array      
        for(i=0;i<forkscreated;i++) {          
          if (forkpids[i]==cpid) { //} && last_received_signal_pid!=cpid) {
            //printf("\ni %d removing cpid %d from forkpids[i] %d\n",i,cpid,forkpids[i]);
            forkpids[i]=0;
            break;
          }
        }
        if (err==0) {
          // a fork printed a proof: no time-limit line may follow it
          alarm(0);
          //printf("\nerr==0\n");
          // proof found, kill all children
          for(i=0;i<forkscreated;i++) {
            if (forkpids[i]) { //} && last_received_signal_pid!=forkpids[i]) {
              // kill pid
              //printf("\ni %d killing cpid forkpids[i] %d from forkpids\n",i,forkpids[i]);
              kill(forkpids[i], SIGKILL);
            }
          }  
          //break;
          if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);
          exit(0);
        }        
      }
      
      //printf("\nin forkslive loop\n");
      //fflush(stdout);

    } 

    //printf("\nout of forkslive loop\n");
    //fflush(stdout);
    // every fork has ended: the token of this call is no longer needed
    if (wr_print_token_fd>=0) { close(wr_print_token_fd); wr_print_token_fd=-1; }
  }
#endif
  for(iter=0; 1; iter++) { 
    // check if this process needs to run this iter
    // two forks case:
    // fork 0: 0, 2, 4, 6, ...
    // fork 1: 1, 3, 5, 7, ...
    // three forks case:
    // fork 0: 0, 3, 6, 9, ...
    // fork 1: 1, 4, 7, 10, ... 
    // fork 2: 2, 5, 8, 11, ...
    // parent should not do this loop at all if there are forks
    if (pid && forkscreated) break;
    
    // child should only take some iters and pass others:
    //printf("\niter %d pid %d maxforks %d forknr %d (iter div maxforks) %d\n",iter,pid,maxforks,forknr,(iter % maxforks));
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)     
#ifdef __linux__
    // the special block: the last fork of a call of four processes or more
    // runs its stages at its first run after the 1 s block
    if (!pid && maxforks>=4 && forknr==maxforks-1 && wr_special_stages && !special_done &&
        wr_special_start_run>=0 && iter>=wr_special_start_run && (iter % maxforks)==forknr) {
      special_done=1;
      if (inputname && !outfilename && wr_print_token_fd>=0 && wr_run_special_helpers(db,inputname)) {
        fflush(stdout);
        exit(0);
      }
    }
#endif
    if (!pid && maxforks && ((iter % maxforks)!=forknr)) continue; 
#endif        
#ifdef DEBUG    
    //wr_printf("\n**** run %d starts\n",iter+1);    
#endif
    /*
    if (g->print_flag) {
      printf("\n**** run %d starts\n",iter+1);
      fflush(stdout);     
    }  
    */

    /*
    wg_run_reasoner_onestrat(
      db, pid, outfilename, iter, guide, givenguide, guidebuf, filename,
      kb_db, child_db, kb_g, rglb, analyze_g, &guideres);
    continue;  
    */

    curclock=clock();
    total_seconds = (float)(curclock - (dbmemsegh(local_db)->allruns_start_clock)) / CLOCKS_PER_SEC;
    total_dseconds = (float)(curclock - (dbmemsegh(local_db)->allruns_start_clock)) / 
                      ((float)CLOCKS_PER_SEC / 10.0);
    //printf("\ntotal_seconds %f max_seconds %d \n",total_seconds,(dbmemsegh(local_db)->max_seconds));
    if ((dbmemsegh(local_db)->max_seconds) && 
        (total_seconds>(dbmemsegh(local_db)->max_seconds))) {
      res=2;    
      break;
    }
    if ((dbmemsegh(local_db)->max_dseconds) && 
        (total_dseconds>(dbmemsegh(local_db)->max_dseconds))) {
      res=2;    
      break;
    }

    g=wr_glb_new_simple(db);
    (dbmemsegh(local_db)->local_g)=(glb*)g; // for cleaning in signal
    // init local_db
    (g->local_db)=local_db;
    // copy memsegh guiding stuff to g
    if (dbmemsegh(local_db)->tptp) {
      (g->print_tptp)=1;        
      (g->print_fof_conversion_proof)=1;
      (g->print_clauses_tptp)=1;
      (g->print_proof_tptp)=1;   
      (g->use_comp_arithmetic)=1;
    } else {
      (g->print_tptp)=0;        
      (g->print_fof_conversion_proof)=0; 
      (g->print_clauses_tptp)=0;
      (g->print_proof_tptp)=0;
      (g->use_comp_arithmetic)=1;
    }
    if (dbmemsegh(local_db)->json) {
      (g->print_json)=1; 
      (g->print_clauses_json)=1;
      if (g->print_tptp) {
        wr_errprint("do not set both tptp and json output parameters at the same time");    
        return -1;
      }
    }    

    (g->print_level_flag)=(dbmemsegh(local_db)->printlevel);
    (g->print_derived)=(dbmemsegh(local_db)->printderived);
    (g->max_seconds)=(dbmemsegh(local_db)->max_seconds);
    (g->max_dseconds)=(dbmemsegh(local_db)->max_dseconds);

    // copy analyze_g stats to g for easier handling
    wr_copy_sin_stats(analyze_g,g);    
    /*
    if (dbmemsegh(local_db)->printlevel) (g->print_level_flag)=(dbmemsegh(local_db)->printlevel);
    if (dbmemsegh(local_db)->printderived) (g->print_derived)=(dbmemsegh(local_db)->printderived);
    if (dbmemsegh(local_db)->max_seconds) (g->max_seconds)=(dbmemsegh(local_db)->max_seconds);
    if (dbmemsegh(local_db)->max_dseconds) (g->max_dseconds)=(dbmemsegh(local_db)->max_dseconds);
    */
    
    if (kb_g!=NULL) {      
      (g->kb_g)=kb_g; // points to the copy of globals of the external kb
    }  
    if (g==NULL) {
      wr_errprint("cannot allocate enough memory during reasoner initialization");
      if (guidebuf!=NULL) free(guidebuf);
      if (guide!=NULL) cJSON_Delete(guide);
      sys_free(g); 
      if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);
      return -1;
    }   
#ifdef DEBUG
    wr_printf("\nnow db is %ld and child_db is %ld \n",(gint)db,(gint)child_db);
#endif    
    (g->child_db)=child_db;
    (g->db)=db;
    (g->local_db)=local_db;
     
    (g->current_run_nr)=iter;
    (g->current_fork_nr)=forkslive;
    (g->print_level_flag)=(dbmemsegh(local_db)->printlevel);
    (g->print_derived)=(dbmemsegh(local_db)->printderived);
    (g->max_seconds)=(dbmemsegh(local_db)->max_seconds);
    (g->max_dseconds)=(dbmemsegh(local_db)->max_dseconds);
    if (outfilename) (g->outfilename)=outfilename;   

    if (iter==0) (g->allruns_start_clock)=clock();    
    guidetext=NULL;
    guideres=wr_parse_guide_section(g,guide,iter,&guidetext,-1); 
    // conj_sym_weight (default 20) is off with an attached kb (-usekb): its table
    // of query symbols reads the URIs of one database only (Reasoner/conjweight.c)
    if (kb_g) (g->conj_sym_weight)=0;
    { extern int wr_ground_block;
      if (wr_ground_block==2 && !givenguide && guideres>=0 && !guidetext) {
        // the key ground_block 2 (the block alone, a test form): past the runs of
        // the block the process stops, with no ordinary search of the top level;
        // a fork exits with a code other than 0 (0 tells the parent that a proof
        // was found) and prints nothing, so the parent waits for the others
        sys_free(g); res=2;
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
        if (!pid && maxforks) { fflush(stdout); exit(1); }
#endif
        break;
      }
    }
    if ((g->instgen_runs)>1 && (g->instgen_strat) && (iter%(g->instgen_runs))!=0) {
      // the test key instgen_runs k: the instgen keys (with ground_sat, which
      // they need) only in the runs 0, k, 2k, ...; the other runs as without them
      (g->instgen_strat)=0; (g->instgen_dismatch)=0; (g->ground_sat)=0;
    }
    if (g->urr_equality==1 && (!wr_cnf_eq_axioms || kb_g || db!=child_db ||
                               guideres==10 || !wr_urr_enabled(g)))
      g->urr_equality=0;
    wr_arithinst_configure(g);
    //printf("\nguideres %d\n",guideres);
    if (dbmemsegh(local_db)->printlevel) (g->print_level_flag)=(dbmemsegh(local_db)->printlevel);
    if (dbmemsegh(local_db)->printderived) (g->print_derived)=(dbmemsegh(local_db)->printderived);

    /*
    if (g->print_flag) {
      printf("\n**** run %d starts\n",iter+1);
      fflush(stdout);     
    }  
    */
    // (g->cl_maxkeep_depthlimit)=10;  // TESTING
    // (g->res_shortarglen_limit)=3; // TESTING
    // (g->posunitpara_strat)=1; // TESTING
    // (g->use_strong_unit_cutoff)=1; // TESTING
    // (g->pick_given_queue_ratio)=100; // TESTING
    // (g->cl_maxkeep_sizelimit)=30; // TESTING

    if (guideres<0) {
      // error in guide requiring stop
      if (guidebuf!=NULL) free(guidebuf);
      if (guide!=NULL) cJSON_Delete(guide);
      if (guidetext) free(guidetext);
      (g->guidetext)[0]=0;
      sys_free(g);
      if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);
      return -1;
    } else if (guidetext) {
      tmp=strlen(guidetext);
      if (tmp>=MAX_GUIDETEXT_LEN) tmp=MAX_GUIDETEXT_LEN-2;
      memcpy(g->guidetext,guidetext,tmp+1);
      (g->guidetext)[tmp]=0; // a text cut to the array's length gets its terminator
    }
    if (!(g->print_flag)) (g->print_level_flag)=0;
    if ((g->print_level_flag)<0) (g->print_level_flag)=default_print_level;
    if ((g->print_level_flag)==0) wr_set_no_printout(g);
    else if ((g->print_level_flag)<=10) wr_set_tiny_printout(g);
    else if ((g->print_level_flag)<=11) wr_set_tiny_extra_printout(g);
    else if ((g->print_level_flag)<=12) wr_set_tiny_runs_printout(g);
    else if ((g->print_level_flag)<=15) wr_set_low_printout(g);
    else if ((g->print_level_flag)<=20) wr_set_normal_printout(g);
    else if ((g->print_level_flag)<=30) wr_set_medium_printout(g);
    else if ((g->print_level_flag)<=50) wr_set_detailed_printout(g);    
    else wr_set_detailed_plus_printout(g);

    if (iter==0 && g->literal_selection && g->print_flag && g->print_level_flag>=15) {
      wr_printf("%% literal_selection input: clauses %ld horn %ld unit %ld ground %ld\n",
        (long)analyze_g->in_clause_count,(long)analyze_g->in_horn_clause_count,
        (long)analyze_g->in_unit_clause_count,(long)analyze_g->in_ground_clause_count);
    }
    if ((g->print_flag) && (g->print_runs)) {      
      if (guidetext!=NULL) {   
        if (maxforks) {
          wr_printf("\n**** run %d fork %d starts with strategy\n",iter+1,forkslive); 
        } else {
          wr_printf("\n**** run %d starts with strategy\n",iter+1);   
        }
        wr_printf("%s\n",guidetext);
      } else {
        if (maxforks) {
          wr_printf("\n**** run %d fork %d starts with strategy\n",iter+1,forkslive);
        } else {
          wr_printf("\n**** run %d starts with strategy\n",iter+1);
        }
      }
    }
    if (guidetext) { free(guidetext); guidetext=NULL; } // content already copied to g->guidetext above
    (g->cl_keep_weightlimit)=(g->cl_maxkeep_weightlimit);
    (g->cl_keep_sizelimit)=(g->cl_maxkeep_sizelimit);
    (g->cl_keep_depthlimit)=(g->cl_maxkeep_depthlimit);
    (g->cl_keep_lengthlimit)=(g->cl_maxkeep_lengthlimit);   
    if (WR_AVATAR(g)) {
      if (kb_g || db!=child_db || guideres==10 || g->in_answer_clause_count ||
          !g->store_history || !g->print_proof_tptp || g->print_json) {
        g->avatar=0;
      } else {
        g->ground_sat=0;
        g->ground_check_run=0;
        g->ground_sat_input_only=0;
        g->ground_join=0;
        g->propagate=0;
        g->propgen_strat=0;
        g->instgen_strat=0;
        g->arith_instantiation=0;
        g->unit_propagate=0;
        g->unit_backsubsume=0;
        // avatar_simp bit 4: unit-resulting resolution stays, with the joined support of its parents
        if (!((g->avatar_simp)&4)) g->unit_resulting_resolution=0;
        g->use_strong_unit_cutoff=0;
        g->double_cut_exact=0;
        g->double_cut_pick_match=0;
        g->demod_unoriented=0;
        // avatar_simp bit 1: the matched unit cut and unit subsumption stay, under the support test
        if (!((g->avatar_simp)&1)) {
          g->unit_cut_match=0;
          g->unit_subsume_match=0;
        }
        g->demod_source=0;
        g->hyperres_strat=0;
        g->relaxed_hyperres_strat=0;
        if (!wr_avatar_init(g)) {
          wr_glb_free_local_simple(g);
          sys_free(g);
          return -1;
        }
      }
    }
    // clause_split: without the key avatar; the names are kept in the state of the key avatar
    if (g->clause_split) {
      if (WR_AVATAR(g) || kb_g || db!=child_db || guideres==10 || g->in_answer_clause_count ||
          !g->store_history || !g->print_proof_tptp || g->print_json || !wr_csplit_init(g)) {
        g->clause_split=0;
      }
    }
    tmp=wr_glb_init_shared_complex(g); // creates and fills in shared tables, substructures, etc: 0.03 secs
    if (tmp) {
      wr_errprint("cannot init shared complex datastructures");
      if (guidebuf!=NULL) free(guidebuf);
      if (guide!=NULL) cJSON_Delete(guide); 
      wr_glb_free_shared_complex(g);
      sys_free(g);
      return -1; 
    }  
    tmp=wr_glb_init_local_complex(g); // creates and fills in local tables, substructures, etc: fast
    if (tmp) {
      wr_errprint("cannot init local complex datastructures");
      if (guidebuf!=NULL) free(guidebuf);
      if (guide!=NULL) cJSON_Delete(guide); 
      wr_glb_free_shared_complex(g);
      wr_glb_free_local_complex(g);
      sys_free(g);
      if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);
      return -1; 
    }   
    // the weights and the precedence of KBO (keys kbo_weights, kbo_precedence), before the first comparison
    wr_kbo_scheme_init(g,(db!=child_db) || (kb_g!=NULL));
    if (filename) {
      wr_set_filename(g,filename);
    } else {
      strcpy((g->filename),"input_text");
    }  
    if (outfilename) (g->outfilename)=outfilename;  
#ifdef SHOWTIME    
    wr_printf("\nto call wr_init_active_passive_lists_from_all\n");
    show_cur_time();
#endif

    if (db!=child_db) {
      //printf("\nshared database used\n");
      (g->print_fof_conversion_proof)=0;
      (g->store_fof_skolem_steps)=0;      
      (g->sine_strat)=0; 
      (g->sine_strat_used)=0;
    } else {
      //printf("\nshared database not used\n");
    }
    // if two db-s, this will take the clauses from the shared db     
    clause_count=0;
    if ((g->ground_check_run) && db==child_db) {
      // the key ground_check_run: the check reads the clause list itself, so
      // the clauses are not loaded for a search
      if (!(g->in_poseq_clause_count) &&  !(g->in_negeq_clause_count)) (g->use_equality)=0;
      else (g->use_equality)=(g->use_equality_strat);
      clause_count=1;
    } else if (db!=child_db) {
      // two separate db-s
#ifdef DEBUG
      wr_printf("\n *** separate (local) child kb found, using\n");
#endif      
      // analyze local clauses; have to temporarily replace g->db to child
      /*
      tmp_db=g->db;
      g->db=child_db;
      */
      //tmp=wr_analyze_clause_list2(g,tmp_db,(dbmemsegh(g->child_db))->clauselist);

      //tmp=wr_analyze_clause_list(g,db,child_db);
      //
      //if (!givenguide) {
      //  make_auto_guide(g);
      //  guide=wr_parse_guide_str(buf);
      //}  

      //g->db=tmp_db;

      // wr_show_in_stats(g);  // show local stats
      // wr_show_in_stats(rglb); // show global stats
#ifdef DEBUG
      wr_printf("\n** input stats for local g ****** \n");
      show_cur_time();
      wr_show_in_stats(g);
      wr_printf("\n"); 
      //exit(0);
#endif
      if (!(g->queryfocus_strat)) {
        // for non-queryfocus_strat read the clauses from the 
        // external shared mem db and do not use the
        // indexes present there
        //printf("\n(g->initial_cl_list) is %ld\n",(gint)((r_kb_g(g))->initial_cl_list));
#ifdef DEBUG 
        wr_printf("\n**** starting to read from the external shared mem kb\n");
#endif                     
        //printf("\n**** no queryfocus, starting to read from the external shared mem kb\n");
        clause_count+=wr_init_active_passive_lists_from_one(g,db,db);       
        (g->kb_g)=NULL;        
      } else {
        // queryfocus case

        //CP0
        //printf("\n (g->in_goal_count %d\n",(g->in_goal_count));

        // if no goals, set negative-or-ans-into passive initialization strat
        if (!(g->in_goal_count)) {
          (g->queryfocusneg_strat)=1;
        } else {
          (g->queryfocusneg_strat)=0;
        }
       /// ----
      }
      // if no equality, do not initialize indexes and do not try to use
      
      if (!(g->in_poseq_clause_count) && !(rglb->in_poseq_clause_count) &&
          !(g->in_negeq_clause_count) && !(rglb->in_negeq_clause_count)) (g->use_equality)=0;
      else (g->use_equality)=(g->use_equality_strat);
      if (((g->instgen_strat)==3 || (g->instgen_strat)==4) && wr_cnf_eq_axioms) {
        // instgen 3 and 4 with the equality axioms: equality is a predicate only,
        // no paramodulation and no rewriting (as iProver's instantiation part);
        // instgen 5 keeps paramodulation (its resolution part)
        (g->use_equality)=0; (g->use_rewrite_terms_strat)=0;
      }
      
      // if two db-s, this will take the clauses from the local db:
#ifdef DEBUG 
      wr_printf("\n**** starting to read from the local db kb\n");
#endif      
      //printf("\n**** queryfocus, starting to read from the local db kb\n");
      clause_count+=wr_init_active_passive_lists_from_one(g,db,child_db);      
    } else {
      // one single db    
#ifdef DEBUG 
        wr_printf("\n external kb NOT found\n");      
        wr_printf("\n** starting to calc input stats for g ****** \n");
        show_cur_time();
#endif          
        //tmp=wr_analyze_clause_list(g,db,db);
        //if (!tmp) return -1;
#ifdef DEBUG
        wr_printf("\n** input stats for g ****** \n");
        show_cur_time();
        wr_show_in_stats(g);
        wr_printf("\n");   
#endif           

      // if no goals, set negative-or-ans-into passive initialization strat
      if (!(g->in_goal_count)) {
        (g->queryfocusneg_strat)=1;
      } else {
        (g->queryfocusneg_strat)=0;
      }
      // if no equality, do not initialize indexes and do not try to use
      
      //if (!(g->in_poseq_clause_count)) (g->use_equality)=0;
      if (!(g->in_poseq_clause_count) &&  !(g->in_negeq_clause_count)) (g->use_equality)=0;
      else (g->use_equality)=(g->use_equality_strat);
      if (((g->instgen_strat)==3 || (g->instgen_strat)==4) && wr_cnf_eq_axioms) {
        // instgen 3 and 4 with the equality axioms: equality is a predicate only,
        // no paramodulation and no rewriting (as iProver's instantiation part);
        // instgen 5 keeps paramodulation (its resolution part)
        (g->use_equality)=0; (g->use_rewrite_terms_strat)=0;
      }
      
      /// ----
#ifdef DEBUG       
      wr_printf("\n**** starting to read from the single local db\n");      
#endif    
      if (g->urr_equality==1) {
        g->use_equality=0;
        g->use_rewrite_terms_strat=0;
      }
      //printf("\nto call wr_init_active_passive_lists_from_one\n");
      //printf("\n**** starting to read from the single local db\n");      
      clause_count=wr_init_active_passive_lists_from_one(g,db,db);  
      //printf("\nreturned from wr_init_active_passive_lists_from_one with clause_count %d\n",clause_count);    
    } 

#ifdef SHOWTIME     
    wr_printf("\nreturned from wr_init_active_passive_lists_from_all\n");
    show_cur_time();
#endif    
    if (clause_count<0) {
      // error
      if (g->print_json) printf("{\"error\": \"error initializing clause lists\"}\n");
      else wr_printf("\nError initializing clause lists.\n");
      wr_glb_free(g);
      break;
    } else if (!clause_count) {
      // no clauses found: this run has none (the next run can have some);
      // json output prints no text
      if (!(g->print_json)) wr_printf("\nNo clauses found.\n");
      wr_glb_free(g);
      if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);
      break;
    }
    // ok, clauses found and clause lists initialized
    //(g->kb_g)=NULL;
    //printf("\n(g->use_equality) %d (g->use_equality_strat) %d\n",(g->use_equality),(g->use_equality_strat));
    //wr_show_in_stats(g);
    //wr_print_clpick_queues(g,(g->clpick_queues));    
    //if ((g->print_flag) && (g->print_runs)) wr_print_strat_flags(g);



   

    if (!(g->proof_found) || !(wr_enough_answers(g))) {   
      if (guideres==10 && (g->guidetext)[0]) {
        printf("\nseqstrat\n");
        int seqnr=0, seqguideres;
        //char *out;
        char* guidetext1;
        guidetext1=malloc(10000);
        while (!(g->proof_found) || !(wr_enough_answers(g))) {
          //out=cJSON_PrintUnformatted(guide);         

          seqguideres=wr_parse_guide_section(g,guide,iter,&guidetext1,seqnr); 
          if (g->urr_equality==1) g->urr_equality=0;
          if (!g->avatar_state) g->avatar=0;
          if (kb_g) (g->conj_sym_weight)=0; // off with an attached kb, as above
          wr_arithinst_configure(g);
          wr_arithinst_reset_run(g);
          if (seqguideres<0) break;
          //seqguideres=0;
          printf("seqnr %d seqguideres %d strat %s\n",seqnr,seqguideres,guidetext1);
          if (seqnr>0) (g->forward_subsume_derived)=0;
          res=wr_genloop(g);          
          printf("\ngenloop ended with res %d\n",res);
          //wr_hashlists_explore(g);
          //exit(0);
          //print_datastructs(g);
          if (res>0 && !(res==1 && wr_have_answers(g))) {
            tmp=wr_glb_init_seq_shared_complex(g); // creates and fills in shared tables, substructures, etc: 0.03 secs
            //CP0
            if (tmp) {
              wr_errprint("cannot init shared complex datastructures");
              if (guidebuf!=NULL) free(guidebuf);
              if (guide!=NULL) cJSON_Delete(guide); 
              wr_glb_free_shared_complex(g);
              sys_free(g);
              return -1; 
            }  
            //CP1
            tmp=wr_glb_init_seq_local_complex(g); // creates and fills in local tables, substructures, etc: fast
            if (tmp) {
              wr_errprint("cannot init local complex datastructures");
              if (guidebuf!=NULL) free(guidebuf);
              if (guide!=NULL) cJSON_Delete(guide); 
              wr_glb_free_shared_complex(g);
              wr_glb_free_local_complex(g);
              sys_free(g);
              if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);
              return -1; 
            }   
            //CP2          
            if (res==1) {
              clause_count=wr_init_active_passive_lists_from_one(g,db,db);  
              //CP3
              //print_datastructs(g);
              //CP4           
            }
            if (seqnr>0) {
              wr_activate_from_termhash(g,rotp(g,g->hash_neg_groundunits));
              wr_activate_from_termhash(g,rotp(g,g->hash_pos_groundunits));
            }  
            seqnr++;     
          } else {
            break;
          }       
        }
        //exit(0);
      } else {  
      //printf("\nwg_run_reasoner about to call wr_genloop now db is %lx and db->kb_db is %lx and g->db is %lx\n",
      //  (unsigned long int)db,(unsigned long int)(dbmemsegh(db)->kb_db),(unsigned long int)(g->db));   
        // the start of the run for the two checks below, which come before
        // wr_genloop or replace it: the new glb has the start 0, so without
        // this line their run time ("this run seconds") and the run limit in
        // wr_ground_sat_deadline count from the start of the process;
        // wr_genloop sets the start again when it begins
        (g->run_start_clock)=curclock;
        if ((g->ground_check_run) && db==child_db) {
          // the key ground_check_run: a check of the input clauses in this run,
          // whichever process it is, from a clean state and with no search; its
          // deadline is the earlier of the run's limit and ground_sat_input_ms
          // from the start of the run
          int sres;
          long dl=(long)curclock+(long)(((double)(g->ground_sat_input_ms)/1000.0)*(double)CLOCKS_PER_SEC);
          if ((g->max_run_dseconds)>0) {
            long rl=(long)curclock+(long)(((double)(g->max_run_dseconds)/10.0)*(double)CLOCKS_PER_SEC);
            if (rl<dl) dl=rl;
          }
          wr_ground_check_reset(g);
          // the loading of a search clears the variable banks; the check does
          // not load, so it clears them itself (a bank not cleared makes a
          // variable look bound, and a match fails)
          wr_clear_all_varbanks(g);
          (g->ground_sat_in_input)=1;
          (g->ground_sat_input_deadline)=dl;
          sres=wr_ground_sat_input_all(g);
          if (sres!=2) sres=wr_ground_sat_step(g);
          (g->ground_sat_in_input)=0;
          wr_ground_check_reset(g);
          if (sres==2) { res=0; (g->stat_ground_sat_input_proofs)++; }
          else res=2;
          if (sres==2 && (g->ground_check_all)) {
            // the test key ground_check_all: the proof is counted in the line
            // below, and the run ends without it so that the next run follows
            res=2; (g->proof_found)=0;
          }
          if ((g->print_flag) && (g->print_level_flag)>15) // above the default level of -tptp
            printf("%% ground_check_run: run %d, fork %d: %d ground clauses, %d new atom rounds, %ld ms, %s\n",
              iter+1,(int)(g->current_fork_nr),(int)(g->stat_prop_inst_derived_cl),(int)(g->stat_ground_match_rounds),
              (long)(((double)(clock()-curclock)*1000.0)/CLOCKS_PER_SEC),(sres==2 ? "proof" : "no proof"));
        } else if (wr_ground_sat_active(g) && !(g->ground_sat_exp) && !wr_ground_sat_input_checked &&
            (!(g->ground_sat_input_ms) || (g->current_fork_nr)==0)) {
          // the key ground_sat: the ground instances of the input clauses are the
          // same in every run, so they are checked once per process, before the
          // first run (with -parallel each fork is a process and checks once;
          // with ground_sat_input_ms only the fork 0 checks, with its own time)
          int sres;
          wr_ground_sat_input_checked=1;
          if (g->ground_sat_input_ms) {
            (g->ground_sat_in_input)=1;
            (g->ground_sat_input_deadline)=(long)(clock()+(clock_t)(((double)(g->ground_sat_input_ms)/1000.0)*(double)CLOCKS_PER_SEC));
          }
          sres=0;
          if (g->ground_sat_input_ms) sres=wr_ground_sat_input_all(g); // all input clauses, not only those the first run loaded
          if (sres!=2) sres=wr_ground_sat_step(g);
          (g->ground_sat_in_input)=0;
          if (sres==2) { res=0; (g->stat_ground_sat_input_proofs)++; }
          else { (g->ground_sat_done)=0; res=wr_genloop(g); }
        } else {
          res=wr_genloop(g);
        }
      }  
      //wr_hashlists_explore(g);
      //exit(0);
      //printf("\n prop_hash_clauses:\n");  
      //wr_print_prop_clausehash(g,rotp(g,g->prop_hash_clauses));  
      if (res>0 && !(res==1 && wr_have_answers(g)) &&
          ((g->instgen_strat) || (g->propgen_strat)) && !(g->ground_sat)) {
        // the external solver of the old Inst-Gen code; with the key ground_sat
        // the ground set goes to PicoSAT in the ground step below
        propres=wr_prop_solve_current(g);
        if (propres==2) {
          res=0;
        } 
      }      
      if (res>0 && !(res==1 && wr_have_answers(g)) && !(g->ground_sat_input_only) && wr_ground_sat_active(g)) {
        // the key ground_sat: the ground clauses of the run to PicoSAT (in the
        // experiment mode the grounding and the solver with their own limits)
        propres=((g->ground_sat_exp) ? wr_ground_sat_exp_step(g) : wr_ground_sat_step(g));
        if (propres==2) { res=0; (g->stat_ground_sat_run_proofs)++; }
      }
      wr_ground_sat_end(g);
    } else {
      res=0;
    }
    if (res>=0 && !(g->parse_errflag) && !(g->alloc_err) && db && (dbmemsegh(db)->errflag)) {
      wg_show_db_error(db);
      res=0-2;
    }

    if (WR_AVATAR(g)) wr_avatar_stats(g);
    else if (g->clause_split) wr_csplit_stats(g);
    //printf("\nwr_genloop exited, showing database details\n");
    //wr_show_database_details(g,NULL,"local g");
    //printf("\n res is %d\n",res);
    if (res==0) {
      //wr_printf("\n\nProof found.\n"); 
      wr_show_result(g,g->proof_history);
    } else if (res==1) {
      if (wr_have_answers(g)) {
        wr_show_result(g,g->proof_history);
      } else {
        if ((g->print_level_flag)>11) {  
          if (maxforks) {        
            wr_printf("\nfork %d: search finished without proof.\n",g->current_fork_nr); 
          } else {
            wr_printf("\nsearch finished without proof.\n");
          }  
        } else {
          /*
          if (maxforks) {   
            wr_printf("\n\nfork %d: search finished without proof.\n",g->current_fork_nr);          
          } else {
            wr_printf("\n\nsearch finished without proof.\n");
          } 
          */ 
        }
#ifdef GLOBAL_UNITS
        store_units_globally(g);
#endif          
      }  
    } else if (res==2 && (g->print_runs)) {
      if (maxforks) {
        wr_printf("\n\nfork %d: search terminated without proof.\n",g->current_fork_nr);         
      } else {
        wr_printf("\n\nsearch terminated without proof.\n");    
      }             
    } else if (res==-1) {
#ifdef PRINTERR       
      wr_printf("\n\nfork %d: search cancelled: memory overflow.\n",g->current_fork_nr);
#endif      
    } else if (res<0) {
#ifdef PRINTERR       
      wr_printf("\n\nfork %d: search cancelled, error code %d.\n",g->current_fork_nr,res);
#endif      
    }      
    //if (g->print_flag) wr_show_stats(g,1);
    if (res==0) {
      // proof found 
      if (g->print_flag) wr_show_stats(g,1);
      if (exit_on_proof) {
#ifdef SHOWTIME       
        wr_printf("\nexiting\n");
        show_cur_time();  
#endif              
        if (guidebuf!=NULL) free(guidebuf);
        if (guide!=NULL) cJSON_Delete(guide);
        if (kb_g) sys_free(kb_g); // free the copy of the shared-kb globals made at entry
        if (outfilename) {
          if (local_db) (dbmemsegh(local_db)->local_g)=NULL;
          wr_glb_free(g);
          return(0);
        } else {          
#ifdef __EMSCRIPTEN__
          if (local_db) (dbmemsegh(local_db)->local_g)=NULL;          
          wr_glb_free(g);                   
          if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);  
#endif          
          return(0);
        }  
      }
#ifdef SHOWTIME       
      wr_printf("\nto call wr_glb_free\n");
      show_cur_time();  
#endif      
      if (local_db) (dbmemsegh(local_db)->local_g)=NULL;          
      wr_glb_free(g);                   
      if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);            
#ifdef SHOWTIME       
      wr_printf("\nwr_glb_free returns\n");
      show_cur_time(); 
#endif      
      break;
    }
    // no proof found here
    if ((g->arith_instantiation || WR_AVATAR(g)) && g->print_flag) wr_show_stats(g,1);
    if (local_db) (dbmemsegh(local_db)->local_g)=NULL;
    wr_glb_free(g);        
    if ((iter+1)>=guideres) break;      
  }
  if (guidebuf!=NULL) free(guidebuf);
  if (guide!=NULL) cJSON_Delete(guide);
  if (analyze_g) analyze_g=wr_free_analyze_g(analyze_g);
  if (kb_g) sys_free(kb_g); // free the copy of the shared-kb globals made at entry
#ifdef SHOWTIME
  wr_printf("\nto return from rmain\n");
  show_cur_time();
#endif
  return res;
}

void* wr_free_analyze_g(glb* g) {
  if (g) {
    if (g->varbanks) wr_vec_free(g,g->varbanks);
    if (g->varstack) wr_vec_free(g,g->varstack);
    sys_free(g);
  }  
  return NULL;
}

int wg_run_converter(void *db, char* inputname, char* stratfile, int informat, 
                     char* outfilename, char* guidestr) {
  glb* g;    // our g (globals)
  glb* kb_g; // our copy of the g (globals) of the external shared db 
  glb* rglb=NULL; // ptr to g (globals) of the external shared db 
  void* kb_db;
  void* child_db;   
  int tmp;  
  int clause_count=0; 
  char* guidebuf=NULL;
  cJSON *guide=NULL;
  //char* guidetext;
  //int givenguide=0;
  //glb* analyze_g;
  char* filename=NULL;  

  /*
  guide=NULL;  
  guidetext=NULL;
  givenguide=0;
  */
  filename=inputname;
  if (!filename) {
    wr_errprint("input is not given");
    return -1;
  }  
  // kb_db is set to parent db
  kb_db=db_get_kb_db(db);
  if (kb_db) {
    // separate child_db and kb_db
    // from now one var db will point to the parent, i.e. kb_db
#ifdef DEBUG
    wr_printf("\nseparate child_db and kb_db\n");
#endif    
    //have_shared_kb=1;
    child_db=db;
    db=kb_db;    
    rglb=db_rglb(db); // this is the internal g of db
    kb_g=sys_malloc(sizeof(glb)); // this is a new malloced g
    // copy rglb stuff to g
    memcpy(kb_g,rglb,sizeof(glb));
    // now kb_g should contain the same things as rglb
    // set the db ptr of kb_g to the shared db
    (kb_g->db)=kb_db; 
#ifdef DEBUG       
    wr_printf("\n** input stats for kb_g ****** \n");
    show_cur_time();
    wr_show_in_stats(kb_g);
    wr_printf("\n");
#endif   
  } else {
    // just one single db 
#ifdef DEBUG
    printf("\njust one single db \n");
#endif 
    //have_shared_kb=0;
    child_db=db;
    kb_db=db;
    kb_g=NULL;
  }
  /*
  analyze_g=wr_glb_new_simple(db);
  if (kb_g!=NULL) {
    (analyze_g->kb_g)=kb_g; // points to the copy of globals of the external kb
  }
  (analyze_g->child_db)=child_db;
  (analyze_g->db)=db; 
  (analyze_g->varbanks)=wr_vec_new(analyze_g,NROF_VARBANKS*NROF_VARSINBANK);
  (analyze_g->varstack)=wr_cvec_new(analyze_g,NROF_VARBANKS*NROF_VARSINBANK); 
  (analyze_g->varstack)[1]=2; // first free elem  
  (analyze_g->in_has_fof)=informat;
  if (outfilename) (analyze_g->outfilename)=outfilename;
  //printf("\nto call wr_analyze_clause_list\n");
  //tmp=wr_analyze_clause_list(analyze_g,db,child_db);
  //printf("\nreturned from wr_analyze_clause_list\n");
  if (!givenguide) {
    guide=NULL;  
  }    
  */

  g=wr_glb_new_simple(db);
  // copy analyze_g stats to g for easier handling
  //wr_copy_sin_stats(analyze_g,g);     
 
  if (kb_g!=NULL) {
    (g->kb_g)=kb_g; // points to the copy of globals of the external kb
  }  
  if (g==NULL) {
    wr_errprint("cannot allocate enough memory during reasoner initialization");
    if (guidebuf!=NULL) free(guidebuf);
    if (guide!=NULL) cJSON_Delete(guide);
    sys_free(g); 
    return -1;
  }   
#ifdef DEBUG
  wr_printf("\nnow db is %ld and child_db is %ld \n",(gint)db,(gint)child_db);
#endif    
  (g->child_db)=child_db;
  (g->local_db)=child_db;
  (g->db)=db;
  if (outfilename) (g->outfilename)=outfilename;
  (g->allruns_start_clock)=clock();  
 
  wr_set_tiny_printout(g);
  tmp=wr_glb_init_shared_complex(g); // creates and fills in shared tables, substructures, etc: 0.03 secs
  if (tmp) {
    wr_errprint("cannot init shared complex datastructures");
    if (guidebuf!=NULL) free(guidebuf);
    if (guide!=NULL) cJSON_Delete(guide); 
    wr_glb_free_shared_complex(g);
    sys_free(g);
    return -1; 
  }  
  tmp=wr_glb_init_local_complex(g); // creates and fills in local tables, substructures, etc: fast
  if (tmp) {
    wr_errprint("cannot init local complex datastructures");
    if (guidebuf!=NULL) free(guidebuf);
    if (guide!=NULL) cJSON_Delete(guide); 
    wr_glb_free_shared_complex(g);
    wr_glb_free_local_complex(g);
    sys_free(g);
    return -1; 
  }   
  if (filename)
    wr_set_filename(g,filename);
  else
    strncpy((g->filename),"input_text",MAX_FILENAME_LEN); 
  if (outfilename) (g->outfilename)=outfilename;    
  (g->print_fof_conversion_proof)=0;
  (g->store_fof_skolem_steps)=0;   
  // if two db-s, this will take the clauses from the shared db     
  clause_count=0;
  if (db!=child_db) {
    // two separate db-s
#ifdef DEBUG
    wr_printf("\n *** separate (local) child kb found, using\n");
#endif         
    clause_count=wr_print_all_clauses(g,child_db);    
  } else {
    // one single db      
#ifdef DEBUG 
      wr_printf("\n external kb NOT found\n");      
#endif                
    if (wr_cnf_eq_res_del) {
      int nlits=0, ncl=wr_cnf_eq_res_delete(g,db,&nlits);
      // not with -json: the output is one JSON list
      if (!(g->print_json)) printf("%% cnf_eq_res_del: %d clauses, %d literals removed\n",ncl,nlits);
    }
    if (wr_cnf_pure) {
      int npure=wr_cnf_pure_eliminate(g,db);
      if (!(g->print_json)) printf("%% cnf_pure: removed %d clauses\n",npure);
    }
    if (wr_cnf_pred_elim) {
      gint eqsymb=wr_cnf_has_equality(g,db);
      if ((!eqsymb || wr_cnf_pred_elim==2) && !wr_cnf_has_arith(g,db)) {
        int nelim=wr_cnf_pred_eliminate(g,db,eqsymb);
        if (!(g->print_json)) printf("%% cnf_pred_elim: eliminated %d predicates\n",nelim);
      }
    }
    if (wr_presat) wr_presat_clauses(g,db,wr_presat,!(g->print_json));
    wr_eqp_preprocess(g,db,!(g->print_json));
    clause_count=wr_print_all_clauses(g,db);      
  }    
  if (clause_count>0) wr_print_clausify_counts(db!=child_db ? child_db : db);
  if (clause_count<0) {
    // error
    wr_errprint("error initializing clause lists");     
  } else if (!clause_count) {
    // no clauses found
    wr_errprint("no clauses found");     
  }
  // final cleanup
  wr_glb_free(g); 
  if (guidebuf!=NULL) free(guidebuf);
  if (guide!=NULL) cJSON_Delete(guide);  
  return 0;  
} 



int wg_import_otter_file(void *db, char* filename, int iskb, int* informat) {  
  glb* g;
  int res;

  //db_printf("wg_import_otterfile starts for file %s\n",filename); 

  g=wr_glb_new_simple(db); // no complex values given to glb elements 
  if (g==NULL) return 1;   
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=1;
  (dbmemsegh(db)->infrm_mpool)=wg_create_mpool(db,PARSER_MEMPOOL_SIZE); 
  res=wr_import_otter_file(g,filename,NULL,NULL,iskb);
  if (g->parse_errmsg) {
    printf("%s\n",(g->parse_errmsg));
    sys_free(g->parse_errmsg);
    //res=1;
  } else if (dbmemsegh(db)->errflag) {
    wg_show_db_error(db);
    res=1;
  }
  if (g->in_has_fof) *informat=1;
  sys_free(g); // no complex values given to glb elements
  //dprintf("wg_import_otterfile ends with res\n",res); 
  return res;  
}


int wg_import_otter_string(void *db, char* instr, int iskb, int* informat) {  
  glb* g;
  int res;

  //db_printf("wg_import_otter_strings starts for string %s\n",instr); 

  g=wr_glb_new_simple(db); // no complex values given to glb elements 
  if (g==NULL) return 1;   
  (g->parser_print_level)=0;
  (g->print_initial_parser_result)=0;
  (g->print_generic_parser_result)=1;
  (dbmemsegh(db)->infrm_mpool)=wg_create_mpool(db,PARSER_MEMPOOL_SIZE); 
  res=wr_import_otter_file(g,NULL,instr,NULL,iskb);
  if (g->parse_errmsg) {
    printf("%s\n",(g->parse_errmsg));
    sys_free(g->parse_errmsg);
    //res=1;
  } else if (dbmemsegh(db)->errflag) {
    wg_show_db_error(db);
    res=1;
  } 
  if (g->in_has_fof) *informat=1;
  sys_free(g); // no complex values given to glb elements
  //dprintf("wg_import_otterfile ends with res\n",res); 
  return res;  
}

int wg_import_prolog_file(void *db, char* filename) {  
  glb* g;
  int res;

  //dprintf("wg_import_prologfile starts\n"); 
  g=wr_glb_new_simple(db); // no complex values given to glb elements 
  if (g==NULL) return 1; 
  res=wr_import_prolog_file(g,filename,NULL,NULL);
  sys_free(g); // no complex values given to glb elements
  //dprintf("wg_import_prologfile ends with res %d\n",res); 
  return res;  
}


int wr_init_active_passive_lists_from_one(glb* g, void* db, void* child_db) {
  void *rec=NULL;
  //void* db=(g->db);
  int i=0,j;
  gint clmeta;
  gptr given_cl_as_active, given_cl;
  gint given_cl_metablock[CLMETABLOCK_ELS];
  int rules_found=0;
  int facts_found=0;
  gint weight;
  gint cell=0;
  gcell *cellptr=NULL;
  // for reversing order:
  gcell *cellptr2; 
  gint cell2,lastcell;
  int n=0;
  int size,depth,length,tmp,subsflag;
  int reverse, sine_age=0;
  int vecflag=0; // set to 1 if clauses sorted into vector

  //printf("\n ** wr_init_active_passive_lists_from_one called ** \n");
  //printf("\n ** wr_init_active_passive_lists_from_one called ** with db %lx child_db %lx \n",(unsigned long int)db,(unsigned long int)child_db);
  (g->proof_found)=0;
  wr_clear_all_varbanks(g); 
  wr_process_given_cl_setupsubst(g,g->given_termbuf,1,1); 

  //wr_show_in_summed_stats(g);
  //printf("\ng->in_clause_count %d g->sin_clause_count %d\n",
  //       g->in_clause_count,g->sin_clause_count);

  // setup local clid start: this makes each proof search start 
  // a new sequence of clids after input clids (these are shared)
  
  (g->local_clid_next)=(g->shared_clid_next);

  // perform sine analysis
  //printf("\n(g->sin_clause_count)%d\n",(g->sin_clause_count));
  if (g->sine_v2) {
    g->sine_strat_used=0;
    g->sine_order_strat=0;
    if (wr_sine_select_clauses(g,child_db)) {
      g->sine_strat_used=(g->sine_v2==1);
      sine_age=g->sine_order_strat=(g->sine_v2==2);
    }
  } else {
    if (!(g->sine_order_strat)) {
      //if ((g->sin_clause_count) < 1000) {
      //  (g->sine_order_strat)=1;
      //}
      // NB! june 2020
      if (((g->sin_clause_count) < 10000) && ((g->sin_clause_count) > 100) &&
          ((g->sin_goal_count)*2 < (g->sin_clause_count)) ) {
        (g->sine_order_strat)=1;
      }
    }
    //printf("\n (g->sine_strat): %d  (g->sine_order_strat) %d\n",(g->sine_strat), (g->sine_order_strat));

    if (g->sine_strat) {
      (g->sine_strat_used)=1;
      wr_analyze_sine(g,db,child_db); // this may turn off use_sine_strat
    } else {
#ifdef SINEORDER
      if (g->sine_order_strat && !sine_age) {
        wr_analyze_sine(g,db,child_db); // this may turn off use_sine_strat // !!! EXPERIMENT 6
      }
#endif
      (g->sine_strat_used)=0;
    }
  }
  reverse=g->reverse_clauselist_strat && !sine_age;

  if (g->conj_sym_weight) {
    // the key conj_sym_weight: the table of query symbols (once per process) and
    // the weights of this run
    wr_conj_sym_ready(g,child_db);
    wr_conj_sym_prepare_weights(g);
  }

  // Reverse the order
#ifdef SINEORDER  
  int sine_k;  
#endif  

  if (sine_age || g->urr_equality==1 || !(g->queryfocus_strat) || ((g->sin_clause_count) < 100000)) {
    //printf("\nstarting to build a clause vector:\n");
    vecflag=1;
    cell2=wr_eqp_run_list(g,child_db); // the clause list, or the one of eq_unfold and flatten_goal of this run
    lastcell=0;
    n=0;
    while(cell2) {
      cellptr2=(gcell *) offsettoptr(child_db, cell2);
      rec=offsettoptr(child_db,cellptr2->car); 

      if (1 || wr_get_cl_sine_k(g,rec)) {

        //printf("\nn: %d ",n);
        //wr_print_clause(g,rec); 

        j=(n*2)+1;  
        weight=wr_calc_clause_weight(g,rec,&size,&depth,&length); 
  #ifdef WEIGHT_PREFER_GOALS_ASSUMPTIONS      
        if (wr_cl_is_goal(g, rec)) weight=weight*1;
        else if (wr_cl_is_assumption(g, rec)) weight=weight*1000;
        //else if (wr_cl_is_extaxiom(g, rec)) weight=weight*20000;
        else weight=weight*10000;
  #else
  #ifdef SINEORDER 
        if (g->sine_order_strat && !sine_age) {
          sine_k=wr_get_cl_sine_k(g,rec); 
          //if (sine_k==121) sine_k=4;        
          //else if (!sine_k) sine_k=200; 
          //if (sine_k) sine_k=1;
          //else sine_k=10;            
          if (!sine_k) sine_k=200;    
        }  
  #endif         
        if (g->cl_pick_queue_strategy) {

          //wr_print_clause(g,rec);
          //printf(" weight %d sine_k %d\n",weight,sine_k);
  #ifdef SINEORDER         
          if (g->sine_order_strat && !sine_age) {
            weight=weight+(sine_k*10);          
          }  
  #endif        
          /*     
          if (wr_cl_is_goal(g, rec)) weight=weight*1;
          else if (wr_cl_is_assumption(g, rec)) weight=weight*100;
          else weight=weight*10000;                   
          */
          // a definition t = $gfK of flatten_goal as an assumption, so that it comes
          // early as a demodulator (its role stays axiom)
          if (wr_cl_is_goal(g, rec)) weight=weight*1;
          else if (wr_cl_is_assumption(g, rec) || ((g->eqp_flatten) && wr_cl_is_goaldef(g,rec))) weight=weight*100;
          //else if (wr_cl_is_extaxiom(g, rec)) weight=weight*20000;
          else weight=weight*10000;     

          //printf(" total weight %d\n",weight);

        } else {

          //wr_print_clause(g,rec);
          //printf(" weight %d sine_k %d\n",weight,sine_k);

    #ifdef SINEORDER       
          if (g->sine_order_strat && !sine_age) {
            weight=weight+(sine_k*10*10);
          }  
    #endif    
             
          if ((g->sin_goal_count)*10 < (g->sin_clause_count)) {
            if (wr_cl_is_goal(g, rec)) weight=weight*1;
            else if (wr_cl_is_assumption(g, rec) || ((g->eqp_flatten) && wr_cl_is_goaldef(g,rec))) weight=weight*1;
            //else if (wr_cl_is_extaxiom(g, rec)) weight=weight*4;
            else weight=weight*2;
          }
          
          //printf(" total weight %d\n",weight);

        }
  #endif      
        (g->tmp_sort_vec)=wr_vec_store(g,g->tmp_sort_vec,j,(gint)weight);
        (g->tmp_sort_vec)=wr_vec_store(g,g->tmp_sort_vec,j+1,(gint)rec);
      }  
      cell2=cellptr2->cdr;         
      n++;
    }       
    if (wr_cnf_eq_axioms && (g->instgen_strat || g->urr_equality==1) && (g->db)==child_db) {
      // The equality axioms belong to this run's input and buffer.
      gptr* ax=NULL; gptr savebuf=(g->build_buffer); int na, ai;
      (g->build_buffer)=(g->queue_termbuf);
      na=wr_cnf_make_eq_axioms(g,child_db,wr_cnf_has_equality(g,child_db),&ax);
      (g->build_buffer)=savebuf;
      if (na<0) return -1;
      if ((g->print_flag) && (g->print_level_flag)>=15) wr_printf("%% cnf_eq_axioms: %d axioms\n",na);
      for(ai=0;ai<na;ai++) {
        j=(n*2)+1;
        weight=2*wr_calc_clause_weight(g,ax[ai],&size,&depth,&length);
        (g->tmp_sort_vec)=wr_vec_store(g,g->tmp_sort_vec,j,(gint)weight);
        (g->tmp_sort_vec)=wr_vec_store(g,g->tmp_sort_vec,j+1,(gint)(ax[ai]));
        if (g->sine_v2 && (g->sine_strat_used || sine_age)) wr_set_cl_sine_k(g,ax[ai],1);
        n++;
      }
    }
    // sort    
    if (!reverse) {
      wr_qsort_metaclvec(g,(g->tmp_sort_vec),0,n-1);
      if (sine_age) wr_sine_order_initial(g,g->tmp_sort_vec,n);
    }      
  } else {
    lastcell=wr_eqp_run_list(g,child_db);
  }  
  
  if (!vecflag) cell=lastcell;
  else if (reverse) i=n-1;
  else i=0;

  while(1) { 
    // take rec
    if (vecflag) {
      if (reverse) {
        if (i<0) break;
      } else {
        if (i>=n) break;      
      }  
      rec=(gptr)((g->tmp_sort_vec)[(i*2)+2]);
    } else {      
      if (!cell) break;
      cellptr=(gcell *) offsettoptr(child_db, cell);
      rec=offsettoptr(child_db,cellptr->car);
    } 
    if (g->alloc_err) {
      wr_errprint("\nbuffer overflow, terminating\n");
      //wr_show_stats(g,1);      
      //exit(0);
      return 0;
    }     
    
    if ((g->print_flag) && (g->print_level_flag)>15 && (g->sine_strat_used) && (g->sine_k_values) && (g->sine_k_bytes)) {
      // above the default level of -tptp: the input formula of each input clause, kept or cut by SInE
      const char* sname=wr_sine_input_name(g,rec);
      wr_printf("%% sine_input %s %s\n",sname ? sname : "-",wr_get_cl_sine_k(g,rec) ? "kept" : "cut");
    }
    if ((g->sine_strat_used) && (g->sine_k_values) && (g->sine_k_bytes) 
        && !wr_get_cl_sine_k(g,rec)) {
      // take next element
      //printf("\ndropped clause by sine ");
      //wr_print_clause(g,rec);
      //printf("\n");
      goto LOOPEND;
      if (vecflag) {
        if (reverse) i--;
        else i++;
      } else {      
        cell=cellptr->cdr;
      }   
      continue;
    }      
    /*
    printf("\ni %d\n",i);
      wr_print_clause(g,rec);
    printf("weight %ld sine k %d\n",
      (gint)((g->tmp_sort_vec)[(i*2)+1]), 
      wr_get_cl_sine_k(g,rec));
    */
#ifdef DEBUG   
    wr_printf("\n next rec from db: ");
    wg_print_record(db,rec);
    wr_printf("\n");    
#endif
     
    if (wg_rec_is_rule_clause(db,rec)) {
      rules_found++;      
      // for clauses in the shared kb the metas and the kb unithash were
      // prepared at kb build time and the kb segment must not be written to;
      // the doublehash is local-only and is filled for all clauses below
      if (!wg_in_attached_kb(rec)) {
        clmeta=wr_calc_clause_meta(g,rec,given_cl_metablock);
        if (wr_tautology_cl(g,rec)) {
            goto LOOPEND;
        }
        wr_add_cl_to_unithash(g,rec,clmeta);
      } else {
        if (wr_tautology_cl(g,rec)) {
            goto LOOPEND;
        }
      }
      wr_add_cl_to_doublehash(g,rec);

#ifdef DEBUG      
      wr_printf("\n+++++++ nrec is a rule  "); 
      wr_print_rule_clause_otter(g, (gint *) rec,(g->print_clause_detaillevel));
      wr_printf("\n"); 

      wr_printf("\nraw clause: ");
      wg_print_record(db,rec);
      wr_printf("\n");
      wr_print_clause(g,rec);
      wr_printf("\n");
      
      wr_printf("\nhash_neg_groundunits\n");
      wr_print_termhash(g,rotp(g,g->hash_neg_groundunits));
      wr_printf("\nhash_pos_groundunits\n");
      wr_print_termhash(g,rotp(g,g->hash_pos_groundunits));
#endif       
      if ((g->res_arglen_limit)==1) {
        if (wr_count_cl_nonans_atoms(g,rec) > 1) {
          goto LOOPEND;
          if (vecflag) {
            if (reverse) i--;
            else i++;
          } else {      
            cell=cellptr->cdr;
          }   
        }
      }

      if (g->queryfocus_strat && !WR_AVATAR(g) && wr_initial_select_active_cl(g,(gptr)rec)) {
        // calculate resolvability: (g->tmp_resolvability_vec)       
        wr_calc_clause_resolvability(g,rec,1,0);      
        given_cl=wr_process_given_cl(g,(gptr)rec, g->given_termbuf);
        if ( ((gint)given_cl==ACONST_FALSE) || ((gint)given_cl==ACONST_TRUE) ||
             (given_cl==NULL) ) {  
          goto LOOPEND;             
          cell=cellptr->cdr;   
          continue;
        };
        wr_sort_cl(g,given_cl);
        if (WR_USE_LITERAL_SELECTION(g)) wr_calc_clause_resolvability(g,given_cl,0,0);
        if ((g->sin_clause_count) > SUBSFLAG_CLAUSE_COUNT_LIMIT) subsflag=0;
        else subsflag=1;
        given_cl_as_active=wr_add_given_cl_active_list
                             (g,given_cl,given_cl_metablock,subsflag,
                              g->active_termbuf,(g->tmp_resolvability_vec));                           
        if (given_cl_as_active==NULL) {
          //if (g->alloc_err) return -1;
          goto LOOPEND;
          cell=cellptr->cdr;
          continue; 
        }    
        if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,given_cl_as_active);
      } else {       
        if (g->goalweight_normal_strat) { //(!(g->cl_pick_queue_strategy)) {
          weight=wr_calc_clause_weight(g,rec,&size,&depth,&length);
          //if (wr_cl_is_goal(g, rec) && weight>2) weight=weight-2;
          //else if (wr_cl_is_assumption(g, rec) && weight>3) weight=weight-1;
        } else {  
          if (wr_cl_is_goal(g, rec)) weight=1;
          else if (wr_cl_is_assumption(g, rec)) weight=2;
          //else weight=-1;
          //else weight=-1; //wr_calc_clause_weight(g,rec,&size,&depth,&length);
          else weight=wr_calc_clause_weight(g,rec,&size,&depth,&length);
        }
        //weight=-1;
#ifdef SHOW_ADDED
        wr_printf("\nadding rulecl used weight %ld real weight %ld assumptionflag %d goalflag %d\n",
          weight,
          wr_calc_clause_weight(g,rec,&size,&depth,&length),
          wr_cl_is_assumption(g,rec),
          wr_cl_is_goal(g,rec));
        wr_print_clause(g,rec);          
#endif
        // avatar_split_keep: an input clause with parts that share no variable
        // becomes a SAT clause over the components of the parts
        // (a failed split stops the run at the first update of the model)
        if (WR_AVATAR(g) && (g->avatar_split_keep) && wr_avatar_split_kept(g,rec)>0) goto LOOPEND;
        // clause_split: the clause of names and the definition clauses replace the input clause
        if ((g->clause_split) && wr_csplit_store(g,rec)) goto LOOPEND;
        if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,rec);
        wr_push_cl_clpick_queues(g,(g->clpick_queues),rec,weight); // -1 means we do not know weight
        if ((g->demod_source)==2) wr_demod_file_kept(g,rec); // an input equation is a demodulator now
        tmp=wr_cl_create_propinst(g,rec);
        if (tmp==2) {
          return rules_found+facts_found;   
        }
      } 

    } else if (wg_rec_is_fact_clause(db,rec)) {
      facts_found++;
      // same guard as the rule clause branch above
      if (!wg_in_attached_kb(rec)) {
        clmeta=wr_calc_clause_meta(g,rec,given_cl_metablock);
        wr_add_cl_to_unithash(g,rec,clmeta);
      }
#ifdef DEBUG
      wr_printf("\n+++++++ nrec is a fact  ");
      wr_print_fact_clause_otter(g, (gint *) rec,(g->print_clause_detaillevel));
      wr_printf("\n"); 

      wr_printf("\nraw clause: ");
      wg_print_record(db,rec);
      wr_printf("\n");
      wr_print_clause(g,rec);
      wr_printf("\n");
     
      wr_printf("\nhash_neg_groundunits\n");
      wr_print_termhash(g,rotp(g,g->hash_neg_groundunits));
      wr_printf("\nhash_pos_groundunits\n");
      wr_print_termhash(g,rotp(g,g->hash_pos_groundunits));
#endif      
      if (g->queryfocus_strat && !WR_AVATAR(g) && wr_initial_select_active_cl(g,(gptr)rec)) {
        wr_calc_clause_resolvability(g,rec,1,0);
        given_cl=wr_process_given_cl(g,(gptr)rec,g->given_termbuf);
        if ( ((gint)given_cl==ACONST_FALSE) || ((gint)given_cl==ACONST_TRUE) ||
             (given_cl==NULL) ) {
          goto LOOPEND;     
          cell=cellptr->cdr;    
          continue;
        }
        subsflag=1;
        given_cl_as_active=wr_add_given_cl_active_list
                            (g,given_cl,given_cl_metablock,subsflag,
                            g->active_termbuf,(g->tmp_resolvability_vec));                        
        if (given_cl_as_active==NULL) {
          if (g->alloc_err) return -1;
        }    
        if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,given_cl_as_active);
      } else {
        if (g->goalweight_normal_strat) { // (!(g->cl_pick_queue_strategy)) {
          weight=wr_calc_clause_weight(g,rec,&size,&depth,&length);
        } else {  
          if (wr_cl_is_goal(g, rec)) weight=1;
          else if (wr_cl_is_assumption(g, rec)) weight=2;
          //else weight=-1;
          //else weight=-1; //wr_calc_clause_weight(g,rec,&size,&depth,&length);
          //else weight=-1; //wr_calc_clause_weight(g,rec,&size,&depth,&length);
          else weight=wr_calc_clause_weight(g,rec,&size,&depth,&length);
        }        
        //weight=-1;
#ifdef SHOW_ADDED
        wr_printf("\nadding factcl used weight %ld real weight %ld assumptionflag %d goalflag %d\n",
          weight,
          wr_calc_clause_weight(g,rec,&size,&depth,&length),
          wr_cl_is_assumption(g,rec),
          wr_cl_is_goal(g,rec));
        wr_print_clause(g,rec);          
#endif        
        if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,rec);
        wr_push_cl_clpick_queues(g,(g->clpick_queues),rec,weight); // -1 means we do not know weight
        if ((g->demod_source)==2) wr_demod_file_kept(g,rec); // an input equation is a demodulator now
        tmp=wr_cl_create_propinst(g,rec);
        if (tmp==2) {
          return rules_found+facts_found;   
        }
      }
      
    }  else {
#ifdef DEBUG            
      wr_printf("\nrec is not a rule nor a fact: "); 
      wg_print_record(db,rec);
      wr_printf("\n");
#endif  
    }
    // take next element
LOOPEND:    
    if (vecflag) {
      if (reverse) i--;
      else i++;
    } else {      
      cell=cellptr->cdr;
    }        
  }
#ifdef DEBUG            
  wr_printf("\nrules_found %d facts_found %d \n",rules_found,facts_found); 
#endif   
  return rules_found+facts_found;
}


void wr_activate_from_termhash(glb* g, gint* hasharr) {
  int i,j;
  cvec bucket;
  int weight;
  int size,depth,length;
  //gint resmeta;
  gptr clause;
  double avg;
  //gint cl_metablock[CLMETABLOCK_ELS];
 
  //printf("\nhashvec len %ld ptr %lx and els:\n",hasharr[0],(unsigned long int)hasharr);  
  //printf("\nhashvec len %ld els:\n",hasharr[0]);  
  for(i=1;i<hasharr[0];i++) {    
    if (hasharr[i]) {
      bucket=rotp(g,(hasharr[i]));
      //printf("\nhashslot i %d node %ld size %ld next free %ld\n",
      //        i,hasharr[i],bucket[0],bucket[1]);
      //printf("\nhashslot i %d size %ld next free %ld\n",i,bucket[0],bucket[1]);        
      if (1) {
        for(j=2;j<bucket[0] && j<bucket[1]; j=j+2) {
          /*
          wr_printf("term ");
          wr_print_term(g,bucket[j]);
          //printf(" path %d in cl ",0);
          //CP1
          //printf("\nj %d bucket[j+1] %ld \n",j,bucket[j+1]);
          //CP2          
          wr_printf(" in clause ");
          wr_print_clause(g,rotp(g,bucket[j+1]));          
          wr_printf(" as rec ");
          wg_print_record(g->db,rotp(g,bucket[j+1]));
          wr_printf("\n");
          */
          clause=rotp(g,bucket[j+1]);
          weight=wr_calc_clause_weight(g,clause,&size,&depth,&length);
          ++(g->stat_kept_cl);
          avg=(g->avg_kept_weight); 
          avg+=(weight-avg)/((g->stat_kept_cl)+1);
          //resmeta=wr_calc_clause_meta(g,clause,cl_metablock);
          //wr_add_cl_to_unithash(g,clause,resmeta);
          if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,clause);
          wr_push_cl_clpick_queues(g,(g->clpick_queues),clause,weight); 
          if ((g->demod_source)==2) wr_demod_file_kept(g,clause); // an input equation is a demodulator now
        }
      }  
    }
  }
}

/*
 weight=wr_calc_clause_weight(g,res,&size,&depth,&length);
    avg=(g->avg_kept_weight);  
    if (!wr_derived_weight_check(g,avg,weight,size,depth,length,0,0)) {
      (g->stat_weight_discarded_cl)++;
      CVEC_NEXT(g->build_buffer)=initial_queue_termbuf_next; // initial next-to-take restored
      if (g->print_derived_cl) wr_printf("\nw discarded overweight");
      return;
    }
    ++(g->stat_kept_cl);
    avg+=(weight-avg)/((g->stat_kept_cl)+1);
    (g->avg_kept_weight)=avg;
    resmeta=wr_calc_clause_meta(g,res,cl_metablock);
    wr_add_cl_to_unithash(g,res,resmeta);
    if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,res);
    wr_push_cl_clpick_queues(g,(g->clpick_queues),res,weight);   
    if ((g->demod_source)==2) wr_demod_file_kept(g,res); // an input equation is a demodulator now
    tmp=wr_cl_create_propinst(g,res);    
    if (tmp==2) {  return;  }
*/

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

/* the test option -addkeys: a json object of strategy keys, put into the top
   level and into every run of the strategy (also of the automatic schedule),
   in place of a key of the same name; NULL when not given */

char* wr_addkeys_text=NULL;

static void wr_guide_add_keys(cJSON* obj, cJSON* add) {
  cJSON *it, *runs, *s;
  if (!obj || !cJSON_IsObject(obj)) return;
  for(it=add->child; it; it=it->next) {
    if (!(it->string) || !strcmp(it->string,"runs")) continue;
    if (cJSON_GetObjectItem(obj,it->string)) cJSON_ReplaceItemInObject(obj,it->string,cJSON_Duplicate(it,1));
    else cJSON_AddItemToObject(obj,it->string,cJSON_Duplicate(it,1));
  }
  runs=cJSON_GetObjectItem(obj,"runs");
  if (runs && cJSON_IsArray(runs)) {
    for(it=runs->child; it; it=it->next) {
      if (cJSON_IsObject(it)) wr_guide_add_keys(it,add);
      else if (cJSON_IsArray(it)) { for(s=it->child; s; s=s->next) wr_guide_add_keys(s,add); }
    }
  }
}

/* 0 when the keys of -addkeys are put into the guide, or there are none */

static int wr_apply_addkeys(cJSON* guide) {
  cJSON* add;
  if (!wr_addkeys_text || !guide) return 0;
  add=cJSON_Parse(wr_addkeys_text);
  if (!add || !cJSON_IsObject(add)) {
    if (add) cJSON_Delete(add);
    wr_errprint("the value of -addkeys is not a json object");
    return -1;
  }
  wr_guide_add_keys(guide,add);
  cJSON_Delete(add);
  return 0;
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
      if (nameflag && wg_should_quote(namestr)) {
        bpos+=snprintf(buf+bpos,blen-bpos,"cnf('%s',%s,",namestr,priorstr);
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

/* ------------------------

  Printout settings 
  
 -------------------------- */

static void wr_set_no_printout(glb* g) {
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

static void wr_set_tiny_printout(glb* g) {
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

static void wr_set_tiny_extra_printout(glb* g) {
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

static void wr_set_tiny_runs_printout(glb* g) {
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

static void wr_set_low_printout(glb* g) {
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

static void wr_set_normal_printout(glb* g) {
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

static void wr_set_medium_printout(glb* g) {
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

#ifdef GLOBAL_UNITS

int store_units_globally(glb* g) {
  printf("\nstore_units_globally called\n");

  gptr actptr, hasharrpos, hasharrneg; //, hashvec;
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
      CP0
      if (r_kb_g(g)) {        
        actptr=rotp(g,(r_kb_g(g))->clactivesubsume); 
        hasharrpos=rotp(g,(r_kb_g(g))->hash_pos_active_groundunits);
        hasharrneg=rotp(g,(r_kb_g(g))->hash_neg_active_groundunits);
        wr_printf("\n -- in shared db: -- \n");         
      }  
      else break;      
    }
    printf("\n---storing----\n");
    // ground units:
    if (!dbused && r_kb_g(g)) {
      wr_printf("\npos ground units\n"); 
      wr_store_offset_termhash(g,hasharrpos,1); //rotp(g,(r_kb_g(g))->hash_pos_active_groundunits));
    }
    if (!dbused && r_kb_g(g)) {
      wr_printf("\nneg ground units\n"); 
      wr_store_offset_termhash(g,hasharrneg,0);//rotp(g,(r_kb_g(g))->hash_neg_active_groundunits));
    }
    printf("\n---printing----\n");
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


  return 0;
}


void wr_store_offset_termhash(glb* g, gint* hasharr, int pos) {
  int i,j;
  gint* tohasharr;
  cvec bucket;
  gint resmeta;
  gint hash;
  gptr cl;
  gint cl_metablock[CLMETABLOCK_ELS];

  printf("\nwr_store_offset_termhash called");
  if (pos) {
    tohasharr=rotp(g,(r_kb_g(g))->hash_pos_active_groundunits);
  } else {
    tohasharr=rotp(g,(r_kb_g(g))->hash_neg_active_groundunits);
  }

  //printf("\nhashvec len %ld ptr %lx and els:\n",hasharr[0],(unsigned long int)hasharr);  
  wr_printf("\nhashvec len %ld els:\n",hasharr[0]);  
  for(i=1;i<hasharr[0];i++) {    
    if (hasharr[i]) {
      bucket=rotp(g,(hasharr[i]));
      //printf("\nhashslot i %d node %ld size %ld next free %ld\n",
      //        i,hasharr[i],bucket[0],bucket[1]);
      wr_printf("\nhashslot i %d size %ld next free %ld\n",i,bucket[0],bucket[1]);        
      if (1) {
        for(j=2;j<bucket[0] && j<bucket[1]; j=j+2) {
          wr_printf("term ");
          wr_print_term(g,bucket[j]);
          //printf(" path %d in cl ",0);
          //CP1
          //printf("\nj %d bucket[j+1] %ld \n",j,bucket[j+1]);
          //CP2          
          wr_printf(" in clause ");
          wr_print_clause(g,rotp(g,bucket[j+1]));          
          wr_printf(" as rec ");
          wg_print_record(g->db,rotp(g,bucket[j+1]));
          wr_printf("\n");

          // -- now storing to global ---
          printf("\nabout to store\n");
          
          cl=rotp(g,bucket[j+1]);
          resmeta=wr_calc_clause_meta(r_kb_g(g),cl,cl_metablock);
          hash=wr_add_cl_to_unithash(r_kb_g(g),cl,resmeta); 

        }
      }  
    }
  }
}

#endif

#ifdef __cplusplus
}
#endif
