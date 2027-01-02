/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: doom_video.c
 * Description: 256 -> 16 colour reduction with ordered dither, fused
 *              with the chunky-to-planar conversion. See doom_video.h.
 *
 * Two halves:
 *
 *  1. Palette work, for every frame: choose 16 colours for the ones on
 *     screen (the adaptive palette, below), snapped to what the ST can
 *     display, and build s_lut[16][256] -- for each of the 16 dither
 *     cells, the pen every PLAYPAL index maps to. A dithered index is
 *     drawn in up to three pens, each on its share of the cells (see
 *     mix_solve).
 *
 *  2. Per frame: doom_video_publish() walks fb_chunked_buffer 16 pixels
 *     at a time, maps each pixel through the LUT for its cell, and packs
 *     the four plane words with the same multiply transpose the
 *     framework's asm worker uses. The bottom half of the screen runs on
 *     Core 1 through fb_core1_dispatch, straight into the cart FB in the
 *     m68k's post-blit slack (there is no planar scratch buffer).
 *
 * In ST high res (a mono monitor) both halves change: the reduction is
 * to brightness alone, and the frame is 640x400 at one bit a pixel. See
 * "ST high res" below.
 */

#include "doom_video.h"

#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "bluenoise.h" /* 32x32 threshold tile, 16 levels, in flash */
#include "gamma.h"     /* sRGB to light, light to CIELAB, in flash */
#include "cart_shared.h"
#include "debug.h"
#include "fb.h"
#include "fb_chunked.h"
#include "palette.h"
#include "pico/stdlib.h"
#include "pico/time.h"

/* Per-file -O3: the per-frame LUT + c2p pass is the one hot loop here. */
#pragma GCC optimize("O3")

/* ------------------------------------------------------------------ */
/* State                                                               */

static uint8_t s_playpal[768];   /* last installed page, RGB           */
static bool s_have_playpal;
static doom_video_dither_t s_dither = DOOM_VIDEO_DITHER_BAYER4;

static bool s_mono;               /* ST high res: 640x400, one bit a pixel */

static uint8_t s_ref_rgb[16][3];  /* the 16 colours as the ST shows them */
static uint16_t s_st_colors[16];  /* the same, as ST palette words       */

/* [cell][index] -> pen, cell = ((y & 3) << 2) | (x & 3). 4 KB. In ST
 * high res the same 4 KB holds the mono table instead (build_mono). */
static union {
  uint8_t pen[16][256];
  uint16_t mono[2][4][256];
} s_lut __attribute__((aligned(4)));

/* For the blue-noise mode, which cannot be a per-cell LUT (1024 cells):
 * per index, one pen (bits 0..3), another (bits 4..7) and the second's
 * share 0..16 (bits 8..12); a pixel takes the second pen where the share
 * beats the tile's threshold. In ST high res, the index's brightness
 * level 0..16 alone. */
static uint16_t s_pair[256];

static uint32_t s_convert_us;

/* Everything from here to the public API runs per palette or per frame,
 * not per pixel: size matters more than speed (the debug build's flash
 * ran out at -O3). */
#pragma GCC push_options
#pragma GCC optimize("Os")

/* ------------------------------------------------------------------ */
/* Colour helpers                                                      */

/* Colours are compared in CIELAB, in sixteenths of a unit, and mixed as
 * light: a dither is pens side by side, and the eye averages them as
 * light, not as 0..255 values (half black and half white looks like sRGB
 * 188, not 128). Light here is X, Y and Z against white's, 0..16380, as
 * CIELAB starts from those and they mix as red, green and blue do. */
typedef struct {
  uint8_t n;          /* how many: pens of the same colour count once */
  uint8_t id[16];     /* each one's pen, darkest first                */
  int16_t xyz[16][3]; /* and its colour as light                      */
  int16_t lab[16][3]; /* and in CIELAB                                */
} pens_t;

/* What a colour is drawn in: up to three of a pens_t's entries, darkest
 * first, and how many sixteenths of the cells each has. */
typedef struct {
  uint8_t p[3], n[3];
} mix_t;

/* Most of the palette work is here, for every colour on screen and every
 * palette tried: worth the speed, though not that of inlining lab_of and
 * dots_of, which is 1% for 570 bytes of flash. */
#pragma GCC push_options
#pragma GCC optimize("O2")

static inline __attribute__((always_inline)) int32_t sq(int32_t v) { return v * v; }

static void light_of(const uint8_t *rgb, int16_t *xyz) {
  static const uint16_t part[3][3] = {{1777, 1541, 778}, {871, 2929, 296}, {73, 448, 3575}};
  for (unsigned z = 0; z < 3u; z++) {
    xyz[z] = (int16_t)((gamma_lin[rgb[0]] * part[z][0] + gamma_lin[rgb[1]] * part[z][1] +
                        gamma_lin[rgb[2]] * part[z][2]) >> 10);
  }
}

/* CIELAB of a mix: `v` is sixteen cells' worth of light. */
static inline __attribute__((always_inline)) int32_t lab_root(int32_t v) {
  return lab_f[v < 16384 ? v >> 6 : v < 65536 ? 192 + (v >> 8) : 384 + (v >> 10)];
}

static void __attribute__((noinline)) lab_of(const int32_t *v, int16_t *lab) {
  const int32_t fx = lab_root(v[0]), fy = lab_root(v[1]), fz = lab_root(v[2]);
  lab[0] = (int16_t)((fy * 29) >> 7);
  lab[1] = (int16_t)(((fx - fy) * 125) >> 7);
  lab[2] = (int16_t)(((fy - fz) * 25) >> 6);
}

static inline __attribute__((always_inline)) int32_t lab_dist(const int16_t *a, const int16_t *b) {
  return sq(a[0] - b[0]) + sq(a[1] - b[1]) + sq(a[2] - b[2]);
}

static void lab_of_flat(const int16_t *xyz, int16_t *lab) {
  const int32_t v[3] = {xyz[0] * 16, xyz[1] * 16, xyz[2] * 16};
  lab_of(v, lab);
}

static void pens_set(pens_t *o, const uint8_t (*rgb)[3]) {
  unsigned n = 0;
  for (unsigned k = 0; k < 16u; k++) {
    unsigned j = 0;
    while (j < n && memcmp(rgb[o->id[j]], rgb[k], 3)) j++;
    if (j < n) continue;
    int16_t xyz[3];
    light_of(rgb[k], xyz);
    for (j = n++; j > 0 && o->xyz[j - 1][1] > xyz[1]; j--) {
      o->id[j] = o->id[j - 1];
      memcpy(o->xyz[j], o->xyz[j - 1], sizeof(xyz));
    }
    o->id[j] = (uint8_t)k;
    memcpy(o->xyz[j], xyz, sizeof(xyz));
  }
  o->n = (uint8_t)n;
  for (unsigned j = 0; j < n; j++) lab_of_flat(o->xyz[j], o->lab[j]);
}

/* How much the dots show where pens a and b are side by side: their
 * difference in lightness around the colour they stand for (`slope`, how
 * fast lightness climbs with light there), and a little of their
 * difference in hue, which the eye blurs sooner. */
#define DOTS_LIGHT 58 /* in 256ths of the error of a flat colour that far out */
#define DOTS_HUE 38

static int32_t __attribute__((noinline)) dots_of(const pens_t *o, unsigned a, unsigned b, int32_t slope) {
  const int32_t dl = ((o->xyz[a][1] - o->xyz[b][1]) * slope) >> 12;
  const int32_t dh = sq(o->lab[a][1] - o->lab[b][1]) + sq(o->lab[a][2] - o->lab[b][2]);
  return ((sq(dl) >> 8) * DOTS_LIGHT + (dh >> 8) * DOTS_HUE) >> 4;
}

static inline int32_t dots_slope(int32_t y) {
  const int32_t f = lab_root(y * 16) >> 3;
  return f < 212 ? 3609 : 162200000 / (f * f); /* CIELAB is a straight line in the dark */
}

/* A share of the cells in sixteenths, to one the dither can draw. */
static inline int32_t share_round(int32_t t, int step) {
  return step > 1 ? (t + step / 2) / step * step : t;
}

/* n/d in sixteenths, rounded, for 0 < n < d. */
static inline int32_t share_of(int32_t n, int32_t d, int step) {
  const int32_t t = d < (1 << 26) ? n * 32 / d : (n >> 6) * 32 / (d >> 6);
  return share_round((t + 1) >> 1, step);
}

/* n/d in 1/1024, for |n| < 8d. */
static inline int32_t ratio_of(int32_t n, int32_t d) {
  if (d >= (1 << 20)) return n / (d >> 10);
  return d < (1 << 18) ? n * 1024 / d : n * 256 / d * 4;
}

#define MIX_CANDS 8 /* the pens nearest the colour, to make a mix of three from */
#define MIX_CANDS_PAIR 4 /* or of two */

/* The mix to draw `rgb` in, and how far it is from it: CIELAB distance
 * squared, x 256, plus the dots. A mix of distant pens can make nearly
 * any colour, so it has to be worth the dots it is made with; without
 * them in the sum, looking at more pens makes the picture worse.
 *
 * The best pair first. Its shares are where the colour falls on the line
 * between its two pens, in light; what is off the line is the error.
 * With `three`, each other pen is then tried against what the best pair
 * leaves, and takes its share from both.
 *
 * `step` is the smallest share the dither can draw, in sixteenths, or 0
 * for none: then it is the nearest pen. */
