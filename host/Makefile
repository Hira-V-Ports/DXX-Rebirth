# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# host/Makefile -- the host reference (Hira-V; not part of DXX-Rebirth): the
# same game sources, the same PhysFS and the same SDL subset as DXX-Rebirth.app,
# built for this computer with host/dxhost.cpp in place of the frontend.
#
#   make -C DXX-Rebirth/host            dxhost       the port as DXX-Rebirth.app has it
#   make -C DXX-Rebirth/host ref        dxhost-ref   ...without HIRAV_FAST: upstream's code paths
#
# dxhost DATA_DIR FRAMES [OUT] runs the game headless on a fixed clock (see
# dxhost.cpp). Every speed change in the port is held to dxhost-ref by the
# pictures and the sound the two make.
CXX ?= g++-16
CC  ?= gcc-16
ifeq ($(origin CXX),default)
CXX := g++-16
endif
ifeq ($(origin CC),default)
CC := gcc-16
endif

D1X     := ../d1x
# opl3.lib (lib/opl3/opl3.hpp): the music's instrument, linked in here -- its wrapper and
# libADLMIDI (lib/opl3/adlmidi/: the MIDI player and OPL3 emulators, no embedded banks;
# Descent's own are loaded), only the emulators compared. (Its rt_*.cpp are the C and C++
# library a Hira-V library carries; the host has its own.)
LIB     := ../../../lib
ADL     := $(LIB)/opl3/adlmidi/src
ADL_SRCS  := $(LIB)/opl3/opl3.cpp $(addprefix $(ADL)/,adlmidi.cpp adlmidi_load.cpp adlmidi_midiplay.cpp adlmidi_opl3.cpp adlmidi_private.cpp \
             adlmidi_sequencer.cpp chips/dosbox_opl3.cpp chips/dosbox/dbopl.cpp chips/nuked_opl3.cpp \
             chips/nuked_opl3_fast.cpp chips/nuked_opl2.cpp chips/nuked_cqm.cpp chips/dosbox_opl2.cpp chips/opal_opl3.cpp)
