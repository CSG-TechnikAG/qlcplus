# VR Mode Implementation Progress

Single progress log for the VR implementation (branch `feat/vr-mode`, version
4.21). Planning documents stay unchanged; this file records what is done,
tested, deferred, and decided during implementation.

## Status

| Milestone | Status | Notes |
|---|---|---|
| Setup | done | Version bumped to 4.21 (4.21.0 project version). |
| M0 — spikes/guardrails | done (hardware validation pending) | Build gates + OpenXR probe done; benchmarks in M2/M3; deferred hardware recorded. |
| Pre-M1 P1/P2 | done | P1 (B1) and P2 (B5) fixed with regression tests. |
| M1 — core/solver/collision/commands/schema | done | WP 1.1–1.6 done; Gate 1 core tests pass. |
| M2 — Vulkan engine v2 | done | Offscreen Vulkan PBR/instancing/cached geometry/volumetric beams/smoke/HDR+ACES, Auto Vulkan->OpenGL->Software, ambient setting, crash guard, settings compatibility. |
| M3 — hybrid RT/tiers | done | BLAS/TLAS ray-query shadows/AO/reflections, RT-HW/Raster selection and manual override, offscreen benchmark tool. |
| M4 — environment import | done | GLB/glTF/OBJ import + normalization/LOD/collision, embedded/linked persistence + cache, desktop Environment dialog/undo, Vulkan textured untextured-PBR/alpha + BLAS/TLAS, OpenGL simplified mesh, software cuboid notice. |
| M5 — OpenXR host/IPC/stereo | done (headset validation pending) | Protocol v1 + framing/fuzz, main-app supervisor/settings/UI, mock host + lifecycle/soak tests, isolated Qt host with IPC/render threads, scene solver/collision sync, OpenXR session/spaces/actions/stereo swapchains + passthrough probe. |
| M6 — VR editing UX | done (hardware/usability pending) | Host VR panels (buttons/toggles/sliders/steppers/lists/swatches, textured rendering, hit testing, wrist/radial/property panels), origin rig locomotion/comfort/stage step-up, selection/manipulation/gizmos/snapping, truss create/link/unlink/delete/properties, fixture place/properties/remove, optimistic requests/rollback/conflicts, operate lock, D2 live preview in VR, undo/redo; hardware usability study pending. |
| M7 — passthrough/alignment | done (headset validation pending) | Capability probe/reason explanation matrix, alpha-blend path preferred (A) and FB probe path behind capability (B, acceptance deferred), 0-default passthrough slider enabled only when supported, transparent environment fade preserving rig/beams, state-loss fallback to opaque, VR two-point + coarse floor alignment and desktop controls via SetEnvironment/persistence, cross-feature tier/comfort/passthrough/ambient sync; local WiVRn/headset visual acceptance pending. |
| M8 — hardening/packaging/CI/docs | done (requester/CI validation pending) | Packaging/install rules for host+probe+OpenXR loader+offscreen plugin+setup doc, NSIS/deb/rpm/AppImage updates, CI VR-on/no-VR Linux+Windows + Qt5/macOS checks, glslangValidator shader fallback, IPC permission test, setup/troubleshooting/known-limits guide; long soak, real installers, Windows/Meta/floor hardware and sign-off pending. |

## Decisions and gate records

- Gate 0, decision D1 path B (Windows/Meta `XR_FB_passthrough`): **kept behind
  the capability probe with requester acceptance deferred** (no local Windows or
  Meta developer account hardware). Path A (`ALPHA_BLEND`) is implemented and
  verified first.
- Validation policy (D4): local evidence is Linux + Quest 3/WiVRn + RTX 4090
  where available; Windows/Meta Link, floor GPUs, and other runtimes are
  implemented and marked pending requester validation.

## Verification matrix

Labels: **verified local** (test/check run on this machine), **CI** (automated
test in the build), **pending** (deferred hardware validation).

