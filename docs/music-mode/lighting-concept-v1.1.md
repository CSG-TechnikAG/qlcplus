# Music Mode - Lighting Concept Specification

Version 1.1 - 2026-12-21
Audience: coding agent implementing the "Music Mode" of a lighting controller that is fed by a DJ/playback application.
Scope: lighting design behavior only (what the light does, when, and why). Technical implementation (protocols, DMX output, threading, file formats, UI) is intentionally out of scope and left to the implementer, except where a timing or data requirement is needed to make the design work.

Changes in 1.1:
- Fixture positions added as a second information source (layout levels L0-L3, coordinate system, room model, derived spatial attributes, automatic role suggestion, calibration): Sections 5.5, 8.3, 8.4.
- Position-based effects: spatial fields, mover formations in world space, musical mapping onto space (frequency to height, energy to extent, build contraction, drop shockwave): Sections 9.10, 11.14, 12.5, 20.3.
- New role FX and class EFFECT (derby-type effect lights); haze emulation with a fog machine (Section 9.8).
- New Section 24: the product owner's current inventory (11 fixture types) with roles, DMX modes, channel policy, color rendering, gaps and compensation, placement, playbook matrix and setup data.
- Safety, DJ split blend, parameters and acceptance tests extended accordingly; appendices moved to Section 25.

---

## Table of contents

0. How to read this document
1. Goal
2. Core design principles
3. System concept (conceptual pipeline)
4. Units and conventions
5. Information tiers
6. Musical State Model (input contract)
7. Confidence and decision policy
8. Rig model and spatial model (positions)
9. Visual vocabulary
10. Energy model and tool unlocks
11. Section playbook
12. Events and rhythm coupling
13. Phrasing and variation engine
14. Dramaturgy: track arc, set arc, budgets
15. Genre profiles
16. Venue profiles
17. DJ mix and transitions
18. Manual overrides and moments
19. Safety and comfort
20. Behavior per information tier (summary)
21. Additional looks
22. Default parameters
23. Acceptance scenarios
24. Current inventory (focus rig)
25. Appendices (rekordbox mapping, other analyzers, glossary, sources)

---

## 0. How to read this document

- Normative keywords: **MUST** = required for a correct implementation, **SHOULD** = strong default, may deviate with reason, **MAY** = optional feature.
- All numeric values are **defaults**. Every value marked as a parameter in Section 22 MUST be configurable without code changes.
- Time is expressed in **musical units** (beats, bars, phrases) wherever possible, so the show automatically scales with tempo. Millisecond values are clamps (minimum/maximum) that protect against extreme tempos.
- The document is ordered from abstract to concrete:
  1. Principles and system concept (Sections 1-4)
  2. Inputs: information tiers, the Musical State Model, confidence policy (Sections 5-7)
  3. Outputs: rig model, fixture positions and visual vocabulary incl. spatial effects (Sections 8-9)
  4. The show logic: energy model, section playbook, rhythm coupling, variation, dramaturgy (Sections 10-14)
  5. Modifiers: genre, venue, DJ mix, manual overrides, safety (Sections 15-19)
  6. Summaries, extra looks, parameters, acceptance tests (Sections 20-23)
  7. The current fixture inventory (Section 24) and appendices (Section 25)
- Arrows are written as `->`. Percentages for intensity are perceptual (0% = off, 100% = full); the renderer applies fixture-specific dimmer curves.

### 0.1 Design decisions fixed by the product owner

| Topic | Decision |
|---|---|
| Venue scale | Must work from private party room to mobile events, clubs and stages/festivals (selectable Venue Profile, Section 16). |
| Rig | Rig-agnostic. Fixtures are described by capabilities and roles; example rigs only illustrate. The product owner's current inventory gets its own section (Section 24) and is the primary target. |
| Fixture positions | Positions, mounting and aim of every fixture are an additional information source; effects use them (Sections 8.3, 9.10). Every layout level from "no positions" to "calibrated 3D" must work. |
| Fixture types in scope | Moving heads (spot, beam, wash, hybrid), LED bars (single-zone and pixel-capable), LED PARs/lamps, LED floods, incandescent/halogen lamps (via dimmers), strobes, blinders, effect lights (derby), hazer, fog machine. Lasers are out of scope. |
| Playback context | Both DJ mixes (overlapping tracks, transitions, master-deck changes) and plain sequential playback (playlist). |
| Operator | Fully automatic show with live manual overrides (Section 18). |
| Information depth | Must work at every level: from live playback without any prior analysis up to fully pre-analyzed tracks with stems and external metadata (Section 5). |
| Genres | Genre-agnostic core with genre profiles as modifiers (Section 15). |

---

## 1. Goal

The Music Mode turns musical information into a lighting show that a professional lighting designer (LD) would be proud of: it reads song structure, builds tension, lands drops, breathes in breakdowns, follows mood and tempo, and never looks random or repetitive. The target quality is that of a skilled operator "busking" (improvising) a show on a console with a well-prepared file, combined with the precision of a timecoded show whenever the track has been analyzed in advance.

Success criteria (summarized; full list in Section 23):

1. A listener can tell the song section (intro, verse, chorus/drop, breakdown, outro) from the light alone.
2. Peaks feel like peaks because the light kept something in reserve before them.
3. Changes happen on musically meaningful boundaries (beat, bar, phrase), never in between unless the music itself does.
4. The show stays coherent through DJ transitions.
5. With less information, the show becomes simpler but never wrong-looking.
6. It is safe: flash limits, no dazzling beams at eye level in small rooms, never stuck in a strobe or total darkness.

---

## 2. Core design principles

These principles are the "taste" of the system. When a concrete rule in later sections does not cover a situation, the implementation SHOULD decide according to these principles, in this priority order.

**P1 - Safety first.** No effect may violate the safety limits of Section 19, regardless of music, genre profile or operator input (except the explicit, deliberate expert unlocks defined there).

**P2 - Structure before rhythm ("macro on structure, micro on rhythm").** Large changes (palette, movement family, look) follow song structure. Beat-level effects only modulate the current look. Flashing every light on every drum hit is the classic amateur mistake; professional concert designers explicitly warn against shows where every song looks the same because lights flash to every drum beat and guitar riff.

**P3 - Contrast creates impact.** Impact is relative. Peak tools (strobe, blinders, full white, fast movement, fog) are only effective if they were not used just before. The system manages an explicit budget and cooldowns for them (Section 14). Calm "breather" looks after heavy sequences are mandatory, not optional.

**P4 - Anticipation and release.** Tension must be visible while it builds (rising, gathering, accelerating, narrowing) and released precisely on the downbeat of the peak. A slightly darker or emptier moment right before a peak ("the suck") multiplies the peak.

**P5 - Hierarchy of time scales.** Each time scale owns specific parameters:

| Time scale | Typical length | Owns |
|---|---|---|
| Set / night | hours | overall intensity ceiling, palette variety across tracks |
| Track | 3-8 min | track palette, track identity, escalation across repeated sections |
| Section | 8-64 bars | look (fixture usage, movement family, color slot) |
| Phrase | 4-16 bars | variation inside a look (direction, pattern, accent color) |
| Bar | 4 beats | position steps, alternations, chase restarts |
| Beat / sub-beat | < 1 s | pulses, hits, flashes, sparkles |

**P6 - Consistency inside, variation across.** A section type keeps a recognizable look within the same track (chorus 2 is clearly "the chorus look"), but repeated sections escalate (chorus 2 > chorus 1 > final chorus). Across tracks, looks and palettes rotate so consecutive tracks do not look identical.

**P7 - Never dead, never stuck.** Outside deliberate, short dramatic moments the room is never in total darkness (an ambient floor keeps orientation). The system never freezes in an aggressive state; on signal loss it falls back to a neutral look.

**P8 - Graceful degradation and asymmetric risk.** Every inference carries a confidence value. High-impact actions require high confidence. A missed drop is a small loss; a false drop (blinding flash in a quiet moment) is a big one. With low information, prefer reversible, smooth actions.

**P9 - Restraint and coherence.** Limited palettes (normally max 2 hues plus white per look), symmetrical layouts, coherent movement (fixtures of a group move as one idea: unison, mirror or wave), and one rhythmic "lead" group at a time.

**P10 - Live reality wins.** Pre-analysis predicts; live audio confirms. If the DJ filters, loops, echoes out or kills the bass, the light follows what is actually audible, not what the analysis expected.

---

## 3. System concept (conceptual pipeline)

The following stages are conceptual responsibilities, not a prescribed code architecture.

```
[Inputs]  live audio | player clock & beat grid | pre-analysis (phrases, cues, waveform)
          | stems & classifiers | external metadata | user annotations | mixer state
                |
                v
[A] Musical State Model     normalized, tier-independent description of "what the music is doing now"
                |            (clock, section, energy, events, character, mix state, each with confidence)
                v
[B] Show Director           decides WHAT to show: look per section, palette, escalation level,
                |            budgets, cooldowns, variation, transitions; plans ahead when lookahead exists
                v
[C] Look and Layer Engine   builds the layered look: ambient floor, base look, rhythm layer, accent layer
                |
                v
[D] Fixture Renderer        maps abstract looks onto real fixtures by capability, role and position;
                |            compensates fixture latency; respects fixture constraints
                v
[E] Override and Safety     applies operator overrides and the safety limiter (last word)
                |
                v
[Output]
```

### 3.1 Layer model (per fixture and attribute)

Every rendered value is the result of stacked layers. From bottom to top:

| Layer | Name | Content | Merge rule |
|---|---|---|---|
| L5 | Ambient floor | minimum intensity per role (orientation, safety) | intensity = max(floor, result of layers above) |
| L4 | Base look | section look: color, base intensity, position, movement, beam settings | defines the state |
| L3 | Rhythm layer | beat-coupled modulation (pulses, chases, alternations, rhythmic strobe) | multiplies or offsets base intensity; may add position offsets |
| L2 | Accent layer | one-shot events (hits, impacts, bursts, flashes) | intensity: highest-takes-precedence (HTP); color: overrides base for the accent duration; position: may override briefly |
| L1 | Manual overrides | blackout, momentary FX, locks, moments | per override definition (Section 18) |
| L0 | Safety limiter | flash rate caps, duration caps, tilt no-go zones, max intensity | final clamp, cannot be bypassed |

Rhythm-layer intensity modulation is defined as:

`I_out = I_base x (1 - depth + depth x env(t))`

where `env(t)` is the envelope of the most recent trigger (1 at the trigger, decaying to 0) and `depth` is 0..1. Depth 0 = no modulation, depth 1 = full off-to-base pulsing.

---

## 4. Units and conventions

### 4.1 Musical time

| Unit | Definition |
|---|---|
| beat (b) | one beat of the current tempo (60/BPM seconds) |
| bar | `beats_per_bar` beats (default 4; 3 for waltz-time material) |
| phrase | default 8 bars; 16-bar and 4-bar phrases are recognized (Section 13) |
| section | a structural part of the track (intro, verse, chorus...), usually 1-8 phrases |
| downbeat | beat 1 of a bar |
| phrase start | downbeat of the first bar of a phrase |

### 4.2 Feel tempo (tempo folding)

Movement speeds and slow modulations use the **feel tempo**, not the raw BPM, to avoid frantic motion at high tempos and sluggish motion at low tempos:

- If BPM > 150: feel tempo = BPM / 2 (drum and bass at 174 moves like 87 half-time).
- If BPM < 80 and the rhythm is dense (strong subdivisions, e.g. trap hi-hats): the rhythm layer MAY add pulses on eighth notes (double-time feel); movement keeps the raw tempo.
- Otherwise feel tempo = BPM.
- Genre profiles MAY override (e.g. dubstep at 140 is half-time: feel tempo 70 for movement).

Beat-locked events (pulses, hits) always use the real beat grid; only cycle lengths of movement, breathing and chases use the feel tempo.

### 4.3 Intensity, color and position

- **Intensity**: 0-100% perceptual.
- **Color**: hue (0-360 degrees), saturation (0-100%), plus optional white channels expressed as correlated color temperature (CCT, Kelvin) and special channels (UV, amber). Brightness comes from intensity, not from the color value.
- **Position**: movers are aimed via named **position presets** that are calibrated per venue by the installer (Section 8.4). Movement shapes are defined relative to a preset center with a size in percent of the preset's allowed range.

### 4.4 Envelope presets

All triggered intensity changes use one of these envelopes (values are defaults; ms values are clamps):

| Envelope | Attack | Hold | Decay / shape | Typical use |
|---|---|---|---|---|
| SNAP | 0 | 0 | linear to 0 in 1/8 beat (min 50 ms) | hats, sparkles, tight accents |
| PULSE | 0 | 0 | exponential to 0 in 1/4 beat (min 80 ms, max 300 ms) | kick pulses |
| PUNCH | 0 | 1/16 beat | exponential decay 1/2 beat | snare/clap accents, hits |
| AFTERGLOW | 0 | 0 | exponential, time constant 1 beat (tungsten-like) | blinders, impacts, drop hits |
| SWELL | 1 beat (sine-in) | 0 | 1 beat (sine-out) | soft accents, vocal phrases |
| BREATH | continuous sine | - | period 1 or 2 bars (feel tempo) | breakdowns, ambient, ballads |
| RAMP | linear over N bars | - | - | builds, fades |

High-arousal music uses sharper envelopes (SNAP, PULSE, PUNCH); low-arousal music uses softer ones (SWELL, BREATH, AFTERGLOW). See Section 9.3.

### 4.5 Quantization classes

Every change is assigned a quantization class. The engine MUST schedule the change so that it becomes visible exactly on the target grid point (see latency compensation, Section 8.5).

| Class | Snaps to | Used for |
|---|---|---|
| Q0 | immediate | safety actions, blackout override, signal loss |
| Q1 | next beat (or sub-beat for rhythm layer) | pulses, accents, momentary overrides (if quantize on) |
| Q2 | next downbeat | position steps, chase restarts, pattern swaps |
| Q3 | next phrase start | look variations, palette accent swaps |
| Q4 | section boundary | look changes, palette slot changes |

---

## 5. Information tiers

The concept MUST produce a good show at every level of available information. Tiers are cumulative: a higher tier includes everything of the lower tiers. The active tier can differ per deck and can change during a track (e.g. analysis finishes while the track plays).

### 5.1 Tier overview

| Tier | Name | Typical situation | What is known | Lookahead |
|---|---|---|---|---|
| T0 | Blind live | unknown track, streaming, external audio input, no player data | only the live audio signal | none (reactive, with latency) |
| T1 | Live + clock | player delivers tempo, beat position, beat-in-bar, play state; mixer state possibly | exact beat grid and downbeats, plus live audio | beat grid only (next beats/bars are predictable) |
| T2 | Pre-analyzed structure | track analyzed in DJ library (e.g. rekordbox phrase analysis), cues, key, waveform | section boundaries with labels, phrase fills, key/mode, per-beat 3-band energy preview, cue points | full timeline of structure and coarse energy |
| T3 | Deep analysis | own offline analysis: stems, classifiers | per-stem activity (drums, bass, vocals, other), exact build/drop/break positions, onset maps, arousal/valence curve, genre/style, vocal map | full timeline with detailed events |
| T4 | Enriched | external metadata + user knowledge | genre/style tags, era, user annotations, per-track settings, scripted moments | as T3, plus intent from humans |

### 5.2 Signals per tier

| Signal | T0 | T1 | T2 | T3 | T4 |
|---|---|---|---|---|---|
| Loudness / energy (live) | yes | yes | yes | yes | yes |
| Band energies (sub, low, mid, high) live | yes | yes | yes | yes | yes |
| Onsets, kick / snare / hat detection | estimated | estimated | estimated | exact per stem (offline) + live | same |
| Tempo | estimated, with confidence | exact | exact | exact | exact |
| Beat phase, downbeat | estimated | exact | exact | exact | exact |
| Phrase grid | estimated by bar counting + novelty | bar counting from exact downbeats | from structure analysis | from structure analysis | user-correctable |
| Section labels | inferred from energy and spectrum | inferred, phrase-quantized | analysis labels | own labels (genre-aware) | user labels override |
| Next section type and time to boundary | no | partially (phrase boundary time only) | yes | yes | yes |
| Build / drop / breakdown positions | inferred live | inferred live, phrase-aligned | derived from labels + energy preview | detected explicitly | annotated |
| Fills | inferred live (onset density at phrase end) | same | analysis fill flags | drum stem onsets | annotated |
| Key / mode (major/minor) | rarely (low confidence) | rarely | yes (library key) | yes (+ key changes) | yes |
| Mood (arousal / valence) | arousal estimated from energy, tempo, brightness; valence unknown | same | + mode from key, + mood class from analysis | classifier curves | tags |
| Genre family | coarse guess from tempo/rhythm/spectrum | same | + mood class hint | classifier | tags (Last.fm, Discogs, MusicBrainz, user) |
| Vocal presence | coarse (mid-band heuristics) | coarse | coarse | exact (vocal stem) | exact |
| Mixer state (faders, crossfader, EQ, FX) | inferred from audio | if provided by device | if provided | if provided | if provided |

### 5.3 Fusion and precedence

When several sources describe the same thing, the following precedence applies (highest first):

1. **Operator override** (Section 18) - always wins for its scope.
2. **User annotation** (T4: per-track labels, cue names, per-track settings).
3. **Live audio reality check** for anything audible right now: energy, presence of bass/kick, silence/cuts, filter sweeps. If the live signal contradicts the plan (e.g. the analysis says DROP but the bass is filtered out by the DJ), the live signal wins for intensity, rhythm and accents. The structural plan (palette, look family) MAY stay.
4. **Own deep analysis** (T3), if its confidence is above the threshold.
5. **Library analysis** (T2).
6. **External metadata** (T4 tags) - only for slow, global properties (genre, era, mood tendency), never for timing.
7. **Live inference** (T0/T1) for structure.

Clock precedence: player beat grid (T1+) over live beat tracking. Live beat tracking is used only when no player clock is available or the player clock is invalid (e.g. track has no beat grid).

### 5.4 Practical notes about sources (informative)

- Library phrase analysis (rekordbox) labels a track in one of three "moods" with different label sets (high: Intro/Up/Down/Chorus/Outro; mid and low: Intro/Verse/Bridge/Chorus/Outro). Mapping is defined in Appendix A.
- Spotify's audio features and audio analysis endpoints are deprecated for new third-party apps since 27 Nov 2024; the concept MUST NOT depend on them.
- AcousticBrainz stopped collecting data in 2022; its dump is frozen and covers only older releases.
- Tag-based services (e.g. Last.fm top tags per track, MusicBrainz, Discogs styles) are suitable for genre and mood tendencies, not for timing.
- Offline classifiers (e.g. Essentia models for arousal/valence, mood classes, danceability, Discogs-style genre) can provide T3 character data.


### 5.5 Second information axis: rig layout

Besides the music, the system receives a description of the rig: where each fixture is, how it is mounted and where it points (Section 8.3). This information is static per venue and is organized in **layout levels** L0 (no positions) to L3 (calibrated 3D layout with room model). Music tier and layout level are independent: every combination MUST work, from "T0 + L0" (unknown track, fixtures only in a list) to "T4 + L3" (fully analyzed track in a calibrated room).

| Combination | Result |
|---|---|
| low tier, low level | simple but correct show: order-based chases, energy-band looks |
| low tier, high level | room-aware effects driven by live energy and onsets (e.g. frequency-to-height, energy-to-extent, reactive shockwave on confirmed drops) |
| high tier, low level | full dramaturgy (builds, drops, escalation) rendered with order-based patterns |
| high tier, high level | full dramaturgy plus planned spatial moments (implosion during the build, shockwave on the drop downbeat, formations prepared in the dark) |

What the layout contributes, in short:

1. Spatial selections and orderings from real geometry instead of lists (left/right, front/back, high/low, near/far from the DJ).
2. Spatial field effects (Section 9.10): waves, shockwaves, rotary sweeps, gradients, splits, zones.
3. Musical mapping onto space: frequency to height, energy to extent, build progress to contraction (Section 9.10.4).
4. World-space aiming of movers: formations and shared shapes that stay coherent regardless of mounting (Section 8.4).
5. Safety from geometry: no-go volumes for beams, flash rule based on visual weight (Section 19).

---

## 6. Musical State Model (input contract for the lighting logic)

The lighting logic consumes only this normalized model. Every field has a value and a confidence (0..1). Fields that are unknown at the current tier carry confidence 0 and a neutral default. Field names are suggestions.

### 6.1 Clock

| Field | Type / range | Meaning |
|---|---|---|
| `bpm` | float | current tempo of the lighting master (Section 17) |
| `feel_bpm` | float | folded tempo (Section 4.2) |
| `beat_phase` | 0..1 | position inside the current beat |
| `beat_in_bar` | 1..beats_per_bar | |
| `bar_in_phrase` | 1..phrase_len | |
| `phrase_len_bars` | 4 / 8 / 16 | detected or default 8 |
| `is_downbeat`, `is_phrase_start` | bool (event) | |
| `clock_confidence` | 0..1 | T0: tracker confidence; T1+: 1.0 unless invalid |

### 6.2 Section

| Field | Type | Meaning |
|---|---|---|
| `section_type` | enum (below) | current structural section |
| `section_occurrence` | int | 1 for the first chorus, 2 for the second... |
| `is_last_occurrence` | bool / unknown | e.g. final chorus (T2+) |
| `section_progress` | 0..1 or unknown | position inside section (T2+) |
| `bars_to_boundary` | int or unknown | bars until next section boundary (T2+), or until next phrase boundary (T1) |
| `next_section_type` | enum or unknown | (T2+) |
| `section_confidence` | 0..1 | |

Section enum:

| Value | Meaning |
|---|---|
| `SILENCE` | no music (gap, pause, end of set) |
| `INTRO` | opening of a track (DJ beat intro or song intro) |
| `VERSE` | storytelling part of a song, lower energy than chorus |
| `PRE_CHORUS` | lift section between verse and chorus (songs) |
| `BUILD` | build-up: rising tension toward a drop (electronic music) |
| `DROP` | main high-energy release section after a build (electronic music) |
| `CHORUS` | chorus / refrain: the main hook of a song (in German usage "Refrain" means the same as chorus) |
| `GROOVE` | sustained main body without song form (e.g. techno/house main part, "main 2") |
| `BREAKDOWN` | reduced or beatless section, often emotional, usually followed by a BUILD |
| `BRIDGE` | contrasting section in songs (often after chorus 2) |
| `SOLO` | instrumental feature (guitar solo, synth lead, sax) |
| `OUTRO` | ending of a track |
| `UNKNOWN` | not determinable |

