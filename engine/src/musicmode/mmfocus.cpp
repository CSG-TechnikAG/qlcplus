/*
  Q Light Controller Plus
  mmfocus.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmfocus.h"

#include <algorithm>
#include <cmath>
#include <QPair>
#include <QtGlobal>

namespace MusicMode
{

double focusValue(const FocusCurve &curve, int wheel, double distance)
{
    // sorted by 1 / distance
    QVector<QPair<double, double> > points;
    for (int pass = 0; pass < 2 && points.isEmpty(); pass++)
    {
        for (const FocusPoint &p : curve)
            if (p.distance > 0.1 && (p.wheel == wheel) == (pass == 0))
                points << qMakePair(1.0 / p.distance, double(p.value));
    }
    if (points.isEmpty())
        return -1.0;
    std::sort(points.begin(), points.end());
    const double x = 1.0 / qMax(0.3, distance);
    if (points.size() == 1)
        return points.first().second;
    int i = 1;
    while (i < points.size() - 1 && x > points.at(i).first)
        i++;
    const QPair<double, double> a = points.at(i - 1), b = points.at(i);
    const double span = b.first - a.first;
    // outside of the measured range the line goes on, but not far
    const double t = span > 1e-6 ? qBound(-0.75, (x - a.first) / span, 1.75) : 0.0;
    return qBound(0.0, a.second + (b.second - a.second) * t, 255.0);
}

void addFocusPoint(FocusCurve &curve, const FocusPoint &point)
{
    for (int i = curve.size() - 1; i >= 0; i--)
        if (curve.at(i).wheel == point.wheel && std::fabs(curve.at(i).distance - point.distance) < 0.4)
            curve.removeAt(i);
    curve << point;
    std::sort(curve.begin(), curve.end(), [](const FocusPoint &a, const FocusPoint &b)
    {
        return a.wheel != b.wheel ? a.wheel < b.wheel : a.distance < b.distance;
    });
}

} // namespace MusicMode
