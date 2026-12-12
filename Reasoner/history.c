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
 /** @file clterm.c
 *  Procedures for managing clause history.
 *
 */

/* ====== Includes =============== */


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

#ifdef __cplusplus
extern "C" {
#endif

#include "rincludes.h"
#include "../Parser/dbparse.h"
#include "makeguide.h"
  
/* ====== Private headers and defs ======== */

// #define HISTORY_MEMPOOL_SIZE 1000000
//static int show_history_error(glb* g, char* errmsg);
//static int show_history_error_nr(glb* g, char* errmsg, int nr); 
/*
#define HISTORY_PREFIX_LEN 2
#define HISTORY_DERIVATION_TAG_POS HISTORY_PREFIX_LEN+0

#define HISTORY_PARENT1_POS HISTORY_PREFIX_LEN+1
#define HISTORY_PARENT2_POS HISTORY_PREFIX_LEN+2

#define HISTORY_PATH_POS HISTORY_PREFIX_LEN+1
#define HISTORY_PARA_PARENT1_POS HISTORY_PREFIX_LEN+2
#define HISTORY_PARA_PARENT2_POS HISTORY_PREFIX_LEN+3
*/




#define EXPAND(X) X

#define wrr_printf(...) EXPAND(printf(__VA_ARGS__))

#define TPTP


/* ======= Private protos ================ */
  
void wr_print_history_extra(glb* g, gint history);
gint wr_encode_priority(glb* g, gint priority);



/* ====== Functions ============== */

/* ------- building history ----------- */

gint wr_build_input_history(glb* g, gptr cl1, char* name, gint priority) {  
  void* db=g->db;
  gptr rec; 
  int datalen=HISTORY_PREFIX_LEN;
  gint encpriority;
  gint encname;

  if (g->store_history) {
    rec=wr_create_raw_history_record(g,datalen,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);
    encpriority=wr_encode_priority(g,priority);
    if (name==NULL) encname=(gint)NULL;
    else {
      encname=wg_encode_str(db,name,NULL); 
      if (!encname) return wg_encode_null(db,NULL);
    }
    wr_set_input_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,encpriority);
    wr_set_history_record_field(g,rec,HISTORY_NAME_POS,encname);       
    wr_set_history_record_derived_order(g,rec);
    
    /*
    printf("\nbuilt raw rec %ld and g %ld and g->db %ld\n",(gint)rec,(gint)g,(gint)(g->db));
    printf("\nresulting wg_encode_record(db,rec) gives %ld\n",(gint)wg_encode_record(db,rec));
    printf("\nwg_decode_record(db,wg_encode_record(db,rec)) gives %ld\n",(gint)wg_decode_record(db,wg_encode_record(db,rec)));
    printf("\ndifference between rec and enc(dec(rec)) is %ld\n",(gint)rec-(gint)wg_decode_record(db,wg_encode_record(db,rec)));
    */
    return wg_encode_record(db,rec); 
  } else {
    return wg_encode_int(g->db,1);
  }  
}


gint wr_build_resolve_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2, gptr cut_clvec) {  
  void* db=g->db;
  gptr rec;
  gint tag;
  int i,cutn=0;  
  int datalen=HISTORY_PREFIX_LEN+3;

  if (g->store_history) {
    if (cut_clvec) {
      for(cutn=1; cutn<(int)(cut_clvec[0]) && (gptr)(cut_clvec[cutn])!=NULL; cutn++) {}  
      cutn=cutn-1;      
    }
    // cutn is now the nr of cut literals

    rec=wr_create_raw_history_record(g,datalen+cutn,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);

    tag=wr_encode_history_resolve(g,pos1,pos2);
    wr_set_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,cl1));
    wr_set_history_record_field(g,rec,HISTORY_PARENT2_POS,wg_encode_record(db,cl2));
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_calc_history_priority2(g,cl1,cl2)); 
    for(i=0; i<cutn; i++) {
      wr_set_history_record_field(g,rec,datalen+i,wg_encode_record(db,(gptr)(cut_clvec[i+1])));
    }      
    wr_set_history_record_derived_order(g,rec);
    if (WR_AVATAR(g)) wr_avatar_history(g,rec);
    return wg_encode_record(db,rec); 
    //return wg_encode_int(g->db,g->stat_built_cl); 
  } else {
    return wg_encode_int(g->db,1);
  }  
}


gint wr_build_instgen_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2, gptr cut_clvec) {  
  void* db=g->db;
  gptr rec;
  gint tag;
  int i,cutn=0;  
  int datalen=HISTORY_PREFIX_LEN+3;

  if (g->store_history) {
    if (cut_clvec) {
      for(cutn=1; cutn<(int)(cut_clvec[0]) && (gptr)(cut_clvec[cutn])!=NULL; cutn++) {}  
      cutn=cutn-1;      
    }
    // cutn is now the nr of cut literals

    rec=wr_create_raw_history_record(g,datalen+cutn,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);

    tag=wr_encode_history_instgen(g,pos1,pos2);
    wr_set_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,cl1));
    wr_set_history_record_field(g,rec,HISTORY_PARENT2_POS,wg_encode_record(db,cl2));
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_calc_history_priority2(g,cl1,cl2)); 
    for(i=0; i<cutn; i++) {
      wr_set_history_record_field(g,rec,datalen+i,wg_encode_record(db,(gptr)(cut_clvec[i+1])));
    }      
    wr_set_history_record_derived_order(g,rec);
    return wg_encode_record(db,rec); 
    //return wg_encode_int(g->db,g->stat_built_cl); 
  } else {
    return wg_encode_int(g->db,1);
  }  
}

gint wr_build_arithinst_history(glb* g, gptr parent, int subst_count,
                                const int* variables, const gint* values,
                                gptr cut_clvec) {
  void* db=g->db;
  gptr rec;
  int i,cutn=0,cut_count_pos,datalen;

  if (!g->store_history) return wg_encode_int(db,1);
  if (subst_count<1 || subst_count>2) return wg_encode_null(db,NULL);
  if (cut_clvec) {
    for(cutn=1;cutn<(int)cut_clvec[0] && (gptr)cut_clvec[cutn]!=NULL;cutn++) {}
    cutn--;
  }
  cut_count_pos=HISTORY_ARITH_CUT_COUNT_POS(subst_count);
  datalen=cut_count_pos+1+cutn;
  rec=wr_create_raw_history_record(g,datalen,g->build_buffer);
  if (!rec) return wg_encode_null(db,NULL);
  wr_set_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,
                              wr_encode_history_arithinst(g));
  wr_set_history_record_field(g,rec,HISTORY_ARITH_PARENT_POS,
                              wg_encode_record(db,parent));
  wr_set_history_record_field(g,rec,HISTORY_ARITH_SUBST_COUNT_POS,
                              wg_encode_int(db,subst_count));
  for(i=0;i<subst_count;i++) {
    wr_set_history_record_field(g,rec,HISTORY_ARITH_VAR_POS(i),
                                wg_encode_int(db,variables[i]));
    wr_set_history_record_field(g,rec,HISTORY_ARITH_VALUE_POS(i),values[i]);
  }
  wr_set_history_record_field(g,rec,cut_count_pos,wg_encode_int(db,cutn));
  for(i=0;i<cutn;i++) {
    wr_set_history_record_field(g,rec,cut_count_pos+1+i,
                                wg_encode_record(db,(gptr)cut_clvec[i+1]));
  }
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,
                              wr_calc_history_priority2(g,parent,NULL));
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(db,rec);
}

// input priority stores original markup / role

// just encode int, WR_HISTORY_USED_BIT_POS is 0 to indicate "not given yet"

gint wr_encode_priority(glb* g, gint priority) {
  gint res;
  
  res=wg_encode_int(g->db,priority);
  return res;
}

// decode int, and clear WR_HISTORY_USED_BIT_POS (if 1, indicates used / given)

gint wr_decode_priority(glb* g, gint encpriority) {
  gint res;
  
  res=wg_decode_int(g->db,encpriority);
  res=res & ~((gint)(1<<WR_HISTORY_USED_BIT_POS)); // mask used bit
  res=WR_HISTORY_NODEPTH(res); // mask the derivation depth (deriv_depth_weight)
  return res;
}


// used priority stores our preference for how we use the role

// just encode int, 
// WR_HISTORY_USED_BIT_POS is 0 to indicate "not given yet"

gint wr_encode_used_priority(glb* g, gint priority, gint oldpriority) {
  gint res;
  
  res=wg_encode_int(g->db,priority);
  return res;
}

// decode int, and clear WR_HISTORY_USED_BIT_POS (if 1, indicates used / given)

gint wr_decode_used_priority(glb* g, gint encpriority) {
  gint res;
  
  res=wg_decode_int(g->db,encpriority);
  res=res & ~((gint)(1<<WR_HISTORY_USED_BIT_POS)); // mask used bit
  res=WR_HISTORY_NODEPTH(res); // mask the derivation depth (deriv_depth_weight)
  return res;
}

/* deriv_depth_weight: the derivation depth stored in the priority field of the
   history record history (0 for none) */
int wr_history_depth(glb* g, gint history) {
  gint prio;
  if (!history || !isdatarec(history)) return 0;
  prio=wr_get_history_record_field(g,rotp(g,history),HISTORY_PRIORITY_POS);
  if (!prio) return 0;
  return WR_HISTORY_DEPTH_OF(wg_decode_int(g->db,prio));
}


