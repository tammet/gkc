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

 /** @file dbparse.c
 *  Top level procedures for parsers
 *
 */

/* ====== Includes =============== */



#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <ctype.h>


#include "../Db/dbdata.h"
#include "../Db/dbmem.h"
#include "../Db/dballoc.h"
#include "../Db/dbdata.h"
#include "../Db/dbmpool.h"
#include "../Printer/dbotterprint.h"
#include "../Reasoner/clterm.h"
#include "../Reasoner/history.h"
#include "../Reasoner/sine.h"
#include "dbparse.h"
#include "dbgenparse.h"
#include "dbotterparse.h"
#include "dbprologparse.h"
#include "dbclausify.h"

               
/* ====== Private headers and defs ======== */


#define MAX_URI_SCHEME 10
#define VARDATALEN 1000
#define MARK_IMPORTED_NAMES

//#define DEBUG
//#undef DEBUG

//#define IDEBUG

/*
#ifdef DEBUG
#define DPRINTF(...) { printf(__VA_ARGS__); }
#else
#define DPRINTF(...) ;
#endif
*/

#define ERRPRINT

#define DPRINTF(...) 

#define json_get(obj,name) cJSON_GetObjectItemCaseSensitive(obj,name)
#define json_isstring(name) cJSON_IsString(name)
#define json_isnumber(name) cJSON_IsNumber(name)
#define json_isarray(name) cJSON_IsArray(name)
#define json_isobject(name) cJSON_IsObject(name)
#define json_key(obj) ((obj)->string)
#define json_valuestring(obj) ((obj)->valuestring)
#define json_valueint(obj) ((obj)->valueint)

//static void otter_escaped_str(void *db, char *iptr, char *buf, int buflen);

//static int wr_show_parse_error(glb* g, char* format, ...);
//static int show_parse_error(void* db, char* format, ...);
//static int show_parse_warning(void* db, char* format, ...);

int wg_parser_should_quote(char* s);

/* ======== Data ========================= */

/** Recognized URI schemes (used when parsing input data)
 * when adding new schemes, check that MAX_URI_SCHEME is enough to
 * store the entire scheme + '\0'
 */

struct uri_scheme_info {
  char *prefix;
  int length;
} uri_scheme_table_otter[] = {
  { "urn:", 4 },
  { "file:", 5 },
  { "http://", 7 },
  { "https://", 8 },
  { "mailto:", 7 },
  { NULL, 0 }
};


/* ====== Private protos ======== */

cJSON* wr_parse_json_infile(char* filename,char** guidebuf);
cJSON* wr_parse_json_infile_str(char* buf);
int wr_parse_injson_data(glb* g, cJSON* jdata);
void* wr_parse_injson_clause(glb* g, cJSON* clause);
void* wr_parse_injson_term(glb* g, cJSON* term);

int wr_is_tptp_cnf_clause(void* db, void* cl);
int wr_is_tptp_fof_clause(void* db, void* cl);
static int wr_frm_has_quantifier(void* db, void* frm);
int wr_is_tptp_import_clause(void* db, void* cl);

//void* wr_preprocess_tptp_cnf_clause(glb* g, void* mpool, void* cl);
//void* wr_preprocess_tptp_fof_clause(glb* g, void* mpool, void* cl, void* clname);
void* wr_process_tptp_import_clause(glb* g, void* mpool, void* cl);

/* number of included files that yielded clauses, counted over the whole
   process; wr_import_otter_file compares it with its value at entry, so
   that a file with include lines only is not reported as empty */
static int wr_included_files_with_clauses=0;
static int wr_include_open_failed=0; // an include line named a file that did not open

void db_err_printf2(char* s1, char* s2);

/* ====== Functions ============== */

/* ====== Parse json ============== */


/* ====== Parse otter and tptp ============== */


/* the file of each formula of an included file, for the source
   file(<file>,<name>) of the formula in a TPTP proof: the name with
   IMPORTED_NAME_PREFIX and a copy of the name of its file */

static char** wr_inc_names=NULL;
static char** wr_inc_files=NULL;
static long wr_inc_n=0, wr_inc_cap=0;

/* the integer atom of a formula name that the parser read as a term not(N)
   or -(N) (the TPTP name -3), or as +(N) (the TPTP name +4); NULL for any
   other term */
/* the number atom of a sign directly before a number in a term (-5, +5,
   -5.5): TPTP reads a signed number as one number. Called by the grammar
   (Parser/dbotter.y) for '-' term and '+' term; sign is '-' or '+'. A sign
   before a signed atom combines with its sign (-(-5) is 5). NULL when term
   is not an integer or a float atom: the caller then builds the term. */
void* wr_parse_signed_number(void* db, void* mpool, void* term, char sign) {
  char *str, buf[120];
  int type, neg;
  if (!term || !wg_isatom(db,term)) return NULL;
  type=wg_atomtype(db,term);
  if (type!=WG_INTTYPE && type!=WG_DOUBLETYPE) return NULL;
  str=wg_atomstr1(db,term);
  if (!str || !str[0] || strlen(str)>100) return NULL;
  neg=(sign=='-');
  if (str[0]=='-') { neg=!neg; str++; }
  else if (str[0]=='+') str++;
  // a + sign is kept in the text: the formula name +4 prints as +4
  snprintf(buf,sizeof(buf),"%c%s",neg ? '-' : '+',str);
  return wg_mkatom(db,mpool,type,buf,NULL);
}

static void* wr_signed_integer_name_pair(void* db, void* mpool, void* name) {
  void *op, *rest, *num;
  char *ops, *digits, buf[100];
  op=wg_first(db,name); rest=wg_rest(db,name);
  if (!op || !wg_isatom(db,op) || !rest || !wg_ispair(db,rest)) return NULL;
  if (wg_rest(db,rest)) return NULL; // one argument only
  num=wg_first(db,rest);
  if (!num || !wg_isatom(db,num) || wg_atomtype(db,num)!=WG_INTTYPE) return NULL;
  ops=wg_atomstr1(db,op); digits=wg_atomstr1(db,num);
  if (!ops || !digits || strlen(digits)>90) return NULL;
  if (!strcmp(ops,"not") || !strcmp(ops,"-")) snprintf(buf,sizeof(buf),"-%s",digits);
  else if (!strcmp(ops,"+")) snprintf(buf,sizeof(buf),"+%s",digits);
  else return NULL;
  return wg_mkatom(db,mpool,WG_INTTYPE,buf,NULL);
}

/* a formula name as an atom: a signed integer (-3, +4) becomes the integer
   atom with its sign; any other name that is not an atom (-a, [a,b]; no TPTP
   name) becomes the atom $invalid_name_N (N counts them), since the code
   after this reads a name as an atom */
static void* wr_signed_integer_name(void* db, void* mpool, void* name) {
  void* res;
  if (!name || !wg_ispair(db,name)) return name;
  res=wr_signed_integer_name_pair(db,mpool,name);
  if (!res) {
    // a number for each, so that two such formulas keep two names
    static long invalid_nr=0;
    char buf[50];
    snprintf(buf,sizeof(buf),"$invalid_name_%ld",++invalid_nr);
    res=wg_mkatom(db,mpool,WG_URITYPE,buf,NULL);
  }
  return res ? res : name;
}

static void wr_note_included_name(char* name, char* file) {
  static char* lastfile=NULL;
  char** a;
  if (!name || !file) return;
  if (!lastfile || strcmp(lastfile,file)) {
    lastfile=strdup(file);
    if (!lastfile) return;
  }
  if (wr_inc_n==wr_inc_cap) {
    long cap=(wr_inc_cap ? 2*wr_inc_cap : 1024);
    a=(char**)realloc(wr_inc_names,cap*sizeof(char*));
    if (!a) return;
    wr_inc_names=a;
    a=(char**)realloc(wr_inc_files,cap*sizeof(char*));
    if (!a) return;
    wr_inc_files=a;
    wr_inc_cap=cap;
  }
  wr_inc_names[wr_inc_n]=strdup(name);
  if (!wr_inc_names[wr_inc_n]) return;
  wr_inc_files[wr_inc_n++]=lastfile;
}

/* the file of a formula name with IMPORTED_NAME_PREFIX, NULL when unknown
   (a formula of a shared knowledge base read by another process) */

char* wr_included_name_file(char* name) {
  long i;
  if (!name) return NULL;
  for(i=wr_inc_n-1;i>=0;i--) if (!strcmp(wr_inc_names[i],name)) return wr_inc_files[i];
  return NULL;
}

/* the input files given on the command line: the first one whole (a path may
   have spaces), and their count. A formula of the second or a later input file
   has its name noted with its file (wr_note_included_name), so a run with one
   input file notes nothing */

static char* wr_first_input_file=NULL;
static int wr_input_file_count=0;

/* wr_note_input_file: called by main for each input file it reads (TPTP,
   simple or JSON syntax), before the file is read.
   wr_input_name_file: the input file of a formula name without
   IMPORTED_NAME_PREFIX, NULL when no input file was read */

/* -usekb: a formula may come from the shared knowledge base, which this
   process did not read; wr_input_name_file then gives NULL */
static int wr_input_with_kb=0;

void wr_note_kb_call(void) { wr_input_with_kb=1; }

void wr_note_input_file(char* filename) {
  if (!filename) return;
  wr_input_file_count++;
  if (wr_input_file_count==1) wr_first_input_file=strdup(filename);
}

char* wr_input_name_file(char* name) {
  char* file;
  if (wr_input_with_kb) return NULL;
  if (wr_input_file_count>1 && (file=wr_included_name_file(name))) return file;
  return wr_first_input_file;
}

/* In the input-wide SInE mode, gather raw formulas through the usual
   include resolver before any of the formulas is clausified. */
struct sine_parse_list {
  struct wr_sine_input_formula* formulas;
  size_t count, capacity;
};

static int wr_collect_sine_input(glb* g, void* mpool, void* list, int included) {
  void* db=g->db;
  struct sine_parse_list* input=(struct sine_parse_list*)g->sine_parse_input;
  for (;wg_ispair(db,list);list=wg_rest(db,list)) {
    void* item=wg_first(db,list);
    if (wr_is_tptp_import_clause(db,item)) {
      char* filename=g->filename;
      int imported=wr_included_files_with_clauses;
      wr_process_tptp_import_clause(g,mpool,item);
      g->filename=filename;
      if (g->parse_errflag || wr_included_files_with_clauses==imported) return 0;
      continue;
    }
    if (input->count==input->capacity) {
      size_t capacity=input->capacity ? 2*input->capacity : 256;
      struct wr_sine_input_formula* mem;
      if (capacity<input->capacity || capacity>SIZE_MAX/sizeof(*mem)) return 0;
      mem=(struct wr_sine_input_formula*)realloc(input->formulas,capacity*sizeof(*mem));
      if (!mem) return 0;
      input->capacity=capacity;
      input->formulas=mem;
    }
    input->formulas[input->count].item=item;
    input->formulas[input->count].file=g->filename;
    input->formulas[input->count++].included=included;
  }
  return 1;
}

static void* wr_parse_sine_input(glb* g, void* mpool, cvec clvec, void* list) {
  void* db=g->db;
  struct sine_parse_list input={0};
  unsigned char* keep=NULL;
  void* result=NULL;
  size_t first, end, i;
  int ok;
  char* problemfile=g->filename;

  g->sine_parse_input=&input;
  ok=wr_collect_sine_input(g,mpool,list,0);
  g->sine_parse_input=NULL;
  if (!ok) {
    if (!g->parse_errflag) wr_show_parse_error(g,"could not collect the input for pre_sine");
    goto done;
  }
  if (!input.count) goto done;
  keep=(unsigned char*)malloc(input.count);
  if (keep && !wr_sine_select_input(g,input.formulas,input.count,keep)) {
    free(keep);
    keep=NULL; /* Run the normal clausifier on all collected formulas. */
  }
  for (first=0;first<input.count && !g->parse_errflag;first=end) {
    void *segment=NULL, *clauses, *parsed;
    int included=input.formulas[first].included;
    char* file=input.formulas[first].file;
    end=first+1;
    while (end<input.count && input.formulas[end].included==included &&
           input.formulas[end].file==file) end++;
    for (i=end;i>first;i--) {
      if (keep && !keep[i-1]) continue;
      segment=wg_mkpair(db,mpool,input.formulas[i-1].item,segment);
      if (!segment) {
        wr_show_parse_error(g,"could not allocate the pre_sine input list");
        goto done;
      }
    }
    if (!segment) continue;
    g->parse_is_included_file=included;
    g->filename=file; // the names of the formulas of an included file record it
    clauses=wr_preprocess_clauselist(g,mpool,included ? NULL : clvec,segment,included);
    if (g->parse_errflag || !clauses) continue;
    parsed=wr_parse_clauselist(g,mpool,included ? NULL : clvec,clauses);
    if (parsed) result=parsed;
  }
done:
  g->filename=problemfile;
  g->parse_is_included_file=0;
  free(keep);
  free(input.formulas);
  return result;
}

