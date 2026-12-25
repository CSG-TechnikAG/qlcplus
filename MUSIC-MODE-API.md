# QLC++ Music Data API (v1)

QLC++ (QLC+ 4 UI) runs a local **Music Data API server**. Music sources (DJ
software, players such as SongRequest, offline analyzers, annotation tools)
connect to it and push everything the automatic Music Mode light show needs:
deck clocks, mixer state, track analysis, live audio features, events,
annotations and operator controls.

The data model follows the *Music Mode Lighting Concept v1.1* (information tiers
T0-T4, Musical State Model, DJ mix logic). QLC++ fuses all sources into one
Musical State Model and drives the light show from it. A source only sends what
it knows; every field is optional unless marked **required**. Unknown fields are
ignored, so sources and QLC++ can evolve independently.

| Item | Default |
| --- | --- |
| Enabled | off (Live Music widget settings → *Music Data API*) |
| Bind address | `127.0.0.1` (`0.0.0.0` for LAN) |
| Port | `9740` |
| Token | empty (no auth). If set: `Authorization: Bearer <token>`, `X-Api-Token: <token>` or `?token=<token>` |
| WebSocket | `ws://127.0.0.1:9740/api/music/v1/ws` |
| HTTP ingest | `POST http://127.0.0.1:9740/api/music/v1/ingest` |

There is no TLS. Keep the server on `127.0.0.1` unless LAN access is needed, and
always set a token when it is exposed.

---

## 1. Transport

### 1.1 WebSocket (preferred)

`ws://<host>:<port>/api/music/v1/ws`. All frames are UTF-8 JSON text frames,
one message object per frame (or a JSON array of message objects).

1. The client connects and sends `hello` (required before anything else).
2. The server answers `welcome`.
3. The client streams messages. The server may send `ping`, `ack`, `error`,
   `analysis.request` and (if subscribed) `show.state`.
4. Reconnect with exponential backoff (0.5 s → 10 s) on disconnect and resend
   `hello`, `track.loaded` and `track.analysis` for all loaded decks.

### 1.2 HTTP

| Method | Path | Description |
| --- | --- | --- |
| `GET` | `/health` | Liveness, no auth. `{ "status": "ok", "protocol": 1 }` |
| `GET` | `/api/music/v1` | Server info, protocol version, supported message types |
| `GET` | `/api/music/v1/state` | Fused Musical State Model, connected sources, current show state |
| `GET` | `/api/music/v1/sources` | Connected sources with decks, tiers and last-seen times |
| `POST` | `/api/music/v1/ingest` | Body: one message object or an array. Same messages as WebSocket. A `source` object (`{ "id": ..., "name": ..., "kind": ... }`) must be given in every message, or the `X-Source-Id` header must be set. |

HTTP ingest is meant for bulky, infrequent data (track analysis uploads,
annotations) and for simple tools. Use the WebSocket for clocks and live data.

### 1.3 Common envelope

Every message is a JSON object:

```json
{ "type": "deck.state", "id": "optional-correlation-id", "atMs": 1734800000123, ... }
```

| Field | Meaning |
| --- | --- |
| `type` | **required**, message type (Section 2) |
| `id` | optional; if present the server answers with `ack` / `error` carrying the same `id` |
| `atMs` | source clock time (milliseconds, any monotonic or Unix epoch clock, but the same clock for the whole session) at which the data was valid. QLC++ estimates the clock offset from the stream (minimum of receive time − `atMs`), so send `atMs` as precisely as possible (sample time, not send time). |

Times inside a track are always **seconds from the start of the audio file**
(`...Sec`), independent of pitch. Beats are counted from the track's first beat
of the beat grid (beat index 0 = first grid beat).

---

## 2. Client → server messages

### 2.1 `hello` (required, once per connection)

```json
{
  "type": "hello",
  "protocol": 1,
  "source": {
    "id": "rekordbox-rs@studio-pc",
    "name": "rekordbox-rs",
    "kind": "dj",
    "version": "0.2.0"
  },
  "capabilities": ["deck.state", "mixer.state", "track.analysis", "live.features", "events", "analysis.onDemand"],
  "decks": [1, 2],
  "priority": 100,
  "atMs": 1734800000000
}
```

