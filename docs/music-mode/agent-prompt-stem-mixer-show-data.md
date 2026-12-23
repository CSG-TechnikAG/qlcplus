# Coding agent prompt: patterns, drop roles, hooks and better genre data for the light show analysis

> Copy everything below the line into a coding agent session that runs in the
> Stem Mixer repository (work on a copy or a fresh branch).
> Before that, copy the current `docs/music-mode/LIGHTSHOW-PACKAGE.md` and
> `MUSIC-MODE-API.md` from the QLC++ repository over
> `docs/LIGHTSHOW-PACKAGE.md` and `docs/qlc-music-api.md`. Sections 3.2.1 to
> 3.2.4 of the package document are the binding output spec.
>
> Written against Stem Mixer 4.11 (`CACHE_VERSION` 3).

---

## Goal

The light show analysis finds beats, sections and drops very well. QLC++ now
builds a different kind of show for every song, and needs four more things for
that. All of them stay **local**: no online lookup of any kind.

| # | New data | What the lights do with it |
|---|---|---|
| A | drop roles and section intensity | The first drop holds back, a fake drop breaks off, the final one gets everything |
| B | genre shares, calibrated mood, warmth | A rock classic gets concert light instead of a club show; warm songs get warm colours and real bulbs |
| C | hooks: repeating synth and vocal lines with their notes | Every note of the riff lights its own lamps |
| D | patterns: parts of the song that come back | The same music gets the same light |

Do them in this order. Each one is useful alone, so finish, test and show one
before you start the next. **C and D share their features**: design the
beat-synchronous features of C so that D can use them.

Everything is additive and optional: `format_version` stays 1, older analyses
stay valid, and a stage that fails or has nothing to say leaves its block out.
A wrong statement looks worse on stage than a missing one: be honest with
`confidence`.

Read before you start: `docs/LIGHTSHOW-PACKAGE.md`, `lightshow/pipeline.py`
(`STAGES`, `Cache`, `_run()`, the assembly at the end), `structure.py`
(`bar_table()`, `fullness()`, `drop_scores()`, `find_drops()`,
`label_electronic()`, `label_song()` with `alike()`, `sections()`),
`mood.py`, `character.py`, `features.py`, `audio.py` (`SongAudio`),
`document.py` (schema and consistency checks, `shift_grid()`,
`apply_edits()`, `clean_annotations()`), `loss.py`, `express.py`,
`docs/lightshow.schema.json`, `static/lightshow.js`,
`tests/test_lightshow.py`, `evaluate_lightshow.py`. Ask before you assume
anything the documents do not say. Do not change QLC++.

## Analyse the separate stems where it makes sense

The songs are already separated, so use the single stems instead of the full mix
wherever that gives a clearer answer. `SongAudio` has them all: `kit` (kick,
snare, toms, hi-hat, ride, crash), `drums`, `bass`, `lead` and `vocals` (lead and
backing voices), `melodic()` (guitar, piano, other, one by one), `mix_stereo()`.

| Question | Listen to |
|---|---|
| Does the full rhythm come back, is a drop fake? (A) | kick, bass and the other drum pieces one by one, then the mix for level and width |
| How big is a section? (A) | which stems play and how busy each one is, plus the mix |
| Genre, mood (B) | the mix: the models were trained on whole songs. Stems only as extra evidence, for example distorted guitar, a rapped or sung lead voice, a four-on-the-floor kick, a real or an electronic drum kit |
| Warmth (B) | melody stems, bass and voice without the drums, hardness of the attacks from the drums |
| Synth riffs (C) | every melody stem by itself, so that a pad does not hide the lead |
| Vocal hooks (C) | the lead voice; backing voices only to tell a chorus from a verse |
| Repeated drums, bass lines, melodies (D) | the stem of that layer; `overall` combines them |

Rules for working with stems:

- **Bleed:** a separated stem contains quiet remains of the others. Ignore a stem
  where it is far below its own usual level or below the stem the sound came
  from, as `onsets()` already does with `BLEED_DB`.
- **How loud is it really?** A stem alone says nothing about what the audience
  notices. Compare it with the mix in the same frequency range before you call
  something prominent.
- **Missing stems:** quick separations have no drum pieces, some songs have no
  voice or bass. Fall back to the next larger group, then to the mix, and lower
  `confidence`. Never fail because of it.
- **Check that it helps.** Where a stem and the mix could both answer, measure
  both on the evaluation songs and keep the better one. Do not run the genre
  and mood models on every stem without such a result: it costs time and they
  were not trained for it.
