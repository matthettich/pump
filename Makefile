#!/usr/bin/make -f
# …pump: build every plugin (mastering + effects; VST3 + CLAP, plus AU on macOS) and run the DSP tests.
#   make            build all plugins into bin/
#   make eq         build one plugin
#   make tests      build and run the offline DSP tests
#   make jack       standalone apps (local testing)
#   make wasm       pump.wasm + pump-meta.js for Thunder Plus (WASI_SDK=...; wasm/build.sh)
#   make room-page  bin/pump-room.html, the room measurement app (WASI_SDK=...; room/build.sh)
#                   (make room builds the pump ROOM plugin, like any other plugin)

PLUGINS := $(patsubst plugins/%/Makefile,%,$(wildcard plugins/*/Makefile))

all: $(PLUGINS)

# fixes to DPF that pump carries as patches (patches/dpf/README.md); applied once, before any plugin builds
dpf-patches:
	@sh tools/apply-dpf-patches.sh

# fixes to the NAM core (AMP), the same way: patches/nam/
nam-patches:
	@sh tools/apply-nam-patches.sh

# DPF's graphics library is shared by every plugin: build it once, first, so parallel plugin builds (make -j)
# don't race to write it.
dgl: dpf-patches nam-patches
	$(MAKE) -C dpf/dgl opengl

$(PLUGINS): dgl
	$(MAKE) -C plugins/$@

jack: dgl
	for p in $(PLUGINS); do $(MAKE) -C plugins/$$p jack || exit 1; done

# --- offline DSP tests (no UI, no plugin framework) ---
CXX ?= c++
CC ?= cc
TEST_FLAGS = -O2 -std=c++17 -Icommon -Wall -Wno-unused-parameter
TESTS := $(patsubst tests/%.cpp,build/tests/%,$(wildcard tests/test_*.cpp))

build/tests/pffft.o: common/pump_pffft.c
	@mkdir -p build/tests
	$(CC) -O2 -c $< -o $@

# a test also depends on its plugin's headers (tests/test_tone.cpp -> plugins/tone/*.hpp)
.SECONDEXPANSION:
build/tests/%: tests/%.cpp build/tests/pffft.o $(wildcard common/*.hpp common/dsp/*.hpp tests/*.hpp) $$(wildcard plugins/$$(word 2,$$(subst _, ,$$*))/*.hpp)
	@mkdir -p build/tests
	$(CXX) $(TEST_FLAGS) -Iplugins/$(word 2,$(subst _, ,$*)) $< build/tests/pffft.o -lpthread -o $@

# CHIP's test links the ymfm chips (BSD, built into the plugin) and loads the three Nuked libraries (LGPL) the way the plugin does: as
# shared libraries, built here to build/tests/nuked (test_chip points PUMP_CHIP_NUKED_DIR there).
CHIP_YM := $(wildcard plugins/chip/Ymfm_*.cpp) plugins/chip/ChipYmfm.cpp
CHIP_NK_EXT := $(if $(filter Darwin,$(shell uname -s)),.dylib,.so)
CHIP_NK_FLAGS := $(if $(filter Darwin,$(shell uname -s)),-dynamiclib,-shared)
build/tests/chip_%.o: plugins/chip/%.cpp $(wildcard plugins/chip/*.hpp third_party/ymfm/src/*)
	@mkdir -p build/tests
	$(CXX) -O2 -std=c++17 -Icommon -Iplugins/chip -Ithird_party/ymfm/src -w -c $< -o $@
CHIP_NK := opl3:nuked-opl3/opl3.c opn2:nuked-opn2/ym3438.c opm:nuked-opm/opm.c
build/tests/nuked/libpump_nuked_%$(CHIP_NK_EXT): plugins/chip/nuked/pump_nuked_%.c plugins/chip/nuked/pump_nuked.h
	@mkdir -p build/tests/nuked
	$(CC) -O2 -fPIC -fvisibility=hidden -w -Iplugins/chip/nuked -Ithird_party/$(dir $(word 2,$(subst :, ,$(filter $*:%,$(CHIP_NK))))) $(CHIP_NK_FLAGS) -o $@ $< third_party/$(word 2,$(subst :, ,$(filter $*:%,$(CHIP_NK))))
# an old (interface 1) OPN2 stand-in the loader must refuse (test_chip)
build/tests/nuked_old/libpump_nuked_opn2$(CHIP_NK_EXT): tests/nuked_opn2_abi1.c plugins/chip/nuked/pump_nuked.h
	@mkdir -p build/tests/nuked_old
	$(CC) -O2 -fPIC -w -Iplugins/chip/nuked $(CHIP_NK_FLAGS) -o $@ $<
CHIP_NK_LIBS := build/tests/nuked_old/libpump_nuked_opn2$(CHIP_NK_EXT) $(foreach c,opl3 opn2 opm,build/tests/nuked/libpump_nuked_$(c)$(CHIP_NK_EXT))
# each test library also depends on its core's .c and .h (the pattern rule above names only the wrapper)
build/tests/nuked/libpump_nuked_opl3$(CHIP_NK_EXT): third_party/nuked-opl3/opl3.c third_party/nuked-opl3/opl3.h
build/tests/nuked/libpump_nuked_opn2$(CHIP_NK_EXT): third_party/nuked-opn2/ym3438.c third_party/nuked-opn2/ym3438.h
build/tests/nuked/libpump_nuked_opm$(CHIP_NK_EXT): third_party/nuked-opm/opm.c third_party/nuked-opm/opm.h
build/tests/test_chip: tests/test_chip.cpp build/tests/pffft.o $(patsubst plugins/chip/%.cpp,build/tests/chip_%.o,$(CHIP_YM)) $(CHIP_NK_LIBS) $(wildcard common/*.hpp common/dsp/*.hpp plugins/chip/*.hpp)
	@mkdir -p build/tests
	$(CXX) $(TEST_FLAGS) -Iplugins/chip -Ithird_party/ymfm/src $< build/tests/pffft.o $(patsubst plugins/chip/%.cpp,build/tests/chip_%.o,$(CHIP_YM)) -lpthread -ldl -o $@

# the preset check reads every plugin's tables
build/tests/test_presets: $(wildcard plugins/*/*.hpp)

# The kernel-building engines again, built as for WebAssembly (PUMP_SYNC_KERNELS: no worker thread, see
# common/dsp/Util.hpp), and the wasm wrapper itself (wasm/pump_wasm.cpp, natively: the effects through its C interface).
SYNC_TESTS := $(patsubst %,build/tests/sync_test_%,eq band wide heat)
build/tests/sync_test_%: tests/test_%.cpp build/tests/pffft.o $(wildcard common/*.hpp common/dsp/*.hpp tests/*.hpp) $$(wildcard plugins/$$*/*.hpp)
	@mkdir -p build/tests
	$(CXX) $(TEST_FLAGS) -DPUMP_SYNC_KERNELS=1 -Iplugins/$* $< build/tests/pffft.o -lpthread -o $@
# the creative effects in pump.wasm are one translation unit each (wasm/fx/<name>.cpp, each plugin's own
# Plugin<Name>.hpp on the DPF stand-in in wasm/shim), as wasm/build.sh compiles them
WASM_FX := $(patsubst wasm/fx/%.cpp,%,$(wildcard wasm/fx/*.cpp))
WASM_FX_OBJS := $(patsubst %,build/tests/wasmfx_%.o,$(WASM_FX))
build/tests/wasmfx_%.o: wasm/fx/%.cpp wasm/fx/Runner.hpp wasm/shim/DistrhoPlugin.hpp $(wildcard common/*.hpp common/dsp/*.hpp) $$(wildcard plugins/$$*/*.hpp)
	@mkdir -p build/tests
	$(CXX) -O2 -std=c++17 -DPUMP_SYNC_KERNELS=1 -Wno-unused-parameter -Iwasm/shim -Iplugins/$* -Icommon -c $< -o $@
build/tests/wasm_wrapper: tests/wasm_wrapper.cpp wasm/pump_wasm.cpp build/tests/pffft.o $(WASM_FX_OBJS) $(wildcard common/*.hpp common/dsp/*.hpp plugins/*/*.hpp)
	@mkdir -p build/tests
	$(CXX) $(TEST_FLAGS) -DPUMP_SYNC_KERNELS=1 $< $(WASM_FX_OBJS) build/tests/pffft.o -lpthread -o $@

# The web build against the plugins (tests/parity.cpp): each of the nine effects in wasm/pump_wasm.cpp, run beside the
# real plugin through DPF's exporter on the test mix, every factory preset, the same output and latency.
PARITY := eq:EQ:kEQ comp:Comp:kComp limit:Limit:kLimit calm:Calm:kCalm tone:Tone:kTone band:Band:kBand wide:Wide:kWide heat:Heat:kHeat meter:Meter:kMeter
PARITY_TESTS := $(foreach p,$(PARITY),build/tests/parity_$(word 1,$(subst :, ,$(p))))
PARITY_FLAGS = -O2 -std=c++17 -DDGL_USE_FILE_BROWSER -DPUMP_SYNC_KERNELS=1 -DPFFFT_STATIC_DEFINE -fno-finite-math-only -Wno-unused-parameter -Idpf/distrho -Idpf/distrho/src -Icommon -Itests
define PARITY_RULE
build/tests/parity_$(1): tests/parity.cpp wasm/pump_wasm.cpp wasm/Handles.hpp plugins/$(1)/Plugin$(2).cpp build/tests/pffft.o $$(WASM_FX_OBJS) $$(wildcard common/*.hpp common/dsp/*.hpp tests/*.hpp plugins/*/*.hpp) | dpf-patches
	@mkdir -p build/tests
	$$(CXX) $$(PARITY_FLAGS) -Iplugins/$(1) -DPTYPE=$(3) -DPNS=$(1) tests/parity.cpp plugins/$(1)/Plugin$(2).cpp $$(WASM_FX_OBJS) build/tests/pffft.o -lpthread -o $$@
endef
$(foreach p,$(PARITY),$(eval $(call PARITY_RULE,$(word 1,$(subst :, ,$(p))),$(word 2,$(subst :, ,$(p))),$(word 3,$(subst :, ,$(p))))))
# and the instruments in wasm/pump_synth.cpp (tests/parity_synth.cpp: a MIDI phrase, every factory preset)
PARITY_SYNTH := mono:Mono:kMono poly:Poly:kPoly coil:Coil:kCoil orbit:Orbit:kOrbit fold:Fold:kTFold gloss:Gloss:kTGloss tract:Tract:kTTract strike:Strike:kTStrike boing:Boing:kTBoing x0x:X0x:kTX0x life:Life:kTLife freeze:Freeze:kTFreeze wob:Wob:kTWob acid:Acid:kTAcid kit:Kit:kTKit modal:Modal:kTModal phase:Phase:kTPhase prism:Prism:kTPrism vector:Vector:kTVector zip:Zip:kTZip break:Break:kTBreak:brk chip:Chip:kTChip
PARITY_TESTS += $(foreach p,$(PARITY_SYNTH),build/tests/parity_$(word 1,$(subst :, ,$(p))))
# FREEZE makes its built-in sounds on a thread: its test waits for them (PUMP_WAIT_SOURCES, a test hook) so the plugin
# side has them from the first note, as the wasm side does
PARITY_EXTRA_freeze := -DPUMP_TEST_HOOKS=1
PARITY_EXTRA_zip := -DPUMP_TEST_HOOKS=1
PARITY_EXTRA_prism := -DPUMP_TEST_HOOKS=1
PARITY_EXTRA_break := -DPUMP_TEST_HOOKS=1
# every synth parity binary includes wasm/pump_synth.cpp, whose factory builds SynthChip: CHIP in the web build is ymfm only
# (no Nuked libraries), so ALL of them get the ymfm objects and the no-Nuked flag (and the plugin side is built the same way)
PARITY_SYNTH_EXTRA := -DPUMP_CHIP_NO_NUKED=1 -Ithird_party/ymfm/src
PARITY_SYNTH_OBJS := $(patsubst plugins/chip/%.cpp,build/tests/chip_%.o,$(CHIP_YM))
define PARITY_SYNTH_RULE
build/tests/parity_$(1): tests/parity_synth.cpp wasm/pump_synth.cpp wasm/Handles.hpp plugins/$(1)/Plugin$(2).cpp build/tests/pffft.o $$(PARITY_SYNTH_OBJS) $$(wildcard common/*.hpp common/dsp/*.hpp plugins/*/*.hpp) | dpf-patches
	@mkdir -p build/tests
	$$(CXX) $$(PARITY_FLAGS) $$(PARITY_SYNTH_EXTRA) $$(PARITY_EXTRA_$(1)) -Iplugins/$(1) -DPTYPE=$(3) -DPNS=$(if $(4),$(4),$(1)) tests/parity_synth.cpp plugins/$(1)/Plugin$(2).cpp build/tests/pffft.o $$(PARITY_SYNTH_OBJS) -lpthread -ldl -o $$@
endef
$(foreach p,$(PARITY_SYNTH),$(eval $(call PARITY_SYNTH_RULE,$(word 1,$(subst :, ,$(p))),$(word 2,$(subst :, ,$(p))),$(word 3,$(subst :, ,$(p))),$(word 4,$(subst :, ,$(p))))))

# AMP's test links the NAM core (float samples, Eigen from the NAM submodule; EIGEN_PATH= to use another copy)
NAM_DIR := third_party/NeuralAmpModelerCore
EIGEN_PATH ?= $(NAM_DIR)/Dependencies/eigen
NAM_FLAGS = -DNAM_SAMPLE_FLOAT -I$(NAM_DIR) -I$(EIGEN_PATH) -I$(NAM_DIR)/Dependencies/nlohmann
build/tests/nam.o: plugins/amp/nam_unity.cpp $(wildcard $(NAM_DIR)/NAM/* $(NAM_DIR)/NAM/*/*) $(wildcard patches/nam/*.patch) | nam-patches
	@mkdir -p build/tests
	$(CXX) -O2 -std=c++17 $(NAM_FLAGS) -c $< -o $@
# AMP's model pre-check test reads the NAM example models and needs only the JSON header, not NAM's code
build/tests/test_modelguard: tests/test_modelguard.cpp plugins/amp/ModelGuard.hpp
	@mkdir -p build/tests
	$(CXX) $(TEST_FLAGS) -I$(NAM_DIR)/Dependencies/nlohmann -Iplugins/amp $< -o $@
build/tests/test_amp: tests/test_amp.cpp build/tests/pffft.o build/tests/nam.o $(wildcard common/*.hpp common/dsp/*.hpp tests/*.hpp plugins/amp/*.hpp)
	@mkdir -p build/tests
	$(CXX) $(TEST_FLAGS) $(NAM_FLAGS) -Iplugins/amp $< build/tests/pffft.o build/tests/nam.o -lpthread -o $@

# MACHINE's test links the drum machine firmware (C, built the way the plugin builds it: plugins/machine/Makefile)
MFW := plugins/machine/fw
MFW_FLAGS = -O2 -std=gnu11 -funsigned-char -w -I$(MFW)/stub -I$(MFW)/firmware/Core/Inc -I$(MFW) $(if $(shell $(CC) --version 2>/dev/null | grep -i clang),,-D__fp16=_Float16)
build/tests/mfw_%.o: $(MFW)/machine_%.c $(MFW)/machine_fw.c $(MFW)/machine_fw.h
	@mkdir -p build/tests
	$(CC) $(MFW_FLAGS) -c $< -o $@
build/tests/test_machine: tests/test_machine.cpp build/tests/pffft.o build/tests/mfw_unity.o build/tests/mfw_unity2.o $(wildcard common/*.hpp common/dsp/*.hpp tests/*.hpp plugins/machine/*.hpp)
	@mkdir -p build/tests
	$(CXX) $(TEST_FLAGS) -Iplugins/machine $< build/tests/pffft.o build/tests/mfw_unity.o build/tests/mfw_unity2.o -lpthread -o $@

# MACHINE (GPL-3.0) must not leak into any other plugin or into common/ (see LICENSE)
# pump ROOM's measurement app (a page; `make room` is the plugin)
room-page:
	sh room/build.sh

.PHONY: room-page

licence-check:
	@sh tools/check-licence-boundary.sh

tests: licence-check $(TESTS) $(SYNC_TESTS) build/tests/wasm_wrapper $(PARITY_TESTS)
	@for t in $(TESTS) $(SYNC_TESTS) build/tests/wasm_wrapper $(PARITY_TESTS); do echo "== $$t"; PUMP_WAIT_SOURCES=1 ./$$t || exit 1; done

# --- sanitizer runs: the same DSP tests built with ASan+UBSan, or with TSan (the engines hand data to the UI through
# atomic feeds and to a worker thread, which TSan checks). Sanitized builds go to build/asan, build/tsan, and the
# tests that need submodules or the C firmware (amp, machine) are left to the normal run. Every other test runs:
#   make tests-asan      memory errors and undefined behaviour
#   make tests-tsan      data races
# (SAN_TESTS names the quick, self-contained ones; add to it as more are checked.)
SAN_TESTS ?= wav biquad dsp presets table eq band wide heat gate tune sing_bank boing room acid x0x gloss break master stretch bounce warble pan hush zip catch blur vault mist sub vintage
ASAN_FLAGS = -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=undefined
TSAN_FLAGS = -O1 -g -fno-omit-frame-pointer -fsanitize=thread

build/%/pffft.o: common/pump_pffft.c
	@mkdir -p build/$*
	$(CC) -O1 -g -c $< -o $@

define SAN_RULE
build/$(1)/test_%: tests/test_%.cpp build/$(1)/pffft.o $$(wildcard common/*.hpp common/dsp/*.hpp tests/*.hpp) $$$$(wildcard plugins/$$$$*/*.hpp)
	@mkdir -p build/$(1)
	$$(CXX) $$(TEST_FLAGS) $(2) -Iplugins/$$* $$< build/$(1)/pffft.o -lpthread -o $$@
endef
$(eval $(call SAN_RULE,asan,$(ASAN_FLAGS)))
$(eval $(call SAN_RULE,tsan,$(TSAN_FLAGS)))

tests-asan: $(patsubst %,build/asan/test_%,$(SAN_TESTS))
	@mkdir -p build/tests   # (test_wav writes its files there)
	@for t in $(SAN_TESTS); do echo "== asan $$t"; ./build/asan/test_$$t || exit 1; done
tests-tsan: $(patsubst %,build/tsan/test_%,$(SAN_TESTS))
	@mkdir -p build/tests   # (test_wav writes its files there)
	@for t in $(SAN_TESTS); do echo "== tsan $$t"; ./build/tsan/test_$$t || exit 1; done

# pump.wasm + pump-meta.js for Thunder Plus (WASI_SDK = a wasi-sdk 25 folder; see wasm/build.sh)
wasm:
	sh wasm/build.sh

clean:
	rm -rf bin build

.PHONY: all dgl jack tests clean dpf-patches nam-patches wasm $(PLUGINS)
