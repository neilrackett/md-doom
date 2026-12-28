/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Hexen's h2_main.c and Heretic's d_main.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * GPL-2.0-or-later.
 *
 * File: hx_main.cpp
 * Description: The start-up, title pages and main loop. In place of
 *              h2_main.c or d_main.c, and d_loop.c: one player, no demos,
 *              and packs from the SD card for a WAD.
 */
#include <ctype.h>

#include "game.h"
#include "am_map.h"
#include "aconfig.h"
#include "hx_main.h"
#include "p_local.h"
#include "r_local.h"
#include "s_sound.h"
#include "v_video.h"
#include "picodoom.h"

GameMode_t gamemode;
int gametic;
boolean advancedemo;
boolean playeringame[MAXPLAYERS] = {true};
ticcmd_t hx_ticcmd;

/* ---- tics ---- */

/* The commands made, at the time they were for, and not yet run: a frame
 * takes a few tics, and a key can be down for less than one. */
#define QUEUED 8
static ticcmd_t cmds[QUEUED];
static int maketic;

static void ProcessEvents(void) {
  while (event_t *const ev = D_PopEvent()) {
    if (!MN_Responder(ev)) G_Responder(ev);
  }
}

void NetUpdate(void) {
  static int lasttime;
  const int now = I_GetTime();

  for (; lasttime < now; lasttime++) {
    if (maketic - gametic >= QUEUED) { /* it cannot keep up: let time go */
      lasttime = now;
      return;
    }
    I_StartTic();
    ProcessEvents();
    MN_Ticker();
    G_BuildTiccmd(&cmds[maketic % QUEUED], maketic);
    maketic++;
  }
}

static void RunTics(void) {
  for (NetUpdate(); maketic == gametic; NetUpdate()) I_Sleep(1);
  for (const int last = maketic; gametic < last; gametic++) {
    if (advancedemo) H2_DoAdvanceDemo();
    hx_ticcmd = cmds[gametic % QUEUED];
    G_Ticker();
#if HEXEN
    if (gamestate == GS_LEVEL) SN_UpdateActiveSequences();
#endif
  }
}

/* ---- the title pages ---- */

static int demosequence;
static int pagetic;

typedef struct {
#if STRIFE
  char lump[9];
  int8_t song; /* 0 is to go on with the last one */
#else
  char lump[7];
  uint8_t advisor; /* with Heretic's parental advisory */
#endif
  int16_t tics;
} page_t;
#if STRIFE /* D_DoAdvanceDemo, without its films of the game */
static const char songs[][8] = {"", TITLE_SONG, "FMINTR"};
static const page_t pages[] = {{"TITLEPIC", 1, 6 * TICRATE}, {"RGELOGO", 0, 4 * TICRATE},
                               {"PANEL1", 2, 7 * TICRATE},   {"PANEL2", 0, 9 * TICRATE},
                               {"PANEL3", 0, 12 * TICRATE},  {"PANEL4", 0, 11 * TICRATE},
                               {"PANEL5", 0, 10 * TICRATE},  {"PANEL6", 0, 16 * TICRATE},
                               {"CREDIT", 0, 12 * TICRATE}};
#elif HEXEN
static const page_t pages[] = {{"TITLE", false, 490}, {"CREDIT", false, 200}};
#else
static const page_t pages[] = {{"TITLE", false, 210}, {"TITLE", true, 140}, {"CREDIT", false, 200},
                               {"ORDER", false, 200}}; /* the last one is shareware's */
#endif

void HX_UseTitlePack(void) {
  S_StopAllSound();
#if HEXEN
  SN_StopAllSequences();
#endif
  players[0].mo = NULL;
  Z_FreeTags(PU_LEVEL, PU_PURGELEVEL - 1);
  I_HX_LoadTitlePack();
  R_InitPack();
  pd_alloc_work_area();
}

