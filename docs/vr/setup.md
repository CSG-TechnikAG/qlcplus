# QLC+ 4 VR Mode — Setup, Diagnostics and Known Limits

VR is an **opt-in** feature (default off) in QLC+ 4.21 for Qt 6 builds on
Linux and Windows with Vulkan and an active OpenXR runtime. Qt 5 and macOS
builds keep the normal non-VR QLC+ 4 application.

## Requirements

- 64-bit Linux or Windows 11 with a Vulkan 1.2-capable GPU/driver; the Vulkan
  loader and GPU driver belong to the operating system/driver and are not
  bundled.
- Qt 6 build of QLC+ 4.21; the VR helper executables `qlcplus-vr-host` and
  `qlcplus-vr-probe` are installed next to `qlcplus`.
- An active OpenXR runtime and a connected PC-VR headset:
  - Linux: WiVRn (or another OpenXR runtime such as SteamVR/ALVR) selected as
    the active runtime. The OpenXR loader is bundled in the AppImage and is a
    system dependency (`libopenxr-loader1`) for the Debian/RPM packages.
  - Windows: Meta Horizon Link (wired or Air Link) or another OpenXR runtime.
- Optional passthrough: WiVRn/standard `ALPHA_BLEND` support (path A), or
  Meta Horizon Link with a **developer account** for `XR_FB_passthrough`
  (path B, acceptance pending; see below).

No native standalone Quest application or Qt 5/macOS VR mode is provided.

## Enable and start VR

1. Open the 3D Preview and choose **Settings** (the gear button).
2. Under **VR mode**, enable **Enable VR mode** (stored per user, default off),
   then choose the quality tier, render scale, snap turn, left-handed/seated/
   comfort/haptics options as needed.
3. Optionally click **Check my VR setup...** to run `qlcplus-vr-probe`; it
   reports the active OpenXR runtime, headset detection and passthrough
   extensions without starting the host.
4. Click **Start VR** in the 3D Preview toolbar. QLC+ launches the isolated
   `qlcplus-vr-host` process; the desktop toolbar changes to **Stop VR**.
   Stopping VR, closing the preview, loading another project, or disabling VR
   stops the host cleanly (graceful request, then terminate/kill if needed).
5. The first host start sends the scene snapshot, live state and settings; the
   headset shows stereo 3D Preview with the wrist/property/tool panels.

VR edits are applied by the main application through the command/undo
controller. The top-right Design/Operate switch is synced with the desktop app;
Operate mode is view-only and hides the tool bar.

### Controllers

- **Left thumbstick**: walk in the direction you look (sideways with left/right).
  The speed grows gently with the way of the stick.
- **Right thumbstick**: snap-turn left/right (or smooth turn if enabled in VR
  settings). Physical head/body movement is tracked 1:1.
- **Left grip + left thumbstick**: up and down.
- **Trigger**: select/press, hold it and move to drag the object. A short click
  only selects, it never moves anything. **Grip**: turn the selected object.
- **Menu button**: opens the tools panel. **Recenter** on the tools panel
  returns you to the default position at the stage center.

### Bare hands

Put the controllers down and your hands take over by themselves (the runtime has
to offer `XR_EXT_hand_tracking`). Pick up a controller and it is used again.

| Gesture | Effect |
|---|---|
| Point and **pinch** (thumb and index finger) | click; hold and move to drag |
| **Touch** a panel with the index finger | presses the button, no pointing needed |
| Look into the **left palm** and pinch | opens the tools panel |
| **Pinch** the free hand (normally the left) in empty air and **pull** | move: the further you pull, the faster; up and down works, too |
| Close the pointing hand to a **fist** in empty air and pull sideways | turn the view |
| **Fist** with something selected | turn the selected object |

The dot at the end of the pointer closes while your fingers do, so you see how far
the click is. Panels hang still in the room and follow once you turn away or walk
off. They come closer while you use bare hands, so that you can reach them.
In passthrough the drawn hands step back to an outline, because you see your own.

### Panels

- **Bottom bar (Design)**: tool modes (Select, Truss, Link, Fixture, Align)
  with icons and labels; the rightmost cog toggles the Settings panel (live
  preview, ambient/passthrough sliders, comfort/handedness/snap/free-look
  toggles, Show beams toggle and snap/quality selectors). With Show beams off
  beams are only visible in real haze or smoke. In Operate mode the tool bar
  hides and all edit tools are deselected; Settings stays reachable from the
  tools panel.
