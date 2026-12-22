/*
  Q Light Controller Plus
  musicmodefusion.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtMath>

#include <algorithm>

#include "musicmodefusion.h"

namespace MusicMode
{

static double clamp01(double v)
{
    return qBound(0.0, v, 1.0);
}

static double dbToEnergy(double db)
{
    return clamp01((db + 45.0) / 42.0);
}

static double approach(double current, double target, double dtSec, double tauSec)
{
    if (tauSec <= 1e-4)
        return target;
    const double k = 1.0 - std::exp(-qMax(0.0, dtSec) / tauSec);
    return current + (target - current) * k;
}

static bool isPeakSection(SectionType t)
{
    return t == SectionType::Drop || t == SectionType::Chorus;
}

static int bandFor(double e)
{
    if (e < 0.10) return 0;
    if (e < 0.30) return 1;
    if (e < 0.50) return 2;
    if (e < 0.70) return 3;
    if (e < 0.85) return 4;
    return 5;
}

static double floorMod(double a, double b)
{
    return a - b * std::floor(a / b);
}

/*****************************************************************************
 * EnergyTracker
 *****************************************************************************/

EnergyTracker::EnergyTracker()
{
    reset();
}

void EnergyTracker::reset()
{
    m_history.clear();
    m_trend.clear();
    m_lo = 0.0;
    m_hi = 1.0;
    m_lastSampleMs = -1e12;
    m_lastStatsMs = -1e12;
    m_lastFeedMs = -1.0;
    m_smooth = 0.0;
    m_fast = 0.0;
    m_init = false;
}

double EnergyTracker::feed(double raw, double nowMs, double beatSec, const Parameters &p)
{
    raw = clamp01(raw);
    if (nowMs - m_lastSampleMs >= 100.0)
    {
        m_history.append(qMakePair(nowMs, raw));
        m_lastSampleMs = nowMs;
        const double windowMs = p.energyNormWindow * 1000.0;
        while (m_history.isEmpty() == false && nowMs - m_history.first().first > windowMs)
            m_history.removeFirst();
    }
    if (nowMs - m_lastStatsMs >= 500.0 && m_history.size() >= 8)
    {
        QVector<double> values;
        values.reserve(m_history.size());
        for (const QPair<double, double> &h : m_history)
            values.append(h.second);
        std::sort(values.begin(), values.end());
        m_lo = values.at(int((values.size() - 1) * 0.10));
        m_hi = values.at(int((values.size() - 1) * 0.95));
        m_lastStatsMs = nowMs;
    }

    // Relative part makes quiet and loud masters behave alike; the absolute
    // part keeps silence and real dynamics meaningful.
    double relative = raw;
    if (m_history.size() >= 8 && m_hi - m_lo > 0.08)
        relative = clamp01((raw - m_lo) / (m_hi - m_lo));
    const double norm = clamp01(0.6 * relative + 0.4 * raw);

    const double dt = (m_lastFeedMs < 0.0) ? 0.0 : (nowMs - m_lastFeedMs) / 1000.0;
    m_lastFeedMs = nowMs;
    if (m_init == false)
    {
        m_smooth = norm;
        m_fast = norm;
        m_init = true;
    }
    else
    {
        const double tau = (norm > m_smooth ? p.energyAttackBeats : p.energyReleaseBeats) * beatSec;
        m_smooth = approach(m_smooth, norm, dt, tau / 3.0);
        m_fast = approach(m_fast, norm, dt, beatSec * 0.25 / 3.0);
    }

    if (m_trend.isEmpty() || nowMs - m_trend.last().first >= beatSec * 250.0)
    {
        m_trend.append(qMakePair(nowMs, m_smooth));
        while (m_trend.size() > 4 && nowMs - m_trend.first().first > beatSec * 16000.0 * 1.2)
            m_trend.removeFirst();
    }
    return norm;
}

double EnergyTracker::trend(double nowMs, double beatSec) const
{
    if (m_trend.size() < 3)
        return 0.0;
    // slope over the last ~3 bars (12 beats)
    const double horizon = beatSec * 12000.0;
    const QPair<double, double> *old = &m_trend.first();
    for (const QPair<double, double> &t : m_trend)
    {
        if (nowMs - t.first <= horizon)
        {
            old = &t;
            break;
        }
    }
    const double dv = m_smooth - old->second;
    return qBound(-1.0, dv / 0.4, 1.0);
}

/*****************************************************************************
 * BeatTracker
 *****************************************************************************/

BeatTracker::BeatTracker()
{
    reset();
}

void BeatTracker::reset()
{
    m_beats.clear();
    m_bpm = 0.0;
    m_anchorMs = 0.0;
    m_anchorBeat = 0.0;
    m_regularity = 0.0;
}

void BeatTracker::addBeat(double nowMs, double strength, double bpmHint)
{
    Q_UNUSED(strength)
    if (m_beats.isEmpty() == false && nowMs - m_beats.last() < 200.0)
        return; // > 300 BPM: ignore double triggers
    m_beats.append(nowMs);
    while (m_beats.size() > 24)
        m_beats.removeFirst();

    if (m_beats.size() >= 4)
    {
        QVector<double> intervals;
        for (int i = 1; i < m_beats.size(); i++)
        {
            double iv = m_beats.at(i) - m_beats.at(i - 1);
            // fold into 60..200 BPM
            while (iv > 1000.0) iv /= 2.0;
            while (iv < 300.0) iv *= 2.0;
            intervals.append(iv);
        }
        QVector<double> sorted = intervals;
        std::sort(sorted.begin(), sorted.end());
        const double median = sorted.at(sorted.size() / 2);
        double dev = 0.0;
        for (double iv : intervals)
            dev += qAbs(iv - median);
        dev /= intervals.size();
        m_regularity = clamp01(1.0 - dev / (median * 0.25));
        double bpm = 60000.0 / median;
        if (bpmHint > 40.0 && qAbs(bpmHint - bpm) / bpm < 0.08)
            bpm = bpmHint;
        m_bpm = bpm;
    }
    else if (bpmHint > 40.0)
    {
        m_bpm = bpmHint;
        m_regularity = 0.4;
    }

    if (m_bpm > 20.0)
    {
        // re-anchor the phase to the newest beat, keep the running count
        const double predicted = beatPos(nowMs);
        m_anchorBeat = std::round(predicted);
        m_anchorMs = nowMs;
    }
}

bool BeatTracker::valid(double nowMs) const
{
    return m_bpm > 20.0 && m_beats.isEmpty() == false && nowMs - m_beats.last() < 4000.0;
}

double BeatTracker::confidence(double nowMs) const
{
    if (valid(nowMs) == false)
        return 0.0;
    const double age = (nowMs - m_beats.last()) / 1000.0;
    return clamp01(m_regularity * (m_beats.size() >= 8 ? 1.0 : 0.7) * (age < 2.0 ? 1.0 : 0.5));
}

