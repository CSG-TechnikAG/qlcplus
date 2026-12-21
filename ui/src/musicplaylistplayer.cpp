/*
  Q Light Controller Plus
  musicplaylistplayer.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QCoreApplication>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QSharedPointer>
#include <QMediaPlayer>
#include <QFileInfo>
#include <QThread>
#include <QTimer>
#include <QDebug>
#include <QDir>
#include <QUrl>
#include <cmath>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
 #include <QAudioOutput>
 #include <QMediaDevices>
 #include <QAudioDevice>
 #define QLC_MEDIA_QT6
#endif

#include "musicplaylistplayer.h"
#include "musicdataserver.h"

static const int kTickMs = 20;
static const int kSourcePriority = 120;     // the audio really playing here outranks DJ sources
static const int kMaxCachedMixes = 16;
static const double kHalfPi = 1.57079632679489661923;

MusicPlaylistPlayer *MusicPlaylistPlayer::s_instance = NULL;

MusicPlaylistPlayer *MusicPlaylistPlayer::instance()
{
    if (s_instance == NULL)
        s_instance = new MusicPlaylistPlayer(QCoreApplication::instance());
    return s_instance;
}

QString MusicPlaylistPlayer::sourceId()
{
    return QStringLiteral("qlc-playlist");
}

QString MusicPlaylistPlayer::cacheDir()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty())
        base = QDir::tempPath() + QStringLiteral("/qlcplus");
    return base + QStringLiteral("/musicmode-mix");
}

MusicPlaylistPlayer::MusicPlaylistPlayer(QObject *parent)
    : QObject(parent)
    , m_cur(0)
    , m_fading(false)
    , m_fadeStartSec(0)
    , m_state(Stopped)
    , m_timer(new QTimer(this))
    , m_crossfadeSec(0.0)
    , m_latencyMs(0)
    , m_volume(1.0)
{
    for (int i = 0; i < 2; i++)
    {
        Deck &d = m_decks[i];
        d.number = i + 1;
        d.player = new QMediaPlayer(this);
#ifdef QLC_MEDIA_QT6
        d.output = new QAudioOutput(this);
        d.player->setAudioOutput(d.output);
        connect(d.player, &QMediaPlayer::errorOccurred, this,
                [this](QMediaPlayer::Error, const QString &msg) { emit errorOccurred(msg); });
#endif
    }
    m_timer->setInterval(kTickMs);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &MusicPlaylistPlayer::slotTick);
}

MusicPlaylistPlayer::~MusicPlaylistPlayer()
{
    if (s_instance == this)
        s_instance = NULL;
}

/*****************************************************************************
 * Playlist
 *****************************************************************************/

QStringList MusicPlaylistPlayer::paths() const
{
    QStringList out;
    for (const MusicMode::SongPackage &p : m_items)
        out << p.path;
    return out;
}

int MusicPlaylistPlayer::addPaths(const QStringList &paths)
{
    const QStringList found = MusicMode::SongPackage::collect(paths);
    int added = 0;
    for (const QString &p : found)
    {
        MusicMode::SongPackage pkg = MusicMode::SongPackage::load(p);
        if (pkg.valid == false)
            qWarning() << "[Playlist]" << p << pkg.error;
        else
            MusicDataServer::instance()->libraryAdd(pkg);
        m_items.append(pkg);
        added++;
    }
    // files that are not packages at all (e.g. a stale path from a workspace)
    for (const QString &p : paths)
    {
        if (found.isEmpty() && QFileInfo::exists(p) == false)
        {
            MusicMode::SongPackage missing;
            missing.path = p;
            missing.title = QFileInfo(p).completeBaseName();
            missing.error = QStringLiteral("file not found");
            m_items.append(missing);
            added++;
        }
    }
    if (added > 0)
    {
        if (m_state == Stopped && m_items.isEmpty() == false)
            prepareMix(0);
        emit itemsChanged();
    }
    return added;
}

void MusicPlaylistPlayer::setPaths(const QStringList &paths)
{
    stop();
    for (const MusicMode::SongPackage &p : m_items)
        MusicDataServer::instance()->libraryRemove(p.path);
    m_items.clear();
    for (const QString &p : paths)
        addPaths(QStringList() << p);
    emit itemsChanged();
}

void MusicPlaylistPlayer::removeAt(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    for (Deck &d : m_decks)
    {
        if (d.index == index)
        {
            stop();
            break;
        }
    }
    MusicDataServer::instance()->libraryRemove(m_items.at(index).path);
    m_items.removeAt(index);
    for (Deck &d : m_decks)
    {
        if (d.index > index)
            d.index--;
    }
    emit itemsChanged();
}

