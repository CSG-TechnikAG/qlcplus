/*
  Q Light Controller Plus
  songrequestclient.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QAbstractSocket>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaType>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QWebSocket>
#include <QtMath>

#include "songrequestclient.h"

#define SETTINGS_ENABLED "SongRequest/enabled"
#define SETTINGS_URL     "SongRequest/url"
#define SETTINGS_TOKEN   "SongRequest/token"
#define DEFAULT_URL      "http://127.0.0.1:8730"

static double clampUnit(double value)
{
    return qBound(0.0, value, 1.0);
}

SongRequestClient *SongRequestClient::s_instance = NULL;

SongRequestClient *SongRequestClient::instance()
{
    if (s_instance == NULL)
        s_instance = new SongRequestClient();
    return s_instance;
}

SongRequestClient::SongRequestClient(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
    , m_pollTimer(new QTimer(this))
    , m_playerTimer(new QTimer(this))
    , m_reconnectTimer(new QTimer(this))
    , m_socket(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
    , m_statusReply(NULL)
    , m_libraryReply(NULL)
    , m_playerReply(NULL)
    , m_analysisReply(NULL)
    , m_metadataReply(NULL)
    , m_thumbnailReply(NULL)
    , m_thumbnailCommandReply(NULL)
    , m_enabled(false)
    , m_baseUrl(DEFAULT_URL)
    , m_status(Disabled)
    , m_liveTracking(false)
    , m_livePollInterval(1000)
    , m_analysisStage(0)
    , m_playerRequestPending(false)
    , m_socketSubscribed(false)
{
    qRegisterMetaType<LiveMusic::Playback>("LiveMusic::Playback");
    qRegisterMetaType<LiveMusic::Song>("LiveMusic::Song");

    m_pollTimer->setInterval(5000);
    connect(m_pollTimer, &QTimer::timeout, this, &SongRequestClient::slotPoll);

    m_playerTimer->setInterval(m_livePollInterval);
    connect(m_playerTimer, &QTimer::timeout, this, &SongRequestClient::slotLivePoll);

    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(2000);
    connect(m_reconnectTimer, &QTimer::timeout,
            this, &SongRequestClient::slotReconnectTimeout);

    connect(m_socket, &QWebSocket::connected,
            this, &SongRequestClient::slotSocketConnected);
    connect(m_socket, &QWebSocket::disconnected,
            this, &SongRequestClient::slotSocketDisconnected);
    connect(m_socket, &QWebSocket::textMessageReceived,
            this, &SongRequestClient::slotSocketTextMessageReceived);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    connect(m_socket, &QWebSocket::errorOccurred,
            this, [this](QAbstractSocket::SocketError)
    {
        if (m_liveTracking == true)
            scheduleSocketReconnect();
    });
#else
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error),
            this, [this](QAbstractSocket::SocketError)
    {
        if (m_liveTracking == true)
            scheduleSocketReconnect();
    });
#endif
}

void SongRequestClient::loadSettings()
{
    QSettings settings;
    m_enabled = settings.value(SETTINGS_ENABLED, false).toBool();
    m_baseUrl = settings.value(SETTINGS_URL, DEFAULT_URL).toString().trimmed();
    m_token = settings.value(SETTINGS_TOKEN).toString();

    if (isConfigured() == true)
    {
        m_status = Connecting;
        m_pollTimer->start();
        if (m_liveTracking == true)
        {
            m_playerTimer->start(m_livePollInterval);
            openSocket();
        }
        QTimer::singleShot(0, this, &SongRequestClient::connectNow);
    }
    else
    {
        m_status = Disabled;
        m_pollTimer->stop();
    }
    emit statusChanged();
}

void SongRequestClient::configure(bool enabled, const QString &url, const QString &token)
{
    closeSocket();
    m_reconnectTimer->stop();

    if (m_statusReply != NULL) { m_statusReply->abort(); m_statusReply = NULL; }
    if (m_libraryReply != NULL) { m_libraryReply->abort(); m_libraryReply = NULL; }
    if (m_playerReply != NULL) { m_playerReply->abort(); m_playerReply = NULL; }
    if (m_analysisReply != NULL) { m_analysisReply->abort(); m_analysisReply = NULL; }
    if (m_metadataReply != NULL) { m_metadataReply->abort(); m_metadataReply = NULL; }
    if (m_thumbnailReply != NULL) { m_thumbnailReply->abort(); m_thumbnailReply = NULL; }
    if (m_thumbnailCommandReply != NULL) { m_thumbnailCommandReply->abort(); m_thumbnailCommandReply = NULL; }

    m_enabled = enabled;
    m_baseUrl = url.trimmed();
    m_token = token;

    m_playerRequestPending = false;
    m_socketSubscribed = false;
    m_liveSongKey.clear();
    m_analysisSongKey.clear();
    m_analysisStage = 0;
    m_currentMetadata = QJsonObject();
    m_playerState = LiveMusic::Playback();

    QSettings settings;
    settings.setValue(SETTINGS_ENABLED, m_enabled);
    settings.setValue(SETTINGS_URL, m_baseUrl);
    settings.setValue(SETTINGS_TOKEN, m_token);

    if (isConfigured() == false)
    {
        m_status = Disabled;
        m_lastError.clear();
        m_pollTimer->stop();
        m_playerTimer->stop();
        emit statusChanged();
        return;
    }

    m_status = Connecting;
    m_lastError.clear();
    m_pollTimer->start();
    if (m_liveTracking)
    {
        m_playerTimer->start(m_livePollInterval);
        openSocket();
    }
    emit statusChanged();
    QTimer::singleShot(0, this, &SongRequestClient::connectNow);
}

bool SongRequestClient::enabled() const
{
    return m_enabled;
}

bool SongRequestClient::isConfigured() const
{
    return m_enabled && m_baseUrl.isEmpty() == false;
}

QString SongRequestClient::baseUrl() const
{
    return m_baseUrl;
}

QString SongRequestClient::token() const
{
    return m_token;
}

SongRequestClient::Status SongRequestClient::status() const
{
    return m_status;
}

QString SongRequestClient::statusText() const
{
    switch (m_status)
    {
    case Connected: return tr("SongRequest connected");
    case Connecting: return tr("Connecting to SongRequest...");
    case Disconnected: return tr("SongRequest disconnected");
    case Disabled:
    default: return tr("SongRequest not configured");
    }
}

QString SongRequestClient::lastError() const
{
    return m_lastError;
}

void SongRequestClient::connectNow()
{
    requestStatus(true);
}

QUrl SongRequestClient::apiUrl(const QString &path) const
{
    QString base = m_baseUrl.trimmed();
    while (base.endsWith('/'))
        base.chop(1);
    return QUrl(base + path);
}

void SongRequestClient::requestStatus(bool showConnecting)
{
    if (isConfigured() == false)
    {
        if (m_status != Disabled)
        {
            m_status = Disabled;
            emit statusChanged();
        }
        return;
    }
    if (m_statusReply != NULL)
        return;

    if (showConnecting == true && m_status != Connected)
    {
        m_status = Connecting;
        emit statusChanged();
    }

    QNetworkRequest request(apiUrl("/api/v1/status"));
    request.setTransferTimeout(8000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    m_statusReply = m_network->get(request);
    connect(m_statusReply, &QNetworkReply::finished,
            this, &SongRequestClient::slotStatusFinished);
}

void SongRequestClient::slotStatusFinished()
{
    if (sender() != m_statusReply || m_statusReply == NULL)
        return;

    QNetworkReply *reply = m_statusReply;
    m_statusReply = NULL;

    const QByteArray body = reply->readAll();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError || httpStatus >= 400)
    {
        m_status = Disconnected;
        m_lastError = reply->error() == QNetworkReply::NoError
                    ? tr("SongRequest returned HTTP %1").arg(httpStatus)
                    : reply->errorString();
    }
    else
    {
        m_status = Connected;
        m_lastError.clear();

        QJsonParseError parseError;
        const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error == QJsonParseError::NoError && json.isObject())
        {
            const QJsonObject root = json.object();
            if (root.value("player").isObject())
                updateFromPlayerRoot(root.value("player").toObject());
        }
    }

    reply->deleteLater();
    emit statusChanged();
}

void SongRequestClient::slotPoll()
{
    if (isConfigured() == true)
        requestStatus(false);
}

void SongRequestClient::fetchLibrary(const QString &query)
{
    if (isConfigured() == false)
    {
        emit requestFailed(tr("SongRequest is not configured."));
        return;
    }
    if (m_libraryReply != NULL)
    {
        m_libraryReply->abort();
        m_libraryReply = NULL;
    }

    QUrl url = apiUrl("/api/v1/songs");
    QUrlQuery q;
    q.addQueryItem("source", "library");
    q.addQueryItem("limit", "1000");
    if (query.trimmed().isEmpty() == false)
        q.addQueryItem("q", query.trimmed());
    url.setQuery(q);

    QNetworkRequest request(url);
    request.setTransferTimeout(15000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    m_libraryReply = m_network->get(request);
    connect(m_libraryReply, &QNetworkReply::finished,
            this, &SongRequestClient::slotLibraryFinished);
}

void SongRequestClient::slotLibraryFinished()
{
    if (sender() != m_libraryReply || m_libraryReply == NULL)
        return;

    QNetworkReply *reply = m_libraryReply;
    m_libraryReply = NULL;
    const QByteArray body = reply->readAll();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError || httpStatus >= 400)
    {
        m_lastError = reply->error() == QNetworkReply::NoError
                    ? tr("SongRequest returned HTTP %1").arg(httpStatus)
                    : reply->errorString();
        emit requestFailed(m_lastError);
        reply->deleteLater();
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        emit requestFailed(tr("Invalid SongRequest library response: %1").arg(parseError.errorString()));
        reply->deleteLater();
        return;
    }

    QJsonArray songs;
    if (json.isArray())
        songs = json.array();
    else if (json.isObject())
        songs = songsFromResponse(json.object());

    reply->deleteLater();
    emit libraryReady(songs);
}

/*****************************************************************************
 * Live tracking (WebSocket events + HTTP fallback)
 *****************************************************************************/

