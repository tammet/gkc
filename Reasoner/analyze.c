/*
*
* Copyright (c) Tanel Tammet 2019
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

 /** @file analyze.c
 * Analyze the clause set before search.
 */

/* ====== Includes =============== */


#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"   
#include "makeguide.h" 
#include "eqpreproc.h"

/* ====== Private defs =========== */


//#define DEBUG
//#undef DEBUG  


/* ====== Private headers ======== */

  
/* ====== Functions ============== */


/* =====================================================

 

====================================================== */



int wr_analyze_clause_list(glb* g, void* db, void* child_db) {
  gint cell;
  gcell *cellptr;
  gptr rec;
  int n=0, tmp, haveextdb=0;
  int tmp_inkb;
  
  if (db!=child_db) haveextdb=1;
  else haveextdb=0;
  wr_clear_all_varbanks(g);
  //printf("\n(g->inkb) %d (g->tmp_uriinfo) %d\n",(g->inkb),(g->tmp_uriinfo));
  if (1) { //!(g->tmp_uriinfo)) {
    tmp_inkb=(g->inkb);
    (g->inkb)=0;
    //printf("\n(g->inkb) %d\n",(g->inkb));
    (g->tmp_uriinfo)=wr_cvec_new(g,INITIAL_URITMPVEC_LEN);
    (g->inkb)=tmp_inkb;
  }
  /*
  cvec occs;
  int i;
  occs=wr_cvec_new(g,INITIAL_SINE_OCCVECLEN);
  for(i=0;i<100;i++) {
    printf("\nbefore push occs %ld occs[0] %ld occs[1] %ld i %d\n",(gint)occs,occs[0],occs[1],i);
    occs=wr_cvec_push(g,occs,i);
    printf("\nafter push occs %ld occs[0] %ld occs[1] %ld i %d\n",(gint)occs,occs[0],occs[1],i);
  }  
  exit(0);
  */    

  cell=(dbmemsegh(child_db)->clauselist);
  while(cell) {     
    cellptr=(gcell *) offsettoptr(child_db, cell);
    rec=offsettoptr(child_db,cellptr->car);
    tmp=wr_analyze_clause(g,rec,haveextdb);
    if (!tmp) {
      // something wrong with the clause
      wr_clear_all_varbanks(g);
      if (g->tmp_uriinfo) {
        tmp_inkb=(g->inkb);
        (g->inkb)=0;
        wr_vec_free(g,(g->tmp_uriinfo));
        (g->inkb)=tmp_inkb; 
      }  
      return 0;
    }
    n++;
    cell=cellptr->cdr;
  } 
  if (g->tmp_uriinfo) {
    tmp_inkb=(g->inkb);
    (g->inkb)=0;
    wr_vec_free(g,(gptr)(g->tmp_uriinfo));  
    (g->inkb)=tmp_inkb;
  }  
  return 1;  
}

static int wr_term_has_nonground_arithmetic(glb* g, gint term, int* found) {
  gptr ptr;
  int i,start,end,hasvar=0,comp;
  if (isvar(term)) return 1;
  if (!isdatarec(term)) return 0;
  ptr=decode_record(g->db,term);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,ptr);
  for(i=start;i<end;i++) {
    if (wr_term_has_nonground_arithmetic(g,ptr[i],found)) hasvar=1;
  }
  comp=wr_computable_termptr(g,ptr);
  if (hasvar && wr_computation_is_arithmetic(comp)) *found=1;
  return hasvar;
}

int wr_analyze_clause(glb* g, gptr cl, int haveextdb) {
  void* db=g->db;
  gint history;
  gptr historyptr;
  int hlen, i; // j
  gint meta,atom=0;
  gint vc_tmp;
  int tmp;
  gint ctmp;
  int ruleflag=0, len=0, anslit=0, neglit=0, poslit=0;
  int poseq=0, negeq=0, uniteq=0;
  int size=0,maxdepth=0,varcount=0;
  gint priority, decprior=0; 
#ifdef REASONER_SINE
  cvec uriinfo;
  cvec occs;
#endif  
#ifdef DEBUG  
  gint name;
  char* namestr;
#endif
  

#ifdef DEBUG
  wr_printf("\n wr_analyze_clause \n");
  wr_print_clause(g,cl); 
  wr_printf("\n");
  wg_print_record(g->db,cl); 
  wr_printf("\n");
#endif 

  //wr_print_clause(g,cl); 
  //wr_printf("\n");
  history=wr_get_history(g,cl);
  if (history) {
    historyptr=otp(db,history);
    hlen=wg_get_record_len(db,historyptr);
      
    // an input clause, or a clause that a step before the analysis made from
    // one: cnf_eq_res_del (an equality reflexive step), eq_unfold and
    // flatten_goal (a simplification step), cnf_pred_elim. Each history keeps
    // a role at HISTORY_PRIORITY_POS; the first three keep the role of the
    // input clause
    if (hlen>=HISTORY_PREFIX_LEN) {
#ifdef DEBUG
      if (hlen==HISTORY_PREFIX_LEN) {
        // only the history of an input clause has a name
        name = wr_get_history_record_field(db,historyptr,HISTORY_NAME_POS);
        if (name && wg_get_encoded_type(db,name)==WG_STRTYPE) {
          namestr=wg_decode_str(db,name);
          wr_printf("name: %s",namestr);
        } else if (name && wg_get_encoded_type(db,name)==WG_INTTYPE) {
          wr_printf("name as int: %d",(int)(wg_decode_int(db,name)));
        }
      }
      //wr_print_history_extra(g,history);
#endif      
      
      priority = wr_get_history_record_field(db,historyptr,HISTORY_PRIORITY_POS);
      decprior=wr_decode_priority(g,priority);
      
#ifdef DEBUG      
      if (decprior==WR_HISTORY_GOAL_ROLENR) wr_printf(",goal] ");
      else if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) wr_printf(",assumption] ");
      else if (decprior==WR_HISTORY_FROMGOALASSUMPTION_ROLENR) wr_printf(",fromga] "); 
      else if (decprior==WR_HISTORY_FROMGOAL_ROLENR) wr_printf(",fromgoal] ");
      else if (decprior==WR_HISTORY_FROMASSUMPTION_ROLENR) wr_printf(",fromassumption] ");
      else if (decprior==WR_HISTORY_AXIOM_ROLENR) wr_printf(",axiom] ");
      else if (decprior==WR_HISTORY_FROMAXIOM_ROLENR) wr_printf(",fromaxiom] ");
      else if (decprior==WR_HISTORY_EXTAXIOM_ROLENR) wr_printf(",extaxiom] ");
      else if (decprior) wr_printf(", dp %d] ",(int)decprior);
#endif      
    }
       
  }
  g->tmp_unify_vc=((gptr)(g->varstack))+1;
  vc_tmp=*(g->tmp_unify_vc);
#ifdef REASONER_SINE
  //printf("\n(g->tmp_uriinfo) initial %ld\n",(gint)(g->tmp_uriinfo));
  uriinfo=(gptr)(g->tmp_uriinfo); 
  //printf("\nuriinfo initial %ld\n",(gint)uriinfo);
  uriinfo[1]=2; // initialize  
#endif  
  if (wg_rec_is_fact_clause(db,cl)) {
    ruleflag=0;
    len=1;
    neglit=0;
    poslit=1;
    atom=encode_record(db,cl);
    wr_term_has_nonground_arithmetic(g,atom,&(g->in_has_nonground_arithmetic));
    if (wr_answer_lit(g,atom)) {
      //printf("\n!!! Warning: single ans clause\n");
      anslit++;
    }       
    if (wr_equality_atom(g,atom)) {
      poseq++;
      uniteq++;
    } 
    // this is a recursive call into atom and then terms,
    // also adds new found uris to uriinfo cvec
    tmp=wr_analyze_term(g,pto(db,cl),0,&size,&maxdepth,1,haveextdb,0);
  } else if (wg_rec_is_rule_clause(db,cl)) {   
    ruleflag=1;
    len=wg_count_clause_atoms(db, cl);
    for(i=0; i<len; i++) {
      meta=wg_get_rule_clause_atom_meta(db,cl,i);
      atom=wg_get_rule_clause_atom(db,cl,i);
      wr_term_has_nonground_arithmetic(g,atom,&(g->in_has_nonground_arithmetic));
      if (wg_atom_meta_is_neg(db,meta)) neglit++;
      else poslit++;
      if (wr_answer_lit(g,atom)) {        
        anslit++;
      }
      if (wr_equality_atom(g,atom)) {
        if (wg_atom_meta_is_neg(db,meta)) negeq++;
        else {
          poseq++;
          if (len<2) uniteq++;
        }  
      } 
      // this is a recursive call into atom and then terms,
      // also adds new found uris to uriinfo cvec
      tmp=wr_analyze_term(g,atom,0,
            &size,&maxdepth,!wg_atom_meta_is_neg(db,meta),haveextdb,0);
      if (!tmp) {
        // something wrong with the atom
        wr_printf("\nError: found an incorrectly encoded clause\n");
        wg_print_record(db,cl);
        return 0; 
      }
    }
  }

  varcount=*(g->tmp_unify_vc)-vc_tmp;

  if (vc_tmp!=*(g->tmp_unify_vc)) {    
    wr_clear_varstack_topslice(g,g->varstack,vc_tmp);
  }  
 
  if (len==2 && poslit==1 && neglit==1 && !anslit && 
      varcount==1 && size==4 && maxdepth==1) {
    // this is likely a chain clause
    check_process_chain_clause(g,cl);
  }

  (g->in_clause_count)++;
  if (ruleflag) (g->in_rule_clause_count)++;
  else (g->in_fact_clause_count)++;  
  if (anslit) (g->in_answer_clause_count)++;
  if (!varcount) (g->in_ground_clause_count)++;
  if (len==1) (g->in_unit_clause_count)++;
  if (poslit<=1) (g->in_horn_clause_count)++;
  if (!poslit) (g->in_neg_clause_count)++;
  if (!neglit) (g->in_pos_clause_count)++;
  if (poseq) (g->in_poseq_clause_count)++;
  if (negeq) (g->in_negeq_clause_count)++;
  if (uniteq) (g->in_unitposeq_clause_count)++;
  if (len<(g->in_min_length)) (g->in_min_length)=len;
  if (len>(g->in_max_length)) (g->in_max_length)=len;
  if (maxdepth<(g->in_min_depth)) (g->in_min_depth)=maxdepth;
  if (maxdepth>(g->in_max_depth)) (g->in_max_depth)=maxdepth;
  if (size<(g->in_min_size)) (g->in_min_size)=size;
  if (size>(g->in_max_size)) (g->in_max_size)=size;
  if (varcount<(g->in_min_vars)) (g->in_min_vars)=varcount;
  if (varcount>(g->in_max_vars)) (g->in_max_vars)=varcount;

  if (decprior==WR_HISTORY_GOAL_ROLENR) {
    (g->in_goal_count)++;
    if (!poslit) (g->in_neg_goal_count)++;
    if (!neglit) (g->in_pos_goal_count)++;
    if (!neglit && len==1) (g->in_posunit_goal_count)++;
  }  
  else if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) (g->in_assumption_count)++;
  else if (decprior==WR_HISTORY_FROMGOALASSUMPTION_ROLENR) (g->in_goal_count)++; 
  else if (decprior==WR_HISTORY_FROMGOAL_ROLENR) (g->in_goal_count)++;
  else if (decprior==WR_HISTORY_FROMASSUMPTION_ROLENR) (g->in_assumption_count)++;
  else if (decprior==WR_HISTORY_AXIOM_ROLENR) (g->in_axiom_count)++;
  else if (decprior==WR_HISTORY_FROMAXIOM_ROLENR) (g->in_axiom_count)++;
  else if (decprior==WR_HISTORY_EXTAXIOM_ROLENR) (g->in_extaxiom_count)++;
  else (g->in_axiom_count)++;

  /*
  (g->in_average_length)=0;
  (g->in_average_depth)=0;
  (g->in_predicate_count)=0;
  (g->in_funsymb_count)=0;
  (g->in_axiom_count)=0;
  (g->in_assumption_count)=0;
  (g->in_goal_count)=0;
  */ 
#ifdef REASONER_SINE
  //printf("\n(g->tmp_uriinfo) initial %ld\n",(gint)(g->tmp_uriinfo));
  // uriinfo cvec may have been reallocated while collecting uris
  uriinfo=(gptr)(g->tmp_uriinfo); 
  //printf("\nuriinfo initial %ld\n",(gint)uriinfo);  
  // add 1 to all elements of uriinfo cvec (uris present in clause)
  for(i=2;i<uriinfo[1];i++) {
    //printf("\nuri: ");    
    //wr_print_term_otter(g,uriinfo[i],100);
    // increase count
    //printf("\nbefore wg_decode_uri_scount i %d uriinfo[i] %ld\n",i,uriinfo[i]);
    ctmp=wg_decode_uri_scount(db,uriinfo[i]);
    //printf("\nwg_decode_uri_scount gave tmp %ld \n",ctmp);
    wg_set_uri_scount(db,uriinfo[i],ctmp+1);
    //printf("\nwg_decode_uri_scount after setting is %ld \n",wg_decode_uri_scount(db,uriinfo[i]));
    //printf(" count %ld ",wg_decode_uri_scount(db,uriinfo[i]));
    // add clause to occs list    
    tmp=(g->inkb);
#ifdef __EMSCRIPTEN__
    (g->inkb)=1; // use inkb allocation temporarily
#else
    // malloc allocation, except when building a shared KB (inkb 1): the
    // URI record stores the vector as an offset from the KB base, so the
    // vector must lie inside the KB segment to be valid in a -usekb process
    if (!tmp) (g->inkb)=0;
#endif
    //printf("\nbefore wg_decode_uri_occs i %d uriinfo[i] %ld\n",i,uriinfo[i]);
    occs=wg_decode_uri_occs(db,uriinfo[i]);
    //printf("\nwg_decode_uri_occs gave occs %ld \n",(gint)occs);
    //printf("\nuriinfo[i] %ld decoded %ld\n",uriinfo[i],occs);      
    if (!occs) {
      // no occs so far      
      occs=wr_cvec_new(g,INITIAL_SINE_OCCVECLEN);
      if (!occs) {
        printf("\nfailed to alloc occs cvec while analyzing clause\n");
        (g->inkb)=1;
        return 1;
      } else {
        //printf("\nbefore occs1 occs %ld occs[0] %ld occs[1] %ld rpto(g,cl) %ld\n",(gint)occs,occs[0],occs[1],rpto(g,cl));
        occs=wr_cvec_push(g,occs,rpto(g,cl));
        //printf("\nafter occs1 occs %ld occs[0] %ld occs[1] %ld rpto(g,cl) %ld\n",(gint)occs,occs[0],occs[1],rpto(g,cl));
        if (!occs) {
          printf("\nfailed(1) to alloc occs after push cvec while analyzing clause\n");
          (g->inkb)=tmp;
          return 1;         
        }
        wg_set_uri_occs(db,uriinfo[i],occs);
      }  
      //printf("\nafter create occs[0] %ld occs[1] %ld\n",occs[0],occs[1]);
    } else {
      // add a new occ
      //printf("\nbefore occs2 occs %ld occs[0] %ld occs[1] %ld rpto(g,cl) %ld\n",(gint)occs,occs[0],occs[1],rpto(g,cl));
      occs=wr_cvec_push(g,occs,rpto(g,cl));
      //printf("\nafter occs2 occs %ld occs[0] %ld occs[1] %ld rpto(g,cl) %ld\n",(gint)occs,occs[0],occs[1],rpto(g,cl));     
      if (!occs) {
        printf("\nfailed(2) to alloc occs after push cvec while analyzing clause\n");
        (g->inkb)=tmp;
        return 1;
      } else {        
        wg_set_uri_occs(db,uriinfo[i],occs);
      }
    }
    // print occs elements
    //occs=wg_decode_uri_occs(db,uriinfo[i]);
    /*
    if (occs) {
      //printf("\noccs[0] %ld occs[1] %ld\n",occs[0],occs[1]);
      for(j=2;j<occs[1];j++) {
        printf("\n");
        wr_print_clause(g,rotp(g,occs[j]));
      }
      printf("\n");
    }
    */
    (g->inkb)=tmp;
  }
#endif  
  return 1;
}



