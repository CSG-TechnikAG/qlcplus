# QLC+ 4 VR Mode — Milestoned Delivery Plan

Status: proposed delivery plan  
Date: 2026-12-23  
Target: QLC+ 4 Qt Widgets UI (`ui/`), Qt 6 VR on Windows and Linux; Qt 5/macOS non-VR builds unchanged  
Related documents: [Baseline and feasibility](01-baseline-and-feasibility.md) · [Architecture](02-architecture.md) · [Index](README.md)

This plan turns the architecture into gated, reviewable milestones. It is
designed so that each milestone leaves the repository in a working state, the
normal 3D Preview never depends on VR working, and the feature stays off by
default until the final release gate.

---

## 1. Planning assumptions

- **Team:** one senior graphics/Vulkan engineer, one Qt/C++ application engineer,
  and shared QA/hardware support. Estimates are in engineer-weeks (EW) and are
  ranges; parallel work is called out. A solo developer should expect the
  calendar duration to roughly double.
- **Hardware access is a prerequisite.** Milestone 0 and every performance or
  passthrough gate need:
  - Meta Quest 3 (Touch Plus controllers) + suitable USB cable/Wi-Fi 6 setup;
  - Windows 11 PC with Meta Horizon Link and a Vulkan-capable GPU;
  - Linux PC with WiVRn (and optionally SteamVR/ALVR);
  - representative GPUs: mainstream floor (GTX 1660 / RX 580 class) and an
    RT-capable GPU (RTX 3060-class or better).
  Without hardware, the plan can still build and test core logic, but it cannot
  honestly claim VR, performance, or passthrough acceptance.
- **Qt 6 + C++17** is required for the new engine, core, and VR host. Qt 5 and
  macOS continue to build the existing QLC+ 4 application and renderer without
  the new modules.
- **Single new graphics API:** Vulkan. D3D12/Metal are not in scope.
- **Scope is fixed by the non-goals in the baseline document** (PC VR only, no
  path tracing, no native Quest app, no control-surface replacement, no VR
  patching/definition editing, no Linux passthrough promise).

### 1.1 Milestone summary

| Milestone | Outcome | Estimate (EW) | Depends on | Gate |
|---|---|---|---:|---|---|
| **M0** | Feasibility spikes, hardware benchmarks, ADRs confirmed | 3–4 | — | Gate 0: runtime + performance + isolation credible |
| **M1** | Headless Preview3D core, fixture solver contract, CPU collision, commands/undo, schema v2 | 8–10 | M0 | Gate 1: core tests + no normal 3D regression |
| **M2** | Vulkan engine v2 (PBR, cached geometry, volumetrics, ambient) + normal 3D view migration | 12–15 | M1 | Gate 2: parity, performance, fallback |
| **M3** | Hybrid RT lighting, collision-real-time beams, quality tiers, denoise/TAA | 12–16 | M2 | Gate 3: measured tier budgets; mainstream floor |
| **M4** | Environment model import, dimensions/alignment, embedding, collision integration | 6–8 | M1 (renderer hook M2) | Gate 4: import, round-trip, limits, fallback |
| **M5** | Isolated OpenXR host, IPC, stereo, tracking/controllers, opt-in lifecycle | 8–11 | M1, M2 | Gate 5: tracking, live scene, kill/soak tests |
| **M6** | VR navigation, selection/gizmos, truss/fixture creation and editing, properties, undo, comfort | 10–14 | M5 | Gate 6: task usability + edit correctness |
| **M7** | Capability-gated passthrough with 0-default slider, VR environment alignment | 4–6 | M4, M5, M6 | Gate 7: Windows Meta path + clean unsupported state |
| **M8** | Hardening, packaging, CI, QA matrix, docs, beta/release | 8–11 | all | Gate 8: release checklist, stock default off |
| **Total** | | **71–95 EW** (+25% buffer ≈ 89–119 EW) | | |

