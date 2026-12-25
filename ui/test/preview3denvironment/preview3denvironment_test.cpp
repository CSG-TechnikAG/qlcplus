/*
  Q Light Controller Plus
  preview3denvironment_test.cpp
*/

#include <QtTest>
#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <limits>

#include "preview3denvironment_test.h"
#include "environment/importedmodel.h"
#include "environment/environmentasset.h"
#include <QRandomGenerator>
#include "environment/environmentimporter.h"
#include "environment/assetstore.h"
#include "environment/environmentimportjob.h"
#include "persistence/preview3dschema.h"
#include "collision/collisionworld.h"

using namespace preview3d;

namespace
{

QByteArray writeBinary(const char *magic, quint32 version, const QByteArray &json, const QByteArray &bin)
{
    QByteArray jsonChunk = json;
    while (jsonChunk.size() % 4)
        jsonChunk.append(' ');
    QByteArray binChunk = bin;
    while (binChunk.size() % 4)
        binChunk.append('\0');
    const quint32 total = 12 + 8 + quint32(jsonChunk.size()) + 8 + quint32(binChunk.size());
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData(magic, 4);
    s << version << total;
    s << quint32(jsonChunk.size()) << quint32(0x4E4F534A);
    s.writeRawData(jsonChunk.constData(), jsonChunk.size());
    s << quint32(binChunk.size()) << quint32(0x004E4942);
    s.writeRawData(binChunk.constData(), binChunk.size());
    return out;
}

QByteArray makeTestPng(int w = 2, int h = 2)
{
    QImage img(w, h, QImage::Format_RGBA8888);
    img.fill(QColor(200, 100, 50));
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    img.save(&buffer, "PNG");
    return bytes;
}

void writeSimpleGlb(const QString &path, const QVector<QVector3D> &verts,
                       const QVector<quint16> &indices,
                       const QString &alphaMode = "OPAQUE",
                       bool doubleSided = false,
                       const QByteArray &texture = QByteArray(),
                       const QJsonArray &requiredExt = QJsonArray(),
                       const QString &externalUri = QString())
{
    QByteArray bin;
    QDataStream bs(&bin, QIODevice::WriteOnly);
    bs.setByteOrder(QDataStream::LittleEndian);
    for (const QVector3D &v : verts)
    {
        const float f[3] = { v.x(), v.y(), v.z() };
        for (int i = 0; i < 3; ++i)
        {
            quint32 bits = 0;
            memcpy(&bits, &f[i], 4);
            bs << bits;
        }
    }
    const quint32 posOffset = 0;
    const quint32 posLen = quint32(bin.size());
    const quint32 idxOffset = quint32(bin.size());
    for (quint16 idx : indices)
        bs << idx;
    const quint32 idxLen = quint32(bin.size() - idxOffset);
    QJsonArray bufferViews;
    bufferViews.append(QJsonObject{{"buffer", 0}, {"byteOffset", int(posOffset)}, {"byteLength", int(posLen)}});
    bufferViews.append(QJsonObject{{"buffer", 0}, {"byteOffset", int(idxOffset)}, {"byteLength", int(idxLen)}});
    QJsonArray accessors;
    accessors.append(QJsonObject{{"bufferView", 0}, {"componentType", 5126}, {"count", verts.size()},
                                 {"type", "VEC3"},
                                 {"min", QJsonArray{float(verts.first().x()), float(verts.first().y()), float(verts.first().z())}},
                                 {"max", QJsonArray{float(verts.first().x()), float(verts.first().y()), float(verts.first().z())}}});
    accessors.append(QJsonObject{{"bufferView", 1}, {"componentType", 5123}, {"count", indices.size()},
                                 {"type", "SCALAR"}});

    QJsonObject material{{"name", "TestMat"},
                         {"alphaMode", alphaMode},
                         {"doubleSided", doubleSided},
                         {"pbrMetallicRoughness", QJsonObject{
                             {"baseColorFactor", QJsonArray{1.0, 0.0, 0.0, 1.0}},
                             {"metallicFactor", 0.1},
                             {"roughnessFactor", 0.7}}}};
    QJsonArray images;
    QJsonArray textures;
    if (!texture.isEmpty())
    {
        const quint32 texOffset = quint32(bin.size());
        bs.writeRawData(texture.constData(), texture.size());
        const quint32 texLen = quint32(texture.size());
        bufferViews.append(QJsonObject{{"buffer", 0}, {"byteOffset", int(texOffset)}, {"byteLength", int(texLen)}});
        images.append(QJsonObject{{"name", "tex"}, {"bufferView", bufferViews.size() - 1},
                                  {"mimeType", "image/png"}});
        textures.append(QJsonObject{{"source", 0}});
        QJsonObject pbr = material["pbrMetallicRoughness"].toObject();
        pbr["baseColorTexture"] = QJsonObject{{"index", 0}};
        material["pbrMetallicRoughness"] = pbr;
    }

    QJsonObject root{{"asset", QJsonObject{{"version", "2.0"}}},
                     {"scene", 0},
                     {"scenes", QJsonArray{QJsonObject{{"nodes", QJsonArray{0}}}}},
                     {"nodes", QJsonArray{QJsonObject{{"mesh", 0}}}},
                     {"meshes", QJsonArray{QJsonObject{{"name", "Room"},
                                                       {"primitives", QJsonArray{QJsonObject{
                                                           {"attributes", QJsonObject{{"POSITION", 0}}},
                                                           {"indices", 1},
                                                           {"material", 0}}}}}}},
                     {"materials", QJsonArray{material}},
                     {"accessors", accessors},
                     {"bufferViews", bufferViews},
                     {"buffers", QJsonArray{QJsonObject{{"byteLength", int(bin.size())}}}}};
    if (!images.isEmpty())
    {
        root["images"] = images;
        root["textures"] = textures;
    }
    if (!requiredExt.isEmpty())
        root["extensionsRequired"] = requiredExt;
    if (!externalUri.isEmpty())
        root["buffers"] = QJsonArray{QJsonObject{{"byteLength", int(bin.size())}, {"uri", externalUri}}};
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(writeBinary("glTF", 2, QJsonDocument(root).toJson(QJsonDocument::Compact), bin));
    file.close();
}

} // namespace