int wr_analyze_term(glb* g, gint x, 
      int depth, int* size, int* maxdepth, int polarity, int haveextdb, int argpos) {
  void* db;
  gptr xptr;
  int i, start, end, j, urifound;  
  int w, dtype;
  gint ucount, ucountpos, ucountneg;
  int tmp_inkb;

#ifdef DEBUG
  wr_printf("wr_analyze_term called with x %d type %d depth %d size %d maxdepth %d argpos %d\n",
         x,wg_get_encoded_type(g->db,x),depth,*size,*maxdepth,argpos);
  wr_print_term(g,x);
  wr_printf("\n");
#endif
  if (!isdatarec(x)) {
    // now we have a simple value  
    (*size)++;
    if (!isvar(x)) {
      db=g->db;
      dtype=wg_get_encoded_type(db,x);
      
      if (dtype==WG_URITYPE && !haveextdb) {
#ifdef DEBUG                
        wr_printf("\nuri: ");
        wr_printf(" %s \n", wg_decode_unistr(db,x,WG_URITYPE));
#endif        
        ucount=wg_decode_uri_count(db,x);
        ucountpos=ucount >> URI_COUNT_POSCOUNT_SHIFT;        
        ucountneg=ucount & URI_COUNT_NEGCOUNT_MASK;     
        if (polarity) {
          ucountpos++;
          if (ucountpos>(1<<URI_COUNT_POSCOUNT_SHIFT)) ucountpos=(1<<URI_COUNT_POSCOUNT_SHIFT);
        } else {
          ucountneg++;
          if (ucountneg>URI_COUNT_NEGCOUNT_MASK) ucountneg=URI_COUNT_NEGCOUNT_MASK;
        }                  
        ucount=ucountpos << URI_COUNT_POSCOUNT_SHIFT;        
        ucount=ucount | ucountneg;
        wg_set_uri_count(db,x,ucount);
        // finding the most used constant
        if (argpos!=0) {
          if ((ucountpos+ucountneg)>(g->in_max_const_ucount)) {
            (g->in_max_const_ucount)=(ucountpos+ucountneg);
            (g->in_max_occ_const)=x;
#ifdef DEBUG                
            wr_printf("\nmax occ const occs %d : ",(g->in_max_const_ucount));
            wr_printf(" %s \n", wg_decode_unistr(db,(g->in_max_occ_const),WG_URITYPE));
#endif             
          }
        }
#ifdef REASONER_SINE      
        urifound=0;
        cvec uriinfo=(gptr)(g->tmp_uriinfo);
        for(j=2; j<uriinfo[1]; j++) {
          if (uriinfo[j]==x) {
            urifound=1;
            break;
          }
        }        
        if (!urifound) {         
          //printf("\nuriinfo1 %ld\n",(gint)uriinfo);
          //printf("\nbefore uriinfo %ld uriinfo[0] %ld uriinfo[1] %ld x %ld\n",(gint)uriinfo,uriinfo[0],uriinfo[1],x);
          tmp_inkb=(g->inkb);
          (g->inkb)=0;
          uriinfo=wr_cvec_push(g,uriinfo,x);
          (g->inkb)=tmp_inkb;
          //printf("\nafter uriinfo %ld uriinfo[0] %ld uriinfo[1] %ld x %ld\n",(gint)uriinfo,uriinfo[0],uriinfo[1],x);
          //printf("\nuriinfo2 %ld\n",(gint)uriinfo);
          //printf("\n(g->tmp_uriinfo) %ld\n",(gint)(g->tmp_uriinfo));
          //printf("\nrpto(g,uriinfo) %ld\n",(gint)(rpto(g,uriinfo)));
          (g->tmp_uriinfo)=uriinfo;
        }                
#endif        

      }
      
      return 10;
    }  
    // here x is a var    
    if (VARVAL_DIRECT(x,(g->varbanks))==UNASSIGNED) {
      // a new var 
      SETVAR(x,encode_smallint(1),g->varbanks,g->varstack,g->tmp_unify_vc);
      return 1;
    } else {
      // a var seen before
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
  if (depth>(*maxdepth)) *maxdepth=depth;
  for(i=start;i<end;i++) {
    if (!xptr[i]) return 0; // should not have 0 in args
    w=w+wr_analyze_term(g,xptr[i],depth,size,maxdepth,polarity,haveextdb,i-start);      
  }   
  return 1;
}  

// ======= get symbols of a clause ===========




int wr_analyze_sine(glb* g, void* db, void* child_db) {
  gint cell;
  gcell *cellptr;
  gptr rec;
  int n, k, i, j, s, tmpinkb, sine_k, uri_k, inuri_k; //, haveextdb=0;
  cvec uriinfo, cl_uriinfo, occs;
  gint uri, uri_id, inuri,scount; //  inuri_id
  gptr cl;
  int sine_maxk;
  gint sine_common;
  gint sine_g;
  int sine_maxtriggers, sine_maxcommon;
  float sine_tolerance;
  int common_found=0;
  int triggers=0;
  int usedn, common_n;
  gint maxcount;
  int weak_sine;


  //if ((g->sine_strat)==2) weak_sine=0;
  //else weak_sine=1;

  if ((g->sine_strat)==1) weak_sine=1;
  else weak_sine=0;

  //if (db!=child_db) haveextdb=1;
  //else haveextdb=0;
  
  //printf("\nwr_analyze_sine starts  (g->sine_strat) %d (g->sine_k_bytes) %ld \n",(g->sine_strat),(g->sine_k_bytes));
  if (!(g->sine_k_values) || !(g->sine_k_bytes)) {
    return 0;
  }  

  // setup
  memset((g->sine_k_values),0,(g->sine_k_bytes));
  memset((g->sine_uri_k_values),0,(g->sine_uri_k_bytes));
  tmpinkb=(g->inkb);
  (g->inkb)=0; // use malloc temporarily
  uriinfo=wr_cvec_new(g,INITIAL_URITMPVEC_LEN);
  cl_uriinfo=wr_cvec_new(g,INITIAL_URITMPVEC_LEN);

  // params
  sine_maxk=120; // should fit into char
  sine_common=4; // initial value: this and above are common, smaller number means more pure-common clauses
  sine_tolerance=2; // bigger number means more triggering
  sine_g=5; // bigger number means more triggering
  sine_maxtriggers=1000; // how many are allowed to be triggered

  // loop over all clauses
  /*
  n=0;
  cell=(dbmemsegh(child_db)->clauselist);
  while(0 && cell) {     
    cellptr=(gcell *) offsettoptr(child_db, cell);
    rec=offsettoptr(child_db,cellptr->car);
    uriinfo[1]=2; // initialize uriinfo
    wr_get_clause_symbols(g,rec,&uriinfo);   
    n++;
    cell=cellptr->cdr;
  }  
  */
  // loop over symbols

  cell=(dbmemsegh(child_db)->urilist); 
  n=0;
  usedn=0;
  maxcount=0;
  while(cell) {
    cellptr=(gcell *) offsettoptr(child_db, cell);
    //rec=offsettoptr(child_db,cellptr->car); 
    uri=cellptr->car;
    //wr_printf("\nn %d %s \n",n,wg_decode_unistr(child_db,uri,WG_URITYPE));
    scount=wg_decode_uri_scount(db,uri);
    if (scount>0) {
      //wr_print_term_otter(g,uri,100);          
      //printf(" scount: %ld\n",scount);
      if (scount>maxcount) maxcount=scount;
      usedn++;
    }  
    cell=cellptr->cdr;         
    n++;
  }   
  // update sine_common

  // originally was
  //if (maxcount<10) sine_common=(gint)(maxcount*0.6);
  //if (maxcount<50) sine_common=(gint)(maxcount*0.7);
  //else sine_common=10; // normal 10
  // ie
  //if (maxcount<50) sine_common=(gint)(maxcount*0.7);
  //else sine_common=10; // normal 10


  // trying for strong and weak 
  /*
  if (maxcount<10) sine_common=(gint)(maxcount*0.6);
  else if (maxcount<50) sine_common=(gint)(maxcount*0.7);
  else if (maxcount<1000) sine_common=10;
  else if (maxcount<10000) sine_common=100;
  //else sine_common=1000;
  else sine_common=1000; //(gint)(maxcount*0.9);
  */

  //else sine_common=1000; // normal 10
  //sine_common=10000000;


  if (weak_sine) {
    if (maxcount<50) sine_common=(gint)(maxcount*0.7);
    else sine_common=10; // normal 10

    sine_maxcommon=1000000;
  } else {
    if (maxcount<50) { sine_common=(gint)(maxcount*0.7); }   
    sine_common=10; 
    
    sine_maxcommon=(int)(n/10.0);
    if (sine_maxcommon>10000) { sine_maxcommon=10000; }
    else if (sine_maxcommon<10) { sine_maxcommon=10; }
  }

  if (g->print_sine) {
    printf("\nn: %d usedn: %d maxcount: %ld sine_common: %ld sine_maxcommon: %d\n",
          n,usedn,maxcount,sine_common,sine_maxcommon);
  }        

  // collect initial symbols from goal and set goal k to 1
  // also check commonness

  cell=(dbmemsegh(child_db)->clauselist);
  uriinfo[1]=2; // initialize uriinfo
  n=0;
  while(cell) {
    cellptr=(gcell *) offsettoptr(child_db, cell);
    rec=offsettoptr(child_db,cellptr->car); 
    //printf("\n clid %ld cl: ",wr_get_clid(g,rec));
    //wr_print_clause(g,rec);
    //printf("\n");
    if (wr_cl_is_goal(g, rec)) {
      //printf("clause is goal ");
      wr_set_cl_sine_k(g,rec,1);     
      wr_get_clause_symbols(g,rec,&uriinfo);       
    } else if (sine_common && sine_maxcommon>common_found) {
      // check if a fully common-symbol clause      
      if (wr_sine_check_trigger_cl(g,rec,1,sine_tolerance,sine_common)) {
        wr_set_cl_sine_k(g,rec,sine_maxk+1);
        common_found++;
      }
    }
    cell=cellptr->cdr;         
    n++;
  }

  // update sine_maxtriggers
  if (weak_sine) {
    sine_maxtriggers=1000000;
  } else {
    sine_maxtriggers=(int)(n/10.0);
    if (sine_maxtriggers>10000) sine_maxtriggers=10000;
    else if (sine_maxtriggers<10) sine_maxtriggers=10;
  }

  // update sine_tolerance and g

  //sine1:

  if (n<100) {
    sine_tolerance=3.5; // bigger number means more triggering
    sine_g=7;
  } else if (n<1000) {
    sine_tolerance=3; // bigger number means more triggering
    sine_g=6;
  } else if (n<10000) {
    sine_tolerance=2; // bigger number means more triggering
    sine_g=5;
  } else {
    sine_tolerance=1.5; // bigger number means more triggering
    sine_g=4;
  }

  //sine2:
  
  if (n<100) {
    sine_tolerance=4; // bigger number means more triggering
    sine_g=6;
  } else if (n<1000) {
    sine_tolerance=3.5; // bigger number means more triggering
    sine_g=5;
  } else if (n<10000) {
    sine_tolerance=2; // bigger number means more triggering
    sine_g=3;
  } else {
    sine_tolerance=1.5; // bigger number means more triggering
    sine_g=2;
  }

  //sine3:
  
  if (n<100) {
    sine_tolerance=2; // bigger number means more triggering
    sine_g=4;
  } else if (n<1000) {
    sine_tolerance=2.5; // bigger number means more triggering
    sine_g=3;
  } else if (n<10000) {
    sine_tolerance=1.5; // bigger number means more triggering
    sine_g=2;
  } else {
    sine_tolerance=1.5; // bigger number means more triggering
    sine_g=1;
  }

  //sine4:
  
  if (n<100) {
    sine_tolerance=4; // bigger number means more triggering
    sine_g=4;
  } else if (n<1000) {
    sine_tolerance=4; // bigger number means more triggering
    sine_g=3;
  } else if (n<10000) {
    sine_tolerance=4; // bigger number means more triggering
    sine_g=2;
  } else if (n<100000) {
    sine_tolerance=4; // bigger number means more triggering
    sine_g=1;
  } else {
    sine_tolerance=1.5;
    sine_g=1;
  }
  //if (n>100000) sine_tolerance=1.5; // large csrs with sine_g=1;


  if ((g->sine_strat)==3) {
     // experiment 12
    sine_maxtriggers=(int)(n/10.0);
    if (sine_maxtriggers>10000) sine_maxtriggers=10000;
    else if (sine_maxtriggers<10) sine_maxtriggers=10;
    sine_tolerance=4; // bigger number means more triggering
    sine_g=2;
  } else if ((g->sine_strat)==4) { 
  // experiment 13
    sine_maxtriggers=(int)(n/15.0);
    if (sine_maxtriggers>10000) sine_maxtriggers=10000;
    else if (sine_maxtriggers<10) sine_maxtriggers=10;
    sine_tolerance=2; // bigger number means more triggering
    sine_g=1;
  } else if ((g->sine_strat)==5) { 
    // experiment 14
    sine_maxtriggers=(int)(n/20.0);
    if (sine_maxtriggers>10000) sine_maxtriggers=1000;
    else if (sine_maxtriggers<10) sine_maxtriggers=10;
    sine_tolerance=1; // bigger number means more triggering
    sine_g=1;
  }

  // experiment ends

  //sine5:
  
  /*
  if (n<100) {
    sine_tolerance=4; // bigger number means more triggering
    sine_g=3;
  } else if (n<1000) {
    sine_tolerance=4; // bigger number means more triggering
    sine_g=2;
  } else if (n<10000) {
    sine_tolerance=2; // bigger number means more triggering
    sine_g=2;
  } else {
    sine_tolerance=2; // bigger number means more triggering
    sine_g=1;
  }
  */

  //sine6:
  /*
  if (n<100) {
    sine_tolerance=2; // bigger number means more triggering
    sine_g=2;
  } else if (n<1000) {
    sine_tolerance=1.5; // bigger number means more triggering
    sine_g=2;
  } else if (n<10000) {
    sine_tolerance=1.5; // bigger number means more triggering
    sine_g=1;
  } else {
    sine_tolerance=1.5; // bigger number means more triggering
    sine_g=1;
  }
  */
  if (g->print_sine) {
    printf("\nclauses %d sine_tolerance %f sine_g %ld\n",n,sine_tolerance,sine_g);
  }  

  // set the goal uri k-s to 1

  //printf("\n=== setting goal uri k-s to 1 ===\n");

  for(s=2;s<uriinfo[1];s++) {
    uri=uriinfo[s];
    uri_id=wg_decode_uri_id(db,uri);
    if (uri_id>=(g->sine_uri_k_bytes)) continue;
    wr_set_uri_sine_k(g,uri,1);

    //printf("\ngoal uri id %ld k %d ",uri_id,wr_get_uri_sine_k(g,uri));
    //wr_print_term_otter(g,uri,100);
    //printf("\n");       
  }

  // do the main sine loop

  k=1;
  int dummy=1;
  while(dummy<2) {
    dummy=2;
    //printf("\n=== outer loop k: %d starts ===\n",k);
    // loop over k-level uris 
    //printf("\nuriinfo[1]: %ld",uriinfo[1]);
    for(i=2;i<uriinfo[1];i++) {
      if (triggers>=sine_maxtriggers) break;
      uri=uriinfo[i];
      uri_id=wg_decode_uri_id(db,uri);
      uri_k=wr_get_uri_sine_k(g,uri);
      k=uri_k;
      if (k>sine_maxk) continue; // cannot fit into char
      scount=wg_decode_uri_scount(db,uri);

      //printf("\n -- start symbol loop for i: %d for k: %d scount: %ld with uri: --- \n",i,k,scount);
      //wr_print_term_otter(g,uri,100); 
      //printf("\n");
      
      occs=wg_decode_uri_occs(db,uri);
      if (!occs) continue;   
      //printf("\noccs[1]: %ld\n",occs[1]);
      // loop over all occs of the uri
      for(j=2;j<occs[1];j++) {
        //printf("\nocc j: %d ",j);
        cl=rotp(g,occs[j]);
        //printf("clid %ld k %d cl: ",wr_get_clid(g,cl),wr_get_cl_sine_k(g,cl));
        //wr_print_clause(g,cl);
        // if not set or bigger, set clause sine_k to k+1
        sine_k=wr_get_cl_sine_k(g,cl);
        if (!sine_k || sine_k>(k+1)) {
          // check if uri triggers          
          if ((scount>sine_g) && 
              (!wr_sine_check_trigger_cl(g,cl,scount,sine_tolerance,0)) ) {
            continue; 
          }  
          // triggered ok
          //printf("\nuri triggers cl!\n");
          wr_set_cl_sine_k(g,cl,k+1);
          triggers++;
          if (triggers>=sine_maxtriggers) break;
          // get this clause uris
          cl_uriinfo[1]=2;
          wr_get_clause_symbols(g,cl,&cl_uriinfo);
          //printf("\n- loop over uris in occ clause -");
          // loop over uris in the occ clause
          for(s=2;s<cl_uriinfo[1];s++) {
            inuri=cl_uriinfo[s];
            //inuri_id=wg_decode_uri_id(db,inuri);
            inuri_k=wr_get_uri_sine_k(g,inuri);
            //printf("\ninuri id %ld k %d inuri: ",inuri_id,inuri_k);
            //wr_print_term_otter(g,inuri,100);
            //printf("\n");                      
            if (!inuri_k || inuri_k>k+1) {
              // set inuri (uri in occurring clause) to the same k+1 as clause
              wr_set_uri_sine_k(g,inuri,k+1);
              // push uri to uri list to handle later              
              uriinfo=wr_cvec_push(g,uriinfo,inuri);             
              //printf("\n* inuri_k set to %d\n",wr_get_uri_sine_k(g,inuri));
            }
          }            
        }
      }
      //printf("\n");
    }
  }

  // show result
  if (g->print_sine) {
    printf("\n=== sine result ==== \n");
    printf("\ncommon: %d",common_found);
    printf("\ntriggers: %d\n",triggers);
  }  
  cell=(dbmemsegh(child_db)->clauselist); 
  n=0;
  usedn=0;
  common_n=0;
  while(cell) {
    cellptr=(gcell *) offsettoptr(child_db, cell);
    rec=offsettoptr(child_db,cellptr->car); 
    if (wr_get_cl_sine_k(g,rec)) usedn++;
    if (wr_get_cl_sine_k(g,rec)>=120) common_n++;
    /*
    printf("clid %ld k %d cl: ",wr_get_clid(g,rec),wr_get_cl_sine_k(g,rec));
    wr_print_clause(g,rec);    
    if (wr_cl_is_goal(g, rec)) {
      printf(" clause is goal ");            
    }
    printf("\n");
    */
    cell=cellptr->cdr;         
    n++;
  }
  if (g->print_sine) {
    printf("\nclauses %d used by sine %d of these common %d\n",n,usedn,common_n);
  }  
 
  // a run with a clause list of eq_unfold or flatten_goal (Reasoner/eqpreproc.c):
  // its new clauses take the values of the clauses they come from
  wr_eqp_sine_inherit(g,child_db);

  // final cleanup
  wr_vec_free(g,uriinfo);
  wr_vec_free(g,cl_uriinfo);
  (g->inkb)=tmpinkb;  

  //printf("\nwr_analyze_sine ends\n");
  //exit(0);  
  return 1;
}

/*
int wr_sine_uri_triggers_cl(glb* g, gint uri, gint scount, gptr cl, cvec cl_uriinfo) {    
  void* db=g->db;
  gint cluri,sc,minsc,urioccs;
  int i;

  minsc=100000000;
  for(i=2;i<cl_uriinfo[1];i++) {
    cluri=cl_uriinfo[i];
    sc=wg_decode_uri_scount(db,cluri);
    printf("\nsc %ld",sc)
    if (!sc) continue;
    if (sc>scount) return 0; // fails!
    if (sc<minsc) minsc=sc;
  }
  printf("scount %ld minsc %ld\n",scount,minsc);
  return 1;
}
*/

void wr_set_cl_sine_k(glb* g,gptr cl,int k) {
  gint clid;

  clid=wr_get_clid(g,cl);
  if (clid>=(g->sine_k_bytes)) return;
  (g->sine_k_values)[clid]=(char)k;
}

int wr_get_cl_sine_k(glb* g,gptr cl) {
  gint clid;

  clid=wr_get_clid(g,cl);
  if (clid>=(g->sine_k_bytes)) return 0;
  return (int)((g->sine_k_values)[clid]);
}

void wr_set_uri_sine_k(glb* g,gint uri,int k) {
  gint id;

  id=wg_decode_uri_id(g->db,uri);
  if (id>=(g->sine_uri_k_bytes)) return;
  (g->sine_uri_k_values)[id]=(char)k;
}

int wr_get_uri_sine_k(glb* g,gint uri) {
  gint id;

  id=wg_decode_uri_id(g->db,uri);
  if (id>=(g->sine_uri_k_bytes)) return 100;
  return (int)((g->sine_uri_k_values)[id]);
}


/*

for initialization do 
  uriinfo[1]=2; // initialize  
before calling  


*/


void wr_get_clause_symbols(glb* g, gptr cl, cvec* uriinfo) {
  void* db=g->db;
  int i, len;
  gint atom=0;   
  //gint uri;

  //printf("\nwr_get_clause_symbols called for \n");
  //wr_print_clause(g,cl); 
  //printf("\n");

  if (wg_rec_is_fact_clause(db,cl)) {   
    wr_get_term_symbols(g,pto(db,cl),uriinfo);
  } else if (wg_rec_is_rule_clause(db,cl)) {      
    len=wg_count_clause_atoms(db, cl);
    for(i=0; i<len; i++) {    
      atom=wg_get_rule_clause_atom(db,cl,i);     
      wr_get_term_symbols(g,atom,uriinfo);            
    }
  }
  /*
  for(i=2;i<(*uriinfo)[1];i++) {
    uri=(*uriinfo)[i];
    printf("\nuri: ");    
    wr_print_term_otter(g,uri,100); 
    printf("\nid %ld scount %ld",wg_decode_uri_id(db,uri),wg_decode_uri_scount(db,uri));     
  }
  */
  return;
}



void wr_get_term_symbols(glb* g, gint x, cvec* uriinfo) {
  void* db;
  gptr xptr;
  int i, start, end, j;
  gint dtype;
  cvec uinfo;

  if (!isdatarec(x)) {
    // now we have a simple value   
    if (isvar(x)) return;      
    db=g->db;
    dtype=wg_get_encoded_type(db,x);      
    if (dtype!=WG_URITYPE) return;    
#ifdef DEBUG                
    wr_printf("\nuri: ");
    wr_printf(" %s \n", wg_decode_unistr(db,x,WG_URITYPE));
#endif                     
    uinfo = *uriinfo;
    for(j=2; j<uinfo[1]; j++) {
      if (uinfo[j]==x) {
        return;
      }
    }        
    uinfo=wr_cvec_push(g,uinfo,x);
    if (uinfo!=*uriinfo) *uriinfo=uinfo;                 
    return;    
  }   
  // now we have a datarec
  db=g->db;
  xptr=decode_record(db,x);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,xptr);
  for(i=start;i<end;i++) {
    if (!xptr[i]) return; // should not have 0 in args
    wr_get_term_symbols(g,xptr[i],uriinfo);
  }   
  return;
}


int wr_sine_check_trigger_cl(glb* g, gptr cl, gint scount, float tolerance, gint common) {
  void* db=g->db;
  int i, len;
  gint atom=0;   

  //printf("\nwr_sine_check_trigger_cl called for \n");
  //wr_print_clause(g,cl); 
  //printf("\n");

  if (wg_rec_is_fact_clause(db,cl)) {   
    return wr_sine_check_trigger_term(g,pto(db,cl),scount,tolerance,common);
  } else if (wg_rec_is_rule_clause(db,cl)) {      
    len=wg_count_clause_atoms(db, cl);
    for(i=0; i<len; i++) {    
      atom=wg_get_rule_clause_atom(db,cl,i);     
      if (!wr_sine_check_trigger_term(g,atom,scount,tolerance,common)) return 0;            
    }
  }
  return 1;  
}



int wr_sine_check_trigger_term(glb* g, gint x, gint scount, float tolerance, gint common) {
  void* db;
  gptr xptr;
  int i, start, end;
  gint dtype,sc;

  if (!isdatarec(x)) {
    // now we have a simple value   
    if (isvar(x)) return 1;      
    db=g->db;
    dtype=wg_get_encoded_type(db,x);      
    if (dtype!=WG_URITYPE) return 1;    
#ifdef DEBUG                
    wr_printf("\nuri: ");
    wr_printf(" %s \n", wg_decode_unistr(db,x,WG_URITYPE));
#endif        
    sc=wg_decode_uri_scount(db,x);
    if (common) {
      // commonness criteria
      if (sc<common) return 0;
      else return 1;
    } else {
      // normal sine
      if (scount>(sc*tolerance)) return 0;                    
      else return 1;    
    }  
  }   
  // now we have a datarec
  db=g->db;
  xptr=decode_record(db,x);
  start=wr_term_unify_startpos(g);
  end=wr_term_unify_endpos(g,xptr);
  for(i=start;i<end;i++) {
    if (!xptr[i]) return 0; // should not have 0 in args
    if (!wr_sine_check_trigger_term(g,xptr[i],scount,tolerance,common)) return 0;   
  }   
  return 1;
}


// ====== make auto guide ====================

/*

very large over 50000

small and medium almost-pure-uniteq

small horn under 100

small non-horn under 100

medium horn up to 1000

all the rest



------

a really large part is goal or assumptions

----------

contains eq or not?

neg or unit or both?

several types of query or not?

minimal sensible length and depth limit?

query preference handling:

   - nr 1 handles assumptions and goals as-is: always use
   - if no non-external axioms or no positive unit goals, nr 2 is useless
   - if no assumptions and no non-negative goal clauses, nr 3 is useless

     if ((g->cl_pick_queue_strategy)==2) {
      // make non-included axioms assumptions and positive conjecture part assumptions
      if (decprior==WR_HISTORY_GOAL_ROLENR && wr_is_positive_unit_cl(g,cl)) 
        decprior=WR_HISTORY_ASSUMPTION_ROLENR;        
      else if (decprior==WR_HISTORY_AXIOM_ROLENR) // && (g->parse_is_included_file))
        decprior=WR_HISTORY_ASSUMPTION_ROLENR;       
    } else if ((g->cl_pick_queue_strategy)==3) {
      // only fully negative clauses of goal made goal and no assumptions (ie made axioms)
      if (decprior==WR_HISTORY_GOAL_ROLENR && !wr_is_negative_cl(g,cl))
        decprior=WR_HISTORY_AXIOM_ROLENR;  
      else if (decprior==WR_HISTORY_ASSUMPTION_ROLENR)  
        decprior=WR_HISTORY_AXIOM_ROLENR; // !! had no effect before
    } else if ((g->cl_pick_queue_strategy)==4) {
      // everything in one, axiom queue, regardless of polarity or role
      decprior=WR_HISTORY_AXIOM_ROLENR;   
    }   

*/

// passed guideparam is 1 iff LTBSPECIAL

/* the key ground_block (read from -addkeys in Reasoner/rmain.c before the
   schedule is made; default 1 there): 1 puts a block of runs with
   propositional methods into the automatic schedule after the runs of 1 s,
   with 5 s per run; 0 leaves it out; 2 (a test form) makes a schedule of the
   block alone. Not with the schedule of the LTB mode, and not with a shared KB
   (a check run reads the clause list of one database). */
int wr_ground_block=0;
/* 1 when the block has a run that checks the input clauses (ground_check_run):
   then the input clauses are copied before the forks (Reasoner/rmain.c) */
int wr_ground_block_has_check=0;

/* the run that grounds with all constants in stages: only when the estimated
   full grounding is at most this many ground clauses, which is also its cap */
#define GROUND_BLOCK_STAGES_CAP 3000000

/* the limit of each run of the block, in tenths of a second */
#define GROUND_BLOCK_DSECS 50

/* the runs of the block, by the class of the problem: eq, ueq as the schedule
   builder decides them; nofun: no clause has a function symbol of arity 1 or more (Skolem
   functions included). A check run (ground_check_run) makes the check of the
   input clauses in its own time and no search. */
static int make_ground_block(glb* g, char* buf, int pos, int eq, int ueq) {
  int dsecs=GROUND_BLOCK_DSECS;
  int nofun=((g->sin_max_depth)<=1);
  char check[400];
  const char* cvc="\"ground_match\":5, \"ground_trig_noskolem\":1, \"ground_trig_order\":1, \"ground_seed_ground_only\":1, \"ground_eq_res\":1";
  sprintf(check,"\"max_dseconds\":%d, \"strategy\":[\"negative_pref\"], \"query_preference\":0, "
    "\"ground_check_run\":1, \"ground_sat\":20, \"ground_sat_input_ms\":%d, \"ground_sat_input_only\":1, "
    "\"ground_cc\":1, \"ground_const_order\":\"freq_question_assumption_rest\"",dsecs,dsecs*100);
  if (ueq) {
    // unit equality: the cvc5-style check from the ground clauses, then trigger
    // matching modulo the classes of the closure from one instance of every
    // clause; both with 1000 instances per clause and round
    pos+=sprintf(buf+pos,"{%s, %s, \"ground_inst_cap\":1000},\n",check,cvc);
    pos+=sprintf(buf+pos,"{%s, \"ground_match\":5, \"ground_inst_cap\":1000},\n",check);
    wr_ground_block_has_check=1;
  } else if (nofun) {
    // no function symbols: the cvc5-style check; the grounding over the
    // reachable atoms; the grounding with all constants in stages when the
    // full grounding fits under the cap; without equality also Inst-Gen with
    // dismatching constraints
    long size=wr_ground_full_size(g,GROUND_BLOCK_STAGES_CAP);
    pos+=sprintf(buf+pos,"{%s, %s},\n",check,cvc);
    pos+=sprintf(buf+pos,"{%s, \"ground_match\":7, \"ground_sat_clauses\":%d, \"ground_sat_max_len\":1000},\n",
      check,GROUND_BLOCK_STAGES_CAP);
    wr_ground_block_has_check=1;
    if (size>=0 && size<=GROUND_BLOCK_STAGES_CAP)
      pos+=sprintf(buf+pos,"{%s, \"ground_stages\":1, \"ground_sat_clauses\":%d, \"ground_sat_max_len\":1000},\n",
        check,GROUND_BLOCK_STAGES_CAP);
    if (!eq)
      pos+=sprintf(buf+pos,"{\"max_dseconds\":%d, \"strategy\":[\"negative_pref\"], \"ground_sat\":20, "
        "\"instgen\":3, \"instgen_dismatch\":1, \"instgen_group\":1, \"instgen_drop_replaced\":1},\n",dsecs);
  } else if (eq) {
    // equality with function symbols: the cvc5-style check with 64 and with 1000
    // instances per clause and round, then with the wider trigger rules, then
    // with 64 and the input clauses read from the end of the clause list
    pos+=sprintf(buf+pos,"{%s, %s},\n",check,cvc);
    pos+=sprintf(buf+pos,"{%s, %s, \"ground_inst_cap\":1000},\n",check,cvc);
    pos+=sprintf(buf+pos,"{%s, \"ground_match\":5, \"ground_trig_noskolem\":2, \"ground_trig_multi\":1, "
      "\"ground_trig_order\":1, \"ground_seed_ground_only\":1, \"ground_eq_res\":1},\n",check);
    pos+=sprintf(buf+pos,"{%s, %s, \"ground_check_reverse\":1},\n",check,cvc);
    wr_ground_block_has_check=1;
  }
  // no equality with function symbols: no block
  return pos;
}

static int append_selection_run(char* buf, int pos, int dsecs, const char* selector,
                                const char* strategy, int query_preference, const char* extra) {
  return pos+sprintf(buf+pos,
    "{\"max_dseconds\":%d,\"literal_selection\":\"%s\",\"strategy\":[\"%s\"],\"query_preference\":%d%s},\n",
    dsecs,selector,strategy,query_preference,extra);
}

/* The short selection runs use the number of input clauses after clausification. */
static int make_selection_block(char* buf, int pos, int dsecs, int probsize, int eq) {
  if (probsize>=1000) return pos;
  if (dsecs==50 && eq && probsize<100)
    return append_selection_run(buf,pos,dsecs,"best_negative","negative_pref",1,"");
  if (dsecs!=1 && dsecs!=10) return pos;

  if (eq) {
    pos=append_selection_run(buf,pos,dsecs,"best_negative","negative_pref",1,"");
    pos=append_selection_run(buf,pos,dsecs,"best_negative","positive_pref",0,",\"length_penalty\":100");
    pos=append_selection_run(buf,pos,dsecs,"best_negative","negative_pref",1,",\"sine\":5");
    pos=append_selection_run(buf,pos,dsecs,"complex_horn","query_focus",1,
                             ",\"weight_select_ratio\":30,\"depth_penalty\":100");
    pos=append_selection_run(buf,pos,dsecs,"best_negative","query_focus",2,",\"sine\":1");
    pos=append_selection_run(buf,pos,dsecs,"best_negative","query_focus",2,"");
  } else {
    pos=append_selection_run(buf,pos,dsecs,"first_negative","unit",0,
                             ",\"repeat_var_weight\":1,\"depth_penalty\":100");
    pos=append_selection_run(buf,pos,dsecs,"first_negative","max_ground_weight",0,"");
    pos=append_selection_run(buf,pos,dsecs,"first_negative","query_focus",1,"");
    pos=append_selection_run(buf,pos,dsecs,"best_negative","unit",0,"");
    if (probsize<100)
      pos=append_selection_run(buf,pos,dsecs,"first_negative","unit",0,
                               ",\"var_weight\":1,\"repeat_var_weight\":1,\"depth_penalty\":100");
  }
  return pos;
}

/* Additional ordinary first-order runs apply to every input size. */
static int append_short_selection_runs(char* buf, int pos, int dsecs, int eq) {
  if (!eq) {
    if (dsecs==1) return append_selection_run(buf,pos,dsecs,"fewest_inferences","negative_pref",1,"");
    return pos;
  }
  if (dsecs!=1 && dsecs!=10 && dsecs!=50) return pos;

  if (dsecs==1) {
    pos=append_selection_run(buf,pos,dsecs,"fewest_inferences","negative_pref",2,",\"depth_penalty\":50");
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\":%d,\"literal_selection\":\"fewest_inferences\","
      "\"strategy\":[\"negative_pref\",\"hornpref\",\"max_weight\"],\"query_preference\":0,"
      "\"length_penalty\":100,\"depth_penalty\":100,\"max_depth\":2},\n",dsecs);
  }
  pos+=sprintf(buf+pos,
    "{\"max_dseconds\":%d,\"literal_selection\":\"single_best\","
    "\"strategy\":[\"negative_pref\",\"prohibit_nested_para\",\"prohibit_unordered_para\","
    "\"prohibit_deep_para\"],\"query_preference\":0},\n",dsecs);
  pos=append_selection_run(buf,pos,dsecs,"fewest_inferences","negative_pref",0,
                           ",\"weight_select_ratio\":100,\"depth_penalty\":100,\"length_penalty\":100");
  if (dsecs!=50) {
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\":%d,\"literal_selection\":\"single_best\","
      "\"strategy\":[\"query_focus\",\"prohibit_nested_para\"],\"query_preference\":1,"
      "\"weight_select_ratio\":100,\"var_weight\":70,\"repeat_var_weight\":70,\"length_penalty\":100},\n",dsecs);
  }
  pos=append_selection_run(buf,pos,dsecs,"fewest_inferences","negative_pref",1,"");
  return append_selection_run(buf,pos,dsecs,"single_best","negative_pref",0,"");
}

