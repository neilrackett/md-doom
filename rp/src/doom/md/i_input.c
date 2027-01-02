/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: i_input.c
 * Description: Doom's input interface on the MD framework. I_GetEvent
 *              drains the cart-bus capture ring, runs the IKBD demux and
 *              posts the decoded keys as Doom events; the buttons of an
 *              Xpad gamepad and the port-1 joystick are turned into key
 *              presses on their edges, so the vanilla key bindings cover
 *              them too, and a gamepad's sticks go into the tic command
 *              in proportion (I_MD_AddSticks). The ST
 *              mouse is posted as a real ev_mouse once per tic, from
 *              I_MD_PostMouseEvent. Shots and hits rumble the gamepad.
 */

#include <string.h>

#include "d_event.h"
#include "doomkeys.h"
#include "doomtype.h"
#include "i_input.h"
#include "i_system.h"
#include "m_argv.h"
#include "m_controls.h"
#include "md_settings.h"

#include "audio.h"
#include "cart_shared.h"
#include "constants.h"
#if RAVEN
#include "raven/hx_c.h"
#define show_message(text) HX_ShowMessage(text)
#define menuactive HX_MenuUp()
#else
#include "doom/doomstat.h"
#define show_message(text) (players[consoleplayer].message = (text))
#endif
#include "doom_input.h"
#include "doom_video.h"
#include "fb.h"
#include "ikbd.h"
#include "pico/time.h"

/* Keypad / cycles the dither mode at run time and says so in the HUD,
 * where it means nothing to the game: to Hexen it is jump and to Strife
 * the last message again, as the main keys' is. The settings box, on
 * keypad *, has the dither in all of them (md_settings.h). */
#define SCAN_KP_DIVIDE 0x65
/* Keypad ( switches a TT's internal speaker, as MD/Speccy, MD/Lynx and
 * MD/MJPEG have it. Nothing on another machine. */
#define SCAN_KP_LPAREN 0x63
/* Debug builds only: keypad - cycles the audio refill interrupt off /
 * Core 0 / Core 1 for A/B tests. Core 0 stalls the renderer, so a
 * release build must not offer it. */
#define SCAN_KP_MINUS 0x4A

/* The next dither to switch to, or -1 for "no change". The
 * key is seen from the input poll, which the renderer also runs
 * mid-frame from NetUpdate: rebuilding the 4 KB dither LUT there costs
 * a millisecond of the frame's budget and does it on the renderer's
 * own deep stack, so only the choice is recorded here and
 * I_MD_ApplyVideoMode does the work from I_MD_PresentFrame, between
 * frames, with Core 1 idle. */
static int8_t s_pending_dither = -1;

int I_MD_GetDither(void) {
  return s_pending_dither >= 0 ? s_pending_dither : (int)doom_video_get_dither();
}

void I_MD_StepDither(int dir) {
  s_pending_dither = (int8_t)((I_MD_GetDither() + DOOM_VIDEO_DITHER_COUNT + dir) % DOOM_VIDEO_DITHER_COUNT);
}

/* Apply a dither change asked for since the last frame. Called from
 * I_MD_PresentFrame, between frames. */
void I_MD_ApplyVideoMode(void) {
  if (s_pending_dither < 0) return;
  doom_video_set_dither((doom_video_dither_t)s_pending_dither);
  s_pending_dither = -1;
  I_MD_SaveSettings(); /* survives the next power-up (written at frame end) */
}

static bool s_shift_down;

static int typed_char(int key, bool shift) {
  if (key >= 'a' && key <= 'z') return shift ? key - 'a' + 'A' : key;
  if (key > ' ' && key < 0x7f) {
    if (!shift) return key;
    static const char *from = "1234567890-=[];'`\\,./";
    static const char *to = "!@#$%^&*()_+{}:\"~|<>?";
    const char *p = strchr(from, key);
    return p ? to[p - from] : key;
  }
  return key == ' ' ? ' ' : 0;
}

static void post_key(int key, bool down) {
  if (!key) return;
  event_t ev;
  ev.type = down ? ev_keydown : ev_keyup;
  ev.data1 = key;
  ev.data2 = down ? key : 0;
  ev.data3 = down ? typed_char(key, s_shift_down) : 0;
  ev.data4 = ev.data5 = 0;
  D_PostEvent(&ev);
}

