/*
  Q Light Controller Plus
  mmvisual.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmvisual.h"

#include <QJsonArray>
#include <cmath>

namespace MusicMode
{

/*****************************************************************************
 * Names
 *****************************************************************************/

template <int N> static QString nameOf(const char *const (&names)[N], int i)
{
    return i >= 0 && i < N ? QString::fromLatin1(names[i]) : QString();
}

static const char *const kFamilyNames[SceneFamilyCount] = {
    "VOID", "TUNNEL", "GEOMETRY", "LATTICE", "PARTICLES", "FLUID", "COSMOS", "KALEIDO",
    "FRACTAL", "LIQUID", "ORGANIC", "GLITCH", "SPECTRUM", "RIG_ECHO", "TYPO_SCENE" };
static const char *const kHookNames[AccentHookCount] = { "PULSE", "HIT", "SHOCKWAVE", "SPARKLE", "FREEZE" };
static const char *const kCameraNames[CameraModeCount] = {
    "STATIC", "DRIFT", "DOLLY", "ORBIT", "CRANE", "PUSH_IN", "PULL_BACK" };
static const char *const kTransitionNames[VisualTransitionCount] = {
    "CUT", "DISSOLVE", "BLACK_DIP", "FLASH_CUT", "WIPE_FIELD", "ZOOM_THROUGH", "MORPH", "GLITCH_CUT" };
static const char *const kCouplingNames[CouplingModeCount] = { "UNISON", "COMPLEMENT", "COUNTERPOINT", "SPOTLIGHT" };
static const char *const kOutputNames[4] = { "BLACK", "IDLE", "SHOW", "PUNT" };

QString sceneFamilyName(int family) { return nameOf(kFamilyNames, family); }
QString accentHookName(int hook) { return nameOf(kHookNames, hook); }
QString cameraModeName(int mode) { return nameOf(kCameraNames, mode); }
QString visualTransitionName(int transition) { return nameOf(kTransitionNames, transition); }
QString couplingModeName(int mode) { return nameOf(kCouplingNames, mode); }
QString visualOutputName(int output) { return nameOf(kOutputNames, output); }

int sceneFamilyFromName(const QString &name)
{
    for (int i = 0; i < SceneFamilyCount; i++)
    {
        if (name.trimmed().compare(QLatin1String(kFamilyNames[i]), Qt::CaseInsensitive) == 0)
            return i;
    }
    return -1;
}

/*****************************************************************************
 * Settings
 *****************************************************************************/

VisualSettings::VisualSettings()
    : aplCaps{ 0.03, 0.08, 0.15, 0.25, 0.35, 0.50 }
    , aplPeakCaps{ 0.05, 0.12, 0.25, 0.40, 0.55, 0.70 }
    , scenePrepareBars(2), clockCorrectionMs(100), flashLuminance(0.10), flashArea(0.25), flashSequenceSec(5)
    , patternAreaStatic(0.40), patternAreaMoving(0.25)
    , yawMax{ 20, 40 }, rollMax{ 5, 10 }, shakeMax{ 0.01, 0.02 }
    , qualityStepDownHeadroom(0.20), qualityStepUpBars(8), frozenFrameBeats(1)
    , stoppedIdleCard(false), idleWithoutShow(true), followLightBlackout(true), safeMode(false), master(1)
    , families((1u << SceneFamilyCount) - 1), screenLatencyMs(0)
{
}

