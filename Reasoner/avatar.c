/* Run-local labelled clauses and the bridge from first-order search to PicoSAT. */
#include <stdarg.h>
#include "rincludes.h"
#include "../Db/dbhash.h"
#include "avatar.h"
#include "avatarproof.h"
#include "satsolver.h"

#define AV_MAX_LITS 64
#define AV_MAX_VARS 8
#define AV_MAX_WORDS 2048
#define AV_MAX_PERMUTATIONS 4096
#define AV_MAX_SWITCHES 100000
#define AV_MAX_VARIABLES 65536
#define AV_MAX_ROWS 1000000
#define AV_MAX_CLAUSES 4000000
#define AV_MAX_BYTES (256L*1024L*1024L)
#define AV_KEY_BUCKETS 4096

typedef struct avatar_set {
  struct avatar_set *next;
  uint64_t bits;
  int count;
  int lits[];
} avatar_set;

/* AV_CSPLIT and AV_CSDEF (the key clause_split) stand before AV_SPLIT: the
   print of a clause takes the kinds from AV_SPLIT on as SAT clauses */
enum avatar_node_kind { AV_FO, AV_DEFINITION, AV_PROJECTION, AV_CSPLIT, AV_CSDEF, AV_SPLIT, AV_RESOLUTION, AV_WEAKEN };
typedef struct {
  gint key;
  avatar_set *support;
  int *lits, count, component;
  int born;
  unsigned char kind, active, picked, owns_lits;
} avatar_history;

typedef struct {
  gint *key;
  int words, next;
  char name[48];
  gptr definition, positive, negative;
  signed char value, next_value, registered;
  int positive_since, negative_since;
  gint vars[AV_MAX_VARS];
  int nvars;
  gint csatom;   /* clause_split: the atom of the name, 0 for an AVATAR component */
  gptr csdef;    /* clause_split: the definition clause (name | part) */
} avatar_component;

struct wr_avatar_state {
  wr_satsolver *sat;
  avatar_set *sets[AV_KEY_BUCKETS];
  int components[AV_KEY_BUCKETS];
  avatar_component *vars;
  wr_rup_clause *rows;
  avatar_history *history;
  avatar_set *context;
  int nvars, var_capacity, nrows, row_capacity, hist_capacity, hist_count;
  int epoch, dirty, failed, final, name_counter;
  long bytes;
  int splits, conflicts, solves, flips, born, stale, limited, reused, subset_rejected;
  int cut;       /* a cut or rewrite lookup is open: avatar_cond_reduce may accept a reducer outside the support */
  int conflict;  /* an empty clause with a support was given to the SAT solver since the last update */
  long joins, kept_splits, unasserted;
  int late_proofs; /* a refutation without a support found by the update after a conflict or split of the same pick */
  /* clause_split: the symbols of the names in an open-address table, and the symbol $pr */
  gint *csnames, prsymbol;
  int csnames_capacity, csnames_count;
  long cs_splits, cs_reused;
};

/* the FNV-1a hash of count words, folded to its low 32 bits */
static uint64_t key_hash(const gint *words, int count) {
  uint64_t h=UINT64_C(0xcbf29ce484222325);
  for(int i=0;i<count;i++) h=(h^(uint64_t)words[i])*UINT64_C(0x100000001b3);
  return h^(h>>32);
}

/* the order of int for qsort and bsearch */
static int compare_int(const void *p, const void *q) {
  int a=*(const int *)p,b=*(const int *)q;
  return (a>b)-(a<b);
}

/* sys_realloc of p to bytes, counted in s->bytes; NULL and s->failed set when
   the state would pass AV_MAX_BYTES or the allocation fails. The count only
   grows: a reallocation adds its full size. */
static void *room(struct wr_avatar_state *s, void *p, size_t bytes) {
  void *q;
  if (bytes>(size_t)(AV_MAX_BYTES-s->bytes)) { s->failed=1; return NULL; }
  q=sys_realloc(p,bytes);
  if (!q) s->failed=1;
  else s->bytes+=(long)bytes;
  return q;
}

/* the slot of key in the open-addressing table of size (a power of 2):
   its entry, or the empty slot where it goes */
static avatar_history *find_history(avatar_history *table, int size, gint key) {
  unsigned i=(unsigned)(key_hash(&key,1)&(uint64_t)(size-1));
  while (table[i].key && table[i].key!=key) i=(i+1)&(unsigned)(size-1);
  return table+i;
}

/* the AVATAR entry of a history record, or NULL; with create a missing
   entry is made (zeroed except its key), and the table (first 256 slots)
   doubles when half full. A pointer into the table is valid only until the
   next call with create. NULL with s->failed set past AV_MAX_CLAUSES or
   when the memory runs out. */
static avatar_history *history_slot(glb *g, gint history, int create) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_history *slot;
  if (!s || !history || !isdatarec(history)) return NULL;
  if (s->hist_capacity) {
    slot=find_history(s->history,s->hist_capacity,history);
    if (slot->key) return slot;
  }
  if (!create) return NULL;
  if (s->hist_count>=AV_MAX_CLAUSES) { s->failed=1; return NULL; }
  if (s->hist_count*2>=s->hist_capacity) {
    int size=(s->hist_capacity ? s->hist_capacity*2 : 256);
    avatar_history *table=room(s,NULL,(size_t)size*sizeof(*table));
    if (!table) return NULL;
    memset(table,0,(size_t)size*sizeof(*table));
    for(int i=0;i<s->hist_capacity;i++) if (s->history[i].key)
      *find_history(table,size,s->history[i].key)=s->history[i];
    if (s->history) {
      sys_free(s->history);
      s->bytes-=(long)((size_t)s->hist_capacity*sizeof(*table));
    }
    s->history=table;
    s->hist_capacity=size;
  }
  slot=find_history(s->history,s->hist_capacity,history);
  slot->key=history;
  s->hist_count++;
  return slot;
}

/* gives the history record to the AVATAR entry of from (a copy of a
   history record); the literals stay owned by the entry of from. 1 also
   when from has no entry; 0 when the entry cannot be made. */
int wr_avatar_copy_history(glb *g, gint from, gint to) {
  avatar_history *old=history_slot(g,from,0);
  if (!old) return 1;
  avatar_history copy=*old;
  avatar_history *slot=history_slot(g,to,1);
  if (!slot) return 0;
  copy.key=to;
  copy.owns_lits=0;
  *slot=copy;
  return 1;
}

/* the AVATAR entry of a clause (by its history), or NULL */
static avatar_history *clause_slot(glb *g, gptr clause) {
  return clause ? history_slot(g,wr_get_history(g,clause),0) : NULL;
}

/* the support of a clause; NULL is the empty support */
static avatar_set *support(glb *g, gptr clause) {
  avatar_history *h=clause_slot(g,clause);
  return h ? h->support : NULL;
}

/* the interned set of the sorted literals lits: an equal set made before,
   or a new one; bits is a 64-bit filter of the literals for subset. NULL for
   count 0 (the empty support) or when the memory runs out. The sets live
   until wr_avatar_free. */
static avatar_set *intern(struct wr_avatar_state *s, const int *lits, int count) {
  avatar_set *set;
  uint64_t bits=0,h=UINT64_C(0xcbf29ce484222325);
  int bucket;
  if (!count) return NULL;
  for(int i=0;i<count;i++) {
    unsigned code=(unsigned)lits[i];
    h=(h^code)*UINT64_C(0x100000001b3);
    bits|=UINT64_C(1)<<((code*2654435761U)>>26);
  }
  bucket=(int)((h^(h>>32))%AV_KEY_BUCKETS);
  for(set=s->sets[bucket];set;set=set->next)
    if (set->count==count && set->bits==bits &&
        !memcmp(set->lits,lits,(size_t)count*sizeof(int))) return set;
  set=room(s,NULL,sizeof(*set)+(size_t)count*sizeof(int));
  if (!set) return NULL;
  set->next=s->sets[bucket]; s->sets[bucket]=set;
  set->count=count; set->bits=bits;
  memcpy(set->lits,lits,(size_t)count*sizeof(int));
  return set;
}

