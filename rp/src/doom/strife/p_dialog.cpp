//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2010 James Haley, Samuel Villarreal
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
//
// [STRIFE] New Module
//
// Dialog Engine for Strife
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

// MD/Strife: the conversations are read from the pack as they are needed (see
// dialogs() in tools/strifepack.py), a key is acted on in the tic after it, as
// the renderer can be at work when it is pressed, and the menu that Rogue made
// this of is here instead of in the menus.

#include "doomdef.h"
#include "ff.h"
#include "hx_main.h"
#include "m_controls.h"
#include "m_misc.h"
#include "m_random.h"
#include "p_local.h"
#include "s_sound.h"

#define MAXINVENTORYSLOTS   30
#define MDLG_MAXITEMS       3

// The mission objective: which log it is, and its text.
const char *mission_objective = "";
int mission_log;

boolean menuindialog;           // haleyjd 09/04/10: [STRIFE] New global
boolean menupause;              // haleyjd 08/29/10: [STRIFE] New global
static int menupausetime;       // haleyjd 09/04/10: [STRIFE] New global

// The object to which the player is speaking.
static mobj_t *dialogtalker;

// The talker's current angle
static angle_t dialogtalkerangle;

// MD/Strife: a message out of the pack, which goes with the level
static char dialogmessage[80];

// Health based on gameskill given by the front's medic
static const int healthamounts[] = { -100 , -75, -50, -50, -100 };

//=============================================================================
//
// Dialog State Sets
//
// These are used to animate certain actors in response to what happens in
// their dialog sequences.
//

typedef struct dialogstateset_s
{
    uint16_t type;    // the type of object
    uint16_t greet;   // greeting state, for start of dialog
    uint16_t yes;     // "yes" state, for an affirmative response
    uint16_t no;      // "no" state, when you don't have the right items
} dialogstateset_t;

static const dialogstateset_t dialogstatesets[] =
{
    { MT_PLAYER,       S_NULL,    S_NULL,    S_NULL    },
    { MT_SHOPKEEPER_W, S_MRGT_00, S_MRYS_00, S_MRNO_00 },
    { MT_SHOPKEEPER_B, S_MRGT_00, S_MRYS_00, S_MRNO_00 },
    { MT_SHOPKEEPER_A, S_MRGT_00, S_MRYS_00, S_MRNO_00 },
    { MT_SHOPKEEPER_M, S_MRGT_00, S_MRYS_00, S_MRNO_00 }
};

// Current dialog talker state
static const dialogstateset_t *dialogtalkerstates;

//=============================================================================
//
// Random Messages
//
// Rogue hard-coded these so they wouldn't have to repeat them several times
// in the SCRIPT00 lump, apparently.
//

#define MAXRNDMESSAGES 10

typedef struct rndmessage_s
{
    const char *type_name;
    const char *messages[MAXRNDMESSAGES];
} rndmessage_t;

