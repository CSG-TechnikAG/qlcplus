# Coding agent prompt: rekordbox-rs as a QLC++ Music Mode data source

> Copy everything below the line into a coding agent session that runs in the
> rekordbox-rs repository (a fresh worktree of the current main branch).
> Attach or copy `MUSIC-MODE-API.md` from the QLC++ repository into the session
> (for example as `docs/qlc-music-api.md`); it is the binding protocol spec.

---

## Goal

Make rekordbox-rs (our Rust 2-deck DJ player, workspace crates `.`
(rekordbox-formats), `engine`, `ui`, `link`) a live data source for the
automatic light show of QLC++ ("Music Mode"). QLC++ runs a local server that
implements the **QLC++ Music Data API v1** (spec: `MUSIC-MODE-API.md`). rekordbox-rs
connects to it as a WebSocket client and streams what it knows: the deck clock,
the mix, the track analysis and live events. QLC++ turns that into light. The
better and earlier the data, the better the show: a drop that is announced by
the analysis gets a hit exactly on the downbeat, and a phrase grid gives
changes on phrase boundaries instead of guesses.

Read the whole spec first. Ask before you assume anything the spec does not
say. Do not change QLC++.

## Connection

- Server: `ws://127.0.0.1:9740/api/music/v1/ws` (host, port and an optional
  token are user settings; the token goes into `Authorization: Bearer <token>`
  or `?token=`). Liveness check: `GET http://127.0.0.1:9740/health`.
- Add a settings section "Lighting (QLC++)": enabled (default off), host, port,
  token, a status line (disconnected / connecting / connected, last error) and
  "send live audio features" (default on).
- Run the client on its own thread or async task. It must never block or
  allocate in the audio callback: the audio thread only writes into a lock-free
  snapshot / ring buffer (for example `arc-swap`, `crossbeam` or an SPSC ring)
  and the network task reads from it. Respect the existing performance rules of
  the repo (docs/perf): no extra work in the render path, no locks the audio
  thread can wait on.
- Reconnect with backoff (0.5 s, 1 s, 2 s, max 5 s) forever while enabled. After
  every (re)connect send `hello` again, then `track.loaded` + `track.analysis`
  for every loaded deck, then resume streaming.
- Pick a crate that fits the workspace (for example `tungstenite` on a std
  thread, or `tokio-tungstenite` if tokio is already used). Keep dependencies
  minimal.

## Messages to send (see the spec for all fields)

1. `hello` once per connection: `source.id` stable per installation (store a
   UUID in the settings), `kind: "dj"`, name "rekordbox-rs", version, decks 2,
   capabilities `["deck.state", "mixer.state", "track.loaded", "track.analysis",
   "live.features", "event", "analysis.onDemand"]`. Optionally subscribe to
   `show.state` (`{ "type": "subscribe", "events": ["show.state"] }`).
2. `deck.state` per deck, 30-60 Hz while playing, 2 Hz while idle:
   `playing`, `positionSec` (audible position, compensated for output latency),
   `rate`, `bpm` (pitched), `originalBpm`, `beat.index` (absolute float beat
   from the beat grid, fraction = phase), `beat.inBar`, `beat.gridValid`,
   `onAir`, `isMaster` (sync master or the louder on-air deck), `volume`,
   `channelFader`, `crossfaderGain` (gain of the crossfader curve for this
   deck), `trim`, `eq.low/mid/high` (linear, 1 = unity, 0 = kill), `filter`
   (-1..+1), `fx[]` (echo, reverb, filter, roll, brake, spinback, gate, ...
   with `amount` and `beats`), `loop` (active loop), `cueing` (headphones
   only). Put `atMs` = the time the position was valid (same monotonic clock
   for the whole session, milliseconds) on every message.
3. `mixer.state` on change: crossfader position and curve, master volume,
   booth/headphone state if available.
4. `track.loaded` on load: stable `id` (content hash preferred, e.g. the hash
   the library already uses, else the library id), title, artist, album, genre,
   tags, comment, `durationSec`, `bpm`, `key` (Camelot), rating, year, path,
   `lightingBank` if the track has a rekordbox lighting bank, `hasAnalysis`.
