/*
 * Brother WP-2410 DS Software ROM Dumper (ROMDUMP.APL)
 *
 * Reads all 512 kB of the WP-2410 DS mask ROM (physical 0x00000..0x7FFFF)
 * via Z180 DMA Channel 0 at native bus timing, computes an IEEE CRC-32,
 * and writes WP2410DS.BIN directly onto a Brother-formatted 720 kB floppy
 * using Brother OS RST 0x28 file calls.
 */

#include "wp2410.h"
#include "video.h"
#include "keyboard.h"
#include "bos.h"

#define CHUNK_SIZE   4096U
#define TOTAL_BANKS  8U      /* 8 x 64 kB = 512 kB */
#define CHUNKS_BANK  16U     /* 16 x 4 kB = 64 kB */

static uint8_t chunk_buf[CHUNK_SIZE];

/* 16-entry reflected IEEE 802.3 CRC-32 table (poly 0xEDB88320). */
static const uint32_t crc32_nib[16] = {
    0x00000000UL, 0x1DB71064UL, 0x3B6E20C8UL, 0x26D930ACUL,
    0x76DC4190UL, 0x6B6B51F4UL, 0x4DB26158UL, 0x5005713CUL,
    0xEDB88320UL, 0xF00F9344UL, 0xD6D6A3E8UL, 0xCB61B38CUL,
    0x9B64C2B0UL, 0x86D3D2D4UL, 0xA00AE278UL, 0xBDBDF21CUL
};

static inline void irq_off(void)
{
    __asm
        di
    __endasm;
}

static inline void irq_on(void)
{
    __asm
        ei
    __endasm;
}

static void safe_puts(const char *s)
{
    irq_off();
    video_puts(s);
    irq_on();
}

static void safe_putc(char c)
{
    irq_off();
    video_putc(c);
    irq_on();
}

static void safe_hex8(uint8_t v)
{
    irq_off();
    video_put_hex8(v);
    irq_on();
}

static void safe_hex32(uint32_t v)
{
    irq_off();
    video_put_hex16((uint16_t)(v >> 16));
    video_put_hex16((uint16_t)(v & 0xFFFF));
    irq_on();
}

/*
 * Copy len bytes from logical 512 kB ROM offset (bank 0..7, addr 0..0xFFFF)
 * into DRAM dst via Z180 DMA0.
 *
 * WP-2410 DS physical map (verified from clean ROM 0x00716/0x00726/0x0AB9F):
 *   ROM 0x00000..0x01FFF              -> physical 0x00000..0x01FFF (direct)
 *   ROM 0x02000..0x05FFF (BDOS/16 kB) -> physical 0x72000..0x75FFF (0x02000..0x05FFF is RAM-shadowed!)
 *   ROM 0x06000..0x3FFFF              -> physical 0x06000..0x3FFFF (direct)
 *   ROM 0x40000..0x5FFFF (banks 4..5) -> PORT_ROM_BANK = 0x06, phys 0x40000..0x5FFFF
 *   ROM 0x60000..0x7FFFF (banks 6..7) -> PORT_ROM_BANK = 0x07, phys 0x40000..0x5FFFF
 *   (Physical 0x60000..0x6FFFF is DRAM!)
 */
static void rom_dma_read(uint8_t rom_bank, uint16_t addr, uint8_t *dst, uint16_t len)
{
    uint16_t d = (uint16_t)dst;
    uint8_t phys_bank;

    irq_off();
    if (rom_bank == 0 && addr >= 0x2000U && addr < 0x6000U) {
        phys_bank = 0x07;               /* unshadowed ROM 0x02000..0x05FFF at phys 0x72000..0x75FFF */
    } else if (rom_bank < 4) {
        phys_bank = rom_bank;
    } else if (rom_bank < 6) {
        PORT_ROM_BANK = 0x06;
        phys_bank = rom_bank;           /* 0x04..0x05 */
    } else {
        PORT_ROM_BANK = 0x07;
        phys_bank = (uint8_t)(rom_bank - 2); /* 0x04..0x05 */
    }

    Z180_SAR0L = (uint8_t)(addr & 0xFF);
    Z180_SAR0H = (uint8_t)(addr >> 8);
    Z180_SAR0B = phys_bank;

    Z180_DAR0L = (uint8_t)(d & 0xFF);
    Z180_DAR0H = (uint8_t)(d >> 8);
    Z180_DAR0B = WP2410_DRAM_BANK;

    Z180_BCR0L = (uint8_t)(len & 0xFF);
    Z180_BCR0H = (uint8_t)(len >> 8);

    Z180_DMODE = 0x02; /* mem++ -> mem++, burst */
    Z180_DSTAT = 0x60; /* DE0 enable, DWE1 disable, DWE0 enable */
    while (Z180_DSTAT & 0x40) {
    }

    if (rom_bank >= 6) {
        PORT_ROM_BANK = 0x06;           /* restore default dictionary bank */
    }
    irq_on();
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint16_t len)
{
    uint16_t i;
    for (i = 0; i < len; i++) {
        uint8_t b = data[i];
        crc = crc32_nib[(crc ^ b) & 0x0FU] ^ (crc >> 4);
        crc = crc32_nib[(crc ^ (b >> 4)) & 0x0FU] ^ (crc >> 4);
    }
    return crc;
}

