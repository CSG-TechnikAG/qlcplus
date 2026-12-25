/*
  Q Light Controller Plus
  musicdataserver.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QCoreApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QDebug>

#include <cmath>

#include "musicdataserver.h"
#include "songrequestclient.h"
#include "mmlegacy.h"
#include "audiocapture.h"
#include "doc.h"

#define SETTINGS_ENABLED QStringLiteral("musicdata/enabled")
#define SETTINGS_BIND    QStringLiteral("musicdata/bind")
#define SETTINGS_PORT    QStringLiteral("musicdata/port")
#define SETTINGS_TOKEN   QStringLiteral("musicdata/token")

static const int kProtocol = 1;
static const qint64 kMaxBody = 16 * 1024 * 1024;
static const int kMaxHead = 64 * 1024;
static const int kAudioBands = 32;
// pull fallback ranks below a pushing SongRequest (player default 80)
static const int kLegacyPriority = 70;
static const char *kWsPath = "/api/music/v1/ws";

MusicDataServer *MusicDataServer::s_instance = NULL;

MusicDataServer *MusicDataServer::instance()
{
    if (s_instance == NULL)
        s_instance = new MusicDataServer(QCoreApplication::instance());
    return s_instance;
}

MusicDataServer::MusicDataServer(QObject *parent)
    : QObject(parent)
    , m_enabled(true)
    , m_bind(QStringLiteral("127.0.0.1"))
    , m_port(9740)
    , m_tcp(NULL)
    , m_ws(NULL)
    , m_timer(new QTimer(this))
    , m_nextConsumer(1)
    , m_eventSeq(0)
    , m_controlSeq(0)
    , m_lastShowStateMs(0)
    , m_legacyActive(false)
    , m_audioRefs(0)
    , m_prevLow(0)
    , m_prevMid(0)
    , m_prevHigh(0)
    , m_peakPower(1)
    , m_localBpm(0)
    , m_lastLocalBeatMs(0)
{
    m_clock.start();
    m_legacyClock.start();

    m_timer->setInterval(20);
    connect(m_timer, &QTimer::timeout, this, &MusicDataServer::slotTimer);
    m_timer->start();

    // the classic SongRequest pull client stays available as one source
    SongRequestClient *client = SongRequestClient::instance();
    if (client != NULL)
    {
        connect(client, &SongRequestClient::playerChanged,
                this, &MusicDataServer::slotLegacyPlayer);
        connect(client, &SongRequestClient::songAnalysisReady,
                this, &MusicDataServer::slotLegacyAnalysis);
    }

    loadSettings();
}

MusicDataServer::~MusicDataServer()
{
    stop();
    if (s_instance == this)
        s_instance = NULL;
}

qint64 MusicDataServer::nowMs() const
{
    return m_clock.elapsed();
}

/*****************************************************************************
 * Settings
 *****************************************************************************/

void MusicDataServer::loadSettings()
{
    QSettings settings;
    const bool enabled = settings.value(SETTINGS_ENABLED, true).toBool();
    const QString bind = settings.value(SETTINGS_BIND, QStringLiteral("127.0.0.1")).toString();
    const quint16 port = quint16(settings.value(SETTINGS_PORT, 9740).toUInt());
    const QString token = settings.value(SETTINGS_TOKEN).toString();
    m_enabled = enabled;
    m_bind = bind;
    m_port = port == 0 ? 9740 : port;
    m_token = token;
    stop();
    if (m_enabled)
        start();
    emit statusChanged();
}

void MusicDataServer::configure(bool enabled, const QString &bind, quint16 port, const QString &token)
{
    QSettings settings;
    settings.setValue(SETTINGS_ENABLED, enabled);
    settings.setValue(SETTINGS_BIND, bind.trimmed().isEmpty() ? QStringLiteral("127.0.0.1") : bind.trimmed());
    settings.setValue(SETTINGS_PORT, port == 0 ? 9740 : port);
    settings.setValue(SETTINGS_TOKEN, token.trimmed());
    loadSettings();
}

bool MusicDataServer::isListening() const
{
    return m_tcp != NULL && m_tcp->isListening();
}

