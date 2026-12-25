/*
  Q Light Controller Plus
  mmstate.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmstate.h"

#include <algorithm>
#include <cmath>

namespace MusicMode
{

static const int kPhraseBars = 8;
static const double kSectionMinBeats = 16.0; // section_min_bars 4 x 4 beats

/*****************************************************************************
 * MusicalState
 *****************************************************************************/

MusicalState::MusicalState()
    : nowMs(0), dt(0.033)
    , transport(TransportStopped), playing(false), silence(true), sourcesLost(true), tier(T0), trackChanged(false)
    , positionSec(0), durationSec(0)
    , hasClock(false), clockConfidence(0), bpm(120), feelBpm(120), beatSec(0.5)
    , beat(0), beatIndex(0), beatPhase(0), beatsPerBar(4), beatInBar(1), barIndex(0)
    , barPhase(0), barInPhrase(1), phraseLen(kPhraseBars), phraseIndex(0)
    , isBeat(false), isOffbeat(false), isDownbeat(false), isPhraseStart(false)
    , section(SecSilence), sectionOccurrence(1), isLastOccurrence(-1), sectionProgress(-1)
    , barsToBoundary(-1), nextSection(SecUnknown), sectionConfidence(0), sectionStartBeat(0)
    , sectionChanged(false), planned(false), reducedDrive(false), buildPhase(0)
    , buildProgress(-1), buildEndsInDrop(-1), beatsToNextHit(-1), nextHitType(EvDropHit)
    , inCut(false), fillStartBeat(-1)
    , energy(0), energyFast(0), energyTrend(0), energyBand(0), lowPresence(0)
    , brightness(0.5), density(0), vocalPresence(0), bassEnvelope(0)
    , melody(-1), riser(-1), downlifter(-1)
    , power(1), dropRole(DropMain), strength(-1), fullness(1), hook(-1), hookSince(99), hookPlace(0), hookStrength(0), hookLength(0.25)
    , arousal(0.5), valence(0.5), aggressiveness(0.3), mode(-1), genre(GenreUniversal)
    , genreConfidence(0), metal(false), halfTime(false), rbBank(-1)
    , transitionState(TransNone), transitionProgress(-1), masterSwitched(false)
    , hpf(0), lpf(0), echo(false), loopRoll(false), loopBeats(0), brake(false)
    , eqLowKill(false), reverb(false), scratching(false), loopActive(false)
{
}

bool MusicalState::hasEvent(int type) const
{
    return event(type) != NULL;
}

const StateEvent *MusicalState::event(int type) const
{
    for (const StateEvent &e : events)
    {
        if (e.type == type)
            return &e;
    }
    return NULL;
}

int energyToBand(double energy)
{
    if (energy < 0.10) return 0;
    if (energy < 0.30) return 1;
    if (energy < 0.50) return 2;
    if (energy < 0.70) return 3;
    if (energy < 0.85) return 4;
    return 5;
}

/*****************************************************************************
 * LiveBeatTracker
 *****************************************************************************/

LiveBeatTracker::LiveBeatTracker()
{
    reset();
}

void LiveBeatTracker::reset()
{
    m_onsets.clear();
    m_bpm = 120.0;
    m_confidence = 0.0;
    m_anchorMs = 0;
    m_anchorBeat = 0.0;
    m_prevOnset = 0.0;
    m_lastOnsetMs = 0;
}

double LiveBeatTracker::beatAt(qint64 nowMs) const
{
    if (m_anchorMs == 0)
        return nowMs / 1000.0 * m_bpm / 60.0;
    return m_anchorBeat + (nowMs - m_anchorMs) / 1000.0 * m_bpm / 60.0;
}

void LiveBeatTracker::update(qint64 nowMs, double onset, double externalBpm, double externalPhase)
{
    if (externalBpm > 40.0)
    {
        // A source (or QLC+'s beat detector) already tracks the tempo.
        const double cur = beatAt(nowMs);
        m_bpm = externalBpm;
        m_anchorMs = nowMs;
        m_anchorBeat = cur;
        if (externalPhase >= 0.0)
        {
            double target = std::floor(cur) + externalPhase;
            if (target - cur > 0.5) target -= 1.0;
            if (cur - target > 0.5) target += 1.0;
            m_anchorBeat = cur + (target - cur) * 0.3;
        }
        m_confidence = qMin(1.0, m_confidence + 0.02);
    }

    const bool rising = onset > 0.5 && m_prevOnset <= 0.5;
    m_prevOnset = onset;
    if (rising)
    {
        if (m_lastOnsetMs == 0 || nowMs - m_lastOnsetMs > 150)
        {
            m_onsets.append(nowMs);
            while (m_onsets.size() > 24)
                m_onsets.removeFirst();
            m_lastOnsetMs = nowMs;

            if (externalBpm <= 40.0 && m_onsets.size() >= 4)
            {
                // tempo: median inter-onset interval folded into 0.33..1.0 s
                QVector<double> iois;
                for (int i = 1; i < m_onsets.size(); i++)
                {
                    double d = (m_onsets.at(i) - m_onsets.at(i - 1)) / 1000.0;
                    if (d <= 0.0)
                        continue;
                    while (d < 0.33) d *= 2.0;
                    while (d > 1.0) d /= 2.0;
                    iois.append(d);
                }
                if (iois.size() >= 3)
                {
                    std::sort(iois.begin(), iois.end());
                    const double med = iois.at(iois.size() / 2);
                    const double bpm = 60.0 / med;
                    m_bpm += (bpm - m_bpm) * 0.25;
                }
            }

            // phase: pull the beat counter towards the onset
            const double cur = beatAt(nowMs);
            const double err = cur - std::floor(cur + 0.5);
            if (qAbs(err) < 0.25)
            {
                m_anchorBeat = cur - err * 0.35;
                m_anchorMs = nowMs;
                m_confidence = qMin(1.0, m_confidence + 0.08);
            }
            else
            {
                m_anchorBeat = cur;
                m_anchorMs = nowMs;
                m_confidence = qMax(0.0, m_confidence - 0.12);
                if (m_confidence < 0.2)
                    m_anchorBeat = std::floor(cur + 0.5); // re-lock on this onset
            }
        }
    }

    if (m_lastOnsetMs > 0 && nowMs - m_lastOnsetMs > 3000 && externalBpm <= 40.0)
        m_confidence = qMax(0.0, m_confidence - 0.01);
}

/*****************************************************************************
 * StateBuilder
 *****************************************************************************/

StateBuilder::StateBuilder()
{
    reset();
}

void StateBuilder::reset()
{
    m_state = MusicalState();
    m_live = LiveFeatures();
    m_tracker.reset();
    m_masterKey.clear();
    m_pendingMasterKey.clear();
    m_pendingSinceBeat = 0;
    m_rhythmKey.clear();
    m_lastUpdateMs = 0;
    m_lastDataMs = 0;
    m_prevBeat = -1e9;
    m_prevSection = SecSilence;
    m_prevTrackId.clear();
    m_prevPositions.clear();
    m_liveMaxDb = -30.0;
    m_energyHistory.clear();
    m_bandCandidate = -1;
    m_bandCandidateSince = 0;
    m_prevRawEnergy = 0;
    m_lowHistory.clear();
    m_silentSinceMs = -1;
    m_inferCandidate = -1;
    m_inferCandidateSinceBeat = 0;
    m_trackStartBeat = 0;
    m_peakCount = 0;
    m_inferredSection = SecSilence;
    m_dropPending = false;
    m_lowAbsentSinceBeat = -1;
    m_liveInCut = false;
    m_cutSinceMs = -1;
    m_prevKick = m_prevSnare = m_prevHat = 0;
    m_vocalOn = false;
    m_armDrop = false;
    m_forceBuildStartBeat = 0;
    m_forceBuildEndBeat = 0;
    m_slowEnergy = 0.5;
    m_energyRange.clear();
    m_melodyRange.clear();
    m_liveSinceMs = -1;
    m_onsetCount = 0;
    m_genreChangeMs = 0;
}

