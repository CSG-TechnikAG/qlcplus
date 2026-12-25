/*
  Q Light Controller Plus
  mmvisualsafety.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmvisualsafety.h"

#include <algorithm>
#include <cmath>

namespace MusicMode
{

/*****************************************************************************
 * Brightness and flashes
 *****************************************************************************/

/** A change that takes longer than this is a fade, not a flash. */
static const double kFlashWindowMs = 334.0;

double LightGrid::average() const
{
    double sum = 0.0;
    for (float v : luma)
        sum += v;
    return luma.isEmpty() ? 0.0 : sum / luma.size();
}

VisualLimiter::VisualLimiter()
{
    reset();
}

void VisualLimiter::reset()
{
    m_out = LightGrid();
    m_past.clear();
    m_gain = 1.0;
    m_ms = -1.0;
}

double VisualLimiter::rising(const QVector<float> &now, const QVector<float> &low, double threshold) const
{
    int n = 0;
    for (int i = 0; i < now.size(); i++)
        n += now.at(i) - low.at(i) >= threshold ? 1 : 0;
    return now.isEmpty() ? 0.0 : double(n) / now.size();
}

LimiterResult VisualLimiter::update(const LightGrid &picture, double ms, double aplCap, double aplPeak, bool flashAllowed,
                                    bool peak, const VisualSettings &settings)
{
    LimiterResult r;
    if (picture.isValid() == false)
    {
        // nobody knows what this picture looks like: better none
        r.gain = 0.0;
        return r;
    }
    const int cells = picture.luma.size();
    if (m_out.luma.size() != cells)
    {
        // every screen starts dark
        m_out.luma.fill(0.0f, cells);
        m_out.red.fill(0.0f, cells);
        m_past.clear();
        m_past << Past{ ms, m_out };
        m_gain = 1.0;
    }
    const double dt = m_ms < 0.0 ? 0.0 : qBound(0.0, (ms - m_ms) / 1000.0, 0.5);
    m_ms = ms;

    // average brightness: down at once, up again slowly
    const double cap = qMax(0.0, peak ? aplPeak : aplCap);
    const double average = picture.average();
    const double wanted = average > cap ? cap / average : 1.0;
    m_gain = wanted < m_gain || flashAllowed ? wanted : qMin(wanted, m_gain + dt);
    r.gain = m_gain;

    LightGrid now = picture;
    for (int i = 0; i < cells; i++)
    {
        now.luma[i] = float(clamp01(picture.luma.at(i) * m_gain));
        now.red[i] = float(clamp01(picture.red.at(i) * m_gain));
    }

    if (flashAllowed)
    {
        // counted already; the next jump needs a place of its own
        m_past.clear();
    }
    else
    {
        while (m_past.size() > 1 && ms - m_past.first().ms > kFlashWindowMs)
            m_past.removeFirst();
        QVector<float> low = m_out.luma, lowRed = m_out.red;
        for (const Past &p : m_past)
        {
            for (int i = 0; i < cells; i++)
            {
                low[i] = qMin(low.at(i), p.grid.luma.at(i));
                lowRed[i] = qMin(lowRed.at(i), p.grid.red.at(i));
            }
        }
        // The share of the picture that gets brighter as fast as a flash does.
        const double limit = settings.flashLuminance, most = settings.flashArea;
        const double share = qMax(rising(now.luma, low, limit), rising(now.red, lowRed, limit));
        if (share >= 0.8 * most)
        {
            // Only those places are held back, softly and before the limit is reached, so that nothing jumps.
            // Never by mixing in old pictures: that would smear every movement.
            const double cap = 0.97 * limit * (1.0 + 12.0 * qMax(0.0, (most - share) / (0.2 * most)));
            auto held = [cap](double value, double from)
            {
                const double rise = value - from;
                return rise <= 0.0 ? value : from + rise / std::pow(1.0 + std::pow(rise / cap, 4.0), 0.25);
            };
            r.local.fill(1.0f, cells);
            double all = 0.0, left = 0.0;
            for (int i = 0; i < cells; i++)
            {
                double k = 1.0;
                if (now.luma.at(i) > 1e-5f)
                    k = held(now.luma.at(i), low.at(i)) / now.luma.at(i);
                if (now.red.at(i) > 1e-5f)
                    k = qMin(k, held(now.red.at(i), lowRed.at(i)) / now.red.at(i));
                all += now.luma.at(i);
                r.local[i] = float(k);
                now.luma[i] *= float(k);
                now.red[i] *= float(k);
                left += now.luma.at(i);
            }
            r.held = all > 0.0 ? 1.0 - left / all : 0.0;
            r.slowed = share >= most;
        }
    }
    m_out = now;
    r.apl = m_out.average();
    m_past << Past{ ms, m_out };
    return r;
}

/*****************************************************************************
 * Regular patterns
 *****************************************************************************/

PatternGuard guardPattern(const PatternInfo &pattern, const VisualSettings &settings)
{
    PatternGuard g;
    const double limit = pattern.moving ? settings.patternAreaMoving : settings.patternAreaStatic;
    // what counts is a large, strong and orderly pattern
    double load = clamp01(pattern.area) * clamp01(pattern.contrast);
    if (load <= limit)
        return g;
    g.contrast = qMax(0.5, limit / load);
    load *= g.contrast;
    if (load <= limit + 1e-9)
        return g;
    // disorder takes away up to 40 % of the effect
    g.irregular = qMin(1.0, (1.0 - limit / load) / 0.4);
    load *= 1.0 - 0.4 * g.irregular;
    if (load <= limit + 1e-9)
        return g;
    g.area = limit / load;
    return g;
}