| Area | Status | Evidence |
|---|---|---|
| Version 4.21 | verified local | `variables.cmake`, `CMakeLists.txt` |
| P1 B1 multi-head gates | verified local + CI | `preview3d_test multiHeadRespectsMasterAndShutter` |
| P2 B5 hide preserves monitor data | verified local + CI | `preview3d_test hidingFixturePreservesMonitorData` |
| M1.1 core target/deps | verified local | `preview3dcore_link_check` (no Widgets/engine) |
| M1.1 coordinates/truss/scene snapshot | verified local + CI | `preview3dcore_test` (8 tests) |
| M1.1 Qt 5 build job | CI | `.github/workflows/build.yml` `build-linux-qt5` |
| M1.2 fixture descriptor adapter | verified local + CI | `preview3d_test fixtureDescriptorAdapterCoversLibrary` (1781 definitions) |
| M1.2 fixture contract solver | verified local + CI | `preview3dcontract_test` (32 contract rows + 5 extra tests) |
| M1.3 CPU collision BVH/world | verified local + CI | `preview3dcollision_test` (100k rays vs brute force, masks, materials, room/stage/truss/fixture block) |
| M1.3 preview beam BVH switch | verified local | `preview3d_test bvhBeamCollisionSwitch`; legacy via `QLC_PREVIEW3D_LEGACY_BEAM_COLLISION=1` |
| M1.6 solver/adapters in legacy renderers | verified local + CI | `preview3d_test` (live fields mapped from core solver; core smoke simulator; linked/per-head placements; B2/B3/B4/B6 covered) |
| M1.6 D2 Design Live preview | verified local + CI | `preview3d_test designLivePreviewToggle`, `livePreviewViewFlagRoundTrip` (default off, view flag round-trip, mode unchanged) |
| M1.4 edit commands/undo core | verified local + CI | `preview3dedit_test` (all command types, gestures, operate lock, stale revisions, 1000 random commands undo/redo) |
| M1.4 desktop UI routing | verified local | `preview3d_test desktopEditsUseCommandController`, `fixtureRemoveUndoRestoresMonitor`; toolbar undo/redo + shortcuts; Monitor capture/restore |
| M1.5 schema v2 | verified local + CI | `preview3dcore_test preview3dSchemaV2Extensions`, `preview3d_test preview3dSchemaV2RoundTrip`; unknown elements skipped, newer schema warns and save asks confirmation |
| M2 Vulkan engine/backend | verified local | `preview3d_test vulkanClearFrame`, `vulkanSceneFrameAndTiers`, `autoFallsBackToSoftware`, `vulkanCrashGuardAndFallback`; RTX 4090 renders PBR scene, static upload cache checked |
| M3 RT tiers/benchmark | verified local | `vulkanSceneFrameAndTiers` (RT-HW active via ray query, raster fallback), `preview3d_bench` S/M/L CSV + compare; floor GPU/lavapipe CI pending |
| M2/M3 deferred | pending | mainstream floor GPU budgets (GTX 1660/RX 580), Lavapipe CI job, hardware encoder/headset budget repeated in M5 |
| M0.1 OpenXR probe/build gates | verified local | `qlcplus-vr-probe` builds with bundled pinned OpenXR loader; emits JSON runtime report/structured error when no runtime is active |
| M4.1/M4.2 import + normalization | verified local + CI | `preview3denvironment_test` (16 tests: GLB/glTF/OBJ, axes/anchor/scaling, normals, LOD + collision, materials/textures/limits, Draco/KTX2 + external-ref rejection, corpus + mutation fuzz, 2M-triangle hard limit, worker job/cancel, asset store) |
| M4.3 persistence/asset delivery | verified local + CI | `preview3denvironment_test schemaEmbeddedEnvironmentRoundTrip`, `linkedPersistenceAndHash`, `preview3dcore_test`; embedded base64-zlib writer chunks, SHA-256 hash + linked raw hash verification, session cache 0700/0600 with stale cleanup, missing/changed/corrupt fallback keeps settings |
| M4.4 desktop Environment UI | verified local | `preview3d_test environmentImportDialogPersistenceFallback`; dialog preview-before-replace, dimensions/aspect lock/offset/yaw/collision, fit-to-room/reset/remove, stats/warnings, every edit via `SetEnvironment`, undo/redo restores cached asset; settings dialog Environment button |
| M4.5 Vulkan/OpenGL/software rendering | verified local | `vulkanEnvironmentTexturesAndBlending` (textured floor, mipmapped sampling, blend pipeline, LOD re-upload, RT/Raster with environment BLAS), `openglSimplifiedEnvironmentFrame` (untextured mesh + cached upload), `softwareEnvironmentCuboidNoticeAndCollision` (cuboid + notice + environment BVH/collision toggle) |
| M4.5 performance/VRAM | verified local (RTX 4090) | `preview3d_bench` @1832x1920: S+250k env GPU p50 3.37 ms RT-HW / 3.44 ms Raster; L+250k env GPU p50 27.19 ms RT-HW (L already has 10k truss segments); S+2M env first-frame CPU upload 593 ms, GPU p50 21.1 ms; 6,000,756 static verts ≈ 384 MB vertex buffer |
| M4.5 deferred | pending | exact VRAM/budget instrumentation on floor GPUs (GTX 1660 / RX 580), Windows Vulkan validation; textured PBR env on hardware lab matrix |
| M5.1 IPC protocol v1 | verified local + CI | `docs/vr/protocol.md`, `preview3dprotocol_test` (13 tests: frame streaming/malformed/oversized/unknown, CBOR depth/items/tags, every message round-trip, handshake token/version, bounded queues latest-wins/reliable, shared time base, mutation fuzz), `preview3dprotocol_fuzz` (20k mutated frames); descriptors serialized in scene snapshots (`preview3dcore_test`) |
| M5.2 supervisor/settings/UI | verified local + CI | `vrlifecycle_test` (settings defaults/round-trip, disabled default no process, start/sync/stop, failure paths + manual retry, hang startup/heartbeat/render + forced stop, edit request round-trip, setup probe, mock host, real host structured failure, 30 start/stop soak); `preview3d_test vrSettingsDialogAndDisabledDefault`, `vrEditRequestAppliesOnceAndSchedulesSnapshot` |
| M5.3/M5.4 host + OpenXR code | verified local (mock/structured failure) | `qlcplus-vr-host`: IPC/main + render QThread, asset manifest hash verification via cache, scene solver/collision/environment translation, per-eye stereo rendering, OpenXR session state handling/local-floor fallback, action sets/bindings/poses/haptics, Vulkan enable2 presenter and stereo swapchain submission, passthrough path A/B probing; local non-mock host reports structured runtimeUnavailable (no active OpenXR runtime) |
| M5.5 sync/soak | verified local (mock) | coalesced scene snapshots after edits, ≤60 Hz latest-wins live stream with source flag, mode/recenter settings, duplicate transaction id result cache in main app, 30 start/stop cycles, host crash/hang cleanup; hardware 1-hour/DMX timing pending |
| M5 deferred | pending | Quest 3/WiVRn physical session, stereo swapchain display, controller tracking/action hardware verification, multiview/depth optimization, 1-hour soak, DMX timing with VR running, Windows/Meta Link |
| M6.1 VR UI framework | verified local + CI | `vrinteraction_test panelInputAndRendering`, `panelRayIntersection`, `hostUiCommandsAndDisabledStates`, `overlayPaintsPanelsControllersAndGhost`; QPainter panel textures, recorded pointer input, wrist/radial/property panels, disabled states/reasons, long-text elision, panel ray hit testing, controller rays/selection outline/ghost overlay; host translation loader hook and panel scale/distance settings |
| M6.2 navigation/comfort | verified local + CI | `vrinteraction_test originRigMovementTurnAndStageStep`; physical+stick origin, snap/smooth turn hysteresis, left-handed swap, seated offset, comfort vignette, recenter, tracking-loss pause, no virtual wall collision, room-floor/stage step-up/down (D7) |
| M6.3 selection/manipulation | verified local + CI | `vrinteraction_test interactionSelectionGrabRollbackAndTimeout`, `interactionGizmoSnappingAndTrackingLoss`; ray pick, outline bounds, direct grip, axis/plane/rotate gizmos, grid/angle snapping, cancel/tracking-loss restore, optimistic ghost, accepted/rejected/timeout rollback, test against slow/rejecting main |
| M6.4/M6.5 truss + fixture tools | verified local + CI | `vrinteraction_test interactionTrussTools`, `interactionFixtureToolsAndModeLock`; truss palette/ghost/floor/port-linked one-command AddTruss, link/unlink/delete/place-on-floor/property parity; patched-unplaced fixture list, surface/truss placement with upright/hanging orientation, property edits, remove (patch kept), monitor snapshot descriptors |
| M6.6 mode/undo/conflicts | verified local + CI | `vrinteraction_test interactionFixtureToolsAndModeLock`, `vrlifecycle_test editRequestRoundTrip`, `preview3d_test vrEditRequestAppliesOnceAndSchedulesSnapshot`; Operate read-only notice and disabled tools, Undo/Redo pseudo commands on main stack, duplicate transaction result cache, stale-result rejection notices/haptics |
| M6.7 usability study | pending | ≥5 representative users on headset (hardware lab); session tasks and checklists prepared in delivery plan, results not available locally |
| M7.1 capability model/UI | verified local + CI | `vrlifecycle_test passthroughCapabilityMatrix`, `passthroughLossAndMockReasons`, `preview3d_test vrSettingsDialogAndDisabledDefault`; provider enum none/alpha-blend/FB-layer, reason explanations for runtime/GPU/session/Meta-developer/unsupported, mock host reports every reason, 0-default persisted slider, disabled control + explanation in desktop/VR UI |
| M7.2 passthrough paths/alpha | verified local (renderer/mock) | `preview3d_test vulkanPassthroughAlphaAndEnvironmentFade`, `vrlifecycle_test passthroughLossAndMockReasons`; Vulkan alpha preservation (environment alpha 0 at 100%, opaque 0%, solid fixture opaque, additive beams add colour without full opacity), environment-only fade with depth-safe blend pass, path A preferred and path B behind probe, passthrough loss drops to opaque and keeps stored slider value |
| M7.3 VR/desktop environment alignment | verified local + CI | `vrinteraction_test environmentAlignmentCoarseDragAndTwoPoint`, `hostUiCommandsAndDisabledStates`, `preview3d_test environmentImportDialogPersistenceFallback`; coarse floor drag preview (X/Y snapped, height/yaw locked), two-point model/real corner solve, SetEnvironment commit/undo/persist, environment recenter, desktop offset/yaw controls, operate-mode lock, recalibration guidance |
| M7.4 settings sync/setup | verified local + CI | `preview3d_test vrUiEventsSyncSettingsAndDesignLivePreview`, `vrlifecycle_test normalStartSyncAndStop`, `passthroughCapabilityMatrix`; VR→desktop ambient/live-preview/passthrough/comfort/tier/snap events applied once and echoed to host, desktop→host settings updates, diagnostics include probe result |
| M7 deferred | pending | local Quest 3/WiVRn visual passthrough check (0/intermediate/100%, codec artifacts, 50% perceptual calibration, ambient 0/max, GPU cost), Windows/Meta Link path B acceptance, real-room alignment <5 cm with recenter/restart, setup guide clean-machine walkthrough |
| M8.1 stability/performance | partial local, soak pending | Existing local evidence: 30 start/stop cycles, heartbeat/render-stall/forced-stop failure tests, protocol 20k mutation fuzz, 1000 random command undo/redo, 300-fixture solver loop, 2M-triangle environment limit/hard-fail, RTX 4090 bench p50 values recorded in M4; ≥1-hour show-file soak, memory/handle/VRAM growth, floor-GPU/Windows/Meta frame-time percentiles pending hardware |
| M8.2 packaging | implemented, local install verified | CMake installs `qlcplus-vr-host`/`qlcplus-vr-probe` + `docs/vr/setup.md` (verified to staging); AppImage bundles helpers, owner-only runtime, offscreen Qt plugin, `libopenxr_loader.so.1` and keeps system Vulkan loader external; `debian/control` + `qlcplus.install` include helpers/Vulkan/OpenXR/build deps; RPM spec deps present and `%{_bindir}/*` includes helpers; Windows NSIS 4.21 includes host/probe when built, windeployqt deploys them; Windows/macOS/AppImage actual installer and clean-machine tests pending CI/requester |
| M8.3 CI matrix | implemented, remote CI run pending | Linux Qt6 job installs Vulkan/OpenXR/glslang tools and checks `QLC_PREVIEW3D_VULKAN`, `QLC_VR_BUILD_ENABLED`, generated shader headers and AppImage helper/loader/plugin contents; Linux+Windows add `build-v4-novr` (`-DQLC_BUILD_VR=OFF`) checking no VR helper/define; Qt5 build checks no VR helper and runs core test; macOS bundle check rejects VR helpers; `unittest.sh` now runs `test.sh` fallback so `vrlifecycle_test` participates in `make check`; `glslc` or `glslangValidator` shader compiler supported; actual GitHub Actions run/yaml validation pending |
| M8.4 QA/security | verified local, manual matrix pending | `vrlifecycle_test ipcEndpointPermissions` (owner read/write only), wrong token/version and handler failure matrix, hang/forced-stop/crash tests, malformed-frame fuzz, environment corrupt/missing fallback; host translations loader hook added; left-handed/seated/operate-lock paths tested; color-blind readability and full manual hardware failure table pending |
| M8.5 docs/diagnostics | implemented | `docs/vr/setup.md` covers requirements, Linux/WiVRn and Windows/Meta/Link setup, passthrough paths/status, environment alignment, hardware matrix with local vs pending evidence, diagnostics/privacy, troubleshooting, known limits, third-party licenses; settings Copy/Save diagnostics exports runtime/GPU/tier/IPC/errors/local paths (reviewed); submission to external qlcplus-docs repository pending |
| M8.6 release gate | partial, sign-off pending | VR remains opt-in default false (tests); stop/disable/remove-helper rollback path documented; beta feedback, final requirement sign-off and requester deferred validation records pending |