| Field | Meaning |
| --- | --- |
| `source.id` | **required**, stable id of the source instance |
| `source.kind` | `dj` (multi-deck mixer), `player` (single playback app, playlist mode), `analyzer` (offline analysis only), `metadata` (tags, annotations), `audio` (live audio features only), `control` (operator surface) |
| `capabilities` | what the source will send; `analysis.onDemand` means it accepts `analysis.request` |
| `priority` | tie-breaker when two sources describe the same deck/track (higher wins). Defaults: `dj` 100, `player` 80, `analyzer` 60, `metadata` 40, `audio` 20 |

### 2.2 `deck.state` (T1 clock + mix state, 20-60 Hz while playing, 2 Hz idle)

```json
{
  "type": "deck.state",
  "atMs": 1734800000456,
  "deck": 1,
  "trackId": "sha1:ab12…",
  "playing": true,
  "positionSec": 83.512,
  "rate": 1.02,
  "bpm": 126.48,
  "originalBpm": 124.0,
  "beat": { "index": 172.37, "inBar": 1, "barIndex": 43, "gridValid": true },
  "onAir": true,
  "isMaster": true,
  "volume": 1.0,
  "channelFader": 0.92,
  "crossfaderGain": 1.0,
  "trim": 0.8,
  "eq": { "low": 1.0, "mid": 1.0, "high": 0.7 },
  "filter": 0.0,
  "fx": [ { "type": "echo", "active": true, "amount": 0.4, "beats": 0.75 } ],
  "loop": { "active": false, "lengthBeats": 0, "startSec": 0, "endSec": 0 },
  "cueing": false,
  "keyLock": true,
  "scratching": false
}
```

| Field | Meaning |
| --- | --- |
| `deck` | **required**, deck number (1..n); a `player` uses 1 (and 2 for automix crossfades) |
| `playing`, `positionSec` | **required** |
| `rate` | playback speed factor (1.0 = original). Position advances by `rate` seconds per second |
| `bpm` | current (pitched) tempo; `originalBpm` the grid tempo |
| `beat.index` | absolute beat position on the grid (float, fraction = phase); `inBar` 1..beatsPerBar; `gridValid` false if the track has no reliable grid |
| `onAir`, `isMaster` | player flags (used when fader data is missing) |
| `channelFader`, `crossfaderGain`, `volume`, `trim` | linear 0..1 gains as audible at the master output (`crossfaderGain` = gain the crossfader curve gives this deck) |
| `eq.low/mid/high` | linear gain, 1.0 = unity, 0 = kill, up to ~2 for boost |
| `filter` | -1 (full low-pass) .. 0 (off) .. +1 (full high-pass) |
| `fx[]` | active effects: `type` one of `echo`, `delay`, `reverb`, `filter`, `flanger`, `phaser`, `roll`, `loop_roll`, `brake`, `spinback`, `gate`, `transform`, `pitch`, `noise`, `other`; `amount` 0..1, `beats` beat length if beat-synced |
| `loop` | active loop; a long loop stalls the timeline plan |
| `cueing` | deck is only in the headphones (never triggers light) |

QLC+ computes the audibility weight per deck as
`w = playing × volume × channelFader × crossfaderGain × (0.5 + 0.5 × min(1, eq.low))`
(missing factors = 1.0), and picks the lighting master and rhythm master as
described in the concept (Section 17.1).

### 2.3 `mixer.state` (optional, on change)

```json
{ "type": "mixer.state", "atMs": 1734800000456, "crossfader": -0.2, "masterLevel": 0.9,
  "decksOnLeft": [1], "decksOnRight": [2], "masterDeck": 1,
  "transition": { "state": "BLENDING", "progress": 0.4, "fromDeck": 1, "toDeck": 2, "type": "BLEND" } }
```

