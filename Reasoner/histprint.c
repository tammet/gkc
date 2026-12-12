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
 
 /** @file histprint.c
 *  The printing of a proof into a string buffer: the derivation steps, the input
 *  formulas and the definitions they use (TPTP and JSON forms). Split from history.c.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
/*
#include <sys/types.h>
#include <signal.h>
#include <unistd.h>
*/
#ifndef _WIN32
#include <unistd.h>
#include <sys/time.h>
#endif
#include "rincludes.h"
#include "../Parser/dbparse.h"
#include "makeguide.h"


/* a print into the proof buffer with the room for the whole text reserved
   first (the text can hold a formula name of any length); a negative position
   (an earlier failure) is passed on unchanged; -1 when no room can be had */
static int wr_hprintf(glb* g, char** buf, int* blen, int bpos, const char* fmt, ...) {
  va_list ap; int n;
  if (bpos<0) return bpos;
  va_start(ap,fmt); n=vsnprintf(NULL,0,fmt,ap); va_end(ap);
  if (n<0) return -1;
  if (!wr_str_guarantee_space(g,buf,blen,bpos+n+1)) return -1;
  va_start(ap,fmt); vsnprintf((*buf)+bpos,(*blen)-bpos,fmt,ap); va_end(ap);
  return bpos+n;
}


/* A TPTP name as it prints: an integer name as its digits with its sign,
   if any (one digit, or no leading 0), any other name in single quotes. In a name the parser has turned \' into ', and keeps \\ as
   two characters, so only ' gets a backslash; a single \ (a name from JSON
   input) gets a second one. In a path (esc_backslash 1) both ' and \ get
   one. A control character (a tab, a newline) has no TPTP form and prints as
   a space. The result is the name followed by suffix (for
   example _$neg), in one of eight buffers that the next calls reuse. */
char* wr_tptp_quote(const char* name, const char* suffix, int esc_backslash) {
  static char* ring[8]; static size_t cap[8]; static int k=0;
  const char* parts[2]; size_t need; int i, p, digits=1;
  char* out;
  if (!name) name="";
  if (!suffix) suffix="";
  if (!esc_backslash && !suffix[0] && name[0]) { // a path always has quotes
    const char* d=name+((name[0]=='-' || name[0]=='+') ? 1 : 0); // a signed integer: -3, +4
    if (!d[0]) digits=0;
    for(i=0;d[i];i++) if (d[i]<'0' || d[i]>'9') { digits=0; break; }
    if (d[0]=='0' && d[1]) digits=0; // 007 is no TPTP integer: it gets quotes
    if (digits) return (char*)name;
  }
  k=(k+1)&7;
  need=2*(strlen(name)+strlen(suffix))+3;
  if (cap[k]<need) {
    char* nb=sys_realloc(ring[k],need);
    if (!nb) return (char*)"'?'";
    ring[k]=nb; cap[k]=need;
  }
  out=ring[k]; p=0; parts[0]=name; parts[1]=suffix;
  out[p++]='\'';
  for(i=0;i<2;i++) {
    const char* c;
    for(c=parts[i];*c;c++) {
      if ((unsigned char)*c<32 || *c==127) { // no TPTP form: a space
        out[p++]=' ';
        continue;
      }
      if (*c=='\\' && !esc_backslash) {
        // \\ from the TPTP parser stays as it is; a single backslash (a name
        // from JSON input) gets a second one
        out[p++]='\\'; out[p++]='\\';
        if (c[1]=='\\') c++;
        continue;
      }
      if (*c=='\'' || (esc_backslash && *c=='\\')) out[p++]='\\';
      out[p++]=*c;
    }
  }
  out[p++]='\''; out[p]=0;
  return out;
}
#define TQ(name) wr_tptp_quote((name),NULL,0)
#define TQS(name,suffix) wr_tptp_quote((name),(suffix),0)

 
#define INPUTS_INITIAL_SIZE 1000

int wr_strprint_flat_history(glb* g, void* mpool, char** buf, int* blen, int bpos,
                             int maxclnr, void **assoc) {
  void* db=g->db;  
  void *flat, *part, *tmp;
  gint cl, history; 
  char namebuf[20];
  int num;
  char** inputs;
  char** skinputs;
  int inputcount, skinputcount;
  
  //printf("\nwr_strprint_flat_history starts\n");
  namebuf[0]=0;
  if (g->print_json) {
    bpos=wr_hprintf(g,buf,blen,bpos,"\"proof\":\n[");
  }
  // get and show inputs
  skinputcount=0;
  skinputs=NULL;
  if (g->print_fof_conversion_proof) {
    inputs=wr_collect_inputs(g,assoc,&inputcount);  
    skinputs=wr_malloc(g,INPUTS_INITIAL_SIZE*sizeof(char*));
    skinputcount=0;
    bpos=wr_strprint_inputs(g,inputcount,inputs,&skinputcount,skinputs,buf,blen,bpos,assoc);   
    if (inputs) wr_free(g,inputs);
  }
  /*
  int i;
  for(i=0;i<skinputcount;i++) {
    printf("\ni %d str %s\n",i,skinputs[i]);
  }
  */

  // print all proof steps before last
  flat=*assoc; 
  if (flat) {
    for(part=flat; wg_ispair(db,part); part=wg_rest(db,part)) {
      tmp=wg_first(db,part);   
      cl=(gint)(wg_first(db,tmp));
      history=wr_get_history(g,rotp(g,cl));     
      // normal part
      num=(int)(gint)(wg_nth(db,tmp,2));
      snprintf(namebuf,19,"%d",num);
      bpos=wr_strprint_one_history(g,mpool,buf,blen,bpos,history,rotp(g,cl),namebuf,maxclnr,assoc,
                                   skinputcount,skinputs);
      if (g->print_json) { //&& wg_ispair(db,wg_rest(db,part))) {
        bpos=wr_hprintf(g,buf,blen,bpos,",");
      }
      if (bpos<0) return bpos;
    }
  }
  //if (g->print_json) {
  //    bpos=wr_hprintf(g,buf,blen,bpos,"\n]");
  //}
  return bpos;
}

char** wr_collect_inputs(glb* g,void **assoc, int* inputcountptr) {
  void* db=g->db;  
  void *flat, *part, *tmp;
  gint cl, history; 
  gint iname;
  char* inamestr;
  gptr historyptr;
  char** inputs;
  int j;
  int found;
  int inputcount= *inputcountptr;

  inputs=wr_malloc(g,INPUTS_INITIAL_SIZE*sizeof(char*));
  inputcount=0;
  flat=*assoc; 
  if (flat) {
    for(part=flat; wg_ispair(db,part); part=wg_rest(db,part)) {
      tmp=wg_first(db,part);   
      cl=(gint)(wg_first(db,tmp));
      history=wr_get_history(g,rotp(g,cl));
      historyptr=otp(db,history);
      // handle inputs
      if (wg_get_record_len(db,historyptr)==HISTORY_PREFIX_LEN) {        
        iname = wr_get_history_record_field(db,historyptr,HISTORY_NAME_POS);
        if (iname && wg_get_encoded_type(db,iname)==WG_STRTYPE) {
          inamestr=wg_decode_str(db,iname);
          //printf("\ninput %s\n",inamestr);
          // check if present already
          found=0;
          for(j=0;j<inputcount;j++) {
            if (inputs && !strcmp(inputs[j],inamestr)) {
              found=1;
              break;
            }
          }
          if (!found && inputs && inputcount<INPUTS_INITIAL_SIZE) {
            inputs[inputcount++]=inamestr;  
          }  
        }
      } 
    }     
  }
  /*
  void* child_db=db;
  void* frm;
  gint cell;
  int n=0;
  gcell *cellptr;
  cell=(dbmemsegh(child_db)->infrmlist); 
  printf("\n**** FULL LIST OF INPUTS ********* n %d\n",n);
  while(cell) {
      printf("input n %d\n",n);
      cellptr=(gcell *) offsettoptr(child_db, cell);
      //rec=offsettoptr(child_db,cellptr->car); 
      frm=(void*)((gcell *)cellptr->car);
      //wr_printf("\nn %d %s \n",n,wg_decode_unistr(child_db,uri,WG_URITYPE));      
      wg_mpool_print(child_db,frm);
      printf("\n");
      cell=cellptr->cdr;         
      n++;
  }
  exit(0);
  */

  *inputcountptr=inputcount;
  return inputs;
}

/* ===== the definitions in a TPTP proof =====

   A definition $dfK (of the distribution or of cnf_naming) is stored by the
   clausification as the entry <formula name>_$dfK of the input formulas: the
   closed equivalence of its atom and its part. A proof prints the
   definitions it uses as their own formulas (role definition, source
   introduced(definition,[new_symbols(definition,['$dfK'])])); an input clause
   and a stored step <formula name>_$sk cite the definitions whose predicates
   they contain. Used: the definitions of the predicates of the input
   clauses of the proof and of the printed steps, and the ones that these
   definitions mention. */

#define DF_MAXUSED 10000
static char* df_used[DF_MAXUSED];
static char df_printed[DF_MAXUSED]; // 1: the definition df_used[k] is printed
static int df_nused=0;

