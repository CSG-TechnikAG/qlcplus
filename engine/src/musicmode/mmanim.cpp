/*
  Q Light Controller Plus
  mmanim.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmanim.h"

#include <cmath>

#include "mmtypes.h"

namespace MusicMode
{

QString animName(int anim)
{
    static const char *names[] = { "NONE", "EVEN_ODD", "PAIRS", "HALVES", "IN_OUT", "CHASE", "DOUBLE_CHASE",
                                   "THEATRE", "BOUNCE", "FILL", "CENTER_OUT", "OUT_CENTER", "SNAKE", "RANDOM", "WAVE", "GAP", "BUILD_UP",
                                   "BREATHE", "RIPPLE", "TWINKLE", "BALANCE", "CROSSFADE", "COMET", "COLLAPSE",
                                   "TRESILLO", "HEARTBEAT", "QUARTERS", "ZIGZAG", "SPOT" };
    return anim >= 0 && anim < AnimCount ? QString::fromLatin1(names[anim]) : QString();
}

static int wrap(int value, int count)
{
    return ((value % count) + count) % count;
}

/** Is lamp i of n on during step k? */
static bool lampOn(int type, int i, int n, int k, quint32 seed)
{
    if (n == 2 && (type == AnimCenterOut || type == AnimOutCenter))
        type = AnimEvenOdd;
    switch (type)
    {
    case AnimEvenOdd: return wrap(i + k, 2) == 0;
    case AnimPairs: return n < 4 ? wrap(i + k, 2) == 0 : wrap(i / 2 + k, 2) == 0;
    case AnimHalves: return (2 * i < n) == (wrap(k, 2) == 0);
    case AnimInOut:
        if (n < 3)
            return wrap(i + k, 2) == 0;
        return (qAbs(2 * i - (n - 1)) * 2 <= n - 1) == (wrap(k, 2) == 0);
    case AnimChase: return i == wrap(k, n);
    case AnimDoubleChase:
        return n < 4 ? i == wrap(k, n) : i == wrap(k, n) || i == wrap(k + n / 2, n);
    case AnimTheatre: return n < 3 ? wrap(i + k, 2) == 0 : wrap(i - k, 3) == 0;
    case AnimBounce:
    {
        const int pos = wrap(k, qMax(1, 2 * (n - 1)));
        return i == (pos < n ? pos : 2 * (n - 1) - pos);
    }
    case AnimFill:
    {
        const int pos = wrap(k, 2 * n);
        return pos < n ? i <= pos : i > pos - n;
    }
    case AnimCenterOut:
    case AnimOutCenter:
    {
        const int rings = (n + 1) / 2;
        int ring = wrap(k, rings);
        if (type == AnimOutCenter)
            ring = rings - 1 - ring;
        return qAbs(2 * i - (n - 1)) / 2 == ring;
    }
    case AnimGap: return n < 3 ? wrap(i + k, 2) == 0 : i != wrap(k, n);
    case AnimBuildUp: return wrap(k, n + 1) < n && i <= wrap(k, n + 1);
    case AnimSnake: return wrap(i - k, n) < qMax(1, n / 3);
    case AnimQuarters: return n < 4 ? i == wrap(k, n) : wrap(i, 4) == wrap(3 * k, 4);
    case AnimZigzag:
    {
        const int pos = wrap(k, n);
        return i == (pos % 2 == 0 ? pos / 2 : n - 1 - pos / 2);
    }
    case AnimSpot:
    {
        // far away from the last one, but every lamp gets its turn
        const int stride = n < 5 ? 1 : (n % 3 != 0 ? 3 : (n % 2 != 0 ? 2 : (n % 5 != 0 ? 5 : 1)));
        return i == wrap(int(hashMix(seed, 7u) % 97u) + k * stride, n);
    }
    case AnimRandom: return hashUnit(hashMix(hashMix(seed, quint32(k + 100000)), quint32(i))) < 0.4 || i == wrap(int(hashMix(seed, quint32(k + 100000)) & 0xffff), n);
    default: return true;
    }
}