void H2_PageTicker(void) {
  if (--pagetic < 0) advancedemo = true;
}

void H2_StartTitle(void) {
  gameaction = ga_nothing;
  demosequence = -1;
  advancedemo = true;
}

void H2_DoAdvanceDemo(void) {
  advancedemo = false;
  usergame = false; /* can't save/end game here */
  paused = false;
  gameaction = ga_nothing;
  if (demosequence < 0) {
    HX_UseTitlePack();
#if !STRIFE
    S_StartSongName(TITLE_SONG, true);
#endif
  }
  gamestate = GS_DEMOSCREEN;
  players[0].playerstate = PST_LIVE; /* don't reborn */
  if (++demosequence == (int)arrlen(pages) - (HERETIC && gamemode != shareware)) demosequence = 0;
  pagetic = pages[demosequence].tics;
#if STRIFE
  if (pages[demosequence].song) S_StartSongName(songs[pages[demosequence].song], true);
#endif
}

/* ---- what the status bars and the endings share ---- */

#if !STRIFE
void HX_DrawText(const hx_text_t *text, int time, int left, int y) {
  const int count = (time - 10) / TEXTSPEED;
  int x = left;

  for (int i = 0; i < count && i < text->length; i++) {
    const int c = toupper(text->text[i]);

    if (c == '\n') {
      x = left;
      y += 9;
    } else if (c == ' ') {
      x += 5;
    } else if (c > ' ' && c < 33 + 59) {
      const int patch = VPATCH_FONTA + c - 33;
      const int width = vpatch_width(resolve_vpatch_handle(patch));

      if (x + width > SCREENWIDTH) break;
      V_DrawPatch(x, y, patch);
      x += width;
    }
  }
}

void HX_DrawBigDigit(int digit, int x, int y) {
  const int patch = VPATCH_FONTB + 15 + digit;

  V_DrawPatch(x + 6 - vpatch_width(resolve_vpatch_handle(patch)) / 2, y, patch);
}

void HX_DrawBigNumber(int val, int x, int y) {
  if (val < 0) val = 0;
  if (val > 99) HX_DrawBigDigit(val / 100 % 10, x, y);
  if (val > 9) HX_DrawBigDigit(val / 10 % 10, x + 12, y);
  HX_DrawBigDigit(val % 10, x + 24, y);
}
#endif

boolean HX_CheckForSkip(void) {
  player_t *const player = &players[consoleplayer];
  const boolean attack = (player->cmd.buttons & BT_ATTACK) != 0, use = (player->cmd.buttons & BT_USE) != 0;
  const boolean skip = (attack && !player->attackdown) || (use && !player->usedown);

  player->attackdown = attack;
  player->usedown = use;
  return skip;
}

#if HERETIC
void HX_DrawBackFlat(void) {
  const byte *const src = (const byte *)W_CacheLumpName("BACKFLAT", PU_CACHE);
  byte *dest = I_VideoBuffer;

  for (int y = 0; y < SCREENHEIGHT; y++) {
    for (int x = 0; x < SCREENWIDTH; x += 64, dest += 64) memcpy(dest, src + ((y & 63) << 6), 64);
  }
}
#endif

static char typed[24];

void HX_TypeCheat(int key) {
  memmove(typed, typed + 1, sizeof(typed) - 1);
  typed[sizeof(typed) - 1] = key;
}

const char *HX_CheatArgs(const char *cheat) {
  const int len = strlen(cheat);
  const char *const keys = typed + sizeof(typed) - len;

  for (int i = 0; i < len; i++) {
    if (cheat[i] != keys[i] && (cheat[i] != '?' || !keys[i])) return NULL;
  }
  return keys + strcspn(cheat, "?");
}

/* ---- a frame ---- */

#if !STRIFE
#define P_DialogPictureUp() false /* nobody has anything to say */