bool VisualSettings::set(const QString &name, const QJsonValue &value)
{
    struct Range { const char *name; double *target; double min, max; };
    const Range ranges[] = {
        { "scene_prepare_ahead", &scenePrepareBars, 1, 8 },
        { "clock_correction_ms", &clockCorrectionMs, 20, 500 },
        { "flash_luminance_threshold", &flashLuminance, 0.05, 0.20 },
        { "flash_area_threshold", &flashArea, 0.10, 0.50 },
        { "flash_sequence_max", &flashSequenceSec, 1, 5 },
        { "pattern_area_static_max", &patternAreaStatic, 0.10, 0.40 },
        { "pattern_area_moving_max", &patternAreaMoving, 0.10, 0.25 },
        { "comfort_yaw_max_strict", &yawMax[0], 5, 90 },
        { "comfort_yaw_max", &yawMax[1], 5, 90 },
        { "comfort_roll_max_strict", &rollMax[0], 0, 30 },
        { "comfort_roll_max", &rollMax[1], 0, 30 },
        { "shake_max_amplitude_strict", &shakeMax[0], 0, 0.05 },
        { "shake_max_amplitude", &shakeMax[1], 0, 0.05 },
        { "quality_step_down_headroom", &qualityStepDownHeadroom, 0.05, 0.50 },
        { "quality_step_up_hold", &qualityStepUpBars, 2, 32 },
        { "frozen_frame_max", &frozenFrameBeats, 0, 2 },
        { "visual_master", &master, 0, 1 } };
    for (const Range &r : ranges)
    {
        if (name == QLatin1String(r.name))
        {
            if (value.isDouble() == false)
                return false;
            *r.target = qBound(r.min, value.toDouble(), r.max);
            return true;
        }
    }
    if (name == "apl_caps" || name == "apl_peak_caps")
    {
        const QJsonArray a = value.toArray();
        if (a.size() != 6)
            return false;
        for (int i = 0; i < 6; i++)
            (name == "apl_caps" ? aplCaps : aplPeakCaps)[i] = clamp01(a.at(i).toDouble());
        return true;
    }
    if (name == "stopped_look" || name == "idle_without_show")
    {
        const QString v = value.toString().toLower();
        if (v != "black" && v != "idle card")
            return false;
        (name == "stopped_look" ? stoppedIdleCard : idleWithoutShow) = v != "black";
        return true;
    }
    if (value.isBool() == false)
        return false;
    if (name == "follow_light_blackout")
        followLightBlackout = value.toBool();
    else if (name == "visual_safe_mode")
        safeMode = value.toBool();
    else
        return false;
    return true;
}

VisualVenue visualVenue(int venue)
{
    static const VisualVenue venues[VenueCount] = {
        { 0.7, 0.6, 0.7, true },        // HOME
        { 0.8, 0.7, 0.7, true },        // EVENT
        { 1.0, 0.8, 1.0, false },       // CLUB
        { 1.0, 1.0, 1.0, false } };     // STAGE
    return venues[qBound(0, venue, int(VenueCount) - 1)];
}

const VisualGenre &visualGenre(int genre)
{
    static const VisualGenre genres[GenreCount] = {
        { { SceneParticles, SceneTunnel, SceneLiquid, SceneOrganic }, 0.8, 0.8 },               // UNIVERSAL
        { { SceneLiquid, SceneParticles, SceneLattice, SceneRigEcho }, 1.0, 0.8 },              // HOUSE
        { { SceneGeometry, SceneTunnel, SceneRigEcho, SceneVoid }, 0.8, 0.5 },                  // TECHNO
        { { SceneCosmos, SceneFluid, SceneTunnel, SceneKaleido }, 0.9, 0.6 },                   // TRANCE
        { { SceneParticles, SceneTunnel, SceneGeometry, SceneKaleido }, 1.2, 1.3 },             // EDM
        { { SceneGlitch, SceneGeometry, SceneParticles }, 0.7, 1.2 },                           // BASS
        { { SceneTunnel, SceneParticles, SceneGlitch }, 1.0, 1.0 },                             // DNB
        { { SceneRigEcho, SceneGeometry, SceneTunnel }, 1.2, 1.2 },                             // HARD
        { { SceneLiquid, SceneGlitch, SceneTypo }, 0.6, 0.8 },                                  // HIPHOP
        { { SceneLiquid, SceneOrganic }, 0.6, 0.5 },                                            // RNB_SOUL
        { { SceneLiquid, SceneParticles, SceneKaleido, SceneTypo }, 1.0, 1.0 },                 // POP
        { { SceneGeometry, SceneFluid, SceneRigEcho }, 0.9, 1.0 },                              // ROCK
        { { SceneOrganic, SceneLiquid, SceneParticles }, 1.0, 0.8 },                            // LATIN_AFRO
        { { SceneTypo, SceneParticles, SceneKaleido }, 1.0, 0.8 },                              // PARTY
        { { SceneOrganic, SceneFluid, SceneCosmos }, 0.3, 0.1 },                                // BALLAD
        { { SceneOrganic, SceneFluid, SceneVoid }, 0.3, 0.0 },                                  // AMBIENT
        { { SceneFluid, SceneCosmos }, 0.4, 0.0 } };                                            // ORCHESTRAL
    return genres[genre >= 0 && genre < GenreCount ? genre : int(GenreUniversal)];
}

int visualGenreFor(int genre, double confidence, int style)
{
    if (genre > GenreUniversal && genre < GenreCount && confidence >= 0.3)
        return genre;
    static const int stand[StyleCount] = { GenreHouse, GenreTechno, GenreTrance, GenreEdm, GenrePop, GenreRock,
                                           GenreHipHop, GenreBallad };
    return style >= 0 && style < StyleCount ? stand[style] : int(GenreUniversal);
}

