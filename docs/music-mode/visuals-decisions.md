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
| 2026-12-25 | Moving heads and projection (6.4, 25.5) | The lights stay as they are: moving heads do not avoid projection screens. |
| 2026-12-25 | Switches (25.3) | "SCREENS" and the control `visuals` open and close the windows. For a dark screen there is "SCREENS BO" (`screens_blackout`), its windows stay open. The buttons are in the Visuals widget. |
| 2026-12-25 | Text and input controls (25.3) | `show_title`, `lyrics`, `text`, `logo_sting`, `countdown` come with milestone 5, `input_profile` with milestone 6, `fx_amount` and the coupling bias with milestone 4: a control that does nothing would only confuse. |
| 2026-12-25 | Full screen only on request (6.1) | A display is only filled when it was picked for a screen. New screens have none, the mouse wheel never changes the choice, and another monitor on the same port does not count as the chosen one. |
| 2026-12-25 | Preview window | Every screen can show its picture in an ordinary window ("PREVIEW" in the Visuals widget, "Preview window" in the 3D preview). It needs no display and no open screens, is not saved, and never sets the pace of the real ones. |
| 2026-12-25 | Own widget (instead of 25.3) | The visuals have a Virtual Console widget of their own ("New Music Visuals"). The Live Music widget only does light and has no buttons or pages for screens. |
| 2026-12-25 | Music of the visuals | They always follow the music of the Live Music widget and nothing else: with its show engine, so that light and screens fit, also while LIVE is off. With the classic engine they plan their own show for the same music. Without a Live Music widget there is the idle picture. |
| 2026-12-25 | Without lamps | While LIVE is off, or with the classic engine, the screens never flash: "only together with the lights" has nothing to join. |
| 2026-12-25 | Settings of the visuals (instead of 25.3) | They belong to the workspace, next to the screens, and not to a preset of the lights. All Visuals widgets control the same visuals. Previews also run in Design mode, displays are only filled in Operate mode. |
| 2026-12-25 | Options catalog | `visuals-catalog.md` lists the options and the rules for choosing them. All 278 are in `mmvisualcatalog`; a test compares their number. |
| 2026-12-25 | Texts | Left out for now by the owner: titles, lyrics and event texts (catalog 13). `TYPO_SCENE` and `POSTER` are never chosen until then and are not offered in the settings. |
| 2026-12-25 | Limiter (20) | It holds back only the places that get brighter too fast, softly from 80 % of the limit on. The first version mixed in old pictures, which smeared every world with a visible beat. |
| 2026-12-25 | Exposure (7.7) | The picture is lifted slowly, at most 2.8 times, towards half of what the part of the song allows, and deep blue and violet get a little white: otherwise a drop in such a palette is nearly black. The limits stay above that. |
| 2026-12-25 | Pattern guard (20.2) | The area of regular lines is a table per world and variant, not a measurement. More than a quarter: less contrast. |
| 2026-12-25 | Folding effects (catalog 7) | `KALEIDO_FX` and `MIRROR` only for PARTY, EDM and songs tagged "psy", and never on worlds with depth. |
| 2026-12-25 | Looks of an era (catalog 14) | Their world belongs to drops and choruses. In the other parts it comes only now and then, or a whole song would be one picture. |
| 2026-12-25 | `TRIPTYCH` (catalog 9) | Only with three screens or more. |
| 2026-12-25 | Part of the evening | Chosen by the operator or a tag of the song, never guessed from the clock. |
| 2026-12-25 | Logo (4.9, 13.4) | The operator chooses a picture file. `LOGO_SCENE` needs no text: variant A is LOGO_BUILD, B is LOGO_PARTICLES. It opens or closes at most one song in three. With a logo, `STAMP` shows it instead of a ring. Logo bug, sting and idle logo come with the texts. |
| 2026-12-25 | `ARTWORK_TINT` | Only songs from SongRequest have a cover (its thumbnail). Only the main colour is used, within 30 degrees of P1 or FLOOR; the picture is never shown. |
| 2026-12-25 | `HARMONIC_KEY` | Is no choice of its own: with the harmonic setting of the lights the palette already comes from the key, and the screens use that palette. |
| 2026-12-25 | `GAP` | Black at the end of a fill only before a drop or chorus of a song in which the lamps have already flashed with a hit. Otherwise the way back to the picture would have to be a slow fade, so it is a `FREEZE`. |
| 2026-12-25 | `FADE_WHITE` | Once per night: New Year, or the drop of the song that the operator marks as the last one. |
| 2026-12-25 | How the choice weighs | A genre pool counts 6 points, a genre in the row of an option 3, the pool of the part 4. With more weight for the genre most P2 and P3 options were never seen. Checked with 63 real songs in a row. |
| 2026-12-25 | Horizon | `ROLL` and `SPIRAL_IN` are not used on worlds with a horizon (VC 20.4). `EDGE` is not used on worlds without edges. |
| 2026-12-25 | Displays in the 3D preview | They show the real picture; its resolution can be chosen in the toolbar (160 x 90 to 1920 x 1080, 960 x 540 at first) and is a setting of the program, not of the workspace. It never changes the real screens. All placed displays show the whole picture, 15 times per second. |

## State

| Milestone | State |
|---|---|
| 1 Engine groundwork | done |
| 2 Outputs | done: screens in the 3D preview and in the workspace, windows, render thread, idle card, emergency picture, limiter. |
| 3 Widget sync | done: Visuals widget with switches, brightness and live picture, its pages "Screens" and "Visuals", controls and state in the API, variations with the pattern slider, way for Video functions |
| 4 Visual vocabulary | done, P1 to P3: 48 of the 50 worlds with all variants, cameras, 40 effects, 25 transitions, compositions, colour treatments, accents, bindings, looks, spreading over several screens |
| 5 Text | postponed by the owner |
| 6 and 7 | open |

Not tested on real hardware, only one display was there: several displays,
unplugging one (V21), projectors, LED walls and their real delay, 30 minutes
without a lost picture (V5, V22), a real video on a display of the visuals (V23).

## Tests

`engine/test/musicmodevisuals` needs no GPU. `MUSICMODE_VISUAL_REPORT=<folder>`
additionally writes the decisions for every reference song (one JSON object per
scene change or accent).

`ui/test/visuals` skips everything that needs a graphics card with
`QT_QPA_PLATFORM=offscreen`. Run it with `QT_QPA_PLATFORM=windows` as well;
`VISUALS_WINDOWS=1` opens three small windows for some seconds and measures
their pace, `VISUALS_PICTURES=<folder>` saves the rendered pictures.
