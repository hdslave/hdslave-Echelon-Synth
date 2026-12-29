# Echelon: a CLAP synthesizer for the Akai MPC Sample (64-bit ARM Linux, Cortex-A55), and later the SP-16.
# Build inside a Linux arm64 image with ./build.sh, which runs `make all test`.
#   make            build/Echelon.clap
#   make test       the engine's own tests (tests/unit.cpp), the host tests against the built plug-in
#                   (tests/host.cpp) and the sound's fingerprint (tests/fingerprint.cpp: the output to the bit, against
#                   tests/fingerprint.txt)
#   make bench      build/bench: renders the bench's patches; tools/bench.sh counts its instructions
#   make render     build/render: writes the preview renders to build/previews/
#   make render-ear the checks for the ear (levels the previews' matching hides) to build/ear/
#   make quality    build/quality: measures aliasing, clicks, zipper noise and DC (tests/quality.cpp)
#   make strands    build/strands: the D5 strand renderer; tools/bench.sh counts it too
#   make build/pagebench  the MPC page's paint, a frame at a time; tools/bench.sh counts it too
#   make sanitize   the engine and host tests and the fingerprint's scenarios under AddressSanitizer and UBSan
# The host tests also load build/test/Echelon-loadhook.clap, the plug-in with a test hook in its loads (never shipped;
# kept out of build/ itself, where the shipped builds are).
CXX ?= g++
OUT := build
WARN := -Wall -Wextra -Werror
# The MPC's cores. -ffp-contract=fast lets the compiler fuse multiply-adds; nothing here relies on IEEE errno,
# traps or exceptions.
OPT := -O3 -mcpu=cortex-a55 -ffp-contract=fast -fno-math-errno -fno-trapping-math
CXXFLAGS := -std=c++17 $(OPT) $(WARN) -fno-exceptions -fno-rtti -fvisibility=hidden -fPIC -Ithird_party/clap/include -Ithird_party/sp16plugins -Isrc
# Only clap_entry is exported; libstdc++ and libgcc are linked in so the MPC needs nothing beyond libc and libm. -s
# leaves out the symbol table (the code is the same; the exported clap_entry stays).
LDFLAGS := -shared -s -static-libgcc -static-libstdc++ -Wl,--gc-sections -Wl,-z,now -Wl,-O1 -Wl,--version-script=src/exports.map

SOURCES := src/echelon.cpp
HEADERS := src/dsp.h src/engine.h src/params.h src/presets.h src/steps.h src/screen.h src/melodee_screen.h src/ui/page.h src/ui/font.h src/ui/strands.h \
           src/screen_sp16.h third_party/sp16plugins/sixteen/screen.h third_party/sp16plugins/sixteen/screen-v1.h \
           third_party/sp16plugins/sixteen/transpose.h

.PHONY: all test bench render render-ear quality strands clean fingerprint-update sanitize sp16 sp16-test sp16-bench
all: $(OUT)/Echelon.clap

$(OUT)/Echelon.clap: $(SOURCES) $(HEADERS) src/exports.map Makefile
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) $(SOURCES) $(LDFLAGS) -o $@

# The same plug-in with a hook at each step of a load (HDSLAVE_LOAD_HOOK), for one host test only: never shipped.
$(OUT)/test/Echelon-loadhook.clap: $(SOURCES) $(HEADERS) src/exports.map Makefile
	@mkdir -p $(OUT)/test
	$(CXX) $(CXXFLAGS) -DHDSLAVE_LOAD_HOOK $(SOURCES) $(LDFLAGS) -o $@

HOST_INCLUDES := -Ithird_party/clap/include -Ithird_party/sp16plugins
$(OUT)/host: tests/host.cpp tests/harness.h tests/png.h src/melodee_screen.h third_party/sp16plugins/sixteen/screen.h \
           third_party/sp16plugins/sixteen/transpose.h Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 -O2 $(WARN) $(HOST_INCLUDES) tests/host.cpp -ldl -o $@

