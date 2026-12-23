# QLC+ 4 VR Mode — Open Points

Status: open, to be answered during review or in the named milestone  
Date: 2026-12-23  
Related documents: [Baseline and feasibility](01-baseline-and-feasibility.md) · [Architecture](02-architecture.md) · [Delivery plan](03-delivery-plan.md) · [Index](README.md)

This is the only list of open points. The other documents link here instead of
keeping their own lists. When a point is settled, write the answer and date into
its row, and update the affected document.

---

## 1. Decisions needed from people

These cannot be answered by measuring. The proposal applies if nobody objects by the
time given.

| ID | Question | Why it matters | Proposal | Needed by |
|---|---|---|---|---|
| D1 | Is passthrough on Windows still worth building if only Meta developer accounts can use it? | It is the second and more complex path (M7, path B). Leaving it out makes M7 smaller. | Build the standard path (WiVRn) first; decide on the Meta path after the M0 test. | Gate 0 |
| D2 | Should live lighting also be visible in Design mode? | Live values exist only in Operate today, and VR editing only in Design. Nobody could edit the rig under live light. | None; this needs a real decision because it affects the live-data format. | M1, before WP 1.1 step 5 |
| D3 | Should the bugs in section 4 be fixed now in the existing preview, or only as part of M1? | They affect users today, without VR. | Fix B1 separately and soon; leave the rest for M1. | Before M1 |
| D4 | Who provides the hardware and does the testing (Quest 3, Windows PC, Linux PC, GTX 1660, RX 580, RTX 3060 class, a Meta developer account)? | M0 and every performance gate depend on it. | None. | Before M0 |
| D5 | Is the effort acceptable (71–95 engineer-weeks, 89–119 with buffer), and who works on it? | The calendar estimate assumes two full-time engineers. If that is not realistic, a smaller goal is better, for example only release checkpoint A or B of the delivery plan. | Approve only M0 now, and decide on the rest with its results. | Before M0, again at Gate 0 |
| D6 | What do the old renderers show when an environment model is imported? | OpenGL and software stay as fallbacks. | OpenGL: simplified mesh without textures. Software: cuboid with a notice. | M4 (WP 4.5) |
| D7 | Can users walk through walls and onto the stage in VR? | It affects movement and collision. | No wall collision; stepping onto the stage is optional. | M6 (WP 6.2) |

---

## 2. Facts that are not verified yet

The documents rely on these, but nobody has tested them on hardware.

| ID | Point | What is known | How to settle it | When |
|---|---|---|---|---|
| V1 | WiVRn passthrough works for our case | Its v26.9 source lists `ALPHA_BLEND` when the headset supports passthrough. | Headset test | M0 (step 0.1.7) |
| V2 | Dark areas stay solid in passthrough over WiVRn | [WiVRn/WiVRn#1082](https://github.com/WiVRn/WiVRn/issues/1082) reports that they become partly transparent with H.264 and 8-bit HEVC. | Test each codec | M0 (step 0.1.7) |
| V3 | Meta passthrough works over Air Link | Meta's page describes only USB-C and does not mention wireless. | Test with a developer account | M0 (step 0.1.7) |
| V4 | SteamVR and ALVR offer passthrough to our app | Unknown | Run the probe | M0, or M8 at the latest |
| V5 | GTX 1660 and RX 580 are supported by Meta Horizon Link | Meta's list could not be read when this was written. Intel Arc is reported as unsupported. | Read the current list, then test | M0 (step 0.2.6) |
| V6 | Ray queries on cards without ray tracing hardware | Reports conflict for GTX cards. RADV can emulate them on older AMD cards on Linux. The plan assumes they are not usable. | Read device features and run the benchmark | M0 (step 0.2.4) |
| V7 | Quest 3 reaches 72 Hz on the floor cards, including video encoding | Estimate only | Benchmark while streaming | M0 (step 0.2.5) |
| V8 | OpenXR loader and the other libraries build with MinGW | Not tried | Build them | M0 (step 0.1.1) |
| V9 | Main app and host read the same clock | Expected from the platform documentation | Test with two processes | M0 or M5 |
| V10 | The host works from the AppImage with WiVRn, native and Flatpak | Library conflicts are possible | Test the packaged build | M0 if possible, M8 at the latest |
| V11 | Qt 5 still builds | There is no Qt 5 CI job | Add the job | M1 (step 1.1.1) |
| V12 | Estimates per milestone | Made before the audit findings in the baseline document, section 2.5, and not recalculated | Review with the M0 results | Gate 0 |

---

## 3. Technical details to settle during the milestones

None of these blocks the start of M0.

| ID | Topic | Settle in | Criterion |
|---|---|---|---|
| T1 | Exact Vulkan baseline and extension set | M0 | Benchmark report and supported feature matrix. |
| T2 | RT-Reduced tier: scaled ray queries, a compute BVH, or no such tier | M0, final in M3 | A tier passes on a real card or is removed. Raster stays the guaranteed fallback. |
| T3 | Runtime bring-up (Meta on Windows, WiVRn and SteamVR on Linux) and runtime discovery | M0/M5/M8 | Reproducible launch steps, automated diagnostics, recorded runtime matrix. |
| T4 | Normal view: async readback or texture interop | M0/M2 | Meets the budget without a widget rewrite. |
| T5 | Denoiser parameters, ray budgets, and render scale per tier | M0/M3 | Measured frame times and visual quality on the reference scenes. |
| T6 | Default ambient value and mapping from the old renderer | M2 | Side-by-side images and a documented mapping. |
| T7 | Behavior on integrated GPUs | M2 | Measured; either Vulkan is good enough or `Auto` uses OpenGL. |
| T8 | Import details: Draco/KTX2, texture limits, rules for non-uniform scaling | M4 | Import, round-trip, and limit tests; clear error messages. |
| T9 | Mirroring selection or camera between desktop and VR | M6 | Result of the usability tests; may be left out. |
| T10 | Moving ALVR and SteamVR on Linux from experimental to tested | M8 | Results from the hardware lab. |
| T11 | Languages and translation coverage of the VR panels | M6/M8 | Uses the existing translation files; English fallback tested. |
| T12 | Hardware matrix and support statement for the release | M8 | List of tested runtimes, GPUs, and headset setups with known limits. |

---

## 4. Existing bugs and gaps found during the audit

These are in the current 3D Preview and do not depend on VR. They were found by
reading the code and have not been reproduced in the running application yet.
Details are in the baseline document, section 2.5.

| ID | Problem | Planned in |
|---|---|---|
| B1 | Multi-head fixtures with head dimmers ignore the master dimmer, a closed shutter, and strobe. | Step 1.2.4, or earlier (D3) |
| B2 | Pan, tilt, and dimmer use only 8 bits. | Step 1.2.4 |
| B3 | Zoom, iris, focus, frost, and framing channels have no effect. | Step 1.2.6 |
| B4 | Linked fixture copies and per-head positions do not appear in 3D. | Steps 1.1.5 and 1.2.1 |
| B5 | Hiding a fixture in the 3D view also deletes its gel color, name, flags, and linked copies in the Fixture Monitor. | Step 1.4.4 |
| B6 | Effect phases jump when their speed changes. | Step 1.2.4 |
