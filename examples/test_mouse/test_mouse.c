/* test_mouse.c - the AppleMouse II card of a2emu (--mouse SLOT), seen from the Apple II: the identification bytes, the firmware
 * routines (INITMOUSE, SETMOUSE, READMOUSE, POSMOUSE, CLAMPMOUSE, HOMEMOUSE, CLEARMOUSE, SERVEMOUSE), the status byte, and the
 * interrupts (movement, button, vertical blank).  The motion comes from a script of a2run (test_mouse.ev: mdx, mdy, mb): the
 * program waits for each step by polling, so it does not depend on when it starts.
 *
 * Booted by sdk/boot.s, no DOS.  Run it with the card in slot 2:  a2run --mouse 2 --input test_mouse.ev ...  (make test).
 * The last line of the screen says ALL TESTS PASSED, or the number of checks that failed, after the names of the failed ones.
 */
#include <conio.h>
#include <string.h>

extern unsigned char mf_slot, mf_entry, mf_a, mirq_count, mirq_seen;
unsigned char mfw(void);
void __fastcall__ mirq_install(unsigned char slot);
void irq_on(void);
void irq_off(void);

#define SETMOUSE   0x12
#define SERVEMOUSE 0x13
#define READMOUSE  0x14
#define CLEARMOUSE 0x15
#define POSMOUSE   0x16
#define CLAMPMOUSE 0x17
#define HOMEMOUSE  0x18
#define INITMOUSE  0x19

#define HOLE(base) (*(volatile unsigned char *)((base) + mf_slot))
#define HOLE0(a)   (*(volatile unsigned char *)(a))
#define XL 0x0478
#define YL 0x04F8
#define XH 0x0578
#define YH 0x05F8
#define ST 0x0778
#define MD 0x07F8

static unsigned char g_pass, g_fail, g_lines;

static void check(const char *name, int cond)
{
    if (cond) { g_pass++; return; }
    g_fail++;
    if (g_lines < 14) { cprintf("FAIL %s\r\n", name); g_lines++; }
}

static unsigned char fw(unsigned char entry, unsigned char a)       /* 1 = error (carry set) */
{
    mf_entry = entry; mf_a = a;
    return mfw();
}
static int rd16(unsigned lo, unsigned hi) { return (int)(HOLE(lo) | (HOLE(hi) << 8)); }
static int px(void) { return rd16(XL, XH); }
static int py(void) { return rd16(YL, YH); }
static unsigned char status(void) { return HOLE(ST); }
static void read_mouse(void) { fw(READMOUSE, 0); }

static void set_pos(int x, int y)
{
    HOLE(XL) = (unsigned char)x; HOLE(XH) = (unsigned char)(x >> 8);
    HOLE(YL) = (unsigned char)y; HOLE(YH) = (unsigned char)(y >> 8);
    fw(POSMOUSE, 0);
}
static void clamp(unsigned char axis, int lo, int hi)           /* the limits are in the holes of slot 0 */
{
    HOLE0(XL) = (unsigned char)lo; HOLE0(XH) = (unsigned char)(lo >> 8);
    HOLE0(YL) = (unsigned char)hi; HOLE0(YH) = (unsigned char)(hi >> 8);
    fw(CLAMPMOUSE, axis);
}

void wait_frame(void);

/* waits by polling, for at most n frames; 1 = what was waited for happened */
static unsigned char wait_px(int from)                          /* the position X is not `from` any more */
{
    unsigned t;
    for (t = 0; t < 500; t++) { read_mouse(); if (px() != from) return 1; wait_frame(); }
    return 0;
}
static unsigned char wait_status(unsigned char mask, unsigned char val)
{
    unsigned t;
    for (t = 0; t < 500; t++) { read_mouse(); if ((status() & mask) == val) return 1; wait_frame(); }
    return 0;
}
static unsigned char wait_irq(unsigned char c)                  /* an interrupt of the card was served */
{
    unsigned t;
    for (t = 0; t < 500; t++) { if (mirq_count != c) return 1; wait_frame(); }
    return 0;
}
static void wait_n(unsigned n) { while (n--) wait_frame(); }

static int found(void)                                          /* the slot of the card, by the signature of Apple's note */
{
    unsigned char s;
    for (s = 7; s >= 1; s--) {
        const unsigned char *p = (const unsigned char *)(0xC000 + s * 0x100);
        if (s != 3 && p[0x05] == 0x38 && p[0x07] == 0x18 && p[0x0B] == 0x01 && p[0x0C] == 0x20) { mf_slot = s; return 1; }
    }
    return 0;
}

