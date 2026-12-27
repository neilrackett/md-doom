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



// MD/Hexen: what is left of g_game.c with one player and no demos, but for
// what MD/Heretic has as well, which is in raven/g_tic.cpp.

#include <string.h>
#include "m_random.h"
#include "h2def.h"
#include "s_sound.h"
#include "p_local.h"
#include "hx_main.h"

pclass_t PlayerClass[MAXPLAYERS];

int LeaveMap;
static int LeavePosition;

static skill_t TempSkill;
static int TempMap;

//==========================================================================
//
// G_DoAction
//
// The changes to the game's state that G_Ticker leaves to here
//
//==========================================================================

static void G_DoNewGame(void);
static void G_DoCompleted(void);

void G_DoAction(gameaction_t action)
{
    switch (action)
    {
        case ga_initnew:
            SV_InitBaseSlot();
            G_InitNew(TempSkill, 1, TempMap);
            break;
        case ga_newgame:
            G_DoNewGame();
            break;
        case ga_singlereborn:
            SV_LoadGame(SV_GetRebornSlot());
            SB_SetClassData();
            break;
        case ga_leavemap:
            SV_MapTeleport(LeaveMap, LeavePosition);
            gamestate = GS_LEVEL;
            break;
        case ga_completed:
            G_DoCompleted();
            break;
    }
}

//==========================================================================
//
// G_PlayerExitMap
//
// Called when the player leaves a map.
//
//==========================================================================

void G_PlayerExitMap(int playerNumber)
{
    int i;
    player_t *player;
    int flightPower;

    player = &players[playerNumber];

    // Strip all current powers (retain flight)
    flightPower = player->powers[pw_flight];
    memset(player->powers, 0, sizeof(player->powers));
    player->powers[pw_flight] = flightPower;

    {
        if (P_GetMapCluster(gamemap) != P_GetMapCluster(LeaveMap))
        {                       // Entering new cluster
            // Strip all keys
            player->keys = 0;

            // Strip flight artifact
            for (i = 0; i < 25; i++)
            {
                player->powers[pw_flight] = 0;
                P_PlayerUseArtifact(player, arti_fly);
            }
            player->powers[pw_flight] = 0;
        }
    }

    if (player->morphTics)
    {
        player->readyweapon = player->mo->special1.i;     // Restore weapon
        player->morphTics = 0;
    }
    player->messageTics = 0;
    player->lookdir = 0;
    player->mo->flags &= ~MF_SHADOW;    // Remove invisibility
    player->extralight = 0;     // Remove weapon flashes
    player->fixedcolormap = 0;  // Remove torch
    player->damagecount = 0;    // No palette changes
    player->bonuscount = 0;
    player->poisoncount = 0;
}

//==========================================================================
//
// G_PlayerReborn
//
// Called after a player dies.  Almost everything is cleared and
// initialized.
//
//==========================================================================

void G_PlayerReborn(int player)
{
    player_t *p;
    int killcount, itemcount, secretcount;
    unsigned int worldTimer;

    killcount = players[player].killcount;
    itemcount = players[player].itemcount;
    secretcount = players[player].secretcount;
    worldTimer = players[player].worldTimer;

    p = &players[player];
    memset((void *) p, 0, sizeof(*p));

    players[player].killcount = killcount;
    players[player].itemcount = itemcount;
    players[player].secretcount = secretcount;
    players[player].worldTimer = worldTimer;
    players[player].pclass = PlayerClass[player];

    p->usedown = p->attackdown = true;  // don't do anything immediately
    p->playerstate = PST_LIVE;
    p->health = MAXHEALTH;
    p->readyweapon = p->pendingweapon = WP_FIRST;
    p->weaponowned[WP_FIRST] = true;
    p->messageTics = 0;
    p->lookdir = 0;
    localQuakeHappening[player] = false;
    if (p == &players[consoleplayer])
    {
        inv_ptr = 0;            // reset the inventory pointer
        curpos = 0;
    }
}

//==========================================================================
//
// G_DoReborn
//
//==========================================================================

void G_DoReborn(void)
{
    // Use the reborn code if the slot is available, or start a new game if
    // there's no reborn info
    gameaction = SV_RebornSlotAvailable() ? ga_singlereborn : ga_newgame;
}

//==========================================================================
//
// G_StartNewInit
//
//==========================================================================

void G_StartNewInit(void)
{
    SV_InitBaseSlot();
    SV_ClearRebornSlot();
    P_ACSInitNewGame();
}

//==========================================================================
//
// G_TeleportNewMap
//
// Works just like normal map to map teleporting, but doesn't do any
// interlude stuff.
//
//==========================================================================

void G_TeleportNewMap(int map, int position)
{
    gameaction = ga_leavemap;
    LeaveMap = map;
    LeavePosition = position;
}

//==========================================================================
//
// G_Completed
//
// Starts intermission routine, which is used only during hub exits.
//
//==========================================================================

void G_Completed(int map, int position)
{
    // MD/Hexen: rather than counting maps, whether there is a pack for it
    if (map != -1 && !P_GetMapCluster(map))
    {
        P_SetMessage(&players[consoleplayer], "ACCESS DENIED -- DEMO", true);
        S_StartSound(NULL, SFX_CHAT);
        return;
    }

    gameaction = ga_completed;
    LeaveMap = map;
    LeavePosition = position;
}

static void G_DoCompleted(void)
{
    G_PlayerExitMap(0);
    if (LeaveMap == -1 && LeavePosition == -1)
    {
        gameaction = ga_victory;
        return;
    }
    gamestate = GS_INTERMISSION;
    IN_Start();
}

//==========================================================================
//
// Loading and starting games: from the menu, done by G_Ticker
//
//==========================================================================

void G_DoLoadGame(int slot)
{
    SV_LoadGame(slot);
    SV_UpdateRebornSlot();      // Copy the base slot to the reborn slot
    SB_SetClassData();
}

void G_DeferredNewGame(skill_t skill)
{
    TempSkill = skill;
    gameaction = ga_newgame;
}

static void G_DoNewGame(void)
{
    G_StartNewInit();
    G_InitNew(TempSkill, 1, 1);
}

void G_DeferedInitNew(skill_t skill, int episode, int map)
{
    TempSkill = skill;
    TempMap = map;
    gameaction = ga_initnew;
}

void G_InitNew(skill_t skill, int episode, int map)
{
    if (skill < sk_baby)
        skill = sk_baby;
    if (skill > sk_nightmare)
        skill = sk_nightmare;
    // Force players to be initialized upon first level load
    players[0].playerstate = PST_REBORN;
    players[0].worldTimer = 0;

    // Set up a bunch of globals
    gameepisode = episode;
    gameskill = skill;

    G_LoadMap(map);
}
