# Gristo

Gristo is a topographic drum generator that trips over itself. It's a VST3 / AU /
standalone plugin that combines a Grids-style morphable 6-voice drum map with a
Stolperbeats-style groove engine and adds a groove-aware humanizer.

* **Map:** drag X/Y through 36 grooves (boom bap, breaks, house, afrobeat,
  trap and more). Morph between them, sculpt each voice with Fill, and add
  Chaos. A per-voice Probability makes hits play only some of the time.
* **Groove:** Trip / Shake / Push / Clave timing with a continuous Shuffle
  control and Tight / Rolls / Flam / Slop feelings. Linear mode gives
  one-limb-at-a-time drumming.
* **Humanize:** anchors stay tight while ghost notes breathe. Drift is
  correlated like a player's, weak notes lean into the swing, and the groove's
  shape is never broken.
* **Random:** Beads-style random amounts on Flam / Rolls (per hit), Shuffle
  (per beat), the map position and each voice's Fill and Probability (per bar).
* **Modulation:** four Massive-style performer lanes. Draw a curve (1, 2 or 4
  bars) and drag it onto a knob to modulate Fill, Probability, Velocity, the map,
  Chaos, Shuffle, Flam or Humanize, or each arp's Density, Accent, Slide, Gate,
  Octaves, Length, Velocity and Transpose. Rings on the knobs show what is
  routed where.
* **Per voice:** Fill, Fill Random, Probability, Probability Random, Humanize,
  Dynamics, Velocity range (1–127), MIDI note, MIDI channel and Mute, laid out
  as a mixer-style grid. Hover any control for a one-line explanation.
* **Three arps, clocked by the drums or a note value:** each arp steps forward when
  the drum voices you pick (kick, snare, any mix) play, or on a clock of its own (1/1 to
  1/32), and restarts every 1/2/4/8/16 bars. *Arp*
  mode plays the chord you hold on MIDI in (Up / Down / Up-Down / Random / As
  Played, 1–4 octaves, Latch). *Generate* mode is a Sting-style sequencer:
  pattern length, density (rests), accents, slides, Gate Var (each step its own
  length: accents and notes before a rest ring, repeats are cut short) and Mutate, over the held
  notes or a scale. Velocity follows the drum hit, mapped into each arp's range,
  and each arp has its own MIDI channel.
* **Chords:** a harmony map instead of a chord list. Columns are a chain of
  thirds around the tonic, so neighbours always share two notes (in C major:
  ... Dm F Am **C** Em G Bm ...); the flat side on the left is darker, the sharp
  side brighter. Rows add colour: triad, add9, 7th, 9th, 11th. Drag to set
  home, **Wander** lets the harmony walk around it by itself and come home
  every phrase, **Catch** loops a phrase you liked. The chords can play their
  own part (held, or stabbing on drum hits, with their own sound, MIDI channel
  and Shift), and any arp switched to **Chords** plays the current chord's notes.
* **Arp Probability:** each arp has a Probability knob (plus Random, and it's
  a lane target). Skipped steps still advance the arp. It's independent of the
  drums' Probability: the arp steps on the drum pattern as written.
* **Built-in sounds (Sounds tab):** twelve synthesized drum kits (Classic,
  808, Trap, Lo-fi, Minimal, Reggaeton, House 909, Techno, Breakbeat, Jungle,
  Amapiano with a log drum on P1, Dancehall) with Tune / Decay / Tone / Drive
  and a level per drum, and a synth per arp and for the chords with 65 sounds, among them:
  bass (Sub, Acid, Reese, FM, Upright), keys (E-piano, Suitcase Keys, Tape
  Keys, Tine Piano, Clavinet, Felt Piano, Bell, Celesta, Pluck, Organ, Jazz Organ, Poly
  Synth), acoustic (Grand Piano, Upright Piano, Harp, Steel Guitar, Nylon Guitar,
  Koto, Vibraphone), pads (Warm, Glass, Dark, Breath, Slow Strings, Poly Strings), leads
  (Square, Sync, Soft) and Synth Brass, each with Cutoff, Resonance, Env,
  Attack, Release, Glide and Level. Pads, strings, keys and brass run
  through a stereo ensemble chorus, the analog-style patches drift a few
  cents per note, FM keys and mallets get brighter the harder you hit, and
  drums get darker on soft hits, with a little variation on every hit, a
  punchier kick and no clicks on fast re-hits. Acid, brass and the analog pads
  go through a saturating ladder filter; basses and leads behave like a
  monosynth; keys and mallets have a hammer / mallet attack, the suitcase
  e-piano a stereo tremolo, the organs a rotary-style swirl and the vibraphone
  its motor tremolo. Lanes glide the levels, filters and sends smoothly. The
  reverb is the one from Mutable Instruments Beads (see below), the delay has a bit
  of tape wow and warmth, and a gentle glue compressor sits before a clean
  output stage.
  A shared reverb and tempo-synced ping-pong delay with sends. Lanes can drive
  the sound knobs too: the kit's Tune, Decay, Tone, Drive and sends; each
  synth's Cutoff, Resonance, Env, Attack, Release, Level and sends; Reverb
  Size and Delay Feedback.
* **Presets:** a preset bar at the top. There are 14 factory presets (Trap
  Acid, Boom Bap Keys, Reggaeton Night, 808 House Pads, Minimal Bells, Lazy
  Organ, Electro Sync, 2-Step Glass, Pavilion Haze, Jazz Blues Walk, Jungle
  Reese, Amapiano Logs, Techno Brass, House Organ), plus your own as `.gristo` files in
  `Documents/Gristo/Presets`. Use Save / Save As, step through presets with
  < >, and use Import / Export to move them between computers (or from the
  tablet). A preset stores everything musical, including the sounds, but not
  your MIDI notes, channels, Out Shift or Sound on/level, so loading one never
  breaks your DAW routing. `*` after the name means you've changed it.
* **UI size:** 70–125 %, and it picks a size that fits your screen the first time.
* **Output:** MIDI notes with a selectable note and channel per voice (GM drum
  notes three octaves down on channel 10 by default, so the drums sit below the
  arps), the arps on channels 1, 2 and 4 (3 is the chords) with an Out Shift each, plus the built-in
  sounds, so it makes sound straight away.

### Loops: a loop station that follows the song, and a voice tuned to its chords

The **Loops** tab in the part strip. In Gristo DN the loops are made of the audio input (the
Digitone, a mic); in Gristo of its own sound. After Chase Bliss's Blooper, in its spirit
and with none of its code.

* **Four loops, on the bar.** Tap a pad: it records from the bar line, then plays; tap for
  overdub, tap to stop overdubbing. A tap up to half a beat late still catches the whole
  bar, because it always listens. **Keep** makes a loop of the bars you just played.
  A loop's place comes from the song: it is in time after a stop, a jump or a new tempo
  (which changes its pitch, as tape would).
* **Layers:** the blocks under a pad; tap one to go back or forward to it. Undo, Redo,
  Clear (Undo brings it back). **Repeats** below full makes old layers fade as you play new
  ones, like a long echo; a loop that only plays never fades.
* **Changers:** two per loop, from nine. The knob rests at 12 o'clock and does one thing to
  each side: Filter (low, high), Speed (backwards, forwards, in octaves and fifths), Trim,
  Stutter, Drops, Shuffle, Grit, Old memory, Echo. **On**: tap to switch, hold for a moment.
  With Overdub on *Into the loop* what they do is printed; **Once** prints one round and stops.
