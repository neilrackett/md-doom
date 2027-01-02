/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: emul.c
 * Description: Boot path for MD/DOOM. Brings up the cartridge bus
 *              emulator, the 320x200 framebuffer, the ROM3 cart-bus
 *              capture ring, the audio refill interrupt and the SD
 *              card, then hands off to the game (md/md_main.c), or
 *              to the test card's own loop with MDDOOM_TEST_CARD=1.
 */

#include "emul.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "aconfig.h"
#include "audio.h"
#include "cart_shared.h"
#include "commemul.h"
#include "constants.h"
#include "debug.h"
#include "doomapp.h"
#include "fb.h"
#include "ff.h"
#include "ikbd.h"
#include "memfunc.h"
#include "palette.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "reset.h"
#include "romemul.h"
#include "sdcard.h"
#include "settings/settings.h"
#include "target_firmware.h"
#include "xpadin.h"

/* Cart-corruption canary: the first 16 bytes of the served cart region
 * (the m68k cartridge header + entry) must stay byte-identical to the
 * embedded image after COPY_FIRMWARE_TO_RAM. Any change means something
 * on the RP wrote into the region the m68k is executing from -- which
 * makes the ST bomb or freeze on the boot frame, with no clue on the RP
 * side that anything is wrong. Logged (debug builds only) with a stage
 * tag so the culprit can be localised over UART. */
/* How long to wait at boot for the m68k's relocation heartbeat. Long
 * enough for a cold ST's memory test, which is seconds on a 1 MB
 * machine, and irrelevant to the user either way: the ST cannot display
 * anything until the m68k is blitting, which is after the signal. */
#define ST_RELOC_TIMEOUT_MS 15000u
/* How long to give the ST to come back after a reset before rebooting
 * anyway. Its cold boot has to get as far as reading the cartridge. */
#define ST_REJOIN_TIMEOUT_MS 5000u
/* Reboots caused by a lost ST, counted across reboots in a watchdog
 * scratch register (0 belongs to the Booster request). Three in a row
 * means something is wrong that rebooting will not fix, so stop. */
#define ST_LOSS_REBOOT_LIMIT 3

/* Put the cartridge image back where the zone has been living, and ask
 * the next boot to skip the autostart if the user asked to leave. Used
 * by both routes out: the user quitting, and the ST being reset under
 * us. Everything the engine was doing dies here -- the restore
 * overwrites whatever the zone had in that address space -- so core 1
 * and the audio refill stop first. */
static void cart_skip_autostart(bool skip) {
  *((volatile uint32_t *)((uintptr_t)&__rom_in_ram_start__ +
                          CART_SKIP_AUTOSTART_OFFSET)) =
      skip ? cart_asM68kLong(CART_SKIP_AUTOSTART_MAGIC) : 0u;
}

/* The word main.s goes by, which the ST reads as it boots. */
static volatile uint16_t *no_autostart_word(void) {
  return (volatile uint16_t *)((uint8_t *)&__rom_in_ram_start__ +
                               CART_NO_AUTOSTART_OFFSET);
}

bool emul_get_auto_start(void) { return *no_autostart_word() == 0u; }

void emul_set_auto_start(bool on) { *no_autostart_word() = !on; }

/* Zero the whole 64 KB shared region -- RP2040 RAM is undefined at
 * power-on, firmware.py only emits the bytes up to the last non-zero in
 * BOOT.BIN, and every byte the m68k can see must be deterministic -- then
 * copy the cartridge image into it, with the word above as it should be. */
static void load_cart_image(bool auto_start) {
  ERASE_FIRMWARE_IN_RAM();
  COPY_FIRMWARE_TO_RAM((uint16_t *)target_firmware, target_firmware_length);
  emul_set_auto_start(auto_start);
}

static void restore_cart_image(void) {
  audio_stop_vbl_timer();
  multicore_reset_core1();
  load_cart_image(emul_get_auto_start());
}

/* Ask the m68k to reset itself, and keep asking: it reads the sentinel
 * once per VBL, and the window has to be long enough that it cannot be
 * missed but short enough that the ST is still in its memory test when
 * the RP follows it down. Both routes out of a session come through
 * here -- the user quitting, and the jump to the Booster -- so the
 * window is one number in one place. */
