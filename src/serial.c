/*
 * Brother WP-2410 DS / WP-2450 DS Z180 ASCI0 / ASCI1 UART driver.
 *
 * Uses a 256-byte RX ring buffer fed by serial_poll_rx() (called from the
 * main loop, TX wait loop, and between DMA1 scroll chunks) so incoming data
 * is never dropped during screen scrolling without disturbing Brother OS IM2
 * interrupt vectors.
 */

#include "serial.h"
#include "wp2410.h"

/* CNTLA bits: RE=0x40, TE=0x20, RTS0=0 (active), EFR=0x08, 8N1=0x04 */
#define ASCI_CNTLA_8N1_EFR0   0x64
#define ASCI_CNTLA_8N1_EFR1   0x6C

/* STAT bits */
#define ASCI_STAT_RDRF        0x80
#define ASCI_STAT_ERR_MASK    0x70  /* OVRN | PE | FE */
#define ASCI_STAT_TDRE        0x02

static uint8_t rx_buf[256];
static uint8_t rx_head;
static uint8_t rx_tail;

static uint8_t cur_port;
static uint8_t cur_baud;
static uint16_t err_count;

static const char * const baud_names[SERIAL_BAUD_COUNT] = {
    "38400",
    "19200",
    "9600",
    "4800",
    "2400",
    "1200",
    "600"
};

static void asci_clear_errors(void)
{
    /*
     * Write EFR=1 then EFR=0 so error flags (OVRN/PE/FE) are cleared on both
     * real HD64180/Z180 silicon (active-low EFR) and emulators that clear on 1.
     */
    if (cur_port == SERIAL_PORT_ASCI0) {
        Z180_CNTLA0 = ASCI_CNTLA_8N1_EFR1;
        Z180_CNTLA0 = ASCI_CNTLA_8N1_EFR0;
    } else {
        Z180_CNTLA1 = ASCI_CNTLA_8N1_EFR1;
        Z180_CNTLA1 = ASCI_CNTLA_8N1_EFR0;
    }
}

void serial_init(uint8_t port, uint8_t baud_idx)
{
    if (baud_idx >= SERIAL_BAUD_COUNT) {
        baud_idx = SERIAL_BAUD_9600;
    }
    cur_port = (port == SERIAL_PORT_ASCI1) ? SERIAL_PORT_ASCI1 : SERIAL_PORT_ASCI0;
    cur_baud = baud_idx;
    rx_head = 0;
    rx_tail = 0;
    err_count = 0;

    if (cur_port == SERIAL_PORT_ASCI0) {
        Z180_STAT0 = 0x00;              /* polled mode: RIE=0, TIE=0 */
        Z180_CNTLB0 = baud_idx;         /* PS=0 (div 10), DR=0 (div 16), SS=baud_idx */
        Z180_CNTLA0 = ASCI_CNTLA_8N1_EFR1;
        Z180_CNTLA0 = ASCI_CNTLA_8N1_EFR0;
        if (Z180_STAT0 & ASCI_STAT_RDRF) {
            (void)Z180_RDR0;            /* flush stale RX byte */
        }
    } else {
        Z180_STAT1 = 0x00;              /* polled mode: RIE=0, TIE=0 */
        Z180_CNTLB1 = baud_idx;         /* PS=0 (div 10), DR=0 (div 16), SS=baud_idx */
        Z180_CNTLA1 = ASCI_CNTLA_8N1_EFR1;
        Z180_CNTLA1 = ASCI_CNTLA_8N1_EFR0;
        if (Z180_STAT1 & ASCI_STAT_RDRF) {
            (void)Z180_RDR1;            /* flush stale RX byte */
        }
    }
}

void serial_poll_rx(void)
{
    uint8_t st;
    uint8_t b;
    uint8_t next;

    if (cur_port == SERIAL_PORT_ASCI0) {
        st = Z180_STAT0;
        if (st & ASCI_STAT_RDRF) {
            b = Z180_RDR0;
            next = (uint8_t)(rx_head + 1);
            if (next != rx_tail) {
                rx_buf[rx_head] = b;
                rx_head = next;
            }
        }
        if (st & ASCI_STAT_ERR_MASK) {
            err_count++;
            asci_clear_errors();
        }
    } else {
        st = Z180_STAT1;
        if (st & ASCI_STAT_RDRF) {
            b = Z180_RDR1;
            next = (uint8_t)(rx_head + 1);
            if (next != rx_tail) {
                rx_buf[rx_head] = b;
                rx_head = next;
            }
        }
        if (st & ASCI_STAT_ERR_MASK) {
            err_count++;
            asci_clear_errors();
        }
    }
}

uint8_t serial_rx_ready(void)
{
    serial_poll_rx();
    return (rx_head != rx_tail) ? 1 : 0;
}

uint8_t serial_getc(void)
{
    uint8_t b = rx_buf[rx_tail];
    rx_tail++;
    return b;
}

void serial_putc(uint8_t c)
{
    uint16_t timeout = 60000U;

    if (cur_port == SERIAL_PORT_ASCI0) {
        while (!(Z180_STAT0 & ASCI_STAT_TDRE)) {
            serial_poll_rx();
            if (--timeout == 0) {
                return; /* avoid hanging forever if CTS0 is floating high */
            }
        }
        Z180_TDR0 = c;
    } else {
        while (!(Z180_STAT1 & ASCI_STAT_TDRE)) {
            serial_poll_rx();
            if (--timeout == 0) {
                return; /* avoid hanging forever if CTS1 is floating high */
            }
        }
        Z180_TDR1 = c;
    }
}

void serial_puts(const char *s)
{
    while (*s) {
        serial_putc((uint8_t)*s++);
    }
}

const char *serial_baud_name(uint8_t baud_idx)
{
    if (baud_idx >= SERIAL_BAUD_COUNT) {
        return "?";
    }
    return baud_names[baud_idx];
}

uint8_t serial_get_port(void)
{
    return cur_port;
}

uint8_t serial_get_baud(void)
{
    return cur_baud;
}

uint16_t serial_get_err_count(void)
{
    return err_count;
}

void serial_clear_err_count(void)
{
    err_count = 0;
}
