#
# KodiPS4 - Native Test
#
# Builds an Orbis OS ELF, converts it to eboot.bin, and packs an installable
# fake PKG with the OpenOrbis tools. Nothing here needs GNM, PSBC or a GPU.
#
# Usage:
#   make                     # main app: ELF + eboot.bin + PKG
#   make diag                # Stage B diagnostic app: ELF + eboot.bin + PKG
#   make gpu                 # Stage C GPU test app: ELF + eboot.bin + PKG
#   make verify              # check all three PKGs (ELF, tree, metadata, icon)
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

# Stage B diagnostic: a separate application with its own TITLE_ID, so it can
# be installed next to the main application.
DIAG_TITLE      := KodiPS4 Stage B Test
DIAG_TITLE_ID   := KODI00002
DIAG_CONTENT_ID := IV0000-KODI00002_00-KODIDIAG00000001

# Stage C GPU test: OpenGL ES 2.0 through libScePigletv2VSH, in its own
# application so the working main build is untouched.
GPU_TITLE      := KodiPS4 GPU Test
GPU_TITLE_ID   := KODI00003
GPU_CONTENT_ID := IV0000-KODI00003_00-KODIGPUTEST00001

PROJECT      := kodi-ps4-native
DIAG_PROJECT := kodi-ps4-stage-b
GPU_PROJECT  := kodi-ps4-gpu-test
BUILD        := build
DIAG_BUILD   := $(BUILD)/stage-b
GPU_BUILD    := $(BUILD)/gpu
OBJ          := $(BUILD)/main.o
ELF          := $(BUILD)/$(PROJECT).elf
OELF         := $(BUILD)/$(PROJECT).oelf
EBOOT        := $(BUILD)/eboot.bin
SFO          := $(BUILD)/sce_sys/param.sfo
ICON         := $(BUILD)/sce_sys/icon0.png
GP4          := $(BUILD)/pkg.gp4
PKG          := $(BUILD)/$(CONTENT_ID).pkg

DIAG_OBJ     := $(DIAG_BUILD)/stage_b.o
DIAG_ELF     := $(DIAG_BUILD)/$(DIAG_PROJECT).elf
DIAG_OELF    := $(DIAG_BUILD)/$(DIAG_PROJECT).oelf
DIAG_EBOOT   := $(DIAG_BUILD)/eboot.bin
DIAG_SFO     := $(DIAG_BUILD)/sce_sys/param.sfo
DIAG_ICON    := $(DIAG_BUILD)/sce_sys/icon0.png
DIAG_GP4     := $(DIAG_BUILD)/pkg.gp4
DIAG_PKG     := $(DIAG_BUILD)/$(DIAG_CONTENT_ID).pkg

GPU_OBJ      := $(GPU_BUILD)/stage_gpu.o
GPU_ELF      := $(GPU_BUILD)/$(GPU_PROJECT).elf
GPU_OELF     := $(GPU_BUILD)/$(GPU_PROJECT).oelf
GPU_EBOOT    := $(GPU_BUILD)/eboot.bin
GPU_SFO      := $(GPU_BUILD)/sce_sys/param.sfo
GPU_ICON     := $(GPU_BUILD)/sce_sys/icon0.png
GPU_GP4      := $(GPU_BUILD)/pkg.gp4
GPU_PKG      := $(GPU_BUILD)/$(GPU_CONTENT_ID).pkg

# The official Kodi icon lives at the root of the repository. It is read here
# and never changed.
OFFICIAL_ICON := ../icon.png

TOOLCHAIN    ?= $(OO_PS4_TOOLCHAIN)
BIN          := $(TOOLCHAIN)/bin/linux
CLANG        ?= clang
LD_LLD       ?= ld.lld
PYTHON       ?= python3