int wr_import_otter_file(glb* g, char* filename, char* strasfile, cvec clvec, int isincluded) {
  void* db=g->db;
  parse_parm  pp;
  char* fnamestr=NULL;  
  FILE* fp=NULL;    
  //char* buf; 
  int pres=1;
  void* preprocessed=NULL;
  void* pres2=NULL;
  void *mpool=NULL;  
  int tmp_comp_funs,tmplen;
  int included_before=wr_included_files_with_clauses;
  
  //printf("\nstarting to read file %s \n",filename);
#ifdef DEBUG
  DPRINTF("wr_import_otter_file called\n");
  printf("\n filename %s \n",filename);
  printf("\n strasfile %s \n",strasfile);
  printf("\n isincluded %d \n",isincluded);
  (g->print_initial_parser_result)=1;
  (g->print_generic_parser_result)=1;
#endif        
  // set globals for parsing
  (g->filename)=filename;
  (g->parse_is_included_file)=isincluded;
#ifdef __EMSCRIPTEN__
  // wasm: an included file comes here again with the same g
  wr_str_free(g,(g->parse_skolem_prefix));
  wr_str_free(g,(g->parse_newpred_prefix));
#endif
  (g->parse_skolem_prefix)=wr_str_new(g,100);
  strncpy((g->parse_skolem_prefix),DEFAULT_SKOLEM_PREFIX,99);
  //(g->parse_skolem_nr)=0;
  (g->parse_newpred_prefix)=wr_str_new(g,100);
  strncpy((g->parse_newpred_prefix),DEFAULT_NEWPRED_PREFIX,99);
  //(g->parse_newpred_nr)=0;
  (g->parse_errmsg)=NULL;
  (g->parse_errflag)=0;
  if (!isincluded) wr_include_open_failed=0;

  tmp_comp_funs=(g->use_comp_funs);
  (g->use_comp_funs)=0;
  (g->in_has_fof)=0;
   
  if (strasfile==NULL) {  
    // input from file
    fnamestr=filename;
    //if (fnamestr && fnamestr[0]=='#') fnamestr=fnamestr+1;    
#ifdef DEBUG
    printf("\nreading from file %s\n",fnamestr);
#endif       
    fp=freopen(fnamestr, "r", stdin);
    //printf("\nfp is %ld",(long int) fp);    
    if (!fp) {
      //if (g->print_flag)
      //printf("\ncould not open file %s\n",fnamestr);
      db_err_printf2("could not open file",fnamestr);
      if (isincluded) wr_include_open_failed=1; // the input as a whole is an input error
      return 1;
    }
    pp.db=db;
    pp.filename=fnamestr;
    pp.foo=NULL; // indicates file case in YY_INPUT in dbotter.l
    pp.result=NULL;
    pp.errmsg=NULL;
    pp.json=(g->print_json);
  } else {
    // input from string
    if (!strasfile) {
      db_err_printf2("empty string given as input",strasfile);
      return 1;
    }  
    fnamestr="string";    
    pp.db=db;
    pp.filename=fnamestr;
    pp.foo="a"; // non-NULL indicates string case in YY_INPUT in dbotter.l    
    pp.buf = strasfile;
#ifdef DEBUG
    printf("\nreading from string %s\n",strasfile);
#endif    
    pp.length = strlen(strasfile);
    pp.pos = 0;
    pp.result=NULL;
    pp.errmsg=NULL;
    pp.json=(g->print_json);
  }   
  //mpool=wg_create_mpool(db,PARSER_MEMPOOL_SIZE); 
  mpool=(dbmemsegh(db)->infrm_mpool);
  pp.mpool=mpool;  
  pp.lexendterm=0;
  //printf("otter input:%s\n",(char*)pp.buf);
#ifdef DEBUG  
  printf("otter input:%s\n",(char*)pp.buf);  
#endif  
  wg_yyotterlex_init(&pp.yyscanner);
  wg_yyotterset_extra(&pp, pp.yyscanner);
  pres=wg_yyotterparse(&pp, pp.yyscanner);   
  wg_yyotterlex_destroy(pp.yyscanner);     
  //printf("\nwg_yyotterparse finished\n");     
  //wg_mpool_print(db,pp.result);
  //printf("\nresult: %d pp.result %s\n",pres,(char*)pp.result);

  if (pp.errmsg) {
    /* the lexer (dbotter.l) writes {"error": "<message>"} with the message
       not escaped: it holds a newline and the text of the input line. The
       message is escaped here, so that the generated parser stays as it is */
    const char* pre="{\"error\": \"";
    size_t pl=strlen(pre), ml=strlen(pp.errmsg);
    (g->parse_errflag)=1;
    if (ml>=pl && !strncmp(pp.errmsg,pre,pl)) {
      char* mid=malloc(ml+1);
      size_t k=ml-pl;
      tmplen=(int)(6*ml+20);
      (g->parse_errmsg)=malloc(tmplen);
      if (mid && g->parse_errmsg) {
        int n;
        memcpy(mid,pp.errmsg+pl,k); mid[k]=0;
        if (k>=2 && mid[k-2]=='"' && mid[k-1]=='}') mid[k-2]=0;   /* a truncated message has no end */
        n=snprintf(g->parse_errmsg,tmplen,"%s",pre);
        n+=wg_json_escape(g->parse_errmsg+n,tmplen-n-3,mid);
        snprintf(g->parse_errmsg+n,tmplen-n,"\"}");
      }
      if (mid) free(mid);
    } else {
      tmplen=strlen(pp.errmsg)+10;
      (g->parse_errmsg)=malloc(tmplen);
      if (g->parse_errmsg) {
        strncpy(g->parse_errmsg,pp.errmsg,tmplen);
      }
    }
    wr_free(g,pp.errmsg);
  }
  if (!pres && pp.result!=NULL) { 
    if ((g->print_initial_parser_result)>0) {
      printf("\nOtter parser result:\n");    
      wg_mpool_print(db,pp.result);
    }        
    // pre_sine acts with every output mode: the helpers of the special block
    // run with the output options of the call, often without -tptp
    if (g->sine_parse_input || (wr_pre_sine && !isincluded && !(g->inkb) &&
        !(dbmemsegh(db)->convert))) {
      // The parser already holds this input in the pool. Nested includes
      // now open their own input stream through the usual resolver.
      if (fp) { fclose(fp); fp=NULL; }
      if (g->sine_parse_input) {
        if (wr_collect_sine_input(g,mpool,pp.result,isincluded)) pres2=pp.result;
      } else {
        pres2=wr_parse_sine_input(g,mpool,clvec,pp.result);
      }
    } else {
      preprocessed=wr_preprocess_clauselist(g,mpool,clvec,pp.result,isincluded);
      //printf("\nwr_preprocess_clauselist finished\n");
      //preprocessed=wr_clausify_clauselist(g,mpool,clvec,pp.result);
      if (!(g->parse_errflag))
        pres2=wr_parse_clauselist(g,mpool,clvec,preprocessed);
    }
    //printf("\nwr_parse_clauselist finished\n");
  }
  //printf("\notterparse quitting.\n");
  /*
  if (pres2==NULL) {  
    DPRINTF("\npres2 is null.\n");  
  } else {
    //wg_mpool_print(db,pres2);
    if ((g->print_generic_parser_result)>0) {    
      printf("\nGeneric parser result:\n");
      wr_print_db_otter(g,(g->print_clause_detaillevel));
    }  
  } 
  */ 

  //wg_free_mpool(db,mpool); // TODO !!!!!!!!!!!!!!!!!!!

  if (fp) fclose(fp);
  (g->use_comp_funs)=tmp_comp_funs;
  /* An input that yielded no clauses used to return 1 in SILENCE: the
     caller cannot tell it apart from a parse error (which has already
     printed its own message via pp.errmsg), so an empty file, a
     comment-only file, an unterminated block comment and an empty cnf( )
     clause all exited 1 with no output at all
     (/opt/gk/Doc/MEMO_input_robustness.md S1/S2). Say what happened when
     nothing else has. */
  if (!isincluded && wr_include_open_failed) {
    // an include line named a file that could not be opened (its message is
    // printed): an input error, as for a missing input file
    wr_include_open_failed=0;
    return 1;
  }
  if (!pres && pres2==NULL && !(g->parse_errmsg) && !(g->parse_errflag) &&
      wr_included_files_with_clauses>included_before) {
    /* the file has include lines only, and the included files yielded
       clauses */
    return 0;
  }
  if (!pres && pres2==NULL && !(g->parse_errmsg)) {
    db_err_printf2("no clauses found in",
                   (filename)?filename:(char*)"the input text");
  }
  if (pres || pres2==NULL) return 1;
  else return 0;
}

/*
void wg_yyottererror (parse_parm* parm, void* scanner, char* msg) {
  printf("\n yyerror called with msg %s\n",msg);
  printf("\ input error at line %d token %s \n", yylineno,yytext);
  return;  
}  
*/

/*
void wg_yyottererror (const char *s) {
   char* errbuf;
   char* tmp;
  
   errbuf=malloc(1000);
   //(g->parser_errbuf)=errbuf;
   //snprintf(errbuf,1000,"input error at line %d: %s", wg_yyotterlineno, s);  
   sprintf(errbuf,1000,"input error at line %d: %s", wg_yyotterlineno, s);
   //tmp=xml_encode_str(errbuf);
   tmp=errbuf;
   //rqlgandalferr(-1,tmp);
   printf ("otterparse error at line %d: %s\n", wg_yyotterlineno, s);
   exit(0); 
   //printf ("parse error at line %d: %s\n", wg_yyotterlineno, s);
}

*/


int wr_import_prolog_file(glb* g, char* filename, char* strasfile, cvec clvec) {
  void *db=g->db;
  parse_parm  pp;
  char* fnamestr;  
  //FILE* fp;    
  
  DPRINTF("Hello from dbprologparse!\n"); 

  fnamestr=filename;   
  //fp=freopen(fnamestr, "r", stdin);
  pp.db=db;
  pp.filename=fnamestr;
  pp.foo="abcba";
  
  wg_yyprologlex_init(&pp.yyscanner);
  wg_yyprologset_extra(&pp, pp.yyscanner);
  wg_yyprologparse(&pp, pp.yyscanner);
         
  wg_yyprologlex_destroy(pp.yyscanner);
  DPRINTF("\nprologparse quitting.\n");
  
  return 0;  
}


/* ------- preprocess clauselist -------- */



