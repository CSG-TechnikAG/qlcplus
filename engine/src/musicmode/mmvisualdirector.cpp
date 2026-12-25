/*
  Q Light Controller Plus
  mmvisualdirector.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmvisualdirector.h"

#include <algorithm>
#include <cmath>

namespace MusicMode
{

/** Energy bands a world can be shown in (7.1). */
struct FamilyRange { int from, to; };
static const FamilyRange kRanges[SceneFamilyCount] = {
    { 0, 2 },   // VOID
    { 2, 5 },   // TUNNEL
    { 2, 5 },   // GEOMETRY
    { 2, 4 },   // LATTICE
    { 1, 5 },   // PARTICLES
    { 0, 3 },   // FLUID
    { 0, 4 },   // COSMOS
    { 2, 5 },   // KALEIDO
    { 0, 3 },   // FRACTAL
    { 1, 4 },   // LIQUID
    { 0, 3 },   // ORGANIC
    { 3, 5 },   // GLITCH
    { 1, 4 },   // SPECTRUM
    { 2, 5 },   // RIG_ECHO
    { 1, 4 } }; // TYPO_SCENE

static const int kVariants = 3;

/** Worlds that suit a part of a song (10). */
static const QVector<int> &groupFamilies(int group)
{
    static const QVector<int> families[WorldGroupCount] = {
        { SceneVoid, SceneCosmos, SceneFluid },
        { SceneLiquid, SceneOrganic, SceneGeometry, SceneParticles, SceneCosmos, SceneLattice, SceneFluid, SceneTunnel },
        { SceneTunnel, SceneGeometry, SceneParticles },
        { SceneTunnel, SceneParticles, SceneGeometry, SceneKaleido, SceneLiquid, SceneRigEcho, SceneGlitch, SceneCosmos,
          SceneOrganic },
        { SceneGeometry, SceneLattice, SceneRigEcho, SceneTunnel, SceneLiquid, SceneOrganic },
        { SceneFluid, SceneCosmos, SceneOrganic, SceneFractal, SceneVoid } };
    return families[qBound(0, group, int(WorldGroupCount) - 1)];
}

/** Energy band a part of a song usually has. */
static int groupBand(int group)
{
    static const int bands[WorldGroupCount] = { 0, 2, 3, 4, 3, 1 };
    return bands[qBound(0, group, int(WorldGroupCount) - 1)];
}

/** Looks with a world of their own (22), -1 = the world of the part. */
static int ownFamily(int look)
{
    switch (look)
    {
    case LookTechnoTunnel: return SceneRigEcho;
    case LookRetroDisco: return SceneLattice;
    case LookCountdown: return SceneTypo;
    case LookEntrance: return SceneTypo;
    case LookCelebration: return SceneParticles;
    case LookCake: return SceneParticles;
    case LookFirstDance: return SceneOrganic;
    case LookSpeech: return SceneVoid;
    default: return -1;
    }
}

/** Short interruptions: the world behind them stays. */
static bool interrupts(int look)
{
    return look == LookPredropSuck || look == LookCutBlack || look == LookStrobeStorm || look == LookPaused
            || look == LookStopped || look == LookHouseLights || look == LookPunt || look == LookLightning;
}

int VisualDirector::worldOfLook(int look)
{
    switch (look)
    {
    case LookIdle:
    case LookStopped:
    case LookHouseLights:
    case LookPunt:
    case LookSpeech:
        return WorldIdle;
    case LookBuild:
    case LookPredropSuck:
        return WorldBuild;
    case LookDrop:
    case LookChorus:
    case LookCelebration:
    case LookStrobeStorm:
    case LookSingalong:
        return WorldPeak;
    case LookGroove:
    case LookSolo:
    case LookTechnoTunnel:
    case LookRetroDisco:
        return WorldGroove;
    case LookBreakdown:
    case LookBridge:
    case LookFirstDance:
    case LookLightning:
        return WorldBreak;
    default:
        return WorldMain;
    }
}

/*****************************************************************************
 * VisualDirector
 *****************************************************************************/

