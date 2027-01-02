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
// different is marked so, and what MD/Heretic has otherwise is from its
// heretic. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.


// The menus' tables are constant, and what was for net games, demos, CD
// music and joysticks (i_input.c makes keys of those) is gone.

#include "game.h"
#include <ctype.h>
#include "am_map.h"
#include "hx_main.h"
#include "md_settings.h"
#include "p_local.h"
#include "r_local.h"
#include "s_sound.h"
#include "sv_save.h"

#define LEFT_DIR 0
#define RIGHT_DIR 1
#define SELECTOR_XOFFSET (-28)
#define SLOTTEXTLEN 16
#if STRIFE
#define ITEM_HEIGHT 19
#define SELECTOR_YOFFSET (-5)
#define ASCII_CURSOR '_'
#define VPATCH_FONTA VPATCH_STCFN
#define VPATCH_FONTA_LAST VPATCH_STCFN_LAST
#define VPATCH_FONTB VPATCH_STBFN
#define VPATCH_FONTB_LAST VPATCH_STBFN_LAST
#else
#define ITEM_HEIGHT 20
#define SELECTOR_YOFFSET (-1)
#define ASCII_CURSOR '['
#endif

// What the games call the same, or the like
#if HEXEN
#define SFX_ASK SFX_CHAT
#define SFX_SLIDE SFX_PICKUP_KEY
#define SFX_CHOOSE SFX_DOOR_LIGHT_CLOSE
#define SFX_MOVE SFX_FIGHTER_HAMMER_HITWALL
#define SFX_BACK SFX_PICKUP_KEY
#define SFX_OPEN SFX_PLATFORM_STOP
#elif STRIFE
#define SFX_ASK sfx_swtchn
#define SFX_SLIDE sfx_stnmov
#define SFX_CHOOSE sfx_swtchn
#define SFX_MOVE sfx_pstop
#define SFX_BACK sfx_swtchn
#define SFX_OPEN sfx_swtchn
#define SFX_CLOSE sfx_mtalht
#else
#define SFX_ASK sfx_chat
#define SFX_SLIDE sfx_keyup
#define SFX_CHOOSE sfx_dorcls
#define SFX_MOVE sfx_switch
#define SFX_BACK sfx_switch
#define SFX_OPEN sfx_dorcls
#endif
#if !STRIFE
#define SFX_CLOSE SFX_OPEN
#endif

// TYPES -------------------------------------------------------------------

enum : byte
{
    ITT_EMPTY,
    ITT_EFUNC,
    ITT_LRFUNC,
    ITT_SETMENU
};

enum : byte
{
    MENU_MAIN,
#if !STRIFE
    MENU_CLASS,                 // or episode
#endif
    MENU_SKILL,
    MENU_OPTIONS,
    MENU_OPTIONS2,
#if !STRIFE
    MENU_FILES,
#endif
    MENU_LOAD,
    MENU_SAVE,
    NUM_MENUS,
    MENU_NONE
};

typedef struct
{
    const char *text;
    void (*func) (int option);
    byte type;                  // ITT_
    byte option;                // for the function, or MENU_ to go to
#if STRIFE
    byte patch;                 // drawn instead, if the pack has it
#endif
} MenuItem_t;

typedef struct
{
    const MenuItem_t *items;
    void (*drawFunc) (void);
    byte x, y;
    byte itemCount;
    byte prevMenu;
} Menu_t;

enum
{
    ASK_NOTHING,
    ASK_QUIT,
    ASK_ENDGAME,
    ASK_QUICKSAVE,
    ASK_QUICKLOAD,
    ASK_SUICIDE
};

boolean MenuActive;
byte typeofask;
int messageson = true;
#if HEXEN
boolean mn_SuicideConsole;
#endif
boolean md_booster_quit;        // quit to the Booster rather than GEM

static byte InfoType;           // the page of INFO being shown, or 0
#if !STRIFE
static byte MenuPClass;         // or episode
#endif
static byte menu;               // MENU_
#if STRIFE
static byte itPos[NUM_MENUS] = {0, 1};  // the item selected in each
#else
static byte itPos[NUM_MENUS] = {0, 0, 2};       // the item selected in each
#endif
static int MenuTime;

static boolean FileMenuKeySteal;
static boolean slottextloaded;
static char SlotText[SV_SLOTS][SLOTTEXTLEN + 2];
static char oldSlotText[SLOTTEXTLEN + 2];
static byte SlotStatus[SV_SLOTS];
static byte slotptr;
static byte currentSlot;
static int8_t quicksave;        // a slot + 1, or -1 if it is being chosen
static int8_t quickload;

// TEXT --------------------------------------------------------------------