/* What each button of the pad (the port-1 joystick is part of it, see
 * doom_input.h) is as a Doom key, by its XPAD_* bit: in play, in a menu,
 * and at a message that wants Y or N. With sticks it is laid out as
 * shooters have it: the right trigger fires and South opens doors. East
 * fires too, as drivers do not always know that a pad has no triggers.
 * A pad without sticks has South to fire. At a message North and West
 * are Y and B, the quit prompt's answers. In a menu Select, the map in
 * play, is the settings box. */
#define PAD_BUTTONS 15
#define PAD_DIRECTIONS 4 /* the first four, up to right */
enum { PAD_PLAY, PAD_PLAY_NO_STICKS, PAD_MENU, PAD_MESSAGE, PAD_CONTEXTS };

/* Doom's previous and next weapon have no keys of their own; these are
 * two that an ST does not have. */
#define PAD_KEY_PREVWEAPON KEY_NUMLOCK
#define PAD_KEY_NEXTWEAPON KEY_SCRLCK

#if STRIFE /* its own keys: M_BindStrifeControls */
#define PAD_KEY_JUMP 'a'
#define PAD_KEY_INVLEFT KEY_INS
#define PAD_KEY_INVRIGHT KEY_DEL
#else
#define PAD_KEY_JUMP '/'
#define PAD_KEY_INVLEFT '['
#define PAD_KEY_INVRIGHT ']'
#endif

static const uint8_t s_pad_keys[PAD_CONTEXTS][PAD_BUTTONS] = {
    /* up, down, left, right, South, East, North, West, left shoulder,
     * right shoulder, left trigger, right trigger, Select, Start, and the
     * joystick's fire or the right mouse button */
#if RAVEN
    /* MD/Hexen and MD/Strife: with sticks the d-pad picks an artifact and
     * East uses it, and South jumps; without, West uses it and the shoulders
     * pick the next weapon and artifact. MD/Heretic: nobody jumps, so South
     * uses and opens as West does. */
    {KEY_UPARROW, KEY_DOWNARROW, PAD_KEY_INVLEFT, PAD_KEY_INVRIGHT,
     HERETIC ? ' ' : PAD_KEY_JUMP, KEY_ENTER,
     PAD_KEY_NEXTWEAPON, ' ', PAD_KEY_PREVWEAPON, PAD_KEY_NEXTWEAPON,
     KEY_RSHIFT, KEY_RCTRL, KEY_TAB, KEY_ESCAPE, KEY_RCTRL},
    {KEY_UPARROW, KEY_DOWNARROW, KEY_LEFTARROW, KEY_RIGHTARROW, KEY_RCTRL,
     ' ', HERETIC ? PAD_KEY_PREVWEAPON : PAD_KEY_JUMP, KEY_ENTER, PAD_KEY_NEXTWEAPON,
     PAD_KEY_INVRIGHT, KEY_RSHIFT, KEY_RCTRL, KEY_TAB, KEY_ESCAPE, KEY_RCTRL},
#else
    {KEY_UPARROW, KEY_DOWNARROW, KEY_LEFTARROW, KEY_RIGHTARROW, ' ',
     KEY_RCTRL, PAD_KEY_NEXTWEAPON, ' ', PAD_KEY_PREVWEAPON,
     PAD_KEY_NEXTWEAPON, KEY_RSHIFT, KEY_RCTRL, KEY_TAB, KEY_ESCAPE,
     KEY_RCTRL},
    {KEY_UPARROW, KEY_DOWNARROW, KEY_LEFTARROW, KEY_RIGHTARROW, KEY_RCTRL,
     ' ', KEY_RSHIFT, KEY_RALT, PAD_KEY_PREVWEAPON, PAD_KEY_NEXTWEAPON, ' ',
     KEY_RCTRL, KEY_TAB, KEY_ESCAPE, KEY_RCTRL},
#endif
    {KEY_UPARROW, KEY_DOWNARROW, KEY_LEFTARROW, KEY_RIGHTARROW, KEY_ENTER,
     KEY_BACKSPACE, 0, 0, 0, 0, 0, 0, MD_KEY_SETTINGS, KEY_ESCAPE, KEY_ENTER},
    {0, 0, 0, 0, 'y', 'n', 'y', 'b', 0, 0, 0, 0, 0, KEY_ESCAPE, 'y'},
};

