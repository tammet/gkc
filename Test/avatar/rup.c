/* Replay a certificate containing learned clauses from the bundled PicoSAT. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../Picosat/picosat.h"
#include "../../Reasoner/avatarproof.h"

enum { PIGEONS=4, HOLES=3, VARS=PIGEONS*HOLES, LIMIT=4096 };
typedef struct {
  int n;
  int lits[VARS];
} clause;

static clause proof[LIMIT];
static int next_id=1;

static int holds(unsigned assignment, const int *lits, int count) {
  for(int i=0;i<count;i++) {
    int lit=lits[i];
    int value=(assignment>>(abs(lit)-1))&1U;
    if (value==(lit>0)) return 1;
  }
  return 0;
}

static intptr_t emit(void *ctx, const int *lits, int count, intptr_t first, intptr_t second) {
  (void)ctx;
  assert(count<=VARS && next_id<LIMIT);
  assert(first>0 && first<next_id && second>=0 && second<next_id);
  for(unsigned a=0;a<(1U<<VARS);a++) {
    if (holds(a,proof[first].lits,proof[first].n) &&
        (!second || holds(a,proof[second].lits,proof[second].n))) assert(holds(a,lits,count));
  }
  proof[next_id].n=count;
  memcpy(proof[next_id].lits,lits,(size_t)count*sizeof(int));
  return next_id++;
}

static void add(PicoSAT *sat, wr_rup_clause *rows, const int *lits, int count) {
  int id=next_id++;
  proof[id].n=count;
  memcpy(proof[id].lits,lits,(size_t)count*sizeof(int));
  rows[id-1]=(wr_rup_clause){proof[id].lits,count,id};
  for(int i=0;i<count;i++) picosat_add(sat,lits[i]);
  assert(picosat_add(sat,0)==id-1);
}

int main(void) {
  PicoSAT *sat=picosat_init();
  wr_rup_clause rows[PIGEONS+HOLES*PIGEONS*(PIGEONS-1)/2];
  assert(picosat_enable_trace_generation(sat));
  for(int p=0;p<PIGEONS;p++) {
    int lits[HOLES];
    for(int h=0;h<HOLES;h++) lits[h]=p*HOLES+h+1;
    add(sat,rows,lits,HOLES);
  }
  assert(picosat_sat(sat,-1)==PICOSAT_SATISFIABLE);
  for(int h=1;h<=HOLES;h++) for(int p=0;p<PIGEONS;p++) for(int q=p+1;q<PIGEONS;q++) {
    int lits[2]={-(q*HOLES+h),-(p*HOLES+h)};
    add(sat,rows,lits,2);
  }
  assert(picosat_sat(sat,-1)==PICOSAT_UNSATISFIABLE);
  FILE *trace=tmpfile();
  assert(trace);
  picosat_write_rup_trace(sat,trace);
  rewind(trace);
  char header[320];
  assert(fgets(header,sizeof(header),trace));
  int lit,n=0,units=0,nonunits=0;
  while (fscanf(trace,"%d",&lit)==1) {
    if (lit) n++;
    else { units+=n==1; nonunits+=n>1; n=0; }
  }
  assert(units && nonunits);
  rewind(trace);
  intptr_t last=wr_rup_replay(trace,VARS,rows,next_id-1,0,emit,NULL);
  assert(last && proof[last].n==0);
  fclose(trace);
  picosat_reset(sat);
  printf("RUP replay proved the empty clause, with %d learned units and %d learned non-units\n",units,nonunits);
  return 0;
}
