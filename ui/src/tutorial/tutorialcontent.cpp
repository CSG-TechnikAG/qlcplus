/*
  Q Light Controller Plus
  tutorialcontent.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QLocale>

#include "tutorialcontent.h"
#include "qlci18n.h"

using namespace Tutorial;

namespace
{

Step makeStep(const QString &id,
              const Text &title, const Text &body,
              const QString &target = QString(),
              Validator validator = Validator::None)
{
    Step step;
    step.id = id;
    step.title = title;
    step.body = body;
    step.target = target;
    step.validator = validator;
    return step;
}

QList<Step> chapter1Steps()
{
    QList<Step> steps;
    Step step;

    /* ---------------------------------------------------------------- */
    /* Welcome and interface tour (task 1: skippable walkthrough)        */
    /* ---------------------------------------------------------------- */
    step = makeStep("welcome",
        Text("Welcome to QLC+!",
             "Willkommen bei QLC+!"),
        Text("In this chapter you will learn the most important parts of QLC+ step by step. "
             "We will explore the workspace together, add three lamps and control them with the Simple Desk.\n\n"
             "Your progress is saved automatically, so you can take a break at any time. "
             "If you ever get stuck, feel free to ask questions. Alternatively, a small Skip option is available in the ⋯ menu.\n\n"
             "Let's start with a quick tour of the interface.",
             "In diesem Kapitel lernst du die wichtigsten Bereiche von QLC+ Schritt für Schritt kennen. "
             "Gemeinsam erkunden wir die Oberfläche, fügen drei Lampen hinzu und steuern sie mit der einfachen Arbeitsfläche.\n\n"
             "Dein Fortschritt wird automatisch gespeichert, du kannst also jederzeit eine Pause machen. "
             "Wenn du einmal nicht weiterkommst, frag uns gerne. Alternativ findest du im ⋯ -Menü eine kleine Überspringen-Option.\n\n"
             "Los geht's mit einer kurzen Tour durch die Oberfläche."));
    steps.append(step);

    step = makeStep("nav-rail",
        Text("This is your workspace",
             "Das ist deine Navigation"),
        Text("The bar on the left is your <b>navigation</b>. Every button opens a different part of QLC+:\n\n"
             "<b>Fixtures</b> — where you add and patch your lamps.<br>"
             "<b>Functions</b> — where you program what the lamps do.<br>"
             "<b>Shows</b> — where you arrange functions on a timeline.<br>"
             "<b>Virtual Console</b> — your remote control for the show.<br>"
             "<b>Simple Desk</b> — direct sliders for every DMX channel.<br>"
             "<b>Stage Geometry</b> and <b>3D Preview</b> — see and calibrate your stage.<br>"
             "<b>Inputs/Outputs</b> — where DMX interfaces are connected.\n\n"
             "We will visit each of them now.",
             "Die Leiste auf der linken Seite ist deine <b>Navigation</b>. Jeder Knopf öffnet einen anderen Bereich von QLC+:\n\n"
             "<b>Geräte</b> — hier fügst du deine Lampen hinzu und patcht sie.<br>"
             "<b>Funktionen</b> — hier programmierst du, was die Lampen tun.<br>"
             "<b>Shows</b> — hier kannst du zeitgesteuerte Lichtshows erstellen.<br>"
             "<b>Virtuelle Konsole</b> — hier kannst du deine Funktionen bedienen.<br>"
             "<b>Einfache Arbeitsfläche</b> — hier kannst du Lampen manuell steuern.<br>"
             "<b>Bühnengeometrie</b> und <b>3D-Vorschau</b> — hier siehst und kalibrierst du deine Bühne.<br>"
             "<b>Ein-/Ausgänge</b> — hier werden externe Geräte angeschlossen.\n\n"
             "Wir schauen uns jetzt jeden Bereich an."),
        "navRail");
    steps.append(step);

    step = makeStep("fixtures-page",
        Text("Fixtures — your lamps",
             "Geräte — deine Lampen"),
        Text("This is the <b>Fixtures</b> page. It lists every lamp in your project with its DMX universe and address. "
             "When you select a lamp, the panel on the right shows its channels and technical data.\n\n"
             "The <b>Fixture Monitor</b> (opened from the toolbar) shows the lamps from above. "
             "The 3D Preview later shows them in a real stage view.",
             "Das ist die Seite <b>Geräte</b>. Sie listet jede Lampe deines Projekts auf. "
             "Wenn du eine Lampe auswählst, zeigt das rechte Paneel ihre Kanäle und technischen Daten.\n\n"
             " "
             " "));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    step = makeStep("add-fixture-button",
        Text("Adding a fixture",
             "Ein Gerät hinzufügen"),
        Text("The <b>Add fixture</b> button opens the fixture browser. There you choose the manufacturer, "
             "the model and the DMX mode of your lamp. QLC+ knows thousands of fixture definitions.\n\n"
             "Don't add anything yet — we will do this together in a moment.",
             "Der Knopf <b>Gerät hinzufügen</b> öffnet den Gerätebrowser. Dort wählst du Hersteller, "
             "Modell, Adresse und DMX-Modus deiner Lampe. QLC+ kennt tausende Gerätedefinitionen.\n\n"
             "Füge noch nichts hinzu — wir machen das gleich gemeinsam."),
        "addFixtureButton");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    step = makeStep("functions-page",
        Text("Functions — what your lights do",
             "Funktionen — was deine Lampen tun"),
        Text("On the <b>Functions</b> page you create <b>scenes</b>: saved combinations of DMX values. "
             "A scene can turn lamps on, set colours or move a moving head to a position.\n\n"
             "Later chapters will use scenes to build the whole show. For now, just remember where they live.",
             "Auf der Seite <b>Funktionen</b> erstellst du <b>Szenen</b>: gespeicherte Kombinationen von DMX-Werten. "
             "Eine Szene kann Lampen einschalten, Farben setzen oder einen Moving Head auf eine Position fahren.\n\n"
             "In späteren Kapiteln bauen wir damit die ganze Show. Merke dir vorerst nur, wo sie zu finden sind."));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FunctionManager");
    steps.append(step);

    step = makeStep("shows-page",
        Text("Shows — the timeline",
             "Shows — die Zeitachse"),
        Text("The <b>Shows</b> page is a timeline for songs, theatre plays or any timed sequence. "
             "You drop functions onto tracks and decide when they start and stop.\n\n"
             "It is very powerful, but we don't need it in this first chapter.",
             "Die Seite <b>Shows</b> ist eine Zeitachse für Songs, Theaterstücke oder jede zeitgesteuerte Abfolge. "
             "Du legst Funktionen auf Spuren und bestimmst, wann sie starten und enden.\n\n"
             "Sie ist sehr mächtig, aber im ersten Kapitel brauchen wir sie noch nicht."));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "ShowManager");
    steps.append(step);

    step = makeStep("vc-page",
        Text("Virtual Console — your remote control",
             "Virtuelle Konsole — deine Fernbedienung"),
        Text("The <b>Virtual Console</b> turns your project into a control panel. "
             "Buttons, sliders and XY pads let you run the show without touching the programming pages.\n\n"
             "Think of it as the mixing desk for your light show.",
             "Die <b>Virtuelle Konsole</b> verwandelt dein Projekt in ein Bedienpult. "
             "Knöpfe, Regler und XY-Pads lassen dich die Show bedienen, ohne die Programmier-Seiten zu öffnen.\n\n"
             "Stell sie dir wie das Mischpult für deine Lichtshow vor."));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "VirtualConsole");
    steps.append(step);

    step = makeStep("simple-desk-page",
        Text("Simple Desk — direct DMX control",
             "Simple Desk — direkte DMX-Steuerung"),
        Text("The <b>Simple Desk</b> gives you a fader for every DMX channel. "
             "It is the fastest way to test a lamp and exactly what we will use in a moment.\n\n"
             "Values always go from <b>0</b> (off) to <b>255</b> (full).",
             "Der <b>Simple Desk</b> gibt dir einen Regler für jeden DMX-Kanal. "
             "Er ist der schnellste Weg, eine Lampe zu testen — und genau das nutzen wir gleich.\n\n"
             "Werte gehen immer von <b>0</b> (aus) bis <b>255</b> (voll)."));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("stage-geometry-page",
        Text("Stage Geometry — where the lamps are",
             "Bühnengeometrie — wo die Lampen stehen"),
        Text("On the <b>Stage Geometry</b> page you define the stage and the room size. "
             "Later you can calibrate moving heads here so QLC+ knows exactly where they point.\n\n"
             "It is optional for simple lamps, but very useful for moving heads.",
             "Auf der Seite <b>Bühnengeometrie</b> legst du Bühne und Raumgröße fest. "
             "Später kannst du hier Moving Heads kalibrieren, damit QLC+ genau weiß, wohin sie zeigen.\n\n"
             "Für einfache Lampen ist das optional, für Moving Heads aber sehr nützlich."));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "StageGeometry");
    steps.append(step);

    step = makeStep("preview3d-page",
        Text("3D Preview — see what the audience sees",
             "3D-Vorschau — sieh, was das Publikum sieht"),
        Text("The <b>3D Preview</b> shows your stage in three dimensions, including the light beams. "
             "It is a preview of the real output: if a lamp is dark here, it will be dark on stage too.\n\n"
             "You can orbit with the left mouse button, pan with the right button and zoom with the wheel. "
             "We will open a tutorial 3D window later so you can try it.",
             "Die <b>3D-Vorschau</b> zeigt deine Bühne dreidimensional, inklusive der Lichtkegel. "
             "Sie ist eine Vorschau der echten Ausgabe: Ist eine Lampe hier dunkel, ist sie auch auf der Bühne dunkel.\n\n"
             "Mit der linken Maustaste drehst du die Ansicht, mit der rechten verschiebst du sie und mit dem Rad zoomst du. "
             "Später öffnen wir ein Tutorial-3D-Fenster, damit du es ausprobieren kannst."));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "Preview3D");
    steps.append(step);

    step = makeStep("io-page",
        Text("Inputs/Outputs — the cable to the real world",
             "Ein-/Ausgänge — das Kabel zur echten Welt"),
        Text("On the <b>Inputs/Outputs</b> page you connect DMX interfaces, MIDI controllers and other devices. "
             "Every universe can be sent to one output.\n\n"
             "In chapter 3 we will connect a USB DMX adapter here. For now, no device is needed.",
             "Auf der Seite <b>Ein-/Ausgänge</b> verbindest du DMX-Interfaces, MIDI-Controller und andere Geräte. "
             "Jedes Universum kann an einen Ausgang gesendet werden.\n\n"
             "In Kapitel 3 schließen wir hier einen USB-DMX-Adapter an. Vorerst brauchen wir kein Gerät."));
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "InputOutputManager");
    steps.append(step);

    step = makeStep("command-bar",
        Text("New, Open and Save",
             "Neu, Öffnen und Speichern"),
        Text("The toolbar at the top contains the most common actions:\n\n"
             "<b>New</b> starts an empty project.<br>"
             "<b>Open</b> loads a saved project.<br>"
             "<b>Save</b> stores your project under its current name.\n\n"
             "Your tutorial project already has a name, so <b>Save</b> (or <b>Ctrl+S</b>) is all you need. "
             "We will practice saving at the end of this chapter.\n\n"
             "You can also see the <b>Design / Operate</b> switch on the right.",
             "Die Werkzeugleiste oben enthält die wichtigsten Aktionen:\n\n"
             "<b>Neu</b> startet ein leeres Projekt.<br>"
             "<b>Öffnen</b> lädt ein gespeichertes Projekt.<br>"
             "<b>Speichern</b> speichert dein Projekt unter dem aktuellen Namen.\n\n"
             "Dein Tutorial-Projekt hat bereits einen Namen, <b>Speichern</b> (oder <b>Strg+S</b>) genügt also. "
             "Am Ende dieses Kapitels üben wir das Speichern.\n\n"
             "Rechts siehst du außerdem den Umschalter <b>Design / Bedienung</b>."),
        "commandBar");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    step = makeStep("mode-switch",
        Text("Design and Operate mode",
             "Design- und Bedienmodus"),
        Text("QLC+ has two modes:\n\n"
             "<b>Design</b> — you can add lamps and edit functions. Use this while building the show.<br>"
             "<b>Operate</b> — editing is locked and the show runs. Use this during the performance.\n\n"
             "<b>Task:</b> switch to <b>Operate</b> once, then back to <b>Design</b>.",
             "QLC+ hat zwei Modi:\n\n"
             "<b>Design</b> — du kannst Lampen hinzufügen und Funktionen bearbeiten. Nutze ihn, während du die Show baust.<br>"
             "<b>Bedienung</b> — Bearbeiten ist gesperrt und die Show läuft. Nutze ihn während der Vorstellung.\n\n"
             "<b>Aufgabe:</b> Wechsle einmal in den <b>Bedienungsmodus</b> und wieder zurück in den <b>Design-Modus</b>."),
        "modeSwitch", Validator::ModeOperateThenDesign);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    step = makeStep("tour-finished",
        Text("Tour complete!",
             "Tour geschafft!"),
        Text("You now know where everything lives. Let's build your stage.\n\n"
             "In the next steps you will add a dimmer, an LED and a moving head, "
             "then control them from the Simple Desk.",
             "Du weißt jetzt, wo alles zu finden ist. Bauen wir deine Bühne!\n\n"
             "In den nächsten Schritten fügst du einen Dimmer, eine LED und einen Moving Head hinzu "
             "und steuerst sie anschließend mit dem Simple Desk."),
        "fixturesPage");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    /* ---------------------------------------------------------------- */
    /* Task 2: add a dimmer                                             */
    /* ---------------------------------------------------------------- */
    step = makeStep("add-dimmer",
        Text("Task: add a dimmer",
             "Aufgabe: Füge einen Dimmer hinzu"),
        Text("Let's add your first lamp — a dimmer called <b>{{dimmer}}</b>.\n\n"
             "1. Click <b>Add fixture</b>.<br>"
             "2. Choose the manufacturer <b>Generic</b> and the model <b>Generic Dimmer</b>.<br>"
             "3. Set the number of channels to <b>1</b>.<br>"
             "4. Enter the name <b>{{dimmer}}</b> and keep the suggested DMX address shown on the label.<br><br>"
             "All three values are checked: name, channel count and address. "
             "QLC+ will place the lamp on the stage for you as soon as it is added.",
             "Fügen wir deine erste Lampe hinzu — einen Dimmer namens <b>{{dimmer}}</b>.\n\n"
             "1. Klicke auf <b>Gerät hinzufügen</b>.<br>"
             "2. Wähle den Hersteller <b>Generic</b> und das Modell <b>Generic Dimmer</b>.<br>"
             "3. Stelle die Anzahl der Kanäle auf <b>1</b>.<br>"
             "4. Gib den Namen <b>{{dimmer}}</b> ein und übernimm die vorgeschlagene DMX-Adresse vom Label.<br><br>"
             "Alle drei Werte werden geprüft: Name, Kanalanzahl und Adresse. "
             "QLC+ stellt die Lampe automatisch auf die Bühne, sobald sie hinzugefügt ist."),
        "addFixtureButton", Validator::FixtureAdded);
    step.params.insert("kind", "dimmer");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    step.skippable = false;
    steps.append(step);

    step = makeStep("dimmer-added",
        Text("Your first lamp is on stage",
             "Deine erste Lampe steht auf der Bühne"),
        Text("Well done! The dimmer <b>{{dimmer}}</b> now has a DMX address and appears in the fixture list. "
             "The tutorial has placed it on the stage automatically, so the 3D view can show it later.\n\n"
             "A dimmer has one job: it controls the brightness of a lamp. "
             "0 means off, 255 means full brightness.",
             "Gut gemacht! Der Dimmer <b>{{dimmer}}</b> hat jetzt eine DMX-Adresse und erscheint in der Geräteliste. "
             "Das Tutorial hat ihn automatisch auf die Bühne gestellt, damit die 3D-Ansicht ihn später zeigen kann.\n\n"
             "Ein Dimmer hat eine Aufgabe: Er steuert die Helligkeit einer Lampe. "
             "0 bedeutet aus, 255 bedeutet volle Helligkeit."),
        "fixtureTree");
    step.params.insert("kind", "dimmer");
    step.params.insert("showFixtureLabel", true);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);
    step = makeStep("tutorial-3d",
        Text("See your stage in 3D",
             "Sieh deine Bühne in 3D"),
        Text("This window shows your stage, the truss cage and your first lamp. It stays open while we add more lamps. "
             "It shows the real DMX output while QLC+ is in <b>Operate</b> mode; in <b>Design</b> mode it shows a beam preview. "
             "Switch to Operate whenever you want to see the lamps react.\n\n"
             "<b>Task:</b> drag with the left mouse button to orbit and use the mouse wheel to zoom.",
             "Dieses Fenster zeigt deine Bühne, das Traversen-Gerüst und deine erste Lampe. Es bleibt geöffnet, während wir weitere Lampen hinzufügen. "
             "Es zeigt die echte DMX-Ausgabe, solange QLC+ im <b>Bedienungsmodus</b> ist; im <b>Design-Modus</b> siehst du eine Strahlvorschau. "
             "Wechsle in den Bedienungsmodus, wenn du die Lampen reagieren sehen willst.\n\n"
             "<b>Aufgabe:</b> Ziehe mit der linken Maustaste, um zu kreisen, und nutze das Mausrad zum Zoomen."),
        "tutorial3DPanel", Validator::CameraMoved);
    step.enter = EnterAction::Open3D;
    steps.append(step);

    step = makeStep("dimmer-operate",
        Text("Switch to Operate mode",
             "Wechsle in den Bedienungsmodus"),
        Text("The dimmer is patched. Before we use the Simple Desk, switch QLC+ to <b>Operate</b> mode.\n\n"
             "In Operate mode the show runs, editing is locked and the 3D window shows the real lamp output.\n\n"
             "<b>Task:</b> click <b>Operate</b> in the mode switch.",
             "Der Dimmer ist gepatcht. Bevor wir den Simple Desk benutzen, wechsle QLC+ in den <b>Bedienungsmodus</b>.\n\n"
             "Im Bedienungsmodus läuft die Show, das Bearbeiten ist gesperrt und das 3D-Fenster zeigt die echte Lampenausgabe.\n\n"
             "<b>Aufgabe:</b> Klicke im Modusschalter auf <b>Bedienung</b>."),
        "modeSwitch", Validator::ModeOperate);
    steps.append(step);

    /* ---------------------------------------------------------------- */
    /* Task 3: control the dimmer in the Simple Desk                    */
    /* ---------------------------------------------------------------- */
    step = makeStep("dimmer-on",
        Text("Task: switch the dimmer on",
             "Aufgabe: Schalte den Dimmer ein"),
        Text("We are now on the <b>Simple Desk</b>. Find the console of <b>{{dimmer}}</b> and move its fader up a little. "
             "Any value above 0 is fine — the lamp is now on.\n\n"
             "You can also type a value into the small number field next to the fader.",
             "Wir sind jetzt im <b>Simple Desk</b>. Suche die Konsole von <b>{{dimmer}}</b> und schiebe den Regler ein Stück nach oben. "
             "Jeder Wert über 0 ist in Ordnung — die Lampe ist jetzt an.\n\n"
             "Du kannst den Wert auch direkt in das kleine Zahlenfeld neben dem Regler eintippen."),
        "dimmerSlider", Validator::SimpleDeskAbove);
    step.params.insert("kind", "dimmer");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    step.enterParams.insert("resetDesk", true);
    steps.append(step);

    step = makeStep("dimmer-127",
        Text("Task: set the dimmer to 127",
             "Aufgabe: Stelle den Dimmer auf 127"),
        Text("DMX values always go from <b>0</b> to <b>255</b>. The middle is <b>127</b> — about 50% brightness.\n\n"
             "For this task the number field is locked. Use the <b>fader</b> to find exactly <b>127</b>.\n\n"
             "<b>Task:</b> set <b>{{dimmer}}</b> to exactly <b>127</b>.",
             "DMX-Werte gehen immer von <b>0</b> bis <b>255</b>. Die Mitte ist <b>127</b> — etwa 50% Helligkeit.\n\n"
             "Für diese Aufgabe ist das Zahlenfeld gesperrt. Nutze den <b>Regler</b>, um genau <b>127</b> zu treffen.\n\n"
             "<b>Aufgabe:</b> Stelle <b>{{dimmer}}</b> auf genau <b>127</b>."),
        "dimmerSlider", Validator::SimpleDeskEquals);
    step.params.insert("kind", "dimmer");
    step.params.insert("value", 127);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("dimmer-input",
        Text("Task: use the number field",
             "Aufgabe: Nutze das Zahlenfeld"),
        Text("That was really annoying, wasn't it? Click the number above the fader and see what happens.\n\n"
             "Now the fader is locked and only the <b>number field</b> works. This is handy for exact values.\n\n"
             "<b>Task:</b> set <b>{{dimmer}}</b> to exactly <b>100</b> using the number field.",
             "Das war doch echt nervig, oder? Klick mal die Zahl über dem Regler an und schau, was passiert.\n\n"
             "Jetzt ist der Regler gesperrt und nur das <b>Zahlenfeld</b> funktioniert. Für genaue Werte ist das sehr praktisch.\n\n"
             "<b>Aufgabe:</b> Stelle <b>{{dimmer}}</b> über das Zahlenfeld auf genau <b>100</b>."),
        "dimmerValueInput", Validator::SimpleDeskEquals);
    step.params.insert("kind", "dimmer");
    step.params.insert("value", 100);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("dimmer-reset",
        Text("Task: reset the dimmer channel",
             "Aufgabe: Setze den Dimmer-Kanal zurück"),
        Text("A reset returns a channel to 0 and releases it from the Simple Desk. "
             "The small <b>x</b> at the bottom of the channel does exactly that.\n\n"
             "<b>Task:</b> reset the dimmer channel of <b>{{dimmer}}</b>.",
             "Ein Reset setzt einen Kanal auf 0 zurück und gibt ihn im Simple Desk frei. "
             "Das kleine <b>x</b> unter dem Kanal macht genau das.\n\n"
             "<b>Aufgabe:</b> Setze den Dimmer-Kanal von <b>{{dimmer}}</b> zurück."),
        "dimmerReset", Validator::SimpleDeskReset);
    step.params.insert("kind", "dimmer");
    step.params.insert("channel", "intensity");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("dimmer-design",
        Text("Back to Design mode",
             "Zurück in den Design-Modus"),
        Text("The dimmer exercises are done. Switch back to <b>Design</b> mode before adding the next lamp.\n\n"
             "In Design mode you can patch fixtures and edit the show. Operate mode protects the running show from accidental edits.\n\n"
             "<b>Task:</b> click <b>Design</b> in the mode switch.",
             "Die Dimmer-Übungen sind geschafft. Wechsle zurück in den <b>Design-Modus</b>, bevor du die nächste Lampe hinzufügst.\n\n"
             "Im Design-Modus kannst du Geräte patchen und die Show bearbeiten. Der Bedienungsmodus schützt die laufende Show vor versehentlichen Änderungen.\n\n"
             "<b>Aufgabe:</b> Klicke im Modusschalter auf <b>Design</b>."),
        "modeSwitch", Validator::ModeDesign);
    steps.append(step);

    /* ---------------------------------------------------------------- */
    /* Task 4: add an LED                                                */
    /* ---------------------------------------------------------------- */
    step = makeStep("add-led",
        Text("Task: add an LED",
             "Aufgabe: Füge eine LED hinzu"),
        Text("Now add a colour-changing LED called <b>{{led}}</b>.\n\n"
             "1. Go to <b>Fixtures</b> and click <b>Add fixture</b>.<br>"
             "2. Choose manufacturer <b>Varytec</b> and model <b>LED Typhoon PAR Outdoor (12x10)</b>.<br>"
             "3. Switch the <b>mode</b> to <b>8 channel</b>. A fixture mode defines which channels the lamp uses — this one has red, green, blue, white, amber and UV.<br>"
             "4. Enter the name <b>{{led}}</b> and keep the suggested DMX address from the label.<br><br>"
             "The label checks all three values: name, 8 channels and address.",
             "Füge jetzt eine farbwechselnde LED namens <b>{{led}}</b> hinzu.\n\n"
             "1. Gehe zu <b>Geräte</b> und klicke auf <b>Gerät hinzufügen</b>.<br>"
             "2. Wähle Hersteller <b>Varytec</b> und Modell <b>LED Typhoon PAR Outdoor (12x10)</b>.<br>"
             "3. Wechsle den <b>Modus</b> auf <b>8 channel</b>. Ein Gerätemodus legt fest, welche Kanäle die Lampe nutzt — dieser hat Rot, Grün, Blau, Weiß, Amber und UV.<br>"
             "4. Gib den Namen <b>{{led}}</b> ein und übernimm die vorgeschlagene DMX-Adresse vom Label.<br><br>"
             "Das Label prüft alle drei Werte: Name, 8 Kanäle und Adresse."),
        "addFixtureButton", Validator::FixtureAdded);
    step.params.insert("kind", "led");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    step.skippable = false;
    steps.append(step);

    step = makeStep("led-added",
        Text("An LED has many channels",
             "Eine LED hat viele Kanäle"),
        Text("Great! The LED <b>{{led}}</b> is now part of your stage.\n\n"
             "Unlike a dimmer, an LED has separate channels for <b>red, green, blue, white, amber</b> and <b>UV</b>. "
             "Mix them to create any colour. Later, scenes will store these colours for you.",
             "Super! Die LED <b>{{led}}</b> gehört jetzt zu deiner Bühne.\n\n"
             "Anders als ein Dimmer hat eine LED eigene Kanäle für <b>Rot, Grün, Blau, Weiß, Amber</b> und <b>UV</b>. "
             "Mische sie, um jede Farbe zu erzeugen. Später speichern Szenen diese Farben für dich."),
        "fixtureTree");
    step.params.insert("kind", "led");
    step.params.insert("showFixtureLabel", true);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    step = makeStep("led-operate",
        Text("Switch to Operate mode",
             "Wechsle in den Bedienungsmodus"),
        Text("The LED is patched. Switch to <b>Operate</b> mode before we explore its channels in the Simple Desk.\n\n"
             "This time try to find the mode switch yourself — it is the same switch you used for the dimmer.\n\n"
             "<b>Task:</b> click <b>Operate</b> in the mode switch.",
             "Die LED ist gepatcht. Wechsle in den <b>Bedienungsmodus</b>, bevor wir ihre Kanäle im Simple Desk erkunden.\n\n"
             "Versuche diesmal, den Modusschalter selbst zu finden — es ist derselbe wie beim Dimmer.\n\n"
             "<b>Aufgabe:</b> Klicke im Modusschalter auf <b>Bedienung</b>."),
        "modeSwitch", Validator::ModeOperate);
    steps.append(step);

    /* ---------------------------------------------------------------- */
    /* Task 5: explore the LED channels                                 */
    /* ---------------------------------------------------------------- */
    step = makeStep("group-view",
        Text("Task: group the channels",
             "Aufgabe: Gruppiere die Kanäle"),
        Text("The Simple Desk can show either all 512 DMX channels or one console per fixture. "
             "Grouping is much easier once you have more than one lamp.\n\n"
             "<b>Task:</b> click the <b>folder</b> button in the Simple Desk toolbar to switch to the grouped view.",
             "Der Simple Desk kann entweder alle 512 DMX-Kanäle oder eine Konsole pro Gerät anzeigen. "
             "Gruppiert ist es viel übersichtlicher, sobald du mehr als eine Lampe hast.\n\n"
             "<b>Aufgabe:</b> Klicke in der Simple-Desk-Werkzeugleiste auf den <b>Ordner</b>-Knopf, um zur gruppierten Ansicht zu wechseln."),
        "simpleDeskViewMode", Validator::GroupedView);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("led-channels",
        Text("The LED console",
             "Die LED-Konsole"),
        Text("Now each lamp has its own console. The LED <b>{{led}}</b> shows its channels side by side:\n\n"
             "<b>R, G, B</b> — the primary colours.<br>"
             "<b>W, A, UV</b> — white, amber and ultraviolet.<br>"
             "<b>Dimmer</b> — the master brightness of the LED.\n\n"
             "Try moving a few faders and watch how the colour changes.",
             "Jetzt hat jede Lampe ihre eigene Konsole. Die LED <b>{{led}}</b> zeigt ihre Kanäle nebeneinander:\n\n"
             "<b>R, G, B</b> — die Grundfarben.<br>"
             "<b>W, A, UV</b> — Weiß, Amber und Ultraviolett.<br>"
             "<b>Dimmer</b> — die Gesamthelligkeit der LED.\n\n"
             "Bewege ein paar Regler und beobachte, wie sich die Farbe ändert."),
        "ledConsole");
    steps.append(step);

    step = makeStep("led-dimmer",
        Text("Task: turn on the LED",
             "Aufgabe: Schalte die LED ein"),
        Text("The LED needs its <b>Dimmer</b> channel open before the colours can be seen.\n\n"
             "<b>Task:</b> raise the <b>Dimmer</b> channel of <b>{{led}}</b> above 0.",
             "Die LED braucht einen offenen <b>Dimmer</b>-Kanal, bevor die Farben sichtbar werden.\n\n"
             "<b>Aufgabe:</b> Ziehe den <b>Dimmer</b>-Kanal von <b>{{led}}</b> über 0."),
        "ledDimmerSlider", Validator::SimpleDeskAbove);
    step.params.insert("kind", "led");
    step.params.insert("channel", "intensity");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("led-colours",
        Text("Task: try different colours",
             "Aufgabe: Probiere verschiedene Farben"),
        Text("Let's paint with light. Try at least <b>three different colours</b> on <b>{{led}}</b>:\n\n"
             "• Only red at full — a warm red.<br>"
             "• Red and green — yellow.<br>"
             "• Blue and a little white — a cool light blue.<br><br>"
             "Any combination counts. The tutorial notices each new colour you create.",
             "Malen wir mit Licht. Probiere mindestens <b>drei verschiedene Farben</b> auf <b>{{led}}</b>:\n\n"
             "• Nur Rot auf voll — ein warmes Rot.<br>"
             "• Rot und Grün — Gelb.<br>"
             "• Blau und etwas Weiß — ein kühles Hellblau.<br><br>"
             "Jede Kombination zählt. Das Tutorial erkennt jede neue Farbe, die du erzeugst."),
        "ledConsole", Validator::LedColours);
    step.params.insert("kind", "led");
    step.params.insert("count", 3);
    steps.append(step);

    step = makeStep("led-clear",
        Text("Task: clear all channels",
             "Aufgabe: Lösche alle Kanäle"),
        Text("Before we move on, let's clear the desk. The red <b>X</b> in the Simple Desk toolbar resets every channel of the current universe.\n\n"
             "<b>Task:</b> click <b>Reset universe</b> so all lamps go back to 0.",
             "Bevor wir weitermachen, räumen wir den Desk auf. Das rote <b>X</b> in der Simple-Desk-Werkzeugleiste setzt alle Kanäle des aktuellen Universums zurück.\n\n"
             "<b>Aufgabe:</b> Klicke auf <b>Universum zurücksetzen</b>, damit alle Lampen wieder auf 0 gehen."),
        "simpleDeskReset", Validator::AllChannelsReset);
    steps.append(step);

    step = makeStep("led-design",
        Text("Back to Design mode",
             "Zurück in den Design-Modus"),
        Text("The LED exercises are done. Switch back to <b>Design</b> mode before adding the moving head.\n\n"
             "From now on you know the pattern: design and patch in <b>Design</b>, control the lamps in <b>Operate</b>.\n\n"
             "<b>Task:</b> click <b>Design</b> in the mode switch.",
             "Die LED-Übungen sind geschafft. Wechsle zurück in den <b>Design-Modus</b>, bevor du den Moving Head hinzufügst.\n\n"
             "Ab jetzt kennst du das Muster: Im <b>Design-Modus</b> patchen und bearbeiten, im <b>Bedienungsmodus</b> die Lampen steuern.\n\n"
             "<b>Aufgabe:</b> Klicke im Modusschalter auf <b>Design</b>."),
        "modeSwitch", Validator::ModeDesign);
    steps.append(step);

    /* ---------------------------------------------------------------- */
    /* Task 6: add a moving head                                        */
    /* ---------------------------------------------------------------- */
    step = makeStep("add-movinghead",
        Text("Task: add a moving head",
             "Aufgabe: Füge einen Moving Head hinzu"),
        Text("<b>Varytec</b> · <b>Hero Spot 90</b> · Mode <b>16 Channel</b>\n\n"
             "The label shows the name, channel count and address to use. "
             "There is nothing else to configure for this step.",
             "<b>Varytec</b> · <b>Hero Spot 90</b> · Modus <b>16 Channel</b>\n\n"
             "Das Label zeigt Name, Kanalanzahl und Adresse. "
             "Für diesen Schritt ist sonst nichts weiter einzustellen."),
        "addFixtureButton", Validator::FixtureAdded);
    step.params.insert("kind", "movingHead");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    step.skippable = false;
    steps.append(step);

    step = makeStep("movinghead-added",
        Text("A lamp that can move",
             "Eine Lampe, die sich bewegen kann"),
        Text("Excellent — the moving head <b>{{movingHead}}</b> is on the stage.\n\n"
             "A moving head has two motors: <b>Pan</b> turns it left and right, <b>Tilt</b> moves it up and down. "
             "It also has a dimmer, a shutter and colour/gobo wheels. In the next step you will drive it yourself.",
             "Ausgezeichnet — der Moving Head <b>{{movingHead}}</b> steht auf der Bühne.\n\n"
             "Ein Moving Head hat zwei Motoren: <b>Pan</b> dreht ihn nach links und rechts, <b>Tilt</b> bewegt ihn nach oben und unten. "
             "Außerdem hat er einen Dimmer, einen Shutter und Farb-/Gobo-Räder. Im nächsten Schritt steuerst du ihn selbst."),
        "fixtureTree");
    step.params.insert("kind", "movingHead");
    step.params.insert("showFixtureLabel", true);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    /* ---------------------------------------------------------------- */
    /* Task 7: control the moving head                                  */
    /* ---------------------------------------------------------------- */
    step = makeStep("movinghead-dimmer",
        Text("Task: turn on the moving head",
             "Aufgabe: Schalte den Moving Head ein"),
        Text("Find the <b>Dimmer</b> channel of <b>{{movingHead}}</b> in the Simple Desk and raise it above 0.\n\n"
             "The colour wheel only becomes visible when the lamp has brightness. "
             "The shutter is still closed for now; you will open it in the next step.",
             "Suche den <b>Dimmer</b>-Kanal von <b>{{movingHead}}</b> im Simple Desk und ziehe ihn über 0.\n\n"
             "Das Farbrad wird erst sichtbar, wenn die Lampe Helligkeit hat. "
             "Der Shutter ist vorerst noch geschlossen; du öffnest ihn im nächsten Schritt."),
        "movingHeadDimmerSlider", Validator::SimpleDeskAbove);
    step.params.insert("kind", "movingHead");
    step.params.insert("channel", "intensity");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("movinghead-shutter",
        Text("Task: open the shutter",
             "Aufgabe: Öffne den Shutter"),
        Text("The dimmer alone does not make light: the <b>Shutter</b> must let it through. "
             "Raise the shutter channel above its closed range — either to <b>Open</b> or to a "
             "<b>Strobe</b> value if you want the head to flash.\n\n"
             "Many moving heads also use this channel for their strobe effect. If the lamp stays dark "
             "even with the dimmer up, check the shutter first.\n\n"
             "Tip: switch to <b>Operate</b> mode to see the real output in the tutorial 3D window.",
             "Der Dimmer allein erzeugt noch kein Licht: Der <b>Shutter</b> muss es durchlassen. "
             "Ziehe den Shutter-Kanal über seinen geschlossenen Bereich — entweder auf <b>Open</b> oder "
             "auf einen <b>Strobe</b>-Wert, wenn der Kopf blinken soll.\n\n"
             "Viele Moving Heads nutzen diesen Kanal auch für ihren Strobe-Effekt. Bleibt die Lampe trotz "
             "hochgezogenem Dimmer dunkel, prüfe zuerst den Shutter.\n\n"
             "Tipp: Wechsle in den <b>Bedienungsmodus</b>, um die echte Ausgabe im 3D-Tutorialfenster zu sehen."),
        "movingHeadShutterSlider", Validator::SimpleDeskAbove);
    step.params.insert("kind", "movingHead");
    step.params.insert("channel", "shutter");
    step.params.insert("min", 4);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("movinghead-color-slider",
        Text("Task: use the colour wheel slider",
             "Aufgabe: Nutze den Farbrad-Regler"),
        Text("The <b>Color</b> channel is the moving head's colour wheel. "
             "Use its <b>slider</b> to move to a colour.\n\n"
             "The slider is the only control available for this step.",
             "Der <b>Color</b>-Kanal ist das Farbrad des Moving Heads. "
             "Nutze seinen <b>Regler</b>, um eine Farbe anzuwählen.\n\n"
             "Für diesen Schritt ist nur der Regler verfügbar."),
        "movingHeadColorSlider", Validator::SimpleDeskAbove);
    step.params.insert("kind", "movingHead");
    step.params.insert("channel", "colour");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("movinghead-color-preset",
        Text("Task: pick a colour with the channel icon",
             "Aufgabe: Wähle eine Farbe über das Kanal-Symbol"),
        Text("Now the slider is locked. Click the small <b>channel icon</b> above the colour fader "
             "to open the click-and-go colour list, then choose a <b>different colour</b>.\n\n"
             "This is often faster than moving a slider.",
             "Jetzt ist der Regler gesperrt. Klicke auf das kleine <b>Kanal-Symbol</b> über dem Farbregler, "
             "um die Click-and-Go-Farb liste zu öffnen, und wähle eine <b>andere Farbe</b>.\n\n"
             "Das ist oft schneller, als einen Regler zu bewegen."),
        "movingHeadColorPreset", Validator::SimpleDeskChanged);
    step.params.insert("kind", "movingHead");
    step.params.insert("channel", "colour");
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "SimpleDesk");
    steps.append(step);

    step = makeStep("movinghead-control",
        Text("Task: move the moving head",
             "Aufgabe: Bewege den Moving Head"),
        Text("In the Simple Desk, find the console of <b>{{movingHead}}</b>. "
             "The <b>Pan</b>/<b>Pan Fine</b> and <b>Tilt</b>/<b>Tilt Fine</b> faders aim the head.\n\n"
             "<b>Task:</b> move Pan and Tilt a few times so you can see the head turn. "
             "If you want to see a beam, also raise the dimmer.",
             "Suche im Simple Desk die Konsole von <b>{{movingHead}}</b>. "
             "Mit den Reglern <b>Pan</b>/<b>Pan Fine</b> und <b>Tilt</b>/<b>Tilt Fine</b> richtest du den Kopf aus.\n\n"
             "<b>Aufgabe:</b> Bewege Pan und Tilt ein paar Mal, damit du siehst, wie sich der Kopf dreht. "
             "Wenn du einen Lichtkegel sehen möchtest, ziehe auch den Dimmer hoch."),
        "movingHeadMoveChannels", Validator::MovingHeadMoves);
    step.params.insert("kind", "movingHead");
    step.params.insert("count", 3);
    steps.append(step);

    step = makeStep("movinghead-clear",
        Text("Task: clear all channels",
             "Aufgabe: Lösche alle Kanäle"),
        Text("Perfect. Let's park the moving head and clear the desk again.\n\n"
             "<b>Task:</b> click <b>Reset universe</b> (the red X) so every channel returns to 0.",
             "Perfekt. Parken wir den Moving Head und räumen den Desk wieder auf.\n\n"
             "<b>Aufgabe:</b> Klicke auf <b>Universum zurücksetzen</b> (das rote X), damit alle Kanäle auf 0 zurückgehen."),
        "simpleDeskReset", Validator::AllChannelsReset);
    steps.append(step);

    /* ---------------------------------------------------------------- */
    /* Task 8: 3D, more lamps and save                                  */
    /* ---------------------------------------------------------------- */
    step = makeStep("add-more-lamps",
        Text("Let's fill the stage",
             "Füllen wir die Bühne"),
        Text("A real stage needs more than three lamps. QLC+ can complete your rig for you:\n\n"
             "• <b>3 dimmers</b> at the front, facing the stage.<br>"
             "• <b>3 LEDs on the left</b> and <b>3 LEDs on the right</b> truss, facing down.<br>"
             "• <b>2 moving heads</b> at the front.\n\n"
             "The three lamps you added earlier are already part of this setup. The button below only adds the missing slots.",
             "Eine echte Bühne braucht mehr als drei Lampen. QLC+ kann dein Rig für dich vervollständigen:\n\n"
             "• <b>3 Dimmer</b> vorne, zur Bühne ausgerichtet.<br>"
             "• <b>3 LEDs links</b> und <b>3 LEDs rechts</b> an der Traverse, nach unten strahlend.<br>"
             "• <b>2 Moving Heads</b> vorne.\n\n"
             "Die drei zuvor hinzugefügten Lampen sind bereits Teil dieses Aufbaus. Der Knopf unten ergänzt nur die fehlenden Plätze."),
        "fixtureTree", Validator::ManualAction);
    step.actionText = Text("Add the remaining lamps", "Restliche Lampen hinzufügen");
    step.action = EnterAction::AddExampleFixtures;
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    step.skippable = false;
    steps.append(step);

    step = makeStep("save-project",
        Text("Task: save your project",
             "Aufgabe: Speichere dein Projekt"),
        Text("Your project already has a name, so saving is easy: click <b>Save</b> in the toolbar or press <b>Ctrl+S</b>. "
             "Please use <b>Save</b>, not <b>Save As</b> — the tutorial only needs the normal save.\n\n"
             "Your tutorial progress is stored automatically, but a real project save is still a good habit.",
             "Dein Projekt hat bereits einen Namen, Speichern ist also einfach: Klicke in der Werkzeugleiste auf <b>Speichern</b> oder drücke <b>Strg+S</b>. "
             "Bitte nutze <b>Speichern</b>, nicht <b>Speichern unter</b> — das Tutorial braucht nur das normale Speichern.\n\n"
             "Dein Tutorial-Fortschritt wird automatisch gespeichert, aber ein echtes Projekt-Speichern ist trotzdem eine gute Gewohnheit."),
        "saveAction", Validator::ProjectSaved);
    step.enter = EnterAction::SwitchPage;
    step.enterParams.insert("page", "FixtureManager");
    steps.append(step);

    step = makeStep("chapter1-complete",
        Text("Chapter 1 complete!",
             "Kapitel 1 geschafft!"),
        Text("Congratulations! You have built a complete stage: three dimmers at the front, "
             "three LEDs on each side truss and two moving heads. You controlled the first lamps from the Simple Desk.\n\n"
             "<b>Chapter 2</b> will show you how to program what the lamps do: scenes, colours and your first "
             "Virtual Console buttons. You will make the lamps dance to your own show.\n\n"
             "Remember to save your project before you continue. See you in chapter 2!",
             "Herzlichen Glückwunsch! Du hast eine komplette Bühne gebaut: drei Dimmer vorne, "
             "je drei LEDs an den Seiten-Traversen und zwei Moving Heads. Die ersten Lampen hast du im Simple Desk gesteuert.\n\n"
             "<b>Kapitel 2</b> zeigt dir, wie du programmierst, was die Lampen tun: Szenen, Farben und deine ersten "
             "Knöpfe auf der Virtuellen Konsole. Du bringst die Lampen zum Tanzen.\n\n"
             "Denk daran, dein Projekt zu speichern, bevor du weitermachst. Bis Kapitel 2!"));
    step.completion = true;
    steps.append(step);

    return steps;
}

} // namespace

