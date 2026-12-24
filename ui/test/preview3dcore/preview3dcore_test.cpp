/*
  Q Light Controller Plus
  preview3dcore_test.cpp
*/

#include <QtTest>
#include <QQuaternion>
#include <QVector3D>

#include "preview3dcore_test.h"
#include "scene/coordinatesystem.h"
#include "scene/trussgeometry.h"
#include "scene/molleton.h"
#include "protocol/snapshotcodec.h"
#include "persistence/preview3dschema.h"
#include <QXmlStreamWriter>
#include <QXmlStreamReader>

using namespace preview3d;

void Preview3DCore_Test::coordinateAxesAndRoundTrip()
{
    QCOMPARE(CoordinateSystem::toEngine(QVector3D(1, 0, 0)), QVector3D(1, 0, 0));
    QCOMPARE(CoordinateSystem::toEngine(QVector3D(0, 1, 0)), QVector3D(0, 0, -1));
    QCOMPARE(CoordinateSystem::toEngine(QVector3D(0, 0, 1)), QVector3D(0, 1, 0));
    QCOMPARE(CoordinateSystem::toQlc(QVector3D(1, 0, 0)), QVector3D(1, 0, 0));
    QCOMPARE(CoordinateSystem::toQlc(QVector3D(0, 1, 0)), QVector3D(0, 0, 1));
    QCOMPARE(CoordinateSystem::toQlc(QVector3D(0, 0, -1)), QVector3D(0, 1, 0));

    const QVector3D v(1.25f, -3.5f, 4.75f);
    QVERIFY((CoordinateSystem::toQlc(CoordinateSystem::toEngine(v)) - v).length() < 1e-6f);
}

void Preview3DCore_Test::coordinateQuaternionRoundTrip()
{
    const QVector3D axis = QVector3D(0.3f, -0.7f, 0.4f).normalized();
    const QQuaternion q = QQuaternion::fromAxisAndAngle(axis, 37.0f);
    const QQuaternion e = CoordinateSystem::toEngine(q);
    const QQuaternion back = CoordinateSystem::toQlc(e);
    QVERIFY((back.scalar() - q.scalar()) < 1e-5f || (back.scalar() + q.scalar()) < 1e-5f);

    const QVector3D v(2.0f, -1.0f, 0.5f);
    const QVector3D rotatedQlc = q.rotatedVector(v);
    const QVector3D rotatedEngine = e.rotatedVector(CoordinateSystem::toEngine(v));
    QVERIFY((CoordinateSystem::toEngine(rotatedQlc) - rotatedEngine).length() < 1e-5f);
}

void Preview3DCore_Test::trussGeometryPortsAndSegments()
{
    const QList<TrussPortData> ports =
        trussLocalPorts(TrussType::Box, 4.0, 0.3, 0.3);
    QCOMPARE(ports.size(), 2);
    QVERIFY((ports.at(0).localPos - QVector3D(-2, 0, 0)).length() < 1e-6f);
    QVERIFY((ports.at(1).localPos - QVector3D(2, 0, 0)).length() < 1e-6f);
    QVERIFY((ports.at(1).localDir - QVector3D(1, 0, 0)).length() < 1e-6f);

    const QList<TrussSegmentData> segments =
        trussSegments(TrussType::Box, TrussType::Box, 4.0, 0.3, 0.3, 0.5,
                      QQuaternion(), QVector3D(1.0f, 2.0f, 3.0f));
    QCOMPARE(segments.size(), 44);
    QVERIFY(!segments.isEmpty());
    // Every segment is translated by the piece position.
    QVERIFY(segments.at(0).a.z() > 2.8f && segments.at(0).a.z() < 3.2f);

    const QList<TrussPortData> corner =
        trussLocalPorts(TrussType::Corner, 1.0, 0.4, 0.4);
    QCOMPARE(corner.size(), 2);
    QCOMPARE(trussTypeFromId(trussTypeId(TrussType::Cross6)), TrussType::Cross6);
    QVERIFY(trussIsJunction(TrussType::Tee));
}

