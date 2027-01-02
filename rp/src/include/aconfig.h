/**
 * File: aconfig.h
 * Author: Diego Parrilla Santamaría
 * Date: February 2025, February 2026
 * Copyright: 2025-2026 - GOODDATA LABS SL
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Description: Header file for the app configuration manager
 */

#ifndef ACONFIG_H
#define ACONFIG_H

#include "constants.h"
#include "debug.h"
#include "settings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What the game being built is called, and its folder on the SD card; of
 * Raven's and Strife, also the first song. */
#if HEXEN
#define GAME_NAME "Hexen"
#define GAME_FOLDER "/hexen"
#define TITLE_SONG "HEXEN"
#elif HERETIC
#define GAME_NAME "Heretic"
#define GAME_FOLDER "/heretic"
#define TITLE_SONG "TITL"
#elif STRIFE
#define GAME_NAME "Strife"
#define GAME_FOLDER "/strife"
#define TITLE_SONG "STRIFE"
#else
#define GAME_NAME "DOOM"
#define GAME_FOLDER "/doom"
#endif

#define ACONFIG_PARAM_FOLDER "FOLDER"
#define ACONFIG_PARAM_MODE "MODE"
#define ACONFIG_PARAM_DITHER "DITHER"   /* doom_video_dither_t, saved on change */
#define ACONFIG_PARAM_SCRNSIZE "SCRNSIZE" /* view blocks, 10 or 11, saved on change */
#define ACONFIG_PARAM_TIMINGS "TIMINGS" /* the frame rate on screen */
#define ACONFIG_PARAM_TT_SPEAKER "TT_SPEAKER"
#define ACONFIG_PARAM_AUTO_START "AUTO_START"

#define ACONFIG_SUCCESS 0
#define ACONFIG_INIT_ERROR -1
#define ACONFIG_MISMATCHED_APP -2
#define ACONFIG_APPKEYLOOKUP_ERROR -3

#define LEFT_SHIFT_EIGHT_BITS 8

// Each lookup table entry is 38 bytes:
//   - 36 bytes for the UUID
//   - 2 bytes for the sector (page number)
#define ACONFIG_LOOKUP_ENTRY_SIZE 38

/* Settings saved under another version are replaced by aconfig.c's
 * defaults the first time the app runs (main.c's first-run path), so the
 * version goes up whenever saved settings would no longer mean the same
 * (2: the adaptive palette only, and the dither modes renumbered
 * without halftone). */
enum {
  ACONFIG_BUFFER_SIZE = 4096,
  ACONFIG_MAGIC_NUMBER = 0x1234,
  ACONFIG_VERSION_NUMBER = 0x0002
};

enum {
  UUID_SIZE = 36,
  UUID_POS_HYPHEN1 = 8,
  UUID_POS_HYPHEN2 = 13,
  UUID_POS_HYPHEN3 = 18,
  UUID_POS_HYPHEN4 = 23,
  UUID_POS_VERSION = 14,
  UUID_POS_VARIANT = 19
};

/**
 * @brief Initializes the application configuration settings.
 *
 * This function initializes the application configuration settings using the
 * provided default entries. If the settings are not initialized, it initializes
 * them with the default values. Searchs the flash address of the configuration
 * using the current_app_id as key in the config app lookup table
 *
 * @param current_app_id The UUID4 of the current application. Not NULL.
 * @return int Returns ACONFIG_SUCCESS on success, ACONFIG_INIT_ERROR if there
 * is an error initializing the settings, or ACONFIG_APPKEYLOOKUP_ERROR if the
 * current app ID is not found in the lookup table.
 */
int aconfig_init(const char *currentAppId);

/**
 * @brief Returns a pointer to the global settings context of the application.
 *
 * This function allows other parts of the application to retrieve a pointer
 * to the global settings context at any time.
 *
 * @return SettingsContext* Pointer to the global settings context of the
 * application
 */
SettingsContext *aconfig_getContext(void);

/**
 * @brief Returns whether a boolean setting of the application is on.
 *
 * @param key One of the ACONFIG_PARAM_ names.
 * @return bool True if it is "true", false if it is anything else or missing.
 */
bool aconfig_getBool(const char *key);

#ifdef __cplusplus
}
#endif

#endif  // ACONFIG_H
