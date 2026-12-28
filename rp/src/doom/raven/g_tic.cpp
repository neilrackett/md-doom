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
//
// MD/Hexen and MD/Heretic: what is left of their g_game.c with one player and
// no demos, as far as both have it. The command for a tic is built just before
// the tic is run (hx_main.cpp).
// Copyright (C) 2026 Neil Rackett, SPDX-License-Identifier: GPL-3.0-or-later,
// for the changes.

#include "game.h"
#include "am_map.h"
#include "s_sound.h"
#include "doomkeys.h"
#include "i_input.h"
#include "m_controls.h"
#include "m_misc.h"
#include "m_random.h"
#include "p_local.h"
#include "hx_main.h"

#define SLOWTURNTICS 6
#define MAX_MOUSE_BUTTONS 8

gameaction_t gameaction;
gamestate_t gamestate;
skill_t gameskill;
int gameepisode = 1;
int gamemap;

boolean paused;
static boolean sendpause;       // send a pause event next tic
static boolean sendsave;        // send a save event next tic
boolean usergame;               // ok to save / end game

player_t players[MAXPLAYERS];

int mouseSensitivity = 5;

// How fast each of Hexen's classes is, the pig last. Heretic's one player is
// what Hexen's cleric is, and so is Strife's.
#if HEXEN
#define SPEEDS(player) (player)->pclass
static const int8_t MaxPlayerMove[NUMCLASSES] = { 0x3C, 0x32, 0x2D, 0x31 };
static const int8_t forwardmove[NUMCLASSES][2] = {
    {0x1D, 0x3C},
    {0x19, 0x32},
    {0x16, 0x2E},
    {0x18, 0x31}
};
static const int8_t sidemove[NUMCLASSES][2] = {
    {0x1B, 0x3B},
    {0x18, 0x28},
    {0x15, 0x25},
    {0x17, 0x27}
};
#else
#define SPEEDS(player) 0
static const int8_t MaxPlayerMove[1] = { 0x32 };
static const int8_t forwardmove[1][2] = { {0x19, 0x32} };
static const int8_t sidemove[1][2] = { {0x18, 0x28} };
#endif
static const int16_t angleturn[3] = { 640, 1280, 320 }; // + slow turn

boolean gamekeydown[NUMKEYS];
static int turnheld;            // for accelerative turning
#if !STRIFE
static int lookheld;            // and looking
#endif
static boolean mousearray[MAX_MOUSE_BUTTONS + 1];
#define mousebuttons (&mousearray[1])   // allow [-1]
static int mousex, mousey;      // mouse values are used once
static int next_weapon;

static int savegameslot;
static char savedescription[32];
static int GameLoadSlot;

#if !STRIFE
static int inventoryTics;
boolean usearti = true;
#endif

extern "C" void I_MD_AddSticks(int *forward, int *side, short *turn);

//=============================================================================

#if !STRIFE
// Artifacts with keys of their own
static const struct
{
    key_type_t *key;
    uint8_t arti;
} arti_keys[] = {
#if HEXEN
    {&key_arti_all, NUMARTIFACTS},      // Use one of each artifact
    {&key_arti_health, arti_health},
    {&key_arti_poisonbag, arti_poisonbag},
    {&key_arti_blastradius, arti_blastradius},
    {&key_arti_teleport, arti_teleport},
    {&key_arti_teleportother, arti_teleportother},
    {&key_arti_egg, arti_egg},
    {&key_arti_invulnerability, arti_invulnerability},
#else // Backspace, as in 1994, and three of those keys for the like of it
    {&key_arti_all, arti_tomeofpower},
    {&key_arti_health, arti_health},
    {&key_arti_poisonbag, arti_firebomb},
    {&key_arti_teleport, arti_teleport},
#endif
};
#endif

// The weapons, in the order that cycling goes through them
#if HEXEN
static const uint8_t weapon_order[] = {WP_FIRST, WP_SECOND, WP_THIRD, WP_FOURTH};
#elif STRIFE
static const uint8_t weapon_order[] = {
    wp_fist, wp_poisonbow, wp_elecbow, wp_rifle, wp_missile, wp_wpgrenade,
    wp_hegrenade, wp_flame, wp_torpedo, wp_mauler, wp_sigil
};
#define WP_NOCHANGE wp_nochange
#else
static const uint8_t weapon_order[] = {
    wp_staff, wp_gauntlets, wp_goldwand, wp_crossbow, wp_blaster, wp_skullrod,
    wp_phoenixrod, wp_mace
};
#define WP_NOCHANGE wp_nochange
#define morphTics chickenTics
#endif