static const rndmessage_t rndMessages[] =
{
    // Peasants
    {
        "PEASANT",
        {
            "PLEASE DON'T HURT ME.",

            "IF YOU'RE LOOKING TO HURT ME, I'M \n"
            "NOT REALLY WORTH THE EFFORT.",

            "I DON'T KNOW ANYTHING.",

            "GO AWAY OR I'LL CALL THE GUARDS!",

            "I WISH SOMETIMES THAT ALL THESE \n"
            "REBELS WOULD JUST LEARN THEIR \n"
            "PLACE AND STOP THIS NONSENSE.",

            "JUST LEAVE ME ALONE, OK?",

            "I'M NOT SURE, BUT SOMETIMES I THINK \n"
            "THAT I KNOW SOME OF THE ACOLYTES.",

            "THE ORDER'S GOT EVERYTHING AROUND HERE PRETTY WELL LOCKED UP TIGHT.",

            "THERE'S NO WAY THAT THIS IS JUST A \n"
            "SECURITY FORCE.",

            "I'VE HEARD THAT THE ORDER IS REALLY \n"
            "NERVOUS ABOUT THE FRONT'S \n"
            "ACTIONS AROUND HERE."
        }
    },
    // Rebel
    {
        "REBEL",
        {
            "THERE'S NO WAY THE ORDER WILL \n"
            "STAND AGAINST US.",

            "WE'RE ALMOST READY TO STRIKE. \n"
            "MACIL'S PLANS ARE FALLING IN PLACE.",

            "WE'RE ALL BEHIND YOU, DON'T WORRY.",

            "DON'T GET TOO CLOSE TO ANY OF THOSE BIG ROBOTS. THEY'LL MELT YOU DOWN \n"
            "FOR SCRAP!",

            "THE DAY OF OUR GLORY WILL SOON \n"
            "COME, AND THOSE WHO OPPOSE US WILL \n"
            "BE CRUSHED!",

            "DON'T GET TOO COMFORTABLE. WE'VE \n"
            "STILL GOT OUR WORK CUT OUT FOR US.",

            "MACIL SAYS THAT YOU'RE THE NEW \n"
            "HOPE. BEAR THAT IN MIND.",

            "ONCE WE'VE TAKEN THESE CHARLATANS DOWN, WE'LL BE ABLE TO REBUILD THIS "
            "WORLD AS IT SHOULD BE.",

            "REMEMBER THAT YOU AREN'T FIGHTING \n"
            "JUST FOR YOURSELF, BUT FOR \n"
            "EVERYONE HERE AND OUTSIDE.",

            "AS LONG AS ONE OF US STILL STANDS, \n"
            "WE WILL WIN."
        }
    },
    // Acolyte
    {
        "AGUARD",
        {
            "MOVE ALONG,  PEASANT.",

            "FOLLOW THE TRUE FAITH, ONLY THEN \n"
            "WILL YOU BEGIN TO UNDERSTAND.",

            "ONLY THROUGH DEATH CAN ONE BE \n"
            "TRULY REBORN.",

            "I'M NOT INTERESTED IN YOUR USELESS \n"
            "DRIVEL.",

            "IF I HAD WANTED TO TALK TO YOU I \n"
            "WOULD HAVE TOLD YOU SO.",

            "GO AND ANNOY SOMEONE ELSE!",

            "KEEP MOVING!",

            "IF THE ALARM GOES OFF, JUST STAY OUT OF OUR WAY!",

            "THE ORDER WILL CLEANSE THE WORLD \n"
            "AND USHER IT INTO THE NEW ERA.",

            "PROBLEM?  NO, I THOUGHT NOT.",
        }
    },
    // Beggar
    {
        "BEGGAR",
        {
            "ALMS FOR THE POOR?",

            "WHAT ARE YOU LOOKING AT, SURFACER?",

            "YOU WOULDN'T HAVE ANY EXTRA FOOD, WOULD YOU?",

            "YOU  SURFACE PEOPLE WILL NEVER \n"
            "                                                                 "
            "                                      UNDERSTAND US.",

            "HA, THE GUARDS CAN'T FIND US.  THOSE \n"
            "IDIOTS DON'T EVEN KNOW WE EXIST.",

            "ONE DAY EVERYONE BUT THOSE WHO SERVE THE ORDER WILL BE FORCED TO "
            "  JOIN US.",

            "STARE NOW,  BUT YOU KNOW THAT THIS WILL BE YOUR OWN FACE ONE DAY.",

            // Note: "NOTHING THING" is an authentic typo
            "THERE'S NOTHING THING MORE \n"
            "ANNOYING THAN A SURFACER WITH AN ATTITUDE!",

            "THE ORDER WILL MAKE SHORT WORK OF YOUR PATHETIC FRONT.",

            "WATCH YOURSELF SURFACER. WE KNOW OUR ENEMIES!"
        }
    },
    // Templar
    {
        "PGUARD",
        {
            "WE ARE THE HANDS OF FATE. TO EARN \n"
            "OUR WRATH IS TO FIND OBLIVION!",

            "THE ORDER WILL CLEANSE THE WORLD \n"
            "OF THE WEAK AND CORRUPT!",

            "OBEY THE WILL OF THE MASTERS!",

            "LONG LIFE TO THE BROTHERS OF THE \n"
            "ORDER!",

            "FREE WILL IS AN ILLUSION THAT BINDS \n"
            "THE WEAK MINDED.",

            "POWER IS THE PATH TO GLORY. TO \n"
            "FOLLOW THE ORDER IS TO WALK THAT \n"
            "PATH!",

            "TAKE YOUR PLACE AMONG THE \n"
            "RIGHTEOUS, JOIN US!",

            "THE ORDER PROTECTS ITS OWN.",

            "ACOLYTES?  THEY HAVE YET TO SEE THE FULL GLORY OF THE ORDER.",

            "IF THERE IS ANY HONOR INSIDE THAT \n"
            "PATHETIC SHELL OF A BODY, \n"
            "YOU'LL ENTER INTO THE ARMS OF THE \n"
            "ORDER."
        }
    }
};

//=============================================================================
//
// The pack's speeches
//
//=============================================================================

typedef struct
{
    mobjtype_t who, dropitem;   // 0 is none, as MT_FIELDGUARD says nothing
    int voice;                  // the sound, or 0
    int picture;                // its number in portraits[] and one, or 0
    int numchoices;
    const char *name;
    const char *text;
    const byte *choices;
} speech_t;

typedef struct
{
    int giveitem;               // item given when successful, or -1
    int needitems[MDLG_MAXITEMS];       // item needed for success, or 0
    int needamounts[MDLG_MAXITEMS];     // amount of items needed
    int next;                   // next dialog?
    int objective;              // the number of a log
    const char *text;           // normal text
    const char *textok;         // message given on success
    const char *textno;         // message given on failure
} choice_t;

// What the packs' pictures are called on the SD card
static const char portraits[][8] = { "M_LEDR0", "M_PEAS1", "M_PEAS7" };

static const byte *speeches;    // DIALOGS
static int numleveldialogs;     // how many are this level's own: the first
static int numdialogs;