`transition` is an optional hint from software that knows the mix plan (automix,
sync). `state`: `NONE`, `BLENDING`, `CUTTING`. `type`: `BLEND`, `BASS_SWAP`,
`CUT`, `DROP_SWAP`, `ECHO_OUT`, `BRAKE`, `SLAM`.

### 2.4 `track.loaded` (on load, T2/T4 metadata)

```json
{
  "type": "track.loaded",
  "deck": 1,
  "track": {
    "id": "sha1:ab12…",
    "title": "Song", "artist": "Artist", "album": "Album",
    "genre": "Tech House", "tags": ["peak time", "vocal"], "comment": "PALETTE:UV_NIGHT NOSTROBE",
    "durationSec": 372.4, "bpm": 124.0, "key": "8A", "rating": 4, "year": 2021,
    "path": "D:/Musik/song.flac",
    "lightingBank": 7,
    "hasAnalysis": true
  }
}
```

`id` should be stable across sessions (content hash preferred, else library
id). `key` in Camelot notation (`1A`..`12B`) or musical notation (`Am`, `F#`).
`lightingBank` is the rekordbox lighting bank (0..8, Appendix A.3). The
`comment` and `tags` are also scanned for per-track annotations (Section 2.8).

### 2.5 `track.analysis` (T2/T3/T4, once per track, may be updated)

Everything is optional; send what exists. Arrays of numbers use the hop given
in the same object.

```json
{
  "type": "track.analysis",
  "trackId": "sha1:ab12…",
  "tier": 2,
  "analyzer": "rekordbox-anlz",
  "beatGrid": {
    "bpm": 124.0, "firstBeatSec": 0.112, "beatsPerBar": 4, "firstDownbeatIndex": 0,
    "tempoChanges": [ { "beatIndex": 512, "bpm": 125.0 } ],
    "beats": [ { "sec": 0.112, "inBar": 1 } ]
  },
  "phrases": [
    { "startSec": 0.112, "endSec": 31.08, "startBeat": 0, "lengthBeats": 64,
      "label": "Intro", "kind": 1, "mood": "high", "section": "INTRO",
      "fill": { "startSec": 29.1, "beats": 4 } }
  ],
  "sections": [ { "startSec": 0.112, "endSec": 31.08, "type": "INTRO", "occurrence": 1, "confidence": 0.9 } ],
  "rekordbox": { "mood": "high", "bank": 7, "endBeat": 1440 },
  "cues": [ { "sec": 61.0, "name": "DROP", "type": "hot", "color": "#ff0000" } ],
  "key": "8A", "mode": "minor",
  "keyChanges": [ { "sec": 250.0, "key": "9A" } ],
  "energy": { "hopSec": 0.5, "values": [0.1, 0.12], "low": [], "mid": [], "high": [] },
  "beatEnergy": [ [0.4, 0.2, 0.1] ],
  "stems": { "hopSec": 0.1, "drums": [], "bass": [], "vocals": [], "other": [] },
  "onsets": { "kick": [0.112, 0.596], "snare": [], "hat": [], "perc": [] },
  "events": [
    { "type": "DROP_HIT", "sec": 61.05, "confidence": 0.95 },
    { "type": "BUILD", "sec": 45.6, "endSec": 61.05, "confidence": 0.8 },
    { "type": "RISER", "sec": 53.0, "endSec": 61.0, "confidence": 0.7 },
    { "type": "CUT", "sec": 60.5, "endSec": 61.05 },
    { "type": "FILL", "sec": 59.0, "endSec": 61.05 },
    { "type": "IMPACT", "sec": 120.0, "strength": 0.8 },
    { "type": "VOCAL_IN", "sec": 70.0 }, { "type": "VOCAL_OUT", "sec": 92.0 },
    { "type": "KEY_CHANGE", "sec": 250.0 }
  ],
  "character": {
    "arousal": 0.8, "valence": 0.55, "aggressiveness": 0.3, "danceability": 0.9,
    "halfTime": false, "genreFamily": "HOUSE",
    "genres": [ { "name": "tech house", "confidence": 0.8 } ],
    "moods": ["euphoric", "dark"]
  },
  "curves": { "hopSec": 1.0, "arousal": [], "valence": [] },
  "patterns": {
    "overall": [
      { "startSec": 61.05, "endSec": 76.41, "id": "A", "variant": 0, "similarity": 1.0, "confidence": 0.92 },
      { "startSec": 91.77, "endSec": 107.13, "id": "A", "variant": 1, "similarity": 0.88, "confidence": 0.86 }
    ],
    "drums": [], "bass": [], "vocals": [], "other": []
  },
  "hooks": [
    { "layer": "other", "id": "h1", "startSec": 61.05, "endSec": 76.41, "prominence": 0.86, "confidence": 0.9,
      "notes": [ { "sec": 61.05, "lengthSec": 0.21, "pitch": 69, "strength": 0.9 } ] }
  ]
}
```