/* 1 when the set a is a subset of b (NULL is the empty set); both sorted */
static int subset(const avatar_set *a, const avatar_set *b) {
  int i=0,j=0;
  if (!a || a==b) return 1;
  if (!b || a->count>b->count || (a->bits&~b->bits)) return 0;
  while (i<a->count && j<b->count) {
    if (a->lits[i]<b->lits[j]) return 0;
    if (a->lits[i]==b->lits[j]) i++;
    j++;
  }
  return i==a->count;
}

/* the union of two supports, interned; NULL is the empty support */
static avatar_set *join_sets(struct wr_avatar_state *s, avatar_set *a, avatar_set *b) {
  int i=0,j=0,n=0;
  int local[32],*lits=local;
  avatar_set *result;
  if (subset(a,b)) return b;
  if (subset(b,a)) return a;
  if (a->count+b->count>(int)(sizeof(local)/sizeof(*local))) {
    lits=sys_malloc((size_t)(a->count+b->count)*sizeof(int));
    if (!lits) { s->failed=1; return a; }
  }
  while (i<a->count || j<b->count) {
    if (j>=b->count || (i<a->count && a->lits[i]<b->lits[j])) lits[n++]=a->lits[i++];
    else if (i>=a->count || b->lits[j]<a->lits[i]) lits[n++]=b->lits[j++];
    else { lits[n++]=a->lits[i++]; j++; }
  }
  result=intern(s,lits,n);
  if (lits!=local) sys_free(lits);
  return result;
}

/* the context of an inference with one or two parents (second may be
   NULL): the union of their supports, the support of the derived clauses */
void wr_avatar_context(glb *g, gptr first, gptr second) {
  struct wr_avatar_state *s=g->avatar_state;
  s->context=join_sets(s,support(g,first),support(g,second));
}

/* the context of an inference with n parents (unit-resulting resolution) */
void wr_avatar_context_n(glb *g, gptr const *parents, int n) {
  struct wr_avatar_state *s=g->avatar_state;
  s->context=NULL;
  for(int i=0;i<n;i++) s->context=join_sets(s,s->context,support(g,parents[i]));
}

/* avatar_cond_reduce: a reducer outside the support was used; the result of
   the reduction depends on its support too */
void wr_avatar_join(glb *g, gptr clause) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_set *a=support(g,clause);
  if (subset(a,s->context)) return;
  s->context=join_sets(s,s->context,a);
  s->joins++;
}

/* a cut lookup opens with wr_avatar_cut(g,1) and closes with
   wr_avatar_cut_used(g,found), which joins the support of a found reducer */
void wr_avatar_cut(glb *g, int on) {
  g->avatar_state->cut=on;
}

/* closes a cut lookup; returns clause (the reducer found, or NULL) */
gptr wr_avatar_cut_used(glb *g, gptr clause) {
  g->avatar_state->cut=0;
  if (clause) wr_avatar_join(g,clause);
  return clause;
}

/* a new history record of a derived clause: its entry gets the support of
   the context and the current epoch. Each parent must have a support inside
   the context; otherwise (a fault of a caller) the state is marked failed,
   which ends the AVATAR run. */
void wr_avatar_history(glb *g, gptr history) {
  avatar_history *h=history_slot(g,wg_encode_record(g->db,history),1);
  if (!h) { g->avatar_state->failed=1; return; }
  gint key=h->key;
  *h=(avatar_history){.key=key};
  h->support=g->avatar_state->context;
  h->born=g->avatar_state->epoch;
  int tag=wr_get_history_tag(g,wg_decode_int(g->db,
      wr_get_history_record_field(g,history,HISTORY_DERIVATION_TAG_POS)));
  int first=(tag==WR_HISTORY_TAG_PARA ? HISTORY_PARA_PARENT1_POS : HISTORY_PARENT1_POS);
  for(int i=first;i<wg_get_record_len(g->db,history);i++) {
    gint parent=wr_get_history_record_field(g,history,i);
    if (!parent || !isdatarec(parent) || !subset(support(g,rotp(g,parent)),h->support)) {
      g->avatar_state->failed=1;
      return;
    }
  }
}

/* wr_avatar_dead with the entry of the clause found already */
static int dead_slot(glb *g, gptr clause, avatar_history *h) {
  struct wr_avatar_state *s=g->avatar_state;
  if (clause && g->back_subsume && wr_get_cl_backsubsumed(g,clause)) return 1;
  if (!h || !h->support) return 0;
  for(int i=0;i<h->support->count;i++) {
    int lit=h->support->lits[i];
    avatar_component *c=&s->vars[abs(lit)-1];
    if ((lit>0 ? c->value!=1 || c->positive_since>h->born
               : c->value!=-1 || c->negative_since>h->born)) {
      s->stale++;
      return 1;
    }
  }
  return 0;
}

/* 1 when the clause is back subsumed, or when a name of its support has
   not been true in the model since the birth of the clause */
int wr_avatar_dead(glb *g, gptr clause) {
  return dead_slot(g,clause,clause_slot(g,clause));
}

/* a clause that may cut or rewrite the clause of the context: alive; active,
   or with avatar_kept_reduce also a kept clause (an input clause before its
   pick has no entry and no support); its support inside the context, or
   with avatar_cond_reduce in a cut or rewrite lookup any support, which the
   caller joins to the context when the reduction is made */
int wr_avatar_reducer(glb *g, gptr clause) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_history *h=clause_slot(g,clause);
  if (!h) return g->avatar_kept_reduce && !dead_slot(g,clause,NULL);
  if ((!h->active && !g->avatar_kept_reduce) || dead_slot(g,clause,h)) return 0;
  if (subset(h->support,s->context)) return 1;
  if (g->avatar_cond_reduce && s->cut) return 1;
  s->subset_rejected++;
  return 0;
}

/* a demodulator: as a reducer in a cut lookup (the rewrite joins its support) */
int wr_avatar_rewriter(glb *g, gptr clause) {
  struct wr_avatar_state *s=g->avatar_state;
  int saved=s->cut, result;
  s->cut=1;
  result=wr_avatar_reducer(g,clause);
  s->cut=saved;
  return result;
}

/* may first subsume (or rewrite) second: first is alive and its support is
   a subset of the support of second */
int wr_avatar_subsumes(glb *g, gptr first, gptr second) {
  avatar_history *h=clause_slot(g,first);
  return !dead_slot(g,first,h) && subset(h ? h->support : NULL,support(g,second));
}

/* the test after a pick: 0 for a clause picked before or no longer alive;
   else the clause is marked picked and 1 is returned */
int wr_avatar_pick(glb *g, gptr clause) {
  avatar_history *h=history_slot(g,wr_get_history(g,clause),1);
  if (!h) return 0;
  if (h->picked || dead_slot(g,clause,h)) return 0;
  h->picked=1;
  return 1;
}

/* marks a clause active (and picked): it may now reduce other clauses */
void wr_avatar_active(glb *g, gptr clause) {
  avatar_history *h=history_slot(g,wr_get_history(g,clause),1);
  if (h) h->active=h->picked=1;
}

/* the AVATAR state of a run, with an incremental PicoSAT solver; 0 when the
   memory runs out. The caller frees it with wr_avatar_free. */
int wr_avatar_init(glb *g) {
  struct wr_avatar_state *s=sys_malloc(sizeof(*s));
  if (!s) return 0;
  memset(s,0,sizeof(*s));
  s->sat=wr_sat_new(1);
  if (!s->sat) { sys_free(s); return 0; }
  g->avatar_state=s;
  return 1;
}

/* frees the state, its sets, components, tables and the solver; the
   clauses made in g->queue_termbuf stay (they belong to the run) */
void wr_avatar_free(glb *g) {
  struct wr_avatar_state *s=g->avatar_state;
  if (!s) return;
  for(int i=0;i<AV_KEY_BUCKETS;i++) {
    avatar_set *set=s->sets[i];
    while (set) {
      avatar_set *next=set->next;
      sys_free(set); set=next;
    }
  }
  for(int i=0;i<s->nvars;i++) sys_free(s->vars[i].key);
  for(int i=0;i<s->hist_capacity;i++) if (s->history[i].owns_lits) sys_free(s->history[i].lits);
  if (s->history) sys_free(s->history);
  if (s->vars) sys_free(s->vars);
  if (s->rows) sys_free(s->rows);
  if (s->csnames) sys_free(s->csnames);
  wr_sat_free(s->sat);
  sys_free(s);
  g->avatar_state=NULL;
}