void StateBuilder::forceBuild(int bars)
{
    const int bpb = qMax(1, m_state.beatsPerBar);
    const double start = m_state.beat;
    // end on a bar boundary `bars` bars ahead of the next downbeat
    const double nextBar = std::ceil((m_state.beat - (m_state.beatInBar - 1) + bpb) / bpb) * bpb;
    m_forceBuildStartBeat = start;
    m_forceBuildEndBeat = nextBar + double(qMax(1, bars) - 1) * bpb;
    if (m_forceBuildEndBeat <= start)
        m_forceBuildEndBeat = start + bars * bpb;
}

void StateBuilder::cancelForced()
{
    m_forceBuildEndBeat = 0;
    m_armDrop = false;
}

void StateBuilder::addEvent(const StateEvent &e)
{
    m_state.events.append(e);
}

double StateBuilder::liveNormalise(double rms)
{
    const double db = 20.0 * std::log10(qMax(1e-6, rms));
    // peak follower with a ~60 s memory
    if (db > m_liveMaxDb)
        m_liveMaxDb = db;
    else
        m_liveMaxDb -= qMin(m_liveMaxDb - db, 0.5) * m_state.dt / 60.0 * 10.0;
    m_liveMaxDb = qMax(m_liveMaxDb, -45.0);
    return clamp01((db - (m_liveMaxDb - 30.0)) / 30.0);
}

const MusicalState &StateBuilder::update(const SourceRegistry &registry, qint64 nowMs,
                                         const QList<LiveEvent> &events,
                                         const LiveFeatures &localFeatures)
{
    MusicalState &s = m_state;
    s.dt = m_lastUpdateMs > 0 ? qBound(0.0, (nowMs - m_lastUpdateMs) / 1000.0, 0.5) : 0.033;
    m_lastUpdateMs = nowMs;
    s.nowMs = nowMs;
    s.events.clear();
    s.isBeat = s.isOffbeat = s.isDownbeat = s.isPhraseStart = false;
    s.trackChanged = false;
    s.sectionChanged = false;
    s.masterSwitched = false;

    QList<DeckCalc> decks;
    computeDecks(registry, nowMs, decks);
    chooseMasters(decks, nowMs);

    const DeckCalc *master = NULL;
    const DeckCalc *rhythm = NULL;
    for (const DeckCalc &d : decks)
    {
        if (d.ref.key() == m_masterKey)
            master = &d;
        if (d.ref.key() == m_rhythmKey)
            rhythm = &d;
    }
    bool audible = false;
    for (const DeckCalc &d : decks)
        audible = audible || d.weight >= 0.02;
    // a paused song stays the current song: clock and section just stop
    bool paused = master != NULL && master->state != NULL && audible == false
            && master->state->playing == false && master->state->trackId.isEmpty() == false;
    if (master != NULL && paused == false && (master->state == NULL || master->weight < 0.02))
        master = NULL;
    if (rhythm == NULL)
        rhythm = master;

    LiveFeatures live = registry.masterFeatures(nowMs);
    if (live.valid == false && localFeatures.valid && nowMs - localFeatures.localMs < 500)
        live = localFeatures;
    if (master != NULL)
    {
        const LiveFeatures df = registry.deckFeatures(master->ref, nowMs);
        if (live.valid == false && df.valid)
            live = df;
    }
    m_live = live;
    const double liveNorm = live.valid ? liveNormalise(live.rms) : -1.0;

    // other music that keeps playing next to a paused deck takes over
    if (paused && liveNorm > 0.12 && live.rms > 1e-4)
    {
        if (m_liveSinceMs < 0)
            m_liveSinceMs = nowMs;
        if (nowMs - m_liveSinceMs >= 4000)
        {
            paused = false;
            master = NULL;
            rhythm = NULL;
        }
    }
    else
        m_liveSinceMs = -1;
    s.transport = paused ? TransportPaused : TransportPlaying;

    if (registry.hasSources() || live.valid)
        m_lastDataMs = nowMs;
    s.sourcesLost = (m_lastDataMs == 0 || nowMs - m_lastDataMs > 2000);

    // --- track / tier ---
    const QString trackId = master != NULL ? master->state->trackId
                                           : (live.valid ? QStringLiteral("live") : QString());
    if (trackId != m_prevTrackId)
    {
        if (trackId.isEmpty() == false)
            s.trackChanged = true;
        m_prevTrackId = trackId;
        m_peakCount = 0;
        m_inferredSection = SecSilence;
        m_inferCandidate = -1;
        m_dropPending = false;
        m_energyHistory.clear();
    }
    s.trackId = trackId;
    if (master != NULL)
    {
        s.track = master->info;
        s.analysis = master->analysis;
        s.tier = master->hasAnalysis ? qMax(int(T1), master->analysis.tier) : int(T1);
        s.positionSec = master->position;
        s.durationSec = master->info.durationSec > 0 ? master->info.durationSec
                                                      : master->analysis.durationSec;
    }
    else
    {
        s.track = TrackInfo();
        s.analysis = TrackAnalysis();
        s.tier = T0;
        s.positionSec = 0;
        s.durationSec = 0;
    }
    s.annotations = s.analysis.annotations;
    s.playing = (master != NULL && master->state->playing)
            || (master == NULL && liveNorm > 0.12 && live.rms > 1e-4);

    computeClock(master, live, nowMs);
    if (s.trackChanged)
        m_trackStartBeat = s.beat;
    computeEnergy(decks, master, live, liveNorm);
    // live input may be quiet for a moment (s.silence), a removed deck may not
    if (paused == false && s.playing == false && (live.valid == false || s.silence))
        s.transport = TransportStopped;

    if (master != NULL && master->hasAnalysis && master->analysis.hasStructure())
        computeSectionPlanned(*master);
    else
        computeSectionInferred();

    for (int l = 0; l < PatLayerCount; l++)
    {
        PatternRef ref;
        const PatternSpan *span = master != NULL && master->hasAnalysis
                ? master->analysis.patternAt(l, master->position, &ref.index) : NULL;
        if (span != NULL)
        {
            const BeatGrid &grid = master->analysis.grid;
            ref.id = span->id;
            ref.variant = span->variant;
            if (s.patterns[l].index == ref.index && s.trackChanged == false)
                ref.startBeat = s.patterns[l].startBeat;
            else
                ref.startBeat = grid.valid ? grid.beatAt(span->start)
                                           : s.beat - (master->position - span->start) / qMax(0.1, s.beatSec);
        }
        s.patterns[l] = ref;
    }

    // phrase grid
    {
        const int bpb = qMax(1, s.beatsPerBar);
        int anchorBar = 0;
        if (s.planned)
            anchorBar = int(std::floor((s.sectionStartBeat + 0.01) / bpb));
        else
            anchorBar = int(std::floor((m_trackStartBeat + 0.01) / bpb));
        int rel = s.barIndex - anchorBar;
        int mod = rel % s.phraseLen;
        if (mod < 0)
            mod += s.phraseLen;
        s.barInPhrase = mod + 1;
        s.phraseIndex = rel >= 0 ? rel / s.phraseLen : -1;
        s.isPhraseStart = s.isDownbeat && s.barInPhrase == 1;
        if (s.planned == false && s.barsToBoundary < 0 && s.hasClock)
            s.barsToBoundary = double(s.phraseLen - s.barInPhrase) + (1.0 - s.barPhase);
    }

    if ((s.silence && paused == false) || s.sourcesLost)
    {
        s.section = SecSilence;
        s.planned = false;
    }

    applyForced();
    computeEvents(decks, master, rhythm, live, liveNorm, events);
    computeCharacter(master);
    computeSong();

    if (s.section != m_prevSection)
    {
        s.sectionChanged = true;
        m_prevSection = s.section;
    }
    m_prevBeat = s.beat;
    m_prevPositions.clear();
    for (const DeckCalc &d : decks)
        m_prevPositions.insert(d.ref.key(), d.position);
    return s;
}

/*****************************************************************************
 * Decks and masters (Section 17.1)
 *****************************************************************************/

