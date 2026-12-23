# Light show analysis in Stem Mixer packages (`lightshow.json`), version 1

This document extends the Stem Mixer Package format (`.smpkg`, see the Stem
Mixer's `docs/FORMAT.md`) with a full light show analysis. It is the binding
contract between the Stem Mixer ("Light show analysis" mode, the writer) and
QLC++ Music Mode (the reader: Live Music widget, **Playlist** window).

The extension is additive. `manifest.format` stays `stem-mixer-package` and
`manifest.format_version` stays `1`: readers that do not know the extension
ignore the new manifest key and the new files, as `FORMAT.md` already
requires. Every field below is optional unless marked **required**; send what
you have and leave out what you do not know. Never write placeholder values
(`0`, empty strings, fake confidences): a missing field is better than a wrong
one, because QLC++ falls back to live analysis for anything missing.

Field names, enum values and units of `analysis` are exactly those of the
`track.analysis` message of the QLC++ Music Data API v1 (`MUSIC-MODE-API.md`,
section 2.5). QLC++ parses both with the same code, so the API spec is the
reference for the meaning of every analysis field. This document only adds
the package-specific parts and the quality rules.

---

## 1. Package layout

```
manifest.json          required  with the new "lightshow" key (section 2)
stems/…                required  unchanged
lyrics.json            optional  unchanged
lightshow.json         new       the analysis (section 3)
mix/mix.flac           new       the full song as one stereo file (section 4)
LIGHTSHOW-PACKAGE.md   optional  this document
lightshow.schema.json  optional  JSON Schema 2020-12 for lightshow.json
```

ZIP rules of `FORMAT.md` apply. In addition:

- `mix/mix.flac` (and `mix/mix.opus`) must be `STORED`, like the stems.
  QLC++ extracts it into a cache before playback; a `DEFLATED` mix still
  works but is read into memory first and gets a warning.
- `lightshow.json` may be `DEFLATED`. It is usually 0.5–5 MB.
- Both new files are listed in `manifest.checksums` (SHA-256, lower-case hex),
  like every other file.

The folder form of a package is accepted by QLC++ as well (a folder containing
`manifest.json`); it plays `mix/mix.flac` in place.

## 2. `manifest.lightshow`

```json
"lightshow": {
  "file": "lightshow.json",
  "format_version": 1,
  "tier": 3,
  "analyzer": "stem-mixer 2.3.0 lightshow",
  "created": "2026-12-21T18:00:00Z",
  "edited": false,
  "mix": {
    "file": "mix/mix.flac",
    "codec": "flac",
    "sample_rate": 44100,
    "bit_depth": 24,
    "channels": 2,
    "duration": 194.612,
    "peak_dbfs": -0.3,
    "integrated_lufs": -8.1
  }
}
```

| Key | Meaning |
|---|---|
| `file` **required** | Path of the analysis file inside the package. Always `lightshow.json` today; readers take the path from here. |
| `format_version` | Version of `lightshow.json`. Readers reject newer major versions with a clear message. |
| `tier` | Highest tier of the content: `3` = automatic deep analysis, `4` = a human reviewed/corrected it in the Stem Mixer. |
| `analyzer`, `created` | Free text and ISO 8601 UTC. Shown to the user. |
| `edited` | `true` once a human changed sections, events or the grid. Must agree with `tier` 4. |
| `mix` | The playable full song (section 4). Without it QLC++ lists the song but cannot play it (it can still use the analysis when DJ software plays the same track). |

## 3. `lightshow.json`

```json
{
  "format": "stem-mixer-lightshow",
  "format_version": 1,
  "analyzer": {
    "name": "stem-mixer", "version": "2.3.0", "mode": "lightshow",
    "models": { "beats": "beat_this final0", "structure": "allin1 harmonix-all",
                "genre": "discogs-effnet-bs64-1", "mood": "msd-musicnn arousal/valence" },
    "separation": "max"
  },
  "track": { … },
  "analysis": { … },
  "annotations": { … },
  "quality": { … }
}
```

`format` (**required**, exactly `stem-mixer-lightshow`) and `format_version`
(**required**, `1`) identify the file. Timing everywhere: seconds from the
first sample of `mix/mix.flac` (which is also the first sample of the stems
and the source file). All times are floats with at least millisecond
precision; QLC++ renders at 40 Hz and schedules hits to the millisecond.

### 3.1 `track` – identity and metadata

```json
"track": {
  "id": "sha256:9f2c…",
  "ids": ["isrc:DEUM72401234", "chromaprint:AQADtEmUaEkSRZEG…", "tidal:345678901"],
  "title": "Take It Off",
  "artist": "Aatig, FISHER",
  "album": "Take It Off",
  "genre": "Tech House",
  "year": 2024,
  "durationSec": 194.612,
  "bpm": 127.0,
  "key": "2A",
  "tags": ["peak time", "vocal"]
}
```

- `id` **required**: `sha256:` + the SHA-256 of the **source audio file as
  imported** (the file the user dropped in, before decoding). This is stable
  across re-exports and re-analysis. QLC++ uses it as the track id of the
  planned show and as the seed of the show director, so the same file always
  gives the same show.
- `ids`: further identities QLC++ can match live tracks against when the DJ
  software plays the same song from another file: `isrc:`, `chromaprint:`
  (the compressed fingerprint string of `fpcalc`), `acoustid:`, `tidal:`,
  `spotify:`, `beatport:`, `rekordbox:` ids if known. Write only verified ids.
- `title`, `artist` as clean as possible (from tags, otherwise split
  `"Artist - Title"`). QLC++ falls back to fuzzy matching on artist + title +
  duration (±2.5 s), so correct names and duration matter.
- `bpm` (main tempo), `key` (Camelot `1A`–`12B` preferred; `Ebm`, `D# minor`
  are accepted).

### 3.2 `analysis` – the light show data

Exactly the fields of API v1 `track.analysis` (without `type`, `trackId` is
optional and set to `track.id` by QLC++). Summary of what the Stem Mixer must
produce for the light show mode, in order of importance for the show:

| Field | Content | Used by QLC++ for |
|---|---|---|
| `tier` | `3`, or `4` when edited | fusion precedence |
| `durationSec` | length of the mix | end of song, outro |
| `beatGrid` | `bpm`, `firstBeatSec`, `beatsPerBar`, `firstDownbeatIndex`, `tempoChanges[]`, **`beats[]` with every beat as `{sec, inBar}`** (`inBar` 1 = downbeat) | beat clock, bar/phrase-synchronous changes, chases |
| `sections[]` | `{startSec, endSec, type, occurrence, confidence}` covering the song without gaps; `type` from the section enum (`SILENCE INTRO VERSE PRE_CHORUS BUILD DROP CHORUS GROOVE BREAKDOWN BRIDGE SOLO OUTRO`) | look per section, energy band |
| `phrases[]` | 8/16/32-bar phrase blocks `{startSec, endSec, lengthBeats, section, fill:{startSec}}` | phrase-start changes, fill accents |
| `events[]` | `DROP_HIT` (the downbeat the drop lands on), `BUILD` and `RISER` (with `endSec`), `BREAKDOWN`, `DOWNLIFTER`, `FILL`, `CUT` (silence/gap before a drop, with `endSec`), `IMPACT` (crash/hit, `strength`), `VOCAL_IN`, `VOCAL_OUT`, `KEY_CHANGE`, `SOLO`; each with `confidence` 0..1 | hits, blackouts before drops, strobe, vocal focus |
| `key`, `mode`, `keyChanges[]` | Camelot key, `major`/`minor`, changes with `sec` | harmonic colour palette |
| `energy` | `hopSec` 0.1, `values` (perceived loudness 0..1), `low`, `mid`, `high` (band energies 0..1) | intensity, colour temperature, movement speed |
| `beatEnergy[]` | per beat `[low, mid, high]` 0..1, indexed like `beatGrid.beats` | beat-accurate accents |
| `stems` | `hopSec` 0.05, activity 0..1 of `drums`, `bass`, `vocals`, `other` | bass pulses, vocal focus, breakdown detection |
| `onsets` | times in seconds of `kick`, `snare` (incl. clap), `hat`, `perc` | kick-synchronous pulses, snare hits, hat shimmer |
| `character` | `arousal`, `valence`, `aggressiveness`, `danceability` 0..1, `halfTime`, `genreFamily` (QLC++ families), `genreConfidence`, `genres[]` `{name, confidence}`, `moods[]` | genre profile, palette, strobe budget |
| `curves` | `hopSec` 1.0, `arousal[]`, `valence[]` over time | slow dramaturgy |
| `cues[]` | `{sec, name, type}` memory/hot cues if known | operator orientation |
| `patterns` | optional: which parts of the song repeat, overall and per stem (section 3.2.1) | the same light for the same music |
| `sections[].intensity`, `sections[].role` | optional: how big a part is, and what a drop means for the song (section 3.2.2) | the first drop holds back, fake drops break off, the final one gets everything |
| `hooks[]` | optional: synth lines and vocal lines that repeat and stand out, note by note (section 3.2.3) | every note lights its own lamps |
| `character.families`, `valencePct`, `arousalPct`, `warmth` | optional: genre shares and calibrated mood (section 3.2.4) | light style, effects, colours, bulbs |

Rules:

- Curves are arrays of floats, one per hop, starting at 0 s, normalized to
  0..1 per track (QLC++ re-normalizes, but normalized values keep the
  relation between songs if you normalize against a fixed reference: use
  LUFS-based loudness for `energy.values`, see the Stem Mixer prompt).
- Round floats to 3 decimals (times to 4) to keep the file small.
- `sections` must not overlap and must cover 0 … `durationSec`; boundaries
  sit on downbeats (except `SILENCE`, intro starts and the song end).
- A `DROP_HIT` event lies on the first downbeat of the matching `DROP`
  section (±10 ms) and only exists where a real drop happens (not on every
  chorus of a pop song – use `CHORUS` and no `DROP_HIT` there).
- `confidence` is the analyzer's honest estimate. QLC++ ignores events below
  0.5 and plans fewer risky effects for uncertain ones.

#### 3.2.1 `patterns` - repeated parts (optional)

A pattern is a stretch of music that comes back. Parts with the same `id`
sound the same, so QLC++ lights them with the same effects and animations.

```json
"patterns": {
  "overall": [
    { "startSec": 61.05, "endSec": 76.41, "id": "A", "variant": 0, "similarity": 1.0, "confidence": 0.92 },
    { "startSec": 76.41, "endSec": 91.77, "id": "B", "variant": 0, "similarity": 1.0, "confidence": 0.90 },
    { "startSec": 91.77, "endSec": 107.13, "id": "A", "variant": 1, "similarity": 0.88, "confidence": 0.86 }
  ],
  "drums":  [ { "startSec": 61.05, "endSec": 91.77, "id": "d3", "variant": 0, "similarity": 1.0, "confidence": 0.95 } ],
  "bass":   [],
  "vocals": [],
  "other":  []
}
```

| Field | Meaning |
|---|---|
| layer | `overall` (everything together), `drums`, `bass`, `vocals`, `other` (instruments that are none of these). Every layer is optional |
| `startSec`, `endSec` | on downbeats, `endSec` exclusive. Spans of one layer are sorted and never overlap; gaps are allowed (silence, or nothing recognisable) |
| `id` | short text, unique within its layer. Same id = same music. Ids mean nothing across layers or songs |
| `variant` | 0 = like the first time; 1, 2, ... = the same pattern with a clear change (another chord, an extra voice, a filter). The same number again = the same change again |
| `similarity` | 0..1, how alike this span is to the first one with this id (the first one has 1.0) |
| `confidence` | 0..1, how sure the analyzer is that the id is right. QLC++ ignores spans below 0.4 |

How QLC++ uses it:

- `overall` leads. The first time an id appears the show director chooses
  effects as always and remembers them; whenever the id returns it plays the
  same animations, movements, LED pictures and rests again, from the start
  of the span.
- `variant` keeps the effects and changes the order of the colours.
- The stems decide what the first occurrence looks like: lamps follow
  `drums`, moving heads `bass`, LED bars `other`. If only the drums of two
  different parts are the same, their lamps do the same and the rest differs.
  Without `overall` every group follows its own stem.
- Section type and energy still decide how strong the light is, so the same
  pattern may be brighter in a drop than in the intro.
- Sliders set by the operator (pattern variance, darkness, speed, ...) win.
- Without `patterns` the show works as before; QLC++ does not guess.

#### 3.2.2 Size and role of the sections (optional)

```json
{ "startSec": 61.05, "endSec": 91.77, "type": "DROP", "occurrence": 1, "confidence": 0.93,
  "intensity": 0.84, "role": "FIRST" }
```

| Field | Meaning |
|---|---|
| `intensity` | 0..1, how big this section is compared with the rest of **this** song: 1.0 = its biggest moment. Not loudness alone, club masters are equally loud everywhere: density, bass, brightness, stereo width and number of layers count. For every section |
| `role` | only for `DROP` and `CHORUS`. `FAKE`: breaks off or falls back after a few bars, the real one follows. `FIRST` / `MAIN`: a full drop, but not the biggest. `FINAL`: the biggest moment, at most one per type |

Without `role` QLC++ estimates it from the curves. It gives a `FINAL` drop
everything, the others 77 to 88 % (fewer effects, no white, no strobe) and a
`FAKE` one about 60 %. A drop or chorus with a small `intensity` gets less, unless
it is the `FINAL` one. In all other sections `intensity` sets the brightness. A drop straight after another one keeps a section of its
own if the roles differ.

#### 3.2.3 `hooks` - repeating melodies and voices (optional)

```json
"hooks": [
  { "layer": "other", "id": "h1", "startSec": 61.05, "endSec": 76.41,
    "prominence": 0.86, "confidence": 0.9,
    "notes": [ { "sec": 61.05, "lengthSec": 0.21, "pitch": 69, "strength": 0.9 } ] }
]
```

| Field | Meaning |
|---|---|
| `layer` | `other` (synth, guitar, piano...) or `vocals` |
| `id` | the same motif has the same id, also later in the song |
| `startSec`, `endSec` | on downbeats. Spans of both layers together may overlap; QLC++ then follows the more prominent one |
| `prominence` | 0..1, how much a listener notices it in the mix |
| `confidence` | 0..1; QLC++ ignores hooks below 0.4 |
| `notes[]` | every note of the span: `sec` (start), `lengthSec`, `pitch` (MIDI note, leave it out if there is none), `strength` 0..1. For chords the highest note |

QLC++ shows the most prominent hooks always and most of the others. Long ones
pause every fourth phrase of four bars.

Without `hooks` QLC++ looks for repeating rhythms in the 50 ms curves of the
stems. It cannot see pitches there, so notes light lamps in the order of the
motif instead of by their height.

#### 3.2.4 Genre shares and calibrated mood (optional)

```json
"character": {
  "genreFamily": "ROCK", "genreConfidence": 0.71,
  "families": { "ROCK": 0.71, "POP": 0.18, "BALLAD": 0.11 },
  "valence": 0.61, "arousal": 0.59, "valencePct": 0.38, "arousalPct": 0.55, "warmth": 0.72
}
```

| Field | Meaning |
|---|---|
| `families` | shares of all QLC++ families above 0.03, together 1. They decide the light style: club, dark, melodic, festival, pop, concert, urban or calm |
| `valencePct`, `arousalPct` | place of the song among many songs of all genres, 0..1. The raw model values lie between 0.45 and 0.75 for nearly every song and hardly tell them apart |
| `warmth` | 0 cold, digital, hard .. 1 warm, organic, soft. Decides warm colours and whether real bulbs play |

### 3.3 `annotations` – per-song overrides (tier 4)

```json
"annotations": {
  "annotations": ["NOSTROBE", "PALETTE:UV_NIGHT", "GENRE:TECHNO", "ENERGY:+1", "MOMENT:FIRST_DANCE"],
  "sections": [ { "sec": 61.05, "type": "DROP" } ],
  "hits": [ { "sec": 120.0, "type": "IMPACT" }, { "sec": 180.2, "type": "CUT" } ]
}
```

Same content as API v1 `track.annotations` (section 2.8): tokens
`NOSTROBE`, `NOFOG`, `NOBLINDER`, `PALETTE:<id>`, `GENRE:<family>`,
`ENERGY:+n/-n`, `MOMENT:<look>`; forced section starts; forced hits. They
win over the analysis (concept precedence: operator > annotations > live
audio > T3 > T2). Only write annotations a human set.

### 3.4 `quality` – self-assessment

```json
"quality": {
  "beatGrid": 0.97, "downbeats": 0.93, "sections": 0.84, "events": 0.8,
  "key": 0.88, "genre": 0.71, "patterns": 0.87,
  "warnings": ["tempo drifts ±0.4 BPM (live recording)"]
}
```

Confidences 0..1 per area and human-readable warnings. QLC++ shows them in
the Playlist details; the Stem Mixer shows them in its review view.

## 4. The mixdown (`mix/mix.flac`)

- Sum of all stems × `10^(manifest.audio.mix_gain_db / 20)`, i.e. the song at
  its original level, sample-aligned with the stems and the analysis.
- Limit true peaks to −0.3 dBFS only if the sum clips (a transparent
  look-ahead limiter, no loudness maximizing).
- FLAC 24-bit (16-bit with TPDF dither for the FLAC 16 export option),
  original sample rate, stereo. With the Opus export option: `mix/mix.opus`
  at 256 kbit/s, 48 kHz (`codec: "opus"`).
- Better than the sum, if the source file is available and lossless: the
  decoded source file itself (same start sample, gain-matched). Record which
  one in `manifest.lightshow.mix.source`: `"stems"` or `"original"`.

## 5. How QLC++ uses a package

1. **Playlist window** (Live Music widget → PLAYLIST, or properties → Music
   Mode → Playlist): add `.smpkg` files or a folder (recursive), reorder,
   crossfade 0–30 s, audio latency, output device. The playlist is saved in
   the workspace.
2. On import the analysis is registered for `track.id` as a tier 3/4 source
   with priority 150, above every live source; the `ids[]` entries are kept
   as alternative ids for live matching (point 4).
3. Playback: QLC++ plays `mix/mix.flac` itself and feeds its own exact
   deck clock (source `qlc-playlist`) into the engine; the show director is
   seeded with the track id, so the same playlist gives the same show.
   Starting the playlist from song 1 resets the engine.
4. **Live matching**: when DJ software (rekordbox-rs, SongRequest) plays a
   track that matches an imported package (id, alternative id, or artist +
   title + duration), the package analysis is used for that deck as well.
5. Packages without `lightshow.json` still load: QLC++ builds a tier 2
   analysis from `manifest.analysis` (tempo, beat offset, key) and marks the
   song "Basic T2, no mixdown" so the user knows to re-export.

## 6. Versioning

- Additive fields: no version change. Readers ignore unknown fields.
- Changed meaning or removed fields: `format_version` 2. QLC++ rejects
  versions it does not know with a message and keeps the tier 2 fallback.
