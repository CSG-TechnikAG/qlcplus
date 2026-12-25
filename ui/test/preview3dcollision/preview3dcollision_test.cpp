/*
  Q Light Controller Plus
  preview3dcollision_test.cpp
*/

#include <QtTest>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <cmath>
#include <limits>

#include "preview3dcollision_test.h"
#include "collision/bvh.h"
#include "collision/collisionmesh.h"
#include "collision/collisionbuilders.h"
#include "collision/collisionworld.h"

using namespace preview3d;

namespace
{

QVector3D randomUnitVector(QRandomGenerator &rng)
{
    const float z = float(rng.generateDouble() * 2.0 - 1.0);
    const double a = rng.generateDouble() * 2.0 * M_PI;
    const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return QVector3D(float(r * std::cos(a)), float(r * std::sin(a)), z);
}

QVector3D randomPoint(QRandomGenerator &rng, const QVector3D &min, const QVector3D &max)
{
    return QVector3D(float(min.x() + (max.x() - min.x()) * rng.generateDouble()),
                     float(min.y() + (max.y() - min.y()) * rng.generateDouble()),
                     float(min.z() + (max.z() - min.z()) * rng.generateDouble()));
}

CollisionTriangle makeTri(const QVector3D &a, const QVector3D &b, const QVector3D &c,
                          CollisionMaterial mat = CollisionMaterial::Opaque,
                          bool doubleSided = true)
{
    CollisionTriangle t;
    t.a = a; t.b = b; t.c = c;
    t.material = mat;
    t.doubleSided = doubleSided;
    return t;
}

CollisionMesh makeIcoSphere(float radius, const QVector3D &center)
{
    // Simple octahedron (8 triangles) enough to exercise the BVH.
    CollisionMesh mesh;
    const QVector3D p[6] = {
        center + QVector3D(radius, 0, 0), center + QVector3D(-radius, 0, 0),
        center + QVector3D(0, radius, 0), center + QVector3D(0, -radius, 0),
        center + QVector3D(0, 0, radius), center + QVector3D(0, 0, -radius)
    };
    static const int faces[8][3] = {
        {0, 2, 4}, {2, 1, 4}, {1, 3, 4}, {3, 0, 4},
        {2, 0, 5}, {1, 2, 5}, {3, 1, 5}, {0, 3, 5}
    };
    for (const auto &f : faces)
        mesh.triangles << makeTri(p[f[0]], p[f[1]], p[f[2]]);
    mesh.bounds = computeMeshBounds(mesh.triangles);
    return mesh;
}

} // namespace

