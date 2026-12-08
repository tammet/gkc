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

 /** @file resolve.h
 *  Procedures for the first part of new clause derivation (binary, factor, para, ...),
 *  with the result clause created by procedures in derive.c
 *
 */

#ifndef DEFINED_RESOLVE_H
#define DEFINED_RESOLVE_H

#include "types.h"
#include "glb.h"

#define ATOM_PREFHASH_MAXLEN 3

void wr_urr_index_clause(glb* g, gptr cl);
#define WR_URR_MAX_LITS 256
#define WR_URR_DEFAULT_LITS 16
int wr_urr_enabled(glb* g);
void wr_urr_generate(glb* g, gptr cl);
void wr_resolve_binary_all_active(glb* g, gptr cl, gptr cl_as_active, cvec resolvability);
void wr_paramodulate_from_all_active(glb* g, gptr cl, gptr cl_as_active, cvec resolvability);
void wr_factor(glb* g, gptr cl, gptr cl_as_active);

void wr_paramodulate_into_all_active(glb* g, gptr cl, gptr cl_as_active, cvec resolvability);
int wr_paramodulate_into_subterms_all_active(glb* g, gptr cl, gptr cl_as_active, gint atom, gint term, 
      int depth, int litnr, int* termpath, int nonanslen);

void wr_resolve_equality_reflexive(glb* g, gptr cl, gptr cl_as_active);

int wr_get_cl_history_tag(glb* g, gptr cl);

#endif
