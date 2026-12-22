/*
  Q Light Controller Plus
  musicmodestate.h

  Data model of the concept-based Music Mode:
   - input records delivered by data sources (DJ software, SongRequest,
     QLC+ audio input) through the Music Data API v1 (see MUSIC-DATA-API.md)
   - the normalised Musical State Model (concept section 6) that the
     Show Director consumes.

  All JSON parsing/serialisation of the API lives here so that it is
  independent of the transport and unit-testable.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODESTATE_H
#define MUSICMODESTATE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

#include "musicmodetypes.h"

namespace LiveMusic { struct Song; struct Playback; }

/** @addtogroup engine Engine
 * @{
 */

namespace MusicMode
{

static const int ApiProtocolVersion = 1;

/*****************************************************************************
 * Input: pre-analysis of a track (tiers T2..T4)
 *****************************************************************************/

struct TrackInfo
{
    TrackInfo() : duration(0) { }
    QString id;
    QString title;
    QString artist;
    QString album;
    QString genre;
    double duration;
    bool isEmpty() const { return id.isEmpty() && title.isEmpty(); }
};

/** Beat grid. Either a constant/segmented tempo anchored at a downbeat, or
 *  an explicit list of beat times (variable tempo). */
struct BeatGrid
{
    BeatGrid() : anchor(0), bpm(0), beatsPerBar(4), firstDownbeatIndex(0) { }

    struct Segment { double start; double bpm; double anchorBeat; };

    bool isValid() const { return bpm > 20.0 || beats.size() >= 4; }
    /** Absolute beat number (0 = anchor downbeat) at a track time. */
    double beatAt(double time) const;
    /** Track time of an absolute beat number. */
    double timeAt(double beat) const;
    /** Tempo at a track time. */
    double bpmAt(double time) const;

    double anchor;              //!< time (s) of beat 0, a downbeat
    double bpm;
    int beatsPerBar;
    QVector<double> beats;      //!< optional explicit beat times (s)
    int firstDownbeatIndex;     //!< index in beats[] of the first downbeat
    QList<Segment> segments;    //!< optional tempo changes (computed)
};

struct SectionSpan
{
    SectionSpan() : start(0), end(0), type(SectionType::Unknown), occurrence(0),
        isLast(-1), energy(-1), confidence(0.8), fillBeat(-1) { }
    double start;
    double end;
    SectionType type;
    int occurrence;        //!< 1-based, 0 = compute
    int isLast;            //!< -1 unknown, 0 no, 1 yes (computed when 0..1 unknown)
    double energy;         //!< 0..1 or -1
    double confidence;
    double fillBeat;       //!< track time where a phrase-end fill starts, or -1
    QString label;         //!< original label (e.g. "Up 2", "Chorus")
};

struct TimedEvent
{
    TimedEvent() : time(0), type(EventType::Unknown), confidence(1.0),
        duration(0), strength(1.0), fx(DjFxType::None), amount(0), progress(-1) { }
    double time;           //!< track time (s) for track events, engine ms for live
    EventType type;
    double confidence;
    double duration;       //!< seconds (risers, cuts, fills)
    double strength;
    DjFxType fx;
    double amount;
    double progress;       //!< riser progress 0..1 if known
    QString deck;
};

struct Cue
{
    Cue() : time(0) { }
    double time;
    QString name;
};

/** Regularly sampled curves (energy preview, bands, stems). */
struct Curve
{
    Curve() : hop(0.5) { }
    bool isEmpty() const { return values.isEmpty(); }
    double at(double time) const;
    double hop;
    QVector<float> values;
};

struct Character
{
    Character() : arousal(-1), valence(-1), aggressiveness(-1), danceability(-1),
        mode(0), genre(GenreFamily::Universal), genreConfidence(0),
        halfTime(false), lightingBank(0), moodClass(0) { }
    double arousal;          //!< 0..1, -1 unknown
    double valence;          //!< 0..1, -1 unknown
    double aggressiveness;
    double danceability;
    int mode;                //!< 1 major, -1 minor, 0 unknown
    QString key;             //!< Camelot code, e.g. "8A"
    GenreFamily genre;
    double genreConfidence;
    QStringList tags;
    bool halfTime;
    int lightingBank;        //!< rekordbox lighting bank 0..8
    int moodClass;           //!< rekordbox phrase mood 1 high, 2 mid, 3 low
};

struct Annotations
{
    Annotations() : noStrobe(false), noBlinder(false), noFog(false),
        energyBias(0), moment(Moment::None), genre(GenreFamily::Universal),
        hasGenre(false) { }
    bool noStrobe;
    bool noBlinder;
    bool noFog;
    int energyBias;          //!< -2..+2
    Moment moment;
    QString palette;
    GenreFamily genre;
    bool hasGenre;
};

struct TrackAnalysis
{
    TrackAnalysis() : tier(0), phraseBars(8) { }

