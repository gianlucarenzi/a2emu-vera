# History

Development log of this fork: what was done, why, how it was checked and what was
left out.  Newest first.  The README's "Changes from upstream" table is the short
version; this file keeps the reasoning, the sources and the test evidence.

## 2026-12-21 -- AppleMouse II: real EPROM, 6821 PIA and 68705 model

What: `--mouse SLOT` now models the Apple II Mouse Interface card at the register level when the Apple EPROM
342-0270 is present (`--mouse-rom FILE` / `A2_MOUSE_ROM`, or a 342-0270 file in `rom/`): the 6502 firmware runs from
the card's 2 KB banked slot ROM, the 6821 PIA at `$C0n0-$C0n3` is real (port A, control A, port B, control B; PIA
registers can be read and written directly), PIA port B bits 1-3 select the ROM page and bits 4-7 carry the 68705
handshake, and an MC68705 model answers the command protocol (SETMOUSE, READMOUSE, SERVEMOUSE, CLEARMOUSE, POSMOUSE,
CLAMPMOUSE, HOMEMOUSE, INITMOUSE, TIMEMOUSE, RDMEMMOUSE, the clamp read-back of the Mouse technical notes).

Why: software that talks to the card's PIA directly did not work with the 256-byte stub; with the real firmware the
card behaves as on hardware and the existing firmware-level programs keep working. The EPROM is Apple copyright: it is
not included, the user supplies it; without it the stub remains as fallback.

How (`mousecard.c/.h`, `a2run.c`, `reinette.c`): the PIA and 68705 model follows the MIT-licensed Mouse Interface
emulation of Thorsten Brehm and Oliver Schmidt (`oliverschmidt/mouse-interface`), with the notice in `mousecard.c`.
PIA port B writes trigger the 68705 state machine and the bank change (`g_mouse_rom` + `fetchSyncCx` remaps the slot
ROM page). The 68705 keeps the mouse position and clamps, the status/interrupt bits and the handshake; the vertical
blank interrupt is the emulator 60 Hz clock (50 Hz with TIMEMOUSE). `SETMOUSE` clears pending interrupt causes of the
sources it switches off. Host motion and button still update the card only while the software has it on. The mouse
ROM directory comes from the frontend (`mouse_set_rom_dir`), with `A2_MOUSE_ROM` winning; `--mouse-rom` in a2emu and
a2run. Invalid or missing EPROM leaves the stub. In `examples/test_mouse`: `HOMEMOUSE` is followed by `READMOUSE` (the
real firmware leaves the screen holes to READMOUSE; the stub still passes), and a direct PIA write/read check is
added when the EPROM is present; five check names were shortened so the cc65 program stays under 5,888 bytes (the
bundled loader did not load the 24th sector in the test).

Checked: `examples/test_mouse` `make test`: 38 checks, 0 fail with the EPROM (from `rom/Mouse - 342-0270-C - 2716.bin`);
37 checks, 0 fail with the stub (`A2_MOUSE_ROM=/nonexistent`). `a2emu` and `a2run` build without warnings.
Left out: the 68705 quadrature/photo-interrupter signals are modelled at the command/handshake level, not the 68705
CPU itself; the Apple EPROM is not distributed; a2emu SDL mouse path was not exercised interactively.

## 2026-12-20 -- VERAQD (the VERA board with the QuickDraw engine bitstream)

What: `a2emu --veraqd` / `A2_VERAQD=1` (`a2run --veraqd`) makes the VERA of the card the
VERAQD, as `-veraqd` does in atari800 and VICE: the board with the qd-0.1 bitstream
(VERA_ATARI_PBI, `fpga-vera/qd-0.1`), a 640x480 1 bpp screen with a cursor and a QuickDraw
engine.  Every option and variable of the VERA has the same name for it too.

Why: the OpenGEOS port for the Atari draws through that engine, and the other two emulators
of the family already had the board; the Apple II side should be able to run the same
software and the same checks.

