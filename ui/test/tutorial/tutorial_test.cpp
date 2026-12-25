/*
  Q Light Controller Plus - Unit test
  tutorial_test.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QDir>
#include <QFile>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QComboBox>
#include <QSet>
#include <QToolButton>
#include <QMenu>
#include <QTemporaryDir>
#include <QtTest>

#include "tutorial_test.h"
#include "tutorialcontent.h"
#include "tutorialfixturefactory.h"
#include "tutorialmanager.h"
#include "tutorialprogress.h"
#include "tutorialstartdialog.h"
#include "tutorialoverlay.h"
#include "tutorialfixturelabel.h"
#include "tutorialutils.h"
#include "appcard.h"
#include "theme.h"
#include "fixturescene.h"
#include "preview3dview.h"
#include "qlci18n.h"
#include "qlcfile.h"
#include "qlcfixturedef.h"
#include "qlcfixturedefcache.h"
#include "qlcfixturemode.h"
#include "qlccapability.h"
#include "qlcchannel.h"
#include "fixture.h"
#include "doc.h"
#include "monitorproperties.h"
#include "scene.h"
#include "scenevalue.h"

#include "../../../engine/test/common/resource_paths.h"

using namespace Tutorial;
using namespace TutorialUtils;

void Tutorial_Test::initTestCase()
{
    m_doc = new Doc(this);

    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(m_doc->fixtureDefCache()->loadMap(dir) == true);
}

void Tutorial_Test::cleanupTestCase()
{
    delete m_doc;
}

void Tutorial_Test::chapterContent()
{
    const QList<Chapter> chapters = TutorialContent::chapters();
    QCOMPARE(chapters.count(), 3);
    QVERIFY(chapters.at(0).implemented == true);
    QVERIFY(chapters.at(1).implemented == true);
    QVERIFY(chapters.at(2).implemented == false);

    const Chapter &chapter = chapters.at(0);
    QCOMPARE(chapter.steps.count(), 43);
    QCOMPARE(chapter.steps.first().id, QString("welcome"));
    QVERIFY(chapter.steps.last().completion == true);

    QSet<QString> ids;
    for (const Step &step : chapter.steps)
    {
        QVERIFY2(step.id.isEmpty() == false, "Every step needs an id");
        QVERIFY2(ids.contains(step.id) == false, qPrintable("Duplicate step id: " + step.id));
        ids.insert(step.id);

        QVERIFY2(step.title.isEmpty() == false, qPrintable("Missing title: " + step.id));
        QVERIFY2(step.body.isEmpty() == false, qPrintable("Missing body: " + step.id));
        QVERIFY2(step.title.de.isEmpty() == false, qPrintable("Missing German title: " + step.id));
        QVERIFY2(step.body.de.isEmpty() == false, qPrintable("Missing German body: " + step.id));
        QVERIFY2(step.title.en.isEmpty() == false, qPrintable("Missing English title: " + step.id));
        QVERIFY2(step.body.en.isEmpty() == false, qPrintable("Missing English body: " + step.id));
    }

    /* The three fixture creation steps explain the lamp, the search bar and
     * that the tree folders are the brands. The dimmer model is "Generic". */
    for (const Step &step : chapter.steps)
    {
        if (step.id != "add-dimmer" && step.id != "add-led" && step.id != "add-movinghead")
            continue;
        QVERIFY2(step.body.en.contains("search bar", Qt::CaseInsensitive),
                 qPrintable("Missing search bar hint: " + step.id));
        QVERIFY2(step.body.en.contains("folders", Qt::CaseInsensitive),
                 qPrintable("Missing brand folders hint: " + step.id));
        QVERIFY2(step.body.en.contains("brands", Qt::CaseInsensitive),
                 qPrintable("Missing brands hint: " + step.id));
        QVERIFY2(step.body.de.contains("Suchleiste", Qt::CaseInsensitive),
                 qPrintable("Missing German search hint: " + step.id));
        QVERIFY2(step.body.de.contains("Ordner", Qt::CaseInsensitive),
                 qPrintable("Missing German folders hint: " + step.id));
        QVERIFY2(step.body.de.contains("Marken", Qt::CaseInsensitive),
                 qPrintable("Missing German brands hint: " + step.id));
    }
    for (const Step &step : chapter.steps)
    {
        if (step.id == "add-dimmer")
        {
            QVERIFY(step.body.en.contains("model <b>Generic</b>"));
            QVERIFY(step.body.en.contains("A <b>dimmer</b> is the simplest kind of lamp"));
            QVERIFY(step.body.en.contains("Generic Dimmer") == false);
            QVERIFY(step.body.de.contains("Generic Dimmer") == false);
            QVERIFY(step.body.de.contains("Modell <b>Generic</b>"));
        }
        else if (step.id == "add-led")
        {
            QVERIFY(step.body.en.contains("An <b>LED</b> is a lamp with separate colour channels"));
            QVERIFY(step.body.de.contains("Eine <b>LED</b> ist eine Lampe mit eigenen Farbkanälen"));
        }
        else if (step.id == "add-movinghead")
        {
            QVERIFY(step.body.en.contains("A <b>moving head</b> is a motorised lamp"));
            QVERIFY(step.body.de.contains("Ein <b>Moving Head</b> ist eine motorisierte Lampe"));
        }
    }

    /* The tasks from the goal document must all be represented. */
    QVERIFY(ids.contains("welcome"));
    QVERIFY(ids.contains("tutorial-3d"));
    QVERIFY(ids.contains("dimmer-operate"));
    QVERIFY(ids.contains("dimmer-design"));
    QVERIFY(ids.contains("add-dimmer"));
    QVERIFY(ids.contains("dimmer-on"));
    QVERIFY(ids.contains("dimmer-127"));
    QVERIFY(ids.contains("dimmer-input"));
    QVERIFY(ids.contains("dimmer-reset"));
    QVERIFY(ids.contains("add-led"));
    QVERIFY(ids.contains("led-operate"));
    QVERIFY(ids.contains("led-channels"));
    QVERIFY(ids.contains("led-dimmer"));
    QVERIFY(ids.contains("led-colours"));
    QVERIFY(ids.contains("led-clear"));
    QVERIFY(ids.contains("led-design"));
    QVERIFY(ids.contains("add-movinghead"));
    QVERIFY(ids.contains("movinghead-dimmer"));
    QVERIFY(ids.contains("movinghead-shutter"));
    QVERIFY(ids.contains("movinghead-color-slider"));
    QVERIFY(ids.contains("movinghead-color-preset"));
    QVERIFY(ids.contains("movinghead-control"));
    QVERIFY(ids.contains("movinghead-clear"));
    QVERIFY(ids.contains("save-project"));
    QVERIFY(ids.contains("chapter1-complete"));

    QStringList order;
    for (const Step &step : chapter.steps)
        order << step.id;
    QVERIFY(order.indexOf("dimmer-operate") > order.indexOf("add-dimmer"));
    QVERIFY(order.indexOf("dimmer-operate") < order.indexOf("dimmer-on"));
    QVERIFY(order.indexOf("dimmer-design") > order.indexOf("dimmer-reset"));
    QVERIFY(order.indexOf("dimmer-design") < order.indexOf("add-led"));
    QVERIFY(order.indexOf("led-operate") > order.indexOf("add-led"));
    QVERIFY(order.indexOf("led-operate") < order.indexOf("group-view"));
    QVERIFY(order.indexOf("led-design") > order.indexOf("led-clear"));
    QVERIFY(order.indexOf("led-design") < order.indexOf("add-movinghead"));

    for (const Step &step : chapter.steps)
    {
        if (step.id == "movinghead-control")
            QCOMPARE(step.target, QString("movingHeadMoveChannels"));
    }

    /* Every non-completion step can be skipped; the manager auto-applies
     * the step effect (fixtures, scenes, buttons, modes, desk state...). */
    for (const Step &step : chapter.steps)
    {
        if (step.id == "add-dimmer" || step.id == "add-led"
            || step.id == "add-movinghead" || step.id == "add-more-lamps")
        {
            QVERIFY2(step.skippable == true,
                     qPrintable("Step should be skippable with auto-applied effect: " + step.id));
        }
    }

    const Chapter &chapter2 = chapters.at(1);
    QCOMPARE(chapter2.steps.count(), 23);
    QCOMPARE(chapter2.steps.first().id, QString("chapter2-welcome"));
    QVERIFY(chapter2.steps.last().completion == true);

    QSet<QString> chapter2Ids;
    for (const Step &step : chapter2.steps)
    {
        QVERIFY2(step.id.isEmpty() == false, "Every chapter 2 step needs an id");
        QVERIFY2(chapter2Ids.contains(step.id) == false,
                 qPrintable("Duplicate chapter 2 step id: " + step.id));
        chapter2Ids.insert(step.id);
        QVERIFY2(step.title.en.isEmpty() == false, qPrintable("Missing English title: " + step.id));
        QVERIFY2(step.title.de.isEmpty() == false, qPrintable("Missing German title: " + step.id));
        QVERIFY2(step.body.en.isEmpty() == false, qPrintable("Missing English body: " + step.id));
        QVERIFY2(step.body.de.isEmpty() == false, qPrintable("Missing German body: " + step.id));
    }

    QVERIFY(chapter2Ids.contains("scene-blue"));
    QVERIFY(chapter2Ids.contains("vc-blue-button"));
    QVERIFY(chapter2Ids.contains("scene-left-red"));
    QVERIFY(chapter2Ids.contains("scene-right-green"));
    QVERIFY(chapter2Ids.contains("vc-side-play"));
    QVERIFY(chapter2Ids.contains("vc-special-buttons"));
    QVERIFY(chapter2Ids.contains("vc-special-use"));
    QVERIFY(chapter2Ids.contains("combo-add-lamps"));
    QVERIFY(chapter2Ids.contains("combo-dimmer-scene"));
    QVERIFY(chapter2Ids.contains("combo-led-scene"));
    QVERIFY(chapter2Ids.contains("combo-head-scene"));
    QVERIFY(chapter2Ids.contains("combo-buttons"));
    QVERIFY(chapter2Ids.contains("combo-play"));
    QVERIFY(chapter2Ids.contains("chapter2-save"));

    for (const Step &step : chapter2.steps)
    {
        if (step.id == "scene-left-red")
        {
            QCOMPARE(step.params.value("side").toString(), QString("left"));
            QCOMPARE(step.params.value("colour").toString(), QString("red"));
        }
        else if (step.id == "scene-right-green")
        {
            QCOMPARE(step.params.value("side").toString(), QString("right"));
            QCOMPARE(step.params.value("colour").toString(), QString("green"));
        }
        else if (step.id == "vc-blue-toggle")
            QCOMPARE(step.params.value("scenes").toString(), QString("blue"));
        else if (step.id == "vc-side-play")
            QCOMPARE(step.params.value("scenes").toString(), QString("left,right"));
        else if (step.id == "combo-play")
            QCOMPARE(step.params.value("scenes").toString(), QString("dimmers,ledmix,heads"));
    }
}

