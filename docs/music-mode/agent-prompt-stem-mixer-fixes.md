# Agent prompt: five fixes for the light show analysis of Stem Mixer 4.12

Copy everything below the line into a session that runs in the Stem Mixer
project. It continues `agent-prompt-stem-mixer-show-data.md`, which 4.12
implemented. The file format does not change.

---

You are working on Stem Mixer 4.12. Its light show analysis (`lightshow/`) feeds
QLC+, which turns it into a light show. The new fields of 4.12 (`role`,
`intensity`, `families`, `hooks`, `patterns`) work well: the light now follows
the size of the sections in most songs. A test with 46 exported songs (34 club
songs, 12 of other genres) found five weak spots. Fix them.

## How to work

- Read `docs/LIGHTSHOW-PACKAGE.md` (3.2.2 to 3.2.4) first, then
  `lightshow/structure.py`, `roles.py`, `genre.py`, `mood.py`, `hooks.py` and
  `pipeline.py`.
- The causes below were measured with your own functions on the separated stems.
  Confirm each one yourself before you change anything. If you find another
  cause, follow the evidence, not this text.
- **Save a baseline first:** the current results of all songs in the library and
  the genre test songs. After every fix compare all of them, not only the songs
  named here. Look at each change and say whether it is better or worse.
- Do not tune a number until one named song passes. A rule must have a musical
  reason and hold for the other songs too.
- Do the points in the order 1, 2, 3, 4, 5: roles and hooks build on the sections.
  If you are asked to commit, make one commit per point.
- Ask me when only listening can decide something. Name the song and the time.

---

## 1. Songs judged by the wrong rules (most important)

**Seen:** "Atemlos durch die Nacht" is one `VERSE` of 127 seconds, then a
`GROOVE`, a `BUILD` and a single `DROP`. It has no chorus at all.

**Cause:** the club rules were used (`label_electronic`). With your own song rules
(`label_song` plus the all-in-one network) the same stems give what the song
really is:

```
INTRO 0  VERSE 6  PRE_CHORUS 43  CHORUS 58  VERSE 94  CHORUS 130  BRIDGE 163
PRE_CHORUS 171  CHORUS 178  CHORUS 208  OUTRO 216
```

The network is very sure there (chorus 0.95, 0.92, 0.97, 0.97).

`is_electronic()` gets `heard["families"]` from `mood.analyze()`. That is the old
plain sum over all 400 styles (`family_scores`), not the better shares from
`genre.shares()` that end up in `character.families`. For "L'amour Toujours" the
old sum gives more than 0.5 for electronic families, the new shares only 0.42
(POP 0.53, EDM 0.29, HOUSE 0.13). For "Atemlos" the new shares give 0.40 (POP
0.60, HOUSE 0.21, EDM 0.19). Check whether a vague tag such as "Dance" (which
becomes `EDM`) also forces the club rules.

**Do:**

1. Decide with the new shares. The raw patches are already kept, so they can be
   computed before the structure stage.
2. A plain threshold is not enough: "L'amour Toujours" has nearly the same share
   as "Atemlos", but really has drops. Where the electronic share lies between
   about 0.3 and 0.7, run **both** rule sets and keep the one that explains the
   song better. Useful evidence: how sure the network is about verse and chorus,
   how much is sung, how many clear drops `find_drops()` finds, and whether the
   parts called chorus really repeat.
3. A vague tag must not decide alone. A specific one ("Tech House", "Schlager")
   and a choice made by a person still do.
4. Write the chosen rules and the reason into the log.

**Done when:** "Atemlos" has its choruses near 58, 130 and 178 s, "L'amour
Toujours" keeps its drops near 128 and 299 s, and no club song of the library
loses a drop.

## 2. Verses that swallow the choruses

**Seen:** "Still D.R.E." is one `VERSE` from 21 to 240 s with intensity 1.0.
Nothing in the show can build up.

**Cause:** three steps add up.

- `place_boundaries()` finds cuts at 21, 83, 144, 196, 216, 229 and 240 s, but
  not where the short choruses start.
- `label_song()` alone calls 144 and 196 s `CHORUS`. `name_parts()` overrules it
  because the network says verse (0.79 and 0.63).
- `sections()` then merges neighbouring verses if the novelty is below 0.8 (here
  0.50 to 0.58), so the remaining cuts disappear as well.

**Do:**

