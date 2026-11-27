/*
  Q Light Controller Plus
  tutorialmanager.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QApplication>
#include <QStandardPaths>
#include <QMessageBox>
#include <QAbstractButton>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <QToolBar>
#include <QDebug>

#include "tutorialmanager.h"
#include "tutorialcontent.h"
#include "tutorialfixturefactory.h"
#include "tutorialoverlay.h"
#include "tutorial3dpanel.h"
#include "tutorialstartdialog.h"
#include "app.h"
#include "doc.h"
#include "mainshell.h"
#include "fixture.h"
#include "fixturemanager.h"
#include "fixtureconsole.h"
#include "consolechannel.h"
#include "simpledesk.h"
#include "stagegeometry.h"
#include "preview3d.h"
#include "preview3dview.h"
#include "fixturescene.h"
#include "trussscene.h"
#include "truss.h"
#include "monitorproperties.h"
#include "inputoutputmap.h"
#include "mastertimer.h"
#include "qlcfixturedef.h"
#include "qlcchannel.h"
#include "appicons.h"

using namespace Tutorial;
using namespace TutorialUtils;

#define TUTORIAL_POLL_INTERVAL 120

static FixtureKind fixtureKindFromId(const QString &id)
{
    if (id == QStringLiteral("led"))
        return FixtureKind::LED;
    if (id == QStringLiteral("movingHead"))
        return FixtureKind::MovingHead;
    return FixtureKind::Dimmer;
}

static int ledBrightnessChannel(Fixture *fixture)
{
    if (fixture == NULL)
        return -1;

    int channel = TutorialUtils::findChannelByPreset(fixture, QLCChannel::IntensityMasterDimmer);
    if (channel < 0)
        channel = TutorialUtils::findChannelByPreset(fixture, QLCChannel::IntensityDimmer);
    if (channel < 0)
        channel = TutorialUtils::findChannelByPreset(fixture, QLCChannel::IntensityLightness);
    if (channel < 0)
        channel = TutorialUtils::findChannelByPreset(fixture, QLCChannel::IntensityValue);
    return channel;
}

/** Return a brightness-independent colour key, or an empty string when the
 *  current output is black. Sets $dimmerOn to false when the LED is dark
 *  because its master dimmer is still at 0. */
static bool ledDimmerIsOn(Fixture *fixture, SimpleDesk *desk)
{
    if (fixture == NULL || desk == NULL)
        return false;
    const int brightness = ledBrightnessChannel(fixture);
    if (brightness < 0)
        return true;
    return desk->isFixtureChannelOverridden(fixture->id(), quint32(brightness)) == true
        && desk->fixtureChannelValue(fixture->id(), quint32(brightness)) > 0;
}

static QString ledColourKey(Fixture *fixture, SimpleDesk *desk,
                            bool &dimmerOn, bool &hasRgb)
{
    dimmerOn = true;
    hasRgb = false;
    if (fixture == NULL || desk == NULL)
        return QString();

    const int brightness = ledBrightnessChannel(fixture);
    if (brightness >= 0)
    {
        dimmerOn = desk->isFixtureChannelOverridden(fixture->id(), quint32(brightness)) == true
                && desk->fixtureChannelValue(fixture->id(), quint32(brightness)) > 0;
    }

    QList<int> channels = TutorialUtils::colourChannels(fixture);
    hasRgb = channels.isEmpty() == false;

    if (channels.isEmpty() == false)
    {
        QList<int> values;
        int maximum = 0;
        for (int channel : channels)
        {
            const int value = int(desk->fixtureChannelValue(fixture->id(), quint32(channel)));
            values.append(value);
            maximum = qMax(maximum, value);
        }
        if (maximum <= 0)
            return QString();

        /* Normalise by the brightest component so that merely changing the
         * master brightness does not count as a new colour. */
        QStringList key;
        for (int value : values)
            key.append(QString::number((value * 255) / maximum));
        return key.join(':');
    }

    /* 3-channel LEDs use Hue / Saturation. Brightness must not influence the
     * result: ignoring it makes the three colours requirement meaningful. */
    const int hue = TutorialUtils::findChannelByPreset(fixture, QLCChannel::IntensityHue);
    const int saturation = TutorialUtils::findChannelByPreset(fixture, QLCChannel::IntensitySaturation);
    if (hue >= 0 && saturation >= 0)
    {
        const int h = int(desk->fixtureChannelValue(fixture->id(), quint32(hue)));
        const int s = int(desk->fixtureChannelValue(fixture->id(), quint32(saturation)));
        if (s <= 0)
            return QString();
        return QString("hs:%1:%2").arg(h).arg(s);
    }

    return QString();
}

TutorialManager::TutorialManager(App *app, Doc *doc, MainShell *shell, QObject *parent)
    : QObject(parent)
    , m_app(app)
    , m_doc(doc)
    , m_shell(shell)
    , m_chapters(TutorialContent::chapters())
    , m_overlay(NULL)
    , m_3dPanel(NULL)
    , m_startDialog(NULL)
    , m_pollTimer(NULL)
    , m_active(false)
    , m_revisit(false)
    , m_chapterIndex(-1)
    , m_stepIndex(0)
    , m_overlayShownForStep(false)
    , m_lockedSliderEnabled(true)
    , m_lockedInputEnabled(true)
    , m_lockedPresetEnabled(true)
    , m_expectedChannels(0)
    , m_expectedAddress(0)
    , m_expectedKind(FixtureKind::Dimmer)
    , m_operateVisited(false)
    , m_projectSaved(false)
    , m_cameraMoved(false)
    , m_manualActionDone(false)
    , m_fixtureDeletionWarned(false)
    , m_deletionBlockActive(false)
    , m_suppressDeletionWarning(false)
{
    m_workspacePath = tutorialWorkspacePath();
    if (m_progress.load() == false)
    {
        /* A missing/incompatible progress file means the tutorial workspace
         * cannot be resumed safely. Start from a clean project instead. */
        QFile::remove(m_workspacePath);
    }

    m_overlay = new TutorialOverlay(m_app);
    m_3dPanel = new Tutorial3DPanel(m_app, m_doc);
    m_3dPanel->hide();

    connect(m_overlay, &TutorialOverlay::nextRequested, this, &TutorialManager::slotNextRequested);
    connect(m_overlay, &TutorialOverlay::backRequested, this, &TutorialManager::slotBackRequested);
    connect(m_overlay, &TutorialOverlay::skipRequested, this, &TutorialManager::slotSkipRequested);
    connect(m_overlay, &TutorialOverlay::actionRequested, this, &TutorialManager::slotActionRequested);
    connect(m_overlay, &TutorialOverlay::closeRequested, this, &TutorialManager::slotCloseRequested);

    connect(m_3dPanel, &Tutorial3DPanel::cameraMoved, this, &TutorialManager::slotCameraMoved);

    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(TUTORIAL_POLL_INTERVAL);
    connect(m_pollTimer, &QTimer::timeout, this, &TutorialManager::slotPoll);

    if (m_doc != NULL)
    {
        connect(m_doc, &Doc::fixtureAdded, this, &TutorialManager::slotFixtureAdded);
        connect(m_doc, &Doc::fixtureRemoved, this, &TutorialManager::slotFixtureRemoved);
        connect(m_doc, &Doc::modeChanged, this, [this](Doc::Mode mode)
        {
            slotModeChanged(int(mode));
        });
        connect(m_doc, &Doc::clearing, this, [this]()
        {
            m_suppressDeletionWarning = true;
        });
        connect(m_doc, &Doc::cleared, this, [this]()
        {
            m_suppressDeletionWarning = false;
        });
    }

    if (m_doc != NULL)
    {
        m_doc->setFixtureDeletionGuard([this](quint32 id)
        {
            return fixtureDeletionAllowed(id);
        });
    }

    if (m_app != NULL)
        connect(m_app, &App::projectSaved, this, &TutorialManager::slotProjectSaved);
}

TutorialManager::~TutorialManager()
{
    if (m_doc != NULL)
        m_doc->setFixtureDeletionGuard(Doc::FixtureDeletionGuard());

    if (m_pollTimer != NULL)
        m_pollTimer->stop();
    if (m_startDialog != NULL)
    {
        delete m_startDialog;
        m_startDialog = NULL;
    }
    if (m_overlay != NULL)
    {
        delete m_overlay;
        m_overlay = NULL;
    }
    if (m_3dPanel != NULL)
    {
        delete m_3dPanel;
        m_3dPanel = NULL;
    }
}

QString TutorialManager::tutorialWorkspacePath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty() == true)
        base = QDir::homePath() + QStringLiteral("/.qlcplus");
    return base + QStringLiteral("/tutorial/qlcplus-tutorial.qxw");
}

bool TutorialManager::isActive() const
{
    return m_active;
}

int TutorialManager::currentChapterIndex() const
{
    return m_chapterIndex;
}

int TutorialManager::currentStepIndex() const
{
    return m_stepIndex;
}

QString TutorialManager::currentChapterId() const
{
    if (m_chapterIndex < 0 || m_chapterIndex >= m_chapters.count())
        return QString();
    return m_chapters.at(m_chapterIndex).id;
}

QString TutorialManager::currentStepId() const
{
    Step *step = const_cast<TutorialManager *>(this)->currentStep();
    return step != NULL ? step->id : QString();
}

const QList<Tutorial::Chapter> &TutorialManager::chapters() const
{
    return m_chapters;
}

TutorialProgress &TutorialManager::progress()
{
    return m_progress;
}

int TutorialManager::channelIndexForRole(Fixture *fixture, const QString &role)
{
    if (fixture == NULL)
        return -1;

    const QString r = role.toLower();
    if (r == "intensity" || r == "dimmer")
        return TutorialUtils::intensityChannel(fixture);
    if (r == "pan")
        return TutorialUtils::panTiltChannels(fixture).first;
    if (r == "tilt")
        return TutorialUtils::panTiltChannels(fixture).second;
    if (r == "panfine" || r == "tiltfine")
    {
        const QLCChannel::Preset preset = (r == "panfine")
                ? QLCChannel::PositionPanFine : QLCChannel::PositionTiltFine;
        for (quint32 i = 0; i < fixture->channels(); i++)
        {
            const QLCChannel *channel = fixture->channel(i);
            if (channel != NULL && channel->preset() == preset)
                return int(i);
        }
        return -1;
    }
    if (r == "shutter")
    {
        for (quint32 i = 0; i < fixture->channels(); i++)
        {
            const QLCChannel *channel = fixture->channel(i);
            if (channel != NULL && channel->group() == QLCChannel::Shutter
                && TutorialUtils::isFineChannel(channel) == false)
                return int(i);
        }
        return -1;
    }
    if (r == "colour" || r == "color")
    {
        for (quint32 i = 0; i < fixture->channels(); i++)
        {
            const QLCChannel *channel = fixture->channel(i);
            if (channel != NULL && channel->group() == QLCChannel::Colour
                && TutorialUtils::isFineChannel(channel) == false)
                return int(i);
        }
        return -1;
    }

    return TutorialUtils::colourChannel(fixture, r);
}

