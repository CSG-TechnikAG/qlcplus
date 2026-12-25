/*
  Q Light Controller Plus
  mmstate.h

  Music Mode: the Musical State Model (concept Section 6) and the state
  builder that fuses all sources (Section 5.3, 17) into it: clock, section,
  energy, events, character and mix state. Includes the T0/T1 inference of
  sections from energy (Section 20.2) and a simple live beat tracker.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMSTATE_H
#define MMSTATE_H

#include <QHash>
#include <QList>
#include <QString>
#include <QVector>

#include "mmsong.h"
#include "mmsources.h"

namespace MusicMode
{

struct StateEvent
{
    StateEvent() : type(EvBeat), confidence(1.0), strength(1.0), lateBeats(0.0),
                   fromTimeline(false), fx(FxNone), amount(0.0), deck(0) { }
    StateEvent(int t, double c, double s = 1.0)
        : type(t), confidence(c), strength(s), lateBeats(0.0), fromTimeline(false),
          fx(FxNone), amount(0.0), deck(0) { }
    int type;
    double confidence;
    double strength;
    double lateBeats;     //!< how late the event is relative to its real time
    bool fromTimeline;    //!< planned from T2+ analysis (lookahead)
    int fx;
    double amount;
    int deck;
};

struct DeckView
{
    DeckView() : weight(0), lowPresence(0), energy(0), tier(T1), positionSec(0),
                 playing(false), section(SecUnknown) { }
    DeckRef ref;
    double weight;
    double lowPresence;
    double energy;
    int tier;
    double positionSec;
    bool playing;
    int section;
    QString trackId;
    QString title;
};

/** The pattern a layer of the song plays now (id empty: unknown). */
struct PatternRef
{
    PatternRef() : variant(0), index(-1), startBeat(0) { }
    QString id;
    int variant;
    int index;          //!< number of the span in the analysis
    double startBeat;
};

struct MusicalState
{
    MusicalState();

    qint64 nowMs;
    double dt;                  //!< seconds since the previous update

    // --- general ---
    int transport;              //!< Transport: playing, paused or stopped
    bool playing;
    bool silence;
    bool sourcesLost;           //!< no data at all for > 2 s (fail-safe)
    int tier;
    QString trackId;
    TrackInfo track;
    bool trackChanged;
    TrackAnalysis analysis;     //!< analysis of the lighting master track
    double positionSec;
    double durationSec;

    // --- clock (6.1) ---
    bool hasClock;
    double clockConfidence;
    double bpm;
    double feelBpm;
    double beatSec;
    double beat;                //!< continuous beat counter (track grid)
    int beatIndex;
    double beatPhase;
    int beatsPerBar;
    int beatInBar;              //!< 1..beatsPerBar
    int barIndex;
    double barPhase;
    int barInPhrase;            //!< 1..phraseLen
    int phraseLen;
    int phraseIndex;
    bool isBeat;
    bool isOffbeat;             //!< half beat edge
    bool isDownbeat;
    bool isPhraseStart;

    // --- section (6.2) ---
    int section;
    int sectionOccurrence;
    int isLastOccurrence;       //!< -1 unknown, 0, 1
    double sectionProgress;     //!< -1 unknown
    double barsToBoundary;      //!< -1 unknown
    int nextSection;
    double sectionConfidence;
    double sectionStartBeat;
    bool sectionChanged;
    bool planned;               //!< section from a T2+ timeline
    bool reducedDrive;          //!< T0/T1 E4 drive at reduced values
    int buildPhase;             //!< 0 none, 1 gather (A), 2 intensify (B), 3 suck (C)
    double buildProgress;       //!< -1 unknown
    int buildEndsInDrop;        //!< -1 unknown, 0 fake build, 1 drop follows
    double beatsToNextHit;      //!< -1 unknown: beats to the next DROP/CHORUS hit
    int nextHitType;
    bool inCut;
    double fillStartBeat;       //!< -1 none: fill of the current phrase
    PatternRef patterns[PatLayerCount];     //!< patterns that play now, by PatternLayer

    // --- energy (6.3) ---
    double energy;
    double energyFast;
    double energyTrend;
    int energyBand;             //!< 0..5 (with hysteresis)
    double lowPresence;
    double brightness;
    double density;
    double vocalPresence;
    double bassEnvelope;
    double melody;              //!< melody / chords stem relative to the track (-1 unknown)
    double riser;               //!< progress of a running riser (-1 none)
    double downlifter;          //!< progress of a running downlifter (-1 none)

    // --- the song as a whole ---
    SongProfile song;
    double power;               //!< share of the show this drop or chorus may use, 1 = everything
    int dropRole;               //!< DropRole of the current drop or chorus
    double strength;            //!< 0..1: how big the analyzer rates this section within the song, -1 unknown
    double fullness;            //!< 0..1: how full this bar is compared with its section
    int hook;                   //!< repeating melody or vocal line that plays now, index in song.hooks, -1 none
    double hookSince;           //!< beats since its last note
    double hookPlace;           //!< 0..1: height or place of that note
    double hookStrength, hookLength;

    // --- events (6.4), this frame ---
    QList<StateEvent> events;

    // --- character (6.5) ---
    double arousal;
    double valence;
    double aggressiveness;
    int mode;
    QString key;
    int genre;
    double genreConfidence;
    bool metal;
    bool halfTime;
    int rbBank;

    // --- mix (6.6) ---
    QList<DeckView> decks;
    DeckRef lightingMaster;
    DeckRef rhythmMaster;
    int transitionState;
    double transitionProgress;
    DeckRef outgoing;
    QString outgoingTrackId;
    bool masterSwitched;