How (`veracore.c`, `veraqd.c/.h`, `veraqd_fw.h`, `a2core.c`, `a2run.c`, `reinette.c`):

- `veraqd.c/.h` and `veraqd_fw.h` are the atari800 files (and VICE's), only the license header
  is new: the C model of the engine, running the firmware of the bitstream clock by clock on
  the blitter of `vebra_blit.c`.  It works on the whole `video_ram[]` (no palette or sprite
  RAM is shadowed), and its clock is `vera_clk_now`, the 25 MHz one the SPI already runs on:
  the engine is brought up to now before every register access and at every line change
  (`veraqd_run_beam`, as the VEBRA's blitter), and `vc_tick` runs it to the end of the step,
  so BUSY, the answers, ISR bit 3 and the IRQ line are the engine's.
- The registers as in `pbi_verax16.c` of atari800: DC_VIDEO is the output mode only (the
  engine's `OUT VCTL` writes it); DCSEL 63 `'V',0,1,1`, 62 `'QDRW'`, 61 interface 1 /
  capabilities `$FF`; ISR / IEN bit 3 with the read mask `$0B`; `$0D-$1D` are the engine
  (`$1A` reads 0); FX reduced to FX_CTRL; no PSG / PCM.  `MONO_BOARD` (the VEBRA or the
  VERAQD) replaces the VEBRA test where the two boards agree (no audio, no composite, no
  field bit, VRAM zero at power-on, ISR bit 3 clears); the sprite step and the layer 0 setup
  stay the VEBRA's.
- The picture is `mono_video.v`: the bitmap from word `fb_base` (taken at the start of the
  frame), two colours of 12-bit RGB, a 16x16 cursor over it with its image and mask taken at
  every line.  It is made line by line when a line is over (`veraqd_render_line`, from
  `render_line`), not by the layer renderer, so the `fast` and `exact` renderers give the
  same picture (checked: identical PNGs).  Video off (any mode but VGA) is the blue screen.
- The board is exclusive: `vc_set_veraqd(1)` clears the VEBRA and vice versa; the last one
  wins.  `vc_getenv` reads `A2_VERAQD_<X>` first, then `A2_VEBRA_<X>`, then `A2_VERA_<X>`;
  an option unsets the aliases, so it wins.  The firmware can be changed with
  `--vera-fw FILE` / `A2_VERA_FW` (the hex file of `tools/qdasm.py`; a file that cannot be
  read gives a message and the built-in one is used).
- Window `VERAQD [A2]`; `scripts/a2emu-vera-windows` matches it with the other two titles;
  no audio stream is opened (as with the VEBRA).
- `examples/vera`: `vera_detect_qd()`, `VERA_FAMILY_QD`, and `vera_identify()` knows `'QDRW'`.
- `examples/test_qd`: the Apple II counterpart of the C64 program of the VICE check (OpenGEOS
  `tests/vice_veraqd_prg.c`): discovery, the desktop, the engine commands read back through the
  VRAM or as answers, pictures (record, erase, run again, the record that does not fit), the
  interrupt bit, then a scene (colours, rectangles, the cursor shape) whose window is checked
  pixel by pixel by `check_shot.py`.

Checked: `examples/test_qd` `make test`: 34 checks and 10 on the picture, on `iie` and `iiee`
(the same picture with the `fast` and the `exact` renderer; `--veraqd-slot 5`,
`A2_VERAQD=1 A2_VERAQD_SLOT=5` and `--vera-fw` with the bitstream's hex file all give 34);
`examples/test_blit` (VEBRA) 86 of 86 and its picture byte by byte the one of the previous
a2run; eight examples of the plain VERA (`test_font`, `test_fx`, `test_irq`, `test_matrix`,
`test_maze`, `test_scrolling`, `vera_demo`, `memtest`): screenshot and text identical to the
previous a2run; the SDL window of a2emu opens as `VERAQD [A2]` (640x480).  The engine against
the real bitstream is the atari800 test's work (the same model).

Left out: the `ii+` model does not boot the `mkimage` disks here (`test_blit` too, before this
change), so `test_qd` was run on `iie` and `iiee`; no audio hint or settings dialog (a2emu has
none for the board).

## 2026-12-18 -- the AppleMouse II card (`--mouse SLOT`)

What: `a2emu --mouse SLOT` / `A2_MOUSE=SLOT` (`a2run --mouse SLOT`) puts an AppleMouse II card in a slot, so programs
that use the mouse through its firmware (OpenGEOS, Apple II DeskTop, the cc65 mouse driver) find it and work.

Why: the user wanted the mouse in a2emu for OpenGEOS on the Apple II.  OpenGEOS had a driver for the card since
2026-12-15 (`hal_apple2_mouse.s`), but no emulator had the card, so that path had never run.  The design is that of
Oscar Casamitjana's apple2e-emulator (`~/packages/apple2e-emulator`, MIT; it runs Apple II DeskTop in slot 4):
Apple's card has its own processor and firmware ROM, which an emulator cannot ship, so the slot ROM is a 256-byte stub
written here, with Apple's identification bytes (`$Cn05 $38`, `$Cn07 $18`, `$Cn0B $01`, `$Cn0C $20`, `$CnFB $D6`) and the
entry table at `$Cn12-$Cn19`; each stub stores A into a register of the card (`$C080 + 16 * slot + command`), the
command runs in `mousecard.c`, and the stub returns with the carry set on an error.  The position, the status and the
mode are in the screen holes as the firmware leaves them.  A program that talks to the card's 6821 directly does not work.

How: `mousecard.c/.h` (card), `a2core.c` (slot ROM at `$Cn00`, the registers in `softSwitches`, the /IRQ line in
`cpu_vera_step`, reset, `mouse_slot_check`), `reinette.c` (SDL: over the Apple window the host pointer sets an absolute
position inside the clamp window; the first click in the VERA/VEBRA window captures the pointer and the motion is
relative, one count per host pixel; Alt+M or losing the focus gives it back), `a2run_input.c` (events `mdx N`,
`mdy N`, `mb 0|1`).  The card never shares a slot: `--mouse 4` with the VERA in 4 stops with "that slot is taken by the
VERA card (the VEBRA) ... slot 2 is free", and the same for the Disk II, the hard disk, `--xmem`, `--snesmax`, the debug
card and slot 3 of the IIe.  A2_MOUSE is read in `vera_bus_init`, not in a constructor: a2emu's options set the variables
in `main`.  Events that arrive while the software has the mouse off are dropped, as a real card does.

Checked: `examples/test_mouse` (cc65 program, `make test`, 37 checks: the identification bytes, INITMOUSE, SETMOUSE
(and a wrong mode), READMOUSE, POSMOUSE, CLAMPMOUSE, HOMEMOUSE, CLEARMOUSE, the moved and button bits, saturation at the
clamps, SERVEMOUSE, the three interrupts, off and on); two broken cards (a wrong mode accepted, the "was down" bit never
kept) are caught.  OpenGEOS (Apple II kernel, `--mouse 2`, plain VERA and VEBRA): INITMOUSE, SETMOUSE, POSMOUSE, then
READMOUSE every frame; +120,+60 counts of script moved its pointer to 600,380 (its own acceleration), the button reached
the desktop.  The SDL path on a private Xvfb with xdotool: the click captures (title changes), 12 steps of 8,4 gave
exactly 8,4 counts each, Alt+M releases, the Apple window gave the absolute positions, the buttons reached the card.
Left out: the card's interrupt modes are checked with the VBL of the emulator's own 60 Hz clock, not a real card's.

## 2026-12-18 -- VEBRA (the VERA board with the blitter bitstream) and uniform variables

What: `a2emu --vebra` / `A2_VEBRA=1` (`a2run --vebra`) makes the VERA of the card the
VEBRA, as `-vebra` does in atari800 and VICE: the board with the blit-0.1 bitstream
(VERA_ATARI_PBI, `fpga-vera/blit-0.1`).  And every option and variable of the VERA
has the same name for the VEBRA.

Why: the VEBRA is a VERA with a fixed 640x480 1 bpp screen and a blitter where the
audio registers are; the software for it (the Atari `test_blit`) has to run on the
Apple II side too, and the three emulators should be told about it the same way.

How (`veracore.c`, `vebra_blit.c/.h`, `a2core.c`, `a2run.c`, `reinette.c`):

- One device, two personalities (as in the other emulators), not a second card:
  `vc_set_vebra()` before `vc_init()`; `--vera-card` and the slot are independent of it.
- `vebra_blit.c/.h` are the atari800 / VICE files, only the license header is new:
  a clocked state machine for `blitter.v` and `boot_desktop.v`.  Its 25 MHz clock
  comes from the VERA's 16 MHz steps through the carry `vc_tick` already keeps, and
  it runs before every register access (`vc_read` / `vc_write`) and at each scan line,
  so a program that polls BUSY sees the HDL's clocks (the desktop at 2288 us).
- The registers as in `pbi_verax16.c`: DC_VIDEO writes masked with `$73` and video off
  until the desktop is painted (then `$11`); DCSEL 63 `'V',0,1,2`, 62 `'BLIT'`, 61
  interface 1 / capabilities `$7F` / 23 registers; ISR / IEN bit 3 (blit done); FX
  reduced to FX_CTRL; no PSG / PCM (and no PCM underflow in the IRQ); NTSC and the
  field bit off; sprite finder one entry in three clocks; VRAM zero at power-on;
  `CTRL` bit 7 is the full power-on, desktop included.  `veracore.c` already kept the
  RAM view and the palette / sprite view apart, which is the VEBRA's shadow RAM.
- Video off is the blue screen as in atari800; a mode other than VGA counts as off.
- YM2151: off by default with the VEBRA (the board has no audio); `--ym on` /
  `A2_YM=1` still adds it, and the window opens no audio stream without it.
- Window `VEBRA [A2]`; `scripts/a2emu-vera-windows` matches `VERA [` or `VEBRA [`
  (alternatives separated by `|` also in `--vera`).
- Variables: `A2_VERA_X` is also `A2_VEBRA_X` (`vc_getenv()`: the VEBRA name, then the
  VERA one, then the older name), `--vebra-X` is `--vera-X`; an option sets the
  VERA name and clears the alias, so it wins over the environment.  `A2_SDCARD`
  became `A2_VERA_SDCARD` and `REGWATCH` / `VRAMLOG*` became `A2_VERA_REGWATCH` /
  `A2_VERA_VRAMLOG*`; the old names are still read after the new ones.  An unknown
  option now reports the argument as typed.
- `examples/vera`: `vera_detect_blit()` / `vera_identify()` (`vera_detect()` is
  unchanged and, as on the Atari, does not take a VEBRA: it asks for major >= 47).
  `examples/test_blit` is the Apple II port of the Atari test: 86 checks, the desktop
  scene and the bouncing window.  The data of the blitter are written with an
  absolute store: an NMOS 6502 dummy read of `$1C` would step the blitter's index.

Checked:

- Engine against the C model of the bitstream (`blit_model.c`, the atari800
  `test/vebra/run.sh` harness on this copy of the file): 8 seeds x 2000 blits and
  lists equal, desktop in 57220 clocks.
- `examples/test_blit` (`make test`): 86 / 86 on the ][+, //e and enhanced //e, in
  slots 1-5 and 7, with the A2VERA, and with `--vera-card rbl` in slots 2 and 4.  It needs `--vebra`
  to pass (without it, no card is found).
- The VERA is unchanged: the VRAM, the screenshot and the audio of the seven VERA
  examples (`test_font`, `vera_demo`, `test_fx`, `test_matrix`, `test_irq`,
  `test_scrolling`, `test_maze`) are byte for byte those of the commit before.
- SD card with `A2_SDCARD`, `A2_VERA_SDCARD`, `A2_VEBRA_SDCARD`, `--sdcard`,
  `--vera-sdcard`, `--vebra-sdcard`; slot with `A2_VERA_SLOT`, `A2_VEBRA_SLOT` (wins),
  `--vebra-slot` (an option wins over both) in a2run and, by screenshot, in a2emu;
  YM2151 on / off in each combination (counted writes of a small 6502 program).
- a2emu with `--vebra` under X: the windows `Reinette` top left and `VEBRA [A2]` bottom
  right, not overlapping; screenshot of the desktop and the test result.
- A bug of the first port of the test, not of the emulator: "XOR screen takes ~290
  raster lines" counted the low 8 bits of SCANLINE, which is wrong when the frame
  wraps inside the blit (and the reading near the frame end is 511, 0, 511, 1), and
  where it wraps depends on the slot.  It counts small forward steps now.

Left out: the VEBRA's own RAM contention (the engine has none, as in atari800), the
Windows build was not run (the new file is in the list of sources), HDMI / NTSC
outputs (the bitstream has VGA only).

## 2026-11-12 -- VERA Module RBL-A2: VERA + Slinky RAM disk in one slot

What: `A2_VERA_CARD=rbl` (`a2run --vera-card rbl`) models the VERA Module RBL-A2
(repository Vera-Module-RBL-A2, `A2-SLINKY.md`): in the VERA's slot n, a 256 KB
Apple II Memory Expansion Card ("Slinky") and a ProDOS slot ROM besides the VERA.

Why: the card's expanded memory must work with ProDOS out of the box, which
needs a slot ROM with the block-device signature at `$Cn01/03/05/07`, where the
A2VERA's registers are.  The card shows the ROM after a reset (ProDOS scans the
slots at boot) and the VERA once `$C0nF` bit 0 = 1; the ProDOS driver sits at
`$Cn33`, above the VERA window, so it keeps working with the VERA in.

How (`a2core.c`, shared by a2emu and a2run):

- Registers `$C0n0-$C0nF` as the Apple card (checked against MAME's
  `a2memexp.cpp`): 24-bit address with auto-increment on `$C0n3`, `$C0n2`
  reads OR `$F0`, `$C0n4-$C0nF` plain registers; reset clears them.
- `$Cn00-$CnFF`: the ROM (writes ignored), except `$Cn00-$Cn1F` with the VERA
  in; the fetch mirror holds the ROM.  Slots 6 and 7-with-hard-disk keep their
  own cards, as for the A2VERA (the existing warning).
- The register model, the ProDOS formatter and the ROM image are copies of the
  card firmware's `a2_slinky.h`, `prodos_format.h`, `slinky_rom.h` (`rbla2/`),
  so the emulator runs the same code as the ESP32.
- `examples/vera/vera.c`: a slot with the ProDOS signature is still skipped,
  unless `"VERAS"` reads at `$CnF0`: then `$C0nF = 1` and the usual probe.
  VERA_COMMON's `plat_apple2.s` start-up does the same for libvera programs.
- Not in snapshots (neither are the VERA and `--xmem`).

Checked (a2run, ProDOS 2.4.3 from the AppleWin repository, NMOS dummy reads on):

- `examples/test_font`, `--vera-card rbl`: found in slots 1-5 and 7 on the ][+,
  IIe and enhanced IIe; slot 6 and slot 7 with `--hd`: not found, with the
  warning.  The A2VERA table (`VERA_DETECTION_TEST_REPORT.md`) is unchanged.
- Bitsy Bye lists `S4,D1:/SLINKY`; BASIC.SYSTEM `BSAVE`s a 10240-byte file
  to `/SLINKY` that reads back identical from `--rbl-dump` (][+, IIe, IIe
  enhanced); with `$C0CF = 1` the VERA answers at `$C400` (`'V'`, 48) and
  ProDOS keeps saving to `/SLINKY`; `$C0CF = 0` brings the ROM back.
- VERA_COMMON's Apple test program (`vera_require`) finds the VERA on the
  RBL-A2 (IIe, IIe enhanced); built with the previous libvera it does not
  ("VERA card not found in slot 4").

## 2026-11-09 -- No-Slot Clock with a date that never goes back

What: a Dallas DS1216E SmartWatch ("No-Slot Clock") under the IIe's CD ROM,
for libvera's `plat_rtc` (VERA_COMMON `src/apple2/rtc.s`): the dates of the
files a program writes on the VERA's microSD.

Why: the Apple had no clock, so its files all got the date the program set or
1980-01-01.  The user wanted a clock that ticks every second, is saved to a
file when the emulator closes and taken from there at the next start, so that
no date earlier than the last one is ever written.  A real card was chosen
over an emulator-only register so that the same driver works on a real IIe
with the clock.

How (`a2core.c`, shared by a2emu and a2run):

- Seen through the internal ROM at `$C100-$CFFF` (data reads go through
  `readMemSlow`): 64 reads with A2 = 0 write the recognition pattern
  (C5 3A A3 5C C5 3A A3 5C, LSB first) on A0, a read with A2 = 1 starts it
  again; then 64 reads with A2 = 1 give the 8 BCD registers on D0 (or 64
  with A2 = 0 set them).
- The time: the saved date (`A2_NSC_FILE`, default
  `~/.config/a2emu-vera/nsc-clock.txt`, `YYYY-MM-DD HH:MM:SS`; 1980-01-01
  00:00:00 without one) plus the emulated CPU cycles / 1,020,484, kept up in
  `cpu_vera_step` (the 32-bit `ticks` wraps after ~70 min); saved with
  `atexit`.  A program setting it moves it forward only.  IIe only,
  `A2_NSC=0` removes it.
- Not modelled: the EF ROM socket, the oscillator / reset bits, 12-hour mode.

Checked with a2run and VERA_COMMON's `tests/test_sdwrite.c` (the file dates
read on the PC with mtools): no file -> 1980-01-01 00:00:03 at the first read,
00:00:15 saved after 900 frames; the next run went on from 00:00:15 (saved
00:00:30); a file with 2026-11-09 12:30:00 -> the files dated 12:30, 12:30:15
saved; `A2_NSC=0` -> no clock, the date set by the program, the file not
touched.  Not checked: a program setting the clock (forward only), the GUI
(same core).

## 2026-10-22 -- IIe aux memory: RamWorks, RAM2E II, double-res

Branch `iie-video-rom` on github.com/gianlucarenzi/a2emu-vera (remote `gianluca`),
fast-forwarded into `main` there.  `origin` (sandlbn/a2emu-vera) is upstream and
never pushed to.

### Commits

| Commit | Repo | What |
|---|---|---|
| ed1ff1e | a2emu-vera | RamWorks III aux banking up to 8 MB; `--aux` takes sizes |
| 94c3f19 | a2emu-vera | Window titles: IIe model in the main one, `VERA [A2]`; one placement script for all emulators |
| b9ffdf4d54 | VICE (`vera-io1`) | VERA window title `VERA [C64]` |
| 845bff9f | atari800 (`master`) | VERA window title `VERA [A8]` |
| 7d7d653 | a2emu-vera | RAM2E II configuration commands (`--aux RAM2E`) |
| f3a87aa | a2emu-vera | README: changelog from upstream, keys, examples, a2run options |
| 4c14713 | a2emu-vera | Double hi-res and double lo-res, only with an aux card |
| 01bd1a8 | a2emu-vera | README: changelog hash for double-res |

Also: `examples/vera_demo/vera_demo_debug.c` and `vera_demo_readback.c` (untracked,
temporary L0_CONFIG/VERA-state debugging, not in the Makefile) were deleted; local
`main` now tracks `gianluca/main`; `make install` was run.

### 1. RamWorks III banking (ed1ff1e)

Question that started it: is the emulator compatible with the RAM2E II (GW4203C)?
It was not: only one 64 KB aux bank, no `$C073` handling, no double-res.

- `g_iie_aux` became the number of 64 KB aux banks: 0 none, 1 extended 80-column
  card, 2-128 RamWorks.  Bank 0 is static, the others are allocated at the first
  switch (`struct auxbank`: 48 KB RAM + 12 KB LC + 4 KB LC bank 2).
- A write to the bank register picks the bank (bits 0-6, modulo the banks fitted).
  ALTZP works by swapping ZP/stack/LC with aux, so a bank switch undoes the swap,
  remaps, and redoes it.  The 80-column video always shows bank 0, as on the RamWorks.
  Reset selects bank 0.
- `--aux` / `A2_AUX` / `a2emu --aux SIZE`: `0`, `64K`, `512K`, `1M`, `4M`, `8M`
  (K/KB/M/MB, any case; a bare number is KB so the old `64` still works); anything
  else is an error.
- Test: `examples/ramworks/ramworks.s` writes each bank's number through RAMWRT, ALTZP
  and the aux LC, reads back, exits with the bank count: 1/8/16/64/128 for
  64K/512K/1M/4M/8M on the IIe and the enhanced IIe; main RAM untouched.  Without aux
  (and on the ][+) it exits 200, as expected: ALTZP then maps nothing, the writes
  land in main.

### 2. Window titles and one placement script (94c3f19 + VICE + atari800)

- The disk-insert title was always `Reinette ][+`; `a2_model_name()` now gives
  `Reinette ][+` / `Reinette //e` / `Reinette //e (enhanced)`.
- VERA windows: `VERA [A2]` (a2emu), `VERA [C64]` (VICE, `uivera.c`), `VERA [A8]`
  (atari800, `vera_video.c`, was `VeraX16 Video`).  VICE and atari800 were rebuilt
  and installed in `~/bin`.
- `scripts/a2emu-vera-windows` finds any `VERA [` window and takes the other window
  of the same process as the emulator, so it places all three with no options
  (checked: a2emu, `x64sc -vera`, `atari800 -verax16`).

### 3. RAM2E II configuration commands (7d7d653)

Not from memory: modelled on Garrett's Workshop's own sources.

- HDL: <https://git.applefritter.com/Apple-2-HW/RAM2E> (`CPLD/RAM2E.v`, `CPLD/UFM-MAX.v`,
  release C.1.1).
- Utility: <https://github.com/garrettsworkshop/GWRAM.SYSTEM> (`ram2e_hal.c`,
  `ram2e_hal_max.c`, `ram2e.c`).

