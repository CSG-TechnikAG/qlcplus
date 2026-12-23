/*
  Q Light Controller Plus
  mmsources.h

  Music Mode: data model of all music data sources (concept Section 5) and
  the registry that ingests Music Data API messages (MUSIC-MODE-API.md),
  synchronises source clocks and merges track analysis from several sources.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMSOURCES_H
#define MMSOURCES_H

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include "mmtypes.h"

namespace MusicMode
{

/*****************************************************************************
 * Track data (T2..T4)
 *****************************************************************************/

/** Regularly sampled curve (energy, stems, mood curves). */
struct Curve
{
    Curve() : hop(0.0) { }
    double hop;
    QVector<float> values;

    bool isEmpty() const { return hop <= 0.0 || values.isEmpty(); }
    /** Linear interpolated value at a track time (seconds). */
    double at(double sec) const;
    /** Mean over [a, b]. */
    double mean(double a, double b) const;
    double maxValue() const;
    double minValue() const;
};

struct BeatGrid
{
    BeatGrid() : bpm(0.0), firstBeatSec(0.0), beatsPerBar(4), firstDownbeatIndex(0),
                 valid(false) { }

    double bpm;
    double firstBeatSec;
    int beatsPerBar;
    int firstDownbeatIndex;
    QList<QPair<double, double> > tempoChanges; //!< (beatIndex, bpm)
    QVector<double> beatTimes;                  //!< explicit beat times (optional)
    QVector<int> beatInBar;                     //!< 1..beatsPerBar for beatTimes
    bool valid;

    /** Beat index (float) at a track time. */
    double beatAt(double sec) const;
    /** Track time of a (float) beat index. */
    double secAt(double beat) const;
    /** Tempo at a track time. */
    double bpmAt(double sec) const;
    /** 1..beatsPerBar for an integer beat index. */
    int inBarAt(int beatIndex) const;
};

struct SectionSpan
{
    SectionSpan() : start(0), end(0), type(SecUnknown), occurrence(0),
                    confidence(0.8), hasFill(false), fillStart(0), rbMood(-1),
                    rbKind(-1), intensity(-1), role(-1) { }
    double start;
    double end;
    int type;
    int occurrence;     //!< 1-based occurrence of this type in the track
    double confidence;
    QString label;      //!< raw analyzer label
    bool hasFill;
    double fillStart;
    int rbMood;         //!< rekordbox mood 1 high / 2 mid / 3 low, -1 unknown
    int rbKind;
    double intensity;   //!< 0..1 compared with the rest of the song, -1 unknown
    int role;           //!< DropRole, -1 unknown
};

/** A melody or vocal line that repeats and stands out. */
struct HookInfo
{
    HookInfo() : start(0), end(0), vocals(false), prominence(0.7) { }
    struct Note
    {
        Note() : sec(0), length(0.2), pitch(-1), strength(1) { }
        double sec, length;
        double pitch;       //!< MIDI note, -1 unknown
        double strength;    //!< 0..1
    };
    double start, end;      //!< seconds
    bool vocals;
    double prominence;      //!< 0..1
    QVector<Note> notes;
};

/** What patterns are told apart in: the whole song and its stems. */
enum PatternLayer { PatOverall = 0, PatDrums, PatBass, PatVocals, PatOther, PatLayerCount };

/** A part of the song that comes back: the same id means the same music. */
struct PatternSpan
{
    PatternSpan() : start(0), end(0), variant(0), similarity(1.0), confidence(0.8) { }
    double start;
    double end;
    QString id;
    int variant;        //!< 0 = like the first time, else the number of the variation
    double similarity;  //!< to the first one with this id
    double confidence;
};

struct TimedEvent
{
    TimedEvent() : type(EvImpact), sec(0), endSec(-1), confidence(0.8), strength(1.0) { }
    int type;
    double sec;
    double endSec;      //!< -1 for instantaneous events
    double confidence;
    double strength;
};

struct Cue
{
    Cue() : sec(0) { }
    double sec;
    QString name;
    QString type;
};