- Read the stems once (`song.once()`, the shared arrays) and keep the time limit
  below.

## What the current data looks like (28 club songs and 5 others)

These findings are the reason for the work. Use the songs as test cases.

- `genreConfidence` is 0.22 to 0.55 even for clear songs, because it is the
  share of one family in the sum of 400 activations. "Loser" (psychedelic pop,
  83 BPM) became `LATIN_AFRO` with 0.24, "Satisfaction (Hardwell & Maddix
  Remix)" became `TRANCE` although it is hard techno.
- `valence` lies between 0.51 and 0.73 and `arousal` between 0.46 and 0.81 for
  all 33 songs. Bohemian Rhapsody has valence 0.51, a happy house track 0.71.
- `energy.values` averages 0.82 to 1.00 in **every** drop. Loudness cannot tell
  the first drop from the final one.
- "Cola (Club Mix)" has no `DROP` at all, only `GROOVE`, although the bass
  comes back several times. Check whether that is right for this song.
- "Hypnotized (Joyhauser Remix)" has seven drops and `quality.downbeats` 0.47.
  "Tell Me Why (MEDUZA Remix)" has an 8-bar drop, a build and another 8-bar
  drop: a typical double drop.

---

## A. Drop roles and section intensity

Output: `sections[].intensity` for all sections, `sections[].role` for `DROP`
and `CHORUS` (spec: 3.2.2).

1. **Features per section** from `bar_table()` and the stems: kick and bass
   presence, how full the spectrum is, highs, stereo width (from
   `song.mix_stereo()`), number of active layers, onset density, a lead melody
   or vocal hook on top. Compare within the song only.
2. **`intensity`**: a weighted sum of these features, scaled so that the
   biggest section of the song is 1.0. Two sections that differ audibly must
   differ by at least 0.05. Expect about 0.1 to 0.35 for breakdowns, 0.4 to 0.7
   for grooves and verses, 0.75 to 1.0 for drops.
3. **`role`**:
   - `FAKE`: the drop falls back within about 8 bars (4 to 10), or comes with
     clearly less than the full rhythm, and a real one follows after a short
     build or break. Also the first half of a double drop if the second half is
     clearly bigger. If both halves are equally big, they are `MAIN` and
     `FINAL`.
   - `FINAL`: the biggest moment, normally the last full drop. A late drop that
     is only an echo (shorter, thinner, already fading) does not count.
   - `FIRST`, `MAIN`: everything else.
   - At most one `FINAL` per section type. A song with one drop: `FINAL`.
4. **Drops inside a section**: today `label_electronic()` joins a following
   full part to the drop. If the energy falls for 4 bars or more and comes
   back, start a new `DROP` section at the return and mark the gap as
   `BREAKDOWN` or `GROOVE`. Only do this when the return is clear; the 68
   reviewed drops must stay found and none may be added wrongly.
5. **Fake builds**: a `BUILD` that does not end in a drop stays a `BUILD`; make
   sure that the section after it is not called `DROP`.

Corrections: `role` and `intensity` can be changed in the review view (a small
menu on drops and choruses) and survive `apply_edits()`. After a section was
edited by hand, compute the missing values again, keep the edited ones.

## B. Genre shares, calibrated mood, warmth

Output: `character.families`, `genreFamily` / `genreConfidence` from the same
shares, `valencePct`, `arousalPct`, `warmth` (spec: 3.2.4).

1. **Shares that mean something.** `family_scores()` adds up raw activations.
   Families with many Discogs styles win by their number, and small activations
   of hundreds of styles blur the result. Try and compare: only activations
   above a threshold, a correction for the number and the average activation of
   the styles per family, sharpening before normalising, and the median or a
   vote over the song's patches instead of the mean (an intro without drums
   should not decide). Weight the patches by how full the song is there.
2. **Use the other evidence.** Electronic or not, danceable, aggressive,
   acoustic, vocals, tempo, four on the floor, half time, drops or choruses:
   they often contradict a wrong family. Combine them in a small, explainable
   rule set or a small model fitted on labelled songs. Keep `genres[]` as it is,
   it shows what the model heard.
   Mind the difference that matters for the light: hard, angry club music
   (`TECHNO`, `HARD`) against melodic (`TRANCE`), and any song music (`ROCK`,
   `POP`, `HIPHOP`, `RNB_SOUL`, `BALLAD`) against club music.
