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
#include <QSignalBlocker>
#include <QDebug>
#include <QRandomGenerator>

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
#include "addfixture.h"
#include "functionmanager.h"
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
#include "qlcfixturemode.h"
#include "qlcchannel.h"
#include "scene.h"
#include "scenevalue.h"
#include "function.h"
#include "virtualconsole.h"
#include "vcbutton.h"
#include "vcframe.h"
#include "mastertimer.h"
#include "inputoutputmap.h"
#include "sceneeditor.h"
#include "appicons.h"

using namespace Tutorial;
using namespace TutorialUtils;

#define TUTORIAL_POLL_INTERVAL 120

static TutorialManager *s_instance = NULL;

TutorialManager *TutorialManager::instance()
{
    return s_instance;
}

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
    , m_operateWarning(false)
    , m_projectSaved(false)
    , m_cameraMoved(false)
    , m_manualActionDone(false)
    , m_fixtureDeletionWarned(false)
    , m_deletionBlockActive(false)
    , m_suppressDeletionWarning(false)
    , m_repairingState(false)
    , m_playbackActiveSeen(false)
    , m_playbackStoppedSeen(false)
    , m_blackoutOnSeen(false)
    , m_blackoutOffSeen(false)
    , m_stopAllClicked(false)
    , m_anySceneRunningSeen(false)
{
    s_instance = this;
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
            m_runningSceneIds.clear();
        });
        if (m_doc->masterTimer() != NULL)
        {
            connect(m_doc->masterTimer(), &MasterTimer::functionStarted,
                    this, &TutorialManager::slotFunctionStarted);
            connect(m_doc->masterTimer(), &MasterTimer::functionStopped,
                    this, &TutorialManager::slotFunctionStopped);
        }
        if (m_doc->inputOutputMap() != NULL)
        {
            connect(m_doc->inputOutputMap(), &InputOutputMap::blackoutChanged,
                    this, &TutorialManager::slotBlackoutChanged);
        }
    }

    if (m_doc != NULL)
    {
        m_doc->setFixtureDeletionGuard([this](quint32 id)
        {
            return fixtureDeletionAllowed(id);
        });
    }

    if (SimpleDesk::instance() != NULL)
    {
        connect(SimpleDesk::instance(), &SimpleDesk::controlAttemptedWithoutOperate,
                this, &TutorialManager::slotControlAttemptedWithoutOperate);
    }

    if (m_app != NULL)
        connect(m_app, &App::projectSaved, this, &TutorialManager::slotProjectSaved);
}

