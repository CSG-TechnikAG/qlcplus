/*
  Q Light Controller Plus
  visualthread.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualthread.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QMap>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QSet>

#include <chrono>
#include <cmath>

#include "preview3d/preview3dopenglrenderer.h"
#include "visualrenderer.h"
#include "visualwindow.h"

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX) && QT_VERSION >= QT_VERSION_CHECK(6, 3, 0)
#include <QtGui/qopenglcontext_platform.h>
#endif

using namespace MusicMode;

/** No plan for this long: the show has stopped thinking. */
static const double kPlanTimeoutMs = 1000.0;

/** A preview is drawn with this many pixels at most: the screens come first. */
static const int kPreviewWidth = 1280;

QRect RenderSurface::area(const QSize &window) const
{
    if (previewAspect > 0.0)
    {
        const QSize size = QSizeF(previewAspect, 1.0).scaled(window, Qt::KeepAspectRatio).toSize();
        return QRect(QPoint((window.width() - size.width()) / 2, (window.height() - size.height()) / 2), size);
    }
    return QRect(int(region.x() * window.width()), int(region.y() * window.height()),
                 int(std::lround(region.width() * window.width())), int(std::lround(region.height() * window.height())));
}

VisualThread::VisualThread(QObject *parent)
    : QThread(parent)
    , m_context(NULL)
    , m_surface(NULL)
    , m_quit(false)
    , m_beatMs(-1.0)
    , m_stallMs(0)
{
    qRegisterMetaType<RenderStats>();
}

VisualThread::~VisualThread()
{
    end();
}

double VisualThread::nowMs()
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool VisualThread::begin(QString *error)
{
    if (isRunning())
        return true;
    const QSurfaceFormat format = Preview3DOpenGLRenderer::surfaceFormat();
    m_context = new QOpenGLContext();
    m_context->setFormat(format);
    if (m_context->create() == false)
    {
        if (error != NULL)
            *error = tr("This computer has no OpenGL 3.3");
        delete m_context;
        m_context = NULL;
        return false;
    }
    m_surface = new QOffscreenSurface();
    m_surface->setFormat(m_context->format());
    m_surface->create();
    m_context->moveToThread(this);
    m_quit = false;
    m_beatMs = -1.0;
    start(QThread::HighPriority);
    return true;
}

bool VisualThread::end()
{
    if (isRunning())
    {
        m_mutex.lock();
        m_quit = true;
        m_wake.wakeAll();
        m_mutex.unlock();
        // a software driver may need many seconds for the first shaders. The program must not
        // end before: it would take the driver away from below the thread
        if (wait(m_beatMs.load() < 0.0 ? 30000 : 3000) == false)
            return false;       // hangs in the driver: leave it alone, its memory as well
    }
    delete m_surface;
    m_surface = NULL;
    m_context = NULL;           // deleted by the thread
    return true;
}

void VisualThread::post(const VisualPlan &plan, qint64 clockMs)
{
    QMutexLocker lock(&m_mutex);
    if (m_input.plans.size() > 60)
        m_input.plans.removeFirst();
    m_input.plans << plan;
    m_input.offsetMs = double(clockMs) - nowMs();
    m_input.hasClock = true;
}

void VisualThread::configure(const RenderConfig &config)
{
    QSharedPointer<RenderConfig> copy(new RenderConfig(config));
    QMutexLocker lock(&m_mutex);
    m_input.config = copy;
    m_wake.wakeAll();
}

double VisualThread::silentMs() const
{
    const double last = m_beatMs.load();
    return last < 0.0 ? -1.0 : nowMs() - last;
}

void VisualThread::run()
{
    QString error = tr("The OpenGL context can not be used");
    {
        VisualRenderer renderer;
        if (m_context->makeCurrent(m_surface) && renderer.initialize(&error, &m_quit))
        {
            loop(renderer);
            if (m_context->makeCurrent(m_surface))
                renderer.shutdown();
        }
        else if (m_quit == false)
        {
            emit failed(error);
        }
    }
    m_context->doneCurrent();
    delete m_context;
}

/** Wait for the picture change of the display, or do not. Qt only knows one
 *  setting per window from its creation on; the pace has to move with the windows. */