1. For rap and other songs with one steady beat, look for the chorus in the
   **voice**: the same words, the same rhythm of the lead voice, or backing
   voices that come in, several times in the song. The stems `vocals/lead-vocals`
   and `vocals/backing-vocals` exist. Use the lyrics as extra evidence if the
   song has them, but do not require them.
2. Add such repeated vocal parts as candidates in `place_boundaries()`.
3. When the network and the stems disagree, do not let the network win at 0.5 if
   the part demonstrably repeats.
4. Never merge parts of a song into a section longer than about 32 bars if there
   were good cuts inside. Two `VERSE` sections in a row are allowed.

**Done when:** no sung section of the genre test songs is longer than about
32 bars unless the song really has no other part (count ballads at the tempo that
is felt: "Someone Like You" is counted at 135), and "Still D.R.E." has its repeated
choruses. Tell me their times so that I can check them.

## 3. Drop roles

**a) The final drop is not at the end.** QLC+ keeps earlier drops at about 80 %
and gives everything to `FINAL`. A long drop after it then looks like a let-down.

| Song | `FINAL` | drop after it |
|---|---|---|
| Vois sur ton chemin (Techno Mix) | 77 s, 16 bars, 1.0 | 132 s, **24 bars**, 0.749 |
| Hypnotized (Joyhauser Remix) | 279 s, 1.0 | 337 s, 59 s long, 0.674 |
| Sweet Dreams (chorus) | 135 s, 0.858 | 165 s, 38 s long, 0.757 |

`roles()` only accepts a last drop within `CLOSE` = 0.15 of the biggest. In "Vois
sur ton chemin" the last drop has kick 0.88 and bass 0.97, as much as the others.
Only `full` is low (0.57 against 0.92), and `full` decides about up to 45 % of the
size (`RHYTHM`). Find out bar by bar why: `fullness()` needs the lows of the mix above
78 % of their usual level, which a rolling techno bass may miss although nothing
is missing for the ear.

Do: make sure `full` does not punish a drop that has kick and bass. Then decide
again what `FINAL` means: the last drop that is still a real one. It has the full
rhythm and about the usual length. Only a clearly smaller or shorter echo is
skipped. If the biggest drop really comes earlier and the last one is weaker for
the ear, leave it and tell me the song.

**b) No `FAKE` in 46 songs.** That may even be right, but then the rule has never
met a real case. Do **not** loosen it until something is found. Instead:

- List all drops of up to 12 bars with the values the rule looks at (length, gap,
  size and rhythm of the next drop) and say how close each one was.
- Ask me for two or three songs with a real fake or double drop, analyse them and
  check the rule with them.
- Do the same for a drop that `find_drops()` misses because it breaks off early.

## 4. Energy (`arousalPct`) and mood (`valencePct`)

**Seen:** the order is wrong, not only the scale.

| Song | `arousal` | `arousalPct` | `aggressiveness` |
|---|---|---|---|
| Dernière danse (Techno Mix), 140 BPM | 0.462 | 0.081 | 0.39 |
| Hypnotized (Joyhauser Remix), 131 BPM | 0.501 | 0.236 | 0.83 |
| Satisfaction (Hardwell & Maddix Remix) | 0.514 | 0.259 | 0.87 |
| Back In Black | 0.528 | 0.312 | 0.75 |
| **Piano Man** | 0.540 | **0.338** | 0.00 |
| **Loser** (calm psychedelic pop) | 0.590 | **0.603** | 0.03 |

A piano ballad gets more energy than hard techno. No reference table can repair
that, because the table keeps the order. The DEAM model was not trained on club
music.

**Do:**

1. Build an energy value from several sources: the model, `aggressiveness`,
   drum hits per second, tempo as it is felt, how much of the song has the full
   rhythm, and how compressed and bright the mix is. Few inputs, simple weights,
   explained in one comment each.
2. Fix the reference table afterwards. It holds 244 songs, but no ballad, metal
   or orchestral piece, only 2 rock songs and 1 R&B song. Even after the weighting
   per family about 64 % of its weight is electronic. Weight the genres so that the
   table stands for all music. If songs are missing, ask me for a folder. Do not
   download anything.
3. Check `valencePct` the same way: "L'amour Toujours" gets 0.108 (very sad)
   although its moods say happy, "Dernière danse" gets 0.916.