void MusicPlaylistPlayer::move(int from, int to)
{
    if (from < 0 || from >= m_items.size() || to < 0 || to >= m_items.size() || from == to)
        return;
    m_items.move(from, to);
    for (Deck &d : m_decks)
    {
        if (d.index == from)
            d.index = to;
        else if (from < to && d.index > from && d.index <= to)
            d.index--;
        else if (from > to && d.index >= to && d.index < from)
            d.index++;
    }
    emit itemsChanged();
    emit currentChanged(currentIndex());
}

void MusicPlaylistPlayer::clear()
{
    stop();
    for (const MusicMode::SongPackage &p : m_items)
        MusicDataServer::instance()->libraryRemove(p.path);
    m_items.clear();
    emit itemsChanged();
}

void MusicPlaylistPlayer::reload(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    const QString path = m_items.at(index).path;
    MusicMode::SongPackage pkg = MusicMode::SongPackage::load(path);
    if (pkg.valid)
        MusicDataServer::instance()->libraryAdd(pkg);
    m_items[index] = pkg;
    m_mixFiles.remove(path);
    emit itemsChanged();
}

/*****************************************************************************
 * Transport
 *****************************************************************************/

MusicPlaylistPlayer::Deck &MusicPlaylistPlayer::current() { return m_decks[m_cur]; }
MusicPlaylistPlayer::Deck &MusicPlaylistPlayer::other() { return m_decks[1 - m_cur]; }
const MusicPlaylistPlayer::Deck &MusicPlaylistPlayer::current() const { return m_decks[m_cur]; }

int MusicPlaylistPlayer::currentIndex() const
{
    return current().index;
}

double MusicPlaylistPlayer::position() const
{
    if (current().index < 0)
        return 0.0;
    return qMax(0.0, deckPosition(current()) - m_latencyMs / 1000.0);
}

double MusicPlaylistPlayer::duration() const
{
    const int idx = current().index;
    if (idx < 0 || idx >= m_items.size())
        return 0.0;
    double d = m_items.at(idx).durationSec;
    const qint64 pd = current().player->duration();
    if (pd > 0)
        d = pd / 1000.0;
    return d;
}

void MusicPlaylistPlayer::play(int index)
{
    if (index < 0)
    {
        if (m_state == Paused)
        {
            for (Deck &d : m_decks)
            {
                if (d.index >= 0 && d.started)
                {
                    d.player->play();
                    if (d.heldPos >= 0)
                    {
                        // go on exactly where the pause froze the clock
                        d.anchorPos = d.heldPos;
                        d.anchorClock.restart();
                        d.lastRaw = d.player->position();
                    }
                    d.anchored = d.heldPos >= 0;
                    d.heldPos = -1;
                }
            }
            m_state = Playing;
            m_timer->start();
            emit stateChanged();
            return;
        }
        if (m_state == Playing)
            return;
        index = current().index >= 0 ? current().index : 0;
    }
    if (index >= m_items.size())
        return;

    stopDeck(m_decks[0]);
    stopDeck(m_decks[1]);
    m_cur = 0;
    m_fading = false;
    if (index == 0)
        emit restartedFromTop();
    if (startDeck(m_decks[0], index, 0.0) == false)
    {
        if (m_state != Stopped)
            stop();
        return;
    }
    m_state = Playing;
    m_keepAlive.invalidate();
    m_timer->start();
    emit stateChanged();
    emit currentChanged(index);
}

void MusicPlaylistPlayer::pause()
{
    if (m_state != Playing)
        return;
    for (Deck &d : m_decks)
    {
        if (d.index >= 0 && d.started)
        {
            // the backend reports steps of about 0.1 s: keep the interpolated
            // position, otherwise the light clock jumps back
            d.heldPos = qRound64(deckPosition(d) * 1000.0);
            d.player->pause();
            d.anchored = false;
        }
    }
    m_state = Paused;
    feedRegistry();
    emit stateChanged();
}

void MusicPlaylistPlayer::stop()
{
    const bool wasActive = m_state != Stopped;
    stopDeck(m_decks[0]);
    stopDeck(m_decks[1]);
    m_fading = false;
    m_state = Stopped;
    m_timer->stop();
    MusicDataServer::instance()->registry().removeSource(sourceId());
    if (wasActive)
    {
        emit stateChanged();
        emit currentChanged(-1);
    }
}

void MusicPlaylistPlayer::next()
{
    const int idx = current().index;
    if (idx >= 0 && idx + 1 < m_items.size())
        play(idx + 1);
}