void MusicDataServer::start()
{
    if (m_tcp != NULL)
        return;
    m_error.clear();
    m_tcp = new QTcpServer(this);
    m_ws = new QWebSocketServer(QStringLiteral("QLC+ Music Data"), QWebSocketServer::NonSecureMode, this);
    connect(m_ws, &QWebSocketServer::newConnection, this, &MusicDataServer::slotWsConnection);
    connect(m_tcp, &QTcpServer::newConnection, this, &MusicDataServer::slotNewConnection);

    QHostAddress addr;
    if (m_bind == "0.0.0.0" || m_bind == "*" || m_bind.isEmpty())
        addr = QHostAddress::Any;
    else if (addr.setAddress(m_bind) == false)
        addr = QHostAddress::LocalHost;
    if (m_tcp->listen(addr, m_port) == false)
    {
        m_error = m_tcp->errorString();
        qWarning() << "[MusicData] cannot listen on" << m_bind << m_port << ":" << m_error;
        delete m_tcp;
        m_tcp = NULL;
        delete m_ws;
        m_ws = NULL;
        return;
    }
    qDebug() << "[MusicData] Music Data API listening on" << m_bind << m_port;
}

void MusicDataServer::stop()
{
    for (QWebSocket *ws : m_clients.keys())
    {
        ws->disconnect(this);
        ws->close();
        ws->deleteLater();
        m_registry.removeSource(m_clients.value(ws).sourceId);
    }
    m_clients.clear();
    for (QTcpSocket *s : m_pending.keys())
        s->deleteLater();
    m_pending.clear();
    if (m_tcp != NULL)
    {
        m_tcp->close();
        m_tcp->deleteLater();
        m_tcp = NULL;
    }
    if (m_ws != NULL)
    {
        m_ws->close();
        m_ws->deleteLater();
        m_ws = NULL;
    }
}

/*****************************************************************************
 * Transport: HTTP + WebSocket on one port
 *****************************************************************************/

static QHash<QByteArray, QByteArray> parseHeaders(const QByteArray &head, QByteArray *method,
                                                  QByteArray *target)
{
    QHash<QByteArray, QByteArray> h;
    const QList<QByteArray> lines = head.split('\n');
    if (lines.isEmpty())
        return h;
    const QList<QByteArray> req = lines.first().trimmed().split(' ');
    if (req.size() >= 2)
    {
        *method = req.at(0).toUpper();
        *target = req.at(1);
    }
    for (int i = 1; i < lines.size(); i++)
    {
        const QByteArray l = lines.at(i).trimmed();
        const int c = l.indexOf(':');
        if (c <= 0)
            continue;
        h.insert(l.left(c).trimmed().toLower(), l.mid(c + 1).trimmed());
    }
    return h;
}

bool MusicDataServer::authorized(const QHash<QByteArray, QByteArray> &headers, const QString &query) const
{
    if (m_token.isEmpty())
        return true;
    const QByteArray auth = headers.value("authorization");
    if (auth.startsWith("Bearer ") && QString::fromUtf8(auth.mid(7).trimmed()) == m_token)
        return true;
    if (QString::fromUtf8(headers.value("x-api-token")) == m_token)
        return true;
    if (QUrlQuery(query).queryItemValue(QStringLiteral("token"), QUrl::FullyDecoded) == m_token)
        return true;
    return false;
}

void MusicDataServer::slotNewConnection()
{
    while (m_tcp != NULL && m_tcp->hasPendingConnections())
    {
        QTcpSocket *s = m_tcp->nextPendingConnection();
        m_pending.insert(s, QByteArray());
        connect(s, &QTcpSocket::readyRead, this, &MusicDataServer::slotSocketReadyRead);
        connect(s, &QTcpSocket::disconnected, this, [this, s]()
        {
            m_pending.remove(s);
            s->deleteLater();
        });
    }
}

