/*
  Q Light Controller Plus
  importedmodel.cpp
*/

#include <QColor>
#include <QCryptographicHash>
#include <QDataStream>
#include <QIODevice>
#include <QtMath>
#include <cstring>
#include "collision/collisionbuilders.h"

#include "importedmodel.h"

namespace preview3d
{

namespace
{

const char kAssetMagic[4] = { 'P', '3', 'D', 'M' };
const quint32 kAssetVersion = 1;

void writeVec3(QDataStream &s, const QVector3D &v)
{
    s << float(v.x()) << float(v.y()) << float(v.z());
}

bool readVec3(QDataStream &s, QVector3D &v)
{
    float x, y, z;
    s >> x >> y >> z;
    if (s.status() != QDataStream::Ok || !qIsFinite(x) || !qIsFinite(y) || !qIsFinite(z))
        return false;
    v = QVector3D(x, y, z);
    return true;
}

void writeVec2(QDataStream &s, const QVector2D &v)
{
    s << float(v.x()) << float(v.y());
}

bool readVec2(QDataStream &s, QVector2D &v)
{
    float x, y;
    s >> x >> y;
    if (s.status() != QDataStream::Ok || !qIsFinite(x) || !qIsFinite(y))
        return false;
    v = QVector2D(x, y);
    return true;
}

} // namespace

bool ImportedModel::isValid() const
{
    if (parts.isEmpty())
        return false;
    for (const ImportedMeshPart &p : parts)
        if (!p.positions.isEmpty() && p.indices.size() >= 3)
            return true;
    return false;
}

int ImportedModel::triangleCount() const
{
    int total = 0;
    for (const ImportedMeshPart &p : parts)
        total += p.indices.size() / 3;
    return total;
}

QByteArray ImportedModel::encode() const
{
    QByteArray data;
    QDataStream s(&data, QIODevice::WriteOnly);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    s.setVersion(QDataStream::Qt_6_0);
#else
    s.setVersion(QDataStream::Qt_5_15);
#endif
    s.writeRawData(kAssetMagic, 4);
    s << kAssetVersion;
    writeVec3(s, sourceBoundsMin);
    writeVec3(s, sourceBoundsMax);
    writeVec3(s, normalizedBoundsMin);
    writeVec3(s, normalizedBoundsMax);
    s << qint32(sourceTriangles);
    s << quint32(materials.size());
    for (const ImportedMaterial &m : materials)
    {
        s << m.name << m.baseColor.rgba() << m.metallic << m.roughness
          << quint8(m.alphaMode) << m.alphaCutoff << m.doubleSided
          << m.textureName << m.textureData;
    }
    s << quint32(parts.size());
    for (const ImportedMeshPart &p : parts)
    {
        s << p.name << qint32(p.materialIndex);
        s << quint32(p.positions.size());
        for (const QVector3D &v : p.positions)
            writeVec3(s, v);
        s << quint32(p.normals.size());
        for (const QVector3D &v : p.normals)
            writeVec3(s, v);
        s << quint32(p.texCoords.size());
        for (const QVector2D &v : p.texCoords)
            writeVec2(s, v);
        s << p.indices;
        s << p.lod1Indices << p.lod2Indices;
    }
    return data;
}

bool ImportedModel::decode(const QByteArray &data, ImportedModel &model, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    if (data.size() < 8 || data.size() > 512 * 1024 * 1024)
        return fail(QStringLiteral("invalid environment asset size"));
    if (memcmp(data.constData(), kAssetMagic, 4) != 0)
        return fail(QStringLiteral("invalid environment asset magic"));
    QDataStream s(data.mid(4));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    s.setVersion(QDataStream::Qt_6_0);
#else
    s.setVersion(QDataStream::Qt_5_15);
#endif
    quint32 version = 0;
    s >> version;
    if (version != kAssetVersion)
        return fail(QStringLiteral("unsupported environment asset version"));
    ImportedModel out;
    if (!readVec3(s, out.sourceBoundsMin) || !readVec3(s, out.sourceBoundsMax) ||
        !readVec3(s, out.normalizedBoundsMin) || !readVec3(s, out.normalizedBoundsMax))
        return fail(QStringLiteral("truncated environment bounds"));
    qint32 sourceTris = 0;
    quint32 matCount = 0;
    s >> sourceTris >> matCount;
    if (s.status() != QDataStream::Ok || matCount > 4096)
        return fail(QStringLiteral("invalid environment materials"));
    out.sourceTriangles = sourceTris;
    for (quint32 i = 0; i < matCount; ++i)
    {
        ImportedMaterial m;
        quint32 rgba = 0;
        quint8 alphaMode = 0;
        s >> m.name >> rgba >> m.metallic >> m.roughness >> alphaMode
          >> m.alphaCutoff >> m.doubleSided >> m.textureName >> m.textureData;
        if (s.status() != QDataStream::Ok || alphaMode > 2 ||
            m.textureData.size() > 128 * 1024 * 1024 ||
            !qIsFinite(m.metallic) || !qIsFinite(m.roughness) ||
            !qIsFinite(m.alphaCutoff))
            return fail(QStringLiteral("invalid environment material"));
        m.baseColor = QColor::fromRgba(rgba);
        m.alphaMode = ImportedMaterial::AlphaMode(alphaMode);
        out.materials << m;
    }
    quint32 partCount = 0;
    s >> partCount;
    if (s.status() != QDataStream::Ok || partCount > 4096)
        return fail(QStringLiteral("invalid environment parts"));
    for (quint32 i = 0; i < partCount; ++i)
    {
        ImportedMeshPart p;
        qint32 matIdx = -1;
        quint32 count = 0;
        s >> p.name >> matIdx;
        if (s.status() != QDataStream::Ok)
            return fail(QStringLiteral("truncated environment part"));
        p.materialIndex = matIdx;
        s >> count;
        if (s.status() != QDataStream::Ok || count > 8000000)
            return fail(QStringLiteral("invalid vertex count"));
        p.positions.reserve(int(count));
        for (quint32 v = 0; v < count; ++v)
        {
            QVector3D pos;
            if (!readVec3(s, pos))
                return fail(QStringLiteral("invalid vertex position"));
            p.positions << pos;
        }
        s >> count;
        if (s.status() != QDataStream::Ok || count > 8000000)
            return fail(QStringLiteral("invalid normal count"));
        p.normals.reserve(int(count));
        for (quint32 v = 0; v < count; ++v)
        {
            QVector3D n;
            if (!readVec3(s, n))
                return fail(QStringLiteral("invalid vertex normal"));
            p.normals << n;
        }
        s >> count;
        if (s.status() != QDataStream::Ok || count > 8000000)
            return fail(QStringLiteral("invalid UV count"));
        p.texCoords.reserve(int(count));
        for (quint32 v = 0; v < count; ++v)
        {
            QVector2D uv;
            if (!readVec2(s, uv))
                return fail(QStringLiteral("invalid UV"));
            p.texCoords << uv;
        }
        s >> p.indices >> p.lod1Indices >> p.lod2Indices;
        if (s.status() != QDataStream::Ok)
            return fail(QStringLiteral("invalid environment indices"));
        for (quint32 idx : p.indices)
            if (int(idx) >= p.positions.size())
                return fail(QStringLiteral("environment index out of range"));
        for (quint32 idx : p.lod1Indices)
            if (int(idx) >= p.positions.size())
                return fail(QStringLiteral("environment LOD index out of range"));
        for (quint32 idx : p.lod2Indices)
            if (int(idx) >= p.positions.size())
                return fail(QStringLiteral("environment LOD index out of range"));
        out.parts << p;
    }
    if (!s.atEnd())
        return fail(QStringLiteral("trailing environment asset data"));
    if (!out.isValid())
        return fail(QStringLiteral("environment asset has no geometry"));
    model = out;
    return true;
}

CollisionMesh ImportedModel::collisionMesh(const QString &name) const
{
    QList<CollisionTriangle> triangles;
    for (const ImportedMeshPart &part : parts)
    {
        ImportedMaterial::AlphaMode alpha = ImportedMaterial::AlphaMode::Opaque;
        if (part.materialIndex >= 0 && part.materialIndex < materials.size())
            alpha = materials.at(part.materialIndex).alphaMode;
        if (alpha == ImportedMaterial::AlphaMode::Blend)
            continue;
        const CollisionMaterial material = alpha == ImportedMaterial::AlphaMode::Mask
                ? CollisionMaterial::Masked : CollisionMaterial::Opaque;
        for (int i = 0; i + 2 < part.indices.size(); i += 3)
        {
            const quint32 ia = part.indices.at(i);
            const quint32 ib = part.indices.at(i + 1);
            const quint32 ic = part.indices.at(i + 2);
            if (int(ia) >= part.positions.size() || int(ib) >= part.positions.size() ||
                int(ic) >= part.positions.size())
                continue;
            CollisionTriangle tri;
            tri.a = part.positions.at(ia);
            tri.b = part.positions.at(ib);
            tri.c = part.positions.at(ic);
            tri.material = material;
            tri.doubleSided = true;
            triangles << tri;
        }
    }
    return collisionMeshFromTriangles(name, triangles, false);
}

namespace
{
QVector3D envWorldScale(const EnvironmentDesc &environment, const ImportedModel &model)
{
    const QVector3D extent = model.normalizedBoundsMax - model.normalizedBoundsMin;
    auto axis = [](float dim, float ext) {
        return (dim > 0.0f && ext > 1e-6f) ? dim / ext : 1.0f;
    };
    return QVector3D(axis(environment.dimensions.x(), extent.x()),
                     axis(environment.dimensions.y(), extent.y()),
                     axis(environment.dimensions.z(), extent.z()));
}
}

QVector3D ImportedModel::worldScale(const EnvironmentDesc &environment,
                                    const ImportedModel &model)
{
    return envWorldScale(environment, model);
}

QVector3D ImportedModel::worldPoint(const EnvironmentDesc &environment,
                                    const RoomBounds &room, const QVector3D &local) const
{
    const QVector3D anchor(float(room.centerX() + environment.offset.x()),
                           float(room.centerY() + environment.offset.y()),
                           float(room.minZ + environment.offset.z()));
    const QQuaternion yawRot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1),
                                                              float(environment.yaw));
    return anchor + yawRot.rotatedVector(local * envWorldScale(environment, *this));
}

