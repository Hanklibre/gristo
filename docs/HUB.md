# Gristo as the hub (plan, December 2026)

The rig: a Digitone II, a Red Magic Astra (first model: one USB-C port, no headphone jack)
running Gristo DN, an APC40 mk1 and a Launch Control XL mk1, a mic. Gristo sequences; it
should also loop audio and tune a voice to the song's key.

## The Digitone is the audio interface

One USB cable: with USB CONFIG on USB AUDIO/MIDI the Digitone sends two channels and takes two
(manual, OS 1.12, 13.6 and 13.8). USB IN: MAIN puts Gristo's sound on the Digitone's own
outputs. USB OUT is one of: MAIN, one or two tracks, or EXT (the inputs). INT TO MAIN must be
ON: AUTO silences the Digitone's main out while USB audio streams.

The other way, an interface of its own on a hub, needs Android to run two USB audio devices
at once, which can't be counted on. Rejected.

* A mic needs a preamp: the inputs are line level (+18 dBu peak, 21 kohm).
* The two channels are the limit: a clean voice (EXT) and the synth (MAIN) don't fit at once.
* Risk: some Android devices fail with USB audio in and out at once
  ([oboe #2427](https://github.com/google/oboe/issues/2427)). Hence step 1, and the input
  that is off at every start: the audio callback also times the MIDI.
* Custom firmware (OS 1.11 only) has a test build that sends every track and the inputs as
  42 channels, not confirmed on hardware. Later, if at all.

## Steps

1. **Connection test** (built): Setup > Audio input. `LiveInput` in `sound/`.
2. **Looper** (built): the Loops page. `Looper` in `sound/`, after the Blooper: the input is
   always being recorded, so recording is a decision about what was already heard. Moved
   back by the measured delay (`loopLate`). A tempo change bends the loops instead of being
   locked out. Its mixer has Wayward's effects (`LoopReturns.h`).
   Still to come: saving the loops.
3. **Tuning** (built): `tuneNotes` in `core/` says which notes, `Tuner` in `sound/` goes
   there. It follows the chord sounding, not only the scale. Our own code: the open ones
   found are GPL.
4. **Controllers**: Digitone layouts for the APC40 and the Launch Control XL (today's have
   sound knobs the edition doesn't use), with the looper on the APC40's buttons and lights.

Steps 2 and 3 are shared code: the full Gristo has the Loops page too, made of its own
sound (it has no audio input, so no voice to tune).
