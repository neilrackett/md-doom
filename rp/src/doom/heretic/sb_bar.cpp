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

// SB_bar.c

// The RP2040 draws every frame whole, so what told the parts of the bar that
// had changed from the rest is gone, and so are the parts for net games and
// debugging.

#include "doomdef.h"
#include "am_map.h"
#include "hx_main.h"
#include "m_random.h"
#include "p_local.h"
#include "r_local.h"
#include "s_sound.h"

typedef struct
{
    void (*func) (player_t * player, const char *args);
    const char *keys;           // as HX_CheatArgs wants them
} Cheat_t;

boolean inventory;
int curpos;
int inv_ptr;
int ArtifactFlash;

static int HealthMarker;
static int ChainWiggle;
static player_t *CPlayer;

//---------------------------------------------------------------------------
//
// PROC SB_Ticker
//
//---------------------------------------------------------------------------

void SB_Ticker(void)
{
    int delta;
    int curHealth;

    if (ArtifactFlash)
        ArtifactFlash--;

    if (leveltime & 1)
    {
        ChainWiggle = P_Random() & 1;
    }
    curHealth = players[consoleplayer].mo->health;
    if (curHealth < 0)
    {
        curHealth = 0;
    }
    if (curHealth < HealthMarker)
    {
        delta = (HealthMarker - curHealth) >> 2;
        if (delta < 1)
        {
            delta = 1;
        }
        else if (delta > 8)
        {
            delta = 8;
        }
        HealthMarker -= delta;
    }
    else if (curHealth > HealthMarker)
    {
        delta = (curHealth - HealthMarker) >> 2;
        if (delta < 1)
        {
            delta = 1;
        }
        else if (delta > 8)
        {
            delta = 8;
        }
        HealthMarker += delta;
    }
}

//---------------------------------------------------------------------------
//
// PROC DrINumber
//
// Draws a three digit number.
//
//---------------------------------------------------------------------------

static void DrINumber(int val, int x, int y)
{
    if (val > 99)
        V_DrawPatch(x, y, VPATCH_IN + val / 100 % 10);
    if (val > 9)
        V_DrawPatch(x + 9, y, VPATCH_IN + val / 10 % 10);
    V_DrawPatch(x + 18, y, VPATCH_IN + val % 10);
}

//---------------------------------------------------------------------------
//
// PROC DrawArtifact
//
// Draws an artifact with a small two digit number, how many of it there are.
//
//---------------------------------------------------------------------------

static void DrawArtifact(int slot, int x, int y, int numberx)
{
    const inventory_t *const item = &CPlayer->inventory[slot];

    if (slot >= CPlayer->inventorySlotNum || item->type == arti_none)
        return;
    // the pictures are in the order of artitype_t
    V_DrawPatch(x, y, VPATCH_ARTIINVU + item->type - arti_invulnerability);
    if (item->count == 1)
        return;
    if (item->count > 9)
        V_DrawPatch(numberx, y + 22, VPATCH_SMALLIN + item->count / 10);
    V_DrawPatch(numberx + 4, y + 22, VPATCH_SMALLIN + item->count % 10);
}

// The seven artifacts to choose from
static void DrawInventory(int y)
{
    const int first = inv_ptr - curpos;

    for (int i = 0; i < 7; i++)
        DrawArtifact(first + i, 50 + i * 31, y, 69 + i * 31);
    V_DrawPatch(50 + curpos * 31, y + 29, VPATCH_SELECTBO);
    if (first != 0)
        V_DrawPatch(38, y - 1, !(leveltime & 4) ? VPATCH_INVGEML1 : VPATCH_INVGEML2);
    if (CPlayer->inventorySlotNum - first > 7)
        V_DrawPatch(269, y - 1, !(leveltime & 4) ? VPATCH_INVGEMR1 : VPATCH_INVGEMR2);
}

//---------------------------------------------------------------------------
//
// PROC ShadeChain
//
//---------------------------------------------------------------------------

static void ShadeLine(int x, int y, int height, int shade)
{
    byte *dest;
    const byte *shades;

    shades = colormaps + 9 * 256 + shade * 2 * 256;
    dest = I_VideoBuffer + y * SCREENWIDTH + x;
    while (height--)
    {
        *(dest) = *(shades + *dest);
        dest += SCREENWIDTH;
    }
}

// MD/Heretic: for i_video.c to call, once what is under it has been drawn
void HX_ShadeChain(void)
{
    int i;

    for (i = 0; i < 16; i++)
    {
        ShadeLine(277 + i, 190, 10, i / 2);
        ShadeLine(19 + i, 190, 10, 7 - (i / 2));
    }
}

