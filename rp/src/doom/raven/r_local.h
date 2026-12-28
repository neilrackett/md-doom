/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Chocolate Doom's hexen/r_local.h and rp2040-doom's r_defs.h,
 * r_state.h, r_data.h and friends:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * Copyright(C) 2021-2022 Graham Sanderson
 * GPL-2.0-or-later.
 *
 * File: r_local.h
 * Description: The map as the game and the renderer see it, and the
 *              renderer's own declarations.
 *
 * A level's lines, sides, segs, nodes and most of what there is to know
 * about a sector stay in the pack, in flash (hx_map.h). line_t and the
 * others are those very records: a member like line->frontsector is an
 * empty class that lies over the record and works the value out when it is
 * read. So Hexen's code reads as it did, and what a level can change is
 * all that takes RAM (hx_level in p_setup.cpp).
 */
#ifndef __R_LOCAL__
#define __R_LOCAL__

#include "game.h"

#include "hx_map.h"
#include "i_video.h"
#include "m_bbox.h"
#include "whddata.h"

/* ------------------------------------------------------------------------ */
/* The level                                                                */

struct sector_t;
struct side_t;
struct line_t;
struct seg_t;
struct subsector_t;
struct node_t;
struct polyobj_t;

typedef struct {
  fixed_t x, y;
} vertex_t;

/* A line's special, once the level can have changed it. */
typedef struct {
  uint16_t spec; /* which LINESPEC */
  uint8_t args[5];
} lineargs_t;

/* A line with flags or a wall texture other than the pack's. */
typedef struct {
  uint16_t line;
  uint8_t what; /* CST_*, + 4 for its back side, or CHG_FLAGS */
  uint8_t value;
} linechange_t;
#define CST_TOP 0
#define CST_MID 1
#define CST_BOTTOM 2
#define CHG_BLOCKING 8

typedef struct {
  /* In flash */
  const hxpackinfo_t *info;
  const hxvertex_t *vertexes;
  const hxsector_t *sectors;
  const uint16_t *seclines;
  const hxlinespec_t *linespec;
  const int16_t *segoffs;
  const uint8_t *reject;
  const hxblockmap_t *blockmap;
  const hxthing_t *things;
  const hxthingarg_t *thingargs;
  const hxpoly_t *polys;
  const uint16_t *polysegs;
  /* In RAM */
  vertex_t *polyverts;   /* where the polyobjs' vertexes are now */
  uint8_t *linespecials; /* the special each LINESPEC has now */
  linechange_t *changes;
  lineargs_t *newargs;   /* set by scripts: few, so grown by 8 at a time */
  bitset mapped, checkedlines, checkedsectors;
  uint16_t numvertexes, numlinespec, numthings;
  uint16_t firstpolyvert;
  uint8_t numchanges, maxchanges, numnewargs;
} hx_level_t;
extern hx_level_t hx_level;

extern int numsectors, numlines, numsubsectors, numnodes;
extern sector_t *sectors;
/* These are in flash. They are not const because the game was written for
 * lines it could write to: the few places that do go through the members
 * below, which know where to put it. */
extern line_t *lines;
extern side_t *sides;
extern seg_t *segs;
extern subsector_t *subsectors;
extern node_t *nodes;

/* ++validcount starts a new round of checking lines and sectors, as it
 * always did; the marks are bits, cleared here. */
struct validcount_t {
  void operator++();
  void operator++(int) { ++*this; }
};
extern validcount_t validcount;

static inline vertex_t hx_vertex(unsigned v) {
  if (HEXEN && v >= hx_level.firstpolyvert) return hx_level.polyverts[v - hx_level.firstpolyvert];
  return {hx_level.vertexes[v].x * FRACUNIT, hx_level.vertexes[v].y * FRACUNIT};
}

/* What "->" gives for a member that has to be worked out. */
template <typename T>
struct hx_temp {
  T t;
  const T *operator->() const { return &t; }
};

