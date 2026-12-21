/* mousecard.c -- the AppleMouse II card: see mousecard.h
 *
 * The PIA 6821 and 68705 command model is adapted from the Mouse Interface emulation
 * of Thorsten Brehm and Oliver Schmidt (https://github.com/oliverschmidt/mouse-interface),
 * MIT License:
 *
 * Copyright (c) 2024 Thorsten Brehm
 * Copyright (c) 2025 Oliver Schmidt
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include "mousecard.h"
#include "a2core.h"

int     g_mouse_slot = 0;
uint8_t g_mouse_rom[256];

/* ============================================================================ common */
#define VBL_CYCLES 17030                 /* 262 lines of 65 cycles */

static int trace = -1;                   /* A2_MOUSELOG=1: commands and the host motion on stderr */
static int tracing(void) { if (trace < 0) trace = getenv("A2_MOUSELOG") != NULL; return trace; }

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ============================================================================ the built-in stub (no EPROM) */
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

static uint8_t  s_mode, s_irqflags, s_result;
static int      s_mx, s_my, s_minx, s_maxx, s_miny, s_maxy;
static int      s_down, s_down_at_read, s_moved;
static unsigned s_ticks_now, s_vbl_last;

static void s_holes_out(void) {
	a2_main_poke(HOLE_XL + g_mouse_slot, (uint8_t)s_mx);
	a2_main_poke(HOLE_XH + g_mouse_slot, (uint8_t)(s_mx >> 8));
	a2_main_poke(HOLE_YL + g_mouse_slot, (uint8_t)s_my);
	a2_main_poke(HOLE_YH + g_mouse_slot, (uint8_t)(s_my >> 8));
}
static int s_hole16(unsigned lo, unsigned hi) {
	return (int16_t)(a2_main_peek(lo) | (a2_main_peek(hi) << 8));
}
static void s_clamp_pos(void) { s_mx = clampi(s_mx, s_minx, s_maxx); s_my = clampi(s_my, s_miny, s_maxy); }
static void s_raise_irq(uint8_t cause) { s_irqflags |= cause; }

static void stub_setup(void) {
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
	uint8_t io = (uint8_t)(0x80 + g_mouse_slot * 16);
	for (int c = 0; c < C_COUNT; c++) {  /* STA $C0n0 + c / LDA $C0nF / LSR A / RTS, entered by the table at $12 + c */
		uint8_t at = (uint8_t)(STUB_BASE + c * 8);
		const uint8_t stub[8] = { 0x8D, (uint8_t)(io + c), 0xC0, 0xAD, (uint8_t)(io + REG_RESULT), 0xC0, 0x4A, 0x60 };
		g_mouse_rom[0x12 + c] = at;
		memcpy(g_mouse_rom + at, stub, sizeof stub);
	}
	s_minx = s_miny = 0; s_maxx = s_maxy = 1023; s_mx = s_my = 0;
	s_mode = 0; s_irqflags = 0;
	s_down = s_down_at_read = s_moved = 0;
	s_result = 0;
}

static int stub_execute(int cmd, uint8_t a) {
	int slot = g_mouse_slot;
	switch (cmd) {
	case C_SET:
		if (a > 0x0F) return 0;
		s_mode = a;
		a2_main_poke(HOLE_MD + slot, s_mode);
		return 1;
	case C_SERVE: {                      /* which interrupts fired; carry set (error) = not this card's */
		if (!s_irqflags) return 0;
		uint8_t st = a2_main_peek(HOLE_ST + slot) & (uint8_t)~(ST_MOVE | ST_BTN | ST_VBL);
		a2_main_poke(HOLE_ST + slot, st | s_irqflags);
		s_irqflags = 0;
		return 1; }
	case C_READ: {
		s_holes_out();
		uint8_t st = (s_down ? ST_DOWN : 0) | (s_down_at_read ? ST_WASDOWN : 0) | (s_moved ? ST_MOVED : 0);
		a2_main_poke(HOLE_ST + slot, st);
		s_down_at_read = s_down; s_moved = 0;
		return 1; }
	case C_CLEAR:
		s_mx = s_my = 0; s_clamp_pos(); s_holes_out();
		return 1;
	case C_POS:
		s_mx = s_hole16(HOLE_XL + slot, HOLE_XH + slot);
		s_my = s_hole16(HOLE_YL + slot, HOLE_YH + slot);
		s_clamp_pos();
		return 1;
	case C_CLAMP: {                      /* the limits are in the holes of slot 0: low in $0478/$0578, high in $04F8/$05F8 */
		int lo = s_hole16(HOLE_XL, HOLE_XH), hi = s_hole16(HOLE_YL, HOLE_YH);
		if (a == 0) { s_minx = lo; s_maxx = hi; } else { s_miny = lo; s_maxy = hi; }
		s_clamp_pos();
		return 1; }
	case C_HOME:
		s_mx = s_minx; s_my = s_miny; s_holes_out();
		return 1;
	case C_INIT:
		s_minx = s_miny = 0; s_maxx = s_maxy = 1023;
		s_mx = s_my = 0; s_mode = 0; s_irqflags = 0;
		s_down = s_down_at_read = s_moved = 0;
		s_holes_out();
		a2_main_poke(HOLE_ST + slot, 0);
		a2_main_poke(HOLE_MD + slot, 0);
		return 1;
	}
	return 0;
}

