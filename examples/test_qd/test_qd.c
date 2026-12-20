/* test_qd.c - VERAQD (VERA qd-0.1 bitstream) test: the QuickDraw engine, the power-on desktop, the
 * discovery frames, the command stream, the pictures, the interrupt, the cursor and the colours, seen
 * from the Apple II.  The Apple II counterpart of the C64 program of VICE's check (OpenGEOS
 * tests/vice_veraqd_prg.c) and of the first sections of VERA_ATARI_PBI's vera-tests/test_qd.c.
 *
 * Booted by sdk/boot.s, no DOS: finds the VERAQD in any slot (vera_detect_qd); output goes to the
 * Apple screen.  Run it with `a2emu --veraqd` / `a2run --veraqd`, or on a board with the qd-0.1
 * bitstream.  It needs the card right after the power-on (it checks the desktop the engine paints), so
 * start it from a cold start.
 *
 * Every command is checked against a result worked out by hand, read back through the VERA data port
 * or as the answer of the engine.  At the end it leaves a small scene on the VERAQD screen: the colours
 * col0 = $00F (blue) and col1 = $FF0 (yellow), black and erased rectangles, a picture run again with one
 * command, and the cursor over two squares (make test compares the window with what it must show), and
 * waits for a key.
 *
 * Writes to DATA0 and to QD_FIFO go through vera_w0() / VERA_POKE(): a store through the `vera` pointer
 * reads the register first on the NMOS 6502, which would step the address / pop an answer byte (vera.h).
 */

#include <conio.h>
#include <string.h>
#include "vera.h"

#define V_ADDR_L VERA_ADDR_L
#define V_ADDR_M VERA_ADDR_M
#define V_ADDR_H VERA_ADDR_H
#define V_DATA0  VERA_DATA0
#define V_CTRL   VERA_CTRL
#define V_IEN    VERA_IEN
#define V_ISR    VERA_ISR
#define V_DC0    VERA_REG(0x09)
#define QD_STAT  VERA_RO(0x0E)
#define QD_FREE  VERA_RO(0x0F)
#define QD_RCNT  VERA_RO(0x10)

#define ST_BUSY   0x80
#define ST_RESULT 0x20

#define OP_INIT_PORT   0x01
#define OP_FRAME_RECT  0x10
#define OP_PAINT_RECT  0x11
#define OP_ERASE_RECT  0x12
#define OP_INVERT_RECT 0x13
#define OP_FILL_RECT   0x14
#define OP_GET_PIXEL   0x1F
#define OP_CURSOR_SHAPE 0x69
#define OP_VIDEO_COLORS 0x6B
#define OP_IRQ         0x6E
#define OP_VERSION     0x6F
#define OP_REC_BEGIN   0x70
#define OP_REC_END     0x71
#define OP_EXEC_LIST   0x72
#define OP_SYNC        0x7E
#define OP_ECHO        0x7F

#define PICTURE 0x10000ul               /* where the pictures go: above the bitmap, below the engine's scratch */
#define CURSOR  0x10100ul               /* the image of the cursor: 64 bytes at a multiple of 64 */

#define printf cprintf
#define NL "\r\n"

static unsigned char g_pass, g_fail, g_lines;
static const char *g_section = "";

static void section(const char *name)
{
    g_section = name;
    printf("%s ", name);
}

static void check(const char *name, unsigned char ok, unsigned int got, unsigned int exp)
{
    if (ok) {
        g_pass++;
        return;
    }
    if (g_lines >= 20) {
        printf("-- press a key --\r\n");
        cgetc();
        g_lines = 0;
    }
    printf("FAIL %s %s\r\n     got %u exp %u\r\n", g_section, name, got, exp);
    g_lines += 2;
    g_fail++;
}

/* ---- the command stream ---- */
static void put(unsigned char b)       /* a byte of the command stream, when the FIFO has room */
{
    while (QD_FREE == 0)
        ;
    VERA_POKE(0x0D, b);
}

static void w16(int v)
{
    put((unsigned char)v);
    put((unsigned char)((unsigned)v >> 8));
}

static void rectc(int t, int l, int b, int r)
{
    w16(t);
    w16(l);
    w16(b);
    w16(r);
}

static void addr24(unsigned long a)
{
    w16((int)a);
    put((unsigned char)(a >> 16));
}

static void qd_idle(void)              /* BUSY clear: the queue is empty and nothing is running */
{
    while (QD_STAT & ST_BUSY)
        ;
}

static unsigned char answer(void)
{
    while (!(QD_STAT & ST_RESULT))
        ;
    return VERA_RO(0x0D);
}

/* ---- VRAM through ADDR0 / DATA0 ---- */
static void vset(unsigned long a, unsigned char inc)
{
    V_CTRL = 0;
    V_ADDR_L = (unsigned char)a;
    V_ADDR_M = (unsigned char)(a >> 8);
    V_ADDR_H = (unsigned char)(((a >> 16) & 1) | inc);
}