void Preview3DEnvironment_Test::glbImportNormalizesDimensionsAndAxes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("room.glb");
    QVector<QVector3D> verts = {
        QVector3D(0, 0, 0), QVector3D(4, 0, 0), QVector3D(0, 3, 0),
        QVector3D(0, 0, 2), QVector3D(4, 0, 2), QVector3D(0, 3, 2)
    };
    QVector<quint16> indices = { 0, 1, 2, 3, 4, 5 };
    writeSimpleGlb(path, verts, indices);

    EnvironmentImportOptions options;
    options.targetDimensions = QVector3D(8, 4, 6);
    options.uniformScale = true;
    EnvironmentImportResult r = EnvironmentImporter::importFile(path, options);
    QVERIFY2(r.ok, qPrintable(r.error.message));
    QCOMPARE(r.sourceName, QString("room.glb"));
    QVERIFY(r.asset.size() > 8);
    QVERIFY(r.hash.startsWith("sha256:"));
    const ImportedModel &m = r.model;
    QCOMPARE(m.triangleCount(), 2);
    // glTF Y-up -> QLC Z-up: source bounds X 4, Y 2 (from -Z), Z 3 (from Y).
    QVERIFY(qAbs(m.sourceBoundsMin.x()) < 0.001f);
    QVERIFY(qAbs(m.sourceBoundsMax.x() - 4.0f) < 0.001f);
    QVERIFY(qAbs(m.sourceBoundsMin.y() + 2.0f) < 0.001f);
    QVERIFY(qAbs(m.sourceBoundsMax.y()) < 0.001f);
    QVERIFY(qAbs(m.sourceBoundsMax.z() - 3.0f) < 0.001f);
    // Uniform scale to 8x4x6: source 4x2x3 -> exact 2x fit.
    QVERIFY(qAbs(m.normalizedBoundsMin.x() + 4.0f) < 0.001f);
    QVERIFY(qAbs(m.normalizedBoundsMax.x() - 4.0f) < 0.001f);
    QVERIFY(qAbs(m.normalizedBoundsMin.y() + 2.0f) < 0.001f);
    QVERIFY(qAbs(m.normalizedBoundsMax.y() - 2.0f) < 0.001f);
    QVERIFY(qAbs(m.normalizedBoundsMin.z()) < 0.001f);
    QVERIFY(qAbs(m.normalizedBoundsMax.z() - 6.0f) < 0.001f);
    QCOMPARE(m.materials.size(), 1);
    QCOMPARE(m.materials.first().baseColor, QColor(255, 0, 0));
    QVERIFY(qAbs(m.materials.first().metallic - 0.1) < 0.001);
    QVERIFY(qAbs(m.materials.first().roughness - 0.7) < 0.001);
}