void MusicDataServer::slotSocketReadyRead()
{
    QTcpSocket *s = qobject_cast<QTcpSocket *>(sender());
    if (s == NULL || m_pending.contains(s) == false)
        return;

    // peek so the WebSocket handshake stays unread for QWebSocketServer
    const QByteArray data = s->peek(s->bytesAvailable());
    const int headEnd = data.indexOf("\r\n\r\n");
    if (headEnd < 0)
    {
        if (data.size() > kMaxHead)
        {
            sendHttp(s, 431, QJsonObject{ { "error", "header too large" } });
        }
        return;
    }
    const QByteArray head = data.left(headEnd);
    QByteArray method, target;
    const QHash<QByteArray, QByteArray> headers = parseHeaders(head, &method, &target);
    const QString path = QString::fromUtf8(target.split('?').first());
    const QString query = target.contains('?') ? QString::fromUtf8(target.mid(target.indexOf('?') + 1)) : QString();

    if (headers.value("upgrade").toLower() == "websocket")
    {
        if (path != QLatin1String(kWsPath) || m_ws == NULL)
        {
            sendHttp(s, 404, QJsonObject{ { "error", "unknown websocket path" } });
            return;
        }
        if (authorized(headers, query) == false)
        {
            sendHttp(s, 401, QJsonObject{ { "error", "invalid token" } });
            return;
        }
        m_pending.remove(s);
        s->disconnect(this);
        m_ws->handleConnection(s);
        return;
    }

    const qint64 length = headers.value("content-length", "0").toLongLong();
    if (length > kMaxBody)
    {
        sendHttp(s, 413, QJsonObject{ { "error", "body too large" } });
        return;
    }
    if (data.size() < headEnd + 4 + length)
        return; // wait for the body
    s->read(headEnd + 4 + length);
    m_pending.remove(s);
    s->disconnect(this);
    connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
    handleHttp(s, head, data.mid(headEnd + 4, int(length)));
}

void MusicDataServer::sendHttp(QTcpSocket *socket, int status, const QJsonObject &obj,
                               const QByteArray &extraHeaders)
{
    const QByteArray body = obj.isEmpty() && status == 204 ? QByteArray()
                                                            : QJsonDocument(obj).toJson(QJsonDocument::Compact);
    QByteArray reason = "OK";
    switch (status)
    {
    case 204: reason = "No Content"; break;
    case 400: reason = "Bad Request"; break;
    case 401: reason = "Unauthorized"; break;
    case 404: reason = "Not Found"; break;
    case 405: reason = "Method Not Allowed"; break;
    case 413: reason = "Payload Too Large"; break;
    case 431: reason = "Request Header Fields Too Large"; break;
    default: break;
    }
    QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
    out += "Content-Type: application/json\r\n";
    out += "Access-Control-Allow-Origin: *\r\n";
    out += "Access-Control-Allow-Headers: Content-Type, Authorization, X-Api-Token, X-Source-Id\r\n";
    out += "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    out += "Connection: close\r\n";
    out += extraHeaders;
    out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n";
    out += body;
    socket->write(out);
    socket->disconnectFromHost();
    m_pending.remove(socket);
}

void MusicDataServer::handleHttp(QTcpSocket *socket, const QByteArray &head, const QByteArray &body)
{
    QByteArray method, target;
    const QHash<QByteArray, QByteArray> headers = parseHeaders(head, &method, &target);
    QString path = QString::fromUtf8(target.split('?').first());
    if (path.endsWith('/') && path.size() > 1)
        path.chop(1);
    const QString query = target.contains('?') ? QString::fromUtf8(target.mid(target.indexOf('?') + 1)) : QString();
    const qint64 now = nowMs();

    if (method == "OPTIONS")
    {
        sendHttp(socket, 204, QJsonObject());
        return;
    }
    if (path == "/health")
    {
        sendHttp(socket, 200, QJsonObject{ { "status", "ok" }, { "protocol", kProtocol } });
        return;
    }
    if (authorized(headers, query) == false)
    {
        sendHttp(socket, 401, QJsonObject{ { "error", "invalid token" } });
        return;
    }
    if (path == "/api/music/v1" && method == "GET")
    {
        QJsonObject o;
        o.insert("protocol", kProtocol);
        o.insert("server", QStringLiteral("QLC+ ") + QCoreApplication::applicationVersion());
        o.insert("websocket", QLatin1String(kWsPath));
        o.insert("endpoints", QJsonArray{ "/health", "/api/music/v1/state", "/api/music/v1/sources",
                                          "/api/music/v1/ingest" });
        sendHttp(socket, 200, o);
        return;
    }
    if (path == "/api/music/v1/state" && method == "GET")
    {
        sendHttp(socket, 200, stateJson());
        return;
    }
    if (path == "/api/music/v1/sources" && method == "GET")
    {
        sendHttp(socket, 200, m_registry.toJson(now));
        return;
    }
    if (path == "/api/music/v1/ingest")
    {
        if (method != "POST")
        {
            sendHttp(socket, 405, QJsonObject{ { "error", "use POST" } });
            return;
        }
        QStringList errors;
        const QString sourceId = QString::fromUtf8(headers.value("x-source-id"));
        const int accepted = m_registry.ingestDocument(body, sourceId, now, &errors);
        QJsonObject o;
        o.insert("accepted", accepted);
        QJsonArray errs;
        for (const QString &e : errors)
            errs.append(e);
        o.insert("errors", errs);
        sendHttp(socket, accepted > 0 || errors.isEmpty() ? 200 : 400, o);
        pump();
        emit sourcesChanged();
        return;
    }
    sendHttp(socket, 404, QJsonObject{ { "error", "not found" } });
}

