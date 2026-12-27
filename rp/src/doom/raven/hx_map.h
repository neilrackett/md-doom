/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_map.h
 * Description: The map lumps of a level pack, as tools/ravenpack.py writes
 *              them and the engine reads them in place from flash. Little-
 *              endian, and packed as laid out here. r_local.h turns them
 *              into the sector_t, line_t and so on that the game uses.
 *
 * The lumps follow the map's own (MAP01, E1M1), by these numbers:
 */
#ifndef HX_MAP_H
#define HX_MAP_H

#include <assert.h>
#include <stdint.h>

enum {
  HXL_LABEL,
  HXL_VERTEXES,  /* hxvertex_t[]; the polyobjs' last */
  HXL_SIDEDEFS,  /* side_t[], each different one once */
  HXL_LINEDEFS,  /* line_t[] */
  HXL_LINESPEC,  /* hxlinespec_t[], by line: those with a special or an id */
  HXL_SEGS,      /* seg_t[] */
  HXL_SEGOFFS,   /* int16_t[]: the texture offsets segs have, once each */
  HXL_SSECTORS,  /* uint16_t[]: first seg of each, and one past the last */
  HXL_NODES,     /* node_t[], the root last */
  HXL_BLOCKMAP,  /* hxblockmap_t and what it says */
  HXL_SECTORS,   /* hxsector_t[] */
  HXL_SECLINES,  /* uint16_t[]: every sector's lines */
  HXL_REJECT,    /* uint8_t k, stride, class of each sector, k rows of bits */
  HXL_THINGS,    /* hxthing_t[]: only what this class meets alone */
  HXL_THINGARG,  /* hxthingarg_t[]: entry 0 is all zero */
  HXL_POLYOBJS,  /* hxpoly_t[], then uint16_t[]: every polyobj's segs */
  HXL_BEHAVIOR,  /* the compiled ACS scripts, as Hexen has them */
  HXL_COUNT
};

/* flags: skills 1, 2 and 4, ambush 8, dormant 16, as in Hexen. */
typedef struct {
  int16_t x, y, z;
  uint16_t type;
  uint8_t angle; /* in 45 degrees */
  uint8_t options;
  uint8_t tid;
  uint8_t arg; /* its special and arguments, in THINGARG */
} hxthing_t;
static_assert(sizeof(hxthing_t) == 12, "");

typedef struct {
  uint8_t special, args[5];
} hxthingarg_t;
static_assert(sizeof(hxthingarg_t) == 6, "");

/* What a line_t (r_local.h) has over Hexen's own flags */
#define LF_FLAGS 0x1fff
#define LF_HASSPECIAL 0x2000 /* it has a LINESPEC */
#define LF_TEXMUTABLE 0x4000 /* a switch or a script can change its wall */
#define LF_POLY 0x8000       /* it moves with a polyobj */

typedef struct {
  uint16_t line, flags;
  uint8_t special, args[5], id, pad;
} hxlinespec_t;
static_assert(sizeof(hxlinespec_t) == 12, "");

typedef struct {
  int16_t x, y;
} hxvertex_t;
static_assert(sizeof(hxvertex_t) == 4, "");

typedef struct {
  int16_t floorheight, ceilingheight;
  uint8_t floorpic, ceilingpic, lightlevel, special, tag, seqtype;
  uint16_t firstline; /* in SECLINES */
  uint8_t linecount, pad;
  uint8_t blockbox[4]; /* top, bottom, left, right, as m_bbox.h has it */
  int16_t soundx, soundy;
} hxsector_t;
static_assert(sizeof(hxsector_t) == 22, "");

/* Each row has the number of its first used cell and a bit per block for
 * which are used; the cells are 0x8000|line for a block with one line, or
 * where its list starts, in bytes from the end of the cells. A list is a
 * count, then for each line how many it is past the one before, less one
 * (the first is past -1): in one byte, or as 0x80|high, low. */
typedef struct {
  int16_t orgx, orgy;
  uint16_t width, height;
  uint16_t cells; /* offset of the cells */
  uint16_t ncells;
} hxblockmap_t;
static_assert(sizeof(hxblockmap_t) == 12, "");

typedef struct {
  int16_t anchorx, anchory, spotx, spoty;
  uint8_t tag, mirror, seqtype, crush;
  uint16_t numsegs, firstseg;
} hxpoly_t;
static_assert(sizeof(hxpoly_t) == 16, "");

/* PACKINFO: what the map's entry in MAPINFO says, and more. */
typedef struct {
  char magic[4]; /* "HXP1" */
  uint8_t map, playerclass, next, cluster;
  uint8_t flags; /* HXP_* */
  uint8_t cdtrack;
  uint8_t sky1, sky2;           /* textures */
  int16_t sky1speed, sky2speed; /* fixed point, 8 fraction bits */
  /* Textures and flats from these up are not animated. */
  uint8_t firststilltexture, firststillflat;
  uint8_t numanims, numswitches;
  uint8_t polyverts, polyobjs;
  uint8_t texchanges; /* how many wall textures can change at once */
  uint8_t warptrans;
  char name[24], song[12];
} hxpackinfo_t;
static_assert(sizeof(hxpackinfo_t) == 60, "");

#define HXP_LIGHTNING 1
#define HXP_DOUBLESKY 2
#define HXP_FADETABLE 4

/* ANIMS: for each animated texture or flat an hxanim_t and then its frames. */
typedef struct {
  uint8_t flat, count;
} hxanim_t;

typedef struct {
  uint8_t pic, tics, randmax; /* randmax: if not 0, tics is the least */
} hxframe_t;
static_assert(sizeof(hxanim_t) == 2 && sizeof(hxframe_t) == 3, "");

/* SWITCHES */
typedef struct {
  uint8_t texture[2], sound;
} hxswitch_t;
static_assert(sizeof(hxswitch_t) == 3, "");

/* TERRAIN: a FLOOR_* for each flat, in bytes. */

/* SNDDIR: SOUNDS.DAT's directory, its head and a hxsound_t per sound. */
typedef struct {
  char magic[4]; /* "HXS1" */
  uint16_t rate, count;
  uint32_t crc;
} hxsndhead_t;

typedef struct {
  uint16_t sector, bytes; /* 0 bytes: no such sound */
} hxsound_t;
static_assert(sizeof(hxsndhead_t) == 12 && sizeof(hxsound_t) == 4, "");

/* ACSNAMES: what each string of the scripts names, or 0. */
typedef struct {
  uint8_t texture, flat, sound;
} hxacsname_t;
static_assert(sizeof(hxacsname_t) == 3, "");

#endif