static void DrawMessage(void) {
  const player_t *const player = &players[0];

  if (player->messageTics <= 0) return;
  const int x = 160 - MN_TextAWidth(player->message) / 2;
#if HEXEN
  if (player->yellowMessage) {
    MN_DrTextAYellow(player->message, x, 1);
    return;
  }
#endif
  MN_DrTextA(player->message, x, 1);
}
#endif

void HX_DrawOverlays(void) {
  switch (gamestate) {
    case GS_LEVEL:
      if (automapactive && !P_DialogPictureUp()) AM_Drawer();
      SB_Drawer();
      break;
#if !STRIFE
    case GS_INTERMISSION:
      IN_Drawer();
      break;
#endif
    case GS_FINALE:
      F_Drawer();
      break;
    case GS_DEMOSCREEN:
      I_SetPaletteNum(0);
      HX_DrawPage(pages[demosequence].lump);
#if HERETIC
      if (pages[demosequence].advisor) V_DrawPatch(4, 160, VPATCH_ADVISOR);
#endif
      break;
  }
#if STRIFE
  if (paused && !MenuActive && !typeofask) V_DrawPatch((SCREENWIDTH - 68) / 2, 4, VPATCH_M_PAUSE);
#else
  if (paused && !MenuActive && !typeofask) V_DrawPatch(160, 5, VPATCH_PAUSED);
  DrawMessage();
#endif
  MN_Drawer();
}

static void Display(void) {
  if (setsizeneeded) R_ExecuteSetViewSize();
  pd_begin_frame();
  if (gamestate == GS_LEVEL && !automapactive && !P_DialogPictureUp()) R_RenderPlayerView(&players[0]);
  pd_end_frame(0);
}

/* ---- what the platform wants to know (hx_c.h) ---- */

void HX_ShowMessage(const char *text) { P_SetMessage(&players[0], text, true); }
boolean HX_BarShown(void) {
  if (P_DialogPictureUp()) return false; /* which covers most of it */
  return gamestate == GS_LEVEL && (viewheight < SCREENHEIGHT || automapactive);
}
#if STRIFE
boolean HX_MenuUp(void) { return MenuActive || menuindialog; }
#else
boolean HX_MenuUp(void) { return MenuActive; }
#endif
boolean HX_AsksYesNo(void) { return typeofask != 0; }

#if HEXEN
boolean HX_PaletteTint(int pal, int *mul, int rgb[3]) {
  static const uint8_t poison[3] = {44, 92, 36}; /* in more and more of it */
  /* Ice, then the Wraithverge and the Bloodscourge, three strengths each */
  static const uint8_t flashes[][3] = {{0, 0, 224},   {130, 130, 130}, {100, 100, 100}, {70, 70, 70},
                                       {150, 110, 0}, {125, 92, 0},    {100, 73, 0}};

  if (pal < STARTPOISONPALS) return false;
  assert(pal < STARTICEPAL + (int)arrlen(flashes));
  const uint8_t *const tint = pal < STARTICEPAL ? poison : flashes[pal - STARTICEPAL];
  *mul = pal < STARTICEPAL ? (pal - STARTPOISONPALS + 1) * 65536 / 10 : 65536 / 2;
  for (int i = 0; i < 3; i++) rgb[i] = tint[i];
  return true;
}
#endif

/* ---- start-up ---- */

void HX_Main(void) {
  Z_Init();
  V_Init();
  W_AddFile("");
  R_InitPack();
  gamemode = *(const byte *)W_CacheLumpName("TITLEPAK", PU_STATIC) ? shareware : HEXEN ? commercial : registered;

  I_InitTimer();
  I_InitSound(false);
  I_InitMusic();
  S_Init();
  R_Init();
  I_InitGraphics();
  V_RestoreBuffer(); /* pictures go to its frame */

  H2_StartTitle();
  for (;;) {
    RunTics();
    if (gamestate == GS_LEVEL) S_UpdateSounds(players[0].mo);
    Display();
  }
}