static unsigned char vpeek(unsigned long a)
{
    vset(a, 0);
    return V_DATA0;
}

static unsigned char get_pixel(int h, int v)
{
    put(OP_GET_PIXEL);
    w16(h);
    w16(v);
    return answer();
}

/* ---- the sections ---- */
static void t_discovery(const vera_ident_t *id)
{
    unsigned char f[4];

    section("discovery");
    check("family is the qd bitstream", id->family == VERA_FAMILY_QD, id->family, VERA_FAMILY_QD);
    check("release 0.1 build 1", id->major == 0 && id->minor == 1 && id->build == 1, id->major * 100 + id->minor * 10 + id->build, 11);
    check("interface 1", id->iface == 1, id->iface, 1);
    check("capabilities $FF", id->caps == 0xFF, id->caps, 0xFF);
    vera_dc_frame(62, f);
    check("DCSEL 62 reads QDRW", f[0] == 'Q' && f[1] == 'D' && f[2] == 'R' && f[3] == 'W', f[0], 'Q');
    vera_dc_frame(61, f);
    check("DCSEL 61 reads 1, $FF, 0, 0", f[0] == 1 && f[1] == 0xFF && f[2] == 0 && f[3] == 0, f[1], 0xFF);
}

static void t_desktop(void)
{
    unsigned char a, b;

    section("desktop");
    qd_idle();
    check("the engine is idle after the desktop (BUSY clear)", (QD_STAT & ST_BUSY) == 0, QD_STAT, 0);
    V_CTRL = 0;
    check("the engine turned the VGA output on (DC_VIDEO 1)", (V_DC0 & 3) == 1, V_DC0, 1);
    a = vpeek(100ul * 80);
    b = vpeek(101ul * 80);
    check("the desktop is a grey pattern (two rows differ by $FF)", (a ^ b) == 0xFF, a, b);
}

static void t_engine(void)
{
    unsigned char i, a, b, ok;

    section("engine");
    put(OP_VERSION);
    a = answer();
    b = answer();
    check("GET_VERSION: interface 1, pictures", a == 1 && b == 1, a * 256 + b, 257);
    put(OP_SYNC);
    check("SYNC answers $55", answer() == 0x55, 0, 0x55);
    put(OP_ECHO);
    put(0xA7);
    check("ECHO answers its byte", answer() == 0xA7, 0, 0xA7);

    put(OP_INIT_PORT);                  /* the port: the whole screen */
    addr24(0);
    w16(80);
    rectc(0, 0, 480, 640);

    put(OP_FILL_RECT);                  /* FILL_RECT 8, 8 - 10, 72 with $FF */
    rectc(8, 8, 10, 72);
    for (i = 0; i < 8; i++)
        put(0xFF);
    qd_idle();
    ok = 1;
    for (i = 1; i <= 8; i++)
        if (vpeek(8ul * 80 + i) != 0xFF || vpeek(9ul * 80 + i) != 0xFF)
            ok = 0;
    check("FILL_RECT: 64 x 2 pixels of $FF", ok, 0, 1);
    check("FILL_RECT: not before it", vpeek(8ul * 80) != 0xFF, vpeek(8ul * 80), 0);
    check("FILL_RECT: not after it", vpeek(8ul * 80 + 9) != 0xFF, vpeek(8ul * 80 + 9), 0);

    put(OP_ERASE_RECT);                 /* ERASE_RECT 20, 8 - 24, 72: white */
    rectc(20, 8, 24, 72);
    qd_idle();
    ok = 1;
    for (i = 1; i <= 8; i++)
        if (vpeek(20ul * 80 + i) != 0 || vpeek(23ul * 80 + i) != 0)
            ok = 0;
    check("ERASE_RECT: 64 x 4 pixels of 0", ok, 0, 1);

    put(OP_ERASE_RECT);                 /* the desktop is a grey pattern: white first, where the pixels are looked at */
    rectc(28, 90, 48, 160);
    put(OP_PAINT_RECT);                 /* PAINT_RECT 30, 100 - 40, 120: black; GET_PIXEL sees it */
    rectc(30, 100, 40, 120);
    put(OP_INVERT_RECT);                /* INVERT_RECT 35, 110 - 45, 130 */
    rectc(35, 110, 45, 130);
    check("PAINT_RECT: a pixel inside", get_pixel(105, 32) == 1, 0, 1);
    check("INVERT_RECT: white becomes black", get_pixel(125, 42) == 1, 0, 1);
    check("INVERT_RECT: black becomes white", get_pixel(115, 37) == 0, 0, 0);
    check("outside the rectangles is white", get_pixel(150, 32) == 0, 0, 0);
}