void Preview3DCollision_Test::bvhMatchesBruteForceRandomRays()
{
    CollisionWorld world;
    QVERIFY(world.addPrototype("box", makeBoxMesh("box", QVector3D(-0.6f, -0.4f, -0.3f),
                                                  QVector3D(0.6f, 0.4f, 0.3f))));
    QVERIFY(world.addPrototype("octa", makeIcoSphere(0.75f, QVector3D())));
    const QQuaternion r1 = QQuaternion::fromAxisAndAngle(QVector3D(0.3f, 0.8f, 0.5f).normalized(), 37.0f);
    const QQuaternion r2 = QQuaternion::fromAxisAndAngle(QVector3D(0.1f, -0.2f, 0.9f).normalized(), -63.0f);
    QVERIFY(world.addInstance(CollisionObjectKey{ CollisionObjectType::Truss, 1, 0 },
                              "box", r1, QVector3D(1.0f, 2.0f, 3.0f),
                              QVector3D(1.0f, 2.0f, 0.5f)) != 0);
    QVERIFY(world.addInstance(CollisionObjectKey{ CollisionObjectType::Fixture, 2, 0 },
                              "octa", r2, QVector3D(-2.0f, 0.0f, 1.0f),
                              QVector3D(1.5f, 1.0f, 0.8f)) != 0);

    QRandomGenerator rng(0xC0FFEEu);
    int hits = 0;
    int misses = 0;
    const int rayCount = 100000;
    for (int i = 0; i < rayCount; ++i)
    {
        QVector3D origin;
        const int mode = i % 4;
        if (mode == 0)
            origin = randomPoint(rng, QVector3D(-6, -6, -3), QVector3D(6, 6, 6));
        else if (mode == 1)
            origin = randomPoint(rng, QVector3D(-0.5f, 1.6f, 2.6f), QVector3D(0.5f, 2.4f, 3.4f)); // inside box
        else if (mode == 2)
            origin = randomPoint(rng, QVector3D(-2.5f, -0.5f, 0.5f), QVector3D(-1.5f, 0.5f, 1.5f)); // inside octa
        else
            origin = QVector3D(0.0f, 2.0f, 3.0f) + randomUnitVector(rng) * 4.0f;

        QVector3D dir = randomUnitVector(rng);
        if ((i % 37) == 0)
        {
            // Grazing direction almost parallel to a box face.
            dir = QVector3D(1.0f, 0.0f, 1e-5f).normalized();
        }
        CollisionQuery query;
        if ((i % 23) == 0)
            query.ignoreFixtureId = 2;
        if ((i % 41) == 0)
            query.mask = 1; // instances still have all mask bits
        if ((i % 101) == 0)
            query.maxDistance = 2.5;

        const CollisionHit fast = world.closestHit(origin, dir, query);
        const CollisionHit ref = world.closestHitBruteForce(origin, dir, query);
        QCOMPARE(fast.hit, ref.hit);
        if (fast.hit)
        {
            ++hits;
            QVERIFY2(qAbs(fast.t - ref.t) < 1e-3,
                     qPrintable(QString("ray %1: BVH t=%2 brute t=%3")
                                .arg(i).arg(fast.t).arg(ref.t)));
            QCOMPARE(fast.object, ref.object);
            QCOMPARE(fast.material, ref.material);
            QVERIFY(qIsFinite(fast.normal.x()) && qIsFinite(fast.normal.y()) &&
                    qIsFinite(fast.normal.z()));
            QVERIFY(qAbs(fast.normal.length() - 1.0f) < 0.02f);
        }
        else
        {
            ++misses;
        }
        QCOMPARE(world.anyHit(origin, dir, query),
                 world.anyHitBruteForce(origin, dir, query));
        QCOMPARE(world.anyHit(origin, dir, query), fast.hit);
    }
    QVERIFY(hits > 1000);
    QVERIFY(misses > 1000);
}

void Preview3DCollision_Test::instanceUpdateWithoutMeshRebuild()
{
    CollisionWorld world;
    QVERIFY(world.addPrototype("box", makeBoxMesh("box", QVector3D(-0.5f, -0.5f, -0.5f),
                                                  QVector3D(0.5f, 0.5f, 0.5f))));
    const quint64 id = world.addInstance(CollisionObjectKey{ CollisionObjectType::Truss, 1, 0 },
                                         "box", QQuaternion(), QVector3D(5.0f, 0.0f, 0.0f));
    QVERIFY(id != 0);
    const int meshBuildsBefore = world.meshBuildCount();
    QCOMPARE(meshBuildsBefore, 1);

    CollisionHit hit = world.closestHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0));
    QVERIFY(hit.hit);
    QVERIFY(qAbs(hit.t - 4.5) < 0.01);

    QVERIFY(world.updateInstanceTransform(id, QQuaternion(), QVector3D(-5.0f, 0.0f, 0.0f),
                                          QVector3D(1, 1, 1)));
    QCOMPARE(world.meshBuildCount(), meshBuildsBefore);
    QVERIFY(!world.closestHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0)).hit);
    hit = world.closestHit(QVector3D(0, 0, 0), QVector3D(-1, 0, 0));
    QVERIFY(hit.hit);
    QVERIFY(qAbs(hit.t - 4.5) < 0.01);
    QVERIFY(world.topLevelBuildCount() >= 2);

    // Scene M-like instance updates: mesh builds stay flat.
    for (int i = 0; i < 100; ++i)
        world.addInstance(CollisionObjectKey{ CollisionObjectType::Fixture, i + 1, 0 },
                          "box", QQuaternion(), QVector3D(float(i % 10), float(i / 10), 0.0f));
    const int builds = world.meshBuildCount();
    for (const CollisionInstance &inst : world.instances())
        world.updateInstanceTransform(inst.id, inst.rotation,
                                      inst.position + QVector3D(0, 0, 0.01f), inst.scale);
    QCOMPARE(world.meshBuildCount(), builds);
    QVERIFY(world.removeInstance(id));
    QCOMPARE(world.closestHit(QVector3D(0, 0, 0), QVector3D(-1, 0, 0)).object.type,
             CollisionObjectType::Fixture);
}

