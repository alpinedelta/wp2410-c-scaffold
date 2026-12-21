/*
 * Brother WP-2410 DS / WP-2450 DS Z180 Serial Terminal (TERM.APL)
 *
 * Features:
 *   - Hardware Z180 ASCI0 / ASCI1 UART (600..38400 baud, 8N1, 0.00% error on 12.288 MHz XTAL)
 *   - 91x14 scrollable viewport + inverted bold Row 0 status/menu bar
 *   - Fast Z180 DMA1 viewport scrolling with inline RX polling (256-byte ring buffer)
 *   - Visible block cursor + VT100/ANSI escape sequences (CSI H/A/B/C/D/J/K/m bold & reverse)
 *   - VT100 arrow keys, ESC (CANCEL), Ctrl (CODE), FILE/F12 or Ctrl+] command menu
 *   - Clean exit back to Brother OS Main Menu via crt0_coop.s (RST 0x30 A=0x01)
 */

#include "wp2410.h"
#include "video.h"
#include "serial.h"

#define TERM_TOP_ROW    1
#define TERM_BOT_ROW    (TEXT_ROWS - 1)   /* 14 */
#define TERM_ROWS       (TEXT_ROWS - 1)   /* 14 scrollable rows (rows 1..14) */
#define TERM_COLS       TEXT_COLS         /* 91 columns */

#define SCROLL_CHUNK_LINES  4
#define SCROLL_CHUNK_BYTES  (SCREEN_STRIDE * SCROLL_CHUNK_LINES) /* 364 */
static uint8_t scroll_buf[SCROLL_CHUNK_BYTES];

/* Special key return codes from term_kbd_poll() */
#define KEY_NONE        0x00
#define KEY_MENU        0x80
#define KEY_UP          0x81
#define KEY_DOWN        0x82
#define KEY_RIGHT       0x83
#define KEY_LEFT        0x84

/* Brother 9x8 keyboard matrix scancodes */
#define SC_CAPS         0x30  /* Y6 b0 */
#define SC_SHIFT        0x38  /* Y7 b0 */
#define SC_CODE         0x43  /* Y8 b3 (CODE / MAME Left Ctrl) */
#define SC_FILE         0x46  /* Y8 b6 (FILE / MAME F12) */
#define SC_UP           0x18  /* Y3 b0 */
#define SC_DOWN         0x42  /* Y8 b2 */
#define SC_LEFT         0x41  /* Y8 b1 */
#define SC_RIGHT        0x08  /* Y1 b0 */
#define SC_NO_EVENT     0xFF

#define MOD_SHIFT       0x01
#define MOD_CTRL        0x02
#define MOD_CAPS        0x04

static uint8_t kb_state[9];
static uint8_t kb_mods;

static const uint8_t key_normal[72] = {
    0,   'm', ',', 0,   'o', '0', '-', 'p',   /* 0x00..0x07 */
    0,   'b', 'n', 0,   'u', 'j', '9', 'i',   /* 0x08..0x0F (0x08=RIGHT) */
    0,   'g', 'v', 0,   'h', '7', '8', 'y',   /* 0x10..0x17 */
    0,   'c', 'f', 0,   't', '6', '5', 'r',   /* 0x18..0x1F (0x18=UP) */
    '\t','d', 'x', 0,   'e', '3', '4', 'w',   /* 0x20..0x27 */
    0,   '.', '/','\'', 'k', 'l', '=', '`',   /* 0x28..0x2F (0x2F=A0) */
    0,   'a', 's', 0,   'z', '2', '1', 'q',   /* 0x30..0x37 (0x30=CAPS) */
    0,   0,   0,   ' ', '\b',0x1B,0,   '\r',  /* 0x38..0x3F (0x3C=BS, 0x3D=CANCEL->ESC) */
    0,   0,   0,   0,   '[', ';', 0,   ']'    /* 0x40..0x47 (0x41=LEFT,0x42=DOWN,0x43=CODE,0x46=FILE) */
};