static uint8_t stub_io(uint16_t address, uint8_t value, int write, unsigned ticks_now) {
	int reg = address & 0x0F;
	if (reg == REG_RESULT) return s_result;
	if (write && reg < C_COUNT) {
		s_result = stub_execute(reg, value) ? 0 : 1;
		if (tracing()) {
			static const char *nm[C_COUNT] = { "SETMOUSE", "SERVEMOUSE", "READMOUSE", "CLEARMOUSE", "POSMOUSE", "CLAMPMOUSE", "HOMEMOUSE", "INITMOUSE" };
			fprintf(stderr, "mouse: [%u] %s A=$%02X -> %s  pos %d,%d  mode %d  btn %d\n", ticks_now / VBL_CYCLES, nm[reg], value, s_result ? "error" : "ok", s_mx, s_my, s_mode, s_down);
		}
	}
	return 0;
}

/* ============================================================================ the real card: EPROM + PIA 6821 + MC68705 */
#define MOUSE_ROM_SIZE 2048

/* PIA 6821 (card registers $C0n0-$C0n3; no PIA IRQs are wired on this card) */
static uint8_t pia_ddra, pia_ora, pia_cra;
static uint8_t pia_ddrb, pia_orb, pia_crb;
static uint8_t pia_ia, pia_ib;           /* inputs from the 68705 */

/* handshake bits on PIA port B */
#define PB_SYNC       0x01
#define PB_RDACK      0x10
#define PB_WRREQUEST  0x20
#define PB_RDREADY    0x40
#define PB_WRACK      0x80

/* 68705 commands (top nibble of the command byte) */
#define COMMAND_SETMOUSE    0x00
#define COMMAND_READMOUSE   0x10
#define COMMAND_SERVEMOUSE  0x20
#define COMMAND_CLEARMOUSE  0x30
#define COMMAND_POSMOUSE    0x40
#define COMMAND_INITMOUSE   0x50
#define COMMAND_CLAMPMOUSE  0x60
#define COMMAND_HOMEMOUSE   0x70
#define COMMAND_80          0x80
#define COMMAND_TIMEMOUSE   0x90
#define COMMAND_A0          0xA0
#define COMMAND_B0          0xB0
#define COMMAND_C0          0xC0
#define COMMAND_D0          0xD0
#define COMMAND_E0          0xE0
#define COMMAND_RDMEMMOUSE  0xF0

/* 68705 status / interrupt bits */
#define STATUS_WAS_BUTTON1   0x01
#define STATUS_IRQ_MOVEMENT  0x02
#define STATUS_IRQ_BUTTON    0x04
#define STATUS_IRQ_VBL       0x08
#define STATUS_IS_BUTTON1    0x10
#define STATUS_MOVED         0x20
#define STATUS_WAS_BUTTON0   0x40
#define STATUS_IS_BUTTON0    0x80

/* operating mode (SETMOUSE) */
#define MOUSE_MODE_ENABLED    0x01
#define MOUSE_MODE_MOVED_IRQ  0x03       /* bit 0 + bit 1 */
#define MOUSE_MODE_BUTTON_IRQ 0x05       /* bit 0 + bit 2 */
#define MOUSE_MODE_VBL_IRQ    0x08       /* bit 3 alone arms the vertical blank interrupt */