VisualDirector::VisualDirector()
    : m_blackout(false), m_cameraHold(false), m_safeMode(false), m_follow(-1), m_master(-1.0), m_sceneLock(-1)
{
    reset();
}

/** Like the controls of the lights: a bare trigger means "on". */
static bool switchedOn(const QJsonValue &v)
{
    if (v.isBool())
        return v.toBool();
    if (v.isDouble())
        return v.toDouble() != 0.0;
    if (v.isString())
        return QStringList{ "true", "on", "1", "yes" }.contains(v.toString().trimmed().toLower());
    return v.isNull() || v.isUndefined();
}

bool VisualDirector::applyControl(const QString &name, const QJsonValue &value)
{
    const QString action = name.trimmed().toLower();
    if (action == "screens_blackout")
        m_blackout = switchedOn(value);
    else if (action == "follow_light_blackout")
        m_follow = switchedOn(value) ? 1 : 0;
    else if (action == "visual_safe_mode")
        m_safeMode = switchedOn(value);
    else if (action == "camera_hold")
        m_cameraHold = switchedOn(value);
    else if (action == "visual_master")
        m_master = value.isDouble() ? clamp01(value.toDouble()) : m_master;
    else if (action == "scene_lock")
    {
        const int family = sceneFamilyFromName(value.toString());
        if (family < 0 && value.toString().isEmpty() == false && value.toString().toUpper() != "NONE")
            return true;        // a world nobody knows changes nothing
        m_newWorld = m_newWorld || family != m_sceneLock;
        m_sceneLock = family;
    }
    else if (action == "next_variation")
        m_forcedVariations++;
    else if (action == "auto")
    {
        if (switchedOn(value))
        {
            m_newWorld = m_newWorld || m_sceneLock >= 0;
            m_sceneLock = -1;
            m_cameraHold = false;
        }
    }
    else
        return false;
    return true;
}

void VisualDirector::dropAdjustments()
{
    m_follow = -1;
    m_master = -1.0;
}

void VisualDirector::reset()
{
    m_hasPending = false;
    m_plan = VisualPlan();
    m_clock.reset();
    m_trackId.clear();
    m_seed = 0x9e3779b9u;
    m_group = -1;
    m_look = -1;
    m_steady = LookIdle;
    m_voiceSinceBeat = -1e9;
    m_output = -1;
    m_pattern.clear();
    m_occurrence = 0;
    m_worlds.clear();
    m_recentPeaks.clear();
    m_peakFamily = -1;
    m_announcedBeat = -1e9;
    m_announcedFlash = false;
    m_lastHitBeat = -1e9;
    m_lastVariationBar = 0;
    m_forcedVariations = 0;
    m_newWorld = false;
    m_room = 0.0;
}

void VisualDirector::setSettings(const VisualSettings &settings)
{
    m_pending = settings;
    m_hasPending = true;
    // facts about the outputs are no matter of taste
    m_settings.screenLatencyMs = settings.screenLatencyMs;
}

bool VisualDirector::isRed(const LightColor &c)
{
    return c.isWhite() == false && c.sat > 0.7 && (c.hue <= 20.0 || c.hue >= 340.0);
}

void VisualDirector::onTrack(const VisualSnapshot &v)
{
    if (m_peakFamily >= 0)
    {
        m_recentPeaks.prepend(m_peakFamily);
        while (m_recentPeaks.size() > 2)
            m_recentPeaks.removeLast();
    }
    m_trackId = v.state.trackId;
    // the same song looks the same every time, unless variety is wanted
    m_seed = hashMix(hashString(m_trackId.isEmpty() ? QStringLiteral("live") : m_trackId), 0x76697375u);
    if (v.state.tier < T2 || v.variety)
        m_seed = hashMix(m_seed, quint32(v.nowMs() & 0xffffffff));
    m_worlds.clear();
    m_peakFamily = -1;
    m_group = -1;
    m_announcedBeat = m_lastHitBeat = -1e9;
}

/** The lamps take a break for a few sung words; the picture only follows when
 *  that lasts, or it would flip all the time. */
