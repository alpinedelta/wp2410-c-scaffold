; Brother WP-2410 DS bare-metal C startup (SDCC / sdasz80)
;
; Verified directly against working stock .APL binaries (ADDRESS.APL, TUTOR.APL,
; SPREAD.APL) and davidgiven/cpmish (arch/brother/wp2450/boot.z80):
;   - 8-byte header at 0x5000: 81 C1 01 01 00 00 42 52 (0xC181, 0x0101, 0x0000, "BR")
;   - Brother OS loads the .APL into logical 0x5000 (physical 0x65000) with
;     Z180 MMU BBR=0x60, CBR=0x60, CBAR=0x55, and jumps to 0x5008.
;
; Memory map (preserving Brother OS workspace at physical 0x60000..0x64FFF):
;   0x0000..0x4FFF : Brother OS ROM / workspace (kept intact for future
;                    cooperative RST 0x10 / 0x20 / 0x28 / 0x30 calls!)
;   0x5000..0x500A : _HEADER (8-byte Brother .APL magic + jp init at 0x5008)
;   0x5010..0xCFFF : _CODE, _HOME, _INITIALIZER, _GSINIT, _GSFINAL (~32 kB)
;   0xD000..0xFFFF : _DATA, _INITIALIZED, _BSS, _HEAP (grows up)
;                    Stack starts at 0x0000 -> first push at 0xFFFE (grows down)

        .module crt0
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
        ; Linker area ordering (crt0.rel MUST be passed first to sdcc)
        ;   Code/RO areas: placed starting at --code-loc (0x5010)
        ;   RAM areas:     placed starting at --data-loc (0xD000)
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
        di                      ; Disable Brother OS interrupts
        ld      sp, #0x0000     ; Top of 64kB RAM (first push writes 0xFFFE)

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

        ; Copy _INITIALIZER -> _INITIALIZED and run any compiler _GSINIT code
        call    gsinit

        ; Call C main()
        call    _main

        ; Halt cleanly if main() ever returns
_exit::
        di
        halt
        jr      _exit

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