void Tutorial_Test::languageSelection()
{
    const QString oldLocale = QLCi18n::defaultLocale();

    QLCi18n::setDefaultLocale("de_DE");
    QVERIFY(TutorialContent::isGermanLanguage() == true);
    QCOMPARE(TutorialContent::text(Text("English", "Deutsch")), QString("Deutsch"));

    QLCi18n::setDefaultLocale("en_US");
    QVERIFY(TutorialContent::isGermanLanguage() == false);
    QCOMPARE(TutorialContent::text(Text("English", "Deutsch")), QString("English"));

    QLCi18n::setDefaultLocale(oldLocale);
}

void Tutorial_Test::deterministicNames()
{
    const QStringList dimmers = TutorialUtils::fixtureSlotNames(FixtureKind::Dimmer);
    QCOMPARE(dimmers.count(), 3);
    QCOMPARE(dimmers.first(), QString("Front Dimmer 1"));
    QCOMPARE(TutorialUtils::expectedChannels(FixtureKind::Dimmer), 1);

    const QStringList leds = TutorialUtils::fixtureSlotNames(FixtureKind::LED);
    QCOMPARE(leds.count(), 6);
    QCOMPARE(leds.at(0), QString("Left LED 1"));
    QCOMPARE(leds.at(5), QString("Right LED 3"));
    QCOMPARE(TutorialUtils::expectedChannels(FixtureKind::LED), 8);

    const QStringList heads = TutorialUtils::fixtureSlotNames(FixtureKind::MovingHead);
    QCOMPARE(heads.count(), 2);
    QCOMPARE(heads.last(), QString("Front Moving Head 2"));
    QCOMPARE(TutorialUtils::expectedChannels(FixtureKind::MovingHead), 16);
}