- **Top-right switch**: Design/Operate segmented control mirroring the desktop
  mode toggle.

## Lighting and fog

VR and the desktop 3D view (Vulkan) use the same renderer:

- Every lens is a real light with its cone, colour, gobo, prism and split
  colours. Its light is traced through the scene, so trusses, decks, walls and
  displays throw shadows, also inside the beams.
- What the light hits lights the rest of the room again (bounced light), and
  shiny surfaces reflect the show. Displays light the stage, too.
- Fog is a volume: even haze with slow banks, smoke with wisps that are lit from
  inside, get thinner and shade each other. A beam is only as visible as the air
  is hazy; **Show beams** adds a trace of haze for clean air.
- The decks of the stage are grey.

| Tier | What is traced |
|---|---|
| RT-HW | shadows with soft edges, reflections, corners that get less light, bounced light |
| RT-Reduced | the same with fewer rays |
| Raster | for cards without ray tracing: room and stage still stop the light, trusses throw no shadows and nothing is mirrored |

**Auto** starts with the best tier and steps down when the frames take too long.

## Passthrough (optional)

- The **Passthrough blend** slider defaults to **0 %** and is disabled with a
  reason when the runtime reports no supported mechanism.
- **Path A (preferred):** standard OpenXR `ALPHA_BLEND` environment blend mode,
  used by WiVRn on Linux and other standards-based runtimes. At 0 % the view is
  opaque; intermediate values fade only the environment backdrop while rigs,
  fixtures, beams and overlays remain; 100 % shows the passthrough view with
  virtual content over it. The slider value is saved per user.
- Only one of the two paths is ever used. If a runtime offers both, it is path A.
- **Path B:** Meta `XR_FB_passthrough` is kept behind the runtime capability
  probe. Meta Horizon Link offers it to developer accounts only; Windows/Meta
  hardware acceptance is deferred to requester validation and is not advertised
  as verified.
- When the runtime asks for a new start of passthrough, it is started again. Only
  an error that cannot be repaired ends it: VR drops to opaque, displays the
  reason and keeps the stored slider value for the next session.

### Passthrough acceptance status

| Runtime / path | Local status | Notes |
|---|---|---|
| Linux + WiVRn, path A alpha-blend | pending headset check | `vrruntime_test` runs the host against a simulated headset and checks the picture of the lenses at 0/50/100 %; visual 0/intermediate/100 %, codec artifacts, ambient 0/max and GPU cost calibration remain to be recorded on the headset. |
| Meta Horizon Link, path B FB layer | pending requester | Implemented behind probe, on/off/restart/loss checked with the simulated headset; requires developer-mode Meta setup and Windows/Meta validation. |
| No passthrough mechanism | supported | Slider disabled with runtime-specific explanation; VR works normally. |

## Environment alignment

Imported room models are aligned on the desktop in **Environment...** (size,
offset, yaw, collision) and in VR through **Tools**:

- **Coarse align:** choose **Align environment** and hold the dominant grip on
  the floor to drag the model in X/Y with grid snap; height and yaw stay locked.
- **Two-point align:** mark two floor corners on the model with the dominant
  trigger and the matching physical corners with the secondary controller; the
  solve sets position and yaw.
- **Reset environment alignment** clears offset/yaw; **Recenter VR** resets the
  VR origin.
- Every change commits through `SetEnvironment`, so it is undoable and saved
  with the project (schema v2). Real corners should land within 5 cm after
  recentering in the same room; if the runtime moves the floor origin between
  sessions, run the quick alignment again.

## Hardware and validation status

All deferred items are tracked in [PROGRESS.md](PROGRESS.md).