double BeatTracker::beatPos(double nowMs) const
{
    if (m_bpm <= 20.0)
        return 0.0;
    return m_anchorBeat + (nowMs - m_anchorMs) / 1000.0 * m_bpm / 60.0;
}

/*****************************************************************************
 * Fusion
 *****************************************************************************/

Fusion::Deck::Deck()
    : hasInput(false), hasAnalysis(false), featuresMs(-1e12), lastPos(-1), lastBeat(-1e9),
      init(false), weight(0), lowPresence(0), energy(0), lowLevelNorm(0),
      curveLo(0), curveHi(1),
      inferred(SectionType::Unknown), candidate(SectionType::Unknown),
      candidateSinceBeat(0), inferredSinceBeat(0), sectionStartMs(0), trackStartMs(0),
      lowAbsentSinceBeat(-1), lastLowPresence(0), cutSinceMs(-1), inCut(false),
      silentSinceMs(-1), band(0), bandCandidate(0), bandCandidateSinceBeat(0),
      fx(DjFxType::None), fxAmount(0), fxSinceMs(0)
{
}

Fusion::Fusion()
    : m_masterFeaturesMs(-1e12)
    , m_localFeaturesMs(-1e12)
    , m_lastUpdateMs(-1)
    , m_masterCandidateSinceMs(0)
    , m_overlapSinceMs(-1)
    , m_lastSignalMs(-1e12)
{
}

Fusion::~Fusion()
{
    qDeleteAll(m_decks);
}

void Fusion::setParameters(const Parameters &parameters)
{
    m_params = parameters;
}

void Fusion::reset()
{
    qDeleteAll(m_decks);
    m_decks.clear();
    m_masterFeaturesMs = -1e12;
    m_localFeaturesMs = -1e12;
    m_localBeats.reset();
    m_masterOnsets.clear();
    m_localOnsets.clear();
    m_state = MusicState();
    m_lastUpdateMs = -1;
    m_lightingMaster.clear();
    m_masterCandidate.clear();
    m_rhythmMaster.clear();
    m_overlapSinceMs = -1;
    m_incoming.clear();
    m_lastTrackKey.clear();
}

Fusion::Deck *Fusion::deckFor(const QString &id, bool create)
{
    const QString key = id.isEmpty() ? QStringLiteral("A") : id;
    Deck *d = m_decks.value(key, NULL);
    if (d == NULL && create)
    {
        d = new Deck();
        m_decks.insert(key, d);
    }
    return d;
}

const TrackAnalysis *Fusion::analysis(const QString &deck) const
{
    const Deck *d = m_decks.value(deck, NULL);
    return (d != NULL && d->hasAnalysis) ? &d->analysis : NULL;
}

bool Fusion::ingest(const QJsonObject &message, double nowMs, QString *error)
{
    const QString type = message.value("type").toString();
    if (type == "deck.state")
    {
        setDeckState(Json::deckState(message, nowMs));
        return true;
    }
    if (type == "track.analysis")
    {
        QString err;
        TrackAnalysis a = Json::trackAnalysis(message, &err);
        if (err.isEmpty() == false)
        {
            if (error != NULL)
                *error = err;
            return false;
        }
        setTrackAnalysis(message.value("deck").toString(), a);
        return true;
    }
    if (type == "live.features")
    {
        addLiveFeatures(Json::liveFeatures(message, nowMs));
        return true;
    }
    if (type == "event")
    {
        TimedEvent e = Json::event(message);
        if (e.type == EventType::Unknown)
        {
            if (error != NULL)
                *error = QStringLiteral("unknown event type");
            return false;
        }
        addLiveEvent(e, nowMs);
        return true;
    }
    if (type == "mixer.state")
    {
        for (const QJsonValue &cv : message.value("channels").toArray())
        {
            const QJsonObject c = cv.toObject();
            setMixer(c.value("deck").toString(), Json::mixerChannel(c));
        }
        return true;
    }
    if (type == "deck.remove")
    {
        removeDeck(message.value("deck").toString());
        return true;
    }
    if (error != NULL)
        *error = QStringLiteral("unsupported message type '%1'").arg(type);
    return false;
}

void Fusion::setDeckState(const DeckInput &state)
{
    Deck *d = deckFor(state.deck, true);
    const MixerChannel previousMixer = d->input.mixer;
    const bool hadMixer = d->input.hasMixer;
    d->input = state;
    if (state.hasMixer == false && hadMixer)
    {
        d->input.mixer = previousMixer;
        d->input.hasMixer = true;
    }
    d->hasInput = true;

    const QString key = state.track.id.isEmpty()
            ? state.track.artist + "|" + state.track.title : state.track.id;
    if (key != d->trackKey && key != "|")
    {
        d->trackKey = key;
        d->trackStartMs = state.receivedMs;
        d->occurrences.clear();
        d->inferred = SectionType::Unknown;
        d->candidate = SectionType::Unknown;
        d->init = false;
        d->energyTracker.reset();
        d->lowTracker.reset();
        if (d->hasAnalysis && d->analysisKey != key
                && d->analysis.track.title != state.track.title)
            d->hasAnalysis = false;
    }
}

void Fusion::setTrackAnalysis(const QString &deck, const TrackAnalysis &analysis)
{
    Deck *d = deckFor(deck, true);
    d->analysis = analysis;
    d->hasAnalysis = true;
    d->analysisKey = analysis.track.id.isEmpty()
            ? analysis.track.artist + "|" + analysis.track.title : analysis.track.id;

    // Per-track normalisation of the energy preview.
    if (analysis.energy.isEmpty() == false)
    {
        QVector<float> v = analysis.energy.values;
        std::sort(v.begin(), v.end());
        d->curveLo = v.at(int((v.size() - 1) * 0.05));
        d->curveHi = v.at(int((v.size() - 1) * 0.97));
        if (d->curveHi - d->curveLo < 0.05)
        {
            d->curveLo = 0.0;
            d->curveHi = 1.0;
        }
    }
}

void Fusion::addLiveFeatures(const LiveFeatures &features)
{
    const QString deck = features.deck.trimmed();
    if (deck.isEmpty() || deck.compare("master", Qt::CaseInsensitive) == 0)
    {
        m_masterFeatures = features;
        m_masterFeaturesMs = features.timeMs;
        m_masterOnsets.append(features.onsets);
        return;
    }
    Deck *d = deckFor(deck, true);
    d->features = features;
    d->featuresMs = features.timeMs;
    d->onsets.append(features.onsets);
}