/* A member that lies over the whole record, which self() is. */
#define HX_MEMBER(TYPE, NAME, ...)                              \
  struct TYPE##_##NAME {                                        \
    char over_;                                                 \
    const TYPE *self() const { return (const TYPE *)this; }     \
    __VA_ARGS__                                                 \
  }
#define HX_GET(T, TYPE, NAME) HX_MEMBER(TYPE, NAME, inline operator T() const;)
#define HX_POINTER(T, TYPE, NAME) \
  HX_MEMBER(TYPE, NAME, inline operator T *() const; T *operator->() const { return *this; })
#define HX_CHECKED(TYPE)                                                      \
  HX_MEMBER(TYPE, validcount, inline bool operator==(const validcount_t &) const; \
            bool operator!=(const validcount_t &v) const { return !(*this == v); } \
            inline void operator=(const validcount_t &);)

/* ---- sectors: 16 bytes of RAM each ---- */

HX_POINTER(const hxsector_t, sector_t, flash);
HX_GET(int, sector_t, tag);
HX_GET(int, sector_t, linecount);
HX_MEMBER(sector_t, lines, inline line_t *operator[](int i) const;);
HX_MEMBER(sector_t, blockbox, inline int operator[](int i) const;);
HX_CHECKED(sector_t);

struct sector_t {
  union {
    height16_t floorheight;
    sector_t_flash flash;
    sector_t_tag tag;
    sector_t_linecount linecount;
    sector_t_lines lines;
    sector_t_blockbox blockbox;
    sector_t_validcount validcount;
  };
  height16_t ceilingheight;
  uint8_t floorpic, ceilingpic;
  uint8_t lightlevel, special;
  sptr<mobj_t> soundtarget; /* what made a noise it heard */
  sptr<mobj_t> thinglist;
  sptr<void> specialdata; /* the thinker that moves it */
  uint8_t soundtraversed;
  uint8_t seqType;
};
#if PICO_ON_DEVICE
static_assert(sizeof(sector_t) == 16, "");
#endif

/* ---- sides: 8 bytes of flash. For their textures ask hx_line_texture() ---- */

HX_POINTER(sector_t, side_t, sector);

struct side_t {
  union {
    uint16_t secnum;
    side_t_sector sector;
  };
  uint8_t tex[3]; /* CST_TOP, _MID, _BOTTOM */
  int8_t yoffset;
  int16_t xoffset;
};
static_assert(sizeof(side_t) == 8, "");

/* ---- lines: 10 bytes of flash ---- */

enum { ST_HORIZONTAL, ST_VERTICAL, ST_POSITIVE, ST_NEGATIVE };

int hx_linespec(const line_t *line); /* its LINESPEC, or -1 */
int hx_line_special(const line_t *line);
const byte *hx_line_args(const line_t *line);
int hx_line_flags(const line_t *line);
bool hx_line_outside(const line_t *line, const fixed_t *box); /* by their bounding boxes */
void hx_set_line_special(const line_t *line, int special);
void hx_set_line_args(const line_t *line, int a1, int a2, int a3, int a4, int a5);
void hx_set_line_blocking(const line_t *line, bool blocking);
void hx_set_line_texture(const line_t *line, int side, int where, int texture);
int hx_line_texture(const line_t *line, int side, int where);

HX_MEMBER(line_t, v1, inline hx_temp<vertex_t> operator->() const;);
HX_MEMBER(line_t, v2, inline hx_temp<vertex_t> operator->() const;);
HX_GET(fixed_t, line_t, dx);
HX_GET(fixed_t, line_t, dy);
HX_GET(int, line_t, slopetype);
HX_MEMBER(line_t, bbox, fixed_t operator[](int i) const;);
HX_MEMBER(line_t, sidenum, inline int operator[](int i) const;);
HX_POINTER(sector_t, line_t, frontsector);
HX_POINTER(sector_t, line_t, backsector);
HX_CHECKED(line_t);
HX_MEMBER(line_t, flags, operator int() const { return hx_line_flags(self()); });
HX_MEMBER(line_t, special, operator int() const { return hx_line_special(self()); }
          void operator=(int s) { hx_set_line_special(self(), s); });
