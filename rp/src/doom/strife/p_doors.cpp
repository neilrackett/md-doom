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
// DESCRIPTION: Door animation code (opening/closing)
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.


#include "doomdef.h"
#include "m_random.h"
#include "p_local.h"
#include "s_sound.h"


//
// VERTICAL DOORS
//
// MD/Strife: the sliding ones are left out: no map of the demo has any.
//

//
// R_SoundNumForDoor
//
// villsa [STRIFE] - new function
// Set sounds associated with door
// MD/Strife: the pack has which each texture's name, DOR and more, asks for.
//
static void R_SoundNumForDoor(vldoor_t* door)
{
    static const uint8_t sounds[][2] =
    {
        { sfx_drsmto, sfx_drsmtc },     // set default sounds
        { sfx_drston, sfx_drston },     // DORS
        { sfx_drlmto, sfx_drlmtc },     // DORML
        { sfx_drsmto, sfx_drsmtc },     // DORMS
        { sfx_drlwud, sfx_drlwud },     // DORWL
        { sfx_drswud, sfx_drswud }      // DORWS
    };
    const byte *const doorsnd = (const byte *) W_CacheLumpName("DOORSND", PU_CACHE);
    sector_t *const sector = door->sector;
    int kind = 0;

    for (int i = 0; i < sector->linecount && !kind; i++)
    {
        line_t *const line = sector->lines[i];

        if (line->flags & ML_TWOSIDED)
            kind = doorsnd[hx_line_texture(line, 0, CST_TOP)];
    }
    door->opensound = sounds[kind][0];
    door->closesound = sounds[kind][1];
}

//
// T_VerticalDoor
//
void T_VerticalDoor(thinker_t* thinker)
{
    vldoor_t*   door = (vldoor_t *) thinker;
    result_e res1;
    result_e res2;

    switch(door->direction)
    {
    case 0:
        // WAITING
        if (!--door->topcountdown)
        {
            switch(door->type)
            {
            case vld_blazeRaise:
                door->direction = -1; // time to go back down
                S_StartSound(SECTOR_ORG(door->sector), sfx_bdcls);
                break;

            case vld_normal:
                door->direction = -1; // time to go back down
                // villsa [STRIFE] closesound added
                S_StartSound(SECTOR_ORG(door->sector), door->closesound);
                break;

                // villsa [STRIFE]
            case vld_shopClose:
                door->direction = 1;
                door->speed = (2*FRACUNIT);
                S_StartSound(SECTOR_ORG(door->sector), door->opensound);
                break;

            case vld_close30ThenOpen:
                door->direction = 1;

                // villsa [STRIFE] opensound added
                S_StartSound(SECTOR_ORG(door->sector), door->opensound);
                break;

            default:
                break;
            }
        }
        break;

    case 2:
        //  INITIAL WAIT
        if (!--door->topcountdown)
        {
            switch(door->type)
            {
            case vld_raiseIn5Mins:
                door->direction = 1;
                door->type = vld_normal;

                // villsa [STRIFE] opensound added
                S_StartSound(SECTOR_ORG(door->sector), door->opensound);
                break;

            default:
                break;
            }
        }
        break;

        // villsa [STRIFE]
    case -2:
        // SPLIT
        res1 = T_MovePlane(door->sector, door->speed, door->topheight, 0, 1, 1);
        res2 = T_MovePlane(door->sector, door->speed, door->topwait, 0, 0, -1);

        if(res1 == pastdest && res2 == pastdest)
        {
            door->sector->specialdata = NULL;
            P_RemoveThinker(&door->thinker);  // unlink and free
        }

        break;

    case -1:
        // DOWN
        res1 = T_MovePlane(door->sector, door->speed, door->sector->floorheight, false, 1, door->direction);
        if(res1 == pastdest)
        {
            switch(door->type)
            {
            case vld_normal:
            case vld_close:
            case vld_blazeRaise:
            case vld_blazeClose:
                door->sector->specialdata = NULL;
                P_RemoveThinker (&door->thinker);  // unlink and free
                // villsa [STRIFE] no sounds
                break;

            case vld_close30ThenOpen:
                door->direction = 0;
                door->topcountdown = TICRATE*30;
                break;

                // villsa [STRIFE]
            case vld_shopClose:
                door->direction = 0;
                door->topcountdown = TICRATE*120;
                break;

            default:
                break;
            }
        }
        else if(res1 == crushed)
        {
            switch(door->type)
            {
            case vld_blazeClose:
            case vld_close:             // DO NOT GO BACK UP!
            case vld_shopClose:     // villsa [STRIFE]
                break;

            default:
                door->direction = 1;
                // villsa [STRIFE] opensound added
                S_StartSound(SECTOR_ORG(door->sector), door->opensound);
                break;
            }
        }
        break;

    case 1:
        // UP
        res1 = T_MovePlane(door->sector,
            door->speed,
            door->topheight,
            false,1,door->direction);

        if(res1 == pastdest)
        {
            switch(door->type)
            {
            case vld_blazeRaise:
            case vld_normal:
                door->direction = 0; // wait at top
                door->topcountdown = door->topwait;
                break;

            case vld_close30ThenOpen:
            case vld_blazeOpen:
            case vld_open:
            case vld_shopClose:     // villsa [STRIFE]
                door->sector->specialdata = NULL;
                P_RemoveThinker (&door->thinker);  // unlink and free
                break;

            default:
                break;
            }
        }
        break;
    }
}