void Tutorial_Test::fixtureDefinitions()
{
    QCOMPARE(TutorialFixtureFactory::definitionManufacturer(FixtureKind::Dimmer),
             QString("Generic"));
    QCOMPARE(TutorialFixtureFactory::definitionModel(FixtureKind::Dimmer),
             QString("Generic"));
    QVERIFY(TutorialFixtureFactory::definitionModeName(FixtureKind::Dimmer).isEmpty());

    QCOMPARE(TutorialFixtureFactory::definitionManufacturer(FixtureKind::LED),
             QString("Varytec"));
    QCOMPARE(TutorialFixtureFactory::definitionModel(FixtureKind::LED),
             QString("LED Typhoon PAR Outdoor (12x10)"));
    QCOMPARE(TutorialFixtureFactory::definitionModeName(FixtureKind::LED),
             QString("8 channel"));

    QCOMPARE(TutorialFixtureFactory::definitionManufacturer(FixtureKind::MovingHead),
             QString("Varytec"));
    QCOMPARE(TutorialFixtureFactory::definitionModel(FixtureKind::MovingHead),
             QString("Hero Spot 90"));
    QCOMPARE(TutorialFixtureFactory::definitionModeName(FixtureKind::MovingHead),
             QString("16 Channel"));
}

void Tutorial_Test::fixtureModelLabel()
{
    TutorialFixtureModelLabel label;
    label.resize(400, 60);
    label.setData("Varytec", "Hero Spot 90");
    QCOMPARE(label.brand(), QString("Varytec"));
    QCOMPARE(label.model(), QString("Hero Spot 90"));
    QVERIFY(label.sizeHint().width() > 0);
    QVERIFY(label.sizeHint().height() > 0);

    const QImage image = label.grab().toImage();
    QVERIFY(image.isNull() == false);
    QVERIFY(image.width() > 0 && image.height() > 0);

    TutorialFixtureCard card;
    card.setModelData("Varytec", "Hero Spot 90");
    card.setLabelData("Front Moving Head 1", 16, 8, false);
    card.setShowModel(true);
    card.setShowLabel(true);
    QCOMPARE(card.brand(), QString("Varytec"));
    QCOMPARE(card.model(), QString("Hero Spot 90"));
    const int connectedHeight = card.sizeHint().height();
    QVERIFY(connectedHeight > 100);
    card.resize(400, connectedHeight);
    QVERIFY(card.grab().toImage().isNull() == false);
    card.setShowModel(false);
    QVERIFY(card.sizeHint().height() < connectedHeight);

    TutorialOverlayData data;
    data.showFixtureModel = true;
    data.fixtureBrand = "Varytec";
    data.fixtureModel = "Hero Spot 90";
    data.showFixtureLabel = true;
    data.fixtureLabelName = "Front Moving Head 1";
    data.fixtureLabelChannels = 16;
    data.fixtureLabelAddress = 8;
    QVERIFY(data.showFixtureModel == true);
    QCOMPARE(data.fixtureBrand, QString("Varytec"));
    QCOMPARE(data.fixtureModel, QString("Hero Spot 90"));
}