char* make_auto_guide(glb* g, glb* kb_g, int guideparam) { 
  void* db=g->db;
  char *buf=NULL,*pref; 
  int i,j,pos,iterations=5,dsecs,runs_start=0,bufsize;
  int special_pos=-1;
  int probsize,eq,ueq,depth,length,size; //,bigratio;
  int iteration, queryok=1, qp1ok=1, qp2ok=1, qp3ok=1, sineok=1; // query preference strats default ok
  int tmp;

  if (kb_g &&  !(g->outfilename)) {
    //wr_printf("\nglobal stats:\n");
    //wr_show_in_stats(kb_g);
  }   
  make_sum_input_stats(g,kb_g);
  if (!(g->outfilename) && guideparam!=1 && ((dbmemsegh(db)->printlevel)>12)) {
    wr_show_in_summed_stats(g);
  }  
  probsize=(g->sin_clause_count);
  if ((g->sin_poseq_clause_count)+(g->sin_negeq_clause_count)) {
    // equality present
    eq=1;  
  } else {
    // no equality
    eq=0;  
  }
  if (!(g->sin_axiom_count) &&
      ((g->sin_goal_count)==1 ||
       !(g->sin_posunit_goal_count))) {
    // query pref 2 is useless
    qp2ok=0;
  }
  if (!(g->sin_assumption_count) && 
       ((g->sin_goal_count)==1 ||
        (g->sin_goal_count)==(g->sin_neg_goal_count))) {
    // query pref 3 is useless
    qp3ok=0;
  } 
  tmp=(g->sin_goal_count)+(g->sin_assumption_count);
  if ( (g->sin_goal_count)*3 > (g->in_clause_count)*2) {
    // huge goal, default query pref is useless
    qp1ok=0;
  }
  if ( tmp*3 > (g->in_clause_count)*2) {
    // huge goal+assumptions, default query pref + assumption-rich is useless     
    qp2ok=0;
  }

  //(dbmemsegh(db)->printlevel)=12;

  /* At most 29 additional literal-selection entries across all time slices. */
  /* 16384 more for the keys and runs of eqpre_auto, 16384 more for the runs of lpo_auto,
     32768 more for the keys of lpo_auto on every run with 50 input clauses or more,
     16384 more for the keys and runs of back_demod_auto,
     16384 more for the runs of sine_auto, 4096 more for the runs of long_auto and gj_auto,
     8192 more for the runs of eqw_auto (21 runs) */
  bufsize=(wr_ground_block ? 60000 : 50000)+8192+16384+16384+32768+16384+16384+4096+8192+8*AVATAR_RUNS_MAXTEXT;
  buf=(char*)wr_malloc(g,bufsize);
  //buf=(char*)wr_malloc(g,5000000);

  gint min_strat_timeloop_nr=0, max_strat_timeloop_nr=1000;
  // normal "\"print_level\": 15,\n"
  if (guideparam==1) {    
    pref="{\n"
        "\"print\":1,\n"
        "\"print_level\": 10,\n";            
    min_strat_timeloop_nr=(dbmemsegh(db)->min_strat_timeloop_nr);
    max_strat_timeloop_nr=(dbmemsegh(db)->max_strat_timeloop_nr); 
    //printf("\nminloopi %ld  maxloopi %ld\n",min_strat_timeloop_nr,max_strat_timeloop_nr);   
  } else if (dbmemsegh(db)->tptp) {
    pref="{\n"
        "\"print\":1,\n"
        "\"print_level\": %d,\n"
        "\"max_size\": 0,\n"
        "\"max_depth\": 0,\n"
        "\"max_length\": 0,\n"
        "\"max_dseconds\": 0,\n";  
  } else {
    pref="{\n"
        "\"print\":1,\n"
        "\"print_level\": %d,\n"
        "\"max_size\": 0,\n"
        "\"max_depth\": 0,\n"
        "\"max_length\": 0,\n"
        "\"max_dseconds\": 0,\n";  
  }  
  pos=sprintf(buf,pref,(dbmemsegh(db)->printlevel));
  if (!eq) {
    pos+=sprintf(buf+pos,"\"equality\":0,\n");
  }
  pos+=sprintf(buf+pos,"\"runs\":[\n");
  runs_start=pos; // the block alone of a class without a block has no run
  
  /*
  (g->sin_clause_count)=5001;
  qp1ok=1; 
  qp2ok=1; 
  qp3ok=1;
  eq=1;
  */  

  if ((g->sin_clause_count)>500000) {
    // very large
    dsecs=50;
  } else {
    dsecs=1;
  }
  depth=2;
  length=(g->sin_min_length);
  size=3;
  if ((g->sin_clause_count)>50) sineok=1;
  else sineok=0;

  //smallratio=2;
  //bigratio=20;
  //if (guideparam==1) iterations=1;

  if ((g->sin_clause_count)==(g->sin_unit_clause_count) &&
        (g->sin_clause_count)==(g->sin_poseq_clause_count)+(g->sin_negeq_clause_count) )
    ueq=1;
  else
    ueq=0;    

  int ordinary_fo=!ueq && !kb_g && guideparam!=1;
  /* the key eqpre_auto (Reasoner/eqpreproc.c): eq_unfold and flatten_goal as
     run keys, only with equality, without arithmetic, without a kb, not in the
     LTB mode. Unit equality: eq_unfold 2 on every run; when a goal clause has
     a ground compound subterm also flatten_goal 2 by the input clause count
     (make_guide). Other problems with equality and under 50 input clauses:
     flatten_goal 1 on every run of the iteration when a goal clause has a
     ground compound subterm. Nothing for 50 clauses and more. */
  int eqpre=0, eqpre_feq=0;
  if (wr_eqpre_auto && eq && !kb_g && guideparam!=1 && !wr_cnf_has_arith(g,db)) {
    int has_flat=wr_eqp_has_flat_cand(g,db);
    if (ueq) {
      if (!has_flat) eqpre=EQPRE_UEQ_UNFOLD;
      else if (probsize<=5) eqpre=EQPRE_UEQ_SMALL;
      else if (probsize<=15) eqpre=EQPRE_UEQ_MEDIUM;
      else eqpre=EQPRE_UEQ_LARGE;
    } else if (probsize<50 && has_flat) {
      eqpre_feq=1;
    }
  }
  /* the key lpo_auto (Reasoner/makeguide.c): runs with the term ordering LPO,
     only with equality, without a kb, not in the LTB mode, not with the
     ground block alone */
  int lpo=(wr_lpo_auto && eq && !kb_g && guideparam!=1 && wr_ground_block!=2);
  /* the key back_demod_auto (Reasoner/makeguide.c): unit equality only, without
     a kb, not in the LTB mode, not with the ground block alone */
  int bd=((wr_back_demod_auto && ueq && !kb_g && guideparam!=1 && wr_ground_block!=2) ? wr_back_demod_auto : 0);
  /* the key sine_auto (Reasoner/makeguide.c): non-unit-equality with 50 input
     clauses or more, without a kb, not in the LTB mode, not with the ground
     block alone */
  int sine_auto=(wr_sine_auto && !ueq && !kb_g && guideparam!=1 && wr_ground_block!=2 && probsize>=50);
  /* the keys long_auto and gj_auto (Reasoner/makeguide.c): unit equality only,
     without a kb, not in the LTB mode, not with the ground block alone; gj_auto
     only for an input with a commutativity axiom. The count of these axioms is
     printed with the schedule (also for other problems) */
  int ueqauto=(ueq && !kb_g && guideparam!=1 && wr_ground_block!=2);
  int commprint=(!(g->outfilename) && guideparam!=1 && ((dbmemsegh(db)->printlevel)>12));
  int comm=((commprint || (wr_gj_auto && ueqauto)) ? wr_cnf_comm_count(g,db) : 0);
  int longrun=(wr_long_auto && ueqauto);
  int gjrun=(wr_gj_auto && ueqauto && comm>0);
  int eqwrun=(wr_eqw_auto && ueqauto); // the key eqw_auto (Reasoner/makeguide.c), on by default
  int urr_auto=wr_urr_auto && eq && ordinary_fo && wr_ground_block!=2 &&
    !g->sin_answer_clause_count && g->sin_unit_clause_count>0 && g->sin_max_length>=2;
  for(i=0;i<iterations;i++) { 
    if (i<min_strat_timeloop_nr) goto BLOCKEND;
    if (i>max_strat_timeloop_nr) break;
    // start of a block
    //printf("\nstrat timeloop %d starts\n",i);
    iteration=i+1;  

    if (!(wr_ground_block==2 && guideparam!=1 && !kb_g)) {
      /* Very large inputs start the main templates at 5 s. */
      if (ordinary_fo && i==0 && dsecs==50) {
        pos=append_short_selection_runs(buf,pos,1,eq);
        pos=append_short_selection_runs(buf,pos,10,eq);
      }
      if (urr_auto && i<2) pos=make_guide_urr(buf,pos,bufsize,iteration,probsize);
      // the key eqw_auto: runs at the time limit of the iteration before its other
      // runs, each up to its own largest limit (Reasoner/makeguide.h)
      if (eqwrun && dsecs<=EQW_AUTO_MAX_DSECS) pos=make_guide_eqw_ueq(buf,pos,bufsize,dsecs);
      int itstart=pos;
      pos=make_guide(buf,pos,bufsize,iteration,dsecs,probsize,eq,ueq,queryok,qp1ok,qp2ok,qp3ok,sineok,eqpre,lpo,bd,sine_auto,longrun,gjrun);
      if (!ueq && !kb_g) {
        int selstart=pos;
        pos=make_selection_block(buf,pos,dsecs,probsize,eq);
        if (ordinary_fo) pos=append_short_selection_runs(buf,pos,dsecs,eq);
        // the key lpo_auto, 50 input clauses or more: these runs also have LPO with arity
        if (lpo && probsize>=50) pos=make_guide_add_keys(buf,selstart,pos,bufsize,LPO_AUTO_FEQ_LARGE_KEYS);
      }
      if (eqpre_feq) pos=make_guide_add_keys(buf,itstart,pos,bufsize,", \"flatten_goal\": 1");
      // the avatar and SInE runs (Reasoner/makeguide.h), at the end of the block
      if (ordinary_fo) pos=make_guide_avatar(buf,pos,bufsize,dsecs,probsize,eq);
    }
    // the special block (Reasoner/makeguide.h) starts after the 1 s block
    if (iteration==2) special_pos=pos;
    // the key ground_block: the block of propositional methods after the runs of
    // the second iteration (1 s per run)
    if (wr_ground_block && guideparam!=1 && !kb_g && iteration==2) pos=make_ground_block(g,buf,pos,eq,ueq);

    //pos+=sprintf(buf+pos, "{\"max_dseconds\":%d, \"strategy\":[\"negative_pref\"], \"query_preference\":0},\n",1);
    //pos+=sprintf(buf+pos, "{\"max_dseconds\":%d, \"strategy\":[\"unit\"], \"query_preference\":0},\n",1);
    //i=iterations;

BLOCKEND:

    //printf("\nat iteration end %d buf: \n%s\n",i,buf);

    // end of one block
    if (i<iterations-1) {
      pos+=sprintf(buf+pos,"\n");      
    }
    // limit mods
    if (i==0) {
      dsecs=dsecs*10;      
    } else {
      dsecs=dsecs*5;
      if (((g->in_max_depth)>1) && (g->sin_max_depth)>1) {
        depth=depth+1;
      } 
      length=length+1; 
      size=size*2;
    }  
  }

  // the special block (Reasoner/makeguide.h): its stages for this input and the
  // number of the first run after the 1 s block (each run is one line)
  wr_special_stages=0;
  wr_special_start_run=-1;
  if (wr_special_block && ordinary_fo && !kb_g && guideparam!=1 && special_pos>=0) {
    wr_special_stages=make_guide_special_stages(probsize,eq,wr_special_block==2);
    if (wr_special_stages) {
      int k, nr=0;
      for(k=runs_start;k<special_pos;k++) if (buf[k]=='{' && (k==runs_start || buf[k-1]=='\n')) nr++;
      wr_special_start_run=nr;
    }
    if ((dbmemsegh(db)->printlevel)>15)
      printf("%% special block: stages %d, first run after the 1 s block %d\n",wr_special_stages,wr_special_start_run);
  }
  // overwrite last comma
  for(j=pos;j>runs_start;j--) {
    if (*(buf+j)==',') {
      *(buf+j)=' ';
      break;
    }
  }
  pos+=sprintf(buf+pos,"\n]}\n");  
  //printf("\nbuf: \n%s\n",buf);
  //exit(0);
  
  if (!(g->outfilename) && guideparam!=1 && ((dbmemsegh(db)->printlevel)>12)) {
    wr_printf("\ncommutativity axioms: %d\n",comm);
    wr_printf("\nauto guide:\n-----------\n%s\n",buf);
  }     

  //guide=wr_parse_guide_str(buf);
  //printf("Using default strategy.");
  return buf;
}