HX_MEMBER(line_t, args, operator const byte *() const { return hx_line_args(self()); });
#if !HEXEN /* the pack has it for the first two of Hexen's arguments */
HX_MEMBER(line_t, tag, operator int() const {
  const byte *const args = hx_line_args(self());
  return args[0] | args[1] << 8;
});
#endif

struct line_t {
  union {
    uint16_t raw[5]; /* v1, v2, side 0, side 1 (0xffff: none), LF_* */
    line_t_v1 v1;
    line_t_v2 v2;
    line_t_dx dx;
    line_t_dy dy;
    line_t_slopetype slopetype;
    line_t_bbox bbox;
    line_t_sidenum sidenum;
    line_t_frontsector frontsector;
    line_t_backsector backsector;
    line_t_validcount validcount;
    line_t_flags flags;
    line_t_special special;
    line_t_args args;
#if !HEXEN
    line_t_tag tag;
#endif
  };
};
static_assert(sizeof(line_t) == 10, "");

/* ---- segs: 6 bytes of flash ---- */

HX_GET(int, seg_t, rawv1);
HX_GET(int, seg_t, rawv2);
HX_MEMBER(seg_t, v1, inline hx_temp<vertex_t> operator->() const;);
HX_MEMBER(seg_t, v2, inline hx_temp<vertex_t> operator->() const;);
HX_POINTER(line_t, seg_t, linedef);
HX_GET(int, seg_t, side);
HX_GET(fixed_t, seg_t, offset);
HX_POINTER(side_t, seg_t, sidedef);
HX_POINTER(sector_t, seg_t, frontsector);
HX_POINTER(sector_t, seg_t, backsector);

struct seg_t {
  union {
    uint8_t raw[6]; /* v1:12, v2:12, line:12, side:1, SEGOFFS:11 */
    seg_t_rawv1 rawv1;
    seg_t_rawv2 rawv2;
    seg_t_v1 v1;
    seg_t_v2 v2;
    seg_t_linedef linedef;
    seg_t_side side;
    seg_t_offset offset;
    seg_t_sidedef sidedef;
    seg_t_frontsector frontsector;
    seg_t_backsector backsector;
  };
};
static_assert(sizeof(seg_t) == 6, "");

/* ---- subsectors: 2 bytes of flash ---- */

HX_POINTER(sector_t, subsector_t, sector);

struct subsector_t {
  union {
    uint16_t firstline; /* and the next one's is where this ends */
    subsector_t_sector sector;
  };
};
static_assert(sizeof(subsector_t) == 2, "");

/* ---- nodes: 14 bytes of flash ---- */

struct node_t {
  int16_t x, y, dx, dy; /* partition line, in units */
  uint16_t code;        /* its children: see hx_node_child() */
  uint8_t lw[2], th[2]; /* their boxes: right 0, left 1 */
};
static_assert(sizeof(node_t) == 14, "");

/* Child 0 (right) or 1 (left) of node n. The code's low 14 bits say how
 * far back the one is that is not simply the node before this. */
static inline int hx_node_child(int n, int side) {
  const unsigned code = nodes[n].code, d = code & 0x3fff;
  const int leaf = (NF_SUBSECTOR | ((n - (int)d) & 0x3fff));
  if (code & 0x8000) { /* left is a leaf; so may the right be, before it */
    if (side) return leaf;
    return code & 0x4000 ? leaf - 1 : n - 1;
  }
  if (side) return n - 1;
  return code & 0x4000 ? leaf : n - (int)d;
}

/* ---- polyobjs ---- */

struct polyobj_t {
  struct {
    fixed_t x, y;
  } startSpot; /* what it turns about, and where its sound is */
  fixed_t size;
  angle_t angle;
  sptr<void> specialdata; /* the thinker that moves it */
  uint16_t subsector;     /* where it is drawn */
  int16_t bbox[4];        /* in blocks */
  uint8_t tag, seqType;
  bool crush;
  const hxpoly_t *flash;

