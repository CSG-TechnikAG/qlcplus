# Coding agent prompt: Stem Mixer "Light show analysis" mode (Lichtshow-Analyse)

> Copy everything below the line into a coding agent session that runs in the
> Stem Mixer repository (a fresh branch or worktree).
> Copy `docs/music-mode/LIGHTSHOW-PACKAGE.md` and `MUSIC-MODE-API.md` from the
> QLC++ repository into the session (for example as
> `docs/LIGHTSHOW-PACKAGE.md` and `docs/qlc-music-api.md`). Together they are
> the binding output spec.

---

## Goal

Add a new analysis mode **"Light show analysis"** (German UI label where the
app has one: "Lichtshow-Analyse") to the Stem Mixer. It analyses a song as
completely and as exactly as possible for an automatic light show and stores
the result in the existing export format: the `.smpkg` package gets a
`lightshow.json` and a full-song mixdown `mix/mix.flac`. QLC++ (a lighting
console) imports these packages into a playlist, plays the mixdown itself and
drives the lights from the analysis: section looks, drop hits on the exact
downbeat, blackouts before drops, kick-synchronous pulses, vocal focus,
genre- and mood-dependent palettes. It is meant for **planned shows and
testing**, so quality matters far more than speed: several minutes per song on
the GPU are fine, a wrong drop or a downbeat off by one beat is not.

The output contract is `LIGHTSHOW-PACKAGE.md`; the meaning of every analysis
field is section 2.5 of `MUSIC-MODE-API.md`. Read both completely before you
start, then read this repository: `app.py` (routes, `process()` pipeline with
stages, worker queue, package export and batch export, import), `analysis.py`
(current tempo/key), `package.py` (`build()`, `zip_folder()`,
`import_package()`, `read_manifest()`), `separation.py` (cascade, stem names),
`config.json` (qualities), `docs/FORMAT.md` and the schemas, and `static/`
(UI). Ask before you assume anything the specs do not say. Do not change
QLC++.

## What exists today (do not break it)

- Separation cascades per quality (`preview`, `standard`, `max`, `karaoke`);
  `max` yields 12 stems: `vocals/lead-vocals`, `vocals/backing-vocals`,
  `drums/kick`, `drums/snare`, `drums/toms`, `drums/hi-hat`, `drums/ride`,
  `drums/crash`, `bass/bass`, `guitar/guitar`, `piano/piano`,
  `other/other` (DrumSep for the kit, karaoke model for lead/backing).
- `analysis.py` finds tempo (onset fold) and key (Krumhansl) and writes
  `meta.analysis`; `package.py` exports it as `manifest.analysis`
  (`bpm`, `beat_offset`, `time_signature`, `key`).
- The input is decoded with `HEADROOM_DB` gain reduction; the sum of all
  stems × `10^(mix_gain_db/20)` is the original song.
- `zip_folder()` stores only `.flac`/`.opus` uncompressed.
- Existing packages, imports and exports must keep working byte-compatible
  for readers that ignore the new fields (`format_version` stays 1).

## The new mode

1. **Quality preset** `lightshow` in `config.json` ("Light show (max + full
   analysis)"): the `max` separation cascade followed by the full light show
   analysis. It appears in the quality picker like the others.
2. **Action for songs already separated**: `POST /api/songs/{sid}/lightshow`
   (409 if not separated) runs only the analysis stages on the existing stems,
   through the same worker queue and stage/progress mechanism as `process()`
   (add the stages to the `tail`). Songs separated below `max` get a warning
   in `quality.warnings` (no kit stems: onsets come from the drum stem).
   A batch variant for the selection bar (`POST /api/lightshow` with song ids).
3. **Export option** "Include light show analysis + mixdown" in the single and
   batch package export (`PackageRequest`, `BatchPackageRequest`,
   `/api/package-options`), on by default when the song has an analysis.
4. **Playlist export**: the batch export gets an option "Number files in
   selection order" (`01 - Artist - Title.smpkg`, …) because QLC++ sorts
   packages of a folder by file name. Optionally also write a
   `playlist.m3u8` listing the packages in order.
5. Results are cached in `library/<id>/lightshow.json` with a short summary in
   `meta.json` (`lightshow: {tier, created, analyzer, quality, edited}`), so
   export never re-analyses. Each stage stores its intermediate results under
   `library/<id>/lightshow/` so a single stage can be re-run.

## Analysis pipeline (maximum quality)

Work on the **separated stems** wherever they make a task cleaner; that is the
Stem Mixer's advantage over every DJ program. Use the mixture (sum of stems,
or better the decoded source) where models were trained on mixtures. Keep all
times in seconds relative to the first sample of the source/stems/mixdown.
Record every model name and version in `lightshow.json.analyzer.models`.

