/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/**
 * File: cart_shared.h
 * Description: Cart 64 KB shared-region layout + cart-bus helpers.
 *
 * The cart shared region at $FA0000..$FAFFFF on the m68k mirrors RP
 * RAM starting at __rom_in_ram_start__. This header defines the
 * region's sub-block offsets (cart image, command sentinel, dirty
 * frame counter, indexed shared variables, palette, audio buffer,
 * APP_FREE, framebuffer) plus the cart_asM68kLong() helper for
 * exact-value uint32_t RP→m68k writes (see the
 * project_cartbus_long_byteswap memory note).
 *
 * The constants used to live in `chandler.h` under the `CHANDLER_*`
 * prefix. The chandler / TPROTOCOL command-channel machinery was
 * removed; the layout constants survived the
 * cull because IKBD and the framebuffer pipeline both need them.
 *
 * Layout must match target/atarist/src/main.s on the m68k side.
 */

#ifndef CART_SHARED_H
#define CART_SHARED_H

#include <inttypes.h>
#include <stdbool.h>

/* All offsets are relative to __rom_in_ram_start__, which mirrors
 * ROM4_ADDR ($FA0000) on the m68k side. Layout (single source of
 * truth, must match target/atarist/src/main.s):
 *
 *   $FA0000  CARTRIDGE             m68k header + code (max 16 KB).
 *                                  The unrolled MOVEM-loop cart->ST
 *                                  copy is emitted inline into
 *                                  userfw.s by the FBDRV_INLINE
 *                                  macro (there is no separate
 *                                  fbdrv block at $2000 any more).
 *   $FA4000  CMD_MAGIC_SENTINEL    4 B  (m68k polls here for
 *                                        NOP / RESET / BOOT_GEM / START)
 *   $FA4004  (reserved)            8 B  (was RANDOM_TOKEN +
 *                                        RANDOM_TOKEN_SEED for the
 *                                        former TPROTOCOL handshake;
 *                                        unused)
 *   $FA400C  FB_FRAME_COUNTER      4 B  (RP-incremented dirty-frame
 *                                        marker; m68k VBL loop skips
 *                                        the cart->ST blit when this
 *                                        is unchanged since the
 *                                        previous iteration)
 *   $FA4010  SHARED_VARIABLES    240 B  (60 indexed 4-byte slots.
 *                                        Slots 12..19 hold PALETTE
 *                                        below -- the other 52 slots
 *                                        are app-free.)
 *   $FA4040    PALETTE            32 B  (slots 12..19; 16 ST colour
 *                                        words, applied to
 *                                        $FFFF8240.. by the m68k VBL
 *                                        handler every frame)
 *   $FA4100  AUDIO_BUFFER       1024 B  (Timer-A (vA,vB) YM volume
 *                                        pairs; see below)
 *   $FA4500  APP_FREE          15872 B  (~15.5 KB free arena, ends at
 *                                        FRAMEBUFFER)
 *   $FA8300  FRAMEBUFFER       32000 B  (320x200 4 bpp low-res)
 *   $FAFFFF  end of region
 */
#define CART_CARTRIDGE_CODE_SIZE         0x4000  /* 16 KB cart-image budget */
#define CART_SHARED_BLOCK_OFFSET         CART_CARTRIDGE_CODE_SIZE
#define CART_CMD_SENTINEL_OFFSET         CART_SHARED_BLOCK_OFFSET
#define CART_FB_FRAME_COUNTER_OFFSET     (CART_SHARED_BLOCK_OFFSET + 0x0C)
#define CART_SHARED_VARIABLES_OFFSET     (CART_SHARED_BLOCK_OFFSET + 0x10)
#define CART_SHARED_VARIABLES_SLOTS      60
/* Slot 0: the RP asks the m68k to skip its autostart this once, so that
 * quitting a game lands the user on the desktop rather than starting it
 * again. Written after the cartridge image is copied and before the ST
 * can read it; cleared once the boot gate resolves. Mirrored in
 * main.s. */
#define CART_SKIP_AUTOSTART_OFFSET       CART_SHARED_VARIABLES_OFFSET
#define CART_SKIP_AUTOSTART_MAGIC        0x534B4950u /* 'SKIP' */      /* 240 bytes total */

