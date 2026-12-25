/*
  Q Light Controller Plus
  visualmanager.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualmanager.h"

#include <QGuiApplication>
#include <QLabel>
#include <QScreen>
#include <QTimer>

#include "musicdataserver.h"
#include "musicmodeengine.h"
#include "preview3d/preview3dopenglrenderer.h"
#include "vclivemusic.h"
#include "visualwindow.h"

using namespace MusicMode;

/** The render thread is silent for this long: cover its last picture. */
static const double kSilentMs = 250.0;
static const QSize kPreviewSize(320, 180);

VisualManager *VisualManager::s_instance = NULL;

VisualManager::VisualManager(Doc *doc, QObject *parent)
    : QObject(parent)
    , m_doc(doc)
    , m_scene(new ScreenScene(this))
    , m_timer(new QTimer(this))
    , m_venue(VenueClub)
    , m_thread(new VisualThread(this))
    , m_serial(0)
    , m_supported(-1)
{
    s_instance = this;
    connect(m_scene, &ScreenScene::changed, this, &VisualManager::slotSceneChanged);
    connect(m_doc, &Doc::modeChanged, this, &VisualManager::arrange);
    connect(m_thread, &VisualThread::configured, this, &VisualManager::slotConfigured);
    connect(m_thread, &VisualThread::preview, this, &VisualManager::previewChanged);
    connect(m_thread, &VisualThread::statsChanged, this, [this](const RenderStats &stats)
    {
        m_stats = stats;
        emit statusChanged();
    });
    connect(m_thread, &VisualThread::failed, this, [this](const QString &error)
    {
        m_error = error;
        m_supported = 0;
        arrange();
    });
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &VisualManager::arrange);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &VisualManager::slotScreenRemoved);
    connect(m_timer, &QTimer::timeout, this, &VisualManager::slotCheck);
    m_timer->start(100);
}

VisualManager::~VisualManager()
{
    m_timer->stop();
    for (VisualWindow *window : m_windows)
        window->hide();
    if (m_thread->end())
    {
        qDeleteAll(m_windows);
        for (const QList<VisualWindow *> &list : m_retired)
            qDeleteAll(list);
    }
    else
    {
        // it still holds the windows
        m_thread->setParent(NULL);
    }
    qDeleteAll(m_covers);
    if (s_instance == this)
        s_instance = NULL;
}

bool VisualManager::isSupported() const
{
    if (m_supported < 0)
        m_supported = Preview3DOpenGLRenderer::isSupported() ? 1 : 0;
    return m_supported == 1;
}

/*****************************************************************************
 * The show
 *****************************************************************************/

void VisualManager::followWidget()
{
    VCLiveMusic *widget = VCLiveMusic::showWidget();
    if (widget == m_widget)
        return;
    if (m_widget != NULL)
        disconnect(m_widget, &VCLiveMusic::engineFrame, this, &VisualManager::slotEngineFrame);
    m_widget = widget;
    if (widget != NULL)
        connect(widget, &VCLiveMusic::engineFrame, this, &VisualManager::slotEngineFrame);
}

void VisualManager::slotEngineFrame(const VisualSnapshot &snapshot)
{
    if (m_widget == NULL || sender() != m_widget)
        return;
    if (snapshot.venue != m_venue)
    {
        m_venue = snapshot.venue;
        arrange();
    }
    const VisualPlan &plan = m_director.update(snapshot, m_widget->conceptEngine()->flashLedger());
    if (m_thread->isRunning())
        m_thread->post(plan, MusicDataServer::instance()->nowMs());
}

void VisualManager::slotCheck()
{
    if (m_scene->screens().isEmpty())
        return;
    followWidget();
    if (m_widget == NULL || m_widget->conceptMode() == false)
    {
        // nobody plans a show: idle card, or black
        VisualSnapshot nothing;
        nothing.show = false;
        nothing.output = operate();
        nothing.state.nowMs = MusicDataServer::instance()->nowMs();
        nothing.state.dt = 0.1;
        const VisualPlan &plan = m_director.update(nothing, m_ownLedger);
        if (m_thread->isRunning())
            m_thread->post(plan, nothing.state.nowMs);
    }
    watch();
    const QString status = statusText();
    if (status != m_lastStatus)
    {
        m_lastStatus = status;
        emit statusChanged();
    }
}

