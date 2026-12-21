/* mousecard.h -- the AppleMouse II card (a2emu: --mouse SLOT, A2_MOUSE).
 *
 * With the Apple firmware EPROM (342-0270, 2048 bytes; from A2_MOUSE_ROM or a
 * 342-0270 file in the rom directory) the card is modelled as the real one: the 6502 firmware runs
 * from the card's banked slot ROM, a 6821 PIA at $C080 + 16 * slot (registers
 * 0-3: port A, control A, port B, control B; port A links to the 68705, port B
 * has the handshake bits and the ROM bank bits 1-3) and a MC68705 model for the
 * command protocol (SETMOUSE, SERVEMOUSE, READMOUSE, CLEARMOUSE, POSMOUSE,
 * CLAMPMOUSE, HOMEMOUSE, INITMOUSE, TIMEMOUSE, RDMEMMOUSE).  Software that
 * drives the PIA directly works.  The EPROM is Apple copyright: it is not
 * included, the user supplies it.
 *
 * Without the EPROM a built-in 256-byte stub keeps the old behaviour: the slot
 * ROM has the documented entry points and the identification bytes, each entry
 * writes a command register and the command runs in the emulator.  The results
 * are in the usual screen holes.
 */
#ifndef MOUSECARD_H
#define MOUSECARD_H

#include <stdint.h>

extern int     g_mouse_slot;                        /* 0 = no card */
extern uint8_t g_mouse_rom[256];                    /* the visible slot ROM page, $Cn00-$CnFF */

int      mouse_init(int slot);                      /* 1 on success */
void     mouse_set_rom_dir(const char *dir);        /* directory of the ROMs (rom/): looks for the mouse card EPROM */
uint8_t  mouse_io(uint16_t address, uint8_t value, int write);   /* $C080 + 16 * slot .. +15 */
void     mouse_reset(void);
void     mouse_tick(unsigned ticks);                /* the CPU clock: the vertical blank interrupt, 60 times a second */
int      mouse_irq(void);                           /* the level of the /IRQ line */

int      mouse_on(void);                            /* software has switched the mouse on (SETMOUSE, mode bit 0) */
void     mouse_move_rel(int dx, int dy);            /* host motion, in counts (1 count = 1 host pixel) */
void     mouse_move_abs(int x, int y, int w, int h);/* host pointer at x, y of a window w x h: the clamp window follows it */
void     mouse_button(int down);                    /* the button, down = 1 */

#endif