void StateBuilder::computeDecks(const SourceRegistry &registry, qint64 nowMs,
                                QList<DeckCalc> &decks)
{
    const QList<DeckRef> refs = registry.decks();
    auto priorityOf = [&registry](const DeckRef &r)
    {
        const SourceInfo *si = registry.source(r.sourceId);
        return si != NULL ? si->priority : 0;
    };
    for (const DeckRef &ref : refs)
    {
        const DeckState *ds = registry.deckState(ref);
        if (ds == NULL)
            continue;
        // the same playing track reported by two sources (e.g. SongRequest push
        // and the legacy pull fallback): only the higher priority source counts
        bool shadowed = false;
        if (ds->trackId.isEmpty() == false && ds->playing)
        {
            for (const DeckRef &o : refs)
            {
                if (o.sourceId == ref.sourceId)
                    continue;
                const DeckState *os = registry.deckState(o);
                if (os != NULL && os->playing && os->trackId == ds->trackId
                        && (priorityOf(o) > priorityOf(ref)
                            || (priorityOf(o) == priorityOf(ref) && o.sourceId < ref.sourceId)))
                    shadowed = true;
            }
        }
        if (shadowed)
            continue;
        DeckCalc d;
        d.ref = ref;
        d.state = ds;
        d.info = registry.trackInfo(ref);
        d.position = ds->positionAt(nowMs);
        double w = 0.0;
        if (ds->playing && ds->cueing == false)
        {
            w = qMin(1.0, ds->channelFader) * qMin(1.0, ds->crossfaderGain)
                    * (0.5 + 0.5 * qMin(1.0, ds->eqLow)) * qMin(1.0, ds->volume);
            if (ds->onAir == false)
                w = 0.0;
        }
        d.weight = clamp01(w);
        if (ds->trackId.isEmpty() == false && registry.hasAnalysis(ds->trackId))
        {
            d.analysis = registry.analysis(ds->trackId);
            d.hasAnalysis = true;
        }
        else if (ds->trackId.isEmpty() == false)
        {
            // metadata-only merge (key, genre, annotations from track.loaded)
            d.analysis = registry.analysis(ds->trackId);
        }

        double hpf = 0.0;
        for (const DeckFx &fx : ds->fx)
        {
            if (fx.active && fx.type == FxHighPass)
                hpf = qMax(hpf, fx.amount);
        }
        if (ds->filter > 0.0)
            hpf = qMax(hpf, ds->filter);

        const LiveFeatures df = registry.deckFeatures(ref, nowMs);
        double low = -1.0;
        if (d.analysis.low.isEmpty() == false)
            low = d.analysis.low.at(d.position);
        else if (d.analysis.beatEnergy.isEmpty() == false && d.analysis.grid.valid)
        {
            const int bi = int(std::floor(d.analysis.grid.beatAt(d.position)));
            if (bi >= 0 && bi < d.analysis.beatEnergy.size())
                low = d.analysis.beatEnergy.at(bi).value(0);
        }
        if (df.valid)
            low = low < 0 ? df.low : 0.5 * low + 0.5 * df.low;
        if (low < 0)
            low = 0.5;
        d.lowPresence = clamp01(low * qMin(1.0, ds->eqLow) * (1.0 - 0.85 * hpf));

        double e = -1.0;
        if (d.analysis.energy.isEmpty() == false)
            e = structuralEnergy(d);
        if (df.valid)
            e = e < 0 ? clamp01(df.rms * 2.0) : 0.6 * e + 0.4 * clamp01(df.rms * 2.0);
        d.energy = e;
        decks.append(d);
    }
}

/** Typical energy of a section type: the part of the energy that is known from
 *  the structure, however loud the master is. */
static double sectionEnergy(int section, double progress)
{
    switch (section)
    {
    case SecSilence: return 0.0;
    case SecIntro: return 0.40;
    case SecVerse: return 0.52;
    case SecPreChorus: return lerp(0.56, 0.68, progress);
    case SecBuild: return lerp(0.55, 0.92, progress);
    case SecDrop: return 0.97;
    case SecChorus: return 0.88;
    case SecGroove: return 0.74;
    case SecBreakdown: return 0.28;
    case SecBridge: return 0.48;
    case SecSolo: return 0.78;
    case SecOutro: return 0.38;
    default: return 0.60;
    }
}

void StateBuilder::updateRange(EnergyRange &range, const Curve &curve)
{
    if (range.samples == curve.values.size())
        return;
    QVector<float> v;
    for (float x : curve.values)
        if (x > 0.05f)
            v << x;
    std::sort(v.begin(), v.end());
    range = EnergyRange();
    range.samples = curve.values.size();
    if (v.isEmpty() == false)
    {
        range.low = v.at(int((v.size() - 1) * 0.10));
        range.high = v.at(int((v.size() - 1) * 0.95));
    }
}

double StateBuilder::structuralEnergy(const DeckCalc &deck)
{
    const TrackAnalysis &a = deck.analysis;
    const double pos = deck.position;
    if (a.hasStructure() == false)
        return a.energy.at(pos);

    // modern masters are loud all the time (0.7 .. 0.9 in every section), so
    // the loudness only counts relative to the range of the track itself
    EnergyRange &range = m_energyRange[deck.state->trackId];
    updateRange(range, a.energy);
    const double span = range.high - range.low;
    const double loudness = a.energy.mean(pos - 0.4, pos + 0.4);
    const double relative = span > 0.05 ? clamp01((loudness - range.low) / span) : 0.5;

    const SectionSpan *sec = a.sectionAt(pos);
    double sum = 0.55 * (sec != NULL ? sectionEnergy(sec->type, clamp01((pos - sec->start)
                                                 / qMax(0.05, sec->end - sec->start)))
                                     : 0.35);
    double weight = 0.55;
    sum += 0.25 * relative;
    weight += 0.25;
    if (a.drums.isEmpty() == false && a.bass.isEmpty() == false)
    {
        sum += 0.20 * clamp01(0.6 * a.drums.mean(pos - 0.4, pos + 0.4)
                              + 0.4 * a.bass.mean(pos - 0.4, pos + 0.4));
        weight += 0.20;
    }
    return clamp01(sum / weight);
}

void StateBuilder::chooseMasters(QList<DeckCalc> &decks, qint64 nowMs)
{
    MusicalState &s = m_state;
    Q_UNUSED(nowMs)

    const DeckCalc *best = NULL;
    const DeckCalc *cur = NULL;
    for (const DeckCalc &d : decks)
    {
        if (best == NULL || d.weight > best->weight)
            best = &d;
        if (d.ref.key() == m_masterKey)
            cur = &d;
    }

    if (best == NULL || best->weight < 0.02)
    {
        // nothing audible: keep the last master while it is merely paused
        if (cur == NULL)
            m_masterKey.clear();
    }
    else if (cur == NULL || cur->weight < 0.02)
    {
        if (m_masterKey.isEmpty() == false && m_masterKey != best->ref.key())
            s.masterSwitched = true;
        m_masterKey = best->ref.key();
        m_pendingMasterKey.clear();
    }
    else if (best != cur && best->weight > cur->weight + 0.15)
    {
        // master_switch_margin 0.15, hold 1 beat, quantised to a downbeat
        if (m_pendingMasterKey != best->ref.key())
        {
            m_pendingMasterKey = best->ref.key();
            m_pendingSinceBeat = s.beat;
        }
        else if (s.hasClock == false || (s.beat - m_pendingSinceBeat >= 1.0 && s.isDownbeat)
                 || s.beat - m_pendingSinceBeat >= 8.0)
        {
            s.masterSwitched = true;
            m_masterKey = best->ref.key();
            m_pendingMasterKey.clear();
        }
    }
    else
    {
        m_pendingMasterKey.clear();
    }

    // rhythm master: highest w x low presence
    const DeckCalc *rbest = NULL;
    const DeckCalc *rcur = NULL;
    for (const DeckCalc &d : decks)
    {
        if (d.weight < 0.05)
            continue;
        if (rbest == NULL || d.weight * d.lowPresence > rbest->weight * rbest->lowPresence)
            rbest = &d;
        if (d.ref.key() == m_rhythmKey)
            rcur = &d;
    }
    if (rbest == NULL)
        m_rhythmKey = m_masterKey;
    else if (rcur == NULL || rbest->weight * rbest->lowPresence
             > rcur->weight * rcur->lowPresence + 0.1)
        m_rhythmKey = rbest->ref.key();

    // views + transition
    s.decks.clear();
    const DeckCalc *masterDeck = NULL;
    const DeckCalc *other = NULL;
    for (const DeckCalc &d : decks)
    {
        DeckView v;
        v.ref = d.ref;
        v.weight = d.weight;
        v.lowPresence = d.lowPresence;
        v.energy = d.energy;
        v.tier = d.hasAnalysis ? qMax(int(T1), d.analysis.tier) : int(T1);
        v.positionSec = d.position;
        v.playing = d.state != NULL && d.state->playing;
        v.trackId = d.state != NULL ? d.state->trackId : QString();
        v.title = d.info.title;
        const SectionSpan *span = d.analysis.sectionAt(d.position);
        v.section = span != NULL ? span->type : SecUnknown;
        s.decks.append(v);
        if (d.ref.key() == m_masterKey)
            masterDeck = &d;
        else if (d.weight > 0.25 && (other == NULL || d.weight > other->weight))
            other = &d;
    }
    s.lightingMaster = masterDeck != NULL ? masterDeck->ref : DeckRef();
    for (const DeckCalc &d : decks)
    {
        if (d.ref.key() == m_rhythmKey)
            s.rhythmMaster = d.ref;
    }
    s.outgoing = DeckRef();
    s.outgoingTrackId.clear();
    s.transitionState = TransNone;
    s.transitionProgress = -1;
    if (masterDeck != NULL && other != NULL && masterDeck->weight > 0.25)
    {
        // incoming = the deck that started its track more recently
        const bool otherIncoming = other->position < masterDeck->position;
        const DeckCalc *in = otherIncoming ? other : masterDeck;
        const DeckCalc *out = otherIncoming ? masterDeck : other;
        s.transitionState = TransBlending;
        s.transitionProgress = clamp01(in->weight / qMax(1e-6, in->weight + out->weight));
        s.outgoing = out->ref;
        s.outgoingTrackId = out->state != NULL ? out->state->trackId : QString();
    }
}