static int limited(int move, int most)
{
    return move > most ? most : move < -most ? -most : move;
}

static boolean WeaponSelectable(const player_t *plr, int weapon)
{
    if (!plr->weaponowned[weapon])
        return false;
#if STRIFE
    // These must match the weapon-switching rules in P_PlayerThink()
    const int ammo = weaponinfo[weapon].ammo;

    return weaponinfo[weapon].availabledemo
        && (ammo == am_noammo || plr->ammo[ammo] >= (weapon == wp_torpedo ? 30 : 1));
#else
    return true;
#endif
}

static int NextWeapon(const player_t *plr)
{
    const int count = arrlen(weapon_order);
    const int current = plr->pendingweapon == WP_NOCHANGE ? plr->readyweapon : plr->pendingweapon;
    int start = 0;

    while (start < count - 1 && weapon_order[start] != current)
        start++;
    int i = start;
    do
    {
        i = (i + next_weapon + count) % count;
    }
    while (i != start && !WeaponSelectable(plr, weapon_order[i]));
#if HERETIC
    // the staff's key goes from one of these to the other
    if (weapon_order[i] == wp_gauntlets)
        return wp_staff;
#elif STRIFE
    // and so do three of these, whose other kinds come last
    switch (weapon_order[i])
    {
    case wp_poisonbow:
        return wp_elecbow;
    case wp_wpgrenade:
        return wp_hegrenade;
    case wp_torpedo:
        return wp_mauler;
    }
#endif
    return weapon_order[i];
}

//==========================================================================
//
// G_BuildTiccmd
//
// Builds a ticcmd from all of the available inputs.
//
//==========================================================================

