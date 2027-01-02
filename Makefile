ZOS_PATH ?= ../Zeal-8-bit-OS
ZVB_SDK_PATH ?= ../Zeal-VideoBoard-SDK
BIN=bin/128alch.bin
OBJ=obj/main.rel obj/game.rel obj/save.rel obj/sound.rel obj/img.rel obj/dzx0_standard.rel obj/pad.rel
IMG=img/gfx_aa.zx0 img/gfx_ab.zx0 img/gfx_ac.zx0 img/gfx_ad.zx0
CC=sdcc
CFLAGS=-mz80 --std-c2x -c -I $(ZOS_PATH)/sdk/sdcc/include/ -I $(ZVB_SDK_PATH)/include --codeseg TEXT --debug
AS=sdasz80 -o -l -s
OBJCOPY=objcopy
LD=sdldz80
LDFLAGS=-n -y -mjwx -i -b _HEADER=0x4000 -k $(ZOS_PATH)/sdk/sdcc/lib -l z80 $(ZOS_LDFLAGS)
ZOS_LIBS=-k $(ZVB_SDK_PATH)/lib -l zvb_sound -l zvb_gfx
PYTHON ?= python
EMULATOR ?= ../Zeal-NativeEmulator/build-win64/zeal-headless.exe
ROM = $(ZOS_PATH)/build/os_with_romdisk.img
# HostFS-capable ROM for the save-feature tests (make test-save): the
# default ROM installed by the Zeal tooling mounts the host dir passed
# with --hostfs as H:, which the game falls back to for its save file.
HOSTFS_ROM ?= $(APPDATA)/.zeal8bit/roms/default.img
TESTS ?=
all: init $(BIN)

PHONY: init clean reallyclean test test-save

init:
	@mkdir -p obj
	@mkdir -p bin

$(BIN): $(OBJ)
	$(LD) $(LDFLAGS) -o $(BIN:.bin=.ihx) \
	$(ZOS_PATH)/sdk/sdcc/bin/zos_crt0.rel $(OBJ) $(ZOS_LIBS)
	$(OBJCOPY) --input-target=ihex --output-target binary $(BIN:.bin=.ihx) $(BIN)
	cp $(BIN) s

test: init $(BIN)
	$(PYTHON) tools/run_headless.py $(TESTS) --emu $(EMULATOR) --rom $(ROM) --bin $(BIN) --map $(BIN:.bin=.map)

# Save-feature scenario: three emulator runs against one host dir mounted
# as H: (fresh save -> reload -> corrupt-primary .bak fallback), with
# host-side verification of the save file bytes.  Needs the HostFS ROM.
test-save: init $(BIN)
	$(PYTHON) tools/run_save_test.py --emu $(EMULATOR) --rom $(HOSTFS_ROM) --bin $(BIN) --map $(BIN:.bin=.map)

obj/%.rel: src/%.c
	$(CC) $(CFLAGS) -o $@ $<

obj/%.rel: src/%.asm
	$(AS) $@ $<

img/%.zts: img/%.gif
	$(ZVB_SDK_PATH)/tools/zeal2gif/gif2zeal.py -i $<

obj/game.rel: src/game.c src/game.h src/main.h src/save.h src/sound.h
obj/main.rel: src/main.c src/game.h src/img.h src/save.h src/pad.h src/sound.h
obj/save.rel: src/save.c src/save.h
obj/sound.rel: src/sound.c src/sound.h
obj/pad.rel: src/pad.asm
obj/img.rel: src/img.asm $(IMG)

clean:
	-rm $(OBJ)
	-rm $(BIN)
	-rm obj/*.lst obj/*.sym obj/*.adb obj/*.asm
	-rm bin/*.ihx bin/*.noi bin/*.map bin/*.cdb

reallyclean: clean
	-rm img/*.zts img/*.ztp


img/gfx_aa: img/spritesheet.zts
	split -b 16384 img/spritesheet.zts img/gfx_

img/gfx_ab: img/spritesheet.zts
	split -b 16384 img/spritesheet.zts img/gfx_

img/gfx_ac: img/spritesheet.zts
	split -b 16384 img/spritesheet.zts img/gfx_

img/gfx_ad: img/spritesheet.zts
	split -b 16384 img/spritesheet.zts img/gfx_

# Portable compression: tools/zx0.py is a stdlib-only port of the
# reference zx0 tool and produces byte-identical output, so no zx0.exe
# is needed.  Trade-off: pure Python is slower (~1 min per 16 KB blob).
img/%.zx0: img/% tools/zx0.py
	$(PYTHON) tools/zx0.py -f $<