static xpadin_pad_t s_pad;
static uint8_t s_pad_down[PAD_BUTTONS]; /* the key each held button pressed */
static uint32_t s_pad_repeat_us;

/* A direction held in a menu presses again, for its sliders. */
#define PAD_REPEAT_FIRST_US 400000u
#define PAD_REPEAT_NEXT_US 125000u

/* How far a stick is past its dead zone, -STICK_FULL..STICK_FULL. Full
 * is short of the stick's 127, as the corners of a round gate are. */
#define STICK_DEAD 28
#define STICK_FULL 80

static int stick(int v) {
  const int a = (v < 0 ? -v : v) - STICK_DEAD;
  if (a <= 0) return 0;
  const int past = a < STICK_FULL ? a : STICK_FULL;
  return v < 0 ? -past : past;
}

/* The sticks in play, from G_BuildTiccmd, in its units: the left one
 * walks and strafes, and at full push runs, and the right one turns, with
 * the square of the push, to aim finely near the middle. */
void I_MD_AddSticks(int *forward, int *side, short *turn) {
  const int x = stick(s_pad.rx);
  *forward -= stick(s_pad.ly) * 0x32 / STICK_FULL;
  *side += stick(s_pad.lx) * 0x28 / STICK_FULL;
  *turn -= x * (x < 0 ? -x : x) / (STICK_FULL * STICK_FULL / 1280);
}

/* Rumble the pad: the strengths of its low and high frequency motors,
 * 0..255, for a number of VBLs. The m68k passes it on to the driver and
 * ends it (ufw_rumble in userfw.s). A weaker one is dropped while a
 * stronger one lasts. COMpad takes 160 ms to send each change to its
 * adapter, so nothing here is much shorter than that. */
static void rumble(uint32_t low, uint32_t high, uint32_t vbls) {
  static uint32_t s_start_us, s_length_us, s_strength;
  static uint8_t s_count;
  const uint32_t now = time_us_32();
  if (now - s_start_us < s_length_us && low + high < s_strength) return;
  s_start_us = now;
  s_length_us = vbls * 20000u;
  s_strength = low + high;
  *(volatile uint32_t *)((uint8_t *)&__rom_in_ram_start__ + CART_RUMBLE_OFFSET) =
      vbls << 24 | (uint32_t)++s_count << 16 | low << 8 | high;
}

/* The player is hurt: P_DamageMobj gives 40 and twice the damage, which
 * it has cut to 100. */
void I_Tactile(int on, int off, int total) {
  (void)on; (void)off;
  const uint32_t damage = (uint32_t)(total - 40) / 2;
  rumble(100 + damage * 3 / 2, 50 + damage, 10 + damage / 8);
}

/* The player fires, saws or lands a punch (p_pspr.c). The chaingun, plasma
 * rifle and chainsaw come round again before theirs is over. */