# The engine's own tests: built with the plug-in's flags, so they hear what the plug-in plays.
$(OUT)/unit: tests/unit.cpp $(HEADERS) Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 $(OPT) $(WARN) -Isrc tests/unit.cpp -o $@

$(OUT)/fingerprint: tests/fingerprint.cpp tests/fingerprint_scenarios.h tests/harness.h Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 -O2 $(WARN) $(HOST_INCLUDES) tests/fingerprint.cpp -ldl -o $@

test: $(OUT)/Echelon.clap $(OUT)/test/Echelon-loadhook.clap $(OUT)/host $(OUT)/unit $(OUT)/fingerprint $(OUT)/quality
	$(OUT)/unit
	$(OUT)/host $(OUT)/Echelon.clap $(OUT)/test/Echelon-loadhook.clap $(OUT)
	$(OUT)/fingerprint $(OUT)/Echelon.clap tests/fingerprint.txt > /dev/null
	$(OUT)/quality check

# The sound's hashes after a change meant to change the sound (see tests/fingerprint.cpp).
fingerprint-update: $(OUT)/Echelon.clap $(OUT)/fingerprint
	$(OUT)/fingerprint $(OUT)/Echelon.clap > $(OUT)/fingerprint.new
	mv $(OUT)/fingerprint.new tests/fingerprint.txt

$(OUT)/bench: tests/bench.cpp $(SOURCES) $(HEADERS) Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 $(OPT) $(WARN) -g $(HOST_INCLUDES) -Isrc tests/bench.cpp -o $@

bench: $(OUT)/bench

$(OUT)/render: tests/render.cpp tests/wav.h $(SOURCES) $(HEADERS) Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 $(OPT) $(WARN) -Ithird_party/clap/include -Isrc tests/render.cpp -o $@

render: $(OUT)/render
	@mkdir -p $(OUT)/previews
	$(OUT)/render $(OUT)/previews

render-ear: $(OUT)/render
	@mkdir -p $(OUT)/ear
	$(OUT)/render --ear $(OUT)/ear

$(OUT)/quality: tests/quality.cpp $(SOURCES) $(HEADERS) Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 $(OPT) $(WARN) -Ithird_party/clap/include -Isrc tests/quality.cpp -o $@

quality: $(OUT)/quality
	$(OUT)/quality

$(OUT)/strands: tests/strands.cpp Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 $(OPT) $(WARN) -g tests/strands.cpp -o $@

strands: $(OUT)/strands

# The MPC page's cost a frame (tests/pagebench.cpp); tools/bench.sh counts it.
$(OUT)/pagebench: tests/pagebench.cpp $(HEADERS) Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 $(OPT) $(WARN) -g $(HOST_INCLUDES) -Isrc tests/pagebench.cpp -o $@

