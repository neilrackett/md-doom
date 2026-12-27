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


// The RP2040 draws every frame whole, so what told the parts of the bar that
// had changed from the rest is gone, and so are the parts for net games, CD
// music and debugging.

#include "h2def.h"
#include "am_map.h"
#include "hx_c.h"
#include "p_local.h"
#include "s_sound.h"

boolean inventory;
int curpos;
int inv_ptr;
int ArtifactFlash;

static int HealthMarker;
static player_t *CPlayer;

// The cheats: the last keys typed, and what they are looked for in. A
// question mark is any key, given to the function.
typedef struct
{
    void (*func) (player_t * player, const char *args);
    const char *full;
    const char *demo;
} Cheat_t;

#define CHEAT_KEYS 24
static char typed[CHEAT_KEYS];

void SB_SetClassData(void)
{
    SB_PaletteFlash(true);
}

void SB_Ticker(void)
{
    int delta;
    int curHealth;

    if (ArtifactFlash)
        ArtifactFlash--;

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
        else if (delta > 6)
        {
            delta = 6;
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
        else if (delta > 6)
        {
            delta = 6;
        }
        HealthMarker += delta;
    }
}

// DRAWING -----------------------------------------------------------------

// Up to three digits, 8 (or 4) apart
static void DrINumber(int val, int x, int y, int font)
{
    if (val < 0)
    {
        val = val < -99 ? 99 : -val;
        V_DrawPatch(val > 9 ? x : x + 8, y, VPATCH_NEGNUM);
    }
    else if (val > 99)
    {
        V_DrawPatch(x, y, font + val / 100 % 10);
        V_DrawPatch(x + 8, y, font + val / 10 % 10);
    }
    if (val > 9 && val <= 99)
        V_DrawPatch(x + 8, y, font + val / 10);
    V_DrawPatch(x + 16, y, font + val % 10);
}

static void DrBDigit(int digit, int x, int y)
{
    const int patch = VPATCH_FONTB + 15 + digit;

    V_DrawPatch(x + 6 - vpatch_width(resolve_vpatch_handle(patch)) / 2, y, patch);
}

static void DrBNumber(int val, int x, int y)
{
    if (val < 0)
        val = 0;
    if (val > 99)
        DrBDigit(val / 100 % 10, x, y);
    if (val > 9)
        DrBDigit(val / 10 % 10, x + 12, y);
    DrBDigit(val % 10, x + 24, y);
}

static void DrSmallNumber(int val, int x, int y)
{
    if (val <= 0)
        return;
    val %= 1000;
    if (val > 99)
        V_DrawPatch(x, y, VPATCH_SMALLIN + val / 100);
    if (val > 9)
        V_DrawPatch(x + 4, y, VPATCH_SMALLIN + val / 10 % 10);
    V_DrawPatch(x + 8, y, VPATCH_SMALLIN + val % 10);
}

// One artifact with its count, which is dx,dy from it
static void DrawArtifact(int slot, int x, int y, int dx, int dy)
{
    const inventory_t *const item = &CPlayer->inventory[slot];

    if (slot >= CPlayer->inventorySlotNum || item->type == arti_none)
        return;
    // the pictures are in the order of artitype_t
    V_DrawPatch(x, y, VPATCH_ARTIINVU + item->type - arti_invulnerability);
    if (item->count > 1)
        DrSmallNumber(item->count, x + dx, y + dy);
}

// The seven artifacts to choose from
static void DrawInventory(int x, int y, int dy)
{
    const int first = inv_ptr - curpos;

    for (int i = 0; i < 7; i++)
        DrawArtifact(first + i, x + i * 31, y, 18, dy);
    V_DrawPatch(x + curpos * 31, y, VPATCH_SELECTBO);
    if (first != 0)
        V_DrawPatch(x - 8, y, !(leveltime & 4) ? VPATCH_INVGEML1 : VPATCH_INVGEML2);
    if (CPlayer->inventorySlotNum - first > 7)
        V_DrawPatch(x + 219, y, !(leveltime & 4) ? VPATCH_INVGEMR1 : VPATCH_INVGEMR2);
}

static int HealthShown(void)
{
    return HealthMarker < 0 ? 0 : HealthMarker > 100 ? 100 : HealthMarker;
}

