#!/bin/sh
# Guest instructions each 64-frame process call takes at 44.1 kHz on the SP-16 build (ARMv7-A, Cortex-A9, softfp),
# counted under qemu-arm with tools/qemu-callback-count.c, for each bench mode. A callback is 1,451 us; on the
# SP-16's 996 MHz Cortex-A9 that is about 1.445 million cycles. Guest instructions are not cycles (the A9 is
# out-of-order but its soft-float libm, cache misses and NEON stalls are not modelled): the share printed is at one
# instruction a cycle, a floor on the real cost.
# Run in the SP-16 toolchain image (sp16-toolchain:gcc11-egl) with the QEMU 7.x plug-in header in
# QEMU_PLUGIN_INCLUDE:
#   tools/bench-sp16.sh [SECONDS [MODE ...]]
set -eu
cd "$(dirname "$0")/.."
SECONDS_RUN=${1:-2}
[ "$#" -gt 0 ] && shift
MODES=${*:-hot-organ-mono hot-organ-chord hot-reed-mono hot-reed-chord hot-metal-mono hot-metal-chord hot-noise-mono hot-noise-chord hot-strings-mono hot-strings-chord hot-drone-mono hot-drone-chord hot-chiptune-mono hot-chiptune-chord hot-grain-mono hot-grain-chord hot-sequence typical stopped}
make -s build/sp16/bench >/dev/null
mkdir -p build/sp16
cc -O2 -Wall -Wextra -Werror -fPIC -shared -I"${QEMU_PLUGIN_INCLUDE:-build}" tools/qemu-callback-count.c -o build/sp16/count.so
markers=$(arm-linux-gnueabi-nm build/sp16/bench | awk '$3=="bench_begin" {b=$1} $3=="bench_end" {e=$1} END {if (!b || !e) exit 1; print "begin=" b ",end=" e}')
for mode in $MODES; do
    # The first callback, where the patch's values arrive at once, is reported apart (skip=1 for the rest).
    first=$(qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot -plugin "build/sp16/count.so,$markers" build/sp16/bench "$mode" 0.001452 44100 64 2>&1 >/dev/null | grep 'Guest instructions' | awk '{ gsub(",", "", $7); print $7 }')
    line=$(qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot -plugin "build/sp16/count.so,$markers,skip=1" build/sp16/bench "$mode" "$SECONDS_RUN" 44100 64 2>&1 >/dev/null | grep 'Guest instructions')
    echo "$line" | awk -v m="$mode" -v f="$first" '{ gsub(",", "", $7); printf "%-16s average %7.0f, max %7.0f guest instructions a callback (%4.1f %% / %4.1f %% of 1.445 M cycles at 1 IPC); first callback %7.0f\n", m, $7, $9, $7 / 1445000 * 100, $9 / 1445000 * 100, f }'
done
# The SP-16 page: a frame of its render at DriftOS's fastest (every 33 ms, 32.9 M cycles at 996 MHz), each mode
# (tests/pagebench16.cpp; PAGE= to skip).
if [ -n "${PAGE:-1}" ]; then
    make -s build/sp16/pagebench16 >/dev/null
    markers=$(arm-linux-gnueabi-nm build/sp16/pagebench16 | awk '$3=="bench_begin" {b=$1} $3=="bench_end" {e=$1} END {if (!b || !e) exit 1; print "begin=" b ",end=" e}')
    for page in perform-kinetic perform-drag perform-finger perform-rest steps keys sound whole; do
        line=$(qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot -plugin "build/sp16/count.so,$markers" build/sp16/pagebench16 "$page" 120 2>&1 >/dev/null | grep 'Guest instructions')
        echo "$line" | awk -v m="page-$page" '{ gsub(",", "", $7); gsub(",", "", $9); printf "%-20s average %9.0f, max %9.0f guest instructions a frame (%4.1f %% / %4.1f %% of a 33 ms frame at 1 IPC)\n", m, $7, $9, $7 / 32868000 * 100, $9 / 32868000 * 100 }'
    done
fi
# D5: a frame of the strand renderer at the SP-16 page's 780 x 285, each tier (tests/strands.cpp).
[ -n "${STRANDS:-1}" ] || exit 0
make -s build/sp16/strands >/dev/null
markers=$(arm-linux-gnueabi-nm build/sp16/strands | awk '$3=="bench_begin" {b=$1} $3=="bench_end" {e=$1} END {if (!b || !e) exit 1; print "begin=" b ",end=" e}')
for tier in clear plain glow kinetic; do
    line=$(qemu-arm -cpu cortex-a9 -L /opt/sp16/sysroot -plugin "build/sp16/count.so,$markers" build/sp16/strands "$tier" 780 285 120 argb 2>&1 >/dev/null | grep 'Guest instructions')
    echo "$line" | awk -v m="strands-$tier" '{ gsub(",", "", $7); printf "%-16s average %9.0f, max %9.0f guest instructions a frame at 780 x 285\n", m, $7, $9 }'
done