void Fusion::addLiveEvent(const TimedEvent &event, double nowMs)
{
    TimedEvent e = event;
    e.time = nowMs;
    Deck *d = NULL;
    if (e.deck.isEmpty() == false)
        d = deckFor(e.deck, true);
    else if (m_lightingMaster.isEmpty() == false)
        d = deckFor(m_lightingMaster, false);
    if (d == NULL && m_decks.isEmpty() == false)
        d = m_decks.first();
    if (d == NULL)
        d = deckFor(QStringLiteral("A"), true);
    if (e.type == EventType::DjFx)
    {
        d->fx = e.fx;
        d->fxAmount = e.amount;
        d->fxSinceMs = nowMs;
    }
    d->liveEvents.append(e);
}

void Fusion::setMixer(const QString &deck, const MixerChannel &mixer)
{
    Deck *d = deckFor(deck, true);
    d->input.mixer = mixer;
    d->input.hasMixer = true;
}

void Fusion::removeDeck(const QString &deck)
{
    Deck *d = m_decks.take(deck);
    delete d;
}

void Fusion::removeSource(const QString &source)
{
    QStringList remove;
    for (auto it = m_decks.constBegin(); it != m_decks.constEnd(); ++it)
        if (it.value()->input.source == source)
            remove << it.key();
    for (const QString &k : remove)
        removeDeck(k);
}

void Fusion::addLocalAudio(const LiveFeatures &features)
{
    m_localFeatures = features;
    m_localFeaturesMs = features.timeMs;
    m_localOnsets.append(features.onsets);
}

void Fusion::addLocalBeat(double nowMs, double bpm)
{
    m_localBeats.addBeat(nowMs, 1.0, bpm);
}

bool Fusion::featuresFor(const Deck &deck, double nowMs, LiveFeatures &out) const
{
    if (nowMs - deck.featuresMs < 1000.0)
    {
        out = deck.features;
        return true;
    }
    if (nowMs - m_masterFeaturesMs < 1000.0
            && (m_decks.size() <= 1 || m_lightingMaster.isEmpty()
                || m_decks.value(m_lightingMaster) == &deck))
    {
        out = m_masterFeatures;
        return true;
    }
    if (nowMs - m_localFeaturesMs < 1000.0
            && (m_decks.size() <= 1 || m_decks.value(m_lightingMaster) == &deck))
    {
        out = m_localFeatures;
        return true;
    }
    return false;
}

double Fusion::deckWeight(const Deck &deck, double nowMs) const
{
    if (deck.hasInput == false)
        return 0.0;
    if (nowMs - deck.input.receivedMs > 5000.0)
        return 0.0; // stale source
    if (deck.input.playing == false)
        return 0.0;
    if (deck.input.onAir == 0)
        return 0.0;

    const MixerChannel &m = deck.input.mixer;
    if (deck.input.hasMixer && (m.fader >= 0.0 || m.crossfaderGain >= 0.0 || m.eqLow >= 0.0))
    {
        const double fader = m.fader >= 0.0 ? clamp01(m.fader) : 1.0;
        const double xf = m.crossfaderGain >= 0.0 ? clamp01(m.crossfaderGain) : 1.0;
        const double eq = m.eqLow >= 0.0 ? clamp01(m.eqLow) : 1.0;
        return fader * xf * (0.5 + 0.5 * eq);
    }

    // No mixer state: fall back to master / on-air flags.
    bool otherMaster = false;
    for (auto it = m_decks.constBegin(); it != m_decks.constEnd(); ++it)
    {
        const Deck *o = it.value();
        if (o != &deck && o->input.isMaster && o->input.playing
                && nowMs - o->input.receivedMs < 5000.0)
            otherMaster = true;
    }
    if (deck.input.isMaster || deck.input.onAir == 1)
        return 1.0;
    return otherMaster ? 0.3 : 1.0;
}

void Fusion::finishClock(ClockState &c, double beatPos, double bpm, int beatsPerBar,
                         int phraseLen, double phraseAnchorBeat) const
{
    c.bpm = qBound(20.0, bpm, 300.0);
    c.beatPos = beatPos;
    c.beatsPerBar = qBound(2, beatsPerBar, 7);
    c.phraseLen = phraseLen;
    c.beatPhase = beatPos - std::floor(beatPos);
    const double beatIndex = std::floor(beatPos);
    c.beatInBar = int(floorMod(beatIndex, c.beatsPerBar)) + 1;
    c.bar = qint64(std::floor(beatIndex / c.beatsPerBar));
    const double anchorBar = std::floor(phraseAnchorBeat / c.beatsPerBar + 0.5);
    const double barsSinceAnchor = double(c.bar) - anchorBar;
    c.barInPhrase = int(floorMod(barsSinceAnchor, phraseLen)) + 1;
    c.phrase = qint64(std::floor(barsSinceAnchor / phraseLen));
    if (c.bpm > m_params.feelFoldHigh)
        c.feelBpm = c.bpm / 2.0;
    else
        c.feelBpm = c.bpm;
}

void Fusion::evalClock(Deck &deck, DeckEval &ev, double nowMs)
{
    const DeckInput &in = deck.input;
    double pos = in.position;
    if (in.playing && nowMs - in.receivedMs < 5000.0)
        pos += (nowMs - in.receivedMs) / 1000.0 * in.tempoRatio;
    const double duration = deck.hasAnalysis && deck.analysis.track.duration > 0.0
            ? deck.analysis.track.duration : in.track.duration;
    if (duration > 0.0)
        pos = qMin(pos, duration);
    ev.pos = pos;
    ev.duration = duration;

    int bpb = m_params.beatsPerBar;
    int phraseLen = m_params.phraseBars;
    double phraseAnchor = 0.0;
    ClockState &c = ev.clock;

    if (deck.hasAnalysis && deck.analysis.grid.isValid())
    {
        const BeatGrid &g = deck.analysis.grid;
        bpb = g.beatsPerBar > 0 ? g.beatsPerBar : bpb;
        phraseLen = deck.analysis.phraseBars;
        const double beatPos = g.beatAt(pos);
        double bpm = in.bpm > 20.0 ? in.bpm : g.bpmAt(pos) * in.tempoRatio;
        const SectionSpan *s = deck.analysis.sectionAt(pos);
        if (s != NULL)
            phraseAnchor = g.beatAt(s->start);
        c.valid = true;
        c.confidence = 1.0;
        finishClock(c, beatPos, bpm, bpb, phraseLen, phraseAnchor);
        ev.tier = qMax(1, deck.analysis.effectiveTier());
        return;
    }

    ev.tier = deck.hasAnalysis ? qMax(0, deck.analysis.effectiveTier()) : 0;

    if (in.beat >= 0.0 && in.bpm > 20.0)
    {
        double beatPos = in.beat;
        if (in.playing)
            beatPos += (nowMs - in.receivedMs) / 1000.0 * in.bpm / 60.0;
        c.valid = true;
        c.confidence = 1.0;
        finishClock(c, beatPos, in.bpm, bpb, phraseLen, 0.0);
        ev.tier = qMax(ev.tier, 1);
        return;
    }

    // T0: live beat tracking (onsets of this deck/master, else QLC+ input)
    const BeatTracker *tracker = deck.beatTracker.valid(nowMs) ? &deck.beatTracker
            : (m_localBeats.valid(nowMs) ? &m_localBeats : NULL);
    if (tracker != NULL)
    {
        double bpm = tracker->bpm();
        if (in.bpm > 20.0 && qAbs(in.bpm - bpm) / in.bpm < 0.1)
            bpm = in.bpm;
        c.valid = true;
        c.confidence = tracker->confidence(nowMs);
        finishClock(c, tracker->beatPos(nowMs), bpm, bpb, phraseLen, 0.0);
        return;
    }
    if (in.bpm > 20.0)
    {
        // tempo without phase: free running from the track start
        c.valid = true;
        c.confidence = 0.45;
        finishClock(c, pos * in.bpm / 60.0, in.bpm, bpb, phraseLen, 0.0);
        return;
    }
    c.valid = false;
    c.confidence = 0.0;
    finishClock(c, pos * 2.0, 120.0, bpb, phraseLen, 0.0);
}