void Preview3DEnvironment_Test::glbMaterialsTexturesAndLimits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("textured.glb");
    QVector<QVector3D> verts = { QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0) };
    QVector<quint16> indices = { 0, 1, 2 };
    writeSimpleGlb(path, verts, indices, "MASK", true, makeTestPng(), QJsonArray());

    EnvironmentImportResult r = EnvironmentImporter::importFile(path);
    QVERIFY2(r.ok, qPrintable(r.error.message));
    const ImportedMaterial &m = r.model.materials.first();
    QCOMPARE(m.alphaMode, ImportedMaterial::AlphaMode::Mask);
    QVERIFY(m.doubleSided);
    QVERIFY(!m.textureData.isEmpty());
    QVERIFY(m.textureName.contains("tex"));

    EnvironmentImportOptions tiny;
    tiny.maxTextureEdge = 1;
    r = EnvironmentImporter::importFile(path, tiny);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::TextureLimit);

    EnvironmentImportOptions fewTris;
    fewTris.maxTriangles = 0;
    r = EnvironmentImporter::importFile(path, fewTris);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::TooLarge);
}

void Preview3DEnvironment_Test::glbRejectsMalformedCompressedAndExternal()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVector<QVector3D> verts = { QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0) };
    QVector<quint16> indices = { 0, 1, 2 };

    const QString compressed = dir.filePath("draco.glb");
    writeSimpleGlb(compressed, verts, indices, "OPAQUE", false, QByteArray(),
                   QJsonArray{"KHR_draco_mesh_compression"});
    EnvironmentImportResult r = EnvironmentImporter::importFile(compressed);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::CompressedUnsupported);
    QVERIFY(r.error.message.contains("Draco"));

    const QString external = dir.filePath("external.glb");
    writeSimpleGlb(external, verts, indices, "OPAQUE", false, QByteArray(),
                   QJsonArray(), "../evil.bin");
    r = EnvironmentImporter::importFile(external);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::ExternalReference);

    const QString truncated = dir.filePath("bad.glb");
    QFile f(truncated);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("glTF\x02\x00\x00\x00");
    f.close();
    r = EnvironmentImporter::importFile(truncated);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::InvalidFile);

    const QString unknown = dir.filePath("file.fbx");
    QFile f2(unknown);
    QVERIFY(f2.open(QIODevice::WriteOnly));
    f2.write("not supported");
    f2.close();
    r = EnvironmentImporter::importFile(unknown);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::UnsupportedFormat);

    const QString missing = dir.filePath("missing.obj");
    r = EnvironmentImporter::importFile(missing);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::FileNotFound);
}