static const char nokey[] = "You don't have the key";

// MD/Strife: the lines that want a key, in a table for the room that takes
static const struct
{
    uint8_t special, card;
    const char *message;
} locks[] =
{
    // EV_DoLockedDoor
    { 99,  key_IDCard,       "You need an id card" },
    { 133, key_IDCard,       "You need an id card" },
    { 134, key_IDBadge,      "You need an id badge" },
    { 135, key_IDBadge,      "You need an id badge" },
    { 136, key_Passcard,     "You need a pass card" },
    { 137, key_Passcard,     "You need a pass card" },
    { 151, key_GoldKey,      "You need a gold key" },
    { 164, key_GoldKey,      "You need a gold key" },
    { 153, key_SilverKey,    "You need a silver key" },
    { 163, key_SilverKey,    "You need a silver key" },
    { 152, key_BrassKey,     "You need a brass key" },
    { 162, key_BrassKey,     "You need a brass key" },
    { 167, key_SeveredHand,  "Hand print not on file" },
    { 168, key_SeveredHand,  "Hand print not on file" },
    { 171, key_PrisonKey,    "You don't have the key to the prison" },
    { 172, key_Power1Key,    nokey },
    { 173, key_Power2Key,    nokey },
    { 176, key_Power3Key,    nokey },
    { 189, key_OracleKey,    nokey },
    { 191, key_MilitaryID,   nokey },
    { 192, key_WarehouseKey, nokey },
    { 223, key_MineKey,      nokey },
    // EV_VerticalDoor
    { 26,  key_IDCard,      "You need an id card to open this door" },       // DR
    { 32,  key_IDCard,      "You need an id card to open this door" },       // D1
    { 27,  key_Passcard,    "You need a pass card key to open this door" },  // DR
    { 34,  key_Passcard,    "You need a pass card key to open this door" },  // D1
    { 28,  key_IDBadge,     "You need an id badge to open this door" },      // DR
    { 33,  key_IDBadge,     "You need an id badge to open this door" },      // D1
    { 156, key_BrassKey,    "You need a brass key" },                        // D1
    { 161, key_BrassKey,    "You need a brass key" },                        // DR
    { 157, key_SilverKey,   "You need a silver key" },                       // D1
    { 160, key_SilverKey,   "You need a silver key" },                       // DR
    { 158, key_GoldKey,     "You need a gold key" },                         // D1
    { 159, key_GoldKey,     "You need a gold key" },                         // DR
    { 166, key_SeveredHand, "Hand print not on file" },                      // DR
    { 169, key_BaseKey,     nokey },                                         // DR
    { 170, key_GovsKey,     nokey },                                         // DR
    { 190, key_OrderKey,    nokey },                                         // DR
    { 217, key_CoreKey,     nokey },                                         // DR
    { 221, key_MaulerKey,   nokey },                                         // DR
    { 224, key_ChapelKey,   nokey },                                         // DR
    { 225, key_CatacombKey, nokey },                                         // DR
};