With two full-time engineers plus shared QA, the critical path is roughly
9–12 months after M0 hardware access; a solo implementation is roughly
1.5–2.5 years. M4 (environment) can run in parallel with M3/M5 after M1, and
parts of M5 (host lifecycle/protocol/mock mode) can start once the core protocol
exists. This is a program plan, not a promise of a single release date.

### 1.2 Incremental releases

The milestones deliberately produce useful checkpoints before VR:

| Release checkpoint | Contents | User-visible result |
|---|---|---|
| **A. Engine foundation** | M1 + M2 | Normal 3D Preview gets the new renderer, better performance/quality, ambient light control, command undo; legacy fallback intact. No VR UI yet. |
| **B. Environment preview** | M4 (can ship with A or after M3) | Desktop 3D Preview can import one room model with dimensions and see it lit. |
| **C. VR alpha (internal)** | M3 + M5 | Head-tracked stereo VR from 3D Preview on Quest 3 PC VR, live lights and environment; navigation only. Opt-in developer setting. |
| **D. VR beta (opt-in)** | M6 + M7 | VR creation/editing of trusses and fixtures, passthrough on supported Windows/Meta setups. Still default off. |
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

---

## 2. Milestone 0 — Feasibility spikes and guardrails

**Goal:** replace assumptions with measured evidence on the real target
runtimes/hardware and confirm the architecture's highest-risk paths before
committing to the full build-out.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 0.1 | OpenXR sidecar spike: minimal host with Vulkan stereo, local-floor head tracking, Touch controller aim/grip/trigger/stick actions, and clean exit. Run on Windows/Meta Horizon Link and Linux/WiVRn (WiVRn or SteamVR fallback). | Build/run notes, logs/screenshots, runtime matrix, issues list. Capability probe output for Vulkan, input profiles, blend modes, passthrough extensions. |
| 0.2 | Vulkan/RT benchmark spike on representative scene (room, stage, ~20 fixtures, trusses, volumetric beams) on GTX 1660 / RX 580 / RTX 3060-class: PBR raster baseline, ray-query shadow/AO test, dynamic resolution, stereo/multiview. | Frame-time table at 72/90 Hz, VRAM estimates, recommended tier thresholds, go/no-go for RT-Reduced/RT-HW. |
| 0.3 | Offscreen Vulkan → QWidget normal-view spike: async readback, no UI stalls. | Measured normal-view FPS/latency and a minimal integration design. |
| 0.4 | Environment import spike: parse a real GLB/OBJ room, normalize W×D×H, build LOD + CPU BVH/TLAS, test a malformed file. | Asset path proof, limits/edge cases, library choice confirmed. |
| 0.5 | Process/isolation spike: main shell launches/kills a mock host, startup timeout, crash recovery, IPC snapshot/live stream framing. | Automated test proving main app continues after host kill; protocol notes. |
| 0.6 | Hardware setup and test-scene fixtures prepared (Quest 3, Windows/Linux PCs); ADRs updated with measurements. | Reproducible test scenes, scripts, documented runtime setup; Gate 0 decision record. |

**Estimate:** 3–4 EW.  
**Exit criteria (Gate 0):**

- A Quest 3 stereo/controller session is proven on at least Windows/Meta and one
  Linux OpenXR runtime; failures are documented with workarounds.
- Measured data supports either the proposed RT tiers or an explicitly reduced
  claim (for example, RT-HW only; Raster guaranteed on the mainstream floor).
- Offscreen normal-view and IPC/kill spikes meet the design assumptions, or
  their alternatives are chosen before M1/M2.
- The team agrees on the tier/hardware claim that will be tested in M3.

