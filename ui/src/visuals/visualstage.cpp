/*
  Q Light Controller Plus
  visualstage.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualstage.h"

#include <cmath>

using namespace MusicMode;

/** How long after its moment a granted flash may still get brighter. */
static const double kFlashMs = 100.0;
static const int kSlots[5] = { SlotP1, SlotP2, SlotP3, SlotAcc, SlotFloor };

VisualStage::VisualStage()
    : m_hasPlan(false), m_target(OutBlack), m_from{ 1, 0, 0, 0 }, m_now{ 1, 0, 0, 0 }, m_fadeStart(0), m_fadeMs(0)
    , m_openUntil(-1), m_seed(0), m_seedBefore(0), m_seedStart(0), m_seedMs(0), m_hasSeed(false), m_colourMs(0), m_colourLength(0), m_ms(-1), m_sceneSec(0), m_timeScale(1), m_density(0.2)
    , m_mainMix(0)
{
}

static double toLinear(double v)
{
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

QVector3D VisualStage::linear(const LightColor &colour)
{
    // no lamp for ultraviolet here: a deep violet stands for it (4)
    const QColor c = colour.uv ? QColor::fromHsvF(0.75f, 1.0f, 0.55f) : colour.toRgb();
    return QVector3D(float(toLinear(c.redF())), float(toLinear(c.greenF())), float(toLinear(c.blueF())));
}

static bool sameColour(const LightColor &a, const LightColor &b)
{
    return qAbs(hueDelta(a.hue, b.hue)) < 0.5 && qAbs(a.sat - b.sat) < 0.01 && a.uv == b.uv && a.cct == b.cct;
}

void VisualStage::turnInto(quint32 seed, double ms, double lengthMs)
{
    if (m_hasSeed && seed == m_seed)
        return;
    m_seedBefore = m_hasSeed ? m_seed : seed;
    m_seed = seed;
    m_seedStart = ms;
    // nobody sees a change in the dark
    m_seedMs = m_now[OutShow] > 0.0 ? lengthMs : 0.0;
    m_hasSeed = true;
}

void VisualStage::take(const VisualPlan &plan)
{
    const bool first = m_hasPlan == false;
    m_plan = plan;
    m_hasPlan = true;
    m_clock.sync(plan.beat, plan.bpm, plan.running, plan.jumped, plan.nowMs);
    m_accents << plan.accents;

    // colours change on the grid, but never as a jump
    bool other = first;
    for (int i = 0; i < 5; i++)
    {
        const LightColor to = plan.palette.isValid() ? plan.palette.slot(kSlots[i], plan.rainbowStep) : LightColor(230, 0.6);
        other = other || sameColour(to, m_colourTo[i]) == false;
        m_colourTo[i] = to;
    }
    if (other)
    {
        for (int i = 0; i < 5; i++)
        {
            m_colourFrom[i] = first ? m_colourTo[i] : m_colours[i];
            m_colours[i] = m_colourFrom[i];
        }
        m_colourMs = double(plan.nowMs);
        m_colourLength = plan.sceneChanged && plan.transition == TransitionCut ? 1.0 : 60000.0 / qMax(40.0, plan.bpm);
    }

    turnInto(plan.scene.seed, double(plan.nowMs), plan.sceneChanged && plan.transition != TransitionCut
             ? plan.transitionBeats * 60000.0 / qMax(40.0, plan.bpm) : 0.0);

    if (plan.output == OutShow)
        m_openUntil = -1.0;
    if (plan.output != m_target && m_openUntil < 0.0)
    {
        m_target = plan.output;
        m_fadeStart = double(plan.nowMs);
        m_fadeMs = 1000.0 * plan.fadeSec;
        for (int i = 0; i < 4; i++)
            m_from[i] = m_now[i];
    }
}

StageFrame VisualStage::frame(double ms)
{
    StageFrame f;
    if (m_hasPlan == false)
        return f;
    const double dt = m_ms < 0.0 ? 0.0 : qBound(0.0, (ms - m_ms) / 1000.0, 0.25);
    m_ms = qMax(m_ms, ms);
    const double beatMs = 60000.0 / qMax(40.0, m_plan.bpm);

    f.beat = m_clock.beatAt(ms);
    f.beatPulse = m_plan.running ? envelopeValue(EnvPulse, frac(f.beat), beatMs / 1000.0) * m_plan.scene.beatDepth : 0.0;

    // accents: from their own time on, not from the arrival of the plan
    for (int i = m_accents.size() - 1; i >= 0; i--)
    {
        const VisualAccent &a = m_accents.at(i);
        const double since = ms - double(a.ms), beats = since / beatMs;
        if (since < 0.0)
            continue;
        const double length = qMax(a.beats, envelopeLengthBeats(a.envelope, beatMs / 1000.0));
        if (beats > qMax(1.0, length))
        {
            m_accents.removeAt(i);
            continue;
        }
        if (a.opens && since < 500.0 && m_plan.hasNext && m_plan.nowMs < a.ms + 100)
            turnInto(m_plan.next.seed, double(a.ms), 0.0);
        if (a.opens && since < 500.0 && m_target != OutShow && m_openUntil < 0.0 && m_plan.output == OutBlack)
        {
            m_target = OutShow;
            m_fadeStart = double(a.ms);
            m_fadeMs = a.flash ? 0.0 : beatMs;
            m_openUntil = double(a.ms) + 500.0;
            for (int w = 0; w < 4; w++)
                m_from[w] = m_now[w];
        }
        const double strength = a.strength * (a.hook == HookPulse && a.flash == false ? 0.35 : 1.0);
        f.hit = qMax(f.hit, strength * envelopeValue(a.envelope, beats, beatMs / 1000.0));
        if (a.hook == HookHit && beats < 0.5)
            f.shock = qMax(f.shock, beats / 0.5);
        if (a.flash)
        {
            f.flashAllowed = f.flashAllowed || since <= kFlashMs;
            f.peak = f.peak || beats <= 1.0;
        }
    }
    // the plan behind the hit never came: dark again
    if (m_openUntil >= 0.0 && ms > m_openUntil)
    {
        m_openUntil = -1.0;
        m_target = m_plan.output;
        m_fadeStart = ms;
        m_fadeMs = 200.0;
        for (int w = 0; w < 4; w++)
            m_from[w] = m_now[w];
    }

    const double t = m_fadeMs <= 0.0 ? 1.0 : clamp01((ms - m_fadeStart) / m_fadeMs);
    for (int w = 0; w < 4; w++)
        f.weights[w] = m_now[w] = lerp(m_from[w], w == m_target ? 1.0 : 0.0, t);

    m_timeScale += (m_plan.timeScale - m_timeScale) * clamp01(dt / 0.4);
    m_density += (m_plan.scene.density - m_density) * clamp01(dt / 0.5);
    m_mainMix += (m_plan.mainMix - m_mainMix) * clamp01(dt / 0.25);
    m_sceneSec += dt * m_timeScale * m_plan.scene.speed;
    f.sceneSec = m_sceneSec;
    f.wallSec = ms / 1000.0;

    const double mix = m_colourLength <= 0.0 ? 1.0 : clamp01((ms - m_colourMs) / m_colourLength);
    for (int i = 0; i < 5; i++)
        m_colours[i] = LightColor::mix(m_colourFrom[i], m_colourTo[i], mix);
    f.p1 = linear(m_colours[0]);
    f.p2 = linear(m_colours[1]);
    f.p3 = linear(m_colours[2]);
    f.acc = linear(m_colours[3]);
    f.floor = linear(m_colours[4]);
    f.main = linear(LightColor::mix(m_colours[0], m_colours[1], m_mainMix));

    f.warm = m_plan.warm;
    f.density = m_density;
    f.tension = m_plan.tension;
    f.underwater = m_plan.underwater;
    f.level = m_plan.level;
    f.seed = hashUnit(m_seed);
    f.seedBefore = hashUnit(m_seedBefore);
    f.seedMix = m_seedMs <= 0.0 ? 1.0 : smooth01((ms - m_seedStart) / m_seedMs);
    f.aplCap = m_plan.aplCap;
    f.aplPeak = m_plan.aplPeak;
    return f;
}
