# Music Mode - Visual Options Catalog

Version 1.1 - 2026-12-25

Companion documents: **Music Mode Visuals Concept v1.2** (referred to as **VC**) and **Music Mode Lighting Concept v1.1** (**LC**).
Purpose: every visual option of the Music Mode (scenes, accents, camera moves, effects, transitions, compositions, color treatments, motion bindings, surface distributions, text styles, looks, responses to DJ effects), what it looks like, and where and when it is used, depending on what is known about the music and the room.

---

## Contents

0. How to read this catalog
1. What the software knows
2. How options are chosen
3. Default mapping from music to image
4. Scene families
5. Accent hooks
6. Camera moves
7. Image effects
8. Transitions
9. Compositions
10. Color treatments
11. Motion bindings
12. Surface distributions
13. Text styles
14. Looks
15. Responses to DJ effects
16. Option pools per section
17. Option pools per genre family
18. What each information level unlocks
19. Priorities
20. Option counts

---

## 0. How to read this catalog

- All rules of VC apply to every option: flash limits, pattern guard, brightness caps, motion comfort, energy gating, budgets, coupling with the lights, text legibility. No option can override them.
- The options of VC 7.1-7.5, 13.4 and 22 are part of this catalog under the same names (marked with *).
- Keywords MUST, SHOULD, MAY as in LC.

Abbreviations:

| Abbreviation | Meaning |
|---|---|
| SIL, INT, VER, PRE, BLD, DRP, CHO, GRV, BRK, BRG, SOL, OUT | sections SILENCE, INTRO, VERSE, PRE_CHORUS, BUILD, DROP, CHORUS, GROOVE, BREAKDOWN, BRIDGE, SOLO, OUTRO (LC 6.2) |
| BLD-A / BLD-B / BLD-C | build phases gather / intensify / suck (LC 11.5) |
| E0-E5 | energy bands (LC 10, VC 9) |
| P1 / P2 / P3 | priority (Section 19) |
| CLK, BND, SEC ... | what the software knows (Section 1) |

Flags:

| Flag | Meaning |
|---|---|
| PG | regular pattern: the pattern guard applies (VC 20.2) |
| MC | camera or image motion: motion comfort limits apply (VC 20.4) |
| FL | can produce a flash: counted together with the strobes when it changes a large area (VC 15.3, 20.1) |
| APL | bright by nature: the brightness cap is the limiting factor (VC 7.7) |
| NEEDS | cannot be used without the information named in the row |

Character tags (used when choosing, Section 2): **calm / driving**, **warm / cold**, **round / angular**, **organic / digital**, **dark / bright**.

---

## 1. What the software knows

Everything the software knows about the music, the mix, the lights and the room, with the short codes the options use. "Known from" says which situation provides it (information tiers T0-T4 of LC 5; the metadata-and-mixer mode MM0-MM2 of VC 5.4).

| Short code | Information | Known from |
|---|---|---|
| CLK | tempo, beat, position in the bar | DJ player or playlist (T1); estimated from live audio (T0, less reliable) |
| PHR | phrase grid: which bar of the phrase, phrase starts | counted from CLK (T1), exact from analysis (T2) |
| BND | loudness of sub, low, mid and high frequencies right now, brightness of the sound | live audio (T0); not in the metadata-and-mixer mode |
| ONS | kick, snare and hi-hat hits right now, how much the sound changes | live audio (T0); not in the metadata-and-mixer mode |
| NRG | energy now, its trend, energy band E0-E5 | always (from audio, analysis, or estimated from metadata) |
| SEC | section of the song, how far into it, bars to the next section, build phase | analysis (T2); guessed at T0-T1 |
| EVT | events: drop hit, build, riser, downlifter, fill, cut, impact, vocals in and out, key change, solo, breakdown | planned from analysis (T2+), or detected the moment they happen (T0) |
| WAV | waveform and energy of the whole track, also of the bars still to come | analysis (T2) |
| CUE | cue points with names | analysis (T2) |
| KEY | key, major or minor, key changes | track tags (T1), analysis (T2) |
| STM | how active drums, bass, vocals and other instruments are over time | deep analysis with stems (T3) |
| SON | exact kick, snare, hi-hat and percussion hits | deep analysis (T3) |
| HKS | hooks: repeating melodies and voices with their notes and pitch | deep analysis, Stem Mixer packages (T3) |
| PAT | which parts of the song repeat | deep analysis, Stem Mixer packages (T3) |
| ROL | size and role of a section: fake drop, first, main, final | deep analysis, Stem Mixer packages (T3) |
| CHR | character: arousal, valence (happy or sad), aggressiveness, danceability, half time, moods, warmth | deep analysis (T3); before that estimated from genre and key |
| VOC | whether vocals are audible now | estimated (T0), exact with stems (T3) |
| GEN | genre family and light style | track tags (T1), analysis, or set by the operator |
| MET | title, artist, album, release year, rating, tags, comment, rekordbox color bank, length | track tags (T1) |
| ART | main colors of the cover art | when a cover exists |
| LYR | lyrics with line timing | when lyrics are found |
| WRD | lyrics with word timing | when word-timed lyrics are found |
| ANN | the operator's notes per track | annotations (T4) |
| MIX | faders, crossfader, EQ, filter, loops, which deck is audible | DJ mixer and players |
| DFX | DJ effects: which one, how strong, its beat length | DJ mixer and players |
| XFD | how the DJ moves from one track to the next, and how far along | DJ mixer, or detected (LC 17) |
| LFB | what the lights do right now: colors, brightness, beam directions, flashes, strobes, the current light look | always |
| PIX | the picture running on the LED bars | always |
| PAL | the colors of the show (P1, P2, P3, ACC, FLOOR) | always |
| POS | where the screens, the lights and the DJ are in the room | room setup (layout L1+) |
| ATM | haze or fog in the room | setup |
| OPS | the operator: buttons, moments, texts, logos, countdowns | any time |
| REQ | approved song requests with their message | song request app |
| ARC | the night: time since the start, tracks played, clock time, phase of the night (LC 14.2) | always |
| VEN | venue profile and which screens exist | setup |

An information counts as known when it is reliable enough (confidence 0.5 or more, VC 5.2). An option that NEEDS unknown information is not used; an option that is only better with it runs without that part.

---

## 2. How options are chosen

### 2.1 What must fit

An option is used only if all of these hold:

1. the information it NEEDS is known;
2. the current section is one of its sections and the energy band is in its range (the section cards of VC 10 can narrow this, never widen it);
3. the venue allows it (VC 17) and the screen type can show it (no fine detail on coarse LED walls, no text on mapped objects);
4. in safe mode options flagged FL are not used and options flagged PG or MC only at half strength; with strict camera comfort, MC options keep the strict limits (VC 20.4);
5. its budget allows it and it was not used too recently (VC 14.2, LC 14.4).

### 2.2 What is preferred

Among the options that fit, these decide, from strongest to weakest:

1. **The operator**: a lock or a note per track always wins; options the operator removed are never used.
2. **Repeated parts**: a part of the song that repeats (PAT) gets the same option as the first time, so the audience recognizes it.
3. **The track world**: options already chosen for this track at its start (VC 12.3) keep the track consistent.
4. **Genre**: options in the genre's pool (Section 17); when the genre is unknown or universal, the light style decides: CLUB = HOUSE, DARK = TECHNO, MELODIC = TRANCE, FESTIVAL = EDM, POP = POP, CONCERT = ROCK, URBAN = HIPHOP, CALM = BALLAD.
5. **Character**: options whose character tags fit the music: calm or driving to arousal, warm or cold to valence and warmth, round or angular to aggressiveness, organic or digital to genre and sound (VC 8).
6. **Richer information**: options that make more of the known information visible are preferred, so stems, hooks or word-timed lyrics show on screen when they exist.
7. **The lights**: options that fit the current light look and the coupling mode (VC 15).
8. **Era**: for POP, ROCK, PARTY, RNB_SOUL and HIPHOP, options that fit the release year (Section 3).
9. **Freshness**: options not used in the last three tracks.

Ties are decided by the track's seed, so the same track looks the same each time (VC 12.3) unless variety mode is on.

### 2.3 When choices are made

| Choice | When |
|---|---|
| Track world: scene and variant per section group, camera style, 2-4 effects, text style, color treatment | when the track takes over, or when it is loaded with analysis (T2+) |
| Scene of a section | at the section boundary; without sections (T0, T1) at a phrase start after a clear energy change |
| Camera move, effect pair, composition | at phrase starts, as small or big variation (VC 12.2) |
| Accents | per event, on the musical grid (VC 11) |
| Transition | together with the change it serves |
| Text style | per text, by its type and the section |

### 2.4 When information disappears

The scene stays; only what drives it changes, smoothly over 2 beats: stem-driven motion falls back to frequency bands, planned events to detected events, section-based choices to energy-based ones, lyrics to no lyrics, light colors to the show palette.

---

## 3. Default mapping from music to image

These defaults apply to every option unless its row says otherwise. They extend VC 8.

