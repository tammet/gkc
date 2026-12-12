/* The proof of the SAT side of AVATAR: wr_rup_replay reads the refutation
   that PicoSAT wrote as reverse unit propagation (RUP) steps and turns each
   step into resolution steps over the stored SAT clauses (the rows). Each
   step is proved by unit propagation over the rows; the propagation is then
   traced back from the conflict, one resolution per reason. The caller makes
   the proof nodes through the callback emit. The module uses malloc and
   frees everything before it returns; it does not touch the clauses of gkc. */

#include "avatarproof.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define RUP_WORK_LIMIT 50000000
#define RUP_ROW_LIMIT 200000
#define RUP_VARIABLE_LIMIT 65536

typedef struct {
  wr_rup_clause *rows;
  int count, originals, capacity;
  int *trail, *reason;
  int used;
  signed char *values;
  int *current, *next;
  int work;
  clock_t deadline;
  wr_rup_emit emit;
  void *ctx;
} wr_rup_state;

/* the order of int for qsort and bsearch */
static int integer_order(const void *p, const void *q) {
  int a=*(const int *)p,b=*(const int *)q;
  return (a>b)-(a<b);
}

/* counts work units against RUP_WORK_LIMIT, and reads the clock every 4096
   units against the deadline; 0 when either is passed */
static int spend(wr_rup_state *s, int work) {
  if (work>RUP_WORK_LIMIT-s->work) return 0;
  if (s->deadline && (s->work>>12)!=((s->work+work)>>12) &&
      clock()>=s->deadline) return 0;
  s->work+=work;
  return 1;
}

/* makes lit true with the row reason (-1 for an assumption) and puts it
   on the trail */
static void assign(wr_rup_state *s, int lit, int reason) {
  int v=abs(lit);
  s->values[v]=(lit>0 ? 1 : -1);
  s->reason[v]=reason;
  s->trail[s->used++]=lit;
}

/* Return the falsified row, or -1 if propagation fails to refute. */
static int propagate(wr_rup_state *s) {
  int before;
  do {
    int i,j;
    before=s->used;
    for(i=0;i<s->count;i++) {
      wr_rup_clause *row=&s->rows[i];
      int unit=0;
      if (!spend(s,row->count+1)) return -1;
      for(j=0;j<row->count;j++) {
        int lit=row->lits[j], val=s->values[abs(lit)];
        if (val==(lit>0 ? 1 : -1)) break;
        if (!val) {
          if (unit) break;
          unit=lit;
        }
      }
      if (j==row->count) {
        if (!unit) return i;
        assign(s,unit,i);
      }
    }
  } while (s->used!=before);
  return -1;
}

/* the resolvent of the sorted clauses a (with -pivot) and b (with pivot)
   in out, sorted, without repeats; returns its length. out must have room
   for na+nb literals. */
static int resolve(const int *a, int na, const int *b, int nb, int pivot, int *out) {
  int i=0,j=0,n=0;
  while (i<na || j<nb) {
    int lit;
    if (i<na && a[i]==-pivot) { i++; continue; }
    if (j<nb && b[j]==pivot) { j++; continue; }
    if (j>=nb || (i<na && a[i]<b[j])) lit=a[i++];
    else if (i>=na || b[j]<a[i]) lit=b[j++];
    else { lit=a[i++]; j++; }
    out[n++]=lit;
  }
  return n;
}

/* the proof of the sorted clause by RUP: its literals are assumed false and
   the rows propagated; from the falsified row, the reasons of the trail are
   resolved away in reverse order (each resolution is a node through emit).
   The result must be a subset of the clause; a proper subset is weakened
   to the clause. Returns the node of the clause, or 0 (no conflict, a
   tautology, a limit or a failed emit). The assignment is cleared at the
   end. */
static intptr_t prove(wr_rup_state *s, const int *clause, int count) {
  intptr_t proof=0;
  int i,n,found;
  for(i=0;i<count;i++) {
    if (s->values[abs(clause[i])]) goto done;
    assign(s,-clause[i],-1);
  }
  found=propagate(s);
  if (found>=0) {
    wr_rup_clause *conflict=&s->rows[found];
    proof=conflict->proof;
    n=conflict->count;
    if (n) memcpy(s->current,conflict->lits,(size_t)n*sizeof(int));
    for(i=s->used-1;i>=count && n;i--) {
      int lit=s->trail[i],reason=s->reason[abs(lit)];
      wr_rup_clause *row;
      int *tmp;
      if (!spend(s,n+1)) { proof=0; break; }
      if (!bsearch(&(int){-lit},s->current,(size_t)n,sizeof(int),integer_order)) continue;
      row=&s->rows[reason];
      if (!spend(s,row->count+1)) { proof=0; break; }
      n=resolve(s->current,n,row->lits,row->count,lit,s->next);
      proof=s->emit(s->ctx,s->next,n,proof,row->proof);
      if (!proof) break;
      tmp=s->current; s->current=s->next; s->next=tmp;
    }
    if (proof) {
      for(i=0;i<n;i++) {
        if (!count || !bsearch(&s->current[i],clause,(size_t)count,sizeof(int),integer_order)) {
          proof=0;
          break;
        }
      }
      if (proof && n!=count) proof=s->emit(s->ctx,clause,count,proof,0);
    }
  }
done:
  while (s->used) s->values[abs(s->trail[--s->used])]=0;
  return proof;
}