void Preview3DEnvironment_Test::objImportAndExternalReferenceSafety()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray png = makeTestPng();
    QFile tex(dir.filePath("tex.png"));
    QVERIFY(tex.open(QIODevice::WriteOnly));
    tex.write(png);
    tex.close();
    QFile mtl(dir.filePath("room.mtl"));
    QVERIFY(mtl.open(QIODevice::WriteOnly));
    mtl.write("newmtl wall\nKd 0.8 0.6 0.4\nmap_Kd tex.png\n");
    mtl.close();
    QFile obj(dir.filePath("room.obj"));
    QVERIFY(obj.open(QIODevice::WriteOnly));
    obj.write("mtllib room.mtl\nusemtl wall\nv 0 0 0\nv 2 0 0\nv 0 3 0\nv 0 0 2\nf 1 2 3\nf 2 4 3\n");
    obj.close();

    EnvironmentImportOptions opts;
    opts.objUnitScale = 0.5;
    EnvironmentImportResult r = EnvironmentImporter::importFile(dir.filePath("room.obj"), opts);
    QVERIFY2(r.ok, qPrintable(r.error.message));
    QCOMPARE(r.model.triangleCount(), 2);
    QCOMPARE(r.model.materials.size(), 1);
    QCOMPARE(r.model.materials.first().name, QString("wall"));
    QVERIFY(!r.model.materials.first().textureData.isEmpty());
    QVERIFY(qAbs(r.model.sourceBoundsMax.x() - 1.0f) < 0.001f);
    QVERIFY(qAbs(r.model.sourceBoundsMax.z() - 1.5f) < 0.001f);

    // Unsafe external texture reference must be rejected.
    QFile badMtl(dir.filePath("bad.mtl"));
    QVERIFY(badMtl.open(QIODevice::WriteOnly));
    badMtl.write("newmtl wall\nmap_Kd ../outside.png\n");
    badMtl.close();
    QFile badObj(dir.filePath("bad.obj"));
    QVERIFY(badObj.open(QIODevice::WriteOnly));
    badObj.write("mtllib bad.mtl\nusemtl wall\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    badObj.close();
    r = EnvironmentImporter::importFile(dir.filePath("bad.obj"));
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::ExternalReference);
}

void Preview3DEnvironment_Test::lodGenerationKeepsCollisionComplete()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const int n = 12;
    QVector<QVector3D> verts;
    for (int y = 0; y <= n; ++y)
        for (int x = 0; x <= n; ++x)
            verts << QVector3D(float(x), 0, float(y));
    QVector<quint16> indices;
    for (int y = 0; y < n; ++y)
    {
        for (int x = 0; x < n; ++x)
        {
            const quint16 a = quint16(y * (n + 1) + x);
            const quint16 b = quint16(a + 1);
            const quint16 c = quint16(a + n + 1);
            const quint16 d = quint16(c + 1);
            indices << a << c << b << b << c << d;
        }
    }
    const QString path = dir.filePath("grid.glb");
    writeSimpleGlb(path, verts, indices);
    EnvironmentImportResult r = EnvironmentImporter::importFile(path);
    QVERIFY2(r.ok, qPrintable(r.error.message));
    QCOMPARE(r.model.parts.size(), 1);
    const ImportedMeshPart &part = r.model.parts.first();
    QCOMPARE(part.indices.size(), 2 * n * n * 3);
    QVERIFY(!part.lod1Indices.isEmpty());
    QVERIFY(!part.lod2Indices.isEmpty());
    QVERIFY(part.lod1Indices.size() < part.indices.size());
    QVERIFY(part.lod2Indices.size() <= part.lod1Indices.size());
    const CollisionMesh collision = r.model.collisionMesh();
    QVERIFY(collision.triangles.size() >= part.indices.size() / 3);
}

void Preview3DEnvironment_Test::assetStoreCacheAndPayload()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray original = QByteArray("normalized-asset-data-").repeated(100);
    const QString hash = environmentHash(original);
    const QString stored = EnvironmentAssetStore::store(original);
    QCOMPARE(stored, hash);
    QByteArray loaded;
    QVERIFY(EnvironmentAssetStore::load(hash, loaded));
    QCOMPARE(loaded, original);
    const QString path = EnvironmentAssetStore::cachePathForHash(hash);
    QVERIFY(EnvironmentAssetStore::verifyFileHash(path, hash));
    QVERIFY(!EnvironmentAssetStore::verifyFileHash(path, QStringLiteral("sha256:deadbeef")));
    // Corrupt the cached file; loading must fail hash verification.
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("corrupted");
    f.close();
    QVERIFY(!EnvironmentAssetStore::load(hash, loaded));
    // Re-store fixes it.
    QCOMPARE(EnvironmentAssetStore::store(original), hash);
    QVERIFY(EnvironmentAssetStore::load(hash, loaded));

    const QString encoded = EnvironmentAssetStore::encodeXmlPayload(original);
    QByteArray decoded;
    QVERIFY(EnvironmentAssetStore::decodeXmlPayload(encoded, decoded));
    QCOMPARE(decoded, original);
    QString error;
    QVERIFY(!EnvironmentAssetStore::decodeXmlPayload("not-base64!!!", decoded, &error));
    QVERIFY(!error.isEmpty());
}