static int32_t mix_solve(const pens_t *o, const uint8_t *rgb, int step, bool three, mix_t *m) {
  int16_t xyz[3], lab[3];
  light_of(rgb, xyz);
  lab_of_flat(xyz, lab);

  const int most = three ? MIX_CANDS : MIX_CANDS_PAIR;
  uint8_t cand[MIX_CANDS];
  int32_t dist[MIX_CANDS];
  int nc = 0;
  for (unsigned k = 0; k < o->n; k++) {
    const int32_t d = lab_dist(o->lab[k], lab);
    int j;
    if (nc < most) j = nc++;
    else if (d < dist[most - 1]) j = most - 1;
    else continue;
    for (; j > 0 && dist[j - 1] > d; j--) {
      dist[j] = dist[j - 1];
      cand[j] = cand[j - 1];
    }
    dist[j] = d;
    cand[j] = (uint8_t)k;
  }
  int32_t best = dist[0];
  m->p[0] = m->p[1] = m->p[2] = cand[0];
  m->n[0] = 16;
  m->n[1] = m->n[2] = 0;
  if (!step || !best) return best;

  const int32_t slope = dots_slope(xyz[1]);
  int32_t e[MIX_CANDS][3], ee[MIX_CANDS]; /* each pen from the colour, in light; squared */
  for (int i = 0; i < nc; i++) {
    for (int z = 0; z < 3; z++) e[i][z] = o->xyz[cand[i]][z] - xyz[z];
    ee[i] = sq(e[i][0]) + sq(e[i][1]) + sq(e[i][2]);
  }
  int bi = -1, bj = -1;
  for (int i = 0; i < nc; i++) {
    for (int j = i + 1; j < nc; j++) {
      const int32_t ij = e[i][0] * e[j][0] + e[i][1] * e[j][1] + e[i][2] * e[j][2];
      const int32_t num = ee[i] - ij, den = num + ee[j] - ij;
      if (num <= 0 || num >= den) continue; /* not between them */
      const int32_t t = share_of(num, den, step);
      if (t <= 0 || t >= 16) continue;
      const unsigned a = cand[i], b = cand[j];
      const int32_t dots = (dots_of(o, a, b, slope) * (t * (16 - t))) >> 4;
      if (dots >= best) continue;
      int32_t v[3];
      int16_t l[3];
      for (int z = 0; z < 3; z++) v[z] = o->xyz[a][z] * (16 - t) + o->xyz[b][z] * t;
      lab_of(v, l);
      const int32_t err = dots + lab_dist(l, lab);
      if (err >= best) continue;
      best = err;
      bi = i;
      bj = j;
      m->p[0] = (uint8_t)a;
      m->p[1] = (uint8_t)b;
      m->n[0] = (uint8_t)(16 - t);
      m->n[1] = (uint8_t)t;
    }
  }

  if (three && bi >= 0) {
    const unsigned a = m->p[0], b = m->p[1];
    const int32_t *ea = e[bi];
    int32_t u[3]; /* from a to b */
    for (int z = 0; z < 3; z++) u[z] = e[bj][z] - ea[z];
    const int32_t uu = sq(u[0]) + sq(u[1]) + sq(u[2]);
    const int32_t at = ratio_of(-(ea[0] * u[0] + ea[1] * u[1] + ea[2] * u[2]), uu); /* the colour along it */
    const int32_t dots_ab = dots_of(o, a, b, slope);
    for (int k = 0; uu >= 256 && k < nc; k++) {
      if (k == bi || k == bj) continue;
      int32_t v[3]; /* from a to the third pen */
      for (int z = 0; z < 3; z++) v[z] = e[k][z] - ea[z];
      const int32_t uv = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
      if ((uv < 0 ? -uv : uv) >> 3 >= uu) continue;
      const int32_t along = ratio_of(uv, uu);
      /* Off the line, the third pen alone has to make up the colour. */
      int32_t den = 0, num = 0;
      for (int z = 0; z < 3; z++) {
        const int32_t pen = v[z] - ((u[z] * along) >> 10);
        den += sq(pen);
        num += pen * (-ea[z] - ((u[z] * at) >> 10));
      }
      if (num <= 0 || num >= den) continue;
      const int32_t t = share_of(num, den, step);
      if (t <= 0) continue;
      const int32_t s = share_round((at * 16 - t * along + 512) >> 10, step);
      const int32_t r = 16 - s - t;
      if (s <= 0 || r <= 0) continue;
      const unsigned c = cand[k];
      const int32_t dots = (dots_ab * (r * s) + dots_of(o, a, c, slope) * (r * t) +
                            dots_of(o, b, c, slope) * (s * t)) >> 4;
      if (dots >= best) continue;
      int16_t l[3];
      for (int z = 0; z < 3; z++) v[z] = o->xyz[a][z] * r + o->xyz[b][z] * s + o->xyz[c][z] * t;
      lab_of(v, l);
      const int32_t err = dots + lab_dist(l, lab);
      if (err >= best) continue;
      best = err;
      m->p[2] = (uint8_t)c;
      m->n[0] = (uint8_t)r;
      m->n[1] = (uint8_t)s;
      m->n[2] = (uint8_t)t;
    }
  }

  /* Darkest first, so that one shade's dots line up with the next's. */
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < 2; i++) {
      if (!m->n[i + 1] || m->p[i] < m->p[i + 1]) continue;
      const uint8_t p = m->p[i], n = m->n[i];
      m->p[i] = m->p[i + 1];
      m->n[i] = m->n[i + 1];
      m->p[i + 1] = p;
      m->n[i + 1] = n;
    }
  }
  return best;
}

#pragma GCC pop_options

/* ------------------------------------------------------------------ */
/* Dither thresholds                                                   */

static const uint8_t s_bayer4[16] = {0, 8,  2,  10, 12, 4,  14, 6,
                                     3, 11, 1,  9,  15, 7,  13, 5};
static const uint8_t s_bayer2[4] = {2, 10, 14, 6}; /* scaled to 0..15 */
/* The checkerboard: a colour is one pen, or two pens half and half,
 * nothing in between (shares of 0, 8 and 16: see dither_step). */
static const uint8_t s_checker[2] = {3, 11};

static uint8_t dither_threshold(doom_video_dither_t mode, uint8_t cell) {
  switch (mode) {
    case DOOM_VIDEO_DITHER_BAYER2:
      return s_bayer2[(((cell >> 2) & 1u) << 1) | (cell & 1u)];
    case DOOM_VIDEO_DITHER_CHECKER:
      return s_checker[((cell >> 2) ^ cell) & 1u];
    default:
      return s_bayer4[cell & 15u];
  }
}

/* The smallest share of the cells a pen can have, in sixteenths; 0 for
 * no dither at all. */
static int dither_step(void) {
  switch (s_dither) {
    case DOOM_VIDEO_DITHER_NEAREST: return 0;
    case DOOM_VIDEO_DITHER_BAYER2: return 4;
    case DOOM_VIDEO_DITHER_CHECKER: return 8;
    default: return 1;
  }
}

/* The status bar's: one pen, or two half and half (see s_hud_pen). */
static int bar_step(void) { return s_dither == DOOM_VIDEO_DITHER_NEAREST ? 0 : 8; }

/* ------------------------------------------------------------------ */
/* Adaptive palette: 16 pens for each frame                            */

/* A fixed set of 16 for the whole of PLAYPAL spends pens on colours that
 * are not on screen. These are chosen for the frame being shown, from the
 * colours the shifter can show (16 levels a channel on an STE, 8 on an
 * ST, told apart by DMA sound).
 *
 * The palette improves itself as the game goes. Each frame it is judged
 * as it will be used: every colour on screen is drawn in the best mix
 * the pens make (mix_solve), and the error is the sum of theirs, counted
 * by how much of the screen they cover. Then one change is tried, and
 * kept if the error falls by enough:
 *
 *  - every pen moves to where it would suit the mixes it is part of
 *    best, or
 *  - the pen that does least goes to a colour no pen has and the screen
 *    misses most.
 *
 * "Enough" is ADAPT_GATE, so that a still picture settles and a moving
 * one does not shimmer; a pen nothing is drawn in can move for less, as
 * nothing on screen changes colour with it. Starting from nothing, or
 * into a melt, ADAPT_COLD_TRIES changes are tried at once.
 *
 * A new PLAYPAL page (a hit's red, a pick-up's gold) takes the pens with
 * it: see adapt_tint.
 *
 * The status bar gets a palette of its own (the "split", see
 * CART_SPLIT_OFFSET): the view's pens move with the view, and the bar,
 * sharing them, would shimmer. Its rows are drawn through s_hud_pen, in
 * one pen or two half and half, which 256 bytes can hold: 16 pens chosen
 * for a few dozen flat colours leave little to dither, and a second 4 KB
 * LUT is more RAM than the bar deserves.
 *
 * Pen 0 stays black in both: it is also the colour of the border all
 * round the picture, which must not change with the frame, and Doom
 * always has black on screen anyway.
 *
 * The histogram samples every other pixel of every other row. */

#define ADAPT_TRIES 1       /* changes tried a frame                       */
#define ADAPT_COLD_TRIES 40 /* from scratch, or into a melt                */
#define ADAPT_GATE 4        /* better by this many 64ths to be taken...    */
#define ADAPT_GATE_IDLE 1   /* ...or this many, moving a pen not in use    */
#define ADAPT_MISSED 4      /* colours to send the pen that does least to  */
#define ADAPT_PULL 3        /* how close to its colours a pen stays        */
#define ADAPT_BLACK 1u      /* pen 0, never moved                          */
#define SPLIT_ROW CART_SPLIT_LINE

