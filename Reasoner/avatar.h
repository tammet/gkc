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
int wr_avatar_pending(glb *g);
int wr_avatar_conflict(glb *g, gint history);
/* 0 continue search, 1 proved, -1 slice exhausted or inconsistent state. */
int wr_avatar_update(glb *g);
int wr_avatar_print_node(glb *g, char **buf, int *len, int pos,
                         gint history, gptr clause, const char *name, void *assoc);
int wr_avatar_print_clause(glb *g, gptr clause, gint history,
                           char **buf, int *len, int pos);

#endif