void Preview3DEnvironment_Test::schemaEmbeddedEnvironmentRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVector<QVector3D> verts = { QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0) };
    QVector<quint16> indices = { 0, 1, 2 };
    const QString path = dir.filePath("room.glb");
    writeSimpleGlb(path, verts, indices);
    EnvironmentImportResult imported = EnvironmentImporter::importFile(path);
    QVERIFY2(imported.ok, qPrintable(imported.error.message));

    EnvironmentDesc env;
    env.mode = EnvironmentMode::Imported;
    env.name = "room.glb";
    env.sourceHash = imported.hash;
    env.embedded = true;
    env.collision = true;
    env.dimensions = QVector3D(1, 1, 1);
    env.yaw = 15.0;

    QString xml;
    QXmlStreamWriter writer(&xml);
    writer.writeStartElement("Preview3D");
    Preview3DSchema::writeEnvironment(&writer, env, imported.asset);
    writer.writeEndElement();

    QXmlStreamReader reader(xml);
    QVERIFY(reader.readNextStartElement());
    QVERIFY(reader.readNextStartElement());
    EnvironmentDesc out;
    QByteArray outAsset;
    QString error;
    QVERIFY2(Preview3DSchema::readEnvironment(reader, out, &outAsset, &error),
             qPrintable(error));
    QCOMPARE(out.mode, EnvironmentMode::Imported);
    QCOMPARE(out.name, env.name);
    QCOMPARE(out.sourceHash, env.sourceHash);
    QCOMPARE(out.dimensions, env.dimensions);
    QCOMPARE(out.yaw, env.yaw);
    QCOMPARE(outAsset, imported.asset);

    // Corrupt payload must fail safely.
    const QString badXml = "<Environment Mode=\"Imported\" Source=\"Embedded\"><Asset Encoding=\"base64-zlib\">AAAA</Asset></Environment>";
    QXmlStreamReader badReader(badXml);
    QVERIFY(badReader.readNextStartElement());
    EnvironmentDesc badOut;
    QByteArray badAsset;
    QVERIFY(!Preview3DSchema::readEnvironment(badReader, badOut, &badAsset, &error));
    QVERIFY(!error.isEmpty());
}

void Preview3DEnvironment_Test::collisionMeshAndWorldTransform()
{
    ImportedModel model;
    ImportedMeshPart solid;
    solid.positions = { QVector3D(-1, -1, 0), QVector3D(1, -1, 0), QVector3D(0, 1, 0),
                        QVector3D(-1, 1, 0), QVector3D(1, 1, 0), QVector3D(0, 2, 0) };
    solid.indices = { 0, 1, 2, 3, 4, 5 };
    solid.materialIndex = 0;
    ImportedMaterial opaque;
    opaque.alphaMode = ImportedMaterial::AlphaMode::Opaque;
    ImportedMaterial blended;
    blended.alphaMode = ImportedMaterial::AlphaMode::Blend;
    model.materials << opaque << blended;
    ImportedMeshPart glass = solid;
    glass.materialIndex = 1;
    model.parts << solid << glass;
    const QByteArray asset = model.encode();
    ImportedModel decoded;
    QString error;
    QVERIFY2(ImportedModel::decode(asset, decoded, &error), qPrintable(error));
    QCOMPARE(decoded.triangleCount(), 4);
    QCOMPARE(decoded.collisionMesh().triangles.size(), 2); // blended excluded

    EnvironmentDesc env;
    env.mode = EnvironmentMode::Imported;
    env.offset = QVector3D(0.5f, -0.25f, 0.1f);
    env.yaw = 90.0;
    RoomBounds room;
    room.minX = -5; room.maxX = 5; room.minY = -5; room.maxY = 5;
    room.minZ = -0.5; room.maxZ = 4;
    CollisionMesh worldMesh = decoded.worldCollisionMesh(env, room);
    QVERIFY(!worldMesh.triangles.isEmpty());
    // Bottom-center anchor maps to room center + offset.
    const QVector3D anchor = decoded.worldPoint(env, room, QVector3D(0, 0, 0));
    QVERIFY((anchor - QVector3D(0.5f, -0.25f, -0.4f)).length() < 0.001f);
    CollisionWorld world;
    QVERIFY(world.addPrototype("env-test", worldMesh));
    world.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 0, 0 },
                      "env-test", QQuaternion(), QVector3D());
    QVERIFY(world.anyHit(anchor + QVector3D(0, 0, 2), QVector3D(0, 0, -1)));
}