/* One palette's worth: the view's, and with the split the bar's. */
typedef struct {
  uint8_t lvl[16][3];  /* the level of each channel                    */
  uint8_t lvl_max;     /* 15 (STE) or 7 (ST); 0 = nothing chosen yet    */
  uint8_t rgb[16][3];  /* the pens as the shifter shows them           */
  uint16_t st[16];     /* and as palette words                         */
  uint8_t page[16][3]; /* and before rounding to a level (adapt_tint)   */
  uint8_t turn;        /* counts the changes tried                     */
  bool tinted;         /* moved by a new page since the last frame     */
} adapt_t;

/* How a set of pens serves the histogram, and what would better it. */
typedef struct {
  uint64_t err;
  uint8_t ideal[16][3];          /* the levels that suit each pen's mixes best */
  uint8_t spare;                 /* the pen that does least; 0 = none can move */
  bool idle;                     /* and it does nothing                        */
  uint16_t missed[ADAPT_MISSED]; /* levels no pen has, 0xRGB, worst missed
                                  * first; 0 = no more                         */
} judge_t;

static adapt_t s_view, s_hud;
static uint16_t s_hist[256];  /* one region's histogram at a time         */
static bool s_lut_dirty;      /* the page changed under the view's pens   */
static bool s_hud_dirty;      /* or under the bar's                       */
static bool s_status_bar;     /* the game says the bar is on screen       */
static bool s_split;          /* and this frame has its own palette for it */
/* PLAYPAL index -> the bar's pen on the even cells of a checkerboard
 * (bits 0..3) and on the odd ones (bits 4..7) */
static uint8_t s_hud_pen[256];

static void adapt_histogram(unsigned y0, unsigned y1) {
  memset(s_hist, 0, sizeof(s_hist));
  for (unsigned y = y0; y < y1; y += 2u) {
    const uint8_t *p = fb_chunked_buffer + y * FB_CHUNKED_W + ((y >> 1) & 1u);
    for (unsigned x = 0; x < FB_CHUNKED_W; x += 2u) s_hist[p[x]]++;
  }
}

/* Level -> displayed channel value, for 15 or 7 levels, and back. */
static uint8_t level_value(unsigned l, unsigned max) {
  return (uint8_t)(max == 15u ? l * 17u : (l * 255u + 3u) / 7u);
}

static uint8_t level_near(unsigned v, unsigned max) { return (uint8_t)((v * max + 127u) / 255u); }

static unsigned level_key(const uint8_t *l) { return ((unsigned)l[0] << 8) | ((unsigned)l[1] << 4) | l[2]; }

/* A colour drawn with error `err` by pens that do not have it: on to the
 * list of those most missed, if it is worse than one there. */
static void judge_missed(judge_t *j, uint32_t *errs, const uint8_t (*lvl)[3], const uint8_t *want, uint32_t err) {
  const unsigned key = level_key(want);
  for (unsigned k = 0; k < 16u; k++) {
    if (level_key(lvl[k]) == key) return;
  }
  /* Colours that round to the same levels count together. */
  unsigned i = 0;
  while (i < ADAPT_MISSED - 1u && j->missed[i] != key) i++;
  if (j->missed[i] == key) err += errs[i];
  else if (err <= errs[i]) return;
  for (; i > 0 && errs[i - 1u] < err; i--) {
    errs[i] = errs[i - 1u];
    j->missed[i] = j->missed[i - 1u];
  }
  errs[i] = err;
  j->missed[i] = (uint16_t)key;
}

/* Judge pens with these levels; `frozen` ones are not to be moved.
 *
 * Each pen's ideal is a weighted least-squares fit in linear light: what
 * would bring the mixes it is in closest to their colours, the other
 * pens held, and with ADAPT_PULL the pen itself as well, or pens would
 * drift apart to where they reach more colours with bigger dots. */
static void adapt_judge(judge_t *j, const uint8_t (*lvl)[3], unsigned max, uint16_t frozen, int step) {
  uint8_t rgb[16][3];
  for (unsigned k = 0; k < 16u; k++) {
    for (unsigned ch = 0; ch < 3u; ch++) rgb[k][ch] = level_value(lvl[k][ch], max);
  }
  pens_t pens;
  pens_set(&pens, (const uint8_t(*)[3])rgb);

  int64_t num[16][3];
  uint32_t den[16], use[16], errs[ADAPT_MISSED];
  memset(num, 0, sizeof(num));
  memset(den, 0, sizeof(den));
  memset(use, 0, sizeof(use));
  memset(errs, 0, sizeof(errs));
  memset(j, 0, sizeof(*j));
  for (unsigned i = 0; i < 256u; i++) {
    const uint32_t w = s_hist[i];
    if (w < 2u) continue; /* a pixel or two: not worth a pen, or the time */
    const uint8_t *c = &s_playpal[i * 3u];
    mix_t m;
    const uint32_t err = ((uint32_t)mix_solve(&pens, c, step, false, &m) >> 4) * w;
    j->err += err;
    if (err) {
      const uint8_t want[3] = {level_near(c[0], max), level_near(c[1], max), level_near(c[2], max)};
      judge_missed(j, errs, lvl, want, err);
    }
    const unsigned pen[2] = {pens.id[m.p[0]], pens.id[m.p[1]]};
    for (unsigned p = 0; p < 2u && m.n[p]; p++) {
      const unsigned k = pen[p];
      const uint32_t cells = w * m.n[p];
      use[k] += cells;
      den[k] += cells * (m.n[p] + ADAPT_PULL);
      for (unsigned ch = 0; ch < 3u; ch++) {
        /* what the mix needs of this pen once the other has done its part */
        const int32_t rest = m.n[p ^ 1u] * (int32_t)gamma_lin[rgb[pen[p ^ 1u]][ch]];
        num[k][ch] += (int64_t)cells * ((16 + ADAPT_PULL) * (int32_t)gamma_lin[c[ch]] - rest);
      }
    }
  }

  uint16_t halfway[15]; /* as light, where each level gives way to the next */
  for (unsigned l = 0; l < max; l++) {
    halfway[l] = gamma_lin[(level_value(l, max) + level_value(l + 1u, max) + 1u) / 2u];
  }
  memcpy(j->ideal, lvl, sizeof(j->ideal));
  for (unsigned k = 0; k < 16u; k++) {
    if (frozen & (1u << k)) continue;
    if (!j->spare || use[k] < use[j->spare]) j->spare = (uint8_t)k;
    for (unsigned ch = 0; den[k] && ch < 3u; ch++) {
      const int32_t light = (int32_t)(num[k][ch] / (int64_t)den[k]);
      uint8_t l = 0;
      while (l < max && light >= halfway[l]) l++;
      j->ideal[k][ch] = l;
    }
  }
  j->idle = !use[j->spare];
}

/* The two changes to try; false if there is none to make. */
static bool idea_move(const judge_t *j, uint8_t (*lvl)[3]) {
  if (!memcmp(lvl, j->ideal, sizeof(j->ideal))) return false;
  memcpy(lvl, j->ideal, sizeof(j->ideal));
  return true;
}

static bool idea_swap(const judge_t *j, unsigned which, uint8_t (*lvl)[3]) {
  for (unsigned i = 0; j->spare && i < ADAPT_MISSED; i++) {
    const unsigned key = j->missed[(which + i) % ADAPT_MISSED];
    if (!key) continue;
    uint8_t *l = lvl[j->spare];
    l[0] = (uint8_t)(key >> 8);
    l[1] = (key >> 4) & 15u;
    l[2] = key & 15u;
    return true;
  }
  return false;
}

/* The pens for rows [y0, y1), drawn with shares of `step`. True if they
 * changed. */
static bool adapt_update(adapt_t *a, unsigned y0, unsigned y1, uint16_t frozen, int tries, int step) {
  const uint8_t max = (audio_get_mode() == AUDIO_MODE_YM) ? 7u : 15u;
  frozen |= ADAPT_BLACK;
  adapt_histogram(y0, y1);
  bool changed = a->tinted;
  if (a->tinted) tries++; /* the tint's pens are only roughly right */
  a->tinted = false;
  if (a->lvl_max != max) { /* the first frame: all black */
    memset(a->lvl, 0, sizeof(a->lvl));
    a->lvl_max = max;
    tries = ADAPT_COLD_TRIES;
    changed = true;
  }
  uint8_t was[16][3];
  memcpy(was, a->lvl, sizeof(was));

  judge_t j[2], *now = &j[0], *then = &j[1];
  adapt_judge(now, (const uint8_t(*)[3])a->lvl, max, frozen, step);
  while (tries-- > 0 && now->err) {
    uint8_t lvl[16][3];
    memcpy(lvl, a->lvl, sizeof(lvl));
    const unsigned turn = a->turn++;
    bool swap = turn & 1u;
    bool any = swap ? idea_swap(now, turn >> 1, lvl) : idea_move(now, lvl);
    if (!any) {
      swap = !swap;
      any = swap ? idea_swap(now, turn >> 1, lvl) : idea_move(now, lvl);
    }
    if (!any) break;
    adapt_judge(then, (const uint8_t(*)[3])lvl, max, frozen, step);
    const unsigned gate = (swap && now->idle) ? ADAPT_GATE_IDLE : ADAPT_GATE;
    if (then->err * 64u >= now->err * (64u - gate)) continue;
    memcpy(a->lvl, lvl, sizeof(lvl));
    judge_t *const old = now;
    now = then;
    then = old;
    changed = true;
  }
  if (!changed) return false;

  for (unsigned k = 0; k < 16u; k++) {
    uint16_t w = 0;
    for (unsigned ch = 0; ch < 3u; ch++) {
      const unsigned l = a->lvl[k][ch];
      /* An STE level's lowest, finest bit is the nibble's bit 3. */
      w = (uint16_t)((w << 4) | (max == 15u ? ((l >> 1) | ((l & 1u) << 3)) : l));
      a->rgb[k][ch] = level_value(l, max);
      if (l != was[k][ch]) a->page[k][ch] = a->rgb[k][ch];
    }
    a->st[k] = w;
  }
  return true;
}