| Information | In the image |
|---|---|
| CLK tempo | motion: one segment, ring, grid cell or wave per beat or per bar |
| CLK beat | pulses, rotation steps, step positions |
| PHR | variations, camera path segments, faster camera in the last bar of a phrase |
| NRG energy and band | density, number of layers, brightness up to the cap, camera speed, cut rate, number of accents (VC 9) |
| NRG rising / falling | rising: push in, elements converge, view narrows; falling: pull back, open up, slow down |
| SEC section | which world of the track (calm, peak, breakdown), camera style, transition style |
| SEC build progress, bars to the next section | contraction, faster motion, colors collapse, edges darken; the drop world is prepared 2 bars ahead |
| EVT drop hit, impact | HIT, SHOCKWAVE, BURST; transitions FLASH_CUT, ZOOM_THROUGH, SHATTER |
| EVT riser / downlifter | rising motion (REVEAL_RISE, CRANE up) / falling motion (CRANE down, PULL_BACK) |
| EVT fill | STUTTER, BEAT_SWAP, GAP on the last beat |
| EVT cut | CUT_BLACK, GAP, FREEZE |
| EVT vocals in / out | text on / off, vocal glow, focus moves to the subject |
| EVT key change | KEY_CHANGE_LIFT look |
| EVT solo | SOLO_SPOT look |
| WAV | terrain and skylines shaped by the bars still to come; the next drop is visible on the DJ monitor |
| KEY major / minor | major: lighter, more open; minor: darker, more empty space; harmonic colors as LC 9.2.4 |
| STM | drums drive rhythmic elements, bass drives large forms, vocals drive the glow of the main subject, other instruments drive melodic elements |
| SON | kick to PULSE, BOUNCE, ZOOM_PUNCH; snare to SLICE, EDGE_FLASH, COLOR_POP; hi-hat to SPARKLE; percussion to RIPPLE and small bursts |
| HKS | MELODY_TRACE, PIANO_ROLL, hook accents; higher notes higher up and lighter |
| PAT | same part: same scene, same camera path; variant of the part: only colors and small details change |
| ROL | fake drop: TEASE look; first, main, final: escalation steps 1, 2, 3 |
| CHR arousal | speed, contrast, saturation, cut rate, number of accents |
| CHR valence, warmth | warm or cold, round or angular options; lightness of the main color |
| CHR aggressiveness | more GLITCH, EDGE, CHROMA; angular options |
| CHR danceability | depth of BOUNCE, KICK_PUMP, OFFBEAT_BOUNCE |
| CHR half time | camera and flow at half speed |
| CHR moods | euphoric: bright and open; dark: dark and one color; dreamy: soft focus; aggressive: angular |
| GEN | genre pools (Section 17) and VC 16 profiles |
| MET release year | era looks (POP, ROCK, PARTY, RNB_SOUL, HIPHOP only): up to 1979 OIL_LIGHTS, VINTAGE_FILM, GRAIN; 1980-1989 SYNTHWAVE, EIGHTIES, SCANLINES; 1990-1999 ACID_LINES, CRT, VHS; 2000-2009 Y2K_POP, chrome LIQUID |
| MET tags | "warm up", "peak time", "closing", "vocal", "instrumental", "classic", "sing along" steer energy, text and looks |
| MET rating | tracks rated 4-5 get budgeted special options first (FIREWORKS, LOGO_STING, CELEBRATION) |
| MET rekordbox color bank | Cool: COLD_SHIFT; Natural: FULL_PALETTE; Hot: ACCENT_ON_BLACK; Subtle: MONO_P1; Warm: WARM_SHIFT; Vivid: FULL_PALETTE, more saturated; Club1 and Club2: club pools |
| CUE | named cues work like the operator's notes (VC 19.2) |
| ART | ARTWORK_TINT color treatment (weak) |
| LYR, WRD | text styles (Section 13); word timing allows KARAOKE and BIG_WORD |
| ANN | the operator's choices per track (scene, hook line, lyrics off ...) |
| MIX | split images and transitions during blends; EQ and filter shape the image (VC 5.4.7) |
| DFX | Section 15 |
| LFB | RIG_ECHO, BEAM_CATHEDRAL, mirror ball spot colors, screen colors close to the light colors (VC 7.6), calm screens during strobes |
| PIX | DANCE_FLOOR, mapped objects and RIG_ECHO show the LED bar pictures |
| POS | waves and bursts start at the DJ, images travel across the screens by their position, lightning jumps between screens |
| ATM | GOD_RAYS, LASER_SIM and BEAM_CATHEDRAL look like they are in haze; thin bright lines can make real projector rays visible (VC 6.4) |
| OPS | texts, moments, logos, locks |
| REQ | REQUEST_CARD |
| ARC | looks WARMUP, PEAK_TIME, AFTERHOURS, SUNRISE, CLOSING; nothing repeats too often over the night |

---

## 4. Scene families

A scene family is a generative world (VC 7.1). Each has variants (A, B, C ...) with their own geometry, camera vocabulary and texture, the standard parameters of VC 7.1, and the accent hooks of Section 5 it supports (PULSE, HIT, SHOCKWAVE, SPARKLE and FREEZE are mandatory for every family). "Data use" says what drives the scene with live information first, then what richer information adds. At most four of these drive a scene at the same time (VC 5.2); they are picked by what the software knows.

Families marked with * are the existing VC families (IDs unchanged).

### 4.1 Calm and atmospheric

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| VOID* | near-black space with faint dust or haze; optionally one point or one line | A dust, B single line, C point light, D slow fog banks | calm, cold, dark | - | overall presence to dust density; beat pulse to the breath of the point (CLK); target of BLACK_SUCK (EVT) | SIL, INT, BRK, BLD-C, OUT; E0-E2; all families, favored by TECHNO, AMBIENT | P1 | - |
| FLUID* | ink, smoke or liquid advection | A ink in water, B smoke, C marbled oil | calm, organic, round | - | low-mid flow drives the ink; kick hits to dye injection; KEY change and chord changes to a color swell; STM other to a second dye | INT, VER, BRK, OUT; E0-E3; TRANCE, BALLAD, AMBIENT, RNB_SOUL | P1 | - |
| COSMOS* | nebulae, star fields, planets | A nebula, B star field drift, C ringed planet, D galaxy | calm, cold | - | overall flow to drift; release after a hit to a star burst; CHR valence to nebula warmth; SEC build progress to star approach | INT, BRK, BRG, OUT, DRP of melodic tracks; E0-E4; TRANCE, AMBIENT, ORCHESTRAL, melodic TECHNO | P1 | MC (approach) |
| FRACTAL* | zooming fractal structures | A escape-time zoom, B mirrored IFS, C fractal flame | calm, mysterious | - | overall flow to zoom; CHR valence to palette offset; PHR phrase start to a new zoom target | BRK, INT, OUT; E0-E3; AMBIENT, psy TRANCE | P1 | PG, MC (zoom) |
| ORGANIC* | waves, caustics, clouds, aurora | A ocean waves, B caustics, C clouds, D aurora | calm, warm, organic | - | low-mid flow to waves; VOC to glow; CHR arousal to wave height | INT, VER, BRK, OUT; E0-E3; BALLAD, LATIN_AFRO, RNB_SOUL, AMBIENT | P1 | - |
| BOKEH | out-of-focus light discs drifting slowly | A warm candles, B city lights at night, C colored festival lights | calm, warm, round | - | hi-hat density to twinkle; mid level to disc size; VOC to a focus pull; KEY mode to warm or cool discs | VER, BRK, OUT, SIL; E0-E2; BALLAD, RNB_SOUL, slow POP; weddings and FIRST_DANCE | P1 | - |
| EMBERS | glowing sparks rising from below on black | A campfire sparks, B ash snow, C golden dust | calm, warm, organic | - | bass presence to spawn rate; high hits to flicker; tension to rise speed; EVT RISER to acceleration | INT, BLD-A, BRK, OUT; E0-E3; ROCK, BALLAD, ORCHESTRAL, intros of HARD | P1 | - |
| RAIN | rain streaks and ripples on a dark surface | A rain on glass, B rain on water, C neon rain | calm, cold | - | hi-hat density to drop rate; kick hits to one large ripple; CHR valence low to heavier rain | VER, BRK, OUT; E1-E3; HIPHOP, RNB_SOUL, BALLAD, liquid DNB | P2 | - |
| UNDERWATER | light shafts, caustics and bubbles in deep water | A deep blue, B reef colors, C dark abyss with plankton | calm, organic, cold | - | bass level to shaft intensity; mid hits to bubbles; DFX low-pass ("underwater" response) makes it the natural target scene | BRK, INT; E0-E2; AMBIENT, TRANCE, deep HOUSE; response to a long low-pass filter | P2 | - |
| HORIZON | minimal horizon line with a sun, moon or ring and a gradient sky | A sunset, B moonrise, C eclipse ring | calm, warm | - | NRG to the height of the sun; SEC build progress to rise; release after a hit to the full disc; CHR valence to sunset (high) or night (low) | INT, BLD, CHO of ballads, OUT; E0-E3; BALLAD, POP, TRANCE; SUNRISE look | P1 | - |

### 4.2 Geometric and architectural

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| GEOMETRY* | wireframes, polyhedra, lines, planes; often monochrome | A wire polyhedron, B line planes, C plane shards | driving, angular, cold, digital | - | kick hits to scale punch; snare hits to edge flash; hi-hat density to line jitter; SON makes kick and snare exact | GRV, DRP, BLD; E2-E5; TECHNO, HARD, ROCK, minimal | P1 | PG |
| LATTICE* | endless grids, truss structures, terrain grids with horizon | A terrain grid, B truss grid, C floor grid | angular, digital | - | bass level to terrain height; beat phase to scroll; WAV builds the terrain from the per-beat preview ahead of the playhead | GRV, VER, CHO; E2-E4; HOUSE, electro, synth POP | P1 | PG |
| KALEIDO* | mirror-symmetric mandalas and ornaments | A mandala, B prism, C rose window | driving, round | - | beat phase to rotation (comfort cap); mid level to petal size; HKS notes light single petals | CHO, DRP, GRV; E2-E5; PARTY, psy TRANCE, POP | P1 | PG, MC |
| MONOLITH | one large object (slab, sphere, ring) in a void, lit dramatically | A slab, B sphere, C ring portal | calm to driving, angular, dark | - | kick hits to a surface ripple; tension stops the rotation and narrows the light; EVT DROP_HIT opens or shatters the object; LFB lights it in the color of the real lights | INT, BLD, BRK, DRP of TECHNO; E1-E5; TECHNO, melodic TECHNO, ORCHESTRAL | P1 | - |
| CUBE_FIELD | a field of cubes or columns rising and falling | A column city, B floating cubes, C equalizer field | driving, angular, digital | - | band levels per band to column heights (BND); kick hits to a wave from the center; POS starts the wave at the DJ point; WAV shows the next bars as the far rows | GRV, DRP, CHO; E2-E5; HOUSE, EDM, TECHNO | P1 | PG |
| CRYSTAL | refractive crystals growing and turning | A ice, B gemstones, C prism shards | cold, angular, bright | - | high flow to growth; hi-hat density to glints; KEY mode: major clear, minor smoky | BRK, PRE, CHO of POP, INT; E1-E4; TRANCE, POP, ORCHESTRAL | P2 | - |
| VORONOI | cell structures that breathe, crack and regroup | A organic cells, B cracked earth, C stained glass | organic or angular | - | bass level to cell breathing; snare hits to cracks; PAT pattern id to the cell layout seed (repeats look the same) | VER, GRV, BRK; E1-E4; universal, RNB_SOUL, LATIN_AFRO | P2 | - |
| CIRCUIT | circuit traces lighting up as signals travel | A green and gold board, B neon traces, C data city map | digital, angular | - | kick hits to pulses along traces; hi-hat density to sparks; STM drums and bass drive separate trace sets; HKS notes travel as signal packets | GRV, VER, BLD; E2-E4; TECHNO, electro, DNB | P2 | - |
| ORBITALS | spheres orbiting a center like atoms or planets | A atom, B planet system, C pendulum wave | round, calm to driving | - | one orbit per band (BND) or per stem (STM); kick hits to a nucleus pulse; HKS pitch to orbit radius | VER, GRV, BRK; E1-E4; HOUSE, POP, melodic TECHNO | P2 | - |
| SPIRAL | rotating spiral arms, vortex | A galaxy arms, B vortex, C hypnotic spiral (restricted variant) | driving | - | beat phase to rotation (capped); SEC build progress to tightening | BLD, DRP of psy TRANCE; E3-E5; TRANCE, HARD | P3 | PG (strict), MC |