gint wr_calc_history_priority2(glb* g, gptr cl1, gptr cl2) {
  //void *db=g->db;
  gint hist1, hist2;
  gptr hist1ptr, hist2ptr;
  gint prior1=0, prior2=0;
  gint decprior1=WR_HISTORY_FROMAXIOM_ROLENR, decprior2=WR_HISTORY_FROMAXIOM_ROLENR;
  gint resprior=WR_HISTORY_FROMAXIOM_ROLENR;
  int depth1=0, depth2=0, resdepth;

  if (cl1!=NULL) {  
    hist1=wr_get_history(g,cl1);
    if (hist1) {
      hist1ptr=rotp(g,hist1);
      prior1=wr_get_history_record_field(g,hist1ptr,HISTORY_PRIORITY_POS);
      if (prior1) decprior1=wr_decode_priority(g,prior1);
      if (prior1 && (g->deriv_depth_weight)) depth1=WR_HISTORY_DEPTH_OF(wg_decode_int(g->db,prior1));
    }
  } else decprior1=0;

  if (cl2!=NULL) {  
    hist2=wr_get_history(g,cl2);
    if (hist2) {
      hist2ptr=rotp(g,hist2);
      prior2=wr_get_history_record_field(g,hist2ptr,HISTORY_PRIORITY_POS);
      if (prior2) decprior2=wr_decode_priority(g,prior2);
      if (prior2 && (g->deriv_depth_weight)) depth2=WR_HISTORY_DEPTH_OF(wg_decode_int(g->db,prior2));
    }
  } else decprior2=0;

  // modify some priorities according to our strat

  if ((g->cl_pick_queue_strategy)==2) {
    // make non-included axioms assumptions and positive conjecture part assumptions
    if (decprior1==WR_HISTORY_GOAL_ROLENR && wr_is_positive_unit_cl(g, cl1)) 
      decprior1=WR_HISTORY_ASSUMPTION_ROLENR;  
    else if (decprior1==WR_HISTORY_AXIOM_ROLENR && (g->parse_is_included_file))
       decprior1=WR_HISTORY_ASSUMPTION_ROLENR;    
    if (decprior2==WR_HISTORY_GOAL_ROLENR && wr_is_positive_unit_cl(g, cl2)) 
      decprior2=WR_HISTORY_ASSUMPTION_ROLENR;      
    else if (decprior2==WR_HISTORY_AXIOM_ROLENR && (g->parse_is_included_file))
      decprior2=WR_HISTORY_ASSUMPTION_ROLENR;
  } else if ((g->cl_pick_queue_strategy)==3) {
    // only fully negative clauses of goal made goal and no assumptions (ie made axioms)
    if (decprior1==WR_HISTORY_GOAL_ROLENR && !wr_is_negative_cl(g,cl1))
      decprior1=WR_HISTORY_AXIOM_ROLENR;  
    else if (decprior1==WR_HISTORY_ASSUMPTION_ROLENR)  
      decprior1=WR_HISTORY_AXIOM_ROLENR; //!! previously had no effect      
    if (decprior2==WR_HISTORY_GOAL_ROLENR  && !wr_is_negative_cl(g,cl2))
      decprior2=WR_HISTORY_AXIOM_ROLENR;    
    else if (decprior2==WR_HISTORY_ASSUMPTION_ROLENR)  
      decprior2=WR_HISTORY_AXIOM_ROLENR; //!! previously had no effect
  }

  // calculate new priorities 

  // WR_HISTORY_FROMGOALASSUMPTION_ROLENR
  if ( decprior1==WR_HISTORY_FROMGOALASSUMPTION_ROLENR ||
       decprior2==WR_HISTORY_FROMGOALASSUMPTION_ROLENR ||
      ((decprior1==WR_HISTORY_GOAL_ROLENR || decprior1==WR_HISTORY_FROMGOAL_ROLENR) &&
       (decprior2==WR_HISTORY_ASSUMPTION_ROLENR || decprior2==WR_HISTORY_FROMASSUMPTION_ROLENR)) ||
      ((decprior2==WR_HISTORY_GOAL_ROLENR || decprior2==WR_HISTORY_FROMGOAL_ROLENR) &&
       (decprior1==WR_HISTORY_ASSUMPTION_ROLENR || decprior1==WR_HISTORY_FROMASSUMPTION_ROLENR)) ) {     
    resprior=WR_HISTORY_FROMGOALASSUMPTION_ROLENR;
  // #define WR_HISTORY_FROMGOAL_ROLENR 4  // some parents are goals, some are assumptions or axioms
  } else if (decprior1==WR_HISTORY_GOAL_ROLENR || decprior2==WR_HISTORY_GOAL_ROLENR ||
      decprior1==WR_HISTORY_FROMGOAL_ROLENR || decprior2==WR_HISTORY_FROMGOAL_ROLENR) {
    resprior=WR_HISTORY_FROMGOAL_ROLENR;
  // #define WR_HISTORY_FROMASSUMPTION_ROLENR 5        // some parents are assumptions, some are axioms      
  } else if (decprior1==WR_HISTORY_ASSUMPTION_ROLENR || decprior2==WR_HISTORY_ASSUMPTION_ROLENR ||
             decprior1==WR_HISTORY_FROMASSUMPTION_ROLENR || decprior2==WR_HISTORY_FROMASSUMPTION_ROLENR) {
    resprior=WR_HISTORY_FROMASSUMPTION_ROLENR;    
  // #define WR_HISTORY_FROMAXIOM_ROLENR 11            // parents are only axioms   
  } else {
    resprior=WR_HISTORY_FROMAXIOM_ROLENR;
  }
  
  //printf("\n wr_calc_history_priority2 got %d and %d and res %d\n",(int)decprior1,(int)decprior2,(int)resprior);
  if (g->deriv_depth_weight) {
    // deriv_depth_weight: one more than the deeper parent, at most WR_HISTORY_DEPTH_MAX
    resdepth=(depth1>depth2 ? depth1 : depth2)+1;
    if (resdepth>WR_HISTORY_DEPTH_MAX) resdepth=WR_HISTORY_DEPTH_MAX;
    resprior|=((gint)resdepth)<<WR_HISTORY_DEPTH_SHIFT;
  }
  return wr_encode_priority(g,resprior);
}

gint wr_build_propagate_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2) {  
  void* db=g->db;
  gptr rec;
  gint tag;
  int cutn=0;  
  int datalen=HISTORY_PREFIX_LEN+3;

  if (g->store_history) {    

    rec=wr_create_raw_history_record(g,datalen+cutn,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);

    tag=wr_encode_history_propagate(g,pos1,pos2);
    wr_set_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,cl1));
    wr_set_history_record_field(g,rec,HISTORY_PARENT2_POS,wg_encode_record(db,cl2)); 
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_calc_history_priority2(g,cl1,cl2));   
    wr_set_history_record_derived_order(g,rec);
    return wg_encode_record(db,rec); 
  } else {
    return wg_encode_int(g->db,1);
  }  
}

gint wr_build_factorial_history(glb* g, gptr cl1, int pos1, int pos2, gptr cut_clvec) {
  void* db=g->db;
  gptr rec;
  gint tag;
  int i,cutn=0;
  int datalen=HISTORY_PREFIX_LEN+2;

  if (g->store_history) {
    if (cut_clvec) {
      for(cutn=1; cutn<(int)(cut_clvec[0]) && (gptr)(cut_clvec[cutn])!=NULL; cutn++) {}  
      cutn=cutn-1;      
    }

    rec=wr_create_raw_history_record(g,datalen+cutn,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);
    //tag=wr_encode_history_factorial(g,pos1,pos2);
    if (pos2>=0) tag=wr_encode_history_factorial(g,pos1,pos2);
    else tag=wr_encode_history_equality_reflexive(g,pos1);
    wr_set_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,cl1));
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_calc_history_priority2(g,cl1,NULL));
    for(i=0; i<cutn; i++) {
      wr_set_history_record_field(g,rec,datalen+i,wg_encode_record(db,(gptr)(cut_clvec[i+1])));
    }
    wr_set_history_record_derived_order(g,rec);
    if (WR_AVATAR(g)) wr_avatar_history(g,rec);
    return wg_encode_record(db,rec);     
  } else {
    return wg_encode_int(g->db,1);
  }  
}


gint wr_build_propinst_history(glb* g, gptr cl1, gint term, gptr cut_clvec) {
  void* db=g->db;
  gptr rec;
  gint tag;
  int i,cutn=0;
  int datalen=HISTORY_PREFIX_LEN+3;

  if (g->store_history) {
    if (cut_clvec) {
      for(cutn=1; cutn<(int)(cut_clvec[0]) && (gptr)(cut_clvec[cutn])!=NULL; cutn++) {}  
      cutn=cutn-1;      
    }
    rec=wr_create_raw_history_record(g,datalen+cutn,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);
    //tag=wr_encode_history_factorial(g,pos1,pos2);
    tag=wr_encode_history_propinst(g);   
    wr_set_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,cl1));
    wr_set_history_record_field(g,rec,HISTORY_PARENT2_POS,term);
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_calc_history_priority2(g,cl1,NULL));
    for(i=0; i<cutn; i++) {
      wr_set_history_record_field(g,rec,datalen+i,wg_encode_record(db,(gptr)(cut_clvec[i+1])));
    }
    wr_set_history_record_derived_order(g,rec);
    return wg_encode_record(db,rec);     
  } else {
    return wg_encode_int(g->db,1);
  }  
}


gint wr_build_extprop_history(glb* g) {  
  void* db=g->db;
  gptr rec; 
  gint tag;
  int datalen=HISTORY_PREFIX_LEN;
  gint encpriority;
  //gint encname;

  if (g->store_history) {
    rec=wr_create_raw_history_record(g,datalen+1,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);
    wr_set_history_clid(g,rec);
    tag=wr_encode_history_extprop(g);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    encpriority=wr_encode_priority(g,0);    
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,encpriority);         
    wr_set_history_record_derived_order(g,rec);
    return wg_encode_record(db,rec); 
  } else {
    return wg_encode_int(g->db,1);
  }  
}

gint wr_build_urr_history(glb* g, gptr const* parents, int n, gptr cuts) {
  void* db=g->db;
  int nc=0, goal=0, assumption=0;
  if (!g->store_history) return wg_encode_int(db,1);
  while (cuts && nc+1<cuts[0] && cuts[nc+1]) nc++;
  gptr rec=wr_create_raw_history_record(g,HISTORY_PARENT1_POS+n+nc,g->build_buffer);
  if (!rec) return wg_encode_null(db,NULL);
  wr_set_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,
      wg_encode_int(db,WR_HISTORY_TAG_URR<<WR_HISTORY_TAG_SHIFT));
  int urrdepth=0; // deriv_depth_weight: one more than the deepest parent
  for (int i=0; i<n+nc; i++) {
    gptr parent=(i<n ? parents[i] : (gptr)cuts[i-n+1]);
    gint pprio=wr_calc_history_priority2(g,parent,NULL);
    int role=wr_decode_priority(g,pprio);
    if ((g->deriv_depth_weight) && WR_HISTORY_DEPTH_OF(wg_decode_int(db,pprio))>urrdepth)
      urrdepth=WR_HISTORY_DEPTH_OF(wg_decode_int(db,pprio));
    if (role==WR_HISTORY_FROMGOAL_ROLENR || role==WR_HISTORY_FROMGOALASSUMPTION_ROLENR) goal=1;
    if (role==WR_HISTORY_FROMASSUMPTION_ROLENR || role==WR_HISTORY_FROMGOALASSUMPTION_ROLENR) assumption=1;
    wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS+i,wg_encode_record(db,parent));
  }
  int role=(goal ? (assumption ? WR_HISTORY_FROMGOALASSUMPTION_ROLENR : WR_HISTORY_FROMGOAL_ROLENR)
                 : (assumption ? WR_HISTORY_FROMASSUMPTION_ROLENR : WR_HISTORY_FROMAXIOM_ROLENR));
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,
    wr_encode_priority(g,role|(((gint)urrdepth)<<WR_HISTORY_DEPTH_SHIFT)));
  wr_set_history_record_derived_order(g,rec);
  if (WR_AVATAR(g)) wr_avatar_history(g,rec);
  return wg_encode_record(db,rec);
}

