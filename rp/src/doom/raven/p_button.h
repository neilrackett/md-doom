/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: p_button.h
 * Description: What p_button.cpp has, for the games' p_spec.h.
 */
#ifndef RAVEN_P_BUTTON_H
#define RAVEN_P_BUTTON_H

typedef struct
{
    line_t *line;
    uint8_t where;              // CST_*
    uint8_t btexture;
    uint8_t btimer;
} button_t;

#define MAXBUTTONS 16           // 4 players, 4 buttons each at once, max.
#define BUTTONTIME 35           // 1 second

extern const byte *TerrainTypes;        // by flat
extern const hxswitch_t *switchlist;
extern int numswitches;
extern button_t buttonlist[MAXBUTTONS];

// at map load
void P_InitSurfaces(void);

// every tic
void P_UpdateSpecials(void);

// when needed
void P_StartButton(line_t * line, int w, int texture, int time);
void P_ChangeSwitchTexture(line_t * line, int useAgain);

#endif