static void setSwapInterval(QOpenGLContext *context, int interval)
{
#if defined(Q_OS_WIN)
    typedef int (__stdcall *SwapInterval)(int);
    static const SwapInterval set = reinterpret_cast<SwapInterval>(context->getProcAddress("wglSwapIntervalEXT"));
    if (set != NULL)
        set(interval);
#elif defined(Q_OS_LINUX) && QT_VERSION >= QT_VERSION_CHECK(6, 3, 0)
#if QT_CONFIG(xcb_glx_plugin)
    if (context->nativeInterface<QNativeInterface::QGLXContext>() != NULL)
    {
        typedef void *(*CurrentDisplay)();
        typedef unsigned long (*CurrentDrawable)();
        typedef void (*SwapInterval)(void *, unsigned long, int);
        static const CurrentDisplay display = reinterpret_cast<CurrentDisplay>(context->getProcAddress("glXGetCurrentDisplay"));
        static const CurrentDrawable drawable = reinterpret_cast<CurrentDrawable>(context->getProcAddress("glXGetCurrentDrawable"));
        static const SwapInterval set = reinterpret_cast<SwapInterval>(context->getProcAddress("glXSwapIntervalEXT"));
        if (display != NULL && drawable != NULL && set != NULL && display() != NULL && drawable() != 0)
            set(display(), drawable(), interval);
        return;
    }
#endif
#if QT_CONFIG(egl)
    if (const QNativeInterface::QEGLContext *egl = context->nativeInterface<QNativeInterface::QEGLContext>())
    {
        typedef unsigned int (*SwapInterval)(void *, int);
        static const SwapInterval set = reinterpret_cast<SwapInterval>(context->getProcAddress("eglSwapInterval"));
        if (set != NULL && egl->display() != NULL)
            set(egl->display(), interval);
    }
#endif
    Q_UNUSED(context)
    Q_UNUSED(interval)
#else
    Q_UNUSED(context)
    Q_UNUSED(interval)
#endif
}

/** A normal pause on Windows may take 15 ms, longer than a picture. */
static void exactWait(double ms)
{
    if (ms <= 0.0)
        return;
#if defined(Q_OS_WIN)
    static const HANDLE timer = CreateWaitableTimerExW(NULL, NULL, 0x2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,
                                                       TIMER_ALL_ACCESS);
    LARGE_INTEGER due;
    due.QuadPart = -LONGLONG(ms * 10000.0);
    if (timer != NULL && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE))
    {
        WaitForSingleObject(timer, DWORD(ms) + 50);
        return;
    }
#endif
    QThread::usleep(ulong(ms * 1000.0));
}

