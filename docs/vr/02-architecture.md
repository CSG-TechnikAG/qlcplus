# QLC+ 4 VR Mode — Target Architecture

Status: architecture with decisions D1–D7 applied. Date: 2026-12-23<br>
Target: QLC+ 4 Qt Widgets UI (`ui/`), Qt 6 for VR, Windows and Linux  
Related documents: [Baseline and feasibility](01-baseline-and-feasibility.md) · [Delivery plan](03-delivery-plan.md) · [Open points](04-open-points.md) · [Index](README.md)

This document defines the system that should be built. It is written to be
implementable in reviewable steps and to keep VR strictly optional and isolated
from the main application.

---

## 1. Architecture principles

1. **The main application remains the source of truth.** Only the QLC+ GUI
   process owns `Doc`, fixtures, monitor properties, project XML, and undo. The
   VR host is a supervised renderer/interaction client.
2. **VR is a sidecar process.** OpenXR and the VR renderer never run inside the
   QLC+ process. A host crash, hang, headset disconnect, or missing runtime can
   only stop VR.
3. **One scene/light/collision core, multiple frontends.** Normal 3D Preview,
   the VR host, tests, and any future backend consume the same immutable scene
   snapshot, fixture light solver, and collision data.
4. **Two renderer generations coexist.** The new Vulkan engine is the primary
   path on Qt 6; the existing OpenGL and software renderers stay as fallbacks
   while the migration completes and afterwards.
5. **Explicit capability tiers, not silent degradation.** Ray tracing, VR, and
   passthrough report what is actually available. UI controls are enabled or
   disabled with a reason.
6. **Edits are transactions.** Desktop and VR edits go through the same
   validated command layer with revisions and undo; rendering never mutates
   project data directly.
7. **One coordinate and unit definition.** All new components use metres and a
   single conversion module between QLC+ world coordinates and Vulkan/OpenXR
   coordinates.
8. **Feature is opt-in.** VR is off by default, absent from non-supporting
   builds, and only launches when the user explicitly starts it from 3D Preview.

---

## 2. Component map

```text
                       QLC+ main process (Qt Widgets, ui/src)
 ┌──────────────────────────────────────────────────────────────────────┐
 │  App / Doc / MonitorProperties / Fixture definitions                 │
 │        │                                                             │
 │  Preview3D page (toolbar, panels, settings, VR status/controls)      │
 │        │                                                             │
 │  Preview3D core  (QtCore + QtGui value types, no Widgets)           │
 │   • scene model + IDs + revisions    • fixture light solver          │
 │   • edit command/undo controller     • environment model/import      │
 │   • CPU BVH collision                • Preview3D XML schema          │
 │   • scene/live snapshot serialization                                │
 │        │                               │                             │
 │        │ legacy backends               │ new Vulkan backend          │
 │        ▼                               ▼ (offscreen → widget image)  │
 │  Software / OpenGL 3.3          Preview3DView (normal 3D)            │
 │                                        │                             │
 │  VR client/controller (settings, state machine, host supervisor)     │
 └────────────────────────────────────────┬─────────────────────────────┘
                                          │ local IPC (versioned CBOR/binary)
                                          ▼
                       VR host process (ui/vrhost, QtCore/QtGui, no Widgets)
 ┌──────────────────────────────────────────────────────────────────────┐
 │  IPC thread / scene store / asset cache / UI texture builder         │
 │        │  double-buffered snapshots, live DMX stream, edit requests  │
 │        ▼                                                             │
 │  Render/interaction thread                                           │
 │   • OpenXR session, actions, tracking, haptics, passthrough          │
 │   • Vulkan engine v2 + hybrid RT lighting + collision/TLAS           │
 │   • stereo swapchains, VR UI layer, manipulation state machine       │
 └──────────────────────────────────────────────────────────────────────┘
```

### 2.1 Proposed source layout

All code is QLC+ 4 code under `ui/`; `qmlui/` is not touched.

```text
ui/src/preview3d/core/        # qlcpluspreview3dcore: QtCore + QtGui value types, C++17
    scene/                    # Preview3DScene, ids, revisions, snapshots
    lighting/                 # FixtureDescriptor, LightEmitter, solver, strobe/time
    collision/                # mesh sources, CPU BVH, ray queries, shapes
    environment/              # glTF/OBJ import, normalization, asset metadata
    commands/                 # edit transactions + undo/redo stack
    protocol/                 # IPC message types, framing, snapshot encoding
    persistence/              # Preview3D XML schema: v1 compatibility + v2
ui/src/preview3d/render/      # qlcpluspreview3drender (Qt6/C++17/Vulkan)
    device/                   # Vulkan instance/device/queues, shader cache
    scene/                    # GPU geometry, BLAS/TLAS, materials, LODs
    lighting/                 # clusters, direct light, RT shadow/AO/reflection, ambient
    volumetric/               # beams, haze/smoke, temporal filtering
    post/                     # HDR, TAA/denoise/upscale, tone map, alpha output
    viewport/                 # offscreen normal-view target + readback
    vr/                       # stereo render targets, OpenXR interop helpers
ui/src/preview3d/vr/          # main-app VR settings, host supervisor, status UI
ui/vrhost/                    # qlcplus-vr-host executable (QtCore/QtGui, no Widgets)
    ipc/                      # host-side IPC thread (connects to the main app)
    xr/                       # OpenXR instance/session/actions/spaces/composition
    interaction/              # controller tools, gizmos, VR UI, edit gestures
    ui/                       # VR panel painter → textures, hit testing
ui/test/preview3d/            # core, solver, round-trip, protocol tests
ui/test/vr/                   # host lifecycle, mock runtime/protocol tests
```

External dependencies are kept narrow and license-reviewed:

| Dependency | License | Use |
|---|---|---|
| OpenXR SDK headers + loader | Apache-2.0 | OpenXR API and runtime-independent loader. Bundled for Windows/Linux builds when VR is built. |
| Vulkan headers/loader | Apache-2.0 / system loader | Rendering; loader is shipped by GPU drivers/runtime; headers are build-time. |
| `cgltf` | MIT | glTF 2.0 / GLB parsing. |
| `tinyobjloader` | MIT | OBJ/MTL parsing. |
| `meshoptimizer` | MIT | Vertex optimization, LOD generation, optional spatial sorting for collision. |
| `glslang` (build-time) or checked-in verified SPIR-V | BSD-3-Clause | Compile GLSL to SPIR-V without requiring an end-user shader compiler. |

No new dependency is required for Qt 5 or macOS builds that do not enable VR.

"QtCore + QtGui value types" means the core may use `QVector3D`, `QQuaternion`,
`QColor`, and `QImage`, which live in QtGui. It must not use Widgets, `Doc`,
`StageGeometry::instance()`, timers, or anything that needs a running
`QGuiApplication`.

Build rules:

- `QLC_BUILD_PREVIEW3D_CORE` is always on for Qt 6. `QLC_BUILD_VULKAN` and
  `QLC_BUILD_VR` are options that are ignored (with a status message) on Qt 5
  and macOS. `QLC_BUILD_VR` requires `QLC_BUILD_VULKAN`.
- The existing adapters keep compiling without the core on Qt 5. If maintaining
  both paths becomes costly, build the core for Qt 5 too; it needs only C++17.
- Windows CI uses MinGW. All libraries must be built from pinned sources with
  the same toolchain, or used through a C interface (the OpenXR and Vulkan
  loaders).
- Qt must be built with Vulkan support for the Qt helper classes
  (`QVulkanInstance`). Check `QT_CONFIG(vulkan)` at configure time.

---

## 3. Key decisions (ADRs)

