/*
  Q Light Controller Plus
  musicmodefusion.h

  Stage [A] of the Music Mode pipeline: fuses every data source (decks of
  the DJ software, SongRequest playback, live audio features from a source
  or from the QLC+ audio input) into the tier-independent Musical State
  Model (concept sections 5, 6, 7, 17, 20.2).

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODEFUSION_H
#define MUSICMODEFUSION_H

#include <QMap>
#include <QVector>
#include <QPair>

#include "musicmodestate.h"

/** @addtogroup engine Engine
 * @{
 */

namespace MusicMode
{

/** Rolling energy normaliser/smoother for one signal. */
class EnergyTracker
{
public:
    EnergyTracker();
    void reset();
    /** Feed a raw 0..1 value; returns the normalised 0..1 value. */
    double feed(double raw, double nowMs, double beatSec, const Parameters &p);
    double smooth() const { return m_smooth; }
    double fast() const { return m_fast; }
    double trend(double nowMs, double beatSec) const;

private:
    QVector<QPair<double, double> > m_history; //!< (ms, raw) every ~100 ms
    QVector<QPair<double, double> > m_trend;   //!< (ms, smooth) every ~1/4 beat
    double m_lo;
    double m_hi;
    double m_lastSampleMs;
    double m_lastStatsMs;
    double m_lastFeedMs;
    double m_smooth;
    double m_fast;
    bool m_init;
};

/** Simple live beat tracker for tier T0 (onsets or QLC+ beat detector). */
class BeatTracker
{
public:
    BeatTracker();
    void reset();
    void addBeat(double nowMs, double strength, double bpmHint = 0);
    bool valid(double nowMs) const;
    double bpm() const { return m_bpm; }
    double confidence(double nowMs) const;
    /** Continuous beat position predicted at nowMs. */
    double beatPos(double nowMs) const;

private:
    QVector<double> m_beats;
    double m_bpm;
    double m_anchorMs;
    double m_anchorBeat;
    double m_regularity;
};

class Fusion
{
public:
    Fusion();
    ~Fusion();

    void setParameters(const Parameters &parameters);
    const Parameters &parameters() const { return m_params; }

    /** Dispatch one Music Data API message (deck.state, track.analysis,
     *  live.features, event, mixer.state). Control and hello messages are
     *  handled by the engine. Returns false on invalid input. */
    bool ingest(const QJsonObject &message, double nowMs, QString *error = NULL);

    void setDeckState(const DeckInput &state);
    void setTrackAnalysis(const QString &deck, const TrackAnalysis &analysis);
    void addLiveFeatures(const LiveFeatures &features);
    /** A live event pushed by a source (track time ignored, fired now). */
    void addLiveEvent(const TimedEvent &event, double nowMs);
    void setMixer(const QString &deck, const MixerChannel &mixer);
    void removeDeck(const QString &deck);
    void removeSource(const QString &source);

    /** QLC+ audio input fallback (only used when no source sends features). */
    void addLocalAudio(const LiveFeatures &features);
    void addLocalBeat(double nowMs, double bpm);

    MusicState update(double nowMs);
    const MusicState &state() const { return m_state; }
    void reset();

    QStringList deckIds() const { return m_decks.keys(); }
    bool hasDeck(const QString &deck) const { return m_decks.contains(deck); }
    /** Analysis currently known for a deck (NULL if none). */
    const TrackAnalysis *analysis(const QString &deck) const;

private:
    struct Deck
    {
        Deck();
        DeckInput input;
        bool hasInput;
        TrackAnalysis analysis;
        bool hasAnalysis;
        QString analysisKey;
        LiveFeatures features;
        double featuresMs;
        QList<Onset> onsets;           //!< pending onsets
        QList<TimedEvent> liveEvents;  //!< pending live events
        QVector<double> onsetHistoryMs;
        double lastPos;
        double lastBeat;
        bool init;
        double weight;
        double lowPresence;
        double energy;
        double lowLevelNorm;
        EnergyTracker energyTracker;
        EnergyTracker lowTracker;
        BeatTracker beatTracker;
        // per-track analysis normalisation
        double curveLo;
        double curveHi;
        // inference (T0/T1)
        SectionType inferred;
        SectionType candidate;
        double candidateSinceBeat;
        double inferredSinceBeat;
        double sectionStartMs;
        double trackStartMs;
        QMap<int, int> occurrences;
        double lowAbsentSinceBeat;
        double lastLowPresence;
        QVector<QPair<double, double> > lowHistory; //!< (beat, lowPresence)
        // cut detection
        double cutSinceMs;
        bool inCut;
        // silence detection
        double silentSinceMs;
        // band hysteresis
        int band;
        int bandCandidate;
        double bandCandidateSinceBeat;
        QString trackKey;
        DjFxType fx;
        double fxAmount;
        double fxSinceMs;
    };

    struct DeckEval
    {
        DeckEval() : deck(NULL), playing(false), tier(0), pos(0), duration(0),
            weight(0), signalPresent(false) { }
        Deck *deck;
        bool playing;
        int tier;
        double pos;
        double duration;
        double weight;
        bool signalPresent;
        ClockState clock;
        SectionState section;
        EnergyState energy;
        QList<TimedEvent> events;
        double secondsToDrop;
        double vocal;
    };

    DeckEval evaluate(Deck &deck, double nowMs, double dtMs);
    void evalClock(Deck &deck, DeckEval &ev, double nowMs);
    void evalEnergy(Deck &deck, DeckEval &ev, double nowMs);
    void evalSection(Deck &deck, DeckEval &ev, double nowMs);
    void evalEvents(Deck &deck, DeckEval &ev, double nowMs);
    void inferSection(Deck &deck, DeckEval &ev, double nowMs);
    double deckWeight(const Deck &deck, double nowMs) const;
    bool featuresFor(const Deck &deck, double nowMs, LiveFeatures &out) const;
    Deck *deckFor(const QString &id, bool create);
    void finishClock(ClockState &clock, double beatPos, double bpm, int beatsPerBar,
                     int phraseLen, double phraseAnchorBeat) const;

    Parameters m_params;
    QMap<QString, Deck *> m_decks;
    LiveFeatures m_masterFeatures;
    double m_masterFeaturesMs;
    LiveFeatures m_localFeatures;
    double m_localFeaturesMs;
    BeatTracker m_localBeats;
    QList<Onset> m_masterOnsets;
    QList<Onset> m_localOnsets;
    MusicState m_state;
    double m_lastUpdateMs;
    // lighting master hysteresis
    QString m_lightingMaster;
    QString m_masterCandidate;
    double m_masterCandidateSinceMs;
    QString m_rhythmMaster;
    double m_overlapSinceMs;
    QString m_incoming;
    QString m_lastTrackKey;
    double m_lastSignalMs;
};

} // namespace MusicMode

/** @} */

#endif // MUSICMODEFUSION_H