3. **A file tag** still wins where `describe()` lets it win today.
4. **`genreConfidence`** = how likely the family is right, checked on labelled
   songs: of all songs with 0.8, about 80 % should be right.
5. **Percentiles.** Ship a small reference table (valence and arousal values of
   at least 100 songs of all genres, no audio, no titles) and write the place of
   the song in it as `valencePct` / `arousalPct`. The table is a fixed file:
   the same song always gets the same value, whatever is in the library.
   Tell the user how the reference was made and from which genres.
6. **`warmth`** from the sound, not from the genre: low mids against highs,
   attack hardness, distortion, acoustic instruments, analog-like pads. Check it
   by ear on pairs: a deep house track is warmer than a hard techno track, a
   soul ballad is warmer than both.

`GENRE:<family>` in the annotations stays the last word. Show the shares in the
review view, next to a menu that sets this annotation with one click.

## C. Hooks: synth and vocal lines that stand out

Output: `analysis.hooks[]` (spec: 3.2.3). New module `lightshow/hooks.py`, new
stage `ls_hooks` ("Finding melodies and vocal hooks") after `ls_structure`.

1. **Notes.** From `song.melodic()` (each melody instrument by itself, so that a
   pad does not hide a lead) and `song.lead` for the voice: onsets with
   `transients()` or spectral flux, pitch with a method that works on a single
   line (`librosa.pyin` is precise but slow; try a harmonic salience on the CQT
   first). For chords take the highest clear voice. Precision of the onsets:
   20 ms. For the voice one note per syllable or held tone.
2. **Which line is the hook?** Look at the notes on the grid of sixteenths, per
   bar. A hook has 3 to 13 notes per bar, repeats after 1, 2 or 4 bars (rhythm
   and pitch contour; transposed counts), and is heard over the rest of the mix.
   No hook: pads, long chords, noise sweeps, risers, single stabs without a
   rhythm, spoken words without repetition.
3. **`prominence`**: loudness of the line against the rest of the mix in its own
   frequency range, how regular it repeats, and how much of the song it carries.
4. **Spans** begin and end on downbeats, 4 bars or longer, and never cross the
   start of a `DROP`. The same motif gets the same `id` everywhere.
5. Do not send everything: a song has 0 to 4 different hooks. If more than
   60 % of the song is covered, raise the bar.

QLC++ estimates hooks from the 50 ms curves when the block is missing, so a
bad result here is worse than none.

Review view: draw the notes of the hooks as small marks over the waveform,
play them as clicks, and allow deleting a hook.

## D. Patterns: parts that come back

Output: `analysis.patterns` and `quality.patterns` (spec: 3.2.1). New module
`lightshow/patterns.py`, new stage `ls_patterns` ("Finding repeated patterns")
after `ls_hooks`.

Examples of what should be found:

- The 8-bar riff of a drop that is played four times: `A A A A`, or `A B A B`
  when every second time answers the first.
- Chorus 1, 2 and 3 of a pop song: the same ids in the same order. A last
  chorus one tone higher or with extra voices: the same id, `variant` 1.
- A house track whose drums stay the same for 64 bars while the bass line
  changes after 32: one `drums` id, two `bass` ids, two `overall` ids.

Rules for the output:

- Layers `overall`, `drums`, `bass`, `vocals`, `other` (`other` = everything
  that is none of the first three, like `analysis.stems`). Leave out a layer that
  has nothing to say.
- `startSec` and `endSec` are downbeats of `beatGrid.beats`, copied, not
  recomputed (the last span may end at the end of the song). Sorted, no overlap
  within a layer. Gaps are fine where a stem is silent.
- Ids are short and stable: `A`, `B`, ... `Z`, `AA`, ... for `overall` in the
  order of first appearance, `d1`, `b1`, `v1`, `o1` for the stems. The same
  analysis of the same file gives the same ids.
- `variant` 0 is the first form. A clear but small change gets the next number;
  if the same change returns, so does its number.
- `similarity` is measured against the first span with that id (that one: 1.0).
- `quality.patterns`: mean confidence weighted by duration.

How:

1. **Features per beat and layer**, 4 steps per beat, never a bar average, or
   two rhythms with the same average look equal. Drums: onset strength per piece
   (`song.kit`, else the drum stem). Bass: pitch and onsets. Vocals: melody,
   voiced or not, timbre; words differ between verses, so compare melody and
   rhythm. Other: the note and chroma features of part C. Overall: all layers,
   weighted by how active each stem is (`stem_activity()`).