struct Character
{
    Character() : arousal(-1), valence(-1), aggressiveness(-1), danceability(-1),
                  valencePct(-1), arousalPct(-1), warmth(-1),
                  halfTime(-1), genre(-1), genreConfidence(0), metal(false) { std::fill(families, families + GenreCount, 0.0); }
    double arousal;
    double valence;
    double aggressiveness;
    double danceability;
    double valencePct;  //!< place among many songs, 0..1, -1 unknown
    double arousalPct;
    double warmth;      //!< 0 cold .. 1 warm sound, -1 unknown
    int halfTime;       //!< -1 unknown
    int genre;          //!< Genre or -1
    double genreConfidence;
    bool metal;
    double families[GenreCount];    //!< shares of the genre families, all 0 = unknown
    QStringList genres;
    QVector<double> genreShares;    //!< one for each of the genres
    QStringList moods;
};

struct TrackInfo
{
    TrackInfo() : durationSec(0), bpm(0), rating(0), year(0), lightingBank(-1),
                  hasAnalysis(false) { }
    QString id;
    QString title;
    QString artist;
    QString album;
    QString genre;
    QStringList tags;
    QString comment;
    QString key;
    QString path;
    double durationSec;
    double bpm;
    int rating;
    int year;
    int lightingBank;
    bool hasAnalysis;
};

/** Per-track annotations (T4, Section 18.4). */
struct Annotations
{
    Annotations() : noStrobe(false), noBlinder(false), noFog(false), genre(-1),
                    energyBias(0), moment(MomentNone), hasAny(false) { }
    bool noStrobe;
    bool noBlinder;
    bool noFog;
    QString palette;
    int genre;
    int energyBias;
    int moment;
    QList<QPair<double, int> > sectionStarts;   //!< (sec, Section)
    QList<QPair<double, int> > hits;            //!< (sec, EvImpact / EvCut)
    bool hasAny;

    /** Parse tokens such as NOSTROBE, PALETTE:UV_NIGHT, GENRE:TECHNO. */
    void parseTokens(const QString &text);
};

/** Merged analysis of one track. */
struct TrackAnalysis
{
    TrackAnalysis() : tier(T1), mode(-1), rbMood(-1), rbBank(-1), rbEndBeat(-1),
                      durationSec(0) { }

    QString trackId;
    int tier;
    BeatGrid grid;
    QList<SectionSpan> sections;
    QList<TimedEvent> events;
    QList<PatternSpan> patterns[PatLayerCount];
    QList<HookInfo> hooks;
    QList<Cue> cues;
    QString key;                //!< Camelot code (e.g. 8A) when known
    int mode;                   //!< 0 minor, 1 major, -1 unknown
    QList<QPair<double, QString> > keyChanges;
    Curve energy, low, mid, high;
    QVector<QVector<float> > beatEnergy;    //!< per beat [low, mid, high]
    Curve drums, bass, vocals, other;
    QVector<double> kicks, snares, hats, percs;
    Character character;
    Curve arousalCurve, valenceCurve;
    int rbMood;
    int rbBank;
    double rbEndBeat;
    double durationSec;
    Annotations annotations;

    bool hasPatterns() const;
    /** Pattern of a layer at a track time, or NULL. */
    const PatternSpan *patternAt(int layer, double sec, int *index = NULL) const;
    bool hasStructure() const { return sections.isEmpty() == false; }
    bool hasStems() const { return drums.isEmpty() == false || bass.isEmpty() == false; }

    /** Section span at a track time, or NULL. */
    const SectionSpan *sectionAt(double sec, int *index = NULL) const;
    /** Fill in occurrences, map raw labels (Appendix A) and sort. */
    void finalizeSections();
};

/*****************************************************************************
 * Live data
 *****************************************************************************/

struct DeckFx
{
    DeckFx() : type(FxNone), active(false), amount(0), beats(0) { }
    int type;
    bool active;
    double amount;
    double beats;
};

struct DeckState
{
    DeckState() : deck(1), playing(false), positionSec(0), rate(1.0), bpm(0),
                  originalBpm(0), hasBeatIndex(false), beatIndex(0), inBar(0),
                  gridValid(true), onAir(true), isMaster(false), volume(1.0),
                  channelFader(1.0), crossfaderGain(1.0), trim(1.0), eqLow(1.0),
                  eqMid(1.0), eqHigh(1.0), filter(0.0), loopActive(false),
                  loopLengthBeats(0), cueing(false), scratching(false),
                  localMs(0), receivedMs(0) { }

