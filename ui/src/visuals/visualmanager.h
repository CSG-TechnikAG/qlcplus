/*
  Q Light Controller Plus
  visualmanager.h

  Brings the visuals together: always follows the music of the Live Music
  widget, with its light show when it plans one, asks the Visual Director, keeps one window
  open per display that is in use, and watches over all of it.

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
#include <QScopedPointer>

#include "doc.h"
#include "mmtypes.h"
#include "mmvisualdirector.h"
#include "musicmodeengine.h"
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
    const MusicMode::VisualDirector &director() const { return m_director; }
    const RenderStats &stats() const { return m_stats; }

    /** OpenGL 3.3 is there. Without it there are no visuals; the lights go on. */
    bool isSupported() const;
    /** The song the visuals follow now, for the user. */
    QString musicText() const { return m_music; }
    /** They share the show of a Live Music widget (it need not be switched on). */
    bool followsLights() const;
    /** Screens with an open window. */
    int screensOnline() const;
    /** Why a screen shows nothing, empty = it is on. */
    QString screenIssue(const ScreenSurface &screen) const;
    Doc *doc() const { return m_doc; }
    /** One line for the user. */
    QString statusText() const;

    /** A control from the widget or the Music Data API. False: not one of the screens. */
    bool control(const QString &action, const QJsonValue &value);
    /** `visuals` of the show state in the Music Data API. */
    QJsonObject stateJson() const;

    /** A window of its own that shows what this one screen shows. It needs no
     *  display and no open screens, and it is not saved. */
    void setPopOut(int id, bool open);
    bool hasPopOut(int id) const { return m_popOuts.contains(id); }

    /** The colour a picture is remembered by. Invalid: it has none. */
    static QColor mainColour(const QImage &picture);
    /** Read a logo. Null: no picture that can be used. */
    static QImage loadLogo(const QString &path);

    /** Show a number on every display for a few seconds. */
    void identifyDisplays();
    /** Somebody wants to see small pictures (previewChanged). */
    void setPreviewWanted(QObject *who, bool wanted, const QSize &size = QSize(480, 270));

    void clearContents();
    bool saveXML(QXmlStreamWriter *doc) const { return m_scene->saveXML(doc); }
    bool loadXML(QXmlStreamReader &root) { return m_scene->loadXML(root); }

signals:
    void statusChanged();
    void previewChanged(const QImage &image);

public slots:
    /** \a who (a Video function) fills this display: the visuals fade out there
     *  and come back when it is done. */
    void setDisplayTaken(QObject *who, QScreen *screen, bool taken);

private slots:
    void slotSettings();
    void slotOperatorControl(const QString &action, const QJsonValue &value);
    void slotOwnFrame();
    void slotCloseVisuals();
    void slotEngineFrame(const MusicMode::VisualSnapshot &snapshot);
    void slotSceneChanged(bool edited);
    void slotScreenRemoved(QScreen *screen);
    void slotCheck();
    void slotConfigured(quint32 serial);

private:
    void followWidget();
    /** Somebody has screens or looks at the picture. */
    bool isUsed() const { return m_scene->screens().isEmpty() == false || m_previewers.isEmpty() == false; }
    void takeControls();
    void show(MusicMode::VisualSnapshot snapshot, MusicMode::FlashLedger &ledger);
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
    QMetaObject::Connection m_frames;       //!< its frames, only while somebody has screens
    MusicMode::VisualDirector m_director;
    MusicMode::VisualSettings m_settings;
    QImage m_logo;
    qint64 m_coverKey = 0;                  //!< cover whose colour is in the settings
    /** While the Live Music widget runs the classic engine, which plans no
     *  show: plans one for the same music, without lamps. */
    QScopedPointer<MusicMode::MusicModeEngine> m_own;
    QTimer *m_ownTimer;
    int m_consumer;
    QList<MusicMode::ControlCommand> m_ownControls;
    QString m_music;
    VisualOptions m_options;                //!< the ones in use
    int m_venue;

    VisualThread *m_thread;
    RenderStats m_stats;
    quint32 m_serial;
    QMap<QScreen *, VisualWindow *> m_windows;
    QMap<int, VisualWindow *> m_popOuts;    //!< id of a surface -> its preview window
    QString popOutTitle(const ScreenSurface &s) const;
    QHash<QScreen *, VisualCover *> m_covers;
    QHash<int, QScreen *> m_screenOf;       //!< id of a surface -> display that feeds it
    QMap<quint32, QList<VisualWindow *> > m_retired;    //!< deleted as soon as the thread has let go
    QMap<QObject *, QSize> m_previewers;    //!< who wants to see pictures, and how large
    struct Guest { QObject *who; QScreen *screen; qint64 sinceMs; };
    QList<Guest> m_guests;                  //!< videos that fill a display
    /** 0 = ours, 1 = fading out for a video, 2 = the video has it. */
    static SpreadScreen spreadOf(const ScreenSurface &screen);
    int takenState(QScreen *screen) const;
    /** A double click on the visuals closes them all: otherwise there is no
     *  way back to QLC+ when they cover the only display. */
    void closeOnDoubleClick(QObject *window);
    QString m_error;
    mutable int m_supported;                //!< -1 = not tested yet
    QString m_lastStatus;
};

#endif // VISUALMANAGER_H
