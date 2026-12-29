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
// MD/Hexen, MD/Heretic and MD/Strife: the wall switches of their p_switch.c,
// and of their p_spec.c what animates. The pack has the map's, by number:
// SWITCHES, ANIMS and TERRAIN.
// Copyright (C) 2026 Neil Rackett, SPDX-License-Identifier: GPL-3.0-or-later,
// for the changes.

#include "game.h"
#include "i_system.h"
#include "p_local.h"
#include "s_sound.h"

const byte *TerrainTypes;
const hxswitch_t *switchlist;
int numswitches;
button_t buttonlist[MAXBUTTONS];
#if !HEXEN                      // whose are its own: p_anim.cpp
static const hxanim_t *anims;
#endif

/*
===============
=
= P_InitSurfaces
=
= Called for every map
=
===============
*/

void P_InitSurfaces(void)
{
    TerrainTypes = (const byte *) W_CacheLumpName("TERRAIN", PU_STATIC);
    switchlist = (const hxswitch_t *)
        W_CacheLumpName("SWITCHES", PU_STATIC);
    numswitches = hx_level.info->numswitches;
    memset(buttonlist, 0, sizeof(buttonlist));
#if !HEXEN
    anims = (const hxanim_t *) W_CacheLumpName("ANIMS", PU_STATIC);
#endif
}

//==================================================================
//
//      Animate walls and floors, and turn off the buttons whose time
//      is up. For the walls that scroll see P_ScrolledBy.
//
//==================================================================
void P_UpdateSpecials(void)
{
    int i;

#if !HEXEN
    const hxanim_t *anim = anims;

    for (i = 0; i < hx_level.info->numanims; i++)
    {
        const hxframe_t *const frames = (const hxframe_t *) (anim + 1);
        uint8_t *const translation =
            anim->flat ? hx_flattranslation : hx_texturetranslation;
        int pic = (leveltime / frames[0].tics) % anim->count;

        for (int j = 0; j < anim->count; j++)
        {
            translation[frames[j].pic] = frames[pic].pic;
            pic = pic + 1 == anim->count ? 0 : pic + 1;
        }
        anim = (const hxanim_t *) (frames + anim->count);
    }

#endif
    for (i = 0; i < MAXBUTTONS; i++)
    {
        if (buttonlist[i].btimer)
        {
            buttonlist[i].btimer--;
            if (!buttonlist[i].btimer)
            {
                hx_set_line_texture(buttonlist[i].line, 0,
                                    buttonlist[i].where,
                                    buttonlist[i].btexture);
#if HERETIC
                S_StartSound(SECTOR_ORG(buttonlist[i].line->frontsector),
                             sfx_switch);
#elif STRIFE
                S_StartSound(SECTOR_ORG(buttonlist[i].line->frontsector),
                             sfx_swtchn);
#endif
                memset(&buttonlist[i], 0, sizeof(button_t));
            }
        }
    }
}

//==================================================================
//
//      Start a button counting down till it turns off.
//
//==================================================================
void P_StartButton(line_t * line, int w, int texture, int time)
{
    int i;

#if STRIFE
    // See if button is already pressed
    for (i = 0; i < MAXBUTTONS; i++)
        if (buttonlist[i].btimer && buttonlist[i].line == line)
            return;
#endif
    for (i = 0; i < MAXBUTTONS; i++)
        if (!buttonlist[i].btimer)
        {
            buttonlist[i].line = line;
            buttonlist[i].where = w;
            buttonlist[i].btexture = texture;
            buttonlist[i].btimer = time;
            return;
        }

    I_Error("P_StartButton: no button slots left!");
}

#if !STRIFE                     // whose breaks glass too: p_switch.cpp
//==================================================================
//
//      Function that changes wall texture.
//      Tell it if switch is ok to use again (1=yes, it's a button).
//
//==================================================================
void P_ChangeSwitchTexture(line_t * line, int useAgain)
{
#if HERETIC
    if (!useAgain)
        line->special = 0;

#endif
    for (int i = 0; i < numswitches; i++)
    {
        for (int which = 0; which < 2; which++)
        {
            const int from = switchlist[i].texture[which];
            for (int where = CST_TOP; where <= CST_BOTTOM; where++)
            {
                if (hx_line_texture(line, 0, where) != from)
                    continue;
#if HERETIC
                // Heretic has the sound come from the first button, and
                // from nowhere in particular when none is counting down.
                S_StartSound(buttonlist->line
                             ? SECTOR_ORG(buttonlist->line->frontsector)
                             : NULL, switchlist[i].sound);
#else
                S_StartSound(SECTOR_ORG(line->frontsector),
                             switchlist[i].sound);
#endif
                hx_set_line_texture(line, 0, where,
                                    switchlist[i].texture[which ^ 1]);
                if (useAgain)
                    P_StartButton(line, where, from, BUTTONTIME);
                return;
            }
        }
    }
}
#endif
