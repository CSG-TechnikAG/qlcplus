# QLC+ 4 VR Mode — Milestoned Delivery Plan

Status: approved delivery plan; decisions D1–D7 settled 2026-12-23.<br>
Target: QLC+ 4 Qt Widgets UI (`ui/`), Qt 6 VR on Windows and Linux; Qt 5/macOS non-VR builds unchanged  
Related documents: [Baseline and feasibility](01-baseline-and-feasibility.md) · [Architecture](02-architecture.md) · [Open points](04-open-points.md) · [Index](README.md)

This plan turns the architecture into gated, reviewable milestones. It is
designed so that each milestone leaves the repository in a working state, the
normal 3D Preview never depends on VR working, and the feature stays off by
default until the final release gate.

---

## 1. Planning assumptions

- **Team (approved, D5):** two full-time engineers — one senior graphics/Vulkan
  engineer and one Qt/C++ application engineer — plus shared QA/hardware support.
  Estimates are in engineer-weeks (EW) and are ranges; parallel work is called
  out. The full program is approved; estimates are still reviewed at Gate 0.
- **Hardware and validation (D4):** all specified targets remain in scope:
  - Meta Quest 3 (Touch Plus controllers);
  - Windows 11 + Meta Horizon Link (wired/Air Link) and Meta developer setup;
  - Linux with WiVRn (and optionally SteamVR/ALVR);
  - mainstream floor GPUs (GTX 1660 / RX 580 class) and RT-capable GPUs.
  Local live testing is limited to **this Linux PC with an RTX 4090 and a
  Quest 3**. The requester will run deferred Windows/Meta Link, floor-GPU, and
  remaining hardware tests later. Build, CI, mock-host, software, and local
  RTX 4090 hardware tests cover what is available locally; gates distinguish
  **locally verified**, **requester-verified**, and **not yet verified** and do
  not advertise deferred support as tested.
- **Qt 6 + C++17** is required for the new engine, core, and VR host. Qt 5 and
  macOS continue to build the existing QLC+ 4 application and renderer without
  the new modules.
- **Single new graphics API:** Vulkan. D3D12/Metal are not in scope.
- **Scope is fixed by the non-goals in the baseline document** (PC VR only, no
  path tracing, no native Quest app, no control-surface replacement, no VR
  patching/definition editing, no passthrough promise before the M0 test).

### 1.1 Milestone summary

| Milestone | Outcome | Estimate (EW) | Depends on | Gate |
|---|---|---:|---|---|
| **M0** | Feasibility spikes, hardware benchmarks, ADRs confirmed | 3–4 | — | Gate 0: runtime + performance + isolation credible |
| **M1** | Headless Preview3D core, fixture solver contract, CPU collision, commands/undo, schema v2 | 8–10 | M0 | Gate 1: core tests + no normal 3D regression |
| **M2** | Vulkan engine v2 (PBR, cached geometry, volumetrics, ambient) + normal 3D view migration | 12–15 | M1 | Gate 2: parity, performance, fallback |
| **M3** | Hybrid RT lighting, collision-real-time beams, quality tiers, denoise/TAA | 12–16 | M2 | Gate 3: measured tier budgets; mainstream floor |
| **M4** | Environment model import, dimensions/alignment, embedding, collision integration | 6–8 | M1, M2 (WP 4.5 also needs WP 3.1) | Gate 4: import, round-trip, limits, fallback |
| **M5** | Isolated OpenXR host, IPC, stereo, tracking/controllers, opt-in lifecycle | 8–11 | M1, M2 | Gate 5: tracking, live scene, kill/soak tests |
| **M6** | VR navigation, selection/gizmos, truss/fixture creation and editing, properties, undo, comfort | 10–14 | M5 | Gate 6: task usability + edit correctness |
| **M7** | Capability-gated passthrough with 0-default slider, VR environment alignment | 4–6 | M4, M5, M6 | Gate 7: tested passthrough path(s) + clean unsupported state |
| **M8** | Hardening, packaging, CI, QA matrix, docs, beta/release | 8–11 | all | Gate 8: release checklist, stock default off |
| **Total** | | **71–95** (+25% buffer ≈ 89–119) | | |

With two full-time engineers plus shared QA, expect roughly 10–14 months after
M0 starts (89–119 EW including the buffer, split over two people); a
solo implementation is roughly 1.5–2.5 years. The ranges were made before the
audit findings in the baseline document, section 2.5, and have not been
recalculated. Review them at Gate 0. M4 import and persistence work (WP 4.1–4.4) can run in
parallel with M3/M5, and parts of M5 (host lifecycle/protocol/mock mode) can start once the core protocol
exists. This is a program plan, not a promise of a single release date.

### 1.2 Incremental releases

The milestones deliberately produce useful checkpoints before VR:

| Release checkpoint | Contents | User-visible result |
|---|---|---|
| **A. Engine foundation** | M1 + M2 | Normal 3D Preview gets the new renderer, better performance/quality, ambient light control, command undo; legacy fallback intact. No VR UI yet. |
| **B. Environment preview** | M4 (can ship with A or after M3) | Desktop 3D Preview can import one room model with dimensions and see it lit. |
| **C. VR alpha (internal)** | M3 + M4 + M5 | Head-tracked stereo VR from 3D Preview on Quest 3 PC VR, live lights and environment; navigation only. Opt-in developer setting. |
| **D. VR beta (opt-in)** | M6 + M7 | VR creation/editing of trusses and fixtures, passthrough where the runtime offers it. Still default off. |
| **E. Stable opt-in** | M8 | Packaged Windows/Linux builds, docs, tested matrix, release-gated; VR remains off by default. |

### 1.3 Commit policy for implementation

The user request to "commit each step" maps to this repository workflow:

- One branch/worktree per work package (or small feature branch) rebased on the
  integration branch; merge only when the work package's tests pass.
- Conventional, scoped commits, e.g. `feat(preview3d-core): add fixture
  descriptor`, `test(preview3d-core): cover colour-wheel edge cases`,
  `feat(preview3d-render): add Vulkan offscreen backend`. A commit must build,
  keep tests passing, and not leave a half-switched renderer path.
- The legacy renderer stays selectable throughout the migration; removing any
  legacy path is a separate, explicitly approved change.
- New behavior is behind CMake (`QLC_BUILD_VR`) and/or runtime settings until its
  milestone gate; default behavior does not change in M0–M4 except the normal 3D
  engine migration at M2, which retains fallback and settings control.
- `CONTRIBUTING.md` asks for `make check` before every pull request and for
  discussion before changes to engine classes. This plan needs no engine change;
  if a step turns out to need one, stop and discuss it first.

### 1.4 How to read the implementation steps

Each milestone below has a work package table (what and why) followed by
**implementation steps** (how, in order). The rules are:

- One step is about one commit or one small pull request. Every step leaves the
  application building and the tests green.
- Steps inside a work package are in order. "Order" lines say how the work
  packages of a milestone depend on each other.
- Steps are referenced as work package plus step number, so "step 1.2.4" is
  step 4 of WP 1.2.
- "Check" names the test or observation that proves the step is finished. A step
  without a check is covered by the next one that has one.
- File names are proposals that follow the layout in the architecture document,
  section 2.1. Existing files are given with their current names.

---

## 2. Milestone 0 — Feasibility spikes and guardrails

**Goal:** replace assumptions with measured evidence on the real target
runtimes/hardware and confirm the architecture's highest-risk paths before
committing to the full build-out.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 0.1 | OpenXR sidecar spike: minimal host with Vulkan stereo, local-floor head tracking, Touch controller aim/grip/trigger/stick actions, and clean exit. Run and record on local Linux/WiVRn with Quest 3; prepare the Windows/Meta Horizon Link build, probe, and run instructions for the requester's later validation. | Build/run notes, logs/screenshots, runtime matrix, issues list. Capability probe output for Vulkan, input profiles, blend modes, passthrough extensions; explicit list of deferred Windows/Meta checks. |
| 0.2 | Vulkan/RT benchmark spike on representative scene (room, stage, ~20 fixtures, trusses, volumetric beams): PBR raster baseline, ray-query shadow/AO test, dynamic resolution, stereo/multiview. Run locally on the RTX 4090; prepare the benchmark script/configs for floor-card validation (GTX 1660 / RX 580) by the requester later. | Frame-time table at 72/90 Hz for local RTX 4090, VRAM estimates, recommended tier thresholds, go/no-go for RT-Reduced/RT-HW; deferred floor-card results clearly marked pending. |
| 0.3 | Offscreen Vulkan → QWidget normal-view spike: async readback, no UI stalls. | Measured normal-view FPS/latency and a minimal integration design. |
| 0.4 | Environment import spike: parse a real GLB/OBJ room, normalize W×D×H, build LOD + CPU BVH/TLAS, test a malformed file. | Asset path proof, limits/edge cases, library choice confirmed. |
| 0.5 | Process/isolation spike: main shell launches/kills a mock host, startup timeout, crash recovery, IPC snapshot/live stream framing. | Automated test proving main app continues after host kill; protocol notes. |
| 0.6 | Local hardware/test-scene setup (RTX 4090, Linux/WiVRn, Quest 3) and deferred-validation checklist for Windows/Meta Link, Meta developer setup, and floor GPUs; ADRs updated with measurements. | Reproducible test scenes, scripts, documented local runtime setup, requester handoff checklist; Gate 0 decision record. |

### Implementation steps

Order: 0.6 (steps 1–2) first, then 0.1 and 0.5 in parallel with 0.2 and 0.3; 0.4
can happen at any time. Spike code lives in `spikes/vr/` on its own branch and is
**not** merged. Only the measurements and decisions move on.

**0.1 OpenXR spike**

1. Build the OpenXR loader from a pinned source release with the same toolchains
   as CI: MinGW on Windows (Windows CI build), GCC on Linux (local run). Check: a
   program that lists runtime name and extensions runs locally on Linux; the
   Windows build is green in CI and ready for the requester's later run.
2. Extend it into a probe that writes a JSON report: runtime and version, API
   version, extensions, blend modes, recommended eye resolution, refresh rates,
   Vulkan device chosen by the runtime. Keep this tool; WP 5.2 reuses it.
