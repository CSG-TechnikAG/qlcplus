/*
  Q Light Controller Plus
  musicdataserver.h

  Music Data API v1 hub (see MUSIC-MODE-API.md): hosts the HTTP + WebSocket
  ingest server, owns the SourceRegistry shared by all Live Music widgets,
  feeds the legacy SongRequest pull client and the local QLC+ audio input
  as sources, distributes live events/controls to the widgets and
  publishes the show state back to subscribed clients.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICDATASERVER_H
#define MUSICDATASERVER_H

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>

#include "livemusicengine.h"
#include "mmsources.h"
#include "mmpackage.h"

class QTcpServer;
class QTcpSocket;
class QTimer;
class QWebSocket;
class QWebSocketServer;
class AudioCapture;
class Doc;

class MusicDataServer final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(MusicDataServer)

public:
    static MusicDataServer *instance();
    ~MusicDataServer();

    /** Monotonic milliseconds used by all music mode timestamps. */
    qint64 nowMs() const;

    MusicMode::SourceRegistry &registry() { return m_registry; }
    const MusicMode::SourceRegistry &registry() const { return m_registry; }

    /*********************************************************************
     * Server settings (QSettings "musicdata/...")
     *********************************************************************/
public:
    void loadSettings();
    void configure(bool enabled, const QString &bind, quint16 port, const QString &token);
    bool enabled() const { return m_enabled; }
    QString bindAddress() const { return m_bind; }
    quint16 port() const { return m_port; }
    QString token() const { return m_token; }
    bool isListening() const;
    QString errorString() const { return m_error; }
    int clientCount() const { return m_clients.size(); }

    /*********************************************************************
     * Consumers (Live Music widgets)
     *********************************************************************/
public:
    /** Register a consumer; it receives events/controls from now on. */
    int attachConsumer();
    void detachConsumer(int consumer);
    /** Live events and operator controls since the consumer's last call. */
    QList<MusicMode::LiveEvent> takeEvents(int consumer);
    QList<MusicMode::ControlCommand> takeControls(int consumer);

    /** Local QLC+ audio input as T0 source (reference counted). */
    void requestLocalAudio(Doc *doc, bool enable);
    MusicMode::LiveFeatures localFeatures() const;

    /** Show state of the active widget, published as `show.state` (5 Hz). */
    void publishShowState(const QJsonObject &state, const QJsonObject &musical);
    /** Last published show state (empty when no widget runs Music Mode). */
    /** The state of the lights and, as `visuals`, that of the screens. */
    QJsonObject showState() const;
    void setVisualState(const QJsonObject &visuals) { m_visualState = visuals; }

    /** Inject a control from the local UI (same path as the API). */
    void postControl(const QString &action, const QJsonValue &value);

    /*********************************************************************
     * Imported song packages (.smpkg) used for tracks played live
     *********************************************************************/
public:
    /** Add/replace an imported song; tracks of live sources that match it
     *  (id, alternative id, or artist + title + duration) use its analysis. */
    void libraryAdd(const MusicMode::SongPackage &pkg);
    void libraryRemove(const QString &packagePath);
    void libraryClear();
    int libraryCount() const { return m_library.count(); }
    /** Package path matched to a live track id ("" if none). */
    QString libraryMatchFor(const QString &trackId) const { return m_libraryMatched.value(trackId); }

signals:
    void sourcesChanged();
    /** A live track was matched to an imported package. */
    void libraryMatched(const QString &trackId, const QString &packagePath);
    void statusChanged();

    /*********************************************************************
     * Internals
     *********************************************************************/
private:
    explicit MusicDataServer(QObject *parent = NULL);

    void start();
    void stop();
    void pump();
    void matchLibrary();
    void handleHttp(QTcpSocket *socket, const QByteArray &head, const QByteArray &body);
    void sendHttp(QTcpSocket *socket, int status, const QJsonObject &obj,
                  const QByteArray &extraHeaders = QByteArray());
    bool authorized(const QHash<QByteArray, QByteArray> &headers, const QString &query) const;
    void handleTextMessage(QWebSocket *ws, const QString &message);
    void sendJson(QWebSocket *ws, const QJsonObject &obj);
    QJsonObject stateJson() const;

private slots:
    void slotNewConnection();
    void slotSocketReadyRead();
    void slotWsConnection();
    void slotWsDisconnected();
    void slotTimer();
    void slotLegacyPlayer(const LiveMusic::Playback &playback);
    void slotLegacyAnalysis(const QString &songKey, const LiveMusic::Song &song);
    void slotAudioData(double *bands, int size, double maxMagnitude, quint32 power);
    void slotAudioBeat(int bpm);

private:
    static MusicDataServer *s_instance;

    MusicMode::SourceRegistry m_registry;
    MusicMode::TrackLibrary m_library;
    QHash<QString, QString> m_libraryMatched;   //!< live track id -> package path ("" = none)
    QElapsedTimer m_clock;

    bool m_enabled;
    QString m_bind;
    quint16 m_port;
    QString m_token;
    QString m_error;
    QTcpServer *m_tcp;
    QWebSocketServer *m_ws;
    QTimer *m_timer;
    QHash<QTcpSocket *, QByteArray> m_pending;

    struct Client
    {
        Client() : subscribed(false), lastPingMs(0) { }
        QString sourceId;
        bool subscribed;
        qint64 lastPingMs;
    };
    QHash<QWebSocket *, Client> m_clients;

    // consumers
    QHash<int, qint64> m_eventCursor;
    QHash<int, qint64> m_controlCursor;
    int m_nextConsumer;
    QList<QPair<qint64, MusicMode::LiveEvent> > m_eventLog;
    QList<QPair<qint64, MusicMode::ControlCommand> > m_controlLog;
    qint64 m_eventSeq, m_controlSeq;

    // show state
    QJsonObject m_showState;
    QJsonObject m_visualState;
    QJsonObject m_musicalState;
    qint64 m_lastShowStateMs;
    QSet<QString> m_requestedAnalysis;

    // legacy SongRequest source
    LiveMusic::Playback m_legacyPlayback;
    LiveMusic::Song m_legacySong;
    QElapsedTimer m_legacyClock;
    bool m_legacyActive;

    // local audio
    QPointer<AudioCapture> m_capture;
    int m_audioRefs;
    MusicMode::LiveFeatures m_local;
    double m_prevLow, m_prevMid, m_prevHigh;
    double m_peakPower;
    double m_localBpm;
    qint64 m_lastLocalBeatMs;
};

#endif // MUSICDATASERVER_H
