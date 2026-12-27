/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Chocolate Doom's hexen/r_bsp.c and rp2040-doom's r_bsp.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * Copyright(C) 2021-2022 Graham Sanderson
 * GPL-2.0-or-later.
 *
 * File: r_bsp.cpp
 * Description: Walks the BSP from front to back, clipping walls to what is
 *              still open.
 */
#include "h2def.h"
#include "r_local.h"
#include "i_system.h"

#if PICO_ON_DEVICE
#include "pico/time.h"
#endif

seg_t *curline;
sector_t *frontsector, *backsector;

typedef struct {
  int16_t first, last;
} cliprange_t;

#define MAXSEGS (SCREENWIDTH / 2 + 1)

/* newend is one past the last valid range */
static cliprange_t *newend;
static cliprange_t solidsegs[MAXSEGS];

void R_ClearClipSegs(void) {
  solidsegs[0].first = -0x7fff;
  solidsegs[0].last = (int16_t)(viewx1 - 1);
  solidsegs[1].first = (int16_t)viewx2;
  solidsegs[1].last = 0x7fff;
  newend = solidsegs + 2;
}

/* Does handle solid walls, e.g. single sided LineDefs (middle texture)
 * that entirely block the view. */
static void R_ClipSolidWallSegment(int first, int last) {
  cliprange_t *next, *start;

  /* Find the first range that touches the range (adjacent pixels are
   * touching). */
  start = solidsegs;
  while (start->last < first - 1) start++;

  if (first < start->first) {
    if (last < start->first - 1) {
      /* Post is entirely visible (above start), so insert a new clippost. */
      R_StoreWallRange(first, last);
      next = newend;
      newend++;
      while (next != start) {
        *next = *(next - 1);
        next--;
      }
      next->first = (int16_t)first;
      next->last = (int16_t)last;
      return;
    }
    /* There is a fragment above *start. */
    R_StoreWallRange(first, start->first - 1);
    start->first = (int16_t)first;
  }

  /* Bottom contained in start? */
  if (last <= start->last) return;

  next = start;
  while (last >= (next + 1)->first - 1) {
    /* There is a fragment between two posts. */
    R_StoreWallRange(next->last + 1, (next + 1)->first - 1);
    next++;
    if (last <= next->last) {
      /* Bottom is contained in next. */
      start->last = next->last;
      goto crunch;
    }
  }

  /* There is a fragment after *next. */
  R_StoreWallRange(next->last + 1, last);
  start->last = (int16_t)last;

  /* Remove start+1 to next from the clip list, because start now covers
   * their area. */
crunch:
  if (next == start) return;
  while (next++ != newend) *++start = *next;
  newend = start + 1;
}

/* Clips the given range of columns, but does not include it in the clip
 * list: windows, e.g. LineDefs with upper and lower textures. */
static void R_ClipPassWallSegment(int first, int last) {
  const cliprange_t *start = solidsegs;

  while (start->last < first - 1) start++;

  if (first < start->first) {
    if (last < start->first - 1) {
      R_StoreWallRange(first, last);
      return;
    }
    R_StoreWallRange(first, start->first - 1);
  }
  if (last <= start->last) return;

  while (last >= (start + 1)->first - 1) {
    R_StoreWallRange(start->last + 1, (start + 1)->first - 1);
    start++;
    if (last <= start->last) return;
  }
  R_StoreWallRange(start->last + 1, last);
}

/* The columns between two angles from the eye, or false if none is in view. */
static bool in_view(angle_t angle1, angle_t angle2, int *x1, int *x2) {
  const angle_t span = angle1 - angle2;

  angle1 -= viewangle;
  angle2 -= viewangle;

  angle_t tspan = angle1 + clipangle;
  if (tspan > 2 * clipangle) {
    if (tspan - 2 * clipangle >= span) return false; /* off the left edge */
    angle1 = clipangle;
  }
  tspan = clipangle - angle2;
  if (tspan > 2 * clipangle) {
    if (tspan - 2 * clipangle >= span) return false; /* off the right edge */
    angle2 = -clipangle;
  }
  *x1 = viewangletox[(angle1 + ANG90) >> ANGLETOFINESHIFT];
  *x2 = viewangletox[(angle2 + ANG90) >> ANGLETOFINESHIFT];
  return *x1 != *x2; /* or it does not cross a pixel */
}

/* Clips the given segment and adds any visible pieces to the line list. */
static void R_AddLine(seg_t *line) {
  int x1, x2;
  const vertex_t v1 = hx_vertex((unsigned)(int)line->rawv1);
  const vertex_t v2 = hx_vertex((unsigned)(int)line->rawv2);
  const angle_t angle1 = R_PointToAngle(v1.x, v1.y);
  const angle_t angle2 = R_PointToAngle(v2.x, v2.y);

  if (angle1 - angle2 >= ANG180) return; /* back side */
  if (!in_view(angle1, angle2, &x1, &x2)) return;

  curline = line;
  rw_angle1 = (int)angle1; /* global angle needed by segcalc */
  backsector = line->backsector;

  /* Single sided line, or a closed door? */
  if (!backsector || backsector->ceilingheight.v <= frontsector->floorheight.v ||
      backsector->floorheight.v >= frontsector->ceilingheight.v) {
    R_ClipSolidWallSegment(x1, x2 - 1);
    return;
  }

  /* Reject empty lines used for triggers and special events: the same on
   * both sides, and no middle texture. */
  if (backsector->ceilingheight.v == frontsector->ceilingheight.v &&
      backsector->floorheight.v == frontsector->floorheight.v &&
      backsector->ceilingpic == frontsector->ceilingpic &&
      backsector->floorpic == frontsector->floorpic &&
      backsector->lightlevel == frontsector->lightlevel &&
      backsector->special == frontsector->special &&
      !hx_line_texture(line->linedef, line->side, CST_MID))
    return;

  R_ClipPassWallSegment(x1, x2 - 1);
}

