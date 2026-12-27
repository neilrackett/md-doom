/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Chocolate Doom's hexen/r_segs.c and rp2040-doom's r_segs.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * Copyright(C) 2021-2022 Graham Sanderson
 * GPL-2.0-or-later.
 *
 * File: r_segs.cpp
 * Description: Turns the visible part of a wall into columns, and marks the
 *              floor, ceiling and sky above and below it.
 */
#include "game.h"
#include "r_local.h"
#include "p_local.h"
#include "i_system.h"
#include "picodoom.h"

#define HEIGHTBITS 12
#define HEIGHTUNIT (1 << HEIGHTBITS)
#define TO_HEIGHT(x) ((x) >> (FRACBITS - HEIGHTBITS))
#define CLIP(x) ((floor_ceiling_clip_t)((x) + FLOOR_CEILING_CLIP_OFFSET))
#define UNCLIP(x) ((x)-FLOOR_CEILING_CLIP_OFFSET)

/* Regular wall: what of it is textured, and where. */
static bool segtextured, markfloor, markceiling;
static framedrawable_t *toptexture, *bottomtexture, *midtexture, *maskedtexture;
static uint8_t topmask, bottommask, midmask, maskedmask; /* their widths, less one */

angle_t rw_normalangle; /* angle to line origin */
int rw_angle1;
fixed_t rw_distance;
static int rw_x, rw_stopx;
static angle_t rw_centerangle;
static fixed_t rw_offset, rw_scale, rw_scalestep;
static fixed_t rw_midtexturemid, rw_toptexturemid, rw_bottomtexturemid, rw_maskedtexturemid;
static fixed_t pixhigh, pixlow, pixhighstep, pixlowstep;
static fixed_t topfrac, topstep, bottomfrac, bottomstep;
static const int8_t *walllights;

/* A texture for add_column, or its patch if that is all it is, and the mask
 * for its columns; NULL for no texture. */
static framedrawable_t *find_texture(int tex, uint8_t *mask) {
  if (!tex) return NULL;
  *mask = (uint8_t)(whd_textures[tex].width - 1);
  return lookup_masked_texture(tex);
}

/* Add the column dc_* describe, straight from its patch if one is all the
 * texture has there. */
static void add_column(pd_column_type type) {
  if (dc_source.real_id >= 0) {
    const whdtexture_t *const tex = &whd_textures[dc_source.real_id];
    const uint8_t *const patch_table = &((const uint8_t *)whd_textures)[tex->metdata_offset];
    const uint8_t *metadata = patch_table + tex->patch_count * 2;

    for (int xx = 0;;) {
      const int run = 1 + (metadata[0] & 0x7f);
      if (xx + run > dc_source.col) break;
      xx += run;
      metadata += metadata[0] & 0x80 ? 3 : 1;
    }
    if (metadata[0] & 0x80) {
      const int pn = metadata[1];
      if (pn == 0xff) return; /* nothing there */
      framedrawable_t *const fd =
          lookup_patch((patch_table[pn * 2] | patch_table[pn * 2 + 1] << 8) - firstspritelump);
      if (!fd) return;
      dc_source = make_drawcolumn(fd, (uint8_t)(dc_source.col - metadata[2]));
    }
  }
  pd_add_column(type);
}

/* Sky is always drawn full bright, and is not affected by the inverse
 * mapping of invulnerability: pd_render.cpp knows its patch. */
static void add_sky(framedrawable_t *sky, uint8_t mask, int x, int top, int bottom) {
  if (!sky) return;
  dc_colormap_index = 0;
  dc_texturemid = SKYTEXTUREMID;
  dc_x = x;
  dc_yl = top;
  dc_yh = bottom;
  const int column = (int)((viewangle + x_to_viewangle(x)) >> ANGLETOSKYSHIFT) + (Sky1ColumnOffset >> 16);
  dc_source = make_drawcolumn(sky, column & mask);
  add_column(PDCOL_SKY);
}

/* Draws zero, one, or two textures (and possibly a masked texture) for
 * walls. Can draw or mark the starting pixel of floor and ceiling
 * textures. */
