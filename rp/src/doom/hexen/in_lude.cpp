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
// MD/Hexen: from Chocolate Doom's hexen, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.
//
// What was for deathmatches is gone. The picture and the texts are in the
// title pages' pack.

#include "h2def.h"
#include <ctype.h>
#include "am_map.h"
#include "hx_main.h"
#include "p_local.h"
#include "s_sound.h"

static byte interstate;           // 1 when it is over but for a pause
static byte cnt;
static int intertime;
static hx_text_t HubText;

hx_text_t HX_FindText(const char *format, int number)
{
    char name[9];
    hx_text_t text = {NULL, 0};

    M_snprintf(name, sizeof(name), format, number);
    const int lump = W_CheckNumForName(name);

    if (lump >= 0)
    {
        text.text = (const char *) W_CacheLumpNum(lump, PU_STATIC);
        text.length = W_LumpLength(lump);
    }
    return text;
}

void HX_DrawText(const hx_text_t *text, int time, int left, int y)
{
    const int count = (time - 10) / TEXTSPEED;
    int x = left;

    for (int i = 0; i < count && i < text->length; i++)
    {
        const int c = toupper(text->text[i]);

        if (c == '\n')
        {
            x = left;
            y += 9;
        }
        else if (c == ' ')
        {
            x += 5;
        }
        else if (c > ' ' && c < 33 + 59)
        {
            const int patch = VPATCH_FONTA + c - 33;
            const int width = vpatch_width(resolve_vpatch_handle(patch));

            if (x + width > SCREENWIDTH)
                break;
            V_DrawPatch(x, y, patch);
            x += width;
        }
    }
}

void IN_Start(void)
{
    const int cluster = P_GetMapCluster(gamemap);

    AM_Stop();
    P_ClearMessage(&players[consoleplayer]);
    SN_StopAllSequences();
    HubText.length = 0;
    if (cluster != P_GetMapCluster(LeaveMap))
    {
        HX_UseTitlePack();
        HubText = HX_FindText("CLUS%dMSG", cluster);
        S_StartSongName("hub", true);
    }
    SB_PaletteFlash(true);
    interstate = 0;
    intertime = 0;
}

static boolean CheckForSkip(void)
{
    player_t *const player = &players[consoleplayer];
    boolean skip = false;

    if (player->cmd.buttons & BT_ATTACK)
    {
        if (!player->attackdown)
            skip = true;
        player->attackdown = true;
    }
    else
    {
        player->attackdown = false;
    }
    if (player->cmd.buttons & BT_USE)
    {
        if (!player->usedown)
            skip = true;
        player->usedown = true;
    }
    else
    {
        player->usedown = false;
    }
    return skip;
}

void IN_Ticker(void)
{
    if (interstate)
    {
        if (!--cnt)
            gameaction = ga_leavemap;
        return;
    }
    intertime++;
    if (CheckForSkip() || !HubText.length)
    {
        interstate = 1;
        cnt = 10;
    }
}

void IN_Drawer(void)
{
    if (interstate || !HubText.length)
        return;
    HX_DrawPage("INTERPIC");
    HX_DrawText(&HubText, intertime, 10, 5);
}
