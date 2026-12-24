/*
  Q Light Controller Plus
  vroverlay.h

  Stereo eye overlay painter: VR panels, controller models/aim rays, selection
  outline, manipulation ghost, mode badge and notices. Uses the same projection
  as the stereo scene renderer.
*/

#ifndef VROVERLAY_H
#define VROVERLAY_H

#include <QImage>
#include <QList>
#include <QQuaternion>
#include <QString>
#include <QVector3D>

#include "vrpanel.h"
#include "vrhostui.h"
#include "interaction/vrinteraction.h"

namespace preview3d
{
namespace vr
{

struct VrOverlayPanel
{
    QImage image;
    VrPanelTransform transform;
};

struct VrOverlayController
{
    bool valid = false;
    QVector3D pos;
    QQuaternion rot;
    bool aimValid = false;
    QVector3D aimOrigin;
    QVector3D aimDirection = QVector3D(0, 1, 0);
    bool hasRayEnd = false;
    QVector3D rayEnd;
    bool rayHit = false;
    bool rayClickable = false;
    bool triggerDown = false;
};

struct VrOverlayMolleton
{
    QVector3D center;
    QVector3D tangent;
    QVector3D normal;
    double width = 0.0;
    double height = 0.0;
    bool enabled = false;
    bool hovered = false;
};

struct VrOverlayFrame
{
    QVector3D eye;
    QVector3D right;
    QVector3D up;
    QVector3D forward;
    double fovY = 1.0;
    bool asymmetricFov = false;
    double fovLeft = -0.5;
    double fovRight = 0.5;
    double fovUp = 0.5;
    double fovDown = -0.5;
    int width = 1;
    int height = 1;
    QList<VrOverlayPanel> panels;
    VrOverlayController controllers[2];
    VrInteractionPreview preview;
    bool hasSelectionBounds = false;
    QVector3D selectionCenter;
    QVector3D selectionHalfExtents = QVector3D(0.25f, 0.25f, 0.25f);
    QQuaternion selectionOrientation;
    QList<VrOverlayMolleton> molletons;
    QString modeBadge;
    QString notice;
    bool noticeError = false;
    bool trackingValid = true;
    double vignette = 0.0;
};

void paintVrOverlay(QImage &image, const VrOverlayFrame &frame);

} // namespace vr
} // namespace preview3d

#endif // VROVERLAY_H
