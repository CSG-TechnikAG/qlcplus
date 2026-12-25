/*
  Q Light Controller Plus
  visualmanager.h

  Brings the visuals together: listens to the Live Music widget that runs the
  show, asks the Visual Director, keeps one window open per display that is
  in use, and watches over all of it.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALMANAGER_H
#define VISUALMANAGER_H

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QMap>
#include <QObject>
#include <QPointer>

#include "doc.h"
#include "mmvisualdirector.h"
#include "screenscene.h"
#include "visualthread.h"

class QScreen;
class QTimer;
class VCLiveMusic;
class VisualCover;
class VisualWindow;

class VisualManager final : public QObject
{
    Q_OBJECT

public:
    VisualManager(Doc *doc, QObject *parent = NULL);
    ~VisualManager();
    static VisualManager *instance() { return s_instance; }

    ScreenScene *scene() const { return m_scene; }
    const MusicMode::VisualPlan &plan() const { return m_director.plan(); }
    const RenderStats &stats() const { return m_stats; }

    /** OpenGL 3.3 is there. Without it there are no visuals; the lights go on. */
    bool isSupported() const;
    /** Screens with an open window. */
    int screensOnline() const;
    /** Why a screen shows nothing, empty = it is on. */
    QString screenIssue(const ScreenSurface &screen) const;
    /** One line for the user. */
    QString statusText() const;

    /** Show a number on every display for a few seconds. */
    void identifyDisplays();
    /** Somebody wants to see small pictures (previewChanged). */
    void setPreviewWanted(QObject *who, bool wanted);

    void clearContents();
    bool saveXML(QXmlStreamWriter *doc) const { return m_scene->saveXML(doc); }
    bool loadXML(QXmlStreamReader &root) { return m_scene->loadXML(root); }

signals:
    void statusChanged();
    void previewChanged(const QImage &image);

private slots:
    void slotEngineFrame(const MusicMode::VisualSnapshot &snapshot);
    void slotSceneChanged(bool edited);
    void slotScreenRemoved(QScreen *screen);
    void slotCheck();
    void slotConfigured(quint32 serial);

private:
    void followWidget();
    /** Open and close windows, tell the render thread. */
    void arrange();
    bool operate() const { return m_doc->mode() == Doc::Operate; }
    void closeWindow(VisualWindow *window);
    void watch();

    static VisualManager *s_instance;

    Doc *m_doc;
    ScreenScene *m_scene;
    QTimer *m_timer;
    QPointer<VCLiveMusic> m_widget;
    MusicMode::VisualDirector m_director;
    MusicMode::VisualSettings m_settings;
    MusicMode::FlashLedger m_ownLedger;     //!< while no show runs
    int m_venue;

    VisualThread *m_thread;
    RenderStats m_stats;
    quint32 m_serial;
    QMap<QScreen *, VisualWindow *> m_windows;
    QHash<QScreen *, VisualCover *> m_covers;
    QHash<int, QScreen *> m_screenOf;       //!< id of a surface -> display that feeds it
    QMap<quint32, QList<VisualWindow *> > m_retired;    //!< deleted as soon as the thread has let go
    QList<QObject *> m_previewers;
    QString m_error;
    mutable int m_supported;                //!< -1 = not tested yet
    QString m_lastStatus;
};

#endif // VISUALMANAGER_H