/*****************************************************************************
 * Clock (Section 6.1)
 *****************************************************************************/

void StateBuilder::computeClock(const DeckCalc *master, const LiveFeatures &live, qint64 nowMs)
{
    MusicalState &s = m_state;
    double beat = 0.0;
    double bpm = 0.0;
    double conf = 0.0;
    int bpb = 4;
    int inBar = 0;

    if (master != NULL && master->state != NULL)
    {
        const DeckState *ds = master->state;
        const BeatGrid &grid = master->analysis.grid;
        const double pos = master->position;
        if (grid.valid)
            bpb = grid.beatsPerBar;
        if (ds->hasBeatIndex && ds->gridValid)
        {
            beat = ds->beatIndexAt(nowMs);
            conf = 1.0;
            if (ds->inBar > 0)
            {
                const double sampleBeat = std::floor(ds->beatIndex);
                int rel = (ds->inBar - 1 + int(std::floor(beat) - sampleBeat)) % bpb;
                if (rel < 0)
                    rel += bpb;
                inBar = rel + 1;
            }
        }
        else if (grid.valid && grid.bpm > 20.0)
        {
            beat = grid.beatAt(pos);
            conf = 1.0;
        }
        else if (ds->bpm > 20.0)
        {
            const double trackBpm = ds->originalBpm > 20.0 ? ds->originalBpm : ds->bpm / qMax(0.5, ds->rate);
            beat = pos * trackBpm / 60.0;
            conf = 0.7;
        }
        if (ds->bpm > 20.0)
            bpm = ds->bpm;
        else if (grid.valid)
            bpm = grid.bpmAt(pos) * (ds->rate > 0 ? ds->rate : 1.0);
        if (inBar <= 0 && conf > 0.0)
        {
            if (grid.valid)
                inBar = grid.inBarAt(int(std::floor(beat)));
            else
            {
                int rel = int(std::floor(beat)) % bpb;
                if (rel < 0)
                    rel += bpb;
                inBar = rel + 1;
            }
        }
        if (ds->scratching)
            conf = qMin(conf, 0.4);
    }

    if (conf <= 0.0)
    {
        // T0: live beat tracking
        double onset = 0.0;
        if (live.valid)
            onset = qMax(live.kick, live.flux > 0.6 ? live.flux : 0.0);
        m_tracker.update(nowMs, onset, live.valid ? live.bpm : 0.0,
                         live.valid ? live.beatPhase : -1.0);
        beat = m_tracker.beatAt(nowMs);
        bpm = m_tracker.bpm();
        conf = live.valid ? m_tracker.confidence() : 0.0;
        int rel = int(std::floor(beat)) % bpb;
        if (rel < 0)
            rel += bpb;
        inBar = rel + 1;
        if (live.valid && live.downbeat && conf > 0.3)
            inBar = 1;
    }

    s.hasClock = conf >= 0.3;
    s.clockConfidence = conf;
    s.bpm = bpm > 20.0 ? qBound(40.0, bpm, 240.0) : 120.0;
    s.beatSec = 60.0 / s.bpm;
    s.beatsPerBar = bpb;
    s.beat = beat;
    s.beatIndex = int(std::floor(beat));
    s.beatPhase = frac(beat);
    s.beatInBar = qBound(1, inBar, bpb);
    s.barIndex = int(std::floor((double(s.beatIndex - (s.beatInBar - 1)) + 0.01) / bpb));
    s.barPhase = (double(s.beatInBar - 1) + s.beatPhase) / bpb;
    s.phraseLen = kPhraseBars;

    // edges (no edges on seeks / jumps)
    const double delta = beat - m_prevBeat;
    if (delta > 0.0 && delta < 2.0)
    {
        s.isBeat = std::floor(beat) != std::floor(m_prevBeat);
        s.isOffbeat = s.isBeat == false && std::floor(beat * 2.0) != std::floor(m_prevBeat * 2.0);
        s.isDownbeat = s.isBeat && s.beatInBar == 1;
    }
}

/*****************************************************************************
 * Energy (Section 6.3, 10, 17.3)
 *****************************************************************************/

