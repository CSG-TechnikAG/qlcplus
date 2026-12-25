# Music Mode - Visuals Concept Specification

Version 1.2 - 2026-12-25

Changes in 1.2:
- New Section 25: integration into QLC++ (sync with the Live Music widget, use of the Music Mode engine, the Music Data API, the OpenGL stack of the 3D preview and the display handling of the Video function; combined flash ledger in the engine; text sources; tests).
- 5.4: the mixer data contract is carried by the existing Music Data API v1 (mapping in 25.7). Only the bridge for the real mixer (XDJ-RX3) and the fields that API v1 does not have yet come later. EQ values use the API's linear gain.
- Section 22: screen partners for the engine looks LIGHTNING, RETRO_DISCO, HOUSE_LIGHTS, CUT_BLACK, STOPPED, PAUSED and for its DJ moments.
- New parameters (Section 23) and acceptance tests V18-V24 (24.1). The appendices are now Section 26.

Changes in 1.1:
- New input profiles (Section 5.3), including METADATA_MIXER (Section 5.4): visuals driven only by track metadata and DJ mixer/player state. The mixer/player data interface is intentionally left open and will be specified later; this version defines only the data contract and the visual behavior.
- Related additions in Sections 6.5, 21.3, 23 and 24.
Audience: coding agent implementing the visual part of the "Music Mode" (real-time generative visuals on projectors, LED walls, TVs, mapped surfaces and the DJ monitor).
Companion document: **Music Mode Lighting Concept v1.1** (referred to as **LC**). Both documents describe **one system**: one musical analysis, one show director, one plan, two renderers (light and image).
Scope: visual design behavior only (what the screens show, when, and why). Rendering technology, shader code, engines, output protocols and UI are out of scope, except where a timing, performance or data requirement is needed to make the design work. Section 25 binds the specification to the QLC++ codebase and names the existing frameworks to reuse.

---

## Table of contents

0. How to read this document
1. Goal
2. Visual design principles
3. System concept
4. Units and conventions
5. Inputs, modulator bus and input profiles
6. Output surfaces
7. Visual vocabulary (scenes, camera, post-processing, transitions, color, luminance)
8. Mapping music to image
9. Energy model and visual tool unlocks
10. Section playbook (visuals)
11. Rhythm coupling
12. Phrasing, variation and track identity
13. Text and typography (titles, lyrics, event texts)
14. Dramaturgy and budgets
15. Coupling with the lighting
16. Genre profiles (visuals)
17. Venue profiles (visuals)
18. DJ mix and transitions
19. Manual overrides and moments
20. Safety and comfort
21. Behavior per information tier and layout level
22. Additional looks
23. Default parameters
24. Acceptance scenarios (including the five reference tracks)
25. Integration into QLC++ (target codebase)
26. Appendices (glossary, sources)

---

## 0. How to read this document

- Normative keywords as in LC: **MUST**, **SHOULD**, **MAY**.
- All numbers are defaults; every parameter in Section 23 MUST be configurable without code changes.
- Time is expressed in musical units (beats, bars, phrases), exactly as in LC Section 4.
- Everything that LC already defines is **reused, not redefined**:

| Topic | Defined in |
|---|---|
| Design principles P1-P10 (safety first, structure before rhythm, contrast, anticipation, time scales, consistency, never dead, graceful degradation, restraint, live reality wins) | LC 2 |
| Musical time, feel tempo, envelopes, quantization classes | LC 4 |
| Information tiers T0-T4 and source precedence | LC 5 |
| Fixture/screen positions as an information source (layout levels L0-L3, coordinates, room model) | LC 5.5, 8.3 |
| Musical State Model (clock, section, energy, events, character, mix state) | LC 6 |
| Confidence and decision policy (risk classes R1-R3, "never fire a late hit") | LC 7 |
| Palettes, palette selection, color grammar | LC 9.2 |
| Spatial fields (plane wave, radial wave, rotary sweep ...) | LC 9.10 |
| Energy bands E0-E5 | LC 10 |
| Section enum and its musical meaning | LC 6.2, 11 |
| Phrasing and variation engine | LC 13 |
| Escalation, night arc, budgets, freshness, plan vs. react | LC 14 |
| Genre families | LC 15 |
| Venue profiles | LC 16 |
| DJ mix: lighting master, rhythm master, transition types, DJ FX detection | LC 17 |
| Overrides and moments, priority rules | LC 18 |
| Safety (flash caps, durations, fail-safe) | LC 19 |

This document adds what is specific to images: surfaces, scenes, camera, post-processing, transitions, luminance budgets, text and lyrics, pattern safety, motion comfort, and the coupling rules between screens and lights.

### 0.1 Design decisions fixed by the product owner

| Topic | Decision |
|---|---|
| Output surfaces | All of: projector/screen, LED walls/TVs, several surfaces including projection mapping, monitor at the DJ setup. |
| Content | **Generative real-time graphics only.** No video clips, no pre-rendered AI media, no live camera. |
| Text overlays | Track title and artist, synchronized lyrics, event texts (names, logos, countdowns, messages). |
| Relation to lighting | One system with the lighting (shared data, plan, palettes, budgets and safety), documented in its own specification (this document). |
| Inherited from LC | genre-agnostic with genre profiles; venue scale from party room to stage; DJ mix and playlist; automatic with manual overrides; works from T0 (blind live) to T4 (fully analyzed and enriched). |
| Input profiles | Besides the full input set, a profile that uses only track metadata and DJ mixer/player state (METADATA_MIXER). The data comes through the existing Music Data API; the bridge for the mixer data of the real device and the API fields it needs come later in a separate document. |
| Target implementation | QLC++: the visuals run with the Music Mode engine of the Live Music widget and reuse the OpenGL stack of the 3D preview and the display handling of the Video function (Section 25). |

---

## 1. Goal

The screens are the largest "fixture" of the show. They extend the lighting into images: they show the same structure, the same color and the same energy, and they add what light cannot do on its own: worlds, depth, camera motion, text. The target quality is that of a skilled VJ performing to a known DJ set, combined with the precision of a planned show when the track has been analyzed.

Success criteria (full list in Section 24):

1. Screens and lights read as **one show**: same palette, same section changes, same hits, same darkness before the drop.
2. A viewer can tell the song section from the screen alone.
3. Camera motion, cuts and transitions feel musically timed; nothing twitches, nothing jumps between beats without a musical reason.
4. Text is legible from the audience and never sits on top of the wrong moment (e.g. a title card on a drop hit).
5. Safe: combined flash limits for screens and lights, no harmful regular patterns, no nausea-inducing camera, no blinding white frames.
6. With less information the visuals become simpler, never broken; there is never a frozen frame or an accidental black screen.
7. The frame rate never drops; quality scales instead.

---

## 2. Visual design principles

LC principles P1-P10 apply unchanged. In addition:

**V1 - One show, two media.** The screen follows the same plan as the lights. Its color comes from the same palette slots, its changes happen on the same boundaries, its peaks coincide with the light peaks unless a coupling mode deliberately says otherwise (Section 15).

**V2 - Black is a color.** Looks are built from dark backgrounds with bright elements. Brightness is a budget (average picture level, Section 7.7), not a default. A projection that is permanently bright washes out the room and the lighting; an LED wall at full white is a blinder.

**V3 - Structure before rhythm.** The world (scene) belongs to the section; the beat only modulates it. Hard cuts happen on musical boundaries; inside a bar the image moves, it does not jump.

**V4 - Motion is tempo.** All speeds (camera, particles, rotations, flow) derive from the feel tempo (LC 4.2). The camera is never faster than the music asks for.

**V5 - Layer discipline.** At most three visible image layers plus text. Each layer has at most one rhythmic lead.

**V6 - Readable at distance.** Forms are sized for the surface resolution and the viewing distance; fine detail only where pixel density and distance allow it.

**V7 - Continuity.** Every change has a musical reason; transitions are part of the vocabulary and carry the music's energy (a build ends in darkness, a drop starts with a cut, a breakdown arrives by dissolve).

**V8 - Track identity.** Each track has a recognizable visual world; repeated sections return to it and escalate.

**V9 - Comfort.** No harmful flash or pattern, no camera motion that makes people sick, no flashing text.

**V10 - Performance is design.** The image never stutters. If the machine is at its limit, detail is reduced, never the frame rate.

---

## 3. System concept

```
[Inputs]  same as LC (audio, player clock, analysis, stems, metadata, annotations, mixer)
          + text sources (metadata, synced lyrics, event texts) + lighting output feedback
                |
                v
[A] Musical State Model (LC 6)  ----------------------------+
                |                                            |
                v                                            |
[B] Show Director (shared, LC 3)                             |
    one plan: section, look, palette, escalation, budgets,  |
    spatial fields, events, coupling mode                    |
        |                         |                          |
        v                         v                          |
[C-L] Lighting renderer (LC)   [C-V] Visual Director         |
                                  scene choice, camera,      |
                                  bindings, text schedule    |
                                      |                      |
                                      v                      |
                               [D-V] Scene engine + modulator bus <---+
                                      |
                                      v
                               [E-V] Compositor (layers, post-processing, text)
                                      |
                                      v
                               [F-V] Output mapper (surfaces, span, masks, latency)
                                      |
                                      v
[G] Combined safety limiter: flash ledger for lights AND screens, pattern guard,
    luminance caps, motion comfort, fail-safe  (last word)
```

Rules:

1. The Visual Director never infers musical structure on its own. It reads section, energy, events and plan from the shared Show Director. This guarantees that light and image never disagree about what the music is doing.
2. The visual side MAY read the modulator bus (Section 5.2) directly for continuous, fine-grained motion, because images need smoother and richer signals than lights.
3. The combined safety limiter sees both renderers' outputs (Section 15.3, 20).

### 3.1 Visual layer model

| Layer | Name | Content | Merge rule |
|---|---|---|---|
| VL0 | Background | dark gradient, noise floor, ambient texture in FLOOR/P1 | always present (unless blackout); never pure white |
| VL1 | Main scene | the generative world of the current section, with rhythm modulation | composited over VL0 |
| VL2 | Post-processing | palette grading (always on), plus at most two effects | applied to VL0-VL1 (and VL3 where stated) |
| VL3 | Accent layer | hits, shockwaves, flashes, glitch bursts, stutters | additive or replace for its duration; counted against luminance and flash budgets |
| VL4 | Text and graphics | titles, lyrics, event texts, logos, countdowns | on top, with its own legibility protection (scrim, Section 13.6) |
| VL5 | Overrides | blackout, holds, locks, moments | per override |
| VL6 | Safety limiter | flash ledger, pattern guard, luminance cap, motion comfort | final clamp |

---

## 4. Units and conventions