void* wr_preprocess_clauselist
        (glb* g,void* mpool,cvec clvec,void* clauselist, int isincluded) {
  void* db=g->db;
  void* lpart;
  void *cl, *clname, *clrole;
  void* resultclause=NULL;
  void* resultlist=NULL;
  int clnr=0;
  char namebuf[1000];
  char rolebuf[100];
  gint cell;
  gcell *cellptr;
  void* copied;
  void* part;
  void* freevars;
  int clauseflag=1;
  int blen=990,bpos=0;

#ifdef DEBUG  
  printf("wr_preprocess_clauselist starting with clauselist\n");  
  wg_mpool_print(db,clauselist);
  printf("\n");
#endif       

  if (dbmemsegh(db)->convert) {
    clauselist=wg_inplace_reverselist(db,mpool,clauselist);    
  }    
  // loop over clauses
  clnr=1;
  if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->json) && !isincluded) {
    printf("[\n");
  }
  //wr_show_parse_error(g,"test %d",2);
  for(lpart=clauselist;wg_ispair(db,lpart);lpart=wg_rest(db,lpart),clnr++) {
    if (g->parse_errflag) break;
    cl=wg_first(db,lpart);
#ifdef DEBUG    
    printf("\nclause nr %d:",clnr);    
    wg_mpool_print(db,cl); 
    printf("\n");   
#endif    
    /*
    if (!wg_ispair(db,cl)) {
      show_parse_warning(db,"clause nr %d is atomic and hence ignored: ",clnr);     
      continue;
    } 
    */    
    // process one clause
#ifdef DEBUG
    printf("\nin wr_preprocess_clauselist  starting to process clause nr %d:\n",clnr);
    wg_mpool_print(db,cl); 
    printf("\n");   
#endif
#ifdef STORE_SOURCE_FRM  
/*
    //printf("\n in wr_preprocess_clauselist clause: ");
    //wg_mpool_print(db,cl); 
    //printf("\n");
    if (1) {
      if (wr_is_tptp_fof_clause(g,cl)) copied=wg_mpool_copy(db,mpool,cl);
      else copied=cl;
      //printf("\n copy: ");
      //wg_mpool_print(db,copied);
      //printf("\n");
      cell=alloc_listcell(db);
      if (!cell) {
        wr_show_parse_error(g,"failed to allocate a cell for storing source formula");        
        return NULL;
      }  
      cellptr = (gcell *) offsettoptr(db, cell);             
      (cellptr->car) = (gint)copied; //ptrtooffset(db, res);
      (cellptr->cdr) = (dbmemsegh(db)->infrmlist);
      (dbmemsegh(db)->infrmlist) = cell;    
    }  
*/    
#endif 
    if (wr_is_tptp_cnf_clause(db,cl) && wg_islog_uri(db,wg_nth(db,cl,2),"conjecture")) {
      // a cnf conjecture is read as the fof conjecture of the same disjunction
      // (the parser gives both the same form): the fof path negates it, and
      // its free variables are existential, as in a fof conjecture. A cnf
      // formula still must not contain a quantifier.
      if (wr_frm_has_quantifier(db,wg_nth(db,cl,3))) {
        wr_show_parse_error(g,"a cnf formula must not contain an explicit "
          "quantifier (cnf variables are universally quantified already): "
          "drop it, or use fof");
        return NULL;
      }
      wg_replacepair_first(db,cl,wg_mkatom(db,mpool,WG_URITYPE,"fof",NULL));
    }
    if (wr_is_tptp_import_clause(db,cl)) {
      // tptp import clause 
      wr_process_tptp_import_clause(g,mpool,cl);
      resultclause=NULL;
    } else if (wr_is_tptp_cnf_clause(db,cl)) {
      // tptp cnf clause
      clname=wr_signed_integer_name(db,mpool,wg_nth(db,cl,1));
      // the clause keeps the name atom in place of the term that the parser
      // read (-3 as not(3)), so a copy of the clause below copies the atom
      if (clname && wg_ispair(db,wg_rest(db,cl))) wg_replacepair_first(db,wg_rest(db,cl),clname);
#ifdef MARK_IMPORTED_NAMES      
      //printf("\n!!! clname %s\n",wg_atomstr1(db,clname));
      if (g->parse_is_included_file) {
        strncpy(namebuf,IMPORTED_NAME_PREFIX,900);
        strncat(namebuf,wg_atomstr1(db,clname),900);
        clname=wg_mkatom(db,mpool,WG_URITYPE,namebuf, NULL);
        wr_note_included_name(namebuf,g->filename);
      } else if (wr_input_file_count>1 && wg_atomstr1(db,clname)) {
        wr_note_included_name(wg_atomstr1(db,clname),g->filename);
      }
      //printf("\n!!! clnamenew %s\n",wg_atomstr1(db,clname));
#endif       
      clrole=wg_nth(db,cl,2); 
/*      
#ifdef STORE_SOURCE_FRM  
      //printf("\n in wr_preprocess_clauselist clause: ");
      //wg_mpool_print(db,cl); 
      //printf("\n");
      if (1) {
        copied=wg_mpool_copy(db,mpool,cl);        
        printf("\n copy: ");
        wg_mpool_print(db,copied);
        printf("\n");

        //(void*)(*((gint*)ptr));
        part=wg_rest(db,copied);
        *((gint*)part)=(gint)clname;       

        cell=alloc_listcell(db);
        if (!cell) {
          wr_show_parse_error(g,"failed to allocate a cell for storing source formula");        
          return NULL;
        }  
        cellptr = (gcell *) offsettoptr(db, cell);             
        (cellptr->car) = (gint)copied; //ptrtooffset(db, res);
        (cellptr->cdr) = (dbmemsegh(db)->infrmlist);
        (dbmemsegh(db)->infrmlist) = cell;    
      }  
#endif      
*/
      if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->tptp)) {
        bpos=0; 
        if (!wg_str_guarantee_space(db,&(g->tmp_printbuf),&blen,bpos+1000)) return NULL;
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,
                       "cnf('%s',%s,",wg_atomstr1(db,clname),wg_atomstr1(db,clrole)); 
        wg_expand_frm_for_print(db,mpool,cl);                             
        bpos=wg_print_frm_tptp(db,wg_nth(db,cl,3),&(g->tmp_printbuf),&blen,bpos);  
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,").");                       
        printf("%s\n",(g->tmp_printbuf));
      } else if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->json)) {  
        bpos=0;
        if (!wg_str_guarantee_space(db,&(g->tmp_printbuf),&blen,
              strlen(wg_atomstr1(db,clname))+
              strlen(wg_atomstr1(db,clrole))+1000)) return NULL;
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,"{\"@name\":");
        if (wg_contains_dquote(wg_atomstr1(db,clname))) {                   
          bpos+=wg_print_dquoted(&(g->tmp_printbuf),blen,bpos,wg_atomstr1(db,clname),0,0);        
        } else {
          bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,"\"%s\"",wg_atomstr1(db,clname));         
        }
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,",\"@role\":\"%s\",\"@logic\":",
                       wg_atomstr1(db,clrole));   
        wg_expand_frm_for_print(db,mpool,cl);                              
        bpos=wg_print_frm_json(db,mpool,wg_nth(db,cl,3),&(g->tmp_printbuf),&blen,bpos);
        if (bpos<0) return NULL;
        if (wg_rest(db,lpart)) {
          printf("%s},\n",(g->tmp_printbuf));
        } else {
          printf("%s}\n",(g->tmp_printbuf));
        }  
      }  
      resultclause=wr_preprocess_tptp_cnf_clause(g,mpool,cl);     
      resultclause=wg_mklist3(db,mpool,clname,clrole,resultclause);
    } else if (wr_is_tptp_fof_clause(db,cl)) {
      // tptp fof clause
      clname=wr_signed_integer_name(db,mpool,wg_nth(db,cl,1));
      // the clause keeps the name atom in place of the term that the parser
      // read (-3 as not(3)), so a copy of the clause below copies the atom
      if (clname && wg_ispair(db,wg_rest(db,cl))) wg_replacepair_first(db,wg_rest(db,cl),clname);
#ifdef MARK_IMPORTED_NAMES      
      //printf("\n!!! clname %s\n",wg_atomstr1(db,clname));
      if (g->parse_is_included_file) {
        strncpy(namebuf,IMPORTED_NAME_PREFIX,900);
        strncat(namebuf,wg_atomstr1(db,clname),900);
        clname=wg_mkatom(db,mpool,WG_URITYPE,namebuf, NULL);
        wr_note_included_name(namebuf,g->filename);
      } else if (wr_input_file_count>1 && wg_atomstr1(db,clname)) {
        wr_note_included_name(wg_atomstr1(db,clname),g->filename);
      }
      //printf("\n!!! clnamenew %s\n",wg_atomstr1(db,clname));
#endif      
      clrole=wg_nth(db,cl,2);
#ifdef STORE_SOURCE_FRM  
      if (g->store_fof_source) {
        copied=wg_mpool_copy(db,mpool,cl);        
        part=wg_rest(db,copied);
        *((gint*)part)=(gint)clname;       
        cell=alloc_listcell(db);
        if (!cell) {
          wr_show_parse_error(g,"failed to allocate a cell for storing source formula");        
          return NULL;
        }  
        cellptr = (gcell *) offsettoptr(db, cell);             
        (cellptr->car) = (gint)copied; //ptrtooffset(db, res);
        (cellptr->cdr) = (dbmemsegh(db)->infrmlist);
        (dbmemsegh(db)->infrmlist) = cell;    
      }  
#endif
      /*
      printf("\nin wr_preprocess_clauselist fof cl:\n");
      wg_mpool_print(db,cl); 
      printf("\n"); 
      */
      if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->tptp)) {
        bpos=0;
        if (!wg_str_guarantee_space(db,&(g->tmp_printbuf),&blen,bpos+1000)) return NULL;
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,
                       "fof('%s',%s,",wg_atomstr1(db,clname),wg_atomstr1(db,clrole));
        wg_expand_frm_for_print(db,mpool,cl);                
        bpos=wg_print_frm_tptp(db,wg_nth(db,cl,3),&(g->tmp_printbuf),&blen,bpos);
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,").");                       
        printf("%s\n",(g->tmp_printbuf));
      } else if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->json)) {  
        bpos=0;
        if (!wg_str_guarantee_space(db,&(g->tmp_printbuf),&blen,
              strlen(wg_atomstr1(db,clname))+
              strlen(wg_atomstr1(db,clrole))+1000)) return NULL;
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,"{\"@name\":");
        if (wg_contains_dquote(wg_atomstr1(db,clname))) {                   
          bpos+=wg_print_dquoted(&(g->tmp_printbuf),blen,bpos,wg_atomstr1(db,clname),0,0);        
        } else {
          bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,"\"%s\"",wg_atomstr1(db,clname));         
        }
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,",\"@role\":\"%s\",\"@logic\":",
                       wg_atomstr1(db,clrole));
        wg_expand_frm_for_print(db,mpool,cl);                                 
        bpos=wg_print_frm_json(db,mpool,wg_nth(db,cl,3),&(g->tmp_printbuf),&blen,bpos);
        if (bpos<0) return NULL;
        if (wg_rest(db,lpart)) {
          printf("%s},\n",(g->tmp_printbuf));
        } else {
          printf("%s}\n",(g->tmp_printbuf));
        }  
      }  
      resultclause=wr_preprocess_tptp_fof_clause(g,mpool,cl,clname); 
      if (resultclause) {
        resultclause=wg_mklist3(db,mpool,clname,clrole,resultclause);     
      }  
      if (g->parse_errflag) break;
    } else { 
      // otter clause  
      resultclause=cl;
      clrole=NULL;
      clname=NULL;      
#ifdef MARK_IMPORTED_NAMES      
      if (g->parse_is_included_file) {
        //printf("\n!!! clname %s\n",wg_atomstr1(db,clname));
        if (g->parse_is_included_file) {
          strncpy(namebuf,IMPORTED_NAME_PREFIX,900);
          strncat(namebuf,"ax1",900);
          clname=wg_mkatom(db,mpool,WG_URITYPE,namebuf, NULL);
        } else {
          strncpy(namebuf,"u:ax2",10);
          clname=wg_mkatom(db,mpool,WG_URITYPE,namebuf, NULL);
        }       
        //printf("\n!!! clnamenew %s\n",wg_atomstr1(db,clname)); 
        strncpy(rolebuf,"u:axiom",50);
        clrole=wg_mkatom(db,mpool,WG_URITYPE,rolebuf, NULL);
      }
#endif       
      if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->tptp)) {       
        bpos=0;
        sprintf(namebuf,"frm_%d",clnr);       
        clname=wg_mkatom(db,mpool,WG_URITYPE,namebuf, NULL);
        sprintf(rolebuf,"axiom");   
        clrole=wg_mkatom(db,mpool,WG_URITYPE,rolebuf, NULL);       
        if (!wg_str_guarantee_space(db,&(g->tmp_printbuf),&blen,bpos+1000)) return NULL;              
        clauseflag=1;
        freevars=wr_parse_freeoccs(g,mpool,NULL,cl,&clauseflag);
        /*
        printf("\n clauseflag %d freevars: \n",clauseflag);
        wg_mpool_print(db,freevars); 
        printf("\n");       
        */
        wg_expand_frm_for_print(db,mpool,cl);
        if (clauseflag) {
          bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,
                       "cnf('%s',%s,",wg_atomstr1(db,clname),wg_atomstr1(db,clrole));                                                           
          bpos=wg_print_cnf_tptp(db,cl,&(g->tmp_printbuf),&blen,bpos);          
        } else {
          if (freevars) cl=wg_mklist3(db,mpool,wg_makelogall(db,mpool),freevars,cl); 
          bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,
                       "fof('%s',%s,",wg_atomstr1(db,clname),wg_atomstr1(db,clrole));                                                                     
          bpos=wg_print_frm_tptp(db,cl,&(g->tmp_printbuf),&blen,bpos);
        } 
        bpos+=snprintf((g->tmp_printbuf)+bpos,blen-bpos,").");               
        printf("%s\n",(g->tmp_printbuf));
      } else if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->json)) {  
        bpos=0;
        if (!wg_str_guarantee_space(db,&(g->tmp_printbuf),&blen,1000)) return NULL; 
        wg_expand_frm_for_print(db,mpool,cl);                 
        bpos=wg_print_frm_json(db,mpool,cl,&(g->tmp_printbuf),&blen,bpos);
        if (bpos<0) return NULL;
        if (wg_rest(db,lpart)) {
          printf("%s,\n",(g->tmp_printbuf));
        } else {
          printf("%s\n",(g->tmp_printbuf));
        }  
      }  
      if (g->parse_is_included_file) {
        resultclause=wg_mklist3(db,mpool,clname,clrole,resultclause);
      } else {
        // new version for full logic for otter-style input
        resultclause=wr_clausify_formula(g,mpool,cl,NULL,NULL);
        resultclause=wg_mklist3(db,mpool,NULL,NULL,resultclause);
        // before was
        //resultclause=wg_mklist3(db,mpool,NULL,NULL,resultclause);  
      }  
      if (g->parse_errflag) break;  
    }        
