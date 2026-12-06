/*

Copyright (C) Tanel Tammet 2004-2026

Contact: tanel.tammet@gmail.com

This file is part of GKC.

GKC is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

GKC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with GKC.  If not, see <http://www.gnu.org/licenses/>.

*/

 /** @file backdemod.h
 *  Backward demodulation (the strategy key back_demod).
 */

#ifndef DEFINED_BACKDEMOD_H
#define DEFINED_BACKDEMOD_H

#include "glb.h"

void wr_bdi_insert(glb* g, gptr cl);
void wr_bdi_free(glb* g);
int wr_back_demod_given(glb* g, gptr given_cl, gptr given_cl_as_active);

#endif