/* The page is about to change to `page`: each pen takes the change of the
 * colour nearest it, so that a flash of red is red from its first frame
 * rather than when the pens have caught up. Worked out on the pens before
 * rounding, which brings them back to where they were with the page. */
static void adapt_tint(adapt_t *a, const uint8_t *page) {
  if (!a->lvl_max) return;
  for (unsigned k = 1; k < 16u; k++) {
    uint8_t *v = a->page[k];
    int32_t best = INT32_MAX;
    unsigned near = 0;
    for (unsigned i = 0; i < 256u; i++) {
      const uint8_t *c = &s_playpal[i * 3u];
      const int32_t d = sq(c[0] - v[0]) + sq(c[1] - v[1]) + sq(c[2] - v[2]);
      if (d < best) {
        best = d;
        near = i;
      }
    }
    for (unsigned ch = 0; ch < 3u; ch++) {
      const int to = v[ch] + page[near * 3u + ch] - s_playpal[near * 3u + ch];
      v[ch] = (uint8_t)(to < 0 ? 0 : to > 255 ? 255 : to);
      a->lvl[k][ch] = level_near(v[ch], a->lvl_max);
    }
  }
  a->tinted = true;
}

/* The view's pens are the reducer's references. */
static void adapt_install_view(void) {
  memcpy(s_ref_rgb, s_view.rgb, sizeof(s_ref_rgb));
  memcpy(s_st_colors, s_view.st, sizeof(s_st_colors));
}

/* Not inlined: its table would be on the caller's stack while the
 * palette is worked out. build_lut and build_remap are the same. */
static void __attribute__((noinline)) build_hud_pens(void) {
  pens_t pens;
  pens_set(&pens, (const uint8_t(*)[3])s_hud.rgb);
  for (unsigned i = 0; i < 256u; i++) {
    mix_t m;
    mix_solve(&pens, &s_playpal[i * 3u], bar_step(), false, &m);
    s_hud_pen[i] = (uint8_t)(pens.id[m.p[0]] | (pens.id[m.p[m.n[1] ? 1 : 0]] << 4));
  }
}

/* ------------------------------------------------------------------ */
/* ST high res                                                         */

/* A mono monitor shows 640x400 at one bit a pixel and has no palette: a
 * set bit is black ink, a clear one white paper (userfw.s sets colour 0
 * that way). Doom's 320x200 frame is doubled both ways, but the dither
 * runs at the full 640x400, so each Doom pixel is a 2x2 block of output
 * pixels that can take up to four different thresholds, and a flat
 * colour gets all 17 levels of a 4x4 matrix rather than 17 levels'
 * worth of blocks. An output pixel is white where the colour's level,
 * 0..16, beats the threshold under it. There is no palette to choose.
 *
 * The level is the colour's brightest channel, not its luminance.
 * Saturated colours look brighter than their luminance says, and Doom
 * leans on it: the status bar's red numerals have about the luminance
 * of the grey bar behind them (levels 2..4 against 4..6) and vanish by
 * luminance, where by their brightest channel they stand out at 7..13.
 * Greys are the same either way, and the browns most of Doom is made of
 * move only a level or two.
 *
 * s_lut.mono[y & 1][x & 3][index] is one Doom pixel's four output bits,
 * placed for a group of four: the low byte is the group's 8 output
 * pixels in the upper of its two rows (pixel x & 3 = k at bits 7-2k and
 * 6-2k), the high byte the same in the row below. Four lookups ORed
 * together make a group's two output bytes. */

static uint8_t mono_threshold(unsigned yy, unsigned xx) {
  if (s_dither == DOOM_VIDEO_DITHER_NEAREST) return 7;
  return dither_threshold(s_dither, (uint8_t)(((yy & 3u) << 2) | (xx & 3u)));
}

static void build_mono(void) {
  for (uint32_t i = 0; i < 256u; i++) {
    const uint8_t *c = &s_playpal[i * 3u];
    int m = c[0];
    if (c[1] > m) m = c[1];
    if (c[2] > m) m = c[2];
    s_pair[i] = (uint16_t)((m * 16 + 127) / 255);
  }
  for (unsigned yp = 0; yp < 2u; yp++) {
    for (unsigned k = 0; k < 4u; k++) {
      uint8_t t[2][2]; /* [output row][output column] of this pixel */
      for (unsigned r = 0; r < 2u; r++) {
        for (unsigned c = 0; c < 2u; c++) t[r][c] = mono_threshold(2u * yp + r, 2u * k + c);
      }
      for (uint32_t i = 0; i < 256u; i++) {
        uint16_t e = 0;
        for (unsigned r = 0; r < 2u; r++) {
          for (unsigned c = 0; c < 2u; c++) {
            if (s_pair[i] <= t[r][c]) e |= (uint16_t)(1u << (8u * r + 7u - 2u * k - c));
          }
        }
        s_lut.mono[yp][k][i] = e;
      }
    }
  }
}

/* s_lut, or for blue noise s_pair, from s_ref_rgb and the installed page. */
static void __attribute__((noinline)) build_lut(void) {
  pens_t pens;
  pens_set(&pens, (const uint8_t(*)[3])s_ref_rgb);
  const bool bn = (s_dither == DOOM_VIDEO_DITHER_BLUENOISE);
  for (uint32_t i = 0; i < 256u; i++) {
    mix_t m;
    mix_solve(&pens, &s_playpal[i * 3u], dither_step(), !bn, &m);
    const uint8_t a = pens.id[m.p[0]], b = pens.id[m.p[1]], c = pens.id[m.p[2]];
    if (bn) {
      s_pair[i] = (uint16_t)(a | (b << 4) | (m.n[1] << 8));
      continue;
    }
    for (uint8_t cell = 0; cell < 16u; cell++) {
      const unsigned th = dither_threshold(s_dither, cell);
      s_lut.pen[cell][i] = th < m.n[0] ? a : th < (unsigned)m.n[0] + m.n[1] ? b : c;
    }
  }
}

/* The palette words go to the cart slot from the publish, in the same
 * window as the pixels, never from here: the m68k latches the slot as
 * it copies the frame, and a write at any other time would be shown
 * with the wrong picture. */
static void rebuild(void) {
  s_mono = fb_st_mono();
  if (!s_have_playpal) return;
  if (s_mono) {
    build_mono(); /* no palette to publish: the m68k does not copy it */
    return;
  }
  s_lut_dirty = s_hud_dirty = true; /* the pens come from the frame: built at the publish */
}

#pragma GCC pop_options

/* ------------------------------------------------------------------ */
/* Public palette API                                                  */

void doom_video_init(void) {
  s_have_playpal = false;
  s_dither = DOOM_VIDEO_DITHER_BAYER4;
  s_convert_us = 0;
}

void doom_video_new_scene(void) { s_view.lvl_max = s_hud.lvl_max = 0; }

/* 256 colours: the page changed since the hardware palette was last
 * sent, which fb_eight_publish does with the next frame's first part. */
static bool s_pal8_dirty;

void doom_video_set_playpal(const uint8_t *rgb768) {
  if (s_have_playpal) {
    adapt_tint(&s_view, rgb768);
    adapt_tint(&s_hud, rgb768);
  }
  memcpy(s_playpal, rgb768, sizeof(s_playpal));
  s_have_playpal = true;
  s_pal8_dirty = true;
  rebuild();
}

bool doom_video_eight(void) { return fb_st_eight(); }

/* The page as 256 hardware colours, into the cart's 8-plane slot. */
static void write_pal8(uint16_t *slot) {
  for (unsigned i = 0; i < 256u; i++) {
    slot[i] = fb_eight_colour(s_playpal[3u * i], s_playpal[3u * i + 1u], s_playpal[3u * i + 2u]);
  }
}

void doom_video_set_dither(doom_video_dither_t mode) {
  if (mode >= DOOM_VIDEO_DITHER_COUNT) return;
  s_dither = mode;
  rebuild();
}

doom_video_dither_t doom_video_get_dither(void) { return s_dither; }

void doom_video_set_status_bar(bool shown) { s_status_bar = shown; }

const char *doom_video_dither_name(doom_video_dither_t mode) {
  switch (mode) {
    case DOOM_VIDEO_DITHER_NEAREST: return "NEAREST";
    case DOOM_VIDEO_DITHER_BAYER2: return "BAYER 2X2";
    case DOOM_VIDEO_DITHER_BAYER4: return "BAYER 4X4";
    case DOOM_VIDEO_DITHER_BLUENOISE: return "BLUE NOISE";
    case DOOM_VIDEO_DITHER_CHECKER: return "CHECKERBOARD";
    default: return "?";
  }
}