void emul_request_st_reset(void) {
  /* Disarm the loss check first, and here rather than in the callers:
   * this loop pumps ROM3 for 400 ms while the ST resets, so the
   * heartbeat stops inside it and fb_check_st_alive would otherwise
   * fire st_lost_recover -- which never returns and ends in a plain
   * reset_device(). That is what sent Quit -> B back into MD/DOOM
   * instead of the Booster. Every planned reset comes through here, so
   * no exit can forget it. */
  fb_set_st_lost_handler(NULL);

  const uint32_t start = time_us_32();
  while ((time_us_32() - start) < 400000u) {
    ikbd_request_reset();
    fb_pump_rom3();
    sleep_ms(20);
  }
  audio_stop_vbl_timer();
  multicore_reset_core1();
}

/* The user quit and the ST has been told to reset. Deterministic: do
 * not wait for the liveness check to notice, because that leaves the ST
 * free to come back up and autostart before the skip request has been
 * written. */
void __attribute__((noreturn)) emul_quit_to_desktop(void) {
  DPRINTF("quit: resetting the ST and standing down\n");
  watchdog_hw->scratch[2] = RESET_SKIP_AUTOSTART_MAGIC;

  emul_request_st_reset();
  restore_cart_image();

  /* Write it now rather than leaving it to the reboot: the ST is
   * already cold-booting, and if it reaches the cartridge first it
   * would autostart the game the user has just quit. */
  cart_skip_autostart(true);
  reset_device();
}

static void __attribute__((noreturn)) st_lost_recover(void) {
  DPRINTF("ST lost: restoring the cartridge image\n");
  restore_cart_image();

  const uint32_t strikes = watchdog_hw->scratch[1] + 1u;
  watchdog_hw->scratch[1] = strikes;

  /* Wait for the ST to find the restored cartridge and start
   * heartbeating again, so the reboot lands while it is busy rather
   * than leaving it reading an unserved bus. */
  DPRINTF("ST %s; rebooting to rejoin it\n",
          fb_wait_st_reloc(ST_REJOIN_TIMEOUT_MS) ? "is back"
                                                 : "did not return in time");

  if (strikes >= ST_LOSS_REBOOT_LIMIT) {
    /* Rebooting is not helping. Leave the cartridge restored so the ST
     * can at least boot, and stop. */
    DPRINTF("%u ST losses in a row; not rebooting again\n",
            (unsigned)strikes);
    for (;;) {
      fb_pump_rom3();
    }
  }

  reset_device();
}

static bool cart_check(const char *stage) {
  static bool ok = true;
  if (ok &&
      memcmp((const void *)&__rom_in_ram_start__, target_firmware, 16) != 0) {
    ok = false;
    const volatile uint16_t *c =
        (const volatile uint16_t *)&__rom_in_ram_start__;
    DPRINTF("CART REGION CORRUPTED (%s): %04X %04X %04X %04X\n", stage, c[0],
            c[1], c[2], c[3]);
  }
  return ok;
}

