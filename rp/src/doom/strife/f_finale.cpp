//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
// Copyright(C) 2010 James Haley, Samuel Villarreal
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
// DESCRIPTION:
//	Game completion, final screen animation.
//
// [STRIFE] Module marked finished 2010-09-13 22:56
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

// MD/Strife: the demo has one ending, the credits, with what version 1.31 of
// the game had before them: its slide show is the full game's.

#include "doomdef.h"
#include "am_map.h"
#include "hx_main.h"
#include "p_local.h"
#include "s_sound.h"

static int finalestage;
static int finalecount;

static const struct { char lump[8]; int16_t tics; } slides[] =
{
    { "PANEL7",  175 },
    { "VELLOGO", 175 },
    { "CREDIT",  0 }            // there for good
};

//
// F_StartFinale
//
void F_StartFinale(void)
{
    S_StartVoice(0);
    HX_UseTitlePack();
    gameaction = ga_nothing;
    gamestate = GS_FINALE;
    automapactive = false;
    usergame = false;
    players[0].playerstate = PST_LIVE;
    finalestage = finalecount = 0;
    S_StartSongName("FMFAST", true);
}

void F_Ticker(void)
{
    finalecount++;
    if (finalestage == (int) arrlen(slides) - 1)
        return;
    // check for skipping
    if (finalecount > slides[finalestage].tics || (finalecount > 50 && HX_CheckForSkip()))
    {
        finalestage++;
        finalecount = 0;
    }
}

void F_Drawer(void)
{
    I_SetPaletteNum(0);
    HX_DrawPage(slides[finalestage].lump);
}