3. Create a Vulkan session through `XR_KHR_vulkan_enable2` and clear each eye to a
   different color. Check: seen in the local Quest 3 on WiVRn; the Meta Link path
   is built and documented but execution is deferred per D4.
4. Draw a floor grid and a cube with local-floor tracking. Check: the grid lies on
   the real floor, and one metre in the scene is one metre in the room (local
   Linux/WiVRn).
5. Add aim and grip poses plus all buttons, and log the active interaction
   profile. Check: complete input list for Touch Plus on local WiVRn; record
   Windows/Meta Link input as deferred validation.
6. Test session changes: take the headset off, open the system menu, quit from the
   headset, stop the runtime, unplug the cable. Record the states received
   locally on WiVRn; repeat on Windows/Meta when the requester validates later.
7. Test passthrough path A locally: `ALPHA_BLEND` on WiVRn with each available
   video codec, looking for dark areas that turn transparent. Prepare path B
   (`XR_FB_passthrough` on Meta Link with a developer account, cable and Air
   Link) for the requester's later test; Gate 0 decides from available evidence
   whether path B stays in scope (if still untested, it remains conditional and
   deferred, not advertised as supported).

**0.2 Vulkan benchmark**

1. Fix the reference scenes: S (room, stage, 20 fixtures, 10 trusses), M (100
   fixtures), L (scene S plus a 250k-triangle room). Generate them from code so
   they are identical everywhere.
2. Render stereo offscreen at the eye resolution the runtime recommends for
   Quest 3, and log CPU and GPU times per pass as CSV. Run locally on the RTX 4090.
3. Measure the raster baseline: PBR, 8 shadow maps, simple volumetric beams, at
   100%, 80%, and 60% render scale, with and without multiview.
4. Add ray-query shadows and AO on the local RTX 4090. Prepare the same benchmark
   for floor cards that do not report `rayQuery`; record that fact with driver
   version when the requester runs it. If time allows, try a compute BVH.
5. Repeat the best configurations while the local Linux/WiVRn runtime streams to
   Quest 3, because video encoding uses the same GPU.
6. Check the floor cards against Meta's current GPU list for Horizon Link and
   write the benchmark instructions for the requester. Write the local tier
   table with P50/P95/P99 numbers; floor-card columns stay explicitly pending.

**0.3 Normal view spike**

1. Render offscreen at 1080p and read back through a ring of three staging
   buffers without waiting on the current frame.
2. Paint the `QImage` in a plain `QWidget` using the same path `Preview3DView`
   uses. Check: latency and GUI-thread time per frame, also on a high-DPI screen.
3. Kill the device on purpose (device lost) and time the switch to OpenGL.

**0.4 Import spike**

1. Load three real rooms (Blender GLB, SketchUp or CAD export, OBJ) with `cgltf`
   and `tinyobjloader`, fit them to given dimensions, and print bounds and counts.
2. Run `meshoptimizer` for LODs and build a CPU BVH; record time and memory at
   250k and 2M triangles.
3. Feed truncated and randomly changed files to the parsers with sanitizers on.
   Check: every failure is an error message, never a crash.

**0.5 Process isolation spike**

1. Start a mock host with `QProcess`, connect through `QLocalSocket`, and exchange
   a token and a version.
2. Stream a scene snapshot and 60 Hz live data for 200 fixtures; measure bandwidth
   and GUI-thread cost.
3. Add mock failures: exit at start, hang before the handshake, hang while
   running, crash while running, ignore the quit request. Check: the main window
   keeps redrawing in every case and no process is left behind.

**0.6 Hardware, scenes, decision**

1. Write down the exact local setup: OS build, RTX 4090, driver, headset
   firmware, WiVRn/runtime version, connection type. Write the equivalent
   checklist for deferred hardware (Windows/Meta Link, Meta developer setup,
   floor GPUs) for the requester.
2. Follow the local Linux/WiVRn setup from scratch on a clean user account to
   find hidden steps (unknown sources, active runtime, codecs). Check what can be
   checked from the Windows setup docs, but record Meta Link execution as
   deferred per D4.
3. Collect the results in `docs/vr/m0-results.md`, update the ADRs, tiers, and
   estimates, and answer each Gate 0 item with yes, no, changed, or deferred to
   requester validation.

**Estimate:** 3–4 EW.  
**Exit criteria (Gate 0):**

- A Quest 3 stereo/controller session is proven locally on Linux/WiVRn; Windows/Meta
  Link checks are prepared and recorded as deferred requester validation per D4.
- Local RTX 4090 measurements support either the proposed RT tiers or an
  explicitly reduced claim (for example, RT-HW only; Raster guaranteed on the
  mainstream floor), and benchmark scripts/checklists are ready for floor-card
  validation; floor results remain marked pending until the requester runs them.
- Offscreen normal-view and IPC/kill spikes meet the design assumptions, or
  their alternatives are chosen before M1/M2.
- The team agrees on the tier/hardware claim that will be tested in M3, with
  deferred Windows/Meta and floor-card claims explicitly listed.
- D1 path B (Windows/Meta passthrough) decision is recorded: keep behind probe
  with deferred acceptance, or drop from M7.

**Stop/redirect rule:** if local Linux Quest 3 bring-up is blocked by an
external runtime issue, record the gap and continue with mock/software tests;
the affected hardware gate stays open until the requester can test it. If the
local RTX 4090 measurements show even the reduced raster stereo baseline cannot
sustain the target, the performance floor/scene budget must be renegotiated
before M2/M3; floor-card claims remain provisional until validated.

### Pre-M1 bug fixes (decided D3)

These are small standalone fixes in the current 3D Preview before the M1 solver
refactor. They run in parallel with M0 or immediately before M1, one commit each
with a regression test.

**P1 — B1: multi-head intensity gates**

1. In `FixtureScene::updateLive()` make per-head intensity multiply the fixture
   level (master × dimmer × head dimmer × shutter/strobe gate), matching the
   architecture edge-case contract instead of replacing it.
2. Add a test with a multi-head fixture and head dimmers: master dimmer and
   shutter/strobe affect all heads. Check: head intensity respects every gate;
   reference dumps that intentionally change are updated and explained.

**P2 — B5: hiding must not delete Fixture Monitor data**

1. Separate 3D visibility from monitor-item deletion: hiding a fixture in 3D must
   keep its gel color, name, flags, and linked copies in `MonitorProperties`.
   An explicit remove action remains the only path that removes monitor data.
2. Add a test: hide/show a fixture in 3D and verify the complete monitor item set
   is unchanged; removing from the monitor still updates the 3D view. Check:
   hide/show round-trip preserves all Fixture Monitor data.

**Estimate:** small (about 0.5–1 EW combined), run in parallel with M0 or before
M1; not included in the M0 spike estimate.

---

## 3. Milestone 1 — Preview3D core, fixture contract, collision, commands

**Goal:** extract the headless core that all frontends and tests share, with the
fixture edge-case matrix and undoable edits, while the existing renderers keep
rendering the normal 3D Preview.

| WP | Work | Key files/areas |
|---|---|---|
| 1.1 | Create core library/build gates; define `Preview3DScene`, IDs, revisions, serializable `SceneLayout`, live state, settings. CMake option/feature detection keeps Qt 5/macOS builds unchanged. | `ui/src/preview3d/core/scene/`, CMake, feature flags. |
| 1.2 | Implement neutral `FixtureDescriptor` adapter from QLC+ fixture/mode/head data and `FixtureLightSolver`; migrate existing `FixtureScene` semantics (RGB/CMY/extras, wheels, gobos, prisms, strobe, pan/tilt, multi-head, smoke). Implement every row of the architecture's edge-case contract with deterministic time profiles and diagnostics. | `core/lighting/`, `ui/src/preview3d/fixturescene.*` adapter; tests with synthetic + repository fixture definitions. |
| 1.3 | Implement collision mesh sources for room/stage, truss geometry, fixture body prototypes; CPU BVH with closest-hit/any-hit/masking; ray tests against brute-force reference; define mesh/material classes used later by GPU BLAS. | `core/collision/`; collision test corpus. |
| 1.4 | Implement `Preview3DEditController` command transactions, revision checks, scoped undo/redo, and adapters so desktop truss/fixture panels and VR (future) use it. Preserve MonitorProperties/3D extras sync. Operate-mode rejection. | `core/commands/`, `trussscene.*`, `fixturescene.*`, `fixturepanel.*`, `trusspanel.*`, `preview3d.*`. |
| 1.5 | Add `Preview3D` schema v2 (lighting ambient, environment placeholder, schema version), defaults for old files, forward-compatible unknown-element skip, load/save round-trip tests. | `core/persistence/`, `preview3d.{h,cpp}`, tests. |
| 1.6 | Make the old renderer consume the adapted scene/solver snapshot without changing visual behavior; keep the software/OpenGL tests green. | `preview3dsceneframe.h`, `preview3drenderbackend.*`, `preview3dview.cpp`. |

### Implementation steps

Order: 1.1 → 1.2 and 1.3 in parallel → 1.6 → 1.4 → 1.5. Do 1.6 before 1.4 so that
the solver is proven in the visible application before editing changes too.

**1.1 Core library and scene model**

1. Add a Qt 5 configure-and-build job to CI **before** touching the code. Today no
   job covers Qt 5, so a break would go unnoticed.
2. Save reference images and `FixtureInstance` dumps of the current preview for 10
   to 15 representative projects. They are the baseline for "no regression".
3. Add the `qlcpluspreview3dcore` target with the CMake options from the
   architecture document and an empty test `ui/test/preview3dcore`. Check: a CI
   script fails if the target links Widgets or `qlcplusengine`.
4. Add `CoordinateSystem` with tests for axes, rotations, and round-trips.
5. Add `Preview3DScene`, `TrussPiece`, `TrussLink`, `FixturePlacement` (keyed by
   fixture, head, and linked index), settings types, stable IDs, and
   `SceneRevision`. Include the live-state source (`Operate` vs `Design live
   preview`) and the Design live-preview view flag in the model/encoding from the
   start (D2).
6. Move the truss geometry functions (`segments()`, `localPorts()`, `xform()`)
   into the core; `Truss` keeps its interface and calls them.
7. Add snapshot encoding and decoding with a version number. Check: random scenes
   survive a round-trip, truncated data returns an error.