void MusicDataServer::slotWsConnection()
{
    while (m_ws != NULL && m_ws->hasPendingConnections())
    {
        QWebSocket *ws = m_ws->nextPendingConnection();
        if (ws == NULL)
            continue;
        ws->setParent(this);
        Client c;
        c.lastPingMs = nowMs();
        m_clients.insert(ws, c);
        connect(ws, &QWebSocket::textMessageReceived, this, [this, ws](const QString &msg)
        {
            handleTextMessage(ws, msg);
        });
        connect(ws, &QWebSocket::binaryMessageReceived, this, [this, ws](const QByteArray &msg)
        {
            handleTextMessage(ws, QString::fromUtf8(msg));
        });
        connect(ws, &QWebSocket::disconnected, this, &MusicDataServer::slotWsDisconnected);
        emit statusChanged();
    }
}

void MusicDataServer::slotWsDisconnected()
{
    QWebSocket *ws = qobject_cast<QWebSocket *>(sender());
    if (ws == NULL)
        return;
    const Client c = m_clients.take(ws);
    if (c.sourceId.isEmpty() == false)
    {
        bool stillUsed = false;
        for (const Client &o : m_clients)
            stillUsed = stillUsed || o.sourceId == c.sourceId;
        if (stillUsed == false)
            m_registry.removeSource(c.sourceId);
    }
    ws->deleteLater();
    emit statusChanged();
    emit sourcesChanged();
}

void MusicDataServer::sendJson(QWebSocket *ws, const QJsonObject &obj)
{
    if (ws != NULL && ws->isValid())
        ws->sendTextMessage(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
}

void MusicDataServer::handleTextMessage(QWebSocket *ws, const QString &message)
{
    if (m_clients.contains(ws) == false)
        return;
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8(), &perr);
    if (doc.isNull())
    {
        sendJson(ws, QJsonObject{ { "type", "error" }, { "error", perr.errorString() } });
        return;
    }
    QList<QJsonObject> messages;
    if (doc.isArray())
    {
        for (const QJsonValue &v : doc.array())
            messages << v.toObject();
    }
    else
        messages << doc.object();

    const qint64 now = nowMs();
    bool changed = false;
    for (const QJsonObject &msg : messages)
    {
        Client &c = m_clients[ws];
        const QString type = msg.value("type").toString();
        if (type == "subscribe" || type == "unsubscribe")
        {
            bool wants = false;
            for (const QJsonValue &v : msg.value("events").toArray())
                wants = wants || v.toString() == "show.state";
            if (msg.value("events").isUndefined())
                wants = true;
            if (wants)
                c.subscribed = type == "subscribe";
            if (c.subscribed && showState().isEmpty() == false)
            {
                QJsonObject st = showState();
                st.insert("type", "show.state");
                sendJson(ws, st);
            }
        }
        QString error, helloId;
        const bool ok = m_registry.ingest(msg, c.sourceId, now, &error, &helloId);
        if (type == "hello" && ok)
        {
            c.sourceId = helloId;
            QJsonObject w;
            w.insert("type", "welcome");
            w.insert("protocol", kProtocol);
            w.insert("server", QStringLiteral("QLC+ ") + QCoreApplication::applicationVersion());
            w.insert("sessionId", QUuid::createUuid().toString(QUuid::WithoutBraces));
            w.insert("serverTimeMs", double(now));
            w.insert("accepted", msg.value("capabilities").toArray());
            if (msg.contains("id"))
                w.insert("id", msg.value("id"));
            sendJson(ws, w);
            changed = true;
            continue;
        }
        if (msg.contains("id"))
        {
            if (ok)
                sendJson(ws, QJsonObject{ { "type", "ack" }, { "id", msg.value("id") } });
            else
                sendJson(ws, QJsonObject{ { "type", "error" }, { "id", msg.value("id") }, { "error", error } });
        }
        else if (ok == false)
            sendJson(ws, QJsonObject{ { "type", "error" }, { "error", error }, { "for", type } });
        if (type == "goodbye")
            c.sourceId.clear();
        changed = changed || (ok && (type == "track.loaded" || type == "goodbye" || type == "track.analysis"));
    }
    if (changed)
        emit sourcesChanged();
}