// how: as V_DrawPatchN has it, or -1 to only measure it
static int DrText(const char *text, int x, int y, int font, int last, int space, int how)
{
#if STRIFE
    const int apart = 0;
    space = 4;
#else
    const int apart = -1;
#endif
    while (byte c = *text++)
    {
#if STRIFE
        c = toupper(c);
#endif
        const int patch = font + c - 33;

        if (c < 33 || patch > last || !vpatch_present(patch))
        {
            x += space;
            continue;
        }
        if (how >= 0)
            V_DrawPatchN(x, y, patch, how);
        x += vpatch_width(resolve_vpatch_handle(patch)) + apart;
    }
    return x;
}

void MN_DrTextA(const char *text, int x, int y)
{
    DrText(text, x, y, VPATCH_FONTA, VPATCH_FONTA_LAST, 5, 0);
}

#if HEXEN
void MN_DrTextAYellow(const char *text, int x, int y)
{
    DrText(text, x, y, VPATCH_FONTAY, VPATCH_FONTAY_LAST, 5, 0);
}
#endif

int MN_TextAWidth(const char *text)
{
    return DrText(text, 0, 0, VPATCH_FONTA, VPATCH_FONTA_LAST, 5, -1);
}

void MN_DrTextB(const char *text, int x, int y)
{
    DrText(text, x, y, VPATCH_FONTB, VPATCH_FONTB_LAST, 8, 0);
}

int MN_TextBWidth(const char *text)
{
    return DrText(text, 0, 0, VPATCH_FONTB, VPATCH_FONTB_LAST, 5, -1);
}

void MN_DrCenteredA(const char *text, int y)
{
    MN_DrTextA(text, 160 - MN_TextAWidth(text) / 2, y);
}

void MN_DrCenteredB(const char *text, int y)
{
    MN_DrTextB(text, 160 - MN_TextBWidth(text) / 2, y);
}

#if STRIFE
void MN_DrawCursor(int x, int y)
{
    V_DrawPatch(x + SELECTOR_XOFFSET, y + SELECTOR_YOFFSET, VPATCH_M_CURS + gametic / 5 % 8);
}
#endif

// ITEMS -------------------------------------------------------------------

static void Pause(void)
{
    paused = gamestate == GS_LEVEL;
}

static void Open(int which)
{
    MenuActive = true;
    FileMenuKeySteal = false;
    slottextloaded = false;     // reload the slot text, when needed
    MenuTime = 0;
    menu = which;
    Pause();
}

static void Ask(int what)
{
    MenuActive = false;
    typeofask = what;
    Pause();
}

static void SCQuitGame(int option)
{
    Ask(ASK_QUIT);
}

static void SCEndGame(int option)
{
    if (gamestate == GS_LEVEL)
        Ask(ASK_ENDGAME);
}

static void SCMessages(int option)
{
    messageson ^= 1;
#if STRIFE
    P_SetMessage(&players[consoleplayer],
                 messageson ? "Conversation Text On" : "Conversation Text Off", true);
#else
    P_SetMessage(&players[consoleplayer], messageson ? "MESSAGES ON" : "MESSAGES OFF", true);
#endif
    S_StartSound(NULL, SFX_ASK);
}

static void SCInfo(int option)
{
    InfoType = HERETIC && gamemode != shareware ? 2 : 1;
    MenuActive = true;
}

static void SCLoadGame(int option)
{
    if (!SlotStatus[option])
        return;                 // Don't try to load from an empty slot
    G_LoadGame(option);
    MN_DeactivateMenu();
    if (quickload == -1)
        quickload = option + 1;
}

static boolean CanSave(void)
{
#if STRIFE
    if (players[0].health <= 0 || (players[0].cheats & CF_ONFIRE))
        return false;
#endif
    return gamestate == GS_LEVEL;
}

static void SCSaveGame(int option)
{
    char *const text = SlotText[option];

    if (!CanSave())
        return;
    if (!FileMenuKeySteal)
    {
        FileMenuKeySteal = true;
        M_StringCopy(oldSlotText, text, sizeof(oldSlotText));
        slotptr = strlen(text);
        text[slotptr] = ASCII_CURSOR;
        text[slotptr + 1] = 0;
        SlotStatus[option]++;
        currentSlot = option;
        return;
    }
    // with a gamepad there is nothing to type a name on
    if (!text[0])
#if HEXEN
        M_StringCopy(text, P_GetMapName(gamemap), SLOTTEXTLEN + 1);
#elif STRIFE // without the "AREA  1: "
        M_StringCopy(text, P_GetMapName(gamemap) + 9, SLOTTEXTLEN + 1);
#else // without the "E1M1:  "
        M_StringCopy(text, P_GetMapName(gameepisode, gamemap) + 7, SLOTTEXTLEN + 1);
#endif
    G_SaveGame(option, text);
    MN_DeactivateMenu();
    if (quicksave == -1)
        quicksave = option + 1;
}

#if !STRIFE
static void SCClass(int option)
{
#if HERETIC
    if (gamemode == shareware && option > 1)
    {
        P_SetMessage(&players[consoleplayer],
                     "ONLY AVAILABLE IN THE REGISTERED VERSION", true);
        return;
    }
#endif
    MenuPClass = option;
    menu = MENU_SKILL;
}
#endif

