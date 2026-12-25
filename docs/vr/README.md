# QLC+ 4 VR Mode — Planning Package

This directory contains the feasibility analysis, target architecture, and
milestoned implementation plan for adding an optional PC VR mode to **QLC+ 4**
(the Qt Widgets application under `ui/`, not QLC+ 5 under `qmlui/`).

Status: decisions D1–D7 settled; planning complete and delivery plan approved; no feature code added yet. Date: 2026-12-23

## Documents

1. [Baseline audit and feasibility](01-baseline-and-feasibility.md)
   — what exists in the 3D Preview today, gaps, platform compatibility, options,
   risks, and the feasibility verdict per requirement.
2. [Target architecture](02-architecture.md)
   — core scene/light/collision model, renderer v2 and hybrid ray tracing,
   environment import, VR host/IPC, OpenXR, VR interaction, passthrough,
   persistence, fallback behavior, and the fixture edge-case contract.
3. [Milestoned delivery plan](03-delivery-plan.md)
   — M0–M8 work packages, estimates, gates, test strategy, packaging, release
   checklist, and requirement traceability.
4. [Open points](04-open-points.md)
   — settled decisions D1–D7, facts not verified yet, details to settle, and bugs
   found in the current 3D Preview.

## Decisions already agreed with the requester

| Topic | Decision |
|---|---|
| Quest 3 mode | PC VR only (Quest Link/Air Link on Windows, WiVRn/ALVR/SteamVR on Linux). No native standalone Android build. |
| Ray tracing | Hybrid real-time RT (shadows/visibility, AO, reflections, limited bounce), not path tracing. |
| Hardware floor | Mainstream gaming GPU (GTX 1660 / RX 580 class) must stay usable; hardware RT is a tier, not a floor requirement. |
| Passthrough | Capability-gated; slider defaults to 0; disabled with a clear reason where the runtime does not offer it. **Path A (standard `ALPHA_BLEND`, WiVRn) is built first; path B (Windows/Meta `XR_FB_passthrough`) is decided at Gate 0 (D1).** See finding 3. |
| "Construct fixtures" | Add placed instances of already-patched fixtures and edit 3D view properties. Patching/definition editing stays in the desktop UI. |
| Build/platform scope | VR requires Qt 6 on Windows/Linux. Qt 5 builds and macOS keep building as non-VR QLC+ 4. |
| Live lighting in Design | Explicit **Live preview** toggle, default off, in desktop 3D Preview and VR; editing stays enabled and `Doc::mode` stays Design (D2). |
| Existing preview bugs | B1 and B5 fixed separately before M1; B2–B4 and B6 handled in M1 (D3). |
| Hardware and team | Full program approved with **two full-time engineers** (D5). All target specs/accounts are in scope; local live testing is only this Linux PC + RTX 4090 + Quest 3, and the requester validates Windows/Meta and floor GPUs later (D4). |
| Imported environment fallbacks | OpenGL shows a simplified untextured mesh; software shows the cuboid with a visible notice (D6). |
| VR movement | No virtual wall collision; users can walk through walls and step up onto the stage; runtime guardian still respected (D7). |

## Milestones at a glance

| Milestone | Outcome | Estimate |
|---|---|---:|
| **M0** | Feasibility spikes, real Quest 3/graphics benchmarks, confirmed tier claims | 3–4 EW |
| **M1** | Headless Preview3D core, fixture solver + full edge-case tests, CPU collision, commands/undo, schema v2 | 8–10 EW |
| **M2** | Vulkan engine v2 (PBR, cached/instanced geometry, volumetrics, ambient) and normal 3D migration with fallback | 12–15 EW |
| **M3** | Hybrid ray tracing, collision-accurate beams, denoise/TAA, RT-HW / RT-Reduced / Raster tiers | 12–16 EW |
| **M4** | Single imported environment model with defined dimensions, alignment, collision, embed/link persistence | 6–8 EW |
| **M5** | Separate OpenXR host process, IPC, stereo, tracking/controllers, opt-in lifecycle and kill isolation | 8–11 EW |
| **M6** | VR navigation, selection/gizmos, truss/fixture creation and property editing, undo, Operate-mode lock, usability | 10–14 EW |
| **M7** | Capability-gated passthrough (slider default 0) and VR environment alignment | 4–6 EW |
| **M8** | Hardening, packaging, CI/QA matrix, docs, beta/release while remaining off by default | 8–11 EW |