void make_sum_input_stats(glb* g, glb* kb_g) {
  float s1,s2;
 
  (g->sin_clause_count)=(g->in_clause_count);
  (g->sin_has_nonground_arithmetic)=(g->in_has_nonground_arithmetic);
  (g->sin_rule_clause_count)=(g->in_rule_clause_count);
  (g->sin_fact_clause_count)=(g->in_fact_clause_count);
  (g->sin_answer_clause_count)=(g->in_answer_clause_count);
  (g->sin_ground_clause_count)=(g->in_ground_clause_count);
  (g->sin_unit_clause_count)=(g->in_unit_clause_count);
  (g->sin_horn_clause_count)=(g->in_horn_clause_count);
  (g->sin_pos_clause_count)=(g->in_pos_clause_count);
  (g->sin_neg_clause_count)=(g->in_neg_clause_count);
  (g->sin_poseq_clause_count)=(g->in_poseq_clause_count);
  (g->sin_negeq_clause_count)=(g->in_negeq_clause_count);
  (g->sin_unitposeq_clause_count)=(g->in_unitposeq_clause_count);
  (g->sin_chain_clause_count)=(g->in_chain_clause_count);
  (g->sin_min_length)=(g->in_min_length);
  (g->sin_max_length)=(g->in_max_length);
  (g->sin_min_depth)=(g->in_min_depth);
  (g->sin_max_depth)=(g->in_max_depth);
  (g->sin_min_size)=(g->in_min_size);
  (g->sin_max_size)=(g->in_max_size);
  (g->sin_min_vars)=(g->in_min_vars);
  (g->sin_max_vars)=(g->in_max_vars);
  (g->sin_average_length)=(g->in_average_length);
  (g->sin_average_depth)=(g->in_average_depth);
  (g->sin_predicate_count)=(g->in_predicate_count);
  (g->sin_funsymb_count)=(g->in_funsymb_count);
  (g->sin_extaxiom_count)=(g->in_extaxiom_count);
  (g->sin_axiom_count)=(g->in_axiom_count);
  (g->sin_assumption_count)=(g->in_assumption_count);
  (g->sin_goal_count)=(g->in_goal_count);
  (g->sin_neg_goal_count)=(g->in_neg_goal_count);
  (g->sin_pos_goal_count)=(g->in_pos_goal_count);
  (g->sin_posunit_goal_count)=(g->in_posunit_goal_count);
  if ((g->in_max_const_ucount)>(g->sin_max_const_ucount)) {
    (g->sin_max_const_ucount)=(g->in_max_const_ucount);
    (g->sin_max_occ_const)=(g->in_max_occ_const);
  } 

  if (kb_g) {

    if (kb_g->in_has_fof) (g->in_has_fof)=1;
    if (kb_g->in_has_nonground_arithmetic) (g->sin_has_nonground_arithmetic)=1;

    (g->sin_clause_count)+=(kb_g->in_clause_count);
    (g->sin_rule_clause_count)+=(kb_g->in_rule_clause_count);
    (g->sin_fact_clause_count)+=(kb_g->in_fact_clause_count);
    (g->sin_answer_clause_count)+=(kb_g->in_answer_clause_count);
    (g->sin_ground_clause_count)+=(kb_g->in_ground_clause_count);
    (g->sin_unit_clause_count)+=(kb_g->in_unit_clause_count);
    (g->sin_horn_clause_count)+=(kb_g->in_horn_clause_count);
    (g->sin_pos_clause_count)+=(kb_g->in_pos_clause_count);
    (g->sin_neg_clause_count)+=(kb_g->in_neg_clause_count);
    (g->sin_poseq_clause_count)+=(kb_g->in_poseq_clause_count);
    (g->sin_negeq_clause_count)+=(kb_g->in_negeq_clause_count);
    (g->sin_unitposeq_clause_count)+=(kb_g->in_unitposeq_clause_count);
    (g->sin_chain_clause_count)+=(kb_g->in_chain_clause_count);
    if ((kb_g->in_min_length)<(g->sin_min_length))
      (g->sin_min_length)=(kb_g->in_min_length);
    if ((kb_g->in_max_length)>(g->sin_max_length))  
      (g->sin_max_length)=(kb_g->in_max_length);
    if ((kb_g->in_min_depth)<(g->sin_min_depth))  
      (g->sin_min_depth)=(kb_g->in_min_depth);
    if ((kb_g->in_max_depth)>(g->sin_max_depth))  
      (g->sin_max_depth)=(kb_g->in_max_depth);
    if ((kb_g->in_min_size)<(g->sin_min_size))  
      (g->sin_min_size)=(kb_g->in_min_size);
    if ((kb_g->in_max_size)>(g->sin_max_size))  
      (g->sin_max_size)=(kb_g->in_max_size);
    if ((kb_g->in_min_vars)<(g->sin_min_vars))  
      (g->sin_min_vars)=(kb_g->in_min_vars);
    if ((kb_g->in_max_vars)>(g->sin_max_vars))  
      (g->sin_max_vars)=(kb_g->in_max_vars);

    s1=((g->in_clause_count)/((g->in_clause_count)+(kb_g->in_clause_count)))*
       (g->in_average_length);
    s2=((kb_g->in_clause_count)/((g->in_clause_count)+(kb_g->in_clause_count)))*
       (kb_g->in_average_length);   
    (g->sin_average_length)=s1+s2;

    s1=((g->in_clause_count)/((g->in_clause_count)+(kb_g->in_clause_count)))*
       (g->in_average_depth);
    s2=((kb_g->in_clause_count)/((g->in_clause_count)+(kb_g->in_clause_count)))*
       (kb_g->in_average_depth);  
    (g->sin_average_depth)=s1+s2;

    (g->sin_predicate_count)=(kb_g->in_predicate_count); // estimate, assuming kb is bigger
    (g->sin_funsymb_count)=(kb_g->in_funsymb_count);  // estimate, assuming kb is bigger

    (g->sin_extaxiom_count)+=(kb_g->in_extaxiom_count);
    (g->sin_axiom_count)+=(kb_g->in_axiom_count);
    (g->sin_assumption_count)+=(kb_g->in_assumption_count);
    (g->sin_goal_count)+=(kb_g->in_goal_count);
    (g->sin_neg_goal_count)+=(kb_g->in_neg_goal_count);
    (g->sin_pos_goal_count)+=(kb_g->in_pos_goal_count);
    (g->sin_posunit_goal_count)+=(kb_g->in_posunit_goal_count);

  
    if ((kb_g->in_max_const_ucount)>(g->sin_max_const_ucount)) {
      (g->sin_max_const_ucount)=(kb_g->in_max_const_ucount);
      (g->sin_max_occ_const)=(kb_g->in_max_occ_const);
    }    
  }
}

void wr_copy_sin_stats(glb* fromg, glb* tog) {

  if (fromg->in_has_fof) (tog->in_has_fof)=1;
  (tog->sin_has_nonground_arithmetic)=(fromg->in_has_nonground_arithmetic);
  if (fromg->kb_g && ((glb*)fromg->kb_g)->in_has_nonground_arithmetic)
    (tog->sin_has_nonground_arithmetic)=1;
  (tog->have_nonground_arithmetic)=(tog->sin_has_nonground_arithmetic);

  (tog->sin_clause_count)=(fromg->in_clause_count);
  (tog->sin_rule_clause_count)=(fromg->in_rule_clause_count);
  (tog->sin_fact_clause_count)=(fromg->in_fact_clause_count);
  (tog->in_answer_clause_count)=(fromg->in_answer_clause_count);
  (tog->in_ground_clause_count)=(fromg->in_ground_clause_count);
  (tog->in_unit_clause_count)=(fromg->in_unit_clause_count);
  (tog->in_horn_clause_count)=(fromg->in_horn_clause_count);
  (tog->in_pos_clause_count)=(fromg->in_pos_clause_count);
  (tog->in_neg_clause_count)=(fromg->in_neg_clause_count);
  (tog->in_poseq_clause_count)=(fromg->in_poseq_clause_count);
  (tog->in_negeq_clause_count)=(fromg->in_negeq_clause_count);
  (tog->in_unitposeq_clause_count)=(fromg->in_unitposeq_clause_count);
  (tog->in_chain_clause_count)=(fromg->in_chain_clause_count);
  (tog->in_min_length)=(fromg->in_min_length);
  (tog->in_max_length)=(fromg->in_max_length);
  (tog->in_min_depth)=(fromg->in_min_depth);
  (tog->in_max_depth)=(fromg->in_max_depth);
  (tog->in_min_size)=(fromg->in_min_size);
  (tog->in_max_size)=(fromg->in_max_size);
  (tog->in_min_vars)=(fromg->in_min_vars);
  (tog->in_max_vars)=(fromg->in_max_vars);
  (tog->in_average_length)=(fromg->in_average_length);
  (tog->in_average_depth)=(fromg->in_average_depth);
  (tog->in_predicate_count)=(fromg->in_predicate_count);
  (tog->in_funsymb_count)=(fromg->in_funsymb_count);
  (tog->in_extaxiom_count)=(fromg->in_extaxiom_count);
  (tog->in_axiom_count)=(fromg->in_axiom_count);
  (tog->in_assumption_count)=(fromg->in_assumption_count);
  (tog->in_goal_count)=(fromg->in_goal_count);
  (tog->in_neg_goal_count)=(fromg->in_neg_goal_count);
  (tog->in_pos_goal_count)=(fromg->in_pos_goal_count);
  (tog->in_posunit_goal_count)=(fromg->in_posunit_goal_count);
  (tog->in_max_const_ucount)=(fromg->in_max_const_ucount);
  (tog->in_max_occ_const)=(fromg->in_max_occ_const); 
}

// ==================== show stats ====================

void wr_show_in_stats(glb* g) {
  if (!(g->print_stats)) return;
    
  wr_printf("\ninput clause set statistics:\n");
  wr_printf("----------------------------------\n");

  wr_printf("in_clause_count:         %13d\n",g->in_clause_count);  
  wr_printf("in_rule_clause_count:    %13d\n",g->in_rule_clause_count);
  wr_printf("in_fact_clause_count:    %13d\n",g->in_fact_clause_count);
  wr_printf("in_answer_clause_count:  %13d\n",g->in_answer_clause_count);
  wr_printf("in_ground_clause_count:  %13d\n",g->in_ground_clause_count);
  wr_printf("in_unit_clause_count:    %13d\n",g->in_unit_clause_count);
  wr_printf("in_horn_clause_count:    %13d\n",g->in_horn_clause_count);
  wr_printf("in_pos_clause_count:     %13d\n",g->in_pos_clause_count);
  wr_printf("in_neg_clause_count:     %13d\n",g->in_neg_clause_count);
  wr_printf("in_poseq_clause_count:   %13d\n",g->in_poseq_clause_count);
  wr_printf("in_negeq_clause_count:   %13d\n",g->in_negeq_clause_count);
  wr_printf("in_unitposeq_clause_count:  %10d\n",g->in_unitposeq_clause_count);
  wr_printf("in_chain_clause_count:   %13d\n", g->in_chain_clause_count);
  wr_printf("in_min_length: %13d\n",g->in_min_length);
  wr_printf("in_max_length: %13d\n",g->in_max_length);
  wr_printf("in_min_depth:  %13d\n",g->in_min_depth);
  wr_printf("in_max_depth:  %13d\n",g->in_max_depth);
  wr_printf("in_min_size:   %13d\n",g->in_min_size);
  wr_printf("in_max_size:   %13d\n",g->in_max_size);
  wr_printf("in_min_vars:   %13d\n",g->in_min_vars);
  wr_printf("in_max_vars:   %13d\n",g->in_max_vars);
  //wr_printf("in_average_length:     %f\n",g->in_average_length);
  //wr_printf("in_average_depth:      %f\n",g->in_average_depth);
  //wr_printf("in_predicate_count:    %13d\n",g->in_predicate_count);
  //wr_printf("in_funsymb_count:      %13d\n",g->in_funsymb_count);
  wr_printf("in_extaxiom_count:     %13d\n",g->in_extaxiom_count);
  wr_printf("in_axiom_count:        %13d\n",g->in_axiom_count);
  wr_printf("in_assumption_count:   %13d\n",g->in_assumption_count);
  wr_printf("in_goal_count:         %13d\n",g->in_goal_count);
  wr_printf("in_neg_goal_count:     %13d\n",g->in_neg_goal_count);
  wr_printf("in_pos_goal_count:     %13d\n",g->in_pos_goal_count);
  wr_printf("in_posunit_goal_count: %13d\n",g->in_posunit_goal_count);
  //wr_printf("in_max_const_ucount:   %13d\n",g->in_max_const_ucount);
  //if (g->in_max_occ_const) {
  //  wr_printf("in_max_occ_const: %s \n", wg_decode_unistr(g->db,(g->in_max_occ_const),WG_URITYPE));
  //}
}

void wr_show_in_summed_stats(glb* g) {
  if (!(g->print_stats)) return;
    
  wr_printf("\ninput clause set summed statistics:\n");
  wr_printf("----------------------------------\n");

  wr_printf("in_clause_count:         %13d\n",g->sin_clause_count);  
  wr_printf("in_rule_clause_count:    %13d\n",g->sin_rule_clause_count);
  wr_printf("in_fact_clause_count:    %13d\n",g->sin_fact_clause_count);
  wr_printf("in_answer_clause_count:  %13d\n",g->sin_answer_clause_count);
  wr_printf("in_ground_clause_count:  %13d\n",g->sin_ground_clause_count);
  wr_printf("in_unit_clause_count:    %13d\n",g->sin_unit_clause_count);
  wr_printf("in_horn_clause_count:    %13d\n",g->sin_horn_clause_count);
  wr_printf("in_pos_clause_count:     %13d\n",g->sin_pos_clause_count);
  wr_printf("in_neg_clause_count:     %13d\n",g->sin_neg_clause_count);
  wr_printf("in_poseq_clause_count:   %13d\n",g->sin_poseq_clause_count);
  wr_printf("in_negeq_clause_count:   %13d\n",g->sin_negeq_clause_count);
  wr_printf("in_unitposeq_clause_count:  %10d\n",g->sin_unitposeq_clause_count);
  wr_printf("in_chain_clause_count:   %13d\n", g->sin_chain_clause_count);
  wr_printf("in_min_length: %13d\n",g->sin_min_length);
  wr_printf("in_max_length: %13d\n",g->sin_max_length);
  wr_printf("in_min_depth:  %13d\n",g->sin_min_depth);
  wr_printf("in_max_depth:  %13d\n",g->sin_max_depth);
  wr_printf("in_min_size:   %13d\n",g->sin_min_size);
  wr_printf("in_max_size:   %13d\n",g->sin_max_size);
  wr_printf("in_min_vars:   %13d\n",g->sin_min_vars);
  wr_printf("in_max_vars:   %13d\n",g->sin_max_vars);
  //wr_printf("in_average_length:     %f\n",g->sin_average_length);
  //wr_printf("in_average_depth:      %f\n",g->sin_average_depth);
  //wr_printf("in_predicate_count:    %13d\n",g->sin_predicate_count);
  //wr_printf("in_funsymb_count:      %13d\n",g->sin_funsymb_count);
  wr_printf("in_extaxiom_count:     %13d\n",g->sin_extaxiom_count);
  wr_printf("in_axiom_count:        %13d\n",g->sin_axiom_count);
  wr_printf("in_assumption_count:   %13d\n",g->sin_assumption_count);
  wr_printf("in_goal_count:         %13d\n",g->sin_goal_count);
  wr_printf("in_neg_goal_count:     %13d\n",g->sin_neg_goal_count);
  wr_printf("in_pos_goal_count:     %13d\n",g->sin_pos_goal_count);
  wr_printf("in_posunit_goal_count: %13d\n",g->sin_posunit_goal_count);
  //wr_printf("in_max_const_ucount:   %13d\n",g->sin_max_const_ucount);
  //if (g->sin_max_occ_const) {
  //  wr_printf("in_max_occ_const: %s \n", wg_decode_unistr(g->db,(g->sin_max_occ_const),WG_URITYPE));
  //}
}