int VisualDirector::steadyLook(const VisualSnapshot &v)
{
    const int look = v.plan.look;
    if (look != LookSingalong && look != LookVocalFocus)
    {
        m_voiceSinceBeat = -1e9;
        return look;
    }
    if (m_voiceSinceBeat < -1e8 || v.state.beat < m_voiceSinceBeat)
        m_voiceSinceBeat = v.state.beat;
    return v.state.beat - m_voiceSinceBeat >= 2 * qMax(1, v.state.beatsPerBar) ? look : lookForSection(v.state.section);
}

/** What the audience surfaces show at all (15, 22, 25.3). */
int VisualDirector::chooseOutput(const VisualSnapshot &v) const
{
    if (v.output == false || v.plan.focusTest.on || v.plan.headTest || m_blackout)
        return OutBlack;
    if (v.show == false)
        return m_settings.idleWithoutShow ? OutIdle : OutBlack;
    if (v.plan.houseLights)
        return OutIdle;
    if (v.plan.blackout && followsBlackout())
        return OutBlack;
    if (v.plan.punt)
        return OutPunt;
    switch (v.plan.look)
    {
    case LookPunt: return OutPunt;
    case LookIdle: return OutIdle;
    case LookHouseLights: return OutIdle;
    case LookStopped: return m_settings.stoppedIdleCard ? OutIdle : OutBlack;
    case LookPredropSuck:
    case LookCutBlack: return OutBlack;
    default: return OutShow;
    }
}

int VisualDirector::chooseCoupling(const VisualSnapshot &v) const
{
    // one of the two rests while the other one has its moment
    if (v.djSpot || v.strobeHeld || v.blinderHeld)
        return CoupleCounterpoint;
    switch (m_steady)
    {
    case LookStrobeStorm:
    case LookLightning:
    case LookSpeech:
        return CoupleCounterpoint;
    case LookCountdown:
    case LookEntrance:
    case LookSingalong:
    case LookVocalFocus:
        return CoupleSpotlight;
    case LookVerse:
    case LookGroove:
    case LookSolo:
    case LookTechnoTunnel:
    case LookRetroDisco:
        return CoupleComplement;
    case LookDrop:
        // the hit together, then each with its own rhythm
        return v.state.beat - m_lastHitBeat < 2.0 ? CoupleUnison : CoupleComplement;
    default:
        return v.plan.djMoment == DjCrown || v.plan.djMoment == DjButton ? CoupleComplement : CoupleUnison;
    }
}

SceneCard VisualDirector::world(const VisualSnapshot &v, int group, int section, const QString &pattern)
{
    const QString part = QStringLiteral("part:%1:%2").arg(group).arg(group == WorldPeak ? section : 0);
    const QString key = pattern.isEmpty() ? part : QStringLiteral("pattern:%1:%2").arg(group).arg(pattern);
    if (m_worlds.contains(key))
        return m_worlds.value(key);

    SceneCard card;
    if (m_worlds.contains(part))
    {
        // same world, but other music: another variant of it
        card = m_worlds.value(part);
        card.variant = (card.variant + 1) % kVariants;
        card.seed = hashMix(m_seed, hashString(key));
    }
    else
    {
        const VisualGenre &genre = visualGenre(visualGenreFor(v.genre, v.genreConfidence, v.plan.style));
        const int band = groupBand(group);
        auto usable = [this, band](int f)
        {
            // words need lyrics or a message: they get their scene from the text
            return f != SceneTypo && f != SceneSpectrum && (m_settings.families & sceneBit(f))
                    && band >= kRanges[f].from && band <= kRanges[f].to;
        };
        QVector<int> cand;
        for (int f : genre.families)
            if (groupFamilies(group).contains(f) && usable(f))
                cand << f;
        if (cand.isEmpty())
        {
            for (int f : groupFamilies(group))
                if (usable(f))
                    cand << f;
        }
        if (cand.isEmpty())
            cand << SceneVoid;
        if (group == WorldPeak)
        {
            // no two songs in a row with the same big world, no two peaks of a song either
            for (int used : m_recentPeaks + QList<int>{ m_peakFamily })
                if (cand.size() > 1)
                    cand.removeAll(used);
        }
        const quint32 pick = hashMix(m_seed, hashString(part));
        card.family = cand.at(int(pick % quint32(cand.size())));
        card.variant = int((pick >> 8) % quint32(kVariants));
        card.seed = hashMix(pick, 0x5ce4eu);
        m_worlds.insert(part, card);
        if (group == WorldPeak && m_peakFamily < 0)
            m_peakFamily = card.family;
    }
    m_worlds.insert(key, card);
    return card;
}