* **Wear, speed, reverse,** and lanes, LFOs and macros on every knob.
* **A small mixer:** each loop and the live input have a level, sends to a reverb and an
  echo, and **Yield**: they give way to each other band by band, as in the Mixer.
* **Effects** (the second tab on the right), from the author's own plugin **Wayward**:
  * **Haze**, a reverb in four moods: a room; *worn*, which slips and tears; *shimmer*, an
    octave up or down; *black*, which holds the last loud thing until the next wipes it. On
    four media, with **Freeze** to hold what is in it. Beads' reverb is there too.
  * An **analogue echo** of two bucket-brigade chips. **Steps** make its clock jump, so the
    echoes move by fifths or octaves.
  * One **tape** machine and one **filter** (a low-pass gate) over all loops with their
    reverb and echo. Never over the voice: the tape runs a little late, and nobody can sing
    along with themselves late.
* **Tune** pulls the voice to the notes of the song: the key's, with the sounding chord
  pulling harder, so over the V7 of a minor key the raised note is a note to land on. A
  little nudges, all of it with Slowness at 0 is the robot.
* Presets, scenes and Undo never touch the loops. **The loops themselves are not saved
  with the project yet.** They take about 110 MB, from the first time the page is opened.
* Every pad and button can be learned by a MIDI controller or a foot switch.

### Gristo DN: an edition for sequencing an Elektron Digitone

A second app, **Gristo DN**, built from the same code: everything in Gristo that
sequences, none of its sounds, and everything going out as MIDI to a Digitone (or any
synth with a track per MIDI channel). It is a standalone app (`Gristo DN.exe` in the
Windows download, `GristoDN-Android-apk` for Android). Presets move freely between it
and Gristo.

* **The whole sequencer:** the map and Circles, each drum's fill, probability, ratchets,
  length and clock, the Feel tab (timing, swing, humanize, velocity), the pads with
  recording, step edits, locks, the three arps with Generate, the lanes, LFOs and
  macros, scenes and takes. The sound pages (kit, synths, FX, Beads, Rings, mixer) are
  gone, and their room goes to the notes: a larger arp view, *Which bars* each drum
  plays in, and a larger chord page.
* **Chords are a progression** to begin with (i VI III VII, in your key, to change): hold a
  chord on the map to hear it on the Digitone, double-click it or drag it into the strip,
  or start from a style. Wander and Keys are still under *Played by*. A factory preset
  whose chords wander has its walk written out as a progression.
* **Arps** start in Generate, as a tablet has no keys to hold.
* **The Digitone page** (in the part strip): each part's track and note, what the lanes
  move, and the note length. The knob by each part is how much it plays: Fill, Density,
  or how many of a chord's notes sound.
* **Tracks:** the six drums play tracks 1-6, the arps 7-9, the chords track 10, each
  drum on note 60 (C5 in Elektron's naming: the track plays its own sound at its own
  pitch). These are the Digitone's default track channels, so nothing needs changing
  there.
* **Clock:** Play sends Start, the MIDI clock (24 pulses a beat, each on its sample) and
  Stop, so the Digitone's own sequencer, LFOs and delays follow. Clock can be switched
  off. In a host, starting mid-song sends the song position and Continue.
* **Lanes move Digitone parameters:** pick one under the lane's routing (filter frequency
  and envelope, amp, level and pan, the delay / reverb / chorus sends, overdrive and
  bit reduction, LFO speed and depth, the first synth knobs; or the delay time and
  feedback, reverb decay, chorus depth and compressor mix on the FX channel), or set
  any CC and channel. The lane sends its curve step by step, only when the value
  changes. The numbers come from appendix C of the Digitone II manual (OS 1.12).
* **The MIDI out button** at the top picks the output and lists the Digitone settings, as its manual names
  them: USB CONFIG to USB MIDI; PORT CONFIG input from USB with RECEIVE NOTES and
  RECEIVE CC/NRPN on; clock and transport receive on; FX CONTROL CH to 16 for the
  effect lanes. It is green when a Digitone is connected. The Digitone's own trigs play
  along with the clock, so start from an empty pattern to hear Gristo alone.
* **On an Android tablet:** the Digitone II's USB port is USB-B, so use a USB-C to USB-B
  cable (or a USB-C adapter on the included A-to-B cable). The tablet is the USB host
  and the Digitone appears as a MIDI output. The app needs audio running to keep
  time, but plays nothing.
* Also in Gristo itself: the settings now offer a MIDI output, MIDI out is sent
  timestamped (about a millisecond, not a whole buffer), and the clock and lane CCs
  are there too (off by default).

* **Audio input** (Setup > Audio input), for the loops: takes the
  Digitone's sound, or a mic through its inputs, over the same USB cable. Meters, a
  five-second take to check for clicks, the delay out and back, and a report to copy. It is
  off whenever the app starts, and switches itself off if the tablet can't run audio both
  ways, so the sequencer is never held up by it. The plan: [docs/HUB.md](docs/HUB.md).

### An arp clock, Yield on the effects, and a tidier screen

* **Arps: Stepped by** a clock instead of the drums: 1/1 to 1/32, with dotted and
  triplet rates. Straight and dotted rates swing with Shuffle, triplets stay even;
  downbeats play a little louder. *Drum hits* is as before. Also in
  Gristo DN.
* **Yield on the returns:** the reverb, the delay and Beads can duck out of the parts'
  way, band by band (Mixer, on their own strips): a big reverb that clears for the kick
  and blooms between the hits. The parts never duck for the effects. Yield's own Depth
  and Time are now marked as Yield's, bottom right of the Mixer (Time is not the reverb's
  length: that is Size, on the FX page).
* **On / off in the part strip:** each arp and the chords have a light to switch them on
  from any page; parts that are off are dimmed.
* **Arp and Chords pages** laid out again: every field has a name, Dice and Keep sit top
  right, and the chord map is bigger. *Pre / Post mute* now reads **Muted drums: Still
  count / Don't count**.
* **Click a name:** a drum's name on the Drums page picks it; a strip's name on the
  Mixer opens its page. Mutate has a button by its amount on the Play page.
* **Keys:** Ctrl+Z undo, Ctrl+Shift+Z or Ctrl+Y redo, Ctrl+S save the preset (Cmd on a
  Mac). In the standalone apps also Space play, M mutate, 1-8 recall a scene, and E Edit
  (Gristo). In a DAW the plain keys are left to the DAW. Gristo DN has no Ctrl+S.
* Fixed: with *Post mute* and every trigger drum muted, unmuting could play a burst of
  late arp notes.

### Fixed: chords Played by Keys while stopped

* With the chords **Played by Keys**, a key now plays its chord at once with the transport
  stopped too (MIDI keyboard or the on-screen keys); before, nothing sounded until Play.
  The drums and arps still wait for Play.

### Pianos, harp, guitar and clavinet that answer the touch

* **Six new chord sounds** in a new **Acoustic** group of the sound menu (with Nylon
  Guitar, Koto and Vibraphone) and under Keys: **Grand Piano, Upright Piano, Harp, Steel
  Guitar, Tine Piano, Clavinet.** A new engine builds each note from up to 40 partials:
  a stiff string's slightly sharp overtones, the hammer reaching higher ones the harder
  it hits, the strike point leaving out its multiples, two or three strings a note
  beating against each other, and the piano's two-stage decay (a fast first drop, then
  a long singing tail). A soft note is darker and some 20 dB quieter than a hard one,
  not only quieter. The tine piano and the clavinet go through a pickup that barks on
  hard notes.