### 4.3 Motion and speed

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| TUNNEL* | flight through rings, corridors or tubes | A ring tunnel, B square corridor, C organic tube, D light tunnel | driving, cold | - | overall flow to flight; kick hits to ring flash; SEC build progress to speed; LFB TECHNO_TUNNEL look to the partner variant | BLD, DRP, GRV; E2-E5; EDM, TECHNO, DNB, HARD, TRANCE | P1 | MC, PG (rings) |
| WARP | hyperspace star streaks | A star streaks, B jump to light speed, C particle storm | driving, cold, bright | - | NRG to speed; SEC build progress to streak length; EVT DROP_HIT to the jump | BLD, DRP; E3-E5; EDM, TRANCE, DNB | P1 | MC |
| CITY_FLY | flight over abstract night city blocks | A neon city, B wire city, C floating islands | driving, digital | - | kick hits to window lights; beat phase to street-light passing; WAV gives the skyline ahead the shape of the coming bars | GRV, DRP, CHO; E2-E5; DNB, HOUSE, HIPHOP, synth POP | P2 | MC |
| CANYON | flight through valleys and canyons | A desert canyon, B ice valley, C wire terrain | driving, organic | - | NRG to speed and altitude; EVT DOWNLIFTER to a dive; EVT RISER to a climb | BLD, DRP, OUT; E2-E5; TRANCE, melodic TECHNO, ROCK | P3 | MC |

### 4.4 Energy and celebration

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| PARTICLES* | swarms, fountains, explosions in flow fields | A swarm, B fountain, C confetti, D starburst | driving, organic | - | hits to bursts; hi-hat density to sparkle; mid flow to flow; STM gives one particle group per stem | DRP, CHO, GRV and most other sections; E1-E5; universal | P1 | - |
| LIQUID* | metaballs, chrome blobs | A chrome, B neon goo, C mercury drops | round, warm | - | bass level to blob size; VOC to sheen; CHR danceability to wobble | VER, CHO, GRV; E1-E4; POP, HOUSE, RNB_SOUL, HIPHOP | P1 | - |
| FIREWORKS | rockets and bursts over a dark sky | A classic, B ring bursts, C golden willow | driving, warm, bright | - | EVT DROP_HIT and CHORUS hits to big bursts (budgeted like a hit variant); kick hits to small bursts; hi-hat density to crackle; OPS moments COUNTDOWN and CELEBRATION | hits of DRP and CHO, celebrations; E3-E5; PARTY, POP, EDM; NEW_YEAR, BIRTHDAY looks | P1 | FL (big bursts), budgeted |
| LIGHTNING_ARC | electric arcs and branching lightning | A storm sky, B tesla coils, C plasma globe | driving, angular, cold | - | snare hits and EVT IMPACT to strikes (small area); LFB LIGHTNING look strikes on the same frame as the lights; POS lets arcs jump between surfaces | BLD, DRP, storm breakdowns; E3-E5; HARD, BASS, ROCK | P2 | FL |
| PLASMA | flowing colored plasma fields | A smooth plasma, B lava lamp, C electric plasma | round, warm, bright | - | overall flow to flow; mid level to contrast; colour variance slider to hue spread | GRV, CHO; E1-E4; PARTY, retro, psy TRANCE | P1 | APL |
| FIRE | stylized flames and heat | A flame wall, B fire ring, C blue gas flame | driving, warm | - | bass level to flame height; kick hits to flares; CHR aggressiveness to roughness | DRP, CHO of ROCK, BLD; E3-E5; ROCK, HARD, HIPHOP, LATIN_AFRO | P2 | APL, FL (flares) |
| DISCO_BALL | a mirror ball with moving reflection spots on dark walls | A classic ball, B spot field without the ball, C gold ball | warm, round | - | beat phase to slow rotation; hi-hat density to glints; LFB gives the spots the colors of the real lights | GRV, CHO; E2-E4; disco HOUSE, PARTY, POP; RETRO_DISCO partner | P1 | PG (spots) |
| LASER_SIM | virtual laser fans, beams and sheets (on screen only; the rig has no lasers) | A fan, B tunnel of beams, C liquid sky sheet | driving, angular, cold | - | kick hits opens the fan; hi-hat density to scanning; SEC build progress to convergence; ATM makes the beams brighter "in haze" | BLD, DRP, GRV; E3-E5; EDM, TRANCE, TECHNO, HARD | P2 | PG (fans), MC |

### 4.5 Digital and raw

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| GLITCH* | digital noise, scanlines, block displacement | A block glitch, B scan noise, C corrupted geometry | driving, angular, digital | - | snare hits to slices; bass level to displacement; CHR aggressiveness to amount | accents in DRP, GRV of BASS; E3-E5; BASS, HIPHOP, HARD, DNB | P1 | FL (large blocks) |
| ASCII | the image of another scene drawn as text characters | A green terminal, B dense mono, C colored characters | digital | - | brightness of the underlying scene to characters; title or lyric words appear inside the grid (MET, LYR) | GRV, VER; E1-E4; electro, TECHNO, HIPHOP | P2 | PG (low contrast only) |
| DATA_STREAM | streams of abstract data bars, numbers and graphs | A data rain, B dashboard art (tempo, energy, bands as graphs), C barcode flow | digital, cold | - | live values (BND, NRG, CLK) as real-time graphs; GEN and MET tags as labels | GRV, BLD; E2-E4; TECHNO, electro | P3 | PG |

### 4.6 Retro and era

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| SYNTHWAVE | 80s sunset sun, grid road, wire mountains | A sunset drive, B night chrome, C pastel | warm, digital | - | beat phase to grid scroll; kick hits to the stripes of the sun; MET year 1980-1989 and tags like "80s", "synth", "retro" raise its score | GRV, CHO, VER; E2-E4; synth POP, 80s POP, electro, HOUSE | P1 | PG (grid) |
| DANCE_FLOOR | a lit dance floor seen from above | A 70s disco floor, B LED floor, C checker pulses | warm, driving | - | kick hits to a tile wave from the center; PIX shows the same picture as the LED bars; POS starts waves at the DJ point | GRV, CHO; E2-E4; disco HOUSE, PARTY, POP | P2 | PG (tiles) |
| OIL_LIGHTS | 60s and 70s liquid light show (oil and colored water on a projector) | A psychedelic, B soft pastel, C dark amber | organic, warm | - | low-mid flow to flow; kick hits to a press pulse; MET year up to 1979 raises its score | VER, CHO, SOL; E1-E4; ROCK, classics, oldies PARTY | P2 | APL |

### 4.7 Music made visible

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| SPECTRUM* | stylized audio display (bars, rings, ribbons) | A bars, B ring, C mirrored bars | digital | BND (or MIX meters) | band levels per bar | accent only, max 1 phrase as main image (VC 7.1); E1-E4; retro, PARTY | P1 | PG |
| WAVEFORM | the track's waveform as a scrolling ribbon or landscape with the playhead | A ribbon, B 3-band colors like a DJ player, C circular | digital | WAV | shape from the per-beat 3-band preview; the playhead is the real position (CLK), so the coming drop is visible before it arrives | GRV, BLD; E1-E4; universal; first choice for the DJ monitor background | P1 | - |
| RIDGELINE | stacked lines of spectrum history, like mountain ridges | A white on black, B colored, C perspective | calm, cold | - | BND history frame by frame; with WAV the ridges show past and future bars | BRK, VER, INT; E1-E3; TECHNO, AMBIENT, indie | P2 | PG (line stack) |
| PAD_GRID | a grid of pads that light with the drums, like a drum machine | A 4x4 pads, B 16-step sequencer, C round pads | digital, driving | ONS or SON | SON kick, snare, hat, perc light their own pads; CLK beat in bar moves the step; at T0 ONS | GRV, DRP; E2-E4; HOUSE, HIPHOP, TECHNO | P2 | PG |
| PIANO_ROLL | the hook notes as moving bars on a pitch axis | A piano roll, B falling notes, C rising notes | round | HKS | note time, length, pitch and strength to bars; on only while the lights play the hook | CHO, DRP of melodic tracks, SOL; E2-E4; TRANCE, POP, HOUSE | P2 | - |
| STEM_ORBS | one object per stem (drums, bass, vocals, other) breathing with it | A four orbs, B four rings, C four color fields | round | STM | stem activity to size and glow; SON to pulses; VOC to the vocal orb | VER, GRV, BRK; E1-E4; universal | P2 | - |
| OSCILLOSCOPE | an XY scope drawing Lissajous figures | A green scope, B colored figures, C 3D figures | digital, cold | - | overall level to amplitude; the figure ratio changes per phrase (PHR); BND shape the curve at T0 | BRK, VER, INT; E1-E3; TECHNO, AMBIENT, electro | P3 | PG |

### 4.8 Room and rig

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| RIG_ECHO* | a virtual room whose beams mirror the real lighting | A room view, B front view, C abstract beams | depends on the rig | LFB | real beam directions, colors and strobe events (VC 15.6) | E2-E5; TECHNO, EDM, HARD, ROCK | P1 | - |
| BEAM_CATHEDRAL | still virtual beams forming arches and naves in haze | A gothic arches, B fan of light, C sky searchlights | calm, cold | - | LFB colors; tension makes the beams converge, release after a hit opens them; ATM gives denser haze | BRK, BLD-A, INT; E1-E3; TRANCE, ORCHESTRAL, melodic TECHNO; BREAKDOWN_CATHEDRAL look | P2 | - |

### 4.9 Typography and graphics

| ID | Shows | Variants | Character | Needs | Data use | Use | P | Flags |
|---|---|---|---|---|---|---|---|---|
| TYPO_SCENE* | kinetic typography as the main image | A hook wall, B word cloud, C big words | depends on the text | LYR, MET or OPS | lyric lines and words (WRD), title and artist, operator texts | E1-E4; POP, PARTY, events | P1 | text rules (VC 13.6) |
| LOGO_SCENE | the operator's logo as the main image, built from lines or particles and lit by the show | A line drawing, B particles, C extruded chrome | - | OPS logo asset | kick hits to pulse; EVT DROP_HIT to a logo sting (budgeted) | IDLE, INT, hits of DRP (budgeted), OUT; E0-E4; EVENT, CLUB | P2 | - |
| POSTER | a graphic gig-poster layout with big title and artist and bold shapes | A Swiss grid, B brutalist, C retro print | - | MET | title, artist, year and genre set the layout; PAL colors; kick hits shifts the shapes | INT at track start, OUT, between tracks; E0-E3; POP, ROCK, HIPHOP | P2 | text rules |

---