/*****************************************************************************
 * Snapshot
 *****************************************************************************/

double VisualSnapshot::lightLevel() const
{
    if (fixtures.isEmpty())
        return 0.0;
    double sum = 0.0;
    for (const FixtureOutput &fo : fixtures)
        sum += qMax(fo.intensity, fo.whiteBar);
    return clamp01(sum / fixtures.size());
}

/*****************************************************************************
 * Clock
 *****************************************************************************/

VisualClock::VisualClock()
{
    reset();
}

void VisualClock::reset()
{
    m_valid = m_running = false;
    m_beat = m_error = m_ms = m_last = 0.0;
    m_bpm = 120.0;
    m_correctionMs = 100.0;
}

double VisualClock::raw(double ms) const
{
    const double since = qMax(0.0, ms - m_ms);
    const double beat = m_running ? m_beat + since / 1000.0 * m_bpm / 60.0 : m_beat;
    return beat - m_error * (1.0 - clamp01(since / m_correctionMs));
}

double VisualClock::beatAt(double ms)
{
    m_last = qMax(m_last, raw(ms));
    return m_last;
}

bool VisualClock::sync(double beat, double bpm, bool running, bool jumped, qint64 nowMs, double correctionMs)
{
    const double expected = m_valid ? raw(double(nowMs)) : beat;
    const bool jump = m_valid == false || jumped || qAbs(beat - expected) > 0.5;
    m_error = jump ? 0.0 : beat - expected;
    m_beat = beat;
    m_bpm = bpm > 1.0 ? bpm : 120.0;
    m_running = running;
    m_correctionMs = qMax(1.0, correctionMs);
    m_ms = double(nowMs);
    if (jump)
        m_last = beat;
    m_valid = true;
    return jump;
}

/*****************************************************************************
 * Plan
 *****************************************************************************/

VisualPlan::VisualPlan()
    : serial(0), nowMs(0), beat(0), bpm(120), feelBpm(120), beatsPerBar(4), running(false), jumped(false)
    , output(OutBlack), fadeSec(0), timeScale(1), sceneChanged(false), transition(TransitionCut), transitionBeats(0)
    , hasNext(false), nextInBeats(-1), coupling(CoupleUnison), rainbowStep(0), mainMix(0), warm(0), energyBand(0)
    , aplCap(0.03), aplPeak(0.05), level(1), flashCapHz(3), strictComfort(false), safeMode(false), tension(0)
    , underwater(0), stutterBeats(0), buildProgress(-1), pulse(0.5), darkness(0.5)
{
}

static double rounded(double v)
{
    return std::round(v * 1000.0) / 1000.0;
}

static QJsonObject sceneJson(const SceneCard &c)
{
    QJsonObject o;
    o.insert("family", sceneFamilyName(c.family));
    o.insert("variant", c.variant);
    o.insert("seed", double(c.seed));
    o.insert("speed", rounded(c.speed));
    o.insert("density", rounded(c.density));
    o.insert("camera", cameraModeName(c.camera));
    o.insert("cameraBeats", rounded(c.cameraBeats));
    return o;
}

QJsonObject VisualPlan::toJson() const
{
    QJsonObject o;
    o.insert("ms", double(nowMs));
    o.insert("beat", rounded(beat));
    o.insert("output", visualOutputName(output));
    o.insert("scene", sceneJson(scene));
    o.insert("changed", sceneChanged);
    if (sceneChanged)
    {
        o.insert("transition", visualTransitionName(transition));
        o.insert("transitionBeats", transitionBeats);
    }
    if (hasNext)
    {
        o.insert("next", sceneJson(next));
        o.insert("nextInBeats", rounded(nextInBeats));
    }
    o.insert("coupling", couplingModeName(coupling));
    o.insert("palette", palette.id);
    o.insert("band", energyBand);
    o.insert("aplCap", rounded(aplCap));
    o.insert("aplPeak", rounded(aplPeak));
    o.insert("level", rounded(level));
    o.insert("label", label);
    QJsonArray list;
    for (const VisualAccent &a : accents)
    {
        QJsonObject e;
        e.insert("hook", accentHookName(a.hook));
        e.insert("beat", rounded(a.beat));
        e.insert("strength", rounded(a.strength));
        e.insert("flash", a.flash);
        e.insert("name", a.name);
        list << e;
    }
    if (list.isEmpty() == false)
        o.insert("accents", list);
    return o;
}

} // namespace MusicMode