### 0. Identity and metadata
- `track.id` = `sha256:` + SHA-256 of the imported source file (compute once
  at upload, store in `meta.json`; for imported packages keep the id from the
  package's `lightshow.json` if present, else derive it from the stem
  checksums the way the QLC++ reader does: `smpkg:` + SHA-256 over the sorted
  checksum values, first 24 hex chars — prefer writing a real source hash).
- Tags via `mutagen`: title, artist, album, genre, year, ISRC (`isrc:`),
  Tidal/Spotify ids if present in the tags or the file path (only if
  unambiguous).
- Chromaprint fingerprint with `fpcalc -raw`/compressed (`chromaprint:`).
- Clean artist/title (split "Artist - Title" only if no tags).

### 1. Beat grid and downbeats (the most important part)
- Primary: **beat_this** (CPJKU, ISMIR 2024, `final0` checkpoint) on the full
  mixture, GPU. It gives beats and downbeats without a DBN.
- Cross-check: **madmom** `RNNDownBeatProcessor` + `DBNDownBeatTrackingProcessor`
  (beats_per_bar [3, 4]) and the beats/downbeats of **allin1** (step 3).
- Fuse: per beat take the consensus position; where the models disagree by
  more than 35 ms or on the downbeat phase, decide with the stems: kick onsets
  (drums/kick), bass note onsets, and harmonic change (chroma novelty on
  harmonic stems) prefer the downbeat. Store the agreement as
  `quality.beatGrid` and `quality.downbeats`.
- Refine each beat to the nearest kick/snare transient within ±20 ms
  (sub-frame peak of the stem onset envelope, compensate the onset latency like
  `analysis.py` does) when the song has a steady kick.
- Output `beatGrid.beats[]` with **every** beat `{sec, inBar}`, `bpm` (median),
  `firstBeatSec`, `beatsPerBar`, `firstDownbeatIndex`, and `tempoChanges[]`
  where the local tempo changes by more than 0.5 BPM for at least 4 bars.
  Electronic music must come out with a perfectly regular grid (fit a
  constant tempo per tempo segment by least squares and report the residual).

### 2. Phrases
- Group bars into phrases of 8/16/32 bars aligned to section starts (step 3).
  Electronic music: 16/32-bar phrases with 8-bar sub-phrases; pop/rock: follow
  the section boundaries.
- `fill`: drum activity spikes (snare/tom onset density, crash at the next
  downbeat) in the last 1–2 bars of a phrase.

### 3. Structure (sections)
- **allin1** (Kim & Nam, all-in-one music structure analyzer) for functional
  labels and boundaries. It demixes with htdemucs internally: feed it **our
  own stems** summed to its 4-stem layout (`bass`, `drums`, `other`,
  `vocals`) through its demix-dir option, which is both faster and cleaner.
- Map its labels to the QLC++ section enum and refine with energy and stems:
  - `intro`/`outro`/`verse`/`chorus`/`bridge`/`solo` map directly
    (`inst` → `GROOVE` or `SOLO` if one instrument stem dominates; `break`
    → `BREAKDOWN`; `start`/`end` silence → `SILENCE`).
  - Electronic genres: the high-energy section after a build where kick and
    bass come back is **`DROP`**; the rising section before it (riser in
    `other`, snare rolls, filter sweep = rising spectral centroid, kick
    removed or doubling) is **`BUILD`**; a low-energy section without kick in
    the middle is `BREAKDOWN`; a steady kick section without vocal hook is
    `GROOVE`.
  - Pop/rock/hip-hop: keep `VERSE`/`PRE_CHORUS`/`CHORUS`; do **not** call a
    chorus a drop.
- Snap boundaries to downbeats (phrase starts where within 1 bar), make the
  sections gapless and non-overlapping, set `occurrence` (1st, 2nd chorus …)
  and an honest `confidence`.

### 4. Events
- `DROP_HIT` on the first downbeat of each `DROP` section (±10 ms), only for
  real drops. `BUILD` (`sec` … `endSec` = drop hit).
- `RISER` / `DOWNLIFTER`: sustained rise/fall of spectral centroid and
  high-band energy in `other`/`synth` content over ≥ 2 bars.
- `CUT`: the mix falls below −35 dB relative to the local loudness for at
  least ¼ beat (typically right before a drop); `endSec` where it returns.
- `IMPACT`: crash-stem transients plus a broadband low hit, `strength` from
  the transient energy; mostly on section starts.
- `FILL` (same as phrase fills), `BREAKDOWN`, `SOLO` at section starts.
- `VOCAL_IN` / `VOCAL_OUT` from **lead vocal** activity (RMS gate with
  hysteresis, minimum 1 bar on/off, ignore breaths and reverb tails).