DROP vs. CHORUS: both are peak sections. Use DROP when the section follows a BUILD in electronic/bass-driven material or the genre family is electronic; use CHORUS for vocal-led song form. When unsure, use CHORUS rules with DROP accents only if a BUILD preceded it.

### 6.3 Energy

| Field | Range | Meaning |
|---|---|---|
| `energy` | 0..1 | smoothed perceived intensity (attack ~1 beat, release ~4 beats), normalized per track and over the last ~60 s so that quiet and loud masters behave alike |
| `energy_fast` | 0..1 | short-term intensity (~1/4 beat smoothing) for accents |
| `energy_trend` | -1..+1 | slope over the last 2-4 bars (rising/falling) |
| `energy_band` | E0..E5 | quantized energy (Section 10) |
| `low_presence` | 0..1 | presence of kick and bass (key indicator for drops and breakdowns) |
| `brightness` | 0..1 | spectral centroid normalized (rising brightness indicates builds) |
| `density` | 0..1 | onset density per beat |

### 6.4 Events (instantaneous, with timestamp and confidence)

| Event | Meaning | Main sources |
|---|---|---|
| `BEAT`, `DOWNBEAT`, `PHRASE_START` | grid events | clock |
| `KICK`, `SNARE` (incl. clap), `HAT`, `PERC` | drum hits | live onsets, drum stem |
| `BASS_HIT` / `bass_envelope` | bass notes / continuous bass level | low band, bass stem |
| `IMPACT` | crash, big hit, re-entry after a cut | onset + energy jump |
| `RISER` | rising sweep / noise riser in progress (with progress 0..1 if known) | brightness rising, T3 detection |
| `DOWNLIFTER` | falling sweep | brightness falling |
| `FILL` | drum fill (start beat, end beat) | phrase-end onset density, analysis fill flags, drum stem |
| `CUT` | sudden near-silence (>= 1/2 beat) inside music, incl. pre-drop gaps and stop-time | live audio, T3 |
| `DROP_HIT` | downbeat at which a DROP (or peak CHORUS) begins | T2/T3 timeline, live detection |
| `VOCAL_IN` / `VOCAL_OUT` | vocal phrase starts/ends | vocal stem, coarse heuristics |
| `KEY_CHANGE` | modulation (often final chorus) | T3 |
| `DJ_FX` | filter sweep, echo out, loop roll, brake, EQ kill (type + amount) | mixer state or audio inference |

### 6.5 Character (slow-moving, per track or per section)

| Field | Range | Meaning |
|---|---|---|
| `arousal` | 0..1 | calm to excited |
| `valence` | 0..1 | dark/sad to bright/happy |
| `aggressiveness` | 0..1 | if available (mood classifier), else derived from arousal and low valence |
| `mode` | major / minor / unknown | |
| `key` | Camelot code (e.g. 8A) or unknown | |
| `genre_family` | enum (Section 15) | with confidence |
| `vocal_presence` | 0..1 | current share of vocals |
| `half_time` | bool | perceived half-time feel |

### 6.6 Mix state

| Field | Meaning |
|---|---|
| `decks[]` | per deck: playing, tempo, position, tier, own section/energy/events, channel fader, crossfader assignment, EQ low/mid/high, FX state (whatever is available) |
| `lighting_master` | deck that drives the show (Section 17.1) |
| `rhythm_master` | deck that delivers beat events (usually the deck with the dominant low end) |
| `transition_state` | NONE / BLENDING / CUTTING, with progress 0..1 if estimable |

---

## 7. Confidence and decision policy

### 7.1 Action risk classes

| Class | Examples | Required confidence (default) |
|---|---|---|
| R1 reversible, subtle | intensity drift, movement speed change, saturation drift, pixel fill progress | >= 0.3 |
| R2 noticeable | look change, palette slot change, movement family change, rhythm pattern change | >= 0.6 |
| R3 high impact | drop hit, blackout (outside overrides), strobe burst, blinder hit, fog burst, full-white flash | >= 0.85, or source is T2+ timeline / user annotation / operator |

### 7.2 Rules

1. **Never fire a late hit.** If a peak event (DROP_HIT, IMPACT) is confirmed later than 1/4 beat after it happened (typical at T0), do not play the hit retroactively. Instead switch to the new look on the next beat and place the accent on the **next downbeat** (Q2). A late hit looks like an error; a clean next downbeat looks intentional.
2. **Predict only what can be undone.** Without lookahead (T0/T1), predictive actions are limited to R1 (e.g. gathering movement and pixel fill during a suspected build). The pre-drop blackout is only allowed reactively (when the music itself cuts out, i.e. a CUT event).
3. **Hysteresis on structure.** A new section is only accepted if it persists for at least `section_min_bars` (default 4 bars), except for R3-qualified events (drop, cut) or T2+ boundaries.
4. **Phrase alignment.** At T1+, inferred section changes SHOULD be snapped to the nearest phrase boundary if within 1 bar; otherwise to the next downbeat.
5. **Confidence decay.** If the clock confidence falls below 0.5 (T0, e.g. beatless passage), beat-coupled effects fade out within 2 beats and the show switches to free-running, tempo-independent motion (BREATH envelopes, slow drift).
6. **Fallback chain.** If a field is unknown, use the next lower-tier estimate; if nothing is available, use the neutral default (section UNKNOWN, energy from loudness, palette from venue default, genre UNIVERSAL).

---

## 8. Rig model and spatial model (positions)

### 8.1 Fixture classes (capabilities)

Each physical fixture is assigned one class. The class determines what the fixture can render and which constraints apply. Where fixture definition files are available (e.g. QLC+ `.qxf` definitions with channel presets such as pan/tilt, color intensities, shutter, gobo and prism), classes and capabilities SHOULD be derived from them automatically and confirmed by the operator.

| Class | Description | Can render | Key constraints |
|---|---|---|---|
| MOVER_BEAM | narrow-beam moving head | intensity, color (often wheel), pan/tilt, prism, gobo, (zoom) | very bright, aim discipline needed; best with haze |
| MOVER_SPOT | spot/profile moving head | intensity, color, pan/tilt, gobos (static/rotating), prism, zoom, focus, iris | gobo/color wheels are discrete: changes visible as steps |
| MOVER_WASH | wash moving head (often RGBW, zoom, sometimes pixel rings) | intensity, mixed color, pan/tilt, zoom | soft light; good for area color and audience wash |
| MOVER_HYBRID | beam/spot/wash hybrid | union of above | treat per current mode |
| LED_PAR | static LED PAR / LED lamp (RGB, RGBW, RGBA, UV) | intensity, mixed color | instant response |
| LED_BAR | LED bar with one color zone | intensity, mixed color | instant |
| LED_BAR_PIXEL | LED bar with N individually controllable segments | per-segment intensity and color | instant; spatial effects possible |
| LED_FLOOD | LED floodlight / wall wash / uplight | intensity, mixed color | wide; ideal for architecture and ambience |
| SMART_BULB | network RGB bulbs/lamps (Wi-Fi/Zigbee), if used | intensity, color, slowly | high latency (often 100-500 ms) and low update rate: slow changes only, no beat effects |
| TUNGSTEN | incandescent/halogen lamps via dimmer (PAR64, bulbs, festoons, retro bulbs) | intensity only, warm color (dims warmer) | thermal lag on rise and fall; inrush on cold filaments |
| BLINDER | audience blinder (tungsten "Molefay" style or LED warm-white) | intensity (warm white) | dazzling: strict budget; LED versions SHOULD emulate tungsten decay |
| STROBE | xenon or LED strobe (optionally RGB / zoned) | flashes, rate, intensity, (color/zones) | flash-rate safety cap; xenon has recharge limits at full output |
| HAZER | haze machine | continuous output level, fan | response in minutes; continuous low output |
| FOGGER | fog machine | bursts | output delay ~0.5-2 s; heat-up; burst duration limits |
| EFFECT | fixed-pattern effect light (derby, moonflower, scanner-less effects) | on/off per color macro, motor rotation/stop, built-in strobe | usually no dimmer and discrete colors: switched, not faded |

### 8.2 Roles (what a fixture is used for)

Roles are assigned per installation. One fixture has exactly one primary role (optionally a secondary one). Looks are written for roles, not for fixture classes.

| Role | Purpose | Typical classes |
|---|---|---|
| AIR | beams and shapes in the air above the audience; the "eye candy" | MOVER_BEAM, MOVER_SPOT, MOVER_HYBRID |
| WASH | color on the dance floor / stage area / audience | MOVER_WASH, LED_PAR, LED_FLOOD |
| BACK | backlight behind the DJ/stage: silhouette, depth | LED_PAR, LED_BAR, MOVER_WASH |
| PIXEL | spatial and graphic effects (chases, meters, sparkles) | LED_BAR_PIXEL (also pixel rings of washes) |
| AMBIENT | architecture, walls, ceiling, room glow | LED_FLOOD, LED_PAR, SMART_BULB |
| WARM | warm, organic accents and glow; retro/vintage character | TUNGSTEN (PAR64, bulbs, festoons) |
| BLINDER | audience-facing hits on peaks | BLINDER (or TUNGSTEN PARs aimed at audience) |
| STROBE | strobing and flashes | STROBE |
| FOCUS | key light on the DJ/performer (vocal moments, speeches) | MOVER_SPOT, LED_PAR (warm white) |
| ATMOS | atmosphere | HAZER, FOGGER |
| FX | texture effects (derby beams and dots on ceiling, walls, floor) for party moments | EFFECT |

If a role is empty in a rig, its content is redistributed according to Section 8.6.

### 8.3 Spatial model: fixture positions as an information source

Fixture positions are the second information axis of the system (the first is the music, Section 5). They are static per venue and are loaded together with the patch. Position data turns generic effects into room-aware effects: waves that really travel through the room, symmetric fans although fixtures hang at different heights, drop "shockwaves" that start at the DJ, low frequencies on low fixtures, and safety zones computed from real geometry.

#### 8.3.1 Coordinate system

- Unit: meters.
- Origin: center of the DJ booth front edge, at floor level.
- `+x`: to the right as seen from the dance floor (audience view).
- `+y`: from the DJ into the room (toward the audience).
- `+z`: up.
- Selections keep their stage meaning: FRONT = high `y` (audience side), BACK = low or negative `y` (behind the DJ), LEFT = negative `x`, RIGHT = positive `x`, HIGH/LOW by `z`.
- Spatial selections used by effects: ALL, LEFT, RIGHT, CENTER, OUTER, ODD, EVEN, FRONT, BACK, HIGH, LOW; orderings: LEFT_TO_RIGHT, RIGHT_TO_LEFT, CENTER_OUT, OUT_TO_CENTER, FRONT_TO_BACK, BOTTOM_TO_TOP, RANDOM_NO_REPEAT. At layout level L1+ they are computed from geometry, at L0 from the fixture order.

#### 8.3.2 Data per fixture instance

| Field | Meaning | Required from layout level |
|---|---|---|
| `id`, `type`, `dmx_mode` | instance, fixture definition, active mode | L0 |
| `order` | manual order within its group (fallback for chases) | L0 |
| `position` | `(x, y, z)` of the fixture's light exit (for movers: the tilt axis center) | L1 (x, y + height class), L2 (exact) |
| `mounting` | STANDING, HANGING, WALL, FLOOR_UP (uplight) | L2 |
| `orientation` | yaw/pitch/roll of the body; for movers this defines where pan 0 / tilt 0 point | L2 |
| `aim` | for static fixtures: aim point or aim vector | L2 |
| `beam_angle` | from definition, overridable | L0 |
| `heads[]` | per head/segment: offset relative to the fixture and its own aim (bars, matrices) | L2 |
| `segment_order_verified` | true after a segment-walk calibration (Section 8.3.7) | L3 |
| `pan_range`, `tilt_range`, `invert_pan`, `invert_tilt` | from definition plus installation | L2 |
| `zones[]` | tags: BOOTH, STAGE, DANCEFLOOR, PERIMETER, CEILING, BAR, ENTRANCE, OUTDOOR | L1 |
| `role` | manual role, or `AUTO` (Section 8.3.5) | L0 |

#### 8.3.3 Room model

| Field | Meaning |
|---|---|
| `room_box` | bounding box of the room (or the relevant area outdoors) |
| `ceiling_height`, `floor_height` | |
| `dancefloor` | polygon or rectangle on the floor |
| `dj_point` | position of the DJ's head (default `(0, -0.5, 1.7)`) |
| `eye_level_band` | height band in which the audience's eyes are (default 1.2-2.0 m; lower for events with children) |
| `walls[]` | planes for footprints and wall effects |
| `focus_points{}` | named world points: DANCEFLOOR_CENTER, DJ, ENTRANCE, CAKE, WALL_LEFT, WALL_RIGHT, CEILING_CENTER, plus user points |
| `no_go_volumes[]` | 3D volumes beams must not enter (Section 19.3); by default the eye-level band over the dance floor and the DJ's head area |

#### 8.3.4 Layout levels (how much position information exists)

| Level | Available | Effects possible |
|---|---|---|
| L0 none | role, order | order-based chases and alternations, as in a simple controller; pseudo-positions are generated evenly along `x` per role |
| L1 2D | top-view `(x, y)` plus height class LOW / MID / HIGH, zones | real left/right/front/back waves, radial waves in the plane, mirror pairs, height mapping by class |
| L2 3D | exact positions and orientations, heads, aims | everything in Section 9.10 including world-space mover aiming and footprint sampling |
| L3 calibrated | L2 plus room model, focus points, no-go volumes, verified segment order and mover aim | computed safety volumes, exact shared mover shapes on the floor/ceiling, exact propagation timing |

The system MUST work at every level and SHOULD tell the operator which features are unavailable at the current level.

#### 8.3.5 Derived spatial attributes

Computed once when the layout is loaded:

| Attribute | Definition / use |
|---|---|
| normalized coordinates | `x_n`, `y_n`, `z_n` in -1..1 / 0..1 relative to the rig bounding box (effects scale to any room size) |
| `azimuth` | angle around the room center (or DJ point) in the floor plane; used by rotary effects |
| `radius_dj` | distance from the DJ point; used by radial effects and energy expansion |
| `height_layer` | LOW (< 1.0 m), MID (1.0-2.5 m), HIGH (> 2.5 m); thresholds configurable |
| `side` | LEFT / CENTER / RIGHT (center band +/- 0.5 m) |
| `mirror_partner` | fixture of the same type mirrored about `x = 0` within `mirror_tolerance` (default 0.5 m in position, 10 degrees in aim); used for symmetric looks |
| `cluster` | fixtures within `cluster_radius` (default 1 m) form a spatial cluster; they move and color as one idea unless an effect explicitly splits them |
| `footprint` | for static fixtures and movers in a preset: where the beam lands (floor, wall, ceiling, audience) and its approximate area, from position, aim and beam angle |
| `visual_weight` | approximate contribution to the room's brightness (output x beam area) for balance and the large-area flash rule |
| `eye_risk` | true if the fixture's beam can reach a no-go volume from its current or possible aim |

#### 8.3.6 Automatic role suggestion

If `role = AUTO`, the role is suggested from class, position and aim (the operator confirms or overrides):

| Class | Position / aim | Suggested role |
|---|---|---|
| moving head beam / spot | any; HIGH or behind/next to DJ | AIR (spot also FOCUS candidate if it can reach DJ) |
| moving head wash | front (y > 1 m) | WASH; behind DJ: BACK |
| static LED PAR / spot | FLOOR_UP near a wall | AMBIENT (uplight) |
| static LED PAR / spot | behind DJ (y < 0), aimed at audience or up | BACK |
| static LED PAR / spot | front, aimed at dance floor | WASH |
| LED bar with pixels | booth front or behind DJ, facing audience | PIXEL |
| strobe / strobe-wash hybrid | any | STROBE (+ BLINDER if it has a strong white emitter, + PIXEL for its color segments) |
| effect light (derby, moonflower) | any | FX |
| fog machine | any | ATMOS |

#### 8.3.7 Calibration (layout level L3)

- **Segment walk**: light each head/segment of multi-segment fixtures one after another and confirm its physical position. Manufacturer documentation of segment order can be wrong, so pixel order MUST be confirmed before spatial pixel effects rely on it.
- **Aim check**: send all movers to DANCEFLOOR_CENTER and DJ; correct orientation offsets until all hit the same point.
- **Footprint check**: confirm where static fixtures land (wall, floor, ceiling).
- **No-go check**: sweep each beam fixture along the edge of its allowed range and confirm it stays out of the eye-level band.

### 8.4 Mover aiming: presets and world-space targets

Movers are aimed in two ways:

1. **Named presets** (calibrated pan/tilt per fixture, as on a console): HOME, SKY, CROWD_CENTER, CROWD_LEFT, CROWD_RIGHT, FAN_OUT, FAN_IN/CROSS, DJ, FLOOR, WALLS, AUDIENCE_SWEEP_ZONE. Available at every layout level.
2. **World-space targets** (layout level L2+): a mover is told to point at a 3D point or follow a 3D trajectory; pan/tilt are computed from its position and orientation. Presets can then be defined as focus points instead of per-fixture values, so all movers hit the same spot by construction.

Rules for world-space aiming:

- **Path choice**: movers with large pan ranges (e.g. 540 or 630 degrees) have several pan/tilt solutions for the same target. Choose the solution with the least travel from the current position, and keep all movers of a formation on consistent solutions; otherwise some fixtures take visibly longer, "wrong" paths to the same point.
- **No flips during effects**: a running movement shape must not cross the pan limit or require a pan wrap; shapes are planned so the whole cycle stays inside one solution branch.
- **Reachability**: if a target is outside a fixture's tilt range (e.g. a fixture with 220 degrees tilt cannot point steeply down from a high floor position), the fixture uses the nearest reachable point or drops out of the formation.
- **No-go volumes** are checked along the whole trajectory, not only at the end point (Section 19.3).

### 8.5 Fixture-aware rendering rules

1. **Latency compensation.** Every class has a configurable output latency (time from command to visible change). The renderer MUST send changes early by that amount so they become visible on the target grid point. Defaults: LED 0-10 ms, movers (intensity/shutter) 10-30 ms, movers (pan/tilt) travel time depends on distance (pre-positioning, rule 4), tungsten 100-300 ms rise time (wattage dependent), smart bulbs 150-500 ms, fogger 1 s. Lookahead (T1+) makes exact compensation possible; at T0 the compensation applies to predicted beats.
2. **Tungsten behavior.**
   - Keep a preheat level of 5-10% on active tungsten fixtures during a show (invisible or barely visible glow) to shorten rise time and reduce thermal shock; preheating is known to make a lamp respond much faster than from cold.
   - Bumps on every beat only up to about 110 BPM; above that, bump every second beat or on downbeats only.
   - Never strobe tungsten. Use its natural decay as an AFTERGLOW effect.
   - Dimmed tungsten gets warmer and redder; low levels read as candle-like glow, which is a feature for intimate looks.
3. **Discrete wheels (color/gobo).** Color-wheel fixtures snap to the nearest available color and change only (a) on a beat with intensity dipped for the transit, or (b) during a blackout/dark moment. They never "fade" through the wheel. Gobo changes follow the same rule.
4. **Move in dark / pre-positioning.** When a look requires a large position change and the look allows it, movers dim to 0 during travel ("move in dark") and appear at the new position on the grid point. During a pre-drop gap or blackout, movers MUST pre-position to the drop look's start positions.
5. **Speed limits.** Each mover has a maximum safe pan/tilt speed; movement shapes are scaled down (size first, then speed) to stay within it. Fast position steps are limited to what the fixture can reach within the step time; otherwise the step pattern uses fewer positions or longer steps.
6. **Smart bulbs.** Only AMBIENT content with transitions of at least 1 bar; color changes at most once per phrase; no pulses, no strobe.
7. **LED blinders and LED strobes** SHOULD emulate the tungsten/xenon look: blinders with AFTERGLOW decay, LED strobes with very short flashes (<= 20 ms) at full intensity.
8. **Xenon strobes** at full intensity often cannot flash fast; respect the fixture's rate/intensity relation.

### 8.6 Role redistribution (sparse rigs)

| Missing role | Content goes to |
|---|---|
| AIR | WASH movers in narrow zoom; else PIXEL takes the "motion" job (chases, waves) |
| WASH | BACK and AMBIENT at higher intensity |
| BACK | WASH fixtures nearest to the DJ, or PIXEL |
| PIXEL | LED_BAR/LED_PAR chases across fixtures (each fixture = one "pixel") |
| AMBIENT | WASH at reduced intensity, or WARM |
| WARM | AMBIENT in warm white/amber with tungsten emulation (slow rise, AFTERGLOW) |
| BLINDER | WASH and BACK at 100% warm white for hits (budget unchanged) |
| STROBE | LED fixtures' shutter/strobe channels or full-white flashes of WASH/PIXEL (same safety caps) |
| FOCUS | one AIR spot or the front-most WASH fixture in warm white |
| ATMOS | none (beam looks get a lower weight: favor WASH/PIXEL looks) |
| FX | none (FX is optional decoration) |

### 8.7 Example rigs (illustrative only)

| Profile | Example rig |
|---|---|
| Party room | 2 LED bars (pixel), 4 LED PARs, 2 small beam movers, 1 LED flood, 1 string of retro bulbs (tungsten), 1 small hazer |
| Mobile event | 4 LED PARs (uplights), 2 pixel bars behind DJ, 4 movers (2 spot, 2 wash), 1 LED strobe, 2 LED blinders, 1 hazer, 1 fogger |
| Club | 8 beam movers, 6 wash movers, 12 pixel bars, 8 LED PARs, 8 LED floods (architecture), 4 strobes, 4 blinders, festoon of tungsten bulbs, 2 hazers, 2 foggers |
| Stage | multiple lines of beams/spots/washes, pixel walls of bars, audience blinders, strobes, tungsten PAR64 rows, hazers, low fog |
| Current focus rig | the 11 fixture types of the product owner's inventory, see Section 24 |

---

## 9. Visual vocabulary

This section defines the building blocks that the section playbook (Section 11) combines.

### 9.1 Intensity dynamics

