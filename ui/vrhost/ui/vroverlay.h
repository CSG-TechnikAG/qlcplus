/*
  Q Light Controller Plus
  vroverlay.h

  Everything VR shows on top of the scene: panels, hands, controllers, pointers,
  the outline of the selection, ghosts and markers. It is built once per frame as
  geometry in the scene and drawn by the graphics card for both eyes. All parts
  have a real place in depth, so the two eyes always see the same thing.
*/

#ifndef VROVERLAY_H
#define VROVERLAY_H

#include <QImage>
#include <QList>
#include <QQuaternion>
#include <QString>
#include <QVector2D>
#include <QVector3D>

#include "preview3duilayer.h"
#include "vrpanel.h"
#include "vrhostui.h"
#include "interaction/vrinteraction.h"

namespace preview3d
{
namespace vr
{

struct VrOverlayPanel
{
    int id = 0;                 //!< 0..11, stays the same for one panel
    QImage image;
    VrPanelTransform transform;
    double opacity = 1.0;
};

/** Pointer of a hand or a controller. */
struct VrOverlayPointer
{
    bool visible = false;
    QVector3D origin;
    QVector3D direction = QVector3D(0, 1, 0);
    bool hasEnd = false;
    QVector3D end;
    bool hit = false;
    bool clickable = false;
    double pressed = 0.0;       //!< 0..1, the dot closes with the click
};

struct VrOverlayController
{
    bool valid = false;
    QVector3D pos;
    QQuaternion rot;
    float trigger = 0.0f;
    float squeeze = 0.0f;
    QVector2D thumbstick;
    bool primary = false;
    bool secondary = false;
    bool menu = false;
};

struct VrOverlayHand
{
    bool valid = false;
    QVector3D joints[26];       //!< order of XR_EXT_hand_tracking
    float radius[26] = { };
    float pinch = 0.0f;
    float grab = 0.0f;
    bool palmMenu = false;      //!< looks into the palm: shows that a pinch opens the menu
    QVector3D palm;
    bool airStick = false;      //!< moves through the scene with the closed hand
    QVector3D airCenter;
    QVector3D airHand;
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

struct VrOverlayScreen
{
    QVector3D corners[4];
    bool selected = false;
    bool hovered = false;
    bool enabled = true;
};

struct VrOverlayFrame
{
    QVector3D eye;              //!< between the two eyes: lines and dots face it
    double floorZ = 0.0;
    double passthrough = 0.0;   //!< 0..1: the real hands are visible, ours step back
    QList<VrOverlayPanel> panels;
    VrOverlayController controllers[2];
    VrOverlayHand hands[2];     //!< a valid hand replaces its controller
    VrOverlayPointer pointers[2];
    VrInteractionPreview preview;
    bool hasSelectionBounds = false;
    QVector3D selectionCenter;
    QVector3D selectionHalfExtents = QVector3D(0.25f, 0.25f, 0.25f);
    QQuaternion selectionOrientation;
    QList<VrOverlayMolleton> molletons;
    QList<VrOverlayScreen> screens;
    double timeSeconds = 0.0;
};

/** Builds what the renderer draws. The vertex lists of out are used again. */
void buildVrOverlay(const VrOverlayFrame &frame, Preview3DUiLayer &out);

/** A message as a picture for a panel. metersPerPixel turns its size into a size in the scene. */
QImage renderVrNotice(const QString &text, bool error);
const double kVrNoticeMetersPerPixel = 0.0011;

} // namespace vr
} // namespace preview3d

#endif // VROVERLAY_H