  int numsegs() const { return flash->numsegs; }
  seg_t *seg(int i) const { return &segs[hx_level.polysegs[flash->firstseg + i]]; }
};
#if HEXEN
extern polyobj_t *polyobjs;
extern int po_NumPolyobjs;
#else /* there are none in the others, so what goes through them goes too */
static polyobj_t *const polyobjs = NULL;
static const int po_NumPolyobjs = 0;
#endif

/* ---- and how it is all worked out ---- */

inline sector_t_flash::operator const hxsector_t *() const {
  return &hx_level.sectors[self() - sectors];
}
#if HEXEN
inline sector_t_tag::operator int() const { return self()->flash->tag; }
#else /* the others' are up to 999, and they have no sound sequences */
inline sector_t_tag::operator int() const { return self()->flash->tag | self()->flash->seqtype << 8; }
#endif
inline sector_t_linecount::operator int() const { return self()->flash->linecount; }
inline line_t *sector_t_lines::operator[](int i) const {
  return &lines[hx_level.seclines[self()->flash->firstline + i]];
}
inline int sector_t_blockbox::operator[](int i) const { return self()->flash->blockbox[i]; }
inline bool sector_t_validcount::operator==(const validcount_t &) const {
  return hx_level.checkedsectors.get((unsigned)(self() - sectors));
}
inline void sector_t_validcount::operator=(const validcount_t &) {
  hx_level.checkedsectors.set((unsigned)(self() - sectors));
}

inline hx_temp<vertex_t> line_t_v1::operator->() const { return {hx_vertex(self()->raw[0])}; }
inline hx_temp<vertex_t> line_t_v2::operator->() const { return {hx_vertex(self()->raw[1])}; }
inline line_t_dx::operator fixed_t() const { return self()->v2->x - self()->v1->x; }
inline line_t_dy::operator fixed_t() const { return self()->v2->y - self()->v1->y; }
inline line_t_slopetype::operator int() const {
  const fixed_t dx = self()->dx, dy = self()->dy;
  if (!dx) return ST_VERTICAL;
  if (!dy) return ST_HORIZONTAL;
  return (dx ^ dy) >= 0 ? ST_POSITIVE : ST_NEGATIVE;
}
inline int line_t_sidenum::operator[](int i) const {
  const uint16_t s = self()->raw[2 + i];
  return s == 0xffff ? -1 : s;
}
inline line_t_frontsector::operator sector_t *() const {
  return &sectors[sides[self()->raw[2]].secnum];
}
/* As P_LoadLineDefs has it: whatever side it has, two-sided or not. */
inline line_t_backsector::operator sector_t *() const {
  const uint16_t s = self()->raw[3];
  return s == 0xffff ? NULL : &sectors[sides[s].secnum];
}
inline bool line_t_validcount::operator==(const validcount_t &) const {
  return hx_level.checkedlines.get((unsigned)(self() - lines));
}
inline void line_t_validcount::operator=(const validcount_t &) {
  hx_level.checkedlines.set((unsigned)(self() - lines));
}

inline side_t_sector::operator sector_t *() const { return &sectors[self()->secnum]; }
inline seg_t_rawv1::operator int() const { return self()->raw[0] | (self()->raw[1] & 15) << 8; }
inline seg_t_rawv2::operator int() const { return self()->raw[1] >> 4 | self()->raw[2] << 4; }
inline hx_temp<vertex_t> seg_t_v1::operator->() const { return {hx_vertex((unsigned)(int)self()->rawv1)}; }
inline hx_temp<vertex_t> seg_t_v2::operator->() const { return {hx_vertex((unsigned)(int)self()->rawv2)}; }
inline seg_t_linedef::operator line_t *() const {
  return &lines[self()->raw[3] | (self()->raw[4] & 15) << 8];
}
inline seg_t_side::operator int() const { return (self()->raw[4] >> 4) & 1; }
inline seg_t_offset::operator fixed_t() const {
  return hx_level.segoffs[self()->raw[4] >> 5 | self()->raw[5] << 3] * FRACUNIT;
}
inline seg_t_sidedef::operator side_t *() const {
  return &sides[self()->linedef->raw[2 + self()->side]];
}
inline seg_t_frontsector::operator sector_t *() const { return &sectors[self()->sidedef->secnum]; }
inline seg_t_backsector::operator sector_t *() const {
  const line_t *l = self()->linedef;
  const uint16_t s = l->raw[3 - self()->side];
  return (l->raw[4] & ML_TWOSIDED) && s != 0xffff ? &sectors[sides[s].secnum] : NULL;
}
inline subsector_t_sector::operator sector_t *() const {
  return segs[self()->firstline].frontsector;
}