#define US_60HZ_CYCLES 17030
#define EU_50HZ_CYCLES 20280

static uint8_t  rom2k[MOUSE_ROM_SIZE];
static int      have_rom;
static char     rom_dir[1024];
static unsigned cur_bank;

static struct {
	uint8_t  command;
	uint8_t  rbuf[8];
	uint8_t  wbuf[8];
	uint8_t  rpos, wpos;
	uint8_t  last_portb;
	unsigned vbl_cycles;
	unsigned vbl_last;
	uint8_t  mode;
	uint8_t  intstate;
	int      curx, cury;
	int      lastx, lasty;
	int      button0, button1;
	int      last_button0, last_button1;
	int      minx, miny, maxx, maxy;
} mcu;

/* ---- ROM image ---- */
static int rom_read_file(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	uint8_t buf[MOUSE_ROM_SIZE + 1];
	size_t n = fread(buf, 1, sizeof buf, f);
	fclose(f);
	if (n != MOUSE_ROM_SIZE) return 0;
	if (buf[0x05] != 0x38 || buf[0x07] != 0x18 || buf[0x0B] != 0x01 ||
	    buf[0x0C] != 0x20 || buf[0xFB] != 0xD6) return 0;
	memcpy(rom2k, buf, MOUSE_ROM_SIZE);
	return 1;
}
static int load_mouse_rom(void) {
	const char *env = getenv("A2_MOUSE_ROM");
	if (env && *env) {
		if (rom_read_file(env)) return 1;
		fprintf(stderr, "a2emu: cannot use mouse card ROM %s (need the 2048-byte 342-0270 EPROM); using the built-in stub\n", env);
		return 0;
	}
	if (!rom_dir[0]) return 0;
	DIR *d = opendir(rom_dir);
	if (!d) return 0;
	struct dirent *e;
	char path[1400];
	int ok = 0;
	while ((e = readdir(d))) {
		if (!strstr(e->d_name, "342-0270") && !strstr(e->d_name, "341-0270")) continue;
		snprintf(path, sizeof path, "%s/%s", rom_dir, e->d_name);
		if (rom_read_file(path)) { ok = 1; break; }
	}
	closedir(d);
	return ok;
}

/* ---- PIA ---- */
static uint8_t pia_porta(void) { return (uint8_t)((pia_ora & pia_ddra) | (pia_ia & ~pia_ddra)); }
static uint8_t pia_portb(void) { return (uint8_t)((pia_orb & pia_ddrb) | (pia_ib & ~pia_ddrb)); }

static uint8_t pia_read(unsigned reg) {
	switch (reg & 3) {
	case 0: return (pia_cra & 0x04) ? pia_porta() : pia_ddra;
	case 1: return (uint8_t)(pia_cra & 0x3F);       /* CA1/CA2 flags read-only: not used by the card */
	case 2: return (pia_crb & 0x04) ? pia_portb() : pia_ddrb;
	default: return (uint8_t)(pia_crb & 0x3F);
	}
}

