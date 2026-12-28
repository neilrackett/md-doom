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
// DESCRIPTION:
//	Status bar code.
//	Does the face/direction indicator animatin.
//	Does palette indicators as well (red pain/berserk, bright pickup)
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

// The status bar, what pops up from it, the text over the view, and the
// cheats: st_stuff.c, st_lib.c and hu_stuff.c. The RP2040 draws every frame
// whole, so nothing here remembers what it has drawn, and what was for net
// games is gone.

#include <ctype.h>

#include "doomdef.h"
#include "am_map.h"
#include "hx_main.h"
#include "m_random.h"
#include "p_local.h"
#include "r_local.h"
#include "s_sound.h"

// Palette indices.
// For damage/bonus red-/gold-shifts
#define STARTREDPALS            1
#define STARTBONUSPALS          9
#define NUMREDPALS              8
#define NUMBONUSPALS            4
// Radiation suit, green shift.
#define RADIATIONPAL            13

#define ST_Y                    168

// Ammunition counter.
// haleyjd 20110213 [STRIFE]: ammo counters for the popup widget
#define ST_POPUPAMMOX           206
#define ST_POPUPMAXAMMOX        239
static const uint8_t st_yforammo[NUMAMMO] = { 75, 99, 91, 139, 131, 115, 123 };

// names for ammo patches
static const uint8_t invammo[NUMAMMO] =
{
    VPATCH_I_BLIT, VPATCH_I_XQRL, VPATCH_I_PQRL, VPATCH_I_BRY1, VPATCH_I_ROKT,
    VPATCH_I_GRN1, VPATCH_I_GRN2
};

// MD/Strife: the pictures of what can be carried, by its sprite
#define ICON(name) {SPR_##name, VPATCH_I_##name}
static const struct { uint16_t sprite; uint8_t patch; } icons[] =
{
    ICON(ARM1), ICON(ARM2), ICON(BCRY), ICON(BEAC), ICON(BFLM), ICON(BKPK),
    ICON(BLIT), ICON(BRY1), ICON(CHST), ICON(COIN), ICON(COMM), ICON(CRD1),
    ICON(CRD2), ICON(FUBR), ICON(FULL), ICON(FUSL), ICON(GOID), ICON(GRN1),
    ICON(GRN2), ICON(GUNT), ICON(GYID), ICON(HAND), ICON(HELT), ICON(KY1G),
    ICON(KY2S), ICON(KY3B), ICON(MASK), ICON(MDKT), ICON(ORAC), ICON(PMUP),
    ICON(PQRL), ICON(PRIS), ICON(PWR1), ICON(PWR2), ICON(PWR3), ICON(RELC),
    ICON(ROKT), ICON(SHD1), ICON(STMP), ICON(TOKN), ICON(TPAS), ICON(WARE),
    ICON(XQRL)
};
static_assert(NUM_VPATCHES <= 256, "");

// main player in game
#define plyr (&players[consoleplayer])

// villsa [STRIFE]
// Which popup is displayed, if any
enum { POP_NONE, POP_INVENTORY, POP_KEYS, POP_OBJECTIVE };
static byte     st_popup;
static int      st_popupdisplaytics;
static int      st_keypage;
static boolean  st_keystate;

//=============================================================================
//
// Text
//
//=============================================================================

// How wide a letter is: a space if the font does not have it.
static int LetterWidth(int font, int c)
{
    c = toupper(c) - 33;
    if (c < 0 || c >= 63)
        return 4;
    return vpatch_width(resolve_vpatch_handle(font + c));
}

//
// M_WriteText, HUlib_drawYellowText
//
// Returns the y after its last line. MD/Strife: whole words go to the next
// line, which M_DialogDimMsg saw to before the text was drawn.
//
static int DrawText(int font, int x, int y, int linestep, const char *text)
{
    int cx = x;

    for (const char *ch = text; *ch; ch++)
    {
        const int c = *ch;

        if (c == '\n')
        {
            cx = x;
            y += linestep;
            continue;
        }
        // haleyjd 09/04/10: [STRIFE] Don't draw spaces at the start of lines.
        if (c == ' ' && cx == x)
            continue;
        if (c != ' ' && ch != text && (ch[-1] == ' ' || ch[-1] == '\n'))
        {
            int end = cx;
            for (const char *w = ch; *w && *w != ' ' && *w != '\n'; w++)
                end += LetterWidth(font, *w);
            if (end > SCREENWIDTH - 20 && cx != x)
            {
                cx = x;
                y += linestep;
            }
        }
        const int w = LetterWidth(font, c), patch = toupper(c) - 33;
        // haleyjd 20110213: Underscores are replaced by spaces.
        if (patch < 0 || patch >= 63 || (c == '_' && font == VPATCH_STBFN))
        {
            cx += 4;
            continue;
        }
        if (cx + w > SCREENWIDTH - 20 && cx != x)
        {
            cx = x;
            y += linestep;
        }
        if (y > SCREENHEIGHT - 8)
            break;
        V_DrawPatch(cx, y, font + patch);
        cx += w;
    }
    // [STRIFE] Return final y coordinate.
    return y + 12;
}