static const uint8_t key_shifted[72] = {
    0,   'M', '<', 0,   'O', ')', '_', 'P',   /* 0x00..0x07 */
    0,   'B', 'N', 0,   'U', 'J', '(', 'I',   /* 0x08..0x0F */
    0,   'G', 'V', 0,   'H', '&', '*', 'Y',   /* 0x10..0x17 */
    0,   'C', 'F', 0,   'T', '^', '%', 'R',   /* 0x18..0x1F */
    '\t','D', 'X', 0,   'E', '#', '$', 'W',   /* 0x20..0x27 */
    0,   '>', '?', '"', 'K', 'L', '+', '~',   /* 0x28..0x2F */
    0,   'A', 'S', 0,   'Z', '@', '!', 'Q',   /* 0x30..0x37 */
    0,   0,   0,   ' ', '\b',0x1B,0,   '\r',  /* 0x38..0x3F */
    0,   0,   0,   0,   '{', ':', 0,   '}'    /* 0x40..0x47 */
};

/* Terminal state */
static uint8_t term_col;
static uint8_t term_row;   /* 1..14 */
static uint8_t attr_bold;
static uint8_t attr_inv;
static uint8_t cursor_shown;

/* User-toggleable options */
static uint8_t opt_echo;      /* 0 = remote echo (default), 1 = local echo */
static uint8_t opt_add_lf;    /* 0 = CR sends CR, 1 = CR sends CRLF */
static uint8_t opt_rx_crlf;   /* 1 = RX LF also performs CR (default ON for Unix shells) */

/* VT100/ANSI escape parser state */
#define ESC_NONE    0
#define ESC_GOT_ESC 1
#define ESC_CSI     2
#define ESC_CHARSET 3

static uint8_t esc_state;
static uint8_t csi_params[4];
static uint8_t csi_count;
static uint8_t csi_has_digit;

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

/* -------------------------------------------------------------------------
 * Keyboard matrix scanner (non-blocking, with serial RX polling)
 * ------------------------------------------------------------------------- */
static uint8_t scan_raw_key(void)
{
    uint8_t row;

    for (row = 0; row < 9; row++) {
        volatile uint8_t settle;
        uint8_t state;
        uint8_t changed;
        uint8_t bit;
        uint8_t mask;

        PORT_KB = row;
        for (settle = 0; settle < 4; settle++) {
        }

        state = (uint8_t)~PORT_KB;
        changed = state ^ kb_state[row];
        if (!changed) {
            continue;
        }

        mask = 1;
        for (bit = 0; bit < 8; bit++) {
            if (changed & mask) {
                uint8_t keyup = (kb_state[row] & mask) ? 0x80 : 0x00;
                kb_state[row] ^= mask;
                return (uint8_t)((row << 3) | bit | keyup);
            }
            mask <<= 1;
        }
    }

    return SC_NO_EVENT;
}

static uint8_t term_kbd_poll(void)
{
    uint8_t raw = scan_raw_key();
    uint8_t code;
    uint8_t keyup;
    uint8_t ch;

    if (raw == SC_NO_EVENT) {
        return KEY_NONE;
    }

    code = raw & 0x7F;
    keyup = raw & 0x80;

    if (code == SC_SHIFT) {
        if (keyup) kb_mods &= (uint8_t)~MOD_SHIFT;
        else       kb_mods |= MOD_SHIFT;
        return KEY_NONE;
    }

    if (code == SC_CODE) {
        if (keyup) kb_mods &= (uint8_t)~MOD_CTRL;
        else       kb_mods |= MOD_CTRL;
        return KEY_NONE;
    }

    if (keyup) {
        return KEY_NONE;
    }

    if (code == SC_CAPS) {
        kb_mods ^= MOD_CAPS;
        return KEY_NONE;
    }

    if (code == SC_FILE) return KEY_MENU;
    if (code == SC_UP)   return KEY_UP;
    if (code == SC_DOWN) return KEY_DOWN;
    if (code == SC_LEFT) return KEY_LEFT;
    if (code == SC_RIGHT) return KEY_RIGHT;

    if (code >= 72) {
        return KEY_NONE;
    }

    ch = (kb_mods & MOD_SHIFT) ? key_shifted[code] : key_normal[code];
    if (!ch) {
        return KEY_NONE;
    }

    if (kb_mods & MOD_CTRL) {
        if (ch >= '@' && ch <= '_') {
            ch = (uint8_t)(ch - '@');
        } else if (ch >= 'a' && ch <= 'z') {
            ch = (uint8_t)(ch - 'a' + 1);
        } else {
            ch &= 0x1F;
        }
        return ch;
    }

    if (kb_mods & MOD_CAPS) {
        if (ch >= 'a' && ch <= 'z') {
            ch = (uint8_t)(ch - 32);
        } else if (ch >= 'A' && ch <= 'Z') {
            ch = (uint8_t)(ch + 32);
        }
    }

    return ch;
}