static void t_pictures(void)
{
    unsigned char a, b, i;
    unsigned int len;

    section("pictures");
    put(OP_REC_BEGIN);                  /* room for 64 bytes at $10000 */
    addr24(PICTURE);
    w16(64);
    put(OP_PAINT_RECT);                 /* PAINT_RECT 40, 8 - 44, 72 */
    rectc(40, 8, 44, 72);
    put(OP_GET_PIXEL);                  /* the answer is given while recording */
    w16(20);
    w16(41);
    put(OP_REC_END);
    check("the pixel while recording", answer() == 1, 0, 1);
    a = answer();
    b = answer();
    len = a | ((unsigned int)b << 8);
    check("REC_END: 9 + 5 bytes recorded", len == 14, len, 14);
    qd_idle();
    check("the picture is on the screen as drawn", vpeek(40ul * 80 + 1) == 0xFF, 0, 1);
    put(OP_ERASE_RECT);
    rectc(40, 8, 44, 72);
    qd_idle();
    check("erased", vpeek(40ul * 80 + 1) == 0, 0, 1);
    put(OP_EXEC_LIST);                  /* the 14 bytes of the list, with its pixel answer again */
    addr24(PICTURE);
    w16(14);
    check("EXEC_LIST answers the pixel again", answer() == 1, 0, 1);
    qd_idle();
    check("EXEC_LIST draws it again", vpeek(40ul * 80 + 1) == 0xFF, 0, 1);
    put(OP_REC_BEGIN);                  /* a record that does not fit: room for 5 bytes */
    addr24(PICTURE + 0x40ul);
    w16(5);
    put(OP_PAINT_RECT);
    rectc(60, 8, 62, 72);
    put(OP_REC_END);
    a = answer();
    b = answer();
    check("a record that does not fit answers 0", a == 0 && b == 0, a + b, 0);
    put(OP_SYNC);
    check("the engine goes on after it (SYNC)", answer() == 0x55, 0, 0x55);
    qd_idle();
    check("the drawing was done all the same", vpeek(60ul * 80 + 1) == 0xFF, 0, 1);
    i = 0;
    (void)i;
}

static void t_irq(void)
{
    unsigned char s;

    section("irq");
    __asm__("sei");                     /* the card's IRQ would reach the CPU: this test polls */
    V_ISR = 0x08;
    s = V_ISR;
    check("ISR bit 3 cleared by writing 8", (s & 8) == 0, s, 0);
    put(OP_ECHO);
    put(1);
    answer();
    qd_idle();
    s = V_ISR;
    check("ISR bit 3 set when the engine becomes idle", (s & 8) == 8, s, 8);
    V_ISR = 0x08;
    s = V_ISR;
    check("ISR bit 3 cleared again", (s & 8) == 0, s, 0);
    put(OP_IRQ);
    qd_idle();
    s = V_ISR;
    check("ISR bit 3 set by the IRQ command", (s & 8) == 8, s, 8);
    V_ISR = 0x08;
    V_IEN = 0x08;
    s = V_IEN;
    check("IEN bit 3 reads back", (s & 0x0F) == 8, s, 8);
    V_IEN = 0;
    __asm__("cli");
}

/* the scene the script compares: colours, rectangles, a picture run again, the cursor */
static void scene(void)
{
    unsigned char i;

    put(OP_VIDEO_COLORS);
    w16(0x00F);                         /* col0 blue */
    w16(0xFF0);                         /* col1 yellow */
    put(OP_ERASE_RECT);                 /* white (col0) over black (col1) */
    rectc(192, 192, 208, 224);
    put(OP_PAINT_RECT);
    rectc(208, 192, 224, 224);
    vset(CURSOR, 0x10);                 /* the image: the left 8 pixels set; the mask: the upper 8 rows only */
    for (i = 0; i < 16; i++) {
        vera_w0(0xFF);
        vera_w0(0x00);
    }
    for (i = 0; i < 16; i++) {
        vera_w0(i < 8 ? 0xFF : 0x00);
        vera_w0(0x00);
    }
    put(OP_CURSOR_SHAPE);
    addr24(CURSOR);
    VERA_POKE(0x16, 200);               /* CUR_X, CUR_Y, on */
    VERA_POKE(0x17, 0);
    VERA_POKE(0x18, 200);
    VERA_POKE(0x19, 0);
    VERA_POKE(0x15, 1);
    qd_idle();
}

int main(void)
{
    vera_ident_t id;

    clrscr();
    if (!vera_detect_qd(&id)) {
        printf("ERROR: no VERAQD (qd-0.1) card found." NL);
        printf("Cold start with: --veraqd" NL);
        return 1;
    }
    printf("VERAQD test (slot %u)" NL, vera_slot);
    printf("====================" NL);
    t_discovery(&id);
    t_desktop();
    t_engine();
    t_pictures();
    t_irq();
    scene();

    printf(NL "PASS %u, FAIL %u" NL, g_pass, g_fail);
    printf(g_fail ? "TEST FAILED" NL : "ALL TESTS PASSED" NL);
    printf("(the scene is on the VERAQD screen)" NL);
    for (;;)
        ;
}