namespace TutorialContent
{

QList<Tutorial::Chapter> chapters()
{
    QList<Tutorial::Chapter> list;

    Tutorial::Chapter chapter1;
    chapter1.id = QStringLiteral("chapter1");
    chapter1.title = Text("Chapter 1 — Meet QLC+ and build your stage",
                          "Kapitel 1 — Lerne QLC+ kennen und baue deine Bühne");
    chapter1.subtitle = Text("Take a tour of the workspace, add your first lamps and control them with the Simple Desk.",
                             "Erkunde die Oberfläche, füge deine ersten Lampen hinzu und steuere sie mit dem Simple Desk.");
    chapter1.steps = chapter1Steps();
    chapter1.implemented = true;
    list.append(chapter1);

    Tutorial::Chapter chapter2;
    chapter2.id = QStringLiteral("chapter2");
    chapter2.title = Text("Chapter 2 — Program your first light show",
                          "Kapitel 2 — Programmiere deine erste Lightshow");
    chapter2.subtitle = Text("Scenes, colours, the Virtual Console and a complete combination task.",
                             "Szenen, Farben, die Virtuelle Konsole und eine große Kombinationsaufgabe.");
    chapter2.implemented = false;
    list.append(chapter2);

    Tutorial::Chapter chapter3;
    chapter3.id = QStringLiteral("chapter3");
    chapter3.title = Text("Chapter 3 — Control real lamps",
                          "Kapitel 3 — Steuere echte Lampen");
    chapter3.subtitle = Text("Connect a DMX interface and send your show to the real world.",
                             "Schließe ein DMX-Interface an und sende deine Show in die echte Welt.");
    chapter3.implemented = false;
    list.append(chapter3);

    return list;
}

int indexOfChapter(const QString &id)
{
    const QList<Tutorial::Chapter> list = chapters();
    for (int i = 0; i < list.count(); i++)
    {
        if (list.at(i).id == id)
            return i;
    }
    return -1;
}

bool isGermanLanguage()
{
    QString locale = QLCi18n::defaultLocale();
    if (locale.isEmpty() == true)
        locale = QLocale::system().name();
    return locale.trimmed().toLower().startsWith("de");
}

QString text(const Tutorial::Text &value)
{
    return value.get(isGermanLanguage());
}

} // namespace TutorialContent
