/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Chocolate Doom's hexen/r_main.c, r_plane.c and r_data.c, and
 * rp2040-doom's r_main.c, r_plane.c and r_data_whd.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * Copyright(C) 2021-2022 Graham Sanderson
 * GPL-2.0-or-later.
 *
 * File: r_main.cpp
 * Description: The pack's art tables, the point of view, the light tables,
 *              the planes and the sky; and the front end's one entry,
 *              R_RenderPlayerView().
 */
#include "game.h"
#include "m_random.h"
#include "p_local.h"
#include "r_local.h"
#include "picodoom.h"
#include "i_system.h"
#include "w_wad.h"
#include "z_zone.h"
#include "aconfig.h"

/* ---- the pack's art ---- */

lumpindex_t firstflat, firstspritelump;
int numtextures;
const whdtexture_t *whd_textures;
const uint16_t *whd_vpatch_numbers;
const int32_t *whd_sprite_meta;
const uint16_t *whd_sprite_frame_meta;
const lighttable_t *colormaps;
uint8_t *hx_texturetranslation, *hx_flattranslation;

framedrawable_t framedrawables[MAX_FRAME_DRAWABLES];
uint8_t num_framedrawables;

void R_InitPack(void) {
  const uint8_t *const data = (const uint8_t *)W_CacheLumpName("TEXTURE1", PU_STATIC);

  numtextures = data[0] | data[1] << 8;
  whd_textures = (const whdtexture_t *)(data + 2);
  firstflat = W_GetNumForName("F_START") + 1;
  firstspritelump = W_GetNumForName("S_START") + 1;
  whd_sprite_meta = (const int32_t *)W_CacheLumpNum(firstspritelump - 1, PU_STATIC);
  whd_sprite_frame_meta = (const uint16_t *)W_CacheLumpName("S_END", PU_STATIC);
  whd_vpatch_numbers = (const uint16_t *)W_CacheLumpName("P_START", PU_STATIC);
  if (W_LumpLength(W_GetNumForName("P_START")) != NUM_VPATCHES * 2)
    I_Error("This pack was made by another version of " GAME_NAME "'s tools");
  colormaps = (const lighttable_t *)W_CacheLumpName("COLORMAP", PU_STATIC);
}

static uint8_t *itself(int count) {
  uint8_t *const t = (uint8_t *)Z_Malloc(count, PU_LEVEL, NULL);
  for (int i = 0; i < count; i++) t[i] = (uint8_t)i;
  return t;
}

/* For a level whose PACKINFO is in place */
void R_InitData(void) {
  R_InitPack();
  hx_texturetranslation = itself(hx_level.info->firststilltexture);
  hx_flattranslation = itself(hx_level.info->firststillflat);
}

void reset_framedrawables(void) { num_framedrawables = 0; }

static framedrawable_t *lookup(int real_id) {
  for (int i = 0; i < num_framedrawables; i++)
    if (framedrawables[i].real_id == real_id) return &framedrawables[i];
  if (num_framedrawables == MAX_FRAME_DRAWABLES) return NULL;
  framedrawable_t *const fd = &framedrawables[num_framedrawables++];
  fd->real_id = (int16_t)real_id;
  return fd;
}

framedrawable_t *lookup_patch(int patchnum) { return lookup(-(patchnum + firstspritelump)); }

framedrawable_t *lookup_masked_texture(int texturenum) {
  const whdtexture_t *const tex = &whd_textures[texturenum];
  return lookup(tex->patch_count ? texturenum : -tex->patch0);
}

/* ---- the sky ---- */

int Sky1Texture;
fixed_t Sky1ColumnOffset;
#if HEXEN
extern fixed_t Sky1ScrollDelta;
#endif

void R_InitSky(int map) {
  Sky1Texture = hx_level.info->sky1;
#if HEXEN
  Sky1ScrollDelta = P_GetMapSky1ScrollDelta(map);
#endif
  Sky1ColumnOffset = 0;
}

