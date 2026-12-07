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

/** @file rewrite.h
 *  Term rewriting (demodulation) header.
 *
 */

#ifndef DEFINED_REWRITE_H
#define DEFINED_REWRITE_H

#include "glb.h"

/* the index of the demodulators: 64-bit builds only; a 32-bit build and a
   build with -DGKC_NO_DEMOD_INDEX walk the lists */
#if defined(USE_TERM_INDEX) && !defined(GKC_NO_DEMOD_INDEX)
#define USE_DEMOD_INDEX
#endif
#ifdef USE_DEMOD_INDEX
void wr_dmi_insert(glb* g, gint term, gint node);
int wr_dmu_insert(glb* g, gint term, gint node);
int wr_dmi_best(glb* g, gint x, gint* node, gint* rhs);
int wr_match_is_renaming(glb* g);
int wr_demod_derived(glb* g, gptr rptr, int rpos);
int wr_demod_repair(glb* g, gptr rptr, int* rpos);
gint wr_demod_norm(glb* g, gint t, int eqatom);
void wr_demod_add_rewriters(glb* g, int cuts);
#endif
void wr_dmi_free(glb* g);
gint wr_rewrite_term(glb* g, gint x); 
gint wr_rewrite_constant(glb* g, gint x);
gint wr_test_buffer_lower(glb* g, gptr buf);
void wr_rewrite_watch_begin(glb* g, gptr buf);
void wr_rewrite_watch_end(glb* g, gptr buf);
gint wr_gj_side_norm(glb* g, gint u, gint v, gint orig);
void wr_gj_watch_begin(glb* g, gptr buf, gint steps);

/* the limits of a rewriting (demod_derived per literal, and the rewriting of
   the picked clause in wr_simplify_cl). The ordering orients every
   demodulator, so a rewriting ends, but a chain can be long: under KBO every
   step is a decrease, and a literal of tens of thousands of symbols can still
   take 10000 steps; under LPO a step can also make the term larger (a rule
   f(X) -> g(X,X) doubles it). At a limit the term is kept as far as it was
   rewritten, which is sound; at the LPO word cap the picked clause is kept
   as it was (simp.c). */
#define WR_DEMOD_RW_LIMIT 10000        /* rewrites per literal, every ordering */
#define WR_DEMOD_WORDS_LPO 2500000     /* LPO: words of the build buffer per literal (20 MB) */
#define WR_DEMOD_MAX_DEPTH 512         /* nesting of the normalisation of right sides (rewrite.c) */

/* the time limits of a timed run are tested during rewriting by work: inside
   one rewriting after every WR_TIME_STEP_REWRITES rewrites or
   WR_TIME_STEP_WORDS words of its buffer, and over many rewritings after
   WR_TIME_STEP_WORK units of work (words of the buffer, 64 per rewrite, and
   the symbols copied for the lookups in the tree of demodulators) */
#define WR_TIME_STEP_REWRITES 4096
#define WR_TIME_STEP_WORDS 1000000
#define WR_TIME_STEP_WORK 4000000

#endif
