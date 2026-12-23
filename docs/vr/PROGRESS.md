# VR Mode Implementation Progress

Single progress log for the VR implementation (branch `feat/vr-mode`, version
4.21). Planning documents stay unchanged; this file records what is done,
tested, deferred, and decided during implementation.

## Status

| Milestone | Status | Notes |
|---|---|---|
| Setup | done | Version bumped to 4.21 (4.21.0 project version). |
| M0 — spikes/guardrails | in progress | Build gates/core skeleton done; OpenXR probe next. |
| Pre-M1 P1/P2 | done | P1 (B1) and P2 (B5) fixed with regression tests. |
| M1 — core/solver/collision/commands/schema | in progress | WP 1.1, WP 1.2 done (descriptor adapter, contract solver, smoke simulation, 37 contract tests + library adapter sweep). |
| M2 — Vulkan engine v2 | pending | |
| M3 — hybrid RT/tiers | pending | |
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
