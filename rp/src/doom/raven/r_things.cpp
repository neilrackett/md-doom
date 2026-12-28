/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Chocolate Doom's hexen/r_things.c and rp2040-doom's r_things.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * Copyright(C) 2021-2022 Graham Sanderson
 * GPL-2.0-or-later.
 *
 * File: r_things.cpp
 * Description: Things and the player's weapon, turned into columns. The packs
 *              have one picture of each frame, seen from the front.
 */
#include "game.h"
#include "r_local.h"
#include "p_local.h"
#include "i_system.h"
#include "w_wad.h"
#include "picodoom.h"
extern "C" {
#include "tiny_huff.h"
}

fixed_t spryscale, sprtopscreen;

static const int8_t *spritelights;

/* How far down the weapons are on the full screen, where there is no
 * status bar for them to stand on. */
#if HEXEN
static const int8_t PSpriteSY[NUMCLASSES][NUMWEAPONS] = {
    {0, -12, -10, 10}, /* Fighter */
    {-8, 10, 10, 0},   /* Cleric */
    {9, 20, 20, 20},   /* Mage */
    {10, 10, 10, 10},  /* Pig */
};
#elif HERETIC
static const int8_t PSpriteSY[NUMWEAPONS] = {0, 5, 15, 15, 15, 15, 15, 15, 15};
#endif

/* How deep it stands in a liquid floor, and whether to draw every other
 * pixel of it. */
#if HEXEN
static inline fixed_t floor_clip(const mobj_t *thing) { return thing->floorclip; }
#define MF_SEETHROUGH (MF_SHADOW | MF_ALTSHADOW)
#elif STRIFE
static inline fixed_t floor_clip(const mobj_t *thing) { return thing->flags & MF_FEETCLIPPED ? FOOTCLIPSIZE : 0; }
#define MF_SEETHROUGH (MF_SHADOW | MF_MVIS)
#else
static inline fixed_t floor_clip(const mobj_t *thing) {
  return (thing->flags2 & MF2_FEETARECLIPPED) && thing->z <= thing->subsector->sector->floorheight ? FOOTCLIPSIZE : 0;
}
#define MF_SEETHROUGH MF_SHADOW
#endif

static fixed_t picture_height(int s) {
  const patch_t *const patch = (const patch_t *)W_CacheLumpNum(firstspritelump + s, PU_CACHE);
  return patch_height(patch) * FRACUNIT;
}

/* A column of a patch for pd_add_masked_columns, at spryscale from
 * sprtopscreen down; nothing below the row `lowest`. Each post is its first
 * row, its last and the transparent rows above it. Says how many there are. */
int R_MaskedPosts(drawcolumn_t column, int lowest, uint8_t posts[MAX_POSTS * 3]) {
  const patch_t *const patch = (const patch_t *)W_CacheLumpNum(-(int)column.real_id, PU_CACHE);
  int count = 0;
  const int height = patch_height(patch);

  assert(column.real_id < 0 && column.col < patch_width(patch));
  if (lowest >= viewheight) lowest = viewheight - 1;

  /* The posts there are, from the top */
  const auto add = [&](int top, int size, int gaps) {
    const fixed_t topscreen = sprtopscreen + spryscale * top;
    const fixed_t bottomscreen = topscreen + spryscale * size;
    int yl = (topscreen + FRACUNIT - 1) >> FRACBITS;
    int yh = (bottomscreen - 1) >> FRACBITS;

    if (yl < 0) yl = 0;
    if (count && yl <= posts[count * 3 - 2]) yl = posts[count * 3 - 2] + 1;
    if (yh > lowest) yh = lowest;
    if (yl > yh || count == MAX_POSTS) return;
    posts[count * 3] = (uint8_t)yl;
    posts[count * 3 + 1] = (uint8_t)yh;
    posts[count * 3 + 2] = (uint8_t)gaps;
    count++;
  };

  if (patch_fully_opaque(patch)) {
    add(0, height, 0);
  } else {
    th_backwards_bit_input rbi;
    unsigned data_index = 3 + patch_has_extra(patch);
    data_index += ((const uint8_t *)patch)[data_index * 2]; /* skip over decoder metadata */
    const uint16_t *const col_offsets = &((const uint16_t *)patch)[data_index];

    /* The posts are at the end of the column's data, so work backwards from
     * the next one that is stored */
    const uint16_t same = col_offsets[column.col];
    unsigned next = (same >> 8 == 0xff ? (same & 0xff) : column.col) + 1u;
    while (col_offsets[next] >> 8 == 0xff) next++;
    const uint16_t end = col_offsets[next];

    data_index = (data_index + patch_width(patch)) * 2 + 2;
    if (patch_byte_addressed(patch))
      th_backwards_bit_input_init(&rbi, (const uint8_t *)patch + data_index + end);
    else
      th_backwards_bit_input_init_bit_offset(&rbi, (const uint8_t *)patch + data_index, end);

    for (int prev = 0, gaps = 0;;) {
      const int top = prev + (int)th_read_backwards_bits(&rbi, bitcount8(height - prev));
      if (top >= height) break;
      gaps += top - prev;
      const int size = (int)th_read_backwards_bits(&rbi, bitcount8(height - top));
      if (!size) break;
      add(top, size, gaps);
      prev = top + size;
    }
  }
  return count;
}

