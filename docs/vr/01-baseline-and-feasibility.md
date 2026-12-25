# QLC+ 4 VR Mode — Baseline Audit and Feasibility

Status: baseline and feasibility with decisions D1–D7 applied. Date: 2026-12-23<br>
Target: QLC+ 4 Qt Widgets UI (`ui/`), not QLC+ 5 (`qmlui/`)  
Related documents: [Architecture](02-architecture.md) · [Delivery plan](03-delivery-plan.md) · [Open points](04-open-points.md) · [Index](README.md)

This document records the current 3D Preview implementation, the agreed product
decisions, and the feasibility verdict for each requirement. It deliberately
separates what is already present in the repository from what must be built.

---

## 1. Executive verdict

VR mode is **feasible as a staged program**, but it is not a small extension of
the current 3D widget. The current preview is a software/OpenGL 3.3 scene with a
single directional shadow map, a CPU beam-ray helper, and UI-owned scene models.
The requested result needs a new renderer, a shared scene/lighting/collision
core, an imported environment pipeline, and an OpenXR runtime isolated from the
main Qt application.

The recommended route is:

1. Extract a headless, versioned **Preview 3D core** (scene, fixture light solver,
   collision geometry, edit transactions, persistence) from `ui/src/preview3d/`.
2. Build a **Vulkan renderer** for Qt 6 on Windows and Linux with PBR shading,
   dynamic lighting, volumetric beams, and a hybrid ray-query lighting path.
3. Run OpenXR (head tracking, controllers, stereo rendering) in a **separate VR
   host process** launched from the normal 3D Preview, connected by a versioned
   local IPC protocol.
4. Add **environment import** (one model per project, dimensions and alignment
   defined in the project) and **VR editing** for trusses and already-patched
   fixtures.
5. Add **capability-gated passthrough** on the two paths where it can exist:
   any runtime that reports the standard `ALPHA_BLEND` environment blend mode
   (WiVRn on Linux does this for headsets with passthrough), and Windows + Meta
   Horizon Link through `XR_FB_passthrough`, which Meta restricts to developer
   accounts. The standard path is built first; the Meta path stays behind the
   same probe and is decided at Gate 0 (D1). The slider defaults to 0; runtimes
   with neither disable it with an explanation.

Local live testing is limited to this Linux PC with an RTX 4090 and a Quest 3;
the requester will validate Windows/Meta Link, floor GPUs, and remaining hardware
later (D4). The plan covers every specified target behind capability checks and
labels locally verified, requester-verified, and untested claims separately.

### 1.1 Feasibility summary

| Requirement | Verdict | Main condition / limitation |
|---|---|---|
| Large 3D engine quality and performance improvement | **Feasible — high** | Replace the CPU-built/OpenGL pipeline for the primary path; retain the existing software and OpenGL renderers as fallbacks. Requires a new renderer, not incremental shader tweaks. |
| Proper raytraced lighting | **Feasible with tiers — medium/high** | Hybrid real-time RT (ray-traced visibility/shadows, AO, reflections, limited bounce lighting), not path tracing. Hardware RT tier on RT-capable GPUs; reduced ray-query or raster fallback on the mainstream GPU floor. |
| Adjustable ambient light | **Feasible — high** | Add an explicit ambient/indirect base term to the lighting model, exposed in 3D Preview settings and VR, persisted per project. |
| Real-time-looking collision and beam clipping | **Feasible — high/medium** | One triangle/BVH collision world shared by CPU beams/picking and GPU ray queries. Must include imported environment, stage, trusses, and fixture bodies; dynamic updates must not rebuild the world every frame. |
| All fixture edge cases | **Feasible as an explicit contract — medium/high** | "All" must be defined as every channel/feature class in the selected fixture taxonomy plus defined fallbacks. Exhaustive solver tests are required; some exotic physical effects are approximations by design. |
| VR launchable from normal 3D view | **Feasible — high** | Toolbar action in `Preview3D`; explicit opt-in setting; launches the helper process only when requested. |
| Head and controller tracking, moving in 3D, controller manipulation | **Feasible — high on PC VR** | OpenXR actions and poses, Vulkan stereo swapchains, 6-DoF controllers, locomotion, ray selection, grab/gizmo manipulation. |
| Environment import: one model with defined dimensions | **Feasible — high** | glTF 2.0/GLB first, OBJ second; fit source bounds to W×D×H, alignment controls, collision/LOD generation, embedded asset storage. Base cuboid and stage remain the fallback. |
| VR construction/editing of trusses and fixtures | **Feasible — medium/high** | Create/remove trusses, add already-patched fixtures as placed instances, edit all 3D view properties. Patching/fixture-definition editing stays in the desktop UI. Editing is locked in Operate mode. |
| Runs alongside normal app, disabled by default | **Feasible — high** | Separate probeable helper; main app remains responsive; runtime failure kills only the helper. Default setting off. |
| Meta Quest 3 on Windows and Linux | **Feasible for PC VR — medium/high** | Windows: Meta Horizon Link (wired/Air Link) with Meta OpenXR runtime. Linux: WiVRn/Monado (recommended), ALVR/SteamVR as secondary. No native standalone Quest build. Local live testing is Linux + Quest 3 + RTX 4090; Windows/Meta validation is deferred to the requester (D4). |
| Passthrough with 0–100% slider, default 0 | **Feasible where the runtime offers it — medium** | Linux/WiVRn: standard `ALPHA_BLEND` blend mode, no developer account. Windows/Meta Link: `XR_FB_passthrough`, documented by Meta as a developer-only feature, so ordinary Windows users will normally see it disabled. Everything else gets disabled UI, not a crash or false promise. See section 4.8. |
| VR is only the 3D view, not a control-surface replacement | **Feasible — scope guard** | VR contains view/navigation and 3D scene editing tools only. Functions, Virtual Console, patching, audio, and project management stay on desktop. |
| Graceful fallback, never take down main app when possible | **Feasible — high** | Process isolation, startup timeouts, heartbeat, bounded queues, kill/restart policy, and explicit fallback to normal 3D view. |
| macOS | **Normal app yes; VR no** | No mainstream OpenXR PC runtime for Quest 3 on macOS. Keep macOS compiling and unchanged; VR action unavailable/absent. |
| Qt version | **Qt 6 for VR; Qt 5 builds unaffected** | Current GPU 3D path is already disabled on Qt 5 in this repository. VR host, Vulkan engine, and new core require Qt 6 and C++17; Qt 5 keeps the existing software/OpenGL behavior. |

