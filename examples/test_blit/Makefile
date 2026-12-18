# test_blit.dsk: the VEBRA (blit-0.1 bitstream) blitter test (port of VERA_ATARI_PBI's test_blit).
#   make            -> test_blit.dsk
#   make test       -> run headless in a2run --vebra, VEBRA screenshot in test_blit.png;
#                      fails unless the screen says ALL TESTS PASSED
#   make run        -> boot it in a2emu --vebra
# Outside this tree, with the emulator installed: SDK := $(shell a2fs sdk), A2FS = a2fs
CL65    ?= cl65
SDK     ?= ../../sdk
VERA    ?= ../vera
A2FS    ?= python3 ../../tools/a2fs.py
MODEL   ?= iiee
A2RUN   ?= a2run
A2EMU   ?= a2emu
FRAMES  ?= 1500

all: test_blit.dsk

test_blit.bin: test_blit.c $(VERA)/vera.c $(VERA)/vera.h $(VERA)/vera_io.s $(VERA)/vera_irq.s $(VERA)/vera_irq.h $(VERA)/delay.s $(SDK)/a2emu-vera.cfg
	$(CL65) -t apple2 -C $(SDK)/a2emu-vera.cfg -Osir -Cl -I $(VERA) \
	  -o $@ test_blit.c $(VERA)/vera.c $(VERA)/vera_io.s $(VERA)/vera_irq.s $(VERA)/delay.s

$(SDK)/boot.sector: $(SDK)/boot.s
	$(MAKE) -C ../.. sdk/boot.sector

test_blit.dsk: test_blit.bin $(SDK)/boot.sector
	$(A2FS) mkimage $@ test_blit.bin

test: test_blit.dsk
	@out=$$($(A2RUN) --vebra --model $(MODEL) --disk1 test_blit.dsk --no-writeback --frames $(FRAMES) --text --quiet \
	  --shot-exit test_blit.png --shot-full); \
	echo "$$out" | grep -v '^|  *|$$'; \
	echo "$$out" | grep -q 'ALL TESTS PASSED'

run: test_blit.dsk
	A2_MODEL=$(if $(filter plus,$(MODEL)),,$(MODEL)) $(A2EMU) --vebra test_blit.dsk

clean:
	rm -f *.o $(VERA)/*.o *.bin test_blit.dsk test_blit.png

.PHONY: all test run clean