void Fusion::evalEnergy(Deck &deck, DeckEval &ev, double nowMs)
{
    const double beatSec = ev.clock.beatSec();
    LiveFeatures f;
    const bool live = featuresFor(deck, nowMs, f);
    double raw = -1.0;
    double low = -1.0;
    double mid = -1.0;
    double high = -1.0;
    double brightness = -1.0;
    double analysisEnergy = -1.0;
    double analysisLow = -1.0;
    const TrackAnalysis *a = deck.hasAnalysis ? &deck.analysis : NULL;

    if (a != NULL && a->energy.isEmpty() == false)
    {
        const double e = a->energy.at(ev.pos);
        analysisEnergy = clamp01((e - deck.curveLo) / qMax(0.05, deck.curveHi - deck.curveLo));
    }
    if (a != NULL)
    {
        if (a->stemBass.isEmpty() == false || a->stemDrums.isEmpty() == false)
            analysisLow = clamp01(qMax(a->stemBass.isEmpty() ? 0.0 : a->stemBass.at(ev.pos),
                                       a->stemDrums.isEmpty() ? 0.0 : a->stemDrums.at(ev.pos)) * 1.2);
        else if (a->low.isEmpty() == false)
            analysisLow = clamp01(a->low.at(ev.pos));
    }

    if (live)
    {
        if (f.energy >= 0.0)
            raw = f.energy;
        else if (f.rmsDb > -99.0)
            raw = dbToEnergy(f.rmsDb);
        low = qMax(f.sub, f.low);
        mid = f.mid;
        high = f.high;
        if (raw < 0.0 && low >= 0.0)
            raw = clamp01(0.5 * low + 0.3 * qMax(0.0, mid) + 0.2 * qMax(0.0, high));
        brightness = f.brightness;
        if (brightness < 0.0 && low >= 0.0 && high >= 0.0)
        {
            const double sum = qMax(0.0, low) + qMax(0.0, mid) + qMax(0.0, high);
            brightness = sum > 1e-4 ? clamp01(qMax(0.0, high) / sum * 2.0) : 0.5;
        }
        if (f.silence)
            raw = 0.0;
    }
    if (raw < 0.0 && analysisEnergy >= 0.0)
        raw = analysisEnergy;
    if (low < 0.0 && analysisLow >= 0.0)
        low = analysisLow;
    if (brightness < 0.0 && a != NULL && a->brightness.isEmpty() == false)
        brightness = a->brightness.at(ev.pos);
    if (raw < 0.0)
        raw = ev.playing ? 0.5 : 0.0;   // T1 without any level information

    // Reality check (5.3): the live signal wins over the analysis
    ev.energy.liveOverride = false;
    if (live && analysisEnergy >= 0.0)
    {
        if (analysisEnergy - raw > 0.35 || (analysisLow > 0.6 && low >= 0.0 && low < 0.2))
            ev.energy.liveOverride = true;
    }

    // Mixer EQ and filter shape what is audible
    const MixerChannel &m = deck.input.mixer;
    if (deck.input.hasMixer && live == false)
    {
        if (m.eqLow >= 0.0 && low >= 0.0)
            low *= clamp01(m.eqLow);
        if (m.filter > 0.2 && low >= 0.0)
            low *= clamp01(1.0 - m.filter);
        if (m.filter < -0.2)
            raw *= clamp01(1.0 + m.filter * 0.6);
    }

    double norm = deck.energyTracker.feed(raw, nowMs, beatSec, m_params);
    Q_UNUSED(norm)
    ev.energy.energy = deck.energyTracker.smooth();
    ev.energy.energyFast = deck.energyTracker.fast();
    ev.energy.trend = deck.energyTracker.trend(nowMs, beatSec);

    if (low >= 0.0)
    {
        deck.lowTracker.feed(low, nowMs, beatSec, m_params);
        deck.lowPresence = clamp01(deck.lowTracker.fast() * 1.1);
    }
    else
        deck.lowPresence = clamp01(ev.energy.energy * 0.8);
    ev.energy.lowPresence = deck.lowPresence;
    ev.energy.brightness = brightness >= 0.0 ? clamp01(brightness) : 0.5;

    // onset density (onsets per beat over the last bar)
    while (deck.onsetHistoryMs.isEmpty() == false
           && nowMs - deck.onsetHistoryMs.first() > beatSec * 4000.0)
        deck.onsetHistoryMs.removeFirst();
    ev.energy.density = deck.onsetHistoryMs.isEmpty()
            ? clamp01(ev.energy.energy * 0.6)
            : clamp01(deck.onsetHistoryMs.size() / 4.0 / 4.0);

    // Quantised energy band with hysteresis (2 beats up, 1 bar down)
    const int target = bandFor(ev.energy.energy);
    if (deck.init == false)
    {
        deck.band = target;
        deck.bandCandidate = target;
    }
    if (target != deck.band)
    {
        if (target != deck.bandCandidate)
        {
            deck.bandCandidate = target;
            deck.bandCandidateSinceBeat = ev.clock.beatPos;
        }
        const double held = ev.clock.beatPos - deck.bandCandidateSinceBeat;
        const double needed = target > deck.band ? m_params.bandUpHoldBeats
                                                 : m_params.bandDownHoldBars * ev.clock.beatsPerBar;
        if (held >= needed)
            deck.band = target;
    }
    else
        deck.bandCandidate = target;
    ev.energy.band = deck.band;
    deck.energy = ev.energy.energy;

    // vocal presence
    ev.vocal = -1.0;
    if (live && f.vocal >= 0.0)
        ev.vocal = clamp01(f.vocal);
    else if (a != NULL && a->stemVocals.isEmpty() == false)
        ev.vocal = clamp01(a->stemVocals.at(ev.pos));

    // silence
    const bool silentNow = live ? (raw < 0.03 || f.silence) : (ev.playing == false);
    if (silentNow)
    {
        if (deck.silentSinceMs < 0.0)
            deck.silentSinceMs = nowMs;
    }
    else
        deck.silentSinceMs = -1.0;
    ev.signalPresent = ev.playing && (deck.silentSinceMs < 0.0
            || nowMs - deck.silentSinceMs < m_params.silenceThresholdTime * 1000.0);
}