M1.3 beam collision differences vs legacy capsules: truss chords/braces use
triangle prisms (slightly smaller radius than the old 30/18 mm capsules), so
grazing rays can pass; the stage is a solid box from floor to deck top instead
of a thin deck slab; room walls/floor unchanged. Fixture bodies are in the
shared collision world and excluded per emitter with `ignoreFixtureId`.

M4 environment notes:
- Limits: 2,000,000 triangles, 512 MB source file, 4096 px texture edge, 10k
  nodes, 1024 materials, 512 textures; external buffers/textures/materials must
  stay inside the model folder (symlinks are canonicalized/rejected). Draco,
  meshopt and KTX2/Basis compression are rejected with export guidance.
- Material mapping: opaque/masked triangles occlude in CPU BVH and Vulkan
  static BLAS/TLAS; alpha-blended triangles are rendered in a separate blend
  pass and excluded from collision. Vulkan supports baseColor textures with
  CPU-generated mip chains (8 texture slots; extras fall back to base color),
  and uses metallic/roughness for PBR specular. OpenGL per D6 shows an
  untextured base-color simplified mesh; software shows the cuboid with a
  persistent notice and uses cuboid-only beam bounds.
- Environment dimensions are stored as the source of truth: imported geometry
  is normalized to bottom-center anchor and runtime-scaled to the descriptor
  W x D x H (uniform or free), offset, and yaw around the room center/floor.
  Linked files reimport asynchronously after cache miss and must reproduce the
  saved normalized SHA-256 hash; mismatch/missing uses the cuboid and keeps
  descriptor settings.

