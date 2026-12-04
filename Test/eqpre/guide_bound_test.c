/* A unit test of the bound check of Reasoner/makeguide.c: make_guide_add_keys
   and the runs of the key eqpre_auto for unit equality (make_guide_eqpre_ueq).
   Build and run: sh Test/eqpre/run_guide_bound_test.sh (from the gkc folder).
   The test includes makeguide.c, so it can call the static functions. */

#include <stdio.h>
#include <string.h>
#include "../../Reasoner/makeguide.c"

#define CANARY 'Z'

static int failed=0;

static void check(int cond, const char* what) {
  printf("%s: %s\n", cond ? "ok  " : "FAIL", what);
  if (!cond) failed++;
}

/* bytes [from,to) of buf are all CANARY */
static int intact(const char* buf, int from, int to) {
  int i;
  for(i=from;i<to;i++) if (buf[i]!=CANARY) return 0;
  return 1;
}

int main(void) {
  static char buf[200000];
  const char* runs="{a},\n{b},\n";
  const char* keys=", \"k\": 1";
  int pos, res, need, klen=strlen(keys), plen=strlen(runs), bufsize, total, it, dsecs, eqpre, maxsize=0;

  // 1. make_guide_add_keys: the text and the end 0 fit exactly
  need=plen+2*klen+1;
  memset(buf,CANARY,sizeof(buf));
  memcpy(buf,runs,plen);
  res=make_guide_add_keys(buf,0,plen,need,keys);
  check(res==plen+2*klen, "add_keys: the new end when the text fits exactly");
  check(!strcmp(buf,"{a, \"k\": 1},\n{b, \"k\": 1},\n"), "add_keys: the keys before each '}'");
  check(intact(buf,need,sizeof(buf)), "add_keys: nothing written from bufsize on");

  // 2. make_guide_add_keys: one byte too small, so the segment stays as it was
  memset(buf,CANARY,sizeof(buf));
  memcpy(buf,runs,plen);
  res=make_guide_add_keys(buf,0,plen,need-1,keys);
  check(res==plen, "add_keys, one byte too small: pos is returned");
  check(!memcmp(buf,runs,plen) && intact(buf,plen,sizeof(buf)), "add_keys, one byte too small: buf is not changed");

  // 3. make_guide_add_keys: far too small (bufsize under pos)
  memset(buf,CANARY,sizeof(buf));
  memcpy(buf,runs,plen);
  res=make_guide_add_keys(buf,0,plen,4,keys);
  check(res==plen && !memcmp(buf,runs,plen) && intact(buf,plen,sizeof(buf)), "add_keys, bufsize under pos: buf is not changed");

  // 4. make_guide_eqpre_ueq: the runs of eqpre 2, 3, 4 are shorter than EQPRE_UEQ_MAXTEXT
  //    (iteration 1 has the most runs; dsecs of five digits)
  for(eqpre=EQPRE_UEQ_SMALL;eqpre<=EQPRE_UEQ_LARGE;eqpre++) {
    memset(buf,CANARY,sizeof(buf));
    res=make_guide_eqpre_ueq(buf,0,sizeof(buf),1,99999,eqpre);
    if (res>maxsize) maxsize=res;
  }
  printf("      the longest text of make_guide_eqpre_ueq: %d bytes, EQPRE_UEQ_MAXTEXT %d\n",maxsize,EQPRE_UEQ_MAXTEXT);
  check(maxsize>0 && maxsize<EQPRE_UEQ_MAXTEXT, "eqpre_ueq: the longest text is under EQPRE_UEQ_MAXTEXT");

  // 5. make_guide_eqpre_ueq: without EQPRE_UEQ_MAXTEXT bytes left nothing is written
  bufsize=10000;
  pos=bufsize-EQPRE_UEQ_MAXTEXT;
  memset(buf,CANARY,sizeof(buf));
  res=make_guide_eqpre_ueq(buf,pos,bufsize,1,1,EQPRE_UEQ_LARGE);
  check(res==pos && intact(buf,0,sizeof(buf)), "eqpre_ueq, too little space left: nothing is written");
  res=make_guide_eqpre_ueq(buf,pos-1,bufsize,1,1,EQPRE_UEQ_LARGE);
  check(res>pos-1 && res<bufsize && intact(buf,res+1,sizeof(buf)), "eqpre_ueq, enough space left: the runs end before bufsize");

  // 6. the schedule of unit equality as make_auto_guide makes it (5 iterations,
  //    dsecs 1, 10, 50, 250, 1250; 20 input clauses): the largest one, of eqpre 4,
  //    fits into the buffer size of make_auto_guide without ground_block
  for(eqpre=0;eqpre<=EQPRE_UEQ_LARGE;eqpre++) {
    bufsize=50000+8192+16384;
    memset(buf,CANARY,sizeof(buf));
    total=0;
    for(it=1,dsecs=1;it<=5;it++) {
      total=make_guide(buf,total,bufsize,it,dsecs,20,1,1,1,1,1,1,1,eqpre);
      dsecs=(it==1 ? dsecs*10 : dsecs*5);
    }
    printf("      the unit equality schedule of eqpre %d: %d bytes of %d\n",eqpre,total,bufsize);
    check(total<bufsize && intact(buf,total+1,sizeof(buf)), "make_guide: the unit equality schedule fits");
  }

  // 7. make_guide with eqpre 4 and a buffer that is too small for the keys of
  //    the first nine runs (100 bytes left after them, the keys need 9*16): the
  //    keys and the runs of eqpre are left out. The plain runs of the schedule
  //    have no check, so buf is larger than bufsize here
  {
    static char plain[200000];
    int nl=0, end9=0;
    memset(plain,CANARY,sizeof(plain));
    res=make_guide(plain,0,sizeof(plain),1,1,20,1,1,1,1,1,1,1,0);
    for(end9=0;end9<res && nl<9;end9++) if (plain[end9]=='\n') nl++;
    memset(buf,CANARY,sizeof(buf));
    total=make_guide(buf,0,end9+100,1,1,20,1,1,1,1,1,1,1,EQPRE_UEQ_LARGE);
    check(nl==9 && total==res && !memcmp(buf,plain,res+1), "make_guide, too small for eqpre: the plain schedule");
    check(strstr(buf,"eq_unfold")==NULL, "make_guide, too small for eqpre: no eq_unfold key");
  }

  printf("%d failed\n",failed);
  return failed ? 1 : 0;
}