4. `arousal` and `valence` keep their raw model values. Only the two `Pct` fields
   change.

**Done when** these orders hold. The groups come from the genre, not from a measurement,
so ask me if a song does not fit:

- high: Hypnotized, Satisfaction, WHO'S THAT, Boyz In Paris, Enter Sandman, Back In Black
- middle: Move, Singularity, Loser, Despacito, Sweet Dreams
- low: Someone Like You, Fast Car, Ain't No Sunshine, Piano Man

Also check "Vivaldi: Summer, Presto": it is fast and stormy, but its moods say
"relaxed" and "sad" and its warmth is 0.967.

## 5. Hooks that are missed

**Seen:** no hook in Cola, Singularity, Tell Me Why, The Less I Know The Better,
Thank You and Vivaldi. One of 10 seconds in Back In Black, whose guitar riff runs
through the whole song.

**Causes** (median over pairs of bars that are two bars apart, `alike()` = rhythm x (0.35 + 0.65 x melody),
needed: `SAME_BAR` = 0.62):

| Song, line | same rhythm | rhythm, one step off allowed | same melody | what stops it |
|---|---|---|---|---|
| Back In Black, guitar | 0.62 | 0.88 | **0.38** | pitches of power chords jump, `alike` is only 0.36 |
| Cola, other | **0.27** | 0.83 | 1.00 | right notes, but one sixteenth early or late |
| Tell Me Why, other | 0.67 | 0.90 | 0.50 | two runs found, thrown out: 13.5 and 13.6 notes per bar, 13 allowed |
| The Less I Know, other | 0.46 | 0.83 | 0.50 | three runs found, thrown out: 2.1 to 2.8 notes per bar, 3 needed |

**Do:**

1. **Chords and distorted guitars:** the top voice is no reliable melody there.
   Where it is unsure (`_is_chord`, strong distortion), compare the chord or
   chroma of each step, or judge by rhythm and accents. Give the notes no `pitch`
   if it is not certain. QLC+ then spreads them over the lamps itself.
2. **Timing:** let a note count as the same, with less weight, if it is one
   sixteenth off. That raises the similarity of unrelated bars too. So measure
   against the usual similarity within the same song, as `patterns.threshold()`
   already does, and not against a fixed number.
3. **Notes per bar:** replace the hard limits by a gentle penalty. A slow line of
   two long notes per bar can be a strong hook if it is prominent. A fast arpeggio
   of 16 notes can be one too.
4. **Longer riffs:** try periods of 8 bars as well.
5. Find out for Singularity, Thank You and Vivaldi which step stops them. "There is
   no hook" is a valid answer if you can hear why.
6. Add a debug output that says for every rejected line which rule rejected it and
   how close it was.

**Keep:** at most four different hooks, and not everything is a hook. A wrong hook
is worse than none, because QLC+ takes hooks from the analysis at their word and
only guesses itself when the list is empty.

**Done when:** the Back In Black riff is found in most of its verses, at least
three of the four songs in the table have a hook that I recognise when you play me
the spans, and the songs that already had good hooks keep them.

---

## Shared rules

- Everything stays local and reproducible: the same song gives the same result.
- Values set by a person in the review (sections, roles, intensity, hooks) are
  never overwritten.
- Format, field names and schema stay as they are. QLC+ reads the result without
  a change.
- Raise the revision of the changed stages (`REVISION`, `SHOW_DATA`, or
  `CACHE_VERSION` if needed) so that old songs are offered an update. Beats and
  separation must not run again.
- The analysis must not take more than about 10 % longer. Running both rule sets
  only costs the labelling, not the models. Measure it.

## Tests

- One unit test per fix with small made-up data, next to the ones in
  `tests/test_showdata.py`: a pop song with 40 % electronic share, a verse with
  repeated vocal parts, a last drop with rolling bass, energy order, a riff with
  unsure pitches, a riff one step off, two and 16 notes per bar.
- Counter-tests: pads, drum loops and random notes still give no hook. The
  fixes must not turn a club song into a pop song.
- `evaluate_lightshow.py` against all references: no score may get worse without
  a reason you can name.

## At the end

1. Run all tests and show the result.
2. Analyse the library and the genre test songs again and export them into a
   **new** folder, so that the old export stays for comparison.
3. Give me a short table: song, what changed, better or worse. Name what you could
   not solve and which songs I should listen to, with times.
