/**
 * File: palette.c
 * Description: 16-entry ST hardware-palette publisher.
 *
 * See palette.h for the public API and palette format.
 *
 * The cart slot is just RP RAM (mirrored to the cart shared region
 * via ROM_IN_RAM); writes here become visible to the m68k VBL
 * handler within one cart-bus access. No barrier is needed because
 * uint16_t writes are transparent across the byte-swap.
 */

#include "palette.h"

#include <stdint.h>

#include "cart_shared.h"
#include "memfunc.h"

static uint16_t *s_palette_slot;

void palette_init(void) {
  uint8_t *base = (uint8_t *)&__rom_in_ram_start__;
  s_palette_slot = (uint16_t *)(base + CART_PALETTE_OFFSET);
  for (uint32_t i = 0; i < PALETTE_ENTRIES; i++) {
    s_palette_slot[i] = 0;
  }
}

void palette_set(const uint16_t entries[PALETTE_ENTRIES]) {
  for (uint32_t i = 0; i < PALETTE_ENTRIES; i++) {
    s_palette_slot[i] = entries[i];
  }
}

void palette_set_entry(uint8_t idx, uint16_t color) {
  if (idx >= PALETTE_ENTRIES) {
    return;
  }
  s_palette_slot[idx] = color;
}