// What the player is told if the line wants a key that they don't have
static const char *LockedBy(const line_t *line, const player_t *player)
{
    for (size_t i = 0; i < arrlen(locks); i++)
        if (locks[i].special == line->special && !player->cards[locks[i].card])
            return locks[i].message;
    return NULL;
}

//
// EV_DoLockedDoor
// Move a locked door up/down
//
// [STRIFE] This game has a crap load of keys. And this function doesn't even
// deal with all of them...
//
int EV_DoLockedDoor(line_t* line, vldoor_e type, mobj_t* thing)
{
    player_t* p;

    p = thing->player;

    if(!p)
        return 0;

    if (const char *const locked = LockedBy(line, p))
    {
        p->message = locked;
        S_StartSound(NULL, sfx_oof);
        return 0;
    }

    return EV_DoDoor(line,type);
}


//
// EV_DoDoor
//

int EV_DoDoor(line_t* line, vldoor_e type, int tag)
{
    int         secnum, rtn;
    sector_t*   sec;
    vldoor_t*   door;

    secnum = -1;
    rtn = 0;

    if (line)
        tag = line->tag;
    while((secnum = P_FindSectorFromTag(tag,secnum)) >= 0)
    {
        sec = &sectors[secnum];
        if(sec->specialdata)
            continue;


        // new door thinker
        rtn = 1;
        door = P_NewThinker(sizeof(*door));
        P_AddThinker (&door->thinker);
        sec->specialdata = door;

        door->thinker.function = T_VerticalDoor;
        door->sector = sec;
        door->type = type;
        door->topwait = VDOORWAIT;
        door->speed = VDOORSPEED;
        R_SoundNumForDoor(door);    // villsa [STRIFE] set door sounds

        switch(type)
        {
            // villsa [STRIFE] new door type
        case vld_splitOpen:
            door->direction = -2;
            door->topheight = P_FindLowestCeilingSurrounding(sec);
            door->topheight -= 4*FRACUNIT;
            door->speed = FRACUNIT;
            // yes, it using topwait to get the floor height
            door->topwait = P_FindLowestFloorSurrounding(sec);
            if(door->topheight == sec->ceilingheight)
                continue;

            S_StartSound(SECTOR_ORG(sec), door->opensound);
            break;

            // villsa [STRIFE] new door type
        case vld_splitRaiseNearest:
            door->direction = -2;
            door->topheight = P_FindLowestCeilingSurrounding(sec);
            door->topheight -= 4*FRACUNIT;
            door->speed = FRACUNIT;
            // yes, it using topwait to get the floor height
            door->topwait = P_FindHighestFloorSurrounding(sec);
            if(door->topheight == sec->ceilingheight)
                continue;

            S_StartSound(SECTOR_ORG(sec), door->opensound);
            break;

        case vld_blazeClose:
        case vld_shopClose:     // villsa [STRIFE]
            door->topheight = P_FindLowestCeilingSurrounding(sec);
            door->topheight -= 4*FRACUNIT;
            door->direction = -1;
            door->speed = VDOORSPEED * 4;
            S_StartSound(SECTOR_ORG(door->sector), sfx_bdcls);
            break;

        case vld_close:
            door->topheight = P_FindLowestCeilingSurrounding(sec);
            door->topheight -= 4*FRACUNIT;
            door->direction = -1;

            // villsa [STRIFE] set door sounds
            S_StartSound(SECTOR_ORG(door->sector), door->opensound);
            break;

        case vld_close30ThenOpen:
            door->topheight = sec->ceilingheight;
            door->direction = -1;

            // villsa [STRIFE] set door sounds
            S_StartSound(SECTOR_ORG(door->sector), door->closesound);
            break;

        case vld_blazeRaise:
        case vld_blazeOpen:
            door->direction = 1;
            door->topheight = P_FindLowestCeilingSurrounding(sec);
            door->topheight -= 4*FRACUNIT;
            door->speed = VDOORSPEED * 4;
            if (door->topheight != sec->ceilingheight)
                S_StartSound(SECTOR_ORG(door->sector), sfx_bdopn);
            break;

        case vld_normal:
        case vld_open:
            door->direction = 1;
            door->topheight = P_FindLowestCeilingSurrounding(sec);
            door->topheight -= 4*FRACUNIT;

            if(door->topheight != sec->ceilingheight)
                S_StartSound(SECTOR_ORG(door->sector), door->opensound);
            break;

        default:
            break;
        }

    }
    return rtn;
}