## 5. Accent hooks

Accents are short responses to events. Every scene family implements every hook it supports in its own way (VC 7.2). They are fired by the events below, within the accent rate of the energy band (VC 9) and the caps of VC 11.2.

| ID | What happens | Fired by | Use | P | Flags |
|---|---|---|---|---|---|
| PULSE* | small emphasis: brighten, swell, glow | beat pulse (CLK), kick hits (ONS, SON) | E1-E5, all sections with a beat | P1 | - |
| HIT* | strong one-shot accent | EVT DROP_HIT, CHORUS hits, IMPACT; LFB light accents of class R3 | E3-E5 | P1 | FL (large luminance change) |
| SHOCKWAVE* | expanding wave from a point | EVT DROP_HIT, IMPACT; kick hits at E4-E5; origin = DJ point (POS) or a light accent that travels outward from the DJ | E3-E5 | P1 | - |
| SPARKLE* | fine high-frequency glints | hi-hat density, high hits, SON hat | E1-E5 | P1 | - |
| FREEZE* | time stop for at most 1 beat | EVT CUT, beat stops (HIPHOP), last beat of a fill | E2-E5 | P1 | - |
| BURST | particles or fragments thrown out from a point | kick hits at E4+, snare hits in BASS, EVT DROP_HIT | E3-E5 | P1 | - |
| ZOOM_PUNCH | instant zoom in, eased back over one beat | kick hits on downbeats at E4-E5; snare hits in HIPHOP | E4-E5 | P1 | MC |
| BOUNCE | squash and stretch of the main subject | kick hits; depth from CHR danceability (>= 0.6 full) | E2-E4 grooves | P1 | - |
| COLOR_POP | main subject jumps to ACC for half a beat | snare hits, phrase starts (PHR), EVT VOCAL_IN | E2-E5 | P1 | FL (large area and luminance jump) |
| SLICE | horizontal bands of the image shift and snap back | snare hits (BASS, HIPHOP, HARD); DJ scratching | E3-E5 | P1 | - |
| EDGE_FLASH | outlines light up | snare hits; hat rolls; LFB strobe hits (COMPLEMENT coupling) | E3-E5 | P1 | FL (area-limited) |
| RIPPLE | local ripple distortion at a point | kick hits in LIQUID, ORGANIC, UNDERWATER; SON perc | E1-E4 | P2 | - |
| SPLIT | the image splits along an axis and snaps back | snare hits on beats 2 and 4 at E4; XFD BASS_SWAP | E4-E5 | P2 | - |
| GAP | a black gap of 1/8 to 1/4 beat | EVT CUT, end of a fill, beat stops | E3-E5 | P2 | FL (from high APL) |
| STAMP | a graphic shape (ring, logo, word) stamped on the beat | phrase starts; EVT DROP_HIT with LOGO_STING; HKS hook words | E2-E5 | P2 | - |

---

## 6. Camera moves

Camera moves apply to scenes with depth (3D worlds). Flat scenes use ZOOM_2D, BREATHE and BEAT_STEP. Speeds come from the feel tempo (VC 7.3); comfort caps from VC 20.4.

| ID | Movement | Driven by | Use | P | Flags |
|---|---|---|---|---|---|
| STATIC* | no movement | - | graphic looks, text moments, E0 | P1 | - |
| DRIFT* | very slow float | overall flow | SIL, INT, BRK; E0-E2 | P1 | - |
| DOLLY* | forward flight | CLK (segment per beat or bar), NRG | BLD, DRP, GRV | P1 | MC |
| ORBIT* | circling around the subject | beat phase | CHO, GRV | P1 | MC |
| CRANE* | vertical rise or fall | NRG trend; EVT RISER (up), DOWNLIFTER (down) | PRE (up), OUT (down) | P1 | - |
| PUSH_IN* | slow approach, field of view narrowing | SEC build progress, tension | BLD, PRE | P1 | - |
| PULL_BACK* | slow retreat, opening the view | NRG falling, SEC breakdown | BRK, OUT | P1 | - |
| SNAP* | instant jump to a new angle | downbeats, phrase starts | cuts at E3+ | P1 | - |
| SHAKE* | short impact shake | EVT DROP_HIT, IMPACT | E5 hits only, max 1/2 beat | P1 | MC |
| TRACK | lateral glide | overall flow; direction flips on phrase starts | VER, GRV | P1 | MC |
| ARC | partial orbit of 30-90 degrees, then hold | phrase starts | CHO, GRV, VER | P1 | MC |
| TILT | slow tilt up or down | NRG trend; EVT RISER | INT (up), OUT (down) | P1 | - |
| ZOOM_2D | slow zoom of a 2D scene | NRG, SEC build progress | all 2D scenes | P1 | MC (fast zooms) |
| BREATHE | slow scale in and out with the phrase or the arousal curve | PHR, CHR arousal curve | BRK, BALLAD, AMBIENT | P1 | - |
| BEAT_STEP | stepwise moves on beats or bars instead of smooth motion | CLK; speed slider sets the step | GRV, DRP of TECHNO and HOUSE | P1 | - |
| HANDHELD | very subtle organic camera noise | arousal | ROCK, acoustic, BALLAD | P2 | - |
| FOLLOW | the camera follows one element (a hook particle, an orb) | HKS notes, STM | SOL, CHO | P2 | MC |
| FLY_THROUGH | a path through objects of the scene | CLK, NRG | GRV, DRP | P2 | MC |
| REVEAL_RISE | rise from below an edge to reveal the horizon or the subject | EVT RISER, phrase start before CHO | PRE, INT | P2 | - |
| DOLLY_ZOOM | push in while widening the view (vertigo effect) | EVT BUILD phase C | the last bars of BLD, max once per track | P2 | MC, budgeted |
| RACK_FOCUS | focus shifts between foreground and background | EVT VOCAL_IN / VOCAL_OUT, VOC | VER, BRK | P2 | - |
| TOP_DOWN | slow view from straight above | - | GRV of DANCE_FLOOR, CUBE_FIELD, CITY_FLY | P2 | - |
| SPIRAL_IN | approach on a spiral path | SEC build progress | BLD-B, E3-E4 | P3 | MC |
| ROLL | slow roll around the view axis | overall flow | psy TRANCE, E3-E4, only with camera comfort "normal" | P3 | MC (strict cap) |
| WHIP_PAN | very fast pan with motion blur, used as a cut | phrase starts | transitions in GRV, E4 | P3 | MC |

---

## 7. Image effects

At most two effects besides GRADE at the same time, effect strength follows the energy band, and CHROMA, ZOOM_BLUR, INVERT and SOLARIZE are accents, not states (VC 7.4).

| ID | Look | Driven by | Use | P | Flags |
|---|---|---|---|---|---|
| GRADE* | maps the scene onto the palette slots | PAL | always on | P1 | - |
| BLOOM* | glow around bright elements | NRG | E1-E5 | P1 | APL |
| FEEDBACK* | trails from previous frames | DJ echo and delay; BRK | BRK, echo-outs, psy | P1 | - |
| CHROMA* | RGB split | EVT DROP_HIT, snare hits, CHR aggressiveness | accents at E4-E5 | P1 | - |
| MIRROR* | two-way mirroring of the frame | POS symmetric stage | PARTY, psy | P1 | PG |
| PIXELATE* | mosaic | DJ crush or bitcrusher effect; era 1980s | retro, glitch accents | P1 | - |
| GRAIN* | film grain | DJ noise effect; MET year up to 1979; ROCK | ROCK, lo-fi | P1 | - |
| VIGNETTE* | darker edges | SEC build progress, text on screen | BLD, text moments | P1 | - |
| ZOOM_BLUR* | radial motion blur | EVT DROP_HIT, WARP jumps | hits, speed bursts | P1 | MC |
| EDGE* | outline extraction | DJ high-pass filter; TECHNO | HPF response | P1 | - |
| DEFOCUS* | blur | DJ low-pass filter; BRK | LPF response, dreamy breakdowns | P1 | - |
| THIN* | only fine structures remain | DJ high-pass filter | HPF response | P1 | - |
| STUTTER* | frame and phase repeat at the loop length | DJ roll and loop roll; EVT FILL | loop rolls, fills | P1 | - |
| TIME_STRETCH* | scene time slows down | DJ brake and spinback | brakes, dramatic stops | P1 | - |
| INVERT* | color and luminance inversion | E5 hits | E5 only, budgeted | P1 | FL |
| POSTERIZE | reduced color and luminance steps | CHR moods dark, aggressive; HIPHOP | GRV, VER | P1 | - |
| DUOTONE | the image in two palette slots only | GEN TECHNO, CHR valence low; lightingBank Subtle | VER, GRV | P1 | - |
| KALEIDO_FX | n-fold kaleidoscope of any scene | beat phase (segments rotate) | CHO, DRP of PARTY and psy | P1 | PG, MC |
| POLAR_WARP | the image wrapped into a circle or tunnel | SEC build progress | BLD, psy | P1 | MC |
| WAVE_WARP | sine displacement of the image | DJ flanger and phaser; low-mid level | GRV, BRK | P1 | - |
| LIGHT_LEAK | warm light leaks at the edges | CHR valence high, warmth; MET year up to 1999 | BALLAD, POP, ROCK | P1 | APL |
| GOD_RAYS | light shafts from bright parts | ATM; release after a hit | BRK, BLD-A, CHO of TRANCE | P1 | - |
| MOTION_BLUR | blur along the motion | NRG, camera speed | DRP, fast camera moves | P1 | - |
| COLOR_CYCLE | slow rotation through the palette slots | colour variance slider; EVT KEY_CHANGE (one step) | PARTY, psy; RAINBOW_PARTY palette | P1 | - |
| LETTERBOX | cinematic black bars top and bottom | ORCHESTRAL, BALLAD, text moments | INT, BRG, OUT | P1 | - |
| IRIS | circular mask opening or closing | SEC build progress (closing), release after a hit (opening) | BLD-C, start of DRP | P1 | - |
| HALFTONE | print dot pattern | MET year, POSTER scene | retro POP, posters | P2 | PG |
| DITHER | ordered dither with few colors | DJ crush effect; electro | retro, glitch | P2 | PG |
| SCANLINES | horizontal scanlines | MET year 1980-1999 | retro, CRT looks | P2 | PG (low contrast only) |
| CRT | curved screen, phosphor glow, slight flicker | MET year 1980-1999 | retro, ASCII, DATA_STREAM | P2 | PG |
| VHS | tape noise, color bleeding, tracking errors | MET year 1980-1999; HIPHOP | retro POP, HIPHOP | P2 | - |
| SLIT_SCAN | time displacement per line (rows show different moments) | overall flow | BRK, psy | P2 | - |
| DATAMOSH | motion vectors smear into the next image | XFD CUT, GLITCH_CUT | transitions in BASS, HIPHOP | P2 | - |
| PIXEL_SORT | pixels sorted by brightness into streaks | snare hits, CHR aggressiveness | accents in BASS, HARD | P2 | - |
| FISHEYE | strong lens distortion | kick hits (pulse of the distortion) | HIPHOP, BASS | P2 | MC |
| HEAT_HAZE | shimmering air distortion | FIRE scene; summer tags | LATIN_AFRO, FIRE | P2 | - |
| LENS_FLARE | lens flares from bright points | release after a hit, light accents (LFB) | CHO, TRANCE | P2 | APL |
| DEPTH_BLUR | depth-of-field blur (sharp subject, blurred surroundings) | VOC (subject sharp while vocals sing), RACK_FOCUS | VER, BALLAD | P2 | - |
| TILE | the frame repeated as a grid of tiles | beat phase (tile count steps) | PARTY, GRV | P2 | PG |
| SOLARIZE | partial luminance inversion | E5 hits | E5 only, budgeted | P3 | FL |

