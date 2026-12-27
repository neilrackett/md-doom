/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_infosrc.h
 * Description: What the tables in info.cpp are written with. It includes
 *              this after HX_ACTIONS, and hx_infopack.h after the tables.
 */

enum
{
    AF_NULL,
#define X(name) AF_##name,
    HX_ACTIONS(X)
#undef X
    NUMACTIONS
};
static_assert(NUMACTIONS <= 256, "");

const action_t hx_actions[NUMACTIONS] = {
    NULL,
#define X(name) name,
    HX_ACTIONS(X)
#undef X
};

struct statesrc_t
{
    int sprite, frame, tics, action, nextstate, misc1, misc2;
};

struct mobjsrc_t
{
    int doomednum, spawnstate, spawnhealth, seestate, seesound, reactiontime;
    int attacksound, painstate, painchance, painsound, meleestate;
    int missilestate, crashstate, deathstate, xdeathstate, deathsound, speed;
    int radius, height, mass, damage, activesound;
    uint32_t flags, flags2;
};