#ifdef DEBUG
    printf("\nin wr_preprocess_clauselist resultclause:\n");
    wg_mpool_print(db,resultclause); 
    printf("\n\n"); 
#endif
    if (resultclause!=NULL) {
      resultlist=wg_mkpair(db,mpool,resultclause,resultlist);  
    }  
  } // end clause list loop 
  if ((dbmemsegh(db)->convert) && (dbmemsegh(db)->json))  {
    if (!isincluded) printf("]\n");
    else printf(",\n");
  }
  //free(vardata); // if taken from mpool, not freed
#ifdef DEBUG
  printf("\nin wr_preprocess_clauselist resultlist:\n");
  wg_mpool_print(db,resultlist); 
  printf("\n\n");  
#endif
  return resultlist;
}  


// like:
// ((u:cnf u:clause_2 u:axiom (((u:r2least u:X1) (a:not (u:c u:X1))))))

int wr_is_tptp_cnf_clause(void* db, void* cl) {
  void* fun;

  if (wg_isatom(db,cl)) return 0;
  fun=wg_first(db,cl);
  if (!wg_islog_uri(db,fun,"cnf")) return 0;
  if (wg_list_len(db,cl)!=4) return 0;
  return 1;
}

int wr_is_tptp_fof_clause(void* db, void* cl) {
  void* fun;

  if (wg_isatom(db,cl)) return 0;
  fun=wg_first(db,cl);
  if (!wg_islog_uri(db,fun,"fof")) return 0;
  if (wg_list_len(db,cl)!=4) return 0;  
  return 1;
}

// like: ((u:include u:Axioms/SWC001-0.ax))

int wr_is_tptp_import_clause(void* db, void* cl) {
  void* fun;

  if (wg_isatom(db,cl)) return 0;
  fun=wg_first(db,cl);
  if (!wg_islog_uri(db,fun,"include")) return 0;
  if (wg_list_len(db,cl)!=2) return 0;
  return 1;
}

/** Does this formula contain an explicit quantifier anywhere? */
static int wr_frm_has_quantifier(void* db, void* frm) {
  void* part;

  if (!frm) return 0;
  if (wg_isatom(db,frm)) return (wg_islogall(db,frm) || wg_islogexists(db,frm));
  if (!wg_ispair(db,frm)) return 0;
  for(part=frm; wg_ispair(db,part); part=wg_rest(db,part)) {
    if (wr_frm_has_quantifier(db,wg_first(db,part))) return 1;
  }
  return 0;
}

void* wr_preprocess_tptp_cnf_clause(glb* g, void* mpool, void* cl) {
  void* db=g->db;
  void* clpart;
  void* res;

  clpart=wg_first(db,wg_rest(db,wg_rest(db,wg_rest(db,cl))));
  /* A cnf formula must not carry explicit quantifiers: TPTP's grammar
     forbids them (cnf variables are implicitly universally quantified) and
     gkc used to ACCEPT them silently while giving a DIFFERENT answer --
     cnf(a,axiom, ! [X] : p(X)) failed to prove p(b), which the equivalent
     cnf(a,axiom,(p(X))) proves. A silently wrong answer is worse than a
     rejection (/opt/gk/Doc/MEMO_input_robustness.md A8). */
  if (wr_frm_has_quantifier(db,clpart)) {
    wr_show_parse_error(g,"a cnf formula must not contain an explicit "
      "quantifier (cnf variables are universally quantified already): "
      "drop it, or use fof");
    return NULL;
  }
  res=clpart;
  /*
  if (wg_ispair(db,wg_first(db,clpart))) {
    res=clpart;
  } else {
    res=clpart;
    //res=wg_mkpair(db,mpool,clpart,NULL);
  }
  */
  return res;
}

void wg_expand_frm_for_print(void* db, void* mpool, void* frm) {
  void* part;
  void* term;
  void* expanded;

  /*
  printf("\ncalling wg_expand_frm_for_print:\n");
  wg_mpool_print(db,frm);
  printf("\n");
  */
  if (!frm) return;
  if (wg_isatom(db,frm)) return;  
  for(part=frm; part!=NULL; part=wg_rest(db,part)) {
    term=wg_first(db,part);
    if (wg_ispair(db,term) && wg_isatom(db,wg_first(db,term)) &&
       wg_atomstr1(db,wg_first(db,term)) ) {
       
      if (!strcmp("$$lst",wg_atomstr1(db,wg_first(db,term)))) {
        if (!wg_ispair(db,wg_rest(db,term))) {
          expanded=wg_mkatom(db,mpool,WG_URITYPE,"$nil",NULL);
        } else {  
          expanded=wg_expand_frm_for_print_aux(db,mpool,wg_first(db,wg_rest(db,term)));
        }
        *((gint*)part)=(gint)expanded;
      }
    } else {
      wg_expand_frm_for_print(db,mpool,term);
    }  
  }
}

void* wg_expand_frm_for_print_aux(void* db, void* mpool, void* cl) { 
  void* res=NULL;
  void *term, *termpart, *fun;
  /*
  printf("\ncalling wg_expand_frm_for_print_aux:\n");
  wg_mpool_print(db,cl);
  printf("\n");
  */
  res=wg_mkatom(db,mpool,WG_URITYPE,"$nil",NULL);    
  if (!cl) return res;
  if (!wg_ispair(db,cl)) return cl;
  fun=wg_mkatom(db,mpool,WG_URITYPE,"$list",NULL);
  if (!res || !fun) return NULL;
  if (wg_isatom(db,wg_first(db,cl)) &&
      wg_atomstr1(db,wg_first(db,cl)) ) {
    if (!strcmp("$$lst",wg_atomstr1(db,wg_first(db,cl)))) {
      // $$lst term
      if (!wg_ispair(db,wg_rest(db,cl))) {
        term=wg_mkatom(db,mpool,WG_URITYPE,"$nil",NULL);
      } else {  
        term=wg_expand_frm_for_print_aux(db,mpool,wg_first(db,wg_rest(db,cl)));
      }    
      return term;      
    }     
  } 
  term=NULL;
  termpart=wg_inplace_reverselist(db,mpool,cl);  
  for(;wg_ispair(db,termpart);termpart=wg_rest(db,termpart)) {        
    wg_expand_frm_for_print(db,mpool,termpart); 
    term=wg_first(db,termpart);     
    res=wg_mklist3(db,mpool,fun,term,res);
    if (!res) return NULL;
  }
  return res;
}

/*
int wr_check_fof_cnf_freevars(glb* g, void* mpool, void* cl, void** freevarsptr) {
  

}
*/


void *wr_parse_freeoccs(glb* g, void* mpool, void* vars, void* frm, int* clauseflag) {
  void *db=g->db;
  void *arg2, *arg3;
  void *op, *newvars, *termoccs, *freeoccs;
  void *term, *termpart;
  int len;
  /*
  printf("\nwr_parse_freeoccs on ");
  wg_mpool_print(db,frm);
  printf("\nvars \n");
  wg_mpool_print(db,vars);
  printf("\n");
  */
  if (frm==NULL) return NULL;
  if (wg_isatom(db,frm)) {
    // simple atom
    if ((wg_atomtype(db,frm)!=WG_URITYPE) && (wg_atomtype(db,frm)!=WG_VARTYPE)) return NULL;
    if (wg_atomstr2(db,frm)!=NULL) return NULL;
    if((wg_atomtype(db,frm)==WG_VARTYPE) ||
      ((g->parse_caps_as_var && wg_atomstr1(db,frm) &&
        isupper((unsigned char)(wg_atomstr1(db,frm)[0]))) ||
        (g->parse_question_as_var && wg_atomstr1(db,frm) &&
         wg_atomstr1(db,frm)[0]=='?') )) { 
      if (!wr_freeoccs_invars(g,mpool,vars,frm)) {
        return wg_mkpair(db,mpool,frm,NULL);
      }                 
    } 
    if (wg_islogtrue(db,frm) || wg_islogfalse(db,frm)) *clauseflag=0;  
    return NULL;
  }  
  op=wg_first(db,frm);
  len=wg_list_len(db,frm);
  if (wg_ispair(db,op) && len<2) {
    // pointless parenthesis around formula: lift up
    return wr_parse_freeoccs(g,mpool,vars,op,clauseflag);
  }
  if (wg_ispair(db,op)) {
    // should not happen
    return NULL;
  }
  if (wg_islogall(db,op) || wg_islogexists(db,op)) {
    // quantifier
    *clauseflag=0;
    arg2=wg_first(db,wg_rest(db,frm));
    arg3=wg_first(db,wg_rest(db,wg_rest(db,frm)));
    newvars=wr_miniscope_varssubset(g,mpool,arg2,vars);    
    termoccs=wr_parse_freeoccs(g,mpool,newvars,arg3,clauseflag);
    return termoccs;  
  } else {
    // logical or a nonlogical term: loop over    
    freeoccs=NULL;
    if (wg_islogconnective(db,op)) {
      if (!(wg_islogor(db,op) || wg_islogneg(db,op))) *clauseflag=0;
      termpart=wg_rest(db,frm);
    } else {
      termpart=wg_rest(db,frm); //frm;
    }  
    for(; termpart!=NULL; termpart=wg_rest(db,termpart)) {
      term=wg_first(db,termpart);
      if (!term) continue;
      termoccs=wr_parse_freeoccs(g,mpool,vars,term,clauseflag);     
      if (termoccs) freeoccs=wr_add_freeoccs(g,mpool,freeoccs,termoccs);      
    }
    return freeoccs;
  } 
}

int wr_is_parse_var(glb* g,void* ptr) {
  void* db=g->db;
  char *s;
  
  if (!wg_isatom(db,ptr) || wg_atomtype(db,ptr)!=WG_URITYPE) return 0;
  s=wg_atomstr1(db,ptr);
  return wr_is_parse_varstr(g,s);  
}

int wr_is_parse_varstr(glb* g, char* s) {
  if ((*s)=='\0') return 0;
  if (*s >= 'A' && *s <= 'Z') return 1; 
  if (*s == '?') return 1;     
  return 0;
}

/* the clausification of a huge input (wr_preprocess_tptp_fof_clause): a formula
   is clausified in the pool of the input as before, with a limit of that pool of
   CNF_HUGE_POOL_BYTES. When the pool would pass it, the clausification of the
   formula is undone, and the formula and all later formulas of the input are
   clausified each in a pool of their own. The usual problems stay below the limit
   (CASC-J12, CASC-30 and CASC-J13 FEQ, FNE and UEQ: at most 2.88e9 bytes for a
   problem that clausifies in one pool, at most 1.24e9 for all others). */
#define CNF_HUGE_POOL_BYTES ((gint)2000000000)