int M_WriteText(int x, int y, const char *string)
{
    return DrawText(VPATCH_STCFN, x, y, 11, string);
}

void HUlib_drawYellowText(int x, int y, const char *text)
{
    DrawText(VPATCH_STBFN, x, y, 12, text);
}

//
// The message at the top of the screen
//

static const char *hu_message;
static int hu_until;

// MD/Strife: as raven/ calls it. Strife's own code sets player->message.
void P_SetMessage(player_t *player, const char *message, boolean ultmsg)
{
    player->message = message;
}

void P_ClearMessage(player_t *player)
{
    player->message = hu_message = NULL;
}

//
// HU_addMessage
//
// haleyjd 09/18/10: [STRIFE] New function
// Breaks it in two if it is too long for a line.
//
static void HU_DrawMessage(void)
{
    const char *rover;
    int width = 0, x = 0, y = 0;

    if (plyr->message)
    {
        hu_message = plyr->message;
        hu_until = gametic + MESSAGETICS;
        plyr->message = NULL;
    }
    if (!hu_message || gametic >= hu_until)
        return;

    // Copy as much of message as will fit on screen
    for (rover = hu_message; *rover; rover++)
    {
        if ((*rover == ' ' || *rover == '-') && width > 285)
            break;
        width += LetterWidth(VPATCH_STCFN, *rover);
    }
    if (width > SCREENWIDTH)
    {
        while (rover > hu_message && *rover != ' ')
            rover--;
    }
    for (const char *ch = hu_message; *ch; ch++)
    {
        const int w = LetterWidth(VPATCH_STCFN, *ch), patch = toupper(*ch) - 33;

        if (ch == rover)
        {
            x = 0;
            y += 9;
        }
        if (x + w > SCREENWIDTH)
            break;
        if (patch >= 0 && patch < '_' - 33) // [STRIFE]: Underscores excluded
            V_DrawPatch(x, y, VPATCH_STCFN + patch);
        x += w;
    }
}

//=============================================================================
//
// The bar
//
//=============================================================================

//
// Draws a number whose last digit is at x.
//
// haleyjd 20100919: [STRIFE] New function
//
static void DrawNum(int font, int x, int y, int num)
{
    if (num < 0)
        num = 0;
    do
    {
        V_DrawPatch(x, y, font + num % 10);
        x -= vpatch_width(resolve_vpatch_handle(font)) + 1;
        num /= 10;
    }
    while (num);
}

static void ST_drawNumFontY(int x, int y, int num)
{
    DrawNum(VPATCH_INVFONY, x, y, num);
}

// STlib_drawNumPositive: one that ends before x
static void DrawNumBefore(int font, int x, int y, int num)
{
    DrawNum(font, x - vpatch_width(resolve_vpatch_handle(font)) - 1, y, num);
}

// A question mark if there is none
static int IconFor(int sprite)
{
    for (size_t i = 0; i < arrlen(icons); i++)
        if (icons[i].sprite == sprite)
            return icons[i].patch;
    return VPATCH_STCFN + 63 - 33;
}

//
// ST_drawLine
//
// haleyjd 20100920: [STRIFE] New function
// Basic horizontal line drawing routine used for the health bars.
//
static void DrawLifeBar(int x, int len, int color)
{
    static const uint8_t rows[4] = { 172, 173, 175, 176 };

    if (len <= 0)
        return;
    for (int i = 0; i < 4; i++)
        memset(I_VideoBuffer + rows[i] * SCREENWIDTH + x, color + (i & 1) * 3, len);
}