**Most important caveat:** the selected performance floor (mainstream gaming
GPU, e.g. GTX 1660 / RX 580 class) and full real-time hardware raytracing are in
tension. Neither card has ray tracing hardware. Reports conflict on whether
NVIDIA exposes `VK_KHR_ray_query` on GTX cards at all, and on the RX 580 it is
at best emulated in shaders by Mesa's RADV driver on Linux. The plan therefore
assumes **no usable ray queries on the floor hardware** until M0 proves
otherwise, and guarantees an **interactive VR mode**
on that floor via adaptive quality and a raster/reduced-ray fallback, while
claiming the full **hybrid RT visual tier** only on GPUs and runtimes that pass
the measured budget. This is a target to validate in Milestone 0, not an
assumption.

---

## 2. Current-state audit (evidence from this repository)

### 2.1 Application and build shape

- QLC+ 4 is the Qt Widgets UI: the top-level `CMakeLists.txt` adds `ui/`, `main/`,
  and `fixtureeditor/` when `qmlui=OFF` (the default). QLC+ 5 is separate under
  `qmlui/` and is out of scope.
- `CMakeLists.txt` supports both Qt 5 and Qt 6 and selects `QT_MAJOR_VERSION`.
  CI in `.github/workflows/build.yml` builds v4 and v5 with Qt 6.10.x on Linux,
  Windows, and macOS, plus a v4 coverage job on Linux. **There is no Qt 5 CI
  job**, so "Qt 5 keeps working" is currently unverified and needs a new job
  (delivery plan, WP 1.1).
- The Windows CI build uses the **MinGW** Qt kit (`mingw_64`) and MSYS2, not
  MSVC. Every new dependency (OpenXR loader, meshoptimizer, shader tools) must
  build or link with MinGW.
- No CMake file sets a C++ standard today; Qt 6 targets inherit C++17 from Qt.
  New targets should request `cxx_std_17` explicitly.
- `App` creates the 3D page as a normal tab:
  `new Preview3D(m_tab, m_doc)` in `ui/src/app.cpp`. `Preview3D` is a singleton
  accessed by tutorials and Virtual Console integrations.
- `Doc::Design` / `Doc::Operate` already separate editing from live operation;
  `App::slotModeChanged` disables file/edit actions in Operate. `FixtureScene`
  enables live value tracking when the document enters Operate mode.

### 2.2 Existing 3D Preview architecture

The feature lives in `ui/src/preview3d/` (about 11.0k lines, plus about 0.5k lines of tests).
Key pieces:

| Piece | Files | What it does today |
|---|---|---|
| 3D page / toolbar / persistence | `preview3d.{h,cpp}`, `preview3dsettingsdialog.*` | Hosts the view, truss/fixture panels, renderer selection, diagnostics, capture, and `Preview3D` XML load/save. |
| Viewport | `preview3dview.{h,cpp}` | Software rasterizer plus GPU backend composition via `QPainter`; orbit camera; picking; truss drag/link; fixture drag; CPU beam collision helpers. |
| Renderer contract | `preview3drenderbackend.{h,cpp}`, `preview3dsceneframe.h` | `Preview3DRenderBackend` abstraction, `Auto`/`Gpu`/`Software` selection, fallback diagnostics, settings in `QSettings`; immutable-ish `Preview3DSceneFrame` snapshot for GPU backends. |
| Software renderer | `preview3draster.{h,cpp}`, much of `preview3dview.cpp` | CPU polygon/line/sprite rasterizer; guaranteed fallback. |
| OpenGL renderer | `preview3dopenglrenderer.{h,cpp}` | Offscreen OpenGL 3.3 core context and FBO; cached static VBO, per-frame fixture/beam/smoke buffers; shadow map; additive beams; smoke billboards. |
| Trusses | `truss.*`, `trussscene.*`, `trusspanel.*` | Procedural line-segment trusses (box/triangle/ladder/junctions), linked groups with port transforms, XML persistence. |
| Fixtures | `fixturescene.*`, `fixturepanel.*`, `preview3dbeamutils.*` | Builds `FixtureInstance` views of patched fixtures; reads 2D placement/yaw from `MonitorProperties`, stores 3D height/pitch in `Preview3D`; tracks live channel values, color wheels, gobos, prisms, strobe, moving-head direction, smoke/haze. |
| Stage/room | `ui/src/stagegeometry/*` | Room cuboid and stage footprint/height; 3D Preview reads `StageGeometry::instance()->room()/stage()`. |
| Tests | `ui/test/preview3d/*` | 9 test slots: backend names/settings, Auto/explicit/forced fallback, context loss, static GPU frame, effects/caching/adaptive scale, software counters. |

### 2.3 Renderer gaps relative to the requested feature

This is not a criticism of the existing M0–M4 work; it is the gap list that the
new engine must close.