/* the two % AVATAR lines of the statistics */
void wr_avatar_stats(glb *g) {
  struct wr_avatar_state *s=g->avatar_state;
  if (!s || !g->print_flag || !g->print_stats) return; // statistics: not at the default level 10
  printf("\n%% AVATAR splits %d components %d reused %d conflicts %d SAT calls %d flips %d activated %d stale %d limited %d subset rejected %d failed %d\n",
            s->splits,s->nvars,s->reused,s->conflicts,s->solves,s->flips,s->born,s->stale,s->limited,s->subset_rejected,s->failed);
  printf("%% AVATAR options split_keep %d cond_reduce %d kept_reduce %d simp %d min_model %d: kept splits %ld joins %ld unasserted %ld rows %d late proofs %d\n",
            g->avatar_split_keep,g->avatar_cond_reduce,g->avatar_kept_reduce,g->avatar_simp,g->avatar_min_model,
            s->kept_splits,s->joins,s->unasserted,s->nrows,s->late_proofs);
}

/* a new history record of the tag AVATAR with count parents (the priority
   of the first parent) in g->queue_termbuf, and its entry of the given kind
   and epoch. Returns the encoded record, or 0 (s->failed set). */
static gint add_history(glb *g, enum avatar_node_kind kind, gptr *parents, int count) {
  gptr save=g->build_buffer;
  gptr h;
  g->build_buffer=g->queue_termbuf;
  h=wr_create_raw_history_record(g,HISTORY_PARENT1_POS+count,g->build_buffer);
  g->build_buffer=save;
  if (!h) { g->avatar_state->failed=1; return 0; }
  wr_set_history_clid(g,h);
  wr_set_history_record_field(g,h,HISTORY_DERIVATION_TAG_POS,
      wg_encode_int(g->db,WR_HISTORY_TAG_AVATAR<<WR_HISTORY_TAG_SHIFT));
  wr_set_history_record_field(g,h,HISTORY_PRIORITY_POS,
      (count ? wr_calc_history_priority2(g,parents[0],NULL) : wg_encode_int(g->db,0)));
  for(int i=0;i<count;i++)
    wr_set_history_record_field(g,h,HISTORY_PARENT1_POS+i,wg_encode_record(g->db,parents[i]));
  wr_set_history_record_derived_order(g,h);
  gint history=wg_encode_record(g->db,h);
  avatar_history *entry=history_slot(g,history,1);
  if (!entry) return 0;
  entry->kind=kind;
  entry->born=g->avatar_state->epoch;
  return history;
}

/* a new empty rule clause of count literals with the history, in
   g->queue_termbuf; the caller fills the literals. NULL (s->failed set)
   when the buffer is full. */
static gptr new_clause(glb *g, int count, gint history) {
  gptr result=wr_create_raw_record(g,CLAUSE_EXTRAHEADERLEN+LIT_WIDTH*count,
                                  RECORD_META_RULE_CLAUSE,g->queue_termbuf);
  if (result) wr_set_history(g,result,history);
  else g->avatar_state->failed=1;
  return result;
}

/* a copy of the propositional literals of a SAT clause or a proof node in
   the entry of its history (owned by the entry); 0 on a failure */
static int put_lits(glb *g, gint history, const int *lits, int count) {
  avatar_history *h=history_slot(g,history,0);
  if (!h) return 0;
  if (count) {
    h->lits=room(g->avatar_state,NULL,(size_t)count*sizeof(int));
    if (!h->lits) return 0;
    h->owns_lits=1;
    memcpy(h->lits,lits,(size_t)count*sizeof(int));
  }
  h->count=count;
  return 1;
}

/* adds the clause of names lits to the solver and as a row for the proof
   replay; clause (no literals) holds the history of the SAT clause. The row
   number must equal the clause number of the solver. 0 on a failure. */
static int add_sat_clause(glb *g, gptr clause, int *lits, int count) {
  struct wr_avatar_state *s=g->avatar_state;
  gint history=wr_get_history(g,clause);
  if (s->nrows>=AV_MAX_ROWS || !put_lits(g,history,lits,count)) return 0;
  if (s->nrows==s->row_capacity) {
    int size=(s->row_capacity ? 2*s->row_capacity : 64);
    wr_rup_clause *rows=room(s,s->rows,(size_t)size*sizeof(*rows));
    if (!rows) return 0;
    s->rows=rows; s->row_capacity=size;
  }
  if (wr_sat_add_clause(s->sat,lits,count)!=s->nrows) return 0;
  s->rows[s->nrows++]=(wr_rup_clause){history_slot(g,history,0)->lits,count,rpto(g,clause)};
  for(int i=0;i<count;i++) s->vars[abs(lits[i])-1].registered=1;
  s->dirty=1;
  return 1;
}

/* the partition of the literals of a clause into parts that share no
   variable: a union-find over the literal positions (root), and each
   variable once with the literal where it first occurs (owner). The parts
   then get their canonical keys one by one. */
typedef struct {
  gint variables[AV_MAX_WORDS];
  int owner[AV_MAX_WORDS];
  int nvars, root[AV_MAX_LITS];
  int visited;
} avatar_partition;

/* the root of the literal position i in the union-find of p */
static int root(avatar_partition *p, int i) {
  while (i!=p->root[i]) i=p->root[i];
  return i;
}

/* records the variables of term, a part of the literal at position owner:
   a variable seen before in another literal joins the two literals. 0 past
   AV_MAX_WORDS visited symbols or a depth of 128 (the clause is not split). */
static int walk_variables(glb *g, gint term, avatar_partition *p, int owner, int depth) {
  int i;
  if (++p->visited>AV_MAX_WORDS || depth>128) return 0;
  if (isvar(term)) {
    for(i=0;i<p->nvars;i++) if (p->variables[i]==term) break;
    if (i==p->nvars) {
      p->variables[i]=term;
      p->owner[i]=owner;
      p->nvars++;
    } else {
      p->root[root(p,owner)]=root(p,p->owner[i]);
    }
  } else if (isdatarec(term)) {
    gptr rec=rotp(g,term);
    for(i=wr_term_unify_startpos(g);i<wr_term_unify_endpos(g,rec);i++)
      if (!walk_variables(g,rec[i],p,owner,depth+1)) return 0;
  }
  return 1;
}

typedef struct {
  gint key[AV_MAX_WORDS];
  int length, members[AV_MAX_LITS], count, nvars;
  gint vars[AV_MAX_VARS];
} avatar_key;

typedef struct {
  gint data[AV_MAX_WORDS];
  int used;
} avatar_words;

/* appends value to w; 0 when w is full (AV_MAX_WORDS) */
static int append(avatar_words *w, gint value) {
  if (w->used>=AV_MAX_WORDS) return 0;
  w->data[w->used++]=value;
  return 1;
}

/* appends the encoding of t to w: a variable as 1 and its number under the
   permutation, a constant as 2 and its gint, a record as 3, its length and
   its fields. 0 for a full w or a variable outside the key. */
static int encode_term(glb *g, gint t, const avatar_key *k, const int *permutation, avatar_words *w) {
  if (isvar(t)) {
    for(int i=0;i<k->nvars;i++) if (k->vars[i]==t)
      return append(w,1) && append(w,permutation[i]);
    return 0;
  }
  if (!isdatarec(t)) return append(w,2) && append(w,t);
  gptr r=rotp(g,t);
  int start=wr_term_unify_startpos(g), end=wr_term_unify_endpos(g,r);
  if (!append(w,3) || !append(w,end-start)) return 0;
  for(int i=start;i<end;i++) if (!encode_term(g,r[i],k,permutation,w)) return 0;
  return 1;
}

/* the lexicographic order of two word arrays (a prefix is smaller) */
static int compare_words(const gint *a, int na, const gint *b, int nb) {
  for(int i=0;i<na && i<nb;i++) if (a[i]!=b[i]) return a[i]<b[i] ? -1 : 1;
  return (na>nb)-(na<nb);
}