- **Musical time, feel tempo, envelopes, quantization**: LC 4. Visual cuts are at least Q2 (downbeat); scene changes are Q4 (section boundary); text entries are Q2 or Q3.
- **Screen space**: normalized coordinates per surface (0..1 in both axes); **safe area** = inner 90% for graphics, inner 80% for text on projection, inner 90% for text on LED walls/TVs.
- **Luminance**: relative luminance of the rendered frame (0 = black, 1 = the surface's peak white). **APL** (average picture level) = mean relative luminance of a frame in percent.
- **Color**: palette slots (LC 9.2) are handled in a perceptual color space (e.g. OKLCH) and gamut-mapped to the surface (usually sRGB/Rec.709). UV maps to a deep violet at low luminance; amber maps to a warm orange.
- **Motion**: camera translation in "world units per beat" of the scene; rotation in degrees per beat, capped in degrees per second for comfort (Section 20.4).
- **Element size**: in percent of surface height, with a minimum in physical pixels per surface (Section 6.4).

---

## 5. Inputs, modulator bus and input profiles

### 5.1 Shared inputs

Everything from LC 5 and LC 6 (tiers, Musical State Model, mix state) and the rig layout (LC 8.3, with screens added as surfaces, Section 6). Additional inputs for visuals:

| Input | Content | Typical source / tier |
|---|---|---|
| Track metadata | title, artist, version/remix | library or player (T1+); unknown at pure T0 unless the source provides tags |
| Synced lyrics | line-timed lyrics (LRC timestamps), optionally word-timed | lyrics file or lyrics database per track (T4); refined by vocal-stem alignment (T3) |
| Event texts | names, messages, schedules, countdown targets | operator input (any tier) |
| Logos / graphics | vector logos, monograms | operator assets (any tier) |
| Lighting output feedback | per role: current intensity, color, strobe/blinder events, mover directions | lighting renderer (any tier) |
| Surface state | which surfaces are on, their measured latency and brightness | setup |

### 5.2 Modulator bus

Scenes do not read raw audio. They read normalized modulators (0..1, each with a confidence) from a common bus. The family structure follows established VJ practice: VJ software such as Synesthesia exposes per-band variables for level, hits, presence and accumulated time, plus beat-related values, to its scenes.

**Per band** `b` in {BASS, LOWMID, MID, HIGH, ALL}:

| Modulator | Meaning | Use |
|---|---|---|
| `level_b` | current band energy, lightly smoothed (attack ~20 ms, release ~150 ms) | brightness, size |
| `presence_b` | how strongly the band has been present over the last ~2 bars | layer density, which elements exist at all |
| `hits_b` | transient envelope: jumps to 1 on an onset in the band, decays (PULSE envelope) | pulses, bursts, sparkles |
| `time_b` | accumulator that advances faster when the band is loud (never jumps backwards) | motion phase: speed follows the music, position never jumps |

**Clock** (from LC 6.1): `beat_phase`, `bar_phase`, `phrase_phase`, `beat_pulse` (PULSE envelope on every beat), `on_beat` (toggles every beat), `random_on_beat` (seeded random value per beat), `section_progress`, `build_progress`, `bars_to_boundary`.

**Structure**: `energy`, `energy_fast`, `energy_trend`, `energy_band`, `tension` (rises through builds and pre-choruses, drops to 0 on a drop), `release` (impulse at DROP_HIT/CHORUS_HIT decaying over 1 bar), `novelty`.

**Character**: `arousal`, `valence`, `brightness` (spectral), `density`, `warmth` (inverse of brightness, combined with mode).

**Stems** (T3; at lower tiers approximated from bands with confidence x 0.5):

| Modulator | Approximation without stems |
|---|---|
| `kick_hits`, `kick_level` | BASS hits with short attack |
| `snare_hits` | MID noise onsets |
| `hat_density` | HIGH onset rate |
| `bass_level`, `bass_pitch` | BASS level; pitch unknown |
| `vocal_level`, `vocal_pitch` (melody contour) | MID harmonic energy (low confidence); pitch unknown |
| `other_level`, `lead_pitch` | MID/HIGH tonal energy |
| `chord_change` (event) | harmonic novelty (low confidence) |

**Light feedback**: `light_intensity_role[r]`, `light_hue_dominant`, `strobe_event`, `blinder_event`, `mover_vectors[]`.

Binding rules:

1. Every binding (modulator -> visual parameter) has a depth, a smoothing time and a dead zone (values below the dead zone are ignored), so noise never causes twitching.
2. **Positions and phases are driven by accumulators** (`time_b`, beat/bar phases), never directly by levels; levels drive amplitudes, brightness and sizes.
3. A scene binds at most one modulator per visual dimension and at most four bindings in total at the same time.
4. Low-confidence modulators (confidence < 0.5) are faded out over 2 beats; the scene then runs on clock and smooth fallbacks.

### 5.3 Input profiles

The input profile defines which inputs the visual system may use. It is selected per show/venue and can be switched by the operator (takes effect at the next phrase start, or immediately when no clock is available).

| Profile | Inputs the visuals may use | Typical use |
|---|---|---|
| FULL (default) | everything: tiers T0-T4 (LC 5), live audio and its analysis, stems, metadata, lyrics, mixer and player state, light feedback | normal operation |
| METADATA_MIXER | **only** track metadata (including optional library data, 5.4.4) and the state of the DJ mixer and players; no audio signal, no audio analysis, no stems, no audio-derived fields of the shared state | visuals machine without an audio input; visuals "played" by the DJ through the mixer; low-load or deterministic operation; fallback when the audio input fails |

Automatic fallback: if the profile is FULL and the audio input is lost while mixer data is still available, the visuals switch to METADATA_MIXER at the next phrase start (option `fallback_to_metadata_mixer`, default on) instead of going to IDLE, and switch back when audio returns.

### 5.4 Profile METADATA_MIXER

> **Note to the implementer:** mixer and player data arrive through the existing **Music Data API v1** of QLC++ (`MUSIC-MODE-API.md`: `deck.state`, `mixer.state`, `track.loaded`, `track.analysis`, `event`); Section 25.7 maps the contract below to it. **Not** part of this specification, and **specified later in a separate document**: the bridge that delivers the mixer data of the real device (for example the Pioneer XDJ-RX3: transport, protocol, update rates, device specifics) and the API fields that v1 does not have yet (listed in 25.7). Until then:
> - implement the visual logic against the contract in 5.4.1-5.4.3, read from the Music Data API;
> - do not implement or guess any device protocol, and do not extend the API for the missing fields;
> - develop and test with a simulated source that sends Music Data API messages (manual controls and scripted sequences), and record and replay mixer sessions as message streams (25.7);
> - treat every field of the contract as optional: the later interface may not deliver all of them, and the visuals MUST degrade per 5.4.4.

#### 5.4.1 Data contract: track metadata (per deck, on track load)

| Field | Meaning | Required |
|---|---|---|
| `track_id` | stable identifier | yes |
| `title`, `artist`, `version` | display texts, version/remix name | title/artist yes |
| `genre`, `tags[]` | genre and user tags/labels | no |
| `bpm` | analyzed tempo of the track (at 0% pitch) | no (strongly recommended) |
| `key` | musical key (Camelot or standard notation) | no |
| `duration` | track length | no |
| `year` | release year (era hint) | no |
| `rating`, `color_tag`, `comment` | library rating, color label, comment field (may contain an energy level written by key-detection tools) | no |
| `artwork_colors` | dominant colors extracted from the cover image, as data only (never displayed) | no |
| `synced_lyrics` | line-timed lyrics found by title/artist/duration (13.3) | no |

#### 5.4.2 Data contract: mixer state

Per channel:

| Field | Range / meaning |
|---|---|
| `fader` | 0..1 |
| `trim` | normalized gain |
| `eq_high`, `eq_mid`, `eq_low` | linear gain: 0 (kill) .. 1 (unity) .. about 2 (boost), as in the Music Data API |
| `filter` | -1 (full low-pass) .. 0 (off) .. +1 (full high-pass), e.g. a color/filter knob |
| `cue` | headphone cue on/off |
| `xfader_assign` | A / THRU / B |
| `source_deck` | which deck feeds the channel |
| `level_meter` | optional coarse channel level as reported by the mixer (not an audio analysis; marked "meter-derived") |

Global:

| Field | Range / meaning |
|---|---|
| `crossfader` | -1 (A) .. +1 (B) |
| `crossfader_curve` | if reported |
| `master_level` | 0..1 |
| `mic_on`, `mic_level` | optional |
| `beat_fx` | type, on/off, beat division, depth/level, target channel |
| `color_fx` | type (e.g. space, echo, crush, noise, filter, pitch), on/off, parameter, target channel |

#### 5.4.3 Data contract: player / deck transport

| Field | Meaning |
|---|---|
| `loaded_track_id` | links to 5.4.1 |
| `play_state` | playing, paused, cueing, stopped |
| `position`, `position_ratio` | playback position (time and fraction of duration) |
| `tempo_percent`, `effective_bpm` | pitch fader and resulting tempo |
| `sync`, `master` | sync and tempo-master flags |
| `beat_number`, `beat_in_bar`, `bar_number` | beat position, if the player reports it |
| `loop_active`, `loop_length` | |
| `hot_cue_event` | hot cue triggered (with cue id/name/color) |
| `jog_activity` | scratch / pitch bend activity |
| `reverse`, `slip`, `brake` | special playback states |

Design requirement for the later interface: DJ actions SHOULD become visible on the screens within about 50 ms, otherwise the coupling to the DJ's hands feels laggy.

#### 5.4.4 Levels inside the profile

| Level | Available | Visual capability |
|---|---|---|
| MM0 | metadata tags + mixer state; no playback position, no beat position | track world and palette from metadata; free-running motion at `bpm x tempo` (no beat phase); visuals driven by DJ gestures (5.4.6); transitions from faders and crossfader; title card when a track becomes audible |
| MM1 | + player transport including position and beat/bar position | beat- and bar-locked motion, cuts on downbeats, phrase grid by bar counting, synced lyrics, position-in-track arc |
| MM2 | + library analysis stored with the track (beat grid, phrase analysis, cues with names/colors, waveform preview per beat) | section playbook from phrases (as T2 in Section 10), planned build/suck/drop from phrase boundaries, energy curve from the waveform preview, cue names as annotations (LC 18.4) |

Library analysis is precomputed data from the DJ library, not a live audio signal, so it is allowed in this profile (option `allow_library_analysis`, default on; off = MM0/MM1 only).

#### 5.4.5 How decisions are derived

| Decision | Source in METADATA_MIXER |
|---|---|
| Genre profile, track world | `genre` and `tags`; fallback from BPM range only (tempo rules of LC 15.4); `year` MAY bias toward era-typical worlds (e.g. LATTICE for retro) |
| Palette | shared show palette (default, see 5.4.9); with `strict_isolation` the visuals choose it themselves from `key`/mode, genre affinity, BPM and energy level (arousal), `color_tag`, and `artwork_colors` as a weak hint |
| Tempo and clock | `effective_bpm`; beat phase from `beat_number`/`beat_in_bar` (MM1+); otherwise no phase: motion is tempo-scaled but not beat-locked, and no beat-locked accents are shown |
| Energy | prior from metadata (energy level in `comment`/tags, genre, BPM) x audible weight of the deck (fader, crossfader) x EQ/filter modifiers (low kill and high-pass lower the energy and raise `tension`); at MM2 the waveform preview at the current position replaces the prior; confidence <= 0.6 at MM0/MM1 |
| Sections | MM2: from phrase analysis with the real player position; MM0/MM1: no section labels; only a weak track arc from `position_ratio` (intro zone, outro zone) used for R1 decisions such as progressive reveal and layer removal |
| Events | DJ gestures (5.4.6) and, at MM2, planned boundaries that the player position actually reaches |
| Mix transitions | directly and exactly from faders, crossfader and EQ (more precise than audio inference); master switching as LC 17.1 |
| Title card | when a deck becomes the audible master (fader/crossfader weight), at the next phrase start (MM1+) or after 4 s (MM0) |
| Lyrics | only at MM1+ (needs the playback position) and only with synced lyrics; because vocal analysis is missing, lyrics are off by default when `version` indicates a remix, edit, extended or VIP mix, or when `duration` differs from the lyric source's duration by more than `lyrics_duration_tolerance` |

#### 5.4.6 DJ gestures as visual events

| Gesture | Visual response | Risk class |
|---|---|---|
| Track loaded on a deck | prepare that track's world; preview on the DJ monitor; nothing on audience surfaces | - |
| Deck becomes audible (fader up, crossfader toward it) | transition progress = audibility weight (BLEND/SPLIT, Section 18) | R2 |
| Fader cut (fader to 0 and back within `fader_cut_window`) | CUT_BLACK on that deck's image layer, then PULSE on return | R3 (deliberate) |
| Fast crossfader or fader scratching (several cuts per beat) | mapped to non-flash forms: the split boundary jitters, small-area glitches; never full-surface flashes above the cap | R1 |
| Low EQ kill (`eq_low` below `bass_kill_threshold`) | bass-bound large forms freeze, THIN, `tension` rises | R1 |
| Low EQ return to unity within `bass_return_window` after at least `bass_kill_min` of kill | release HIT (DROP_HIT style) on the next downbeat (MM1+) or immediately (MM0) | R3 (deliberate drop gesture) |
| Bass swap (low EQ of one deck down while the other comes up within 1 bar) | world switch (BASS_SWAP, Section 18) | R2 |
| Filter sweep to high-pass / low-pass | THIN + tension / DEFOCUS + darkening; return to center with the fader up: PULSE, or HIT after a long sweep | R1 / R3 on release |
| Beat FX on (echo, delay, reverb, roll, flanger ...) | FEEDBACK, STUTTER at the FX beat division, BLOOM etc. (as Section 18); amount follows FX depth; FX off: PULSE | R2 |
| Color FX (space, echo, crush, noise, pitch) | BLOOM / FEEDBACK / PIXELATE / GRAIN / CHROMA, amount follows the parameter | R2 |
| Loop on | world keeps evolving through the variation engine; short loops (roll, <= 1 beat): STUTTER; loop off: PULSE | R1 |
| Hot cue jump | MM2: transition to the section of the jump target (CUT on the next downbeat); otherwise small variation | R2 |
| Play / pause, brake | play: world starts at its INTRO state; brake: TIME_STRETCH to a stop | R2 |
| Reverse | camera motion reverses while reverse is held | R1 |
| Tempo change | motion speed follows; jumps > 8%: small variation | R1 |
| Jog scratch | no shake; optional subtle scrub of the scene time | R1 |
| Mic on | suggests the SPEECH moment on the DJ monitor (operator confirms); automatic only if `mic_triggers_speech` = auto | - |
| All audible faders down or master level near 0 for 2 s | IDLE | R2 |

#### 5.4.7 Modulator bus in this profile

- **Available**: clock modulators (MM1+), structure modulators from priors and gestures (`energy`, `tension`, `release`), character priors from metadata (`arousal`, `valence`), and the **mixer modulators**:

| Mixer modulator | Meaning |
|---|---|
| `deck_weight_d` | audibility weight per deck (fader x crossfader) |
| `fader_d`, `xfade` | raw positions |
| `eq_low_d`, `eq_mid_d`, `eq_high_d` | EQ positions |
| `filter_d` | -1..+1 |
| `fx_on`, `fx_depth`, `fx_division` | effect state |
| `tempo_d` | tempo factor |
| `loop_active_d`, `loop_length_d` | loop state |
| `meter_d` | optional channel meter (coarse, marked meter-derived) |

- **Not available** (confidence 0): band levels, hits and presence, stem modulators, `novelty`, vocal modulators. If `meter_d` exists, `level_ALL` per deck MAY be derived from it, but no hits.
- **Mixer as instrument** (default bindings, consistent with the spatial-frequency mapping of Section 8): `eq_low` -> large, slow forms (scale, deformation); `eq_mid` -> presence and brightness of the main subject; `eq_high` -> fine detail (sparkle, grain, line detail); `filter_d` -> THIN / DEFOCUS; `deck_weight_d` -> visibility of that deck's world; `xfade` -> split boundary; `fx_depth` -> post-effect amount; `tempo_d` -> motion speed.
- **Synthetic beat pulse** (MM1+): `beat_pulse` from the player clock MAY drive pulses at depth <= `synthetic_pulse_depth`, only while the deck's low EQ is open and its fader is up; it is never treated as a hit and never used for R3 actions.

#### 5.4.8 Confidence and reality check

- R3 actions only from (a) planned boundaries at MM2 that the real player position reaches, or (b) the deliberate gestures marked R3 in 5.4.6. Everything else is R1/R2.
- **Mixer reality check** replaces the live-audio reality check (LC 5.3): a planned drop hit does not fire if the deck is not audible (fader down, crossfader away) or its low EQ is killed at that moment; if the DJ loops before the drop, the position never reaches the boundary and nothing fires.
- BLACK_SUCK only as a planned event at MM2 before a phrase labeled as a drop, under the same checks; otherwise only reactively on a fader cut.

#### 5.4.9 Relation to the lighting

- The lighting keeps its own input tier; this profile only restricts the visual inputs.
- Show-level decisions that are not derived from audio stay shared: palette (default; `strict_isolation` = own metadata palette), overrides, moments, budgets, layout and the **combined flash ledger** (Section 15.3, unchanged).
- Lighting events that come from audio analysis (e.g. an audio-detected drop) are not used by the visuals in this profile. UNISON coupling remains for events both sides know: planned phrase boundaries (MM2 / lighting T2) and DJ gestures.
- Safety (Section 20) applies unchanged.

#### 5.4.10 DJ monitor

The HUD (Section 6.5) shows the active input profile and level (e.g. "METADATA_MIXER - MM1"), which features are unavailable (e.g. "no audio hits, lyrics off: remix"), and a short log of recognized gestures (e.g. "bass return deck 2 -> hit").

---

## 6. Output surfaces

### 6.1 Surface types

| Type | Description | Key properties |
|---|---|---|
| PROJECTION | front or rear projection on a screen or wall | reflective: black level rises with room light and light spill; large image; input lag of the projector |
| LED_WALL | LED panels | self-emissive, deep blacks, very bright; pixel pitch limits detail; lights the room itself |
| TV | TV or monitor facing the audience | small; fine detail possible; limited visibility from afar |
| MAPPED | projection onto objects (DJ booth front, cubes, columns, walls with architecture) via masks/warp | content follows geometry (faces, edges) |
| DJ_MONITOR | screen at the DJ setup | operator preview and information, not for the audience (unless configured) |

### 6.2 Surface data (per surface)

| Field | Meaning |
|---|---|
| `id`, `type`, `role` | |
| `resolution`, `aspect` | pixels |
| `position`, `size`, `orientation` | in the room coordinate system of LC 8.3.1 (center, width/height in meters, facing direction) |
| `viewing_distance` | typical min/max distance of the audience (m) |
| `pixel_pitch` | LED only (mm) |
| `peak_brightness`, `black_level` | measured or estimated in the room (contrast in situ) |
| `ambient_exposure` | how much room light and fixture spill hit the surface (projection) |
| `latency` | input-to-light delay (ms), measured |
| `mask` / `faces[]` / `edges[]` | MAPPED: geometry of the object (faces, outlines, order) |
| `max_output` | brightness limit as fraction of panel/projector maximum (venue profile, Section 17) |

### 6.3 Surface roles and distribution modes

| Role | Content |
|---|---|
| MAIN | the hero image: full scene, text |
| EXTENSION | side screens that continue the main image (span) or show a reduced version of it |
| AMBIENT | low-detail texture (ceiling or wall projection): slow fields, gradients, particles only |
| ACCENT | mapped objects and small LED surfaces: outlines, face fills, sweeps, hits; behaves almost like a lighting fixture |
| DJ_MONITOR | program preview plus operator HUD (Section 6.5) |

| Distribution mode | Description | Use |
|---|---|---|
| CLONE | same image on all surfaces of a role | simple setups, TVs |
| SPAN | one large virtual canvas over several surfaces according to their physical positions; gaps are respected (content continues "behind" the gap) | wide stages, side screens |
| ROLE_SPLIT | different layers per surface (main scene on MAIN, particles on EXTENSION, outlines on ACCENT) | mixed setups |
| MIRROR | left/right surfaces mirrored | symmetric stages |
| SPATIAL | the surface is an emitter of the lighting spatial fields (LC 9.10): a plane wave or shockwave passes over it at its physical position | always active for VL3 accents at layout level L1+ |

### 6.4 Surface-specific rendering rules

**PROJECTION**
- Design on dark backgrounds with bright, bold elements; projection contrast falls sharply with room light, so dark visuals need more brightness and high contrast.
- Avoid large white areas: they lift the whole room, kill the lighting contrast and glare in dark rooms (APL caps, Section 7.7).
- The lighting MUST NOT aim washes or beams at projection surfaces unless a look does it on purpose (registered as no-go targets for movers and as excluded footprints for floods; Section 15.4).
- In fog, a projector's light cone becomes visible: scenes made of thin bright lines on black produce visible rays in the air. This MAY be used deliberately (breakdowns, techno) when atmosphere is available.

**LED_WALL**
- Self-emissive: blacks are truly black, so negative space works best here.
- Minimum feature size: lines at least 2 physical pixels wide (3 for moving lines), text per Section 13.6; very detailed content looks poor on coarse pixel pitches, and text needs good contrast.
- Brightness MUST be capped by the venue profile: at full output an LED wall in a dark room is a blinder; its light also counts in the combined flash ledger (Section 15.3).
- Avoid fine high-contrast textures that cause moire on cameras (optional camera mode as in LC 19.8).

**TV**
- More detail possible, but legibility of text from the dance floor is limited: titles and countdowns larger than on a wall in relative terms.

**MAPPED**
- Content follows the object: outline tracing along `edges[]` in order, face fills and face chases along `faces[]`, sweeps across faces according to their physical positions.
- Mapped objects are treated like lighting fixtures in timing and spatial fields; their accents follow the lighting accents (UNISON by default).
- No text on mapped objects except on faces marked as flat text areas.

**DJ_MONITOR** (Section 6.5)

### 6.5 DJ monitor HUD

Shows, in a layout that does not disturb the DJ:
- program preview of MAIN (and optionally all surfaces as thumbnails);
- active input profile and level (Section 5.4.10);
- current section, energy band, escalation level, bars to the next boundary, next planned event (e.g. "DROP in 8 bars");
- tier and confidence per deck, lighting master;
- text queue (next event text, lyrics on/off and offset), active overrides;
- safety status: flash ledger usage in the last seconds, pattern guard activity, frame-time headroom.
The HUD is never sent to audience surfaces.

### 6.6 Latency and synchronization

- Each surface's measured latency is compensated so that visual accents become visible on the same grid point as the light accents (LC 8.5 rule 1). Rendering MUST therefore schedule frames ahead using the shared timeline (beat-locked rendering, not "react to the last audio frame").
- At T0 (no player clock) the predicted beat grid is used; reactive visuals then accept up to one frame of additional lag rather than jitter.
- In QLC++ the shared state arrives with each engine frame, about 30 times per second. The renderer schedules by beat time and extrapolates the clock between engine frames (25.3).

### 6.7 Performance and quality levels

- Target frame rate = the output refresh rate (normally 60 fps); the frame rate MUST NOT drop.
- Three quality levels per scene (HIGH, MEDIUM, LOW) differ in resolution scale, particle counts, ray-march steps and post-processing. The engine steps down automatically when frame time headroom falls below 20% and steps up again only after 8 bars of headroom, at a phrase boundary.
- The next scene (from the plan, T2+) is prepared at least 2 bars before it is needed, so scene changes never hitch.
- In QLC++ the quality levels are the quality presets of the 3D preview (25.4).
- Reference machine: a desktop with an RTX 5070 Ti class GPU (16 GB VRAM), the product owner's PC. Defaults SHOULD run at HIGH quality on one 4K output or several 1080p outputs on such a machine.

---

## 7. Visual vocabulary

### 7.1 Scene families (generative worlds)

A scene family is a type of generative world. Each family has 2-4 variants (A, B, C ...) that differ in geometry, camera vocabulary and texture, and exposes standard parameters: `speed`, `density`, `complexity`, `symmetry`, `scale`, `line_weight`, `glow`, `camera_mode`. All families take their colors only from the palette (Section 7.6).

| ID | World | Character | Main bindings | Energy range | Genre affinity | Cost |
|---|---|---|---|---|---|---|
| VOID | near-black space with faint noise, dust or haze | negative space, calm, waiting | `presence_ALL` -> dust density | E0-E2 | all (idle, breakdowns, techno) | low |
| TUNNEL | flight through rings, corridors or tubes | motion, tension, speed | `time_ALL` -> flight; `kick_hits` -> ring flash; `build_progress` -> speed | E2-E5 | EDM, techno, DnB, hard, trance | medium |
| GEOMETRY | wireframes, polyhedra, lines, planes; often monochrome | precise, technical, cold | `kick_hits` -> scale punch; `snare_hits` -> edge flash; `hat_density` -> line jitter | E2-E5 | techno, minimal, hard, rock | low |
| LATTICE | infinite grids, truss-like structures, terrain grids with horizon | retro, architectural | `level_BASS` -> terrain height; `beat_phase` -> grid scroll | E2-E4 | house, electro, synth-pop, retro | low |
| PARTICLES | swarms, fountains, explosions in flow fields | organic energy, celebration | `hits_ALL` -> bursts; `hat_density` -> sparkle; `time_MID` -> flow | E1-E5 | universal | medium |
| FLUID | ink, smoke, liquid advection | emotion, softness, depth | `time_LOWMID` -> flow; `chord_change` -> color swell | E0-E3 | melodic, trance, ballad, ambient | medium-high |
| COSMOS | nebulae, star fields, abstract planets | vastness, euphoria | `time_ALL` -> drift; `release` -> star burst | E0-E4 | trance, melodic, ambient | medium |
| KALEIDO | mirror-symmetric mandalas and ornaments | hypnotic, festive, psychedelic | `beat_phase` -> rotation; `level_MID` -> petal size | E2-E5 | psy, trance, party, pop | low-medium |
| FRACTAL | zooming fractal structures | infinite, mysterious | `time_ALL` -> zoom; `valence` -> palette offset | E0-E3 | breakdowns, ambient | medium |
| LIQUID | metaballs, chrome blobs, soft reflective forms | smooth, sensual, modern | `level_BASS` -> blob size; `vocal_level` -> sheen | E1-E4 | pop, house, R&B, hip-hop | medium |
| ORGANIC | aurora, waves, caustics, clouds | natural, warm, intimate | `time_LOWMID` -> waves; `vocal_level` -> glow | E0-E3 | ballad, acoustic, chill, latin | medium |
| GLITCH | generative digital noise, scanlines, block displacement | aggressive, digital, raw | `snare_hits` -> slice; `bass_level` -> displacement | E3-E5 (accent use) | bass, hip-hop, hard, DnB | low |
| SPECTRUM | stylized audio display (bars, rings, waveform ribbons) | literal, retro | `level_b` per bar | E1-E4 | retro, party; as accent only | low |
| RIG_ECHO | a virtual room with virtual beams that mirror the real lighting (directions, colors, strobes) | the screen as a window into the light show | light feedback | E2-E5 | techno, EDM, hard, rock | medium |
| TYPO_SCENE | kinetic typography as the main image | hooks, names, sing-along | lyrics timing, `beat_phase` | E1-E4 | pop, party, events | low |

Rules:
- SPECTRUM is never the main look for more than one phrase: literal audio displays wear out fast.
- RIG_ECHO MUST use the actual lighting state (Section 15.6), not an approximation.
- Families with regular periodic structure (GEOMETRY grids, LATTICE, KALEIDO, TUNNEL rings, SPECTRUM bars) are subject to the pattern guard (Section 20.2).

### 7.2 Scene anatomy and accent hooks

Each scene is composed of up to three image layers inside VL1: background element, main subject, foreground detail (e.g. COSMOS: nebula / planet / dust). Each scene also defines named **accent hooks**, so that the generic accent layer can trigger scene-appropriate responses:

| Hook | Meaning | Example (TUNNEL / PARTICLES / GEOMETRY) |
|---|---|---|
| PULSE | small, rhythmic emphasis | ring brightens / particles swell / edges glow |
| HIT | strong one-shot accent | speed burst / burst explosion / object explodes into lines |
| SHOCKWAVE | expanding wave from a point | ring wave / radial push / concentric line wave |
| SPARKLE | fine high-frequency detail | ring glints / sparks / line glitter |
| FREEZE | short time stop (max 1 beat) | flight stops / particles hang / rotation stops |

### 7.3 Camera grammar

| Mode | Description | Typical use |
|---|---|---|
| STATIC | camera does not move | graphic looks, text moments |
| DRIFT | very slow float | idle, intros, breakdowns |
| DOLLY | forward flight | builds, drops, grooves |
| ORBIT | circling around the subject | chorus, groove |
| CRANE | vertical rise or fall | pre-chorus (rising), outros (falling) |
| PUSH_IN | slow approach, field of view narrowing | builds, pre-chorus |
| PULL_BACK | slow retreat, opening the view | breakdowns, outros |
| SNAP | instant jump to a new angle | cuts on downbeats |
| SHAKE | short impact shake | drop hits, impacts (max 1/2 beat, small amplitude) |

Speeds come from the feel tempo: a forward flight covers one "segment" (ring, grid cell) per beat or per bar, depending on the section. Camera speed changes are eased over at least 1 beat, except SNAP and SHAKE. Comfort caps in Section 20.4.

### 7.4 Post-processing

| Effect | Description | Rules |
|---|---|---|
| GRADE | maps the scene's luminance and hue to the current palette slots | always on; this is what keeps the screen in the light show's colors |
| BLOOM | glow around bright elements | intensity follows energy; capped by APL budget |
| FEEDBACK | trails from previous frames | breakdowns, echo-outs, psychedelic looks |
| CHROMA | RGB split / chromatic aberration | accents (drop hits, glitches), decays within 1 beat |
| MIRROR | kaleidoscopic mirroring of the frame | party, psy; symmetric stages |
| PIXELATE | mosaic | retro, glitch accents |
| GRAIN | film grain / noise | rock, lo-fi, warmth |
| VIGNETTE | darker edges | focus in builds, text moments |
| ZOOM_BLUR | radial motion blur | drop hits, speed bursts |
| EDGE | outline extraction | high-pass filter response, techno |
| DEFOCUS | blur | low-pass filter response, dreamy breakdowns |
| THIN | keeps only fine structures, removes large shapes | high-pass filter response ("the bass of the image is removed") |
| STUTTER | frame/phase repeat at loop length | DJ loop rolls, fills |
| TIME_STRETCH | slows scene time | DJ brakes, dramatic stops |
| INVERT | color/luminance inversion | E5 only; always counted as a flash; budgeted |

Rules: at most two effects besides GRADE at the same time; effect intensity follows the energy band (Section 9); CHROMA, ZOOM_BLUR and INVERT are accents, not states.

### 7.5 Transitions

| Transition | Description | Use |
|---|---|---|
| CUT | instant change | on downbeats and phrase starts; the default inside peak sections |
| DISSOLVE | crossfade over 1 beat to 4 bars | calm section changes, breakdowns |
| BLACK_DIP | fade through black (or a hard black gap) | into peaks (PREDROP), after outros |
| FLASH_CUT | change through a short bright frame | drop hits at E5; counted as a flash |
| WIPE_FIELD | the new scene is revealed by a lighting spatial field (plane wave, radial wave from the DJ) at the surface's physical position | section changes that the lights also mark spatially; drop shockwave |
| ZOOM_THROUGH | the camera flies into an object and emerges in the next world | build to drop, bridge to chorus |
| MORPH | parameters interpolate between two variants of the same family | variations inside a section |
| GLITCH_CUT | a few corrupted frames (max 1/4 beat) bridge two scenes | bass, hip-hop, hard |

A transition is chosen by the Visual Director according to: section change type (calm/peak), energy difference, genre profile and coupling with the lights (the lights' transition style should be echoed: a light suck = BLACK_DIP, a light shockwave = WIPE_FIELD radial).

### 7.6 Color

- Palette slots from LC 9.2 (P1, P2, P3, ACC, FLOOR) are the only color source. GRADE maps scene output onto them.
- **Slot usage**: VL0 background from FLOOR or a very dark P1; main subject in P1 (low sections) or P2 (peaks); highlights and accents in ACC; P3 for bridges and contrast moments.
- **Light match**: the dominant hue of MAIN stays within 15 degrees of the lighting's dominant hue (from light feedback) unless the coupling mode is COUNTERPOINT.
- **Gamut mapping**: colors that the lights produce with white/amber/UV emitters are mapped perceptually: warm white -> warm low-saturation orange-white, amber -> orange, UV -> deep violet at low luminance.
- **Color changes** follow LC 9.2.5 rules (section boundaries for slots, phrase starts for accent swaps); on screens, hue changes are interpolated in the perceptual space along the short way.
- **Harmonic Color mode** (LC 9.2.4) applies to visuals as well.

### 7.7 Luminance budget (APL)

Average picture level caps per energy band (MAIN, LED wall or projection; TVs and DJ monitor are exempt except for flashes):

| Band | E0 | E1 | E2 | E3 | E4 | E5 |
|---|---|---|---|---|---|---|
| APL cap (sustained) | 3% | 8% | 15% | 25% | 35% | 50% |
| Short peak (max 1 beat, counted as a flash if it is a flash) | 5% | 12% | 25% | 40% | 55% | 70% |

Further rules:
- The venue profile scales the caps (Section 17).
- **Room-adaptive**: when the lights are dark (E0-E2, no washes on), the screen stays at the lower half of its cap so it does not become the room light; when blinders or full washes are on, the cap MAY be used fully.
- A full-white frame (APL > 70%) only as an isolated FLASH_CUT, budgeted like a strobe flash.
- Text scrims (Section 13.6) are included in the APL.

### 7.8 Negative space

| Device | Behavior |
|---|---|
| BLACK_SUCK | screen to black (or a single thin line or point at center) exactly together with the lighting PREDROP_SUCK; the drop scene is prepared in this time |
| CUT_BLACK | screen to black for the duration of a musical cut, accent on re-entry |
| STILLNESS | camera and motion stop for a phrase while subtle noise keeps the image alive (never a frozen frame) |
| VOID breathing | in E0-E1 the screen MAY stay almost black for a long time; this is a valid look |

A frozen frame (identical pixels) is never shown for longer than 1 beat except during a deliberate FREEZE hook.

---

## 8. Mapping music to image

People share consistent cross-modal associations between sound and vision: brightness with loudness, elevation and lightness with pitch, and small size with high pitch (large size with low pitch). These, plus the emotion-mediated music-color associations already used in LC 9.2.3, are the basis of the default mapping:

| Musical property | Visual property |
|---|---|
| Loudness / energy | brightness, size, number of active elements, layer count |
| Pitch (melody contour, spectral centroid) | vertical position and lightness (higher = higher and lighter), size (higher = smaller) |
| Frequency band | **spatial frequency**: bass drives large, slow, low-frequency forms (deformation, terrain, blob size); highs drive fine detail (sparkles, grain, line jitter); mids drive the main subject |
| Tempo (feel tempo) | motion speed, flow speed, cut rate |
| Timbre: bright, noisy, distorted | sharp, angular, high-contrast forms, GLITCH and EDGE textures |
| Timbre: warm, soft, sustained | round, soft, blurred forms, FLUID and ORGANIC textures |
| Attack sharpness of transients | envelope of accents (SNAP vs SWELL, LC 4.4) |
| Mode and valence | palette (LC 9.2.3), lightness of P1; minor/low valence: more darkness, fewer elements, slower |
| Arousal | speed, contrast, saturation, cut rate, accent density |
| Density | particle count, complexity, number of objects |
| Energy trend rising | camera PUSH_IN/DOLLY acceleration, field of view narrowing, elements converging, `tension` |
| Energy trend falling | PULL_BACK, opening, slowing, fewer elements |
| Vocal presence | text (lyrics) on, foreground calmer, background less busy, warm glow on the main subject |
| Stereo image (if available) | horizontal position on SPAN canvases (depth <= 0.3) |
| Section | world (scene family and variant), camera mode, transition style (Section 10) |
| Phrase | variation and camera angle changes (Section 12) |

---

## 9. Energy model and visual tool unlocks

The energy bands of LC 10 also gate the visual tools. A section card can only be restricted by the band, never extended beyond it.

| Band | APL cap | Max cut rate | Camera | Post-processing | Accents per bar | Flash allowance | Text |
|---|---|---|---|---|---|---|---|
| E0 | 3% | none (dissolves only) | STATIC, DRIFT | GRADE, soft FEEDBACK, DEFOCUS | 0 | none | event texts, logos, idle info |
| E1 | 8% | 1 per phrase | DRIFT, slow PULL_BACK/ORBIT | + BLOOM low, GRAIN | 0 | none | + titles, lyrics |
| E2 | 15% | 1 per 4 bars | + slow DOLLY, CRANE | + VIGNETTE | 1 | none | titles, lyrics, short event texts |
| E3 | 25% | 1 per 2 bars | + ORBIT, SNAP on phrase starts | + MIRROR, EDGE | 2 | none | titles, lyrics |
| E4 | 35% | 1 per bar | + fast DOLLY, SNAP on downbeats | + CHROMA, ZOOM_BLUR accents | 4 | isolated flashes (budgeted) | lyrics (hook lines), no new title cards |
| E5 | 50% | 1 per beat (max) | + SHAKE on hits | + GLITCH, INVERT (budgeted) | 8 | flash sequences within the combined cap | lyrics hooks only |

Hysteresis as in LC 10.

---

## 10. Section playbook (visuals)

Each section card lists: scene, camera, rhythm bindings, post-processing, transitions, text, luminance and escalation. Scene choices are preferences; the genre profile (Section 16) picks the concrete family and variant, and the track world (Section 12.3) keeps them consistent within a track. The matching lighting behavior is in LC 11.

### 10.1 SILENCE / between tracks (IDLE)

| Aspect | Behavior |
|---|---|
| Scene | VOID or slow COSMOS/FLUID in FLOOR/P1; or the event's logo/name as a calm card (EVENT profile) |
| Camera | DRIFT, one slow movement over 30-60 s |
| Bindings | none (no audio coupling) |
| Post | GRADE, DEFOCUS low |
| Text | event name/logo allowed; no title card |
| Luminance | E0 cap (3%) |
| Exit | music starts: DISSOLVE (1 bar) into the INTRO look |

### 10.2 INTRO

| Aspect | Behavior |
|---|---|
| Scene | the track world in reduced form: low density, P1 only |
| Progressive reveal | in step with the lights (LC 11.2): phrase 1 background only; phrase 2 + main subject; phrase 3 + foreground detail; phrase 4 + rhythm bindings |
| Camera | DRIFT or slow DOLLY |
| Bindings | beat intros: `kick_hits` -> background luminance pulse, depth 0.1 |
| Post | GRADE, light BLOOM |
| Text | **title card** at the start of phrase 2 (or the first phrase start after the track has become lighting master), 8 bars, lower third, in/out on downbeats; only if metadata is known |
| Luminance | E1-E2 caps |
| Exit | VERSE: MORPH or DISSOLVE (1 bar); direct jump to DROP/CHORUS: DROP_HIT / CHORUS_HIT rules |

### 10.3 VERSE

| Aspect | Behavior |
|---|---|
| Scene | main world at medium density, P1; calmer than the chorus world |
| Camera | slow DOLLY or ORBIT; new angle every 8 bars (SNAP on the phrase start at E3, MORPH below) |
| Bindings | `kick_hits` -> background breathing (depth 0.2); `snare_hits` -> edge glow (depth 0.2); `hat_density` -> sparkle (low, E3 only) |
| Post | GRADE, BLOOM low |
| Text | lyrics (LINE style) if synced lyrics are available (Section 13.4) |
| Luminance | E2-E3 caps |
| Escalation | verse 2: +1 layer or +20% density |
| Exit | PRE_CHORUS: continuous; CHORUS: CHORUS_HIT |

### 10.4 PRE_CHORUS

| Aspect | Behavior |
|---|---|
| Scene | same world, density rising; elements rise upward (visual HEIGHT_RISE) |
| Camera | PUSH_IN or CRANE up, field of view narrowing |
| Color | moving from P1 toward P2 over the section |
| Bindings | as verse, depths +50% toward the end |
| Text | lyrics continue |
| Last half beat | "inhale": APL -30% for 1/2 beat before an energy jump of >= 0.15 |

### 10.5 BUILD

Driven by `build_progress` p (LC 11.5); same three phases as the lights.

| Phase | Behavior |
|---|---|
| A gather (p 0-0.5) | TUNNEL, converging GEOMETRY or particles streaming to the center (implosion); camera DOLLY accelerating (segment per bar -> per beat); colors converge; VIGNETTE tightening; `tension` drives density |
| B intensify (p 0.5-0.95) | flight speed and STUTTER follow the snare-roll subdivision on small elements (rings, particles, outlines), large-area changes stay under the combined flash cap; FEEDBACK rising; color collapses to one color (P2 or white); optional ZOOM_THROUGH prepared |
| C suck (last beat or the exact pre-drop gap) | BLACK_SUCK together with the lights; the drop scene is preloaded; optionally one thin line or point remains at center |

Rules as LC 11.5: at T0/T1 phase C only reactively (on a CUT); fake builds end with TEASE (Section 22) instead of a suck; build 2 > build 1; last build uses everything the profile allows.

### 10.6 DROP

**DROP_HIT (first downbeat, 1-2 beats)** - R3 action:

| Aspect | Behavior |
|---|---|
| Transition | CUT from black, or FLASH_CUT at E5 (counted), or WIPE_FIELD radial from the DJ position (shockwave across all surfaces, traverse 1/4-1/2 beat), or ZOOM_THROUGH completed |
| Scene | the drop world at full density, P2 / ACC |
| Camera | SNAP to the hero angle + SHAKE (max 1/2 beat) |
| Post | BLOOM high, CHROMA burst decaying within 1 beat, ZOOM_BLUR burst |
| Luminance | short peak cap (E5: 70% for max 1 beat), then sustained cap |
| Variants | rotated like the light hit variants (LC 11.6): A flash + fan, B dark-to-color snap, C center-out burst, D glitch burst (E5 only) |

**DROP_DRIVE (sustain)**

| Aspect | Behavior |
|---|---|
| Scene | high-energy world (TUNNEL fast, PARTICLES, GEOMETRY, RIG_ECHO, GLITCH accents; per genre) |
| Camera | fast DOLLY or ORBIT; cuts between angles of the same world on downbeats, typically every 1-2 bars, max 1 per beat at E5 |
| Bindings | `kick_hits` -> scale/zoom punch (depth 0.4-0.6); `snare_hits` -> slice/edge flash (small area); `hat_density` -> sparkles; `bass_level` -> large-scale deformation (bass genres) |
| Post | two effects at most (e.g. BLOOM + CHROMA accents) |
| Cadence | small variation every 4 bars, big every 8 bars (LC 13.3) |
| Escalation | drop 2: different hit variant, +1 tool, faster cuts; final drop: maximum allowed |
| Half-time drops | camera at half speed with heavy SNAP hits on the snare (beat 3); bass envelope drives deformation |

### 10.7 CHORUS (song chorus / refrain)

| Aspect | Behavior |
|---|---|
| CHORUS_HIT | lighter than DROP_HIT: CUT or WIPE_FIELD into the chorus world, ACC glow 70% decaying over 2 beats, no FLASH_CUT unless the genre allows |
| Scene | open, colorful, anthemic: LIQUID, PARTICLES, KALEIDO, COSMOS, TYPO_SCENE; P1/P2 gradient |
| Camera | wide, big slow moves (ORBIT, CRANE), slower and bigger than in drops; cuts every 2-4 bars |
| Bindings | `kick_hits` -> pulse depth 0.3; `snare_hits` -> left/right alternation on SPAN; `vocal_level` -> glow of the main subject |
| Text | lyrics; the hook line MAY be shown as HOOK (big kinetic words), see 13.4 |
| Luminance | E4 caps |
| Escalation | chorus 2: +1 layer, +HOOK text; final chorus: + KEY_CHANGE response (palette +30 degrees hue or the brighter variant), + audience-facing "sing-along" look (TYPO_SCENE with the hook) |

### 10.8 GROOVE

| Aspect | Behavior |
|---|---|
| Scene | hypnotic: GEOMETRY, LATTICE, RIG_ECHO, slow TUNNEL; one hue + ACC |
| Camera | steady DOLLY or slow ORBIT; cuts only on phrase starts |
| Evolution | every 16 bars one parameter family moves (complexity, symmetry, density or camera mode), so a 64-bar groove visibly develops |
| Bindings | `kick_hits` -> subtle pulse (depth 0.2-0.3); `hat_density` -> fine detail |
| Luminance | E3-E4 caps |
| Event looks | every 32-64 bars at E4+, one signature moment (e.g. RIG_ECHO tunnel matching TECHNO_TUNNEL, Section 22) |

### 10.9 BREAKDOWN

| Aspect | Behavior |
|---|---|
| Transition in | DISSOLVE over 1-2 bars (or CUT to darkness if the music drops out abruptly) |
| Scene | FLUID, COSMOS, ORGANIC, FRACTAL; P3 or deep P1; wide and slow |
| Camera | PULL_BACK and slow ORBIT; no cuts |
| Bindings | no beat bindings; T3: `chord_change` -> slow color/brightness swells, `lead_pitch` -> vertical motion of the main element |
| Post | FEEDBACK, DEFOCUS, BLOOM soft |
| Text | lyrics if vocals; no title cards |
| Luminance | E1-E2 caps |
| Exit | into BUILD: gathering starts in the last 2 bars |

### 10.10 BRIDGE

New perspective: P3, a scene family or camera mode not used before in the track, MORPH or DISSOLVE in, reduced bindings. The return to the chorus after a bridge uses the strongest CHORUS_HIT of the song.

### 10.11 SOLO

Focus on the lead instrument: RIG_ECHO with a single virtual spotlight, or the main subject following `lead_pitch` (melody contour as height); background in saturated P2 at low luminance; rock/metal: GRAIN + EDGE.

### 10.12 OUTRO

Reverse progressive reveal (remove one layer per phrase: bindings first, then foreground, then main subject); camera PULL_BACK; palette back to P1; at the end of a playlist: DISSOLVE into IDLE over 4 bars. In DJ mixes the transition logic (Section 18) takes over.

### 10.13 Special situations

| Situation | Behavior |
|---|---|
| CUT (stop-time, gap) | CUT_BLACK for its duration (within 1/16 beat at T2+, reactive at T0), accent HIT on re-entry |
| A cappella / vocal only | TYPO_SCENE with the lyrics large (if synced) over a soft ORGANIC/FLUID background; otherwise soft background only |
| Fake drop / tease | TEASE (Section 22) instead of BLACK_SUCK |
| Track starts at full energy | DROP_DRIVE; hit on the next downbeat (LC 7.2 "never fire a late hit") |
| Beatless / clock confidence < 0.5 | free-running scenes, no beat bindings, no cuts; changes only on strong novelty, by DISSOLVE |
| Speech detected or SPEECH moment | Section 19.3 |

---

## 11. Rhythm coupling

### 11.1 Lead bindings per section

| Element | INTRO | VERSE | PRE | BUILD | DROP | CHORUS | GROOVE | BREAKDOWN |
|---|---|---|---|---|---|---|---|---|
| Kick | background pulse (low) | background breathing | breathing +50% | segment/ring pulses (if kick present) | scale/zoom punch | pulse | subtle pulse | - |
| Snare/clap | - | edge glow | edge glow | stutter on roll (small area) | slice / edge flash | L/R alternation | fine accent | - |
| Hats | - | sparkle (E3) | sparkle | - | sparkles | sparkles | fine detail | texture (very low) |
| Bass | - | - | - | - | deformation (bass genres) | - | large slow forms | - |
| Vocal | text | text, glow | text | - | - | text, glow | - | text |
| Melody/chords (T3) | - | - | - | - | - | - | - | color swells, height |
| Impact | HIT | HIT | HIT | (build end) | HIT | HIT | HIT | soft HIT |

### 11.2 Caps

- Accent-layer triggers per bar: as LC 12.2 (E2: 1, E3: 2, E4: 4, E5: 8).
- Cuts per band: Section 9.
- Visible pulse depth on large areas: E2 <= 0.2, E3 <= 0.3, E4 <= 0.5, E5 <= 0.6. Pulses with a luminance swing of 50% or more over large areas count as flashes (Section 20.1).
- Max four simultaneous bindings per scene (Section 5.2).

### 11.3 Spatial rhythm on surfaces

At layout level L1+ surfaces sample the lighting spatial rhythm (LC 12.5): left/right alternations land on the left or right screens (or halves of a SPAN canvas), shockwaves cross all surfaces at their physical positions, frequency-to-height maps bass to the lower part and highs to the upper part of tall surfaces.

---

## 12. Phrasing, variation and track identity

### 12.1 Phrase behavior

Phrase grid as LC 13.1. On phrase starts at E3+: a small accent (PULSE) and the scheduled variation; turnarounds (last bar of a phrase) MAY accelerate the camera or run a STUTTER over the last 2 beats; at T2+ the last phrase before a bigger section gets a subtle lift.

### 12.2 Variation operators

| Small (every small-variation interval) | Big (every big-variation interval) |
|---|---|
| new camera angle within the same mode | new camera mode |
| mirror/symmetry change | new variant of the same family (MORPH) |
| direction of flow or flight reversed | swap of P1/P2 roles in the image |
| post-effect swap (one of the two) | change of foreground element type |
| density +/- one step | STILLNESS phrase |
| accent hook style change | spatial distribution change (CLONE <-> MIRROR <-> SPAN) |

Max one big operator per phrase; cadence per section as LC 13.3, multiplied by the genre's `cadence` factor.

### 12.3 Track world

When a track becomes lighting master (or at track load at T2+), the Visual Director assigns a **track world**:
- one scene family and variant per section group (calm sections, peak sections, breakdown/bridge);
- the palette (shared with the lights);
- a camera vocabulary (two or three modes);
- a seed for all random choices (deterministic per track at T2+, so the same song looks the same each time unless variety mode is on).

Repeated sections return to their world and escalate (Section 14.1). Across tracks the freshness memory (LC 14.4) avoids repeating the same peak family in consecutive tracks.

---

## 13. Text and typography

### 13.1 Text types and priorities

| Type | Content | Priority (high to low) |
|---|---|---|
| Override text | operator message marked urgent, countdown | 1 |
| Lyrics | synced lyrics of the vocal-leading deck | 2 |
| Event texts | names, messages, logos, schedules | 3 |
| Title card | title and artist | 4 |

Only one text element is visible at a time on a surface (lyrics count as one element, max 2 lines). Lower priorities wait in a queue.

### 13.2 Title card

- Shown when a track becomes lighting master and metadata is known: at the start of the second phrase of the intro, or at the first phrase start after the mix transition has completed. Never during BUILD phase C, DROP_HIT or CHORUS_HIT.
- Duration 8 bars; enters on a downbeat with SWELL, leaves at a phrase end.
- Layout: lower third (calm sections) or small center card (IDLE between tracks); format "TITLE" (large) + "ARTIST" (small); remix/version in the artist line.
- Not shown at T0 without metadata; not repeated for the same track within 10 minutes.
- Genre style per Section 13.6.

### 13.3 Lyrics sources and timing

- Required: **line-synced lyrics** (timestamped lines, e.g. LRC); word-level timing is optional (enhanced LRC or word-timed formats). Open databases such as LRCLIB provide both synced (LRC) and plain lyrics per track.
- Plain lyrics without timestamps are not shown as running lyrics (they cannot be placed correctly).
- **Playback mapping**: lyric timestamps refer to the original track; they MUST be mapped through the player's actual playback position, including tempo changes (pitch fader), jumps, loops and hot-cue jumps. When a loop repeats, the lyric line of the looped region repeats.
- **Offset calibration**: per track offset (stored at T4); T3 MAY estimate the offset by aligning lyric lines with vocal activity in the vocal stem.
- **Version mismatch**: remixes, edits and extended mixes often do not match the original timing. If vocal activity (T3) or the expected vocal presence does not match the lyric timeline within 1/2 beat for two consecutive lines, lyrics are hidden for the track (confidence too low) and the HUD shows "lyrics mismatch".
- **DJ mix**: only the lyrics of the deck whose vocals are audible (vocal presence and fader weight); during a blend with two vocal tracks, lyrics are hidden.

### 13.4 Lyrics display styles

| Style | Description | Use |
|---|---|---|
| LINE | current line, next line small below; the current line brightens as it is sung (word highlight if word timing exists) | verses, ballads |
| KINETIC | words appear one by one with the beat/word timing, small animated motion | pop, hip-hop, rhythmic vocals |
| HOOK | the hook line or a key word fills the screen as part of the image (TYPO_SCENE) | choruses (from chorus 2), sing-along, final chorus |
| SUBTLE | small lower-third line | when the scene is the focus, or in club profiles |

Rules:
- Lyrics appear 1/2 beat before the line is sung and disappear 1 beat after it ends (or at the next line).
- HOOK at most once per 8 bars; never for the same words twice in a row.
- No lyrics during PREDROP_SUCK and DROP_HIT; in DROP_DRIVE only HOOK or SUBTLE.
- Profanity filter (default on in the EVENT profile): words on a configurable list are masked.
- Unicode and language-specific characters (umlauts, accents) MUST render correctly.
- Sources and their order in QLC++: Section 25.8.
- Note: displaying lyrics at public events can require a license from the rights holders; this is the operator's responsibility and outside this specification.

### 13.5 Event texts

| Item | Rules |
|---|---|
| Names (couple, birthday person, host) | used by moments (Section 19.3) and as idle cards |
| Messages | operator queue; shown in E0-E3 sections or between tracks; min 4 bars, max 16 bars; never during BUILD phase C, DROP_HIT or CHORUS_HIT unless urgent |
| Logos | vector assets; as idle card, as "logo sting" on a drop hit (operator-enabled, budgeted like a hit variant), or as a small corner bug (EVENT/CLUB, optional) |
| Countdown | large numerals, synced to seconds (or to bars if aligned to music); ends with a CELEBRATION look (Section 22) |
| Schedules | e.g. "Buffet open", shown between tracks or in calm sections |
| Song wishes (optional) | message of an approved song request when the requested song starts; rules as for messages; sources in Section 25.8 |

### 13.6 Typography rules

| Rule | Default |
|---|---|
| Font categories by genre | TECHNO/HARD: geometric or industrial sans, monospace accents; EDM/BASS/DNB: bold condensed sans; HOUSE/LATIN: rounded geometric sans; POP/PARTY: friendly bold sans; HIPHOP: heavy condensed or graffiti-like display; ROCK: grotesk/condensed with grain; BALLAD/EVENT moments: elegant serif or script; TRANCE/AMBIENT: thin wide sans |
| Minimum cap height | `cap_height >= max_viewing_distance / 120` (about 8 mm per meter of distance), and at least 4% of the surface height; LED walls: at least 12 physical pixels |
| Line length | max 32 characters for HOOK, 42 for LINE; max 2 lines |
| Contrast | text luminance at least 4.5:1 against the local background; the compositor darkens or blurs the image behind text with a soft **scrim** when needed |
| Safe area | inner 80% (projection), inner 90% (LED/TV); never across a gap between two surfaces of a SPAN |
| Motion | text enters/leaves on beats (SWELL), MAY scale gently (<= 5%) with the beat; text never flashes and never strobes |
| Surfaces | MAIN; duplicated on EXTENSION only if MAIN is not visible from all audience areas; never on AMBIENT or MAPPED (except designated flat faces) |

---

## 14. Dramaturgy and budgets

### 14.1 Escalation in visuals

| Level (LC 14.1) | Visual additions |
|---|---|
| L1 | world as defined, medium density, one post effect |
| L2 | +1 layer or +density, faster cuts (x0.5 interval), a different hit variant, HOOK text allowed |
| L3 | maximum density and speed of the profile, second post effect, signature hit (FLASH_CUT or logo sting if enabled), sing-along HOOK |

### 14.2 Budgets and cooldowns

| Tool | Rule |
|---|---|
| Flashes (FLASH_CUT, INVERT, large-area luminance pulses) | combined flash ledger with the lights (Section 15.3); visual flashes use the same per-minute budget as strobes in the venue profile |
| Signature moments (KALEIDO explosion, RIG_ECHO tunnel, logo sting) | cooldown 32 bars, max once per track each |
| SHAKE | max once per 4 bars |
| GLITCH_CUT | max once per 8 bars |
| HOOK text | max once per 8 bars |

Budget pre-allocation and running budgets as LC 14.3.

### 14.3 Night arc

As LC 14.2: warm-up phase lowers APL caps by 20% and halves the cut rate; closing favors warm worlds and sing-along text.

### 14.4 Plan vs. react

At T2+ the shared show plan (LC 14.5) contains for every section: scene family/variant, camera vocabulary, transition into the section, text plan (title card slot, lyric availability, hook moments), budget reservations. Scenes for the next section are prepared at least 2 bars ahead (Section 6.7). At T0/T1 the Visual Director reacts with hysteresis and the confidence policy (LC 7).

---

## 15. Coupling with the lighting

### 15.1 Single source of truth

The shared Show Director decides section, look, palette, escalation, budgets, events and spatial fields once. The lighting renderer and the Visual Director only render. If one renderer is unavailable (no screens, or no fixtures), the other works unchanged.

### 15.2 Coupling modes

| Mode | Meaning | Example |
|---|---|---|
| UNISON | screen and lights hit, darken and change together | drop hit, pre-drop suck, build, breakdown |
| COMPLEMENT | screen and lights share the structure but carry different rhythmic elements or motion | lights pulse on the kick, screen moves with hats and snare; lights hold a static look while the screen flies |
| COUNTERPOINT | one medium deliberately rests while the other peaks, to avoid overload | strobe storm on the lights: screen goes dark or nearly static; big screen moment: lights hold back |
| SPOTLIGHT | the screen carries the moment, the lights support and dim | hook lyrics, countdown, names, logo sting |

Default mode per section:

| Section | Mode |
|---|---|
| IDLE, INTRO | UNISON |
| VERSE | COMPLEMENT |
| PRE_CHORUS, BUILD, PREDROP_SUCK, DROP_HIT | UNISON |
| DROP_DRIVE | COMPLEMENT |
| CHORUS | UNISON; SPOTLIGHT for HOOK lines |
| GROOVE | COMPLEMENT |
| BREAKDOWN, OUTRO | UNISON |
| STROBE_STORM (LC 21.2) | COUNTERPOINT (screen dark or static at E1 luminance) |
| Moments with text (countdown, names) | SPOTLIGHT |

In COMPLEMENT mode the screen's lead binding is a different element than the lighting lead group's element (LC 12.1): if the lights lead with the kick, the screen leads with snare/hats or with motion.

### 15.3 Combined flash ledger

- All large-area flashes from **all** sources (strobes, blinders, large lighting pulses, screen FLASH_CUTs, INVERT, large luminance pulses on LED walls or projection) are counted in **one** ledger per audience zone.
- A screen change is a large-area flash if a luminance swing of at least 10% of the surface's peak (relative) covers 25% or more of the surface area, or if a saturated red transition covers 25% or more (Section 20.1).
- Flashes from different sources that coincide within one output frame count as one flash; flashes that are offset count separately. Therefore UNISON flashes are cheaper than staggered ones.
- The cap (default 3 per second in any 1-second window, LC 19.1; expert unlock up to 10 Hz only for CLUB/STAGE) applies to the combined count. When the budget is exhausted, visual accents fall back to non-flash forms (motion, small-area sparkles).

### 15.4 Light spill, room light and contrast

- Projection surfaces are registered in the layout as **no-go targets** for AIR/WASH aiming and as excluded footprints for floods and uplights, except for looks that intentionally light the screen.
- LED walls are light sources: their visual weight (LC 8.3.5) is included in the lighting balance and the large-area flash rule.
- Room-adaptive APL (Section 7.7): in dark looks the screen stays dim; in bright looks (blinders, full washes) it may use its full cap.

### 15.5 Color sync

- Same palette slots, gamut-mapped (Section 7.6); dominant screen hue within 15 degrees of the lighting dominant hue except in COUNTERPOINT.
- Palette slot changes on screens and lights happen on the same grid point.
- A KEY_CHANGE response, a bridge palette (P3) or a color lock override applies to both.

### 15.6 Spatial sync and RIG_ECHO

- Screens are emitters in the lighting spatial model (layout L1+): a plane wave from left to right runs over the left screen, the fixtures and the right screen in physical order; a drop shockwave starting at the DJ reaches the screens at the time given by their distance.
- WIPE_FIELD transitions use the same fields as the lighting.
- RIG_ECHO renders a virtual room whose virtual beams copy the real movers' directions, colors, intensities and strobe events (from light feedback), so the screen extends the beam show into a virtual depth.

### 15.7 Timing sync

One timeline, per-output latency compensation for every fixture class and every surface (LC 8.5, Section 6.6): a hit is visible on the beat everywhere at the same moment.

### 15.8 Atmosphere

When `atmosphere_available` (LC 24.4) is true, projection scenes made of thin bright lines on black MAY be used as "volumetric" light looks (projector rays in the fog), coordinated with the fog scheduler. Without atmosphere, they are just lines on the screen.

---

## 16. Genre profiles (visuals)

Families as LC 15.1. Multipliers apply to the visual section cards.

| Family | Preferred scene families | Camera speed | Cut rate | Post-processing | Text default | Signature |
|---|---|---|---|---|---|---|
| HOUSE | LIQUID, PARTICLES, LATTICE, RIG_ECHO | 1.0 | 0.8 | BLOOM, GRAIN | lyrics on for vocal house, SUBTLE | warm disco lattices, sparkles on hats |
| TECHNO | GEOMETRY, TUNNEL, RIG_ECHO, VOID | 0.8 | 0.5 | EDGE, FEEDBACK | lyrics off; small monospace title | monochrome, darkness as a tool, one line on black, long evolution |
| TRANCE | COSMOS, FLUID, TUNNEL (smooth), KALEIDO (soft) | 0.9 | 0.6 | BLOOM, FEEDBACK | lyrics on (vocal trance), LINE | huge breakdowns, euphoric color opening at the drop |
| EDM | PARTICLES, TUNNEL, GEOMETRY (neon), KALEIDO, GLITCH accents | 1.2 | 1.3 | CHROMA, ZOOM_BLUR, BLOOM | HOOK in choruses; title as drop sting (optional) | maximal build-drop dramaturgy |
| BASS | GLITCH, GEOMETRY (heavy), PARTICLES (bursts) | 0.7 (half-time) | 1.2 | CHROMA, PIXELATE | lyrics rarely | wobble-driven deformation, glitch slices on snares |
| DNB | TUNNEL (fast), PARTICLES (streaks), GLITCH | 1.0 at half-time feel | 1.0 | ZOOM_BLUR, CHROMA | lyrics for liquid DnB | speed lines, rolling motion |
| HARD | RIG_ECHO, GEOMETRY (aggressive), TUNNEL | 1.2 | 1.2 | EDGE, CHROMA | stencil/industrial titles; hooks for remixes with vocals | strongest kick punch, red/white worlds |
| HIPHOP | LIQUID (chrome), GLITCH, TYPO_SCENE | 0.6 | 0.8 (cuts on 2/4) | GRAIN, CHROMA | KINETIC lyrics | bold typography, slow-motion feel, hits on beat stops |
| RNB_SOUL | LIQUID, ORGANIC | 0.6 | 0.5 | BLOOM soft | LINE lyrics | warm, sensual, glowing |
| POP | LIQUID, PARTICLES, KALEIDO, TYPO_SCENE | 1.0 | 1.0 | BLOOM | lyrics on, HOOK | big colorful choruses, sing-along typography |
| ROCK | GEOMETRY (raw), FLUID (smoke), RIG_ECHO | 0.9 | 1.0 (cuts on drum hits) | GRAIN, EDGE | LINE lyrics (sing-along) | stage-light look, grain, solo focus |
| LATIN_AFRO | ORGANIC (tropical), LIQUID, PARTICLES | 1.0 | 0.8 | BLOOM | KINETIC lyrics | warm swaying motion |
| PARTY | TYPO_SCENE, PARTICLES (confetti), KALEIDO (rainbow) | 1.0 | 0.8 | BLOOM | lyrics on, HOOK karaoke-style | sing-along everywhere, bright and friendly |
| BALLAD | ORGANIC, FLUID, COSMOS (slow) | 0.3 | 0.1 (dissolves only) | DEFOCUS, BLOOM soft | LINE lyrics, elegant serif | candle-like warmth, slow light |
| AMBIENT | ORGANIC, FLUID, VOID | 0.3 | 0 (dissolves only) | DEFOCUS, FEEDBACK | none | almost still images |
| ORCHESTRAL | FLUID, COSMOS | 0.4 | 0 | BLOOM soft | none | swells follow dynamics, no beat coupling |
| UNIVERSAL | PARTICLES, TUNNEL, LIQUID, ORGANIC | 0.8 | 0.8 | BLOOM | titles on, lyrics if available | - |

---

## 17. Venue profiles (visuals)

| Parameter | HOME | EVENT | CLUB | STAGE |
|---|---|---|---|---|
| APL caps factor | 0.7 | 0.8 | 1.0 | 1.0 |
| LED wall / TV max output | 60% | 70% | 80% | 100% |
| Cut rate factor | 0.7 | 0.7 | 1.0 | 1.0 |
| Camera comfort | strict | strict | normal | normal |
| Flash cap (combined) | 3 Hz fixed | 3 Hz fixed | 3 Hz, expert up to 10 Hz | 3 Hz, expert up to 10 Hz |
| Lyrics | on | on, profanity filter on | per genre | per genre |
| Event texts and moments | basic | full (names, moments, schedules) | messages, logo | messages, logo, sponsors |
| Distribution | CLONE | CLONE or MIRROR | ROLE_SPLIT / SPAN | SPAN, MAPPED |

---

## 18. DJ mix and transitions

Lighting master, rhythm master and transition detection come from LC 17. Visual behavior:

| Transition | Visual behavior |
|---|---|
| BLEND | on SPAN canvases: SPLIT field moving with the mix progress, synchronized with the lighting split blend (outgoing world on one side, incoming on the other); on single surfaces: DISSOLVE over the transition (max two worlds rendered at once). The incoming world's camera starts in its INTRO mode |
| BASS_SWAP | switch to the incoming world on the swap downbeat (CUT or ZOOM_THROUGH) |
| CUT | hard cut on the downbeat; HIT if the incoming energy is higher |
| DROP_SWAP | the incoming track's DROP_HIT (full rules) |
| ECHO_OUT / FADE_OUT | FEEDBACK trails on the outgoing world, fade, then the incoming INTRO |
| BRAKE / SPIN_BACK | TIME_STRETCH slows the scene to a stop within the brake time, then a fast fade (never a frozen frame longer than 1 beat) |
| SLAM / DOUBLE DROP | one DROP_HIT, escalation +1 |

Title card for the incoming track only after it has become lighting master. Lyrics only for the vocal-leading deck (13.3).

**DJ FX responses** (in step with LC 17.6):

| DJ action | Visual response |
|---|---|
| High-pass filter up | THIN (large shapes fade, fine structures remain), slight desaturation, tension rises; filter open with an energy jump: HIT |
| Low-pass filter down | DEFOCUS and darkening ("underwater"), slower motion; opening: sharp again |
| Echo / delay out | FEEDBACK trails |
| Loop roll / beat repeat | STUTTER at the loop length (small-area elements if fast), release with PULSE |
| Long loop | world keeps evolving through the variation engine; plan does not advance |
| Brake | TIME_STRETCH |
| EQ low kill | bass-bound large forms freeze (deformation 0), image gets lighter in weight; low back: PULSE |
| Reverb | BLOOM softer, envelopes longer |
| Scratching | no reaction to scratch noise; optional subtle scrub of the scene time following the platter direction, never shaking |

---

## 19. Manual overrides and moments

### 19.1 Controls (in addition to LC 18.1)

| Control | Type | Effect |
|---|---|---|
| VISUAL_MASTER | continuous 0-100% | scales all screen output (APL) |
| SCREENS_BLACKOUT | momentary / latch | all audience surfaces black (Q0) |
| FOLLOW_LIGHT_BLACKOUT | toggle (default on) | lighting BLACKOUT also blacks out screens |
| SCENE_LOCK / SCENE_SELECT | latch / select | keeps or chooses a scene family; auto continues the rest |
| NEXT_VARIATION | trigger | small (tap) or big (hold) visual variation (Q2) |
| CAMERA_HOLD | latch | camera stops, image stays alive (STILLNESS) |
| FX_AMOUNT | continuous | scales post-processing intensity |
| SHOW_TITLE | trigger | title card at the next phrase start |
| LYRICS | on / off / style / offset nudge (+/- 1/8 beat steps) | |
| TEXT_SEND | text + priority + duration | message into the queue (urgent = next downbeat) |
| LOGO_STING | trigger / arm | logo on the next drop hit or now (Q2) |
| COUNTDOWN | target time or length | Section 19.3 |
| SURFACE_ENABLE | per surface | |
| VISUAL_SAFE_MODE | latch | no visual flashes at all, pattern guard strict, camera comfort strict, APL caps x0.7 |

Priority as LC 18.2; screen-only overrides sit at the same levels as their lighting counterparts. Releases return to the current automatic state with a 1-bar transition.

### 19.2 Annotations (T4)

In addition to LC 18.4: `SCENE:<family>` (fixed world for the track), `LYRICS:OFF`, `LYRICS_OFFSET:<ms>`, `HOOK:<line or bar>` (marks the hook line for HOOK text), `NOTITLE`.

### 19.3 Moments (visual part)

| Moment | Screens |
|---|---|
| SPEECH | COUNTERPOINT (the lights focus on the speaker, the screen stays calm): VOID or ORGANIC at E1 luminance, optional name/logo card; no motion bindings, no text other than the speaker's name |
| FIRST_DANCE | soft ORGANIC or PARTICLES (slow, warm GOLDEN_HOUR/MIDNIGHT_ROSE), names of the couple as an elegant card at the start (8 bars), then image only; lyrics optional (LINE, elegant) |
| ENTRANCE | build-like countdown on screen ending in a CHORUS_HIT with the names (TYPO_SCENE) |
| CAKE / SURPRISE | dim, then a big name card ("Happy Birthday <name>") with PARTICLES on the hit |
| COUNTDOWN | huge numerals (TYPO_SCENE), last 10 s: one number per second with a PULSE (not a flash); at zero: CELEBRATION (Section 22) together with the lighting hit; the operator text (e.g. "Frohes neues Jahr") follows for 16 bars |
| LAST_SONG | L3 escalation, HOOK sing-along |

---

## 20. Safety and comfort

### 20.1 Flashes

Based on the broadcast rules (ITU-R BT.1702, Ofcom) and WCAG 2.3.1, adapted to the live situation:

- **Definition**: a flash is a pair of opposing luminance changes. Broadcast guidance treats flashes as potentially harmful when the luminance difference is at least 20 cd/m2 and the darker state is below 160 cd/m2; a transition to or from a saturated red is potentially harmful regardless of luminance. Because the system does not measure cd/m2 directly, it uses a calibrated proxy: a swing of at least 10% of the surface's relative peak luminance counts as a flash luminance change.
- **Area**: a screen flash is large-area when it covers 25% or more of the surface; current television requirements check flashes and patterns with more than 20 nit differences over more than a quarter of the screen. Projections and LED walls in a dark room fill a large part of the field of view, so the 25% rule is applied per surface without exception.
- **Rate**: combined with the lights (Section 15.3), default max 3 per second. Isolated single, double or triple flashes are acceptable.
- **Duration**: flash sequences longer than 5 seconds are avoided even when they stay under the rate cap, since sequences that long can be a risk even when compliant; after 5 s of flashing, a pause of at least the same length follows.
- **Red**: saturated red flashes and saturated red alternations are capped at 3 per second in all profiles.
- Text never flashes.

### 20.2 Regular patterns (pattern guard)

Regular patterns (stripes, bars, gratings, checkerboards, concentric rings, regular spirals) can trigger seizures even without flashing. Rules, following the Ofcom limits for clearly discernible stripes:

- **Stationary** high-contrast regular patterns: at most 40% of the surface area.
- **Moving, oscillating, flashing or contrast-reversing** regular patterns: at most 25% of the surface area.
- The pattern guard applies to every scene with periodic structure (GEOMETRY grids, LATTICE, KALEIDO, TUNNEL rings, SPECTRUM bars, MIRROR post effect). When a scene exceeds the area limit, the guard first reduces contrast of the periodic structure (toward <= 50% of the original), then breaks regularity (noise, perspective falloff, varying line widths), and only then reduces the area.
- TUNNEL rings and LATTICE grids at high speed are especially critical: ring/grid passing frequency x contrast x area is limited so the result stays within the flash cap as well.

### 20.3 Luminance

- APL caps (Section 7.7), venue output limits (Section 17), room-adaptive behavior.
- No sudden full-white frame except a budgeted FLASH_CUT.
- LED walls and TVs: night/dark-room adaptation (output limit) is mandatory.

### 20.4 Motion comfort

Visual rotation around the vertical axis mainly causes motion sickness through vection (the illusion of self-motion), jitter and high-frequency accelerations of the visual field cause strong motion sickness, and wide screens are known to give many people vection. Defaults:

| Limit | Strict (HOME, EVENT) | Normal (CLUB, STAGE) |
|---|---|---|
| Sustained yaw (camera turn) | <= 20 deg/s | <= 40 deg/s |
| Roll (horizon tilt) | <= 5 deg/s, horizon returns to level within 2 bars | <= 10 deg/s, max 15 deg tilt |
| Continuous rotation in one direction | max 4 bars | max 8 bars |
| SHAKE | max 1/2 beat, amplitude <= 1% of frame height | max 1/2 beat, <= 2% |
| Forward flight acceleration | eased over >= 1 beat | eased over >= 1/2 beat |
| High-frequency jitter (camera or full-frame) | never | never |

The horizon stays level in 3D worlds by default. On SPAN canvases that fill most of the field of view, the strict limits apply in every profile.

### 20.5 Fail-safe

| Failure | Behavior |
|---|---|
| Render stall / GPU timeout | last good frame fades to black within 0.5 s, then the PUNT visual (static dark palette gradient, Section 22); never a frozen bright frame |
| Frame-time overload | quality step-down (Section 6.7), never a frame-rate drop |
| Shader/scene not ready in time | stay in the current scene and transition at the next phrase start |
| Audio or clock lost | as LC 19.7; visuals go to IDLE or free-running |
| Lyrics/metadata missing | no text; no placeholder text |
| Surface disconnected | content redistributes (SPAN shrinks), HUD warning |

---

## 21. Behavior per information tier and layout level

### 21.1 Tiers

| Capability | T0 blind live | T1 live + clock | T2 pre-analyzed | T3 deep analysis | T4 enriched |
|---|---|---|---|---|---|
| World selection | by energy band and genre guess; fresh seed | same, phrase-aligned | track world from plan (deterministic) | + classifier-based families | + annotations (SCENE:) |
| Beat-locked motion | predicted grid; free-running when confidence < 0.5 | exact | exact | exact | exact |
| Cuts | only on confirmed downbeats, never late | on downbeats/phrase starts | planned | planned | planned |
| Build visuals | phase A only (reversible: acceleration, convergence) | phase A/B | A/B/C with exact progress | + riser/roll timing | as T3 |
| BLACK_SUCK | reactive on CUT only | reactive on CUT only | scheduled | scheduled (exact gap) | as T3 |
| Drop hit | next-downbeat rule | aligned to downbeat/phrase | scheduled, scene preloaded | exact | annotated |
| Stem bindings | band approximations (confidence x 0.5) | same | same | real stems | as T3 |
| Title card | only if the source provides metadata | if metadata | yes | yes | yes, NOTITLE respected |
| Lyrics | only with synced lyrics and a valid playback position | yes, if synced lyrics exist | yes | + vocal alignment, mismatch detection | + stored offsets |
| Scene preparation | on the fly at phrase starts | same | 2 bars ahead | same | same |

### 21.2 Layout levels (screens in the room)

| Capability | L0 none | L1 2D | L2 3D | L3 calibrated |
|---|---|---|---|---|
| Distribution | CLONE / MIRROR by list order | SPAN by left-right order, spatial alternations | SPAN with real sizes and gaps, shockwave timing by distance | + exact latency and brightness, MAPPED geometry |
| Spatial sync with lights | none (same timing only) | plane waves left/right/front/back | full field sync | exact propagation |
| RIG_ECHO | generic virtual rig | left/right correct | directions match real movers | calibrated directions and colors |

### 21.3 Input profile METADATA_MIXER

| Capability | MM0 tags + mixer | MM1 + transport | MM2 + library analysis |
|---|---|---|---|
| Track world, palette | from metadata | from metadata | from metadata (+ waveform energy) |
| Motion | tempo-scaled, free-running | beat- and bar-locked | beat- and bar-locked |
| Cuts | on gestures only | on downbeats / phrase starts | planned per section |
| Sections | none (weak track arc) | none (track arc, phrase grid) | full playbook from phrases |
| Build / suck / drop | gestures only (bass return, filter release, fader cut) | same, quantized to downbeats | planned, with mixer reality check |
| Audio-reactive hits | none | synthetic beat pulse (low depth) | synthetic beat pulse (low depth) |
| Mix transitions | exact from faders and crossfader | exact | exact |
| Title card | yes | yes | yes |
| Lyrics | no | synced lyrics, conservative defaults | synced lyrics, conservative defaults |

---

## 22. Additional looks

| Look | Description |
|---|---|
| TECHNO_TUNNEL partner | RIG_ECHO tunnel: virtual beams converge exactly like the real TECHNO_TUNNEL (LC 21.1), monochrome, kick-locked |
| STROBE_STORM partner | COUNTERPOINT: screen black or a static dark image at E1 luminance while the strobes run (the strobe is the light) |
| TEASE | half-intensity ACC glow on the main subject (PULSE), no black dip, for fake drops |
| LIGHTNING partner | COUNTERPOINT: screens dark at E1; with each lightning flash of the lights one thin, branching line on the same frame (small area, counted in the combined flash ledger) |
| RETRO_DISCO partner | LATTICE as a mirror-ball and disco-floor grid in the warm palette slots, sparkles on the hats, slow camera within the comfort limits |
| HOUSE_LIGHTS | IDLE card at E0 luminance, no motion bindings: the room is lit and the screens do not compete |
| CUT_BLACK partner | screens black on the same engine frame (UNISON), back on the next downbeat with a PULSE |
| STOPPED | black, or the IDLE card (`stopped_look`) |
| PAUSED | scene time slows to a stop (TIME_STRETCH), the image dims to E1 and keeps a slow BREATH, so it never looks frozen |
| DJ moment GATHER | the moving heads gather at the DJ before a big drop: screens contract toward the DJ point (on SPAN canvases, otherwise toward the center) and darken toward E2; the drop releases them |
| DJ moment ENTRY | a new song takes over: its title card at its first downbeat as lighting master (13.2), if not shown already |
| DJ moment CROWN / BUTTON | the heads surround the DJ in the final drop, or the operator asks for it: COMPLEMENT, the drop world stays, dims by 30% and opens toward the DJ point, so the light on the DJ reads |
| CELEBRATION | 32 bars of PARTICLES confetti or KALEIDO rainbow in P2/RAINBOW_PARTY, CENTER_OUT bursts on downbeats, optional operator text |
| SINGALONG | TYPO_SCENE with the hook line large and warm, background calm; together with the lighting SINGALONG (LC 21.4) |
| VOCAL_FOCUS | soft background at E1 luminance, LINE lyrics centered |
| PUNT visual | static dark gradient from P1 to FLOOR, slow noise, no text; fail-safe and "something is wrong" look |
| IDLE card | event name/logo or a calm VOID; between tracks and before the show |

---

## 23. Default parameters (all configurable)

| Parameter | Default | Range | Ref |
|---|---|---|---|
| target_fps | output refresh (60) | 30-240 | 6.7 |
| quality_step_down_headroom | 20% frame time | 5-50% | 6.7 |
| quality_step_up_hold | 8 bars | 2-32 bars | 6.7 |
| scene_prepare_ahead | 2 bars | 1-8 bars | 6.7 |
| binding_max_count | 4 | 1-8 | 5.2 |
| low_confidence_fade | 2 beats | 1/2-8 beats | 5.2 |
| apl_caps (E0-E5) | 3/8/15/25/35/50% | 0-100% | 7.7 |
| apl_peak_caps (E0-E5) | 5/12/25/40/55/70% | 0-100% | 7.7 |
| frozen_frame_max | 1 beat | 0-2 beats | 7.8 |
| light_match_hue_tolerance | 15 deg | 0-60 deg | 7.6 |
| flash_luminance_threshold | 10% of surface peak | 5-20% | 20.1 |
| flash_area_threshold | 25% of surface | 10-50% | 20.1 |
| flash_sequence_max | 5 s | 1-5 s | 20.1 |
| pattern_area_static_max | 40% | 10-40% | 20.2 |
| pattern_area_moving_max | 25% | 10-25% | 20.2 |
| comfort_yaw_max (strict / normal) | 20 / 40 deg/s | 5-90 | 20.4 |
| comfort_roll_max (strict / normal) | 5 / 10 deg/s | 0-30 | 20.4 |
| shake_max_amplitude (strict / normal) | 1% / 2% of height | 0-5% | 20.4 |
| title_card_duration | 8 bars | 4-16 bars | 13.2 |
| title_repeat_block | 10 min | 0-60 min | 13.2 |
| lyrics_lead_in / hold | 1/2 beat / 1 beat | 0-2 beats | 13.4 |
| lyrics_mismatch_tolerance | 1/2 beat, 2 lines | 1/8-2 beats | 13.3 |
| hook_cooldown | 8 bars | 4-32 bars | 13.4 |
| min_cap_height | distance / 120, >= 4% of height, LED >= 12 px | - | 13.6 |
| text_contrast_min | 4.5:1 | 3-7 | 13.6 |
| text_safe_area (projection / LED) | 80% / 90% | 70-100% | 13.6 |
| message_display (min / max) | 4 / 16 bars | 1-64 bars | 13.5 |
| signature_cooldown | 32 bars | 8-128 bars | 14.2 |
| shake_cooldown / glitch_cut_cooldown | 4 / 8 bars | 1-32 | 14.2 |
| profanity_filter | on in EVENT | on/off | 13.4 |
| follow_light_blackout | on | on/off | 19.1 |
| input_profile | FULL | FULL / METADATA_MIXER | 5.3 |
| fallback_to_metadata_mixer | on | on/off | 5.3 |
| allow_library_analysis | on | on/off | 5.4.4 |
| strict_isolation | off | on/off | 5.4.9 |
| fader_cut_window | 1 beat (or 300 ms at MM0) | 1/4-2 beats | 5.4.6 |
| bass_kill_threshold | 0.2 (linear gain) | 0-0.5 | 5.4.6 |
| bass_kill_min | 1 bar | 1/2-8 bars | 5.4.6 |
| bass_return_window | 1/2 beat | 1/8-2 beats | 5.4.6 |
| synthetic_pulse_depth | 0.2 | 0-0.3 | 5.4.7 |
| mic_triggers_speech | suggest | off / suggest / auto | 5.4.6 |
| lyrics_duration_tolerance | 2 s | 0-10 s | 5.4.5 |
| gesture_latency_target | 50 ms | 20-150 ms | 5.4.3 |
| visuals_enabled | off | on/off | 25.3 |
| idle_without_show | IDLE card | IDLE card / black | 25.3 |
| clock_correction_ms | 100 ms | 20-500 ms | 25.3 |
| preview_fps | 15 | 5-30 | 25.3, 25.4 |
| stopped_look | black | black / IDLE card | 22 |
| lyrics_online | off | on/off | 25.8 |
| request_texts | off | on/off | 25.8 |
| request_text_max_chars | 80 | 20-200 | 25.8 |

---

## 24. Acceptance scenarios

### 24.1 General

| # | Scenario | Expected behavior |
|---|---|---|
| V1 | EDM track at T2 with two drops | screen BLACK_SUCK and lighting PREDROP_SUCK start within one output frame of each other; DROP_HIT visible on the downbeat on all surfaces and fixtures (+/- 1 frame); drop 2 uses another hit variant |
| V2 | Same track at T0 | no predictive black; no late hit; cuts only on confirmed downbeats |
| V3 | Combined flash test: strobe hits and screen FLASH_CUTs in one bar | combined ledger never exceeds the cap in any 1-second window; coinciding flashes counted once |
| V4 | GEOMETRY grid at high contrast moving fast | pattern guard keeps moving periodic structure <= 25% of the surface or reduces its contrast |
| V5 | 30 minutes mixed set | no frame drops; quality steps only at phrase boundaries |
| V6 | Render stall simulated | fade to black within 0.5 s, PUNT visual, no bright frozen frame |
| V7 | DJ blend over 32 bars | split blend on SPAN moves with the lighting split; single surfaces dissolve; no title card until the incoming track is master |
| V8 | High-pass filter sweep in a drop | THIN response, energy release on filter open = HIT on screen and lights together |
| V9 | Message sent during a build | message waits; appears in the next calm section or between tracks |
| V10 | Layout L2, drop shockwave | screens light up in order of their distance from the DJ point, consistent with the fixtures |
| V11 | METADATA_MIXER at MM0 with the simulated mixer source | no audio-derived field is read (input audit log); EQ, filter and fader moves are visible within the latency target; world and palette follow genre and key |
| V12 | METADATA_MIXER at MM1 | cuts land on downbeats from the player clock; lyrics stay in sync after a pitch-fader change; lyrics are off for a track tagged as an extended mix |
| V13 | METADATA_MIXER at MM2, DJ loops 8 bars before the planned drop | no hit fires while looping; when the loop is released and the position reaches the boundary with the low EQ open, the drop hit lands on the downbeat |
| V14 | Low EQ killed for 4 bars, then returned quickly | release hit on the next downbeat, counted in the combined flash ledger |
| V15 | Fast crossfader scratching | no large-area flashes above the cap; only split-boundary jitter and small glitches |
| V16 | Profile FULL, audio input unplugged while mixer data continues | switch to METADATA_MIXER at the next phrase start, HUD notice; back to FULL when audio returns |
| V17 | Recorded mixer session replayed twice | identical visual decisions both times (deterministic seeds) |
| V18 | Preset change in the Live Music widget; live switch off and on | visual settings change at the next phrase start; live off: audience surfaces black within 1 s, their windows stay open; live on: the show returns without a display re-open |
| V19 | Blackout from the widget's operator bar or the API | screens black on the same engine frame with FOLLOW_LIGHT_BLACKOUT on; with it off, only the lights go black |
| V20 | Strobe burst and screen hits in the same second | the shared ledger in the engine never lets the sum exceed `flashCapHz`; ledger log shows both renderers |
| V21 | A display is unplugged and plugged in again on another port | surface off with a HUD warning, then re-attached to the same display by identity even though its index changed |
| V22 | Three outputs (one 4K, two 1080p) at HIGH on the reference PC, 30-minute set | every output at its refresh rate the whole time; the widget's 33 ms engine tick and the DMX output are not delayed |
| V23 | A Video function starts fullscreen on a display used by a surface | the surface fades out and comes back when the video stops; HUD notice |
| V24 | OpenGL not supported (or offscreen test run) | visuals disabled with a message; lighting and all existing suites unaffected |

### 24.2 The five reference tracks (from the lighting test plan)

| Track | What the visuals must show |
|---|---|
| Taylor Swift - Love Story | verse/pre-chorus/chorus/bridge as clearly different looks; LINE lyrics in sync, also after a pitch-fader tempo change; HOOK text from chorus 2; the final chorus after the bridge with the key-change response (hue shift) in sync with the lights; no drop visuals, no flashes |
| Gigi D'Agostino - L'Amour Toujours (BoTEKKe Hardtekk remix) | HARD profile; camera at feel tempo (half speed), kick punch strong but flashes within the combined cap; original-song lyrics are hidden automatically if the remix timing does not match (mismatch detection, T3), otherwise HOOK only |
| Stephan Bodzin - Singularity | no lyrics; TECHNO/TRANCE world with slow evolution every 16 bars; breakdown in FLUID/COSMOS with chord swells (T3); minor palette consistent with the lights |
| FISHER - Losing It | long build: TUNNEL accelerating with build progress, convergence, color collapse, BLACK_SUCK together with the lights, shockwave on the drop; the repeated vocal phrase triggers HOOK at most once per 8 bars, never spamming |
| Queen - Bohemian Rhapsody | clock confidence drops in free-tempo parts: free-running visuals, no cuts on false beats; a cappella intro as VOCAL_FOCUS with LINE lyrics; operatic part with dense TYPO_SCENE only if lyrics are synced; hard-rock part in the ROCK profile; no false drop |

---

## 25. Integration into QLC++ (target codebase)

This section binds the specification to the codebase it is implemented in. It names the existing components to build on and the few places where the codebase needs to change. Where it states a technical rule, it takes precedence over the general wording of earlier sections; the visual design behavior of Sections 1-24 is unchanged.

### 25.1 Target and build

| Item | Value |
|---|---|
| Product | QLC++ (QLC+ 4 widget UI; `qmlui` is off). The Music Mode lighting (LC v1.1) is already implemented: engine in `engine/src/musicmode/`, Live Music widget in `ui/src/virtualconsole/vclivemusic.*`, data hub in `ui/src/musicdataserver.*`, protocol in `MUSIC-MODE-API.md`. |
| Source tree | `D:\qlcplus\.claude\worktrees\music-mode-lighting-control-0a9a8d` (the music-mode worktree). All source changes go there. |
| Build directory | `D:\qlcbuild` (CMake + Ninja, Release, generated from that worktree). Build there; never put sources there. The folder contains helper scripts (`b.sh` build named targets, `run_test.sh` / `par.sh` / `suites.sh` run test suites). |
| Toolchain | Qt 6.10.2, MinGW 64-bit, Ninja |
| Qt modules already linked to the UI | Core, Gui, Widgets, OpenGL, Multimedia, MultimediaWidgets, Network, WebSockets, Svg, Qml. No new third-party library and no new Qt module is needed for the visuals. |
| Tests | QtTest suites, run with `QT_QPA_PLATFORM=offscreen` (for example `engine/test/musicmode`, `ui/test/vclivemusic`, `ui/test/preview3d`). They MUST stay green. |
| Known build issue | An earlier full build log (`full_build.txt`) stops at `plugins/dmxusb` because the FTDI D2XX library (`libftd2xx.a`) is missing. Build the needed targets by name, or check whether this still applies before relying on a full build. |

### 25.2 Where the parts of Section 3 live

| Part (Section 3) | Existing in QLC++ | Use by the visuals |
|---|---|---|
| [A] Musical State Model | `MusicMode::StateBuilder`, `MusicalState` (`mmstate`) | read the state of the widget's engine; profile FULL never builds a second state |
| [B] Show Director | `MusicMode::ShowDirector`, `ShowPlan` (`mmdirector`) | read the plan: `look`, `lookLabel`, `palette`, `rainbowStep`, `energyBand`, `escalation`, `variant`, `accents` (with `startBeat` / `startMs`), `blackout`, `fullBlackout`, `houseLights`, `punt`, `safeMode`, `tension`, `underwater`, `stutter` / `stutterBeats`, `brake`, `radialIn`, `heightRise`, `reverse`, `moment`, `djMoment`, `style`, `pixelShow`, `hook`, `flashCapHz`, `beatCoupled` |
| [C-L] Lighting renderer | `MusicMode::Renderer` (`mmrender`) | light feedback (5.2): `outputs()` (intensity, color, white bar, pan/tilt per fixture), `beamDirection()` for virtual beams in RIG_ECHO, `headLight()` |
| Rig and room | `Rig`, `LayoutInput`, `RoomInput` (`mmrig`), Stage Geometry, 3D preview | one coordinate system with the fixtures; screens are added as surfaces (25.5) |
| Palettes | `Palette`, `paletteLibrary()`, `Palette::slot()` (`mmprofiles`) | always `plan.palette`; never a separate copy (except `strict_isolation`, 5.4.9) |
| LED pictures | `PixelShow`, `PixelCard`, `PixelMusic` (`mmpixels`) | RIG_ECHO and ACCENT surfaces echo `plan.pixelShow` with the same card and seed instead of a second pixel effect library |
| Data hub | `MusicDataServer` (singleton: source registry, consumers, local audio input, show state publishing) | profile FULL: no consumer of its own (the widget consumes events and controls); METADATA_MIXER: a consumer of its own (25.7) |
| Facade | `MusicMode::MusicModeEngine`, one per Live Music widget | the visuals bind to the engine of `VCLiveMusic::showWidget()` |

New parts (names are suggestions):

- **Engine side, GPU-free** (next to `engine/src/musicmode/`): the Visual Director. Input: one snapshot per engine frame. Output: a visual plan (scene family and parameters, coupling mode, camera mode, text schedule, flash reservations, APL caps, transitions). It MUST be deterministic for a given input stream and seed and testable without a GPU.
- **UI side** (for example `ui/src/visuals/`): output manager (windows per display), render thread, scene engine, compositor, text renderer, DJ monitor HUD, settings pages.

### 25.3 Synchronization with the Live Music widget

1. **Owner.** The visuals follow the widget returned by `VCLiveMusic::showWidget()` (the widget that runs the planned show). There is one visual system per workspace. If there is no such widget, or its preset runs the Classic engine (`ShowIssue` = `ClassicEngine`), audience surfaces show the IDLE card or stay black (`idle_without_show`), and the DJ monitor shows the reason.
2. **Data rate.** The widget renders the engine about 30 times per second (`m_renderTimer`, 33 ms) in `renderConcept()`. After each engine frame the visuals take a snapshot (MusicalState, ShowPlan, Renderer outputs, flash ledger state), for example through a signal emitted at the end of `renderConcept()`. The Visual Director runs once per snapshot; the scene engine renders at the output refresh rate.
3. **Clock between snapshots.** The scene engine extrapolates the beat: `beat = state.beat + elapsed_s x state.bpm / 60` while playing. A correction from the next snapshot is spread over `clock_correction_ms` and never moves the beat backwards; a real jump (seek, hot cue, track change) is treated as a cut. Accents are placed by their `startBeat` / `startMs`, never by the arrival time of the snapshot.
4. **Live switch and QLC+ mode.** Audience surfaces show the show only in Operate mode with the widget's live switch on (`liveEnabled()`). Live switch off, Design mode, or the head focus test running: audience surfaces fade to black within 1 s. Their windows stay open as long as the workspace is in Operate mode, so projectors and TVs do not switch input or flash on reopen. The DJ monitor and the previews keep working.
5. **Operator controls.** The operator bar of the widget and the `control` messages of the Music Data API act on lights and screens together, with the same priority (LC 18.2):

| Existing control | Screens |
|---|---|
| `blackout` | screens black on the same engine frame if FOLLOW_LIGHT_BLACKOUT is on (19.1) |
| `house_lights` | HOUSE_LIGHTS look (Section 22) |
| `hold_look` | SCENE_LOCK + CAMERA_HOLD; the image stays alive |
| `movement_freeze` | CAMERA_HOLD; scene time slowed to 25% |
| `safe_mode` | VISUAL_SAFE_MODE |
| `color_lock`, `palette_lock` | screens keep the locked palette as well |
| `dj_spot` | COUNTERPOINT: screen calm at E1 so the light on the DJ reads |
| `strobe` (held) | STROBE_STORM partner (Section 22) |
| `blinder` (held) | screens dim to E1 for the duration; the blinder is the light |
| `fog` | no change |
| `moment` | Section 19.3 |
| `genre_override`, `venue_profile`, `energy_bias`, `excitement`, `grand_master` | used as by the lighting; `grand_master` also scales VISUAL_MASTER |
| `force_build`, `arm_drop`, `next_variation` | visual part of the same action (10.5, 10.6, 12.2) |
| `auto` | releases the visual overrides too |

6. **Live sliders.** The eight live controls (`MusicMode::LiveControl`) steer the screens as well. A manual value stays until the slider goes back to automatic, as for the lights.

| Slider | Effect on the screens |
|---|---|
| `pattern_variance` | rate and size of visual variations (12.2) and how often the scene family may change |
| `colour_variance` | hue spread inside the palette on the screens, and palette motion over time |
| `energy` | the same effective energy band as the lights; screens never run a band of their own |
| `flash_limit` | applies to the combined flash ledger (25.6): lights and screens together |
| `pulse` | depth of beat bindings (`beat_pulse`, `hits_*`) |
| `darkness` | negative space (7.8): fewer layers, lower APL, more black between elements |
| `speed` | camera and motion step with the same half / normal / double time as `speedStep()` |
| `led_bars` | wildness of the echoed pixel pictures on ACCENT surfaces and in RIG_ECHO |

7. **Presets and settings.** Visual settings belong to the preset, next to the lighting settings in `LiveMusicConceptSettings`: input profile, allowed scene families, text and lyrics options, coupling bias, visual master, visual safe mode. Venue, genre override, palette lock, variety, expert flash and atmosphere are shared with the lighting and are not duplicated. Surfaces are room setup and are stored once per workspace (25.5), not per preset. A preset change takes effect for the screens at the next phrase start, like for the lights.
8. **Widget UI.** The widget gets: a "Visuals" switch in the operator bar (audience surfaces on/off), a status line (surfaces online, frame rate, quality level, input profile and level), quick buttons SCREENS_BLACKOUT, SHOW_TITLE, LYRICS and TEXT (opens a text entry for the event text queue), the current scene family next to the look label, and an optional small program preview (`preview_fps`). The properties dialog `VCLiveMusicProperties` gets a "Visuals" page (per preset) and a "Screens" page (surfaces of the workspace).
9. **API.** `show.state` and `GET /api/music/v1/state` get an optional `visuals` object (scene family, coupling mode, camera mode, text on screen, input profile and level, surfaces online, frame rate, quality level). New `control` actions: `visuals` (true/false), `screens_blackout`, `follow_light_blackout`, `visual_master` (0..1), `scene_lock` (family or `NONE`), `camera_hold`, `fx_amount`, `show_title`, `lyrics` (`on` / `off` / `auto` / style), `lyrics_offset_ms`, `text` (`{ "text", "priority", "bars" }`), `logo_sting`, `countdown` (`{ "seconds" }` or `{ "target" }`), `surface` (`{ "id", "enabled" }`), `visual_safe_mode`, `input_profile` (`FULL` / `METADATA_MIXER`). `MUSIC-MODE-API.md` MUST be updated with these optional additions; the protocol version stays 1 and existing clients keep working.

### 25.4 Rendering: reuse of existing frameworks

- **GPU stack.** The 3D preview already contains an OpenGL 3.3 core renderer (`Preview3DOpenGLRenderer`: `isSupported()`, core-profile surface format, shader programs, VAO/VBO, FBO; quality presets `Preview3DQuality` Low / Medium / High / Ultra; software fallback for the preview). The visuals MUST use the same stack (Qt OpenGL module, GLSL 330 core) and reuse its capability check, format setup and quality presets: LOW / MEDIUM / HIGH of 6.7 are `Preview3DQuality` Low / Medium / High; Ultra = High with supersampling, only with enough headroom. No other graphics library, no Vulkan or Direct3D wrapper, no Qt Quick scene graph. The code comment of the preview names QRhi as a possible future backend; that stays out of scope here.
- **Audience outputs.** The preview renders offscreen and reads every frame back into a QImage (`toImage()`). That is fine for small previews but MUST NOT be used for audience outputs (reading back 4K at 60 fps costs far too much). Audience outputs render directly into one native window per physical display (`QOpenGLWindow` from the Qt OpenGL module, already linked; frameless, fullscreen on the target display). Contexts share one share group, so a canvas rendered once feeds several windows (CLONE, SPAN). QLC++ does not set `Qt::AA_ShareOpenGLContexts` today; if it is needed, it must be set before the QApplication is created, and the 3D preview must be tested again afterwards.
- **Threading.** Rendering MUST NOT run on the UI thread: the widget, its DMX output and the rest of the UI share it. A render thread owns the GL contexts; the UI thread hands snapshots over by value or through an atomic swap and never waits on a lock held by the render thread.
- **Frame pacing.** Pace to the vsync of the main output. Swapping several windows with vsync from one thread can divide the frame rate; the implementation MUST keep every output at its refresh rate (for example vsync only on the pacing window) and prove it with three outputs (acceptance V22).
- **Text.** Rendered with QPainter into textures (Qt font engine: Unicode, umlauts, accents), redrawn only when the text or its size changes.
- **Video framework.** The Video function with `VideoProvider` / `VideoWidget` (Qt Multimedia) plays media files and is not used for content: the visuals are generative only (0.1). Reused from it: how an output chooses its display and goes fullscreen (`screen`, `fullscreen`, `customGeometry`, `rotation`), the screen selection UI of the video editor, and the start and stop in Operate mode. Improvement over the Video function: identify a display by name, manufacturer, model and serial number of the `QScreen`, with the index only as fallback (indexes change when displays are plugged in again); react to displays being added and removed (surface off, HUD warning, automatic re-attach).
- **Coexistence with Video functions.** A Video function that plays fullscreen on a display used by a surface takes that display: the surface fades out and comes back when the video stops; the HUD shows it. Video function content is the operator's responsibility and is not counted in the combined flash ledger.
- **No OpenGL.** If `isSupported()` fails, the visuals are disabled with a clear message. The lighting is not affected. There is no software renderer for audience outputs; only the DJ monitor HUD (QPainter) works.
- **3D preview (SHOULD).** Screens placed in the 3D preview show the live visual as a texture (low resolution, at most `preview_fps`), so SPAN, MIRROR and SPATIAL can be checked without hardware.

### 25.5 Surfaces in the room

- Surfaces are placed in the 3D preview and Stage Geometry like the DJ booth and props: a new object type "screen" with center, width, height and facing direction (yaw, pitch) in world meters. They are converted to the concept coordinates (LC 8.3.1) in the same way as fixtures (DJ point `djX` / `djY`, `audienceSign` of `RoomInput`). A surface without a position is layout level L0.
- Each surface record (6.2) also stores the display identity (25.4), the output region inside that display (several surfaces on one projector, for example for mapping), mask and warp, measured latency and `max_output`.
- Storage: in the workspace file (`.qxw`) in an element of its own, independent of presets.
- Projection surfaces are registered in the rig as no-go targets of the movers (6.4) inside the existing beam safety of the Renderer, not as a separate check.

### 25.6 Combined flash ledger

- Today the lighting Renderer keeps its own flash history (`m_globalFlashes`, `flashesLastSecond()`). It MUST become one ledger owned by `MusicModeEngine` that both renderers write to and query. `plan.flashCapHz` and the `flash_limit` control apply to the sum of lights and screens (Section 15.3).
- The visuals reserve a flash in the ledger when they schedule it, including the surface latency, not when it appears. A refused reservation turns the accent into a non-flash form (20.1).
- Safe mode, expert flash rate and venue come from the same preset settings as for the lighting (`expertFlash`, `expertFlashHz`, `venue`).

### 25.7 Inputs in the codebase

**Profile FULL.** All inputs come through the widget's engine: clock and structure from `MusicalState`, band levels and hits from `LiveFeatures` (sub, low, mid, high, kick, snare, hat, flux, brightness; from sources or from the QLC+ audio input that `MusicDataServer` already runs), stems and onsets from the track analysis (T3). The visuals MUST NOT open a second audio capture.

**Profile METADATA_MIXER.** A second `StateBuilder` instance is fed with a filtered view of the source registry:

- allowed: `deck.state`, `mixer.state`, `track.loaded`, `track.annotations`, `control`, and `track.analysis` up to tier 2 (beat grid, phrases, cues, key, energy preview, `beatEnergy`);
- allowed events: `BEAT`, `DOWNBEAT`, `DJ_FX`, `TRACK_START`, `TRACK_END`;
- not allowed: `live.features`, the local audio input, sources of kind `audio`, tier 3 analysis (stems, onsets, detected events), and all other event types.

It registers a `MusicDataServer` consumer of its own for events. The lighting keeps using the widget's engine. Every input that is read is logged, so acceptance test V11 can check that nothing audio-derived was used.

**Mixer data: what exists and what comes later.** The data contract of 5.4 is carried by the existing Music Data API v1. The implementation MUST read it from there and MUST NOT define a second mixer interface.

| Contract field (5.4) | Music Data API v1 |
|---|---|
| `track_id`, `title`, `artist`, `genre`, `tags`, `bpm`, `key`, `duration`, `year`, `rating`, `comment` | `track.loaded`: `id`, `title`, `artist`, `genre`, `tags`, `bpm`, `key`, `durationSec`, `year`, `rating`, `comment` |
| `fader`, `trim` | `deck.state.channelFader`, `deck.state.trim` |
| `eq_low`, `eq_mid`, `eq_high` | `deck.state.eq.low/mid/high` (linear gain, 1 = unity, 0 = kill) |
| `filter` | `deck.state.filter` (-1..+1) |
| `cue` | `deck.state.cueing` |
| `xfader_assign` | `mixer.state.decksOnLeft` / `decksOnRight` |
| `crossfader`, `master_level` | `mixer.state.crossfader`, `mixer.state.masterLevel` |
| `beat_fx`, `color_fx` (type, on, depth, division) | `deck.state.fx[]` (`type`, `active`, `amount`, `beats`) and `event` `DJ_FX` |
| `play_state`, `position` | `deck.state.playing`, `positionSec`, `cueing` |
| `position_ratio` | derived: `positionSec / durationSec` |
| `tempo_percent`, `effective_bpm` | `deck.state.rate`, `bpm` |
| `master` | `deck.state.isMaster` |
| `beat_number`, `beat_in_bar`, `bar_number` | `deck.state.beat.index`, `inBar`, `barIndex` |
| `loop_active`, `loop_length` | `deck.state.loop.active`, `lengthBeats` |
| `jog_activity` | `deck.state.scratching` (on/off only) |
| `brake` | `fx` type `brake` / `DJ_FX` `brake`, `spinback` |
| library analysis (MM2) | `track.analysis` tier 2 |

Not in API v1: `version`, `color_tag`, `artwork_colors`, `synced_lyrics`, `level_meter`, `crossfader_curve`, `mic_on` / `mic_level`, the target channel of an effect, `sync`, `hot_cue_event` (with cue id, name, color), `reverse`, `slip`. These come later, together with the bridge that delivers the mixer data of the Pioneer XDJ-RX3 (for example through rekordbox-rs, see `docs/music-mode/agent-prompt-rekordbox-rs.md`). That bridge and the API extension are specified in a separate document. Until then:

- do not implement any device protocol and do not extend the API for these fields;
- derive what can be derived: `version` from bracketed title words (Remix, Edit, Extended, VIP, Dub, Mix); `artwork_colors` from the thumbnails QLC++ already loads (25.8); `synced_lyrics` from 25.8;
- every gesture of 5.4.6 that needs a missing field stays inactive and is shown as unavailable in the HUD;
- the simulated mixer source of 5.4 is a Music Data API client (a test tool) that sends `deck.state`, `mixer.state` and `track.loaded` over the existing WebSocket. Mixer sessions are recorded and replayed as message streams (one JSON message per line, with `atMs`) through the same server.

### 25.8 Text sources in the codebase

**Titles**: `MusicalState.track` (title, artist), filled from `track.loaded`, the internal playlist or SongRequest.

**Lyrics**, in this order:

1. `lyrics.json` of a Stem Mixer package, when the internal playlist plays a `.smpkg` (listed in `LIGHTSHOW-PACKAGE.md` Section 1; its format is that of the Stem Mixer package);
2. SongRequest: the `lyricsUpdate` event (the `SongRequestClient` already subscribes to it but does not use it yet) or `GET /api/v1/lyrics`; SongRequest also names the provider (Embedded, LRC file, LRCLIB, YouTube captions). Lyrics from YouTube captions are low confidence: SUBTLE style only, hidden on the first mismatch;
3. an `.lrc` file with the same name next to the audio file (`track.path`);
4. an LRCLIB lookup by title, artist and duration: opt-in (`lyrics_online`, default off), fetched when the track is loaded, cached per track id, never blocking the UI or the render thread.

The mismatch rules of 13.3 apply to every source. The HUD shows the provider.

**Event texts**: the operator queue (TEXT button of the widget, `control` action `text`). Optional (`request_texts`, default off): when a song requested in SongRequest starts, a short card with the request message. Only approved requests, profanity filter always on, at most `request_text_max_chars`, shown under the rules of 13.5 for messages.

**Moments from SongRequest**: per `MUSIC-MODE-API.md`, SongRequest sends `moment SPEECH` while an announcement runs; the screens follow 19.3 without extra work.

**Artwork colors** (data only, never displayed): from the thumbnails the widget already loads (`SongRequestClient::thumbnail()`, `thumbnailReady`) or the artwork of a package.

### 25.9 Engine concepts that LC v1.1 does not name

The engine has a few concepts that go beyond LC v1.1. The screens follow them as well:

| Concept in the engine | Screens |
|---|---|
| Looks `LIGHTNING`, `RETRO_DISCO`, `HOUSE_LIGHTS`, `CUT_BLACK`, `STOPPED`, `PAUSED` | Section 22 |
| DJ moments `GATHER`, `ENTRY`, `CROWN`, `BUTTON` (`plan.djMoment`) | Section 22 |
| Light style (`plan.style`: CLUB, DARK, MELODIC, FESTIVAL, POP, CONCERT, URBAN, CALM) | Section 16 uses the genre family. Only when the family is UNIVERSAL or unknown, the style picks the profile: CLUB = HOUSE, DARK = TECHNO, MELODIC = TRANCE, FESTIVAL = EDM, POP = POP, CONCERT = ROCK, URBAN = HIPHOP, CALM = BALLAD |
| Repeated parts (`MusicalState.patterns`, package `patterns`) | a span with a pattern id seen before gets the same scene family, camera path and seed as its first occurrence, so the audience recognizes it; `variant` only changes colors and small variations; escalation (14.1) still applies |
| Section roles `FAKE`, `FIRST`, `MAIN`, `FINAL` | FAKE: TEASE (Section 22), no DROP_HIT on screens; FIRST, MAIN, FINAL: escalation levels L1, L2, L3 |
| Hooks (`plan.hook`, analysis `hooks`) | while `plan.hook.depth` > 0 and the band is E2-E4: each hook note gives a small accent in the hook's color slot, its height on the canvas following the pitch; a vocal hook prefers the HOOK lyrics style if lyrics exist |
| Bulbs (`plan.bulbs`) | while bulbs glow, the screen grading leans warmer |
| Variety setting (`variety`) | off: seeds per track id (the same track looks the same, 12.3); on: a new seed per play |
| Classic engine | no visuals (25.3) |

### 25.10 Tests in the codebase

- A new QtTest suite for the Visual Director next to `engine/test/musicmode`, GPU-free, using recorded Music Data API streams of the five reference tracks. It covers the decisions of V1-V17 (scene, cuts, text schedule, flash reservations, APL caps as numbers).
- Render tests are optional and are skipped when OpenGL is not supported (offscreen test runs): scenes rendered at low resolution, measured for APL, flash area and pattern guard values.
- `ui/test/vclivemusic` is extended for the widget synchronization (V18-V21).
- The existing suites stay green.

---

## 26. Appendices

### Appendix A - Glossary

| Term | Meaning |
|---|---|
| APL | average picture level: mean relative luminance of a frame |
| Scene / world | a generative visual environment (scene family + variant + parameters) |
| Accent hook | a scene's named response to accents (PULSE, HIT, SHOCKWAVE, SPARKLE, FREEZE) |
| Binding | connection from a modulator to a visual parameter (depth, smoothing, dead zone) |
| Modulator | normalized control signal on the bus (audio, clock, structure, stems, light feedback) |
| SPAN | one virtual canvas over several physical surfaces |
| Scrim | soft darkening behind text for legibility |
| Coupling mode | how screen and lights relate in a section (UNISON, COMPLEMENT, COUNTERPOINT, SPOTLIGHT) |
| Vection | illusion of self-motion caused by moving images |
| Pattern guard | safety stage limiting area and contrast of regular patterns |

### Appendix B - Sources consulted (informative)

- Synesthesia scene variables (level, hits, presence, time per band; beat variables), via a published variable list: https://gist.github.com/22f2d21821f2175eda1eac4432e27c61
- ITU-R BT.1702 (guidance for the reduction of photosensitive epileptic seizures): https://www.itu.int/dms_pubrec/itu-r/rec/bt/R-REC-BT.1702-0-200502-I!!PDF-E.pdf and current revision https://www.itu.int/dms_pubrec/itu-r/rec/bt/R-REC-BT.1702-3-202311-I!!PDF-E.pdf
- ITC/Ofcom guidance note on flashing images and regular patterns: https://www.ofcom.org.uk/__data/assets/pdf_file/0021/16248/gn_flash.pdf
- Summary of PSE screening practice (20 nit, quarter of the screen): https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/10911797
- Epilepsy Society on Ofcom flash rules: https://www.epilepsysociety.org.uk/sites/default/files/2020-08/PhotosensitiveepilepsyNovember2016.pdf
- Crossmodal correspondences (pitch-elevation, pitch-size, brightness-loudness): https://link.springer.com/article/10.3758/s13414-024-02975-7 and Spence (2011) tutorial review: https://www.doi.org/10.3758/S13414-010-0073-7
- Palmer et al. 2013 (music-color associations mediated by emotion): https://pmc.ncbi.nlm.nih.gov/articles/PMC3670360
- Vection and motion sickness from visual yaw rotation: https://doi.org/10.1371/journal.pone.0175305.g001 ; jitter and optic flow: https://ntrs.nasa.gov/api/citations/20200000787/downloads/20200000787.pdf ; widescreen cinema and vection: https://www.ieda.ust.hk/dfaculty/so/pdf/Pages77-88-VIMS2007.pdf
- LRC format and LRCLIB (synced and plain lyrics): https://dev.to/team-spotube/synced-lyrics-and-the-lrc-format-3fko , https://deepwiki.com/trungvose/angular-spotify/5.3-lyrics-synchronization , https://docsearch.algolia.com/mcp/docs/repo/moehmeni/syncedlyrics
- LED content design (pixel pitch, detail, text contrast): https://roevisual.com/en/knowledge-and-support/content-design-in-relation-to-led-screens
- Projection contrast and ambient light: https://twitchcon.ticketfairy.com/blog/projection-led-for-festivals-content-pipelines-that-dont-break , https://tseentertainment.com/?p=42915
- Lighting and video coordination (projection wash-out vs. LED walls): https://www.chauvetprofessional.com/?p=42131
- VJ practice (audio-reactive elements sparingly, less is more): https://dj.studio/blog/create-vj-mixes , https://dj.studio/blog/make-dj-video