/* the key ground_sat: the empty clause from the ground clauses parents[0..n-1]
   (offsets) of a clausal core of PicoSAT */

gint wr_build_groundsat_history(glb* g, gptr parents, int n) {
  void* db=g->db;
  gptr rec;
  gint tag;
  int i;
  int datalen=HISTORY_PREFIX_LEN+1; // the tag, then the parents
  if (g->store_history) {
    rec=wr_create_raw_history_record(g,datalen+n,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);
    wr_set_history_clid(g,rec);
    tag=wr_encode_history_groundsat(g);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,
      (n>0 ? wr_calc_history_priority2(g,rotp(g,parents[0]),NULL) : wr_encode_priority(g,0)));
    for(i=0;i<n;i++) wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS+i,wg_encode_record(db,rotp(g,parents[i])));
    wr_set_history_record_derived_order(g,rec);
    return wg_encode_record(db,rec);
  } else {
    return wg_encode_int(g->db,1);
  }
}

/* the key ground_split. C1 | S(V): parents the split clause and the definition
   clause. ~S(V) | C2, the definition clause: no parent in the proof walk; the
   field after the tag is the clause C2 alone (for the print of the
   definition), the next one the split clause (for the role) */

gint wr_build_groundsplit_history(glb* g, gptr cl, gptr defcl) {
  void* db=g->db;
  gptr rec;
  if (!(g->store_history)) return wg_encode_int(g->db,1);
  rec=wr_create_raw_history_record(g,HISTORY_PREFIX_LEN+3,g->build_buffer);
  if (rec==NULL) return wg_encode_null(db,NULL);
  wr_set_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,wg_encode_int(db,WR_HISTORY_TAG_GROUNDSPLIT<<WR_HISTORY_TAG_SHIFT));
  wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,cl));
  wr_set_history_record_field(g,rec,HISTORY_PARENT2_POS,wg_encode_record(db,defcl));
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_get_history_record_field(g,rotp(g,wr_get_history(g,cl)),HISTORY_PRIORITY_POS));
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(db,rec);
}

gint wr_build_groundsplitdef_history(glb* g, gptr c2cl, gptr parentcl) {
  void* db=g->db;
  gptr rec;
  if (!(g->store_history)) return wg_encode_int(g->db,1);
  rec=wr_create_raw_history_record(g,HISTORY_PREFIX_LEN+3,g->build_buffer);
  if (rec==NULL) return wg_encode_null(db,NULL);
  wr_set_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,wg_encode_int(db,WR_HISTORY_TAG_GROUNDSPLITDEF<<WR_HISTORY_TAG_SHIFT));
  wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,c2cl));
  wr_set_history_record_field(g,rec,HISTORY_PARENT2_POS,wg_encode_record(db,parentcl));
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_get_history_record_field(g,rotp(g,wr_get_history(g,parentcl)),HISTORY_PRIORITY_POS));
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(db,rec);
}

/* the key ground_cc: a conflict clause has no parents (a tautology of the theory of equality) */
gint wr_build_groundcc_history(glb* g) {
  void* db=g->db;
  gptr rec;
  if (!(g->store_history)) return wg_encode_int(g->db,1);
  rec=wr_create_raw_history_record(g,HISTORY_PREFIX_LEN+3,g->build_buffer);
  if (rec==NULL) return wg_encode_null(db,NULL);
  wr_set_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,wg_encode_int(db,WR_HISTORY_TAG_GROUNDCC<<WR_HISTORY_TAG_SHIFT));
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_encode_priority(g,WR_HISTORY_AXIOM_ROLENR));
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(db,rec);
}

/* the key flatten_goal: a definition t = $gfK has no parents (an introduced
   definition of a new symbol); its role is axiom */
gint wr_build_goaldef_history(glb* g) {
  void* db=g->db;
  gptr rec;
  if (!(g->store_history)) return wg_encode_int(g->db,1);
  rec=wr_create_raw_history_record(g,HISTORY_PREFIX_LEN+3,g->build_buffer);
  if (rec==NULL) return wg_encode_null(db,NULL);
  wr_set_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,wg_encode_int(db,WR_HISTORY_TAG_GOALDEF<<WR_HISTORY_TAG_SHIFT));
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_encode_priority(g,WR_HISTORY_AXIOM_ROLENR));
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(db,rec);
}

/* the key ineq_split: a definition clause of the new predicate p has no
   parents (an introduced definition); its role is axiom. It is printed in a
   proof only, it is not in the search. */
gint wr_build_ineqdef_history(glb* g) {
  void* db=g->db;
  gptr rec;
  if (!(g->store_history)) return wg_encode_int(g->db,1);
  rec=wr_create_raw_history_record(g,HISTORY_PREFIX_LEN+3,g->build_buffer);
  if (rec==NULL) return wg_encode_null(db,NULL);
  wr_set_history_clid(g,rec);
  wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,wg_encode_int(db,WR_HISTORY_TAG_INEQDEF<<WR_HISTORY_TAG_SHIFT));
  wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_encode_priority(g,WR_HISTORY_AXIOM_ROLENR));
  wr_set_history_record_derived_order(g,rec);
  return wg_encode_record(db,rec);
}

gint wr_build_para_history(glb* g, gptr cl1, gptr cl2, int pos1, int pos2, gptr cut_clvec,
                          gint path, int leftflag, int fromflag) {  
  void* db=g->db;
  gptr rec;
  gint tag;
  int i,cutn=0;  
  int datalen=HISTORY_PREFIX_LEN+4;

  if (g->store_history) {
    if (cut_clvec) {
      for(cutn=1; cutn<(int)(cut_clvec[0]) && (gptr)(cut_clvec[cutn])!=NULL; cutn++) {}  
      cutn=cutn-1;      
    }    
    // cutn is now the nr of cut literals 
    rec=wr_create_raw_history_record(g,datalen+cutn,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);
    tag=wr_encode_history_para(g,pos1,pos2,leftflag);
    wr_set_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PATH_POS,wg_encode_int(db,path));
    wr_set_history_record_field(g,rec,HISTORY_PARA_PARENT1_POS,wg_encode_record(db,cl1));
    wr_set_history_record_field(g,rec,HISTORY_PARA_PARENT2_POS,wg_encode_record(db,cl2));
    wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,wr_calc_history_priority2(g,cl1,cl2));
    for(i=0; i<cutn; i++) {
      wr_set_history_record_field(g,rec,datalen+i,wg_encode_record(db,(gptr)(cut_clvec[i+1])));
    }
    wr_set_history_record_derived_order(g,rec);
    if (WR_AVATAR(g)) wr_avatar_history(g,rec);
    return wg_encode_record(db,rec); 
    //return wg_encode_int(g->db,g->stat_built_cl); 
  } else {
    return wg_encode_int(g->db,1);
  }  
}

gint wr_build_simplify_history(glb* g, gptr cl1, gptr cut_clvec, gptr rewrite_clvec) {
  void* db=g->db;
  gptr rec;
  gint tag;
  int i,j,cutn=0,rewriten=0;
  int datalen=HISTORY_PREFIX_LEN+2;
  if (g->store_history) {
    if (cut_clvec) {
      for(cutn=1; cutn<(int)(cut_clvec[0]) && (gptr)(cut_clvec[cutn])!=NULL; cutn++) {}
      cutn=cutn-1;      
    }
    if (rewrite_clvec) rewriten=rewrite_clvec[1]-2;
    rec=wr_create_raw_history_record(g,datalen+cutn+rewriten,g->build_buffer);
    if (rec==NULL) return wg_encode_null(db,NULL);
    //tag=wr_encode_history_factorial(g,pos1,pos2);
    tag=wr_encode_history_simplify(g);   
    wr_set_history_clid(g,rec);
    wr_set_history_record_field(g,rec,HISTORY_DERIVATION_TAG_POS,tag);
    wr_set_history_record_field(g,rec,HISTORY_PARENT1_POS,wg_encode_record(db,cl1));
    {
      gint sprio=wr_calc_history_priority2(g,cl1,NULL);
      if ((g->deriv_depth_weight) && sprio) {
        // deriv_depth_weight: a simplification keeps the depth of the clause it simplifies
        gint d=WR_HISTORY_NODEPTH(wg_decode_int(db,sprio));
        sprio=wg_encode_int(db,d|(((gint)wr_history_depth(g,wr_get_history(g,cl1)))<<WR_HISTORY_DEPTH_SHIFT));
      }
      wr_set_history_record_field(g,rec,HISTORY_PRIORITY_POS,sprio);
    }
    for(i=0; i<cutn; i++) {
      wr_set_history_record_field(g,rec,datalen+i,wg_encode_record(db,(gptr)(cut_clvec[i+1])));
    }
    for(j=0;j<rewriten;j++) {
      wr_set_history_record_field(g,rec,datalen+i+j,wg_encode_record(db,(gptr)(rewrite_clvec[j+2])));
    }
    wr_set_history_record_derived_order(g,rec);
    if (WR_AVATAR(g)) wr_avatar_history(g,rec);
    return wg_encode_record(db,rec);
    //return wg_encode_int(g->db,g->stat_built_cl); 
  } else {
    return wg_encode_int(g->db,1);
  }  
}

gint wr_build_cut_history(glb* g, gptr cl, int pos1, int pos2) {
  return wg_encode_int(g->db,2);
}

void wr_set_history(glb* g, gptr clause, gint history) {
  if (g->store_history) {
    *((gint*)clause+RECORD_HEADER_GINTS+CLAUSE_HISTORY_POS)=history;
  }  
}


gint wr_get_history(glb* g, gptr clause) {
  return *((gint*)clause+RECORD_HEADER_GINTS+CLAUSE_HISTORY_POS);
}


void wr_set_history_record_derived_order(glb* g, gptr rec) {
#ifdef RECORD_HISTORY_ORDER
  if (wg_in_attached_kb(rec)) return; // never write into a shared kb history
  wr_set_history_record_field(g,rec,HISTORY_DERIVED_ORDER_POS,
    wg_encode_int(g->db,g->stat_derived_cl));  
  wr_set_history_record_field(g,rec,HISTORY_GIVEN_ORDER_POS,
     wg_encode_int(g->db,0));    
#endif
}