/* appends the encoding of literal i of clause to w: the sign (for a ground
   part 0, so that p and ~p share one name), then 0 and the atom, or for an
   equation 1 and its two sides in the order of their encodings, so that
   s=t and t=s have one key. 0 when w is full. */
static int encode_literal(glb *g, gptr clause, int i, const avatar_key *key,
                          const int *permutation, avatar_words *w) {
  gint atom=wg_get_rule_clause_atom(g->db,clause,i);
  gint meta=wg_get_rule_clause_atom_meta(g->db,clause,i);
  if (!append(w,key->nvars && wg_atom_meta_is_neg(g->db,meta) ? 1 : 0)) return 0;
  if (!wr_equality_atom(g,atom))
    return append(w,0) && encode_term(g,atom,key,permutation,w);
  avatar_words a={.used=0},b={.used=0};
  gptr eq=rotp(g,atom);
  if (!encode_term(g,eq[RECORD_HEADER_GINTS+g->unify_funarg1pos],key,permutation,&a) ||
      !encode_term(g,eq[RECORD_HEADER_GINTS+g->unify_funarg2pos],key,permutation,&b) ||
      !append(w,1) || w->used+a.used+b.used>AV_MAX_WORDS) return 0;
  avatar_words *first=&a,*second=&b;
  if (compare_words(a.data,a.used,b.data,b.used)>0) { first=&b; second=&a; }
  memcpy(w->data+w->used,first->data,(size_t)first->used*sizeof(gint));
  w->used+=first->used;
  memcpy(w->data+w->used,second->data,(size_t)second->used*sizeof(gint));
  w->used+=second->used;
  return 1;
}

/* the next permutation of a in lexicographic order; 0 after the last */
static int next_permutation(int *a, int n) {
  int i=n-2,j=n-1,tmp;
  while (i>=0 && a[i]>a[i+1]) i--;
  if (i<0) return 0;
  while (a[j]<a[i]) j--;
  tmp=a[i]; a[i]=a[j]; a[j]=tmp;
  for(j=n-1,i++;i<j;i++,j--) { tmp=a[i]; a[i]=a[j]; a[j]=tmp; }
  return 1;
}

/* the canonical key of the part key->members of cl: for each numbering of
   its variables, the literal encodings sorted with repeats dropped; the
   smallest of these is key->key. Each numbering costs one unit of *budget
   (shared by the parts of one clause). 0 when the budget, the time or the
   words run out. */
static int canonical(glb *g, gptr cl, avatar_key *key, int *budget) {
  int order[AV_MAX_LITS], starts[AV_MAX_LITS+1], permutation[AV_MAX_VARS];
  for(int i=0;i<key->nvars;i++) permutation[i]=i;
  do {
    avatar_words w={.used=0}, sorted={.used=0};
    if (!*budget || wr_time_limit_reached(g)) return 0;
    (*budget)--;
    for(int i=0;i<key->count;i++) {
      starts[i]=w.used;
      if (!encode_literal(g,cl,key->members[i],key,permutation,&w)) return 0;
    }
    starts[key->count]=w.used;
    for(int i=0;i<key->count;i++) {
      int j=i;
      while (j>0) {
        int a=order[j-1];
        if (compare_words(w.data+starts[a],starts[a+1]-starts[a],
                          w.data+starts[i],starts[i+1]-starts[i])<=0) break;
        order[j--]=a;
      }
      order[j]=i;
    }
    for(int i=0;i<key->count;i++) {
      int a=order[i], n=starts[a+1]-starts[a];
      if (i) {
        int b=order[i-1];
        if (!compare_words(w.data+starts[a],n,w.data+starts[b],starts[b+1]-starts[b])) continue;
      }
      if (!append(&sorted,n) || sorted.used+n>AV_MAX_WORDS) return 0;
      memcpy(sorted.data+sorted.used,w.data+starts[a],(size_t)n*sizeof(gint));
      sorted.used+=n;
    }
    if (!key->length || compare_words(sorted.data,sorted.used,key->key,key->length)<0) {
      key->length=sorted.used;
      memcpy(key->key,sorted.data,(size_t)sorted.used*sizeof(gint));
    }
  } while (next_permutation(permutation,key->nvars));
  return 1;
}

/* 1 when a URI with name exists in the string hash of the database, so a
   new name of a component does not reuse a symbol of the input */
static int existing_symbol(glb *g, char *name) {
  void *db=g->db;
  db_memsegment_header *h=dbmemsegh(db);
  gint size=(gint)strlen(name)+1;
  unsigned long hash=wg_hash_typedstr_sum(name,NULL,size);
  hash%=h->strhash_area_header.arraylength;
  gint chain=dbfetch(db,h->strhash_area_header.arraystart+sizeof(gint)*hash);
  return chain && wg_find_strhash_bucket(db,name,NULL,WG_URITYPE,size,chain);
}

/* a new clause of the literals key->members of clause (each negated with
   negate), with the history; the atoms are shared with clause */
static gptr copy_component(glb *g, gptr clause, const avatar_key *key, int negate, gint history) {
  gptr copy=new_clause(g,key->count,history);
  if (!copy) return NULL;
  for(int i=0;i<key->count;i++) {
    int j=key->members[i];
    gint meta=wg_get_rule_clause_atom_meta(g->db,clause,j);
    if (negate) meta^=ATOM_META_NEG_RAWMASK;
    wg_set_rule_clause_atom_meta(g->db,copy,i,meta);
    wg_set_rule_clause_atom(g->db,copy,i,wg_get_rule_clause_atom(g->db,clause,j));
  }
  return copy;
}

/* the propositional variable of a part: an earlier component with the same
   key, or a new one with a fresh name gkc_avatar_K, its definition, its
   positive clause and (for a ground part) its negative clause. Returns the
   signed variable (negative for a negative ground literal), or 0 on a
   failure. */
static int component(glb *g, gptr clause, const avatar_key *key) {
  struct wr_avatar_state *s=g->avatar_state;
  unsigned bucket=(unsigned)(key_hash(key->key,key->length)%AV_KEY_BUCKETS);
  int neg=!key->nvars && wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,clause,key->members[0]));
  int id;
  for(id=s->components[bucket];id;id=s->vars[id-1].next) {
    avatar_component *c=&s->vars[id-1];
    if (c->words==key->length && !memcmp(c->key,key->key,(size_t)key->length*sizeof(gint))) {
      s->reused++;
      return neg ? -id : id;
    }
  }
  if (s->nvars==s->var_capacity) {
    int size=(s->var_capacity ? s->var_capacity*2 : 64);
    avatar_component *vars=room(s,s->vars,(size_t)size*sizeof(*vars));
    if (!vars) return 0;
    s->vars=vars; s->var_capacity=size;
  }
  id=++s->nvars;
  avatar_component *c=&s->vars[id-1];
  memset(c,0,sizeof(*c));
  c->key=room(s,NULL,(size_t)key->length*sizeof(gint));
  if (!c->key) return 0;
  memcpy(c->key,key->key,(size_t)key->length*sizeof(gint));
  c->words=key->length; c->nvars=key->nvars;
  memcpy(c->vars,key->vars,(size_t)key->nvars*sizeof(gint));
  do {
    snprintf(c->name,sizeof(c->name),"gkc_avatar_%d",++s->name_counter);
  } while (existing_symbol(g,c->name));
  gint history=add_history(g,AV_DEFINITION,NULL,0);
  if (!history) return 0;
  history_slot(g,history,0)->component=id;
  c->definition=c->positive=copy_component(g,clause,key,neg,history);
  if (!c->positive) return 0;
  if (!key->nvars) {
    c->negative=copy_component(g,clause,key,!neg,0);
    if (!c->negative) return 0;
  }
  c->next=s->components[bucket];
  s->components[bucket]=id;
  return neg ? -id : id;
}

/* the keys of the n parts of a clause of len literals: the literals and the
   variables of the part of each root of roots, in the canonical form; 0 when a
   part has more than AV_MAX_VARS variables or the budget of the canonical form
   runs out, else 1 */