void Preview3DCollision_Test::masksAndSelfOcclusion()
{
    CollisionWorld world;
    QVERIFY(world.addPrototype("box", makeBoxMesh("box", QVector3D(-0.25f, -0.25f, -0.25f),
                                                  QVector3D(0.25f, 0.25f, 0.25f))));
    const quint64 fixtureBody = world.addInstance(
                CollisionObjectKey{ CollisionObjectType::Fixture, 7, 0 },
                "box", QQuaternion(), QVector3D(2.0f, 0.0f, 0.0f), QVector3D(1, 1, 1),
                0xFFFFFFFEu);
    const quint64 wall = world.addInstance(
                CollisionObjectKey{ CollisionObjectType::Room, 0, 2 },
                "box", QQuaternion(), QVector3D(6.0f, 0.0f, 0.0f), QVector3D(0.2f, 10, 10));
    QVERIFY(fixtureBody != 0 && wall != 0);

    // All mask bits except bit 0 exclude the fixture body.
    CollisionQuery query;
    query.mask = 1;
    CollisionHit hit = world.closestHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0), query);
    QVERIFY(hit.hit);
    QCOMPARE(hit.object.type, CollisionObjectType::Room);
    QVERIFY(hit.t > 5.0);

    // With all mask bits, the fixture body is hit first unless excluded by ID.
    hit = world.closestHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0));
    QCOMPARE(hit.object.type, CollisionObjectType::Fixture);
    QCOMPARE(hit.object.id, 7);
    query = CollisionQuery();
    query.ignoreFixtureId = 7;
    query.maxDistance = 5.0;
    hit = world.closestHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0), query);
    QVERIFY(!hit.hit);
    query.maxDistance = 10.0;
    hit = world.closestHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0), query);
    QCOMPARE(hit.object.type, CollisionObjectType::Room);
    QVERIFY(world.anyHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0)));
    query.maxDistance = 5.0;
    QVERIFY(!world.anyHit(QVector3D(0, 0, 0), QVector3D(1, 0, 0), query));
}