* **Their own knobs:** Hardness, Dynamics (how wide the touch is), Decay, Position
  (where the string is struck), Strings (one pure string to a honky-tonk shimmer),
  Stiffness, Board (the soundboard or guitar body) and Bark (a pickup's growl, also on
  the pianos).
* Chord dice now pick from the acoustic sounds too.

### Drums re-voiced, eight new engines, a Shape tab, Yield per drum

* **Every engine re-voiced against recordings** of the drums it stands for (808, 909
  and acoustic kits from the Dirt-Samples library): 808 hats around 10 kHz with the
  open hat's knee, the 909's 6-bit grit, a new cymbal, acoustic kicks, snares and toms
  with eight membrane modes, a beater and a room. All kits re-balanced to the loudness
  they had.
* **Eight new engines:** FM Drum (two operators, a falling index and pitch), Marimba
  (a tuned bar, the mallet as hard as Punch), Conga (fit to the 808's), Rimshot (the
  808's two resonators and a crack), Zap, Chip (a game console's square and stepped
  noise, in 4 bits), Tabla (harmonic head modes, rim to centre with Tone, a glide
  under the palm) and Snap (fingers).
* **Shape**, a new tab beside Sound for the selected drum: Filter (type), Cutoff,
  **Resonance**, **Filter Env** (the cutoff swept down from above or up from below with
  each hit), **Attack** (up to a 50 ms swell), **Velocity** (from every hit full to
  soft hits softer still), **Crush** (fewer samples and bits for that drum alone) and a
  **Layer**: a second engine struck with the drum, with its own level, tune and
  decay (a clap on the snare, a sub under the kick).
* **Yield per drum:** each drum is now a Yield channel of its own, so a snare can step
  out of the kick's way inside the kit as well as a bass out of the whole kit's. The
  kit's knob on the mixer sets them all; each drum's **Yield** on its Shape tab moves
  it either way. The mixer's kit bars show the deepest cut of any drum.
* **Yield Time** replaces Speed: how long the cuts hold, from 10 ms (they breathe with
  every hit) to 3 s, and at the top (**∞**) no envelope at all: a steady EQ drawn from
  the long-run balance of the mix. Projects saved with Speed keep their release.
* **Lane patterns:** the lanes' **Shapes** menu (also a right-click in the lane) grows
  from ten curves to thirty-one patterns in five groups: Basic; Rhythm (16th and trance
  gates, tresillo, son clave 3-2, five in sixteen, backbeat and swing accents); Movement
  (a sidechain pump, decays per beat and per 8th, stairs, a bouncing ball, ping-pong);
  Builds (a 4-bar riser, a build in the 4th bar, a 2-bar swell, a breath); and Random
  (smooth, a 4-bar drift that comes home, sparkle). A pattern written for two or four
  bars sets the lane to that length.

### Finger drumming: pads, recording, note repeat

* **Pads tab** on the drums' Voices panel. Six pads to click or tap (nearer the top is
  harder), and on a pad controller one note per drum, on the **Pads on** channel (10 by
  default): C1 upwards, as most controllers and drum racks start, each drum's note
  changeable. Those notes play the drums at once, in time to the sample, and go out as
  MIDI like the pattern's hits. Other notes, and other channels, still feed the arps.
* **Rec:** while the song plays, every hit is added to its drum's loop with its own
  velocity and timing, measured against the groove (swing included). The pattern
  doesn't play a step a second time right after you played it. A take is one Undo step.
  **Played** shows how many hits each drum has, and clears them.
* **Quantize:** how far those hits are pulled onto the grid when they play back, from
  0 % (as played) to 100 % (on the step). What you played is kept, so you can change it
  later.
* **Repeat:** a held pad rolls at 1/8 to 1/32, straight or triplet, on the grid while the
  song plays (from the press when stopped). Pressure (aftertouch) sets how hard.
  Recorded, the faster rates become a roll on the step.
* The pad setup (channel, notes, Rec, Repeat) stays with your rig, not in presets;
  what you played travels with the song, its scenes and presets.

### The Vintage voice, Yield, and the 808's own metal