static int part_keys(glb *g, gptr clause, avatar_partition *p, int *roots, int n, int len,
                     avatar_key *keys, int *budget) {
  for(int c=0;c<n;c++) {
    avatar_key *k=&keys[c];
    k->length=k->count=k->nvars=0;
    for(int i=0;i<len;i++) if (root(p,i)==roots[c]) k->members[k->count++]=i;
    for(int i=0;i<p->nvars;i++) if (root(p,p->owner[i])==roots[c]) {
      if (k->nvars==AV_MAX_VARS) return 0;
      k->vars[k->nvars++]=p->variables[i];
    }
    if (!canonical(g,clause,k,budget)) return 0;
  }
  return 1;
}

/* the split of the picked clause into parts that share no variable: with
   two parts or more, the clause of their names and of the negated support
   of the clause goes to the solver (no SAT clause when it is a tautology).
   After a split the loop drops the picked clause: its parts come back as the
   clauses of the names that are true. 1 for a split, 0 for none, -1 for a
   failure. */
int wr_avatar_split(glb *g, gptr clause) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_partition p={0};
  int len,components=0,budget=AV_MAX_PERMUTATIONS;
  int roots[AV_MAX_LITS], signs[AV_MAX_LITS];
  gptr parents[AV_MAX_LITS+1];
  avatar_history *h=clause_slot(g,clause);
  if (!wg_rec_is_rule_clause(g->db,clause) || (h && h->kind==AV_PROJECTION)) return 0;
  len=wg_count_clause_atoms(g->db,clause);
  if (len<2 || len>AV_MAX_LITS) return 0;
  if (s->nvars+len>AV_MAX_VARIABLES || s->nrows>=AV_MAX_ROWS) { s->limited++; return 0; }
  for(int i=0;i<len;i++) p.root[i]=i;
  for(int i=0;i<len;i++) {
    gint atom=wg_get_rule_clause_atom(g->db,clause,i);
    if (wr_specialcomp_lit(g,atom) || wr_answer_lit(g,atom) ||
        !walk_variables(g,atom,&p,i,0)) return 0;
  }
  for(int i=0;i<len;i++) if (root(&p,i)==i) roots[components++]=i;
  if (components<2) return 0;
  avatar_key *keys=sys_malloc((size_t)components*sizeof(*keys));
  if (!keys) { s->failed=1; return -1; }
  if (!part_keys(g,clause,&p,roots,components,len,keys,&budget)) { sys_free(keys); s->limited++; return 0; }
  for(int c=0;c<components;c++) {
    signs[c]=component(g,clause,&keys[c]);
    if (!signs[c]) { sys_free(keys); s->failed=1; return -1; }
    parents[c+1]=s->vars[abs(signs[c])-1].definition;
  }
  sys_free(keys);
  avatar_set *a=support(g,clause);
  int n=components+(a ? a->count : 0);
  int *lits=sys_malloc((size_t)n*sizeof(int));
  if (!lits) { s->failed=1; return -1; }
  memcpy(lits,signs,(size_t)components*sizeof(int));
  if (a) for(int i=0;i<a->count;i++) lits[components+i]=-a->lits[i];
  qsort(lits,(size_t)n,sizeof(int),compare_int);
  for(int i=0;i<n;i++) {
    if (bsearch(&(int){-lits[i]},lits,(size_t)n,sizeof(int),compare_int)) {
      sys_free(lits);
      return 0;
    }
  }
  int unique=0;
  for(int i=0;i<n;i++) if (!unique || lits[i]!=lits[unique-1]) lits[unique++]=lits[i];
  parents[0]=clause;
  gint history=add_history(g,AV_SPLIT,parents,components+1);
  gptr row=history ? new_clause(g,0,history) : NULL;
  if (!row || !add_sat_clause(g,row,lits,unique)) s->failed=1;
  else s->splits++;
  sys_free(lits);
  return s->failed ? -1 : 1;
}

/* avatar_split_keep: the split of a clause that is kept (or of an input clause) */
int wr_avatar_split_kept(glb *g, gptr clause) {
  int split=wr_avatar_split(g,clause);
  if (split>0) g->avatar_state->kept_splits++;
  return split;
}

/* ---- clause_split: splitting by new predicates, without a SAT solver ----

   A clause whose literals fall into two or more parts that share no variable,
   at least two of them not ground, becomes the clause of names
   ~n1 | ... | ~nk | (the ground literals) and, for each part named for the
   first time, the definition clause n | (the part). The name n is a new
   propositional atom $pr(gkc_split_K), defined as the negation of the
   universal closure of its part. A part equal to an earlier one up to the
   names of its variables (the key of canonical) gets the earlier name.
   With clause_split_ground, a clause with one part that is not ground and
   at least one ground literal also splits. */

/* the slot of symbol in the open-addressing table of the names, or the
   empty slot where it goes */
static unsigned csname_slot(struct wr_avatar_state *s, gint symbol) {
  unsigned mask=(unsigned)s->csnames_capacity-1;
  unsigned i=(unsigned)key_hash(&symbol,1)&mask;
  while (s->csnames[i] && s->csnames[i]!=symbol) i=(i+1)&mask;
  return i;
}

/* adds a name symbol to the table (first 256 slots, doubling when half
   full); 0 when the memory runs out */
static int csname_add(struct wr_avatar_state *s, gint symbol) {
  if (2*(s->csnames_count+1)>s->csnames_capacity) {
    int size=(s->csnames_capacity ? 2*s->csnames_capacity : 256), old_size=s->csnames_capacity;
    gint *old=s->csnames, *table=room(s,NULL,(size_t)size*sizeof(gint));
    if (!table) return 0;
    memset(table,0,(size_t)size*sizeof(gint));
    s->csnames=table; s->csnames_capacity=size;
    for(int i=0;i<old_size;i++) if (old[i]) s->csnames[csname_slot(s,old[i])]=old[i];
    if (old) sys_free(old);
  }
  s->csnames[csname_slot(s,symbol)]=symbol;
  s->csnames_count++;
  return 1;
}

/* the state of the key avatar without its use by the search: the table of the
   parts and the history slots; 0 for a failure */
int wr_csplit_init(glb *g) {
  if (!wr_avatar_init(g)) return 0;
  g->avatar_state->prsymbol=wg_encode_uri(g->db,"$pr",NULL);
  if (!g->avatar_state->prsymbol) { wr_avatar_free(g); return 0; }
  return 1;
}

/* 1 when the atom is a name of clause_split */
int wr_csplit_name(glb *g, gint atom) {
  struct wr_avatar_state *s=g->avatar_state;
  if (!s || !s->csnames_count || !isdatarec(atom)) return 0;
  gptr r=rotp(g,atom);
  int start=wr_term_unify_startpos(g);
  if (wr_term_unify_endpos(g,r)-start!=2 || r[start]!=s->prsymbol) return 0;
  return s->csnames[csname_slot(s,r[start+1])]==r[start+1];
}

/* the name of a part: an earlier one, or a new name with its definition
   (a record of the part, for the proof) and its definition clause;
   *fresh is 1 for a new name; 0 for a failure */