/* What there is to see of it, column by column; pd_render sorts out what is
 * in front. */
static void R_DrawVisSprite(const vissprite_t *vis, int flag) {
  framedrawable_t *const fd = lookup_patch(vis->patch);
  if (!fd) return;

  fixed_t frac = vis->startfrac;
  const int last = (sprite_width(vis->patch) >> FRACBITS) - 1;

  dc_colormap_index = vis->colormap;
  dc_texturemid = vis->texturemid;
  spryscale = vis->scale;
  sprtopscreen = centeryfrac - FixedMul(dc_texturemid, spryscale);
  pd_scale = spryscale;
  if (vis->stipple) flag |= PD_FLAG_STIPPLE;

  uint8_t posts[MAX_POSTS * 3];
  int count = 0;
  pd_flag |= flag;
  for (dc_x = vis->x1; dc_x <= vis->x2; dc_x++, frac += vis->xiscale) {
    const int col = MIN(frac >> FRACBITS, last);
    /* From close by, the same one a few times over */
    if (dc_x == vis->x1 || col != dc_source.col) {
      dc_source = make_drawcolumn(fd, col);
      count = R_MaskedPosts(dc_source, vis->lowest, posts);
    }
    if (count) pd_add_masked_columns(posts, count);
  }
  pd_flag &= ~flag;
}

/* The light in a sector, for what stands in it */
static const int8_t *sector_lights(const sector_t *sec) {
  const int light = (sec->lightlevel >> LIGHTSEGSHIFT) + extralight;
  return scalelight[light < 0 ? 0 : light >= LIGHTLEVELS ? LIGHTLEVELS - 1 : light];
}

/* Generates a vissprite for a thing if it might be visible. */
static void R_ProjectSprite(const mobj_t *thing) {
  vissprite_t vis;

#if !STRIFE
  if (thing->flags2 & MF2_DONTDRAW) return;

#endif
  /* transform the origin point */
  const fixed_t tr_x = thing->x - viewx, tr_y = thing->y - viewy;
  const fixed_t tz = FixedMul(tr_x, viewcos) + FixedMul(tr_y, viewsin);
  if (tz < MINZ) return; /* thing is behind view plane */

  fixed_t tx = FixedMul(tr_x, viewsin) - FixedMul(tr_y, viewcos);
  if (abs(tx) > tz << 2) return; /* too far off the side */

  const fixed_t xscale = FixedDiv(projection, tz);

  /* the sprite's picture */
  assert(thing->sprite < NUMSPRITES);
  if ((int)(thing->frame & FF_FRAMEMASK) >= sprite_numframes(thing->sprite)) return;
  const int lump = sprite_frame(thing->sprite, thing->frame & FF_FRAMEMASK);
  if (lump == NOFRAME) return;

  /* calculate edges of the shape */
  tx -= sprite_offset(lump);
  const int x1 = (centerxfrac + FixedMul(tx, xscale)) >> FRACBITS;
  if (x1 >= viewx2) return; /* off the right side */
  tx += sprite_width(lump);
  const int x2 = ((centerxfrac + FixedMul(tx, xscale)) >> FRACBITS) - 1;
  if (x2 < viewx1) return; /* off the left side */

  vis.patch = lump;
  vis.scale = xscale;
  vis.xiscale = FixedDiv(FRACUNIT, xscale);
  vis.x1 = MAX(x1, viewx1);
  vis.x2 = MIN(x2, viewx2 - 1);
  vis.startfrac = vis.xiscale * (vis.x1 - x1);

  /* foot clipping: it stands that far into a liquid floor */
  const fixed_t clip = floor_clip(thing);
  vis.texturemid = thing->z + sprite_topoffset(lump) - viewz - clip;
  vis.lowest = viewheight - 1;
  if (clip) {
    const fixed_t feet = vis.texturemid - picture_height(lump) + clip;
    vis.lowest = (centeryfrac - FixedMul(feet, xscale)) >> FRACBITS;
    if (vis.lowest < 0) return;
  }

  vis.stipple = (thing->flags & MF_SEETHROUGH) != 0;

  /* get light level */
  if (fixedcolormap) {
    vis.colormap = fixedcolormap;
  } else if (LevelUseFullBright && (thing->frame & FF_FULLBRIGHT)) {
    vis.colormap = 0;
  } else { /* diminished light */
    int index = xscale >> LIGHTSCALESHIFT;
    if (index >= MAXLIGHTSCALE) index = MAXLIGHTSCALE - 1;
    vis.colormap = spritelights[index];
  }
  R_DrawVisSprite(&vis, 0);
}