| ID | Decision | Rationale / consequence |
|---|---|---|
| ADR-1 | **Use a separate VR host executable**, not an in-process thread. | Crash/fault isolation, clean fallback, host can use its own QtCore/QtGui/Vulkan/OpenXR lifecycle. Cost: IPC and scene replication. |
| ADR-2 | **New Vulkan renderer for Qt 6 Windows/Linux**; legacy OpenGL/software stay as fallbacks. | One cross-platform API with compute/ray queries; avoids two new backends. Normal view is a consumer, not the only target. |
| ADR-3 | **Extract a Widgets-free Preview3D core** (QtCore + QtGui value types) and make UI models adapters. | Shared solver/collision/persistence across normal view, host, and tests. Host never links `qlcplusui` or `Doc`. |
| ADR-4 | **One triangle/collision source** feeds CPU BVH (picking, previews, tests), GPU BLAS/TLAS (RT tiers), and shadow-map rendering (Raster tier). | Prevents visual/collision drift and duplicated geometry logic. |
| ADR-5 | **Hybrid RT with explicit RT-HW / RT-Reduced / Raster tiers** and Auto selection. | Meets the mainstream GPU floor without lying about hardware capabilities. |
| ADR-6 | **glTF 2.0/GLB + OBJ import, embed by default**, base cuboid + stage remain fallback. | Portable projects, common authoring formats, guaranteed fallback. |
| ADR-7 | **Command transactions and revisions** with scoped 3D undo; VR hosts only propose edits. | No lost updates, undoable VR edits, single authority for project state. |
| ADR-8 | **OpenXR only, PC VR only, Quest 3 first**, with runtime capability probes. | Avoids vendor/proprietary VR APIs and native Android port. |
| ADR-9 | **Passthrough behind runtime capability detection**: standard `ALPHA_BLEND` environment blend mode first, `XR_FB_passthrough` second, disabled UI otherwise. | The standard path covers WiVRn without vendor code. The Meta path works only for developer accounts over Link. |
| ADR-10 | **VR UI is rendered by the host using Qt-painted textures + host hit testing**, not Qt Widgets. | No GUI toolkit mismatch; readable text/steppers/sliders without embedding a full QML app. |
| ADR-11 | **The Raster tier must not need any ray tracing extension.** | The mainstream floor cards have no ray tracing hardware. Anything that only works with a TLAS is an enhancement, never a requirement. |
| ADR-12 | **Design-mode live lighting is an explicit `Live preview` toggle, default off** (D2). | Live values can be viewed while editing remains enabled, without changing `Doc::mode`; the live stream carries a source flag so Operate and Design-preview data are unambiguous. |
| ADR-13 | **VR movement has no virtual wall collision and allows stepping onto the stage** (D7). | Users can inspect the rig from anywhere; room/stage height transitions are handled, while the runtime guardian is still respected. |
| ADR-14 | **Imported environments degrade by renderer** (D6): OpenGL gets a simplified untextured mesh, software gets the cuboid with a notice. | Preserves the project asset/settings while keeping legacy fallbacks simple and honest about what they display. |

---

## 4. World, coordinate, unit, and time model

### 4.1 Canonical world

- Unit: **metre**, single precision for GPU data, double precision for project
  and solver geometry.
- QLC+ world: `+X` right, `+Y` forward, `+Z` up. The stage deck top is `z = 0`;
  the room floor is `z = -stageHeight` (`StageGeom::Room::minZ()`); ceiling is
  `z = roomHeight` (`maxZ()`).
- The origin `(0, 0)` is a **corner of the stage**, not its center. The stage
  covers `(0,0)..(sx,sy)`, and the room box is offset around it. Code that needs
  "the middle of the room" must compute
  `((minX + maxX) / 2, (minY + maxY) / 2)`.
- The Fixture Monitor stores millimetres with Y pointing down and yaw running the
  other way. Only the UI adapter converts these values; the core sees metres.
- Fixtures, trusses, and emitters are stored in world space with stable IDs.
  The scene snapshot is immutable; revisions identify changes.

### 4.2 Renderer/OpenXR conversion

OpenXR uses a right-handed, Y-up space with `-Z` forward, and the engine adopts
the same convention. Vulkan has no world convention, but its clip space differs
from OpenGL (Y points down, depth runs 0..1), so the projection matrices differ
too. A single module (`CoordinateSystem`) owns the conversion:

```text
QLC world (x, y, z)  ──►  engine space (x, z, -y)
engine space (x, y, z) ──►  QLC world (x, -z, y)
```

- Rotation/quaternion conversion uses the same basis change, not ad-hoc Euler
  conversions. Unit tests cover identity, axes, fixture beam directions, truss
  transforms, and round-trips.
- Qt `QMatrix4x4::lookAt` / Vulkan clip-space depth conventions are isolated in
  the viewport helper; ray-tracing shaders use engine space.
- Render precision: origin rebasing (camera-relative) is not required for normal
  room sizes but coordinates are clamped/validated; huge environment offsets do
  not feed raw large floats into ray queries without a scene-origin offset.

### 4.3 OpenXR spaces and VR origin

- Prefer `XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR` with the optional
  `XR_EXT_local_floor` extension; fall back to `LOCAL` with a configured floor
  offset if unavailable.
- The physical floor maps to the QLC+ room floor (`z = minZ()`), unless the user
  selects a seated/room-scale offset. The stage is above it at `z = 0`.
- On VR start, define a `VrOrigin` transform (QLC world position + yaw) for the
  headset's floor origin: default in front of the stage, aligned with the
  current desktop orbit target/forward direction where possible, then adjustable
  with "Recenter" and the environment alignment tool. The transform is persisted
  as a user preference, not as scene geometry.
- Local-floor room-scale movement is 1:1; artificial locomotion moves the same
  origin (or the user rig) with room-floor/stage-height handling and comfort
  options. Per ADR-13 there is **no virtual wall collision**; moving from the
  room floor onto/off the stage updates the rig floor height to the stage deck.
  Runtime guardian/boundary rules still apply to physical movement.

### 4.4 Time and determinism

- Scene edits carry a `SceneRevision`. Live light state carries a monotonic
  `liveSeq`.
- The solver receives a frame time (`timeSeconds`) plus channel values. Strobe
  phase, color-wheel rotation, gobo shake, prism rotation, and smoke simulation
  derive from deterministic state and the shared time base; the host does not
  guess DMX timing.
- **Shared time base:** `std::chrono::steady_clock` reads one system-wide clock on
  Linux and on Windows. The main app sends its animation epoch as a steady-clock
  value in `welcome`, and again whenever live mode restarts. Both processes then
  compute the same `timeSeconds`. A unit test plus a two-process test must
  confirm this for the toolchains in use.
- The host evaluates the solver at the frame's **predicted display time**, not at
  the time the frame starts rendering. This needs a conversion from `XrTime`
  (`XR_KHR_win32_convert_performance_counter_time` on Windows,
  `XR_KHR_convert_timespec_time` on Linux). If the extension is missing, fall
  back to "now plus one frame".
- **Phase continuity:** today a phase is `time × frequency`, so changing the
  speed makes the phase jump. The solver should keep an accumulated phase per
  effect and reset it only when the effect starts.
- **Smoke:** the simulation moves into the core with a fixed time step and a seed
  derived from the fixture ID. Each process runs its own copy from the same
  inputs. Puffs need to look equivalent, not identical, so particles are not
  sent over IPC.
- Rendering may run at 72/90 Hz while main-app input arrives at 30–60 Hz.
  Interpolation is allowed for visual smoothness (e.g., moving heads) only when
  bounded and documented; emitted light state stays faithful to the latest DMX
  snapshot and the current time.

---

## 5. Preview3D core

### 5.1 Scene model

The core owns serializable, renderer-neutral structures:

| Structure | Contents |
|---|---|
| `Preview3DScene` | `revision`, room/stage bounds, environment descriptor, lighting settings, truss list, truss links, fixture placements, view flags (grid, beam preview, **Design live preview**), ordered assets. |
| `TrussPiece` / `TrussLink` | Existing fields (id, type, profile, length, width, height, bayLength, position, rotation, visible, color, ports/links) plus stable serialization. |
| `FixturePlacement` | Key `(fixtureId, headIndex, linkedIndex)`, name/type/model, position, yaw, pitch, placed flag, gel color, 3D size/model info, optical descriptor reference, optional Stage Geometry pan/tilt calibration. Mirrors monitor x/y/yaw; 3D-only height/pitch extras remain compatible. |
| `EnvironmentDesc` | Mode (`Cuboid`/`Imported`), source metadata, dimensions, offset/yaw relative to the room center, collision flag, embedded/linked flag, asset hash. |
| `LightingSettings` | `ambientLevel` (normalized, documented range), optional ambient color/exposure controls if added later, fog/haze source switches. |
| `FixtureDescriptor` | Neutral optics metadata derived from a QLC+ fixture/mode: type, physical size/lens, head count, channels, presets/capabilities, color wheels, gobo resources, RGB/CMY/additive channel mapping, layout. |
| `FixtureLiveState` | Per-fixture channel value array + timestamp/sequence + source (`Operate` or `Design live preview`). |
| `AssetManifest` | Content-hashed files the scene needs: environment model, its textures, and gobo images. The host only reads files listed here. |
| `VrSettings` (main app/QSettings, not project XML) | enabled flag, quality tier preference, render scale, passthrough blend (default 0), comfort/locomotion options, panel scale, recenter pose. |

The core's `SceneLayout` is the serializable subset the host needs. Live state
is sent separately so an edit snapshot does not contain every DMX channel.

### 5.2 UI model adapters

Existing UI classes stay as adapters so current widgets and tutorials keep
working:

- `TrussScene` keeps panel/persistence behavior and calls the core command
  controller or mirrors core state; the core becomes authoritative for the
  render snapshot.
