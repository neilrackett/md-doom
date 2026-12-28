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
//  Internally used data structures for virtually everything,
//   lots of other stuff.
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

#ifndef __DOOMDEF__
#define __DOOMDEF__

#include "hx_types.h"
#include "hx_map.h"
#include "hx_tables.h"

// if rangecheck is undefined, most parameter validation debugging code
// will not be compiled
// MD/Strife: only in builds with asserts
#ifndef NDEBUG
#define RANGECHECK
#endif

#include "doomdata.h"
#include "d_englsh.h"
#include "info.h"

//
// Global parameters/defines.
//

#undef MAXPLAYERS
#define MAXPLAYERS 1            // MD/Strife: there is no network play

// The levels of the demo, and where a new game starts.
#define FIRSTMAP 32
#define LASTMAP 34
#define STARTMAP 33
#define MAXMAPS 40

#define BT_ATTACK       1
#define BT_USE          2
#define BT_CHANGE       4       // if true, the next 3 bits hold weapon num
#define BT_WEAPONMASK   (8+16+32)
#define BT_WEAPONSHIFT  3

#define BT_SPECIAL      128     // game events, not really buttons
#define BTS_SAVEMASK    (4+8+16)
#define BTS_SAVESHIFT   2
#define BT_SPECIALMASK  3
#define BTS_PAUSE       1       // pause the game
#define BTS_SAVEGAME    2       // save the game at each console

// villsa [STRIFE] Strife specific buttons
#define BT2_LOOKUP      1
#define BT2_LOOKDOWN    2
#define BT2_CENTERVIEW  4
#define BT2_INVUSE      8
#define BT2_INVDROP     16
#define BT2_JUMP        32
#define BT2_HEALTH      128

enum
{
    GS_LEVEL,
    GS_FINALE,
    GS_DEMOSCREEN
};
typedef int gamestate_t;

enum
{
    ga_nothing,
    ga_newgame,
    ga_loadgame,
    ga_savegame,
    ga_completed,
    ga_victory
};
typedef int gameaction_t;

//
// Key cards.
//
// villsa [STRIFE]
enum
{
    key_BaseKey,        // 0
    key_GovsKey,        // 1
    key_Passcard,       // 2
    key_IDCard,         // 3
    key_PrisonKey,      // 4
    key_SeveredHand,    // 5
    key_Power1Key,      // 6
    key_Power2Key,      // 7
    key_Power3Key,      // 8
    key_GoldKey,        // 9
    key_IDBadge,        // 10
    key_SilverKey,      // 11
    key_OracleKey,      // 12
    key_MilitaryID,     // 13
    key_OrderKey,       // 14
    key_WarehouseKey,   // 15
    key_BrassKey,       // 16
    key_RedCrystalKey,  // 17
    key_BlueCrystalKey, // 18
    key_ChapelKey,      // 19
    key_CatacombKey,    // 20
    key_SecurityKey,    // 21
    key_CoreKey,        // 22
    key_MaulerKey,      // 23
    key_FactoryKey,     // 24
    key_MineKey,        // 25
    key_NewKey5,        // 26

    NUMCARDS            // 27
};
typedef int card_t;


// The defined weapons,
//  including a marker indicating
//  user has not changed weapon.
// villsa [STRIFE]
enum
{
    wp_fist,
    wp_elecbow,
    wp_rifle,
    wp_missile,
    wp_hegrenade,
    wp_flame,
    wp_mauler,
    wp_sigil,
    wp_poisonbow,
    wp_wpgrenade,
    wp_torpedo,

    NUMWEAPONS,

    // No pending weapon change.
    wp_nochange
};
typedef int weapontype_t;


// Ammunition types defined.
enum
{
    am_bullets,
    am_elecbolts,
    am_poisonbolts,
    am_cell,
    am_missiles,
    am_hegrenades,
    am_wpgrenades,

    NUMAMMO,

    am_noammo   // unlimited ammo
};
typedef int ammotype_t;


// Power up artifacts.
// villsa [STRIFE]
enum
{
    pw_strength,
    pw_invisibility,
    pw_ironfeet,
    pw_allmap,
    pw_communicator,
    pw_targeter,
    NUMPOWERS
};
typedef int powertype_t;