void Preview3DCollision_Test::materialsAndDoubleSided()
{
    const CollisionTriangle opaque = makeTri(QVector3D(0, 0, 0), QVector3D(1, 0, 0),
                                             QVector3D(0, 1, 0), CollisionMaterial::Opaque, true);
    const CollisionTriangle masked = makeTri(QVector3D(2, 0, 0), QVector3D(3, 0, 0),
                                             QVector3D(2, 1, 0), CollisionMaterial::Masked, true);
    const CollisionTriangle blended = makeTri(QVector3D(4, 0, 0), QVector3D(5, 0, 0),
                                              QVector3D(4, 1, 0), CollisionMaterial::Blended, true);
    const CollisionTriangle glass = makeTri(QVector3D(6, 0, 0), QVector3D(7, 0, 0),
                                            QVector3D(6, 1, 0), CollisionMaterial::Glass, true);
    const CollisionTriangle emissive = makeTri(QVector3D(8, 0, 0), QVector3D(9, 0, 0),
                                               QVector3D(8, 1, 0), CollisionMaterial::Emissive, true);

    QList<CollisionTriangle> source;
    source << opaque << masked << blended << glass << emissive;
    CollisionMesh collision = collisionMeshFromTriangles("env", source);
    QCOMPARE(collision.triangles.size(), 3); // opaque, masked, emissive
    QVERIFY(collision.bounds.valid());

    CollisionWorld world;
    QVERIFY(world.addPrototype("env", collision));
    QVERIFY(world.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 0, 0 },
                              "env", QQuaternion(), QVector3D()));
    // Blocked by opaque/masked/emissive, not by blended/glass (excluded).
    QVERIFY(world.anyHit(QVector3D(0.2f, 0.2f, 1), QVector3D(0, 0, -1)));
    QVERIFY(world.anyHit(QVector3D(2.2f, 0.2f, 1), QVector3D(0, 0, -1)));
    QVERIFY(!world.anyHit(QVector3D(4.2f, 0.2f, 1), QVector3D(0, 0, -1)));
    QVERIFY(!world.anyHit(QVector3D(6.2f, 0.2f, 1), QVector3D(0, 0, -1)));
    // Emissive can be excluded by the query.
    CollisionQuery noEmissive;
    noEmissive.includeEmissive = false;
    QVERIFY(!world.anyHit(QVector3D(8.2f, 0.2f, 1), QVector3D(0, 0, -1), noEmissive));

    // A manually added blended triangle is skipped by default.
    CollisionMesh raw;
    raw.triangles << blended;
    raw.bounds = computeMeshBounds(raw.triangles);
    CollisionWorld rawWorld;
    QVERIFY(rawWorld.addPrototype("blend", raw));
    rawWorld.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 1, 0 },
                         "blend", QQuaternion(), QVector3D());
    QVERIFY(!rawWorld.anyHit(QVector3D(4.2f, 0.2f, 1), QVector3D(0, 0, -1)));
    CollisionQuery includeBlended;
    includeBlended.includeBlended = true;
    QVERIFY(rawWorld.anyHit(QVector3D(4.2f, 0.2f, 1), QVector3D(0, 0, -1), includeBlended));

    // Double-sided wall blocks from both sides; single-sided only from front.
    CollisionWorld wallWorld;
    CollisionMesh twoSided;
    twoSided.triangles << opaque;
    twoSided.bounds = computeMeshBounds(twoSided.triangles);
    QVERIFY(wallWorld.addPrototype("two", twoSided));
    wallWorld.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 2, 0 },
                          "two", QQuaternion(), QVector3D());
    QVERIFY(wallWorld.anyHit(QVector3D(0.2f, 0.2f, 1.0f), QVector3D(0, 0, -1)));
    QVERIFY(wallWorld.anyHit(QVector3D(0.2f, 0.2f, -1.0f), QVector3D(0, 0, 1)));

    CollisionWorld oneWorld;
    CollisionMesh oneSided;
    oneSided.triangles << makeTri(opaque.a, opaque.b, opaque.c,
                                  CollisionMaterial::Opaque, false);
    oneSided.bounds = computeMeshBounds(oneSided.triangles);
    QVERIFY(oneWorld.addPrototype("one", oneSided));
    oneWorld.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 3, 0 },
                         "one", QQuaternion(), QVector3D());
    QVERIFY(oneWorld.anyHit(QVector3D(0.2f, 0.2f, 1.0f), QVector3D(0, 0, -1)));   // front (+z side)
    QVERIFY(!oneWorld.anyHit(QVector3D(0.2f, 0.2f, -1.0f), QVector3D(0, 0, 1))); // back
}