static speech_t currentdialog;

static int Short(const byte **p)
{
    const int v = (*p)[0] | (*p)[1] << 8;

    *p += 2;
    return v;
}

static const char *String(const byte **p)
{
    const char *const text = (const char *) *p;

    *p += strlen(text) + 1;
    return text;
}

static speech_t GetSpeech(int num)
{
    const byte *p = speeches + 4 + 2 * num;
    speech_t s;

    p = speeches + Short(&p);
    s.who = Short(&p) - 1;
    s.dropitem = Short(&p) - 1;
    if (s.dropitem < 0)
        s.dropitem = 0;
    s.voice = *p++;
    s.picture = *p++;
    s.numchoices = *p++;
    s.name = String(&p);
    s.text = String(&p);
    s.choices = p;
    return s;
}

static choice_t GetChoice(int num)
{
    const byte *p = currentdialog.choices;
    choice_t c;

    do
    {
        c.giveitem = Short(&p) - 1;
        for (int i = 0; i < MDLG_MAXITEMS; i++)
        {
            c.needitems[i] = Short(&p) - 1;
            if (c.needitems[i] < 0)
                c.needitems[i] = 0;
        }
        for (int i = 0; i < MDLG_MAXITEMS; i++)
            c.needamounts[i] = Short(&p);
        c.next = (int8_t) *p++;
        c.objective = Short(&p);
        c.text = String(&p);
        c.textok = String(&p);
        c.textno = String(&p);
    }
    while (num--);
    return c;
}

//
// P_DialogLoad
//
// [STRIFE] New function
// haleyjd 09/02/10: Loads the dialog script for the current map.
//
void P_DialogLoad(void)
{
    const byte *p = speeches = (const byte *) W_CacheLumpName("DIALOGS", PU_STATIC);

    numleveldialogs = Short(&p);
    numdialogs = Short(&p);
    menuindialog = menupause = false;
    P_SetObjective(mission_log);
}

//
// P_DialogFind
//
// [STRIFE] New function
// haleyjd 09/03/10: Looks for a dialog definition matching the given
// Script ID # for an mobj.
//
static speech_t P_DialogFind(mobjtype_t type, int jumptoconv)
{
    int i;

    // check the map-specific dialogs first
    for (i = 0; i < numleveldialogs; i++)
    {
        const speech_t s = GetSpeech(i);

        if (type == s.who)
        {
            if (jumptoconv <= 1)
                return s;
            --jumptoconv;
        }
    }

    // check SCRIPT00 dialogs next
    for (; i < numdialogs; i++)
    {
        const speech_t s = GetSpeech(i);

        if (type == s.who)
            return s;
    }

    // the default dialog is script 0 in the SCRIPT00 lump.
    return GetSpeech(numleveldialogs);
}

mobjtype_t P_DialogDrops(mobjtype_t who, int state)
{
    return P_DialogFind(who, state).dropitem;
}

// The text of a log, or NULL if the demo has no such one
static const char *FindLog(int log)
{
    const int lump = W_GetNumForName("LOGS");
    const byte *p = (const byte *) W_CacheLumpNum(lump, PU_STATIC);
    const byte *const end = p + W_LumpLength(lump);

    while (p < end)
    {
        const int num = Short(&p);
        const char *const text = String(&p);

        if (num == log)
            return text;
    }
    return NULL;
}

//
// P_SetObjective
//
// The mission becomes a log of the pack's, or what it is at first: 0.
// MD/Strife: kept by number, as each level's pack has them somewhere else.
//
void P_SetObjective(int log)
{
    const char *const text = log ? FindLog(log) : NULL;

    mission_log = log;
    mission_objective = text ? text : "Find help";
}

void GiveObjective(int log)
{
    if (FindLog(log))
        P_SetObjective(log);
}

// haleyjd - voice and objective in one
void GiveVoiceObjective(int log)
{
    P_StartVoice(log);
    GiveObjective(log);
}

//
// P_StartVoice
//
// The voices are the sounds after the others, in the order of VOICES.
//
void P_StartVoice(int voice)
{
    const int lump = W_CheckNumForName("VOICES");
    const uint16_t *const voices = (const uint16_t *) W_CacheLumpNum(lump, PU_STATIC);
    const int count = W_LumpLength(lump) / 2;

    for (int i = 0; i < count; i++)
        if (voices[i] == voice)
        {
            S_StartVoice(NUMSFX + i);
            return;
        }
    S_StartVoice(0);
}

//
// P_PlayerHasItem
//
// [STRIFE] New function
// haleyjd 09/02/10: Checks for inventory items, quest flags, etc. for dialogs.
// Returns the amount possessed, or 0 if none.
//
int P_PlayerHasItem(player_t *player, mobjtype_t type)
{
    int i;

    if(type > 0)
    {
        // check keys
        if(type >= MT_KEY_BASE && type < MT_INV_SHADOWARMOR)
            return (player->cards[type - MT_KEY_BASE]);

        // check sigil pieces
        if(type >= MT_SIGIL_A && type <= MT_SIGIL_E)
            return (type - MT_SIGIL_A <= player->sigiltype);

        // check quest tokens
        if(type >= MT_TOKEN_QUEST1 && type <= MT_TOKEN_QUEST31)
            return (player->questflags & (1 << (type - MT_TOKEN_QUEST1)));

        // check inventory
        for(i = 0; i < 32; i++)
        {
            if(type == player->inventory[i].type)
                return player->inventory[i].amount;
        }
    }
    return 0;
}