static int cs_component(glb *g, gptr clause, const avatar_key *key, int *fresh) {
  struct wr_avatar_state *s=g->avatar_state;
  unsigned bucket=(unsigned)(key_hash(key->key,key->length)%AV_KEY_BUCKETS);
  int id;
  *fresh=0;
  for(id=s->components[bucket];id;id=s->vars[id-1].next) {
    avatar_component *c=&s->vars[id-1];
    if (c->words==key->length && !memcmp(c->key,key->key,(size_t)key->length*sizeof(gint))) {
      s->cs_reused++;
      return id;
    }
  }
  if (s->nvars==s->var_capacity) {
    int size=(s->var_capacity ? s->var_capacity*2 : 64);
    avatar_component *vars=room(s,s->vars,(size_t)size*sizeof(*vars));
    if (!vars) return 0;
    s->vars=vars; s->var_capacity=size;
  }
  id=s->nvars+1;
  avatar_component *c=&s->vars[id-1];
  memset(c,0,sizeof(*c));
  c->key=room(s,NULL,(size_t)key->length*sizeof(gint));
  if (!c->key) return 0;
  s->nvars++;
  memcpy(c->key,key->key,(size_t)key->length*sizeof(gint));
  c->words=key->length; c->nvars=key->nvars;
  memcpy(c->vars,key->vars,(size_t)key->nvars*sizeof(gint));
  do {
    snprintf(c->name,sizeof(c->name),"gkc_split_%d",++s->name_counter);
  } while (existing_symbol(g,c->name));
  gint symbol=wg_encode_uri(g->db,c->name,NULL);
  gptr atom=wr_create_atom(g,2);
  if (!symbol || !atom || !csname_add(s,symbol)) { s->failed=1; return 0; }
  wr_set_atom_subterm(g,atom,0,s->prsymbol);
  wr_set_atom_subterm(g,atom,1,symbol);
  c->csatom=wg_encode_record(g->db,atom);
  gint history=add_history(g,AV_DEFINITION,NULL,0);
  if (!history) return 0;
  history_slot(g,history,0)->component=id;
  c->definition=copy_component(g,clause,key,0,history);
  if (!c->definition) return 0;
  // the definition clause n | (the part), with the priority of the clause
  history=add_history(g,AV_CSDEF,&c->definition,1);
  if (!history) return 0;
  wr_set_history_record_field(g,rotp(g,history),HISTORY_PRIORITY_POS,wr_calc_history_priority2(g,clause,NULL));
  c->csdef=new_clause(g,key->count+1,history);
  if (!c->csdef) return 0;
  wg_set_rule_clause_atom_meta(g->db,c->csdef,0,encode_smallint(0));
  wg_set_rule_clause_atom(g->db,c->csdef,0,c->csatom);
  for(int i=0;i<key->count;i++) {
    int j=key->members[i];
    wg_set_rule_clause_atom_meta(g->db,c->csdef,i+1,wg_get_rule_clause_atom_meta(g->db,clause,j));
    wg_set_rule_clause_atom(g->db,c->csdef,i+1,wg_get_rule_clause_atom(g->db,clause,j));
  }
  c->next=s->components[bucket];
  s->components[bucket]=id;
  *fresh=1;
  return id;
}

/* the new clauses of the split of a clause in out: the definition clauses of
   new names, then the clause of names; the count, or 0 without a split */
static int csplit(glb *g, gptr clause, gptr *out) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_partition p={0};
  int len,nonground=0,ground_lits=0,ground_other=0,count=0,budget=AV_MAX_PERMUTATIONS;
  int roots[AV_MAX_LITS], hasvar[AV_MAX_LITS]={0};
  gint atoms[AV_MAX_LITS];
  gptr parents[AV_MAX_LITS+1];
  if (!s || s->failed || !wg_rec_is_rule_clause(g->db,clause)) return 0;
  len=wg_count_clause_atoms(g->db,clause);
  if (len<2 || len>AV_MAX_LITS || s->nvars+len>AV_MAX_VARIABLES) return 0;
  for(int i=0;i<len;i++) p.root[i]=i;
  for(int i=0;i<len;i++) {
    gint atom=wg_get_rule_clause_atom(g->db,clause,i);
    if (wr_specialcomp_lit(g,atom) || wr_answer_lit(g,atom) ||
        !walk_variables(g,atom,&p,i,0)) return 0;
  }
  for(int i=0;i<p.nvars;i++) hasvar[root(&p,p.owner[i])]=1;
  for(int i=0;i<len;i++) {
    if (!hasvar[root(&p,i)]) {
      ground_lits++;
      if (!wr_csplit_name(g,wg_get_rule_clause_atom(g->db,clause,i))) ground_other++;
    }
    else if (root(&p,i)==i) roots[nonground++]=i;
  }
  // clause_split_ground: one part that is not ground and at least one ground
  // literal that is not a name also split, into n | L and ~n | (the ground
  // literals). A name does not count: a clause of names and one part, such as
  // a definition clause n | L, already has the form of the split
  if (nonground<2 && !(nonground==1 && ground_other && (g->clause_split_ground))) return 0;
  avatar_key *keys=sys_malloc((size_t)nonground*sizeof(*keys));
  if (!keys) return 0;
  if (!part_keys(g,clause,&p,roots,nonground,len,keys,&budget)) { sys_free(keys); s->limited++; return 0; }
  for(int c=0;c<nonground;c++) {
    int fresh, id=cs_component(g,clause,&keys[c],&fresh);
    if (!id) { sys_free(keys); s->failed=1; return 0; }
    atoms[c]=s->vars[id-1].csatom;
    parents[c+1]=s->vars[id-1].definition;
    if (fresh) out[count++]=s->vars[id-1].csdef;
  }
  sys_free(keys);
  parents[0]=clause;
  gint history=add_history(g,AV_CSPLIT,parents,nonground+1);
  gptr names=history ? new_clause(g,nonground+ground_lits,history) : NULL;
  if (!names) { s->failed=1; return 0; }
  for(int c=0;c<nonground;c++) {
    wg_set_rule_clause_atom_meta(g->db,names,c,ATOM_META_NEG);
    wg_set_rule_clause_atom(g->db,names,c,atoms[c]);
  }
  for(int i=0,j=nonground;i<len;i++) if (!hasvar[root(&p,i)]) {
    wg_set_rule_clause_atom_meta(g->db,names,j,wg_get_rule_clause_atom_meta(g->db,clause,i));
    wg_set_rule_clause_atom(g->db,names,j++,wg_get_rule_clause_atom(g->db,clause,i));
  }
  out[count++]=names;
  s->cs_splits++;
  // debug print: the length, parts, ground literals, new names and derivation depth (stored
  // only with deriv_depth_weight above 0) of each split clause
  if ((g->print_flag) && (g->print_level_flag)>15)
    wr_printf("%% csplit len %d parts %d ground %d new %d depth %d\n",len,nonground,ground_lits,
              count-1,wr_history_depth(g,wr_get_history(g,clause)));
  return count;
}

/* clause_split: the new clauses of the split go to the pick queues in place
   of the clause; 1 when the clause was split */
int wr_csplit_store(glb *g, gptr clause) {
  gptr out[AV_MAX_LITS+1];
  int n=csplit(g,clause,out);
  for(int i=0;i<n;i++) {
    int size,depth,length;
    int weight=wr_calc_clause_weight(g,out[i],&size,&depth,&length);
    if (g->use_strong_unit_cutoff) wr_cl_store_res_units(g,out[i]);
    wr_push_cl_clpick_queues(g,(g->clpick_queues),out[i],weight);
  }
  return n>0;
}

/* clause_split: after the literal selection of a clause, a positive name is
   not resolvable while the clause has a literal that is not a name; when no
   literal is left resolvable, every literal that is not a name becomes
   resolvable */
void wr_csplit_select(glb *g, gptr cl) {
  struct wr_avatar_state *s=g->avatar_state;
  int len,names=0,other=0,open=0;
  unsigned char isname[AV_MAX_LITS];
  if (!s || !s->csnames_count || !wg_rec_is_rule_clause(g->db,cl)) return;
  len=wg_count_clause_atoms(g->db,cl);
  if (len<2 || len>AV_MAX_LITS) return;
  for(int i=0;i<len;i++) {
    isname[i]=(unsigned char)wr_csplit_name(g,wg_get_rule_clause_atom(g->db,cl,i));
    if (!isname[i]) other++;
    else if (!wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,i))) names++;
  }
  if (!names || !other) return;
  for(int i=0;i<len;i++) {
    if (isname[i] && !wg_atom_meta_is_neg(g->db,wg_get_rule_clause_atom_meta(g->db,cl,i)))
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,0);
    else if ((g->tmp_resolvability_vec)[i+1]) open++;
  }
  if (!open) {
    for(int i=0;i<len;i++) if (!isname[i])
      (g->tmp_resolvability_vec)=wr_vec_store(g,g->tmp_resolvability_vec,i+1,1);
  }
}

/* the % clause_split line of the statistics */
void wr_csplit_stats(glb *g) {
  struct wr_avatar_state *s=g->avatar_state;
  if (!s || !g->print_flag || !g->print_stats) return; // statistics: not at the default level 10
  printf("\n%% clause_split %d: splits %ld names %d reused %ld limited %d failed %d ground %d\n",
         g->clause_split,s->cs_splits,s->nvars,s->cs_reused,s->limited,s->failed,g->clause_split_ground);
}

