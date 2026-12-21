; Brother WP-2410 DS cooperative .APL startup (SDCC / sdasz80)
;
; Unlike crt0.s (pure bare-metal), this startup keeps Brother OS interrupts
; enabled and preserves Brother OS's Common-0 stack pointer (SP < 0x5000) so
; the program can call Brother OS RST 0x28 (disk/file I/O) and exit cleanly
; back to the Brother main menu via RST 0x30 (A=0x01) + RET when main() returns.
;
; IMPORTANT: Do NOT move SP into 0x5000..0xFFFF! Brother OS's bank-switch
; trampoline (0x0777/0x078F) saves and restores CBR/BBR/CBAR on SP while
; remapping Common Area 1 (e.g. CBR=0x59 inside RST 0x28). Stock .APL apps
; (TUTOR.APL, ADDRESS.APL, SPREAD.APL) all keep Brother OS's Common-0 SP.

        .module crt0_coop
        .hd64

        .globl  _main
        .globl  l__DATA
        .globl  s__DATA
        .globl  l__BSS
        .globl  s__BSS
        .globl  l__INITIALIZER
        .globl  s__INITIALIZER
        .globl  s__INITIALIZED

        ; ------------------------------------------------------------------
        ; Brother .APL header at fixed address 0x5000
        ; ------------------------------------------------------------------
        .area   _HEADER (ABS)
        .org    0x5000
        .dw     0xc181          ; Brother magic (bytes: 0x81, 0xC1)
        .dw     0x0101          ; Version / platform ID
        .dw     0x0000          ; Reserved
        .ascii  "BR"            ; Signature
        jp      init            ; 0x5008: entry point jumped to by Brother OS

        ; ------------------------------------------------------------------
        ; Linker area ordering (crt0_coop.rel MUST be passed first to sdcc)
        ; ------------------------------------------------------------------
        .area   _CODE
        .area   _HOME
        .area   _INITIALIZER
        .area   _GSINIT
        .area   _GSFINAL

        .area   _DATA
        .area   _INITIALIZED
        .area   _BSEG
        .area   _BSS
        .area   _HEAP

        ; ------------------------------------------------------------------
        ; Startup routine
        ; ------------------------------------------------------------------
        .area   _CODE
init:
        di                      ; Disable IRQs briefly while zeroing _DATA/_BSS

        ; Zero _DATA segment
        ld      bc, #l__DATA
        ld      a, b
        or      a, c
        jr      z, zero_data_done
        ld      hl, #s__DATA
        ld      (hl), #0x00
        dec     bc
        ld      a, b
        or      a, c
        jr      z, zero_data_done
        ld      d, h
        ld      e, l
        inc     de
        ldir
zero_data_done:

        ; Zero _BSS segment
        ld      bc, #l__BSS
        ld      a, b
        or      a, c
        jr      z, zero_bss_done
        ld      hl, #s__BSS
        ld      (hl), #0x00
        dec     bc
        ld      a, b
        or      a, c
        jr      z, zero_bss_done
        ld      d, h
        ld      e, l
        inc     de
        ldir
zero_bss_done:

        ; Copy _INITIALIZER -> _INITIALIZED
        call    gsinit

        ; Re-enable interrupts so Brother OS RST 0x28 works natively
        ei
        call    _main

        ; Clean exit back to Brother OS main menu (matches TUTOR.APL 0x5045)
_exit::
        ei
        ld      a, #0x01
        rst     0x30
        ret

        ; ------------------------------------------------------------------
        ; Global/static initialization block
        ; ------------------------------------------------------------------
        .area   _GSINIT
gsinit::
        ld      bc, #l__INITIALIZER
        ld      a, b
        or      a, c
        jr      z, gsinit_done
        ld      de, #s__INITIALIZED
        ld      hl, #s__INITIALIZER
        ldir
gsinit_done:

        .area   _GSFINAL
        ret