// villsa [STRIFE]
// quest numbers
enum
{               // Hex          Watcom Name               player_t offset
    tk_quest1,  // 0x00000001   questflags & 1            0x4D
    tk_quest2,  // 0x00000002   questflags & 2
    tk_quest3,  // 0x00000004   questflags & 4
    tk_quest4,  // 0x00000008   questflags & 8
    tk_quest5,  // 0x00000010   questflags & 10h
    tk_quest6,  // 0x00000020   questflags & 20h
    tk_quest7,  // 0x00000040   questflags & 40h
    tk_quest8,  // 0x00000080   questflags & 80h
    tk_quest9,  // 0x00000100   BYTE1(questflags) & 1     0x4E
    tk_quest10, // 0x00000200   BYTE1(questflags) & 2
    tk_quest11, // 0x00000400   BYTE1(questflags) & 4
    tk_quest12, // 0x00000800   BYTE1(questflags) & 8
    tk_quest13, // 0x00001000   BYTE1(questflags) & 10h
    tk_quest14, // 0x00002000   BYTE1(questflags) & 20h
    tk_quest15, // 0x00004000   BYTE1(questflags) & 40h
    tk_quest16, // 0x00008000   BYTE1(questflags) & 80h
    tk_quest17, // 0x00010000   BYTE2(questflags) & 1     0x4F
    tk_quest18, // 0x00020000   BYTE2(questflags) & 2
    tk_quest19, // 0x00040000   BYTE2(questflags) & 4
    tk_quest20, // 0x00080000   BYTE2(questflags) & 8
    tk_quest21, // 0x00100000   BYTE2(questflags) & 10h
    tk_quest22, // 0x00200000   BYTE2(questflags) & 20h
    tk_quest23, // 0x00400000   BYTE2(questflags) & 40h
    tk_quest24, // 0x00800000   BYTE2(questflags) & 80h
    tk_quest25, // 0x01000000   BYTE3(questflags) & 1     0x50
    tk_quest26, // 0x02000000   BYTE3(questflags) & 2
    tk_quest27, // 0x04000000   BYTE3(questflags) & 4
    tk_quest28, // 0x08000000   BYTE3(questflags) & 8
    tk_quest29, // 0x10000000   BYTE3(questflags) & 10h
    tk_quest30, // 0x20000000   BYTE3(questflags) & 20h
    tk_quest31, // 0x40000000   BYTE3(questflags) & 40h
    tk_quest32, // most likely unused
    tk_numquests
};
typedef int questtype_t;