- `KEY_CHANGE` from step 6.
- Every event gets a calibrated `confidence`. Leave out what you are unsure
  about rather than guessing.

### 5. Onsets per drum piece
- Per kit stem: onset detection on the stem (librosa onset strength with a
  short hop of 128 at 44.1 kHz, adaptive peak picking, backtracking, latency
  compensation; madmom `CNNOnsetProcessor` as an alternative if it is more
  accurate on the reference songs).
- `kick` ← drums/kick, `snare` ← drums/snare (claps included), `hat` ←
  drums/hi-hat + drums/ride, `perc` ← drums/toms (crash goes to `IMPACT`).
- Remove bleed: an onset only counts if its stem is at least 12 dB above the
  other kit stems at that moment.

### 6. Key and key changes
- Run on the harmonic stems (everything except drums). Use Essentia
  `KeyExtractor` with the `edma` profile for electronic music and
  `temperley`/`krumhansl` otherwise, or a CNN key model (madmom `CNNKeyRecognitionProcessor`);
  take the result with the best confidence margin and keep the current
  Krumhansl result as the last fallback.
- Windowed detection (8-bar windows, 4-bar hop) for `keyChanges[]`; report a
  change only if the new key is stable for ≥ 8 bars and the margin is clear.
- Output Camelot (`2A`) plus `mode`.

### 7. Energy and stem activity
- `energy.values`: momentary loudness (K-weighted, 400 ms window) every
  100 ms, mapped from a **fixed** range (−35 … −5 LUFS → 0 … 1) so songs are
  comparable within a playlist; `low` (< 150 Hz), `mid` (150 Hz … 2.5 kHz),
  `high` (> 2.5 kHz) band energies with the same hop and fixed dB ranges.
- `beatEnergy[]`: per beat `[low, mid, high]` 0..1 (mean over the beat).
- `stems` (hop 50 ms): RMS in dBFS of the groups `drums`, `bass`, `vocals`
  (lead + backing), `other` (guitar + piano + other), mapped from
  −50 … −10 dBFS to 0 … 1 with a 2-frame smoothing.

### 8. Character, genre and mood
- Genre: **Essentia Discogs-EffNet** (genre_discogs400) on the mixture,
  averaged over the song; map the Discogs styles to the QLC++ families with a
  table in code (tech house/deep house/house → `HOUSE`, techno →
  `TECHNO`, trance/progressive → `TRANCE`, big room/electro house →
  `EDM`, dubstep/future bass → `BASS`, drum n bass → `DNB`,
  hardstyle/hardcore → `HARD`, hip hop/trap → `HIPHOP`, RnB/soul/funk →
  `RNB_SOUL`, pop/synth-pop → `POP`, rock → `ROCK`, metal → `METAL`,
  reggaeton/afrobeat/amapiano → `LATIN_AFRO`, schlager → `PARTY`,
  ballad/acoustic → `BALLAD`, ambient/downtempo → `AMBIENT`,
  classical/score → `ORCHESTRAL`). Write `genreFamily`,
  `genreConfidence`, and the top 5 styles in `genres[]`.
- Mood: Essentia arousal/valence regression (DEAM or emoMusic heads on
  EffNet/MusiCNN embeddings) every 3 s → `curves` (hop 1 s, smoothed) and
  song means → `arousal`, `valence`; `danceability` and `aggressiveness`
  from the Essentia classifier heads; `moods[]` from the mood heads above
  0.5.
- `halfTime`: true when the snare lands on beat 3 instead of 2 and 4 for most
  of the song.
