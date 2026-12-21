; Brother OS RST 0x28 / RST 0x30 file I/O wrappers (SDCC / sdasz80)
; Verified from stock TUTOR.APL, SPREAD.APL, and Brother OS ROM.

        .module bos
        .hd64

        .globl  _bos_namebuf
        .globl  _bos_handle
        .globl  _bos_bank
        .globl  _bos_buf
        .globl  _bos_len
        .globl  _bos_mode
        .globl  _bos_flags
        .globl  _bos_err
        .globl  _bos_code

        .area   _DATA
_bos_namebuf:   .ds 2
_bos_handle:    .ds 1
_bos_bank:      .ds 1
_bos_buf:       .ds 2
_bos_len:       .ds 2
_bos_mode:      .ds 1
_bos_flags:     .ds 1
_bos_err:       .ds 1
_bos_code:      .ds 1

        .area   _CODE

; RST 0x30 A=0x05, B=0x03 -> HL = Common-0 filename buffer pointer
_bos_get_namebuf::
        push    ix
        push    iy
        ld      b, #0x03
        ld      a, #0x05
        rst     0x30
        ld      (_bos_namebuf), hl
        pop     iy
        pop     ix
        ret

; RST 0x28 A=0x08 -> mount / initialize floppy
_bos_mount::
        push    ix
        push    iy
        ld      a, #0x08
        rst     0x28
        jr      bos_status

; RST 0x28 A=0x0F -> delete file at (bos_namebuf)
_bos_delete::
        push    ix
        push    iy
        ld      hl, (_bos_namebuf)
        ld      a, #0x0F
        rst     0x28
        jr      bos_status

; RST 0x28 A=0x0A -> create file (HL=namebuf, C=mode, B=flags -> A=handle)
_bos_create::
        push    ix
        push    iy
        ld      hl, (_bos_namebuf)
        ld      a, (_bos_mode)
        ld      c, a
        ld      a, (_bos_flags)
        ld      b, a
        ld      a, #0x0A
        rst     0x28
        jr      c, bos_fail
        ld      (_bos_handle), a
        jr      bos_ok

; RST 0x28 A=0x0C -> write chunk (C=handle, B=bank, HL=buf, DE=len)
_bos_write::
        push    ix
        push    iy
        ld      a, (_bos_handle)
        ld      c, a
        ld      a, (_bos_bank)
        ld      b, a
        ld      hl, (_bos_buf)
        ld      de, (_bos_len)
        ld      a, #0x0C
        rst     0x28
        jr      bos_status

; RST 0x28 A=0x0E -> close file (C=handle)
_bos_close::
        push    ix
        push    iy
        ld      a, (_bos_handle)
        ld      c, a
        ld      a, #0x0E
        rst     0x28
        jr      bos_status

; RST 0x28 A=0x06 -> finish / turn floppy motor off
_bos_finish::
        push    ix
        push    iy
        ld      a, #0x06
        rst     0x28

bos_status:
        jr      c, bos_fail
bos_ok:
        ld      (_bos_code), a
        xor     a
        ld      (_bos_err), a
        pop     iy
        pop     ix
        ret

bos_fail:
        ld      (_bos_code), a
        ld      a, #0x01
        ld      (_bos_err), a
        pop     iy
        pop     ix
        ret