/* the entry of the input formulas with this name, NULL when none */
static void* df_entry(void* child_db, char* name) {
  gint cell; gcell* cellptr; void* frm; char* s;
  for(cell=(dbmemsegh(child_db)->infrmlist); cell; cell=cellptr->cdr) {
    cellptr=(gcell *) offsettoptr(child_db, cell);
    frm=(void*)((gcell *)cellptr->car);
    if (!frm) continue;
    s=wg_atomstr1(child_db,wg_nth(child_db,frm,1));
    if (s && !strcmp(s,name)) return frm;
  }
  return NULL;
}

/* the names $dfK in a stored formula (atoms of the parser's lists) */
/* a formula of a stored skolemized step (<name>_$sk) has its universal
   variables free; a fof line must be closed, so the formula prints as
   ! [X1,...] : (formula) over its free variables: the variable names of the
   printed text that no quantifier list of the text binds (names in quotes are
   skipped). The skolemizer leaves no quantifier in a stored formula (each
   universal variable gets a new number from one counter, each existential a
   Skolem term), so a name bound by an inner list does not also occur free.
   Returns the new position, or <0. */
static int wr_print_frm_tptp_closed(glb* g, void* db, void* frm, char** buf, int* blen, int bpos) {
  int p0=bpos, tpos, i, j, nv=0, nb=0, k, start, plen=0, nfree=0, maxn, sumlen=0;
  char *tb, *pre, **vs, **bs;
  int *vl, *bl;
  // print as before into the buffer of the proof, then put the prefix in front
  if (bpos<0) return bpos;
  bpos=wg_print_frm_tptp(db,frm,buf,blen,bpos);
  if (bpos<0) return bpos;
  tpos=bpos-p0;
  tb=(char*)sys_malloc(tpos+1);
  if (!tb) return -1;
  memcpy(tb,(*buf)+p0,tpos); tb[tpos]=0;
  // a name has at least one character and a separator after it: at most
  // tpos/2+1 names, the arrays have room for all
  maxn=tpos/2+2;
  vs=(char**)sys_malloc(sizeof(char*)*maxn); bs=(char**)sys_malloc(sizeof(char*)*maxn);
  vl=(int*)sys_malloc(sizeof(int)*maxn); bl=(int*)sys_malloc(sizeof(int)*maxn);
  if (!vs || !bs || !vl || !bl) {
    if (vs) sys_free(vs);
    if (bs) sys_free(bs);
    if (vl) sys_free(vl);
    if (bl) sys_free(bl);
    sys_free(tb); return -1;
  }
  for(i=0;i<tpos;) {
    char c=tb[i];
    if (c=='\'' || c=='"') { char q=c; i++; while (i<tpos && tb[i]!=q) { if (tb[i]=='\\') i++; i++; } i++; continue; }
    if ((c=='!' || c=='?') && i+1<tpos) {
      // a quantifier list: ! [A,B] :
      j=i+1; while (j<tpos && tb[j]==' ') j++;
      if (j<tpos && tb[j]=='[') {
        j++;
        while (j<tpos && tb[j]!=']') {
          while (j<tpos && (tb[j]==' ' || tb[j]==',')) j++;
          start=j; while (j<tpos && (isalnum((unsigned char)tb[j]) || tb[j]=='_')) j++;
          if (j>start && nb<maxn) { bs[nb]=tb+start; bl[nb]=j-start; nb++; }
          if (j==start) j++;
        }
        i=j+1; continue;
      }
    }
    if (isupper((unsigned char)c) && (i==0 || !(isalnum((unsigned char)tb[i-1]) || tb[i-1]=='_' || tb[i-1]=='$'))) {
      start=i; while (i<tpos && (isalnum((unsigned char)tb[i]) || tb[i]=='_')) i++;
      for(k=0;k<nv;k++) if (vl[k]==i-start && !strncmp(vs[k],tb+start,i-start)) break;
      if (k==nv && nv<maxn) { vs[nv]=tb+start; vl[nv]=i-start; nv++; sumlen+=i-start; }
      continue;
    }
    i++;
  }
  pre=(char*)sys_malloc(20+sumlen+nv);
  if (!pre) { sys_free(tb); sys_free(vs); sys_free(bs); sys_free(vl); sys_free(bl); return -1; }
  pre[0]=0;
  for(k=0;k<nv;k++) {
    int bound=0;
    for(j=0;j<nb;j++) if (bl[j]==vl[k] && !strncmp(bs[j],vs[k],vl[k])) bound=1;
    if (bound) continue;
    plen+=sprintf(pre+plen,"%s%.*s",(nfree ? "," : "! ["),vl[k],vs[k]);
    nfree++;
  }
  if (nfree) {
    plen+=sprintf(pre+plen,"] : (");
    if (!wr_str_guarantee_space(g,buf,blen,bpos+plen+10)) { sys_free(tb); sys_free(pre); sys_free(vs); sys_free(bs); sys_free(vl); sys_free(bl); return -1; }
    memmove((*buf)+p0+plen,(*buf)+p0,tpos);
    memcpy((*buf)+p0,pre,plen);
    bpos+=plen;
    bpos=wr_hprintf(g,buf,blen,bpos,")");
  }
  sys_free(tb); sys_free(pre); sys_free(vs); sys_free(bs); sys_free(vl); sys_free(bl);
  return bpos;
}

static int df_names_frm(void* db, void* frm, char** out, int n, int max) {
  void* part; char* s;
  if (!frm) return n;
  if (wg_isatom(db,frm)) {
    if (wg_atomtype(db,frm)==WG_URITYPE && (s=wg_atomstr1(db,frm)) && !strncmp(s,"$df",3)) {
      int k; for(k=0;k<n;k++) if (!strcmp(out[k],s)) return n;
      if (n<max) out[n++]=s;
    }
    return n;
  }
  for(part=frm; part && wg_ispair(db,part); part=wg_rest(db,part)) n=df_names_frm(db,wg_first(db,part),out,n,max);
  return n;
}

/* the names $dfK of the predicates of a clause (also as a propositional $pr($dfK)) */
static int df_names_clause(glb* g, gptr cl, char** out, int n, int max) {
  void* db=g->db; int i, len, k; gint atom, fun; gptr tp; char* s;
  len=(wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1);
  for(i=0;i<len;i++) {
    atom=(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,i) : encode_record(db,cl));
    if (!isdatarec(atom)) continue;
    tp=decode_record(db,atom);
    fun=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
    if (wg_get_encoded_type(db,fun)!=WG_URITYPE) continue;
    s=wg_decode_uri(db,fun);
    if (s && !strcmp(s,"$pr") && get_record_len(tp)>(g->unify_funpos)+1) {
      fun=tp[RECORD_HEADER_GINTS+(g->unify_funpos)+1];
      if (wg_get_encoded_type(db,fun)!=WG_URITYPE) continue;
      s=wg_decode_uri(db,fun);
    }
    if (!s || strncmp(s,"$df",3)) continue;
    for(k=0;k<n;k++) if (!strcmp(out[k],s)) break;
    if (k==n && n<max) out[n++]=s;
  }
  return n;
}

/* the entry of the definition dname ($dfK) and its name: <prefix>_<dname> when the
   formula prefix introduced it; otherwise the entry <other formula>_<dname> of the
   formula that introduced it first. A definition of cnf_naming is shared by equal
   parts of several formulas and stored once, under the first of them; the number K
   is unique, so the suffix _<dname> names one entry. NULL when there is none. */
static char* df_entry_name(void* child_db, char* prefix, char* dname, void** entry) {
  char buf[1000]; gint cell; gcell* cellptr; void* frm; char* s;
  size_t dl=strlen(dname), sl;
  snprintf(buf,999,"%s_%s",prefix,dname);
  frm=df_entry(child_db,buf);
  if (frm && (s=wg_atomstr1(child_db,wg_nth(child_db,frm,1)))) { if (entry) *entry=frm; return s; }
  for(cell=(dbmemsegh(child_db)->infrmlist); cell; cell=cellptr->cdr) {
    cellptr=(gcell *) offsettoptr(child_db, cell);
    frm=(void*)((gcell *)cellptr->car);
    if (!frm) continue;
    s=wg_atomstr1(child_db,wg_nth(child_db,frm,1));
    if (!s || (sl=strlen(s))<=dl+1) continue;
    if (s[sl-dl-1]=='_' && !strcmp(s+sl-dl,dname)) { if (entry) *entry=frm; return s; }
  }
  return NULL;
}

/* adds the definition entries of the names (df_entry_name) to the used list */
static void df_use(void* child_db, char* prefix, char** names, int n) {
  int i, k; char* s;
  for(i=0;i<n;i++) {
    s=df_entry_name(child_db,prefix,names[i],NULL);
    if (!s) continue;
    for(k=0;k<df_nused;k++) if (!strcmp(df_used[k],s)) break;
    if (k<df_nused || df_nused>=DF_MAXUSED) continue;
    df_printed[df_nused]=0;
    df_used[df_nused++]=s;
  }
}

/* marks the used definition name as printed; 1 when it was printed before */
static int df_mark_printed(char* name) {
  int k, was;
  for(k=0;k<df_nused;k++) if (!strcmp(df_used[k],name)) { was=df_printed[k]; df_printed[k]=1; return was; }
  return 0;
}