    bool hasStructure() const { return sections.isEmpty() == false; }
    bool hasGrid() const { return grid.isValid(); }
    /** Effective information tier of this analysis (T1..T4). */
    int effectiveTier() const;
    const SectionSpan *sectionAt(double time, int *index = NULL) const;
    /** Fill occurrence and last-occurrence fields. */
    void finalise();

    TrackInfo track;
    QString source;
    int tier;                //!< declared tier, 0 = derive
    BeatGrid grid;
    int phraseBars;
    QList<SectionSpan> sections;
    QList<TimedEvent> events;   //!< drops, cuts, impacts, fills, risers, vocals, key changes
    QList<Cue> cues;
    Curve energy;               //!< 0..1 per hop
    Curve low;
    Curve mid;
    Curve high;
    Curve brightness;
    Curve stemDrums;
    Curve stemBass;
    Curve stemVocals;
    Curve stemOther;
    Character character;
    Annotations annotations;
};

/*****************************************************************************
 * Input: live deck, mixer and audio features
 *****************************************************************************/

struct MixerChannel
{
    MixerChannel() : fader(-1), crossfaderGain(-1), eqLow(-1), eqMid(-1), eqHigh(-1),
        filter(0), fx(DjFxType::None), fxAmount(0) { }
    double fader;            //!< 0..1, -1 unknown
    double crossfaderGain;   //!< 0..1 effective gain from crossfader, -1 unknown
    double eqLow;            //!< 0..1 (0.5 = neutral? no: 1 = unity, 0 = kill), -1 unknown
    double eqMid;
    double eqHigh;
    double filter;           //!< -1 LPF .. 0 off .. +1 HPF
    DjFxType fx;
    double fxAmount;
};

struct DeckInput
{
    DeckInput() : playing(false), position(0), tempoRatio(1.0), bpm(0),
        beat(-1), beatPhase(-1), onAir(-1), isMaster(false), loopActive(false),
        loopBeats(0), sourceTimeMs(-1), receivedMs(0), hasMixer(false) { }
    QString deck;
    QString source;
    bool playing;
    double position;         //!< track seconds at sourceTimeMs
    double tempoRatio;       //!< playback speed (pitch fader), 1 = original
    double bpm;              //!< current (pitched) tempo
    double beat;             //!< absolute beat number at position, -1 unknown
    double beatPhase;        //!< 0..1, -1 unknown
    int onAir;               //!< -1 unknown, 0/1
    bool isMaster;
    bool loopActive;
    double loopBeats;
    TrackInfo track;
    double sourceTimeMs;
    double receivedMs;
    MixerChannel mixer;
    bool hasMixer;
};

struct Onset
{
    Onset() : type(EventType::Kick), strength(1.0), timeMs(0) { }
    EventType type;
    double strength;
    double timeMs;
};

struct LiveFeatures
{
    LiveFeatures() : timeMs(0), energy(-1), rmsDb(-100), sub(-1), low(-1), mid(-1),
        high(-1), brightness(-1), flux(-1), vocal(-1), silence(false) { }
    QString deck;            //!< empty / "master" = master output
    double timeMs;
    double energy;           //!< 0..1 if supplied
    double rmsDb;
    double sub;
    double low;
    double mid;
    double high;
    double brightness;
    double flux;
    double vocal;
    bool silence;
    QList<Onset> onsets;
};

/** Operator control (concept section 18) sent by the UI or the API. */
struct ControlCommand
{
    ControlCommand() : value(1.0), state(true) { }
    QString control;         //!< BLACKOUT, STROBE, MOMENT, ...
    double value;
    bool state;              //!< press/latch on (true) or release (false)
    QString text;            //!< palette id, moment name, genre, venue
};

/*****************************************************************************
 * Output: Musical State Model (concept section 6)
 *****************************************************************************/

struct ClockState
{
    ClockState() : valid(false), bpm(120), feelBpm(120), beatPos(0), beatPhase(0),
        beatInBar(1), barInPhrase(1), phraseLen(8), beatsPerBar(4), bar(0), phrase(0),
        isBeat(false), isDownbeat(false), isPhraseStart(false), confidence(0) { }
    bool valid;
    double bpm;
    double feelBpm;
    double beatPos;          //!< continuous absolute beat count
    double beatPhase;
    int beatInBar;
    int barInPhrase;
    int phraseLen;
    int beatsPerBar;
    qint64 bar;
    qint64 phrase;
    bool isBeat;
    bool isDownbeat;
    bool isPhraseStart;
    double confidence;
    double beatSec() const { return 60.0 / qMax(20.0, bpm); }
};

struct SectionState
{
    SectionState() : type(SectionType::Unknown), occurrence(1), isLast(-1),
        progress(-1), barsToBoundary(-1), secondsToBoundary(-1),
        nextType(SectionType::Unknown), confidence(0), startMs(0), inferred(true) { }
    SectionType type;
    int occurrence;
    int isLast;
    double progress;
    double barsToBoundary;
    double secondsToBoundary;
    SectionType nextType;
    double confidence;
    double startMs;
    bool inferred;
};

struct EnergyState
{
    EnergyState() : energy(0), energyFast(0), trend(0), band(0), lowPresence(0),
        brightness(0.5), density(0), liveOverride(false) { }
    double energy;
    double energyFast;
    double trend;
    int band;                //!< 0..5 (E0..E5)
    double lowPresence;
    double brightness;
    double density;
    bool liveOverride;       //!< live audio contradicts the analysis (5.3)
};

struct DeckSummary
{
    DeckSummary() : playing(false), weight(0), tier(0), energy(0), lowPresence(0),
        section(SectionType::Unknown), position(0), duration(0), bpm(0) { }
    QString deck;
    QString source;
    bool playing;
    double weight;
    int tier;
    double energy;
    double lowPresence;
    SectionType section;
    double position;
    double duration;
    double bpm;
    TrackInfo track;
};

struct MixState
{
    MixState() : transition(TransitionState::None), progress(0) { }
    QString lightingMaster;
    QString rhythmMaster;
    TransitionState transition;
    double progress;
    QString incoming;
    QList<DeckSummary> decks;
};

struct MusicState
{
    MusicState() : nowMs(0), signal(false), tier(0), trackChanged(false),
        trackPosition(0), trackDuration(0), djFx(DjFxType::None), djFxAmount(0),
        loopActive(false), secondsToDrop(-1), vocalPresence(-1) { }

