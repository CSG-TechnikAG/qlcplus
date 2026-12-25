/*
  Q Light Controller Plus
  visualthread.h

  Draws the visuals on a thread of its own, so that neither the lights nor the
  user interface ever wait for a picture. The UI thread hands over plans and
  settings; the lock in between is only held to swap two pointers.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALTHREAD_H
#define VISUALTHREAD_H

#include <QImage>
#include <QList>
#include <QMutex>
#include <QPolygonF>
#include <QRectF>
#include <QSharedPointer>
#include <QThread>
#include <QWaitCondition>
#include <atomic>

#include "mmvisualsafety.h"
#include "visualspread.h"
#include "visualstage.h"

class QOffscreenSurface;
class QOpenGLContext;
class VisualRenderer;
class VisualWindow;

/** A surface as the renderer sees it. */
struct RenderSurface
{
    int id = 0;
    VisualWindow *window = NULL;
    QRectF region = QRectF(0, 0, 1, 1);     //!< part of the window
    QPolygonF corners;
    QList<QPolygonF> faces;
    double latencyMs = 0.0;
    double maxOutput = 1.0;
    bool visible = true;                    //!< false: fade out, somebody else needs the display
    SpreadScreen spread;                    //!< its place in the room
    double previewAspect = 0.0;             //!< > 0: window of the operator, the picture keeps this shape in it

    /** The pixels of the window this surface fills. */
    QRect area(const QSize &window) const;
};

struct RenderConfig
{
    quint32 serial = 0;
    QList<RenderSurface> surfaces;
    MusicMode::VisualSettings settings;
    int quality = MusicMode::QualityControl::High;
    QSize preview;                          //!< empty = nobody wants one
    double previewFps = 15.0;
    QImage logo;                            //!< of the operator, null = none
};

struct RenderStats
{
    double fps = 0.0;
    double target = 0.0;                    //!< refresh rate of the display that sets the pace
    double frameMs = 0.0;                   //!< work for one picture
    double headroom = 1.0;
    int quality = MusicMode::QualityControl::High;
    double apl = 0.0;
    int slowed = 0;                         //!< pictures in which a jump in brightness became a fade
    int late = 0;                           //!< pictures that came too late since the start
    int windows = 0;
    QList<double> windowFps;                //!< by window, in the order of the surfaces
};
Q_DECLARE_METATYPE(RenderStats)

class VisualThread final : public QThread
{
    Q_OBJECT

public:
    explicit VisualThread(QObject *parent = NULL);
    ~VisualThread();

    /** Create the context (UI thread) and start. */
    bool begin(QString *error = NULL);
    /** Stop drawing. Returns false if the thread hangs. */
    bool end();

    /** \a clockMs: time of the engine now. */
    void post(const MusicMode::VisualPlan &plan, qint64 clockMs);
    void configure(const RenderConfig &config);

    /** Milliseconds since the last finished picture, -1 = none yet. */
    double silentMs() const;

    /** For tests: the thread hangs for this long. */
    void stall(int ms) { m_stallMs = ms; }

signals:
    /** The thread does not use the windows of older configurations any more. */
    void configured(quint32 serial);
    void preview(const QImage &image);
    void statsChanged(const RenderStats &stats);
    void failed(const QString &error);

protected:
    void run() override;

private:
    struct Input
    {
        QList<MusicMode::VisualPlan> plans;
        QSharedPointer<RenderConfig> config;
        bool hasClock = false;
        double offsetMs = 0.0;              //!< clock of the engine - own clock
    };
    static double nowMs();
    void loop(VisualRenderer &renderer);

    QOpenGLContext *m_context;
    QOffscreenSurface *m_surface;
    QMutex m_mutex;
    QWaitCondition m_wake;
    Input m_input;
    std::atomic<bool> m_quit;
    std::atomic<double> m_beatMs;           //!< end of the last picture, -1 = none
    std::atomic<int> m_stallMs;
};

#endif // VISUALTHREAD_H