Field notes:

* `tier`: 2 = library/DJ analysis (grid, phrases, cues, key, energy preview);
  3 = deep analysis (stems, onsets, exact events, classifiers); 4 = human
  annotated. Send the highest tier that applies to the data you send. Several
  sources may contribute to the same `trackId`; QLC++ merges them with the
  precedence of the concept (Section 5.3).
* `phrases[].label`/`kind`/`mood` are the raw labels (rekordbox: mood `high`
  with `Intro/Up/Down/Chorus/Outro`, `mid`/`low` with
  `Intro/Verse/Bridge/Chorus/Outro`). QLC++ maps them to the section enum with
  the rules of Appendix A unless `section` is given explicitly.
* `sections[].type` uses the section enum: `SILENCE`, `INTRO`, `VERSE`,
  `PRE_CHORUS`, `BUILD`, `DROP`, `CHORUS`, `GROOVE`, `BREAKDOWN`, `BRIDGE`,
  `SOLO`, `OUTRO`. Other analyzer labels (Appendix B: `main 1`, `break`,
  `hook`, `refrain`, `interlude`, ...) are accepted and mapped.
* `energy.values` are 0..1 loudness/energy per hop (normalized per track or
  raw dB – raw values are normalized by QLC++). `low/mid/high` are band
  energies with the same hop. `beatEnergy` is the per-beat 3-band preview
  (rekordbox colour waveform), indexed by beat index.
* `stems.*` are activity levels 0..1 per hop for each stem.
* `onsets.*` are times in seconds.
* `events[].type`: `DROP_HIT`, `BUILD` (with `endSec`), `BREAKDOWN`, `RISER`,
  `DOWNLIFTER`, `FILL`, `CUT`, `IMPACT`, `VOCAL_IN`, `VOCAL_OUT`,
  `KEY_CHANGE`, `SOLO`. `confidence` 0..1 (default 0.8), `strength` 0..1.
* `patterns` (optional): parts of the song that repeat, for the whole mix and
  per stem. Spans with the same `id` get the same light; `variant` only
  changes the colours. All rules: `docs/music-mode/LIGHTSHOW-PACKAGE.md`,
  section 3.2.1.
* `sections[].intensity` (0..1) and `sections[].role` (`FAKE`, `FIRST`,
  `MAIN`, `FINAL`), `hooks[]`, `character.families`, `character.valencePct`,
  `character.arousalPct` and `character.warmth` are optional as well: sections
  3.2.2 to 3.2.4 of the same document. QLC++ estimates what is missing.
* `character.genreFamily` uses the families of the concept: `HOUSE`, `TECHNO`,
  `TRANCE`, `EDM`, `BASS`, `DNB`, `HARD`, `HIPHOP`, `RNB_SOUL`, `POP`, `ROCK`,
  `METAL`, `LATIN_AFRO`, `PARTY`, `BALLAD`, `AMBIENT`, `ORCHESTRAL`,
  `UNIVERSAL`. Free-text `genres`/`tags` are mapped by keyword.

**Offline packages**: the same analysis can be delivered in a file instead
of a message. Stem Mixer packages (`.smpkg`) with the light show extension
carry it as `lightshow.json` plus a playable mixdown; QLC++ imports them into
the Music Mode playlist and matches them to live tracks. Spec:
`docs/music-mode/LIGHTSHOW-PACKAGE.md`.