**Stop/redirect rule:** if Linux Quest 3 bring-up is blocked by an external
runtime issue, Windows can proceed while Linux remains a tracked gap; if the
mainstream GPU cannot sustain even a reduced raster stereo baseline, the
performance floor/scene budget must be renegotiated before M2/M3.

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
| 2.5 | Performance and visual parity pass on normal view scenes; legacy behavior documented as fallback. | Performance report at 1080p on target hardware; no blocking stalls; existing renderer tests adapted/extended. |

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
| 3.3 | Tier management: RT-HW / RT-Reduced / Raster detection, Auto selection, dynamic render scale, downgrade policy, quality settings and telemetry/diagnostics. M0 decides whether RT-Reduced uses ray-query scaling or a compute-BVH path. | Benchmarks and a support matrix; mainstream floor passes VR-frame budget with Raster (or documented lower clamp); RT tiers pass on their claimed hardware. |
| 3.4 | Collision-accurate volumetric beams and cookies: cone/rect/prism/gobo/barn-door emitters clipped by TLAS/BVH, per-fixture shadows in haze, surfaces lit by beams, smoke/haze integration without temporal trails; CPU footprint preview parity. | Image tests for beam blocking by truss/fixture/environment; moving beam has no stale collision; gobo/color/prism/framing tests. |
| 3.5 | Performance hardening and quality presets; frame-time stability, shader occupancy, BVH build/refit costs, memory/VRAM measurement; normal-view and stereo budgets. | Frame-time percentile tables, memory reports, documented recommended settings per tier. |

**Estimate:** 12–16 EW (hardware-dependent tuning can overlap M4/M5).  
**Exit criteria (Gate 3):**

- On declared RT-HW hardware, ray-traced lighting passes visual/quality review
  and the VR frame budget at the tested tier/render scale.
- On the mainstream floor, VR remains interactive at 72 Hz with Raster (or
  approved RT-Reduced) within budget; no "RT required for VR" dependency.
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
| 4.5 | Renderer integration: environment materials/PBR/alpha, BLAS/TLAS and CPU BVH sharing, LODs; performance/VRAM validation. | 250k-triangle target environment within budget; 2M-triangle hard-limit behavior tested; no duplicate collision geometry drift. |

**Estimate:** 6–8 EW after M1 (renderer hooks depend on M2/M3; UI can progress in
parallel).  
**Exit criteria (Gate 4):**

- A real GLB/OBJ room imports, is scaled to entered dimensions, aligns with the
  cuboid/stage, and blocks light correctly in normal 3D and VR host tests.
- Embedded project save/load works on Windows/Linux; hash/path failure handling
  never crashes or loses the rest of the scene.
- Import happens off the GUI thread; malformed assets fail safely; limits and
  warnings are documented.
- Environment fallback to cuboid is automatic and visible in diagnostics.

---

## 7. Milestone 5 — Isolated OpenXR host, IPC, stereo, lifecycle

**Goal:** make VR launchable from the normal 3D Preview with real head/controller
tracking and live scene sync, isolated in a helper process and off by default.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 5.1 | Protocol v1: message types, CBOR/binary framing, handshake/versioning, snapshot/delta/live-state/command encoding, bounded queues, validation/fuzz tests; mock host and mock runtime mode for CI. | Round-trip/fuzz tests; host and main app can run without physical VR in CI. |
| 5.2 | Main-app VR client/supervisor: compile/runtime availability, settings (`enabled` false default, quality/passthrough), toolbar/status UI, start/stop, timeouts, heartbeat, failure diagnostics, cleanup, project-load/new stop behavior. | Lifecycle tests with fake host: startup timeout, crash, hang, app quit, load/new; main UI remains responsive; disabled by default. |
| 5.3 | Host foundations: separate IPC/main vs render thread, asset cache and environment loading, scene store, immutable snapshot swap, live DMX stream, OpenXR instance/session/Vulkan binding, stereo swapchains, multiview where available, optional depth layer. | Stereo image on Quest 3; environment renders; live lights update; no main-thread blocking; runtime session loss handled. |
| 5.4 | OpenXR input/tracking: local-floor reference space, action sets/bindings, head + aim/grip poses, trigger/squeeze/stick/buttons/menu, haptics, tracking-loss and focus/visibility handling, hand/controller loss. | Controller input log/UI test on hardware; tracking-loss pauses interaction safely; runtime dashboard/focus transitions handled. |
| 5.5 | End-to-end synchronization: scene revision snapshots after edits, coalesced live stream, settings/mode/recenter commands; stale revision probes; diagnostics and soak tests. | Start/stop ×30 soak, host kill during stream, project edits while VR runs; no stale scene after snapshot replacement; memory/Socket cleanup clean. |

