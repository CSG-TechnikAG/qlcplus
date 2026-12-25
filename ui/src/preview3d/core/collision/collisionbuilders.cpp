/*
  Q Light Controller Plus
  collisionbuilders.cpp
*/

#include <QtMath>

#include "collisionbuilders.h"
#include "collisionworld.h"

namespace preview3d
{

namespace
{

float safeSize(float v)
{
    return (qIsFinite(v) && v > 0.01f) ? v : 0.25f;
}

QString vecKey(const QVector3D &v)
{
    return QString::number(double(v.x()), 'f', 3) + QLatin1Char(':') +
           QString::number(double(v.y()), 'f', 3) + QLatin1Char(':') +
           QString::number(double(v.z()), 'f', 3);
}

} // namespace

CollisionMesh makeBoxMesh(const QString &name, const QVector3D &min,
                          const QVector3D &max, CollisionMaterial material)
{
    CollisionMesh mesh;
    mesh.name = name;
    if (!qIsFinite(min.x()) || !qIsFinite(min.y()) || !qIsFinite(min.z()) ||
        !qIsFinite(max.x()) || !qIsFinite(max.y()) || !qIsFinite(max.z()))
        return mesh;
    const QVector3D lo(qMin(min.x(), max.x()), qMin(min.y(), max.y()), qMin(min.z(), max.z()));
    const QVector3D hi(qMax(min.x(), max.x()), qMax(min.y(), max.y()), qMax(min.z(), max.z()));

    const QVector3D v[8] = {
        QVector3D(lo.x(), lo.y(), lo.z()), QVector3D(hi.x(), lo.y(), lo.z()),
        QVector3D(hi.x(), hi.y(), lo.z()), QVector3D(lo.x(), hi.y(), lo.z()),
        QVector3D(lo.x(), lo.y(), hi.z()), QVector3D(hi.x(), lo.y(), hi.z()),
        QVector3D(hi.x(), hi.y(), hi.z()), QVector3D(lo.x(), hi.y(), hi.z())
    };
    static const int faces[12][3] = {
        {0, 3, 2}, {0, 2, 1}, {4, 5, 6}, {4, 6, 7},
        {0, 1, 5}, {0, 5, 4}, {3, 7, 6}, {3, 6, 2},
        {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}
    };
    for (const auto &face : faces)
    {
        CollisionTriangle tri;
        tri.a = v[face[0]];
        tri.b = v[face[1]];
        tri.c = v[face[2]];
        tri.material = material;
        tri.doubleSided = true;
        mesh.triangles << tri;
    }
    mesh.bounds = computeMeshBounds(mesh.triangles);
    return mesh;
}

CollisionMesh makeRoomMesh(const RoomBounds &bounds)
{
    return makeBoxMesh(QStringLiteral("room"),
                       QVector3D(float(bounds.minX), float(bounds.minY), float(bounds.minZ)),
                       QVector3D(float(bounds.maxX), float(bounds.maxY), float(bounds.maxZ)),
                       CollisionMaterial::Opaque);
}

CollisionMesh makeStageMesh(const RoomBounds &bounds)
{
    if (bounds.stageX <= 0.0 || bounds.stageY <= 0.0)
        return CollisionMesh();
    const double z0 = qMin(bounds.minZ, -0.05);
    return makeBoxMesh(QStringLiteral("stage"),
                       QVector3D(0.0f, 0.0f, float(z0)),
                       QVector3D(float(bounds.stageX), float(bounds.stageY), 0.0f),
                       CollisionMaterial::Opaque);
}

QString trussPrototypeKey(const TrussPiece &truss)
{
    return QStringLiteral("truss:%1:%2:%3:%4:%5:%6:%7")
            .arg(int(truss.type)).arg(int(truss.profile))
            .arg(truss.length, 0, 'f', 3)
            .arg(truss.width, 0, 'f', 3)
            .arg(truss.height, 0, 'f', 3)
            .arg(truss.bayLength, 0, 'f', 3);
}

CollisionMesh makeTrussMesh(const TrussPiece &truss)
{
    CollisionMesh mesh;
    mesh.name = trussPrototypeKey(truss);
    const double w = qMax(0.05, truss.width);
    const double h = qMax(0.05, truss.height);
    const QList<TrussSegmentData> segments =
            trussSegments(truss.type, truss.profile, truss.length, w, h,
                          truss.bayLength, QQuaternion(), QVector3D());

    for (const TrussSegmentData &seg : segments)
    {
        const QVector3D delta = seg.b - seg.a;
        const double len = delta.length();
        if (len < 1e-5 || !qIsFinite(len))
            continue;
        const QVector3D dir = delta / float(len);
        const QVector3D ref = (qAbs(dir.z()) > 0.9f) ? QVector3D(0, 1, 0)
                                                     : QVector3D(0, 0, 1);
        const QVector3D u = QVector3D::crossProduct(dir, ref).normalized();
        const QVector3D v = QVector3D::crossProduct(dir, u).normalized();
        const double radius = seg.chord ? qMax(0.02, qMin(w, h) * 0.08)
                                        : qMax(0.012, qMin(w, h) * 0.04);
        const QVector3D cornersA[4] = {
            seg.a + (u + v) * float(radius), seg.a + (u - v) * float(radius),
            seg.a + (-u - v) * float(radius), seg.a + (-u + v) * float(radius)
        };
        const QVector3D cornersB[4] = {
            seg.b + (u + v) * float(radius), seg.b + (u - v) * float(radius),
            seg.b + (-u - v) * float(radius), seg.b + (-u + v) * float(radius)
        };
        for (int i = 0; i < 4; ++i)
        {
            const int j = (i + 1) % 4;
            CollisionTriangle t1;
            t1.a = cornersA[i]; t1.b = cornersB[i]; t1.c = cornersB[j];
            t1.material = CollisionMaterial::Opaque;
            CollisionTriangle t2;
            t2.a = cornersA[i]; t2.b = cornersB[j]; t2.c = cornersA[j];
            t2.material = CollisionMaterial::Opaque;
            mesh.triangles << t1 << t2;
        }
    }
    mesh.bounds = computeMeshBounds(mesh.triangles);
    return mesh;
}

QString fixturePrototypeKey(const FixtureDescriptor &descriptor)
{
    return QStringLiteral("fixture:%1:%2:%3")
            .arg(int(descriptor.visualType))
            .arg(int(descriptor.fixtureType))
            .arg(vecKey(descriptor.size));
}

CollisionMesh makeFixtureBodyMesh(const FixtureDescriptor &descriptor)
{
    const QVector3D half(safeSize(descriptor.size.x()) * 0.5f,
                         safeSize(descriptor.size.y()) * 0.5f,
                         safeSize(descriptor.size.z()) * 0.5f);
    return makeBoxMesh(fixturePrototypeKey(descriptor), -half, half,
                       CollisionMaterial::Opaque);
}

CollisionMesh collisionMeshFromTriangles(const QString &name,
                                         const QList<CollisionTriangle> &source,
                                         bool includeBlended)
{
    CollisionMesh mesh;
    mesh.name = name;
    for (const CollisionTriangle &tri : source)
    {
        if (!materialOccludes(tri.material, includeBlended))
            continue;
        if (!qIsFinite(tri.a.x()) || !qIsFinite(tri.a.y()) || !qIsFinite(tri.a.z()) ||
            !qIsFinite(tri.b.x()) || !qIsFinite(tri.b.y()) || !qIsFinite(tri.b.z()) ||
            !qIsFinite(tri.c.x()) || !qIsFinite(tri.c.y()) || !qIsFinite(tri.c.z()))
            continue;
        bool validNormal = false;
        triangleNormal(tri.a, tri.b, tri.c, &validNormal);
        if (!validNormal)
            continue;
        mesh.triangles << tri;
    }
    mesh.bounds = computeMeshBounds(mesh.triangles);
    return mesh;
}

void CollisionWorld::addRoom(const RoomBounds &bounds)
{
    if (!hasPrototype(QStringLiteral("room")))
        addPrototype(QStringLiteral("room"), makeRoomMesh(bounds));
    addInstance(CollisionObjectKey{ CollisionObjectType::Room, 0, 0 },
                QStringLiteral("room"), QQuaternion(), QVector3D());
}

void CollisionWorld::addStage(const RoomBounds &bounds)
{
    if (bounds.stageX <= 0.0 || bounds.stageY <= 0.0)
        return;
    if (!hasPrototype(QStringLiteral("stage")))
        addPrototype(QStringLiteral("stage"), makeStageMesh(bounds));
    addInstance(CollisionObjectKey{ CollisionObjectType::Stage, 0, 0 },
                QStringLiteral("stage"), QQuaternion(), QVector3D());
}

void CollisionWorld::addRoomStage(const RoomBounds &bounds)
{
    addRoom(bounds);
    addStage(bounds);
}

void CollisionWorld::addEnvironment(const EnvironmentDesc &environment,
                                    const RoomBounds &bounds,
                                    const ImportedModel &model)
{
    const QString key = QStringLiteral("environment:%1:%2:%3:%4:%5:%6:%7:%8:%9:%10:%11")
            .arg(environment.sourceHash)
            .arg(QString::number(double(environment.dimensions.x()), 'f', 4))
            .arg(QString::number(double(environment.dimensions.y()), 'f', 4))
            .arg(QString::number(double(environment.dimensions.z()), 'f', 4))
            .arg(QString::number(double(environment.offset.x()), 'f', 4))
            .arg(QString::number(double(environment.offset.y()), 'f', 4))
            .arg(QString::number(double(environment.offset.z()), 'f', 4))
            .arg(QString::number(environment.yaw, 'f', 4))
            .arg(QString::number(double(bounds.centerX()), 'f', 4))
            .arg(QString::number(double(bounds.centerY()), 'f', 4))
            .arg(QString::number(double(bounds.minZ), 'f', 4));
    if (!hasPrototype(key))
    {
        const CollisionMesh mesh = model.worldCollisionMesh(environment, bounds);
        if (mesh.triangles.isEmpty())
            return;
        addPrototype(key, mesh);
    }
    addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 0, 0 },
                key, QQuaternion(), QVector3D());
}