void VisualThread::loop(VisualRenderer &renderer)
{
    RenderConfig config;
    QMap<int, VisualStage> stages;          // by latency in ms
    VisualPlan last;
    bool hasPlan = false, timedOut = false;
    double offset = 0.0, planAt = nowMs();
    QualityControl quality;
    RenderStats stats;
    double statsAt = nowMs(), previewAt = -1e9, lastSwap = -1.0;
    int frames = 0;
    QHash<VisualWindow *, int> swaps;
    QHash<int, double> gains;               // surfaces come and go softly
    QHash<int, QString> heirs;              // the canvas every surface used last
    int compiled = 0;                       // worlds that are ready
    qint64 logoKey = QImage().cacheKey();
    QString previewKey;                     // the canvas the small pictures come from
    bool phrase = false;
    bool freeRunning = false;               // the driver does not wait for the display
    int early = 0;                          // pictures in a row that came too fast for it
    double nextAt = 0.0;
    double phraseBeat = 0.0;

    while (m_quit == false)
    {
        // --- what is new ---
        Input input;
        m_mutex.lock();
        std::swap(input, m_input);
        const bool idle = config.surfaces.isEmpty() && config.preview.isEmpty() && input.config.isNull();
        if (idle && m_quit == false)
            m_wake.wait(&m_mutex, 100);
        m_mutex.unlock();

        if (input.hasClock)
            offset = input.offsetMs;
        if (input.config.isNull() == false)
        {
            if (input.config->quality != config.quality)
                quality.reset(input.config->quality);
            config = *input.config;
            swaps.clear();
            if (config.logo.cacheKey() != logoKey)
            {
                logoKey = config.logo.cacheKey();
                renderer.setLogo(config.logo);
            }
            QHash<int, double> kept;
            for (const RenderSurface &s : config.surfaces)
                kept.insert(s.id, gains.value(s.id, 0.0));
            gains = kept;
            freeRunning = false;
            early = 0;
            emit configured(config.serial);
        }
        const double start = nowMs();
        for (const VisualPlan &plan : input.plans)
        {
            for (VisualStage &stage : stages)
                stage.take(plan);
            const double beatsPerPhrase = 8.0 * plan.beatsPerBar;
            phrase = phrase || std::floor(plan.beat / beatsPerPhrase) != std::floor(phraseBeat / beatsPerPhrase);
            phraseBeat = plan.beat;
            last = plan;
            hasPlan = true;
            timedOut = false;
            planAt = start;
        }
        if (idle)
        {
            m_beatMs = nowMs();
            continue;
        }
        // all worlds before the first picture: later that would be a hiccup. The driver remembers them for next time.
        while (compiled < SceneFamilyCount && m_quit == false)
        {
            renderer.prepare(compiled++);
            m_beatMs = nowMs();
        }
        if (hasPlan && start - planAt > kPlanTimeoutMs)
        {
            // nobody decides any more: dark first, then the emergency picture
            const bool dark = timedOut && start - planAt > kPlanTimeoutMs + 500.0;
            if (timedOut == false || (dark && last.output != OutPunt))
            {
                last.output = dark ? OutPunt : OutBlack;
                last.fadeSec = dark ? 0.5 : 0.4;
                last.nowMs = qint64(start + offset);
                last.running = false;
                last.jumped = false;
                last.accents.clear();
                for (VisualStage &stage : stages)
                    stage.take(last);
                timedOut = true;
            }
        }

        // --- windows ---
        QList<VisualWindow *> windows;
        for (const RenderSurface &s : config.surfaces)
            if (s.window != NULL && s.window->ready() && windows.contains(s.window) == false)
                windows << s.window;
        VisualWindow *pace = NULL;
        // a preview only sets the pace when it is alone
        for (bool previews : { false, true })
        {
            for (const RenderSurface &s : config.surfaces)
                if (windows.contains(s.window) && (s.previewAspect > 0.0) == previews
                        && (pace == NULL || (pace != s.window && s.window->refreshRate() > pace->refreshRate())))
                    pace = s.window;
            if (pace != NULL)
                break;
        }
        const double refresh = pace != NULL ? pace->refreshRate() : (windows.isEmpty() ? config.previewFps : 60.0);
        const double budget = 1000.0 / qMax(1.0, refresh);

        const int stall = m_stallMs.exchange(0);
        if (stall > 0)
            msleep(ulong(stall));

        // --- pictures: one for all surfaces that look the same ---
        const double scale = quality.level() == QualityControl::High ? 1.0 : (quality.level() == QualityControl::Medium ? 0.75 : 0.5);
        QSet<QString> used;
        QSet<int> latencies;
        QHash<int, QString> keyOf;
        QHash<int, QSize> wholeOf;          // screens that show the whole world, and how large
        m_context->makeCurrent(pace != NULL ? static_cast<QSurface *>(pace) : m_surface);
        auto draw = [&](double latency, const QSize &size, const RenderView &view = RenderView(), const QString &heir = QString(), const QString &own = QString())
        {
            const int ms = int(std::lround(latency - view.delayMs));
            latencies << ms;
            const QString key = QStringLiteral("%1/%2x%3/%4").arg(ms).arg(size.width()).arg(size.height()).arg(view.key())
                              + own;
            if (used.contains(key))
                return key;
            if (stages.contains(ms) == false)
            {
                stages.insert(ms, VisualStage());
                if (hasPlan)
                    stages[ms].take(last);
            }
            used << key;
            const QSize pixels = (QSizeF(size) * scale).toSize().expandedTo(QSize(16, 9));
            const double at = start + offset + budget + ms;
            const StageFrame frame = stages[ms].frame(at);
            if (renderer.render(key, pixels, frame, at, config.settings, view, heir))
            {
                const LimiterResult r = renderer.limits(key);
                stats.apl = r.apl;
                stats.slowed += r.slowed ? 1 : 0;
            }
            return key;
        };
        QList<SpreadScreen> room;
        QHash<int, int> roomOf;
        for (int i = 0; i < config.surfaces.size(); i++)
        {
            bool known = false;
            for (const SpreadScreen &k : room)
                known = known || k.id == config.surfaces.at(i).spread.id;
            if (known == false)
            {
                roomOf.insert(i, room.size());
                room << config.surfaces.at(i).spread;
            }
        }
        for (int i = 0; i < config.surfaces.size(); i++)
        {
            const RenderSurface &s = config.surfaces.at(i);
            if (windows.contains(s.window) == false)
                continue;
            QSize size = s.area(s.window->pixels()).size();
            if (s.previewAspect > 0.0 && size.width() > kPreviewWidth)
                size = QSize(kPreviewWidth, int(std::lround(kPreviewWidth / s.previewAspect)));
            RenderView view;
            if (s.previewAspect > 0.0 || room.size() < 2)
            {
                // a preview shows what its screen shows
                for (int k = 0; k < room.size(); k++)
                    if (room.at(k).id == s.spread.id && room.size() > 1)
                        view = spreadView(last.distribution, room, k, last.beat, 60.0 / qMax(40.0, last.bpm), last.transitionDrive >= 0.0, last.mods.djX);
            }
            else
            {
                view = spreadView(last.distribution, room, roomOf.value(i), last.beat, 60.0 / qMax(40.0, last.bpm), last.transitionDrive >= 0.0, last.mods.djX);
            }
            const QString key = draw(s.latencyMs, size.expandedTo(QSize(16, 9)), view, heirs.value(s.id),
                                     last.distribution == DistChase ? QStringLiteral("/s%1").arg(s.id) : QString());
            heirs.insert(s.id, key);
            keyOf.insert(i, key);
            if (view.key() == RenderView().key() && last.distribution != DistChase)
                wholeOf.insert(i, size);
        }
        const bool wantsPreview = config.preview.isEmpty() == false && start - previewAt >= 1000.0 / config.previewFps - 1.0;
        if (wantsPreview)
        {
            previewAt = start;
            // a picture of its own unless a screen shows the whole world at least as sharp: a side screen may
            // only have a part of it
            previewKey.clear();
            for (QHash<int, QString>::const_iterator it = keyOf.constBegin(); it != keyOf.constEnd() && previewKey.isEmpty(); ++it)
                if (wholeOf.value(it.key()).height() >= config.preview.height())
                    previewKey = it.value();
            if (previewKey.isEmpty())
                previewKey = draw(0.0, config.preview);
            const QImage image = renderer.grab(previewKey, config.preview);
            if (image.isNull() == false)
                emit preview(image);
        }
        if (windows.isEmpty() == false || wantsPreview)
        {
            // the preview comes less often than the screens and still goes on
            if (config.preview.isEmpty() == false && previewKey.isEmpty() == false)
            {
                used << previewKey;
                latencies << 0;
            }
            renderer.keepOnly(used);
        }
        for (QMap<int, VisualStage>::iterator it = stages.begin(); it != stages.end();)
            it = latencies.contains(it.key()) || windows.isEmpty() ? std::next(it) : stages.erase(it);

        // --- to the displays: the one that sets the pace comes last ---
        if (pace != NULL)
        {
            windows.removeAll(pace);
            windows << pace;
        }
        double work = nowMs() - start;
        for (VisualWindow *w : windows)
        {
            if (m_context->makeCurrent(w) == false)
                continue;
            const double t0 = nowMs();
            const QSize size = w->pixels();
            renderer.clearWindow(size);
            for (int i = 0; i < config.surfaces.size(); i++)
            {
                const RenderSurface &s = config.surfaces.at(i);
                if (s.window != w || keyOf.contains(i) == false)
                    continue;
                double &gain = gains[s.id];
                const double step = budget / 500.0;
                gain = qBound(0.0, gain + (s.visible ? step : -step), 1.0);
                renderer.present(keyOf.value(i), size, s.area(size), s.corners, s.faces, s.maxOutput * gain);
            }
            work += nowMs() - t0;
            setSwapInterval(m_context, w == pace ? 1 : 0);
            m_context->swapBuffers(w);
            // many drivers wait for the display in the next call, not in this one
            if (w == pace)
                m_context->functions()->glFinish();
            swaps[w]++;
        }

        double done = nowMs();
        if (windows.isEmpty())
        {
            const double rest = budget - (done - start);
            if (rest > 1.0)
                msleep(ulong(qMin(rest, 100.0)));
        }
        else
        {
            // a driver may be told to never wait for the display. One quick
            // picture proves nothing, it only fills the queue.
            early = lastSwap >= 0.0 && done - lastSwap < 0.5 * budget ? early + 1 : (freeRunning ? early : 0);
            if (freeRunning == false && early >= 12)
            {
                freeRunning = true;
                nextAt = done;
            }
            if (freeRunning)
            {
                nextAt = qMax(nextAt + budget, done - budget);
                exactWait(nextAt - done);
                done = nowMs();
            }
            if (lastSwap >= 0.0 && done - lastSwap > 1.6 * budget)
                stats.late++;
            lastSwap = done;
            const double bars = last.beat / qMax(1, last.beatsPerBar);
            quality.update(work, budget, bars, phrase || last.running == false, config.settings);
            phrase = false;
        }
        m_beatMs = nowMs();

        frames++;
        stats.frameMs += (work - stats.frameMs) * 0.1;
        if (done - statsAt >= 1000.0)
        {
            const double seconds = (done - statsAt) / 1000.0;
            stats.fps = frames / seconds;
            stats.target = refresh;
            stats.quality = quality.level();
            stats.headroom = quality.headroom();
            stats.windows = windows.size();
            stats.windowFps.clear();
            QList<VisualWindow *> listed;
            for (const RenderSurface &s : config.surfaces)
            {
                if (s.window == NULL || listed.contains(s.window))
                    continue;
                listed << s.window;
                stats.windowFps << swaps.value(s.window) / seconds;
            }
            swaps.clear();
            frames = 0;
            statsAt = done;
            emit statsChanged(stats);
        }
    }
}