/* ---- 68705 command model (Apple II Mouse Interface Card protocol) ---- */
static void mcu_clamp(void) {
	if (mcu.curx < mcu.minx) mcu.curx = mcu.minx;
	if (mcu.cury < mcu.miny) mcu.cury = mcu.miny;
	if (mcu.curx > mcu.maxx) mcu.curx = mcu.maxx;
	if (mcu.cury > mcu.maxy) mcu.cury = mcu.maxy;
}
static void mcu_cmd_set(void) {
	mcu.mode = (uint8_t)(mcu.command & 0x0F);
	/* a source that is switched off does not deliver a stale interrupt later */
	if (!(mcu.mode & MOUSE_MODE_VBL_IRQ)) mcu.intstate &= (uint8_t)~STATUS_IRQ_VBL;
	if ((mcu.mode & MOUSE_MODE_MOVED_IRQ) != MOUSE_MODE_MOVED_IRQ) mcu.intstate &= (uint8_t)~STATUS_IRQ_MOVEMENT;
	if ((mcu.mode & MOUSE_MODE_BUTTON_IRQ) != MOUSE_MODE_BUTTON_IRQ) mcu.intstate &= (uint8_t)~STATUS_IRQ_BUTTON;
	if (mcu.mode & MOUSE_MODE_VBL_IRQ) mcu.vbl_last = 0;    /* arm: the next vbl starts the count */
}
static void mcu_cmd_read(void) {
	uint8_t st = (uint8_t)(mcu.intstate & STATUS_MOVED);
	if (mcu.last_button0) st |= STATUS_WAS_BUTTON0;
	if (mcu.last_button1) st |= STATUS_WAS_BUTTON1;
	if (mcu.button0) st |= STATUS_IS_BUTTON0;
	if (mcu.button1) st |= STATUS_IS_BUTTON1;
	mcu.rbuf[4] = (uint8_t)mcu.curx;
	mcu.rbuf[3] = (uint8_t)(mcu.curx >> 8);
	mcu.rbuf[2] = (uint8_t)mcu.cury;
	mcu.rbuf[1] = (uint8_t)(mcu.cury >> 8);
	mcu.rbuf[0] = st;
	mcu.intstate = (uint8_t)(st & ~STATUS_MOVED);
	mcu.lastx = mcu.curx; mcu.lasty = mcu.cury;
	mcu.last_button0 = mcu.button0; mcu.last_button1 = mcu.button1;
	mcu.rpos = 5;                    /* five bytes: LX, HX, LY, HY, STATUS */
}
static void mcu_cmd_serve(void) {
	mcu.rbuf[0] = (uint8_t)(mcu.intstate & ~STATUS_MOVED);
	mcu.rpos = 1;
	mcu.intstate &= (uint8_t)~(STATUS_IRQ_VBL | STATUS_IRQ_MOVEMENT | STATUS_IRQ_BUTTON);
}
static void mcu_cmd_clear(void) { mcu.curx = mcu.cury = 0; }
static void mcu_cmd_pos(void) {
	mcu.curx = (int16_t)(mcu.wbuf[3] | (mcu.wbuf[2] << 8));
	mcu.cury = (int16_t)(mcu.wbuf[1] | (mcu.wbuf[0] << 8));
	mcu_clamp();
	mcu.lastx = mcu.curx; mcu.lasty = mcu.cury;
}
static void mcu_cmd_home(void) {
	mcu.curx = mcu.lastx = mcu.minx;
	mcu.cury = mcu.lasty = mcu.miny;
}
static void mcu_cmd_init(void) {
	mcu.maxx = mcu.maxy = 1023;
	mcu.minx = mcu.miny = 0;
	mcu_cmd_home();
	mcu.intstate &= (uint8_t)~(STATUS_IRQ_VBL | STATUS_IRQ_MOVEMENT | STATUS_IRQ_BUTTON);
}
/* Apple II Technical Notes Mouse #7: read a byte of the 68705 memory; $47-$4E are the clamp bounds */
static void mcu_cmd_readmem(void) {
	unsigned address = mcu.wbuf[1] | (mcu.wbuf[0] << 8);
	switch (address) {
	case 0x47: mcu.rbuf[0] = (uint8_t)(mcu.minx >> 8); break;
	case 0x48: mcu.rbuf[0] = (uint8_t)(mcu.miny >> 8); break;
	case 0x49: mcu.rbuf[0] = (uint8_t)mcu.minx; break;
	case 0x4A: mcu.rbuf[0] = (uint8_t)mcu.miny; break;
	case 0x4B: mcu.rbuf[0] = (uint8_t)(mcu.maxx >> 8); break;
	case 0x4C: mcu.rbuf[0] = (uint8_t)(mcu.maxy >> 8); break;
	case 0x4D: mcu.rbuf[0] = (uint8_t)mcu.maxx; break;
	case 0x4E: mcu.rbuf[0] = (uint8_t)mcu.maxy; break;
	default:   mcu.rbuf[0] = 0x00; break;
	}
	mcu.rpos = 1;
}
static void mcu_cmd_clamp(void) {
	int minc = (int16_t)(mcu.wbuf[3] | (mcu.wbuf[1] << 8));
	int maxc = (int16_t)(mcu.wbuf[2] | (mcu.wbuf[0] << 8));
	if (minc > maxc) {           /* a negative low bound: Apple firmware turns it into a centred window */
		int t = maxc;
		t += minc;
		maxc = (t >> 1) & 0xFFFF;
		minc = 0;
	}
	if (mcu.command & 0x01) { mcu.miny = minc; mcu.maxy = maxc; }
	else                    { mcu.minx = minc; mcu.maxx = maxc; }
	mcu_clamp();
}
static void mcu_cmd_time(void) { mcu.vbl_cycles = (mcu.command & 0x01) ? EU_50HZ_CYCLES : US_60HZ_CYCLES; }

