# Brother WP-2410 DS Bare-Metal C Scaffold (SDCC / Z180)
# Target environment: Linux or WSL on Windows

APP_NAME  ?= HELLO
BUILD_DIR := build

SDCC      ?= sdcc
SDAS      ?= sdasz80
PYTHON    ?= python3

# Memory map (verified against stock ADDRESS.APL / TUTOR.APL / SPREAD.APL):
#   0x0000..0x4FFF : Brother OS ROM / workspace (preserved untouched)
#   0x5000..0x500A : Brother .APL 8-byte header + jp init at 0x5008
#   0x5010..0xCFFF : Code, native 8x16 fonts, initializers (~32 kB)
#   0xD000..0xFFFF : Writable RAM globals/BSS + downward stack from 0xFFFE
CODE_LOC  := 0x5010
DATA_LOC  := 0xD000

CFLAGS    := -mz180 --std-c11 --opt-code-size -Isrc
LDFLAGS   := -mz180 --no-std-crt0 --code-loc $(CODE_LOC) --data-loc $(DATA_LOC)

SHARED_OBJS := \
	$(BUILD_DIR)/video.rel \
	$(BUILD_DIR)/font_brother.rel \
	$(BUILD_DIR)/keyboard.rel

CRT0_OBJ      := $(BUILD_DIR)/crt0.rel
CRT0_COOP_OBJ := $(BUILD_DIR)/crt0_coop.rel
BOS_OBJ       := $(BUILD_DIR)/bos.rel

IHX       := $(BUILD_DIR)/$(APP_NAME).ihx
APL       := $(BUILD_DIR)/$(APP_NAME).APL
IMG       := $(BUILD_DIR)/wp2410-$(APP_NAME).img

ROMDUMP_IHX := $(BUILD_DIR)/ROMDUMP.ihx
ROMDUMP_APL := $(BUILD_DIR)/ROMDUMP.APL
ROMDUMP_IMG := $(BUILD_DIR)/wp2410-ROMDUMP.img

TERM_IHX    := $(BUILD_DIR)/TERM.ihx
TERM_APL    := $(BUILD_DIR)/TERM.APL
TERM_IMG    := $(BUILD_DIR)/wp2410-TERM.img

.PHONY: all apl img romdump term clean

all: apl img

apl: $(APL)

img: $(IMG)

romdump: $(ROMDUMP_APL) $(ROMDUMP_IMG)

term: $(TERM_APL) $(TERM_IMG)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.rel: src/%.s | $(BUILD_DIR)
	$(SDAS) -g -l -p -o $@ $<

$(BUILD_DIR)/%.rel: src/%.c src/wp2410.h | $(BUILD_DIR)
	$(SDCC) $(CFLAGS) -c -o $@ $<

# Note: crt0*.rel MUST be listed first so sdldz80 uses our segment ordering.
$(IHX): $(CRT0_OBJ) $(BUILD_DIR)/main.rel $(SHARED_OBJS)
	$(SDCC) $(LDFLAGS) -o $@ $(CRT0_OBJ) $(BUILD_DIR)/main.rel $(SHARED_OBJS)

$(APL): $(IHX) tools/ihx2apl.py
	$(PYTHON) tools/ihx2apl.py $(IHX) $@

$(IMG): $(APL) tools/mkfat720.py
	$(PYTHON) tools/mkfat720.py $(APL) $@ $(APP_NAME).APL

# Cooperative 512 kB software ROM dumper (uses Brother OS RST 0x28)
$(ROMDUMP_IHX): $(CRT0_COOP_OBJ) $(BOS_OBJ) $(BUILD_DIR)/romdump.rel $(SHARED_OBJS)
	$(SDCC) $(LDFLAGS) -o $@ $(CRT0_COOP_OBJ) $(BOS_OBJ) $(BUILD_DIR)/romdump.rel $(SHARED_OBJS)

$(ROMDUMP_APL): $(ROMDUMP_IHX) tools/ihx2apl.py
	$(PYTHON) tools/ihx2apl.py $(ROMDUMP_IHX) $@

$(ROMDUMP_IMG): $(ROMDUMP_APL) tools/mkfat720.py
	$(PYTHON) tools/mkfat720.py $(ROMDUMP_APL) $@ ROMDUMP.APL

# Z180 ASCI0/ASCI1 serial terminal (cooperative exit via crt0_coop.s)
$(TERM_IHX): $(CRT0_COOP_OBJ) $(BUILD_DIR)/term.rel $(BUILD_DIR)/serial.rel $(BUILD_DIR)/video.rel $(BUILD_DIR)/font_brother.rel
	$(SDCC) $(LDFLAGS) -o $@ $(CRT0_COOP_OBJ) $(BUILD_DIR)/term.rel $(BUILD_DIR)/serial.rel $(BUILD_DIR)/video.rel $(BUILD_DIR)/font_brother.rel

$(TERM_APL): $(TERM_IHX) tools/ihx2apl.py
	$(PYTHON) tools/ihx2apl.py $(TERM_IHX) $@

$(TERM_IMG): $(TERM_APL) tools/mkfat720.py
	$(PYTHON) tools/mkfat720.py $(TERM_APL) $@ TERM.APL

clean:
	rm -rf $(BUILD_DIR)
