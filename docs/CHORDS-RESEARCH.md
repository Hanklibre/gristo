# Finding a progression by feel: why the chords may not gel, and what to change

Round of 23 Dec 2026. Prompted by: "making music is about finding a feeling and capturing
it"; the chord workflow "is not really working for me", and the workflow has to be fast
and seamless. This is a diagnosis plus options to try, not yet a change.

## 1. How Gristo finds chords now

- **The map** is a chain of thirds (… Dm F Am **C** Em G Bm …), rows add colour (triad,
  add9, 7th, 9th, 11th). Neighbours share two notes, so every step on it is smooth.
- **Wander** is a random walk on that map (`Chords::positionAt`): each chord moves *one
  column* most of the time (two now and then), with a pull back home, and the colour row
  drifts too. A new walk every phrase; **Catch** freezes the current phrase.
- **Progression** asks you to listen (hold a cell), choose (double-click / drag / Add),
  and place chords into slots; style chips give known progressions; rings suggest next
  chords; voicing defaults to Smooth Bass, folded into one octave.

## 2. What the research and practice say about finding a feeling

- **Feeling lives in the root movement and the lines, more than in the chord names.**
  Voice leading is "finding the melody in a chord progression" (Andrew Bird, quoted in
  [MusicRadar](https://musicradar.com/news/smoother-chord-progressions-voice-leading));
  songwriters often start from a melody or bass note and find chords under it
  ([Berklee Take Note](https://online.berklee.edu/takenote/8-tools-to-richer-chord-progressions/)).
  The craft is less finding unusual chords than how they're ordered, "like stringing
  together pearls on a string" ([Hooktheory interview](https://Hooktheory.com/images/controllers/press/pdfs/the-crazy-mind-interview.pdf)).
- **Mood first, theory later.** The tool producers keep coming back to, Scaler 3's
  Explore page, starts from genre and **mood (bright / dark / neutral)**, then colours
  the most compatible next chords and offers adventurous ones
  ([Sound On Sound](https://www.soundonsound.com/reviews/scaler-music-scaler-3),
  [MusicTech](https://musictech.com/reviews/plug-ins/scaler-3-review/),
  [Bedroom Producers Blog](https://bedroomproducersblog.com/2025/08/01/scaler-3-review/)).
  Gristo's rings and sparks already do the "compatible / bold" part
  ([ChordRipple, IUI 2016](https://www.eecs.harvard.edu/~kgajos/papers/2016/huang16chordripple.shtml):
  adventurous yet fitting suggestions led students to more novel progressions).
- **Sparks, not finished ideas.** In a four-week study of a music-variation tool, its
  value was "moments that sparked inspiration", not generated complete ideas
  ([arXiv 2509.25834](https://arxiv.org/html/2509.25834v1)); serendipity tools let you
  move between targeted search and chance ([LoopLens, arXiv 2603.08571](https://arxiv.org/html/2603.08571v1)).
  Spontaneity is easily lost when you have to step back and reflect
  ([Ford and Bryan-Kinns](https://ualresearchonline.arts.ac.uk/id/eprint/23198/1/Ford2022%20Identifying%20Engagement%20in%20Childrens%20Interaction.pdf)).
  The practical form of this in DAWs is retroactive capture (Ableton's Capture MIDI):
  you never have to have pressed Record.

## 3. Likely causes (ranked; to confirm by ear, see 4)

1. **The walk drifts, it never says anything.** One step on a chain of thirds is a root
   move of a third (C → Em, C → Am): the softest change there is. The moves that carry
   feeling (IV → V → I, ii → V, iv in a major key, ♭VI → ♭VII → I, I → V/vi pedal…) are
   root moves by a fourth, fifth or step, or borrowed chords, and the walk rarely makes
   them, never on purpose. And a new walk every phrase means no short loop repeats long
   enough to fall for.
2. **Capturing costs a decision at the wrong moment.** Catch keeps only the phrase
   playing now; Use walk, slots, double-click / drag / Add are four ways to keep a chord.
   By the time you have noticed you like something, it is often gone.
3. **The sound of the change.** Smooth Bass folds every chord into one octave, so the
   bass hardly moves; much of a progression's feeling is the bass line and the top
   note. The colour row drifting at random also changes the mood mid-loop.
4. **Theory-first surface.** The map asks you to think in chord names and positions,
   not in "darker / lifting / unresolved / home".
5. **Harmonic rhythm.** Changes land on a fixed grid (½, 1, 2 bars); loops that grab
   you often change chords early, late, or two in a bar.

## 4. A ten-minute listening test to find which one it is

Each pair changes one thing; say which side feels more like music to you.

| Test | A | B | If B wins |
| --- | --- | --- | --- |
| Root motion | Wander at 60 % | the same key, a style chip (e.g. Neo-soul, Melancholic) | cause 1 |
| Bass | voicing Smooth Bass | voicing Close (root in the bass) or Open | cause 3 |
| Rhythm | Chord length 1 bar | the same progression with Push on, or ½ bar | cause 5 |
| Capture | find a loop you like with Catch | play chords from a MIDI keyboard (Keys mode) | cause 2 / 4 |

## 5. Options

**A. Capture always (small, do first).** Gristo remembers the last 16 bars of chords,
whatever made them (Wander, a press on the map, MIDI keys, the Digitone's keys).
**Keep 4 / Keep 8** turn the last 4 or 8 bars into the progression, in place, still
playing. Catch and Use walk fold into it. One button, no arming, nothing lost. Same on
the Digitone screen.

**B. Wander that says something.** Replace the random walk with short loops (2–4
chords) built from the moves that carry feeling: functional cadences, the borrowed iv
and ♭VI / ♭VII, pedals, step-wise bass lines, drawn from the 97 style progressions.
A loop repeats (2–4 times) before it changes, so you can fall for it; Wander sets how
far the next loop strays. Colour stays put within a loop. Changes the grooves of the
chords on purpose (golden tests re-recorded).

**C. Mood dial instead of a map (bigger).** Two axes you feel rather than read:
*dark ↔ bright* and *still ↔ restless* (resolved vs suspended, how often it moves).
Under it, loops stream (as B), each one a tap away from **Keep**. The map stays for
editing a kept progression. On the Digitone screen this would replace the chord map
outright: smaller, faster, fits a tablet.

**D. Line first.** Hold a note (top or bass) on the map or a MIDI key; the map lights
only the chords that fit under / over it, and the voicing keeps that note. For when the
feeling starts as a melody or a bass line.

**Plus, for B–D:** voicing default **Smooth top, moving bass** (the bass plays the root
or a chosen inversion; the upper voices move smoothly), so the change is heard.

Recommendation: **A now** (cheap, helps whatever the cause), then run the test in 4,
and build **B** if cause 1 wins, **C** if you want to stop thinking in chords at all,
**D** if your ideas start as a melody or bass line.

## 6. Minor only, by feeling (27 Dec 2026)

The user's call: no major progressions, and progressions that move people, built on music
theory. What the library now draws on, and how firm each is:

- **A leaning note that resolves.** In Sloboda's 1991 study of strong reactions, tears went
  mostly with appoggiaturas, shivers with unprepared harmony
  ([abstract](https://scilit.com/publications/28754222606c17abaae30191e67bc59d)). In a minor
  key the strongest lean is the leading note, which only the borrowed **V7** has (and iio7
  before it, or I7 before iv). The map couldn't play these: hence the **tension row**.
- **Surprise inside something familiar.** Chords please most when a clear expectation is
  broken, or an unclear one is met ([Cheung et al. 2019](https://cms.mus.cam.ac.uk/publications/cheung-uncertainty-surprise/)).
  So: short loops with one chord out of place (bII, bvi, a V7 that lands on VI).
- **The lament bass**, i - VII - VI - V: tied to sorrow since the 17th century
  ([Lament bass](https://en.wikipedia.org/wiki/Lament_bass)); Caplin notes that not every use of it
  is a lament ([PDF](https://www.music.mcgill.ca/~caplin/lament-topic-and-formal.pdf)).
- **Two slow chords for loss.** Murphy (2014) finds film scores dwelling on two chords a third
  apart (in major) for sorrow. Weightless and Nostalgia use minor pairs a third apart: our
  adaptation, not his finding.
- The rest (Dorian IV as hope, the modal v as resignation, bvi as the uncanny) is common
  practice among composers, not measured. The names of the feelings are our reading of it.

In the code: `chordStyles()` (feelings first, each progression with its `why`), `kMoves`
(where chords lead in minor in any style, under the rings), `chordRole()` (what a chord is
and feels like, shown when you press it). A test holds the theory: all minor, V7 / iio7 /
I7 always go where they lean, whole four-bar phrases.