| Area | Current implementation | Gap for VR mode |
|---|---|---|
| Graphics API | OpenGL 3.3 core only on Qt 6 (`QLC_PREVIEW3D_OPENGL` is defined only for Qt > 5; the renderer is compiled only for Qt >= 6.0). Qt 5 always uses software. | No Vulkan/D3D12/Metal. OpenGL 3.3 cannot expose hardware ray tracing. A new GPU API/pipeline is required. |
| Geometry submission | Room/stage/trusses built on CPU into one static VBO cached by a signature. Fixture geometry is rebuilt on CPU and re-uploaded every frame. Beams/smoke are CPU-generated triangles/sprites. | No mesh/instance abstraction, no GPU culling/LODs, no asset pipeline, no PBR materials, no GPU-driven dynamic geometry. This will not scale to imported rooms and stereo VR. |
| Surface lighting | Fragment shader uses **one directional light** (`uLightDir`), a single 1024² shadow map with 3×3 PCF, and a fixed ambient/shade formula. `renderShadowMap()` caches by static+fixture+light-direction signature. | Fixture beams do not illuminate surfaces. There are no per-fixture lights, no physically based BRDF, no ambient control, no area/spot soft shadows, no reflections/AO/GI. |
| Beams / volumetric effects | Translucent additive cones/tubes; length from `Preview3DView::beamRay()` against the room cuboid, stage box, and truss capsules only. Haze is a wide extra cone + distance fog; smoke is billboard puffs. | Beams do not collide with imported rooms or fixture bodies, do not soft-clip against complex geometry, do not consistently light surfaces, and do not produce ray-traced shadows in haze. |
| Collision | `beamRay()` / `beamHit()` in `preview3dview.cpp`: slab tests for room/stage plus capsule tests for truss segments. Picking is screen-space/ray approximations. | No shared collision world, no triangle/BVH queries, no imported environment, no fixture/fixture-head occlusion, no self-shadow exclusion, no dynamic instance updates, no per-pixel visibility. |
| Fixture data | Live extraction is mixed into the UI `FixtureScene`; a flat `FixtureInstance` carries heavy live fields to the renderer. It handles a useful subset (dimmer/master, shutter/strobe, RGB/CMY/extras, wheels, gobos, prisms, pan/tilt, per-head color/intensity, smoke). | No headless solver/contract tests, no explicit emitter representation, no physically meaningful light units/cone/framing/lens parameters, no defined behavior for every channel/fallback edge case, and host cannot consume it without linking UI models. |
| Environment | Room is always the `StageGeometry` cuboid plus stage. No model importer or environment asset exists. `resources/meshes` exists but is unused by `Preview3D`. | No single-model import, dimension mapping, alignment, asset storage, validation, LOD, collision integration, or fallback. |
| Ambient / lighting controls | Renderer settings expose renderer, quality, shadows, volumetric beams, haze, resolution scale, overlays. Ambient is hard-coded. | Needs adjustable ambient term, lighting settings in UI/VR, persistence, and defined interaction with ray-traced indirect light. |
| VR | No OpenXR, OpenVR, Vulkan, controller, stereo, passthrough, or helper-process code. CMake does not look for OpenXR or Vulkan. | Entire VR runtime, input, stereo renderer, process isolation, IPC, VR UI, and passthrough workstreams. |
| Persistence | `Preview3D::saveXML/loadXML` stores camera, Grid/BeamPreview/Panel flags, `<Trusses>`, `<Links>`, and `<Fixtures>` (height/pitch/visible). Room/stage comes from `StageGeometry`. | No environment, lighting/ambient, VR preferences, asset manifest, schema version, or edit-undo history. |
| Editing model | `TrussScene` and `FixtureScene` expose direct mutators (`addTruss`, `replaceTruss`, `translate`, `link`, `setPosition`, `setOrientation`, `setHeight`, `setVisible`). Truss edits only touch Preview3D; fixture x/y/yaw write back to `MonitorProperties`. There is no undo stack. | VR needs validated, revisioned, undoable edit transactions, conflict handling with desktop edits, and atomic propagation to the host without letting the host mutate the document. |

### 2.4 Important existing strengths to preserve

- Renderer selection and diagnostics already have a software fallback and a test
  hook (`QLC_PREVIEW3D_DISABLE_GPU`); this pattern should be kept and extended.
- `FixtureScene` already contains substantial fixture semantics (RGB/CMY,
  additive channels, color wheels/split/rotation, gobo rotation/shake, prisms,
  multi-head colors/intensity, strobe, smoke/haze). It should be refactored into
  a headless solver rather than rewritten from scratch.
- Truss port/link transforms and `FixtureScene` ↔ Monitor sync are useful
  building blocks for VR editing.
- `Preview3DSceneFrame` proves the backend-neutral frame concept; it needs to
  become a cleaner, versioned, serializable scene snapshot shared with the VR
  host.
- Tests are wired into `ui/test`; new core/protocol tests can follow the same
  pattern.

### 2.5 Existing behavior that must not be copied blindly

Extracting the solver (delivery plan, WP 1.2) is a refactor of working code, but
the audit found places where today's behavior is incomplete or differs from the
target contract. Each needs a deliberate decision and a regression test.