TutorialManager::~TutorialManager()
{
    if (s_instance == this)
        s_instance = NULL;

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
/* Chapter 2 helpers: scenes, Virtual Console and state repair        */
/* ------------------------------------------------------------------ */

QList<Fixture *> TutorialManager::fixturesOfKind(FixtureKind kind) const
{
    QList<Fixture *> result;
    if (m_doc == NULL)
        return result;

    for (Fixture *fixture : m_doc->fixtures())
    {
        if (TutorialUtils::fixtureMatchesKind(fixture, kind) == true)
            result << fixture;
    }
    return result;
}

QList<Fixture *> TutorialManager::slotFixtures(FixtureKind kind) const
{
    QList<Fixture *> result;
    if (m_doc == NULL)
        return result;

    const QStringList names = TutorialUtils::fixtureSlotNames(kind);
    for (const QString &name : names)
    {
        for (Fixture *fixture : m_doc->fixtures())
        {
            if (fixture->name().compare(name, Qt::CaseInsensitive) == 0)
            {
                result << fixture;
                break;
            }
        }
    }
    return result;
}

QList<Fixture *> TutorialManager::leftLeds() const
{
    const QList<Fixture *> leds = slotFixtures(FixtureKind::LED);
    return leds.mid(0, qMin(3, leds.count()));
}

QList<Fixture *> TutorialManager::rightLeds() const
{
    const QList<Fixture *> leds = slotFixtures(FixtureKind::LED);
    return leds.mid(3);
}

QList<Scene *> TutorialManager::scenes() const
{
    QList<Scene *> result;
    if (m_doc == NULL)
        return result;

    for (Function *function : m_doc->functionsByType(Function::SceneType))
    {
        Scene *scene = qobject_cast<Scene *>(function);
        if (scene != NULL)
            result << scene;
    }
    return result;
}

static bool sceneSetsSideOnly(const Scene *scene, const QList<Fixture *> &side,
                              const QList<Fixture *> &otherSide, const QColor &colour)
{
    if (TutorialUtils::sceneHasColour(scene, side, colour) == false)
        return false;

    for (Fixture *fixture : otherSide)
    {
        QColor other;
        if (TutorialUtils::sceneFixtureColour(scene, fixture, other) == true)
        {
            if (other.red() != 0 || other.green() != 0 || other.blue() != 0)
                return false;
        }
        const int intensity = TutorialUtils::intensityChannel(fixture);
        if (intensity >= 0 &&
            TutorialUtils::sceneValue(scene, fixture->id(), intensity) > 0)
            return false;
    }
    return true;
}

Scene *TutorialManager::findScene(const std::function<bool(Scene *)> &predicate) const
{
    if (!predicate)
        return NULL;

    const QList<Scene *> list = scenes();
    for (Scene *scene : list)
    {
        if (predicate(scene) == true)
            return scene;
    }
    return NULL;
}

static bool sceneOnlyAffects(const Scene *scene, const QList<Fixture *> &allowed)
{
    QSet<quint32> ids;
    for (Fixture *fixture : allowed)
        ids.insert(fixture->id());

    for (const SceneValue &value : scene->values())
    {
        if (value.value != 0 && ids.contains(value.fxi) == false)
            return false;
    }
    return true;
}

Scene *TutorialManager::sceneForKey(const QString &key) const
{
    if (key == QStringLiteral("blue"))
    {
        const QList<Fixture *> leds = slotFixtures(FixtureKind::LED);
        return findScene([&leds](Scene *scene) {
            return sceneOnlyAffects(scene, leds)
                && TutorialUtils::sceneHasColour(scene, leds, QColor(0, 0, 255));
        });
    }
    if (key == QStringLiteral("left"))
    {
        return findScene([this](Scene *scene) {
            const QList<Fixture *> side = leftLeds();
            return sceneOnlyAffects(scene, side)
                && sceneSetsSideOnly(scene, side, rightLeds(), QColor(255, 0, 0));
        });
    }
    if (key == QStringLiteral("right"))
    {
        return findScene([this](Scene *scene) {
            const QList<Fixture *> side = rightLeds();
            return sceneOnlyAffects(scene, side)
                && sceneSetsSideOnly(scene, side, leftLeds(), QColor(0, 255, 0));
        });
    }
    if (key == QStringLiteral("dimmers"))
    {
        const QList<Fixture *> dimmers = fixturesOfKind(FixtureKind::Dimmer);
        return findScene([&dimmers](Scene *scene) {
            return TutorialUtils::sceneDimmersOn(scene, dimmers);
        });
    }
    if (key == QStringLiteral("ledmix"))
    {
        const QList<Fixture *> leds = fixturesOfKind(FixtureKind::LED);
        return findScene([&leds](Scene *scene) {
            return TutorialUtils::sceneHasColourVariation(scene, leds);
        });
    }
    if (key == QStringLiteral("heads"))
    {
        const QList<Fixture *> heads = fixturesOfKind(FixtureKind::MovingHead);
        return findScene([&heads](Scene *scene) {
            return TutorialUtils::sceneHasHeadPosition(scene, heads);
        });
    }
    return NULL;
}

Scene *TutorialManager::sceneForStep(const Tutorial::Step *step) const
{
    if (step == NULL)
        return NULL;
    const QString key = step->params.value("scene").toString();
    if (key.isEmpty() == false)
        return sceneForKey(key);
    return NULL;
}

QStringList TutorialManager::sceneKeysForStep(const Tutorial::Step *step) const
{
    QStringList keys;
    if (step == NULL)
        return keys;
    const QString raw = step->params.value("scenes").toString();
    for (const QString &part : raw.split(QLatin1Char(','), Qt::SkipEmptyParts))
        keys << part.trimmed();
    return keys;
}

static void setSceneColour(Scene *scene, Fixture *fixture, const QColor &colour)
{
    if (scene == NULL || fixture == NULL)
        return;

    const QStringList roles = QStringList() << QStringLiteral("red")
                                            << QStringLiteral("green")
                                            << QStringLiteral("blue")
                                            << QStringLiteral("white")
                                            << QStringLiteral("amber")
                                            << QStringLiteral("uv");
    const int values[] = { colour.red(), colour.green(), colour.blue(), 0, 0, 0 };
    for (int i = 0; i < roles.count(); ++i)
    {
        const int channel = TutorialUtils::colourChannel(fixture, roles.at(i));
        if (channel >= 0)
            scene->setValue(fixture->id(), quint32(channel), uchar(values[i]));
    }

    const int intensity = TutorialUtils::intensityChannel(fixture);
    if (intensity >= 0)
        scene->setValue(fixture->id(), quint32(intensity), uchar(255));
}

Scene *TutorialManager::createSceneForKey(const QString &key, bool *changed)
{
    if (m_doc == NULL)
        return NULL;

    Scene *scene = new Scene(m_doc);
    QString name;
    if (key == QStringLiteral("blue"))
    {
        name = ui(QStringLiteral("All LEDs Blue"), QStringLiteral("Alle LEDs Blau"));
        for (Fixture *fixture : slotFixtures(FixtureKind::LED))
            setSceneColour(scene, fixture, QColor(0, 0, 255));
    }
    else if (key == QStringLiteral("left"))
    {
        name = ui(QStringLiteral("Left LEDs Red"), QStringLiteral("Linke LEDs Rot"));
        for (Fixture *fixture : leftLeds())
            setSceneColour(scene, fixture, QColor(255, 0, 0));
    }
    else if (key == QStringLiteral("right"))
    {
        name = ui(QStringLiteral("Right LEDs Green"), QStringLiteral("Rechte LEDs Grün"));
        for (Fixture *fixture : rightLeds())
            setSceneColour(scene, fixture, QColor(0, 255, 0));
    }
    else if (key == QStringLiteral("dimmers"))
    {
        name = ui(QStringLiteral("All Dimmers On"), QStringLiteral("Alle Dimmer an"));
        for (Fixture *fixture : fixturesOfKind(FixtureKind::Dimmer))
        {
            const int channel = TutorialUtils::intensityChannel(fixture);
            if (channel >= 0)
                scene->setValue(fixture->id(), quint32(channel), uchar(255));
        }
    }
    else if (key == QStringLiteral("ledmix"))
    {
        name = ui(QStringLiteral("LED Colour Mix"), QStringLiteral("LED Farbmix"));
        const QList<Fixture *> leds = fixturesOfKind(FixtureKind::LED);
        for (int i = 0; i < leds.count(); ++i)
            setSceneColour(scene, leds.at(i), (i % 2 == 0) ? QColor(255, 0, 0)
                                                           : QColor(0, 0, 255));
    }
    else if (key == QStringLiteral("heads"))
    {
        name = ui(QStringLiteral("Moving Head Position"), QStringLiteral("Moving-Head-Position"));
        for (Fixture *fixture : fixturesOfKind(FixtureKind::MovingHead))
        {
            const QPair<int, int> channels = TutorialUtils::panTiltChannels(fixture);
            if (channels.first >= 0)
                scene->setValue(fixture->id(), quint32(channels.first), uchar(96));
            if (channels.second >= 0)
                scene->setValue(fixture->id(), quint32(channels.second), uchar(160));
        }
    }
    else
    {
        delete scene;
        return NULL;
    }

    scene->setName(name);
    if (m_doc->addFunction(scene) == false)
    {
        delete scene;
        return NULL;
    }

    if (changed != NULL)
        *changed = true;
    return scene;
}

VCButton *TutorialManager::findButtonForFunction(quint32 functionId) const
{
    VirtualConsole *vc = VirtualConsole::instance();
    if (vc == NULL || vc->contents() == NULL || functionId == Function::invalidId())
        return NULL;

    for (VCButton *button : vc->contents()->findChildren<VCButton *>())
    {
        if (button->function() == functionId && button->action() == VCButton::Toggle)
            return button;
    }
    return NULL;
}

VCButton *TutorialManager::findControlButton(int action) const
{
    VirtualConsole *vc = VirtualConsole::instance();
    if (vc == NULL || vc->contents() == NULL)
        return NULL;

    for (VCButton *button : vc->contents()->findChildren<VCButton *>())
    {
        if (int(button->action()) == action)
            return button;
    }
    return NULL;
}

static QPoint nextButtonPosition(VirtualConsole *vc, VCButton *ignore)
{
    QPoint pos(20, 20);
    if (vc == NULL || vc->contents() == NULL)
        return pos;

    int count = 0;
    for (VCButton *button : vc->contents()->findChildren<VCButton *>())
    {
        if (button != ignore)
            count++;
    }

    /* Leave enough room for a readable caption and avoid stacking new
     * tutorial buttons on top of each other. */
    pos.setX(20 + (count % 7) * 150);
    pos.setY(20 + (count / 7) * 70);
    return pos;
}

VCButton *TutorialManager::createButtonForFunction(quint32 functionId,
                                                   const QString &caption,
                                                   bool *changed)
{
    VirtualConsole *vc = VirtualConsole::instance();
    if (vc == NULL || vc->contents() == NULL || functionId == Function::invalidId())
        return NULL;

    VCButton *button = new VCButton(vc->contents(), m_doc);
    vc->setupWidget(button, vc->contents());
    button->setFunction(functionId);
    button->setCaption(caption);
    button->resize(QSize(140, 56));
    button->move(nextButtonPosition(vc, button));
    button->show();

    if (changed != NULL)
        *changed = true;
    return button;
}

VCButton *TutorialManager::createControlButton(int action, const QString &caption,
                                                bool *changed)
{
    VirtualConsole *vc = VirtualConsole::instance();
    if (vc == NULL || vc->contents() == NULL)
        return NULL;

    VCButton *button = new VCButton(vc->contents(), m_doc);
    vc->setupWidget(button, vc->contents());
    button->setAction(VCButton::Action(action));
    button->setCaption(caption);
    button->resize(QSize(140, 56));
    button->move(nextButtonPosition(vc, button));
    button->show();

    if (changed != NULL)
        *changed = true;
    return button;
}

void TutorialManager::watchVirtualConsoleButtons()
{
    VirtualConsole *vc = VirtualConsole::instance();
    if (vc == NULL || vc->contents() == NULL)
        return;

    for (VCButton *button : vc->contents()->findChildren<VCButton *>())
    {
        if (m_watchedButtons.contains(button))
            continue;
        m_watchedButtons.insert(button);
        connect(button, &QObject::destroyed, this, [this, button]()
        {
            m_watchedButtons.remove(button);
        });
        connect(button, &VCButton::triggered, this, [this, button]()
        {
            if (m_active == false)
                return;

            Step *step = currentStep();
            if (step == NULL)
                return;

            if (button->action() == VCButton::StopAll &&
                (step->validator == Validator::VCControlTested ||
                 step->validator == Validator::ComboPlayback))
            {
                m_stopAllClicked = true;
            }
            updateOverlay();
        });
    }
}

void TutorialManager::ensureKindCount(FixtureKind kind, int count, bool *changed)
{
    if (m_doc == NULL || count <= 0)
        return;

    normalizeTutorialFixtures();
    int existing = countFixtures(kind);
    if (existing >= count)
        return;

    const QStringList names = TutorialUtils::fixtureSlotNames(kind);
    for (int i = existing; i < count && i < names.count(); ++i)
    {
        QString error;
        Fixture *fixture = TutorialFixtureFactory::addFixture(
                    m_doc, kind, names.at(i), &error);
        if (fixture != NULL)
        {
            placeFixture(fixture);
            if (changed != NULL)
                *changed = true;
        }
    }
}

void TutorialManager::ensureComboFixtures(bool *changed)
{
    if (m_doc == NULL)
        return;

    struct ComboKind { FixtureKind kind; const char *label; int count; };
    const ComboKind kinds[] = {
        { FixtureKind::Dimmer, "Dimmer", 2 },
        { FixtureKind::LED, "LED", 2 },
        { FixtureKind::MovingHead, "Head", 2 }
    };

    for (const ComboKind &combo : kinds)
    {
        int existing = 0;
        for (Fixture *fixture : fixturesOfKind(combo.kind))
        {
            if (fixture->name().startsWith(QStringLiteral("Combo "), Qt::CaseInsensitive))
                existing++;
        }

        while (existing < combo.count)
        {
            QString name;
            do
            {
                name = QStringLiteral("Combo %1 %2")
                        .arg(QString::fromLatin1(combo.label))
                        .arg(QRandomGenerator::global()->bounded(1000, 9999));
            } while (slotNameUsed(name) == true);

            QString error;
            Fixture *fixture = TutorialFixtureFactory::addFixture(
                        m_doc, combo.kind, name, &error);
            if (fixture == NULL)
                break;
            existing++;
            if (changed != NULL)
                *changed = true;
        }
    }

    layoutCombinationFixtures();
}

void TutorialManager::layoutCombinationFixtures()
{
    if (m_doc == NULL)
        return;

    MonitorProperties *props = m_doc->monitorProperties();
    if (props == NULL)
        return;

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

    int dimmerIndex = 0;
    int ledIndex = 0;
    int headIndex = 0;
    const double frontTrussY = stageDepth - 0.15;

    for (Fixture *fixture : m_doc->fixtures())
    {
        if (fixture->name().startsWith(QStringLiteral("Combo "), Qt::CaseInsensitive) == false)
            continue;

        double worldX = stageWidth * 0.5;
        double worldY = frontTrussY;
        double yaw = 180.0;
        double pitch = -45.0;
        double height = 3.55;

        if (TutorialUtils::fixtureMatchesKind(fixture, FixtureKind::LED) == true)
        {
            worldX = stageWidth * (0.3 + 0.1 * ledIndex);
            worldY = stageDepth * 0.5;
            yaw = 270.0;
            pitch = -90.0;
            ledIndex++;
        }
        else if (TutorialUtils::fixtureMatchesKind(fixture, FixtureKind::MovingHead) == true)
        {
            worldX = stageWidth * (0.3 + 0.1 * headIndex);
            worldY = frontTrussY;
            yaw = 180.0;
            pitch = 0.0;
            headIndex++;
        }
        else
        {
            worldX = stageWidth * (0.3 + 0.1 * dimmerIndex);
            worldY = frontTrussY;
            dimmerIndex++;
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
        if (Preview3D::instance() != NULL)
            applyTransform(Preview3D::instance()->fixtureScene());
        if (m_3dPanel != NULL)
            applyTransform(m_3dPanel->fixtureScene());
    }
}

bool TutorialManager::addCombinationFixtures()
{
    bool changed = false;
    m_repairingState = true;
    ensureComboFixtures(&changed);
    m_repairingState = false;

    m_manualActionDone = changed;
    if (changed == false && m_shell != NULL)
    {
        m_shell->showToast(ui(QStringLiteral("The combination lamps are already present."),
                              QStringLiteral("Die Kombinationslampen sind bereits vorhanden.")));
    }

    if (changed == true)
    {
        normalizeTutorialFixtures();
        captureFixtureNames();
        saveTutorialWorkspace(true);
        saveProgress();
    }
    updateOverlay(true);
    return changed;
}

void TutorialManager::ensureTutorialState()
{
    if (m_active == false || m_doc == NULL || m_repairingState == true)
        return;

    m_repairingState = true;
    bool changed = false;

    const TutorialChapterProgress chapter1 = m_progress.chapter(QStringLiteral("chapter1"));
    const TutorialChapterProgress chapter2 = m_progress.chapter(QStringLiteral("chapter2"));
    const QString currentId = currentChapterId();

    if (currentId == QStringLiteral("chapter2"))
    {
        /* Chapter 2 assumes the complete chapter 1 stage. Restore it on a
         * different computer or after an accidental deletion. */
        ensureKindCount(FixtureKind::Dimmer, 3, &changed);
        ensureKindCount(FixtureKind::LED, 6, &changed);
        ensureKindCount(FixtureKind::MovingHead, 2, &changed);
    }
    else if (currentId == QStringLiteral("chapter1"))
    {
        if (chapter1.completedSteps.contains(QStringLiteral("add-dimmer")))
            ensureKindCount(FixtureKind::Dimmer, 1, &changed);
        if (chapter1.completedSteps.contains(QStringLiteral("add-led")))
            ensureKindCount(FixtureKind::LED, 1, &changed);
        if (chapter1.completedSteps.contains(QStringLiteral("add-movinghead")))
            ensureKindCount(FixtureKind::MovingHead, 1, &changed);
        if (chapter1.completedSteps.contains(QStringLiteral("add-more-lamps")))
        {
            ensureKindCount(FixtureKind::Dimmer, 3, &changed);
            ensureKindCount(FixtureKind::LED, 6, &changed);
            ensureKindCount(FixtureKind::MovingHead, 2, &changed);
        }
    }

    if (chapter2.completedSteps.contains(QStringLiteral("combo-add-lamps")))
        ensureComboFixtures(&changed);

    if (currentId == QStringLiteral("chapter2"))
    {
        auto ensureScene = [this, &changed](const QString &key)
        {
            if (sceneForKey(key) == NULL)
                createSceneForKey(key, &changed);
        };
        auto ensureSceneButton = [this, &changed](const QString &sceneKey)
        {
            Scene *scene = sceneForKey(sceneKey);
            if (scene == NULL)
                scene = createSceneForKey(sceneKey, &changed);
            if (scene != NULL && findButtonForFunction(scene->id()) == NULL)
            {
                createButtonForFunction(scene->id(), scene->name(), &changed);
            }
        };

        if (chapter2.completedSteps.contains(QStringLiteral("scene-blue")))
            ensureScene(QStringLiteral("blue"));
        if (chapter2.completedSteps.contains(QStringLiteral("scene-left-red")))
            ensureScene(QStringLiteral("left"));
        if (chapter2.completedSteps.contains(QStringLiteral("scene-right-green")))
            ensureScene(QStringLiteral("right"));
        if (chapter2.completedSteps.contains(QStringLiteral("vc-blue-button")))
            ensureSceneButton(QStringLiteral("blue"));
        if (chapter2.completedSteps.contains(QStringLiteral("vc-side-buttons")))
        {
            ensureSceneButton(QStringLiteral("left"));
            ensureSceneButton(QStringLiteral("right"));
        }
        if (chapter2.completedSteps.contains(QStringLiteral("vc-special-buttons")))
        {
            if (findControlButton(int(VCButton::Blackout)) == NULL)
                createControlButton(int(VCButton::Blackout), ui(QStringLiteral("Blackout"), QStringLiteral("Blackout")), &changed);
            if (findControlButton(int(VCButton::StopAll)) == NULL)
                createControlButton(int(VCButton::StopAll), ui(QStringLiteral("Stop All"), QStringLiteral("Alle stoppen")), &changed);
        }
        if (chapter2.completedSteps.contains(QStringLiteral("combo-dimmer-scene")))
            ensureScene(QStringLiteral("dimmers"));
        if (chapter2.completedSteps.contains(QStringLiteral("combo-led-scene")))
            ensureScene(QStringLiteral("ledmix"));
        if (chapter2.completedSteps.contains(QStringLiteral("combo-head-scene")))
            ensureScene(QStringLiteral("heads"));
        if (chapter2.completedSteps.contains(QStringLiteral("combo-buttons")))
        {
            ensureSceneButton(QStringLiteral("dimmers"));
            ensureSceneButton(QStringLiteral("ledmix"));
            ensureSceneButton(QStringLiteral("heads"));
        }
    }

    watchVirtualConsoleButtons();
    m_repairingState = false;

    if (changed == true)
    {
        normalizeTutorialFixtures();
        captureFixtureNames();
        layoutTutorialFixtures();
        layoutCombinationFixtures();
        saveTutorialWorkspace(true);
    }
}

void TutorialManager::updatePlaybackSamples()
{
    Step *step = currentStep();
    if (step == NULL)
        return;

    const QStringList keys = sceneKeysForStep(step);
    QSet<quint32> required;
    for (const QString &key : keys)
    {
        Scene *scene = sceneForKey(key);
        if (scene != NULL)
            required.insert(scene->id());
    }

    if (required.isEmpty() == false)
    {
        bool allRunning = true;
        for (quint32 id : required)
        {
            if (m_runningSceneIds.contains(id) == false)
            {
                allRunning = false;
                break;
            }
        }

        if (allRunning == true)
        {
            m_playbackActiveSeen = true;
            m_anySceneRunningSeen = true;
        }
        else if (m_playbackActiveSeen == true)
        {
            bool anyRunning = false;
            for (quint32 id : required)
            {
                if (m_runningSceneIds.contains(id) == true)
                {
                    anyRunning = true;
                    break;
                }
            }
            if (anyRunning == false)
                m_playbackStoppedSeen = true;
        }
    }
    else if (m_runningSceneIds.isEmpty() == false)
    {
        m_anySceneRunningSeen = true;
    }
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
        card.currentStep = qBound(0, cp.currentStep, qMax(0, chapter.steps.count() - 1));
        for (int stepIndex = 0; stepIndex < chapter.steps.count(); ++stepIndex)
        {
            const Tutorial::Step &step = chapter.steps.at(stepIndex);
            TutorialStartStep entry;
            entry.index = stepIndex;
            entry.title = TutorialContent::text(step.title);
            entry.completed = cp.isStepCompleted(step.id);
            card.steps << entry;
        }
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
    int selectedStep = -1;
    bool reset = false;

    connect(m_startDialog, &TutorialStartDialog::startRequested,
            this, [&selected, &restart, &selectedStep](const QString &id,
                                                       bool resetChapter,
                                                       int stepIndex)
    {
        selected = id;
        restart = resetChapter;
        selectedStep = stepIndex;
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
        startChapter(selected, restart, selectedStep);
}

bool TutorialManager::startChapter(const QString &chapterId, bool restart, int stepIndex)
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
    if (stepIndex >= 0)
        m_stepIndex = qBound(0, stepIndex, qMax(0, chapter.steps.count() - 1));
    /* Starting at a later step means the previous steps are considered done.
     * Their saved artifacts are restored below, which is what makes it
     * possible to continue a tutorial on a different computer. */
    TutorialChapterProgress effective = m_progress.chapter(chapterId);
    for (int i = 0; i < m_stepIndex && i < chapter.steps.count(); ++i)
        effective.markStepCompleted(chapter.steps.at(i).id);
    effective.currentStep = m_stepIndex;
    m_progress.setChapter(chapterId, effective);
    m_progress.setLastPosition(chapterId, m_stepIndex);
    m_progress.save();
    m_revisit = (m_stepIndex < chapter.steps.count()
                 && effective.isStepCompleted(chapter.steps.at(m_stepIndex).id));

    m_operateVisited = false;
    m_operateWarning = false;
    m_projectSaved = false;
    m_cameraMoved = false;
    m_manualActionDone = false;
    m_ledColourStates.clear();
    m_movingHeadStates.clear();
    m_playbackActiveSeen = false;
    m_playbackStoppedSeen = false;
    m_blackoutOnSeen = false;
    m_blackoutOffSeen = false;
    m_stopAllClicked = false;
    m_anySceneRunningSeen = false;
    m_overlayShownForStep = false;
    m_overlayStatus.clear();
    m_overlayTargets.clear();
    m_fixtureBaseline.clear();
    m_tutorialFixtures.clear();
    m_fixtureNames.clear();

    if (m_3dPanel != NULL)
        m_3dPanel->setCameraExplored(false);

    ensureTutorialState();
    normalizeTutorialFixtures();
    captureFixtureNames();
    layoutTutorialFixtures();
    layoutCombinationFixtures();
    watchVirtualConsoleButtons();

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

    if (m_stepIndex < chapter.steps.count())
    {
        const Validator current = chapter.steps.at(m_stepIndex).validator;
        if (current == Validator::VCPlayback ||
            current == Validator::VCControlTested ||
            current == Validator::ComboPlayback)
            restoredMode = Doc::Operate;
        else if (current == Validator::SceneLedsBlue ||
                 current == Validator::SceneSideColour ||
                 current == Validator::SceneDimmersOn ||
                 current == Validator::SceneLedVariation ||
                 current == Validator::SceneHeadPosition ||
                 current == Validator::VCButtonForScene ||
                 current == Validator::VCControlButtons ||
                 current == Validator::ComboFixturesAdded ||
                 current == Validator::ComboSceneButtons)
            restoredMode = Doc::Design;
    }

    if (m_doc != NULL)
        m_doc->setMode(restoredMode);

    saveTutorialWorkspace(true);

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
    m_operateWarning = false;

    m_playbackActiveSeen = false;
    m_playbackStoppedSeen = false;
    m_blackoutOnSeen = false;
    m_blackoutOffSeen = false;
    m_stopAllClicked = false;
    m_anySceneRunningSeen = false;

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
        else if (id == QStringLiteral("chapter1"))
            m_shell->showToast(ui(QStringLiteral("Chapter 1 complete — well done! Chapter 2 is waiting for you."),
                                   QStringLiteral("Kapitel 1 geschafft — super! Kapitel 2 wartet auf dich.")));
        else if (id == QStringLiteral("chapter2"))
            m_shell->showToast(ui(QStringLiteral("Chapter 2 complete — excellent! Chapter 3 is waiting for you."),
                                   QStringLiteral("Kapitel 2 geschafft — ausgezeichnet! Kapitel 3 wartet auf dich.")));
        else
            m_shell->showToast(ui(QStringLiteral("Chapter complete — well done!"),
                                   QStringLiteral("Kapitel geschafft — super!")));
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

    /* Never let an accidental deletion damage a running tutorial. The
     * manager repairs scenes and buttons, but removing a fixture would also
     * remove its stored scene values and its 3D placement. */
    if (m_deletionBlockActive == true)
        return false;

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
                ? QStringLiteral("QLC+ hat das Löschen gestoppt. Das Gerät gehört zur Tutorial-Bühne und wird für die Aufgaben benötigt. Das Tutorial kann fehlende Geräte wiederherstellen, aber Deine Szenen und Positionen würden dadurch durcheinander geraten.")
                : QStringLiteral("QLC+ stopped the deletion. This fixture belongs to the tutorial stage and is needed for the tasks. The tutorial can restore missing fixtures, but your scenes and positions would get mixed up."))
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
        if (m_doc == NULL || m_doc->mode() != Doc::Operate)
            return false;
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
        if (m_doc == NULL || m_doc->mode() != Doc::Operate)
            return false;
        Fixture *led = trackedFixture(FixtureKind::LED);
        SimpleDesk *desk = SimpleDesk::instance();
        return led != NULL && desk != NULL
            && ledDimmerIsOn(led, desk) == true
            && m_ledColourStates.count() >= step->params.value("count", 3).toInt();
    }

    case Validator::MovingHeadMoves:
        if (m_doc == NULL || m_doc->mode() != Doc::Operate)
            return false;
        return m_movingHeadStates.count() >= step->params.value("count", 3).toInt();

    case Validator::AllChannelsReset:
        if (m_doc == NULL || m_doc->mode() != Doc::Operate)
            return false;
        return allTrackedChannelsReset();

    case Validator::FixtureCount:
        return m_doc != NULL && m_doc->fixtures().count() >= step->params.value("count", 1).toInt();

    case Validator::CameraMoved:
        return m_cameraMoved;

    case Validator::ProjectSaved:
        return m_projectSaved;

    case Validator::ManualAction:
        return m_manualActionDone;

    case Validator::SceneLedsBlue:
        return sceneForKey(QStringLiteral("blue")) != NULL;

    case Validator::SceneSideColour:
    {
        const QString side = step->params.value("side").toString();
        return sceneForKey(side == QStringLiteral("right")
                           ? QStringLiteral("right") : QStringLiteral("left")) != NULL;
    }

    case Validator::SceneDimmersOn:
        return sceneForKey(QStringLiteral("dimmers")) != NULL;

    case Validator::SceneLedVariation:
        return sceneForKey(QStringLiteral("ledmix")) != NULL;

    case Validator::SceneHeadPosition:
        return sceneForKey(QStringLiteral("heads")) != NULL;

    case Validator::VCButtonForScene:
    {
        const QStringList keys = sceneKeysForStep(step);
        if (keys.isEmpty())
            return false;
        for (const QString &key : keys)
        {
            Scene *scene = sceneForKey(key);
            if (scene == NULL || findButtonForFunction(scene->id()) == NULL)
                return false;
        }
        return true;
    }

    case Validator::VCPlayback:
        return m_playbackActiveSeen && m_playbackStoppedSeen;

    case Validator::VCControlButtons:
        return findControlButton(int(VCButton::Blackout)) != NULL
            && findControlButton(int(VCButton::StopAll)) != NULL;

    case Validator::VCControlTested:
        return m_blackoutOnSeen && m_blackoutOffSeen
            && m_stopAllClicked && m_anySceneRunningSeen;

    case Validator::ComboFixturesAdded:
    {
        int count = 0;
        for (Fixture *fixture : m_doc->fixtures())
        {
            if (fixture->name().startsWith(QStringLiteral("Combo "), Qt::CaseInsensitive))
                count++;
        }
        return count >= 6;
    }

    case Validator::ComboSceneButtons:
    {
        const QStringList keys = QStringList() << QStringLiteral("dimmers")
                                               << QStringLiteral("ledmix")
                                               << QStringLiteral("heads");
        for (const QString &key : keys)
        {
            Scene *scene = sceneForKey(key);
            if (scene == NULL || findButtonForFunction(scene->id()) == NULL)
                return false;
        }
        return true;
    }

    case Validator::ComboPlayback:
        return m_playbackActiveSeen && m_playbackStoppedSeen
            && m_blackoutOnSeen && m_blackoutOffSeen && m_stopAllClicked;

    default:
        return false;
    }
}