//
// P_DialogGetStates
//
// [STRIFE] New function
// haleyjd 09/03/10: Find the set of special dialog states (greetings, yes, no)
// for a particular thing type.
//
static const dialogstateset_t *P_DialogGetStates(mobjtype_t type)
{
    // look for a match by type
    for (size_t i = 0; i < arrlen(dialogstatesets); i++)
        if (type == dialogstatesets[i].type)
            return &dialogstatesets[i];

    // return the default 0 record if no match.
    return &dialogstatesets[0];
}

//
// P_DialogGetMsg
//
// [STRIFE] New function
// haleyjd 09/03/10: Redirects dialog messages when the script indicates that
// the actor should use a random message stored in the executable instead.
//
static const char *P_DialogGetMsg(const char *message)
{
    // if the message starts with "RANDOM"...
    if (!strncasecmp(message, "RANDOM", 6))
    {
        // look for a match in rndMessages for the string starting
        // 7 chars after "RANDOM_"
        for (size_t i = 0; i < arrlen(rndMessages); i++)
            if (!strncasecmp(message + 7, rndMessages[i].type_name, 4))
                return rndMessages[i].messages[M_Random() % MAXRNDMESSAGES];
    }

    // otherwise, just return the message passed in.
    return message;
}

//
// P_GiveInventoryItem
//
// [STRIFE] New function
// haleyjd 09/03/10: Give an inventory item to the player, if possible.
// villsa 09/09/10: Fleshed out routine
//
boolean P_GiveInventoryItem(player_t *player, int sprnum, mobjtype_t type)
{
    int curinv = 0;
    int i;
    boolean ok = false;
    mobjtype_t item = 0;
    inventory_t* invtail;

    while(1)
    {
        // inventory is full
        if(curinv > player->numinventory)
            return true;

        item = player->inventory[curinv].type;
        if(type < item)
        {
            if(curinv != MAXINVENTORYSLOTS)
            {
                // villsa - sort inventory item if needed
                if(player->numinventory >= (curinv + 1))
                {
                    invtail = &player->inventory[player->numinventory - 1];
                    for(i = player->numinventory; i >= (curinv + 1); --i)
                    {
                        invtail[1].sprite   = invtail[0].sprite;
                        invtail[1].type     = invtail[0].type;
                        invtail[1].amount   = invtail[0].amount;

                        invtail--;
                    }
                }

                // villsa - add inventory item
                player->inventory[curinv].amount = 1;
                player->inventory[curinv].sprite = sprnum;
                player->inventory[curinv].type = type;

                // sort cursor if needed
                if(player->numinventory)
                {
                    if(curinv <= player->inventorycursor)
                        player->inventorycursor++;
                }

                player->numinventory++;

                return true;
            }

            return false;
        }

        if(type == item)
            break;

        curinv++;
    }

    // check amount of inventory item by using the mass from mobjinfo
    if(player->inventory[curinv].amount < mobjinfo[item].mass)
    {
        player->inventory[curinv].amount++;
        ok = true;
    }
    else
        ok = false;

    return ok;
}

