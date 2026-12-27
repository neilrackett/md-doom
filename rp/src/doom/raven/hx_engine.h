/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_engine.h
 * Description: The headers of the engine and the platform, which are C,
 *              for the game, which is C++. Any that a game file includes
 *              has to be here, as the guard against including it twice is
 *              what keeps its functions' names C's.
 */
#ifndef HX_ENGINE_H
#define HX_ENGINE_H

#include <assert.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern "C" {
#include "doomtype.h"
#include "d_event.h"
#include "d_mode.h"
#include "d_ticcmd.h"
#include "doomkeys.h"
#include "i_input.h"
#include "i_sound.h"
#include "i_swap.h"
#include "i_system.h"
#include "i_timer.h"
#include "i_video.h"
#include "m_bbox.h"
#include "m_controls.h"
#include "m_fixed.h"
#include "m_misc.h"
#include "tables.h"
#include "v_patch.h"
#include "v_video.h"
#include "w_wad.h"
#include "whddata.h"
#include "z_zone.h"
}

#endif