static void SCSkill(int option)
{
#if HEXEN
    PlayerClass[consoleplayer] = (pclass_t) MenuPClass;
    G_DeferredNewGame((skill_t) option);
#elif STRIFE
    G_DeferedInitNew((skill_t) option);
#else
    G_DeferedInitNew((skill_t) option, MenuPClass, 1);
#endif
    MN_DeactivateMenu();
}

static void Slide(int *value, int direction, int min, int max)
{
    *value += direction == RIGHT_DIR ? 1 : -1;
    *value = *value < min ? min : *value > max ? max : *value;
}

static void SCMouseSensi(int option)
{
    Slide(&mouseSensitivity, option, 0, 9);
}

static void SCSfxVolume(int option)
{
    Slide(&snd_MaxVolume, option, 0, 15);
}

static void SCMusicVolume(int option)
{
    Slide(&snd_MusicVolume, option, 0, 15);
    S_SetMusicVolume();
}

#if STRIFE
static void SCVoiceVolume(int option)
{
    Slide(&snd_VoiceVolume, option, 0, 15);
}
#endif

// With the status bar or without: the renderer has no smaller view.
static void SCScreenSize(int option)
{
    R_SetViewSize(option == RIGHT_DIR ? 11 : 10, 0);
    I_MD_SaveSettings();
}

// DRAWING -----------------------------------------------------------------

// Where the settings box is. Strife's * is a diamond, so it gets another.
static void DrawSettingsHint(void)
{
#if STRIFE
    static const char text[] = "KEYPAD    FOR SETTINGS";

    MN_DrCenteredA(text, MD_SETTINGS_HINT_Y);
    MD_SettingsStar(161 - MN_TextAWidth(text) / 2 + MN_TextAWidth("KEYPAD "));
#else
    static const char text[] = "KEYPAD * FOR SETTINGS";

    DrText(text, 160 - MN_TextAWidth(text) / 2, MD_SETTINGS_HINT_Y, VPATCH_FONTA, VPATCH_FONTA_LAST, 5, HX_PATCH_MENU);
#endif
}

// These are only in the title pages' pack, like the classes' pictures.
static void DrawMainMenu(void)
{
    if (gamestate == GS_DEMOSCREEN)
        DrawSettingsHint();
#if STRIFE
    if (vpatch_present(VPATCH_M_STRIFE))
        V_DrawPatch(84, 2, VPATCH_M_STRIFE);
    // clear out the quicksave/quickload stuff
    quicksave = 0;
    quickload = 0;
#else
    V_DrawPatch(88, 0, VPATCH_M_HTIC);
#endif
#if HEXEN
    const int frame = (MenuTime / 5) % 7;

    V_DrawPatch(37, 80, VPATCH_MAULO + (frame + 2) % 7);
    V_DrawPatch(278, 80, VPATCH_MAULO + frame);
#elif HERETIC
    const int frame = (MenuTime / 3) % 18;

    V_DrawPatch(40, 10, VPATCH_M_SKL + 17 - frame);
    V_DrawPatch(232, 10, VPATCH_M_SKL + frame);
#endif
}

#if HEXEN
static void DrawClassMenu(void)
{
    const int pclass = itPos[MENU_CLASS];

    MN_DrTextB("CHOOSE CLASS:", 34, 24);
    V_DrawPatch(174, 8, VPATCH_M_FBOX + pclass);
    V_DrawPatch(174 + 24, 8 + 12, VPATCH_M_FWALK + pclass * 4 + ((MenuTime >> 3) & 3));
}

static void DrawSkillMenu(void)
{
    static const char names[3][5][11] = {
        {"SQUIRE", "KNIGHT", "WARRIOR", "BERSERKER", "TITAN"},
        {"ALTAR BOY", "ACOLYTE", "PRIEST", "CARDINAL", "POPE"},
        {"APPRENTICE", "ENCHANTER", "SORCERER", "WARLOCK", "ARCHIMAGE"}
    };

    MN_DrTextB("CHOOSE SKILL LEVEL:", 74, 16);
    for (int i = 0; i < 5; i++)
        MN_DrTextB(names[MenuPClass][i], 120, 44 + i * ITEM_HEIGHT);
}
#elif STRIFE
static void DrawSkillMenu(void)
{
    V_DrawPatch(96, 14, VPATCH_M_NGAME);
    if (vpatch_present(VPATCH_M_SKILL))
        V_DrawPatch(54, 38, VPATCH_M_SKILL);
    else
        MN_DrCenteredB("CHOOSE YOUR SKILL LEVEL", 42);
}
#endif

#if !STRIFE
static void DrawFilesMenu(void)
{
    // clear out the quicksave/quickload stuff
    quicksave = 0;
    quickload = 0;
    P_ClearMessage(&players[consoleplayer]);
}
#endif