// haleyjd 09/12/10: [STRIFE]
// flag values for each quest.
enum
{ //  Name       Flag from bitnum      Purpose, if known
    QF_QUEST1  = (1 << tk_quest1),  // Obtained Beldin's ring
    QF_QUEST2  = (1 << tk_quest2),  // Stole the Chalice
    QF_QUEST3  = (1 << tk_quest3),  // Permission to visit Irale (visited Macil)
    QF_QUEST4  = (1 << tk_quest4),  // Accepted Gov. Mourel's "messy" chore
    QF_QUEST5  = (1 << tk_quest5),  // Accepted Gov. Mourel's "bloody" chore
    QF_QUEST6  = (1 << tk_quest6),  // Destroyed the Power Coupling
    QF_QUEST7  = (1 << tk_quest7),  // Killed Blue Acolytes ("Scanning Team")
    QF_QUEST8  = (1 << tk_quest8),  // Unused; formerly, picked up Broken Coupling
    QF_QUEST9  = (1 << tk_quest9),  // Obtained Derwin's ear
    QF_QUEST10 = (1 << tk_quest10), // Obtained Prison Pass
    QF_QUEST11 = (1 << tk_quest11), // Obtained Prison Key
    QF_QUEST12 = (1 << tk_quest12), // Obtained Judge Wolenick's hand
    QF_QUEST13 = (1 << tk_quest13), // Freed the Prisoners
    QF_QUEST14 = (1 << tk_quest14), // Destroyed the Power Crystal
    QF_QUEST15 = (1 << tk_quest15), // Obtained Guard Uniform
    QF_QUEST16 = (1 << tk_quest16), // Destroyed the Gate Mechanism
    QF_QUEST17 = (1 << tk_quest17), // Heard Macil's story about the Sigil (MAP10)
    QF_QUEST18 = (1 << tk_quest18), // Obtained Oracle Pass
    QF_QUEST19 = (1 << tk_quest19),
    QF_QUEST20 = (1 << tk_quest20),
    QF_QUEST21 = (1 << tk_quest21), // Killed Bishop
    QF_QUEST22 = (1 << tk_quest22), // Killed Oracle with QUEST21 set
    QF_QUEST23 = (1 << tk_quest23), // Killed Oracle (always given)
    QF_QUEST24 = (1 << tk_quest24), // Killed Macil
    QF_QUEST25 = (1 << tk_quest25), // Destroyed the Converter
    QF_QUEST26 = (1 << tk_quest26), // Killed Loremaster
    QF_QUEST27 = (1 << tk_quest27), // Destroyed the Computer (checked for good ending)
    QF_QUEST28 = (1 << tk_quest28), // Obtained Catacomb Key (checked by line type 228)
    QF_QUEST29 = (1 << tk_quest29), // Destroyed the Mines Transmitter
    QF_QUEST30 = (1 << tk_quest30),
    QF_QUEST31 = (1 << tk_quest31),
    QF_QUEST32 = (1U << tk_quest32), // Unused; BUG: Broken Coupling accidentally sets it.

    QF_ALLQUESTS  = (QF_QUEST31 + (QF_QUEST31 - 1)) // does not include bit 32!
};

//
// Power up durations,
//  how many seconds till expiration,
//  assuming TICRATE is 35 ticks/second.
//
enum
{
    INVISTICS   = (55*TICRATE), // villsa [STRIFE] changed from 60 to 55
    IRONTICS    = (80*TICRATE), // villsa [STRIFE] changed from 60 to 80
    PMUPTICS    = (80*TICRATE), // villsa [STRIFE]
    TARGTICS    = (160*TICRATE),// villsa [STRIFE]
};
typedef int powerduration_t;

//
// MAP OBJECTS
//

#include "hx_mobj.h"

//
// Misc. mobj flags
//
enum
{
    // Call P_SpecialThing when touched.
    MF_SPECIAL          = 1,

    // Blocks.
    MF_SOLID            = 2,

    // Can be hit.
    MF_SHOOTABLE        = 4,

    // Don't use the sector links (invisible but touchable).
    MF_NOSECTOR         = 8,

    // Don't use the blocklinks (inert but displayable)
    MF_NOBLOCKMAP       = 16,

    // villsa [STRIFE] Stand around until alerted
    MF_STAND            = 32,

    // Will try to attack right back.
    MF_JUSTHIT          = 64,

    // Will take at least one step before attacking.
    MF_JUSTATTACKED     = 128,

    // On level spawning (initial position),
    //  hang from ceiling instead of stand on floor.
    MF_SPAWNCEILING     = 256,

    // Don't apply gravity (every tic),
    //  that is, object will float, keeping current height
    //  or changing it actively.
    MF_NOGRAVITY        = 512,

    // Movement flags.
    // This allows jumps from high places.
    MF_DROPOFF          = 0x400,

    // villsa [STRIFE] For players, count as quest item
    MF_GIVEQUEST        = 0x800,

    // Player cheat. ???
    MF_NOCLIP           = 0x1000,

    // villsa [STRIFE] are feet clipped into water/slude floor?
    MF_FEETCLIPPED      = 0x2000,

    // Allow moves to any height, no gravity.
    // For active floaters, e.g. cacodemons, pain elementals.
    MF_FLOAT            = 0x4000,

    // villsa [STRIFE] can NPC talk?
    MF_NODIALOG         = 0x8000,

    // Don't hit same species, explode on block.
    // Player missiles as well as fireballs of various kinds.
    MF_MISSILE          = 0x10000,