namespace
{
FixturePlacement makePlacement(quint32 id, int head, int linked)
{
    FixturePlacement p;
    p.key.fixtureId = id;
    p.key.headIndex = head;
    p.key.linkedIndex = linked;
    p.name = QStringLiteral("Fixture %1").arg(id);
    p.typeName = QStringLiteral("Moving Head");
    p.modelName = QStringLiteral("Test Model");
    p.pos = QVector3D(1.2f, -0.4f, 2.8f);
    p.yaw = 35.0;
    p.pitch = -15.0;
    p.placed = true;
    p.visible = true;
    p.gelColor = QColor(255, 128, 16);
    p.size = QVector3D(0.3f, 0.3f, 0.45f);
    p.beamDeg = 18.0;
    p.visualType = FixtureVisualType::MovingHead;
    p.ledCols = 4;
    p.ledRows = 2;
    p.hazer = false;
    p.hasLight = true;
    p.smokeIntensity = 0.75;
    p.calibration.valid = true;
    p.calibration.panK = 1.5;
    p.calibration.panT = 0.25;
    p.calibration.tiltK = 2.0;
    p.calibration.tiltT = -0.5;
    p.calibration.panChannel = 2;
    p.calibration.tiltChannel = 3;
    p.calibration.dimmerChannel = 0;
    p.calibration.position = QVector3D(1.0f, 2.0f, 3.0f);
    return p;
}
}

void Preview3DCore_Test::sceneSnapshotRoundTrip()
{
    Preview3DScene scene;
    scene.revision = 42;
    scene.room = RoomBounds{ -4, 6, -3, 5, -0.5, 3.5, 3.0, 2.5 };
    scene.environment.mode = EnvironmentMode::Imported;
    scene.environment.name = QStringLiteral("room.glb");
    scene.environment.sourceHash = QStringLiteral("sha256:abc123");
    scene.environment.linkedPath = QStringLiteral("assets/room.glb");
    scene.environment.linkedHash = QStringLiteral("sha256:rawfile");
    scene.environment.embedded = false;
    scene.environment.collision = true;
    scene.environment.dimensions = QVector3D(10, 8, 3.5);
    scene.environment.offset = QVector3D(0.25f, -0.5f, 0.1f);
    scene.environment.yaw = 12.5;
    scene.lighting.ambientLevel = 0.42;
    FixtureDescriptor desc;
    desc.fixtureId = 7;
    desc.name = QStringLiteral("Test Par");
    desc.model = QStringLiteral("ParModel");
    desc.visualType = FixtureVisualType::Par;
    desc.size = QVector3D(0.3f, 0.4f, 0.35f);
    desc.lensMaxDeg = 32.0;
    desc.headCount = 1;
    FixtureHeadDescriptor head;
    head.index = 0;
    head.channels = { 0, 1, 2 };
    head.intensityMsb = 0;
    desc.heads << head;
    ChannelDescriptor channel;
    channel.name = QStringLiteral("Red");
    channel.group = ChannelGroup::Colour;
    channel.colour = ChannelColour::Red;
    channel.preset = ChannelPreset::IntensityRed;
    CapabilityDescriptor cap;
    cap.min = 0; cap.max = 255;
    cap.name = QStringLiteral("Red");
    cap.preset = CapabilityPreset::Custom;
    cap.type = CapabilityType::SingleColor;
    cap.resources << QColor(255, 0, 0) << 5 << QStringLiteral("x");
    channel.capabilities << cap;
    desc.channels << channel;
    desc.powerWatts = 250.0;
    desc.calibration.valid = true;
    desc.calibration.panK = 1.25;
    desc.calibration.position = QVector3D(1, 2, 3);
    scene.descriptors << desc;
    scene.gridVisible = false;
    scene.beamPreview = true;
    scene.livePreview = true;
    scene.molletonSides = 5;

    TrussPiece t;
    t.id = 7;
    t.type = TrussType::Tee;
    t.profile = TrussType::Triangle;
    t.length = 3.0;
    t.width = 0.29;
    t.height = 0.31;
    t.bayLength = 0.5;
    t.pos = QVector3D(0.5f, 1.5f, 3.0f);
    t.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 1, 0), 30.0f);
    t.visible = false;
    t.color = QColor(120, 130, 140);
    scene.trusses << t;

    TrussLinkData link;
    link.a = 7; link.aPort = 1; link.b = 8; link.bPort = 0;
    link.relRot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), 90.0f);
    link.relT = QVector3D(2.0f, 0.0f, 0.0f);
    scene.links << link;

    scene.placements << makePlacement(1, 0, 0);
    scene.placements << makePlacement(1, 1, 2);
    scene.assetHashes << QStringLiteral("sha256:one") << QStringLiteral("sha256:two");

    const QByteArray encoded = SceneSnapshotCodec::encode(scene);
    Preview3DScene decoded;
    QString error;
    QVERIFY2(SceneSnapshotCodec::decode(encoded, decoded, &error), qPrintable(error));

    QCOMPARE(decoded.revision, scene.revision);
    QCOMPARE(decoded.room.minX, scene.room.minX);
    QCOMPARE(decoded.room.stageY, scene.room.stageY);
    QCOMPARE(decoded.environment.mode, scene.environment.mode);
    QCOMPARE(decoded.environment.name, scene.environment.name);
    QCOMPARE(decoded.environment.sourceHash, scene.environment.sourceHash);
    QCOMPARE(decoded.environment.linkedPath, scene.environment.linkedPath);
    QCOMPARE(decoded.environment.linkedHash, scene.environment.linkedHash);
    QCOMPARE(decoded.environment.embedded, false);
    QCOMPARE(decoded.environment.collision, true);
    QCOMPARE(decoded.environment.dimensions, scene.environment.dimensions);
    QCOMPARE(decoded.environment.offset, scene.environment.offset);
    QCOMPARE(decoded.environment.yaw, scene.environment.yaw);
    QCOMPARE(decoded.lighting.ambientLevel, scene.lighting.ambientLevel);
    QCOMPARE(decoded.gridVisible, false);
    QCOMPARE(decoded.beamPreview, true);
    QCOMPARE(decoded.livePreview, true);
    QCOMPARE(decoded.molletonSides, quint8(5));
    QCOMPARE(decoded.trusses.size(), 1);
    QCOMPARE(decoded.trusses.at(0).id, 7);
    QCOMPARE(decoded.trusses.at(0).type, TrussType::Tee);
    QCOMPARE(decoded.trusses.at(0).profile, TrussType::Triangle);
    QCOMPARE(decoded.trusses.at(0).visible, false);
    QCOMPARE(decoded.trusses.at(0).pos, scene.trusses.at(0).pos);
    QCOMPARE(decoded.links.size(), 1);
    QCOMPARE(decoded.links.at(0).b, 8);
    QCOMPARE(decoded.placements.size(), 2);
    const FixturePlacement &p = decoded.placements.at(1);
    QCOMPARE(p.key.fixtureId, quint32(1));
    QCOMPARE(p.key.headIndex, 1);
    QCOMPARE(p.key.linkedIndex, 2);
    QCOMPARE(p.name, QStringLiteral("Fixture 1"));
    QCOMPARE(p.placed, true);
    QCOMPARE(p.gelColor, QColor(255, 128, 16));
    QCOMPARE(p.visualType, FixtureVisualType::MovingHead);
    QCOMPARE(p.ledCols, 4);
    QCOMPARE(p.ledRows, 2);
    QCOMPARE(p.smokeIntensity, 0.75);
    QCOMPARE(p.calibration.valid, true);
    QCOMPARE(p.calibration.panK, 1.5);
    QCOMPARE(p.calibration.dimmerChannel, 0);
    QCOMPARE(decoded.descriptors.size(), 1);
    QCOMPARE(decoded.descriptors.at(0).powerWatts, 250.0);
    QCOMPARE(decoded.assetHashes, scene.assetHashes);

    // Re-encoding the decoded snapshot must be deterministic.
    QCOMPARE(SceneSnapshotCodec::encode(decoded), encoded);
}

