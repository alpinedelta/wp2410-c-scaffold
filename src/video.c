#include "video.h"
#include "wp2410.h"

static uint8_t cursor_col;
static uint8_t cursor_row;
static uint8_t text_invert;
static uint8_t text_bold;

/* 4-scanline DMA bounce buffer (4 * 91 = 364 bytes) for fast DMA scrolling. */
#define DMA_CHUNK_LINES  4
#define DMA_CHUNK_BYTES  (SCREEN_STRIDE * DMA_CHUNK_LINES)
static uint8_t dma_buf[DMA_CHUNK_BYTES];

static inline void video_set_addr(uint16_t addr)
{
    PORT_VIDEO_ADDR_LO = (uint8_t)(addr & 0xFF);
    PORT_VIDEO_ADDR_HI = (uint8_t)(addr >> 8);
    __asm
        nop
    __endasm;
}

void video_write_byte(uint16_t addr, uint8_t value)
{
    video_set_addr(addr);
    PORT_VIDEO_DATA_W = value;
}

uint8_t video_read_byte(uint16_t addr)
{
    video_set_addr(addr);
    return PORT_VIDEO_DATA_R;
}

void video_dma_write(uint16_t vram_addr, const uint8_t *src, uint16_t len)
{
    uint16_t p = (uint16_t)src;

    PORT_VIDEO_ADDR_LO = (uint8_t)(vram_addr & 0xFF);
    PORT_VIDEO_ADDR_HI = (uint8_t)(vram_addr >> 8);

    Z180_MAR1L = (uint8_t)(p & 0xFF);
    Z180_MAR1H = (uint8_t)(p >> 8);
    Z180_MAR1B = WP2410_DRAM_BANK;
    Z180_IAR1L = 0x72; /* PORT_VIDEO_DATA_W */
    Z180_IAR1H = 0x00;
    Z180_BCR1L = (uint8_t)(len & 0xFF);
    Z180_BCR1H = (uint8_t)(len >> 8);

    Z180_DCNTL = 0x44; /* 1 mem wait, 0 I/O wait, memory -> I/O */
    Z180_DSTAT = 0x90; /* DE1 enable, DWE0 disable */
    while (Z180_DSTAT & 0x80) {
    }
}

void video_dma_read(uint16_t vram_addr, uint8_t *dst, uint16_t len)
{
    uint16_t p = (uint16_t)dst;

    PORT_VIDEO_ADDR_LO = (uint8_t)(vram_addr & 0xFF);
    PORT_VIDEO_ADDR_HI = (uint8_t)(vram_addr >> 8);

    Z180_MAR1L = (uint8_t)(p & 0xFF);
    Z180_MAR1H = (uint8_t)(p >> 8);
    Z180_MAR1B = WP2410_DRAM_BANK;
    Z180_IAR1L = 0x73; /* PORT_VIDEO_DATA_R */
    Z180_IAR1H = 0x00;
    Z180_BCR1L = (uint8_t)(len & 0xFF);
    Z180_BCR1H = (uint8_t)(len >> 8);

    Z180_DCNTL = 0x46; /* 1 mem wait, 0 I/O wait, I/O -> memory */
    Z180_DSTAT = 0x90; /* DE1 enable, DWE0 disable */
    while (Z180_DSTAT & 0x80) {
    }
}

void video_clear(void)
{
    uint16_t i;

    /* Leave PORT_VIDEO_CTRL in the Brother OS's active display state (just like cpmish). */
    PORT_VIDEO_CURSOR_LO = 0;
    PORT_VIDEO_CURSOR_HI = 0;

    /* Zero our DMA buffer once, then blast 60 chunks (240 / 4 = 60) via DMA1 */
    for (i = 0; i < DMA_CHUNK_BYTES; i++) {
        dma_buf[i] = 0;
    }
    for (i = 0; i < SCREEN_VRAM_BYTES; i += DMA_CHUNK_BYTES) {
        video_dma_write(i, dma_buf, DMA_CHUNK_BYTES);
    }

    cursor_col = 0;
    cursor_row = 0;
    text_invert = 0;
    text_bold = 0;
}

void video_set_cursor(uint8_t col, uint8_t row)
{
    if (col < TEXT_COLS) {
        cursor_col = col;
    }
    if (row < TEXT_ROWS) {
        cursor_row = row;
    }
}

void video_set_invert(uint8_t invert)
{
    text_invert = invert ? 1 : 0;
}

void video_set_bold(uint8_t bold)
{
    text_bold = bold ? 1 : 0;
}