/** The render thread hangs, maybe in the driver: hide what it left behind. */
void VisualManager::watch()
{
    const bool silent = m_windows.isEmpty() == false && m_thread->silentMs() > kSilentMs;
    for (QMap<QScreen *, VisualWindow *>::const_iterator it = m_windows.constBegin(); it != m_windows.constEnd(); ++it)
    {
        VisualCover *cover = m_covers.value(it.key());
        if (silent && cover == NULL)
        {
            cover = new VisualCover();
            m_covers.insert(it.key(), cover);
        }
        if (silent)
            cover->cover(it.key()->geometry());
        else if (cover != NULL && cover->isVisible())
            cover->uncover();
    }
}

/*****************************************************************************
 * Windows
 *****************************************************************************/

void VisualManager::slotSceneChanged(bool edited)
{
    if (edited)
        m_doc->setModified();
    arrange();
}

void VisualManager::slotScreenRemoved(QScreen *screen)
{
    // Qt would move the window to the display of the operator
    if (VisualWindow *window = m_windows.take(screen))
        closeWindow(window);
    delete m_covers.take(screen);
    arrange();
}

void VisualManager::closeWindow(VisualWindow *window)
{
    window->hide();
    // the thread may be drawing into it right now
    m_retired[m_serial + 1] << window;
}

void VisualManager::slotConfigured(quint32 serial)
{
    while (m_retired.isEmpty() == false && m_retired.firstKey() <= serial)
        qDeleteAll(m_retired.take(m_retired.firstKey()));
}

void VisualManager::arrange()
{
    // which display feeds which surface now
    const QList<QScreen *> screens = QGuiApplication::screens();
    const QList<DisplayIdentity> displays = DisplayIdentity::connected();
    m_screenOf.clear();
    QList<QScreen *> needed;
    double latency = 0.0;
    const bool on = m_scene->isEnabled() && operate();
    for (const ScreenSurface &s : m_scene->screens())
    {
        const int index = s.enabled ? s.display.find(displays) : -1;
        if (index < 0 || index >= screens.size())
            continue;
        m_screenOf.insert(s.id, screens.at(index));
        latency = qMax(latency, s.latencyMs);
        if (on && needed.contains(screens.at(index)) == false)
            needed << screens.at(index);
    }
    const bool preview = m_previewers.isEmpty() == false && m_scene->isEnabled() && m_scene->screens().isEmpty() == false;
    const bool draw = needed.isEmpty() == false || preview;
    if (draw && (isSupported() == false || m_thread->begin(&m_error) == false))
        needed.clear();

    for (QScreen *screen : m_windows.keys())
    {
        if (needed.contains(screen) == false)
        {
            closeWindow(m_windows.take(screen));
            delete m_covers.take(screen);
        }
    }
    for (QScreen *screen : needed)
    {
        if (m_windows.contains(screen))
        {
            if (m_windows.value(screen)->geometry() != screen->geometry())
                m_windows.value(screen)->setGeometry(screen->geometry());
            continue;
        }
        VisualWindow *window = new VisualWindow(DisplayIdentity::of(screen, int(screens.indexOf(screen))));
        window->openOn(screen);
        connect(screen, &QScreen::geometryChanged, window, [window](const QRect &geometry) { window->setGeometry(geometry); });
        m_windows.insert(screen, window);
    }

    m_settings.screenLatencyMs = int(std::lround(latency));
    m_director.setSettings(m_settings);

    if (m_thread->isRunning())
    {
        RenderConfig config;
        config.serial = ++m_serial;
        config.settings = m_settings;
        config.preview = preview ? kPreviewSize : QSize();
        for (const ScreenSurface &s : m_scene->screens())
        {
            VisualWindow *window = m_windows.value(m_screenOf.value(s.id));
            if (window == NULL)
                continue;
            RenderSurface r;
            r.id = s.id;
            r.window = window;
            r.region = s.region;
            r.corners = s.isWarped() ? s.corners : QPolygonF();
            r.faces = s.faces;
            r.latencyMs = s.latencyMs;
            r.maxOutput = s.outputLimit(visualVenue(m_venue).maxOutput);
            config.surfaces << r;
        }
        m_thread->configure(config);
    }
    emit statusChanged();
}