    int deck;
    QString trackId;
    bool playing;
    double positionSec;
    double rate;
    double bpm;
    double originalBpm;
    bool hasBeatIndex;
    double beatIndex;
    int inBar;
    bool gridValid;
    bool onAir;
    bool isMaster;
    double volume;
    double channelFader;
    double crossfaderGain;
    double trim;
    double eqLow;
    double eqMid;
    double eqHigh;
    double filter;
    QList<DeckFx> fx;
    bool loopActive;
    double loopLengthBeats;
    bool cueing;
    bool scratching;
    qint64 localMs;     //!< local monotonic time the sample was valid
    qint64 receivedMs;  //!< local receive time

    /** Track position extrapolated to a local time. */
    double positionAt(qint64 nowMs) const;
    /** Beat index extrapolated to a local time (-1e9 if unknown). */
    double beatIndexAt(qint64 nowMs) const;
    bool hasFx(int type) const;
};

struct LiveFeatures
{
    LiveFeatures() : valid(false), rms(0), rmsDb(-90), sub(0), low(0), mid(0),
                     high(0), brightness(-1), kick(0), snare(0), hat(0), flux(0),
                     bpm(0), bpmConfidence(0), beatPhase(-1), downbeat(false),
                     localMs(0) { }
    bool valid;
    double rms;
    double rmsDb;
    double sub, low, mid, high;
    double brightness;
    double kick, snare, hat;
    double flux;
    double bpm;
    double bpmConfidence;
    double beatPhase;
    bool downbeat;
    qint64 localMs;
};

struct LiveEvent
{
    LiveEvent() : type(EvBeat), deck(0), localMs(0), confidence(1.0), fx(FxNone),
                  amount(0) { }
    int type;
    int deck;
    qint64 localMs;
    double confidence;
    int fx;
    double amount;
};

struct ControlCommand
{
    QString action;
    QJsonValue value;
    qint64 localMs;
};

struct MixerState
{
    MixerState() : valid(false), crossfader(0), masterLevel(1), masterDeck(0),
                   transitionState(TransNone), transitionProgress(-1),
                   fromDeck(0), toDeck(0), localMs(0) { }
    bool valid;
    double crossfader;
    double masterLevel;
    int masterDeck;
    int transitionState;
    double transitionProgress;
    int fromDeck;
    int toDeck;
    QString transitionType;
    qint64 localMs;
};

/*****************************************************************************
 * Registry
 *****************************************************************************/

struct SourceInfo
{
    SourceInfo() : priority(50), offsetMs(0), hasOffset(false), lastSeenMs(0),
                   connectedMs(0) { }
    QString id;
    QString name;
    QString kind;
    QString version;
    QStringList capabilities;
    int priority;
    qint64 offsetMs;    //!< local = source + offset
    bool hasOffset;
    qint64 lastSeenMs;
    qint64 connectedMs;
    QMap<int, DeckState> decks;
    QMap<int, TrackInfo> loaded;     //!< deck -> track info
    LiveFeatures masterFeatures;
    QMap<int, LiveFeatures> deckFeatures;
    MixerState mixer;
};

/** A deck as seen by the show: source + deck number. */
struct DeckRef
{
    DeckRef() : deck(0) { }
    DeckRef(const QString &s, int d) : sourceId(s), deck(d) { }
    QString sourceId;
    int deck;
    QString key() const { return sourceId + QLatin1Char('#') + QString::number(deck); }
    bool isValid() const { return sourceId.isEmpty() == false && deck > 0; }
    bool operator==(const DeckRef &o) const { return sourceId == o.sourceId && deck == o.deck; }
};

class SourceRegistry
{
public:
    SourceRegistry();

    /** Ingest one Music Data API message. `connectionSourceId` is the source
     *  bound to a WebSocket connection by its hello (empty for HTTP).
     *  Returns false and sets `error` on invalid messages. On a hello the
     *  bound source id is written to `helloSourceId`. */
    bool ingest(const QJsonObject &message, const QString &connectionSourceId,
                qint64 nowMs, QString *error = NULL, QString *helloSourceId = NULL);

