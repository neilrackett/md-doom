//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 1993-2008 Raven Software
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// MD/Heretic: from Chocolate Doom's heretic, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

/*
========================
=
= IN_lude.c
=
========================
*/

// What was for net games is gone, and so are the shadows of the letters.

#include "doomdef.h"
#include "am_map.h"
#include "hx_main.h"
#include "p_local.h"
#include "s_sound.h"

typedef struct
{
    int16_t x;
    int16_t y;
} yahpt_t;

static const yahpt_t YAHspot[3][9] = {
    {
     {172, 78},
     {86, 90},
     {73, 66},
     {159, 95},
     {148, 126},
     {132, 54},
     {131, 74},
     {208, 138},
     {52, 101}
     },
    {
     {218, 57},
     {137, 81},
     {155, 124},
     {171, 68},
     {250, 86},
     {136, 98},
     {203, 90},
     {220, 140},
     {279, 106}
     },
    {
     {86, 99},
     {124, 103},
     {154, 79},
     {202, 83},
     {178, 59},
     {142, 58},
     {219, 66},
     {247, 57},
     {107, 80}
     }
};

// -1 = to start with, 0 = the stats, 1 = leaving old level, 2 = going to the
// next level, 3 = waiting before going to the next level
static int8_t interstate;
static byte cnt;
static byte sounds;             // how many of the stats are there
static int intertime;
static int oldintertime;

static int hours;
static int minutes;
static int seconds;

static const char *NameForMap(int map)
{
    return P_GetMapName(gameepisode, map) + 7;  // without the "E1M1:  "
}

//========================================================================
//
// IN_Start
//
//========================================================================

void IN_Start(void)
{
    int count;

    AM_Stop();
    P_ClearMessage(&players[consoleplayer]);
    SB_PaletteFlash(true);

    count = leveltime / 35;
    hours = count / 3600;
    count -= hours * 3600;
    minutes = count / 60;
    count -= minutes * 60;
    seconds = count;

    interstate = -1;
    intertime = 0;
    oldintertime = 0;
    sounds = 0;
    S_StartSongName("INTR", true);
}

//========================================================================
//
// IN_Ticker
//
//========================================================================

static void SetState(int state)
{
    interstate = state;
    switch (state)
    {
        case 0:
            oldintertime = intertime + 300;
            break;
        case 1:
            oldintertime = intertime + 200;
            break;
        case 2:
            oldintertime = INT_MAX;
            S_StartSound(NULL, sfx_pstop);
            break;
        case 3:
            cnt = 10;
            break;
    }
}

void IN_Ticker(void)
{
    static const byte times[] = { 30, 60, 90, 150 };

    if (interstate == 3)
    {
        if (!--cnt)
            G_WorldDone();
        return;
    }
    const boolean skipintermission = HX_CheckForSkip();
    intertime++;
    if (oldintertime < intertime)
        SetState(interstate + 1);
    if (skipintermission)
    {
        if (interstate == 0 && intertime < 150)
        {
            intertime = 150;
        }
        else
        {
            const int end = oldintertime;

            S_StartSound(NULL, sfx_dorcls);
            SetState(interstate < 2 ? 2 : 3);
            oldintertime = end; // so it goes on by itself, as in 1994
        }
    }
    if (interstate == 0 && sounds < arrlen(times) && intertime >= times[sounds])
    {
        S_StartSound(NULL, sfx_dorcls);
        while (sounds < arrlen(times) && intertime >= times[sounds])
            sounds++;
    }
}

//========================================================================
//
// IN_DrawNumber
//
//========================================================================

static void IN_DrawNumber(int val, int x, int y, int digits)
{
    const int most = digits == 2 ? 99 : 999;

    if (val > most)
        val = most;
    if (digits > 2)
    {
        if (val > 99)
            HX_DrawBigDigit(val / 100, x, y);
        x += 12;
    }
    if (val > 9 || digits == 2)
        HX_DrawBigDigit(val / 10 % 10, x, y);
    HX_DrawBigDigit(val % 10, x + 12, y);
}

//========================================================================
//
// IN_DrawTime
//
//========================================================================

static void IN_DrawTime(int x, int y, int h, int m, int s)
{
    if (h)
    {
        IN_DrawNumber(h, x, y, 2);
        MN_DrTextB(":", x + 26, y);
    }
    x += 34;
    if (m || h)
    {
        IN_DrawNumber(m, x, y, 2);
    }
    x += 34;
    if (s)
    {
        MN_DrTextB(":", x - 8, y);
        IN_DrawNumber(s, x, y, 2);
    }
}

static void DrawSpot(int map, int patch)
{
    const yahpt_t *const spot = &YAHspot[gameepisode - 1][map - 1];

    V_DrawPatch(spot->x, spot->y, patch);
}

//========================================================================
//
// IN_DrawOldLevel
//
//========================================================================

static void IN_DrawOldLevel(void)
{
    const int last = prevmap == 9 ? gamemap : prevmap;
    int i;

    MN_DrCenteredB(NameForMap(prevmap), 3);
    MN_DrCenteredA("FINISHED", 25);
    for (i = 1; i < last; i++)
    {
        DrawSpot(i, VPATCH_IN_X);
    }
    if (prevmap != 9 && players[consoleplayer].didsecret)
    {
        DrawSpot(9, VPATCH_IN_X);
    }
    if (!(intertime & 16))
    {
        DrawSpot(prevmap, VPATCH_IN_X);
    }
}

//========================================================================
//
// IN_DrawYAH
//
//========================================================================

static void IN_DrawYAH(void)
{
    const int last = prevmap == 9 ? gamemap - 1 : prevmap;
    int i;

    MN_DrCenteredA("NOW ENTERING:", 10);
    MN_DrCenteredB(NameForMap(gamemap), 20);
    for (i = 1; i <= last; i++)
    {
        DrawSpot(i, VPATCH_IN_X);
    }
    if (players[consoleplayer].didsecret)
    {
        DrawSpot(9, VPATCH_IN_X);
    }
    if (!(intertime & 16) || interstate == 3)
    {                           // draw the destination 'X'
        DrawSpot(gamemap, VPATCH_IN_YAH);
    }
}

//========================================================================
//
// IN_DrawSingleStats
//
//========================================================================

static void DrawStat(const char *name, int count, int total, int y, boolean shown)
{
    MN_DrTextB(name, 50, y);
    if (shown)
    {
        IN_DrawNumber(count, 200, y, 3);
        MN_DrTextB("/", 237, y);
        IN_DrawNumber(total, 248, y, 3);
    }
}

static void IN_DrawSingleStats(void)
{
    const player_t *const player = &players[consoleplayer];

    MN_DrCenteredB(NameForMap(prevmap), 3);
    MN_DrCenteredA("FINISHED", 25);
    DrawStat("KILLS", player->killcount, totalkills, 65, sounds >= 1);
    DrawStat("ITEMS", player->itemcount, totalitems, 90, sounds >= 2);
    DrawStat("SECRETS", player->secretcount, totalsecret, 115, sounds >= 3);
    if (sounds >= 4)
    {
        MN_DrTextB("TIME", 85, 160);
        IN_DrawTime(155, 160, hours, minutes, seconds);
    }
}

//========================================================================
//
// IN_Drawer
//
//========================================================================

void IN_Drawer(void)
{
    if (interstate <= 0)
    {
        HX_DrawBackFlat();
        IN_DrawSingleStats();
        return;
    }
    char page[] = "MAPE1";
    page[4] += gameepisode - 1;
    HX_DrawPage(page);
    if (interstate == 1)
        IN_DrawOldLevel();
    else
        IN_DrawYAH();
}
