/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: md_logo.c
 * Description: The nr_ logo, typed in while the game starts. See md_logo.h.
 *
 * The artwork and the timing are nr_logo.c's, which the author's other ST
 * games have: "_", "n_", "nr_", then the cursor blinks. That one is for a
 * program on the ST, where it changes colours alone; here each step is a
 * frame like any other, so every screen mode has it.
 */

#include "md_logo.h"

#include <stdint.h>
#include <string.h>

#include "doom_input.h"
#include "doom_video.h"
#include "fb.h"
#include "fb_chunked.h"
#include "ikbd.h"
#include "pico/time.h"

/* A digit is a square of that part. The cursor is first under where the n
 * goes, then under the r, so it shares a square with each. */
#define LOGO_W 17
#define LOGO_SQUARE 6
#define LOGO_Y 85
static const char s_logo[5][LOGO_W + 1] = {
    "11111.44444......",
    "1...1.4..........",
    "1...1.4..........",
    "1...1.4..........",
    "23332.56666.77777"};

/* The same with a digit a pixel. */
#define URL_W 59
#define URL_Y 195
static const char s_url[5][URL_W + 1] = {
    "8.8.888.888.8...88...8...88.8.8.888.888.888......88..8..8.8",
    "888.8....8..8...8.8.8.8.8...8.8.8....8...8......8...8.8.888",
    "888.88...8..8...88..888.8...88..88...8...8......8...8.8.888",
    "888.8....8..8...8.8.8.8.8...8.8.8....8...8......8...8.8.8.8",
    "8.8.888.888.888.8.8.8.8..88.8.8.888..8...8...8...88..8..8.8"};

/* What is lit, a bit a part. */
#define N (1u << 1 | 1u << 2)
#define CURSOR_1 (1u << 2 | 1u << 3)
#define R (1u << 4 | 1u << 5)
#define CURSOR_2 (1u << 5 | 1u << 6)
#define CURSOR_3 (1u << 7)
#define URL (1u << 8)

/* Each step, and how long it lasts in 200ths of a second. Those before LOOP
 * are three seconds; from LOOP on the cursor goes on blinking. */
#define TICK_US 5000u
#define STEPS 9
#define LOOP 7
static const struct {
  uint16_t lit;
  uint8_t ticks;
} s_steps[STEPS] = {
    {CURSOR_1, 100},
    {N | CURSOR_2, 60},
    {N | R | CURSOR_3, 60},
    {N | R, 80},
    {N | R | CURSOR_3, 80},
    {N | R, 80},
    {N | R | CURSOR_3, 140},
    {N | R, 80},
    {N | R | CURSOR_3, 80},
};

/* In the start-up palette, where 1 to 15 are white and the rest greys. */
#define BLACK 0
#define WHITE 4
#define GREY 102

static bool s_up, s_skip;
static uint8_t s_step;
static uint32_t s_due_us;
static uint32_t s_held; /* the buttons, when they were last looked at */

static void stamp(const char *art, int w, int size, int y, unsigned lit) {
  uint8_t *row = fb_chunked_buffer + y * FB_CHUNKED_W + (FB_CHUNKED_W - w * size) / 2;
  for (int j = 0; j < 5 * size; j++, row += FB_CHUNKED_W) {
    const char *const from = art + j / size * (w + 1);
    for (int i = 0; i < w * size; i++) {
      const char c = from[i / size];
      if (c == '8') row[i] = fb_st_mono() ? WHITE : GREY;
      else if (c != '.' && (lit >> (c - '0') & 1u)) row[i] = WHITE;
    }
  }
}

static void draw(void) {
  fb_chunked_clear(BLACK);
  stamp(s_logo[0], LOGO_W, LOGO_SQUARE, LOGO_Y, s_steps[s_step].lit);
  stamp(s_url[0], URL_W, 1, URL_Y, 0);
  doom_video_publish();
  s_due_us = time_us_32() + s_steps[s_step].ticks * TICK_US;
}

static uint32_t buttons(void) {
  xpadin_pad_t pad;
  uint8_t mouse;
  doom_input_poll_joystick(&pad);
  ikbd_get_mouse(NULL, NULL, &mouse);
  return pad.buttons | (uint32_t)mouse << 16;
}

static void poll(void) {
  fb_pump_rom3();
  ikbd_pump();
  ikbd_key_event_t k;
  while (ikbd_pop_key(&k)) s_skip |= k.is_press;
  const uint32_t held = buttons();
  s_skip |= (held & ~s_held) != 0u;
  s_held = held;
}

void MD_LogoStart(void) {
  s_up = true;
  s_held = buttons(); /* whoever ran the game with one may still hold it */
  draw();
}

bool MD_LogoUp(void) { return s_up; }

void MD_LogoTick(void) {
  poll();
  /* Late is late: a step is never cut short to make up for it. */
  if ((int32_t)(time_us_32() - s_due_us) < 0) return;
  if (++s_step == STEPS) s_step = LOOP;
  draw();
}

void MD_LogoFinish(void) {
  if (!s_up) return;
  while (s_step < LOOP && !s_skip) {
    sleep_ms(5);
    MD_LogoTick();
  }
  fb_chunked_clear(BLACK);
  doom_video_publish();
  doom_video_new_scene();
  s_up = false;
}