void Tutorial_Test::progressRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.path() + "/progress.json";
    TutorialProgress progress;
    progress.setFilePath(path);

    TutorialChapterProgress chapter;
    chapter.currentStep = 4;
    chapter.markStepCompleted("welcome");
    chapter.markStepCompleted("nav-rail");
    chapter.markStepCompleted("fixtures-page");
    chapter.markStepCompleted("add-fixture-button");
    progress.setChapter("chapter1", chapter);
    progress.setLastPosition("chapter1", 4);

    QVERIFY(progress.save() == true);
    QVERIFY(QFile::exists(path) == true);
    QCOMPARE(progress.percent("chapter1", 33), 12);

    TutorialProgress loaded;
    loaded.setFilePath(path);
    QVERIFY(loaded.load() == true);

    const TutorialChapterProgress restored = loaded.chapter("chapter1");
    QCOMPARE(restored.currentStep, 4);
    QCOMPARE(restored.completedCount(), 4);
    QVERIFY(restored.isStepCompleted("fixtures-page") == true);
    QVERIFY(restored.isStepCompleted("missing") == false);
    QCOMPARE(loaded.lastChapter(), QString("chapter1"));
    QCOMPARE(loaded.lastStep(), 4);
}

void Tutorial_Test::progressMigration()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + "/progress.json";

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly) == true);
    file.write(R"({
        "version": 6,
        "lastChapter": "chapter1",
        "lastStep": 12,
        "chapters": {
            "chapter1": {
                "completed": false,
                "completedSteps": ["welcome", "nav-rail"],
                "currentStep": 12,
                "skipped": false
            }
        }
    })");
    file.close();

    TutorialProgress progress;
    progress.setFilePath(path);
    QVERIFY(progress.load() == true);
    QCOMPARE(progress.lastChapter(), QString("chapter1"));
    QCOMPARE(progress.lastStep(), 12);
    QCOMPARE(progress.chapter("chapter1").currentStep, 12);
    QCOMPARE(progress.chapter("chapter1").completedCount(), 2);
}