    // Dropped by a demon, not level spawned.
    // E.g. ammo clips dropped by dying former humans.
    MF_DROPPED          = 0x20000,

    // Use fuzzy draw (shadow demons or spectres),
    //  temporary player invisibility powerup.
    MF_SHADOW           = 0x40000,

    // Flag: don't bleed when shot (use puff),
    //  barrels and shootable furniture shall not bleed.
    MF_NOBLOOD          = 0x80000,

    // Don't stop moving halfway off a step,
    //  that is, have dead bodies slide down all the way.
    MF_CORPSE           = 0x100000,

    // Floating to a height for a move, ???
    //  don't auto float to target's height.
    MF_INFLOAT          = 0x200000,

    // On kill, count this enemy object
    //  towards intermission kill total.
    // Happy gathering.
    MF_COUNTKILL        = 0x400000,

    // Not to be activated by sound, deaf monster.
    MF_AMBUSH           = 0x800000,

    // villsa [STRIFE] flag used for bouncing projectiles
    MF_BOUNCE           = 0x1000000,

    // Don't spawn this object
    //  in death match mode (e.g. key cards).
    MF_NOTDMATCH        = 0x2000000,

    // villsa [STRIFE] friendly towards player with matching flag
    MF_ALLY             = 0x4000000,

    // villsa [STRIFE] 75% or 25% transparency? -- NEEDS VERIFICATION
    MF_MVIS             = 0x8000000,

    // villsa [STRIFE] color translation
    MF_COLORSWAP1       = 0x10000000,

    // villsa [STRIFE] color translation
    MF_COLORSWAP2       = 0x20000000,

    // villsa [STRIFE] color translation
    MF_COLORSWAP3       = 0x40000000,

    // villsa [STRIFE] spectral entity, only damaged by spectral missiles
    MF_SPECTRAL         = 0x80000000,

    // Player sprites in multiplayer modes are modified
    //  using an internal color lookup table for re-indexing.
    // haleyjd 09/06/10: redid for Strife translations
    MF_TRANSLATION      = (MF_COLORSWAP1|MF_COLORSWAP2|MF_COLORSWAP3),

    // Turns 0x10000000 into 0x01 to get a translation index.
    // villsa [STRIFE] change from 26 to 28
    MF_TRANSSHIFT       = 28
};
typedef int mobjflag_t;

// MD/Strife: mobj->sprite and mobj->frame are those of its state.
template <bool FRAME>
struct statelook_t
{
    uint16_t v;                 // as state16_t has it
    operator int() const
    {
        return FRAME ? states[v - 1].frame() : states[v - 1].sprite();
    }
};

// Map Object definition.
//
// [STRIFE]: Amazingly, only one modification was made to mobj_t over DOOM
// 1.666, and that was the addition of the single-byte allegiance field for
// tracking with which player friendly monsters are allied.
//
struct mobj_s
{
    // List: thinker links.
    thinker_t thinker;

    // Info for drawing: position.
    fixed_t x, y, z;

    sptr<mobj_t> snext, sprev;  // links in sector (if needed)
    sptr<mobj_t> bnext, bprev;  // links in blocks (if needed)
    subsectorptr_t subsector;
    union
    {
        uint16_t type;          // mobjtype_t
        struct
        {
            uint16_t type_;
            operator const mobjinfo_t *() const { return &mobjinfo[type_]; }
            const mobjinfo_t *operator->() const { return &mobjinfo[type_]; }
        } info;                 // &mobjinfo[mobj->type]
    };
    union
    {
        state16_t state;
        statelook_t<false> sprite;      // used to find patch_t and flip value
        statelook_t<true> frame;        // might be ORed with FF_FULLBRIGHT
    };
    int16f_t tics;              // state tic counter

    // Movement direction, movement generation (zig-zagging).
    int8_t movedir;             // 0-7

    // For movement checking.
    units8_t radius;
    height16_t height;

    // The closest interval over all contacted Sectors.
    height16_t floorz, ceilingz;

    int16f_t health;

    // For nightmare respawn.
    // MD/Strife: which of the pack's things it was, and one; 0 is none.
    uint16_t spawnpoint;

