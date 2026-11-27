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
#include "qlcchannel.h"
#include "fixture.h"
#include "doc.h"
#include "monitorproperties.h"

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
    QVERIFY(chapters.at(1).implemented == false);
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

    /* Steps that change the saved project must not be skippable. */
    for (const Step &step : chapter.steps)
    {
        if (step.id == "add-dimmer" || step.id == "add-led"
            || step.id == "add-movinghead" || step.id == "add-more-lamps")
            QVERIFY2(step.skippable == false, qPrintable("Step must not be skippable: " + step.id));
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
    first.inProgress = true;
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

    const QList<QProgressBar *> bars = dialog.findChildren<QProgressBar *>("tutorialChapterProgress");
    QCOMPARE(bars.count(), 1);
    QCOMPARE(bars.first()->value(), 4);
    QCOMPARE(bars.first()->maximum(), 10);

    bool foundResume = false;
    bool foundLocked = false;
    for (QPushButton *button : dialog.findChildren<QPushButton *>())
    {
        if (button->text().contains("Resume") || button->text().contains("Weiter"))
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
    const QPoint center = start->mapTo(&dialog, start->rect().center());
    QVERIFY(image.valid(center) == true);
    const QColor pixel = image.pixelColor(center);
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
    QVERIFY(state->liveGobo.endsWith(QStringLiteral("gobo00068.svg")));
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