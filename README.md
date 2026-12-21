# a2emu — Apple II + A2VERA emulator

Reinette II plus (Apple ][+ / IIe, 65C02) with an A2VERA card: VERA video, PSG and the YM2151 at the slot's /DEVICE SELECT ($C0n0/$C0n1).

- `make` builds `a2emu` (SDL2 window + audio) and `a2run` (headless test runner); `make windows` builds `a2emu.exe`.
- Put the Apple ROMs in `rom/` (`appleII+.rom`, `diskII.rom`, IIe 342-0135/0134 or 342-0303/0304, IIe video ROM 342-0133 or 342-0265 for lowercase/80 columns; optional: the Mouse card EPROM 342-0270 for `--mouse`, see below); they are not included.
- ROM source: the images used during development came from the Asimov archive mirror,
  <https://mirrors.apple2.org.za/ftp.apple.asimov.net/emulators/rom_images/>
  (`apple_ii+_rom.zip` -- its F800-FFFF replaced by `Apple II+ - 341-0020 - Applesoft BASIC Autostart Monitor F800 - 2716.bin` from the collection below: the image in the zip has the IRQ vector patched to $FF59 instead of $FA40, so IRQs never reach $03FE -- `Apple Disk II 16 Sector Interface Card ROM P5 - 341-0027.bin-with-D4-D7 data bits swapped.bin`
  as `diskII.rom` -- it must start with `A2 20 A0 00`: the file without that suffix is a raw chip
  dump with scrambled lines and never boots a disk -- and the IIe CPU and video ROMs from
  `APPLE Computer and Peripheral Card Roms Collection.zip`).
  **The Apple ROMs are copyrighted by Apple: downloading them is not legal unless you actually own
  the original hardware.** If you do, dumping the chips of your own machine is the clean way to get them.