void wr_set_history_record_given_order(glb* g, gptr rec) {
#ifdef RECORD_HISTORY_ORDER
  // NB! the given clause may be a copy whose CLAUSE_HISTORY_POS still points
  // at the original history record inside the shared kb: never write there
  if (g->store_history && !wg_in_attached_kb(rec)) {
    wr_set_history_record_field(g,rec,HISTORY_GIVEN_ORDER_POS,
       wg_encode_int(g->db,g->stat_given_used));  
  }   
#endif
}

void wr_set_input_history_clid(glb* g, gptr rec) {
  if (g->store_history) {
    wr_set_history_record_field(g,rec,HISTORY_CLID_POS,
       wg_encode_int(g->db,(g->shared_clid_next)));  
    (g->shared_clid_next)++;   
  } 
}

void wr_set_history_clid(glb* g, gptr rec) {
  if (g->store_history) {
    wr_set_history_record_field(g,rec,HISTORY_CLID_POS,
       wg_encode_int(g->db,(g->local_clid_next)));  
    (g->local_clid_next)++;   
  } 
}

gint wr_get_history_clid(glb* g, gptr rec) {
  gint tmp;
  if (g->store_history) {
    tmp=wr_get_history_record_field(g,rec,HISTORY_CLID_POS);
    return wg_decode_int(g->db,tmp);      
  } else {
    return 0;
  }
}

gint wr_get_clid(glb* g, gptr clause) {
  gint history;
  gptr historyptr;
  
  history=wr_get_history(g,clause);
  historyptr=otp(g->db,history);
  return wr_get_history_clid(g,historyptr);
}


/* -------- encodings ------- */