/** Everything about a world that follows the music: density, camera, speed. */
void VisualDirector::dress(const VisualSnapshot &v, int look, SceneCard &c) const
{
    const ShowPlan &p = v.plan;
    const MusicalState &s = v.state;
    const VisualGenre &genre = visualGenre(visualGenreFor(v.genre, v.genreConfidence, p.style));
    const double esc = 0.1 * (p.escalation - 1), bpb = qMax(1, s.beatsPerBar);
    const quint32 pick = hashMix(c.seed, quint32(look));
    auto either = [pick](int a, int b) { return pick % 2 == 0 ? a : b; };

    double beatDepth = 0.0;
    switch (look)
    {
    case LookIntro:
    {
        // the world opens phrase by phrase, like the lamps
        const double phrase = qMax(0.0, s.beat - s.sectionStartBeat) / (bpb * qMax(1, s.phraseLen));
        c.density = 0.15 + 0.12 * qMin(3.0, std::floor(phrase));
        c.camera = either(CamDrift, CamDolly);
        c.cameraBeats = 4 * bpb;
        beatDepth = 0.1;
        break;
    }
    case LookVerse:
        c.density = 0.45 + esc;
        c.camera = either(CamDolly, CamOrbit);
        c.cameraBeats = 2 * bpb;
        beatDepth = 0.2;
        break;
    case LookPreChorus:
        c.density = 0.45 + 0.25 * qMax(0.0, s.sectionProgress);
        c.camera = either(CamPushIn, CamCrane);
        c.cameraBeats = 2 * bpb;
        beatDepth = 0.2 + 0.1 * qMax(0.0, s.sectionProgress);
        break;
    case LookBuild:
    case LookPredropSuck:
        c.density = 0.4 + 0.5 * qMax(0.0, s.buildProgress);
        c.camera = CamDolly;
        // one segment per bar at first, one per beat in the end
        c.cameraBeats = qMax(1.0, bpb * std::pow(1.0 / bpb, qMax(0.0, s.buildProgress)));
        beatDepth = 0.3;
        break;
    case LookDrop:
    case LookCelebration:
        c.density = 0.8 + esc;
        c.camera = either(CamDolly, CamOrbit);
        c.cameraBeats = 1;
        beatDepth = 0.5;
        break;
    case LookChorus:
    case LookSingalong:
        c.density = 0.65 + esc;
        c.camera = either(CamOrbit, CamCrane);
        c.cameraBeats = 4 * bpb;
        beatDepth = 0.3;
        break;
    case LookBreakdown:
    case LookBridge:
    case LookFirstDance:
        c.density = 0.3;
        c.camera = look == LookBridge ? CamOrbit : CamPullBack;
        c.cameraBeats = 8 * bpb;
        break;
    case LookOutro:
    {
        const double phrase = qMax(0.0, s.beat - s.sectionStartBeat) / (bpb * qMax(1, s.phraseLen));
        c.density = qMax(0.15, 0.5 - 0.12 * std::floor(phrase));
        c.camera = CamPullBack;
        c.cameraBeats = 4 * bpb;
        beatDepth = 0.1;
        break;
    }
    case LookIdle:
    case LookSpeech:
    case LookHouseLights:
    case LookStopped:
        c.density = 0.15;
        c.camera = CamDrift;
        c.cameraBeats = 16 * bpb;
        break;
    default:
        c.density = 0.6 + esc;
        c.camera = either(CamDolly, CamOrbit);
        c.cameraBeats = 2 * bpb;
        beatDepth = 0.25;
        break;
    }
    if (m_cameraHold || v.freeze)
        c.camera = CamStatic;
    // calm bands keep a calm camera (9)
    if (p.energyBand == 0)
        c.camera = c.camera == CamStatic ? CamStatic : CamDrift;
    else if (p.energyBand == 1 && c.camera != CamPullBack && c.camera != CamOrbit)
        c.camera = CamDrift;

    c.density = clamp01(c.density * (1.25 - 0.5 * v.controls[CtlDarkness]));
    c.speed = genre.cameraSpeed / speedStep(v.controls[CtlSpeed]);
    c.beatDepth = p.beatCoupled ? qMin(0.6, 2.0 * v.controls[CtlPulse] * beatDepth) : 0.0;
    c.complexity = clamp01(0.3 + 0.1 * p.energyBand);
    c.symmetry = hashUnit(c.seed ^ 0x51u);
    c.glow = clamp01(0.2 + 0.12 * p.energyBand);
}