void Preview3DEnvironment_Test::importJobRunsAndCancels()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVector<QVector3D> verts = { QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0) };
    QVector<quint16> indices = { 0, 1, 2 };
    const QString path = dir.filePath("job.glb");
    writeSimpleGlb(path, verts, indices);
    EnvironmentImportJob job(path);
    QSignalSpy spy(&job, &EnvironmentImportJob::importFinished);
    job.start();
    QVERIFY(spy.wait(10000));
    QVERIFY(job.result().ok);

    EnvironmentImportJob cancelled(path);
    QSignalSpy cancelSpy(&cancelled, &EnvironmentImportJob::importFinished);
    cancelled.cancel();
    cancelled.start();
    QVERIFY(cancelSpy.wait(10000));
    QVERIFY(!cancelled.result().ok);
    QCOMPARE(cancelled.result().error.code, EnvironmentImportError::Code::Cancelled);
}


void Preview3DEnvironment_Test::normalizationNormalsScalingAndWarnings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QVector<QVector3D> verts = {
        QVector3D(0, 0, 0), QVector3D(2, 0, 0), QVector3D(0, 1, 0)
    };
    const QVector<quint16> indices = { 0, 1, 2 };
    const QString glbPath = dir.filePath("nonormals.glb");
    writeSimpleGlb(glbPath, verts, indices);
    EnvironmentImportResult r = EnvironmentImporter::importFile(glbPath);
    QVERIFY2(r.ok, qPrintable(r.error.message));
    const ImportedMeshPart &part = r.model.parts.first();
    QCOMPARE(part.normals.size(), part.positions.size());
    for (const QVector3D &n : part.normals)
        QVERIFY(qAbs(n.length() - 1.0f) < 0.01f);

    // Runtime dimension scaling and anchor/yaw transform.
    EnvironmentDesc env;
    env.mode = EnvironmentMode::Imported;
    env.dimensions = QVector3D(4, 2, 3);
    env.offset = QVector3D(0, 0, 0);
    env.yaw = 90.0;
    RoomBounds room;
    room.minX = -3; room.maxX = 3;
    room.minY = -2; room.maxY = 2;
    room.minZ = -0.5; room.maxZ = 4;
    const QVector3D extent = r.model.normalizedBoundsMax - r.model.normalizedBoundsMin;
    // Source normalized bounds 2 x 1 x 0; make a model with a Z extent too.
    ImportedModel model = r.model;
    ImportedModel::worldScale(env, model);
    Q_UNUSED(extent);

    ImportedModel box;
    ImportedMeshPart boxPart;
    boxPart.positions = { QVector3D(-1, -1, 0), QVector3D(1, -1, 0), QVector3D(0, 1, 0),
                          QVector3D(-1, 1, 0), QVector3D(1, 1, 0), QVector3D(0, 2, 0) };
    boxPart.indices = { 0, 1, 2, 3, 4, 5 };
    boxPart.normals.resize(boxPart.positions.size());
    boxPart.materialIndex = 0;
    ImportedMaterial mat;
    box.materials << mat;
    box.parts << boxPart;
    box.normalizedBoundsMin = QVector3D(-1, -1, 0);
    box.normalizedBoundsMax = QVector3D(1, 2, 1);
    box.sourceBoundsMin = box.normalizedBoundsMin;
    box.sourceBoundsMax = box.normalizedBoundsMax;
    EnvironmentDesc scaleEnv = env;
    scaleEnv.dimensions = QVector3D(4, 6, 2);
    scaleEnv.yaw = 0.0;
    scaleEnv.offset = QVector3D(0.5f, -0.25f, 0.1f);
    const QVector3D world = box.worldPoint(scaleEnv, room, QVector3D(1, 2, 1));
    const QVector3D expected(float(room.centerX() + 0.5 + 1 * (4.0f / 2.0f)),
                             float(room.centerY() - 0.25 + 2 * (6.0f / 3.0f)),
                             float(room.minZ + 0.1 + 1 * (2.0f / 1.0f)));
    QVERIFY((world - expected).length() < 0.001f);
    QVERIFY((box.normalizedBoundsMax - box.normalizedBoundsMin).length() > 0.0f);

    // Missing OBJ texture inside the model folder is a warning, not a failure.
    QFile obj(dir.filePath("missingtex.obj"));
    QVERIFY(obj.open(QIODevice::WriteOnly));
    obj.write("v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\n"
              "usemtl nofile\nmtllib missingtex.mtl\nf 1 2 3\n");
    obj.close();
    QFile mtl(dir.filePath("missingtex.mtl"));
    QVERIFY(mtl.open(QIODevice::WriteOnly));
    mtl.write("newmtl nofile\nKd 1 1 1\nmap_Kd absent.png\n");
    mtl.close();
    r = EnvironmentImporter::importFile(dir.filePath("missingtex.obj"));
    QVERIFY2(r.ok, qPrintable(r.error.message));
    QVERIFY(!r.warnings.filter(QStringLiteral("Missing OBJ texture")).isEmpty());
}

