/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_info.h
 * Description: States and mobj types as the game sees them, packed. For
 *              info.h, after its lists of both.
 */
#ifndef HX_INFO_H
#define HX_INFO_H

// MD/Hexen: a state in 6 bytes, not 28, packed at compile time from the
// table in info.cpp.
typedef void (*action_t)(struct mobj_s *, struct player_s *, struct pspdef_s *);
extern const action_t hx_actions[];

struct state_t
{
    uint8_t bits[6];            // sprite 9, frame 5, bright 1, misc 1,
                                // next state 12, tics 12, action 8

    constexpr unsigned look() const { return bits[0] | bits[1] << 8; }
    constexpr int sprite() const { return look() & 0x1ff; }
    constexpr int frame() const
    {
        return ((look() >> 9) & 0x1f) | (look() & 0x4000 ? 0x8000 : 0);
    }
    constexpr int nextstate() const { return bits[2] | (bits[3] & 15) << 8; }
    constexpr int tics() const
    {
        const int t = bits[3] >> 4 | bits[4] << 4;
        return t < 4093 ? t : t == 4095 ? -1 : t == 4094 ? 21000 : 4200;
    }
    action_t action() const { return hx_actions[bits[5]]; }
    int misc1() const { return bits[1] & 0x80 ? misc(0) : 0; }
    int misc2() const { return bits[1] & 0x80 ? misc(1) : 0; }
    int misc(int n) const;
};

struct packed_states;
extern const packed_states hx_packedstates;
#define states ((const state_t *) &hx_packedstates)



// MD/Hexen: 44 bytes, not 96, packed as the states are.
struct speed16_t                // whole units or, with the top bit, FRACUNITs
{
    uint16_t v;
    constexpr operator fixed_t() const
    {
        return v & 0x8000 ? (v & 0x7fff) << FRACBITS : v;
    }
};
struct mass16_t
{
    uint16_t v;
    constexpr operator int() const { return v == 0xffff ? INT_MAX : v; }
};
typedef sfixed<FRACBITS, uint8_t> units8_t;

typedef struct
{
    uint32_t flags;
#if !STRIFE
    uint32_t flags2;
#endif
    int16_t doomednum;
    int16_t spawnhealth;
    uint16_t spawnstate, seestate, painstate, meleestate, missilestate;
    uint16_t crashstate, deathstate, xdeathstate;
    speed16_t speed;
    mass16_t mass;
    uint16_t damage;
    units8_t radius;
    units8_t height;
    uint8_t reactiontime;
    uint8_t painchance;
    uint8_t seesound, attacksound, painsound, deathsound, activesound;
} mobjinfo_t;

struct packed_mobjinfo
{
    mobjinfo_t m[NUMMOBJTYPES];
};
extern const packed_mobjinfo hx_packedmobjinfo;
#define mobjinfo (hx_packedmobjinfo.m)

#endif