---

## 8. Transitions

Transitions change the scene, the variant or the track world. They are chosen by the kind of change, the lighting transition, the DJ transition and the genre (VC 7.5, 18).

| ID | How | Use when (data) | P | Flags |
|---|---|---|---|---|
| CUT* | instant change | downbeats and phrase starts; default inside peak sections; XFD CUT, BASS_SWAP | P1 | - |
| DISSOLVE* | crossfade over 1 beat to 4 bars | calm changes (SEC calm to calm); XFD BLEND on single surfaces; BALLAD, AMBIENT | P1 | - |
| BLACK_DIP* | through black | into peaks (BLD-C to DRP); after OUT; LFB PREDROP_SUCK | P1 | - |
| FLASH_CUT* | through one short bright frame | DROP_HIT at E5 | P1 | FL, budgeted |
| WIPE_FIELD* | revealed by a lighting spatial field at the surface's position | the lights mark the change spatially; drop shockwave (POS) | P1 | - |
| ZOOM_THROUGH* | the camera flies into an object and comes out in the next world | BLD to DRP, BRG to CHO; XFD DROP_SWAP | P1 | MC |
| MORPH* | parameters move between two variants of one family | variations inside a section; PAT same id, new variant | P1 | - |
| GLITCH_CUT* | a few corrupted frames (max 1/4 beat) | BASS, HIPHOP, HARD; XFD CUT in those families | P1 | - |
| LUMA_WIPE | the new image appears from dark to bright parts (or the reverse) | XFD BLEND progress drives the threshold (MIX crossfader); calm changes | P1 | - |
| IRIS_WIPE | circular mask opens on the new scene | start of DRP after BLD-C; title moments | P1 | - |
| PUSH | the new image pushes the old one out to one side | XFD BASS_SWAP (direction from the crossfader side, MIX); GRV changes | P1 | MC |
| DISINTEGRATE | the old image falls apart into particles that form the new one | peak to calm (DRP to BRK); OUT | P1 | - |
| INK_REVEAL | the new scene is revealed through a spreading fluid mask | calm changes in FLUID and ORGANIC worlds; BALLAD | P1 | - |
| LIGHT_SWEEP | a bright band sweeps across and reveals the new image | LFB mover sweep or plane wave at the same time | P1 | FL (wide bands) |
| ECHO_FADE | the old scene leaves feedback trails while fading | XFD ECHO_OUT, DFX echo at the end of a track | P1 | - |
| SLIDE | the new image slides in over the old one | VER to PRE; event texts | P2 | MC |
| SHATTER | the old image breaks into shards | EVT IMPACT; XFD SLAM; DRP of HARD and ROCK | P2 | - |
| PIXEL_DISSOLVE | blocks of the new image replace the old in random order | retro worlds; GRV changes | P2 | - |
| MATCH_CUT | an object of the old scene becomes the object of the new one at the same place | phrase starts in the same track world (sphere to planet, ring to tunnel ring) | P2 | - |
| FREEZE_CUT | the old image freezes for up to 1 beat, then cut | EVT CUT; DFX brake end; HIPHOP beat stops | P2 | - |
| BEAT_SWAP | old and new alternate on beats for one bar, then the new stays | EVT FILL before a new section; E4-E5 | P2 | FL (large luminance difference) |
| WHIP | fast pan blur into the new image | GRV changes at E4 | P2 | MC |
| BLINDS | the new image appears in stripes | retro worlds | P2 | PG |
| SPIN | rotation through the change | psy TRANCE, E4, camera comfort "normal" only | P3 | MC |
| FADE_WHITE | through white | once per night at most: COUNTDOWN zero, FINAL drop of the night | P3 | FL, budgeted |

---

## 9. Compositions

How the frame is arranged. One composition per scene at a time; it changes with big variations (VC 12.2).

| ID | Arrangement | Use when (data) | P |
|---|---|---|---|
| CENTER_SUBJECT | one subject in the middle | drops and hits; MONOLITH, STEM_ORBS | P1 |
| FULL_BLEED | the image fills the frame edge to edge | GRV, DRP; LED walls | P1 |
| HORIZON_SPLIT | sky above, ground below, horizon at one third | LATTICE, SYNTHWAVE, HORIZON, CANYON | P1 |
| SYMMETRY_2 | left and right mirrored | POS symmetric stage; MIRROR distribution | P1 |
| SYMMETRY_N | n-fold symmetry | KALEIDO, PARTY | P1 |
| RULE_OF_THIRDS | subject off center, calm space beside it | VER, BALLAD; text on the free side | P1 |
| LOWER_FIELD | lower third kept dark and calm for text | lyrics or event text on screen (LYR, OPS) | P1 |
| DIPTYCH | two halves: left the outgoing world, right the incoming one (or deck A and deck B) | XFD BLEND with MIX crossfader progress moving the border; two decks audible | P1 |
| TRIPTYCH | three panels with related views | three surfaces, or one wide surface; CHO | P2 |
| FRAME_IN_FRAME | a smaller image inside the main image | title moments, REQUEST_CARD, logo moments | P2 |

---

## 10. Color treatments

Every treatment stays inside the palette slots (VC 7.6); it decides which slots are used and how. The palette itself always comes from the shared director.

| ID | Treatment | Use when (data) | P |
|---|---|---|---|
| FULL_PALETTE | all slots as VC 7.6 | default; lightingBank Natural or Vivid | P1 |
| MONO_P1 | one hue (P1) in many lightness steps | TECHNO; CHR moods dark; lightingBank Subtle | P1 |
| DUO | two slots only (P1 and ACC) | HARD, BASS; high aggressiveness | P1 |
| ACCENT_ON_BLACK | black image with ACC lines and points only | E4-E5 TECHNO and HARD; lightingBank Hot | P1 |
| WARM_SHIFT | the warmer slots dominate (lightness on the warm side) | CHR valence or warmth high; lightingBank Warm; BALLAD, RNB_SOUL | P1 |
| COLD_SHIFT | the colder slots dominate | CHR valence low; lightingBank Cool; TECHNO, TRANCE | P1 |
| LIGHT_MATCH_STRICT | the dominant hue follows the lights exactly (within 5 degrees) | UNISON coupling; RIG_ECHO | P1 |
| HARMONIC_KEY | hue offsets from the key (LC 9.2.4) | harmonic mode on, KEY available | P1 |
| RAINBOW_CYCLE | hue set rotates with the rainbow step | RAINBOW_PARTY palette; PARTY; CELEBRATION | P1 |
| BLACK_WHITE | luminance only, color only in accents | dramatic breakdowns; ORCHESTRAL; ROCK intros | P2 |
| PASTEL | low saturation, high lightness inside the APL cap | MET year 1980-1989 with POP; dreamy moods | P2 |
| ARTWORK_TINT | the background (VL0) takes a dark, desaturated tone of the artwork's main color, only if it lies within 30 degrees of P1 or FLOOR | ART available and close to the palette; track starts and title moments | P2 |

---

## 11. Motion bindings

Ready-made binding sets (modulator to visual parameter, VC 5.2). A scene uses up to four bindings; these presets make the choice by data simple. "Needs" is the minimum; with the "better with" data, the stem version replaces the band version.

| ID | Modulator to parameter | Needs | Better with | Use | P |
|---|---|---|---|---|---|
| KICK_PUMP | kick to scale or brightness pump of the main subject | ONS or CLK | SON kick | four-on-the-floor families | P1 |
| SNARE_SNAP | snare to a sharp offset, edge or slice | ONS | SON snare | HIPHOP, BASS, ROCK, DNB | P1 |
| HAT_SHIMMER | hi-hat density to sparkle and fine detail | ONS | SON hat | HOUSE, TECHNO | P1 |
| OFFBEAT_BOUNCE | offbeat to a small up-and-down of elements | CLK | CHR danceability | HOUSE, LATIN_AFRO | P1 |
| BASS_SWELL | bass level to size of large forms and deformation | BND | STM bass | all; spatial frequency rule (VC 8) | P1 |
| SUB_RUMBLE | sub level to slow, heavy low-frequency wobble | BND sub | STM bass | BASS (dubstep wobble), HARD | P1 |
| VOCAL_GLOW | vocal presence to glow and calm of the main subject | VOC | STM vocals | vocal tracks, VER and CHO | P1 |
| MELODY_TRACE | hook pitch to height and lightness of an element (higher = higher and lighter) | HKS | - | CHO, SOL, melodic tracks | P2 |
| GROOVE_SWAY | bar phase to a slow left-right sway | CLK | CHR danceability | LATIN_AFRO, RNB_SOUL, POP | P1 |
| HALF_TIME_FLOAT | camera and flow at half the feel tempo | CLK | CHR half time | HIPHOP, BASS, ballads | P1 |
| DOUBLE_TIME_RUSH | motion at double tempo with short steps | CLK | speed slider | DNB, HARD peaks | P1 |
| PHRASE_EVOLVE | one scene parameter drifts over the phrase and resets at the next phrase start | PHR | PAT | TECHNO, long GRV sections | P1 |
| BUILD_ACCEL | speed, density and contraction ramp with build progress | SEC or NRG trend | EVT BUILD, RISER | BLD | P1 |
| AROUSAL_BREATH | the arousal curve to overall speed and contrast | CHR curves | - | the whole track at T3 | P2 |
| LOUDNESS_SCALE | rms to overall scale (slow) | BND | NRG | universal fallback | P1 |
| STEM_ZONES | each stem drives its own zone or layer of the image | STM | SON | STEM_ORBS, PARTICLES, CIRCUIT | P2 |
| PERC_SCATTER | percussion onsets to small scattered sparks or ripples | SON perc | - | LATIN_AFRO, HOUSE | P2 |

---

## 12. Surface distributions