void Fusion::evalSection(Deck &deck, DeckEval &ev, double nowMs)
{
    SectionState &s = ev.section;
    ev.secondsToDrop = -1.0;
    if (ev.signalPresent == false)
    {
        s.type = SectionType::Silence;
        s.confidence = 1.0;
        s.inferred = true;
        return;
    }

    if (deck.hasAnalysis && deck.analysis.hasStructure())
    {
        const TrackAnalysis &a = deck.analysis;
        int idx = -1;
        const SectionSpan *span = a.sectionAt(ev.pos, &idx);
        if (span != NULL)
        {
            s.type = span->type;
            s.occurrence = span->occurrence;
            s.isLast = span->isLast;
            s.progress = clamp01((ev.pos - span->start) / qMax(0.1, span->end - span->start));
            s.secondsToBoundary = (span->end - ev.pos) / qMax(0.1, deck.input.tempoRatio);
            if (a.grid.isValid())
                s.barsToBoundary = (a.grid.beatAt(span->end) - ev.clock.beatPos)
                        / ev.clock.beatsPerBar;
            else
                s.barsToBoundary = s.secondsToBoundary / (ev.clock.beatSec() * ev.clock.beatsPerBar);
            s.nextType = (idx + 1 < a.sections.size()) ? a.sections.at(idx + 1).type
                                                       : SectionType::Outro;
            s.confidence = span->confidence;
            s.inferred = false;

            // lookahead to the next peak
            for (int i = idx + 1; i < a.sections.size(); i++)
            {
                const double dt = (a.sections.at(i).start - ev.pos) / qMax(0.1, deck.input.tempoRatio);
                if (dt > 90.0)
                    break;
                if (isPeakSection(a.sections.at(i).type))
                {
                    ev.secondsToDrop = dt;
                    break;
                }
            }
        }
        else
        {
            s.type = ev.pos < (a.sections.isEmpty() ? 0.0 : a.sections.first().start)
                    ? SectionType::Intro : SectionType::Outro;
            s.confidence = 0.5;
            s.inferred = false;
        }
        for (const TimedEvent &e : a.events)
        {
            if (e.type != EventType::DropHit || e.time <= ev.pos)
                continue;
            const double dt = (e.time - ev.pos) / qMax(0.1, deck.input.tempoRatio);
            if (dt < 90.0 && (ev.secondsToDrop < 0.0 || dt < ev.secondsToDrop))
                ev.secondsToDrop = dt;
            break;
        }
        return;
    }

    inferSection(deck, ev, nowMs);
}

void Fusion::inferSection(Deck &deck, DeckEval &ev, double nowMs)
{
    // Energy-band looks for T0/T1 (concept 20.2) with hysteresis (7.2).
    SectionState &s = ev.section;
    const EnergyState &e = ev.energy;
    const double beat = ev.clock.beatPos;
    const int bpb = ev.clock.beatsPerBar;
    const double trackAgeSec = (nowMs - deck.trackStartMs) / 1000.0;

    // remember low presence history for the drop / breakdown rules
    deck.lowHistory.append(qMakePair(beat, e.lowPresence));
    while (deck.lowHistory.size() > 2 && beat - deck.lowHistory.first().first > bpb * 2.0)
        deck.lowHistory.removeFirst();
    double lowMin = 1.0;
    double lowMax = 0.0;
    for (const QPair<double, double> &h : deck.lowHistory)
    {
        lowMin = qMin(lowMin, h.second);
        lowMax = qMax(lowMax, h.second);
    }
    if (e.lowPresence < 0.3)
    {
        if (deck.lowAbsentSinceBeat < 0.0)
            deck.lowAbsentSinceBeat = beat;
    }
    else
        deck.lowAbsentSinceBeat = -1.0;

    SectionType target;
    const int band = e.band;
    const double vocal = ev.vocal;
    if (band <= 1 && e.lowPresence < 0.3 && trackAgeSec > 30.0)
        target = SectionType::Breakdown;
    else if (band <= 1 && trackAgeSec <= 40.0)
        target = SectionType::Intro;
    else if (band <= 1)
        target = SectionType::Breakdown;
    else if (band == 2)
        target = SectionType::Verse;
    else if (band == 3)
        target = (vocal > 0.6) ? SectionType::Verse : SectionType::Groove;
    else if (band == 4)
        target = (vocal > 0.6) ? SectionType::Chorus : SectionType::Drop;
    else
        target = SectionType::Drop;

    if (trackAgeSec <= 40.0 && band <= 2 && deck.inferred == SectionType::Unknown)
        target = SectionType::Intro;
    if (e.trend > 0.25 && e.brightness > 0.45 && e.lowPresence < 0.55 && band >= 2
            && band <= 4)
        target = SectionType::Build;
    if (deck.lowAbsentSinceBeat >= 0.0 && beat - deck.lowAbsentSinceBeat >= 2.0 * bpb
            && e.trend < -0.1)
        target = SectionType::Breakdown;

    // Drop detection: low presence jumps from < 0.3 to > 0.6 with an
    // energy jump. This is R3-qualified and bypasses the hysteresis.
    bool dropDetected = false;
    if (lowMin < 0.3 && e.lowPresence > 0.6 && deck.lastLowPresence <= 0.6
            && (e.energyFast - e.energy > 0.12 || e.trend > 0.2))
        dropDetected = true;
    deck.lastLowPresence = e.lowPresence;

    if (deck.inferred == SectionType::Unknown)
    {
        deck.inferred = target;
        deck.inferredSinceBeat = beat;
        deck.sectionStartMs = nowMs;
        deck.occurrences[int(target)]++;
    }

    if (dropDetected)
    {
        if (deck.inferred != SectionType::Drop)
            deck.occurrences[int(SectionType::Drop)]++;
        deck.inferred = SectionType::Drop;
        deck.candidate = SectionType::Drop;
        deck.inferredSinceBeat = beat;
        deck.sectionStartMs = nowMs;
        TimedEvent hit;
        hit.type = EventType::DropHit;
        hit.time = nowMs;
        hit.confidence = 0.86;
        ev.events.append(hit);
    }
    else if (target != deck.inferred)
    {
        if (target != deck.candidate)
        {
            deck.candidate = target;
            deck.candidateSinceBeat = beat;
        }
        const double heldBars = (beat - deck.candidateSinceBeat) / bpb;
        bool accept = heldBars >= m_params.sectionMinBars
                || (target == SectionType::Build && heldBars >= 2.0);
        // T1: snap to phrase boundaries (within one bar), else downbeats.
        if (accept && ev.clock.confidence >= 0.9)
        {
            const bool phraseStart = ev.clock.barInPhrase == 1 && ev.clock.beatInBar == 1;
            const bool nearPhrase = ev.clock.barInPhrase == ev.clock.phraseLen;
            if (nearPhrase && phraseStart == false)
                accept = false;
            else if (ev.clock.beatInBar != 1)
                accept = false;
        }
        if (accept)
        {
            deck.inferred = target;
            deck.inferredSinceBeat = beat;
            deck.sectionStartMs = nowMs;
            deck.occurrences[int(target)]++;
        }
    }
    else
        deck.candidate = target;

    s.type = deck.inferred;
    s.occurrence = qMax(1, deck.occurrences.value(int(deck.inferred)));
    s.isLast = -1;
    s.progress = -1;
    s.inferred = true;
    s.startMs = deck.sectionStartMs;
    s.confidence = qBound(0.3, 0.45 + 0.4 * ev.clock.confidence, 0.85);
    if (ev.clock.confidence >= 0.9)
    {
        // T1: only the next phrase boundary is predictable
        s.barsToBoundary = ev.clock.phraseLen - ev.clock.barInPhrase
                + (ev.clock.beatsPerBar - ev.clock.beatInBar + 1.0 - ev.clock.beatPhase)
                  / ev.clock.beatsPerBar;
        s.secondsToBoundary = s.barsToBoundary * ev.clock.beatsPerBar * ev.clock.beatSec();
    }
}