- `FixtureScene` keeps monitor synchronization and smoke simulation, but its
  fixture optical extraction moves into `FixtureLightSolver` using
  `FixtureDescriptor`. It publishes placements and raw live channel values to
  the core snapshot. In Design mode, live channel values are published only when
  the explicit **Live preview** view toggle is on (D2); Operate mode always
  publishes live values. `Doc::mode` is not changed by the toggle.
- Adapters are the only code that reads `Doc`, `MonitorProperties`, and
  `StageGeometry`. They copy room bounds and per-fixture calibration
  (`panK/panT/tiltK/tiltT` and channel numbers) into the snapshot, because the
  host has none of these objects.
- `Preview3D` builds a `Preview3DScene` from `StageGeometry` + trusses +
  fixtures + environment + lighting settings.
- `Preview3DSceneFrame` either becomes a thin view over the core snapshot or is
  replaced by it; old backends get an adapter.

### 5.3 Fixture light solver

`FixtureLightSolver::solve(const FixtureDescriptor&, const FixturePlacement&,
const FixtureLiveState&, time)` produces zero or more `LightEmitter` records:

- `fixtureId`, `headIndex`, `emitterIndex`, stable emitter ID;
- world origin, forward direction, up/right basis;
- emitter kind: spot, point/bulb, rectangular projector, LED pixel/matrix,
  laser line, effect (derby/scanner), or no-light;
- linear RGB color and intensity (normalized physical-ish units for lighting);
- inner/outer cone angles, rectangular extents, aperture radius, focal/defocus
  spread, gobo texture reference + rotation/scale, barn-door/framing planes;
- shutter state and temporal emission profile (steady, strobe frequency/duty/
  phase, pulse/ramp), prism fan instances, multi-head/pixel grouping;
- self-occlusion mask/body ID, visibility, source fixture model for debug;
- diagnostics: unsupported feature/fallback reason (rate-limited, not per frame).

Design rules:

- No Qt Widgets and no renderer types in solver output; everything is plain data.
- All numeric outputs are finite and clamped (intensity ≥ 0, cone angle > small
  epsilon, no NaN from degenerate physical size).
- Empty/invalid inputs return zero emitters, never throw into the renderer.
- Deterministic time functions make tests reproducible; random/strobe seeds are
  explicit.

### 5.4 Fixture edge-case contract

Every row below is a required semantics decision with unit tests. The "behavior"
column is the contract; where existing `FixtureScene` behavior differs, the
solver implementation is adjusted and a regression test records the decision.
Known differences are listed in the baseline document, section 2.5.

| Domain | Edge case | Required contract |
|---|---|---|
| Intensity | No dimmer channel | Emit at full static/design intensity unless live fixture has an intensity-bearing channel or shutter closed. Fixtures with only color channels use color presence/intensity. |
| Intensity | Dimmer + master + per-head dimmer | Multiply available gates in a documented order (master × fixture dimmer × head dimmer), clamp 0..1; never double-apply the same channel. |
| Intensity | 16-bit dimmer/fine channels | Combine MSB/LSB when definition exposes both; otherwise use MSB; values normalized by channel range, not blindly `/255` for non-8-bit ranges. |
| Intensity | Fixture off / all channels zero / DMX missing | Zero emission, dark lens; no residual beam from previous frame. Design-mode preview uses the documented static preview state. |
| Intensity | Grand master/blackout | Main app computes DMX values; host follows raw values. Ambient/background lighting is not removed by DMX blackout unless the user changes ambient. |
| Shutter | Open/closed, explicit close capability, unknown capability | Closed maps to zero emission. Unknown open/close capabilities fall back to channel name/preset heuristics, then "open" with diagnostic, never closed silently unless name says close. |
| Shutter | Strobe slow/fast, random, pulse, ramp macros | Deterministic emission profile at time `t`; frequency clamped to a documented range; closed half-cycles contribute zero. Randomized patterns use a fixture-stable seed. |
| Strobe + temporal | Temporal accumulation/denoise | Strobe gates are not blurred across half-cycles by history; history is rejected when emission changes discontinuously. No ghost beams after a strobe. |
| Color | RGB / RGBW / RGBA / UV / amber / lime / indigo | Mix per definition mapping; additive channels added in linear color, not gamma space; clamp out-of-gamut to finite linear RGB. |
| Color | CMY and RGB combined or absent | CMY maps to filters/source color per fixture semantics; if RGB also present use fixture head mapping priority (documented, existing behavior preserved unless wrong). No color channels → static gel/default color. |
| Color | Color wheel single, split, multiple wheels | Apply filters in physical order; split slot emits two angular sectors or a blended split consistent with the existing model; rotating wheel uses slot list and phase; empty/short slot lists fall back to rainbow slots with diagnostic. |
| Color | Invalid/unknown capability resource | Ignore invalid color resource and keep previous/base color; diagnostic; never use an uninitialized `QColor`. |
| Optics | Beam angle min/max, zoom, missing physical | Use mode physical values; clamp to [minimum, maximum] with safe defaults; degenerate/absent lens → default beam angle (e.g. 25°) and finite cone. |
| Optics | Focus/frost/iris | Map to spread/defocus and intensity/edge softness; unsupported channels are ignored with diagnostic, not misinterpreted as color. |
| Optics | Gobo static/rotating/shake/open | Project gobo cookie along beam with rotation/scale; open/empty gobo is no cookie; missing image file falls back to no cookie + diagnostic. |
| Optics | Prism on/off/faces/rotation/spread | Emit per-face fan instances around base direction; clamp face count; rotation animates phase; prism with zero spread gets a minimum safe spread. |
| Optics | Framing blades/barn doors | Four half-space cuts applied to rectangular beam/projection; absent channels mean open; impossible aperture clamps to zero emission. |
| Optics | Laser | Thin, nearly non-diverging emitter; safety visualization intensity clamp; multiple emitters/patterns as descriptors allow; missing pattern → single beam. |
| Motion | Pan/tilt coarse/fine, limits, inverted/swapped | Combine coarse/fine, honor limits and inversion/swap metadata; fall back to existing centered mapping; clamp direction. |
| Motion | Mounting yaw/pitch/inversion, moving head calibration | Compose fixture mounting transform with pan/tilt and Stage Geometry calibration exactly once; scanner mirror direction handled as a scanner emitter, not a moving-head body. |
| Multi-head | Multiple heads sharing channels, per-head dimmer/color | Emit one emitter set per head; shared channels apply once; missing per-head data falls back to fixture-level value. |
| Placement | Per-head monitor positions and linked copies | Each monitor item becomes its own placement with the same live channel data. Selecting or moving one copy does not move the others. |
| Multi-head | Pixel/matrix layout, heads > fixture channels | Every pixel/head maps to its channel; missing pixel data clamps to zero/dark, never reads past the array. Limit emitter count with a documented performance cap and diagnostic. |
| Geometry | Unknown fixture type/model | Deterministic generic fixture visual and optical fallback based on channel groups; fixture still renders and illuminates, never null. |
| Geometry | Zero/negative/NaN physical size or missing document | Clamp to safe default dimensions; solver never crashes on null definition/fixture. |
| Geometry | Fixture outside room, inside stage/floor, hidden | Visible placement outside bounds is not silently deleted; collision/clipping still works. Hidden fixture emits nothing and is not pickable. |
| Geometry | Fixture removed/changed/patch/mode changed while live | Snapshot/revision rebuild cancels stale emitters; no dangling ID or old BLAS instance. |
| Self-shadow | Fixture body vs its own beam | Self-instance excluded/masked for own shadow rays; other fixtures/trusses can block; lens origin offset beyond housing surface. |
| Smoke/haze | Hazer/fogger with or without light, multiple smoke machines | Smoke output drives participating medium; light-bearing smoke fixture contributes its own emitter; non-light unit emits none; haze/fog levels never NaN/negative. |
| Effects | Derby/effect/flower/scanner | Multi-beam fan or mirror emitter from deterministic model; unsupported exotic effect falls back to generic moving-beam model with diagnostic. |
| Environment | Transparent/alpha-masked imported materials | Opaque/mask block rays; blend materials do not block by default; double-sided flag respected; zero-thickness walls block from both sides unless configured otherwise. |
| Performance | Hundreds of fixtures / huge pixel matrix | Solver output capped with prioritization (selected/visible/contributing first); diagnostics report capped emitters; no unbounded memory growth. |

The solver test suite uses small synthetic descriptors for each row and real
fixture definitions from `resources/fixtures` covering dimmer, RGB/CMY, moving
head, scanner, strobe, laser, bar/matrix, smoke/hazer, and effect classes.

### 5.5 Edit commands and undo

`Preview3DEditController` is the only mutation entry point for 3D scene edits:

- Command types (initial set): `MoveTruss`, `RotateTruss`, `SetTrussProperties`,
  `AddTruss`, `RemoveTruss`, `LinkTrussPorts`, `UnlinkTruss`, `MoveFixture`,
  `SetFixture3DProperties`, `PlaceFixture`, `RemoveFixture`, `SetEnvironment`,
  `SetLighting`.