2. **Similarity** of blocks of 1, 2, 4, 8 and 16 bars. Loudness and brightness
   do not belong to the identity: a filtered or quieter repetition is the same
   pattern. For pitched layers test all 12 transpositions.
3. **Period and phase** per layer. For `overall` prefer spans of 8 bars (4 to
   16); for stems the stretch over which the loop stays the same.
4. **Boundaries** at section and phrase starts where the music allows it, never
   across the start of a `DROP`. A fill in the last bar starts no new pattern:
   weight that bar lower.
5. **Grouping** with complete linkage or similar, so that chains of "almost the
   same" do not join different parts. Calibrate against the spread of the song
   itself: in minimal techno everything is alike, in a live recording nothing is
   identical.
6. **`confidence`** from the distance to the decision. Low for short spans, near
   the threshold, or with weak downbeats.

Review view: rows of coloured blocks below the sections, one per layer, the same
colour for the same id, `A'` for variants, confidence as opacity. A click plays
a block, a second click jumps to the next one with the same id. Ids can be
changed, blocks split and joined at downbeats.

---

## Shared rules

- **Cache:** new stages alone must not make the expensive ones run again: raise
  `CACHE_VERSION` only if the content of an existing stage changes. Part B
  changes `ls_mood`: store the per-patch activations there, so that later tuning
  does not run the models again. Add `ls_mood` and `ls_structure` to `redo` for
  older analyses instead of raising the version for all.
- **Older analyses:** a button "Update for the new light show" in the song view
  and in the bar for several songs. It only runs what is missing. Corrections
  made by hand (tier 4) and annotations survive.
- **Time:** all new stages together at most 15 seconds per song on the CPU and no
  new model. If you want to try one, show with the evaluation that it is better,
  and check its licence first.
- **Express Max:** the new parts work with every profile. Add them to
  `loss.py` with small weights (drop roles, families, hooks, patterns), keep the
  sum at 100, and measure the profiles of `express.json` again, or say clearly
  that the old losses do not include them.
- **Document:** `docs/lightshow.schema.json` gets all new fields, optional, with
  their enums. `consistency_errors()`: at most one `FINAL` per type, roles only
  on `DROP` and `CHORUS`, family shares sum up to 1 (tolerance 0.02), notes
  inside their hook and sorted, hooks and patterns on downbeats (`TOL`), first
  span of an id has `variant` 0. Values within 0..1. `walk()` checks the new
  times as well.
- **`shift_grid()` and `apply_edits()`:** when a person moves the grid, hooks and
  patterns move with it (spans snap to the new downbeats, note times stay where
  the sound is). New optional edits `"hooks"` and `"patterns"` replace the block.
- **Rounding:** note `pitch` as a number with at most one decimal, times to 4
  decimals. Check the file size: hooks and patterns together below 150 KB.

## Evaluation and tests

- Synthetic songs with a known answer, built in the test like the existing ones:
  two equal drops; a small drop and a big one; an 8-bar drop that breaks off; a
  build without a drop; a riff of five notes over chords; the same riff
  transposed; a pad (no hook); `A B A B`; the same drums under two bass lines; a
  filtered repetition; two rhythms with the same average loudness; no repetition
  at all; 3/4 time; a tempo change; no beat grid (blocks missing, no error).
- The same input twice gives the same file, byte for byte.
- `evaluate_lightshow.py` measures the new parts against songs corrected by
  hand: role accuracy, family accuracy and calibration, note onsets (F-measure
  at 50 ms), patterns with pairwise precision and recall over beats. Report
  precision first: target 0.95 for patterns with a recall of 0.75, 0.85 for note
  onsets.
- Use at least 15 songs for the evaluation: 8 club songs from the table above
  and 7 others (rock, pop, hip-hop, R&B, ballad, acoustic, classical). The
  library is mostly club music, so ask the user for the missing ones.
- Listen to them in the review view and write down for each what was right and
  wrong. Tune for the whole set, not for one song.
- All existing tests stay green, and beats, bars and drops of the reviewed songs
  do not get worse.

## Definition of done

- "Light show analysis" writes the four parts, the `.smpkg` export contains them,
  the schema validates them, the review view shows and corrects them.
- A table for the 33 songs above: old and new family with shares, `valencePct`,
  `arousalPct`, `warmth`, role and intensity of every drop, number of hooks and
  patterns. The user checks it before you call it finished.
- `docs/FORMAT.md` and `README.md` describe the new parts.
- The 28 club songs and at least five other ones are exported again, so that they
  can be compared in QLC++ (Live Music widget, PLAYLIST).