//
// P_GiveItemToPlayer
//
// [STRIFE] New function
// haleyjd 09/03/10: Sorts out how to give something to the player.
// Not strictly just for inventory items.
// villsa 09/09/10: Fleshed out function
//
boolean P_GiveItemToPlayer(player_t *player, int sprnum, mobjtype_t type)
{
    int i = 0;
    int sound = sfx_itemup; // haleyjd 09/21/10: different sounds for items

    // set quest if mf_givequest flag is set
    if(mobjinfo[type].flags & MF_GIVEQUEST)
        player->questflags |= 1 << (mobjinfo[type].speed - 1);

    // check for keys
    if(type >= MT_KEY_BASE && type <= MT_NEWKEY5)
    {
        P_GiveCard(player, type - MT_KEY_BASE);
        return true;
    }

    // check for quest tokens
    if(type >= MT_TOKEN_QUEST1 && type <= MT_TOKEN_QUEST31)
    {
        if(const char *const name = P_ThingName(type))
            player->message = name;
        player->questflags |= 1 << (type - MT_TOKEN_QUEST1);

        if(player == &players[consoleplayer])
            S_StartSound(NULL, sound);
        return true;
    }

    // haleyjd 09/22/10: Refactored to give sprites higher priority than
    // mobjtypes and to implement missing logic.
    switch(sprnum)
    {
    case SPR_HELT: // This is given only by the "DONNYTRUMP" cheat (aka Midas)
        P_GiveInventoryItem(player, SPR_HELT, MT_TOKEN_TOUGHNESS);
        P_GiveInventoryItem(player, SPR_GUNT, MT_TOKEN_ACCURACY);

        // [STRIFE] Bizarre...
        for(i = 0; i < 5 * player->accuracy + 300; i++)
            P_GiveInventoryItem(player, SPR_COIN, MT_MONY_1);
        break;

    case SPR_ARM1: // Armor 1
        if(!P_GiveArmor(player, -2))
            P_GiveInventoryItem(player, sprnum, type);
        break;

    case SPR_ARM2: // Armor 2
        if(!P_GiveArmor(player, -1))
            P_GiveInventoryItem(player, sprnum, type);
        break;

    case SPR_COIN: // 1 Gold
        P_GiveInventoryItem(player, SPR_COIN, MT_MONY_1);
        break;

    case SPR_CRED: // 10 Gold
        for(i = 0; i < 10; i++)
            P_GiveInventoryItem(player, SPR_COIN, MT_MONY_1);
        break;

    case SPR_SACK: // 25 gold
        for(i = 0; i < 25; i++)
            P_GiveInventoryItem(player, SPR_COIN, MT_MONY_1);
        break;

    case SPR_CHST: // 50 gold
        for(i = 0; i < 50; i++)
            P_GiveInventoryItem(player, SPR_COIN, MT_MONY_1);
        break; // haleyjd 20141215: missing break, caused Rowan to not take ring from you.

    case SPR_BBOX: // Box of Bullets
        if(!P_GiveAmmo(player, am_bullets, 5))
            return false;
        break;

    case SPR_BLIT: // Bullet Clip
        if(!P_GiveAmmo(player, am_bullets, 1))
            return false;
        break;

    case SPR_PMAP: // Map powerup
        if(!P_GivePower(player, pw_allmap))
            return false;
        sound = sfx_yeah; // bluh-doop!
        break;

    case SPR_COMM: // Communicator
        if(!P_GivePower(player, pw_communicator))
            return false;
        sound = sfx_yeah; // bluh-doop!
        break;

    case SPR_MSSL: // Mini-missile
        if(!P_GiveAmmo(player, am_missiles, 1))
            return false;
        break;

    case SPR_ROKT: // Crate of missiles
        if(!P_GiveAmmo(player, am_missiles, 5))
            return false;
        break;

    case SPR_BRY1: // Battery cell
        if(!P_GiveAmmo(player, am_cell, 1))
            return false;
        break;

    case SPR_CPAC: // Cell pack
        if(!P_GiveAmmo(player, am_cell, 5))
            return false;
        break;

    case SPR_PQRL: // Poison bolts
        if(!P_GiveAmmo(player, am_poisonbolts, 5))
            return false;
        break;

    case SPR_XQRL: // Electric bolts
        if(!P_GiveAmmo(player, am_elecbolts, 5))
            return false;
        break;

    case SPR_GRN1: // HE Grenades
        if(!P_GiveAmmo(player, am_hegrenades, 1))
            return false;
        break;

    case SPR_GRN2: // WP Grenades
        if(!P_GiveAmmo(player, am_wpgrenades, 1))
            return false;
        break;

    case SPR_BKPK: // Backpack (aka Ammo Satchel)
        if(!player->backpack)
        {
            for(i = 0; i < NUMAMMO; i++)
                player->maxammo[i] *= 2;

            player->backpack = true;
        }
        for(i = 0; i < NUMAMMO; i++)
            P_GiveAmmo(player, i, 1);
        break;

    case SPR_RIFL: // Assault Rifle
        if(player->weaponowned[wp_rifle])
            return false;

        if(!P_GiveWeapon(player, wp_rifle, false))
            return false;

        sound = sfx_wpnup; // SHK-CHK!
        break;

    case SPR_FLAM: // Flamethrower
        if(player->weaponowned[wp_flame])
            return false;

        if(!P_GiveWeapon(player, wp_flame, false))
            return false;

        sound = sfx_wpnup; // SHK-CHK!
        break;

    case SPR_MMSL: // Mini-missile Launcher
        if(player->weaponowned[wp_missile])
            return false;

        if(!P_GiveWeapon(player, wp_missile, false))
            return false;

        sound = sfx_wpnup; // SHK-CHK!
        break;

    case SPR_TRPD: // Mauler
        if(player->weaponowned[wp_mauler])
            return false;

        if(!P_GiveWeapon(player, wp_mauler, false))
            return false;

        sound = sfx_wpnup; // SHK-CHK!
        break;

    case SPR_CBOW: // Here's a crossbow. Just aim straight, and *SPLAT!*
        if(player->weaponowned[wp_elecbow])
            return false;

        if(!P_GiveWeapon(player, wp_elecbow, false))
            return false;

        sound = sfx_wpnup; // SHK-CHK!
        break;

    case SPR_TOKN: // Miscellaneous items - These are determined by thingtype.
        switch(type)
        {
        case MT_KEY_HAND: // Severed hand
            P_GiveCard(player, key_SeveredHand);
            break;

        case MT_MONY_300: // 300 Gold (this is the only way to get it, in fact)
            for(i = 0; i < 300; i++)
                P_GiveInventoryItem(player, SPR_COIN, MT_MONY_1);
            break;

        case MT_TOKEN_AMMO: // Ammo token - you get this from the Weapons Trainer
            if(player->ammo[am_bullets] >= 50)
                return false;

            player->ammo[am_bullets] = 50;
            break;

        case MT_TOKEN_HEALTH: // Health token - from the Front's doctor
            if(!P_GiveBody(player, healthamounts[gameskill]))
                return false;
            break;

        case MT_TOKEN_ALARM: // Alarm token - particularly from the Oracle.
            P_NoiseAlert(player->mo, player->mo);
            A_AlertSpectreC(dialogtalker); // BUG: assumes in a dialog o_O
            break;

        case MT_TOKEN_DOOR1: // Door special 1
            EV_DoDoor(NULL, vld_open, 222);
            break;

        case MT_TOKEN_PRISON_PASS: // Door special 1 - Prison pass
            EV_DoDoor(NULL, vld_open, 223);
            if(gamemap == 2) // If on Tarnhill, give Prison pass object
                P_GiveInventoryItem(player, sprnum, type);
            break;

        case MT_TOKEN_SHOPCLOSE: // Door special 3 - "Shop close" - unused?
            EV_DoDoor(NULL, vld_close, 222);
            break;

        case MT_TOKEN_DOOR3: // Door special 4 (or 3? :P )
            EV_DoDoor(NULL, vld_close, 224);
            break;

        case MT_TOKEN_STAMINA: // Stamina upgrade
            if(player->stamina >= 100)
                return false;

            player->stamina += 10;
            P_GiveBody(player, 200); // full healing
            break;

        case MT_TOKEN_NEW_ACCURACY: // Accuracy upgrade
            if(player->accuracy >= 100)
                return false;

            player->accuracy += 10;
            break;

        case MT_SLIDESHOW: // Slideshow (start a finale)
            gameaction = ga_victory;
            if(gamemap == 10)
                P_GiveItemToPlayer(player, SPR_TOKN, MT_TOKEN_QUEST17);
            break;

        default: // The default is to just give it as an inventory item.
            P_GiveInventoryItem(player, sprnum, type);
            break;
        }
        break;

    default: // The ultimate default: Give it as an inventory item.
        if(!P_GiveInventoryItem(player, sprnum, type))
            return false;
        break;
    }

    // Play sound.
    if(player == &players[consoleplayer])
        S_StartSound(NULL, sound);

    return true;
}

