#!/bin/sh
# Instructions a 128-frame block takes, counted by callgrind in Melodee's profiler image (its build image plus
# valgrind), for each bench mode. A block at 48 kHz is 2,667 us; on the MPC's 1.8 GHz Cortex-A55 that is about
# 4.8 million cycles, so the share printed assumes about one instruction a cycle (the A55 is in-order).
# Then the MPC page's paint, a frame at a time (PAGE= to skip), and the D5 strand stand-in (STRANDS= to skip).
#   tools/bench.sh [SECONDS [MODE ...]]
set -eu
job_hook="${SP16_JOB_HOOK:-${HOME:-}/Library/Application Support/hdslave-development/test-job.sh}"
if [ -r "$job_hook" ]; then
    . "$job_hook"
    sp16_test_job "$(cd "$(dirname "$0")/.." && pwd -P)" --colima exclusive --docker-context "${DOCKER_CONTEXT:-colima-melodee}" -- "$(cd "$(dirname "$0")" && pwd -P)/${0##*/}" "$@"
fi
cd "$(dirname "$0")/.."
CONTEXT=${DOCKER_CONTEXT:-colima-melodee}
SECONDS_RUN=${1:-2}
[ "$#" -gt 0 ] && shift
MODES=${*:-hot-organ-mono hot-organ-chord hot-reed-mono hot-reed-chord hot-metal-mono hot-metal-chord hot-noise-mono hot-noise-chord hot-strings-mono hot-strings-chord hot-drone-mono hot-drone-chord hot-chiptune-mono hot-chiptune-chord hot-grain-mono hot-grain-chord hot-sequence typical stopped}
docker --context "$CONTEXT" run --rm --platform linux/arm64 -v "$PWD:/work" -w /work melodee-profiler sh -c "
    make -s build/bench >/dev/null
    for mode in $MODES; do
        refs=\$(valgrind --tool=callgrind --callgrind-out-file=build/callgrind.\$mode build/bench \$mode $SECONDS_RUN 2>&1 | grep -o 'refs: *[0-9,]*' | tr -d 'refs: ,')
        base=\$(valgrind --tool=callgrind --callgrind-out-file=/dev/null build/bench \$mode 0 2>&1 | grep -o 'refs: *[0-9,]*' | tr -d 'refs: ,')
        blocks=\$(awk -v s=$SECONDS_RUN 'BEGIN { printf \"%d\", s * 48000 / 128 }')
        awk -v r=\$refs -v b=\$base -v n=\$blocks -v m=\$mode 'BEGIN { per = (r - b) / n; printf \"%-16s %9.0f instructions a block, %5.2f %% of a block on one A55 core at 1 IPC\\n\", m, per, per / 4800000 * 100 }'
    done
    if [ -n \"${PAGE:-1}\" ]; then
        make -s build/pagebench >/dev/null
        for page in play-kinetic play-pots play-rest steps keys list whole; do
            refs=\$(valgrind --tool=callgrind --callgrind-out-file=/dev/null build/pagebench \$page 100 2>&1 | grep -o 'refs: *[0-9,]*' | tr -d 'refs: ,')
            base=\$(valgrind --tool=callgrind --callgrind-out-file=/dev/null build/pagebench \$page 0 2>&1 | grep -o 'refs: *[0-9,]*' | tr -d 'refs: ,')
            awk -v r=\$refs -v b=\$base -v m=page-\$page 'BEGIN { per = (r - b) / 100; printf \"%-16s %9.0f instructions a frame, %4.2f ms on one A55 core at 1 IPC and 1.8 GHz\\n\", m, per, per / 1800000 }'
        done
    fi
    [ -n \"${STRANDS:-1}\" ] || exit 0
    make -s build/strands >/dev/null
    for tier in clear plain glow kinetic; do
        refs=\$(valgrind --tool=callgrind --callgrind-out-file=/dev/null build/strands \$tier 320 218 120 2>&1 | grep -o 'refs: *[0-9,]*' | tr -d 'refs: ,')
        base=\$(valgrind --tool=callgrind --callgrind-out-file=/dev/null build/strands \$tier 320 218 0 2>&1 | grep -o 'refs: *[0-9,]*' | tr -d 'refs: ,')
        awk -v r=\$refs -v b=\$base -v m=strands-\$tier 'BEGIN { printf \"%-16s %9.0f instructions a frame at 320 x 218\\n\", m, (r - b) / 120 }'
    done"
