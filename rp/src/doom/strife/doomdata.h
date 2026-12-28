//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//  all external data is defined here
//  most of the data is loaded into different structures at run time
//  some internal structures shared by many modules are here
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

#ifndef __DOOMDATA__
#define __DOOMDATA__

// MD/Strife: only the flags. The lumps are as raven/hx_map.h has them.

//
// LineDef attributes.
//

// Solid, is an obstacle.
#define ML_BLOCKING             1

// Blocks monsters only.
#define ML_BLOCKMONSTERS        2

// Backside will not be present at all
//  if not two sided.
#define ML_TWOSIDED             4

// If a texture is pegged, the texture will have
// the end exposed to air held constant at the
// top or bottom of the texture (stairs or pulled
// down things) and will move with a height change
// of one of the neighbor sectors.
// Unpegged textures allways have the first row of
// the texture at the top pixel of the line for both
// top and bottom textures (use next to windows).

// upper texture unpegged
#define ML_DONTPEGTOP           8

// lower texture unpegged
#define ML_DONTPEGBOTTOM        16

// In AutoMap: don't map as two sided: IT'S A SECRET!
#define ML_SECRET               32

// Sound rendering: don't let sound cross two of these.
#define ML_SOUNDBLOCK           64

// Don't draw on the automap at all.
#define ML_DONTDRAW             128

// Set if already seen, thus drawn in automap.
#define ML_MAPPED               256

// villsa [STRIFE] jump over rails?
#define ML_JUMPOVER             512

// villsa [STRIFE] block flying things
#define ML_BLOCKFLOATERS        1024

// villsa [STRIFE] TODO - 25% or 75% transcluency?
#define ML_TRANSPARENT1         2048

// villsa [STRIFE] TODO - 25% or 75% transcluency?
#define ML_TRANSPARENT2         4096

// Indicate a leaf.
#define NF_SUBSECTOR    0x8000

// MD/Strife: a thing's options, as the pack has them (tools/strifepack.py)
#define MTF_EASY        1
#define MTF_NORMAL      2
#define MTF_HARD        4
#define MTF_AMBUSH      8       // Deaf monsters/do not react to sound.
#define MTF_STAND       16      // villsa [STRIFE] standing monsters
#define MTF_FRIEND      32      // villsa [STRIFE] friendly to players
#define MTF_TRANSLUCENT 64      // villsa [STRIFE] thing is translucent
#define MTF_MVIS        128     // villsa [STRIFE] and more so

#endif