/*****************************************************************************
 * Pump: events, controls, analysis requests, show state
 *****************************************************************************/

/*****************************************************************************
 * Imported song packages
 *****************************************************************************/

static const char *kLibrarySourceId = "smpkg-library";
// a light show analysis from a package outranks live sources at the same tier
static const int kLibraryPriority = 150;

void MusicDataServer::libraryAdd(const MusicMode::SongPackage &pkg)
{
    if (pkg.valid == false)
        return;
    m_library.add(pkg);
    // its own id resolves directly (playlist playback, sources using the id)
    if (pkg.analysis.tier >= MusicMode::T2)
        m_registry.setTrackAnalysis(QString::fromLatin1(kLibrarySourceId), pkg.analysis, kLibraryPriority);
    if (pkg.analysis.annotations.hasAny)
        m_registry.setAnnotations(pkg.trackId(), pkg.analysis.annotations);
    // re-check unmatched live tracks
    for (QHash<QString, QString>::iterator it = m_libraryMatched.begin(); it != m_libraryMatched.end();)
    {
        if (it.value().isEmpty())
            it = m_libraryMatched.erase(it);
        else
            ++it;
    }
}

void MusicDataServer::libraryRemove(const QString &packagePath)
{
    m_library.remove(packagePath);
}

void MusicDataServer::libraryClear()
{
    m_library.clear();
    m_libraryMatched.clear();
}

void MusicDataServer::matchLibrary()
{
    if (m_library.count() == 0)
        return;
    for (const MusicMode::DeckRef &ref : m_registry.decks())
    {
        if (ref.sourceId == QLatin1String(kLibrarySourceId))
            continue;
        const MusicMode::DeckState *ds = m_registry.deckState(ref);
        if (ds == NULL || ds->trackId.isEmpty() || m_libraryMatched.contains(ds->trackId))
            continue;
        const MusicMode::TrackInfo info = m_registry.trackInfo(ref);
        const MusicMode::SongPackage *pkg = m_library.match(ds->trackId, info);
        if (pkg == NULL && info.title.isEmpty())
            continue;   // track.loaded may still follow: try again
        m_libraryMatched.insert(ds->trackId, pkg != NULL ? pkg->path : QString());
        if (pkg == NULL || pkg->trackId() == ds->trackId)
            continue;   // no match, or already registered under its own id
        MusicMode::TrackAnalysis a = pkg->analysis;
        a.trackId = ds->trackId;
        if (a.tier >= MusicMode::T2)
            m_registry.setTrackAnalysis(QString::fromLatin1(kLibrarySourceId), a, kLibraryPriority);
        if (a.annotations.hasAny)
            m_registry.setAnnotations(ds->trackId, a.annotations);
        qDebug() << "[MusicData] live track" << ds->trackId << "uses imported analysis" << pkg->path;
        emit libraryMatched(ds->trackId, pkg->path);
    }
}

