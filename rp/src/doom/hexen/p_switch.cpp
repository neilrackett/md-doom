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


#include "h2def.h"
#include "i_system.h"
#include "p_local.h"
#include "s_sound.h"

//==================================================================
//
//      CHANGE THE TEXTURE OF A WALL SWITCH TO ITS OPPOSITE
//
//==================================================================

// MD/Hexen: the pack has the map's, by number: SWITCHES.
static const hxswitch_t *switchlist;
int numswitches;
button_t buttonlist[MAXBUTTONS];

/*
===============
=
= P_InitSwitchList
=
= MD/Hexen: called for every map
=
===============
*/

void P_InitSwitchList(void)
{
    switchlist = (const hxswitch_t *)
        W_CacheLumpName("SWITCHES", PU_STATIC);
    numswitches = hx_level.info->numswitches;
}

//==================================================================
//
//      Start a button counting down till it turns off.
//
//==================================================================
void P_StartButton(line_t * line, int w, int texture, int time)
{
    int i;

    for (i = 0; i < MAXBUTTONS; i++)
    {
        if (!buttonlist[i].btimer)
        {
            buttonlist[i].line = line;
            buttonlist[i].where = w;
            buttonlist[i].btexture = texture;
            buttonlist[i].btimer = time;
            return;
        }
    }
    I_Error("P_StartButton: no button slots left!");
}

//==================================================================
//
//      Function that changes wall texture.
//      Tell it if switch is ok to use again (1=yes, it's a button).
//
//==================================================================
void P_ChangeSwitchTexture(line_t * line, int useAgain)
{
    for (int i = 0; i < numswitches; i++)
    {
        for (int which = 0; which < 2; which++)
        {
            const int from = switchlist[i].texture[which];
            for (int where = CST_TOP; where <= CST_BOTTOM; where++)
            {
                if (hx_line_texture(line, 0, where) != from)
                    continue;
                S_StartSound(SECTOR_ORG(line->frontsector),
                             switchlist[i].sound);
                hx_set_line_texture(line, 0, where,
                                    switchlist[i].texture[which ^ 1]);
                if (useAgain)
                {
                    P_StartButton(line, where, from, BUTTONTIME);
                }
                return;
            }
        }
    }
}