- Each command validates against the current scene revision, applies atomically to
  the UI/core models, records an inverse, marks the document modified, and
  increments `SceneRevision`.
- A scoped undo/redo stack (default 100 commands) lives in the 3D Preview
  controller and is exposed by the desktop 3D UI and VR panel. Edits made through
  existing desktop panels must also go through the controller so undo is not
  biased toward VR. Undo history is not persisted.
- Fixture commands capture both `MonitorProperties` changes (x/y/yaw/visible)
  and `Preview3D` extras (z/pitch/visible). If a command cannot be applied
  consistently to both, it fails before mutating and returns a reason.
- `PlaceFixture`: only for an already-patched, renderable fixture that is not
  currently placed (`MonitorProperties::containsFixture()` is false); sets its
  position and orientation and adds it to the monitor. No
  universe/address/definition changes. `RemoveFixture` removes it from the 3D
  view and monitor placement but does not unpatch it from the project.
- `MonitorProperties::removeFixture()` also deletes gel color, name, flags, and
  linked copies. The inverse of `RemoveFixture` therefore stores **all** monitor
  items of the fixture (`fixtureIDList()` / `fixtureItem()`) and restores them.
- **Changes from outside the controller:** the Fixture Monitor, Stage Geometry,
  and fixture patching can all change the same data without a command. The
  adapter turns such changes into a new `SceneRevision` and drops undo entries
  that touch the changed object. Undo must never overwrite an edit it does not
  know about.
- **Drag operations:** today a mouse drag calls `translate()` or `setPosition()`
  for every mouse move. The controller offers `beginGesture()`,
  `updateGesture()`, and `endGesture()`, so a drag gives live feedback but only
  one undo entry.
- In Operate mode, non-view commands are rejected with `operateMode`; the host
  displays a "view only" badge. The Design-mode **Live preview** toggle (D2)
  changes which values are rendered, not the editing rules: Design editing stays
  enabled while preview is on, and Operate editing stays rejected.

---

## 6. Collision system

### 6.1 Collision world contents

The authoritative collision geometry is a list of triangle meshes with transforms:

1. **Room shell and stage** in cuboid mode (floor, four walls, ceiling, stage
   deck and solid thickness), mirroring the existing room/stage bounds.
2. **Imported environment** in imported mode (see section 7). Opaque and
   alpha-masked render triangles are occluders by default; alpha-blended
   triangles are excluded from the collision set. The base room cuboid remains
   the bounds/fallback and is only used for collision if the user explicitly
   enables room clipping or the environment import fails.
3. **Truss pieces**: chords and braces as actual triangle geometry; port/coupler
   connectors included for consistency. Link groups move rigidly.
4. **Fixture bodies/yokes/heads**: procedural meshes from the fixture visual
   model. The emitting lens/head origin is tracked separately; self-occlusion
   is excluded with instance masks and bias.
5. **Optional stage/floor safety geometry** when the imported environment omits
   a floor.

Per D6, the legacy software fallback is the exception: it uses cuboid-only
bounds for its preview and beam display and shows a notice, while the
authoritative collision world above (including the imported environment) applies
to Vulkan, the OpenGL fallback, and VR.

Objects are identified by stable `(type, id, subPart)` keys. Triangles carry a
material/occluder class so ray queries can classify results (surface, glass/
transparent, emissive lens, environment wall, truss, fixture body).

### 6.2 CPU and GPU representations

- **CPU BVH** in core: used by desktop picking, beam footprint previews, tests,
  and fallback calculations. Supports closest-hit, any-hit, and instance masking.
- **GPU acceleration structures**: BLAS for static room/stage/environment and
  shared prototype meshes (truss kind/size, fixture model); TLAS instances for
  each placed object with transform, mask, and custom ID. These exist only on
  devices with `VK_KHR_acceleration_structure` and are used by the RT tiers.
- **Shadow-map path** for the Raster tier: the same meshes and instance
  transforms, drawn into per-emitter depth maps. Beam clipping in this tier uses
  the emitter's depth map per pixel and the CPU BVH for beam length.
- Static geometry (environment, room, stage) uploads once per scene revision.
  Transform-only updates (moving/rotating a truss or fixture) update TLAS
  instance data, not geometry. Geometry edits rebuild only affected BLASes.
  Rebuilds are serialized through a small staging queue so a frame never waits
  for a full scene rebuild when avoidable.
- All representations are built from the same `CollisionMesh` data and are
  checked against a shared intersection test corpus (ray vs triangles, capsules,
  boxes, alpha materials, masks).

### 6.3 Ray queries and bias

- Primary rays for selection use CPU BVH in main app; VR selection and
  manipulation use host CPU or GPU queries with the same scene data.
- Shadow/visibility rays use any-hit queries with:
  - origin offset along surface normal and toward the sampled emitter (normal
    bias + small world bias);
  - emitter instance mask excluding its own fixture body;
  - finite emitter sampling across the aperture for soft shadows;
  - two-sided handling and backface behavior per material class.
- Degenerate/zero-area triangles are skipped; single-sided environment walls
  occlude from both sides by default to avoid light leaks; an explicit
  "one-sided" material option can be added later if needed.
- Beam previews and CPU footprint/aim previews sample the cone/rectangle through
  the same collision world: center + perimeter/edge rays, with surface normal
  and hit object returned. Full per-pixel lighting is handled on the GPU.

### 6.4 Real-time behavior contract

- A live DMX or transform change received in frame N is visible in the host
  scene in the next rendered frame after it is applied (no multi-frame stale
  collision geometry).
- Edit commands are previewed locally in VR immediately (ghost/manipulated
  object) and become authoritative when acknowledged; if rejected, the host
  restores the last authoritative snapshot within one frame after the reply.
- Collision queries never block the main app. Main-app CPU BVH updates are
  coalesced on the GUI thread or a worker and must stay below the stated budget
  for normal scenes.

---

## 7. Renderer v2

### 7.1 Pipeline overview

The new renderer is a Vulkan 1.2/1.3 engine with capabilities detected at
runtime. High-level passes:

1. **Frame preparation:** consume immutable scene snapshot + latest live state;
   advance solver time; update transforms/TLAS instances; solve emitters.
2. **Visibility / G-buffer or forward clustered pass:** PBR metallic-roughness
   materials, per-instance transforms, LOD selection, frustum/occlusion culling.
   Use single-pass multiview where supported, otherwise two eye passes sharing
   static work.
3. **Lighting:** clustered light list (fixture emitters + ambient/environment),
   direct PBR lighting, ray-traced (or fallback) shadows/visibility, AO,
   specular reflections, limited diffuse bounce, ambient term.
4. **Volumetrics:** beam volumes/haze/smoke with depth-aware scattering and
   occlusion; gobo/color cookies; temporal filtering separate from strobe
   discontinuities.
5. **Post:** temporal AA/upscaling, denoise (RT effects), bloom/haze glow, tone
   mapping, exposure/color management (linear lighting → sRGB output). Alpha
   channel preserved when passthrough needs it.
6. **Output:** offscreen image for normal view (async readback/composite) or
   OpenXR color(+optional depth) swapchain images for VR.

Performance features required from the start: cached static GPU resources,
instancing, shared mesh/LOD library, GPU timing queries, adaptive resolution,
ray/light budgets by quality tier, no per-frame CPU mesh rebuild for unchanged
objects, and bounded CPU→GPU uploads. Debug overlays (collision wireframe, ray
counts, tier selection, frame times) are available via diagnostics and a test
setting, not shown by default.

### 7.2 Lighting model and ambient

- **PBR surfaces:** albedo, metallic, roughness, normal/emissive maps from
  imported environment or generated materials for scene primitives (floor,
  stage, trusses, fixtures, walls). Energy-conserving direct lighting with
  linear color space.
- **Fixture emitters:** each solver emitter contributes analytic/clustered direct
  illumination with cone/rect support, gobo cookies, aperture size, color, and
  emission profile. Only emitters that affect the view are sampled; a
  contribution-prioritized active list caps expensive shadowed lights.
- **Ambient light:** project-controlled level independent of DMX. The ambient
  contribution combines a base environment/hemisphere term, ambient occlusion,
  and the limited bounce component; zero ambient leaves only fixture/emissive
  lighting. Changing the slider updates the image live in normal view and VR and
  is persisted (`Lighting Ambient`). Exact numeric mapping/default chosen in M2
  after visual parity calibration; the contract is 0 = off, monotonic increase,
  finite, no rebake required.
- **No path tracing:** no caustics, no multi-bounce spectral transport, no exact
  refraction. Reflective/glossy surfaces use ray-traced reflection with
  roughness-aware filtering or fallback approximations.

### 7.3 Hybrid RT tiers