// ============ LTB specific ==================


void make_ltb_guide(glb* g, char** strats, int stratscount) { 
  char *buf=NULL,*pref;   
  int i,pos,dsecs,stratn;
  
  for(i=0;i<stratscount;i++) {
    strats[i]=NULL;
  }
  stratn=0;
  for(i=0;i<1;i++) {

    // first batch, 3 sec total
    dsecs=1;
    buf=(char*)wr_malloc(g,10000);  
    pref="{\n"
        "\"print_level\": 5,\n"; 
    pos=sprintf(buf,"%s",pref);
    pos+=sprintf(buf+pos,"\"runs\":[\n");
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\"], \"query_preference\": 1},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"negative_pref\"], \"query_preference\": 1},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"unit\"], \"query_preference\": 1}\n",dsecs);    
    pos+=sprintf(buf+pos,"]}\n");    
    if (stratn<stratscount) strats[stratn++]=buf;
    
    // second batch, 5 sec total, ends at 8 sec
    dsecs=1;
    buf=(char*)wr_malloc(g,10000);  
    pref="{\n"
        "\"print_level\": 5,\n"; 
    pos=sprintf(buf,"%s",pref);
    pos+=sprintf(buf+pos,"\"runs\":[\n");
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\"], \"query_preference\": 2},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"negative_pref\"], \"query_preference\": 0},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\",\"positive_pref\"], \"query_preference\": 3},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\",\"unit\"], \"query_preference\": 1},\n",dsecs);  
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"negative_pref\"], \"query_preference\": 2, \"equality\":0}\n",dsecs);
    pos+=sprintf(buf+pos,"]}\n");    
    if (stratn<stratscount) strats[stratn++]=buf;

    // third batch, 15 sec total, ends at 23 sec
    dsecs=5;
    buf=(char*)wr_malloc(g,10000);  
    pref="{\n"
        "\"print_level\": 5,\n"; 
    pos=sprintf(buf,"%s",pref);
    pos+=sprintf(buf+pos,"\"runs\":[\n");
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\"], \"query_preference\": 1},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"negative_pref\"], \"query_preference\": 2},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"unit\"], \"query_preference\": 0}\n",dsecs);    
    pos+=sprintf(buf+pos,"]}\n");
    if (stratn<stratscount) strats[stratn++]=buf;

    // fourth batch, 20 sec total, ends at 43 sec
    dsecs=5;
    buf=(char*)wr_malloc(g,10000);  
    pref="{\n"
        "\"print_level\":  5,\n"; 
    pos=sprintf(buf,"%s",pref);
    pos+=sprintf(buf+pos,"\"runs\":[\n");
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\"], \"query_preference\": 2},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"negative_pref\"], \"query_preference\": 0, \"reverse_clauselist\": 1},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"unit\"], \"query_preference\": 2},\n",dsecs);    
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"hyper\"], \"query_preference\": 1}\n",dsecs);  
    pos+=sprintf(buf+pos,"]}\n");
    if (stratn<stratscount) strats[stratn++]=buf;

    // fifth batch 
    dsecs=15;
    buf=(char*)wr_malloc(g,10000);  
    pref="{\n"
        "\"print_level\":  5,\n"; 
    pos=sprintf(buf,"%s",pref);
    pos+=sprintf(buf+pos,"\"runs\":[\n");
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\"], \"query_preference\": 1},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"query_focus\"], \"query_preference\": 2},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"negative_pref\"], \"query_preference\": 1},\n",dsecs);  
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"negative_pref\"], \"query_preference\": 0, \"reverse_clauselist\": 1},\n",dsecs);
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"unit\"], \"query_preference\": 1},\n",dsecs);    
    pos+=sprintf(buf+pos,
      "{\"max_dseconds\": %d, \"strategy\":[\"hyper\"], \"query_preference\": 1}\n",dsecs); 
    pos+=sprintf(buf+pos,"]}\n");
    if (stratn<stratscount) strats[stratn++]=buf;

    /*
    // end of one block
    if (i<iterations-1) {
      pos+=sprintf(buf+pos,"\n");      
    }
    // limit mods
    dsecs=dsecs*5;   
    */
  }
  /*
  for(i=0;i<stratscount;i++) {
    if (strats[i]) {
      printf("\n strat %d is \n%s\n",i,strats[i]);
    }    
  }
  */
  return;
}

#ifdef __cplusplus
}
#endif


/* ============ pure predicates (the key cnf_pure) ============

   cnf_pure 1: a predicate that occurs with one sign only in the input
   clauses makes every clause with it removable; repeated until no clause
   is removed. This keeps satisfiability: a model of the remaining clauses
   is extended by making the pure predicate true (or false) everywhere. An
   unused definition ($df) becomes pure and goes too. Not for equality,
   answer literals and built-in predicates (a name starting with '$', other
   than a definition), and not with an attached KB (the caller checks it).
   A propositional atom $pr(p) counts as the predicate p. Returns the
   number of removed clauses. */

gint wr_encode_priority(glb* g, gint priority); // history.c

static gint wr_pure_key(glb* g, gint atom) {
  void* db=g->db;
  gptr tptr=rotp(g,atom);
  gint fun=tptr[RECORD_HEADER_GINTS+(g->unify_funpos)];
  char* s;
  if (wr_equality_atom(g,atom) || wr_answer_lit(g,atom)) return 0;
  if (wg_get_encoded_type(db,fun)!=WG_URITYPE) return 0;
  s=wg_decode_uri(db,fun);
  if (s && !strcmp(s,"$pr") && get_record_len(tptr)>(g->unify_funpos)+1) {
    // a propositional atom: the argument is the predicate
    fun=tptr[RECORD_HEADER_GINTS+(g->unify_funpos)+1];
    if (wg_get_encoded_type(db,fun)!=WG_URITYPE) return 0;
    s=wg_decode_uri(db,fun);
  }
  if (s && s[0]=='$' && strncmp(s,"$df",3)) return 0; // a built-in predicate
  return fun;
}

static int wr_pure_slot(gint* keys, int size, gint key) {
  int i=(int)(((uint64_t)key*0x9E3779B97F4A7C15ULL)>>40)&(size-1);
  while(keys[i] && keys[i]!=key) i=(i+1)&(size-1);
  return i;
}

int wr_cnf_pure_eliminate(glb* g, void* db) {
  gint cell, prev, atom, meta, key;
  gcell* cellptr;
  gptr rec, *cls=NULL;
  gint *keys=NULL;
  int *masks=NULL, *removed=NULL;
  long ncl=0, nlit=0, i, j, n, total=0, changed;
  int size, s, neg;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    ncl++;
    nlit+=(wg_rec_is_rule_clause(db,rec) ? wg_count_clause_atoms(db,rec) : 1);
  }
  if (!ncl) return 0;
  for(size=16; size<4*nlit+16; size*=2);
  cls=sys_malloc(ncl*sizeof(gptr)); removed=sys_malloc(ncl*sizeof(int));
  keys=sys_malloc(size*sizeof(gint)); masks=sys_malloc(size*sizeof(int));
  if (!cls || !removed || !keys || !masks) {
    if (cls) sys_free(cls);
    if (removed) sys_free(removed);
    if (keys) sys_free(keys);
    if (masks) sys_free(masks);
    return 0;
  }
  i=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cls[i]=offsettoptr(db,cellptr->car); removed[i]=0; i++;
  }
  do {
    changed=0;
    for(j=0;j<size;j++) { keys[j]=0; masks[j]=0; }
    // the signs of each predicate in the clauses still present
    for(i=0;i<ncl;i++) {
      if (removed[i]) continue;
      rec=cls[i];
      n=(wg_rec_is_rule_clause(db,rec) ? wg_count_clause_atoms(db,rec) : 1);
      for(j=0;j<n;j++) {
        if (wg_rec_is_rule_clause(db,rec)) {
          atom=wg_get_rule_clause_atom(db,rec,j); meta=wg_get_rule_clause_atom_meta(db,rec,j);
          neg=wg_atom_meta_is_neg(db,meta);
        } else {
          atom=encode_record(db,rec); neg=0;
        }
        if (!isdatarec(atom)) continue;
        key=wr_pure_key(g,atom);
        if (!key) continue;
        s=wr_pure_slot(keys,size,key);
        keys[s]=key; masks[s]|=(neg ? 2 : 1);
      }
    }
    // the clauses with a pure literal
    for(i=0;i<ncl;i++) {
      if (removed[i]) continue;
      rec=cls[i];
      n=(wg_rec_is_rule_clause(db,rec) ? wg_count_clause_atoms(db,rec) : 1);
      for(j=0;j<n;j++) {
        atom=(wg_rec_is_rule_clause(db,rec) ? wg_get_rule_clause_atom(db,rec,j) : encode_record(db,rec));
        if (!isdatarec(atom)) continue;
        key=wr_pure_key(g,atom);
        if (!key) continue;
        s=wr_pure_slot(keys,size,key);
        if (masks[s]!=3) { removed[i]=1; changed++; break; }
      }
    }
    total+=changed;
  } while(changed);
  if (total) {
    // the list without the removed clauses, in the same order
    i=0; prev=0;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      if (removed[i++]) {
        if (prev) ((gcell*)offsettoptr(db,prev))->cdr=cellptr->cdr;
        else (dbmemsegh(db)->clauselist)=cellptr->cdr;
      } else {
        prev=cell;
      }
    }
    (dbmemsegh(db)->cl_count)-=total;
    if ((dbmemsegh(db)->cl_count)<0) (dbmemsegh(db)->cl_count)=0;
  }
  sys_free(cls); sys_free(removed); sys_free(keys); sys_free(masks);
  return (int)total;
}


/* ============ bounded predicate elimination (the key cnf_pred_elim) ============

   cnf_pred_elim 1: a predicate P (as for cnf_pure: not equality, answer
   or built-in) is removed from the input clauses by all its resolvents,
   when no clause has P twice (so no clause has it with both signs), no
   resolvent is empty, and neither the number of clauses nor the number of
   literals grows. This keeps satisfiability (Davis-Putnam elimination; P
   occurs once per clause, so no factor is needed). Value 1 only for a
   problem without equality: with equality, syntactic unification is not
   enough. Value 2, for a problem with equality (eqsymb its equality
   symbol): the resolvents are flattened (pe_unify_flat). A resolvent gets the history of a
   resolution step from its two parents, so its role follows the parents
   as in the search. Tautologies and repeated literals are removed from a
   resolvent. Several predicates are eliminated in one round when their
   clauses do not overlap; the rounds repeat until none is eliminated.
   Returns the number of eliminated predicates. */

#define PE_VOFF 1000      // the variables of the second parent
#define PE_MAXV 2000
#define PE_MAXPAIRS 4000  // the pairs of a predicate
#define PE_MAXRESLEN 30   // the literals of a resolvent
#define PE_MAXROUNDS 50

typedef struct { gint val; int off; int bound; } pe_bind;
static pe_bind pe_b[PE_MAXV];
static int pe_trail[PE_MAXV];
static int pe_ntrail;

static void pe_undo(void) {
  while(pe_ntrail>0) pe_b[pe_trail[--pe_ntrail]].bound=0;
}

static gint pe_deref(gint t, int* off) {
  int idx;
  while(isvar(t)) {
    idx=decode_var(t)+*off;
    if (idx<0 || idx>=PE_MAXV || !pe_b[idx].bound) return t;
    *off=pe_b[idx].off; t=pe_b[idx].val;
  }
  return t;
}

static int pe_occurs(glb* g, int idx, gint t, int off) {
  gptr tp; int i, len;
  t=pe_deref(t,&off);
  if (isvar(t)) return (decode_var(t)+off)==idx;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (pe_occurs(g,idx,tp[i],off)) return 1;
  return 0;
}

static int pe_unify(glb* g, gint x, int xo, gint y, int yo) {
  gptr xp, yp; int i, len, idx;
  x=pe_deref(x,&xo); y=pe_deref(y,&yo);
  if (isvar(x) && isvar(y) && decode_var(x)+xo==decode_var(y)+yo) return 1;
  if (isvar(x) || isvar(y)) {
    gint v=(isvar(x) ? x : y), t=(isvar(x) ? y : x); int vo=(isvar(x) ? xo : yo), to=(isvar(x) ? yo : xo);
    idx=decode_var(v)+vo;
    if (idx<0 || idx>=PE_MAXV) return 0;
    if (pe_occurs(g,idx,t,to)) return 0;
    pe_b[idx].val=t; pe_b[idx].off=to; pe_b[idx].bound=1; pe_trail[pe_ntrail++]=idx;
    return 1;
  }
  if (!isdatarec(x) || !isdatarec(y)) return x==y; // a constant has one encoding
  xp=decode_record(g->db,x); yp=decode_record(g->db,y);
  len=get_record_len(xp);
  if (len!=get_record_len(yp)) return 0;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (!pe_unify(g,xp[i],xo,yp[i],yo)) return 0;
  return 1;
}

/* cnf_pred_elim 2, a problem with equality: the arguments of P(s1..sn) and
   P(t1..tn) are matched pair by pair: a pair with a variable side (that
   does not occur in the other side) is bound, an equal pair is dropped,
   and every other pair stays as a disequality si != ti of the resolvent
   (the flattening of Khasidashvili
   and Korovin); no pair is decomposed. The pairs are in pe_dx..pe_dyo. */

#define PE_MAXDIS 32
static gint pe_dx[PE_MAXDIS], pe_dy[PE_MAXDIS];
static int pe_dxo[PE_MAXDIS], pe_dyo[PE_MAXDIS], pe_ndis;
static gint pe_eqsymb=0; // the equality symbol of the problem

static int pe_equal(glb* g, gint x, int xo, gint y, int yo);

static int pe_unify_flat(glb* g, gint x, int xo, gint y, int yo) {
  gptr xp, yp; int i, len;
  pe_ndis=0;
  if (!isdatarec(x) || !isdatarec(y)) return x==y;
  xp=decode_record(g->db,x); yp=decode_record(g->db,y);
  len=get_record_len(xp);
  if (len!=get_record_len(yp)) return 0;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm)+1; i<RECORD_HEADER_GINTS+len; i++) {
    gint a=xp[i], b=yp[i]; int ao=xo, bo=yo;
    a=pe_deref(a,&ao); b=pe_deref(b,&bo);
    if (pe_equal(g,a,ao,b,bo)) continue;
    if ((isvar(a) && !pe_occurs(g,decode_var(a)+ao,b,bo)) || (isvar(b) && !pe_occurs(g,decode_var(b)+bo,a,ao))) {
      if (!pe_unify(g,a,ao,b,bo)) return 0;
      continue;
    }
    if (pe_ndis>=PE_MAXDIS) return 0;
    pe_dx[pe_ndis]=a; pe_dxo[pe_ndis]=ao; pe_dy[pe_ndis]=b; pe_dyo[pe_ndis]=bo; pe_ndis++;
  }
  return 1;
}

/* two terms are equal under the bindings */
static int pe_equal(glb* g, gint x, int xo, gint y, int yo) {
  gptr xp, yp; int i, len;
  x=pe_deref(x,&xo); y=pe_deref(y,&yo);
  if (isvar(x) || isvar(y)) return isvar(x) && isvar(y) && decode_var(x)+xo==decode_var(y)+yo;
  if (!isdatarec(x) || !isdatarec(y)) return x==y;
  xp=decode_record(g->db,x); yp=decode_record(g->db,y);
  len=get_record_len(xp);
  if (len!=get_record_len(yp)) return 0;
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (!pe_equal(g,xp[i],xo,yp[i],yo)) return 0;
  return 1;
}

/* the term under the bindings, built as new records; the variables numbered again from 0 */
static gint pe_build(glb* g, gint t, int off, int* renum, int* nnew, int isatom) {
  gptr tp, rp; int i, len, n, idx;
  gint v;
  t=pe_deref(t,&off);
  if (isvar(t)) {
    idx=decode_var(t)+off;
    if (idx<0 || idx>=PE_MAXV) return WG_ILLEGAL;
    if (renum[idx]<0) renum[idx]=(*nnew)++;
    return encode_var(renum[idx]);
  }
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  n=len-(g->unify_firstuseterm)-(g->unify_footerlen);
  rp=(isatom ? wr_create_atom(g,n) : wr_create_term(g,n));
  if (!rp) return WG_ILLEGAL;
  for(i=RECORD_HEADER_GINTS; i<RECORD_HEADER_GINTS+(g->unify_firstuseterm); i++) rp[i]=tp[i];
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  for(i=0;i<n;i++) {
    v=pe_build(g,tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i],off,renum,nnew,0);
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    if (isatom) wr_set_atom_subterm(g,rp,i,v); else wr_set_term_subterm(g,rp,i,v);
  }
  return encode_record(g->db,rp);
}

/* the largest variable number of a term, -1 when it has none */
static int pe_maxvar_term(glb* g, gint t) {
  gptr tp; int i, len, m=-1, k;
  if (isvar(t)) return decode_var(t);
  if (!isdatarec(t)) return -1;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++) {
    k=pe_maxvar_term(g,tp[i]); if (k>m) m=k;
  }
  return m;
}

static int pe_nlits(void* db, gptr cl) { return wg_rec_is_rule_clause(db,cl) ? wg_count_clause_atoms(db,cl) : 1; }
static gint pe_atom(void* db, gptr cl, int i) { return wg_rec_is_rule_clause(db,cl) ? wg_get_rule_clause_atom(db,cl,i) : encode_record(db,cl); }
static int pe_isneg(void* db, gptr cl, int i) { return wg_rec_is_rule_clause(db,cl) ? wg_atom_meta_is_neg(db,wg_get_rule_clause_atom_meta(db,cl,i)) : 0; }

/* the resolvent of c (literal ci) and d (literal di) under the current
   bindings: *len its literals; 0 a tautology. With build, the clause is
   made (*res) with the history of the step. */
