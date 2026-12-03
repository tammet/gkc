/*
*
* Copyright (c) Tanel Tammet 2004-2026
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

 /** @file conjweight.h
 *  The key conj_sym_weight (a lower weight for the symbols of the query) and the
 *  schedule key conj_sym_weight_alt (conj_sym_weight in the odd iterations of the
 *  automatic schedule).
 */

#ifndef DEFINED_CONJWEIGHT_H
#define DEFINED_CONJWEIGHT_H

#include "glb.h"
#include "../cjson/cjson.h"

/* the key conj_sym_weight_alt of -addkeys, read before the schedule is made */
extern int wr_conj_sym_weight_alt;

int wr_conj_sym_ready(glb* g, void* db);
void wr_conj_sym_prepare_weights(glb* g);
int wr_conj_sym_weight(glb* g, gint x);
long wr_conj_sym_count(void);
long wr_conj_sym_inputsyms(void);
int wr_conj_sym_alt_tag(cJSON* guide, char* guidebuf, int w, int printlevel);

#endif