M7 passthrough/alignment notes:
- Path A uses `XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND` with `XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT`; the renderer clears alpha to 0 when passthrough is active, fades only environment geometry/materials (depth-safe blend pass and shader discard at 0), and leaves rigs/ties/beams/overlay intact. Path B uses the `XR_FB_passthrough` layer only when the capability probe reports it; Windows/Meta hardware acceptance remains deferred per D1/D4.
- Passthrough loss (`passthroughState` reason) forces effective blend to 0 and shows the explanation while keeping the user's stored slider value.
- Environment alignment commits through `SetEnvironment`; coarse floor drag previews offset X/Y with grid snap and height/yaw locked, and two-point alignment solves yaw+offset from two model floor corners matched to real controller marks. Desktop Environment dialog offsets/yaw remain the other entry point.

M6 host interaction notes:
- `VrInteraction` never mutates scene data: releases emit versioned `EditRequest` messages, stay in a local preview/ghost state until `EditResult`, and roll back cleanly on rejection/timeout/tracking loss. Main-app `Preview3D` handles direct commands plus `Undo`/`Redo` pseudo commands with transaction-id result caching.
- VR panels are host-painted `QImage` textures (`VrPanel`) placed in world space around the player; dominant and secondary aim rays hit-test them before scene selection. When a panel consumes a press, no object behind it is selected.
- Property parity is covered by the panel/property tests and request mapping; truss end-handle dragging is represented through the length stepper rather than a separate VR end-handle gizmo (tracked as a polish item).

