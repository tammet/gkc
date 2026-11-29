/* A unit test of Reasoner/satsolver.c, the interface of gkc to PicoSAT.
   Build and run: sh Test/sat/run_satsolver_test.sh (from the gkc folder).
   It checks the clausal core (PicoSAT keeps its trace only when picosat.c is
   compiled with -DTRACE), a model, the decision limit and the memory count. */

#include <stdio.h>
#include "../../Reasoner/satsolver.h"

static int failed=0;

static void check(int cond, const char* what) {
  printf("%s: %s\n", cond ? "ok  " : "FAIL", what);
  if (!cond) failed++;
}

int main(void) {
  wr_satsolver* s;
  int c0[]={1}, c1[]={-1,2}, c2[]={3,4}, c3[]={-2}, c4[]={5,-3};
  int i, n, res;

  // 1. unsatisfiable: {1}, {-1,2}, {-2} is the core; {3,4} and {5,-3} are not in it
  s=wr_sat_new(1);
  check(s!=NULL, "a solver with the core");
  check(wr_sat_add_clause(s,c0,1)==0, "the first clause has the index 0");
  check(wr_sat_add_clause(s,c1,2)==1, "the second clause has the index 1");
  check(wr_sat_add_clause(s,c2,2)==2, "the third clause has the index 2");
  check(wr_sat_add_clause(s,c3,1)==3, "the fourth clause has the index 3");
  check(wr_sat_add_clause(s,c4,2)==4, "the fifth clause has the index 4");
  res=wr_sat_solve(s,10000);
  check(res==WR_SAT_UNSATISFIABLE, "unsatisfiable");
  check(wr_sat_in_core(s,0)==1, "clause 0 ({1}) is in the core");
  check(wr_sat_in_core(s,1)==1, "clause 1 ({-1,2}) is in the core");
  check(wr_sat_in_core(s,2)==0, "clause 2 ({3,4}) is not in the core");
  check(wr_sat_in_core(s,3)==1, "clause 3 ({-2}) is in the core");
  check(wr_sat_in_core(s,4)==0, "clause 4 ({5,-3}) is not in the core");
  check(wr_sat_clause_count(s)==5, "5 clauses counted");
  check(wr_sat_max_bytes(s)>0, "the memory goes through the functions of gkc");
  wr_sat_free(s);

  // 2. satisfiable: {1}, {-1,2}, {-2,-3}: the model 1, 2 true and 3 false
  s=wr_sat_new(0);
  wr_sat_add_clause(s,c0,1);
  wr_sat_add_clause(s,c1,2);
  { int c[]={-2,-3}; wr_sat_add_clause(s,c,2); }
  res=wr_sat_solve(s,10000);
  check(res==WR_SAT_SATISFIABLE, "satisfiable");
  check(wr_sat_value(s,1)==1 && wr_sat_value(s,2)==1 && wr_sat_value(s,3)==-1, "the model");
  check(wr_sat_in_core(s,0)==-1, "no core without the trace");
  wr_sat_free(s);

  // 3. the decision limit: the pigeonhole problem of 8 pigeons in 7 holes is
  // unsatisfiable and needs many decisions; with the limit 1 the answer is unknown
  s=wr_sat_new(0);
  n=7;
  for(i=0;i<=n;i++) { // pigeon i is in some hole: variables i*n+h+1
    int c[16], h;
    for(h=0;h<n;h++) c[h]=i*n+h+1;
    wr_sat_add_clause(s,c,n);
  }
  { int h, i1, i2;
    for(h=0;h<n;h++) for(i1=0;i1<=n;i1++) for(i2=i1+1;i2<=n;i2++) {
      int c[2]; c[0]=-(i1*n+h+1); c[1]=-(i2*n+h+1); wr_sat_add_clause(s,c,2);
    }
  }
  res=wr_sat_solve(s,1);
  check(res==WR_SAT_UNKNOWN, "the decision limit 1 gives unknown");
  res=wr_sat_solve(s,-1);
  check(res==WR_SAT_UNSATISFIABLE, "without a limit the pigeonhole problem is unsatisfiable");
  wr_sat_free(s);

  // 4. a literal 0 is refused
  s=wr_sat_new(0);
  { int c[]={1,0}; check(wr_sat_add_clause(s,c,2)==-1, "a literal 0 is refused"); }
  wr_sat_free(s);

  printf("%s: %d failed\n", failed ? "FAILED" : "PASSED", failed);
  return failed ? 1 : 0;
}