void StateBuilder::computeEnergy(const QList<DeckCalc> &decks, const DeckCalc *master,
                                 const LiveFeatures &live, double liveNorm)
{
    MusicalState &s = m_state;
    double maxW = 0.0;
    double sumW = 0.0;
    bool any = false;
    for (const DeckCalc &d : decks)
    {
        if (d.weight < 0.02)
            continue;
        double e = d.energy;
        if (&d == master && liveNorm >= 0.0)
            e = e < 0 ? liveNorm : 0.65 * e + 0.35 * liveNorm;
        if (e < 0)
            e = 0.55; // T1 without any audio information: neutral groove
        const double ew = e * d.weight;
        sumW += ew;
        maxW = qMax(maxW, ew);
        any = true;
    }
    double raw = 0.0;
    if (any)
        raw = clamp01(maxW + 0.25 * (sumW - maxW));
    else if (liveNorm >= 0.0)
        raw = liveNorm;

    // a pause keeps the energy, so the show goes on at the same level
    if (s.transport == TransportPaused)
        raw = s.energy;

    // DJ FX on the master (reality check)
    s.hpf = s.lpf = 0.0;
    s.echo = s.loopRoll = s.brake = s.eqLowKill = s.reverb = false;
    s.scratching = s.loopActive = false;
    s.loopBeats = 0;
    s.otherFx = FxNone;
    s.otherFxAmount = s.otherFxBeats = s.echoBeats = 0.0;
    if (master != NULL && master->state != NULL)
    {
        const DeckState *ds = master->state;
        for (const DeckFx &fx : ds->fx)
        {
            if (fx.active == false)
                continue;
            switch (fx.type)
            {
            case FxHighPass: s.hpf = qMax(s.hpf, fx.amount); break;
            case FxLowPass: s.lpf = qMax(s.lpf, fx.amount); break;
            case FxEcho: s.echo = true; s.echoBeats = fx.beats; break;
            case FxLoopRoll: s.loopRoll = true; s.loopBeats = fx.beats; break;
            case FxBrake:
            case FxSpinBack: s.brake = true; break;
            case FxEqLowKill: s.eqLowKill = true; break;
            case FxReverb: s.reverb = true; break;
            case FxScratch: s.scratching = true; break;
            case FxFlanger:
            case FxPitch:
            case FxNoise:
            case FxCrush:
            case FxGate:
                s.otherFx = fx.type;
                s.otherFxAmount = fx.amount > 0.0 ? clamp01(fx.amount) : 0.6;
                s.otherFxBeats = fx.beats;
                break;
            default: break;
            }
        }
        if (ds->filter > 0.05) s.hpf = qMax(s.hpf, ds->filter);
        if (ds->filter < -0.05) s.lpf = qMax(s.lpf, -ds->filter);
        if (ds->eqLow < 0.15) s.eqLowKill = true;
        s.scratching = s.scratching || ds->scratching;
        s.loopActive = ds->loopActive;
        if (s.loopActive && s.loopBeats <= 0)
            s.loopBeats = ds->loopLengthBeats;
    }
    raw *= (1.0 - 0.3 * s.hpf) * (1.0 - 0.35 * s.lpf) * (s.eqLowKill ? 0.85 : 1.0);

    const double beatSec = s.beatSec;
    // energy_attack 1 beat, energy_release 4 beats (Section 22)
    const double tau = raw > s.energy ? 1.0 * beatSec : 4.0 * beatSec;
    s.energy += (raw - s.energy) * (1.0 - std::exp(-s.dt / qMax(0.02, tau)));
    const double fastSrc = liveNorm >= 0.0 ? liveNorm : raw;
    s.energyFast += (fastSrc - s.energyFast) * (1.0 - std::exp(-s.dt / qMax(0.02, 0.25 * beatSec)));
    m_slowEnergy += (s.energy - m_slowEnergy) * (1.0 - std::exp(-s.dt / 30.0));
    m_prevRawEnergy = raw;

    // low presence (reality check: live wins for what is audible now)
    double low = master != NULL ? master->lowPresence : -1.0;
    if (live.valid)
    {
        const double ll = clamp01(qMax(live.low, live.sub));
        low = low < 0 ? ll : 0.4 * low + 0.6 * ll;
    }
    if (low < 0)
        low = 0.0;
    s.lowPresence += (clamp01(low) - s.lowPresence) * (1.0 - std::exp(-s.dt / qMax(0.02, 0.5 * beatSec)));

    // brightness, vocals, bass
    double bright = -1.0;
    if (master != NULL && master->analysis.high.isEmpty() == false)
    {
        const double h = master->analysis.high.at(master->position);
        const double m = master->analysis.mid.at(master->position);
        const double l = master->analysis.low.at(master->position);
        bright = clamp01(h / qMax(0.05, (l + m + h) / 1.5));
    }
    if (live.valid)
    {
        const double lb = live.brightness >= 0 ? live.brightness : clamp01(live.high * 1.5);
        bright = bright < 0 ? lb : 0.5 * bright + 0.5 * lb;
    }
    if (bright >= 0)
        s.brightness += (bright - s.brightness) * (1.0 - std::exp(-s.dt / 1.0));

    double vocal = -1.0;
    if (master != NULL && master->analysis.vocals.isEmpty() == false)
        vocal = clamp01(master->analysis.vocals.at(master->position));
    else
    {
        double mid = 0.0, l = 0.0, h = 0.0;
        if (master != NULL && master->analysis.mid.isEmpty() == false)
        {
            mid = master->analysis.mid.at(master->position);
            l = master->analysis.low.at(master->position);
            h = master->analysis.high.at(master->position);
        }
        else if (live.valid)
        {
            mid = live.mid;
            l = live.low;
            h = live.high;
        }
        vocal = clamp01(0.25 + 0.9 * (mid - 0.5 * (l + h)));
    }
    s.vocalPresence += (vocal - s.vocalPresence) * (1.0 - std::exp(-s.dt / 0.6));

    double bass = s.lowPresence;
    if (master != NULL && master->analysis.bass.isEmpty() == false)
        bass = clamp01(master->analysis.bass.at(master->position));
    s.bassEnvelope += (bass - s.bassEnvelope) * (1.0 - std::exp(-s.dt / qMax(0.02, beatSec / 16.0)));

    // melody and chords: up with the note, slowly down after it
    if (master != NULL && master->analysis.other.isEmpty() == false && master->state != NULL)
    {
        EnergyRange &range = m_melodyRange[master->state->trackId];
        updateRange(range, master->analysis.other);
        // a voice alone carries the melody as well
        const double m = qMax(clamp01((master->analysis.other.at(master->position) - range.low)
                                      / qMax(0.1, range.high - range.low)),
                              0.9 * clamp01(master->analysis.vocals.at(master->position)));
        if (s.melody < 0.0)
            s.melody = m;
        s.melody += (m - s.melody) * (1.0 - std::exp(-s.dt / (m > s.melody ? 0.08 : 0.40)));
    }
    else
        s.melody = -1.0;

    // history per beat and trend over 8 beats
    if (s.isBeat)
    {
        m_energyHistory.append(s.energy);
        m_lowHistory.append(s.lowPresence);
        while (m_energyHistory.size() > 32)
            m_energyHistory.removeFirst();
        while (m_lowHistory.size() > 32)
            m_lowHistory.removeFirst();
    }
    if (m_energyHistory.size() >= 8)
    {
        const double past = m_energyHistory.at(m_energyHistory.size() - 8);
        s.energyTrend = qBound(-1.0, (s.energy - past) * 4.0, 1.0);
    }
    else
        s.energyTrend = 0.0;

    // band hysteresis: up after 2 beats, down after 1 bar
    const int target = energyToBand(s.energy);
    if (target == s.energyBand)
        m_bandCandidate = -1;
    else
    {
        const double now = s.hasClock ? s.beat : s.nowMs / 500.0;
        if (target != m_bandCandidate)
        {
            m_bandCandidate = target;
            m_bandCandidateSince = now;
        }
        const double need = target > s.energyBand ? 2.0 : double(s.beatsPerBar);
        if (now - m_bandCandidateSince >= need)
        {
            s.energyBand = target;
            m_bandCandidate = -1;
        }
    }

    // silence (>= 1.5 s below threshold or nothing playing)
    const bool quiet = s.playing == false || (liveNorm >= 0.0 && liveNorm < 0.06 && master == NULL);
    if (quiet)
    {
        if (m_silentSinceMs < 0)
            m_silentSinceMs = s.nowMs;
    }
    else
        m_silentSinceMs = -1;
    s.silence = quiet && m_silentSinceMs >= 0 && s.nowMs - m_silentSinceMs >= 1500;
}

/*****************************************************************************
 * Section from a T2+ timeline
 *****************************************************************************/

