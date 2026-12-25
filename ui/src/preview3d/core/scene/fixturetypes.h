/*
  Q Light Controller Plus
  fixturetypes.h

  Small shared fixture value types used by both the scene model and the
  lighting descriptors.
*/

#ifndef FIXTURETYPES_H
#define FIXTURETYPES_H

#include <QColor>
#include <QVector3D>
#include <QtGlobal>

namespace preview3d
{

enum class FixtureVisualType : quint8
{
    Dimmer = 0,
    Lamp,
    Par,
    Bar,
    Derby,
    MovingHead,
    Scanner,
    Strobe,
    Laser,
    Smoke
};

struct FixtureCalibration
{
    bool valid = false;
    double panK = 1.0;
    double panT = 0.0;
    double tiltK = 1.0;
    double tiltT = 0.0;
    int panChannel = -1;
    int tiltChannel = -1;
    int dimmerChannel = -1;
    QVector3D position;
};

} // namespace preview3d

#endif // FIXTURETYPES_H