void Preview3DCore_Test::sceneSnapshotRejectsBadInput()
{
    Preview3DScene scene;
    scene.placements << makePlacement(1, 0, 0);
    const QByteArray encoded = SceneSnapshotCodec::encode(scene);
    Preview3DScene out;
    QString error;

    QVERIFY(!SceneSnapshotCodec::decode(QByteArray(), out, &error));
    QVERIFY(!SceneSnapshotCodec::decode(QByteArray("XXXX12345678"), out, &error));
    QVERIFY(!SceneSnapshotCodec::decode(encoded.left(encoded.size() / 2), out, &error));
    QVERIFY(!SceneSnapshotCodec::decode(encoded + QByteArray(4, '\0'), out, &error));

    QByteArray badVersion = encoded;
    badVersion[4] = 99;
    QVERIFY(!SceneSnapshotCodec::decode(badVersion, out, &error));
}

void Preview3DCore_Test::liveStateRoundTrip()
{
    SceneLiveState live;
    live.sequence = 12;
    live.source = LiveSource::DesignLivePreview;
    live.timeSeconds = 123.5;
    FixtureLiveState f;
    f.values = QByteArray::fromHex("00ff80");
    f.sequence = 11;
    f.timestampSeconds = 123.4;
    f.source = LiveSource::DesignLivePreview;
    live.fixtures[3] = f;

    const QByteArray data = SceneSnapshotCodec::encodeLiveState(live);
    SceneLiveState decoded;
    QString error;
    QVERIFY2(SceneSnapshotCodec::decodeLiveState(data, decoded, &error), qPrintable(error));
    QCOMPARE(decoded.sequence, quint64(12));
    QCOMPARE(decoded.source, LiveSource::DesignLivePreview);
    QCOMPARE(decoded.timeSeconds, 123.5);
    QCOMPARE(decoded.fixtures.size(), 1);
    QCOMPARE(decoded.fixtures.value(3).values, QByteArray::fromHex("00ff80"));
    QCOMPARE(decoded.fixtures.value(3).source, LiveSource::DesignLivePreview);

    QVERIFY(!SceneSnapshotCodec::decodeLiveState(data.left(10), decoded, &error));
    QVERIFY(!SceneSnapshotCodec::decodeLiveState(QByteArray("not-live"), decoded, &error));
}

