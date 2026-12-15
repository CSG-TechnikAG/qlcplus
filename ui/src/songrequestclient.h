/*
  Q Light Controller Plus
  songrequestclient.h

  HTTP + WebSocket client for the SongRequest local API.

  Licensed under the Apache License, Version 2.0
*/

#ifndef SONGREQUESTCLIENT_H
#define SONGREQUESTCLIENT_H

#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

#include "livemusicengine.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class QWebSocket;

/** @addtogroup ui UI
 * @{
 */

class SongRequestClient final : public QObject
{
    Q_OBJECT

public:
    enum Status
    {
        Disabled = 0,   //!< Not configured or explicitly disabled
        Connecting,     //!< A status request is in flight
        Connected,      //!< Last status request succeeded
        Disconnected    //!< Last status request failed
    };
    Q_ENUM(Status)

    static SongRequestClient *instance();

    void loadSettings();
    void configure(bool enabled, const QString &url, const QString &token);
    bool enabled() const;
    bool isConfigured() const;
    QString baseUrl() const;
    QString token() const;

    Status status() const;
    QString statusText() const;
    QString lastError() const;

    /** Validate the current connection immediately. */
    void connectNow();

    /** Fetch the SongRequest library. Results arrive through libraryReady(). */
    void fetchLibrary(const QString &query = QString());

    /** Start/stop live playback tracking for the Live Music widget. */
    void startLiveTracking();
    void stopLiveTracking();
    bool liveTracking() const;
    void setLivePollInterval(int milliseconds);

    /** Trigger an immediate player refresh. */
    void requestPlayerNow();

    /** Latest player snapshot (also updated while live tracking is active). */
    LiveMusic::Playback playerState() const;

    /** Cached thumbnail for a song key, or a null image when unavailable. */
    QImage thumbnail(const QString &songKey) const;

    /** Playback transport controls (SongRequest local API protocol). */
    void playPause();
    void next();
    void previous();
    void stopPlayback();
    void toggleRepeat();
    void seek(double normalizedPosition);
    void setVolume(double volume);

    /** Extract the song array from the different response shapes used by the
     *  SongRequest API. */
    static QJsonArray songsFromResponse(const QJsonObject &root);

signals:
    void statusChanged();
    void libraryReady(const QJsonArray &songs);
    void requestFailed(const QString &message);

    /** Emitted for every fast player poll/event while live tracking is active. */
    void playerChanged(const LiveMusic::Playback &playback);

    /** Emitted when a song's BPM/drop/part analysis becomes available.
     *  The payload may have no analysis (bpm == 0) if the analysis failed;
     *  the show engine then falls back to a safe internal tempo. */
    void songAnalysisReady(const QString &songKey, const LiveMusic::Song &song);

    /** Emitted when song metadata (thumbnail, genre, etc.) was resolved. */
    void songMetadataReady(const QString &songKey, const QJsonObject &metadata);

    /** Emitted when a song thumbnail has been loaded (null image = none). */
    void thumbnailReady(const QString &songKey, const QImage &thumbnail);

private slots:
    void slotStatusFinished();
    void slotLibraryFinished();
    void slotPoll();
    void slotLivePoll();
    void slotPlayerFinished();
    void slotAnalysisFinished();
    void slotSocketConnected();
    void slotSocketDisconnected();
    void slotSocketTextMessageReceived(const QString &message);
    void slotReconnectTimeout();

private:
    void requestStatus(bool showConnecting);
    void requestPlayer();
    void updateFromPlayerRoot(const QJsonObject &root);
    void requestSongAnalysis(const QString &songKey, const QJsonObject &current);
    void issueAnalysisRequest();
    void requestSongMetadata(const QString &songKey, const QJsonObject &current);
    void resolveThumbnail(const QString &songKey, const QJsonObject &metadata,
                          const QJsonObject &current);
    void requestThumbnailById(const QString &songKey, const QString &videoId,
                              const QUrl &fallbackUrl = QUrl());
    void requestThumbnailUrl(const QString &songKey, const QUrl &url);
    void publishThumbnail(const QString &songKey, const QByteArray &data);
    void postPlayerCommand(const QString &path, const QJsonObject &body);
    void postCommand(const QString &command, const QJsonObject &arguments,
                     std::function<void(const QJsonObject &)> callback = nullptr);
    void openSocket();
    void closeSocket();
    void scheduleSocketReconnect();
    QUrl apiUrl(const QString &path) const;
    void mergeSongMetadata(LiveMusic::Song &song, const QJsonObject &metadata) const;
    static QJsonObject unwrapCommandResult(const QJsonObject &root);
    static QString songKeyFromCurrent(const QJsonObject &current);
    static QString videoIdFromCurrent(const QJsonObject &current);
    static LiveMusic::Playback playerFromJson(const QJsonObject &root);
    static LiveMusic::Song analysisFromJson(const QString &songKey,
                                            const QJsonObject &root,
                                            const QJsonObject &current);
    explicit SongRequestClient(QObject *parent = nullptr);
    static SongRequestClient *s_instance;

    QNetworkAccessManager *m_network;
    QTimer *m_pollTimer;
    QTimer *m_playerTimer;
    QTimer *m_reconnectTimer;
    QWebSocket *m_socket;
    QNetworkReply *m_statusReply;
    QNetworkReply *m_libraryReply;
    QNetworkReply *m_playerReply;
    QNetworkReply *m_analysisReply;
    QNetworkReply *m_metadataReply;
    QNetworkReply *m_thumbnailReply;
    QNetworkReply *m_thumbnailCommandReply;

    bool m_enabled;
    QString m_baseUrl;
    QString m_token;
    Status m_status;
    QString m_lastError;

    bool m_liveTracking;
    int m_livePollInterval;
    QString m_liveSongKey;
    QString m_analysisSongKey;
    int m_analysisStage;
    QJsonObject m_analysisCurrent;
    QJsonObject m_currentMetadata;
    QString m_metadataSongKey;
    QString m_thumbnailSongKey;
    bool m_playerRequestPending;
    bool m_socketSubscribed;
    LiveMusic::Playback m_playerState;
    QHash<QString, LiveMusic::Song> m_analysisCache;
    QHash<QString, QJsonObject> m_metadataCache;
    QHash<QString, QImage> m_thumbnailCache;
};

/** @} */

#endif // SONGREQUESTCLIENT_H