void MusicDataServer::pump()
{
    matchLibrary();
    for (const MusicMode::LiveEvent &e : m_registry.takeEvents())
        m_eventLog << qMakePair(++m_eventSeq, e);
    for (const MusicMode::ControlCommand &c : m_registry.takeControls())
        m_controlLog << qMakePair(++m_controlSeq, c);

    // trim: keep what the slowest consumer has not read, at most 1024
    qint64 minE = m_eventSeq, minC = m_controlSeq;
    for (qint64 v : m_eventCursor) minE = qMin(minE, v);
    for (qint64 v : m_controlCursor) minC = qMin(minC, v);
    while (m_eventLog.isEmpty() == false && (m_eventLog.first().first <= minE || m_eventLog.size() > 1024))
        m_eventLog.removeFirst();
    while (m_controlLog.isEmpty() == false && (m_controlLog.first().first <= minC || m_controlLog.size() > 256))
        m_controlLog.removeFirst();

    // ask sources that offer on-demand analysis
    const QList<QPair<QString, QPair<QString, int> > > reqs = m_registry.takeAnalysisRequests();
    for (const QPair<QString, QPair<QString, int> > &r : reqs)
    {
        for (QHash<QWebSocket *, Client>::const_iterator it = m_clients.constBegin(); it != m_clients.constEnd(); ++it)
        {
            if (it.value().sourceId != r.second.first)
                continue;
            QJsonObject o;
            o.insert("type", "analysis.request");
            o.insert("trackId", r.first);
            o.insert("deck", r.second.second);
            o.insert("wants", QJsonArray{ "beatGrid", "phrases", "energy", "events" });
            sendJson(it.key(), o);
        }
    }
}

void MusicDataServer::slotTimer()
{
    const qint64 now = nowMs();

    // legacy SongRequest deck: keep it alive while it plays
    if (m_legacyActive && m_legacyClock.elapsed() >= 1000)
    {
        m_legacyClock.restart();
        const QString sid = MusicMode::legacySongRequestSourceId();
        m_registry.registerSource(sid, QStringLiteral("SongRequest"), QStringLiteral("player"), kLegacyPriority, now);
    }

    const int before = m_registry.sources().size();
    m_registry.expire(now, 3000);
    if (m_registry.sources().size() != before)
        emit sourcesChanged();
    pump();

    // pings (clock offset + liveness)
    for (QHash<QWebSocket *, Client>::iterator it = m_clients.begin(); it != m_clients.end(); ++it)
    {
        if (now - it.value().lastPingMs >= 2000)
        {
            it.value().lastPingMs = now;
            sendJson(it.key(), QJsonObject{ { "type", "ping" }, { "serverTimeMs", double(now) } });
        }
    }

    // show state at 5 Hz
    if (now - m_lastShowStateMs >= 200 && showState().isEmpty() == false)
    {
        m_lastShowStateMs = now;
        QJsonObject st = showState();
        st.insert("type", "show.state");
        for (QHash<QWebSocket *, Client>::const_iterator it = m_clients.constBegin(); it != m_clients.constEnd(); ++it)
        {
            if (it.value().subscribed)
                sendJson(it.key(), st);
        }
    }
}

int MusicDataServer::attachConsumer()
{
    pump();
    const int id = m_nextConsumer++;
    m_eventCursor.insert(id, m_eventSeq);
    m_controlCursor.insert(id, m_controlSeq);
    return id;
}

void MusicDataServer::detachConsumer(int consumer)
{
    m_eventCursor.remove(consumer);
    m_controlCursor.remove(consumer);
}

QList<MusicMode::LiveEvent> MusicDataServer::takeEvents(int consumer)
{
    pump();
    QList<MusicMode::LiveEvent> out;
    const qint64 cur = m_eventCursor.value(consumer, m_eventSeq);
    for (const QPair<qint64, MusicMode::LiveEvent> &e : m_eventLog)
        if (e.first > cur)
            out << e.second;
    m_eventCursor[consumer] = m_eventSeq;
    return out;
}

QList<MusicMode::ControlCommand> MusicDataServer::takeControls(int consumer)
{
    pump();
    QList<MusicMode::ControlCommand> out;
    const qint64 cur = m_controlCursor.value(consumer, m_controlSeq);
    for (const QPair<qint64, MusicMode::ControlCommand> &c : m_controlLog)
        if (c.first > cur)
            out << c.second;
    m_controlCursor[consumer] = m_controlSeq;
    return out;
}