void VisualDirector::updateScene(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    const int look = m_steady;
    VisualPlan &p = m_plan;
    if (v.holdLook && m_group >= 0)
        return;

    const int group = worldOfLook(look);
    const bool cut = p.jumped;
    if (interrupts(look) == false || m_group < 0)
    {
        const bool part = group != m_group || s.sectionChanged || cut || m_newWorld
                || (ownFamily(look) != ownFamily(m_look) && interrupts(m_look) == false);
        if (part)
        {
            const SceneCard before = p.scene;
            SceneCard card = world(v, group, s.section, s.patterns[PatOverall].id);
            const int own = ownFamily(look);
            if (own >= 0 && (m_settings.families & sceneBit(own)))
            {
                card.family = own;
                card.seed = hashMix(m_seed, quint32(1000 + look));
            }
            if (m_sceneLock >= 0)
                card.family = m_sceneLock;
            const bool first = m_group < 0;
            m_newWorld = false;
            m_lastVariationBar = s.barIndex;
            p.sceneChanged = first || card.sameWorld(before) == false;
            p.scene.family = card.family;
            p.scene.variant = card.variant;
            p.scene.seed = card.seed;

            // calm changes flow, peaks are cut (7.5)
            const double rate = visualGenre(visualGenreFor(v.genre, v.genreConfidence, v.plan.style)).cutRate;
            const int bpb = qMax(1, s.beatsPerBar);
            if (cut || first)
            {
                p.transition = TransitionCut;
                p.transitionBeats = 0;
            }
            else if (group == WorldPeak && rate > 0.2)
            {
                p.transition = v.layoutLevel >= LayoutL1 && m_output != OutBlack ? TransitionWipeField : TransitionCut;
                p.transitionBeats = p.transition == TransitionWipeField ? 0.5 : 0.0;
            }
            else if (card.family == before.family)
            {
                p.transition = TransitionMorph;
                p.transitionBeats = bpb;
            }
            else
            {
                p.transition = TransitionDissolve;
                p.transitionBeats = group == WorldBreak || group == WorldIdle || rate <= 0.2 ? 2 * bpb : bpb;
            }
            m_group = group;
        }
        else
        {
            vary(v);
        }
        m_look = look;
    }
    dress(v, m_look >= 0 ? m_look : look, p.scene);
}

double VisualDirector::variationBars(const VisualSnapshot &v) const
{
    double bars = 16.0;
    switch (m_group)
    {
    case WorldIdle:
    case WorldBuild: return 0.0;        // a build changes all the time as it is
    case WorldPeak: bars = v.state.section == SecDrop ? 8.0 : 16.0; break;
    default: break;
    }
    // the slider of the lamps counts for the screens as well
    bars *= std::pow(2.0, 2.0 * (0.5 - v.controls[CtlPatternVariance]));
    bars *= blendedGenreProfile(v.genre, v.genreConfidence, v.state.metal).cadence;
    if (v.plan.escalation >= 2)
        bars *= 0.7;
    return qBound(4.0, bars, 64.0);
}

