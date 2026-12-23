/*
  Q Light Controller Plus
  trussgeometry.h

  Renderer-neutral truss geometry shared by the UI adapter, collision world,
  and VR host.
*/

#ifndef TRUSSGEOMETRY_H
#define TRUSSGEOMETRY_H

#include <QColor>
#include <QList>
#include <QQuaternion>
#include <QSet>
#include <QString>
#include <QVector3D>

namespace preview3d
{

enum class TrussType
{
    Box,
    Triangle,
    Ladder,
    Corner,
    Tee,
    Cross4,
    Cross6
};

struct TrussSegmentData
{
    QVector3D a;
    QVector3D b;
    bool chord = true;
};

struct TrussPortData
{
    QVector3D localPos;
    QVector3D localDir;
};

struct TrussXformData
{
    QQuaternion rot;
    QVector3D t;

    QVector3D apply(const QVector3D &p) const;
    TrussXformData compose(const TrussXformData &other) const;
    TrussXformData inverse() const;
};

QString trussTypeName(TrussType type);
QList<TrussType> trussTypes();
bool trussIsJunction(TrussType type);
QString trussTypeId(TrussType type);
TrussType trussTypeFromId(const QString &id);

QList<TrussPortData> trussLocalPorts(TrussType type, double length,
                                     double width, double height);

QList<TrussSegmentData> trussSegments(TrussType type, TrussType profile,
                                      double length, double width,
                                      double height, double bayLength,
                                      const QQuaternion &rotation,
                                      const QVector3D &position,
                                      const QSet<int> &linkedPorts = QSet<int>(),
                                      bool onlyLinkedPorts = false);

} // namespace preview3d

#endif // TRUSSGEOMETRY_H