/* called by wr_register_answer for an empty clause with the history: with a
   support, the negation of the support goes to the solver as a conflict
   clause and 1 is returned (the empty clause is not an answer); without a
   support 0 (a refutation). A copy of the history record keeps the
   conflict for the proof. 1 also for a failed state. */
int wr_avatar_conflict(glb *g, gint history) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_history *h=history_slot(g,history,0);
  if (s->failed) return 1;
  if (!h || !h->support) return 0;
  avatar_set *set=h->support;
  gptr copy=wr_copy_raw_history_record(g,rotp(g,history),g->queue_termbuf);
  if (!copy) { s->failed=1; return 1; }
  gint copied=wg_encode_record(g->db,copy);
  if (!wr_avatar_copy_history(g,history,copied)) { s->failed=1; return 1; }
  gptr row=new_clause(g,0,copied);
  int *lits=sys_malloc((size_t)set->count*sizeof(int));
  if (!lits) { s->failed=1; return 1; }
  for(int i=0;i<set->count;i++) lits[i]=-set->lits[set->count-1-i];
  if (!row || !add_sat_clause(g,row,lits,set->count)) s->failed=1;
  else {
    s->conflicts++;
    s->conflict=1;
    /* the inferences of the picked clause go on: the caller set
       proof_found for this empty clause before the call; without a
       registered refutation the flag goes back to 0, and the model is
       updated at the next pick */
    if (!(g->answers && (((g->answers)[1]-2)/2)>=1)) {
      g->proof_found=0;
      g->proof_history=0;
    }
  }
  sys_free(lits);
  return 1;
}

/* 1 when the loop must update the model before the next pick: a split or a
   conflict since the last update, or a failure */
int wr_avatar_pending(glb *g) {
  struct wr_avatar_state *s=g->avatar_state;
  return s && (s->dirty || s->failed) && !s->final;
}

/* an empty clause with a support since the last update, or a failure: the
   inferences of the picked clause stop and the loop updates the model */
int wr_avatar_conflicted(glb *g) {
  struct wr_avatar_state *s=g->avatar_state;
  return s && (s->conflict || s->failed) && !s->final;
}

/* a refutation without a support is registered as an answer */
static int have_real_answer(glb *g) {
  return g->answers && (((g->answers)[1]-2)/2)>=1;
}

/* a component whose name became true: its clause (the positive one, or the
   negative one of a ground part) is copied with the support {lit} and goes
   to the pick queues. 0 on a failure. */
static int activate(glb *g, int lit) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_component *c=&s->vars[abs(lit)-1];
  gptr templ=lit>0 ? c->positive : c->negative;
  if (!templ) return 1;
  gint h=add_history(g,AV_PROJECTION,&c->definition,1);
  if (!h) return 0;
  avatar_history *slot=history_slot(g,h,0);
  slot->support=intern(s,&lit,1); slot->component=lit;
  int n=wg_count_clause_atoms(g->db,templ);
  gptr cl=new_clause(g,n,h);
  if (s->failed || !cl) return 0;
  memcpy(cl+RECORD_HEADER_GINTS+CLAUSE_EXTRAHEADERLEN,
         templ+RECORD_HEADER_GINTS+CLAUSE_EXTRAHEADERLEN,(size_t)(n*LIT_WIDTH)*sizeof(gint));
  int size,depth,length;
  int weight=wr_calc_clause_weight(g,cl,&size,&depth,&length);
  wr_push_cl_clpick_queues(g,g->clpick_queues,cl,weight);
  s->born++;
  return !g->alloc_err;
}

/* the callback of wr_rup_replay: a proof node of the SAT side, a resolution
   of two rows (or a weakening of one) with the literals lits; returns the
   node as a relative pointer, or 0 on a failure */
static intptr_t emit_rup(void *ctx, const int *lits, int n, intptr_t first, intptr_t second) {
  glb *g=ctx;
  gptr parents[2]={rotp(g,(gint)first),second ? rotp(g,(gint)second) : NULL};
  gint h=add_history(g,second ? AV_RESOLUTION : AV_WEAKEN,parents,second ? 2 : 1);
  gptr node=h ? new_clause(g,0,h) : NULL;
  if (!node || !put_lits(g,h,lits,n)) return 0;
  return rpto(g,node);
}

/* the clock time when the run must stop: the earliest of the run limits
   (max_run_dseconds, max_run_seconds) and the limit of all runs
   (max_seconds); 0 for none */
static long deadline(glb *g) {
  long result=0;
  if (g->max_run_dseconds) result=(long)g->run_start_clock+(long)g->max_run_dseconds*(CLOCKS_PER_SEC/10);
  if (g->max_run_seconds) {
    long limit=(long)g->run_start_clock+(long)g->max_run_seconds*CLOCKS_PER_SEC;
    if (!result || limit<result) result=limit;
  }
  if (g->max_seconds) {
    long limit=(long)dbmemsegh(g->db)->allruns_start_clock+(long)g->max_seconds*CLOCKS_PER_SEC;
    if (!result || limit<result) result=limit;
  }
  return result;
}

/* avatar_min_model: a component whose value the model changes is asserted
   only when a SAT clause needs it; a component that keeps its value stays
   (its clauses stay alive). A component not asserted gives no clause. */
static int minimise(struct wr_avatar_state *s) {
  int n=s->nvars, total=0, ok=1;
  int *start=NULL, *occ=NULL, *count=NULL, *fill=NULL;
  for(int i=0;i<s->nrows;i++) total+=s->rows[i].count;
  start=sys_malloc((size_t)(n+1)*sizeof(int));
  fill=sys_malloc((size_t)(n+1)*sizeof(int));
  occ=sys_malloc((size_t)(total ? total : 1)*sizeof(int));
  count=sys_malloc((size_t)(s->nrows ? s->nrows : 1)*sizeof(int));
  if (!start || !fill || !occ || !count) { ok=0; goto done; }
  memset(start,0,(size_t)(n+1)*sizeof(int));
  /* the rows where a literal of each variable is true, and the number of true literals of each row */
  for(int i=0;i<s->nrows;i++) {
    const wr_rup_clause *row=&s->rows[i];
    count[i]=0;
    for(int j=0;j<row->count;j++) {
      int l=row->lits[j], v=abs(l)-1;
      if (s->vars[v].next_value==(l>0 ? 1 : -1)) { count[i]++; start[v+1]++; }
    }
  }
  for(int v=0;v<n;v++) start[v+1]+=start[v];
  memcpy(fill,start,(size_t)(n+1)*sizeof(int));
  for(int i=0;i<s->nrows;i++) {
    const wr_rup_clause *row=&s->rows[i];
    for(int j=0;j<row->count;j++) {
      int l=row->lits[j], v=abs(l)-1;
      if (s->vars[v].next_value==(l>0 ? 1 : -1)) occ[fill[v]++]=i;
    }
  }
  for(int v=0;v<n;v++) {
    avatar_component *c=&s->vars[v];
    int k;
    if (!c->next_value || c->next_value==c->value) continue;
    for(k=start[v];k<start[v+1];k++) if (count[occ[k]]<2) break;
    if (k<start[v+1]) continue; /* a row has no other true literal */
    for(k=start[v];k<start[v+1];k++) count[occ[k]]--;
    c->next_value=0;
    s->unasserted++;
  }
done:
  if (start) sys_free(start);
  if (fill) sys_free(fill);
  if (occ) sys_free(occ);
  if (count) sys_free(count);
  return ok;
}

/* solves the SAT side after a split or a conflict. Unsatisfiable: the RUP
   proof is replayed, registered as the answer, and 1 is returned. Satisfiable:
   the new model (made smaller with avatar_min_model) starts a new epoch, the
   components that became true are activated, and 0 is returned. An empty
   clause without a support from the same pick is the proof (1). -1 for a
   failure or a limit (AV_MAX_SWITCHES, AV_MAX_BYTES, the deadline). */