Total: **71–95 engineer-weeks** (roughly 89–119 EW with 25% contingency),
approved with two full-time engineers plus shared QA. Expect about 10–14 months
after M0 starts; a solo implementation is roughly 1.5–2.5 years. Environment
import (M4) and host/protocol work can overlap with M3/M5 after M1.

Each milestone in the delivery plan has ordered, commit-sized implementation
steps with checks.

## Most important feasibility findings

1. **The current 3D Preview cannot be incrementally upgraded to meet the goal.**
   It renders with CPU-built geometry and OpenGL 3.3, has one directional shadow
   map, no fixture-to-surface lighting, fixed ambient, and beam collision only
   against a room/stage box and truss capsules. A new Vulkan engine and a
   headless core are required.
2. **Full real-time ray tracing on the mainstream GPU floor is not realistic.**
   Hardware RT quality is feasible on RT-capable GPUs; the mainstream floor gets
   reduced/fallback tiers while still running VR at 72 Hz. This is the main
   trade-off to validate in M0.
3. **Passthrough depends on the runtime, and Linux is the easier case.** WiVRn
   offers it through the standard OpenXR `ALPHA_BLEND` mode. Meta Horizon Link on
   Windows offers it only to developer accounts, so it cannot be promised to
   ordinary Windows users. An earlier revision said the opposite. Path A is tested
   locally on Quest 3/WiVRn in M0; path B remains behind a probe and is decided at
   Gate 0, with Windows/Meta execution deferred to the requester's later test (D4).
4. **"All fixture edge cases" is handled as a written contract plus exhaustive
   solver tests**, not an open-ended physical simulation project. Unsupported
   effects have defined visible fallbacks and diagnostics.
5. **Process isolation is the safety mechanism.** Running OpenXR only in
   `qlcplus-vr-host`, with immutable snapshots, revisioned commands, timeouts,
   and heartbeat, makes "never crash the main app when possible" credible.
6. **VR stays a 3D-view feature.** No control-surface replacement, no patching,
   no editing in Operate mode, and no mode switching from VR.
7. **The existing fixture code has gaps that VR would expose.** For example,
   multi-head fixtures ignore master dimmer and shutter (B1), and hiding a fixture
   can delete Fixture Monitor data (B5); B1/B5 are fixed separately before M1, and
   the rest are handled in M1. The list is in the baseline document, section 2.5.

## Open points

All people-decisions **D1–D7 are settled** and recorded in
[Open points](04-open-points.md). What remains there is:

- **V1–V12:** hardware/runtime facts still to verify. Local testing covers the
  RTX 4090 + Quest 3 + Linux/WiVRn setup; Windows/Meta Link, floor GPUs, and
  other targets are prepared and deferred to the requester's later validation.
- **T1–T12:** technical details settled during their named milestones.
- **B1–B6:** existing 3D Preview bugs; B1/B5 have standalone pre-M1 fix steps,
  the rest are handled in M1.

## Next step

M0 is approved and ready to start on an implementation branch with benchmark
scenes, runtime probe scripts/checklists, and the minimal OpenXR/Vulkan host
spike. Run local tests on the Linux/RTX 4090/Quest 3 setup, prepare the deferred
Windows/Meta and floor-GPU validation checklist for the requester, and review
Gate 0 evidence (local WiVRn session, measured GPU budgets, isolation spike,
deferred-validation list) before proceeding to M2/M3.
