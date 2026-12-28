/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_infopack.h
 * Description: Packs info.cpp's tables into hx_info.h's.
 */

// MD/Hexen: the packing. A value that does not fit is not a constant
// expression, so it stops the build: hence constexpr below.
static constexpr int fits(int v, int max)
{
    if (v < 0 || v > max)
        __builtin_trap();
    return v;
}

struct statemisc_t
{
    uint16_t state;
    int16_t misc[2];
};

static constexpr int countmisc()
{
    int n = 0;
    for (const statesrc_t &s : statesrc)
        n += s.misc1 || s.misc2;
    return n;
}

struct packed_states
{
    state_t s[NUMSTATES];       // "states", see hx_info.h
    statemisc_t m[countmisc()];
};

static constexpr packed_states packstates()
{
    packed_states p = {};
    int m = 0;
    for (int i = 0; i < NUMSTATES; i++)
    {
        const statesrc_t &s = statesrc[i];
        const bool misc = s.misc1 || s.misc2;
        const unsigned look = fits(s.sprite, 0x1ff)
            | fits(s.frame & 0x7fff, 0x1f) << 9
            | (s.frame & 0x8000 ? 0x4000 : 0) | (misc ? 0x8000 : 0);
        const unsigned tics = s.tics == -1 ? 4095 : s.tics == 21000 ? 4094
            : s.tics == 4200 ? 4093 : fits(s.tics, 4092);
        uint8_t *b = p.s[i].bits;
        b[0] = (uint8_t) look;
        b[1] = (uint8_t) (look >> 8);
        b[2] = (uint8_t) s.nextstate;
        b[3] = (uint8_t) (fits(s.nextstate, 4095) >> 8 | tics << 4);
        b[4] = (uint8_t) (tics >> 4);
        b[5] = (uint8_t) s.action;
        if (misc)
        {
            p.m[m].state = (uint16_t) i;
            p.m[m].misc[0] = (int16_t) s.misc1;
            p.m[m].misc[1] = (int16_t) s.misc2;
            m++;
        }
    }
    return p;
}

static constexpr int NUMMISC = countmisc();
constexpr packed_states hx_packedstates = packstates();

int state_t::misc(int n) const
{
    const int i = this - states;
    int lo = 0, hi = NUMMISC;
    while (lo + 1 < hi)
    {
        const int mid = (lo + hi) / 2;
        if (hx_packedstates.m[mid].state <= i)
            lo = mid;
        else
            hi = mid;
    }
    return hx_packedstates.m[lo].misc[n];
}

static constexpr packed_mobjinfo packmobjinfo()
{
    packed_mobjinfo p = {};
    for (int i = 0; i < NUMMOBJTYPES; i++)
    {
        const mobjsrc_t &s = mobjsrc[i];
        mobjinfo_t &m = p.m[i];
        m.flags = s.flags;
#if !STRIFE
        m.flags2 = s.flags2;
#endif
        m.doomednum = (int16_t) (fits(s.doomednum + 1, 32767) - 1);
        m.spawnhealth = (int16_t) fits(s.spawnhealth, 32767);
        m.spawnstate = (uint16_t) s.spawnstate;
        m.seestate = (uint16_t) s.seestate;
        m.painstate = (uint16_t) s.painstate;
        m.meleestate = (uint16_t) s.meleestate;
        m.missilestate = (uint16_t) s.missilestate;
        m.crashstate = (uint16_t) s.crashstate;
        m.deathstate = (uint16_t) s.deathstate;
        m.xdeathstate = (uint16_t) s.xdeathstate;
        m.speed.v = s.speed >= FRACUNIT
            ? (uint16_t) (0x8000 | fits(s.speed >> FRACBITS, 0x7fff))
            : (uint16_t) fits(s.speed, 0x7fff);
        m.mass.v = (uint16_t) (s.mass == INT_MAX ? 0xffff : fits(s.mass, 0xfffe));
        m.damage = (uint16_t) fits(s.damage, 0xffff);
        m.radius.v = (uint8_t) fits(s.radius >> FRACBITS, 255);
        m.height.v = (uint8_t) fits(s.height >> FRACBITS, 255);
        m.reactiontime = (uint8_t) fits(s.reactiontime, 255);
        m.painchance = (uint8_t) fits(s.painchance, 255);
        m.seesound = (uint8_t) fits(s.seesound, 255);
        m.attacksound = (uint8_t) fits(s.attacksound, 255);
        m.painsound = (uint8_t) fits(s.painsound, 255);
        m.deathsound = (uint8_t) fits(s.deathsound, 255);
        m.activesound = (uint8_t) fits(s.activesound, 255);
    }
    return p;
}

constexpr packed_mobjinfo hx_packedmobjinfo = packmobjinfo();
