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

struct TrussJointData
{
    QVector3D position;
    QVector3D direction = QVector3D(1, 0, 0);
    QQuaternion rotation;
    double width = 0.3;
    double height = 0.3;
    double length = 0.1;
    double radius = 0.07;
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

/** World-space coupler/joint at a truss port. */
bool trussJointData(TrussType type, double length, double width, double height,
                    const QQuaternion &rotation, const QVector3D &position,
                    int port, double otherWidth, double otherHeight,
                    TrussJointData &joint);

QList<TrussSegmentData> trussSegments(TrussType type, TrussType profile,
                                      double length, double width,
                                      double height, double bayLength,
                                      const QQuaternion &rotation,
                                      const QVector3D &position,
                                      const QSet<int> &linkedPorts = QSet<int>(),
                                      bool onlyLinkedPorts = false);

} // namespace preview3d

#endif // TRUSSGEOMETRY_H