# The tests under AddressSanitizer and UBSan (build/asan): a read past a buffer, a leak or undefined behaviour stops
# them (abort_on_error, so a report is never taken for a plain exit 1). The fingerprint's hashes hold only for the
# release flags, so their mismatch (exit 1) is expected here; every scenario must still run clean — exit 1 is also
# what a load failure returns, so the scenario lines in its log are counted against tests/fingerprint.txt. The
# engine's tests that compare sound to the bit are skipped there (ECHELON_UNIT_SANITIZE).
SAN := -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g1
SAN_ENV := ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1:abort_on_error=1
sanitize:
	@mkdir -p $(OUT)/asan
	$(CXX) $(subst -O3,-O1,$(CXXFLAGS)) $(SAN) $(SOURCES) -shared -Wl,--version-script=src/exports.map -o $(OUT)/asan/Echelon.clap
	$(CXX) $(subst -O3,-O1,$(CXXFLAGS)) $(SAN) -DHDSLAVE_LOAD_HOOK $(SOURCES) -shared -Wl,--version-script=src/exports.map -o $(OUT)/asan/Echelon-loadhook.clap
	$(CXX) -std=c++17 -O1 $(WARN) $(SAN) $(HOST_INCLUDES) tests/host.cpp -ldl -o $(OUT)/asan/host
	$(CXX) -std=c++17 $(subst -O3,-O1,$(OPT)) $(WARN) $(SAN) -Isrc -DECHELON_UNIT_SANITIZE tests/unit.cpp -o $(OUT)/asan/unit
	$(CXX) -std=c++17 -O1 $(WARN) $(SAN) $(HOST_INCLUDES) tests/fingerprint.cpp -ldl -o $(OUT)/asan/fingerprint
	$(SAN_ENV) $(OUT)/asan/unit
	$(SAN_ENV) $(OUT)/asan/host $(OUT)/asan/Echelon.clap $(OUT)/asan/Echelon-loadhook.clap
	@$(SAN_ENV) $(OUT)/asan/fingerprint $(OUT)/asan/Echelon.clap tests/fingerprint.txt > $(OUT)/asan/fingerprint.log 2>&1; \
	    rc=$$?; if [ $$rc -gt 1 ]; then cat $(OUT)/asan/fingerprint.log; exit $$rc; fi; \
	    ran=$$(grep -Ec '^[a-z0-9-]+ [0-9a-f]{16}$$' $(OUT)/asan/fingerprint.log); want=$$(grep -c '' tests/fingerprint.txt); \
	    if [ "$$ran" -ne "$$want" ]; then echo "sanitize: $$ran of $$want fingerprint scenarios ran (a load failure also exits 1)"; cat $(OUT)/asan/fingerprint.log; exit 1; fi; \
	    echo "sanitize: every fingerprint scenario ran clean"

clean:
	rm -rf $(OUT)

# Device shared object: ARMv7-A Cortex-A9, softfp, glibc 2.13. Built in sp16-toolchain:gcc11-egl
# (arm-linux-gnueabi-g++ is not on the Mac). Output build/Echelon-sp16.clap, with the SP-16 page (screen_sp16.h).
SP16_CXX ?= arm-linux-gnueabi-g++
SP16_OPT := -O3 -march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=softfp -ffp-contract=fast -fno-math-errno -fno-trapping-math
# ECHELON_SP16 leaves out what only an MPC host uses (its page, its pad map).
SP16_CXXFLAGS := -std=c++17 -DECHELON_SP16 $(SP16_OPT) $(WARN) -Wno-psabi -fno-exceptions -fno-rtti -fvisibility=hidden -fPIC -Ithird_party/clap/include -Ithird_party/sp16plugins -Isrc

sp16: $(OUT)/Echelon-sp16.clap

# Place these methods around s16_glideCharacter after GCC has compiled the
# engine. Section attributes here also change GCC 11's code for Drone. The
# next block moves by 8 KiB including alignment, so its cache sets stay
# the same. Recheck sweeps, bursts and Drone together after engine or
# toolchain changes.
SP16_OBJCOPY ?= arm-linux-gnueabi-objcopy
sp16_place = --rename-section .text._ZN7echelon6Engine$(2)=.text.sorted.echelon.$(1)

$(OUT)/sp16/Echelon.o: $(SOURCES) $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(SP16_CXX) $(SP16_CXXFLAGS) -c $(SOURCES) -o $@

$(OUT)/sp16/Echelon-placed.o: $(OUT)/sp16/Echelon.o Makefile
	$(SP16_OBJCOPY) \
	    $(call sp16_place,s15a,17sequencerSwitchedEv) \
	    $(call sp16_place,s15b,3setEjf) \
	    $(call sp16_place,s15c,12gatherUnisonEv) \
	    $(call sp16_place,s15d,9transportEbddj) \
	    $(call sp16_place,s15e,6noteOnEifii) \
	    $(call sp16_place,s15f,11allNotesOffEv) \
	    $(call sp16_place,s17,11applySwitchEb) \
	    $< $@