void StateBuilder::computeSectionPlanned(const DeckCalc &master)
{
    MusicalState &s = m_state;
    const TrackAnalysis &a = master.analysis;
    const double pos = master.position;
    const double trackBpm = a.grid.valid && a.grid.bpm > 20.0 ? a.grid.bpmAt(pos)
            : (master.state->originalBpm > 20.0 ? master.state->originalBpm : s.bpm);
    auto beatOf = [&](double sec) -> double
    {
        if (a.grid.valid)
            return a.grid.beatAt(sec);
        return s.beat + (sec - pos) * trackBpm / 60.0;
    };

    s.planned = true;
    s.reducedDrive = false;
    int idx = -1;
    const SectionSpan *span = a.sectionAt(pos, &idx);
    if (span == NULL)
    {
        if (a.sections.isEmpty() == false && pos < a.sections.first().start)
        {
            s.section = SecIntro;
            s.sectionOccurrence = 1;
            s.sectionStartBeat = beatOf(0.0);
            s.sectionProgress = clamp01(pos / qMax(0.1, a.sections.first().start));
            s.barsToBoundary = (beatOf(a.sections.first().start) - s.beat) / s.beatsPerBar;
            s.nextSection = a.sections.first().type;
            s.sectionConfidence = 0.6;
            idx = -1;
        }
        else
        {
            s.section = SecOutro;
            s.sectionOccurrence = 1;
            s.sectionStartBeat = a.sections.isEmpty() ? s.beat : beatOf(a.sections.last().end);
            s.sectionProgress = -1;
            s.barsToBoundary = -1;
            s.nextSection = SecSilence;
            s.sectionConfidence = 0.6;
            idx = a.sections.size();
        }
        s.isLastOccurrence = 1;
    }
    else
    {
        s.section = span->type;
        s.sectionOccurrence = qMax(1, span->occurrence);
        s.sectionStartBeat = beatOf(span->start);
        const double endBeat = beatOf(span->end);
        s.sectionProgress = clamp01((pos - span->start) / qMax(0.05, span->end - span->start));
        s.barsToBoundary = qMax(0.0, (endBeat - s.beat) / s.beatsPerBar);
        s.nextSection = (idx + 1 < a.sections.size()) ? a.sections.at(idx + 1).type : SecOutro;
        s.sectionConfidence = span->confidence;
        s.isLastOccurrence = 1;
        for (int i = idx + 1; i < a.sections.size(); i++)
        {
            if (a.sections.at(i).type == span->type)
            {
                s.isLastOccurrence = 0;
                break;
            }
        }
        s.fillStartBeat = span->hasFill ? beatOf(span->fillStart) : -1.0;
    }
    // rekordbox end beat: the tail after the last phrase is an outro
    if (a.rbEndBeat > 0 && a.grid.valid && s.beat > a.rbEndBeat)
        s.section = SecOutro;

    // build phases (11.5)
    s.buildPhase = 0;
    s.buildProgress = -1;
    s.buildEndsInDrop = -1;
    if (s.section == SecBuild)
    {
        s.buildProgress = s.sectionProgress;
        s.buildEndsInDrop = (s.nextSection == SecDrop || s.nextSection == SecChorus) ? 1 : 0;
        const double beatsLeft = s.barsToBoundary * s.beatsPerBar;
        if (s.buildEndsInDrop == 1 && beatsLeft <= 1.0)
            s.buildPhase = 3;
        else
            s.buildPhase = s.buildProgress < 0.5 ? 1 : 2;
    }
    else if (s.section == SecBreakdown && s.nextSection == SecBuild
             && s.barsToBoundary >= 0 && s.barsToBoundary <= 2.0)
    {
        // the last 2 bars of a breakdown already start phase A (11.9)
        s.buildPhase = 1;
        s.buildProgress = 0.0;
    }

    // next hit lookahead (DROP / CHORUS boundary or explicit DROP_HIT)
    s.beatsToNextHit = -1;
    for (int i = qMax(0, idx + 1); i < a.sections.size(); i++)
    {
        const int t = a.sections.at(i).type;
        if (t == SecDrop || t == SecChorus)
        {
            s.beatsToNextHit = beatOf(a.sections.at(i).start) - s.beat;
            s.nextHitType = t == SecDrop ? EvDropHit : EvChorusHit;
            break;
        }
    }
    for (const TimedEvent &e : a.events)
    {
        if (e.type != EvDropHit || e.sec <= pos)
            continue;
        const double b = beatOf(e.sec) - s.beat;
        if (s.beatsToNextHit < 0 || b < s.beatsToNextHit - 0.5)
        {
            s.beatsToNextHit = b;
            s.nextHitType = EvDropHit;
        }
        break;
    }
}

/*****************************************************************************
 * Section inference for T0/T1 (Section 20.2)
 *****************************************************************************/

void StateBuilder::computeSectionInferred()
{
    MusicalState &s = m_state;
    s.planned = false;
    s.sectionProgress = -1;
    s.isLastOccurrence = -1;
    s.nextSection = SecUnknown;
    s.beatsToNextHit = -1;
    s.fillStartBeat = -1;
    s.buildProgress = -1;
    s.buildEndsInDrop = -1;
    s.buildPhase = 0;
    s.sectionConfidence = 0.5;
    s.reducedDrive = false;

    const int band = s.energyBand;
    const double sinceStart = s.beat - m_trackStartBeat;
    const double time = s.hasClock ? s.beat : s.nowMs / 500.0;

    int cand = SecGroove;
    if (band <= 1 && s.lowPresence < 0.3)
        cand = sinceStart < 64 ? SecIntro : SecBreakdown;
    else if (band <= 1)
        cand = sinceStart < 64 ? SecIntro : SecVerse;
    else if (band == 2)
        cand = sinceStart < 32 && m_peakCount == 0 ? SecIntro : SecVerse;
    else if (band == 3)
        cand = s.vocalPresence > 0.55 ? SecVerse : SecGroove;
    else if (band == 4)
        cand = s.vocalPresence > 0.55 ? SecChorus : SecDrop;
    else
        cand = SecDrop;

    // rising trend >= 4 bars, brightness up, low presence falling: BUILD A
    bool building = false;
    if (m_energyHistory.size() >= 16 && m_lowHistory.size() >= 16)
    {
        const double e16 = m_energyHistory.at(m_energyHistory.size() - 16);
        const double l16 = m_lowHistory.at(m_lowHistory.size() - 16);
        building = s.energy - e16 > 0.10 && s.lowPresence < l16 - 0.05 && s.energyTrend > 0.1
                && band >= 2 && band <= 4;
    }
    if (building)
        cand = SecBuild;

    // low presence absent >= 2 bars and energy falling: BREAKDOWN
    if (s.lowPresence < 0.25 && s.energyTrend < 0.0)
    {
        if (m_lowAbsentSinceBeat < 0)
            m_lowAbsentSinceBeat = time;
        if (time - m_lowAbsentSinceBeat >= 2.0 * s.beatsPerBar && band <= 3)
            cand = SecBreakdown;
    }
    else
        m_lowAbsentSinceBeat = -1;

    // drop detection: low presence jumps < 0.3 -> > 0.6 with energy jump >= 0.2
    bool dropNow = false;
    if (m_lowHistory.size() >= 4 && m_energyHistory.size() >= 4)
    {
        const double lPrev = m_lowHistory.at(m_lowHistory.size() - 4);
        const double ePrev = m_energyHistory.at(m_energyHistory.size() - 4);
        if (lPrev < 0.3 && s.lowPresence > 0.6 && s.energyFast - ePrev >= 0.2
                && m_inferredSection != SecDrop)
            dropNow = true;
    }
    // track starts at full energy (DJ dropped it in its drop)
    if (sinceStart < 8 && band >= 4 && m_inferredSection != SecDrop && s.playing)
        dropNow = true;

    if (dropNow)
    {
        m_inferredSection = SecDrop;
        m_dropPending = true;
        m_inferCandidate = -1;
        m_peakCount++;
    }
    else if (cand != m_inferredSection)
    {
        if (cand != m_inferCandidate)
        {
            m_inferCandidate = cand;
            m_inferCandidateSinceBeat = time;
        }
        const double need = cand == SecBuild ? 8.0 : kSectionMinBeats;
        const bool snap = s.hasClock == false || s.isDownbeat;
        if (time - m_inferCandidateSinceBeat >= need && snap)
        {
            if (cand == SecDrop || cand == SecChorus)
                m_peakCount++;
            m_inferredSection = cand;
            m_inferCandidate = -1;
            s.sectionStartBeat = s.beat;
        }
    }
    else
        m_inferCandidate = -1;

    if (m_inferredSection == SecSilence && s.playing)
        m_inferredSection = band >= 4 ? SecDrop : SecIntro;

    if (s.sectionChanged || m_inferredSection != s.section)
        s.sectionStartBeat = s.beat;
    s.section = m_inferredSection;
    s.sectionOccurrence = (s.section == SecDrop || s.section == SecChorus) ? qMax(1, m_peakCount) : 1;
    s.reducedDrive = (s.section == SecDrop && band == 4);
    if (s.section == SecBuild)
    {
        s.buildPhase = 1;
        s.buildEndsInDrop = -1;
    }
}

void StateBuilder::applyForced()
{
    MusicalState &s = m_state;
    if (m_forceBuildEndBeat > 0)
    {
        if (s.beat < m_forceBuildEndBeat)
        {
            s.section = SecBuild;
            s.planned = true;
            s.sectionConfidence = 1.0;
            s.buildProgress = clamp01((s.beat - m_forceBuildStartBeat)
                                      / qMax(1.0, m_forceBuildEndBeat - m_forceBuildStartBeat));
            s.sectionProgress = s.buildProgress;
            s.buildEndsInDrop = 1;
            s.beatsToNextHit = m_forceBuildEndBeat - s.beat;
            s.nextHitType = EvDropHit;
            s.nextSection = SecDrop;
            s.barsToBoundary = s.beatsToNextHit / s.beatsPerBar;
            s.buildPhase = s.beatsToNextHit <= 1.0 ? 3 : (s.buildProgress < 0.5 ? 1 : 2);
        }
        else
        {
            m_forceBuildEndBeat = 0;
            m_armDrop = true; // FORCE_BUILD ends with ARMED_DROP
        }
    }
}

/*****************************************************************************
 * Events (Section 6.4)
 *****************************************************************************/

