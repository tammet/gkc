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

 /** @file propagate.h
 *  Propagating units and setting up required datastructures.
 *
 */
 


#ifndef DEFINED_PROPAGATE_H
#define DEFINED_PROPAGATE_H

#include "glb.h" 

void wr_propagate_unit(glb* g, gptr cl, gint clmeta, gint hash, gptr cl_as_active);
void wr_up_free(glb* g);
int wr_up_unusable(glb* g, gptr cl);
int wr_up_mark(glb* g, gptr cl);
void wr_up_register(glb* g, gptr cl);
void wr_up_unit(glb* g, gptr cl);
void wr_up_run(glb* g);
void wr_up_set_repl(glb* g, gptr longer, gptr shorter);
gptr wr_up_get_repl(glb* g, gptr longer);

/* back_demod: the set of the removed active clauses. WR_BD_DEAD costs one
   test when no clause is removed (always with back_demod 0). */
#define WR_BD_DEAD(g,cl) ((g)->bd_n && wr_bd_dead((g),(cl)))
/* how the processing of the rewritten form of a removed clause ended: set
   at the exits of wr_process_paramodulate_result and the functions it calls,
   only while a back_demod call is open (bd_open). Kept, redundant and proof
   keep the removal; the others are limits and undo it. */
#define WR_BD_R_NONE 0
#define WR_BD_R_KEPT 1
#define WR_BD_R_REDUNDANT 2 // a tautology, a true literal, subsumed
#define WR_BD_R_PROOF 3
#define WR_BD_R_WEIGHT 4
#define WR_BD_R_LIMIT 5     // size, depth or length
#define WR_BD_R_QUEUE 6     // queue space, queue_weight_limit, queue_weight_bound
#define WR_BD_R_SELECTION 7
#define WR_BD_R_TIME 8
#define WR_BD_R_BUFFER 9    // a full buffer or a failed allocation
#define WR_BD_REASON(g,r) do { if ((g)->bd_open) (g)->bd_reason=(r); } while(0)
int wr_bd_dead(glb* g, gptr cl);
int wr_bd_mark(glb* g, gptr cl);
void wr_bd_unmark(glb* g, gptr cl);
void wr_bd_free(glb* g);
void wr_bd_activate(glb* g, gptr cl);
void wr_bd_retire(glb* g, gptr picked, gptr active);
int wr_bd_queue_push(glb* g, gptr cl);
gptr wr_bd_queue_pop(glb* g);
void wr_resolve_propagated_clause(glb* g, gint atom, gptr cl, gptr cutcl, int negflag, gptr cl_as_active);  
void wr_process_propagated_result
      (glb* g, gint xatom, gptr xcl, gint yatom, gptr ycl, gptr xcl_as_active, int cutpos2);        

int wr_store_atom_occurrences(glb* g, gptr cl);  

#endif