void VisualDirector::vary(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    if (s.isDownbeat == false || p.running == false)
        return;
    const double bars = variationBars(v);
    const bool ending = s.planned && s.barsToBoundary >= 0.0 && s.barsToBoundary < 2.0;
    const bool due = bars > 0.0 && ending == false && s.barIndex - m_lastVariationBar >= int(std::lround(bars));
    if (due == false && m_forcedVariations == 0)
        return;
    m_forcedVariations = qMax(0, m_forcedVariations - 1);
    m_lastVariationBar = s.barIndex;
    p.scene.variant = (p.scene.variant + 1) % kVariants;
    p.scene.seed = hashMix(p.scene.seed, quint32(p.scene.variant + 1));
    p.sceneChanged = true;
    p.transition = TransitionMorph;
    p.transitionBeats = qMax(1, s.beatsPerBar);
}

/** The world of the next part, so that it is ready in time. */
void VisualDirector::updateNext(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    p.hasNext = false;
    p.nextInBeats = -1.0;
    if (s.planned == false || s.nextSection == SecUnknown || s.barsToBoundary < 0.0
            || s.barsToBoundary > m_settings.scenePrepareBars || v.holdLook)
        return;
    const int look = lookForSection(s.nextSection), group = worldOfLook(look);
    p.nextInBeats = s.barsToBoundary * qMax(1, s.beatsPerBar);
    const PatternSpan *span = s.analysis.patternAt(PatOverall, s.positionSec + p.nextInBeats * s.beatSec + 0.1);
    p.next = world(v, group, s.nextSection, span != NULL ? span->id : QString());
    if (m_sceneLock >= 0)
        p.next.family = m_sceneLock;
    dress(v, look, p.next);
    p.hasNext = true;
}

/** Colours and brightness (7.6, 7.7). */
void VisualDirector::updateLight(const VisualSnapshot &v)
{
    const ShowPlan &l = v.plan;
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    const VisualVenue venue = visualVenue(v.venue);

    p.palette = l.palette;
    p.rainbowStep = l.rainbowStep;
    p.warm = clamp01(l.bulbs);
    p.strictComfort = venue.strictComfort || p.safeMode;
    p.flashCapHz = l.flashCapHz;
    p.tension = l.tension;
    p.underwater = l.underwater;
    p.stutterBeats = l.stutter ? l.stutterBeats : 0.0;
    p.buildProgress = l.look == LookBuild ? clamp01(s.buildProgress) : -1.0;
    p.pulse = v.controls[CtlPulse];
    p.darkness = v.controls[CtlDarkness];
    p.energyBand = qBound(0, l.energyBand, 5);

    const int group = worldOfLook(l.look);
    p.mainMix = group == WorldPeak ? 1.0
              : l.look == LookPreChorus ? 0.6 * qMax(0.0, s.sectionProgress)
              : l.look == LookBuild ? qMax(0.0, s.buildProgress) : 0.0;

    // the image rests while the lights, the DJ or a speaker have their moment
    int band = p.energyBand;
    if (p.output != OutShow)
        band = 0;
    else if (p.coupling == CoupleCounterpoint || l.look == LookPaused)
        band = qMin(band, 1);
    double cap = m_settings.aplCaps[band], peak = m_settings.aplPeakCaps[band];
    if (l.djMoment == DjGather)
    {
        cap = qMin(cap, m_settings.aplCaps[2]);
        peak = qMin(peak, m_settings.aplPeakCaps[2]);
    }

    double factor = venue.aplFactor * qMin(1.0, 1.3 - 0.6 * v.controls[CtlDarkness]);
    // in a dark room the screens must not become the room light
    const double target = v.lights == 0 ? 1.0 : smooth01((v.lightLevel() - 0.1) / 0.2);
    m_room += (target - m_room) * clamp01(s.dt / 1.0);
    if (band <= 2)
        factor *= 0.5 + 0.5 * m_room;
    if (p.safeMode)
        factor *= 0.7;
    if (l.djMoment == DjCrown || l.djMoment == DjButton)
        factor *= 0.7;

    p.level = master() * clamp01(l.grandMaster);
    // a breath before the chorus
    if (l.look == LookPreChorus && s.planned && s.beatsToNextHit >= 0.0 && s.beatsToNextHit < 0.5)
        p.level *= 0.7;
    p.aplCap = clamp01(cap * factor * p.level);
    p.aplPeak = p.safeMode ? p.aplCap : clamp01(peak * factor * p.level);
}

