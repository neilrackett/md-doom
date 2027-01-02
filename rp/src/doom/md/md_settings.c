/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: md_settings.c
 * Description: The settings box. See md_settings.h.
 *
 * It is laid out as MD/Lynx's and MD/MegaDrive's menus are, like a
 * MiSTer's on-screen display, and drawn in the frame's own 256 colours
 * with the firmware's font, after everything else in the frame: it needs
 * no memory of its own and looks the same on every screen. Keys can come
 * in the middle of a frame (the renderer polls for them), so they only
 * change what the next call to MD_SettingsDraw() will show.
 */

#include "md_settings.h"

#include <stdio.h>
#include <string.h>

#include "doomtype.h"
#include "m_controls.h"
#if RAVEN
#include "raven/hx_c.h"
#else
#include "doom/m_menu.h"
#endif

#include "aconfig.h"
#include "audio.h"
#include "doom_video.h"
#include "emul.h"
#include "fb.h"
#include "fb_chunked.h"
#include "fb_font.h"
#include "pico/time.h"

/* Black and the lightest colour of the game's palette, and the two of its
 * small font, as the hint's star is in them. */
#define PAPER 0
#if HEXEN
#define INK 255
#elif HERETIC
#define INK 35
#elif STRIFE
#define INK 255
#define STAR 227
#define STAR_EDGE 75
#else
#define INK 4
#define STAR 179
#define STAR_EDGE 191
#endif

/* In the middle of the smallest view, clear of every game's status bar,
 * which has a palette of its own in 16 colours (CART_SPLIT_LINE). */
#define CELL 8
#define ROWS 13
#define PAD 4
#define BOX_W (30 * CELL)
#define BOX_H (ROWS * CELL + 2 * PAD)
#define BOX_X ((FB_CHUNKED_W - BOX_W) / 2)
#define BOX_Y 24
#define STRIP_W (2 * CELL)
#define LIST_X (BOX_X + STRIP_W)
#define LIST_W (BOX_W - STRIP_W)
#define TEXT_X (LIST_X + CELL)
#define TEXT_R (BOX_X + BOX_W - CELL)
#define ROW_Y(i) (BOX_Y + PAD + (i) * CELL)
/* The list's rows are further apart than the about page's lines, and
 * there is a gap above the settings. */
#define ITEM_H 12

/* In MD/Lynx's and MD/MegaDrive's order, but for ABOUT, which they have
 * second. */
enum {
  ITEM_ABOUT,
  ITEM_QUIT,
  ITEM_AUTO_START,
  ITEM_TIMINGS,
  ITEM_DITHER,
  ITEM_STATUS_BAR,
  ITEM_TT_SPEAKER,
  ITEM_COUNT
};

static const char *const s_labels[ITEM_COUNT] = {
    "ABOUT", "QUIT", "AUTO START", "TIMINGS", "DITHER", "STATUS BAR", "TT SPEAKER"};

static enum { SHUT, LIST, ABOUT } s_page;
static bool s_over_menu;
static uint8_t s_item;

bool md_show_timings;

#ifdef STAR
static int16_t s_star_x;
#endif

/* ---- drawing ---- */

static void fill(int x, int y, int w, int h, uint8_t colour) {
  for (; h > 0; h--, y++) memset(fb_chunked_buffer + y * FB_CHUNKED_W + x, colour, w);
}

static void text(int x, int y, uint8_t colour, const char *s) {
  font_draw(x, y, colour, s, 1, FB_CHUNKED_W);
}

static void centred(int row, const char *s) {
  text(LIST_X + (LIST_W - CELL * (int)strlen(s)) / 2, ROW_Y(row), INK, s);
}

static const char *on_off(bool on) { return on ? "ON" : "OFF"; }

/* ---- the list ---- */

/* Not every item is there on every machine. */
static bool shown(int item) {
  if (item == ITEM_DITHER) return !doom_video_eight();
  if (item == ITEM_TT_SPEAKER) return audio_has_tt_speaker();
  return true;
}

static const char *value_of(int item) {
  switch (item) {
    case ITEM_DITHER: return doom_video_dither_name(I_MD_GetDither());
    case ITEM_STATUS_BAR: return on_off(screenblocks < 11);
    case ITEM_TIMINGS: return on_off(md_show_timings);
    case ITEM_TT_SPEAKER: return on_off(audio_get_tt_speaker());
    case ITEM_AUTO_START: return on_off(emul_get_auto_start());
    case ITEM_ABOUT: return RELEASE_VERSION;
    default: return "";
  }
}

static void move(int dir) {
  do {
    s_item = (uint8_t)((s_item + ITEM_COUNT + dir) % ITEM_COUNT);
  } while (!shown(s_item));
}

static enum md_settings_did change(int dir) {
  switch (s_item) {
    case ITEM_DITHER: I_MD_StepDither(dir); return MD_SETTINGS_CHANGED;
    case ITEM_STATUS_BAR: return MD_SETTINGS_RESIZE;
    case ITEM_TIMINGS: md_show_timings = !md_show_timings; break;
    case ITEM_TT_SPEAKER: audio_set_tt_speaker(!audio_get_tt_speaker()); break;
    case ITEM_AUTO_START: emul_set_auto_start(!emul_get_auto_start()); break;
    default: return MD_SETTINGS_NOTHING;
  }
  I_MD_SaveSettings();
  return MD_SETTINGS_CHANGED;
}