#if STRIFE
// Its left end, and then its middle and its right end, which come next
static void DrawRow(int x, int y, int left, int width)
{
    V_DrawPatch(x, y, left);
    for (int i = 1; i <= width; i++)
        V_DrawPatch(x + 8 * i, y, left + 1);
    V_DrawPatch(x + 8 * (width + 1), y, left + 2);
}
#endif

static void DrawFileSlots(void)
{
    if (!slottextloaded)
    {
        for (int i = 0; i < SV_SLOTS; i++)
            SlotStatus[i] = SV_SlotText(i, SlotText[i], SLOTTEXTLEN + 1);
        slottextloaded = true;
    }
#if STRIFE
    V_DrawPatch(72, 28, menu == MENU_LOAD ? VPATCH_M_LOADG : VPATCH_M_SAVEG);
    for (int i = 0; i < SV_SLOTS; i++)
    {
        const int y = 54 + i * ITEM_HEIGHT;

        DrawRow(80 - 8, y + 7, VPATCH_M_LSLEFT, 24);
        MN_DrTextA(SlotStatus[i] ? SlotText[i] : "empty slot", 80, y);
    }
#else
    MN_DrCenteredB(menu == MENU_LOAD ? "LOAD GAME" : "SAVE GAME", 10);
    for (int i = 0; i < SV_SLOTS; i++)
    {
        const int y = 30 + i * ITEM_HEIGHT;

        // in place of M_FSLOT, which is 5 KB of every pack
#if HEXEN
        V_DrawFilledBox(70, y, 190, 17, 0);
        V_DrawBox(70, y, 190, 17, 74);
#else
        V_DrawFilledBox(71, y + 1, 190, 18, 95);
        V_DrawBox(71, y + 1, 190, 18, 211);
#endif
        if (SlotStatus[i])
            MN_DrTextA(SlotText[i], 75, y + 5);
    }
#endif
}

#if STRIFE
// Under the item'th of a menu at y
static void DrawThermo(int x, int y, int item, int width, int dot)
{
    y += ITEM_HEIGHT * (item + 1);
    DrawRow(x, y + 6, VPATCH_M_THERML, width);
    V_DrawPatch(x + 8 + dot * 8, y + 2, VPATCH_M_THERMO);
}

static void DrawOptionsMenu(void)
{
    V_DrawPatch(108, 15, VPATCH_M_OPTION);
    MN_DrTextB(messageson ? "ON" : "OFF", 60 + MN_TextBWidth("CONVERSATION TEXT : "), 60 + ITEM_HEIGHT);
    DrawThermo(60, 60, 2, 2, screenblocks == 11);
}

static void DrawOptions2Menu(void)
{
    DrawThermo(80, 35, 0, 16, snd_MaxVolume);
    DrawThermo(80, 35, 2, 16, snd_MusicVolume);
    DrawThermo(80, 35, 4, 16, snd_VoiceVolume);
    DrawThermo(80, 35, 6, 10, mouseSensitivity);
}
#else
static void DrawSlider(int x, int y, int width, int slot)
{
    x += 24;
    y += 2 + ITEM_HEIGHT;
    V_DrawPatch(x - 32, y, VPATCH_M_SLDLT);
    for (int i = 0; i < width; i++)
        V_DrawPatch(x + i * 8, y, (width - i) & 1 ? VPATCH_M_SLDMD2 : VPATCH_M_SLDMD1);
    V_DrawPatch(x + width * 8, y, VPATCH_M_SLDRT);
    V_DrawPatch(x + 4 + slot * 8, y + 7, VPATCH_M_SLDKB);
}

static void DrawOptionsMenu(void)
{
    MN_DrTextB(messageson ? "ON" : "OFF", 196, 50);
    DrawSlider(88, 70, 10, mouseSensitivity);
}

static void DrawOptions2Menu(void)
{
    DrawSlider(90, 20, 2, screenblocks == 11);
    DrawSlider(90, 60, 16, snd_MaxVolume);
    DrawSlider(90, 100, 16, snd_MusicVolume);
}
#endif

// THE MENUS ---------------------------------------------------------------

#if STRIFE
static const MenuItem_t MainItems[] = {
    {"NEW GAME", NULL, ITT_SETMENU, MENU_SKILL, VPATCH_M_NGAME},
    {"OPTIONS", NULL, ITT_SETMENU, MENU_OPTIONS, VPATCH_M_OPTION},
    {"LOAD GAME", NULL, ITT_SETMENU, MENU_LOAD, VPATCH_M_LOADG},
    {"SAVE GAME", NULL, ITT_SETMENU, MENU_SAVE, VPATCH_M_SAVEG},
#define HELP_ITEM 4
    {"HELP", SCInfo, ITT_EFUNC, 0, VPATCH_M_RDTHIS},    // not in a level: Item()
    {"QUIT GAME", SCQuitGame, ITT_EFUNC, 0, VPATCH_M_QUITG}
};
#else
static const MenuItem_t MainItems[] = {
    {"NEW GAME", NULL, ITT_SETMENU, MENU_CLASS},
    {"OPTIONS", NULL, ITT_SETMENU, MENU_OPTIONS},
    {"GAME FILES", NULL, ITT_SETMENU, MENU_FILES},
    {"QUIT GAME", SCQuitGame, ITT_EFUNC, 0},
    {"INFO", SCInfo, ITT_EFUNC, 0}      // not in a level: ItemCount()
};

