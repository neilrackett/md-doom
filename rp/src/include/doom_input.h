/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: doom_input.h
 * Description: Atari ST input -> Doom input. Translates IKBD scancodes
 *              into the key codes Doom's event queue expects (the values
 *              match doomkeys.h in the engine, so a translated key can be
 *              posted straight to D_PostEvent as ev_keydown/ev_keyup) and
 *              folds the port-1 joystick and an Xpad gamepad into one pad.
 *
 * The bindings are original PC Doom's: cursor keys move and turn, Ctrl
 * fires, Space uses, Alt strafes, Shift runs, 1-7 pick weapons, Esc is
 * the menu, Tab the automap, F1-F10 the function keys, - and = the
 * view size. Keys the ST does not have are stood in for by the ones it
 * has: Help is F11 (gamma), Undo is Pause. The keypad digits act as
 * the cursor cluster the way they do on a PC without Num Lock.
 */

#ifndef DOOM_INPUT_H_INCLUDED
#define DOOM_INPUT_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#include "ikbd.h"
#include "xpadin.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Doom key codes. These are doomkeys.h's values verbatim so the
 * translation table plugs into the engine unchanged. */
#define DOOM_KEY_RIGHTARROW 0xae
#define DOOM_KEY_LEFTARROW  0xac
#define DOOM_KEY_UPARROW    0xad
#define DOOM_KEY_DOWNARROW  0xaf
#define DOOM_KEY_ESCAPE     27
#define DOOM_KEY_ENTER      13
#define DOOM_KEY_TAB        9
#define DOOM_KEY_F1         (0x80 + 0x3b)
#define DOOM_KEY_F2         (0x80 + 0x3c)
#define DOOM_KEY_F3         (0x80 + 0x3d)
#define DOOM_KEY_F4         (0x80 + 0x3e)
#define DOOM_KEY_F5         (0x80 + 0x3f)
#define DOOM_KEY_F6         (0x80 + 0x40)
#define DOOM_KEY_F7         (0x80 + 0x41)
#define DOOM_KEY_F8         (0x80 + 0x42)
#define DOOM_KEY_F9         (0x80 + 0x43)
#define DOOM_KEY_F10        (0x80 + 0x44)
#define DOOM_KEY_F11        (0x80 + 0x57)
#define DOOM_KEY_F12        (0x80 + 0x58)
#define DOOM_KEY_BACKSPACE  0x7f
#define DOOM_KEY_PAUSE      0xff
#define DOOM_KEY_EQUALS     0x3d
#define DOOM_KEY_MINUS      0x2d
#define DOOM_KEY_RSHIFT     (0x80 + 0x36)
#define DOOM_KEY_RCTRL      (0x80 + 0x1d)
#define DOOM_KEY_RALT       (0x80 + 0x38)
#define DOOM_KEY_CAPSLOCK   (0x80 + 0x3a)
#define DOOM_KEY_HOME       (0x80 + 0x47)
#define DOOM_KEY_END        (0x80 + 0x4f)
#define DOOM_KEY_PGUP       (0x80 + 0x49)
#define DOOM_KEY_PGDN       (0x80 + 0x51)
#define DOOM_KEY_INS        (0x80 + 0x52)
#define DOOM_KEY_DEL        (0x80 + 0x53)
#define DOOM_KEYP_5         (0x80 + 0x4c)

/* Translate an IKBD scancode (0..127, bit 7 already stripped) to a Doom
 * key code. Returns 0 for keys Doom has no use for. */
int doom_input_translate(uint8_t scancode);

/* Human-readable name for a Doom key code, for diagnostics. Letters and
 * digits come back as themselves; special keys by name. Never NULL. */
const char *doom_input_key_name(int doom_key);

/* The joystick's fire, or the right mouse button (the ST cannot tell them
 * apart), in the pad's buttons: XPAD_MODE's bit, which no pad sends. */
#define DOOM_INPUT_FIRE 0x4000u

/* The Xpad gamepad and the port-1 ST joystick as one pad: the joystick
 * is the d-pad and DOOM_INPUT_FIRE, which is all there is without a
 * gamepad. Returns whether there is one. Call after ikbd_pump(). */
bool doom_input_poll_joystick(xpadin_pad_t *out);

#ifdef __cplusplus
}
#endif

#endif /* DOOM_INPUT_H_INCLUDED */