| Finding | Where | Consequence for this program |
|---|---|---|
| Per-head intensity **replaces** the combined intensity instead of multiplying it. | `FixtureScene::updateLive()`, per-head loop | A multi-head fixture with head dimmers ignores the master dimmer, a closed shutter, and strobe gating. The contract multiplies all gates; this is bug B1, fixed separately before M1 (D3). |
| Pan, tilt, dimmer, and master use the 8-bit MSB only. | `buildLiveCache()`, `updateLive()` | Slow 16-bit moves step visibly, which is much more noticeable in a headset. The solver must combine MSB/LSB. |
| The beam angle is always the maximum lens angle; zoom, focus, iris, frost, and framing channels are ignored. | `updateModel()` | These are new features, not a port. Estimate them separately from the refactor. |
| Only Fixture Monitor item (head 0, linked 0) is read and written, although `MonitorProperties` supports per-head positions and linked copies. | `readFromMonitor()`, `writePosition()` | Linked copies of a fixture are missing in 3D. Placement identity must be `(fixtureId, headIndex, linkedIndex)`. |
| "Visible" means "present in the Fixture Monitor". Hiding a fixture calls `MonitorProperties::removeFixture()`, which also drops its gel color, name, flags, and linked copies. | `setVisible()` | This is bug B5, fixed separately before M1 (D3). "Placed" and "visible" must become distinct states; removal commands still capture/restore the complete monitor item set. |
| Every renderable patched fixture always has a `FixtureInstance`; unplaced ones are only marked invisible. `isRenderable()` drops some types, such as most `Effect` fixtures. | `rebuild()`, `isRenderable()` | "Patched but not placed" is `!containsFixture(id)`. The contract's "never null" rule for unknown types changes which fixtures appear. |
| Live values exist only in Operate mode. Design mode shows static colors. | `setLive()` | D2 settles this: add an explicit **Live preview** toggle (default off) that streams live DMX/Simple Desk values while remaining in Design, so editing and live lighting can be active together without changing document mode. |
| Moving-head direction and fixture positions depend on the `StageGeometry::instance()` widget singleton. | `updateLive()`, `readFromMonitor()` | The core cannot call it. Calibration constants and room bounds must be copied into the snapshot. |
| Smoke uses `QRandomGenerator::global()` and a wall-clock timer. | `updateSmoke()` | It is not reproducible, and two processes would show different smoke. It needs a seeded, fixed-step simulation. |
| The world origin is a **corner of the stage**; the stage spans `(0,0)..(sx,sy)` and the room is offset around it. | `StageGeom::Stage`, `StageGeom::Room` | An imported model placed at `(0,0)` would be centered on the stage corner. Anchors must be relative to the room center. |

---

## 3. Agreed scope and decisions

Answers to the planning questions are treated as requirements:

| Topic | Decision |
|---|---|
| Quest 3 mode | **PC VR only.** The desktop app renders; Quest 3 connects through a PC OpenXR runtime. No native Android/standalone build in this program. |
| Ray tracing | **Hybrid real-time RT** for the first VR-capable release: ray-traced shadows/visibility, AO, specular reflections, limited bounce/ambient integration; no path tracer. |
| Performance floor | **Mainstream gaming GPU** (GTX 1660 / RX 580 class must remain usable). Hardware RT is a tier/enhancement, not a floor requirement. |
| Passthrough outside the supported path | **Capability-gated with clear UI.** Slider defaults to 0. If the runtime cannot do it, the control is disabled and explains why. (The decision is unchanged, but the set of capable runtimes is different from what was first assumed; see section 4.8.) |
| "Construct fixtures" | **Add placed instances of already-patched fixtures** and edit all 3D view properties. Fixture patching, fixture definitions, and address editing remain desktop-only. |
| Platforms/builds | **Qt 6 + OpenXR on Windows/Linux** is the VR feature; Qt 5 and macOS continue to build as non-VR QLC+ 4. macOS has no VR support promised. |
| Passthrough order | **Standard `ALPHA_BLEND` path first (WiVRn on Linux); Windows/Meta `XR_FB_passthrough` path decided at Gate 0** behind the same probe. Until validated by the requester, the Windows/Meta path is not advertised as supported (D1, D4). |
| Live lighting while editing | **Explicit "Live preview" toggle in Design mode, default off.** Available in desktop 3D Preview and VR; live DMX/Simple Desk values are shown while editing stays enabled. The live-state format carries a source flag; the toggle is a view setting, not a document-mode change (D2). |
| Existing preview bugs | **B1 and B5 fixed separately before M1** (multi-head gate bug and Fixture Monitor data-loss bug); **B2–B4 and B6 handled in M1** (D3). |
| Hardware and team | **Full program approved with two full-time engineers.** All specified target platforms/accounts are code-complete in scope; local live testing is limited to this Linux PC + RTX 4090 + Quest 3, and the requester validates Windows/Meta and floor GPUs later (D4, D5). |
| Imported environment on fallback renderers | **OpenGL shows the imported model as a simplified untextured mesh; software shows the cuboid with a visible notice** (D6). |
| Movement in VR | **No virtual wall collision; users can walk through walls and step up onto the stage.** Runtime guardian/boundary rules are still respected (D7). |

### 3.1 In scope

- 3D engine v2 with higher quality and performance, usable by normal 3D Preview
  and VR.
- Hybrid ray-traced lighting: per-fixture visibility/shadows, ambient occlusion,
  reflections, physically based surface response, soft shadows, gobo/color
  projection, volumetric beams/haze/smoke interaction; adjustable ambient light.
- Shared real-time collision/occlusion world including room/stage, imported
  environment, trusses, and fixture bodies.
- Complete, tested fixture light extraction semantics and fallbacks.
- VR mode in QLC+ 4 launched explicitly from the 3D Preview when enabled.
- OpenXR head/controller tracking, stereo rendering, locomotion, selection, and
  controller manipulation of the 3D scene.
- Import of one environment model per project with user-defined dimensions,
  placement/alignment, collision, embedding, and cuboid fallback.
- VR construction/editing of trusses and placed fixtures with undo and mode
  safety.
- Optional passthrough with a 0–100% slider defaulting to 0, capability-gated.
- Process-isolated host with graceful failure and clean shutdown.
- Packaging, diagnostics, docs, CI, and test strategy for Windows and Linux.

### 3.2 Explicit non-goals for this program

- Native standalone Android/Quest application, hand tracking as a required input,
  eye tracking, or mixed-reality scene reconstruction.
- macOS/iOS/Android VR support.
- Path tracing, caustics, spectral rendering, physically exact lens flare/sensor
  simulation.
- Replacing or reproducing the entire QLC+ control surface in VR: no Virtual
  Console, Function editors, patching, fixture definition authoring, audio/music
  control, or project management in VR.