static const char *mcu_cmd_name(uint8_t c) {
	switch (c & 0xF0) {
	case COMMAND_SETMOUSE:   return "SETMOUSE";
	case COMMAND_READMOUSE:  return "READMOUSE";
	case COMMAND_SERVEMOUSE: return "SERVEMOUSE";
	case COMMAND_CLEARMOUSE: return "CLEARMOUSE";
	case COMMAND_POSMOUSE:   return "POSMOUSE";
	case COMMAND_INITMOUSE:  return "INITMOUSE";
	case COMMAND_CLAMPMOUSE: return "CLAMPMOUSE";
	case COMMAND_HOMEMOUSE:  return "HOMEMOUSE";
	case COMMAND_TIMEMOUSE:  return "TIMEMOUSE";
	case COMMAND_RDMEMMOUSE: return "RDMEMMOUSE";
	default:                 return "?";
	}
}
static void mcu_execute(void) {
	if (tracing())
		fprintf(stderr, "mouse: PIA cmd $%02X (%s)  pos %d,%d  mode %d  btn %d\n",
		        mcu.command, mcu_cmd_name(mcu.command), mcu.curx, mcu.cury, mcu.mode, mcu.button0);
	switch (mcu.command & 0xF0) {
	case COMMAND_SETMOUSE:   mcu_cmd_set(); break;
	case COMMAND_READMOUSE:  mcu_cmd_read(); break;
	case COMMAND_SERVEMOUSE: mcu_cmd_serve(); break;
	case COMMAND_CLEARMOUSE: mcu_cmd_clear(); break;
	case COMMAND_POSMOUSE:   mcu_cmd_pos(); break;
	case COMMAND_INITMOUSE:  mcu_cmd_init(); break;
	case COMMAND_CLAMPMOUSE: mcu_cmd_clamp(); break;
	case COMMAND_HOMEMOUSE:  mcu_cmd_home(); break;
	case COMMAND_TIMEMOUSE:  mcu_cmd_time(); break;
	case COMMAND_RDMEMMOUSE: mcu_cmd_readmem(); break;
	case COMMAND_80: case COMMAND_A0: case COMMAND_B0: case COMMAND_C0:
	case COMMAND_D0: case COMMAND_E0: break;
	}
}
static void mcu_accept_data(void) {
	if (mcu.wpos) {
		mcu.wbuf[--mcu.wpos] = pia_porta();
	} else {
		mcu.command = pia_porta();
		switch (mcu.command & 0xF0) {
		case COMMAND_POSMOUSE:   mcu.wpos = 4; break;
		case COMMAND_CLAMPMOUSE: mcu.wpos = 4; break;
		case COMMAND_A0:         mcu.wpos = 1; break;
		case COMMAND_RDMEMMOUSE: mcu.wpos = 2; break;
		case COMMAND_TIMEMOUSE:
			switch (mcu.command & 0x0C) {
			case 0x04: mcu.wpos = 2; break;
			case 0x08: mcu.wpos = 1; break;
			case 0x0C: mcu.wpos = 3; break;
			default:   break;
			}
			break;
		default: break;
		}
	}
	if (mcu.wpos == 0) mcu_execute();
}
static void mcu_step(void) {
	uint8_t pb = pia_portb();
	if ((pb ^ mcu.last_portb) & PB_WRREQUEST) {
		if (pb & PB_WRREQUEST) {          /* rising edge: the 6502 writes a byte */
			if (mcu.rpos) mcu.rpos = 0;   /* pending output is lost */
			mcu_accept_data();
			pia_ib = (uint8_t)((pia_ib & ~PB_RDREADY) | PB_WRACK);
		} else {
			pia_ib &= (uint8_t)~PB_WRACK;  /* falling edge: acknowledge cleared */
		}
	}
	if (pb & PB_RDACK) {
		if (pia_ib & PB_RDREADY) {
			if (mcu.rpos > 0) mcu.rpos--;
			pia_ib &= (uint8_t)~PB_RDREADY;
		}
	} else if ((pb & (PB_WRACK | PB_WRREQUEST)) == 0) {
		if ((pia_ib & PB_RDREADY) == 0) {
			pia_ia = mcu.rpos > 0 ? mcu.rbuf[mcu.rpos - 1] : 0x00;
			pia_ib |= PB_RDREADY;
		}
	}
	mcu.last_portb = pb;
}
static void mcu_poll(void) { for (int i = 0; i < 4; i++) mcu_step(); }

