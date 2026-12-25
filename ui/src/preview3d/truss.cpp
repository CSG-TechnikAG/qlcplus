/*
  Q Light Controller Plus
  truss.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#include <QtMath>

#include "truss.h"

using namespace preview3d;

Truss::Truss()
    : id(0)
    , type(Box)
    , profile(Box)
    , length(4.0)
    , width(0.30)
    , height(0.30)
    , bayLength(0.5)
    , pos(0.0, 0.0, 3.5)
    , rot()
    , visible(true)
    , color(168, 178, 190)
{
}

TrussType Truss::coreType(Type t)
{
    switch (t)
    {
    case Triangle: return TrussType::Triangle;
    case Ladder:   return TrussType::Ladder;
    case Corner:   return TrussType::Corner;
    case Tee:      return TrussType::Tee;
    case Cross4:   return TrussType::Cross4;
    case Cross6:   return TrussType::Cross6;
    default:       return TrussType::Box;
    }
}

QString Truss::typeName(Type t)
{
    return preview3d::trussTypeName(coreType(t));
}

QString Truss::typeName() const
{
    return typeName(type);
}

QList<Truss::Type> Truss::types()
{
    return QList<Type>() << Box << Triangle << Ladder
                         << Corner << Tee << Cross4 << Cross6;
}

bool Truss::isJunction(Type t)
{
    return preview3d::trussIsJunction(coreType(t));
}

QString Truss::typeId(Type t)
{
    return preview3d::trussTypeId(coreType(t));
}

Truss::Type Truss::typeFromId(const QString &id)
{
    switch (preview3d::trussTypeFromId(id))
    {
    case TrussType::Triangle: return Triangle;
    case TrussType::Ladder:   return Ladder;
    case TrussType::Corner:   return Corner;
    case TrussType::Tee:      return Tee;
    case TrussType::Cross4:   return Cross4;
    case TrussType::Cross6:   return Cross6;
    default:                  return Box;
    }
}

QList<TrussPort> Truss::localPorts() const
{
    return preview3d::trussLocalPorts(coreType(type), length, width, height);
}

QList<TrussSegment> Truss::segments(const QSet<int> &linkedPorts, bool onlyLinkedPorts) const
{
    return preview3d::trussSegments(coreType(type), coreType(profile),
                                    length, width, height, bayLength,
                                    rot, pos, linkedPorts, onlyLinkedPorts);
}

bool Truss::isVertical() const
{
    return qAbs(rot.rotatedVector(QVector3D(1.0, 0.0, 0.0)).z()) > 0.7;
}

double Truss::yawDegrees() const
{
    double yaw;
    if (isVertical())
    {
        // Length axis is vertical; use the cross-section to recover the yaw.
        const QVector3D y = rot.rotatedVector(QVector3D(0.0, 1.0, 0.0));
        yaw = qRadiansToDegrees(qAtan2(-y.x(), y.y()));
    }
    else
    {
        const QVector3D x = rot.rotatedVector(QVector3D(1.0, 0.0, 0.0));
        yaw = qRadiansToDegrees(qAtan2(x.y(), x.x()));
    }
    while (yaw > 180.0)
        yaw -= 360.0;
    while (yaw < -180.0)
        yaw += 360.0;
    return yaw;
}

void Truss::setYawDegrees(double deg)
{
    setPose(deg, isVertical());
}

void Truss::setPose(double yawDeg, bool vertical)
{
    QQuaternion base;
    if (vertical)
        base = QQuaternion::fromAxisAndAngle(QVector3D(0.0, 1.0, 0.0), -90.0);
    rot = QQuaternion::fromAxisAndAngle(QVector3D(0.0, 0.0, 1.0), yawDeg) * base;
}

TrussXform Truss::xform() const
{
    TrussXform x;
    x.rot = rot;
    x.t = pos;
    return x;
}

void Truss::setXform(const TrussXform &x)
{
    rot = x.rot.normalized();
    pos = x.t;
}