static const MenuItem_t ClassItems[] = {
#if HEXEN
    {"FIGHTER", SCClass, ITT_EFUNC, PCLASS_FIGHTER},
    {"CLERIC", SCClass, ITT_EFUNC, PCLASS_CLERIC},
    {"MAGE", SCClass, ITT_EFUNC, PCLASS_MAGE}
#else
    {"CITY OF THE DAMNED", SCClass, ITT_EFUNC, 1},
    {"HELL'S MAW", SCClass, ITT_EFUNC, 2},
    {"THE DOME OF D'SPARIL", SCClass, ITT_EFUNC, 3}
#endif
};

static const MenuItem_t FilesItems[] = {
    {"LOAD GAME", NULL, ITT_SETMENU, MENU_LOAD},
    {"SAVE GAME", NULL, ITT_SETMENU, MENU_SAVE}
};
#endif

static const MenuItem_t LoadItems[SV_SLOTS] = {
    {NULL, SCLoadGame, ITT_EFUNC, 0},
    {NULL, SCLoadGame, ITT_EFUNC, 1},
    {NULL, SCLoadGame, ITT_EFUNC, 2},
    {NULL, SCLoadGame, ITT_EFUNC, 3},
    {NULL, SCLoadGame, ITT_EFUNC, 4},
    {NULL, SCLoadGame, ITT_EFUNC, 5}
};

static const MenuItem_t SaveItems[SV_SLOTS] = {
    {NULL, SCSaveGame, ITT_EFUNC, 0},
    {NULL, SCSaveGame, ITT_EFUNC, 1},
    {NULL, SCSaveGame, ITT_EFUNC, 2},
    {NULL, SCSaveGame, ITT_EFUNC, 3},
    {NULL, SCSaveGame, ITT_EFUNC, 4},
    {NULL, SCSaveGame, ITT_EFUNC, 5}
};

static const MenuItem_t SkillItems[] = {
#if HEXEN // whose names depend on the class
    {NULL, SCSkill, ITT_EFUNC, sk_baby},
    {NULL, SCSkill, ITT_EFUNC, sk_easy},
    {NULL, SCSkill, ITT_EFUNC, sk_medium},
    {NULL, SCSkill, ITT_EFUNC, sk_hard},
    {NULL, SCSkill, ITT_EFUNC, sk_nightmare}
#elif STRIFE
    {"TRAINING", SCSkill, ITT_EFUNC, sk_baby, VPATCH_M_JKILL},
    {"ROOKIE", SCSkill, ITT_EFUNC, sk_easy, VPATCH_M_ROUGH},
    {"VETERAN", SCSkill, ITT_EFUNC, sk_medium, VPATCH_M_HURT},
    {"ELITE", SCSkill, ITT_EFUNC, sk_hard, VPATCH_M_ULTRA},
    {"BLOODBATH", SCSkill, ITT_EFUNC, sk_nightmare, VPATCH_M_NMARE}
#else
    {"THOU NEEDETH A WET-NURSE", SCSkill, ITT_EFUNC, sk_baby},
    {"YELLOWBELLIES-R-US", SCSkill, ITT_EFUNC, sk_easy},
    {"BRINGEST THEM ONETH", SCSkill, ITT_EFUNC, sk_medium},
    {"THOU ART A SMITE-MEISTER", SCSkill, ITT_EFUNC, sk_hard},
    {"BLACK PLAGUE POSSESSES THEE", SCSkill, ITT_EFUNC, sk_nightmare}
#endif
};

#if STRIFE
static const MenuItem_t OptionsItems[] = {
    {"END GAME", SCEndGame, ITT_EFUNC, 0},
    {"CONVERSATION TEXT : ", SCMessages, ITT_EFUNC, 0},
    {"SCREEN SIZE", SCScreenSize, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0},
    {"SOUND AND MOUSE...", NULL, ITT_SETMENU, MENU_OPTIONS2}
};

static const MenuItem_t Options2Items[] = {
    {"SFX VOLUME", SCSfxVolume, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0},
    {"MUSIC VOLUME", SCMusicVolume, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0},
    {"VOICE VOLUME", SCVoiceVolume, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0},
    {"MOUSE SENSITIVITY", SCMouseSensi, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0}
};