void* wr_preprocess_tptp_fof_clause(glb* g, void* mpool, void* cl, void* clname) {
  void* db=g->db;
  void* clpart;
  void* res;
  void* tmp;
  void* cltype;
  void* name;
  void* skname=NULL;
  char* namestr;
  char namebuf[1000];
  //gint cell;
  //gcell *cellptr;


#ifdef DEBUG
  printf("in wr_preprocess_tptp_fof_clause given cl:\n");  
  wg_mpool_print(db,cl); 
  printf("\n");
#endif   
  (g->in_has_fof)|=1;
  // insert to source list
  //printf("\n(g->in_has_fof) %d\n",(g->in_has_fof));
  cltype=wg_first(db,wg_rest(db,wg_rest(db,cl)));
  clpart=wg_first(db,wg_rest(db,wg_rest(db,wg_rest(db,cl))));
#ifdef DEBUG
  printf("in wr_preprocess_tptp_fof_clause cltype:\n");  
  wg_mpool_print(db,cltype); 
  printf("\n");
#endif 
#ifdef DEBUG
  printf("in wr_preprocess_tptp_fof_clause clpart:\n");  
  wg_mpool_print(db,clpart); 
  printf("\n");
#endif 
  if (!strcmp(wg_atomstr1(db,cltype),"conjecture")) {
    (g->in_has_fof)|=4; // the SZS status of a proof is Theorem (Reasoner/history.c)
    // must be negated
    // clpart=wg_mkpair(db,mpool,wg_makelogneg(db,mpool),clpart); // old
    clpart=wg_mklist2(db,mpool,wg_makelogneg(db,mpool),clpart);
    cltype=wg_mkatom(db,mpool,WG_URITYPE,"negated_conjecture",NULL);
  }
  // naming part for skolemization
#ifdef STORE_SKOLEM_STEPS   
  if (g->store_fof_skolem_steps) {
    name=clname; //wg_first(db,wg_rest(db,cl));
    if (name && wg_isatom(db,name)) {
      namestr=wg_atomstr1(db,name);
      strncpy(namebuf,namestr,900);
      strncat(namebuf,SKOLEM_CLNAME_SUFFIX,900);
      skname=wg_mkatom(db,mpool,WG_URITYPE,namebuf, NULL);
    } else {
      skname=NULL;
    }
  }  
#endif  
#ifdef DEBUG
  printf("in wr_preprocess_tptp_fof_clause clpart:\n");  
  wg_mpool_print(db,clpart); 
  printf("\n");
#endif
  { // the input whose pool passed the limit: its later formulas in pools of their own
    static void* cnf_huge_input=NULL;
    static gint cnf_huge_used=0; // the bytes in use at the switch (a new pool of the same address has fewer)
    if (cnf_huge_input==mpool && wg_mpool_used(db,mpool)<cnf_huge_used) cnf_huge_input=NULL;
    tmp=NULL;
    if (cnf_huge_input!=mpool) {
      // the usual clausification, in the pool of the input with its limit; the
      // state that an undo puts back
      mpool_mark mark;
      int skn=(dbmemsegh(db)->parse_skolem_nr), npn=(dbmemsegh(db)->parse_newpred_nr);
      gint infl=(dbmemsegh(db)->infrmlist);
      gint dberr=(dbmemsegh(db)->errflag);
      void* tab=wr_cnf_table_head();
      wg_mpool_get_mark(db,mpool,&mark);
      wg_mpool_limit_pool=mpool; wg_mpool_limit_bytes=CNF_HUGE_POOL_BYTES; wg_mpool_limit_hit=0;
      wr_cnf_undo_begin(g);
      { // at the refusal of the pool, extend_mpool jumps back here
        jmp_buf jb;
        void* volatile vres=NULL;
        wg_mpool_limit_jmp=&jb;
        if (!setjmp(jb)) vres=wr_clausify_formula(g,mpool,clpart,cltype,skname);
        wg_mpool_limit_jmp=NULL;
        tmp=vres;
      }
      wg_mpool_limit_pool=NULL;
      if (wg_mpool_limit_hit && wr_cnf_undo_ok()) {
        // undone: the in-place replacements, the pool, the stored steps, the table, the counters, the error
        wr_cnf_undo_apply(g);
        wg_mpool_rollback(db,mpool,&mark);
        (dbmemsegh(db)->parse_skolem_nr)=skn; (dbmemsegh(db)->parse_newpred_nr)=npn;
        (dbmemsegh(db)->infrmlist)=infl;
        wr_cnf_set_table_head(tab);
        (dbmemsegh(db)->errflag)=dberr;
        (g->parse_errflag)=0;
        if (g->parse_errmsg) { wr_free(g,g->parse_errmsg); (g->parse_errmsg)=NULL; }
        cnf_huge_input=mpool; cnf_huge_used=wg_mpool_used(db,mpool);
      } else if (wg_mpool_limit_hit) {
        // the limit was hit but the log could not grow: an error, no undo
        wr_cnf_undo_abort(g);
        tmp=NULL;
      } else if (!wr_cnf_undo_flush(g)) {
        // the try is kept: its stored steps into infrmlist now
        tmp=NULL;
      }
      wr_cnf_undo_end();
      wg_mpool_limit_hit=0;
    }
    if (cnf_huge_input==mpool) {
    // the clausification in a pool of its own, emptied after each formula, so the
    // intermediate formulas do not stay in the pool of the input. The formula is
    // copied into it first (the skolemization replaces variables in place); the
    // objects that outlive the formula go to mpool (wr_cnf_keep_mpool,
    // dbclausify.c), and the result is copied there.
    static void* cnf_formula_pool=NULL;
    void* frm;
    if (!cnf_formula_pool) cnf_formula_pool=wg_create_mpool(db,PARSER_MEMPOOL_SIZE);
    frm=(cnf_formula_pool ? wg_mpool_copy(db,cnf_formula_pool,clpart) : NULL);
    if (frm || !clpart) {
      wr_cnf_keep_mpool=mpool;
      tmp=wr_clausify_formula(g,cnf_formula_pool,frm,cltype,skname);
      if (g->parse_errflag) tmp=NULL; // nothing of the emptied pool is returned
      else if (tmp) tmp=wr_clausify_copy_out(g,mpool,cnf_formula_pool,tmp);
      wr_cnf_keep_mpool=NULL;
      wg_reset_mpool(db,cnf_formula_pool);
    } else {
      tmp=wr_clausify_formula(g,mpool,clpart,cltype,skname);
    }
    }
  }
#ifdef DEBUG
  printf("in wr_preprocess_tptp_fof_clause wr_clausify_formula resulting with frm\n");  
  wg_mpool_print(db,tmp); 
  printf("\n");
#endif
  res=tmp;

  /*
  if (wg_ispair(db,wg_first(db,clpart))) {
    res=clpart;
  } else {
    res=clpart;
    //res=wg_mkpair(db,mpool,clpart,NULL);
  }
  */
  return res;
}

void* wr_process_tptp_import_clause(glb* g, void* mpool, void* cl) {
  void* db=g->db;
  void* pathatom;
  char* str;
  char* filename=NULL;
  FILE* fp;
  int bytes;
  char* axiomfolder="/opt/TPTP/";
  char* envfolder=NULL;
  char *lastslash = NULL;
  //char *parent = NULL;
  char* p1;
  char* p2;
  char* str2;
  int tmp;
 
#ifdef IDEBUG
  printf("\nwr_process_tptp_import_clause starts with\n");
  wg_mpool_print(db,cl); 
  printf("\n");
  printf("\nproblem filename is %s\n",g->filename);
#endif

  if (!(g->filename) || strlen(g->filename)<1) {
    wr_show_parse_error(g,"no filename given in wr_process_tptp_import_clause\n");
    return NULL;
  }
  pathatom=wg_nth(db,cl,1);
  envfolder=getenv("TPTP");
#ifdef IDEBUG
  //printf("\npathatom is\n");
  //wg_mpool_print(db,pathatom); 
  printf("\nTPTP env var value is %s\n",envfolder);
  printf("\n$TPTP env var value is  %s\n",getenv("$TPTP"));
  //wg_mpool_print(db,envfolder);
  //printf("\nwg_atomtype(db,pathatom) %d WG_URITYPE %d\n",wg_atomtype(db,pathatom),WG_URITYPE);
  //printf("\n");
#endif  
  if (wg_atomtype(db,pathatom)!=WG_URITYPE) return 0;  
  str=wg_atomstr1(db,pathatom); 
  if (str && str[0]=='#') str=str+1;
  lastslash=strrchr(g->filename,'/');
  if (lastslash!=NULL) {
    bytes=strlen(str)+strlen(g->filename)+10;
    str2=wg_alloc_mpool(db,mpool,bytes);
    if (!str2) return NULL;
    for(p1=(g->filename), p2=str2; p1<lastslash; p1++, p2++) {
      *p2=*p1;
    }
    *p2=(char)0;    
    strcat(str2,"/");
    strcat(str2,str);    
  } else {
    str2=str;
  }  
#ifdef IDEBUG
  //printf("\nstr %s\n",str);
  //printf("\nstr2 %s\n",str2);
  fp=fopen(str,"r");
  if (fp!=NULL) {
    printf("\nfile %s found\n",str); 
    fclose(fp);
  } else {
    printf("\nfile %s not found\n",str); 
  }  
  fp=fopen(str2,"r");
  if (fp!=NULL) {
    printf("\nfile %s found\n",str2); 
    fclose(fp);
  } else {
    printf("\nfile %s not found\n",str2); 
  }  
#endif
  //printf("\nfirst import path str2: %s\n",str2);  
  fp=fopen(str2,"r");
  if (fp!=NULL) {
    // succeeded to open axiom file: use that
    fclose(fp);
    filename=str2; 
  } else {
    if (envfolder) axiomfolder=envfolder;
    // failed to open axiom file: try env or default axiom folder
    bytes=strlen(str)+strlen(axiomfolder)+10;
    filename=wg_alloc_mpool(db,mpool,bytes);
#ifdef IDEBUG
    printf("\nalloced filename %s\n",filename);
#endif    
    if (!filename) {
      wr_show_parse_error(g,"cannot allocate filename in wr_process_tptp_import_clause\n");
      return NULL;
    }
    strcpy(filename,axiomfolder);
    if (envfolder) strcat(filename,"/");
    strcat(filename,str);
    //printf("\nsecond import path str: %s\n",filename);
  }
  //tmp=
#ifdef IDEBUG
  printf("\nfilename %s\n",filename);
#endif   
  tmp=(g->parse_is_included_file);
  int has_fof=(g->in_has_fof); // wr_import_otter_file clears it for the included file
  char* outer_filename=(g->filename); // wr_import_otter_file sets it to the included file
  if (!wr_import_otter_file(g,filename,NULL,NULL,1)) wr_included_files_with_clauses++;
  (g->filename)=outer_filename; // a later include line is relative to this file again
  (g->parse_is_included_file)=tmp;
  (g->in_has_fof)|=has_fof;
  return NULL;
}


/* ---- convert parser-returned list to db records --------- */

/*

 a clause is a list of three els: name, role, clause
 where name and role could be NULL

*/