/* Whether the patch in this lump is the sky as it is now: it is drawn the
 * size it is and without regard to the light. */
bool R_IsSkyPatch(int lump) {
  if (gamestate != GS_LEVEL) return false;
  const whdtexture_t *const tex = &whd_textures[texture_translation(Sky1Texture)];
  if (!tex->patch_count) return lump == tex->patch0;
  const uint8_t *const patches = &((const uint8_t *)whd_textures)[tex->metdata_offset];
  return lump == (patches[0] | patches[1] << 8);
}

/* ---- the view ---- */

int8_t fixedcolormap;
int centery;
fixed_t centerxfrac, centeryfrac, projection;
fixed_t viewx, viewy, viewz, viewcos, viewsin;
angle_t viewangle, clipangle;
player_t *viewplayer;
int extralight;
boolean LevelUseFullBright;

int viewheight;
int viewx1, viewx2; /* the columns being drawn, from the first to before the last */
int screenblocks = 10;
boolean setsizeneeded;

int8_t scalelight[LIGHTLEVELS][MAXLIGHTSCALE];
int8_t scalelightfixed[MAXLIGHTSCALE];

/* The columns being added */
int dc_x, dc_yl, dc_yh;
fixed_t dc_iscale, dc_texturemid;
drawcolumn_t dc_source;
isb_int8_t dc_colormap_index;

#define DISTMAP 2

/* 10 has the status bar below the view, 11 is all of the screen: narrower
 * views would need other tables. */
void R_SetViewSize(int blocks, int detail) {
  (void)detail;
  setsizeneeded = true;
  screenblocks = blocks >= 11 ? 11 : 10;
}

static void set_centery(int y) {
  centery = y;
  centeryfrac = y << FRACBITS;
  for (int i = 0; i < viewheight; i++)
    yslope[i] = FixedDiv(SCREENWIDTH / 2 * FRACUNIT, abs(((i - y) << FRACBITS) + FRACUNIT / 2));
}

void R_ExecuteSetViewSize(void) {
  setsizeneeded = false;

  viewheight = screenblocks == 11 ? SCREENHEIGHT : SCREENHEIGHT - SBARHEIGHT;
  centerxfrac = SCREENWIDTH / 2 * FRACUNIT;
  projection = centerxfrac;
  clipangle = x_to_viewangle(0);
  set_centery(viewheight / 2);

  /* Calculate the light levels to use for each level / scale combination. */
  for (int i = 0; i < LIGHTLEVELS; i++) {
    const int startmap = ((LIGHTLEVELS - 1 - i) * 2) * NUMCOLORMAPS / LIGHTLEVELS;
    for (int j = 0; j < MAXLIGHTSCALE; j++) {
      int level = startmap - j / DISTMAP;
      if (level < 0) level = 0;
      if (level >= NUMCOLORMAPS) level = NUMCOLORMAPS - 1;
      scalelight[i][j] = (int8_t)level;
    }
  }
}

void R_Init(void) {
  R_SetViewSize(screenblocks, 0);
  R_ExecuteSetViewSize();
}

/* Which side of a node's partition line a point is on: 0 front, 1 back. */
int R_PointOnSide(fixed_t x, fixed_t y, const node_t *node) {
  const fixed_t nx = node->x * FRACUNIT, ny = node->y * FRACUNIT;

  if (!node->dx) return x <= nx ? node->dy > 0 : node->dy < 0;
  if (!node->dy) return y <= ny ? node->dx < 0 : node->dx > 0;

  const fixed_t dx = x - nx, dy = y - ny;
  const int32_t ndx = node->dx * FRACUNIT, ndy = node->dy * FRACUNIT;

  /* Try to quickly decide by looking at sign bits. */
  if ((ndy ^ ndx ^ dx ^ dy) < 0) return (ndy ^ dx) < 0; /* left is negative */
  return FixedMul(dy, node->dx) >= FixedMul(node->dy, dx);
}

