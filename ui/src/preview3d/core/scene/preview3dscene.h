/*
  Q Light Controller Plus
  preview3dscene.h

  Renderer-neutral, serializable SceneLayout. QtCore + QtGui value types only.
*/

#ifndef PREVIEW3DSCENE_H
#define PREVIEW3DSCENE_H

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QStringList>
#include <QQuaternion>
#include <QString>
#include <QVector3D>
#include <QtGlobal>

#include "fixturetypes.h"
#include "lighting/fixturedescriptor.h"
#include "trussgeometry.h"

namespace preview3d
{

using SceneRevision = quint64;

enum class LiveSource : quint8
{
    None = 0,
    Operate = 1,
    DesignLivePreview = 2
};

struct RoomBounds
{
    double minX = -5.0;
    double maxX = 5.0;
    double minY = -5.0;
    double maxY = 5.0;
    double minZ = -0.5;
    double maxZ = 4.0;
    double stageX = 4.0;
    double stageY = 3.0;

    double centerX() const { return (minX + maxX) * 0.5; }
    double centerY() const { return (minY + maxY) * 0.5; }
    double width() const { return maxX - minX; }
    double depth() const { return maxY - minY; }
    double height() const { return maxZ - minZ; }
};

struct LightingSettings
{
    double ambientLevel = 0.15;

    bool operator==(const LightingSettings &o) const
    {
        return qFuzzyCompare(ambientLevel + 1.0, o.ambientLevel + 1.0);
    }
};

enum class EnvironmentMode : quint8
{
    Cuboid = 0,
    Imported = 1
};

struct EnvironmentDesc
{
    EnvironmentMode mode = EnvironmentMode::Cuboid;
    QString name;
    QString sourceHash;
    QString linkedPath;
    QString linkedHash;     // raw linked source file SHA-256
    bool embedded = true;
    bool collision = true;
    QVector3D dimensions;   // Width (X) x Depth (Y) x Height (Z), metres
    QVector3D offset;       // Relative to the room center/floor
    double yaw = 0.0;       // degrees

    bool operator==(const EnvironmentDesc &o) const
    {
        return mode == o.mode && name == o.name && sourceHash == o.sourceHash &&
               linkedPath == o.linkedPath && linkedHash == o.linkedHash &&
               embedded == o.embedded &&
               collision == o.collision && dimensions == o.dimensions &&
               offset == o.offset && qFuzzyCompare(yaw + 1.0, o.yaw + 1.0);
    }
};

struct TrussPiece
{
    int id = 0;
    TrussType type = TrussType::Box;
    TrussType profile = TrussType::Box;
    double length = 4.0;
    double width = 0.30;
    double height = 0.30;
    double bayLength = 0.5;
    QVector3D pos = QVector3D(0.0, 0.0, 3.5);
    QQuaternion rot;
    bool visible = true;
    QColor color = QColor(168, 178, 190);
};

struct TrussLinkData
{
    int a = 0;
    int aPort = 0;
    int b = 0;
    int bPort = 0;
    QQuaternion relRot;
    QVector3D relT;
};

struct FixturePlacementKey
{
    quint32 fixtureId = 0;
    int headIndex = 0;
    int linkedIndex = 0;

    bool operator==(const FixturePlacementKey &o) const
    {
        return fixtureId == o.fixtureId && headIndex == o.headIndex &&
               linkedIndex == o.linkedIndex;
    }
};

inline uint qHash(const FixturePlacementKey &k, uint seed = 0)
{
    return ::qHash(k.fixtureId, seed) ^
           (::qHash(k.headIndex, seed + 17) << 1) ^
           (::qHash(k.linkedIndex, seed + 31) << 2);
}


/** A display/visual screen in the 3D Preview world (mirrors the fields of the
 *  Music Mode screens that are relevant to presentation and navigation). */
struct ScreenDesc
{
    int id = 0;
    QString name;
    int type = 0;                       //!< ScreenSurface::Type
    int role = 0;                       //!< ScreenSurface::Role
    bool enabled = true;
    bool placed = true;
    QVector3D pos = QVector3D(2.0f, 0.0f, 2.5f);
    double width = 3.2;
    double height = 1.8;
    double yaw = 0.0;                   //!< degrees, 0 = facing +Y
    double pitch = 0.0;                 //!< degrees, 90 = up
    double minDistance = 2.0;
    double maxDistance = 12.0;
    double pixelPitch = 0.0;
    double peakBrightness = 1.0;
    double blackLevel = 0.0;
    double ambientLight = 0.0;
    double latencyMs = 30.0;
    double maxOutput = 1.0;

