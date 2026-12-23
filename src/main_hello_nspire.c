/* Terrane hello on the calculator: draw, show, repeat until esc. Touches no files. */
#include <libndls.h>
#include "hello_draw.h"

static uint16_t fb[SCREEN_W * SCREEN_H];

int main(void)
{
    if (!lcd_init(SCR_320x240_565))
        return 1;
    unsigned frame = 0;
    while (!isKeyPressed(KEY_NSPIRE_ESC)) {
        hello_draw(fb, frame++);
        lcd_blit(fb, SCR_320x240_565);      /* also handles 240x320 (HW-W) screens */
        msleep(20);
    }
    lcd_init(SCR_TYPE_INVALID);             /* give the screen back to the OS */
    while (any_key_pressed())               /* don't let esc reach the OS on the way out */
        msleep(10);
    return 0;
}