static int df_is_used(char* name) {
  int k; for(k=0;k<df_nused;k++) if (!strcmp(df_used[k],name)) return 1;
  return 0;
}

/* the used definitions of a proof: the input clauses of the proof, the steps
   name_$sk of its inputs, and the definitions mentioned by used definitions */
static void df_collect_used(glb* g, void* child_db, void** assoc, int inputcount, char** inputs) {
  void *flat, *tmp, *e; gint cl, history, iname; gptr historyptr;
  char *names[200], buf[1000], *iname_s; int n, i, k;
  df_nused=0;
  for(flat=*assoc; flat && wg_ispair(child_db,flat); flat=wg_rest(child_db,flat)) {
    tmp=wg_first(child_db,flat);
    cl=(gint)(wg_first(child_db,tmp));
    history=wr_get_history(g,rotp(g,cl));
    historyptr=otp(child_db,history);
    if (wg_get_record_len(child_db,historyptr)!=HISTORY_PREFIX_LEN) continue;
    iname=wr_get_history_record_field(child_db,historyptr,HISTORY_NAME_POS);
    if (!iname || wg_get_encoded_type(child_db,iname)!=WG_STRTYPE) continue;
    iname_s=wg_decode_str(child_db,iname);
    n=df_names_clause(g,rotp(g,cl),names,0,200);
    df_use(child_db,iname_s,names,n);
  }
  for(i=0;i<inputcount;i++) {
    snprintf(buf,999,"%s_$sk",inputs[i]);
    e=df_entry(child_db,buf);
    if (e) { n=df_names_frm(child_db,wg_nth(child_db,e,3),names,0,200); df_use(child_db,inputs[i],names,n); }
  }
  for(k=0;k<df_nused;k++) {
    // a nested definition: the prefix is the name before the last _$df
    char *u=df_used[k], *pos=strstr(u,"_$df"), *q;
    while(pos && (q=strstr(pos+1,"_$df"))) pos=q;
    e=df_entry(child_db,u);
    if (!e || !pos || pos-u>=900) continue;
    snprintf(buf,999,"%.*s",(int)(pos-u),u);
    n=df_names_frm(child_db,wg_nth(child_db,e,3),names,0,200);
    df_use(child_db,buf,names,n);
  }
}

/* the citations ,'<formula>_$dfK' of the used definitions among names, and of
   the definitions that these mention (a nested definition is needed to
   derive the step too), each under the name of its entry (df_entry_name: a
   shared definition has the name of the formula that introduced it) */
static int df_print_cites(glb* g, char* prefix, char** names, int n, char** buf, int* blen, int bpos) {
  int i;
  char* s;
  void* child_db=g->db;
  for(i=0;i<n;i++) {
    // the closure: the names in the definitions of the names
    void* e=NULL;
    if (df_entry_name(child_db,prefix,names[i],&e) && e) n=df_names_frm(child_db,wg_nth(child_db,e,3),names,n,200);
  }
  for(i=0;i<n;i++) {
    s=df_entry_name(child_db,prefix,names[i],NULL);
    if (!s || !df_is_used(s)) continue;
    if (!wr_str_guarantee_space(g,buf,blen,bpos+strlen(s)+10)) return -1;
    bpos=wr_hprintf(g,buf,blen,bpos,",%s",TQ(s));
  }
  return bpos;
}

/* prints a definition entry frm with the name atomstr (as in wr_strprint_inputs) */
static int df_print_definition(glb* g, void* child_db, void* frm, char* atomstr, char** buf, int* blen, int bpos) {
  char* dn=strstr(atomstr,"_$df"), *q;
  while(dn && (q=strstr(dn+1,"_$df"))) dn=q;
  if (g->print_proof_tptp) {
    if (!wr_str_guarantee_space(g,buf,blen,bpos+2*strlen(atomstr)+200)) return -1;
    bpos=wr_hprintf(g,buf,blen,bpos,"\nfof(%s, definition, ",TQ(atomstr));
    if (bpos<0) return bpos;
    bpos=wg_print_frm_tptp(child_db,wg_nth(child_db,frm,3),buf,blen,bpos);
    if (bpos<0) return bpos;
    bpos=wr_hprintf(g,buf,blen,bpos,",\n  introduced(definition,[new_symbols(definition,[%s])])).",
                   TQ(dn ? dn+1 : atomstr));
  } else {
    bpos=wr_hprintf(g,buf,blen,bpos,"\n %s: [definition] ",atomstr);
    if (bpos<0) return bpos;
    bpos=wg_print_frm_tptp(child_db,wg_nth(child_db,frm,3),buf,blen,bpos);
  }
  return bpos;
}

/* the source of an input formula or clause of the name name (NULL: no name) in a TPTP proof,
   as E and Vampire print it: ,\n  file('<file>','<name in the file>'). A formula
   of an included file has the name IMPORTED_NAME_PREFIX<name> and the file that
   the parser recorded for it; a formula of the problem has the problem file. */

static int wr_print_file_source(glb* g, char* name, char** buf, int* blen, int bpos) {
  char *file=NULL, *plain=name;
  int plen=strlen(IMPORTED_NAME_PREFIX);
  if (name && !strncmp(name,IMPORTED_NAME_PREFIX,plen)) {
    file=wr_included_name_file(name);
    plain=name+plen;
  }
  char first[1000]; // the input list in Main/gkc.c stops at 900 bytes
  // a formula of an input file; with -usekb (the list starts with "kb ") a
  // formula may come from the shared knowledge base: the list as before
  if (!file && plain==name && !(g->filename && !strncmp(g->filename,"kb ",3)))
    file=wr_input_name_file(name);
  if (!file && g->filename) {
    // no file noted by the parser (a shared knowledge base read by another process):
    // g->filename lists the input files, each followed by a space: take the first
    int i;
    for(i=0;g->filename[i] && g->filename[i]!=' ' && i<999;i++) first[i]=g->filename[i];
    first[i]=0;
    file=first;
  }
  if (!file || !file[0]) file="unknown";
  if (!wr_str_guarantee_space(g,buf,blen,bpos+2*strlen(file)+(plain ? 2*strlen(plain) : 0)+40)) return -1;
  bpos=wr_hprintf(g,buf,blen,bpos,",\n  file(%s",wr_tptp_quote(file,NULL,1));
  if (bpos<0) return bpos;
  if (plain) { // no name (an input clause of the simple or JSON syntax): file(<file>)
    bpos=wr_hprintf(g,buf,blen,bpos,",%s",TQ(plain));
    if (bpos<0) return bpos;
  }
  bpos=wr_hprintf(g,buf,blen,bpos,")");
  return bpos;
}

/* the TPTP role of an input clause from the role number of its history */

static char* wr_tptp_input_role(glb* g, gint history) {
  gint decprior=wr_decode_priority(g,wr_get_history_record_field(g->db,otp(g->db,history),HISTORY_PRIORITY_POS));
  if (decprior==WR_HISTORY_GOAL_ROLENR) return "negated_conjecture";
  if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) return "hypothesis";
  return "axiom";
}