    /** Ingest a JSON object or array (several messages). Returns the number of
     *  accepted messages; errors are appended to `errors`. */
    int ingestDocument(const QByteArray &json, const QString &connectionSourceId,
                       qint64 nowMs, QStringList *errors = NULL);

    /** Directly set data (local adapters such as the legacy SongRequest
     *  client and the local audio input use this). */
    void registerSource(const QString &id, const QString &name, const QString &kind,
                        int priority, qint64 nowMs);
    void setDeckState(const QString &sourceId, const DeckState &state, qint64 nowMs);
    void setTrackLoaded(const QString &sourceId, int deck, const TrackInfo &info, qint64 nowMs);
    /** Add an analysis contribution. `priority` < 0 takes the source priority
     *  (50 for unregistered ids such as the package library). */
    void setTrackAnalysis(const QString &sourceId, const TrackAnalysis &analysis,
                          int priority = -1);
    /** Replace the T4 annotations of a track (package import). */
    void setAnnotations(const QString &trackId, const Annotations &ann);
    void setLiveFeatures(const QString &sourceId, const LiveFeatures &features, int deck = 0);
    void pushEvent(const LiveEvent &event);
    void removeSource(const QString &id);

    /** Drop sources silent for longer than `timeoutMs`. */
    void expire(qint64 nowMs, qint64 timeoutMs = 3000);

    QList<SourceInfo> sources() const;
    const SourceInfo *source(const QString &id) const;
    bool hasSources() const { return m_sources.isEmpty() == false; }

    /** All decks of live sources. */
    QList<DeckRef> decks() const;
    const DeckState *deckState(const DeckRef &ref) const;
    TrackInfo trackInfo(const DeckRef &ref) const;
    /** Best live features: master scope of the highest priority source
     *  (fresh within 500 ms), else invalid. */
    LiveFeatures masterFeatures(qint64 nowMs) const;
    LiveFeatures deckFeatures(const DeckRef &ref, qint64 nowMs) const;
    MixerState mixerState(qint64 nowMs) const;

    /** Merged analysis of a track (empty analysis with tier T1 if none). */
    TrackAnalysis analysis(const QString &trackId) const;
    bool hasAnalysis(const QString &trackId) const;
    TrackInfo trackInfoById(const QString &trackId) const;

    /** Events/controls queued since the last take. */
    QList<LiveEvent> takeEvents();
    QList<ControlCommand> takeControls();

    /** Track ids loaded without analysis on sources that accept
     *  analysis.request (for the server to ask). Clears the flags. */
    QList<QPair<QString, QPair<QString, int> > > takeAnalysisRequests();

    /** Snapshot for GET /sources. */
    QJsonObject toJson(qint64 nowMs) const;

    /** Parse helpers (exposed for tests and adapters). */
    static TrackAnalysis parseAnalysis(const QJsonObject &obj);
    static TrackInfo parseTrackInfo(const QJsonObject &obj);
    static DeckState parseDeckState(const QJsonObject &obj);
    static LiveFeatures parseLiveFeatures(const QJsonObject &obj);
    /** Merge a track.annotations payload ("annotations" tokens, "sections",
     *  "hits") into `ann`. */
    static void parseAnnotationsInto(Annotations &ann, const QJsonObject &obj);
    /** Convert a key such as "Am", "F#", "8A" to Camelot ("8A"); sets mode. */
    static QString toCamelot(const QString &key, int *mode = NULL);

private:
    struct AnalysisContribution
    {
        QString sourceId;
        int priority;
        TrackAnalysis analysis;
    };

    SourceInfo &ensureSource(const QString &id, qint64 nowMs);
    qint64 toLocal(SourceInfo &src, const QJsonObject &msg, qint64 nowMs);
    void rebuildMerged(const QString &trackId);

    QMap<QString, SourceInfo> m_sources;
    QHash<QString, QList<AnalysisContribution> > m_contributions;
    QHash<QString, TrackAnalysis> m_merged;
    QHash<QString, TrackInfo> m_trackInfos;
    QHash<QString, Annotations> m_annotations;
    QList<LiveEvent> m_events;
    QList<ControlCommand> m_controls;
    QList<QPair<QString, QPair<QString, int> > > m_analysisRequests;
    QSet<QString> m_requested;
};

} // namespace MusicMode

#endif // MMSOURCES_H
