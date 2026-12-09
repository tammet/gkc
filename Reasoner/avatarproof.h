/* Replay a propositional RUP certificate as resolution and weakening. */
#ifndef GKC_AVATARPROOF_H
#define GKC_AVATARPROOF_H

#include <stdint.h>
#include <stdio.h>
#include <time.h>

typedef struct {
  const int *lits;
  int count;
  intptr_t proof;
} wr_rup_clause;

/* A nonzero return identifies the new proof node. A zero second parent
   indicates weakening. Original rows must have distinct, sorted literals. */
typedef intptr_t (*wr_rup_emit)(void *, const int *, int, intptr_t, intptr_t);

intptr_t wr_rup_replay(FILE *trace, int variables, const wr_rup_clause *original,
                       int count, clock_t deadline, wr_rup_emit emit, void *ctx);

#endif