gint wr_encode_history_resolve(glb* g, int pos1, int pos2) {
  int n1,n2,n;

  n1=pos1;
  if (n1>255) n1=255;
  n2=pos2;
  if (n2>255) n2=255;
  n=WR_HISTORY_TAG_RESOLVE<<WR_HISTORY_TAG_SHIFT | n1<<WR_HISTORY_POS1_SHIFT | n2;    
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_instgen(glb* g, int pos1, int pos2) {
  int n1,n2,n;

  n1=pos1;
  if (n1>255) n1=255;
  n2=pos2;
  if (n2>255) n2=255;
  n=WR_HISTORY_TAG_INSTGEN<<WR_HISTORY_TAG_SHIFT | n1<<WR_HISTORY_POS1_SHIFT | n2;    
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_arithinst(glb* g) {
  return wg_encode_int(g->db,WR_HISTORY_TAG_ARITHINST<<WR_HISTORY_TAG_SHIFT);
}

gint wr_encode_history_propagate(glb* g, int pos1, int pos2) {
  int n1,n2,n;

  n1=pos1;
  if (n1>255) n1=255;
  n2=pos2;
  if (n2>255) n2=255;
  n=WR_HISTORY_TAG_PROPAGATE<<WR_HISTORY_TAG_SHIFT | n1<<WR_HISTORY_POS1_SHIFT | n2;    
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_factorial(glb* g, int pos1, int pos2) {
  int n1,n2,n;

  n1=pos1;
  if (n1>255) n1=255;
  n2=pos2;
  if (n2<0) n2=0;
  if (n2>255) n2=255;
  n=WR_HISTORY_TAG_FACTORIAL<<WR_HISTORY_TAG_SHIFT | n1<<WR_HISTORY_POS1_SHIFT | n2;    
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_propinst(glb* g) {
  int n;
 
  n=WR_HISTORY_TAG_PROPINST<<WR_HISTORY_TAG_SHIFT;    
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_extprop(glb* g) {
  int n;
 
  n=WR_HISTORY_TAG_EXTPROP<<WR_HISTORY_TAG_SHIFT;    
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_groundsat(glb* g) {
  int n;
  n=WR_HISTORY_TAG_GROUNDSAT<<WR_HISTORY_TAG_SHIFT;
  return wg_encode_int(g->db,n);
}


gint wr_encode_history_equality_reflexive(glb* g, int pos1) {
  int n1,n;

  n1=pos1;
  if (n1>255) n1=255;
  n=WR_HISTORY_TAG_EQUALITY_REFLEXIVE<<WR_HISTORY_TAG_SHIFT | n1<<WR_HISTORY_POS1_SHIFT;
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_para(glb* g, int pos1, int pos2, int leftflag) {
  int n1,n2,n;

  n1=pos1;
  if (n1>255) n1=255;
  n2=pos2;
  if (n2>255) n2=255;
  n=WR_HISTORY_TAG_PARA<<WR_HISTORY_TAG_SHIFT | n1<<WR_HISTORY_POS1_SHIFT | n2;   
  if (leftflag) n=n | (1<<WR_HISTORY_EXTRA_SHIFT);
  return wg_encode_int(g->db,n);
}

gint wr_encode_history_simplify(glb* g) {
  int n;

  n=WR_HISTORY_TAG_SIMPLIFY<<WR_HISTORY_TAG_SHIFT;    
  return wg_encode_int(g->db,n);
}

int wr_get_history_tag(glb* g, gint head) {
  return (head>>WR_HISTORY_TAG_SHIFT)&WR_HISTORY_TAG_BITS;
}

int wr_get_history_extra(glb* g, gint head) {
  return (head>>WR_HISTORY_EXTRA_SHIFT)&WR_HISTORY_EXTRA_BITS;
}

int wr_get_history_pos1(glb* g, gint head) {
  return (head>>WR_HISTORY_POS1_SHIFT)&WR_HISTORY_POS_BITS;
}

int wr_get_history_pos2(glb* g, gint head) {
  return head&WR_HISTORY_POS_BITS;
}


/* --------- printing history --------- */


void wr_show_history(glb* g, gint history) {
  void* db=g->db;
  int htype;
  void* assoc=NULL;
  void* mpool;
  int clnr=1;
  char namebuf[20];
  gptr ans;
  //gint anshistory;
  
  //if (!(g->store_history)) return;
  wr_show_result(g,history);
  return;
 
  if (((g->answers)[1])>2 && (gptr)((g->answers)[2])!=NULL) {
    printf("\nanswer: ");
    ans=(gptr)((g->answers)[2]);
    wr_print_clause(g,ans);
  }

  if (!(g->store_history)) return;
  
  mpool=wg_create_mpool(db,1000000);
  if (!mpool) return;
  //wr_printf("\nproof:\n");
  htype=wg_get_encoded_type(db,history);  
  if (htype!=WG_RECORDTYPE) {
    wr_print_simpleterm_otter(g,history,1);
  } else {
    wr_flatten_history(g,mpool,history,NULL,0,&clnr,&assoc);
  }  
  assoc=wg_reverselist(db,mpool,assoc); 
  wr_print_flat_history(g,mpool,clnr,&assoc);
  // print last step
  snprintf(namebuf,19,"%d",clnr++);
  if (((g->answers)[1])>2 && (gptr)((g->answers)[2])!=NULL) {
    wr_print_one_history(g,mpool,history,(gptr)((g->answers)[2]),namebuf,clnr-1,&assoc);
  } else {
    wr_print_one_history(g,mpool,history,NULL,namebuf,clnr-1,&assoc);
  }    
  //wr_printf("\n\n");
 
  wg_free_mpool(db,mpool);
}
 
/*
  build alist of enumerations of clauses found in history with nrs from 1...N
    ((clX . 1)....(clZ . N))
*/


/*
  Proof flattening without recursion.

  wr_flatten_history numbers the clauses of a proof in the order of a
  depth-first walk over the parents of each history record: the parents of
  a parent are numbered before the parent, and the parents of one record are
  taken in the order of their fields. The walk uses an explicit stack, so a
  parent chain of any length does not overflow the C stack. A hash set of
  the numbered clauses replaces the scan of the association list. The
  numbers and the list are the same as those of the former recursive walk.
  The set and the stack use malloc, not wr_malloc, so that the printed
  memory statistics stay the same.
*/

typedef struct {
  gint* keys;   // clause offsets, 0 = empty slot
  gint size;    // power of 2
  gint count;
} wr_flat_set;

static gint wr_flat_set_slot(wr_flat_set* s, gint key) {
  uint64_t h=((uint64_t)key>>3)*(uint64_t)0x9E3779B97F4A7C15ULL;
  gint i=(gint)((h^(h>>29))&(uint64_t)(s->size-1));
  while (s->keys[i] && s->keys[i]!=key) i=(i+1)&(s->size-1);
  return i;
}

static int wr_flat_set_has(wr_flat_set* s, gint key) {
  return s->keys[wr_flat_set_slot(s,key)]==key;
}

static int wr_flat_set_add(wr_flat_set* s, gint key) {
  gint i;
  if ((s->count+1)*2 > s->size) {
    wr_flat_set ns;
    ns.size=(s->size)*2;
    ns.count=0;
    ns.keys=sys_malloc(sizeof(gint)*ns.size);
    if (!ns.keys) return 0;
    memset(ns.keys,0,sizeof(gint)*ns.size);
    for(i=0;i<s->size;i++) {
      if (s->keys[i]) {
        ns.keys[wr_flat_set_slot(&ns,s->keys[i])]=s->keys[i];
        ns.count++;
      }
    }
    sys_free(s->keys);
    *s=ns;
  }
  i=wr_flat_set_slot(s,key);
  if (!s->keys[i]) {
    s->keys[i]=key;
    s->count++;
  }
  return 1;
}

// add cl to the association list with the next number, unless already there
static int wr_flat_addcl(glb* g, void* mpool, gint cl, int* clnr, void **assoc,
                         wr_flat_set* seen) {
  void* db=g->db;
  void *n, *newassoc;
  char namebuf[20];

  if (wr_flat_set_has(seen,cl)) return 1;
  snprintf(namebuf,19,"%d",(*clnr)++);
  n=wg_mklist2(db,mpool,wg_mkatom(db,mpool,WG_STRTYPE,namebuf,NULL),(void *)(gint)((*clnr)-1));
  if (!n) return 0;
  newassoc=wg_add_assoc(db,mpool,(void *)cl,n,*assoc);
  if (!newassoc) return 0;
  *assoc=newassoc;
  return wr_flat_set_add(seen,cl);
}

// one history record on the explicit stack of the walk
typedef struct {
  gint history;
  int kind;      // 0: no parents; 1: arithinst parent; 2: arithinst cuts; 3: other tags
  int i;         // next field to look at
  int len;       // record length of the history
  int tag;
  int cutpos;    // arithinst: position of the cut count
  int cutcount;  // arithinst: number of cuts
  gint pending;  // parent whose own parents are being walked, 0 if none
} wr_flat_frame;

// set up a frame for one history record: decide its kind
static void wr_flat_frame_init(glb* g, wr_flat_frame* f, gint history) {
  void* db=g->db;
  gint head;
  int dechead;

  f->history=history;
  f->kind=0;
  f->i=0;
  f->pending=0;
  if (!history) return;
  f->len=wg_get_record_len(db,otp(db,history));
  // an input history has HISTORY_PREFIX_LEN fields and no derivation tag
  if (f->len<=HISTORY_DERIVATION_TAG_POS) return;
  head=wr_get_history_record_field(db,otp(db,history),HISTORY_DERIVATION_TAG_POS);
  if (wg_get_encoded_type(db,head)!=WG_INTTYPE) return;
  dechead=wg_decode_int(db,head);
  f->tag=wr_get_history_tag(g,dechead);
  if (f->tag==WR_HISTORY_TAG_ARITHINST) {
    f->kind=1;
  } else if (f->tag==WR_HISTORY_TAG_RESOLVE || f->tag==WR_HISTORY_TAG_FACTORIAL ||
             f->tag==WR_HISTORY_TAG_PARA || f->tag==WR_HISTORY_TAG_EQUALITY_REFLEXIVE ||
             f->tag==WR_HISTORY_TAG_SIMPLIFY || f->tag==WR_HISTORY_TAG_PROPAGATE ||
             f->tag==WR_HISTORY_TAG_PROPINST || f->tag==WR_HISTORY_TAG_INSTGEN ||
             f->tag==WR_HISTORY_TAG_GROUNDSAT || f->tag==WR_HISTORY_TAG_URR ||
             f->tag==WR_HISTORY_TAG_AVATAR ||
             f->tag==WR_HISTORY_TAG_GROUNDSPLIT) {
    f->kind=3;
    if (f->tag==WR_HISTORY_TAG_PARA) f->i=HISTORY_PARA_PARENT1_POS;
    else f->i=HISTORY_PARENT1_POS;
  }
}

/* next parent of frame f that is not numbered yet, or 0 when the frame is
   done; returns -1 when the record is malformed (the former code returned
   from this record without numbering its remaining parents) */
static gint wr_flat_next_parent(glb* g, wr_flat_frame* f, wr_flat_set* seen) {
  void* db=g->db;
  gint cl1;
  int subst_count;

  if (f->kind==1) {
    f->kind=2;
    cl1=wr_get_history_record_field(g,otp(db,f->history),HISTORY_ARITH_PARENT_POS);
    if (!wr_flat_set_has(seen,cl1)) return cl1;
  }
  if (f->kind==2 && f->i==0) {
    subst_count=wg_decode_int(db,wr_get_history_record_field(
      g,otp(db,f->history),HISTORY_ARITH_SUBST_COUNT_POS));
    if (subst_count<1 || subst_count>2) return -1;
    f->cutpos=HISTORY_ARITH_CUT_COUNT_POS(subst_count);
    f->cutcount=wg_decode_int(db,wr_get_history_record_field(
      g,otp(db,f->history),f->cutpos));
    f->i=1;
  }
  if (f->kind==2) {
    while (f->i-1<f->cutcount && f->cutpos+f->i<f->len) {
      cl1=wr_get_history_record_field(g,otp(db,f->history),f->cutpos+f->i);
      f->i++;
      if (!wr_flat_set_has(seen,cl1)) return cl1;
    }
    return 0;
  }
  if (f->kind==3) {
    while (f->i<f->len) {
      if (f->tag==WR_HISTORY_TAG_PROPINST && f->i==HISTORY_PARENT2_POS) {
        // instantiation term, not a clause
        f->i++;
        continue;
      }
      cl1=wr_get_history_record_field(g,otp(db,f->history),f->i);
      f->i++;
      if (!wr_flat_set_has(seen,cl1)) return cl1;
    }
  }
  return 0;
}

gptr wr_flatten_history(glb* g, void* mpool, gint history, gptr cl, int depth, int* clnr, void **assoc) {
  void* db=g->db;
  wr_flat_set seen;
  wr_flat_frame* stack;
  int top, cap=1024;
  gint next, done;
  void* res;

  UNUSED(cl);
  UNUSED(depth);
  if (!history) return NULL;
  seen.size=1024;
  seen.count=0;
  seen.keys=sys_malloc(sizeof(gint)*seen.size);
  stack=sys_malloc(sizeof(wr_flat_frame)*cap);
  if (!seen.keys || !stack) {
    if (seen.keys) sys_free(seen.keys);
    if (stack) sys_free(stack);
    return NULL;
  }
  memset(seen.keys,0,sizeof(gint)*seen.size);
  // the clauses already in the list count as numbered
  for(res=*assoc; res && wg_ispair(db,res); res=wg_rest(db,res)) {
    if (!wr_flat_set_add(&seen,(gint)wg_first(db,wg_first(db,res)))) break;
  }
  top=0;
  wr_flat_frame_init(g,&stack[0],history);
  while (top>=0) {
    wr_flat_frame* f=&stack[top];
    done=0;
    if (f->pending) {
      // the parents of the pending parent are numbered: number the parent
      next=f->pending;
      f->pending=0;
      if (!wr_flat_addcl(g,mpool,next,clnr,assoc,&seen)) done=1;
    }
    if (!done) {
      next=wr_flat_next_parent(g,f,&seen);
      if (next>0 || next<-1) {
        // walk the parents of this parent first
        f->pending=next;
        if (top+1>=cap) {
          wr_flat_frame* ns=sys_realloc(stack,sizeof(wr_flat_frame)*cap*2);
          if (!ns) break;
          stack=ns;
          cap=cap*2;
        }
        top++;
        wr_flat_frame_init(g,&stack[top],wr_get_history(g,otp(db,next)));
        continue;
      }
      done=1;
    }
    // this record is done; its parent frame numbers it next
    top--;
  }
  sys_free(seen.keys);
  sys_free(stack);
  return *assoc;
}

int wr_flatten_history_addcl(glb* g, void* mpool, gint cl, int* clnr, void **assoc) {
  void* db=g->db;
  char* n;
  void *tmp, *newassoc;
  char namebuf[20];
  
  tmp=wg_get_assoc(db,(void *)cl,*assoc);
  if (tmp) {
    //printf("\nfound\n");
    n=wg_rest(db,tmp);
  } else {
    //printf("\not found\n");
    snprintf(namebuf,19,"%d",(*clnr)++);
    //n=wg_mklist2(db,mpool,wg_mkatom(db,mpool,WG_STRTYPE,namebuf,NULL),(*clnr)-1);
    n=wg_mklist2(db,mpool,wg_mkatom(db,mpool,WG_STRTYPE,namebuf,NULL),(void *)(gint)((*clnr)-1));
    if (!n) return 0;
    newassoc=wg_add_assoc(db,mpool,(void *)cl,n,*assoc);
    if (!newassoc) return 0;
    *assoc=newassoc;
  } 
  return 1;
}  


char* wr_print_flat_history(glb* g, void* mpool, int maxclnr, void **assoc) {
  void* db=g->db;  
  void *flat, *part, *tmp;
  gint cl, history; 
  char namebuf[20];
  int num;
  
  // print all proof steps before last
  flat=*assoc; 
  if (flat) {
    for(part=flat; wg_ispair(db,part); part=wg_rest(db,part)) {
      tmp=wg_first(db,part);   
      cl=(gint)(wg_first(db,tmp));
      history=wr_get_history(g,rotp(g,cl));      
      num=(int)(gint)(wg_nth(db,tmp,2));
      snprintf(namebuf,19,"%d",num);
      wr_print_one_history(g,mpool,history,rotp(g,cl),namebuf,maxclnr,assoc);     
    }
  }
  return NULL;
}

char* wr_print_one_history
        (glb* g, void* mpool, gint history, gptr cl, char* clns, int maxclnr, void **assoc) {
  void* db=g->db;
  int htype,tag,dechead;
  void *tmp1;
  gint head, cl1, path, name;
  char* namestr;
  //char *n, *n1;
  int pos1, pos2, num, len, i, termpos, leftflag;
  char namebuf1[20];  
  char orderbuf[80];
  gptr historyptr;
#ifdef SHOW_HISTORY_ORDER  
  int o1,o2;
#endif
  if (!history) {
    // empty history
    wr_printf("\n %s: [] ",clns);
    if (!cl) {
      wr_printf("false");
    } else {
      wr_print_clause(g,cl);   
    } return clns;
  } 
#ifdef SHOW_HISTORY_ORDER
  o1=wr_get_history_record_field(g,otp(db,history),HISTORY_DERIVED_ORDER_POS);
  o2=wr_get_history_record_field(g,otp(db,history),HISTORY_GIVEN_ORDER_POS);
  snprintf(orderbuf,79," %8ld %6ld",wg_decode_int(db,o1),wg_decode_int(db,o2));
#else
  orderbuf[0]=(char)0;      
#endif  
  len=wg_get_record_len(db,otp(db,history)); 
  if (len==HISTORY_PREFIX_LEN) {
    // input clause
    wr_printf("\n %s:%s [in",clns,orderbuf);
    historyptr=otp(db,history);    
    name = wr_get_history_record_field(db,historyptr,HISTORY_NAME_POS);
    if (name && wg_get_encoded_type(db,name)==WG_STRTYPE) {
      namestr=wg_decode_str(db,name);
      wr_printf(",%s",namestr);
    } else if (name && wg_get_encoded_type(db,name)==WG_INTTYPE) {
      wr_printf(",%d",(int)(wg_decode_int(db,name)));
    }   
    if (g->print_history_extra) wr_print_history_extra(g,history);
    else {
      wr_printf("] ");    
    }
    if (!cl) {
      wr_printf("false");
    } else {
      wr_print_clause(g,cl);   
    } 
    return clns;
  } 
  head=wr_get_history_record_field(db,otp(db,history),HISTORY_DERIVATION_TAG_POS);
  htype=wg_get_encoded_type(db,head);
  if (htype!=WG_INTTYPE) return NULL;
  dechead=wg_decode_int(db,head);
  tag=wr_get_history_tag(g,dechead);
  pos1=wr_get_history_pos1(g,dechead);
  pos2=wr_get_history_pos2(g,dechead);
  //printf("\n dechead %d tag %d pos1 %d pos2 %d \n",dechead,tag,pos1,pos2);
  if (tag==WR_HISTORY_TAG_ARITHINST) {
    int subst_count=wg_decode_int(db,wr_get_history_record_field(
      g,otp(db,history),HISTORY_ARITH_SUBST_COUNT_POS));
    int cut_count_pos=HISTORY_ARITH_CUT_COUNT_POS(subst_count);
    int cut_count=wg_decode_int(db,wr_get_history_record_field(
      g,otp(db,history),cut_count_pos));
    cl1=wr_get_history_record_field(g,otp(db,history),HISTORY_ARITH_PARENT_POS);
    tmp1=wg_get_assoc(db,(void*)cl1,*assoc);
    num=(int)(gint)(wg_nth(db,tmp1,2));
    wr_printf("\n %s:%s [arithinst, %d",clns,orderbuf,num);
    for(i=0;i<subst_count;i++) {
      int var=wg_decode_int(db,wr_get_history_record_field(
        g,otp(db,history),HISTORY_ARITH_VAR_POS(i)));
      gint value=wr_get_history_record_field(g,otp(db,history),
                                             HISTORY_ARITH_VALUE_POS(i));
      wr_printf(", V%d=",var);
      wr_print_term(g,value);
    }
    for(i=0;i<cut_count;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),cut_count_pos+1+i);
      tmp1=wg_get_assoc(db,(void*)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      wr_printf(", %d",num);
    }
    wr_printf("] ");
    if (!cl) {
      wr_printf("false");
    } else {
      wr_print_clause(g,cl);
    }
  } else if (tag==WR_HISTORY_TAG_RESOLVE || tag==WR_HISTORY_TAG_PROPAGATE
     || tag==WR_HISTORY_TAG_INSTGEN) {
    if (tag==WR_HISTORY_TAG_RESOLVE) {
      wr_printf("\n %s:%s [mp, ",clns,orderbuf);
    } else if (tag==WR_HISTORY_TAG_INSTGEN) {
      wr_printf("\n %s:%s [instgen, ",clns,orderbuf);
    } else {
      wr_printf("\n %s:%s [fmp, ",clns,orderbuf);
    }
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      if (i==1+HISTORY_DERIVATION_TAG_POS) {
        if (pos1) {
          wr_printf("%s.%d",namebuf1,pos1);
        } else {
          wr_printf("%s",namebuf1);
        }  
      } else if (i==2+HISTORY_DERIVATION_TAG_POS) {
        if (pos2) {
          wr_printf("%s.%d",namebuf1,pos2);
        } else {
          wr_printf("%s",namebuf1);
        }  
      } else {
       wr_printf("%s",namebuf1);
      }    
      if (i<len-1) wr_printf(", ");
    }    
    if (g->print_history_extra) wr_print_history_extra(g,history);
    else {
      wr_printf("] ");
    }
    if (!cl) {
      wr_printf("false");
    } else wr_print_clause(g,cl);   
   
  } else if (tag==WR_HISTORY_TAG_FACTORIAL) {
    wr_printf("\n %s:%s [merge, ",clns,orderbuf);
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      if (i==1+HISTORY_DERIVATION_TAG_POS) {
        wr_printf("%s.%d.%d",namebuf1,pos1,pos2);       
      } else {
       wr_printf("%s",namebuf1);
      }    
      if (i<len-1) wr_printf(", ");
    }    
    if (g->print_history_extra) wr_print_history_extra(g,history);
    else {
      wr_printf("] ");  
    } if (!cl) {
      wr_printf("false");
    } else wr_print_clause(g,cl);  
   
   } else if (tag==WR_HISTORY_TAG_PROPINST) {
    wr_printf("\n %s:%s [propinst, ",clns,orderbuf);
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      if (i==HISTORY_PARENT2_POS) {
        // instantiation term
        wr_print_term(g,cl1);
      } else {
        tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
        num=(int)(gint)(wg_nth(db,tmp1,2));
        snprintf(namebuf1,19,"%d",num);
        if (i==1+HISTORY_DERIVATION_TAG_POS) {
          wr_printf("%s.%d.%d",namebuf1,pos1,pos2);       
        } else {
        wr_printf("%s",namebuf1);
        }    
      }  
      if (i<len-1) wr_printf(", ");
    }    
    if (g->print_history_extra) wr_print_history_extra(g,history);
    else {
      wr_printf("] ");  
    } if (!cl) {
      wr_printf("false");
    } else wr_print_clause(g,cl);  

   } else if (tag==WR_HISTORY_TAG_EQUALITY_REFLEXIVE) {
    wr_printf("\n %s:%s [r=, ",clns,orderbuf);
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      if (i==1+HISTORY_DERIVATION_TAG_POS) {
        wr_printf("%s.%d",namebuf1,pos1);       
      } else {
       wr_printf("%s",namebuf1);
      }    
      if (i<len-1) {
        wr_printf(", ");
      }  
    }     
    if (g->print_history_extra) wr_print_history_extra(g,history);
    else {
      wr_printf("] ");  
    } 
    if (!cl) {
      wr_printf("false");
    } else wr_print_clause(g,cl);    

  } else if (tag==WR_HISTORY_TAG_PARA) {
    wr_printf("\n %s:%s [=, ",clns,orderbuf);    
    leftflag=wr_get_history_extra(g,dechead);
    path=wr_get_history_record_field(g,otp(db,history),HISTORY_PATH_POS);   
    termpos=wr_decode_para_termpath_pos(g,wg_decode_int(db,path));    
    for(i=HISTORY_PARA_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);     
      if (i==2+HISTORY_DERIVATION_TAG_POS) {        
        if (pos1) {
          if (!leftflag) {
            wr_printf("%s.%d.R",namebuf1,pos1);
          } else {
            wr_printf("%s.%d.L",namebuf1,pos1);
          }  
        } else {
          if (leftflag) {
            wr_printf("%s",namebuf1);
          } else {
            wr_printf("%s.0.R",namebuf1);
          }  
        }  
      } else if (i==3+HISTORY_DERIVATION_TAG_POS) {
        if (pos2) {
          wr_printf("%s.%d.%d",namebuf1,pos2,termpos);
        } else {
          wr_printf("%s.0.%d",namebuf1,termpos);
        }  
      } else {
       wr_printf("%s",namebuf1);
      }    
      if (i<len-1) wr_printf(", ");
    }   
    if (g->print_history_extra) wr_print_history_extra(g,history);
    else {
      wr_printf("] ");  
    }
    if (!cl) {
      wr_printf("false");
    } else {
      wr_print_clause(g,cl);   
      //wg_print_record(db,cl);
    }  
  } else if (tag==WR_HISTORY_TAG_SIMPLIFY) {
    wr_printf("\n %s:%s [simp, ",clns,orderbuf);    
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      wr_printf("%s",namebuf1);          
      if (i<len-1) wr_printf(", ");
    }      
    if (g->print_history_extra) wr_print_history_extra(g,history);
    else {
      wr_printf("] ");  
    }
    if (!cl) {
      wr_printf("false");
    } else wr_print_clause(g,cl); 
  } else if (tag==WR_HISTORY_TAG_GROUNDSAT || tag==WR_HISTORY_TAG_URR) {
    const char* rule=(tag==WR_HISTORY_TAG_URR ? "urr" : "sat");
    wr_printf("\n %s:%s [%s, ",clns,orderbuf,rule);
    for(i=HISTORY_PARENT1_POS;i<len;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      snprintf(namebuf1,19,"%d",num);
      wr_printf("%s",namebuf1);
      if (i<len-1) wr_printf(", ");
    }
    wr_printf("] ");
    if (!cl) {
      wr_printf("false");
    } else {
      wr_print_clause(g,cl);
    }
  } else if (tag==WR_HISTORY_TAG_GROUNDSPLIT) {
    // the key ground_split: C1 | S(V) from the split clause and the definition clause
    for(i=HISTORY_PARENT1_POS;i<=HISTORY_PARENT2_POS;i++) {
      cl1=wr_get_history_record_field(g,otp(db,history),i);
      tmp1=wg_get_assoc(db,(void *)cl1,*assoc);
      num=(int)(gint)(wg_nth(db,tmp1,2));
      if (i==HISTORY_PARENT1_POS) { wr_printf("\n %s:%s [split, %d, ",clns,orderbuf,num); }
      else { wr_printf("%d] ",num); }
    }
    wr_print_clause(g,cl);
  } else if (tag==WR_HISTORY_TAG_GROUNDSPLITDEF) {
    wr_printf("\n %s:%s [splitdef] ",clns,orderbuf);
    wr_print_clause(g,cl);
  } else if (tag==WR_HISTORY_TAG_GROUNDCC) {
    wr_printf("\n %s:%s [congruence] ",clns,orderbuf);
    wr_print_clause(g,cl);
  } else if (tag==WR_HISTORY_TAG_GOALDEF) {
    wr_printf("\n %s:%s [goaldef] ",clns,orderbuf);
    wr_print_clause(g,cl);
  } else if (tag==WR_HISTORY_TAG_INEQDEF) {
    wr_printf("\n %s:%s [ineqdef] ",clns,orderbuf);
    wr_print_clause(g,cl);
  }
  return clns;
}