**Estimate:** 8–11 EW.  
**Exit criteria (Gate 5):**

- On Quest 3 (Windows Meta runtime and Linux WiVRn, with M0-proven secondary
  runtime as available), VR starts from the normal 3D Preview, shows stereo 3D
  room/trusses/fixtures/live lights, and tracks head + controllers.
- VR is disabled by default; enabling and launching is explicit; closing VR
  returns to a fully usable normal 3D view.
- Killing/crashing/hanging the host never blocks or crashes the main app;
  startup/IPC failures produce a useful diagnostic.
- Scene edits (from desktop in this milestone) appear in VR with correct
  revisions; environment/live DMX updates do not leak memory.

---

## 8. Milestone 6 — VR navigation and scene editing UX

**Goal:** make VR a useful 3D view editor: move around, construct/move/change
trusses and placed fixtures with VR-friendly controls, undo, and operate-mode
safety.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 6.1 | VR UI framework: host-side panel layout/text/sliders/steppers/buttons rendered to textures, controller ray hit testing, wrist and radial menus, haptic feedback, panel scale/distance/localization hooks. | Usable menus in headset; no VR keyboard needed; interaction latency measured; strings translatable. |
| 6.2 | Navigation/comfort: room-scale origin, snap/smooth turn, smooth locomotion with vignette, recenter, seated/standing, guardian/boundary awareness, reset camera to stage; tracking loss handling. | Comfort checklist and usability test; no forced camera movement; left-handed mode works. |
| 6.3 | Selection/manipulation: aim-ray selection with outline, direct grip translation, axis/plane/rotation gizmos, snapping (grid/angle/surface/port), cancel/restore, optimistic ghost + commit transaction + reject rollback. | Precise move/rotate of trusses and fixtures; desktop concurrent edit conflict is rejected cleanly; no partial mutations. |
| 6.4 | Truss construction/editing: create truss from palette, snap/link to free ports, end-handle/property edits, type/profile/size/bay/color/visibility/vertical/place-on-floor, delete/unlink/link tool, property parity with desktop panel. | Full task test: build a small linked truss rig, edit dimensions/color, move, unlink/delete, undo/redo. |
| 6.5 | Fixture placement/editing: patched-but-unplaced fixture palette, surface/truss snapping, placement preview, property parity (X/Y/Z, yaw, pitch, visible), remove-from-3D/Monitor, read-only patch info. Creating a placed instance is supported; creating a new patch or editing fixture definitions is not. | Task test: place fixtures from patched list, orient/edit, remove, undo; verify MonitorProperties sync and project load/save. |
| 6.6 | Undo/redo/mode/conflict UX: VR undo/redo buttons/chords wired to main stack, Operate mode read-only badge and tool disabling, rejection messages, synchronized selection where useful. | Operate-mode test; conflict/stale revision test; desktop/VR edit interleaving test. |
| 6.7 | Usability study: at least 5 representative users (lighting/technical users if available) perform navigation, truss creation/link, fixture placement, property edit, undo; record completion time, errors, simulator sickness, SUS-style feedback; iterate before beta. | Report with issues triaged; blocker UX issues fixed; comfort defaults validated. |

**Estimate:** 10–14 EW.  
**Exit criteria (Gate 6):**

- All desktop truss/fixture 3D view properties and actions have a VR path (as
  defined in the architecture property parity list), with undo/redo and
  authoritative main-app state.
