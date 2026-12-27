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
// The pictures and texts are in the title pages' pack, and the pictures do
// not fade. TODO: the chess piece of the player's class, over FINALE3.

#include "h2def.h"
#include "am_map.h"
#include "hx_main.h"
#include "p_local.h"
#include "s_sound.h"

#define TEXTWAIT 250

static byte FinaleStage;
static int FinaleCount;
static int FinaleEndCount;
static hx_text_t FinaleText;
static char FinalePic[] = "FINALE1";

static void NextText(int number)
{
    FinaleText = HX_FindText("WIN%dMSG", number);
    FinaleEndCount = FinaleText.length * TEXTSPEED + TEXTWAIT;
}

void F_StartFinale(void)
{
    gameaction = ga_nothing;
    HX_UseTitlePack();
    gamestate = GS_FINALE;
    automapactive = false;
    P_ClearMessage(&players[consoleplayer]);
    SB_PaletteFlash(true);

    FinaleStage = 0;
    FinaleCount = 0;
    FinaleEndCount = 70;
    FinalePic[6] = '1';
    S_StartSongName("hall", false);     // don't loop the song
}

void F_Ticker(void)
{
    FinaleCount++;
    if (FinaleStage >= 5 || FinaleCount < FinaleEndCount)
        return;
    FinaleCount = 0;
    FinaleStage++;
    switch (FinaleStage)
    {
        case 1:                // Text 1
            NextText(1);
            break;
        case 2:                // Pic 2, Text 2
            NextText(2);
            FinalePic[6] = '2';
            S_StartSongName("orb", false);
            break;
        case 3:                // Pic 2
            FinaleEndCount = 70;
            break;
        case 4:                // Pic 3
            FinalePic[6] = '3';
            FinaleEndCount = 71;
            S_StartSongName("chess", true);
            break;
        case 5:                // Pic 3, Text 3
            NextText(3);
            break;
    }
}

void F_Drawer(void)
{
    HX_DrawPage(FinalePic);
    if (FinaleStage == 1 || FinaleStage == 2 || FinaleStage == 5)
        HX_DrawText(&FinaleText, FinaleCount, 20, FinaleStage == 5 ? 135 : 5);
}