void Tutorial_Test::progressCorruptFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.path() + "/progress.json";
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly) == true);
    file.write("{ this is not json");
    file.close();

    TutorialProgress progress;
    progress.setFilePath(path);
    QVERIFY(progress.load() == false);
    QCOMPARE(progress.chapter("chapter1").completedCount(), 0);
}

void Tutorial_Test::progressReset()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.path() + "/progress.json";
    TutorialProgress progress;
    progress.setFilePath(path);

    TutorialChapterProgress chapter;
    chapter.markStepCompleted("welcome");
    chapter.completed = true;
    progress.setChapter("chapter1", chapter);
    progress.setLastPosition("chapter1", 1);
    QVERIFY(progress.save() == true);

    progress.resetChapter("chapter1");
    QCOMPARE(progress.chapter("chapter1").completedCount(), 0);
    QCOMPARE(progress.chapter("chapter1").completed, false);

    progress.resetAll();
    QVERIFY(progress.lastChapter().isEmpty() == true);
}

void Tutorial_Test::fixtureFactory()
{
    /* Add the three lamps the user adds manually in chapter 1 */
    Fixture *dimmer = TutorialFixtureFactory::addFixture(m_doc, FixtureKind::Dimmer,
                                                         QStringLiteral("Front Dimmer 1"));
    QVERIFY(dimmer != NULL);
    QCOMPARE(dimmer->name(), QString("Front Dimmer 1"));
    QCOMPARE(dimmer->type(), QLCFixtureDef::Dimmer);
    QCOMPARE(dimmer->channels(), quint32(1));
    QCOMPARE(dimmer->address(), quint32(0));
    QCOMPARE(TutorialManager::channelIndexForRole(dimmer, "intensity"), 0);

    QString error;
    Fixture *led = TutorialFixtureFactory::addFixture(m_doc, FixtureKind::LED,
                                                      QStringLiteral("Left LED 1"), &error);
    QVERIFY2(led != NULL, qPrintable(error));
    QCOMPARE(led->type(), QLCFixtureDef::ColorChanger);
    QCOMPARE(led->channels(), quint32(8));
    QVERIFY(TutorialManager::channelIndexForRole(led, "red") >= 0);
    QVERIFY(TutorialManager::channelIndexForRole(led, "green") >= 0);
    QVERIFY(TutorialManager::channelIndexForRole(led, "blue") >= 0);
    QCOMPARE(led->address(), quint32(1));

    Fixture *head = TutorialFixtureFactory::addFixture(m_doc, FixtureKind::MovingHead,
                                                       QStringLiteral("Front Moving Head 1"), &error);
    QVERIFY2(head != NULL, qPrintable(error));
    QCOMPARE(head->type(), QLCFixtureDef::MovingHead);
    QCOMPARE(head->channels(), quint32(16));
    QVERIFY(TutorialManager::channelIndexForRole(head, "pan") >= 0);
    QVERIFY(TutorialManager::channelIndexForRole(head, "tilt") >= 0);
    QCOMPARE(head->address(), quint32(9));

    /* Finish the rig. The tutorial expects 3 + 6 + 2 fixtures in the end. */
    QCOMPARE(TutorialFixtureFactory::addRemainingExampleLamps(m_doc), 8);
    QCOMPARE(TutorialFixtureFactory::addRemainingExampleLamps(m_doc), 0);

    int dimmers = 0;
    int leds = 0;
    int heads = 0;
    for (Fixture *fixture : m_doc->fixtures())
    {
        if (fixture->type() == QLCFixtureDef::Dimmer)
            dimmers++;
        else if (fixture->type() == QLCFixtureDef::ColorChanger)
            leds++;
        else if (fixture->type() == QLCFixtureDef::MovingHead)
            heads++;
    }
    QCOMPARE(dimmers, 3);
    QCOMPARE(leds, 6);
    QCOMPARE(heads, 2);
    QCOMPARE(m_doc->fixtures().count(), 11);
}

