# QLC+ 4 VR Mode — Open Points

Status: decisions D1–D7 settled 2026-12-23; remaining items are verification, technical details, and bug fixes.<br>
Related documents: [Baseline and feasibility](01-baseline-and-feasibility.md) · [Architecture](02-architecture.md) · [Delivery plan](03-delivery-plan.md) · [Index](README.md)

This is the only list of open points. The other documents link here instead of
keeping their own lists. When a point is settled, its answer is written here and
the affected documents are updated.

---

## 1. Decisions settled with the requester

All people-decisions are answered as of 2026-12-23. The "Follow-up" column says
where the answer is applied.

| ID | Question | Decision (2026-12-23) | Follow-up |
|---|---|---|---|
| D1 | Is Windows passthrough via Meta Horizon Link worth building if it is limited to Meta developer accounts and special runtime settings? | **Build the standard path first; decide the Meta path at Gate 0.** Path A (standard OpenXR `ALPHA_BLEND`, used by WiVRn on Linux) is committed first. Path B (`XR_FB_passthrough` on Windows/Meta Horizon Link) stays behind the same capability probe and is decided at Gate 0. Because local hardware cannot test Meta Link (D4), if Gate 0 keeps Path B it is implemented without an end-user claim and its acceptance is deferred to the requester's later Windows/Meta test. | Architecture 10.4; delivery M0/M7; M7 Gate 7 evidence is path-specific. |
| D2 | Should live lighting also be visible in Design mode? | **Explicit Live preview toggle in Design mode, default off.** Available in desktop 3D Preview and VR; when enabled, live DMX/Simple Desk channel values are rendered while editing remains enabled. The live-state format carries a source flag so Design live preview is distinct from Operate and never changes the QLC+ document mode. Persisted with the other `Preview3D` view flags, not as a scene edit. | Architecture 5.1/5.2/10/11; delivery M1 live-state format and toggle. |
| D3 | Should the bugs in section 4 be fixed now in the existing preview, or only as part of M1? | **Fix B1 and B5 separately before M1; B2, B3, B4, and B6 stay in M1.** B1 is the multi-head intensity/shutter/strobe bug; B5 is the Fixture Monitor data-loss bug when hiding a fixture. Each is a small standalone fix with its own regression test, scheduled before the solver refactor (pre-M1 steps P1/P2). | Delivery pre-M1 fixes and M1 steps; section 4 below. |
| D4 | Who provides the hardware and does the testing? | **Code for every specified target and account; local live testing is limited to this Linux PC with an RTX 4090 and a Quest 3. The requester will test other hardware and accounts later.** All target specifications remain in scope (Windows + Meta Horizon Link/developer setup, Linux WiVRn/ALVR/SteamVR, mainstream floor GPUs, RT GPUs, passthrough paths). Local M0 tests cover Linux/WiVRn + Quest 3 + RTX 4090; Windows/Meta Link, floor-GPU, and remaining hardware validation is prepared by the team and deferred to the requester. Gates distinguish local evidence from deferred validation, and no unverified support is advertised as tested. | Delivery assumptions, M0/M7/M8, Gate 0/7/8; architecture fallback/tier thresholds validated later for deferred hardware. |
| D5 | Is the effort acceptable, and who works on it? | **Full program approved with two full-time engineers** (71–95 engineer-weeks, 89–119 EW with buffer; shared QA assumed). Estimates are still reviewed at Gate 0 with M0 results. | Delivery assumptions and Gate 0; README next step. |
| D6 | What do the old renderers show when an environment model is imported? | **OpenGL: simplified untextured environment mesh. Software: cuboid with a visible notice.** OpenGL uses the imported environment's geometry/bounds for the simplified display. Software treats the room as the cuboid for preview and beam/collision display, shows a notice that the imported environment requires a GPU renderer, and leaves the imported asset/settings untouched in the project. | Architecture 8/11; delivery M4 WP 4.5 and exit criteria. |
| D7 | Can users walk through walls and onto the stage in VR? | **No virtual wall collision; users can walk through walls. Stepping onto the stage is allowed.** Movement follows the room floor and transitions up/down between the room floor and stage deck; runtime guardian/boundary rules are still respected. | Architecture 4.3/10.2; delivery M6 WP 6.2. |

No decisions remain open from this section.

---

## 2. Facts that are not verified yet

The documents rely on these, but nobody has tested them on hardware yet. Per D4,
local hardware is an RTX 4090 PC with Quest 3 on Linux; items requiring Windows,
a Meta developer account, or floor GPUs are prepared locally and validated by the
requester later. Those items are not blockers for starting implementation, but
must stay unclaimed until tested.