void SongRequestClient::openSocket()
{
    if (isConfigured() == false || m_liveTracking == false)
        return;
    if (m_socket->state() == QAbstractSocket::ConnectedState
            || m_socket->state() == QAbstractSocket::ConnectingState)
        return;

    QUrl url = apiUrl("/api/v1/ws");
    if (url.scheme() == "http")
        url.setScheme("ws");
    else if (url.scheme() == "https")
        url.setScheme("wss");
    if (m_token.isEmpty() == false)
    {
        QUrlQuery query(url);
        query.addQueryItem("token", m_token);
        url.setQuery(query);
    }

    QNetworkRequest request(url);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    m_socketSubscribed = false;
    m_socket->open(request);
}

void SongRequestClient::closeSocket()
{
    m_socketSubscribed = false;
    if (m_socket->state() != QAbstractSocket::UnconnectedState)
        m_socket->close();
}

void SongRequestClient::scheduleSocketReconnect()
{
    if (m_liveTracking == false || isConfigured() == false)
        return;
    if (m_reconnectTimer->isActive() == false)
        m_reconnectTimer->start();
}

void SongRequestClient::slotReconnectTimeout()
{
    if (m_liveTracking == true)
        openSocket();
}

void SongRequestClient::slotSocketConnected()
{
    m_reconnectTimer->stop();
    m_socketSubscribed = true;

    // Ask for the relevant live events explicitly. The SongRequest API sends
    // all events by default, but an explicit subscription also keeps protocol
    // negotiation clear if defaults change.
    const QJsonArray events = QJsonArray::fromStringList(
                QStringList() << "player.progress" << "nowPlayingUpdate"
                              << "queue.updated" << "queueUpdate"
                              << "lyricsUpdate" << "songAnalysisUpdate"
                              << "songAnalysisProgress");
    QJsonObject subscribe;
    subscribe.insert("type", "subscribe");
    subscribe.insert("events", events);
    m_socket->sendTextMessage(QString::fromUtf8(
                                  QJsonDocument(subscribe).toJson(QJsonDocument::Compact)));

    requestPlayerNow();
}