//
// ST_doRefresh
//
static void DrawBar(void)
{
    const ammotype_t ammo = weaponinfo[plyr->readyweapon].ammo;
    const int first = plyr->inventorycursor >= 6 ? plyr->inventorycursor - 5 : 0;
    const int health = plyr->health < 0 ? 0 : plyr->health;

    // draw main status bar
    V_DrawPatch(0, ST_Y, VPATCH_INVBACKL);
    V_DrawPatch(160, ST_Y, VPATCH_INVBACKR);

    // haleyjd 20100920: Draw life bars, once what is under them is there
    V_FlushPatches();
    const int length = 2 * (health > 100 ? 200 - health : health);
    DrawLifeBar(49, length, plyr->cheats & CF_GODMODE ? 226     // Gold
                : health < 11 ? 64      // Danger, Will Robinson!
                : health < 21 ? 80      // Caution
                : 96);                  // All is well.
    if (health > 100)
        DrawLifeBar(49 + length, 200 - length, 112);    // Shades of blue

    // Draw cursor.
    if (plyr->numinventory)
        V_DrawPatch(35 * (plyr->inventorycursor - first) + 42, 180, VPATCH_INVCURS);

    // Draw inventory bar
    for (int i = 0; i < 6 && first + i < plyr->numinventory; i++)
    {
        const inventory_t *const item = &plyr->inventory[first + i];

        V_DrawPatch(48 + 35 * i, 182, IconFor(item->sprite));
        ST_drawNumFontY(68 + 35 * i, 191, item->amount);
    }

    // haleyjd 20100919: Draw ammo
    if (ammo < NUMAMMO)
        V_DrawPatch(290, 180, invammo[ammo]);

    // haleyjd 20100919: Draw armor
    if (plyr->armortype)
    {
        V_DrawPatch(2, 177, plyr->armortype == 1 ? VPATCH_I_ARM2 : VPATCH_I_ARM1);
        ST_drawNumFontY(20, 191, plyr->armorpoints);
    }

    V_DrawPatch(0, 160, VPATCH_INVTOPL);
    V_DrawPatch(160, 160, VPATCH_INVTOPR);
    DrawNumBefore(VPATCH_INVFONG, 79, 162, health);
    if (ammo < NUMAMMO)
        DrawNumBefore(VPATCH_INVFONG, 311, 162, plyr->ammo[ammo]);
}

//=============================================================================
//
// What pops up
//
//=============================================================================

#define ST_KEYSPERPAGE   10
#define ST_KEYS_X        20
#define ST_KEYS_Y        63
#define ST_KEYNAME_X     17
#define ST_KEYNAME_Y      4
#define ST_KEYS_YSTEP    17
#define ST_KEYS_NUMROWS   5
#define ST_KEYS_COL2X   160

static boolean HasKeyOnPage(int page)
{
    for (int key = ST_KEYSPERPAGE * page; key < ST_KEYSPERPAGE * (page + 1) && key < NUMCARDS; key++)
        if (plyr->cards[key])
            return true;
    return false;
}

static void ClosePopup(void)
{
    st_popup = POP_NONE;
    st_popupdisplaytics = 0;
}

// The frame without a list of weapons, INVPBAK2 being one colour or near it
static void DrawPlainPopup(void)
{
    V_FlushPatches();
    V_DrawFilledBox(17, 56, 286, 100, 41);
    V_DrawPatch(2, 56, VPATCH_INVPOP2L);
    V_DrawPatch(160, 56, VPATCH_INVPOP2R);
}

//
// ST_drawKeysPopup
//
// haleyjd 20110213: [STRIFE] New function
//
static void DrawKeysPopup(void)
{
    DrawPlainPopup();
    for (int i = 0; i < ST_KEYSPERPAGE; i++)
    {
        const int key = ST_KEYSPERPAGE * st_keypage + i;
        const int x = i < ST_KEYS_NUMROWS ? ST_KEYS_X : ST_KEYS_COL2X;
        const int y = ST_KEYS_Y + i % ST_KEYS_NUMROWS * ST_KEYS_YSTEP;

        if (key >= NUMCARDS || !plyr->cards[key])
            continue;
        V_DrawPatch(x, y, IconFor(states[mobjinfo[MT_KEY_BASE + key].spawnstate].sprite()));
        if (const char *const name = P_ThingName(MT_KEY_BASE + key))
            HUlib_drawYellowText(x + ST_KEYNAME_X, y + ST_KEYNAME_Y, name);
    }
}

static void DrawObjectivePopup(void)
{
    char string[16];
    const int time = leveltime / TICRATE;

    DrawPlainPopup();
    HUlib_drawYellowText(24, 74, mission_objective);
    M_snprintf(string, sizeof(string), "%02d:%02d:%02d", time / 3600, time / 60 % 60, time % 60);
    HUlib_drawYellowText(210, 64, string);
}