//
// P_TakeDialogItem
//
// [STRIFE] New function
// haleyjd 09/03/10: Removes needed items from the player's inventory.
//
static void P_TakeDialogItem(player_t *player, int type, int amount)
{
    int i;

    if(amount <= 0)
        return;

    for(i = 0; i < player->numinventory; i++)
    {
        // find a matching item
        if(type != player->inventory[i].type)
            continue;

        // if there is none left...
        if((player->inventory[i].amount -= amount) < 1)
        {
            // ...shift everything above it down
            int j;

            // BUG: They should have stopped at j < numinventory. This
            // seems to implicitly assume that numinventory is always at
            // least one less than the max # of slots, otherwise it
            // pulls in data from the following player_t fields:
            // st_update, numinventory, inventorycursor, accuracy, stamina
            for(j = i + 1; j <= player->numinventory; j++)
            {
                inventory_t *item1 = &(player->inventory[j - 1]);
                inventory_t *item2 = &(player->inventory[j]);

                *item1 = *item2;
            }

            // blank the topmost slot
            // BUG: This will overwrite the aforementioned fields if
            // numinventory is equal to the number of slots!
            // STRIFE-TODO: Overflow emulation?
            player->inventory[player->numinventory].type = NUMMOBJTYPES;
            player->inventory[player->numinventory].sprite = -1;
            player->numinventory--;

            // update cursor position
            if(player->inventorycursor >= player->numinventory)
            {
                if(player->inventorycursor)
                    player->inventorycursor--;
            }
        } // end if

        return; // done!

    } // end for
}

//=============================================================================
//
// The conversation on the screen
//
//=============================================================================

#define LINEHEIGHT 19

static int itemOn;              // the last choice is always the dismissal
static int choicemade;          // by a key, for the next tic: and one
static const char *dialogname;  // Name of current speaking character.
static const char *dialogtext;  // Current dialog text.
static const char *dialogbye;   // what the last choice says
static boolean pictureup;       // the picture is on the screen, to be left there