void emul_start() {
  // Level packs live in the app folder (per-app config
  // ACONFIG_PARAM_FOLDER, default "/doom" from aconfig.c).
  SettingsConfigEntry *folder =
      settings_find_entry(aconfig_getContext(), ACONFIG_PARAM_FOLDER);
  const char *folderName = folder ? folder->value : GAME_FOLDER;

  // The .cart_app_free buffers live inside the shared region's unused
  // hole. The linker script hard-codes that window (ld cannot read C
  // headers), so verify it here against cart_shared.h's authoritative
  // offsets -- a drifted script would let the ST-visible layout and the
  // parked buffers collide. (EmuMD builds have no linker script: there
  // they are ordinary variables.)
#if !EMUMD
  {
    extern char __cart_app_free_start__[], __cart_app_free_end__[];
    const char *base = (const char *)&__rom_in_ram_start__;
    if (__cart_app_free_start__ < base + CART_APP_FREE_OFFSET ||
        __cart_app_free_end__ > base + CART_FRAMEBUFFER_OFFSET) {
      panic(".cart_app_free outside the shared-region hole");
    }
  }
#endif

  load_cart_image(aconfig_getBool(ACONFIG_PARAM_AUTO_START));
  cart_check("post-copy");

  // The user quit the last session, so ask the m68k not to autostart
  // this time -- they asked to leave, and the ST restarting straight
  // back into the game would be a poor answer. Written after the image
  // copy (which would overwrite it) and before the ST can read it.
  if (watchdog_hw->scratch[2] == RESET_SKIP_AUTOSTART_MAGIC) {
    watchdog_hw->scratch[2] = 0;
    cart_skip_autostart(true);
    DPRINTF("asking the m68k to skip its autostart this boot\n");
  }

  // Controller-input receivers before commemul: both are fed by the ROM3
  // dispatcher from fb_init onward, and their producers run on the main
  // loop rather than from an IRQ.
  ikbd_init();
  xpadin_init();

  // Cartridge ROM4 read engine (served by chained DMA -> PIO, no CPU).
  if (init_romemul(false) < 0) {
    panic("init_romemul failed");
  }

  // ROM3 cart-bus capture ring (PIO + DMA) BEFORE fb_init, whose first
  // fb_publish() drains it while waiting for the m68k VBL ack.
  if (commemul_init() < 0) {
    panic("commemul_init failed");
  }
  cart_check("post-commemul");

  // Wait for the m68k to say it has relocated itself into ST RAM. This
  // has to come before anything that could write into the cartridge
  // code area, which is why it sits here rather than later: from this
  // point the ST is provably alive and provably not executing from the
  // region we want to reclaim. A boot without it is not an error -- no
  // ST attached, an older firmware image, or the user held Shift for
  // the desktop -- it simply means the reclaim stays off, so say which
  // of the two happened on every boot. With AUTO START off every boot is
  // to the desktop, for as long as the user likes, so wait for the game
  // to be run: it would have to do without the reclaim for nothing.
  if (fb_wait_st_reloc(emul_get_auto_start() ? ST_RELOC_TIMEOUT_MS
                                             : FB_WAIT_FOREVER)) {
    DPRINTF("ST relocated to RAM; cartridge code area is reclaimable\n");
    watchdog_hw->scratch[1] = 0; /* a good boot clears the loss strikes */
    fb_set_st_lost_handler(st_lost_recover);
  } else {
    DPRINTF("no ST relocation in %u ms; running without the reclaim\n",
            (unsigned)ST_RELOC_TIMEOUT_MS);
  }

  // Either way the m68k has been past its autostart check by now, so
  // clear the request: it is for one boot, not for every reset after.
  cart_skip_autostart(false);

  // Default palette for the boot splash; doom_video replaces it with the
  // 16 colours it derives from PLAYPAL. Before fb_init, which publishes
  // the splash -- in mono it picks ink and paper by these colours.
  palette_init();

  // 320x200 4bpp framebuffer + fb_screen for the draw primitives.
  // (This launches Core 1 for the chunky->planar worker.)
  if (fb_init(&fb_mode_320x200) < 0) {
    panic("fb_init failed");
  }
  DPRINTF("fb_init OK (%s)\n", fb_st_eight()  ? (fb_st_falcon() ? "Falcon, 256 colours" : "TT Low, 256 colours")
                                : fb_st_mono() ? "ST high res, mono"
                                               : "ST low res");
  cart_check("post-fb");

  // Cart audio buffer producer. The back-end (STE DMA or YM2149) is
  // reported by the m68k over the cart bus; audio.c decodes that report
  // from the ROM3 ring and picks the matching sample format.
  audio_init();
  // Refill the cart audio buffer from a timer interrupt, in step with the
  // m68k's VBL, so sound never depends on how long a frame takes.
  audio_start_vbl_timer(1);

  // SD card -- best effort. Level packs live in `folderName`.
  FATFS fsys;
  if (sdcard_initFilesystem(&fsys, folderName) != SDCARD_INIT_OK) {
    DPRINTF("SD card unavailable. Continuing without SD.\n");
  }
  cart_check("post-sd");

#if !MDDOOM_TEST_CARD
  // Hand over to Doom. D_DoomMain never returns; the engine's I_GetEvent
  // and I_MD_PresentFrame do what the loop below does for the test card.
  extern void doomgame_start(const char *folder);
  doomgame_start(folderName);
#else
  // The pipeline test card (MDDOOM_TEST_CARD=1). ESC keeps its default
  // meaning of "exit to GEM" (ikbd's ESC auto-exit).
  DPRINTF("doomapp_init...\n");
  doomapp_init();
  cart_check("post-doomapp-init");
  audio_set_fill_callback(doomapp_audio_fill);

  // Main loop:
  //   0. Re-arm the command sentinel to NOP (makes an exit's BOOT_GEM a
  //      one-shot so it doesn't re-trigger on the next ST reset).
  //   1. Drain the ROM3 ring -> IKBD demux + VBL frame-sync + the
  //      m68k's sound-capability report.
  //   2. Run the IKBD demux.
  //   3. Forward decoded key events to the app.
  //   4. Render one frame into the framebuffer (blocks on the VBL).
  //   (The cart audio buffer is refilled by Core 1 while it is idle.)
  DPRINTF("Entering main loop\n");
  while (true) {
    ikbd_clear_command();
    fb_pump_rom3();
    ikbd_pump();

    ikbd_key_event_t k;
    while (ikbd_pop_key(&k)) {
      doomapp_handle_key(&k);
    }

    doomapp_render_frame();
    cart_check("main-loop");
  }
#endif
}