/* -------------------------------------------------------------------------
 * Viewport rendering, DMA1 scroll (with RX polling), and XOR block cursor
 * ------------------------------------------------------------------------- */
static void term_cursor_xor(void)
{
    uint16_t addr;
    uint8_t y;

    if (term_col >= TERM_COLS || term_row < TERM_TOP_ROW || term_row > TERM_BOT_ROW) {
        return;
    }

    addr = (uint16_t)term_row * (SCREEN_STRIDE * CHAR_CELL_HEIGHT) + term_col;
    for (y = 0; y < 16; y++) {
        uint8_t v = video_read_byte(addr);
        video_write_byte(addr, (uint8_t)(v ^ 0xFF));
        addr += SCREEN_STRIDE;
    }
}

static void term_cursor_hide(void)
{
    if (cursor_shown) {
        term_cursor_xor();
        cursor_shown = 0;
    }
}

static void term_cursor_show(void)
{
    if (!cursor_shown) {
        term_cursor_xor();
        cursor_shown = 1;
    }
}

static void term_clear_row(uint8_t row)
{
    uint16_t addr = (uint16_t)row * (SCREEN_STRIDE * CHAR_CELL_HEIGHT);
    uint16_t end = addr + (SCREEN_STRIDE * CHAR_CELL_HEIGHT);
    uint16_t i;

    for (i = 0; i < SCROLL_CHUNK_BYTES; i++) {
        scroll_buf[i] = 0;
    }
    while (addr < end) {
        serial_poll_rx();
        video_dma_write(addr, scroll_buf, SCROLL_CHUNK_BYTES);
        addr += SCROLL_CHUNK_BYTES;
    }
}

static void term_clear_viewport(void)
{
    uint16_t addr = SCREEN_STRIDE * CHAR_CELL_HEIGHT; /* Row 1 start */
    uint16_t i;

    term_cursor_hide();

    for (i = 0; i < SCROLL_CHUNK_BYTES; i++) {
        scroll_buf[i] = 0;
    }
    while (addr < SCREEN_VRAM_BYTES) {
        serial_poll_rx();
        video_dma_write(addr, scroll_buf, SCROLL_CHUNK_BYTES);
        addr += SCROLL_CHUNK_BYTES;
    }

    term_col = 0;
    term_row = TERM_TOP_ROW;
    attr_bold = 0;
    attr_inv = 0;
}

static void term_scroll_up(void)
{
    uint16_t dst = SCREEN_STRIDE * CHAR_CELL_HEIGHT;      /* Row 1 */
    uint16_t src = SCREEN_STRIDE * CHAR_CELL_HEIGHT * 2;  /* Row 2 */
    uint16_t i;

    /* Move rows 2..14 up into rows 1..13, polling RX between every 4-line DMA chunk */
    while (src < SCREEN_VRAM_BYTES) {
        serial_poll_rx();
        video_dma_read(src, scroll_buf, SCROLL_CHUNK_BYTES);
        serial_poll_rx();
        video_dma_write(dst, scroll_buf, SCROLL_CHUNK_BYTES);
        src += SCROLL_CHUNK_BYTES;
        dst += SCROLL_CHUNK_BYTES;
    }

    /* Clear bottom row (row 14) */
    for (i = 0; i < SCROLL_CHUNK_BYTES; i++) {
        scroll_buf[i] = 0;
    }
    while (dst < SCREEN_VRAM_BYTES) {
        serial_poll_rx();
        video_dma_write(dst, scroll_buf, SCROLL_CHUNK_BYTES);
        dst += SCROLL_CHUNK_BYTES;
    }
}