static void DrawInventoryPopup(void)
{
    // MD/Strife: those that the demo lets the player have
    static const struct { uint8_t weapon, x, y, patch; } weapons[] =
    {
        { wp_elecbow, 38,  86, VPATCH_CBOWA0 },
        { wp_rifle,   40, 107, VPATCH_RIFLA0 },
        { wp_flame,   80, 117, VPATCH_FLAMA0 },
    };
    int keys = 0;

    V_DrawPatch(17, 56, VPATCH_INVPBAKL);
    V_DrawPatch(160, 56, VPATCH_INVPBAKR);
    V_DrawPatch(2, 56, VPATCH_INVPOPL);
    V_DrawPatch(160, 56, VPATCH_INVPOPR);

    for (int i = 0; i < NUMCARDS; i++)
        keys += plyr->cards[i];
    ST_drawNumFontY(261, 132, keys);

    for (size_t i = 0; i < arrlen(weapons); i++)
        if (plyr->weaponowned[weapons[i].weapon])
            V_DrawPatch(weapons[i].x, weapons[i].y, weapons[i].patch);

    // haleyjd 20110213: draw ammo
    for (int i = 0; i < NUMAMMO; i++)
    {
        DrawNumBefore(VPATCH_INVFONY, ST_POPUPAMMOX, st_yforammo[i], plyr->ammo[i]);
        DrawNumBefore(VPATCH_INVFONY, ST_POPUPMAXAMMOX, st_yforammo[i], plyr->maxammo[i]);
    }

    ST_drawNumFontY(261, 84, plyr->accuracy);
    ST_drawNumFontY(261, 108, plyr->stamina);

    if (plyr->powers[pw_communicator])
        V_DrawPatch(280, 130, VPATCH_I_COMM);
}

//
// SB_PaletteFlash
//
// ST_doPaletteStuff
//
void SB_PaletteFlash(boolean forceChange)
{
    static int st_palette = -1;
    int palette = 0;
    int cnt = plyr->damagecount;

    if (plyr->powers[pw_strength])
    {
        // slowly fade the berzerk out
        const int bzc = 12 - (plyr->powers[pw_strength] >> 6);

        if (bzc > cnt)
            cnt = bzc;
    }

    if (gamestate != GS_LEVEL)
    {
    }
    else if (cnt)
    {
        palette = (cnt + 7) >> 3;
        if (palette >= NUMREDPALS)
            palette = NUMREDPALS - 1;
        palette += STARTREDPALS;
    }
    else if (plyr->bonuscount)
    {
        palette = (plyr->bonuscount + 7) >> 3;
        if (palette >= NUMBONUSPALS)
            palette = NUMBONUSPALS - 1;
        palette += STARTBONUSPALS;
    }
    // haleyjd 20100831: [STRIFE] Flash green when in nukage, not when has
    // an environment suit (a breathing sound is played to indicate that
    // instead).
    else if (plyr->nukagecount > 16 * TICRATE || (plyr->nukagecount & 8))
        palette = RADIATIONPAL;

    if (palette != st_palette || forceChange)
    {
        st_palette = palette;
        I_SetPaletteNum(palette);
    }
}

static void DrawStatus(void)
{
    if (viewheight < SCREENHEIGHT || automapactive)
    {
        DrawBar();
    }
    else
    {
        const ammotype_t ammo = weaponinfo[plyr->readyweapon].ammo;

        ST_drawNumFontY(15, 194, plyr->health);
        if (ammo != am_noammo)
            ST_drawNumFontY(310, 194, plyr->ammo[ammo]);
    }
    if (st_popup == POP_INVENTORY)
        DrawInventoryPopup();
    else if (st_popup == POP_KEYS)
        DrawKeysPopup();
    else if (st_popup == POP_OBJECTIVE)
        DrawObjectivePopup();
}

void SB_Drawer(void)
{
    SB_PaletteFlash(false);
    if (!P_DialogPictureUp())
    {
        DrawStatus();
        if (!P_DialogPicture())
            HU_DrawMessage();
    }
    P_DialogDrawer();
}

void ST_Start(void)
{
    ClosePopup();
    st_keystate = false;
}

void SB_Ticker(void)
{
    if (st_popupdisplaytics && !--st_popupdisplaytics)
        ClosePopup();
}

//=============================================================================
//
// CHEATS
//
//=============================================================================