Tutorial::Step *TutorialManager::currentStep()
{
    if (m_chapterIndex < 0 || m_chapterIndex >= m_chapters.count())
        return NULL;
    Tutorial::Chapter &chapter = m_chapters[m_chapterIndex];
    if (m_stepIndex < 0 || m_stepIndex >= chapter.steps.count())
        return NULL;
    return &chapter.steps[m_stepIndex];
}

QString TutorialManager::ui(const QString &en, const QString &de) const
{
    return TutorialContent::isGermanLanguage() ? de : en;
}

QString TutorialManager::placeholderText(const QString &text) const
{
    QString result = text;
    result.replace("{{dimmer}}", m_fixtureNames.value(FixtureKind::Dimmer));
    result.replace("{{led}}", m_fixtureNames.value(FixtureKind::LED));
    result.replace("{{movingHead}}", m_fixtureNames.value(FixtureKind::MovingHead));
    return result;
}

/* ------------------------------------------------------------------ */
/* Start dialog and chapter lifecycle                                 */
/* ------------------------------------------------------------------ */

void TutorialManager::showStartDialog()
{
    if (m_active == true)
        pauseTutorial();

    QList<TutorialStartChapter> list;
    for (int i = 0; i < m_chapters.count(); i++)
    {
        const Tutorial::Chapter &chapter = m_chapters.at(i);
        const TutorialChapterProgress cp = m_progress.chapter(chapter.id);

        int completed = 0;
        for (const Tutorial::Step &step : chapter.steps)
        {
            if (cp.isStepCompleted(step.id) == true)
                completed++;
        }

        TutorialStartChapter card;
        card.id = chapter.id;
        card.title = TutorialContent::text(chapter.title);
        card.subtitle = TutorialContent::text(chapter.subtitle);
        card.totalSteps = chapter.steps.count();
        card.completedSteps = completed;
        card.completed = cp.completed;
        card.skipped = cp.skipped;
        card.implemented = chapter.implemented;
        card.inProgress = completed > 0 && cp.completed == false && cp.skipped == false;
        card.current = m_active && m_chapterIndex == i;
        list.append(card);
    }

    if (m_startDialog != NULL)
    {
        delete m_startDialog;
        m_startDialog = NULL;
    }

    m_startDialog = new TutorialStartDialog(list, m_app);
    QString selected;
    bool restart = false;
    bool reset = false;

    connect(m_startDialog, &TutorialStartDialog::startRequested,
            this, [&selected, &restart](const QString &id, bool resetChapter)
    {
        selected = id;
        restart = resetChapter;
    });

    connect(m_startDialog, &TutorialStartDialog::resetProgressRequested, this, [&reset]()
    {
        reset = true;
    });

    m_startDialog->exec();

    delete m_startDialog;
    m_startDialog = NULL;

    if (reset == true)
    {
        const int answer = QMessageBox::question(m_app,
            ui(QStringLiteral("Reset tutorial progress"), QStringLiteral("Tutorial-Fortschritt zurücksetzen")),
            ui(QStringLiteral("Do you really want to delete all tutorial progress and the tutorial project?"),
               QStringLiteral("Möchtest du wirklich den gesamten Tutorial-Fortschritt und das Tutorial-Projekt löschen?")),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes)
        {
            m_progress.resetAll();
            m_progress.save();
            QFile::remove(m_workspacePath);
            showStartDialog();
        }
        return;
    }

    if (selected.isEmpty() == false)
        startChapter(selected, restart);
}

bool TutorialManager::startChapter(const QString &chapterId, bool restart)
{
    const int index = TutorialContent::indexOfChapter(chapterId);
    if (index < 0 || index >= m_chapters.count())
        return false;
    if (m_chapters.at(index).implemented == false)
        return false;

    if (m_active == true)
        pauseTutorial();

    if (prepareWorkspace(restart) == false)
        return false;

    if (restart == true)
    {
        m_progress.resetChapter(chapterId);
        m_progress.save();
        m_fixtureDeletionWarned = false;
        m_deletionBlockActive = false;
    }

    m_active = true;
    m_chapterIndex = index;
    m_revisit = false;

    const Tutorial::Chapter &chapter = m_chapters.at(index);
    const TutorialChapterProgress cp = m_progress.chapter(chapterId);
    m_stepIndex = restart ? 0 : qBound(0, cp.currentStep, qMax(0, chapter.steps.count() - 1));

    m_operateVisited = false;
    m_projectSaved = false;
    m_cameraMoved = false;
    m_manualActionDone = false;
    m_ledColourStates.clear();
    m_movingHeadStates.clear();
    m_overlayShownForStep = false;
    m_overlayStatus.clear();
    m_overlayTargets.clear();
    m_fixtureBaseline.clear();
    m_tutorialFixtures.clear();
    m_fixtureNames.clear();

    if (m_stepIndex < chapter.steps.count() && cp.isStepCompleted(chapter.steps.at(m_stepIndex).id) == true)
        m_revisit = true;

    if (m_3dPanel != NULL)
        m_3dPanel->setCameraExplored(false);

    normalizeTutorialFixtures();
    captureFixtureNames();
    layoutTutorialFixtures();

    /* Restore the mode the user was working in. The explicit mode-switch
     * steps tell us whether the next steps belong to Design or Operate. */
    Doc::Mode restoredMode = Doc::Design;
    for (int i = 0; i < m_stepIndex && i < chapter.steps.count(); ++i)
    {
        const Validator validator = chapter.steps.at(i).validator;
        if (validator == Validator::ModeOperate)
            restoredMode = Doc::Operate;
        else if (validator == Validator::ModeDesign)
            restoredMode = Doc::Design;
    }
    if (m_doc != NULL)
        m_doc->setMode(restoredMode);

    m_pollTimer->start();
    enterStep();

    emit tutorialStarted(chapterId);
    emit progressChanged();

    if (m_shell != NULL)
        m_shell->showToast(ui(QStringLiteral("Tutorial started. Your progress is saved automatically."),
                              QStringLiteral("Tutorial gestartet. Dein Fortschritt wird automatisch gespeichert.")));

    return true;
}

void TutorialManager::pauseTutorial()
{
    if (m_active == false)
        return;

    TutorialChapterProgress cp = m_progress.chapter(currentChapterId());
    cp.currentStep = m_stepIndex;
    m_progress.setChapter(currentChapterId(), cp);
    m_progress.setLastPosition(currentChapterId(), m_stepIndex);
    m_progress.save();
    saveTutorialWorkspace(true);

    m_active = false;
    m_pollTimer->stop();
    clearTutorialInputLocks();
    hideFloatingUi();

    const QString id = currentChapterId();
    emit tutorialPaused(id);
    emit progressChanged();

    if (m_shell != NULL)
        m_shell->showToast(ui(QStringLiteral("Tutorial paused. Continue it from the Tutorial menu."),
                              QStringLiteral("Tutorial pausiert. Du kannst es über das Tutorial-Menü fortsetzen.")));
}

void TutorialManager::stopTutorial()
{
    if (m_active == true)
        pauseTutorial();
    else
        hideFloatingUi();
}

/* ------------------------------------------------------------------ */
/* Workspace and stage                                                */
/* ------------------------------------------------------------------ */

bool TutorialManager::prepareWorkspace(bool restart)
{
    if (m_app == NULL || m_doc == NULL)
        return false;

    const QFileInfo workspaceInfo(m_workspacePath);
    QDir().mkpath(workspaceInfo.absolutePath());

    const QString currentFile = m_app->fileName();
    const bool sameFile = currentFile.isEmpty() == false
        && QFileInfo(currentFile).absoluteFilePath() == workspaceInfo.absoluteFilePath();
    const bool workspaceExists = workspaceInfo.exists();

    if (restart == true)
    {
        if (sameFile == true)
        {
            if (m_app->newWorkspace(true) == false)
                return false;
        }
        else
        {
            if (m_app->newWorkspace(false) == false)
                return false;
        }
        configureStage();
        saveTutorialWorkspace(false);
    }
    else if (workspaceExists == true)
    {
        if (sameFile == false)
        {
            const QFile::FileError error = m_app->openWorkspace(m_workspacePath, false);
            if (error != QFile::NoError
                || QFileInfo(m_app->fileName()).absoluteFilePath() != workspaceInfo.absoluteFilePath())
            {
                qWarning() << "[Tutorial] Unable to load tutorial workspace" << m_workspacePath;
                return false;
            }
        }

        /* Self-heal projects created by an older tutorial version or an
         * interrupted setup. */
        StageGeometry *sg = StageGeometry::instance();
        Preview3D *preview = Preview3D::instance();
        if (sg == NULL || sg->stageWidth() < 0.1 || preview == NULL
            || preview->trussScene()->trusses().count() < 8)
        {
            configureStage();
            if (preview != NULL && preview->trussScene() != NULL
                && preview->trussScene()->trusses().count() < 8)
            {
                preview->trussScene()->clear();
                addTutorialTruss();
            }
            saveTutorialWorkspace(true);
        }
    }
    else
    {
        if (sameFile == true)
        {
            if (m_app->newWorkspace(true) == false)
                return false;
        }
        else
        {
            if (m_app->newWorkspace(false) == false)
                return false;
        }
        configureStage();
        saveTutorialWorkspace(false);
    }

    if (m_doc->mode() != Doc::Design)
        m_doc->setMode(Doc::Design);
    if (m_doc->masterTimer() != NULL)
        m_doc->masterTimer()->stopAllFunctions();

    SimpleDesk *desk = SimpleDesk::instance();
    if (desk != NULL)
        desk->resetUniverse(0);

    return true;
}

void TutorialManager::configureStage()
{
    if (m_doc == NULL)
        return;

    MonitorProperties *props = m_doc->monitorProperties();
    if (props != NULL)
    {
        props->setGridSize(QVector3D(10.0, 6.0, 8.0));
        props->setGridUnits(MonitorProperties::Meters);
    }

    StageGeometry *stage = StageGeometry::instance();
    if (stage != NULL)
    {
        stage->setStageSize(8.0, 4.0);
        stage->setStageOffset(1.0, 2.0);
        stage->setStageHeight(0.5);
        stage->setRoomHeight(6.0);
        stage->notifyRoomChanged();
    }

    addTutorialTruss();

    Preview3D *preview = Preview3D::instance();
    if (preview != NULL && preview->fixtureScene() != NULL)
        preview->fixtureScene()->rebuild();

    saveTutorialWorkspace(false);
}