void wr_print_history_extra(glb* g, gint history) {
  void* db=g->db;
  gint priority, decprior;
  gptr historyptr;

  historyptr=otp(db,history);
  priority = wr_get_history_record_field(db,historyptr,HISTORY_PRIORITY_POS);
  decprior=wr_decode_priority(g,priority);
  if (decprior==WR_HISTORY_GOAL_ROLENR) {
    wr_printf(",goal] ");
  } else if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) {
    wr_printf(",assumption] ");
  } else if (decprior==WR_HISTORY_FROMGOALASSUMPTION_ROLENR) {
    wr_printf(",fromga] "); 
  } else if (decprior==WR_HISTORY_FROMGOAL_ROLENR) {
    wr_printf(",fromgoal] ");
  } else if (decprior==WR_HISTORY_FROMASSUMPTION_ROLENR) {
    wr_printf(",fromassumption] ");
  } else if (decprior==WR_HISTORY_AXIOM_ROLENR) {
    wr_printf(",axiom] ");
  } else if (decprior==WR_HISTORY_FROMAXIOM_ROLENR) {
    wr_printf(",fromaxiom] ");
  } else if (decprior==WR_HISTORY_EXTAXIOM_ROLENR) {
    wr_printf(",extaxiom] ");
  } else if (decprior) {
    wr_printf(", dp %d] ",(int)decprior);
  } else {
    wr_printf("] ");
  }  
}

/*
  print a history without operation or parents: just a name and role

  this is used in otterprint

*/