void Preview3DCollision_Test::roomStageTrussFixtureBlock()
{
    RoomBounds bounds;
    bounds.minX = -5; bounds.maxX = 5; bounds.minY = -5; bounds.maxY = 5;
    bounds.minZ = -0.5; bounds.maxZ = 4.0; bounds.stageX = 4.0; bounds.stageY = 3.0;

    CollisionWorld world;
    world.addRoomStage(bounds);
    QCOMPARE(world.prototypeCount(), 2);

    CollisionHit hit = world.closestHit(QVector3D(2.0f, 1.0f, 2.0f), QVector3D(0, 0, -1));
    QVERIFY(hit.hit);
    QCOMPARE(hit.object.type, CollisionObjectType::Stage);
    QVERIFY(qAbs(hit.point.z()) < 0.01f);

    hit = world.closestHit(QVector3D(-2.0f, -2.0f, 2.0f), QVector3D(0, 0, -1));
    QCOMPARE(hit.object.type, CollisionObjectType::Room);
    QVERIFY(qAbs(hit.point.z() + 0.5f) < 0.01f);

    hit = world.closestHit(QVector3D(0, 0, 1), QVector3D(0, 0, 1));
    QCOMPARE(hit.object.type, CollisionObjectType::Room);
    QVERIFY(qAbs(hit.point.z() - 4.0f) < 0.01f);

    TrussPiece truss;
    truss.id = 7;
    truss.length = 4.0;
    truss.width = 0.3;
    truss.height = 0.3;
    truss.pos = QVector3D(0.0f, 0.0f, 2.5f);
    QVERIFY(world.addTruss(truss) != 0);
    hit = world.closestHit(QVector3D(0.0f, 0.15f, 3.5f), QVector3D(0, 0, -1));
    QVERIFY(hit.hit);
    QCOMPARE(hit.object.type, CollisionObjectType::Truss);
    QCOMPARE(hit.object.id, 7);
    QVERIFY(hit.point.z() > 2.5f);

    FixtureDescriptor fixture;
    fixture.fixtureId = 42;
    fixture.size = QVector3D(0.5f, 0.5f, 0.5f);
    fixture.visualType = FixtureVisualType::Par;
    fixture.fixtureType = FixtureType::ColorChanger;
    FixturePlacement placement;
    placement.key.fixtureId = 42;
    placement.pos = QVector3D(-3.0f, -3.0f, 2.0f);
    placement.visible = true;
    QVERIFY(world.addFixture(fixture, placement) != 0);

    hit = world.closestHit(QVector3D(-3.0f, -3.0f, 3.0f), QVector3D(0, 0, -1));
    QVERIFY(hit.hit);
    QCOMPARE(hit.object.type, CollisionObjectType::Fixture);
    QCOMPARE(hit.object.id, 42);

    CollisionQuery self;
    self.ignoreFixtureId = 42;
    hit = world.closestHit(QVector3D(-3.0f, -3.0f, 3.0f), QVector3D(0, 0, -1), self);
    QCOMPARE(hit.object.type, CollisionObjectType::Room);
    QVERIFY(qAbs(hit.point.z() + 0.5f) < 0.01f);

    // Environment mesh uses the same collision world (wall stops a beam).
    CollisionMesh env;
    env.triangles << makeTri(QVector3D(-4, 1, 0), QVector3D(-2, 1, 0), QVector3D(-3, 1, 3),
                             CollisionMaterial::Opaque, true);
    env.bounds = computeMeshBounds(env.triangles);
    QVERIFY(world.addPrototype("env-wall", env));
    world.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 0, 0 },
                      "env-wall", QQuaternion(), QVector3D());
    hit = world.closestHit(QVector3D(-3.0f, 0.0f, 1.5f), QVector3D(0, 1, 0));
    QCOMPARE(hit.object.type, CollisionObjectType::Environment);
    QVERIFY(qAbs(hit.point.y() - 1.0f) < 0.01f);
}

void Preview3DCollision_Test::degenerateAndInvalidTriangles()
{
    CollisionMesh mesh;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    mesh.triangles << makeTri(QVector3D(nan, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0));
    mesh.triangles << makeTri(QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(2, 0, 0)); // collinear
    mesh.triangles << makeTri(QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0));
    CollisionWorld world;
    QVERIFY(world.addPrototype("mesh", mesh));
    world.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 0, 0 },
                      "mesh", QQuaternion(), QVector3D());
    QVERIFY(world.anyHit(QVector3D(0.2f, 0.2f, 1.0f), QVector3D(0, 0, -1)));
    QVERIFY(world.closestHit(QVector3D(0.2f, 0.2f, 1.0f), QVector3D(0, 0, -1)).hit);

    CollisionWorld emptyWorld;
    CollisionMesh emptyMesh;
    QVERIFY(!emptyWorld.addPrototype("empty", emptyMesh));
    QVERIFY(emptyWorld.closestHit(QVector3D(), QVector3D(1, 0, 0)).hit == false);
    QVERIFY(emptyWorld.instances().isEmpty());
    QVERIFY(!emptyWorld.worldBounds().valid());
}

QTEST_MAIN(Preview3DCollision_Test)