Post-M8 real-hardware fixes:
- Host applies saved VR settings from Welcome before starting the real OpenXR
  session (previously the first mode/settings send could suddenly apply stale
  passthrough/handedness values).
- VR Design/Operate switch is live and two-way synced with the desktop app;
  Operate deselects tools and hides the bottom tool bar while keeping Settings
  available from the Menu panel.
- Settings panel is centered and closer to the other UI, laid out in two
  columns with larger readable text, VR sliders/toggles and left/right
  selectors for snap and quality; non-emitting fixture lenses stay dark and
  cleared live state is sent on host ready/mode changes.
- RT shadow rays exclude fixture geometry so emitters no longer self-shadow;
  surface lighting and specular reflections now dim and follow fixture colour
  in RT tiers instead of staying at constant ambient brightness.
- Multi-head fixtures (LED bars/matrices, multi-segment strobes) emit one
  surface light per head instead of using only head 0; VR cuboid background
  clear colour is black; VR settings add a Show beams toggle (off = surface
  lights only, on = beams too; persisted in VrSettings and desktop VR dialog).
- Host live-state conversion now resets fixture live colour/intensity to dark
  before applying solver emitters, so zero-DMX fixtures stay dark in Operate
  mode (no phantom lenses/surface lights).
- Cuboid room walls/ceiling are light-only surfaces (invisible unless hit by
  fixture light); fixture `powerConsumption` (watts, split per head, 100 W
  nominal) scales surface emitter brightness; non-spot emitters use a soft
  cone border while moving heads/scanners/lasers keep a tight spot edge.
