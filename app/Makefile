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

# Stage D GNM test: native GNM triangle with precompiled PSBC shaders.
GNM_TITLE      := KodiPS4 Stage D GNM Test
GNM_TITLE_ID   := KODI00004
GNM_CONTENT_ID := IV0000-KODI00004_00-KODIGNMTEST00001
GNM_PROJECT    := kodi-ps4-gnm-test

BUILD        := build
GNM_BUILD     := $(BUILD)/gnm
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

GNM_OBJ      := $(GNM_BUILD)/stage_gnm.o
GNM_SHARED_OBJS := $(GNM_BUILD)/displayctx.o $(GNM_BUILD)/memalloc.o $(GNM_BUILD)/misc.o $(GNM_BUILD)/u_fs.o $(GNM_BUILD)/u_utility.o
GNM_ELF      := $(GNM_BUILD)/$(GNM_PROJECT).elf
GNM_OELF     := $(GNM_BUILD)/$(GNM_PROJECT).oelf
GNM_EBOOT    := $(GNM_BUILD)/eboot.bin
GNM_SFO      := $(GNM_BUILD)/sce_sys/param.sfo
GNM_ICON     := $(GNM_BUILD)/sce_sys/icon0.png
GNM_GP4      := $(GNM_BUILD)/pkg.gp4
GNM_PKG      := $(GNM_BUILD)/$(GNM_CONTENT_ID).pkg
GNM_SUPPORT  := $(GNM_BUILD)/sce_module/libc.prx \
               $(GNM_BUILD)/sce_module/libSceFios2.prx \
               $(GNM_BUILD)/sce_sys/about/right.sprx
GNM_ASSETS   := $(GNM_BUILD)/assets/misc/tri.vert.sb \
                $(GNM_BUILD)/assets/misc/tri.frag.sb \
                $(GNM_BUILD)/assets/misc/clear.frag.sb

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

.PHONY: all diag gpu gnm verify clean check-toolchain

all: $(PKG)

diag: $(DIAG_PKG)

gpu: $(GPU_PKG)

gnm: $(GNM_PKG)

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
$(GPU_BUILD) $(GPU_BUILD)/sce_sys $(GPU_BUILD)/sce_sys/about $(GPU_BUILD)/sce_module \
$(GNM_BUILD) $(GNM_BUILD)/sce_sys $(GNM_BUILD)/sce_sys/about $(GNM_BUILD)/sce_module \
$(GNM_BUILD)/assets $(GNM_BUILD)/assets/misc $(GNM_BUILD)/u:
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

$(GNM_BUILD)/sce_module/%.prx: $(SUPPORT_SRC)/sce_module/%.prx
	@mkdir -p $(dir $@)
	cp $< $@

$(GNM_BUILD)/sce_sys/about/right.sprx: $(SUPPORT_SRC)/sce_sys/about/right.sprx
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

$(GNM_ICON): $(ICON) | $(GNM_BUILD)/sce_sys
	cp $< $@

$(GNM_BUILD)/assets/misc/%.sb: assets/misc/%.sb | $(GNM_BUILD)/assets/misc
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

OPENGNM_PATH ?= /tmp/opengnm
OPENGNM_LIB   := $(OPENGNM_PATH)/libopengnm.a
GNM_LIBS      := -lc -lkernel -lSceGnmDriver -lSceVideoOut -lScePad -lSceUserService -lSceSystemService

$(OPENGNM_LIB):
	cp $(OPENGNM_PATH)/config.orbis.mak $(OPENGNM_PATH)/config.mak
	$(MAKE) -C $(OPENGNM_PATH) lib

$(GNM_BUILD)/u_fs.o: src/u/fs.c src/u/fs.h | $(GNM_BUILD)/u
	$(CLANG) $(CFLAGS) -DUSE_OPENGNM -I$(OPENGNM_PATH)/include -Isrc -o $@ $<

$(GNM_BUILD)/u_utility.o: src/u/utility.c src/u/utility.h src/u/vector.h | $(GNM_BUILD)/u
	$(CLANG) $(CFLAGS) -DUSE_OPENGNM -I$(OPENGNM_PATH)/include -Isrc -o $@ $<

