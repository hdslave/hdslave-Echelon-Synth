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

- `./build.sh` builds the plug-in in a Linux arm64 container (image `melodee-builder`, Colima VM `melodee`). It runs `make all test`: the engine tests in `tests/unit.cpp`, the host tests in `tests/host.cpp`, the sound's fingerprint and `quality check` (`tests/quality.cpp`: clicks, zipper, DC and aliasing against 19 limits; `make quality` prints the tables). Pass make targets to run others (`render` writes the previews to `build/previews/`).
- `tools/bench.sh [SECONDS [MODE…]]` counts the instructions of a 128-frame block with callgrind, a frame of each MPC page (`tests/pagebench.cpp`) and of the strand renderer (`tests/strands.cpp`). A block's budget is about 4.8 M cycles on one of the MPC's Cortex-A55 cores; Echelon's busiest (hot Noise in Mono) is in the README's "Cost". The modes are `hot-<model>-<mono|chord>` for all eight models, `hot-sequence`, `typical` and `stopped`. Each hot mode also runs as `…-feedback`, with both resonances and Spring Return at 100 %.
- `tools/bench-sp16.sh` (a frame of each SP-16 page too, `tests/pagebench16.cpp`; `PAGE=` skips them; in `sp16-toolchain:gcc11-egl`, with `QEMU_PLUGIN_INCLUDE` pointing at a QEMU 7.x `qemu-plugin.h`, for example Reverie's SP-16 worktree's `build/`) counts guest instructions a 64-frame callback under qemu-arm. `make sp16 sp16-test` builds and tests the ARMv7-A object there.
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