### 2.6 `live.features` (T0 live audio, 30-60 Hz)

Analysis of what is audible right now (master output, or per deck).

```json
{
  "type": "live.features",
  "atMs": 1734800000470,
  "scope": "master",
  "rms": 0.42, "rmsDb": -12.3,
  "bands": { "sub": 0.6, "low": 0.55, "mid": 0.3, "high": 0.2 },
  "brightness": 0.35,
  "onsets": { "kick": 0.9, "snare": 0.0, "hat": 0.4 },
  "flux": 0.7,
  "bpm": 126.5, "bpmConfidence": 0.8, "beatPhase": 0.03, "downbeat": true
}
```

`scope`: `master` or `deck:<n>`. Values are 0..1 (normalized by the sender or
raw; QLC++ normalizes over a 60 s window). `onsets.*` are onset strengths
detected in this frame (0 = none). If the source has no audio analysis, QLC++
falls back to its own audio input (QLC+ audio input device).

### 2.7 `event` (instant live events)

```json
{ "type": "event", "atMs": 1734800000470, "deck": 1, "event": "CUT", "confidence": 0.9,
  "data": { "lengthBeats": 1 } }
```

Live events that the source detects or knows the moment they happen:
`BEAT`, `DOWNBEAT`, `KICK`, `SNARE`, `HAT`, `PERC`, `IMPACT`, `CUT`, `DROP_HIT`,
`RISER`, `DOWNLIFTER`, `FILL`, `VOCAL_IN`, `VOCAL_OUT`, `DJ_FX`
(`data.type` = `hpf`, `lpf`, `echo_out`, `loop_roll`, `brake`, `spinback`,
`eq_low_kill`, `eq_low_back`, `reverb`, `scratch`, `amount` 0..1),
`TRACK_START`, `TRACK_END`, `SILENCE`.

### 2.8 `track.annotations` (T4)

```json
{ "type": "track.annotations", "trackId": "sha1:ab12…",
  "annotations": ["NOSTROBE", "PALETTE:UV_NIGHT", "GENRE:TECHNO", "ENERGY:+1", "MOMENT:FIRST_DANCE"],
  "sections": [ { "sec": 61.0, "type": "DROP" }, { "sec": 120.0, "type": "BREAKDOWN" } ],
  "hits": [ { "sec": 200.0, "type": "HIT" }, { "sec": 210.0, "type": "CUT" } ] }
```

Annotations override analysis (concept Section 18.4). Cue names `DROP`,
`BUILD`, `BREAK`, `CHORUS`, `VERSE`, `OUTRO`, `HIT`, `CUT` in
`track.analysis.cues` are treated the same way.

### 2.9 `control` (operator surfaces)

```json
{ "type": "control", "action": "moment", "value": "SPEECH" }
```

