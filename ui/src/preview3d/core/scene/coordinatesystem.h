/*
  Q Light Controller Plus
  coordinatesystem.h

  Single conversion module between QLC+ world coordinates (+X right, +Y
  forward, +Z up) and engine/OpenXR space (+X right, +Y up, -Z forward).
*/

#ifndef COORDINATESYSTEM_H
#define COORDINATESYSTEM_H

#include <QVector3D>
#include <QQuaternion>

namespace preview3d
{

class CoordinateSystem
{
public:
    static QVector3D toEngine(const QVector3D &qlc);
    static QVector3D toQlc(const QVector3D &engine);

    static QQuaternion toEngine(const QQuaternion &qlc);
    static QQuaternion toQlc(const QQuaternion &engine);

    /** Stage Geometry hanging-head beam direction in QLC+ world space. */
    static QVector3D beamDirection(double panRad, double tiltRad);
};

} // namespace preview3d

#endif // COORDINATESYSTEM_H