static void DrawCommonBar(void)
{
    const int health = HealthShown();

    V_DrawPatch(0, 160, VPATCH_H2BARL);
    V_DrawPatch(160, 160, VPATCH_H2BARR);
    V_DrawPatch(0, 134, VPATCH_H2TOPL);
    V_DrawPatch(104, 134, VPATCH_H2TOPC);
    V_DrawPatch(240, 134, VPATCH_H2TOPR);
    V_DrawPatch(28 + health * 196 / 100 % 9, 193, VPATCH_CHAINBAR);
    V_DrawPatch(7 + health * 11 / 5, 193, VPATCH_LIFEGEMS);
    V_DrawPatch(0, 193, VPATCH_LFEDGE);
    V_DrawPatch(277, 193, VPATCH_RTEDGE);
}

static void DrawMana(int type, boolean used, int icon, int number, int vial)
{
    const int mana = CPlayer->mana[type];

    V_DrawPatch(icon, 164, (used && mana ? VPATCH_MANABRT1 : VPATCH_MANADIM1) + type);
    V_DrawPatch(number - 2, 178, VPATCH_MANACLS);
    DrSmallNumber(mana, number, 181);
    // v_video.c: a vial's last argument is how many of its rows are empty
    V_DrawPatchN(vial, 164, (used ? VPATCH_MANAVL1 : VPATCH_MANAVL1D) + type,
                 22 - 22 * mana / MAX_MANA);
}

static void DrawWeaponPieces(void)
{
    static const byte PieceX[NUMCLASSES - 1][3] = {
        {190, 225, 234},
        {190, 212, 225},
        {190, 205, 224}
    };

    V_DrawPatch(190, 162, CPlayer->pieces == 7 ? VPATCH_WPFULL : VPATCH_WPSLOT);
    for (int i = 0; i < 3 && CPlayer->pieces != 7; i++)
    {
        if (CPlayer->pieces & (WPIECE1 << i))
            V_DrawPatch(PieceX[PlayerClass[consoleplayer]][i], 162, VPATCH_WPIECE1 + i);
    }
}

static int ArmorTotal(void)
{
    int total = AutoArmorSave[CPlayer->pclass];

    for (int i = 0; i < NUMARMOR; i++)
        total += CPlayer->armorpoints[i];
    return total;
}

static void DrawMainBar(void)
{
    const int life = HealthShown();
    const weapontype_t weapon = CPlayer->readyweapon;

    V_DrawPatch(38, 162, VPATCH_STATBAR);
    V_DrawPatch(144, 160, VPATCH_ARTICLS);
    if (!ArtifactFlash && CPlayer->readyArtifact > 0)
        DrawArtifact(inv_ptr, 143, 163, 19, 21);
    V_DrawPatch(41, 178, VPATCH_ARMCLS);
    DrINumber(life, 40, 176, life >= 25 ? VPATCH_IN : VPATCH_INRED);
    DrawMana(MANA_1, weapon == WP_SECOND || weapon == WP_FOURTH, 77, 79, 94);
    DrawMana(MANA_2, weapon == WP_THIRD || weapon == WP_FOURTH, 110, 111, 102);
    V_DrawPatch(255, 178, VPATCH_ARMCLS);
    DrINumber(ArmorTotal() / (5 * FRACUNIT), 250, 176, VPATCH_IN);
    DrawWeaponPieces();
}

// With the map: keys and armor
static void DrawKeyBar(void)
{
    int x = 46;

    V_DrawPatch(38, 162, VPATCH_KEYBAR);
    for (int i = 0; i < NUM_KEY_TYPES && x <= 126; i++)
    {
        if (CPlayer->keys & (1 << i))
        {
            V_DrawPatch(x, 164, VPATCH_KEYSLOT + i);
            x += 20;
        }
    }
    for (int i = 0; i < NUMARMOR; i++)
    {
        const int points = CPlayer->armorpoints[i];
        const int best = ArmorIncrement[CPlayer->pclass][i];

        // the less is left the fainter
        if (points)
            V_DrawPatchN(150 + 31 * i, 164, VPATCH_ARMSLOT + i,
                         points <= best >> 2 ? HX_PATCH_FAINTER : points <= best >> 1 ? HX_PATCH_FAINT : 0);
    }
}

