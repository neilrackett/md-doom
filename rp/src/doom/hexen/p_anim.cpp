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


// HEADER FILES ------------------------------------------------------------

#include "h2def.h"
#include "m_random.h"
#include "i_system.h"
#include "p_local.h"
#include "s_sound.h"

// MACROS ------------------------------------------------------------------

#define MAX_ANIM_DEFS 20

#define LIGHTNING_SPECIAL 	198
#define LIGHTNING_SPECIAL2 	199
#define SKYCHANGE_SPECIAL 	200

// TYPES -------------------------------------------------------------------

// MD/Hexen: the definitions stay in the pack; this is where each one is.
typedef struct
{
    const hxanim_t *def;
    uint8_t frame, tics;
} anim_t;

// EXTERNAL FUNCTION PROTOTYPES --------------------------------------------

// PUBLIC FUNCTION PROTOTYPES ----------------------------------------------

// PRIVATE FUNCTION PROTOTYPES ---------------------------------------------

static void P_LightningFlash(void);

// EXTERNAL DATA DECLARATIONS ----------------------------------------------


// PUBLIC DATA DEFINITIONS -------------------------------------------------

fixed_t Sky1ScrollDelta;

// PRIVATE DATA DEFINITIONS ------------------------------------------------

static anim_t Anims[MAX_ANIM_DEFS];
static int AnimDefCount;
static boolean LevelHasLightning;
static int NextLightningFlash;
static int LightningFlash;
static byte *LightningLightLevels;

// CODE --------------------------------------------------------------------

//==========================================================================
//
// P_AnimateSurfaces
//
//==========================================================================

void P_AnimateSurfaces(void)
{
    // Animate flats and textures
    for (int i = 0; i < AnimDefCount; i++)
    {
        anim_t *const anim = &Anims[i];
        const hxanim_t *const def = anim->def;
        const hxframe_t *const frames = (const hxframe_t *) (def + 1);

        if (--anim->tics)
            continue;
        if (++anim->frame >= def->count)
            anim->frame = 0;
        const hxframe_t *const frame = &frames[anim->frame];
        anim->tics = frame->tics;
        if (frame->randmax)
        {                       // Random tics
            anim->tics += P_Random() % (frame->randmax - frame->tics + 1);
        }
        (def->flat ? hx_flattranslation : hx_texturetranslation)
            [frames[0].pic] = frame->pic;
    }

    // MD/Hexen: for scrolling textures see P_ScrolledBy.

    // Update the sky column offset
    Sky1ColumnOffset += Sky1ScrollDelta;

    if (LevelHasLightning)
    {
        if (!NextLightningFlash || LightningFlash)
        {
            P_LightningFlash();
        }
        else
        {
            NextLightningFlash--;
        }
    }
}

//==========================================================================
//
// P_LightningFlash
//
//==========================================================================

static void P_LightningFlash(void)
{
    int i;
    sector_t *tempSec;
    byte *tempLight;
    boolean foundSec;
    int flashLight;

    if (LightningFlash)
    {
        LightningFlash--;
        if (LightningFlash)
        {
            tempLight = LightningLightLevels;
            tempSec = sectors;
            for (i = 0; i < numsectors; i++, tempSec++)
            {
                if (tempSec->ceilingpic == skyflatnum
                    || tempSec->special == LIGHTNING_SPECIAL
                    || tempSec->special == LIGHTNING_SPECIAL2)
                {
                    if (*tempLight < tempSec->lightlevel - 4)
                    {
                        tempSec->lightlevel -= 4;
                    }
                    tempLight++;
                }
            }
        }
        else
        {                       // remove the alternate lightning flash special
            tempLight = LightningLightLevels;
            tempSec = sectors;
            for (i = 0; i < numsectors; i++, tempSec++)
            {
                if (tempSec->ceilingpic == skyflatnum
                    || tempSec->special == LIGHTNING_SPECIAL
                    || tempSec->special == LIGHTNING_SPECIAL2)
                {
                    tempSec->lightlevel = *tempLight;
                    tempLight++;
                }
            }
            Sky1Texture = P_GetMapSky1Texture(gamemap);
        }
        return;
    }
    LightningFlash = (P_Random() & 7) + 8;
    flashLight = 200 + (P_Random() & 31);
    tempSec = sectors;
    tempLight = LightningLightLevels;
    foundSec = false;
    for (i = 0; i < numsectors; i++, tempSec++)
    {
        if (tempSec->ceilingpic == skyflatnum
            || tempSec->special == LIGHTNING_SPECIAL
            || tempSec->special == LIGHTNING_SPECIAL2)
        {
            *tempLight = tempSec->lightlevel;
            if (tempSec->special == LIGHTNING_SPECIAL)
            {
                tempSec->lightlevel += 64;
                if (tempSec->lightlevel > flashLight)
                {
                    tempSec->lightlevel = flashLight;
                }
            }
            else if (tempSec->special == LIGHTNING_SPECIAL2)
            {
                tempSec->lightlevel += 32;
                if (tempSec->lightlevel > flashLight)
                {
                    tempSec->lightlevel = flashLight;
                }
            }
            else
            {
                tempSec->lightlevel = flashLight;
            }
            if (tempSec->lightlevel < *tempLight)
            {
                tempSec->lightlevel = *tempLight;
            }
            tempLight++;
            foundSec = true;
        }
    }
    if (foundSec)
    {
        Sky1Texture = P_GetMapSky2Texture(gamemap);     // set alternate sky                
        S_StartSound(NULL, SFX_THUNDER_CRASH);
    }
    // Calculate the next lighting flash
    if (!NextLightningFlash)
    {
        if (P_Random() < 50)
        {                       // Immediate Quick flash
            NextLightningFlash = (P_Random() & 15) + 16;
        }
        else
        {
            if (P_Random() < 128 && !(leveltime & 32))
            {
                NextLightningFlash = ((P_Random() & 7) + 2) * 35;
            }
            else
            {
                NextLightningFlash = ((P_Random() & 15) + 5) * 35;
            }
        }
    }
}