void Preview3DCore_Test::preview3dSchemaV2Extensions()
{
    QXmlStreamAttributes attrs;
    QCOMPARE(Preview3DSchema::readSchemaVersion(attrs), 1);
    attrs.append("SchemaVersion", "2");
    QCOMPARE(Preview3DSchema::readSchemaVersion(attrs), 2);
    attrs.clear();
    attrs.append("SchemaVersion", "99");
    QCOMPARE(Preview3DSchema::readSchemaVersion(attrs), 99);
    QVERIFY(Preview3DSchema::newerVersionWarning(99).contains("99"));
    attrs.clear();
    attrs.append("SchemaVersion", "bogus");
    QCOMPARE(Preview3DSchema::readSchemaVersion(attrs), 1);

    LightingSettings lighting;
    lighting.ambientLevel = 0.42;
    EnvironmentDesc env;
    env.mode = EnvironmentMode::Imported;
    env.name = "room.glb";
    env.sourceHash = "sha256:abc";
    env.linkedPath = "assets/room.glb";
    env.linkedHash = "sha256:rawsource";
    env.embedded = false;
    env.collision = true;
    env.dimensions = QVector3D(10, 8, 4.5);
    env.offset = QVector3D(0.5f, -0.25f, 0.1f);
    env.yaw = 30.0;
    QVERIFY(!Preview3DSchema::isDefaultLighting(lighting));
    QVERIFY(!Preview3DSchema::isDefaultEnvironment(env));
    QVERIFY(Preview3DSchema::isDefaultLighting(LightingSettings()));
    QVERIFY(Preview3DSchema::isDefaultEnvironment(EnvironmentDesc()));

    QString xml;
    QXmlStreamWriter writer(&xml);
    writer.writeStartDocument();
    writer.writeStartElement("Preview3D");
    Preview3DSchema::writeSchemaVersion(&writer);
    Preview3DSchema::writeLighting(&writer, lighting);
    Preview3DSchema::writeEnvironment(&writer, env);
    Preview3DSchema::writeMolleton(&writer, 5);
    writer.writeStartElement("FutureUnknown");
    writer.writeAttribute("Value", "1");
    writer.writeEndElement();
    writer.writeEndElement();
    writer.writeEndDocument();

    QXmlStreamReader reader(xml);
    QVERIFY(reader.readNextStartElement());
    QCOMPARE(reader.name(), QString("Preview3D"));
    QCOMPARE(Preview3DSchema::readSchemaVersion(reader.attributes()), 2);
    LightingSettings outLighting;
    EnvironmentDesc outEnv;
    quint8 outMolletonSides = 0;
    bool sawUnknown = false;
    while (reader.readNextStartElement())
    {
        if (reader.name() == KXMLQLCPreview3DLighting)
            QVERIFY(Preview3DSchema::readLighting(reader, outLighting));
        else if (reader.name() == KXMLQLCPreview3DEnvironment)
            QVERIFY(Preview3DSchema::readEnvironment(reader, outEnv));
        else if (reader.name() == KXMLQLCPreview3DMolleton)
            QVERIFY(Preview3DSchema::readMolleton(reader, outMolletonSides));
        else
        {
            sawUnknown = true;
            reader.skipCurrentElement();
        }
    }
    QVERIFY(sawUnknown);
    QVERIFY(qAbs(outLighting.ambientLevel - 0.42) < 1e-6);
    QCOMPARE(outEnv.mode, EnvironmentMode::Imported);
    QCOMPARE(outEnv.name, env.name);
    QCOMPARE(outEnv.sourceHash, env.sourceHash);
    QCOMPARE(outEnv.linkedPath, env.linkedPath);
    QCOMPARE(outEnv.linkedHash, env.linkedHash);
    QCOMPARE(outEnv.embedded, false);
    QCOMPARE(outEnv.collision, true);
    QCOMPARE(outEnv.dimensions, env.dimensions);
    QCOMPARE(outEnv.offset, env.offset);
    QCOMPARE(outEnv.yaw, env.yaw);
    QCOMPARE(outMolletonSides, quint8(5));
    QCOMPARE(molletonSidesFromString("front,left"), quint8(5));
    QCOMPARE(molletonSidesToString(5), QString("front,left"));
    QVERIFY(!Preview3DSchema::isDefaultMolleton(5));
    QVERIFY(Preview3DSchema::isDefaultMolleton(0));
}