    // --- DJ FX (17.6) ---
    double hpf;                 //!< 0..1 amount
    double lpf;
    bool echo;
    bool loopRoll;
    double loopBeats;
    bool brake;
    bool eqLowKill;
    bool reverb;
    bool scratching;
    bool loopActive;
    int otherFx = FxNone;       //!< flanger, pitch, noise, crush, gate: only the screens use them
    double otherFxAmount = 0.0, otherFxBeats = 0.0, echoBeats = 0.0;

    Annotations annotations;

    bool hasEvent(int type) const;
    const StateEvent *event(int type) const;
};

/** Thresholds E0..E5 (Section 10). */
int energyToBand(double energy);

/** Live beat tracker for T0 (no player clock). */
class LiveBeatTracker
{
public:
    LiveBeatTracker();
    void reset();
    /** Feed one frame; `onset` > 0 marks a kick/onset with that strength. */
    void update(qint64 nowMs, double onset, double externalBpm, double externalPhase);
    double bpm() const { return m_bpm; }
    double confidence() const { return m_confidence; }
    /** Continuous beat counter (free running between onsets). */
    double beatAt(qint64 nowMs) const;

private:
    QList<qint64> m_onsets;
    double m_bpm;
    double m_confidence;
    qint64 m_anchorMs;      //!< time of beat `m_anchorBeat`
    double m_anchorBeat;
    double m_prevOnset;
    qint64 m_lastOnsetMs;
};

class StateBuilder
{
public:
    StateBuilder();

    void reset();

    /** Build the state for `nowMs`. `events` are the live events received
     *  since the previous call (from the registry/hub). `localFeatures` is the
     *  QLC+ audio input (invalid if not used); registry live features win. */
    const MusicalState &update(const SourceRegistry &registry, qint64 nowMs,
                               const QList<LiveEvent> &events,
                               const LiveFeatures &localFeatures);

    const MusicalState &state() const { return m_state; }
    /** What was audible in the last update: from a source or the audio input. */
    const LiveFeatures &live() const { return m_live; }

    /** Operator: force a DROP_HIT on the next downbeat (ARM_DROP). */
    void armDrop() { m_armDrop = true; }
    /** Operator: run a BUILD for `bars` ending on a bar boundary (FORCE_BUILD). */
    void forceBuild(int bars);
    void cancelForced();
    bool forcedBuildActive() const { return m_forceBuildEndBeat > 0; }

private:
    struct DeckCalc
    {
        DeckCalc() : state(NULL), weight(0), lowPresence(0), energy(0), position(0),
                     hasAnalysis(false) { }
        DeckRef ref;
        const DeckState *state;
        TrackInfo info;
        double weight;
        double lowPresence;
        double energy;
        double position;
        bool hasAnalysis;
        TrackAnalysis analysis;
    };

    void computeDecks(const SourceRegistry &registry, qint64 nowMs, QList<DeckCalc> &decks);
    void chooseMasters(QList<DeckCalc> &decks, qint64 nowMs);
    void computeClock(const DeckCalc *master, const LiveFeatures &live, qint64 nowMs);
    void computeEnergy(const QList<DeckCalc> &decks, const DeckCalc *master,
                       const LiveFeatures &live, double liveNorm);
    /** Energy of a deck relative to its own track: section type, loudness
     *  within the track's range, drums and bass. */
    double structuralEnergy(const DeckCalc &deck);
    void computeSectionPlanned(const DeckCalc &master);
    void computeSectionInferred();
    void computeEvents(const QList<DeckCalc> &decks, const DeckCalc *master,
                       const DeckCalc *rhythm, const LiveFeatures &live,
                       double liveNorm, const QList<LiveEvent> &events);
    void computeCharacter(const DeckCalc *master);
    void computeSong();
    void applyForced();
    void addEvent(const StateEvent &e);
    double liveNormalise(double rms);

    MusicalState m_state;
    LiveFeatures m_live;
    LiveBeatTracker m_tracker;

    QString m_masterKey;
    QString m_pendingMasterKey;
    double m_pendingSinceBeat;
    QString m_rhythmKey;
    qint64 m_lastUpdateMs;
    qint64 m_lastDataMs;
    double m_prevBeat;
    int m_prevSection;
    QString m_prevTrackId;
    QHash<QString, double> m_prevPositions;

    // energy
    double m_liveMaxDb;
    QVector<double> m_energyHistory;   //!< one sample per beat
    QVector<double> m_lowHistory;
    double m_bandCandidateSince;
    int m_bandCandidate;
    double m_prevRawEnergy;
    double m_silentSinceMs;
    double m_slowEnergy;
    struct EnergyRange
    {
        EnergyRange() : samples(-1), low(0), high(1) { }
        int samples;
        double low, high;
    };
    QHash<QString, EnergyRange> m_energyRange;  //!< loudness range per track
    QHash<QString, EnergyRange> m_melodyRange;  //!< range of the melody stem per track
    static void updateRange(EnergyRange &range, const Curve &curve);
    qint64 m_liveSinceMs;                       //!< live signal while a deck is paused
    int m_onsetCount;

    // T0/T1 inference
    int m_inferCandidate;
    double m_inferCandidateSinceBeat;
    double m_trackStartBeat;
    int m_peakCount;
    int m_inferredSection;
    bool m_dropPending;
    double m_lowAbsentSinceBeat;

    // cuts / onsets
    bool m_liveInCut;
    double m_cutSinceMs;
    double m_prevKick;
    double m_prevSnare;
    double m_prevHat;
    bool m_vocalOn;

    // operator
    bool m_armDrop;
    double m_forceBuildStartBeat;
    double m_forceBuildEndBeat;

    qint64 m_genreChangeMs;
    QString m_songKey;
};

} // namespace MusicMode

#endif // MMSTATE_H
