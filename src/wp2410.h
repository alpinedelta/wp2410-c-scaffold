#ifndef WP2410_H
#define WP2410_H

#include <stdint.h>

/* Emit Z180 IN0 / OUT0 instructions for 8-bit __sfr port accesses. */
#pragma portmode z180

/* -------------------------------------------------------------------------
 * Brother WP-2410 DS I/O ports
 * ------------------------------------------------------------------------- */

/* Video controller: 728x240 1-bit monochrome bitmap (stride 91 = 0x5B) */
__sfr __at (0x70) PORT_VIDEO_ADDR_LO;
__sfr __at (0x71) PORT_VIDEO_ADDR_HI;
__sfr __at (0x72) PORT_VIDEO_DATA_W;
__sfr __at (0x73) PORT_VIDEO_DATA_R;
__sfr __at (0x74) PORT_VIDEO_CTRL;      /* b7=cursor, b4-5=mode, b2-3=VRAM ctrl, b1=invert */
__sfr __at (0x75) PORT_VIDEO_CURSOR_LO;
__sfr __at (0x76) PORT_VIDEO_CURSOR_HI;

/* Floppy controller (HD63266 / uPD765 compatible, 720kB MFM DOS floppies) */
__sfr __at (0x78) PORT_FDC_STATUS;      /* write 0xE1 = motor on, 0xD1 = off */
__sfr __at (0x79) PORT_FDC_DATA;
__sfr __at (0x7a) PORT_FDC_SR2;         /* bit 6 (0x40) = IRQ/completion */

/* Keyboard matrix & ROM bank register */
__sfr __at (0xb8) PORT_KB;              /* 9x8 keyboard matrix */
__sfr __at (0xe0) PORT_ROM_BANK;        /* 0x06 = ROM 0x40000..0x5FFFF, 0x07 = 0x60000..0x7FFFF in phys 0x40000..0x5FFFF */

/* Z180 internal ASCI0 / ASCI1 UARTs (phi = 6.144 MHz from 12.288 MHz XTAL) */
__sfr __at (0x00) Z180_CNTLA0;
__sfr __at (0x01) Z180_CNTLA1;
__sfr __at (0x02) Z180_CNTLB0;
__sfr __at (0x03) Z180_CNTLB1;
__sfr __at (0x04) Z180_STAT0;
__sfr __at (0x05) Z180_STAT1;
__sfr __at (0x06) Z180_TDR0;
__sfr __at (0x07) Z180_TDR1;
__sfr __at (0x08) Z180_RDR0;
__sfr __at (0x09) Z180_RDR1;

/* Z180 internal DMA Channel 0 (memory-to-memory physical address copy) */
__sfr __at (0x20) Z180_SAR0L;
__sfr __at (0x21) Z180_SAR0H;
__sfr __at (0x22) Z180_SAR0B;
__sfr __at (0x23) Z180_DAR0L;
__sfr __at (0x24) Z180_DAR0H;
__sfr __at (0x25) Z180_DAR0B;
__sfr __at (0x26) Z180_BCR0L;
__sfr __at (0x27) Z180_BCR0H;

/* Z180 internal DMA Channel 1 (used for fast VRAM transfers) */
__sfr __at (0x28) Z180_MAR1L;
__sfr __at (0x29) Z180_MAR1H;
__sfr __at (0x2a) Z180_MAR1B;
__sfr __at (0x2b) Z180_IAR1L;
__sfr __at (0x2c) Z180_IAR1H;
__sfr __at (0x2e) Z180_BCR1L;
__sfr __at (0x2f) Z180_BCR1H;
__sfr __at (0x30) Z180_DSTAT;
__sfr __at (0x31) Z180_DMODE;
__sfr __at (0x32) Z180_DCNTL;

/* Z180 MMU registers */
__sfr __at (0x38) Z180_CBR;
__sfr __at (0x39) Z180_BBR;
__sfr __at (0x3a) Z180_CBAR;

/* Physical bank nibble for DRAM (0x60000..0x6FFFF) */
#define WP2410_DRAM_BANK     0x06

/* -------------------------------------------------------------------------
 * Display geometry (728x240 monochrome CRT)
 * ------------------------------------------------------------------------- */
#define SCREEN_PIXEL_WIDTH   728
#define SCREEN_PIXEL_HEIGHT  240
#define SCREEN_STRIDE        91     /* 728 / 8 bytes per scanline (0x5B) */
#define SCREEN_VRAM_BYTES    (SCREEN_STRIDE * SCREEN_PIXEL_HEIGHT) /* 21840 */

/* Native Brother 8x16 text grid: 91 x 15 (15 * 16 = 240 exact scanlines) */
#define CHAR_CELL_HEIGHT     16
#define TEXT_COLS            91     /* 728 / 8 */
#define TEXT_ROWS            15     /* 240 / 16 */

#endif /* WP2410_H */