- Run: `./a2emu --model iie disk.po` (from this directory; or `A2_MODEL=iie`); `iiee` = enhanced IIe, `--aux 64K` adds the extended 80-column card.
  Every option sets the `A2_*` variable of the same name and overrides it; `./a2emu --help` lists them.
  The window title shows the model (`Reinette ][+`, `Reinette //e`, `Reinette //e (enhanced)`) and the disks.
  Double-res video (IIe with aux memory only): with 80COL on and `$C05E` (AN3 off, DHIRES) the
  graphics modes become double hi-res (560 dots, 140 x 192 in 16 colours) and double lo-res (80 x 48);
  `$C05F` or a reset turns it off.  Without an aux card, and on the ][+, `$C05E` changes nothing.
  **`PR#3` (80 columns) needs `A2_AUX=64`**: the IIe defaults to no aux memory, and at reset the IIe
  firmware enables its own 80-column code at $C3xx only if it finds aux memory; otherwise it leaves
  the (empty) external slot 3 mapped and `PR#3` hangs, as on a real IIe without an 80-column card.
  `a2run` takes `--aux 64` for the same.
  Aux memory size: `./a2emu --aux SIZE disk.po` (`A2_AUX`; `a2run --aux SIZE`), SIZE =
  `0`, `64K` (extended 80-column card), `512K`, `1M`, `4M`, `8M` or `RAM2E`.  512K-8M fit a RamWorks
  III-compatible card: a write to `$C071`/`$C073`/`$C075`/`$C077` selects the 64 KB aux bank, reset
  selects bank 0, the 80-column screen always shows bank 0.
  `RAM2E` is Garrett's Workshop's RAM2E II (GW4203, 8 MB, MAX CPLD version), modelled on its HDL:
  besides the bank register it takes the command sequence (`FF 00 55 AA C1 AD` command argument
  on the bank register) for chip/LED/revision detection, the capacity mask, the LED and saving the
  settings, and it has no reset line (bank and settings survive a reset).  Its utility
  `GWRAM.SYSTEM` works: capacity, LED, Apple+number to save, R x25 to erase.  The saved settings go
  to `ram2e.nvm` next to `rom/` (`A2_RAM2E_NVM=FILE`; `a2run --ram2e-nvm FILE`, default: not saved).
  E.g. `A2_MODEL=iiee scripts/a2emu-vera --aux RAM2E GWRAM.po`.
- VERA slot: `A2_VERA_SLOT=<1-7>` (default 4; `a2run --vera-slot N`), e.g. `A2_VERA_SLOT=5 ./a2emu disk.po`
  puts the card at $C500-$C51F.  Slot 6 always holds the Disk II and slot 7 the hard disk when one is
  inserted: their firmware wins the reads there, so the emulator warns that the VERA is unreachable.
  Programs find the slot at run time with `examples/vera/vera.c` (`VERA_DETECTION_TEST_REPORT.md`).
- VERA card: `A2_VERA_CARD=a2vera` (default) or `rbl` (`a2run --vera-card rbl`) = the VERA Module
  RBL-A2: in the VERA's slot n, besides the VERA, a 256 KB Apple II Memory Expansion Card ("Slinky",
  `$C0n0-$C0n3`, `$C0n2` reads OR `$F0`, `$C0n4-$C0nF` plain registers) and a ProDOS slot ROM at
  `$Cn00-$CnFF`.  After a reset the ROM answers `$Cn00-$Cn1F` too, so ProDOS boots with a RAM disk
  `/SLINKY` in `Sn,D1` and `PR#n` boots it once it holds ProDOS; `$C0nF` bit 0 = 1 puts the VERA
  there (`vera_detect()` and libvera's start-up do it when they read `"VERAS"` at `$CnF0`).  The
  RAM disk is formatted when the card is chosen and survives resets (`a2run --rbl-image F`,
  `--rbl-dump F`).  Model and ROM: copies of the card firmware's headers in `rbla2/`.
- VEBRA: `a2emu --vebra` / `A2_VEBRA=1` (`a2run --vebra`) makes the board the VEBRA (Versatile Embedded Blitter Retro
  Adapter): the VERA board with the blit-0.1 bitstream, as in atari800 and VICE.  For the software it is a VERA with a
  fixed 640x480 1 bpp screen, a gray desktop painted 2.3 ms after power-on (BUSY until then; DC_VIDEO is video off until
  it is, then `$11`), and a blitter in the registers `$1B-$1D` (index, data, control / status; ISR / IEN bit 3 = blit
  done) where the VERA has its audio.  No audio (no PSG, no PCM; the YM2151 of the card is off by default too, `--ym on`
  keeps it), no FX but FX_CTRL, the VGA output only, a sprite finder that looks at an entry every third clock.  The
  blitter is `vebra_blit.c`, the same file as in atari800 and VICE: a state-by-state port of the bitstream's
  `blitter.v` / `boot_desktop.v`, so the results of a blit and the clocks it takes are the HDL's (no RAM contention).
  DCSEL 63 reads `'V',0,1,2`, DCSEL 62 `'BLIT'`, DCSEL 61 interface / capabilities / registers.  `--vera-card` is
  independent of it.  The VERA window is titled `VEBRA [A2]`; `scripts/a2emu-vera-windows` places it as the VERA one.
  Registers: `VERA-BLIT-0.1-Programmers-Reference.md` of VERA_ATARI_PBI.  `examples/test_blit` (`make test`) is its
  86-check test, run from a Disk II as the Atari one is; `examples/vera`'s `vera_detect_blit()` finds the card
  (`vera_detect()` takes only a VERA, major >= 47).
- VERAQD: `a2emu --veraqd` / `A2_VERAQD=1` (`a2run --veraqd`) makes the board the VERAQD: the VERA board with the qd-0.1
  bitstream (VERA_ATARI_PBI, `fpga-vera/qd-0.1`), as `-veraqd` in atari800 and VICE.  For the software it is a VERA with a
  fixed 640x480 1 bpp screen (two colours, `VIDEO_COLORS`), a 16x16 cursor drawn by the video logic, a gray desktop
  painted after power-on, and a QuickDraw engine in the registers `$0D-$1D`: a small processor that runs QuickDraw from the
  command bytes written to `QD_FIFO` (`$0D`: rectangles, ovals, polygons, arcs, lines, text, clipping, `CopyBits`,
  pictures recorded into the VRAM and run again with one command, ...) and answers through the same register; ISR / IEN
  bit 3 = the engine is idle (or ran the IRQ command).  No audio, no layers, sprites or palette, no FX but FX_CTRL.  The
  engine is `veraqd.c` / `veraqd_fw.h`, the same files as in atari800 and VICE: the C model runs the real firmware of the
  bitstream (`veraqd_fw.h`, or a hex file of `tools/qdasm.py` with `--vera-fw FILE` / `A2_VERA_FW`) clock by clock, on the
  blitter of `vebra_blit.c`, so the results and the clocks are the engine's.  DCSEL 63 reads `'V',0,1,1`, DCSEL 62
  `'QDRW'`, DCSEL 61 interface 1 / capabilities `$FF`.  The VERA window is titled `VERAQD [A2]`.  A board is the VERA, the
  VEBRA or the VERAQD (the one set last wins; `--vebra --veraqd` is the VERAQD).  Registers:
  `VERA-QD-0.1-Programmers-Reference.md` of VERA_ATARI_PBI; `examples/test_qd` (`make test`: 34 checks run from a Disk II,
  and 10 on the picture of the window) and `vera_detect_qd()` of `examples/vera`.
- Variables: as in atari800 (`VEBRA_X` for `VERAX16_X`) and VICE (`-vebrabase` for `-verabase`), every `A2_VERA_X` is
  also `A2_VEBRA_X` and `A2_VERAQD_X`, and every `--vera-X` also `--vebra-X` and `--veraqd-X`: the same setting, so
  `A2_VEBRA_SLOT=5` or `--vebra-slot 5` is `A2_VERA_SLOT=5` (the VERAQD name wins if several are set, then the VEBRA one;
  an option wins over the environment).  The
  names are `A2_VERA_SLOT`, `_IRQ`, `_CARD`, `_RENDERER`, `_MIDLINE`, `_SDCARD` (the SD card was `A2_SDCARD`: still read,
  after the others) and the debug ones `A2_VERA_REGWATCH`, `A2_VERA_VRAMLOG` with `_SKIP`, `_LO`, `_HI`, `_NZ`, `_ADDR`
  (were `REGWATCH`, `VRAMLOG`, `VRAMLOGSKIP`, ...: still read).  `--vera-sdcard` / `--vebra-sdcard` are `--sdcard`.
- Windows: `scripts/a2emu-vera [args]` starts this tree's a2emu and places its windows with the
  window manager (`scripts/a2emu-vera-windows`, wmctrl): Apple II top-left, VERA bottom-right of the
  primary display, computed from xrandr and the panels, for any resolution or number of displays.
  The VERA window is titled `VERA [A2]`, as `VERA [C64]` in VICE and `VERA [A8]` in atari800 (`VEBRA [..]` with
  the VEBRA), so the same script places any of them with no options: `scripts/a2emu-vera-windows --pid $(pgrep -n x64sc)`.
- `make install` copies binaries, `assets/` and `rom/` to `~/.local/share/a2emu-vera` and puts `a2emu`/`a2run`/`a2fs` in `~/bin` (override with `DATADIR=`/`BINDIR=`); `make uninstall` removes them but keeps the installed `rom/`.
- Keys: Ctrl+F1 / Alt+F1 save the floppy in drive 1 / 2 back to its file, F2 screenshot, F3 paste the clipboard as keystrokes,
  Shift/Ctrl+F4 volume, Shift/Ctrl+F5/F6 joystick release/action speed, Shift/Ctrl+F7 zoom,
  F9 warp, F10 pause, F11 reset, F12 help.
- SD card: `A2_VERA_SDCARD=sd.img` (or `a2run --sdcard sd.img`) puts a raw image of 512-byte sectors (at least 512 KB) on the VERA's SPI port as an SDHC card in SPI mode (CMD0/1/8/9/10/12/13/16/17/18/24/25/55/58/59, ACMD13/23/41/51; written through).  The SPI follows VERA 48.0.1's `spictrl.v` clock by clock: a byte takes 16 VERA clocks, 512 with SLOW.
- No-Slot Clock (IIe): a Dallas DS1216E SmartWatch under the CD ROM, read through the internal ROM at `$C100-$CFFF` (the usual driver: `STA $C00A`, `LDA $C304`, the 64-bit recognition pattern with `LDA $C300`/`$C301`, then 64 reads of `$C304` on D0; libvera's `plat_rtc`).  Its time never goes back: it starts from the date saved by the last run (`A2_NSC_FILE`, default `~/.config/a2emu-vera/nsc-clock.txt`, a line `YYYY-MM-DD HH:MM:SS`; 1980-01-01 00:00:00 without one), runs with the emulated CPU (a second every 1,020,484 cycles), is saved when the emulator exits, and a program setting it moves it forward only.  `A2_NSC=0`: no clock.
- VERA timing: the VERA catches up to the CPU before every register access and after every instruction (where its IRQ is sampled, as on the 6502); its audio makes a sample every 512 VERA clocks, so the PCM FIFO and AFLOW follow CPU time.  Writes to the composer/layer registers and, unless `A2_VERA_MIDLINE=0`, to VRAM/palette/sprites draw the line up to the beam first: raster effects land on the pixel (x16emu does the VRAM part only with `-midline-effects`).
- `--wav out.wav` (`A2_WAV`) records the stereo card audio, `--no-speaker` (`A2_SPEAKER=0`) drops the speaker stream, `--fps` (`A2_FPS=1`) prints the emulated clock and the VERA frame rate; `a2run --psgvlog FILE` logs the PSG registers at each VSYNC, before its IRQ.
- `make install` also installs `a2fs` and the SDK (`a2fs sdk` prints where), for cc65 programs
  booted straight from a Disk II floppy, no DOS:
  - `a2fs mkimage prog.dsk prog.bin [NAME=FILE ...]`: bootable image (`sdk/boot.s` loads the
    program at $0900 with the Disk II PROM's sector reader) with files in A2FS, a minimal file
    system (directory on track 17, contiguous files with a CRC-16); `a2fs ls|get|put|rm` work on
    images, `a2fs --help` has the layout.
  - link with `sdk/a2emu-vera.cfg`; for files on the Apple add `sdk/a2fs.c sdk/rwts.s` and
    `#include "a2fs.h"` (`fs_start`, `fs_mount`, `fs_read`, `fs_write`, `blk_read`, `blk_write`).
    `rwts.s` reads and writes with the real drive's timing.
  - in a project: `SDK := $(shell a2fs sdk)`, then
    `cl65 -t apple2 -C $(SDK)/a2emu-vera.cfg -I $(SDK) -Osir -Cl -o prog.bin main.c $(SDK)/a2fs.c $(SDK)/rwts.s`
    and `a2fs mkimage prog.dsk prog.bin DATA=data.bin`.
- `examples/sdtest` (`make test`): SD init, CSD, single/multiple block reads and writes over SPI, checked from the host.
- `examples/vera`: cc65 helpers for the card (`vera.h` registers, `vera_detect()`, `vera_wait_vsync()`,
  `vera_w0()`/`vera_w1()`/`VERA_POKE()` for the registers with read side effects -- a store through a
  pointer is `STA (zp),Y`, which on the NMOS 6502 of the ][+ and unenhanced IIe reads the register
  first -- and the `vtext` text console) used by `examples/test_font`, `test_scrolling`, `test_maze`, `test_matrix`, `test_fx`, `test_irq` (ports of the VERA_C64 tests;
  `vera_irq.s` hooks the 6502 IRQ vector in LC RAM, `delay.s` waits in CPU cycles),
  `vera_demo` (320x240 8 bpp bitmap) and `memtest` (IIe aux RAM + VERA registers + VRAM).
- `examples/ramworks` (`make test`): IIe aux banking for every `--aux` size, and the RAM2E II's
  commands over three power-ons (detection, LED, capacity mask, command timeout, saved settings).
- `examples/dblres` (`make run`): 16 colour bars in double hi-res, then double lo-res, then plain
  hi-res with DHIRES off (a key steps through them).
- `examples/hello` (`make run`) and `examples/fstest` (`make test`: reads two files, writes a
  third and reads it back, then checks it from the host) use the SDK from this tree.
- The header of `a2run.c` lists the headless options (`--model`, `--aux`, `--hd`, `--frames`, `--keys`,
  `--input`, `--wav`, `--ymlog`, `--ym off`, ...).
- YM2151 at the slot's /DEVICE SELECT $C0n0/$C0n1 on the A2VERA (`--ym off` / `A2_YM=0` removes it).  The RBL-A2 has none (its slot ROM answers `$Cn20-$CnFF`): with `--vera-card rbl` it is off; with `--vebra` or `--veraqd`, the boards without audio, it is off too.  YM2151 core: ymfm (BSD-3, `extern/ymfm`).

## Changes from upstream

What this fork (github.com/gianlucarenzi/a2emu-vera) adds to sandlbn/a2emu-vera `main` (69a7c98, merged in 411e3d0);
`HISTORY.md` has the reasoning, sources and test evidence behind it:

| Area | Change | Commits |
|---|---|---|
| Build | Builds with SDL < 2.0.22; compiler warnings cleaned up | ebea2af |
| Install | `make install`/`uninstall` with `~/bin` launchers; `rom` may be a symlink to the installed ROMs; the disk tools (`a2fs`) and a cc65 SDK installed too | 5362a80, 831a817, 2fed052 |
| IIe video | TEXT drawn with the IIe video ROM (lowercase, inverse, MouseText); 80-column TEXT from aux memory, 80STORE keeps page 1 on screen | 8e869a4, 4187b00 |
| IIe aux memory | `--aux` / `A2_AUX` = `0`, `64K`, `512K`, `1M`, `4M`, `8M`: extended 80-column card or RamWorks III banking at `$C071`-`$C077` | ed1ff1e, 7d7d653 |
| RAM2E II | `--aux RAM2E`: Garrett's Workshop RAM2E II after its HDL -- command sequence, detection, capacity mask, LED, settings saved in `ram2e.nvm`; GWRAM.SYSTEM works | 7d7d653 |
| IIe double-res | Double hi-res and double lo-res when DHIRES (`$C05E`), 80COL and an aux card are on; colours as MAME; `examples/dblres` | 4c14713 |
| Disk II | Timed disk model: a write starts on the next nibble, not the one just read | 7943cab |
| VERA | Line buffers, SCANLINE, VSTART and sprite timing per the 48.0.1 HDL; audio on VERA time, IRQ per instruction, mid-line raster effects; ISR write clears bits 2:0 only; SPI per `spictrl.v` with an SD card image; 16-bit PCM fixed | 17e1791, 92f4bd4, 484a5c6, 1aa0e1e |
| VEBRA | `--vebra` / `A2_VEBRA=1`: the board with the blit-0.1 bitstream (1 bpp screen, desktop, blitter in `$1B-$1D`, no audio), the engine shared with atari800 and VICE (`vebra_blit.c`); `examples/test_blit`; every `A2_VERA_X` / `--vera-X` also `A2_VEBRA_X` / `--vebra-X`, the SD card as `A2_VERA_SDCARD`, the debug variables prefixed | - |
| VERAQD | `--veraqd` / `A2_VERAQD=1`: the board with the qd-0.1 bitstream (1 bpp screen, cursor, desktop, the QuickDraw engine in `$0D-$1D`, no audio), the engine shared with atari800 and VICE (`veraqd.c`, `veraqd_fw.h`, running the bitstream's firmware); `examples/test_qd`; window `VERAQD [A2]`; every `A2_VERA_X` / `--vera-X` also `A2_VERAQD_X` / `--veraqd-X`; `--vera-fw` | - |
| AppleMouse II | `--mouse SLOT` / `A2_MOUSE=SLOT`: the AppleMouse II card (`mousecard.c`). With the Apple EPROM 342-0270 (`--mouse-rom FILE` / `A2_MOUSE_ROM`, or a 342-0270 file in `rom/`; not included) the card is the real one: the 6502 firmware runs from the banked slot ROM, a 6821 PIA at `$C0n0-$C0n3` (port A, control A, port B, control B; direct PIA access works) with the ROM bank bits and handshake on port B, and a 68705 command model (SETMOUSE, READMOUSE, SERVEMOUSE, CLEARMOUSE, POSMOUSE, CLAMPMOUSE, HOMEMOUSE, INITMOUSE, TIMEMOUSE, RDMEMMOUSE). Without the EPROM a built-in 256-byte stub keeps the old behaviour (documented firmware entries and identification bytes, commands run in the emulator). The host mouse over the Apple window sets the position within the clamp window; a click in the VERA/VEBRA window captures the pointer (relative motion, 1 count per host pixel), **Alt+M** gives it back. Never in the VERA's slot (nor the Disk II's, the RAM card's, the SNES MAX's, the hard disk's or the IIe's slot 3): the emulator stops and says which slot is free. a2run: `--mouse SLOT`, `--mouse-rom FILE` and the input events `mdx N`, `mdy N`, `mb 0|1`; `A2_MOUSELOG=1` traces the card; `examples/test_mouse` (`make test`, 38 checks with the EPROM, 37 with the stub); works with OpenGEOS (its Apple II driver) and Apple II DeskTop | |
| RBL-A2 | `A2_VERA_CARD=rbl` / `--vera-card rbl`: VERA Module RBL-A2, the VERA + a Slinky RAM disk with a ProDOS slot ROM in one slot; `vera_detect()` maps its VERA in | a749511 |
| VERA slot | Configurable slot (`A2_VERA_SLOT`, `--vera-slot`); runtime slot detection for programs, robust against the hard disk and the floating bus | cd7ba20, 2c17344, f96c473, 2517f88, 40c0870 |
| Windows | Close from the X of either window; cursor hidden; window titles show the model, VERA window `VERA [A2]` (`VEBRA [A2]` with `--vebra`, `VERAQD [A2]` with `--veraqd`); `a2emu-vera-windows` places the windows of a2emu, VICE (`VERA [C64]`) and atari800 (`VERA [A8]`), or their `VEBRA [..]` / `VERAQD [..]` | 0e12d91, cac8ca5, 494f8bd, 6a43b11, 94c3f19 |
| Examples | `hello`, `fstest` (A2FS on a Disk II, no DOS), `memtest`, `sdtest`, `vera_demo`, `test_blit` (the VEBRA), `test_qd` (the VERAQD), `test_mouse` (the AppleMouse card); VERA_C64 test ports `test_font`, `test_scrolling`, `test_maze`, `test_fx`, `test_matrix`, `test_irq`; `ramworks` (aux banking + RAM2E); VERA stores without the NMOS dummy read | 52416cc, 91cbfa0, 9b9060c, 5d95fe0, eee485c, 4f65783, dc2772c, 578bd22, 1f8357b, 197860b, ed1ff1e, 7d7d653 |
| SD card | Image offsets are 64-bit: images over 2 GB work in the Windows build too (upstream's SD card is not taken: the one above has more commands, CRCs, Ncr/Nac, CMD25, read-only images) | 3bae7d4 |
| Clock | No-Slot Clock (DS1216E) on the IIe for libvera's `plat_rtc`: runs with the machine, starts from the date saved by the last run (`A2_NSC_FILE`), never goes back; `A2_NSC=0` removes it | def0be6 |
| Docs | Where the ROMs came from (and that downloading them needs the hardware); `PR#3` needs aux memory; this table | a41f1aa, 4b883c2 |

A2VERA code: @fletto666 
YMFM integration: @sandlbn