/* adds a proved clause as a row (the row owns lits); 0 past
   RUP_ROW_LIMIT or when the memory runs out */
static int add(wr_rup_state *s, int *lits, int count, intptr_t proof) {
  if (s->count>=RUP_ROW_LIMIT) return 0;
  if (s->count==s->capacity) {
    int capacity=(s->capacity ? 2*s->capacity : 16);
    wr_rup_clause *rows=realloc(s->rows,(size_t)capacity*sizeof(*rows));
    if (!rows) return 0;
    s->rows=rows;
    s->capacity=capacity;
  }
  s->rows[s->count++]=(wr_rup_clause){lits,count,proof};
  return 1;
}

/* replays the RUP trace (a header line "%RUPD32 variables rows", then
   clauses of nonzero literals, each ended by 0) over the count original
   rows, whose literals must be sorted and distinct and whose proof fields
   are nonzero. Each traced clause is proved and becomes a row; the empty
   clause, in the trace or by propagation at its end, ends the replay.
   Returns the proof node of the empty clause, or 0 (a malformed trace, a
   step that is not RUP, a limit, the deadline, or no memory). */
intptr_t wr_rup_replay(FILE *trace, int variables, const wr_rup_clause *original,
                       int count, clock_t deadline, wr_rup_emit emit, void *ctx) {
  wr_rup_state s={0};
  int i,n=0,status;
  int *lits=NULL;
  intptr_t result=0;
  char header[320],token[32],*end;
  unsigned nv,nc;
  if (variables<0 || variables>RUP_VARIABLE_LIMIT || count<0 || count>=RUP_ROW_LIMIT ||
      !fgets(header,sizeof(header),trace) || !strchr(header,'\n') ||
      sscanf(header,"%%RUPD32 %u %u",&nv,&nc)!=2 ||
      nv!=(unsigned)variables || nc!=(unsigned)count) return 0;
  s.deadline=deadline; s.emit=emit; s.ctx=ctx;
  s.trail=malloc(((size_t)variables+1)*sizeof(int));
  s.reason=malloc(((size_t)variables+1)*sizeof(int));
  s.values=calloc((size_t)variables+1,1);
  s.current=malloc(((size_t)variables+1)*sizeof(int));
  s.next=malloc(((size_t)variables+1)*sizeof(int));
  lits=malloc(((size_t)variables+1)*sizeof(int));
  if (!s.trail || !s.reason || !s.values || !s.current || !s.next || !lits) goto end;
  s.rows=malloc(((size_t)count+1)*sizeof(*s.rows));
  if (!s.rows) goto end;
  s.capacity=count+1;
  for(i=0;i<count;i++) {
    if (!original[i].proof || original[i].count<0 || original[i].count>variables) goto end;
    s.rows[s.count++]=original[i];
  }
  s.originals=count;
  while ((status=fscanf(trace,"%31s",token))==1) {
    long lit;
    intptr_t proof;
    int *copy;
    errno=0;
    lit=strtol(token,&end,10);
    if (errno || *end || lit < -variables || lit > variables || !spend(&s,1)) goto end;
    if (lit) {
      if (n>=variables) goto end;
      lits[n++]=(int)lit;
      continue;
    }
    qsort(lits,(size_t)n,sizeof(int),integer_order);
    for(i=1;i<n;i++) if (lits[i-1]==lits[i]) goto end;
    proof=prove(&s,lits,n);
    if (!proof) goto end;
    if (!n) { result=proof; goto end; }
    copy=malloc((size_t)n*sizeof(int));
    if (!copy) goto end;
    memcpy(copy,lits,(size_t)n*sizeof(int));
    if (!add(&s,copy,n,proof)) { free(copy); goto end; }
    n=0;
  }
  if (!n && status==EOF && !ferror(trace)) result=prove(&s,NULL,0);
end:
  for(i=s.originals;i<s.count;i++) {
    if (i>=count) free((void *)s.rows[i].lits);
  }
  free(s.rows); free(s.values); free(s.trail); free(s.reason);
  free(s.current); free(s.next); free(lits);
  return result;
}
