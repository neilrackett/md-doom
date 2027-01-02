/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: md_logo.h
 * Description: The nr_ logo, typed in while the game starts.
 */

#ifndef MD_LOGO_H
#define MD_LOGO_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Show it, in the start-up palette of md_main.c. */
void MD_LogoStart(void);

/* From the start to the finish. */
bool MD_LogoUp(void);

/* Move it on if it is time to. Whatever takes long while it is up calls
 * this now and then, and can use the frame in between: each step draws all
 * of it. Core 1 must be idle. */
void MD_LogoTick(void);

/* Wait until it has been up for its three seconds, or a key or a button has
 * been pressed since it started, then clear it away. */
void MD_LogoFinish(void);

#ifdef __cplusplus
}
#endif

#endif /* MD_LOGO_H */