    uint32_t flags;
    angle_t angle;              // orientation

    // Momentums, used to update position.
    fixed_t momx, momy, momz;

    // Thing being chased/attacked (or NULL),
    // also the originator for missiles.
    sptr<mobj_t> target;

    // Thing being chased/attacked for tracers.
    sptr<mobj_t> tracer;

    // Additional info record for player avatars only.
    // Only valid if type == MT_PLAYER
    sptr<player_t> player;

    int16f_t movecount;         // when 0, select a new dir

    // Reaction time: if non 0, don't attack yet.
    // Used by player to freeze a bit after teleporting.
    int16f_t reactiontime;

    // If >0, the target will be chased
    // no matter what (even if shot)
    small<int8_t> threshold;

    // [STRIFE] haleyjd 09/05/10:
    // * In multiplayer this stores allegiance, for friends and teleport beacons
    // * In single-player this tracks dialog state.
    byte miscdata;
};
#if PICO_ON_DEVICE
static_assert(sizeof(mobj_t) == 76, "");
#endif

//
// Frame flags:
// handles maximum brightness (torches, muzzle flare, light sources)
//
#define FF_FULLBRIGHT   0x8000  // flag in thing->frame
#define FF_FRAMEMASK    0x7fff


//
// Overlay psprites are scaled shapes
// drawn directly on the view screen,
// coordinates are given for a 320*200 view screen.
//
enum
{
    ps_weapon,
    ps_flash,
    ps_targcenter,  // villsa [STRIFE]
    ps_targleft,    // villsa [STRIFE]
    ps_targright,   // villsa [STRIFE]
    NUMPSPRITES
};
typedef int psprnum_t;

typedef struct pspdef_s
{
    const state_t *state;       // a NULL state means not active
    int tics;
    fixed_t sx;
    fixed_t sy;
} pspdef_t;

// Weapon info: sprite frames, ammunition use.
typedef struct
{
    ammotype_t ammo;
    int upstate;
    int downstate;
    int readystate;
    int atkstate;
    int flashstate;
    boolean availabledemo;      // villsa [STRIFE]
} weaponinfo_t;

extern const weaponinfo_t weaponinfo[NUMWEAPONS];

//
// PLAYERS
//

enum
{
    PST_LIVE,                   // Playing or camping.
    PST_DEAD,                   // Dead on the ground, view follows killer.
    PST_REBORN                  // Ready to restart/respawn???
};
typedef int playerstate_t;

//
// Player internal flags, for cheats and debug.
//
enum
{
    // No clipping, walk through barriers.
    CF_NOCLIP           = 1,
    // No damage, no health loss.
    CF_GODMODE          = 2,
    // Not really a cheat, just a debug aid.
    CF_NOMOMENTUM       = 4,
    // villsa [STRIFE] new cheat
    // set when on fire and disable inventory
    CF_ONFIRE           = 8,
    // villsa [STRIFE] new cheat
    // auto-use medkits
    CF_AUTOHEALTH       = 16
};
typedef int cheat_t;

// haleyjd 08/30/10: [STRIFE]
// Player Inventory Item Structure
typedef struct inventory_s
{
    int16f_t sprite;            // a sprite number
    int16f_t type;              // a thing type
    int16f_t amount;            // amount being carried
} inventory_t;

#define NUMINVENTORY 32

//
// Extended player object info: player_t
//
struct player_s
{
    mobj_t *mo;
    playerstate_t playerstate;
    ticcmd_t cmd;

    // Determine POV,
    //  including viewpoint bobbing during movement.
    // Focal origin above r.z
    fixed_t viewz;
    // Base height above floor for viewz.
    fixed_t viewheight;
    // Bob/squat speed.
    fixed_t deltaviewheight;
    // bounded/scaled total momentum.
    fixed_t bob;

    // This is only used between levels,
    // mo->health is used during levels.
    int health;
    int armorpoints;
    // Armor type is 0-2.
    int armortype;

    // Power ups. invinc and invis are tic counters.
    int powers[NUMPOWERS];