//
// EV_ClearForceFields
//
// villsa [STRIFE] new function
//
boolean EV_ClearForceFields(line_t* line)
{
    int         secnum;
    sector_t*   sec;
    int         i;
    line_t*     secline;
    boolean     ret = false;

    secnum = -1;

    while((secnum = P_FindSectorFromLineTag(line,secnum)) >= 0)
    {
        sec = &sectors[secnum];

        line->special = 0;
        ret = true;

        // haleyjd 09/18/10: fixed to continue w/linecount == 0, not return
        for(i = 0; i < sec->linecount; i++)
        {
            secline = sec->lines[i];
            if(!(secline->flags & ML_TWOSIDED))
                continue;
            if(secline->special != 148)
                continue;

            hx_set_line_blocking(secline, false);
            secline->special = 0;
            hx_set_line_texture(secline, 0, CST_MID, 0);
            hx_set_line_texture(secline, 1, CST_MID, 0);
        }
    }

    return ret;
}


//
// EV_VerticalDoor : open a door manually, no tag value
//
// [STRIFE] Tons of new door types were added.
//
void EV_VerticalDoor(line_t* line, mobj_t* thing)
{
    player_t*   player;
    sector_t*   sec;
    vldoor_t*   door;

    // only front sides can be used

    //  Check for locks
    player = thing->player;

    // haleyjd 09/15/10: [STRIFE] myriad checks here...
    const char *locked = LockedBy(line, player);

    switch(line->special)
    {
        // villsa [STRIFE] added 09/15/10
    case 165:
        locked = "That doesn't seem to work";
        break;

    case 205: // DR "Only in retail"
        locked = "THIS AREA IS ONLY AVAILABLE IN THE RETAIL VERSION OF STRIFE";
        break;

    case 213: // DR Chalice door
        if(!P_PlayerHasItem(player, MT_INV_CHALICE))
            locked = "You need the chalice!";
        break;

    case 232: // DR Oracle Pass door
        if(!(player->questflags & QF_QUEST18))
            locked = "You need the Oracle Pass!";
        break;
    }
    if (locked)
    {
        player->message = locked;
        S_StartSound(NULL, sfx_oof);
        return;
    }

    // if the sector has an active thinker, use it
    sec = line->backsector;

    if (sec->specialdata)
    {
        door = (vldoor_t *) sec->specialdata.get();
        // [STRIFE] Adjusted to handle linetypes handled here by Strife.
        // BUG: Not all door types are checked here. This means that certain
        // door lines are allowed to fall through and start a new thinker on the
        // sector! This is why some doors can become jammed in Strife - stuck in
        // midair, or unable to be opened at all. Multiple thinkers will fight
        // over how to move the door. They should have added a default return if
        // they weren't going to handle this unconditionally...
        switch(line->special)
        {
        case 1:         // ONLY FOR "RAISE" DOORS, NOT "OPEN"s
        case 26:
        case 27:
        case 28:
        case 117:
        case 159:       // villsa
        case 160:       // haleyjd
        case 161:       // villsa
        case 166:       // villsa
        case 169:       // villsa
        case 170:       // villsa
        case 190:       // villsa
        case 213:       // villsa
        case 232:       // villsa
            if(door->direction == -1)
                door->direction = 1;    // go back up
            else
            {
                if (!thing->player)
                    return;

                // When is a door not a door?
                // In Vanilla, door->direction is set, even though
                // "specialdata" might not actually point at a door.
                // MD/Strife: which is left alone if it is neither.

                if (door->thinker.function == T_VerticalDoor)
                {
                    door->direction = -1;   // start going down immediately
                }
                else if (door->thinker.function == T_PlatRaise)
                {
                    // Erm, this is a plat, not a door.
                    // The direction field in vldoor_t corresponds to the wait
                    // field in plat_t.  Let's set that to -1 instead.
                    ((plat_t *) door)->wait = -1;
                }
            }
            return;
        default:
            break;
        }
    }

    // haleyjd 09/15/10: [STRIFE] Removed DOOM door sounds

    // new door thinker
    door = P_NewThinker(sizeof(*door));
    P_AddThinker (&door->thinker);
    sec->specialdata = door;
    door->thinker.function = T_VerticalDoor;
    door->sector = sec;
    door->direction = 1;
    door->speed = VDOORSPEED;
    door->topwait = VDOORWAIT;
    R_SoundNumForDoor(door);   // haleyjd 09/15/10: [STRIFE] Get door sounds

    // for proper sound - [STRIFE] - verified complete
    switch(line->special)
    {
    case 117:   // BLAZING DOOR RAISE
    case 118:   // BLAZING DOOR OPEN
        S_StartSound(SECTOR_ORG(sec), sfx_bdopn);
        break;

    default:    // NORMAL DOOR SOUND
        S_StartSound(SECTOR_ORG(sec), door->opensound);
        break;
    }

    // haleyjd: [STRIFE] - verified all.
    switch(line->special)
    {
    case 1:
    case 26:
    case 27:
    case 28:
        door->type = vld_normal;
        break;

    case 31:
    case 32:
    case 33:
    case 34:
    case 156:   // villsa [STRIFE]
    case 157:   // villsa [STRIFE]
    case 158:   // villsa [STRIFE]
        door->type = vld_open;
        line->special = 0;
        break;

    case 117:   // blazing door raise
        door->type = vld_blazeRaise;
        door->speed = VDOORSPEED*4;
        break;

    case 118:   // blazing door open
        door->type = vld_blazeOpen;
        line->special = 0;
        door->speed = VDOORSPEED*4;
        break;

    default:
        // haleyjd: [STRIFE] pretty important to have this here!
        door->type = vld_normal;
        break;
    }

    // find the top and bottom of the movement range
    door->topheight = P_FindLowestCeilingSurrounding(sec);
    door->topheight -= 4*FRACUNIT;
}


