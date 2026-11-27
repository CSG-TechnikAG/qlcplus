# Interactive tutorial

This folder contains the interactive QLC+ 4 (Qt Widgets) tutorial feature.

## Architecture

- `tutorialtypes.h` — language-neutral data model: chapters, steps,
  validators and enter actions.
- `tutorialcontent.cpp` — the actual chapter content. Chapter 1 is complete;
  chapters 2 and 3 are declared as locked levels so more content can be added
  without touching the engine.
- `tutorialmanager.cpp` — the step state machine. It starts/resumes chapters,
  prepares the tutorial workspace and stage, runs validators, persists
  progress and drives the floating UI.
- `tutorialprogress.cpp` — versioned JSON progress file. It is written
  atomically after every step and lives in the user's application data folder
  (`.../tutorial/progress.json`).
- `tutorialfixturefactory.cpp` — creates the example fixtures without opening
  dialogs. It is UI independent and unit tested.
- `tutorialutils.cpp` — pure helpers (fixture family detection, channel
  lookup and the logical fixture slot names used for automatic placement).
- `tutorialoverlay.cpp` — dimmed spotlight, animated information card and
  navigation buttons.
- `tutorial3dpanel.cpp` — floating live 3D stage view with task checklist,
  stage/truss summary and camera controls.
- `tutorialstartdialog.cpp` — level/chapter selection with progress bars.

The tutorial project is stored next to the progress file as
`tutorial/qlcplus-tutorial.qxw`. It is saved automatically after every step,
so a chapter can be paused and resumed later.

## Languages

Every tutorial string has an English and a German variant
(`Tutorial::Text`). The language is chosen from `QLCi18n` / the system locale,
so running QLC+ with `-l de_DE` shows the German tutorial.

## Adding a chapter

1. Add a `Tutorial::Chapter` in `tutorialcontent.cpp`.
2. Describe its steps. A step has a target key (resolved in
   `TutorialManager::resolveTarget`), an optional `Validator` and an optional
   `EnterAction`.
3. Add the target key to `resolveTarget` if it points to a widget that is not
   mapped yet.
4. Add validator tests in `ui/test/tutorial/tutorial_test.cpp`.

The engine deliberately keeps UI targets symbolic so content stays testable
and independent from concrete widget pointers.