int wr_avatar_update(glb *g) {
  struct wr_avatar_state *s=g->avatar_state;
  if (s->failed) goto stop;
  if (!s->dirty) return 0;
  if (have_real_answer(g)) {
    /* an empty clause without a support came in the same pick as a split or
       a conflict; a later conflict overwrote proof_history, so the proof is
       the stored copy of the first answer */
    s->final=1;
    s->late_proofs++;
    g->proof_found=1;
    g->proof_history=(g->answers)[3];
    return 1;
  }
  s->conflict=0;
  g->proof_found=0;
  g->proof_history=0;
  if (s->flips>=AV_MAX_SWITCHES || wr_sat_bytes(s->sat)>AV_MAX_BYTES) goto stop;
  long limit=deadline(g);
  if (limit && clock()>=limit) goto stop;
  wr_sat_set_deadline(s->sat,limit);
  int status=wr_sat_solve(s->sat,-1);
  s->solves++;
  if (status==WR_SAT_UNSATISFIABLE) {
    FILE *trace=tmpfile();
    intptr_t proof=0;
    if (trace) {
      if (wr_sat_write_rup(s->sat,trace))
        proof=wr_rup_replay(trace,wr_sat_var_count(s->sat),s->rows,s->nrows,(clock_t)limit,emit_rup,g);
      fclose(trace);
    }
    if (!proof || s->failed) goto stop;
    gptr last=rotp(g,(gint)proof);
    s->final=1;
    g->proof_history=wr_get_history(g,last);
    if (wr_register_answer(g,NULL,g->proof_history)<0) goto stop;
    g->proof_found=1;
    return 1;
  }
  if (status!=WR_SAT_SATISFIABLE) goto stop;
  for(int i=0;i<s->nvars;i++) {
    int v=wr_sat_value(s->sat,i+1);
    s->vars[i].next_value=s->vars[i].registered ? (v>0 ? 1 : -1) : 0;
  }
  // the check of the model: every SAT clause given (s->rows) is true in it
  for(int i=0;i<s->nrows;i++) {
    const wr_rup_clause *row=&s->rows[i];
    int j;
    for(j=0;j<row->count;j++) {
      int l=row->lits[j];
      if (s->vars[abs(l)-1].next_value==(l>0 ? 1 : -1)) break;
    }
    if (j==row->count) goto stop;
  }
  if (g->avatar_min_model && !minimise(s)) goto stop;
  // a new epoch: the new values; a component that had a value and changes
  // it counts as one switch of this update (the limit AV_MAX_SWITCHES)
  s->epoch++;
  int flipped=0;
  for(int i=0;i<s->nvars;i++) {
    avatar_component *c=&s->vars[i];
    if (!c->registered || c->value==c->next_value) continue;
    if (c->value) flipped=1;
    c->value=c->next_value;
    if (c->value>0) c->positive_since=s->epoch;
    else c->negative_since=s->epoch;
  }
  s->flips+=flipped;
  // the components that got their value in this epoch: their clauses go to
  // the search (activate)
  for(int i=0;i<s->nvars;i++) {
    avatar_component *c=&s->vars[i];
    if (c->value>0 && c->positive_since==s->epoch && !activate(g,i+1)) goto stop;
    if (c->value<0 && c->negative_since==s->epoch && !activate(g,-(i+1))) goto stop;
  }
  s->dirty=0;
  return 0;
stop:
  s->failed=1;
  g->proof_found=0;
  g->proof_history=0;
  return -1;
}

/* printf into *buf at pos, which grows as needed; the new position, or -1
   (also when pos is -1, so a chain of calls stops at the first failure) */
static int print_text(glb *g, char **buf, int *len, int pos, const char *fmt, ...) {
  va_list args;
  int needed;
  if (pos<0) return -1;
  va_start(args,fmt);
  needed=vsnprintf(NULL,0,fmt,args);
  va_end(args);
  if (needed<0 || !wr_str_guarantee_space(g,buf,len,pos+needed+1)) return -1;
  va_start(args,fmt);
  vsnprintf(*buf+pos,(size_t)(*len-pos),fmt,args);
  va_end(args);
  return pos+needed;
}

/* the TPTP form of a clause in a proof: the negated names of its support
   before its literals; a SAT clause or proof node as its names. Returns the
   new position, or -1. */
int wr_avatar_print_clause(glb *g, gptr clause, gint history, char **buf, int *len, int pos) {
  struct wr_avatar_state *s=g->avatar_state;
  avatar_history *h=history_slot(g,history,0);
  int n=h && h->support ? h->support->count : 0;
  int sat=h && h->kind>=AV_SPLIT;
  if (sat) n=h->count;
  if (!n) return wr_strprint_clause(g,sat ? NULL : clause,buf,len,pos);
  pos=print_text(g,buf,len,pos,"(");
  for(int i=0;i<n && pos>=0;i++) {
    int l=sat ? h->lits[i] : -h->support->lits[i];
    pos=print_text(g,buf,len,pos,"%s%s%s",i ? " | " : "",l<0 ? "~" : "",s->vars[abs(l)-1].name);
  }
  if (pos>=0 && !sat && clause &&
      (!wg_rec_is_rule_clause(g->db,clause) || wg_count_clause_atoms(g->db,clause)>0)) {
    pos=print_text(g,buf,len,pos," | ");
    int start=pos;
    if (pos>=0) pos=wr_strprint_clause(g,clause,buf,len,pos);
    if (pos>start+1 && (*buf)[start]=='(' && (*buf)[pos-1]==')') {
      memmove(*buf+start,*buf+start+1,(size_t)(pos-start-2));
      pos-=2;
      (*buf)[pos]=0;
    }
  }
  return print_text(g,buf,len,pos,")");
}

/* a proof line of an AVATAR or clause_split step: a definition as a fof
   line, the other kinds as cnf lines with their inference name and the
   proof numbers of their parents (from assoc). -1 on a failure. */
int wr_avatar_print_node(glb *g, char **buf, int *len, int pos,
                         gint history, gptr clause, const char *name, void *assoc) {
  void *db=g->db;
  avatar_history *h=history_slot(g,history,0);
  if (!h || !h->kind) return -1;
  if (h->kind==AV_DEFINITION) {
    avatar_component *c=&g->avatar_state->vars[h->component-1];
    pos=print_text(g,buf,len,pos,"\nfof('%s',definition,(%s <=> %s",name,c->name,c->csatom ? "~(" : "");
    if (c->nvars) {
      pos=print_text(g,buf,len,pos,"(! [");
      for(int i=0;i<c->nvars;i++) {
        if (i) pos=print_text(g,buf,len,pos,",");
        if (pos>=0) pos=wg_nice_strprint_var(g,decode_var(c->vars[i]),buf,len,pos);
      }
      pos=print_text(g,buf,len,pos,"] : ");
    }
    if (pos>=0) pos=wr_strprint_clause(g,clause,buf,len,pos);
    if (c->nvars) pos=print_text(g,buf,len,pos,")");
    if (c->csatom) pos=print_text(g,buf,len,pos,")");
    return print_text(g,buf,len,pos,"),introduced(definition,[new_symbols(naming,['%s'])])).",c->name);
  }
  const char *rule=h->kind==AV_PROJECTION ? "avatar_component" :
      h->kind==AV_CSPLIT ? "split_clause" : h->kind==AV_CSDEF ? "split_definition" :
      h->kind==AV_SPLIT ? "avatar_split" : h->kind==AV_WEAKEN ? "weakening" : "resolution";
  gptr record=rotp(g,history);
  int end=wg_get_record_len(db,record);
  pos=print_text(g,buf,len,pos,"\ncnf('%s',plain,",name);
  if (pos>=0) pos=wr_avatar_print_clause(g,clause,history,buf,len,pos);
  pos=print_text(g,buf,len,pos,",inference(%s,[status(thm)],[",rule);
  for(int i=HISTORY_PARENT1_POS;i<end;i++) {
    gint parent=wr_get_history_record_field(g,record,i);
    void *entry=wg_get_assoc(db,(void *)parent,assoc);
    if (!entry) return -1;
    pos=print_text(g,buf,len,pos,"%s'%d'",i==HISTORY_PARENT1_POS ? "" : ",",
                   (int)(gint)wg_nth(db,entry,2));
  }
  return print_text(g,buf,len,pos,"])).");
}