What the HDL does, and what is emulated:

- Bank register: any write to `$C07x` with A0=1, A3=0 (`$C071/73/75/77`).  Bank =
  byte AND capacity mask.  RWBank bit 7 is a column bit the 8 MB SDRAM ignores, so
  banks 128-255 mirror 0-127.
- Command sequence on that register: `FF 00 55 AA C1 AD`, then the command (CS 6),
  then its argument (CS 7).  A wrong byte resets it; so do 8 or more CPU cycles with
  no register write (`CmdTout`).  Emulated with the CPU tick counter: reset when two
  writes are 9 or more ticks apart.
- Commands: `FF` MAX chip detect, `F0` LED present, `F1` rev. C, `E3` LED get (if on):
  the next register write latches bank `$FF` instead of the data (how software tells
  a RAM2E from a plain RamWorks).  `E0` capacity mask = arg, `E2` LED = arg bit 0.
  `EA` UFM bitbang (bit 7 clocks in bit 6, 16-bit register, MSB first), `EE` erase,
  `EF` program -- once per power-on, as in the HDL.
- Settings word: mask (8 bits, `$80` means `$FF`), LED bit (LED = bit XOR mask bit 7),
  seven 1s; `$FFFF` = erased (defaults: mask `$7F`, LED off).  Stored as 2 bytes in
  `ram2e.nvm` next to `rom/` (`A2_RAM2E_NVM`; `a2run --ram2e-nvm`, default not saved).