double animLevel(const AnimCard &card, int index, int count, double steps, bool reverse)
{
    if (card.type == AnimNone || count < 2 || index < 0)
        return 1.0;
    if (card.mirror && count >= 4)
    {
        index = qMin(index, count - 1 - index);
        count = (count + 1) / 2;
    }
    if (reverse)
        index = count - 1 - index;
    const double turn = 2.0 * M_PI;
    const double along = double(index) / count;
    switch (card.type)
    {
    case AnimWave: return 0.5 + 0.5 * std::cos(turn * (double(index) - steps) / count);
    case AnimBreathe: return 0.5 - 0.5 * std::cos(turn * (steps / 8.0 - 0.35 * along));
    case AnimRipple:
        return 0.5 + 0.5 * std::cos(turn * (qAbs(2.0 * index - (count - 1)) / qMax(2, count) - steps / 8.0));
    case AnimTwinkle:
    {
        const double own = hashUnit(hashMix(card.seed, quint32(index)));
        const double t = steps / (3.0 + 3.0 * own) + own * 7.0;
        const double v = std::sin(M_PI * frac(t));
        return hashUnit(hashMix(hashMix(card.seed, quint32(index)), quint32(int(std::floor(t)) + 1000))) < 0.65 ? v * v : 0.0;
    }
    case AnimBalance:
    {
        // always about the same amount of light, only its place changes
        if (count < 5)
            return smooth01(1.15 - 1.9 * qAbs((index + 0.5) / count - 0.5 - 0.5 * std::sin(turn * steps / 8.0)));
        const double centre = 0.5 + 0.42 * std::sin(turn * steps / 8.0);
        const double off = qAbs((index + 0.5) / count - centre);
        return smooth01(1.35 - 2.4 * off);
    }
    case AnimCrossfade: return smooth01(0.5 + (index % 2 ? -0.75 : 0.75) * std::cos(M_PI * steps));
    case AnimComet:
    {
        const double behind = count * frac((steps - index) / count);
        return std::exp(-1.1 * behind);
    }
    case AnimCollapse:
    {
        const double rings = 0.5 * (count + 1);
        const double depth = qMin(index, count - 1 - index);
        const double behind = (rings + 1.0) * frac((steps - depth) / (rings + 1.0));
        return std::exp(-1.0 * behind);
    }
    case AnimTresillo:
    {
        // one step is a beat: hits on 0, 3 and 6 of eight half beats
        const double eighth = 2.0 * steps - 8.0 * std::floor(steps / 4.0);
        const int hit = eighth < 3.0 ? 0 : (eighth < 6.0 ? 1 : 2);
        const double since = 0.5 * (eighth - 3.0 * hit);
        const int bar = int(std::floor(steps / 4.0));
        const bool on = wrap(index + hit + bar, 2) == 0;
        return on ? 1.0 - 0.25 * qMin(1.0, since) : (hit + bar > 0 ? 0.8 * std::exp(-6.0 * since) : 0.0);
    }
    case AnimHeartbeat:
    {
        const double beat = 2.0 * frac(steps / 2.0);
        return qMax(std::exp(-3.2 * beat), beat >= 0.5 ? 0.7 * std::exp(-2.6 * (beat - 0.5)) : 0.0);
    }
    default: break;
    }
    const int k = int(std::floor(steps));
    const double in = steps - k;
    if (card.soft > 0.05)
    {
        // the new lamps fade in while the old ones fade out
        const double fade = lerp(0.08, 0.85, clamp01(card.soft));
        const double now = lampOn(card.type, index, count, k, card.seed) ? 1.0 : 0.0;
        const double before = lampOn(card.type, index, count, k - 1, card.seed) ? 1.0 : 0.0;
        return lerp(before, now, smooth01(in / fade));
    }
    // full on the step, easing a little; what was on before fades out quickly
    if (lampOn(card.type, index, count, k, card.seed))
        return 1.0 - 0.2 * in;
    return lampOn(card.type, index, count, k - 1, card.seed) ? 0.8 * std::exp(-6.0 * in) : 0.0;
}

double animShare(int type, int count)
{
    count = qMax(1, count);
    switch (type)
    {
    case AnimNone: case AnimWave: case AnimBreathe: case AnimRipple: case AnimTwinkle: case AnimBalance: return 0.0;
    case AnimCrossfade: return 0.2;
    case AnimComet: case AnimZigzag: case AnimSpot: return 1.0 / count;
    case AnimCollapse: return qMin(1.0, 2.0 / count);
    case AnimQuarters: return qMax(0.25, 1.0 / count);
    case AnimHeartbeat: return 1.0;
    case AnimChase: case AnimBounce: case AnimFill: case AnimSnake: case AnimGap: case AnimBuildUp: return 1.0 / count;
    case AnimDoubleChase: case AnimCenterOut: case AnimOutCenter: return qMin(1.0, 2.0 / count);
    case AnimTheatre: return 1.0 / 3.0;
    default: return 0.5;
    }
}

double animLit(int type, int count)
{
    count = qMax(1, count);
    switch (type)
    {
    case AnimNone: return 1.0;
    case AnimChase: case AnimBounce: return 1.0 / count;
    case AnimDoubleChase: case AnimCenterOut: case AnimOutCenter: return qMin(0.5, 2.0 / count);
    case AnimTheatre: case AnimSnake: case AnimQuarters: case AnimCollapse: return 1.0 / 3.0;
    case AnimZigzag: case AnimSpot: return 1.0 / count;
    case AnimComet: return qMin(0.5, 1.6 / count);
    case AnimGap: return 1.0 - 1.0 / count;
    default: return 0.5;
    }
}

} // namespace MusicMode