const uint16_t *doom_video_st_palette(void) { return s_st_colors; }

/* ------------------------------------------------------------------ */
/* Fused LUT + chunky-to-planar                                        */

/* Convert 96-pixel chunks [k0, k1) of fb_chunked_buffer straight into the
 * cart FB at their chunk-reversed positions (see fb_cart_offset), mapping
 * every byte through the LUT for its dither cell on the way.
 *
 * For each 16-pixel block: four groups of four pixels, each mapped
 * through the LUT for its column's cell into a uint32 q (pixel 0 in the
 * low byte), then plane K's nibble for the group is
 *     ((q >> K) & 0x01010101) * 0x80402010 >> 28
 * with pixel 0 landing in the nibble's MSB, the ST's leftmost-is-MSB
 * convention. Group g's nibble goes to bits 12 - 4g of plane word K.
 * The four plane words are stored as two little-endian uint32s, plane
 * 0 in the low half of the first, so the cart-bus word swap presents
 * them to the m68k as four big-endian words in plane order -- the same
 * layout fb_c2p_half emits. */
static uint8_t *s_cart_fb;

static unsigned s_split_pix = ~0u; /* first pixel of the bar's rows, latched per frame */

/* A block of the status bar's rows, with the split: its table holds a pen
 * for the even cells of a checkerboard and one for the odd (`odd`: the
 * block starts on one), and the other pen is masked off each pixel. */
static void __attribute__((noinline)) __not_in_flash_func(doom_c2p_block_bar)(uint32_t *dst,
                                                                              const uint8_t *src, unsigned odd) {
  const unsigned lo = odd ? 4u : 0u, hi = lo ^ 4u;
  uint32_t p01 = 0, p23 = 0;
#pragma GCC unroll 1
  for (unsigned g = 0; g < 4u; g++) {
    const uint32_t v = (uint32_t)s_hud_pen[src[0]] | ((uint32_t)s_hud_pen[src[1]] << 8) |
                       ((uint32_t)s_hud_pen[src[2]] << 16) | ((uint32_t)s_hud_pen[src[3]] << 24);
    const uint32_t q = ((v >> lo) & 0x000F000Fu) | ((v >> hi) & 0x0F000F00u);
    src += 4;
    p01 = (p01 << 4) | ((((q >> 0) & 0x01010101u) * 0x80402010u) >> 28) |
          (((((q >> 1) & 0x01010101u) * 0x80402010u) >> 28) << 16);
    p23 = (p23 << 4) | ((((q >> 2) & 0x01010101u) * 0x80402010u) >> 28) |
          (((((q >> 3) & 0x01010101u) * 0x80402010u) >> 28) << 16);
  }
  dst[0] = p01;
  dst[1] = p23;
}

/* `pix` is the block's first pixel. This and the next two are always
 * inlined, to be unrolled in doom_c2p_chunks and not in doom_c2p_one. */
static inline void __attribute__((always_inline)) doom_c2p_block(uint32_t *dst, const uint8_t *src,
                                                                 unsigned pix) {
  const unsigned y = pix / FB_CHUNKED_W;
  if (pix >= s_split_pix) {
    doom_c2p_block_bar(dst, src, y & 1u);
    return;
  }
  const uint8_t *const l0 = s_lut.pen[((y & 3u) << 2) | 0u];
  const uint8_t *const l1 = s_lut.pen[((y & 3u) << 2) | 1u];
  const uint8_t *const l2 = s_lut.pen[((y & 3u) << 2) | 2u];
  const uint8_t *const l3 = s_lut.pen[((y & 3u) << 2) | 3u];
  uint32_t p01 = 0, p23 = 0; /* (plane1 << 16) | plane0, (plane3 << 16) | plane2 */
  for (unsigned g = 0; g < 4u; g++) {
    uint32_t q = (uint32_t)l0[src[0]] | ((uint32_t)l1[src[1]] << 8) |
                 ((uint32_t)l2[src[2]] << 16) | ((uint32_t)l3[src[3]] << 24);
    src += 4;
    const unsigned sh = 12u - 4u * g;
    uint32_t n0 = (((q >> 0) & 0x01010101u) * 0x80402010u) >> 28;
    uint32_t n1 = (((q >> 1) & 0x01010101u) * 0x80402010u) >> 28;
    uint32_t n2 = (((q >> 2) & 0x01010101u) * 0x80402010u) >> 28;
    uint32_t n3 = (((q >> 3) & 0x01010101u) * 0x80402010u) >> 28;
    p01 |= (n0 << sh) | (n1 << (sh + 16u));
    p23 |= (n2 << sh) | (n3 << (sh + 16u));
  }
  dst[0] = p01;
  dst[1] = p23;
}

/* Blue-noise variant: pens chosen per pixel against the 32x32 tile.
 * `x` is the block's column (a multiple of 16), so the tile row slice
 * for these 16 pixels is contiguous: (x & 31) is 0 or 16. */
static inline void __attribute__((always_inline)) doom_c2p_block_bn(uint32_t *dst, const uint8_t *src,
                                                                    unsigned x, unsigned y) {
  const uint8_t *nz = &bluenoise[(y & (BLUENOISE_N - 1u)) * BLUENOISE_N + (x & (BLUENOISE_N - 1u))];
  uint32_t p01 = 0, p23 = 0;
  for (unsigned g = 0; g < 4u; g++) {
    uint32_t q = 0;
    for (unsigned i = 0; i < 4u; i++) {
      const uint16_t v = s_pair[src[i]];
      const uint32_t pen = ((v >> 8) > nz[i]) ? ((v >> 4) & 15u) : (v & 15u);
      q |= pen << (8u * i);
    }
    src += 4;
    nz += 4;
    const unsigned sh = 12u - 4u * g;
    uint32_t n0 = (((q >> 0) & 0x01010101u) * 0x80402010u) >> 28;
    uint32_t n1 = (((q >> 1) & 0x01010101u) * 0x80402010u) >> 28;
    uint32_t n2 = (((q >> 2) & 0x01010101u) * 0x80402010u) >> 28;
    uint32_t n3 = (((q >> 3) & 0x01010101u) * 0x80402010u) >> 28;
    p01 |= (n0 << sh) | (n1 << (sh + 16u));
    p23 |= (n2 << sh) | (n3 << (sh + 16u));
  }
  dst[0] = p01;
  dst[1] = p23;
}

static bool s_use_bn; /* latched per frame from s_dither */

#pragma GCC push_options
#pragma GCC optimize("Os")

/* Wait for the m68k's window and send the palette words with the frame:
 * the view's, the bar's, and the split flag. The m68k latches them as
 * it starts copying the frame, so they are shown with it. */
static void publish_begin(void) {
  fb_wait_blit_ack();
  if (s_mono) return;
  uint8_t *cart = (uint8_t *)fb_screen.framebuffer - CART_FRAMEBUFFER_OFFSET;
  palette_set(s_st_colors);
  if (s_split) {
    memcpy(cart + CART_HUD_PALETTE_OFFSET, s_hud.st, sizeof(s_hud.st));
  } else {
    memset(cart + CART_HUD_PALETTE_OFFSET, 0, sizeof(s_hud.st));
  }
  *(volatile uint16_t *)(cart + CART_SPLIT_OFFSET) = s_split ? CART_SPLIT_WORD : 0;
}

#pragma GCC pop_options

static inline void __attribute__((always_inline)) doom_c2p_block_any(uint32_t *dst, const uint8_t *src,
                                                                     unsigned pix) {
  if (s_use_bn && pix < s_split_pix) {
    doom_c2p_block_bn(dst, src, pix % FB_CHUNKED_W, pix / FB_CHUNKED_W);
  } else {
    doom_c2p_block(dst, src, pix);
  }
}

/* Chunk k: 96 pixels = 6 blocks; block b of chunk k starts at pixel
 * k*96 + b*16, on row (that / 320). Its 8 planar bytes land at
 * fb_cart_offset(k*48 + b*8).
 *
 * Last chunk first: that is the cart FB's order, which is the order the
 * m68k copies it in from the next VBL. Core 1's half starts at the cart
 * FB's first byte and stays ahead of the copy (a chunk in ~6 us against
 * the m68k's ~26), and Core 0's half is not reached until ~9 ms into
 * the copy, so a conversion only has to start before the VBL, not
 * finish by it. */
static void __attribute__((noinline)) __not_in_flash_func(doom_c2p_chunks)(unsigned k0, unsigned k1) {
  for (unsigned k = k1; k-- > k0;) {
    const unsigned pix0 = k * 96u;
    const uint32_t cart0 = fb_cart_offset(k * (uint32_t)CART_FB_CHUNK_BYTES);
    for (unsigned b = 0; b < 6u; b++) {
      const unsigned pix = pix0 + b * 16u;
      doom_c2p_block_any((uint32_t *)(s_cart_fb + cart0 + b * 8u),
                         fb_chunked_buffer + pix, pix);
    }
  }
}

/* One block, for the melt and the end of the picture: a third of the
 * size, in RAM and in flash, for a little less speed. */
#pragma GCC push_options
#pragma GCC optimize("Os")
static void __attribute__((noinline)) __not_in_flash_func(doom_c2p_one)(uint32_t *dst, const uint8_t *src,
                                                                        unsigned pix) {
  doom_c2p_block_any(dst, src, pix);
}
#pragma GCC pop_options

