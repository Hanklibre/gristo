# Gristo beta test: protocol

A small test with 3-5 producers, to see where Gristo helps creative work and where it
gets in the way. It uses the **Creativity Support Index** (CSI; Cherry & Latulipe,
ACM TOCHI 21(4), 2014), which scores six factors: Exploration, Expressiveness,
Immersion, Enjoyment, Results Worth Effort and Collaboration (leave Collaboration out
for solo sessions, as the paper allows). Use the questionnaire as published in the
paper: its twelve agreement statements (two per factor, each 0-10) and the fifteen
paired comparisons that weight the factors. The statements below are only reminders
of what each factor asks, not the official wording.

## Session (about 60 minutes each)

1. **Set-up (5 min).** Gristo in the participant's own DAW (Ableton on Windows) on
   their own machine. Record the screen and the audio, with consent.
2. **Warm-up (10 min).** No instructions beyond "make something you like". Note what
   they find without help.
3. **Three tasks (30 min), thinking aloud:**
   - A beat for a genre of their choice from an empty project; then lock the drum they
     like most and change the rest.
   - A four-chord progression in a style from the chart; make it their own (move,
     replace, lengths, fit the neighbours).
   - Use Dice's takes and A/B to choose between two versions of a section.
4. **Questionnaire (10 min).** The CSI (twelve statements, fifteen comparisons), then
   three open questions: *What surprised you? What got in your way? What would you
   miss if it were gone?*
5. **Debrief (5 min).**

## What to measure

- **Time to the first groove they keep** (initial learnability) and how many of the
  deeper features they find unprompted (lock, Circles, takes, styles, lanes).
- **Breakdowns**: every moment they are stuck for more than about 10 seconds, with
  where it happened.
- **The CSI score** (0-100) and the factor weights: which factors matter most to these
  users, and how Gristo scores on those.

## Reading the results

Compare the CSI against the same test on the next build, not against other tools.
Fix first what the most weighted factors and the breakdowns point to; the open
answers say why. Put the findings in `docs/UX-ENGINEERING-AUDIT.md`.