int main(void)
{
    const unsigned char *rom;
    int x, y;
    unsigned char c;

    clrscr();
    cputs("AppleMouse II card test\r\n");
    if (!found()) { cputs("FAIL no card found (a2run --mouse 2)\r\n"); for (;;) ; }
    rom = (const unsigned char *)(0xC000 + mf_slot * 0x100);
    cprintf("card in slot %d\r\n", mf_slot);

    /* identification */
    check("ROM $CnFB = $D6", rom[0xFB] == 0xD6);
    check("entry table", rom[SETMOUSE] && rom[SERVEMOUSE] && rom[READMOUSE] && rom[CLEARMOUSE] && rom[POSMOUSE] && rom[CLAMPMOUSE] && rom[HOMEMOUSE] && rom[INITMOUSE]);

    /* INITMOUSE, SETMOUSE */
    check("INITMOUSE ok", fw(INITMOUSE, 0) == 0);
    read_mouse();
    check("INIT 0,0", px() == 0 && py() == 0);
    check("INIT status 0", status() == 0);

    /* Direct PIA access: only with the real EPROM (its $Cn00 starts with BIT $FF58, not the stub's RTS). */
    if (rom[0] != 0x60) {                               /* the real PIA: write/read port A and CRA */
        volatile unsigned char *p = (volatile unsigned char *)(0xC080 + 16 * mf_slot);
        unsigned char c = p[1], o = p[0], t;
        p[0] = 0xA5; t = p[0];
        p[1] = (unsigned char)(c ^ 0x20);
        check("PIA write", t == 0xA5 && (p[1] & 0x3F) == ((c ^ 0x20) & 0x3F));
        p[1] = c; p[0] = o;
    }
    check("SETMOUSE 1 ok", fw(SETMOUSE, 1) == 0);
    check("mode hole", HOLE(MD) == 1);
    check("SETMOUSE $10 error", fw(SETMOUSE, 0x10) == 1);
    check("mode kept", HOLE(MD) == 1);
    check("SERVEMOUSE idle", fw(SERVEMOUSE, 0) == 1);

    /* clamps and position */
    clamp(0, 0, 639);
    clamp(1, 0, 479);
    set_pos(320, 240);
    read_mouse();
    check("POSMOUSE 320,240", px() == 320 && py() == 240);
    set_pos(5000, -7);
    read_mouse();
    check("POSMOUSE clamps", px() == 639 && py() == 0);
    fw(HOMEMOUSE, 0);
    read_mouse();                                               /* the real firmware leaves the holes to READMOUSE */
    check("HOMEMOUSE min", px() == 0 && py() == 0);
    fw(CLEARMOUSE, 0);
    check("CLEARMOUSE: 0,0", px() == 0 && py() == 0);
    set_pos(320, 240);
    read_mouse();                                               /* moved was set by nothing: the host did not move yet */
    read_mouse();
    check("status quiet", (status() & 0x20) == 0);

    /* the motion of the script, polled (the interrupts are off) */
    cputs("waiting for motion...\r\n");
    check("motion arrives", wait_px(320));
    x = px(); y = py();
    check("motion +50,-30", x == 370 && y == 210);
    check("moved bit", (status() & 0x20) != 0);
    read_mouse();
    check("moved bit clears", (status() & 0x20) == 0);
    check("saturates high", wait_px(370) && px() == 639 && py() == 479);
    check("saturates low", wait_px(639) && px() == 0 && py() == 0);

    /* the button */
    check("button down", wait_status(0x80, 0x80));
    check("not yet was down", (status() & 0x40) == 0);
    read_mouse();
    check("button held: was down", (status() & 0xC0) == 0xC0);
    check("button up", wait_status(0x80, 0));
    check("button up: was down", (status() & 0x40) != 0);
    read_mouse();
    check("was down clears", (status() & 0x40) == 0);

    /* the interrupts */
    mirq_install(mf_slot);
    fw(SETMOUSE, 0x09);                                         /* on, vertical blank */
    irq_on();
    c = mirq_count;
    wait_n(30);
    check("VBL interrupts", (unsigned char)(mirq_count - c) >= 20);
    check("VBL cause", (mirq_seen & 0x08) != 0);
    irq_off();
    fw(SETMOUSE, 0x03);                                         /* on, movement */
    mirq_seen = 0; c = mirq_count;
    irq_on();
    check("movement interrupt", wait_irq(c));
    check("movement cause", (mirq_seen & 0x0E) == 0x02);
    irq_off();
    fw(SETMOUSE, 0x05);                                         /* on, button */
    mirq_seen = 0; c = mirq_count;
    irq_on();
    check("button interrupt", wait_irq(c));
    check("button cause", (mirq_seen & 0x0E) == 0x04);
    c = mirq_count;
    check("button up interrupt", wait_irq(c));
    irq_off();
    check("SERVEMOUSE done", fw(SERVEMOUSE, 0) == 1);

    /* off: the host motion is dropped; on: it counts again */
    fw(SETMOUSE, 0);
    set_pos(320, 240);
    wait_n(100);
    read_mouse();
    check("off: no motion", px() == 320 && py() == 240);
    fw(SETMOUSE, 1);
    check("on again: motion", wait_px(320));

    cprintf("\r\nPASS %d, FAIL %d\r\n", g_pass, g_fail);
    cputs(g_fail ? "SOME TESTS FAILED" : "ALL TESTS PASSED");
    for (;;)
        ;
}
