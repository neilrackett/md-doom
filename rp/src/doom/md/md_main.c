/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: md_main.c
 * Description: Where the framework hands over to Doom, and the level
 *              pack swap the engine calls at the start of every map.
 *
 * The game data is not one WHX but one per level (see pack.h and
 * tools/levelpack.py). At boot the E1M1 pack is programmed into flash
 * unless it is already there, then D_DoomMain runs against it. When
 * P_SetupLevel is entered for a different map, I_MD_LoadLevelPack
 * programs that map's pack and re-points everything the engine had
 * resolved against the old one: the WAD directory, the texture / flat
 * / sprite / colormap tables, the sound lump numbers, the shared vpatch
 * palettes and the PLAYPAL page.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#if RAVEN
#include "raven/hx_c.h"
#else
#include "doom/doomstat.h"
#include "doom/m_menu.h"
#include "doom/r_data.h"
#include "doom/s_sound.h"
#include "doom/sounds.h"
#endif
#include "doomtype.h"
#include "i_system.h"
#include "md_logo.h"
#include "md_settings.h"
#include "v_video.h"
#include "w_wad.h"
#include "whddata.h"

#include "aconfig.h"
#include "audio.h"
/* the 1-bit backdrop, defined here and only here */
#if HERETIC
#include "bg_mono_heretic.h"
#elif HEXEN
#include "bg_mono_hexen.h"
#elif STRIFE
#include "bg_mono_strife.h"
#else
#include "bg_mono.h"
#endif
#include "debug.h"
#include "doom_video.h"
#include "emul.h"
#include "fb.h"
#include "fb_chunked.h"
#include "fb_font.h"
#include "pack.h"
#include "settings/settings.h"

#if !RAVEN
extern void D_DoomMain(void);
#endif
extern void I_Init(void);
extern void I_MD_PackChanged(void);
extern void I_MD_SoundStopAll(void);
extern void V_ResetSharedPalettes(void);

static uint8_t s_boot_pal[768];

/* The map the pack in flash was built for, e.g. "E1M1"; empty if unknown.
 * MD/Hexen has one for each class ("MAP01F"), and it and MD/Heretic have
 * "TITLE", their first. */
static char s_pack_map[8];
#define FIRST_PACK (RAVEN ? "TITLE" : "E1M1")
static const char *s_folder = GAME_FOLDER; /* the app config's FOLDER, from emul.c */

/* whd_gen names the WHX after its source WAD, so a pack built by
 * tools/levelpack.py announces its map in the header. */
static void read_pack_map(void) {
  s_pack_map[0] = '\0';
  if (!pack_present()) return;
  const whdheader_t *h = (const whdheader_t *)(pack_base() + 12);
  size_t n = 0;
  while (n < sizeof(s_pack_map) - 1 && h->name[n] > '.') n++;
  memcpy(s_pack_map, h->name, n);
  s_pack_map[n] = '\0';
}

/* The firmware's own screens: the logo and credit from desc/bg-mono.png
 * (bg-mono-hexen.png, bg-mono-heretic.png, bg-mono-strife.png)
 * with a message in the clear band between them (rows 81..194). PLAYPAL
 * index 4 is white and 0 black in Doom's palette (and in the boot palette
 * below), and the LUT maps them to the nearest pens. */
#define PEN_BLACK 0
#define PEN_WHITE 4
#define BAND_TOP 100

static void draw_backdrop(void) {
  const uint8_t *src = bg_mono;
  uint8_t *dst = fb_chunked_buffer;
  for (int i = 0; i < FB_CHUNKED_SIZE / 8; i++) {
    const uint8_t b = *src++;
    for (int k = 7; k >= 0; k--) {
      *dst++ = (b >> k) & 1u ? PEN_WHITE : PEN_BLACK;
    }
  }
  font_set_font(&font8x8);
  font_set_color(PEN_WHITE);
  font_set_border(0, 0);
  font_align(FONT_ALIGN_CENTER);
}

/* Set by program_pack: the level's song is not on the card, though this
 * machine would play it, so the loading screen suggests the download. */
static bool s_music_missing;

static void loading_screen(const char *map, uint32_t done, uint32_t total) {
  char line[24];
  draw_backdrop();
  /* One string per line: centred alignment centres each font_print call. */
  snprintf(line, sizeof(line), "LOADING %s", map);
  font_move(160, BAND_TOP);
  font_print(line);
  if (total) {
    const int w = (int)((uint64_t)done * (FB_CHUNKED_W - 40) / total);
    for (int y = BAND_TOP + 16; y < BAND_TOP + 22; y++) {
      memset(fb_chunked_buffer + y * FB_CHUNKED_W + 20, PEN_WHITE, (size_t)w);
    }
  }
  if (s_music_missing) {
    font_move(160, BAND_TOP + 36);
    font_print("Download latest level pack");
    font_move(160, BAND_TOP + 48);
    font_print("to add music");
  }
  doom_video_publish();
}