| Tier | Detection | RT effects | Fallback behavior |
|---|---|---|---|
| **RT-HW** | `VK_KHR_acceleration_structure` + `VK_KHR_ray_query` features **and** a passing micro-benchmark (the extensions alone do not prove hardware support; RADV can emulate them) | Full design ray budget: per-emitter shadow rays (prioritized active lights), half-res AO, roughness-scaled reflections, optional one-bounce diffuse sample; temporal accumulation + spatiotemporal denoise | Steps down automatically if frame time exceeds budget for a sustained window. |
| **RT-Reduced** | Ray query available but the benchmark misses the RT-HW budget, or a compute-BVH path if M0 proves it | Reduced ray count/resolution, shorter history, smaller active light set, reflections optional | Steps down to Raster. |
| **Raster** | Always available on Vulkan devices meeting engine baseline; needs no ray tracing extension | Cached/clustered shadow maps (per active light or directional fallback), SSAO-style AO, screen-space/reflection probes or low-cost fallback, same PBR/volumetrics/collision scene | Normal 3D fallback; VR remains interactive on mainstream floor. |

Acceleration structures and ray-query shaders are shared between RT-HW and
RT-Reduced. Raster is not a separate scene implementation; it consumes the same
snapshot, materials, emitters, and collision world, with ray-traced visibility
replaced by shadow maps/screen-space effects. Auto selection uses hardware
probe + measured times; manual override exists for diagnostics.

Sampling and denoising rules:

- Emitter area and cone sampling are importance-sampled; gobo/color attributes
  evaluated for shadow rays where the color/gobo affects visibility or surface
  lighting.
- Temporal history is reprojected with per-eye camera motion + object motion
  vectors, rejected on disocclusion, selection changes, scene revision changes,
  and emission discontinuities (strobe).
- Each eye keeps independent history and jitter; no cross-eye temporal reuse
  that can cause stereo artifacts.
- Denoisers are deterministic for fixed seed/time in tests to allow tolerance
  based image comparisons.

### 7.4 Volumetric beams and collision

- Beam rendering uses the collision world for clipping and scattering:
  surfaces stop beams (CPU footprint + GPU per-pixel visibility); trusses and
  fixtures cast visible shadows inside haze; imported walls cut beams at actual
  geometry; transparent materials let light pass according to material class.
- Beam geometry/cookies use solver emitter parameters (cone/rect, gobo,
  barn doors, prism fan), not the old single-length cones.
- Haze/smoke density comes from `FixtureScene`/core smoke data (or a simplified
  deterministic medium when no smoke fixtures exist). Volumetric integration
  is temporal but must not trail rapidly moving beams; history rejection uses
  emitter/transform changes.
- Normal 3D previews and VR use the same beam clipping; the legacy renderer may
  keep approximate beams during migration, clearly labeled as fallback.

### 7.5 Normal 3D view integration and compatibility

- Add a Vulkan backend to the renderer factory; `Auto` preference on Qt 6:
  Vulkan → OpenGL → Software, with fallback reasons shown in diagnostics.
  Existing explicit OpenGL/Software selections and settings remain valid.
- `Preview3DView` continues to be a QWidget painted with `QPainter`. Vulkan
  renders to an offscreen target, copies via a small ring of staging buffers
  asynchronously, and presents an image; if Vulkan init/frame/present fails,
  the view falls back without changing the widget hierarchy.
- Event-driven rendering stays: render on scene/camera changes and while live
  or smoke animation is active; rate-limit or adaptive-scale normal-view
  rendering so it does not starve the UI or VR host. No full 60+ Hz CPU-heavy
  readback when nothing changes.
- The existing renderer-selection tests are extended with Vulkan capability,
  forced fallback, and deterministic image tests; legacy paths remain tested.
- **Settings compatibility:** the stored renderer value `gpu` means OpenGL today,
  and `opengl` is accepted as an alias. Add a new `vulkan` value and keep `gpu`
  meaning OpenGL, so existing explicit choices do not change. `Auto` is the
  default and picks up Vulkan by itself. An older QLC+ version reads the unknown
  value `vulkan` as `Auto`, which is safe.
- **Crash guard:** this renderer runs inside the main process, so the VR
  isolation argument does not cover it. Write a "Vulkan starting" marker to
  `QSettings` (and `sync()` it) before creating the instance, and clear it after
  a number of good frames. If the marker is still set at the next launch, `Auto`
  skips Vulkan once per driver version and the status strip explains why. Extend
  `QLC_PREVIEW3D_DISABLE_GPU` to cover Vulkan as well.
- **GPU sharing:** while VR runs, two processes render on the same GPU. The
  desktop 3D view drops to a low frame rate (default 15 fps, configurable) unless
  the user is dragging something in it.

### 7.6 Performance budgets

Initial budgets to validate in M0 and enforce in M2/M3. They are engineering
targets, not hardware guarantees; budgets are measured with the representative
test scenes and reported in diagnostics.

| Area | Target |
|---|---|
| VR frame deadline | 72 Hz = 13.9 ms, 90 Hz = 11.1 ms total. Target render-thread CPU + GPU work ≤ 80% of deadline at chosen tier/scale to leave runtime/compositor headroom. |
| VR CPU | Render thread ≤ 2.5 ms; IPC/main-app overhead ≤ 1 ms; no main-app blocking. |
| VR GPU | RT-HW: target ≤ 9 ms at 72 Hz on RTX 3060-class at tuned scale; Raster: target ≤ 10 ms at 72 Hz on GTX 1660-class at reduced render scale (validate with M0). |
| Dynamic resolution | 50–150% render scale (runtime cap), adaptive step-down within 1–2 seconds of sustained over-budget; never upscale past declared tier limit silently. |
| Ray budget | Half-res AO/reflections, prioritized active shadowed emitters (initial cap 8, configurable), temporal accumulation; exact counts tuned by benchmark. |
| Normal 3D | At least 30 fps interactive at 1080p on mainstream GPU; camera drag/edit feedback ≤ 50 ms; live rendering adaptive; no UI freeze while GPU busy. |
| Edit propagation | Host-local manipulation visually immediate; desktop↔VR authoritative round trip target ≤ 100 ms typical; live DMX to host light update ≤ 2 frames at stream rate. |
| Startup/shutdown | Host ready ≤ 10 s after launch on a warm runtime/asset cache; stop/kill cleanup ≤ 3 s. |
| Memory | Default scene + 250k-triangle environment within 2.5 GB VRAM target; host RAM bounded; asset import limits enforced (section 7.7). |

---

## 8. Environment import and persistence

### 8.1 Supported model

Exactly one environment model per project, replacing the visible/collision room
shell when imported. The base room cuboid (from `StageGeometry`) and the stage
remain present as bounds, stage deck, and fallback.

Per D6/ADR-14, the legacy renderers remain reduced-capability fallbacks:
- **OpenGL fallback:** shows the imported environment as a simplified untextured
  mesh using the imported geometry/bounds (no PBR textures).
- **Software fallback:** shows the cuboid and a visible notice that the imported
  environment needs a GPU renderer; its preview uses cuboid-only bounds and it
  does not claim to render the imported room. The imported asset, dimensions,
  and settings remain saved in the project and are used again when a GPU
  renderer is selected.

Supported formats in v1:

- **glTF 2.0** (`.gltf` + external `.bin`/images) and **GLB** (`.glb`):
  metallic-roughness PBR, core transforms, alpha modes, double-sided, embedded
  or external images, texture transforms. Core glTF features first; Draco/KTX2
  mesh/texture compression are rejected with a clear conversion message unless
  added in a later milestone.
- **OBJ/MTL** (`.obj` + `.mtl` + referenced textures): geometry, normals/UVs,
  basic diffuse texture/color, opacity basics. No curve/surface primitives;
  convert to mesh first.

FBX, DAE, STEP, Revit, and scene files with multiple selectable rooms are out of
scope. Other formats can be exported to glTF/GLB (preferred) or OBJ.

### 8.2 Dimensions, anchor, and alignment

- User enters **Width (X) × Depth (Y) × Height (Z)** in metres. The source
  model's oriented bounding box is fitted into those dimensions; default is
  uniform scale with aspect-ratio lock, with an explicit unlock for non-uniform
  scaling. Source units/up-axis are normalized by the importer (glTF is metres,
  Y-up; OBJ uses a unit selector/default).
- Anchor: bottom-center of the source bounding box maps to
  `(roomCenterX + OffsetX, roomCenterY + OffsetY, roomFloorZ + OffsetZ)` with
  yaw. Offsets are relative to the **room center** because the world origin is a
  stage corner; the normal workflow is therefore X=0, Y=0, Z=0, yaw aligned to
  the room. If the user later resizes the StageGeometry room, the model moves
  with its center. "Fit to cuboid" sets dimensions to
  the StageGeometry room and centers X/Y; "Reset" returns to cuboid mode.