- Users can build a linked truss rig, place/orient fixtures from the patched
  list, adjust ambient/passthrough settings, and undo changes in VR without
  touching desktop panels.
- Operate mode is view-only in VR; no path lets VR edit while in Operate.
- Usability gate passes with no unresolved blocker for selection, creation,
  editing, comfort, or data loss; known limitations are documented.

---

## 9. Milestone 7 — Passthrough and VR environment alignment

**Goal:** add optional passthrough with a 0-default blend slider where the
runtime supports it, disable it cleanly everywhere else, and let the imported
room model align with the physical space in VR.

| WP | Work | Deliverable / evidence |
|---|---|---|
| 7.1 | Passthrough capability abstraction/probe: extensions, blend modes, composition flags, runtime/version detection; settings model and disabled-state explanations in desktop and VR UI; slider 0–100% default 0, persisted. | Supported/unsupported state matrix; controls disabled with clear reason on Linux/SteamVR/non-Meta setups; no crash. |
| 7.2 | Supported path implementation (Windows + Meta Horizon Link + Meta OpenXR runtime): `XR_FB_passthrough` feature/layer, underlay + alpha projection composition with required inverted-alpha/alpha blend handling, alpha-preserving renderer output, slider mapping/calibration, session state/events (lost/reinit), transparency fade of environment backdrop vs rig/beams. | Hardware test on Quest 3: 0% opaque; intermediate blend; 100% virtual rig/beams over passthrough; runtime state loss returns to 0/opaque; GPU cost measured. |
| 7.3 | VR environment alignment: align imported model floor/origin/yaw to local-floor/physical room; desktop and in-VR controls/handles, preview, commit via command, recenter, persist alignment. | Real-room alignment test with passthrough and with virtual-only view; changes undoable and saved. |
| 7.4 | Cross-feature settings: ambient/passthrough/render tier/comfort synchronization between desktop and VR; documentation/setup wizard text for Meta developer passthrough requirements; diagnostics. | Settings round-trip/live update tests; setup docs verified on clean Windows install. |

**Estimate:** 4–6 EW.  
**Exit criteria (Gate 7):**

- Slider defaults to 0 and has no effect until the capability is confirmed; at
  supported setup it visibly blends passthrough as specified and can return to
  opaque.
- On Linux and unsupported runtimes, passthrough is disabled with an accurate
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
| 8.1 | Performance/stability hardening: long-soak VR sessions (≥1 hour), edit/live-stream stress, large environment/fixture counts, leak/VRAM checks, dynamic tier edge cases, frame-time percentile tuning. | Soak/benchmark reports; no unbounded memory/handle growth; documented minimum/recommended hardware and runtime matrix. |
| 8.2 | Packaging: Windows NSIS (helper exe, openxr_loader, Qt runtime via windeployqt including offscreen/minimal plugin if needed, licenses); Linux AppImage/deb/rpm (helper, openxr loader, runtime discovery, docs); ensure Qt 5/macOS/qmlui unaffected. | Installers/packages launch normal app; VR files are optional/present only when built; runtime discovery tested on clean systems. |
| 8.3 | CI: Windows + Linux Qt 6 builds with VR deps; core/solver/protocol/renderer headless tests (mock host, Lavapipe/skip hardware); Qt 5 + macOS builds; code coverage for core; static checks. | CI green across matrix; explicit skip reasons for hardware-only tests; artifact checks for helper/loader/shader resources. |
| 8.4 | QA/security: runtime matrix, kill/hang/tracking/environment/passthrough failure matrix, IPC/asset fuzzing, malformed project tests, permissions/cleanup, localization string audit, accessibility/comfort checklist. | Bug tracker exit criteria (no open P0/P1, documented P2), test reports, localized builds smoke-tested. |
| 8.5 | Docs and diagnostics: user setup guide per OS/runtime, Quest Link/WiVRn steps, passthrough developer settings, supported hardware, troubleshooting, diagnostics export, architecture/ADRs and limitation statements. | Docs published/installed; diagnostics copy/save includes runtime, GPU, tier, IPC/errors, no sensitive data beyond local paths (reviewed). |
| 8.6 | Beta and release gate: opt-in beta feedback, fix blockers, default-off release notes, final sign-off against requirement traceability. | Release checklist signed; VR flag default false; rollback = disable setting/remove helper without affecting normal app. |