void Preview3DEnvironment_Test::environmentAssetDecodeAndStore()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("asset.glb");
    writeSimpleGlb(path, { QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0) },
                   { 0, 1, 2 });
    EnvironmentImportResult r = EnvironmentImporter::importFile(path);
    QVERIFY2(r.ok, qPrintable(r.error.message));

    QString error;
    QVERIFY(EnvironmentAsset::fromBytes(r.asset, QStringLiteral("sha256:bad"), &error).isNull());
    QVERIFY(!error.isEmpty());
    QSharedPointer<const EnvironmentAsset> asset = EnvironmentAsset::fromBytes(r.asset, r.hash, &error);
    QVERIFY2(asset != NULL, qPrintable(error));
    QCOMPARE(asset->hash, r.hash);
    QCOMPARE(asset->triangleCount(), 1);
    QCOMPARE(asset->bytes, r.asset);

    QSharedPointer<const EnvironmentAsset> stored;
    QVERIFY(EnvironmentAsset::store(r.asset, stored, &error));
    QCOMPARE(stored->hash, r.hash);
    QSharedPointer<const EnvironmentAsset> cached = EnvironmentAsset::fromStore(r.hash, &error);
    QVERIFY2(cached != NULL, qPrintable(error));
    QCOMPARE(cached->bytes, r.asset);
    QVERIFY(EnvironmentAsset::fromBytes(QByteArray("corrupt"), QString(), &error).isNull());
}

void Preview3DEnvironment_Test::linkedPersistenceAndHash()
{
    EnvironmentDesc env;
    env.mode = EnvironmentMode::Imported;
    env.name = "room.glb";
    env.embedded = false;
    env.sourceHash = "sha256:normalized";
    env.linkedPath = "models/room.glb";
    env.linkedHash = "sha256:rawsource";
    env.dimensions = QVector3D(6, 5, 3);
    QString xml;
    QXmlStreamWriter writer(&xml);
    writer.writeStartElement("Preview3D");
    Preview3DSchema::writeEnvironment(&writer, env);
    writer.writeEndElement();
    QVERIFY(xml.contains("LinkedPath=\"models/room.glb\""));
    QVERIFY(xml.contains("LinkedHash=\"sha256:rawsource\""));
    QVERIFY(!xml.contains("<Asset"));
    QXmlStreamReader reader(xml);
    QVERIFY(reader.readNextStartElement());
    QVERIFY(reader.readNextStartElement());
    EnvironmentDesc out;
    QString error;
    QVERIFY2(Preview3DSchema::readEnvironment(reader, out, nullptr, &error), qPrintable(error));
    QCOMPARE(out.embedded, false);
    QCOMPARE(out.linkedPath, env.linkedPath);
    QCOMPARE(out.linkedHash, env.linkedHash);
    QCOMPARE(out.sourceHash, env.sourceHash);
}

