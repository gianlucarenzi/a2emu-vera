/* mousecard.c -- the AppleMouse II card: see mousecard.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mousecard.h"
#include "a2core.h"

int     g_mouse_slot = 0;
uint8_t g_mouse_rom[256];

/* the screen holes of the firmware; the per-slot ones are + the slot */
#define HOLE_XL  0x0478
#define HOLE_YL  0x04F8
#define HOLE_XH  0x0578
#define HOLE_YH  0x05F8
#define HOLE_ST  0x0778
#define HOLE_MD  0x07F8

enum { C_SET, C_SERVE, C_READ, C_CLEAR, C_POS, C_CLAMP, C_HOME, C_INIT, C_COUNT };
#define REG_RESULT 0x0F                  /* 0 = done, 1 = error: the stub shifts it into the carry */
#define STUB_BASE  0x20                  /* the command stubs, 8 bytes each */

#define MODE_ON    0x01                  /* SETMOUSE mode bits */
#define MODE_MOVE  0x02
#define MODE_BTN   0x04
#define MODE_VBL   0x08
#define ST_MOVE    0x02                  /* the status byte: the causes of an interrupt ... */
#define ST_BTN     0x04
#define ST_VBL     0x08
#define ST_MOVED   0x20                  /* ... the mouse moved since the last READMOUSE */
#define ST_WASDOWN 0x40                  /* ... the button was down at the last READMOUSE */
#define ST_DOWN    0x80                  /* ... the button is down */

#define VBL_CYCLES 17030                 /* 262 lines of 65 cycles */

static uint8_t  mode, irqflags, result;
static int      mx, my, minx, maxx, miny, maxy;
static int      down, down_at_read, moved;
static unsigned vbl_last, ticks_now;
static int      trace = -1;                /* A2_MOUSELOG=1: the commands and the host motion on stderr */
static int      tracing(void) { if (trace < 0) trace = getenv("A2_MOUSELOG") != NULL; return trace; }