static void bank_sync(void) {
	if (!have_rom) return;
	uint8_t pb = pia_portb();
	unsigned bank = (pb >> 1) & 7;
	if (bank == cur_bank) return;
	cur_bank = bank;
	memcpy(g_mouse_rom, rom2k + bank * 256, 256);
	if (g_mouse_slot) fetchSyncCx();     /* the slot ROM page changed: remap the execute view */
}

static void real_reset(void) {
	pia_ddra = pia_ora = pia_cra = 0;
	pia_ddrb = pia_orb = pia_crb = 0;
	pia_ia = pia_ib = 0;
	memset(&mcu, 0, sizeof mcu);
	mcu.vbl_cycles = US_60HZ_CYCLES;
	mcu.maxx = mcu.maxy = 1023;
	mcu.last_portb = 0;
	cur_bank = 0;
	memcpy(g_mouse_rom, rom2k, 256);
}

static void real_setup(void) {
	have_rom = 1;
	real_reset();
	if (tracing()) fprintf(stderr, "mouse: Apple Mouse card EPROM loaded (342-0270, PIA 6821 + 68705 model)\n");
}

static uint8_t real_io(uint16_t address, uint8_t value, int write) {
	unsigned reg = address & 3;
	uint8_t v = 0;
	if (write) {
		switch (reg) {
		case 0:
			if (pia_cra & 0x04) pia_ora = value; else pia_ddra = value;
			break;
		case 1: pia_cra = (uint8_t)(value & 0x3F); break;
		case 2:
			if (pia_crb & 0x04) pia_orb = value; else pia_ddrb = value;
			break;
		case 3: pia_crb = (uint8_t)(value & 0x3F); break;
		}
		mcu_poll();
		bank_sync();
	} else {
		v = pia_read(reg);
		mcu_poll();
		bank_sync();
	}
	return v;
}

/* ============================================================================ public interface */
void mouse_set_rom_dir(const char *dir) {
	if (!dir) { rom_dir[0] = 0; return; }
	snprintf(rom_dir, sizeof rom_dir, "%s", dir);
	if (g_mouse_slot && !have_rom && load_mouse_rom()) real_setup();
}

int mouse_init(int slot) {
	if (slot < 1 || slot > 7) return 0;
	g_mouse_slot = slot;
	have_rom = 0;
	if (load_mouse_rom()) real_setup();
	else stub_setup();
	return 1;
}

void mouse_reset(void) {
	if (have_rom) real_reset();
	else {
		s_mode = 0; s_irqflags = 0;
		s_down = s_down_at_read = s_moved = 0;
	}
}

int mouse_irq(void) {
	if (!g_mouse_slot) return 0;
	if (have_rom) return (mcu.intstate & (STATUS_IRQ_VBL | STATUS_IRQ_MOVEMENT | STATUS_IRQ_BUTTON)) != 0;
	return s_irqflags != 0;
}
int mouse_on(void) {
	if (!g_mouse_slot) return 0;
	if (have_rom) return (mcu.mode & MOUSE_MODE_ENABLED) != 0;
	return (s_mode & MODE_ON) != 0;
}