quint64 CollisionWorld::addTruss(const TrussPiece &truss)
{
    const QString key = trussPrototypeKey(truss);
    if (!hasPrototype(key))
        addPrototype(key, makeTrussMesh(truss));
    const quint64 id = addInstance(CollisionObjectKey{ CollisionObjectType::Truss, truss.id, 0 },
                                   key, truss.rot, truss.pos);
    if (id != 0 && !truss.visible)
        setInstanceVisible(id, false);
    return id;
}

quint64 CollisionWorld::addFixture(const FixtureDescriptor &descriptor,
                                   const FixturePlacement &placement)
{
    const QString key = fixturePrototypeKey(descriptor);
    if (!hasPrototype(key))
        addPrototype(key, makeFixtureBodyMesh(descriptor));
    const int fixtureId = int(placement.key.fixtureId ? placement.key.fixtureId
                                                      : descriptor.fixtureId);
    const QQuaternion rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), placement.yaw)
                          * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), placement.pitch);
    const quint64 id = addInstance(
                CollisionObjectKey{ CollisionObjectType::Fixture, fixtureId,
                                    placement.key.linkedIndex },
                key, rot, placement.pos);
    if (id != 0 && !placement.visible)
        setInstanceVisible(id, false);
    return id;
}

} // namespace preview3d