How the image spreads over several surfaces (VC 6.3). With one surface only CLONE applies.

| ID | Distribution | Use when (data) | P |
|---|---|---|---|
| CLONE* | the same image on all surfaces of a role | simple setups, TVs; layout L0 | P1 |
| SPAN* | one canvas across surfaces by their positions | POS; wide stages | P1 |
| ROLE_SPLIT* | different layers per surface role | mixed surface types | P1 |
| MIRROR* | left and right surfaces mirrored | POS symmetric | P1 |
| SPATIAL* | surfaces act as emitters of the lighting spatial fields | POS layout L1+ | P1 |
| DECK_SPLIT | during a blend, surfaces on one side show the outgoing world, on the other side the incoming one | XFD BLEND, MIX (decks left and right of the crossfader) | P1 |
| HERO_SURFACE | one surface carries the image, the others go dark or ambient | E1-E2, SPEECH, VOCAL_FOCUS, dj_spot | P1 |
| CHASE | the image or an accent jumps from surface to surface on the beat | CLK; E3-E5; three or more surfaces | P2 |
| DISTANCE_DELAY | each surface shows the accent later by its distance from the DJ point | POS; shockwaves | P2 |
| MULTI_CAMERA | each surface shows the same world from another camera | 3D worlds; two or more large surfaces | P2 |

---

## 13. Text styles

All text follows VC 13 (priorities, timing, legibility, scrim, profanity filter) and the text rules of the energy bands (VC 9). Lyrics only while their timing matches the track (VC 13.3).

### 13.1 Lyrics styles

| ID | How the words appear | Needs | Use when (data) | P |
|---|---|---|---|---|
| LINE* | current line, next line small below; the current line brightens while it is sung | LYR | VER, BALLAD, VOCAL_FOCUS | P1 |
| KINETIC* | words appear one by one with small motion | LYR (WRD better; without it words are spread evenly over the line) | POP, HIPHOP, rhythmic vocals | P1 |
| HOOK* | the hook line fills the screen as part of the image | LYR + HKS or PAT (to know the hook), or a hook line marked by the operator (ANN) | from the 2nd CHO; SINGALONG | P1 |
| SUBTLE* | small lower-third line | LYR | club profiles, busy scenes | P1 |
| KARAOKE | the line fills with color word by word as it is sung | LYR + WRD | KARAOKE_NIGHT, PARTY, sing-along tracks (MET tag "sing along") | P1 |
| BIG_WORD | one word per beat, very large, centered | LYR + WRD | CHO of POP and PARTY at E3-E4; hip-hop hooks | P1 |
| STACK | lines stack up and scroll upward slowly | LYR | VER of ballads and RNB_SOUL | P1 |
| SCATTER | words appear at different places of the frame and fade | LYR | BRK, BRG, dreamy tracks | P2 |
| TYPEWRITER | letters appear one by one at the singing speed | LYR | VER of HIPHOP (rap), spoken word | P2 |
| WAVE_TEXT | letters bounce gently with the beat | LYR + CLK | PARTY, LATIN_AFRO, POP | P2 |
| OUTLINE | outline letters over the scene, no scrim | LYR | dark scenes at E1-E2 only (legibility) | P2 |
| SPATIAL_TEXT | each line enters on the surface nearest the DJ and travels across the surfaces | LYR + POS | layout L2+, CHO | P2 |
| CALL_RESPONSE | main lines on one side, lines in parentheses (backing vocals) on the other side or surface | LYR (parenthesized parts) | POP, RNB_SOUL, HIPHOP with backing vocals | P2 |
| ECHO_WORDS | the last word of a line repeats with feedback trails | LYR + DJ echo | echo-outs, BRK | P3 |

### 13.2 Title card styles

| ID | Look | Use when (data) | P |
|---|---|---|---|
| MINIMAL_LOWER | small title and artist in the lower third, monospace or clean sans | TECHNO, HOUSE, club profiles | P1 |
| CENTER_CARD | centered title and artist on a scrim | POP, ROCK, events | P1 |
| BOLD_STAMP | title stamped on a downbeat in bold heavy type | HIPHOP, HARD, EDM | P1 |
| SPLIT_FLAP | letters flip into place like an old departure board | electro, retro, ROCK; MET year up to 1999 | P2 |
| NEON_SIGN | the title switches on like a neon sign (no rapid flicker, max 3 flickers) | disco HOUSE, PARTY, 80s | P2 |
| VINYL_LABEL | a slowly turning record label with title and artist | classics, RNB_SOUL, HOUSE; MET year up to 1999 | P2 |

### 13.3 Event text styles

| ID | Look | Data | Use | P |
|---|---|---|---|---|
| NAME_CARD | elegant card with a name (couple, birthday person, host) | OPS | moments, idle | P1 |
| MESSAGE_CARD | operator message on a scrim | OPS | between tracks, calm sections | P1 |
| MESSAGE_TICKER | a slow line running along the bottom | OPS | long messages in E0-E2; never in peaks | P1 |
| COUNTDOWN_NUMERALS | huge numbers, one per second in the last 10 s | OPS (countdown target) | COUNTDOWN moment, NEW_YEAR | P1 |
| CLOCK | the local time, large and calm | ARC local clock | before midnight on New Year's Eve; idle | P2 |
| SCHEDULE_CARD | "Buffet open", "Bar closes at 2" | OPS | between tracks | P1 |
| REQUEST_CARD | "Requested by the dance floor" with the request message | REQ (approved only) | when a requested song starts (only approved requests, profanity filter on) | P2 |
| REQUEST_INVITE | how guests can request songs (short text and a QR code for the request page given by the operator) | OPS (address of the request page) | idle, between tracks, E0-E2 | P2 |

### 13.4 Logo animations

| ID | Look | Use | P |
|---|---|---|---|
| LOGO_IDLE | logo calm in the center, slow light passes over it | IDLE, before the show | P1 |
| LOGO_BUG | small logo in a corner | EVENT, CLUB, optional | P1 |
| LOGO_STING | logo appears big on a drop hit for 1-2 beats | budgeted like a hit variant (VC 13.5) | P1 |
| LOGO_BUILD | logo draws itself line by line over the phrase | INT, BLD-A | P2 |
| LOGO_PARTICLES | logo forms from particles and falls apart again | DRP hits, OUT | P2 |

---

## 14. Looks

A look is a ready-made combination (scene, camera, effects, composition, color, text, coupling) for a special situation. VC 22 looks keep their behavior; the new looks add situations the data can recognize.

### 14.1 Existing looks (VC 22)

TECHNO_TUNNEL partner, STROBE_STORM partner, TEASE, CELEBRATION, SINGALONG, VOCAL_FOCUS, PUNT visual, IDLE card, LIGHTNING partner, RETRO_DISCO partner, HOUSE_LIGHTS, CUT_BLACK partner, STOPPED, PAUSED, DJ moment GATHER, DJ moment ENTRY, DJ moment CROWN / BUTTON. All P1. Where a new option fits them better, they MAY use it (for example CELEBRATION with FIREWORKS, RETRO_DISCO partner with DISCO_BALL or DANCE_FLOOR).

### 14.2 New looks

| ID | Triggered by (data) | Recipe | P |
|---|---|---|---|
| WARMUP | ARC first part of the night, or MET tag "warm up"; E0-E2 | calm scenes (BOKEH, ORGANIC, HORIZON, RIDGELINE), DRIFT, no hits, MINIMAL_LOWER titles; leave the big options for later | P1 |
| PEAK_TIME | ARC peak phase, or MET tag "peak time"; E4-E5 | all peak options open, widest scene rotation, SPAN or CHASE distribution, LOGO_STING allowed | P1 |
| AFTERHOURS | ARC late night after the peak, or MET tag "afterhours"; TECHNO, HOUSE | VOID, MONOLITH, RIDGELINE, MONO_P1, APL caps x0.7, slow cuts, no text except SUBTLE | P1 |
| SUNRISE | ARC last tracks, or the operator "last song" moment with a calm track | HORIZON variant A rising over the track, WARM_SHIFT, LIGHT_LEAK, pull back at the end | P1 |
| CLOSING | after the last song (OPS) or IDLE at the end of the night | slow PULL_BACK on the last world, then a "thank you" MESSAGE_CARD and LOGO_IDLE | P1 |
| KEY_CHANGE_LIFT | EVT KEY_CHANGE (often the last chorus of pop songs) | COLOR_POP on the downbeat, palette lift in lightness, camera CRANE up for 1 bar, escalation +1 | P1 |
| DOUBLE_DROP | XFD SLAM or two DROP_HIT events within 1 beat on two decks | one HIT with SHATTER transition, escalation +1, DECK_SPLIT for the first bar | P1 |
| SOLO_SPOT | EVT SOLO or SEC SOL | HERO_SURFACE, one bright element FOLLOWs the solo instrument (HKS or STM other), the rest dark; ROCK_STAGE look for rock | P1 |
| RAP_VERSE | GEN HIPHOP + SEC VER + VOC | KINETIC or TYPEWRITER lyrics, cuts on snares (SNARE_SNAP), POSTERIZE or VHS, HALF_TIME_FLOAT | P1 |
| BASS_WOBBLE | GEN BASS + SUB_RUMBLE active in DRP | GEOMETRY heavy or LIQUID with SUB_RUMBLE deformation, GLITCH slices on snares, DUO colors | P1 |
| HARD_KICK_WALL | GEN HARD in DRP and GRV at E4-E5 | GEOMETRY or TUNNEL, KICK_PUMP at full depth, ACCENT_ON_BLACK in red and white slots, ZOOM_PUNCH on downbeats | P1 |
| BREAKDOWN_CATHEDRAL | SEC BRK at E1-E2 in TRANCE, melodic TECHNO, ORCHESTRAL | BEAM_CATHEDRAL or COSMOS with GOD_RAYS, PULL_BACK, LETTERBOX, slow color swell; the drop opens it with IRIS_WIPE | P2 |
| ACID_LINES | MET tags "acid" or "303", or MET year 1987-1999 in HOUSE, TECHNO or PARTY | wobbling lines driven by the high band, POSTERIZE, acid yellow from the palette if present | P2 |
| LATIN_SWAY | GEN LATIN_AFRO | ORGANIC or PLASMA, GROOVE_SWAY and PERC_SCATTER, WARM_SHIFT, WAVE_TEXT lyrics | P1 |
| KARAOKE_NIGHT | operator switch, or MET tag "sing along" with LYR + WRD | KARAOKE lyrics as the main image, calm background (BOKEH, PLASMA), LOWER_FIELD composition | P1 |
| SLOW_DANCE | GEN BALLAD or tempo below 80 BPM in EVENT venue, or the SLOW_SONG moment | BOKEH or ORGANIC, WARM_SHIFT, DEPTH_BLUR, LINE lyrics, HERO_SURFACE on large setups | P1 |
| ROCK_STAGE | GEN ROCK in CHO, SOL | RIG_ECHO front view, GRAIN, HANDHELD, cuts on drum hits, CENTER_CARD titles | P2 |
| LOUNGE | VEN HOME or EVENT, E0-E2 background music, MET tags "lounge", "chill", "dinner" | PLASMA, BOKEH, OIL_LIGHTS at low APL, very slow changes, no accents, SCHEDULE_CARD allowed | P1 |
| VINTAGE_FILM | MET year up to 1979 in POP, ROCK, RNB_SOUL, PARTY | OIL_LIGHTS or ORGANIC, GRAIN, LIGHT_LEAK, VINYL_LABEL titles | P2 |
| EIGHTIES | MET year 1980-1989 in POP, PARTY, ROCK | SYNTHWAVE or LATTICE, SCANLINES, PASTEL or neon colors, NEON_SIGN titles | P2 |
| Y2K_POP | MET year 2000-2009 in POP, RNB_SOUL, HIPHOP, PARTY | chrome LIQUID, BOKEH, glossy BLOOM, BOLD_STAMP titles | P2 |
| BIRTHDAY | operator event type "birthday" | NAME_CARD at the start, CAKE moment with FIREWORKS variant C and PARTICLES confetti, warm palette bias | P1 |
| WEDDING | operator event type "wedding" | elegant serif text, BOKEH and ORGANIC for slow songs, FIRST_DANCE moment, NAME_CARD of the couple, no GLITCH, no hard cuts in E0-E2 | P1 |
| NEW_YEAR | operator event type "new year" with a countdown target | CLOCK before, COUNTDOWN_NUMERALS, FADE_WHITE (once) or FLASH_CUT at zero, FIREWORKS with CELEBRATION for 32 bars, MESSAGE_CARD "Happy New Year" | P1 |