static void set_filename(const char *name)
{
    uint8_t *dst = (uint8_t *)bos_namebuf;
    uint8_t i = 0;
    while (name[i] && i < 12) {
        dst[i] = (uint8_t)name[i];
        i++;
    }
    dst[i] = 0;
}

static char wait_key(void)
{
    char c;
    irq_off();
    c = kbd_getc();
    irq_on();
    return c;
}

static void show_error(const char *step)
{
    safe_puts("\nERROR during ");
    safe_puts(step);
    safe_puts(" (code 0x");
    safe_hex8(bos_code);
    safe_puts(")\n");
}

void main(void)
{
    uint8_t bank;
    uint8_t chunk;
    uint32_t crc = 0xFFFFFFFFUL;
    uint8_t i;
    char c;

    irq_off();
    video_clear();
    video_set_bold(1);
    video_set_invert(1);
    video_puts(" Brother WP-2410 DS Software ROM Dumper (512 kB -> WP2410DS.BIN) ");
    video_set_invert(0);
    video_set_bold(0);
    video_puts("\n\n");
    video_draw_hline(0, SCREEN_PIXEL_WIDTH - 1, 20, 1);

    video_puts("Insert a Brother-formatted 720 kB floppy with at least 512 kB free.\n");
    video_puts("This will create/overwrite WP2410DS.BIN (524,288 bytes) on the disk.\n\n");
    video_puts("Press ENTER to begin, or Q to return to the Brother menu...\n");
    irq_on();

    for (;;) {
        c = wait_key();
        if (c == 'q' || c == 'Q') {
            return;
        }
        if (c == '\r') {
            break;
        }
    }

    /* Quick on-screen sanity check of ROM bytes 0x00000..0x00007 */
    rom_dma_read(0x00, 0x0000, chunk_buf, 16);
    safe_puts("\nROM 0x00000: ");
    for (i = 0; i < 8; i++) {
        safe_hex8(chunk_buf[i]);
        safe_putc(' ');
    }
    safe_puts("\n");

    /* Quick sanity check of unshadowed BDOS ROM at 0x02D38 (phys 0x72D38) */
    rom_dma_read(0x00, 0x2D38, chunk_buf, 16);
    safe_puts("ROM 0x02D38: ");
    for (i = 0; i < 8; i++) {
        uint8_t ch = chunk_buf[i];
        safe_putc((ch >= 32 && ch < 127) ? (char)ch : '.');
    }
    safe_puts("\n");

    /* Quick sanity check of ROM dictionary banner at 0x40200 */
    rom_dma_read(0x04, 0x0200, chunk_buf, 48);
    safe_puts("ROM 0x40200: ");
    for (i = 0; i < 40; i++) {
        uint8_t ch = chunk_buf[i];
        safe_putc((ch >= 32 && ch < 127) ? (char)ch : '.');
    }
    safe_puts("\n\n");

    /* Acquire Brother OS Common-0 filename buffer and mount disk */
    bos_get_namebuf();
    set_filename("WP2410DS.BIN");

    safe_puts("Mounting floppy...");
    bos_mount();
    if (bos_err) {
        show_error("mount");
        goto done_wait;
    }
    safe_puts(" OK\n");

    /* Remove any previous WP2410DS.BIN (ignore error if absent) */
    bos_delete();

    /* Create WP2410DS.BIN (mode=0x02, flags=0x01; fallback 0x00/0x00) */
    safe_puts("Creating WP2410DS.BIN...");
    bos_mode = 0x02;
    bos_flags = 0x01;
    bos_create();
    if (bos_err) {
        bos_mode = 0x00;
        bos_flags = 0x00;
        bos_create();
    }
    if (bos_err) {
        show_error("create");
        bos_finish();
        goto done_wait;
    }
    safe_puts(" OK\nDumping 512 kB (8 banks of 64 kB):\n");

    /* Dump 8 x 64 kB banks in 4 kB chunks */
    for (bank = 0; bank < TOTAL_BANKS; bank++) {
        safe_puts("  Bank ");
        safe_putc((char)('0' + bank));
        safe_puts(" [");
        for (chunk = 0; chunk < CHUNKS_BANK; chunk++) {
            uint16_t rom_off = (uint16_t)chunk * CHUNK_SIZE;

            rom_dma_read(bank, rom_off, chunk_buf, CHUNK_SIZE);
            crc = crc32_update(crc, chunk_buf, CHUNK_SIZE);

            bos_bank = WP2410_DRAM_BANK;
            bos_buf = (uint16_t)chunk_buf;
            bos_len = CHUNK_SIZE;
            bos_write();
            if (bos_err) {
                safe_puts("]\n");
                show_error("write");
                bos_close();
                bos_finish();
                goto done_wait;
            }
            safe_putc('#');
        }
        safe_puts("] OK\n");
    }

    bos_close();
    if (bos_err) {
        show_error("close");
    }
    bos_finish();

    crc ^= 0xFFFFFFFFUL;

    irq_off();
    video_set_bold(1);
    video_puts("\nDONE! Wrote 524,288 bytes to WP2410DS.BIN\n");
    video_puts("CRC-32: 0x");
    video_put_hex16((uint16_t)(crc >> 16));
    video_put_hex16((uint16_t)(crc & 0xFFFF));
    video_puts("\n");
    video_set_bold(0);
    irq_on();

done_wait:
    safe_puts("Press any key to exit to the Brother menu...");
    wait_key();
}