static void R_RenderSegLoop(void) {
  const bool skyceiling = frontsector->ceilingpic == skyflatnum;
  const bool skyfloor = frontsector->floorpic == skyflatnum;
  uint8_t skymask = 0;
  framedrawable_t *const sky =
      skyceiling || skyfloor ? find_texture(texture_translation(Sky1Texture), &skymask) : NULL;

  for (; rw_x < rw_stopx; rw_x++) {
    const int above = UNCLIP(ceilingclip[rw_x]); /* the last row covered from the top */
    const int below = UNCLIP(floorclip[rw_x]);   /* and the first from the bottom */
    int texturecolumn = 0;

    pd_scale = rw_scale;

    /* mark floor / ceiling areas. The view can look up and down, so a
     * wall may be all off the screen, which the clips have no room for */
    int yl = (topfrac + HEIGHTUNIT - 1) >> HEIGHTBITS;
    if (yl < above + 1) yl = above + 1; /* no space above wall? */
    if (yl > viewheight) yl = viewheight;

    if (markceiling) {
      const int top = above + 1;
      int bottom = yl - 1;

      if (bottom >= below) bottom = below - 1;
      if (top <= bottom) {
        if (skyceiling)
          add_sky(sky, skymask, rw_x, top, bottom);
        else
          pd_add_plane_column(rw_x, top, bottom, rw_scale, false, (int)(ceilingplane - visplanes));
      }
    }

    int yh = bottomfrac >> HEIGHTBITS;
    if (yh >= below) yh = below - 1;
    if (yh < -1) yh = -1;

    if (markfloor) {
      int top = yh + 1;
      const int bottom = below - 1;

      if (top <= above) top = above + 1;
      if (top <= bottom) {
        if (skyfloor)
          add_sky(sky, skymask, rw_x, top, bottom);
        else
          pd_add_plane_column(rw_x, top, bottom, rw_scale, true, (int)(floorplane - visplanes));
      }
    }

    /* texturecolumn and lighting are independent of wall tiers */
    if (segtextured) {
      const angle_t angle = (rw_centerangle + x_to_viewangle(rw_x)) >> ANGLETOFINESHIFT;
      texturecolumn = (rw_offset - FixedMul(finetangent(angle & (FINEANGLES / 2 - 1)), rw_distance)) >> FRACBITS;

      unsigned index = (unsigned)rw_scale >> LIGHTSCALESHIFT;
      if (index >= MAXLIGHTSCALE) index = MAXLIGHTSCALE - 1;
      dc_colormap_index = walllights[index];
      dc_x = rw_x;
    }

    /* draw the wall tiers */
    if (midtexture) { /* single sided line */
      dc_yl = yl;
      dc_yh = yh;
      dc_texturemid = rw_midtexturemid;
      dc_source = make_drawcolumn(midtexture, texturecolumn & midmask);
      if (yl <= yh) add_column(PDCOL_MID);
      ceilingclip[rw_x] = CLIP(viewheight);
      floorclip[rw_x] = CLIP(-1);
    } else { /* two sided line */
      if (toptexture) {
        int mid = pixhigh >> HEIGHTBITS;
        pixhigh += pixhighstep;

        if (mid >= below) mid = below - 1;
        if (mid >= yl) {
          dc_yl = yl;
          dc_yh = mid;
          dc_texturemid = rw_toptexturemid;
          dc_source = make_drawcolumn(toptexture, texturecolumn & topmask);
          add_column(PDCOL_TOP);
          ceilingclip[rw_x] = CLIP(mid);
        } else {
          ceilingclip[rw_x] = CLIP(yl - 1);
        }
      } else if (markceiling) {
        ceilingclip[rw_x] = CLIP(yl - 1);
      }

      if (bottomtexture) {
        int mid = (pixlow + HEIGHTUNIT - 1) >> HEIGHTBITS;
        pixlow += pixlowstep;

        /* no space above wall? */
        if (mid <= UNCLIP(ceilingclip[rw_x])) mid = UNCLIP(ceilingclip[rw_x]) + 1;
        if (mid <= yh) {
          dc_yl = mid;
          dc_yh = yh;
          dc_texturemid = rw_bottomtexturemid;
          dc_source = make_drawcolumn(bottomtexture, texturecolumn & bottommask);
          add_column(PDCOL_BOTTOM);
          floorclip[rw_x] = CLIP(mid);
        } else {
          floorclip[rw_x] = CLIP(yh + 1);
        }
      } else if (markfloor) {
        floorclip[rw_x] = CLIP(yh + 1);
      }

      if (maskedtexture) {
        /* Drawn here, as pd_render sorts out what is in front of it */
        const drawcolumn_t col = make_drawcolumn(maskedtexture, texturecolumn & maskedmask);

        dc_texturemid = rw_maskedtexturemid;
        spryscale = rw_scale;
        sprtopscreen = centeryfrac - FixedMul(dc_texturemid, spryscale);
        if (col.real_id < 0) {
          uint8_t posts[MAX_POSTS * 3];
          dc_source = col;
          if (const int count = R_MaskedPosts(col, viewheight - 1, posts)) pd_add_masked_columns(posts, count);
        } else {
          const int64_t bottomscreen = sprtopscreen + (int64_t)spryscale * whd_textures[col.real_id].height;
          int top = (sprtopscreen + FRACUNIT - 1) >> FRACBITS;
          int bottom = (int)((bottomscreen - 1) >> FRACBITS);

          if (top < 0) top = 0;
          if (bottom >= viewheight) bottom = viewheight - 1;
          if (top <= bottom) {
            dc_yl = top;
            dc_yh = bottom;
            dc_source = col;
            add_column(PDCOL_MID);
          }
        }
      }
    }

    rw_scale += rw_scalestep;
    topfrac += topstep;
    bottomfrac += bottomstep;
  }
}