$(OUT)/Echelon-sp16.clap: $(OUT)/sp16/Echelon-placed.o src/exports.map Makefile
	$(SP16_CXX) $(SP16_OPT) $< $(LDFLAGS) -o $@

$(OUT)/sp16/Echelon-loadhook.clap: $(SOURCES) $(HEADERS) src/exports.map Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) $(SP16_CXXFLAGS) -DHDSLAVE_LOAD_HOOK $(SOURCES) $(LDFLAGS) -o $@

# The host tests on the device object, under qemu-arm as a Cortex-A9 with the toolchain's glibc 2.13 sysroot, also in
# sp16-toolchain:gcc11-egl. The test program links libstdc++ statically: the sysroot's is older than GCC 11's.
$(OUT)/sp16/host: tests/host.cpp tests/harness.h tests/png.h src/melodee_screen.h third_party/sp16plugins/sixteen/screen.h \
           third_party/sp16plugins/sixteen/transpose.h Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) -std=c++17 -DECHELON_SP16 -O2 $(WARN) -Wno-psabi $(HOST_INCLUDES) tests/host.cpp -static-libstdc++ -static-libgcc -ldl -o $@

# The SP-16 build runs the folders and the spring's dispersion several at a time with NEON (src/dsp.h, dsp::neon,
# and the engine's), where the FPSCR rounds as NEON does, and on paths of their own where it does not. The same build
# without NEON (-DECHELON_NO_NEON, never shipped), one held to the other paths (-DECHELON_NEON_FALLBACK, never shipped)
# and the fingerprint's scenarios on the Cortex-A9 check them: every scenario must give the same bits all three ways.
$(OUT)/sp16/Echelon-noneon.clap: $(SOURCES) $(HEADERS) src/exports.map Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) $(SP16_CXXFLAGS) -DECHELON_NO_NEON $(SOURCES) $(LDFLAGS) -o $@

$(OUT)/sp16/Echelon-fallback.clap: $(SOURCES) $(HEADERS) src/exports.map Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) $(SP16_CXXFLAGS) -DECHELON_NEON_FALLBACK $(SOURCES) $(LDFLAGS) -o $@

$(OUT)/sp16/fingerprint: tests/fingerprint.cpp tests/fingerprint_scenarios.h tests/harness.h Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) -std=c++17 -DECHELON_SP16 -O2 $(WARN) -Wno-psabi $(HOST_INCLUDES) tests/fingerprint.cpp -static-libstdc++ -static-libgcc -ldl -o $@

$(OUT)/sp16/quality: tests/quality.cpp $(HEADERS) Makefile
	@mkdir -p $(@D)
	$(SP16_CXX) $(SP16_CXXFLAGS) tests/quality.cpp -static-libstdc++ -static-libgcc -o $@