static void __not_in_flash_func(doom_c2p_bottom_job)(void *arg) {
  (void)arg;
  doom_c2p_chunks(CART_FB_CHUNK_COUNT / 2u, CART_FB_CHUNK_COUNT);
}

/* ST high res: 16 Doom pixels on row y -> the 32 output pixels they
 * cover in each of output rows 2y (*top) and 2y + 1 (*bot), each as a
 * uint32 of two screen words. The cart bus presents an RP halfword as
 * the m68k word at the same address, so the left word is the low half,
 * and a word's leftmost pixel is its bit 15: group g of four Doom
 * pixels lands in bits 15..8, 7..0, 31..24, 23..16 for g = 0..3.
 *
 * Not RAM-resident themselves: they are inlined into mono_rows, which
 * is, and the melt's copies stay in flash with it. RAM is the zone's. */
static inline void mono_block(uint32_t *top, uint32_t *bot, const uint8_t *src, unsigned y) {
  const uint16_t(*t)[256] = s_lut.mono[y & 1u];
  uint32_t a = 0, b = 0;
  for (unsigned g = 0; g < 4u; g++) {
    const uint32_t e = (uint32_t)t[0][src[0]] | t[1][src[1]] | t[2][src[2]] | t[3][src[3]];
    src += 4;
    const unsigned sh = (g ^ 1u) * 8u;
    a |= (e & 0xFFu) << sh;
    b |= (e >> 8) << sh;
  }
  *top = a;
  *bot = b;
}

/* Blue-noise variant, per output pixel against the tile. The block's 32
 * output pixels are one whole row of it, starting at column 0: word h
 * of each row is tile columns 16h..16h+15, Doom pixels 8h..8h+7. Kept
 * rolled; unrolled it was 1.5 KB of RAM. */
static inline void mono_block_bn(uint32_t *top, uint32_t *bot, const uint8_t *src, unsigned y) {
  const uint8_t *nt = &bluenoise[((2u * y) & (BLUENOISE_N - 1u)) * BLUENOISE_N];
  const uint8_t *nb = nt + BLUENOISE_N; /* 2y & 31 is even, so 2y + 1 is the next row */
  uint32_t a = 0, b = 0;
#pragma GCC unroll 1
  for (unsigned i = 0; i < 16u; i++) {
    const uint16_t l = s_pair[src[i]];
    const unsigned bit = 16u * (i >> 3) + 15u - 2u * (i & 7u); /* output pixel 2i */
    a |= ((uint32_t)(l <= nt[2u * i]) << bit) | ((uint32_t)(l <= nt[2u * i + 1u]) << (bit - 1u));
    b |= ((uint32_t)(l <= nb[2u * i]) << bit) | ((uint32_t)(l <= nb[2u * i + 1u]) << (bit - 1u));
  }
  *top = a;
  *bot = b;
}

static inline void mono_block_any(uint32_t *top, uint32_t *bot, const uint8_t *src, unsigned y) {
  if (s_use_bn) {
    mono_block_bn(top, bot, src, y);
  } else {
    mono_block(top, bot, src, y);
  }
}

/* Doom rows [y0, y1) into the cart FB: row y is output rows 2y and
 * 2y + 1, 80 bytes each, so 160y and 160y + 80 bytes into the image.
 * Every store is 4-byte aligned and so never straddles a 48-byte chunk.
 * One copy, shared by both cores. Bottom row first, the cart FB's
 * order (see doom_c2p_chunks). */
static void __attribute__((noinline)) __not_in_flash_func(mono_rows)(unsigned y0, unsigned y1) {
  for (unsigned y = y1; y-- > y0;) {
    const uint8_t *src = fb_chunked_buffer + y * FB_CHUNKED_W;
    for (unsigned x = 0; x < FB_CHUNKED_W; x += 16u, src += 16) {
      uint32_t top, bot;
      mono_block_any(&top, &bot, src, y);
      const uint32_t o = y * 160u + x / 4u;
      *(uint32_t *)(s_cart_fb + fb_cart_offset(o)) = top;
      *(uint32_t *)(s_cart_fb + fb_cart_offset(o + 80u)) = bot;
    }
  }
}

static void __not_in_flash_func(mono_bottom_job)(void *arg) {
  (void)arg;
  mono_rows(FB_CHUNKED_H / 2u, FB_CHUNKED_H);
}

#pragma GCC push_options
#pragma GCC optimize("Os")

void doom_video_publish(void) {
  if (fb_st_eight()) {
    /* 256 colours: the indices as they are, PLAYPAL as the palette. */
    s_convert_us = fb_eight_publish(s_pal8_dirty && s_have_playpal ? write_pal8 : NULL);
    if (s_have_playpal) s_pal8_dirty = false;
    goto published;
  }

  /* The ST says which it is long before the first frame; rebuilding on
   * a change here just means the LUT and the layout can never disagree. */
  if (fb_st_mono() != s_mono) rebuild();
  s_cart_fb = (uint8_t *)fb_screen.framebuffer;
  s_use_bn = (s_dither == DOOM_VIDEO_DITHER_BLUENOISE);

  /* The adaptive pens are this frame's: chosen before the wait, in the
   * game's time rather than the m68k's slack. With the split the view
   * and the bar each get their own. */
  s_split = false;
  if (!s_mono && s_have_playpal) {
    s_split = s_status_bar;
    const unsigned view_h = s_split ? SPLIT_ROW : FB_CHUNKED_H;
    if (adapt_update(&s_view, 0u, view_h, 0u, ADAPT_TRIES, dither_step()) || s_lut_dirty) {
      adapt_install_view();
      build_lut();
      s_lut_dirty = false;
    }
    if (s_split && (adapt_update(&s_hud, SPLIT_ROW, FB_CHUNKED_H, 0u, ADAPT_TRIES, bar_step()) || s_hud_dirty)) {
      build_hud_pens();
      s_hud_dirty = false;
    }
  }
  s_split_pix = s_split ? SPLIT_ROW * FB_CHUNKED_W : ~0u;

  /* The cart FB is written in place, so only in the m68k's post-blit
   * slack: wait for its ack, convert on both cores, mark ready. The
   * palette goes in the same window, so the m68k latches it with these
   * pixels (see rebuild). */
  publish_begin();
  const uint32_t t0 = time_us_32();

  if (s_mono) {
    fb_core1_dispatch(mono_bottom_job, NULL);
    mono_rows(0u, FB_CHUNKED_H / 2u);
  } else {
    fb_core1_dispatch(doom_c2p_bottom_job, NULL);
    doom_c2p_chunks(0u, CART_FB_CHUNK_COUNT / 2u);
    /* Tail: the last 64 pixels, natural order at the end of the FB. */
    for (unsigned b = 0; b < CART_FB_CHUNK_TAIL / 8u; b++) {
      const unsigned pix = 2u * CART_FB_CHUNK_COVERED + b * 16u;
      doom_c2p_one((uint32_t *)(s_cart_fb + CART_FB_CHUNK_COVERED + b * 8u), fb_chunked_buffer + pix, pix);
    }
  }
  fb_core1_wait();

  s_convert_us = time_us_32() - t0;
  fb_frame_done();

published:
#ifdef EMUMD
  /* emu/framedump.c: the frame and its page, for offline experiments. */
  extern void emu_frame_dump(const uint8_t *frame, const uint8_t *playpal);
  emu_frame_dump(fb_chunked_buffer, s_playpal);
#endif

#if defined(_DEBUG) && (_DEBUG != 0)
  /* Every 64 frames: the conversion time (must stay inside the m68k's
   * ~3 ms post-blit slack), the longest frame-to-frame interval, the
   * longest wait for the m68k's ack, and the audio interrupt's worst
   * cases -- enough to see where a stall comes from. */
  static uint32_t s_frames, s_last_us, s_frame_max_us;
  const uint32_t now = time_us_32();
  if (s_last_us && now - s_last_us > s_frame_max_us) s_frame_max_us = now - s_last_us;
  s_last_us = now;
  if ((++s_frames & 63u) == 0) {
    uint32_t fill_max, fills, cb_max, cbs;
    audio_debug_stats(&fill_max, &fills, &cb_max, &cbs);
    extern void md_prof_report(char *buf, int len);
    extern volatile uint32_t md_sound_dbg_starts, md_sound_dbg_max_playing;
    char prof[96], mode[24];
    md_prof_report(prof, sizeof(prof));
    if (fb_st_eight()) {
      snprintf(mode, sizeof(mode), "256 %urows", fb_eight_rows_per_vbl()); /* a part's rows a VBL */
    } else {
      snprintf(mode, sizeof(mode), "%s", doom_video_dither_name(s_dither));
    }
    DPRINTF("c2p %s %lu us | frame max %lu ms | ack wait max %lu us | audio core %d mode %d len %lu: cbs %lu, fills %lu, fill max %lu us, cb max %lu us, starts %lu, max playing %lu | max ms: %s\n",
            mode, (unsigned long)s_convert_us,
            (unsigned long)(s_frame_max_us / 1000u), (unsigned long)fb_debug_wait_max_us(),
            audio_vbl_timer_core(), (int)audio_get_mode(), (unsigned long)audio_get_fill_bytes(), (unsigned long)cbs,
            (unsigned long)fills, (unsigned long)fill_max, (unsigned long)cb_max,
            (unsigned long)md_sound_dbg_starts, (unsigned long)md_sound_dbg_max_playing, prof);
    md_sound_dbg_starts = md_sound_dbg_max_playing = 0;
    s_frame_max_us = 0;
  }
#endif
}