QVector3D ImportedModel::worldNormal(const EnvironmentDesc &environment,
                                     const QVector3D &localNormal) const
{
    const QVector3D scale = envWorldScale(environment, *this);
    const QVector3D adjusted(localNormal.x() / qMax(1e-6f, scale.x()),
                             localNormal.y() / qMax(1e-6f, scale.y()),
                             localNormal.z() / qMax(1e-6f, scale.z()));
    const QQuaternion yawRot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1),
                                                              float(environment.yaw));
    return yawRot.rotatedVector(adjusted).normalized();
}

CollisionMesh ImportedModel::worldCollisionMesh(const EnvironmentDesc &environment,
                                                const RoomBounds &room) const
{
    QList<CollisionTriangle> triangles;
    for (const ImportedMeshPart &part : parts)
    {
        ImportedMaterial::AlphaMode alpha = ImportedMaterial::AlphaMode::Opaque;
        if (part.materialIndex >= 0 && part.materialIndex < materials.size())
            alpha = materials.at(part.materialIndex).alphaMode;
        if (alpha == ImportedMaterial::AlphaMode::Blend)
            continue;
        const CollisionMaterial material = alpha == ImportedMaterial::AlphaMode::Mask
                ? CollisionMaterial::Masked : CollisionMaterial::Opaque;
        for (int i = 0; i + 2 < part.indices.size(); i += 3)
        {
            const quint32 ia = part.indices.at(i);
            const quint32 ib = part.indices.at(i + 1);
            const quint32 ic = part.indices.at(i + 2);
            if (int(ia) >= part.positions.size() || int(ib) >= part.positions.size() ||
                int(ic) >= part.positions.size())
                continue;
            CollisionTriangle tri;
            tri.a = worldPoint(environment, room, part.positions.at(ia));
            tri.b = worldPoint(environment, room, part.positions.at(ib));
            tri.c = worldPoint(environment, room, part.positions.at(ic));
            tri.material = material;
            tri.doubleSided = true;
            triangles << tri;
        }
    }
    return collisionMeshFromTriangles(QStringLiteral("environment"), triangles, false);
}

QString environmentHash(const QByteArray &asset)
{
    return QStringLiteral("sha256:") +
            QString::fromLatin1(QCryptographicHash::hash(asset, QCryptographicHash::Sha256).toHex());
}

QByteArray compressEnvironmentAsset(const QByteArray &asset)
{
    return qCompress(asset, 6);
}

bool decompressEnvironmentAsset(const QByteArray &compressed, QByteArray &asset)
{
    const int kMaxBytes = 512 * 1024 * 1024;
    if (compressed.size() < 4 || compressed.size() > kMaxBytes)
        return false;
    const quint32 expected = (quint32(quint8(compressed.at(0))) << 24) |
                             (quint32(quint8(compressed.at(1))) << 16) |
                             (quint32(quint8(compressed.at(2))) << 8) |
                             quint32(quint8(compressed.at(3)));
    if (expected == 0 || expected > quint32(kMaxBytes))
        return false;
    QByteArray result = qUncompress(compressed);
    if (result.isEmpty() || result.size() > kMaxBytes)
        return false;
    asset = result;
    return true;
}

} // namespace preview3d