void Tutorial_Test::startDialogCards()
{
    QList<TutorialStartChapter> chapters;

    TutorialStartChapter first;
    first.id = "chapter1";
    first.title = "Chapter 1";
    first.subtitle = "First steps";
    first.completedSteps = 4;
    first.totalSteps = 10;
    first.currentStep = 1;
    first.inProgress = true;
    for (int i = 0; i < 3; ++i)
    {
        TutorialStartStep step;
        step.index = i;
        step.title = QString("Step %1").arg(i + 1);
        step.completed = (i < 1);
        first.steps << step;
    }
    chapters.append(first);

    TutorialStartChapter second;
    second.id = "chapter2";
    second.title = "Chapter 2";
    second.subtitle = "Later";
    second.totalSteps = 0;
    second.implemented = false;
    chapters.append(second);

    TutorialStartDialog dialog(chapters);
    QCOMPARE(dialog.findChildren<QWidget *>("tutorialChapterCard").count(), 2);

    QComboBox *stepCombo = dialog.findChild<QComboBox *>("tutorialChapterStep");
    QVERIFY(stepCombo != NULL);
    QCOMPARE(stepCombo->count(), 3);
    QCOMPARE(stepCombo->currentIndex(), 1);

    const QList<QProgressBar *> bars = dialog.findChildren<QProgressBar *>("tutorialChapterProgress");
    QCOMPARE(bars.count(), 1);
    QCOMPARE(bars.first()->value(), 4);
    QCOMPARE(bars.first()->maximum(), 10);

    bool foundResume = false;
    bool foundLocked = false;
    for (QPushButton *button : dialog.findChildren<QPushButton *>())
    {
        if (button->text().contains("Continue") || button->text().contains("fortsetzen")
            || button->text().contains("selected step") || button->text().contains("gewähltem Schritt"))
            foundResume = true;
        if (button->text().contains("Locked") || button->text().contains("Gesperrt"))
            foundLocked = true;
    }
    QVERIFY(foundResume == true);
    QVERIFY(foundLocked == true);
}

void Tutorial_Test::startDialogLightButtons()
{
    const Theme::Scheme oldScheme = Theme::instance()->scheme();
    const QColor oldAccent = Theme::instance()->accent();
    const bool oldAnimations = Theme::instance()->animationsEnabled();

    Theme::instance()->apply(Theme::Light, QColor("#2D8CFF"), false, false);

    QList<TutorialStartChapter> chapters;
    TutorialStartChapter chapter;
    chapter.id = "chapter1";
    chapter.title = "Chapter 1";
    chapter.subtitle = "Test";
    chapter.totalSteps = 10;
    chapters.append(chapter);

    TutorialStartDialog dialog(chapters);
    dialog.resize(680, 560);
    dialog.show();
    QCoreApplication::processEvents();

    QPushButton *start = dialog.findChild<QPushButton *>("tutorialChapterStart");
    QVERIFY(start != NULL);
    QVERIFY(start->isVisible() == true);

    const QImage image = dialog.grab().toImage();
    const QPoint samplePoint = start->mapTo(&dialog, QPoint(10, start->height() / 2));
    QVERIFY(image.valid(samplePoint) == true);
    const QColor pixel = image.pixelColor(samplePoint);
    /* The primary button must be filled with the accent, not with the
     * dialog background. */
    QVERIFY(pixel != Theme::instance()->color(Theme::Background));
    const int distance = qAbs(pixel.red() - Theme::instance()->accent().red())
                       + qAbs(pixel.green() - Theme::instance()->accent().green())
                       + qAbs(pixel.blue() - Theme::instance()->accent().blue());
    QVERIFY2(distance < 120, qPrintable(QString("Unexpected button colour %1").arg(pixel.name())));

    dialog.close();
    Theme::instance()->apply(oldScheme, oldAccent, oldAnimations, false);
}

void Tutorial_Test::tutorialPanelActions()
{
    TutorialPanel panel(NULL);

    TutorialOverlayData data;
    data.chapterTitle = "Chapter 1";
    data.stepTitle = "Test";
    data.stepBody = "Body";
    data.stepNumber = 1;
    data.stepCount = 34;
    data.showAction = true;
    data.actionText = "Add the remaining lamps";
    data.waiting = true;
    data.canGoNext = false;
    data.skippable = true;
    panel.setData(data);

    QPushButton *action = panel.findChild<QPushButton *>("tutorialActionButton");
    QVERIFY(action != NULL);
    QVERIFY2(action->isEnabled() == true, "The manual action button must stay enabled while waiting");
    QCOMPARE(action->text(), QString("Add the remaining lamps"));

    /* Chapter skipping was removed from the UI. */
    QVERIFY(panel.findChild<QPushButton *>("tutorialSkipChapterButton") == NULL);

    /* The skip action is now tucked into the overflow menu. */
    QToolButton *menuButton = panel.findChild<QToolButton *>("tutorialMenuButton");
    QVERIFY(menuButton != NULL);
    QVERIFY(menuButton->menu() != NULL);
    QVERIFY(menuButton->menu()->actions().count() >= 2);
}