void TutorialManager::addTutorialTruss()
{
    Preview3D *preview = Preview3D::instance();
    if (preview == NULL || preview->trussScene() == NULL)
        return;

    TrussScene *scene = preview->trussScene();
    if (scene->trusses().isEmpty() == false)
        return;

    const double stageX = 0.0;
    const double stageY = 0.0;
    double stageWidth = 8.0;
    double stageDepth = 4.0;
    if (StageGeometry::instance() != NULL)
    {
        stageWidth = StageGeometry::instance()->stageWidth();
        stageDepth = StageGeometry::instance()->stageDepth();
    }

    const double top = 4.0;
    const double inset = 0.15;
    const double legX[2] = { stageX + inset, stageX + stageWidth - inset };
    const double legY[2] = { stageY + inset, stageY + stageDepth - inset };

    auto addPiece = [scene](const QVector3D &pos, double length, double yaw, bool vertical)
    {
        Truss truss;
        truss.type = Truss::Box;
        truss.profile = Truss::Box;
        truss.length = length;
        truss.width = 0.30;
        truss.height = 0.30;
        truss.bayLength = 0.5;
        truss.pos = pos;
        truss.color = QColor("#9EA7B3");
        truss.setPose(yaw, vertical);
        scene->addTruss(truss);
    };

    /* Four legs */
    for (int x = 0; x < 2; x++)
    {
        for (int y = 0; y < 2; y++)
            addPiece(QVector3D(legX[x], legY[y], top / 2.0), top, 0.0, true);
    }

    /* Top rectangle: front/back and left/right beams */
    addPiece(QVector3D(stageX + stageWidth / 2.0, legY[0], top), stageWidth - 2 * inset, 0.0, false);
    addPiece(QVector3D(stageX + stageWidth / 2.0, legY[1], top), stageWidth - 2 * inset, 0.0, false);
    addPiece(QVector3D(legX[0], stageY + stageDepth / 2.0, top), stageDepth - 2 * inset, 90.0, false);
    addPiece(QVector3D(legX[1], stageY + stageDepth / 2.0, top), stageDepth - 2 * inset, 90.0, false);
}

void TutorialManager::saveTutorialWorkspace(bool autosave)
{
    if (m_app == NULL || m_workspacePath.isEmpty())
        return;

    const QFileInfo info(m_workspacePath);
    QDir().mkpath(info.absolutePath());

    const QFile::FileError error = m_app->saveXML(m_workspacePath, autosave);
    if (error != QFile::NoError)
        qWarning() << "[Tutorial] Unable to save tutorial workspace" << m_workspacePath << error;
}

void TutorialManager::saveProgress()
{
    const QString id = currentChapterId();
    if (id.isEmpty() == false)
    {
        TutorialChapterProgress cp = m_progress.chapter(id);
        cp.currentStep = m_stepIndex;
        m_progress.setChapter(id, cp);
        m_progress.setLastPosition(id, m_stepIndex);
    }
    m_progress.save();
}

/* ------------------------------------------------------------------ */
/* Step machine                                                       */
/* ------------------------------------------------------------------ */

void TutorialManager::enterStep()
{
    Step *step = currentStep();
    if (step == NULL)
        return;

    clearTutorialInputLocks();
    m_overlayShownForStep = false;
    m_overlayStatus.clear();
    m_overlayTargets.clear();
    m_invalidFixtureMessage.clear();
    m_stepStartValues.clear();

    m_fixtureBaseline.clear();

    if (step->validator == Validator::ModeOperateThenDesign)
        m_operateVisited = (m_doc != NULL && m_doc->mode() == Doc::Operate);
    else if (step->validator == Validator::FixtureAdded)
    {
        const QString kindId = step->params.value("kind").toString();
        if (kindId.isEmpty() == false)
        {
            m_expectedKind = fixtureKindFromId(kindId);
            m_fixtureBaseline.insert(m_expectedKind, countFixtures(m_expectedKind));
            m_expectedSlotName = nextFreeSlotName(m_expectedKind);
            m_expectedChannels = TutorialUtils::expectedChannels(m_expectedKind);
            m_expectedAddress = TutorialFixtureFactory::firstFreeAddress(m_doc, m_expectedChannels);
        }
    }
    else if (step->validator == Validator::SimpleDeskChanged)
    {
        const FixtureKind kind = fixtureKindFromId(step->params.value("kind").toString());
        Fixture *fixture = trackedFixture(kind);
        SimpleDesk *desk = SimpleDesk::instance();
        if (fixture != NULL && desk != NULL)
        {
            const int channel = channelIndexForRole(
                fixture, step->params.value("channel", "intensity").toString());
            if (channel >= 0)
                m_stepStartValues.insert(step->id,
                    int(desk->fixtureChannelValue(fixture->id(), quint32(channel))));
        }
    }
    else if (step->validator == Validator::LedColours)
        m_ledColourStates.clear();
    else if (step->validator == Validator::MovingHeadMoves)
        m_movingHeadStates.clear();
    else if (step->validator == Validator::ProjectSaved)
        m_projectSaved = false;
    else if (step->validator == Validator::ManualAction)
        m_manualActionDone = false;
    else if (step->validator == Validator::CameraMoved)
    {
        m_cameraMoved = false;
        if (m_3dPanel != NULL)
            m_3dPanel->setCameraExplored(false);
    }

    /* Enter actions */
    if (step->enter == EnterAction::SwitchPage)
    {
        const QString page = step->enterParams.value("page").toString();
        if (page.isEmpty() == false)
            m_app->setActivePage(m_app->pageIndexForClassName(page));
        if (step->enterParams.value("resetDesk", false).toBool() == true)
        {
            SimpleDesk *desk = SimpleDesk::instance();
            if (desk != NULL)
                desk->resetUniverse(0);
        }
    }
    else if (step->enter == EnterAction::Open3D)
        show3DPanel(true);
    else if (step->enter == EnterAction::Close3D)
        show3DPanel(false);
    else if (step->enter == EnterAction::ResetSimpleDesk)
    {
        SimpleDesk *desk = SimpleDesk::instance();
        if (desk != NULL)
            desk->resetUniverse(0);
    }
    else if (step->enter == EnterAction::AddExampleFixtures)
        addExampleFixtures();

    /* The 3D popout stays open after its introduction. On resume, or when
     * navigating back and forth, reopen it based on the step's Open3D/Close3D
     * markers instead of only on the exact step that first opened it. */
    if (m_3dPanel != NULL
        && m_chapterIndex >= 0 && m_chapterIndex < m_chapters.count()
        && m_stepIndex >= 0 && m_stepIndex < m_chapters.at(m_chapterIndex).steps.count())
    {
        bool want3D = false;
        const QList<Step> &steps = m_chapters.at(m_chapterIndex).steps;
        for (int i = 0; i <= m_stepIndex; ++i)
        {
            if (steps.at(i).enter == EnterAction::Open3D)
                want3D = true;
            else if (steps.at(i).enter == EnterAction::Close3D)
                want3D = false;
        }

        if (want3D == true && m_3dPanel->isVisible() == false)
            show3DPanel(true);
        else if (want3D == false && m_3dPanel->isVisible() == true)
            show3DPanel(false);
    }

    applyTutorialInputLocks();

    TutorialChapterProgress cp = m_progress.chapter(currentChapterId());
    cp.currentStep = m_stepIndex;
    cp.completed = false;
    cp.skipped = false;
    m_progress.setChapter(currentChapterId(), cp);
    m_progress.setLastPosition(currentChapterId(), m_stepIndex);
    m_progress.save();

    updateOverlay(true);
    evaluateStep();

    emit stepChanged(m_chapterIndex, m_stepIndex);
    emit progressChanged();
}

void TutorialManager::advanceStep()
{
    if (m_active == false)
        return;

    Step *step = currentStep();
    if (step == NULL)
        return;

    if (step->completion == true)
    {
        finishChapter(false);
        return;
    }

    markCurrentStepCompleted();

    Tutorial::Chapter &chapter = m_chapters[m_chapterIndex];
    if (m_stepIndex + 1 >= chapter.steps.count())
    {
        finishChapter(false);
        return;
    }

    m_stepIndex++;
    TutorialChapterProgress cp = m_progress.chapter(chapter.id);
    m_revisit = cp.isStepCompleted(chapter.steps.at(m_stepIndex).id);
    enterStep();
}

void TutorialManager::evaluateStep()
{
    if (m_active == false)
        return;

    Step *step = currentStep();
    if (step == NULL)
        return;

    updateRuntimeSamples();

    if (step->completion == true)
    {
        updateOverlay();
        return;
    }

    updateOverlay();
}

void TutorialManager::markCurrentStepCompleted()
{
    Step *step = currentStep();
    if (step == NULL)
        return;

    TutorialChapterProgress cp = m_progress.chapter(currentChapterId());
    cp.markStepCompleted(step->id);
    cp.currentStep = m_stepIndex + 1;
    m_progress.setChapter(currentChapterId(), cp);
    m_progress.setLastPosition(currentChapterId(), m_stepIndex + 1);
    m_progress.save();

    saveTutorialWorkspace(true);
    emit progressChanged();
}

void TutorialManager::finishChapter(bool skipped)
{
    if (m_chapterIndex < 0 || m_chapterIndex >= m_chapters.count())
        return;

    const QString id = currentChapterId();
    TutorialChapterProgress cp = m_progress.chapter(id);
    cp.currentStep = m_stepIndex;
    if (skipped == true)
    {
        cp.skipped = true;
        cp.completed = false;
    }
    else
    {
        Step *step = currentStep();
        if (step != NULL)
            cp.markStepCompleted(step->id);
        cp.completed = true;
        cp.skipped = false;
    }
    m_progress.setChapter(id, cp);
    m_progress.setLastPosition(id, m_stepIndex);
    m_progress.save();
    saveTutorialWorkspace(true);

    m_active = false;
    m_pollTimer->stop();
    clearTutorialInputLocks();
    hideFloatingUi();

    if (skipped == false && m_doc != NULL && m_doc->mode() == Doc::Operate)
        m_doc->setMode(Doc::Design);

    emit tutorialFinished(id);
    emit progressChanged();

    if (m_shell != NULL)
    {
        if (skipped == true)
            m_shell->showToast(ui(QStringLiteral("Chapter skipped. You can restart it any time from the Tutorial menu."),
                                   QStringLiteral("Kapitel übersprungen. Du kannst es jederzeit über das Tutorial-Menü neu starten.")));
        else
            m_shell->showToast(ui(QStringLiteral("Chapter 1 complete — well done! Chapter 2 is waiting for you."),
                                   QStringLiteral("Kapitel 1 geschafft — super! Kapitel 2 wartet auf dich.")));
    }

    /* When a chapter is completed, open the level overview so the user can
     * see the finished progress and choose what to do next. */
    if (skipped == false)
        QTimer::singleShot(200, this, [this]() { showStartDialog(); });
}