static void draw_bar_str(uint8_t *col, const char *s)
{
    while (*s && *col < TERM_COLS) {
        video_draw_char_at(*col, 0, *s++, 1, 1);
        (*col)++;
    }
}

static void draw_status_bar(void)
{
    uint8_t col = 0;

    draw_bar_str(&col, " WP-2410 TERM | ");
    draw_bar_str(&col, (serial_get_port() == SERIAL_PORT_ASCI0) ? "ASCI0 " : "ASCI1 ");
    draw_bar_str(&col, serial_baud_name(serial_get_baud()));
    draw_bar_str(&col, " 8N1 | Echo:");
    draw_bar_str(&col, opt_echo ? "ON " : "OFF");
    draw_bar_str(&col, " | TX:");
    draw_bar_str(&col, opt_add_lf ? "CRLF" : "CR  ");
    if (serial_get_err_count() > 0) {
        draw_bar_str(&col, " | ERR!");
    }
    draw_bar_str(&col, " | FILE/^]:Menu ");

    while (col < TERM_COLS) {
        video_draw_char_at(col++, 0, ' ', 1, 1);
    }
}

static void draw_menu_bar(void)
{
    uint8_t col = 0;
    draw_bar_str(&col, " MENU: [B]aud [P]ort [E]cho [L]F/CR [C]lear [T]estTX [Q]uit [ESC]Resume ");
    while (col < TERM_COLS) {
        video_draw_char_at(col++, 0, ' ', 1, 1);
    }
}

/* -------------------------------------------------------------------------
 * VT100 / ANSI Terminal Output Engine
 * ------------------------------------------------------------------------- */
static void term_linefeed(void)
{
    if (term_row < TERM_BOT_ROW) {
        term_row++;
    } else {
        term_scroll_up();
    }
}

static void term_clear_eol(void)
{
    uint8_t c;
    for (c = term_col; c < TERM_COLS; c++) {
        serial_poll_rx();
        video_draw_char_at(c, term_row, ' ', 0, 0);
    }
}

static void term_handle_csi(uint8_t cmd)
{
    uint8_t p0 = (csi_count >= 1) ? csi_params[0] : 0;
    uint8_t p1 = (csi_count >= 2) ? csi_params[1] : 0;
    uint8_t n;
    uint8_t i;

    switch (cmd) {
    case 'H':
    case 'f':
        /* Cursor Position: 1-based row, col within viewport */
        if (p0 == 0) p0 = 1;
        if (p1 == 0) p1 = 1;
        if (p0 > TERM_ROWS) p0 = TERM_ROWS;
        if (p1 > TERM_COLS) p1 = TERM_COLS;
        term_row = (uint8_t)(TERM_TOP_ROW + p0 - 1);
        term_col = (uint8_t)(p1 - 1);
        break;

    case 'A': /* Cursor Up */
        n = p0 ? p0 : 1;
        if (term_row > TERM_TOP_ROW + n) term_row -= n;
        else term_row = TERM_TOP_ROW;
        break;

    case 'B': /* Cursor Down */
        n = p0 ? p0 : 1;
        if ((uint16_t)term_row + n <= TERM_BOT_ROW) term_row += n;
        else term_row = TERM_BOT_ROW;
        break;

    case 'C': /* Cursor Right */
        n = p0 ? p0 : 1;
        if ((uint16_t)term_col + n < TERM_COLS) term_col += n;
        else term_col = TERM_COLS - 1;
        break;

    case 'D': /* Cursor Left */
        n = p0 ? p0 : 1;
        if (term_col > n) term_col -= n;
        else term_col = 0;
        break;

    case 'J': /* Erase Display */
        if (p0 == 2 || p0 == 3) {
            term_clear_viewport();
        } else if (p0 == 0) {
            term_clear_eol();
            for (i = (uint8_t)(term_row + 1); i <= TERM_BOT_ROW; i++) {
                term_clear_row(i);
            }
        }
        break;

    case 'K': /* Erase Line */
        if (p0 == 0) {
            term_clear_eol();
        } else if (p0 == 2) {
            term_clear_row(term_row);
        }
        break;

    case 'm': /* SGR (Bold / Reverse / Reset) */
        if (csi_count == 0) {
            attr_bold = 0;
            attr_inv = 0;
        } else {
            for (i = 0; i < csi_count; i++) {
                uint8_t v = csi_params[i];
                if (v == 0) {
                    attr_bold = 0;
                    attr_inv = 0;
                } else if (v == 1) {
                    attr_bold = 1;
                } else if (v == 7) {
                    attr_inv = 1;
                } else if (v == 22) {
                    attr_bold = 0;
                } else if (v == 27) {
                    attr_inv = 0;
                }
            }
        }
        break;

    default:
        break;
    }
}