void I_MD_WeaponRumble(int weapon) {
#if HERETIC
  static const uint8_t kick[9][3] = {
      {120, 60, 10},   /* staff */
      {40, 140, 10},   /* elven wand */
      {200, 120, 12},  /* ethereal crossbow */
      {60, 160, 10},   /* dragon claw */
      {30, 130, 10},   /* hellstaff */
      {255, 80, 16},   /* phoenix rod */
      {200, 80, 14},   /* firemace */
      {90, 140, 10},   /* gauntlets of the necromancer */
      {90, 40, 10},    /* beak */
  };
#elif HEXEN
  /* MD/Hexen: four for each class, then the pig's (p_pspr.cpp) */
  static const uint8_t kick[13][3] = {
      {120, 60, 10},   /* gauntlets */
      {160, 90, 12},   /* axe */
      {255, 120, 16},  /* hammer */
      {255, 200, 20},  /* Quietus */
      {160, 90, 12},   /* mace */
      {60, 160, 10},   /* serpent staff */
      {200, 80, 14},   /* firestorm */
      {255, 255, 25},  /* Wraithverge */
      {30, 130, 10},   /* sapphire wand */
      {60, 160, 10},   /* frost shards */
      {120, 200, 12},  /* arc of death */
      {255, 200, 20},  /* Bloodscourge */
      {90, 40, 10},    /* snout */
  };
#elif STRIFE
  static const uint8_t kick[11][3] = {
      {120, 60, 10},   /* punch dagger */
      {40, 140, 10},   /* electric crossbow */
      {60, 160, 10},   /* assault gun */
      {200, 80, 14},   /* mini missile launcher */
      {255, 80, 16},   /* grenade launcher */
      {90, 140, 10},   /* flame thrower */
      {120, 200, 12},  /* Mauler */
      {255, 255, 25},  /* Sigil */
      {40, 140, 10},   /* poison bow */
      {200, 80, 14},   /* white phosphorus grenades */
      {255, 200, 20},  /* Mauler's torpedo */
  };
#else
  static const uint8_t kick[NUMWEAPONS][3] = {
      {120, 60, 10},   /* fist */
      {40, 140, 10},   /* pistol */
      {200, 120, 12},  /* shotgun */
      {60, 160, 10},   /* chaingun */
      {255, 80, 16},   /* rocket launcher */
      {30, 130, 10},   /* plasma rifle */
      {255, 255, 25},  /* BFG */
      {90, 140, 10},   /* chainsaw */
      {255, 160, 14},  /* super shotgun */
  };
#endif
  rumble(kick[weapon][0], kick[weapon][1], kick[weapon][2]);
}

/* The buttons as key presses, on their edges. A button lets go of the
 * key it pressed, whatever it would press by then, so closing a menu
 * with one neither fires nor leaves a key down. */
static void poll_joystick(void) {
#if RAVEN
  const bool message = HX_AsksYesNo();
#else
  extern int messageToPrint;
  extern boolean messageNeedsInput;
  const bool message = messageToPrint && messageNeedsInput;
#endif
  const uint32_t was = s_pad.buttons;
  doom_input_poll_joystick(&s_pad);
  const uint32_t changed = s_pad.buttons ^ was;
  const uint8_t *keys = s_pad_keys[!menuactive ? s_pad.sticks ? PAD_PLAY
                                                              : PAD_PLAY_NO_STICKS
                                   : message
                                       ? PAD_MESSAGE
                                       : PAD_MENU];
  /* The driver gives the left stick's direction as the d-pad's too: for
   * menus only, as in play the stick itself is used. */
  const bool sticks = !menuactive && (stick(s_pad.lx) || stick(s_pad.ly));

  for (int i = 0; i < PAD_BUTTONS; i++) {
    if (!((changed >> i) & 1u)) continue;
    if ((s_pad.buttons >> i) & 1u) {
      s_pad_down[i] = sticks && i < PAD_DIRECTIONS ? 0 : keys[i];
      post_key(s_pad_down[i], true);
    } else {
      const uint8_t key = s_pad_down[i];
      s_pad_down[i] = 0;
      /* Another button may be holding the same key. */
      if (!memchr(s_pad_down, key, sizeof(s_pad_down))) post_key(key, false);
    }
  }

  const uint32_t now = time_us_32();
  if (changed) {
    s_pad_repeat_us = now + PAD_REPEAT_FIRST_US;
  } else if (menuactive && (int32_t)(now - s_pad_repeat_us) >= 0) {
    s_pad_repeat_us = now + PAD_REPEAT_NEXT_US;
    for (int i = 0; i < PAD_DIRECTIONS; i++) post_key(s_pad_down[i], true);
  }
}

/* The ST mouse as Doom sees it: X turns, Y walks, the right button
 * fires and the left button held strafes -- the opposite way round to
 * a PC, and not a free choice. The ST wires joystick 1's fire to the
 * right mouse button, and while the mouse is reporting, the IKBD puts
 * that shared line in the mouse packet's right-button bit and never in
 * the joystick packet's fire bit. So the right button IS the joystick
 * trigger: it has to be fire, or a joystick cannot shoot. That leaves
 * the left button, which is the mouse's alone, for strafe.
 *
 * The deltas are scaled on the way through. An ST mouse reports on the
 * order of a hundred counts an inch, against the thousands a mouse
 * Doom's defaults were written for manages, and Doom turns by only
 * eight angle units per count: unscaled, a full sweep of the mat turns
 * a few degrees. The engine's own mouseSensitivity is left at its
 * default so these are the only numbers to tune.
 *
 * Posted once per tic from I_StartTic rather than from I_GetEvent:
 * G_Responder overwrites mousex/mousey with each event it sees, so a
 * second event in the same tic (the renderer polls input again from
 * NetUpdate) would throw the first one's movement away. The deltas
 * accumulate in ikbd.c until this reads them, so nothing is lost
 * either way. */
