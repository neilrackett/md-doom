/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Chocolate Doom's hexen/p_setup.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * GPL-2.0-or-later.
 *
 * File: p_setup.cpp
 * Description: Starts a level. Its map stays in the pack, in flash; what
 *              can change about it is allocated here, and the functions
 *              that read and write a line's changeable parts are here too.
 */
#include "game.h"
#include "i_system.h"
#include "m_bbox.h"
#include "p_local.h"
#include "s_sound.h"

hx_level_t hx_level;

int numsectors, numlines, numsubsectors, numnodes;
sector_t *sectors;
line_t *lines;
side_t *sides;
seg_t *segs;
subsector_t *subsectors;
node_t *nodes;
validcount_t validcount;

const hxthing_t *playerstarts[MAX_PLAYER_STARTS];
#if HEXEN
const hxthing_t *deathmatchstarts[MAXDEATHMATCHSTARTS];
int numdeathmatchstarts;
#endif

void validcount_t::operator++() {
  memset(hx_level.checkedlines.bits, 0, bitset::bytes(numlines));
  memset(hx_level.checkedsectors.bits, 0, bitset::bytes(numsectors));
}

sector_t *hx_subsector_sector(const subsector_t *ss) { return ss->sector; }

/* ---- what can change about a line ---- */

int hx_linespec(const line_t *line) {
  if (!(line->raw[4] & LF_HASSPECIAL)) return -1;
  const int num = line - lines;
  int lo = 0, hi = hx_level.numlinespec;
  while (hi - lo > 1) {
    const int mid = (lo + hi) / 2;
    if (hx_level.linespec[mid].line <= num) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return lo;
}

int hx_line_special(const line_t *line) {
  const int spec = hx_linespec(line);
  return spec < 0 ? 0 : hx_level.linespecials[spec];
}

const byte *hx_line_args(const line_t *line) {
  static const byte none[5] = {0};
  const int spec = hx_linespec(line);
  if (spec < 0) return none;
  for (int i = 0; i < hx_level.numnewargs; i++) {
    if (hx_level.newargs[i].spec == spec) return hx_level.newargs[i].args;
  }
  return hx_level.linespec[spec].args;
}

void hx_set_line_special(const line_t *line, int special) {
  const int spec = hx_linespec(line);
  if (spec >= 0) hx_level.linespecials[spec] = (uint8_t)special;
}

void hx_set_line_args(const line_t *line, int a1, int a2, int a3, int a4, int a5) {
  const int spec = hx_linespec(line);
  if (spec < 0) return;
  int i = 0;
  while (i < hx_level.numnewargs && hx_level.newargs[i].spec != spec) i++;
  if (i == hx_level.numnewargs) {
    if (i % 8 == 0) {
      lineargs_t *more = (lineargs_t *)Z_Malloc((i + 8) * (int)sizeof(lineargs_t), PU_LEVEL, 0);
      if (i) {
        memcpy(more, hx_level.newargs, i * sizeof(lineargs_t));
        Z_Free(hx_level.newargs);
      }
      hx_level.newargs = more;
    }
    hx_level.numnewargs++;
  }
  hx_level.newargs[i] = {(uint16_t)spec, {(uint8_t)a1, (uint8_t)a2, (uint8_t)a3, (uint8_t)a4, (uint8_t)a5}};
}

sptr<mobj_t> *blocklinks;

fixed_t line_t_bbox::operator[](int i) const {
  const vertex_t a = hx_vertex(self()->raw[0]), b = hx_vertex(self()->raw[1]);
  switch (i) {
    case BOXTOP: return MAX(a.y, b.y);
    case BOXBOTTOM: return MIN(a.y, b.y);
    case BOXLEFT: return MIN(a.x, b.x);
    default: return MAX(a.x, b.x);
  }
}

bool hx_line_outside(const line_t *line, const fixed_t *box) {
  const vertex_t a = hx_vertex(line->raw[0]), b = hx_vertex(line->raw[1]);
  return box[BOXRIGHT] <= MIN(a.x, b.x) || box[BOXLEFT] >= MAX(a.x, b.x) || box[BOXTOP] <= MIN(a.y, b.y) ||
         box[BOXBOTTOM] >= MAX(a.y, b.y);
}

static const linechange_t *find_change(const line_t *line, int what) {
  const int num = line - lines;
  for (int i = 0; i < hx_level.numchanges; i++) {
    if (hx_level.changes[i].line == num && hx_level.changes[i].what == what) return &hx_level.changes[i];
  }
  return NULL;
}

static void change(const line_t *line, int what, int value) {
  linechange_t *c = (linechange_t *)find_change(line, what);
  if (!c) {
    assert(hx_level.numchanges < hx_level.maxchanges);
    if (hx_level.numchanges == hx_level.maxchanges) return;
    c = &hx_level.changes[hx_level.numchanges++];
    c->line = (uint16_t)(line - lines);
    c->what = (uint8_t)what;
  }
  c->value = (uint8_t)value;
}

int hx_line_flags(const line_t *line) {
  int flags = line->raw[4] & LF_FLAGS;
  if (!HERETIC && (line->raw[4] & LF_HASSPECIAL) && hx_level.numchanges) {
    const linechange_t *c = find_change(line, CHG_BLOCKING);
    if (c) flags = (flags & ~ML_BLOCKING) | c->value;
  }
  if (hx_level.mapped.get((unsigned)(line - lines))) flags |= ML_MAPPED;
  return flags;
}

void hx_set_line_blocking(const line_t *line, bool blocking) {
  change(line, CHG_BLOCKING, blocking ? ML_BLOCKING : 0);
}

int hx_line_texture(const line_t *line, int side, int where) {
  const int s = line->sidenum[side];
  if (s < 0) return 0;
  if ((line->raw[4] & LF_TEXMUTABLE) && hx_level.numchanges) {
    const linechange_t *c = find_change(line, where + 4 * side);
    if (c) return c->value;
  }
  return sides[s].tex[where];
}

void hx_set_line_texture(const line_t *line, int side, int where, int texture) {
  assert(line->raw[4] & LF_TEXMUTABLE);
  if (line->sidenum[side] >= 0) change(line, where + 4 * side, texture);
}

/* ---- starting a level ---- */

/* A lump of the map's in place, and how many records it has. */
template <typename T>
static int lump(const T **where, int num) {
  *where = (const T *)W_CacheLumpNum((lumpindex_t)num, PU_STATIC);
  return W_LumpLength((lumpindex_t)num) / (int)sizeof(T);
}
template <typename T>
static int lump(T **where, int num) {
  return lump((const T **)where, num);
}

static void *level_alloc(size_t size) {
  void *p = Z_Malloc((int)size, PU_LEVEL, 0);
  memset(p, 0, size);
  return p;
}

static void P_LoadMap(int label) {
  hx_level_t *const l = &hx_level;

  memset((void *)l, 0, sizeof(*l));
  lump(&l->info, W_GetNumForName("PACKINFO"));
  if (memcmp(l->info->magic, "HXP1", 4) != 0) I_Error("Level pack made for another version");
  l->numvertexes = lump(&l->vertexes, label + HXL_VERTEXES);
  lump(&sides, label + HXL_SIDEDEFS);
  numlines = lump(&lines, label + HXL_LINEDEFS);
  l->numlinespec = lump(&l->linespec, label + HXL_LINESPEC);
  lump(&segs, label + HXL_SEGS);
  lump(&l->segoffs, label + HXL_SEGOFFS);
  numsubsectors = lump(&subsectors, label + HXL_SSECTORS) - 1;
  numnodes = lump(&nodes, label + HXL_NODES);
  lump(&l->blockmap, label + HXL_BLOCKMAP);
  numsectors = lump(&l->sectors, label + HXL_SECTORS);
  lump(&l->seclines, label + HXL_SECLINES);
  if (lump(&l->reject, label + HXL_REJECT) == 0) l->reject = NULL;
  l->numthings = lump(&l->things, label + HXL_THINGS);
  lump(&l->thingargs, label + HXL_THINGARG);
  lump(&l->polys, label + HXL_POLYOBJS);
#if HEXEN
  po_NumPolyobjs = l->info->polyobjs;
#endif
  l->polysegs = (const uint16_t *)(l->polys + l->info->polyobjs);
  l->firstpolyvert = l->numvertexes - l->info->polyverts;

  l->checkedlines.bits = (uint32_t *)level_alloc(bitset::bytes(numlines));
  l->mapped.bits = (uint32_t *)level_alloc(bitset::bytes(numlines));
  l->checkedsectors.bits = (uint32_t *)level_alloc(bitset::bytes(numsectors));
  blocklinks = (sptr<mobj_t> *)level_alloc(bmapwidth * bmapheight * sizeof(*blocklinks));

  int ids = 0;
  l->linespecials = (uint8_t *)level_alloc(l->numlinespec);
  for (int i = 0; i < l->numlinespec; i++) {
    l->linespecials[i] = l->linespec[i].special;
    ids += l->linespec[i].id != 0;
  }
  l->maxchanges = (uint8_t)MIN(255, l->info->texchanges + ids);
  if (l->maxchanges) l->changes = (linechange_t *)level_alloc(l->maxchanges * sizeof(linechange_t));
  if (l->info->polyverts) l->polyverts = (vertex_t *)level_alloc(l->info->polyverts * sizeof(vertex_t));

  sectors = (sector_t *)level_alloc(numsectors * sizeof(sector_t));
  for (int i = 0; i < numsectors; i++) {
    const hxsector_t *const from = &l->sectors[i];
    sector_t *const to = &sectors[i];
    to->floorheight = from->floorheight * FRACUNIT;
    to->ceilingheight = from->ceilingheight * FRACUNIT;
    to->floorpic = from->floorpic;
    to->ceilingpic = from->ceilingpic;
    to->lightlevel = from->lightlevel;
    to->special = from->special;
    to->seqType = from->seqtype;
  }
}

static void P_LoadThings(void) {
  memset(playerstarts, 0, sizeof(playerstarts));
#if STRIFE
  memset(riftSpots, 0, sizeof(riftSpots));
  for (int i = 0; i < hx_level.numthings; i++) P_SpawnMapThing(&hx_level.things[i]);
#elif HERETIC
  P_InitAmbientSound();
  P_InitMonsters();
  P_OpenWeapons();
  for (int i = 0; i < hx_level.numthings; i++) P_SpawnMapThing(&hx_level.things[i]);
  P_CloseWeapons();
#else
  numdeathmatchstarts = 0;
  for (int i = 0; i < hx_level.numthings; i++) P_SpawnMapThing(&hx_level.things[i]);
  P_CreateTIDList();
  P_InitCreatureCorpseQueue(false); /* false = do NOT scan for corpses */
#endif
}

void P_SetupLevel(int episode, int map, int playermask, skill_t skill) {
  char lumpname[9];
  (void)episode;
  (void)playermask;
  (void)skill;

#if !STRIFE
  players[0].killcount = players[0].secretcount = players[0].itemcount = 0;
#endif
  players[0].viewz = 1; /* will be set by player think */

  P_InitThinkers();
  leveltime = 0;

#if HERETIC
  totalkills = totalitems = totalsecret = 0;
  snprintf(lumpname, sizeof(lumpname), "E%dM%d", episode, map);
#else
  snprintf(lumpname, sizeof(lumpname), "MAP%02d", map);
#endif
  const int label = W_GetNumForName(lumpname);
  P_LoadMap(label);
  R_InitData(); /* another map, another pack */
  R_InitSky(map);
  P_InitSwitchList();
  P_InitTerrainTypes();
#if !STRIFE
  P_InitLava();

  bodyqueslot = 0;
#endif
  P_LoadThings();
#if HEXEN
  PO_Init(); /* Initialize the polyobjs */
  P_LoadACScripts(label + HXL_BEHAVIOR);
#endif

  P_SpawnSpecials();
#if HEXEN
  P_InitLightning();
#else
  P_InitPicAnims();
#endif
#if STRIFE
  P_DialogLoad();
#endif
  /* Probably fog ... don't use fullbright sprites */
  LevelUseFullBright = !(hx_level.info->flags & HXP_FADETABLE);

  S_StopAllSound();
#if HEXEN
  SN_StopAllSequences();
#endif
  S_StartSong(hx_level.info->map, true);
}

/* ---- MAPINFO, as far as the pack has it ---- */

char *P_GetMapSongLump(int map) { return hx_level.info->song[0] ? (char *)hx_level.info->song : NULL; }

#if HEXEN

/* Every map's cluster, or 0 if there is no such map. */
int P_GetMapCluster(int map) {
  const uint8_t *clusters;
  lump(&clusters, W_GetNumForName("CLUSTERS"));
  return map > 0 && map < 100 ? clusters[map] : 0;
}

/* The others are only asked of the map that is being played. */
int P_GetMapSky1Texture(int map) { return hx_level.info->sky1; }
int P_GetMapSky2Texture(int map) { return hx_level.info->sky2; }
char *P_GetMapName(int map) { return (char *)hx_level.info->name; }
fixed_t P_GetMapSky1ScrollDelta(int map) { return hx_level.info->sky1speed << 8; }
boolean P_GetMapLightning(int map) { return (hx_level.info->flags & HXP_LIGHTNING) != 0; }
int P_TranslateMap(int map) { return map; }
#endif