- Vulkan smoke/haze is a volumetric participating medium: smoke-machine
  puffs splat into a 3D density grid (haze baseline + wispy noise), ray-marched
  at 1/3 resolution with depth-aware transmittance, ambient scattering and
  per-light dual-lobe scattering (spot cones, distance attenuation, forward
  Henyey-Greenstein + density-dependent bright beam core and
  multiple-scattering halo) with representative lights spread across fixtures,
  so beams form physically in smoke and tint/dim with fixtures even when Show
  beams hides the geometric cones. Fog/haze particles
  now diffuse further, live much longer and dissipate slowly, with a lingering
  room haze reservoir; density splats are separable and cached across eyes.
  Flat smoke billboards are replaced by the volume pass on Vulkan.
- VR editing controls: the Fixture tool is enabled whenever patched fixtures
  exist (listing all of them; unplaced ones are placed, already placed ones are
  selected); the orange selection outline encloses the whole linked-truss
  component in the selected truss orientation; holding trigger on a truss moves
  it freely with the controller while a quick click only selects; truss rotation
  uses 90° increments in drags and the property panel; Create truss supports
  holding trigger and drawing the length along the floor/stage or outward from a
  free port (quick click keeps the default length).
- VR fixture lighting/layout calibration: matrix layouts infer missing rows
  from the head count (NerveStrobe HP now shows and places all 12 heads in a
  6x2 grid); dedicated white-bar channels emit a separate moderate white
  auxiliary light instead of gating the RGBW heads; RGB-only LED bars no longer
  double-attenuate colour/intensity; LED PAR/wash fixtures are brighter on RT
  surfaces and LED bar beams slightly brighter.