---

## 15. Responses to DJ effects

The strength of the visual response follows the strength of the effect; its rhythm follows the effect's beat length where the effect has one. When the effect ends, the image returns within 1 beat (with a PULSE at E3+). These responses work with full information and in the metadata-and-mixer mode (VC 5.3).

| DJ action | Visual options | Notes |
|---|---|---|
| filter to high-pass | THIN, EDGE, slightly less color, tension rises | opening the filter with an energy jump: HIT |
| filter to low-pass | DEFOCUS, darker, slower; a long low-pass: UNDERWATER as the next scene | opening: sharp again |
| echo, delay, echo-out | FEEDBACK, ECHO_FADE (end of a track), ECHO_WORDS | trail length follows the echo's beat length |
| reverb | softer BLOOM, longer envelopes, GOD_RAYS | - |
| flanger, phaser | WAVE_WARP, slow COLOR_CYCLE | sweep speed follows the effect |
| roll, loop roll | STUTTER at the roll length; only small elements if faster than 1/4 beat | release: PULSE |
| brake, spinback | TIME_STRETCH to a stop, then FREEZE_CUT or a fast fade | never a frozen image longer than 1 beat |
| gate, transform | GAP rhythm on small elements only | the whole image is never gated (flash risk) |
| pitch effect | COLOR_CYCLE step, MORPH toward another variant | - |
| noise effect | more GRAIN, DITHER | - |
| crush, bitcrusher | PIXELATE, DITHER, POSTERIZE | - |
| low EQ killed | bass-driven forms freeze, the image gets lighter | low EQ back: PULSE, or HIT after a long kill (VC 5.4.6) |
| scratching | optional scrub of the scene time, never shaking | - |
| fader cut (fader down and up quickly) | CUT_BLACK on that deck's image, PULSE on return | VC 5.4.6 |
| loop on | PHRASE_EVOLVE keeps the image moving while the track waits | long loops: variations continue |
| crossfader blend | DIPTYCH, DECK_SPLIT, LUMA_WIPE moving with the crossfader | the border follows the crossfader |
| bass swap | PUSH or CUT on the swap downbeat | - |

---

## 16. Option pools per section

The track world (VC 12.3) picks its options from these pools with the scoring of Section 2.2. The section cards of VC 10 still apply on top (bands, cut rates, text rules). P1 options come first in each list.

| Section | Scenes | Camera | Accents | Effects | Transitions into it | Text |
|---|---|---|---|---|---|---|
| SIL / IDLE | VOID, LOGO_SCENE, POSTER, BOKEH, WAVEFORM (DJ monitor) | STATIC, DRIFT | - | GRADE, soft FEEDBACK | DISSOLVE, ECHO_FADE | idle cards, LOGO_IDLE, SCHEDULE_CARD, REQUEST_INVITE, CLOCK |
| INT | VOID, HORIZON, EMBERS, COSMOS, ORGANIC, MONOLITH, FLUID, POSTER, BEAM_CATHEDRAL | DRIFT, TILT up, REVEAL_RISE, PUSH_IN slow | PULSE, SPARKLE | BLOOM low, LETTERBOX, GRAIN | DISSOLVE, IRIS_WIPE, LOGO_BUILD | title card (style by genre) |
| VER | ORGANIC, LIQUID, LATTICE, BOKEH, VORONOI, ORBITALS, RAIN, CIRCUIT, STEM_ORBS | TRACK, ARC, DRIFT, RACK_FOCUS, HANDHELD | PULSE, SPARKLE, BOUNCE | DEPTH_BLUR, DUOTONE, POSTERIZE, VIGNETTE | DISSOLVE, MORPH, SLIDE | LINE, STACK, KINETIC, TYPEWRITER |
| PRE | CRYSTAL, LATTICE, PARTICLES, HORIZON | CRANE up, PUSH_IN, REVEAL_RISE | PULSE, COLOR_POP | VIGNETTE, GOD_RAYS | MORPH, LUMA_WIPE | KINETIC, LINE |
| BLD-A | the current world, EMBERS, BEAM_CATHEDRAL, TUNNEL slow | PUSH_IN, DOLLY slow | PULSE | VIGNETTE, POLAR_WARP light | MORPH | short lines only |
| BLD-B | TUNNEL, WARP, LASER_SIM, CUBE_FIELD, SPIRAL | DOLLY accelerating, SPIRAL_IN | PULSE on every beat, then 1/2 beats | ZOOM_BLUR building, IRIS closing | - | none new |
| BLD-C | VOID (BLACK_SUCK), MONOLITH, single line | DOLLY_ZOOM (budgeted), STATIC | FREEZE, GAP | IRIS closed | BLACK_DIP | none |
| DRP | TUNNEL, WARP, GEOMETRY, CUBE_FIELD, PARTICLES, KALEIDO, FIREWORKS (hit), GLITCH, LASER_SIM, FIRE, CITY_FLY, PAD_GRID, RIG_ECHO | DOLLY, SNAP, SHAKE (hits), BEAT_STEP, FLY_THROUGH, WHIP_PAN | HIT, SHOCKWAVE, BURST, ZOOM_PUNCH, SLICE, EDGE_FLASH, SPLIT | CHROMA, ZOOM_BLUR, KALEIDO_FX, MOTION_BLUR, PIXEL_SORT, INVERT (budgeted) | FLASH_CUT, ZOOM_THROUGH, IRIS_WIPE, CUT, SHATTER, WIPE_FIELD | HOOK, BIG_WORD (if vocal), LOGO_STING |
| CHO | PARTICLES, LIQUID, KALEIDO, TYPO_SCENE, DISCO_BALL, PLASMA, SYNTHWAVE, PIANO_ROLL, CRYSTAL | ORBIT, ARC, CRANE up | HIT (chorus hit), COLOR_POP, BOUNCE, SPARKLE | BLOOM, LIGHT_LEAK, LENS_FLARE, COLOR_CYCLE | CUT, MATCH_CUT, LIGHT_SWEEP | HOOK, KARAOKE, BIG_WORD, WAVE_TEXT |
| GRV | LATTICE, CUBE_FIELD, GEOMETRY, DISCO_BALL, PLASMA, DANCE_FLOOR, CIRCUIT, ASCII, CITY_FLY, PAD_GRID, SYNTHWAVE, WAVEFORM | BEAT_STEP, TRACK, ORBIT, TOP_DOWN, FLY_THROUGH | PULSE, BOUNCE, SPARKLE, SLICE | WAVE_WARP, POSTERIZE, TILE, SCANLINES, MOTION_BLUR | CUT, PUSH, PIXEL_DISSOLVE, WHIP, GLITCH_CUT | SUBTLE, MINIMAL_LOWER titles |
| BRK | COSMOS, FLUID, ORGANIC, FRACTAL, UNDERWATER, BEAM_CATHEDRAL, RIDGELINE, BOKEH, OSCILLOSCOPE | PULL_BACK, DRIFT, BREATHE | SPARKLE, RIPPLE | FEEDBACK, DEFOCUS, GOD_RAYS, SLIT_SCAN, LETTERBOX | DISINTEGRATE, DISSOLVE, ECHO_FADE, INK_REVEAL | LINE, SCATTER, SUBTLE |
| BRG | the P3 world: CRYSTAL, VORONOI, OIL_LIGHTS, COSMOS | ARC, TILT | PULSE | BLACK_WHITE treatment, DUOTONE | MORPH, SLIDE | LINE |
| SOL | RIG_ECHO, OIL_LIGHTS, PIANO_ROLL, FIRE | FOLLOW, HANDHELD | PULSE, EDGE_FLASH | GRAIN, LIGHT_LEAK | CUT | none (SOLO_SPOT look) |
| OUT | the track world in reverse: PULL_BACK on the INT world, HORIZON, VOID, EMBERS | PULL_BACK, CRANE down, TILT down | PULSE fading | FEEDBACK, VIGNETTE | DISSOLVE, ECHO_FADE, DISINTEGRATE | none; next title card waits for the next master |
| UNKNOWN (T0/T1) | universal and energy-matched: PARTICLES, ORGANIC, TUNNEL, LIQUID, LATTICE | DRIFT, TRACK, BEAT_STEP | PULSE, SPARKLE (no HIT without confirmation) | BLOOM, FEEDBACK | DISSOLVE, CUT on confirmed downbeats | titles if MET exists |

---

## 17. Option pools per genre family

Additions to the profiles of VC 16 (camera speed, cut rate and text defaults there stay valid). "Avoid" options get genre affinity 0 and are only chosen by operator lock.