void StateBuilder::computeEvents(const QList<DeckCalc> &decks, const DeckCalc *master,
                                 const DeckCalc *rhythm, const LiveFeatures &live,
                                 double liveNorm, const QList<LiveEvent> &events)
{
    MusicalState &s = m_state;
    if (s.isBeat) addEvent(StateEvent(EvBeat, 1.0));
    if (s.isDownbeat) addEvent(StateEvent(EvDownbeat, 1.0));
    if (s.isPhraseStart) addEvent(StateEvent(EvPhraseStart, 1.0));

    // operator / inferred drop on the next downbeat (never a late hit)
    if ((m_armDrop || m_dropPending) && s.isDownbeat)
    {
        StateEvent e(EvDropHit, m_armDrop ? 1.0 : 0.9);
        addEvent(e);
        if (m_armDrop)
        {
            m_inferredSection = SecDrop;
            s.section = SecDrop;
            m_peakCount++;
        }
        m_armDrop = false;
        m_dropPending = false;
    }

    // timeline events of every audible deck (structural only from w >= 0.5)
    bool hadOnsets = false;
    for (const DeckCalc &d : decks)
    {
        if (d.hasAnalysis == false || d.state == NULL || d.state->playing == false)
            continue;
        const bool isMaster = (&d == master);
        const bool isRhythm = (&d == rhythm);
        if (isMaster == false && d.weight < 0.5 && isRhythm == false)
            continue;
        const double prev = m_prevPositions.value(d.ref.key(), -1.0);
        const double pos = d.position;
        if (prev < 0.0 || pos <= prev || pos - prev > 1.0)
            continue; // first frame, paused or seek: no events
        const TrackAnalysis &a = d.analysis;

        if (isMaster)
        {
            // section boundary hits
            const SectionSpan *before = a.sectionAt(prev);
            const SectionSpan *after = a.sectionAt(pos);
            if (after != NULL && before != after && s.trackChanged == false)
            {
                if (after->type == SecDrop || after->type == SecChorus)
                {
                    StateEvent e(after->type == SecDrop ? EvDropHit : EvChorusHit, 1.0);
                    e.fromTimeline = true;
                    addEvent(e);
                }
            }
        }
        for (const TimedEvent &te : a.events)
        {
            if (te.sec <= prev || te.sec > pos)
                continue;
            const bool structural = te.type == EvDropHit || te.type == EvCut
                    || te.type == EvImpact || te.type == EvChorusHit;
            if (isMaster == false && structural == false)
                continue;
            if ((te.type == EvDropHit || te.type == EvChorusHit) && s.hasEvent(te.type))
                continue;
            StateEvent e(te.type, te.confidence, te.strength);
            e.fromTimeline = true;
            e.deck = d.ref.deck;
            addEvent(e);
        }
        // cut end of timeline cuts
        for (const TimedEvent &te : a.events)
        {
            if (te.type == EvCut && te.endSec > 0 && te.endSec > prev && te.endSec <= pos && isMaster)
            {
                StateEvent e(EvCutEnd, te.confidence);
                e.fromTimeline = true;
                addEvent(e);
            }
        }
        if (isRhythm)
        {
            auto scan = [&](const QVector<double> &times, int type)
            {
                if (times.isEmpty())
                    return;
                QVector<double>::const_iterator it =
                        std::upper_bound(times.constBegin(), times.constEnd(), prev);
                for (; it != times.constEnd() && *it <= pos; ++it)
                {
                    StateEvent e(type, 0.95);
                    e.fromTimeline = true;
                    addEvent(e);
                }
                hadOnsets = true;
            };
            scan(a.kicks, EvKick);
            scan(a.snares, EvSnare);
            scan(a.hats, EvHat);
            scan(a.percs, EvPerc);
        }
    }

    // live onsets (rising edges)
    if (hadOnsets == false && live.valid)
    {
        if (live.kick > 0.5 && m_prevKick <= 0.5)
            addEvent(StateEvent(EvKick, 0.75, live.kick));
        if (live.snare > 0.5 && m_prevSnare <= 0.5)
            addEvent(StateEvent(EvSnare, 0.65, live.snare));
        if (live.hat > 0.5 && m_prevHat <= 0.5)
            addEvent(StateEvent(EvHat, 0.6, live.hat));
        hadOnsets = live.kick > 0.0 || live.snare > 0.0 || live.hat > 0.0;
    }
    if (live.valid)
    {
        m_prevKick = live.kick;
        m_prevSnare = live.snare;
        m_prevHat = live.hat;
    }

    // synthesised onsets from the grid (T1/T2 without onset data)
    if (hadOnsets == false && s.hasClock && s.clockConfidence >= 0.5 && s.playing
            && s.section != SecSilence)
    {
        if (s.isBeat && s.lowPresence > 0.35)
            addEvent(StateEvent(EvKick, 0.6, s.lowPresence));
        const bool snareBeat = s.halfTime ? s.beatInBar == 3
                                          : (s.beatInBar == 2 || s.beatInBar == 4);
        if (s.isBeat && snareBeat && s.energy >= 0.45 && s.lowPresence > 0.3)
            addEvent(StateEvent(EvSnare, 0.5, s.energy));
        if (s.isOffbeat && s.energy >= 0.5 && s.brightness >= 0.4)
            addEvent(StateEvent(EvHat, 0.4, s.brightness));
    }

    // registry live events
    const int rhythmDeck = rhythm != NULL ? rhythm->ref.deck : 0;
    for (const LiveEvent &le : events)
    {
        StateEvent e(le.type, le.confidence);
        e.deck = le.deck;
        e.lateBeats = qMax(0.0, (s.nowMs - le.localMs) / 1000.0 / s.beatSec);
        e.fx = le.fx;
        e.amount = le.amount;
        const bool beatType = le.type == EvKick || le.type == EvSnare || le.type == EvHat
                || le.type == EvPerc || le.type == EvBeat || le.type == EvDownbeat;
        if (beatType && le.deck != 0 && le.deck != rhythmDeck)
            continue;
        if (le.type == EvDjFx)
        {
            if (le.fx == FxHighPass) s.hpf = qMax(s.hpf, clamp01(le.amount));
            if (le.fx == FxLowPass) s.lpf = qMax(s.lpf, clamp01(le.amount));
            if (le.fx == FxEcho) s.echo = true;
            if (le.fx == FxLoopRoll) s.loopRoll = true;
            if (le.fx == FxBrake || le.fx == FxSpinBack) s.brake = true;
            if (le.fx == FxEqLowKill) s.eqLowKill = true;
        }
        addEvent(e);
    }

    // live cut detection (>= 1/2 beat of near silence inside music)
    if (liveNorm >= 0.0 && s.playing && master != NULL)
    {
        if (m_liveInCut == false)
        {
            if (liveNorm < 0.05 && s.energy > 0.25)
            {
                if (m_cutSinceMs < 0)
                    m_cutSinceMs = s.nowMs;
                if (s.nowMs - m_cutSinceMs >= 500.0 * s.beatSec)
                {
                    m_liveInCut = true;
                    if (s.hasEvent(EvCut) == false)
                        addEvent(StateEvent(EvCut, 0.9));
                }
            }
            else
                m_cutSinceMs = -1;
        }
        else if (liveNorm > 0.2)
        {
            m_liveInCut = false;
            m_cutSinceMs = -1;
            if (s.hasEvent(EvCutEnd) == false)
                addEvent(StateEvent(EvCutEnd, 0.9));
            addEvent(StateEvent(EvImpact, 0.85));
        }
    }
    else
    {
        m_liveInCut = false;
        m_cutSinceMs = -1;
    }
    bool timelineCut = false;
    s.riser = s.downlifter = -1.0;
    for (const TimedEvent &te : s.analysis.events)
    {
        if ((te.type == EvRiser || te.type == EvDownlifter) && te.endSec > te.sec + 0.25
                && te.sec <= s.positionSec && te.endSec > s.positionSec)
            (te.type == EvRiser ? s.riser : s.downlifter) = (s.positionSec - te.sec) / (te.endSec - te.sec);
        if (te.type == EvCut && te.sec <= s.positionSec && te.endSec > s.positionSec)
            timelineCut = true;
    }
    s.inCut = m_liveInCut || timelineCut;

    // vocal in / out with hysteresis
    if (m_vocalOn == false && s.vocalPresence > 0.45)
    {
        m_vocalOn = true;
        addEvent(StateEvent(EvVocalIn, 0.6));
    }
    else if (m_vocalOn && s.vocalPresence < 0.25)
    {
        m_vocalOn = false;
        addEvent(StateEvent(EvVocalOut, 0.6));
    }

    // onset density per beat
    for (const StateEvent &e : s.events)
    {
        if (e.type == EvKick || e.type == EvSnare || e.type == EvHat || e.type == EvPerc)
            m_onsetCount++;
    }
    if (s.isBeat)
    {
        s.density += (clamp01(m_onsetCount / 4.0) - s.density) * 0.25;
        m_onsetCount = 0;
    }
}