- VR fixture refinement: NerveStrobe HP renders the white bar as a dedicated
  visual bar between the two RGBW rows, its RGBW wash heads are dimmer with a
  directional cone, and the white bar is slightly dimmer; multi-head
  ColorChanger floods (e.g. Eurolite CLS-18) use the multi-head LED bar model
  with a brighter flood calibration.
- Merge with Music Mode (DJ booth, visuals): the strobe panel exists only once
  now. The descriptor adapter files a two-row bar with a white bar as `Strobe`,
  `strobeSegments()` draws it in all renderers, its first row is on top, and the
  solver delivers the white bar. The Vulkan renderer also draws the DJ booth
  (`props`) and the displays with the picture of the visuals (`screens`); the VR
  host does not get them yet (T13).
- Linux check of that merge on Ubuntu 22.04 as in the CI: v4 with Qt 6 (VR on
  and off), v4 with Qt 5.15, and v5 build; unit tests run with Qt 6 and Qt 5.
  The OpenXR SDK of Ubuntu 22.04 (1.0.20) is too old for the VR host, so the
  pinned OpenXR-SDK release is used there; newer installed ones are taken.
  The OpenGL renderer and the visuals now also work with Qt 5.
- Preview 3D fixture panel: toggling Visible on a patched-but-unplaced fixture
  (e.g. Generic Smoke) now places it into the Fixture Monitor and 3D scene via
  PlaceFixture (undoable); toggling off hides it while keeping Monitor data.
- Stage molleton support: vertical wall surfaces are detected from the visible
  truss structure footprint/height and placed on the truss centrelines; a VR
  Molleton tool outlines all toggleable walls while active and toggles each
  wall individually (hover highlight, per-side enable state persisted/undoable
  through SetMolleton). Enabled walls render as folded black molleton drapes
  with pleats and an uneven hem that stops slightly below the stage floor
  (never reaching the ground), catch fixture light, and occlude beams; rendered
  in Vulkan, OpenGL and the software fallback.
- RT lighting refinement: beams hitting walls (including molleton) add a
  localized emission/spill spot scaled by beam intensity and surface
  incidence, so nearby downward LED bars visibly wash the molleton; normal LED
  PARs and LED bar beams are brighter; molleton albedo/sheen is much darker so
  it reads as black cloth under low show ambient while catching coloured light.
- VR controller tracking resilience: per-hand pose/aim components fall back to
  the last valid sample when OpenXR briefly omits position/orientation flags or
  action sync fails, preventing a controller from disappearing mid-session.
