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



// MD/Hexen: what is left of g_game.c with one player and no demos. The
// command for a tic is built just before the tic is run (hx_main.cpp).

#include <string.h>
#include "m_random.h"
#include "h2def.h"
#include "am_map.h"
#include "s_sound.h"
#include "doomkeys.h"
#include "i_input.h"
#include "i_system.h"
#include "i_timer.h"
#include "m_controls.h"
#include "m_misc.h"
#include "p_local.h"
#include "hx_main.h"

#define SLOWTURNTICS 6
#define TOCENTER (-8)
#define MAX_MOUSE_BUTTONS 8

gameaction_t gameaction;
gamestate_t gamestate;
skill_t gameskill;
int gameepisode;
int gamemap;

boolean paused;
static boolean sendpause;       // send a pause event next tic
static boolean sendsave;        // send a save event next tic
boolean usergame;               // ok to save / end game

player_t players[MAXPLAYERS];
pclass_t PlayerClass[MAXPLAYERS];

int mouseSensitivity = 5;

int LeaveMap;
static int LeavePosition;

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
static const int16_t angleturn[3] = { 640, 1280, 320 }; // + slow turn

boolean gamekeydown[NUMKEYS];
static int turnheld, lookheld;  // for accelerative turning and looking
static boolean mousearray[MAX_MOUSE_BUTTONS + 1];
#define mousebuttons (&mousearray[1])   // allow [-1]
static int mousex, mousey;      // mouse values are used once
static int next_weapon;

static int savegameslot;
static char savedescription[32];
static skill_t TempSkill;
static int TempMap;

static int inventoryTics;
boolean usearti = true;

extern "C" void I_MD_AddSticks(int *forward, int *side, short *turn);

//=============================================================================

// Artifacts with keys of their own
static const struct
{
    key_type_t *key;
    uint8_t arti;
} arti_keys[] = {
    {&key_arti_all, NUMARTIFACTS},      // Use one of each artifact
    {&key_arti_health, arti_health},
    {&key_arti_poisonbag, arti_poisonbag},
    {&key_arti_blastradius, arti_blastradius},
    {&key_arti_teleport, arti_teleport},
    {&key_arti_teleportother, arti_teleportother},
    {&key_arti_egg, arti_egg},
    {&key_arti_invulnerability, arti_invulnerability},
};

static int limited(int move, int most)
{
    return move > most ? most : move < -most ? -most : move;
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
    const int pClass = plr->pclass;
    const boolean strafe = gamekeydown[key_strafe] || mousebuttons[mousebstrafe];
    const int speed = gamekeydown[key_speed] ? 1 : 0;
    int forward = 0, side = 0, look = 0, flyheight = 0;

    memset(cmd, 0, sizeof(*cmd));

    // use two stage accelerative turning on the keyboard and joystick
    if (gamekeydown[key_right] || gamekeydown[key_left])
        turnheld++;
    else
        turnheld = 0;
    const int turn = angleturn[turnheld < SLOWTURNTICS ? 2 : speed];

    if (gamekeydown[key_lookdown] || gamekeydown[key_lookup])
        lookheld++;
    else
        lookheld = 0;
    const int lspeed = lookheld < SLOWTURNTICS ? 1 : 2;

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
            cmd->arti |= plr->inventory[inv_ptr].type & AFLAG_MASK;
            usearti = false;
        }
    }
    if (gamekeydown[key_jump])
        cmd->arti |= AFLAG_JUMP;
    if (mn_SuicideConsole)
    {
        cmd->arti |= AFLAG_SUICIDE;
        mn_SuicideConsole = false;
    }

    // Artifact hot keys
    for (size_t i = 0; i < arrlen(arti_keys) && !cmd->arti; i++)
    {
        const int key = *arti_keys[i].key, arti = arti_keys[i].arti;
        if (!gamekeydown[key]
            || (arti == arti_health && plr->mo->health >= MAXHEALTH)
            || (arti == arti_invulnerability && plr->powers[pw_invulnerability]))
            continue;
        gamekeydown[key] = false;
        cmd->arti = arti;
    }

    // buttons
    if (gamekeydown[key_fire] || mousebuttons[mousebfire])
        cmd->buttons |= BT_ATTACK;
    if (gamekeydown[key_use])
        cmd->buttons |= BT_USE;

    // Weapon cycling. Switch to previous or next weapon.
    // (Disabled when player is a pig).
    int weapon = -1;
    if (next_weapon && gamestate == GS_LEVEL && !plr->morphTics)
    {
        const int start = plr->pendingweapon == WP_NOCHANGE ? plr->readyweapon : plr->pendingweapon;

        weapon = start;
        do
        {
            weapon = (weapon + next_weapon + NUMWEAPONS) % NUMWEAPONS;
        }
        while (weapon != start && !plr->weaponowned[weapon]);
    }
    else
    {
        const key_type_t keys[] = {key_weapon1, key_weapon2, key_weapon3, key_weapon4};
        for (int i = 0; i < NUMWEAPONS && weapon < 0; i++)
            if (gamekeydown[keys[i]])
                weapon = i;
    }
    next_weapon = 0;
    if (weapon >= 0)
        cmd->buttons |= BT_CHANGE | weapon << BT_WEAPONSHIFT;

    forward = limited(forward, MaxPlayerMove[pClass]);
    side = limited(side, MaxPlayerMove[pClass]);
    if (plr->powers[pw_speed] && !plr->morphTics)
    {                           // Adjust for a player with a speed artifact
        forward = (3 * forward) >> 1;
        side = (3 * side) >> 1;
    }
    cmd->forwardmove = forward;
    cmd->sidemove = side;
    if (plr->playerstate == PST_LIVE)
    {
        if (look < 0)
            look += 16;
        cmd->lookfly = look;
    }
    if (flyheight < 0)
        flyheight += 16;
    cmd->lookfly |= flyheight << 4;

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
// G_DoLoadLevel
//
// The pack of the map and class about to be played has to be in flash, so
// what is left of the last level goes first.
//
//==========================================================================