static const Menu_t Menus[NUM_MENUS] = {
    {MainItems, DrawMainMenu, 97, 45, 6, MENU_NONE},
    {SkillItems, DrawSkillMenu, 48, 63, 5, MENU_MAIN},
    {OptionsItems, DrawOptionsMenu, 60, 60, 5, MENU_MAIN},
    {Options2Items, DrawOptions2Menu, 80, 35, 8, MENU_OPTIONS},
    {LoadItems, DrawFileSlots, 80, 54, SV_SLOTS, MENU_MAIN},
    {SaveItems, DrawFileSlots, 80, 54, SV_SLOTS, MENU_MAIN}
};
#else
static const MenuItem_t OptionsItems[] = {
    {"END GAME", SCEndGame, ITT_EFUNC, 0},
    {"MESSAGES : ", SCMessages, ITT_EFUNC, 0},
    {"MOUSE SENSITIVITY", SCMouseSensi, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0},
    {"MORE...", NULL, ITT_SETMENU, MENU_OPTIONS2}
};

static const MenuItem_t Options2Items[] = {
    {"SCREEN SIZE", SCScreenSize, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0},
    {"SFX VOLUME", SCSfxVolume, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0},
    {"MUSIC VOLUME", SCMusicVolume, ITT_LRFUNC, 0},
    {NULL, NULL, ITT_EMPTY, 0}
};

static const Menu_t Menus[NUM_MENUS] = {
    {MainItems, DrawMainMenu, 110, 56, 5, MENU_NONE},
#if HEXEN
    {ClassItems, DrawClassMenu, 66, 66, 3, MENU_MAIN},
    {SkillItems, DrawSkillMenu, 120, 44, 5, MENU_CLASS},
#else
    {ClassItems, NULL, 80, 50, 3, MENU_MAIN},
    {SkillItems, NULL, 38, 30, 5, MENU_CLASS},
#endif
    {OptionsItems, DrawOptionsMenu, 88, 30, 5, MENU_MAIN},
    {Options2Items, DrawOptions2Menu, 90, 20, 6, MENU_OPTIONS},
    {FilesItems, DrawFilesMenu, 110, 60, 2, MENU_MAIN},
    {LoadItems, DrawFileSlots, 70, 30, SV_SLOTS, MENU_FILES},
    {SaveItems, DrawFileSlots, 70, 30, SV_SLOTS, MENU_FILES}
};
#endif

// The pages of INFO, which are in the title pages' pack only. The first, how
// to buy the whole game, is Heretic's shareware's.
static const char InfoPages[][7] = {
#if HERETIC
    "ORDER",
#endif
    "HELP1", "HELP2",
#if STRIFE
    "HELP3",
#endif
    "CREDIT"
};

static int ItemCount(void)
{
    return Menus[menu].itemCount - (menu == MENU_MAIN && gamestate != GS_DEMOSCREEN);
}

static const MenuItem_t *Item(int i)
{
#if STRIFE
    if (menu == MENU_MAIN && i >= HELP_ITEM && gamestate != GS_DEMOSCREEN)
        i++;
#endif
    return &Menus[menu].items[i];
}

void MN_Ticker(void)
{
    if (MenuActive)
        MenuTime++;
}

void MN_Drawer(void)
{
    static const char questions[][40] = {
#if STRIFE
        "Do you really want to leave?",
#else
        "ARE YOU SURE YOU WANT TO QUIT?",
#endif
        "ARE YOU SURE YOU WANT TO END THE GAME?",
        "DO YOU WANT TO QUICKSAVE THE GAME NAMED",
        "DO YOU WANT TO QUICKLOAD THE GAME NAMED",
        "ARE YOU SURE YOU WANT TO SUICIDE?"
    };

    if (typeofask)
    {
        MN_DrCenteredA(questions[typeofask - 1], 80);
        if (typeofask == ASK_QUIT)
            MN_DrCenteredA("PRESS Y FOR GEM OR B FOR THE BOOSTER", 90);
        else if (typeofask == ASK_QUICKSAVE || typeofask == ASK_QUICKLOAD)
            MN_DrCenteredA(SlotText[(typeofask == ASK_QUICKSAVE ? quicksave : quickload) - 1], 90);
    }
    if (!MenuActive || MD_SettingsUp())
        return;
    if (InfoType)
    {
        HX_DrawPage(InfoPages[InfoType - 1]);
        return;
    }
    const Menu_t *const m = &Menus[menu];

    if (m->drawFunc)
        m->drawFunc();
    for (int i = 0; i < ItemCount(); i++)
    {
        const MenuItem_t *const item = Item(i);

#if STRIFE
        if (item->patch && vpatch_present(item->patch))
            V_DrawPatch(m->x, m->y + i * ITEM_HEIGHT, item->patch);
        else
#endif
        if (item->text)
            MN_DrTextB(item->text, m->x, m->y + i * ITEM_HEIGHT);
    }
#if STRIFE
    MN_DrawCursor(m->x, m->y + itPos[menu] * ITEM_HEIGHT);
#else
    V_DrawPatch(m->x + SELECTOR_XOFFSET, m->y + itPos[menu] * ITEM_HEIGHT + SELECTOR_YOFFSET,
                MenuTime & 16 ? VPATCH_M_SLCTR1 : VPATCH_M_SLCTR2);
#endif
}

// KEYS --------------------------------------------------------------------

