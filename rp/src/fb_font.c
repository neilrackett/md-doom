/**
 * File: fb_font.c
 * Description: Bitmap font renderer. Ported from md-sprites-demo's
 *              vga_font.c. Behavioural deltas from upstream:
 *               - Renders into fb_chunked_buffer, one byte per pixel.
 *               - The printf-family helpers (`font_printf`,
 *                 `font_print_int/uint/float`) were stripped so the
 *                 framebuffer text path doesn't pull newlib's
 *                 `vsnprintf` / `snprintf` into the binary. Apps that
 *                 need format strings either use `font_print()` with a
 *                 pre-formatted buffer (see `fb.c` for a hand-rolled
 *                 uint→decimal helper) or restore the upstream helpers
 *                 in their own module.
 *               - The rasteriser is small rather than fast, does not
 *                 clip, and can draw text that reads upwards.
 */

#include <string.h>

#include "fb_chunked.h"
#include "fb_font.h"

/* Renderer state declared extern in fb_font.h. */
struct FB_FONT const *font;
unsigned int font_x, font_y;
enum FONT_ALIGNMENT font_alignment;
unsigned char font_color;
unsigned char border[2];

void font_draw(int x, int y, uint8_t colour, const char *text, int step,
               int down) {
  uint8_t *at = fb_chunked_buffer + y * FB_CHUNKED_W + x;
  for (; *text; text++, at += font->w * step) {
    const uint8_t *glyph = &font->data[(*text - font->first_char) * font->h];
    for (int row = 0; row < font->h; row++) {
      uint8_t *p = at + row * down;
      for (unsigned bits = glyph[row]; bits; bits >>= 1, p += step) {
        if (bits & 1u) *p = colour;
      }
    }
  }
}

void font_print(const char *text) {
  if (text == NULL) return;
  const unsigned int width = strlen(text) * font->w;

  switch (font_alignment) {
    case FONT_ALIGN_LEFT:
      break;
    case FONT_ALIGN_CENTER:
      font_x -= width / 2;
      break;
    case FONT_ALIGN_RIGHT:
      font_x -= width;
      break;
  }

  if (border[0]) {
    for (int i = -1; i <= 1; i++) {
      for (int j = -1; j <= 1; j++) {
        if (i == 0 && j == 0) continue;
        font_draw(font_x + i, font_y + j, border[1], text, 1, FB_CHUNKED_W);
      }
    }
  }
  font_draw(font_x, font_y, font_color, text, 1, FB_CHUNKED_W);
  if (font_alignment != FONT_ALIGN_RIGHT) {
    font_x += width;
  }
}
