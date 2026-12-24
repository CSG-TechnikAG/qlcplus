# VR Mode Implementation Progress

Single progress log for the VR implementation (branch `feat/vr-mode`, version
4.21). Planning documents stay unchanged; this file records what is done,
tested, deferred, and decided during implementation.

## Status

| Milestone | Status | Notes |
|---|---|---|
| Setup | done | Version bumped to 4.21 (4.21.0 project version). |
| M0 — spikes/guardrails | in progress | Build gates + OpenXR probe done; benchmarks in M2/M3; deferred hardware recorded. |
| Pre-M1 P1/P2 | done | P1 (B1) and P2 (B5) fixed with regression tests. |
| M1 — core/solver/collision/commands/schema | done | WP 1.1–1.6 done; Gate 1 core tests pass. |
| M2 — Vulkan engine v2 | done | Offscreen Vulkan PBR/instancing/cached geometry/volumetric beams/smoke/HDR+ACES, Auto Vulkan->OpenGL->Software, ambient setting, crash guard, settings compatibility. |
| M3 — hybrid RT/tiers | done | BLAS/TLAS ray-query shadows/AO/reflections, RT-HW/Raster selection and manual override, offscreen benchmark tool. |
| M4 — environment import | done | GLB/glTF/OBJ import + normalization/LOD/collision, embedded/linked persistence + cache, desktop Environment dialog/undo, Vulkan textured untextured-PBR/alpha + BLAS/TLAS, OpenGL simplified mesh, software cuboid notice. |
| M5 — OpenXR host/IPC/stereo | done (headset validation pending) | Protocol v1 + framing/fuzz, main-app supervisor/settings/UI, mock host + lifecycle/soak tests, isolated Qt host with IPC/render threads, scene solver/collision sync, OpenXR session/spaces/actions/stereo swapchains + passthrough probe. |
| M6 — VR editing UX | pending | |
| M7 — passthrough/alignment | pending | |
| M8 — hardening/packaging/CI/docs | pending | |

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