void MusicDataServer::postControl(const QString &action, const QJsonValue &value)
{
    MusicMode::ControlCommand c;
    c.action = action;
    c.value = value;
    c.localMs = nowMs();
    m_controlLog << qMakePair(++m_controlSeq, c);
}

void MusicDataServer::publishShowState(const QJsonObject &state, const QJsonObject &musical)
{
    m_showState = state;
    m_musicalState = musical;
}

QJsonObject MusicDataServer::showState() const
{
    QJsonObject o = m_showState;
    if (m_visualState.isEmpty() == false)
        o.insert("visuals", m_visualState);
    return o;
}

QJsonObject MusicDataServer::stateJson() const
{
    QJsonObject o;
    o.insert("protocol", kProtocol);
    o.insert("serverTimeMs", double(nowMs()));
    o.insert("sources", m_registry.toJson(nowMs()));
    o.insert("musicalState", m_musicalState);
    o.insert("show", showState());
    o.insert("localAudio", m_audioRefs > 0);
    return o;
}

/*****************************************************************************
 * Legacy SongRequest source
 *****************************************************************************/

void MusicDataServer::slotLegacyPlayer(const LiveMusic::Playback &playback)
{
    const qint64 now = nowMs();
    const QString sid = MusicMode::legacySongRequestSourceId();
    if (playback.id.isEmpty() || playback.active == false)
    {
        if (m_legacyActive)
            m_registry.removeSource(sid);
        m_legacyActive = false;
        m_legacyPlayback = playback;
        emit sourcesChanged();
        return;
    }
    const bool changed = playback.id != m_legacyPlayback.id || m_legacyActive == false;
    m_legacyPlayback = playback;
    m_legacyActive = true;
    m_legacyClock.restart();
    m_registry.registerSource(sid, QStringLiteral("SongRequest"), QStringLiteral("player"), kLegacyPriority, now);
    if (changed)
    {
        if (m_legacySong.id != playback.id)
        {
            m_legacySong = LiveMusic::Song();
            m_legacySong.id = playback.id;
        }
        m_registry.setTrackLoaded(sid, 1, MusicMode::trackInfoFromLegacy(playback.id, playback, m_legacySong), now);
    }
    MusicMode::DeckState d = MusicMode::deckStateFromPlayback(playback.id, playback,
                                                              m_legacySong.id == playback.id ? m_legacySong.bpm : 0.0);
    d.localMs = now;
    d.receivedMs = now;
    m_registry.setDeckState(sid, d, now);
    if (changed)
        emit sourcesChanged();
}

void MusicDataServer::slotLegacyAnalysis(const QString &songKey, const LiveMusic::Song &song)
{
    const qint64 now = nowMs();
    const QString sid = MusicMode::legacySongRequestSourceId();
    m_legacySong = song;
    if (m_legacySong.id.isEmpty())
        m_legacySong.id = songKey;
    m_registry.registerSource(sid, QStringLiteral("SongRequest"), QStringLiteral("player"), kLegacyPriority, now);
    m_registry.setTrackAnalysis(sid, MusicMode::analysisFromSong(songKey, m_legacySong));
    if (m_legacyActive && m_legacyPlayback.id == songKey)
    {
        m_registry.setTrackLoaded(sid, 1, MusicMode::trackInfoFromLegacy(songKey, m_legacyPlayback, m_legacySong), now);
        MusicMode::DeckState d = MusicMode::deckStateFromPlayback(songKey, m_legacyPlayback, m_legacySong.bpm);
        d.localMs = now;
        d.receivedMs = now;
        m_registry.setDeckState(sid, d, now);
    }
    emit sourcesChanged();
}

/*****************************************************************************
 * Local audio input (T0)
 *****************************************************************************/