# The OpenOrbis libc and libSceFios2 modules and the right.sprx file must be
# inside the PKG. A PKG without them installs but fails at launch with
# "The data is corrupted". The toolchain ships them with its samples.
SUPPORT_SRC  := $(TOOLCHAIN)/samples/hello_world
SUPPORT      := $(BUILD)/sce_module/libc.prx \
                $(BUILD)/sce_module/libSceFios2.prx \
                $(BUILD)/sce_sys/about/right.sprx
DIAG_SUPPORT := $(DIAG_BUILD)/sce_module/libc.prx \
                $(DIAG_BUILD)/sce_module/libSceFios2.prx \
                $(DIAG_BUILD)/sce_sys/about/right.sprx
GPU_SUPPORT  := $(GPU_BUILD)/sce_module/libc.prx \
                $(GPU_BUILD)/sce_module/libSceFios2.prx \
                $(GPU_BUILD)/sce_sys/about/right.sprx

# The GPU test needs the Piglet OpenGL ES 2.0 library and its precompiled
# shader module. Both are system libraries; no Sony binary is shipped here.
LIBS         := -lc -lkernel -lSceVideoOut -lScePad -lSceUserService -lSceSystemService
DIAG_LIBS    := -lc -lkernel -lSceVideoOut -lSceSystemService
GPU_LIBS     := -lc -lkernel -lSceVideoOut -lScePad -lSceUserService -lSceSystemService \
                -lSceSysmodule -lScePigletv2VSH

CFLAGS       := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -O2 \
                -Wall -Wextra -Wno-unused-parameter \
                -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include
LDFLAGS      := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr \
                -L$(TOOLCHAIN)/lib $(TOOLCHAIN)/lib/crt1.o

# PkgTool.Core is a .NET binary. It needs ICU or the invariant mode.
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT := 1

.PHONY: all diag gpu verify clean check-toolchain

all: $(PKG)

diag: $(DIAG_PKG)

gpu: $(GPU_PKG)

check-toolchain:
	@test -n "$(TOOLCHAIN)" || { echo "OO_PS4_TOOLCHAIN is not set"; exit 1; }
	@test -f "$(TOOLCHAIN)/link.x" || { echo "no link.x in $(TOOLCHAIN)"; exit 1; }
	@test -x "$(BIN)/PkgTool.Core" || { echo "no PkgTool.Core in $(BIN)"; exit 1; }
	@test -f "$(SUPPORT_SRC)/sce_sys/about/right.sprx" || \
		{ echo "no right.sprx in $(SUPPORT_SRC)"; exit 1; }
	@test -f "$(SUPPORT_SRC)/sce_module/libc.prx" || \
		{ echo "no libc.prx in $(SUPPORT_SRC)"; exit 1; }
	@test -f "$(TOOLCHAIN)/lib/libScePigletv2VSH.so" || \
		{ echo "no libScePigletv2VSH stub in $(TOOLCHAIN)/lib"; exit 1; }
	@test -f "$(TOOLCHAIN)/include/orbis/Pigletv2VSH.h" || \
		{ echo "no Pigletv2VSH.h in $(TOOLCHAIN)/include/orbis"; exit 1; }

$(BUILD) $(BUILD)/sce_sys $(BUILD)/sce_sys/about $(BUILD)/sce_module \
$(DIAG_BUILD) $(DIAG_BUILD)/sce_sys $(DIAG_BUILD)/sce_sys/about $(DIAG_BUILD)/sce_module \
$(GPU_BUILD) $(GPU_BUILD)/sce_sys $(GPU_BUILD)/sce_sys/about $(GPU_BUILD)/sce_module:
	mkdir -p $@

# Support modules are copied, not generated. They come with the toolchain.
$(BUILD)/sce_module/%.prx: $(SUPPORT_SRC)/sce_module/%.prx
	@mkdir -p $(dir $@)
	cp $< $@

$(DIAG_BUILD)/sce_module/%.prx: $(SUPPORT_SRC)/sce_module/%.prx
	@mkdir -p $(dir $@)
	cp $< $@