- No reset line on the card: bank, mask and LED survive a reset.
- Emulated chip: Altera MAX ("typeA"), the first one GWRAM.SYSTEM probes.  The MachXO2
  ("typeC", `EC`/`ED` EFB access) and SPI flash variants are not.

Tests:

- `examples/ramworks/ram2e.s`, three power-ons (`make test-ram2e`): detection,
  LED, masks `$07/$00/$FF` = 8/1/128 banks, a command with 7 idle cycles works and
  with 9 times out, settings saved (`$0FFF` = mask `$0F` + LED on), reloaded at the
  next power-on, erased, defaults back.  A plain `--aux 8M` fails check 1 (no answer
  to the chip detect).  18/18 with `make test`.
- Mutation check: timeout threshold too long or too short, mask ignored -- each
  caught by the intended check (12, 11, 8).
- The real GWRAM.SYSTEM (`bin/GWRAM.po` from its repo, run only inside the
  emulator, headless via `a2run --input`): "Current RAM2E capacity: 8192 kB",
  `V` x5 shows `typeA revC`, `L` + Open-Apple+2 saves 512 KB + LED on, next power-on
  shows 512 kB / LED enabled, `R` x25 erases, next power-on 8192 kB / LED disabled.

### 4. Changelog and main (f3a87aa)