- Stage molleton persistence and VR locomotion: molleton wall toggles are
  saved with the project (`<Molleton Sides="..."/>`) and VR comfort/render/
  control settings are saved per project in `<Preview3D><VR .../></Preview3D>`
  (per-user QSettings remains the fallback for old projects); changes mark the
  document modified. Molleton folds are subtler, and holding the left
  controller side/grip trigger while pushing its stick forward/back moves the
  VR rig vertically.
- VR truss drawing and linking: drawn trusses snap to the world horizontal
  axes (90° increments) or vertical (including port-linked draws); Link tool
  shows port markers in VR (bright free ports, dim linked ports, source ring,
  hover highlight, source-to-target guide) and reports already-linked ports.
- New lighting for the desktop 3D view and VR: a light map per lamp (traced with
  ray queries), one volume for haze and smoke with analytic beam cones, bounced
  light from virtual lights in a probe grid, traced reflections and occlusion with
  a filter over time, bloom and a film-like tone curve. Up to 128 lamps. The deck
  of the stage is grey. Raster uses the same light model without tracing.
- VR overlay rebuilt: panels, hands, controllers, pointers and markers are
  geometry that the renderer draws once for both eyes with real depth. The
  painter that drew a flat picture per eye is gone. The render scale no longer
  needs a copy through the main memory.
- Hands: one smooth surface made of the 26 joints, gestures (pinch, fist, palm
  menu, touching panels, pulling oneself through the scene), One-Euro filter for
  all pointers, hysteresis for all buttons, panels that hang still and follow.
- Passthrough: exactly one path at a time, always with the alpha of the scene,
  restarts after a pause and after `REINIT_REQUIRED`.
- `vrruntime_test`: an OpenXR runtime in memory (`ui/test/vrruntime/fakexr.cpp`)
  runs the real host without a headset. It feeds head, controllers and hands,
  checks the frame calls strictly and returns the picture behind the lenses
  (`VR_PICTURES=<folder>` keeps them).

M8 release checklist status:
- Default-off and rollback: VR settings default `enabled=false`; disabling VR stops the host; deleting the helper leaves normal QLC+ 4 and projects working.
- Build gates: Qt 5/macOS compile non-VR; Linux/Windows Qt 6 build VR separately; `QLC_BUILD_VR=OFF` verified locally to configure without VR targets/defines.
- Packaging implemented in CMake/NSIS/deb/spec/AppImage scripts; local staging install checked for host/probe/setup doc; Windows NSIS, macOS DMG, AppImage and clean-machine checks still require CI/requester execution.
- Hardware/deferred sign-off items remain listed in the deferred checklist; no pending target is advertised as verified.

## Build and test notes

- Core tests: `preview3dcore_test`; legacy tests: `preview3d_test`.
- Features: `QLC_BUILD_PREVIEW3D_CORE` (always on), `QLC_BUILD_VULKAN`,
  `QLC_BUILD_VR`; Vulkan headers and OpenXR SDK are found or fetched pinned.
- Local machine: Qt 6.12.1 and Qt 5.15.19, glslc/glslangValidator, OpenXR
  headers/loader, Vulkan runtime; `Qt6SerialPort` extracted to
  `/tmp/opencode/qt6extra` for local configure.

## Deferred validation checklist

- Windows 11 + Meta Horizon Link (wired/Air Link), Meta developer setup, path B
  passthrough, MinGW VR build.
- Floor GPUs GTX 1660 / RX 580: Raster VR frame budget and GPU support list.
- SteamVR and ALVR runtime/passthrough probes.
- Integrated GPU Vulkan support/behavior.
- Quest 3 + WiVRn M5 hardware matrix: real stereo session, controller poses/buttons/haptics, focus/visibility/tracking-loss transitions, 1-hour soak with DMX timing.
- Windows + Meta Horizon Link host launch, MiniGW build, Meta developer passthrough (path B).
- Multiview swapchain optimization and depth composition layer (stereo currently uses two per-eye swapchains; depth layer not submitted).