void wr_print_clause_name_history(glb* g, gint history) {
  void* db=g->db; 
  int len;
  gptr historyptr;  
  char* namestr;
  gint name, priority, decprior;

  if (!history) {
    // empty history
    wr_printf("[] ");   
    return;
  } 
  historyptr=otp(db,history);
  len=wg_get_record_len(db,historyptr); 
  if (len==HISTORY_PREFIX_LEN) {
    // input clause    
    priority = wr_get_history_record_field(db,historyptr,HISTORY_PRIORITY_POS);
    name = wr_get_history_record_field(db,historyptr,HISTORY_NAME_POS);
    if (name && wg_get_encoded_type(db,name)==WG_STRTYPE) {
      namestr=wg_decode_str(db,name);
      wr_printf("[%s",namestr);
    } else if (name && wg_get_encoded_type(db,name)==WG_INTTYPE) {
      wr_printf("[%d",(int)(wg_decode_int(db,name)));
    } else {
      wr_printf("[");
    }
    decprior=wr_decode_priority(g,priority);
    if (decprior==WR_HISTORY_GOAL_ROLENR) {
      wr_printf(",goal] ");
    } else if (decprior==WR_HISTORY_ASSUMPTION_ROLENR) {
      wr_printf(",assumption] ");
    } else if (decprior==WR_HISTORY_FROMGOALASSUMPTION_ROLENR) {
      wr_printf(",fromga] ");
    } else if (decprior==WR_HISTORY_FROMASSUMPTION_ROLENR) {
      wr_printf(",fromassumption] ");
    } else if (decprior==WR_HISTORY_AXIOM_ROLENR) {
      wr_printf(",axiom] ");
    } else if (decprior==WR_HISTORY_FROMAXIOM_ROLENR) {
      wr_printf(",fromaxiom] ");
    } else if (decprior==WR_HISTORY_EXTAXIOM_ROLENR) {
      wr_printf(",extaxiom] ");
    } else if (decprior) {
      wr_printf(", dp %d] ",(int)decprior);
    } else {
      wr_printf("] ");     
    }  
    return;
  } else {
    // not an input clause
    wr_printf("[] ");
  }
}


/* --------- printing history to a string --------- */


/* the print token (Reasoner/rmain.c): a process that does not get it prints
   nothing and exits with 3, which the parent of the forks reads as no proof */
static void wr_print_token_or_exit(glb* g, char* buf) {
  if (wr_take_print_token()) return;
  if (buf) wr_free(g,buf);
  fflush(stdout);
#ifndef _WIN32
  _exit(3);
#endif
}

int wr_show_result(glb* g, gint history) {
  void* db=g->db;
  int htype;
  void* assoc=NULL;
  void* mpool=NULL;
  int clnr=1;
  char namebuf[20];
  gptr ans;
  char* buf;
  int ansnr, blen, bpos;
  FILE* outfile; 
  /*
  printf("\n%d\n",(dbmemsegh(db)->tptp));
  printf("\n%d\n",(g->print_tptp));
  printf("\n%d\n",(g->print_clauses_tptp));
  printf("\n%d\n",(g->print_proof_tptp));
  */
  // create buf for printing
  namebuf[0]=0;
  blen=1000;
  bpos=0;
  buf=wr_malloc(g,blen);
  if (buf==NULL) {   
    return -1;
  }   
  {
    // room for the lines up to the SZS status line: the file name occurs
    // twice and the strategy text once, each of any length
    long need=bpos+300;
    if (g->filename) need+=2*(long)strlen(g->filename);
    need+=(long)strlen(g->guidetext);
#ifdef TPTP
    if (wr_helper_stage>0) need+=(long)strlen(special_stage_callkeys(wr_helper_stage-1));
#endif
    if (need>1000000000L || !wr_str_guarantee_space(g,&buf,&blen,(int)need)) {
      if (buf) wr_free(g,buf);
      return -1;
    }
  }
  if (((g->answers)[1])<=2) {
    // no results
    if (g->print_json) {
      bpos+=snprintf(buf+bpos,blen-bpos,"{\"result\": \"unknown\"}\n");
    } else {
      bpos+=snprintf(buf+bpos,blen-bpos,"result: unknown\n");
    }  
    if (buf) wr_free(g,buf);
    return 0;
  } 
  // here we have some results
  if (g->print_json) {
    if ((g->print_level_flag)>=12) {
      bpos+=snprintf(buf+bpos,blen-bpos,"\n\n");
    }        
    if (g->print_level_flag<10) {
      bpos+=snprintf(buf+bpos,blen-bpos,"{\"result\": \"proof found\"}\n");          
    } else {  
      bpos+=snprintf(buf+bpos,blen-bpos,"{\"result\": \"proof found\",\n");    
      bpos+=snprintf(buf+bpos,blen-bpos,"\n\"answers\": [\n");
    }
  } else {
    if ((g->print_level_flag)>=12) {
        bpos+=snprintf(buf+bpos,blen-bpos,"\n\n");
    }        
#ifdef TPTP        
    bpos+=snprintf(buf+bpos,blen-bpos,
          "result: proof found\n"); 
    if ((g->filename) && ((g->print_level_flag)>=10) && 
        (strstr(g->filename,"input_text")==NULL) &&
        (strstr(g->filename,"input_jstext")==NULL)) {
      bpos+=snprintf(buf+bpos,blen-bpos,
        "for %s\n",(g->filename));
    }
    if (g->print_history_extra) {
      if (wr_helper_stage>0) {
        bpos+=snprintf(buf+bpos,blen-bpos,
          "by special stage %d input keys {%s}\n",
          wr_helper_stage,special_stage_callkeys(wr_helper_stage-1));
      }
      if (dbmemsegh(g->local_db)->max_forks) {            
        if (*(g->guidetext)!=0) { 
          bpos+=snprintf(buf+bpos,blen-bpos,
            "by run %d fork %d strategy %s\n",
            (g->current_run_nr)+1,g->current_fork_nr,g->guidetext);  
        }    
      } else {                       
        if (*(g->guidetext)!=0) { 
          bpos+=snprintf(buf+bpos,blen-bpos,
            "by run %d strategy %s\n",
            (g->current_run_nr)+1,g->guidetext);  
        }  
      }    
    }  
    if ((g->print_tptp)) {
      if ((g->in_has_fof)&4) { // a conjecture: Theorem; else Unsatisfiable (SZS ontology)
        bpos+=snprintf(buf+bpos,blen-bpos,"%% SZS status Theorem for %s",g->filename);            
      } else { 
        bpos+=snprintf(buf+bpos,blen-bpos,"%% SZS status Unsatisfiable for %s",g->filename);          
      } 
    }   
#else
    if (g->in_has_fof) {
      bpos+=snprintf(buf+bpos,blen-bpos,"result: proof found for %s.",g->filename);
    } else {
      bpos+=snprintf(buf+bpos,blen-bpos,"result: proof found for %s.",g->filename);
    }      
#endif    
    if ((g->required_answer_nr)<2) {
      //bpos+=snprintf(buf+bpos,blen-bpos,"\nproof:");
    } else {
      //bpos+=snprintf(buf+bpos,blen-bpos,"\nanswers and proofs:");
    }  
  }  

  if ((g->print_level_flag)<10) {
    if (g->print_json) {   
      //bpos+=snprintf(buf+bpos,blen-bpos,"]\n}\n");
    } else if (g->print_tptp) {
      bpos+=snprintf(buf+bpos,blen-bpos,"\n");
    }       
    wr_print_token_or_exit(g,buf);
    printf("%s",buf);
    fflush(stdout);
    if (buf) wr_free(g,buf);
    return bpos;
  }      

  for(ansnr=2; ansnr<((g->answers)[1]); ansnr+=2) {
    // loop over all proofs 
    if (g->print_json) {
      bpos+=snprintf(buf+bpos,blen-bpos,"{\n");
    } else {
      //bpos+=snprintf(buf+bpos,blen-bpos,"\n");
    }
    // first check if answer present    
    if ((gptr)((g->answers)[ansnr])!=NULL) {
      if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) {
        if (buf) wr_free(g,buf);
        return -1;
      }  
      if (g->print_json) {
        bpos+=snprintf(buf+bpos,blen-bpos,"\"answer\": ");
        ans=(gptr)((g->answers)[ansnr]);
        bpos=wr_strprint_clause(g,ans,&buf,&blen,bpos);
        if (bpos<0) return bpos;
        if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100)) {
          if (buf) wr_free(g,buf);
          return -1;
        }  
        bpos+=snprintf(buf+bpos,blen-bpos,",\n");
      } else {
        bpos+=snprintf(buf+bpos,blen-bpos,"\nanswer: ");
        ans=(gptr)((g->answers)[ansnr]);
        bpos=wr_strprint_clause(g,ans,&buf,&blen,bpos);
        if (bpos<0) {
          if (buf) wr_free(g,buf);
          return bpos;
        }  
      }       
    }
    // second, print proof
    if (!(g->store_history)) continue;
    history=(g->answers)[ansnr+1];
    //printf("\nansnr %d history %ld\n",ansnr,history);
     
    // create mpool 
    mpool=wg_create_mpool(db,1000000);
    if (mpool==NULL) {
      if (buf) wr_free(g,buf);
      return -1;
    }      
    if (!(g->print_json)) {
      bpos+=snprintf(buf+bpos,blen-bpos,"\n");
    }  
    //if (!wr_hist_print(g,histstr,"\nproof:\n")) return -1;
    assoc=NULL;
    clnr=1;
    htype=wg_get_encoded_type(db,history);  
    if (htype!=WG_RECORDTYPE) {
      bpos=wr_strprint_simpleterm_otter(g,history,1,&buf,&blen,bpos,0);
      if (bpos<0) {
        if (buf) wr_free(g,buf);
        return bpos;
      }  
    } else {
      wr_flatten_history(g,mpool,history,NULL,0,&clnr,&assoc);
    }  
    assoc=wg_reverselist(db,mpool,assoc); 
    if (!(g->print_json)) {
      // the start line names the input files
      if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100+(g->filename ? strlen(g->filename) : 0))) {
        if (buf) wr_free(g,buf);
        if (mpool) wg_free_mpool(db,mpool);
        return -1;
      }
#ifdef TPTP  
      if (!(g->print_tptp)) {
        bpos+=snprintf(buf+bpos,blen-bpos,"proof:");
      } else {
        bpos+=snprintf(buf+bpos,blen-bpos,
          "\n%% SZS output start CNFRefutation for %s",g->filename);
      }  
