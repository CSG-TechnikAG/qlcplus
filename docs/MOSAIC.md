# MOSAIC in QLC++

QLC++ is the lighting side of [MOSAIC](https://github.com/CodeRebelsAlliance/mosaic_protocol): it receives what other apps play, how it is mixed and what comes next, and turns it into light. It does not need the audio itself.

| | |
| --- | --- |
| Status | Contract for the implementation. **Nothing of MOSAIC exists in this repo yet.** |
| Written against | commit `562c917f`, MOSAIC protocol `1.0` (draft), analysis format `1` |
| Applies to | The widget UI (`ui/`). The QML UI (`qmlui/`) has no Music Mode and gets no MOSAIC |

This document only says how QLC++ fills the protocol. General rules are linked: [SPEC.md](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md) and [ANALYSIS.md](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/ANALYSIS.md). Files without a path are in `engine/src/musicmode/`; `musicdataserver.cpp` is in `ui/src/`, `vclivemusic.cpp` in `ui/src/virtualconsole/`. Line numbers belong to the commit above. **Exists** = in the code today, **new** = to be built.

## 1. Role and profiles
- `peer.app` is `qlcplusplus`, `peer.purposes` is `["lighting"]`, default port **9753**.
- Profiles ([SPEC 16](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#16-conformance)): Core, Host, Light. QLC++ connects to AudioRouter, SongRequest and re-rekorbox as a client. It is also a host: other apps can connect to it, and the CRAP+ player in a browser on the same PC does so directly. The direction of the connection makes no difference for anything below.
- QLC++ has **no endpoints**, so it offers no `nowPlaying` either. It offers topics and controls, and it uses `plays`, `timeline`, `analysis`, `live`, `roomLight`, `ambilight` and `room` of the other peer. For this it needs only the right `read` there.
- **The Music Data API v1 (`MUSIC-MODE-API.md`, port 9740) stays unchanged** and can run at the same time. MOSAIC does not produce v1 messages internally. It writes the internal model directly, because v1 cannot express a horizon, future events, loops, stems, play ids or film light.

## 2. Integration
### 2.1 The way of the data
```
socket ── I/O thread ── GUI thread ───────────────────────────────────────────────────────────
MosaicTransport ► MosaicSession ► MosaicAdapter ► SourceRegistry ► StateBuilder ► ShowDirector ► Renderer ► DMX
 (new)             (new)           (new)           (exists, extended)              (exists, small changes)
                                      └──────────► FilmLight (new) ──────────────────────────────┘
```

### 2.2 Files
| File | State | Task |
| --- | --- | --- |
| `mmmosaic.{h,cpp}` | new | Pure functions without network: automation curves, segment formula, enum tables, analysis document → `TrackAnalysis`, choice of endpoints. Can be tested in `engine/test/musicmode` |
| `mmforecast.{h,cpp}` | new | `Forecast`: list of the next boundaries, hits and changes of the leading play in local time (5.6) |
| `mmfilm.{h,cpp}` | new | `FilmLight`: room light, ambilight and film effects → light per fixture (5.9) |
| `ui/src/mosaic/mosaictransport.{h,cpp}` | new | Host and client, WebSocket and polling, scopes, origins, limits. Lives in the I/O thread |
| `ui/src/mosaic/mosaicsession.{h,cpp}` | new | Handshake, password, rights, clock, subscriptions, requests. Lives in the I/O thread |
| `ui/src/mosaic/mosaicadapter.{h,cpp}` | new | Keeps the received state, evaluates it for every frame, writes it into the registry |
| `ui/src/mosaic/mosaicnode.{h,cpp}` | new | Singleton: settings, owns the I/O thread, offered topics and controls |
| `ui/src/mosaic/mosaicdialog.{h,cpp}` | new | Settings and connections (3) |
| `mmsources.{h,cpp}`, `mmstate.{h,cpp}` | change | New fields and rules of section 5 |
| `mmdirector.{h,cpp}`, `mmrender.cpp`, `mmtypes.{h,cpp}` | change | Song seed, fog rule, film look, themes, getter for `m_colorLock` |
| `mmpackage.{h,cpp}` | change | `TrackLibrary::match` accepts a list of ids |
| `musicdataserver.{h,cpp}` | change | Microsecond clock, scheduled events, consumer signal, defects of 11.1. No change of the v1 messages |
| `ui/src/app.cpp:1515`, `vclivemusic.cpp:1902` | change | Create `MosaicNode` after `MusicDataServer`; call the adapter at the start of `renderConcept` |
| `engine/src/CMakeLists.txt`, `ui/src/CMakeLists.txt` | change | New files. No new Qt module: `Network` and `WebSockets` are already linked |

### 2.3 Threads and lifecycle
- Registry, state builder, director and renderer run in the GUI thread; one frame every 33 ms (`vclivemusic.cpp:575`).
- The GUI thread can stand still for seconds, for example while a project is loaded or a native dialog is open. `pong` must be sent at once and a connection is dead after 8 s ([SPEC 3.3](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#33-keep-alive-and-clock)). So sockets, clock, JSON parsing, fragments and the conversion of analysis documents run in **one new I/O thread**. It hands over finished, immutable value objects through queued signals.
- **Never in the GUI thread:** parsing of `analysis` (up to 4 MiB), PBKDF2, waiting for a reply. PBKDF2 runs in the I/O thread before the clock samples are taken; the key is kept, so it is computed once per host and salt.
- `MosaicNode` starts at app start if `mosaic/enabled` is on and sends `bye` (`shutdown`) in its destructor. It works without a Live Music widget; then no lighting controls are offered.
- Clock ([SPEC 5.1](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#51-clock)): `QElapsedTimer::nsecsElapsed() / 1000` of `MusicDataServer::m_clock`. `nowMs()` (`musicdataserver.cpp:100`) uses the same timer, so both values fit together.

**Libraries:** only Qt. `QWebSocketServer::handleConnection()` for sockets whose HTTP head was checked first (as today in `musicdataserver.cpp:276-291`), `QWebSocket` and `QNetworkAccessManager` as client, `QPasswordDigestor::deriveKeyPbkdf2` and `QMessageAuthenticationCode` for the password. DNS-SD has no Qt class; a small mDNS sender and browser on `QUdpSocket` is part of phase 5. The new HTTP code is separate from the v1 server, because v1 answers every request with `Access-Control-Allow-Origin: *` (`musicdataserver.cpp:328`), which MOSAIC forbids ([SPEC 4.4](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#44-web-pages)).

## 3. Settings
Stored in `QSettings`, like the v1 settings. Shown in a new dialog "Connections (MOSAIC)", opened from the group "Live data" in the Live Music properties (`vclivemusicproperties.cpp:537`).

| Key | Default | Meaning |
| --- | --- | --- |
| `mosaic/enabled` | `false` | MOSAIC as a whole, host and client |
| `mosaic/peerId` | created once | Own `peer.id` |
| `mosaic/name` | `QLC++ on <computer>` | `peer.name` |
| `mosaic/port` | `9753` | Port for `local` and `lan`. In use: error in the dialog, no other port |
| `mosaic/lan` | `false` | Accept scope `lan` |
| `mosaic/internet`, `mosaic/internetPort` | `false`, `0` = off | Accept scope `internet`, on a separate port for a proxy ([SPEC 4.2](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#42-scopes)) |
| `mosaic/key`, `mosaic/salt`, `mosaic/iterations` | none, –, `200000` | Host password as derived key ([SPEC 4.3](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#43-password)). Warning if internet is on without a password |
| `mosaic/origins` | empty | Allowed web pages. A refused origin appears in the dialog with an "Allow" button; `null` cannot be allowed |
| `mosaic/rights/<scope>` | table in [SPEC 4.5](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#45-rights) | Rights per scope |
| `mosaic/hidden/internet` | empty | Topics and controls that are never offered in scope `internet` |
| `mosaic/peers` | empty | List of hosts: address, encrypted, enabled, rights, light offset, and the derived key with its salt. If the host sends another salt, QLC++ asks for the password again |
| `mosaic/peers/<id>/lightOffsetMs` | `0` | -500..500. Positive = light later. For sound systems whose delay the sender does not know |
| `mosaic/source` | `auto` | `auto` ([SPEC 14](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#14-several-sources-for-the-same-sound)) or a fixed list of `<peer id>/<endpoint id>` |
| `mosaic/replaceV1` | `true` | v1 sources with the same song as a MOSAIC play are ignored (5.8) |
| `mosaic/film/enabled` | `true` | Room light, ambilight and film effects |
| `mosaic/film/ambilight`, `mosaic/film/effects` | `0.5`, `0.6` | Strength 0..1, `0` = off |
| `mosaic/film/normalLevel` | `0.6` | Warm white level for `normal` |
| `mosaic/film/mirror` | `false` | Swaps left and right (8.2) |

## 4. Describe
- **Endpoints:** none.
- **Topics:** `lighting`, `room` (`get`, `subscribe`), `controls` (basic).
- **Controls:** table in section 9. Offered only while a Live Music widget with the concept engine exists. The first and the last widget, a change of the engine or of the preset cause a new `describe`.
- With several widgets a control acts on **all** of them, because every widget reads the same queue (`musicdataserver.cpp:712`). Reported values come from the first widget whose show is switched on, otherwise from the first one.

Complete example for a connection with the right `critical`, home use without a fog machine:

```json
{
  "type": "describe",
  "revision": 3,
  "endpoints": [],
  "topics": [
    { "name": "lighting", "access": ["get", "subscribe"] },
    { "name": "room", "access": ["get", "subscribe"] },
    { "name": "controls", "access": ["get", "subscribe"], "basic": true }
  ],
  "controls": [
    { "name": "lighting.blackout", "kind": "value", "value": { "type": "boolean" }, "right": "critical" },
    { "name": "lighting.master", "kind": "value", "value": { "type": "number", "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "lighting.moment", "kind": "value", "value": { "type": "string", "enum": ["NONE", "SPEECH", "FIRST_DANCE", "ENTRANCE", "CAKE", "COUNTDOWN", "LAST_SONG", "SLOW_SONG"] }, "right": "control" },
    { "name": "lighting.strobe", "kind": "momentary", "value": { "type": "boolean", "description": "At most 4 s, then 4 s pause" }, "right": "critical" },
    { "name": "x-qlcplusplus.blinder", "kind": "momentary", "value": { "type": "boolean", "description": "At most 2 s, then 4 s pause" }, "right": "critical" },
    { "name": "x-qlcplusplus.houseLights", "kind": "value", "value": { "type": "boolean" }, "right": "critical" },
    { "name": "x-qlcplusplus.safeMode", "kind": "value", "value": { "type": "boolean" }, "right": "critical" },
    { "name": "x-qlcplusplus.auto", "kind": "value", "value": { "type": "boolean" }, "right": "control" },
    { "name": "x-qlcplusplus.holdLook", "kind": "value", "value": { "type": "boolean" }, "right": "control" },
    { "name": "x-qlcplusplus.movementFreeze", "kind": "value", "value": { "type": "boolean" }, "right": "control" },
    { "name": "x-qlcplusplus.colorLock", "kind": "value", "value": { "type": "boolean" }, "right": "control" },
    { "name": "x-qlcplusplus.djSpot", "kind": "value", "value": { "type": "boolean" }, "right": "control" },
    { "name": "x-qlcplusplus.excitement", "kind": "value", "value": { "type": "number", "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.movementSize", "kind": "value", "value": { "type": "number", "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.energyBias", "kind": "value", "value": { "type": "integer", "minimum": -2, "maximum": 2 }, "right": "control" },
    { "name": "x-qlcplusplus.energy", "kind": "value", "value": { "type": ["number", "null"], "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.pulse", "kind": "value", "value": { "type": ["number", "null"], "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.darkness", "kind": "value", "value": { "type": ["number", "null"], "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.speed", "kind": "value", "value": { "type": ["number", "null"], "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.ledBars", "kind": "value", "value": { "type": ["number", "null"], "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.patternVariance", "kind": "value", "value": { "type": ["number", "null"], "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.colourVariance", "kind": "value", "value": { "type": ["number", "null"], "minimum": 0, "maximum": 1 }, "right": "control" },
    { "name": "x-qlcplusplus.genre", "kind": "value", "value": { "type": ["string", "null"], "enum": ["UNIVERSAL", "HOUSE", "TECHNO", "TRANCE", "EDM", "BASS", "DNB", "HARD", "HIPHOP", "RNB_SOUL", "POP", "ROCK", "LATIN_AFRO", "PARTY", "BALLAD", "AMBIENT", "ORCHESTRAL", null] }, "right": "control" },
    { "name": "x-qlcplusplus.palette", "kind": "value", "value": { "type": ["string", "null"], "enum": ["ICE_BLUE", "DEEP_OCEAN", "SUNSET", "GOLDEN_HOUR", "INFERNO", "RED_MONO", "PURE_WHITE", "ACID", "ROYAL", "CANDY", "TROPICAL", "FOREST", "UV_NIGHT", "NEON_CLASH", "RAINBOW_PARTY", "MIDNIGHT_ROSE", null] }, "right": "control" },
    { "name": "x-qlcplusplus.nextVariation", "kind": "action", "params": { "type": "object", "properties": { "size": { "type": "string", "enum": ["small", "big"] } } }, "right": "control" },
    { "name": "x-qlcplusplus.forceBuild", "kind": "action", "params": { "type": "object", "required": ["bars"], "properties": { "bars": { "type": "integer", "enum": [4, 8, 16] } } }, "right": "critical" },
    { "name": "x-qlcplusplus.armDrop", "kind": "action", "right": "critical" },
    { "name": "x-qlcplusplus.cancelForced", "kind": "action", "right": "control" }
  ]
}
```

## 5. Plays and timeline
QLC++ sends no timeline. This section is the central one: how received timelines become the internal model.

### 5.1 Which plays count
`MosaicAdapter` subscribes at every peer to `plays`, to `timeline` of all `out` endpoints that offer it, and to `room`. It subscribes to `live`, `analysis`, `roomLight` and `ambilight` only for what was chosen. Peers with only `in` endpoints or other lighting apps are not subscribed.

1. Candidates in `auto`: `out` endpoints with a timeline, without the roles `cue`, `microphone`, `voice`, `recording` and `system`. Endpoints with `audible: true` come first. The others are candidates only if none of the connected peers has an audible endpoint ([SPEC 14](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#14-several-sources-for-the-same-sound), rule 3).
2. The rules of [SPEC 14](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#14-several-sources-for-the-same-sound) (`partOf`, longest `via`, order) decide **per play id and media type** from which endpoint a play is taken. A choice stays until its endpoint disappears; then the next one takes over **without** a song change, because the play id is the same.
3. A fixed list in `mosaic/source` replaces step 1. This is needed if a headphone output is also `audible`.
4. By `content.kind`:

| `kind` | Treatment |
| --- | --- |
| `song`, `clip`, `ad`; `unknown` with an analysis | Deck: takes part in 5.3 to 5.6 |
| `movie`, `episode` | Film light (5.9). **Never a deck, and its sound never drives the music show** |
| `sound`, `speech` | No light of its own. It is contained in `live` |
| `live`; `unknown` without an analysis | T0 (5.7). If the timeline has a locked `beatClock`, a deck of tier T1 |

### 5.2 Play id → deck and track change
Exists: a song change is "the text `trackId` of the leading deck differs from the last frame" (`mmstate.cpp:332-344`).

| MOSAIC | Internal model |
| --- | --- |
| Peer | `SourceInfo` with the id `mosaic:<peer id>`, `kind` `mosaic`, priority 110: above v1 `dj` (100), below the own playlist (120) |
| Play | One `DeckState`. `deck` = number from `slot` (`deck2` → 2) or the smallest free number; fixed for the life of the play |
| `play` | `DeckState::trackId` = `play:<uuid>`: key for state, analysis and song change |
| `content.ids[0]`, else artist and title | **new** `TrackInfo::contentKey`: the same song looks the same every time |
| `title`, `artists`, `album`, `genres`, `durationSec` | `TrackInfo`, artists joined with `, ` |
| All `content.ids` | **new** `TrackInfo::ids`, for the package library and for 5.8 |

- The same song played twice, or on two decks, now causes a change. Two unknown songs do too.
- `ShowDirector::onTrackChange` (`mmdirector.cpp:480`) must take its seed from `contentKey` if there is one, otherwise the look of a song would be random at every start. With a `contentKey` the seed is not mixed with the time (`:481-482`), except in variety mode. The seed alone is not enough: `choosePalette` avoids the last two palettes (`mmprofiles.cpp:175-205`), so an immediate repeat would get other colours. Therefore the director remembers the chosen palette per `contentKey` and uses it again, except in variety mode. If a song is recognised later, title and ids are updated, but palette and seed stay until the play ends.
- `trackChanged` is triggered only once per play id. Today a gap in the data clears `m_prevTrackId`, and the return of the same song looks like a new one.
- `trackInfo` and analysis of a play are deleted 30 s after it has left `plays` (new `SourceRegistry::forgetTrack`).

### 5.3 Timeline → position and beat
The timeline is stored in the sender's time. The adapter computes once per frame, before `render()` (`vclivemusic.cpp:1916`):

```
x = own time + offset(peer) - lightOffsetMs * 1000
```

`offset` is the filtered value of [SPEC 5.1](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#51-clock). All formulas of [SPEC 9.2](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#92-timeline) and [SPEC 9.3](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#93-mix) are evaluated at `x`, and the results are written with `setDeckState()`, exactly as the built-in playlist does (`musicplaylistplayer.cpp:607-641`).

| MOSAIC at `x` | `DeckState` |
| --- | --- |
| Segment with `t <= x < end`, `state` `playing`, `rate` ≠ 0 | `playing = true` |
| `state` `paused` or `buffering`, or `rate` 0 | `playing = false`, `trackId` stays: the existing calm look `PAUSED` |
| `stopped`, empty list | Decks are removed: the existing look `STOPPED` |
| Segment formula with `loopSec` | `positionSec`. `localMs` = now, so the limit of 2.5 s in `positionAt` (`mmsources.cpp:528`) does not matter |
| `rate` | `rate`; **new**: the state builder uses the absolute value for the tempo (today a negative rate counts as 1.0, `mmstate.cpp:768`). Backwards produces no events (`mmstate.cpp:1334`) |
| `loopSec`, `mix.effects` with `scratch` | `loopActive`, `loopLengthBeats` = length × tempo / 60, `scratching` |
| Other segment than in the last frame, position not continuous | **new** `jumped`: no beat edges and no events of the skipped part |
| `accuracyMs` | Above 50: `clockConfidence` at most 0.7. Above 150: at most 0.4, so no accents on the beat |

**Beat clock.** Order: `grid` of the analysis with the position (confidence 1.0) → `beatClock` of the timeline, if `locked` → `live.bpm` → own beat tracking (exists, `mmstate.cpp:725-802`). `beatClock.beat` MUST NOT be written to `beatIndex` if there is a grid: it counts from any start value, and `beatIndex` wins over the grid today (`mmstate.cpp:741`), so sections and beats would have different zero points. Without a grid: `beatIndex` = `beat` extrapolated to `x`, `inBar` = whole part of `beatInBar`, `bpm` as sent.

### 5.4 Mix → weight and lighting master
Exists (`mmstate.cpp:481-489`): `w = channelFader * crossfaderGain * volume * (0.5 + 0.5 * eqLow)`, each factor at most 1.

| MOSAIC at `x` | `DeckState` | Remark |
| --- | --- | --- |
| `mix.gain` × `outputGain` | `volume` | Evaluated curve |
| `channels` ([SPEC 9.4](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#94-channels)) | `channelFader` | Largest `gain` × `mix.gain` over all channels except `LFE`. Not contained in any channel: 0 |
| `bands` | `eqLow`, `eqMid`, `eqHigh` | Mean gain, weighted by octaves, in 40–250, 250–4000 and 4000–16000 Hz |
| `highpassHz` | effect `FxHighPass`, amount `clamp01(log2(f/20) / log2(100))` | 20 Hz = 0, 2 kHz = 1 |
| `lowpassHz` | effect `FxLowPass`, amount `clamp01(log2(20000/f) / log2(100))` | 20 kHz = 0, 200 Hz = 1. Both filters at once are possible |
| `stems` | **new** `stemGain[drums, bass, vocals, other]` | Multiplies the stem curves and the energy of the band. `drums` below 0.3: no kick, snare and hat events. `instrumental` applies to all but `vocals` |
| `effects` | `fx` | Table below |
| `levelGain`, `keyShift`, `keyLock` | – | No light: they do not change how loud a song is meant to be |
| `mix` missing, or `gain` in `unknown` | `volume` 1.0 | The leading play stays leading until it ends |

`echo`, `delay` → `FxEcho`; `reverb` → `FxReverb`; `roll` → `FxLoopRoll` with `beats`; `gate` → `FxGate`; `brake` → `FxBrake`; `spinback` → `FxSpinBack`; `scratch` → `FxScratch`; all others → `FxOther` (no effect). Missing `amount` = 1.

**Lighting master.** The existing rule (margin 0.15, one beat, next downbeat; `mmstate.cpp:607-654`) stays for changes that nobody announced. New for changes that lie **within the horizon**: the adapter searches the first time from which another play stays 0.15 above the leading one until the end of the known mix. The lead moves exactly there, or on the next downbeat of the new play if none is within half a beat. The drop at this moment MUST be fired: today the section hit is suppressed in the frame of a track change (`s.trackChanged == false`, `mmstate.cpp:1343`). The transition fields use segments: incoming is the play whose first segment starts later, not the one with the smaller position in the song (`mmstate.cpp:711`).

### 5.5 The horizon: "unknown" is not "the end"
Today every analysis is taken as complete. New: each statement about the future has one of three levels.

| Level | When | Allowed uses |
| --- | --- | --- |
| **known** | Up to `t + horizonMs`, segment `planned` or `likely`, and within the `coverage` of the part | Everything, also what cannot be undone: fog before a drop, darkness on the last beat of a build, planned lead change |
| **likely** | After the horizon, in a segment that goes on or follows | What fades back if it was wrong: brightness before a bigger section, riser strobe, denser haze, build progress |
| **unknown** | No segment, no analysis, only `suggested` | Nothing. The section that runs now goes on |

What the functions must do:

| Function | Today | New |
| --- | --- | --- |
| `Curve::at`, `Curve::mean` (`mmsources.cpp:130-156`) | Outside the data the first or last value applies | Curve has a start and gaps; outside "unknown", so the live value is used |
| `StateBuilder::update` (`mmstate.cpp:375`) | Structure for the whole song or none | Asked for the current position: inside a known section `computeSectionPlanned`, otherwise `computeSectionInferred` |
| `computeSectionPlanned` (`:1050-1075`) | Before the first section `INTRO`, in every gap and after the last one `OUTRO`, then `SILENCE` | `INTRO` only from content time 0 to the first section with `coverage` from 0; `OUTRO` only if the end of the content is covered. Otherwise not called |
| `computeSectionPlanned` (`:1084-1094`) | Last section: next is `OUTRO`, last of its kind | Next `UNKNOWN` (`SecUnknown`), `isLastOccurrence` -1, unless `coverage` and segment reach the end |
| `computeSectionPlanned` (`:1108`) | Build without a following drop = "fake build" (0) | -1 if the next section is unknown. The director handles -1 already: no riser strobe |
| `computeSectionPlanned` (`:1123-1146`) | Next hit searched in content time | Taken from `Forecast` (5.6), with its level |
| `computeSectionInferred` (`:1153`) | Starts from its own last state | On the change from planned to inferred it starts with the section shown last |
| `update` (`:372`) | Nothing plays = `STOPPED` | If the peer says `playing` but no segment covers `x`, the last state runs on for up to 5 s, then T0 |
| `computeEvents` (`:1382-1398`, `:1420`) | Any onset list switches off the kicks derived from the grid | Only inside the `coverage` of the onsets |
| `ShowDirector::handleAtmosphere` (`mmdirector.cpp:3092`) | Fog for every planned drop | Only for a **known** hit |

The end is real only if the last segment ends before `t + horizonMs` and nothing follows ([SPEC 9.2](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#92-timeline)). Then the last section is `OUTRO` and the show stops. v1 decks have no horizon; for them everything counts as known and complete, as today.

**Every situation:**

| Situation | Result in QLC++ |
| --- | --- |
| Player, whole song or queue | All levels known. Same show as with a complete v1 analysis; the first section of the next song is prepared |
| DJ, a few seconds, then `likely` | Slow changes use the `likely` part. Fog and pre-drop darkness start only when the hit comes inside the horizon |
| Horizon shorter than one beat | No darkness before the drop. The hit itself still comes on time, because it depends only on the position |
| DJ moves a fader or jumps | New timeline, new forecast in the next frame. Fog that already started cannot be taken back |
| Scratching, horizon 0 | Position known, future unknown: section stays, no beat accents |
| Loop | Boundaries after the loop are unknown while the loop has no known end. Build progress stands still |
| Paused, buffering | Calm look. Buffering shorter than 1 s changes nothing |
| `live` source, horizon 0 | T0 (5.7) |
| Connection lost | The last timeline runs on for 5 s ([SPEC 3.4](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#34-end)), then the source is removed |

### 5.6 Forecast and future events
`Forecast` (new) is rebuilt when a timeline, an analysis or the package library changes, not per frame. It walks along the **leading play over clock time**, through planned jumps, loops and lead changes, and lists: section start, section end, drop or chorus hit, end of play, each with local time and level. `computeSectionPlanned` reads `nextSection`, `barsToBoundary`, `beatsToNextHit` and `nextHitType` from it. So a drop of the *next* song at the end of a crossfade is prepared like a drop of the current one. v1 decks enter it with one endless segment.

`events` of the timeline ([SPEC 9.5](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#95-beat-clock-and-events-of-an-endpoint)) are not possible in v1, where a time in the future is cut to "now" (`mmsources.cpp:1057`).

- `SourceRegistry` gets a list of scheduled events. `takeEvents(now)` releases those that are due. The adapter replaces the list of an endpoint with every timeline: missing future events are cancelled, equal ones (50 ms) fire once, events more than 100 ms late are dropped.
- Scheduled `drop` events go into the `Forecast`, as **known** if they lie within the horizon. A router that only knows clock time still gets fog and darkness before the drop. `cut` and `silence` with `end` set the look `CUT_BLACK` for their duration.
- `LiveEvent` needs a new field `sourceId`. Today only the deck number is compared (`mmstate.cpp:1444`), so a kick of deck 1 of one source is taken for deck 1 of another.

### 5.7 Live features and T0
`live` is subscribed with `maxRateHz` 60 from the endpoint of the leading play, or from the endpoint of the `live` play.

| `live` | `LiveFeatures` |
| --- | --- |
| `rms` | `rms`; the state builder normalises it over about 60 s (`mmstate.cpp:250`) |
| `bands.sub/low/mid/high` | Divided by the slow peak (60 s) of the loudest band. The raw linear values are far below the thresholds of 0.3 and 0.6 that mean "bass is there" |
| `onsets` | Largest value of all messages that became due since the last frame, else 0. Otherwise a kick is lost when two messages arrive in one frame |
| `bpm` if `bpmConfidence` ≥ 0.5; `beatClock` | `bpm`, `beatPhase`, `downbeat` |
| `t` | Messages wait in a queue until they are due |
| Brightness, spectral flux | Not in MOSAIC: brightness is derived from `high`, flux stays 0 |

- With a deck, `live` corrects energy, bass and cuts, as today. Without a deck the tier is **T0**: sections are derived from energy and bass, drops are recognised when they happen.
- T0 uses `live:<play id>` as track id (today always `live`), so another live source gets new colours.
- The own audio input (`localAudio`) is used only if no chosen endpoint offers `live`, never during a film and never while a MOSAIC play is paused. Otherwise noise in the room would start the show after 4 s (`mmstate.cpp:312`).

### 5.8 MOSAIC and v1 at the same time
Both write into the same registry. Without a rule, a song that arrives twice counts twice, because `computeDecks` only compares the text of `trackId` (`mmstate.cpp:458-475`), and a play id is never equal to a v1 id.

| Case | Rule (setting `mosaic/replaceV1`) |
| --- | --- |
| A v1 deck and a MOSAIC play have a common id, or title and artist match ≥ 0.8 with ± 2.5 s duration (existing comparison in `mmpackage.cpp:431`), and both play | The v1 deck is ignored, and the events and `live.features` of its source too |
| A MOSAIC peer with `app` `songrequest` is connected | The old pull client (`ui/src/songrequestclient.cpp`, source priority 70) feeds no deck |
| MOSAIC connection ends | After the 5 s of [SPEC 3.4](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#34-end) the v1 deck takes over |

### 5.9 Film light
New. **Film mode** starts when a chosen video endpoint has a `movie` or `episode` that plays, is paused or buffers, or an `ad` followed by a `movie` or `episode` in the same timeline, and no song deck has a weight of 0.02 or more for 2 s. It ends when a song becomes audible for 2 s, when the endpoint is gone, or when `roomLight.phase` is `idle` or `ended` and `suggestion` is `normal` or missing: then the light first fades to `normal` and stays there until another source plays. `ended` with another `suggestion` (for example `dim` during the countdown to the next episode) does not end film mode. Priority: **operator (blackout, house lights, moment) > film mode > music show > T0.** In film mode the director shows the new look `CINEMA`. The sound of the film (`live`, own input) is not used. An `ad` during film mode belongs to the film and is not a deck.

**Room light** ([SPEC 10.1](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#101-room-light)) → all lamps with the roles `WASH`, `AMBIENT` and `WARM`; all others are dark, moving heads stand still:

| `suggestion` | Level | Colour |
| --- | --- | --- |
| `off` | 0 | – |
| `dim` | `level`, else 0.08 | 2700 K |
| `raise` | `level`, else 0.35 | 2700 K |
| `normal` | `level`, else `normalLevel` | 3000 K |

`transitionMs` is the fade time (missing: 2000). Without `suggestion`: `intro`, `playing` → `off`; `paused`, `ad` → `dim`; `credits`, `menu` → `raise`; `idle`, `ended` → `normal`. `next` with `planned` starts the fade exactly at its `t`. The look must be added to the exceptions of the dark limit (`mmrender.cpp:1623`), which would otherwise switch on the `AMBIENT` lamps after some seconds of darkness, and to the exception of the ambient floor (`mmrender.cpp:1643-1645`, today only `STOPPED`), which would otherwise keep them at 3 to 5 % all the time.

**Ambilight** ([SPEC 10.2](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#102-ambilight)) → lamps with colour mixing and the roles `AMBIENT`, `WASH`, `PIXEL`. Never moving heads, blinders, strobes.

- Position known (layout level L1 or higher): line from the centre of the screen to the lamp, seen by the listener; the zone where it crosses the picture frame and its two neighbours are averaged. Lamps beside or behind the listener use the left or right edge with half the strength. Every head of an LED bar has its own place. Screen: `room` object of kind `screen`, else 2.4 m wide at the front edge of the stage.
- Position unknown: `average` for all lamps.
- Level = brightest channel ^ 2.2 × `mosaic/film/ambilight`, colour from the hue. Smoothing 150 ms, reset at `scene_cut`.
- A frame is shown at its `t` minus `latencyMs` of the lamp (`mmrig.cpp:807-1649`), if `t` is far enough ahead.
- If the analysis has `ambilight`, it is loaded in parts of 60 s, 30 s ahead, and the topic is not subscribed.

**Film effects** ([SPEC 10.3](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#103-effects)), from the analysis or from timeline `events`, strength × `mosaic/film/effects`:

| Event | Light | Lamps |
| --- | --- | --- |
| `lightning`, `flash` | Flash 80 ms, decay 300 ms, `color` or 6500 K | `WASH`, `PIXEL`, `BACK`; `STROBE` only if strobe is allowed in the preset |
| `explosion` | Rise 50 ms, decay 900 ms, orange or `color` | `WASH`, `AMBIENT`, `WARM` |
| `gunshot`, `impact` | Short flash with at most 0.3, at most one per second | `WASH` on the side of `azimuth` |
| `fire` | Orange, slow noise with at most 20 % depth, until `end` | `AMBIENT`, `WARM` |
| `siren`, `alarm` | Red and blue left and right, or red; 1 Hz, soft edges | `WASH` |
| `water` | Slow blue movement | `AMBIENT`, `PIXEL` |
| `thunder`, `wind`, `scene_cut` | No light of their own | – |
| `flicker_start` … `flicker_end` | No flashes, ambilight follows at most once per second | all |

With `azimuth` only lamps within ± 60° take part if positions are known, otherwise all. Fog is never used in film mode. Flash limits: section 10.

### 5.10 Example
AudioRouter reports its speakers. Play `7b1f…` (128 BPM, played at 126) comes in with its bass cut and takes over at its drop at 45.0 s. Its analysis has `build` 30.0–45.0 and `drop` 45.0–75.0.

```json
{
  "type": "data", "topic": "timeline", "params": { "endpoint": "speakers" }, "revision": 912,
  "data": {
    "t": 81240000000, "state": "playing", "horizonMs": 8000,
    "plays": [
      {
        "play": "0d9e7a52-3b57-4c0e-a1bb-1f6f6f3c2a10",
        "segments": [ { "t": 81240000000, "end": 81252000000, "positionSec": 187.2, "rate": 1.016129, "certainty": "planned" } ],
        "mix": {
          "gain": { "points": [[81244000000, 1.0], [81252000000, 0.0]], "curve": "equal_power" },
          "bands": [ { "toHz": 250, "gain": { "points": [[81240000000, 1.0], [81247619048, 0.0]], "curve": "step" } } ]
        }
      },
      {
        "play": "7b1f5c1e-91c2-4a53-8a43-52b7b1a0c9d4",
        "segments": [ { "t": 81240000000, "end": 81445714286, "positionSec": 37.5, "rate": 0.984375, "certainty": "planned" } ],
        "mix": {
          "gain": { "points": [[81240000000, 0.0], [81246000000, 1.0]], "curve": "equal_power" },
          "bands": [ { "toHz": 250, "gain": { "points": [[81240000000, 0.0], [81247619048, 1.0]], "curve": "step" } } ]
        }
      }
    ],
    "beatClock": { "t": 81240000000, "beat": 512.0, "bpm": 126.0, "beatsPerBar": 4, "beatInBar": 1.0, "locked": true, "confidence": 0.98 }
  }
}
```

What QLC++ makes of it (`x` in seconds after `t`):

| `x` | Weight `0d9e…` | Weight `7b1f…` | Light |
| --- | --- | --- | --- |
| 0.0 | 1.00 | 0.00 | Section of `0d9e…`. Forecast: lead change and drop in 16.0 beats, **known** |
| 4.0 | 1.00 | 0.43 | Brightness rises towards the drop |
| 6.6 | 0.87 | 0.50 | Fog starts 1 s ahead (`fogLatencySec`), if allowed |
| 7.1 | 0.82 | 0.50 | Last beat: darkness before the drop |
| 7.619 | 0.38 | 1.00 | `7b1f…` leads: new song, new palette, drop hit in the same frame |
| 12.0 | – | 1.00 | `0d9e…` has ended. The next section after 75.0 s is **likely** until a newer timeline covers it |

## 6. Audio
Does not apply. QLC++ neither sends nor receives audio streams and answers `stream.open` with `unsupported`. The audio of the built-in playlist (`ui/src/musicplaylistplayer.cpp`) is not offered (12).

## 7. Analysis
Requested with `subscribe` for every chosen play and for `planned` or `likely` plays that follow, so that it is there before the first beat. Parts: `grid`, `sections`, `events`, then `energy`, `stems`, `onsets`, `key`, `character`, `patterns`, `cues`, `themes`; for films `events`, `themes`, `ambilight`. If the answer is `too_large`, the parts are requested one by one. If the play has an analysis at several connected peers, the documents are combined as in [ANALYSIS 4.0](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/ANALYSIS.md#40-common-fields). The result is **one** contribution per play; packages (`.smpkg`) stay a second one with priority 150 (`musicdataserver.cpp:546`).

### 7.1 Parts → `TrackAnalysis`
| Part | Internal field | Conversion |
| --- | --- | --- |
| `coverage` | **new** `coverage` per part | See 5.5 |
| `grid.bpm`, `firstBeatSec`, `beatsPerBar` | `BeatGrid` | `beatsPerBar` outside 2..7: use `beats`, else bar unknown |
| `grid.firstBeatInBar` = k | `firstDownbeatIndex` | `(beatsPerBar - (k - 1)) mod beatsPerBar` |
| `grid.tempoChanges[].sec` | `tempoChanges` (beat index, bpm) | Index = `beatAt(sec)` with the changes before it. May be a fraction |
| `grid.beats` | `beatTimes`, `beatInBar` | Sorted. Without `inBar`: 0 |
| Bar unknown | **new** `barKnown = false` | The show counts in fours from the first beat, but sends no hits "on the one", and `clockConfidence` is at most 0.7 |
| `key` | `key`, `mode`, `keyChanges` | `toCamelot()` exists and reads `Am` and `8A`. Each entry in `changes` is also a key change event |
| `sections` | `sections` | 7.2. `unknown` is left out and becomes a gap. Missing `confidence`: that of the part, else 0.85 |
| `events` | `events` | 7.3. Missing `confidence`: that of the part, else 0.9. Missing `strength`: 1 |
| `patterns.layers` | `patterns[layer]` | Same layers, `id`, `variant`, `similarity`. `confidence` missing: 0.8; below 0.4 it is ignored |
| `energy` | `energy`, `low`, `mid`, `high` | 7.5 |
| `stems.activity` | `drums`, `bass`, `vocals`, `other` | `other` = maximum of `other`, `guitar`, `piano` |
| `onsets.kick/snare/hat/perc` | `kicks`, `snares`, `hats`, `percs` | Empty list: analysed, none there. `any` alone is not used |
| `character` | `Character`, `arousalCurve`, `valenceCurve` | Numbers unchanged. `genres`: 7.4 |
| `cues` | `cues` | Only `hot` and `memory`. Names such as `Drop` or `Break` set sections, as in v1 (`mmsources.cpp:1523`) |
| `themes` | **new** `themes` | 7.6 |
| `spatial.direction`, `spatial.channels` | **new** `direction` | Phase 6, 8.2 |
| `lyrics`, `loudness` | – | Not requested |

Tier (exists, decides how much the director trusts the plan): grid only → T1; with `sections` → T2; also `stems`, `onsets` or `events` → T3. T4 is reserved for annotations.

**Not available in MOSAIC:** annotations such as `NOSTROBE` or `PALETTE:`, the rekordbox lighting bank and mood. They still come from v1 or from packages. **Not used by QLC++ today:** `danceability`, `moods`, `vocal_in`, `vocal_out`.

### 7.2 Sections
A separate table is needed. The existing `sectionFromLabel()` (`mmtypes.cpp:59`) does not know `post_chorus` and film types.

| MOSAIC | QLC++ | MOSAIC | QLC++ |
| --- | --- | --- | --- |
| `silence` | `SILENCE` | `bridge` | `BRIDGE` |
| `intro` | `INTRO` | `solo`, `instrumental` | `SOLO` |
| `verse` | `VERSE` | `build` | `BUILD` |
| `pre_chorus` | `PRE_CHORUS` | `drop` | `DROP` |
| `chorus`, `post_chorus`, `hook` | `CHORUS` | `groove` | `GROOVE` |
| `break`, `breakdown` | `BREAKDOWN` | `outro` | `OUTRO` |
| `logo`, `opening`, `dialogue`, `action`, `music`, `credits` | Not for the music show | `unknown`, new types | Gap |

The way back for the topic `lighting` is the lower-case name of the 13 QLC++ sections; all of them exist in MOSAIC. `finalizeSections()` keeps its context rules, for example `chorus` after `build` in electronic music becomes `DROP`.

### 7.3 Events in songs
| MOSAIC | QLC++ | Effect |
| --- | --- | --- |
| `drop` | `DROP_HIT` | Needs confidence ≥ 0.85 (`mmdirector.cpp:2740`) |
| `impact`, `explosion`, `lightning`, `flash` | `IMPACT` | Confidence ≥ 0.6. Colour is lost in the music show |
| `cut`, `silence` with an end | `CUT` with `endSec` | Dark for the duration, then `CUT_END` |
| `cut`, `silence` without an end | – | The live level decides |
| `riser`, `downlifter` | `RISER`, `DOWNLIFTER` | Only with an end more than 0.25 s later (`mmstate.cpp:1495`) |
| `fill` | `FILL` | Chase on `BACK` and `PIXEL` |
| `key_change` | `KEY_CHANGE` | Colours turn by 30°. Not twice if it is also in `key.changes` |
| `vocal_in`, `vocal_out` | `VOCAL_IN`, `VOCAL_OUT` | None today |
| `tempo_change` | – | Contained in the grid |
| Other film events | – | Only in film mode (5.9) |

### 7.4 Genres
`genres[]` is sorted by `confidence`; the first name that `genreFromText()` (`mmtypes.cpp:236`) knows wins. It maps free text to the 17 families, for example `tech house` → `HOUSE`, `drum and bass` → `DNB`, `reggaeton` → `LATIN_AFRO`. `metal` becomes `ROCK` with the metal flag. Without `confidence`: 0.6. Without `character`, `content.genres` is used the same way with 0.7.

### 7.5 Energy: dB → 0..1
The existing automatic (`normaliseCurve`, `mmsources.cpp:105`) guesses from the values whether they are dB and reads `null` as 0 dB, the loudest value. The MOSAIC conversion does not guess:

```
ref   = highest known value of the curve, at least -24 dB; while the coverage is not complete, at least -14 dB
value = clamp01((dB - (ref - 40)) / 40)          null or outside of the coverage = unknown
```

- `level` → `energy`. `rms` and `lufs` are treated alike; only the course within the song matters.
- `bands`: `low` = power sum of `sub` and `low`; `mid`, `high` directly. Each band has its own `ref`, as today.
- If `ref` changes by a new revision, the new curve is faded in over 4 beats.
- The percentiles in `StateBuilder::updateRange` must be computed again for each revision (11.1).

### 7.6 Themes
A theme with confidence ≥ 0.6 changes the palette for its duration at the next phrase start, in a film at once with a fade of 2 s (tint of the dimmed light). A locked palette, `colorLock` and annotations win. Unknown keywords are ignored.

| Theme | Palette | Theme | Palette |
| --- | --- | --- | --- |
| `storm`, `rain`, `underwater` | `DEEP_OCEAN` | `snow` | `ICE_BLUE` |
| `fire`, `battle` | `INFERNO` | `horror` | `RED_MONO` |
| `forest` | `FOREST` | `romance` | `MIDNIGHT_ROSE` |
| `space` | `UV_NIGHT` | `party` | `RAINBOW_PARTY` |
| `city_night`, `retro` | `NEON_CLASH` | `religious` | `ROYAL` |
| `desert` | `SUNSET` | | |

## 8. Topics
### 8.1 `lighting`
Source: `showStateJson()` (`mmdirector.cpp:3337`) of the widget that section 4 names. Sent on change, energy steps of 0.02, at most 5 times per second.

| Field | From |
| --- | --- |
| `active` | A concept widget exists, its show is on, QLC++ is in Operate mode, and the look is not `STOPPED` or `IDLE` |
| `section` | `section`, lower case. Left out in film mode |
| `energy`, `look` | `energy`, `look` (names of `lookName()`, also `DROP_HIT_A` to `DROP_HIT_D`, new `CINEMA`) |
| `palette` | `palette.id` and the four colours. Left out in film mode |
| `play` | Play id of the lighting master if it is a MOSAIC play; in film mode that of the film |
| `blackout` | `blackout` |

### 8.2 `room` and coordinates
QLC++ knows real positions: Stage Geometry and the 3D view, in metres (`vclivemusic.cpp:1785`). `Rig` converts them to a system with the origin at the DJ booth and **+y into the audience** (`mmrig.h:12`, `mmrig.cpp:116`). [SPEC 11.6](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#116-room) looks the other way, from the listener to the stage:

```
sign = audienceSign of the preset (+1 or -1)
x_mosaic = -sign * x_rig        y_mosaic = -y_rig        z_mosaic = z_rig
```

If `mosaic/film/mirror` is on, `x_mosaic` changes its sign. With `sign` +1 the listener sees the world's +x on the left, so a missing sign would swap left and right. `audienceSign` is a setting of the preset (`vclivemusic.cpp:1814`). `Rig` keeps the value it really used in `m_sign`, for which a getter is new.

| Field | From |
| --- | --- |
| `listener` | `danceFloorCenter()`, `z` 1.2 |
| `objects` kind `light` | Fixtures with `placed`: `id` = `light<fixture id>`, position = `emitter.pos` |

Offered only with layout level L1 or higher. Fixtures without a real position are left out. Names of fixtures are not sent.

**Received** `room`: other peers have another origin. Positions are aligned by the listener: `p_own = p - listener(peer) + listener(own)`. `speaker` objects give directions for `spatial.channels`; without them the usual angles count (`FL` -30°, `FR` 30°, `FC` 0°, `SL` -110°, `SR` 110°). With `spatial.direction` (phase 6), lamps within ± 45° of `azimuth` get up to 30 % more level, the others correspondingly less, scaled with `1 - spread`.

### 8.3 `controls`
Values of all value controls of section 9, from the getters of `ShowDirector` (exist for all except `colorLock`) and `settings()`, and the state of the offered momentary controls (`true` while held: `strobeHeld()`, `blinderHeld()`, `fogHeld()`). Live sliders that run automatically are `null`. Also sent when the operator changes something in QLC++.

## 9. Controls
All controls go through `MusicDataServer::postControl()` (`musicdataserver.cpp:724`) to `ShowDirector::applyControl()` (`mmdirector.cpp:288`) in the next frame. Because its result is lost there, the MOSAIC side checks name, type and range **before** and answers `bad_request` or `out_of_range`. Without a widget the answer is `not_available`.

| Control | Range | Action in code | Right | Remarks |
| --- | --- | --- | --- | --- |
| `lighting.blackout` | boolean | `blackout` | critical | |
| `lighting.master` | 0..1 | `grand_master` | control | |
| `lighting.moment` | names in 4 | `moment` | control | `NONE` releases. `ENTRANCE` starts a build of 8 bars |
| `lighting.strobe` | hold | `strobe` | critical | At most 4 s, then 4 s pause. Only offered if the preset allows strobe |
| `lighting.fog` | hold | `fog` | critical | At most 3 s, then 10 s pause. Only offered with atmosphere and smoke allowed in the preset |
| `x-qlcplusplus.blinder` | hold | `blinder` | critical | At most 2 s, then 4 s pause. Not in safe mode |
| `x-qlcplusplus.houseLights` | boolean | `house_lights` | critical | White light, ends the show |
| `x-qlcplusplus.safeMode` | boolean | `safe_mode` | critical | Turning it *off* is the dangerous direction |
| `x-qlcplusplus.auto`, `holdLook`, `movementFreeze`, `colorLock`, `djSpot` | boolean | `auto`, `hold_look`, `movement_freeze`, `color_lock`, `dj_spot` | control | |
| `x-qlcplusplus.excitement`, `movementSize` | 0..1 | `excitement`, `movement_size` | control | |
| `x-qlcplusplus.energyBias` | -2..2 | `energy_bias` | control | |
| `x-qlcplusplus.energy`, `pulse`, `darkness`, `speed`, `ledBars`, `patternVariance`, `colourVariance` | 0..1, `null` | `energy`, `pulse`, `darkness`, `speed`, `led_bars`, `pattern_variance`, `colour_variance` | control | `null` = automatic; `setControl()` accepts it already |
| `x-qlcplusplus.genre` | family, `null` | `genre_override` | control | `null` → `AUTO` |
| `x-qlcplusplus.palette` | id, `null` | `palette_lock` | control | `null` → `NONE` |
| `x-qlcplusplus.nextVariation` | `size` | `next_variation` | control | |
| `x-qlcplusplus.forceBuild` | `bars` 4, 8, 16 | `force_build` | critical | Ends in a drop hit |
| `x-qlcplusplus.armDrop`, `cancelForced` | – | `arm_drop`, `cancel` | critical, control | Drop on the next downbeat |

**Momentary controls must be passed on by edges.** `hold` arrives several times per second. `applyControl` takes every `true` after its own time limit as a new press (`mmdirector.cpp:351-357`, `:3010-3016`), so repeated `hold` messages would let the fog run without end. The MOSAIC side therefore calls `applyControl(true)` once, `applyControl(false)` at `false`, at the end of the lease or of the connection, and accepts the next `true` only after a release **and** the pause. Until then `hold` is answered with `not_available`. If several peers hold the same control, it is released when the last one lets go.

**Not offered:** `flash_limit`, `venue_profile` (both can raise the flash limit), `controls_auto`, `head_speed`, `head_test`, `countdown_seconds`, `punt`, and everything of `webaccess` (functions, DMX channels, system commands).

## 10. Privacy and safety
**Flashes.** All light, also ambilight and film effects, MUST pass the existing limiter in `Renderer` (`mmrender.cpp:1540-1616`): 3 flashes per second, more only with the expert setting or an unlocked riser limit in `CLUB` or `STAGE` (`mmdirector.cpp:262-268`, `:2348-2353`), never more than 10, red never more than 3. For **film mode the limit is always 3**, whatever the preset says. `strobe` from outside is also refused if the preset forbids strobe, because the held strobe does not check it (`mmdirector.cpp:2958`). No MOSAIC message changes a limit ([SPEC 10.3](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#103-effects)).

**Fog.** Automatic fog keeps all existing locks (atmosphere, smoke allowed, heat-up, budget). A wrong prediction can cost one burst, therefore only **known** hits (5.5).

**Wrong or hostile input.** Numbers must be finite. `bpm` 20..400, `rate` -32..32, series at most 1 000 000 values, `hopSec` ≥ 0.001, lists at most 100 000 entries; other data drops the part, not the connection. Texts are cut to 512 characters and shown as plain text.

**Private plays** ([SPEC 4.5](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#45-rights), `private: true`):

- The peer may send titles to QLC++ (scope `local`). They are shown in the widget as "Private" and never logged.
- `TrackInfo` gets a flag `isPrivate`. The v1 answers `GET /api/music/v1/state` and `/sources` (`vclivemusic.cpp:1953`, `mmsources.cpp:1828`) contain title and artist and are readable by every web page without a token. For private plays both stay empty there.
- No match by title with the package library, no search anywhere. The seed is the play id. The light does not depend on whether the content is known.

**Never sent:** titles or ids of songs of another peer (only the play id in `lighting`), names of fixtures, DMX addresses, project file, paths.

**v1 is open by default** and stays so: `musicdata/enabled` is on, the token is empty and web pages are allowed (`musicdataserver.cpp:54`, `:226`, `:328`). Any website opened on this PC can trigger v1 controls. The MOSAIC password does not protect port 9740. The dialog says so and offers to turn v1 off.

## 11. Work plan
### 11.1 Existing defects that disturb MOSAIC
All verified in the code. They are fixed in phase 0 unless another phase is named; the fixes do not change any v1 message.

| Place | Defect | Consequence for MOSAIC |
| --- | --- | --- |
| `mmstate.cpp:271`, `:278`, `:643` | `isDownbeat` is reset before `chooseMasters` reads it | The lead changes only after 8 beats instead of on the next downbeat |
| `mmstate.cpp:1050-1075`, `:1084-1108` | Gap or end of the data = outro, last section, fake build | Every DJ horizon ends the show (phase 2) |
| `mmstate.cpp:711` | Incoming deck = smaller position in the song | Wrong if a DJ starts a song in the middle |
| `mmstate.cpp:1343` | No section hit in the frame of a track change | A planned drop swap has no hit (phase 3) |
| `mmstate.cpp:1382-1410`, `:1420` | A list of onsets switches off derived kicks for the whole song | No pulse where a partial analysis has no data |
| `mmstate.cpp:560` | Loudness range is recomputed only if the number of values changes | A new revision of the same length keeps old limits |
| `mmstate.cpp:332-344` | Gap in the data clears the last track id | The same song counts as new after an interruption |
| `mmsources.cpp:76-87`, `:130-156` | Curves have no start, no gaps; `null` becomes 0 | A partial analysis gives wrong energy |
| `mmsources.cpp:1381-1385` | A new contribution replaces the old one only at the same tier | Data of an older revision can win. New: `removeTrackAnalysis(source, track)` |
| `mmsources.h:463-470` | Analyses, track infos and annotations are never deleted; also `m_energyRange`, `m_melodyRange` | With one key per play the memory grows all evening |
| `mmsources.h:300-310`, `mmstate.cpp:1444` | `LiveEvent` does not name its source | Events of v1 and MOSAIC decks get mixed up |
| `musicdataserver.cpp:694`, `:733` | The show state stays after the last widget is gone | `lighting.active` would stay true; v1 repeats an old state |
| `mmdirector.cpp:3010-3016`, `:2981-2987` | Time limits of fog and blinder restart with every new `true` | See section 9 |
| `musicdataserver.cpp:854-873` | Treats 32 logarithmic bands (`engine/audio/src/audiocapture.cpp:159`) as linear | Own audio input: bass, mid and high are wrong. Matters for T0 without a `live` topic |
| `mmsources.cpp:1054` | Clock drift with integer division, differences below 256 ms are lost | Only v1. MOSAIC uses its own clock |

### 11.2 Phases
| Phase | Contents | Done when |
| --- | --- | --- |
| **0 Repairs** | Table above, tests in `engine/test/musicmode` | The existing tests pass unchanged. New test: at a crossfade the lead changes on the first downbeat after one beat. Test with 200 songs: memory constant |
| **1 Connection** | Transport as host and client, polling, password with the test vector of [SPEC 4.3](https://github.com/CodeRebelsAlliance/mosaic_protocol/blob/main/SPEC.md#43-password), scopes `local` and `lan`, origins, rights, clock, dialog, `lighting`, `controls`, `room`, controls of section 9 | A script connects over WebSocket and over polling, reads `describe`, dims the light. Wrong password and foreign origin are refused. Fog stops after 3 s although `hold` is repeated. With the GUI blocked for 10 s the connection survives |
| **2 One song** | `plays`, `timeline` of one play, analysis, horizon, choice of endpoint, v1 at the same time | Same song over v1 and over MOSAIC gives the same looks and hits (± 1 frame). With an 8 s horizon there is no `OUTRO` before the real end in the log. The same song twice causes two song changes with the same palette. v1 and MOSAIC together: one deck counts |
| **3 Mix and live** | Several plays, curves, bands, stems, `Forecast`, lead change, scheduled events, `live`, T0 | The example 5.10 as an automatic test: lead change and drop hit in the same frame at 7.619 s ± 1 frame, fog not earlier than 1.05 s before. A cancelled event does not fire. A microphone alone gives T0 |
| **4 Film** | `FilmLight`: room light, ambilight, effects, look `CINEMA` | A script plays the phases: dark during the film, `raise` at `next.t` ± 1 frame. A picture edge that is red on the left colours only the left lamps, also with `audienceSign` +1. 10 `lightning` events in one second give at most 3 flashes. The film's sound does not start the music show |
| **5 Internet and discovery** | Scope `internet`, own port, hidden functions, DNS-SD | Behind a proxy all clients have the scope `internet` and only `read`. Hidden controls are not in `describe`. The host appears in AudioRouter without typing the address |
| **6 Refinement** | Themes, surround directions, latency of slow lamps, combination of analyses of several peers | A theme changes the palette at the next phrase. A sound that moves from left to right moves the light |

## 12. Open decisions
| Question | Default used in this document |
| --- | --- |
| Encryption for the internet in QLC++ itself, or only through a proxy? | Only through a proxy or tunnel. As a client QLC++ supports `wss` and `https` directly |
| May the repairs of phase 0 change the look of shows that use v1? The messages stay the same, but the lead changes earlier in crossfades | Yes, for both paths. Two behaviours in one state builder are not maintainable |
| Which side does the audience see as left? The code only stores where the audience stands, and nobody has checked the 3D view against a real room | Computed as in 8.2, with the switch `mosaic/film/mirror` |
| Should the built-in playlist be a MOSAIC source (profile Source, topic `nowPlaying`, analyses from `.smpkg`)? | Not in version 1. It can be added without changing anything above |
| Does a music video (`clip`) get ambilight in addition to the music show? | No, only the music show |