static int SlopeDiv(unsigned num, unsigned den) {
  if (den < 512) return SLOPERANGE;
  const unsigned ans = (num << 3) / (den >> 8);
  return ans <= SLOPERANGE ? (int)ans : SLOPERANGE;
}

/* To get a global angle from cartesian coordinates, the coordinates are
 * flipped until they are in the first octant of the coordinate system,
 * then the y (<=x) is scaled and divided by x to get a tangent (slope)
 * value which is looked up in the tantoangle[] table. */
angle_t R_PointToAngleDX(fixed_t x, fixed_t y) {
  if (!x && !y) return 0;

  if (x >= 0) {
    if (y >= 0) {
      if (x > y) return tantoangle[SlopeDiv(y, x)];    /* octant 0 */
      return ANG90 - 1 - tantoangle[SlopeDiv(x, y)];   /* octant 1 */
    }
    y = -y;
    if (x > y) return -tantoangle[SlopeDiv(y, x)];     /* octant 8 */
    return ANG270 + tantoangle[SlopeDiv(x, y)];        /* octant 7 */
  }
  x = -x;
  if (y >= 0) {
    if (x > y) return ANG180 - 1 - tantoangle[SlopeDiv(y, x)]; /* octant 3 */
    return ANG90 + tantoangle[SlopeDiv(x, y)];                 /* octant 2 */
  }
  y = -y;
  if (x > y) return ANG180 + tantoangle[SlopeDiv(y, x)]; /* octant 4 */
  return ANG270 - 1 - tantoangle[SlopeDiv(x, y)];        /* octant 5 */
}

/* Unlike vanilla's this leaves viewx and viewy alone, which nothing uses
 * between one frame and the next. */
angle_t R_PointToAngle2(fixed_t x1, fixed_t y1, fixed_t x2, fixed_t y2) {
  return R_PointToAngleDX(x2 - x1, y2 - y1);
}

fixed_t R_PointToDist(fixed_t x, fixed_t y) {
  fixed_t dx = abs(x - viewx), dy = abs(y - viewy);

  if (dy > dx) {
    const fixed_t temp = dx;
    dx = dy;
    dy = temp;
  }
  if (!dx) return 0;
  const angle_t angle = (tantoangle[FixedDiv(dy, dx) >> DBITS] + ANG90) >> ANGLETOFINESHIFT;
  return FixedDiv(dx, finesine[angle]); /* use as cosine */
}

/* The texture mapping scale for the current line (horizontal span) at the
 * given angle; rw_distance must be calculated first. */
fixed_t R_ScaleFromGlobalAngle(angle_t visangle) {
  /* both sines are always positive */
  const int sinea = finesine[(ANG90 + (visangle - viewangle)) >> ANGLETOFINESHIFT];
  const int sineb = finesine[(ANG90 + (visangle - rw_normalangle)) >> ANGLETOFINESHIFT];
  const fixed_t num = FixedMul(projection, sineb);
  const int den = FixedMul(rw_distance, sinea);

  if (den <= num >> FRACBITS) return 64 * FRACUNIT;
  const fixed_t scale = FixedDiv(num, den);
  return scale > 64 * FRACUNIT ? 64 * FRACUNIT : scale < 256 ? 256 : scale;
}

subsector_t *R_PointInSubsector(fixed_t x, fixed_t y) {
  if (!numnodes) return subsectors; /* single subsector is a special case */

  int num = numnodes - 1;
  while (!(num & NF_SUBSECTOR)) num = hx_node_child(num, R_PointOnSide(x, y, &nodes[num]));
  return &subsectors[num & ~NF_SUBSECTOR];
}

/* ---- planes ---- */

floor_ceiling_clip_t floorclip[SCREENWIDTH], ceilingclip[SCREENWIDTH];
fixed_t yslope[MAIN_VIEWHEIGHT];
fixed_t basexscale, baseyscale;
visplane_t visplanes[MAXVISPLANES], *lastvisplane, *floorplane, *ceilingplane;

