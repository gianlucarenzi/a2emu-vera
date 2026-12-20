/* vera. h -- Commander X16 VERA video/audio module emulation Ported from the Commander X16... */

#ifndef VC_H
#define VC_H

#include <stdint.h>
#include <stdbool.h>

/* VRAM size */
#define VC_VRAM_SIZE  (128 * 1024)

/* Display dimensions */
#define VC_SCREEN_W   640
#define VC_SCREEN_H   480

/* Register offsets (from base address) */
#define VC_ADDR_L       0x00
#define VC_ADDR_M       0x01
#define VC_ADDR_H       0x02
#define VC_DATA0        0x03
#define VC_DATA1        0x04
#define VC_CTRL         0x05
#define VC_IEN          0x06
#define VC_ISR          0x07
#define VC_IRQLINE_L    0x08
#define VC_DC_VIDEO     0x09
#define VC_DC_HSCALE    0x0A
#define VC_DC_VSCALE    0x0B
#define VC_DC_BORDER    0x0C
#define VC_L0_CONFIG    0x0D
#define VC_L0_MAPBASE   0x0E
#define VC_L0_TILEBASE  0x0F
#define VC_L0_HSCROLL_L 0x10
#define VC_L0_HSCROLL_H 0x11
#define VC_L0_VSCROLL_L 0x12
#define VC_L0_VSCROLL_H 0x13
#define VC_L1_CONFIG    0x14
#define VC_L1_MAPBASE   0x15
#define VC_L1_TILEBASE  0x16
#define VC_L1_HSCROLL_L 0x17
#define VC_L1_HSCROLL_H 0x18
#define VC_L1_VSCROLL_L 0x19
#define VC_L1_VSCROLL_H 0x1A
#define VC_AUDIO_CTRL   0x1B
#define VC_AUDIO_RATE   0x1C
#define VC_AUDIO_DATA   0x1D
#define VC_SPI_DATA     0x1E
#define VC_SPI_CTRL     0x1F

/* IEN/ISR bits */
#define VC_IRQ_VSYNC  0x01
#define VC_IRQ_LINE   0x02
#define VC_IRQ_SPRCOL 0x04
#define VC_IRQ_AFLOW  0x08

typedef struct vc_s {
    /* Framebuffer for SDL display (BGRA / SDL_PIXELFORMAT_RGB888) */
    uint32_t *framebuffer;

    /* Frame counter (incremented on vsync) */
    int frame_count;

    /* IRQ output state */
    int irq_out;
} vc_t;

/* Initialize VERA to power-on state */
void vc_init(vc_t *v);

/* VEBRA (Versatile Embedded Blitter Retro Adapter): the same board with the blit-0.1
 * bitstream instead of VERA 48.0.1 (vebra_blit.h).  For the software it is a VERA with a
 * fixed 640 x 480 1 bpp screen, a desktop painted at power-on, a blitter in $1B-$1D (where the
 * VERA has the audio registers), no audio and no FX but FX_CTRL.  vc_set_vebra() chooses the
 * bitstream and powers the chip on again, so call it before the machine runs. */
void vc_set_vebra(int on);
int  vc_is_vebra(void);

/* VERAQD: the same board with the qd-0.1 bitstream (veraqd.h): for the software a VERA with a fixed
 * 640 x 480 1 bpp screen and a 16 x 16 cursor, a desktop painted at power-on and a QuickDraw engine,
 * a small processor that runs QuickDraw from the commands written to $0D (where the VERA has the
 * layer 0 registers), no layers, sprites, palette, audio or FX but FX_CTRL.  vc_set_veraqd() chooses
 * the bitstream and powers the chip on again, so call it before the machine runs.  A board is the VERA,
 * the VEBRA or the VERAQD: the one set last wins. */
void vc_set_veraqd(int on);
int  vc_is_veraqd(void);
int  vc_is_mono_board(void);            /* the VEBRA or the VERAQD: no audio, no composite */

/* The environment variables of the VERA: A2_VERA_<name>, also under the name of the VEBRA,
 * A2_VEBRA_<name>, and of the VERAQD, A2_VERAQD_<name> (the same variable, as -vebra-X is -vera-X in
 * atari800 and VICE; the VERAQD one wins when several are set, then the VEBRA one), then the older
 * name `legacy` if given (NULL: none).  NULL if unset. */
const char *vc_getenv(const char *name, const char *legacy);

/* Read a VERA register ($00-$1F) */
uint8_t vc_read(vc_t *v, int reg);

/* Write a VERA register ($00-$1F) */
void vc_write(vc_t *v, int reg, uint8_t val);

/* Advance by N CPU cycles. Generates scanlines, vsync IRQs.
 * Returns nonzero if IRQ line should be asserted. */
int vc_tick(vc_t *v, int cycles);

/* The frame as drawn so far, 640 x 480 pixels 0xAARRGGBB (A unused). */
const uint32_t *vc_frame_pixels(void);

/* Render current frame to framebuffer (call once per vsync) */
void vc_render_frame(vc_t *v);

/* Check if IRQ is active */
int vc_irq_active(vc_t *v);

/* Raise the VSYNC IRQ (ISR bit0) directly, decoupled from the scanline engine.
   Call once per emulated frame; run 17030 CPU cycles/frame separately so Apple II
   speed is independent of VERA video timing. */
void vc_vsync_irq(vc_t *v);
extern unsigned long vc_vsync_raised;   /* VSYNCs the core has raised (a2run --psgvlog) */

/* internal 128KB VRAM pointer for the monitor tap */
uint8_t *vc_vram(void);
uint8_t *vc_palette(void);
void vc_palette_dirty(void);

/* VeraRenderer: EXACT every line built from VRAM and registers, FAST the
 * shortcuts (same pixels by design), AUTO (default) EXACT while it costs at
 * most half a VERA frame and the emulator keeps up with real time, else FAST
 * (veracore.c).  vc_renderer_parse("exact" | "fast" | "auto") -> mode, -1. */
#define VC_RENDER_EXACT 0
#define VC_RENDER_FAST  1
#define VC_RENDER_AUTO  2
void vc_set_renderer(int mode);
int  vc_get_renderer(void);
int  vc_renderer_parse(const char *name);
void vc_set_sprite(int idx, const uint8_t *b8);
void vc_psg_write(uint8_t reg, uint8_t val);

/* Write the VERA state in x16emu -dump V layout (132,878 B); 1 = ok. */
int vc_dump_state(const char *path);

/* Take up to max_samples interleaved stereo int16 frames of PSG + PCM (48,828 Hz)
 * that VERA time has produced; returns how many.  vc_tick makes them. */
int vc_audio_take(int16_t *buf, int max_samples);

#endif