static void G_DoLoadLevel(void)
{
    if (players[0].playerstate == PST_DEAD)
        players[0].playerstate = PST_REBORN;

    S_StopAllSound();
    SN_StopAllSequences();
    Z_FreeTags(PU_LEVEL, PU_PURGELEVEL - 1);
    I_HX_LoadLevelPack(gamemap, PlayerClass[0]);
    gamestate = GS_LEVEL;
    P_SetupLevel(gameepisode, gamemap, 0, gameskill);
    pd_alloc_work_area();
    gameaction = ga_nothing;

    // clear cmd building stuff
    memset(gamekeydown, 0, sizeof(gamekeydown));
    memset(mousearray, 0, sizeof(mousearray));
    mousex = mousey = 0;
    sendpause = sendsave = paused = false;
}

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

//==========================================================================
//
// G_Responder
//
// Get info needed to make ticcmd_ts for the players.
//
//==========================================================================

boolean G_Responder(event_t * ev)
{
    player_t *const plr = &players[consoleplayer];

    if (ev->type == ev_keyup && ev->data1 == key_useartifact)
    {                           // flag to denote that it's okay to use an artifact
        if (!inventory)
            plr->readyArtifact = plr->inventory[inv_ptr].type;
        usearti = true;
    }

    if (gamestate == GS_LEVEL && (SB_Responder(ev) || AM_Responder(ev)))
        return true;            // Status bar or automap ate the event

    switch (ev->type)
    {
        case ev_keydown:
            if (ev->data1 == key_prevweapon)
                next_weapon = -1;
            else if (ev->data1 == key_nextweapon)
                next_weapon = 1;
            if (ev->data1 == key_invleft)
                InventoryMoveLeft();
            else if (ev->data1 == key_invright)
                InventoryMoveRight();
            else if (ev->data1 == key_pause && !MenuActive)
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

static void G_DoReborn(void);
static void G_DoNewGame(void);
static void G_DoCompleted(void);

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
            case ga_initnew:
                SV_InitBaseSlot();
                G_InitNew(TempSkill, 1, TempMap);
                break;
            case ga_newgame:
                G_DoNewGame();
                break;
            case ga_loadgame:
                G_DoLoadGame();
                break;
            case ga_savegame:
                P_SetMessage(plr, SV_SaveGame(savegameslot, savedescription)
                             ? TXT_GAMESAVED : "CAN'T SAVE: IS THE SD CARD FULL?", true);
                savedescription[0] = 0;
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
            case ga_victory:
                F_StartFinale();
                break;
            default:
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
    // turn inventory off after a certain amount of time
    if (inventory && !(--inventoryTics))
    {
        plr->readyArtifact = plr->inventory[inv_ptr].type;
        inventory = false;
        cmd->arti = 0;
    }

    // do main actions
    switch (gamestate)
    {
        case GS_LEVEL:
            P_Ticker();
            SB_Ticker();
            AM_Ticker();
            break;
        case GS_INTERMISSION:
            IN_Ticker();
            break;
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

static void G_DoReborn(void)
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
// Loading, saving and starting games: from the menu, done by G_Ticker
//
//==========================================================================

static int GameLoadSlot;

void G_LoadGame(int slot)
{
    GameLoadSlot = slot;
    gameaction = ga_loadgame;
}

void G_DoLoadGame(void)
{
    SV_LoadGame(GameLoadSlot);
    SV_UpdateRebornSlot();      // Copy the base slot to the reborn slot
    SB_SetClassData();
}

// <description> is a 24 byte text string.
void G_SaveGame(int slot, char *description)
{
    savegameslot = slot;
    M_StringCopy(savedescription, description, sizeof(savedescription));
    sendsave = true;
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

// MD/Hexen: the rest of G_InitNew(), for sv_save.cpp: the player stays as
// they are.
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
