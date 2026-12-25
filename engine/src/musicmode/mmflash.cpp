/*
  Q Light Controller Plus
  mmflash.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmflash.h"

#include <cmath>

namespace MusicMode
{

static const int kWindowMs = 1000;      // the limit counts within any second
static const int kKeepMs = 5000;        // how long the log goes back

FlashLedger::FlashLedger()
    : m_sequenceMs(5000)
{
    clear();
}

void FlashLedger::clear()
{
    m_flashes.clear();
    m_refused = 0;
    m_runStartMs = m_runEndMs = -1;
    m_pauseUntilMs = -1;
}

void FlashLedger::clearLights()
{
    for (int i = m_flashes.size() - 1; i >= 0; i--)
    {
        m_flashes[i].sources &= ~FlashLights;
        if (m_flashes.at(i).sources == 0)
            m_flashes.removeAt(i);
    }
}

void FlashLedger::prune(qint64 nowMs)
{
    while (m_flashes.isEmpty() == false && nowMs - m_flashes.first().ms > kKeepMs)
        m_flashes.removeFirst();
}

int FlashLedger::allowed(double capHz, bool red)
{
    const double cap = qMin(capHz, red ? 3.0 : 10.0);
    return int(std::floor(cap + 1e-6));
}

int FlashLedger::lastSecond(qint64 nowMs) const
{
    int n = 0;
    for (const Flash &f : m_flashes)
    {
        if (nowMs - f.ms <= kWindowMs)
            n++;
    }
    return n;
}

bool FlashLedger::addLights(qint64 nowMs, bool red, double capHz)
{
    prune(nowMs);
    // a flash the screens have announced for this moment: both are one
    for (int i = m_flashes.size() - 1; i >= 0; i--)
    {
        Flash &f = m_flashes[i];
        if (f.sources != FlashScreens || qAbs(f.ms - nowMs) > kTogetherMs)
            continue;
        if (lastSecond(nowMs) > allowed(capHz, red || f.red))
            return false;
        f.sources |= FlashLights;
        f.red = f.red || red;
        return true;
    }
    if (lastSecond(nowMs) >= allowed(capHz, red))
        return false;
    m_flashes << Flash(nowMs, FlashLights, red);
    return true;
}

bool FlashLedger::screensPause(qint64 whenMs)
{
    if (whenMs < m_pauseUntilMs)
        return true;
    if (m_sequenceMs <= 0 || m_runStartMs < 0 || whenMs - m_runEndMs > kWindowMs
            || whenMs - m_runStartMs < m_sequenceMs)
        return false;
    // the series is long enough: now a break of the same length
    m_pauseUntilMs = m_runEndMs + qMax(m_runEndMs - m_runStartMs, qint64(kWindowMs));
    return true;
}

void FlashLedger::noteScreens(qint64 whenMs)
{
    if (m_runStartMs < 0 || whenMs - m_runEndMs > kWindowMs)
        m_runStartMs = whenMs;
    m_runEndMs = qMax(m_runEndMs, whenMs);
}

bool FlashLedger::addScreens(qint64 whenMs, qint64 nowMs, bool red, double capHz, bool lightsPlanned)
{
    prune(nowMs);
    if (screensPause(whenMs) == false)
    {
        for (int i = m_flashes.size() - 1; i >= 0; i--)
        {
            Flash &f = m_flashes[i];
            if (qAbs(f.ms - whenMs) > kTogetherMs)
                continue;
            // turning a white flash of the lights red may go beyond the limit for red
            if (red && f.red == false && lastSecond(whenMs) > allowed(capHz, true))
                break;
            f.sources |= FlashScreens;
            f.red = f.red || red;
            noteScreens(whenMs);
            return true;
        }
        if (lightsPlanned && whenMs > nowMs && whenMs - nowMs <= kAnnounceMs
                && lastSecond(whenMs) < allowed(capHz, red))
        {
            m_flashes << Flash(whenMs, FlashScreens, red);
            noteScreens(whenMs);
            return true;
        }
    }
    m_refused++;
    return false;
}

} // namespace MusicMode