void SongRequestClient::slotSocketDisconnected()
{
    m_socketSubscribed = false;
    if (m_liveTracking == true)
        scheduleSocketReconnect();
}

void SongRequestClient::slotSocketTextMessageReceived(const QString &message)
{
    QJsonParseError parseError;
    const QJsonDocument json = QJsonDocument::fromJson(message.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || json.isObject() == false)
        return;

    const QJsonObject root = json.object();
    const QString type = root.value("type").toString();
    if (type != "event")
        return;

    const QString event = root.value("event").toString(
                root.value("eventName").toString());
    const QJsonObject data = root.value("data").toObject();

    if (event == "player.progress")
    {
        if (data.value("player").isObject())
        {
            updateFromPlayerRoot(data.value("player").toObject());
        }
        else if (data.contains("isPlaying") || data.contains("currentTime")
                 || data.contains("current") || data.contains("volume"))
        {
            // Some SongRequest versions publish a partial progress object.
            // Apply what we can immediately and fetch the full snapshot.
            if (data.contains("isPlaying"))
                m_playerState.playing = data.value("isPlaying").toBool();
            if (data.contains("isPlaybackActive"))
                m_playerState.active = data.value("isPlaybackActive").toBool();
            if (data.contains("currentTime"))
                m_playerState.position = data.value("currentTime").toDouble();
            if (data.contains("totalTime"))
                m_playerState.duration = data.value("totalTime").toDouble();
            if (data.contains("volume"))
                m_playerState.volume = clampUnit(data.value("volume").toDouble(1.0));
            emit playerChanged(m_playerState);
        }
        requestPlayerNow();
    }
    else if (event == "nowPlayingUpdate" || event == "queue.updated"
             || event == "queueUpdate")
    {
        requestPlayerNow();
    }
    else if (event == "songAnalysisUpdate" || event == "songAnalysisProgress")
    {
        if (data.value("bpm").toDouble() > 20.0)
        {
            const QString key = m_liveSongKey;
            const QJsonObject current = m_analysisCurrent;
            LiveMusic::Song song = analysisFromJson(key, data, current);
            mergeSongMetadata(song, m_currentMetadata);
            if (song.hasAnalysis())
            {
                m_analysisCache.insert(key, song);
                emit songAnalysisReady(key, song);
            }
        }
    }
}

void SongRequestClient::startLiveTracking()
{
    if (m_liveTracking == false)
        m_liveSongKey.clear();
    m_liveTracking = true;
    if (isConfigured() == false)
    {
        LiveMusic::Playback playback;
        emit playerChanged(playback);
        return;
    }

    m_reconnectTimer->stop();
    m_playerTimer->start(m_livePollInterval);
    openSocket();
    requestPlayerNow();
}

void SongRequestClient::stopLiveTracking()
{
    m_liveTracking = false;
    m_liveSongKey.clear();
    m_playerTimer->stop();
    m_reconnectTimer->stop();
    closeSocket();
    if (m_playerReply != NULL)
    {
        m_playerReply->abort();
        m_playerReply = NULL;
    }
    if (m_analysisReply != NULL)
    {
        m_analysisReply->abort();
        m_analysisReply = NULL;
    }
    m_playerRequestPending = false;
}

bool SongRequestClient::liveTracking() const
{
    return m_liveTracking;
}

void SongRequestClient::setLivePollInterval(int milliseconds)
{
    m_livePollInterval = qBound(100, milliseconds, 5000);
    m_playerTimer->setInterval(m_livePollInterval);
}

LiveMusic::Playback SongRequestClient::playerState() const
{
    return m_playerState;
}

QImage SongRequestClient::thumbnail(const QString &songKey) const
{
    return m_thumbnailCache.value(songKey);
}

void SongRequestClient::requestPlayerNow()
{
    requestPlayer();
}

void SongRequestClient::slotLivePoll()
{
    requestPlayer();
}

void SongRequestClient::requestPlayer()
{
    if (isConfigured() == false || m_liveTracking == false)
        return;
    if (m_playerReply != NULL)
    {
        m_playerRequestPending = true;
        return;
    }

    m_playerRequestPending = false;
    QNetworkRequest request(apiUrl("/api/v1/player"));
    request.setTransferTimeout(3000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    m_playerReply = m_network->get(request);
    connect(m_playerReply, &QNetworkReply::finished,
            this, &SongRequestClient::slotPlayerFinished);
}

void SongRequestClient::slotPlayerFinished()
{
    if (sender() != m_playerReply || m_playerReply == NULL)
        return;

    QNetworkReply *reply = m_playerReply;
    m_playerReply = NULL;
    const QByteArray body = reply->readAll();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError || httpStatus >= 400)
    {
        m_lastError = reply->error() == QNetworkReply::NoError
                    ? tr("SongRequest returned HTTP %1").arg(httpStatus)
                    : reply->errorString();
        reply->deleteLater();
    }
    else
    {
        QJsonParseError parseError;
        const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error == QJsonParseError::NoError && json.isObject())
            updateFromPlayerRoot(json.object());
        reply->deleteLater();
    }

    if (m_playerRequestPending == true)
    {
        m_playerRequestPending = false;
        requestPlayerNow();
    }
}