/* During BSP traversal, this adds sprites by sector. */
void R_AddSprites(sector_t *sec) {
  /* A sector might have been split into several subsectors during BSP
   * building, so check whether it is already added. */
  if (sec->validcount == validcount) return;
  sec->validcount = validcount;

  spritelights = sector_lights(sec);
  for (const mobj_t *thing = sec->thinglist; thing; thing = thing->snext) R_ProjectSprite(thing);
}

static void R_DrawPSprite(const pspdef_t *psp) {
  const player_t *const player = viewplayer;
  const state_t *const state = psp->state;
  vissprite_t vis;

  if ((int)(state->frame() & FF_FRAMEMASK) >= sprite_numframes(state->sprite())) return;
  const int lump = sprite_frame(state->sprite(), state->frame() & FF_FRAMEMASK);
  if (lump == NOFRAME) return;

  /* calculate edges of the shape: it is drawn the size it is */
  fixed_t tx = psp->sx - (SCREENWIDTH / 2) * FRACUNIT - sprite_offset(lump);
  const int x1 = (centerxfrac + tx) >> FRACBITS;
  if (x1 >= viewx2) return; /* off the right side */
  tx += sprite_width(lump);
  const int x2 = ((centerxfrac + tx) >> FRACBITS) - 1;
  if (x2 < viewx1) return; /* off the left side */

  vis.patch = lump;
  vis.stipple = false;
  vis.lowest = viewheight - 1;
  vis.texturemid = (SCREENHEIGHT / 2) * FRACUNIT + FRACUNIT / 2 - (psp->sy - sprite_topoffset(lump));
#if HEXEN
  const int8_t *const lower = PSpriteSY[player->pclass];
#elif HERETIC
  const int8_t *const lower = PSpriteSY;
#endif
#if !STRIFE
  if (viewheight == SCREENHEIGHT) vis.texturemid -= lower[player->readyweapon] * FRACUNIT;
#endif
  /* it does not move when the view looks up or down */
  vis.texturemid += (centery - viewheight / 2) * FRACUNIT;
  vis.x1 = MAX(x1, viewx1);
  vis.x2 = MIN(x2, viewx2 - 1);
  vis.scale = vis.xiscale = FRACUNIT;
  vis.startfrac = vis.xiscale * (vis.x1 - x1);

#if HEXEN
  const int invulnerable = player->powers[pw_invulnerability];
  if (invulnerable && player->pclass == PCLASS_CLERIC) {
    vis.colormap = spritelights[MAXLIGHTSCALE - 1];
    if (invulnerable > 4 * 32)
      vis.stipple = (player->mo->flags2 & MF2_DONTDRAW) || (player->mo->flags & MF_SHADOW);
    else
      vis.stipple = (invulnerable & 8) != 0;
  } else
#elif STRIFE
  const int invisible = player->powers[pw_invisibility];
  vis.stipple = invisible > 4 * 32 || (invisible & (8 | 4));
  if ((player->mo->flags & (MF_MVIS | MF_SHADOW)) == MF_MVIS) {
    vis.colormap = INVERSECOLORMAP; /* when MVIS, use invulnerability colormap */
  } else
#else
  const int invisible = player->powers[pw_invisibility];
  if (invisible > 4 * 32 || (invisible & 8)) {
    vis.colormap = spritelights[MAXLIGHTSCALE - 1];
    vis.stipple = true;
  } else
#endif
  if (fixedcolormap) {
    vis.colormap = fixedcolormap;
  } else if (state->frame() & FF_FULLBRIGHT) {
    vis.colormap = 0;
  } else { /* local light */
    vis.colormap = spritelights[MAXLIGHTSCALE - 1];
  }
  R_DrawVisSprite(&vis, PD_FLAG_PSPRITE);
}

void R_DrawPlayerSprites(void) {
  spritelights = sector_lights(viewplayer->mo->subsector->sector);
  for (int i = 0; i < NUMPSPRITES; i++)
    if (viewplayer->psprites[i].state) R_DrawPSprite(&viewplayer->psprites[i]);
}