static int HealthShown(void)
{
    return HealthMarker < 0 ? 0 : HealthMarker > 100 ? 100 : HealthMarker;
}

//---------------------------------------------------------------------------
//
// PROC DrawCommonBar
//
//---------------------------------------------------------------------------

static void DrawCommonBar(void)
{
    const int healthPos = HealthShown() * 256 / 100;
    const int chainY = HealthMarker == CPlayer->mo->health ? 191 : 191 + ChainWiggle;

    // MD/Heretic: tools/hereticpack.py cuts what is wider than 256 in two
    V_DrawPatch(0, 158, VPATCH_BARBACKL);
    V_DrawPatch(160, 158, VPATCH_BARBACKR);
    if (CPlayer->cheats & CF_GODMODE)
    {
        V_DrawPatch(16, 167, VPATCH_GOD1);
        V_DrawPatch(287, 167, VPATCH_GOD2);
    }
    V_DrawPatch(0, 148, VPATCH_LTFCTOP);
    V_DrawPatch(290, 148, VPATCH_RTFCTOP);
    V_DrawPatch(0, 190, VPATCH_CHAINBKL);
    V_DrawPatch(160, 190, VPATCH_CHAINBKR);
    V_DrawPatch(2 + (healthPos % 17), chainY, VPATCH_CHAINL);
    V_DrawPatch(162 + (healthPos % 17), chainY, VPATCH_CHAINR);
    V_DrawPatch(17 + healthPos, chainY, VPATCH_LIFEGEM2);
    V_DrawPatch(0, 190, VPATCH_LTFACE);
    V_DrawPatch(276, 190, VPATCH_RTFACE);
}

//---------------------------------------------------------------------------
//
// PROC DrawMainBar
//
//---------------------------------------------------------------------------

static void DrawMainBar(void)
{
    const int weapon = CPlayer->readyweapon;

    V_DrawPatch(34, 160, VPATCH_LIFEBAR);

    // Ready artifact
    V_DrawPatch(180, 161, VPATCH_BLACKSQ);
    if (ArtifactFlash)
        V_DrawPatch(182, 161, VPATCH_USEARTIA + ArtifactFlash - 1);
    else if (CPlayer->readyArtifact > 0)
        DrawArtifact(inv_ptr, 179, 160, 201);

    // Health
    V_DrawPatch(57, 171, VPATCH_ARMCLEAR);
    DrINumber(HealthShown(), 61, 170);

    // Keys
    if (CPlayer->keys[key_yellow])
        V_DrawPatch(153, 164, VPATCH_YKEYICON);
    if (CPlayer->keys[key_green])
        V_DrawPatch(153, 172, VPATCH_GKEYICON);
    if (CPlayer->keys[key_blue])
        V_DrawPatch(153, 180, VPATCH_BKEYICON);

    // Ammo
    V_DrawPatch(108, 161, VPATCH_BLACKSQ);
    if (weapon >= wp_goldwand && weapon <= wp_mace)
    {
        const int ammo = CPlayer->ammo[wpnlev1info[weapon].ammo];

        if (ammo)
        {
            DrINumber(ammo, 109, 162);
            V_DrawPatch(111, 172, VPATCH_INAMGLD + weapon - wp_goldwand);
        }
    }

    // Armor
    V_DrawPatch(224, 171, VPATCH_ARMCLEAR);
    DrINumber(CPlayer->armorpoints, 228, 170);
}

//---------------------------------------------------------------------------
//
// PROC SB_Drawer
//
//---------------------------------------------------------------------------

static void DrawFullScreenStuff(void)
{
    HX_DrawBigNumber(CPlayer->mo->health, 5, 180);
    if (inventory)
    {
        for (int i = 0; i < 7; i++)
            V_DrawPatch(50 + i * 31, 168, VPATCH_ARTIBOX);
        DrawInventory(168);
    }
    else if (CPlayer->readyArtifact > 0)
    {
        V_DrawPatch(286, 170, VPATCH_ARTIBOX);
        DrawArtifact(inv_ptr, 286, 170, 307);
    }
}

// The powers that run out, at the top of the view. They do not spin: the
// packs have one picture of each.
static void DrawPowerIcon(int power, int x, int patch)
{
    const int left = CPlayer->powers[power];

    if (left && (left > BLINKTHRESHOLD || !(left & 16)))
        V_DrawPatch(x, 17, patch);
}