- **Windows caveat**: `essentia-tensorflow` has no Windows wheels. Use the
  ONNX exports of the Essentia models with `onnxruntime-gpu` and reproduce
  their exact mel front-end (sample rate 16 kHz, frame/hop/mel parameters from
  the model's JSON metadata); validate against the reference outputs given in
  the Essentia model metadata or on a Linux/WSL run before trusting it. If
  that is not possible, leave the character fields out (missing beats wrong).

### 9. Mixdown
- `mix/mix.flac`: the decoded source at original level if it is lossless and
  sample-aligned with the stems, otherwise the sum of all stems ×
  `10^(mix_gain_db/20)`. Transparent true-peak limiting to −0.3 dBFS only if
  the sum clips. 24-bit (16-bit with TPDF dither for the FLAC 16 option),
  original rate, stereo; Opus option → `mix/mix.opus` 256 kbit/s 48 kHz.
- Add `.flac`/`.opus` under `mix/` to the `STORED` rule of `zip_folder()`
  (it already covers the extensions; make sure the mix is not deflated).

## Output

- `lightshow.json` exactly as `LIGHTSHOW-PACKAGE.md` section 3 (`format`
  `stem-mixer-lightshow`, `format_version` 1, `analyzer`, `track`,
  `analysis`, `annotations`, `quality`), `manifest.lightshow` as section 2,
  both new files in `manifest.checksums`.
- Add `lightshow.schema.json` (JSON Schema 2020-12) to `docs/`, validate every
  file against it before writing, and copy it plus `LIGHTSHOW-PACKAGE.md` into
  packages like the existing doc files. Add a short section to
  `docs/FORMAT.md` that points to the extension.
- `import_package()` keeps `lightshow.json` and the mixdown (or regenerates
  the mixdown) so a re-export carries the analysis unchanged, with updated
  checksums. Unknown fields in an imported `lightshow.json` are preserved.

## Review and correction view (tier 4)

A view on the song page ("Light show"): waveform (3-band colours) with the
beat grid, coloured section bands, event markers and vocal activity, playback
with a playhead, zoom. The user can drag section boundaries (snapping to
downbeats), change a section type, add/move/delete events (drop hit, cut,
impact), shift the whole grid or set the downbeat, and tick per-song
annotations (no strobe, no fog, no blinder, palette, genre override, energy
±). Saving writes the changes into `lightshow.json`, sets `edited: true` and
`tier` 4 (also in the manifest), and keeps the automatic result in
`lightshow/auto.json` so the user can revert. Reuse the existing
`PATCH /api/songs/{sid}/analysis` pattern for the grid.

## Quality assurance

- Unit tests for every mapping (label → section enum, Discogs style →
  family, Camelot conversion, energy scaling), the schema, the consistency
  rules (gapless sections, beats strictly increasing, `DROP_HIT` on a
  downbeat of a `DROP` section, curve lengths = ceil(duration / hop) ± 1,
  all times within 0 … duration) and the package round trip (export → import
  → export keeps `lightshow.json` identical).
- **Golden files**: ask the user for 5–10 reference songs of different genres
  (tech house, techno, pop, hip-hop, rock, a ballad, one with tempo changes)
  and hand-annotate them in the review view. Measure with `mir_eval`: beat
  F-measure ≥ 0.95 and downbeat F-measure ≥ 0.90 on electronic music,
  section boundary hit rate at 0.5 s ≥ 0.80, drop hits within 30 ms, no
  false drops on pop choruses. Keep the numbers in a test report and fail the
  test when a change makes them worse.
- QLC++ check: its `musicmode_test` reads a real package when the environment
  variable `MUSICMODE_SMPKG` points to it (test `packageRealFile`) and prints
  the tier, BPM, key and warnings; a light show package must report
  "Light show T3" (or T4) without warnings.
- `/api/diagnostics` lists every analysis dependency (beat_this, madmom,
  allin1, Essentia/ONNX models, fpcalc) with version and whether it works, so
  a missing model shows up as a clear message, not a crash. A stage whose
  dependency is missing is marked "skipped" and its fields are left out.

## Dependencies and environment

Windows, Python 3.12, CUDA PyTorch (already installed by `setup.bat`).
Candidates: `beat_this` (from the CPJKU GitHub repository), `madmom` (install
from its Git repository; the PyPI release does not build on Python ≥ 3.10),
`allin1` (needs NATTEN, which may have no Windows wheel for this torch/CUDA
version – check first; options in order: a matching wheel, building it, a WSL
helper process, or a fallback structure segmenter based on self-similarity
novelty plus the energy/stem rules above), `essentia` (Windows: ONNX route, see
step 8), `onnxruntime-gpu`, `pyloudnorm`, `mutagen`, `mir_eval` (tests),
`jsonschema`, Chromaprint `fpcalc`. Before adding a dependency, check that it
installs and runs here, and tell the user its download size and licence.
Model files go to the existing `models/` folder via `download_models.py`.
Keep heavy imports lazy so the normal app start stays fast.

## Definition of done

1. A song processed with the `lightshow` quality, and an already separated
   song analysed with "Light show analysis", export a package that validates
   against the schema and passes the consistency rules.
2. The golden-file metrics above are met (or the user accepts the reported
   numbers), with the report in the repository.
3. The review view saves tier 4 corrections that survive export and import.
4. The batch/playlist export writes numbered packages with analysis and
   mixdown; old packages and all existing features still work.
5. `docs/FORMAT.md`, `docs/LIGHTSHOW-PACKAGE.md`,
   `docs/lightshow.schema.json` and the README describe the mode.

Report at the end what you measured, what you could not do and why, and which
stages are skipped on this machine.
