# test_mouse.dsk: the AppleMouse II card test (a2emu --mouse SLOT), a cc65 program on a self-booting Disk II image.
#   make            -> test_mouse.dsk
#   make test       -> run headless in a2run --mouse 2 with the motion of test_mouse.ev; fails unless the screen says ALL TESTS PASSED
#   make run        -> boot it in a2emu --mouse 2 (the card answers to the script only in a2run; move the real mouse over the Apple window)
# Outside this tree, with the emulator installed: SDK := $(shell a2fs sdk), A2FS = a2fs
CL65    ?= cl65
SDK     ?= ../../sdk
A2FS    ?= python3 ../../tools/a2fs.py
MODEL   ?= iiee
A2RUN   ?= a2run
A2EMU   ?= a2emu
FRAMES  ?= 3000

all: test_mouse.dsk

test_mouse.bin: test_mouse.c test_mouse_fw.s $(SDK)/a2emu-vera.cfg
	$(CL65) -t apple2 -C $(SDK)/a2emu-vera.cfg -Osir -Cl -o $@ test_mouse.c test_mouse_fw.s

$(SDK)/boot.sector: $(SDK)/boot.s
	$(MAKE) -C ../.. sdk/boot.sector

test_mouse.dsk: test_mouse.bin $(SDK)/boot.sector
	$(A2FS) mkimage $@ test_mouse.bin

test: test_mouse.dsk
	@out=$$($(A2RUN) --mouse 2 --model $(MODEL) --disk1 test_mouse.dsk --no-writeback --input test_mouse.ev --frames $(FRAMES) --text --quiet); \
	echo "$$out" | grep -v '^|  *|$$'; \
	echo "$$out" | grep -q 'ALL TESTS PASSED'

run: test_mouse.dsk
	A2_MODEL=$(if $(filter plus,$(MODEL)),,$(MODEL)) $(A2EMU) --mouse 2 test_mouse.dsk

clean:
	rm -f *.o *.bin test_mouse.dsk

.PHONY: all test run clean