/*****************************************************************************
 * Character (Section 6.5, 15.4)
 *****************************************************************************/

/** Live genre guess. @a energy is a track level energy (analysis mean or the
 *  slow live energy), never the momentary one: a breakdown must not turn a house
 *  track into a ballad. */
static int fallbackGenre(const MusicalState &s, double energy, double &confidence)
{
    confidence = 0.0;
    if (s.hasClock == false || s.clockConfidence < 0.5)
    {
        if (energy < 0.35)
        {
            confidence = 0.4;
            return energy < 0.2 ? GenreAmbient : GenreBallad;
        }
        return GenreUniversal;
    }
    const double bpm = s.bpm;
    const bool fourOnFloor = s.lowPresence > 0.5;
    if (bpm >= 160 && bpm <= 182)
    {
        confidence = 0.6;
        return GenreDnb;
    }
    if (bpm >= 145 && bpm <= 160 && fourOnFloor && s.aggressiveness > 0.5)
    {
        confidence = 0.5;
        return GenreHard;
    }
    if (bpm >= 136 && bpm < 150 && fourOnFloor)
    {
        confidence = 0.4;
        return GenreTrance;
    }
    if (bpm >= 118 && bpm <= 135 && fourOnFloor)
    {
        confidence = 0.5;
        if (s.brightness < 0.4 && s.vocalPresence < 0.35)
            return GenreTechno;
        return GenreHouse;
    }
    if (bpm >= 88 && bpm <= 105 && s.density > 0.4)
    {
        confidence = 0.4;
        return GenreLatinAfro;
    }
    if (bpm >= 60 && bpm < 100 && s.lowPresence > 0.45)
    {
        confidence = 0.5;
        return GenreHipHop;
    }
    if (energy < 0.3)
    {
        confidence = 0.4;
        return GenreBallad;
    }
    return GenreUniversal;
}

void StateBuilder::computeCharacter(const DeckCalc *master)
{
    MusicalState &s = m_state;
    const TrackAnalysis &a = s.analysis;
    const Character &c = a.character;
    Q_UNUSED(master)

    s.mode = a.mode;
    s.key = a.key;
    s.rbBank = a.rbBank;

    double arousal = c.arousal;
    if (a.arousalCurve.isEmpty() == false)
        arousal = a.arousalCurve.at(s.positionSec);
    if (arousal < 0)
        arousal = clamp01(0.2 + 0.55 * m_slowEnergy + 0.25 * clamp01((s.bpm - 85.0) / 60.0));
    double valence = c.valence;
    if (a.valenceCurve.isEmpty() == false)
        valence = a.valenceCurve.at(s.positionSec);
    if (valence < 0)
        valence = 0.5 + (s.mode == 1 ? 0.12 : (s.mode == 0 ? -0.12 : 0.0));
    s.arousal += (clamp01(arousal) - s.arousal) * (1.0 - std::exp(-s.dt / 4.0));
    s.valence += (clamp01(valence) - s.valence) * (1.0 - std::exp(-s.dt / 4.0));
    s.aggressiveness = c.aggressiveness >= 0 ? c.aggressiveness
                                             : clamp01(s.arousal * (1.0 - s.valence) * 1.8);

    int genre = -1;
    double conf = 0.0;
    bool metal = false;
    if (s.annotations.genre >= 0)
    {
        genre = s.annotations.genre;
        conf = 1.0;
    }
    else if (c.genre >= 0)
    {
        genre = c.genre;
        // the shares of all families decide how clear the genre is: with 400
        // styles in the model even a certain one only gets a third of the total
        conf = qBound(0.5, qMax(c.genreConfidence, 0.35 + 0.8 * s.song.families[c.genre]), 0.95);
        metal = c.metal;
    }
    else
    {
        double trackEnergy = m_slowEnergy;
        if (a.energy.isEmpty() == false)
            trackEnergy = a.energy.mean(0.0, a.energy.hop * a.energy.values.size());
        genre = fallbackGenre(s, trackEnergy, conf);
        // rekordbox mood as a weak hint (A.2)
        if (genre == GenreUniversal && a.rbMood > 0)
        {
            conf = 0.3;
            genre = a.rbMood == 1 ? GenreEdm : (a.rbMood == 3 ? GenreBallad : GenrePop);
        }
    }
    if (s.trackChanged && conf < 0.5)
    {
        // a weak first guess on a fresh track (energy still settling) starts neutral
        genre = GenreUniversal;
    }
    if (genre != s.genre)
    {
        // slow genre changes for live guesses (avoid flapping)
        if (conf >= 0.7 || s.trackChanged || s.nowMs - m_genreChangeMs > 8000)
        {
            s.genre = genre;
            m_genreChangeMs = s.nowMs;
        }
    }
    s.genreConfidence = conf;
    s.metal = metal;
    // a ballad counted at 135 is felt at 67
    s.halfTime = c.halfTime == 1 || (c.halfTime < 0 && (s.genre == GenreBass
                 || (s.song.valid && s.song.style == StyleCalm && s.song.arousal < 0.4 && s.bpm > 110.0)));
    // feel tempo folding (4.2): > 150 BPM halved, < 80 BPM doubled
    s.feelBpm = s.bpm > 150.0 ? s.bpm / 2.0 : (s.bpm < 80.0 && s.hasClock ? s.bpm * 2.0 : s.bpm);
    if (s.halfTime && s.feelBpm > 100.0)
        s.feelBpm = s.feelBpm / 2.0;
}

/** The song as a whole: worked out once, looked up in every frame. */
void StateBuilder::computeSong()
{
    MusicalState &s = m_state;
    const TrackAnalysis &a = s.analysis;
    const Character &c = a.character;
    bool known = c.genre >= 0;
    for (double v : c.families)
        known = known || v > 0.0;
    const int genre = s.annotations.genre >= 0 ? s.annotations.genre : (known ? -1 : s.genre);
    const bool analysed = a.hasStructure() || known;
    const QString key = QStringLiteral("%1|%2|%3|%4|%5|%6|%7").arg(s.trackId).arg(genre).arg(a.sections.size())
            .arg(a.energy.values.size()).arg(a.hooks.size()).arg(analysed).arg(analysed ? 0 : int(s.bpm / 16.0));
    if (key != m_songKey)
    {
        m_songKey = key;
        s.song = analysed ? profileSong(a, genre) : profileGenre(s.genre, s.bpm);
    }

    s.power = s.planned ? s.song.powerAt(s.positionSec, &s.dropRole) : 1.0;
    s.strength = s.planned ? s.song.strengthAt(s.positionSec) : -1.0;
    if (s.planned == false)
        s.dropRole = DropMain;
    const double level = s.planned ? s.song.levelAt(s.positionSec) : 1.0;
    s.fullness += (level - s.fullness) * (1.0 - std::exp(-s.dt / (level < s.fullness ? 0.5 : 0.15)));

    // the note of the hook that sounds now
    s.hook = -1;
    s.hookSince = 99.0;
    if (s.planned && s.playing)
    {
        for (int i = 0; i < s.song.hooks.size() && s.hook < 0; i++)
            if (s.beat >= s.song.hooks.at(i).start && s.beat < s.song.hooks.at(i).end)
                s.hook = i;
        if (s.hook >= 0)
        {
            for (const HookSpan::Note &note : s.song.hooks.at(s.hook).notes)
            {
                if (note.beat > s.beat)
                    break;
                s.hookSince = s.beat - note.beat;
                s.hookPlace = note.place;
                s.hookStrength = note.strength;
                s.hookLength = note.length;
            }
        }
    }
}

} // namespace MusicMode