/* ------------------------------------------------------------------------ */
/* Rendering                                                                */

#define ANGLETOSKYSHIFT 22 /* sky map is 256*128*4 maps */
#define MINZ (FRACUNIT * 4)

#define LIGHTLEVELS 16
#define LIGHTSEGSHIFT 4
#define MAXLIGHTSCALE 48
#define LIGHTSCALESHIFT 12
#define MAXLIGHTZ 128
#define LIGHTZSHIFT 20
#define NUMCOLORMAPS 32

typedef pixel_t lighttable_t;

/* Never stored: made for each sprite, drawn, and forgotten. */
typedef struct {
  int x1, x2;
  fixed_t startfrac, scale, xiscale, texturemid;
  int patch;
  int lowest; /* the row of the view its feet, or the liquid it is in, are at */
  int8_t colormap;
  bool stipple; /* see-through: every other pixel, drawn after the rest */
} vissprite_t;
/* In pd_flag, while adding its columns */
#define PD_FLAG_PSPRITE 2
#define PD_FLAG_STIPPLE 4

typedef struct {
  fixed_t height;
  int16_t lightlevel;
  flatnum_t picnum;
  uint8_t special;
} visplane_t;
#define MAXVISPLANES 128
extern visplane_t visplanes[MAXVISPLANES], *lastvisplane, *floorplane, *ceilingplane;

extern fixed_t viewx, viewy, viewz;
extern angle_t viewangle;
extern player_t *viewplayer;
extern fixed_t viewcos, viewsin;
extern angle_t clipangle;
extern const int16_t viewangletox[FINEANGLES / 2];
extern const uint16_t xtoviewangle_[SCREENWIDTH + 1];
#define x_to_viewangle(x) ((angle_t)xtoviewangle_[x] << 16)

extern int screenblocks;
extern int viewheight;
extern int viewx1, viewx2;
extern int centery;
extern fixed_t centerxfrac, centeryfrac, projection;

extern int8_t scalelight[LIGHTLEVELS][MAXLIGHTSCALE];
extern int8_t scalelightfixed[MAXLIGHTSCALE];
extern int extralight;
extern int8_t fixedcolormap;
extern const lighttable_t *colormaps;
extern boolean LevelUseFullBright;

extern fixed_t rw_distance;
extern angle_t rw_normalangle;
extern int rw_angle1;

/* The sky, and in Hexen lightning (p_anim.cpp). Sky textures are 200 high, with
 * their last row at the horizon. */
#define skyflatnum 0
#define SKYTEXTUREMID (200 * FRACUNIT)
bool R_IsSkyPatch(int lump);
extern int Sky1Texture;
extern fixed_t Sky1ColumnOffset;

/* r_data.cpp: the pack's art, numbered as the game numbers it */
extern const whdtexture_t *whd_textures;
extern int numtextures;
extern uint8_t *hx_texturetranslation, *hx_flattranslation; /* what is animated */
#define texture_translation(t) \
  ((t) < hx_level.info->firststilltexture ? hx_texturetranslation[t] : (t))
#define flat_translation(f) ((f) < hx_level.info->firststillflat ? hx_flattranslation[f] : (f))
#define texture_width(t) whd_textures[t].width
#define texture_height(t) (whd_textures[t].height << FRACBITS)

