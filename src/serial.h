#ifndef SERIAL_H
#define SERIAL_H

#include <stdint.h>

/*
 * Brother WP-2410 DS / WP-2450 DS Z180 ASCI0 / ASCI1 hardware UART driver.
 *
 * System clock: 12.288 MHz XTAL -> phi = 6.144 MHz.
 * With PS=0 (div 10) and DR=0 (div 16), every standard baud rate is 0.00% exact:
 *   SS=0 -> 38400, SS=1 -> 19200, SS=2 -> 9600,
 *   SS=3 ->  4800, SS=4 ->  2400, SS=5 -> 1200, SS=6 -> 600.
 */

#define SERIAL_PORT_ASCI0   0
#define SERIAL_PORT_ASCI1   1

#define SERIAL_BAUD_38400   0
#define SERIAL_BAUD_19200   1
#define SERIAL_BAUD_9600    2
#define SERIAL_BAUD_4800    3
#define SERIAL_BAUD_2400    4
#define SERIAL_BAUD_1200    5
#define SERIAL_BAUD_600     6
#define SERIAL_BAUD_COUNT   7

/* Initialize the chosen UART channel (0=ASCI0, 1=ASCI1) at baud_idx, 8N1. */
void serial_init(uint8_t port, uint8_t baud_idx);

/* Poll hardware RDRF into the 256-byte RX ring buffer (safe to call frequently). */
void serial_poll_rx(void);

/* Returns non-zero if at least one received byte is buffered. */
uint8_t serial_rx_ready(void);

/* Pop one received byte from the ring buffer (call serial_rx_ready() first). */
uint8_t serial_getc(void);

/* Transmit one byte (polls RX while waiting for TDRE so bytes are never dropped). */
void serial_putc(uint8_t c);

/* Transmit a NUL-terminated string. */
void serial_puts(const char *s);

/* Return human-readable baud label ("9600", etc.) and error counters. */
const char *serial_baud_name(uint8_t baud_idx);
uint8_t serial_get_port(void);
uint8_t serial_get_baud(void);
uint16_t serial_get_err_count(void);
void serial_clear_err_count(void);

#endif /* SERIAL_H */
