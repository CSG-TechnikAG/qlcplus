/*
  Q Light Controller Plus
  vrsettings.cpp
*/

#include <QSettings>
#include <QtMath>

#include "vrsettings.h"

namespace preview3d
{
namespace vr
{

namespace
{
#define VR_KEY_PREFIX QStringLiteral("preview3d/vr/")
const QString kEnabled = VR_KEY_PREFIX + QStringLiteral("enabled");
const QString kTier = VR_KEY_PREFIX + QStringLiteral("tier");
const QString kRenderScale = VR_KEY_PREFIX + QStringLiteral("renderScale");
const QString kPassthrough = VR_KEY_PREFIX + QStringLiteral("passthroughBlend");
const QString kSnapTurn = VR_KEY_PREFIX + QStringLiteral("snapTurnDegrees");
const QString kSmoothTurn = VR_KEY_PREFIX + QStringLiteral("smoothTurn");
const QString kFreeLook = VR_KEY_PREFIX + QStringLiteral("freeLook");
const QString kSmoothSpeed = VR_KEY_PREFIX + QStringLiteral("smoothTurnSpeed");
const QString kMoveSpeed = VR_KEY_PREFIX + QStringLiteral("movementSpeed");
const QString kVignette = VR_KEY_PREFIX + QStringLiteral("comfortVignette");
const QString kSeated = VR_KEY_PREFIX + QStringLiteral("seatedMode");
const QString kSeatedOffset = VR_KEY_PREFIX + QStringLiteral("seatedOffset");
const QString kLeftHanded = VR_KEY_PREFIX + QStringLiteral("leftHanded");
const QString kHaptics = VR_KEY_PREFIX + QStringLiteral("haptics");
const QString kShowBeams = VR_KEY_PREFIX + QStringLiteral("showBeams");
const QString kPanelScale = VR_KEY_PREFIX + QStringLiteral("panelScale");
const QString kPanelDistance = VR_KEY_PREFIX + QStringLiteral("panelDistance");
const QString kGridSnap = VR_KEY_PREFIX + QStringLiteral("gridSnap");
const QString kAngleSnap = VR_KEY_PREFIX + QStringLiteral("angleSnap");
const QString kSelectionSync = VR_KEY_PREFIX + QStringLiteral("selectionSync");
const QString kDesktopFps = VR_KEY_PREFIX + QStringLiteral("desktopFpsWhileVr");
const QString kOriginX = VR_KEY_PREFIX + QStringLiteral("originX");
const QString kOriginY = VR_KEY_PREFIX + QStringLiteral("originY");
const QString kOriginZ = VR_KEY_PREFIX + QStringLiteral("originZ");
const QString kOriginYaw = VR_KEY_PREFIX + QStringLiteral("originYaw");
}

bool VrSettings::operator==(const VrSettings &o) const
{
    return enabled == o.enabled && qualityTier == o.qualityTier &&
           qFuzzyCompare(renderScale + 1.0, o.renderScale + 1.0) &&
           qFuzzyCompare(passthroughBlend + 1.0, o.passthroughBlend + 1.0) &&
           snapTurnDegrees == o.snapTurnDegrees && smoothTurn == o.smoothTurn &&
           freeLook == o.freeLook &&
           qFuzzyCompare(smoothTurnSpeed + 1.0, o.smoothTurnSpeed + 1.0) &&
           qFuzzyCompare(movementSpeed + 1.0, o.movementSpeed + 1.0) &&
           comfortVignette == o.comfortVignette && seatedMode == o.seatedMode &&
           qFuzzyCompare(seatedOffset + 1.0, o.seatedOffset + 1.0) &&
           leftHanded == o.leftHanded && haptics == o.haptics &&
           showBeams == o.showBeams &&
           qFuzzyCompare(panelScale + 1.0, o.panelScale + 1.0) &&
           qFuzzyCompare(panelDistance + 1.0, o.panelDistance + 1.0) &&
           qFuzzyCompare(gridSnap + 1.0, o.gridSnap + 1.0) &&
           angleSnap == o.angleSnap && selectionSync == o.selectionSync &&
           qFuzzyCompare(desktopFpsWhileVr + 1.0, o.desktopFpsWhileVr + 1.0) &&
           qFuzzyCompare(originX + 1.0, o.originX + 1.0) &&
           qFuzzyCompare(originY + 1.0, o.originY + 1.0) &&
           qFuzzyCompare(originZ + 1.0, o.originZ + 1.0) &&
           qFuzzyCompare(originYaw + 1.0, o.originYaw + 1.0);
}

void VrSettings::normalize()
{
    if (qualityTier != QStringLiteral("rt-hw") &&
        qualityTier != QStringLiteral("rt-reduced") &&
        qualityTier != QStringLiteral("raster"))
        qualityTier = QStringLiteral("auto");
    renderScale = qBound(0.5, qIsFinite(renderScale) ? renderScale : 1.0, 2.0);
    passthroughBlend = qBound(0.0, qIsFinite(passthroughBlend) ? passthroughBlend : 0.0, 1.0);
    if (snapTurnDegrees != 0 && snapTurnDegrees != 15 &&
        snapTurnDegrees != 30 && snapTurnDegrees != 45)
        snapTurnDegrees = 30;
    smoothTurnSpeed = qBound(30.0, qIsFinite(smoothTurnSpeed) ? smoothTurnSpeed : 90.0, 240.0);
    movementSpeed = qBound(0.5, qIsFinite(movementSpeed) ? movementSpeed : 2.0, 6.0);
    seatedOffset = qBound(-1.0, qIsFinite(seatedOffset) ? seatedOffset : 0.0, 2.0);
    panelScale = qBound(0.5, qIsFinite(panelScale) ? panelScale : 1.0, 2.0);
    panelDistance = qBound(0.3, qIsFinite(panelDistance) ? panelDistance : 0.65, 2.0);
    if (gridSnap < 0.1) gridSnap = 0.1;
    else if (gridSnap < 0.25) gridSnap = 0.1;
    else if (gridSnap < 0.5) gridSnap = 0.25;
    else gridSnap = 0.5;
    if (angleSnap != 5 && angleSnap != 15 && angleSnap != 45)
        angleSnap = 15;
    desktopFpsWhileVr = qBound(5.0, qIsFinite(desktopFpsWhileVr) ? desktopFpsWhileVr : 15.0, 60.0);
    if (!qIsFinite(originX)) originX = 0.0;
    if (!qIsFinite(originY)) originY = 0.0;
    if (!qIsFinite(originZ)) originZ = 0.0;
    if (!qIsFinite(originYaw)) originYaw = 0.0;
}

QVariantMap VrSettings::toVariantMap() const
{
    QVariantMap map;
    map["enabled"] = enabled;
    map["qualityTier"] = qualityTier;
    map["renderScale"] = renderScale;
    map["passthroughBlend"] = passthroughBlend;
    map["snapTurnDegrees"] = snapTurnDegrees;
    map["smoothTurn"] = smoothTurn;
    map["freeLook"] = freeLook;
    map["smoothTurnSpeed"] = smoothTurnSpeed;
    map["movementSpeed"] = movementSpeed;
    map["comfortVignette"] = comfortVignette;
    map["seatedMode"] = seatedMode;
    map["seatedOffset"] = seatedOffset;
    map["leftHanded"] = leftHanded;
    map["haptics"] = haptics;
    map["showBeams"] = showBeams;
    map["panelScale"] = panelScale;
    map["panelDistance"] = panelDistance;
    map["gridSnap"] = gridSnap;
    map["angleSnap"] = angleSnap;
    map["selectionSync"] = selectionSync;
    map["desktopFpsWhileVr"] = desktopFpsWhileVr;
    map["originX"] = originX;
    map["originY"] = originY;
    map["originZ"] = originZ;
    map["originYaw"] = originYaw;
    return map;
}

VrSettings VrSettings::fromVariantMap(const QVariantMap &map)
{
    VrSettings s;
    s.enabled = map.value("enabled", s.enabled).toBool();
    s.qualityTier = map.value("qualityTier", s.qualityTier).toString();
    s.renderScale = map.value("renderScale", s.renderScale).toDouble();
    s.passthroughBlend = map.value("passthroughBlend", s.passthroughBlend).toDouble();
    s.snapTurnDegrees = map.value("snapTurnDegrees", s.snapTurnDegrees).toInt();
    s.smoothTurn = map.value("smoothTurn", s.smoothTurn).toBool();
    s.freeLook = map.value("freeLook", s.freeLook).toBool();
    s.smoothTurnSpeed = map.value("smoothTurnSpeed", s.smoothTurnSpeed).toDouble();
    s.movementSpeed = map.value("movementSpeed", s.movementSpeed).toDouble();
    s.comfortVignette = map.value("comfortVignette", s.comfortVignette).toBool();
    s.seatedMode = map.value("seatedMode", s.seatedMode).toBool();
    s.seatedOffset = map.value("seatedOffset", s.seatedOffset).toDouble();
    s.leftHanded = map.value("leftHanded", s.leftHanded).toBool();
    s.haptics = map.value("haptics", s.haptics).toBool();
    s.showBeams = map.value("showBeams", s.showBeams).toBool();
    s.panelScale = map.value("panelScale", s.panelScale).toDouble();
    s.panelDistance = map.value("panelDistance", s.panelDistance).toDouble();
    s.gridSnap = map.value("gridSnap", s.gridSnap).toDouble();
    s.angleSnap = map.value("angleSnap", s.angleSnap).toInt();
    s.selectionSync = map.value("selectionSync", s.selectionSync).toBool();
    s.desktopFpsWhileVr = map.value("desktopFpsWhileVr", s.desktopFpsWhileVr).toDouble();
    s.originX = map.value("originX", s.originX).toDouble();
    s.originY = map.value("originY", s.originY).toDouble();
    s.originZ = map.value("originZ", s.originZ).toDouble();
    s.originYaw = map.value("originYaw", s.originYaw).toDouble();
    s.normalize();
    return s;
}

VrSettings VrSettings::load()
{
    QSettings settings;
    VrSettings s;
    s.enabled = settings.value(kEnabled, false).toBool();
    s.qualityTier = settings.value(kTier, s.qualityTier).toString();
    s.renderScale = settings.value(kRenderScale, s.renderScale).toDouble();
    s.passthroughBlend = settings.value(kPassthrough, 0.0).toDouble();
    s.snapTurnDegrees = settings.value(kSnapTurn, s.snapTurnDegrees).toInt();
    s.smoothTurn = settings.value(kSmoothTurn, false).toBool();
    s.freeLook = settings.value(kFreeLook, true).toBool();
    s.smoothTurnSpeed = settings.value(kSmoothSpeed, s.smoothTurnSpeed).toDouble();
    s.movementSpeed = settings.value(kMoveSpeed, s.movementSpeed).toDouble();
    s.comfortVignette = settings.value(kVignette, true).toBool();
    s.seatedMode = settings.value(kSeated, false).toBool();
    s.seatedOffset = settings.value(kSeatedOffset, s.seatedOffset).toDouble();
    s.leftHanded = settings.value(kLeftHanded, false).toBool();
    s.haptics = settings.value(kHaptics, true).toBool();
    s.showBeams = settings.value(kShowBeams, true).toBool();
    s.panelScale = settings.value(kPanelScale, s.panelScale).toDouble();
    s.panelDistance = settings.value(kPanelDistance, s.panelDistance).toDouble();
    if (qAbs(s.panelDistance - 0.65) < 0.002)
        s.panelDistance = 1.1; // migrate old close-to-face default
    s.gridSnap = settings.value(kGridSnap, s.gridSnap).toDouble();
    s.angleSnap = settings.value(kAngleSnap, s.angleSnap).toInt();
    s.selectionSync = settings.value(kSelectionSync, false).toBool();
    s.desktopFpsWhileVr = settings.value(kDesktopFps, s.desktopFpsWhileVr).toDouble();
    s.originX = settings.value(kOriginX, s.originX).toDouble();
    s.originY = settings.value(kOriginY, s.originY).toDouble();
    s.originZ = settings.value(kOriginZ, s.originZ).toDouble();
    s.originYaw = settings.value(kOriginYaw, s.originYaw).toDouble();
    s.normalize();
    return s;
}

void VrSettings::save() const
{
    QSettings settings;
    VrSettings normalized = *this;
    normalized.normalize();
    settings.setValue(kEnabled, normalized.enabled);
    settings.setValue(kTier, normalized.qualityTier);
    settings.setValue(kRenderScale, normalized.renderScale);
    settings.setValue(kPassthrough, normalized.passthroughBlend);
    settings.setValue(kSnapTurn, normalized.snapTurnDegrees);
    settings.setValue(kSmoothTurn, normalized.smoothTurn);
    settings.setValue(kFreeLook, normalized.freeLook);
    settings.setValue(kSmoothSpeed, normalized.smoothTurnSpeed);
    settings.setValue(kMoveSpeed, normalized.movementSpeed);
    settings.setValue(kVignette, normalized.comfortVignette);
    settings.setValue(kSeated, normalized.seatedMode);
    settings.setValue(kSeatedOffset, normalized.seatedOffset);
    settings.setValue(kLeftHanded, normalized.leftHanded);
    settings.setValue(kHaptics, normalized.haptics);
    settings.setValue(kShowBeams, normalized.showBeams);
    settings.setValue(kPanelScale, normalized.panelScale);
    settings.setValue(kPanelDistance, normalized.panelDistance);
    settings.setValue(kGridSnap, normalized.gridSnap);
    settings.setValue(kAngleSnap, normalized.angleSnap);
    settings.setValue(kSelectionSync, normalized.selectionSync);
    settings.setValue(kDesktopFps, normalized.desktopFpsWhileVr);
    settings.setValue(kOriginX, normalized.originX);
    settings.setValue(kOriginY, normalized.originY);
    settings.setValue(kOriginZ, normalized.originZ);
    settings.setValue(kOriginYaw, normalized.originYaw);
    settings.sync();
}

} // namespace vr
} // namespace preview3d