- **Levels** per role and look are given as base intensities.
- **Pulses** (rhythm layer): `depth` (0..1) and envelope (Section 4.4).
- **Accents** (accent layer): one-shot flash to a target intensity with envelope.
- **Breathing**: slow sinusoidal modulation (BREATH), depth 10-40%.
- **Ramps**: linear or eased intensity change over N bars (builds, fades).
- **Ambient floor**: minimum per role (default: AMBIENT 5%, others 0%; Venue Profile decides).

### 9.2 Color system

#### 9.2.1 Palettes

A palette defines color slots. Looks reference slots, never concrete colors.

| Slot | Use |
|---|---|
| P1 | primary: low and mid-energy sections (intro, verse, groove) |
| P2 | peak: chorus, drop, high-energy moments |
| P3 | contrast: bridge, breakdown variation, special moments |
| ACC | accent: flashes and highlights (often a white with a CCT) |
| FLOOR | tint of the ambient floor (usually P1 desaturated) |

#### 9.2.2 Palette library (defaults)

Values: hue in degrees / saturation in %. Mood coordinates are (valence, arousal) in 0..1 and are used for automatic selection.

| ID | P1 | P2 | P3 | ACC | Mood (v, a) | Genre affinity |
|---|---|---|---|---|---|---|
| ICE_BLUE | 210/80 blue | 185/90 cyan | 260/70 indigo | white 6500 K | 0.40, 0.55 | techno, trance, DnB |
| DEEP_OCEAN | 225/100 deep blue | 175/80 teal | 280/80 violet | white 5600 K | 0.35, 0.35 | ambient, melodic, ballad |
| SUNSET | 30/100 amber | 330/90 magenta | 270/70 violet | white 3200 K | 0.75, 0.60 | house, pop, euphoric trance |
| GOLDEN_HOUR | 38/70 gold | 20/90 orange | 0/60 soft red | white 2700 K | 0.80, 0.30 | soul, ballad, acoustic, R&B |
| INFERNO | 0/100 red | 20/100 red-orange | 40/100 amber | white 5600 K | 0.30, 0.90 | rock, metal, hard styles, aggressive trap |
| RED_MONO | 0/100 red | 0/100 red (more intensity) | 350/100 crimson | white 6500 K | 0.20, 0.80 | techno |
| PURE_WHITE | white 5600 K | white 6500 K | white 3200 K | white 6500 K | 0.50, 0.70 | minimal techno, rock peaks |
| ACID | 95/100 lime | 280/100 purple (or UV) | 180/100 cyan | white 6500 K | 0.60, 0.85 | acid, psytrance, bass |
| ROYAL | 275/90 purple | 45/90 gold | 220/80 blue | white 3200 K | 0.60, 0.60 | hip-hop, R&B |
| CANDY | 320/70 pink | 185/70 cyan | 50/60 yellow | white 5600 K | 0.90, 0.70 | pop, K-pop, dance-pop |
| TROPICAL | 160/90 turquoise | 35/100 orange | 320/90 pink | white 3200 K | 0.85, 0.70 | latin, reggaeton, afro |
| FOREST | 130/80 green | 60/70 yellow-green | 30/90 amber | white 4000 K | 0.60, 0.40 | reggae, folk, chill |
| UV_NIGHT | 265/100 indigo/UV | 300/100 magenta | 200/90 blue | UV | 0.40, 0.60 | deep house, club |
| NEON_CLASH | 300/100 magenta | 120/100 green | 200/100 blue | white 6500 K | 0.70, 0.90 | EDM, big room, electro |
| RAINBOW_PARTY | rotating set 0/60/120/180/240/300 (100) | complementary of current | - | white 5600 K | 0.95, 0.80 | Schlager, party, disco, oldies |
| MIDNIGHT_ROSE | 345/80 rose | 260/70 violet | 220/70 blue | white 3200 K | 0.35, 0.30 | sad/romantic ballads, R&B slow jams |

The library MUST be extensible (user palettes with the same fields).

#### 9.2.3 Automatic palette selection (per track)

1. Compute the track's mood point (valence, arousal) from the best available sources (T0: arousal only, valence 0.5; T2: + mode from key; T3/T4: classifiers and tags).
2. Score each palette: distance in mood space (weight 0.6) + genre affinity (weight 0.3) + variety penalty if the palette was used in the last 2 tracks (weight 0.1, or hard exclusion when alternatives within 0.15 distance exist).
3. Choose the best score. The choice is deterministic per track at T2+ (seeded by a track identifier), so the same song gets the same palette each time unless "variety mode" is on.
4. An operator color lock (Section 18) overrides the result.
5. If the library bank/style assigned by the user in the DJ library is available (e.g. rekordbox lighting bank), use it as a strong hint (Appendix A.3).

Scientific basis for the defaults: in cross-cultural experiments, faster music in major mode was matched with lighter, more saturated, yellower colors, and slower, minor-mode music with darker, desaturated, bluer colors; the association is mediated by emotion.

#### 9.2.4 Optional "Harmonic Color" mode

For DJs who mix in key: the base hue follows the Camelot key so harmonically compatible tracks get related colors and mixes look smooth.

- `hue_P1 = (camelot_number - 1) x 30 degrees`
- Minor keys (A): saturation -10%, ACC warmer; major keys (B): saturation +0%, ACC cooler.
- `hue_P2 = hue_P1 + 150 degrees` (split complementary), `hue_P3 = hue_P1 + 60 degrees`.
- Mood still controls saturation, brightness and white usage.

#### 9.2.5 Color grammar

1. Max 2 hues plus white (ACC) per look; 3 hues only in "party" genres (Schlager, pop, disco) and only on P2 sections.
2. Split assignments for two-color looks: by role (AIR in P2, WASH in P1), by side (LEFT P1 / RIGHT P2), or by alternation (ODD/EVEN). Avoid random per-fixture colors.
3. Palette slot changes happen at section boundaries (Q4); accent color swaps at phrase starts (Q3); accents (ACC flashes) on events.
4. Fade times: peak entries snap (0) or 1/4 beat; verse/groove changes 1 bar; breakdown/ambient changes 2-4 bars.
5. White is a peak tool. Full-white looks are budgeted (Section 14.3). White flashes are allowed as accents.
6. Saturation: never below 50% for colored looks unless the palette is intentionally pastel or the moment is intentionally washed out (e.g. LPF "underwater" effect).
7. Hue interpolation for crossfades takes the short way around the hue circle; for complementary pairs (> 150 degrees apart) fade via a desaturated midpoint or via a short dip, to avoid muddy colors.
8. UV is used as a texture color in dark looks (club, breakdowns), never as a key light.

### 9.3 Mood to light mapping

| Musical property | Light property |
|---|---|
| Energy (level) | overall intensity, number of active roles, tool unlocks (Section 10) |
| Energy trend rising | gathering movement, narrowing zoom, increasing chase speed, pixel fill, tilt rising |
| Energy trend falling | widening, slowing, cooling, removing layers |
| Arousal high | sharp envelopes (SNAP/PULSE/PUNCH), fast and angular movement (steps, ballyhoo), higher accent density |
| Arousal low | soft envelopes (SWELL/BREATH/AFTERGLOW), slow curved movement (circles, sweeps), long fades |
| Valence high | warmer, lighter, more saturated colors, more color variety, open looks (fan, audience light) |
| Valence low | cooler or darker colors, monochrome, more shadow and contrast, narrower beams, silhouettes |
| Aggressiveness | red/white palettes, higher strobe allowance, hard position hits |
| Mode major / minor | brighter/warmer vs darker/cooler variant of the palette (P1 lightness +/-10%) |
| Tempo (feel) | movement cycle length, chase step rate, pulse decay length (shorter decay at higher tempo) |
| Vocal presence | FOCUS role up, warmer front light, fewer busy effects during vocal phrases |
| Brightness (spectral) | tilt height of AIR (higher sound = beams higher), beam zoom (brighter = narrower) |
| Low presence (kick/bass) | WASH/BACK pulse depth, floor-level light |

### 9.4 Movement vocabulary (movers)

#### 9.4.1 Shapes

| Shape | Description | Character |
|---|---|---|
| STATIC | fixed preset | calm, graphic, powerful when everything else moves |
| PAN_SWEEP | horizontal sine sweep | flowing |
| TILT_SWEEP / WAVE | vertical sine; with phase spread it becomes a wave | rising/falling, "breathing" |
| CIRCLE | pan sine + tilt cosine (needs tilt offset from home, otherwise it draws a figure-8) | smooth, hypnotic |
| FIGURE_8 | pan at double frequency vs tilt | dynamic sweeps |
| BALLYHOO | large irregular sweeping over the audience zone | party, excitement |
| LISSAJOUS | complex ratio curves | variety for long grooves |
| STEP | discrete jumps between presets on the grid | punchy, used in drops |
| FAN_BREATH | fan width opening/closing | builds (closing), releases (opening) |
| SNAP_POSITION | one-shot jump to a preset on an accent | hits |

#### 9.4.2 Parameters

| Parameter | Meaning |
|---|---|
| `center` | position preset |
| `size` | 0-100% of allowed range |
| `cycle_beats` | length of one cycle in beats of the feel tempo (1, 2, 4, 8, 16, 32, 64) |
| `phase_spread` | 0 = unison; 1/N = wave across N fixtures; MIRROR = symmetric |
| `direction` | forward/reverse; flipped by the variation engine |
| `step_pattern` | for STEP: ordered list of presets and step length (1/2 bar, 1 beat...) |

#### 9.4.3 Default cycle lengths by section (feel-tempo beats)

| Section | cycle_beats | Notes |
|---|---|---|
| SILENCE / idle | 64+ or static | |
| INTRO | 16-32 | |
| VERSE | 8-16 | |
| PRE_CHORUS | 8 -> 4 | accelerating |
| BUILD | 8 -> 4 -> 2 | accelerating with build progress |
| DROP | 2-4, or STEP every 1/2-1 bar | |
| CHORUS | 4-8 | big shapes |
| GROOVE | 8-16 | hypnotic; position STEP every 2-4 bars as variation |
| BREAKDOWN | 16-32 | |
| BRIDGE | 8-16 | |
| SOLO | static focus + slow background | |
| OUTRO | 16-32 | decelerating |

#### 9.4.4 Beam attributes

| Attribute | Rules |
|---|---|
| Zoom | narrow in high energy and builds (sharp beams in haze); wide in breakdowns (washy texture) and for audience light |
| Prism | peak tool: on at drop/chorus hits, alternates every 4 or 8 bars in drops; off in verses |
| Gobo | textures in intros, breakdowns and verses (projections on floor/walls); slow rotation in breakdowns (1 rotation per 4-8 bars); off or open in drops (beams) |
| Iris / focus | narrowing iris in builds; focus is installation-calibrated |
| Shutter strobe | follows STROBE rules and caps (Section 19) |

### 9.5 Pixel effects (LED_BAR_PIXEL, pixel rings)

| Effect | Description | Typical use |
|---|---|---|
| GRADIENT_ROLL | color gradient slowly moving along the bars | idle, intro, breakdown |
| BREATH | all segments breathing together | ambient, ballads |
| CHASE | single or multi-segment dot running in a direction; step length in beat fractions | verse, groove, drop |
| COMET | chase with fading tail | groove, fills |
| BOUNCE | chase back and forth | retro, party |
| WAVE | sine of intensity/color across segments | chorus, groove |
| CENTER_OUT / OUT_CENTER | bursts from center to ends or reverse | hits (center-out), builds (out-center) |
| SPARKLE | random segments flash briefly (SNAP), density proportional to hat activity/energy | hats, disco, breakdown textures |
| VU_METER | fill proportional to energy_fast or band energy | hip-hop, pop, party (use sparingly) |
| FILL_PROGRESS | fill level proportional to build progress, reaching 100% exactly on the drop downbeat | builds, countdowns |
| SEGMENT_STROBE | segments flash in sync on accents (counts as flash if large-area, see 19.1) | drops |
| ALTERNATE | odd/even segments alternate per beat | drops, party |
| SPLIT_COLOR | half P1 / half P2, swapping on phrase starts | chorus |
| STUTTER | repeats the last pattern in shrinking loop lengths (for DJ loop rolls) | DJ_FX |

Rules: pixel effects are the main carrier of "motion" in rigs without movers. They must be direction-coherent across all bars (same direction or mirrored), unless the look explicitly uses independent bars.

### 9.6 Strobe vocabulary

| Effect | Description |
|---|---|
| HIT | single flash on an event (IMPACT, DROP_HIT, SNARE in peaks) |
| BURST | n flashes at a note value (e.g. 4 x 1/16), counted as continuous strobe for budgets |
| RATE | continuous strobe at a note value (1/4, 1/8, 1/16), automatically reduced to the largest note value under the cap |
| RAMP | accelerating rate during builds (1/4 -> 1/8 -> 1/16), each step capped |
| LIGHTNING | random single flashes at irregular intervals (min interval = 1 / cap) |
| SHUTTER_CHASE | strobes or movers flashing in a spatial sequence (each fixture flashes once per cycle; the large-area rate counts the combined pattern) |

Conversion example at 128 BPM: 1/4 note = 2.13 Hz, 1/8 = 4.27 Hz, 1/16 = 8.53 Hz. With the default cap of 3 Hz, only the 1/4-note rate is allowed for large-area strobing; the build ramp then intensifies by other means (pixel chases on small areas, movement acceleration, intensity rise).

### 9.7 Blinders and tungsten (WARM)

| Effect | Description |
|---|---|
| BLINDER_HIT | 100% with AFTERGLOW decay (1-2 beats); the classic peak punctuation |
| BLINDER_SWELL | slow rise over 1-2 bars at the end of a build (stage/club profiles), cut to 0 at the pre-drop gap |
| BLINDER_GLOW | 5-15% "candle" glow in breakdowns or ballads (stage only) |
| WARM_GLOW | steady 20-50% warm glow, optional BREATH |
| WARM_BUMP | bump on beats/half notes within tungsten speed limits |
| WARM_CHASE | slow chase across festoon/bulb strings (step >= 1 beat) |
| WARM_AFTERGLOW | let tungsten decay naturally after hits |

### 9.8 Atmosphere

- **Haze** is the base atmosphere; beams are only visible with haze. It runs continuously at a profile-defined base level and MAY rise moderately in breakdowns (beam looks) and fall during long calm passages. It is never pulsed to the beat.
- **Fog bursts** are peak tools: fired so that fog is visible on the DROP_HIT (fire `fogger_latency` early; requires lookahead or a confirmed build at T1 with bars_to_boundary known). At T0, fog bursts are only allowed on the first downbeat after a confirmed drop and only in CLUB/STAGE profiles. Cooldown default 60 s, max burst 3 s.
- Fog/haze output is limited by venue settings (smoke detectors, visibility). The concept never fires fog during SPEECH or FIRST_DANCE moments unless the operator does.
- **Haze emulation with a fog machine** (rigs without a hazer, e.g. the current focus rig): a scheduler gives short, low bursts at intervals so a thin, even atmosphere builds up and beams stay visible. Defaults: burst 1-2 s every 2-5 minutes, adjusted by the operator to the room size and air flow; denser before expected beam-heavy sections (T2+: start 16-32 bars before a planned drop) and paused in calm sections and moments. Fog bursts for drops then come on top, within the cooldown. The fog machine's heat-up and reheat pauses are respected (it is "not ready" until heated; after long bursts output pauses), so bursts are planned with margin.

### 9.9 Negative space

Darkness and stillness are design tools:

- **PREDROP_SUCK**: everything to the ambient floor (or a single held white beam) during the last beat before a drop, or exactly for the length of a pre-drop CUT. Movers pre-position in this time.
- **CUT_BLACK**: during stop-time cuts, lights follow the music (off during the cut, IMPACT on re-entry).
- **STILLNESS**: freezing all movement for a phrase in a high-energy section creates contrast for the next move.
- Total darkness MUST NOT exceed `max_blackout_s` (default 4 s) outside operator overrides; the ambient floor stays active in EVENT/CLUB/STAGE profiles.

### 9.10 Spatial (position-based) effects

#### 9.10.1 Principle: one field, many fixtures

A spatial effect is defined once as a **field** over room space and musical time. Every emitter (fixture, head or pixel segment) samples the field at its own sample point and turns the value into intensity, color weight or trigger delay. Because all fixture types sample the same field, a wave started on the left wall runs through uplights, bars, the segments of a strobe-wash and the washes on the floor as one continuous motion. Professional consoles work the same way: pixel mappers render 2D effects onto a group layout that describes where fixtures physically are.

Sample point per emitter (configurable per fixture, default in brackets):

| Sample point | Use |
|---|---|
| SOURCE | position of the light exit; for fixtures the audience looks into (bars, strobes, PARs facing the crowd) [default for PIXEL, BACK, STROBE] |
| FOOTPRINT | where the light lands; for fixtures whose light is seen on surfaces (uplights on walls, washes on the floor) [default for AMBIENT, WASH] |
| TARGET | current aim point of a mover [default for AIR, FOCUS] |

At layout level L0 the sample point is the pseudo-position (order along `x`); at L1 height comes from the height class.

#### 9.10.2 Field primitives

| Field | Parameters | Output / look | Typical use |
|---|---|---|---|
| PLANE_WAVE | direction (vector or LEFT_TO_RIGHT, FRONT_TO_BACK, BOTTOM_TO_TOP, diagonal), traverse time (beats for the whole rig), width (fraction of rig), shape (pulse, sine, ramp), repeat | band of light or color travelling through the room | chases, phrase-start sweeps, rhythmic waves |
| RADIAL_WAVE | origin (DJ, center, any focus point), direction OUT/IN, traverse time, width, rings | expanding or contracting ring | drop shockwave (OUT), build implosion (IN), impacts |
| ROTARY_SWEEP | center, arms (1-4), turn time (bars per rotation), arm width (degrees) | lighthouse / radar rotating around the room | breakdowns, hypnotic grooves |
| HEIGHT_RISE | level 0..1 (from floor to ceiling), softness | light climbs or falls with a value (e.g. build progress) | builds, risers, downlifters |
| GRADIENT | axis or radius, two palette slots | color distribution across space (e.g. P1 left to P2 right, warm front to cool back) | chorus splits, depth staging |
| SPLIT | plane (position, normal), optional moving boundary | two looks separated in space | DJ blends, call-and-response |
| ZONE_HIGHLIGHT | zone or sphere (focus point + radius), soft edge | one area emphasized, others dimmed | speech, cake, first dance, entrance |
| NOISE | spatial scale (m), speed (bars), depth | slow organic variation of intensity/hue | ambient, idle, ballads |
| SCATTER | density, envelope, no-repeat memory | random emitters flash or sparkle across the whole room | hats, disco sparkle, lightning |
| PATH_CHASE | path (perimeter, polyline through focus points, or order), speed, tail length | light orbits along a path | party, retro, intros |

Modifiers applicable to every field:

| Modifier | Effect |
|---|---|
| MIRROR | field is mirrored about `x = 0` (symmetric looks) |
| REVERSE | direction reversed (used by the variation engine) |
| DELAY_BY_DISTANCE | a trigger (accent, hit) reaches each emitter with a delay proportional to its distance from an origin: `delay = distance / extent x traverse_time` |
| QUANTIZE | the field position snaps to beat subdivisions instead of moving continuously (stepped waves) |
| MASK | field only acts on selected roles, height layers, zones or sides |

Speeds are given in beats for one traverse of the rig's extent, so the same effect looks equally musical in a party room and on a stage. A traverse faster than `wave_traverse_min` (default 1/4 beat) behaves like a simultaneous flash and is counted as one for the flash cap if it covers a large area (Section 19.1).

#### 9.10.3 Mover formations in world space (layout level L2+)

| Formation | Description | Typical use |
|---|---|---|
| CONVERGE | all movers aim at one point (above the dance floor, on the DJ, on a focus point) | tunnel, cathedral, FOCUS, build end |
| CROSSFIRE | movers on the left aim to the right half of the room and vice versa | chorus, drops |
| PARALLEL | all beams point in the same direction (e.g. straight up, or all toward the back wall) | "wall of light" hits, techno |
| FAN | targets are spread evenly along a line in space; because they are computed from real positions, the fan is symmetric even if fixtures hang at different heights | drops, chorus hits |
| SHARED_SHAPE | all movers draw the same circle, figure-8 or line on a world plane (floor, ceiling, wall); with phase offsets from their azimuth the spots chase each other around the shape | breakdowns, grooves, party |
| FOLLOW_TARGET | a virtual target travels (along a radial wave, a path, or a random walk inside the dance floor); all movers track it | searchlight moments, builds |
| ZONE_SWEEP | each mover sweeps its own sub-zone of the audience area, staying out of no-go volumes | chorus, party |

Existing shapes from Section 9.4 remain available in fixture-relative form (each mover around its own preset). World-space formations are preferred at L2+ for AIR and FOCUS because they stay coherent regardless of how the fixtures are mounted.

#### 9.10.4 Musical mapping onto space

| Musical information | Spatial behavior |
|---|---|
| Frequency band | **Frequency to height**: kick and bass drive LOW emitters (uplights, low bars, floor washes); snare, claps and mids drive MID emitters; hats, cymbals and air drive HIGH emitters and the upper pixel rows. Applies to the rhythm layer at E2+. |
| Energy level | **Energy to extent**: the active area grows from the DJ into the room. E0-E1: only BACK and fixtures within ~2 m of the DJ; E2-E3: plus front wash and pixel lines; E4: whole dance floor; E5: whole room including walls, ceiling and audience. The extent follows `radius_dj` (fade over a soft edge of ~1 m). The AMBIENT role and the ambient floor are exempt: room ambience may always glow. |
| Build progress | **Contraction and rise**: outer emitters fade first (RADIAL_WAVE IN, driven by progress), HEIGHT_RISE climbs with progress, movers CONVERGE; at the PREDROP_SUCK only the center remains or nothing. |
| Drop / impact | **Shockwave**: RADIAL_WAVE OUT from the DJ point, traverse 1/4-1/2 beat, then the drop look fills the room. Accents use DELAY_BY_DISTANCE so the hit visibly propagates. |
| Section type | **Depth staging**: verses favor front light (performer, vocal) and a small area; choruses and drops use the full room; breakdowns retreat to backlight plus a slow ROTARY_SWEEP; outros shrink back toward the DJ. |
| Phrase boundary | **Direction change**: the wave direction of the current look changes on phrase starts (LEFT_TO_RIGHT, then RIGHT_TO_LEFT, then CENTER_OUT ...), chosen by the variation engine. |
| Stereo image (if stereo analysis is available) | **Panning to x**: clearly panned elements bias the matching side (depth <= 0.3); never used for the main pulse. |
| Call and response (T3: alternating elements, e.g. two synth phrases or vocal call/answer) | SPLIT: element A on the left half, element B on the right half (or front/back). |
| DJ transition | moving SPLIT plane between the outgoing and incoming look (Section 17.2). |