* **Vintage**, a new sound for any part (first in the sound menu; the **Voice** button
  beside a part's sound opens its panel): two oscillators with continuous wave shapes
  (sine to triangle to saw to square), pulse width and PWM, sync, a sub (square or
  sine), noise, up to three unison voices, and the drift and slop of old hardware
  (Vintage). Filter and amp envelopes of their own, key tracking, drive, a high-pass,
  vibrato, mono with glide, and the Juno-style **ensemble**: I, II and I+II, two
  bucket-brigade taps swept in opposite directions with the clock's own darkening.
* **Eight analog filter modes** to choose from: the transistor ladder, the OTA, the
  SEM's low-, band- and high-pass, plus the **diode ladder** (the squelchy, unbalanced one of acid lines),
  and the **Korg-35** low- and high-pass (the screaming Sallen-Key of the MS-20).
  All are zero-delay-feedback models with their non-linearities in the loop, so
  they self-oscillate in tune and growl when driven.
* **18 patches** to start from (basses, leads, pads, brass, keys, wind), all matched
  in loudness.
* **Yield**, on the mixer: every channel (the kit, the arps, the chords, Rings) can
  make room for the others. A sixteen-band dynamic EQ on each channel listens to the
  sum of all the *other* channels and pulls a band down where they outweigh it, so
  the bass steps out of the kick's way for the length of the hit and the pad clears
  the lead's frequencies, while whatever dominates a band keeps it. Yield sets how
  much each channel gives way (0: it stands its ground); Depth and Time are shared.
  Bars under each knob show the cuts. No latency; off until you turn it up.
* **808 hats** on the machine's own six square oscillators (205-800 Hz), band-passed
  around 7 kHz into its lopsided VCA. Denser and more metallic, without aliasing.

The filters and the ensemble are written from published analyses, not ported code:
Huovilainen's and D'Angelo & Valimaki's ladder papers, Zavalishin's *The Art of VA
Filter Design* (zero-delay feedback, the diode ladder), Pirkle's Korg-35 analysis,
and the measured Juno-60 chorus timings. The 808 oscillator frequencies are from
Werner, Abel & Smith, "The TR-808 cymbal: a physically-informed, circuit-bendable,
digital model" (ICMC 2014). Yield's bells are Andrew Simper's state-variable filter.

### Three LFOs

* **LFO 1-3**, tabs beside the four lanes: Sine, Triangle, Ramp up, Ramp down, Square,
  Random and Smooth random. **Synced** (1/16 to 16 bars, with triplets and dotted
  values) or **Free** (0.02 to 20 Hz, counted from the song's start, so a song plays
  the same every time). They swing either side of the knob they move, and the panel
  draws the next four bars of the wave with the playhead.
* **Deja vu** and **Length** (the random waves), as on Marbles: at 0 every value is
  new; towards the middle values come back more and more often; at the middle a loop
  of 1-16 values repeats exactly; past it the loop plays out of order.
* They reach everything a lane reaches: drag "Drag to a knob" onto any knob (or
  right-click a knob: "Modulate with LFO"), or pick targets in the routing. That
  includes every drum's own sound (Tune, Decay, Body...), which the lanes reach too.
  On the sounds (filters, levels, sends) an LFO moves smoothly, also inside big host
  buffers; on the pattern it acts per 16th. LFOs can move the macros; macros don't
  move macros.

### Better-sounding kits and synths, Comp, lanes on the macros, a cleaner layout

* **Every drum kit revoiced and balanced.** Measured every kit drum (spectral balance,
  decay, pitch, K-weighted loudness) and fixed what stood out: the hats now carry
  their energy at 6-10 kHz (they were dull and clanky, at 3-4 kHz), snares have
  body instead of hiss, kicks have an attack you hear on laptop speakers, the 808s a
  little grit, and the sine "boops" became 909-style toms, rims and woodblocks.
  Every drum sits at a fixed distance from its kick (snare level with it, hats 9 LU
  under, open hats 7.5): before, open hats could be louder than the kick. Every kick
  is equally loud, so kits swap without a jump.
* **Synths:** Dark Pad, Phase Pad and Fold Drone sang an octave (and a fifth) away
  from their notes, which smeared chords; Chip Arp arpeggiated a major triad against
  minor chords; Ring Bell had nothing near its note. Fixed, and tested.
* **Headroom:** the synths played 5-18 dB over the drums and the mix sat on the
  output's soft clipper. The synth channels now have headroom: a bass line sits
  level with the kick, the chords a little under it, and the presets play clean.
* **Comp** (chords page): the chords improvise how they are played, as a keyboard
  player comps: grace notes slid into the top note, the upper notes struck again in
  short answers while the bass holds. With Held, they answer the drums lit under
  Rhythm (the cues), and now and then an offbeat of their own; with Stabs, grace notes
  into the stabs. 0 plays exactly as set.
* **Lanes reach the macros:** drop a lane on Busy, Loose, Wild, a macro (M1-M8), or
  any knob at all; right-click a macro for "Modulate with lane". Routes to every
  knob show rings. Macros never move macros.
* **One home per control:** levels and sends live on the Mixer only (they were also
  on the Sound panels, the Kit panel and the Rings page), so the Sound panels are two
  tidy rows of eight. The drum tab "Play" is now **Feel** and the top bar's "Sound"
  switch **Built-in**, so "Play" means one thing. The routing target menu is grouped
  by part (Big knobs and macros, Pattern and groove, each drum, each arp, Chords,
  Kit, effects) instead of 600 entries, and lists each knob once (about 70 were in
  it twice).

### Chords by feeling, all in minor

* The progressions to start from (on the Chords page and the chart) are now **all minor** and
  sorted by **feeling** first: Longing, Grief, Nostalgia, Hope, Resigned, Dread, Weightless
  and Defiant. Click one and the help line says what makes it work. The styles (Jazz,
  Neo-soul, Trap...) are below them, in minor too.
* **The tension row**, the red row on top of the map in Progression: chords that want to
  move on. Over the minor chords, the seventh that pulls a fifth down (G7 in C minor, the
  V7 that aches for home); on the second note, the half-diminished; over the major
  chords, their minor (the uncanny one).
* **Press a chord** and the help line says what it is and does in your key ("iv, sinks: the
  sigh before home or V7"). The rings now show where to go next from every chord.
* The map can still be set to Major to build your own.

### More chord styles

* The chart's style browser got more styles (since rewritten in minor, see above): Jazz, Neo-soul,
  Lo-fi, Trap, Jungle, House, Melancholic and Ethereal grew, and **Gospel, R&B, Afro
  (afrobeats and amapiano), Synthwave, Cinematic (Lydian and Dorian colour, the
  Phrygian bII, the tritone), Bossa, Dream pop, Dub and Boom bap** are new. Every one
  lands on the map in any key (tested in all 24). The list scrolls (wheel, or drag).

### Takes, bolder chords, and triggers before or after the mute

* **Dice offers four takes:** Dice still rolls at once, and opens a bar by the button:
  four takes on that section to switch between while it plays, how far they go
  (**Near .. Far**), **New** for four more, **Use** to keep the one you hear, **Back**
  to return to what you had.
* **Arp and stab triggers before or after the mute** (on each arp page, by Step on,
  and by the chords' stab drums), **Muted drums**: *Still count* (as before) the arp
  steps on its drums even while they're muted or another part is soloed; *Don't count*
  a silent drum stops stepping it.
* **Bolder chord suggestions:** next to the style's usual next chords (rings), up to
  three bolder ones that still share notes (dashed, with a spark). A slot's
  right-click menu can **fit the neighbours to it** (the chords either side move to
  the nearby chord with the most notes in common).
* **Busy, Loose and Wild show what they move:** blue rings on those knobs in Edit.
* **The playheads line up with what you hear** (they allow for the audio latency).
* A knob's name can be dragged too: a bigger target, for touch above all.
* `docs/BETA-TEST.md`: a ready protocol for a small test with the Creativity Support Index.

### Ownership, A/B, and a sturdier core

* **Lock a drum** (the padlock by its name on the drums page): it keeps the groove it
  plays now, whatever the map, Fill and Chaos do; click its row in the timeline to
  change its steps. Unlock and it follows the map again.
* **A/B** (next to the scenes): two versions of everything musical; switch to compare.
* **Knobs**: double-click resets to the default, Shift-drag for fine control.
* **The harmony map draws the progression** as a path, from a dot where it starts.
* **Colours**: the six drums now each have their own colour; quieter text is easier to read.
* Under the hood: the audio thread no longer builds parameter names (no allocation
  there), golden tests pin the grooves, and `CLAUDE.md` holds the architecture rules.
  The audit against the UX and engineering checklist, with sources and the open items,
  is in `docs/UX-ENGINEERING-AUDIT.md`.

### Styles on the chord chart, back to the 1, a clearer map and Circles

* **Styles on the chart:** pick a style (Jazz, Neo-soul, Lo-fi, Trap, Jungle, House,
  Melancholic, Ethereal: slow major sevenths and ninths after Harold Budd and Eno)
  and click one of its progressions: it goes into the progression, in your key (and in
  minor), and plays through once while stopped. The map then rings
  the chords that style tends to go to next, from the chord you last heard or placed.
* **Back to the 1:** the progression's Reset. *Hold to the bar* (the default) lets
  the last chord ring on to the next bar line, so a 9-beat progression comes back on
  the 1 (shown as "hold" in the strip); *Restart every 1 / 2 / 4 / 8 bars* starts it
  again from its first chord, like a reset into a sequencer; *Loop as it is* lets an
  odd length drift.
* **Drag chords** in the progression strip to move them.
* **The map, clearer:** the grooves it is made of are named on it (Boom bap, House,
  Jungle, Trap...), the four directions sit around it, and hovering shows a card with
  the groove there and its first bar, before you move. Switching between Map and
  Circles no longer loses the map's picture.
* **Circles, reworked:** the rings set and clear steps; the page beside them lists
  every ring unrolled (click one to edit it), with **Steps** as chips (5 6 8 12 16 24
  32, any other length from the box beside them), **Rate** as chips (/1 .. /8), a
  **step lane** to draw velocity, chance, nudge or repeats as bars, **Euclid hits**
  (+ / -), Shift, Reverse, Random, Clear and From map. The drums' Length menus list
  the common lengths first too.

### Circles, a chord timeline, a tidier chords page

* **Circles** (Pattern mode, at the top of the drums' map panel and on the Play page),
  after the Patterning app: the drums as rings of steps, the kick outermost. Each ring
  is as long as its drum's Length (so rings of 16, 12 and 5 steps drift against each
  other) and runs at its clock divider's rate. Click a step to set or clear it; drag a
  set step up or down to change, by the edit mode: its **velocity**, its **chance**,
  its **nudge** (up to half a step early or late) or its **repeats** (1 to 4 hits across
  the step). **Edit circles** opens the rings big, with each ring's Steps and Rate,
  **Euclid** (hits spread evenly) and **Rotate**, Shift left / right, Reverse, Random,
  Clear, and **From map** / **All from map** to start from the groove the map plays
  (switching to Circles the first time does this for you). Probability, mutes, Swing
  and Humanize still apply. The rings are saved with songs, presets, scenes and undo.
* **Chord progressions in quarter notes:** up to 16 slots, each lasting its own
  number of quarter notes (1/4 to 4 bars). The strip under the map is a little
  timeline: drag a slot's right edge to make it longer or shorter, right-click it for
  its length, Duplicate or Remove. A chord you add lasts the chord length.
* **The chords page, regrouped:** the top row shows only what the mode uses (Wander,
  chord length, phrase, Catch for Wander; the chord length for Progression); the
  map and the progression on the left; **Rhythm** (Held's Push and Re-strike, or
  Stabs' drums, Every, Stab % and gate, as Play is set) and **Voicing** on the right;
  the MIDI out along the bottom.
* **No lost notes when you click chords quickly:** a chord started while the last one
  still rang could steal its own just-started notes. The synths now steal released
  notes first, and have 16 voices.

### A new synth engine

Every synth sound is rebuilt on a new engine. The voices run at twice the host's
sample rate and are decimated once per synth, so filter drive, sync, FM and phase
distortion stay clean instead of folding back as grit.

* **Analog:** two oscillators that morph sine, triangle, saw and square (the
  variable-shape oscillator of Mutable Instruments Plaits, band-limited, with a
  band-limited hard sync), up to three stacked and detuned, a sub, noise and PWM,
  into one of three filter models: a transistor **Ladder** (fat, squelchy, rings in
  tune at full resonance), an **OTA** 4-pole (the rounder filter of the classic
  polysynths) and a 12 dB **SEM** state-variable filter (low-, band-, high-pass or
  notch; open and vocal). All three saturate inside, like the circuits. The
  envelopes charge and fall like analog ones. Each voice has its own small
  tolerances (cutoff, tuning, envelope times), and the oscillators drift slowly.
* **FM**, after the Digitone's FM Tone engine: four operators (C, A, B1, B2), eight
  algorithms, each with two outputs (X and Y) and a Mix between them, frequency
  ratios in the Digitone's steps, Harmonics, Detune, Feedback on the top operator,
  and an attack / decay / end envelope each for A and the B pair. Harder notes
  modulate harder, high notes more gently; Cutoff is the brightness, Resonance
  adds feedback, Env scales the modulators' decay.
* **TRIO, LOFI, PHASE** (from Felucca), the organs, the formant voices, the plucked
  strings and the singing bowl now run oversampled too; TRIO goes through the SEM
  filter.
* **Every sound re-voiced** on these engines: the acid bass on the ladder, the pads
  and brass on the OTA, the e-pianos as an FM bark with a 14:1 tine, and so on.
  Every sound is measured to the same loudness.
* **Six new sounds:** PWM Pad, Mono Bass (three oscillators through the ladder), SEM
  Pad (band-pass, singing), FM Pluck, FM Pad, FM Choir.
* **Tone:** eight more knobs per synth, under the others on the Sound panel. What
  they do follows the sound's engine: on the analog sounds Wave, Osc 2, Detune,
  Sub, Noise, PWM, Drive and Analog (drift); on FM Ratio A, Ratio B, Harm, Detune,
  Feedback, Mix, Level A and Level B; the organs get drawbars, TRIO its oscillator
  set, intervals and pulse width, LOFI its chip, wave, crush, sweep and arpeggio,
  PHASE its waves, depth, fold and ring. At 50% a sound is as designed
  (double-click a knob to go back). **Filter** swaps the sound's filter for any of
  the models, and **FM algorithm** picks one of the eight. All of them are
  automatable from the host.

### The Beads reverb

* Beads' **Reverb** knob is now the module's own reverb on the grains (ported
  from Mutable Instruments' code): more is both wetter and longer, up to about
  12 seconds, modulated and wide. Darker on the tape media.
* The same reverb is the main reverb (the plate is gone). Size sets the
  length; Beads' **Quality** sets its colour, as on the module.
* Beads' **Pitch** knob steps through musical intervals: unison, fourths,
  fifths, octaves, and octave + fourth / fifth, up to two octaves either way.

### A new drum engine

Every drum is now one of 15 engines, and all kits are rebuilt on them:

* **Kicks:** Analog (a pinged resonator with attack FM and self-FM, after the
  808), Synth (a dirty sine with a click and FM, after the 909), Acoustic.
* **Snares:** Analog (five resonant modes plus snappy noise), Synth (two
  coupled oscillators and filtered noise), Acoustic (heads and wires), Crack
  (a noise burst into a short string, Karplus-Strong, as in the Perkons), Clap.
* **Metal:** 808 Hat (six square oscillators), 909 Hat (ring-modulated pairs),
  Cymbal (four feedback combs).
* **Percussion:** Tom, Cowbell, Shaker, Bell.

On a drum's **Sound** tab, **Engine** swaps the kit's drum for any of them, and
each drum has its own **Filter** (low-, band- or high-pass) and **Cutoff**, as on
the Perkons. Tune, Decay, Tone, Punch and Noise drive the engine's controls;
soft hits are darker on every engine.

The Analog and Synth kicks and snares and the hats are ported from Mutable
Instruments Plaits (MIT, Copyright 2016 Emilie Gillet). 7DeadlySnares (closed
source) and the Perkons inspired the choice of engines, not code.

### Also new

* A new instance starts in a random key on the Chords page; an opened song or a
  preset keeps its own.
* **Octave** on each synth's sound panel: moves the built-in sound up or down
  (-3 .. +3 octaves); the MIDI it sends is unchanged.
* **Beads** has its own plugin output (with Separate outputs on; the eighth bus).

### Building a chord progression

* **Played by: Progression.** The chords you keep, in order, in eight slots (the strip
  under the map), one per Chord length, looping. The map shows each chord's slot numbers.
* **Listen first:** click and hold chords on the map to hear them, as long as you hold
  (at least about a second), as many as you like. Nothing is kept until you say so:
  the last one you heard is the candidate (ringed in amber).
* **Keep it:** double-click the chord, drag it onto a slot, or press **Add** (on the
  chart). Click a slot to select it (you hear it): Add or a double-click then replaces
  it. Right-click a slot to remove it.
* **Chart:** the Chart button (Play and Chords pages) opens the chord chart: the map
  and the progression big, with Key, mode, Played by, Chord length, Held / Stabs and
  Voicing beside them. Opening it sets Played by to Progression.
* **Use walk:** in Wander, the strip shows the walk you are hearing. When you like it
  (Catch it first to keep it looping), Use walk turns it into a progression you can
  change chord by chord.
* In Wander, a click on the map while stopped also lets you hear the chord.
* Push, Re-strike, Stabs, Chance, voicings and arps following the chords all work on
  a progression too; it is saved with the song, presets and scenes. (Trying chords
  plays the built-in Chords sound, not the MIDI out.)

### A new look

* A calmer, quieter design: Inter as the typeface, a warm near-black palette with
  panels and controls a step above it, hairline edges, thin knob arcs with soft caps,
  and active buttons tinted in their own colour instead of solid blocks.
* The rhythm map is a topographic map now: a smoothed density field from deep slate
  (sparse) to warm umber (dense), with contour lines.
* Small fixes: values show on every big knob of the FX page, the mixer's sends are
  labelled once per row, routing amounts read clearly.

### Clock dividers, stab and held rhythm, more Body

* **Clock divider per drum** (Pattern tab, next to each Length: /1 .. /8): the drum
  plays only on every Nth 16th and walks through its pattern, Length and hand edits
  that many times slower. /2 is a half-time hat, /3 a hat in threes against the
  fours.
* **Chord stabs:** **Every** (every hit, or every 2nd, 3rd, 4th, 6th, 8th hit of the
  stab drums, counted from each bar) and **Stab %** (the chance of each stab).
* **Held chords:** **Push**: the chords change on the 1, or early (a 16th, an 8th
  or a beat ahead, anticipating the bar) or late (laid back: a 16th, an 8th or a beat). **Re-strike**: the
  chord plays again on a pulse (every 8th, dotted 8th, beat, dotted beat, half bar or
  bar, from its own pushed start), each strike rolling Chance anew.
* **Body on the synths:** a material (Wood, the default: an instrument's body;
  Box; Shell; Metal; Glass; Tube), **B.Tune** and **B.Decay**. Drums get Wood and
  Glass too.

### Mixer, a delay of its own, pre-fader Beads sends

* **Mixer** (the button next to Rings): a strip per channel, Kit, Arp 1-3,
  Chords, Rings and Beads, then the Delay and Reverb returns. Each has its level,
  Mute and Solo (the returns: Mute; they stay on when you solo, so a soloed part
  keeps its echoes and reverb) and its sends to the Reverb, the Delay and Beads.
  Rings, Beads, Delay and Reverb now each have their own level and mute.
* **Pre** on a Beads send: Beads hears the channel before its fader and mute. Mute
  an arp and keep only its grains. A muted arp or chord part keeps playing
  inside (for Rings and pre-fader sends); its sound is silent and it sends no MIDI.
* **The delay is its own effect** (FX / Beads page): **Tape** (a worn tape echo:
  wow, flutter, darker and softly saturated repeats, a little hiss), **BBD** (an
  analog bucket-brigade chip: longer times run its clock slower, so long echoes
  get darker and grainier; a slow modulation; it can be pushed close to runaway)
  or **Clean**; **Age** (how worn), **Ping-pong**, and on the Mixer its return
  level, mute, and sends **into the Reverb** and **into Beads**.
* The order is fixed so nothing feeds back on itself: the parts and Rings feed
  the Delay, the Delay feeds Beads, and all of them feed the Reverb.
* **Separate outputs:** the old FX output is now **Reverb**, and the Delay has its
  own output (the tenth bus).
* The synths' level is now applied after their inserts (ensemble, grit), as on a
  mixing desk.

### Rings, chord Chance and voicings, one reverb, a new Body, gentler Dirt

* **Rings** (the **Rings** button under the parts): Mutable Instruments' resonator,
  the module's own code. Every note of the part it is **Played by** (an arp or
  the chords) strums it at that note's pitch, so it always plays in the song's
  key; a chord rolls over a few milliseconds. Model (Modal, Sympathetic strings,
  String, FM voice, Sympathetic (chords) on the song's key, String + reverb),
  Polyphony 1 / 2 / 4, Octave, Structure, Brightness, Damping, Position, and
  **Exciter**: its own pluck, the drums (tuned percussion), or both. Level, sends
  to the reverb and the delay, and **Into Beads** (grains of the resonance). With
  Separate outputs on, it has its own plugin output (the ninth bus). Like the
  module it runs at 48 kHz, resampled to your project's rate.
* **Chords: Chance** gives each note of a chord its own chance to sound, rolled
  every time a chord starts (if every note misses, the lowest plays). Five more
  **voicings**: Drop 2, Open (wide, root underneath), Rootless (neo-soul keys),
  Shell (root, third, seventh and the top colour) and Upper + bass (root and
  fifth under the colour notes).
* **One reverb:** the plate is gone; the reverb is Beads'. As on the module,
  Beads' **Quality** colours it (and Beads' own reverb): Digital is the
  cleanest, the other media darker and longer; on Clean tape it runs as the
  module's 32 kHz does, longer still; its 16-bit memory clips when driven hard.
* **Body, rebuilt:** eight resonant modes instead of a comb, with a **Body type**
  per drum: **Shell** (a drum's membrane and wooden shell), **Box** (a cajon-like
  box: a low air thump under dull panels), **Metal** (a struck plate) and **Tube**
  (a tuned pipe, close to the old Body). Higher modes fade first; every hit moves
  the modes a little (Alive); and the bodies ring a little with the rest of the
  kit, like a snare buzzing to the kick.
* **Dirt, gentler:** Tape and Drive blend in with the amount instead of being
  fully on from a third of the knob, Tape keeps the lows clean, and both
  saturators are anti-aliased (far less harsh fizz on hats and bright synths).
  Crunch comes in more gradually.
* **MIDI out vs. sound:** each part's MIDI out row now reads *MIDI ch* and
  *Shift* (moves only the MIDI you send), and the synth's *Sound ... oct* only
  moves the built-in sound. The chords' Octave moves both.
* Scenes and lane / macro routings are now also saved by parameter name, so an
  update that adds parameters keeps them.

### Drawing steps by hand

Click a drum step in the timeline (at the bottom of the Play page) to change it: a
hit becomes a rest (shown with a cross) and an empty step becomes a hit (shown with
a ring). Click again to flip it back, drag along a row to draw several steps, and
right-click a step to give it back to the generator. Edits sit in the drum's own
loop (its Length), are saved with the song, presets and scenes, and win over the
map, Fill, Busy, Wild, Linear and the trig condition. A hit you draw still goes
through the drum's Probability and Mute; a rest you draw is always a rest.

### Felucca engines and Beads

* **TRIO** (three oscillators, ring modulation, hard sync, combined waves, a
  multimode filter): Trio Bass, Trio Sync, Ring Bell, Chip Choir, Trio Arp.
* **LOFI** (a chip voice: pulse, triangle, saw, noise and a 16-table wave RAM,
  bit depth, sample hold, pitch sweep, arpeggio): Chip Lead, Chip Bass, Chip
  Arp, Wave Vox.
* **FM** sounds: FM Rhodes, DX Bass, FM Bells, FM Marimba, FM Brass, FM Glass (now
  on the four-operator engine, see "A new synth engine").
* **Beads** (FX / Beads page): a granular processor that records the synths
  (an Input amount per synth) and plays grains of the last four seconds.
  The drums are its gates: pick which drums start grains, and Density divides
  their hits (left of noon) or lets each through by chance (right of noon).
  With no drum picked it runs on Beads' own clock. Time, Size (backwards below
  a third), Pitch and Shape each have a Random amount; Musical snaps random
  pitch to octaves, fifths and fourths. Feedback, Freeze, four media (digital,
  vintage digital, clean tape, dirty tape), Level and Reverb.
* Presets: Bead Rhodes, Chip Ritual.

Credits: TRIO and LOFI are ported from Felucca-Engines (MIT, Copyright (C) 2026
Leo Kuroshita, Hügelton Instruments); Beads is ported from Mutable Instruments'
eurorack code (MIT, Copyright 2017 Emilie Gillet).

### Modelled acoustic drums

* **Acoustic kit:** kick, snare and toms built as struck drum heads: a handful
  of modes (the upper ones quieter and shorter), a pitch that sags as the hit
  dies away, a resonant head tuned against the batter head, a shell ring, and
  snare wires that buzz for as long as the bottom head moves. Soft hits are
  duller, not just quieter.
* The Breakbeat, Jungle and Dusty Soul kits get the same heads and wires under
  their kicks and snares.
* On a drum's Sound tab, Punch sets how far the pitch sags, Noise the wires,
  and Body rings at the head's pitch.

* **Modelled cymbals** on the Acoustic kit's hats: strike noise into four long
  feedback combs at low, unrelated pitches, behind filters that open with the
  hit and close as it fades. The closed hat chokes the open one.
* **Phase distortion synth** (Casio CZ-style): five sounds, Phase Bass, Reso
  Lead, Phase Pad, Phase Keys and Fold Drone. Their Cutoff knob and filter
  envelope bend the wave instead of only filtering it.

The drum and cymbal models follow Punk Labs' **OneTrick URCHIN** (GPL-3.0-or-later,
Copyright (c) 2023 Punk Labs LLC); the cymbal's comb pitches and filter ranges are
taken from it. The phase-distortion waves and fold are ported from the PHASE engine
of **Felucca-Engines** (MIT, Copyright (C) 2026 Leo Kuroshita, Hügelton
Instruments). Because of the URCHIN-derived parts, Gristo as a whole is under
GPL-3.0-or-later.

### Drum sound pages, Body, any-parameter modulation

* **A sound page per drum:** in Edit, pick a drum on the left and open the
  **Sound** tab: Tune, Decay, Tone, Punch, Noise, Drive, Pan, and **Body**, a
  resonant body the drum excites (with Body Tune, Body Decay and a Body type)
  for the ring and air of a real drum.
* **Body on the synths:** a small resonant wooden body around any sound.
* **Plays** (trig condition, per drum): every bar, 1st or 2nd of 2 bars, 1st
  or 4th of 4 bars.
* **Lanes and macros reach every parameter:** right-click any knob, or pick it
  in a routing slot. (MIDI notes, channels and Out Shift are left out.) Knobs
  the engine has its own target for still show rings; the others don't.
* **Printable controller sheets:** docs/Gristo-controller-overlays.pdf.

### Controllers, and sounds for hybrid styles

* **MIDI controllers:** right-click any control for **MIDI learn**, or load a
  layout from the **MIDI** button: two Launch Control XLs (one for the drums,
  one for arps, harmony and sound) and the APC40 (its grid plays the harmony
  map). See [docs/CONTROLLERS.md](docs/CONTROLLERS.md).
* **New sounds:** 808 Bass (drops onto its note, slides when notes overlap),
  Monk Choir and Vox Pad (formant voices whose vowel slowly moves), Singing
  Bowl, Nylon Guitar and Koto (plucked strings). Kits **Temple** (frame drum,
  wood fish, rattle, bell, bowl, gong) and **Dusty Soul**.
* **Shimmer** (Master / FX): the reverb feeds itself an octave up.
* **Arp scales:** Insen, Hirajoshi, Phrygian dominant.
* **Presets** that cross styles: Jungle Monastery, Liquid Soul, Trap Sutra,
  Dust Hymn, Bowl Drift, Indie Soul Tape, Slow Jam 808, Chant Break.

### Gristo 3: play it, don't program it

The plugin opens on the **Play** screen:

* **Two pads.** The rhythm map on the left, the harmony map on the right.
  Drag either and it plays.
* **Five big knobs**, each moving a family of settings that belong together:
  **Busy** (how much the drums play, with ratchets at the top), **Loose**
  (shuffle, humanize and flam), **Wild** (how much the pattern changes by
  itself), **Dirt** (grit, see below) and **Space** (reverb and delay for
  everything). They act on top of the detailed settings, which stay as the
  balance between the parts.
* **Mutate** nudges everything that isn't set to Keep, by the amount next to
  the knobs: a variation at 20 %, all new at 100 %. Undo goes back.
* **Scene morph:** drag sideways on a stored scene to blend towards it.
* **Edit** (top right) shows the detailed page of the part selected on the
  left, with the lanes, macros and routing. Nothing was removed; it's one
  click away instead of on the main screen.

**Harmony:** Wander (how far it walks), chord length, phrase length, Catch,
and *Played by Keys*: the white keys from C1 play the seven chords around
home, the next octave one row richer.

**Dirt** is one amount with three kinds of grit: **Tape** (saturation that
leaves the lows below ~100 Hz clean, wow and flutter, soft highs, hiss that
comes and goes with the music), **Crunch**
(an old sampler's low sample rate and coarse converters) and **Drive**
(overdriven channels into a compressor that pumps). **Alive** (Master / FX
page) is how much nothing repeats exactly: oscillators and filters drift,
drum hits differ, parts move a little in the stereo field.

Presets and projects from before Gristo 3 don't load in it.

### Gristo 2

The window is now one landscape layout (1280 wide, the same on desktop and
tablet): a **part strip** on the left (six drums, three arps, chords; select,
mute, solo and level for each, plus Master / FX), the selected part's **page**
in the middle, and a **timeline** at the bottom that shows what every part
plays and holds the modulation lanes.

* **Scenes:** eight snapshots of the whole patch. Click an empty one to store, a
  stored one to recall (on the bar line while playing), right-click to store
  again or clear. **Chain** steps through them every 1-16 bars. MIDI channel 16, C1-G1, recalls them from a keyboard or clip.
* **Macros:** eight knobs that each move up to four parameters. Right-click
  (long-press on a tablet) any knob: *Control with macro* or *Modulate with
  lane*. Right-click a macro for MIDI learn.
* **Dice / Keep:** randomise a section (pattern, groove, kit, an arp, the
  chords, a sound) or everything; Keep locks a section. **Undo / Redo** cover
  every edit.
* **Lanes** can be drawn or run as tempo-synced LFOs (sine, triangle, ramps,
  square, random; 1/8 note to 8 bars).
* **Drums:** the grid has two tabs. *Pattern*: Fill, Probability, **Ratchet**
  (a hit becomes two or three quick ones) and **Length** (a drum loops after
  1-32 steps: polymeter). *Play*: Humanize, Dynamics, **Swing** (how much of
  the shuffle this drum follows), velocity, note, channel and **Sample** (your
  own WAV / AIFF / FLAC one-shot instead of the kit's sound; kept in
  `Documents/Gristo/Samples`).
* **Arps:** *Step on* every hit or every 2nd, 3rd, 4th, 6th, 8th trigger hit.
* **Chords:** **Voicing** (close; Smooth: every chord in one octave so
  notes move as little as possible; Smooth + bass; Drop 2; Open; Rootless;
  Shell; Upper + bass), **Strum** (ms between notes; up, down or alternating)
  and **Chance** (per note).
* **Sound:** each synth has **Duck** (pumps with the kick). **Separate
  outputs** (Master / FX page) gives Kit, Arp 1-3, Chords, Reverb, Beads, Rings
  and Delay their own plugin outputs, and each drum too (Kick, Snare, Hihat 1-2,
  Perc 1-2: clean, without the kit's Tone filter, Drive and grit, ready for your own
  processing). Kit still carries all the
  drums, so use either Kit or the single drums. In Ableton: an audio track with
  *Audio From* set to Gristo's track, the output in the menu below it, Monitor In.
* **MIDI to the DAW:** drag the handles in the timeline bar onto a track to
  drop 1-8 bars of the selected part or of everything as a MIDI clip.

See [docs/DESIGN.md](docs/DESIGN.md) for how it works and
[docs/map.md](docs/map.md) for the current map.

## Download

Every push builds the plugin on Windows, macOS (universal: Apple Silicon and
Intel) and Linux with GitHub Actions. Open the repository's **Actions** tab,
pick the latest *Build plugin* run, and download the artifact for your system.

Install the VST3 by copying `Gristo.vst3` to:

| OS | Folder |
| --- | --- |
| Windows | `C:\Program Files\Common Files\VST3\` |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` (AU: `~/Library/Audio/Plug-Ins/Components/`) |
| Linux | `~/.vst3/` |

**macOS:** the build is not notarized, so remove the download quarantine once
after copying:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Gristo.vst3
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Gristo.component
```

**Windows:** SmartScreen may warn about the unsigned standalone `.exe`. The
VST3 loads in your DAW without a prompt.

## Android (tablet)

Every push also builds an Android app (`Gristo-Android-apk` in the Actions run,
arm64, for your own use).

1. Download and unzip the artifact on the tablet (or copy `Gristo.apk` over USB).
2. Open it and allow "install unknown apps" for your browser or file manager
   when Android asks. Later builds install over the old one (same signing key),
   so your presets stay.
3. Hold the tablet sideways. The top bar has the presets, the pages (**Beat**:
   map, pattern and voices; **Groove**: groove, output and the modulation
   lanes; **Arps**; **Chords**; **Sounds**), **Keys** (a keyboard strip, off by
   default: use the Chords page for chords on touch) and **Settings** (audio
   and MIDI devices; **Done** closes it). A USB MIDI keyboard is picked up
   automatically.
4. Modulation lanes: the **L1-L4** chips in the top bar reach every page. Drag
   one onto a knob, or tap the chip and then tap the knob (also works on the
   PC). Draw the curves on the Groove page.
5. Tap any control to see its help text at the top.

**Presets between tablet and PC:** on the tablet, presets are saved in
`Documents/Gristo/Presets`. You can copy them to the PC over USB, or use the
**Share** button next to Save (Quick Share, Gmail, Drive, ...) or the menu's
**Export...**. On the PC, use **Import...** or drop the `.gristo` files into
`Documents\Gristo\Presets`. To go the other way, use **Import...** on the
tablet. MIDI notes, channels and Out Shift aren't part of a preset, so each
device keeps its own routing.

How it's built: JUCE's CMake API doesn't target Android, so CI unpacks JUCE
8.0.4, runs Projucer on `android/Gristo.jucer` (the same sources as the
desktop build) and builds the generated project with Gradle and NDK 26.2.
`android/gristo-debug.keystore` is a throwaway signing key for personal
sideloading, not a secret.

## Build

Requirements: CMake ≥ 3.22, a C++17 compiler. JUCE 8 is fetched automatically,
or you can pass `-DGRISTO_JUCE_DIR=/path/to/JUCE`. On Linux you also need the
usual JUCE dependencies (`libasound2-dev libx11-dev libxrandr-dev
libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev`).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build          # core unit tests
```

Artefacts end up in `build/plugin/Gristo_artefacts/Release/` (VST3, AU on
macOS, Standalone).

Core only (no JUCE, fast):

```sh
cmake -S . -B build -DGRISTO_BUILD_PLUGIN=OFF && cmake --build build && ./build/tests/gristo_tests
```

## Using it in a DAW

* **Bitwig, Reaper, Cubase, Studio One:** load it as an instrument and route its
  MIDI out to your drum instrument, or just use the preview kit.
* **Ableton Live:** load it on a MIDI track. On the drum rack's track, set
  *MIDI From* to the Gristo track and choose "Gristo" as the source.
  * **Splitting drums and arps in Live (by note):** Live merges a plugin's
    MIDI output to channel 1, so Gristo keeps each part in its own note range
    instead. Drums default to the GM notes three octaves down (C-2 to A#-2), and
    each arp has an Out **Shift** (Arp 1: 0 from C1, Arp 2: +36 from C3, Arp 3:
    0 from C4, which lands between them; note names as Gristo shows them, with
    middle C = C3). The arp page shows the exact range,
    the setting to use and any overlap.
    1. Hold or clip the arps' chord on the Gristo track itself (its MIDI in).
    2. Make one MIDI track with *MIDI From* = the Gristo track / "Gristo", and
       put an Instrument Rack on it. Show the Key zone editor and add one chain
       per part:
       * **Drums:** key zone C-2 to B-2, a Pitch device at +36, then your Drum
         Rack (standard GM pads).
       * **Arp 1:** key zone as shown on the Arp 1 page, then the synth.
       * **Arp 2:** key zone as shown on the Arp 2 page, a Pitch device at -36
         (the opposite of its Shift), then the synth.
       * **Arp 3:** key zone as shown on the Arp 3 page, then the synth.

       For separate mixer tracks, use one listening track per part instead,
       each with an Instrument Rack holding just that part's chain.
    3. Turn *Kit* off once your instruments play.

    Hosts that keep MIDI channels (Bitwig, Reaper, Cubase) can split the parts
    by channel as well.
* **Logic:** use the AU instrument for now. An AU MIDI-FX build is on the
  roadmap.
* **No transport running?** Enable *Free Run* to audition at the internal
  tempo.

## Tools

```sh
# Render a groove to MIDI to audition settings in a DAW
./build/gristo_render --x 0.7 --y 0.6 --timing trip --shuffle 4 --humanize 0.4 --bars 8 --out groove.mid

# Retrain the map after adding patterns or .mid loops to data/corpus (needs numpy)
python3 tools/mapbuilder/build_map.py
```

## Credits and licensing notes

Gristo is inspired by Mutable Instruments **Grids** and Making Sound Machines
**Stolperbeats**, and is not affiliated with either. It contains none of their
code, map data, patterns or timing tables. The drum map is trained from the
original corpus in `data/corpus`.

The loops' Haze reverb, analogue echo, tape and filter are from **Wayward**, a plugin by
the same author (`sound/src/wayward`). Haze's tank and media are re-implemented from
Mutable Instruments **Beads** (MIT, Copyright 2014, 2017, 2018 Emilie Gillet).

The analog synth oscillator is ported from Mutable Instruments **Plaits**'
variable-shape oscillator (MIT, Copyright 2016 Emilie Gillet). The FM engine follows
the layout of Elektron's Digitone FM Tone (operators, algorithms, ratios); it
contains none of Elektron's code.

**Rings** is Mutable Instruments' own code (rings/dsp and its tables, MIT,
Copyright 2015 Emilie Gillet) with the parts of **stmlib** it needs (MIT,
Copyright 2012 Emilie Gillet), in `third_party/eurorack`, unchanged but for
a few portability lines (see the README there).

The typeface is **Inter** (Copyright the Inter Project Authors, SIL Open Font
License 1.1; `plugin/Resources/Inter-LICENSE.txt`), a Latin subset embedded in the
plugin.

JUCE is licensed under AGPLv3 or a commercial licence. Pick the one that fits
how you distribute Gristo before releasing binaries.