**Estimate:** 8–11 EW.  
**Exit criteria (Gate 8 / Definition of Done):**

- Every requirement row in section 12 has evidence and an owner sign-off.
- Linux and Windows installers include everything needed for VR; a clean
  machine without an OpenXR runtime still runs QLC+ normally and shows VR
  unavailable/disabled cleanly.
- Real Quest 3 validation is recorded for Windows/Meta and Linux/WiVRn; optional
  runtimes are labeled experimental/tested.
- Passthrough acceptance is recorded only for the supported Windows/Meta path;
  unsupported platforms show disabled UI and docs.
- Performance budgets are measured and documented; mainstream floor remains
  usable; RT tiers are accurately labeled.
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
  runs unit/mock tests, and verifies packaged artifacts. Keep existing Qt 5 and
  macOS jobs building the normal app; verify they do not include VR sources or
  require new libraries.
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
   switch updates VR immediately.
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
10. **Passthrough:** supported Windows/Meta setup 0/intermediate/100% behavior;
    Linux/unsupported runtime disabled explanation; runtime state loss resets to
    opaque without crash; slider persists but defaults to 0 on first run.
11. **Platform build regression:** Qt 5 and macOS configure/build/test unchanged;
    QLC+ 5 job unaffected; packaging includes helper only where built.
12. **Performance:** declared tiers meet budgets on their hardware; mainstream
    floor runs interactive VR via fallback/tier; normal view meets budget;
    diagnostics report actual tier/resolution/frame times.

---

## 12. Requirement traceability

| Requirement from the request | Architecture / plan | Acceptance evidence |
|---|---|---|
| 3D engine improved substantially in performance and quality | M2; engine v2 (section 7) | Normal 3D migrated to Vulkan/PBR/instancing/LOD/HDR; benchmarks vs legacy; fallback tests; parity/golden images. |
| Proper raytraced lighting | M3; hybrid RT (sections 7.1–7.4) | RT-HW visual/quality review + frame budget; per-fixture shadows, AO, reflections, bounce; no path tracing claimed. |
| Adjustable ambient light | M2/M3; lighting settings (section 7.2) | Slider works live in normal/VR, 0 = off, persisted in XML, visual/numeric tests. |
| Proper real-time-looking collision system | M1/M3; collision (section 6) | Shared CPU/GPU collision world for room/stage/environment/trusses/fixtures; beam blocking tests; next-frame update; self-occlusion tests. |
| All fixture edge cases handled | M1; contract (section 5.4) | Edge-case matrix fully tested with synthetic + real fixture defs; explicit fallback/diagnostics; no crashes/NaNs. |
| VR support initially, launchable from normal 3D view | M5; entry/settings (sections 10.1, 11.1) | Toolbar Start VR only when enabled; default off; VR launches from 3D Preview and returns cleanly. |
| Head and controller tracking, moving in 3D, manipulating 3D view | M5/M6; OpenXR + interaction (sections 9.3, 10.2–10.3) | Quest 3 tracking test; locomotion/turn/recenter; selection/grab/gizmo editing test. |
| Environment: cuboid base + import one model with defined dimensions | M4; environment (section 8) | GLB/OBJ import with W/D/H/alignment, LOD/collision, embed/link persistence, cuboid fallback, tests. |
| VR construct/move/change trusses and fixtures with intuitive controls | M6; property parity/tools (section 10.3) | Task/usability tests; create/link/edit/delete fixtures/trusses; undo/redo; conflict rollback. |
| VR runs alongside normal app, not default, can be enabled | M5; supervisor/settings (sections 9, 11) | Default-off setting; host process isolation; normal app responsive and usable during VR; lifecycle tests. |
| Meta Quest 3 on Windows and Linux | M0/M5/M7/M8; platform matrix (baseline section 4.10) | Recorded Quest 3 Windows Meta Link + Linux WiVRn sessions; docs/installers; runtime diagnostics. |
| Optional passthrough with slider, default 0 | M7; passthrough (section 10.4) | Supported Windows/Meta path test (0/intermediate/100%); default 0; disabled state elsewhere; state-loss tests. |
| VR only replaces 3D view, not control surface | Scope guard (baseline section 3.2, architecture section 10) | No Virtual Console/Function/patch/audio UI in VR; operate-mode lock; no mode switching from VR. |
| Graceful fallback, never crash main app when possible | M1/M5/M8; failure matrix (architecture section 11.3) | Mock + hardware kill/hang/lifecycle tests; runtime/device/readback/passthrough failures; diagnostics; no crash. |
| Implemented for QLC+ 4 (`ui/`, not `qmlui/`) | Source layout (architecture section 2.1) | New modules/executable under `ui/`; Qt 5/macOS gates; QLC+ 5 untouched. |
| Cross-platform Windows, Linux, maybe macOS | Baseline section 4.10; M0/M8 | Windows/Linux supported and tested; macOS compiles normal app without VR, explicit unsupported status. |