void SongRequestClient::updateFromPlayerRoot(const QJsonObject &rootIn)
{
    QJsonObject root = rootIn;
    if (root.value("player").isObject())
        root = root.value("player").toObject();

    m_playerState = playerFromJson(root);
    emit playerChanged(m_playerState);

    if (m_liveTracking == false)
    {
        m_liveSongKey.clear();
        return;
    }

    const QJsonObject current = root.value("current").toObject();
    const QString key = songKeyFromCurrent(current);
    if (key.isEmpty())
    {
        m_liveSongKey.clear();
        m_currentMetadata = QJsonObject();
        return;
    }

    if (key != m_liveSongKey)
    {
        m_liveSongKey = key;
        m_currentMetadata = m_metadataCache.value(key);
        if (m_currentMetadata.isEmpty() == false)
        {
            emit songMetadataReady(key, m_currentMetadata);
            resolveThumbnail(key, m_currentMetadata, current);
        }
        else
        {
            requestSongMetadata(key, current);
        }

        if (m_analysisCache.contains(key))
        {
            LiveMusic::Song cached = m_analysisCache.value(key);
            mergeSongMetadata(cached, m_currentMetadata);
            emit songAnalysisReady(key, cached);
        }
        else
        {
            requestSongAnalysis(key, current);
        }
    }
}

/*****************************************************************************
 * Player parsing
 *****************************************************************************/

LiveMusic::Playback SongRequestClient::playerFromJson(const QJsonObject &rootIn)
{
    QJsonObject root = rootIn;
    if (root.value("player").isObject())
        root = root.value("player").toObject();

    LiveMusic::Playback playback;
    playback.active = root.value("isPlaybackActive").toBool();
    playback.playing = root.value("isPlaying").toBool();
    playback.position = root.value("currentTime").toDouble();
    playback.duration = root.value("totalTime").toDouble();
    playback.volume = clampUnit(root.value("volume").toDouble(1.0));
    playback.canControlVolume = root.value("canControlVolume").toBool(true);
    playback.repeatEnabled = root.value("repeatEnabled").toBool(false);
    playback.queueCount = root.value("queueCount").toInt(0);
    playback.playlistQueueCount = root.value("playlistQueueCount").toInt(0);
    playback.fileType = root.value("fileType").toString();
    playback.qualityText = root.value("quality").toObject().value("text").toString();

    const QJsonObject current = root.value("current").toObject();
    playback.id = songKeyFromCurrent(current);
    playback.title = current.value("title").toString();
    playback.artist = current.value("artist").toString();
    playback.album = current.value("album").toString();
    playback.genre = current.value("genre").toString();
    playback.songPath = current.value("songPath").toString();
    playback.thumbnailUrl = current.value("thumbnailUrl").toString(
                root.value("thumbnailUrl").toString());
    playback.thumbnailPath = current.value("thumbnailPath").toString(
                root.value("thumbnailPath").toString());

    if (playback.duration <= 0.0)
        playback.duration = current.value("duration").toDouble();
    if (playback.fileType.isEmpty())
        playback.fileType = current.value("fileType").toString();
    if (playback.qualityText.isEmpty())
        playback.qualityText = root.value("quality").toObject().value("text").toString();

    return playback;
}

QString SongRequestClient::songKeyFromCurrent(const QJsonObject &current)
{
    if (current.isEmpty())
        return QString();

    const QString songId = current.value("songId").toString();
    if (songId.isEmpty() == false)
        return songId;
    const QString youTubeId = current.value("youTubeId").toString();
    if (youTubeId.isEmpty() == false)
        return youTubeId;
    const QString ytId = current.value("ytid").toString();
    if (ytId.isEmpty() == false)
        return ytId;
    const QString id = current.value("id").toString();
    if (id.isEmpty() == false)
        return id;

    const QString title = current.value("title").toString();
    const QString artist = current.value("artist").toString();
    if (title.isEmpty() == false)
    {
        const QString songPath = current.value("songPath").toString();
        return songPath.isEmpty() ? artist + "|" + title
                                  : artist + "|" + title + "|" + songPath;
    }

    return current.value("songPath").toString();
}

QString SongRequestClient::videoIdFromCurrent(const QJsonObject &current)
{
    const QStringList directKeys = { "youTubeId", "ytid", "youtubeId" };
    for (const QString &key : directKeys)
    {
        const QString value = current.value(key).toString().trimmed();
        if (value.isEmpty() == false)
            return value;
    }

    const QString songPath = current.value("songPath").toString();
    if (songPath.isEmpty() == false)
    {
        const QString base = QFileInfo(songPath).completeBaseName();
        static const QRegularExpression youtubeId(
                    QStringLiteral("^[A-Za-z0-9_-]{11}$"));
        if (youtubeId.match(base).hasMatch())
            return base;
    }
    return QString();
}

/*****************************************************************************
 * Metadata and thumbnails
 *****************************************************************************/