- The UI shows source bounds, resulting bounds, triangle count, materials, and
  asset size. Import is previewed before replacing the active environment; a
  failed import leaves the previous environment/cuboid untouched.
- Stage geometry remains separate and can sit inside the imported environment;
  if the imported model lacks a floor, the stage deck and a configurable virtual
  floor remain collision surfaces.

### 8.3 Import pipeline, limits, and safety

1. Parse on a worker thread (progress/cancel) with size/depth limits; reject
   malformed/cyclic graphs, out-of-range indices, NaN vertices, excessive
   nodes/textures/materials, and unsupported extensions with actionable errors.
2. Merge static node transforms, validate/degenerate-triangle removal, generate
   missing normals/tangents where sensible, normalize units/axes, apply requested
   dimensions/alignment.
3. Generate vertex-optimized/quantized-friendly render meshes and LODs
   (`meshoptimizer`); build the collision mesh from opaque/masked triangles using
   the same source (no visually diverging proxy unless an explicit simple
   collision option is selected). Compute bounds, material table, texture
   references, and a stable content hash.
4. Limits (defaults; tuned in M4): ≤ 2,000,000 source triangles, ≤ 512 MB
   embedded asset payload, ≤ 4096 px texture edge, bounded node/material count.
   Warn above 250k triangles; large imports still produce LODs and can be
   rejected on low-memory systems rather than crashing.
5. Reject external references (`.bin`, images, `.mtl`) that are absolute, use a
   URL scheme, or leave the model's own folder.
6. Decode images through Qt image plugins with dimension/pixel caps; never
   execute scripts/extensions from asset files. Asset extraction paths are
   content-addressed and confined to the session cache.

### 8.4 Persistence

- `Preview3D` XML gains a schema version and new optional children; old project
  files load with defaults and older QLC+ versions safely skip unknown elements.
- Environment default storage is **embedded** in the `.qxw` (compressed base64
  payload with name, original dimensions, hash, and metadata) so moving the
  project keeps the room. A `.gltf` or `.obj` with side files is packed into a
  single GLB or archive first, so there is one asset and one hash. Base64 adds
  about a third to the size, and QLC+ also writes autosaves; warn above 50 MB
  and suggest the linked option. An "Link external file" option stores a relative path
  and hash; missing/changed linked files show a broken-asset state and fall back
  to cuboid without losing the scene.
- Example shape (names finalized in the XML implementation task):

```xml
<Preview3D SchemaVersion="2" ...existing attributes...>
  <Lighting Ambient="0.15"/>
  <Environment Mode="Imported" Width="12.0" Depth="8.0" Height="4.5"
               OffsetX="0.0" OffsetY="0.0" OffsetZ="0.0" Yaw="0.0"
               Collision="true" Source="Embedded"
               Name="venue_room.glb" Hash="sha256:...">
    <Asset Encoding="base64-zlib">...</Asset>
  </Environment>
  <Trusses>...</Trusses>
  <Links>...</Links>
  <Fixtures>...</Fixtures>
</Preview3D>
```

- Loading must also survive a project saved by a **newer** version, then opened
  and saved by an older one: the older version silently drops the environment and
  lighting elements. The release notes have to mention this.
- The VR host never parses project XML. The main app writes the normalized asset
  to a session cache file (keyed by hash) and sends the hash/descriptor; the host
  verifies the hash before reading. Environment descriptors and dimensions are
  part of the scene snapshot.

---

## 9. VR host process and IPC

### 9.1 Process lifecycle and supervision

Main-app VR state machine:

```text
Unavailable (not built / unsupported OS / Qt5 / macOS)
Disabled (user setting off; toolbar action hidden/absent)
Available (enabled; action "Start VR")
Starting (host spawned; handshake deadline; cancel supported)
Running (host healthy; status + Stop VR)
Stopping (graceful quit request, timeout, terminate, kill)
Failed (reason shown; return to Available; manual retry only, no tight loop)
```

- Launch with `QProcess`, a per-session IPC endpoint, and a random session token.
  The main app never calls OpenXR and never blocks on host startup/rendering.
- Host startup timeout (default 10 s, configurable for slow shader compile
  first run), heartbeat interval 1 s, missed-heartbeat threshold 3, graceful
  stop timeout 2 s, then terminate/kill. On app quit/project load/new, stop VR
  before replacing document state; cleanup temp cache and socket.
- Host failure is surfaced in the 3D Preview status strip with a non-modal
  message and "Copy diagnostics"; the normal 3D rendering continues.
- Single host per QLC+ process; starting a second session stops the first.
- Kiosk mode does not expose VR.

### 9.2 IPC protocol

- Transport: `QLocalSocket`/`QLocalServer` (Unix domain socket under
  `XDG_RUNTIME_DIR`/temp with user-only permissions on Linux; local named pipe
  on Windows). Endpoint includes the main PID/session nonce to avoid collisions.
- Framing: length-prefixed messages, protocol version + type + sequence +
  payload; CBOR for structured control/commands (Qt Core `QCborStreamWriter`) and
  compact binary blobs for scene arrays/assets/DMX. Maximum message and nesting
  sizes are enforced. Handshake rejects version/capability mismatch cleanly.
- **Main → host:**
  - `welcome`: protocol version, scene snapshot revision, mode (Design/Operate),
    host settings (tier, render scale, ambient, VR preferences), asset manifest
    (cache paths + hashes), main window identity.
  - `scene_snapshot`: full immutable layout + fixture descriptors + environment
    descriptor, or a revisioned diff where worthwhile; latest snapshot supersedes
    older pending ones.
  - `live_state`: per-fixture channel values / mode / live sequence at ≤60 Hz,
    coalesced latest-wins; no full scene copy.
  - `edit_result`: accepted/rejected with transaction ID, reason, resulting
    revision; optional target revision/authoritative object data.
  - `settings`: ambient, quality/tier override, passthrough blend, comfort
    options, mode changes, stop/pause, recenter request.
  - `pong`.
- **Host → main:**
  - `hello`: host build, protocol version, platform, OpenXR runtime info,
    Vulkan GPU/driver, supported extensions/blend modes, passthrough probe,
    tier proposal, host PID.
  - `ready` / `state`: startup result, session state, current tier/render scale,
    frame timing summary, tracking state, visible error/warning codes.
  - `edit_request`: validated command with `transactionId`, `baseRevision`,
    command type/parameters (e.g., `MoveTruss`, `AddTruss`, `PlaceFixture`,
    `SetProperties`). One request per committed gesture; drag previews stay
    local until release. Main app applies on its GUI thread.
  - `selection` (optional sync), `ui_event` (passthrough state change, recenter,
    user-facing non-fatal notices), `heartbeat`, `diagnostics`, `fatal`/`bye`.
- **Heartbeat semantics:** the heartbeat carries the render thread's last frame
  number. The IPC thread alone would keep answering while the render thread is
  hung. "Alive but no new frames" for 5 s counts as a hang only while the session
  is in a state that should render (`SYNCHRONIZED`, `VISIBLE`, or `FOCUSED`). A
  headset lying on a desk must not trigger a kill.
- **Lost main app:** if the socket closes or no `pong` arrives for 5 s, the host
  ends its session and exits. It never outlives QLC+.
- **Idempotent edits:** the main app remembers recent `transactionId` values. A
  request repeated after a timeout returns the first result instead of applying
  the edit twice.
- **Authority/conflict rules:** host never writes project files or mutates
  monitor properties. Main app validates revision, IDs, ranges, entity types,
  and mode. If the base revision is stale or the object changed concurrently,
  the command is rejected with `staleRevision`/`conflict`; host rolls back to the
  authoritative snapshot and shows a concise notice. View/navigation state is
  host-local and never blocks edits.
- **Update strategy:** scene snapshots on edits (and initial connect); live state
  coalesced on a timer; main app drops intermediate live frames if the socket is
  congested. Host threads use bounded queues and never block the render loop on
  IPC; the latest complete snapshot/live packet wins.
- **Security:** local endpoint only; token handshake; strict validation of every
  message and index; no arbitrary path access from host→main; environment asset
  paths are read-only cache files with verified hashes. Treat both environment
  files and IPC input as untrusted input for validation/fuzzing.

### 9.3 OpenXR host specifics

- **Startup:** create OpenXR instance with required extensions
  (`XR_KHR_vulkan_enable2`; optional `XR_EXT_local_floor`,
  `XR_KHR_composition_layer_depth`, `XR_KHR_visibility_mask`,
  `XR_FB_display_refresh_rate`, `XR_META_touch_controller_plus`,
  `XR_KHR_generic_controller`, `XR_FB_passthrough`, and the time conversion
  extensions from section 4.4). Request API version 1.1 and retry with 1.0 if the
  runtime refuses it. Local floor and the Touch Plus profile are core in 1.1 and
  extensions in 1.0.
  Query graphics requirements, create Vulkan instance/device using runtime's
  required extensions, create session with Vulkan graphics binding, create
  reference spaces and swapchains. Check every XR result and report a structured
  failure code; never crash on a missing feature.
