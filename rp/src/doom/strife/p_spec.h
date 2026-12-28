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
// DESCRIPTION:  none
//      Implements special effects:
//      Texture animation, height or lighting changes
//       according to adjacent sectors, respective
//       utility functions, etc.
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.


#ifndef __P_SPEC__
#define __P_SPEC__


//      Define values for map objects
#define MO_TELEPORTMAN          14


// at game start
void    P_InitPicAnims (void);

// villsa [STRIFE]
enum
{
    // MD/Strife: as TERRAIN, which is the pack's, has them, by flat
    FLOOR_SOLID = 0,
    FLOOR_WATER = 1,
    FLOOR_SLIME = 2
};
typedef int terraintype_e;

extern const byte *TerrainTypes;

// MD/Strife: worked out from the time instead: how far a line's wall has
// gone.
void P_ScrolledBy(const line_t *line, fixed_t *x, fixed_t *y);

void P_InitTerrainTypes(void);                  // villsa [STRIFE]
terraintype_e P_GetTerrainType(mobj_t* mobj);   // villsa [STRIFE]

// at map load
void    P_SpawnSpecials (void);

// every tic
void    P_UpdateSpecials (void);

// when needed
boolean
P_UseSpecialLine
( mobj_t*       thing,
  line_t*       line,
  int           side );

void
P_ShootSpecialLine
( mobj_t*       thing,
  line_t*       line );

void
P_CrossSpecialLine
( int           linenum,
  int           side,
  mobj_t*       thing );

void    P_PlayerInSpecialSector (player_t* player);

int
twoSided
( int           sector,
  int           line );

sector_t*
getSector
( int           currentSector,
  int           line,
  int           side );

side_t*
getSide
( int           currentSector,
  int           line,
  int           side );

fixed_t P_FindLowestFloorSurrounding(sector_t* sec);
fixed_t P_FindHighestFloorSurrounding(sector_t* sec);

fixed_t
P_FindNextHighestFloor
( sector_t*     sec,
  int           currentheight );

fixed_t P_FindLowestCeilingSurrounding(sector_t* sec);
fixed_t P_FindHighestCeilingSurrounding(sector_t* sec);

int
P_FindSectorFromLineTag
( line_t*       line,
  int           start );

int P_FindSectorFromTag(int tag, int start);    // MD/Strife

int
P_FindMinSurroundingLight
( sector_t*     sector,
  int           max );

sector_t*
getNextSector
( line_t*       line,
  sector_t*     sec );


//
// SPECIAL
//
int     EV_DoDonut(line_t* line);
boolean EV_ClearForceFields(line_t* line);  // villsa [STRIFE]


//
// P_LIGHTS
//
typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;
    int         count;
    int         maxlight;
    int         minlight;

} fireflicker_t;


typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;
    int         count;
    int         maxlight;
    int         minlight;
    int         maxtime;
    int         mintime;

} lightflash_t;


typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;
    int         count;
    int         minlight;
    int         maxlight;
    int         darktime;
    int         brighttime;

} strobe_t;


typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;
    int         minlight;
    int         maxlight;
    int         direction;

} glow_t;


#define GLOWSPEED                       8
#define STROBEBRIGHT            5
#define FASTDARK                        15
#define SLOWDARK                        35

void    T_FireFlicker(thinker_t* thinker);
void    P_SpawnFireFlicker (sector_t* sector);
void    T_LightFlash(thinker_t* thinker);
void    P_SpawnLightFlash (sector_t* sector);
void    T_StrobeFlash(thinker_t* thinker);

void
P_SpawnStrobeFlash
( sector_t*     sector,
  int           fastOrSlow,
  int           inSync );

void    EV_StartLightStrobing(line_t* line);
void    EV_TurnTagLightsOff(line_t* line);

void
EV_LightTurnOn
( line_t*       line,
  int           bright );

void    T_Glow(thinker_t* thinker);
void    P_SpawnGlowingLight(sector_t* sector);