bool TutorialManager::fixtureDeletionAllowed(quint32 id)
{
    Q_UNUSED(id)

    if (m_active == false || m_suppressDeletionWarning == true)
        return true;

    /* The first deletion attempt is stopped so the tutorial stage stays
     * intact. The warning explains why; a second attempt is allowed. */
    if (m_deletionBlockActive == true)
        return false;

    if (m_fixtureDeletionWarned == true)
        return true;

    m_fixtureDeletionWarned = true;
    m_deletionBlockActive = true;
    QTimer::singleShot(0, this, &TutorialManager::showFixtureDeletionWarning);
    return false;
}

void TutorialManager::showFixtureDeletionWarning()
{
    m_deletionBlockActive = false;
    if (m_active == false || m_app == NULL)
        return;

    const bool german = TutorialContent::isGermanLanguage();
    QMessageBox box(m_app);
    box.setWindowTitle(german ? QStringLiteral("Vorsicht!") : QStringLiteral("Careful!"));
    box.setIconPixmap(AppIcons::pixmap("triangle-alert", 56, QColor("#FF4444")));
    box.setTextFormat(Qt::RichText);
    box.setText(QString("<h2 style='color:#FF4444; margin:0;'>%1</h2>")
                    .arg(german ? QStringLiteral("Du hast versucht, ein Gerät während des Tutorials zu löschen!")
                                : QStringLiteral("You tried to delete a fixture during the tutorial!")));
    box.setInformativeText(QString("<p style='color:#FFD6D6; font-size:14px;'>%1</p>"
                                   "<p style='color:#FF6B6B; font-size:15px; font-weight:bold;'>%2</p>"
                                   "<p style='color:#FFD6D6; font-size:14px;'>%3</p>")
        .arg(german
                ? QStringLiteral("Das ist nicht Teil des Tutorials. Das Löschen von Geräten ist später eine mächtige Aktion — sei dabei sehr vorsichtig.")
                : QStringLiteral("This is not part of the tutorial. Deleting fixtures is a powerful action later — please be very careful."))
        .arg(german
                ? QStringLiteral("QLC+ hat diesen ersten Versuch gestoppt. Das Gerät ist noch da. Beim nächsten Versuch wird es gelöscht und das Tutorial kann dadurch unlösbar werden.")
                : QStringLiteral("QLC+ stopped this first attempt. The fixture is still there. If you try again it will be deleted, and the tutorial may become impossible to complete."))
        .arg(german
                ? QStringLiteral("Fahre am besten ohne Löschen fort.")
                : QStringLiteral("It is best to continue without deleting anything.")));
    box.setStandardButtons(QMessageBox::Ok);
    box.setDefaultButton(QMessageBox::Ok);
    box.setStyleSheet(
        "QMessageBox { background-color: #2B0A0A; }"
        "QMessageBox QLabel { color: #FFD6D6; }"
        "QMessageBox QPushButton {"
        " background-color: #A31616; color: white; border: 1px solid #FF5555;"
        " padding: 6px 22px; border-radius: 4px; min-width: 80px;"
        "}"
        "QMessageBox QPushButton:hover { background-color: #D01B1B; }");
    box.exec();
}

void TutorialManager::hideFloatingUi()
{
    if (m_overlay != NULL)
        m_overlay->hideOverlay();
    if (m_3dPanel != NULL)
        m_3dPanel->hide();
    m_overlayShownForStep = false;
}

/* ------------------------------------------------------------------ */
/* Validation                                                         */
/* ------------------------------------------------------------------ */

bool TutorialManager::validatorSatisfied()
{
    Step *step = currentStep();
    if (step == NULL)
        return false;

    const FixtureKind kind = fixtureKindFromId(step->params.value("kind").toString());

    switch (step->validator)
    {
    case Validator::None:
        return true;

    case Validator::ModeOperate:
        return m_doc != NULL && m_doc->mode() == Doc::Operate;

    case Validator::ModeDesign:
        return m_doc != NULL && m_doc->mode() == Doc::Design;

    case Validator::ModeOperateThenDesign:
        return m_operateVisited == true && m_doc != NULL && m_doc->mode() == Doc::Design;

    case Validator::FixtureAdded:
    {
        if (step->params.value("kind").toString().isEmpty() == true)
            return false;
        const int baseline = m_fixtureBaseline.value(kind, 0);
        if (countFixtures(kind) <= baseline)
            return false;

        Fixture *fixture = trackedFixture(kind);
        if (fixture == NULL)
            return false;

        return fixture->name().compare(m_expectedSlotName, Qt::CaseInsensitive) == 0
            && int(fixture->channels()) == m_expectedChannels
            && fixture->address() == m_expectedAddress;
    }

    case Validator::SimpleDeskAbove:
    case Validator::SimpleDeskChanged:
    case Validator::SimpleDeskEquals:
    case Validator::SimpleDeskReset:
    {
        Fixture *fixture = trackedFixture(kind);
        SimpleDesk *desk = SimpleDesk::instance();
        if (fixture == NULL || desk == NULL)
            return false;

        const QString role = step->params.value("channel", "intensity").toString();
        const int channel = channelIndexForRole(fixture, role);
        if (channel < 0)
            return false;

        const int value = int(desk->fixtureChannelValue(fixture->id(), quint32(channel)));
        const bool overridden = desk->isFixtureChannelOverridden(fixture->id(), quint32(channel));

        if (step->validator == Validator::SimpleDeskAbove)
            return overridden == true && value > step->params.value("min", 0).toInt();
        if (step->validator == Validator::SimpleDeskChanged)
        {
            const int start = m_stepStartValues.value(step->id, -1);
            return overridden == true && start >= 0 && value != start;
        }
        if (step->validator == Validator::SimpleDeskEquals)
            return overridden == true && value == step->params.value("value", 0).toInt();
        return overridden == false && value == 0;
    }

    case Validator::GroupedView:
    {
        SimpleDesk *desk = SimpleDesk::instance();
        return desk != NULL && desk->isGroupedView();
    }

    case Validator::LedColours:
    {
        Fixture *led = trackedFixture(FixtureKind::LED);
        SimpleDesk *desk = SimpleDesk::instance();
        return led != NULL && desk != NULL
            && ledDimmerIsOn(led, desk) == true
            && m_ledColourStates.count() >= step->params.value("count", 3).toInt();
    }

    case Validator::MovingHeadMoves:
        return m_movingHeadStates.count() >= step->params.value("count", 3).toInt();

    case Validator::AllChannelsReset:
        return allTrackedChannelsReset();

    case Validator::FixtureCount:
        return m_doc != NULL && m_doc->fixtures().count() >= step->params.value("count", 1).toInt();

    case Validator::CameraMoved:
        return m_cameraMoved;

    case Validator::ProjectSaved:
        return m_projectSaved;

    case Validator::ManualAction:
        return m_manualActionDone;

    default:
        return false;
    }
}

void TutorialManager::updateRuntimeSamples()
{
    Step *step = currentStep();
    if (step == NULL)
        return;

    SimpleDesk *desk = SimpleDesk::instance();
    if (desk == NULL)
        return;

    if (step->validator == Validator::LedColours)
    {
        Fixture *fixture = trackedFixture(FixtureKind::LED);
        if (fixture == NULL)
            return;

        bool dimmerOn = true;
        bool hasRgb = false;
        const QString key = ledColourKey(fixture, desk, dimmerOn, hasRgb);
        Q_UNUSED(dimmerOn)
        if (key.isEmpty() == false)
            m_ledColourStates.insert(key);
    }
    else if (step->validator == Validator::MovingHeadMoves)
    {
        Fixture *fixture = trackedFixture(FixtureKind::MovingHead);
        if (fixture == NULL)
            return;

        const QPair<int, int> channels = TutorialUtils::panTiltChannels(fixture);
        if (channels.first < 0 || channels.second < 0)
            return;

        const int pan = int(desk->fixtureChannelValue(fixture->id(), quint32(channels.first)));
        const int tilt = int(desk->fixtureChannelValue(fixture->id(), quint32(channels.second)));
        const bool panMoved = desk->isFixtureChannelOverridden(fixture->id(), quint32(channels.first));
        const bool tiltMoved = desk->isFixtureChannelOverridden(fixture->id(), quint32(channels.second));

        /* Both axes must be touched: moving only one fader is not enough. */
        if (panMoved == true && tiltMoved == true && (pan > 0 || tilt > 0))
            m_movingHeadStates.insert(QString("%1:%2").arg(pan).arg(tilt));
    }
}

bool TutorialManager::allTrackedChannelsReset() const
{
    SimpleDesk *desk = SimpleDesk::instance();
    if (desk == NULL)
        return false;

    for (auto it = m_tutorialFixtures.constBegin(); it != m_tutorialFixtures.constEnd(); ++it)
    {
        Fixture *fixture = m_doc != NULL ? m_doc->fixture(it.value()) : NULL;
        if (fixture == NULL)
            continue;
        for (quint32 ch = 0; ch < fixture->channels(); ch++)
        {
            if (desk->isFixtureChannelOverridden(fixture->id(), ch) == true)
                return false;
        }
    }

    return true;
}

/* ------------------------------------------------------------------ */
/* Tutorial fixtures and placement                                    */
/* ------------------------------------------------------------------ */

Fixture *TutorialManager::trackedFixture(FixtureKind kind) const
{
    if (m_doc == NULL)
        return NULL;
    const quint32 id = m_tutorialFixtures.value(kind, Fixture::invalidId());
    if (id == Fixture::invalidId())
        return NULL;
    return m_doc->fixture(id);
}

int TutorialManager::countFixtures(FixtureKind kind) const
{
    if (m_doc == NULL)
        return 0;

    int count = 0;
    for (Fixture *fixture : m_doc->fixtures())
    {
        if (TutorialUtils::fixtureMatchesKind(fixture, kind) == true)
            count++;
    }
    return count;
}