void* wr_parse_clauselist(glb* g,void* mpool,cvec clvec,void* clauselist) {
  void* db=g->db;
  void* lpart;
  void* cl;
  int clnr=0;
  void *clause, *name, *role;
  void* record=NULL;
  void* resultlist=NULL;
  char** vardata;
  int i;
  void* propfun;
  void *frm, *flt, *fltpart;
  gint cell;
  gcell *cellptr;
  
#ifdef DEBUG  
  DPRINTF("wr_parse_clauselist starting with clauselist\n");  
  wg_mpool_print(db,clauselist); 
  DPRINTF("\n");
#endif
   
  if (clvec!=NULL) CVEC_NEXT(clvec)=CVEC_START; 
  // create vardata block by malloc or inside mpool

  vardata=(char**)(wg_alloc_mpool(db,mpool,sizeof(char*)*VARDATALEN));
  if (vardata==NULL) {
    wr_show_parse_error(g,"cannot allocate vardata in wg_parse_clauselist");
    //(g->parse_errflag)=1;
    return NULL;
  }  
  //vardata=(char**)(malloc(sizeof(char*)*VARDATALEN));
  for(i=0;i<VARDATALEN;i++) vardata[i]=NULL; // pointers to varstrings  
  propfun=wg_mkatom(db,mpool,WG_URITYPE,PROPVAR_PREDSYMB,NULL);
  // loop over clauses  
  for(lpart=clauselist,clnr=0;wg_ispair(db,lpart);lpart=wg_rest(db,lpart),clnr++) {
    //if (clnr%10000==0) printf("clnr %d\n",clnr)
    if (g->parse_errflag) break;
    clause=wg_first(db,lpart);  
    if (!wg_ispair(db,clause)) {
      name=NULL;
      role=NULL;
      frm=clause;
    } else {
      if (wg_list_len(db,clause)!=3) {
        wr_show_parse_error(g,"clause in wg_parse_clauselist not a triple");
        //(g->parse_errflag)=1;
        return NULL;
      }
      name=wg_nth(db,clause,0);
      role=wg_nth(db,clause,1);
      frm=wg_nth(db,clause,2);     
    }
#ifdef DEBUG     
    printf("\nin wr_parse_clauselist frm nr %d:\n",clnr);    
    wg_mpool_print(db,frm); 
    printf("\n");
#endif
    flt=wr_flatten_logclause(g,mpool,frm);
#ifdef DEBUG 
    printf("\nin wr_parse_clauselist got flt nr %d:\n",clnr);    
    wg_mpool_print(db,flt); 
    printf("\n");
#endif
    for(fltpart=flt; fltpart!=NULL; fltpart=wg_rest(db,fltpart)) {
      cl=wg_first( db,fltpart);

      //printf("\nin wr_parse_clauselist inner cl nr %d:\n",clnr);    
      //wg_mpool_print(db,cl); 
      //printf("\n");
      record=wr_parse_clause(g,mpool,cl,clvec,vardata,propfun,name,role);    
      if (!record) continue; // parsing failed if NULL 
      // add record to the clauselist in db
      cell=alloc_listcell(db);
      if (!cell) {
        wr_show_parse_error(g,"failed to allocate a cell");
        //(g->parse_errflag)=1;
        return NULL;
      }  
      cellptr = (gcell *) offsettoptr(db, cell);
      (cellptr->car) = ptrtooffset(db, record);
      (cellptr->cdr) = (dbmemsegh(db)->clauselist);
      (dbmemsegh(db)->clauselist) = cell;       
      // add to resultlist, which is not really needed   
      resultlist=wg_mkpair(db,mpool,record,resultlist); // not really needed!!
      if (!resultlist) {
        wr_show_parse_error(g,"failed to add a clause to resultlist");
        //(g->parse_errflag)=1;
        return NULL;
      }
      // if clvec present, store record to clvec, given enough space
      if (clvec!=NULL) {
        if ((clvec[1]+1)<clvec[0]) {
          clvec[clvec[1]]=(gint)record; 
          ++(clvec[1]);
        } 
      }    
    }
  } // end clause list loop 
  DPRINTF("\nwr_parse_clauselist ending\n");
  //free(vardata); // if taken from mpool, not freed
  return resultlist;
}  

void* wr_parse_clause(glb* g,void* mpool,void* cl,cvec clvec,
        char** vardata,void* propfun, void* name, void* role) {
  void* db=g->db;
  void *clpart, *lit, *atom;
  int clnr=0;
  int litnr=0;
  int isneg=0;
  void *fun, *tmpptr, *atomres;
  gint ameta, tmpres2, setres, setres2, history;
  void* record=NULL;
  int issimple, i;
  void *termpart, *subterm;
  char *namestr, *rolestr;
  int rolenr;
  void* resultlist=NULL;

#ifdef DEBUG    
  printf("\n++ in wr_parse_clause clause is: %d\n",clnr);    
  wg_mpool_print(db,cl); 
  printf("\n");
#endif    
  if (!wg_ispair(db,cl)) {    
    //show_parse_warning(db,"clause nr %d is atomic: ",clnr); 
    cl=wg_mklist1(db,mpool,cl);
#ifdef DEBUG      
    wg_mpool_print(db,cl); 
    printf("\n");    
    printf("\nCP1X\n");
#endif      
    //return NULL;
  }  
  // examine clause: find clause length and check if simple clause    
  issimple=1;
  litnr=0;
  for(clpart=cl;wg_ispair(db,clpart);clpart=wg_rest(db,clpart),litnr++) {
    if (g->parse_errflag) return NULL;
    lit=wg_first(db,clpart); 
#ifdef DEBUG      
    printf("\nlit: ");
    wg_mpool_print(db,lit); 
    printf("\n");      
#endif      
    if (!wg_ispair(db,lit)) { issimple=0; continue; }
    fun=wg_first(db,lit);
    if (wg_ispair(db,fun) && wg_mpool_bad_ptr(db,fun)) {
      wr_show_parse_error(g," wrong syntax in clause nr %d ",clnr);
      return NULL;
    }
    if (wg_atomtype(db,fun)==WG_ANONCONSTTYPE && !strcmp(wg_atomstr1(db,fun),"not")) { issimple=0; continue; }    
    for(termpart=lit;wg_ispair(db,termpart);termpart=wg_rest(db,termpart)) {
      subterm=wg_first(db,termpart);
#ifdef DEBUG        
      printf("\nsubterm: ");
      wg_mpool_print(db,subterm); 
      printf("\n");
#endif        
      if (subterm!=NULL && wg_ispair(db,subterm)) { issimple=0; break; }     
      if (wg_atomtype(db,subterm)==WG_VARTYPE) { issimple=0; break; } 
      if (wg_atomtype(db,subterm)==WG_URITYPE && wg_atomstr1(db,subterm) && 
          wg_atomstr2(db,subterm)!=NULL &&
          ( (g->parse_caps_as_var && isupper((unsigned char)(wg_atomstr1(db,subterm)[0]))) ||
            (g->parse_question_as_var && wg_atomstr1(db,subterm)[0]=='?') )) {issimple=0; break;} 
    }      
  }        
  if (litnr>1) issimple=0;   
  // create record for a rule clause
  if (!issimple) {
    record=wr_create_rule_clause(g,litnr);   
    if (((gint)record)==0) {
      //free(vardata);
      return NULL;
    }
    resultlist=wg_mkpair(db,mpool,record,resultlist);       
  }  
  // clear vardata block for the next clause
  for(i=0;i<VARDATALEN;i++) {
    if (vardata[i]==NULL) break;
    vardata[i]=NULL;       
  }      
  // process one clause
  for(clpart=cl,litnr=0;wg_ispair(db,clpart);clpart=wg_rest(db,clpart),litnr++) {      
    if (g->parse_errflag) return NULL;
    lit=wg_first(db,clpart);
#ifdef DEBUG    
    printf("\nlit nr  %d:",litnr);    
    wg_mpool_print(db,lit); 
    printf("\n");
#endif      
    if (!wg_ispair(db,lit)) {        
      lit=wg_mkpair(db,mpool,propfun,wg_mkpair(db,mpool,lit,NULL));
      if (!lit) {
        //show_parse_warning(db,"failed to make a literal"); 
        wr_show_parse_error(g,"failed to make a literal");
        return NULL;
      }
      //show_parse_warning(db,"lit nr %d in clause nr %d is atomic and hence prefixed: ",litnr,clnr); 
      //wg_mpool_print(db,lit);
      //printf("\n");
#ifdef DEBUG        
      wg_mpool_print(db,lit); 
      printf("\n");
#endif        
      //continue;
    }               
    fun=wg_first(db,lit);
    if (!wg_isatom(db,fun)) {
      //show_parse_warning(db,"lit nr %d in clause nr %d has nonatomic leadfun and hence ignored: ",litnr,clnr); 
      wr_show_parse_error(g,"lit nr %d in clause nr %d has nonatomic leadfun and hence ignored: ",litnr,clnr);
#ifdef DEBUG        
      wg_mpool_print(db,fun); 
      printf("\n");
#endif        
      //continue;
      return NULL;
    }     
    isneg=0;
    if (wg_atomtype(db,fun)==WG_ANONCONSTTYPE && 
        !strcmp(wg_atomstr1(db,fun),"not") &&
        wg_atomstr2(db,fun)==NULL) {
      DPRINTF("detected negation");
      isneg=1;            
      tmpptr=wg_rest(db,lit);    
      if (!wg_ispair(db,tmpptr)) {          
        //show_parse_warning(db,"lit nr %d in clause nr %d does not contain proper atom after negation and hence ignored: ",litnr,clnr);         
        wr_show_parse_error(g,"lit nr %d in clause nr %d does not contain proper atom after negation and hence ignored: ",litnr,clnr);
#ifdef DEBUG          
        wg_mpool_print(db,lit); 
        printf("\n");
#endif          
        //continue;
        return NULL;
      } 
      atom=wg_first(db,tmpptr);
      if (!wg_ispair(db,atom)) {
        atom=wg_mkpair(db,mpool,propfun,wg_mkpair(db,mpool,atom,NULL));
        if (!atom) {
          //show_parse_warning(db,"failed to make an atom"); 
          wr_show_parse_error(g,"failed to make an atom"); 
          return NULL;
        }        
        //show_parse_warning(db,"lit nr %d in clause nr %d was atomic and is prefixed\n: ",litnr,clnr); 
#ifdef DEBUG          
        wg_mpool_print(db,lit); 
        printf("\n");
#endif          
        //continue;
      }
      fun=wg_first(db,atom);
      if (!wg_isatom(db,fun)) {
        //show_parse_warning(db,"lit nr %d in clause nr %d has nonatomic leadfun and hence ignored: ",litnr,clnr); 
        wr_show_parse_error(g,"lit nr %d in clause nr %d has nonatomic leadfun and hence ignored",litnr,clnr);
        //(g->parse_errflag)=1;
#ifdef DEBUG          
        wg_mpool_print(db,fun); 
        printf("\n");
#endif          
        //continue;
        return NULL;
      }         
    } else {
      atom=lit;
    }      
#ifdef DEBUG      
    DPRINTF("atom isneg %d: ",isneg);
    wg_mpool_print(db,atom);
#endif      
    // parse an atom in the clause
    atomres=wr_parse_atom(g,mpool,atom,isneg,issimple,vardata); 
    if (atomres==NULL) {
      wr_show_parse_error(g,"problem converting an atom to record");
      //(g->parse_errflag)=1;
      //free(vardata);
      return NULL;        
    }
    if (issimple) {
      wr_convert_atom_fact_clause(g,atomres,isneg);
      resultlist=wg_mkpair(db,mpool,atomres,resultlist);
      if (!resultlist) {
        //show_parse_warning(db,"failed to extend resultlist"); 
        wr_show_parse_error(g,"failed to extend resultlist"); 
        //(g->parse_errflag)=1;         
        return NULL;          
      }       
      record=atomres; // for storage of record in clvec
      break;        
    } else {     
      ameta=0;        
      if (isneg) ameta=(ameta | ATOM_META_NEG);      
      setres=wr_set_rule_clause_atom_meta(g,record,litnr,ameta);                
      tmpres2=wg_encode_record(db,atomres);
      setres2=wr_set_rule_clause_atom(g,record,litnr,tmpres2);
      if (setres!=0 || setres2!=0) {
        // wg_delete_record(db,atomres); // might leak memory
        wr_free(g,vardata);
        return NULL; 
      }   
    }        
          
  } // end one clause processing loop
  // set history 
  if (name && wg_isatom(db,name) &&
      (wg_atomtype(db,name)==WG_URITYPE || wg_atomtype(db,name)==WG_INTTYPE)) {
    // a TPTP name is a word or an integer: the name keeps its digits
    namestr=wg_atomstr1(db,name);
    if (!(namestr[0])) namestr=NULL;    
  } else {
    namestr=NULL;
  }  
  if (role && wg_isatom(db,role) && wg_atomtype(db,role)==WG_URITYPE) {
    rolestr=wg_atomstr1(db,role);        
    if (!strcmp("conjecture",rolestr) || !strcmp("negated_conjecture",rolestr)) {       
      rolenr=PARSER_GOAL_ROLENR;          
    } else if (!strcmp("hypothesis",rolestr) || !strcmp("assumption",rolestr)) {     
      rolenr=PARSER_ASSUMPTION_ROLENR;  
    } else if (!strcmp("axiom",rolestr) && 
             //  (g->parse_is_included_file) &&
             namestr!=NULL &&
             !strncmp(namestr,IMPORTED_NAME_PREFIX,strlen(IMPORTED_NAME_PREFIX)) ) {        
      rolenr=PARSER_EXTAXIOM_ROLENR;   
    } else {
      rolenr=PARSER_AXIOM_ROLENR; 
    }  
  } else {
    rolenr=PARSER_AXIOM_ROLENR;
  }      
  history=wr_build_input_history(g,record,namestr,rolenr);
  if (!history) {
    //show_parse_warning(db,"failed to make history"); 
    //return NULL;          
  } 
  wr_set_history(g,record,history); 
#ifdef DEBUG
  printf("\n built a record:\n");
  wg_print_record(db_to_kb(db),record);
  printf("\n");
#endif
  return record;
} 
    


