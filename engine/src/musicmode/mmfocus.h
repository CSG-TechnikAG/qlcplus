/*
  Q Light Controller Plus
  mmfocus.h

  Sharp gobos: which value of the focus channel belongs to which distance.
  The values are measured once at the real stage. Between them the lens
  follows 1 / distance, so three or four points are enough. The two gobo
  wheels lie at different depths in the lamp and have a curve each.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MMFOCUS_H
#define MMFOCUS_H

#include <QVector>

namespace MusicMode
{

struct FocusPoint
{
    FocusPoint(int w = 1, double d = 0.0, int v = 0) : wheel(w), distance(d), value(v) { }
    int wheel;          //!< 1 static gobos, 2 rotating gobos
    double distance;    //!< metres from the lens to the surface
    int value;          //!< DMX value of the sharp picture
};
typedef QVector<FocusPoint> FocusCurve;

/** Sharp focus value at \a distance, -1 = never measured. A wheel without
 *  points of its own uses those of the other one. */
double focusValue(const FocusCurve &curve, int wheel, double distance);

/** Put in a measured point; it replaces one at about the same distance. */
void addFocusPoint(FocusCurve &curve, const FocusPoint &point);

} // namespace MusicMode

#endif // MMFOCUS_H