static void DrawFullScreenStuff(void)
{
    DrBNumber(CPlayer->mo->health, 5, 180);
    if (inventory)
    {
        for (int i = 0; i < 7; i++)
            V_DrawPatch(50 + i * 31, 168, VPATCH_ARTIBOX);
        DrawInventory(49, 167, 21);
    }
    else if (CPlayer->readyArtifact > 0)
    {
        V_DrawPatch(286, 170, VPATCH_ARTIBOX);
        DrawArtifact(inv_ptr, 284, 169, 18, 23);
    }
}

// The powers that run out, at the top of the view. They do not spin: the
// packs have one picture of each.
static void DrawPowerIcon(int power, int x, int patch)
{
    const int left = CPlayer->powers[power];

    if (left && (left > BLINKTHRESHOLD || !(left & 16)))
        V_DrawPatch(x, 19, patch);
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
            V_DrawPatch(38, 162, VPATCH_INVBAR);
            DrawInventory(50, 163, 22);
        }
        else if (automapactive)
            DrawKeyBar();
        else
            DrawMainBar();
    }
    SB_PaletteFlash(false);
    DrawPowerIcon(pw_flight, 20, VPATCH_SPFLY);
    DrawPowerIcon(pw_speed, 60, VPATCH_SPBOOT);
    DrawPowerIcon(pw_invulnerability, 260, VPATCH_SPSHLD);
    DrawPowerIcon(pw_minotaur, 300, VPATCH_SPMINO);
}

//==========================================================================
//
// SB_PaletteFlash
//
// Sets the new palette based upon the current values of
// consoleplayer->damagecount and consoleplayer->bonuscount.
//
//==========================================================================