---

## 13. Definition of Done (release gate checklist)

- [ ] M0–M8 gates recorded with evidence; any deferred item explicitly accepted
      and documented.
- [ ] VR potentially enabled only by explicit user opt-in; stock install has VR
      disabled and no OpenXR process/runtime access.
- [ ] Sidecar process lifecycle and failure isolation verified; main app never
      blocks on VR startup/rendering/IPC.
- [ ] Quest 3 PC VR verified on Windows/Meta Horizon Link and Linux/WiVRn;
      secondary Linux runtimes documented as tested/experimental.
- [ ] Passthrough verified with slider 0/intermediate/100% only on the supported
      Windows/Meta path; unsupported platforms show accurate disabled UI.
- [ ] Fixture edge-case matrix, collision, environment import, commands/undo,
      envelope and performance test suites pass.
- [ ] Normal 3D Preview meets quality/performance budgets and falls back to
      OpenGL/software safely; legacy settings/tests preserved.
- [ ] Qt 5, macOS, and QLC+ 5 builds/tests remain green; packages contain the
      right files for each platform and license notices.
- [ ] Release notes and setup/troubleshooting docs explain hardware/runtime
      requirements, limitations, and how to disable/uninstall VR components.
- [ ] No open P0/P1 bugs; known P2 limitations documented with owners.

---

## 14. Open questions carried into execution (non-blocking)

These are intentionally left for measurement or small design decisions inside
the listed milestone; none invalidates the plan:

1. **RT-Reduced path:** ray-query scaling vs compute-BVH on non-RT cards — M0
   benchmark decides; Raster remains the guaranteed fallback.
2. **Normal-view presentation:** async readback vs platform texture interop — M0
   spike/M2 implementation decides; QWidget stack stays.
3. **Exact RT/denoise/render-scale budgets** per tier — M0/M3 benchmarks.
4. **Environment compression/texture formats** beyond core glTF/OBJ — M4;
   unsupported formats produce explicit conversion guidance.
5. **Desktop↔VR selection/camera mirroring** — optional convenience, decided
   after M6 usability feedback.
6. **Linux secondary runtimes** (ALVR/SteamVR) promotion from experimental to
   tested — M8 based on hardware lab effort.
7. **Localization languages and VR panel localization coverage** — M6/M8 using
   the existing translation pipeline.

The next step after this plan is approval to start **Milestone 0** on a branch,
with the first commits adding benchmark scenes, runtime probe scripts, and the
minimal OpenXR/Vulkan host spike. No implementation has been started in this
planning branch other than documentation.