int wr_strprint_inputs(glb* g, int inputcount, char** inputs, 
      int* skinputcount, char** skinputs,
      char** buf, int* blen, int bpos, void** assoc) {
  void* db=g->db;  
  int i;
  gint cell;
  gcell *cellptr;
  void* frm;
  void* child_db=db;
  int n;
  void* tmpptr;
  char* atomstr;
  int slen;
  char* inputstr;
  int inpslen;
  int minlen;

  df_collect_used(g,child_db,assoc,inputcount,inputs); // the definitions the proof uses
  // print inputs
  for(i=0;i<inputcount;i++) {
    //printf("\ninput i %d: %s",i,inputs[i]);      
    /* The input and any definitions come before the Skolem step in
       the certificate (a TPTP proof lists the parents first). Input storage
       itself is a reverse list. */
    int passes=(WR_AVATAR(g) || (g->print_proof_tptp)) ? 2 : 1;
    char* inrole=NULL; // the role of the input formula (pass 0)
    void* infrm=NULL;  // the input formula (pass 0)
    for(int pass=0;pass<passes;pass++) {
    cell=(dbmemsegh(child_db)->infrmlist); 
    n=0;
    while(cell) {
      //printf("\ninfrmlist n %d\n",n);
      cellptr=(gcell *) offsettoptr(child_db, cell);     
      frm=(void*)((gcell *)cellptr->car);
      //wr_printf("\nn %d %s \n",n,wg_decode_unistr(child_db,uri,WG_URITYPE));
      if (frm) {        
        inputstr=inputs[i];
        inpslen=strlen(inputstr);
        atomstr=wg_atomstr1(child_db,wg_nth(child_db,frm,1));  
        if (!pass && !strcmp(inputstr,atomstr)) {
          // exact str match, original input           
          //wg_mpool_print(child_db,frm);
          //printf("\n");
          tmpptr=wg_nth(child_db,frm,2);
          if (tmpptr) {
            if (g->print_proof_tptp) {              
              if (tmpptr && wg_isatom(child_db,tmpptr) && wg_atomstr1(child_db,tmpptr)) {
                //bpos=wr_hprintf(g,buf,blen,bpos,"\nfof('%s', axiom, ",inputstr);
                //bpos=wr_hprintf(g,buf,blen,bpos," [%s] ",wg_atomstr1(child_db,tmpptr)); 

                inrole=wg_atomstr1(child_db,tmpptr);
                infrm=frm;
                bpos=wr_hprintf(g,buf,blen,bpos,"\nfof(%s, %s, ",
                  TQ(inputstr),wg_atomstr1(child_db,tmpptr));
              } else {
                bpos=wr_hprintf(g,buf,blen,bpos," [%s] ","input");
              } 
              //bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', axiom, ",inputstr);  
              if (bpos<0) return bpos;
              bpos=wg_print_frm_tptp(child_db,wg_nth(child_db,frm,3),buf,blen,bpos);
              if (bpos<0) return bpos;
              bpos=wr_print_file_source(g,inputstr,buf,blen,bpos);
              if (bpos<0) return bpos;
              bpos=wr_hprintf(g,buf,blen,bpos,"). ");
            } else {
              bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:",inputstr);    
              if (bpos<0) return bpos;
              if (tmpptr && wg_isatom(child_db,tmpptr) && wg_atomstr1(child_db,tmpptr)) {
                bpos=wr_hprintf(g,buf,blen,bpos," [%s] ",wg_atomstr1(child_db,tmpptr)); 
              } else {
                bpos=wr_hprintf(g,buf,blen,bpos," [%s] ","input");
              }   
              if (bpos<0) return bpos;
              bpos=wg_print_frm_tptp(child_db,wg_nth(child_db,frm,3),buf,blen,bpos);
            }            
          }
          n++;
        } else if (!pass && !strncmp(atomstr,inputstr,inpslen) && !strncmp(atomstr+inpslen,"_$df",4)) {
          // a definition, stored as an equivalence: printed when the proof uses it
          if (!df_is_used(atomstr) || df_mark_printed(atomstr)) {
            // not used by this proof, or printed already
          } else {
            bpos=df_print_definition(g,child_db,frm,atomstr,buf,blen,bpos);
            if (bpos<0) return bpos;
          }
          // not counted: the loop ends after the input and its skolem step (n>1),
          // and the definitions come between them in the list
        } else if (passes==1 || pass) {
          slen=strlen(atomstr);
          //printf("\n** sk compare atomstr %s ",atomstr,)
          minlen=inpslen;
          if (slen<minlen) minlen=slen;
          if (slen==inpslen+SKOLEM_CLNAME_SUFFIX_LEN && 
              !strncmp(atomstr,inputstr,inpslen) &&
              !strncmp(atomstr+(slen-SKOLEM_CLNAME_SUFFIX_LEN),
                SKOLEM_CLNAME_SUFFIX,900)) {
            
            // inexact str match, skolem step case
            tmpptr=wg_nth(child_db,frm,2);
            if (tmpptr) {
              // first register sk input existence
              if ((*skinputcount)<INPUTS_INITIAL_SIZE) {
                skinputs[*skinputcount]=atomstr;
                (*skinputcount)++;
              }  
              // print
              if (g->print_proof_tptp) {
                // the parent of the step: the input, or for a conjecture the
                // step of its negation (role negated_conjecture, status cth)
                int negconj=(inrole && !strcmp(inrole,"conjecture") && infrm);
                if (negconj) {
                  bpos=wr_hprintf(g,buf,blen,bpos,"\nfof(%s, negated_conjecture, ~(",TQS(inputstr,"_$neg"));
                  if (bpos<0) return bpos;
                  bpos=wg_print_frm_tptp(child_db,wg_nth(child_db,infrm,3),buf,blen,bpos);
                  if (bpos<0) return bpos;
                  bpos=wr_hprintf(g,buf,blen,bpos,"),\n  inference(assume_negation,[status(cth)],[%s])).",TQ(inputstr));
                  if (bpos<0) return bpos;
                }
                if (tmpptr && wg_isatom(child_db,tmpptr) && wg_atomstr1(child_db,tmpptr)) {
                  bpos=wr_hprintf(g,buf,blen,bpos,"\nfof(%s, %s, ",TQ(atomstr),(negconj ? "negated_conjecture" : "plain"));
                  //bpos=wr_hprintf(g,buf,blen,bpos," [%s] ",wg_atomstr1(child_db,tmpptr)); 

                  //bpos=wr_hprintf(g,buf,blen,bpos,"\nfof('%s', %s, ",
                  //  atomstr,wg_atomstr1(child_db,tmpptr));
                } else {
                  bpos=wr_hprintf(g,buf,blen,bpos," [%s] ","input");
                } 
                //bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', axiom, ",inputstr);  
                bpos=wr_print_frm_tptp_closed(g,child_db,wg_nth(child_db,frm,3),buf,blen,bpos);
                if (bpos<0) return bpos;
                bpos=wr_hprintf(g,buf,blen,bpos,
                  ",\n  inference(negpush_and_skolemize,[status(esa)],[%s",TQS(inputstr,(negconj ? "_$neg" : "")));
                { // the definitions that the step contains
                  char* dn[200]; int dnn=df_names_frm(child_db,wg_nth(child_db,frm,3),dn,0,200);
                  bpos=df_print_cites(g,inputstr,dn,dnn,buf,blen,bpos);
                  if (bpos<0) return bpos;
                }
                bpos=wr_hprintf(g,buf,blen,bpos,"])).");
              } else {
                bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:",atomstr);    
                if (bpos<0) return bpos;
                if (tmpptr && wg_isatom(child_db,tmpptr) && wg_atomstr1(child_db,tmpptr)) {                                           
                  bpos=wr_hprintf(g,buf,blen,bpos," [sk,%s] ",inputstr); 
                } else {
                  bpos=wr_hprintf(g,buf,blen,bpos," [%s] ","input");
                }   
                if (bpos<0) return bpos;
                bpos=wg_print_frm_tptp(child_db,wg_nth(child_db,frm,3),buf,blen,bpos);
              }  
            }
            n++;
          }
        }
      }
      //wg_mpool_print(child_db,frm);
      cell=cellptr->cdr;               
      if (n>((passes==2) ? 0 : 1)) break; // with two passes, one match per pass
    }
    }
  }
  // the used definitions that the loop did not print: a shared definition of a
  // formula that is not an input of the proof (its entry has the name of that formula)
  for(i=0;i<df_nused;i++) {
    if (df_printed[i]) continue;
    frm=df_entry(child_db,df_used[i]);
    df_printed[i]=1;
    if (!frm) continue;
    bpos=df_print_definition(g,child_db,frm,df_used[i],buf,blen,bpos);
    if (bpos<0) return bpos;
  }
  return bpos;  
}


/* the key ground_split: the variables of the term t that are not in v[0..nv-1],
   each once, into w[*wn] */
void wr_groundsplit_vars(glb* g, gint t, int* w, int* wn, int* v, int nv) {
  gptr tp; int i, len, x;
  if (isvar(t)) {
    x=decode_var(t);
    for(i=0;i<nv;i++) if (v[i]==x) return;
    for(i=0;i<*wn;i++) if (w[i]==x) return;
    if (*wn<64) w[(*wn)++]=x;
    return;
  }
  if (!isdatarec(t)) return;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) wr_groundsplit_vars(g,tp[i],w,wn,v,nv);
}

/* 1 when the input name namestr has a skolem step in skinputs (the names
   namestr followed by SKOLEM_CLNAME_SUFFIX) */

static int wr_skinput_found(char* namestr, int skinputcount, char** skinputs) {
  int j, namelen=strlen(namestr);
  for(j=0;j<skinputcount;j++) {
    if (skinputs[j] && !strncmp(namestr,skinputs[j],namelen) &&
        strlen(skinputs[j])==namelen+SKOLEM_CLNAME_SUFFIX_LEN) return 1;
  }
  return 0;
}

/*
  The end of a derived step: the extra history text (print_history_extra) or
  the bracket that closes the list of parents, then the clause.
  Returns the new bpos, or a negative value on an error.
*/

static int wr_strprint_step_end(glb* g, char** buf, int* blen, int bpos, gint history, gptr cl) {
  if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
  if (g->print_history_extra) {
    bpos=wr_strprint_history_extra(g,buf,blen,bpos,history);
    if (bpos<0) return bpos;
  } else {
    // json: a comma before the clause
    bpos=wr_hprintf(g,buf,blen,bpos,(g->print_json) ? "], " : "] ");
  }
  if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
  return wr_strprint_clause(g,cl,buf,blen,bpos);
}

int wr_strprint_one_history
        (glb* g, void* mpool, char** buf, int* blen, int bpos, 
         gint history, gptr cl, char* clns, int maxclnr, void **assoc,
         int skinputcount, char** skinputs) {
  void* db=g->db;
  int htype,tag,dechead;
  void *tmp1;
  gint head, cl1, path, name;
  char* namestr;
  //char *n, *n1;
  int pos1, pos2, num, len, i,termpos, leftflag;
  char namebuf1[20];  
  char orderbuf[80];
  gptr historyptr;
  int rawin=0;
  char* rulestr;
  char* extrastr;
#ifdef SHOW_HISTORY_ORDER  
  int o1,o2;
#endif
  /* 
  printf("\nprinting one history for clns %s\n",clns);
  wr_print_clause(g,cl);
  printf("\n");
  head=wr_get_history_record_field(db,otp(db,history),HISTORY_DERIVATION_TAG_POS);
  htype=wg_get_encoded_type(db,head);
  printf("\nhead %ld htype %d and WG_INTTYPE %d\n",head,htype,WG_INTTYPE);
  */
  namebuf1[0]=(char)0;  
  if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
  //if (g->print_json) {
  //  bpos=wr_hprintf(g,buf,blen,bpos,"[");
  //}
  if (!history) {
    // empty history
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"%s, []]",clns);
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s: [] ",clns);
    }
    bpos=wr_strprint_clause(g,cl,buf,blen,bpos);   
    return bpos;
  } 