void SB_PaletteFlash(boolean forceChange)
{
    static int sb_palette = 0;
    int palette;

    if (forceChange)
    {
        sb_palette = -1;
    }
    if (gamestate == GS_LEVEL && players[consoleplayer].mo)
    {
        CPlayer = &players[consoleplayer];
        if (CPlayer->poisoncount)
        {
            palette = 0;
            palette = (CPlayer->poisoncount + 7) >> 3;
            if (palette >= NUMPOISONPALS)
            {
                palette = NUMPOISONPALS - 1;
            }
            palette += STARTPOISONPALS;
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
        else if (CPlayer->mo->flags2 & MF2_ICEDAMAGE)
        {                       // Frozen player
            palette = STARTICEPAL;
        }
        else
        {
            palette = 0;
        }
    }
    else
    {
        palette = 0;
    }
    if (palette != sb_palette)
    {
        sb_palette = palette;
        I_SetPaletteNum(palette);
    }
}

// CHEATS ------------------------------------------------------------------

static void CheatGodFunc(player_t * player, const char *args)
{
    player->cheats ^= CF_GODMODE;
    if (player->cheats & CF_GODMODE)
    {
        P_SetMessage(player, TXT_CHEATGODON, true);
    }
    else
    {
        P_SetMessage(player, TXT_CHEATGODOFF, true);
    }
}

static void CheatNoClipFunc(player_t * player, const char *args)
{
    player->cheats ^= CF_NOCLIP;
    if (player->cheats & CF_NOCLIP)
    {
        P_SetMessage(player, TXT_CHEATNOCLIPON, true);
    }
    else
    {
        P_SetMessage(player, TXT_CHEATNOCLIPOFF, true);
    }
}

static void CheatWeaponsFunc(player_t * player, const char *args)
{
    int i;

    for (i = 0; i < NUMARMOR; i++)
    {
        player->armorpoints[i] = ArmorIncrement[player->pclass][i];
    }
    for (i = 0; i < NUMWEAPONS; i++)
    {
        player->weaponowned[i] = true;
    }
    for (i = 0; i < NUMMANA; i++)
    {
        player->mana[i] = MAX_MANA;
    }
    P_SetMessage(player, TXT_CHEATWEAPONS, true);
}

static void CheatHealthFunc(player_t * player, const char *args)
{
    if (player->morphTics)
    {
        player->health = player->mo->health = MAXMORPHHEALTH;
    }
    else
    {
        player->health = player->mo->health = MAXHEALTH;
    }
    P_SetMessage(player, TXT_CHEATHEALTH, true);
}

static void CheatKeysFunc(player_t * player, const char *args)
{
    player->keys = 2047;
    P_SetMessage(player, TXT_CHEATKEYS, true);
}

static void CheatArtifactAllFunc(player_t * player, const char *args)
{
    int i;
    int j;

    for (i = arti_none + 1; i < arti_firstpuzzitem; i++)
    {
        for (j = 0; j < 25; j++)
        {
            P_GiveArtifact(player, (artitype_t) i, NULL);
        }
    }
    P_SetMessage(player, TXT_CHEATARTIFACTS3, true);
}

static void CheatPuzzleFunc(player_t * player, const char *args)
{
    int i;

    for (i = arti_firstpuzzitem; i < NUMARTIFACTS; i++)
    {
        P_GiveArtifact(player, (artitype_t) i, NULL);
    }
    P_SetMessage(player, TXT_CHEATARTIFACTS3, true);
}

static void CheatInitFunc(player_t * player, const char *args)
{
    G_DeferedInitNew(gameskill, gameepisode, gamemap);
    P_SetMessage(player, TXT_CHEATWARP, true);
}

static void CheatWarpFunc(player_t * player, const char *args)
{
    int tens;
    int ones;
    int map;

    tens = args[0] - '0';
    ones = args[1] - '0';
    if (tens < 0 || tens > 9 || ones < 0 || ones > 9)
    {                           // Bad map
        P_SetMessage(player, TXT_CHEATBADINPUT, true);
        return;
    }
    map = P_TranslateMap((args[0] - '0') * 10 + args[1] - '0');
    if (map == gamemap)
    {                           // Don't try to teleport to current map
        P_SetMessage(player, TXT_CHEATBADINPUT, true);
        return;
    }
    if (!P_GetMapCluster(map))
    {                       // Can't find
        P_SetMessage(player, TXT_CHEATNOMAP, true);
        return;
    }
    P_SetMessage(player, TXT_CHEATWARP, true);
    G_TeleportNewMap(map, 0);
}

static void CheatPigFunc(player_t * player, const char *args)
{
    if (player->morphTics)
    {
        P_UndoPlayerMorph(player);
    }
    else
    {
        P_MorphPlayer(player);
    }
    P_SetMessage(player, "SQUEAL!!", true);
}

static void CheatMassacreFunc(player_t * player, const char *args)
{
    int count;
    char buffer[80];

    count = P_Massacre();
    M_snprintf(buffer, sizeof(buffer), "%d MONSTERS KILLED\n", count);
    P_SetMessage(player, buffer, true);
}

static void CheatIDKFAFunc(player_t * player, const char *args)
{
    int i;
    if (player->morphTics)
    {
        return;
    }
    for (i = 1; i < NUMWEAPONS; i++)
    {
        player->weaponowned[i] = false;
    }

    // In the original code, NUMWEAPONS was 8. So the writes to weaponowned
    // overflowed the array. We must set the following fields to zero as
    // well:

    player->mana[0] = 0;
    player->mana[1] = 0;
    player->attackdown = 0;
    player->usedown = 0;

    player->pendingweapon = WP_FIRST;
    P_SetMessage(player, TXT_CHEATIDKFA, true);
}

static void CheatQuickenFunc1(player_t * player, const char *args)
{
    P_SetMessage(player, "TRYING TO CHEAT?  THAT'S ONE....", true);
}

static void CheatQuickenFunc2(player_t * player, const char *args)
{
    P_SetMessage(player, "THAT'S TWO....", true);
}

static void CheatQuickenFunc3(player_t * player, const char *args)
{
    P_DamageMobj(player->mo, NULL, player->mo, 10000);
    P_SetMessage(player, "THAT'S THREE!  TIME TO DIE.", true);
}

static void CheatClassFunc1(player_t * player, const char *args)
{
    P_SetMessage(player, "ENTER NEW PLAYER CLASS (0 - 2)", true);
}

// The packs are for one class, so the new one starts the map again.
static void CheatClassFunc2(player_t * player, const char *args)
{
    const int pclass = args[0] - '0';

    if (player->morphTics)
    {                           // don't change class if the player is morphed
        return;
    }
    if (pclass > 2 || pclass < 0)
    {
        P_SetMessage(player, "INVALID PLAYER CLASS", true);
        return;
    }
    PlayerClass[consoleplayer] = (pclass_t) pclass;
    G_DeferedInitNew(gameskill, gameepisode, gamemap);
}

static void CheatVersionFunc(player_t * player, const char *args)
{
    P_SetMessage(player, "MD/Hexen " RELEASE_VERSION, true);
}

static void CheatDebugFunc(player_t * player, const char *args)
{
    char textBuffer[50];
    M_snprintf(textBuffer, sizeof(textBuffer),
               "MAP %d  X:%5d  Y:%5d  Z:%5d",
               gamemap,
               player->mo->x >> FRACBITS,
               player->mo->y >> FRACBITS, player->mo->z >> FRACBITS);
    P_SetMessage(player, textBuffer, true);
}

static void CheatScriptFunc1(player_t * player, const char *args)
{
    P_SetMessage(player, "RUN WHICH SCRIPT(01-99)?", true);
}

static void CheatScriptFunc3(player_t * player, const char *args)
{
    int script;
    byte script_args[3];
    int tens, ones;
    char textBuffer[40];

    tens = args[0] - '0';
    ones = args[1] - '0';
    script = tens * 10 + ones;
    if (script < 1)
        return;
    if (script > 99)
        return;
    script_args[0] = script_args[1] = script_args[2] = 0;

    if (P_StartACS(script, 0, script_args, player->mo, NULL, 0))
    {
        M_snprintf(textBuffer, sizeof(textBuffer),
                   "RUNNING SCRIPT %.2d", script);
        P_SetMessage(player, textBuffer, true);
    }
}

static void CheatRevealFunc(player_t * player, const char *args)
{
    cheating = (cheating + 1) % 3;
}

static const Cheat_t Cheats[] = {
    {CheatGodFunc, "satan", "bgokey"},
    {CheatNoClipFunc, "casper", "rjohnson"},
    {CheatWeaponsFunc, "nra", "crhinehart"},
    {CheatHealthFunc, "clubmed", "sgurno"},
    {CheatKeysFunc, "locksmith", "mraymondjudy"},
    {CheatArtifactAllFunc, "indiana", "braffel"},
    {CheatPuzzleFunc, "sherlock", "tmoore"},
    {CheatWarpFunc, "visit?""?", "bpelletier?""?"},
    {CheatPigFunc, "deliverance", "ebiessman"},
    {CheatMassacreFunc, "butcher", "cstika"},
    {CheatIDKFAFunc, "conan", "rambo"},
    {CheatQuickenFunc1, "martek", "quicken"},
    {CheatQuickenFunc2, "martekmartek", "quickenquicken"},
    {CheatQuickenFunc3, "martekmartekmartek", "quickenquickenquicken"},
    {CheatClassFunc1, "shadowcaster", "plipo"},
    {CheatClassFunc2, "shadowcaster?", "plipo?"},
    {CheatInitFunc, "init", "init"},
    {CheatVersionFunc, "mrjones", "pmacarther"},
    {CheatDebugFunc, "where", "jsumwalt"},
    {CheatScriptFunc1, "puke", "mwagabaza"},
    {CheatScriptFunc3, "puke?""?", "mwagabaza?""?"},
    {CheatRevealFunc, "mapsco", "reveal"},
};

// How many of the keys typed last a cheat is, or 0 if they are not it
static int CheatTyped(const char *cheat)
{
    const int len = strlen(cheat);
    const char *const keys = typed + CHEAT_KEYS - len;

    for (int i = 0; i < len; i++)
    {
        if (cheat[i] != keys[i] && (cheat[i] != '?' || !keys[i]))
            return 0;
    }
    return len;
}

boolean SB_Responder(event_t * event)
{
    player_t *const player = &players[consoleplayer];
    boolean eat = false;

    if (event->type != ev_keydown || gameskill == sk_nightmare || player->health <= 0)
        return false;
    memmove(typed, typed + 1, CHEAT_KEYS - 1);
    typed[CHEAT_KEYS - 1] = event->data1;
    for (size_t i = 0; i < arrlen(Cheats); i++)
    {
        const char *const cheat = gamemode == shareware ? Cheats[i].demo : Cheats[i].full;
        const int len = CheatTyped(cheat);

        if (len)
        {
            Cheats[i].func(player, typed + CHEAT_KEYS - len + strcspn(cheat, "?"));
            S_StartSound(NULL, SFX_PLATFORM_STOP);
            eat = true;
        }
    }
    return eat;
}