uint32_t doom_video_last_convert_us(void) { return s_convert_us; }

#pragma GCC pop_options

/* ------------------------------------------------------------------ */
/* Melt wipe                                                           */

/* Size, not speed: at the file's -O3 the compose below unrolled to 8 KB
 * of RAM-resident code and the debug build fell out of flash. A step
 * only touches the band of rows that are moving, so -Os is plenty. */
#pragma GCC push_options
#pragma GCC optimize("Os")

/* Doom's screen melt, done in place on the cart FB. There is no second
 * frame buffer to hold the picture being melted away, but the m68k only
 * ever reads the cart FB, so the last published frame is still sitting
 * there in planar form: that is the old picture. The new one is the
 * frame in fb_chunked_buffer, which nothing touches while the melt runs.
 *
 * Each step advances the 160 two-pixel columns by Doom's rules
 * (f_wipe.c's wipe_doMelt) and rewrites every plane word bottom-up. A
 * column that has scrolled past a row shows the new frame there, through
 * the usual LUT + c2p; otherwise its bits come from the same column
 * `delta` rows up in the cart FB, which bottom-up order guarantees still
 * hold the previous step's picture. Columns that moved by the same
 * amount are shifted together in one tight pass, so a step is a few
 * passes of two loads and two stores per row rather than a per-row sort. The old pixels keep the dither they
 * were given at their original rows, as a moving picture should. The two
 * cores take the left and right halves of the screen, so neither reads
 * a word the other writes. Rows nothing has moved in are left alone:
 * the untouched old picture early in the melt, and the fully revealed
 * new one late in it, so a step's work is the band in between (~1 ms;
 * rewriting everything measured 3.9 ms, past the m68k's slack). */

#define WIPE_COLS 160 /* two-pixel columns, as in the original */

/* Plain RAM, not the cart hole: the full-screen size grew the
 * renderer's visplane bitmap by 1,280 bytes and the hole had 832 left,
 * so these 640 moved out to make room. */
static int16_t s_wipe_y[WIPE_COLS];   /* Doom's y[]: < 0 waiting, 200 done */
static int16_t s_wipe_off[WIPE_COLS]; /* offset drawn by the last step  */
static uint32_t s_wipe_rand;
static uint32_t s_wipe_max_us;

static uint32_t wipe_random(void) {
  s_wipe_rand ^= s_wipe_rand << 13;
  s_wipe_rand ^= s_wipe_rand >> 17;
  s_wipe_rand ^= s_wipe_rand << 5;
  return s_wipe_rand;
}

/* A cart-FB cursor on one group that walks up a row at a time: a row is
 * 160 bytes = 3 chunks + 16, and the chunks run backwards in the cart FB,
 * so the row above is 3 chunks later minus 16 bytes, with a chunk
 * borrow. Rows 0..198 only: the last 32 bytes of row 199 are the m68k's
 * unreversed tail, which wipe_cart_off handles. */
typedef struct {
  uint32_t co; /* cart offset      */
  int r;       /* offset in chunk  */
} wipe_ptr_t;

/* fb_cart_offset(y * 160 + g * 8) without the divide: (y*160)/48 is
 * (y*10)/3, and a group's 8 bytes never straddle a chunk. */
static inline void wipe_ptr_init(wipe_ptr_t *p, unsigned y, unsigned g) {
  uint32_t k = (y * 10u * 0xAAABu) >> 17;
  uint32_t r = y * 160u - k * 48u + g * 8u; /* 0..184 */
  const uint32_t add = (r >= 48u) + (r >= 96u) + (r >= 144u);
  k += add;
  r -= add * 48u;
  p->co = (CART_FB_CHUNK_COUNT - 1u - k) * CART_FB_CHUNK_BYTES + r;
  p->r = (int)r;
}

static inline uint32_t wipe_cart_off(unsigned y, unsigned g) {
  const uint32_t o = y * 160u + g * 8u;
  if (o >= (uint32_t)CART_FB_CHUNK_COVERED) return o;
  wipe_ptr_t p;
  wipe_ptr_init(&p, y, g);
  return p.co;
}

static inline void wipe_ptr_up(wipe_ptr_t *p) {
  p->co += 3u * CART_FB_CHUNK_BYTES - 16u;
  p->r -= 16;
  if (p->r < 0) {
    p->r += CART_FB_CHUNK_BYTES;
    p->co += 2u * CART_FB_CHUNK_BYTES;
  }
}

static inline void wipe_rmw(uint32_t *dst, const uint32_t *src, uint32_t m) {
  dst[0] = (dst[0] & ~m) | (src[0] & m);
  dst[1] = (dst[1] & ~m) | (src[1] & m);
}

static void __not_in_flash_func(wipe_compose_groups)(unsigned g0, unsigned g1) {
  uint8_t *const fb = s_cart_fb;
  for (unsigned g = g0; g < g1; g++) {
    /* Per column: offset now, and how far it moved this step. Columns
     * that moved by the same amount form a class: one source row, one
     * mask, one pass. */
    int16_t on[8];
    int ymin_static = FB_CHUNKED_H; /* rows above were all-new last step too */
    int ymax = 0;
    unsigned nd = 0;
    int16_t dd[8], dlo[8];
    uint32_t dm[8];
    for (unsigned c = 0; c < 8u; c++) {
      int v = s_wipe_y[g * 8u + c];
      if (v < 0) v = 0;
      if (v > FB_CHUNKED_H) v = FB_CHUNKED_H;
      on[c] = (int16_t)v;
      if (v > ymax) ymax = v;
      const int prev = s_wipe_off[g * 8u + c];
      if (prev < ymin_static) ymin_static = prev;
      const int16_t d = (int16_t)(v - prev);
      if (!d) continue; /* still, or already gone: nothing to move */
      const uint32_t m = 3u << (14u - 2u * c);
      unsigned j;
      for (j = 0; j < nd; j++) {
        if (dd[j] == d) {
          dm[j] |= m;
          if (v < dlo[j]) dlo[j] = (int16_t)v;
          break;
        }
      }
      if (j == nd) {
        dd[nd] = d;
        dm[nd] = m;
        dlo[nd] = (int16_t)v;
        nd++;
      }
    }
    if (!nd) continue; /* nothing in this group changed */

    /* The old picture: each class shifts down by its delta, bottom-up,
     * from row 199 to the top of its highest column. Rows above a
     * column's own offset get stale bits here; the new pass below
     * overwrites them. */
    for (unsigned j = 0; j < nd; j++) {
      const uint32_t m = dm[j] * 0x10001u;
      const int d = dd[j];
      int y = FB_CHUNKED_H - 1;
      if (dlo[j] > y) continue;
      wipe_rmw((uint32_t *)(fb + wipe_cart_off((unsigned)y, g)),
               (const uint32_t *)(fb + wipe_cart_off((unsigned)(y - d), g)), m);
      if (--y < dlo[j]) continue;
      wipe_ptr_t pd, ps;
      wipe_ptr_init(&pd, (unsigned)y, g);
      wipe_ptr_init(&ps, (unsigned)(y - d), g);
      for (;;) {
        wipe_rmw((uint32_t *)(fb + pd.co), (const uint32_t *)(fb + ps.co), m);
        if (--y < dlo[j]) break;
        wipe_ptr_up(&pd);
        wipe_ptr_up(&ps);
      }
    }

    /* The new picture: rows some column has revealed, down to the ones
     * that were fully revealed last step and need no repaint. */
    for (int y = ymax - 1; y >= ymin_static; y--) {
      uint32_t mnew = 0;
      for (unsigned c = 0; c < 8u; c++) {
        if (on[c] > y) mnew |= (3u << (14u - 2u * c)) * 0x10001u;
      }
      uint32_t t[2];
      const unsigned pix = (unsigned)y * FB_CHUNKED_W + g * 16u;
      doom_c2p_one(t, fb_chunked_buffer + pix, pix);
      uint32_t *dst = (uint32_t *)(fb + wipe_cart_off((unsigned)y, g));
      if (mnew == 0xFFFFFFFFu) {
        dst[0] = t[0];
        dst[1] = t[1];
      } else {
        wipe_rmw(dst, t, mnew);
      }
    }
    for (unsigned c = 0; c < 8u; c++) s_wipe_off[g * 8u + c] = on[c];
  }
}

/* The melt in ST high res: the same columns, rules and bottom-up order
 * on the mono layout. A group is still 16 Doom pixels -- 8 columns -- but
 * now 32 output pixels, one uint32 of two screen words per output row; a
 * column is four output bits wide and moves two output rows for every
 * row of Doom's. Left in flash: it only runs during the melt, and the
 * arithmetic is simple enough to be well inside the slack from there. */
#define WIPE_MONO_H (2 * FB_CHUNKED_H)

static uint32_t wipe_mono_mask(unsigned c) {
  return (c < 4u) ? (0xF000u >> (4u * c)) : (0xF0000000u >> (4u * (c - 4u)));
}

static inline uint32_t *wipe_mono_word(uint8_t *fb, int yy, unsigned g) {
  return (uint32_t *)(fb + fb_cart_offset((uint32_t)yy * 80u + g * 4u));
}

