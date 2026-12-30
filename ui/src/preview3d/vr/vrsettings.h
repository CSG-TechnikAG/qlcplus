/*
  Q Light Controller Plus
  vrsettings.h

  VR and comfort settings. Loaded from per-user QSettings defaults and also
  stored in the project file so each workspace restores its VR setup.
*/

#ifndef VRSETTINGS_H
#define VRSETTINGS_H

#include <QString>
#include <QVariantMap>

class QXmlStreamReader;
class QXmlStreamWriter;

#define KXMLQLCPreview3DVR QStringLiteral("VR")

namespace preview3d
{
namespace vr
{

struct VrSettings
{
    bool enabled = false;              // opt-in, default off
    QString qualityTier = QStringLiteral("auto");
    double renderScale = 1.0;
    double passthroughBlend = 0.0;     // 0..1, default opaque
    int snapTurnDegrees = 30;          // 0 = off, 15/30/45
    bool smoothTurn = false;
    bool freeLook = true;              // right stick: smooth yaw + pitch
    double smoothTurnSpeed = 90.0;     // deg/s
    double movementSpeed = 2.0;        // m/s
    bool comfortVignette = true;
    bool seatedMode = false;
    double seatedOffset = 0.0;         // m
    bool leftHanded = false;
    bool haptics = true;
    bool showBeams = true;              // geometric beam cones; volumetric smoke scattering always stays active
    double panelScale = 1.0;
    double panelDistance = 1.1;
    double gridSnap = 0.25;            // 0.1/0.25/0.5
    int angleSnap = 15;                // 5/15/45
    bool selectionSync = false;
    double desktopFpsWhileVr = 15.0;
    int fpsTarget = 60;                // 30 / 60 / 90 / 120 / 0 = unlimited
    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;
    double originYaw = 0.0;

    void normalize();
    bool operator==(const VrSettings &o) const;
    bool operator!=(const VrSettings &o) const { return !(*this == o); }

    QVariantMap toVariantMap() const;
    static VrSettings fromVariantMap(const QVariantMap &map);

    static VrSettings load();
    void save() const;

    /** Project-file persistence (child element of <Preview3D>). */
    void writeXml(QXmlStreamWriter *writer) const;
    static bool readXml(QXmlStreamReader &reader, VrSettings &settings,
                        bool *present = nullptr);
};

} // namespace vr
} // namespace preview3d

#endif // VRSETTINGS_H