    double nowMs;
    bool signal;             //!< music present (audio or playing deck)
    int tier;                //!< tier of the lighting master
    ClockState clock;
    SectionState section;
    EnergyState energy;
    QList<TimedEvent> events;   //!< events that fired during this update
    Character character;
    Annotations annotations;
    MixState mix;
    TrackInfo track;
    QString trackKey;
    bool trackChanged;
    double trackPosition;
    double trackDuration;
    DjFxType djFx;
    double djFxAmount;
    bool loopActive;
    double secondsToDrop;    //!< lookahead (T2+): seconds to the next drop/peak, -1 none
    double vocalPresence;

    bool hasEvent(EventType type) const;
    const TimedEvent *event(EventType type) const;
};

/*****************************************************************************
 * JSON (Music Data API v1)
 *****************************************************************************/

namespace Json
{
TrackInfo trackInfo(const QJsonObject &obj);
QJsonObject toJson(const TrackInfo &info);
TrackAnalysis trackAnalysis(const QJsonObject &obj, QString *error = NULL);
DeckInput deckState(const QJsonObject &obj, double receivedMs);
LiveFeatures liveFeatures(const QJsonObject &obj, double receivedMs);
TimedEvent event(const QJsonObject &obj);
ControlCommand control(const QJsonObject &obj);
MixerChannel mixerChannel(const QJsonObject &obj);
QJsonObject toJson(const MusicState &state);
/** Parse rekordbox-style phrase analysis (Appendix A) into sections. */
QList<SectionSpan> sectionsFromPhrases(const QJsonObject &phrases, double duration,
                                       double bpm, Character *character = NULL);
}

/*****************************************************************************
 * Legacy adapter: SongRequest analysis (LiveMusic::Song) -> TrackAnalysis
 *****************************************************************************/

TrackAnalysis analysisFromLegacySong(const LiveMusic::Song &song);
DeckInput deckFromLegacyPlayback(const LiveMusic::Playback &playback,
                                 double receivedMs, const QString &deck);

} // namespace MusicMode

/** @} */

#endif // MUSICMODESTATE_H
