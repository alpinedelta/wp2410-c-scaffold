#include "wp2410.h"
#include "video.h"
#include "keyboard.h"

void main(void)
{
    video_clear();

    /* Inverted bold title banner using native Brother 8x16 font */
    video_set_bold(1);
    video_set_invert(1);
    video_puts(" Brother WP-2410 DS Bare-Metal C Scaffold (SDCC / Z180 / DMA1) ");
    video_set_invert(0);
    video_set_bold(0);
    video_puts("\n\n");

    /* Horizontal pixel rule beneath the banner */
    video_draw_hline(0, SCREEN_PIXEL_WIDTH - 1, 20, 1);

    /* Hello World! */
    video_set_bold(1);
    video_puts("Hello, World!\n\n");
    video_set_bold(0);

    video_puts("Loaded as .APL at 0x5000 (entry 0x5008), no CP/M required.\n");
    video_puts("Display: 728x240 CRT, 91x15 native Brother 8x16 font + Z180 DMA1 scroll.\n");
    video_puts("Type on the keyboard to echo characters (power-cycle to exit):\n\n> ");

    /* Simple interactive echo loop */
    for (;;) {
        char c = kbd_getc();
        if (c == '\r') {
            video_puts("\n> ");
        } else if (c == 127 || c == '\b') {
            video_putc('\b');
        } else if (c >= 32 && c < 127) {
            video_putc(c);
        }
    }
}
