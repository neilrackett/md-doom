/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_mobj.h
 * Description: What a mobj's fields are made of, for the game's main
 *              header.
 */
#ifndef HX_MOBJ_H
#define HX_MOBJ_H

struct thinker_s;


// think_t is a function pointer to a routine to handle an actor
typedef void (*think_t)(struct thinker_s *);

// MD/Hexen: kept as a number: which of hx_thinkers it is (p_tick.cpp).
extern const think_t hx_thinkers[];
#define THINK_REMOVED 0xff      // to be freed when next reached
int hx_thinker_num(think_t function);

struct think8_t
{
    uint8_t v;
    operator think_t() const { return v == THINK_REMOVED ? NULL : hx_thinkers[v]; }
    void operator=(think_t function) { v = (uint8_t) hx_thinker_num(function); }
};

// MD/Hexen: linked one way only. pool: see p_tick.cpp.
typedef struct thinker_s
{
    sptr<struct thinker_s> next;
    think8_t function;
    uint8_t pool;
} __attribute__((aligned(4))) thinker_t;

struct player_s;

typedef struct mobj_s mobj_t;
typedef struct player_s player_t;
struct sector_t;
struct subsector_t;
sector_t *hx_subsector_sector(const subsector_t *ss);

typedef union
{
    intptr_t i;
    sptr<mobj_t> m;
    sptr<player_t> p;
} specialval_t;

// MD/Hexen: what follows is a mobj's fields, in as few bytes as they need.

// mobj->state, by number. No state is not state 0 here, as it is there.
struct state16_t
{
    uint16_t v;                 // one more than the state's number
    operator const state_t *() const { return v ? &states[v - 1] : NULL; }
    const state_t *operator->() const { return &states[v - 1]; }
    void operator=(const state_t *s) { v = (uint16_t) (s ? s - states + 1 : 0); }
};

// mobj->frame: 5 bits and FF_FULLBRIGHT
struct frame8_t
{
    uint8_t v;
    operator int() const { return (v & 0x7f) | (v & 0x80) << 8; }
    frame8_t &operator|=(int f) { *this = *this | f; return *this; }
    void operator=(int f)
    {
        assert((f & 0x7fff) < 0x80);
        v = (uint8_t) ((f & 0x7f) | ((f >> 8) & 0x80));
    }
};

// mobj->subsector is only ever asked for its sector.
struct subsectorptr_t
{
    sptr<sector_t> sector;
    const subsectorptr_t *operator->() const { return this; }
    void operator=(const subsector_t *ss) { sector = hx_subsector_sector(ss); }
};

#endif