void SongRequestClient::requestSongMetadata(const QString &songKey,
                                            const QJsonObject &current)
{
    if (isConfigured() == false)
        return;
    if (m_metadataReply != NULL)
    {
        m_metadataReply->abort();
        m_metadataReply = NULL;
    }
    m_metadataSongKey = songKey;

    QString title = current.value("title").toString();
    QString artist = current.value("artist").toString();
    QString queryText = title;
    if (queryText.isEmpty())
        queryText = artist;
    if (queryText.isEmpty())
        queryText = QFileInfo(current.value("songPath").toString()).completeBaseName();

    QUrl url = apiUrl("/api/v1/songs");
    QUrlQuery q;
    q.addQueryItem("source", "all");
    q.addQueryItem("limit", "20");
    if (queryText.isEmpty() == false)
        q.addQueryItem("q", queryText);
    url.setQuery(q);

    QNetworkRequest request(url);
    request.setTransferTimeout(10000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    QNetworkReply *reply = m_network->get(request);
    m_metadataReply = reply;
    const QString keyGuard = songKey;
    const QJsonObject currentGuard = current;
    connect(reply, &QNetworkReply::finished, this, [this, keyGuard, currentGuard, reply]()
    {
        if (m_metadataReply != reply)
        {
            reply->deleteLater();
            return;
        }
        m_metadataReply = NULL;
        const QByteArray body = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && httpStatus < 400;
        reply->deleteLater();
        if (ok == false)
            return;

        QJsonParseError parseError;
        const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || json.isObject() == false)
            return;

        QJsonArray songs = songsFromResponse(json.object());
        QJsonObject best;
        int bestScore = -1;
        const QString curPath = currentGuard.value("songPath").toString();
        const QString curVideoId = videoIdFromCurrent(currentGuard);
        const QString curTitle = currentGuard.value("title").toString();
        const QString curArtist = currentGuard.value("artist").toString();

        for (int i = 0; i < songs.size(); i++)
        {
            const QJsonObject song = songs.at(i).toObject();
            int score = 0;
            const QString filePath = song.value("filePath").toString();
            const QString youTubeId = song.value("youTubeId").toString(
                        song.value("ytid").toString());
            if (curPath.isEmpty() == false && filePath == curPath)
                score += 100;
            if (curVideoId.isEmpty() == false && youTubeId == curVideoId)
                score += 90;
            if (curTitle.isEmpty() == false && song.value("title").toString() == curTitle)
                score += 30;
            if (curArtist.isEmpty() == false && song.value("artist").toString() == curArtist)
                score += 15;
            if (filePath.isEmpty() == false && curPath.isEmpty() == false
                    && QFileInfo(filePath).fileName() == QFileInfo(curPath).fileName())
                score += 40;
            if (score > bestScore)
            {
                bestScore = score;
                best = song;
            }
        }

        if (best.isEmpty())
            best = currentGuard;
        else
        {
            // Keep fields the search result may omit.
            for (const QString &field : { QStringLiteral("title"), QStringLiteral("artist"),
                                          QStringLiteral("album"), QStringLiteral("genre"),
                                          QStringLiteral("songPath") })
                if (best.value(field).toString().isEmpty() && currentGuard.contains(field))
                    best.insert(field, currentGuard.value(field));
        }

        m_metadataCache.insert(keyGuard, best);
        if (keyGuard == m_liveSongKey)
        {
            m_currentMetadata = best;
            emit songMetadataReady(keyGuard, best);
            if (m_analysisCache.contains(keyGuard))
            {
                LiveMusic::Song song = m_analysisCache.value(keyGuard);
                mergeSongMetadata(song, best);
                m_analysisCache.insert(keyGuard, song);
                emit songAnalysisReady(keyGuard, song);
            }
            resolveThumbnail(keyGuard, best, currentGuard);
        }
    });
}

void SongRequestClient::resolveThumbnail(const QString &songKey,
                                         const QJsonObject &metadata,
                                         const QJsonObject &current)
{
    if (m_thumbnailCache.contains(songKey))
    {
        emit thumbnailReady(songKey, m_thumbnailCache.value(songKey));
        return;
    }

    const QString artwork = metadata.value("artwork").toString();
    if (artwork.startsWith("data:image", Qt::CaseInsensitive))
    {
        const int comma = artwork.indexOf(',');
        if (comma >= 0)
        {
            publishThumbnail(songKey, QByteArray::fromBase64(
                                 artwork.mid(comma + 1).toLatin1()));
            if (m_thumbnailCache.contains(songKey))
                return;
        }
    }

    const QString thumbnailPath = metadata.value("thumbnailPath").toString(
                current.value("thumbnailPath").toString());
    if (thumbnailPath.isEmpty() == false && QFileInfo::exists(thumbnailPath))
    {
        QImage image(thumbnailPath);
        if (image.isNull() == false)
        {
            m_thumbnailCache.insert(songKey, image);
            emit thumbnailReady(songKey, image);
            return;
        }
    }

    const QString thumbnailUrl = metadata.value("thumbnailUrl").toString(
                current.value("thumbnailUrl").toString());
    QUrl fallbackUrl(thumbnailUrl);
    QStringList videoIdCandidates;
    const QStringList keys = { "youTubeId", "ytid", "youtubeId" };
    for (const QString &key : keys)
    {
        const QString value = metadata.value(key).toString().trimmed();
        if (value.isEmpty() == false && videoIdCandidates.contains(value) == false)
            videoIdCandidates << value;
    }
    if (metadata.value("source").toString() == "sendinlist")
    {
        const QString id = metadata.value("id").toString().trimmed();
        if (id.size() == 11 && videoIdCandidates.contains(id) == false)
            videoIdCandidates << id;
    }
    const QString currentVideoId = videoIdFromCurrent(current);
    if (currentVideoId.isEmpty() == false && videoIdCandidates.contains(currentVideoId) == false)
        videoIdCandidates << currentVideoId;

    if (videoIdCandidates.isEmpty() == false)
        requestThumbnailById(songKey, videoIdCandidates.first(), fallbackUrl);
    else if (fallbackUrl.isValid())
        requestThumbnailUrl(songKey, fallbackUrl);
    else
    {
        m_thumbnailCache.insert(songKey, QImage());
        emit thumbnailReady(songKey, QImage());
    }
}

