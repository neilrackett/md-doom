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

// G_game.c

// What is left of it with one player and no demos, but for what MD/Hexen has
// as well, which is in raven/g_tic.cpp.

#include "doomdef.h"
#include "hx_main.h"
#include "m_random.h"
#include "p_local.h"
#include "s_sound.h"

int prevmap;
int totalkills, totalitems, totalsecret;        // for intermission

static skill_t d_skill;
static int d_episode;
static int d_map;
static boolean secretexit;

/*
==============
=
= G_DoAction
=
= The changes to the game's state that G_Ticker leaves to here
=
==============
*/

static void G_DoCompleted(void);

void G_DoAction(gameaction_t action)
{
    switch (action)
    {
        case ga_loadlevel:
        case ga_worlddone:
            G_DoLoadLevel();
            break;
        case ga_newgame:
            G_InitNew(d_skill, d_episode, d_map);
            break;
        case ga_completed:
            G_DoCompleted();
            break;
    }
}

/*
====================
=
= G_PlayerFinishLevel
=
= Call when a player completes a level
====================
*/

static void G_PlayerFinishLevel(int player)
{
    player_t *p;
    int i;

    p = &players[player];
    for (i = 0; i < p->inventorySlotNum; i++)
    {
        p->inventory[i].count = 1;
    }
    p->artifactCount = p->inventorySlotNum;

    for (i = 0; i < 16; i++)
    {
        P_PlayerUseArtifact(p, arti_fly);
    }
    memset(p->powers, 0, sizeof(p->powers));
    memset(p->keys, 0, sizeof(p->keys));
    if (p->chickenTics)
    {
        p->readyweapon = p->mo->special1.i;       // Restore weapon
        p->chickenTics = 0;
    }
    p->messageTics = 0;
    p->lookdir = 0;
    p->mo->flags &= ~MF_SHADOW; // Remove invisibility
    p->extralight = 0;          // Remove weapon flashes
    p->fixedcolormap = 0;       // Remove torch
    p->damagecount = 0;         // No palette changes
    p->bonuscount = 0;
    p->rain1 = NULL;
    p->rain2 = NULL;
}

/*
====================
=
= G_PlayerReborn
=
= Called after a player dies
= almost everything is cleared and initialized
====================
*/

void G_PlayerReborn(int player)
{
    player_t *p;
    int i;
    int killcount, itemcount, secretcount;
    boolean secret;

    killcount = players[player].killcount;
    itemcount = players[player].itemcount;
    secretcount = players[player].secretcount;

    p = &players[player];
    secret = p->didsecret;
    memset((void *) p, 0, sizeof(*p));

    players[player].killcount = killcount;
    players[player].itemcount = itemcount;
    players[player].secretcount = secretcount;

    p->usedown = p->attackdown = true;  // don't do anything immediately
    p->playerstate = PST_LIVE;
    p->health = MAXHEALTH;
    p->readyweapon = p->pendingweapon = wp_goldwand;
    p->weaponowned[wp_staff] = true;
    p->weaponowned[wp_goldwand] = true;
    p->messageTics = 0;
    p->lookdir = 0;
    p->ammo[am_goldwand] = 50;
    for (i = 0; i < NUMAMMO; i++)
    {
        p->maxammo[i] = maxammo[i];
    }
    if (gamemap == 9 || secret)
    {
        p->didsecret = true;
    }
    if (p == &players[consoleplayer])
    {
        inv_ptr = 0;            // reset the inventory pointer
        curpos = 0;
    }
}

void G_DoReborn(void)
{
    gameaction = ga_loadlevel;  // reload the level from scratch
}

/*
====================
=
= G_DoCompleted
=
====================
*/

void G_ExitLevel(void)
{
    secretexit = false;
    gameaction = ga_completed;
}

void G_SecretExitLevel(void)
{
    secretexit = true;
    gameaction = ga_completed;
}

static void G_DoCompleted(void)
{
    static const byte afterSecret[] = { 7, 5, 5 };

    gameaction = ga_nothing;
    G_PlayerFinishLevel(0);
    prevmap = gamemap;
    if (secretexit)
    {
        gamemap = 9;
    }
    else if (gamemap == 9)
    {                           // Finished secret level
        gamemap = afterSecret[gameepisode - 1];
    }
    else if (gamemap == 8)
    {
        gameaction = ga_victory;
        return;
    }
    else
    {
        gamemap++;
    }
    gamestate = GS_INTERMISSION;
    IN_Start();
}

void G_WorldDone(void)
{
    gameaction = ga_worlddone;
}

//==========================================================================
//
// Loading and starting games: from the menu, done by G_Ticker
//
//==========================================================================

void G_DoLoadGame(int slot)
{
    SV_LoadGame(slot);
}

void G_DeferedInitNew(skill_t skill, int episode, int map)
{
    d_skill = skill;
    d_episode = episode;
    d_map = map;
    gameaction = ga_newgame;
}

void G_InitNew(skill_t skill, int episode, int map)
{
    if (skill < sk_baby)
        skill = sk_baby;
    if (skill > sk_nightmare)
        skill = sk_nightmare;
    if (episode < 1)
        episode = 1;
    if (episode > 3)
        episode = 3;
    if (map < 1)
        map = 1;
    if (map > 9)
        map = 9;
    // Force players to be initialized upon first level load
    players[0].playerstate = PST_REBORN;
    players[0].didsecret = false;
    // Set up a bunch of globals
    // MD/Heretic: the sky is in the pack, and p_mobj.cpp has the speeds of
    // the monsters' missiles.
    gameepisode = episode;
    gameskill = skill;

    G_LoadMap(map);
}
