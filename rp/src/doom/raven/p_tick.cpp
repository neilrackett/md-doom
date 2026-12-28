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

#include "game.h"
#include "p_local.h"

// MACROS ------------------------------------------------------------------

// TYPES -------------------------------------------------------------------

// EXTERNAL FUNCTION PROTOTYPES --------------------------------------------

// PUBLIC FUNCTION PROTOTYPES ----------------------------------------------

// PRIVATE FUNCTION PROTOTYPES ---------------------------------------------

static void RunThinkers(void);
static void FreeThinker(thinker_t *thinker);

// EXTERNAL DATA DECLARATIONS ----------------------------------------------

// PUBLIC DATA DEFINITIONS -------------------------------------------------

int leveltime;
thinker_t thinkercap;           // The head and tail of the thinker list

// MD/Hexen: what think8_t is a number of. NULL is first.
const think_t hx_thinkers[] = {
    NULL, P_MobjThinker,
#if !STRIFE
    P_BlasterMobjThinker,
#endif
#if STRIFE
    T_MoveCeiling, T_VerticalDoor, T_MoveFloor, T_PlatRaise,
    T_LightFlash, T_StrobeFlash, T_Glow, T_FireFlicker
#elif HERETIC
    T_MoveCeiling, T_VerticalDoor, T_MoveFloor, T_PlatRaise,
    T_LightFlash, T_StrobeFlash, T_Glow
#else
    T_MoveCeiling, T_VerticalDoor, T_MoveFloor, T_BuildPillar, T_FloorWaggle,
    T_PlatRaise, T_Light, T_Phase, T_InterpretACS,
    T_RotatePoly, T_MovePoly, T_PolyDoor
#endif
};

// PRIVATE DATA DEFINITIONS ------------------------------------------------

static thinker_t *thinkertail;

// MD/Hexen: mobjs, which are most of the thinkers, are allocated in
// blocks: a zone block's header for each would come to more than a
// kilobyte a level.
#define BLOCKMOBJS 8
struct mobjblock_t
{
    sptr<mobjblock_t> next;
    uint8_t free;               // a bit for each
    mobj_t mobj[BLOCKMOBJS];
};
static sptr<mobjblock_t> mobjblocks;
#define POOLED 0x80             // thinker_t.pool: and which of its block's

// CODE --------------------------------------------------------------------

//==========================================================================
//
// P_Ticker
//
//==========================================================================

void P_Ticker(void)
{
    int i;

    if (paused)
    {
        return;
    }
#if STRIFE
    // not while someone is talked to, unless the level has just begun
    if (menupause && players[0].viewz != 1)
        return;
#endif
    for (i = 0; i < MAXPLAYERS; i++)
    {
        if (playeringame[i])
        {
            P_PlayerThink(&players[i]);
        }
    }
    RunThinkers();
    P_UpdateSpecials();
#if HERETIC
    P_AmbientSound();
#elif HEXEN
    P_AnimateSurfaces();
#endif
    leveltime++;
}

//==========================================================================
//
// RunThinkers
//
//==========================================================================

static void RunThinkers(void)
{
    thinker_t *prev = &thinkercap;

    for (thinker_t * think; (think = prev->next) != &thinkercap;)
    {
        if (think->function.v == THINK_REMOVED)
        {                       // Time to remove it
            prev->next = think->next;
            if (thinkertail == think)
                thinkertail = prev;
            FreeThinker(think);
            continue;
        }
        if (think->function.v)
            think->function(think);
        prev = think;
    }
}

//==========================================================================
//
// P_InitThinkers
//
//==========================================================================

void P_InitThinkers(void)
{
    thinkercap.next = &thinkercap;
    thinkertail = &thinkercap;
    mobjblocks = (mobjblock_t *) NULL;
}

//==========================================================================
//
// P_AddThinker
//
// Adds a new thinker at the end of the list.
//
//==========================================================================

void P_AddThinker(thinker_t * thinker)
{
    thinker->next = &thinkercap;
    thinkertail->next = thinker;
    thinkertail = thinker;
}

//==========================================================================
//
// P_RemoveThinker
//
// Deallocation is lazy -- it will not actually be freed until its
// thinking turn comes up.
//
//==========================================================================

void P_RemoveThinker(thinker_t * thinker)
{
    thinker->function.v = THINK_REMOVED;
}

//==========================================================================
//
// P_NewThinker, FreeThinker
//
// MD/Hexen
//
//==========================================================================

int hx_thinker_num(think_t function)
{
    int i = 0;
    while (hx_thinkers[i] != function)
        i++;
    assert(i < (int) arrlen(hx_thinkers));
    return i;
}

anyptr P_NewThinker(int size)
{
    if (size != sizeof(mobj_t))
    {
        void *p = Z_Malloc(size, PU_LEVSPEC, 0);
        memset(p, 0, size);
        return {p};
    }
    mobjblock_t *block = mobjblocks;
    while (block && !block->free)
        block = block->next;
    if (!block)
    {
        block = (mobjblock_t *) Z_Malloc(sizeof(mobjblock_t), PU_LEVEL, 0);
        block->next = mobjblocks;
        block->free = (1 << BLOCKMOBJS) - 1;
        mobjblocks = block;
    }
    const int n = __builtin_ctz(block->free);
    block->free &= ~(1 << n);
    mobj_t *mobj = &block->mobj[n];
    memset((void *) mobj, 0, sizeof(*mobj));
    mobj->thinker.pool = POOLED | n;
    return {mobj};
}

// All of them, now: for loading a saved level. Mobjs have to have been
// removed first.
void P_FreeThinkers(void)
{
    thinker_t *next;

    for (thinker_t *think = thinkercap.next; think != &thinkercap; think = next)
    {
        next = think->next;
        FreeThinker(think);
    }
    P_InitThinkers();
}

static void FreeThinker(thinker_t *thinker)
{
    if (!(thinker->pool & POOLED))
    {
        Z_Free(thinker);
        return;
    }
    const int n = thinker->pool & ~POOLED;
    mobjblock_t *block = (mobjblock_t *) ((byte *) ((mobj_t *) thinker - n)
                                          - offsetof(mobjblock_t, mobj));
    block->free |= 1 << n;
    if (block->free != (1 << BLOCKMOBJS) - 1)
        return;
    sptr<mobjblock_t> *link = &mobjblocks;
    while (*link != block)
        link = &(*link)->next;
    *link = block->next;
    Z_Free(block);
}
