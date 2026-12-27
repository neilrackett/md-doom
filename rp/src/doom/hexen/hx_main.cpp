/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Hexen's h2_main.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * GPL-2.0-or-later.
 *
 * File: hx_main.cpp
 * Description: Hexen's start-up, title pages and main loop. In place of
 *              h2_main.c and d_loop.c: one player, no demos, and packs
 *              from the SD card for a WAD.
 */
#include "h2def.h"
#include "am_map.h"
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
    if (gamestate == GS_LEVEL) SN_UpdateActiveSequences();
  }
}

/* ---- the title pages ---- */

static int demosequence;
static int pagetic;
static const char *pagename;

void HX_UseTitlePack(void) {
  S_StopAllSound();
  SN_StopAllSequences();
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
    S_StartSongName("hexen", true);
  }
  gamestate = GS_DEMOSCREEN;
  players[0].playerstate = PST_LIVE; /* don't reborn */
  demosequence = demosequence == 0;
  pagename = demosequence ? "CREDIT" : "TITLE";
  pagetic = demosequence ? 200 : 490;
}

/* ---- a frame ---- */

static void DrawMessage(void) {
  const player_t *const player = &players[0];

  if (player->messageTics <= 0) return;
  const int x = 160 - MN_TextAWidth(player->message) / 2;
  if (player->yellowMessage)
    MN_DrTextAYellow(player->message, x, 1);
  else
    MN_DrTextA(player->message, x, 1);
}

void HX_DrawOverlays(void) {
  switch (gamestate) {
    case GS_LEVEL:
      if (automapactive) AM_Drawer();
      SB_Drawer();
      break;
    case GS_INTERMISSION:
      IN_Drawer();
      break;
    case GS_FINALE:
      F_Drawer();
      break;
    case GS_DEMOSCREEN:
      I_SetPaletteNum(0);
      HX_DrawPage(pagename);
      break;
  }
  if (paused && !MenuActive && !typeofask) V_DrawPatch(160, 5, VPATCH_PAUSED);
  DrawMessage();
  MN_Drawer();
}

static void Display(void) {
  if (setsizeneeded) R_ExecuteSetViewSize();
  pd_begin_frame();
  if (gamestate == GS_LEVEL && !automapactive) R_RenderPlayerView(&players[0]);
  pd_end_frame(0);
}

/* ---- what the platform wants to know (hx_c.h) ---- */

void HX_ShowMessage(const char *text) { P_SetMessage(&players[0], text, true); }
boolean HX_BarShown(void) { return gamestate == GS_LEVEL && (viewheight < SCREENHEIGHT || automapactive); }
boolean HX_MenuUp(void) { return MenuActive; }
boolean HX_AsksYesNo(void) { return typeofask != 0; }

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

/* ---- start-up ---- */

void HX_Main(void) {
  Z_Init();
  V_Init();
  W_AddFile("");
  R_InitPack();
  gamemode = *(const byte *)W_CacheLumpName("TITLEPAK", PU_STATIC) ? shareware : commercial;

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