    // [STRIFE] Additions:
    int sigiltype;              // Type of Sigil carried
    int nukagecount;            // Nukage exposure counter
    int questflags;             // Quest bit flags
    int pitch;                  // Up/down look angle
    boolean centerview;         // True if view should be centered
    inventory_t inventory[NUMINVENTORY];        // Player inventory items
    int numinventory;           // Num. active inventory items
    int inventorycursor;        // Selected inventory item
    int accuracy;               // Accuracy stat
    int stamina;                // Stamina stat

    boolean cards[NUMCARDS];
    boolean backpack;

    // True if button down last tic.
    int attackdown;
    int usedown;
    int inventorydown;          // [STRIFE] Use inventory item

    weapontype_t readyweapon;

    // Is wp_nochange if not changing.
    weapontype_t pendingweapon;

    boolean weaponowned[NUMWEAPONS];
    int ammo[NUMAMMO];
    int maxammo[NUMAMMO];

    // Bit flags, for cheats and debug.
    // See cheat_t, above.
    int cheats;

    // Refired shots are less accurate.
    int refire;

    // Hint messages.
    const char *message;

    // For screen flashing (red or bright).
    int damagecount;
    int bonuscount;

    // Who did damage (NULL for floors/ceilings).
    mobj_t *attacker;

    // So gun flashes light up areas.
    int extralight;

    // Current PLAYPAL, ???
    //  can be set to REDCOLORMAP for pain, etc.
    int fixedcolormap;

    // Overlay view sprites (gun, etc).
    pspdef_t psprites[NUMPSPRITES];

    // [STRIFE] Inefficient means of tracking automap state on all maps
    boolean mapstate[MAXMAPS];
};

#define SBARHEIGHT 32           // status bar height at bottom of screen
#define MESSAGETICS (8*35)

extern int gametic;

//
// GLOBAL VARIABLES
//

extern gameaction_t gameaction;
extern boolean paused;
extern GameMode_t gamemode;

// MD/Strife: all of these are for the command line, demos or a network
// game, so none of them can be other than this.
#define deathmatch 0            // only if started as net death
#define netgame false           // only true if >1 player
#define consoleplayer 0         // player taking events and displaying
#define displayplayer consoleplayer
#define viewangleoffset 0       // ANG90 = left side, ANG270 = right
#define respawnmonsters (gameskill == sk_nightmare)
#define isdemoversion true      // the packs are the demo's

extern boolean usergame;        // ok to save / end game
extern boolean playeringame[MAXPLAYERS];
extern player_t players[MAXPLAYERS];
extern gamestate_t gamestate;
extern skill_t gameskill;
extern int gameepisode;         // MD/Strife: always 1; for raven/
extern int gamemap;
extern int leveltime;           // tics in game play for par
extern boolean stonecold;       // villsa [STRIFE] a cheat

// MD/Strife: where the player starts: the pack's things, NULL if there is
// none.
#define MAX_PLAYER_STARTS 1
extern const hxthing_t *playerstarts[MAX_PLAYER_STARTS];

// haleyjd 08/24/10: [STRIFE] rift spots
#define MAXRIFTSPOTS 16
extern const hxthing_t *riftSpots[MAXRIFTSPOTS];

extern int mouseSensitivity;
extern boolean advancedemo;

//
// G_GAME
//

#define NUMKEYS 256
extern boolean gamekeydown[NUMKEYS];

void G_DoLoadLevel(void);
void G_DeferedInitNew(skill_t skill);
void G_LoadGame(int slot);
void G_SaveGame(int slot, const char *description);

// haleyjd 20100824: [STRIFE]:
// * Changed G_ExitLevel to take a destination parameter.
void G_ExitLevel(int dest);
// * Added G_RiftExitLevel for travel along the rift spots.
void G_RiftExitLevel(int map, int spot, angle_t angle);
void G_StartFinale(void);

void G_BuildTiccmd(ticcmd_t *cmd, int maketic);
void G_Ticker(void);
boolean G_Responder(event_t *ev);
void G_PlayerReborn(int player);

