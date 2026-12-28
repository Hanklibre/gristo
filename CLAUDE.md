# Gristo: notes for working on the code

Gristo is a drum, arp and chord generator with built-in sounds (VST3 / standalone via
JUCE, an Android build from `android/Gristo.jucer`). Read this before changing code; keep
it true when the architecture changes.

## Layers (dependencies point inward only)

1. **`core/`: the musical engine, pure and deterministic.** No JUCE, no I/O, no clocks.
   `Engine::setParams(EngineParams)` + `Engine::process(BlockInfo, events)` is the whole
   interface; `PatternGenerator`, `Groove`, `Humanizer`, `Arp`, `Chords`, `ChordStyles`
   are its parts. Randomness only via `rnd::hash(seed, stream, ...)`: the same
   parameters and seed always give the same output (the golden tests pin this).
2. **`sound/`: the built-in sounds** (`SoundEngine`: drums, synths, effects, Beads,
   Rings) and the loop station (`Looper`, `Tuner`, `LiveInput`). Real-time code; no JUCE
   either. The looper runs after the mix, in both editions; a loop's place is computed from
   the song position, never counted. `sound/src/wayward/` is copied from the author's other
   plugin: leave it unchanged and adapt it in `LoopReturns.h`.
3. **`plugin/Source/`: state and host.** `Parameters.*` (the parameter tree and the
   lock-free readers `readEngineParams` etc.), `PluginProcessor.*` (processBlock, undo,
   scenes, A/B, presets, MIDI). Things that are not parameters (drawn lanes, hand step
   edits, the Circles rings) live in atomic stores beside the tree and travel with
   state, presets and snapshots.
4. **UI**: `PluginEditor.*` (the view: top bar, part strip, help, page switching, paint
   and resized), one file per page's setup and updates (`EditorChords.cpp`,
   `EditorCircles.cpp`, `EditorArps.cpp`, `EditorSound.cpp`, `EditorFxPages.cpp`,
   `EditorLoops.cpp`; the
   shared layout grid in `EditorLayout.h`) and `Widgets.*` (custom components), drawn
   from a 30 Hz timer that reads parameters and the processor's display atomics. The UI
   never touches the live engine; it runs its own preview engine for drawing.
   The Digitone edition (`GristoDN` in CMake, `android/GristoDN.jucer`, define
   `GRISTO_DIGITONE`) is the same editor and processor: `Edition` changes defaults and
   keeps the kit silent, and `EditorDigitone.cpp` hides the sound controls
   (`soundComponents()`: add new sound controls there) and adds the tracks, the lanes'
   CC targets and Setup (`EditorAudioIn.cpp`: its audio input, off at every start; see
   `docs/HUB.md`). A new sequencing feature shows up in both by itself.

Keep musical logic in `core/`: the UI and the processor ask, they don't compute grooves
(pull complexity down). Odd cases (polymeter, clock dividers, locks, resets) belong in
the engine, not in callers.

## Rules

- **Audio thread** (`processBlock`, everything in `sound/` it calls, `Engine::process`):
  no allocation, no locks, no I/O, no unbounded loops. Parameter ids come from the
  frozen id cache (`freezeIdCache`); a test checks the audio path builds none. Reserve
  vectors up front.
- **Parameters**: ids are forever. New parameters go at the **end** of `createLayout()`
  (routings and older states are stored by position, and by name). Choice lists only
  grow at the end. Never rename an id.
- **State**: `stateVersion` is saved; new stores must load from older states (missing ->
  defaults) and ride along in snapshots (scenes, undo, A/B) as `stepEdits` and
  `circleSteps` do.
- **Loops**: parameters starting with `loop` are the performance, not the song: they stay
  out of presets, scenes and undo (`isRoutingParameter`).
- **Determinism**: no `std::rand`, no time-based seeds in `core/`. A change that alters
  the grooves on purpose re-records `tests/GoldenTests.cpp` and says so in the commit.
- **Comments say why** (the musical intent), not what. Musical names (`fill`, `lane`,
  `accent`), not `val2`.
- **Android**: new `.cpp` files must also be added to `android/Gristo.jucer` and
  `android/GristoDN.jucer`.
- **Credits**: ported code keeps its licence notice; list it in README "Credits".

## Build and check

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j8
./build/tests/gristo_tests                      # core + sound ("<part> <parts>": one of several to run in parallel)
cmake --build build-plugin -j8 && ./build-plugin/plugin/gristo_plugin_tests
pluginval --strictness-level 10 --validate-in-process build-plugin/plugin/Gristo_artefacts/Release/VST3/Gristo.vst3
```

Before a push: both test suites, pluginval, and a screenshot of any page you changed
(the standalone runs under `xvfb-run`; it has no audio device there, so nothing plays).

## Working style

Design before a larger feature (sketch two ways, pick one). Small commits, one feature
or fix each. After a few feature rounds, spend one on cleanup only.
`docs/UX-ENGINEERING-AUDIT.md` is the current audit against the UX and engineering
checklist, with the open items.
