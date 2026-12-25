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

## Tests

`engine/test/musicmodevisuals` needs no GPU. `MUSICMODE_VISUAL_REPORT=<folder>`
additionally writes the decisions for every reference song (one JSON object per
scene change or accent).