#ifdef SHOW_HISTORY_ORDER
  o1=wr_get_history_record_field(g,otp(db,history),HISTORY_DERIVED_ORDER_POS);
  o2=wr_get_history_record_field(g,otp(db,history),HISTORY_GIVEN_ORDER_POS);
  snprintf(orderbuf,79," %8ld, %6ld,",wg_decode_int(db,o1),wg_decode_int(db,o2));
#else
  orderbuf[0]=(char)0;      
#endif  
  len=wg_get_record_len(db,otp(db,history));  
  if (len==HISTORY_PREFIX_LEN) {
    // input clause
    historyptr=otp(db,history);    
    name = wr_get_history_record_field(db,historyptr,HISTORY_NAME_POS);
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"in\"",clns,orderbuf);         
    } else if (g->print_proof_tptp) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s',%s ",clns,orderbuf);  
    } else {  
      if (name && wg_get_encoded_type(db,name)==WG_STRTYPE && 
         (g->print_fof_conversion_proof)) {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [cnf",clns,orderbuf);
      } else {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [in",clns,orderbuf);
      }  
    }     
    //historyptr=otp(db,history);    
    //name = wr_get_history_record_field(db,historyptr,HISTORY_NAME_POS);
    if (name && wg_get_encoded_type(db,name)==WG_STRTYPE) {
      namestr=wg_decode_str(db,name);
      // a clause of the input that is not made from a formula (a cnf input):
      // in a TPTP proof it has its input role and the source file(...)
      rawin=((g->print_proof_tptp) && namestr && (g->print_fof_conversion_proof) &&
             (g->store_fof_skolem_steps) && !wr_skinput_found(namestr,skinputcount,skinputs) &&
             strncmp(namestr,"$eqax",5) && !df_entry(db,namestr));
      if (g->print_proof_tptp) {
        int leaf=(rawin || !((g->print_fof_conversion_proof) && (g->store_fof_skolem_steps)));
        bpos=wr_hprintf(g,buf,blen,bpos,"%s, ",(leaf ? wr_tptp_input_role(g,history) : "plain"));
        bpos=wr_strprint_clause(g,cl,buf,blen,bpos);  
        if (bpos<0) return bpos;
      }
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100+6*strlen(namestr))) return -1;
      if (g->print_json) {
        /* the name as an escaped json string */
        bpos=wr_hprintf(g,buf,blen,bpos,", ");
        bpos+=wg_print_dquoted(buf,*blen,bpos,namestr,0,0);
      }
      else {
        if ((g->print_fof_conversion_proof) && (g->store_fof_skolem_steps) &&
            namestr) {
          if (wr_skinput_found(namestr,skinputcount,skinputs)) {
            if (g->print_proof_tptp) {
              char* dn[200]; int dnn=df_names_clause(g,cl,dn,0,200);
              bpos=wr_hprintf(g,buf,blen,bpos,
                ",\n  inference(cnf_transformation,[status(thm)],[%s",TQS(namestr,SKOLEM_CLNAME_SUFFIX));
              bpos=df_print_cites(g,namestr,dn,dnn,buf,blen,bpos); // the definitions of its predicates
              if (bpos<0) return bpos;
              bpos=wr_hprintf(g,buf,blen,bpos,"]))");
            } else {
              bpos=wr_hprintf(g,buf,blen,bpos,",%s%s",namestr,SKOLEM_CLNAME_SUFFIX);
            }
          } else {
            if (g->print_proof_tptp && !strncmp(namestr,"$eqax",5)) {
              // the key cnf_eq_axioms: an equality axiom is valid in logic with
              // equality and has no input formula
              bpos=wr_hprintf(g,buf,blen,bpos,
                ",\n  introduced(tautology,[equality_axiom]))");
            } else if (rawin) {
              // a cnf input: no formula of the conversion is its parent
              bpos=wr_print_file_source(g,namestr,buf,blen,bpos);
              if (bpos<0) return bpos;
              bpos=wr_hprintf(g,buf,blen,bpos,")");
            } else if (g->print_proof_tptp) {
              bpos=wr_hprintf(g,buf,blen,bpos,
                ",\n  inference(cnf_transformation,[status(thm)],[%s]))",TQ(namestr));
            } else {
              bpos=wr_hprintf(g,buf,blen,bpos,",%s",namestr);
            }  
          }  
        } else if (g->print_proof_tptp) {
          // no conversion steps are kept: the clause cites its input by name
          bpos=wr_print_file_source(g,namestr,buf,blen,bpos);
          if (bpos<0) return bpos;
          bpos=wr_hprintf(g,buf,blen,bpos,")");
        } else {
          bpos=wr_hprintf(g,buf,blen,bpos,",%s",namestr);
        }  
      } 
    } else if (g->print_proof_tptp) {
      // an input clause with no name (the simple or JSON syntax) or a number:
      // its input role and the source file(<file>) or file(<file>,<number>)
      char nbuf[40], *nm=NULL;
      if (name && wg_get_encoded_type(db,name)==WG_INTTYPE) {
        snprintf(nbuf,sizeof(nbuf),"%d",(int)(wg_decode_int(db,name)));
        nm=nbuf;
      }
      bpos=wr_hprintf(g,buf,blen,bpos,"%s, ",wr_tptp_input_role(g,history));
      bpos=wr_strprint_clause(g,cl,buf,blen,bpos);  
      if (bpos<0) return bpos;
      bpos=wr_print_file_source(g,nm,buf,blen,bpos);
      if (bpos<0) return bpos;
      bpos=wr_hprintf(g,buf,blen,bpos,")");
    } else if (name && wg_get_encoded_type(db,name)==WG_INTTYPE) {
      if (!(g->print_proof_tptp)) {
        bpos=wr_hprintf(g,buf,blen,bpos,",%d",(int)(wg_decode_int(db,name)));
      }  
    }
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;   
    if ((g->print_history_extra) && !(g->print_proof_tptp)) {
      bpos=wr_strprint_history_extra(g,buf,blen,bpos,history);
      if (bpos<0) return bpos;
    } else {
      if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"], ");
      else if (g->print_proof_tptp) bpos=wr_hprintf(g,buf,blen,bpos,".");
      else bpos=wr_hprintf(g,buf,blen,bpos,"] ");
    }   
    if (!(g->print_proof_tptp)) {
      bpos=wr_strprint_clause(g,cl,buf,blen,bpos);  
      if (bpos<0) return bpos;
      if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"]");
    }
    //else bpos=wr_hprintf(g,buf,blen,bpos,"] ");
    return bpos;

  } 
  head=wr_get_history_record_field(db,otp(db,history),HISTORY_DERIVATION_TAG_POS);
  htype=wg_get_encoded_type(db,head);
  if (htype!=WG_INTTYPE) return bpos;
  dechead=wg_decode_int(db,head);
  tag=wr_get_history_tag(g,dechead);
  pos1=wr_get_history_pos1(g,dechead);
  pos2=wr_get_history_pos2(g,dechead);
  //printf("\n dechead %d tag %d pos1 %d pos2 %d \n",dechead,tag,pos1,pos2);
  if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;

  if (g->print_proof_tptp) {
    // tptp case
    // find rule name and pos
    pos1=HISTORY_PARENT1_POS;
    extrastr="[status(thm)]";
    pos2=len-pos1;
    if (pos2>2) extrastr="[status(thm),then_simplify]";
    if (tag==WR_HISTORY_TAG_RESOLVE) { rulestr="resolution"; }
    else if (tag==WR_HISTORY_TAG_PROPAGATE) { rulestr="propagate"; }    
    else if (tag==WR_HISTORY_TAG_FACTORIAL) { 
      rulestr="factorization"; 
      if (pos2>1) extrastr="[status(thm),then_simplify]";
    }
    else if (tag==WR_HISTORY_TAG_PARA) { rulestr="paramodulation"; 
      pos1=HISTORY_PARA_PARENT1_POS; 
      pos2=len-pos1;
      //printf("\npos1 %d pos2 %d len %d\n",pos1,pos2,len);
      if (pos2>2) extrastr="[status(thm),then_simplify]";
      else extrastr="[status(thm)]";
    }
    else if (tag==WR_HISTORY_TAG_EQUALITY_REFLEXIVE) { 
      rulestr="reflexivity"; 
      if (pos2>1) extrastr="[status(thm),then_simplify]";
    }
    else if (tag==WR_HISTORY_TAG_SIMPLIFY) { rulestr="simplify"; }
    else if (tag==WR_HISTORY_TAG_PROPINST) {
      // a ground instance; the constant of the
      // substitution goes into the useful information
      rulestr="instantiation";
      extrastr="[status(thm)]";
    }
    else if (tag==WR_HISTORY_TAG_GROUNDSAT) { rulestr="cdclpropres"; extrastr="[status(thm)]"; } // the name of E for its SAT step
    else if (tag==WR_HISTORY_TAG_URR) { rulestr="unit_resulting_resolution"; extrastr="[status(thm)]"; }
    else if (tag==WR_HISTORY_TAG_INSTGEN) { rulestr="instgen"; }
    else if (tag==WR_HISTORY_TAG_ARITHINST) { rulestr="arithinst"; extrastr="[status(thm)]"; }
    else if (tag==WR_HISTORY_TAG_EXTPROP) { rulestr="extprop"; }
    else { rulestr="unknown"; }        

    if (tag==WR_HISTORY_TAG_GROUNDSPLIT || tag==WR_HISTORY_TAG_GROUNDSPLITDEF) {
      // the key ground_split: the definition clause ~S(V) | C2 prints after the
      // definition S(V) <=> ![W]: C2 (printed as an introduced definition, role
      // definition, with new_symbols), and C1 | S(V) is a step
      // from the split clause and the definition
      gptr defcl=(tag==WR_HISTORY_TAG_GROUNDSPLITDEF ? cl :
                  rotp(g,wr_get_history_record_field(g,otp(db,history),HISTORY_PARENT2_POS)));
      gint satom=wg_get_rule_clause_atom(db,defcl,0);
      gptr sp=rotp(g,satom);
      char* sname=wg_decode_uri(db,sp[RECORD_HEADER_GINTS+(g->unify_funpos)]);
      if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
      if (tag==WR_HISTORY_TAG_GROUNDSPLITDEF) {
        gptr c2cl=rotp(g,wr_get_history_record_field(g,otp(db,history),HISTORY_PARENT1_POS));
        int nv=0, k, m, slen=get_record_len(sp), vi;
        int vnums[64];
        // the variables of S (V) and the other variables of C2 (W)
        bpos=wr_hprintf(g,buf,blen,bpos,"\nfof(%s, definition, (",TQS(sname,"_def"));
        if (slen>(g->unify_firstuseterm)+1) {
          bpos=wr_hprintf(g,buf,blen,bpos,"! [");
          for(k=RECORD_HEADER_GINTS+(g->unify_funpos)+1; k<RECORD_HEADER_GINTS+slen; k++) {
            if (k>RECORD_HEADER_GINTS+(g->unify_funpos)+1) bpos=wr_hprintf(g,buf,blen,bpos,",");
            bpos=wg_nice_strprint_var(g,decode_var(sp[k]),buf,blen,bpos);
            if (bpos<0) return bpos;
            if (nv<64) vnums[nv++]=decode_var(sp[k]);
          }
          bpos=wr_hprintf(g,buf,blen,bpos,"] : ");
        }
        bpos=wr_hprintf(g,buf,blen,bpos,"(");
        bpos=wr_strprint_term_otter(g,satom,(g->print_clause_detaillevel),buf,blen,bpos);
        if (bpos<0) return bpos;
        if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
        bpos=wr_hprintf(g,buf,blen,bpos," <=> ");
        { // W: the variables of C2 that are not in V
          int wn=0, w[64], q;
          int c2len=wg_count_clause_atoms(db,c2cl);
          for(m=0;m<c2len;m++) wr_groundsplit_vars(g,wg_get_rule_clause_atom(db,c2cl,m),w,&wn,vnums,nv);
          if (wn>0) {
            bpos=wr_hprintf(g,buf,blen,bpos,"! [");
            for(q=0;q<wn;q++) {
              if (q>0) bpos=wr_hprintf(g,buf,blen,bpos,",");
              bpos=wg_nice_strprint_var(g,w[q],buf,blen,bpos);
              if (bpos<0) return bpos;
            }
            bpos=wr_hprintf(g,buf,blen,bpos,"] : ");
          }
        }
        bpos=wr_strprint_clause(g,c2cl,buf,blen,bpos);
        if (bpos<0) return bpos;
        if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
        bpos=wr_hprintf(g,buf,blen,bpos,")),\n  introduced(definition,[new_symbols(definition,[%s])])).",TQ(sname));
        bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', plain, ",clns);
        bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
        if (bpos<0) return bpos;
        if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
        bpos=wr_hprintf(g,buf,blen,bpos,",\n  inference(cnf_transformation,[status(thm)],[%s])).",TQS(sname,"_def"));
        UNUSED(vi);
      } else {
        cl1=wr_get_history_record_field(g,otp(db,history),HISTORY_PARENT1_POS);
        tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
        num=(int)(gint)(wg_nth(db,tmp1,2));
        bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', plain, ",clns);
        bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
        if (bpos<0) return bpos;
        if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
        bpos=wr_hprintf(g,buf,blen,bpos,",\n  inference(split,[status(thm)],['%d',%s])).",num,TQS(sname,"_def"));
      }
      return bpos;
    }

    if (tag==WR_HISTORY_TAG_GOALDEF) {
      // the key flatten_goal: the definition t = $gfK, an introduced definition
      // of the new symbol $gfK (the right side)
      gint datom=(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,0) : encode_record(db,cl));
      gint rhs=((gptr)rotp(g,datom))[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
      gint dsym=(isdatarec(rhs) ? ((gptr)rotp(g,rhs))[RECORD_HEADER_GINTS+(g->unify_funpos)] : rhs);
      char* sname=wg_decode_uri(db,dsym);
      int firstnum=-1, curnum=atoi(clns);
      { // the search may hold a copy of the definition clause (the same
        // history): a later copy cites the first one, so the symbol is
        // introduced once
        void *part, *el; gint cl2; int n2;
        for(part=*assoc; wg_ispair(db,part); part=wg_rest(db,part)) {
          el=wg_first(db,part);
          cl2=(gint)(wg_first(db,el));
          if (rotp(g,cl2)==cl || wr_get_history(g,rotp(g,cl2))!=history) continue;
          n2=(int)(gint)(wg_nth(db,el,2));
          if (n2<curnum && (firstnum<0 || n2<firstnum)) firstnum=n2;
        }
      }
      if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
      if (firstnum>=0) {
        bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', plain, ",clns);
        bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
        if (bpos<0) return bpos;
        if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
        bpos=wr_hprintf(g,buf,blen,bpos,",\n  inference(simplify,[status(thm)],['%d'])).",firstnum);
        return bpos;
      }
      bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', definition, ",clns);
      bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
      if (bpos<0) return bpos;
      if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,",\n  introduced(definition,[new_symbols(definition,[%s])])).",TQ(sname ? sname : "$gf"));
      return bpos;
    }
    if (tag==WR_HISTORY_TAG_INEQDEF) {
      // the key ineq_split: a definition clause of the new predicate p (the
      // predicate of its first literal), an introduced definition
      gint datom=(wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,0) : encode_record(db,cl));
      gint psym=(isdatarec(datom) ? ((gptr)rotp(g,datom))[RECORD_HEADER_GINTS+(g->unify_funpos)] : datom);
      char* pname=(wg_get_encoded_type(db,psym)==WG_URITYPE ? wg_decode_uri(db,psym) : NULL);
      if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', definition, ",clns);
      bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
      if (bpos<0) return bpos;
      if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,",\n  introduced(definition,[new_symbols(definition,[%s])])).",TQ(pname ? pname : "p"));
      return bpos;
    }
    if (tag==WR_HISTORY_TAG_GROUNDCC) {
      // the key ground_cc: a conflict clause, valid in logic with equality
      if (!wr_str_guarantee_space(g,buf,blen,bpos+1000)) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', plain, ",clns);
      bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
      if (bpos<0) return bpos;
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,",\n  introduced(tautology,[congruence])).");
      return bpos;
    }
    if ((WR_AVATAR(g) || (g->clause_split)) && tag==WR_HISTORY_TAG_AVATAR)
      return wr_avatar_print_node(g,buf,blen,bpos,history,cl,clns,*assoc);
    // print out
    bpos=wr_hprintf(g,buf,blen,bpos,"\ncnf('%s', plain, ",clns);
    if (WR_AVATAR(g)) bpos=wr_avatar_print_clause(g,cl,history,buf,blen,bpos);
    else bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
    if (bpos<0) return bpos;
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    if (tag==WR_HISTORY_TAG_PROPINST) {
      // a ground instance: the substitution (every variable gets the constant)
      // is the useful information
      gint sterm=wr_get_history_record_field(g,otp(db,history),HISTORY_PARENT2_POS);
      bpos=wr_hprintf(g,buf,blen,bpos,",\n  inference(%s,[status(thm),ground_with(",rulestr);
      if (isdatarec(sterm) && (g->ground_subst_symbol) &&
          ((gptr)rotp(g,sterm))[RECORD_HEADER_GINTS+(g->unify_funpos)]==(g->ground_subst_symbol)) {
        // several variables: the constants in the order of the variable numbers
        gptr sp=rotp(g,sterm); int si, slen=get_record_len(sp);
        for(si=RECORD_HEADER_GINTS+(g->unify_funpos)+1; si<RECORD_HEADER_GINTS+slen; si++) {
          if (si>RECORD_HEADER_GINTS+(g->unify_funpos)+1) bpos=wr_hprintf(g,buf,blen,bpos,",");
          bpos=wr_strprint_term_otter(g,sp[si],(g->print_clause_detaillevel),buf,blen,bpos);
          if (bpos<0) return bpos;
          if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
        }
      } else {
        bpos=wr_strprint_term_otter(g,sterm,(g->print_clause_detaillevel),buf,blen,bpos);
      }
      if (bpos<0) return bpos;
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,")],[");
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,",\n  inference(%s,%s,[",rulestr,extrastr);
    }
    
    if (tag==WR_HISTORY_TAG_ARITHINST) {
      int subst_count=wg_decode_int(db,wr_get_history_record_field(
        g,otp(db,history),HISTORY_ARITH_SUBST_COUNT_POS));
      int cut_count_pos=HISTORY_ARITH_CUT_COUNT_POS(subst_count);
      int cut_count=wg_decode_int(db,wr_get_history_record_field(
        g,otp(db,history),cut_count_pos));
      cl1=wr_get_history_record_field(g,otp(db,history),HISTORY_ARITH_PARENT_POS);
      tmp1=wg_get_assoc(db,(void*)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      bpos=wr_hprintf(g,buf,blen,bpos,"'%d'",num);
      for(i=0;i<cut_count;i++) {
        if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
        cl1=wr_get_history_record_field(g,otp(db,history),cut_count_pos+1+i);
        tmp1=wg_get_assoc(db,(void*)cl1,*assoc);
        num=(int)(gint)(wg_nth(db,tmp1,2));
        bpos=wr_hprintf(g,buf,blen,bpos,",'%d'",num);
      }
    } else if (tag==WR_HISTORY_TAG_PROPINST) {
      // the parent, then the units that cut literals; the constant is not a clause
      for(i=pos1;i<len;i++) {
        if (i==HISTORY_PARENT2_POS) continue;
        cl1=wr_get_history_record_field(g,otp(db,history),i);
        tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
        num=(int)(gint)(wg_nth(db,tmp1,2));
        if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
        bpos=wr_hprintf(g,buf,blen,bpos,"%s'%d'",(i>pos1 ? "," : ""),num);
      }
    } else for(i=pos1;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));      
      //snprintf(namebuf1,19,"'%d'",num);
      bpos=wr_hprintf(g,buf,blen,bpos,"'%d'",num);
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
      if (i+1<len) {
        bpos=wr_hprintf(g,buf,blen,bpos,",");
      }
    }  
    bpos=wr_hprintf(g,buf,blen,bpos,"]))."); 
    return bpos;
  }
  
  // non-tptp case

  if (tag==WR_HISTORY_TAG_ARITHINST) {
    int subst_count=wg_decode_int(db,wr_get_history_record_field(
      g,otp(db,history),HISTORY_ARITH_SUBST_COUNT_POS));
    int cut_count_pos=HISTORY_ARITH_CUT_COUNT_POS(subst_count);
    int cut_count=wg_decode_int(db,wr_get_history_record_field(
      g,otp(db,history),cut_count_pos));
    cl1=wr_get_history_record_field(g,otp(db,history),HISTORY_ARITH_PARENT_POS);
    tmp1=wg_get_assoc(db,(void*)cl1,*assoc);
    num=(int)(gint)(wg_nth(db,tmp1,2));
    if (g->print_json)
      bpos=wr_hprintf(g,buf,blen,bpos,
                     "\n[%s,%s [\"arithinst\", %d, [",clns,orderbuf,num);
    else
      bpos=wr_hprintf(g,buf,blen,bpos,
                     "\n %s:%s [arithinst, %d",clns,orderbuf,num);
    for(i=0;i<subst_count;i++) {
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
      int var=wg_decode_int(db,wr_get_history_record_field(
        g,otp(db,history),HISTORY_ARITH_VAR_POS(i)));
      gint value=wr_get_history_record_field(g,otp(db,history),
                                             HISTORY_ARITH_VALUE_POS(i));
      if (g->print_json)
        bpos=wr_hprintf(g,buf,blen,bpos,"%s[\"V%d\",",
                       i ? "," : "",var);
      else
        bpos=wr_hprintf(g,buf,blen,bpos,", V%d=",var);
      bpos=wr_strprint_term_otter(g,value,g->print_clause_detaillevel,
                                  buf,blen,bpos);
      if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"]");
    }
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"]");
    for(i=0;i<cut_count;i++) {
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
      cl1=wr_get_history_record_field(g,otp(db,history),cut_count_pos+1+i);
      tmp1=wg_get_assoc(db,(void*)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      bpos=wr_hprintf(g,buf,blen,bpos,", %d",num);
    }
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,"] ");
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
    if (bpos<0) return bpos;
  } else if (tag==WR_HISTORY_TAG_RESOLVE || tag==WR_HISTORY_TAG_PROPAGATE
      || tag==WR_HISTORY_TAG_INSTGEN) {
    if (tag==WR_HISTORY_TAG_RESOLVE) {
      if (g->print_json) {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"mp\", ",clns,orderbuf); 
      } else {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [mp, ",clns,orderbuf);
      }
    } else if (tag==WR_HISTORY_TAG_INSTGEN) {
      if (g->print_json) {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"instgen\", ",clns,orderbuf); 
      } else {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [instgen, ",clns,orderbuf);
      }      
    } else {
      if (g->print_json) {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"fmp\", ",clns,orderbuf); 
      } else {
        bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [fmp, ",clns,orderbuf);
      }
    }
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));      
      snprintf(namebuf1,19,"%d",num);
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100+strlen(namebuf1))) return -1;
      if (i==1+HISTORY_DERIVATION_TAG_POS) {
        if (pos1) {
          if (g->print_json) {
            bpos=wr_hprintf(g,buf,blen,bpos,"[%s,%d]",namebuf1,pos1);
          } else {
            bpos=wr_hprintf(g,buf,blen,bpos,"%s.%d",namebuf1,pos1);
          }
        } else {
          if (g->print_json) {
            bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
          } else {
            bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
          }
        }  
      } else if (i==2+HISTORY_DERIVATION_TAG_POS) {
        if (pos2) {
          if (g->print_json) {
            bpos=wr_hprintf(g,buf,blen,bpos,"[%s,%d]",namebuf1,pos2);
          } else {
            bpos=wr_hprintf(g,buf,blen,bpos,"%s.%d",namebuf1,pos2);
          }         
        } else {
          bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
        }  
      } else {
       bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
      }    
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
      if (i<len-1) bpos=wr_hprintf(g,buf,blen,bpos,", ");
    }    
    bpos=wr_strprint_step_end(g,buf,blen,bpos,history,cl);
    if (bpos<0) return bpos;
   
  } else if (tag==WR_HISTORY_TAG_FACTORIAL) {
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"merge\", ",clns,orderbuf);       
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [merge, ",clns,orderbuf); 
    }      
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      if (i==1+HISTORY_DERIVATION_TAG_POS) {
        if (!wr_str_guarantee_space(g,buf,blen,bpos+100+strlen(namebuf1))) return -1;
        if (g->print_json) {
          bpos=wr_hprintf(g,buf,blen,bpos,"[%s,%d,%d]",namebuf1,pos1,pos2);          
        } else {
          bpos=wr_hprintf(g,buf,blen,bpos,"%s.%d.%d",namebuf1,pos1,pos2);
        }               
      } else {
       bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
      }    
      if (i<len-1) bpos=wr_hprintf(g,buf,blen,bpos,", ");
    }    
    bpos=wr_strprint_step_end(g,buf,blen,bpos,history,cl);
    if (bpos<0) return bpos;

   } else if (tag==WR_HISTORY_TAG_PROPINST) {
    //printf("\n prop clause in history for clns %s: \n",clns);    
    //wr_print_clause(g,cl);
    //printf("\n");
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"inst\", ",clns,orderbuf);       
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [inst, ",clns,orderbuf); 
    }      
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);      
      if (i==HISTORY_PARENT2_POS) {
        // instantiation term       
        bpos=wr_strprint_term_otter(g,cl1,(g->print_clause_detaillevel),buf,blen,bpos);               
        if (bpos<0) return bpos;
      } else {
        tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
        num=(int)(gint)(wg_nth(db,tmp1,2));
        snprintf(namebuf1,19,"%d",num);
        if (!wr_str_guarantee_space(g,buf,blen,bpos+100+strlen(namebuf1))) return -1;
        if (g->print_json) {
          bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);          
        } else {
          bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
        }               
      } 
      if (i<len-1) { bpos=wr_hprintf(g,buf,blen,bpos,", "); }
    }    
    bpos=wr_strprint_step_end(g,buf,blen,bpos,history,cl);
    if (bpos<0) return bpos;

    } else if (tag==WR_HISTORY_TAG_EXTPROP) {    
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"extprop\"], 0]",clns,orderbuf);       
    } else if (g->print_clauses_tptp) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [extprop] ($false)",clns,orderbuf);  
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [extprop] false.",clns,orderbuf); 
    }                  
    if (bpos<0) return bpos;

   } else if (tag==WR_HISTORY_TAG_EQUALITY_REFLEXIVE) {
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"r=\", ",clns,orderbuf);          
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [r=, ",clns,orderbuf); 
    }     
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));      
      snprintf(namebuf1,19,"%d",num);
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100+strlen(namebuf1))) return -1;
      if (i==1+HISTORY_DERIVATION_TAG_POS) {
        if (g->print_json) {
          bpos=wr_hprintf(g,buf,blen,bpos,"[%s,%d]",namebuf1,pos1);               
        } else {
          bpos=wr_hprintf(g,buf,blen,bpos,"%s.%d",namebuf1,pos1); 
        }               
      } else {
       bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
      }    
      if (i<len-1) {
        bpos=wr_hprintf(g,buf,blen,bpos,", ");
      }  
    }     
    bpos=wr_strprint_step_end(g,buf,blen,bpos,history,cl);
    if (bpos<0) return bpos;

  } else if (tag==WR_HISTORY_TAG_PARA) {
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"=\", ",clns,orderbuf);  
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [=, ",clns,orderbuf); 
    }       
    leftflag=wr_get_history_extra(g,dechead);
    path=wr_get_history_record_field(g,otp(db,history),HISTORY_PATH_POS);   
    termpos=wr_decode_para_termpath_pos(g,wg_decode_int(db,path));    
    for(i=HISTORY_PARA_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);     
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100+strlen(namebuf1))) return -1;
      if (i==2+HISTORY_DERIVATION_TAG_POS) {        
        if (pos1) {
          if (!leftflag) {
            if (g->print_json) {
              bpos=wr_hprintf(g,buf,blen,bpos,"[%s,%d,\"R\"]",namebuf1,pos1);
            } else {
              bpos=wr_hprintf(g,buf,blen,bpos,"%s.%d.R",namebuf1,pos1);
            }             
          } else {
            if (g->print_json) {
              bpos=wr_hprintf(g,buf,blen,bpos,"[%s,%d,\"L\"]",namebuf1,pos1);
            } else {
              bpos=wr_hprintf(g,buf,blen,bpos,"%s.%d.L",namebuf1,pos1);
            }
          }  
        } else {
          if (leftflag) {
            if (g->print_json) {
              bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
            } else {
              bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
            }           
          } else {
            if (g->print_json) {
              bpos=wr_hprintf(g,buf,blen,bpos,"[%s,0,\"R\"]",namebuf1);
            } else {
              bpos=wr_hprintf(g,buf,blen,bpos,"%s.0.R",namebuf1);
            }           
          }  
        }  
      } else if (i==3+HISTORY_DERIVATION_TAG_POS) {
        if (pos2) {
          if (g->print_json) {
            bpos=wr_hprintf(g,buf,blen,bpos,"[%s,%d,%d]",namebuf1,pos2,termpos);
          } else {
            bpos=wr_hprintf(g,buf,blen,bpos,"%s.%d.%d",namebuf1,pos2,termpos);
          }            
        } else {
          if (g->print_json) {
            bpos=wr_hprintf(g,buf,blen,bpos,"[%s,0,%d]",namebuf1,termpos);
          } else {
            bpos=wr_hprintf(g,buf,blen,bpos,"%s.0.%d",namebuf1,termpos);
          }            
        }  
      } else {
       bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);
      }    
      if (i<len-1) bpos=wr_hprintf(g,buf,blen,bpos,", ");
    }   
    bpos=wr_strprint_step_end(g,buf,blen,bpos,history,cl);
    if (bpos<0) return bpos;

  } else if (tag==WR_HISTORY_TAG_SIMPLIFY) {
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"simp\", ",clns,orderbuf);  
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [simp, ",clns,orderbuf);
    }          
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100+strlen(namebuf1))) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);          
      if (i<len-1) bpos=wr_hprintf(g,buf,blen,bpos,", ");
    }      
    bpos=wr_strprint_step_end(g,buf,blen,bpos,history,cl);
    if (bpos<0) return bpos;
      
  } else if (tag==WR_HISTORY_TAG_GROUNDSAT || tag==WR_HISTORY_TAG_URR) {
    if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
    const char* rule=(tag==WR_HISTORY_TAG_URR ? "urr" : "sat");
    if (g->print_json) {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"%s\", ",clns,orderbuf,rule);
    } else {
      bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [%s, ",clns,orderbuf,rule);
    }
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      if (!wr_str_guarantee_space(g,buf,blen,bpos+100+strlen(namebuf1))) return -1;
      bpos=wr_hprintf(g,buf,blen,bpos,"%s",namebuf1);          
      if (i<len-1) bpos=wr_hprintf(g,buf,blen,bpos,", ");
    }      
    bpos=wr_strprint_step_end(g,buf,blen,bpos,history,cl);
    if (bpos<0) return bpos;
      
  } else if (tag==WR_HISTORY_TAG_GROUNDSPLIT || tag==WR_HISTORY_TAG_GROUNDSPLITDEF) {
    // the key ground_split: C1 | S(V) from the split clause and the definition
    // clause; the definition clause ~S(V) | C2
    if (!wr_str_guarantee_space(g,buf,blen,bpos+200)) return -1;
    if (tag==WR_HISTORY_TAG_GROUNDSPLIT) {
      int n1, n2;
      cl1=wr_get_history_record_field(g,otp(db,history),HISTORY_PARENT1_POS);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc); n1=(int)(gint)(wg_nth(db,tmp1,2));
      cl1=wr_get_history_record_field(g,otp(db,history),HISTORY_PARENT2_POS);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc); n2=(int)(gint)(wg_nth(db,tmp1,2));
      if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"split\", %d, %d], ",clns,orderbuf,n1,n2);
      else bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [split, %d, %d] ",clns,orderbuf,n1,n2);
    } else {
      if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"splitdef\"], ",clns,orderbuf);
      else bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [splitdef] ",clns,orderbuf);
    }
    bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
    if (bpos<0) return bpos;
  } else if (tag==WR_HISTORY_TAG_GROUNDCC) {
    // the key ground_cc: a conflict clause of the congruence closure
    if (!wr_str_guarantee_space(g,buf,blen,bpos+200)) return -1;
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"congruence\"], ",clns,orderbuf);
    else bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [congruence] ",clns,orderbuf);
    bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
    if (bpos<0) return bpos;
  } else if (tag==WR_HISTORY_TAG_GOALDEF) {
    // the key flatten_goal: the definition t = $gfK of a new symbol
    if (!wr_str_guarantee_space(g,buf,blen,bpos+200)) return -1;
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"goaldef\"], ",clns,orderbuf);
    else bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [goaldef] ",clns,orderbuf);
    bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
    if (bpos<0) return bpos;
  } else if (tag==WR_HISTORY_TAG_INEQDEF) {
    // the key ineq_split: a definition clause of the new predicate p
    if (!wr_str_guarantee_space(g,buf,blen,bpos+200)) return -1;
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,"\n[%s,%s [\"ineqdef\"], ",clns,orderbuf);
    else bpos=wr_hprintf(g,buf,blen,bpos,"\n %s:%s [ineqdef] ",clns,orderbuf);
    bpos=wr_strprint_clause(g,cl,buf,blen,bpos);
    if (bpos<0) return bpos;
  }
  if (g->print_json) {
    bpos=wr_hprintf(g,buf,blen,bpos,"]");
  }
  return bpos;
}