/* True if some part of the bbox might be visible. */
static bool R_CheckBBox(const int16_t *bspcoord) {
  static const int8_t checkcoord[12][4] = {
      {3, 0, 2, 1}, {3, 0, 2, 0}, {3, 1, 2, 0}, {0},          {2, 0, 2, 1}, {0, 0, 0, 0},
      {3, 1, 3, 0}, {0},          {2, 0, 3, 1}, {2, 1, 3, 1}, {2, 1, 3, 0},
  };
  int boxx, boxy;

  /* Find the corners of the box that define the edges from the current
   * viewpoint. */
  if (viewx <= bspcoord[BOXLEFT] * FRACUNIT)
    boxx = 0;
  else if (viewx < bspcoord[BOXRIGHT] * FRACUNIT)
    boxx = 1;
  else
    boxx = 2;
  if (viewy >= bspcoord[BOXTOP] * FRACUNIT)
    boxy = 0;
  else if (viewy > bspcoord[BOXBOTTOM] * FRACUNIT)
    boxy = 1;
  else
    boxy = 2;

  const int boxpos = (boxy << 2) + boxx;
  if (boxpos == 5) return true;

  const int8_t *const c = checkcoord[boxpos];
  const angle_t angle1 = R_PointToAngle(bspcoord[c[0]] * FRACUNIT, bspcoord[c[1]] * FRACUNIT);
  const angle_t angle2 = R_PointToAngle(bspcoord[c[2]] * FRACUNIT, bspcoord[c[3]] * FRACUNIT);
  if (angle1 - angle2 >= ANG180) return true; /* sitting on a line */

  int x1, x2;
  if (!in_view(angle1, angle2, &x1, &x2)) return false;
  x2--;

  /* Does a clippost contain the new span? */
  const cliprange_t *start = solidsegs;
  while (start->last < x2) start++;
  return !(x1 >= start->first && x2 <= start->last);
}

/* The polyobj that is drawn in a subsector, if there is one: few levels
 * have more than a dozen, so they are looked through. */
static const polyobj_t *poly_in(int num) {
  for (int i = 0; i < po_NumPolyobjs; i++)
    if (polyobjs[i].subsector == num) return &polyobjs[i];
  return NULL;
}

/* Draw one or more line segments: adds the sprites of the sector and the
 * visible pieces of its lines. */
static void R_Subsector(int num) {
  assert(num < numsubsectors);

  const subsector_t *const sub = &subsectors[num];
  frontsector = sub->sector;

  floorplane = frontsector->floorheight < viewz
                   ? R_FindPlane(frontsector->floorheight, frontsector->floorpic,
                                 frontsector->lightlevel, frontsector->special)
                   : NULL;
  ceilingplane =
      frontsector->ceilingheight > viewz || frontsector->ceilingpic == skyflatnum
          ? R_FindPlane(frontsector->ceilingheight, frontsector->ceilingpic, frontsector->lightlevel, 0)
          : NULL;

  R_AddSprites(frontsector);

  /* Render the polyobj in the subsector first */
  if (const polyobj_t *const po = poly_in(num)) {
    for (int i = 0; i < po->numsegs(); i++) R_AddLine(po->seg(i));
  }
  for (int i = sub->firstline; i < sub[1].firstline; i++) R_AddLine(&segs[i]);

  if (newend > &solidsegs[MAXSEGS - 2]) I_Error("R_Subsector: solidsegs overflow");
}

/* The box of a node's child: in 16ths of the node's own. */
static void child_box(const node_t *bsp, int side, const int16_t *bbox, int16_t *sub) {
  const unsigned lw = bsp->lw[side], th = bsp->th[side];

  sub[BOXLEFT] = (int16_t)(bbox[BOXLEFT] + (((lw & 0xf0u) * (unsigned)(bbox[BOXRIGHT] - bbox[BOXLEFT])) >> 8u));
  sub[BOXRIGHT] =
      (int16_t)(sub[BOXLEFT] + ((((lw & 0xfu) + 1) * (unsigned)(bbox[BOXRIGHT] - sub[BOXLEFT])) >> 4u));
  sub[BOXBOTTOM] = (int16_t)(bbox[BOXBOTTOM] + (((th & 0xf0u) * (unsigned)(bbox[BOXTOP] - bbox[BOXBOTTOM])) >> 8u));
  sub[BOXTOP] =
      (int16_t)(sub[BOXBOTTOM] + ((((th & 0xfu) + 1) * (unsigned)(bbox[BOXTOP] - sub[BOXBOTTOM])) >> 4u));
}

/* Renders all subsectors below a given node, traversing subtree
 * recursively. */
void R_RenderBSPNode(int bspnum, const int16_t *bbox) {
  if (bspnum & NF_SUBSECTOR) {
    R_Subsector(bspnum == -1 ? 0 : bspnum & ~NF_SUBSECTOR);
    return;
  }

#if PICO_ON_DEVICE
  static uint32_t t0;
  const uint32_t t = time_us_32();
  if (t - t0 > 3000) {
    I_UpdateSound();
    t0 = t;
  }
#endif

  const node_t *const bsp = &nodes[bspnum];
  const int side = R_PointOnSide(viewx, viewy, bsp);
  int16_t subbox[4];

  /* Recursively divide front space, and possibly back space. */
  child_box(bsp, side, bbox, subbox);
  R_RenderBSPNode(hx_node_child(bspnum, side), subbox);
  child_box(bsp, side ^ 1, bbox, subbox);
  if (R_CheckBBox(subbox)) R_RenderBSPNode(hx_node_child(bspnum, side ^ 1), subbox);
}