/** A place in the list of flashes: only together with the lights. */
bool VisualDirector::flash(const VisualSnapshot &v, FlashLedger &ledger, qint64 whenMs, bool planned) const
{
    if (v.lightsOn == false || m_plan.safeMode || m_plan.flashCapHz < 1.0)
        return false;
    return ledger.addScreens(whenMs, v.state.nowMs, isRed(v.plan.palette.p2), m_plan.flashCapHz, planned);
}

void VisualDirector::updateAccents(const VisualSnapshot &v, FlashLedger &ledger)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    p.accents.clear();
    const bool visible = v.output && v.show && v.plan.houseLights == false && v.plan.focusTest.on == false
            && (v.plan.blackout == false || followsBlackout() == false) && m_blackout == false;
    if (visible == false || p.running == false)
        return;

    // a screen needs time: announce a planned hit shortly before it happens
    const double msToHit = s.beatsToNextHit * s.beatSec * 1000.0;
    if (s.planned && s.beatsToNextHit > 0.0 && msToHit <= m_settings.screenLatencyMs + 80.0
            && s.beat + s.beatsToNextHit > m_announcedBeat + 1.0)
    {
        m_announcedBeat = s.beat + s.beatsToNextHit;
        int role = DropMain;
        s.song.powerAt(s.positionSec + msToHit / 1000.0 + 0.05, &role);
        if (role != DropFake)
        {
            VisualAccent a;
            a.hook = HookHit;
            a.beat = m_announcedBeat;
            a.ms = s.nowMs + qint64(std::lround(msToHit));
            a.opens = true;
            a.name = s.nextHitType == EvChorusHit ? QStringLiteral("CHORUS_HIT") : QStringLiteral("DROP_HIT");
            a.strength = s.nextHitType == EvChorusHit ? 0.7 : 1.0;
            a.beats = s.nextHitType == EvChorusHit ? 2.0 : 1.0;
            a.envelope = s.nextHitType == EvChorusHit ? EnvAfterglow : EnvPunch;
            // only out of the dark moment before a drop the lamps are sure to
            // flash; otherwise the screen waits until they really do
            const bool sure = v.lights > 0 && v.plan.look == LookPredropSuck;
            a.flash = flash(v, ledger, a.ms, sure);
            m_announcedFlash = a.flash;
            p.accents << a;
            m_lastHitBeat = m_announcedBeat;
        }
    }

    // what the lights do in this very frame
    for (const Accent &light : v.plan.accents)
    {
        const bool drop = light.name.startsWith(QLatin1String("DROP_HIT")), chorus = light.name == QLatin1String("CHORUS_HIT");
        const bool impact = light.name == QLatin1String("IMPACT"), tease = light.name == QLatin1String("TEASE");
        const bool soft = light.name == QLatin1String("EQ_LOW_BACK") || light.name == QLatin1String("LOOP_EXIT")
                || light.name == QLatin1String("PHRASE");
        if (drop == false && chorus == false && impact == false && tease == false && soft == false)
            continue;
        const bool onItsWay = (drop || chorus) && qAbs(s.beat - m_announcedBeat) < 1.0;
        if (onItsWay && m_announcedFlash)
            continue;
        VisualAccent a;
        a.beat = s.beat;
        a.ms = s.nowMs;
        a.strength = light.strength;
        a.beats = qMax(0.5, light.durationBeats);
        a.envelope = light.envelope;
        if (onItsWay)
        {
            // the hit is there already, now the lamps have flashed as well
            m_announcedFlash = flash(v, ledger, s.nowMs, false);
            if (m_announcedFlash == false)
                continue;
            a.hook = HookPulse;
            a.flash = true;
            a.name = QStringLiteral("FLASH");
            p.accents << a;
            continue;
        }
        const bool fake = drop && s.dropRole == DropFake && isPeakSection(s.section) && s.planned;
        if (tease || soft || fake)
        {
            // a small sign, never a jump in brightness
            a.hook = HookPulse;
            a.strength = tease || fake ? 0.5 : 0.3;
            a.name = fake ? QStringLiteral("TEASE") : light.name;
        }
        else
        {
            a.hook = HookHit;
            a.name = drop ? QStringLiteral("DROP_HIT") : light.name;
            a.flash = flash(v, ledger, s.nowMs, false);
            if (drop || chorus)
            {
                a.opens = true;
                m_lastHitBeat = s.beat;
            }
        }
        p.accents << a;
    }
}