void R_ClearPlanes(void) {
  for (int i = 0; i < SCREENWIDTH; i++) {
    floorclip[i] = (floor_ceiling_clip_t)(viewheight + FLOOR_CEILING_CLIP_OFFSET);
    ceilingclip[i] = FLOOR_CEILING_CLIP_OFFSET - 1;
  }
  lastvisplane = visplanes;

  /* left to right mapping: scale will be unit scale at SCREENWIDTH/2
   * distance */
  const angle_t angle = (viewangle - ANG90) >> ANGLETOFINESHIFT;
  basexscale = FixedDiv(finecosine[angle], centerxfrac);
  baseyscale = -FixedDiv(finesine[angle], centerxfrac);
}

visplane_t *R_FindPlane(fixed_t height, int picnum, int lightlevel, int special) {
  if (picnum == skyflatnum) height = lightlevel = 0; /* all skys map together */
#if HEXEN
  if (special < 201 || special > 224) special = 0;   /* nor do flats scroll otherwise */
#elif HERETIC
  if (special != 4 && (special < 20 || special > 24)) special = 0;
#else
  special = 0;
#endif

  visplane_t *check = visplanes;
  for (; check < lastvisplane; check++) {
    if (check->height == height && check->picnum == picnum && check->lightlevel == lightlevel &&
        check->special == special)
      return check;
  }
  /* The last one again is wrong for that floor, but better than stopping */
  if (check == &visplanes[MAXVISPLANES]) return check - 1;
  lastvisplane++;
  check->height = height;
  check->picnum = (flatnum_t)picnum;
  check->lightlevel = (int16_t)lightlevel;
  check->special = (uint8_t)special;
  return check;
}

/* ---- a frame ---- */

static void R_SetupFrame(player_t *player) {
  viewplayer = player;
  viewangle = player->mo->angle + viewangleoffset;
  viewx = player->mo->x;
  viewy = player->mo->y;
  viewz = player->viewz;
  extralight = player->extralight;

#if HEXEN
  if (const int intensity = paused ? 0 : localQuakeHappening[displayplayer]) {
    viewx += ((M_Random() % (intensity << 2)) - (intensity << 1)) << FRACBITS;
    viewy += ((M_Random() % (intensity << 2)) - (intensity << 1)) << FRACBITS;
  }
#elif STRIFE
#define lookdir pitch
#else
  if (player->chickenTics && player->chickenPeck) { /* Set chicken attack view position */
    viewx += player->chickenPeck * finecosine[viewangle >> ANGLETOFINESHIFT];
    viewy += player->chickenPeck * finesine[viewangle >> ANGLETOFINESHIFT];
  }
#endif

  const int center = viewheight / 2 + player->lookdir * screenblocks / 10;
  if (centery != center) set_centery(center);

  viewsin = finesine[viewangle >> ANGLETOFINESHIFT];
  viewcos = finecosine[viewangle >> ANGLETOFINESHIFT];

  fixedcolormap = (int8_t)player->fixedcolormap;
  if (fixedcolormap) memset(scalelightfixed, fixedcolormap, sizeof(scalelightfixed));
}

static void R_RenderStrip(int x1, int x2) {
  viewx1 = x1;
  viewx2 = x2;
  validcount++;
  R_ClearClipSegs();
  R_ClearPlanes();
  NetUpdate(); /* check for new console commands */

  /* First, as pd_render drops what they hide */
  R_DrawPlayerSprites();

  /* The head node is the last node output. */
  static const int16_t everywhere[4] = {32767, -32768, -32768, 32767}; /* BOXTOP.. */
  R_RenderBSPNode(numnodes - 1, everywhere);
  NetUpdate();
}

void R_RenderPlayerView(player_t *player) {
  R_SetupFrame(player);
  pd_draw_strips(R_RenderStrip);
}