bool TutorialManager::slotNameUsed(const QString &name) const
{
    if (m_doc == NULL)
        return false;

    for (Fixture *fixture : m_doc->fixtures())
    {
        if (fixture->name().compare(name, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QString TutorialManager::nextFreeSlotName(FixtureKind kind) const
{
    const QStringList names = TutorialUtils::fixtureSlotNames(kind);
    for (const QString &name : names)
    {
        if (slotNameUsed(name) == false)
            return name;
    }
    return names.isEmpty() ? QString() : names.first();
}

QString TutorialManager::fixtureValidationProblem() const
{
    Fixture *fixture = trackedFixture(m_expectedKind);
    if (fixture == NULL)
        return ui(QStringLiteral("Waiting for the new fixture…"),
                  QStringLiteral("Warte auf das neue Gerät…"));

    if (fixture->name().compare(m_expectedSlotName, Qt::CaseInsensitive) != 0)
        return ui(QStringLiteral("Set the name to “%1”.").arg(m_expectedSlotName),
                  QStringLiteral("Setze den Namen auf „%1“.").arg(m_expectedSlotName));

    if (int(fixture->channels()) != m_expectedChannels)
        return ui(QStringLiteral("Set the channel count to %1.").arg(m_expectedChannels),
                  QStringLiteral("Stelle die Kanalanzahl auf %1.").arg(m_expectedChannels));

    if (fixture->address() != m_expectedAddress)
        return ui(QStringLiteral("Set the DMX address to %1.").arg(QString::number(m_expectedAddress + 1).rightJustified(3, QChar('0'))),
                  QStringLiteral("Stelle die DMX-Adresse auf %1.").arg(QString::number(m_expectedAddress + 1).rightJustified(3, QChar('0'))));

    return QString();
}

void TutorialManager::captureFixtureNames()
{
    if (m_doc == NULL)
        return;

    for (FixtureKind kind : { FixtureKind::Dimmer, FixtureKind::LED, FixtureKind::MovingHead })
    {
        Fixture *found = NULL;
        const QStringList slotNames = TutorialUtils::fixtureSlotNames(kind);

        /* Prefer a fixture that already uses one of the logical slot names,
         * so resumed tutorials keep showing the correct examples. */
        for (const QString &slot : slotNames)
        {
            for (Fixture *fixture : m_doc->fixtures())
            {
                if (TutorialUtils::fixtureMatchesKind(fixture, kind) == true
                    && fixture->name().compare(slot, Qt::CaseInsensitive) == 0)
                {
                    found = fixture;
                    break;
                }
            }
            if (found != NULL)
                break;
        }

        if (found == NULL)
        {
            for (Fixture *fixture : m_doc->fixtures())
            {
                if (TutorialUtils::fixtureMatchesKind(fixture, kind) == true)
                {
                    found = fixture;
                    break;
                }
            }
        }

        if (found != NULL)
        {
            m_tutorialFixtures.insert(kind, found->id());
            m_fixtureNames.insert(kind, found->name());
        }
        else
        {
            m_tutorialFixtures.remove(kind);
            m_fixtureNames.insert(kind, nextFreeSlotName(kind));
        }
    }
}

void TutorialManager::normalizeTutorialFixtures()
{
    if (m_doc == NULL)
        return;

    for (FixtureKind kind : { FixtureKind::Dimmer, FixtureKind::LED, FixtureKind::MovingHead })
    {
        const QStringList slotNames = TutorialUtils::fixtureSlotNames(kind);
        QList<Fixture *> fixtures;
        for (Fixture *fixture : m_doc->fixtures())
        {
            if (TutorialUtils::fixtureMatchesKind(fixture, kind) == true)
                fixtures.append(fixture);
        }

        QSet<Fixture *> assigned;
        for (const QString &slotName : slotNames)
        {
            for (Fixture *fixture : fixtures)
            {
                if (assigned.contains(fixture) == false
                    && fixture->name().compare(slotName, Qt::CaseInsensitive) == 0)
                {
                    assigned.insert(fixture);
                    break;
                }
            }
        }

        /* Give the remaining fixtures the remaining logical slot names. This
         * upgrades workspaces created by an older tutorial version and keeps
         * the final stage layout consistent. */
        for (const QString &slotName : slotNames)
        {
            bool used = false;
            for (Fixture *fixture : fixtures)
            {
                if (fixture->name().compare(slotName, Qt::CaseInsensitive) == 0)
                {
                    used = true;
                    break;
                }
            }
            if (used == true)
                continue;

            for (Fixture *fixture : fixtures)
            {
                if (assigned.contains(fixture) == true)
                    continue;
                fixture->setName(slotName);
                assigned.insert(fixture);
                break;
            }
        }
    }
}

void TutorialManager::layoutTutorialFixtures()
{
    if (m_doc == NULL)
        return;

    for (FixtureKind kind : { FixtureKind::Dimmer, FixtureKind::LED, FixtureKind::MovingHead })
    {
        for (const QString &slotName : TutorialUtils::fixtureSlotNames(kind))
        {
            for (Fixture *fixture : m_doc->fixtures())
            {
                if (fixture->name().compare(slotName, Qt::CaseInsensitive) == 0)
                {
                    placeFixture(fixture);
                    break;
                }
            }
        }
    }
}

void TutorialManager::trackFixture(quint32 id)
{
    if (m_doc == NULL)
        return;
    Fixture *fixture = m_doc->fixture(id);
    if (fixture == NULL)
        return;

    for (FixtureKind kind : { FixtureKind::Dimmer, FixtureKind::LED, FixtureKind::MovingHead })
    {
        if (TutorialUtils::fixtureMatchesKind(fixture, kind) == true)
        {
            m_tutorialFixtures.insert(kind, id);
            if (fixture->name().isEmpty() == false)
                m_fixtureNames.insert(kind, fixture->name());
            break;
        }
    }
}

void TutorialManager::placeFixture(Fixture *fixture)
{
    if (fixture == NULL || m_doc == NULL)
        return;

    MonitorProperties *props = m_doc->monitorProperties();
    if (props == NULL)
        return;

    FixtureKind kind = FixtureKind::Dimmer;
    if (TutorialUtils::fixtureMatchesKind(fixture, FixtureKind::LED) == true)
        kind = FixtureKind::LED;
    else if (TutorialUtils::fixtureMatchesKind(fixture, FixtureKind::MovingHead) == true)
        kind = FixtureKind::MovingHead;

    const QStringList slotNames = TutorialUtils::fixtureSlotNames(kind);
    int slot = -1;
    for (int i = 0; i < slotNames.count(); i++)
    {
        if (fixture->name().compare(slotNames.at(i), Qt::CaseInsensitive) == 0)
        {
            slot = i;
            break;
        }
    }
    if (slot < 0)
    {
        /* A fixture with an unexpected name: put it on the first free slot,
         * without renaming it (the task validator will explain the mismatch). */
        for (int i = 0; i < slotNames.count(); i++)
        {
            bool used = false;
            for (Fixture *other : m_doc->fixtures())
            {
                if (other != fixture
                    && other->name().compare(slotNames.at(i), Qt::CaseInsensitive) == 0)
                {
                    used = true;
                    break;
                }
            }
            if (used == false)
            {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0)
        slot = 0;

    StageGeometry *stage = StageGeometry::instance();
    StageGeom::Room room(0.0, 10.0, 0.0, 8.0, -0.5, 6.0);
    double stageWidth = 8.0;
    double stageDepth = 4.0;
    if (stage != NULL)
    {
        room = stage->room();
        stageWidth = stage->stageWidth();
        stageDepth = stage->stageDepth();
    }

    /* The stage itself is always at world (0,0); stageOffset only places it
     * inside the room. The 3D floor is rendered at the origin. */
    const double stageX = 0.0;
    const double stageY = 0.0;
    const double trussInset = 0.15;
    const double trussTop = 4.0;
    /* All fixtures hang below the top chord of the truss, not inside it. */
    const double fixtureZ = trussTop - 0.45;
    const double frontTrussY = stageY + stageDepth - trussInset;

    double worldX = stageX + stageWidth * 0.5;
    double worldY = frontTrussY;
    double height = fixtureZ;
    double yaw = 180.0;
    double pitch = 0.0;

    if (kind == FixtureKind::Dimmer)
    {
        /* Three dimmers under the front truss, facing the stage. */
        worldX = stageX + stageWidth * (0.3 + 0.2 * slot);
        worldY = frontTrussY;
        yaw = 180.0;
        pitch = -45.0;
    }
    else if (kind == FixtureKind::LED)
    {
        /* Six LEDs under the left/right top trusses, facing down. */
        const bool left = slot < 3;
        const int index = left ? slot : slot - 3;
        worldX = left ? stageX + trussInset : stageX + stageWidth - trussInset;
        worldY = stageY + stageDepth * (0.25 + 0.25 * index);
        yaw = left ? 90.0 : -90.0;
        pitch = -90.0;
    }
    else
    {
        /* Two moving heads under the front truss, facing the stage. */
        worldX = stageX + stageWidth * (slot == 0 ? 0.1 : 0.9);
        worldY = frontTrussY;
        yaw = 180.0;
    }

    const double monitorX = (worldX - room.minX()) * 1000.0;
    const double monitorY = (room.maxY() - worldY) * 1000.0;
    props->setFixturePosition(fixture->id(), 0, 0, QVector3D(monitorX, monitorY, 0));

    auto applyTransform = [&](FixtureScene *scene)
    {
        if (scene == NULL)
            return;
        scene->setHeight(fixture->id(), height);
        scene->setOrientation(fixture->id(), yaw, pitch);
    };

    Preview3D *preview = Preview3D::instance();
    if (preview != NULL)
        applyTransform(preview->fixtureScene());

    /* The tutorial 3D window has its own fixture scene following the Doc mode. */
    if (m_3dPanel != NULL)
        applyTransform(m_3dPanel->fixtureScene());
}

void TutorialManager::addExampleFixtures()
{
    const int added = TutorialFixtureFactory::addRemainingExampleLamps(m_doc);

    m_manualActionDone = added > 0;
    if (added == 0 && m_shell != NULL)
    {
        m_shell->showToast(ui(QStringLiteral("Could not add the example lamps. Check the installed fixture definitions."),
                              QStringLiteral("Die Beispiellampen konnten nicht hinzugefügt werden. Prüfe die installierten Gerätedefinitionen.")),
                           true);
    }

    if (m_3dPanel != NULL && m_3dPanel->isVisible() == false)
        show3DPanel(true);

    saveTutorialWorkspace(true);
    saveProgress();
    updateOverlay(true);
}

/* ------------------------------------------------------------------ */
/* Overlay data and target resolution                                 */
/* ------------------------------------------------------------------ */

TutorialOverlayData TutorialManager::buildOverlayData(bool &canContinue)
{
    TutorialOverlayData data;
    Step *step = currentStep();
    if (step == NULL)
    {
        canContinue = false;
        return data;
    }

    const Tutorial::Chapter &chapter = m_chapters.at(m_chapterIndex);
    data.chapterTitle = TutorialContent::text(chapter.title);
    data.stepTitle = placeholderText(TutorialContent::text(step->title));
    data.stepBody = placeholderText(TutorialContent::text(step->body));
    data.stepNumber = m_stepIndex + 1;
    data.stepCount = chapter.steps.count();
    data.completion = step->completion;
    data.skippable = step->skippable && step->completion == false;
    data.canGoBack = m_stepIndex > 0;
    data.showAction = step->actionText.isEmpty() == false;
    data.actionText = placeholderText(TutorialContent::text(step->actionText));

    static const QStringList gentleTargets = QStringList()
        << QStringLiteral("fixturesPage")
        << QStringLiteral("functionsPage")
        << QStringLiteral("showsPage")
        << QStringLiteral("vcPage")
        << QStringLiteral("simpleDeskPage")
        << QStringLiteral("stageGeometryPage")
        << QStringLiteral("preview3dPage")
        << QStringLiteral("ioPage");
    static const QStringList pageTourSteps = QStringList()
        << QStringLiteral("fixtures-page")
        << QStringLiteral("functions-page")
        << QStringLiteral("shows-page")
        << QStringLiteral("vc-page")
        << QStringLiteral("simple-desk-page")
        << QStringLiteral("stage-geometry-page")
        << QStringLiteral("preview3d-page")
        << QStringLiteral("io-page");
    static const QStringList noDimSteps = QStringList();
    data.gentleDim = gentleTargets.contains(step->target)
                  || pageTourSteps.contains(step->id)
                  || noDimSteps.contains(step->id);

    static const QStringList freePlacementSteps = QStringList()
        << QStringLiteral("dimmer-on")
        << QStringLiteral("dimmer-127")
        << QStringLiteral("dimmer-input")
        << QStringLiteral("led-channels")
        << QStringLiteral("led-dimmer")
        << QStringLiteral("led-colours")
        << QStringLiteral("movinghead-dimmer")
        << QStringLiteral("movinghead-shutter")
        << QStringLiteral("movinghead-color-slider")
        << QStringLiteral("movinghead-color-preset")
        << QStringLiteral("movinghead-control");
    data.freePlacement = freePlacementSteps.contains(step->id);
    data.movable = data.freePlacement;

    const QString labelKindId = step->params.value("kind").toString();
    if (labelKindId.isEmpty() == false)
    {
        const FixtureKind labelKind = fixtureKindFromId(labelKindId);
        if (step->validator == Validator::FixtureAdded)
        {
            data.showFixtureLabel = true;
            data.fixtureLabelName = m_expectedSlotName;
            data.fixtureLabelChannels = m_expectedChannels;
            data.fixtureLabelAddress = m_expectedAddress;
            data.fixtureLabelValid = false;
        }
        else if (step->params.value("showFixtureLabel", false).toBool() == true)
        {
            Fixture *fixture = trackedFixture(labelKind);
            if (fixture != NULL)
            {
                data.showFixtureLabel = true;
                data.fixtureLabelName = fixture->name();
                data.fixtureLabelChannels = int(fixture->channels());
                data.fixtureLabelAddress = fixture->address();
                data.fixtureLabelValid = true;
            }
        }
    }

    const bool revisited = m_revisit
        && m_progress.chapter(currentChapterId()).isStepCompleted(step->id);
    const bool satisfied = step->validator == Validator::None || validatorSatisfied();

    canContinue = satisfied || step->completion == true || revisited;
    data.canGoNext = canContinue;
    data.waiting = canContinue == false;

    if (step->completion == true)
        data.status.clear();
    else if (revisited == true)
        data.status = ui(QStringLiteral("This step is already completed."),
                         QStringLiteral("Dieser Schritt ist bereits erledigt."));
    else if (step->validator == Validator::None)
    {
        data.informational = true;
        data.status = ui(QStringLiteral("Read the information, then click Next to continue."),
                         QStringLiteral("Lies die Informationen und klicke dann auf Weiter."));
    }
    else if (satisfied == true)
        data.status = ui(QStringLiteral("Task complete — well done!"),
                         QStringLiteral("Aufgabe erledigt — super!"));
    else
        data.status = statusText();

    if (m_manualActionDone == true)
    {
        data.showAction = false;
        data.actionText.clear();
    }

    return data;
}

QString TutorialManager::statusText()
{
    Step *step = currentStep();
    if (step == NULL)
        return QString();

    switch (step->validator)
    {
    case Validator::ModeOperate:
        return ui(QStringLiteral("Switch to Operate mode using the top-right switch."),
                  QStringLiteral("Wechsle über den Schalter oben rechts in den Bedienungsmodus."));

    case Validator::ModeDesign:
        return ui(QStringLiteral("Switch back to Design mode using the top-right switch."),
                  QStringLiteral("Wechsle über den Schalter oben rechts zurück in den Design-Modus."));

    case Validator::ModeOperateThenDesign:
        if (m_operateVisited == true)
            return ui(QStringLiteral("Now switch back to Design mode."),
                      QStringLiteral("Wechsle jetzt zurück in den Design-Modus."));
        return ui(QStringLiteral("Switch to Operate mode first."),
                  QStringLiteral("Wechsle zuerst in den Bedienungsmodus."));

    case Validator::FixtureAdded:
    {
        if (m_invalidFixtureMessage.isEmpty() == false)
            return m_invalidFixtureMessage;
        const QString problem = fixtureValidationProblem();
        if (problem.isEmpty() == false)
            return problem;
        return ui(QStringLiteral("Waiting for the new fixture…"),
                  QStringLiteral("Warte auf das neue Gerät…"));
    }

    case Validator::SimpleDeskAbove:
        return ui(QStringLiteral("Move the fader above 0 to continue."),
                  QStringLiteral("Bewege den Regler über 0, um fortzufahren."));

    case Validator::SimpleDeskChanged:
        return ui(QStringLiteral("Use the channel icon and choose a different colour."),
                  QStringLiteral("Nutze das Kanal-Symbol und wähle eine andere Farbe."));

    case Validator::SimpleDeskEquals:
        return ui(QStringLiteral("Set the value to exactly %1.").arg(step->params.value("value", 0).toInt()),
                  QStringLiteral("Stelle den Wert auf genau %1.").arg(step->params.value("value", 0).toInt()));

    case Validator::SimpleDeskReset:
        return ui(QStringLiteral("Reset the channel with the small x."),
                  QStringLiteral("Setze den Kanal mit dem kleinen x zurück."));

    case Validator::GroupedView:
        return ui(QStringLiteral("Click the folder button to group the channels."),
                  QStringLiteral("Klicke auf den Ordner-Knopf, um die Kanäle zu gruppieren."));

    case Validator::LedColours:
    {
        Fixture *led = trackedFixture(FixtureKind::LED);
        SimpleDesk *desk = SimpleDesk::instance();
        const int needed = step->params.value("count", 3).toInt();
        const bool hasRgb = led != NULL && TutorialUtils::colourChannels(led).isEmpty() == false;

        /* Show the colour progress first. Only once enough colours are set do
         * we mention that the lamp itself is still dark. Do not tell the user
         * what to do about it — the task is about discovering the controls. */
        if (m_ledColourStates.count() < needed)
        {
            if (hasRgb == false)
                return ui(QStringLiteral("Vary Hue and Saturation. Colours tried: %1 / %2")
                              .arg(m_ledColourStates.count()).arg(needed),
                          QStringLiteral("Variiere Farbton und Sättigung. Farben probiert: %1 / %2")
                              .arg(m_ledColourStates.count()).arg(needed));
            return ui(QStringLiteral("Colours tried: %1 / %2").arg(m_ledColourStates.count()).arg(needed),
                      QStringLiteral("Farben probiert: %1 / %2").arg(m_ledColourStates.count()).arg(needed));
        }

        if (led != NULL && desk != NULL && ledDimmerIsOn(led, desk) == false)
            return ui(QStringLiteral("The lamp is still not on."),
                      QStringLiteral("Die Lampe ist noch nicht an."));

        return ui(QStringLiteral("Colours tried: %1 / %2").arg(m_ledColourStates.count()).arg(needed),
                  QStringLiteral("Farben probiert: %1 / %2").arg(m_ledColourStates.count()).arg(needed));
    }

    case Validator::MovingHeadMoves:
    {
        Fixture *head = trackedFixture(FixtureKind::MovingHead);
        SimpleDesk *desk = SimpleDesk::instance();
        if (head != NULL && desk != NULL)
        {
            const QPair<int, int> channels = TutorialUtils::panTiltChannels(head);
            if (channels.first >= 0 && channels.second >= 0)
            {
                const bool panMoved = desk->isFixtureChannelOverridden(head->id(), quint32(channels.first));
                const bool tiltMoved = desk->isFixtureChannelOverridden(head->id(), quint32(channels.second));
                if (panMoved == false || tiltMoved == false)
                    return ui(QStringLiteral("Move BOTH Pan and Tilt. Positions tried: %1 / %2")
                                  .arg(m_movingHeadStates.count()).arg(step->params.value("count", 3).toInt()),
                              QStringLiteral("Bewege sowohl Pan als auch Tilt. Positionen probiert: %1 / %2")
                                  .arg(m_movingHeadStates.count()).arg(step->params.value("count", 3).toInt()));
            }
        }
        return ui(QStringLiteral("Positions tried: %1 / %2").arg(m_movingHeadStates.count()).arg(step->params.value("count", 3).toInt()),
                  QStringLiteral("Positionen probiert: %1 / %2").arg(m_movingHeadStates.count()).arg(step->params.value("count", 3).toInt()));
    }

    case Validator::AllChannelsReset:
        return ui(QStringLiteral("Use Reset universe to clear all channels."),
                  QStringLiteral("Nutze Universum zurücksetzen, um alle Kanäle zu löschen."));

    case Validator::FixtureCount:
        return ui(QStringLiteral("The stage needs at least %1 lamps.").arg(step->params.value("count", 1).toInt()),
                  QStringLiteral("Die Bühne braucht mindestens %1 Lampen.").arg(step->params.value("count", 1).toInt()));

    case Validator::CameraMoved:
        return ui(QStringLiteral("Drag or zoom in the 3D window to explore the stage."),
                  QStringLiteral("Ziehe oder zoome im 3D-Fenster, um die Bühne zu erkunden."));

    case Validator::ProjectSaved:
        return ui(QStringLiteral("Use Save (not Save As) to continue."),
                  QStringLiteral("Nutze Speichern (nicht Speichern unter), um fortzufahren."));

    case Validator::ManualAction:
        return ui(QStringLiteral("Use the button below to continue."),
                  QStringLiteral("Nutze den Knopf unten, um fortzufahren."));

    default:
        return QString();
    }
}

void TutorialManager::updateOverlay(bool force)
{
    if (m_active == false || m_overlay == NULL)
        return;

    Step *step = currentStep();
    if (step == NULL)
        return;

    bool canContinue = false;
    TutorialOverlayData data = buildOverlayData(canContinue);
    QList<QWidget *> targets;
    if (step->completion == false)
        targets = resolveTargets(step->target);

    const QString signature = data.status + (canContinue ? "|1" : "|0")
        + (data.showAction ? "|a" : "|");

    bool targetsChanged = (m_overlayTargets.count() != targets.count());
    if (targetsChanged == false)
    {
        for (int i = 0; i < targets.count(); ++i)
        {
            if (m_overlayTargets.at(i).data() != targets.at(i))
            {
                targetsChanged = true;
                break;
            }
        }
    }

    if (force == true || m_overlayShownForStep == false)
    {
        m_overlay->showForStep(data, targets);
        m_overlayShownForStep = true;
        m_overlayStatus = signature;
        m_overlayTargets.clear();
        for (QWidget *target : targets)
            m_overlayTargets << target;
    }
    else if (targetsChanged == true || m_overlayStatus != signature)
    {
        m_overlay->updateStepData(data, targets);
        m_overlayStatus = signature;
        m_overlayTargets.clear();
        for (QWidget *target : targets)
            m_overlayTargets << target;
    }
}

QList<QWidget *> TutorialManager::resolveTargets(const QString &key)
{
    QList<QWidget *> targets;

    if (key == QStringLiteral("movingHeadMoveChannels"))
    {
        Fixture *fixture = trackedFixture(FixtureKind::MovingHead);
        SimpleDesk *desk = SimpleDesk::instance();
        if (fixture != NULL && desk != NULL && desk->isGroupedView())
        {
            const int channels[] = {
                channelIndexForRole(fixture, QStringLiteral("pan")),
                channelIndexForRole(fixture, QStringLiteral("panFine")),
                channelIndexForRole(fixture, QStringLiteral("tilt")),
                channelIndexForRole(fixture, QStringLiteral("tiltFine"))
            };
            for (int channel : channels)
            {
                if (channel < 0)
                    continue;
                QWidget *widget = desk->channelWidget(fixture->id(), quint32(channel));
                if (widget != NULL)
                    targets << widget;
            }
        }

        /* If the grouped consoles are not available, highlight the whole
         * moving-head console rather than nothing. */
        if (targets.isEmpty() == true)
        {
            QWidget *console = targetForFixtureConsole(FixtureKind::MovingHead);
            if (console != NULL)
                targets << console;
        }
        return targets;
    }

    QWidget *target = resolveTarget(key);
    if (target != NULL)
        targets << target;
    return targets;
}

QWidget *TutorialManager::resolveTarget(const QString &key)
{
    if (key.isEmpty())
        return NULL;

    if (key == "navRail")
        return m_app->navigationWidget();
    if (key == "modeSwitch")
        return m_app->modeSwitchWidget();
    if (key == "commandBar")
        return m_app->commandBar();
    if (key == "saveAction")
        return m_app->actionWidget(m_app->fileSaveAction());
    if (key == "newAction")
        return m_app->actionWidget(m_app->fileNewAction());
    if (key == "openAction")
        return m_app->actionWidget(m_app->fileOpenAction());
    if (key == "fixturesPage")
        return m_app->pageByClassName("FixtureManager");
    if (key == "functionsPage")
        return m_app->pageByClassName("FunctionManager");
    if (key == "showsPage")
        return m_app->pageByClassName("ShowManager");
    if (key == "vcPage")
        return m_app->pageByClassName("VirtualConsole");
    if (key == "simpleDeskPage")
        return m_app->pageByClassName("SimpleDesk");
    if (key == "stageGeometryPage")
        return m_app->pageByClassName("StageGeometry");
    if (key == "preview3dPage")
        return m_app->pageByClassName("Preview3D");
    if (key == "ioPage")
        return m_app->pageByClassName("InputOutputManager");
    if (key == "addFixtureButton")
    {
        FixtureManager *manager = FixtureManager::instance();
        return manager != NULL ? manager->addFixtureButtonWidget() : NULL;
    }
    if (key == "fixtureTree")
    {
        FixtureManager *manager = FixtureManager::instance();
        return manager != NULL ? manager->fixtureTreeWidget() : NULL;
    }
    if (key == "simpleDeskViewMode")
    {
        SimpleDesk *desk = SimpleDesk::instance();
        return desk != NULL ? desk->viewModeButtonWidget() : NULL;
    }
    if (key == "simpleDeskReset")
    {
        SimpleDesk *desk = SimpleDesk::instance();
        return desk != NULL ? desk->resetUniverseButtonWidget() : NULL;
    }
    if (key == "dimmerSlider")
        return targetForFixtureSlider(FixtureKind::Dimmer);
    if (key == "dimmerValueInput")
        return targetForFixtureValueInput(FixtureKind::Dimmer);
    if (key == "dimmerReset")
        return targetForFixtureChannel(FixtureKind::Dimmer, true);
    if (key == "ledDimmerSlider")
        return targetForFixtureRoleSlider(FixtureKind::LED, QStringLiteral("intensity"));
    if (key == "movingHeadDimmerSlider")
        return targetForFixtureRoleSlider(FixtureKind::MovingHead, QStringLiteral("intensity"));
    if (key == "movingHeadShutterSlider")
        return targetForFixtureRoleSlider(FixtureKind::MovingHead, QStringLiteral("shutter"));
    if (key == "movingHeadColorSlider")
        return targetForFixtureRoleSlider(FixtureKind::MovingHead, QStringLiteral("colour"));
    if (key == "movingHeadColorPreset")
        return targetForFixtureRolePreset(FixtureKind::MovingHead, QStringLiteral("colour"));
    if (key == "ledConsole")
        return targetForFixtureConsole(FixtureKind::LED);
    if (key == "movingHeadConsole")
        return targetForFixtureConsole(FixtureKind::MovingHead);
    if (key == "tutorial3DPanel")
        return m_3dPanel;
    if (key == "tutorial3DView")
        return m_3dPanel != NULL ? m_3dPanel->viewWidget() : NULL;

    return NULL;
}

void TutorialManager::clearTutorialInputLocks()
{
    if (m_lockedChannel.isNull() == false && m_doc != NULL)
    {
        ConsoleChannel *channel = qobject_cast<ConsoleChannel *>(m_lockedChannel.data());
        if (channel != NULL)
        {
            channel->setTutorialSliderEnabled(true);
            channel->setTutorialValueInputEnabled(true);
            channel->setTutorialPresetEnabled(true);
        }
    }
    m_lockedChannel = NULL;
    m_lockedSliderEnabled = true;
    m_lockedInputEnabled = true;
    m_lockedPresetEnabled = true;
}

void TutorialManager::applyTutorialInputLocks()
{
    clearTutorialInputLocks();

    Step *step = currentStep();
    if (step == NULL || m_doc == NULL)
        return;

    FixtureKind kind = FixtureKind::Dimmer;
    QString role = QStringLiteral("intensity");
    bool sliderEnabled = true;
    bool inputEnabled = true;
    bool presetEnabled = true;
    bool lock = false;

    if (step->id == QStringLiteral("dimmer-127"))
    {
        kind = FixtureKind::Dimmer;
        inputEnabled = false;
        lock = true;
    }
    else if (step->id == QStringLiteral("dimmer-input"))
    {
        kind = FixtureKind::Dimmer;
        sliderEnabled = false;
        lock = true;
    }
    else if (step->id == QStringLiteral("movinghead-shutter"))
    {
        kind = FixtureKind::MovingHead;
        role = QStringLiteral("shutter");
        inputEnabled = false;
        presetEnabled = false;
        lock = true;
    }
    else if (step->id == QStringLiteral("movinghead-color-slider"))
    {
        kind = FixtureKind::MovingHead;
        role = QStringLiteral("colour");
        inputEnabled = false;
        presetEnabled = false;
        lock = true;
    }
    else if (step->id == QStringLiteral("movinghead-color-preset"))
    {
        kind = FixtureKind::MovingHead;
        role = QStringLiteral("colour");
        sliderEnabled = false;
        inputEnabled = false;
        presetEnabled = true;
        lock = true;
    }

    if (lock == false)
        return;

    Fixture *fixture = trackedFixture(kind);
    SimpleDesk *desk = SimpleDesk::instance();
    if (fixture == NULL || desk == NULL)
        return;

    const int channel = channelIndexForRole(fixture, role);
    if (channel < 0)
        return;

    desk->setTutorialChannelInputMode(fixture->id(), quint32(channel),
                                      sliderEnabled, inputEnabled, presetEnabled);
    m_lockedChannel = desk->channelControl(fixture->id(), quint32(channel));
    m_lockedSliderEnabled = sliderEnabled;
    m_lockedInputEnabled = inputEnabled;
    m_lockedPresetEnabled = presetEnabled;
}

QWidget *TutorialManager::targetForFixtureConsole(FixtureKind kind)
{
    Fixture *fixture = trackedFixture(kind);
    SimpleDesk *desk = SimpleDesk::instance();
    if (fixture == NULL || desk == NULL)
        return NULL;

    if (desk->isGroupedView() == true)
    {
        FixtureConsole *console = desk->fixtureConsoleWidget(fixture->id());
        if (console != NULL)
            return console;
    }

    return desk;
}

QWidget *TutorialManager::targetForFixtureSlider(FixtureKind kind)
{
    Fixture *fixture = trackedFixture(kind);
    SimpleDesk *desk = SimpleDesk::instance();
    if (fixture == NULL || desk == NULL)
        return NULL;

    const int channel = TutorialUtils::intensityChannel(fixture);
    if (channel < 0)
        return NULL;
    return desk->channelSliderWidget(fixture->id(), quint32(channel));
}

QWidget *TutorialManager::targetForFixtureValueInput(FixtureKind kind)
{
    Fixture *fixture = trackedFixture(kind);
    SimpleDesk *desk = SimpleDesk::instance();
    if (fixture == NULL || desk == NULL)
        return NULL;

    const int channel = TutorialUtils::intensityChannel(fixture);
    if (channel < 0)
        return NULL;
    return desk->channelValueInputWidget(fixture->id(), quint32(channel));
}

QWidget *TutorialManager::targetForFixtureRoleSlider(FixtureKind kind, const QString &role)
{
    Fixture *fixture = trackedFixture(kind);
    SimpleDesk *desk = SimpleDesk::instance();
    if (fixture == NULL || desk == NULL)
        return NULL;

    const int channel = channelIndexForRole(fixture, role);
    if (channel < 0)
        return NULL;
    return desk->channelSliderWidget(fixture->id(), quint32(channel));
}

QWidget *TutorialManager::targetForFixtureRolePreset(FixtureKind kind, const QString &role)
{
    Fixture *fixture = trackedFixture(kind);
    SimpleDesk *desk = SimpleDesk::instance();
    if (fixture == NULL || desk == NULL)
        return NULL;

    const int channel = channelIndexForRole(fixture, role);
    if (channel < 0)
        return NULL;
    return desk->channelPresetWidget(fixture->id(), quint32(channel));
}

QWidget *TutorialManager::targetForFixtureChannel(FixtureKind kind, bool reset)
{
    Fixture *fixture = trackedFixture(kind);
    SimpleDesk *desk = SimpleDesk::instance();
    if (fixture == NULL || desk == NULL)
        return NULL;

    int channel = channelIndexForRole(fixture, "intensity");
    if (channel < 0)
        return desk;

    if (desk->isGroupedView() == true)
    {
        return reset == true
            ? desk->channelResetButtonWidget(fixture->id(), quint32(channel))
            : desk->channelWidget(fixture->id(), quint32(channel));
    }

    const uint address = fixture->universeAddress() + quint32(channel);
    desk->ensureAddressVisible(address);
    return reset == true ? desk->addressResetButtonWidget(address)
                         : desk->addressChannelWidget(address);
}

/* ------------------------------------------------------------------ */
/* 3D panel                                                           */
/* ------------------------------------------------------------------ */

void TutorialManager::show3DPanel(bool show)
{
    if (m_3dPanel == NULL)
        return;

    if (show == false)
    {
        m_3dPanel->hide();
        return;
    }

    if (m_app == NULL)
        return;

    const int width = qMin(780, qMax(520, m_app->width() - 160));
    const int height = qMin(540, qMax(360, m_app->height() - 180));
    const QRect appFrame = m_app->frameGeometry();
    m_3dPanel->resize(width, height);
    m_3dPanel->move(qMax(appFrame.left() + 20, appFrame.right() - width - 40),
                    appFrame.top() + 90);
    m_3dPanel->show();
    m_3dPanel->raise();
}

/* ------------------------------------------------------------------ */
/* Slots                                                              */
/* ------------------------------------------------------------------ */

void TutorialManager::slotPoll()
{
    if (m_active == false)
        return;

    evaluateStep();
}

void TutorialManager::slotFixtureAdded(quint32 id)
{
    if (m_doc == NULL || id == Fixture::invalidId())
        return;

    Fixture *fixture = m_doc->fixture(id);
    if (fixture == NULL)
        return;

    FixtureKind fixtureKind = FixtureKind::Dimmer;
    bool tutorialFixture = false;
    for (FixtureKind kind : { FixtureKind::Dimmer, FixtureKind::LED, FixtureKind::MovingHead })
    {
        if (TutorialUtils::fixtureMatchesKind(fixture, kind) == true)
        {
            tutorialFixture = true;
            fixtureKind = kind;
            break;
        }
    }

    /* While the user is adding a fixture for a tutorial task, reject devices
     * that do not match the label (kind, name, channels and address). The
     * device is removed again so an invalid lamp never becomes part of the
     * show. */
    Step *step = currentStep();
    if (m_active == true && step != NULL && step->validator == Validator::FixtureAdded)
    {
        const bool kindOk = tutorialFixture == true && fixtureKind == m_expectedKind;
        const bool nameOk = fixture->name().compare(m_expectedSlotName, Qt::CaseInsensitive) == 0;
        const bool channelsOk = int(fixture->channels()) == m_expectedChannels;
        const bool addressOk = fixture->address() == m_expectedAddress;

        if (kindOk == false || nameOk == false || channelsOk == false || addressOk == false)
        {
            QStringList problems;
            if (kindOk == false)
            {
                problems << ui(
                    QStringLiteral("Fixture type: wrong device for this task. Expected “%1”.")
                        .arg(m_expectedSlotName),
                    QStringLiteral("Gerätetyp: falsches Gerät für diese Aufgabe. Erwartet „%1“.")
                        .arg(m_expectedSlotName));
            }
            else
            {
                if (nameOk == false)
                    problems << ui(QStringLiteral("Name: “%1” — expected “%2”.")
                                      .arg(fixture->name(), m_expectedSlotName),
                                  QStringLiteral("Name: „%1“ — erwartet „%2“.")
                                      .arg(fixture->name(), m_expectedSlotName));
                if (channelsOk == false)
                    problems << ui(QStringLiteral("Channels: %1 — expected %2.")
                                      .arg(fixture->channels()).arg(m_expectedChannels),
                                  QStringLiteral("Kanäle: %1 — erwartet %2.")
                                      .arg(fixture->channels()).arg(m_expectedChannels));
                if (addressOk == false)
                    problems << ui(QStringLiteral("Address: %1 — expected %2.")
                                      .arg(QString::number(fixture->address() + 1).rightJustified(3, QChar('0')),
                                           QString::number(m_expectedAddress + 1).rightJustified(3, QChar('0'))),
                                  QStringLiteral("Adresse: %1 — erwartet %2.")
                                      .arg(QString::number(fixture->address() + 1).rightJustified(3, QChar('0')),
                                           QString::number(m_expectedAddress + 1).rightJustified(3, QChar('0'))));
            }

            m_invalidFixtureMessage = ui(
                QStringLiteral("The fixture was removed because it does not match the label:\n"),
                QStringLiteral("Das Gerät wurde entfernt, weil es nicht zum Label passt:\n"))
                + problems.join(QStringLiteral("\n"));

            if (m_shell != NULL)
                m_shell->showToast(m_invalidFixtureMessage, true);

            const QString popupMessage = m_invalidFixtureMessage;
            QTimer::singleShot(0, this, [this, id, popupMessage]()
            {
                if (m_doc != NULL && m_doc->fixture(id) != NULL)
                {
                    m_suppressDeletionWarning = true;
                    m_doc->deleteFixture(id);
                    m_suppressDeletionWarning = false;
                }
                if (FixtureManager::instance() != NULL)
                    FixtureManager::instance()->updateView();
                updateOverlay(true);

                if (m_app != NULL)
                {
                    QMessageBox box(m_app);
                    box.setWindowTitle(ui(QStringLiteral("Wrong fixture"),
                                          QStringLiteral("Falsches Gerät")));
                    box.setIcon(QMessageBox::Warning);
                    box.setText(ui(QStringLiteral("This fixture does not match the tutorial task."),
                                   QStringLiteral("Dieses Gerät passt nicht zur Tutorial-Aufgabe.")));
                    box.setInformativeText(popupMessage + QStringLiteral("\n\n")
                        + ui(QStringLiteral("Please try again."),
                             QStringLiteral("Bitte versuche es erneut.")));
                    box.setStandardButtons(QMessageBox::Ok);
                    if (box.button(QMessageBox::Ok) != NULL)
                        box.button(QMessageBox::Ok)->setText(
                            ui(QStringLiteral("Try again"), QStringLiteral("Erneut versuchen")));
                    box.exec();
                }
            });

            return;
        }

        m_invalidFixtureMessage.clear();
    }

    if (tutorialFixture == false)
        return;

    const quint32 tracked = m_tutorialFixtures.value(fixtureKind, Fixture::invalidId());
    if (tracked == Fixture::invalidId())
        m_tutorialFixtures.insert(fixtureKind, id);

    /* Place new tutorial lamps on the stage automatically. This is what makes
     * the 3D popout useful before the user learns to configure 3D himself. */
    MonitorProperties *props = m_doc->monitorProperties();
    if (props != NULL && props->containsFixture(id) == false)
        placeFixture(fixture);

    trackFixture(id);

    FixtureManager *fixtureManager = FixtureManager::instance();
    if (fixtureManager != NULL)
    {
        fixtureManager->updateView();
        fixtureManager->selectFixture(id);
    }

    if (m_active == true)
        updateOverlay(true);
}

void TutorialManager::slotFixtureRemoved(quint32 id)
{
    Q_UNUSED(id)

    for (auto it = m_tutorialFixtures.begin(); it != m_tutorialFixtures.end(); ++it)
    {
        if (it.value() == id)
        {
            it.value() = Fixture::invalidId();

            /* Fall back to another fixture of the same family, if any. */
            for (Fixture *fixture : m_doc->fixtures())
            {
                if (TutorialUtils::fixtureMatchesKind(fixture, it.key()) == true)
                {
                    it.value() = fixture->id();
                    break;
                }
            }
        }
    }

    if (m_active == true)
        updateOverlay(true);
}

void TutorialManager::slotModeChanged(int mode)
{
    Q_UNUSED(mode)
    if (m_active == false || m_doc == NULL)
        return;

    Step *step = currentStep();
    if (step != NULL && step->validator == Validator::ModeOperateThenDesign
        && m_doc->mode() == Doc::Operate)
        m_operateVisited = true;

    updateOverlay();
}

void TutorialManager::slotProjectSaved(const QString &fileName, bool saveAs)
{
    Q_UNUSED(fileName)
    if (m_active == false || saveAs == true)
        return;

    m_projectSaved = true;
    updateOverlay();
}

void TutorialManager::slotCameraMoved()
{
    m_cameraMoved = true;
    if (m_active == true)
        updateOverlay();
}

void TutorialManager::slotNextRequested()
{
    Step *step = currentStep();
    if (step == NULL)
        return;

    if (step->completion == true)
    {
        finishChapter(false);
        return;
    }

    if (validatorSatisfied() == false && step->validator != Validator::None
        && m_revisit == false)
        return;

    advanceStep();
}

void TutorialManager::slotBackRequested()
{
    if (m_active == false || m_stepIndex <= 0)
        return;

    m_stepIndex--;
    m_revisit = true;

    TutorialChapterProgress cp = m_progress.chapter(currentChapterId());
    cp.currentStep = m_stepIndex;
    m_progress.setChapter(currentChapterId(), cp);
    m_progress.setLastPosition(currentChapterId(), m_stepIndex);
    m_progress.save();

    enterStep();
}

void TutorialManager::slotSkipRequested()
{
    Step *step = currentStep();
    if (step == NULL || step->skippable == false || step->completion == true)
        return;

    markCurrentStepCompleted();

    Tutorial::Chapter &chapter = m_chapters[m_chapterIndex];
    if (m_stepIndex + 1 >= chapter.steps.count())
    {
        finishChapter(false);
        return;
    }

    m_stepIndex++;
    m_revisit = false;
    enterStep();
}

void TutorialManager::slotActionRequested()
{
    Step *step = currentStep();
    if (step == NULL)
        return;

    if (step->action == EnterAction::AddExampleFixtures)
        addExampleFixtures();

    updateOverlay(true);
}

void TutorialManager::slotCloseRequested()
{
    pauseTutorial();
}

void TutorialManager::slotResetProgress()
{
    m_progress.resetAll();
    m_progress.save();
    QFile::remove(m_workspacePath);
    emit progressChanged();
}
