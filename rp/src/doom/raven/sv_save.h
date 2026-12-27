/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: sv_save.h
 * Description: Saved games, and the maps of a hub that have been left, as
 *              files on the SD card. In place of sv_save.c.
 */
#ifndef SV_SAVE_H
#define SV_SAVE_H

#define SV_SLOTS 6

/* A saved game's name; false if there is none in that slot. */
boolean SV_SlotText(int slot, char *text, int size);

#endif