void mouse_tick(unsigned ticks) {
	if (!g_mouse_slot) return;
	if (have_rom) {
		if (!(mcu.mode & MOUSE_MODE_VBL_IRQ)) return;
		if (!mcu.vbl_last) { mcu.vbl_last = ticks; return; }
		if (ticks - mcu.vbl_last < mcu.vbl_cycles) return;
		mcu.vbl_last += mcu.vbl_cycles;
		if (ticks - mcu.vbl_last >= mcu.vbl_cycles) mcu.vbl_last = ticks;    /* the clock jumped: do not catch up */
		mcu.intstate |= STATUS_IRQ_VBL;
		return;
	}
	s_ticks_now = ticks;
	if (ticks - s_vbl_last < VBL_CYCLES) return;
	s_vbl_last += VBL_CYCLES;
	if (ticks - s_vbl_last >= VBL_CYCLES) s_vbl_last = ticks;
	if ((s_mode & (MODE_ON | MODE_VBL)) == (MODE_ON | MODE_VBL)) s_raise_irq(ST_VBL);
}

uint8_t mouse_io(uint16_t address, uint8_t value, int write) {
	if (!g_mouse_slot) return 0;
	if (have_rom) return real_io(address, value, write);
	return stub_io(address, value, write, s_ticks_now);
}

void mouse_move_rel(int dx, int dy) {
	if (!g_mouse_slot) return;
	if (tracing()) fprintf(stderr, "mouse: host motion %d,%d (%s)\n", dx, dy, mouse_on() ? "on" : "card off, dropped");
	if (!mouse_on() || (!dx && !dy)) return;
	if (!have_rom) {
		int x = clampi(s_mx + dx, s_minx, s_maxx), y = clampi(s_my + dy, s_miny, s_maxy);
		if (x == s_mx && y == s_my) return;
		s_mx = x; s_my = y; s_moved = 1;
		if (s_mode & MODE_MOVE) s_raise_irq(ST_MOVE);
		return;
	}
	int oldx = mcu.curx, oldy = mcu.cury;
	long nx = (long)mcu.curx + dx, ny = (long)mcu.cury + dy;
	mcu.curx = (int)(nx < mcu.minx ? mcu.minx : nx > mcu.maxx ? mcu.maxx : nx);
	mcu.cury = (int)(ny < mcu.miny ? mcu.miny : ny > mcu.maxy ? mcu.maxy : ny);
	if (mcu.curx != oldx || mcu.cury != oldy) {
		mcu.intstate |= STATUS_MOVED;
		if ((mcu.mode & MOUSE_MODE_MOVED_IRQ) == MOUSE_MODE_MOVED_IRQ) mcu.intstate |= STATUS_IRQ_MOVEMENT;
	}
}

void mouse_move_abs(int x, int y, int w, int h) {
	if (!g_mouse_slot) return;
	if (!mouse_on() || w < 2 || h < 2) return;
	if (!have_rom) {
		int nx = s_minx + (int)((long)clampi(x, 0, w - 1) * (s_maxx - s_minx) / (w - 1));
		int ny = s_miny + (int)((long)clampi(y, 0, h - 1) * (s_maxy - s_miny) / (h - 1));
		if (nx == s_mx && ny == s_my) return;
		s_mx = nx; s_my = ny; s_moved = 1;
		if (s_mode & MODE_MOVE) s_raise_irq(ST_MOVE);
		return;
	}
	int nx = mcu.minx + (int)((long)clampi(x, 0, w - 1) * (mcu.maxx - mcu.minx) / (w - 1));
	int ny = mcu.miny + (int)((long)clampi(y, 0, h - 1) * (mcu.maxy - mcu.miny) / (h - 1));
	nx = clampi(nx, mcu.minx, mcu.maxx); ny = clampi(ny, mcu.miny, mcu.maxy);
	if (nx == mcu.curx && ny == mcu.cury) return;
	mcu.curx = nx; mcu.cury = ny;
	mcu.intstate |= STATUS_MOVED;
	if ((mcu.mode & MOUSE_MODE_MOVED_IRQ) == MOUSE_MODE_MOVED_IRQ) mcu.intstate |= STATUS_IRQ_MOVEMENT;
}

void mouse_button(int d) {
	if (!g_mouse_slot) return;
	if (!mouse_on()) return;
	if (!have_rom) {
		if (d == s_down) return;
		s_down = d;
		if (s_mode & MODE_BTN) s_raise_irq(ST_BTN);
		return;
	}
	d = d ? 1 : 0;
	if (d == mcu.button0) return;
	mcu.button0 = d;
	if ((mcu.mode & MOUSE_MODE_BUTTON_IRQ) == MOUSE_MODE_BUTTON_IRQ) mcu.intstate |= STATUS_IRQ_BUTTON;
}