void MusicDataServer::requestLocalAudio(Doc *doc, bool enable)
{
    if (doc == NULL)
        return;
    if (enable)
    {
        m_audioRefs++;
        if (m_audioRefs > 1 && m_capture != NULL)
            return;
        QSharedPointer<AudioCapture> capture(doc->audioInputCapture());
        if (capture.isNull())
            return;
        m_capture = capture.data();
        // string based on purpose: AudioCapture lives in the engine DLL and
        // pointer-to-member connects across DLLs fail with MinGW
        connect(m_capture, SIGNAL(dataProcessed(double*,int,double,quint32)),
                this, SLOT(slotAudioData(double*,int,double,quint32)));
        connect(m_capture, SIGNAL(beatDetected(int)), this, SLOT(slotAudioBeat(int)));
        m_capture->registerBandsNumber(kAudioBands);
    }
    else
    {
        m_audioRefs = qMax(0, m_audioRefs - 1);
        if (m_audioRefs > 0 || m_capture == NULL)
            return;
        m_capture->unregisterBandsNumber(kAudioBands);
        m_capture->disconnect(this);
        m_capture = NULL;
        m_local = MusicMode::LiveFeatures();
    }
}

MusicMode::LiveFeatures MusicDataServer::localFeatures() const
{
    if (m_local.valid && nowMs() - m_local.localMs > 500)
        return MusicMode::LiveFeatures();
    return m_local;
}

void MusicDataServer::slotAudioData(double *bands, int size, double maxMagnitude, quint32 power)
{
    if (size != kAudioBands || bands == NULL)
        return;
    Q_UNUSED(maxMagnitude)
    // 32 linear bands up to 5 kHz (~156 Hz each)
    double low = 0, sub = 0, mid = 0, high = 0, sum = 0, centroid = 0;
    for (int i = 0; i < size; i++)
    {
        const double v = qMax(0.0, bands[i]);
        sum += v;
        centroid += v * (i + 0.5);
        if (i == 0) sub += v;
        if (i <= 1) low += v;
        else if (i <= 12) mid += v;
        else high += v;
    }
    mid /= 11.0;
    high /= 19.0;
    low /= 2.0;
    const double level = double(power) / 32768.0;
    m_peakPower = qMax(level, m_peakPower * 0.9995);
    const double norm = qMax(1e-6, qMax(low, qMax(mid, high)));
    MusicMode::LiveFeatures f;
    f.valid = true;
    f.localMs = nowMs();
    f.rms = MusicMode::clamp01(level / qMax(0.05, m_peakPower));
    f.rmsDb = level > 1e-6 ? 20.0 * std::log10(level) : -90.0;
    f.sub = MusicMode::clamp01(sub / qMax(1e-6, sum) * 4.0);
    f.low = MusicMode::clamp01(low / norm) * f.rms;
    f.mid = MusicMode::clamp01(mid / norm) * f.rms;
    f.high = MusicMode::clamp01(high / norm) * f.rms;
    f.brightness = sum > 1e-9 ? MusicMode::clamp01(centroid / sum / size * 2.0) : -1.0;
    // onset strength per band (positive flux)
    f.kick = MusicMode::clamp01((f.low - m_prevLow) * 4.0);
    f.snare = MusicMode::clamp01((f.mid - m_prevMid) * 4.0);
    f.hat = MusicMode::clamp01((f.high - m_prevHigh) * 5.0);
    f.flux = MusicMode::clamp01(f.kick + f.snare + f.hat);
    m_prevLow = f.low;
    m_prevMid = f.mid;
    m_prevHigh = f.high;
    if (m_localBpm > 0 && f.localMs - m_lastLocalBeatMs < 4000)
    {
        f.bpm = m_localBpm;
        f.bpmConfidence = 0.5;
        const double beatMs = 60000.0 / m_localBpm;
        f.beatPhase = MusicMode::frac((f.localMs - m_lastLocalBeatMs) / beatMs);
    }
    m_local = f;
}

void MusicDataServer::slotAudioBeat(int bpm)
{
    const qint64 now = nowMs();
    if (bpm > 0)
        m_localBpm = bpm;
    else if (m_lastLocalBeatMs > 0 && now - m_lastLocalBeatMs > 250 && now - m_lastLocalBeatMs < 1500)
        m_localBpm = 0.8 * (m_localBpm > 0 ? m_localBpm : 60000.0 / (now - m_lastLocalBeatMs))
                + 0.2 * (60000.0 / (now - m_lastLocalBeatMs));
    m_lastLocalBeatMs = now;
}
