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
#include "p_local.h"
#include "r_local.h"
#include "s_sound.h"
#include "sv_save.h"

#define LEFT_DIR 0
#define RIGHT_DIR 1
#define ITEM_HEIGHT 20
#define SELECTOR_XOFFSET (-28)
#define SELECTOR_YOFFSET (-1)
#define SLOTTEXTLEN 16
#define ASCII_CURSOR '['

// What the two games call the same, or the like
#if HEXEN
#define SFX_ASK SFX_CHAT
#define SFX_SLIDE SFX_PICKUP_KEY
#define SFX_CHOOSE SFX_DOOR_LIGHT_CLOSE
#define SFX_MOVE SFX_FIGHTER_HAMMER_HITWALL
#define SFX_BACK SFX_PICKUP_KEY
#define SFX_OPEN SFX_PLATFORM_STOP
#else
#define SFX_ASK sfx_chat
#define SFX_SLIDE sfx_keyup
#define SFX_CHOOSE sfx_dorcls
#define SFX_MOVE sfx_switch
#define SFX_BACK sfx_switch
#define SFX_OPEN sfx_dorcls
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
    MENU_CLASS,                 // or episode
    MENU_SKILL,
    MENU_OPTIONS,
    MENU_OPTIONS2,
    MENU_FILES,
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
static byte MenuPClass;         // or episode
static byte menu;               // MENU_
static byte itPos[NUM_MENUS] = {0, 0, 2};       // the item selected in each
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

static int DrText(const char *text, int x, int y, int font, int last, int space, boolean draw)
{
    while (const byte c = *text++)
    {
        const int patch = font + c - 33;

        if (c < 33 || patch > last || !vpatch_present(patch))
        {
            x += space;
            continue;
        }
        if (draw)
            V_DrawPatch(x, y, patch);
        x += vpatch_width(resolve_vpatch_handle(patch)) - 1;
    }
    return x;
}

void MN_DrTextA(const char *text, int x, int y)
{
    DrText(text, x, y, VPATCH_FONTA, VPATCH_FONTA_LAST, 5, true);
}

#if HEXEN
void MN_DrTextAYellow(const char *text, int x, int y)
{
    DrText(text, x, y, VPATCH_FONTAY, VPATCH_FONTAY_LAST, 5, true);
}
#endif

int MN_TextAWidth(const char *text)
{
    return DrText(text, 0, 0, VPATCH_FONTA, VPATCH_FONTA_LAST, 5, false);
}

void MN_DrTextB(const char *text, int x, int y)
{
    DrText(text, x, y, VPATCH_FONTB, VPATCH_FONTB_LAST, 8, true);
}

int MN_TextBWidth(const char *text)
{
    return DrText(text, 0, 0, VPATCH_FONTB, VPATCH_FONTB_LAST, 5, false);
}

void MN_DrCenteredA(const char *text, int y)
{
    MN_DrTextA(text, 160 - MN_TextAWidth(text) / 2, y);
}

void MN_DrCenteredB(const char *text, int y)
{
    MN_DrTextB(text, 160 - MN_TextBWidth(text) / 2, y);
}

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
    P_SetMessage(&players[consoleplayer], messageson ? "MESSAGES ON" : "MESSAGES OFF", true);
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

static void SCSaveGame(int option)
{
    char *const text = SlotText[option];

    if (gamestate != GS_LEVEL)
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
#else // without the "E1M1:  "
        M_StringCopy(text, P_GetMapName(gameepisode, gamemap) + 7, SLOTTEXTLEN + 1);
#endif
    G_SaveGame(option, text);
    MN_DeactivateMenu();
    if (quicksave == -1)
        quicksave = option + 1;
}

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

static void SCSkill(int option)
{
#if HEXEN
    PlayerClass[consoleplayer] = (pclass_t) MenuPClass;
    G_DeferredNewGame((skill_t) option);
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

// With the status bar or without: the renderer has no smaller view.
static void SCScreenSize(int option)
{
    R_SetViewSize(option == RIGHT_DIR ? 11 : 10, 0);
    I_MD_SaveVideoSettings();
}

// DRAWING -----------------------------------------------------------------

// These are only in the title pages' pack, like the classes' pictures.
static void DrawMainMenu(void)
{
    V_DrawPatch(88, 0, VPATCH_M_HTIC);
#if HEXEN
    const int frame = (MenuTime / 5) % 7;

    V_DrawPatch(37, 80, VPATCH_MAULO + (frame + 2) % 7);
    V_DrawPatch(278, 80, VPATCH_MAULO + frame);
#else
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
#endif

static void DrawFilesMenu(void)
{
    // clear out the quicksave/quickload stuff
    quicksave = 0;
    quickload = 0;
    P_ClearMessage(&players[consoleplayer]);
}

static void DrawFileSlots(void)
{
    if (!slottextloaded)
    {
        for (int i = 0; i < SV_SLOTS; i++)
            SlotStatus[i] = SV_SlotText(i, SlotText[i], SLOTTEXTLEN + 1);
        slottextloaded = true;
    }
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
}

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

// THE MENUS ---------------------------------------------------------------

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
#else
    {"THOU NEEDETH A WET-NURSE", SCSkill, ITT_EFUNC, sk_baby},
    {"YELLOWBELLIES-R-US", SCSkill, ITT_EFUNC, sk_easy},
    {"BRINGEST THEM ONETH", SCSkill, ITT_EFUNC, sk_medium},
    {"THOU ART A SMITE-MEISTER", SCSkill, ITT_EFUNC, sk_hard},
    {"BLACK PLAGUE POSSESSES THEE", SCSkill, ITT_EFUNC, sk_nightmare}
#endif
};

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

// The pages of INFO, which are in the title pages' pack only. The first, how
// to buy the whole game, is Heretic's shareware's.
static const char InfoPages[][7] = {
#if HERETIC
    "ORDER",
#endif
    "HELP1", "HELP2", "CREDIT"
};

static int ItemCount(void)
{
    return Menus[menu].itemCount - (menu == MENU_MAIN && gamestate != GS_DEMOSCREEN);
}

void MN_Ticker(void)
{
    if (MenuActive)
        MenuTime++;
}

void MN_Drawer(void)
{
    static const char questions[][40] = {
        "ARE YOU SURE YOU WANT TO QUIT?",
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
    if (!MenuActive)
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
        if (m->items[i].text)
            MN_DrTextB(m->items[i].text, m->x, m->y + i * ITEM_HEIGHT);
    }
    V_DrawPatch(m->x + SELECTOR_XOFFSET, m->y + itPos[menu] * ITEM_HEIGHT + SELECTOR_YOFFSET,
                MenuTime & 16 ? VPATCH_M_SLCTR1 : VPATCH_M_SLCTR2);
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

boolean MN_Responder(event_t *event)
{
    const int key = event->data1;

    if (event->type != ev_keydown)
        return false;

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
    const MenuItem_t *const item = &m->items[*pos];

    if (key == key_menu_down || key == key_menu_up)
    {
        do
        {
            *pos = (*pos + (key == key_menu_down ? 1 : count - 1)) % count;
        }
        while (m->items[*pos].type == ITT_EMPTY);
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
            if (m->items[i].text && toupper(key) == m->items[i].text[0])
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
    S_StartSound(NULL, SFX_OPEN);
    P_ClearMessage(&players[consoleplayer]);
}
