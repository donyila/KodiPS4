#
# KodiPS4 - Native Test
#
# Builds an Orbis OS ELF, converts it to eboot.bin, and packs an installable
# fake PKG with the OpenOrbis tools. Nothing here needs GNM, PSBC or a GPU.
#
# Usage:
#   make                     # ELF + eboot.bin + PKG
#   make verify              # check the ELF segments and the PKG
#   make clean
#
# Required environment:
#   OO_PS4_TOOLCHAIN   path to the OpenOrbis PS4Toolchain directory
#                      (default /opt/OpenOrbis/PS4Toolchain)
#   CLANG, LD_LLD      clang and ld.lld 18, found on PATH by default
#
# The toolchain release is v0.5.4 (toolchain-llvm-18.tar.gz).
#

TITLE        := KodiPS4 Native Test
VERSION      := 01.00
# TITLE_ID must match [A-Z]{4}[0-9]{5}: the console rejects anything else
# (CE-32957-6, SCE_BGFT_ERROR_INVALID_CONTENTID). The old "KODIP0001" had a
# letter where the fifth character must be a digit.
TITLE_ID     := KODI00001
CONTENT_ID   := IV0000-KODI00001_00-KODIPS4NATIVE000

PROJECT      := kodi-ps4-native
BUILD        := build
OBJ          := $(BUILD)/main.o
ELF          := $(BUILD)/$(PROJECT).elf
OELF         := $(BUILD)/$(PROJECT).oelf
EBOOT        := $(BUILD)/eboot.bin
SFO          := $(BUILD)/sce_sys/param.sfo
ICON         := $(BUILD)/sce_sys/icon0.png
GP4          := $(BUILD)/pkg.gp4
PKG          := $(BUILD)/$(CONTENT_ID).pkg

TOOLCHAIN    ?= $(OO_PS4_TOOLCHAIN)
BIN          := $(TOOLCHAIN)/bin/linux
CLANG        ?= clang
LD_LLD       ?= ld.lld
PYTHON       ?= python3

LIBS         := -lc -lkernel -lSceVideoOut -lScePad -lSceUserService -lSceSystemService

CFLAGS       := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -O2 \
                -Wall -Wextra -Wno-unused-parameter \
                -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include \
                -DAPP_CONTENT_ID=\"$(CONTENT_ID)\"
LDFLAGS      := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr \
                -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o

# PkgTool.Core is a .NET binary. It needs ICU or the invariant mode.
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT := 1

.PHONY: all verify clean check-toolchain

all: $(PKG)

check-toolchain:
	@test -n "$(TOOLCHAIN)" || { echo "OO_PS4_TOOLCHAIN is not set"; exit 1; }
	@test -f "$(TOOLCHAIN)/link.x" || { echo "no link.x in $(TOOLCHAIN)"; exit 1; }
	@test -x "$(BIN)/PkgTool.Core" || { echo "no PkgTool.Core in $(BIN)"; exit 1; }

$(BUILD) $(BUILD)/sce_sys:
	mkdir -p $@

$(OBJ): src/main.c src/font8x8.h | $(BUILD)
	$(CLANG) $(CFLAGS) -o $@ $<

$(ELF): $(OBJ) | $(BUILD)
	$(LD_LLD) $(OBJ) -o $@ $(LDFLAGS)

$(EBOOT): $(ELF) | $(BUILD)
	cd $(BUILD) && $(abspath $(BIN))/create-fself -in=$(PROJECT).elf -out=$(PROJECT).oelf \
		--eboot eboot.bin --paid 0x3800000000000011

$(ICON): tools/make_icon0.py src/font8x8.h | $(BUILD)/sce_sys
	$(PYTHON) tools/make_icon0.py $@

$(SFO): Makefile | $(BUILD)/sce_sys
	$(BIN)/PkgTool.Core sfo_new $@
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BIN)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(BIN)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

$(GP4): $(EBOOT) $(SFO) $(ICON) | $(BUILD)
	cd $(BUILD) && $(abspath $(BIN))/create-gp4 -out pkg.gp4 --content-id=$(CONTENT_ID) \
		--files "eboot.bin sce_sys/param.sfo sce_sys/icon0.png"

$(PKG): $(GP4) | $(BUILD)
	cd $(BUILD) && $(abspath $(BIN))/PkgTool.Core pkg_build pkg.gp4 .

verify: $(PKG)
	$(BIN)/readoelf $(ELF)
	$(PYTHON) tools/check_pkg.py $(PKG) $(CONTENT_ID)

clean:
	rm -rf $(BUILD)