static void term_process_byte(uint8_t b)
{
    if (esc_state == ESC_GOT_ESC) {
        if (b == '[') {
            esc_state = ESC_CSI;
            csi_count = 0;
            csi_has_digit = 0;
            csi_params[0] = 0;
            csi_params[1] = 0;
            csi_params[2] = 0;
            csi_params[3] = 0;
            return;
        }
        if (b == '(' || b == ')') {
            esc_state = ESC_CHARSET;
            return;
        }
        esc_state = ESC_NONE;
        return;
    }

    if (esc_state == ESC_CHARSET) {
        esc_state = ESC_NONE;
        return;
    }

    if (esc_state == ESC_CSI) {
        if (b >= '0' && b <= '9') {
            if (csi_count < 4) {
                if (!csi_has_digit) {
                    csi_params[csi_count] = 0;
                    csi_has_digit = 1;
                }
                csi_params[csi_count] = (uint8_t)(csi_params[csi_count] * 10 + (b - '0'));
            }
            return;
        }
        if (b == ';') {
            if (csi_count < 4) {
                if (!csi_has_digit) {
                    csi_params[csi_count] = 0;
                }
                csi_count++;
                csi_has_digit = 0;
                if (csi_count < 4) {
                    csi_params[csi_count] = 0;
                }
            }
            return;
        }
        if (b == '?' || b == '>') {
            /* Private mode prefix (e.g. \x1b[?25h); keep reading until command byte */
            return;
        }
        if (csi_has_digit && csi_count < 4) {
            csi_count++;
        }
        esc_state = ESC_NONE;
        if (b >= 0x40 && b <= 0x7E) {
            term_handle_csi(b);
        }
        return;
    }

    /* Normal character processing */
    if (b == 0x1B) {
        esc_state = ESC_GOT_ESC;
        return;
    }
    if (b == '\r') {
        term_col = 0;
        return;
    }
    if (b == '\n') {
        if (opt_rx_crlf) {
            term_col = 0;
        }
        term_linefeed();
        return;
    }
    if (b == '\b' || b == 0x7F) {
        if (term_col > 0) {
            term_col--;
        }
        return;
    }
    if (b == '\t') {
        uint8_t next = (uint8_t)((term_col + 8) & (uint8_t)~7);
        if (next >= TERM_COLS) {
            term_col = TERM_COLS - 1;
        } else {
            term_col = next;
        }
        return;
    }
    if (b == 0x0C) {
        term_clear_viewport();
        return;
    }
    if (b < 0x20 || b > 0x7E) {
        return;
    }

    video_draw_char_at(term_col, term_row, (char)b, attr_bold, attr_inv);
    term_col++;
    if (term_col >= TERM_COLS) {
        term_col = 0;
        term_linefeed();
    }
}

static void term_puts_local(const char *s)
{
    term_cursor_hide();
    while (*s) {
        term_process_byte((uint8_t)*s++);
    }
    term_cursor_show();
}

/* -------------------------------------------------------------------------
 * Interactive Command Menu (FILE / F12 or Ctrl+])
 * Returns 1 if user chose Quit, 0 otherwise.
 * ------------------------------------------------------------------------- */
