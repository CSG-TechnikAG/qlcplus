/*
  Q Light Controller Plus
  visualmanager.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualmanager.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QImageReader>
#include <QLabel>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#include "musicdataserver.h"
#include "musicmodeengine.h"
#include "preview3d/preview3dopenglrenderer.h"
#include "vclivemusic.h"
#include "visualwindow.h"

using namespace MusicMode;

/** The render thread is silent for this long: cover its last picture. */
static const double kSilentMs = 250.0;

VisualManager *VisualManager::s_instance = NULL;

VisualManager::VisualManager(Doc *doc, QObject *parent)
    : QObject(parent)
    , m_doc(doc)
    , m_scene(new ScreenScene(this))
    , m_timer(new QTimer(this))
    , m_ownTimer(new QTimer(this))
    , m_consumer(MusicDataServer::instance()->attachConsumer())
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
    connect(m_scene, &ScreenScene::optionsChanged, this, [this](bool edited)
    {
        if (edited)
            m_doc->setModified();
        slotSettings();
    });
    slotSettings();
    m_ownTimer->setInterval(33);
    m_ownTimer->setTimerType(Qt::PreciseTimer);
    connect(m_ownTimer, &QTimer::timeout, this, &VisualManager::slotOwnFrame);
    connect(m_timer, &QTimer::timeout, this, &VisualManager::slotCheck);
    m_timer->start(100);
}