//==========================================================================
//
// P_ForceLightning
//
//==========================================================================

void P_ForceLightning(void)
{
    NextLightningFlash = 0;
}

//==========================================================================
//
// P_EndLightning
//
// MD/Hexen: before a level is saved, as how light it was before the flash
// isn't.
//
//==========================================================================

void P_EndLightning(void)
{
    if (LightningFlash)
    {
        LightningFlash = 1;
        P_LightningFlash();
    }
}

//==========================================================================
//
// P_InitLightning
//
//==========================================================================

void P_InitLightning(void)
{
    int i;
    int secCount;

    if (!P_GetMapLightning(gamemap))
    {
        LevelHasLightning = false;
        LightningFlash = 0;
        return;
    }
    LightningFlash = 0;
    secCount = 0;
    for (i = 0; i < numsectors; i++)
    {
        if (sectors[i].ceilingpic == skyflatnum
            || sectors[i].special == LIGHTNING_SPECIAL
            || sectors[i].special == LIGHTNING_SPECIAL2)
        {
            secCount++;
        }
    }
    if (secCount)
    {
        LevelHasLightning = true;
    }
    else
    {
        LevelHasLightning = false;
        return;
    }
    LightningLightLevels = (byte *) Z_Malloc(secCount, PU_LEVEL, NULL);
    NextLightningFlash = ((P_Random() & 15) + 5) * 35;  // don't flash at level start
}

//==========================================================================
//
// P_InitFTAnims
//
// Initialize flat and texture animation lists.
//
//==========================================================================

void P_InitFTAnims(void)
{
    // MD/Hexen: the pack has those of its map, by number.
    const hxanim_t *def =
        (const hxanim_t *) W_CacheLumpName("ANIMS", PU_STATIC);

    AnimDefCount = hx_level.info->numanims;
    if (AnimDefCount > MAX_ANIM_DEFS)
    {
        I_Error("P_InitFTAnims: too many AnimDefs.");
    }
    for (int i = 0; i < AnimDefCount; i++)
    {
        const hxframe_t *const frames = (const hxframe_t *) (def + 1);
        Anims[i].def = def;
        Anims[i].frame = def->count - 1;
        Anims[i].tics = 1;      // Force 1st game tic to animate
        (def->flat ? hx_flattranslation : hx_texturetranslation)
            [frames[0].pic] = frames[0].pic;
        def = (const hxanim_t *) (frames + def->count);
    }
}

//==========================================================================
//
// P_ScrolledBy
//
//==========================================================================

void P_ScrolledBy(const line_t *line, fixed_t *x, fixed_t *y)
{
    const int special = line->special;

    *x = *y = 0;
    if (special < 100 || special > 103)
        return;
    // As often as P_AnimateSurfaces added it
    const fixed_t by = (leveltime * line->args[0]) << 10;
    switch (special)
    {
        case 100:              // Scroll_Texture_Left
            *x = by;
            break;
        case 101:              // Scroll_Texture_Right
            *x = -by;
            break;
        case 102:              // Scroll_Texture_Up
            *y = by;
            break;
        case 103:              // Scroll_Texture_Down
            *y = -by;
            break;
    }
}