static uint8_t run_menu(void)
{
    uint8_t k;

    draw_menu_bar();

    for (;;) {
        serial_poll_rx();
        k = term_kbd_poll();
        if (k == KEY_NONE) {
            continue;
        }

        if (k == 'q' || k == 'Q') {
            return 1;
        }
        if (k == 'b' || k == 'B') {
            uint8_t nb = (uint8_t)(serial_get_baud() + 1);
            if (nb >= SERIAL_BAUD_COUNT) nb = 0;
            serial_init(serial_get_port(), nb);
            break;
        }
        if (k == 'p' || k == 'P') {
            uint8_t np = (serial_get_port() == SERIAL_PORT_ASCI0)
                         ? SERIAL_PORT_ASCI1 : SERIAL_PORT_ASCI0;
            serial_init(np, serial_get_baud());
            break;
        }
        if (k == 'e' || k == 'E') {
            opt_echo ^= 1;
            break;
        }
        if (k == 'l' || k == 'L') {
            opt_add_lf ^= 1;
            break;
        }
        if (k == 'c' || k == 'C') {
            serial_clear_err_count();
            term_clear_viewport();
            term_cursor_show();
            break;
        }
        if (k == 't' || k == 'T') {
            const char *msg = "Hello from Brother WP-2410 DS Z180 UART!\r\n";
            serial_puts(msg);
            if (opt_echo) {
                term_puts_local(msg);
            }
            break;
        }
        if (k == 0x1D) {
            /* Send literal Ctrl+] */
            serial_putc(0x1D);
            break;
        }
        /* ESC / FILE / any other key: resume */
        break;
    }

    draw_status_bar();
    return 0;
}

static void tx_char(uint8_t c)
{
    serial_putc(c);
    if (opt_echo) {
        term_cursor_hide();
        term_process_byte(c);
        if (c == '\r') {
            term_process_byte('\n');
        }
        term_cursor_show();
    }
    if (c == '\r' && opt_add_lf) {
        serial_putc('\n');
    }
}

void main(void)
{
    uint16_t last_err = 0;

    /*
     * Disable Brother OS interrupts while we directly drive the CRT, keyboard
     * matrix, and Z180 UART; re-enabled cleanly on exit back to crt0_coop.s.
     */
    irq_off();

    opt_echo = 0;
    opt_add_lf = 0;
    opt_rx_crlf = 1;
    esc_state = ESC_NONE;
    cursor_shown = 0;

    video_clear();
    /* Park Brother hardware cursor off-screen so it never overlaps Row 0 col 0 */
    PORT_VIDEO_CURSOR_LO = 0xFF;
    PORT_VIDEO_CURSOR_HI = 0x7F;
    serial_init(SERIAL_PORT_ASCI0, SERIAL_BAUD_9600);

    term_col = 0;
    term_row = TERM_TOP_ROW;
    attr_bold = 0;
    attr_inv = 0;

    draw_status_bar();

    term_puts_local("Brother WP-2410 DS / WP-2450 DS Z180 Serial Terminal\r\n");
    term_puts_local("Ready on ASCI0 @ 9600 8N1. Press FILE (F12) or Ctrl+] for menu.\r\n\r\n");

    for (;;) {
        uint8_t k;

        /* 1. Drain any buffered RX bytes to screen */
        if (serial_rx_ready()) {
            term_cursor_hide();
            while (serial_rx_ready()) {
                term_process_byte(serial_getc());
            }
            term_cursor_show();

            if (serial_get_err_count() != last_err) {
                last_err = serial_get_err_count();
                draw_status_bar();
            }
        }

        /* 2. Poll keyboard and transmit */
        k = term_kbd_poll();
        if (k == KEY_NONE) {
            continue;
        }

        if (k == KEY_MENU || k == 0x1D) {
            if (run_menu()) {
                break;
            }
            continue;
        }

        if (k == KEY_UP) {
            serial_puts("\x1b[A");
        } else if (k == KEY_DOWN) {
            serial_puts("\x1b[B");
        } else if (k == KEY_RIGHT) {
            serial_puts("\x1b[C");
        } else if (k == KEY_LEFT) {
            serial_puts("\x1b[D");
        } else {
            tx_char(k);
        }
    }

    video_clear();
    irq_on();
}