- Editing in Operate mode. VR is view-only while the document is in Operate.
- New fixture patching in VR (only placing/editing already-patched fixtures).
- Multi-user/networked VR collaboration.
- D3D12/Metal backends in the first release. Vulkan is the single new rendering
  API; other APIs can be considered later behind the renderer interface.
- Changing QLC+ 5 / `qmlui`.

---

## 4. Feasibility analysis by workstream

### 4.1 3D engine quality and performance

**Feasible, high confidence.** The current OpenGL renderer is deliberately
small and CPU-heavy. A new Vulkan engine is justified because:

- It is available on both Windows and Linux OpenXR runtimes and supports
  compute, ray queries, and explicit acceleration structures.
- It can run offscreen for the normal Qt Widgets view without changing the
  widget stack, and can render direct to OpenXR swapchains in the VR host.
- A single API avoids maintaining separate D3D12 and Vulkan backends in v1.

The cost is a real renderer build-out: device/swapchain management, shader and
pipeline cache, asset/mesh system, PBR materials, lighting clusters, HDR post,
stereo rendering, GPU timing, and robust fallback. The existing OpenGL and
software renderers remain in-tree as reduced-capability fallbacks. The UI keeps
its Qt Widgets/Painter composition for normal 3D; Vulkan output reaches the
widget via an offscreen target and asynchronous readback or texture interop.

### 4.2 Hybrid ray tracing and ambient lighting

**Feasible with a quality ladder; medium/high confidence.** The physics target
is hybrid real-time RT:

- **Direct lighting:** fixture emitters are real lights with finite size, cone,
  color, gobo/cookie, and shutter state. Surfaces are shaded with a PBR model.
  Shadow rays sample the emitter for soft shadows.
- **Visibility and occlusion:** ray queries against a top-level acceleration
  structure for trusses, fixtures, stage, room/environment, so shadows are
  per-fixture and geometrically accurate.
- **Indirect effects:** ray-traced ambient occlusion, specular reflection rays
  weighted by roughness, and a limited diffuse bounce/ambient contribution. No
  path tracing.
- **Volumetric beams:** cones are renderable volumes whose visibility, clipping,
  and scattering use the same collision world. Haze/smoke density modulates
  scattering; surfaces struck by beams receive light. CPU beam previews use the
  same collision results.
- **Ambient light:** an explicit adjustable base term (hemisphere/world ambient
  plus AO), separate from fixture output. Slider in normal 3D and VR, persisted
  per project. Zero ambient means fixture/emissive light only.

**Performance reality:** at 90 Hz the total frame budget is 11.1 ms and at 72 Hz
it is 13.9 ms, including stereo, CPU submission, compositor headroom, and the
runtime's own reprojection. That leaves roughly 8–10 ms of render work. On a
GTX 1660 or RX 580, a hardware-RT-class ray budget is not realistic at native
Quest 3 resolution. The architecture therefore has explicit tiers:

| Tier | Target hardware | Lighting behavior | Expected role |
|---|---|---|---|
| **RT-HW** | RTX 20/30/40+, RX 6000/7000+; Arc only where the runtime supports it (Meta lists Arc as unsupported for Link) | Ray-query shadows/AO/reflections/bounce at reduced or half resolution with temporal accumulation and denoising | Preferred quality on RT-capable GPUs. Must hit 72 Hz, target 90 Hz at tuned render scale. |
| **RT-Reduced** | Low-end RT-capable GPUs, or GPUs without ray queries through a compute-shader BVH | Fewer rays, half/quarter-res effects, shorter temporal history, fewer active shadow lights | Optional intermediate tier if Milestone 0 proves the frame budget. |
| **Raster** | Mainstream floor including RX 580 | PBR lighting with cached/clustered shadow maps, SSAO/SSR-style approximations, volumetric beams using the shared collision world; no hardware ray queries | Guaranteed interactive VR fallback and normal-view fallback. Still benefits from the new engine, collision, fixture solver, ambient control, and environment import. |

"Auto" selects a tier from Vulkan capabilities plus measured frame time and can
step down at runtime. The plan does **not** promise hardware ray tracing on
every GPU that runs VR. Milestone 0 measures representative scenes before the
team commits to the RT-Reduced tier; the hard product requirement is that the
mainstream floor runs interactively and falls back cleanly.

### 4.3 Collision and beams that look real-time

**Feasible, high/medium confidence.** The key is one canonical collision world:

- Source triangles for room/stage, imported environment, truss pieces, and
  fixture bodies.
- A CPU BVH for editing/picking, headless tests, and CPU beam previews.
- A GPU two-level acceleration structure (BLAS per mesh/prototype, TLAS per
  instance) for ray queries, built only on devices that support it.
- On devices without acceleration structures, shadow maps drawn from the same
  meshes and instances. The Raster tier must not depend on a TLAS.
- Moving a truss or panning a fixture updates instance transforms, not the
  whole scene. Geometry edits (truss length/type, environment replacement,
  fixture model changes) rebuild only the affected BLAS; the TLAS is updated
  next frame.

This gives per-pixel, per-fixture occlusion and a CPU reference that can be
tested without a GPU. Self-occlusion is handled with emitter offset/bias and
instance masks so a fixture's housing does not shadow its own lens. Imported
materials define whether a surface blocks light (opaque/masked) or not (blended
transparent). Degenerate triangles, non-uniform scale, two-sided geometry, and
grazing-angle bias need explicit tests. Real-time perception comes from updating
visibility with the same frame/revision as DMX changes, no async lag in beam
clipping, and deterministic temporal filtering.

### 4.4 Fixture edge cases

**Feasible as an explicit contract; medium/high confidence.** "All edge cases"
cannot mean every possible physical behavior of every fixture ever defined. It
should mean:

1. Every channel/feature class the 3D preview claims to support has a precise
   solver rule.
2. Every missing/ambiguous/invalid input has a deterministic, documented
   fallback.