void MusicPlaylistPlayer::previous()
{
    const int idx = current().index;
    if (idx < 0)
        return;
    if (position() > 3.0 || idx == 0)
        seek(0.0);
    else
        play(idx - 1);
}

void MusicPlaylistPlayer::seek(double seconds)
{
    Deck &c = current();
    if (c.index < 0)
        return;
    if (m_fading)
    {
        // finish the crossfade at once: the incoming song becomes current
        stopDeck(c);
        m_cur = 1 - m_cur;
        m_fading = false;
        current().gain = 1.0;
        applyVolume(current());
        emit currentChanged(current().index);
    }
    Deck &d = current();
    d.player->setPosition(qint64(qMax(0.0, seconds) * 1000.0));
    d.anchored = false;
    d.heldPos = -1;
    d.lastRaw = -1;
}

bool MusicPlaylistPlayer::startDeck(Deck &deck, int index, double fromSec)
{
    const MusicMode::SongPackage &pkg = m_items.at(index);
    if (pkg.valid == false)
    {
        emit errorOccurred(tr("%1: %2").arg(pkg.title, pkg.error));
        return false;
    }
    if (pkg.hasMix() == false)
    {
        emit errorOccurred(tr("%1 has no mixdown. Export it again from Stem Mixer with the light show analysis.")
                               .arg(pkg.title));
        return false;
    }
    QString file = m_mixFiles.value(pkg.path);
    if (file.isEmpty() || QFileInfo::exists(file) == false)
    {
        QString error;
        file = pkg.mixPath(cacheDir(), &error);
        if (file.isEmpty())
        {
            emit errorOccurred(tr("%1: %2").arg(pkg.title, error));
            return false;
        }
        m_mixFiles.insert(pkg.path, file);
    }
    if (deck.loaded == false || deck.index != index)
    {
#ifdef QLC_MEDIA_QT6
        deck.player->setSource(QUrl::fromLocalFile(file));
#else
        deck.player->setMedia(QUrl::fromLocalFile(file));
#endif
    }
    deck.index = index;
    deck.loaded = true;
    deck.started = true;
    deck.anchored = false;
    deck.heldPos = -1;
    deck.lastRaw = -1;
    applyVolume(deck);
    if (fromSec > 0)
        deck.player->setPosition(qint64(fromSec * 1000.0));
    deck.player->play();

    MusicDataServer *hub = MusicDataServer::instance();
    const qint64 now = hub->nowMs();
    hub->registry().registerSource(sourceId(), QStringLiteral("QLC+ Playlist"),
                                   QStringLiteral("player"), kSourcePriority, now);
    hub->registry().setTrackLoaded(sourceId(), deck.number, pkg.track, now);
    MusicMode::LiveEvent ev;
    ev.type = MusicMode::EvTrackStart;
    ev.deck = deck.number;
    ev.localMs = now;
    hub->registry().pushEvent(ev);

    if (index + 1 < m_items.size())
        prepareMix(index + 1);
    return true;
}

void MusicPlaylistPlayer::stopDeck(Deck &deck)
{
    if (deck.index >= 0 || deck.loaded)
    {
        deck.player->stop();
        if (m_state != Stopped)
        {
            // tell the fusion this deck is silent now
            MusicDataServer *hub = MusicDataServer::instance();
            MusicMode::DeckState d;
            d.deck = deck.number;
            d.playing = false;
            d.volume = 0.0;
            if (deck.index >= 0 && deck.index < m_items.size())
                d.trackId = m_items.at(deck.index).trackId();
            hub->registry().setDeckState(sourceId(), d, hub->nowMs());
        }
    }
    deck.index = -1;
    deck.loaded = false;
    deck.started = false;
    deck.gain = 1.0;
    deck.anchored = false;
    deck.heldPos = -1;
    deck.lastRaw = -1;
}

qint64 MusicPlaylistPlayer::rawPosition(Deck &deck)
{
    // the backend reports the position in steps: interpolate with a local
    // clock and pull gently towards the reported value
    if (deck.heldPos >= 0)
        return deck.heldPos;
    const qint64 raw = deck.player->position();
    const bool running =
#ifdef QLC_MEDIA_QT6
            deck.player->playbackState() == QMediaPlayer::PlayingState;
#else
            deck.player->state() == QMediaPlayer::PlayingState;
#endif
    if (running == false)
    {
        deck.anchorPos = raw;
        deck.anchorClock.restart();
        deck.anchored = false;
        deck.lastRaw = raw;
        return raw;
    }
    if (deck.anchored == false)
    {
        deck.anchorPos = raw;
        deck.anchorClock.restart();
        deck.anchored = true;
    }
    else if (raw != deck.lastRaw)
    {
        const qint64 predicted = deck.anchorPos + deck.anchorClock.elapsed();
        const qint64 diff = raw - predicted;
        deck.anchorPos = qAbs(diff) > 80 ? raw : predicted + diff / 8;
        deck.anchorClock.restart();
    }
    deck.lastRaw = raw;
    return deck.anchorPos + deck.anchorClock.elapsed();
}

