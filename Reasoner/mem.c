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

 /** @file mem.c
 *  Specific memory allocation functions: vectors etc.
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

  
/* ====== Private headers and defs ======== */

//#define DEBUG
#undef DEBUG

/* ======= Private protos ================ */


/* ====== Functions ============== */

  
/* low-level wrapper funs for alloc, realloc, and free */
  
void* wr_malloc(glb* g, int bytes) {
  ++(g->stat_wr_mallocs);
  (g->stat_wr_malloc_bytes)+=bytes;
  //printf("\nwr_malloc %d (g->inkb) %ld\n",bytes,(g->inkb));
#ifdef DEBUG  
  wr_printf("\nwr_malloc %d \n",bytes);
#endif  
  if (g->inkb) return wr_inkb_malloc(g,bytes);
  else return sys_malloc(bytes);  
}  

void* wr_calloc(glb* g, size_t nmemb, int bytes) {
  ++(g->stat_wr_callocs);
  (g->stat_wr_calloc_bytes)+=nmemb*bytes;
#ifdef DEBUG  
  wr_printf("\nwr_calloc nmemb %d bytes each %d altogether %d\n",nmemb,bytes,nmemb*bytes);
#endif  
  if (g->inkb) return wr_inkb_calloc(g,nmemb,bytes);
  else return sys_calloc(nmemb,bytes);  
} 

void* wr_realloc(glb* g, void* p, int bytes) {
  ++(g->stat_wr_reallocs);
  (g->stat_wr_realloc_bytes)+=bytes;
#ifdef DEBUG   
  wr_printf("\nwr_realloc %d \n",bytes);
#endif  
  if (g->inkb) return wr_inkb_realloc(g,p,bytes);
  else return sys_realloc(p,bytes);
}

void wr_free(glb* g, void* p) {
  ++(g->stat_wr_frees);
  //printf("\nwr_free\n");
#ifdef DEBUG 
  wr_printf("\nwr_free\n");
#endif  
  if (g->inkb) wr_inkb_free(g,p);
  else { if(p) sys_free(p); };
  return;  
}

void* wr_inkb_malloc(glb* g, int bytes) {
  void* tmp;
  void* ntmp;

#ifdef DEBUG  
  wr_printf("\nwr_inkb_malloc bytes %d\n",bytes); 
#endif
  tmp=wg_rawalloc(g->db,bytes+sizeof(gint));
  if (tmp==NULL) return NULL;
  ntmp=(void*)((char*)tmp+sizeof(gint));
#ifdef DEBUG  
  wr_printf("\nwr_inkb_malloc got tmp %ld ntmp %ld size at tmp %ld\n",
       (gint)tmp,(gint)ntmp,(gint)*((gint*)tmp));
#endif       
  return ntmp;
}

void* wr_inkb_calloc(glb* g, size_t nmemb, int bytes) {
  void* tmp;
  void* ntmp;
#ifdef DEBUG  
  wr_printf("\nwr_inkb_calloc nmemb %d bytes each %d altogether %d\n",nmemb,bytes,nmemb*bytes);
#endif
  tmp=wg_rawalloc(g->db,(nmemb*bytes)+sizeof(gint));
  if (tmp==NULL) return NULL;
  ntmp=(void*)((char*)tmp+sizeof(gint));
  memset(ntmp,0,(nmemb*bytes));
#ifdef DEBUG  
  wr_printf("\nwr_inkb_calloc got tmp %ld ntmp %ld size at tmp %ld cleared bytes %d\n",
    (gint)tmp,(gint)ntmp,(gint)*((gint*)tmp),(nmemb*bytes));
#endif  
  return ntmp; 
}

void* wr_inkb_realloc(glb* g, void* p, int bytes) {
  void* tmp;
  void* oldstart;
  void* ntmp;
  gint size;
#ifdef DEBUG  
  wr_printf("\nwr_inkb_realloc bytes %d\n",bytes); 
#endif
  oldstart=(void*)((char*)p-sizeof(gint));
  size= *((gint*)oldstart);
#ifdef DEBUG  
  wr_printf("p %ld oldstart %ld \n",(gint)p,(gint)oldstart);  
  wr_printf("old size %ld\n",size);
#endif  
  tmp=wg_rawalloc(g->db,bytes+sizeof(gint));
  if (tmp==NULL) return NULL;
  ntmp=(void*)((char*)tmp+sizeof(gint));
  
  memcpy(ntmp,p,size);
#ifdef DEBUG    
  wr_printf("\nwr_inkb_realloc got tmp %ld ntmp %ld size at tmp %ld\n",
       (gint)tmp,(gint)ntmp,(gint)*((gint*)tmp));
#endif
  return ntmp;
}