/* A wall segment will be drawn between start and stop pixels (inclusive). */
void R_StoreWallRange(int start, int stop) {
  assert(start < SCREENWIDTH && start <= stop);

  const line_t *const linedef = curline->linedef;
  const int side = curline->side;
  const side_t *const sidedef = &sides[linedef->raw[2 + side]];
  const int flags = linedef->flags;
  const fixed_t floorz = frontsector->floorheight, ceilingz = frontsector->ceilingheight;

  /* mark the segment as visible for auto map */
  hx_level.mapped.set((unsigned)(linedef - lines));

  /* calculate rw_distance for scale calculation; the seg does not have
   * its angle, as that would be 2 bytes of flash each */
  const vertex_t v1 = hx_vertex((unsigned)(int)curline->rawv1);
  const vertex_t v2 = hx_vertex((unsigned)(int)curline->rawv2);
  rw_normalangle = R_PointToAngleDX(v2.x - v1.x, v2.y - v1.y) + ANG90;
  angle_t offsetangle = (angle_t)abs((int)(rw_normalangle - (angle_t)rw_angle1));
  if (offsetangle > ANG90) offsetangle = ANG90;

  const fixed_t hyp = R_PointToDist(v1.x, v1.y);
  rw_distance = FixedMul(hyp, finesine[(ANG90 - offsetangle) >> ANGLETOFINESHIFT]);

  rw_x = start;
  rw_stopx = stop + 1;

  /* calculate scale at both ends and step */
  rw_scale = R_ScaleFromGlobalAngle(viewangle + x_to_viewangle(start));
  rw_scalestep = 0;
  if (stop > start)
    rw_scalestep = (R_ScaleFromGlobalAngle(viewangle + x_to_viewangle(stop)) - rw_scale) / (stop - start);

  /* calculate texture boundaries and decide if floor / ceiling marks are
   * needed */
  fixed_t worldtop = ceilingz - viewz, worldbottom = floorz - viewz, worldhigh = 0, worldlow = 0;
  fixed_t scrollx = 0, scrolly = 0;
  if (!side) P_ScrolledBy(linedef, &scrollx, &scrolly);
  const fixed_t rowoffset = sidedef->yoffset * FRACUNIT + scrolly;

  midtexture = toptexture = bottomtexture = maskedtexture = NULL;

  if (!backsector) { /* single sided line */
    const int tex = texture_translation(hx_line_texture(linedef, side, CST_MID));
    midtexture = find_texture(tex, &midmask);
    /* a single sided line is terminal, so it must mark ends */
    markfloor = markceiling = true;
    rw_midtexturemid = flags & ML_DONTPEGBOTTOM ? worldbottom + texture_height(tex) : worldtop;
    rw_midtexturemid += rowoffset;
  } else { /* two sided line */
    worldhigh = backsector->ceilingheight - viewz;
    worldlow = backsector->floorheight - viewz;

    /* hack to allow height changes in outdoor areas */
    if (frontsector->ceilingpic == skyflatnum && backsector->ceilingpic == skyflatnum) worldtop = worldhigh;

    const bool lit = backsector->lightlevel != frontsector->lightlevel;
    markfloor = worldlow != worldbottom || backsector->floorpic != frontsector->floorpic || lit ||
                backsector->special != frontsector->special;
    markceiling = worldhigh != worldtop || backsector->ceilingpic != frontsector->ceilingpic || lit;

    if (backsector->ceilingheight <= floorz || backsector->floorheight >= ceilingz)
      markceiling = markfloor = true; /* closed door */

    if (worldhigh < worldtop) { /* top texture */
      const int tex = texture_translation(hx_line_texture(linedef, side, CST_TOP));
      toptexture = find_texture(tex, &topmask);
      rw_toptexturemid = (flags & ML_DONTPEGTOP ? worldtop : worldhigh + texture_height(tex)) + rowoffset;
    }
    if (worldlow > worldbottom) { /* bottom texture */
      bottomtexture = find_texture(texture_translation(hx_line_texture(linedef, side, CST_BOTTOM)), &bottommask);
      rw_bottomtexturemid = (flags & ML_DONTPEGBOTTOM ? worldtop : worldlow) + rowoffset;
    }
    if (const int mid = hx_line_texture(linedef, side, CST_MID)) { /* masked midtexture */
      const int tex = texture_translation(mid);
      maskedtexture = find_texture(tex, &maskedmask);
      if (flags & ML_DONTPEGBOTTOM)
        rw_maskedtexturemid = MAX(worldbottom, worldlow) + texture_height(tex);
      else
        rw_maskedtexturemid = MIN((fixed_t)(ceilingz - viewz), worldhigh);
      rw_maskedtexturemid += rowoffset;
    }
  }

  /* calculate rw_offset (only needed for textured lines) */
  segtextured = midtexture || toptexture || bottomtexture || maskedtexture;
  if (segtextured) {
    offsetangle = rw_normalangle - (angle_t)rw_angle1;
    if (offsetangle > ANG180) offsetangle = -offsetangle;
    if (offsetangle > ANG90) offsetangle = ANG90;

    rw_offset = FixedMul(hyp, finesine[offsetangle >> ANGLETOFINESHIFT]);
    if (rw_normalangle - (angle_t)rw_angle1 < ANG180) rw_offset = -rw_offset;
    rw_offset += sidedef->xoffset * FRACUNIT + curline->offset + scrollx;
    rw_centerangle = ANG90 + viewangle - rw_normalangle;

    /* use different light tables for horizontal / vertical / diagonal,
     * which Hexen does not */
    if (!fixedcolormap) {
      int lightnum = (frontsector->lightlevel >> LIGHTSEGSHIFT) + extralight;

      if (HERETIC && v1.y == v2.y)
        lightnum--;
      else if (HERETIC && v1.x == v2.x)
        lightnum++;
      if (lightnum < 0) lightnum = 0;
      if (lightnum >= LIGHTLEVELS) lightnum = LIGHTLEVELS - 1;
      walllights = scalelight[lightnum];
    } else {
      walllights = scalelightfixed;
    }
  }

  /* if a floor / ceiling plane is on the wrong side of the view plane, it
   * is definitely invisible and doesn't need to be marked. */
  if (!floorplane) markfloor = false;
  if (!ceilingplane) markceiling = false;

  /* calculate incremental stepping values for texture edges */
  const fixed_t center = TO_HEIGHT(centeryfrac);

  worldtop = TO_HEIGHT(worldtop);
  worldbottom = TO_HEIGHT(worldbottom);
  topstep = -FixedMul(rw_scalestep, worldtop);
  topfrac = center - FixedMul(worldtop, rw_scale);
  bottomstep = -FixedMul(rw_scalestep, worldbottom);
  bottomfrac = center - FixedMul(worldbottom, rw_scale);

  if (backsector) {
    worldhigh = TO_HEIGHT(worldhigh);
    worldlow = TO_HEIGHT(worldlow);
    pixhigh = center - FixedMul(worldhigh, rw_scale);
    pixhighstep = -FixedMul(rw_scalestep, worldhigh);
    pixlow = center - FixedMul(worldlow, rw_scale);
    pixlowstep = -FixedMul(rw_scalestep, worldlow);
  }

  R_RenderSegLoop();
}