$(GNM_BUILD)/displayctx.o: src/displayctx.c src/displayctx.h | $(GNM_BUILD)
	$(CLANG) $(CFLAGS) -DUSE_OPENGNM -I$(OPENGNM_PATH)/include -Isrc -o $@ $<

$(GNM_BUILD)/memalloc.o: src/memalloc.c src/memalloc.h | $(GNM_BUILD)
	$(CLANG) $(CFLAGS) -DUSE_OPENGNM -I$(OPENGNM_PATH)/include -Isrc -o $@ $<

$(GNM_BUILD)/misc.o: src/misc.c src/misc.h | $(GNM_BUILD)
	$(CLANG) $(CFLAGS) -DUSE_OPENGNM -I$(OPENGNM_PATH)/include -Isrc -o $@ $<

$(GNM_OBJ): src/stage_gnm.c src/displayctx.h src/memalloc.h src/misc.h | $(GNM_BUILD)
	$(CLANG) $(CFLAGS) -DUSE_OPENGNM -I$(OPENGNM_PATH)/include -Isrc -DAPP_CONTENT_ID=\"$(GNM_CONTENT_ID)\" -o $@ $<

$(GNM_ELF): $(GNM_OBJ) $(GNM_SHARED_OBJS) $(OPENGNM_LIB) | $(GNM_BUILD)
	$(LD_LLD) $(GNM_OBJ) $(GNM_SHARED_OBJS) -o $@ -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr -L$(TOOLCHAIN)/lib -L$(OPENGNM_PATH) $(TOOLCHAIN)/lib/crt1.o $(GNM_LIBS) -lopengnm

$(GNM_EBOOT): $(GNM_ELF) | $(GNM_BUILD)
	cd $(GNM_BUILD) && $(abspath $(BIN))/create-fself -in=$(GNM_PROJECT).elf \
		-out=$(GNM_PROJECT).oelf --eboot eboot.bin --paid 0x3800000000000011

$(GNM_SFO): Makefile | $(GNM_BUILD)/sce_sys
	$(BIN)/PkgTool.Core sfo_new $@
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BIN)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(BIN)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(GNM_CONTENT_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(GNM_TITLE)'
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(GNM_TITLE_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

$(GNM_GP4): $(GNM_EBOOT) $(GNM_SFO) $(GNM_ICON) $(GNM_SUPPORT) $(GNM_ASSETS) | $(GNM_BUILD)
	cd $(GNM_BUILD) && $(abspath $(BIN))/create-gp4 -out pkg.gp4 --content-id=$(GNM_CONTENT_ID) \
		--files "eboot.bin sce_module/libc.prx sce_module/libSceFios2.prx sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png assets/misc/tri.vert.sb assets/misc/tri.frag.sb assets/misc/clear.frag.sb"

$(GNM_PKG): $(GNM_GP4) | $(GNM_BUILD)
	cd $(GNM_BUILD) && $(abspath $(BIN))/PkgTool.Core pkg_build pkg.gp4 .

verify: $(PKG) $(DIAG_PKG) $(GPU_PKG) $(GNM_PKG)
	$(BIN)/readoelf $(ELF)
	$(PYTHON) tools/check_pkg.py $(PKG) $(CONTENT_ID)
	$(BIN)/readoelf $(DIAG_ELF)
	$(PYTHON) tools/check_pkg.py $(DIAG_PKG) $(DIAG_CONTENT_ID)
	$(BIN)/readoelf $(GPU_ELF)
	$(PYTHON) tools/check_pkg.py $(GPU_PKG) $(GPU_CONTENT_ID) gde
	$(BIN)/readoelf $(GNM_ELF)
	$(PYTHON) tools/check_pkg.py $(GNM_PKG) $(GNM_CONTENT_ID)
	@cmp -s $(ICON) $(DIAG_ICON) || { echo "Stage B icon0.png is not the official icon"; exit 1; }
	@cmp -s $(ICON) $(GPU_ICON) || { echo "Stage C icon0.png is not the official icon"; exit 1; }
	@cmp -s $(ICON) $(GNM_ICON) || { echo "Stage D icon0.png is not the official icon"; exit 1; }
	@echo "Icon: all three PKGs use sce_sys/icon0.png derived from $(OFFICIAL_ICON)"

clean:
	rm -rf $(BUILD)
