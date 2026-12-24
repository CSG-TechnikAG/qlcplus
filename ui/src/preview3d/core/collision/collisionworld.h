/*
  Q Light Controller Plus
  collisionworld.h

  Authoritative CPU collision world: one BVH per mesh prototype plus a
  top-level BVH over instances. Instance transforms update without rebuilding
  meshes.
*/

#ifndef COLLISIONWORLD_H
#define COLLISIONWORLD_H

#include <QHash>
#include <QList>
#include <QQuaternion>
#include <QString>
#include <QVector3D>
#include <limits>

#include "bvh.h"
#include "collisionmesh.h"
#include "environment/importedmodel.h"
#include "lighting/fixturedescriptor.h"
#include "scene/preview3dscene.h"

namespace preview3d
{

struct CollisionInstance
{
    quint64 id = 0;
    CollisionObjectKey object;
    QString prototypeKey;
    QQuaternion rotation;
    QVector3D position;
    QVector3D scale = QVector3D(1.0f, 1.0f, 1.0f);
    quint32 mask = 0xFFFFFFFFu;
    bool visible = true;
};

struct CollisionQuery
{
    double maxDistance = std::numeric_limits<double>::infinity();
    quint32 mask = 0xFFFFFFFFu;
    int ignoreFixtureId = -1;
    QList<CollisionObjectKey> ignoreObjects;
    bool includeBlended = false;
    bool includeEmissive = true;
};

struct CollisionHit
{
    bool hit = false;
    double t = 0.0;
    QVector3D point;
    QVector3D normal;
    CollisionObjectKey object;
    CollisionMaterial material = CollisionMaterial::Opaque;
    int triangleIndex = -1;
    QString prototypeKey;
    quint64 instanceId = 0;
};

class CollisionWorld
{
public:
    CollisionWorld();

    void clear();

    bool addPrototype(const QString &key, const CollisionMesh &mesh);
    bool hasPrototype(const QString &key) const;
    int prototypeCount() const { return m_prototypes.size(); }

    quint64 addInstance(const CollisionObjectKey &object, const QString &prototypeKey,
                        const QQuaternion &rotation, const QVector3D &position,
                        const QVector3D &scale = QVector3D(1.0f, 1.0f, 1.0f),
                        quint32 mask = 0xFFFFFFFFu);

    bool updateInstanceTransform(quint64 id, const QQuaternion &rotation,
                                 const QVector3D &position,
                                 const QVector3D &scale);
    bool updateInstanceMask(quint64 id, quint32 mask);
    bool setInstanceVisible(quint64 id, bool visible);
    bool removeInstance(quint64 id);
    const QList<CollisionInstance> &instances() const { return m_instances; }

    CollisionHit closestHit(const QVector3D &origin, const QVector3D &direction,
                            const CollisionQuery &query = CollisionQuery()) const;
    bool anyHit(const QVector3D &origin, const QVector3D &direction,
                const CollisionQuery &query = CollisionQuery()) const;

    CollisionHit closestHitBruteForce(const QVector3D &origin, const QVector3D &direction,
                                      const CollisionQuery &query = CollisionQuery()) const;
    bool anyHitBruteForce(const QVector3D &origin, const QVector3D &direction,
                          const CollisionQuery &query = CollisionQuery()) const;

    int meshBuildCount() const { return m_meshBuilds; }
    int topLevelBuildCount() const { return m_topBuilds; }
    Aabb worldBounds() const;

    /** Builders for the built-in scene geometry (implemented in collisionbuilders.cpp). */
    void addRoomStage(const RoomBounds &bounds);
    void addRoom(const RoomBounds &bounds);
    void addStage(const RoomBounds &bounds);
    void addEnvironment(const EnvironmentDesc &environment, const RoomBounds &bounds,
                        const ImportedModel &model);
    quint64 addTruss(const TrussPiece &truss);
    quint64 addFixture(const FixtureDescriptor &descriptor,
                       const FixturePlacement &placement);

private:
    struct Prototype
    {
        QString key;
        CollisionMesh mesh;
        Bvh bvh;
    };

    struct InstanceWorld
    {
        Aabb worldBounds;
        QVector3D localOrigin;
        QVector3D localDirection;
        bool valid = false;
    };

    void ensureTopLevel() const;
    bool instanceAllowed(const CollisionInstance &instance,
                         const CollisionQuery &query) const;
    QVector3D toLocalPoint(const CollisionInstance &instance,
                           const QVector3D &world) const;
    QVector3D toLocalDirection(const CollisionInstance &instance,
                               const QVector3D &worldDir) const;
    InstanceWorld instanceWorld(const CollisionInstance &instance,
                                const QVector3D &origin,
                                const QVector3D &direction) const;
    Aabb instanceBounds(const CollisionInstance &instance) const;
    bool closestHitImpl(const QVector3D &origin, const QVector3D &direction,
                        const CollisionQuery &query, bool bruteForce,
                        CollisionHit &hit) const;
    bool anyHitImpl(const QVector3D &origin, const QVector3D &direction,
                    const CollisionQuery &query, bool bruteForce) const;

    QList<Prototype> m_prototypes;
    QHash<QString, int> m_prototypeKeys;
    QList<CollisionInstance> m_instances;
    QHash<quint64, int> m_instanceIds;
    quint64 m_nextInstanceId = 1;

    mutable Bvh m_topBvh;
    mutable bool m_topDirty = true;
    mutable int m_meshBuilds = 0;
    mutable int m_topBuilds = 0;
};

} // namespace preview3d

#endif // COLLISIONWORLD_H
