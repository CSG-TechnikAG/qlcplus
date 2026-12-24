/*
  Q Light Controller Plus
  importedmodel.h

  Normalized, renderer-neutral environment model plus binary asset encoding.
*/

#ifndef IMPORTEDMODEL_H
#define IMPORTEDMODEL_H

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QSharedPointer>
#include <QString>
#include <QVector2D>
#include <QVector3D>

#include "collision/collisionmesh.h"
#include "scene/preview3dscene.h"

namespace preview3d
{

struct ImportedMaterial
{
    QString name;
    QColor baseColor = QColor(220, 220, 220);
    double metallic = 0.0;
    double roughness = 0.8;
    enum class AlphaMode : quint8 { Opaque = 0, Mask, Blend };
    AlphaMode alphaMode = AlphaMode::Opaque;
    double alphaCutoff = 0.5;
    bool doubleSided = false;
    QString textureName;
    QByteArray textureData;   // encoded image bytes (PNG/JPEG/...)
};

struct ImportedMeshPart
{
    QString name;
    QVector<QVector3D> positions;
    QVector<QVector3D> normals;
    QVector<QVector2D> texCoords;
    QVector<quint32> indices;
    QVector<quint32> lod1Indices;
    QVector<quint32> lod2Indices;
    int materialIndex = -1;
};

struct ImportedModel
{
    QList<ImportedMeshPart> parts;
    QList<ImportedMaterial> materials;
    QVector3D sourceBoundsMin;
    QVector3D sourceBoundsMax;
    QVector3D normalizedBoundsMin;
    QVector3D normalizedBoundsMax;
    int sourceTriangles = 0;
    QString assetHash;      // runtime SHA-256 of encoded asset (not serialized)
    QStringList warnings;

    bool isValid() const;
    int triangleCount() const;
    QByteArray encode() const;
    static bool decode(const QByteArray &data, ImportedModel &model,
                       QString *error = nullptr);

    /** Collision mesh in normalized local space, excluding alpha-blended faces. */
    CollisionMesh collisionMesh(const QString &name = QStringLiteral("environment")) const;

    /** Collision mesh transformed into world space for the given descriptor/room. */
    CollisionMesh worldCollisionMesh(const EnvironmentDesc &environment,
                                     const RoomBounds &room) const;

    QVector3D worldPoint(const EnvironmentDesc &environment,
                         const RoomBounds &room, const QVector3D &local) const;
    QVector3D worldNormal(const EnvironmentDesc &environment,
                          const QVector3D &localNormal) const;
    static QVector3D worldScale(const EnvironmentDesc &environment,
                                const ImportedModel &model);
};

QString environmentHash(const QByteArray &asset);
QByteArray compressEnvironmentAsset(const QByteArray &asset);
bool decompressEnvironmentAsset(const QByteArray &compressed, QByteArray &asset);

} // namespace preview3d

#endif // IMPORTEDMODEL_H