VisualManager::~VisualManager()
{
    m_timer->stop();
    m_ownTimer->stop();
    MusicDataServer::instance()->detachConsumer(m_consumer);
    MusicDataServer::instance()->setVisualState(QJsonObject());
    for (VisualWindow *window : m_windows)
        window->hide();
    for (VisualWindow *window : m_popOuts)
        window->hide();
    if (m_thread->end())
    {
        qDeleteAll(m_windows);
        qDeleteAll(m_popOuts);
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
    if (widget != m_widget)
    {
        if (m_widget != NULL)
            disconnect(m_widget, NULL, this, NULL);
        m_widget = widget;
        m_frames = QMetaObject::Connection();
        if (widget != NULL)
            connect(widget, &VCLiveMusic::operatorControl, this, &VisualManager::slotOperatorControl);
    }
    // the widget only makes snapshots while somebody listens
    if (widget != NULL && isUsed() && !m_frames)
        m_frames = connect(widget, &VCLiveMusic::engineFrame, this, &VisualManager::slotEngineFrame);
    else if (isUsed() == false && m_frames)
    {
        disconnect(m_frames);
        m_frames = QMetaObject::Connection();
    }
}

bool VisualManager::followsLights() const
{
    return m_widget != NULL && m_widget->conceptMode();
}

/** The worlds change with the next part of the song, everything else at once. */
void VisualManager::slotSettings()
{
    const VisualOptions &o = m_scene->options();
    m_settings.families = o.families & allScenes();
    m_settings.master = o.master;
    m_settings.followLightBlackout = o.followBlackout;
    m_settings.safeMode = o.safeMode;
    m_settings.stoppedIdleCard = o.stoppedCard;
    m_settings.idleWithoutShow = o.idleCard;
    m_settings.night = o.night;
    m_settings.event = o.event;
    if (o.logo != m_options.logo)
    {
        m_logo = o.logo.isEmpty() ? QImage() : loadLogo(m_doc->denormalizeComponentPath(o.logo));
        if (o.logo.isEmpty() == false && m_logo.isNull())
            qWarning() << "[Visuals] cannot read the logo" << o.logo;
        m_settings.logo = m_logo.isNull() == false;
        arrange();
    }
    m_director.setSettings(m_settings);
    if (o.master != m_options.master)
        m_director.applyControl(QStringLiteral("visual_master"), o.master);
    if (o.followBlackout != m_options.followBlackout)
        m_director.applyControl(QStringLiteral("follow_light_blackout"), o.followBlackout);
    if (o.safeMode != m_options.safeMode)
        m_director.applyControl(QStringLiteral("visual_safe_mode"), o.safeMode);
    m_options = o;
    emit statusChanged();
}

void VisualManager::slotOperatorControl(const QString &action, const QJsonValue &value)
{
    if (sender() == m_widget)
        control(action, value);
}

void VisualManager::takeControls()
{
    const QList<ControlCommand> commands = MusicDataServer::instance()->takeControls(m_consumer);
    for (const ControlCommand &c : commands)
        control(c.action, c.value);
    if (m_ownTimer->isActive())
        m_ownControls << commands;
}

bool VisualManager::control(const QString &name, const QJsonValue &value)
{
    const QString action = name.trimmed().toLower();
    bool known = true;
    if (action == "visuals")
    {
        // the same words as for all other switches
        const QString text = value.toString().trimmed().toLower();
        m_scene->setEnabled(value.toBool() || value.toDouble() != 0.0 || value.isNull() || text == "true" || text == "on" || text == "1");
    }
    else if (action == "surface")
    {
        const QJsonObject o = value.toObject();
        const ScreenSurface *s = m_scene->screen(o.value("id").toInt(-1));
        if (s != NULL && s->enabled != o.value("enabled").toBool(true))
        {
            ScreenSurface changed = *s;
            changed.enabled = o.value("enabled").toBool(true);
            m_scene->replace(changed);
        }
    }
    else if (action == "visual_night" || action == "visual_event")
    {
        const bool night = action == "visual_night";
        const int id = night ? visualNightFromName(value.toString()) : visualEventFromName(value.toString());
        if (id >= 0)
        {
            VisualOptions o = m_scene->options();
            (night ? o.night : o.event) = id;
            m_scene->setOptions(o);
        }
    }
    else
        known = m_director.applyControl(action, value);
    if (known)
        emit statusChanged();
    return known;
}

QJsonObject VisualManager::stateJson() const
{
    const VisualPlan &p = m_director.plan();
    QJsonObject o;
    o.insert("enabled", m_scene->isEnabled());
    o.insert("supported", isSupported());
    o.insert("output", visualOutputName(p.output));
    o.insert("scene", sceneFamilyName(p.scene.family));
    o.insert("variant", p.scene.variant);
    o.insert("coupling", couplingModeName(p.coupling));
    o.insert("camera", cameraModeName(p.scene.camera));
    o.insert("inputProfile", QStringLiteral("FULL"));
    o.insert("surfacesOnline", screensOnline());
    QJsonArray surfaces;
    for (const ScreenSurface &s : m_scene->screens())
    {
        const QString issue = screenIssue(s);
        surfaces << QJsonObject{ { "id", s.id }, { "name", s.name }, { "type", ScreenSurface::typeId(s.type) },
                                 { "role", ScreenSurface::roleId(s.role) }, { "enabled", s.enabled },
                                 { "online", issue.isEmpty() }, { "issue", issue } };
    }
    o.insert("surfaces", surfaces);
    if (m_windows.isEmpty() == false)
    {
        static const char *names[] = { "LOW", "MEDIUM", "HIGH" };
        o.insert("fps", std::round(m_stats.fps * 10.0) / 10.0);
        o.insert("quality", QLatin1String(names[qBound(0, m_stats.quality, 2)]));
    }
    o.insert("screensBlackout", m_director.blackout());
    o.insert("followLightBlackout", m_director.followsBlackout());
    o.insert("visualMaster", m_director.master());
    o.insert("visualSafeMode", m_director.safeMode());
    o.insert("cameraHold", m_director.cameraHold());
    o.insert("night", visualNightName(m_settings.night));
    o.insert("event", visualEventName(m_settings.event));
    o.insert("look", p.look >= 0 ? visualLookName(p.look) : QStringLiteral("NONE"));
    o.insert("distribution", distributionName(p.distribution));
    o.insert("sceneLock", m_director.sceneLock() < 0 ? QStringLiteral("NONE") : sceneFamilyName(m_director.sceneLock()));
    return o;
}

/*****************************************************************************
 * Videos on our displays (25.4)
 *****************************************************************************/

static const int kGuestFadeMs = 600;

void VisualManager::closeOnDoubleClick(QObject *window)
{
    // later: the window goes away and must not do so in its own event
    connect(window, SIGNAL(closeWanted()), this, SLOT(slotCloseVisuals()), Qt::QueuedConnection);
}

void VisualManager::slotCloseVisuals()
{
    control(QStringLiteral("visuals"), false);
}

int VisualManager::takenState(QScreen *screen) const
{
    int state = 0;
    for (const Guest &g : m_guests)
        if (g.screen == screen)
            state = qMax(state, MusicDataServer::instance()->nowMs() - g.sinceMs >= kGuestFadeMs ? 2 : 1);
    return state;
}

void VisualManager::setDisplayTaken(QObject *who, QScreen *screen, bool taken)
{
    const int before = m_guests.size();
    for (int i = m_guests.size() - 1; i >= 0; i--)
        if (m_guests.at(i).who == who)
            m_guests.removeAt(i);
    if (taken && screen != NULL)
    {
        m_guests << Guest{ who, screen, MusicDataServer::instance()->nowMs() };
        connect(who, &QObject::destroyed, this, [this, who]() { setDisplayTaken(who, NULL, false); });
        QTimer::singleShot(kGuestFadeMs + 20, this, &VisualManager::arrange);
    }
    if (taken || before != m_guests.size())
        arrange();
}

void VisualManager::slotEngineFrame(const VisualSnapshot &snapshot)
{
    if (m_widget == NULL || sender() != m_widget)
        return;
    takeControls();
    // the screens also follow the music while the lamps are off
    VisualSnapshot v = snapshot;
    v.lightsOn = snapshot.output;
    const QImage cover = m_widget->coverOf(v.state.track.title);
    if (cover.cacheKey() != m_coverKey)
    {
        m_coverKey = cover.cacheKey();
        const QColor c = mainColour(cover);
        m_settings.cover = c.isValid();
        m_settings.coverHue = c.isValid() ? c.hsvHueF() * 360.0 : 0.0;
        m_settings.coverSat = c.isValid() ? c.hsvSaturationF() : 0.0;
        m_director.setSettings(m_settings);
    }
    show(v, m_widget->conceptEngine()->flashLedger());
}

/** The Live Music widget plans no show: its music alone. */
void VisualManager::slotOwnFrame()
{
    MusicDataServer *hub = MusicDataServer::instance();
    takeControls();
    m_own->render(m_doc, hub->registry(), hub->nowMs(), hub->takeEvents(m_consumer), m_ownControls, LiveFeatures());
    m_ownControls.clear();
    VisualSnapshot v = m_own->snapshot(true);
    v.lightsOn = false;
    v.show = v.state.playing || v.state.trackId.isEmpty() == false;
    if (m_widget == NULL)
    {
        // the visuals follow the music of that widget and nothing else
        const qint64 now = v.state.nowMs;
        v = VisualSnapshot();
        v.show = v.lightsOn = false;
        v.state.nowMs = now;
        v.state.dt = 0.033;
    }
    show(v, m_own->flashLedger());
}

void VisualManager::show(VisualSnapshot snapshot, FlashLedger &ledger)
{
    // windows only open in Operate mode, but previews show it at any time
    snapshot.output = true;
    const MusicalState &s = snapshot.state;
    if (s.trackId.isEmpty() && s.playing == false)
        m_music = m_widget != NULL ? tr("No music yet: start the playlist in the Live Music widget")
                                   : tr("Add a Live Music widget: the visuals follow its music");
    else
    {
        m_music = s.track.title.isEmpty() ? tr("Live music") : s.track.title;
        if (s.track.artist.isEmpty() == false)
            m_music += QStringLiteral(" \u2013 ") + s.track.artist;
        m_music += QStringLiteral("  \u00b7  ") + (s.playing ? sectionName(s.section) : tr("stopped"));
    }
    if (snapshot.venue != m_venue)
    {
        m_venue = snapshot.venue;
        arrange();
    }
    const VisualPlan &plan = m_director.update(snapshot, ledger);
    if (m_thread->isRunning())
        m_thread->post(plan, MusicDataServer::instance()->nowMs());
    MusicDataServer::instance()->setVisualState(m_scene->screens().isEmpty() ? QJsonObject() : stateJson());
}

void VisualManager::slotCheck()
{
    takeControls();
    followWidget();
    const bool own = isUsed() && followsLights() == false;
    if (own && m_ownTimer->isActive() == false)
    {
        m_own.reset(new MusicModeEngine());
        MusicDataServer::instance()->takeEvents(m_consumer);    // too old
        m_ownControls.clear();
        m_ownTimer->start();
    }
    else if (own == false && m_ownTimer->isActive())
    {
        m_ownTimer->stop();
        m_own.reset();
    }
    if (m_scene->screens().isEmpty())
        MusicDataServer::instance()->setVisualState(QJsonObject());
    if (isUsed() == false)
        return;
    watch();
    for (QMap<int, VisualWindow *>::const_iterator it = m_popOuts.constBegin(); it != m_popOuts.constEnd(); ++it)
        if (const ScreenSurface *s = m_scene->screen(it.key()))
            it.value()->setTitle(popOutTitle(*s));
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
            closeOnDoubleClick(cover);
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

QString VisualManager::popOutTitle(const ScreenSurface &s) const
{
    return tr("%1 - preview").arg(s.name);
}

void VisualManager::setPopOut(int id, bool open)
{
    const ScreenSurface *s = m_scene->screen(id);
    if (open == m_popOuts.contains(id) || (open && s == NULL))
        return;
    if (open)
    {
        if (isSupported() == false || m_thread->begin(&m_error) == false)
            return;
        VisualWindow *window = new VisualWindow(DisplayIdentity());
        // later: it must not go away in its own event
        connect(window, &VisualWindow::closeWanted, this, [this, id]() { setPopOut(id, false); }, Qt::QueuedConnection);
        window->setTitle(popOutTitle(*s));
        QWidget *main = qobject_cast<QWidget *>(parent());
        window->openPreview(QSizeF(s->width, s->height).scaled(QSizeF(640, 400), Qt::KeepAspectRatio).toSize().expandedTo(QSize(160, 90)),
                            main != NULL ? main->windowHandle() : NULL);
        m_popOuts.insert(id, window);
    }
    else
    {
        closeWindow(m_popOuts.take(id));
    }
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
        if (on && takenState(screens.at(index)) < 2 && needed.contains(screens.at(index)) == false)
            needed << screens.at(index);
    }
    const bool preview = m_previewers.isEmpty() == false;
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
        closeOnDoubleClick(window);
        window->openOn(screen);
        connect(screen, &QScreen::geometryChanged, window, [window](const QRect &geometry) { window->setGeometry(geometry); });
        m_windows.insert(screen, window);
    }

    for (int id : m_popOuts.keys())
    {
        const ScreenSurface *s = m_scene->screen(id);
        if (s == NULL || m_supported == 0)
            closeWindow(m_popOuts.take(id));
        else
            m_popOuts.value(id)->setTitle(popOutTitle(*s));
    }

    // the large screens the picture can spread over
    m_settings.surfaces = 0;
    m_settings.surfacesPlaced = true;
    int side = 0;
    for (const ScreenSurface &s : m_scene->screens())
    {
        if ((m_windows.value(m_screenOf.value(s.id)) == NULL && m_popOuts.contains(s.id) == false)
                || (s.role != ScreenSurface::Main && s.role != ScreenSurface::Extension))
            continue;
        m_settings.surfaces++;
        side += s.role == ScreenSurface::Extension ? 1 : 0;
        m_settings.surfacesPlaced = m_settings.surfacesPlaced && s.placed;
    }
    m_settings.surfacesPlaced = m_settings.surfacesPlaced && m_settings.surfaces > 0;
    m_settings.surfacesMixed = side > 0 && side < m_settings.surfaces;
    m_settings.surfaces = qMax(1, m_settings.surfaces);
    m_settings.screenLatencyMs = int(std::lround(latency));
    m_director.setSettings(m_settings);

    if (m_thread->isRunning())
    {
        RenderConfig config;
        config.serial = ++m_serial;
        config.settings = m_settings;
        config.logo = m_logo;
        // one picture for all who look at it: as large as the largest one needs
        for (const QSize &size : m_previewers)
            config.preview = config.preview.expandedTo(size);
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
            r.visible = takenState(m_screenOf.value(s.id)) == 0;
            r.maxOutput = s.outputLimit(visualVenue(m_venue).maxOutput);
            r.spread = spreadOf(s);
            config.surfaces << r;
        }
        for (QMap<int, VisualWindow *>::const_iterator it = m_popOuts.constBegin(); it != m_popOuts.constEnd(); ++it)
        {
            // straight and at full brightness: the monitor of the operator is no projector
            const ScreenSurface *s = m_scene->screen(it.key());
            RenderSurface r;
            r.id = -1 - s->id;
            r.window = it.value();
            r.previewAspect = s->width / s->height;
            r.faces = s->faces;
            r.spread = spreadOf(*s);
            config.surfaces << r;
        }
        m_thread->configure(config);
    }
    emit statusChanged();
}