void SongRequestClient::requestThumbnailById(const QString &songKey,
                                             const QString &videoId,
                                             const QUrl &fallbackUrl)
{
    if (isConfigured() == false || videoId.isEmpty())
    {
        if (fallbackUrl.isValid())
            requestThumbnailUrl(songKey, fallbackUrl);
        return;
    }
    if (m_thumbnailCommandReply != NULL)
    {
        m_thumbnailCommandReply->abort();
        m_thumbnailCommandReply = NULL;
    }
    m_thumbnailSongKey = songKey;

    QNetworkRequest request(apiUrl("/api/v1/commands/getThumbnail"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(12000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    QJsonObject args;
    args.insert("videoId", videoId);
    QNetworkReply *reply = m_network->post(
                request, QJsonDocument(args).toJson(QJsonDocument::Compact));
    m_thumbnailCommandReply = reply;
    const QUrl urlGuard = fallbackUrl;
    connect(reply, &QNetworkReply::finished, this, [this, songKey, urlGuard, reply]()
    {
        if (m_thumbnailCommandReply != reply)
        {
            reply->deleteLater();
            return;
        }
        m_thumbnailCommandReply = NULL;
        const QByteArray body = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && httpStatus < 400;
        reply->deleteLater();

        if (ok)
        {
            QJsonParseError parseError;
            const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
            if (parseError.error == QJsonParseError::NoError && json.isObject())
            {
                const QJsonObject root = unwrapCommandResult(json.object());
                const QString data = root.value("data").toString();
                if (data.isEmpty() == false)
                {
                    const QByteArray bytes = QByteArray::fromBase64(data.toLatin1());
                    publishThumbnail(songKey, bytes);
                    if (m_thumbnailCache.contains(songKey)
                            && m_thumbnailCache.value(songKey).isNull() == false)
                        return;
                }
            }
        }
        if (urlGuard.isValid())
            requestThumbnailUrl(songKey, urlGuard);
        else
        {
            m_thumbnailCache.insert(songKey, QImage());
            emit thumbnailReady(songKey, QImage());
        }
    });
}

void SongRequestClient::requestThumbnailUrl(const QString &songKey, const QUrl &url)
{
    if (url.isValid() == false)
        return;
    if (m_thumbnailReply != NULL)
    {
        m_thumbnailReply->abort();
        m_thumbnailReply = NULL;
    }
    m_thumbnailSongKey = songKey;

    QNetworkRequest request(url);
    request.setTransferTimeout(12000);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 QLCplus SongRequest");
    // Never send the SongRequest API token to an external thumbnail host.
    const QUrl base(m_baseUrl);
    if (base.host() == url.host() && m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    QNetworkReply *reply = m_network->get(request);
    m_thumbnailReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, songKey, reply]()
    {
        if (m_thumbnailReply != reply)
        {
            reply->deleteLater();
            return;
        }
        m_thumbnailReply = NULL;
        const QByteArray body = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && httpStatus < 400;
        reply->deleteLater();
        if (ok)
            publishThumbnail(songKey, body);
        else
        {
            m_thumbnailCache.insert(songKey, QImage());
            emit thumbnailReady(songKey, QImage());
        }
    });
}

void SongRequestClient::publishThumbnail(const QString &songKey, const QByteArray &data)
{
    QImage image;
    if (data.isEmpty() == false)
        image.loadFromData(data);
    m_thumbnailCache.insert(songKey, image);
    emit thumbnailReady(songKey, image);
}

/*****************************************************************************
 * Playback controls
 *****************************************************************************/

void SongRequestClient::postPlayerCommand(const QString &path,
                                          const QJsonObject &body)
{
    if (isConfigured() == false)
    {
        emit requestFailed(tr("SongRequest is not configured."));
        return;
    }

    QNetworkRequest request(apiUrl(path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(8000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    QNetworkReply *reply = m_network->post(
                request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]()
    {
        const QByteArray body = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || httpStatus >= 400)
        {
            QJsonParseError parseError;
            const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
            QString message;
            if (parseError.error == QJsonParseError::NoError && json.isObject())
                message = json.object().value("message").toString(
                            json.object().value("error").toString());
            if (message.isEmpty())
                message = reply->error() == QNetworkReply::NoError
                        ? tr("SongRequest returned HTTP %1").arg(httpStatus)
                        : reply->errorString();
            m_lastError = message;
            emit requestFailed(message);
        }
        else if (m_liveTracking == true)
        {
            QTimer::singleShot(80, this, [this]() { requestPlayerNow(); });
        }
        reply->deleteLater();
    });
}

void SongRequestClient::postCommand(const QString &command,
                                    const QJsonObject &arguments,
                                    std::function<void(const QJsonObject &)> callback)
{
    if (isConfigured() == false)
        return;
    QNetworkRequest request(apiUrl("/api/v1/commands/" + command));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(15000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    QNetworkReply *reply = m_network->post(
                request, QJsonDocument(arguments).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback]()
    {
        const QByteArray body = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && httpStatus < 400;
        QJsonObject root;
        if (ok)
        {
            QJsonParseError parseError;
            const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
            if (parseError.error == QJsonParseError::NoError && json.isObject())
                root = unwrapCommandResult(json.object());
        }
        reply->deleteLater();
        if (callback)
            callback(root);
    });
}

void SongRequestClient::playPause()
{
    postPlayerCommand("/api/v1/player/play-pause", QJsonObject());
}

void SongRequestClient::next()
{
    postPlayerCommand("/api/v1/player/next", QJsonObject());
}

void SongRequestClient::previous()
{
    postPlayerCommand("/api/v1/player/previous", QJsonObject());
}

void SongRequestClient::stopPlayback()
{
    postPlayerCommand("/api/v1/player/stop", QJsonObject());
}

void SongRequestClient::toggleRepeat()
{
    postPlayerCommand("/api/v1/player/repeat", QJsonObject());
}

void SongRequestClient::seek(double normalizedPosition)
{
    QJsonObject body;
    body.insert("position", clampUnit(normalizedPosition));
    postPlayerCommand("/api/v1/player/seek", body);
}

void SongRequestClient::setVolume(double volume)
{
    const double value = clampUnit(volume);
    m_playerState.volume = value;
    emit playerChanged(m_playerState);

    QJsonObject body;
    body.insert("value", value);
    postPlayerCommand("/api/v1/player/volume", body);
}

/*****************************************************************************
 * Song analysis
 *****************************************************************************/

void SongRequestClient::requestSongAnalysis(const QString &songKey,
                                            const QJsonObject &current)
{
    m_analysisSongKey = songKey;
    m_analysisCurrent = current;
    m_analysisStage = 0;

    if (m_analysisReply != NULL)
    {
        m_analysisReply->abort();
        m_analysisReply = NULL;
    }
    issueAnalysisRequest();
}

void SongRequestClient::issueAnalysisRequest()
{
    if (isConfigured() == false || m_analysisSongKey.isEmpty())
        return;

    QJsonObject args;
    const QString songId = m_analysisCurrent.value("songId").toString();
    if (songId.isEmpty() == false)
        args.insert("songId", songId);
    const QString songPath = m_analysisCurrent.value("songPath").toString();
    if (songPath.isEmpty() == false)
        args.insert("songPath", songPath);
    const QString title = m_analysisCurrent.value("title").toString();
    if (title.isEmpty() == false)
        args.insert("title", title);
    const QString artist = m_analysisCurrent.value("artist").toString();
    if (artist.isEmpty() == false)
        args.insert("artist", artist);

    const QString command = m_analysisStage == 0 ? "getSongAnalysis" : "analyzeSong";
    QNetworkRequest request(apiUrl("/api/v1/commands/" + command));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    // Analysing a song can take a while; the first stage is normally instant.
    request.setTransferTimeout(m_analysisStage == 0 ? 8000 : 60000);
    if (m_token.isEmpty() == false)
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    m_analysisReply = m_network->post(request, QJsonDocument(args).toJson(QJsonDocument::Compact));
    connect(m_analysisReply, &QNetworkReply::finished,
            this, &SongRequestClient::slotAnalysisFinished);
}

void SongRequestClient::slotAnalysisFinished()
{
    if (sender() != m_analysisReply || m_analysisReply == NULL)
        return;

    QNetworkReply *reply = m_analysisReply;
    m_analysisReply = NULL;
    const QByteArray body = reply->readAll();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool transportOk = (reply->error() == QNetworkReply::NoError && httpStatus < 400);
    reply->deleteLater();

    QJsonObject root;
    if (transportOk)
    {
        QJsonParseError parseError;
        const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error == QJsonParseError::NoError && json.isObject())
            root = unwrapCommandResult(json.object());
    }

    const double bpm = root.value("bpm").toDouble();
    if (bpm > 20.0)
    {
        LiveMusic::Song song = analysisFromJson(m_analysisSongKey, root, m_analysisCurrent);
        mergeSongMetadata(song, m_metadataCache.value(m_analysisSongKey));
        mergeSongMetadata(song, m_currentMetadata);
        if (song.hasAnalysis())
            m_analysisCache.insert(m_analysisSongKey, song);
        emit songAnalysisReady(m_analysisSongKey, song);
        return;
    }

    if (m_analysisStage == 0)
    {
        // Not cached yet (or the cache endpoint failed): ask SongRequest to
        // analyse the song now.
        m_analysisStage = 1;
        issueAnalysisRequest();
        return;
    }

    // Analysis unavailable. Still publish the metadata so the widget can
    // display the song; the engine falls back to its internal 120 BPM clock.
    LiveMusic::Song song = analysisFromJson(m_analysisSongKey, QJsonObject(), m_analysisCurrent);
    mergeSongMetadata(song, m_metadataCache.value(m_analysisSongKey));
    mergeSongMetadata(song, m_currentMetadata);
    emit songAnalysisReady(m_analysisSongKey, song);
}

QJsonObject SongRequestClient::unwrapCommandResult(const QJsonObject &root)
{
    if (root.contains("result") && root.value("result").isObject())
        return root.value("result").toObject();
    if (root.contains("data") && root.value("data").isObject())
        return root.value("data").toObject();
    return root;
}

void SongRequestClient::mergeSongMetadata(LiveMusic::Song &song,
                                          const QJsonObject &metadata) const
{
    if (metadata.isEmpty())
        return;
    auto pickString = [&metadata](const QString &key, QString &target)
    {
        const QString value = metadata.value(key).toString().trimmed();
        if (target.trimmed().isEmpty() && value.isEmpty() == false)
            target = value;
    };
    pickString("title", song.title);
    pickString("artist", song.artist);
    pickString("album", song.album);
    pickString("genre", song.genre);
    if (song.duration <= 0.0)
        song.duration = metadata.value("duration").toDouble(song.duration);
}

LiveMusic::Song SongRequestClient::analysisFromJson(const QString &songKey,
                                                    const QJsonObject &root,
                                                    const QJsonObject &current)
{
    LiveMusic::Song song;
    song.id = songKey;
    song.title = current.value("title").toString(root.value("title").toString());
    song.artist = current.value("artist").toString(root.value("artist").toString());
    song.album = current.value("album").toString(root.value("album").toString());
    song.genre = current.value("genre").toString(root.value("genre").toString());
    song.duration = root.value("durationSeconds").toDouble(current.value("duration").toDouble());
    song.bpm = root.value("bpm").toDouble();
    song.beatOffset = root.value("beatOffsetSeconds").toDouble();
    song.bpmConfidence = root.value("bpmConfidence").toDouble(0.5);
    song.lowConfidence = root.value("isLowConfidence").toBool(song.bpm < 20.0)
            || song.bpmConfidence < 0.25;
    song.loudness = root.value("integratedLoudnessLufs").toDouble(
                root.value("loudnessLufs").toDouble(-14.0));
    song.dynamicRange = root.value("dynamicRangeDb").toDouble(10.0);
    song.energy = root.value("energy").toDouble();
    song.noteRate = root.value("noteRate").toDouble();
    song.fastNoteRate = root.value("fastNoteRate").toDouble();
    song.speed = root.value("speed").toDouble();
    song.beatStrength = root.value("beatStrength").toDouble();
    song.beatRegularity = root.value("beatRegularity").toDouble();
    song.hasConstantBeat = root.value("hasConstantBeat").toBool();
    song.hasBeatAnalysis = root.value("hasBeatAnalysis").toBool();

    const QJsonArray beats = root.value("beats").toArray();
    song.beats.reserve(beats.size());
    for (int i = 0; i < beats.size(); i++)
    {
        const QJsonObject obj = beats.at(i).toObject();
        LiveMusic::BeatEvent beat;
        beat.time = obj.value("time").toDouble();
        beat.strength = obj.value("strength").toDouble();
        beat.confidence = obj.value("confidence").toDouble();
        beat.isolated = obj.value("isolated").toBool();
        song.beats.append(beat);
    }

    const QJsonArray drops = root.value("drops").toArray();
    for (int i = 0; i < drops.size(); i++)
    {
        const QJsonObject obj = drops.at(i).toObject();
        LiveMusic::Drop drop;
        drop.time = obj.value("time").toDouble();
        drop.confidence = obj.value("confidence").toDouble();
        drop.type = obj.value("type").toString();
        drop.label = obj.value("label").toString();
        song.drops.append(drop);
    }

    const QJsonArray parts = root.value("parts").toArray();
    for (int i = 0; i < parts.size(); i++)
    {
        const QJsonObject obj = parts.at(i).toObject();
        LiveMusic::Part part;
        part.start = obj.value("startSeconds").toDouble();
        part.end = obj.value("endSeconds").toDouble();
        part.type = obj.value("type").toString();
        part.label = obj.value("label").toString();
        part.energyDb = obj.value("energyDb").toDouble(-60.0);
        part.energy = obj.value("energy").toDouble();
        part.lowEnergy = obj.value("lowEnergy").toDouble();
        part.brightness = obj.value("brightness").toDouble();
        part.bpm = obj.value("bpm").toDouble();
        part.noteRate = obj.value("noteRate").toDouble();
        part.fastNoteRate = obj.value("fastNoteRate").toDouble();
        part.speed = obj.value("speed").toDouble();
        part.beatStrength = obj.value("beatStrength").toDouble();
        part.beatRegularity = obj.value("beatRegularity").toDouble();
        part.hasConstantBeat = obj.value("hasConstantBeat").toBool();
        part.isolatedBeats = obj.value("isolatedBeats").toInt();
        song.parts.append(part);
    }

    const QJsonArray bpmSegments = root.value("bpmSegments").toArray();
    song.bpmSegments.reserve(bpmSegments.size());
    for (int i = 0; i < bpmSegments.size(); i++)
    {
        const QJsonObject obj = bpmSegments.at(i).toObject();
        LiveMusic::BpmSegment segment;
        segment.start = obj.value("startSeconds").toDouble(obj.value("start").toDouble());
        segment.end = obj.value("endSeconds").toDouble(obj.value("end").toDouble());
        segment.bpm = obj.value("bpm").toDouble();
        segment.confidence = obj.value("confidence").toDouble();
        if (segment.end > segment.start && segment.bpm > 20.0)
            song.bpmSegments.append(segment);
    }

    const QJsonArray risers = root.value("risers").toArray();
    song.risers.reserve(risers.size());
    for (int i = 0; i < risers.size(); i++)
    {
        const QJsonObject obj = risers.at(i).toObject();
        LiveMusic::Riser riser;
        riser.start = obj.value("startSeconds").toDouble(obj.value("start").toDouble());
        riser.peak = obj.value("peakSeconds").toDouble(obj.value("peak").toDouble());
        riser.end = obj.value("endSeconds").toDouble(obj.value("end").toDouble());
        riser.startBpm = obj.value("startBpm").toDouble();
        riser.peakBpm = obj.value("peakBpm").toDouble();
        riser.endBpm = obj.value("endBpm").toDouble();
        riser.confidence = obj.value("confidence").toDouble();
        if (riser.end > riser.start && riser.peak >= riser.start)
            song.risers.append(riser);
    }

    const QJsonArray timeline = root.value("timeline").toArray();
    song.timeline.reserve(timeline.size());
    for (int i = 0; i < timeline.size(); i++)
    {
        const QJsonObject obj = timeline.at(i).toObject();
        LiveMusic::TimelinePoint point;
        point.time = obj.value("time").toDouble();
        point.rmsDb = obj.value("rmsDb").toDouble(-60.0);
        point.low = obj.value("lowEnergy").toDouble();
        point.mid = obj.value("midEnergy").toDouble();
        point.high = obj.value("highEnergy").toDouble();
        point.novelty = obj.value("novelty").toDouble();
        point.beatStrength = obj.value("beatStrength").toDouble();
        point.noteRate = obj.value("noteRate").toDouble();
        point.fastNoteRate = obj.value("fastNoteRate").toDouble();
        song.timeline.append(point);
    }

    return song;
}

QJsonArray SongRequestClient::songsFromResponse(const QJsonObject &root)
{
    const QStringList keys = { "songs", "items", "results", "library", "requests", "data" };
    for (const QString &key : keys)
    {
        if (root.value(key).isArray())
            return root.value(key).toArray();
        if (root.value(key).isObject())
        {
            const QJsonArray nested = songsFromResponse(root.value(key).toObject());
            if (nested.isEmpty() == false)
                return nested;
        }
    }
    return QJsonArray();
}