/* A level pack is not on the card: say where to get them and stay put.
 * The ST keeps the screen; the cartridge idles. */
static void __attribute__((noreturn)) missing_pack_screen(const char *map) {
  char line[32];
  draw_backdrop();
  snprintf(line, sizeof(line), "%s.WHX NOT FOUND", map);
  font_move(160, BAND_TOP);
  font_print(line);
  font_move(160, BAND_TOP + 24);
  font_print("Download the level packs from");
  font_move(160, BAND_TOP + 36);
  font_print("neilrackett.com/atarist");
  font_move(160, BAND_TOP + 48);
  font_print("and copy them to the " GAME_NAME " folder");
  font_move(160, BAND_TOP + 60);
  font_print("on your SD card");
  doom_video_publish();
  for (;;) {
    fb_pump_rom3();
    sleep_ms(20);
  }
}

static const char *s_loading_map;
static void progress(uint32_t done, uint32_t total) {
  if (MD_LogoUp()) MD_LogoTick();
  else if (done) loading_screen(s_loading_map, done, total);
}

static void program_pack(const char *map) {
  char path[96];
  snprintf(path, sizeof(path), "%s/%s.whx", s_folder, map);
  s_loading_map = map;
  extern bool I_MD_MusicFileMissing(const char *map);
#if RAVEN /* a map's own is only known from its pack */
  s_music_missing = I_MD_MusicFileMissing(TITLE_SONG);
#else
  s_music_missing = I_MD_MusicFileMissing(map);
#endif
  if (!MD_LogoUp()) loading_screen(map, 0, 0);

  /* Silence for the duration, and not only for quiet's sake. The mixer
   * reads its samples straight out of the pack window over XIP, and
   * that window is about to be erased; it also runs from an interrupt
   * on Core 1, which pack_load parks around every flash call. Stopping
   * the timer takes it out of the picture entirely, and it zeroes the
   * cart audio buffer on the way out, so the ST plays silence rather
   * than looping whatever was left in there -- the erase alone holds
   * the refill off for about a second, which is a second of buzz. */
  const int audio_core = audio_vbl_timer_core();
  audio_stop_vbl_timer();

  if (!pack_load(path, progress)) {
    DPRINTF("cannot load %s\n", path);
    missing_pack_screen(map); /* never returns; leave the sound off */
  }
  read_pack_map();

  if (audio_core >= 0) audio_start_vbl_timer(audio_core);
}

/* Puts another pack in flash. False if it is the one that is there. */
static bool load_pack(const char *map) {
  if (strcmp(map, s_pack_map) == 0) return false;

  DPRINTF("level pack: %s -> %s\n", s_pack_map, map);
  I_MD_SoundStopAll();
  /* The intermission's song too, and silenced before Core 1 is held
   * still for the programming; S_Start starts the level's after. */
#if RAVEN
  extern void I_StopSong(void);
  I_StopSong();
#else
  S_StopMusic();
#endif
  extern void I_MD_MusicWaitSilent(void);
  I_MD_MusicWaitSilent();
  doom_video_set_playpal(s_boot_pal); /* plain black and white for the loading screen */
  program_pack(map);
  W_AddFile("");
  I_MD_PackChanged();
  return true;
}

#if RAVEN
/* MD/Hexen: the game does its share of what comes after, once the level
 * that was in the old pack is out of the zone. */
void I_HX_LoadLevelPack(const char *name) { load_pack(name); }

void I_HX_LoadTitlePack(void) { load_pack(FIRST_PACK); }

const char *I_HX_Folder(void) { return s_folder; }
#else
void I_MD_LoadLevelPack(int ep, int mp) {
  char map[8];
  snprintf(map, sizeof(map), "E%dM%d", ep, mp);
  if (!load_pack(map)) return;

  /* Re-point everything resolved against the previous pack. */
  R_InitData();
  /* F_SKY1 was numbered against the pack that has just gone; see
   * G_MD_ResolveSkyFlat. */
  extern void G_MD_ResolveSkyFlat(void);
  G_MD_ResolveSkyFlat();
  for (int i = 1; i < NUMSFX; i++) {
    sfx_mut(&S_sfx[i])->lumpnum = -1;
  }
  V_ResetSharedPalettes();
}
#endif

