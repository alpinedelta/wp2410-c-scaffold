#ifndef BOS_H
#define BOS_H

#include <stdint.h>

/*
 * Cooperative Brother OS RST 0x28 / RST 0x30 disk & system wrappers.
 * Parameters and results are passed via globals so calls work identically
 * across all SDCC Z80/Z180 calling-convention versions (__sdcccall 0 & 1).
 */
extern volatile uint16_t bos_namebuf;
extern volatile uint8_t  bos_handle;
extern volatile uint8_t  bos_bank;
extern volatile uint16_t bos_buf;
extern volatile uint16_t bos_len;
extern volatile uint8_t  bos_mode;
extern volatile uint8_t  bos_flags;
extern volatile uint8_t  bos_err;   /* 0 = OK (NC), 1 = error (C) */
extern volatile uint8_t  bos_code;  /* Raw A register returned by RST 0x28 */

void bos_get_namebuf(void);  /* RST 0x30 A=0x05, B=0x03 -> bos_namebuf */
void bos_mount(void);        /* RST 0x28 A=0x08 */
void bos_delete(void);       /* RST 0x28 A=0x0F (uses bos_namebuf) */
void bos_create(void);       /* RST 0x28 A=0x0A (bos_namebuf, bos_mode, bos_flags -> bos_handle) */
void bos_write(void);        /* RST 0x28 A=0x0C (bos_handle, bos_bank, bos_buf, bos_len) */
void bos_close(void);        /* RST 0x28 A=0x0E (bos_handle) */
void bos_finish(void);       /* RST 0x28 A=0x06 (flush / floppy motor off) */

#endif /* BOS_H */