static void Answer(int key)
{
    const int what = typeofask;

    if (key == 'b' && what == ASK_QUIT)
        md_booster_quit = true;
    else if (key == key_menu_abort || key == KEY_ESCAPE)
        P_ClearMessage(&players[consoleplayer]);
    else if (key != key_menu_confirm)
        return;                 // don't let the keys filter thru

    typeofask = ASK_NOTHING;
    paused = false;
    if (key == key_menu_abort || key == KEY_ESCAPE)
        return;
    switch (what)
    {
        case ASK_QUIT:
            I_Quit();
            break;
        case ASK_ENDGAME:
            P_ClearMessage(&players[consoleplayer]);
            H2_StartTitle();
            break;
        case ASK_QUICKSAVE:
            P_SetMessage(&players[consoleplayer], "QUICKSAVING....", false);
            G_SaveGame(quicksave - 1, SlotText[quicksave - 1]);
            break;
        case ASK_QUICKLOAD:
            P_SetMessage(&players[consoleplayer], "QUICKLOADING....", false);
            G_LoadGame(quickload - 1);
            break;
#if HEXEN
        case ASK_SUICIDE:
            mn_SuicideConsole = true;
            break;
#endif
    }
}

// The keys that work while no menu is up
static boolean FunctionKey(int key)
{
    player_t *const player = &players[consoleplayer];
    const boolean playing = gamestate == GS_LEVEL;

    if (key == key_menu_decscreen || key == key_menu_incscreen)
    {
        if (automapactive)
            return false;       // Don't screen size in automap
        SCScreenSize(key == key_menu_incscreen ? RIGHT_DIR : LEFT_DIR);
        S_StartSound(NULL, SFX_SLIDE);
    }
    else if (key == key_menu_help && gamestate == GS_DEMOSCREEN)
    {
        SCInfo(0);
        S_StartSound(NULL, SFX_CHOOSE);
    }
    else if (key == key_menu_volume)
    {
        Open(MENU_OPTIONS2);
        S_StartSound(NULL, SFX_CHOOSE);
    }
    else if (key == key_menu_load || (key == key_menu_qload && quickload <= 0))
    {
        Open(MENU_LOAD);
        S_StartSound(NULL, SFX_CHOOSE);
        if (key == key_menu_qload)
        {
            quickload = -1;
            P_SetMessage(player, "CHOOSE A QUICKLOAD SLOT", true);
        }
    }
    else if (key == key_menu_qload)
    {
        Ask(ASK_QUICKLOAD);
        S_StartSound(NULL, SFX_ASK);
    }
#if STRIFE
    else if (playing && !CanSave() && (key == key_menu_save || key == key_menu_qsave))
    {
        S_StartSound(NULL, sfx_oof);
    }
    else if (playing && key == key_menu_detail)
    {
        // haleyjd 20110211: toggle autouse health state
        player->cheats ^= CF_AUTOHEALTH;
        P_SetMessage(player, player->cheats & CF_AUTOHEALTH
                     ? "Auto use health ON" : "Auto use health OFF", true);
        S_StartSound(NULL, SFX_ASK);
    }
#endif
    else if (playing && (key == key_menu_save || (key == key_menu_qsave && quicksave <= 0)))
    {
        Open(MENU_SAVE);
        S_StartSound(NULL, SFX_CHOOSE);
        if (key == key_menu_qsave)
        {
            quicksave = -1;
            P_SetMessage(player, "CHOOSE A QUICKSAVE SLOT", true);
        }
    }
    else if (playing && key == key_menu_qsave)
    {
        Ask(ASK_QUICKSAVE);
        S_StartSound(NULL, SFX_ASK);
    }
    else if (HEXEN && playing && key == key_menu_detail)
    {
        Ask(ASK_SUICIDE);
    }
    else if (playing && key == key_menu_endgame)
    {
        S_StartSound(NULL, SFX_ASK);
        SCEndGame(0);
    }
    else if (key == key_menu_messages)
    {
        SCMessages(0);
    }
    else if (key == key_menu_quit)
    {
        SCQuitGame(0);
        S_StartSound(NULL, SFX_ASK);
    }
    else if (key == key_menu_gamma)
    {
        static const char levels[][25] = {
            TXT_GAMMA_LEVEL_OFF,
            TXT_GAMMA_LEVEL_1,
            TXT_GAMMA_LEVEL_2,
            TXT_GAMMA_LEVEL_3,
            TXT_GAMMA_LEVEL_4
        };

        usegamma = (usegamma + 1) % 5;
        SB_PaletteFlash(true);  // force change
        P_SetMessage(player, levels[usegamma], false);
    }
    else
    {
        return false;
    }
    return true;
}