void VisualManager::setPreviewWanted(QObject *who, bool wanted)
{
    if (wanted == m_previewers.contains(who))
        return;
    if (wanted)
    {
        m_previewers << who;
        connect(who, &QObject::destroyed, this, [this](QObject *gone) { m_previewers.removeAll(gone); });
    }
    else
    {
        m_previewers.removeAll(who);
    }
    arrange();
}

void VisualManager::clearContents()
{
    m_scene->clear();
    m_director.reset();
}

/*****************************************************************************
 * Status
 *****************************************************************************/

int VisualManager::screensOnline() const
{
    int n = 0;
    for (const ScreenSurface &s : m_scene->screens())
        n += screenIssue(s).isEmpty() ? 1 : 0;
    return n;
}

QString VisualManager::screenIssue(const ScreenSurface &s) const
{
    if (s.enabled == false)
        return tr("switched off");
    if (s.display.isSet() == false)
        return tr("no display chosen");
    if (m_screenOf.contains(s.id) == false)
        return tr("%1 is not connected").arg(s.display.label());
    if (isSupported() == false)
        return tr("no OpenGL 3.3");
    if (m_windows.contains(m_screenOf.value(s.id)) == false)
        return m_scene->isEnabled() ? tr("waits for Operate mode") : tr("visuals are off");
    return QString();
}

QString VisualManager::statusText() const
{
    if (m_scene->screens().isEmpty())
        return tr("No screens yet");
    if (m_scene->isEnabled() == false)
        return tr("Visuals are off");
    if (isSupported() == false)
        return tr("Visuals need OpenGL 3.3, which this computer does not offer. The lights are not affected.")
                + (m_error.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(m_error));
    if (operate() == false)
        return tr("The screens open in Operate mode");
    QString text = tr("%1 of %2 screens on").arg(screensOnline()).arg(m_scene->screens().size());
    if (m_windows.isEmpty() == false && m_thread->silentMs() > kSilentMs)
        return text + tr("  \u00b7  the graphics card does not answer");
    if (m_stats.fps > 0.0 && m_windows.isEmpty() == false)
    {
        const char *names[] = { QT_TR_NOOP("low"), QT_TR_NOOP("medium"), QT_TR_NOOP("high") };
        text += tr("  \u00b7  %1 of %2 pictures per second  \u00b7  quality %3").arg(m_stats.fps, 0, 'f', 0)
                .arg(m_stats.target, 0, 'f', 0).arg(tr(names[qBound(0, m_stats.quality, 2)]));
    }
    if (m_widget != NULL && m_widget->showIssue() == VCLiveMusic::ClassicEngine)
        text += tr("  \u00b7  the preset uses the classic engine: idle card only");
    return text;
}

void VisualManager::identifyDisplays()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); i++)
    {
        QLabel *label = new QLabel(QStringLiteral("%1\n%2").arg(i + 1).arg(DisplayIdentity::of(screens.at(i), i).label()), NULL,
                                   Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
        label->setAttribute(Qt::WA_DeleteOnClose);
        label->setAttribute(Qt::WA_ShowWithoutActivating);
        label->setAlignment(Qt::AlignCenter);
        label->setStyleSheet(QStringLiteral("background: #101418; color: white; font-size: 56px;"));
        const QRect g = screens.at(i)->geometry();
        label->setGeometry(QRect(g.center() - QPoint(280, 130), QSize(560, 260)));
        label->show();
        QTimer::singleShot(3000, label, &QWidget::close);
    }
}
