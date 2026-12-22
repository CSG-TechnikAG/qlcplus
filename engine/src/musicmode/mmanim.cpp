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
                                   "THEATRE", "BOUNCE", "FILL", "CENTER_OUT", "OUT_CENTER", "SNAKE", "RANDOM", "WAVE", "GAP", "BUILD_UP" };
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
    if (card.type == AnimWave)
        return 0.5 + 0.5 * std::cos(2.0 * M_PI * (double(index) - steps) / count);
    const int k = int(std::floor(steps));
    const double in = steps - k;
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
    case AnimNone: case AnimWave: return 0.0;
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
    case AnimTheatre: case AnimSnake: return 1.0 / 3.0;
    case AnimGap: return 1.0 - 1.0 / count;
    default: return 0.5;
    }
}

} // namespace MusicMode
