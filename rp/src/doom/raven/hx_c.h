/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_c.h
 * Description: What the shared C files (v_video.c and md/) know of Hexen
 *              or Heretic, which is C++: they include this instead of Doom's headers.
 */
#ifndef HX_C_H
#define HX_C_H

#include "d_event.h"
#include "doomtype.h"
#include "m_fixed.h"
#include "v_patch.h"
#include "w_wad.h"
#include "whddata.h"

/* The renderer's (r_main.cpp) */
extern int viewheight, screenblocks;
extern const uint16_t *whd_vpatch_numbers;

#ifdef __cplusplus
extern "C" {
#endif

/* hx_main.cpp: the game's state as the platform needs it */
void HX_Main(void);                    /* never returns */
void HX_ShowMessage(const char *text); /* at the top of the view */
boolean HX_BarShown(void);             /* the status bar is on the screen */
boolean HX_MenuUp(void);
boolean HX_AsksYesNo(void);
/* What a palette was made from the first with: a colour, and how much of it
 * in 65536ths. False if it is one that Doom has. */
boolean HX_PaletteTint(int pal, int *mul, int rgb[3]); /* Hexen */
void HX_ShadeChain(void); /* Heretic: the ends of its health chain */
extern boolean md_booster_quit; /* the menu's Booster item was chosen */

#define resolve_vpatch_handle(handle) \
  ((const patch_t *)W_CacheLumpNum(whd_vpatch_numbers[handle], PU_STATIC))
/* In place of how often V_DrawPatchN repeats a picture: turn its greys to
 * the colour of the menu's letters, or leave out a quarter or a half of its
 * pixels. Anything less is how many of its rows, a mana vial's, are empty. */
#define HX_PATCH_MENU 61
#define HX_PATCH_FAINT 62
#define HX_PATCH_FAINTER 63
/* The packs leave out pictures that their level has no use for. */
#define vpatch_present(handle) (whd_vpatch_numbers[handle] != 0)

/* i_mdsound.c: a sound, by its number in SNDDIR, streamed from the SD card.
 * False if there is none. The volume is 0..127. */
boolean I_HX_StartSound(int channel, int sound, int vol, int pitch);
void I_HX_SetSoundVolume(int channel, int vol);
void I_HX_StopSound(int channel);
boolean I_HX_SoundIsPlaying(int channel);

/* i_input.c: a gamepad's rumble */
void I_MD_WeaponRumble(int weapon);

/* md_main.c */
void I_HX_LoadLevelPack(const char *name);
void I_HX_LoadTitlePack(void);
const char *I_HX_Folder(void); /* where on the SD card the packs are */

#ifdef __cplusplus
}
#endif

#endif