/* Slot 1: on a machine without DMA sound, a non-zero word here hands
 * the YM2149 from the sound effects (its Timer-A DAC) to the music
 * (keypad ), doom/md/i_mdmusic.c). The m68k switches over in its next
 * VBL. Mirrored as YM_MUSIC_ADDR in userfw.s. */
#define CART_YM_MUSIC_OFFSET             (CART_SHARED_VARIABLES_OFFSET + 4)

/* 16-entry ST palette published by the RP, applied by the m68k VBL
 * handler to $FFFF8240..$FFFF825E each frame. Format: 16 contiguous
 * 16-bit words. Each word is the standard ST 9-bit palette format
 * 0000.0RRR.0GGG.0BBB. uint16_t writes are transparent across the
 * cart-bus byte-swap so the RP can write the m68k-observable word
 * value directly.
 *
 * Lives inside SHARED_VARIABLES (slots 12..19 = offsets +0x30..0x4F
 * = absolute $FA4040..$FA405F). Apps that don't want RP-driven
 * palette publishing can leave the slot at zeros (= black palette
 * = all-black screen) and write $FFFF8240 from their own m68k code
 * instead. */
#define CART_PALETTE_OFFSET                                                   \
  (CART_SHARED_VARIABLES_OFFSET + (12 * 4))      /* $4040 */
#define CART_PALETTE_ENTRIES             16
#define CART_PALETTE_SIZE                (CART_PALETTE_ENTRIES * 2)  /* 32 B */

/* The status bar's own palette (doom_video.c's adaptive source).
 * Slot 2 non-zero says
 * this frame has one: the m68k switches to the 16 words in slots 20..27
 * at the end of line CART_SPLIT_LINE - 1, from a Timer-B event-count
 * interrupt, and back at the next VBL. Both are latched with the frame,
 * like the palette. The word's high byte is that line, and its low byte
 * how many 256 bytes into the screen the next one is, which has to be a
 * whole number. Mirrored as SPLIT_ADDR / HUD_PALETTE_ADDR in userfw.s. */
#define CART_SPLIT_OFFSET                (CART_SHARED_VARIABLES_OFFSET + 8)
#define CART_HUD_PALETTE_OFFSET                                               \
  (CART_SHARED_VARIABLES_OFFSET + (20 * 4))      /* $4060 */
#if HEXEN || HERETIC
#define CART_SPLIT_LINE                  160
#else
#define CART_SPLIT_LINE                  168 /* STATUS_BAR_TOP */
#endif
#define CART_SPLIT_WORD                  (((CART_SPLIT_LINE - 1) << 8) | (CART_SPLIT_LINE * 160 / 256))

/* Audio sample buffer, refilled by the RP once per VBL in the format
 * the detected back-end wants (audio.c): on STE DMA sound ~500 bytes
 * of signed 8-bit PCM at 25,033 Hz, the exact count steered by the
 * m68k each frame; on the YM2149 fallback 224 bytes of (vA, vB)
 * volume pairs, one per Timer-A fire at ~5,585 Hz (YM_TIMER_COUNT=110
 * in userfw.s), played in place from two banks, one a VBL: the read
 * cursor A0 is pointed at the other bank every vsync, and the m68k's
 * acks say which is playing so the RP refills the one that is not. */
#define CART_AUDIO_BUFFER_OFFSET                                              \
  (CART_SHARED_VARIABLES_OFFSET + (CART_SHARED_VARIABLES_SLOTS * 4))
#define CART_AUDIO_BUFFER_SIZE           1024
/* YM bank 1's offset in the audio buffer (YM_BANK_BYTES in userfw.s). */
#define CART_AUDIO_YM_BANK_BYTES         0x200

/* YM2149 music registers (doom/md/i_mdmusic.c), in the last 32 bytes of
 * the audio buffer, which neither sound path reaches (at most 512 bytes
 * of DMA samples, or two banks of 224 bytes of YM pairs 512 apart). 16 words: a sequence number that
 * changes when there is something new, a mask of the registers to write
 * (bit n = R n, never R14/R15), then R0..R13, one per word in the low
 * byte. Written by the RP after each VBL ack; on DMA-sound machines, or
 * when CART_YM_MUSIC_OFFSET has given the YM to the music, the m68k
 * writes the masked registers to the YM in its next VBL. Mirrored as
 * YM_PKT_ADDR in userfw.s. */