| `action` | `value` |
| --- | --- |
| `blackout`, `house_lights`, `hold_look`, `movement_freeze`, `safe_mode`, `color_lock`, `dj_spot`, `auto` | `true` / `false` (latch) |
| `strobe`, `blinder`, `fog` | `true` while held, `false` on release (hard max durations apply) |
| `grand_master`, `excitement`, `movement_size` | 0..1 |
| `energy_bias` | -2..+2 |
| `pattern_variance`, `colour_variance`, `energy`, `pulse`, `darkness`, `speed`, `led_bars` | 0..1, or `"auto"`: the live sliders of the widget. A number stays, also for the next songs, until `"auto"` |
| `flash_limit` | flashes per second, 0..3 (more only with expert flash rates in the preset), or `"auto"` |
| `controls_auto` | `true`: all live sliders back to automatic |
| `force_build` | bars (4, 8, 16) |
| `arm_drop`, `next_variation` | `true` (`next_variation`: `"small"` or `"big"`) |
| `moment` | `SPEECH`, `FIRST_DANCE`, `ENTRANCE`, `CAKE`, `COUNTDOWN`, `LAST_SONG`, `SLOW_SONG`, or `NONE` to release |
| `genre_override` | genre family or `AUTO` |
| `venue_profile` | `HOME`, `EVENT`, `CLUB`, `STAGE` |
| `palette_lock` | palette id or `NONE` |
| `visuals` | `true` / `false`: open or close the windows on all screens (for a dark screen use `screens_blackout`) |
| `screens_blackout`, `follow_light_blackout`, `visual_safe_mode`, `camera_hold` | `true` / `false` (latch), screens only |
| `visual_master` | 0..1: brightness of all screens, until it is changed in the Visuals widget |
| `scene_lock` | keeps one world on the screens, or `NONE` to release: `VOID`, `TUNNEL`, `GEOMETRY`, `LATTICE`, `PARTICLES`, `FLUID`, `COSMOS`, `KALEIDO`, `FRACTAL`, `LIQUID`, `ORGANIC`, `GLITCH`, `SPECTRUM`, `RIG_ECHO`, `BOKEH`, `EMBERS`, `RAIN`, `UNDERWATER`, `HORIZON`, `MONOLITH`, `CUBE_FIELD`, `CRYSTAL`, `VORONOI`, `CIRCUIT`, `ORBITALS`, `SPIRAL`, `WARP`, `CITY_FLY`, `CANYON`, `FIREWORKS`, `LIGHTNING_ARC`, `PLASMA`, `FIRE`, `DISCO_BALL`, `LASER_SIM`, `ASCII`, `DATA_STREAM`, `SYNTHWAVE`, `DANCE_FLOOR`, `OIL_LIGHTS`, `WAVEFORM`, `RIDGELINE`, `PAD_GRID`, `PIANO_ROLL`, `STEM_ORBS`, `OSCILLOSCOPE`, `BEAM_CATHEDRAL`. `LOGO_SCENE` needs a logo in the settings. `TYPO_SCENE` and `POSTER` need texts, which the screens do not show yet: they are ignored |
| `visual_night` | part of the evening for the choice of the pictures: `OFF`, `WARMUP`, `PEAK`, `AFTERHOURS`, `CLOSING` |
| `visual_event` | `NONE`, `BIRTHDAY`, `WEDDING`, `NEW_YEAR` |
| `surface` | `{ "id": 2, "enabled": false }`: switch one screen on or off (ids: `visuals.surfaces` of the show state) |

`speed` always stays in time with the song: below 0.34 half time (a change
every 2 beats), up to 0.67 normal (every beat), above that double time (every
half beat).

The screens follow the controls of the lights as well: `blackout` (unless
`follow_light_blackout` is off), `house_lights`, `hold_look`,
`movement_freeze`, `safe_mode`, `dj_spot`, `strobe`, `blinder`,
`grand_master`, `next_variation`, the live sliders and the moments. `auto`
`true` also releases `scene_lock` and `camera_hold`.

Example: SongRequest sends `moment SPEECH` while an announcement is running.

### 2.10 `goodbye`

Optional, sent before closing. QLC++ also drops a source after 3 s without
messages; its decks fade out of the mix.

---

## 3. Server → client messages

| Type | Payload |
| --- | --- |
| `welcome` | `{ "protocol": 1, "server": "QLC+ <version>", "sessionId": "…", "serverTimeMs": 1734800000000, "accepted": ["deck.state", …] }` |
| `ping` | `{ "serverTimeMs": … }` – answer with `pong` `{ "serverTimeMs": <echo>, "atMs": <your clock> }` (used for clock offset) |
| `ack` | `{ "id": "<your id>" }` |
| `error` | `{ "id": "<your id, if the message had one>", "error": "<human readable reason, e.g. unknown message type: foo>" }` |
| `analysis.request` | `{ "trackId": "…", "deck": 1, "wants": ["beatGrid", "phrases", "energy", "events"] }` – sent when a loaded track has no analysis and the source announced `analysis.onDemand` |
| `show.state` | sent ~5 Hz to clients that subscribed with `{ "type": "subscribe", "events": ["show.state"] }`: `{ "tier": 2, "section": "DROP", "energyBand": 5, "look": "DROP_DRIVE", "palette": { "id": "UV_NIGHT", "colors": ["#3a00ff", …] }, "lightingMaster": 1, "bpm": 126.5, "pattern": "A", "style": "CLUB", "power": 0.82, "controls": { "energy": { "value": 0.8, "auto": 0.8, "max": 1, "manual": false }, … } }` – lets DJ software display what the lights do. Only sent while a Live Music widget runs the Music Mode engine (otherwise `GET /api/music/v1/state` returns an empty `show`) |