- **Phases 1 to 3** (0.4.0, 0.4.1; ../Plans/echelon-synth-plan.md, ../Plans/echelon-lineage-check.md): the engine (`src/engine.h`, all eight models and the sequencer), the CLAP glue (`src/echelon.cpp`), all 72 parameters (`src/params.h`; the sequencer's 39–47), presets (`src/presets.h`, twelve), the pages' step clipboard (`src/steps.h`, Copy/Paste/Undo, engine-free), and the two pages: the MPC's (`src/screen.h`, melodee.screen/1) and the SP-16's (`src/screen_sp16.h`, org.sixteen.screen/2 and /1). They share `src/ui/` (the raster, Departure Mono, the strands). No desktop build yet. Decisions D1–D6 are the owner's and built (D3, D5, D6 on 2026-12-09: one tag and pips, kinetic only while playing or 4 s after input, follow the folder), and so are L1–L4. hdslaveOS keeps Shift+Push for Back, so every Shift+Push job on the MPC page has another way in (0.4.1): ERASE, PLAY's PING chip, STEPS' MENU stop past step 8. Keep it so when a page gains a Shift+Push job.
- **The pages change no sound.** A page only sets parameters and presses the engine's buttons, through the glue; the fingerprint must not move for a page change. At rest (not playing, nothing touched for 4 s) both pages must draw nothing: `tests/host.cpp` checks it, and `tools/bench.sh` / `tools/bench-sp16.sh` report the rest frame.
- **The SP-16's encoders** are CLAP remote-controls pages, offered only when the host offers `org.sixteen.screen-host/2`: hdslaveOS builds its Edit list from remote pages when a plug-in has them, and the MPC's list keeps the parameter modules that way. Page ids are fixed (`ScreenSp16::pageIds`): 0 PERFORM, 1 the step in edit, 2 the key plate, 3–10 the banks.
- **Gestures.** Every value the SP-16 page sets reaches the host as BEGIN / VALUE / END through the queue in `Plugin` (written on the main thread, read by process or flush); an XY drag keeps Spread's and Character's gestures open until finger-up, and two queue slots stay free for their ENDs. `mark_dirty` is called once an edit is complete, never mid-drag.
- **Reed Chord stays to the bit.** The owner likes the eight-note chord sound (2026-12-09): `preset-reed-chord` and `model-reed-chord` must not move without the owner's word.
- **The sequencer** follows Anvil's clock (README, "The sequencer"): a Play lines up with the song using a fixed 128-frame window (one hdslaveOS block, so any host block size plays the same), a jump or a loop told a block late relocates, smaller moves are drift. The own clock (Free, a preview) counts whole frames from where its tempo last changed (`ownBase`, `ownFrames`), never a running sum. `clockedK` counts the clocks that moved the steps; a regrid (Clock Div) restarts it on the new grid. Chance and Random are drawn from the clock's number (`unit (k, salt)`), never from frames. The transport is told once a block, so a fingerprint scenario with Stop, a jump or jitter is block-dependent by nature: twin only the steady ones (`seq-song`, `seq-free`).
- **Determinism is by construction.** Control runs in 16-frame ticks counted from activation; ramps are evaluated as start + step × (frame in tick + 1); Chord steals finish at a tick; the quiet count is per tick. Keep anything new on that grid, or the block-size tests and the fingerprint's block twins fail.
- **The Spring Return** (`recomputeCoefficients`, `returnGainTarget`): up to `returnOverStart` (75 %) the loop's worst-case gain stays under 0.8, Phase 1's bound, to the bit; the fingerprints hold that range. Past it the gain may pass unity (L2), and the return's limiter (`limitReturn`, in only past 75 %, divided by the drive's and filters' peak gain) sets the runaway's level; `testRunawayLevel` in `tests/unit.cpp` checks that level against a held note, measured as the demo was. Change it only with those tests and the README's levels re-measured.
- **The filters past 80 % Resonance** (`resonanceOf`, `dsp::Svf::runSaturating`) saturate and self-oscillate; below 80 % they run Phase 1's linear path to the bit. `resonanceSatTop` sets the tone's level (it goes as 1 / √sat; pitch and shape do not move with it).
- **No libm per sample or per tick**: the SP-16's libm is soft-float. Coefficients are worked out when a knob moves (`recomputeCoefficients`, the LFO rate's cache); per-tick maths uses `dsp::exp2` and friends.
- **Phase 1's four model trims are 1 on purpose** (README, "Levels"): the owner decides how level should follow Character. 0.3.0's four were measured to those four's mean in a chord at Init: Strings and Drone at 1, Chiptune and Grain trimmed (`chiptuneTrim`, `grainTrim`). Strings plays about 6 dB under Organ in Mono at Init; that is for the ear.
- **Clean switching** (0.4.2, README "Sound quality"): a Model or Play Mode change while the voice sounds goes through `switchOscillators` (fade out, switch at the next tick, fade in; `Switch`), F1's Mode through `f1Blend`, the cutoffs through `f1CutoffNow` / `f2CutoffNow`. Whether they take effect at once is decided by `unheardBefore`, `unheard()` (idle, or silent for 256 ticks) as the last `render` call ended, never by `unheard()` at the event: the host's events at a frame come before the note-on they carry or after it, and the answer must not depend on that order (the 0.4.2 review). A render that starts with `controlDue` while `unheardBefore` sets `snapDue`, which the next `applyControl` spends on the cutoffs, Tune and Spread (0.4.3, `tuneNow` / `spreadNow`), Drive, F1's Mode and the top fade (`settleTops`). Chord slots given a note while the Mono stack fades out are restarted at the switch (`restartDue`), and anything that changes Play Mode (the key plates too) calls `switchOscillators`. Decide per-slot skipping only at control ticks (`topQuiet`): a skip decided mid-segment lets the block size decide how far a slot's phase runs on. Keep any new switched setting on the same path, and give it a click row in `tests/quality.cpp`.
- **Fingerprints and GCC's inliner.** New code anywhere in `engine.h` can tip the file's inlining budget and move bits in scenarios it never touches (0.4.2: two presets moved from three lines in `setSlotHz`). `setSlotHz` is `always_inline` and the switch helpers `noinline` for that reason. Prove each sound change with a build where only that change is on, and a build with all of them off that must give every old hash (Workflow/plugins.md, "Sound to the bit").
- **Hardware names** (the instrument it follows, its maker) appear in the README only; `tests/host.cpp` refuses them in the descriptor, parameter names, modules and value texts.
