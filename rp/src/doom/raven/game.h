/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: game.h
 * Description: The main header of whichever of Raven's two games, or of
 *              Strife, this is a build of. The files in this folder are the
 *              ones that MD/Hexen, MD/Heretic and MD/Strife share: the level
 *              packs' maps, the renderer, and the play code that Raven left
 *              the same. Their names start with hx_ because Hexen came first,
 *              as do the comments here that say MD/Hexen: they go for all.
 */
#ifndef RAVEN_GAME_H
#define RAVEN_GAME_H

#if STRIFE
#include "strife/doomdef.h"
#elif HERETIC
#include "heretic/doomdef.h"
#else
#include "hexen/h2def.h"
#endif

#endif