//
// P_SWITCH
//
typedef struct
{
    line_t*     line;
    uint8_t     where;          // MD/Strife: CST_*
    uint8_t     btexture;
    uint8_t     btimer;

} button_t;


 // 4 players, 4 buttons each at once, max.
#define MAXBUTTONS              16

 // 1 second, in ticks.
#define BUTTONTIME      35

// MD/Strife: SWITCHES, hx_map.h
extern const hxswitch_t *switchlist;
extern int numswitches;

extern button_t buttonlist[MAXBUTTONS];
void P_StartButton(line_t* line, int w, int texture, int time);

void
P_ChangeSwitchTexture
( line_t*       line,
  int           useAgain );

void P_InitSwitchList(void);


//
// P_PLATS
//
enum
{
    up,
    down,
    waiting,
    in_stasis

};
typedef int plat_e;


enum
{
    perpetualRaise,
    downWaitUpStay,
    slowDWUS,           // villsa [STRIFE]
    raiseAndChange,
    raiseToNearestAndChange,
    blazeDWUS,
    upWaitDownStay      // villsa [STRIFE]

};
typedef int plattype_e;


typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;
    fixed_t     speed;
    fixed_t     low;
    fixed_t     high;
    int         wait;
    int         count;
    plat_e      status;
    plat_e      oldstatus;
    boolean     crush;
    int         tag;
    plattype_e  type;

} plat_t;


#define PLATWAIT                3
#define PLATSPEED               FRACUNIT
#define MAXPLATS                30


extern plat_t*  activeplats[MAXPLATS];

void    T_PlatRaise(thinker_t* thinker);

int
EV_DoPlat
( line_t*       line,
  plattype_e    type,
  int           amount );

void    P_AddActivePlat(plat_t* plat);
void    P_RemoveActivePlat(plat_t* plat);
void    EV_StopPlat(line_t* line);
void    P_ActivateInStasis(int tag);


//
// P_DOORS
//
enum
{
    vld_normal,
    vld_close30ThenOpen,
    vld_close,
    vld_open,
    vld_raiseIn5Mins,
    vld_blazeRaise,
    vld_blazeOpen,
    vld_blazeClose,
    vld_shopClose,          // villsa [STRIFE]
    vld_splitRaiseNearest,  // villsa [STRIFE]
    vld_splitOpen           // villsa [STRIFE]

};
typedef int vldoor_e;


typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;       // MD/Strife: sv_save.cpp has it first in all
    vldoor_e    type;
    fixed_t     topheight;
    fixed_t     speed;

    // 1 = up, 0 = waiting at top, -1 = down
    int         direction;

    // tics to wait at the top
    int         topwait;
    // (keep in case a door going down is reset)
    // when it reaches 0, start going down
    int         topcountdown;

    // villsa [STRIFE] new field - sound to play when opening
    int         opensound;

    // villsa [STRIFE] new field - sound to play when closing
    int         closesound;

} vldoor_t;


#define VDOORSPEED              FRACUNIT*2
#define VDOORWAIT               150

void
EV_VerticalDoor
( line_t*       line,
  mobj_t*       thing );

int
EV_DoDoor
( line_t*       line,
  vldoor_e      type,
  int           tag = 0 );      // MD/Strife: if line is NULL

int
EV_DoLockedDoor
( line_t*       line,
  vldoor_e      type,
  mobj_t*       thing );

void    T_VerticalDoor(thinker_t* thinker);
void    P_SpawnDoorCloseIn30 (sector_t* sec);

void
P_SpawnDoorRaiseIn5Mins
( sector_t*     sec,
  int           secnum );


//
// P_CEILNG
//
enum
{
    lowerToFloor,
    raiseToHighest,
    lowerAndCrush,
    crushAndRaise,
    fastCrushAndRaise,
    silentCrushAndRaise

};
typedef int ceiling_e;


typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;       // MD/Strife: sv_save.cpp has it first in all
    ceiling_e   type;
    fixed_t     bottomheight;
    fixed_t     topheight;
    fixed_t     speed;
    boolean     crush;

    // 1 = up, 0 = waiting, -1 = down
    int         direction;

    // ID
    int         tag;
    int         olddirection;

} ceiling_t;


#define CEILSPEED               FRACUNIT
#define CEILWAIT                150
#define MAXCEILINGS             30

extern ceiling_t*       activeceilings[MAXCEILINGS];

int
EV_DoCeiling
( line_t*       line,
  ceiling_e     type );

void    T_MoveCeiling(thinker_t* thinker);
void    P_AddActiveCeiling(ceiling_t* c);
void    P_RemoveActiveCeiling(ceiling_t* c);
int     EV_CeilingCrushStop(line_t* line);
void    P_ActivateInStasisCeiling(line_t* line);


//
// P_FLOOR
//
enum
{
    // lower floor to highest surrounding floor
    lowerFloor,

    // lower floor to lowest surrounding floor
    lowerFloorToLowest,

    // lower floor to highest surrounding floor VERY FAST
    turboLower,

    // raise floor to lowest surrounding CEILING
    raiseFloor,

    // raise floor to next highest surrounding floor
    raiseFloorToNearest,

    // raise floor to shortest height texture around it
    raiseToTexture,

    // lower floor to lowest surrounding floor
    //  and change floorpic
    lowerAndChange,

    raiseFloor64,          // [STRIFE] changed from 24 to 64
    raiseFloor24AndChange,
    raiseFloorCrush,

     // raise to next highest floor, turbo-speed
    raiseFloorTurbo,
    donutRaise,
    raiseFloor512,

    // [STRIFE] New floor type - used for the coolant reactor pit
    raiseFloor512AndChange

};
typedef int floor_e;


enum
{
    build8,     // slowly build by 8
    turbo16,    // quickly build by 16
    buildDown16 // haleyjd 09/24/10: [STRIFE] new stair type
};
typedef int stair_e;


typedef struct
{
    thinker_t   thinker;
    sector_t*   sector;       // MD/Strife: sv_save.cpp has it first in all
    floor_e     type;
    boolean     crush;
    int         direction;
    int         newspecial;
    short       texture;
    fixed_t     floordestheight;
    fixed_t     speed;

} floormove_t;


#define FLOORSPEED              FRACUNIT

enum
{
    ok,
    crushed,
    pastdest

};
typedef int result_e;

result_e
T_MovePlane
( sector_t*     sector,
  fixed_t       speed,
  fixed_t       dest,
  boolean       crush,
  int           floorOrCeiling,
  int           direction );

int
EV_BuildStairs
( line_t*       line,
  stair_e       type );

int
EV_DoFloor
( line_t*       line,
  floor_e       floortype,
  int           tag = 0 );      // MD/Strife: if line is NULL

void T_MoveFloor(thinker_t* thinker);

//
// P_TELEPT
//

// [STRIFE] Teleportation flags - teleflags
// Not to be conflated with telefrags, though they be tangentially related ;)
enum
{
    TF_NOSRCSND = 0x01,
    TF_NODSTSND = 0x02,
    TF_NODSTFOG = 0x10,
    TF_NOSRCFOG = 0x20,

    TF_NORMAL      = 0,
    TF_DSTSILENCE  = (TF_NODSTSND|TF_NODSTFOG),    // 0x12 (18) (Not used)
    TF_SRCSILENCE  = (TF_NOSRCSND|TF_NOSRCFOG),    // 0x21 (33)
    TF_FULLSILENCE = (TF_SRCSILENCE|TF_DSTSILENCE) // 0x33 (51)

};
typedef int teleflags_e;

int
EV_Teleport
( line_t*       line,
  int           side,
  mobj_t*       thing,
  teleflags_e   flags);

#endif