void wr_inkb_free(glb* g, void* p) {
  //wg_rawalloc(g->db,bytes); 
#ifdef DEBUG    
  wr_printf("\nwr_inkb_free p %ld\n",(gint)p);
#endif  
}


/* ====== Functions for vec: word arrays with length at pos 0 ========== */


/** Allocate a new vec with length len // set elements to NULL ??
*
*   actually allocated len+1 elems (i.e. one for length cell) plus OVER_MALLOC_BYTES to be safe  
*   vec[0] is set to len
*
*
*/

vec wr_vec_new(glb* g,int len) {
  vec res;
  //int i;
  
  //res = (vec) wr_malloc(g,((len+1)*sizeof(gint))+OVER_MALLOC_BYTES);   
  res = (vec) wr_calloc(g,(len+1)+1,sizeof(gint)); // !!!!! check if necessary to clear
  if (res==NULL) {
    (g->alloc_err)=1;    
    wr_alloc_err2int(g,"Cannot allocate memory for a vec with length",len);
    return NULL;
  }  
  // set correct alignment for res
  //!!!! alignment creates problem when freeing!
  /* 
  i=VEC_ALIGNMENT_BYTES-(((gint)res)%VEC_ALIGNMENT_BYTES);
  if (i==VEC_ALIGNMENT_BYTES) i=0;  
  res=(gptr)((char*)res+i);
  */
  res[0]=(gint)len;
  //for (i=VEC_START; i<=len; i++) res[i]=0;
    
  return res;
}

vec wr_vec_new_zero(glb* g,int len) {
  vec res;
  //int i;
  
  //res = (vec) wr_malloc(g,((len+1)*sizeof(gint))+OVER_MALLOC_BYTES);   
  res = (vec) wr_calloc(g,(len+1)+1,sizeof(gint));
  if (res==NULL) {
    (g->alloc_err)=1;    
    wr_alloc_err2int(g,"Cannot allocate memory for a vec with length",len);
    return NULL;
  }  
  // set correct alignment for res
  //!!!! alignment creates problem when freeing!
  /* 
  i=VEC_ALIGNMENT_BYTES-(((gint)res)%VEC_ALIGNMENT_BYTES);
  if (i==VEC_ALIGNMENT_BYTES) i=0;  
  res=(gptr)((char*)res+i);
  */
  res[0]=(gint)len;
  //for (i=VEC_START; i<=len; i++) res[i]=0;
    
  return res;
}

/** Zero the passed vec elems
*
*/

void wr_vec_zero(vec v) {
  
  int i;
  for (i=1; i<=v[0]; i++) v[i]=(gint)0; 
  
  //int bytenr;

  /* suppose v[0]=3: then we zero
     v[1],v[2],v[3] */
  /*     
  bytenr=v[0]*sizeof(gint);
  memset((void*)(v+1), 0, bytenr);
  */
}

/** Allocate a new cvec with length len // set elements to NULL, ??
* 
*  
*   actually allocated len+2 elems (i.e. 2 for length and freepos cells) 
*   vec[0] is set to len
*   vec[1] is set to 2 (first free pos)
*
*/

cvec wr_cvec_new(glb* g,int len) {
  vec res;
  //int i;
  
  if (g->alloc_err) return NULL;
  res = (vec) wr_malloc(g,(len+2)*sizeof(gint));
  if (res==NULL) {
      (g->alloc_err)=1;
      wr_alloc_err2int(g,"Cannot reallocate memory for a cvec with length",len);    
      return NULL;
  }  
  // set correct alignment for res
   //!!!! alignment creates problem when freeing!
  /* 
  i=VEC_ALIGNMENT_BYTES-(((gint)res)%VEC_ALIGNMENT_BYTES);
  if (i==VEC_ALIGNMENT_BYTES) i=0;  
  res=(gptr)((char*)res+i);
  */
  res[0]=(gint)len;
  res[1]=(gint)CVEC_START; 
  //for (i=CVEC_START; i<=len; i++) res[i]=0;
  //memset(res+CVEC_START,0,(len-CVEC_START));  
  return res;
}