void G_BuildTiccmd(ticcmd_t *cmd, int maketic)
{
    player_t *const plr = &players[consoleplayer];
    const int pClass = SPEEDS(plr);
    const boolean strafe = gamekeydown[key_strafe] || mousebuttons[mousebstrafe];
#if STRIFE // villsa [STRIFE] disable running if low on health
    const int speed = gamekeydown[key_speed] && plr->health > 15 ? 1 : 0;
#else
    const int speed = gamekeydown[key_speed] ? 1 : 0;
    int look = 0, flyheight = 0;
#endif
    int forward = 0, side = 0;

    memset(cmd, 0, sizeof(*cmd));

    // use two stage accelerative turning on the keyboard and joystick
    if (gamekeydown[key_right] || gamekeydown[key_left])
        turnheld++;
    else
        turnheld = 0;
    const int turn = angleturn[turnheld < SLOWTURNTICS ? 2 : speed];

#if !STRIFE
    if (gamekeydown[key_lookdown] || gamekeydown[key_lookup])
        lookheld++;
    else
        lookheld = 0;
    const int lspeed = lookheld < SLOWTURNTICS ? 1 : 2;
#endif

    // let movement keys cancel each other out
    if (strafe)
    {
        if (gamekeydown[key_right])
            side += sidemove[pClass][speed];
        if (gamekeydown[key_left])
            side -= sidemove[pClass][speed];
        side += mousex * 2;
    }
    else
    {
        if (gamekeydown[key_right])
            cmd->angleturn -= turn;
        if (gamekeydown[key_left])
            cmd->angleturn += turn;
        cmd->angleturn -= mousex * 0x8;
    }
    if (gamekeydown[key_up] || mousebuttons[mousebforward])
        forward += forwardmove[pClass][speed];
    if (gamekeydown[key_down])
        forward -= forwardmove[pClass][speed];
    if (gamekeydown[key_straferight])
        side += sidemove[pClass][speed];
    if (gamekeydown[key_strafeleft])
        side -= sidemove[pClass][speed];
    forward += mousey;
    mousex = mousey = 0;

    // A gamepad's sticks
    short sticks = 0;
    I_MD_AddSticks(&forward, &side, &sticks);
    cmd->angleturn += sticks;

#if STRIFE
    // villsa [STRIFE] look up, down and center keys; running does the last
    if (gamekeydown[key_lookup])
        cmd->buttons2 |= BT2_LOOKUP;
    if (gamekeydown[key_lookdown])
        cmd->buttons2 |= BT2_LOOKDOWN;
    if (gamekeydown[key_lookcenter] || gamekeydown[key_speed])
        cmd->buttons2 |= BT2_CENTERVIEW;
    if (gamekeydown[key_jump])
        cmd->buttons2 |= BT2_JUMP;

    // villsa [STRIFE] inventory use and drop keys, and use medkit
    if (gamekeydown[key_invuse] && plr->numinventory > 0)
        cmd->buttons2 |= BT2_INVUSE;
    if (gamekeydown[key_invdrop] && plr->numinventory > 0)
        cmd->buttons2 |= BT2_INVDROP;
    if (gamekeydown[key_usehealth])
        cmd->buttons2 |= BT2_HEALTH;
    if (cmd->buttons2 & (BT2_INVUSE | BT2_INVDROP))
        cmd->inventory = plr->inventorycursor + 1;
#else
    // Look up/down/center keys
    if (gamekeydown[key_lookup])
        look = lspeed;
    if (gamekeydown[key_lookdown])
        look = -lspeed;
    if (gamekeydown[key_lookcenter])
        look = TOCENTER;

    // Fly up/down/drop keys
    if (gamekeydown[key_flyup])
        flyheight = 5;          // note that the actual flyheight will be twice this
    if (gamekeydown[key_flydown])
        flyheight = -5;
    if (gamekeydown[key_flycenter])
        flyheight = look = TOCENTER;

    // Use artifact key
    if (gamekeydown[key_useartifact])
    {
        if (gamekeydown[key_speed])
        {
            if (plr->inventory[inv_ptr].type != arti_none)
            {                   // Skip an artifact
                gamekeydown[key_useartifact] = false;
                P_PlayerNextArtifact(plr);
            }
        }
        else if (inventory)
        {
            plr->readyArtifact = plr->inventory[inv_ptr].type;
            inventory = false;
            usearti = false;
        }
        else if (usearti)
        {
            cmd->arti = plr->inventory[inv_ptr].type;
            usearti = false;
        }
    }
#if HEXEN
    cmd->arti &= AFLAG_MASK;
    if (gamekeydown[key_jump])
        cmd->arti |= AFLAG_JUMP;
    if (mn_SuicideConsole)
    {
        cmd->arti |= AFLAG_SUICIDE;
        mn_SuicideConsole = false;
    }
#endif

    // Artifact hot keys
    for (size_t i = 0; i < arrlen(arti_keys) && !cmd->arti; i++)
    {
        const int key = *arti_keys[i].key, arti = arti_keys[i].arti;
        if (!gamekeydown[key]
            || (arti == arti_health && plr->mo->health >= MAXHEALTH)
#if HERETIC
            || (arti == arti_tomeofpower && plr->powers[pw_weaponlevel2])
#endif
            || (arti == arti_invulnerability && plr->powers[pw_invulnerability]))
            continue;
        gamekeydown[key] = false;
        cmd->arti = arti;
    }
#endif

    // buttons
    if (gamekeydown[key_fire] || mousebuttons[mousebfire])
        cmd->buttons |= BT_ATTACK;
    if (gamekeydown[key_use])
        cmd->buttons |= BT_USE;

    // Weapon cycling. Switch to previous or next weapon.
    // (Disabled when player is a pig or a chicken).
    int weapon = -1;
#if STRIFE
    if (next_weapon && gamestate == GS_LEVEL)
#else
    if (next_weapon && gamestate == GS_LEVEL && !plr->morphTics)
#endif
    {
        weapon = NextWeapon(plr);
    }
    else
    {
        const key_type_t keys[] = {
            key_weapon1, key_weapon2, key_weapon3, key_weapon4,
#if !HEXEN
            key_weapon5, key_weapon6, key_weapon7,
#endif
#if STRIFE
            key_weapon8
#endif
        };
        for (int i = 0; i < (int) arrlen(keys) && weapon < 0; i++)
            if (gamekeydown[keys[i]])
                weapon = i;
    }
    next_weapon = 0;
    if (weapon >= 0)
        cmd->buttons |= BT_CHANGE | weapon << BT_WEAPONSHIFT;

    forward = limited(forward, MaxPlayerMove[pClass]);
    side = limited(side, MaxPlayerMove[pClass]);
#if HEXEN
    if (plr->powers[pw_speed] && !plr->morphTics)
    {                           // Adjust for a player with a speed artifact
        forward = (3 * forward) >> 1;
        side = (3 * side) >> 1;
    }
#endif
    cmd->forwardmove = forward;
    cmd->sidemove = side;
#if !STRIFE
    if (plr->playerstate == PST_LIVE)
    {
        if (look < 0)
            look += 16;
        cmd->lookfly = look;
    }
    if (flyheight < 0)
        flyheight += 16;
    cmd->lookfly |= flyheight << 4;
#endif

    // special buttons
    if (sendpause)
    {
        sendpause = false;
        cmd->buttons = BT_SPECIAL | BTS_PAUSE;
    }
    if (sendsave)
    {
        sendsave = false;
        cmd->buttons = BT_SPECIAL | BTS_SAVEGAME | (savegameslot << BTS_SAVESHIFT);
    }
}