$(BUILD)/sce_sys/about/right.sprx: $(SUPPORT_SRC)/sce_sys/about/right.sprx
	@mkdir -p $(dir $@)
	cp $< $@

$(DIAG_BUILD)/sce_sys/about/right.sprx: $(SUPPORT_SRC)/sce_sys/about/right.sprx
	@mkdir -p $(dir $@)
	cp $< $@

$(GPU_BUILD)/sce_module/%.prx: $(SUPPORT_SRC)/sce_module/%.prx
	@mkdir -p $(dir $@)
	cp $< $@

$(GPU_BUILD)/sce_sys/about/right.sprx: $(SUPPORT_SRC)/sce_sys/about/right.sprx
	@mkdir -p $(dir $@)
	cp $< $@

$(OBJ): src/main.c src/font8x8.h | $(BUILD)
	$(CLANG) $(CFLAGS) -DAPP_CONTENT_ID=\"$(CONTENT_ID)\" -o $@ $<

$(ELF): $(OBJ) | $(BUILD)
	$(LD_LLD) $(OBJ) -o $@ $(LDFLAGS) $(LIBS)

$(EBOOT): $(ELF) | $(BUILD)
	cd $(BUILD) && $(abspath $(BIN))/create-fself -in=$(PROJECT).elf -out=$(PROJECT).oelf \
		--eboot eboot.bin --paid 0x3800000000000011

# The icon is the official Kodi artwork, resampled to the 512x512 RGBA PNG
# that the console expects. The source file is only read.
$(ICON): tools/make_icon0.py $(OFFICIAL_ICON) | $(BUILD)/sce_sys
	$(PYTHON) tools/make_icon0.py $@ $(OFFICIAL_ICON)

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

$(GP4): $(EBOOT) $(SFO) $(ICON) $(SUPPORT) | $(BUILD)
	cd $(BUILD) && $(abspath $(BIN))/create-gp4 -out pkg.gp4 --content-id=$(CONTENT_ID) \
		--files "eboot.bin sce_module/libc.prx sce_module/libSceFios2.prx sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png"

$(PKG): $(GP4) | $(BUILD)
	cd $(BUILD) && $(abspath $(BIN))/PkgTool.Core pkg_build pkg.gp4 .

$(DIAG_OBJ): src/stage_b.c src/font8x8.h | $(DIAG_BUILD)
	$(CLANG) $(CFLAGS) -DAPP_CONTENT_ID=\"$(DIAG_CONTENT_ID)\" -o $@ $<

$(DIAG_ELF): $(DIAG_OBJ) | $(DIAG_BUILD)
	$(LD_LLD) $(DIAG_OBJ) -o $@ $(LDFLAGS) $(DIAG_LIBS)

$(DIAG_EBOOT): $(DIAG_ELF) | $(DIAG_BUILD)
	cd $(DIAG_BUILD) && $(abspath $(BIN))/create-fself -in=$(DIAG_PROJECT).elf \
		-out=$(DIAG_PROJECT).oelf --eboot eboot.bin --paid 0x3800000000000011

$(DIAG_ICON): $(ICON) | $(DIAG_BUILD)/sce_sys
	cp $< $@