void* wr_parse_atom(glb* g,void* mpool,void* term, int isneg, int issimple, char** vardata) {
  void* db=g->db;
  void* termpart; 
  void* ret;
  void* subterm;
  int termnr=0;
  int deeptcount=0;
  int vartcount=0;
  void* tmpres=NULL;
  gint tmpres2;
  gint setres;
  void* record;   
  gint primitiveres;

  DPRINTF("\nwg_parse_atom starting with isneg %d atom\n",isneg);
#ifdef DEBUG  
  wg_mpool_print(db,term); 
  printf("\n");
#endif  
  // an arithmetic term in the place of a literal is no clause that can be meant:
  // father-of(john,pete) is father - of(john,pete) since + - * / are no part of a
  // name (a quoted name such as '+' has a prefix and is a plain predicate)
  if (wg_ispair(db,term)) {
    void* head=wg_first(db,term);
    char* hs;
    if (head && !wg_ispair(db,head) && wg_atomtype(db,head)!=WG_VARTYPE &&
        (hs=wg_atomstr1(db,head)) && !wg_atomstr2(db,head) &&
        (!strcmp(hs,"+") || !strcmp(hs,"-") || !strcmp(hs,"*") || !strcmp(hs,"/") ||
         !strcmp(hs,"$sum") || !strcmp(hs,"$difference") || !strcmp(hs,"$product") ||
         !strcmp(hs,"$quotient"))) {
      wr_show_parse_error(g,"an arithmetic term %s(...) stands in the place of a literal; a name with + - * / is written in quotes, as 'father-of'",hs);
      return NULL;
    }
  }
  // examine term
  
  termnr=0;
  deeptcount=0;
  vartcount=0;
  for(termpart=term;wg_ispair(db,termpart);termpart=wg_rest(db,termpart),termnr++) {
    subterm=wg_first(db,termpart);
    if (subterm!=NULL && wg_ispair(db,subterm)) deeptcount++;      
    else if (wg_atomtype(db,subterm)==WG_VARTYPE) vartcount++;
  }  
  // create data record
  record=wr_create_atom(g,termnr); 
  if (((gint)record)==0) {
    return NULL;
  }  
  // fill data record and do recursive calls for subterms
  for(termpart=term,termnr=0;wg_ispair(db,termpart);termpart=wg_rest(db,termpart),termnr++) {
    if (g->parse_errflag) return NULL;
    term=wg_first(db,termpart);
    
#ifdef DEBUG    
    printf("\nterm nr  %d:",termnr);    
    wg_mpool_print(db,term); 
    printf("\n");
#endif    
    if (!wg_ispair(db,term)) {      
      DPRINTF("term nr %d is primitive \n",termnr); 
      // convert some primitives to others    
      /*  
      if (!termnr && wg_atomstr1(db,term) && wg_atomstr1(db,term)[0]=='$') {
        if (!strcmp("$less",wg_atomstr1(db,term))) {
          term=wg_mkatom(db,mpool,WG_URITYPE,"<",NULL);
        }
      } 
      */    
      // conversion ends
      tmpres2=wr_parse_primitive(g,mpool,term,vardata,termnr);    
      if (!tmpres2 || tmpres2==WG_ILLEGAL) {
        //wg_delete_record(db,record); // might leak memory
        return NULL;
      }  
    } else {
      DPRINTF("term nr %d is nonprimitive \n",termnr);
      primitiveres=0;
      tmpres=wr_parse_term(g,mpool,term,vardata,&primitiveres);
      if (primitiveres) {
        tmpres2=primitiveres;
      } else if (tmpres==NULL) {
        // wg_delete_record(db,record); // might leak memory
        return NULL;
      } else {            
        tmpres2=wg_encode_record(db,tmpres);       
      }  
    }     
    if (!tmpres2 || tmpres2==WG_ILLEGAL) return NULL;        
    setres=wr_set_kb_atom_subterm(g,record,termnr,tmpres2);    
    if (setres!=0) {
      // wg_delete_record(db,record); // might leak memory
      return NULL; 
    }  
  }    
  ret=record;  
  if (ret==NULL) DPRINTF("\nwg_parse_atom returns NULL\n");
  return ret;
}



void* wr_parse_term(glb* g,void* mpool,void* term, char** vardata, gint* primitiveres) {
  void* db=g->db;
  void* termpart; 
  void* ret;
  void* subterm;
  int termnr=0;
  int deeptcount=0;
  int vartcount=0;
  void* tmpres=NULL;
  gint tmpres2;
  gint setres;
  void* record;
  gint myprimitiveres;

#ifdef DEBUG  
  DPRINTF("\nwg_parse_term starting with ");
  wg_mpool_print(db,term); 
  printf("\n");
#endif
  
  // convert list
  if (wg_ispair(db,term) && wg_isatom(db,wg_first(db,term)) && 
      !strcmp(wg_atomstr1(db,wg_first(db,term)),"$$lst")) {     
    tmpres=wr_parse_preprocess_list(g,mpool,term);
    if (tmpres==NULL) return NULL;                
    term=tmpres;
    if (!wg_ispair(db,term)) {
      *primitiveres=wr_parse_primitive(g,mpool,term,vardata,0);
      return NULL;
    }
  }    
  // examine term
  termnr=0;
  deeptcount=0;
  vartcount=0;  
  for(termpart=term;wg_ispair(db,termpart);termpart=wg_rest(db,termpart),termnr++) {
    subterm=wg_first(db,termpart);
    if (subterm!=NULL && wg_ispair(db,subterm)) deeptcount++;      
    else if (wg_atomtype(db,subterm)==WG_VARTYPE) vartcount++;
  }  
  // create data record
  record=wr_create_term(g,termnr);   
  if (((gint)record)==0) {
    return NULL;
  } 
  //DPRINTF("\nwg_parse_term termnr %d \n",termnr);

  // fill data record and do recursive calls for subterms
  
  for(termpart=term,termnr=0;wg_ispair(db,termpart);termpart=wg_rest(db,termpart),termnr++) {
    if (g->parse_errflag) return NULL;
    term=wg_first(db,termpart);
#ifdef DEBUG    
    //DPRINTF("\nterm nr  %d:",termnr);    
    //wg_mpool_print(db,term); 
    //printf("\n");
#endif    
    if (!wg_ispair(db,term)) {
      DPRINTF("term nr %d is primitive \n",termnr); 
      // convert some primitives to others
      if (!termnr && wg_atomstr1(db,term) && wg_atomstr1(db,term)[0]=='$') {
        if (!strcmp("$sum",wg_atomstr1(db,term))) {
          term=wg_mkatom(db,mpool,WG_URITYPE,"+",NULL);
        } else if (!strcmp("$difference",wg_atomstr1(db,term))) {
          term=wg_mkatom(db,mpool,WG_URITYPE,"-",NULL);        
        } else if (!strcmp("$product",wg_atomstr1(db,term))) {
          term=wg_mkatom(db,mpool,WG_URITYPE,"*",NULL);        
        } else if (!strcmp("$quotient",wg_atomstr1(db,term))) {
          term=wg_mkatom(db,mpool,WG_URITYPE,"/",NULL);
        }
      }     
      // conversion ends
      tmpres2=wr_parse_primitive(g,mpool,term,vardata,termnr);    
      if (tmpres2==WG_ILLEGAL) { 
        //wg_delete_record(db,record); // might leak memory !!
        return NULL;
      }           
    } else {     
      DPRINTF("term nr %d is nonprimitive \n",termnr);
      myprimitiveres=0;
      tmpres=wr_parse_term(g,mpool,term,vardata,&myprimitiveres);
      if (myprimitiveres) {
        tmpres2=myprimitiveres;
      } else if (tmpres==NULL) {
        // wg_delete_record(db,record); // might leak memory
        return NULL;
      } else {            
        tmpres2=wg_encode_record(db,tmpres);       
      } 
    }       
    if (tmpres2==WG_ILLEGAL) return NULL;
    //setres=wr_set_term_subterm(g,record,termnr,tmpres2);
    setres=wr_set_kb_term_subterm(g,record,termnr,tmpres2);
    if (setres!=0) {
      //wg_delete_record(db,record); // might leak memory !!
      return NULL; 
    }  
  }    
  ret=record; 
  //if (ret==NULL) printf("\nwg_parse_term returns NULL\n");
  return ret;  
}

void* wr_parse_preprocess_list(glb* g,void* mpool,void* term) {
  void* db=g->db;
  void* res=NULL;
  void *termpart, *fun;
  
  res=wg_mkatom(db,mpool,WG_URITYPE,"$nil",NULL);  
  termpart=wg_rest(db,term);
  if (!termpart) return res;
  termpart=wg_first(db,termpart);
  if (!termpart) return res;
  termpart=wg_inplace_reverselist(db,mpool,termpart);
  fun=wg_mkatom(db,mpool,WG_URITYPE,"$list",NULL);
  for(;wg_ispair(db,termpart);termpart=wg_rest(db,termpart)) {
    if (g->parse_errflag) return NULL;
    term=wg_first(db,termpart);
    res=wg_mklist3(db,mpool,fun,term,res);
  }
  return res;
}


