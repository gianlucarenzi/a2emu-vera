/* mousecard.h -- the AppleMouse II card (a2emu: --mouse SLOT, A2_MOUSE).
 *
 * Apple's card has its own processor and firmware ROM; here the firmware is a small 6502 stub with the documented entry points
 * (SETMOUSE, SERVEMOUSE, READMOUSE, CLEARMOUSE, POSMOUSE, CLAMPMOUSE, HOMEMOUSE, INITMOUSE) and the identification bytes of
 * Apple's technical note ($Cn05 = $38, $Cn07 = $18, $Cn0B = $01, $Cn0C = $20, $CnFB = $D6), so software that drives the card
 * through its firmware (Apple II DeskTop, the cc65 mouse driver, OpenGEOS) finds it and works.  Each stub stores A into a
 * register of the card ($C080 + 16 * slot + command), the command runs in the emulator, and the stub returns with carry set on
 * error.  The results are in the usual screen holes.  Software that talks to the card's 6821 directly does not work.
 *
 * The design (a stub in the slot ROM, a command per register, the status in the holes) follows the AppleMouse card of Oscar
 * Casamitjana's apple2e-emulator (MIT licence); this is a C version for a2emu, with relative motion added.
 */
#ifndef MOUSECARD_H
#define MOUSECARD_H

#include <stdint.h>

extern int     g_mouse_slot;                        /* 0 = no card */
extern uint8_t g_mouse_rom[256];                    /* the slot ROM page, $Cn00-$CnFF */

int      mouse_init(int slot);                      /* 1 on success */
uint8_t  mouse_io(uint16_t address, uint8_t value, int write);   /* $C080 + 16 * slot .. +15 */
void     mouse_reset(void);
void     mouse_tick(unsigned ticks);                /* the CPU clock: the vertical blank interrupt, 60 times a second */
int      mouse_irq(void);                           /* the level of the /IRQ line */

int      mouse_on(void);                            /* software has switched the mouse on (SETMOUSE, mode bit 0) */
void     mouse_move_rel(int dx, int dy);            /* host motion, in counts (1 count = 1 host pixel) */
void     mouse_move_abs(int x, int y, int w, int h);/* host pointer at x, y of a window w x h: the clamp window follows it */
void     mouse_button(int down);                    /* the button, down = 1 */

#endif