double MusicPlaylistPlayer::deckPosition(const Deck &deck) const
{
    if (deck.heldPos >= 0)
        return deck.heldPos / 1000.0;
    if (deck.anchored)
        return (deck.anchorPos + deck.anchorClock.elapsed()) / 1000.0;
    return deck.player->position() / 1000.0;
}

void MusicPlaylistPlayer::applyVolume(Deck &deck)
{
    const double v = qBound(0.0, m_volume * deck.gain, 1.0);
#ifdef QLC_MEDIA_QT6
    deck.output->setVolume(float(v));
#else
    deck.player->setVolume(int(v * 100.0));
#endif
}

void MusicPlaylistPlayer::slotTick()
{
    if (m_state == Stopped)
        return;
    for (Deck &d : m_decks)
    {
        if (d.index >= 0 && d.started)
            rawPosition(d);
    }

    if (m_state == Playing)
    {
        Deck &c = current();
        if (c.index < 0)
        {
            stop();
            return;
        }
        const double dur = duration();
        const double pos = deckPosition(c);
        const int nextIdx = c.index + 1 < m_items.size() ? c.index + 1 : -1;
        const bool ended = c.player->mediaStatus() == QMediaPlayer::EndOfMedia
                || (dur > 0 && pos >= dur + 0.5);

        if (nextIdx >= 0 && dur > 0 && pos >= dur - m_crossfadeSec - 40.0)
            prepareMix(nextIdx);

        if (m_fading == false && m_crossfadeSec > 0 && nextIdx >= 0 && dur > 0
                && pos >= dur - m_crossfadeSec && ended == false)
        {
            Deck &o = other();
            o.gain = 0.0;
            if (startDeck(o, nextIdx, 0.0))
            {
                m_fading = true;
                m_fadeStartSec = pos;
            }
        }

        if (m_fading)
        {
            Deck &o = other();
            const double t = qBound(0.0, (pos - m_fadeStartSec) / qMax(0.1, m_crossfadeSec), 1.0);
            c.gain = std::cos(t * kHalfPi);
            o.gain = std::sin(t * kHalfPi);
            applyVolume(c);
            applyVolume(o);
            if (t >= 1.0 || ended)
            {
                stopDeck(c);
                m_cur = 1 - m_cur;
                m_fading = false;
                current().gain = 1.0;
                applyVolume(current());
                emit currentChanged(current().index);
            }
        }
        else if (ended)
        {
            if (nextIdx >= 0)
            {
                Deck &o = other();
                o.gain = 1.0;
                const bool ok = startDeck(o, nextIdx, 0.0);
                stopDeck(c);
                m_cur = 1 - m_cur;
                if (ok == false)
                {
                    stop();
                    return;
                }
                emit currentChanged(current().index);
            }
            else
            {
                stop();
                return;
            }
        }
    }
    feedRegistry();
}

void MusicPlaylistPlayer::feedRegistry()
{
    if (m_state == Stopped)
        return;
    MusicDataServer *hub = MusicDataServer::instance();
    MusicMode::SourceRegistry &reg = hub->registry();
    const qint64 now = hub->nowMs();
    if (m_keepAlive.isValid() == false || m_keepAlive.elapsed() >= 1000)
    {
        m_keepAlive.restart();
        reg.registerSource(sourceId(), QStringLiteral("QLC+ Playlist"), QStringLiteral("player"),
                           kSourcePriority, now);
    }
    for (int i = 0; i < 2; i++)
    {
        const Deck &deck = m_decks[i];
        if (deck.index < 0 || deck.started == false || deck.index >= m_items.size())
            continue;
        const MusicMode::SongPackage &pkg = m_items.at(deck.index);
        MusicMode::DeckState d;
        d.deck = deck.number;
        d.trackId = pkg.trackId();
        d.playing = m_state == Playing;
        d.positionSec = qMax(0.0, deckPosition(deck) - m_latencyMs / 1000.0);
        d.rate = 1.0;
        d.bpm = pkg.analysis.grid.valid ? pkg.analysis.grid.bpmAt(d.positionSec) : pkg.track.bpm;
        d.originalBpm = d.bpm;
        d.gridValid = pkg.analysis.grid.valid;
        d.onAir = true;
        d.isMaster = i == m_cur;
        d.volume = deck.gain;
        d.localMs = now;
        reg.setDeckState(sourceId(), d, now);
    }
}