    QQuaternion rotation() const
    {
        return QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw))
                * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), float(pitch));
    }

    bool operator==(const ScreenDesc &o) const
    {
        return id == o.id && name == o.name && type == o.type && role == o.role &&
                enabled == o.enabled && placed == o.placed && pos == o.pos &&
                qFuzzyCompare(width + 1.0, o.width + 1.0) &&
                qFuzzyCompare(height + 1.0, o.height + 1.0) &&
                qFuzzyCompare(yaw + 1.0, o.yaw + 1.0) &&
                qFuzzyCompare(pitch + 1.0, o.pitch + 1.0) &&
                qFuzzyCompare(minDistance + 1.0, o.minDistance + 1.0) &&
                qFuzzyCompare(maxDistance + 1.0, o.maxDistance + 1.0) &&
                qFuzzyCompare(pixelPitch + 1.0, o.pixelPitch + 1.0) &&
                qFuzzyCompare(peakBrightness + 1.0, o.peakBrightness + 1.0) &&
                qFuzzyCompare(blackLevel + 1.0, o.blackLevel + 1.0) &&
                qFuzzyCompare(ambientLight + 1.0, o.ambientLight + 1.0) &&
                qFuzzyCompare(latencyMs + 1.0, o.latencyMs + 1.0) &&
                qFuzzyCompare(maxOutput + 1.0, o.maxOutput + 1.0);
    }
    bool operator!=(const ScreenDesc &o) const { return !(*this == o); }
};

// Common alternative names used by integrations.
using ScreenSurfaceDesc = ScreenDesc;
using Preview3DScreen = ScreenDesc;

struct FixturePlacement
{
    FixturePlacementKey key;
    QString name;
    QString typeName;
    QString modelName;
    QVector3D pos;                      // world metres
    double yaw = 0.0;                   // degrees
    double pitch = 0.0;                 // degrees
    bool placed = false;                // present in the Fixture Monitor
    bool visible = true;
    QColor gelColor = QColor(232, 232, 228);
    QVector3D size = QVector3D(0.25, 0.25, 0.25);
    double beamDeg = 25.0;
    FixtureVisualType visualType = FixtureVisualType::Par;
    int ledCols = 1;
    int ledRows = 1;
    bool hazer = false;
    bool hasLight = true;
    double smokeIntensity = 1.0;
    FixtureCalibration calibration;
};

struct FixtureLiveState
{
    QByteArray values;
    quint64 sequence = 0;
    double timestampSeconds = 0.0;
    LiveSource source = LiveSource::None;
};

struct SceneLiveState
{
    quint64 sequence = 0;
    LiveSource source = LiveSource::None;
    double timeSeconds = 0.0;
    QHash<quint32, FixtureLiveState> fixtures;
};

struct Preview3DScene
{
    SceneRevision revision = 0;
    RoomBounds room;
    EnvironmentDesc environment;
    LightingSettings lighting;
    QList<TrussPiece> trusses;
    QList<TrussLinkData> links;
    QList<FixturePlacement> placements;
    QList<FixtureDescriptor> descriptors;
    QList<ScreenDesc> screens;
    bool screensEnabled = false;
    QImage screenPicture;               //!< picture shown on the screens (Format_RGB32)
    QStringList assetHashes;
    bool gridVisible = true;
    bool beamPreview = false;
    bool livePreview = false;          // D2: explicit Design-mode live preview
    quint8 molletonSides = 0;          // stage molleton walls (MolletonSide bits)
};

} // namespace preview3d

#endif // PREVIEW3DSCENE_H
