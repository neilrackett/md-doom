//
// Copyright(C) 1993-1996 Id Software, Inc.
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
// DESCRIPTION:  none
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

// What is left of it with one player and no demos, but for what Raven's games
// have as well, which is in raven/g_tic.cpp.

#include "doomdef.h"
#include "am_map.h"
#include "hx_main.h"
#include "m_random.h"
#include "p_local.h"
#include "s_sound.h"

// Ammunition amounts for each weapon.
static const int16_t maxammo[NUMAMMO] =
{
    250, // bullets
    50,  // electric bolts
    25,  // poison bolts
    400, // cells
    100, // missiles
    30,  // hegrenades
    16   // wpgrenades
};

boolean stonecold;              // villsa [STRIFE]

const hxthing_t *riftSpots[MAXRIFTSPOTS];

static skill_t d_skill;

static int destmap;             // villsa [STRIFE] current destination map when exiting
static int riftdest;            // haleyjd 08/24/10: [STRIFE] rift spot to go to
static angle_t riftangle;       // haleyjd 08/24/10: [STRIFE] angle to face there

static void G_InitNew(void);
static void G_DoCompleted(void);

//
// G_DoAction
//
// The changes to the game's state that G_Ticker leaves to here
//
void G_DoAction(gameaction_t action)
{
    switch (action)
    {
    case ga_newgame:
        G_InitNew();
        break;
    case ga_completed:
        G_DoCompleted();
        break;
    }
}

//
// G_PlayerReborn
// Called after a player dies
// almost everything is cleared and initialized
//
// [STRIFE] Small changes for allegiance, inventory, health auto-use, and
// mission objective.
//
void G_PlayerReborn(int player)
{
    player_t *const p = &players[player];

    memset((void *) p, 0, sizeof(*p));

    p->usedown              = true;     // don't do anything immediately
    p->attackdown           = true;
    p->inventorydown        = true;     // villsa [STRIFE]
    p->playerstate          = PST_LIVE;
    p->health               = 100;
    p->readyweapon          = wp_fist;  // villsa [STRIFE] default to fists
    p->pendingweapon        = wp_fist;
    p->weaponowned[wp_fist] = true;
    p->cheats               = CF_AUTOHEALTH;
    p->centerview           = true;

    for (int i = 0; i < NUMAMMO; i++)
        p->maxammo[i] = maxammo[i];

    // [STRIFE] clear inventory
    for (int i = 0; i < NUMINVENTORY; i++)
        p->inventory[i].type = NUMMOBJTYPES;

    // villsa [STRIFE]: Default objective
    P_SetObjective(0);
}

//
// G_DoReborn
//
// [STRIFE] Reborn level load: as it was when the player came into it.
//
void G_DoReborn(void)
{
    SV_LoadGame(SV_GetRebornSlot());
}

//
// G_RiftExitLevel
//
// haleyjd 20100824: [STRIFE] New function
// * Called from some exit linedefs to exit to a specific riftspot in the
//   given destination map.
//
void G_RiftExitLevel(int map, int spot, angle_t angle)
{
    gameaction = ga_completed;

    // special handling for post-Sigil map changes
    if (players[0].weaponowned[wp_sigil])
    {
        if (map == 3)           // Front Base -> Abandoned Front Base
            map = 30;
        if (map == 7)           // Castle -> New Front Base
            map = 10;
    }

    riftangle = angle;
    riftdest = spot;
    destmap = map;
}

//
// G_ExitLevel
//
// haleyjd 20100824: [STRIFE]:
// * Default to next map in numeric order; init destmap and riftdest.
//
void G_ExitLevel(int dest)
{
    destmap = dest ? dest : gamemap + 1;
    riftdest = 0;
    gameaction = ga_completed;
}

//
// G_StartFinale
//
// This replaced G_SecretExitLevel in Strife. I don't know that it's actually
// used anywhere in the game, but it *is* usable in mods via linetype 124,
// W1 Start Finale.
//
void G_StartFinale(void)
{
    gameaction = ga_victory;
}

//
// G_DoCompleted
//
// haleyjd 20100823: [STRIFE]:
// * Removed G_PlayerFinishLevel and just sets some powerup states.
// MD/Strife: and G_DoWorldDone, which is what comes next.
//
static void G_DoCompleted(void)
{
    player_t *const p = &players[0];
    const int time = leveltime;
    const uint32_t seen = p->mo->flags & (MF_SHADOW | MF_MVIS);

    // MD/Strife: the demo has no other levels
    if (destmap < FIRSTMAP || destmap > LASTMAP)
        destmap = STARTMAP;

    // [STRIFE] restore pw_allmap power from mapstate cache
    p->powers[pw_allmap] = p->mapstate[destmap];
    stonecold = false;          // villsa [STRIFE]
    AM_Stop();

    // [STRIFE] HUB SAVE, HUB LOAD
    SV_MapTeleport(destmap, 0);

    // [STRIFE] leveltime carries over between maps
    leveltime = time;

    // Remember Shadowarmor across hub loads
    p->mo->flags = (p->mo->flags & ~(MF_SHADOW | MF_MVIS)) | seen;

    // G_RiftPlayer
    // haleyjd 20100824: [STRIFE] New function
    // Teleports the player to the appropriate rift spot.
    if (riftdest > 0 && riftdest <= MAXRIFTSPOTS && riftSpots[riftdest - 1])
    {
        const hxthing_t *const spot = riftSpots[riftdest - 1];

        P_TeleportMove(p->mo, spot->x * FRACUNIT, spot->y * FRACUNIT);
        p->mo->angle = riftangle;
    }
    p->mo->health = p->health;

    // [STRIFE] HUB SAVE: this is what dying goes back to
    SV_SaveGame(SV_GetRebornSlot(), "TEMP GAME");
}

//
// Loading and starting games: from the menu, done by G_Ticker
//

void G_DoLoadGame(int slot)
{
    SV_LoadGame(slot);
}

void G_DeferedInitNew(skill_t skill)
{
    d_skill = skill;
    gameaction = ga_newgame;
}

//
// G_InitNew
//
// MD/Strife: the sky is in the pack, and P_SetMobjState (p_mobj.cpp) has how
// fast the monsters are at each skill.
//
static void G_InitNew(void)
{
    SV_InitBaseSlot();
    // force players to be initialized upon first level load
    players[0].playerstate = PST_REBORN;
    gameskill = d_skill;

    G_LoadMap(STARTMAP);
    SV_SaveGame(SV_GetRebornSlot(), "TEMP GAME");
}