static int pe_resolvent(glb* g, gptr c, int ci, gptr d, int di, int* len, int build, gptr* res) {
  void* db=g->db;
  gint atoms[2*PE_MAXRESLEN]; int offs[2*PE_MAXRESLEN], negs[2*PE_MAXRESLEN];
  int n=0, i, j, k, renum[PE_MAXV], nnew=0;
  gptr rec; gint a, h;
  for(k=0;k<2;k++) {
    gptr cl=(k ? d : c); int skip=(k ? di : ci), m=pe_nlits(db,cl);
    for(i=0;i<m;i++) {
      if (i==skip) continue;
      a=pe_atom(db,cl,i);
      // a repeated literal is left out; a complementary one makes a tautology
      for(j=0;j<n;j++) if (pe_equal(g,atoms[j],offs[j],a,(k ? PE_VOFF : 0))) break;
      if (j<n) {
        if (negs[j]!=pe_isneg(db,cl,i)) return 0;
        continue;
      }
      if (n>=2*PE_MAXRESLEN) { *len=PE_MAXRESLEN+1; return 1; }
      atoms[n]=a; offs[n]=(k ? PE_VOFF : 0); negs[n]=pe_isneg(db,cl,i); n++;
    }
  }
  *len=n+pe_ndis; // the disequalities of cnf_pred_elim 2 (pe_ndis is 0 otherwise)
  if (*len>PE_MAXRESLEN) return 1;
  if (!build) return 1;
  for(i=0;i<PE_MAXV;i++) renum[i]=-1;
  rec=wr_create_rule_clause(g,n+pe_ndis);
  if (!rec) return -1;
  for(i=0;i<n;i++) {
    a=pe_build(g,atoms[i],offs[i],renum,&nnew,1);
    if (a==WG_ILLEGAL) return -1;
    wr_set_rule_clause_atom_meta(g,rec,i,(negs[i] ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,i,a);
  }
  for(i=0;i<pe_ndis;i++) {
    // the disequality s != t: an atom with the equality symbol of the problem
    gptr ap=wr_create_atom(g,3);
    gint sx, sy;
    if (!ap) return -1;
    sx=pe_build(g,pe_dx[i],pe_dxo[i],renum,&nnew,0);
    sy=pe_build(g,pe_dy[i],pe_dyo[i],renum,&nnew,0);
    if (sx==WG_ILLEGAL || sy==WG_ILLEGAL) return -1;
    wr_set_atom_subterm(g,ap,0,pe_eqsymb);
    wr_set_atom_subterm(g,ap,1,sx);
    wr_set_atom_subterm(g,ap,2,sy);
    wr_set_rule_clause_atom_meta(g,rec,n+i,ATOM_META_NEG);
    wr_set_rule_clause_atom(g,rec,n+i,encode_record(g->db,ap));
  }
  h=wr_build_resolve_history(g,c,d,ci,di,NULL);
  wr_set_history(g,rec,h);
  { // the role of an input resolvent of two axioms is the class of its parents
    // (extaxiom when both are, else axiom), not "from axioms": the initial
    // selection of query_focus puts an extaxiom into the active set and a
    // clause from axioms into the set of support, so the set of support stays
    // as without the elimination. With a goal or an assumption as a parent the
    // rule of the search (wr_calc_history_priority2) stays.
    gint p1=wr_get_history_record_field(g,rotp(g,wr_get_history(g,c)),HISTORY_PRIORITY_POS);
    gint p2=wr_get_history_record_field(g,rotp(g,wr_get_history(g,d)),HISTORY_PRIORITY_POS);
    gint d1=(p1 ? wr_decode_priority(g,p1) : WR_HISTORY_AXIOM_ROLENR), d2=(p2 ? wr_decode_priority(g,p2) : WR_HISTORY_AXIOM_ROLENR);
    int ax1=(d1==WR_HISTORY_AXIOM_ROLENR || d1==WR_HISTORY_EXTAXIOM_ROLENR);
    int ax2=(d2==WR_HISTORY_AXIOM_ROLENR || d2==WR_HISTORY_EXTAXIOM_ROLENR);
    if (h && isdatarec(h) && ax1 && ax2)
      wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,
        wr_encode_priority(g,(d1==WR_HISTORY_EXTAXIOM_ROLENR && d2==WR_HISTORY_EXTAXIOM_ROLENR) ?
                             WR_HISTORY_EXTAXIOM_ROLENR : WR_HISTORY_AXIOM_ROLENR));
  }
  *res=rec;
  return 1;
}

int wr_cnf_pred_eliminate(glb* g, void* db, gint eqsymb) {
  gint cell, prev, key, atom;
  gcell* cellptr;
  gptr *cls=NULL, rec;
  gint *keys=NULL;
  int *cnt=NULL, *twice=NULL, *removed=NULL, *touched=NULL, *done=NULL, *occlit=NULL;
  long *occstart=NULL, *occcl=NULL;
  long ncl, nlit, i, j, k, m, total=0, round, elim, nadded=0;
  int size, s;
  pe_eqsymb=eqsymb;
  for(round=0; round<PE_MAXROUNDS; round++) {
    // the clauses of the list
    ncl=0; nlit=0;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      ncl++; nlit+=pe_nlits(db,offsettoptr(db,cellptr->car));
    }
    if (!ncl) break;
    for(size=16; size<4*nlit+16; size*=2);
    cls=sys_malloc(ncl*sizeof(gptr)); removed=sys_calloc(ncl,sizeof(int)); touched=sys_calloc(ncl,sizeof(int));
    keys=sys_calloc(size,sizeof(gint)); cnt=sys_calloc(size,sizeof(int)); twice=sys_calloc(size,sizeof(int));
    done=sys_calloc(size,sizeof(int));
    if (!cls || !removed || !touched || !keys || !cnt || !twice || !done) break;
    i=0;
    for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
      cellptr=(gcell*)offsettoptr(db,cell);
      if (!(cellptr->car)) continue;
      cls[i++]=offsettoptr(db,cellptr->car);
    }
    // the occurrences of each predicate; a predicate twice in a clause is not eliminated
    for(i=0;i<ncl;i++) {
      int hasans=0;
      m=pe_nlits(db,cls[i]);
      for(j=0;j<m;j++) { atom=pe_atom(db,cls[i],j); if (isdatarec(atom) && wr_answer_lit(g,atom)) hasans=1; }
      for(j=0;j<m;j++) {
        atom=pe_atom(db,cls[i],j);
        if (!isdatarec(atom) || !(key=wr_pure_key(g,atom))) continue;
        s=wr_pure_slot(keys,size,key); keys[s]=key; cnt[s]++;
        // a predicate of a question (a clause with an answer literal) is not
        // eliminated: its resolvents would be answers found before the search
        if (hasans) twice[s]=1;
        for(k=0;k<j;k++) { gint a2=pe_atom(db,cls[i],k); if (isdatarec(a2) && wr_pure_key(g,a2)==key) twice[s]=1; }
      }
    }
    // the occurrences of each predicate in clause order: a list per slot, so a
    // candidate reads only its own clauses (a scan of all clauses per candidate
    // took 11 s on 21,819 clauses)
    if (occstart) sys_free(occstart);
    if (occcl) sys_free(occcl);
    if (occlit) sys_free(occlit);
    occstart=sys_calloc(size+1,sizeof(long)); occcl=sys_malloc((nlit+1)*sizeof(long)); occlit=sys_malloc((nlit+1)*sizeof(int));
    if (!occstart || !occcl || !occlit) break;
    for(s=0;s<size;s++) occstart[s+1]=occstart[s]+cnt[s];
    {
      long *fill=sys_malloc((size+1)*sizeof(long));
      if (!fill) break;
      for(s=0;s<size;s++) fill[s]=occstart[s];
      for(i=0;i<ncl;i++) {
        m=pe_nlits(db,cls[i]);
        for(j=0;j<m;j++) {
          atom=pe_atom(db,cls[i],j);
          if (!isdatarec(atom) || !(key=wr_pure_key(g,atom))) continue;
          s=wr_pure_slot(keys,size,key);
          occcl[fill[s]]=i; occlit[fill[s]]=j; fill[s]++;
        }
      }
      sys_free(fill);
    }
    elim=0; nadded=0;
    for(s=0;s<size;s++) {
      // a candidate: its positive and negative clauses, none touched in this round
      int np=0, nn=0, pairs, ok=1, nres=0, rlits=0, olits=0, len, r;
      long *pc, *nc; int *pl, *nl;
      if (!keys[s] || twice[s] || done[s] || cnt[s]>2*PE_MAXPAIRS) continue;
      key=keys[s];
      pc=sys_malloc(cnt[s]*sizeof(long)); nc=sys_malloc(cnt[s]*sizeof(long));
      pl=sys_malloc(cnt[s]*sizeof(int)); nl=sys_malloc(cnt[s]*sizeof(int));
      if (!pc || !nc || !pl || !nl) { if (pc) sys_free(pc); if (nc) sys_free(nc); if (pl) sys_free(pl); if (nl) sys_free(nl); continue; }
      for(k=occstart[s];k<occstart[s+1] && ok;k++) {
        i=occcl[k]; j=occlit[k];
        if (removed[i]) continue;
        m=pe_nlits(db,cls[i]);
        {
          if (touched[i]) { ok=0; break; }
          { // a parent with a variable number of PE_VOFF or more would clash with the
            // offset of the second parent: the predicate is not eliminated
            int q, mm2=pe_nlits(db,cls[i]);
            for(q=0;q<mm2;q++) if (pe_maxvar_term(g,pe_atom(db,cls[i],q))>=PE_VOFF) ok=0;
            if (!ok) break;
          }
          if (pe_isneg(db,cls[i],j)) { nc[nn]=i; nl[nn]=j; nn++; } else { pc[np]=i; pl[np]=j; np++; }
          olits+=m;
        }
      }
      pairs=np*nn;
      if (!ok || !np || !nn || pairs>PE_MAXPAIRS) { sys_free(pc); sys_free(nc); sys_free(pl); sys_free(nl); continue; }
      // count the resolvents
      for(i=0;i<np && ok;i++) for(j=0;j<nn && ok;j++) {
        pe_ntrail=0; pe_ndis=0;
        if ((eqsymb ? pe_unify_flat(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF)
                    : pe_unify(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF))) {
          r=pe_resolvent(g,cls[pc[i]],pl[i],cls[nc[j]],nl[j],&len,0,NULL);
          if (r==1) {
            if (len==0 || len>PE_MAXRESLEN) ok=0; // an empty resolvent: left to the search
            nres++; rlits+=len;
          }
        }
        pe_undo();
      }
      if (ok && nres<=np+nn && rlits<=olits) {
        // eliminate: the resolvents into the list, the parents out
        for(i=0;i<np && ok;i++) for(j=0;j<nn && ok;j++) {
          gptr res=NULL;
          pe_ntrail=0; pe_ndis=0;
          if ((eqsymb ? pe_unify_flat(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF)
                      : pe_unify(g,pe_atom(db,cls[pc[i]],pl[i]),0,pe_atom(db,cls[nc[j]],nl[j]),PE_VOFF))) {
            r=pe_resolvent(g,cls[pc[i]],pl[i],cls[nc[j]],nl[j],&len,1,&res);
            if (r<0) ok=0;
            else if (r==1 && res) {
              nadded++;
              gint nc2=alloc_listcell(db);
              if (!nc2) ok=0;
              else {
                gcell* cp2=(gcell*)offsettoptr(db,nc2);
                cp2->car=ptrtooffset(db,res); cp2->cdr=(dbmemsegh(db)->clauselist);
                (dbmemsegh(db)->clauselist)=nc2; (dbmemsegh(db)->cl_count)++;
              }
            }
          }
          pe_undo();
        }
        for(i=0;i<np;i++) { removed[pc[i]]=1; touched[pc[i]]=1; }
        for(i=0;i<nn;i++) { removed[nc[i]]=1; touched[nc[i]]=1; }
        elim++;
        // every predicate of the parents (so every predicate of the new
        // resolvents, which this round has not counted) waits for the next round
        for(i=0;i<np+nn;i++) {
          long ci=(i<np ? pc[i] : nc[i-np]); int mm=pe_nlits(db,cls[ci]);
          for(j=0;j<mm;j++) {
            gint a3=pe_atom(db,cls[ci],j), k3;
            if (isdatarec(a3) && (k3=wr_pure_key(g,a3))) done[wr_pure_slot(keys,size,k3)]=1;
          }
        }
      }
      sys_free(pc); sys_free(nc); sys_free(pl); sys_free(nl);
      if (!ok) break;
    }
    // the removed clauses out of the list (the new ones are at its head)
    if (elim) {
      // the list is: the nadded new clauses, then the clauses of cls in order
      i=0; k=0; prev=0;
      for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
        cellptr=(gcell*)offsettoptr(db,cell);
        if (!(cellptr->car)) continue;
        if (k<nadded) { k++; prev=cell; continue; }
        rec=offsettoptr(db,cellptr->car);
        if (i<ncl && cls[i]==rec && removed[i++]) {
          if (prev) ((gcell*)offsettoptr(db,prev))->cdr=cellptr->cdr;
          else (dbmemsegh(db)->clauselist)=cellptr->cdr;
          (dbmemsegh(db)->cl_count)--;
        } else prev=cell;
      }
    }
    sys_free(cls); sys_free(removed); sys_free(touched); sys_free(keys); sys_free(cnt); sys_free(twice); sys_free(done);
    cls=NULL;
    total+=elim;
    if (!elim) break;
  }
  if (cls) { sys_free(cls); }
  if (occstart) sys_free(occstart);
  if (occcl) sys_free(occcl);
  if (occlit) sys_free(occlit);
  return (int)total;
}

/* The switch cnf_eq_res_del: equality resolution with deletion on the input
   clauses. In a
   clause, the first negative equation with a variable side X that does not
   occur in the other side t is removed, and t is put for X in the other
   literals; this repeats until no such literal is left. Each step is a new
   clause with the history of an equality reflexive step from the clause before
   it, and the role of the input clause. A clause of one such literal stays (the
   search refutes it at once), and so does a clause with an answer literal.
   The new clause replaces the old one in the clause list. Returns the number
   of clauses changed; *nlits gets the number of literals removed. */

/* the pass on one clause: the clause after the steps (a new clause with the
   history of the steps), or the clause itself when no step applies; NULL when
   no memory is left. *nlits is increased by the literals removed. */
gptr wr_cnf_eq_res_clause(glb* g, gptr cl, int* nlits) {
  void* db=g->db;
  gint atom, a, b, x, t, h, prio;
  gptr rec, tptr;
  int i, j, k, m, idx, found, renum[PE_MAXV], nnew;
  if (!wg_rec_is_rule_clause(db,cl)) return cl; // a fact has no negative literal
  m=pe_nlits(db,cl);
  for(i=0;i<m;i++) {
    atom=pe_atom(db,cl,i);
    if (!isdatarec(atom) || wr_answer_lit(g,atom) || pe_maxvar_term(g,atom)>=PE_MAXV) return cl;
  }
  // the parent's role: a step keeps it (the default of the history is "from axioms")
  prio=wr_get_history(g,cl);
  prio=((prio && isdatarec(prio)) ? wr_get_history_record_field(g,rotp(g,prio),HISTORY_PRIORITY_POS) : 0);
  rec=cl;
  for(;;) {
    m=pe_nlits(db,rec);
    if (m<2) break;
    found=-1; x=0; t=0;
    for(i=0;i<m && found<0;i++) {
      if (!pe_isneg(db,rec,i)) continue;
      atom=pe_atom(db,rec,i);
      if (!wr_equality_atom(g,atom)) continue;
      tptr=rotp(g,atom);
      if (get_record_len(tptr)<(g->unify_firstuseterm)+3) continue;
      a=tptr[RECORD_HEADER_GINTS+(g->unify_funarg1pos)];
      b=tptr[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
      pe_ntrail=0;
      if (isvar(a) && !pe_occurs(g,decode_var(a),b,0)) { found=i; x=a; t=b; }
      else if (isvar(b) && !pe_occurs(g,decode_var(b),a,0)) { found=i; x=b; t=a; }
    }
    if (found<0) break;
    // bind X to t and build the other literals
    idx=decode_var(x);
    pe_ntrail=0;
    pe_b[idx].val=t; pe_b[idx].off=0; pe_b[idx].bound=1; pe_trail[pe_ntrail++]=idx;
    for(k=0;k<PE_MAXV;k++) renum[k]=-1;
    nnew=0;
    {
      gptr nrec=wr_create_rule_clause(g,m-1);
      if (!nrec) { pe_undo(); return NULL; }
      for(j=0,k=0;j<m;j++) {
        if (j==found) continue;
        a=pe_build(g,pe_atom(db,rec,j),0,renum,&nnew,1);
        if (a==WG_ILLEGAL) { pe_undo(); return NULL; }
        wr_set_rule_clause_atom_meta(g,nrec,k,(pe_isneg(db,rec,j) ? ATOM_META_NEG : 0));
        wr_set_rule_clause_atom(g,nrec,k,a);
        k++;
      }
      pe_undo();
      h=wr_build_factorial_history(g,rec,found,-1,NULL);
      if (h && isdatarec(h) && prio) wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,prio);
      wr_set_history(g,nrec,h);
      rec=nrec;
      (*nlits)++;
    }
  }
  return rec;
}

int wr_cnf_eq_res_delete(glb* g, void* db, int* nlits) {
  gint cell, maxid=-1, id;
  gcell* cellptr;
  gptr cl, rec;
  int changed=0;
  *nlits=0;
  // the new clauses get clause ids above those of the clause list: SInE
  // (wr_analyze_sine) stores its values by clause id
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    id=wr_get_clid(g,offsettoptr(db,cellptr->car));
    if (id>maxid) maxid=id;
  }
  if ((g->local_clid_next)<=maxid) (g->local_clid_next)=maxid+1;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    rec=wr_cnf_eq_res_clause(g,cl,nlits);
    if (!rec) return changed;
    if (rec!=cl) {
      cellptr->car=ptrtooffset(db,rec);
      changed++;
    }
  }
  return changed;
}

/* the equality symbol of an equality atom of the input clauses, 0 when there is none */
gint wr_cnf_has_equality(glb* g, void* db) {
  gint cell; gcell* cellptr; gptr rec; int i, n; gint a;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    n=pe_nlits(db,rec);
    for(i=0;i<n;i++) {
      a=pe_atom(db,rec,i);
      if (isdatarec(a) && wr_equality_atom(g,a)) return ((gptr)rotp(g,a))[RECORD_HEADER_GINTS+(g->unify_funpos)];
    }
  }
  return 0;
}

/* 1 when a term of the input clauses has arithmetic: a number, or a built-in
   function symbol (+ - * / or a $ name other than gkc's own $pr, $sk, $df,
   $ans): predicate elimination needs syntactic unification and is not used
   then (1+1 and 2 do not unify) */

static int wr_cnf_term_arith(glb* g, gint t) {
  void* db=g->db; gptr tp; int i, len; char* s;
  if (isvar(t)) return 0;
  if (!isdatarec(t)) {
    if (issmallint(t) || isfullint(t) || isfulldouble(t)) return 1;
    if (wg_get_encoded_type(db,t)==WG_URITYPE) {
      s=wg_decode_uri(db,t);
      if (s && (!strcmp(s,"+") || !strcmp(s,"-") || !strcmp(s,"*") || !strcmp(s,"/"))) return 1;
      if (s && s[0]=='$' && strncmp(s,"$pr",3) && strncmp(s,"$sk",3) && strncmp(s,"$df",3) && strcmp(s,"$ans")) return 1;
    }
    return 0;
  }
  tp=decode_record(db,t); len=get_record_len(tp);
  for(i=RECORD_HEADER_GINTS+(g->unify_firstuseterm); i<RECORD_HEADER_GINTS+len; i++)
    if (wr_cnf_term_arith(g,tp[i])) return 1;
  return 0;
}

/* the number of commutativity axioms of the clause list of the database: a
   clause of one positive equality literal f(X,Y)=f(Y,X), with f the same
   binary symbol and X, Y two different variables. No allocation. */
int wr_cnf_comm_count(glb* g, void* db) {
  gint cell, atom, a, b; gcell* cellptr; gptr rec, ap, sa, sb; int n=0, pos=(g->unify_funarg1pos);
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    if (pe_nlits(db,rec)!=1 || pe_isneg(db,rec,0)) continue;
    atom=pe_atom(db,rec,0);
    if (!isdatarec(atom) || !wr_equality_atom(g,atom)) continue;
    ap=decode_record(db,atom);
    if (get_record_len(ap)!=pos+2) continue;
    a=ap[RECORD_HEADER_GINTS+pos]; b=ap[RECORD_HEADER_GINTS+pos+1];
    if (!isdatarec(a) || !isdatarec(b)) continue;
    sa=decode_record(db,a); sb=decode_record(db,b);
    if (get_record_len(sa)!=pos+2 || get_record_len(sb)!=pos+2) continue;
    if (sa[RECORD_HEADER_GINTS+(g->unify_funpos)]!=sb[RECORD_HEADER_GINTS+(g->unify_funpos)]) continue;
    a=sa[RECORD_HEADER_GINTS+pos]; b=sa[RECORD_HEADER_GINTS+pos+1];
    if (!isvar(a) || !isvar(b) || a==b) continue;
    if (sb[RECORD_HEADER_GINTS+pos]!=b || sb[RECORD_HEADER_GINTS+pos+1]!=a) continue;
    n++;
  }
  return n;
}

int wr_cnf_has_arith(glb* g, void* db) {
  gint cell; gcell* cellptr; gptr rec; int i, n; gint a;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    n=pe_nlits(db,rec);
    for(i=0;i<n;i++) { a=pe_atom(db,rec,i); if (isdatarec(a) && wr_cnf_term_arith(g,a)) return 1; }
  }
  return 0;
}