void doomgame_start(const char *folder) {
  if (folder && folder[0]) s_folder = folder;
  extern void I_MD_MusicSetFolder(const char *folder);
  I_MD_MusicSetFolder(s_folder); /* the songs live beside the packs */
#if RAVEN
  extern void I_MD_SoundOpen(const char *folder);
  I_MD_SoundOpen(s_folder);
#endif

  /* Until the engine installs PLAYPAL, give the reducer a palette that
   * makes the firmware's screens legible: 0 black, 1..15 white, then
   * greys. Reinstalled around every pack swap too, so a loading screen is
   * never drawn through whatever tint the game happened to be showing. */
  for (int i = 0; i < 256; i++) {
    const uint8_t v = (i == 0) ? 0 : (i < 16) ? 255 : (uint8_t)i;
    s_boot_pal[3 * i] = s_boot_pal[3 * i + 1] = s_boot_pal[3 * i + 2] = v;
  }
  doom_video_init();
  doom_video_set_playpal(s_boot_pal);

  /* Under the logo from here until the game's first frame (MD_LogoFinish,
   * in I_InitGraphics). Any key ends it, so Esc has to be the game's. */
  I_Init();
  MD_LogoStart();

  /* Boot into E1M1. If flash still holds it from last time, skip the
   * (several seconds of) programming. */
  read_pack_map();
  if (strcmp(s_pack_map, FIRST_PACK) != 0) {
    program_pack(FIRST_PACK);
  }

  /* The settings chosen last time. The size has to be in before R_Init,
   * which sizes the view from it. AUTO START is emul.c's. */
  {
    md_show_timings = aconfig_getBool(ACONFIG_PARAM_TIMINGS);
    audio_set_tt_speaker(aconfig_getBool(ACONFIG_PARAM_TT_SPEAKER));
    SettingsConfigEntry *e = settings_find_entry(aconfig_getContext(), ACONFIG_PARAM_DITHER);
    int v = e ? atoi(e->value) : (int)DOOM_VIDEO_DITHER_BAYER4;
    if (v >= 0 && v < (int)DOOM_VIDEO_DITHER_COUNT) doom_video_set_dither((doom_video_dither_t)v);
    e = settings_find_entry(aconfig_getContext(), ACONFIG_PARAM_SCRNSIZE);
    v = e ? atoi(e->value) : 10;
    screenblocks = (v >= 11) ? 11 : 10;
  }

  DPRINTF("D_DoomMain\n");
#if RAVEN
  HX_Main();
#else
  D_DoomMain(); /* never returns */
#endif
}

/* Remember the settings across sessions. The keys are seen from the input
 * poll, which the renderer also runs mid-frame while Core 1 is busy in its
 * render job, so the write is only requested here and done from
 * I_MD_PresentFrame, where Core 1 is idle and can be parked for the flash
 * access. Each one erases a sector with the interrupts off, which is long
 * enough to hear, so it waits for the last of a run of changes, such as a
 * direction held on a gamepad. */
#define SETTINGS_WAIT_US 500000u
static bool s_settings_dirty;
static uint32_t s_settings_changed_us;

void I_MD_SaveSettings(void) {
  s_settings_dirty = true;
  s_settings_changed_us = time_us_32();
}

void I_MD_FlushSettings(void) {
  if (!s_settings_dirty || time_us_32() - s_settings_changed_us < SETTINGS_WAIT_US) return;
  s_settings_dirty = false;
  SettingsContext *ctx = aconfig_getContext();
  settings_put_integer(ctx, ACONFIG_PARAM_DITHER, (int)doom_video_get_dither());
  settings_put_integer(ctx, ACONFIG_PARAM_SCRNSIZE, (int)screenblocks);
  settings_put_bool(ctx, ACONFIG_PARAM_TIMINGS, md_show_timings);
  settings_put_bool(ctx, ACONFIG_PARAM_TT_SPEAKER, audio_get_tt_speaker());
  settings_put_bool(ctx, ACONFIG_PARAM_AUTO_START, emul_get_auto_start());
  fb_core1_park();
  settings_save(ctx, true);
  fb_core1_unpark();
}

/* Save games: none yet (the upstream slots live at the top of flash,
 * which here belongs to the Booster). The menu sees no saved games and a
 * save quietly fails. The SD card is the place for them later. */
#if !RAVEN
#include "doom/p_saveg.h"
#endif
#if PICO_ON_DEVICE && !RAVEN
void P_SaveGameGetExistingFlashSlotAddresses(flash_slot_info_t *slots, int count) {
  for (int i = 0; i < count; i++) {
    slots[i].data = NULL;
    slots[i].size = 0;
  }
}
boolean P_SaveGameWriteFlashSlot(int slot, const uint8_t *buffer, uint size, uint8_t *buffer4k) {
  (void)slot; (void)buffer; (void)size; (void)buffer4k;
  return false;
}
#endif