void TutorialManager::updateRuntimeSamples()
{
    Step *step = currentStep();
    if (step == NULL)
        return;

    updatePlaybackSamples();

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

void TutorialManager::prepareAddFixtureDialog(AddFixture *dialog)
{
    if (dialog == NULL || m_active == false)
        return;

    Step *step = currentStep();
    if (step == NULL || step->validator != Validator::FixtureAdded
        || step->params.value("kind").toString().isEmpty())
        return;

    const QString brand = TutorialFixtureFactory::definitionManufacturer(m_expectedKind);
    const QString model = TutorialFixtureFactory::definitionModel(m_expectedKind);

    dialog->setTutorialMode(true, ui(
        QStringLiteral("Use the search bar to find the fixture definition. "
                       "The folders in the list are the brands — expand the right brand folder "
                       "to find the model. For this step, look for %1 · %2.").arg(brand, model),
        QStringLiteral("Nutze die Suchleiste, um die Gerätedefinition zu finden. "
                       "Die Ordner in der Liste sind die Marken — klappe den richtigen Marken-Ordner "
                       "auf, um das Modell zu finden. Suche für diesen Schritt nach %1 · %2.")
            .arg(brand, model)));
    dialog->setAcceptValidator([this, dialog]()
    {
        return validateAddFixtureDialog(dialog);
    });
}

QString TutorialManager::validateAddFixtureDialog(AddFixture *dialog) const
{
    if (dialog == NULL)
        return QString();

    const QString expectedBrand = TutorialFixtureFactory::definitionManufacturer(m_expectedKind);
    const QString expectedModel = TutorialFixtureFactory::definitionModel(m_expectedKind);
    const QString expectedMode = TutorialFixtureFactory::definitionModeName(m_expectedKind);

    /* A completely wrong fixture definition is handled the original way:
     * let the dialog close, create the lamp and have slotFixtureAdded remove
     * it again with the "wrong fixture" warning. The inline correction hint
     * is reserved for the right definition with a wrong name/mode/address. */
    if (dialog->selectedManufacturer().compare(expectedBrand, Qt::CaseInsensitive) != 0
        || dialog->selectedModel().compare(expectedModel, Qt::CaseInsensitive) != 0)
        return QString();

    QStringList problems;
    bool modeOk = true;
    if (expectedMode.isEmpty() == false
        && dialog->selectedModeName().compare(expectedMode, Qt::CaseInsensitive) != 0)
    {
        modeOk = false;
        problems << ui(QStringLiteral("Set the mode to “%1”.").arg(expectedMode),
                       QStringLiteral("Stelle den Modus auf „%1“ ein.").arg(expectedMode));
    }

    if (int(dialog->channels()) != m_expectedChannels && (expectedMode.isEmpty() || modeOk))
    {
        problems << ui(QStringLiteral("Set the channel count to %1.").arg(m_expectedChannels),
                       QStringLiteral("Stelle die Kanalanzahl auf %1.").arg(m_expectedChannels));
    }

    if (dialog->address() != m_expectedAddress)
    {
        const QString address = QString::number(m_expectedAddress + 1).rightJustified(3, QChar('0'));
        problems << ui(QStringLiteral("Set the DMX address to %1.").arg(address),
                       QStringLiteral("Stelle die DMX-Adresse auf %1.").arg(address));
    }

    if (dialog->name().compare(m_expectedSlotName, Qt::CaseInsensitive) != 0)
    {
        problems << ui(QStringLiteral("Set the name to “%1” — you can fix it right here "
                                      "without closing the window.").arg(m_expectedSlotName),
                       QStringLiteral("Setze den Namen auf „%1“ — du kannst ihn hier direkt "
                                      "korrigieren, ohne das Fenster zu schließen.").arg(m_expectedSlotName));
    }

    return problems.join(QLatin1Char('\n'));
}

QString TutorialManager::fixtureValidationProblem() const
{
    Fixture *fixture = trackedFixture(m_expectedKind);
    if (fixture == NULL)
        return ui(QStringLiteral("Waiting for the new fixture…"),
                  QStringLiteral("Warte auf das neue Gerät…"));

    if (fixture->name().compare(m_expectedSlotName, Qt::CaseInsensitive) != 0)
        return ui(QStringLiteral("Set the name to “%1”. Select the fixture in the list and open "
                                 "Properties... to rename it.").arg(m_expectedSlotName),
                  QStringLiteral("Setze den Namen auf „%1“. Wähle das Gerät in der Liste aus und öffne "
                                 "Eigenschaften..., um es umzubenennen.").arg(m_expectedSlotName));

    const QString expectedBrand = TutorialFixtureFactory::definitionManufacturer(m_expectedKind);
    const QString expectedModel = TutorialFixtureFactory::definitionModel(m_expectedKind);
    QString actualBrand = expectedBrand;
    QString actualModel = expectedModel;
    if (fixture->fixtureDef() != NULL)
    {
        actualBrand = fixture->fixtureDef()->manufacturer();
        actualModel = fixture->fixtureDef()->model();
    }
    if (actualBrand.compare(expectedBrand, Qt::CaseInsensitive) != 0
        || actualModel.compare(expectedModel, Qt::CaseInsensitive) != 0)
    {
        return ui(QStringLiteral("Use manufacturer “%1” and model “%2”. Select the fixture in the "
                                 "list and open Properties... to change it.")
                      .arg(expectedBrand, expectedModel),
                  QStringLiteral("Wähle den Hersteller „%1“ und das Modell „%2“. Wähle das Gerät in "
                                 "der Liste aus und öffne Eigenschaften..., um es zu ändern.")
                      .arg(expectedBrand, expectedModel));
    }

    const QString expectedMode = TutorialFixtureFactory::definitionModeName(m_expectedKind);
    if (expectedMode.isEmpty() == false && fixture->fixtureMode() != NULL
        && fixture->fixtureMode()->name().compare(expectedMode, Qt::CaseInsensitive) != 0)
    {
        return ui(QStringLiteral("Set the mode to “%1”. Select the fixture in the list and open "
                                 "Properties... to change it.").arg(expectedMode),
                  QStringLiteral("Stelle den Modus auf „%1“ ein. Wähle das Gerät in der Liste aus "
                                 "und öffne Eigenschaften..., um ihn zu ändern.").arg(expectedMode));
    }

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

            data.showFixtureModel = true;
            data.fixtureBrand = TutorialFixtureFactory::definitionManufacturer(m_expectedKind);
            data.fixtureModel = TutorialFixtureFactory::definitionModel(m_expectedKind);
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

                data.showFixtureModel = true;
                if (fixture->fixtureDef() != NULL)
                {
                    data.fixtureBrand = fixture->fixtureDef()->manufacturer();
                    data.fixtureModel = fixture->fixtureDef()->model();
                }
                else
                {
                    data.fixtureBrand = TutorialFixtureFactory::definitionManufacturer(labelKind);
                    data.fixtureModel = TutorialFixtureFactory::definitionModel(labelKind);
                }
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

    if (m_operateWarning == true && data.completion == false)
    {
        data.status = ui(QStringLiteral("Operate mode is not active. Switch to Operate mode to control the lamps."),
                         QStringLiteral("Der Bedienungsmodus ist nicht aktiv. Wechsle in den Bedienungsmodus, "
                                        "um die Lampen zu steuern."));
    }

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

    if (m_doc != NULL && m_doc->mode() != Doc::Operate)
    {
        switch (step->validator)
        {
        case Validator::SimpleDeskAbove:
        case Validator::SimpleDeskChanged:
        case Validator::SimpleDeskEquals:
        case Validator::SimpleDeskReset:
        case Validator::LedColours:
        case Validator::MovingHeadMoves:
        case Validator::AllChannelsReset:
            return ui(QStringLiteral("Operate mode is not active. Switch to Operate mode to control the lamps."),
                      QStringLiteral("Der Bedienungsmodus ist nicht aktiv. Wechsle in den Bedienungsmodus, "
                                     "um die Lampen zu steuern."));
        default:
            break;
        }
    }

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

    case Validator::SceneLedsBlue:
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to edit scenes."),
                      QStringLiteral("Wechsle in den Design-Modus, um Szenen zu bearbeiten."));
        return ui(QStringLiteral("Create a scene where all six LEDs are blue and switched on."),
                  QStringLiteral("Erstelle eine Szene, in der alle sechs LEDs blau und eingeschaltet sind."));

    case Validator::SceneSideColour:
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to edit scenes."),
                      QStringLiteral("Wechsle in den Design-Modus, um Szenen zu bearbeiten."));
        return step->params.value("side").toString() == QStringLiteral("right")
            ? ui(QStringLiteral("Create a scene with only the right LEDs green and switched on."),
                 QStringLiteral("Erstelle eine Szene, in der nur die rechten LEDs grün und eingeschaltet sind."))
            : ui(QStringLiteral("Create a scene with only the left LEDs red and switched on."),
                 QStringLiteral("Erstelle eine Szene, in der nur die linken LEDs rot und eingeschaltet sind."));

    case Validator::SceneDimmersOn:
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to edit scenes."),
                      QStringLiteral("Wechsle in den Design-Modus, um Szenen zu bearbeiten."));
        return ui(QStringLiteral("Create a scene that switches every dimmer on."),
                  QStringLiteral("Erstelle eine Szene, die jeden Dimmer einschaltet."));

    case Validator::SceneLedVariation:
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to edit scenes."),
                      QStringLiteral("Wechsle in den Design-Modus, um Szenen zu bearbeiten."));
        return ui(QStringLiteral("Create a scene with all LEDs on and at least two different colours."),
                  QStringLiteral("Erstelle eine Szene, in der alle LEDs an sind und mindestens zwei verschiedene Farben haben."));

    case Validator::SceneHeadPosition:
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to edit scenes."),
                      QStringLiteral("Wechsle in den Design-Modus, um Szenen zu bearbeiten."));
        return ui(QStringLiteral("Create a scene that stores pan and tilt for every moving head."),
                  QStringLiteral("Erstelle eine Szene, die Pan und Tilt für jeden Moving Head speichert."));

    case Validator::VCButtonForScene:
    {
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to place Virtual Console buttons."),
                      QStringLiteral("Wechsle in den Design-Modus, um Knöpfe auf der Virtuellen Konsole zu platzieren."));
        const QStringList keys = sceneKeysForStep(step);
        int missing = 0;
        for (const QString &key : keys)
        {
            Scene *scene = sceneForKey(key);
            if (scene == NULL || findButtonForFunction(scene->id()) == NULL)
                missing++;
        }
        if (missing == 0 && keys.isEmpty() == false)
            return ui(QStringLiteral("All buttons are ready."),
                      QStringLiteral("Alle Knöpfe sind bereit."));
        return ui(QStringLiteral("Attach a button to each scene: %1 still missing.").arg(missing),
                  QStringLiteral("Verknüpfe jede Szene mit einem Knopf: %1 fehlen noch.").arg(missing));
    }

    case Validator::VCPlayback:
    {
        if (m_doc != NULL && m_doc->mode() != Doc::Operate)
            return ui(QStringLiteral("Switch to Operate mode to run the show."),
                      QStringLiteral("Wechsle in den Bedienungsmodus, um die Show abzuspielen."));
        if (m_playbackActiveSeen == true && m_playbackStoppedSeen == false)
            return ui(QStringLiteral("Now stop the scenes again."),
                      QStringLiteral("Stoppe die Szenen jetzt wieder."));
        return ui(QStringLiteral("Use the buttons: start the scenes and stop them again."),
                  QStringLiteral("Nutze die Knöpfe: Starte die Szenen und stoppe sie wieder."));
    }

    case Validator::VCControlButtons:
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to create the panic buttons."),
                      QStringLiteral("Wechsle in den Design-Modus, um die Notfallknöpfe zu erstellen."));
        return ui(QStringLiteral("Create one Blackout button and one Stop All button."),
                  QStringLiteral("Erstelle einen Blackout-Knopf und einen Knopf zum Stoppen aller Funktionen."));

    case Validator::VCControlTested:
        if (m_doc != NULL && m_doc->mode() != Doc::Operate)
            return ui(QStringLiteral("Switch to Operate mode to test the panic buttons."),
                      QStringLiteral("Wechsle in den Bedienungsmodus, um die Notfallknöpfe zu testen."));
        if (m_anySceneRunningSeen == false)
            return ui(QStringLiteral("Start a scene first, then stop it with Stop All."),
                      QStringLiteral("Starte zuerst eine Szene und stoppe sie dann mit Alle stoppen."));
        if (m_blackoutOnSeen == false)
            return ui(QStringLiteral("Toggle Blackout on."),
                      QStringLiteral("Schalte Blackout ein."));
        if (m_blackoutOffSeen == false)
            return ui(QStringLiteral("Toggle Blackout off again."),
                      QStringLiteral("Schalte Blackout wieder aus."));
        if (m_stopAllClicked == false)
            return ui(QStringLiteral("Use Stop All to stop the running scene."),
                      QStringLiteral("Nutze Alle stoppen, um die laufende Szene zu beenden."));
        return ui(QStringLiteral("Blackout and Stop All are tested."),
                  QStringLiteral("Blackout und Alle stoppen sind getestet."));

    case Validator::ComboFixturesAdded:
        return ui(QStringLiteral("Use the button below to add the six practice lamps."),
                  QStringLiteral("Nutze den Knopf unten, um die sechs Übungslampen hinzuzufügen."));

    case Validator::ComboSceneButtons:
    {
        if (m_doc != NULL && m_doc->mode() != Doc::Design)
            return ui(QStringLiteral("Switch to Design mode to place the show buttons."),
                      QStringLiteral("Wechsle in den Design-Modus, um die Show-Knöpfe zu platzieren."));
        const QStringList keys = QStringList() << QStringLiteral("dimmers")
                                               << QStringLiteral("ledmix")
                                               << QStringLiteral("heads");
        int missing = 0;
        for (const QString &key : keys)
        {
            Scene *scene = sceneForKey(key);
            if (scene == NULL || findButtonForFunction(scene->id()) == NULL)
                missing++;
        }
        return ui(QStringLiteral("Attach all three combination scenes to buttons: %1 missing.").arg(missing),
                  QStringLiteral("Verknüpfe alle drei Kombinationsszenen mit Knöpfen: %1 fehlen.").arg(missing));
    }

    case Validator::ComboPlayback:
    {
        if (m_doc != NULL && m_doc->mode() != Doc::Operate)
            return ui(QStringLiteral("Switch to Operate mode to run the complete show."),
                      QStringLiteral("Wechsle in den Bedienungsmodus, um die komplette Show abzuspielen."));
        if (m_playbackActiveSeen == false)
            return ui(QStringLiteral("Start all three combination scenes."),
                      QStringLiteral("Starte alle drei Kombinationsszenen."));
        if (m_blackoutOnSeen == false || m_blackoutOffSeen == false)
            return ui(QStringLiteral("Toggle Blackout on and off again."),
                      QStringLiteral("Schalte Blackout ein und wieder aus."));
        if (m_stopAllClicked == false || m_playbackStoppedSeen == false)
            return ui(QStringLiteral("Finish the show with Stop All."),
                      QStringLiteral("Beende die Show mit Alle stoppen."));
        return ui(QStringLiteral("The complete show has been played."),
                  QStringLiteral("Die komplette Show wurde abgespielt."));
    }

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

    if (key == QStringLiteral("vcWorkArea"))
    {
        VirtualConsole *vc = VirtualConsole::instance();
        if (vc != NULL)
        {
            QWidget *addButton = vc->addButtonWidget();
            QWidget *properties = vc->editPropertiesWidget();
            if (addButton != NULL)
                targets << addButton;
            if (properties != NULL)
                targets << properties;
            for (VCWidget *widget : vc->selectedWidgets())
            {
                if (widget != NULL)
                    targets << widget;
            }
        }
        return targets;
    }

    if (key == QStringLiteral("sceneWorkArea"))
    {
        FunctionManager *manager = FunctionManager::instance();
        if (manager != NULL)
        {
            QWidget *addScene = manager->addSceneWidget();
            QWidget *editor = manager->editorWidget();
            if (addScene != NULL)
                targets << addScene;
            if (editor != NULL)
                targets << editor;
        }
        return targets;
    }

    if (key == QStringLiteral("vcButtonsLeftRight") ||
        key == QStringLiteral("vcControlButtons") ||
        key == QStringLiteral("vcButtonsCombo"))
    {
        if (key == QStringLiteral("vcControlButtons"))
        {
            VCButton *blackout = findControlButton(int(VCButton::Blackout));
            VCButton *stopAll = findControlButton(int(VCButton::StopAll));
            if (blackout != NULL)
                targets << blackout;
            if (stopAll != NULL)
                targets << stopAll;
        }
        else
        {
            const QStringList keys = (key == QStringLiteral("vcButtonsLeftRight"))
                    ? QStringList() << QStringLiteral("left") << QStringLiteral("right")
                    : QStringList() << QStringLiteral("dimmers") << QStringLiteral("ledmix")
                                    << QStringLiteral("heads");
            for (const QString &sceneKey : keys)
            {
                Scene *scene = sceneForKey(sceneKey);
                if (scene == NULL)
                    continue;
                VCButton *button = findButtonForFunction(scene->id());
                if (button != NULL)
                    targets << button;
            }
        }

        if (targets.isEmpty() == true && VirtualConsole::instance() != NULL)
        {
            QWidget *addButton = VirtualConsole::instance()->addButtonWidget();
            if (addButton != NULL)
                targets << addButton;
        }
        return targets;
    }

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
    if (key == "functionTree")
    {
        FunctionManager *manager = FunctionManager::instance();
        return manager != NULL ? manager->functionTreeWidget() : NULL;
    }
    if (key == "functionAddScene")
    {
        FunctionManager *manager = FunctionManager::instance();
        return manager != NULL ? manager->addSceneWidget() : NULL;
    }
    if (key == "sceneEditor" || key == "sceneEditorOrAdd")
    {
        FunctionManager *manager = FunctionManager::instance();
        QWidget *editor = manager != NULL ? manager->editorWidget() : NULL;
        if (editor != NULL)
            return editor;
        return manager != NULL ? manager->addSceneWidget() : NULL;
    }
    if (key == "sceneName")
    {
        FunctionManager *manager = FunctionManager::instance();
        SceneEditor *editor = manager != NULL ? manager->sceneEditor() : NULL;
        return editor != NULL ? editor->nameEditWidget() : NULL;
    }
    if (key == "sceneFixtureTree")
    {
        FunctionManager *manager = FunctionManager::instance();
        SceneEditor *editor = manager != NULL ? manager->sceneEditor() : NULL;
        return editor != NULL ? editor->fixtureTreeWidget() : NULL;
    }
    if (key == "sceneTabs")
    {
        FunctionManager *manager = FunctionManager::instance();
        SceneEditor *editor = manager != NULL ? manager->sceneEditor() : NULL;
        return editor != NULL ? editor->fixtureTabsWidget() : NULL;
    }
    if (key == "sceneAddFixture")
    {
        FunctionManager *manager = FunctionManager::instance();
        SceneEditor *editor = manager != NULL ? manager->sceneEditor() : NULL;
        return editor != NULL ? editor->addFixtureButtonWidget() : NULL;
    }
    if (key == "sceneRemoveFixture")
    {
        FunctionManager *manager = FunctionManager::instance();
        SceneEditor *editor = manager != NULL ? manager->sceneEditor() : NULL;
        return editor != NULL ? editor->removeFixtureButtonWidget() : NULL;
    }
    if (key == "vcAddButton")
    {
        VirtualConsole *vc = VirtualConsole::instance();
        return vc != NULL ? vc->addButtonWidget() : NULL;
    }
    if (key == "vcProperties")
    {
        VirtualConsole *vc = VirtualConsole::instance();
        return vc != NULL ? vc->editPropertiesWidget() : NULL;
    }
    if (key == "vcDelete")
    {
        VirtualConsole *vc = VirtualConsole::instance();
        return vc != NULL ? vc->editDeleteWidget() : NULL;
    }
    if (key == "vcButtonBlue" || key == "vcButtonBlueOrAdd")
    {
        Scene *scene = sceneForKey(QStringLiteral("blue"));
        VCButton *button = scene != NULL ? findButtonForFunction(scene->id()) : NULL;
        if (button != NULL)
            return button;
        VirtualConsole *vc = VirtualConsole::instance();
        return (key == "vcButtonBlueOrAdd" && vc != NULL)
                ? vc->addButtonWidget() : NULL;
    }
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

    ensureTutorialState();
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

    /* A wrong fixture model/type is rejected after creation the original way:
     * remove the lamp again and show the "wrong fixture" hint. A misspelled
     * name or wrong mode/address is already caught inside the Add Fixture
     * dialog and never reaches this point. */
    Step *step = currentStep();
    if (m_repairingState == false && m_active == true && step != NULL
        && step->validator == Validator::FixtureAdded
        && step->params.value("kind").toString().isEmpty() == false)
    {
        const bool kindOk = tutorialFixture == true && fixtureKind == m_expectedKind;
        QString actualBrand;
        QString actualModel;
        if (fixture->fixtureDef() != NULL)
        {
            actualBrand = fixture->fixtureDef()->manufacturer();
            actualModel = fixture->fixtureDef()->model();
        }
        else if (fixtureKind == FixtureKind::Dimmer)
        {
            actualBrand = QStringLiteral("Generic");
            actualModel = QStringLiteral("Generic");
        }
        const QString expectedBrand = TutorialFixtureFactory::definitionManufacturer(m_expectedKind);
        const QString expectedModel = TutorialFixtureFactory::definitionModel(m_expectedKind);
        const bool modelOk = actualBrand.compare(expectedBrand, Qt::CaseInsensitive) == 0
                          && actualModel.compare(expectedModel, Qt::CaseInsensitive) == 0;

        if (kindOk == false || modelOk == false)
        {
            QStringList problems;
            if (kindOk == false)
            {
                problems << ui(
                    QStringLiteral("Fixture type: wrong device for this task. Expected “%1” (%2 · %3).")
                        .arg(m_expectedSlotName, expectedBrand, expectedModel),
                    QStringLiteral("Gerätetyp: falsches Gerät für diese Aufgabe. Erwartet „%1“ (%2 · %3).")
                        .arg(m_expectedSlotName, expectedBrand, expectedModel));
            }
            else
            {
                problems << ui(
                    QStringLiteral("Model: “%1 · %2” — expected “%3 · %4”.")
                        .arg(actualBrand, actualModel, expectedBrand, expectedModel),
                    QStringLiteral("Modell: „%1 · %2“ — erwartet „%3 · %4“.")
                        .arg(actualBrand, actualModel, expectedBrand, expectedModel));
            }

            m_invalidFixtureMessage = ui(
                QStringLiteral("The fixture was removed because it does not match the tutorial task:\n"),
                QStringLiteral("Das Gerät wurde entfernt, weil es nicht zur Tutorial-Aufgabe passt:\n"))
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

    if (m_doc->mode() == Doc::Operate)
        m_operateWarning = false;

    updateOverlay();
}

void TutorialManager::slotControlAttemptedWithoutOperate()
{
    if (m_active == false || m_operateWarning == true)
        return;

    m_operateWarning = true;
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

void TutorialManager::slotFunctionStarted(quint32 id)
{
    if (m_doc == NULL)
        return;

    Function *function = m_doc->function(id);
    if (function == NULL || function->type() != Function::SceneType)
        return;

    m_runningSceneIds.insert(id);
    if (m_active == true)
    {
        updateRuntimeSamples();
        updateOverlay();
    }
}

void TutorialManager::slotFunctionStopped(quint32 id)
{
    m_runningSceneIds.remove(id);
    if (m_active == true)
    {
        updateRuntimeSamples();
        updateOverlay();
    }
}

void TutorialManager::slotBlackoutChanged(bool state)
{
    if (m_active == false)
        return;

    Step *step = currentStep();
    if (step == NULL)
        return;

    if (step->validator == Validator::VCControlTested ||
        step->validator == Validator::ComboPlayback)
    {
        if (state == true)
        {
            m_blackoutOnSeen = true;
        }
        else if (m_blackoutOnSeen == true)
        {
            m_blackoutOffSeen = true;
        }
        updateOverlay();
    }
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

void TutorialManager::applySkippedStepEffect(Step *step)
{
    if (step == NULL || m_doc == NULL)
        return;

    const FixtureKind kind = fixtureKindFromId(step->params.value("kind").toString());
    SimpleDesk *desk = SimpleDesk::instance();

    auto setChannel = [desk](Fixture *fixture, int channel, int value)
    {
        if (desk == NULL || fixture == NULL || channel < 0)
            return;
        value = qBound(0, value, 255);
        const quint32 address = fixture->universeAddress() + quint32(channel);
        desk->setAbsoluteChannelValue(address, uchar(value));
        if (ConsoleChannel *control = desk->channelControl(fixture->id(), quint32(channel)))
        {
            QSignalBlocker blocker(control);
            control->setValue(uchar(value));
        }
    };

    switch (step->validator)
    {
    case Validator::ModeOperate:
        if (m_doc->mode() != Doc::Operate)
            m_doc->setMode(Doc::Operate);
        break;

    case Validator::ModeDesign:
        if (m_doc->mode() != Doc::Design)
            m_doc->setMode(Doc::Design);
        break;

    case Validator::ModeOperateThenDesign:
        m_operateVisited = true;
        if (m_doc->mode() != Doc::Design)
            m_doc->setMode(Doc::Design);
        break;

    case Validator::SimpleDeskAbove:
    case Validator::SimpleDeskChanged:
    case Validator::SimpleDeskEquals:
    case Validator::SimpleDeskReset:
    {
        Fixture *fixture = trackedFixture(kind);
        if (desk == NULL || fixture == NULL)
            break;

        const int channel = channelIndexForRole(
            fixture, step->params.value("channel", "intensity").toString());
        if (channel < 0)
            break;

        if (step->validator == Validator::SimpleDeskReset)
        {
            const quint32 address = fixture->universeAddress() + quint32(channel);
            desk->resetChannel(address);
            if (ConsoleChannel *control = desk->channelControl(fixture->id(), quint32(channel)))
            {
                QSignalBlocker blocker(control);
                control->setValue(0);
            }
        }
        else
        {
            int value = 255;
            if (step->validator == Validator::SimpleDeskEquals)
            {
                value = step->params.value("value", 0).toInt();
            }
            else if (step->validator == Validator::SimpleDeskChanged)
            {
                const int start = m_stepStartValues.value(step->id, -1);
                value = (start == 255) ? 128 : 255;
                if (value == start)
                    value = 127;
            }
            setChannel(fixture, channel, value);
        }
        break;
    }

    case Validator::GroupedView:
        if (desk != NULL)
            desk->setGroupedView(true);
        break;

    case Validator::LedColours:
    {
        Fixture *led = trackedFixture(FixtureKind::LED);
        if (desk == NULL || led == NULL)
            break;
        const QStringList roles = QStringList() << QStringLiteral("intensity")
                                                << QStringLiteral("red")
                                                << QStringLiteral("green")
                                                << QStringLiteral("blue");
        const int values[] = { 255, 255, 0, 0 };
        for (int i = 0; i < roles.count(); ++i)
            setChannel(led, channelIndexForRole(led, roles.at(i)), values[i]);
        break;
    }

    case Validator::MovingHeadMoves:
    {
        Fixture *head = trackedFixture(FixtureKind::MovingHead);
        if (desk == NULL || head == NULL)
            break;
        const QPair<int, int> channels = TutorialUtils::panTiltChannels(head);
        setChannel(head, channels.first, 255);
        setChannel(head, channels.second, 255);
        break;
    }

    case Validator::AllChannelsReset:
    {
        if (desk == NULL)
            break;
        for (Fixture *fixture : m_doc->fixtures())
        {
            for (quint32 ch = 0; ch < fixture->channels(); ++ch)
            {
                const quint32 address = fixture->universeAddress() + ch;
                desk->resetChannel(address);
                if (ConsoleChannel *control = desk->channelControl(fixture->id(), ch))
                {
                    QSignalBlocker blocker(control);
                    control->setValue(0);
                }
            }
        }
        break;
    }

    case Validator::ProjectSaved:
        m_projectSaved = true;
        saveTutorialWorkspace(true);
        break;

    case Validator::VCPlayback:
    case Validator::VCControlTested:
    case Validator::ComboPlayback:
        if (m_doc->masterTimer() != NULL)
            m_doc->masterTimer()->stopAllFunctions();
        if (m_doc->inputOutputMap() != NULL
            && m_doc->inputOutputMap()->blackout() == true)
        {
            m_doc->inputOutputMap()->setBlackout(false);
        }
        break;

    case Validator::CameraMoved:
        m_cameraMoved = true;
        break;

    default:
        break;
    }
}

void TutorialManager::slotSkipRequested()
{
    Step *step = currentStep();
    if (step == NULL || step->skippable == false || step->completion == true)
        return;

    markCurrentStepCompleted();

    /* Apply the skipped step's effect immediately using the same state
     * repair logic that is used when jumping to a later step in the start
     * dialog. This keeps fixtures, scenes, buttons, modes and desk state in
     * sync without making the user perform the skipped task manually. */
    applySkippedStepEffect(step);
    ensureTutorialState();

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
    else if (step->action == EnterAction::AddCombinationFixtures)
        addCombinationFixtures();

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