void Tutorial_Test::deletionGuard()
{
    Fixture *fixture = TutorialFixtureFactory::addFixture(m_doc, FixtureKind::Dimmer,
                                                          QStringLiteral("Guarded Dimmer"));
    QVERIFY(fixture != NULL);
    const quint32 id = fixture->id();

    int calls = 0;
    m_doc->setFixtureDeletionGuard([&calls](quint32) { calls++; return false; });
    QVERIFY(m_doc->deleteFixture(id) == false);
    QCOMPARE(calls, 1);
    QVERIFY(m_doc->fixture(id) != NULL);

    /* A second attempt is allowed by the guard owner. */
    m_doc->setFixtureDeletionGuard([&calls](quint32) { calls++; return true; });
    QVERIFY(m_doc->deleteFixture(id) == true);
    QCOMPARE(calls, 2);
    QVERIFY(m_doc->fixture(id) == NULL);

    m_doc->setFixtureDeletionGuard(Doc::FixtureDeletionGuard());
}

void Tutorial_Test::sceneHelpers()
{
    Doc doc(nullptr);
    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(doc.fixtureDefCache()->loadMap(dir) == true);

    QString error;
    Fixture *led = TutorialFixtureFactory::addFixture(
                &doc, FixtureKind::LED, QStringLiteral("Left LED 1"), &error);
    QVERIFY2(led != NULL, qPrintable(error));
    Fixture *head = TutorialFixtureFactory::addFixture(
                &doc, FixtureKind::MovingHead, QStringLiteral("Front Moving Head 1"), &error);
    QVERIFY2(head != NULL, qPrintable(error));

    Scene *scene = new Scene(&doc);
    scene->setName("Test scene");
    const int red = TutorialUtils::colourChannel(led, "red");
    const int green = TutorialUtils::colourChannel(led, "green");
    const int blue = TutorialUtils::colourChannel(led, "blue");
    const int intensity = TutorialUtils::intensityChannel(led);
    QVERIFY(red >= 0 && green >= 0 && blue >= 0 && intensity >= 0);
    scene->setValue(led->id(), quint32(red), 0);
    scene->setValue(led->id(), quint32(green), 0);
    scene->setValue(led->id(), quint32(blue), 255);
    scene->setValue(led->id(), quint32(intensity), 255);
    QVERIFY(doc.addFunction(scene) == true);

    QVERIFY(TutorialUtils::sceneHasColour(scene, QList<Fixture *>() << led,
                                         QColor(0, 0, 255)) == true);
    QVERIFY(TutorialUtils::sceneHasColour(scene, QList<Fixture *>() << led,
                                         QColor(255, 0, 0)) == false);

    const QPair<int, int> panTilt = TutorialUtils::panTiltChannels(head);
    QVERIFY(panTilt.first >= 0 && panTilt.second >= 0);
    scene->setValue(head->id(), quint32(panTilt.first), 96);
    scene->setValue(head->id(), quint32(panTilt.second), 160);
    QVERIFY(TutorialUtils::sceneHasHeadPosition(scene, QList<Fixture *>() << head) == true);

    Fixture *led2 = TutorialFixtureFactory::addFixture(
                &doc, FixtureKind::LED, QStringLiteral("Left LED 2"), &error);
    QVERIFY2(led2 != NULL, qPrintable(error));
    const int red2 = TutorialUtils::colourChannel(led2, "red");
    const int green2 = TutorialUtils::colourChannel(led2, "green");
    const int blue2 = TutorialUtils::colourChannel(led2, "blue");
    const int intensity2 = TutorialUtils::intensityChannel(led2);
    scene->setValue(led2->id(), quint32(red2), 255);
    scene->setValue(led2->id(), quint32(green2), 0);
    scene->setValue(led2->id(), quint32(blue2), 0);
    scene->setValue(led2->id(), quint32(intensity2), 255);
    QVERIFY(TutorialUtils::sceneHasColourVariation(scene, QList<Fixture *>() << led << led2) == true);

    Fixture *dimmer = TutorialFixtureFactory::addFixture(
                &doc, FixtureKind::Dimmer, QStringLiteral("Front Dimmer 1"), &error);
    QVERIFY2(dimmer != NULL, qPrintable(error));
    const int dimmerIntensity = TutorialUtils::intensityChannel(dimmer);
    QVERIFY(dimmerIntensity >= 0);
    scene->setValue(dimmer->id(), quint32(dimmerIntensity), 255);
    QVERIFY(TutorialUtils::sceneDimmersOn(scene, QList<Fixture *>() << dimmer) == true);

    doc.deleteFunction(scene->id());
}