void SB_Drawer(void)
{
    CPlayer = &players[consoleplayer];
    if (viewheight == SCREENHEIGHT && !automapactive)
    {
        DrawFullScreenStuff();
    }
    else
    {
        DrawCommonBar();
        if (inventory)
        {
            V_DrawPatch(34, 160, VPATCH_INVBAR);
            DrawInventory(160);
        }
        else
        {
            DrawMainBar();
        }
    }
    SB_PaletteFlash(false);
    DrawPowerIcon(pw_flight, 20, VPATCH_SPFLY);
    if (!CPlayer->chickenTics)
        DrawPowerIcon(pw_weaponlevel2, 300, VPATCH_SPINBK);
}

// sets the new palette based upon current values of player->damagecount
// and player->bonuscount
void SB_PaletteFlash(boolean forceChange)
{
    static int sb_palette = 0;
    int palette = 0;

    if (forceChange)
    {
        sb_palette = -1;
    }
    CPlayer = &players[consoleplayer];

    if (gamestate != GS_LEVEL)
    {
        palette = 0;
    }
    else if (CPlayer->damagecount)
    {
        palette = (CPlayer->damagecount + 7) >> 3;
        if (palette >= NUMREDPALS)
        {
            palette = NUMREDPALS - 1;
        }
        palette += STARTREDPALS;
    }
    else if (CPlayer->bonuscount)
    {
        palette = (CPlayer->bonuscount + 7) >> 3;
        if (palette >= NUMBONUSPALS)
        {
            palette = NUMBONUSPALS - 1;
        }
        palette += STARTBONUSPALS;
    }
    if (palette != sb_palette)
    {
        sb_palette = palette;
        I_SetPaletteNum(palette);
    }
}

//--------------------------------------------------------------------------
//
// CHEAT FUNCTIONS
//
//--------------------------------------------------------------------------

static void CheatGodFunc(player_t * player, const char *args)
{
    player->cheats ^= CF_GODMODE;
    if (player->cheats & CF_GODMODE)
    {
        P_SetMessage(player, TXT_CHEATGODON, false);
    }
    else
    {
        P_SetMessage(player, TXT_CHEATGODOFF, false);
    }
}

static void CheatNoClipFunc(player_t * player, const char *args)
{
    player->cheats ^= CF_NOCLIP;
    if (player->cheats & CF_NOCLIP)
    {
        P_SetMessage(player, TXT_CHEATNOCLIPON, false);
    }
    else
    {
        P_SetMessage(player, TXT_CHEATNOCLIPOFF, false);
    }
}

static void CheatWeaponsFunc(player_t * player, const char *args)
{
    int i;

    player->armorpoints = 200;
    player->armortype = 2;
    if (!player->backpack)
    {
        for (i = 0; i < NUMAMMO; i++)
        {
            player->maxammo[i] *= 2;
        }
        player->backpack = true;
    }
    for (i = 0; i < NUMWEAPONS - 1; i++)
    {
        player->weaponowned[i] = true;
    }
    if (gamemode == shareware)
    {
        player->weaponowned[wp_skullrod] = false;
        player->weaponowned[wp_phoenixrod] = false;
        player->weaponowned[wp_mace] = false;
    }
    for (i = 0; i < NUMAMMO; i++)
    {
        player->ammo[i] = player->maxammo[i];
    }
    P_SetMessage(player, TXT_CHEATWEAPONS, false);
}

static void CheatPowerFunc(player_t * player, const char *args)
{
    if (player->powers[pw_weaponlevel2])
    {
        player->powers[pw_weaponlevel2] = 0;
        P_SetMessage(player, TXT_CHEATPOWEROFF, false);
    }
    else
    {
        P_UseArtifact(player, arti_tomeofpower);
        P_SetMessage(player, TXT_CHEATPOWERON, false);
    }
}

static void CheatHealthFunc(player_t * player, const char *args)
{
    if (player->chickenTics)
    {
        player->health = player->mo->health = MAXCHICKENHEALTH;
    }
    else
    {
        player->health = player->mo->health = MAXHEALTH;
    }
    P_SetMessage(player, TXT_CHEATHEALTH, false);
}

static void CheatKeysFunc(player_t * player, const char *args)
{
    player->keys[key_yellow] = true;
    player->keys[key_green] = true;
    player->keys[key_blue] = true;
    P_SetMessage(player, TXT_CHEATKEYS, false);
}

static void CheatArtifact1Func(player_t * player, const char *args)
{
    P_SetMessage(player, TXT_CHEATARTIFACTS1, false);
}

static void CheatArtifact2Func(player_t * player, const char *args)
{
    P_SetMessage(player, TXT_CHEATARTIFACTS2, false);
}