//
// P_DialogDoChoice
//
// [STRIFE] New function
// haleyjd 09/05/10: Handles making a choice in a dialog.
//
static void P_DialogDoChoice(int num)
{
    player_t *const player = &players[0];
    int nextdialog = 0;

    S_StartVoice(0);
    if (num < currentdialog.numchoices)
    {
        const choice_t choice = GetChoice(num);
        boolean candochoice = true;
        const char *message;

        for (int i = 0; i < MDLG_MAXITEMS; i++)
            if (P_PlayerHasItem(player, choice.needitems[i]) < choice.needamounts[i])
                candochoice = false;    // nope, missing something

        if (candochoice)
        {
            message = choice.textok;
            if (dialogtalkerstates->yes)
                P_SetMobjState(dialogtalker, dialogtalkerstates->yes);

            if (choice.giveitem < 0
                || P_GiveItemToPlayer(player,
                                      states[mobjinfo[choice.giveitem].spawnstate].sprite(),
                                      choice.giveitem))
            {
                // if successful, take needed items
                for (int i = 0; i < MDLG_MAXITEMS; i++)
                    P_TakeDialogItem(player, choice.needitems[i], choice.needamounts[i]);
            }
            else
                message = "You seem to have enough!";

            // store next dialog into the talking actor
            nextdialog = choice.next;
            if (nextdialog)
                dialogtalker->miscdata = (byte) abs(nextdialog);
        }
        else
        {
            // not successful
            message = choice.textno;
            if (dialogtalkerstates->no)
                P_SetMobjState(dialogtalker, dialogtalkerstates->no);
        }
        GiveObjective(choice.objective);
        // MD/Strife: the demo has a full stop where there is nothing to say
        if (strcmp(message, "."))
        {
            M_StringCopy(dialogmessage, message, sizeof(dialogmessage));
            player->message = dialogmessage;
        }
    }
    else if (dialogtalkerstates->no)
        P_SetMobjState(dialogtalker, dialogtalkerstates->no);

    dialogtalker->angle = dialogtalkerangle;
    menuindialog = menupause = false;

    if (nextdialog < 0 && gameaction != ga_victory)     // Macil hack
        P_DialogStart(player);
}

//
// P_DialogStart
//
// villsa [STRIFE] New function
//
void P_DialogStart(player_t *player)
{
    static const char byes[][16] = { "See you later!", "Thanks, Bye!", "BYE!" };

    if (MenuActive || menuindialog)
        return;

    // are we facing towards our NPC?
    P_AimLineAttack(player->mo, player->mo->angle, 128 * FRACUNIT);
    if (!linetarget)
    {
        P_AimLineAttack(player->mo, player->mo->angle + ANG90 / 16, 128 * FRACUNIT);
        if (!linetarget)
            P_AimLineAttack(player->mo, player->mo->angle - ANG90 / 16, 128 * FRACUNIT);
    }
    if (!linetarget)
        return;

    // already in combat, can't talk to it
    if (linetarget->flags & MF_NODIALOG)
        return;

    // set pointer to the character talking
    dialogtalker = linetarget;

    // play a sound
    S_StartSound(NULL, sfx_radio);

    dialogtalker->target = player->mo;          // target the player
    dialogtalker->reactiontime = 2;             // set reactiontime
    dialogtalkerangle = dialogtalker->angle;    // remember original angle

    // face talker towards player
    A_FaceTarget(dialogtalker);

    // face towards NPC's direction
    player->mo->angle = R_PointToAngle2(player->mo->x, player->mo->y,
                                        dialogtalker->x, dialogtalker->y);

    // haleyjd 09/08/10: get any stored dialog state from this object
    // MD/Strife: none of the demo's asks for something to go on to another
    currentdialog = P_DialogFind(dialogtalker->type, dialogtalker->miscdata);
    dialogtext = P_DialogGetMsg(currentdialog.text);

    // get states
    dialogtalkerstates = P_DialogGetStates(dialogtalker->type);

    // have talker greet the player
    if (dialogtalkerstates->greet)
        P_SetMobjState(dialogtalker, dialogtalkerstates->greet);

    // get talker's name
    dialogname = currentdialog.name[0] ? currentdialog.name : P_ThingName(dialogtalker->type);
    if (!dialogname)
        dialogname = "Person";  // default name - like Joe in Doom 3 :P

    dialogbye = byes[M_Random() % 3];
    itemOn = choicemade = 0;
    menupause = pictureup = false;
    menuindialog = true;
    menupausetime = gametic + 17;

    // get voice
    S_StartVoice(currentdialog.voice);
}

//
// P_DialogTicker
//
// What the drawer did besides drawing, and the choice that was made.
//
void P_DialogTicker(void)
{
    player_t *const player = &players[0];

    if (!menuindialog)
        return;
    if (choicemade)
    {
        P_DialogDoChoice(choicemade - 1);
        return;
    }

    // Run down bonuscount faster than usual so that flashes from being given
    // items are less obvious.
    player->bonuscount = player->bonuscount > 3 ? player->bonuscount - 3 : 0;

    // Dismiss the dialog if the player is out of alignment, or the thing he was
    // talking to is now engaged in battle.
    const angle_t angle = R_PointToAngle2(player->mo->x, player->mo->y,
                                          dialogtalker->x, dialogtalker->y) - player->mo->angle;
    if ((angle > ANG45 && angle < ANG270 + ANG45) || (dialogtalker->flags & MF_NODIALOG))
    {
        P_DialogDoChoice(currentdialog.numchoices);
        return;
    }
    dialogtalker->reactiontime = 2;

    // time to pause the game?
    if (menupausetime + 3 < gametic)
        menupause = true;
}

