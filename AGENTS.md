# Notes for coding agents

**hdslave Echelon** is an eight-oscillator paraphonic synthesizer after a hardware instrument's signal flow (named in the README only, never elsewhere): a CLAP plug-in for the Akai MPC Sample, made to run in hdslaveOS, the hdslave fork of Kerem Kiliç's Melodee. CLAP id `com.hdslave.echelon`, binary `build/Echelon.clap`.

## Read the workspace guide first

On the author's machine, this repository sits in one folder beside the other hdslave projects. That folder's `../AGENTS.md` and `../Workflow/` hold the shared workflow:
- building in the Linux VM;
- what hdslaveOS does to plug-ins;
- screen pages;
- reviews;
- publishing, the hub repository and staging for the SD card.

Read `../AGENTS.md`, then `../Workflow/plugins.md` and `../Workflow/host-facts.md`, before you change anything. The rules below hold either way.

## Build and test

- `./build.sh` builds the plug-in in a Linux arm64 container (image `melodee-builder`, Colima VM `melodee`). It runs `make all test`: the engine tests in `tests/unit.cpp`, the host tests in `tests/host.cpp` and the sound's fingerprint. Pass make targets to run others (`render` writes the previews to `build/previews/`).
- `tools/bench.sh [SECONDS [MODE…]]` counts the instructions of a 128-frame block with callgrind, and a frame of the strand renderer (`tests/strands.cpp`, decision D5). A block's budget is about 4.8 M cycles on one of the MPC's Cortex-A55 cores; Echelon's busiest takes about 157k (README, "Cost").
- `tools/bench-sp16.sh` (in `sp16-toolchain:gcc11-egl`, with `QEMU_PLUGIN_INCLUDE` pointing at a QEMU 7.x `qemu-plugin.h`, for example Reverie's SP-16 worktree's `build/`) counts guest instructions a 64-frame callback under qemu-arm. `make sp16 sp16-test` builds and tests the ARMv7-A object there.
- `./build.sh sanitize` runs the tests and the fingerprint's scenarios under AddressSanitizer and UBSan.
- Check the build's own exit code: `./build.sh | grep …` hides a failure.

## Rules

- **Fixed for saved projects.** Parameter ids, preset keys and choice orders never change once released, because saved projects and presets refer to them.
  - Add new ones at the end.
  - Ranges stay as they are too: the host stores bindings normalized to the range.
- **The sound is held to the bit** by `tests/fingerprint.txt`.
  - A refactor or speed-up must leave every hash unchanged. With `-ffp-contract=fast`, even reshaping a loop can change the last bit, so check after every edit.
  - Only a change meant to change the sound runs `make fingerprint-update`, and its commit says which hashes moved and why.
- **Real-time and determinism.** The output is the same at every block size. No allocation, locks or file I/O on the audio thread.
- **Notes** must survive how hdslaveOS sends them:
  - every MIDI event of a block arrives at frame 0;
  - a re-pressed key arrives as on, on, off;
  - CC 120 and 123 arrive at 0 on every channel when the host silences.
- **Commits** are made as `hdslave <111106843+hdslave@users.noreply.github.com>`, with Conventional Commits. Never push, publish or stage for the card without the owner's word.
- **Other agents' work.** Others may be working here. Check `git status` and `git worktree list`, and never edit, commit or reset files you did not change.
- **Names and art.** No trademarked names in the plug-in's names, presets, UI text or art. Art is original; fonts are OFL, with their licences in `licenses/`.
- **Read the README** before you change the sound. It lists the sources, the inferred values and the deliberate deviations. Keep it current: version, costs, and "not yet run on the MPC" until it has been.

## This plug-in

- **Phase 1 only** (../Plans/echelon-synth-plan.md): the engine (`src/engine.h`), the CLAP glue (`src/echelon.cpp`), parameters (`src/params.h`: 63 exposed of the contract's 72 ids; 39–47 are kept for Phase 2's sequencer controls) and presets (`src/presets.h`). No page, no sequencer, no desktop build. Decisions D1, D2 and D4 are the owner's (2026-12-08) and built; D3, D5 and D6 are open: do not settle them.
- **Determinism is by construction.** Control runs in 16-frame ticks counted from activation; ramps are evaluated as start + step × (frame in tick + 1); Chord steals finish at a tick; the quiet count is per tick. Keep anything new on that grid, or the block-size tests and the fingerprint's block twins fail.
- **The Spring Return's bound** (`recomputeCoefficients`, `returnGainTarget`) keeps the loop's worst-case gain under 0.8. Do not loosen it without a new proof: the held-loop check in `tests/host.cpp` cannot see a gain raised up to tenfold.
- **No libm per sample or per tick**: the SP-16's libm is soft-float. Coefficients are worked out when a knob moves (`recomputeCoefficients`, the LFO rate's cache); per-tick maths uses `dsp::exp2` and friends.
- **The model trims are 1 on purpose** (README, "Levels"): the owner decides how level should follow Character.
- **Hardware names** (the instrument it follows, its maker) appear in the README only; `tests/host.cpp` refuses them in the descriptor, parameter names, modules and value texts.
