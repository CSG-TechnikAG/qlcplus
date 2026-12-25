# Music Mode visuals: decisions made while building

`visuals-concept.md` is the specification. This file lists what the product
owner decided later and where the code follows the specification in another way
than its wording suggests.

| Date | Topic | Decision |
|---|---|---|
| 2026-12-25 | Flashes (15.3, 25.6) | Screens never flash on their own. They join a flash of the lights in the same moment, and both count as one. The lights never lose a flash to a screen. Without a flash of the lights a hit on the screens is movement and colour only. |
| 2026-12-25 | Slow screens (6.6) | A screen may announce its flash up to 0.4 s before a planned drop, but only out of the dark moment before it: only then the lamps are sure to flash. In all other cases it waits for the lamps. |
| 2026-12-25 | Reference tracks (24.2) | Recordings of real songs stay on the PC of the owner. The tests build them from Stem Mixer packages in the folder `MUSICMODE_REFERENCE` and skip them elsewhere. Stand-ins until the real ones are analysed: "I Wanna Dance with Somebody" for "Love Story", the original "L'Amour Toujours" with the HARD profile for the Hardtekk remix. |
| 2026-12-25 | Vocal looks (22) | SINGALONG and VOCAL_FOCUS of the lights often last only a few words. The screens follow after two bars, or the world would flip all the time. |
| 2026-12-25 | Windows (25.4) | `QOpenGLWindow` always draws on the UI thread, which 25.4 forbids. The windows are plain `QWindow`s with the same OpenGL 3.3 format; one context on the render thread serves all of them. |
| 2026-12-25 | Limiter (20) | Every picture is measured before it is shown. A jump in brightness of 10 % on a quarter of the picture without a place in the flash list becomes a fade. |
| 2026-12-25 | Fail-safe (20.5) | No plan for 1 s: dark within 0.4 s, then the emergency picture. No picture for 0.25 s: a cover drawn without the graphics card goes over the display. |
| 2026-12-25 | Choosing a display (25.4) | A new screen has no display, and the switch for all screens is off: a window never opens on the display of the operator by itself. A display that is gone is never replaced by another one. |

## State

| Milestone | State |
|---|---|
| 1 Engine groundwork | done |
| 2 Outputs | done: screens in the 3D preview and in the workspace, windows, render thread, idle card, emergency picture, limiter. While a song plays, every world is still drawn as the same calm dark space. |
| 3 Widget sync | open. Also open from 25.4: a Video function on the display of a screen (V23) |
| 4 to 7 | open |

Pattern guard and camera comfort (`mmvisualsafety`) are finished and tested, but
nothing uses them before the first worlds of milestone 4.

To be decided: 6.4 and 25.5 want moving heads to keep clear of projection
screens. That changes the light output as soon as a projection screen exists.

Not tested on real hardware, only one display was there: several displays,
unplugging one (V21), projectors, LED walls and their real delay, 30 minutes
without a lost picture (V5, V22).

## Tests

`engine/test/musicmodevisuals` needs no GPU. `MUSICMODE_VISUAL_REPORT=<folder>`
additionally writes the decisions for every reference song (one JSON object per
scene change or accent).

`ui/test/visuals` skips everything that needs a graphics card with
`QT_QPA_PLATFORM=offscreen`. Run it with `QT_QPA_PLATFORM=windows` as well;
`VISUALS_WINDOWS=1` opens three small windows for some seconds and measures
their pace, `VISUALS_PICTURES=<folder>` saves the rendered pictures.
