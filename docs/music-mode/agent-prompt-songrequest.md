# Coding agent prompt: SongRequest as a QLC++ Music Mode data source

> Copy everything below the line into a coding agent session that runs in the
> SongRequest source repository (.NET / ASP.NET Core). Attach or copy
> `MUSIC-MODE-API.md` from the QLC++ repository into the session; it is the
> binding protocol spec.

---

## Goal

SongRequest plays songs (playlist / request mode) and analyses them (beats,
BPM segments, parts, drops, risers, timeline energy, loudness). QLC++ uses this
today by **polling** SongRequest (`/api/v1/status`, `/api/v1/player`,
`/api/v1/songs`, `/api/v1/ws`). That stays as a fallback, but it is slow and
loses precision. The new way: SongRequest **pushes** its data to the local
QLC++ server that implements the **QLC++ Music Data API v1** (spec:
`MUSIC-MODE-API.md`). QLC++ runs an automatic light show ("Music Mode") from
it: a drop announced by the analysis gets a hit exactly on the downbeat, parts
become sections with matching looks, the energy curve drives intensity.

Read the whole spec first. Ask before you assume anything the spec does not
say. Do not change QLC++, and do not break the existing SongRequest API that
QLC++ and other clients poll today.

## Connection

- Server: `ws://127.0.0.1:9740/api/music/v1/ws` (host, port, optional token are
  settings; token as `Authorization: Bearer <token>` or `?token=`). Liveness:
  `GET http://127.0.0.1:9740/health`.
- Add settings "Lighting (QLC++)": enabled (default off), host, port, token, and
  a status (disconnected / connecting / connected, last error) in the admin UI.
- Implement it as a hosted background service (`BackgroundService`) with
  `System.Net.WebSockets.ClientWebSocket`; one send queue (`Channel<T>`) so the
  player and analysis code only enqueue and never wait on the network.
- Reconnect with backoff (0.5 s, 1 s, 2 s, max 5 s) forever while enabled. After
  each (re)connect: `hello`, then `track.loaded` + `track.analysis` for the
  current song (and the next one if an automix crossfade is running), then
  resume `deck.state`.
- Use `System.Text.Json` with camelCase and no nulls (omit missing fields).

## Messages to send

1. `hello`: `source.id` stable per installation (persist a GUID), `kind:
   "player"`, name "SongRequest", version, decks 1 (2 if crossfades between
   songs overlap), capabilities `["deck.state", "track.loaded",
   "track.analysis", "event", "analysis.onDemand"]`.
2. `deck.state` (deck 1; deck 2 only while a crossfade plays the next song),
   20-60 Hz while playing, 2 Hz while paused: `playing`, `positionSec` (the
   audible position, corrected for output latency), `rate` 1, `bpm` (current BPM
   segment), `beat.index` (absolute float beat from the analysed beats /
   `beatOffsetSeconds` + bpm; fraction = phase), `beat.inBar`, `beat.gridValid`
   (`hasConstantBeat` / not `isLowConfidence`), `volume`, `isMaster: true`,
   `onAir: true`. During a crossfade send both decks with their real gains in
   `volume`. `atMs` on every message = the time the position was valid
   (monotonic milliseconds, same clock all session).
3. `track.loaded` when a song starts (or is preloaded for a crossfade): stable
   `id` (the song id SongRequest already uses; QLC++ legacy used it too), title,
   artist, album, genre, `durationSec`, `bpm`, path, `hasAnalysis`.
4. `track.analysis` as soon as the analysis is ready (and again if it is
   refined). Mapping of the existing analysis fields:

   | SongRequest field | API field |
   |---|---|
   | `bpm`, `beatOffsetSeconds`, `bpmConfidence`, `hasConstantBeat` | `beatGrid.bpm`, `beatGrid.firstBeatSec`, `beatGrid.beatsPerBar` 4; `tier` 2 (3 if `hasBeatAnalysis` with per-beat data) |
   | `beats[]` (`time`, ...) | `beatGrid.beats[]` (`sec`, `inBar` if known) |
   | `bpmSegments[]` (`start`, `startBpm`, `endBpm`) | `beatGrid.tempoChanges[]` (beat index of the change, bpm) |
   | `parts[]` (`start`, `end`, `type`, `label`, `energyDb`) | `sections[]` (`startSec`, `endSec`, `type` = part type in upper case: INTRO, VERSE, CHORUS, BUILD, DROP, BREAKDOWN, BRIDGE, OUTRO; unknown labels may be sent as they are, QLC++ maps common analyzer labels), `occurrence` counted per type |
   | `drops[]` (`time`, `confidence`, `type`) | `events[]` `{ "type": "DROP_HIT", "sec", "confidence" }` |
   | `risers[]` (`start`, `end`/`peak`, `strength`) | `events[]` `{ "type": "RISER", "sec", "endSec", "strength" }`; a riser that ends on a drop is also a `BUILD` |
   | `timeline[]` (time, `energy`/`rmsDb`, `lowEnergy`, `midEnergy`, `highEnergy`, `brightness`, `novelty`) | `energy` `{ "hopSec", "values", "low", "mid", "high" }` resampled to a fixed hop (0.25-0.5 s) |
   | `isolated` / `isolatedBeats` | `onsets.kick` times (or `events` IMPACT for single hits) |
   | `loudnessLufs`, `integratedLoudnessLufs`, `dynamicRangeDb` | not needed (QLC++ normalizes `energy`), keep out |
   | `energy`, `speed`, `beatStrength`, `noteRate` (track level) | `character.arousal` estimate only if you have a sound mapping; else omit |
   | `genre` tag | `track.loaded.track.genre` (free text; QLC++ maps by keyword) |

   Send what exists. A missing field is better than an invented one.
5. `event` the moment it happens: `TRACK_START` when a song starts, `TRACK_END`
   at its end, `SILENCE` when playback stops with nothing queued. If
   SongRequest applies crossfades or effects, send `DJ_FX` with the matching
   `data.type` (`lpf`, `hpf`, `echo_out`, ...).
6. Answer `analysis.request` (QLC++ asks for a playing song without analysis) by
   prioritising the analysis of that song and sending `track.analysis` when
   done.
7. Answer `ping` with `pong` (`serverTimeMs` echoed, `atMs` = your clock).
8. `goodbye` on shutdown or when the integration is disabled.

Optional: subscribe to `show.state` and show the current look / section /
palette on the "now playing" page.

## Quality and tests

- xUnit tests: JSON of every message (golden files), the analysis mapping above
  (with a real analysis JSON from the app as fixture), beat index / phase,
  latency compensation, the reconnect logic with a fake socket.
- An integration test (skipped unless an env var points to a running QLC++) that
  sends hello + track.loaded + track.analysis + 10 s of deck.state and checks
  `GET /api/music/v1/sources` and `/api/music/v1/state`.
- Push must not slow down playback or the request UI; the player thread only
  enqueues.
- Keep the existing pull API unchanged (QLC++ uses it as fallback when no push
  source is connected). Commit only when the user asks.

## Done when

- With QLC++ running and a Live Music widget in Music Mode, playing a song in
  SongRequest shows SongRequest as a connected source in QLC++, the song with
  tier ≥ 2, the right part as section and the BPM in `show.state`, and the light
  hits the analysed drop on the downbeat.
- When both push and the old pull path are active, QLC++ uses the push source
  (it has the higher priority); stopping the push falls back to pull.
- Restarting QLC++ recovers within 5 s. All tests pass.