/*****************************************************************************
 * Camera
 *****************************************************************************/

static const double kMaxTilt = 15.0;            // degrees
static const double kShakeCooldownBars = 4.0;

ComfortCamera::ComfortCamera()
{
    reset();
}

void ComfortCamera::reset()
{
    m_yaw = m_yawRate = m_roll = m_travel = m_speed = m_shake = 0.0;
    m_turnBars = m_tiltBars = 0.0;
    m_turn = 1;
    m_levelling = false;
    m_speedFrom = m_speedTo = 0.0;
    m_speedSince = 1e9;
    m_shakeBeat = -1e9;
    m_shakeStrength = 0.0;
}

void ComfortCamera::step(double dt, const CameraWish &wish, double beat, double beatSec, int beatsPerBar, bool strict,
                         const VisualSettings &settings)
{
    dt = qBound(0.0, dt, 0.25);
    beatSec = qBound(0.2, beatSec, 2.0);
    const double barSec = beatSec * qMax(1, beatsPerBar), bars = dt / barSec;
    const int limits = strict ? 0 : 1;

    // turns: limited, softly started, and not forever in one direction
    const double maxYaw = settings.yawMax[limits];
    const double target = m_turn * qBound(-maxYaw, wish.yawRate, maxYaw);
    const double change = maxYaw / qMax(0.5, beatSec) * dt;
    const double before = m_yawRate;
    m_yawRate += qBound(-change, target - m_yawRate, change);
    if (qAbs(m_yawRate) > 0.5 && before * m_yawRate > 0.0)
        m_turnBars += bars;
    else
        m_turnBars = 0.0;
    // start early enough to be through zero in time
    if (m_turnBars >= (strict ? 4.0 : 8.0) - qMax(0.5, beatSec) / barSec - bars)
    {
        m_turn = -m_turn;
        m_turnBars = -1e9;      // until the other direction starts
    }
    m_yaw = std::fmod(m_yaw + m_yawRate * dt, 360.0);

    // tilts: slow, never far, and level again within two bars
    const double maxRoll = settings.rollMax[limits] * dt;
    const double back = qAbs(m_roll) / qMax(0.1, settings.rollMax[limits]) / barSec;
    m_tiltBars = qAbs(m_roll) > 0.01 ? m_tiltBars + bars : 0.0;
    if (m_tiltBars + back >= 2.0 - 2.0 * bars)
        m_levelling = true;
    if (qAbs(m_roll) <= 0.01 && qAbs(wish.roll) < 0.01)
        m_levelling = false;
    const double tilt = m_levelling ? 0.0 : qBound(-kMaxTilt, wish.roll, kMaxTilt);
    m_roll += qBound(-maxRoll, tilt - m_roll, maxRoll);

    // flight: the new speed comes over a beat
    if (qAbs(wish.speed - m_speedTo) > 1e-6)
    {
        m_speedFrom = m_speed;
        m_speedTo = wish.speed;
        m_speedSince = 0.0;
    }
    m_speedSince += dt;
    m_speed = lerp(m_speedFrom, m_speedTo, smooth01(m_speedSince / (beatSec * (strict ? 1.0 : 0.5))));
    m_travel += m_speed * dt;

    // a shake is one short push that dies away, never a tremble
    if (wish.shake > 0.0 && beat - m_shakeBeat >= kShakeCooldownBars * qMax(1, beatsPerBar))
    {
        m_shakeBeat = beat;
        m_shakeStrength = clamp01(wish.shake);
    }
    const double since = (beat - m_shakeBeat) / 0.5;
    m_shake = since < 0.0 || since >= 1.0 ? 0.0
            : settings.shakeMax[limits] * m_shakeStrength * std::sin(2.0 * M_PI * since) * (1.0 - since);
}

/*****************************************************************************
 * Quality
 *****************************************************************************/

QualityControl::QualityControl()
{
    reset();
}

void QualityControl::reset(int highest)
{
    m_level = m_highest = qBound(int(Low), highest, int(High));
    m_average = 0.0;
    m_headroom = 1.0;
    m_goodSinceBar = -1.0;
    m_frames = 0;
}

int QualityControl::update(double frameMs, double budgetMs, double bars, bool phraseStart, const VisualSettings &settings)
{
    m_frames++;
    m_average += (frameMs - m_average) * (m_frames == 1 ? 1.0 : 0.1);
    m_headroom = clamp01(1.0 - m_average / qMax(0.1, budgetMs));
    if (m_frames < 20)
        return m_level;

    if (m_headroom < settings.qualityStepDownHeadroom)
    {
        m_goodSinceBar = -1.0;
        // about to miss pictures: at once. Otherwise where nobody notices it.
        if (m_level > Low && (phraseStart || m_headroom < 0.05))
        {
            m_level--;
            m_frames = 0;
        }
        return m_level;
    }
    if (m_goodSinceBar < 0.0 || bars < m_goodSinceBar)
        m_goodSinceBar = bars;
    // twice the detail needs about twice the time
    if (m_level < m_highest && phraseStart && bars - m_goodSinceBar >= settings.qualityStepUpBars
            && m_headroom > 0.5 + 0.5 * settings.qualityStepDownHeadroom)
    {
        m_level++;
        m_frames = 0;
        m_goodSinceBar = -1.0;
    }
    return m_level;
}

} // namespace MusicMode
