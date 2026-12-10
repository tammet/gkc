#ifndef GKC_AVATAR_H
#define GKC_AVATAR_H

#include "glb.h"

#if defined(__GNUC__) || defined(__clang__)
#define WR_AVATAR(g) __builtin_expect((g)->avatar != 0, 0)
#else
#define WR_AVATAR(g) ((g)->avatar != 0)
#endif

int wr_avatar_init(glb *g);
void wr_avatar_free(glb *g);
void wr_avatar_stats(glb *g);
void wr_avatar_context(glb *g, gptr first, gptr second);
void wr_avatar_history(glb *g, gptr history);
int wr_avatar_copy_history(glb *g, gint from, gint to);
int wr_avatar_reducer(glb *g, gptr clause);
int wr_avatar_subsumes(glb *g, gptr first, gptr second);
int wr_avatar_dead(glb *g, gptr clause);
int wr_avatar_pick(glb *g, gptr clause);
void wr_avatar_active(glb *g, gptr clause);
int wr_avatar_split(glb *g, gptr clause);
int wr_avatar_split_kept(glb *g, gptr clause);
void wr_avatar_context_n(glb *g, gptr const *parents, int n);
void wr_avatar_join(glb *g, gptr clause);
void wr_avatar_cut(glb *g, int on);
gptr wr_avatar_cut_used(glb *g, gptr clause);
int wr_avatar_rewriter(glb *g, gptr clause);
int wr_avatar_conflicted(glb *g);

/* a lookup of a unit that cuts a literal: with avatar_cond_reduce the found
   unit may lie outside the support; its support then joins the context */
#define WR_AVATAR_CUT(g,call) (WR_AVATAR(g) ? (wr_avatar_cut((g),1),wr_avatar_cut_used((g),(gptr)(call))) : (call))
int wr_avatar_pending(glb *g);
int wr_avatar_conflict(glb *g, gint history);
/* 0 continue search, 1 proved, -1 slice exhausted or inconsistent state. */
int wr_avatar_update(glb *g);
/* clause_split (no SAT solver; the state of the key avatar holds the names) */
int wr_csplit_init(glb *g);
int wr_csplit_name(glb *g, gint atom);
int wr_csplit_store(glb *g, gptr clause);
void wr_csplit_select(glb *g, gptr cl);
void wr_csplit_stats(glb *g);
int wr_avatar_print_node(glb *g, char **buf, int *len, int pos,
                         gint history, gptr clause, const char *name, void *assoc);
int wr_avatar_print_clause(glb *g, gptr clause, gint history,
                           char **buf, int *len, int pos);

#endif