#define CART_YM_PACKET_SIZE              32
#define CART_YM_PACKET_OFFSET                                                 \
  (CART_AUDIO_BUFFER_OFFSET + CART_AUDIO_BUFFER_SIZE - CART_YM_PACKET_SIZE)

/* --- 256 colours: a TT's TT Low or a Falcon's 8-plane mode ----------
 *
 * When the display report says so (fb_st_eight), the picture is 320x200
 * in 8 interleaved bitplanes: 64,000 bytes, twice the cart FB. It
 * crosses in two parts of 100 rows, each exactly the 32,000-byte FB,
 * row-major and in natural order (no chunk reversal: the m68k's copy
 * runs forwards); a row is 20 groups of 16 pixels, each 8 plane words,
 * plane 0 first, leftmost pixel in bit 15.
 *
 * Slot 3: the RP writes the part (+2: 0 = rows 0..99, 1 = 100..199),
 * then bumps the sequence word (+0) last, once the part is in the FB.
 * The m68k copies a part when the sequence changes and acks it by
 * reading PARTACK_WINDOW_BASE + the sequence's low byte; only then may
 * the RP write the FB again. It repeats that ack every VBL until the
 * next part, so one lost to a lapped capture ring is not waited on. The
 * page goes on screen once part 1 is in.
 *
 * Slot 4: bumped when the palette below has changed, which the RP only
 * writes with part 0; the m68k latches it as it starts that part and
 * applies it when the frame goes on screen. 256 words in the space of
 * YM bank 1 and the YM packet, which only machines without DMA sound
 * use: 8-plane mode needs DMA sound (every TT and Falcon has it).
 *   TT:     0000RRRR GGGGBBBB, as $FF8400 takes it.
 *   Falcon: RRRRRRbb GGGGGGbb, red and green to six bits and blue's top
 *           four in the two bb pairs (5..4, then 3..2); the m68k makes
 *           $FF9800's RRRRRR00 GGGGGG00 00000000 BBBB0000 from it.
 * Mirrored as PART_SEQ_ADDR, PART_IDX_ADDR, PAL8_SEQ_ADDR and PAL8_ADDR
 * in userfw.s. */
#define CART_PART_SEQ_OFFSET             (CART_SHARED_VARIABLES_OFFSET + 12)
#define CART_PART_IDX_OFFSET             (CART_SHARED_VARIABLES_OFFSET + 14)
#define CART_PAL8_SEQ_OFFSET             (CART_SHARED_VARIABLES_OFFSET + 16)
#define CART_PAL8_OFFSET                 (CART_AUDIO_BUFFER_OFFSET + CART_AUDIO_YM_BANK_BYTES)
#define CART_PAL8_ENTRIES                256
#define CART_EIGHT_ROWS                  100 /* rows a part */
#define CART_EIGHT_ROW_BYTES             320

/* 256 colours: the melt. The RP has no room for the old picture, but the
 * ST has it on screen, so the ST moves the pixels and the RP plans each
 * step. The part index (slot 3, +2) has two more bits:
 *   CART_PART_TO_N  the part goes to the ST's new-frame buffer -- the two
 *                   16-colour pages, unused in this mode: rows 0..99 at
 *                   $70000, 100..199 at $78000, 320 B a row, undoubled --
 *                   not to the page being drawn, and nothing is flipped.
 *                   Part 0 still brings the palette.
 *   CART_PART_MELT  a melt step: the cart FB holds a display list, which
 *                   the ST runs into the page being drawn before it
 *                   flips and acks as for part 1.
 * A list is records of words, then a 0 word:
 *   cost   in 16-byte transfers: rows x (sources + screen writes a row,
 *          1 or 2 on a TT) + CART_MELT_REC_COST; never 0
 *   rows   how many, from `top` down
 *   top    the first picture row written
 *   group  the 16-pixel group's byte offset in a row (0, 16 .. 304)
 *   k      sources, then k pairs of words: the source, and the mask of
 *          the group's 2-pixel columns it fills (the same bits in all 8
 *          plane words)
 * A source is CART_MELT_N, the new frame's same row (a record never
 * spans rows 99 and 100), or a shift d: row - d of the page on screen.
 * The masks of a record's sources cover all 16 bits. Planned by
 * fb_eight_melt_step (fb.c); mirrored in userfw.s (PART8_*, MELT_*). */