#define MD_MOUSE_TURN_SCALE 8 /* counts -> Doom's turn units */
#define MD_MOUSE_WALK_SCALE 4 /* counts -> Doom's forward units */

void I_MD_PostMouseEvent(void) {
  int16_t dx, dy;
  uint8_t buttons;
  ikbd_get_mouse(&dx, &dy, &buttons);

  static uint8_t s_last_buttons;
  if (!dx && !dy && buttons == s_last_buttons) return;
  s_last_buttons = buttons;

  int mask = 0;
  if (buttons & IKBD_MOUSE_BTN_RIGHT) mask |= 1 << mousebfire;
  if (buttons & IKBD_MOUSE_BTN_LEFT) mask |= 1 << mousebstrafe;

  event_t ev;
  ev.type = ev_mouse;
  ev.data1 = mask;
  ev.data2 = dx * MD_MOUSE_TURN_SCALE;
  ev.data3 = -dy * MD_MOUSE_WALK_SCALE; /* IKBD +Y is towards the user */
  ev.data4 = ev.data5 = 0;
  D_PostEvent(&ev);
}

void I_GetEvent(void) {
  /* Re-arm the exit sentinel each frame so a posted BOOT_GEM is a
   * one-shot (see ikbd_clear_command). */
  ikbd_clear_command();
  fb_pump_rom3();
  ikbd_pump();

  ikbd_key_event_t k;
  while (ikbd_pop_key(&k)) {
#if !HEXEN && !STRIFE
    if (k.scancode == SCAN_KP_DIVIDE) {
      if (k.is_press && !doom_video_eight()) { /* 256 colours: nothing to dither */
        I_MD_StepDither(1);
        show_message(doom_video_dither_name(I_MD_GetDither()));
      }
      continue;
    }
#endif
    if (k.scancode == SCAN_KP_LPAREN) {
      if (k.is_press && audio_has_tt_speaker()) {
        audio_set_tt_speaker(!audio_get_tt_speaker());
        show_message(audio_get_tt_speaker() ? "TT SPEAKER ON" : "TT SPEAKER OFF");
        I_MD_SaveSettings();
      }
      continue;
    }
#if defined(_DEBUG) && (_DEBUG != 0)
    if (k.scancode == SCAN_KP_MINUS) {
      if (k.is_press) {
        const int c = audio_vbl_timer_core();
        audio_stop_vbl_timer();
        if (c < 0) audio_start_vbl_timer(0); else if (c == 0) audio_start_vbl_timer(1);
        show_message(audio_vbl_timer_core() < 0 ? "AUDIO IRQ OFF"
                     : audio_vbl_timer_core() == 0 ? "AUDIO IRQ CORE 0" : "AUDIO IRQ CORE 1");
      }
      continue;
    }
#endif
    const int key = doom_input_translate(k.scancode);
    if (key == KEY_RSHIFT) s_shift_down = k.is_press;
    post_key(key, k.is_press);
  }
  poll_joystick();
}

void I_GetEventTimeout(int key_timeout) {
  (void)key_timeout;
  I_GetEvent();
}

int GetTypedChar(int scancode, boolean shiftdown) {
  return typed_char(doom_input_translate((uint8_t)scancode), shiftdown);
}

void I_StartTextInput(int x1, int y1, int x2, int y2) {
  (void)x1; (void)y1; (void)x2; (void)y2;
}

void I_StopTextInput(void) {}

void I_BindInputVariables(void) {}

void I_InputInit(void) {
  /* The game owns ESC (its menu); leaving to GEM is I_Quit. */
  ikbd_set_esc_auto_exit(false);
  key_prevweapon = PAD_KEY_PREVWEAPON;
  key_nextweapon = PAD_KEY_NEXTWEAPON;
#if STRIFE
  M_BindStrifeControls();
#endif
}
