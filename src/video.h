#ifndef VIDEO_H
#define VIDEO_H

#include <stdint.h>

/* Native Brother WP-2200 8x16 ASCII fonts (chars 32..126, 16 bytes/char). */
extern const uint8_t font_brother_normal[95 * 16];
extern const uint8_t font_brother_bold[95 * 16];

/* Clear screen via DMA1 and reset cursor/attributes (preserves PORT_VIDEO_CTRL). */
void video_clear(void);

/* Low-level VRAM access (address range 0..21839). */
void video_write_byte(uint16_t addr, uint8_t value);
uint8_t video_read_byte(uint16_t addr);

/* Fast Z180 DMA Channel 1 transfers between DRAM and VRAM. */
void video_dma_write(uint16_t vram_addr, const uint8_t *src, uint16_t len);
void video_dma_read(uint16_t vram_addr, uint8_t *dst, uint16_t len);

/* Text console helpers (91 columns x 15 rows using native 8x16 Brother font). */
void video_set_cursor(uint8_t col, uint8_t row);
void video_set_invert(uint8_t invert);
void video_set_bold(uint8_t bold);
void video_draw_char_at(uint8_t col, uint8_t row, char ch, uint8_t bold, uint8_t invert);
void video_putc(char c);
void video_puts(const char *s);
void video_put_hex8(uint8_t v);
void video_put_hex16(uint16_t v);
void video_scroll_up(void);

/* Pixel graphics helpers (x: 0..727, y: 0..239). */
void video_set_pixel(uint16_t x, uint8_t y, uint8_t on);
void video_draw_hline(uint16_t x0, uint16_t x1, uint8_t y, uint8_t on);

#endif /* VIDEO_H */