void MD_SettingsOpen(bool over_menu) {
  s_over_menu = over_menu;
  s_page = LIST;
  s_item = ITEM_DITHER; /* or the next: the picture's settings */
  if (!shown(s_item)) move(1);
}

bool MD_SettingsUp(void) { return s_page != SHUT; }

enum md_settings_did MD_SettingsKey(int key) {
  if (s_page == ABOUT) {
    s_page = LIST;
    return MD_SETTINGS_CHOSE;
  }
  if (key == key_menu_up || key == key_menu_down) {
    move(key == key_menu_up ? -1 : 1);
    return MD_SETTINGS_MOVED;
  }
  if (key == key_menu_left || key == key_menu_right) return change(key == key_menu_left ? -1 : 1);
  if (key == key_menu_forward) {
    if (s_item == ITEM_ABOUT) {
      s_page = ABOUT;
      return MD_SETTINGS_CHOSE;
    }
    if (s_item == ITEM_QUIT) {
      s_page = SHUT;
      return MD_SETTINGS_QUIT;
    }
    return change(1);
  }
  if (key == key_menu_activate || key == key_menu_back || key == MD_KEY_SETTINGS) {
    s_page = SHUT;
    return s_over_menu ? MD_SETTINGS_CLOSED : MD_SETTINGS_LEFT;
  }
  return MD_SETTINGS_NOTHING;
}

/* ---- a frame ---- */

static void draw_box(void) {
  static const char title[] = "MD/" GAME_NAME;
  const int len = (int)(sizeof(title) - 1) * CELL;

  fill(BOX_X, BOX_Y, STRIP_W, BOX_H, INK);
  fill(LIST_X, BOX_Y, LIST_W, BOX_H, PAPER);
  font_draw(BOX_X + (STRIP_W - CELL) / 2, BOX_Y + (BOX_H + len) / 2 - 1, PAPER, title, -FB_CHUNKED_W, 1);
}

static void draw_list(void) {
  int y = BOX_Y + PAD;
  for (int i = 0; i < ITEM_COUNT; i++) {
    if (!shown(i)) continue;
    if (i == ITEM_AUTO_START) y += ITEM_H;
    uint8_t pen = INK;
    if (i == s_item) {
      fill(LIST_X, y, LIST_W, ITEM_H, INK);
      pen = PAPER;
    }
    const char *const value = value_of(i);
    const int text_y = y + (ITEM_H - CELL) / 2;
    text(TEXT_X, text_y, pen, s_labels[i]);
    text(TEXT_R - CELL * (int)strlen(value), text_y, pen, value);
    y += ITEM_H;
  }
}

static void draw_about(void) {
  static const char *const lines[] = {
      "MD/" GAME_NAME " " RELEASE_VERSION,
      "neilrackett.com",
      "",
#if HEXEN
      "HEXEN BY RAVEN SOFTWARE",
#elif HERETIC
      "HERETIC BY RAVEN SOFTWARE",
#elif STRIFE
      "STRIFE BY ROGUE & VELOCITY",
#else
      "DOOM BY ID SOFTWARE",
#endif
      "BASED ON RP2040-DOOM",
      "BY GRAHAM SANDERSON",
      "AND CHOCOLATE DOOM",
      "",
  };
  int row = 0;
  for (; row < (int)(sizeof(lines) / sizeof(lines[0])); row++) centred(row, lines[row]);
  centred(row++, audio_get_mode() == AUDIO_MODE_DMA ? "SOUND: STE DMA" : "SOUND: YM2149");
  centred(row, doom_video_eight() ? "SCREEN: 256 COLOURS" : fb_st_mono() ? "SCREEN: MONO" : "SCREEN: 16 COLOURS");
  centred(ROWS - 1, "PRESS ANY KEY");
}

/* Frames drawn in the last whole second, in the top right corner. */
static void draw_timings(void) {
  static uint32_t s_since_us;
  static uint8_t s_frames, s_rate;
  const uint32_t now = time_us_32();

  s_frames++;
  if (now - s_since_us >= 1000000u) {
    const uint32_t ms = (now - s_since_us) / 1000u;
    s_rate = (uint8_t)((s_frames * 1000u + ms / 2u) / ms);
    s_since_us = now;
    s_frames = 0;
  }
  if (!md_show_timings) return;
  char s[8];
  const int x = FB_CHUNKED_W - CELL * snprintf(s, sizeof(s), "%02u FPS", s_rate);
  fill(x, 0, FB_CHUNKED_W - x, CELL + 1, PAPER);
  text(x, 0, INK, s);
}

#ifdef STAR
void MD_SettingsStar(int x) { s_star_x = (int16_t)x; }
#endif

void MD_SettingsDraw(void) {
#ifdef STAR
  if (s_star_x) {
    text(s_star_x + 1, MD_SETTINGS_HINT_Y, STAR_EDGE, "*");
    text(s_star_x, MD_SETTINGS_HINT_Y - 1, STAR, "*");
    s_star_x = 0;
  }
#endif
  draw_timings();
  if (s_page == SHUT) return;
  draw_box();
  if (s_page == ABOUT) draw_about();
  else draw_list();
}