#endif        
    } 
    wr_printing_proof=1; // a propositional atom of a clause line prints without $pr (Printer/dbotterprint.c)
    wg_quote_dollar_words=(g->print_proof_tptp); // gkc's $ words quoted in a TPTP proof
    bpos=wr_strprint_flat_history(g,mpool,&buf,&blen,bpos,clnr,&assoc);
    wr_printing_proof=0;
    if (bpos<0) {
      if (buf) { 
        wr_free(g,buf);
        if (mpool) wg_free_mpool(db,mpool);
      }  
      return bpos;
    }  

    // print last step
    snprintf(namebuf,19,"%d",clnr++);
    if (((g->answers)[1])>ansnr && (gptr)((g->answers)[ansnr])!=NULL) {    
      bpos=wr_strprint_one_history(g,mpool,&buf,&blen,bpos,history,
            (gptr)((g->answers)[ansnr]),namebuf,clnr-1,&assoc,
            0,NULL);           
    } else {
      bpos=wr_strprint_one_history(g,mpool,&buf,&blen,bpos,history,NULL,namebuf,clnr-1,&assoc,
            0,NULL);
    }      
    wg_quote_dollar_words=0;
    if (bpos<0) {
      if (buf) { 
        wr_free(g,buf);
        if (mpool) wg_free_mpool(db,mpool);
      }
      return bpos;
    }  
    if (!wr_str_guarantee_space(g,&buf,&blen,bpos+10)) {
      if (buf) { 
        wr_free(g,buf);
        if (mpool) wg_free_mpool(db,mpool);
      }
      return -1;
    }  
    if (g->print_json) {
      //printf("\n(g->answers)[1] %ld, ansnr %d\n",(g->answers)[1],ansnr);
      if (ansnr+2 < (g->answers)[1]) {
        bpos+=snprintf(buf+bpos,blen-bpos,"\n]},\n"); // end one answer/proof struct, while more coming
      } else {  
        bpos+=snprintf(buf+bpos,blen-bpos,"\n]}\n"); // end one answer/proof struct, no more coming
      }  
    } else {
      bpos+=snprintf(buf+bpos,blen-bpos,"\n");
    }

    if (mpool) wg_free_mpool(db,mpool); 
  }
  // the end line names the input files
  if (!wr_str_guarantee_space(g,&buf,&blen,bpos+100+(g->filename ? strlen(g->filename) : 0))) {
    if (buf) wr_free(g,buf);
    return -1;
  }
  if (g->print_json) {
    if (g->print_level_flag>9) {
      bpos+=snprintf(buf+bpos,blen-bpos,"]}\n"); // end all answers
      //bpos+=snprintf(buf+bpos,blen-bpos,"}\n");
    }  
  } else {
#ifdef TPTP      
    if (!(g->print_tptp)) {
      //bpos+=snprintf(buf+bpos,blen-bpos,"\n");
    } else {
      bpos+=snprintf(buf+bpos,blen-bpos,
        "\n%% SZS output end CNFRefutation for %s\n",g->filename);
    }    
#endif        
    //bpos+=snprintf(buf+bpos,blen-bpos,"\n");
  }  
  wr_print_token_or_exit(g,buf);
  if (g->outfilename) {
    outfile=fopen(g->outfilename, "w");
    if (!outfile) {
      printf("{\"error\": \"cannot open outfile to print proof ");
      wg_print_json_escaped(g->outfilename); printf("\"}\n");               
    } else {
      fprintf(outfile,"%s",buf);
      fflush(outfile);
      fclose(outfile);
    }  
    //if ((g->print_level_flag)>=15) {
    //  printf("\nproof printed\n");
    //}
  } else {
    printf("%s",buf);
    fflush(stdout);
    // signals
    /*
    printf("\ngetppid() %d getpid() %d \n",getppid(),getpid());
    kill(getppid(),PROOF_FOUND_SIGNAL);
    */
  }    
  if (buf) wr_free(g,buf);
  return bpos;
}
/* ------- raw data alloc and fields ----------- */

gptr wr_create_raw_history_record(glb* g, gint length, gptr buffer) {
  gptr rec;
  int i;
  
  if (buffer==NULL) {
    rec=wg_create_raw_record(g->local_db,length); 
    if (rec==NULL) return NULL;  
    for(i=0;i<HISTORY_PREFIX_LEN;i++) rec[RECORD_HEADER_GINTS+i]=(gint)0;
  } else {
    rec=wr_alloc_from_cvec(g,buffer,RECORD_HEADER_GINTS+length);
    if (rec==NULL) return NULL;
    rec[0]=(length+RECORD_HEADER_GINTS)*sizeof(gint);
    // the prefix fields are cleared as in the branch above: a builder of the
    // history of a derived clause sets no name (HISTORY_NAME_POS), and the
    // buffer holds old data there (the print of a clause record at print
    // level 51 read it as a string)
    for(i=0;i<HISTORY_PREFIX_LEN && i<length;i++) rec[RECORD_HEADER_GINTS+i]=(gint)0;
  }    
  return rec;
}

void wr_set_history_record_field(glb* g, gptr rec, int pos, gint val) {
  rec[RECORD_HEADER_GINTS+pos]=val;
}

gint wr_get_history_record_field(glb* g, gptr rec, int pos) {
  return rec[RECORD_HEADER_GINTS+pos];
}

gptr wr_copy_raw_history_record(glb* g, gptr history, gptr buffer) {
  gptr rec;
  int length,i;

  if (history==NULL) return NULL;
  length=wg_get_record_len(g->db,history);
  if (buffer==NULL) {
    rec=wg_create_raw_record(g->local_db,length); 
    if (rec==NULL) return NULL;  
    for(i=0;i<length+RECORD_HEADER_GINTS;i++) rec[i]=history[i];
  } else {
    rec=wr_alloc_from_cvec(g,buffer,length+RECORD_HEADER_GINTS);
    if (rec==NULL) return NULL;
    for(i=0;i<length+RECORD_HEADER_GINTS;i++) rec[i]=history[i];
  }     
  return rec;
}

/* =============== answer and proof registration ================= */


int wr_register_answer(glb* g, gptr cl, gint history) {
  void *db=g->db;
  gint count;
  cvec answers;
  gptr hcopy;
  gint i;

  if (!(g->store_history)) return 0;
  if (WR_AVATAR(g) && !cl && wr_avatar_conflict(g,history)) return 0;
  answers=(g->answers);
  count=(g->answers)[1];
  if (count>0) {
    // check if there is a same answer already
    for(i=2; i<count; i=i+2) {
      /*
      printf("\nexisting ans i %ld \n",i);
      wr_print_clause(g,(gptr)(g->answers)[i]);
      printf("\n");
      */
      // old one subsumes new one, do not add
      if (wr_same_answers(g,(gptr)(g->answers)[i],cl,1)) {
        //printf("\nfound subsuming answer\n");
        return (((g->answers)[1])-2)/2;
      }
    }
  }

  hcopy=wr_copy_raw_history_record(g,wg_decode_record(db,history),g->queue_termbuf);
  if (hcopy==NULL) return -1;
  if (WR_AVATAR(g) && !wr_avatar_copy_history(g,history,wg_encode_record(db,hcopy))) return -1;
  (g->answers)=wr_cvec_store(g,answers,count,(gint)cl);
  if (!(g->answers)) return -1;
  (g->answers)=wr_cvec_store(g,answers,count+1,wg_encode_record(db,hcopy));
  if (!(g->answers)) return -1;
  return (((g->answers)[1])-2)/2;
}

int wr_enough_answers(glb* g) {
  if (WR_AVATAR(g) && wr_avatar_conflicted(g)) return 1;
  if (!(g->store_history)) return 1;
  if (!(g->answers)) return 1;
  //printf("\n answer count %ld\n",((((g->answers)[1])-2)/2));
  if (((((g->answers)[1])-2)/2)>=(g->required_answer_nr)) {   
    return 1;
  } else {
    (g->proof_found)=0; // we need more
    return 0;
  }
}

int wr_have_answers(glb* g) {
  if (!(g->store_history)) return (g->proof_found);
  if (!(g->answers)) return (g->proof_found);
  if (g->proof_found) return 1;
  //printf("\n answer count %ld\n",((((g->answers)[1])-2)/2));
  if (((((g->answers)[1])-2)/2)>=1) {   
    return 1;
  } else {    
    return 0;
  }
}


/* ------------------------------------------------------ 

   clause-to-clause subsumption

   ------------------------------------------------------
*/   

int wr_same_answers(glb* g, gptr cl1, gptr cl2, int uniquestrflag) {
  void* db=g->db;
  int cllen1,cllen2;
  int i1;
  gint meta1,meta2;
  gint atom1,atom2;

  // a proof by the empty clause is registered with the clause NULL: two
  // such answers are the same, a NULL and a clause are different
  if (cl1==NULL || cl2==NULL) return cl1==cl2;
#ifdef DEBUG
  wr_printf("\nwr_same_answers called on clauses %d %d :\n",(int)cl1,(int)cl2);
  wr_print_clause(g,cl1);
  wr_printf("\n");
  wr_print_clause(g,cl2);
  wr_printf("\n");  
  wr_printf("\n");  
  wg_print_record(db,cl1);
  wr_printf("\n");
  wg_print_record(db,cl2);
  wr_printf("\n");
#endif
  // check fact clause cases first
  if (!wg_rec_is_rule_clause(db,cl1)) {
    if (!wg_rec_is_rule_clause(db,cl2)) {
#ifdef DEBUG  
       wr_printf("both clauses are facts \n");
#endif                         
      if (wr_equal_term(g,encode_record(db,cl1),encode_record(db,cl2),uniquestrflag))
        return 1;
      else
        return 0;
    } else {      
      return 0;
    }      
  } 
  // now cl1 is a rule clause  
  if (!wg_rec_is_rule_clause(db,cl2)) {
    return 0;
  } 
  // now both clauses are rule clauses 
  cllen1=wg_count_clause_atoms(db,cl1);
  cllen2=wg_count_clause_atoms(db,cl2);  
  if (cllen1!=cllen2) return 0;
  for(i1=0;i1<cllen1;i1++) {
    meta1=wg_get_rule_clause_atom_meta(db,cl1,i1);
    atom1=wg_get_rule_clause_atom(db,cl1,i1);    
    meta2=wg_get_rule_clause_atom_meta(db,cl2,i1);
    atom2=wg_get_rule_clause_atom(db,cl2,i1);  
    /*
    printf("\n i1 %d meta1 %ld meta2 %ld\n",i1,meta1,meta2);  
    wr_print_term(g,atom1);
    printf("\n");
    wr_print_term(g,atom2);
    printf("\n");
    */
    if (wg_atom_meta_is_neg(db,meta1)!=wg_atom_meta_is_neg(db,meta2) || 
        !wr_equal_term(g,atom1,atom2,uniquestrflag)) {
      //printf("\nunequal\n");    
      return 0;
    }
  }
  return 1;  
}

/* ============== error handling ==================== */

/** called with err msg when an history alloc or printing error occurs
*
*  may print or log an error
*  does not do any jumps etc
*/

/*
static int show_history_error(glb* g, char* errmsg) {
  fprintf(stderr,"history error: %s\n",errmsg);
  return -1;
}
*/

/** called with err msg and err nr when an mpool allocation error occurs
*
*  may print or log an error
*  does not do any jumps etc
*/

/*
static int show_history_error_nr(glb* g, char* errmsg, int nr) {
  fprintf(stderr,"history error: %s %d\n",errmsg,nr);
  return -1;
} 
*/

#ifdef __cplusplus
}
#endif