// MD/Strife: what raven/g_tic.cpp, which has the three above, calls
void G_DoAction(gameaction_t action);
void G_DoReborn(void);
void G_ClearInput(void);
void G_LoadMap(int map);
void G_DoLoadGame(int slot);

//
// SV_SAVE
//

#define HXS_DESCRIPTION_LENGTH 24

boolean SV_SaveGame(int slot, const char *description);
void SV_LoadGame(int slot);
void SV_InitBaseSlot(void);
void SV_MapTeleport(int map, int position);
int SV_GetRebornSlot(void);     // MD/Strife: what dying goes back to

//
// PLAY
//

void P_Ticker(void);
void P_SetupLevel(int episode, int map, int playermask, skill_t skill);
const char *P_GetMapName(int map);
char *P_GetMapSongLump(int map);

//
// REFRESH
//

extern boolean setsizeneeded;

void R_RenderPlayerView(player_t *player);
void R_Init(void);
void R_SetViewSize(int blocks, int detail);

//
// F_FINALE
//

void F_Drawer(void);
void F_Ticker(void);
void F_StartFinale(void);

//
// ST_STUFF: the status bar, what pops up from it, and the cheats
//

void ST_Start(void);
// MD/Strife: the rest are named as raven/ has them
void SB_Ticker(void);
void SB_Drawer(void);
boolean SB_Responder(event_t *event);
void SB_PaletteFlash(boolean forceChange);
// MD/Strife: hu_stuff's messages, and the texts of m_menu and hu_lib. They
// return where the text ended.
int M_WriteText(int x, int y, const char *string);
void HUlib_drawYellowText(int x, int y, const char *text);
void P_SetMessage(player_t *player, const char *message, boolean ultmsg);
void P_ClearMessage(player_t *player);

//
// P_DIALOG: talking to people
//

extern const char *mission_objective;
extern int mission_log;         // MD/Strife: which it is, for the saves
extern boolean menuindialog;

void P_DialogLoad(void);
void P_DialogStart(player_t *player);
boolean P_DialogResponder(int key);
void P_DialogDrawer(void);
// MD/Strife: draws the picture of who talks if there is one and it is not on
// the screen yet, and whether it is there: then nothing goes under it.
boolean P_DialogPicture(void);
boolean P_DialogPictureUp(void);
// The thing that who drops, by what they say; or 0.
mobjtype_t P_DialogDrops(mobjtype_t who, int state);
int P_PlayerHasItem(player_t *player, mobjtype_t type);
boolean P_GiveItemToPlayer(player_t *player, int sprnum, mobjtype_t type);
boolean P_GiveInventoryItem(player_t *player, int sprnum, mobjtype_t type);
void P_SetObjective(int log);
// MD/Strife: by the number of the log, which is that of its voice
void GiveObjective(int log);
void GiveVoiceObjective(int log);
void P_StartVoice(int voice);   // "VOC<voice>"
void P_DialogTicker(void);
extern boolean menupause;       // the game waits for an answer
#define dialogshowtext messageson

//
// AM_MAP (raven/am_map.cpp)
//

boolean AM_Responder(event_t *ev);
void AM_Ticker(void);
void AM_Drawer(void);

//
// MENU (raven/mn_menu.cpp)
//

extern boolean MenuActive;
extern byte typeofask;          // the question on the screen, or 0
extern int messageson;

void MN_ActivateMenu(void);
void MN_DeactivateMenu(void);
boolean MN_Responder(event_t *event);
void MN_Ticker(void);
void MN_Drawer(void);
void MN_DrawCursor(int x, int y);
void MN_DrTextA(const char *text, int x, int y);
int MN_TextAWidth(const char *text);
void MN_DrTextB(const char *text, int x, int y);
int MN_TextBWidth(const char *text);
void MN_DrCenteredA(const char *text, int y);
void MN_DrCenteredB(const char *text, int y);

// MD/Strife: what a sound can come from that is not a mobj: a sector (its
// middle). S_ functions tell by the address.
#define SECTOR_ORG(sector) ((mobj_t *) (sector_t *) (sector))

#include "sounds.h"

#include "p_action.h"

#endif          // __DOOMDEF__
