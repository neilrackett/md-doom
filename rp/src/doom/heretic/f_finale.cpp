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

// F_finale.c

// What is left is the first episode's ending, and the text of the others in
// the full game: their pictures scroll or have a palette of their own, and
// here they end with the credits, as the first one does.

#include "doomdef.h"
#include "am_map.h"
#include "hx_main.h"
#include "p_local.h"
#include "s_sound.h"

#define TEXTWAIT        250

static byte finalestage;               // 0 = text, 1 = art screen
static int finalecount;
static hx_text_t finaletext;

/*
=======================
=
= F_StartFinale
=
=======================
*/

void F_StartFinale(void)
{
    static const char *const texts[] = { E1TEXT, E2TEXT, E3TEXT };

    gameaction = ga_nothing;
    gamestate = GS_FINALE;
    automapactive = false;
    P_ClearMessage(&players[consoleplayer]);
    SB_PaletteFlash(true);

    finaletext.text = texts[gameepisode - 1];
    finaletext.length = strlen(finaletext.text);
    finalestage = 0;
    finalecount = 0;
    S_StartSongName("CPTD", true);
}

/*
=======================
=
= F_Ticker
=
=======================
*/

void F_Ticker(void)
{
    finalecount++;
    if (!finalestage && finalecount > finaletext.length * TEXTSPEED + TEXTWAIT)
    {
        finalestage = 1;
        HX_UseTitlePack();      // the art screens are in there
        S_StartSongName("CPTD", true);
    }
}

/*
=======================
=
= F_Drawer
=
=======================
*/

void F_Drawer(void)
{
    if (!finalestage)
    {
        HX_DrawBackFlat();
        HX_DrawText(&finaletext, finalecount, 20, 5);
    }
    else
    {
        HX_DrawPage(gamemode == shareware ? "ORDER" : "CREDIT");
    }
}