#define CART_PART_TO_N                   0x0002u
#define CART_PART_MELT                   0x0004u
#define CART_MELT_N                      0x8000u
#define CART_MELT_REC_COST               4u   /* a record's own cost */
#define CART_MELT_REC_MAX_COST           256u /* the most one record may cost */

/* Shared-variable slot 5: the TT's internal speaker, a word the RP sets
 * from its setting -- 0 off (as the region starts), else on. On a TT only
 * (bit 1 of the sound report), the m68k switches it through bit 6 of the
 * YM's port A and puts TOS's setting back on the way out. Mirrored as
 * SPEAKER_ADDR in userfw.s. */
#define CART_SPEAKER_OFFSET              (CART_SHARED_VARIABLES_OFFSET + 20)

/* Shared-variable slot 6: the gamepad's rumble, a word with the strengths
 * of the low (high byte) and high frequency motor, then a word with the
 * VBLs it lasts (high byte) and a count that changes with each rumble
 * asked for. The m68k passes it on to an Xpad provider that can, and
 * stops it. Mirrored as RUMBLE_ADDR in userfw.s. */
#define CART_RUMBLE_OFFSET               (CART_SHARED_VARIABLES_OFFSET + 24)

/* Shared-variable slot 7: a word that is non-zero when the settings' AUTO
 * START is off. Zero, as the region starts, is on, the default. TOS runs
 * the cartridge long before the game could be asked, so the RP writes this
 * before it serves the cartridge, whenever it puts the image back, and
 * when the setting changes (emul.c). Mirrored as NO_AUTOSTART_ADDR in
 * main.s. */
#define CART_NO_AUTOSTART_OFFSET         (CART_SHARED_VARIABLES_OFFSET + 28)

/* APP_FREE arena starts after the audio buffer. */
#define CART_APP_FREE_OFFSET                                                  \
  (CART_AUDIO_BUFFER_OFFSET + CART_AUDIO_BUFFER_SIZE)

/* Framebuffer sized for low-res 4 bpp (320 x 200 = 32000 bytes). Sits
 * flush against the top of the 64 KB region: end = $FB0000 exactly,
 * start = $FB0000 - 32000 = $FA8300. APP_FREE's upper bound is
 * implicitly the framebuffer base. */
#define CART_FRAMEBUFFER_SIZE         32000
#define CART_FRAMEBUFFER_OFFSET       (0x10000 - CART_FRAMEBUFFER_SIZE)
#define CART_REGION_END               0x10000  /* 64 KB shared region top */

/* ---------------------------------------------------------------------
 * Framebuffer chunk layout for the m68k MOVEM blit
 *
 * The m68k FBDRV_INLINE macro copies the cart framebuffer into a
 * hidden ST screen page using a fully unrolled
 *
 *     movem.l (a6)+, d0-d7/a1-a4        ; read 48 bytes
 *     movem.l d0-d7/a1-a4, -(a5)        ; predec store, reverse-order
 *
 * pair per iteration (A0 and A7 omitted from the list: A0 is the
 * dedicated YM sample buffer pointer, A7 keeps the supervisor
 * SP valid so IRQs may fire during the macro). The predec store
 * mode is 4 cycles per iter faster than `d16(a5)` displacement mode
 * (8+8n vs 12+8n on 68000), but it writes each 12-longword group in
 * REVERSE memory order relative to the source -- chunks land in the
 * destination screen page from the END (page+31968) down to the
 * START (page+0).
 *
 * For the screen to display the correct image, the cart-FB at
 * $FA8300 must therefore be laid out with the image's 48-byte chunks
 * already pre-reversed:
 *
 *     cart-FB chunk K (bytes K*48 .. K*48+47)
 *       holds image chunk (665-K)
 *
 *   i.e.:
 *     cart-FB bytes      0 ..    47   <-- image bytes 31920 .. 31967
 *     cart-FB bytes     48 ..    95   <-- image bytes 31872 .. 31919
 *     ...
 *     cart-FB bytes  31920 .. 31967   <-- image bytes     0 ..    47
 *     cart-FB bytes  31968 .. 31999   <-- natural-order 32-byte tail
 *
 * Within each 48-byte chunk the bytes are in natural order; only the
 * chunk-level sequence is reversed.
 *
 * The 32-byte tail at image bytes 31968..31999 (= last 64 pixels of
 * scanline 199) is handled by a separate small `d16(a5)` MOVEM
 * after the main predec unroll, so the RP leaves those bytes in
 * NATURAL (non-reversed) order at cart-FB[31968..31999].
 *
 * Chunks DO NOT align with scanlines (LCM(48, 160) = 480), so this
 * is not a simple row reversal: a 48-byte chunk is 96 pixels and may
 * span a row boundary. The RP-side c2p (fb_chunked.c for the
 * framework path, doom_video.c for the game) converts one chunk at a
 * time straight into the cart FB at its reversed position, with no
 * scratch buffer in between; fb_cart_offset() is the mapping. */
