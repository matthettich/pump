#!/usr/bin/make -f
# pump CHIP: VST3 + CLAP (AU on macOS). The ymfm chips (BSD) are built into the plugin; the three Nuked chips (LGPL-2.1+) are
# SEPARATE shared libraries (nuked/): built here and shipped next to the plugin so a user can replace them:
#   Linux / Windows VST3: next to the plugin binary, Contents/<arch>/      Linux / Windows CLAP: next to the .clap file (bin/)
#   macOS VST3 / CLAP / AU: inside the bundle, Contents/Frameworks/
NAME = pump-chip
FILES_DSP = PluginChip.cpp pffft.c ChipYmfm.cpp Ymfm_opl.cpp Ymfm_opn.cpp Ymfm_opm.cpp Ymfm_opz.cpp Ymfm_adpcm.cpp Ymfm_ssg.cpp Ymfm_pcm.cpp
FILES_UI = UIChip.cpp fonts.cpp
include ../Plugin.mk

BUILD_CXX_FLAGS += -I../../third_party/ymfm/src -Wno-unused-variable -Wno-sign-compare
ifneq ($(WINDOWS),true)
LINK_FLAGS += -ldl
endif

# ---- the Nuked libraries ----
NK_CHIPS = opl3 opn2 opm
NK_SRC_opl3 = ../../third_party/nuked-opl3/opl3.c
NK_SRC_opn2 = ../../third_party/nuked-opn2/ym3438.c
NK_SRC_opm = ../../third_party/nuked-opm/opm.c
NK_DIR = ../../build/$(NAME)-nuked
ifeq ($(WINDOWS),true)
NK_PRE =
NK_EXT = .dll
NK_LINK = -shared -static-libgcc
else ifeq ($(MACOS),true)
NK_PRE = lib
NK_EXT = .dylib
NK_LINK = -dynamiclib -install_name @rpath/$(NK_PRE)pump_nuked_$(1)$(NK_EXT)
else
NK_PRE = lib
NK_EXT = .so
NK_LINK = -shared -fPIC -Wl,-soname,$(NK_PRE)pump_nuked_$(1)$(NK_EXT)
endif
NK_LIBS = $(foreach c,$(NK_CHIPS),$(NK_DIR)/$(NK_PRE)pump_nuked_$(c)$(NK_EXT))
define NK_RULE
$(NK_DIR)/$(NK_PRE)pump_nuked_$(1)$(NK_EXT): nuked/pump_nuked_$(1).c nuked/pump_nuked.h $(NK_SRC_$(1)) $(NK_SRC_$(1):.c=.h) $(dir $(NK_SRC_$(1)))
	@mkdir -p $(NK_DIR)
	@echo "Compiling $$(@F) (Nuked $(1), a separate library)"
	$(SILENT)$(CC) $(CFLAGS) -O2 -fPIC -fvisibility=hidden -w -Inuked -I$(dir $(NK_SRC_$(1))) $(call NK_LINK,$(1)) -o $$@ nuked/pump_nuked_$(1).c $(NK_SRC_$(1)) $(LDFLAGS)
endef
$(foreach c,$(NK_CHIPS),$(eval $(call NK_RULE,$(c))))

ifeq ($(MACOS),true)
NK_VST3_DIR = $(TARGET_DIR)/$(NAME).vst3/Contents/Frameworks
NK_CLAP_DIR = $(TARGET_DIR)/$(NAME).clap/Contents/Frameworks
NK_AU_DIR = $(TARGET_DIR)/$(NAME).component/Contents/Frameworks
else
NK_VST3_DIR = $(dir $(vst3))
NK_CLAP_DIR = $(TARGET_DIR)
endif
# the standalone (jack) finds them beside its executable, or in the app's Contents/Frameworks on macOS
ifeq ($(MACOS),true)
NK_JACK_DIR = $(TARGET_DIR)/$(NAME).app/Contents/Frameworks
else
NK_JACK_DIR = $(TARGET_DIR)
endif

.PHONY: nuked nuked-vst3 nuked-clap nuked-au nuked-jack
nuked: $(NK_LIBS)
nuked-vst3: $(vst3) $(NK_LIBS)
	@mkdir -p "$(NK_VST3_DIR)" && cp $(NK_LIBS) "$(NK_VST3_DIR)/"
nuked-clap: $(clap) $(NK_LIBS)
	@mkdir -p "$(NK_CLAP_DIR)" && cp $(NK_LIBS) "$(NK_CLAP_DIR)/"
nuked-jack: $(jack) $(NK_LIBS)
	@mkdir -p "$(NK_JACK_DIR)" && cp $(NK_LIBS) "$(NK_JACK_DIR)/"
jack: nuked-jack
vst3: nuked-vst3
clap: nuked-clap
ifeq ($(MACOS),true)
nuked-au: $(au) $(NK_LIBS)
	@mkdir -p "$(NK_AU_DIR)" && cp $(NK_LIBS) "$(NK_AU_DIR)/"
au: nuked-au
endif
