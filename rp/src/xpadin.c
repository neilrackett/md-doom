/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: xpadin.c
 * Description: Reassembles the m68k's per-VBL Xpad controller report
 *              from the commemul ROM3 ring. See xpadin.h for the
 *              protocol and userfw.s for the producer.
 */

#include "xpadin.h"

#include "pico/stdlib.h"

/* The m68k reports every VBL (20 ms) while a pad is connected in slot 0.
 * Twelve frames of grace covers a dropped ring sample or a provider that
 * skips a refresh, while still noticing an unplugged pad within a
 * quarter of a second. */
#define XPADIN_STALE_US 250000u

/* Guide's bit in the report (XPAD_STICKS_BIT in userfw.s). */
#define XPADIN_STICKS 0x4000u

static int8_t s_axis_pending[XPADIN_AXES];
static uint8_t s_hi_pending;
static bool s_hi_seen;
static xpadin_pad_t s_pad;
static uint32_t s_last_us;
static bool s_have;

void xpadin_init(void) {
  s_hi_pending = 0;
  s_hi_seen = false;
  s_last_us = 0;
  s_have = false;
}

void __not_in_flash_func(xpadin_consume_rom3_sample)(uint16_t addr_lsb) {
  const uint16_t window = addr_lsb & XPADIN_WINDOW_MASK;

  const uint32_t axis = ((uint32_t)window - XPADIN_AXIS_LO16) >> 9;
  if (axis < XPADIN_AXES) {
    s_axis_pending[axis] = (int8_t)addr_lsb;
    return;
  }
  if (window == XPADIN_HI_LO16) {
    s_hi_pending = (uint8_t)addr_lsb;
    s_hi_seen = true;
    return;
  }
  if (window != XPADIN_LO_LO16) {
    return;
  }
  /* A low byte with no high byte ahead of it means the ring lost the
   * first half of the pair. Drop the frame rather than combine it with
   * a stale high byte -- holding the previous mask for one more frame
   * is a far smaller lie than a button that never was. */
  if (!s_hi_seen) {
    return;
  }
  const uint16_t buttons =
      (uint16_t)(((uint16_t)s_hi_pending << 8) | (addr_lsb & 0xFFu));
  s_pad.buttons = (uint16_t)(buttons & ~XPADIN_STICKS);
  s_pad.sticks = (buttons & XPADIN_STICKS) != 0u;
  s_pad.lx = s_axis_pending[0];
  s_pad.ly = s_axis_pending[1];
  s_pad.rx = s_axis_pending[2];
  s_hi_seen = false;
  s_last_us = time_us_32();
  s_have = true;
}

bool xpadin_get(xpadin_pad_t *pad) {
  if (s_have && time_us_32() - s_last_us > XPADIN_STALE_US) {
    s_have = false;
  }
  *pad = s_have ? s_pad : (xpadin_pad_t){0};
  return s_have;
}