**1.2 Fixture descriptor and solver**

1. Add `FixtureDescriptor` and an adapter in `ui/` that builds it from `Fixture`,
   `QLCFixtureMode`, heads, channels, and capabilities. Check: the adapter runs
   over every definition in `resources/fixtures` without crashing and reports
   the classes it cannot describe.
2. Move `shutterStateFor()`, `computeHeadOutput()`, the wheel, gobo, and prism
   logic, and `beamDirection()` into the solver **unchanged**. Check: the output
   equals the dumps from step 1.1.2.
3. Emit `LightEmitter` records, first for single-head fixtures, then for multi-head
   fixtures, bars, and matrices.
4. Fix the remaining known differences from the baseline document, section 2.5,
   one commit each with a test: 16-bit pan, tilt, and dimmer; accumulated phase
   instead of `time × frequency`. (B1/gate multiplication was fixed in pre-M1 P1;
   keep its regression test in the solver suite.)
5. Copy Stage Geometry calibration into the descriptor and compose mounting and
   pan/tilt exactly once. Check: directions match `fixtureAimData()` results.
6. Add the optics that do not exist today, one commit each: zoom, iris, focus and
   frost, framing shutters. Every one needs a fallback when channels are missing.
7. Move the smoke simulation into the core with a fixed step and a seed.
8. Go through the edge-case table (architecture 5.4) row by row. Name each test
   after its row, and add a test that fails when a row has no test.
9. Add rate-limited diagnostics and the emitter cap with prioritization.

**1.3 Collision**

1. Add `CollisionMesh` (triangles, material class, object key) and builders for
   room, stage, truss, connectors, and each `FixtureModel` body.
2. Write a brute-force ray test first and keep it as the reference.
3. Add the BVH: one tree per mesh plus a top level over instances. Check: 100,000
   random rays give the same hits as brute force, including grazing rays and rays
   that start inside a mesh.
4. Support instance updates without rebuilding meshes, and measure the cost for
   scenes S and M.
5. Add masks for self-occlusion and material rules (opaque, masked, blended).
6. Replace `beamRay()` and `beamHit()` in `preview3dview.cpp` with BVH queries
   behind a switch; compare with the old results. Differences are expected at
   trusses (triangles instead of capsules); list them.

**1.6 Old renderers on the new snapshot**

1. Write an adapter that fills `Preview3DSceneFrame` from the core snapshot and
   solver output.
2. Switch the OpenGL backend, then the software renderer, to the adapter. Check:
   reference images match within tolerance, except for the pre-M1 fixes and the
   fixes listed in 1.2.4.
3. Remove the duplicated live extraction from `FixtureScene`; keep its public
   interface for the tutorials and Virtual Console users.
4. Add the Design-mode **Live preview** toggle (D2) to 3D Preview, default off,
   persisted with the other view flags. When on in Design, `FixtureScene` tracks
   and publishes live channel values tagged as `Design live preview` without
   changing `Doc::mode`; Operate still streams live automatically. Check: editing
   a truss/fixture with live preview on updates the lighting and remains
   undoable; toggle off restores static design lighting; default is off.

**1.4 Commands and undo**

1. Add `Preview3DEditController` with revision checks, a result type (`accepted`
   or a reason), and an empty undo stack.
2. Add the truss commands. Moving a linked truss moves its group, so the inverse
   must store the transform of every moved piece.
3. Route `trusspanel.cpp` and the truss drag in `preview3dview.cpp` through the
   controller. Add the gesture functions so one drag is one undo entry.
4. Add the fixture commands. Store the complete monitor items before a removal and
   restore them on undo. (B5 is already fixed in pre-M1 P2; the remove command
   still needs the full inverse.) Check: gel color, name, and linked copies
   survive remove + undo.
5. Route `fixturepanel.cpp` and the fixture drag through the controller. The panel
   currently calls three setters per edit; make that one command.
6. Handle outside changes: moving a fixture in the Fixture Monitor, a Stage
   Geometry calibration, and deleting a patched fixture each create a revision and
   drop affected undo entries.
7. Reject edits in Operate mode, clear the stack on project load, and add
   Undo/Redo buttons and shortcuts to the 3D Preview. Check: 1,000 random commands
   followed by 1,000 undos give the original scene (raise the 100-entry limit for
   this test).

**1.5 Schema v2**

1. Collect sample projects from older versions, including ones without a
   `<Preview3D>` element.
2. Write `SchemaVersion`, `<Lighting>`, and an `<Environment Mode="Cuboid">`
   placeholder; read them with defaults. Omit them while they hold default values,
   so untouched projects do not change.
3. Define what happens with a higher `SchemaVersion`: load what is known, show a
   warning, and do not overwrite the file without asking.
4. Check: v1 → v2 → load round-trip, unknown elements are skipped, and the current
   release opens a v2 file.

**Estimate:** 8–10 EW.  
**Exit criteria (Gate 1):**

- The fixture edge-case matrix is fully implemented and tested; real fixture
  definitions cover every major class; invalid inputs return safe empty/clamped
  results with diagnostics.
- CPU BVH matches brute-force intersection on randomized test rays; room, stage,
  truss, and fixture-body collision are included; existing beam preview uses the
  new collision for trusses/stage.
- Every desktop 3D edit goes through commands; undo/redo works for truss and
  fixture edits, including MonitorProperties sync; Operate mode rejects edits.
- Old projects load unchanged; new XML round-trips; old/new schema tests pass.
- Pre-M1 fixes P1/P2 have regression tests; the Design **Live preview** toggle
  works (default off), editing remains enabled, and live-state source is distinct
  from Operate.
- All existing `preview3d` tests and the full QLC+ 4 test suite pass.

---

## 4. Milestone 2 — Vulkan engine v2 and normal 3D Preview migration

**Goal:** replace the primary normal-view GPU path with the new PBR/volumetric
Vulkan engine, keeping OpenGL/software fallback. This milestone delivers the
"3D engine must be improved by a lot" requirement before VR.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 2.1 | Vulkan device/instance lifecycle, capability/feature probing, queue/thread model, offscreen render target, shader build pipeline, pipeline cache, diagnostics/timing. | Engine creates/destroys cleanly; forced-failure fallback; unit/smoke tests (headless Lavapipe in CI where available, hardware locally). |
| 2.2 | GPU scene/geometry system: cached static room/stage/trusses, instancing, fixture procedural mesh library with LODs, mesh/material/asset handles, transition/uniform buffers, GPU culling. | Replaces per-frame fixture VBO rebuild; CPU upload counts drop; scene renders fixture classes with PBR primitives. |
| 2.3 | PBR surface shading, clustered light list from solver emitters, ambient lighting term + slider, volumetric beams using collision data, haze/smoke rendering, HDR/post/tone mapping/AA. | Ambient control and lighting visible in normal 3D; golden images for representative scenes; deterministic seed mode. |
| 2.4 | Normal 3D backend: async offscreen image presentation into `Preview3DView`, adaptive quality, `Auto` selection (Vulkan → OpenGL → Software), settings/diagnostics and fallback tests. | Normal 3D Preview uses Vulkan when available; explicit OpenGL/Software still work; context/device failure falls back without crash; UI interaction remains responsive. |
| 2.5 | Performance and visual parity pass on normal view scenes; legacy behavior documented as fallback; benchmark scripts/handoff ready for deferred floor and integrated-GPU validation per D4. | Performance report at 1080p on local RTX 4090; deferred target results marked pending; no blocking stalls; existing renderer tests adapted/extended. |

### Implementation steps

Order: 2.1 → a thin version of 2.4 (steps 1–2) → 2.2 → 2.3 → rest of 2.4 → 2.5.
Getting an empty Vulkan image into the widget early makes everything after it
visible and testable.

**2.1 Device and shaders**

1. Add the `qlcpluspreview3drender` target and find or fetch the pinned Vulkan
   headers. Check: configuring without them switches the feature off with a
   message and does not fail.
2. Create instance and device with a capability structure (API version, multiview,
   ray query, memory, timestamps). Enable validation layers in debug builds.
3. Set up shader compilation at build time, embed the SPIR-V in the binary, and
   store the pipeline cache per driver version.
4. Add memory allocation, a frame ring with deferred deletion, and timestamp
   queries.
5. Add a Lavapipe job to Linux CI that renders a triangle and compares the image.
   Treat every validation error as a test failure.
6. Handle device loss, out-of-memory, and missing features as return values. Add a
   test hook that forces each one.

**2.4 Normal view backend, part 1**

1. Add `VulkanPreview3DRenderBackend` behind the existing
   `Preview3DRenderBackend` interface, clearing the image to a color.
2. Add the `vulkan` setting value and the environment switch. Keep `gpu` as
   OpenGL. `Auto` does **not** choose Vulkan yet.

**2.2 GPU scene**

1. Upload meshes from the same `CollisionMesh` source as WP 1.3, plus normals and
   material IDs.
2. Draw room, stage, and trusses with instancing. Truss pieces of the same type and
   size share a mesh.
3. Build the procedural fixture library: one mesh set per `FixtureModel`, with
   separate moving parts for yoke and head, and two or three LODs.
4. Upload only changed instances. Check: a static scene uploads nothing, and one
   moving head changes only its own transforms.
5. Add frustum culling and LOD selection, with counters in the diagnostics.

**2.3 Lighting and effects**

1. Render to an HDR target in linear color, then add tone mapping. Alpha stays
   intact through all passes (needed for passthrough later).
2. Add PBR shading with the ambient term and its slider. Check: ambient 0 with no
   light gives a completely black image.
3. Add spot, point, and rectangular emitters with clustered culling, then colors,
   gobo cookies, and framing.
4. Add shadow maps for the most important emitters, with a cap and caching. This is
   the final solution for the Raster tier, not a temporary one.
5. Add volumetric beams with depth-aware blending, clipped by the emitter's shadow
   map and the CPU beam length.
6. Add haze and smoke, then anti-aliasing and the selection outline.
7. After each step, add a golden image for one scene with fixed time and seed.

**2.4 Normal view backend, part 2**

3. Present through the staging ring from spike 0.3; never wait for the GPU on the
   GUI thread.