/* ======== the key cnf_eq_axioms: the equality axioms for the runs with instgen ========
   As iProver does for its instantiation part (iprover.ml, Eq_axioms.eq_axiom_list):
   reflexivity, symmetry, transitivity, and for each function symbol and each
   predicate symbol of the input clauses the congruence one argument at a time
   (iProver's eq_ax_congr_red). A run with instgen builds them at its start in
   its own buffer (g->queue_termbuf) and adds them to its input clauses
   (Reasoner/rmain.c); they are not in the clause list of the database, so a run
   without instgen has the same search as without the key. Each axiom has an
   input history with one of the names of wr_cnf_eq_axioms_prepare. */

int wr_cnf_eq_axioms=0; // the key cnf_eq_axioms (0 or 1)
static gint eqax_names[4]; // $eqax_reflexivity, _symmetry, _transitivity, _congruence (encoded once)

typedef struct { gint sym; int ar; int pred; } eqax_entry;
static eqax_entry* eqax_e=NULL; static long eqax_n=0, eqax_cap=0;
static gptr* eqax_out=NULL; static int eqax_nout=0, eqax_capout=0;

/* the names of the axioms, encoded once before the runs (an encoding of a
   string allocates in the database) */
void wr_cnf_eq_axioms_prepare(glb* g, void* db) {
  UNUSED(g);
  eqax_names[0]=wg_encode_str(db,"$eqax_reflexivity",NULL);
  eqax_names[1]=wg_encode_str(db,"$eqax_symmetry",NULL);
  eqax_names[2]=wg_encode_str(db,"$eqax_transitivity",NULL);
  eqax_names[3]=wg_encode_str(db,"$eqax_congruence",NULL);
}

static int eqax_cmp(const void* a, const void* b) {
  const eqax_entry* x=(const eqax_entry*)a; const eqax_entry* y=(const eqax_entry*)b;
  if (x->pred!=y->pred) return x->pred-y->pred;
  if (x->sym!=y->sym) return (x->sym<y->sym) ? -1 : 1;
  return x->ar-y->ar;
}

static int eqax_push(gint sym, int ar, int pred) {
  if (eqax_n>=eqax_cap) {
    long nc=(eqax_cap ? 2*eqax_cap : 4096);
    eqax_entry* ne=(eqax_entry*)sys_realloc(eqax_e,sizeof(eqax_entry)*nc);
    if (!ne) return -1;
    eqax_e=ne; eqax_cap=nc;
  }
  eqax_e[eqax_n].sym=sym; eqax_e[eqax_n].ar=ar; eqax_e[eqax_n].pred=pred; eqax_n++;
  return 0;
}

// the function symbols of the arguments of a term or an atom
static int eqax_walk(glb* g, gint t, int isatom, gint eqsymb) {
  gptr tp; int i, len, n;
  if (!isdatarec(t)) return 0;
  tp=decode_record(g->db,t); len=get_record_len(tp);
  n=len-(g->unify_firstuseterm)-(g->unify_footerlen); // the symbol and the arguments
  if (n<1) return 0;
  if (isatom) {
    gint s=tp[RECORD_HEADER_GINTS+(g->unify_funpos)];
    if (s!=eqsymb && n>1 && eqax_push(s,n-1,1)<0) return -1;
  } else if (n>1) {
    if (eqax_push(tp[RECORD_HEADER_GINTS+(g->unify_funpos)],n-1,0)<0) return -1;
  }
  for(i=1;i<n;i++) if (eqax_walk(g,tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i],0,eqsymb)<0) return -1;
  return 0;
}

static gint eqax_eq(glb* g, gint eqsymb, gint a, gint b) {
  gptr ap;
  if (a==WG_ILLEGAL || b==WG_ILLEGAL) return WG_ILLEGAL;
  ap=wr_create_atom(g,3);
  if (!ap) return WG_ILLEGAL;
  wr_set_atom_subterm(g,ap,0,eqsymb);
  wr_set_atom_subterm(g,ap,1,a);
  wr_set_atom_subterm(g,ap,2,b);
  return encode_record(g->db,ap);
}

// With other=1, replace one argument by Xn or all arguments by Xn,...,X2n-1.
static gint eqax_app(glb* g, gint sym, int ar, int place, int other, int isatom) {
  gptr rp=(isatom ? wr_create_atom(g,ar+1) : wr_create_term(g,ar+1)); int k;
  if (!rp) return WG_ILLEGAL;
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  if (isatom) wr_set_atom_subterm(g,rp,0,sym); else wr_set_term_subterm(g,rp,0,sym);
  for(k=0;k<ar;k++) {
    gint v=encode_var(other && place<0 ? ar+k : (k==place && other ? ar : k));
    if (isatom) wr_set_atom_subterm(g,rp,k+1,v); else wr_set_term_subterm(g,rp,k+1,v);
  }
  return encode_record(g->db,rp);
}

// the input history of an axiom, with an encoded name (as wr_build_input_history)
static gint eqax_history(glb* g, gint encname) {
  gptr rec;
  if (!(g->store_history)) return wg_encode_int(g->db,1);
  rec=wr_create_raw_history_record(g,HISTORY_PREFIX_LEN,g->build_buffer);
  if (rec==NULL) return wg_encode_null(g->db,NULL);
  wr_set_input_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_encode_priority(g,WR_HISTORY_AXIOM_ROLENR));
  wr_set_history_record_field(g,rec,HISTORY_NAME_POS,encname);
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(g->db,rec);
}

static int eqax_add(glb* g, gint* atoms, int* negs, int n, int nameidx) {
  gptr rec; int i;
  for(i=0;i<n;i++) if (atoms[i]==WG_ILLEGAL) return -1;
  rec=wr_create_rule_clause(g,n);
  if (!rec) return -1;
  for(i=0;i<n;i++) {
    wr_set_rule_clause_atom_meta(g,rec,i,(negs[i] ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,i,atoms[i]);
  }
  wr_set_history(g,rec,eqax_history(g,eqax_names[nameidx]));
  if (eqax_nout>=eqax_capout) {
    int nc=(eqax_capout ? 2*eqax_capout : 1024);
    gptr* no=(gptr*)sys_realloc(eqax_out,sizeof(gptr)*nc);
    if (!no) return -1;
    eqax_out=no; eqax_capout=nc;
  }
  eqax_out[eqax_nout++]=rec;
  return 1;
}

/* A single congruence nucleus lets UR resolve all the changed arguments and
   the original predicate fact in one inference. */
static int eqax_add_joint_congruence(glb* g, gint eqsymb, eqax_entry e) {
  gint atoms[WR_URR_MAX_LITS];
  int negs[WR_URR_MAX_LITS];
  int n=e.ar;
  for (int k=0; k<n; k++) {
    atoms[k]=eqax_eq(g,eqsymb,encode_var(k),encode_var(n+k));
    negs[k]=1;
  }
  gint original=eqax_app(g,e.sym,n,-1,0,e.pred);
  gint replacement=eqax_app(g,e.sym,n,-1,1,e.pred);
  if (e.pred) {
    atoms[n]=original; negs[n++]=1;
    atoms[n]=replacement;
  } else {
    atoms[n]=eqax_eq(g,eqsymb,original,replacement);
  }
  negs[n++]=0;
  return eqax_add(g,atoms,negs,n,3);
}

/* the axioms for the input clauses of db, built in g->build_buffer; *out gets
   the array of the clauses. Returns their number, -1 on an error. */
int wr_cnf_make_eq_axioms(glb* g, void* db, gint eqsymb, gptr** out) {
  gint cell; gcell* cellptr; gptr rec; long i, j; int k, n;
  gint at[3]; int ng[3];
  eqax_n=0; eqax_nout=0; *out=NULL;
  if (!eqsymb || !eqax_names[0]) return 0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    rec=offsettoptr(db,cellptr->car);
    n=pe_nlits(db,rec);
    for(k=0;k<n;k++) if (eqax_walk(g,pe_atom(db,rec,k),1,eqsymb)<0) return -1;
  }
  qsort(eqax_e,eqax_n,sizeof(eqax_entry),eqax_cmp);
  // reflexivity, symmetry, transitivity
  at[0]=eqax_eq(g,eqsymb,encode_var(0),encode_var(0)); ng[0]=0;
  if (eqax_add(g,at,ng,1,0)<0) return -1;
  at[0]=eqax_eq(g,eqsymb,encode_var(0),encode_var(1)); ng[0]=1;
  at[1]=eqax_eq(g,eqsymb,encode_var(1),encode_var(0)); ng[1]=0;
  if (eqax_add(g,at,ng,2,1)<0) return -1;
  at[0]=eqax_eq(g,eqsymb,encode_var(0),encode_var(1)); ng[0]=1;
  at[1]=eqax_eq(g,eqsymb,encode_var(1),encode_var(2)); ng[1]=1;
  at[2]=eqax_eq(g,eqsymb,encode_var(0),encode_var(2)); ng[2]=0;
  if (eqax_add(g,at,ng,3,2)<0) return -1;
  // the congruence of each symbol, one argument at a time: X = Y at the place k
  for(i=0;i<eqax_n;i=j) {
    eqax_entry e=eqax_e[i];
    for(j=i+1;j<eqax_n && eqax_e[j].pred==e.pred && eqax_e[j].sym==e.sym && eqax_e[j].ar==e.ar;j++);
    int urr_width=(g->urr_width ? g->urr_width : WR_URR_DEFAULT_LITS);
    if (g->urr_equality==1 && e.ar>1 && e.ar+(e.pred ? 2 : 1)<=urr_width) {
      if (eqax_add_joint_congruence(g,eqsymb,e)<0) return -1;
      continue;
    }
    for(k=0;k<e.ar;k++) {
      at[0]=eqax_eq(g,eqsymb,encode_var(k),encode_var(e.ar)); ng[0]=1;
      if (e.pred) {
        at[1]=eqax_app(g,e.sym,e.ar,k,0,1); ng[1]=1;
        at[2]=eqax_app(g,e.sym,e.ar,k,1,1); ng[2]=0;
        if (eqax_add(g,at,ng,3,3)<0) return -1;
      } else {
        at[1]=eqax_eq(g,eqsymb,eqax_app(g,e.sym,e.ar,k,0,0),eqax_app(g,e.sym,e.ar,k,1,0)); ng[1]=0;
        if (eqax_add(g,at,ng,2,3)<0) return -1;
      }
    }
  }
  *out=eqax_out;
  return eqax_nout;
}

/* ============ input presaturation (the key presat) ============

   The default is 2; {"presat":0} turns it off.
   presat 1: the input clauses after cnf_eq_res_del, cnf_pure and
   cnf_pred_elim, before the analysis, in at most PS_MAXPASSES passes:
   - a clause with a literal u = u or with a literal and its complement is
     removed (a tautology); a repeated literal is removed;
   - a clause with a literal that is an instance of an input unit of the same
     sign is removed (unit subsumption); a unit that is an instance of another
     unit is removed (of two variants the later one);
   - a literal whose complement is an instance of an input unit is removed
     (unit cut); a clause that becomes a unit is a unit for the next pass.
   presat 2 (only with equality and without arithmetic): before that, in at
   most PS_MAXROUNDS rounds, the clauses are rewritten by the input unit
   equalities l = r with size(l) > size(r) and no variable more often in r
   than in l (a demodulator, at most PS_MAXDEMODS); then u = u removes the
   clause, u != u is removed, cnf_eq_res_del is made on the clause (when the
   key is on), and the passes of presat 1 follow.
   Matching is one way (the variables of the unit or of the demodulator are
   bound); an equality literal matches in both orders of its arguments. A
   changed clause is a new clause with the history of a simplification from
   the old one (the units of the cuts and the demodulators as the other
   parents) and the strongest role of the old one and of the goal and
   assumption clauses among those parents. A clause of a goal or an assumption
   (its role) is never removed, only shortened; the last literal of a clause
   is never cut (the empty clause is left to the search). Clauses with an
   answer literal or with variable numbers from PE_MAXV on are not changed
   and are no units. Nothing with an attached kb (the caller).
   Each step keeps the clause list equivalent: a clause that rewrites, cuts,
   subsumes or removes another clause is in the list at that moment in the
   form that is used. A changed clause is a new record, so a demodulator
   saved at the start of a round is used only while its clause still has
   that record (two unit equations l = r1 and l' = r2 with l' a variant of l
   rewrite each other only once: one of them keeps l).
   Nothing is done for fewer than presat_min_clauses (default 50) or more
   than 20000 clauses, for more than PS_MAXCLAUSES_NOEQ clauses without
   equality, or when every clause is a unit equality or a unit disequality.
   Three limits of match checks, each with its own count: the removal of a
   unit that is an instance of another unit (PS_MAXUNITCHECKS), the unit
   subsumption and the unit cut of the other clauses (PS_MAXCHECKS, also
   tested inside the loop over the units of one literal), and the rewriting
   of presat 2 (PS_MAXDEMODCHECKS). A limit ends only its own step. */

int wr_presat=2; // the key presat (default 2)
int wr_presat_min_clauses=50; // the key presat_min_clauses

#define PS_MAXPASSES 8
#define PS_MAXCHECKS 2000000L   // match checks of the unit subsumption and the unit cut, over all passes
#define PS_MAXUNITCHECKS 500000L // match checks of the removal of a unit that is an instance of another unit, over all passes
#define PS_MAXCUTS 60           // units of the cuts of one clause
#define PS_MAXROUNDS 4
#define PS_MAXDEMODS 500
#define PS_MAXDEMODSTEPS 50000L // rewrite steps of presat 2
#define PS_MAXDEMODCHECKS 5000000L // match checks of the rewriting of presat 2; the passes keep their own limits
#define PS_MAXSIZE 2000         // the nodes of a rewritten clause
#define PS_MAXCLAUSES_NOEQ 5000 // the clauses of a problem without equality

typedef struct { long cut, subsumed, unitdel, taut, dup, rewritten, steps, eqres, checks, uchecks, rchecks; } ps_stats;
static ps_stats ps_st;

static gint ps_b[PE_MAXV];
static int ps_tr[PE_MAXV];
static int ps_ntr=0;
static void ps_undo(void) { while(ps_ntr>0) ps_b[ps_tr[--ps_ntr]]=0; }

static int ps_nsub(glb* g, gptr tp) { return get_record_len(tp)-(g->unify_firstuseterm)-(g->unify_footerlen); }
static gint ps_sub(glb* g, gptr tp, int i) { return tp[RECORD_HEADER_GINTS+(g->unify_firstuseterm)+i]; }

/* one-way matching: p (bound variables) onto t (its variables are constants) */
static int ps_match(glb* g, gint p, gint t) {
  gptr pp, tp; int i, n, k;
  if (isvar(p)) {
    k=decode_var(p);
    if (k<0 || k>=PE_MAXV) return 0;
    if (ps_b[k]) return wr_equal_term(g,ps_b[k],t,1);
    ps_b[k]=t; ps_tr[ps_ntr++]=k;
    return 1;
  }
  if (!isdatarec(p)) return p==t;
  if (!isdatarec(t)) return 0;
  pp=decode_record(g->db,p); tp=decode_record(g->db,t);
  n=ps_nsub(g,pp);
  if (n!=ps_nsub(g,tp)) return 0;
  for(i=0;i<n;i++) if (!ps_match(g,ps_sub(g,pp,i),ps_sub(g,tp,i))) return 0;
  return 1;
}

/* 1 when the atom u matches the atom l, for equality also with the arguments of l swapped */
static int ps_match_atom(glb* g, gint u, gint l) {
  int r;
  gptr up, lp;
  ps_undo();
  r=ps_match(g,u,l); ps_undo();
  if (r) return 1;
  if (!wr_equality_atom(g,u) || !wr_equality_atom(g,l)) return 0;
  up=rotp(g,u); lp=rotp(g,l);
  if (get_record_len(up)<(g->unify_firstuseterm)+3 || get_record_len(lp)<(g->unify_firstuseterm)+3) return 0;
  r=ps_match(g,up[RECORD_HEADER_GINTS+(g->unify_funarg1pos)],lp[RECORD_HEADER_GINTS+(g->unify_funarg2pos)]) &&
    ps_match(g,up[RECORD_HEADER_GINTS+(g->unify_funarg2pos)],lp[RECORD_HEADER_GINTS+(g->unify_funarg1pos)]);
  ps_undo();
  return r;
}

static gint ps_pred(glb* g, gint atom) { return isdatarec(atom) ? rotp(g,atom)[RECORD_HEADER_GINTS+(g->unify_funpos)] : atom; }

static int ps_eqargs(glb* g, gint atom, gint* a, gint* b) {
  gptr tp;
  if (!isdatarec(atom) || !wr_equality_atom(g,atom)) return 0;
  tp=rotp(g,atom);
  if (get_record_len(tp)<(g->unify_firstuseterm)+3) return 0;
  *a=tp[RECORD_HEADER_GINTS+(g->unify_funarg1pos)]; *b=tp[RECORD_HEADER_GINTS+(g->unify_funarg2pos)];
  return 1;
}

static long ps_size(glb* g, gint t) {
  gptr tp; int i, n; long s=1;
  if (!isdatarec(t)) return 1;
  tp=decode_record(g->db,t); n=ps_nsub(g,tp);
  for(i=1;i<n;i++) s+=ps_size(g,ps_sub(g,tp,i));
  return s;
}

/* the clauses of the list and what presat knows of them */
typedef struct {
  gcell* cell; gptr cl; int n; int del; int keep; // keep: a goal or an assumption, never removed
  int fixed;                                      // an answer literal or a large variable number: not changed
} ps_cl;
typedef struct { gint pred; int neg; int ci; gint atom; } ps_unit;

static int ps_unit_cmp(const void* a, const void* b) {
  const ps_unit *x=a, *y=b;
  if (x->pred!=y->pred) return (x->pred<y->pred ? -1 : 1);
  if (x->neg!=y->neg) return x->neg-y->neg;
  return x->ci-y->ci;
}

/* the first unit of the key (pred, neg) in the sorted list, n when none */
static int ps_unit_find(ps_unit* u, int n, gint pred, int neg) {
  int lo=0, hi=n, mid;
  while(lo<hi) {
    mid=(lo+hi)/2;
    if (u[mid].pred<pred || (u[mid].pred==pred && u[mid].neg<neg)) lo=mid+1; else hi=mid;
  }
  return lo;
}

static gint ps_prio(glb* g, gptr cl) {
  gint h=wr_get_history(g,cl);
  return ((h && isdatarec(h)) ? wr_get_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS) : 0);
}

/* the role of a clause changed by the clause d: the role of d when d is a
   goal or an assumption and stronger than the role prio (a lower number), else
   prio. A clause cut or rewritten by a goal unit becomes a goal, so the goal
   content keeps its role (the set of support, the goal queue, in_goal_count). */
static gint ps_stronger_role(glb* g, gint prio, gptr d) {
  gint pd=ps_prio(g,d);
  int dd=(pd ? wr_decode_priority(g,pd) : WR_HISTORY_AXIOM_ROLENR);
  int dp=(prio ? wr_decode_priority(g,prio) : WR_HISTORY_AXIOM_ROLENR);
  if ((dd==WR_HISTORY_GOAL_ROLENR || dd==WR_HISTORY_ASSUMPTION_ROLENR) && dd<dp) return pd;
  return prio;
}

/* a new clause of the literals atoms/negs of cl, with the history of a
   simplification from cl (cut: the units of the cuts, NULL-terminated from 1;
   rw: the demodulators from 2, rw[1] the next free place). Its role is the
   strongest of the roles of cl and of the goal and assumption clauses among
   the cut units and the demodulators (ps_stronger_role); an axiom unit
   changes no role. */
static gptr ps_newcl(glb* g, gptr cl, gint* atoms, int* negs, int k, gint* cut, gint* rw) {
  gptr rec; gint h, prio; int i;
  rec=wr_create_rule_clause(g,k);
  if (!rec) return NULL;
  for(i=0;i<k;i++) {
    wr_set_rule_clause_atom_meta(g,rec,i,(negs[i] ? ATOM_META_NEG : 0));
    wr_set_rule_clause_atom(g,rec,i,atoms[i]);
  }
  prio=ps_prio(g,cl);
  if (cut) for(i=1; i<(int)(cut[0]) && cut[i]; i++) prio=ps_stronger_role(g,prio,(gptr)(cut[i]));
  if (rw) for(i=2; i<(int)(rw[1]); i++) prio=ps_stronger_role(g,prio,(gptr)(rw[i]));
  h=wr_build_simplify_history(g,cl,(gptr)cut,(gptr)rw);
  if (h && isdatarec(h) && prio) wr_set_history_record_field(g,rotp(g,h),HISTORY_PRIORITY_POS,prio);
  wr_set_history(g,rec,h);
  return rec;
}