void video_draw_char_at(uint8_t col, uint8_t row, char ch, uint8_t bold, uint8_t invert)
{
    uint16_t addr;
    const uint8_t *glyph;
    uint8_t xor_mask;
    uint8_t y;

    if (col >= TEXT_COLS || row >= TEXT_ROWS) {
        return;
    }

    if ((uint8_t)ch < 32 || (uint8_t)ch > 126) {
        ch = ' ';
    }

    /* Cell top-left VRAM byte offset = row * (16 * 91) + col */
    addr = (uint16_t)row * (SCREEN_STRIDE * CHAR_CELL_HEIGHT) + col;
    glyph = (bold ? font_brother_bold : font_brother_normal)
            + (uint16_t)((uint8_t)ch - 32) * 16;
    xor_mask = invert ? 0xFF : 0x00;

    for (y = 0; y < 16; y++) {
        video_write_byte(addr, glyph[y] ^ xor_mask);
        addr += SCREEN_STRIDE;
    }
}

void video_scroll_up(void)
{
    uint16_t src = SCREEN_STRIDE * CHAR_CELL_HEIGHT;
    uint16_t dst = 0;
    uint16_t i;

    /* Move (TEXT_ROWS - 1) text rows (14 * 16 = 224 lines) up via DMA1 */
    while (src < SCREEN_VRAM_BYTES) {
        video_dma_read(src, dma_buf, DMA_CHUNK_BYTES);
        video_dma_write(dst, dma_buf, DMA_CHUNK_BYTES);
        src += DMA_CHUNK_BYTES;
        dst += DMA_CHUNK_BYTES;
    }

    /* Clear bottom text row (16 scanlines = 4 chunks of 4 lines) */
    for (i = 0; i < DMA_CHUNK_BYTES; i++) {
        dma_buf[i] = 0;
    }
    while (dst < SCREEN_VRAM_BYTES) {
        video_dma_write(dst, dma_buf, DMA_CHUNK_BYTES);
        dst += DMA_CHUNK_BYTES;
    }
}

static void video_newline(void)
{
    cursor_col = 0;
    cursor_row++;
    if (cursor_row >= TEXT_ROWS) {
        video_scroll_up();
        cursor_row = TEXT_ROWS - 1;
    }
}

void video_putc(char c)
{
    if (c == '\r') {
        cursor_col = 0;
        return;
    }
    if (c == '\n') {
        video_newline();
        return;
    }
    if (c == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
            video_draw_char_at(cursor_col, cursor_row, ' ', text_bold, text_invert);
        }
        return;
    }
    if (c == '\t') {
        uint8_t spaces = 4 - (cursor_col & 3);
        while (spaces--) {
            video_putc(' ');
        }
        return;
    }

    video_draw_char_at(cursor_col, cursor_row, c, text_bold, text_invert);
    cursor_col++;
    if (cursor_col >= TEXT_COLS) {
        video_newline();
    }
}

void video_puts(const char *s)
{
    while (*s) {
        video_putc(*s++);
    }
}

static void put_nibble(uint8_t n)
{
    n &= 0x0F;
    video_putc((char)(n < 10 ? ('0' + n) : ('A' + n - 10)));
}

void video_put_hex8(uint8_t v)
{
    put_nibble(v >> 4);
    put_nibble(v);
}

void video_put_hex16(uint16_t v)
{
    video_put_hex8((uint8_t)(v >> 8));
    video_put_hex8((uint8_t)(v & 0xFF));
}

void video_set_pixel(uint16_t x, uint8_t y, uint8_t on)
{
    uint16_t addr;
    uint8_t mask;
    uint8_t val;

    if (x >= SCREEN_PIXEL_WIDTH || y >= SCREEN_PIXEL_HEIGHT) {
        return;
    }

    addr = (uint16_t)y * SCREEN_STRIDE + (x >> 3);
    mask = (uint8_t)(0x80 >> (x & 7));
    val = video_read_byte(addr);
    if (on) {
        val |= mask;
    } else {
        val &= (uint8_t)~mask;
    }
    video_write_byte(addr, val);
}

void video_draw_hline(uint16_t x0, uint16_t x1, uint8_t y, uint8_t on)
{
    uint16_t x;
    if (y >= SCREEN_PIXEL_HEIGHT || x0 > x1) {
        return;
    }
    if (x1 >= SCREEN_PIXEL_WIDTH) {
        x1 = SCREEN_PIXEL_WIDTH - 1;
    }
    for (x = x0; x <= x1; x++) {
        video_set_pixel(x, y, on);
    }
}