- **Rendering loop:** dedicated render/interaction thread waits for frame via
  `xrWaitFrame`, locates views via `xrLocateViews`, renders both eyes into
  swapchain images, submits via `xrEndFrame`. Runtime session loss triggers clean
  host shutdown with reason; main app unaffected. Every OpenXR session state has
  a defined reaction:

  | State | Host behavior |
  |---|---|
  | `IDLE` | Wait for events; do not submit frames. |
  | `READY` | Call `xrBeginSession` and start the frame loop. |
  | `SYNCHRONIZED` | Run the frame loop, but skip rendering (`shouldRender` is false). |
  | `VISIBLE` | Render. Input is not available (for example, the system menu is open): cancel active drags, hide pointers. |
  | `FOCUSED` | Render and accept input. |
  | `STOPPING` | Cancel drags, call `xrEndSession`, stop the frame loop. |
  | `LOSS_PENDING` | Destroy the session, report the reason, exit. |
  | `EXITING` | The user quit from the headset: exit normally, not as an error. |

- **Actions:** action set(s) for aim/grip poses, trigger, squeeze, thumbstick,
  primary/secondary buttons, menu. Suggest bindings for
  `/interaction_profiles/meta/touch_plus_controller` (the Quest 3 controllers),
  `/interaction_profiles/oculus/touch_controller`,
  `/interaction_profiles/khr/generic_controller`, and
  `/interaction_profiles/khr/simple_controller`. Only suggest profiles whose
  extension or API version is active, otherwise the call fails. Runtimes may
  report Quest 3 controllers as plain Touch controllers; log the active profile
  in diagnostics. Support left/right handedness from user preference; verify in
  M0/M5.
  Haptic feedback uses core `xrApplyHapticFeedback` (intensity/duration
  clamped).
- **Tracking:** action poses are relative to the local-floor space; track
  validity flags. Invalid/lost controller or head pose pauses active drags
  (restore last valid object state; no commit) and shows a small warning. Runtime
  recenter/reference-space change updates `VrOrigin`.
- **Controls UI:** host renders UI panels with Qt-painted textures (QImage/
  QPainter text/layout) and hit-tests controller rays in host; no visible Qt
  window. Run host with an offscreen/minimal QPA platform where needed and ship
  the platform plugin dependency. Texture atlases update only when panel state
  changes, not per frame.
- **Compositing/passthrough:** see section 10.
- **Resource ownership:** render thread owns OpenXR session, swapchains,
  Vulkan device/queues, interaction state, and GPU scene. IPC thread owns
  socket, received snapshots/assets, panel texture staging, and outgoing edit/
  heartbeat queues. Immutable scene snapshots are handed over through a mutex-
  protected double buffer or atomic pointer swap; no Qt UI objects cross threads.

---

## 10. VR interaction and UX

### 10.1 Entry and persistent controls

- Setting: **3D Preview → Settings → VR → Enable VR mode** (default **off**).
  Only when enabled (and build/runtime eligible) does the 3D Preview toolbar show
  **Start VR** / **Stop VR**.
- First launch shows a short checklist/diagnostics panel: active OpenXR runtime,
  headset detection, controller profile, renderer tier, and passthrough
  availability. Failures show reasons and links to setup notes, not a crash.
- VR starts into the current scene with an independent VR camera; the desktop
  camera is not hijacked. Both views show the same scene and live lights.
- In Design mode, a **Live preview** toggle (default off, D2) is available on
  the desktop 3D Preview and in VR's wrist/radial panel. When on, both views
  render live DMX/Simple Desk values while remaining in Design and keeping edit
  tools enabled. A visible status badge distinguishes live preview from the
  normal Operate live state.
- In VR, a compact status/overlay shows mode (Design/Operate), tier, and any
  non-fatal warnings. Desktop continues to work; VR never presents modal dialogs
  in the main app.
- Stopping VR (button in VR or desktop, host close, app exit) returns cleanly to
  the normal 3D Preview; unsaved edits already committed through the main app
  remain undoable project changes.

### 10.2 Locomotion and view tools

| Input | Default behavior | Notes |
|---|---|---|
| Physical head/body movement | 1:1 room-scale tracking in local floor | Head/controller tracking via OpenXR; respect runtime guardian/boundary and show floor marker. |
| Left thumbstick | Smooth move in pointer/head yaw direction; follows room floor and stage height | Comfort vignette during artificial motion; speed and vignette adjustable. No virtual wall collision; crossing the stage boundary steps up/down onto the stage deck (D7/ADR-13). |
| Right thumbstick left/right | Snap turn (30° default; 15/30/45/off in settings) | Optional smooth turn; snap default for comfort. |
| Right thumbstick click | Open radial tool/menu palette | Recenter/undo/properties/create/settings shortcuts. |
| Left grip or menu shortcut | Wrist panel (palm-up reveals, palm-down hides) | Tools, undo/redo, snapping, settings, passthrough, lighting/ambient. |
| Fit/Recenter button | Place VR origin in front of stage aligned to current view / re-enter room | Uses saved/physical floor height; never teleports instantly without fade. Room wall boundaries do not block movement; runtime guardian events are still respected. |
| Seated/standing toggle | Applies a vertical rig offset | Useful for seated editing; persisted. |

### 10.3 Controller actions and editing tools

The interaction model is small and modal-free: selection first, then handles or
property steppers. All committed gestures go through the main-app command layer.

| Action | Controller mapping (default, right-handed) | Result |
|---|---|---|
| Point/select | Aim ray from dominant hand; trigger | Highlights hovered truss/fixture/port/handle; trigger selects. Trigger again on empty space clears. |
| Activate VR UI | Same aim ray + trigger | Sliders/steppers/buttons/toggles in wrist/radial/property panels. |
| Cancel/back | B (or secondary button) | Closes panel/cancels active create or drag gesture (restores pre-drag state). |
| Grab/move object | Select object, then hold **grip** near it and move hand; or drag gizmo arrows/planes with trigger | Direct grab translates at the grab plane; gizmo constrains to world/local axis or plane. Release commits one `MoveTruss`/`MoveFixture` command. |
| Rotate object | Drag rotation ring on gizmo with trigger; optional two-hand twist shortcut | Snaps to chosen angle increment (5°/15°/45°); release commits one command. |
| Resize/edit truss | End handle / gizmo when truss selected; precise via property panel | Length changes in bay/min-step increments with port/grid snapping; type/width/height/bay/profile/color via panel. |
| Create truss | Radial/tool palette → **Truss**; choose type/profile/size/color; ghost follows pointer on floor/grid or free port; trigger to place | Adds a linked truss when snapped to a free port; otherwise adds at surface/grid. B cancels. Property panel remains available before/after. |
| Link trusses | **Link** tool: trigger a free port on truss A, trigger free port on truss B | Valid links use existing `TrussScene::link` rigidity; occupied/self/invalid ports show rejection; B cancels. |
| Place fixture | Tool palette → **Fixture**; choose an already-patched, not-yet-placed fixture; ghost follows pointer/snaps to truss/floor; trigger | Adds a placed instance via `PlaceFixture`; no patching/address changes. |
| Delete | Wrist/radial menu or property panel Delete; confirm for multi-object/linked group | Remove truss (with unlink choice/confirmation) or remove placed fixture from 3D/Monitor, not from patch. |
| Undo/redo | Wrist panel / radial menu buttons (and optional controller chord) | Calls main-app 3D undo/redo; reflects updated scene. Desktop 3D undo uses same stack. |
| Properties | Select object → pinned/floating panel or wrist tab | Edits all view properties listed below with steppers/sliders/swatches. No VR keyboard required. |
| Snap toggle | Wrist/radial panel; also indicated next to pointer | Grid 0.1/0.25/0.5 m, angle 5/15/45°, port/surface snap; persisted per user. |
| Haptics | Short pulse on select, snap, link, reject | Toggle in settings; no haptics on continuous motion unless enabled. |

Property parity (must match existing desktop panels):

- **Truss:** type (straight/junction), profile (box/triangle/ladder), length,
  width, height, bay length, X/Y/Z, rotation/vertical, visible, color, add,
  remove, link/unlink, place on floor. Link creation and unlinking are first-class
  in VR.
- **Fixture:** X, Y, Z (height), yaw, pitch, visible, plus read-only name/type/
  patch info; add placed instance from patched fixtures and remove from 3D.
  Fixture definition/patch editing is not present (desktop-only by scope).

Interaction rules:

- **Direct vs authoritative:** during drag/create, the host moves a local ghost/
  preview; it never mutates shared state. On confirm/release it sends one
  request; on accept the host reconciles with the new snapshot. On reject/
  timeout it restores authoritative data and reports why. This prevents
  half-applied edits and conflict corruption.