static void CheatArtifact3Func(player_t * player, const char *args)
{
    int i;
    int j;
    int type;
    int count;

    type = args[0] - 'a' + 1;
    count = args[1] - '0';
    if (type == 26 && count == 0)
    {                           // All artifacts
        for (i = arti_none + 1; i < NUMARTIFACTS; i++)
        {
            if (gamemode == shareware
             && (i == arti_superhealth || i == arti_teleport))
            {
                continue;
            }
            for (j = 0; j < 16; j++)
            {
                P_GiveArtifact(player, i, NULL);
            }
        }
        P_SetMessage(player, TXT_CHEATARTIFACTS3, false);
    }
    else if (type > arti_none && type < NUMARTIFACTS
             && count > 0 && count < 10)
    {
        if (gamemode == shareware
         && (type == arti_superhealth || type == arti_teleport))
        {
            P_SetMessage(player, TXT_CHEATARTIFACTSFAIL, false);
            return;
        }
        for (i = 0; i < count; i++)
        {
            P_GiveArtifact(player, type, NULL);
        }
        P_SetMessage(player, TXT_CHEATARTIFACTS3, false);
    }
    else
    {                           // Bad input
        P_SetMessage(player, TXT_CHEATARTIFACTSFAIL, false);
    }
}

static void CheatWarpFunc(player_t * player, const char *args)
{
    int episode;
    int map;

    episode = args[0] - '0';
    map = args[1] - '0';
    if (episode >= 1 && episode <= (gamemode == shareware ? 1 : 3)
     && map >= 1 && map <= 9)
    {
        G_DeferedInitNew(gameskill, episode, map);
        P_SetMessage(player, TXT_CHEATWARP, false);
    }
}

static void CheatChickenFunc(player_t * player, const char *args)
{
    if (player->chickenTics)
    {
        if (P_UndoPlayerChicken(player))
        {
            P_SetMessage(player, TXT_CHEATCHICKENOFF, false);
        }
    }
    else if (P_ChickenMorphPlayer(player))
    {
        P_SetMessage(player, TXT_CHEATCHICKENON, false);
    }
}

static void CheatMassacreFunc(player_t * player, const char *args)
{
    P_Massacre();
    P_SetMessage(player, TXT_CHEATMASSACRE, false);
}

static void CheatIDKFAFunc(player_t * player, const char *args)
{
    int i;
    if (player->chickenTics)
    {
        return;
    }
    for (i = 1; i < 8; i++)
    {
        player->weaponowned[i] = false;
    }
    player->pendingweapon = wp_staff;
    P_SetMessage(player, TXT_CHEATIDKFA, true);
}

static void CheatIDDQDFunc(player_t * player, const char *args)
{
    P_DamageMobj(player->mo, NULL, player->mo, 10000);
    P_SetMessage(player, TXT_CHEATIDDQD, true);
}

// MD/Heretic: this one is am_map.c's, which has it with the map up only
static void CheatRevealFunc(player_t * player, const char *args)
{
    if (automapactive)
        cheating = (cheating + 1) % 3;
}

static const Cheat_t Cheats[] = {
    {CheatGodFunc, "quicken"},          // Toggle god mode
    {CheatNoClipFunc, "kitty"},         // Toggle no clipping mode
    {CheatWeaponsFunc, "rambo"},        // Get all weapons and ammo
    {CheatPowerFunc, "shazam"},         // Toggle tome of power
    {CheatHealthFunc, "ponce"},         // Get full health
    {CheatKeysFunc, "skel"},            // Get all keys
    {CheatArtifact1Func, "gimme"},      // Get an artifact (ask for type)
    {CheatArtifact2Func, "gimme?"},     // (ask for count)
    {CheatArtifact3Func, "gimme?""?"},
    {CheatWarpFunc, "engage?""?"},      // Warp to new level
    {CheatChickenFunc, "cockadoodledoo"},
    {CheatMassacreFunc, "massacre"},    // Kill all monsters
    {CheatIDKFAFunc, "idkfa"},
    {CheatIDDQDFunc, "iddqd"},
    {CheatRevealFunc, "ravmap"},
};

//--------------------------------------------------------------------------
//
// FUNC SB_Responder
//
//--------------------------------------------------------------------------

boolean SB_Responder(event_t * event)
{
    player_t *const player = &players[consoleplayer];

    if (event->type != ev_keydown || gameskill == sk_nightmare || player->health <= 0)
        return false;           // no cheats in nightmare mode or for the dead
    HX_TypeCheat(event->data1);
    for (size_t i = 0; i < arrlen(Cheats); i++)
    {
        if (const char *const args = HX_CheatArgs(Cheats[i].keys))
        {
            Cheats[i].func(player, args);
            S_StartSound(NULL, sfx_dorcls);
        }
    }
    return false;               // as in 1994, the key does what else it does
}