4. Redraw only on changes; add adaptive resolution. Check: an idle scene uses no
   measurable GPU time.
5. Add the crash guard (architecture 7.5). Check: a process killed during Vulkan
   init starts with OpenGL next time and says why.
6. Let `Auto` try Vulkan → OpenGL → Software, extend the settings dialog and
   diagnostics, and extend the fallback tests.

**2.5 Parity and performance**

1. Compare the legacy and new renderers side by side for all reference projects;
   choose the default ambient value from this comparison.
2. Measure scenes S, M, and L at 1080p locally on the RTX 4090. Prepare the same
   benchmark for the requester to run on a floor card and an integrated GPU
   (D4); many users run QLC+ on laptops without a dedicated GPU, so define the
   result there too once measured, even if it is "use OpenGL".
3. Have at least three users try it on their own shows before `Auto` changes in a
   release.

**Estimate:** 12–15 EW.  
**Exit criteria (Gate 2):**

- Normal 3D Preview can select Vulkan and renders room, stage, truss, all fixture
  classes, live colors/beams, ambient, smoke/haze with quality visibly better
  than the legacy OpenGL path.
- Performance meets the normal-view budget (section 7.6 of architecture) on
  representative scenes; idle view does not burn CPU/GPU continuously when
  nothing animates.
- Forced Vulkan init/frame failure returns to OpenGL/software with a clear
  diagnostic; Qt 5 and macOS builds still compile and use the existing path.
- Ambient setting persists in the project and updates live.

---

## 5. Milestone 3 — Hybrid ray tracing, real-time beams, quality tiers

**Goal:** deliver the lighting quality requirement: ray-traced per-fixture
visibility/shadows, AO, reflections, limited bounce, ambient integration, and
collision-accurate volumetric beams, with honest hardware tiers.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 3.1 | GPU collision: BLAS for prototypes/static environment and TLAS instances; dynamic transform updates, mask/self-occlusion handling, geometry rebuild queue; parity tests vs CPU BVH. | Truss/fixture moves update TLAS within a frame; environment collision included; debug view shows BLAS/TLAS instances. |
| 3.2 | RT lighting pipeline: emitter sampling, shadow/visibility rays, soft shadows, ambient occlusion, roughness-aware reflections, optional one-bounce diffuse/ambient contribution; per-light budgeting; temporal reprojection, denoise, TAA; strobe/discontinuity rejection. | RT-HW lighting on supported hardware; reference tests (brute-force/CPU or fixed-seed golden scenes) and visual comparison. |
| 3.3 | Tier management: RT-HW / RT-Reduced / Raster detection, Auto selection, dynamic render scale, downgrade policy, quality settings and telemetry/diagnostics. M0 decides whether RT-Reduced uses ray-query scaling or a compute-BVH path. | Benchmarks and a support matrix; locally RT-HW and Raster pass on the RTX 4090; mainstream-floor Raster acceptance is recorded when the requester runs it later (D4) and remains pending until then. |
| 3.4 | Collision-accurate volumetric beams and cookies: cone/rect/prism/gobo/barn-door emitters clipped by TLAS/BVH, per-fixture shadows in haze, surfaces lit by beams, smoke/haze integration without temporal trails; CPU footprint preview parity. | Image tests for beam blocking by truss/fixture/environment; moving beam has no stale collision; gobo/color/prism/framing tests. |
| 3.5 | Performance hardening and quality presets; frame-time stability, shader occupancy, BVH build/refit costs, memory/VRAM measurement; normal-view and stereo budgets. | Frame-time percentile tables, memory reports, documented recommended settings per tier. |

### Implementation steps

Order: 3.1 → 3.2 and 3.4 in parallel → 3.3 → 3.5. The VR host does not exist yet, so
stereo budgets are measured with an **offscreen stereo benchmark** that uses the eye
resolution and view matrices recorded in M0. Gate 5 repeats the measurement in the
headset.

**3.1 Acceleration structures**

1. Turn the M0 benchmark into a permanent tool (`preview3d_bench`) that writes CSV
   and can compare two runs.
2. Build one BLAS per mesh, with compaction for static ones. Skip everything when
   the device lacks the extensions.
3. Build the TLAS per frame from instance transforms, with masks and custom IDs that
   match the CPU object keys.
4. Queue BLAS builds so that a large mesh change is spread over several frames while
   the old one stays in use.
5. Compare GPU and CPU: run the ray corpus from WP 1.3 through a compute shader.
   Check: identical objects, and distances within a small tolerance.

**3.2 Ray-traced lighting**

1. Replace shadow maps with one shadow ray per pixel for the selected emitters, with
   the bias and self-exclusion rules from architecture 6.3. Check: no light leaks at
   wall corners, and no fixture shadows its own beam.
2. Sample the emitter's aperture for soft shadows.
3. Add motion vectors and temporal accumulation with separate history per eye.
4. Reject history on strobe edges, fast color changes, scene revisions, and
   disocclusion. Check: one frame after a strobe closes, no light is left.
5. Add ray-traced AO at half resolution, then the denoiser.
6. Add reflections by roughness, then the optional diffuse bounce, each with its own
   switch and measured cost.
7. Write a slow reference renderer (many rays, no denoiser) for the tests and
   compare the average error per scene.

**3.4 Beams in haze**

1. March beams with shadow rays per sample in the RT tiers; keep shadow maps in the
   Raster tier. Both use the same scattering function.
2. Apply gobo, color wheel sectors, prism, and framing inside the volume, not only
   on surfaces.
3. Drive density from the core smoke simulation.
4. Check with image tests: a truss, a fixture, and an imported wall (test mesh) each
   cut a beam, and a fast-moving beam leaves no trail.

**3.3 Tiers**

1. Detect candidates from the device features, then run a short micro-benchmark once
   per driver version and store the result.
2. Implement the reduction order: render scale first, then ray counts, then number
   of shadowed emitters, then the tier. Going back up needs a longer stable period
   than going down, so quality does not flicker.
3. Prepare tier switches in the background so that they do not cause a visible
   hitch.
4. Show tier, scale, and the reason for the last change in diagnostics; add a manual
   override.
5. Decide on RT-Reduced from the M0 data. If no card needs it, remove the tier
   instead of maintaining it untested.

**3.5 Hardening**

1. Run the benchmark locally on the RTX 4090 and record P50/P95/P99 and VRAM;
   prepare the same run and recording sheet for the requester's deferred
   floor-card/integrated-GPU validation (D4).
2. Test the worst cases: 300 fixtures, one large pixel matrix, all strobes on, and
   every beam aimed at the camera.
3. Run validation layers and a one-hour soak per tier. Check: memory stays flat.
4. Publish the recommended settings per tier.

**Estimate:** 12–16 EW (hardware-dependent tuning can overlap M4/M5).  
**Exit criteria (Gate 3):**

- Locally on the RTX 4090, ray-traced lighting passes visual/quality review and
  the stereo frame budget in the offscreen benchmark at the tested tier/render
  scale.
- Raster holds the 72 Hz budget locally on the reference scenes; no "RT required
  for VR" dependency. Mainstream floor-card (GTX 1660 / RX 580 class) acceptance
  is recorded from the requester's later run per D4 and stays pending/labeled
  unverified until then. Gate 5 confirms the local headset results.
- Ambient control composes correctly with fixture lighting and AO; zero ambient
  is truly fixture/emissive-only; no fireflies/NaN/temporal ghosting in
  automated stress scenes.
- Beam collision and surface lighting agree for room, stage, trusses, fixture
  bodies, and imported environment (environment hook may be exercised with a
  test mesh before M4 UI).
- No regression to normal 3D fallback behavior.

---

## 6. Milestone 4 — Environment model import and persistence

**Goal:** support one imported 3D model per project as the room/space
environment, with defined dimensions, alignment, collision, and cuboid fallback.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 4.1 | Import library integration (cgltf, tinyobjloader), parser hardening, limits, error reporting, worker-thread import with progress/cancel. | Rejects malformed/oversized/unsupported files with actionable messages; does not block UI; unit/fuzz corpus. |
| 4.2 | Normalization pipeline: bounds/units/up-axis, W×D×H mapping (uniform/non-uniform), anchor/offset/yaw, mesh cleanup, LOD generation (`meshoptimizer`), collision mesh, material/occluder classification, texture handling. | Imported room renders and occludes beams in normal 3D; dimension/alignment tests with synthetic/asymmetric models; fallback cuboid on failure. |
| 4.3 | Persistence/asset delivery: embedded compressed XML asset (default) and linked relative path option, hash verification, session cache for the VR host, broken-asset fallback. | Save/load round-trip preserves environment and dimensions; moving project keeps embedded asset; linked missing file falls back safely; old projects unaffected. |
| 4.4 | Desktop UI: settings/Environment section, preview-before-replace, fit-to-cuboid, reset/remove, asset statistics/warnings, collision toggle. | UI tests/manual checklist; replacing/removing environment keeps scene/trusses/fixtures valid. |
| 4.5 | Renderer integration: environment materials/PBR/alpha, BLAS/TLAS and CPU BVH sharing, LODs; performance/VRAM validation; legacy fallback behavior per D6 (OpenGL simplified untextured mesh; software cuboid + notice). | 250k-triangle target environment within budget; 2M-triangle hard-limit behavior tested; no duplicate collision geometry drift; fallback renderers match D6 and keep the asset/settings intact. |

### Implementation steps

Order: 4.1 → 4.2 → 4.5 (raster part) → 4.3 → 4.4 → 4.5 (ray tracing part, after WP
3.1).

**4.1 Import library**

1. Add `cgltf`, `tinyobjloader`, and `meshoptimizer` as pinned sources with their
   license files, linked only into the core.