QColor VisualManager::mainColour(const QImage &picture)
{
    if (picture.isNull())
        return QColor();
    const QImage small = picture.scaled(48, 48, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    double weight[24] = { }, x[24] = { }, y[24] = { }, sat[24] = { }, all = 0.0;
    for (int i = 0; i < small.width() * small.height(); i++)
    {
        const QColor c = small.pixelColor(i % small.width(), i / small.width());
        const double w = c.hsvSaturationF() * c.valueF();
        if (c.hsvHueF() < 0.0 || w < 0.08)
            continue;
        const int bin = qBound(0, int(c.hsvHueF() * 24.0), 23);
        weight[bin] += w;
        x[bin] += w * std::cos(2.0 * M_PI * c.hsvHueF());
        y[bin] += w * std::sin(2.0 * M_PI * c.hsvHueF());
        sat[bin] += w * c.hsvSaturationF();
        all += w;
    }
    // black and white covers have no colour
    if (all < 0.03 * small.width() * small.height())
        return QColor();
    int best = 0;
    auto around = [&weight](int i) { return weight[i] + 0.5 * (weight[(i + 1) % 24] + weight[(i + 23) % 24]); };
    for (int i = 1; i < 24; i++)
        if (around(i) > around(best))
            best = i;
    if (weight[best] <= 0.0)
        return QColor();
    double hue = std::atan2(y[best], x[best]) / (2.0 * M_PI);
    if (hue < 0.0)
        hue += 1.0;
    return QColor::fromHsvF(float(qBound(0.0, hue, 0.9999)), float(qBound(0.0, sat[best] / weight[best], 1.0)), 1.0f);
}

QImage VisualManager::loadLogo(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    // a vector file may be tiny and still has to be sharp
    const QSize size = reader.size();
    if (size.isValid() && (size.width() > 1024 || size.height() > 1024 || path.endsWith(".svg", Qt::CaseInsensitive)))
        reader.setScaledSize(size.scaled(1024, 1024, Qt::KeepAspectRatio));
    const QImage image = reader.read();
    return image.width() < 8 || image.height() < 8 ? QImage() : image;
}

SpreadScreen VisualManager::spreadOf(const ScreenSurface &s)
{
    SpreadScreen p;
    p.id = s.id;
    p.role = s.role;
    p.placed = s.placed;
    p.x = s.pos.x();
    p.y = s.pos.y();
    p.z = s.pos.z();
    p.width = s.width;
    p.height = s.height;
    return p;
}

void VisualManager::setPreviewWanted(QObject *who, bool wanted, const QSize &size)
{
    if (wanted == m_previewers.contains(who) && (wanted == false || m_previewers.value(who) == size))
        return;
    if (wanted && m_previewers.contains(who) == false)
        connect(who, &QObject::destroyed, this, [this](QObject *gone) { m_previewers.remove(gone); });
    if (wanted)
        m_previewers.insert(who, size);
    else
        m_previewers.remove(who);
    arrange();
}

void VisualManager::clearContents()
{
    m_scene->clear();
    m_director = VisualDirector();
    m_options = VisualOptions();
    slotSettings();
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
    if (takenState(m_screenOf.value(s.id)) > 0)
        return tr("a video plays on this display");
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
    for (const ScreenSurface &s : m_scene->screens())
    {
        // the first screen that needs somebody
        const QString issue = s.enabled ? screenIssue(s) : QString();
        if (issue.isEmpty())
            continue;
        text += QStringLiteral("  \u00b7  %1: %2").arg(s.name, issue);
        break;
    }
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