void Tutorial_Test::liveBeamState()
{
    Doc doc(nullptr);
    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(doc.fixtureDefCache()->loadMap(dir) == true);
    doc.setMode(Doc::Operate);

    QString error;
    Fixture *fixture = TutorialFixtureFactory::addFixture(
                &doc, FixtureKind::MovingHead, QStringLiteral("Live Head"), &error);
    QVERIFY2(fixture != NULL, qPrintable(error));

    FixtureScene scene(&doc);
    const int address = fixture->address();
    QByteArray values(512, 0);

    auto apply = [&]()
    {
        fixture->setChannelValues(values);
        /* Apply immediately instead of waiting for the 30 ms coalescer. */
        scene.setLive(false);
        scene.setLive(true);
        return scene.instance(fixture->id());
    };

    /* 16-channel Hero Spot 90 layout. */
    const int dimmerCh = 5;
    const int shutterCh = 6;
    const int colourCh = 7;
    const int goboCh = 8;
    const int prismCh = 12;

    values[address + dimmerCh] = char(255);
    values[address + shutterCh] = 0;        // closed
    const FixtureInstance *state = apply();
    QVERIFY(state != NULL);
    QCOMPARE(state->liveIntensity, 0.0);

    values[address + shutterCh] = char(255); // open
    values[address + colourCh] = 14;         // red
    state = apply();
    QCOMPARE(state->liveIntensity, 1.0);
    QVERIFY(state->liveColor.redF() > 0.9);
    QVERIFY(state->liveColor.greenF() < 0.1);

    /* Two-colour wheel capability: white/red split into equal halves. */
    values[address + colourCh] = 5;
    state = apply();
    QCOMPARE(state->liveBeamColors.count(), 2);
    QVERIFY(state->liveBeamColors.at(0) != state->liveBeamColors.at(1));

    /* Rotating colour wheel: the physical slot palette stays fixed while the
     * wheel phase advances, so the slot pattern sweeps through the beam. */
    values[address + colourCh] = 170;
    state = apply();
    QVERIFY(state->liveBeamColors.count() >= 2);
    const QList<QColor> wheelColors = state->liveBeamColors;
    QTRY_VERIFY(state->liveColorWheelPhase > 0.02);
    QCOMPARE(state->liveBeamColors, wheelColors);

    /* Gobo wheel selection and triple prism. */
    values[address + colourCh] = 14;
    values[address + goboCh] = 10;
    values[address + prismCh] = 100;
    state = apply();
    /* A gobo without its picture is left out (not installed: running from the build folder). */
    const QLCCapability *gobo = fixture->channel(goboCh)->searchCapability(10);
    QVERIFY(gobo != NULL);
    const QString goboFile = gobo->resource(0).toString();
    QVERIFY(goboFile.endsWith(QStringLiteral("gobo00068.svg")));
    QCOMPARE(state->liveGobo, QFile::exists(goboFile) ? goboFile : QString());
    QCOMPARE(state->livePrismFaces, 3);
    QVERIFY(state->livePrismSpread > 0.0);

    /* Rotating prism still has three beams. */
    values[address + prismCh] = char(200);
    state = apply();
    QCOMPARE(state->livePrismFaces, 3);

    /* Smoke-test the software stage pass with the split/rotating-wheel/gobo/prism
     * geometry active. This catches crashes in the textured beam path. */
    doc.monitorProperties()->setFixturePosition(fixture->id(), 0, 0,
                                               QVector3D(1000, 1000, 0));
    scene.rebuild();
    Preview3DView view;
    view.resize(640, 480);
    view.setFixtureScene(&scene);
    QImage rendered(640, 480, QImage::Format_ARGB32_Premultiplied);
    rendered.fill(Qt::black);
    QPainter painter(&rendered);
    view.render(&painter);
    painter.end();
    QVERIFY(rendered.isNull() == false);
}

QTEST_MAIN(Tutorial_Test)

#include "tutorial_test.moc"