cvec wr_cvec_new_zero(glb* g,int len) {
  vec res;
  //int i;
  
  //res = (vec) wr_malloc(g,((len+1)*sizeof(gint))+OVER_MALLOC_BYTES);   
  res = (vec) wr_calloc(g,(len+1)+1,sizeof(gint));
  if (res==NULL) {
    (g->alloc_err)=1;    
    wr_alloc_err2int(g,"Cannot allocate memory for a cvec with length",len);
    return NULL;
  }  
  // set correct alignment for res
  //!!!! alignment creates problem when freeing!
  /* 
  i=VEC_ALIGNMENT_BYTES-(((gint)res)%VEC_ALIGNMENT_BYTES);
  if (i==VEC_ALIGNMENT_BYTES) i=0;  
  res=(gptr)((char*)res+i);
  */
  res[0]=(gint)len;
  res[1]=(gint)CVEC_START;
  //for (i=VEC_START; i<=len; i++) res[i]=0;    
  return res;
}

/** Free the passed vec.
*
*/

void wr_vec_free(glb* g,vec v) {
  if (v!=NULL) wr_free(g,v);
}  
  

/** Free the passed vec and free all strings inside (assuming vec contains strings)
*
*/

void wr_vecstr_free(glb* g,vec v) {
  int i;
  
  if (v==NULL) return;
    
  for(i=1;i<=(int)(v[0]);i++) {
    if (v[i]!=(gint)NULL) wr_str_free(g,(char*)(v[i]));
  }  
  sys_free(v);
}  


/** Free the passed vec and free all vecs and their strings inside 
*
*/

void wr_vecvecstr_free(glb* g,vec v) {
  int i;
  
  if (v==NULL) return;
    
  for(i=1;i<=(int)(v[0]);i++) {
    if (v[i]!=(gint)NULL) wr_vecstr_free(g,(vec)(v[i]));
  }  
  sys_free(v);
}  


/** Reallocate vec to contain at least i elements.
*
* Normally the reallocated vec contains more than i elems.
*
*  vec[0] is set to newly allocated len (at least i+1) 
*
*/

vec wr_vec_realloc(glb* g,vec v, int i) {
  int vlen;
  vec nvec;
  int nlen;
  
  vlen=(int)v[0]; 
  if (i<=vlen) {
    return v;
  } else {
    if (g->alloc_err) return NULL;
    for(nlen=(vlen<=0 ? 2 : vlen*2); i>nlen; nlen=nlen*2);      
    //dprintf("Reallocing vec %d from %d to %d\n",(int)v,vlen,nlen);    
    nvec=wr_realloc(g,v,(nlen+1)*sizeof(gint));
    if (nvec==NULL) {
      (g->alloc_err)=1;
      wr_alloc_err2int(g,"Cannot reallocate memory for a vec with length",nlen);    
      return NULL;
    }  
    nvec[0]=(gint)nlen;
    //for (i=vlen+1; i<=nlen; i++) nvec[i]=0; // set new elems to 0
    //memset(nvec+vlen+1,0,(nlen-vlen)-1);
    return nvec;    
  }            
}  

/** Store element to pos i in the vec
*
*  i is used as a raw array position: ie if i==0 then vec length is set
*
* If vec is not big enough, it is automatically reallocated
*
*
*/

vec wr_vec_store(glb* g,vec v, int i, gint e) {
  vec nvec;
  
  if (i<=(int)v[0]) {
    v[i]=(gint)e;
    return v;
  } else {
    //CP0
    nvec=wr_vec_realloc(g,v,i);
    //CP1
    //printf("\nnvec %ld\n",(gint)nvec);
    if (nvec==NULL) {
      (g->alloc_err)=1;
      wr_alloc_err2int(g,"vec_store cannot allocate enough memory to store at",i);    
      return NULL;
    }  
    nvec[i]=(gint)e;
    return nvec;    
  }            
}  

/** Store element to pos i in the cvec
*
* i is used as a raw array position (i.e. if i==0 then length is set)
* If vec is not big enough, it is automatically reallocated and vec[0] set to new length
* iff free pos (cvec[1]) is less or equal to i, it is automatically set to i+i
*
*/

cvec wr_cvec_store(glb* g,cvec v, int i, gint e) {
  cvec nvec;
  
  nvec=wr_vec_store(g,v,i,e);
  if (nvec==NULL) return NULL;
  if (nvec[1]<=i) {
   nvec[1]=(gint)(i+1);
  }      
  return nvec;  
}  

/** Store element to next free pos in the cvec
*
* If vec is not big enough, it is automatically reallocated
* Free pos is automatically moved to i+i
*
*/