static void CheatGod(player_t *player, const char *)
{
    // 'omnipotent' cheat for toggleable god mode
    player->cheats ^= CF_GODMODE;
    if (player->cheats & CF_GODMODE)
        player->health = player->mo->health = 100;
    player->message = player->cheats & CF_GODMODE ? STSTR_DQDON : STSTR_DQDOFF;
}

static void CheatAmmo(player_t *player, const char *)
{
    // [STRIFE]: "BOOMSTIX" cheat for all normal weapons
    player->armorpoints = 200;
    player->armortype = 2;
    for (int i = 0; i < NUMWEAPONS; i++)
        if (weaponinfo[i].availabledemo)
            player->weaponowned[i] = true;
    for (int i = 0; i < NUMAMMO; i++)
        player->ammo[i] = player->maxammo[i];
    player->message = STSTR_FAADDED;
}

static void CheatKeys(player_t *player, const char *)
{
    // villsa [STRIFE]: "JIMMY" cheat for all keys
    #define FIRSTKEYSETAMOUNT   16
    const boolean had = player->cards[FIRSTKEYSETAMOUNT - 1];

    for (int i = 0; i < (had ? NUMCARDS : FIRSTKEYSETAMOUNT); i++)
        player->cards[i] = !had;
    player->message = had ? "Keys removed" : "Cheater Keys Added";
}

static void CheatNoClip(player_t *player, const char *)
{
    // Noclip cheat - "ELVIS" (hah-hah :P )
    player->cheats ^= CF_NOCLIP;
    if (player->cheats & CF_NOCLIP)
        player->mo->flags |= MF_NOCLIP;
    else
        player->mo->flags &= ~MF_NOCLIP;
    player->message = player->cheats & CF_NOCLIP ? STSTR_NCON : STSTR_NCOFF;
}

static void CheatStealth(player_t *player, const char *)
{
    // villsa [STRIFE]: "GRIPPER" cheat; nothing to do with stealth...
    player->cheats ^= CF_NOMOMENTUM;
    player->message = player->cheats & CF_NOMOMENTUM ? "STEALTH BOOTS ON" : "STEALTH BOOTS OFF";
}

static void CheatPower(player_t *player, int power)
{
    // [STRIFE]: Handle berserk, invisibility, and envirosuit
    if (player->powers[power])
        player->powers[power] = (power != 1);
    else
        P_GivePower(player, power);
    player->message = STSTR_BEHOLDX;
}

static void CheatPumpUp(player_t *player, const char *args)
{
    switch (args[0])
    {
    case 'b':
        CheatPower(player, pw_strength);
        break;
    case 'i':
        CheatPower(player, pw_invisibility);
        break;
    case 'm':
        CheatPower(player, pw_ironfeet);
        break;
    case 'h':
        // [STRIFE]: PUMPUPH gives medical inventory items
        P_GiveItemToPlayer(player, SPR_STMP, MT_INV_MED1);
        P_GiveItemToPlayer(player, SPR_MDKT, MT_INV_MED2);
        P_GiveItemToPlayer(player, SPR_FULL, MT_INV_MED3);
        player->message = "you got the stuff!";
        break;
    case 'p':
        // [STRIFE]: PUMPUPP gives backpack
        P_GiveItemToPlayer(player, SPR_BKPK, MT_INV_SATCHEL);
        player->message = "you got the stuff!";
        break;
    case 's':
        // [STRIFE]: PUMPUPS gives stamina and accuracy upgrades
        P_GiveItemToPlayer(player, SPR_TOKN, MT_TOKEN_STAMINA);
        P_GiveItemToPlayer(player, SPR_TOKN, MT_TOKEN_NEW_ACCURACY);
        player->message = "you got the stuff!";
        break;
    case 't':
        // [STRIFE] PUMPUPT gives targeter
        P_GivePower(player, pw_targeter);
        player->message = "you got the stuff!";
        break;
    }
}

static void CheatPumpUpHelp(player_t *player, const char *)
{
    // 'behold' power-up menu
    player->message = STSTR_BEHOLD;
}

static void CheatWhere(player_t *player, const char *)
{
    // [STRIFE] 'GPS' for player position
    static char buf[52];

    M_snprintf(buf, sizeof(buf), "ang=0x%x;x,y=(0x%x,0x%x)",
               (unsigned) player->mo->angle, (unsigned) player->mo->x, (unsigned) player->mo->y);
    player->message = buf;
}

static void CheatRift(player_t *player, const char *args)
{
    // 'rift' change-level cheat
    const int map = (args[0] - '0') * 10 + args[1] - '0';

    if (map < FIRSTMAP || map > LASTMAP)
        return;
    player->message = STSTR_CLEV;
    G_RiftExitLevel(map, 0, player->mo->angle);
}