ADL_CSRCS := $(addprefix $(ADL)/,chips/nuked/nukedopl3.c chips/nuked/nukedopl2.c chips/nuked_fast/nukedopl3_fast.c \
             chips/nuked_cqm/cqm.c chips/opal/opal.c wopl/wopl_file.c) $(wildcard $(ADL)/models/*.c)
ADL_DEFS  := -DDISABLE_EMBEDDED_BANKS -DADLMIDI_DISABLE_JAVA_EMULATOR -DADLMIDI_DISABLE_ESFMU_EMULATOR \
             -DADLMIDI_DISABLE_MAME_OPL2_EMULATOR -DADLMIDI_DISABLE_YMFM_EMULATOR -DBWMIDI_DISABLE_XMI_SUPPORT -DDOSBOX_NO_MUTEX
SRCS    := $(filter-out $(D1X)/similar/main/kconfig.ui-table.cpp,$(shell find $(D1X) -name '*.cpp' | sort)) \
           ../hirav/glue.cpp ../hirav/sdl_core.cpp ../hirav/music.cpp dxhost.cpp
CSRCS   := $(wildcard ../physfs/*.c) sys_host.c
DEFS    := -DHIRAV -DDXX_VERSION_SEQ=0,61,0 -DDXX_BUILD_DESCENT=1 -DNDEBUG -DRELEASE -D__STDC_FORMAT_MACROS -DDXX_USE_SHAREPATH=0
INCS    := -I../hirav -I../hirav/sdl -I$(D1X)/common/include -I$(D1X)/common/main -I$(D1X) \
           -I$(D1X)/d1x-rebirth/main -I../physfs -Igen -I../../.. -I../../../lib -I../../../include
CXXFLAGS := -U__APPLE__ -U__MACH__ -O2 -g -std=gnu++23 -funsigned-char -fno-exceptions -fno-rtti -w $(DEFS) $(ADL_DEFS) $(INCS)
CFLAGS   := -O2 -g -std=gnu11 -DHIRAV -DPHYSFS_SUPPORTS_DEFAULT=0 -DPHYSFS_SUPPORTS_HOG=1 -I../physfs -I../hirav $(ADL_DEFS) -w

# opl3.lib is built with its own switches only: D1X's -DRELEASE would rename
# DBOPL's envelope state.
ADL_CXXFLAGS := -O2 -g -std=gnu++23 -fno-exceptions -fno-rtti -w $(ADL_DEFS) -I$(ADL)/../include -I../../.. -I../../../lib -I../../../include
ADL_CFLAGS   := -O2 -g -std=gnu11 -w $(ADL_DEFS)

all: dxhost
ref: dxhost-ref

# kconfig's up/down/left/right links: generated from its own table, as SCons does
gen/kconfig.udlr.h: $(D1X)/similar/main/kconfig.ui-table.cpp $(D1X)/similar/main/generate-kconfig-udlr.py ../hirav/dxxsconf.h
	@mkdir -p gen
	$(CXX) -E $(CXXFLAGS) -DDXX_KCONFIG_UI_ENUM=DXX_KCONFIG_UI_ENUM -DDXX_KCONFIG_UI_LABEL=DXX_KCONFIG_UI_LABEL -Dkc_item=kc_item $< -o gen/kconfig.ui-table.i
	python3 -I $(D1X)/similar/main/generate-kconfig-udlr.py gen/kconfig.ui-table.i $@

define variant
OBJS_$(1) := $$(patsubst ../%.cpp,obj-$(1)/%.o,$$(SRCS:dxhost.cpp=../host/dxhost.cpp)) $$(patsubst ../%.c,obj-$(1)/%.o,$$(CSRCS:sys_host.c=../host/sys_host.c)) \
             $$(patsubst $(LIB)/%.cpp,obj-$(1)/lib/%.o,$(ADL_SRCS)) $$(patsubst $(LIB)/%.c,obj-$(1)/lib/%.o,$(ADL_CSRCS)) obj-$(1)/lib/opl3/gm_bank.o
obj-$(1)/lib/opl3/gm_bank.o: $(LIB)/opl3/gm_bank.S $(LIB)/opl3/banks/DMXOPL3-GS.wopl
	@mkdir -p $$(dir $$@)
	$$(CC) -DOPL3_GM_BANK='"$$(abspath $(LIB)/opl3/banks/DMXOPL3-GS.wopl)"' -c $$< -o $$@
obj-$(1)/lib/%.o: $(LIB)/%.cpp
	@mkdir -p $$(dir $$@)
	$$(CXX) $$(ADL_CXXFLAGS) $(2) -MMD -MP -c $$< -o $$@
obj-$(1)/lib/%.o: $(LIB)/%.c
	@mkdir -p $$(dir $$@)
	$$(CC) $$(ADL_CFLAGS) $(2) -MMD -MP -c $$< -o $$@
obj-$(1)/%.o: ../%.cpp gen/kconfig.udlr.h
	@mkdir -p $$(dir $$@)
	$$(CXX) $$(CXXFLAGS) $(2) -MMD -MP -c $$< -o $$@
obj-$(1)/%.o: ../%.c
	@mkdir -p $$(dir $$@)
	$$(CC) $$(CFLAGS) $(2) -MMD -MP -c $$< -o $$@
-include $$(OBJS_$(1):.o=.d)
endef
$(eval $(call variant,fast,-DHIRAV_FAST))
$(eval $(call variant,ref,))

# kconfig.cpp is given the generated header first, as SCons does (-include)
obj-fast/d1x/similar/main/kconfig.o obj-ref/d1x/similar/main/kconfig.o: CXXFLAGS += -include gen/kconfig.udlr.h


# inferno.cpp's main is the game's; dxhost.cpp's main calls it
obj-fast/d1x/similar/main/inferno.o obj-ref/d1x/similar/main/inferno.o: CXXFLAGS += -Dmain=d1x_main

dxhost: $(OBJS_fast)
	$(CXX) -o $@ $^
dxhost-ref: $(OBJS_ref)
	$(CXX) -o $@ $^

clean:
	rm -rf obj-fast obj-ref gen dxhost dxhost-ref

.PHONY: all ref clean
