/* vera.c -- find the VERA card's slot: A2VERA or VERA Module RBL-A2 (see vera.h). */

#include "vera.h"

volatile unsigned char *vera = (volatile unsigned char *)0xC400;
unsigned char vera_slot = 0;

void vera_dc_frame(unsigned char dcsel, unsigned char *out)
{
    volatile unsigned char *p = vera;

    p[5] = (unsigned char)(dcsel << 1);
    out[0] = p[9];
    out[1] = p[10];
    out[2] = p[11];
    out[3] = p[12];
    p[5] = 0x00;
}

unsigned char vera_identify(vera_ident_t *id)
{
    unsigned char f[4];

    id->family = VERA_FAMILY_NONE;
    id->major = id->minor = id->build = id->iface = id->caps = id->nregs = 0;
    vera_dc_frame(63, f);
    if (f[0] != 'V')
        return VERA_FAMILY_NONE;
    id->major = f[1];
    id->minor = f[2];
    id->build = f[3];
    vera_dc_frame(62, f);
    if (f[0] == 'B' && f[1] == 'L' && f[2] == 'I' && f[3] == 'T') {
        id->family = VERA_FAMILY_BLIT;
        vera_dc_frame(61, f);
        id->iface = f[0];
        id->caps = f[1];
        id->nregs = f[2];
    } else if (f[0] == 'Q' && f[1] == 'D' && f[2] == 'R' && f[3] == 'W') {
        id->family = VERA_FAMILY_QD;
        vera_dc_frame(61, f);
        id->iface = f[0];
        id->caps = f[1];
        id->nregs = 0;
    } else if (id->major >= 47) {
        id->family = VERA_FAMILY_STOCK;
    }
    return id->family;
}

/* the slot scan of vera_detect(), vera_detect_blit() and vera_detect_qd(): blit = 0 takes a VERA (DCSEL
   63 reads 'V' and a major >= 47), blit = 1 a VEBRA (DCSEL 62 reads 'BLIT'), blit = 2 a VERAQD ('QDRW') */
static unsigned char vera_scan(unsigned char blit, vera_ident_t *id)
{
    unsigned char s, v, m;
    volatile unsigned char *p;

    for (s = 1; s <= 7; ++s) {
        p = (volatile unsigned char *)(0xC000u + ((unsigned)s << 8));
        /* only reads here: a disk controller's firmware is left alone ... */
        if (p[1] == 0x20 && p[3] == 0x00 && p[5] == 0x03) {
            /* ... unless it is the VERA Module RBL-A2's: after a reset its ProDOS
               slot ROM ("VERAS" at $CnF0) hides the VERA; $C0nF bit 0 = 1 puts
               the VERA at $Cn00-$Cn1F (the ROM above $Cn1F stays) */
            if (p[0xF0] != 'V' || p[0xF1] != 'E' || p[0xF2] != 'R' ||
                p[0xF3] != 'A' || p[0xF4] != 'S')
                continue;
            *(volatile unsigned char *)(0xC08Fu + ((unsigned)s << 4)) = 0x01;
        }
        /* an empty slot reads the floating bus, which can show anything once:
           CTRL must read back what was written, the identity twice */
        p[5] = 0x7E;                    /* CTRL: DCSEL 63 */
        if (p[5] != 0x7E)
            continue;
        v = p[9];
        m = p[10];
        p[5] = 0x00;
        if (p[5] != 0x00 || v != 'V' || (!blit && m < 47))
            continue;
        p[5] = 0x7E;
        if (p[9] != v || p[10] != m || p[5] != 0x7E) {
            p[5] = 0x00;
            continue;
        }
        p[5] = 0x00;
        vera = p;
        vera_slot = s;
        if (blit) {
            /* the family, as the VEBRA's bitstream answers it, twice too */
            vera_ident_t i;

            const unsigned char want = blit == 2 ? VERA_FAMILY_QD : VERA_FAMILY_BLIT;

            if (vera_identify(&i) != want || vera_identify(&i) != want) {
                vera = (volatile unsigned char *)0xC400;
                vera_slot = 0;
                continue;
            }
            if (id)
                *id = i;
        }
        vera_io_init((unsigned char)(0xC0 + s));
        VERA_ADDR_L = 0;
        VERA_ADDR_M = 0;
        VERA_ADDR_H = 0;
        return s;
    }
    return 0;
}

unsigned char vera_detect(void)
{
    return vera_scan(0, 0);
}

unsigned char vera_detect_blit(vera_ident_t *id)
{
    return vera_scan(1, id);
}

unsigned char vera_detect_qd(vera_ident_t *id)
{
    return vera_scan(2, id);
}

void vera_wait_vsync(void)
{
    VERA_ISR = VERA_ISR_VSYNC;          /* clear a VSYNC already pending */
    while (!(VERA_ISR & VERA_ISR_VSYNC))
        ;
}
