/*
  Q Light Controller Plus
  coordinatesystem.cpp
*/

#include <QtMath>

#include "coordinatesystem.h"

namespace preview3d
{

QVector3D CoordinateSystem::toEngine(const QVector3D &qlc)
{
    return QVector3D(qlc.x(), qlc.z(), -qlc.y());
}

QVector3D CoordinateSystem::toQlc(const QVector3D &engine)
{
    return QVector3D(engine.x(), -engine.z(), engine.y());
}

QQuaternion CoordinateSystem::toEngine(const QQuaternion &qlc)
{
    return QQuaternion(qlc.scalar(), qlc.x(), qlc.z(), -qlc.y());
}

QQuaternion CoordinateSystem::toQlc(const QQuaternion &engine)
{
    return QQuaternion(engine.scalar(), engine.x(), -engine.z(), engine.y());
}

QVector3D CoordinateSystem::beamDirection(double panRad, double tiltRad)
{
    return QVector3D(float(qSin(tiltRad) * qCos(panRad)),
                     float(qSin(tiltRad) * qSin(panRad)),
                     float(-qCos(tiltRad)));
}

} // namespace preview3d
