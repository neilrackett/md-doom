/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: xpadin.h
 * Description: Receiver for the m68k's per-VBL Xpad controller report.
 *
 * Xpad (https://github.com/neilrackett/atarist-xpad) is an open standard
 * for describing a modern gamepad to Atari ST software: a provider
 * publishes a shared block and installs the 'XPAD' cookie pointing at
 * it, and consumers poll the block. The block lives in ST RAM, so the
 * consumer half runs on the m68k -- target/atarist/src/userfw.s locates
 * and validates it at boot, then reads pad 0 tear-free every VBL and
 * forwards it to the RP as five cart-bus reads: the left stick's X and Y
 * and the right stick's X in the $FB9600, $FB9800 and $FB9A00 windows,
 * then the button mask in $FB8800 (high byte) and $FB8A00 (low byte).
 *
 * This module reassembles them. All are latched, and committed only when
 * the buttons' low byte lands, so a commemul ring drain falling between
 * the reads cannot tear the report.
 *
 * Only bits 0..15 of the Xpad mask are carried, which covers every
 * button MD/DOOM uses (the d-pad, the four face buttons, both shoulders,
 * both triggers, Select, Start and the left stick click). Guide's bit says
 * whether the pad has sticks instead. Bit 16, the right stick click, is
 * dropped, and so are the right stick's Y and how far the triggers are
 * pulled.
 *
 * Xpad is an enhancement, never a requirement: with no provider present
 * -- or with nothing plugged into pad 0 -- the m68k reports nothing,
 * xpadin_get() returns false, and the app falls back to the IKBD
 * joystick, which is the standard's own fallback ladder.
 */

#ifndef XPADIN_H_INCLUDED
#define XPADIN_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Report windows, matching XPAD_{HI,LO,AXIS}_WINDOW_BASE in userfw.s. */
#define XPADIN_HI_LO16 0x8800u
#define XPADIN_LO_LO16 0x8A00u
#define XPADIN_AXIS_LO16 0x9600u /* XPADIN_AXES windows, 0x200 apart */
#define XPADIN_AXES 3u
#define XPADIN_WINDOW_MASK 0xFF00u

typedef struct {
  uint16_t buttons;  /* XPAD_* bits (xpad.h), without XPAD_MODE */
  int8_t lx, ly, rx; /* sticks, -127..127, right and down positive */
  bool sticks;       /* whether it has any */
} xpadin_pad_t;

/* Reset the cached state. Safe to call more than once. */
void xpadin_init(void);

/* commemul ring consumer. Passed each captured ROM3 sample (fb.c's
 * dispatch does this); filters for the Xpad windows and ignores
 * everything else. Runs in main-loop context. */
void xpadin_consume_rom3_sample(uint16_t addr_lsb);

/* Pad 0 as last reported. Returns false, with all of it zero, when no
 * report has arrived recently -- no provider, no pad in slot 0, or the
 * m68k stopped reporting. */
bool xpadin_get(xpadin_pad_t *pad);

#ifdef __cplusplus
}
#endif

#endif /* XPADIN_H_INCLUDED */
