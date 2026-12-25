/*
  Q Light Controller Plus
  collisionworld.cpp
*/

#include <QtMath>

#include "collisionworld.h"
#include "collisionbuilders.h"

namespace preview3d
{

CollisionWorld::CollisionWorld()
{
}

void CollisionWorld::clear()
{
    m_prototypes.clear();
    m_prototypeKeys.clear();
    m_instances.clear();
    m_instanceIds.clear();
    m_nextInstanceId = 1;
    m_topBvh.clear();
    m_topDirty = true;
    m_meshBuilds = 0;
    m_topBuilds = 0;
}

bool CollisionWorld::addPrototype(const QString &key, const CollisionMesh &mesh)
{
    QList<CollisionTriangle> valid;
    for (const CollisionTriangle &tri : mesh.triangles)
    {
        if (!qIsFinite(tri.a.x()) || !qIsFinite(tri.a.y()) || !qIsFinite(tri.a.z()) ||
            !qIsFinite(tri.b.x()) || !qIsFinite(tri.b.y()) || !qIsFinite(tri.b.z()) ||
            !qIsFinite(tri.c.x()) || !qIsFinite(tri.c.y()) || !qIsFinite(tri.c.z()))
            continue;
        bool validNormal = false;
        triangleNormal(tri.a, tri.b, tri.c, &validNormal);
        if (!validNormal)
            continue;
        valid << tri;
    }

    Prototype proto;
    proto.key = key;
    proto.mesh.name = mesh.name;
    proto.mesh.triangles = valid;
    proto.mesh.bounds = computeMeshBounds(valid);
    QList<Aabb> bounds;
    bounds.reserve(valid.size());
    for (const CollisionTriangle &tri : valid)
    {
        Aabb b;
        b.expand(tri.a);
        b.expand(tri.b);
        b.expand(tri.c);
        bounds << b;
    }
    proto.bvh.build(bounds);
    ++m_meshBuilds;

    auto it = m_prototypeKeys.constFind(key);
    if (it != m_prototypeKeys.constEnd())
    {
        m_prototypes[it.value()] = proto;
    }
    else
    {
        m_prototypeKeys.insert(key, m_prototypes.size());
        m_prototypes << proto;
    }
    m_topDirty = true;
    return !valid.isEmpty();
}

bool CollisionWorld::hasPrototype(const QString &key) const
{
    return m_prototypeKeys.contains(key);
}

quint64 CollisionWorld::addInstance(const CollisionObjectKey &object,
                                    const QString &prototypeKey,
                                    const QQuaternion &rotation,
                                    const QVector3D &position,
                                    const QVector3D &scale,
                                    quint32 mask)
{
    if (!m_prototypeKeys.contains(prototypeKey))
        return 0;
    CollisionInstance inst;
    inst.id = m_nextInstanceId++;
    inst.object = object;
    inst.prototypeKey = prototypeKey;
    inst.rotation = rotation;
    inst.position = position;
    inst.scale = scale;
    inst.mask = mask;
    inst.visible = true;
    m_instanceIds.insert(inst.id, m_instances.size());
    m_instances << inst;
    m_topDirty = true;
    return inst.id;
}

bool CollisionWorld::updateInstanceTransform(quint64 id, const QQuaternion &rotation,
                                             const QVector3D &position,
                                             const QVector3D &scale)
{
    auto it = m_instanceIds.constFind(id);
    if (it == m_instanceIds.constEnd())
        return false;
    CollisionInstance &inst = m_instances[it.value()];
    inst.rotation = rotation;
    inst.position = position;
    inst.scale = scale;
    m_topDirty = true;
    return true;
}

bool CollisionWorld::updateInstanceMask(quint64 id, quint32 mask)
{
    auto it = m_instanceIds.constFind(id);
    if (it == m_instanceIds.constEnd())
        return false;
    m_instances[it.value()].mask = mask;
    return true;
}

bool CollisionWorld::setInstanceVisible(quint64 id, bool visible)
{
    auto it = m_instanceIds.constFind(id);
    if (it == m_instanceIds.constEnd())
        return false;
    m_instances[it.value()].visible = visible;
    m_topDirty = true;
    return true;
}

bool CollisionWorld::removeInstance(quint64 id)
{
    auto it = m_instanceIds.constFind(id);
    if (it == m_instanceIds.constEnd())
        return false;
    m_instances.removeAt(it.value());
    m_instanceIds.clear();
    for (int i = 0; i < m_instances.size(); ++i)
        m_instanceIds.insert(m_instances.at(i).id, i);
    m_topDirty = true;
    return true;
}

QVector3D CollisionWorld::toLocalPoint(const CollisionInstance &instance,
                                       const QVector3D &world) const
{
    const QVector3D v = instance.rotation.conjugated().rotatedVector(world - instance.position);
    auto sv = [](float s) { return qAbs(s) < 1e-6f ? 1.0f : s; };
    return QVector3D(v.x() / sv(instance.scale.x()),
                     v.y() / sv(instance.scale.y()),
                     v.z() / sv(instance.scale.z()));
}

QVector3D CollisionWorld::toLocalDirection(const CollisionInstance &instance,
                                           const QVector3D &worldDir) const
{
    const QVector3D v = instance.rotation.conjugated().rotatedVector(worldDir);
    auto sv = [](float s) { return qAbs(s) < 1e-6f ? 1.0f : s; };
    return QVector3D(v.x() / sv(instance.scale.x()),
                     v.y() / sv(instance.scale.y()),
                     v.z() / sv(instance.scale.z()));
}

Aabb CollisionWorld::instanceBounds(const CollisionInstance &instance) const
{
    Aabb result;
    auto it = m_prototypeKeys.constFind(instance.prototypeKey);
    if (it == m_prototypeKeys.constEnd())
        return result;
    const Aabb local = m_prototypes.at(it.value()).mesh.bounds;
    if (!local.valid())
        return result;
    const float xs[2] = { local.min.x(), local.max.x() };
    const float ys[2] = { local.min.y(), local.max.y() };
    const float zs[2] = { local.min.z(), local.max.z() };
    for (float x : xs)
    {
        for (float y : ys)
        {
            for (float z : zs)
            {
                const QVector3D localPoint(x * instance.scale.x(),
                                           y * instance.scale.y(),
                                           z * instance.scale.z());
                result.expand(instance.position +
                              instance.rotation.rotatedVector(localPoint));
            }
        }
    }
    return result;
}

CollisionWorld::InstanceWorld CollisionWorld::instanceWorld(
        const CollisionInstance &instance, const QVector3D &origin,
        const QVector3D &direction) const
{
    InstanceWorld out;
    const Aabb bounds = instanceBounds(instance);
    if (!bounds.valid())
        return out;
    out.worldBounds = bounds;
    out.localOrigin = toLocalPoint(instance, origin);
    out.localDirection = toLocalDirection(instance, direction);
    out.valid = true;
    return out;
}

void CollisionWorld::ensureTopLevel() const
{
    if (!m_topDirty)
        return;
    QList<Aabb> bounds;
    bounds.reserve(m_instances.size());
    for (const CollisionInstance &inst : m_instances)
    {
        Aabb b;
        if (inst.visible)
            b = instanceBounds(inst);
        bounds << b;
    }
    m_topBvh.build(bounds);
    m_topDirty = false;
    ++m_topBuilds;
}

bool CollisionWorld::instanceAllowed(const CollisionInstance &instance,
                                     const CollisionQuery &query) const
{
    if (!instance.visible)
        return false;
    if ((instance.mask & query.mask) == 0)
        return false;
    if (query.ignoreFixtureId >= 0 &&
        instance.object.type == CollisionObjectType::Fixture &&
        instance.object.id == query.ignoreFixtureId)
        return false;
    for (const CollisionObjectKey &key : query.ignoreObjects)
    {
        if (instance.object == key)
            return false;
    }
    return true;
}

bool CollisionWorld::closestHitImpl(const QVector3D &origin, const QVector3D &direction,
                                    const CollisionQuery &query, bool bruteForce,
                                    CollisionHit &hit) const
{
    ensureTopLevel();
    hit = CollisionHit();
    double bestT = query.maxDistance;
    const QVector3D invDir = Bvh::safeInv(direction);
    bool found = false;

    auto testInstance = [&](int instanceIndex, double) -> bool {
        const CollisionInstance &inst = m_instances.at(instanceIndex);
        if (!instanceAllowed(inst, query))
            return false;
        auto protoIt = m_prototypeKeys.constFind(inst.prototypeKey);
        if (protoIt == m_prototypeKeys.constEnd())
            return false;
        const Prototype &proto = m_prototypes.at(protoIt.value());
        const InstanceWorld iw = instanceWorld(inst, origin, direction);
        if (!iw.valid)
            return false;
        if (!Bvh::rayAabb(origin, invDir, iw.worldBounds, bestT))
            return false;

        auto testTriangle = [&](int triIndex) {
            const CollisionTriangle &tri = proto.mesh.triangles.at(triIndex);
            if (!materialOccludes(tri.material, query.includeBlended))
                return;
            if (tri.material == CollisionMaterial::Emissive && !query.includeEmissive)
                return;
            double t = 0.0;
            if (!rayTriangle(iw.localOrigin, iw.localDirection, tri, bestT, t))
                return;
            bestT = t;
            found = true;
            hit.hit = true;
            hit.t = t;
            hit.point = origin + direction * float(t);
            bool validNormal = false;
            const QVector3D localNormal = triangleNormal(tri.a, tri.b, tri.c, &validNormal);
            auto sv = [](float s) { return qAbs(s) < 1e-6f ? 1.0f : s; };
            const QVector3D scaledNormal(localNormal.x() / sv(inst.scale.x()),
                                         localNormal.y() / sv(inst.scale.y()),
                                         localNormal.z() / sv(inst.scale.z()));
            hit.normal = inst.rotation.rotatedVector(scaledNormal).normalized();
            hit.object = inst.object;
            hit.material = tri.material;
            hit.triangleIndex = triIndex;
            hit.prototypeKey = inst.prototypeKey;
            hit.instanceId = inst.id;
        };

        if (bruteForce)
        {
            for (int i = 0; i < proto.mesh.triangles.size(); ++i)
                testTriangle(i);
        }
        else
        {
            proto.bvh.intersect(iw.localOrigin, iw.localDirection, bestT,
                                [&](int index, double) {
                testTriangle(index);
                return false;
            });
        }
        return false;
    };

    if (bruteForce)
    {
        for (int i = 0; i < m_instances.size(); ++i)
            testInstance(i, 0.0);
    }
    else
    {
        m_topBvh.intersect(origin, direction, query.maxDistance,
                           [&](int index, double) {
            return testInstance(index, 0.0);
        });
    }
    return found;
}

bool CollisionWorld::anyHitImpl(const QVector3D &origin, const QVector3D &direction,
                                const CollisionQuery &query, bool bruteForce) const
{
    ensureTopLevel();
    const QVector3D invDir = Bvh::safeInv(direction);

    auto testInstance = [&](int instanceIndex) -> bool {
        const CollisionInstance &inst = m_instances.at(instanceIndex);
        if (!instanceAllowed(inst, query))
            return false;
        auto protoIt = m_prototypeKeys.constFind(inst.prototypeKey);
        if (protoIt == m_prototypeKeys.constEnd())
            return false;
        const Prototype &proto = m_prototypes.at(protoIt.value());
        const InstanceWorld iw = instanceWorld(inst, origin, direction);
        if (!iw.valid)
            return false;
        if (!Bvh::rayAabb(origin, invDir, iw.worldBounds, query.maxDistance))
            return false;

        auto testTriangle = [&](int triIndex) -> bool {
            const CollisionTriangle &tri = proto.mesh.triangles.at(triIndex);
            if (!materialOccludes(tri.material, query.includeBlended))
                return false;
            if (tri.material == CollisionMaterial::Emissive && !query.includeEmissive)
                return false;
            double t = 0.0;
            return rayTriangle(iw.localOrigin, iw.localDirection, tri,
                               query.maxDistance, t);
        };

        if (bruteForce)
        {
            for (int i = 0; i < proto.mesh.triangles.size(); ++i)
                if (testTriangle(i))
                    return true;
            return false;
        }
        return proto.bvh.intersect(iw.localOrigin, iw.localDirection, query.maxDistance,
                                   [&](int index, double) { return testTriangle(index); });
    };

    if (bruteForce)
    {
        for (int i = 0; i < m_instances.size(); ++i)
            if (testInstance(i))
                return true;
        return false;
    }
    return m_topBvh.intersect(origin, direction, query.maxDistance,
                              [&](int index, double) { return testInstance(index); });
}

CollisionHit CollisionWorld::closestHit(const QVector3D &origin, const QVector3D &direction,
                                        const CollisionQuery &query) const
{
    CollisionHit hit;
    closestHitImpl(origin, direction, query, false, hit);
    return hit;
}

bool CollisionWorld::anyHit(const QVector3D &origin, const QVector3D &direction,
                            const CollisionQuery &query) const
{
    return anyHitImpl(origin, direction, query, false);
}

CollisionHit CollisionWorld::closestHitBruteForce(const QVector3D &origin,
                                                  const QVector3D &direction,
                                                  const CollisionQuery &query) const
{
    CollisionHit hit;
    closestHitImpl(origin, direction, query, true, hit);
    return hit;
}

bool CollisionWorld::anyHitBruteForce(const QVector3D &origin, const QVector3D &direction,
                                      const CollisionQuery &query) const
{
    return anyHitImpl(origin, direction, query, true);
}

Aabb CollisionWorld::worldBounds() const
{
    ensureTopLevel();
    Aabb result;
    for (const CollisionInstance &inst : m_instances)
    {
        if (inst.visible)
            result.expand(instanceBounds(inst));
    }
    return result;
}

} // namespace preview3d