2. Define `ImportedModel` (meshes, materials, images, bounds, warnings) and one error
   type with texts a user can act on ("This file uses Draco compression. Export it
   again without compression.").
3. Write the GLB/glTF reader, then the OBJ/MTL reader. Validate every index, offset,
   and count before use.
4. Enforce the limits while reading, not afterwards. Restrict external files to the
   model's folder.
5. Run it on a worker thread with progress and cancel. Check: cancelling at any
   point, or closing the application, leaves nothing running.
6. Add a fuzz target and a corpus of valid and broken files to the tests.

**4.2 Normalization**

1. Bake node transforms, convert to QLC+ axes, and apply units (glTF is metres; OBJ
   asks the user).
2. Fit to width, depth, and height with uniform or free scaling, place relative to the
   room center, and apply yaw. Check with an asymmetric L-shaped test room that
   nothing is mirrored.
3. Remove degenerate triangles; generate missing normals; fix winding for mirrored
   transforms.
4. Generate LODs and the collision mesh. Check: the LODs do not open gaps that let
   light through.
5. Map materials to opaque, masked, or blended.

**4.5 Renderer, part 1**

1. Draw the environment with textures, mipmaps, and alpha modes in the Vulkan engine.
2. Use it instead of the room shell for the CPU BVH and shadow maps; keep the stage.
3. Implement the decided legacy fallback behavior (D6): OpenGL shows a simplified
   untextured environment mesh; software shows the cuboid with a visible notice
   and uses cuboid-only bounds for its preview. Check: switching renderers never
   deletes the imported asset or its dimensions, and returning to Vulkan/OpenGL
   shows the imported environment again.

**4.3 Persistence**

1. Pack multi-file models into one asset and hash it (SHA-256).
2. Save and load the embedded form; stream the base64 data instead of holding several
   copies in memory. Check: save time and autosave time with a 50 MB model.
3. Add the linked form with a relative path and hash. Missing or changed files show a
   notice, keep the settings, and use the cuboid.
4. Add the session cache for the host, readable only by the current user, and delete
   stale caches at startup.
5. Test: move the project to another folder and to the other OS, open it with an
   older version, and corrupt the payload.

**4.4 Desktop UI**

1. Add the Environment section with import, dimensions, aspect lock, offset, yaw, and
   collision.
2. Show the preview (bounds, triangle count, size, warnings) before replacing
   anything.
3. Send every change through `SetEnvironment`, so undo works. Undoing a replacement
   needs the old asset, so keep it in the cache until the undo entry is gone.
4. Add fit-to-room, reset, and remove; make all texts translatable.

**4.5 Renderer, part 2**

4. Add the environment BLAS and rerun the CPU/GPU ray comparison with it.
5. Measure scene L and a 2M-triangle model, including VRAM and import time.

**Estimate:** 6–8 EW after M1 (renderer hooks depend on M2/M3; UI can progress in
parallel).  
**Exit criteria (Gate 4):**

- A real GLB/OBJ room imports, is scaled to entered dimensions, aligns with the
  cuboid/stage, and blocks light correctly in normal 3D and VR host tests.
- Embedded project save/load works on Windows/Linux; hash/path failure handling
  never crashes or loses the rest of the scene.
- Import happens off the GUI thread; malformed assets fail safely; limits and
  warnings are documented.
- Environment fallback to cuboid on missing/broken assets is automatic and
  visible in diagnostics; legacy renderers match D6 (OpenGL simplified mesh,
  software cuboid + notice) without losing the imported asset/settings.

---

## 7. Milestone 5 — Isolated OpenXR host, IPC, stereo, lifecycle

**Goal:** make VR launchable from the normal 3D Preview with real head/controller
tracking and live scene sync, isolated in a helper process and off by default.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 5.1 | Protocol v1: message types, CBOR/binary framing, handshake/versioning, snapshot/delta/live-state/command encoding, bounded queues, validation/fuzz tests; mock host and mock runtime mode for CI. | Round-trip/fuzz tests; host and main app can run without physical VR in CI. |
| 5.2 | Main-app VR client/supervisor: compile/runtime availability, settings (`enabled` false default, quality/passthrough), toolbar/status UI, start/stop, timeouts, heartbeat, failure diagnostics, cleanup, project-load/new stop behavior. | Lifecycle tests with fake host: startup timeout, crash, hang, app quit, load/new; main UI remains responsive; disabled by default. |
| 5.3 | Host foundations: separate IPC/main vs render thread, asset cache and environment loading, scene store, immutable snapshot swap, live DMX/live-preview stream with source flag (D2), OpenXR instance/session/Vulkan binding, stereo swapchains, multiview where available, optional depth layer. | Stereo image on local Quest 3; environment renders; live lights update; no main-thread blocking; runtime session loss handled. |
| 5.4 | OpenXR input/tracking: local-floor reference space, action sets/bindings, head + aim/grip poses, trigger/squeeze/stick/buttons/menu, haptics, tracking-loss and focus/visibility handling, hand/controller loss. | Controller input log/UI test on hardware; tracking-loss pauses interaction safely; runtime dashboard/focus transitions handled. |
| 5.5 | End-to-end synchronization: scene revision snapshots after edits, coalesced live stream, settings/mode/recenter commands; stale revision probes; diagnostics and soak tests. | Start/stop ×30 soak, host kill during stream, project edits while VR runs; no stale scene after snapshot replacement; memory/Socket cleanup clean. |

### Implementation steps

Order: 5.1 → 5.2 with the mock host → 5.3 → 5.4 → 5.5. WP 5.1 and 5.2 need no headset
and can start as soon as M1 is done.

**5.1 Protocol**

1. Write the message list and framing as a short specification in
   `docs/vr/protocol.md`, including maximum sizes and who may send what in which
   state.
2. Implement framing and encoding in the core. Check: round-trip tests for each
   message; oversized, truncated, and unknown messages are rejected.
3. Add the handshake with token and version. A mismatch gives a clear message.
4. Add bounded queues: latest wins for snapshots and live data, never drop edits or
   results.
5. Build `qlcplus-vr-host --mock`, with options for each failure from spike 0.5.
6. Add the fuzz target for the decoder on both sides.

**5.2 Main application side**

1. Add `VrSettings` with VR **off** by default and the settings page.
2. Implement the state machine from architecture 9.1 as a class without UI, so all
   transitions can be tested.
3. Add process start, timeouts, heartbeat, and the stop sequence (quit → terminate →
   kill). On Windows, use a job object so the host also dies if QLC+ crashes; on Linux
   use the parent-death signal.
4. Add the toolbar button and status strip. Check: with VR off, there is no button, no
   process, and no OpenXR call.
5. Connect project load, new project, application exit, kiosk mode, and mode changes.
6. Add the "check my setup" action that runs the probe from spike 0.1 in a separate
   process and shows the result in plain words.
7. Run the whole lifecycle suite against the mock host in CI, on Windows and Linux.

**5.3 Host**

1. Create the executable with an IPC thread and a render thread and no Widgets. Check:
   it links neither `qlcplusui` nor `qlcplusengine`.
2. Receive a snapshot, build the GPU scene in the background, and swap it in between
   frames. Check: a large edit causes no visible freeze in the headset.
3. Move the OpenXR code from the spike into `xr/`, cleaned up, with every result code
   checked and every session state handled (architecture 9.3).
4. Render stereo with multiview if available, using the hidden-area mask. Submit depth
   when supported.
5. Evaluate the solver at the predicted display time using the shared time base. Check:
   a strobe looks the same in the headset and on the desktop.
6. Load assets from the cache by hash; a wrong hash is an error, not a guess.
7. Repeat the Gate 3 measurements in the headset, including encoder load.

**5.4 Input**

1. Add the action set and bindings for all profiles listed in the architecture.
2. Draw simple controller models and the aim ray. Check: pointing at a marker one to
   ten metres away feels exact.
3. Add haptics, and handle lost tracking, a sleeping controller, focus loss, and
   recentering.
4. Add basic movement (stick move and snap turn), so the alpha is usable. Comfort work
   follows in WP 6.2.

**5.5 Synchronization and soak**

1. Send a snapshot after each accepted command, merging bursts during a drag.
2. Send live data at up to 60 Hz only when values changed and live output is active
   (Operate, or Design with the D2 live-preview toggle on), including the source
   flag; reduce the desktop 3D frame rate while VR runs.
3. Test desktop edits, patch changes, Operate switches, and the Design live-preview
   toggle while VR is running.
4. Automate 30 start/stop cycles and kill the host at random moments. Check: no
   leftover process, socket, or cache.
5. Run a one-hour session locally on Linux (and on Windows when available/requester
   validation later) while DMX output is active. Check: DMX timing is not worse
   than without VR. This matters more than VR quality, because QLC+ controls real
   shows.

**Estimate:** 8–11 EW.  
**Exit criteria (Gate 5):**

- On local Quest 3 (Linux/WiVRn), VR starts from the normal 3D Preview, shows
  stereo 3D room/trusses/fixtures/live lights, and tracks head + controllers.
  Windows/Meta Link validation is recorded when the requester runs it later per
  D4 and is not advertised as verified beforehand.
- VR is disabled by default; enabling and launching is explicit; closing VR
  returns to a fully usable normal 3D view.
- Killing/crashing/hanging the host never blocks or crashes the main app;
  startup/IPC failures produce a useful diagnostic.
- Scene edits (from desktop in this milestone) appear in VR with correct
  revisions; environment/live DMX and Design live-preview updates do not leak
  memory and keep their source distinct.
- The Gate 3 frame budgets are confirmed in the headset on locally available
  hardware (RTX 4090); deferred floor hardware remains pending requester
  validation.
- DMX output timing with VR running is not measurably worse than without it.

---

## 8. Milestone 6 — VR navigation and scene editing UX

**Goal:** make VR a useful 3D view editor: move around, construct/move/change
trusses and placed fixtures with VR-friendly controls, undo, and operate-mode
safety.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 6.1 | VR UI framework: host-side panel layout/text/sliders/steppers/buttons rendered to textures, controller ray hit testing, wrist and radial menus, haptic feedback, panel scale/distance/localization hooks; Design **Live preview** toggle (D2). | Usable menus in headset; no VR keyboard needed; interaction latency measured; strings translatable; live preview toggle and active badge work. |
| 6.2 | Navigation/comfort: room-scale origin, snap/smooth turn, smooth locomotion with vignette, recenter, seated/standing, guardian/boundary awareness, reset camera to stage; tracking loss handling; **no virtual wall collision and room-floor/stage step-up per D7**. | Comfort checklist and usability test; no forced camera movement; left-handed mode works; walls passable, stage floor transition works. |
| 6.3 | Selection/manipulation: aim-ray selection with outline, direct grip translation, axis/plane/rotation gizmos, snapping (grid/angle/surface/port), cancel/restore, optimistic ghost + commit transaction + reject rollback. | Precise move/rotate of trusses and fixtures; desktop concurrent edit conflict is rejected cleanly; no partial mutations. |
| 6.4 | Truss construction/editing: create truss from palette, snap/link to free ports, end-handle/property edits, type/profile/size/bay/color/visibility/vertical/place-on-floor, delete/unlink/link tool, property parity with desktop panel. | Full task test: build a small linked truss rig, edit dimensions/color, move, unlink/delete, undo/redo. |
| 6.5 | Fixture placement/editing: patched-but-unplaced fixture palette, surface/truss snapping, placement preview, property parity (X/Y/Z, yaw, pitch, visible), remove-from-3D/Monitor, read-only patch info. Creating a placed instance is supported; creating a new patch or editing fixture definitions is not. | Task test: place fixtures from patched list, orient/edit, remove, undo; verify MonitorProperties sync and project load/save. |
| 6.6 | Undo/redo/mode/conflict UX: VR undo/redo buttons/chords wired to main stack, Operate mode read-only badge and tool disabling, rejection messages, synchronized selection where useful. | Operate-mode test; conflict/stale revision test; desktop/VR edit interleaving test. |
| 6.7 | Usability study: at least 5 representative users (lighting/technical users if available) perform navigation, truss creation/link, fixture placement, property edit, undo; record completion time, errors, simulator sickness, SUS-style feedback; iterate before beta. | Report with issues triaged; blocker UX issues fixed; comfort defaults validated. |

### Implementation steps

Order: 6.1 → 6.2 → 6.3 → 6.6 (steps 1–2) → 6.4 → 6.5 → rest of 6.6 → 6.7. Do a short
informal test with one or two people after 6.3 and after 6.4. Finding out in 6.7 that
grabbing feels wrong is too late.

**6.1 VR panels**

1. Render a `QImage` panel into a texture and place it in the scene. Check: normal text
   is readable at arm's length at 80% render scale.
2. Add button, toggle, slider, stepper, list, and color swatch with hover, press, and
   disabled states.
3. Add ray hit testing. A press that starts on a panel must not select something behind
   it.
4. Add the wrist panel and the radial menu, both usable with either hand.
5. Load translations in the host and test with a long language such as German.
6. Allow driving the widgets with recorded input, so panel logic is tested in CI.
7. Add the Design **Live preview** toggle (D2) and its active badge to the
   lighting/wrist panel. Route it through main-app view settings, not a scene
   edit. Check: toggling changes live lighting in headset and desktop while
   editing stays enabled in Design; default stays off.

**6.2 Movement**

1. Implement the `VrOrigin` rig: physical movement and stick movement combine in one
   place.
2. Add speed, snap angle, smooth turning, vignette, seated offset, and the left-handed
   layout.
3. Add recenter and "go to front of stage" with a fade.
4. Implement the decided movement behavior (D7): no virtual wall collision (room
   or imported walls), and stepping up/down between the room floor and the stage
   deck. Keep runtime guardian events respected and the floor/stage height
   transition comfortable (optional fade). Check: pass through a wall, walk onto
   and off the stage, and confirm no invisible wall blocks the rig.

**6.3 Selection and moving**

1. Add ray selection with an outline. Prefer small objects near the ray, because truss
   braces are thin.
2. Build the interaction state machine (idle, hover, selected, dragging, waiting for the
   answer) without rendering, and test every transition, including lost tracking in
   each state.
3. Add direct grabbing with a local preview, then arrows, planes, and rotation rings.
4. Add snapping to grid, angle, surface, and port, with a visible hint.
5. Commit on release: send one request, show the preview until the answer, and restore
   on rejection or after a timeout. Check with an artificially slow and a rejecting main
   application.

**6.6 Undo, mode, conflicts, part 1**

1. Connect Undo and Redo to the main application's stack.
2. Lock all editing in Operate mode and show why. Check: switching to Operate during a
   drag cancels it cleanly.

**6.4 Trusses**

1. Add the palette with type, profile, and size, and a ghost on the pointer.
2. Place on the floor, on the grid, or on a free port. Placing on a port creates truss and
   link in **one** command, so one undo removes both.
3. Add length handles and the property panel with the same limits as `trusspanel.cpp`.
4. Add link and unlink tools and deletion, including linked groups.
5. Go through the desktop panel field by field and tick off the parity list.

**6.5 Fixtures**

1. Send the list of patched but unplaced fixtures and keep it up to date.
2. Place with snapping: hanging below a truss, or standing on floor or stage. Set yaw and
   pitch sensibly for each case.
3. Add the property panel (X, Y, Z, yaw, pitch) and the read-only patch information.
4. Add removal with a text that says the patch is kept.
5. Check: place, edit, remove, undo, save, reload. The Fixture Monitor shows the same
   positions at every step.

**6.6 Undo, mode, conflicts, part 2**

3. Test conflicts: edit or delete the same object on the desktop during a VR drag.
4. Add optional selection sync, if the informal tests show it is useful.

**6.7 Usability study**

1. Write the tasks and the success criteria before inviting anyone.
2. Include at least one person who has never used VR and one lighting technician.
3. Keep sessions under 30 minutes, and stop at the first sign of discomfort.
4. Fix the blockers and repeat the failed tasks with new people.

**Estimate:** 10–14 EW.  
**Exit criteria (Gate 6):**

- All desktop truss/fixture 3D view properties and actions have a VR path (as
  defined in the architecture property parity list), with undo/redo and
  authoritative main-app state.
- Users can build a linked truss rig, place/orient fixtures from the patched
  list, adjust ambient/passthrough settings, and undo changes in VR without
  touching desktop panels.
- Operate mode is view-only in VR; no path lets VR edit while in Operate. The D2
  Design live-preview toggle works in VR, defaults off, and never changes mode.
- Movement matches D7: no virtual wall collision; stage step-up/down works;
  runtime guardian still respected.
- Usability gate passes with no unresolved blocker for selection, creation,
  editing, comfort, or data loss; known limitations are documented.

---

## 9. Milestone 7 — Passthrough and VR environment alignment

**Goal:** add optional passthrough with a 0-default blend slider where the
runtime supports it, disable it cleanly everywhere else, and let the imported
room model align with the physical space in VR.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 7.1 | Passthrough capability abstraction/probe: extensions, blend modes, composition flags, runtime/version detection; settings model and disabled-state explanations in desktop and VR UI; slider 0–100% default 0, persisted. | Supported/unsupported state matrix; controls disabled with clear reason on runtimes without either mechanism; no crash. |
| 7.2 | Passthrough behind one interface: **(A) standard `ALPHA_BLEND` blend mode, used by WiVRn on Linux — committed first**; (B) `XR_FB_passthrough` layer on Windows + Meta Horizon Link with a developer account — **only if Gate 0 keeps it in scope (D1)**. Alpha-preserving renderer output, slider mapping/calibration, session state/events (lost/reinit), transparency fade of environment backdrop vs rig/beams. | Local Quest 3/WiVRn test for path A: 0% opaque; intermediate blend; 100% virtual rig/beams over passthrough; runtime state loss returns to 0/opaque; GPU cost measured. If path B is kept, implement behind the probe and record Windows/Meta hardware acceptance as deferred to the requester (D4). |
| 7.3 | VR environment alignment: align imported model floor/origin/yaw to local-floor/physical room; desktop and in-VR controls/handles, preview, commit via command, recenter, persist alignment. | Real-room alignment test with passthrough and with virtual-only view; changes undoable and saved. |
| 7.4 | Cross-feature settings: ambient/passthrough/render tier/comfort synchronization between desktop and VR; documentation/setup wizard text for each supported passthrough path (including Meta developer requirements only if path B is kept); diagnostics. | Settings round-trip/live update tests; setup docs verified on clean local Linux/WiVRn setup; Windows/Meta guide prepared for requester validation if path B is kept. |

### Implementation steps

Order: 7.1 → 7.2 path A → 7.3 → 7.2 path B (only if Gate 0 kept it) → 7.4.
Alignment (7.3) is useful without passthrough too, so it is not blocked if a
path fails or is dropped.

**7.1 Probe**

1. Add the `PassthroughProvider` interface with `none`, `blend mode`, and `FB layer`.
2. Probe at session start and report the result with a reason code in `hello`.
3. Map each reason to one plain sentence for desktop and VR. Check: the mock host can
   report every reason, and the UI shows the right text.

**7.2 Passthrough**

1. Verify alpha through the whole renderer with a test image: room 0, solid objects 1,
   beams add color without covering.
2. Path A: switch between `OPAQUE` and `ALPHA_BLEND` with the slider. Test on local
   Quest 3/WiVRn with each codec and document the ones that damage dark areas.
3. Fade only the environment materials, and show their received light as "light
   catchers" at high slider values.
4. Tune the slider curve on local hardware so that 50% also looks like half.
5. If Gate 0 kept path B: create and destroy the passthrough layer, handle its state
   events, and pause it at 0 to save power. Record Windows/Meta Link acceptance as
   deferred to the requester (D4); if Gate 0 dropped it, keep the provider stub and
   disabled reason only.
6. Handle loss during a session: fade back to opaque, notify, and keep the stored slider
   value.
7. Measure GPU cost and check the result with ambient light at 0 and at maximum.

**7.3 Alignment**

1. Add coarse alignment: grab the model by the floor, with yaw and height locked by
   default.
2. Add two-point alignment: mark two real corners with the controller, and pick the same
   two in the model. This gives position and yaw without fiddling.
3. Commit through `SetEnvironment`, so it can be undone and is saved with the project.
4. Check: after restarting VR and recentering, a marked real corner is within 5 cm of the
   virtual one. If the runtime's floor origin moves between sessions, offer a quick
   re-align step instead of promising persistence.

**7.4 Settings and setup guide**

1. Synchronize ambient, passthrough, tier, and comfort settings in both directions, with
   the last change winning.
2. Write the setup guides per platform. Write the Windows/Meta guide for the
   requester if path B is kept (or as a capabilities note otherwise); it has to
   say that Meta limits this feature to developer accounts.
3. Let someone else follow the local Linux/WiVRn guide on a clean setup. Hand the
   Windows/Meta guide and validation checklist to the requester for later
   validation (D4); do not claim it verified before results are recorded.

**Estimate:** 4–6 EW.  
**Exit criteria (Gate 7):**

- Slider defaults to 0 and has no effect until the capability is confirmed; at
  the supported local setup (WiVRn) it visibly blends passthrough as specified
  and can return to opaque.
- WiVRn passthrough works through the standard blend mode, or the reason why it
  does not is documented and the control is disabled there.
- Path B (Windows/Meta) is present only if Gate 0 kept it; it remains behind the
  capability probe, and its Windows/Meta acceptance is recorded only after the
  requester tests it later (D4). If not verified, it is not advertised as
  supported.
- On runtimes with neither mechanism, passthrough is disabled with an accurate
  explanation while VR works normally.
- Runtime/extension/composition failure never crashes; VR drops to opaque and
  notifies.
- Imported room alignment can be adjusted in VR and desktop and persisted.

---

## 10. Milestone 8 — Hardening, packaging, release

**Goal:** turn the opt-in feature into a supportable release without changing
the default experience and without regressing Qt 5, macOS, or QLC+ 5.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 8.1 | Performance/stability hardening: long-soak VR sessions (≥1 hour), edit/live-stream stress, large environment/fixture counts, leak/VRAM checks, dynamic tier edge cases, frame-time percentile tuning; prepare requester validation for deferred Windows/Meta and floor-GPU targets. | Soak/benchmark reports; no unbounded memory/handle growth; documented minimum/recommended hardware and runtime matrix with locally verified vs requester-verified vs pending. |
| 8.2 | Packaging: Windows NSIS (helper exe, openxr_loader, Qt runtime via windeployqt including offscreen/minimal plugin if needed, licenses); Linux AppImage/deb/rpm (helper, openxr loader, runtime discovery, docs); ensure Qt 5/macOS/qmlui unaffected. | Installers/packages launch normal app; VR files are optional/present only when built; runtime discovery tested on clean systems. |
| 8.3 | CI: Windows + Linux Qt 6 builds with VR deps; core/solver/protocol/renderer headless tests (mock host, Lavapipe/skip hardware); Qt 5 + macOS builds; code coverage for core; static checks. | CI green across matrix; explicit skip reasons for hardware-only tests; artifact checks for helper/loader/shader resources. |
| 8.4 | QA/security: runtime matrix, kill/hang/tracking/environment/passthrough failure matrix, IPC/asset fuzzing, malformed project tests, permissions/cleanup, localization string audit, accessibility/comfort checklist. | Bug tracker exit criteria (no open P0/P1, documented P2), test reports, localized builds smoke-tested. |
| 8.5 | Docs and diagnostics: user setup guide per OS/runtime, Quest Link/WiVRn steps, passthrough developer settings, supported hardware, troubleshooting, diagnostics export, architecture/ADRs and limitation statements. | Docs published/installed; diagnostics copy/save includes runtime, GPU, tier, IPC/errors, no sensitive data beyond local paths (reviewed). |
| 8.6 | Beta and release gate: opt-in beta feedback, fix blockers, default-off release notes, final sign-off against requirement traceability. | Release checklist signed; VR flag default false; rollback = disable setting/remove helper without affecting normal app. |

### Implementation steps

Order: 8.3 and 8.2 first, because packages are needed for every other test, then 8.1 and
8.4 in parallel, then 8.5 and 8.6. Basic CI jobs already exist from WP 1.1, 2.1, and 5.2;
this milestone completes them.

**8.1 Stability**

1. Repeat the one-hour soak per platform and tier while a real show file runs.
2. Test 300 fixtures, the largest allowed model, and constant editing. Record memory,
   handles, and VRAM over time.
3. Tune the tier switching from recorded frame times. Publish minimum and recommended
   hardware from measurements only; separate local RTX 4090 evidence from
   requester-validated Windows/Meta and floor-card evidence.

**8.2 Packaging**

1. Windows: add the host, OpenXR loader, and licenses to `qlcplus4Qt6.nsi`; add the host to
   the `windeployqt` call in `build.yml`. Do not ship the Vulkan loader; it belongs to the
   driver.
2. Linux: install the host in the AppImage, `debian/`, and `qlcplus.spec`. Keep the system
   Vulkan loader out of the AppImage.
3. Test the AppImage with WiVRn as a native install and as a Flatpak, because the runtime
   library is loaded into our process.
4. Test uninstall and update, and start on a clean machine without Vulkan, without OpenXR,
   and without a GPU.

**8.3 CI**

1. Build with VR on for Windows (MinGW) and Linux, and with VR off once per platform.
2. Run core, protocol, mock-host, and Lavapipe tests. Print a list of skipped hardware
   tests in the summary.
3. Extend the existing "Verify GPU 3D preview is enabled" step so that a release cannot
   lose Vulkan or VR unnoticed.
4. Check package contents automatically. Add nightly fuzzing.
5. Keep the Qt 5, macOS, and QLC+ 5 jobs green, and confirm they contain no VR files.

**8.4 QA and security**

1. Turn the failure table (architecture 11.3) into a checklist and run what is
   available locally on Linux; prepare the Windows/Meta portion for the
   requester's deferred validation (D4).
2. Review the IPC endpoint: other users of the same computer cannot connect, a wrong token
   is refused, and the host cannot make the main application open files.
3. Run the complete manual plan from section 11.3 and record the versions used.
4. Check translations, left-handed use, seated use, and color-blind readability.

**8.5 Documentation**

1. Write one setup guide per platform, a troubleshooting table based on real failures from
   M0 to M7, and a page with known limits.
2. Submit the user documentation to the `qlcplus-docs` repository, as `CONTRIBUTING.md`
   asks for new options.
3. Review the diagnostics export for personal data (user names in paths, network names).

**8.6 Release**

1. Publish a beta with VR off by default, and collect feedback for a fixed time.
2. Fix P0 and P1 issues, and write down the accepted P2 issues.
3. Go through section 12 and link the evidence for every row.
4. Hand the deferred validation checklist to the requester (Windows/Meta Link and
   Meta developer setup, floor GPUs, any untested runtimes/passthrough path) and
   record the results; targets without recorded evidence stay labeled pending
   and are not advertised as verified.
5. Test the way back: turn VR off, delete the host file, and install the previous version.
   The normal application and the projects must still work.

**Estimate:** 8–11 EW.  
**Exit criteria (Gate 8 / Definition of Done):**

- Every requirement row in section 12 has evidence and an owner sign-off.
- Linux and Windows installers include everything needed for VR; a clean
  machine without an OpenXR runtime still runs QLC+ normally and shows VR
  unavailable/disabled cleanly.
- Real Quest 3 validation is recorded locally for Linux/WiVRn. Windows/Meta Link
  and floor-GPU validation requested by D4 is recorded from the requester's later
  test before those targets are labeled verified; optional runtimes are labeled
  experimental/tested/pending accurately.
- Passthrough acceptance is recorded per actually tested path (local WiVRn blend
  mode; Meta Link with a developer account only if path B was kept and later
  verified by the requester); unverified/unavailable runtimes show disabled UI
  and accurate docs.
- Performance budgets are measured and documented; local RTX 4090 results and
  requester floor-card results are clearly separated; RT tiers are accurately
  labeled and the mainstream-floor claim is only made once floor evidence is
  recorded (otherwise labeled pending).
- Qt 5, macOS, and QLC+ 5 builds/tests pass unchanged; VR is off by default.

---

## 11. Test and verification strategy

### 11.1 Test layers

| Layer | Scope | Runs where |
|---|---|---|
| **Core unit tests** | Scene/revision serialization, fixture solver matrix, time/strobe profiles, coordinate conversions, environment normalization/limits, command undo/redo/conflicts, XML v1/v2 round-trip and dumps. | CI (Qt 6 Linux/Windows), no GPU/headset. |
| **Collision tests** | CPU BVH vs brute force random rays; ray/capsule/box/box-face cases; masks/bias/alpha rules; CPU vs GPU TLAS queries on hardware; truss/fixture/environment beam blocking cases. | CPU in CI; GPU/hardware subset with skip diagnostics. |
| **Renderer tests** | Device init, shader compile, offscreen frame smoke, fallback paths, deterministic seeded golden images with tolerance, RT/Raster comparison invariants (ambient zero/full, occlusion), dynamic resolution, memory counters. | CI via software Vulkan/Lavapipe where practical; real GPU + hardware RT in hardware lab; hardware-only tests skip clearly. |
| **Protocol/host tests** | Framing/versioning/fuzz/limits, mock host lifecycle (start, timeout, crash, hang, stop), heartbeat, latest-wins live stream, stale revision conflicts, main-app responsiveness, cleanup on project load/exit. | CI with a mock host executable. |
| **VR runtime tests** | Session/tracking/actions, stereo output, runtime focus/loss, passthrough capability probes, controller mapping, environment alignment. | Hardware lab on Quest 3 + Windows Meta/Linux WiVRn; automated where OpenXR mock/conformance tools allow; mandatory manual checklist before gates. |
| **Usability/comfort tests** | Task completion (navigate, create/link truss, place/orient fixture, property edit, undo, mode lock), errors/time, simulator sickness/comfort feedback. | M6/M8 with representative users and headset. |
| **Performance benchmarks** | Representative scenes: normal view 1080p; VR room + 20 fixtures + trusses; environment 250k/1M triangles; live animation/strobe; RT tiers, render scales, dynamic resolution; report P50/P95/P99 frame times, CPU/GPU ms, VRAM/RAM, startup/stop. | Hardware lab, scripted and versioned scenes/results; compare against budgets and previous milestone. |

### 11.2 CI and repository layout

- Extend `ui/test/preview3d` (or add `ui/test/vr`) with core tests that do not
  require VR hardware; keep tests fast enough for regular CI, with a longer
  benchmark/fuzz job separately.
- Add a CMake build matrix for Qt 6 Linux/Windows that finds or fetches pinned
  OpenXR/Vulkan headers/loader and shader tooling, builds the helper and core,
  runs unit/mock tests, and verifies packaged artifacts. The Windows job uses
  MinGW. Keep the existing macOS jobs, and **add** a Qt 5 job (none exists
  today); verify that neither includes VR sources or requires new libraries.
- CI does not claim hardware validation. Store hardware lab results with
  date/runtime/driver/GPU/headset/firmware and a reproducible scene/benchmark
  script; link them in milestone gate records.
- Add fuzz targets/corpus (preferably libFuzzer where available, otherwise
  deterministic mutation tests) for model import and IPC decoding; run bounded
  jobs in CI/nightly.
- Deterministic test mode: fixed seed/time, fixed resolution, shader/image
  tolerance, no wall-clock-dependent acceptance. Performance tests are reported
  separately and never fail regular CI on runner variance.

### 11.3 Key acceptance test scenarios (must exist by release)

1. **Start/stop/restart VR** repeatedly with the main app open; main app remains
   responsive and project state is unchanged by starting.
2. **Host crash/kill/hang** during idle, live DMX streaming, and an active
   drag; main app continues; no zombie process/socket/cache; retry succeeds.
3. **Edit conflicts:** desktop moves a truss while VR proposes a stale move;
   main rejects, host rolls back, both show authoritative result.
4. **Project lifecycle:** save while VR active; load/new project stops VR first;
   closing app cleans up host even if runtime is hung.
5. **Operate mode:** VR view follows live DMX; edit tools disabled; desktop mode
   switch updates VR immediately. Separately, Design-mode **Live preview**
   (default off) follows live DMX/Simple Desk values while editing remains
   enabled, with the source clearly labeled as Design preview.
6. **Fixture matrix:** synthetic + real fixtures across every contract row,
   including strobe discontinuities, moving heads with calibration, multi-head
   matrices, invalid/missing definitions, and remove/mode-change while live.
7. **Collision:** beam stops at imported wall geometry, truss brace, fixture
   body (not its own), stage edge, and floor; moving truss/fixture updates in the
   next frame; transparent environment materials do not block.
8. **Environment:** import asymmetric GLB with dimensions, embed, save/move
   project, reload, verify dimensions/collision; missing linked asset falls back
   to cuboid; malformed/oversized input fails without touching current scene.
9. **VR interaction:** build linked truss rig, place/orient patched fixture,
   edit properties, undo/redo, delete/unlink; verify desktop and saved project
   match.
10. **Passthrough:** 0/intermediate/100% behavior on WiVRn (blend mode) and on
    Meta Link with a developer account; Meta Link without a developer account and
    unsupported runtimes show the right explanation; runtime state loss resets to
    opaque without crash; slider persists but defaults to 0 on first run.
11. **Platform build regression:** Qt 5 and macOS configure/build/test unchanged;
    QLC+ 5 job unaffected; packaging includes helper only where built.
12. **Performance:** declared tiers meet budgets on their hardware; mainstream
    floor runs interactive VR via fallback/tier; normal view meets budget;
    diagnostics report actual tier/resolution/frame times.
13. **DMX first:** with VR running at full load, DMX output timing, audio, and the
    Virtual Console behave as they do without VR.
14. **Renderer crash guard:** kill QLC+ during Vulkan start; the next launch uses
    OpenGL and explains why.
15. **Fixture Monitor sync:** remove a fixture with gel color and linked copies in
    VR, undo, and find the Fixture Monitor unchanged. Hiding (not removing) a
    fixture in 3D preserves its Fixture Monitor gel/name/flags/linked copies (B5).
16. **Design live preview:** enable the D2 toggle on desktop and in VR, change
    live values and edit trusses/fixtures; confirm Design mode remains active,
    edits stay undoable, Operate live state is distinct, default is off, and the
    setting round-trips.
17. **Environment fallbacks:** import an environment, switch to OpenGL (simplified
    untextured mesh) and software (cuboid + visible notice), return to Vulkan and
    confirm the imported asset/dimensions are intact.
18. **VR movement:** walk through virtual/imported walls and step up/down between
    room floor and stage; confirm no invisible wall blocker, floor/stage height
    transition works, and runtime guardian events are still honored.

---

## 12. Requirement traceability

| Requirement from the request | Architecture / plan | Acceptance evidence |
|---|---|---|
| 3D engine improved substantially in performance and quality | M2; engine v2 (section 7) | Normal 3D migrated to Vulkan/PBR/instancing/LOD/HDR; benchmarks vs legacy; fallback tests; parity/golden images. |
| Proper raytraced lighting | M3; hybrid RT (sections 7.1–7.4) | RT-HW visual/quality review + frame budget; per-fixture shadows, AO, reflections, bounce; no path tracing claimed. |
| Adjustable ambient light | M2/M3; lighting settings (section 7.2) | Slider works live in normal/VR, 0 = off, persisted in XML, visual/numeric tests. |
| Proper real-time-looking collision system | M1/M3; collision (section 6) | Shared CPU/GPU collision world for room/stage/environment/trusses/fixtures; beam blocking tests; next-frame update; self-occlusion tests. |
| All fixture edge cases handled | Pre-M1 P1/P2 + M1; contract (section 5.4) | B1/B5 fixed separately with regression tests before M1; edge-case matrix fully tested with synthetic + real fixture defs; explicit fallback/diagnostics; no crashes/NaNs. |
| VR support initially, launchable from normal 3D view | M5; entry/settings (sections 10.1, 11.1) | Toolbar Start VR only when enabled; default off; VR launches from 3D Preview and returns cleanly. |
| Head and controller tracking, moving in 3D, manipulating 3D view | M5/M6; OpenXR + interaction (sections 9.3, 10.2–10.3) | Local Quest 3 tracking test; locomotion/turn/recenter with D7 wall/stage behavior; selection/grab/gizmo editing test. |
| Environment: cuboid base + import one model with defined dimensions | M4; environment (section 8) | GLB/OBJ import with W/D/H/alignment, LOD/collision, embed/link persistence, cuboid fallback, tests; legacy fallbacks match D6 (OpenGL simplified mesh, software cuboid + notice). |
| VR construct/move/change trusses and fixtures with intuitive controls | M6; property parity/tools (section 10.3) | Task/usability tests; create/link/edit/delete fixtures/trusses; undo/redo; conflict rollback. Also Design Live preview toggle (D2). |
| VR runs alongside normal app, not default, can be enabled | M5; supervisor/settings (sections 9, 11) | Default-off setting; host process isolation; normal app responsive and usable during VR; lifecycle tests. |
| Meta Quest 3 on Windows and Linux | M0/M5/M7/M8; platform matrix (baseline section 4.10) | Local Quest 3 Linux/WiVRn sessions recorded; Windows/Meta Link and floor validation prepared and recorded from requester testing later per D4; docs/installers; runtime diagnostics; unverified targets labeled pending. |
| Optional passthrough with slider, default 0 | M7; passthrough (section 10.4) | Local WiVRn blend-mode test (0/intermediate/100%); D1: path B built only if Gate 0 keeps it, tested by requester later before support claim; default 0; disabled state elsewhere; state-loss tests. |
| VR only replaces 3D view, not control surface | Scope guard (baseline section 3.2, architecture section 10) | No Virtual Console/Function/patch/audio UI in VR; operate-mode lock; no mode switching from VR. |
| Graceful fallback, never crash main app when possible | M1/M5/M8; failure matrix (architecture section 11.3) | Mock + hardware kill/hang/lifecycle tests; runtime/device/readback/passthrough failures; diagnostics; no crash. |
| Implemented for QLC+ 4 (`ui/`, not `qmlui/`) | Source layout (architecture section 2.1) | New modules/executable under `ui/`; Qt 5/macOS gates; QLC+ 5 untouched. |
| Cross-platform Windows, Linux, maybe macOS | Baseline section 4.10; M0/M8 | Linux locally verified with Quest 3/WiVRn and RTX 4090; Windows build/CI/packaging prepared and validated by requester later per D4; macOS compiles normal app without VR, explicit unsupported status. |

---

## 13. Definition of Done (release gate checklist)

- [ ] M0–M8 gates recorded with evidence; any deferred item explicitly accepted
      and documented.
- [ ] VR enabled only by explicit user opt-in; stock install has VR
      disabled and no OpenXR process/runtime access.
- [ ] Sidecar process lifecycle and failure isolation verified; main app never
      blocks on VR startup/rendering/IPC.
- [ ] Quest 3 PC VR verified locally on Linux/WiVRn. Windows/Meta Horizon Link
      and floor-GPU validation is recorded from the requester's deferred testing
      before those targets are labeled verified; secondary Linux runtimes are
      documented as tested/experimental/pending accurately.
- [ ] Passthrough verified with slider 0/intermediate/100% on each path that is
      announced as supported (local WiVRn path A; path B only if Gate 0 kept it
      and the requester validates it); all others show accurate disabled UI.
- [ ] Fixture edge-case matrix, collision, environment import, commands/undo,
      protocol, and performance test suites pass. Pre-M1 B1/B5 fixes are landed
      with regression tests; D2 live preview, D6 environment fallbacks, and D7
      movement behavior are verified.
- [ ] Normal 3D Preview meets quality/performance budgets and falls back to
      OpenGL/software safely; legacy settings/tests preserved.
- [ ] Qt 5, macOS, and QLC+ 5 builds/tests remain green; packages contain the
      right files for each platform and license notices.
- [ ] Release notes and setup/troubleshooting docs explain hardware/runtime
      requirements, limitations, and how to disable/uninstall VR components.
- [ ] No open P0/P1 bugs; known P2 limitations documented with owners.

---

## 14. Open points and next step

All people-decisions D1–D7 are settled and recorded in
[Open points](04-open-points.md), and the full program with two full-time
engineers is approved (D5). The remaining open items there are verification facts
(V1–V12), technical details (T1–T12), and existing preview bugs (B1–B6, with B1
and B5 scheduled as pre-M1 fixes). Gate reviews go through that list and close or
move every due item.

Local live testing is limited to this Linux PC with an RTX 4090 and Quest 3 (D4);
Windows/Meta Link and floor-GPU checks are prepared now and validated by the
requester later, and are labeled pending until then. The next step is to start
**Milestone 0** on an implementation branch with benchmark scenes, runtime probe
scripts/checklists, and the minimal OpenXR/Vulkan host spike. No implementation
has been started in this planning branch other than documentation.
