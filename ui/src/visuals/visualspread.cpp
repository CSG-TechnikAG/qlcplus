/*
  Q Light Controller Plus
  visualspread.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualspread.h"

#include <algorithm>
#include <cmath>

#include "mmvisual.h"
#include "screenscene.h"

using namespace MusicMode;

QString RenderView::key() const
{
    // the brightness of CHASE changes all the time and is no other picture
    return QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9").arg(part.x(), 0, 'f', 3).arg(part.y(), 0, 'f', 3).arg(part.width(), 0, 'f', 3)
            .arg(part.height(), 0, 'f', 3).arg(int(flip)).arg(yaw, 0, 'f', 2).arg(side, 0, 'f', 1).arg(layer)
            .arg(djShift, 0, 'f', 2);
}

RenderView spreadView(int distribution, const QList<SpreadScreen> &screens, int index, double beat, double beatSec, bool blending, double djX)
{
    RenderView v;
    const SpreadScreen &me = screens.at(index);
    if (me.role == ScreenSurface::Ambient)
        v.layer = RenderView::Ambient;
    else if (me.role == ScreenSurface::Accent)
        v.layer = RenderView::Outlines;

    // the large screens, from left to right
    QList<int> large;
    bool placed = true;
    for (int i = 0; i < screens.size(); i++)
    {
        const SpreadScreen &s = screens.at(i);
        if (s.role != ScreenSurface::Main && s.role != ScreenSurface::Extension)
            continue;
        large << i;
        placed = placed && s.placed;
    }
    if (placed)
        std::stable_sort(large.begin(), large.end(), [&](int a, int b) { return screens.at(a).x < screens.at(b).x; });
    const int n = large.size(), rank = large.indexOf(index);
    if (rank < 0 || n < 2)
        return v;

    double left = 1e9, right = -1e9, low = 1e9, high = -1e9;
    for (int i : large)
    {
        const SpreadScreen &s = screens.at(i);
        left = qMin(left, s.x - s.width / 2.0);
        right = qMax(right, s.x + s.width / 2.0);
        low = qMin(low, s.z - s.height / 2.0);
        high = qMax(high, s.z + s.height / 2.0);
    }
    const double wide = qMax(0.1, right - left), tall = qMax(0.1, high - low);
    // -1 = far left .. 1 = far right
    const double lateral = placed ? qBound(-1.0, 2.0 * (me.x - left) / wide - 1.0, 1.0) : 2.0 * rank / (n - 1) - 1.0;
    if (placed)
    {
        // waves start at the DJ and reach every screen at its own place
        v.djScale = wide / qMax(0.1, me.width);
        v.djShift = (left + djX * wide - me.x) / qMax(0.1, me.width);
    }

    int hero = large.first();
    double best = -1e9;
    for (int i : large)
    {
        const SpreadScreen &s = screens.at(i);
        const double middle = placed ? -qAbs(s.x - (left + right) / 2.0) / wide : 0.0;
        const double worth = (s.role == ScreenSurface::Main ? 10.0 : 0.0) + (placed ? s.width * s.height / (wide * tall) : 0.0) + middle;
        if (worth > best + 1e-9)
        {
            best = worth;
            hero = i;
        }
    }

    switch (distribution)
    {
    case DistSpan:
        // gaps count: the picture goes on behind them
        if (placed)
        {
            v.part = QRectF((me.x - me.width / 2.0 - left) / wide, (me.z - me.height / 2.0 - low) / tall, me.width / wide, me.height / tall);
            v.djScale = 1.0;
            v.djShift = 0.0;
        }
        break;
    case DistRoleSplit:
        if (me.role == ScreenSurface::Extension)
            v.layer = RenderView::Particles;
        break;
    case DistMirror:
        v.flip = lateral > 0.05;
        break;
    case DistDeckSplit:
        v.side = blending ? (lateral < -0.05 ? -1.0 : (lateral > 0.05 ? 1.0 : 0.0)) : 0.0;
        break;
    case DistHero:
        if (index != hero)
        {
            v.layer = RenderView::Ambient;
            v.level = 0.30;
        }
        break;
    case DistChase:
    {
        // one screen per beat, there and back; the others stay visible
        const int steps = qMax(1, 2 * (n - 1)), step = int(std::floor(beat)) % steps, on = step < n ? step : steps - step;
        v.level = on == rank ? 1.0 : 0.35;
        break;
    }
    case DistDistanceDelay:
    {
        // half a beat from one end of the stage to the other
        const double far = placed ? qAbs(me.x - (left + djX * wide)) / wide : qAbs(lateral) / 2.0;
        v.delayMs = std::round(qMin(1.0, far) * 0.5 * beatSec * 100.0) * 10.0;
        break;
    }
    case DistMultiCamera:
        v.yaw = 0.60 * lateral;
        break;
    default:
        break;
    }
    return v;
}
