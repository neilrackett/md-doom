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

void H2_PageTicker(void);
/* Leaves the level, if there is one, for the pack with the full screen
 * pictures. */
void HX_UseTitlePack(void);

/* in_lude.cpp: a text of the title pack, and as much of it as has been
 * typed after so many tics */
typedef struct {
  const char *text;
  int length;
} hx_text_t;
#define TEXTSPEED 3 /* tics for each letter */
hx_text_t HX_FindText(const char *format, int number);
void HX_DrawText(const hx_text_t *text, int time, int left, int y);

/* pd_render.cpp: one of those pictures, and what the level left of the
 * zone, which is the renderer's */
void HX_DrawPage(const char *lump);
extern "C" void pd_alloc_work_area(void);
/* What goes over the view, for pd_render.cpp to call */
void HX_DrawOverlays(void);

#endif
