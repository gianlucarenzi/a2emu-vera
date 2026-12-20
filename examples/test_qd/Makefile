# test_qd.dsk: the VERAQD (qd-0.1 bitstream, the QuickDraw engine) test, the Apple II counterpart of the C64 program of
# VICE's check (OpenGEOS tests/vice_veraqd_prg.c).
#   make            -> test_qd.dsk
#   make test       -> run headless in a2run --veraqd, VERAQD screenshot in test_qd.png;
#                      fails unless the screen says ALL TESTS PASSED and the picture (check_shot.py) is the scene
#   make run        -> boot it in a2emu --veraqd
# Outside this tree, with the emulator installed: SDK := $(shell a2fs sdk), A2FS = a2fs
CL65    ?= cl65
SDK     ?= ../../sdk
VERA    ?= ../vera
A2FS    ?= python3 ../../tools/a2fs.py
MODEL   ?= iiee
A2RUN   ?= a2run
A2EMU   ?= a2emu
FRAMES  ?= 1500

all: test_qd.dsk

test_qd.bin: test_qd.c $(VERA)/vera.c $(VERA)/vera.h $(VERA)/vera_io.s $(VERA)/delay.s $(SDK)/a2emu-vera.cfg
	$(CL65) -t apple2 -C $(SDK)/a2emu-vera.cfg -Osir -Cl -I $(VERA) \
	  -o $@ test_qd.c $(VERA)/vera.c $(VERA)/vera_io.s $(VERA)/delay.s

$(SDK)/boot.sector: $(SDK)/boot.s
	$(MAKE) -C ../.. sdk/boot.sector

test_qd.dsk: test_qd.bin $(SDK)/boot.sector
	$(A2FS) mkimage $@ test_qd.bin

test: test_qd.dsk
	@out=$$($(A2RUN) --veraqd --model $(MODEL) --disk1 test_qd.dsk --no-writeback --frames $(FRAMES) --text --quiet \
	  --shot-exit test_qd.png --shot-full); \
	echo "$$out" | grep -v '^|  *|$$'; \
	echo "$$out" | grep -q 'ALL TESTS PASSED' && python3 check_shot.py test_qd.png

run: test_qd.dsk
	A2_MODEL=$(if $(filter plus,$(MODEL)),,$(MODEL)) $(A2EMU) --veraqd test_qd.dsk

clean:
	rm -f test_qd.bin test_qd.dsk test_qd.png

.PHONY: all test run clean