//==========================================================================
//
// G_ClearInput
//
// For the start of a level
//
//==========================================================================

void G_ClearInput(void)
{
    memset(gamekeydown, 0, sizeof(gamekeydown));
    memset(mousearray, 0, sizeof(mousearray));
    mousex = mousey = 0;
    sendpause = sendsave = paused = false;
}

#if !STRIFE
//==========================================================================
//
// Inventory
//
//==========================================================================

static boolean InventoryMoveLeft()
{
    inventoryTics = 5 * 35;
    if (!inventory)
    {
        inventory = true;
        return false;
    }
    inv_ptr--;
    if (inv_ptr < 0)
    {
        inv_ptr = 0;
    }
    else
    {
        curpos--;
        if (curpos < 0)
        {
            curpos = 0;
        }
    }
    return true;
}

static boolean InventoryMoveRight()
{
    player_t *plr;

    plr = &players[consoleplayer];
    inventoryTics = 5 * 35;
    if (!inventory)
    {
        inventory = true;
        return false;
    }
    inv_ptr++;
    if (inv_ptr >= plr->inventorySlotNum)
    {
        inv_ptr--;
        if (inv_ptr < 0)
            inv_ptr = 0;
    }
    else
    {
        curpos++;
        if (curpos > 6)
        {
            curpos = 6;
        }
    }
    return true;
}
#endif

//==========================================================================
//
// G_Responder
//
// Get info needed to make ticcmd_ts for the players.
//
//==========================================================================

boolean G_Responder(event_t * ev)
{
#if !STRIFE
    player_t *const plr = &players[consoleplayer];

    if (ev->type == ev_keyup && ev->data1 == key_useartifact)
    {                           // flag to denote that it's okay to use an artifact
        if (!inventory)
            plr->readyArtifact = plr->inventory[inv_ptr].type;
        usearti = true;
    }
#endif

    if (gamestate == GS_LEVEL && (SB_Responder(ev) || AM_Responder(ev)))
        return true;            // Status bar or automap ate the event

    switch (ev->type)
    {
        case ev_keydown:
            if (ev->data1 == key_prevweapon)
                next_weapon = -1;
            else if (ev->data1 == key_nextweapon)
                next_weapon = 1;
#if !STRIFE
            if (ev->data1 == key_invleft)
                InventoryMoveLeft();
            else if (ev->data1 == key_invright)
                InventoryMoveRight();
            else
#endif
            if (ev->data1 == key_pause && !MenuActive)
                sendpause = true;
            else if (ev->data1 < NUMKEYS)
                gamekeydown[ev->data1] = true;
            return true;        // eat key down events

        case ev_keyup:
            if (ev->data1 < NUMKEYS)
                gamekeydown[ev->data1] = false;
            return false;       // always let key up events filter down

        case ev_mouse:
            for (int i = 0; i < MAX_MOUSE_BUTTONS; i++)
                mousebuttons[i] = (ev->data1 >> i) & 1;
            mousex = ev->data2 * (mouseSensitivity + 5) / 10;
            mousey = ev->data3 * (mouseSensitivity + 5) / 10;
            return true;        // eat events

        default:
            return false;
    }
}