5. `track.analysis` as soon as the analysis exists (and again when it
   improves), `tier: 2` for library/ANLZ data, `tier: 3` when our own deep
   analysis adds stems, onsets or exact events:
   - `beatGrid` from the ANLZ beat grid / our grid (bpm, firstBeatSec,
     beatsPerBar, firstDownbeatIndex, tempoChanges; or the explicit `beats`).
   - `phrases` from the ANLZ PSSI phrase data with the raw `label`, `kind`,
     `mood`, `startBeat`, `lengthBeats`, `fill`. QLC++ maps rekordbox phrase
     labels itself (Appendix A of the spec); only set `section` if our own
     phrase / structure detection (`engine/src/phrase.rs`, `structure.rs`) is
     more reliable than the raw label.
   - `rekordbox` (mood, bank, endBeat), `cues` (hot cues, memory cues with names
     and colours), `key`, `mode`, `keyChanges`.
   - `energy` curve 0..1 with `hopSec` (and `low/mid/high` bands from the
     colour waveform data if available), `beatEnergy` (per-beat 3-band preview).
   - From our own analysis (`engine/src/analysis.rs`, `analyze/`, `stems.rs`,
     `phrase.rs`, vocal detection): `stems` activity curves, `onsets`
     (kick/snare/hat), `events` (DROP_HIT, BUILD with endSec, BREAKDOWN, RISER,
     CUT, FILL, IMPACT, VOCAL_IN/OUT, KEY_CHANGE) with confidences, `character`
     (arousal, valence, halfTime, genreFamily) when we have them.
   Send what exists; every field is optional. Do not invent data: a missing
   field is better than a wrong one.
6. `live.features` 30-60 Hz from the master output (and optionally per deck
   with `scope: "deck:<n>"`): rms, bands (sub/low/mid/high), brightness, onset
   strengths (kick/snare/hat), flux, bpm, beatPhase, downbeat. Compute it from
   the already existing metering / FFT data if possible, off the audio thread.
7. `event` the moment it happens: DJ actions that change the mix in a way the
   light should answer: `DJ_FX` with `data.type` = `hpf`, `lpf`, `echo_out`,
   `loop_roll`, `brake`, `spinback`, `eq_low_kill`, `eq_low_back`, `reverb`,
   `scratch`; `TRACK_START`, `TRACK_END`, `CUT`, `IMPACT`. Do not send BEAT events
   for every beat; `deck.state.beat` already carries the clock.
8. Answer `analysis.request` (server asks for a loaded track without analysis)
   by running/finishing the analysis for that track and sending
   `track.analysis`.
9. Answer `ping` with `pong` (`serverTimeMs` echoed, `atMs` = your clock).
10. Send `goodbye` when the app closes or the user disables the integration.

Optional (later, behind a setting): map a few controller buttons or pads to
`control` messages (`blackout`, `strobe` while held, `force_build` 8,
`arm_drop`, `next_variation`, `moment`), see Section 2.9.

Optional UI: show the subscribed `show.state` (look, section, energy band,
palette colours) as a small status chip so the DJ sees what the light does.

## Quality and tests

- Unit tests for the JSON encoding of every message (golden JSON), the beat
  index / phase calculation, latency compensation and the reconnect state
  machine (with a fake transport).
- An integration test (ignored by default, or behind a feature) that connects to
  a running QLC++, sends hello + track.loaded + track.analysis + 10 s of
  deck.state and checks `GET /api/music/v1/sources` and `/state`.
- A small CLI or example (`examples/qlc_feed.rs`) that plays a fake deck at
  128 BPM so the integration can be tested without the UI.
- Measure: the client must not add measurable CPU to the audio thread; network
  task < 1 % CPU at 60 Hz.
- Follow the repo conventions (lints, formatting, docs/perf rules, German or
  English as the repo does). Commit only when the user asks.

## Done when

- With QLC++ running and a Live Music widget in Music Mode, loading and playing
  a track in rekordbox-rs makes QLC++ show the source as connected, the track
  with tier ≥ 2, the correct section and BPM in `show.state`, and a drop hit on
  the analysed drop downbeat.
- Disconnecting / restarting QLC++ recovers automatically within 5 s.
- All new tests pass, existing tests still pass.