//
// P_DialogResponder
//
// The part of M_Responder for a menu such as this one
//
boolean P_DialogResponder(int key)
{
    const int numitems = currentdialog.numchoices + 1;

    if (key == key_menu_down || key == key_menu_up)
    {
        itemOn = (itemOn + (key == key_menu_down ? 1 : numitems - 1)) % numitems;
        S_StartSound(NULL, sfx_pstop);
    }
    else if (key == key_menu_forward)
    {
        choicemade = itemOn + 1;
    }
    else if (key == key_menu_activate || key == key_menu_back)
    {
        choicemade = numitems;
        S_StartSound(NULL, sfx_mtalht);
    }
    else if (key >= '1' && key < '1' + numitems)
    {
        itemOn = key - '1';
        S_StartSound(NULL, sfx_pstop);
    }
    return true;
}

#define PICTUREX      11
#define PICTUREY      11
#define PICTUREWIDTH  298
#define PICTUREHEIGHT 178

// The cursor, which is all that moves over it, and what it is on top of: a
// line of 0 is none
#define CURSORX       14
#define CURSORWIDTH   16
#define CURSORHEIGHT  24
static byte undercursor[CURSORHEIGHT][CURSORWIDTH];
static int cursory;

boolean P_DialogPictureUp(void)
{
    return menuindialog && pictureup;
}

//
// P_DialogPicture
//
// The picture of who talks goes over the view and most of the bar, and is a
// file of its own on the SD card: too much to read for every frame.
//
boolean P_DialogPicture(void)
{
    char path[64];
    FIL file;
    UINT got = 0;

    if (!menuindialog || !currentdialog.picture)
        return false;
    V_FlushPatches();
    M_snprintf(path, sizeof(path), "%s/%s.PIC", I_HX_Folder(), portraits[currentdialog.picture - 1]);
    if (f_open(&file, path, FA_READ) == FR_OK)
    {
        for (int y = PICTUREY; y < PICTUREY + PICTUREHEIGHT; y++)
            f_read(&file, I_VideoBuffer + y * SCREENWIDTH + PICTUREX, PICTUREWIDTH, &got);
        f_close(&file);
    }
    pictureup = got == PICTUREWIDTH;
    if (!pictureup)
        currentdialog.picture = 0;
    cursory = 0;
    return pictureup;
}

// Puts back what the cursor was on top of, or keeps what it is going to be
static void UnderCursor(boolean restore)
{
    for (int y = 0; y < CURSORHEIGHT && cursory + y < SCREENHEIGHT; y++)
    {
        byte *const screen = I_VideoBuffer + (cursory + y) * SCREENWIDTH + CURSORX;

        if (restore)
            memcpy(screen, undercursor[y], CURSORWIDTH);
        else
            memcpy(undercursor[y], screen, CURSORWIDTH);
    }
}

//
// P_DialogDrawer
//
void P_DialogDrawer(void)
{
    const int numchoices = currentdialog.numchoices;
    char choicetext[64];

    // if there's a valid background pic, delay drawing the rest of the menu
    // for a while; otherwise, it will appear immediately
    if (!menuindialog || (currentdialog.picture && menupausetime > gametic))
        return;
    if (pictureup && cursory)
        UnderCursor(true);

    // draw character name
    M_WriteText(12, 18, dialogname);
    int y = 28;

    // show text (optional for dialogs with voices)
    if (dialogshowtext || !currentdialog.voice)
        y = M_WriteText(20, 28, dialogtext);

    const int height = 20 * (numchoices + 1);
    int finaly = 175 - height;  // preferred height
    if (y > finaly)
        finaly = 199 - height;  // height it will bump down to if necessary.

    // draw divider
    M_WriteText(42, finaly - 6, "______________________________");

    // draw the menu items
    for (int i = 0; i <= numchoices; i++)
    {
        M_snprintf(choicetext, sizeof(choicetext), "%d) %s", i + 1, dialogbye);
        if (i < numchoices)
        {
            const choice_t choice = GetChoice(i);

            // alternate text for items that need money
            if (choice.needamounts[0] > 0)
                M_snprintf(choicetext, sizeof(choicetext), "%d) %s for %d", i + 1,
                           choice.text, choice.needamounts[0]);
            else
                M_snprintf(choicetext, sizeof(choicetext), "%d) %s", i + 1, choice.text);
        }
        M_WriteText(42, finaly + 9 + LINEHEIGHT * i, choicetext);
    }
    if (pictureup)
    {
        V_FlushPatches();
        cursory = finaly + 1 + LINEHEIGHT * itemOn;
        UnderCursor(false);
    }
    MN_DrawCursor(42, finaly + 6 + LINEHEIGHT * itemOn);
}
