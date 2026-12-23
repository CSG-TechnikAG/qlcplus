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
| M4 — environment import | pending | |
| M5 — OpenXR host/IPC/stereo | pending | |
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

M1.3 beam collision differences vs legacy capsules: truss chords/braces use
triangle prisms (slightly smaller radius than the old 30/18 mm capsules), so
grazing rays can pass; the stage is a solid box from floor to deck top instead
of a thin deck slab; room walls/floor unchanged. Fixture bodies are in the
shared collision world and excluded per emitter with `ignoreFixtureId`.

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