//
// Spawn a door that closes after 30 seconds
//
void P_SpawnDoorCloseIn30 (sector_t* sec)
{
    vldoor_t*   door;

    door = P_NewThinker(sizeof(*door));

    P_AddThinker (&door->thinker);

    sec->specialdata = door;
    sec->special = 0;

    door->thinker.function = T_VerticalDoor;
    door->sector = sec;
    door->direction = 0;
    door->type = vld_normal;
    door->speed = VDOORSPEED;
    door->topcountdown = 30 * TICRATE;
}

//
// Spawn a door that opens after 5 minutes
//
void
P_SpawnDoorRaiseIn5Mins
( sector_t*     sec,
  int           secnum )
{
    vldoor_t*   door;

    door = P_NewThinker(sizeof(*door));

    P_AddThinker (&door->thinker);

    sec->specialdata = door;
    sec->special = 0;

    door->thinker.function = T_VerticalDoor;
    door->sector = sec;
    door->direction = 2;
    door->type = vld_raiseIn5Mins;
    door->speed = VDOORSPEED;
    door->topheight = P_FindLowestCeilingSurrounding(sec);
    door->topheight -= 4*FRACUNIT;
    door->topwait = VDOORWAIT;
    door->topcountdown = 5 * 60 * TICRATE;
}