static int ps_isfixed(glb* g, gptr cl) {
  void* db=g->db; int i, m=pe_nlits(db,cl);
  for(i=0;i<m;i++) {
    gint a=pe_atom(db,cl,i);
    if (!isdatarec(a) || wr_answer_lit(g,a) || pe_maxvar_term(g,a)>=PE_MAXV) return 1;
  }
  return 0;
}

static int ps_iskeep(glb* g, gptr cl) {
  gint p=ps_prio(g,cl);
  int d=(p ? wr_decode_priority(g,p) : WR_HISTORY_AXIOM_ROLENR);
  return d<WR_HISTORY_AXIOM_ROLENR;
}

/* the passes of presat 1; the number of clauses changed or removed */
static int ps_passes(glb* g, ps_cl* c, long ncl) {
  void* db=g->db;
  ps_unit* u;
  long i;
  int nu, pass, changed, total=0, j, l, m, k, s, taut, sub, ncut, keepn;
  gint atoms[PE_MAXRESLEN*4], a, b, cut[PS_MAXCUTS+2];
  int negs[PE_MAXRESLEN*4], keep[PE_MAXRESLEN*4];
  u=sys_malloc(sizeof(ps_unit)*(ncl+1));
  if (!u) return 0;
  for(pass=0; pass<PS_MAXPASSES && ps_st.checks<PS_MAXCHECKS; pass++) {
    changed=0;
    // the units
    nu=0;
    for(i=0;i<ncl;i++) {
      if (c[i].del || c[i].fixed || c[i].n!=1) continue;
      u[nu].atom=pe_atom(db,c[i].cl,0); u[nu].pred=ps_pred(g,u[nu].atom);
      u[nu].neg=(pe_isneg(db,c[i].cl,0) ? 1 : 0); u[nu].ci=(int)i; nu++;
    }
    qsort(u,nu,sizeof(ps_unit),ps_unit_cmp);
    // a unit that is an instance of another unit (its own limit of checks, so
    // that the clauses below still get theirs)
    for(j=0;j<nu && ps_st.uchecks<PS_MAXUNITCHECKS;j++) {
      ps_cl* x=&c[u[j].ci];
      if (x->del || x->keep) continue;
      for(s=ps_unit_find(u,nu,u[j].pred,u[j].neg);
          s<nu && u[s].pred==u[j].pred && u[s].neg==u[j].neg && ps_st.uchecks<PS_MAXUNITCHECKS; s++) {
        if (s==j || c[u[s].ci].del) continue;
        ps_st.uchecks++;
        if (!ps_match_atom(g,u[s].atom,u[j].atom)) continue;
        if (u[s].ci>u[j].ci && ps_match_atom(g,u[j].atom,u[s].atom)) continue; // variants: the first one stays
        x->del=1; ps_st.unitdel++; changed++;
        break;
      }
    }
    // the other clauses
    for(i=0;i<ncl && ps_st.checks<PS_MAXCHECKS;i++) {
      ps_cl* x=&c[i];
      if (x->del || x->fixed || x->n<2) continue;
      m=x->n;
      if (m>PE_MAXRESLEN*4) continue;
      for(l=0;l<m;l++) { atoms[l]=pe_atom(db,x->cl,l); negs[l]=(pe_isneg(db,x->cl,l) ? 1 : 0); keep[l]=1; }
      taut=0;
      for(l=0;l<m && !taut;l++) {
        if (!negs[l] && ps_eqargs(g,atoms[l],&a,&b) && wr_equal_term(g,a,b,1)) taut=1;
        for(k=l+1;k<m && !taut;k++) {
          if (!keep[k] || !wr_equal_term(g,atoms[l],atoms[k],1)) continue;
          if (negs[l]==negs[k]) { keep[k]=0; ps_st.dup++; }
          else taut=1;
        }
      }
      if (taut) {
        if (!x->keep) { x->del=1; ps_st.taut++; changed++; }
        continue;
      }
      sub=0;
      for(l=0;l<m && !sub && !x->keep;l++) {
        if (!keep[l]) continue;
        gint p=ps_pred(g,atoms[l]);
        for(s=ps_unit_find(u,nu,p,negs[l]); s<nu && u[s].pred==p && u[s].neg==negs[l] && ps_st.checks<PS_MAXCHECKS; s++) {
          if (c[u[s].ci].del) continue;
          ps_st.checks++;
          if (ps_match_atom(g,u[s].atom,atoms[l])) { sub=1; break; }
        }
      }
      if (sub) { x->del=1; ps_st.subsumed++; changed++; continue; }
      ncut=0; cut[0]=PS_MAXCUTS+2; cut[1]=0;
      for(l=0;l<m;l++) {
        if (!keep[l] || ncut>=PS_MAXCUTS) continue;
        for(keepn=0,k=0;k<m;k++) keepn+=keep[k];
        if (keepn<2) break; // the last literal stays
        gint p=ps_pred(g,atoms[l]);
        for(s=ps_unit_find(u,nu,p,!negs[l]); s<nu && u[s].pred==p && u[s].neg==!negs[l] && ps_st.checks<PS_MAXCHECKS; s++) {
          if (c[u[s].ci].del) continue;
          ps_st.checks++;
          if (ps_match_atom(g,u[s].atom,atoms[l])) {
            keep[l]=0; ps_st.cut++;
            cut[++ncut]=(gint)(c[u[s].ci].cl); cut[ncut+1]=0;
            break;
          }
        }
      }
      for(keepn=0,k=0;k<m;k++) keepn+=keep[k];
      if (keepn<m) {
        gptr rec;
        for(k=0,l=0;l<m;l++) if (keep[l]) { atoms[k]=atoms[l]; negs[k]=negs[l]; k++; }
        rec=ps_newcl(g,x->cl,atoms,negs,k,(ncut ? cut : NULL),NULL);
        if (!rec) break;
        x->cl=rec; x->n=k; x->cell->car=ptrtooffset(db,rec);
        x->keep=ps_iskeep(g,rec); // a goal or an assumption now (a goal unit cut it)
        changed++;
      }
    }
    total+=changed;
    if (!changed) break;
  }
  sys_free(u);
  return total;
}

/* ---- presat 2: the demodulators ---- */

typedef struct { gint top; gint l; gint r; gptr cl; int ci; } ps_demod;
static ps_demod* ps_dm=NULL;
static ps_cl* ps_dmcl=NULL; // the clauses: a demodulator of a removed or changed clause is not used
static int ps_ndm=0;
static int ps_cnt[PE_MAXV];
static int ps_cnt_tr[2*PE_MAXV+2]; // a variable can be touched twice: first by l, again when its count is back at 0
static int ps_ncnt=0;

static void ps_count_vars(glb* g, gint t, int add) {
  gptr tp; int i, n, k;
  if (isvar(t)) {
    k=decode_var(t);
    if (k<0 || k>=PE_MAXV) return;
    if (!ps_cnt[k] && ps_ncnt<2*PE_MAXV+2) ps_cnt_tr[ps_ncnt++]=k;
    ps_cnt[k]+=add;
    return;
  }
  if (!isdatarec(t)) return;
  tp=decode_record(g->db,t); n=ps_nsub(g,tp);
  for(i=1;i<n;i++) ps_count_vars(g,ps_sub(g,tp,i),add);
}

/* 1 when no variable occurs more often in r than in l */
static int ps_vars_ok(glb* g, gint l, gint r) {
  int i, ok=1;
  ps_count_vars(g,l,1);
  ps_count_vars(g,r,-1);
  for(i=0;i<ps_ncnt;i++) { if (ps_cnt[ps_cnt_tr[i]]<0) ok=0; ps_cnt[ps_cnt_tr[i]]=0; }
  ps_ncnt=0; // a variable of r that is not in l has a negative count
  return ok;
}

static gint ps_top(glb* g, gint t) { return isdatarec(t) ? rotp(g,t)[RECORD_HEADER_GINTS+(g->unify_funpos)] : t; }

static int ps_dm_cmp(const void* a, const void* b) {
  const ps_demod *x=a, *y=b;
  if (x->top!=y->top) return (x->top<y->top ? -1 : 1);
  return x->ci-y->ci;
}

/* t under the bindings of ps_b (every variable of t is bound), as new records */
static gint ps_inst(glb* g, gint t) {
  gptr tp, rp; int i, n; gint v;
  if (isvar(t)) { int k=decode_var(t); return (k>=0 && k<PE_MAXV && ps_b[k]) ? ps_b[k] : t; }
  if (!isdatarec(t)) return t;
  tp=decode_record(g->db,t); n=ps_nsub(g,tp);
  rp=wr_create_term(g,n);
  if (!rp) return WG_ILLEGAL;
  for(i=RECORD_HEADER_GINTS; i<RECORD_HEADER_GINTS+(g->unify_firstuseterm); i++) rp[i]=tp[i];
  rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
  for(i=0;i<n;i++) {
    v=(i==0 ? ps_sub(g,tp,0) : ps_inst(g,ps_sub(g,tp,i)));
    if (v==WG_ILLEGAL) return WG_ILLEGAL;
    wr_set_term_subterm(g,rp,i,v);
  }
  return encode_record(g->db,rp);
}

/* t rewritten innermost first by the demodulators (not by those of the clause
   self); the demodulators used are added to rw (from 2, rw[1] the next free
   place, at most rwmax); WG_ILLEGAL when there is no memory */
static gint ps_rewrite(glb* g, gint t, int self, gint* rw, int rwmax, int isatom) {
  gptr tp, rp=NULL; int i, k, n, s, j;
  gint v, top;
  if (isvar(t)) return t;
  if (isdatarec(t)) {
    // the arguments rewritten; the new record is made at the first changed
    // argument (no array in the frame: the depth of a term has no bound)
    tp=decode_record(g->db,t); n=ps_nsub(g,tp);
    for(i=1;i<n;i++) {
      v=ps_rewrite(g,ps_sub(g,tp,i),self,rw,rwmax,0);
      if (v==WG_ILLEGAL) return WG_ILLEGAL;
      if (v==ps_sub(g,tp,i) && !rp) continue;
      if (!rp) {
        rp=(isatom ? wr_create_atom(g,n) : wr_create_term(g,n));
        if (!rp) return WG_ILLEGAL;
        for(k=RECORD_HEADER_GINTS; k<RECORD_HEADER_GINTS+(g->unify_firstuseterm); k++) rp[k]=tp[k];
        rp[RECORD_HEADER_GINTS+TERM_META_POS]=0;
        for(k=0;k<i;k++) { if (isatom) wr_set_atom_subterm(g,rp,k,ps_sub(g,tp,k)); else wr_set_term_subterm(g,rp,k,ps_sub(g,tp,k)); }
      }
      if (isatom) wr_set_atom_subterm(g,rp,i,v); else wr_set_term_subterm(g,rp,i,v);
    }
    if (rp) t=encode_record(g->db,rp);
  }
  if (isatom) return t;
  // the term itself
  top=ps_top(g,t);
  if (ps_ndm && ps_st.steps<PS_MAXDEMODSTEPS && ps_st.rchecks<PS_MAXDEMODCHECKS) {
    // the demodulators are sorted by the top symbol of l: a binary search for the first
    int lo=0, hi=ps_ndm;
    while(lo<hi) { int mid=(lo+hi)/2; if (ps_dm[mid].top<top) lo=mid+1; else hi=mid; }
    for(s=lo; s<ps_ndm && ps_dm[s].top==top; s++) {
      // not the clause itself; not a removed clause; not a clause changed in
      // this round (its record is new, and the saved l = r is gone from the list)
      if (ps_dm[s].ci==self ||
          (ps_dmcl && (ps_dmcl[ps_dm[s].ci].del || ps_dmcl[ps_dm[s].ci].cl!=ps_dm[s].cl))) continue;
      ps_st.rchecks++;
      ps_undo();
      if (!ps_match(g,ps_dm[s].l,t)) { ps_undo(); continue; }
      v=ps_inst(g,ps_dm[s].r);
      ps_undo();
      if (v==WG_ILLEGAL) return WG_ILLEGAL;
      ps_st.steps++;
      for(j=2;j<rw[1];j++) if (rw[j]==(gint)(ps_dm[s].cl)) break;
      if (j==rw[1] && rw[1]<rwmax) rw[rw[1]++]=(gint)(ps_dm[s].cl);
      return ps_rewrite(g,v,self,rw,rwmax,0);
    }
  }
  return t;
}

/* the rounds of presat 2; the number of clauses changed or removed */
static int ps_demod_rounds(glb* g, ps_cl* c, long ncl) {
  void* db=g->db;
  long i;
  int round, changed, total=0, l, m, k, taut;
  gint atoms[PE_MAXRESLEN*4], a, b, na, rw[PS_MAXDEMODS+2];
  int negs[PE_MAXRESLEN*4];
  ps_dm=sys_malloc(sizeof(ps_demod)*PS_MAXDEMODS);
  if (!ps_dm) return 0;
  ps_dmcl=c;
  for(round=0; round<PS_MAXROUNDS; round++) {
    changed=0;
    // the demodulators of this round
    ps_ndm=0;
    for(i=0;i<ncl && ps_ndm<PS_MAXDEMODS;i++) {
      long sl, sr;
      if (c[i].del || c[i].fixed || c[i].n!=1 || pe_isneg(db,c[i].cl,0)) continue;
      if (!ps_eqargs(g,pe_atom(db,c[i].cl,0),&a,&b)) continue;
      sl=ps_size(g,a); sr=ps_size(g,b);
      if (sl>sr && !isvar(a) && ps_vars_ok(g,a,b)) { ps_dm[ps_ndm].l=a; ps_dm[ps_ndm].r=b; }
      else if (sr>sl && !isvar(b) && ps_vars_ok(g,b,a)) { ps_dm[ps_ndm].l=b; ps_dm[ps_ndm].r=a; }
      else continue;
      ps_dm[ps_ndm].top=ps_top(g,ps_dm[ps_ndm].l); ps_dm[ps_ndm].cl=c[i].cl; ps_dm[ps_ndm].ci=(int)i;
      ps_ndm++;
    }
    if (!ps_ndm) break;
    qsort(ps_dm,ps_ndm,sizeof(ps_demod),ps_dm_cmp);
    for(i=0;i<ncl && ps_st.steps<PS_MAXDEMODSTEPS && ps_st.rchecks<PS_MAXDEMODCHECKS;i++) {
      ps_cl* x=&c[i];
      long size=0;
      int ch=0;
      gptr rec;
      if (x->del || x->fixed) continue;
      m=x->n;
      if (m>PE_MAXRESLEN*4) continue;
      rw[0]=PS_MAXDEMODS+2; rw[1]=2;
      for(l=0;l<m;l++) {
        atoms[l]=pe_atom(db,x->cl,l); negs[l]=(pe_isneg(db,x->cl,l) ? 1 : 0);
        na=ps_rewrite(g,atoms[l],(int)i,rw,PS_MAXDEMODS+2,1);
        if (na==WG_ILLEGAL) { sys_free(ps_dm); ps_dm=NULL; ps_ndm=0; ps_dmcl=NULL; return total; }
        if (na!=atoms[l]) { atoms[l]=na; ch=1; }
        size+=ps_size(g,atoms[l]);
      }
      if (!ch || size>PS_MAXSIZE) continue;
      // u = u: a tautology; u != u: the literal goes
      taut=0;
      for(l=0,k=0;l<m;l++) {
        if (ps_eqargs(g,atoms[l],&a,&b) && wr_equal_term(g,a,b,1)) {
          if (!negs[l]) { taut=1; break; }
          if (m>1) { ps_st.eqres++; continue; }
        }
        atoms[k]=atoms[l]; negs[k]=negs[l]; k++;
      }
      if (taut) {
        if (!x->keep) { x->del=1; ps_st.taut++; changed++; }
        continue;
      }
      if (k==0) { atoms[0]=pe_atom(db,x->cl,0); negs[0]=(pe_isneg(db,x->cl,0) ? 1 : 0); k=1; } // not reached: m>1 above
      rec=ps_newcl(g,x->cl,atoms,negs,k,NULL,rw);
      if (!rec) break;
      ps_st.rewritten++;
      if (wr_cnf_eq_res_del) {
        int nl=0;
        gptr r2=wr_cnf_eq_res_clause(g,rec,&nl);
        if (r2) rec=r2;
      }
      x->cl=rec; x->n=pe_nlits(db,rec); x->cell->car=ptrtooffset(db,rec);
      x->fixed=ps_isfixed(g,rec); x->keep=ps_iskeep(g,rec);
      changed++;
    }
    total+=changed;
    total+=ps_passes(g,c,ncl);
    if (!changed) break;
  }
  sys_free(ps_dm); ps_dm=NULL; ps_ndm=0; ps_dmcl=NULL;
  return total;
}

/* presat on the clause list of db (the key presat, mode 1 or 2); the number
   of clauses changed or removed. print: a line of counts. */
int wr_presat_clauses(glb* g, void* db, int mode, int print) {
  gint cell, prev, maxid=-1, id;
  gcell* cellptr;
  ps_cl* c;
  long ncl=0, i, removed=0;
  int total=0;
  memset(&ps_st,0,sizeof(ps_st));
  ps_ntr=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    ncl++;
    id=wr_get_clid(g,offsettoptr(db,cellptr->car));
    if (id>maxid) maxid=id;
  }
  if (ncl<2 || ncl<wr_presat_min_clauses || ncl>20000) return 0;
  if (ncl>PS_MAXCLAUSES_NOEQ && !wr_cnf_has_equality(g,db)) return 0;
  // nothing for unit equality: every clause a unit equality or disequality
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    gptr cl; gint a, b;
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    cl=offsettoptr(db,cellptr->car);
    if (pe_nlits(db,cl)!=1 || !ps_eqargs(g,pe_atom(db,cl,0),&a,&b)) break;
  }
  if (!cell) return 0;
  // the new clauses get clause ids above those of the input clauses
  if ((g->local_clid_next)<=maxid) (g->local_clid_next)=maxid+1;
  c=sys_malloc(sizeof(ps_cl)*ncl);
  if (!c) return 0;
  i=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) continue;
    c[i].cell=cellptr; c[i].cl=offsettoptr(db,cellptr->car);
    c[i].n=pe_nlits(db,c[i].cl); c[i].del=0;
    c[i].keep=ps_iskeep(g,c[i].cl); c[i].fixed=ps_isfixed(g,c[i].cl);
    i++;
  }
  if (mode==2 && wr_cnf_has_equality(g,db) && !wr_cnf_has_arith(g,db)) total+=ps_demod_rounds(g,c,ncl);
  total+=ps_passes(g,c,ncl);
  // the removed clauses leave the list
  prev=0; i=0;
  for(cell=(dbmemsegh(db)->clauselist); cell; cell=cellptr->cdr) {
    cellptr=(gcell*)offsettoptr(db,cell);
    if (!(cellptr->car)) { prev=cell; continue; }
    if (c[i++].del) {
      if (prev) ((gcell*)offsettoptr(db,prev))->cdr=cellptr->cdr;
      else (dbmemsegh(db)->clauselist)=cellptr->cdr;
      removed++;
    } else {
      prev=cell;
    }
  }
  (dbmemsegh(db)->cl_count)-=removed;
  if ((dbmemsegh(db)->cl_count)<0) (dbmemsegh(db)->cl_count)=0;
  sys_free(c);
  if (print) printf("%% presat %d: %d clauses changed or removed (%ld removed: %ld subsumed, %ld units, %ld tautologies); "
                    "%ld literals cut, %ld repeated literals; %ld clauses rewritten in %ld steps, %ld u != u; "
                    "%ld unit checks, %ld checks, %ld rewrite checks\n",
                    mode,total,removed,ps_st.subsumed,ps_st.unitdel,ps_st.taut,ps_st.cut,ps_st.dup,ps_st.rewritten,
                    ps_st.steps,ps_st.eqres,ps_st.uchecks,ps_st.checks,ps_st.rchecks);
  return total;
}
