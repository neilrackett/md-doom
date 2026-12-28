/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_main.h
 * Description: Between the game and what runs it: hx_main.cpp, the pack
 *              loader (md_main.c) and the renderer's back end.
 */
#ifndef HX_MAIN_H
#define HX_MAIN_H

#include "hx_c.h"

/* The command of the tic being run */
extern ticcmd_t hx_ticcmd;

/* hx_main.cpp: the title pages */
void H2_StartTitle(void);
void H2_PageTicker(void);
void H2_DoAdvanceDemo(void);
/* Leaves the level, if there is one, for the pack with the full screen
 * pictures. */
void HX_UseTitlePack(void);

#if !STRIFE
/* hx_main.cpp: a text, and as much of it as has been typed after so many
 * tics */
typedef struct {
  const char *text;
  int length;
} hx_text_t;
#define TEXTSPEED 3 /* tics for each letter */
void HX_DrawText(const hx_text_t *text, int time, int left, int y);
#if HEXEN /* in_lude.cpp: a text of the title pack */
hx_text_t HX_FindText(const char *format, int number);
#else
/* Covers the screen with the level pack's BACKFLAT, which is the flat that
 * goes behind what follows the level. */
void HX_DrawBackFlat(void);
#endif
/* Large digits, and a number of up to three */
void HX_DrawBigDigit(int digit, int x, int y);
void HX_DrawBigNumber(int val, int x, int y);
#endif
/* Whether the player has just pressed attack or use */
boolean HX_CheckForSkip(void);

/* The cheats: HX_TypeCheat has every key typed, and HX_CheatArgs says
 * whether the last of them are a cheat. A question mark in one is any key,
 * and what is returned starts with those, or is NULL if it was not typed. */
void HX_TypeCheat(int key);
const char *HX_CheatArgs(const char *cheat);

/* pd_render.cpp: one of those pictures, and what the level left of the
 * zone, which is the renderer's */
void HX_DrawPage(const char *lump);
extern "C" void pd_alloc_work_area(void);
/* What goes over the view, for pd_render.cpp to call */
void HX_DrawOverlays(void);

#endif
