/*
  Q Light Controller Plus
  collisionmesh.cpp
*/

#include <QtMath>

#include "collisionmesh.h"

namespace preview3d
{

Aabb computeMeshBounds(const QList<CollisionTriangle> &triangles)
{
    Aabb bounds;
    for (const CollisionTriangle &tri : triangles)
    {
        bounds.expand(tri.a);
        bounds.expand(tri.b);
        bounds.expand(tri.c);
    }
    return bounds;
}

QVector3D triangleNormal(const QVector3D &a, const QVector3D &b,
                         const QVector3D &c, bool *valid)
{
    const QVector3D n = QVector3D::crossProduct(b - a, c - a);
    const bool ok = qIsFinite(n.x()) && qIsFinite(n.y()) && qIsFinite(n.z()) &&
                    n.lengthSquared() > 1e-16f;
    if (valid)
        *valid = ok;
    return ok ? n.normalized() : QVector3D(0.0f, 0.0f, 1.0f);
}

bool rayTriangle(const QVector3D &origin, const QVector3D &direction,
                 const CollisionTriangle &tri, double maxDistance,
                 double &tOut)
{
    // Double-precision Moller-Trumbore for robust grazing hits.
    const double ox = origin.x(), oy = origin.y(), oz = origin.z();
    const double dx = direction.x(), dy = direction.y(), dz = direction.z();
    const double ax = tri.a.x(), ay = tri.a.y(), az = tri.a.z();
    const double e1x = double(tri.b.x()) - ax;
    const double e1y = double(tri.b.y()) - ay;
    const double e1z = double(tri.b.z()) - az;
    const double e2x = double(tri.c.x()) - ax;
    const double e2y = double(tri.c.y()) - ay;
    const double e2z = double(tri.c.z()) - az;

    const double px = dy * e2z - dz * e2y;
    const double py = dz * e2x - dx * e2z;
    const double pz = dx * e2y - dy * e2x;
    const double det = e1x * px + e1y * py + e1z * pz;
    if (qAbs(det) < 1e-12)
        return false;

    const double invDet = 1.0 / det;
    const double tx = ox - ax;
    const double ty = oy - ay;
    const double tz = oz - az;
    const double u = (tx * px + ty * py + tz * pz) * invDet;
    if (u < 0.0 || u > 1.0)
        return false;

    const double qx = ty * e1z - tz * e1y;
    const double qy = tz * e1x - tx * e1z;
    const double qz = tx * e1y - ty * e1x;
    const double v = (dx * qx + dy * qy + dz * qz) * invDet;
    if (v < 0.0 || u + v > 1.0000001)
        return false;

    if (!tri.doubleSided)
    {
        // Front face when the ray opposes the geometric normal (det > 0).
        if (det < 0.0)
            return false;
    }

    const double t = (e2x * qx + e2y * qy + e2z * qz) * invDet;
    if (t <= 1e-7 || t >= maxDistance)
        return false;
    if (!qIsFinite(t))
        return false;
    tOut = t;
    return true;
}

} // namespace preview3d