sp16-test: $(OUT)/sp16/quality $(OUT)/Echelon-sp16.clap $(OUT)/sp16/Echelon-loadhook.clap $(OUT)/sp16/host $(OUT)/sp16/Echelon-noneon.clap \
           $(OUT)/sp16/Echelon-fallback.clap $(OUT)/sp16/fingerprint
	@count=$$(arm-linux-gnueabi-objdump -h $(OUT)/sp16/Echelon-placed.o | grep -Ec '\.text\.sorted\.echelon\.(s15[a-f]|s17) '); \
	    if [ "$$count" -ne 7 ]; then echo "sp16-test: placed $$count of 7 engine methods. Check the section names."; exit 1; fi
	qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot $(OUT)/sp16/quality organ
	sp16-check-glibc $(OUT)/Echelon-sp16.clap
	@if strings -a $(OUT)/Echelon-sp16.clap | grep -E 'melodee|sample\.screen|pad_layout'; then \
	    echo "sp16-test: the SP-16 build carries the MPC edition's page or pad map"; exit 1; fi
	@if arm-linux-gnueabi-nm -D --undefined-only $(OUT)/Echelon-sp16.clap | grep -qE ' (asin|asinf|ceilf)@'; then \
	    echo "sp16-test: the plug-in calls asin or ceilf; the folder's corner list runs each tick, and the SP-16's libm is soft-float"; exit 1; fi
	qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot $(OUT)/sp16/host $(OUT)/Echelon-sp16.clap $(OUT)/sp16/Echelon-loadhook.clap
	qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot $(OUT)/sp16/fingerprint $(OUT)/Echelon-sp16.clap > $(OUT)/sp16/fingerprint-neon.txt
	qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot $(OUT)/sp16/fingerprint $(OUT)/sp16/Echelon-noneon.clap > $(OUT)/sp16/fingerprint-scalar.txt
	qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot $(OUT)/sp16/fingerprint $(OUT)/sp16/Echelon-fallback.clap > $(OUT)/sp16/fingerprint-fallback.txt
	@ran=$$(grep -Ec '^[a-z0-9-]+ [0-9a-f]{16}$$' $(OUT)/sp16/fingerprint-neon.txt); want=$$(grep -c '' tests/fingerprint.txt); \
	    want=$$((want + 2)); \
	    if [ "$$ran" -ne "$$want" ]; then echo "sp16-test: $$ran of $$want fingerprint scenarios ran"; exit 1; fi; \
	    if ! cmp -s $(OUT)/sp16/fingerprint-neon.txt $(OUT)/sp16/fingerprint-scalar.txt; then \
	        echo "sp16-test: the NEON path does not give the scalar path's bits:"; \
	        diff $(OUT)/sp16/fingerprint-scalar.txt $(OUT)/sp16/fingerprint-neon.txt; exit 1; fi; \
	    if ! cmp -s $(OUT)/sp16/fingerprint-fallback.txt $(OUT)/sp16/fingerprint-scalar.txt; then \
	        echo "sp16-test: the NEON build's other-FPSCR paths do not give the scalar path's bits:"; \
	        diff $(OUT)/sp16/fingerprint-scalar.txt $(OUT)/sp16/fingerprint-fallback.txt; exit 1; fi; \
	    echo "sp16-test: the NEON paths and the other-FPSCR paths give the scalar path's bits in all $$ran fingerprint scenarios"

# The bench and the strand renderer built for the SP-16, for guest instruction counts under qemu-arm
# (tools/bench-sp16.sh).
$(OUT)/sp16/bench: tests/bench.cpp $(SOURCES) $(HEADERS) Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) -std=c++17 -DECHELON_SP16 $(SP16_OPT) $(WARN) -Wno-psabi -fno-exceptions -fno-rtti -no-pie $(HOST_INCLUDES) -Isrc tests/bench.cpp -static-libstdc++ -static-libgcc -o $@

$(OUT)/sp16/strands: tests/strands.cpp Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) -std=c++17 $(SP16_OPT) $(WARN) -Wno-psabi -no-pie tests/strands.cpp -static-libstdc++ -static-libgcc -o $@

# The SP-16 page's render a frame at a time (tests/pagebench16.cpp), for tools/bench-sp16.sh.
$(OUT)/sp16/pagebench16: tests/pagebench16.cpp $(HEADERS) Makefile
	@mkdir -p $(OUT)/sp16
	$(SP16_CXX) -std=c++17 -DECHELON_SP16 $(SP16_OPT) $(WARN) -Wno-psabi -fno-exceptions -fno-rtti -no-pie $(HOST_INCLUDES) -Isrc tests/pagebench16.cpp -static-libstdc++ -static-libgcc -o $@

sp16-bench: $(OUT)/sp16/bench $(OUT)/sp16/strands $(OUT)/sp16/pagebench16