void Fusion::evalEvents(Deck &deck, DeckEval &ev, double nowMs)
{
    const ClockState &c = ev.clock;
    const double beatSec = c.beatSec();

    // Grid events
    const double curBeat = std::floor(c.beatPos);
    if (deck.init && c.valid && ev.playing)
    {
        const double delta = curBeat - deck.lastBeat;
        if (delta >= 1.0 && delta <= 4.0)
        {
            TimedEvent b;
            b.type = EventType::Beat;
            b.time = nowMs;
            b.confidence = c.confidence;
            ev.events.append(b);
            ev.clock.isBeat = true;
            if (c.beatInBar == 1)
            {
                TimedEvent d = b;
                d.type = EventType::Downbeat;
                ev.events.append(d);
                ev.clock.isDownbeat = true;
                if (c.barInPhrase == 1)
                {
                    TimedEvent p = b;
                    p.type = EventType::PhraseStart;
                    ev.events.append(p);
                    ev.clock.isPhraseStart = true;
                }
            }
        }
    }
    deck.lastBeat = curBeat;

    // Analysis events crossed by the playhead (no seeks, no loop replays)
    const bool continuous = deck.init && ev.pos >= deck.lastPos
            && ev.pos - deck.lastPos < 1.0 && deck.input.loopActive == false;
    if (deck.hasAnalysis && continuous && ev.playing)
    {
        const TrackAnalysis &a = deck.analysis;
        bool explicitDrop = false;
        for (const TimedEvent &e : a.events)
        {
            if (e.time > deck.lastPos && e.time <= ev.pos)
            {
                TimedEvent fired = e;
                fired.time = nowMs - (ev.pos - e.time) * 1000.0;
                ev.events.append(fired);
                if (e.type == EventType::DropHit)
                    explicitDrop = true;
            }
        }
        // Section boundaries into a peak section are DROP/CHORUS hits
        for (const SectionSpan &s : a.sections)
        {
            if (s.start > deck.lastPos && s.start <= ev.pos && isPeakSection(s.type))
            {
                if (explicitDrop)
                    break;
                TimedEvent hit;
                hit.type = EventType::DropHit;
                hit.time = nowMs - (ev.pos - s.start) * 1000.0;
                hit.confidence = qMax(0.86, s.confidence);
                hit.strength = s.type == SectionType::Drop ? 1.0 : 0.7;
                ev.events.append(hit);
            }
        }
    }
    deck.lastPos = ev.pos;

    // Live onsets of this deck (or master/local when this is the only deck)
    QList<Onset> onsets = deck.onsets;
    deck.onsets.clear();
    const bool primary = m_decks.size() <= 1 || m_decks.value(m_lightingMaster) == &deck;
    if (primary)
    {
        onsets.append(m_masterOnsets);
        if (onsets.isEmpty())
            onsets.append(m_localOnsets);
    }
    bool liveKick = false;
    for (const Onset &o : onsets)
    {
        TimedEvent e;
        e.type = o.type;
        e.time = o.timeMs;
        e.strength = o.strength;
        e.confidence = 0.8;
        ev.events.append(e);
        deck.onsetHistoryMs.append(o.timeMs);
        if (o.type == EventType::Kick)
        {
            liveKick = true;
            deck.beatTracker.addBeat(o.timeMs, o.strength, deck.input.bpm);
        }
    }

    // Synthesised kicks/snares when only a beat grid is known (T1/T2)
    if (liveKick == false && onsets.isEmpty() && ev.clock.isBeat && c.confidence >= 0.9
            && nowMs - deck.featuresMs > 2000.0)
    {
        const double low = ev.energy.lowPresence;
        const bool drumsStem = deck.hasAnalysis && deck.analysis.stemDrums.isEmpty() == false;
        const double drums = drumsStem ? deck.analysis.stemDrums.at(ev.pos) : low;
        if (drums > 0.35 && ev.section.type != SectionType::Breakdown)
        {
            TimedEvent k;
            k.type = EventType::Kick;
            k.time = nowMs;
            k.strength = clamp01(0.4 + drums);
            k.confidence = drumsStem ? 0.75 : 0.5;
            ev.events.append(k);
            if ((c.beatInBar == 2 || c.beatInBar == 4) && ev.energy.band >= 3)
            {
                TimedEvent sn = k;
                sn.type = EventType::Snare;
                sn.confidence = drumsStem ? 0.6 : 0.4;
                ev.events.append(sn);
            }
        }
    }

    // Live events pushed by the source (DJ FX, explicit drops, cuts...)
    for (const TimedEvent &e : deck.liveEvents)
        ev.events.append(e);
    deck.liveEvents.clear();

    // CUT detection from live audio: sudden near-silence inside music
    LiveFeatures f;
    if (featuresFor(deck, nowMs, f))
    {
        const double fastRaw = ev.energy.energyFast;
        const bool cutNow = ev.energy.energy > 0.3 && fastRaw < ev.energy.energy * 0.25;
        if (cutNow)
        {
            if (deck.cutSinceMs < 0.0)
                deck.cutSinceMs = nowMs;
            if (deck.inCut == false && nowMs - deck.cutSinceMs >= m_params.cutMinBeats * beatSec * 1000.0)
            {
                deck.inCut = true;
                TimedEvent cut;
                cut.type = EventType::Cut;
                cut.time = deck.cutSinceMs;
                cut.confidence = 0.8;
                ev.events.append(cut);
            }
        }
        else
        {
            if (deck.inCut)
            {
                TimedEvent impact;
                impact.type = EventType::Impact;
                impact.time = nowMs;
                impact.confidence = 0.8;
                impact.strength = 0.8;
                ev.events.append(impact);
            }
            deck.inCut = false;
            deck.cutSinceMs = -1.0;
        }
    }
}