int wr_strprint_history_extra(glb* g, char** buf, int* blen, int bpos, gint history) {
  void* db=g->db;
  gint priority, decprior;
  gptr historyptr;

  historyptr=otp(db,history);
  priority = wr_get_history_record_field(db,historyptr,HISTORY_PRIORITY_POS);
  decprior=wr_decode_priority(g,priority);
  if (!wr_str_guarantee_space(g,buf,blen,bpos+100)) return -1;
  if (decprior==WR_HISTORY_GOAL_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"goal\"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,", goal] ");
  } else if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"assumption\"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,", assumption] ");
  } else if (decprior==WR_HISTORY_FROMGOALASSUMPTION_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"fromga\"], "); 
    else bpos=wr_hprintf(g,buf,blen,bpos,", fromga] "); 
  } else if (decprior==WR_HISTORY_FROMGOAL_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"fromgoal\"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,", fromgoal] ");
  } else if (decprior==WR_HISTORY_FROMASSUMPTION_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"fromassumption\"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,", fromassumption] ");
  } else if (decprior==WR_HISTORY_AXIOM_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"axiom\"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,", axiom] ");
  } else if (decprior==WR_HISTORY_FROMAXIOM_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"fromaxiom\"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,", fromaxiom] ");
  } else if (decprior==WR_HISTORY_EXTAXIOM_ROLENR) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"extaxiom\"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,", extaxiom] ");
  } else if (decprior) {
    if (g->print_json) bpos=wr_hprintf(g,buf,blen,bpos,", \"dp\", %d], ",(int)decprior);
    else bpos=wr_hprintf(g,buf,blen,bpos,", dp %d] ",(int)decprior);
  } else {
    if (g->print_json)  bpos=wr_hprintf(g,buf,blen,bpos,"], ");
    else bpos=wr_hprintf(g,buf,blen,bpos,"] ");   
  }  
  return bpos;
}



#ifdef __cplusplus
}
#endif
