/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: md_settings.h
 * Description: The settings box, the same in all the games: a menu like
 *              MD/Lynx's for what belongs to the machine rather than the
 *              game. It is part of the game's own menu, which counts as
 *              being up while the box is, so the game pauses and a
 *              gamepad's buttons are the menu's: m_menu.c (MD/DOOM) and
 *              raven/mn_menu.cpp (the others) open it, give it their keys
 *              and do what it returns.
 */

#ifndef MD_SETTINGS_H
#define MD_SETTINGS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Keypad *, which the games have no use for, opens and closes it. */
#define MD_KEY_SETTINGS '*'

/* Where the title menus' hint about that is. Under their last items, and
 * over what the title pages have at the bottom. */
#define MD_SETTINGS_HINT_Y 161

/* What a key did, for the menu to make its sound for or to do. */
enum md_settings_did {
  MD_SETTINGS_NOTHING,
  MD_SETTINGS_MOVED,   /* to another item */
  MD_SETTINGS_CHANGED, /* a setting */
  MD_SETTINGS_RESIZE,  /* the menu has the view's size to change */
  MD_SETTINGS_CHOSE,   /* a page was opened or closed */
  MD_SETTINGS_CLOSED,  /* back to the menu it was opened over */
  MD_SETTINGS_LEFT,    /* back to the game: the menu goes too */
  MD_SETTINGS_QUIT     /* closed, and the menu has to ask about quitting */
};

/* `over_menu` is whether the menu was up already. */
void MD_SettingsOpen(bool over_menu);
bool MD_SettingsUp(void);
enum md_settings_did MD_SettingsKey(int key);

/* Once per frame, over everything else that is in it: the box, or what
 * the frame rate is, if that is wanted. */
void MD_SettingsDraw(void);

/* Draw the hint's * in this frame, with its left edge at `x`: for Doom and
 * Strife, whose own looks like something else. */
void MD_SettingsStar(int x);

/* TIMINGS, for md_main.c to keep. */
extern bool md_show_timings;

/* md_main.c: a setting was changed, and, at the end of each frame, the
 * time to write them if so. */
void I_MD_SaveSettings(void);
void I_MD_FlushSettings(void);

/* i_input.c: the dither (a doom_video_dither_t), and the next or the last
 * one from the next frame on. */
int I_MD_GetDither(void);
void I_MD_StepDither(int dir);

#ifdef __cplusplus
}
#endif

#endif /* MD_SETTINGS_H */