| Target | Status | Evidence / note |
|---|---|---|
| Linux, RTX 4090, Qt 6 | locally verified code + benchmarks | `preview3d_test`, `vrlifecycle_test`, `vrinteraction_test`, `preview3d_bench`; S+250k environment GPU p50 ≈ 3.37 ms RT-HW / 3.44 ms Raster at 1832×1920; 2M-triangle first-frame upload ≈ 593 ms, GPU p50 ≈ 21.1 ms, ≈ 384 MB static vertex buffer. |
| Mainstream floor GPUs (GTX 1660 / RX 580) | pending requester | Use Raster tier when testing; publish minimum/recommended hardware only after floor measurements are recorded. |
| Windows 11 + Meta Horizon Link | pending requester | Build/CI/NSIS packaging prepared; runtime, passthrough path B and Meta developer setup need hardware validation. |
| Quest 3 + WiVRn | pending headset check | Real stereo session, controllers/haptics, focus/tracking transitions, 1-hour soak with DMX timing, WiVRn compatibility. |
| Qt 5 / macOS / QLC+ 5 | must stay unchanged | VR CMake gates exclude these builds; CI checks core/non-VR builds. |

Only the RTX 4090 measurements above are recorded on this machine; floor-GPU
and Windows/Meta claims remain pending until recorded from requester tests.

## Diagnostics and privacy

**Settings → Copy diagnostics / Save diagnostics...** writes the backend,
renderer/quality status, environment summary, VR supervisor state, host
build/platform/PID, OpenXR runtime/API, GPU/tier, passthrough probe result,
host warnings/stderr and recent error text. It includes local executable and
endpoint paths and cache/asset hashes; it does not include network credentials
or project file contents. Review the text before sharing it.

The IPC endpoint is a per-user local socket (`QLocalServer::UserAccessOption`
and owner-only permissions) with a random session token and protocol-version
handshake; the host only accepts scene/live/settings/edit-result/stop messages
and cannot ask the main application to open files.

## Troubleshooting

| Symptom / message | Meaning and fix |
|---|---|
| VR mode not available in this build | Qt 5/macOS or built with VR/Vulkan/OpenXR disabled; use a Qt 6 Linux/Windows build with Vulkan headers and a shader compiler (`glslc`/`glslangValidator`). |
| `runtimeUnavailable` | No active OpenXR runtime/headset; start WiVRn/Meta Link and confirm the runtime is selected for the user. |
| `vulkanInitFailed` / `vulkanUnavailable` | Vulkan device/driver initialization failed; update GPU driver and check `vulkaninfo`. |
| `sessionNotRunning` / `frameFailed` | Headset session not focused/running or `xrEndFrame` failed; restart VR from the desktop. |
| Runtime does not offer passthrough / Meta developer accounts | Expected unsupported state; slider stays disabled, VR runs opaque. |
| Meta `XR_FB_passthrough` unavailable | Requires Meta developer-mode setup; path B acceptance is pending. |
| Environment asset error / fallback to cuboid | Linked file moved/corrupted or embedded cache hash mismatch; reimport the model in **Environment...**; saved dimensions/alignment are kept. |
| Host timeout/crash or `heartbeat`/`frames` error | The main app stops/restarts the isolated host; check diagnostics and retry; normal 3D Preview is unaffected. |
| Passthrough lost during session | Runtime lost support/session; view returns opaque and explanation appears; stored slider value is retained. |
| Clean uninstall/rollback | Turn VR off, remove `qlcplus-vr-host`/`qlcplus-vr-probe`, or reinstall the previous version; projects and normal QLC+ 4 behavior are unchanged. |

## Known limits

- PC VR only (no native Quest build); no control-surface replacement and no
  patching/fixture-definition editing in VR.
- Stereo rendering currently uses two per-eye swapchains; multiview and a
  depth composition layer are not enabled (optimization pending).
- VR movement has no virtual wall collision and steps onto the stage (D7);
  the runtime guardian is still respected.
- OpenGL desktop preview renders imported environments as an untextured
  simplified mesh; software preview uses the cuboid and shows a notice (D6).
- Truss length is edited through the property/radial stepper rather than a
  separate VR end-handle drag gizmo.
- 1-hour soak, Windows/Meta hardware, floor-GPU and real-room alignment
  acceptance are pending as listed above.

## Third-party components

VR environment import and rendering use vendored `cgltf`, `tinyobjloader` and
`meshoptimizer` (MIT licenses in `ui/src/preview3d/core/third_party/*/`), and
the OpenXR SDK loader (Apache-2.0). Qt libraries are distributed under their
respective Qt license terms.
