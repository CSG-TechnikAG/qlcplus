/*
  Q Light Controller Plus
  trussgeometry.cpp

  Geometry extracted from the 3D Preview truss model so the core, renderer and
  VR host all build identical truss segments and ports.
*/

#include <QPointF>
#include <QtMath>

#include "trussgeometry.h"

namespace preview3d
{

QVector3D TrussXformData::apply(const QVector3D &p) const
{
    return rot.rotatedVector(p) + t;
}

TrussXformData TrussXformData::compose(const TrussXformData &o) const
{
    TrussXformData r;
    r.rot = rot * o.rot;
    r.t = apply(o.t);
    return r;
}

TrussXformData TrussXformData::inverse() const
{
    TrussXformData r;
    r.rot = rot.conjugated();
    r.t = -r.rot.rotatedVector(t);
    return r;
}

QString trussTypeName(TrussType t)
{
    switch (t)
    {
    case TrussType::Triangle: return QStringLiteral("Triangle");
    case TrussType::Ladder:   return QStringLiteral("Ladder");
    case TrussType::Corner:   return QStringLiteral("Corner");
    case TrussType::Tee:      return QStringLiteral("T");
    case TrussType::Cross4:   return QStringLiteral("4-way");
    case TrussType::Cross6:   return QStringLiteral("6-way");
    default:                  return QStringLiteral("Box");
    }
}

QList<TrussType> trussTypes()
{
    return QList<TrussType>() << TrussType::Box << TrussType::Triangle
                              << TrussType::Ladder << TrussType::Corner
                              << TrussType::Tee << TrussType::Cross4
                              << TrussType::Cross6;
}

bool trussIsJunction(TrussType t)
{
    return t == TrussType::Corner || t == TrussType::Tee ||
           t == TrussType::Cross4 || t == TrussType::Cross6;
}

QString trussTypeId(TrussType t)
{
    switch (t)
    {
    case TrussType::Triangle: return QStringLiteral("triangle");
    case TrussType::Ladder:   return QStringLiteral("ladder");
    case TrussType::Corner:   return QStringLiteral("corner");
    case TrussType::Tee:      return QStringLiteral("tee");
    case TrussType::Cross4:   return QStringLiteral("cross4");
    case TrussType::Cross6:   return QStringLiteral("cross6");
    default:                  return QStringLiteral("box");
    }
}

TrussType trussTypeFromId(const QString &id)
{
    if (id == QStringLiteral("triangle")) return TrussType::Triangle;
    if (id == QStringLiteral("ladder"))   return TrussType::Ladder;
    if (id == QStringLiteral("corner"))   return TrussType::Corner;
    if (id == QStringLiteral("tee"))      return TrussType::Tee;
    if (id == QStringLiteral("cross4"))   return TrussType::Cross4;
    if (id == QStringLiteral("cross6"))   return TrussType::Cross6;
    return TrussType::Box;
}

QList<TrussPortData> trussLocalPorts(TrussType type, double length,
                                     double width, double height)
{
    Q_UNUSED(height);
    QList<TrussPortData> ports;

    if (!trussIsJunction(type))
    {
        const double halfL = qMax(0.1, length) * 0.5;
        ports << TrussPortData{ QVector3D(-halfL, 0.0, 0.0), QVector3D(-1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D( halfL, 0.0, 0.0), QVector3D( 1.0, 0.0, 0.0) };
        return ports;
    }

    const double ns = qMax(0.08, width * 0.5);
    switch (type)
    {
    case TrussType::Corner:
        ports << TrussPortData{ QVector3D(-ns, 0.0, 0.0), QVector3D(-1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D(0.0,  ns, 0.0), QVector3D( 0.0, 1.0, 0.0) };
        break;
    case TrussType::Tee:
        ports << TrussPortData{ QVector3D(-ns, 0.0, 0.0), QVector3D(-1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D( ns, 0.0, 0.0), QVector3D( 1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D(0.0,  ns, 0.0), QVector3D( 0.0, 1.0, 0.0) };
        break;
    case TrussType::Cross4:
        ports << TrussPortData{ QVector3D(-ns, 0.0, 0.0), QVector3D(-1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D( ns, 0.0, 0.0), QVector3D( 1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D(0.0, -ns, 0.0), QVector3D( 0.0, -1.0, 0.0) };
        ports << TrussPortData{ QVector3D(0.0,  ns, 0.0), QVector3D( 0.0, 1.0, 0.0) };
        break;
    case TrussType::Cross6:
        ports << TrussPortData{ QVector3D(-ns, 0.0, 0.0), QVector3D(-1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D( ns, 0.0, 0.0), QVector3D( 1.0, 0.0, 0.0) };
        ports << TrussPortData{ QVector3D(0.0, -ns, 0.0), QVector3D( 0.0, -1.0, 0.0) };
        ports << TrussPortData{ QVector3D(0.0,  ns, 0.0), QVector3D( 0.0, 1.0, 0.0) };
        ports << TrussPortData{ QVector3D(0.0, 0.0, -ns), QVector3D( 0.0, 0.0, -1.0) };
        ports << TrussPortData{ QVector3D(0.0, 0.0,  ns), QVector3D( 0.0, 0.0, 1.0) };
        break;
    default:
        break;
    }
    return ports;
}

namespace
{

void addBoxEdges(QList<TrussSegmentData> &segs, double hx, double hy, double hz)
{
    const QVector3D c[8] = {
        QVector3D(-hx, -hy, -hz), QVector3D( hx, -hy, -hz),
        QVector3D( hx,  hy, -hz), QVector3D(-hx,  hy, -hz),
        QVector3D(-hx, -hy,  hz), QVector3D( hx, -hy,  hz),
        QVector3D( hx,  hy,  hz), QVector3D(-hx,  hy,  hz)
    };
    static const int e[12][2] = {
        {0,1},{1,2},{2,3},{3,0}, {4,5},{5,6},{6,7},{7,4}, {0,4},{1,5},{2,6},{3,7}
    };
    for (int i = 0; i < 12; ++i)
        segs << TrussSegmentData{ c[e[i][0]], c[e[i][1]], true };
}

QList<QPointF> profileChords(TrussType profile, double width, double height)
{
    QList<QPointF> chords;
    const double w = qMax(0.05, width);
    const double h = qMax(0.05, height);
    switch (profile)
    {
    case TrussType::Triangle:
        chords << QPointF(-w * 0.5, -h * 0.5)
               << QPointF( w * 0.5, -h * 0.5)
               << QPointF( 0.0,        h * 0.5);
        break;
    case TrussType::Ladder:
        chords << QPointF(0.0, -h * 0.5)
               << QPointF(0.0,  h * 0.5);
        break;
    case TrussType::Box:
    default:
        chords << QPointF(-w * 0.5, -h * 0.5)
               << QPointF( w * 0.5, -h * 0.5)
               << QPointF( w * 0.5,  h * 0.5)
               << QPointF(-w * 0.5,  h * 0.5);
        break;
    }
    return chords;
}

QList<TrussSegmentData> straightLocal(TrussType type, double length,
                                      double width, double height, double bayLength)
{
    QList<TrussSegmentData> segs;
    const double L = qMax(0.1, length);
    const double halfL = L * 0.5;
    const double w = qMax(0.05, width);
    const double h = qMax(0.05, height);

    QList<QPointF> chords;
    switch (type)
    {
    case TrussType::Triangle:
        chords << QPointF(-w * 0.5, -h * 0.5)
               << QPointF( w * 0.5, -h * 0.5)
               << QPointF( 0.0,        h * 0.5);
        break;
    case TrussType::Ladder:
        chords << QPointF(0.0, -h * 0.5)
               << QPointF(0.0,  h * 0.5);
        break;
    case TrussType::Box:
    default:
        chords << QPointF(-w * 0.5, -h * 0.5)
               << QPointF( w * 0.5, -h * 0.5)
               << QPointF( w * 0.5,  h * 0.5)
               << QPointF(-w * 0.5,  h * 0.5);
        break;
    }

    const int nc = chords.size();
    const int edges = (type == TrussType::Ladder) ? 1 : nc;
    for (int e = 0; e < 2; ++e)
    {
        const double x = (e == 0) ? -halfL : halfL;
        for (int i = 0; i < edges; ++i)
        {
            const QPointF &a = chords.at(i);
            const QPointF &b = chords.at((i + 1) % nc);
            segs << TrussSegmentData{ QVector3D(x, a.x(), a.y()),
                                      QVector3D(x, b.x(), b.y()), true };
        }
    }

    for (const QPointF &c : chords)
        segs << TrussSegmentData{ QVector3D(-halfL, c.x(), c.y()),
                                  QVector3D( halfL, c.x(), c.y()), true };

    const int bays = qMax(1, int(qRound(L / qMax(0.1, bayLength))));
    const double bl = L / bays;
    const int faces = (type == TrussType::Ladder) ? 1 : nc;
    for (int f = 0; f < faces; ++f)
    {
        const QPointF &a = chords.at(f);
        const QPointF &b = chords.at((f + 1) % nc);
        for (int i = 0; i < bays; ++i)
        {
            const double x0 = -halfL + i * bl;
            const double x1 = -halfL + (i + 1) * bl;
            if ((i & 1) == 0)
                segs << TrussSegmentData{ QVector3D(x0, a.x(), a.y()),
                                          QVector3D(x1, b.x(), b.y()), false };
            else
                segs << TrussSegmentData{ QVector3D(x0, b.x(), b.y()),
                                          QVector3D(x1, a.x(), a.y()), false };
        }
    }

    if (type == TrussType::Ladder)
    {
        for (int i = 0; i <= bays; ++i)
        {
            const double x = -halfL + i * bl;
            segs << TrussSegmentData{ QVector3D(x, chords.at(0).x(), chords.at(0).y()),
                                      QVector3D(x, chords.at(1).x(), chords.at(1).y()), false };
        }
    }

    return segs;
}

} // namespace

QList<TrussSegmentData> trussSegments(TrussType type, TrussType profile,
                                      double length, double width,
                                      double height, double bayLength,
                                      const QQuaternion &rotation,
                                      const QVector3D &position,
                                      const QSet<int> &linkedPorts,
                                      bool onlyLinkedPorts)
{
    QList<TrussSegmentData> segs;

    if (trussIsJunction(type))
    {
        const double ns = qMax(0.08, width * 0.5);
        const double hub = qMax(0.045, ns * 0.58);
        const QList<TrussPortData> ports = trussLocalPorts(type, length, width, height);
        const QList<QPointF> chords = profileChords(profile, width, height);

        QVector3D hubCorners[8] = {
            QVector3D(-hub, -hub, -hub), QVector3D( hub, -hub, -hub),
            QVector3D( hub,  hub, -hub), QVector3D(-hub,  hub, -hub),
            QVector3D(-hub, -hub,  hub), QVector3D( hub, -hub,  hub),
            QVector3D( hub,  hub,  hub), QVector3D(-hub,  hub,  hub)
        };

        int activePorts = 0;
        for (int i = 0; i < ports.size(); ++i)
        {
            if (onlyLinkedPorts && !linkedPorts.contains(i))
                continue;
            ++activePorts;

            const TrussPortData &port = ports.at(i);
            const QVector3D dir = port.localDir.normalized();
            const QQuaternion r = QQuaternion::rotationTo(QVector3D(1, 0, 0), dir);
            const QVector3D centre = dir * ns;

            QVector3D ring[8];
            const int n = chords.size();
            for (int c = 0; c < n; ++c)
            {
                const QPointF &off = chords.at(c);
                ring[c] = centre + r.rotatedVector(QVector3D(0, off.x(), off.y()));
            }

            for (int c = 0; c < n; ++c)
                segs << TrussSegmentData{ ring[c], ring[(c + 1) % n], true };

            for (int c = 0; c < n; ++c)
            {
                int nearest = 0;
                double best = 1e9;
                for (int h = 0; h < 8; ++h)
                {
                    const double d = (ring[c] - hubCorners[h]).lengthSquared();
                    if (d < best)
                    {
                        best = d;
                        nearest = h;
                    }
                }
                segs << TrussSegmentData{ ring[c], hubCorners[nearest], false };
            }
        }

        addBoxEdges(segs, hub, hub, hub);
        if (activePorts == 0)
            addBoxEdges(segs, ns * 0.35, ns * 0.35, ns * 0.35);
    }
    else
    {
        segs = straightLocal(type, length, width, height, bayLength);
    }

    for (TrussSegmentData &s : segs)
    {
        s.a = rotation.rotatedVector(s.a) + position;
        s.b = rotation.rotatedVector(s.b) + position;
    }

    return segs;
}

} // namespace preview3d
