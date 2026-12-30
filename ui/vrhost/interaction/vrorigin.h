/*
  Q Light Controller Plus
  vrorigin.h

  VR origin rig: physical room-scale + artificial locomotion, snap/smooth
  turning, seated offset, comfort vignette, recenter and D7 floor/stage
  step-up without virtual wall collision.
*/

#ifndef VRORIGIN_H
#define VRORIGIN_H

#include <QQuaternion>
#include <QVector2D>
#include <QVector3D>

#include "scene/preview3dscene.h"
#include "vrsettings.h"

namespace preview3d
{
namespace vr
{

struct VrRigConfig
{
    int snapTurnDegrees = 30;
    bool smoothTurn = false;
    bool freeLook = false;
    double smoothTurnSpeed = 90.0;
    double movementSpeed = 2.0;
    bool comfortVignette = true;
    bool seatedMode = false;
    double seatedOffset = 0.0;
    bool leftHanded = false;
    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;
    double originYaw = 0.0;

    static VrRigConfig fromSettings(const VrSettings &settings);
};

struct VrRigState
{
    QVector3D originPos;
    double yawDeg = 0.0;
    double pitchDeg = 0.0;
    double floorHeight = 0.0;
    double vignette = 0.0;
    bool moving = false;
    bool turning = false;
    bool tracking = true;
};

class VrOriginRig
{
public:
    VrOriginRig();

    void setRoom(const RoomBounds &room);
    const RoomBounds &room() const { return m_room; }
    void setConfig(const VrRigConfig &config);
    const VrRigConfig &config() const { return m_config; }
    void reset();
    void recenter();

    /** Steering input per frame; input vectors are x=strafe, y=forward.
     *  Holding the physical left side/grip trigger and pushing its stick
     *  forward/back moves the rig vertically. headYawDegrees: "forward" is where
     *  the head looks. lift: up and down without a stick, -1..1. */
    void update(const QVector2D &leftStick, const QVector2D &rightStick,
                double dtSeconds, bool snapTurnEdge,
                const QVector3D &headPhysicalPos = QVector3D(),
                bool trackingValid = true, bool verticalModifier = false,
                double headYawDegrees = 0.0, double lift = 0.0);

    void rotateYaw(double deltaDegrees, const QVector3D &headPhysicalPos = QVector3D());
    void rotatePitch(double deltaDegrees, const QVector3D &headPhysicalPos = QVector3D());
    QQuaternion rigRotation() const;

    QVector3D physicalToWorld(const QVector3D &physicalPos) const;
    QVector3D worldToPhysical(const QVector3D &worldPos) const;
    QQuaternion physicalToWorld(const QQuaternion &physicalRot) const;

    double floorHeightAt(double x, double y) const;
    QVector3D defaultOriginPos() const;
    const VrRigState &state() const { return m_state; }

private:
    RoomBounds m_room;
    VrRigConfig m_config;
    VrRigState m_state;
    bool m_roomKnown = false;
    bool m_snapLatched = false;
    double m_floorTarget = 0.0;
    double m_floorOriginZ = 0.0;
    QVector2D m_smoothedMove;
    QVector2D m_smoothedTurn;
    double m_smoothedVertical = 0.0;
};

} // namespace vr
} // namespace preview3d

#endif // VRORIGIN_H