cvec wr_cvec_push(glb* g,cvec v, gint e) {
  cvec nvec;
  
  nvec=wr_cvec_store(g,v,v[1],e);
  return nvec;  
} 




gptr wr_alloc_from_cvec(glb* g, cvec buf, gint gints) {
  gint pos;
  gint i;
#ifdef DEBUG  
  wr_printf("\nwr_alloc_from_cvec called with gints %ld\n",gints);
#endif
  pos=CVEC_NEXT(buf);
  // set correct alignment for pos
  //printf("wr_alloc_from_cvec initial pos %d buf+pos %d remainder with VEC_ALIGNMENT_BYTES %d\n",
  //        pos,buf+pos,((gint)(buf+pos))%VEC_ALIGNMENT_BYTES);
  i=VEC_ALIGNMENT_BYTES-(((gint)(buf+pos))%VEC_ALIGNMENT_BYTES);
  //printf("first i %d \n",i);
  if (i==VEC_ALIGNMENT_BYTES) i=0;  
  if (i) pos++;
  //printf("wr_alloc_from_cvec final pos %d buf+pos %d remainder with VEC_ALIGNMENT_BYTES %d\n",
  //        pos,buf+pos,((gint)(buf+pos))%VEC_ALIGNMENT_BYTES);
  if ((pos+gints)>=CVEC_LEN(buf)) {
    if (buf==(g->derived_termbuf) && (g->derived_build_active)) {
      // a half-built derived clause does not fit: the wr_process_*_result
      // function drops this one clause and the run goes on
      (g->derived_build_overflow)=1;
      return NULL;
    }
    if (buf==(g->gj_termbuf) && buf) {
      // ground_join: the test of an equation does not fit; the equation is kept
      (g->gj_overflow)=1;
      return NULL;
    }
    if (buf==(g->queue_termbuf) && (g->pick_rewrite_active)) {
      // the rewriting of the picked clause does not fit: wr_simplify_cl keeps
      // the clause as it was and the run goes on
      (g->pick_rewrite_overflow)=1;
      return NULL;
    }
    // a term buffer of the run is full: the run ends and the next run of the
    // schedule goes on. The browser build has smaller buffers, so this is
    // common there; the message only from print level 12 (the runs) on
    if ((g->print_level_flag)>11) wr_alloc_err(g," local temp buffer overflow");
    //printf("\n cpx12 CVEC_LEN(buf): %d, pos: %d, gints: %d\n",CVEC_LEN(buf),pos,gints);
    (g->alloc_err)=1;
    return NULL;    
  }  
  CVEC_NEXT(buf)=pos+gints;
  return buf+pos;   
}  

/* ====== Functions for strings ============== */


/** Allocate a new string with length len, set last element to 0
*
*/

char* wr_str_new(glb* g, int len) {
  char* res;
  
  res = (char*) wr_malloc(g,len*sizeof(char));
  if (res==NULL) {
    (g->alloc_err)=1;
    wr_sys_exiterr2int(g,"Cannot allocate memory for a string with length",len);
    return NULL;
  }  
  res[len-1]=0;  
  return res;
}


/** Guarantee string space: realloc if necessary, then set last byte to 0
*
*/

int wr_str_guarantee_space(glb* g, char** stradr, int* strlenadr, int needed) {
  char* tmp;
  int newlen;
  int j;
  
  //printf("str_guarantee_space, needed: %d, *strlenadr: %d\n",needed,*strlenadr);
  if (needed<=(*strlenadr)) return 1;
  // now need more space
  newlen=(*strlenadr);
  while(1) {
    newlen=newlen*2;      
    if (newlen>1000000000) return 0; // too big, over one gig
    if (newlen>needed) break;          
  }  
  tmp=wr_realloc(g,*stradr,newlen);
  if (tmp==NULL) {
    wr_sys_exiterr2int(g,"Cannot reallocate memory for a string with length",newlen);    
    return 0;
  }  
  for(j=(*strlenadr)-1;j<newlen;j++) *(tmp+j)=' '; // clear new space
  tmp[newlen-1]=0;   // set last byte to 0  
  *stradr=tmp;
  *strlenadr=newlen;
  return 1;
}
    
/** Free the passed string.
*
*/

void wr_str_free(glb* g, char* str) {
  if (str!=NULL) wr_free(g,str);
}  


/** Free the string pointed to at passed address and set address ptr to NULL
*
*/

void wr_str_freeref(glb* g, char** strref) {
  if (*strref!=NULL) wr_free(g,*strref);
  *strref=NULL;  
}  


#ifdef __cplusplus
}
#endif