| Family | Scenes (VC 16 plus new) | Effects | Transitions | Text | Looks | Avoid |
|---|---|---|---|---|---|---|
| HOUSE | LIQUID, PARTICLES, LATTICE, RIG_ECHO, DISCO_BALL, DANCE_FLOOR, CUBE_FIELD, PLASMA, ORBITALS, PAD_GRID | BLOOM, GRAIN, WAVE_WARP, LIGHT_LEAK | CUT, PUSH, LUMA_WIPE | MINIMAL_LOWER, NEON_SIGN, VINYL_LABEL | RETRO_DISCO partner | SPIRAL, LIGHTNING_ARC |
| TECHNO | GEOMETRY, TUNNEL, RIG_ECHO, VOID, MONOLITH, RIDGELINE, CIRCUIT, OSCILLOSCOPE, DATA_STREAM, ASCII | EDGE, FEEDBACK, DUOTONE, SLIT_SCAN | CUT, BLACK_DIP, MORPH | MINIMAL_LOWER | TECHNO_TUNNEL partner, AFTERHOURS | FIREWORKS, BOKEH, KALEIDO, TYPO_SCENE as main image |
| TRANCE | COSMOS, FLUID, TUNNEL, KALEIDO, WARP, LASER_SIM, BEAM_CATHEDRAL, CRYSTAL, HORIZON, PIANO_ROLL | BLOOM, FEEDBACK, GOD_RAYS, LENS_FLARE | ZOOM_THROUGH, IRIS_WIPE, DISSOLVE | LINE (vocal trance) | BREAKDOWN_CATHEDRAL | GLITCH as main image |
| EDM | PARTICLES, TUNNEL, GEOMETRY, KALEIDO, GLITCH, WARP, FIREWORKS, LASER_SIM, CUBE_FIELD | CHROMA, ZOOM_BLUR, BLOOM, KALEIDO_FX | FLASH_CUT, ZOOM_THROUGH, SHATTER | HOOK, BOLD_STAMP | PEAK_TIME, DOUBLE_DROP | OIL_LIGHTS, VINTAGE_FILM |
| BASS | GLITCH, GEOMETRY, PARTICLES, LIQUID (heavy), LIGHTNING_ARC, PAD_GRID | CHROMA, PIXELATE, PIXEL_SORT, DATAMOSH, FISHEYE | GLITCH_CUT, SPLIT, SHATTER | BOLD_STAMP | BASS_WOBBLE | BOKEH, HORIZON |
| DNB | TUNNEL, PARTICLES, GLITCH, CITY_FLY, WARP, RAIN (liquid DnB), CIRCUIT | ZOOM_BLUR, CHROMA, MOTION_BLUR | CUT, WHIP, PUSH | KINETIC (liquid DnB) | - | KALEIDO slow, OIL_LIGHTS |
| HARD | RIG_ECHO, GEOMETRY, TUNNEL, FIRE, LIGHTNING_ARC, LASER_SIM, SPIRAL | EDGE, CHROMA, INVERT (budgeted) | CUT, SHATTER, FLASH_CUT | BOLD_STAMP | HARD_KICK_WALL | BOKEH, PLASMA soft |
| HIPHOP | LIQUID, GLITCH, TYPO_SCENE, RAIN, CITY_FLY, POSTER, PAD_GRID, FIRE | GRAIN, CHROMA, VHS, POSTERIZE, FISHEYE | CUT on 2 and 4, FREEZE_CUT, DATAMOSH via GLITCH_CUT | KINETIC, TYPEWRITER, BIG_WORD, BOLD_STAMP | RAP_VERSE, Y2K_POP | KALEIDO, SPIRAL |
| RNB_SOUL | LIQUID, ORGANIC, BOKEH, RAIN, FLUID, VORONOI | BLOOM soft, DEPTH_BLUR, LIGHT_LEAK | DISSOLVE, INK_REVEAL | LINE, STACK, CALL_RESPONSE | SLOW_DANCE, VINTAGE_FILM, Y2K_POP | GLITCH, options flagged FL |
| POP | LIQUID, PARTICLES, KALEIDO, TYPO_SCENE, CRYSTAL, HORIZON, SYNTHWAVE, FIREWORKS, PLASMA, POSTER | BLOOM, LIGHT_LEAK, COLOR_CYCLE | CUT, MATCH_CUT, LIGHT_SWEEP | HOOK, KARAOKE, BIG_WORD, CENTER_CARD | KEY_CHANGE_LIFT, EIGHTIES, Y2K_POP, KARAOKE_NIGHT | DATA_STREAM, OSCILLOSCOPE |
| ROCK | GEOMETRY (raw), FLUID (smoke), RIG_ECHO, FIRE, OIL_LIGHTS, EMBERS, LIGHTNING_ARC, CANYON | GRAIN, EDGE, LIGHT_LEAK, VHS | CUT on drum hits, SHATTER | LINE, CENTER_CARD, SPLIT_FLAP | ROCK_STAGE, SOLO_SPOT, VINTAGE_FILM | KALEIDO, DISCO_BALL |
| LATIN_AFRO | ORGANIC, LIQUID, PARTICLES, PLASMA, FIRE, VORONOI | BLOOM, HEAT_HAZE, WAVE_WARP | CUT, PUSH | KINETIC, WAVE_TEXT | LATIN_SWAY | DATA_STREAM, ASCII |
| PARTY | TYPO_SCENE, PARTICLES (confetti), KALEIDO, DISCO_BALL, DANCE_FLOOR, FIREWORKS, PLASMA, SYNTHWAVE | BLOOM, COLOR_CYCLE, TILE, MIRROR | CUT, LIGHT_SWEEP, BEAT_SWAP | HOOK, KARAOKE, WAVE_TEXT | KARAOKE_NIGHT, BIRTHDAY, NEW_YEAR, CELEBRATION | MONOLITH, VOID long |
| BALLAD | ORGANIC, FLUID, COSMOS, BOKEH, HORIZON, EMBERS | DEFOCUS, BLOOM soft, LIGHT_LEAK, LETTERBOX | DISSOLVE, INK_REVEAL only | LINE (elegant serif), STACK | SLOW_DANCE, WEDDING | GLITCH, hard cuts, FL options |
| AMBIENT | ORGANIC, FLUID, VOID, RIDGELINE, UNDERWATER, COSMOS, FRACTAL | DEFOCUS, FEEDBACK, SLIT_SCAN | DISSOLVE only | none | LOUNGE | everything with accents |
| ORCHESTRAL | FLUID, COSMOS, BEAM_CATHEDRAL, MONOLITH, EMBERS, CRYSTAL | BLOOM soft, GOD_RAYS, LETTERBOX, BLACK_WHITE treatment | DISSOLVE, IRIS_WIPE | none | BREAKDOWN_CATHEDRAL | GLITCH, PAD_GRID |
| UNIVERSAL | PARTICLES, TUNNEL, LIQUID, ORGANIC, LATTICE, PLASMA, BOKEH | BLOOM | CUT, DISSOLVE | titles, lyrics if available | - | - |

---

## 18. What each information level unlocks

An option is eligible as soon as its "Needs" are met (Section 2.1). This table shows what that means per level, so the show is rich at every level and gets richer with more data.

| Level | Data available | What becomes possible | Not yet eligible (examples) |
|---|---|---|---|
| T0 live audio only | BND, ONS, NRG, VOC (estimate), CLK (estimated), PAL, LFB, PIX, POS, OPS, ARC | every scene family without NEEDS; band bindings; reactive accents on confirmed onsets; SPECTRUM; energy-based scene changes; RIG_ECHO, DISCO_BALL spot colors | WAVEFORM, PIANO_ROLL, STEM_ORBS, KARAOKE, planned BLACK_SUCK, KEY_CHANGE_LIFT, era looks (no MET) |
| T1 + player clock and metadata | + CLK, PHR, MET, GEN, KEY (if tagged), XFD, MIX and DFX (DJ sources) | beat-locked motion and cuts, BEAT_STEP, phrase variations, genre pools, era looks, light style, lightingBank colors, title cards, DJ effect responses, DIPTYCH and DECK_SPLIT | section-specific worlds with confidence, planned hits |
| T2 + library analysis | + SEC, EVT (planned), WAV, CUE, KEY | full section playbook, planned BLACK_SUCK and drop hits, KEY_CHANGE_LIFT, WAVEFORM, CITY_FLY and LATTICE built from the coming bars, scene prepared 2 bars ahead | stem-bound options, hooks |
| T3 + deep analysis | + STM, SON, HKS, PAT, ROL, CHR | STEM_ORBS, STEM_ZONES, PAD_GRID with exact drums, PIANO_ROLL, MELODY_TRACE, pattern memory (repeats look the same), TEASE for FAKE drops, character scoring with real values, AROUSAL_BREATH | - |
| T4 + annotations | + ANN | operator choices per track (fixed scene, hook line, lyrics off ...) | - |
| Text sources (any tier) | LYR, WRD, OPS, REQ | lyrics styles (KARAOKE and BIG_WORD with WRD), event texts, REQUEST_CARD | - |
| MM0 metadata + mixer | MET, GEN, KEY, MIX, DFX, NRG priors | genre pools, era looks, title cards, all DJ effect responses (Section 15), mixer-as-instrument bindings (VC 5.4.7), DIPTYCH | band and onset bindings, all audio-reactive accents |
| MM1 + transport | + CLK, PHR | beat-locked motion, BEAT_STEP, synthetic beat pulse (VC 5.4.7), lyrics with conservative defaults | section playbook |
| MM2 + library analysis | + SEC, EVT, WAV, CUE | section playbook and planned events with the mixer reality check (VC 5.4.8), WAVEFORM | stem-bound options |

---

## 19. Priorities

| Priority | Meaning |
|---|---|
| P1 | in the first version. Large on purpose (183 options), so the show is varied from the start |
| P2 | added right after P1 |
| P3 | added right after P2 |

Options already in VC keep their behavior; the catalog only adds where and when they are used.

---

## 20. Option counts

| Category | Options | Of these already in VC | P1 | P2 | P3 |
|---|---|---|---|---|---|
| Scene families (Section 4) | 50 | 15 | 26 | 20 | 4 |
| Accent hooks (5) | 15 | 5 | 11 | 4 | 0 |
| Camera moves (6) | 25 | 9 | 15 | 7 | 3 |
| Image effects (7) | 40 | 15 | 26 | 13 | 1 |
| Transitions (8) | 25 | 8 | 15 | 8 | 2 |
| Compositions (9) | 10 | 0 | 8 | 2 | 0 |
| Color treatments (10) | 12 | 0 | 9 | 3 | 0 |
| Motion bindings (11) | 17 | 0 | 13 | 4 | 0 |
| Surface distributions (12) | 10 | 5 | 7 | 3 | 0 |
| Text styles (13) | 33 | 4 | 18 | 14 | 1 |
| Looks (14) | 41 | 17 | 35 | 6 | 0 |
| **Total** | **278** | **78** | **183** | **84** | **11** |

Most scene families have 3-4 variants (about 155 variants in total). The responses to DJ effects are in Section 15.