extern lumpindex_t firstflat, firstspritelump;
extern const int32_t *whd_sprite_meta;
extern const uint16_t *whd_sprite_frame_meta;
#define sprite_width(s) ((whd_sprite_meta[s] & 0x3ff) << FRACBITS)
#define sprite_offset(s) ((whd_sprite_meta[s] >> 21) * FRACUNIT)
#define sprite_topoffset(s) (((whd_sprite_meta[s] << 11) >> 21) * FRACUNIT)
#define sprite_numframes(s) (whd_sprite_frame_meta[(s) + 1] - whd_sprite_frame_meta[s])
#define sprite_frame(s, n) whd_sprite_frame_meta[whd_sprite_frame_meta[s] + (n)]
#define NOFRAME 0x7fff /* the pack has no such picture */

typedef struct {
  int16_t real_id;
} framedrawable_t;
#define MAX_FRAME_DRAWABLES 128
extern framedrawable_t framedrawables[MAX_FRAME_DRAWABLES];
extern uint8_t num_framedrawables;
/* A texture, or its patch if that is all it is; and a patch. NULL if there
 * is no room for another */
framedrawable_t *lookup_masked_texture(int texture_id);
framedrawable_t *lookup_patch(int patch_id);
void reset_framedrawables(void);

typedef struct {
  uint8_t fd_num;
  uint16_t col; /* over 255 only in a weapon's picture */
  int16_t real_id;
} drawcolumn_t;

static inline drawcolumn_t make_drawcolumn(framedrawable_t *fd, int col) {
  assert(col >= 0 && col < SCREENWIDTH && fd);
  return {(uint8_t)(fd - framedrawables), (uint16_t)col, fd->real_id};
}

extern const uint16_t *whd_vpatch_numbers;

extern const uint8_t bitcount8_table[256];
static inline uint8_t bitcount8(uint8_t v) { return bitcount8_table[v]; }

void R_Init(void);
void R_InitPack(void); /* its pictures; and with a level's, R_InitData too */
void R_InitData(void);
void R_InitSky(int map);
void R_SetViewSize(int blocks, int detail);
void R_ExecuteSetViewSize(void);
void R_RenderPlayerView(player_t *player);
int R_PointOnSide(fixed_t x, fixed_t y, const node_t *node);
angle_t R_PointToAngleDX(fixed_t dx, fixed_t dy);
static inline angle_t R_PointToAngle(fixed_t x, fixed_t y) { return R_PointToAngleDX(x - viewx, y - viewy); }
angle_t R_PointToAngle2(fixed_t x1, fixed_t y1, fixed_t x2, fixed_t y2);
fixed_t R_PointToDist(fixed_t x, fixed_t y);
fixed_t R_ScaleFromGlobalAngle(angle_t visangle);
subsector_t *R_PointInSubsector(fixed_t x, fixed_t y);

/* r_bsp.cpp */
extern seg_t *curline;
extern sector_t *frontsector, *backsector;
void R_ClearClipSegs(void);
void R_RenderBSPNode(int bspnum, const int16_t *bbox);
/* r_segs.cpp */
void R_StoreWallRange(int start, int stop);
/* r_main.cpp: planes */
extern floor_ceiling_clip_t floorclip[SCREENWIDTH], ceilingclip[SCREENWIDTH];
extern fixed_t yslope[MAIN_VIEWHEIGHT], basexscale, baseyscale;
extern const uint16_t _distscale[SCREENWIDTH];
#define distscale(x) (_distscale[x] | (fixed_t)0x10000)
void R_ClearPlanes(void);
visplane_t *R_FindPlane(fixed_t height, int picnum, int lightlevel, int special);
/* r_things.cpp */
extern fixed_t spryscale, sprtopscreen;
void R_AddSprites(sector_t *sec);
#define MAX_POSTS 64
int R_MaskedPosts(drawcolumn_t column, int lowest, uint8_t posts[MAX_POSTS * 3]);
void R_DrawPlayerSprites(void);
/* The drawers' arguments */
extern int dc_x, dc_yl, dc_yh;
extern fixed_t dc_iscale, dc_texturemid;
extern drawcolumn_t dc_source;
extern isb_int8_t dc_colormap_index;

#endif