const VisualPlan &VisualDirector::update(const VisualSnapshot &v, FlashLedger &ledger)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    if (m_hasPending && (s.playing == false || s.isPhraseStart || v.show == false || m_group < 0))
    {
        if (m_settings.families != m_pending.families)
        {
            m_worlds.clear();
            m_newWorld = true;
        }
        m_settings = m_pending;
        m_hasPending = false;
    }
    ledger.setSequenceLimit(int(m_settings.flashSequenceSec * 1000.0));

    p.serial = v.serial;
    p.nowMs = s.nowMs;
    p.beat = s.beat;
    p.bpm = s.bpm;
    p.feelBpm = s.feelBpm;
    p.beatsPerBar = qMax(1, s.beatsPerBar);
    p.running = s.playing && v.plan.beatCoupled;
    p.sceneChanged = false;
    p.safeMode = v.plan.safeMode || safeMode();

    const bool newTrack = v.show && s.trackId.isEmpty() == false && s.trackId != m_trackId;
    p.jumped = m_clock.sync(s.beat, s.bpm, p.running, s.trackChanged || newTrack, s.nowMs, m_settings.clockCorrectionMs);
    if (newTrack)
        onTrack(v);

    m_steady = steadyLook(v);
    const int output = chooseOutput(v);
    if (output != m_output)
    {
        const double barSec = p.beatsPerBar * qBound(0.2, s.beatSec, 2.0);
        const bool atOnce = output == OutBlack && v.output && (m_blackout || v.plan.blackout || v.plan.look == LookPredropSuck
                                                               || v.plan.look == LookCutBlack);
        const bool back = output == OutShow && m_output == OutBlack && isPeakSection(s.section);
        p.fadeSec = atOnce || back || m_output < 0 ? 0.0 : (output == OutBlack ? 0.8 : barSec);
        if (output == OutPunt)
            p.fadeSec = 0.5;
    }
    p.output = output;
    p.coupling = chooseCoupling(v);

    updateScene(v);
    updateNext(v);
    updateAccents(v, ledger);
    updateLight(v);

    if (output != m_output && output == OutShow && m_output == OutBlack && p.fadeSec <= 0.0)
    {
        // out of the dark with the lights, or gently without them
        bool lit = qAbs(s.beat - m_announcedBeat) < 1.0;
        for (const VisualAccent &a : p.accents)
            lit = lit || a.flash;
        if (lit == false)
            p.fadeSec = qBound(0.2, s.beatSec, 1.0);
    }
    m_output = output;

    p.timeScale = v.plan.look == LookPaused || v.plan.look == LookStopped ? 0.0
                : (v.freeze ? 0.25 : 1.0) * (1.0 - clamp01(v.plan.brake)) * (1.0 - 0.4 * clamp01(v.plan.underwater));

    p.label = p.output == OutShow ? QStringLiteral("%1 %2").arg(sceneFamilyName(p.scene.family)).arg(QChar('A' + p.scene.variant))
                                  : visualOutputName(p.output);
    return p;
}

} // namespace MusicMode