Fusion::DeckEval Fusion::evaluate(Deck &deck, double nowMs, double dtMs)
{
    Q_UNUSED(dtMs)
    DeckEval ev;
    ev.deck = &deck;
    ev.weight = deckWeight(deck, nowMs);
    ev.playing = ev.weight > 0.01;
    deck.weight = ev.weight;
    evalClock(deck, ev, nowMs);
    evalEnergy(deck, ev, nowMs);
    evalSection(deck, ev, nowMs);
    evalEvents(deck, ev, nowMs);
    deck.init = true;
    return ev;
}

MusicState Fusion::update(double nowMs)
{
    const double dtMs = m_lastUpdateMs < 0.0 ? 0.0 : nowMs - m_lastUpdateMs;
    m_lastUpdateMs = nowMs;

    // A local-only setup (QLC+ audio input, no source) gets a virtual deck.
    const bool localAudio = nowMs - m_localFeaturesMs < 1000.0;
    bool anySource = false;
    for (Deck *d : m_decks)
        if (d->hasInput && d->input.source != QLatin1String("local-audio"))
            anySource = true;
    if (localAudio && anySource == false)
    {
        Deck *d = deckFor(QStringLiteral("local"), true);
        d->input.deck = QStringLiteral("local");
        d->input.source = QStringLiteral("local-audio");
        d->input.playing = m_localFeatures.silence == false;
        d->input.position = (nowMs - d->trackStartMs) / 1000.0;
        d->input.receivedMs = nowMs;
        d->input.onAir = 1;
        d->hasInput = true;
    }
    else if (anySource && m_decks.contains(QStringLiteral("local")))
        removeDeck(QStringLiteral("local"));

    QMap<QString, DeckEval> evals;
    for (auto it = m_decks.begin(); it != m_decks.end(); ++it)
        evals.insert(it.key(), evaluate(*it.value(), nowMs, dtMs));
    m_masterOnsets.clear();
    m_localOnsets.clear();

    MusicState s;
    s.nowMs = nowMs;

    // Lighting master (17.1): highest weight, switch with margin + hold,
    // quantised to the next downbeat of the candidate.
    QString best;
    double bestWeight = 0.0;
    for (auto it = evals.constBegin(); it != evals.constEnd(); ++it)
    {
        if (it.value().weight > bestWeight)
        {
            bestWeight = it.value().weight;
            best = it.key();
        }
    }
    const double curWeight = evals.contains(m_lightingMaster) ? evals.value(m_lightingMaster).weight : 0.0;
    bool masterSwitched = false;
    if (m_lightingMaster.isEmpty() || curWeight <= 0.01 || evals.contains(m_lightingMaster) == false)
    {
        if (best != m_lightingMaster)
            masterSwitched = true;
        m_lightingMaster = best;
        m_masterCandidate.clear();
    }
    else if (best != m_lightingMaster && bestWeight > curWeight + m_params.masterSwitchMargin)
    {
        if (m_masterCandidate != best)
        {
            m_masterCandidate = best;
            m_masterCandidateSinceMs = nowMs;
        }
        const DeckEval &cand = evals.value(best);
        const double holdMs = m_params.masterSwitchHoldBeats * cand.clock.beatSec() * 1000.0;
        if (nowMs - m_masterCandidateSinceMs >= holdMs
                && (cand.clock.isDownbeat || cand.clock.valid == false))
        {
            m_lightingMaster = best;
            m_masterCandidate.clear();
            masterSwitched = true;
        }
    }
    else
        m_masterCandidate.clear();

    // DROP_SWAP: a structural peak event of another audible deck takes over
    for (auto it = evals.constBegin(); it != evals.constEnd(); ++it)
    {
        if (it.key() == m_lightingMaster || it.value().weight < 0.5)
            continue;
        for (const TimedEvent &e : it.value().events)
        {
            if (e.type == EventType::DropHit && e.strength >= 0.9)
            {
                m_lightingMaster = it.key();
                masterSwitched = true;
                break;
            }
        }
    }

    // Rhythm master: audible low end
    QString rhythm;
    double rhythmScore = -1.0;
    for (auto it = evals.constBegin(); it != evals.constEnd(); ++it)
    {
        const double score = it.value().weight * qMax(0.05, it.value().energy.lowPresence);
        if (score > rhythmScore)
        {
            rhythmScore = score;
            rhythm = it.key();
        }
    }
    m_rhythmMaster = rhythm;

    s.mix.lightingMaster = m_lightingMaster;
    s.mix.rhythmMaster = m_rhythmMaster;

    // Transition state (17.2)
    int audible = 0;
    for (const DeckEval &ev : evals)
        if (ev.weight >= 0.3)
            audible++;
    if (audible >= 2)
    {
        if (m_overlapSinceMs < 0.0)
        {
            m_overlapSinceMs = nowMs;
            m_incoming.clear();
            for (auto it = evals.constBegin(); it != evals.constEnd(); ++it)
                if (it.key() != m_lightingMaster && it.value().weight >= 0.3)
                    m_incoming = it.key();
        }
        const DeckEval &master = evals.value(m_lightingMaster);
        const double overlapBars = (nowMs - m_overlapSinceMs) / 1000.0
                / (master.clock.beatSec() * master.clock.beatsPerBar);
        if (overlapBars > 2.0)
        {
            s.mix.transition = TransitionState::Blending;
            const double wIn = evals.value(m_incoming).weight;
            double wOut = 0.0;
            for (auto it = evals.constBegin(); it != evals.constEnd(); ++it)
                if (it.key() != m_incoming)
                    wOut = qMax(wOut, it.value().weight);
            s.mix.progress = clamp01(wIn / qMax(0.01, wIn + wOut));
            s.mix.incoming = m_incoming;
        }
    }
    else
    {
        if (masterSwitched && m_overlapSinceMs >= 0.0)
        {
            const DeckEval &master = evals.value(m_lightingMaster);
            const double overlapBars = (nowMs - m_overlapSinceMs) / 1000.0
                    / (master.clock.beatSec() * master.clock.beatsPerBar);
            if (overlapBars < 2.0)
                s.mix.transition = TransitionState::Cutting;
        }
        m_overlapSinceMs = -1.0;
    }
    if (masterSwitched && m_overlapSinceMs < 0.0 && s.mix.transition == TransitionState::None
            && m_state.mix.lightingMaster.isEmpty() == false)
        s.mix.transition = TransitionState::Cutting;

    // Assemble the master view
    if (evals.contains(m_lightingMaster))
    {
        const DeckEval &m = evals.value(m_lightingMaster);
        const Deck *d = m.deck;
        s.clock = m.clock;
        s.section = m.section;
        s.energy = m.energy;
        s.tier = m.tier;
        s.trackPosition = m.pos;
        s.trackDuration = m.duration;
        s.secondsToDrop = m.secondsToDrop;
        s.vocalPresence = m.vocal;
        s.loopActive = d->input.loopActive;
        s.track = d->hasAnalysis && d->analysis.track.isEmpty() == false
                ? d->analysis.track : d->input.track;
        if (d->input.track.isEmpty() == false)
        {
            s.track.title = d->input.track.title.isEmpty() ? s.track.title : d->input.track.title;
            s.track.artist = d->input.track.artist.isEmpty() ? s.track.artist : d->input.track.artist;
        }
        s.trackKey = m_lightingMaster + ":" + d->trackKey;
        if (d->hasAnalysis)
        {
            s.character = d->analysis.character;
            s.annotations = d->analysis.annotations;
        }
        if (s.track.genre.isEmpty() == false && s.character.genreConfidence < 0.3)
        {
            double conf = 0.0;
            const GenreFamily g = genreFromText(s.track.genre, &conf);
            if (conf > s.character.genreConfidence)
            {
                s.character.genre = g;
                s.character.genreConfidence = conf * 0.8;
            }
        }
        // DJ FX: explicit events, else the mixer filter
        if (d->fx != DjFxType::None && nowMs - d->fxSinceMs < 8000.0 && d->fxAmount > 0.02)
        {
            s.djFx = d->fx;
            s.djFxAmount = d->fxAmount;
        }
        else if (d->input.hasMixer)
        {
            const MixerChannel &mx = d->input.mixer;
            if (mx.fx != DjFxType::None && mx.fxAmount > 0.02)
            {
                s.djFx = mx.fx;
                s.djFxAmount = mx.fxAmount;
            }
            else if (mx.filter > 0.15)
            {
                s.djFx = DjFxType::HighPass;
                s.djFxAmount = mx.filter;
            }
            else if (mx.filter < -0.15)
            {
                s.djFx = DjFxType::LowPass;
                s.djFxAmount = -mx.filter;
            }
            else if (mx.eqLow >= 0.0 && mx.eqLow < 0.15)
            {
                s.djFx = DjFxType::EqLowKill;
                s.djFxAmount = 1.0 - mx.eqLow;
            }
        }
        if (d->input.loopActive && s.djFx == DjFxType::None)
            s.djFx = DjFxType::Loop;
    }

    // Show energy over overlapping decks (17.3)
    double maxE = 0.0;
    double sumE = 0.0;
    for (auto it = evals.constBegin(); it != evals.constEnd(); ++it)
    {
        const double ew = it.value().energy.energy * it.value().weight;
        sumE += ew;
        maxE = qMax(maxE, ew);
    }
    int playingDecks = 0;
    for (const DeckEval &ev : evals)
        if (ev.weight > 0.05)
            playingDecks++;
    if (playingDecks > 1)
        s.energy.energy = clamp01(maxE + 0.25 * (sumE - maxE));

    // Events: beat events from the rhythm master, structural events from
    // any deck with weight >= 0.5, everything else from the lighting master.
    for (auto it = evals.constBegin(); it != evals.constEnd(); ++it)
    {
        const bool isRhythm = it.key() == m_rhythmMaster;
        const bool isMaster = it.key() == m_lightingMaster;
        for (const TimedEvent &e : it.value().events)
        {
            TimedEvent ev = e;
            ev.deck = it.key();
            switch (e.type)
            {
            case EventType::Kick:
            case EventType::Snare:
            case EventType::Hat:
            case EventType::Perc:
            case EventType::BassHit:
                if (isRhythm)
                    s.events.append(ev);
                break;
            case EventType::Beat:
            case EventType::Downbeat:
            case EventType::PhraseStart:
                if (isMaster)
                    s.events.append(ev);
                break;
            case EventType::DropHit:
            case EventType::Cut:
            case EventType::Impact:
                if (isMaster || it.value().weight >= 0.5)
                    s.events.append(ev);
                break;
            default:
                if (isMaster)
                    s.events.append(ev);
                break;
            }
        }
        DeckSummary sum;
        sum.deck = it.key();
        sum.source = it.value().deck->input.source;
        sum.playing = it.value().playing;
        sum.weight = it.value().weight;
        sum.tier = it.value().tier;
        sum.energy = it.value().energy.energy;
        sum.lowPresence = it.value().energy.lowPresence;
        sum.section = it.value().section.type;
        sum.position = it.value().pos;
        sum.duration = it.value().duration;
        sum.bpm = it.value().clock.bpm;
        sum.track = it.value().deck->input.track;
        s.mix.decks.append(sum);
    }
    // the master clock flags must match the master's beat events
    if (evals.contains(m_lightingMaster) == false)
    {
        s.clock = ClockState();
        if (m_localBeats.valid(nowMs))
        {
            s.clock.valid = true;
            s.clock.confidence = m_localBeats.confidence(nowMs);
        }
    }

    // Signal and silence
    bool signal = false;
    for (const DeckEval &ev : evals)
        if (ev.signalPresent && ev.weight > 0.05)
            signal = true;
    if (signal)
        m_lastSignalMs = nowMs;
    s.signal = signal;
    if (signal == false)
    {
        s.section.type = SectionType::Silence;
        s.section.confidence = 1.0;
    }

    // Character fallbacks (T0/T1): arousal from energy, tempo, brightness
    if (s.character.arousal < 0.0)
        s.character.arousal = clamp01(0.45 * s.energy.energy
                                      + 0.35 * clamp01((s.clock.bpm - 70.0) / 90.0)
                                      + 0.20 * s.energy.brightness);
    if (s.character.valence < 0.0)
        s.character.valence = 0.5 + 0.12 * s.character.mode;

    s.trackChanged = (s.trackKey != m_lastTrackKey && s.trackKey.isEmpty() == false);
    if (s.trackChanged)
        m_lastTrackKey = s.trackKey;

    m_state = s;
    return s;
}

} // namespace MusicMode