static void holes_out(void) {
	a2_main_poke(HOLE_XL + g_mouse_slot, (uint8_t)mx);
	a2_main_poke(HOLE_XH + g_mouse_slot, (uint8_t)(mx >> 8));
	a2_main_poke(HOLE_YL + g_mouse_slot, (uint8_t)my);
	a2_main_poke(HOLE_YH + g_mouse_slot, (uint8_t)(my >> 8));
}
static int hole16(unsigned lo, unsigned hi) {
	return (int16_t)(a2_main_peek(lo) | (a2_main_peek(hi) << 8));
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void clamp_pos(void) { mx = clampi(mx, minx, maxx); my = clampi(my, miny, maxy); }

static void raise_irq(uint8_t cause) { irqflags |= cause; }

int mouse_init(int slot) {
	if (slot < 1 || slot > 7) return 0;
	g_mouse_slot = slot;
	memset(g_mouse_rom, 0, sizeof g_mouse_rom);
	g_mouse_rom[0x00] = 0x60;            /* RTS: no BASIC (PR#n / IN#n) entry */
	g_mouse_rom[0x05] = 0x38;            /* the identification bytes (Apple's technical note) */
	g_mouse_rom[0x07] = 0x18;
	g_mouse_rom[0x0B] = 0x01;
	g_mouse_rom[0x0C] = 0x20;
	g_mouse_rom[0xFB] = 0xD6;
	g_mouse_rom[0x60] = 0x38;            /* the Pascal entries ($0D-$10) point at SEC / RTS */
	g_mouse_rom[0x61] = 0x60;
	for (int i = 0x0D; i <= 0x10; i++) g_mouse_rom[i] = 0x60;
	uint8_t io = (uint8_t)(0x80 + slot * 16);
	for (int c = 0; c < C_COUNT; c++) {  /* STA $C0n0 + c / LDA $C0nF / LSR A / RTS, entered by the table at $12 + c */
		uint8_t at = (uint8_t)(STUB_BASE + c * 8);
		const uint8_t stub[8] = { 0x8D, (uint8_t)(io + c), 0xC0, 0xAD, (uint8_t)(io + REG_RESULT), 0xC0, 0x4A, 0x60 };
		g_mouse_rom[0x12 + c] = at;
		memcpy(g_mouse_rom + at, stub, sizeof stub);
	}
	minx = miny = 0; maxx = maxy = 1023; mx = my = 0;
	mouse_reset();
	return 1;
}

void mouse_reset(void) {
	mode = 0; irqflags = 0;
	down = down_at_read = moved = 0;
}

int mouse_irq(void) { return irqflags != 0; }
int mouse_on(void)  { return g_mouse_slot && (mode & MODE_ON); }

void mouse_tick(unsigned ticks) {
	if (!g_mouse_slot) return;
	ticks_now = ticks;
	if (ticks - vbl_last < VBL_CYCLES) return;
	vbl_last += VBL_CYCLES;
	if (ticks - vbl_last >= VBL_CYCLES) vbl_last = ticks;           /* the clock jumped: do not catch up */
	if ((mode & (MODE_ON | MODE_VBL)) == (MODE_ON | MODE_VBL)) raise_irq(ST_VBL);
}

static int execute(int cmd, uint8_t a) {
	int slot = g_mouse_slot;
	switch (cmd) {
	case C_SET:
		if (a > 0x0F) return 0;
		mode = a;
		a2_main_poke(HOLE_MD + slot, mode);
		return 1;
	case C_SERVE: {                      /* which interrupts fired; carry set (error) = not this card's */
		if (!irqflags) return 0;
		uint8_t st = a2_main_peek(HOLE_ST + slot) & (uint8_t)~(ST_MOVE | ST_BTN | ST_VBL);
		a2_main_poke(HOLE_ST + slot, st | irqflags);
		irqflags = 0;
		return 1; }
	case C_READ: {
		holes_out();
		uint8_t st = (down ? ST_DOWN : 0) | (down_at_read ? ST_WASDOWN : 0) | (moved ? ST_MOVED : 0);
		a2_main_poke(HOLE_ST + slot, st);
		down_at_read = down; moved = 0;
		return 1; }
	case C_CLEAR:
		mx = my = 0; clamp_pos(); holes_out();
		return 1;
	case C_POS:
		mx = hole16(HOLE_XL + slot, HOLE_XH + slot);
		my = hole16(HOLE_YL + slot, HOLE_YH + slot);
		clamp_pos();
		return 1;
	case C_CLAMP: {                      /* the limits are in the holes of slot 0: low in $0478/$0578, high in $04F8/$05F8 */
		int lo = hole16(HOLE_XL, HOLE_XH), hi = hole16(HOLE_YL, HOLE_YH);
		if (a == 0) { minx = lo; maxx = hi; } else { miny = lo; maxy = hi; }
		clamp_pos();
		return 1; }
	case C_HOME:
		mx = minx; my = miny; holes_out();
		return 1;
	case C_INIT:
		minx = miny = 0; maxx = maxy = 1023;
		mx = my = 0; mode = 0; irqflags = 0;
		down = down_at_read = moved = 0;
		holes_out();
		a2_main_poke(HOLE_ST + slot, 0);
		a2_main_poke(HOLE_MD + slot, 0);
		return 1;
	}
	return 0;
}

uint8_t mouse_io(uint16_t address, uint8_t value, int write) {
	int reg = address & 0x0F;
	if (reg == REG_RESULT) return result;
	if (write && reg < C_COUNT) {
		result = execute(reg, value) ? 0 : 1;
		if (tracing()) {
			static const char *nm[C_COUNT] = { "SETMOUSE", "SERVEMOUSE", "READMOUSE", "CLEARMOUSE", "POSMOUSE", "CLAMPMOUSE", "HOMEMOUSE", "INITMOUSE" };
			fprintf(stderr, "mouse: [%u] %s A=$%02X -> %s  pos %d,%d  mode %d  btn %d\n", ticks_now / VBL_CYCLES, nm[reg], value, result ? "error" : "ok", mx, my, mode, down);
		}
	}
	return 0;
}

void mouse_move_rel(int dx, int dy) {
	if (tracing()) fprintf(stderr, "mouse: [%u] host motion %d,%d (%s)\n", ticks_now / VBL_CYCLES, dx, dy, mouse_on() ? "on" : "card off, dropped");
	if (!mouse_on() || (!dx && !dy)) return;
	int x = clampi(mx + dx, minx, maxx), y = clampi(my + dy, miny, maxy);
	if (x == mx && y == my) return;
	mx = x; my = y; moved = 1;
	if (mode & MODE_MOVE) raise_irq(ST_MOVE);
}

void mouse_move_abs(int x, int y, int w, int h) {
	if (!mouse_on() || w < 2 || h < 2) return;
	int nx = minx + (int)((long)clampi(x, 0, w - 1) * (maxx - minx) / (w - 1));
	int ny = miny + (int)((long)clampi(y, 0, h - 1) * (maxy - miny) / (h - 1));
	if (nx == mx && ny == my) return;
	mx = nx; my = ny; moved = 1;
	if (mode & MODE_MOVE) raise_irq(ST_MOVE);
}

void mouse_button(int d) {
	if (!mouse_on() || d == down) return;
	down = d;
	if (mode & MODE_BTN) raise_irq(ST_BTN);
}