- **Comfort:** scale locked 1:1 for real geometry (no accidental world scaling);
  panels at comfortable reach, never attached to the head; don't force camera
  movement; show fade/vignette only for artificial motion; allow seated use.
- **Accessibility:** left-handed swap, panel scale/distance, snap step, haptic
  toggle, large UI targets, shape/outline + text (not color alone), subtitled
  notices, adjustable locomotion speed/turn.
- **Operate mode:** view/locomotion/selection/inspection allowed; all create/
  edit/delete/link/undo-mutating controls disabled with a visible "Operate mode
  — editing is disabled; switch to Design on desktop" notice. VR cannot toggle
  QLC+ modes (scope guard).
- **Safety:** runtime boundary/guardian events are respected; no forced jumps;
  invalid tracking pauses interaction; no editing while the runtime overlay
  (system menu) has focus; heavy panels can be hidden. Virtual wall geometry
  does not block locomotion (D7), including imported room walls; only floor/
  stage height transitions and the runtime guardian affect movement.

### 10.4 Passthrough design

- Setting default **0%**; both desktop VR settings and VR wrist panel expose the
  slider (0–100%) only when the capability probe says passthrough is available.
- Semantics: 0% = normal opaque virtual environment, passthrough inactive;
  increasing the slider progressively replaces/fades the virtual **environment
  backdrop** with the runtime passthrough view while keeping virtual trusses,
  fixtures, beams, and UI visible. At 100% the virtual room shell/environment
  is transparent and the real camera view shows behind the virtual lighting rig.
  The exact linear alpha mapping and gamma/alpha convention are calibrated on
  hardware in M7.
- Implementation: a small `PassthroughProvider` interface with two
  implementations, probed in this order:
  1. **Blend mode (path A, built first per D1):** `xrEnumerateEnvironmentBlendModes`
     lists `ALPHA_BLEND`. Submit frames with that blend mode while the slider is
     above 0, and with `OPAQUE` at 0. The projection layer needs
     `XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT`. Used by WiVRn.
  2. **`XR_FB_passthrough` (path B, decided at Gate 0 per D1):** create the
     passthrough feature and layer, submit that layer first, and the projection
     layer above it with the same alpha flag. The environment blend mode stays
     `OPAQUE`. Used by Meta Horizon Link with developer features on. If Gate 0
     drops path B, it is not built; if kept, it remains capability-gated and its
     acceptance is deferred until the requester can test Windows/Meta Link (D4).
- Alpha convention: the engine outputs **premultiplied** alpha, which is what
  OpenXR assumes unless the unpremultiplied flag is set. Solid objects write
  alpha 1. Beams and haze add color with little or no alpha, so they brighten the
  camera image like real light instead of covering it with a gray film. Tone
  mapping, bloom, and temporal filtering must all handle alpha.
- **Light on real surfaces:** when the virtual room fades out, beams would
  otherwise end in mid-air. Imported environment surfaces stay in the scene as
  "light catchers": at 100% they output only the light they receive, with alpha
  0, so a spot appears to land on the real wall. This needs a well-aligned model.
- Fade environment materials only. Trusses, fixtures, beams, and UI never fade.
  Virtual objects are not hidden by real ones; that needs scene depth and is out
  of scope.
- Capability reporting: probe extension list, blend modes, and runtime state at
  startup and on session changes. On unsupported runtime/platform, show slider
  disabled with a short explanation that names the detected runtime, for example
  "This OpenXR runtime (SteamVR) does not offer passthrough" or "Meta Horizon Link
  offers passthrough to developer accounts only; see the setup guide". Changing
  runtime settings mid-session or losing passthrough state sets the effective
  value to 0 for the session (the stored preference stays) and notifies, never
  crashes. VR continues in opaque mode.
- Environment alignment in VR: the imported room model is anchored to the
  physical floor/local-floor origin with yaw/offset controls (desktop and a VR
  "Align environment" tool with floor/grid handles). This is what lets the
  imported real-room geometry line up with the passthrough view.
- No external webcam/room-camera fallback in v1.

---

## 11. Main-app integration and persistence

### 11.1 3D Preview UI additions

- Settings dialog gains sections/tabs:
  - **Renderer:** Auto/Vulkan/OpenGL/Software (availability-aware), quality/tier
    preference, render scale, shadows/volumetrics/haze, diagnostics (GPU, tier,
    frame times, fallback reasons).
  - **Lighting:** Ambient light slider/level, reset default, maybe preview
    quality note, and the Design-mode **Live preview** toggle (default off; also
    available from the 3D Preview toolbar and VR wrist/radial panel).
  - **Environment:** Cuboid/Imported switch, Import model, dimensions W/D/H,
    aspect lock, anchor/offset/yaw, collision toggle, replace/remove, asset
    details, fallback status (including which legacy renderer is active and what
    it displays per D6).
  - **VR:** Enable VR mode (off by default), runtime status/probe results,
    passthrough blend slider (0 default, disabled if unsupported), quality tier,
    comfort/locomotion settings, Start/Stop VR and diagnostics.
- Toolbar: existing controls plus optional **VR** button only when enabled and
  available; active status strip (runtime/headset/tier/FPS or "VR stopped").
  The UI never disappears or blocks while VR starts.
- Desktop panels (truss/fixture) edit through the command controller so undo and
  snapshot revisions stay coherent. Selection sync between desktop and VR is
  optional/non-blocking; at minimum both reflect authoritative scene changes.
- In Operate mode, keep VR view/live lighting active; lock VR edit tools and send
  mode changes immediately.

### 11.2 Settings and project data

- Per project (`.qxw`/`Preview3D`): environment (embedded asset + transform/
  dimensions/collision), Lighting ambient, existing truss/link/fixture data,
  camera, grid/beam preview, and the Design **Live preview** view flag (default
  false; D2). Unknown older/newer schema handled as:
  - new keys optional with defaults;
  - older QLC+ skips unknown elements;
  - future schema versions reject/backup rather than silently corrupt (fail-safe
    load policy documented in implementation).
- The live stream carries `source = Operate | DesignLivePreview` so the host and
  renderer never confuse live preview with actual Operate mode. The toggle is
  persisted as a view flag, not as a scene edit, and never changes `Doc::mode`.
- Per user/machine (`QSettings`, not project): VR enabled flag (default false),
  passthrough blend (default 0), tier/render scale overrides, comfort/locomotion
  settings, panel scale, snap settings, VR origin/recenter preference.
- The slider position is persisted, but a session on a runtime without
  passthrough must not overwrite the stored value.
- Saving while VR is active saves the main-app project as usual; a host is never
  asked to serialize project data. Loading/new project stops VR first to avoid
  stale references.

### 11.3 Fallback behavior summary

| Failure | Main app | VR host | User-visible behavior |
|---|---|---|---|
| VR not built / OS unsupported / Qt5 / macOS | Normal | Not launched | VR controls absent/disabled with explanation. |
| VR disabled in settings | Normal | Not launched | No toolbar button; setting can be enabled. |
| OpenXR runtime/headset absent | Normal | Exits with structured error | Non-modal status + setup guidance; normal 3D continues. |
| Host crash/kill/hang | Normal | Dead/terminated by supervisor | Status shows failure; socket/cache cleaned; retry available. |
| Vulkan init/device lost | Normal | Attempts clean exit; no main-process impact | Error/diagnostics; restart VR manually. |
| GPU tier/RT unsupported | Normal | Selects Raster/RT-Reduced, reports tier | Quality tier shown; normal lighting/collision works. |
| Imported environment with legacy fallback renderer | Normal | OpenGL: simplified untextured model; software: cuboid + notice (D6) | Project asset/settings remain intact; selected Vulkan/OpenGL renderer shows the room; software never silently misrepresents collision bounds. |
| Frame time over budget | Normal | Dynamic scale then tier down; warns | No hang; diagnostics show downgrade. |
| Edit rejected/conflict | Authoritative state unchanged | Rolls back ghost, resyncs | Brief in-VR notice; no data loss. |
| Tracking lost/controller disconnect | Normal | Pauses edits, shows warning | No stuck drags; resume when valid. |
| Passthrough unavailable/state loss | Normal | Disabled/reset to opaque; slider 0 | Explanation; VR keeps running. |
| Project load/new/app quit | Stops VR first, then proceeds | Graceful stop/kill on timeout | Normal app behavior preserved. |

---

## 12. Open implementation details

All decisions D1–D7 are settled and recorded in
[Open points](04-open-points.md). That document is now the single list of
remaining verification facts (V), technical details (T), and existing preview
bugs (B); none of the people-decisions blocks M0. Local live testing is limited
to the Linux/RTX 4090/Quest 3 setup (D4); deferred targets are labeled
unverified until the requester validates them.