3. The behavior is covered by solver unit tests and representative fixture
   definitions from the repository fixtures library.
4. Unsupported effects degrade to a visible generic behavior with a diagnostic,
   never NaN, a crash, or a light that leaks through geometry.

The existing `FixtureScene` logic is a strong seed, but it must move into a
headless solver that produces emitter records, not renderer-specific fields.
The full matrix is in the architecture document; it covers intensity/shutter,
color mixing/wheels, optics/gobos/prisms/framing, motion/calibration, multi-head
and pixel fixtures, smoke/haze, lasers, missing/degenerate geometry, live
changes, and environment occlusion.

### 4.5 Environment import

**Feasible, high confidence.** glTF 2.0/GLB plus OBJ/MTL covers the common
lighting-visualization workflows (Blender, SketchUp/CAD exports via glTF/OBJ).
A single model is imported, sanitized, normalized, and mapped to explicit
width/depth/height dimensions in metres, with a bottom-center anchor and
yaw/offset calibration. The importer generates render LODs and a collision mesh,
uses the same mesh for ray tracing/occlusion, and keeps the original project
cuboid/stage as the base geometry and fallback. Asset files are embedded in the
project by default (with a link option) so a `.qxw` remains portable; see the
architecture document for format limits and security rules. Per D6, the legacy
fallbacks show a simplified untextured environment mesh in OpenGL, and the
cuboid with a visible notice in software (the imported asset/settings stay intact
so a GPU renderer can use them again).

### 4.6 OpenXR runtime and Quest 3 connectivity

**Feasible for PC VR, medium/high confidence.** OpenXR with
`XR_KHR_vulkan_enable2` is supported by the relevant PC runtimes: Meta's PC
OpenXR runtime, SteamVR on Windows/Linux, and Monado/WiVRn on Linux. Running a
self-built OpenXR app over Link may need "unknown sources" enabled; M0 records
the exact settings on a clean machine. The project will target:

- **Windows:** Meta Horizon Link (wired preferred, Air Link supported) with Meta
  as active OpenXR runtime; Quest 3. SteamVR is secondary.
- **Linux:** WiVRn (recommended, native OpenXR runtime streaming to the Quest 3
  client), ALVR over SteamVR, and SteamVR direct as experimental alternatives.
  Meta Horizon Link is Windows-only and is not a Linux requirement. WiVRn
  registers itself as the active OpenXR runtime only **while a headset is
  connected**, so "no runtime" on Linux usually means "connect the headset
  first", and the error text should say so. WiVRn's README also warns that it is
  not well optimized for NVIDIA GPUs; test both vendors.
- **macOS:** not supported.

GPU support is limited by the runtime as well as by our renderer. Meta publishes
its own list of GPUs supported by Horizon Link. M0 must check the floor cards
(GTX 1660, RX 580) against the current list before the floor is promised on
Windows.

Risks are runtime heterogeneity, Vulkan swapchain differences (e.g. older Mesa
or runtime bugs), AppImage/runtime discovery, and tracking/session edge cases.
These are addressed by capability probes, capability-based fallbacks, runtime
matrix testing, and keeping the OpenXR code behind the helper process.

### 4.7 VR interaction and editing

**Feasible, medium/high confidence; UX risk is real.** 6-DoF tracking, aim/grip
poses, controller actions, and OpenXR haptics are standard. The difficulty is
making creation and property editing intuitive in 3D. The plan uses a small,
consistent tool model: pointer selection, direct grab, axis/plane handles,
snapping, a wrist/radial palette, and a floating property panel with steppers and
sliders rendered into VR textures. VR edits are optimistic previews on the host
but only become authoritative when the main app accepts a command transaction
(and they are undoable). Operate mode is view-only. In Design mode the explicit
**Live preview** toggle lets editors see live DMX lighting while editing (D2).
Per D7, VR locomotion has no virtual wall collision and allows stepping onto the
stage; the runtime guardian/boundary is still respected. Usability tests are a
gate before beta.

### 4.8 Passthrough

**Feasible where the runtime offers it; medium confidence, with clear
fallback.** An earlier revision of this document said that only Windows + Meta
could do this. That was wrong. There are two separate mechanisms:

| Path | Mechanism | Who can use it | Status |
|---|---|---|---|
| **A. Environment blend mode** | Core OpenXR: the runtime lists `XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND`; the app submits frames with that mode and a meaningful alpha channel. | Any user of a runtime that lists it. | WiVRn lists it when the headset reports passthrough support (checked in the v26.9 source, `server/driver/wivrn_hmd.cpp`). Not yet tested by us on hardware. |
| **B. Passthrough layer** | `XR_FB_passthrough`: the app creates a passthrough layer and submits it below its projection layer. | On Meta Horizon Link, **developers only**: a developer account signed in on the PC app and the headset, plus *Settings → Beta → Developer Runtime Features* and *Passthrough over Meta Quest Link*. | Documented by Meta. The document describes USB-C and recommends at least 2 Gbps for color passthrough; it does not say whether Air Link works. |

Consequences:

- Path A is simpler, uses no vendor extension, and should be implemented first.
- On Windows, passthrough cannot be advertised as an end-user feature as long as
  Meta keeps it developer-only. The disabled-state text has to say so.