gint wr_parse_primitive(glb* g,void* mpool,void* atomptr, char** vardata, int pos) {
  void *db=g->db;
  gint ret; 
  int type;
  char* str1;
  char* str2;
  long long intdata;
  double doubledata;
  int i; 

#ifdef DEBUG  
  printf("\nwg_parse_primitive starting with ");
  wg_mpool_print(db,atomptr); 
  printf("\n");  
  printf("\n type %d is anon %d\n",wg_atomtype(db,atomptr),wg_atomtype(db,atomptr)==WG_ANONCONSTTYPE);  
#endif  
    
  if (atomptr==NULL) {
    ret=wg_encode_null(db,NULL);
  } else {    
    type=wg_atomtype(db,atomptr);
    str1=wg_atomstr1(db,atomptr);
    //str2=wg_atomstr2(db,atomptr);
    str2=NULL;

    #ifdef DEBUG  
      DPRINTF("\nstr1 %s\n",str1);
      DPRINTF("\nstr2 %s\n",str2);
      DPRINTF("\ntype %d\n",type);
    #endif  

    switch (type) {
      case 0: ret=wg_encode_null(db,NULL); break; 
      case WG_NULLTYPE: ret=wg_encode_null(db,NULL); break;      
      case WG_INTTYPE:
        /* strtol/strtod, not atol/atof: only the former are defined to set
           errno on overflow (atol's behavior is simply undefined there), and
           errno must be cleared BEFORE the call, not merely tested after.
           The message names the offending number: it used to surface as the
           caller's bare "problem converting an atom to record", with no hint
           that a number was out of range (/opt/gk/Doc/MEMO_input_robustness.md
           M3). */
        errno=0;
        intdata = strtoll(str1,NULL,10);
        if(errno!=ERANGE && errno!=EINVAL &&
           (long long)(gint)intdata==intdata && wg_fits_int((gint)intdata)) {
          ret = wg_encode_int(db, (gint)intdata);
        } else {
          errno=0;
          wr_show_parse_error(g,"integer constant out of the representable range: %s",str1);
          ret=WG_ILLEGAL;
        }
        break;
      case WG_DOUBLETYPE:
        errno=0;
        doubledata = strtod(str1,NULL);
#ifdef USE_IMMEDIATE_FLOAT
        if(errno!=ERANGE && errno!=EINVAL && wg_fits_double(doubledata)) {
          ret = wg_encode_double(db, doubledata);
        } else {
          errno=0;
          wr_show_parse_error(g,"number out of the range of a 4-byte float: %s",str1);
          ret=WG_ILLEGAL;
        }
#else
        errno=0;
        wr_show_parse_error(g,"a 32-bit build has no real numbers: %s",str1);
        ret=WG_ILLEGAL;
#endif
        break; 
      case WG_STRTYPE: 
        ret=wg_encode_str(db,str1,str2); 
        break; 
      case WG_XMLLITERALTYPE: 
        ret=wg_encode_xmlliteral(db,str1,str2); 
        break; 
      case WG_URITYPE: 
        str2=wg_atomstr2(db,atomptr);
        if (!pos || !str1 || str2) {         
          ret=wg_encode_uri(db,str1,str2); 
        } else if ((g->parse_caps_as_var && isupper((unsigned char)(str1[0]))) ||
                   (g->parse_question_as_var && str1[0]=='?') ) {
          intdata=0;
          DPRINTF("starting WG_VARTYPE block\n");
          for(i=0;i<VARDATALEN;i++) {
            if (vardata[i]==NULL) {
              DPRINTF("no more vars to check\n");
              vardata[i]=str1;
              intdata=i;
              break;
            }  
            if (strcmp(vardata[i],str1)==0) {
              DPRINTF("found matching var\n");
              intdata=i;
              break;
            }            
          }  
          if (i>=VARDATALEN) {
            //show_parse_warning(db,"too many variables in a clause: ignoring the clause");        
            wr_show_parse_error(g,"too many variables in a clause");
            return WG_ILLEGAL;
            //errno=0;
            //ret=WG_ILLEGAL;
            //break;          
          }                   
          ret=wg_encode_var(db,intdata);
          DPRINTF("var %d encoded ok\n",intdata);
        } else {
          ret=wg_encode_uri(db,str1,NULL);
        }
        break; 
      //case WG_BLOBTYPE: 
      //  ret=wg_encode_blob(db,str1,str2); 
      //  break; 
      case WG_CHARTYPE: 
        ret=wg_encode_char(db,*str1); 
        break; 
      case WG_FIXPOINTTYPE:
        doubledata = atof(str1);
        if(errno!=ERANGE && errno!=EINVAL) {
          ret = wg_encode_fixpoint(db, doubledata);
        } else {
          errno=0;
          ret=WG_ILLEGAL;         
        }        
        break; 
      case WG_DATETYPE: 
        intdata=wg_strp_iso_date(db,str1);
        ret=wg_encode_date(db,intdata); 
        break; 
      case WG_TIMETYPE: 
        intdata=wg_strp_iso_time(db,str1); 
        ret=wg_encode_time(db,intdata);
        break; 
      case WG_ANONCONSTTYPE:         
        str2=wg_atomstr2(db,atomptr);
        //printf("\nanonconst pos %d str1 %s str2 %s\n",pos,str1,str2);
        if (!str2 && str1 && *str1=='#' && *(str1+1)==':') {
          ret=wg_encode_uri(db,str1+2,"#");
         
        } else if (!str2 && str1 && str1[0]=='\'' && str1[1] && strchr("+-*/<",str1[1]) &&
                   str1[2]=='\'' && !str1[3]) {
          // JSON "'+'": the quoted name '+' of a TPTP input, a plain symbol and no
          // arithmetic (the JSON printer writes a quoted '+', '-', '*', '/', '<' so)
          char one[2];
          one[0]=str1[1]; one[1]=0;
          ret=wg_encode_uri(db,one,"c");
        } else if (!pos) {
          if (str1 && *str1!='\0' && (*(str1+1)=='\0') &&
              ((*str1=='=') || (*str1=='-') || (*str1=='+') || (*str1=='*') || (*str1=='/')) ) {
            ret=wg_encode_anonconst(db,str1);
          } else {
            if (str1 && (isupper((unsigned char)(str1[0])) || wg_parser_should_quote(str1))) {              
              ret=wg_encode_uri(db,str1,"c");  
            } else {
              ret=wg_encode_uri(db,str1,NULL);
            }            
          }
        } else {
          if (str1 && (isupper((unsigned char)(str1[0])) || wg_parser_should_quote(str1))) {              
            ret=wg_encode_uri(db,str1,"c");  
          } else {
            ret=wg_encode_uri(db,str1,NULL);
          }
        }
        /*
                
        } else {
          ret=wg_encode_anonconst(db,str1);
        } 
        */       
        break; 
      case WG_VARTYPE:
        intdata=0;
        DPRINTF("starting WG_VARTYPE block\n");
        for(i=0;i<VARDATALEN;i++) {
          if (vardata[i]==NULL) {
            DPRINTF("no more vars to check\n");
            vardata[i]=str1;
            intdata=i;
            break;
          }  
          if (strcmp(vardata[i],str1)==0) {
            DPRINTF("found matching var\n");
            intdata=i;
            break;
          }            
        }  
        if (i>=VARDATALEN) {
          //show_parse_warning(db,"too many variables in a clause: ignoring the clause");        
          wr_show_parse_error(g,"too many variables in a clause");
          return WG_ILLEGAL;
          //errno=0;
          //ret=WG_ILLEGAL;
          //break;          
        }                   
        ret=wg_encode_var(db,intdata);
        DPRINTF("var %d encoded ok\n",intdata);       
        break; 
      default: 
        ret=wg_encode_null(db,NULL);
    }      
  } 
  return ret;
}

int wg_parser_should_quote(char* s) {
  char* p;
  char c;

  if (!s) return 0;
  if (*s=='0') return 1;
  /*
  if ((*s)!='\0' && *(s+1)==0) {
    c=*s;
    if (c=='=') return 0;
    if (c=='-') return 0;
    if (c=='+') return 0;
    if (c=='*') return 0;
    if (c=='/') return 0;
    //if (c=='>') return 0;
    if (c=='<') return 0;
  } 
  //if (*s=='=' && *(s+1)==0) return 0;
  */
  for(p=s; *p!=0; p++) {
    c=*p;
    if (c=='$' || c=='_') continue;
    if (c<48) return 1;
    if (c>57 && c<64) return 1;
    if (c>90 && c<97) return 1;
    if (c>122) return 1;
  }
  return 0;
}

/* -------------- parsing utilities ----------------------- */





/** Parse value from string, encode it for WhiteDB
 *  returns WG_ILLEGAL if value could not be parsed or
 *  encoded.
 *  Supports following data types:
 *  NULL - empty string
 *  variable - ?x where x is a numeric character
 *  int - plain integer
 *  double - floating point number in fixed decimal notation
 *  date - ISO8601 date
 *  time - ISO8601 time+fractions of second.
 *  uri - string starting with an URI prefix
 *  string - other strings
 *  Since leading whitespace generally makes type guesses fail,
 *  it invariably causes the data to be parsed as string.
 */
 
gint wr_parse_and_encode_otter_prim(glb* g, char *buf) {
  void* db=g->db;
  int intdata;
  double doubledata;
  gint encoded = WG_ILLEGAL, res;
  char c = buf[0];

  if(c == 0) {
    /* empty fields become NULL-s */
    encoded = 0;
  }
  else if(c == '?' && buf[1] >= '0' && buf[1] <= '9') {
    /* try a variable */
    intdata = atol(buf+1);
    if(errno!=ERANGE && errno!=EINVAL) {
      encoded = wg_encode_var(db, intdata);
    } else {
      errno = 0;
    }
  }
  else if(c >= '0' && c <= '9') {
    /* This could be one of int, double, date or time */
    if((res = wg_strp_iso_date(db, buf)) >= 0) {
      encoded = wg_encode_date(db, res);
    } else if((res = wg_strp_iso_time(db, buf)) >= 0) {
      encoded = wg_encode_time(db, res);
    } else {
      /* Examine the field contents to distinguish between float
       * and int, then convert using atol()/atof(). sscanf() tends to
       * be too optimistic about the conversion, especially under Win32.
       */
      char *ptr = buf, *decptr = NULL;
      int decsep = 0;
      while(*ptr) {
        if(*ptr == OTTER_DECIMAL_SEPARATOR) {
          decsep++;
          decptr = ptr;
        }
        else if(*ptr < '0' || *ptr > '9') {
          /* Non-numeric. Mark this as an invalid number
           * by abusing the decimal separator count.
           */
          decsep = 2;
          break;
        }
        ptr++;
      }

      if(decsep==1) {
        char tmp = *decptr;
        *decptr = '.'; /* ignore locale, force conversion by plain atof() */
        doubledata = atof(buf);
        if(errno!=ERANGE && errno!=EINVAL) {
          encoded = wg_encode_double(db, doubledata);
        } else {
          errno = 0; /* Under Win32, successful calls don't do this? */
        }
        *decptr = tmp; /* conversion might have failed, restore string */
      } else if(!decsep) {
        intdata = atol(buf);
        if(errno!=ERANGE && errno!=EINVAL) {
          encoded = wg_encode_int(db, intdata);
        } else {
          errno = 0;
        }
      }
    }
  }
  else {
    /* Check for uri scheme */
    encoded = wr_parse_and_encode_otter_uri(g, buf);
  }
  
  if(encoded == WG_ILLEGAL) {
    /* All else failed. Try regular string. */
    encoded = wg_encode_str(db, buf, NULL);
  }
  return encoded;
}



/** Try parsing an URI from a string.
 *  Returns encoded WG_URITYPE field when successful
 *  Returns WG_ILLEGAL on error
 *
 *  XXX: this is a very naive implementation. Something more robust
 *  is needed.
 */
gint wr_parse_and_encode_otter_uri(glb* g, char *buf) {
  void* db=g->db;
  gint encoded = WG_ILLEGAL;
  struct uri_scheme_info *next = uri_scheme_table_otter;
  int tmplen;

  /* Try matching to a known scheme */
  while(next->prefix) {
    if(!strncmp(buf, next->prefix, next->length)) {
      /* We have a matching URI scheme.
       * XXX: check this code for correct handling of prefix. */
      int urilen = strlen(buf);
      tmplen=urilen + 1;
      char *prefix = wr_malloc(g,tmplen);
      char *dataptr;

      if(!prefix) break;
      //strncpy(prefix, buf, tmplen);
      prefix[tmplen-1]=(char)0;
      strcpy(prefix, buf);

      dataptr = prefix + urilen;
      while(--dataptr >= prefix) {
        switch(*dataptr) {
          case ':':
          case '/':
          case '#':
            *(dataptr+1) = '\0';
            goto prefix_marked;
          default:
            break;
        }
      }
prefix_marked:
      printf("for wg_encode_uri |%s|%s|\n",buf+((gint)dataptr-(gint)prefix+1),prefix);
      encoded = wg_encode_uri(db, buf+((gint)dataptr-(gint)prefix+1), prefix);
      wr_free(g,prefix);
      break;
    }
    next++;
  }
  return encoded;
}

/* ----------- db clones of object creation funs ---------- */



/* ------------ errors ---------------- */

/*
static int show_parse_error(void* db, char* msg) {
#ifdef ERRPRINT  
  printf("{\"error\": \"%s\"}\n",msg);
#endif     
  return -1;  
}
*/

int wr_show_parse_error(glb* g, char* format, ...) {
  //void* db=g->db;
  int tmp1,tmp2;
  va_list args;
  va_start (args, format);
  /*
  printf("*** Parser error: ");
  vprintf (format, args);  
  va_end (args);
  printf("\n");
  */  

  if (g->parse_errflag) return -1;
  (g->parse_errflag)=1;  
  if (g->parse_errmsg) return -1;
  (g->parse_errmsg)=malloc(1000);
  if (!(g->parse_errmsg)) return -1;
  if (1) { //(g->print_json) {
    /* the message as an escaped json string */
    char plain[800];
    vsnprintf(plain,sizeof(plain),format,args);
    tmp1=snprintf((g->parse_errmsg),50,"{\"error\": \"parser error: ");
    tmp2=wg_json_escape((g->parse_errmsg)+tmp1,1000-tmp1-3,plain);
    snprintf((g->parse_errmsg)+tmp1+tmp2,3,"\"}");
  } else {
    tmp1=snprintf((g->parse_errmsg),50,"parser error: ");
    tmp2=vsnprintf((g->parse_errmsg)+tmp1,800,format,args);
    snprintf((g->parse_errmsg)+tmp1+tmp2,50,"\n");
  }  

  /*
  printf("{\"error\": \"parser error: ");
  vprintf (format, args);
  va_end (args);
  printf("\"}\n");
  */
  //exit(1);
  return -1;  
}

/*
static int show_parse_error(void* db, char* format, ...) {
  va_list args;
  va_start (args, format);  
  printf("{\"error\": \"parser error: ");
  vprintf (format, args);
  va_end (args);
  printf("\"}\n");
  //exit(1);
  return -1;  
}
*/

/*
static int show_parse_warning(void* db, char* format, ...) {
  va_list args;
  va_start (args, format);
  //printf("*** Parser warning: ");
  printf("{\"error\": \"parser error: ");
  vprintf (format, args);
  va_end (args);
  printf("\"}\n");
  return -1;
}
*/

void db_err_printf2(char* s1, char* s2) {
#ifdef ERRPRINT  
  printf("{\"error\": \""); wg_print_json_escaped(s1); printf(" ");
  wg_print_json_escaped(s2); printf("\"}\n");
#endif  
}