#define CART_FB_CHUNK_BYTES           48   /* size of one m68k MOVEM-burst group (12 longwords; A0 and A7 omitted -- A0 is the dedicated YM sample pointer, A7 is the SP) */
#define CART_FB_BLIT_LINES            200  /* must match FB_COPY_LINES in target/atarist/src/userfw.s */
#define CART_FB_BLIT_BYTES            (CART_FB_BLIT_LINES * 160)  /* total bytes the m68k blits per VBL (160 = ST 4bpp scanline) */
#define CART_FB_CHUNK_COUNT           (CART_FB_BLIT_BYTES / CART_FB_CHUNK_BYTES)  /* iterations of the unrolled MOVEM-pair */
#define CART_FB_CHUNK_COVERED         (CART_FB_CHUNK_BYTES * CART_FB_CHUNK_COUNT)
#define CART_FB_CHUNK_TAIL            (CART_FB_BLIT_BYTES - CART_FB_CHUNK_COVERED)  /* bytes copied by the m68k via d16(a5) MOVEM after the main predec unroll */

/* RP→m68k command sentinel values. The m68k polls the longword at
 * CART_CMD_SENTINEL_OFFSET; non-zero values steer it out of the
 * userfw loop or the bootstrap dispatcher. Must match the m68k-side
 * equs in target/atarist/src/main.s. */
#define CART_CMD_NOP        0u
#define CART_CMD_RESET      1u
#define CART_CMD_BOOT_GEM   2u
#define CART_CMD_START      4u

/* Tag a buffer into the .cart_app_free linker section -- the unused
 * RAM between APP_FREE and the framebuffer inside the shared region
 * (see memmap_rp.ld), reclaimed so the 192 KB main RAM region can hold
 * the Doom engine's zone heap alongside the framebuffer path.
 * Mirrors the pico-sdk __scratch_x() idiom. The section is NOLOAD:
 * nothing here is zero-inited by the CRT, so only park buffers first
 * touched after emul_start() has called ERASE_FIRMWARE_IN_RAM(), and
 * never anything a pre-main consumer (newlib, settings, stdio) relies
 * on being zeroed. emul_start() verifies the section stays inside the
 * hole at boot. */
#define __cart_app_free(name) \
  __attribute__((section(".cart_app_free." name)))

/* Scratch X without an initial value: .scratch_x proper is copied from
 * flash at boot, so a buffer there costs its size in flash as well.
 * NOLOAD, so not zeroed either (see memmap_rp.ld). */
#define __scratch_x_noload(name) \
  __attribute__((section(".scratch_x_noload." name)))

/* The cart bus byte-swaps WITHIN each 16-bit word: RP stores LE,
 * m68k reads BE, and the swap makes that transparent for uint16_t.
 * For uint32_t, m68k's BE long-read is two word reads in (high, low)
 * order, but the two 16-bit halves stay in their RP-LE positions --
 * so m68k sees the halves SWAPPED.
 *
 * For exact-value RP→m68k longword protocols (CMD_MAGIC_SENTINEL,
 * etc.) the RP must store the half-swapped value so the m68k's
 * move.l observes the intended uint32_t. Protocols that only care
 * about inequality (the FB dirty-frame counter is the canonical
 * example) don't need this -- both sides see distinct values for
 * distinct writes regardless of the swap. */
static inline uint32_t cart_asM68kLong(uint32_t v) {
  return (v << 16) | (v >> 16);
}

#endif /* CART_SHARED_H */