#### 9.10.5 Spatial design rules

1. **Coherence**: emitters within `coherence_radius` (default 1 m) show the same color family at the same time unless a field deliberately separates them.
2. **Balance**: over one phrase, the light's center of weight (visual weight x position) stays near the room's center line; one-sided looks last at most one phrase unless they move.
3. **Max two fields per look**: one field for intensity and one for color (plus the rhythm layer). More layers turn into visual noise.
4. **Direction consistency**: all fixtures of a wave move in the same world direction; a pixel bar mounted "backwards" MUST still show the wave in world direction (segment order comes from the layout, not from the DMX order).
5. **Speed sanity**: traverse times below `wave_traverse_min` count as flashes; traverse times above 32 bars read as static and SHOULD be replaced by NOISE or a static gradient.
6. **Safety first**: fields that move beams (FOLLOW_TARGET, ZONE_SWEEP) are clipped by no-go volumes; large-area fields obey the flash cap.

---

## 10. Energy model and tool unlocks

The energy band decides which tools are allowed. Section looks (Section 11) describe the intended look; the energy band can only restrict it, never add tools beyond the band.

| Band | Energy | Typical active roles | Tools unlocked (cumulative) |
|---|---|---|---|
| E0 | 0.00-0.10 | AMBIENT, WARM glow, BACK low | static color, very slow drift, BREATH; no beat coupling |
| E1 | 0.10-0.30 | + AIR (low), FOCUS | slow movement, gobo textures, soft pulses (depth <= 0.15) |
| E2 | 0.30-0.50 | + WASH, PIXEL | kick pulses (depth <= 0.30) on one lead group, slow chases, sparkle low density |
| E3 | 0.50-0.70 | all roles except BLINDER/STROBE | pulses (depth <= 0.50) on up to two groups, snare accents, chases, waves, position steps every 2 bars |
| E4 | 0.70-0.85 | + STROBE (hits), BLINDER (budgeted) | prism, narrow beams, steps every bar, strobe HIT, BLINDER_HIT, white accents |
| E5 | 0.85-1.00 | everything | strobe BURST/RATE (capped), multiple blinder hits, fog bursts, full-white flashes, maximum movement speed and size |

Within a look, base intensities scale between 80% and 120% (clamped to 100%) of the look card values according to where the current energy sits inside the section's typical band.

Hysteresis: the band changes only if the energy stays in the new band for at least 2 beats (upward) or 1 bar (downward), except on R3 events.

---

## 11. Section playbook

Each section has an intent, a look card (base look per role), rhythm coupling, cadence, entry/exit behavior, escalation and tier notes. Look cards list the nominal values for a typical rig; missing roles are redistributed (Section 8.6). Genre profiles (Section 15) and venue profiles (Section 16) modify these values.

Abbreviations: Int = base intensity; depth = pulse depth; P1/P2/P3/ACC = palette slots; cyc = movement cycle in feel-tempo beats.

### 11.1 SILENCE and between tracks (look: IDLE)

Intent: calm, inviting, the room is visible; signals "nothing is happening yet" without looking broken.
Trigger: no music (energy below silence threshold for >= 1.5 s), or before the first track, or after the last track.

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 0-20% | P1 | static on WALLS or SKY with slow gobo rotation, or off | none |
| WASH | 15-25% | P1, saturation -40% | static | none |
| BACK | 20% | P1 | static | none |
| PIXEL | 20-30% | P1/P3 gradient | GRADIENT_ROLL, 1 cycle per ~30 s | none |
| AMBIENT | 30-50% | P1/P3 | slow color drift (1 hue step per 30-60 s) | none |
| WARM | 20-35% | - | WARM_GLOW | none |
| BLINDER, STROBE | off | | | |
| ATMOS | haze base level, no fog | | | |

Exit: when music starts, crossfade to the INTRO look over 1 bar (Q2 if clock available, else 1 s).
Speech detection (T3 vocal without music, or operator): switch to the SPEECH moment (Section 18.3).

### 11.2 INTRO

Intent: establish the track's identity (palette P1, movement family), leave headroom for everything that follows.
Variants: **Beat intro** (DJ-friendly drum intro, 8-32 bars) and **Song intro** (instrumental/ambient, often without drums).

Progressive reveal (beat intro): add one layer per phrase so the intro grows by itself.

| Phrase of intro | Layers active |
|---|---|
| 1 | AMBIENT, BACK, WARM glow |
| 2 | + PIXEL (slow chase) |
| 3 | + AIR (slow sweep) |
| 4+ | + kick pulses on lead group, full intro look |

Look card (full intro look):

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 30-40% | P1 | TILT_SWEEP or PAN_SWEEP, cyc 16-32, size 40%, mirror; zoom medium; gobo texture allowed | none |
| WASH | 20-40% | P1 | static | kick depth 0.15-0.25 (if beat) |
| BACK | 40-60% | P1 | static silhouette on DJ | lead group for kick in beat intros (depth 0.25) |
| PIXEL | 30-40% | P1 | CHASE 1 step per beat or BREATH (song intro) | step on kick (beat intro) |
| AMBIENT | 30% | P1/FLOOR | static | none |
| WARM | 20-40% (song intro up to 50%) | - | WARM_GLOW, BREATH for acoustic intros | none |
| FOCUS | 0 (song intro with vocals: 40%) | warm white | DJ | none |
| BLINDER, STROBE | off | | | |
| ATMOS | haze base | | | |

Cadence: small variation every 8 bars (direction flip), new layer per phrase.
Exit: to VERSE: 1-bar crossfade; to BUILD: hand over directly; to DROP/CHORUS (intros that jump straight in): DROP_HIT/CHORUS_HIT rules.
Tier notes: T0 treats the first ~16 bars of a new track with rising energy as INTRO; if the track starts at high energy (DJ dropped it in), skip to the energy-appropriate look.

### 11.3 VERSE

Intent: storytelling, vocal focus, groove with restraint. The verse must look clearly smaller than the chorus.

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 40-60% | P1 | FIGURE_8 or PAN_SWEEP, cyc 8-16, size 30-50%, phase wave or mirror; zoom medium; gobos on FLOOR/WALLS (spots) | none (movement only) |
| WASH | 40-60% | P1 (front fixtures slightly warmer) | static | kick depth 0.20-0.35 if WASH is lead |
| BACK | 50% | P1 | static | lead group for kick by default (depth 0.30); snare +15% PUNCH |
| PIXEL | 40% | P1 | CHASE or WAVE, 1 cycle per 2 bars | sparkle on hats only at E3 (low density) |
| AMBIENT | 40% | P1 | static | none |
| WARM | 30-50% | - | WARM_GLOW, optional BREATH over 2 bars; rock: WARM_BUMP on downbeats | per genre |
| FOCUS | 40-60% during vocal phrases | warm white 3200 K | DJ/performer | SWELL on VOCAL_IN, fade on VOCAL_OUT |
| BLINDER | off | | | |
| STROBE | off (exception: rock/metal IMPACT hits at E4) | | | |
| ATMOS | haze base | | | |

Cadence: small variation every 8 bars (direction flip, mirror swap, pixel effect swap).
Escalation: verse 2 = +10% intensity and one extra element (e.g. pixel chase twice as fast, AIR size +20%, or second pulse group at low depth).
Exit: to PRE_CHORUS: hand over; to CHORUS: CHORUS_HIT.

### 11.4 PRE_CHORUS (song lift)

Intent: anticipation, a lift that promises the chorus.

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 50% -> 70% (ramp) | P1 -> P2 (25% of fixtures switch at start, 50% at half, rest at chorus) | FAN_BREATH closing toward CENTER, cyc 8 -> 4, zoom narrowing | none |
| WASH | 50% -> 70% (ramp) | P1 with P2 tint rising | static | kick depth 0.35 |
| BACK | 60% | P1 | static | kick 0.30, snare PUNCH |
| PIXEL | 50% | P1 -> P2 | FILL_PROGRESS to ~70% at section end | snare accents |
| AMBIENT | 40% | P1 | static | none |
| WARM | 40% -> 60% | - | slow RAMP | none |
| STROBE | off; optional single 1/4-note RATE in the last half bar at E4+ in pop/EDM | | | |
| ATMOS | haze base | | | |

Last half-beat before an energy jump of >= 0.15: "inhale" dip (all roles -30%), then CHORUS_HIT.
Tier notes: needs T2+ or a confident detection. At T0/T1 a verse with rising energy simply ramps (R1 actions only).

### 11.5 BUILD (build-up)

Intent: tension rising to maximum, culminating exactly at the drop. Driven by build progress `p` (0..1).
`p` = section_progress at T2+; at T0/T1 estimated from riser progress, snare-roll density and brightness rise; when unknown, the build runs phase A behavior only (reversible actions).

**Phase A - gather (p 0.00-0.50)**

| Role | Behavior |
|---|---|
| AIR | gather to CENTER/SKY; cyc 8 -> 4; zoom narrowing; intensity 50% -> 70% |
| WASH | drops to 40% (makes room), saturation rises toward P2 |
| BACK | 50%, kick pulses continue if kick present |
| PIXEL | FILL_PROGRESS 0 -> 50%; chase step halves every 4 bars (1/2 bar -> 1/4 bar -> 1 beat) |
| AMBIENT | slowly toward P2, 40% |
| WARM | 20% -> 40% RAMP |
| STROBE | off |
| BLINDER | off |

**Phase B - intensify (p 0.50-0.95)**

| Role | Behavior |
|---|---|
| AIR | tilt rising slowly from CROWD to SKY (rising pitch = rising beams); cyc 4 -> 2; intensity 70% -> 100%; optional unison flashing on the snare roll subdivision (counts as flash if large-area) |
| WASH | color collapse: all to one color (P2 or white) by p = 0.9; intensity 40% -> 70% |
| PIXEL | FILL_PROGRESS 50% -> 100%; SEGMENT_STROBE following the snare-roll subdivision (1/4 -> 1/8 -> 1/16); it may exceed the large-area flash cap only while it remains a small-area effect (Section 19.1), otherwise it is capped like a strobe |
| STROBE | RAMP 1/4 -> 1/8 -> 1/16 over the last 4-8 bars, each step capped by the profile; at 3 Hz cap the strobe stays at 1/4 notes and intensity rises instead |
| WARM | RAMP to 80% (tungsten lag makes it smooth) |
| BLINDER | optional BLINDER_SWELL to 30% over the last 2 bars (CLUB/STAGE) |
| ATMOS | fog pre-fire scheduled so fog appears on DROP_HIT (T2+ or confirmed T1 timing) |

**Phase C - PREDROP_SUCK (last beat, or exactly the pre-drop CUT)**

| Role | Behavior |
|---|---|
| All | to ambient floor (or one held white beam from the center AIR fixture), within 1/16 beat |
| AIR | pre-position to DROP start positions (move in dark), set prism/gobo for drop |
| WARM / BLINDER | cut (tungsten decays naturally, which is fine) |
| PIXEL | 100% fill, then off on the suck |

Rules:
- At T0/T1 Phase C is only allowed reactively (a CUT event); predictive blackout is forbidden (Section 7.2).
- If the build does not end in a drop (fake build: next section is BREAKDOWN or another build), skip Phase C and transition with a "tease": half-intensity flash in ACC, then the next section's look.
- Escalation: build 2 is more intense than build 1 (longer strobe ramp, blinder swell enabled); the last build of the track uses the full toolset of the profile.

### 11.6 DROP

Intent: release, maximum impact, physical energy. Two parts: the hit and the drive.

**DROP_HIT (first downbeat, duration 1-2 beats)** - R3 action:

| Role | Behavior |
|---|---|
| AIR | appear at FAN_OUT (or the variant's position) at 100%, prism on, P2 or ACC |
| WASH | 100% P2 (or ACC white flash 1/4 beat then P2) |
| BACK | 100% |
| PIXEL | full-white flash (SNAP) then CENTER_OUT burst into the drive pattern |
| AMBIENT | jump to P2 |
| WARM | 100% then AFTERGLOW |
| BLINDER | BLINDER_HIT (budgeted, Section 14.3) |
| STROBE | HIT or BURST (e.g. 2-4 flashes, capped) |
| ATMOS | fog visible (pre-fired) |

DROP_HIT variants (rotated per drop for freshness): A "white flash + fan out", B "blackout-to-color snap without white", C "center-out pixel burst + beams up", D "strobe burst + blinders" (D only at E5 and if budget allows).

**DROP_DRIVE (sustain)**

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 80-100% | P2 with ACC on snare | STEP patterns every 1/2-1 bar (FAN_OUT / CROSS / SKY / CROWD) or fast FIGURE_8/BALLYHOO cyc 2-4, wave phase spread; narrow zoom; prism alternates every 4 bars | snare: ACC flash 1/8 beat (E5) |
| WASH | 70-100% | P2 (split P1/P2 L/R allowed) | static or slow color alternation per phrase | lead group for kick: depth 0.6-0.8, PULSE; snare: L/R alternation |
| BACK | 80% | P2 | CHASE ping-pong per beat | kick depth 0.5 |
| PIXEL | 80-100% | P2/ACC | CHASE 1/4-beat steps, ALTERNATE, or kick-synced segment hits | kick: segment hit; snare: full-segment ACC flash |
| AMBIENT | 60-70% | P2 | color shift between P2 hues every 8 bars | none |
| WARM | 40-60% | - | WARM_BUMP on kick within tungsten speed limit (else half notes / downbeats) | yes |
| BLINDER | 0 | | BLINDER_HIT on the first downbeat of each 8-bar phrase (budgeted) and on IMPACTs | |
| STROBE | 0 | | HIT on snare 2/4 at E5; RATE 1/16 (capped) for at most 1 bar at phrase ends | |
| ATMOS | haze raised to profile max | | | |

Cadence: small variation every 4 bars (step pattern swap, chase direction flip, prism toggle); big variation every 8 bars (color split swap, movement family change between STEP and continuous shapes).
Escalation: drop 2 adds at least one tool unused in drop 1 (blinders, strobe bursts, faster steps), and uses a different DROP_HIT variant; the final drop gets maximum allowed values and +10% white usage.
Half-time drops (dubstep, trap, some bass music): movement at half speed with heavy STEP hits; main accent on the snare at beat 3; WASH intensity follows the bass envelope (T3 bass stem, else low band) with 1/16-beat smoothing; wobbles may modulate PIXEL intensity or color within P2.

### 11.7 CHORUS (song chorus / refrain)

Intent: anthemic, collective, colorful, sing-along. Bigger and more open than the verse, less aggressive than a drop.

**CHORUS_HIT (first downbeat)**: R3 but lighter than DROP_HIT: ACC flash at 70% with AFTERGLOW over 2 beats on WASH/BACK, AIR snaps to FAN_OUT, color jumps to P2. No strobe burst unless genre profile allows (rock/metal: blinder hit).

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 80% | P2 (or P1/P2 alternating fixtures) | big FIGURE_8 / CIRCLE / BALLYHOO over AUDIENCE_SWEEP_ZONE and SKY, cyc 4-8, mirror; zoom medium-wide | none |
| WASH | 70-90% | P2, front fixtures may light the audience (sing-along light) | static or slow sweep over audience (washes) | kick depth 0.5; snare L/R alternation |
| BACK | 80% | P2/P1 split | static | kick depth 0.4 |
| PIXEL | 70% | P2 | WAVE or SPLIT_COLOR, sparkle on hats | hats: sparkle |
| AMBIENT | 60% | P2 | static | none |
| WARM | 60-80% | - | WARM_BUMP on downbeats | downbeats |
| FOCUS | 60% during lead vocal | warm white | DJ/performer | |
| BLINDER | 0 | | hit on chorus start only from chorus 2 (budgeted); sing-along moments: BLINDER at 30-50% on audience for the last 4 bars (STAGE/EVENT) | |
| STROBE | off; HIT on IMPACT only | | | |
| ATMOS | haze base+ | | | |

Escalation: chorus 1 = base; chorus 2 = + blinder hit at start, + snare accents on AIR; final chorus = + key-change response (palette shifted +30 degrees hue or brighter variant), + blinders every 4 bars, + full-room audience light; if a KEY_CHANGE event occurs, it gets its own IMPACT.
Sing-along detection (T3: vocals with drums dropped out, or operator): "SINGALONG" variant: drums gone -> rhythm layer off, audience lit warm (WASH/BLINDER 30-50%), AIR static in SKY; when the band returns, CHORUS_HIT.

### 11.8 GROOVE (sustained main section without song form)

Intent: hypnotic, driving, long-lasting; variation without constant climax. Typical in techno, house, minimal, long DJ grooves.

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 60-80% | P1 (+ACC) | unison or slow wave; TILT_SWEEP/PAN_SWEEP cyc 8-16; position STEP every 2-4 bars as variation | snare/clap: optional ACC flash (E4) |
| WASH | 50-70% | P1 | static | lead: kick depth 0.4-0.6 |
| BACK | 60% | P1 | static or slow chase | kick 0.3 |
| PIXEL | 60% | P1/ACC | CHASE/COMET; SPARKLE driven by hats | hats sparkle; percussion steps |
| AMBIENT | 40-50% | P1 | static | none |
| WARM | 30-40% | - | slow WARM_CHASE (1 step per beat or slower) | none |
| BLINDER | off (E4+: hit on 32-bar phrase starts, budgeted) | | | |
| STROBE | off; E4+: short RATE (capped) on phrase boundaries, max 1 bar | | | |
| ATMOS | haze base+ | | | |

Evolution engine: every 16 bars add or remove one layer or one tool, so a 64-bar groove has visible development (Section 13). Every 32-64 bars allow one "event" look (e.g. TECHNO_TUNNEL, STROBE_STORM within budget) if energy is E4+.

### 11.9 BREAKDOWN

Intent: space, emotion, breathing; maximum contrast to the drop.

| Role | Int | Color | Motion / effect | Rhythm |
|---|---|---|---|---|
| AIR | 30-50% | P3 or deep P1 (minor/sad: desaturated cool; euphoric: single warm color) | slow big sweeps cyc 16-32, wide zoom or gobo texture with slow rotation; SKY or WALLS | none |
| WASH | 20-40% | P1/P3 | BREATH over 2 bars | none (kick ignored if present at low level) |
| BACK | 40-60% | P3 | static silhouette on DJ (dramatic backlight) | none |
| PIXEL | 20-40% | P1/P3 | GRADIENT_ROLL or BREATH, slow SPARKLE texture | melodic onsets: soft SWELL (T3) |
| AMBIENT | 30% | P3 | slow drift | none |
| WARM | 30-50% | - | BREATH over 4 bars (very emotional with tungsten) | chord onsets: SWELL (T3) |
| FOCUS | 50-70% on vocal phrases | warm white | DJ/performer | VOCAL_IN SWELL |
| BLINDER | off; STAGE: BLINDER_GLOW 10-20% | | | |
| STROBE | off | | | |
| ATMOS | haze may rise (beam textures look best) | | | |

Exit to BUILD: the last 2 bars already start phase A (gathering). Exit to DROP without build: DROP_HIT.
Breakdown with piano/pads (T3 "other" stem): WASH and WARM intensity follow chord onsets with SWELL envelopes (smoothing 1 beat).

### 11.10 BRIDGE

Intent: a new perspective; it must look different from verse and chorus.

| Role | Behavior |
|---|---|
| Palette | switch to P3 (contrast slot) |
| AIR | new position family (e.g. from crowd to WALLS/SKY) and a movement shape not used elsewhere in the track; cyc 8-16 |
| WASH/BACK | 40-60%, reduced rhythm coupling (depth <= 0.3) |
| PIXEL | different effect family than verse/chorus |
| WARM | 40% glow |
| STROBE/BLINDER | off |

Exit: the return to the chorus after a bridge is one of the strongest moments of a song: CHORUS_HIT at escalation level of the final chorus.

### 11.11 SOLO (instrumental feature)

Intent: focus on the soloist or lead instrument.

| Role | Behavior |
|---|---|
| FOCUS / AIR | 1-2 spots narrow on DJ/performer (warm white or ACC), others dim to 30% |
| WASH/BACK | saturated P2 background at 50%, kick depth 0.3 |
| PIXEL | lead instrument (T3 "other" stem or mid-high band) drives a WAVE or COMET speed/intensity |
| WARM | rock: back-row tungsten bumps on drum hits |
| BLINDER | rock/metal: BLINDER_HIT on the solo climax (last bar) |
| STROBE | metal: capped RATE on double-kick passages (max 1 bar) |

### 11.12 OUTRO

Intent: wind down; hand over to the next track.

- Reverse progressive reveal: remove one layer per phrase (rhythm layer first, then AIR, then PIXEL).
- Palette returns to P1; movement decelerates (cyc doubles every phrase up to 32).
- Last 4 bars of the final track (playlist mode): fade to IDLE over 4 bars.
- In DJ mixes the outro look is subordinate to the transition logic (Section 17); the incoming track gradually takes over.
- Outros that end with a hard stop: CUT_BLACK on the stop, then IDLE after 1 bar.

### 11.13 Special situations

| Situation | Behavior |
|---|---|
| CUT (stop-time, pre-drop gap, sudden silence >= 1/2 beat inside music) | CUT_BLACK: all to ambient floor within 1/16 beat (or freeze one white beam); movers pre-position; on re-entry: IMPACT (or DROP_HIT if a drop follows) |
| Vocal-only passage (a cappella) | VOCAL_FOCUS: FOCUS 60-80% warm white, everything else 10-20% in P1, no movement, no rhythm layer |
| Fake drop / tease | no PREDROP_SUCK; half-intensity ACC flash; continue with actual next section |
| Track starts at full energy (DJ drops a track in its drop) | treat as DROP with DROP_HIT on the first confirmed downbeat (rule "never fire a late hit") |
| Long track with unknown structure (T0) | energy-band looks (Section 20.2) with the phrase variation engine |
| Beatless passage (clock confidence < 0.5) | free-running: BREATH, slow drift, no beat coupling |
| Live DJ FX | see Section 17.6 |


### 11.14 Spatial layer per section (layout level L1+)

Each section look gets a spatial layer from Section 9.10. At L0 the same intentions are rendered with order-based patterns.

| Section | Intensity field | Color field | Mover formation (L2+) | Extent (energy to extent) |
|---|---|---|---|---|
| SILENCE / IDLE | NOISE, very slow | GRADIENT P1/P3 along the room | static on WALLS/CEILING | room ambience only |
| INTRO | progressive reveal from the DJ outward (one radius step per phrase) | P1 only, slight GRADIENT front/back | SHARED_SHAPE slow on ceiling or static | near DJ, growing |
| VERSE | PLANE_WAVE slow (1 traverse per 2 bars), direction changes per phrase | P1, warm front / cool back GRADIENT | ZONE_SWEEP small, or static on FLOOR gobos | DJ + front |
| PRE_CHORUS | HEIGHT_RISE 0 -> 0.6 | GRADIENT P1 -> P2 moving from back to front | FAN closing | growing to dance floor |
| BUILD | RADIAL_WAVE IN driven by progress (outer emitters fade first) + HEIGHT_RISE 0 -> 1 | color collapse to one color from the outside in | CONVERGE above the dance floor, then FOLLOW_TARGET up to the ceiling | contracting to the center |
| PREDROP_SUCK | everything off except optional center | - | pre-position to the drop formation | none |
| DROP_HIT | RADIAL_WAVE OUT from the DJ (traverse 1/4-1/2 beat), DELAY_BY_DISTANCE on accents | P2 / ACC | FAN or CROSSFIRE snap | whole room |
| DROP_DRIVE | PLANE_WAVE quantized to beats, LEFT/RIGHT alternation from real x, frequency-to-height pulses | P2 with ACC accents, SPLIT swaps per 8 bars | STEP between FAN, CROSSFIRE, PARALLEL (SKY) | whole room |
| CHORUS | broad PLANE_WAVE or GRADIENT sway, audience ZONE_HIGHLIGHT on sing-along | GRADIENT P1/P2 left/right, swapping per phrase | ZONE_SWEEP over the audience zone, CROSSFIRE | whole room |
| GROOVE | PLANE_WAVE / PATH_CHASE hypnotic, direction per 16 bars | P1 + ACC | PARALLEL or slow SHARED_SHAPE | dance floor |
| BREAKDOWN | ROTARY_SWEEP (1 turn per 4-8 bars) or NOISE | P3 / deep P1 | SHARED_SHAPE large circle on ceiling or walls | back + walls |
| BRIDGE | new direction family (e.g. vertical instead of horizontal) | P3 | new formation not used before in the track | medium |
| SOLO | ZONE_HIGHLIGHT on DJ/performer | warm white focus, saturated background | CONVERGE on DJ | DJ + background |
| OUTRO | extent shrinks back toward the DJ per phrase | P1 | slow return to HOME/ceiling | shrinking |
| SPEECH / FIRST_DANCE / CAKE | ZONE_HIGHLIGHT on the focus point | warm | CONVERGE on the focus point | zone only |

---

## 12. Events and rhythm coupling

### 12.1 Lead groups

To avoid "everything flashes on everything", each rhythmic element has one lead role per section (plus optionally one secondary role at half depth).

| Element | INTRO | VERSE | PRE_CHORUS | BUILD | DROP | CHORUS | GROOVE | BREAKDOWN | BRIDGE |
|---|---|---|---|---|---|---|---|---|---|
| Kick | BACK | BACK | WASH | PIXEL (if kick present) | WASH (+BACK) | WASH (+BACK) | WASH | - | BACK (low) |
| Snare/clap | - | BACK (PUNCH +15%) | PIXEL | PIXEL/STROBE (roll subdivision) | AIR (ACC) + PIXEL | WASH L/R | AIR (E4) | - | - |
| Hats | - | PIXEL sparkle (E3) | PIXEL sparkle | - | PIXEL | PIXEL sparkle | PIXEL sparkle | PIXEL texture (low) | - |
| Bass | - | - | - | - | WASH (half-time/bass genres) | - | AMBIENT (subtle) | - | - |
| Vocal | FOCUS | FOCUS | FOCUS | - | - | FOCUS | - | FOCUS | FOCUS |
| Melody/chords (T3) | - | - | - | - | - | - | - | WASH/WARM SWELL | PIXEL |
| Impact | all accent | all accent | all accent | (end of build) | all accent | all accent | all accent | soft accent | all accent |

### 12.2 Accent density cap

Maximum number of accent-layer triggers per bar (pulses of the rhythm layer are not counted):

| Band | E0 | E1 | E2 | E3 | E4 | E5 |
|---|---|---|---|---|---|---|
| Accents per bar | 0 | 0 | 1 | 2 | 4 | 8 |

If more candidates exist, priority: IMPACT > DROP_HIT/CHORUS_HIT > SNARE on 2/4 > FILL hits > others.

### 12.3 Alternation patterns

Pulses and accents use a spatial pattern that rotates through the phrase variation engine:

| Pattern | Description |
|---|---|
| UNISON | all fixtures of the group together |
| ODD_EVEN | odd fixtures on beats 1/3, even on 2/4 |
| LEFT_RIGHT | left on 1/3, right on 2/4 (ping-pong) |
| SEQUENTIAL | chase in fixture order per sub-beat |
| CENTER_OUT | from center outward on each downbeat |
| RANDOM_NR | random fixture, no repeats until all used |

Rules: UNISON is reserved for strong moments (drops, hits); in verses and grooves prefer LEFT_RIGHT, ODD_EVEN or SEQUENTIAL. Rotate the pattern every 4 or 8 bars.

### 12.4 Fills, risers, impacts

| Event | Response |
|---|---|
| FILL (drum fill at phrase end) | follow the fill subdivision with a SEQUENTIAL chase across BACK/PIXEL (T3: exact tom/snare hits; T2: fill start beat from analysis -> chase speeds up until the downbeat; T0: onset density rising in the last beats of a phrase) then IMPACT on the next downbeat if a crash follows |
| RISER | R1: AIR tilt rising, intensity ramp, pixel fill (reversible, cancellable) |
| DOWNLIFTER | AIR tilt falling, intensity fading, colors cooling over the downlifter length |
| IMPACT (crash / big hit) | ACC flash 100% on AIR+WASH (PUNCH), BLINDER_HIT if budget and E4+, STROBE HIT if E4+ |
| PHRASE_START in E3+ | mini accent (PUNCH 30% on AIR or PIXEL) plus pattern variation (Section 13) |


### 12.5 Spatial rhythm mapping (layout level L1+)

| Element | Spatial rendering |
|---|---|
| Kick | LOW emitters (frequency to height); in drops additionally the lead group; at E5 a short RADIAL_WAVE OUT from the DJ per downbeat (traverse <= 1/4 beat, counts as a flash if large-area) |
| Snare / clap | MID emitters, alternating LEFT/RIGHT by real `x` (ping-pong); in choruses the alternation can follow mirror pairs |
| Hats | HIGH emitters and top pixel rows via SCATTER (density follows hat density and energy) |
| Bass envelope (bass genres) | intensity of LOW washes and floor-level fixtures |
| Vocal | FOCUS on the DJ/performer zone, warm front light |
| Fill | PLANE_WAVE that accelerates across the rig toward the side where the next phrase's first hit will appear (or CENTER_OUT) |
| Impact | RADIAL_WAVE OUT from the DJ, DELAY_BY_DISTANCE |
| Riser | HEIGHT_RISE following the riser progress |
| Downlifter | HEIGHT_RISE falling |

At layout level L1+, the alternation patterns of Section 12.3 use geometry: LEFT_RIGHT uses real `x`, ODD_EVEN becomes a spatial checkerboard (neighbors alternate), SEQUENTIAL becomes a PLANE_WAVE with one traverse per beat or bar, CENTER_OUT becomes a RADIAL_WAVE from the room's center line.

---

## 13. Phrasing and variation engine

### 13.1 Phrase grid

- Default phrase = 8 bars; 16-bar sections are recognized as two phrases; 4-bar phrases are allowed when the analysis or novelty detection indicates them.
- At T1+ the phrase grid is anchored to the first downbeat of the track (or to the first section boundary at T2+) and re-anchored at every analysis boundary.
- At T0 the grid is anchored at the first confident downbeat after a novelty peak and corrected when strong novelty peaks occur off-grid by more than 1 bar.

### 13.2 Phrase-level behavior

1. **Phrase start accent** (E3+): small PUNCH on the lead accent group; triggers the scheduled variation.
2. **Turnaround** (last bar of a phrase that is followed by the same section): optional speed doubling of chases on the last 2 beats, or the FILL response if a fill is detected.
3. **Section boundary anticipation** (T2+ only): the last phrase before a known bigger section gets a subtle lift (R1: +10% intensity, chase acceleration) so the change feels prepared.

### 13.3 Variation cadence

| Section | Small variation every | Big variation every |
|---|---|---|
| INTRO | 8 bars (new layer) | - |
| VERSE | 8 bars | 16 bars |
| PRE_CHORUS | 4 bars (ramp steps) | - |
| BUILD | 4 bars (acceleration steps) | - |
| DROP | 4 bars | 8 bars |
| CHORUS | 8 bars | 16 bars |
| GROOVE | 8 bars | 16-32 bars (evolution step) |
| BREAKDOWN | 8 bars | 16 bars |
| OUTRO | 8 bars (layer removal) | - |

### 13.4 Variation operators

Small: flip direction, mirror swap, change alternation pattern, change chase step length (x2 / x0.5), prism toggle, change sparkle density, change lead group's secondary.
Big: change movement family (continuous <-> STEP), change position family (CROWD <-> SKY <-> WALLS), swap color split (P1/P2 sides or roles), change pixel effect family, STILLNESS phrase (freeze movement for one phrase), change gobo.

Rules:
- Max one big operator per phrase, max two attributes changed at once.
- The identity of a section look (palette slot, look family) is preserved; only the big variation may change the movement family.
- The variation sequence is deterministic per track at T2+ (seeded), random-without-repeat at T0/T1.

---

## 14. Dramaturgy: track arc, set arc, budgets

### 14.1 Escalation levels within a track

Repeated sections get escalation levels L1 (first occurrence), L2 (later occurrences), L3 (last occurrence, if known at T2+; at T0/T1 L3 is never assumed).

| Level | Adds (relative to the section card) |
|---|---|
| L1 | card as written; peak tools at minimum (e.g. chorus 1: no blinder) |
| L2 | +1 tool (blinder hit or strobe hits), +10% intensity, faster variation cadence (x0.5 bars), different hit variant |
| L3 | all tools the profile allows, +10% white usage, audience light, longer strobe allowances within budget |

### 14.2 Night arc (optional, set level)

| Phase | Default definition | Effect |
|---|---|---|
| Warm-up | first 25% of planned set duration or first 45 min | energy ceiling E4, peak-tool budget x0.5, palettes favor warm/low-arousal |
| Peak | middle part | full budgets |
| Closing | last 15 min or operator-triggered | budgets x0.7, more WARM, more audience light for sing-alongs |

Default: off in HOME, soft in EVENT, on in CLUB/STAGE. The operator can trigger phases manually.

### 14.3 Peak tool budgets and cooldowns

| Tool | Cooldown | Budget (default, scaled by venue profile) |
|---|---|---|
| Strobe (continuous RATE/BURST) | - | max continuous duration and max seconds per minute per venue profile (Section 16) |
| BLINDER_HIT | 8 bars (except IMPACT pairs within one phrase) | per venue profile, e.g. 4 per minute |
| Fog burst | 60 s | max burst 3 s |
| Full-white look (all roles white) | 16 bars | <= 10% of runtime per 10 minutes |
| STROBE_STORM look | 32 bars | 1 per track |
| Audience sweep with AIR | 16 bars | - |
| DROP_HIT variant D | 2 drops | - |

**Budget pre-allocation (T2+)**: when a track is loaded, the Show Director reserves budget for the biggest moments first (final drop, last chorus, drop 2), then distributes the remainder. At T0/T1 a running budget is used with a reserve of 30% that is only released at E5.

### 14.4 Freshness memory

- Remember the last 3 tracks: palette, DROP_HIT variants used, signature looks (TECHNO_TUNNEL, STROBE_STORM...).
- Avoid the same palette in consecutive tracks (unless locked or Harmonic Color mode makes them related on purpose).
- Rotate hit variants and movement families across tracks.

### 14.5 Plan vs. react

- **T2+ (plan)**: at track load the Show Director builds a show plan: section list with look assignments, escalation levels, palette, hit variants, budget reservations, scheduled events (pre-positioning, fog pre-fire, PREDROP_SUCK, FILL chases, CUT_BLACK). The plan is deterministic per track and MAY be stored and edited (T4).
- **Live layer (react)**: executes the rhythm and accent layers from live events, applies the reality check (Section 5.3), DJ FX responses, and operator overrides.
- **T0/T1 (react only)**: the Show Director chooses looks from the inferred section/energy, with hysteresis and the confidence policy.

---

## 15. Genre profiles

Genre profiles are modifiers on top of the section playbook. They change parameters, palette preferences and a few signature behaviors; they never change the structural logic.

### 15.1 Families

| ID | Covers |
|---|---|
| HOUSE | house, deep/tech house, disco, nu-disco, funky/soulful house |
| TECHNO | techno, minimal, hard/industrial techno |
| TRANCE | trance, progressive, melodic techno/house |
| EDM | big room, electro house, future house, festival EDM |
| BASS | dubstep, riddim, trap-EDM, bass house (half-time drops) |
| DNB | drum and bass, jungle, breakbeat |
| HARD | hardstyle, hardcore, gabber |
| HIPHOP | hip-hop, rap, trap, drill |
| RNB_SOUL | R&B, soul, neo-soul, funk |
| POP | pop, dance-pop, K-pop, electropop |
| ROCK | rock, indie, punk, metal (METAL as sub-flag) |
| LATIN_AFRO | reggaeton, latin pop, dancehall, afrobeats, amapiano, reggae |
| PARTY | Schlager, oldies, disco-fox, apres-ski, party classics |
| BALLAD | ballads, acoustic, singer-songwriter, slow dance |
| AMBIENT | ambient, chill, lounge, downtempo, lo-fi |
| ORCHESTRAL | classical, orchestral, film score, free-tempo material |
| UNIVERSAL | unknown or mixed (default) |

### 15.2 Parameter multipliers

Multipliers apply to the section playbook values. `strobe` multiplies the venue strobe budget (never the safety cap). `max_hues` is per look. `cadence` multiplies variation intervals (2.0 = twice as long between variations). `warm` is the preference for WARM role usage and warm whites (0-1).

| Family | move speed | move size | pulse depth | accent density | strobe | max hues | white | cadence | haze | warm |
|---|---|---|---|---|---|---|---|---|---|---|
| HOUSE | 1.0 | 0.9 | 0.9 | 1.0 | 0.4 | 2 (disco 3) | 0.3 | 1.0 | 0.5 | 0.5 |
| TECHNO | 0.8 | 1.0 | 1.0 | 0.8 | 0.9 | 1 | 0.7 | 2.0 | 0.8 | 0.1 |
| TRANCE | 0.9 | 1.0 | 0.7 | 0.7 | 0.6 | 2 | 0.4 | 2.0 | 0.8 | 0.2 |
| EDM | 1.2 | 1.0 | 1.0 | 1.2 | 0.8 | 3 | 0.5 | 0.5 | 0.7 | 0.2 |
| BASS | 0.7 | 1.0 | 1.0 | 1.3 | 0.9 | 2 | 0.5 | 0.5 | 0.7 | 0.1 |
| DNB | 1.0 | 1.0 | 0.9 | 1.1 | 0.7 | 2 | 0.4 | 1.0 | 0.7 | 0.1 |
| HARD | 1.2 | 1.0 | 1.2 | 1.2 | 0.9 | 2 | 0.6 | 0.5 | 0.8 | 0.1 |
| HIPHOP | 0.6 | 0.8 | 1.0 | 1.0 | 0.5 | 2 | 0.3 | 1.0 | 0.4 | 0.6 |
| RNB_SOUL | 0.6 | 0.7 | 0.6 | 0.6 | 0.1 | 2 | 0.2 | 1.0 | 0.3 | 0.8 |
| POP | 1.0 | 0.9 | 0.9 | 1.0 | 0.5 | 3 | 0.4 | 1.0 | 0.5 | 0.4 |
| ROCK | 0.9 (metal 1.2) | 1.0 | 1.0 | 1.2 | 0.6 (metal 0.9) | 2 | 0.7 | 1.0 | 0.6 | 0.8 |
| LATIN_AFRO | 1.0 | 0.9 | 0.9 | 0.9 | 0.3 | 3 | 0.3 | 1.0 | 0.4 | 0.6 |
| PARTY | 1.0 | 1.0 | 1.0 | 0.8 | 0.3 | 4 | 0.3 | 1.0 | 0.3 | 0.6 |
| BALLAD | 0.3 | 0.6 | 0.1 | 0.2 | 0.0 | 2 | 0.2 | 2.0 | 0.4 | 0.9 |
| AMBIENT | 0.3 | 0.7 | 0.2 | 0.2 | 0.0 | 2 | 0.1 | 2.0 | 0.5 | 0.5 |
| ORCHESTRAL | 0.4 | 0.8 | 0.0 | 0.3 | 0.0 | 2 | 0.3 | 2.0 | 0.5 | 0.6 |
| UNIVERSAL | 0.8 | 0.8 | 0.8 | 0.8 | 0.4 | 2 | 0.4 | 1.0 | 0.5 | 0.4 |

### 15.3 Signatures per family

| Family | Preferred palettes | Rhythm specifics | Signature behavior | Avoid |
|---|---|---|---|---|
| HOUSE | SUNSET, UV_NIGHT, CANDY, GOLDEN_HOUR, RAINBOW_PARTY (disco) | hats and percussion drive PIXEL SPARKLE; claps on 2/4 as WASH L/R | warm grooves, disco sparkle (pixel sparkle + rotating gobos), filter-sweep responses | permanent strobing |
| TECHNO | RED_MONO, PURE_WHITE, ICE_BLUE, UV_NIGHT | kick is everything: unison pulses; long phrases (16-32) | monochrome, unison beams, TECHNO_TUNNEL, darkness as a tool, long STROBE passages within caps | color variety, sing-along light, rainbow |
| TRANCE | ICE_BLUE, DEEP_OCEAN, SUNSET, MIDNIGHT_ROSE | rolling bass: soft pulses; snare rolls in builds | long emotional breakdowns, big SKY beams, euphoric color opening at drop | hectic steps in breakdowns |
| EDM | NEON_CLASH, ACID, CANDY, INFERNO | full build-drop grammar | maximal builds, blinders and fog on drops, fast STEP patterns | subtlety in drops |
| BASS | ACID, INFERNO, NEON_CLASH, UV_NIGHT | half-time: snare on 3; bass envelope drives WASH | heavy STEP hits, wobble-driven intensity/color modulation | fast smooth movement in drops |
| DNB | ACID, ICE_BLUE, INFERNO, NEON_CLASH | feel tempo half (~87); snare on 2/4 of half-time; fast hats -> PIXEL | rolling energy, fast pixel chases with half-time movers | movers at full 174 BPM speed |
| HARD | INFERNO, RED_MONO, NEON_CLASH | kick is the lead melody: deep pulses with slightly longer decay (reverse-bass kicks) | anthemic breaks with SKY beams; very hard drop hits | pastel colors |
| HIPHOP | ROYAL, GOLDEN_HOUR, UV_NIGHT, INFERNO (aggressive trap), MIDNIGHT_ROSE (R&B-ish) | accents on 808/kick and snare; hats rolls -> PIXEL; beat stops and punchlines = CUT/IMPACT | bounce movement on 2/4, strong silhouettes, hits on stops | constant fast movement, strobe on every snare |
| RNB_SOUL | GOLDEN_HOUR, ROYAL, MIDNIGHT_ROSE, SUNSET | soft pulses; funk: snappy accents on syncopations | warm, sensual, FOCUS on vocals, tungsten glow | strobe, cold whites |
| POP | CANDY, SUNSET, NEON_CLASH, TROPICAL | clear song form; claps -> WASH accents | big colorful choruses, sing-along audience light, clear verse/chorus contrast | dark monochrome |
| ROCK | INFERNO, PURE_WHITE, ICE_BLUE, GOLDEN_HOUR | drum hits (kick/snare/crash) drive WARM and BLINDER; stops and accents follow the band | stark white beams, blinders on big hits, backlight, SOLO spot, metal: capped strobe on double kicks | pastel, slow hypnotic grooves |
| LATIN_AFRO | TROPICAL, SUNSET, FOREST (reggae), CANDY | accents follow the detected snare/rim pattern (dembow, afro grooves) rather than straight 2/4; reggae: offbeat skank -> offbeat accents | warm, swaying movement (PAN_SWEEP mirror), festive colors | hard techno-style strobes |
| PARTY | RAINBOW_PARTY, CANDY, SUNSET, GOLDEN_HOUR | simple four-on-the-floor; claps -> full-room bumps | bright, friendly, sing-along choruses with audience light, rainbow color per phrase (not per beat) | darkness, aggressive strobe, long blackouts |
| BALLAD | GOLDEN_HOUR, MIDNIGHT_ROSE, DEEP_OCEAN, SUNSET | almost no beat coupling | tungsten breathing, gobo textures, FOCUS on vocals, slow color fades (4-8 bars) | strobe, fast movement, white flashes |
| AMBIENT | DEEP_OCEAN, FOREST, GOLDEN_HOUR, ICE_BLUE | none or very soft | slow gradients, very long fades | anything sudden |
| ORCHESTRAL | per mood | no beat coupling (rubato); intensity follows loudness with 1-2 s smoothing | crescendo = slow swell, climax = warm full light | grid-based effects |

### 15.4 Genre detection fallback (T0/T1)

| Observation | Family guess (confidence) |
|---|---|
| 118-135 BPM, steady four-on-the-floor kick, dark/sparse spectrum, few vocals | TECHNO (0.5) |
| 118-135 BPM, four-on-the-floor, brighter, harmonic, vocals | HOUSE (0.5) |
| 125-130 BPM with long builds and big energy jumps | EDM (0.4) |
| 136-150 BPM four-on-the-floor, long breakdowns | TRANCE (0.4); with distorted dominant kick >= 145 BPM: HARD (0.5) |
| ~140 BPM with half-time snare on beat 3 | BASS (0.5) |
| 160-180 BPM with breakbeat snare pattern | DNB (0.6) |
| 60-100 BPM (or 130-160 with half-time feel), strong sub-bass hits, sparse kick, dense hats | HIPHOP (0.5) |
| 88-105 BPM with syncopated dembow-like pattern | LATIN_AFRO (0.4) |
| no stable beat, high harmonic content, low energy | BALLAD / AMBIENT / ORCHESTRAL by energy (0.4) |
| otherwise | UNIVERSAL |

Profile blending: `value = universal + confidence x (family - universal)`. At T2+ the library genre and analysis mood add evidence; at T4 tags and user settings dominate.

---

## 16. Venue profiles

| Parameter | HOME (party room) | EVENT (mobile: weddings, birthdays, company events) | CLUB / BAR | STAGE / FESTIVAL |
|---|---|---|---|---|
| Max intensity (grand limit) | 70% | 90% | 100% | 100% |
| Large-area flash cap | 3 Hz (fixed) | 3 Hz (fixed) | 3 Hz default; expert unlock up to 10 Hz | 3 Hz default; expert unlock up to 10 Hz |
| Max continuous strobe | 2 s | 2 s | 4 s | 6 s |
| Strobe seconds per minute | 4 | 6 | 10 | 15 |
| Blinders | off by default (opt-in, 50% max) | max 50%, max 2 hits per minute | max 4 hits per minute | max 6 hits per minute |
| Narrow beams at audience eye level | forbidden | forbidden | forbidden (above head height only) | per installer no-go zones |
| Audience sweeps (AIR) | wide zoom, low intensity only | wide zoom, <= 50% | allowed above heads | allowed |
| Haze base level | off/low | low | medium | medium-high |
| Fog bursts | off | off by default | on | on |
| Ambient floor | 0-5% | 5% | 5% | 5% |
| Max blackout duration | 4 s | 2 s | 4 s | 4 s |
| Movement size limit | 60% | 80% | 100% | 100% |
| Night arc | off | soft | on | on |
| Peak tool budget factor | 0.5 | 0.7 | 1.0 | 1.2 |
| Moments presets visible | basic | all (wedding set) | basic | basic + stage |

Rationale for EVENT: mixed audiences (children, elderly people, guests not used to club lighting) and the importance of speeches and special moments; color and movement carry the show, not aggression.

---

## 17. DJ mix and transitions

### 17.1 Lighting master and rhythm master

Each playing deck gets an audibility weight:

`w_d = playing x channel_fader x crossfader_gain x (0.5 + 0.5 x eq_low_gain)`

(use 1.0 for any factor that is not available; if no mixer state is available, estimate audibility by correlating each deck's analysis with the live master audio, or fall back to the player's master/on-air flags).

- **Lighting master** = deck with the highest weight. Switch only if another deck exceeds the current master by 0.15 for at least 1 beat; the switch is quantized to the next downbeat (Q2).
- **Rhythm master** = deck with the highest `w_d x low_presence_d` (the deck whose kick/bass is actually audible). Beat events (kick, snare pulses) come only from the rhythm master to avoid double triggering. If both decks are beat-synced, their grids are shared.
- Structural events (DROP_HIT, CUT, IMPACT) are accepted from any deck with weight >= 0.5.
- Decks being cued in headphones (fader down) never trigger anything.

### 17.2 Transition types

| Type | Detection | Light behavior |
|---|---|---|
| BLEND (long mix, >= 8 bars overlap) | both decks audible for > 2 bars | Base look crossfade over the overlap. Preferred visual: **split blend**: a SPLIT field (Section 9.10.2) whose boundary plane moves across the room with the mix progress (outgoing look on one side, incoming on the other; direction left-to-right by default, or front-to-back when the incoming track is the bigger one). Without layout data the boundary moves along the fixture order. Alternative: palette interpolation via desaturated midpoint. Movement continues from the outgoing look, re-timed to the shared clock; the incoming look's movement family takes over at the bass swap or at 50% progress. |
| BASS_SWAP | low EQ swapped between decks within <= 1 bar | at the swap downbeat: rhythm master switches, palette P1 of the incoming track takes WASH/BACK within 1 bar; PUNCH accent if the incoming energy is higher |
| CUT (quick mix, < 2 bars) | fader/crossfader cut | hard switch on the downbeat; IMPACT accent if the incoming energy >= outgoing |
| DROP_SWAP | incoming deck reaches DROP/CHORUS while outgoing still plays | treat as the incoming track's DROP_HIT (full rules), outgoing look is discarded |
| ECHO_OUT / FADE_OUT | outgoing fades with echo, incoming starts later | AFTERGLOW trails on outgoing look, then INTRO of incoming |
| BRAKE / SPIN_BACK | sudden tempo collapse on outgoing deck | movement slows and tilts down over the brake time, intensity fades; then the incoming look on its first downbeat |
| SLAM / DOUBLE DROP | two drops aligned | one DROP_HIT (no doubling), escalation level +1 |

### 17.3 Section and energy during overlaps

- Show section = lighting master's section, except when the other deck emits a higher-priority structural event (DROP_HIT, CUT, IMPACT) with weight >= 0.5.
- Show energy = `max(e_d x w_d) + 0.25 x (sum of other e_d x w_d)`, clamped to 1.
- Escalation counters (chorus 1/2/final) are per track; the incoming track starts at L1.
- Palette: each track keeps its own palette; the transition defines how they meet (17.2). Harmonic Color mode makes key-compatible blends naturally smooth.

### 17.4 Playlist mode (no overlap)

- Track end -> OUTRO rules -> if a gap of >= 1.5 s follows: IDLE.
- Next track starts -> INTRO rules (with crossfade from IDLE over 1 bar).
- T2+: the next track's palette and plan are prepared during the outro so the change can happen on the first downbeat.
- Automatic crossfades by a player (automix) are handled as BLEND with the player's crossfade progress.

### 17.5 Tempo changes

- Pitch/tempo changes are followed continuously (cycles are in beats).
- Tempo jumps (> 8% within 1 bar, outside a transition) count as a structural boundary candidate.

### 17.6 DJ FX responses (from mixer state if available, else inferred from audio)

| DJ action | Light response |
|---|---|
| High-pass filter sweep up (bass removed) | treat as tension: WASH -30%, AIR tilt rising, PIXEL FILL_PROGRESS follows filter amount; when the filter opens with an energy jump: IMPACT |
| Low-pass filter sweep down | "underwater": desaturate and darken, slow movement, cooler palette variant; opening = brighten back |
| Echo / delay out | AFTERGLOW envelopes lengthen, chases leave trails, then fade |
| Loop roll / beat repeat with shrinking loop length | PIXEL STUTTER (and AIR unison flashes if under cap) at the loop length; release on loop exit with PUNCH |
| Long loop (DJ extends a section) | timeline position stalls: the plan does not advance; the variation engine keeps varying |
| Brake / spin back | see BRAKE_SPIN_BACK in 17.2 |
| EQ low kill | like a mini breakdown (kick pulses off, WASH -30%); low back: PUNCH accent |
| Reverb / wash-out FX | soften envelopes, widen zoom |
| Scratching | ignore position jitter; no events from scratch noise; keep base look |

---

## 18. Manual overrides and moments

### 18.1 Controls

| Control | Type | Effect | Quantization | Max duration / notes |
|---|---|---|---|---|
| GRAND_MASTER | continuous 0-100% | scales all intensities | immediate | - |
| BLACKOUT | momentary or latch | all fixtures to 0 (ambient floor configurable) | Q0 | latch stays until released; the ambient floor is kept unless "full blackout" is configured |
| HOUSE_LIGHTS | latch | full neutral white (4000 K) on WASH/AMBIENT, movers to HOME at 0, all effects off | Q0 | for emergencies, cleanup |
| STROBE | momentary | STROBE role (optionally all LEDs) at tempo-synced rate (default 1/8, capped) | Q1 (configurable immediate) | max 4 s per press, then forced pause |
| BLINDER | momentary | BLINDER role 100% while held, AFTERGLOW on release | Q1 | max 2 s |
| FOG | momentary | fog while held | immediate | max 3 s |
| COLOR_LOCK | latch + palette | locks the palette for the current track or until released; auto continues | Q2 | - |
| HOLD_LOOK | latch | freezes the current base look (no section changes); rhythm layer continues | immediate | - |
| ENERGY_BIAS | -2..+2 steps | shifts the effective energy band | immediate (smoothed 1 bar) | - |
| EXCITEMENT | 0-100% (default 50%) | scales accent density, movement speed, strobe budget, variation cadence | immediate | - |
| FORCE_BUILD | trigger + length (4/8/16 bars) | runs the BUILD playbook ending at the bar boundary | Q2 | ends with ARMED_DROP |
| ARM_DROP | trigger | the next downbeat (or next phrase start, configurable) becomes a DROP_HIT | Q2/Q3 | cancelable |
| NEXT_VARIATION | trigger | forces a small (tap) or big (hold) variation | Q2 | - |
| TAP_TEMPO / RESYNC / NUDGE | trigger | sets or corrects the clock at T0 | - | - |
| DJ_SPOT | latch | FOCUS + 1-2 AIR spots to DJ position in warm white | Q2 | - |
| MOVEMENT_FREEZE / MOVEMENT_SIZE | latch / continuous | stops movement / scales size | Q2 | - |
| SAFE_MODE | latch | strobe cap 3 Hz, no blinders, no audience beams, no fog | immediate | - |
| GENRE_OVERRIDE | select | forces a genre family profile | Q3 | - |
| VENUE_PROFILE | select | switches venue profile | Q4 | - |
| AUTO | on/off | off = only manual looks/scenes remain (base look frozen) | - | - |
| MOMENT | select (18.3) | runs a moment preset | Q2 | until released or preset end |

### 18.2 Priority and release

Priority (highest first): SAFETY LIMITER > HOUSE_LIGHTS > BLACKOUT > GRAND_MASTER > momentary FX (STROBE, BLINDER, FOG) > MOMENT > locks (COLOR_LOCK, HOLD_LOOK, MOVEMENT_FREEZE) > forced events (FORCE_BUILD, ARM_DROP) > bias controls (ENERGY_BIAS, EXCITEMENT) > automatic show.

On release, the system returns to the **current** automatic state (not the state from before the override) with a crossfade of 1 bar (base look) and immediate resumption of the rhythm layer on the next beat.

Manual peak tools (STROBE, BLINDER, FOG) consume the same budgets as automatic ones, so the automatic show adapts (it will hold back afterwards).

### 18.3 Moment presets

| Moment | Look |
|---|---|
| SPEECH | FOCUS 70% warm white (3200 K) on DJ/stage, WASH 30% P1 static, AMBIENT 30%, no movement, no rhythm layer, no strobe/blinder/fog; music in background is ignored |
| FIRST_DANCE | 2 AIR spots softly on the dance floor center (gobo texture, slow rotation), WASH 20% soft rose/gold (GOLDEN_HOUR or MIDNIGHT_ROSE), WARM 40% BREATH, PIXEL slow gradient, haze low; no strobe/blinder/fog; follows ballad rules |
| ENTRANCE | FORCE_BUILD-like countdown over 4/8 bars (or operator length) ending in a CHORUS_HIT with AIR fanning onto the entrance door position (installer preset), then automatic show |
| CAKE / SURPRISE | dim to 20% warm, FOCUS on cake position preset, PIXEL sparkle, then party look on release |
| COUNTDOWN (e.g. New Year) | PIXEL FILL_PROGRESS or segment countdown over 10 s (or operator length), AIR gathering to SKY, WARM ramp; at zero: biggest DROP_HIT variant the profile allows (blinders, fog, strobe burst within caps) and RAINBOW_PARTY or P2 celebration look for 32 bars |
| LAST_SONG | escalation L3 for the whole track, audience light on choruses |
| SLOW_SONG | forces BALLAD profile until track end |

### 18.4 Per-track annotations (T4)

Users can annotate tracks (in a library field or via cue names/comments). Annotations override analysis:

| Annotation | Meaning |
|---|---|
| cue named DROP / BUILD / BREAK / CHORUS / VERSE / OUTRO | section start at that cue |
| cue named HIT / CUT | IMPACT or CUT at that point |
| NOSTROBE / NOBLINDER / NOFOG | disables the tool for this track |
| PALETTE:<id> | fixed palette |
| GENRE:<family> | fixed genre profile |
| ENERGY:+1 / -1 | bias for this track |
| MOMENT:<id> | auto-run a moment when the track starts (e.g. FIRST_DANCE) |

---

## 19. Safety and comfort

### 19.1 Flash definition and caps

- A **flash** is a pair of opposing intensity changes (up then down, or down then up) of at least 50% of the group's maximum, on a **large-area group**.
- **Large-area group**: any STROBE or BLINDER fixture; or any set of fixtures changing together that represents >= 25% of the rig's total light output or of the audience's field of view (e.g. all pixel bars flashing in unison, all washes pulsing at depth >= 0.5).
- **Small-area effects** (single-segment sparkles, chases where < 25% of the output changes at any time) do not count as flashes.
- **Cap**: large-area flashes MUST NOT exceed **3 per second** in any 1-second window by default (the same threshold used by WCAG 2.3.1 "three flashes" and UK broadcast rules).
- **Saturated red flashes** (and alternations of saturated red with other saturated colors) are capped at 3 per second in every profile, including expert unlock.
- **Expert unlock** (CLUB/STAGE only, explicit operator action, persistent warning in the UI): cap may be raised up to **10 Hz**. The value MUST NOT be configurable above 10 Hz. Rationale: flash rates between 10 and 25 per second are the most likely to trigger seizures in photosensitive people, and rates from about 3 per second can already trigger seizures for some.
- Kick pulses at depth >= 0.5 on large-area groups are flashes: above the cap (e.g. very high BPM or 1/8-note pulses), reduce to every second beat or switch to ALTERNATE patterns so the large-area rate stays under the cap.
- Rate selection always picks the largest musical note value that is under the cap (Section 9.6).

### 19.2 Duration limits

- Continuous strobe (RATE/BURST) per venue profile (Section 16); after the maximum, a pause of at least the same length is mandatory.
- Strobe seconds per minute per venue profile.
- Momentary overrides have hard maximum durations (Section 18.1) to protect against stuck buttons.

### 19.3 Beam and glare safety

- **No-go volumes** are defined in the room model (Section 8.3.3): by default the eye-level band above the dance floor and audience area, and the DJ's head area. At layout level L3 they are checked geometrically for every beam along its whole trajectory. At L0-L2 (no calibrated geometry) the installer defines pan/tilt no-go ranges per mover, and as a fallback narrow beams mounted below the top of the eye-level band are only allowed to point upward (at least 10 degrees above horizontal), while beams mounted above it must not point down into the audience area.
- Narrow beams (MOVER_BEAM, spots at narrow zoom) MUST NOT enter no-go zones at intensity > 0. If a movement shape would cross one, the shape is clipped or the fixture dims while crossing.
- Audience sweeps with narrow beams: dwell time on any audience point <= 1 beat; HOME/EVENT: only wide zoom and reduced intensity (Section 16).
- Blinders follow venue limits; in HOME they are off by default.

### 19.4 Darkness and orientation

- Ambient floor per venue profile; total darkness outside overrides <= `max_blackout_s`.
- Emergency/exit lighting is never controlled by this system and must not be connected to it.

### 19.5 Atmosphere

- Haze and fog never exceed the venue limits; fog is disabled while SPEECH or FIRST_DANCE moments run (unless forced by the operator).
- No fog in HOME by default (smoke detectors, small rooms).

### 19.6 Tungsten and electrical considerations

- Preheat (Section 8.5) reduces inrush current and thermal shock.
- No strobing or high-rate chasing of tungsten loads.

### 19.7 Fail-safe behavior

| Failure | Behavior |
|---|---|
| Audio lost and no player state for > 2 s | fade to IDLE over 1 bar (or 2 s) |
| Clock lost / invalid | free-running mode (BREATH, slow drift), no beat coupling |
| Analysis data inconsistent with live audio | live audio wins (Section 5.3) |
| Show logic stalls (no new decisions) | cut strobe, blinder, fog within 0.5 s; fade to PUNT look within 2 s |
| Any momentary FX held beyond its max | auto-release |

**PUNT look** (neutral emergency look): WASH 50% warm white, AMBIENT 40% P1, movers static at HOME at 30% wide, no effects. Never black, nothing moving.

### 19.8 Camera friendliness (optional)

- Optional "camera mode" for streamed/filmed events: prefer high LED PWM settings in fixture configuration, reduce blinder maximum by about 10%, avoid flicker-prone low dimmer levels on LEDs for long periods.

---

## 20. Behavior per information tier (summary)

### 20.1 Capability matrix

| Capability | T0 blind live | T1 live + clock | T2 pre-analyzed | T3 deep analysis | T4 enriched |
|---|---|---|---|---|---|
| Beat-synced effects | predicted beats, fade out when confidence < 0.5 | exact | exact | exact | exact |
| Phrase alignment | estimated grid | exact bar counting, 8-bar default | analysis boundaries | analysis boundaries | user-corrected |
| Section looks | energy-band looks (20.2) | energy-band looks snapped to phrases | full playbook | full playbook, genre-aware labels | annotations win |
| Build handling | phase A only (R1), phase B on confirmed riser/roll | phase A/B with phrase-end prediction | full A/B/C with exact progress | full, with riser and roll timing | as T3 |
| PREDROP_SUCK | only reactive on CUT | only reactive on CUT | scheduled | scheduled (exact gap) | as T3 |
| Drop hit | next-downbeat rule after confirmation | confirmation + downbeat/phrase alignment | scheduled on boundary | scheduled on exact detected drop | annotated |
| Fog burst | CLUB/STAGE only, first downbeat after confirmed drop | if bars_to_boundary known | pre-fired | pre-fired | as T3 |
| Fills | onset-density heuristic | same, phrase-end only | analysis fill flags | drum stem hits | as T3 |
| Escalation | L1/L2 by counting peaks | same | L1/L2/L3 (last occurrence known) | same | same |
| Palette | arousal-based, valence 0.5 | same | + key/mode, library bank hint | + classifiers | + tags, locks |
| Vocal focus | coarse | coarse | coarse | vocal stem | as T3 |
| Genre profile | fallback detection, blended with UNIVERSAL | same | + library mood hint | classifier | tags/user |
| Variation | random without repeat | random without repeat | deterministic per track | deterministic | stored and editable plan |
| Budget planning | running budget with 30% reserve | same | pre-allocated | pre-allocated | pre-allocated |
| Spatial effects | driven by live energy/onsets; shockwave only after confirmed drop (next downbeat) | phrase-aligned fields | planned spatial moments (implosion, shockwave, formations) | + per-stem frequency-to-height | as T3 |

### 20.2 Energy-band looks for T0/T1 (no section labels)

| Condition | Look used |
|---|---|
| silence | IDLE |
| E0-E1 and low_presence < 0.3 | BREAKDOWN look |
| E1 at track start | INTRO look (progressive reveal) |
| E2 | VERSE look |
| E3 | GROOVE look (VERSE L2 if vocals dominate) |
| E4 | CHORUS look if vocal presence high, otherwise DROP_DRIVE at reduced values (pulse depth x0.8, no blinders) |
| E5 | DROP_DRIVE |
| rising trend >= 4 bars, brightness rising, low_presence falling | BUILD phase A (R1 only) |
| riser or snare roll confirmed (confidence >= 0.6) | BUILD phase B (without predictive PREDROP_SUCK) |
| CUT event | CUT_BLACK |
| low_presence jumps from < 0.3 to > 0.6 with energy jump >= 0.2 | DROP (DROP_HIT on the next downbeat unless confirmed within 1/4 beat) |
| low_presence absent >= 2 bars and energy falling | BREAKDOWN |


### 20.3 Behavior per layout level

| Capability | L0 none | L1 2D | L2 3D | L3 calibrated |
|---|---|---|---|---|
| Chases, alternations | fixture order | real left/right/front/back | + height | + verified pixel order |
| Field effects (9.10) | along pseudo-positions | in the floor plane, height by class | full 3D, footprint sampling | exact propagation timing |
| Frequency to height | by role (AMBIENT/WASH = low, AIR = high) | by height class | by real height | by real height |
| Energy to extent | by role order (BACK first, AMBIENT last) | by distance from DJ in the plane | 3D distance | 3D distance |
| Mover aiming | presets | presets | world-space formations and shared shapes | + computed focus (Hero Spot), aim-checked |
| Beam safety | installer pan/tilt no-go ranges + upward-only fallback | same | same + geometric pre-check | geometric check along trajectories |

---

## 21. Additional looks

### 21.1 TECHNO_TUNNEL (signature look for TECHNO / HARD, E4+ grooves)

| Role | Behavior |
|---|---|
| AIR | all beams unison, narrow, aimed in a converging "tunnel" toward a point above the dance floor (FAN_IN), slow TILT_SWEEP cyc 16, single color (P1) or white |
| WASH | 30% P1, kick depth 0.8 UNISON |
| BACK | off or 20% |
| PIXEL | SEQUENTIAL chase front-to-back on kicks (depth effect) |
| AMBIENT | off or 10% (darkness is the point) |
| STROBE | short capped RATE on phrase starts (1 bar max) |
| ATMOS | haze high |
| Duration | 8-16 bars, then return to GROOVE |

### 21.2 STROBE_STORM (peak moment, E5, budgeted: max 1 per track, cooldown 32 bars)

| Role | Behavior |
|---|---|
| STROBE | RATE at the highest allowed note value under the cap, up to the profile's max continuous duration |
| AIR | STEP every beat between SKY and CROSS, white |
| WASH / BACK | off between flashes (strobe is the light) |
| PIXEL | SEGMENT_STROBE synced to the strobe |
| Exit | IMPACT or DROP_DRIVE on the next downbeat |

### 21.3 LIGHTNING (dark breakdowns, rock/metal intros, thunder sounds)

Random single STROBE/ACC flashes at irregular intervals (min interval = 1 / cap, typically 1-4 per bar), everything else at 10-20% deep blue/violet.

### 21.4 SINGALONG

Drums gone, vocals or crowd singing: rhythm layer off, WASH/BLINDER 30-50% warm on the audience, AIR static in SKY at 50%, PIXEL slow WAVE, FOCUS 60%. Exit: CHORUS_HIT when drums return.

### 21.5 VOCAL_FOCUS

FOCUS 60-80% warm white on DJ/performer, all other roles 10-20% in P1, no movement, no rhythm layer.

### 21.6 RETRO_DISCO (HOUSE disco / PARTY)

AIR spots with rotating gobos (mirror-ball feeling) cyc 16, PIXEL SPARKLE density by hats, WASH RAINBOW_PARTY rotating hue per phrase, WARM festoon WARM_CHASE 1 step per beat, kick pulses depth 0.4.

### 21.7 CELEBRATION (after COUNTDOWN, birthdays, big moments)

32 bars of P2/RAINBOW_PARTY: AIR BALLYHOO cyc 4, PIXEL CENTER_OUT bursts on downbeats, WARM 80% bumps, BLINDER hit on the first downbeat (budgeted), fog (if allowed) on the first downbeat.

### 21.8 TEASE

Half-intensity ACC flash (PUNCH) without blackout; used for fake drops and short teasers.

### 21.9 PUNT, IDLE, HOUSE_LIGHTS, PREDROP_SUCK, CUT_BLACK

Defined in Sections 19.7, 11.1, 18.1, 11.5 and 11.13.

---

## 22. Default parameters (all configurable)

| Parameter | Default | Range | Ref |
|---|---|---|---|
| beats_per_bar | 4 | 3-7 | 4.1 |
| phrase_len_bars | 8 | 4, 8, 16 | 13.1 |
| section_min_bars | 4 | 1-16 | 7.2 |
| feel_tempo_fold_high | 150 BPM | 130-170 | 4.2 |
| feel_tempo_fold_low | 80 BPM | 60-95 | 4.2 |
| energy_attack | 1 beat | 1/4-4 beats | 6.3 |
| energy_release | 4 beats | 1-16 beats | 6.3 |
| energy_norm_window | 60 s | 20-300 s | 6.3 |
| band_up_hold | 2 beats | 0-8 beats | 10 |
| band_down_hold | 1 bar | 0-4 bars | 10 |
| silence_threshold_time | 1.5 s | 0.5-5 s | 11.1 |
| cut_min_length | 1/2 beat | 1/4-2 beats | 6.4 |
| confidence_R1 / R2 / R3 | 0.3 / 0.6 / 0.85 | 0-1 | 7.1 |
| late_hit_tolerance | 1/4 beat | 0-1/2 beat | 7.2 |
| pulse_decay (PULSE) | 1/4 beat, 80-300 ms | 1/16-1 beat | 4.4 |
| tungsten_preheat | 7% | 0-15% | 8.5 |
| tungsten_beat_bump_max_bpm | 110 | 80-140 | 8.5 |
| tungsten_latency | 200 ms | 50-500 ms | 8.5 |
| smart_bulb_latency | 300 ms | 100-1000 ms | 8.5 |
| fogger_latency | 1.0 s | 0.2-3 s | 9.8 |
| fog_cooldown | 60 s | 10-600 s | 14.3 |
| fog_max_burst | 3 s | 0.5-10 s | 14.3 |
| blinder_cooldown | 8 bars | 1-32 bars | 14.3 |
| full_white_budget | 10% per 10 min | 0-30% | 14.3 |
| flash_cap | 3 Hz | 1-3 Hz (expert: up to 10 Hz) | 19.1 |
| red_flash_cap | 3 Hz | 1-3 Hz | 19.1 |
| large_area_threshold | 25% of output | 10-50% | 19.1 |
| max_blackout_s | per venue (4 s) | 0-10 s | 9.9, 16 |
| ambient_floor | per venue (5%) | 0-20% | 9.1, 16 |
| master_switch_margin | 0.15 | 0.05-0.5 | 17.1 |
| master_switch_hold | 1 beat | 0-4 beats | 17.1 |
| palette_weights (mood / genre / variety) | 0.6 / 0.3 / 0.1 | 0-1 | 9.2.3 |
| freshness_memory_tracks | 3 | 0-10 | 14.4 |
| t0_budget_reserve | 30% | 0-60% | 14.3 |
| excitement | 50% | 0-100% | 18.1 |
| strobe_override_max | 4 s | 1-8 s | 18.1 |
| blinder_override_max | 2 s | 0.5-5 s | 18.1 |
| beam_audience_dwell_max | 1 beat | 0-2 beats | 19.3 |
| mirror_tolerance | 0.5 m / 10 deg | 0.1-2 m | 8.3.5 |
| cluster_radius | 1.0 m | 0.2-3 m | 8.3.5 |
| coherence_radius | 1.0 m | 0.2-3 m | 9.10.5 |
| height_layer_thresholds | 1.0 m / 2.5 m | 0.5-4 m | 8.3.5 |
| eye_level_band | 1.2-2.0 m | 0.8-2.2 m | 8.3.3 |
| wave_traverse_min | 1/4 beat | 1/16-1 beat | 9.10.2 |
| shockwave_traverse | 1/4 beat | 1/8-1 beat | 9.10.4 |
| energy_extent_soft_edge | 1.0 m | 0.2-3 m | 9.10.4 |
| stereo_bias_depth | 0.3 | 0-0.5 | 9.10.4 |
| haze_emulation_burst / interval | 1.5 s / 3 min | 0.5-5 s / 1-10 min | 9.8 |
| fog_heatup | 480 s (AF-150) | 60-900 s | 24.8 |
| atmosphere_available | true | true/false | 24.4 |

---

## 23. Acceptance scenarios

Each scenario describes input, expected light behavior and how to check it (e.g. by logging rendered states against the music timeline).

| # | Scenario | Expected behavior |
|---|---|---|
| 1 | EDM track, T2, structure Intro (32) - Up (16) - Chorus (32) - Down (16) - Up (16) - Chorus (32) - Outro (16) | Intro progressive reveal; build phases A/B; PREDROP_SUCK on the last beat; DROP_HIT visible exactly on the downbeat (+/- 1 output frame after latency compensation); drop 2 uses a different hit variant and at least one extra tool; outro removes layers |
| 2 | Same track at T0 | no predictive blackout; build only reversible actions until riser/roll confidence >= 0.6; drop accent placed on a downbeat (never late); show never shows R3 actions with confidence < 0.85 |
| 3 | Pop song, T2, verse-chorus form | verse visibly smaller than chorus (intensity, roles, movement size); chorus 2 > chorus 1; bridge uses P3 and a new movement family; return to final chorus is the biggest hit of the song |
| 4 | Ballad at T0 | no strobe, no blinder, movement cycles >= 16 beats, warm palette, tungsten breathing; no flash events at all |
| 5 | Techno, 6 minutes, few structural changes | GROOVE evolution every 16 bars; max 1-2 hues; TECHNO_TUNNEL appears at most once per 32-64 bars at E4+; no monotony: no identical 16-bar look repeats more than twice in a row |
| 6 | DnB at 174 BPM | movement uses feel tempo 87; pulses on the real beat grid; no large-area flashes above cap |
| 7 | DJ blend over 32 bars between two tracks with different palettes | no double kick pulses; split blend or smooth palette transition; lighting master switches once with hysteresis on a downbeat; bass swap moves the rhythm master |
| 8 | Quick cut mix | hard switch on the downbeat; IMPACT only if incoming energy is higher |
| 9 | DJ applies a high-pass filter during a drop (analysis says DROP) | live reality check: WASH reduced, tension look; on filter release with energy jump: IMPACT |
| 10 | DJ loops 8 bars of a breakdown for 2 minutes | the plan does not advance; variation engine keeps varying; no drop fired from the plan |
| 11 | Audio input disconnected | IDLE within 2 s; no strobe or blinder stuck on |
| 12 | Operator holds STROBE for 10 s | strobe stops after 4 s, then forced pause; auto show resumes on the current state with a 1-bar crossfade |
| 13 | HOME profile, EDM drop | flash rate never above 3 Hz, no blinders, no narrow beams in no-go zones, max intensity 70% |
| 14 | Wedding: SPEECH moment during background music | no movement, no rhythm layer, warm focus light, no fog |
| 15 | Track pre-analyzed but played from another source (T0 only for that deck) | show works in T0 mode for that deck; tier change mid-track (analysis finished) switches to plan mode at the next phrase start without visible jump |
| 16 | Three consecutive tracks with similar mood | palettes differ unless locked or Harmonic Color mode links them |
| 17 | Track with stop-time cuts (rock/hip-hop) | lights cut with the music within 1/16 beat at T2+/T3 (reactively at T0) and hit on re-entry |
| 18 | Countdown moment at New Year | 10-second fill, biggest allowed hit at zero, CELEBRATION look for 32 bars, all caps respected |
| 19 | Layout L2, drop with shockwave | accents reach each emitter with a delay proportional to its distance from the DJ point; the farthest emitter is reached after `shockwave_traverse` (+/- 1 output frame) |
| 20 | Layout L2, build with known progress | outer emitters fade first; at progress 0.95 only emitters near the center are lit; HEIGHT_RISE reaches the top exactly at the PREDROP_SUCK |
| 21 | Two MH-100 at different heights, FAN formation | auto-detected mirror pair; the fan is symmetric in the room (targets mirrored), not in DMX values |
| 22 | Layout L3, beams in ZONE_SWEEP | no narrow beam enters a no-go volume at intensity > 0 at any point of its trajectory |
| 23 | Show Bar mounted reversed, wave LEFT_TO_RIGHT | the wave runs left to right in the room on the Show Bar and continues seamlessly into the NerveStrobe segments next to it |
| 24 | Same show with layout L0 | identical dramaturgy, order-based patterns, no errors |
| 25 | Focus rig, full show | no value in a built-in program, sound mode, pattern or reset range is ever sent (channel policy log check) |
| 26 | Focus rig, palette change on the Hero Spot | color wheel changes only in the dark or on a beat with an intensity dip; never a slow wheel transit |
| 27 | Focus rig, fog not allowed (`atmosphere_available = false`) | beam-heavy looks are replaced by surface looks; the show stays complete |
| 28 | Focus rig, ballad | Derby off, no NerveStrobe white output, Typhoon WARM breathing, Hero BREAKUP gobos, no fog |


---

## 24. Current inventory (focus rig)

The product owner's current inventory consists of the 11 fixture types below (source: the provided QLC+ fixture definitions). Counts per type and positions are runtime data (layout, Section 8.3); everything in this section works for one or several units per type. Sections 1-23 stay valid; this section defines how they are rendered on exactly these fixtures and takes precedence over generic defaults where they conflict (e.g. there is no hazer, no tungsten and no dedicated blinder).

The QLC+ definitions remain the source of truth for channel layouts and value ranges. Values quoted below are taken from them; where a definition is ambiguous, this section says "verify" and the behavior MUST be confirmed on the real device during setup.

### 24.1 Overview

| # | Fixture | Class | Default role(s) | Recommended DMX mode | Key capabilities | Main limits |
|---|---|---|---|---|---|---|
| 1 | Stairville MH-100 Beam 36x3 LED | MOVER_BEAM | AIR | 14-Ch Mode | pan 630 deg / tilt 220 deg (16 bit), RGBW mixing, 8 deg beam, dimmer, strobe, white CT macro (3200-10000 K) | no zoom, gobo, prism; beam built from 36 single-color LEDs (looks dotted on nearby surfaces); needs atmosphere |
| 2 | Varytec Hero Spot 90 | MOVER_SPOT | AIR (textures, prism), FOCUS | 16 Channel | pan 540 deg / tilt 270 deg (16 bit), color wheel, static gobo wheel (8), rotating gobo wheel (6), prism with rotation, focus, shutter, dimmer | color only via wheel (discrete), fixed 15 deg |
| 3 | Stairville MH-110 Wash | MOVER_WASH | WASH (moving), secondary AIR in fog | Standard (14 ch) | pan 630 deg / tilt 220 deg (16 bit), RGBW, CT presets 3200-10000 K, 15 deg | no zoom; rather narrow for a wash |
| 4 | Varytec Colors NerveStrobe HP | STROBE hybrid | STROBE, BLINDER (emulation), PIXEL | 68 Channel | cold-white strobe/blinder emitter with own dimmer; 12 RGBW wash segments with own dimmers; 120 deg; built-in strobe 1-20 Hz with adjustable pulse length | strongest flash source: strict caps; documented segment order may be wrong (verify) |
| 5 | Stairville LED Show Bar Tri 18x3W RGB | LED_BAR_PIXEL | PIXEL (or BACK) | 54-channel | 18 RGB pixels on 1.08 m, 23 deg | RGB only (whites bluish, warm white weak); no dimmer channel in this mode |
| 6 | Eurolite LED CLS-9 QCL RGBW 9x8W 12 deg | LED_PAR (3 zones) | BACK (fan behind DJ), FOCUS or accent | 12-Channel | 3 RGBW zones, 12 deg, punchy | no dimmer/strobe channel in this mode |
| 7 | Cameo Studio PAR 64 CAN RGBWA+UV | LED_PAR | WASH or AMBIENT, WARM emulation | 9 Channel (verify, else 6 Channel) | red, green, blue, white, amber, UV; 25 deg; dimmer; strobe | macro channel must stay inactive |
| 8 | Varytec LED Typhoon PAR Outdoor 12x10 | LED_PAR (IP65) | WARM (tungsten emulation), AMBIENT, BLINDER (emulation) | 8 channel | RGBWA+UV, 15 deg, brightness channel, selectable dimmer curves with afterglow | no strobe channel in this mode (software flashes) |
| 9 | Lixada 12 RGBW LED Par Light | LED_PAR (small) | AMBIENT accents, decoration | Default (8 ch) | RGBW, dimmer, strobe | low output (about 15 W): never a main role |
| 10 | Varytec LED Derby ST | EFFECT | FX | 4 Channel | color macros (R, G, B, W and combinations), motor indexed or rotating, strobe, strobe patterns | no dimmer; discrete colors only |
| 11 | Stairville AF-150 | FOGGER | ATMOS (drop bursts and haze emulation) | 1ch | 800 W; heat-up approx. 8 min; output approx. 110 m3/min; throw approx. 3-4 m; 1.2 l tank; approx. 33 ml/min | the rig has no hazer; heat-up and reheat pauses |

### 24.2 Channel policy

General rules:

1. **No built-in programs.** Automatic shows, sound-to-light modes, pattern generators, color-change/fade programs and moving programs MUST stay off. The Music Mode alone decides what happens.
2. **No maintenance values during a show.** Reset and special-function ranges are never sent by the automatic show. A reset is only possible as an explicit service command with confirmation.
3. **Macros inactive.** Color-macro and preset channels stay in their inactive range so that direct color channels work. Several definitions label the inactive range "Blackout" or "All LEDs off" (MH-100 channels 11/12, MH-110 CTO/Colour Macro, Cameo Color Macros, NerveStrobe Color Macro). This normally means "macro off, direct colors active" and MUST be verified per device.
4. **Speed channels: polarity differs.** Stairville MH-100/MH-110 "Pan/Tilt Speed": 0 = fastest. Varytec Hero Spot "Moving Speed": 0 = slowest, 255 = fastest. The Music Mode sets every mover's internal speed to fastest and generates smooth 16-bit trajectories itself, so motion stays beat-exact; the internal speed MAY be used only for very slow ambient drift.
5. **Flashes in software.** Shutter/strobe channels sit at "open". Beat-synced flashes are generated by switching dimmer/shutter in software (exact timing, exact rate, safety cap applied). Built-in free-running strobe ranges are not used by default; they MAY be enabled only after their value-to-frequency curve has been measured on site, and the cap is applied to the measured curve.
6. **Fixtures without dimmer channel** (Show Bar 54ch, CLS-9 12ch, Cameo in 6ch mode) are dimmed by scaling color channels. 8-bit color scaling shows steps and color shifts near zero: fades stop at about 8% and then cut, or switch to a single color channel for the last steps.

| Fixture (mode) | Dynamic channels | Fixed values | Never send during a show |
|---|---|---|---|
| MH-100 Beam (14 ch) | 1-4 pan/tilt (16 bit), 6 dimmer, 7-10 RGBW; 11 CT white MAY be used for ACC whites (verify that it overrides RGBW) | 5 = 0 (fastest), 11 = 0 and 12 = 0 when not used (verify), 13 = 0 (open) | 14 >= 100 (100-199 sound show, 200-255 reset) |
| MH-110 Wash (Standard 14 ch) | 1-4, 6, 7-10; 11 CTO MAY be used for warm/cool whites | 5 = 0, 11 = 0 and 12 = 0 when not used (verify), 13 = 0 | 14 >= 100 (100-199 automatic sound, 200-255 reset) |
| Hero Spot 90 (16 ch) | 1-4, 6 dimmer, 8 color wheel (slot values only, 24.3), 9 gobo 1, 10 gobo 2, 11 gobo 2 rotation, 12 focus, 13 prism | 5 = 255 (fastest), 7 = 255 (shutter open; 0-4 is closed) | 14 >= 8 (automatic shows, music control), 15 >= 8 (pan/tilt auto programs), 16 >= 250 (reset) |
| NerveStrobe HP (68 ch) | 1 white bar dimmer (flashes, blinder hits), 4 wash master dimmer, 9-68 segment dimmers + RGBW | 2 = 0 (LEDs on), 5 = open (verify), 6 = 0 (verify), 7 = 0 (no pattern), 8 = 0 | 7 >= 11 (built-in patterns); 2 in strobe/pulse ranges unless measured (rule 5) |
| Show Bar Tri (54 ch) | all 54 (18 x RGB) | - | other modes (they contain automatic and sound programs) |
| CLS-9 QCL (12 ch) | all 12 (3 x RGBW) | - | 15-channel mode programs and sound control |
| Cameo PAR 64 (9 ch) | 1 dimmer, 3-8 RGBWA+UV | 2 = open (verify), 9 = 0 (verify; if 0 blacks out, use 6-channel mode) | 9 >= 81 (color change, blending, music control) |
| Typhoon PAR (8 ch) | 1 brightness, 2-7 RGBWA+UV | 8 dimmer curve fixed per role (24.3); change only while dark | other modes' auto shows and ID functions |
| Lixada PAR (8 ch) | 1 master dimmer, 5-8 RGBW | 2 = 0 (open, verify), 3 = 0 (macro off), 4 = 0 | 3 > 0 and 4 > 0 (built-in color programs) |
| Derby ST (4 ch) | 1 color macro (slot values only), 3 motor | 2 = 0 (open); 4 = steady-light value (verify which of 0-9 or 180-255 gives steady full light) | 4 in 10-179 (strobe patterns with unknown rates) unless measured; 1-channel mode (automatic programs only) |
| AF-150 (1 ch) | 1 pump, only through the fog scheduler | 0 when idle | output before heat-up has elapsed; bursts longer than `fog_max_burst` |

### 24.3 Color and beam rendering per fixture

| Fixture | Color engine | How palette slots are rendered |
|---|---|---|
| MH-100 Beam | RGBW mixing, CT white macro | all palette colors; ACC white via W or CT macro (5600-6500 K for cold, 3200 K for warm); UV slot rendered as deep violet (no UV) |
| MH-110 Wash | RGBW, CT presets | same as MH-100; warm whites via CT 3200-3400 K |
| Hero Spot 90 | color wheel: White, Red, Orange, Green, Blue, Yellow, Light Blue, Violet, Open (+ half positions, + continuous rotation) | nearest wheel color by hue; if the nearest is more than 35 deg away, use white or the palette slot that fits better; magenta/pink (300-345 deg) maps to Violet or Red, never to a random color; half positions only as a deliberate two-color effect; changes only in the dark or on a beat with an intensity dip (Section 8.5 rule 3); continuous wheel rotation only as a slow "rainbow" effect in PARTY profiles |
| NerveStrobe HP | cold-white emitter (definition: about 8000 K) + 12 RGBW segments | white emitter = flashes, blinder hits, ACC; segments render the palette (PIXEL role) |
| Show Bar Tri | RGB | saturated palette colors; whites are approximated by RGB and look cooler: the Show Bar SHOULD NOT carry warm white looks (another fixture takes them) |
| CLS-9 QCL | RGBW, 3 zones | all palette colors, 3-pixel effects |
| Cameo PAR 64 | RGB + white + amber + UV | best warm whites (W + A), UV slot and UV textures (UV_NIGHT), deep ambers for GOLDEN_HOUR/SUNSET |
| Typhoon PAR | RGB + white + amber + UV | as Cameo; WARM role with "dim to warm" (lower intensity shifts the W/A ratio toward amber) |
| Lixada PAR | RGBW | palette colors at low output |
| Derby ST | macros: R, G, B, W and combinations | closest macro to the slot's hue (e.g. blue -> Blue, magenta -> Red + Blue, cyan -> Green + Blue, white/ACC -> White); if nothing is close, White at low priority, else off |

Dimmer-curve setting of the Typhoon (channel 8): WARM and BLINDER emulation use an afterglow curve (mode 3 or 4); rhythmic roles use the standard curve. The curve is changed only while the fixture is dark. Alternatively the afterglow is emulated in software for all LED fixtures (Section 8.5 rule 7); the hardware curve is preferred where available because it is smooth at low levels.

Hero Spot gobos: the images on the wheels are unknown to the concept. During setup each gobo is assigned a texture category, which looks reference instead of gobo numbers:

| Category | Character | Used in |
|---|---|---|
| OPEN | clean beam | drops, chorus beams, FOCUS |
| BREAKUP | organic texture (leaves, clouds, breakup) | breakdowns, ballads, first dance, idle |
| GEOMETRIC | dots, lines, shapes | verse, groove, techno |
| ROTATING | gobo 2 with rotation | groove, drop drive, party |

Hero Spot focus: at layout level L3 the focus value is computed from the throw distance to the target using a curve calibrated with 2-3 measured points; without calibration a fixed value per preset is used. A deliberately soft focus MAY be used for breakdown textures.

Beam width without zoom: "narrow" and "wide" in looks are realized by choosing fixtures, not by zooming. Narrow: MH-100 (8 deg), CLS-9 (12 deg), Hero Spot, MH-110, Typhoon (15 deg). Wide: Show Bar (23 deg), Cameo (25 deg), NerveStrobe (120 deg).

### 24.4 Gaps and compensation

| Missing | Compensation |
|---|---|
| Hazer | haze emulation with the AF-150 (Section 9.8). Beams of MH-100, Hero Spot and CLS-9 depend on it. A rig flag `atmosphere_available` (operator or venue) switches beam-heavy looks (SKY, PARALLEL, TECHNO_TUNNEL, CONVERGE in the air) to surface looks (gobos on floor and walls, washes, pixels) when fog is not allowed or not ready. In the HOME profile fog is off by default (Section 19.5), so the focus rig runs surface looks there unless the operator enables atmosphere. |
| Tungsten / incandescent | WARM role on Typhoon PARs (afterglow curve) and Cameo PARs with software tungsten emulation: slower attack (about 100-200 ms), AFTERGLOW decay, dim-to-warm color shift (W + A toward amber at low levels). All rules for WARM in Sections 9.7 and 11 apply to these fixtures. |
| Dedicated blinders | BLINDER_HIT on the NerveStrobe white emitter (100% with AFTERGLOW decay) plus Typhoon/Cameo at full W + A for warm audience hits. Budgets and venue limits of real blinders apply unchanged. |
| Zoom, iris, frost | fixture choice for beam width (24.3); soft textures via Hero Spot defocus, NerveStrobe wash and Cameo PARs |
| Second gobo/prism fixture | Hero Spot is the only texture and prism source: prism peaks and gobo looks are rendered there only; formations with "all movers" use MH-100 and MH-110 for the beams and the Hero Spot for texture |
| Laser | out of scope |

### 24.5 Default roles and recommended placement

The layout is free (Section 8.3). For the best result with this inventory the following placement is RECOMMENDED. If a type exists twice, the units SHOULD form a mirror pair about `x = 0`; a single unit SHOULD sit on the center line.

| Fixture | Default role | Recommended placement | Reason |
|---|---|---|---|
| MH-100 Beam | AIR | left and right of or behind the DJ, raised (stand or truss, top above the eye-level band), base level with or above the booth | crossing beams and fans over the crowd without hitting eyes; 220 deg tilt limits downward aiming from low positions |
| Hero Spot 90 | AIR textures, FOCUS | center, front truss or high stand in front of the booth | gobos on the dance floor and walls, can light the DJ for speeches |
| MH-110 Wash | WASH | front left/right, raised, aimed at the dance floor | moving color on the dancers, sing-along light; 15 deg needs some throw distance |
| NerveStrobe HP | STROBE, BLINDER, PIXEL | center behind the DJ, raised, facing the audience | punchy hits from the focal point; segments as backdrop pixels |
| Show Bar Tri | PIXEL | horizontally on the front of the booth facing the audience, or behind the DJ as a line | readable pixel motion at the focal point |
| CLS-9 QCL | BACK | behind the DJ low, aimed upward/outward as a fan (3 zones) | silhouette and backlight beams in fog |
| Cameo PAR 64 | WASH or AMBIENT | uplights at walls or front wash from the sides | wide 25 deg, best warm whites and UV |
| Typhoon PAR | WARM, AMBIENT | behind/next to the DJ as warm backlight, or as uplights; usable outdoors (IP65) | afterglow curves give the tungsten character |
| Lixada PAR | AMBIENT | decoration: under the booth, bar, plants, signage | low output |
| Derby ST | FX | front center, low (booth or floor), aimed at the ceiling or dance floor | dot patterns over the room in party moments |
| AF-150 | ATMOS | behind the booth, low, blowing past the booth toward the dance floor (not directly at people) | atmosphere for beams; 3-4 m throw |

### 24.6 Section playbook on the focus rig

Compact rendering of Section 11 and 11.14 on these fixtures. Percentages are base intensities; colors are palette slots; "L/R" = by real `x`.

| Section | MH-100 Beam (AIR) | Hero Spot (AIR/FOCUS) | MH-110 Wash (WASH) | NerveStrobe (white / segments) | Show Bar (PIXEL) | CLS-9 (BACK) | Cameo / Typhoon / Lixada (WASH, AMBIENT, WARM) | Derby (FX) | AF-150 |
|---|---|---|---|---|---|---|---|---|---|
| IDLE | off or 10% static SKY | 20% BREAKUP gobo on walls, slow rotation | 15% P1 static | white off / 15% NOISE | GRADIENT_ROLL 20% | 15% P1 | uplights 30-50% P1/P3, Typhoon warm glow 25% | off | off or haze emulation low |
| INTRO | off until phrase 3, then slow tilt sweep 30% | 30% GEOMETRIC gobo on floor | 20-40% P1 static | white off / 30% P1, beat intros: kick on lower segments | chase 1 step per beat 30% | 40% fan, kick lead (beat intro) | ambient 30%, Typhoon WARM 20-40% | off | haze emulation starts (T2+: if a drop is planned) |
| VERSE | 40-60%, FIGURE_8/PAN_SWEEP above heads, cyc 8-16, P1 | 40% gobos on FLOOR, small ZONE_SWEEP | 40-60% warm-tinted P1 on the floor | white off / 40% PLANE_WAVE | wave per 2 bars, hats sparkle at E3 | kick lead, depth 0.3 | ambient 40%, Typhoon WARM breath | off (PARTY/HOUSE: P1 macro, slow motor) | low |
| PRE_CHORUS | FAN closing, 50 -> 70%, P1 -> P2 | OPEN gobo, converge to center | 50 -> 70%, P2 tint | white off / HEIGHT_RISE over the segments | FILL_PROGRESS to 70% | ramp | ramp, P2 tint | off | top-up |
| BUILD A | CONVERGE above dance floor, cyc 8 -> 4 | OPEN, CONVERGE | 40%, saturation to P2 | white off / RADIAL_WAVE IN | FILL_PROGRESS to 50%, chase accelerating | color collapse from outside | outer fixtures fade first, Typhoon swell 20 -> 40% | off | pre-fire planned (T2+) |
| BUILD B | tilt rising to SKY, software flashes on the roll (capped) | prism prepared, still off | color collapse to one color | white RAMP 1/4 -> capped / segments follow | segment strobe (small area) to 100% fill | collapsing | Typhoon swell to 80% | PARTY/EDM: motor accelerating, light off | burst fired so fog is visible on the drop |
| PREDROP_SUCK | dark, move to drop formation | dark, prism and gobo set | dark | off (or one white flash on the cut end) | off after 100% fill | off | floor only | off | - |
| DROP_HIT | FAN or CROSSFIRE 100%, white then P2 | prism on, OPEN, FAN | 100% P2 | BLINDER_HIT (AFTERGLOW) or capped burst / full P2 | white SNAP, then CENTER_OUT | 100% | RADIAL_WAVE OUT, Typhoon W + A 100% AFTERGLOW | on, P2 macro, motor fast (EDM/PARTY) | visible |
| DROP_DRIVE | STEP FAN/CROSSFIRE/PARALLEL every 1/2-1 bar, P2, ACC on snare | prism alternates every 4 bars, ROTATING gobo, ZONE_SWEEP | kick lead depth 0.6-0.8, snare L/R | white HIT on snare at E5 (capped), blinder hit on phrase starts / lower row kick, upper row hats | 1/4-beat chase or kick segment hits | ping-pong per beat | uplights pulse on kick (LOW), Typhoon bumps on downbeats | on, color per phrase, motor by energy | top-up per phrase within cooldown |
| CHORUS | CROSSFIRE / big ZONE_SWEEP, cyc 4-8 | gobos or prism over the audience | sing-along light on the crowd 70-90% P2 | white hit on chorus 2+ / P1/P2 split | WAVE or SPLIT_COLOR | P2 | GRADIENT P1/P2 L/R, Typhoon bumps | POP/PARTY only | moderate |
| GROOVE | PARALLEL / unison slow sweeps | ROTATING gobo, hypnotic | kick lead | white off (E4: short capped bursts on phrase starts) / hats sparkle | PATH_CHASE | slow | P1 | TECHNO off, HOUSE/DISCO on | haze |
| BREAKDOWN | SHARED_SHAPE large circle on the ceiling 30-50% | BREAKUP gobo, slow rotation, soft focus | 20-40% BREATH | white off / low BREATH | gradient roll | silhouette on DJ | ambient P3, Typhoon WARM breath over 4 bars | off | haze up (if allowed) |
| BRIDGE | new formation, P3 | new gobo category | P3 | white off / P3 | new effect family | P3 | P3 | off | low |
| OUTRO | shrinking toward HOME | static, dimming | fading | off / fading | layer removal | last layer | ambient remains | off | stop |
| SPEECH | off | FOCUS on DJ/speaker, OPEN, warm white (wheel White, sharp focus) | 30% warm static | off | 20% static | off | 30% warm | off | off |
| FIRST_DANCE | off | BREAKUP gobo on the dance floor center, slow rotation | soft rose/gold CONVERGE on the couple | off / 10% rose | slow gradient | off | GOLDEN_HOUR 30%, Typhoon breath | off | off |

### 24.7 Example: 128 BPM EDM drop on this rig (T2, layout L2)

1. **32 bars before the drop**: the fog scheduler tops up the atmosphere (two short bursts), because beam formations are planned.
2. **Build phase A** (first 8 bars of a 16-bar build): MH-100s converge above the dance floor, cycle 8 -> 4 beats; uplights at the walls fade first (RADIAL_WAVE IN); Show Bar fills to 50%; Typhoon swells 20 -> 40%.
3. **Build phase B** (bars 9-16): MH-100s tilt toward the ceiling; NerveStrobe white flashes on quarter notes (2.13 Hz, under the 3 Hz cap; 1/8 notes would be 4.27 Hz and are therefore not used); Show Bar segment strobe accelerates to 1/16 on single segments (small area); MH-110s collapse to one color; Typhoon swells to 80%. The AF-150 fires so that the fog is visible on the drop downbeat (fire time = drop time - measured fog latency).
4. **Last beat (suck)**: everything to the floor level; movers travel to the FAN formation in the dark; Hero Spot switches prism on and gobo to OPEN.
5. **Drop downbeat**: shockwave from the DJ outward within 1/4 beat, reaching the fixtures in order of their distance from the DJ point (booth fixtures such as Show Bar, CLS-9 and NerveStrobe first, then MH-110 and Cameo, finally the wall uplights); NerveStrobe white BLINDER_HIT with afterglow; MH-100 FAN at 100% white, then P2 after 1 beat; Derby on (EDM profile).
6. **Drive**: MH-100 STEP pattern every half bar (FAN, CROSSFIRE, PARALLEL to SKY); MH-110 pulse on the kick at depth 0.7 on the dance floor; snares alternate left/right; hats sparkle on the NerveStrobe upper segments and the Show Bar; prism toggles every 4 bars; one blinder hit per 8-bar phrase start within budget.

### 24.8 Fixture data and setup defaults

| Item | Value / rule |
|---|---|
| Hero Spot color wheel slot values (centers of ranges) | White 2, Red 18, Orange 36, Green 54, Blue 72, Yellow 90, Light Blue 108, Violet 126, Open 135 |
| Hero Spot gobo 1 slot values | Open 2, gobo 1-8: 13, 29, 45, 61, 77, 93, 109, 125 |
| Hero Spot gobo 2 slot values | Open 3, gobo 1-6: 18, 39, 60, 81, 102, 123; rotation channel 11: 0 stop, 10-129 clockwise, 135-255 counterclockwise |
| Hero Spot prism | off 3, on 70, rotating 135-255 (slow to fast) |
| Hero Spot shutter | 255 open (0-4 closed) |
| Derby color macro slot values | Red 13, Green 28, Blue 43, White 58, R+G 73, R+B 88, R+W 103, G+B 118, G+W 133, B+W 148, RGB 163, RGW 178, GBW 193, RGBW 208 |
| Derby motor | 1-127 fixed positions (indexing), 128-255 rotation; rotation speed follows energy (breakdowns: stopped at a fixed position or light off) |
| Typhoon dimmer curve values | standard 25, afterglow modes 1-4: 75, 125, 175, 228 |
| Mover speed calibration | measure the time for a 180 deg pan and a 90 deg tilt move per mover type at fastest speed; the results are the speed limits for shapes and steps (Section 8.5 rule 5) |
| Segment walk | required for NerveStrobe (12 segments; user reports say the documented order of one row is reversed), Show Bar (18 pixels) and CLS-9 (3 zones) before spatial effects use them |
| Fog | heat-up 480 s after power-on (configurable); fluid estimate from about 33 ml/min of output, warning at 20% of the 1.2 l tank; fog latency measured on site (default 1 s) |
| Minimum intensity for fixtures without dimmer channel | 8% (below: cut to 0) |
| DMX footprint (recommended modes) | MH-100 14, Hero Spot 16, MH-110 14, NerveStrobe 68, Show Bar 54, CLS-9 12, Cameo 9, Typhoon 8, Lixada 8, Derby 4, AF-150 1 = 208 channels for one unit of each type (fits one universe; more units may need a second universe) |

---

## 25. Appendices

### Appendix A - Mapping of library phrase analysis (rekordbox) to the section enum

#### A.1 Labels

rekordbox chooses one of three moods per track; phrase labels depend on the mood.

| rekordbox mood | rekordbox label | Section | Notes |
|---|---|---|---|
| High (1) | Intro (1/2) | INTRO | |
| High | Up (1/2/3) | BUILD | if the energy preview is high and stable for > 16 bars and the next phrase is another Up, use GROOVE; Up phrases directly before Chorus get full BUILD phase C |
| High | Down | BREAKDOWN | Down followed directly by Chorus: BREAKDOWN then DROP_HIT without build phases |
| High | Chorus (1/2) | DROP | Chorus 1 vs 2 can select the hit variant |
| High | Outro (1/2) | OUTRO | |
| Mid (2) | Intro | INTRO | |
| Mid | Verse 1-6 | VERSE | verse number = occurrence |
| Mid | Bridge | BRIDGE, or PRE_CHORUS if <= 8 bars and followed by Chorus with an energy increase | |
| Mid | Chorus | CHORUS | |
| Mid | Outro | OUTRO | |
| Low (3) | Intro | INTRO | |
| Low | Verse 1 / Verse 2 (several kind values map to the same label) | VERSE | |
| Low | Bridge | BRIDGE (or PRE_CHORUS, same rule as Mid) | |
| Low | Chorus | CHORUS | |
| Low | Outro | OUTRO | |

Additional fields:
- **Fill flag / fill beat**: emit FILL from the fill beat to the phrase end; the next downbeat is an IMPACT candidate.
- **End beat** (end of last recognized phrase): after it, treat the remainder as OUTRO tail or SILENCE.
- **Up 3 extra beats**: MAY be used as additional accent candidates; verify against live audio before using them for R3 actions.
- Data note: the song structure tag lives in the extended analysis file (.EXT); in rekordbox 6+ exports it is XOR-masked (see the pyrekordbox format documentation in Appendix D).

#### A.2 Mood as a weak hint

The rekordbox mood is derived from tempo, rhythm, kick drum and sound density. Use it as a weak hint (confidence 0.3) for the genre family: High -> electronic families; Mid -> POP/ROCK/HIPHOP/LATIN; Low -> BALLAD/AMBIENT/RNB_SOUL.

#### A.3 Lighting bank as palette hint

| Bank | Palette hint |
|---|---|
| 0 Default | ignore (it is not a user choice; it is treated as Cool by rekordbox and many tracks end up there) |
| 1 Cool | ICE_BLUE, DEEP_OCEAN |
| 2 Natural | FOREST, GOLDEN_HOUR |
| 3 Hot | INFERNO, SUNSET |
| 4 Subtle | desaturated variant of the mood palette, intensity x0.8 |
| 5 Warm | GOLDEN_HOUR, SUNSET |
| 6 Vivid | NEON_CLASH, CANDY |
| 7 Club 1 | UV_NIGHT |
| 8 Club 2 | RED_MONO, PURE_WHITE |

### Appendix B - Mapping of other analyzers' labels (informative)

| Label found in other tools / own analysis | Section |
|---|---|
| intro | INTRO |
| verse, main 2 (verse-like) | VERSE (GROOVE if no vocals) |
| pre-chorus, middle (pre-chorus-like) | PRE_CHORUS |
| buildup, build, riser section | BUILD |
| drop | DROP |
| chorus, refrain, hook, main 1 (chorus-like, high energy) | CHORUS (DROP in electronic families) |
| breakdown, break | BREAKDOWN |
| bridge, interlude | BRIDGE (BREAKDOWN if beatless and low energy) |
| solo, instrumental | SOLO |
| outro | OUTRO |

### Appendix C - Glossary

| Term | Meaning |
|---|---|
| Busking | improvised live lighting operation on a prepared set of looks and effects |
| Look | complete base state of all roles for a section |
| Role | functional group of fixtures (AIR, WASH, BACK...) |
| Lead group | the role that carries a rhythmic element in the current section |
| Hit | one-shot accent at a structural moment (drop, chorus, impact) |
| Suck | short darkness before a peak that increases its impact |
| Move in dark | repositioning movers while their light is off |
| HTP | highest takes precedence (merge rule for intensities) |
| Phrase | group of bars (usually 8) forming a musical unit |
| Escalation | increasing intensity and tool usage over repeated sections |
| Reality check | live audio overriding pre-analysis expectations |
| Feel tempo | tempo used for motion, folded into a comfortable range |

### Appendix D - Sources consulted (informative)

- rekordbox Lighting FAQ (mood definition, phrase-analysis requirement): https://rekordbox.com/en/support/faq/lighting-6/
- rekordbox lighting mode operation guide (phrase categories, banks): https://manuals.plus/rekordbox/lighting-mode-operation-guide-manual
- pyrekordbox ANLZ format documentation (PSSI song structure tag: moods, kinds, fill, bank): https://pyrekordbox.readthedocs.io/en/stable/formats/anlz.html
- Pioneer DJ community thread on lighting banks defaulting to Cool: https://community.pioneerdj.com/hc/en-us/community/posts/22979830221337/comments/22983808125721
- SoundSwitch phrase editing (Intro, Main 1, Main 2, Middle, Bridge, Outro): https://inmusicsupport.freshdesk.com/en/support/solutions/articles/69000844233
- SoundSwitch fader modes (blend, cut, scratch): https://support.inmusicstore.com/en/support/solutions/articles/69000847397-faders-and-soundswitch
- rekordbox and PRO DJ LINK Bridge support for SoundSwitch (Sep 2026): https://rekordbox.com/en/2026/09/rekordbox-for-mac-windows-and-pro-dj-link-bridge-support-soundswitch/
- MaestroDMX user manual (activity level, kick detection, excitement/background parameters, blackout on silence): https://images.static-thomann.de/pics/atg/atgdata/document/manual/600134_maestrodmx_user_manual_v1.3.2.pdf
- Ticket Fairy: movement cues for drops, reset cues, blackout safety: https://www.ticketfairy.com/blog/kinetic-festival-lighting-without-chaos-movement-cues-for-drops
- CHAUVET Professional: busking tips (punt look, presets): https://chauvetprofessional.com/tech-talk-how-to-master-the-art-of-busking/
- CHAUVET Professional interview (blinders on sing-alongs and big hits): https://chauvetprofessional.com/?p=20903
- ProSoundWeb / Concert Lighting Techniques (avoid flashing to every beat): https://www.prosoundweb.com/pro-production-approaches-to-cueing-the-music-with-concert-lighting/
- Electronic Beats: club lighting color choices (red and white for techno): https://electronicbeats.net/investigating-the-psychological-effects-of-club-lighting
- Palmer et al. 2013, PNAS: music-color associations mediated by emotion: https://pmc.ncbi.nlm.nih.gov/articles/PMC3670360
- Epilepsy Action: photosensitive epilepsy flash ranges: https://www.epilepsy.org.uk/?p=1833
- WCAG 2.3.1 summary (three flashes): https://publish.illinois.edu/accessibility-training/?p=93
- ETC community: circle vs figure-8 on moving heads: https://community.etcconnect.com/luminaires_fixtures/automated-lighting/f/hes-automated-lighting/43852/how-to-program-a-circle-movement-with-a-moving-light
- Blue Room forum: tungsten preheat response: https://www.blue-room.org.uk/topic/25042-demux-24-preheat/
- Spotify Web API changes (Nov 27, 2024): https://developer.spotify.com/blog/2024-11-27-changes-to-the-web-api
- AcousticBrainz downloads (frozen dump): https://acousticbrainz.org/download
- Last.fm track.getTopTags: https://www.last.fm/api/show/track.getTopTags
- Essentia models (arousal/valence, mood, genre_discogs400, danceability): https://essentia.upf.edu/api/docs/tutorial/algorithms
- EDMFormer (EDM structure: brightness, rhythmic density, low-frequency energy): https://arxiv.org/html/2603.08759v1
- BeatNet+ real-time beat tracking: https://doaj.org/article/393c7ce2039d4e8dad5843c4c498a6d7
- ETC Eos Augment3d: XYZ position and orientation per fixture: https://www.etcconnect.com/WebDocs/Controls/EosFamilyOnlineHelp/en/Content/20_Augment3d/03_Fixtures_in_Augment3d/Fixtures_in_Augment3d.htm
- ETC support: moving lights take different paths to the same XYZ focus position: https://support.etcconnect.com/ETC/Consoles/Eos_Family/Software_and_Programming/Movinglights_not_consistent_with_XYZ_Focus_positions
- Avolites pixel mapper (effects rendered on a group layout of physical positions): https://manual.avolites.com/docs/effects/pixel-mapper
- MaestroDMX layout and mapping of fixture groups: https://maestrodmx.freshdesk.com/support/solutions/articles/153000070494-layout-fixture-groups-and-mapping
- Stairville AF-150 specifications (heat-up, output, consumption, tank): https://norge.thomann.de/stairville_af_150_dmx_fog_machine.htm
- Varytec Colors NerveStrobe HP specifications and user reports (segments, 120 deg, 0-20 Hz, segment order): https://www.thomann.co.uk/varytec_colors_nervestrobe_hp.htm and https://www.thomann.ae/varytec_colors_nervestrobe_hp_reviews.htm
- Stairville MH-100 Beam specifications (8 deg, 36 single-color LEDs) and test (220 deg tilt, image on surfaces): https://m.thomann.de/gb/3DView_AR_325876.html and https://www.bonedo.de/artikel/einzelansicht/stairville-mh-100-beam-36x3w-led-test.html
- Stairville MH-110 Wash specifications (7 x 10 W RGBW, 15 deg): https://www.thomann.de/ie/stairville_mh_110_wash_led_moving_head.htm
- Eurolite LED CLS-9 QCL RGBW 9x8W 12 deg specifications: https://steinigke.de/en/mpn51913888-eurolite-led-cls-9-qcl-rgbw-9x8w-12.html