| ID | Point | What is known | How to settle it | When |
|---|---|---|---|---|
| V1 | WiVRn passthrough works for our case | Its v26.9 source lists `ALPHA_BLEND` when the headset supports passthrough. | Headset test on local Linux/Quest 3/WiVRn | M0 (step 0.1.7) |
| V2 | Dark areas stay solid in passthrough over WiVRn | [WiVRn/WiVRn#1082](https://github.com/WiVRn/WiVRn/issues/1082) reports that they become partly transparent with H.264 and 8-bit HEVC. | Test each codec on local WiVRn | M0 (step 0.1.7) |
| V3 | Meta passthrough works over Air Link | Meta's page describes only USB-C and does not mention wireless. | Prepare probe; test later by requester with a developer account | Code in M0; validation deferred |
| V4 | SteamVR and ALVR offer passthrough to our app | Unknown | Run the probe; local validation available for runtimes installed on this Linux PC; other runtime acceptance deferred | M0 probe; external validation as available |
| V5 | GTX 1660 and RX 580 are supported by Meta Horizon Link | Meta's list could not be read when this was written. Intel Arc is reported as unsupported. | Read the current list; hardware test deferred to requester (no floor GPU locally) | M0 list check; hardware validation deferred |
| V6 | Ray queries on cards without ray tracing hardware | Reports conflict for GTX cards. RADV can emulate them on older AMD cards on Linux. The plan assumes they are not usable. | Read device features and run benchmarks; local RTX 4090 cannot answer floor-card behavior, so floor tests are deferred | M0 local RTX tests; floor validation deferred |
| V7 | Quest 3 reaches 72 Hz on the floor cards, including video encoding | Estimate only | Benchmark while streaming on local RTX 4090/Quest 3/WiVRn; floor-card runs deferred to requester | M0 local benchmark + deferred floor validation |
| V8 | OpenXR loader and the other libraries build with MinGW | Not tried | Build them in Windows CI (MinGW) and locally if a Windows toolchain is available | M0 (step 0.1.1) |
| V9 | Main app and host read the same clock | Expected from the platform documentation | Test with two processes on Linux; add Windows verification when available | M0 local; M5 |
| V10 | The host works from the AppImage with WiVRn, native and Flatpak | Library conflicts are possible | Test the packaged build locally with WiVRn (native and Flatpak where installed) | M0 if possible, M8 at the latest |
| V11 | Qt 5 still builds | There is no Qt 5 CI job | Add the job | M1 (step 1.1.1) |
| V12 | Estimates per milestone | Made before the audit findings in the baseline document, section 2.5, and not recalculated | Review with the M0 results | Gate 0 |

---

## 3. Technical details to settle during the milestones

None of these blocks the start of M0.

| ID | Topic | Settle in | Criterion |
|---|---|---|---|
| T1 | Exact Vulkan baseline and extension set | M0 | Benchmark report and supported feature matrix; floor-card portion validated later per D4. |
| T2 | RT-Reduced tier: scaled ray queries, a compute BVH, or no such tier | M0, final in M3 | A tier passes on a real card or is removed. Raster stays the guaranteed fallback. |
| T3 | Runtime bring-up (Meta on Windows, WiVRn and SteamVR on Linux) and runtime discovery | M0/M5/M8 | Reproducible launch steps, automated diagnostics, recorded runtime matrix; local Linux/WiVRn first, other runtime acceptance per D4. |
| T4 | Normal view: async readback or texture interop | M0/M2 | Meets the budget without a widget rewrite. |
| T5 | Denoiser parameters, ray budgets, and render scale per tier | M0/M3 | Measured frame times and visual quality on the reference scenes; floor-card tuning deferred per D4. |
| T6 | Default ambient value and mapping from the old renderer | M2 | Side-by-side images and a documented mapping. |
| T7 | Behavior on integrated GPUs | M2 | Measured; either Vulkan is good enough or `Auto` uses OpenGL. Deferred hardware per D4. |
| T8 | Import details: Draco/KTX2, texture limits, rules for non-uniform scaling | M4 | Import, round-trip, and limit tests; clear error messages. |
| T9 | Mirroring selection or camera between desktop and VR | M6 | Result of the usability tests; may be left out. |
| T10 | Moving ALVR and SteamVR on Linux from experimental to tested | M8 | Results from the hardware lab (local where available, requester validation where deferred). |
| T11 | Languages and translation coverage of the VR panels | M6/M8 | Uses the existing translation files; English fallback tested. |
| T12 | Hardware matrix and support statement for the release | M8 | List of tested runtimes, GPUs, and headset setups with known limits; labels distinguish locally verified vs requester-verified vs unverified. |
| T13 | DJ booth and visuals screens of Music Mode in the headset | after M8 | The scene snapshot carries `props`, `screens` and the picture of the visuals; the desktop renderers (software, OpenGL, Vulkan) already draw them. |

---

## 4. Existing bugs and gaps found during the audit

These are in the current 3D Preview and do not depend on VR. They were found by
reading the code and have not been reproduced in the running application yet.
Details are in the baseline document, section 2.5.

| ID | Problem | Planned in |
|---|---|---|
| B1 | Multi-head fixtures with head dimmers ignore the master dimmer, a closed shutter, and strobe. | Separate pre-M1 fix (D3, step P1) |
| B2 | Pan, tilt, and dimmer use only 8 bits. | Step 1.2.4 |
| B3 | Zoom, iris, focus, frost, and framing channels have no effect. | Step 1.2.6 |
| B4 | Linked fixture copies and per-head positions do not appear in 3D. | Steps 1.1.5 and 1.2.1 |
| B5 | Hiding a fixture in the 3D view also deletes its gel color, name, flags, and linked copies in the Fixture Monitor. | Separate pre-M1 fix (D3, step P2) |
| B6 | Effect phases jump when their speed changes. | Step 1.2.4 |