static void CheatScoot(player_t *player, const char *args)
{
    const int spot = args[0] - '1';

    if (spot < 0 || spot > 8 || !riftSpots[spot])
        return;
    player->message = "Spawning to spot";
    P_TeleportMove(player->mo, riftSpots[spot]->x * FRACUNIT, riftSpots[spot]->y * FRACUNIT);
}

static void CheatNuke(player_t *player, const char *)
{
    // villsa [STRIFE]
    stonecold ^= 1;
    player->message = "Kill 'em.  Kill 'em All";
}

static void CheatMidas(player_t *player, const char *)
{
    // villsa [STRIFE]
    player->message = "YOU GOT THE MIDAS TOUCH, BABY";
    P_GiveItemToPlayer(player, SPR_HELT, MT_TOKEN_TOUGHNESS);
}

static void CheatMap(player_t *, const char *)
{
    // MD/Strife: this one is am_map.c's, which has it with the map up only
    if (automapactive)
        cheating = (cheating + 1) % 3;
}

static const struct
{
    void (*func)(player_t *player, const char *args);
    const char *keys;           // as HX_CheatArgs wants them
} cheats[] =
{
    { CheatGod,        "omnipotent" },
    { CheatAmmo,       "boomstix" },
    { CheatKeys,       "jimmy" },
    { CheatNoClip,     "elvis" },
    { CheatStealth,    "gripper" },
    { CheatPumpUpHelp, "pumpup" },
    { CheatPumpUp,     "pumpup?" },
    { CheatWhere,      "gps" },
    { CheatRift,       "rift?" "?" },
    { CheatScoot,      "scoot?" },
    { CheatNuke,       "stonecold" },
    { CheatMidas,      "donnytrump" },
    { CheatMap,        "topo" },
};

//=============================================================================
//
// Keys
//
//=============================================================================

boolean SB_Responder(event_t *ev)
{
    const int key = ev->data1;

    if (ev->type == ev_keyup)
    {
        // villsa [STRIFE]
        if (key == key_invkey)
        {
            st_keystate = false;
            return true;
        }
        if (key != key_invpop && key != key_mission)
            return false;
        if (st_popup == (key == key_invpop ? POP_INVENTORY : POP_OBJECTIVE))
            ClosePopup();
        return true;
    }

    // haleyjd 20100927: No input allowed when the player is dead
    if (ev->type != ev_keydown || plyr->mo->health <= 0)
        return false;

    if (key == key_invquery) // inventory query
    {
        const inventory_t *const inv = &plyr->inventory[plyr->inventorycursor];
        static char msgbuf[52];

        if (inv->amount && plyr->inventorycursor < plyr->numinventory)
        {
            const char *const name = P_ThingName(inv->type);

            M_snprintf(msgbuf, sizeof(msgbuf), "%d %s", (int) inv->amount, name ? name : "item");
            plyr->message = msgbuf;
        }
    }
    else if (key == key_invpop)
    {
        ClosePopup();
        st_popup = POP_INVENTORY;
    }
    else if (key == key_mission)
    {
        ClosePopup();
        st_popup = POP_OBJECTIVE;
    }
    else if (key == key_invkey && !st_keystate)
    {
        // villsa [STRIFE] each press is the next page, of those with keys
        const int page = st_popup == POP_KEYS ? st_keypage + 1 : 0;

        ClosePopup();
        st_keystate = true;
        if (page == 0 || HasKeyOnPage(page))
        {
            st_popup = POP_KEYS;
            st_keypage = page;
            st_popupdisplaytics = 50;
        }
    }

    if (key == key_invleft) // inventory move left
    {
        if (plyr->inventorycursor > 0)
            plyr->inventorycursor--;
        return true;
    }
    if (key == key_invright)
    {
        if (plyr->inventorycursor < plyr->numinventory - 1)
            plyr->inventorycursor++;
        return true;
    }
    if (key == key_invhome || key == key_invend)
    {
        plyr->inventorycursor = key == key_invend && plyr->numinventory ? plyr->numinventory - 1 : 0;
        return true;
    }

    if (key == key_message_refresh)
        hu_until = gametic + MESSAGETICS;

    HX_TypeCheat(key);
    for (size_t i = 0; i < arrlen(cheats); i++)
    {
        if (const char *const args = HX_CheatArgs(cheats[i].keys))
            cheats[i].func(plyr, args);
    }
    return false;
}
