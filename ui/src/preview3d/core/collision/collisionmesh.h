/*
  Q Light Controller Plus
  collisionmesh.h

  Shared triangle collision geometry types used by the CPU BVH, CPU beam
  previews, and (in the renderer) GPU acceleration structures.
*/

#ifndef COLLISIONMESH_H
#define COLLISIONMESH_H

#include <QList>
#include <QString>
#include <QVector3D>
#include <QtGlobal>

#include "bvh.h"

namespace preview3d
{

enum class CollisionObjectType : quint8
{
    Room = 0,
    Stage,
    Environment,
    Truss,
    Fixture,
    Other,
    Molleton
};

struct CollisionObjectKey
{
    CollisionObjectType type = CollisionObjectType::Other;
    int id = 0;
    int subPart = 0;

    bool operator==(const CollisionObjectKey &o) const
    {
        return type == o.type && id == o.id && subPart == o.subPart;
    }
    bool operator!=(const CollisionObjectKey &o) const { return !(*this == o); }
};

inline uint qHash(const CollisionObjectKey &k, uint seed = 0)
{
    return ::qHash(int(k.type), seed) ^
           (::qHash(k.id, seed + 11) << 1) ^
           (::qHash(k.subPart, seed + 23) << 2);
}

enum class CollisionMaterial : quint8
{
    Opaque = 0,
    Masked,     // alpha-masked (alpha test): occludes
    Blended,    // alpha-blended: does not occlude by default
    Emissive,
    Glass       // transparent/refractive: does not occlude by default
};

inline bool materialOccludes(CollisionMaterial material, bool includeBlended)
{
    if (material == CollisionMaterial::Opaque ||
        material == CollisionMaterial::Masked ||
        material == CollisionMaterial::Emissive)
        return true;
    return includeBlended && (material == CollisionMaterial::Blended ||
                              material == CollisionMaterial::Glass);
}

struct CollisionTriangle
{
    QVector3D a;
    QVector3D b;
    QVector3D c;
    bool doubleSided = true;
    CollisionMaterial material = CollisionMaterial::Opaque;
};

struct CollisionMesh
{
    QString name;
    QList<CollisionTriangle> triangles;
    Aabb bounds;
};

Aabb computeMeshBounds(const QList<CollisionTriangle> &triangles);
QVector3D triangleNormal(const QVector3D &a, const QVector3D &b,
                         const QVector3D &c, bool *valid = nullptr);

bool rayTriangle(const QVector3D &origin, const QVector3D &direction,
                 const CollisionTriangle &tri, double maxDistance,
                 double &tOut);

} // namespace preview3d

#endif // COLLISIONMESH_H