`show.state` and `GET /api/music/v1/state` (`show`) carry an optional `visuals`
object while the workspace has screens:

```json
"visuals": {
  "enabled": true, "supported": true, "output": "SHOW",
  "scene": "PARTICLES", "variant": 1, "coupling": "COMPLEMENT", "camera": "DOLLY",
  "inputProfile": "FULL", "surfacesOnline": 1,
  "surfaces": [ { "id": 1, "name": "LED wall", "type": "LED_WALL", "role": "MAIN",
                  "enabled": true, "online": true, "issue": "" } ],
  "fps": 60, "quality": "HIGH",
  "screensBlackout": false, "followLightBlackout": true, "visualMaster": 1,
  "visualSafeMode": false, "cameraHold": false, "sceneLock": "NONE",
  "night": "OFF", "event": "NONE", "look": "NONE", "distribution": "CLONE"
}
```

`output`: `BLACK`, `IDLE`, `SHOW`, `PUNT` (emergency picture). `look` is a
ready-made combination that runs (`EIGHTIES`, `KEY_CHANGE_LIFT`, ...), `distribution`
how the picture spreads over several screens. `issue` tells in
words why a screen is not online. `fps` and `quality` (`LOW`, `MEDIUM`, `HIGH`)
are only there while windows are open. The screens follow the music of the Live
Music widget, also while its LIVE switch is off; then they never flash.

---

## 4. Tier and fusion rules (summary)

* A deck with only `deck.state` (clock) is **T1**. With `track.analysis`
  tier 2 it is **T2**, with stems/onsets/events tier 3 it is **T3**, with
  annotations **T4**. Without any deck clock QLC++ runs **T0** from
  `live.features` or its own audio input.
* Precedence: operator `control` > annotations > live audio reality check
  (energy, bass presence, cuts, filters) > T3 > T2 > external metadata >
  live inference (concept Section 5.3).
* Clock: deck beat grid (`deck.state.beat` or analysis `beatGrid` +
  `positionSec`) over live beat tracking.
* Lighting master: highest audibility weight with 0.15 margin and 1 beat hold,
  switched on the next downbeat. Rhythm master: highest `w × low presence`.
* Sources that stop sending for 3 s are dropped (fail-safe: the show fades to
  IDLE within 2 s if nothing remains).

---

## 5. Minimal client examples

Python (`websockets`):

```python
import asyncio, json, time, websockets

async def main():
    async with websockets.connect("ws://127.0.0.1:9740/api/music/v1/ws") as ws:
        await ws.send(json.dumps({"type": "hello", "protocol": 1,
            "source": {"id": "demo", "name": "Demo player", "kind": "player"},
            "capabilities": ["deck.state"]}))
        print(await ws.recv())
        start = time.time()
        while True:
            pos = time.time() - start
            await ws.send(json.dumps({"type": "deck.state", "atMs": int(time.time() * 1000),
                "deck": 1, "playing": True, "positionSec": pos, "bpm": 128.0,
                "beat": {"index": pos * 128 / 60}}))
            await asyncio.sleep(0.03)

asyncio.run(main())
```

curl (analysis upload):

```bash
curl -X POST http://127.0.0.1:9740/api/music/v1/ingest \
  -H "Content-Type: application/json" -H "X-Source-Id: my-analyzer" \
  -d '{"type":"track.analysis","source":{"id":"my-analyzer","kind":"analyzer"},
       "trackId":"sha1:ab12","tier":3,"events":[{"type":"DROP_HIT","sec":61.05}]}'
```