- README: "Changes from upstream" table (all 35 commits since upstream 9cddaec,
  checked by script), F1-F7 keys, `examples/ramworks`, the header of `a2run.c`
  lists the options (`a2run --help` does not exist).
- There is no `master` branch: `main` was fast-forwarded to `iie-video-rom` and
  pushed to `gianluca/main`; local `main` tracks `gianluca/main`.

### 5. Double hi-res / double lo-res (4c14713)

Only when an aux card is fitted.  Source for the colours and the mode condition:
MAME `src/mame/apple/apple2video.cpp`
(<https://raw.githubusercontent.com/mamedev/mame/master/src/mame/apple/apple2video.cpp>).

- `DHIRES`: set by any access to `$C05E` (AN3 off), cleared by `$C05F` and reset;
  IIe only.
- Active when graphics + 80COL + DHIRES and aux memory is fitted (as MAME:
  `m_dhires && m_80col && m_aux_ptr`); otherwise the normal modes are drawn.
- DHGR: 560 dots, bytes alternating aux/main (7 dots each); every aligned group of
  4 dots (first dot = bit 0) is a lo-res colour rotated left by one bit
  (`rotl4(n, 1)`).  DLGR: 80 x 48, aux block (rotated left by one) then main block,
  7 dots each.  RGB-perfect colours, no NTSC artifacts.
- Every graphics cache is cleared when the graphics mode changes (before, the old
  mode could stay on screen for up to half a second).
- Not done: `$C07F` RDDHIRES read, IOUDIS.

Tests (GUI, windows placed, screenshots checked by script against the palette):

- `examples/dblres`: 16 bars in DHGR, DLGR, then plain HGR with DHIRES off.
- IIe enhanced + 64K, IIe NMOS + 64K, IIe enhanced + RAM2E: every bar centre has
  exactly its palette colour, in both double modes.
- No aux (`--aux 0`) and ][+: 0 pixels differ from the plain HGR screen.
- Regressions: `examples/ramworks` 18/18, `examples/memtest` OK.

### Lessons (how to work on this tree)

- Place the emulator windows in the same command that launches it, by PID:
  `a2emu ... & P=$!; scripts/a2emu-vera-windows --pid $P`.  Background only the
  emulator: `make x && a2emu ... &` puts the whole chain in a subshell, `$!` is the
  wrong PID and the windows stay centered.
- Never stop it with `pkill -f <text of the command line>`: it also kills the shell
  that runs the command.  Use the PID or `pkill -x a2emu`.
- Test aux changes on the ][+, the IIe (NMOS 6502) and the enhanced IIe.
- Check unfamiliar hardware against its HDL or a reference emulator, not memory.
