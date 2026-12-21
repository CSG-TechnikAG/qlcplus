/*
  Q Light Controller Plus
  musicplaylistplayer.h

  Plays a playlist of imported Stem Mixer packages (.smpkg) for planned shows
  and tests. The player is a Music Mode source of its own ("qlc-playlist",
  highest priority): its audio clock and the packages' light show analysis
  drive the concept engine sample-accurately. Crossfades use two decks.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MUSICPLAYLISTPLAYER_H
#define MUSICPLAYLISTPLAYER_H

#include <QObject>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QStringList>

#include "mmpackage.h"

class QMediaPlayer;
class QAudioOutput;
class QTimer;
class QXmlStreamReader;
class QXmlStreamWriter;

#define KXMLQLCMusicPlaylist         QStringLiteral("Playlist")
#define KXMLQLCMusicPlaylistSong     QStringLiteral("Song")

class MusicPlaylistPlayer final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(MusicPlaylistPlayer)

public:
    static MusicPlaylistPlayer *instance();
    ~MusicPlaylistPlayer();

    static QString sourceId();
    /** Folder for mixdowns copied out of .smpkg files. */
    static QString cacheDir();

    enum State { Stopped, Playing, Paused };

    /*********************************************************************
     * Playlist
     *********************************************************************/
public:
    int count() const { return m_items.size(); }
    const MusicMode::SongPackage &item(int index) const { return m_items.at(index); }
    QStringList paths() const;

    /** Add files and folders (folders recursively). Returns the number of
     *  songs added. */
    int addPaths(const QStringList &paths);
    void setPaths(const QStringList &paths);
    void removeAt(int index);
    void move(int from, int to);
    void clear();
    /** Re-read a package from disk (after a new export). */
    void reload(int index);

    /*********************************************************************
     * Transport
     *********************************************************************/
public:
    State state() const { return m_state; }
    int currentIndex() const;
    /** Audible position of the current song in seconds (latency corrected). */
    double position() const;
    double duration() const;

    void play(int index = -1);
    void pause();
    void stop();
    void next();
    void previous();
    void seek(double seconds);

    /*********************************************************************
     * Settings
     *********************************************************************/
public:
    double crossfadeSec() const { return m_crossfadeSec; }
    void setCrossfadeSec(double sec);
    int latencyMs() const { return m_latencyMs; }
    void setLatencyMs(int ms);
    double volume() const { return m_volume; }
    void setVolume(double volume);
    QByteArray outputDevice() const { return m_device; }
    void setOutputDevice(const QByteArray &id);

    bool saveXML(QXmlStreamWriter *doc) const;
    bool loadXML(QXmlStreamReader &root);

signals:
    void itemsChanged();
    void stateChanged();
    void currentChanged(int index);
    void errorOccurred(const QString &message);
    /** Playback (re)started at the first song: the show starts from scratch. */
    void restartedFromTop();

private slots:
    void slotTick();

private:
    explicit MusicPlaylistPlayer(QObject *parent = NULL);

    struct Deck
    {
        Deck() : player(NULL), output(NULL), index(-1), number(1), gain(1.0),
                 lastRaw(-1), anchorPos(0), heldPos(-1), anchored(false), loaded(false), started(false) { }
        QMediaPlayer *player;
        QAudioOutput *output;
        int index;          //!< playlist item, -1 idle
        int number;         //!< deck number in the registry (1/2)
        double gain;        //!< crossfade gain 0..1
        qint64 lastRaw;
        qint64 anchorPos;
        qint64 heldPos;             // exact position while paused, -1 = none
        QElapsedTimer anchorClock;
        bool anchored;
        bool loaded;
        bool started;
    };

    Deck &current();
    Deck &other();
    const Deck &current() const;
    bool startDeck(Deck &deck, int index, double fromSec);
    void stopDeck(Deck &deck);
    qint64 rawPosition(Deck &deck);
    double deckPosition(const Deck &deck) const;
    void applyVolume(Deck &deck);
    void feedRegistry();
    void prepareMix(int index);
    void trimCache();

    QList<MusicMode::SongPackage> m_items;
    QHash<QString, QString> m_mixFiles;     //!< package path -> playable file
    QStringList m_preparing;
    Deck m_decks[2];
    int m_cur;              //!< deck holding the current song
    bool m_fading;
    double m_fadeStartSec;  //!< position of the outgoing song when the fade began
    State m_state;
    QTimer *m_timer;
    QElapsedTimer m_keepAlive;

    double m_crossfadeSec;
    int m_latencyMs;
    double m_volume;
    QByteArray m_device;

    static MusicPlaylistPlayer *s_instance;
};

#endif