// Typing a saved game's name
static void EditName(event_t *event)
{
    char *const text = SlotText[currentSlot];
    const int c = toupper(event->data3);

    if (event->data1 == KEY_BACKSPACE)
    {
        if (slotptr)
            slotptr--;
    }
    else if (event->data1 == KEY_ESCAPE)
    {
        M_StringCopy(text, oldSlotText, sizeof(oldSlotText));
        SlotStatus[currentSlot]--;
        MN_DeactivateMenu();
        return;
    }
    else if (event->data1 == KEY_ENTER)
    {
        text[slotptr] = 0;      // clear the cursor
        SCSaveGame(currentSlot);
        return;
    }
    else if (slotptr < SLOTTEXTLEN && c > 0 && (isalnum(c) || strchr(" ,.-!", c)))
    {
        text[slotptr++] = c;
    }
    text[slotptr] = ASCII_CURSOR;
    text[slotptr + 1] = 0;
}

static void SettingsKey(int key)
{
    switch (MD_SettingsKey(key))
    {
        case MD_SETTINGS_NOTHING:
            break;
        case MD_SETTINGS_MOVED:
            S_StartSound(NULL, SFX_MOVE);
            break;
        case MD_SETTINGS_RESIZE:
            SCScreenSize(screenblocks == 11 ? LEFT_DIR : RIGHT_DIR);
            // fall through
        case MD_SETTINGS_CHANGED:
            S_StartSound(NULL, SFX_SLIDE);
            break;
        case MD_SETTINGS_CHOSE:
            S_StartSound(NULL, SFX_CHOOSE);
            break;
        case MD_SETTINGS_CLOSED:
            S_StartSound(NULL, SFX_BACK);
            break;
        case MD_SETTINGS_LEFT:
            MN_DeactivateMenu();
            break;
        case MD_SETTINGS_QUIT:
            SCQuitGame(0);
            S_StartSound(NULL, SFX_ASK);
            break;
    }
}

boolean MN_Responder(event_t *event)
{
    const int key = event->data1;

    if (event->type != ev_keydown)
        return false;

#if STRIFE
    if (menuindialog)
        return P_DialogResponder(key);
#endif
    if (InfoType)
    {
        InfoType = key == KEY_ESCAPE ? 0 : (InfoType + 1) % ((int) arrlen(InfoPages) + 1);
        if (!InfoType)
            MN_DeactivateMenu();
        S_StartSound(NULL, SFX_CHOOSE);
        return true;
    }
    if (typeofask)
    {
        Answer(key);
        return true;
    }
    if (MD_SettingsUp())
    {
        SettingsKey(key);
        return true;
    }
    if (key == MD_KEY_SETTINGS && !FileMenuKeySteal)
    {
        MD_SettingsOpen(MenuActive);
        if (MenuActive)
            S_StartSound(NULL, SFX_OPEN);
        else
            MN_ActivateMenu();
        return true;
    }
    if (!MenuActive)
    {
        if (FunctionKey(key))
            return true;
        if (key != key_menu_activate && gamestate != GS_DEMOSCREEN)
            return false;
        MN_ActivateMenu();
        return true;
    }
    if (FileMenuKeySteal)
    {
        EditName(event);
        return true;
    }

    const Menu_t *const m = &Menus[menu];
    const int count = ItemCount();
    byte *const pos = &itPos[menu];

    if (*pos >= count)
        *pos = 0;
    const MenuItem_t *const item = Item(*pos);

    if (key == key_menu_down || key == key_menu_up)
    {
        do
        {
            *pos = (*pos + (key == key_menu_down ? 1 : count - 1)) % count;
        }
        while (Item(*pos)->type == ITT_EMPTY);
        S_StartSound(NULL, SFX_MOVE);
    }
    else if (key == key_menu_left || key == key_menu_right)
    {
        if (item->type == ITT_LRFUNC)
        {
            item->func(key == key_menu_left ? LEFT_DIR : RIGHT_DIR);
            S_StartSound(NULL, SFX_SLIDE);
        }
    }
    else if (key == key_menu_forward)
    {
        if (item->type == ITT_SETMENU)
            menu = item->option;
        else
            item->func(item->type == ITT_LRFUNC ? RIGHT_DIR : item->option);
        S_StartSound(NULL, SFX_CHOOSE);
    }
    else if (key == key_menu_activate || (key == key_menu_back && m->prevMenu == MENU_NONE))
    {
        MN_DeactivateMenu();
    }
    else if (key == key_menu_back)
    {
        S_StartSound(NULL, SFX_BACK);
        menu = m->prevMenu;
    }
    else
    {
        for (int i = 0; i < count; i++)
        {
            if (Item(i)->text && toupper(key) == Item(i)->text[0])
            {
                *pos = i;
                return true;
            }
        }
        return false;
    }
    return true;
}

void MN_ActivateMenu(void)
{
    if (MenuActive)
        return;
    if (paused)
        S_ResumeSound();
    Open(MENU_MAIN);
    S_StartSound(NULL, SFX_OPEN);
}

void MN_DeactivateMenu(void)
{
    MenuActive = false;
    FileMenuKeySteal = false;
    paused = false;
    S_StartSound(NULL, SFX_CLOSE);
    P_ClearMessage(&players[consoleplayer]);
}