void Preview3DEnvironment_Test::corpusAndMutationFuzz()
{
    const QDir corpus(QCoreApplication::applicationDirPath() + "/corpus");
    QVERIFY2(corpus.exists(), qPrintable(corpus.absolutePath()));
    struct Expect { QString name; EnvironmentImportError::Code code; };
    const QList<Expect> expectations = {
        { "valid.glb", EnvironmentImportError::Code::None },
        { "valid.obj", EnvironmentImportError::Code::None },
        { "truncated.glb", EnvironmentImportError::Code::InvalidFile },
        { "badmagic.glb", EnvironmentImportError::Code::InvalidFile },
        { "draco.glb", EnvironmentImportError::Code::CompressedUnsupported },
        { "external.obj", EnvironmentImportError::Code::ExternalReference },
        { "external.gltf", EnvironmentImportError::Code::ExternalReference },
        { "huge.gltf", EnvironmentImportError::Code::InvalidFile }
    };
    for (const Expect &e : expectations)
    {
        EnvironmentImportResult r = EnvironmentImporter::importFile(corpus.absoluteFilePath(e.name));
        QVERIFY2(r.error.ok() == (e.code == EnvironmentImportError::Code::None),
                 qPrintable(QString("%1: %2").arg(e.name, r.error.message)));
        if (e.code != EnvironmentImportError::Code::None)
            QCOMPARE(r.error.code, e.code);
    }

    QFile valid(corpus.absoluteFilePath("valid.glb"));
    QVERIFY(valid.open(QIODevice::ReadOnly));
    const QByteArray bytes = valid.readAll();
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString mutant = tmp.filePath("mutant.glb");
    QRandomGenerator rng(0x51c0ffee);
    EnvironmentImportOptions quick;
    quick.maxTriangles = 50000;
    quick.maxFileBytes = 4 * 1024 * 1024;
    for (int i = 0; i < 160; ++i)
    {
        QByteArray data = bytes;
        switch (i % 4)
        {
        case 0:
            if (!data.isEmpty())
                data[rng.bounded(data.size())] = char(rng.bounded(256));
            break;
        case 1:
            data.truncate(rng.bounded(1, data.size()));
            break;
        case 2:
            data.append(char(rng.bounded(256)));
            break;
        default:
            if (data.size() > 12)
                data[12 + rng.bounded(qMin(64, data.size() - 12))] = char(rng.bounded(256));
            break;
        }
        QFile out(mutant);
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(data);
        out.close();
        const EnvironmentImportResult r = EnvironmentImporter::importFile(mutant, quick);
        if (!r.ok)
            QVERIFY(!r.error.message.isEmpty());
    }
}


void Preview3DEnvironment_Test::hardLimitTwoMillionTriangles()
{
    EnvironmentImportOptions defaults;
    QCOMPARE(defaults.maxTriangles, 2000000);
    QCOMPARE(defaults.maxFileBytes, 512LL * 1024 * 1024);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QVector<QVector3D> verts = { QVector3D(0, 0, 0), QVector3D(1, 0, 0), QVector3D(0, 1, 0) };
    QVector<quint16> indices;
    indices.reserve(3 * 2000001);
    for (int i = 0; i < 2000001; ++i)
        indices << 0 << 1 << 2;
    const QString path = dir.filePath("toobig.glb");
    writeSimpleGlb(path, verts, indices);
    EnvironmentImportResult r = EnvironmentImporter::importFile(path);
    QVERIFY(!r.ok);
    QCOMPARE(r.error.code, EnvironmentImportError::Code::TooLarge);
    QVERIFY2(r.error.message.contains("2000000"), qPrintable(r.error.message));
}

QTEST_MAIN(Preview3DEnvironment_Test)
