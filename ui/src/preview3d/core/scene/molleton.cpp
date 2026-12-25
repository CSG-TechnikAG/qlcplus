/*
  Q Light Controller Plus
  molleton.cpp
*/

#include <QtMath>
#include <limits>

#include "molleton.h"

namespace preview3d
{

namespace
{

const double kMolletonBelowStage = 0.08;

struct Extent
{
    bool any = false;
    QVector3D lo;
    QVector3D hi;

    void add(const QVector3D &p)
    {
        if (!any)
        {
            lo = hi = p;
            any = true;
            return;
        }
        lo.setX(qMin(lo.x(), p.x()));
        lo.setY(qMin(lo.y(), p.y()));
        lo.setZ(qMin(lo.z(), p.z()));
        hi.setX(qMax(hi.x(), p.x()));
        hi.setY(qMax(hi.y(), p.y()));
        hi.setZ(qMax(hi.z(), p.z()));
    }
};

} // namespace

QString molletonSideName(MolletonSide side)
{
    switch (side)
    {
    case MolletonSide::Front: return QStringLiteral("front");
    case MolletonSide::Back: return QStringLiteral("back");
    case MolletonSide::Left: return QStringLiteral("left");
    case MolletonSide::Right: return QStringLiteral("right");
    }
    return QString();
}

QString molletonSidesToString(quint8 sides)
{
    QStringList names;
    for (int i = 0; i < kMolletonSideCount; ++i)
        if (sides & (1u << i))
            names << molletonSideName(MolletonSide(i));
    return names.join(QLatin1Char(','));
}

quint8 molletonSidesFromString(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return 0;
    bool ok = false;
    const int mask = trimmed.toInt(&ok);
    if (ok && mask >= 0 && mask <= kMolletonAllSides)
        return quint8(mask);
    quint8 sides = 0;
    QString token;
    auto flush = [&]() {
        if (token.isEmpty())
            return;
        const QString lowered = token.toLower();
        for (int i = 0; i < kMolletonSideCount; ++i)
            if (lowered == molletonSideName(MolletonSide(i)))
                sides |= quint8(1u << i);
        token.clear();
    };
    for (const QChar ch : trimmed)
    {
        if (ch == QLatin1Char(',') || ch == QLatin1Char(';') || ch.isSpace())
            flush();
        else
            token.append(ch);
    }
    flush();
    return sides;
}

bool molletonSideEnabled(quint8 sides, int side)
{
    return side >= 0 && side < kMolletonSideCount && (sides & (1u << side)) != 0;
}

quint8 molletonSideBit(int side)
{
    return (side >= 0 && side < kMolletonSideCount) ? quint8(1u << side) : 0;
}

QList<MolletonSurface> detectMolletonSurfaces(const Preview3DScene &scene)
{
    QList<MolletonSurface> out;
    Extent extent;
    for (const TrussPiece &truss : scene.trusses)
    {
        if (!truss.visible)
            continue;
        if (trussIsJunction(truss.type))
        {
            extent.add(truss.pos);
            continue;
        }
        const QVector3D axis = truss.rot.rotatedVector(QVector3D(1.0f, 0.0f, 0.0f));
        const double half = qMax(0.1, truss.length) * 0.5;
        extent.add(truss.pos - axis * float(half));
        extent.add(truss.pos + axis * float(half));
    }
    if (!extent.any)
        return out;

    const double minX = extent.lo.x();
    const double maxX = extent.hi.x();
    const double minY = extent.lo.y();
    const double maxY = extent.hi.y();
    const double spanX = maxX - minX;
    const double spanY = maxY - minY;
    if (spanX < 0.5 || spanY < 0.5)
        return out;

    const bool hasStage = scene.room.stageX > 0.0 && scene.room.stageY > 0.0;
    const double stageFloor = hasStage ? 0.0 : scene.room.minZ;
    const double top = extent.hi.z();
    if (top - stageFloor < 0.4)
        return out;
    const double bottom = stageFloor - kMolletonBelowStage;
    const double height = top - bottom;
    const double centerZ = (top + bottom) * 0.5;

    auto makeSurface = [&](MolletonSide side, const QVector3D &centerXY,
                           const QVector3D &tangent, const QVector3D &normal,
                           double width) {
        MolletonSurface surface;
        surface.side = side;
        surface.center = QVector3D(centerXY.x(), centerXY.y(), float(centerZ));
        surface.normal = normal;
        surface.tangent = tangent;
        surface.width = width;
        surface.height = height;
        surface.topZ = top;
        surface.bottomZ = bottom;
        surface.valid = true;
        out << surface;
    };

    const double midX = (minX + maxX) * 0.5;
    const double midY = (minY + maxY) * 0.5;
    // Front is the audience side (+Y in the 3D preview), Back (-Y),
    // Left (-X) and Right (+X). Wall planes run through the truss centrelines.
    makeSurface(MolletonSide::Front, QVector3D(float(midX), float(maxY), 0.0f),
                QVector3D(1, 0, 0), QVector3D(0, 1, 0), spanX);
    makeSurface(MolletonSide::Back, QVector3D(float(midX), float(minY), 0.0f),
                QVector3D(1, 0, 0), QVector3D(0, -1, 0), spanX);
    makeSurface(MolletonSide::Left, QVector3D(float(minX), float(midY), 0.0f),
                QVector3D(0, 1, 0), QVector3D(-1, 0, 0), spanY);
    makeSurface(MolletonSide::Right, QVector3D(float(maxX), float(midY), 0.0f),
                QVector3D(0, 1, 0), QVector3D(1, 0, 0), spanY);
    return out;
}

bool molletonSurfaceHit(const QList<MolletonSurface> &surfaces,
                        const QVector3D &origin, const QVector3D &direction,
                        int &side, double &t)
{
    const QVector3D dir = direction.normalized();
    if (dir.lengthSquared() < 1e-8f)
        return false;
    double bestT = std::numeric_limits<double>::max();
    int bestSide = -1;
    for (const MolletonSurface &surface : surfaces)
    {
        if (!surface.valid)
            continue;
        const double denom = QVector3D::dotProduct(dir, surface.normal);
        if (qAbs(denom) < 1e-6f)
            continue;
        const double hitT = QVector3D::dotProduct(surface.center - origin,
                                                  surface.normal) / denom;
        if (hitT <= 0.001 || hitT >= bestT)
            continue;
        const QVector3D hit = origin + dir * float(hitT);
        const QVector3D delta = hit - surface.center;
        const double along = QVector3D::dotProduct(delta, surface.tangent);
        if (qAbs(along) > surface.width * 0.5 + 0.03 ||
            hit.z() < float(surface.bottomZ - 0.03) ||
            hit.z() > float(surface.topZ + 0.03))
            continue;
        bestT = hitT;
        bestSide = int(surface.side);
    }
    if (bestSide < 0)
        return false;
    side = bestSide;
    t = bestT;
    return true;
}

} // namespace preview3d