//==========================================================================
//
// G_Ticker
//
//==========================================================================

void G_Ticker(void)
{
    player_t *const plr = &players[consoleplayer];

    // do player reborns if needed
    if (plr->playerstate == PST_REBORN && gamestate == GS_LEVEL)
        G_DoReborn();

    // do things to change the game state
    while (gameaction != ga_nothing)
    {
        const gameaction_t action = gameaction;

        gameaction = ga_nothing;
        switch (action)
        {
            case ga_loadgame:
                G_DoLoadGame(GameLoadSlot);
                break;
            case ga_savegame:
                P_SetMessage(plr, SV_SaveGame(savegameslot, savedescription)
                             ? TXT_GAMESAVED : "CAN'T SAVE: IS THE SD CARD FULL?", true);
                savedescription[0] = 0;
                break;
            case ga_victory:
                F_StartFinale();
                break;
            default:
                G_DoAction(action);
                break;
        }
    }

    ticcmd_t *const cmd = &plr->cmd;
    *cmd = hx_ticcmd;

    // check for special buttons
    if (cmd->buttons & BT_SPECIAL)
    {
        switch (cmd->buttons & BT_SPECIALMASK)
        {
            case BTS_PAUSE:
                paused ^= 1;
                if (paused)
                    S_PauseSound();
                else
                    S_ResumeSound();
                break;

            case BTS_SAVEGAME:
                if (!savedescription[0])
                    M_StringCopy(savedescription, "SAVE GAME", sizeof(savedescription));
                savegameslot = (cmd->buttons & BTS_SAVEMASK) >> BTS_SAVESHIFT;
                gameaction = ga_savegame;
                break;
        }
    }
#if !STRIFE
    // turn inventory off after a certain amount of time
    if (inventory && !(--inventoryTics))
    {
        plr->readyArtifact = plr->inventory[inv_ptr].type;
        inventory = false;
        cmd->arti = 0;
    }
#endif

    // do main actions
    switch (gamestate)
    {
        case GS_LEVEL:
#if STRIFE
            P_DialogTicker();
#endif
            P_Ticker();
            SB_Ticker();
            AM_Ticker();
            break;
#if !STRIFE
        case GS_INTERMISSION:
            IN_Ticker();
            break;
#endif
        case GS_FINALE:
            F_Ticker();
            break;
        case GS_DEMOSCREEN:
            H2_PageTicker();
            break;
    }
}

//==========================================================================
//
// G_DoLoadLevel
//
// The pack of the level about to be played (Hexen: by this class) has to be
// in flash, so what is left of the last level goes first.
//
//==========================================================================

void G_DoLoadLevel(void)
{
    char pack[8];

    if (players[0].playerstate == PST_DEAD)
        players[0].playerstate = PST_REBORN;

    S_StopAllSound();
#if HEXEN
    SN_StopAllSequences();
    M_snprintf(pack, sizeof(pack), "MAP%02d%c", gamemap, "FCM"[PlayerClass[0]]);
#elif STRIFE
    M_snprintf(pack, sizeof(pack), "MAP%02d", gamemap);
#else
    M_snprintf(pack, sizeof(pack), "E%dM%d", gameepisode, gamemap);
#endif
    Z_FreeTags(PU_LEVEL, PU_PURGELEVEL - 1);
    I_HX_LoadLevelPack(pack);
    gamestate = GS_LEVEL;
    P_SetupLevel(gameepisode, gamemap, 0, gameskill);
    pd_alloc_work_area();
    gameaction = ga_nothing;

    G_ClearInput();
}

void G_LoadMap(int map)
{
    if (paused)
    {
        paused = false;
        S_ResumeSound();
    }
    M_ClearRandom();
    usergame = true;            // will be set false on the title page
    gamemap = map;

    G_DoLoadLevel();
}

//==========================================================================
//
// Loading and saving: from the menu, done by G_Ticker
//
//==========================================================================

void G_LoadGame(int slot)
{
    GameLoadSlot = slot;
    gameaction = ga_loadgame;
}

// <description> is a 24 byte text string.
void G_SaveGame(int slot, const char *description)
{
    savegameslot = slot;
    M_StringCopy(savedescription, description, sizeof(savedescription));
    sendsave = true;
}