void Preview3DCore_Test::molletonSurfacesFromTruss()
{
    Preview3DScene scene;
    scene.room = RoomBounds{ -1, 5, -1, 5, -0.5, 4.0, 4.0, 3.0 };
    auto addTruss = [&](const QVector3D &pos, double length, double yaw) {
        TrussPiece t;
        t.id = scene.trusses.size() + 1;
        t.type = TrussType::Box;
        t.profile = TrussType::Box;
        t.length = length;
        t.width = 0.3;
        t.height = 0.3;
        t.pos = pos;
        t.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
        scene.trusses << t;
    };
    addTruss(QVector3D(2.0f, 0.0f, 2.6f), 4.0, 0.0);
    addTruss(QVector3D(2.0f, 4.0f, 2.6f), 4.0, 0.0);
    addTruss(QVector3D(0.0f, 2.0f, 2.6f), 4.0, 90.0);
    addTruss(QVector3D(4.0f, 2.0f, 2.6f), 4.0, 90.0);

    const QList<MolletonSurface> surfaces = detectMolletonSurfaces(scene);
    QCOMPARE(surfaces.size(), 4);
    for (const MolletonSurface &s : surfaces)
    {
        QVERIFY(s.valid);
        QVERIFY(qAbs(s.topZ - 2.6) < 1e-4);
        QVERIFY(qAbs(s.bottomZ + 0.08) < 1e-4);
        QVERIFY(s.bottomZ < 0.0 && s.bottomZ > scene.room.minZ);
        QVERIFY(qAbs(s.height - (s.topZ - s.bottomZ)) < 1e-4);
    }
    const MolletonSurface front = surfaces.at(0);
    QCOMPARE(front.side, MolletonSide::Front);
    QVERIFY(qAbs(front.center.y() - 4.0) < 1e-4);
    QVERIFY(qAbs(front.center.x() - 2.0) < 1e-4);
    QVERIFY(qAbs(front.width - 4.0) < 1e-4);
    const MolletonSurface left = surfaces.at(2);
    QCOMPARE(left.side, MolletonSide::Left);
    QVERIFY(qAbs(left.center.x()) < 1e-4);
    QVERIFY(qAbs(left.width - 4.0) < 1e-4);

    int side = -1;
    double t = 0.0;
    QVERIFY(molletonSurfaceHit(surfaces, QVector3D(2.0f, 6.0f, 1.2f),
                               QVector3D(0, -1, 0), side, t));
    QCOMPARE(side, int(MolletonSide::Front));
    QVERIFY(qAbs(t - 2.0) < 1e-4);
    QVERIFY(!molletonSurfaceHit(surfaces, QVector3D(2.0f, 6.0f, 3.5f),
                                QVector3D(0, -1, 0), side, t));

    scene.molletonSides = molletonSideBit(int(MolletonSide::Front)) |
            molletonSideBit(int(MolletonSide::Right));
    QVERIFY(molletonSideEnabled(scene.molletonSides, int(MolletonSide::Front)));
    QVERIFY(!molletonSideEnabled(scene.molletonSides, int(MolletonSide::Back)));
    QVERIFY(molletonSideEnabled(scene.molletonSides, int(MolletonSide::Right)));

    // Collapsed structures do not expose molleton walls.
    Preview3DScene line;
    TrussPiece only;
    only.length = 3.0;
    line.trusses << only;
    QVERIFY(detectMolletonSurfaces(line).isEmpty());
}

QTEST_MAIN(Preview3DCore_Test)