- SteamVR and ALVR are unverified. The same probe decides; no special casing.
- Known WiVRn risk: with H.264 or 8-bit HEVC streaming, dark opaque areas can
  become partly transparent in passthrough
  ([WiVRn/WiVRn#1082](https://github.com/WiVRn/WiVRn/issues/1082)). A lighting
  preview is mostly dark, so this matters here. Test it in M0 and document the
  codec setting if needed.

The product behavior is therefore: probe extensions and blend modes; if
available, enable the slider (0% = fully virtual, 100% = virtual rig/lights over
the passthrough view, with the virtual environment backdrop fading out as the
slider rises); if unavailable, disable the control with a concrete reason. An
external camera pseudo-passthrough is explicitly not part of v1.

Per D1, **path A (standard `ALPHA_BLEND`, used by WiVRn) is built first**. Path B
(`XR_FB_passthrough`) stays behind the same interface and is decided at Gate 0.
Because local testing covers only Linux/Quest 3/WiVRn (D4), a Gate-0 decision to
keep path B means implementing it behind the capability probe and deferring
Windows/Meta acceptance to the requester's later test; it is not advertised as
supported beforehand.

### 4.9 Running alongside the normal app and graceful fallback

**Feasible, high confidence.** An in-process OpenXR thread/window can take down
the application if a runtime crashes or blocks, and can destabilize the Qt
event loop. A separate `qlcplus-vr-host` process gives isolation:

- Main app remains the authority for document data, edits, undo, and saving.
- Host gets immutable scene snapshots/assets and streams live state; it never
  links `qlcplusui`/Widgets and cannot mutate the project directly.
- Startup timeout, heartbeat, bounded queues, latest-wins live updates, crash
  detection, kill/cleanup, and a simple state machine guarantee the 3D tab and
  rest of QLC+ stay usable.
- Disabling VR means no process launch and no OpenXR call. Unsupported builds
  show no launch action (or a disabled explanation).

### 4.10 Cross-platform compatibility

| Platform / build | Normal QLC+ 4 | VR mode | Renderer | Quest 3 connection | Passthrough |
|---|---|---|---|---|---|
| Windows 10/11 x64, Qt 6 | Yes | **Supported** | Vulkan v2; legacy OpenGL/software fallback | Meta Horizon Link (wired/Air Link) with Meta OpenXR runtime; SteamVR optional | Path B on the Meta runtime, developer accounts only; capability-gated, slider default 0 |
| Linux x86_64, Qt 6 | Yes | **Supported** | Vulkan v2; legacy fallback | WiVRn/Monado recommended; ALVR/SteamVR experimental | WiVRn through `ALPHA_BLEND` (path A), to be confirmed on hardware in M0; other runtimes by probe, disabled with reason if absent |
| macOS, Qt 6 | Yes | **Not supported** | Existing renderer unchanged | None | Disabled |
| Qt 5 builds (all OS) | Yes | **Not supported** | Existing software/OpenGL 3.3 behavior | None | Disabled |
| QLC+ 5 (`qmlui/`) | Unchanged | Out of scope | N/A | N/A | N/A |

Platform integration requirements include: install/bundle the VR helper and
OpenXR loader in Windows NSIS and Linux packages/AppImage; architecture checks;
runtime discovery diagnostics; GPU driver checks; and CI build/test coverage that
does not require a headset. The Qt 6 requirement is consistent with existing CI
and the current GPU 3D code; Qt 5 users keep the current experience.

**Test policy (D4):** local live hardware is an RTX 4090 PC with Quest 3 on
Linux. Linux/WiVRn, RT-HW rendering, and local packaging are validated directly
here. Windows/Meta Link, the Meta developer-account setup, RX 580/GTX 1660-class
floor GPUs, and any additional hardware are implemented and tested as far as CI
and software tests allow, with scripts/checklists prepared for the requester to
validate later. Support labels and gates distinguish **locally verified**,
**requester-verified**, and **not yet verified**.

**AppImage note:** the OpenXR loader loads the runtime's shared library into the
host process. An AppImage that puts its own `libstdc++` or other bundled
libraries on `LD_LIBRARY_PATH` can break that library, or the Vulkan driver. The
host must be tested from the AppImage specifically, not only from a local build.

---

## 5. Options considered

| Option | Pros | Why not chosen as the primary route |
|---|---|---|
| Extend the OpenGL 3.3 renderer and add OpenXR GL | Reuses existing shader/context work; lowest initial cost | OpenGL cannot provide hardware ray queries; limited lighting/compute flexibility; hard to meet modern performance/quality goals. Could remain only as fallback. |
| Use Qt Quick 3D XR in QLC+ 4 | OpenXR/controller integration and model loading are provided; proven Quest 3 PC VR on Windows | It is a QML scene stack distinct from the Qt Widgets app and current renderer; not a drop-in for the ray-tracing/PBR/lighting requirements; introduces a second UI/render architecture and Qt version coupling. Rejected for the primary engine. |
| In-process OpenXR inside QLC+ | Fewer processes/messages | A runtime/GPU crash can kill the main app; main-thread stalls are hard to contain; violates the isolation requirement. |
| D3D12 on Windows + Vulkan on Linux | Native Windows API, DXR, strong Meta support | Two graphics backends doubles the highest-risk code. OpenXR's Meta runtime on Windows supports `XR_KHR_vulkan_enable2`; Vulkan-only is the smaller cross-platform surface. Revisit later behind the RHI. |
| Native standalone Quest app | Best passthrough/latency/portability for the headset | Requires an Android port of the Qt Widgets app and cannot run alongside desktop QLC+, contrary to the stated scope. |
| CPU/software ray tracing | No GPU RT requirement | Not viable for stereo VR at 72–90 Hz; useful only as a correctness reference/tests. |

---

## 6. Principal risks and de-risking gates

| Risk | Likelihood / impact | Mitigation / gate |
|---|---|---|
| Mainstream GPU cannot sustain hybrid RT at 72 Hz | High / High | Tiered renderer and measured budgets; Raster/RT-Reduced fallbacks; Milestone 0 benchmark gate before promising quality tiers. |
| OpenXR runtime differences (Meta, WiVRn, SteamVR) cause startup/swapchain failure | Medium / High | Capability probes; single Vulkan binding with runtime checks; helper isolation; local Linux/WiVRn proof in M0; Windows/Meta proof deferred to requester validation; runtime matrix with verified/pending labels. |
| Windows/Meta and floor-GPU behavior cannot be validated on local hardware (D4) | High / Medium | Implement all specified paths behind probes; test local Linux/RTX 4090/Quest 3 thoroughly; prepare scripts and checklists for the requester; never advertise deferred targets as verified until tests are recorded. |
| Passthrough unavailable to ordinary Windows users because Meta keeps it developer-only | High / Medium | Implement the standard blend-mode path first; explicit capability check, disabled UI with guidance, default 0, no failure path to main app; no end-user passthrough claim on Windows. |
| Video compression corrupts alpha, so dark areas turn transparent | Medium / Medium | M0 hardware test on WiVRn with each codec; document the required codec or disable passthrough for affected setups. |
| A Vulkan driver crash in the **normal** 3D view takes down QLC+ (this renderer runs in-process, unlike VR) | Medium / High | Crash guard: record "Vulkan starting" before init and clear it after the first good frames; if it is still set at next launch, `Auto` skips Vulkan (architecture, section 7.5). |
| Planned dependencies do not build with the MinGW toolchain used by Windows CI | Medium / Medium | Build the OpenXR loader and other libraries with MinGW in M0, before any code depends on them. |
| VR interaction is confusing or uncomfortable | Medium / High | Simple tool model, comfort defaults, wrist/radial menus, property steppers, usability tests at M6 gate. |
| "All fixture edge cases" expands indefinitely | Medium / Medium | Written semantics contract + test matrix + explicit unsupported fallback; fixtures library regression suite. |
| Renderer rewrite causes visual/perf regressions in normal 3D | Medium / Medium | Keep legacy renderers behind settings; parity/golden tests; migrate normal view at M2 with Auto fallback. |
| Host crash/hang affects main app | Low / High | Separate process, supervisor, timeouts, kill/cleanup, kill-during-edit tests. |
| Imported environment assets are huge, malformed, or non-portable | Medium / Medium | Limits, sanitization, worker-thread import, embedding + hashes, fuzzed parser, fallback cuboid. |
| Schedule/scope creep toward full VR app | Medium / High | Non-goals, Design-only editing, milestone gates, opt-in feature flag, no control-surface work. |
| Coordinate/handedness mismatch causes incorrect beams/VR placement | Medium / Medium | One conversion module (`QLC z-up` ↔ Vulkan/OpenXR), reference transform tests, visual calibration tools. |
| macOS/Qt 5 regression | Low / Medium | Explicit CMake gating; CI builds those targets without new dependencies; no shared ABI changes required by non-VR builds. |

### 6.1 Go/no-go checkpoints

- **Gate 0 (end of M0):** sidecar OpenXR tracking/stereo works on Quest 3 with
  the local Linux runtime (WiVRn), and the Windows/Meta probe/build path is
  prepared for the requester's later validation (D4); measured Vulkan/RT frame
  budgets on the local RTX 4090 are credible and floor-card benchmark scripts
  are ready with the floor numbers explicitly marked deferred; kill-isolation
  works. If Windows/Meta or floor hardware cannot be tested yet, those items
  remain open **deferred validation** items, not blockers to starting
  implementation.
- **Gate 1 (end of M1):** core solver/collision tests and compatibility fixtures
  pass; normal 3D Preview has no functional regression.
- **Gate 2 (end of M2):** engine v2 renders normal 3D with PBR/cached geometry
  and meets normal-view performance; Auto fallback to existing renderers works.
- **Gate 3 (end of M3):** RT tiers meet budget on their declared hardware in the
  offscreen stereo benchmark, or the tier is not advertised; locally, RT-HW is
  measured on the RTX 4090 and Raster meets the local floor over the reference
  scenes. Mainstream-floor hardware acceptance is recorded when the requester
  validates it later; unverified floor claims stay labeled pending. Gate 5
  repeats the measurement in the headset.
- **Gate 4 (end of M4):** environment import/dimension/persistence round-trip and
  collision integration pass.
- **Gate 5 (end of M5):** host lifecycle, IPC, and OpenXR session recovery pass
  soak/kill tests.
- **Gate 6 (end of M6):** users can create/edit trusses and fixtures in VR and
  recover with undo; operate-mode lock works.
- **Gate 7 (end of M7):** standard path A passthrough works on local WiVRn or its
  limitation is documented, and unsupported runtimes degrade cleanly. Path B
  (Windows/Meta) is included only if Gate 0 kept it in scope; its acceptance is
  recorded from the requester's Windows/Meta test, otherwise it is disabled by
  probe and not advertised.
- **Gate 8 (end of M8):** packaging/CI/QA complete; feature remains off by
  default and opt-in; requester validation for deferred Windows/Meta and
  floor-GPU targets is recorded before those targets are labeled tested.

---

## 7. Feasibility conclusion

The feature is worth pursuing and is technically achievable on PC VR, but only
with explicit engineering discipline:

- **Commit to the new engine and core extraction.** Trying to bolt ray tracing
  and an imported environment onto the current OpenGL/UI model would produce a
  fragile result and miss the performance goal.
- **Treat mainstream GPU support and hardware raytracing as separate claims.**
  Ship a solid raster/RT-reduced VR floor and make RT-HW quality adaptive and
  honest about hardware.
- **Let the runtime decide about passthrough.** Build the standard blend mode
  path first (WiVRn on Linux); decide on Meta Link passthrough at Gate 0, treat
  it as a developer-only extra if kept, and disable the control clearly
  everywhere else.
- **Keep VR isolated and optional.** Sidecar process, explicit opt-in, 3D-view
  scope, and immutable snapshots are the safety mechanisms that make "never
  crash the main app when possible" credible.
- **Define fixture correctness as a testable contract.** The edge-case matrix
  and solver tests are part of the product, not follow-up work.

The next document defines the target architecture and interfaces that implement
these decisions; the delivery plan breaks them into gated milestones and
commit-sized work packages.
