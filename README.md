<img width="1227" height="920" alt="image" src="https://github.com/user-attachments/assets/4d4b8bd2-6093-4abb-99a0-1267a37ebaab" />

# Brother WP-2410 DS / WP-2450 DS Bare-Metal C Scaffold

A standalone C + Z180 assembly starter kit for building native `.APL` applications for the **Brother WP-2410 DS** and **WP-2450 DS** word processors using [SDCC](https://sdcc.sourceforge.net/) — no CP/M required.

Verified on real Brother WP-2410 DS hardware.

## Features

- **Native `.APL` executable packaging (`tools/ihx2apl.py`):** Converts SDCC Intel HEX output into valid Brother `.APL` binaries (`81 C1 01 01 00 00 42 52` header at `0x5000`, entry point at `0x5008`).
- **Ready-to-write 720 kB FAT12 floppy image builder (`tools/mkfat720.py`):** Produces standard 720 kB DD MS-DOS FAT12 floppy images compatible with the Brother Disk Application menu.
- **Two startup modes:**
  - **Pure bare-metal (`src/crt0.s`):** Disables Brother OS interrupts and uses a private stack at the top of 64 kB DRAM (`0xFFFE`).
  - **Cooperative Brother OS (`src/crt0_coop.s`, `src/bos.h`, `src/bos.s`):** Preserves interrupts and Brother OS's Common-0 stack (`< 0x5000`), enabling native `RST 0x28` floppy file I/O (`mount`, `delete`, `create`, `write`, `close`, `finish`) and clean return to the Brother main menu via `RST 0x30 (A=0x01)`.
- **Fast 728×240 monochrome CRT driver (`src/video.c`):** Uses **Z180 DMA Channel 1** for fast screen clearing and scrolling, paired with native Brother **8×16 normal & bold fonts** (`src/font_brother.c`) for an exact **91×15** text grid plus pixel graphics helpers.
- **Polled 9×8 keyboard driver (`src/keyboard.c`):** Handles Shift, Ctrl, and Caps Lock modifiers directly on port `0xB8`.
- **Z180 hardware UART driver (`src/serial.c`):** Drives the CPU's unused built-in **ASCI0** and **ASCI1** UARTs at `600`–`38400` baud (0.00% error on the 12.288 MHz crystal) with a 256-byte RX ring buffer, TX timeout guard, and automatic error-flag recovery.

## Included Example Applications

1. **`HELLO.APL` (`make` / `src/main.c`):** Bare-metal "Hello, World!" banner, horizontal pixel rule, and interactive keyboard echo.
2. **`ROMDUMP.APL` (`make romdump` / `src/romdump.c`):** Cooperative 512 kB software ROM dumper that reads the entire mask ROM at native bus timing via **Z180 DMA Channel 0** (including the unshadowed `0x02000..0x05FFF` mirror at `0x72000..0x75FFF` and switched dictionary banks via port `0xE0`), computes an IEEE CRC-32, and writes `WP2410DS.BIN` directly to floppy using Brother OS `RST 0x28`.
3. **`TERM.APL` (`make term` / `src/term.c`):** VT100/ANSI serial terminal over Z180 `ASCI0`/`ASCI1` featuring a 91×14 DMA1-scrolled viewport (with inline RX polling), Row 0 inverted status/menu bar, XOR block cursor, VT100 arrow keys & CSI sequences (`H/f`, `A/B/C/D`, `J`, `K`, `m` bold/reverse), runtime baud/port/echo/CRLF switching, and clean exit back to the Brother main menu.

## Prerequisites (Linux or WSL)

```bash
sudo apt update
sudo apt install sdcc make python3
```

## Building

```bash
# Build the default bare-metal scaffold (build/HELLO.APL + build/wp2410-HELLO.img)
make

# Build with a custom application name (build/MYAPP.APL + build/wp2410-MYAPP.img)
make APP_NAME=MYAPP

# Build the cooperative 512 kB software ROM dumper (build/ROMDUMP.APL + build/wp2410-ROMDUMP.img)
make romdump

# Build the Z180 serial terminal (build/TERM.APL + build/wp2410-TERM.img)
make term

# Clean build artifacts
make clean
```

## Running on Real Hardware

### Option A: Copy the `.APL` file to a Brother-formatted 720 kB floppy (easiest)
1. Copy `build/HELLO.APL`, `build/ROMDUMP.APL`, or `build/TERM.APL` onto a Brother-formatted 720 kB DD floppy using a PC floppy drive.
2. Insert the floppy into the WP-2410 DS / WP-2450 DS, open **Disk Application**, and select the `.APL` file.
3. For bare-metal apps (`crt0.s`), power-cycle to return to the Brother OS. Cooperative apps (`crt0_coop.s`, such as `ROMDUMP.APL` and `TERM.APL`) return cleanly to the Brother main menu when `main()` exits.

### Option B: Write the full 720 kB `.img` file
```bash
sudo dd if=build/wp2410-HELLO.img of=/dev/sdX bs=512 status=progress
```

## Using `TERM.APL` (Z180 Serial Terminal)

### Controls
- Press **`FILE`** or **`Ctrl+]`** to open the top menu bar:
  - **`B`** — Cycle baud rate (`38400 / 19200 / 9600 / 4800 / 2400 / 1200 / 600`, default `9600`)
  - **`P`** — Switch UART channel (`ASCI0` / `ASCI1`, default `ASCI0`)
  - **`E`** — Toggle Local Echo (`ON` / `OFF`)
  - **`L`** — Toggle TX line ending (`CR` / `CRLF`)
  - **`C`** — Clear viewport & reset UART error indicator
  - **`T`** — Transmit test banner (`Hello from Brother WP-2410 DS Z180 UART!`)
  - **`Q`** — Quit cleanly back to Brother OS **« MAIN MENU »**
  - **`CANCEL`** (`ESC`) / any other key — Resume terminal
- **`CODE`** acts as `Ctrl`, **`CANCEL`** sends `ESC` (`0x1B`), and the arrow keys transmit VT100 sequences (`\x1b[A/B/C/D`).

### Hardware Wiring Notes (Z180 ASCI0 / ASCI1)
- The WP-2410 DS runs from a `12.288 MHz` crystal ($\phi = 6.144\text{ MHz}$), giving **0.00% baud-rate error** across `600..38400` baud on both unused Z180 UART channels.
- Connect a **5V TTL** USB-to-serial adapter (`TX`, `RX`, `GND`) to the Z180's `TXA0`/`RXA0` (or `TXA1`/`RXA1`) pins, crossing TX↔RX.
- Verify with a multimeter that `~CTS` (and `~DCD0` if using `ASCI0`) is pulled low on the PCB: the Z180 requires `~CTS` low to shift out TX and `~DCD0` low to enable `ASCI0` RX (`ASCI1` has no `~DCD1` pin, only `~CTS1`, and can be selected live via `FILE` → `P`).

## Project Layout

```text
Makefile            Build rules for HELLO.APL, ROMDUMP.APL, and TERM.APL
src/
  crt0.s            Bare-metal Z180 startup + Brother .APL header at 0x5000
  crt0_coop.s       Cooperative startup (preserves Brother OS Common-0 SP & IRQs, clean RST 0x30 exit)
  wp2410.h          Z180 SFR definitions (ASCI0/1, video, FDC, keyboard, ROM bank, DMA0/1, MMU)
  video.h / .c      728x240 monochrome CRT driver with Z180 DMA1 clear/scroll & text/pixel helpers
  font_brother.c    8x16 normal & bold bitmap fonts mapped to standard ASCII 32..126
  keyboard.h / .c   9x8 polled keyboard matrix scanner and keymap
  serial.h / .c     Z180 ASCI0/ASCI1 hardware UART driver (256-byte RX ring buffer, 600..38400 baud)
  bos.h / .s        Cooperative Brother OS RST 0x28 / RST 0x30 file I/O wrappers
  main.c            Bare-metal Hello World + interactive keyboard echo example
  romdump.c         Cooperative 512 kB software ROM dumper (DMA0 + CRC-32 + RST 0x28 writer)
  term.c            VT100/ANSI serial terminal over Z180 ASCI0/ASCI1
tools/
  ihx2apl.py        Intel HEX (.ihx) to Brother .APL converter and header/range validator
  mkfat720.py       720 kB DD MS-DOS FAT12 floppy image generator
```

## Hardware & Memory Map Reference

### `.APL` Loader & Logical Memory Map
Brother OS loads `.APL` files at logical **`0x5000`** (physical `0x65000`) with `BBR = 0x60`, `CBR = 0x60`, `CBAR = 0x55`, checks the 8-byte header (`81 C1 01 01 00 00 42 52`), and jumps to **`0x5008`**.

```text
0x0000..0x4FFF  Common Area 0: Brother OS vectors/ROM (0x0000..0x1FFF) + workspace/stack RAM (0x2000..0x4FFF)
0x5000..0x500A  Brother .APL 8-byte header + jp init at 0x5008
0x5010..0xCFFF  Program code, 8x16 normal/bold fonts, initializers (~32 kB)
0xD000..0xFFFF  Writable RAM (_DATA, _INITIALIZED, _BSS, _HEAP) ↑  /  Bare-metal stack ↓
```

> **Note for cooperative apps (`crt0_coop.s`):** Never relocate `SP` into `0x5000..0xFFFF` if calling Brother OS `RST 0x28` routines. Brother OS's bank-switch trampolines save/restore `CBR`/`BBR`/`CBAR` on `SP` while remapping Common Area 1; keeping Brother OS's Common-0 stack (`< 0x5000`) ensures stack frames remain visible across bank switches.

### Physical 512 kB ROM & RAM Map (WP-2410 DS / WP-2450 DS)
- `0x00000..0x01FFF` (8 kB): Mask ROM `0x00000..0x01FFF` (vectors, `RST` dispatchers, bank trampolines)
- `0x02000..0x05FFF` (16 kB): DRAM overlay (aliased to physical `0x62000..0x65FFF`)
- `0x06000..0x3FFFF` (232 kB): Mask ROM `0x06000..0x3FFFF` (8-bit checksum at `0x3FFFF`: `sum(0..0x3FFFF) & 0xFF == 0`)
- `0x40000..0x5FFFF` (128 kB): Switched ROM window via port `0xE0` (`0x06` = ROM `0x40000..0x5FFFF`, `0x07` = ROM `0x60000..0x7FFFF`)
- `0x60000..0x6FFFF` (64 kB): System DRAM (`WP2410_DRAM_BANK = 0x06`)
- `0x72000..0x75FFF` (16 kB): Unshadowed mirror of Mask ROM `0x02000..0x05FFF` (`BDOSV720` / floppy routines)

### Display & I/O Notes
- **Video controller (`0x70`–`0x76`):** 728×240 1-bit monochrome bitmap (stride `91` = `0x5B`, 21,840 bytes). Leave `PORT_VIDEO_CTRL` (`0x74`) in Brother OS's active display state (do not set bits 2–3, which are temporary VRAM-control flags).
- **DMA Channel 1 (`0x28`–`0x32`):** Used for fast DRAM ↔ VRAM transfers (`MAR1B = 0x06`).
- **Keyboard (`0xB8`):** Polled 9×8 active-low matrix.
- **UARTs (`0x00`–`0x09`):** Z180 internal `ASCI0` (`0x00, 0x02, 0x04, 0x06, 0x08`) and `ASCI1` (`0x01, 0x03, 0x05, 0x07, 0x09`).
- **Floppy (`0x78`–`0x7A`):** HD63266 / uPD765-compatible FDC for standard 720 kB MFM DOS floppies.

## Credits

- Keyboard matrix layout, scancode tables, and initial WP-2450 DS hardware documentation derived from [davidgiven/cpmish](https://github.com/davidgiven/cpmish) (BSD 2-Clause license).