$(DIAG_SFO): Makefile | $(DIAG_BUILD)/sce_sys
	$(BIN)/PkgTool.Core sfo_new $@
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BIN)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(BIN)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(DIAG_CONTENT_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(DIAG_TITLE)'
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(DIAG_TITLE_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

$(DIAG_GP4): $(DIAG_EBOOT) $(DIAG_SFO) $(DIAG_ICON) $(DIAG_SUPPORT) | $(DIAG_BUILD)
	cd $(DIAG_BUILD) && $(abspath $(BIN))/create-gp4 -out pkg.gp4 --content-id=$(DIAG_CONTENT_ID) \
		--files "eboot.bin sce_module/libc.prx sce_module/libSceFios2.prx sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png"

$(DIAG_PKG): $(DIAG_GP4) | $(DIAG_BUILD)
	cd $(DIAG_BUILD) && $(abspath $(BIN))/PkgTool.Core pkg_build pkg.gp4 .

$(GPU_OBJ): src/stage_gpu.c src/font8x8.h | $(GPU_BUILD)
	$(CLANG) $(CFLAGS) -DAPP_CONTENT_ID=\"$(GPU_CONTENT_ID)\" -o $@ $<

$(GPU_ELF): $(GPU_OBJ) | $(GPU_BUILD)
	$(LD_LLD) $(GPU_OBJ) -o $@ $(LDFLAGS) $(GPU_LIBS)

$(GPU_EBOOT): $(GPU_ELF) | $(GPU_BUILD)
	cd $(GPU_BUILD) && $(abspath $(BIN))/create-fself -in=$(GPU_PROJECT).elf \
		-out=$(GPU_PROJECT).oelf --eboot eboot.bin --paid 0x3800000000000011

$(GPU_ICON): $(ICON) | $(GPU_BUILD)/sce_sys
	cp $< $@

# Stage C metadata: ONE controlled change at a time.
#
# Proven on the console (launches and shows the CPU screen): APP_TYPE 1,
# ATTRIBUTE 0, CATEGORY gd, SYSTEM_VER 0, no ATTRIBUTE2, no FORMAT.
#
# Experiment 1 changes CATEGORY from gd to gde and nothing else. gde is the
# category of the OpenOrbis Piglet sample, and Piglet is reported to run only
# in gde. APP_TYPE, ATTRIBUTE, SYSTEM_VER, TITLE_ID, CONTENT_ID and the PAID
# value stay as they are. ATTRIBUTE2 and FORMAT stay absent.
#
# The previous black screen came from changing five fields at once (APP_TYPE 0,
# CATEGORY gde, ATTRIBUTE 0x20814016, ATTRIBUTE2 6, FORMAT obs, SYSTEM_VER
# 0x3fc). See app/README.md for the order and the evidence.
$(GPU_SFO): Makefile | $(GPU_BUILD)/sce_sys
	$(BIN)/PkgTool.Core sfo_new $@
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BIN)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gde'
	$(BIN)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(GPU_CONTENT_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(GPU_TITLE)'
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(GPU_TITLE_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

$(GPU_GP4): $(GPU_EBOOT) $(GPU_SFO) $(GPU_ICON) $(GPU_SUPPORT) | $(GPU_BUILD)
	cd $(GPU_BUILD) && $(abspath $(BIN))/create-gp4 -out pkg.gp4 --content-id=$(GPU_CONTENT_ID) \
		--files "eboot.bin sce_module/libc.prx sce_module/libSceFios2.prx sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png"

$(GPU_PKG): $(GPU_GP4) | $(GPU_BUILD)
	cd $(GPU_BUILD) && $(abspath $(BIN))/PkgTool.Core pkg_build pkg.gp4 .

verify: $(PKG) $(DIAG_PKG) $(GPU_PKG)
	$(BIN)/readoelf $(ELF)
	$(PYTHON) tools/check_pkg.py $(PKG) $(CONTENT_ID)
	$(BIN)/readoelf $(DIAG_ELF)
	$(PYTHON) tools/check_pkg.py $(DIAG_PKG) $(DIAG_CONTENT_ID)
	$(BIN)/readoelf $(GPU_ELF)
	$(PYTHON) tools/check_pkg.py $(GPU_PKG) $(GPU_CONTENT_ID) gde
	@cmp -s $(ICON) $(DIAG_ICON) || { echo "Stage B icon0.png is not the official icon"; exit 1; }
	@cmp -s $(ICON) $(GPU_ICON) || { echo "Stage C icon0.png is not the official icon"; exit 1; }
	@echo "Icon: all three PKGs use sce_sys/icon0.png derived from $(OFFICIAL_ICON)"

clean:
	rm -rf $(BUILD)