void MusicPlaylistPlayer::prepareMix(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    const MusicMode::SongPackage pkg = m_items.at(index);
    if (pkg.valid == false || pkg.hasMix() == false || m_preparing.contains(pkg.path))
        return;
    const QString known = m_mixFiles.value(pkg.path);
    if (known.isEmpty() == false && QFileInfo::exists(known))
        return;
    if (pkg.isFolder)
    {
        m_mixFiles.insert(pkg.path, pkg.mixPath(cacheDir()));
        return;
    }
    // copy the mixdown out of the ZIP in the background (tens of MB)
    m_preparing << pkg.path;
    QSharedPointer<QString> result(new QString);
    const QString cache = cacheDir();
    QThread *thread = QThread::create([pkg, cache, result]() { *result = pkg.mixPath(cache); });
    connect(thread, &QThread::finished, this, [this, thread, pkg, result]()
    {
        m_preparing.removeAll(pkg.path);
        if (result->isEmpty() == false)
            m_mixFiles.insert(pkg.path, *result);
        thread->deleteLater();
        trimCache();
    });
    thread->start(QThread::LowPriority);
}

void MusicPlaylistPlayer::trimCache()
{
    QDir dir(cacheDir());
    const QFileInfoList files = dir.entryInfoList(QDir::Files, QDir::Time);
    if (files.size() <= kMaxCachedMixes)
        return;
    QStringList inUse;
    for (const QString &f : m_mixFiles)
        inUse << QFileInfo(f).absoluteFilePath();
    for (int i = kMaxCachedMixes; i < files.size(); i++)
    {
        if (inUse.contains(files.at(i).absoluteFilePath()) == false)
            QFile::remove(files.at(i).absoluteFilePath());
    }
}

/*****************************************************************************
 * Settings
 *****************************************************************************/

void MusicPlaylistPlayer::setCrossfadeSec(double sec)
{
    m_crossfadeSec = qBound(0.0, sec, 30.0);
}

void MusicPlaylistPlayer::setLatencyMs(int ms)
{
    m_latencyMs = qBound(-1000, ms, 1000);
}

void MusicPlaylistPlayer::setVolume(double volume)
{
    m_volume = qBound(0.0, volume, 1.0);
    for (Deck &d : m_decks)
        applyVolume(d);
}

void MusicPlaylistPlayer::setOutputDevice(const QByteArray &id)
{
    m_device = id;
#ifdef QLC_MEDIA_QT6
    QAudioDevice device = QMediaDevices::defaultAudioOutput();
    for (const QAudioDevice &dev : QMediaDevices::audioOutputs())
    {
        if (dev.id() == id)
            device = dev;
    }
    for (Deck &d : m_decks)
        d.output->setDevice(device);
#endif
}

bool MusicPlaylistPlayer::saveXML(QXmlStreamWriter *doc) const
{
    doc->writeStartElement(KXMLQLCMusicPlaylist);
    doc->writeAttribute(QStringLiteral("Crossfade"), QString::number(m_crossfadeSec));
    doc->writeAttribute(QStringLiteral("Latency"), QString::number(m_latencyMs));
    doc->writeAttribute(QStringLiteral("Volume"), QString::number(m_volume));
    if (m_device.isEmpty() == false)
        doc->writeAttribute(QStringLiteral("Device"), QString::fromUtf8(m_device));
    for (const MusicMode::SongPackage &p : m_items)
    {
        doc->writeStartElement(KXMLQLCMusicPlaylistSong);
        doc->writeAttribute(QStringLiteral("Path"), p.path);
        doc->writeEndElement();
    }
    doc->writeEndElement();
    return true;
}

bool MusicPlaylistPlayer::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCMusicPlaylist)
        return false;
    const QXmlStreamAttributes attrs = root.attributes();
    setCrossfadeSec(attrs.value(QStringLiteral("Crossfade")).toDouble());
    setLatencyMs(attrs.value(QStringLiteral("Latency")).toInt());
    if (attrs.hasAttribute(QStringLiteral("Volume")))
        setVolume(attrs.value(QStringLiteral("Volume")).toDouble());
    if (attrs.hasAttribute(QStringLiteral("Device")))
        setOutputDevice(attrs.value(QStringLiteral("Device")).toString().toUtf8());
    QStringList paths;
    while (root.readNextStartElement())
    {
        if (root.name() == KXMLQLCMusicPlaylistSong)
            paths << root.attributes().value(QStringLiteral("Path")).toString();
        root.skipCurrentElement();
    }
    setPaths(paths);
    return true;
}