static void wipe_compose_mono(unsigned g0, unsigned g1) {
  uint8_t *const fb = s_cart_fb;
  for (unsigned g = g0; g < g1; g++) {
    /* As wipe_compose_groups, in output rows. */
    int16_t on[8];
    int ymin_static = WIPE_MONO_H;
    int ymax = 0;
    unsigned nd = 0;
    int16_t dd[8], dlo[8];
    uint32_t dm[8];
    for (unsigned c = 0; c < 8u; c++) {
      int v = s_wipe_y[g * 8u + c];
      if (v < 0) v = 0;
      if (v > FB_CHUNKED_H) v = FB_CHUNKED_H;
      v *= 2;
      on[c] = (int16_t)v;
      if (v > ymax) ymax = v;
      const int prev = 2 * s_wipe_off[g * 8u + c];
      if (prev < ymin_static) ymin_static = prev;
      const int16_t d = (int16_t)(v - prev);
      if (!d) continue;
      const uint32_t m = wipe_mono_mask(c);
      unsigned j;
      for (j = 0; j < nd; j++) {
        if (dd[j] == d) {
          dm[j] |= m;
          if (v < dlo[j]) dlo[j] = (int16_t)v;
          break;
        }
      }
      if (j == nd) {
        dd[nd] = d;
        dm[nd] = m;
        dlo[nd] = (int16_t)v;
        nd++;
      }
    }
    if (!nd) continue;

    for (unsigned j = 0; j < nd; j++) {
      const uint32_t m = dm[j];
      for (int y = WIPE_MONO_H - 1; y >= dlo[j]; y--) {
        uint32_t *dst = wipe_mono_word(fb, y, g);
        *dst = (*dst & ~m) | (*wipe_mono_word(fb, y - dd[j], g) & m);
      }
    }

    for (int y = ymax - 1; y >= ymin_static; y--) {
      uint32_t mnew = 0;
      for (unsigned c = 0; c < 8u; c++) {
        if (on[c] > y) mnew |= wipe_mono_mask(c);
      }
      uint32_t top, bot;
      const unsigned sy = (unsigned)y >> 1;
      mono_block_any(&top, &bot, fb_chunked_buffer + sy * FB_CHUNKED_W + g * 16u, sy);
      const uint32_t t = (y & 1) ? bot : top;
      uint32_t *dst = wipe_mono_word(fb, y, g);
      *dst = (*dst & ~mnew) | (t & mnew);
    }
    for (unsigned c = 0; c < 8u; c++) s_wipe_off[g * 8u + c] = (int16_t)(on[c] / 2);
  }
}

/* The old frame's status bar, drawn in the bar's own pens, into the
 * melt's: every pixel of rows SPLIT_ROW..199 through s_remap, in place.
 * Once, in the first step's window, with the palette that needs it. */
static uint8_t s_remap[16];
static bool s_melt_remap;

static void __attribute__((noinline)) build_remap(void) {
  pens_t pens;
  pens_set(&pens, (const uint8_t(*)[3])s_view.rgb);
  for (unsigned k = 0; k < 16u; k++) {
    mix_t m;
    mix_solve(&pens, s_hud.rgb[k], 0, false, &m);
    s_remap[k] = pens.id[m.p[0]];
  }
}

static void remap_bar(void) {
  for (unsigned y = SPLIT_ROW; y < FB_CHUNKED_H; y++) {
    for (unsigned g = 0; g < FB_CHUNKED_W / 16u; g++) {
      uint16_t *w = (uint16_t *)(s_cart_fb + wipe_cart_off(y, g)); /* planes 0..3 */
      uint16_t out[4] = {0, 0, 0, 0};
      for (unsigned bit = 0; bit < 16u; bit++) {
        unsigned pen = 0;
        for (unsigned pl = 0; pl < 4u; pl++) pen |= ((w[pl] >> bit) & 1u) << pl;
        pen = s_remap[pen];
        for (unsigned pl = 0; pl < 4u; pl++) out[pl] |= (uint16_t)(((pen >> pl) & 1u) << bit);
      }
      memcpy(w, out, sizeof(out));
    }
  }
}

/* The pens the old frame's view is drawn in, a bit each. */
static uint16_t wipe_pens_used(void) {
  uint16_t used = 0;
  for (unsigned y = 0; y < (s_split ? SPLIT_ROW : FB_CHUNKED_H); y++) {
    for (unsigned g = 0; g < FB_CHUNKED_W / 16u; g++) {
      const uint16_t *w = (const uint16_t *)(s_cart_fb + wipe_cart_off(y, g)); /* planes 0..3 */
      for (unsigned k = 0; k < 16u; k++) {
        unsigned in = 0xFFFFu; /* the pixels in pen k */
        for (unsigned pl = 0; pl < 4u; pl++) in &= (k >> pl) & 1u ? w[pl] : ~(unsigned)w[pl];
        if (in) used |= (uint16_t)(1u << k);
      }
    }
  }
  return used;
}

static void __not_in_flash_func(wipe_right_job)(void *arg) {
  (void)arg;
  if (s_mono) {
    wipe_compose_mono(10u, 20u);
  } else {
    wipe_compose_groups(10u, 20u);
  }
}

/* Doom's columns at the start: a random walk from up to 15 tics' wait. */
static void wipe_start_columns(void) {
  s_wipe_rand = time_us_32() | 1u;
  s_wipe_y[0] = -(int16_t)(wipe_random() % 16u);
  for (unsigned i = 1; i < WIPE_COLS; i++) {
    int v = s_wipe_y[i - 1] + (int)(wipe_random() % 3u) - 1;
    if (v > 0) v = 0;
    else if (v == -16) v = -15;
    s_wipe_y[i] = (int16_t)v;
  }
  s_wipe_max_us = 0;
}

/* Doom's columns `tics` tics on; true once every one is at the bottom. */
static bool wipe_advance(int tics) {
  bool done = true;
  while (tics-- > 0) {
    for (unsigned i = 0; i < WIPE_COLS; i++) {
      int y = s_wipe_y[i];
      if (y < 0) {
        y++;
        done = false;
      } else if (y < FB_CHUNKED_H) {
        int dy = (y < 16) ? y + 1 : 8;
        if (y + dy >= FB_CHUNKED_H) dy = FB_CHUNKED_H - y;
        y += dy;
        done = false;
      }
      s_wipe_y[i] = (int16_t)y;
    }
  }
  return done;
}

/* 256 colours: the ST melts its old picture into the new frame, which
 * goes to it first (fb_eight_melt_begin); each step here sends it the
 * columns' heights. */
static unsigned s_wipe_steps;

static bool wipe_step_eight(int tics) {
  const bool done = wipe_advance(tics);
  const uint32_t t0 = time_us_32();
  fb_eight_melt_step(s_wipe_y); /* waits for the step before to be copied */
  const uint32_t us = time_us_32() - t0;
  if (us > s_wipe_max_us) s_wipe_max_us = us;
  s_wipe_steps++;
  if (done) {
    DPRINTF("melt done, %u steps, step max %lu us\n", s_wipe_steps, (unsigned long)s_wipe_max_us);
  }
  return done;
}

void doom_video_wipe_begin(void) {
  if (fb_st_eight()) {
    wipe_start_columns();
    s_wipe_steps = 0;
    fb_eight_melt_begin(s_pal8_dirty && s_have_playpal ? write_pal8 : NULL);
    if (s_have_playpal) s_pal8_dirty = false;
    return;
  }

  /* One palette serves both pictures, and the whole screen. The old
   * one is in the cart FB as pens, so the view pens it uses keep their
   * colours for the melt, and the others are chosen for the new frame. With all 16 in use the new frame is drawn
   * in the old one's; the next frame after the melt chooses its own.
   * If the old frame had the split, its bar is in the bar's pens: each
   * is mapped to the nearest of the melt's at the first step. */
  if (!s_mono && s_have_playpal) {
    const uint16_t frozen = s_view.lvl_max ? wipe_pens_used() : 0u;
    adapt_update(&s_view, 0u, FB_CHUNKED_H, frozen, ADAPT_COLD_TRIES, dither_step());
    adapt_install_view();
    build_lut();
    s_lut_dirty = false;
    s_melt_remap = s_split;
    if (s_split) build_remap();
    s_split = false;
    s_split_pix = ~0u;
  }

  wipe_start_columns();
  memset(s_wipe_off, 0, sizeof(s_wipe_off));
}

bool doom_video_wipe_step(int tics) {
  if (fb_st_eight()) return wipe_step_eight(tics);
  const bool done = wipe_advance(tics);

  s_cart_fb = (uint8_t *)fb_screen.framebuffer;
  s_use_bn = (s_dither == DOOM_VIDEO_DITHER_BLUENOISE);
  publish_begin();
  const uint32_t t0 = time_us_32();
  if (s_melt_remap) {
    remap_bar();
    s_melt_remap = false;
  }
  fb_core1_dispatch(wipe_right_job, NULL);
  if (s_mono) {
    wipe_compose_mono(0u, 10u);
  } else {
    wipe_compose_groups(0u, 10u);
  }
  fb_core1_wait();
  const uint32_t us = time_us_32() - t0;
  if (us > s_wipe_max_us) s_wipe_max_us = us;
  fb_frame_done();

  if (done) DPRINTF("melt done, step max %lu us\n", (unsigned long)s_wipe_max_us);
  return done;
}

#pragma GCC pop_options
