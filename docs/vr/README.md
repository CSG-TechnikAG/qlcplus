# QLC+ 4 VR Mode — Planning Package

This directory contains the feasibility analysis, target architecture, and
milestoned implementation plan for adding an optional PC VR mode to **QLC+ 4**
(the Qt Widgets application under `ui/`, not QLC+ 5 under `qmlui/`).

Status: planning only; no feature code has been added yet.  
Date: 2026-12-23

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
   — decisions needed, facts not verified yet, details to settle, and bugs found
   in the current 3D Preview.

## Decisions already agreed with the requester

| Topic | Decision |
|---|---|
| Quest 3 mode | PC VR only (Quest Link/Air Link on Windows, WiVRn/ALVR/SteamVR on Linux). No native standalone Android build. |
| Ray tracing | Hybrid real-time RT (shadows/visibility, AO, reflections, limited bounce), not path tracing. |
| Hardware floor | Mainstream gaming GPU (GTX 1660 / RX 580 class) must stay usable; hardware RT is a tier, not a floor requirement. |
| Passthrough | Capability-gated; slider defaults to 0; disabled with a clear reason where the runtime does not offer it. **Which runtimes offer it was corrected in this revision, see finding 3.** |
| "Construct fixtures" | Add placed instances of already-patched fixtures and edit 3D view properties. Patching/definition editing stays in the desktop UI. |
| Build/platform scope | VR requires Qt 6 on Windows/Linux. Qt 5 builds and macOS keep building as non-VR QLC+ 4. |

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

Total: **71–95 engineer-weeks** (roughly 89–119 EW with 25% contingency). With
two full-time engineers plus shared QA, expect about 10–14 months after M0
hardware access; a solo implementation is roughly 1.5–2.5 years. Environment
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
   ordinary Windows users. An earlier revision said the opposite. Neither path has
   been tested on our hardware yet; M0 does that.
4. **"All fixture edge cases" is handled as a written contract plus exhaustive
   solver tests**, not an open-ended physical simulation project. Unsupported
   effects have defined visible fallbacks and diagnostics.
5. **Process isolation is the safety mechanism.** Running OpenXR only in
   `qlcplus-vr-host`, with immutable snapshots, revisioned commands, timeouts,
   and heartbeat, makes "never crash the main app when possible" credible.
6. **VR stays a 3D-view feature.** No control-surface replacement, no patching,
   no editing in Operate mode, and no mode switching from VR.
7. **The existing fixture code has gaps that VR would expose.** For example,
   multi-head fixtures ignore master dimmer and shutter, and pan/tilt is 8-bit
   only. The list is in the baseline document, section 2.5.

## Open points

Everything that is undecided or untested is in [Open points](04-open-points.md).
These need an answer from people, not a measurement:

- **D1:** Is passthrough on Windows worth building for Meta developer accounts only?
- **D2:** Should live lighting also be visible in Design mode?
- **D3:** Fix the bugs found in the current 3D preview now, or as part of M1?
- **D4:** Who provides the test hardware?
- **D5:** Is the effort acceptable, and who works on it?
- **D6, D7:** Two smaller questions for M4 and M6, both with a proposal.

## Next step

Approve M0 and start it on an implementation branch with hardware access,
benchmark scenes, runtime probe scripts, and the minimal OpenXR/Vulkan host
spike. Gate 0 evidence (Quest 3 on Windows/Linux, measured GPU budgets, isolation
spike) should be reviewed before committing the team to M2/M3.
