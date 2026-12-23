# Gristo: UX and engineering audit

Audited 1 Dec 2026 against "Gristo – UX & Engineering Checklist" (Sebastian Nykvist, Dec 2026)
and a research digest of music-tool UX (section 4). Status: **Pass**, **Partial**, **Fail**,
with the evidence in the code. "Now" marks what this round changed.

## 1. TL;DR moves

| Move | Status | Evidence |
| --- | --- | --- |
| Lock and override per lane | **Pass (now)** | Per-step hand edits (timeline) already existed. **Now:** a padlock per drum (drums page). Locking keeps the groove the drum plays now (it becomes the drum's ring, with its dynamics); map, Fill and Chaos no longer change it. The timeline edits a locked drum's ring directly. Shown on the drums page and in the timeline. `PatternParams::locked`, test "lock: a locked drum keeps its ring". |
| Snapshots, A/B, unlimited undo | **Pass (now)** | 8 scenes (stored, chained, morphable), 64-step undo/redo of everything musical incl. lanes, steps and rings. **Now:** A/B (next to the scenes): two versions to switch between; B starts as a copy of A. |
| Pattern updates live as the map moves | **Pass** | The timeline is drawn from a preview engine every frame; **now** a hover card on the map shows the groove under the pointer before you move there. |
| Pure, deterministic engine behind a narrow interface | **Pass** | `core/` has no JUCE and no clocks; `Engine::setParams` + `process`. Randomness only through `rnd::hash(seed, ...)`. **Now:** golden tests pin the output (`tests/GoldenTests.cpp`). |
| Real-time safety on the audio thread | **Pass (now)** | No locks or I/O in `processBlock`; event buffers reserved. **Now:** the parameter-id cache was per thread, so the audio thread allocated ids on its first reads; it is now filled on the message thread and frozen, and a test checks the audio path builds no id. |

## 2. UX checklist

| # | Principle | Status | Evidence / change |
| --- | --- | --- | --- |
| 1 | Ownership | Pass (now) | Hand step edits, the Circles rings, and now per-drum Lock. |
| 2 | Steering, not rerolling | Pass | Mutate "by N %" (variation distance), Variation, Dice per section with Keep (lock a section against Dice). |
| 3 | Meaningful map | Pass (now) | The map interpolates between neighbouring grooves; **now** the grooves are named on it, the four directions sit around it, and a hover card shows the pattern at any point. |
| 4 | Dosable randomness | Pass | Chaos, the Random amounts and Wild are continuous; 0 is fully deterministic. Seeds are saved. |
| 5 | Direct manipulation | Pass | Every control redraws the timeline at once (30 Hz); steps are clicked in the timeline itself. |
| 6 | Visibility of status | Pass (now) | Playhead, the part playing, lanes routed (rings on knobs), Edit / Play mode, Pattern mode, scene in use, **now** lock state (padlocks) and A/B side. Not yet: host sync status (follows host vs free run is shown by Play only). |
| 7 | Reversibility | Pass (now) | Undo/redo (64), scenes, **now** A/B. |
| 8 | Conventions | Pass (now) | Mouse wheel, drag-to-DAW MIDI, MIDI learn (right-click a knob). **Now:** double-click resets every knob to its default, Shift-drag gives fine control, and the hover help names both. |
| 9 | Progressive disclosure | Pass | The Play screen has the pads and five big knobs; Edit opens each part's detail. |
| 10 | No hidden modes | Partial | Edit/Play and Map/Circles are visible switches. The harmony's "Played by" changes what clicking the map does (Wander moves home; Progression auditions): shown by the strip and the help line, but it is a mode. |
| 11 | Fitts's law | Partial | Main knobs are large; small knobs are 44x32 px and Circles steps get small at 32 steps. Tablet targets (44 pt) not met everywhere yet. |
| 12 | Low viscosity | Pass | One click sets or clears a hit (timeline, rings, step lane); drag paints several. |
| 13 | No hidden dependencies | Partial | Lanes show their routes as rings on knobs; the macros (Busy, Loose, Wild) move several parameters by design and say so in their help, but the moved knobs don't show it. |
| 14 | Juxtaposability | Partial (now) | A/B lets two versions be heard in turn; nothing is shown side by side yet. |
| 15 | Liveness | Pass | Settings apply at the next 16th; chord auditions sound on the next block, also while stopped. |
| 16 | Accessibility | Pass (now) | UI scales 70-125 %. **Now:** the six drum colours are all different (Perc 1 and 2 repeated the kick's and snare's), every drum also has its name; the faint text colour raised to 3.7:1 on the panels (WCAG 1.4.11). Text: 14.9:1, secondary text 5.1:1. |
| 17 | Automation | Pass | Every musical setting is a host parameter; MIDI learn on any knob; fixed controller maps (docs/CONTROLLERS.md). |

## 3. Engineering checklist

| Item | Status | Evidence |
| --- | --- | --- |
| Deep modules | Pass | `Engine`, `PatternGenerator`, `SoundEngine`: small interfaces, deep insides. |
| Information hiding | Pass | Only `core/` knows how the map interpolates; the UI asks the engine (preview engine) and never reimplements it. |
| Separate the layers | Partial | core / sound / plugin are separate libraries with inward dependencies. The UI layer is one large file (`PluginEditor.cpp`, ~3,800 lines): it should be split by page. |
| Define errors out of existence | Pass | The parameter readers clamp at the boundary (`jlimit` in `readEngineParams`), so the engine needs no checks. |
| Pull complexity downward | Pass | Polymeter, clock dividers, locks, progression resets live in the engine. |
| Comments say why | Pass | Comments carry the musical intent throughout. |
| Good names | Pass | `fill`, `lane`, `accent`, `ring`... |
| Design it twice / regular cleanup | Partial | Done for the larger features (Circles, progression timing); a cleanup-only round is due (see roadmap). |
| CLAUDE.md | Pass (now) | Added: layers, the real-time and parameter rules, how to build and check. |
| Real-time-safe audio thread | Pass (now) | See section 1. |
| Lock-free UI <-> engine | Pass | Atomic parameters and stores; display values through atomics; the UI never reads the live engine. |
| Sample-accurate timing | Pass | Events carry sample offsets from the host's PPQ; tests check block-size independence. |
| Transport edge cases | Pass | Loop wraparound and jumps resync; note-offs flushed on stop; tested. |
| Parameter management | Pass | One APVTS; ids never renamed; new ones only appended; routes and scenes also stored by name. |
| State save/restore | Pass | `stateVersion`; lanes, steps, rings, scenes saved; older states load. |
| Deterministic randomness | Pass | Seeds in state; reloads play the same. |
| Smoothing and quantisation | Pass | Changes apply at step boundaries; sound parameters glide. |
| UI performance | Pass (now) | 30 Hz timer; **now** the harmony map repaints only when what it shows changes. |
| Validation | Pass | pluginval strictness 10 on every round; testing in a second DAW (e.g. Reaper) is left to you. |
| Tests | Pass (now) | 139 core and 33 plugin tests: engine, sound, state round trips, a parameter fuzz; **now** golden patterns. |

## 4. Research digest (beyond the checklist)

Collected for this audit; P = peer-reviewed or a standard, W = practitioner evidence.

- **Fast edit-then-listen loops sustain flow** even when editing isn't real-time (Nash & Blackwell, NIME 2012) [P]. Gristo applies edits at the next 16th.
- **Steering beats one-shot generation**: per-voice or per-region regenerate, a few (3-4) alternatives rather than a flood (Louie et al., CHI 2020) [P]; tools should be decomposable and steerable (Huang et al., ISMIR 2020) [P]; ownership grows when output depends on the musician's own input (Krol et al., 2025) [P].
- **A user-set explore/exploit dial** improves engagement (Zhou et al., IUI 2021) [P]: Gristo's Mutate amount is one.
- **Previews and side-by-side alternatives** let people explore more, faster (Terry & Mynatt, UIST 2002; Hartmann et al., UIST 2008) [P]; linear undo supports variation poorly, so treat scenes as branches (Terry & Mynatt 2002) [P].
- **Harmony as geometry**: chords on a grid of thirds/fifths, a progression as a path (Holland's Harmony Space, 1989-2013) [P]: Gristo's harmony map **now** draws the path. Suggesting adventurous chords next to typical ones helped novices write more novel progressions (Huang et al., IUI 2016, ChordRipple) [P]: Gristo's style suggestions are a first step.
- **Contrast and colour**: WCAG 2.2 (4.5:1 text, 3:1 controls, never colour alone) [standard]; about 8 % of men have a colour-vision deficiency (Okabe & Ito 2002) [P].
- **Touch targets** 44 pt (Apple) / 48 dp (Google) for the tablet build [standard].
- **Learnability**: hover help that names the shortcut increases adoption (Grossman et al., CHI 2007) [P]; short video tooltips help retention (Grossman & Fitzmaurice, CHI 2010) [P]; hiding advanced features helps novices (Carroll & Carrithers 1984) [P].
- **Feedback timing**: 100 ms feels instant (Card, Moran & Newell; Nielsen) [P]; audio-visual sync detection about 45 ms audio-leading, 125 ms lagging (ITU-R BT.1359) [standard]; musicians notice 20 ms latency and jitter (Jack et al. 2018) [P].
- **Sequencer practice**: Elektron users love parameter locks and trig conditions, and want locked steps visibly marked and multi-step editing (forum evidence) [W].
- **Measure it**: the Creativity Support Index for beta tests (Cherry & Latulipe, TOCHI 2014) [P].

## 5. Roadmap

Done since the audit (Dec 2026):

1. **Alternatives, not rerolls**: Dice opens four takes on its section to switch
   between while it plays, with a Near..Far distance, New, Use and Back (Louie 2020;
   Zhou 2021).
2. **`PluginEditor.cpp` split by page** (a cleanup round, no behaviour change): chords,
   Circles, arps, sound and FX pages in their own files, the layout grid in
   `EditorLayout.h`.
3. **Playheads allow for latency**: they show the heard position (the block start
   minus a buffer, plus the device's output latency in the standalone app).
4. **Bold and safe chord suggestions**: the style's usual moves ringed, up to three
   bolder ones (sharing notes, further away) dashed with a spark; "Fit the neighbours"
   in a slot's menu (ChordRipple).
5. **Touch targets**: a knob's name can be dragged too, which roughly doubles its
   target. A tablet layout with 44 pt targets throughout (timeline rows above all) is
   still open: it needs its own layout.
6. **Macro effects shown**: Busy, Loose and Wild ring the knobs they move.
7. **Beta test with the Creativity Support Index**: the protocol is in
   `docs/BETA-TEST.md`; running it needs 3-5 people.

Also: arp and stab triggers can be pre (as before) or post mute/solo.

Round of 2 Dec 2026 (user feedback: sounds, macros, clutter):

- UX 13 (hidden dependencies): every knob a lane or macro reaches now shows rings,
  including Busy / Loose / Wild and the macros, which lanes can now move.
- UX 9 / 10 (disclosure, no hidden modes): one home per control. Levels and sends
  were on up to three pages (Sound panels, Kit panel, Rings page and the Mixer);
  they live on the Mixer only. "Play" meant three things (transport, the page without
  Edit, a drum tab): the tab is "Feel", the top-bar sound switch "Built-in".
- Routing: the target menu (600 flat entries, about 70 of them listed twice) is
  grouped by part and lists each knob once.
- Sound quality: the kits are balanced against their kicks and the synths have
  headroom against the drums (the mix used to sit on the output clipper); tests pin
  both.

Round of 16 Dec 2026 (Vintage voice, Yield, 808 metal):

- UX 9 (one home per control): the Vintage panel is a page of its own, opened from the
  part's Voice button; its shared knobs (cutoff, envelope, glide) are the same
  parameters as on the Sound panel, not copies. Yield lives on the Mixer with the
  other per-channel controls, and its meters sit right under its knobs.
- UX 13 (visibility): Yield shows what it does, band by band, while it does it.
- Naming: the mixer feature is "Yield", not "Space", which is already the reverb
  macro on the main page.
- Engineering: Yield is header-only real-time code (no allocation, fixed bands,
  cuts updated every 16 samples) and costs nothing while every Yield is at 0.

Round of 18 Dec 2026 (drums re-voiced, new engines, Shape, Yield per drum):

- UX 9 (one home per control): the drum's filter moved from the Sound tab to the new
  Shape tab, beside the knobs that act on it (Resonance, Filter Env); the Sound tab
  keeps the engine and its own controls. A drum's own Yield sits on its Shape tab and
  is an offset from the kit's knob on the mixer (the middle reads "Kit"), so the mixer
  stays the one place to set the kit as a whole.
- UX 13 (visibility): the kit's Yield bars show the deepest cut of any of its drums.
  Yield Time reads in ms / s and its top reads ∞.
- Sound quality: every drum engine fit against recordings (a tool, `gristo_drums`,
  renders any drum or bare spec); new engines are level-matched and tested to end.
- Engineering: drums are Space channels 0..5 (`kSpaceDrum0`, `kSpaceSynth0`,
  `kSpaceRings`), analysed as they will sound after the kit bus. Everything yielding
  costs about 6 % of a core more; nothing yielding, nothing. Layers are a second
  preallocated voice per drum.

Round of 18 Dec 2026, later (acoustic chord sounds):

- UX 9: the modal sounds' soundboard knob is "Board", so it never reads as the part's
  own Body knob above it; every new tone knob has a help line.
- Sound quality: the touch is tested (a hard note at least 12 dB louder and brighter by
  its upper partials; the notes decay on their own; a re-struck key doesn't pile up),
  and the six sounds are loudness-matched with the rest.
- Engineering: the modal voice is a bank of up to 40 rotating phasors (no table, no
  allocation), envelopes and beating at the control rate; 32 grand piano voices cost
  about 12 % of a core.

Round of 23 Dec 2026 (Gristo DN, the Digitone edition):

- UX 9 / 10 (disclosure): a second editor for one job, not a mode of the first. One
  screen, nothing that needs a page switch; every part is a row with the four things
  you change live (on, mute, its one knob, its track).
- UX 6 (status): the MIDI output is named at the top, red when there is none, green
  when it is a Digitone; Setup lists what to set on the Digitone, with the channels as
  they are.
- Engineering: one processor with an `Edition` (the same parameter ids, only the
  defaults differ), a second CMake target and `.jucer` with `GRISTO_DIGITONE`. Clock
  and lane CCs come from `writeHardwareMidi` on the audio thread (no allocation),
  counting on from the last pulse sent so none is doubled on a block boundary; tests
  pin 24 pulses a beat to the sample, Start / Stop, CCs only on change, the defaults
  and a silent kit.

Round of 23 Dec 2026, later (UI cleanup, arp clock, Yield on the returns):

- UX 4 / 9 (names): every field on the Arp and Chords pages has its name over it; "Pre /
  Post mute" became "Muted drums: Still count / Don't count"; amounts are in percent
  everywhere (Fill, Chaos, Humanize and Dynamics read 0..1 before). Yield's Time was
  taken for the reverb's: both of Yield's shared knobs now sit under its name.
- UX 6 (status): switches for whole parts show their state ("On" / "Off" with a light);
  parts that are off are dimmed in the strip.
- UX 7 (fewer steps): arps and chords switch on from any page; painted drum and channel
  names are links; keyboard shortcuts, the plain ones only in the apps, since a DAW uses
  them itself. A scene key never stores, so a stray press can't overwrite one.
- UX 11 (targets): the Drums tabs went from 18 to 24 px high and 52..70 to 80 wide.
- Consistency: a knob's name is above it on every page; Dice and Keep top right.
- Engineering: about 130 lines of controls that were built and never shown are gone, and
  the arp and chord blocks no longer have a coordinate system of their own.

Round of 23 Dec 2026, last (Gristo DN on the full editor; replaces the one screen above):

- UX 9 (disclosure): the one screen left out what the app is used for (chord sequencing,
  the arps' settings and Generate, step edits, the Feel tab). DN is now Gristo's editor
  with the sound controls hidden: the Play page is the simple view, Edit the rest.
- UX 7 (fewer steps): chords start as a progression to change, styles sit on the chords
  page, trying a chord sounds it on the Digitone.
- UX 11 (touch): a long press opens what a right-click does on scenes and chord slots.
- Engineering: one editor for both apps, so a sequencing feature is made once. Tests pin
  the DN defaults, the tried chords' MIDI (every note let go) and that the factory
  presets keep their chords.

Still open: the tablet layout (5), juxtaposing two patterns side by side (UX 14), host
sync status at a glance (UX 6), splitting `paint` and `resized` by page.
