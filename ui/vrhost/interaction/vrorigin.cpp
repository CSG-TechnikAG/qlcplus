/*
  Q Light Controller Plus
  vrorigin.cpp
*/

#include <QtMath>

#include "vrorigin.h"
#include "ui/vrsmooth.h"

namespace preview3d
{
namespace vr
{

VrRigConfig VrRigConfig::fromSettings(const VrSettings &settings)
{
    VrRigConfig c;
    c.snapTurnDegrees = settings.snapTurnDegrees;
    c.smoothTurn = settings.smoothTurn;
    c.freeLook = settings.freeLook;
    c.smoothTurnSpeed = settings.smoothTurnSpeed;
    c.movementSpeed = settings.movementSpeed;
    c.comfortVignette = settings.comfortVignette;
    c.seatedMode = settings.seatedMode;
    c.seatedOffset = settings.seatedOffset;
    c.leftHanded = settings.leftHanded;
    c.originX = settings.originX;
    c.originY = settings.originY;
    c.originZ = settings.originZ;
    c.originYaw = settings.originYaw;
    return c;
}

VrOriginRig::VrOriginRig()
{
    reset();
}

void VrOriginRig::setRoom(const RoomBounds &room)
{
    m_room = room;
    // The place where one starts depends on the stage. Before the first room
    // arrives nobody knows it, whatever reset() has worked out until then.
    if (!m_roomKnown)
    {
        m_roomKnown = true;
        reset();
    }
    else
        m_floorTarget = floorHeightAt(m_state.originPos.x(), m_state.originPos.y());
}

void VrOriginRig::setConfig(const VrRigConfig &config)
{
    m_config = config;
}

double VrOriginRig::floorHeightAt(double x, double y) const
{
    if (m_room.stageX > 0.0 && m_room.stageY > 0.0 &&
        x >= 0.0 && x <= m_room.stageX && y >= 0.0 && y <= m_room.stageY)
        return 0.0; // stage deck top
    return m_room.minZ;
}

QVector3D VrOriginRig::defaultOriginPos() const
{
    double x = m_room.centerX();
    double y = m_room.centerY();
    if (m_room.stageX > 0.0 && m_room.stageY > 0.0)
    {
        x = m_room.stageX * 0.5;
        y = m_room.stageY * 0.5;
    }
    x += m_config.originX;
    y += m_config.originY;
    const double floorZ = floorHeightAt(x, y);
    return QVector3D(float(x), float(y),
                     float(floorZ + m_config.originZ +
                           (m_config.seatedMode ? m_config.seatedOffset : 0.0)));
}

void VrOriginRig::reset()
{
    const QVector3D origin = defaultOriginPos();
    const double floorZ = floorHeightAt(origin.x(), origin.y());
    m_floorTarget = floorZ;
    m_floorOriginZ = origin.z();
    m_state.originPos = origin;
    m_state.yawDeg = m_config.originYaw;
    m_state.pitchDeg = 0.0;
    m_state.floorHeight = floorZ;
    m_state.vignette = 0.0;
    m_state.moving = false;
    m_state.turning = false;
    m_state.tracking = true;
    m_snapLatched = false;
    m_smoothedMove = QVector2D();
    m_smoothedTurn = QVector2D();
    m_smoothedVertical = 0.0;
}

void VrOriginRig::recenter()
{
    const QVector3D origin = defaultOriginPos();
    const double floorZ = floorHeightAt(origin.x(), origin.y());
    m_floorTarget = floorZ;
    m_floorOriginZ = origin.z();
    m_state.originPos = origin;
    m_state.yawDeg = 0.0;
    m_state.pitchDeg = 0.0;
    m_state.floorHeight = floorZ;
    m_state.moving = false;
    m_state.turning = false;
    m_state.vignette = 0.0;
    m_snapLatched = false;
    m_smoothedMove = QVector2D();
    m_smoothedTurn = QVector2D();
    m_smoothedVertical = 0.0;
}

QQuaternion VrOriginRig::rigRotation() const
{
    return (QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(m_state.yawDeg)) *
            QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), float(m_state.pitchDeg))).normalized();
}

void VrOriginRig::rotateYaw(double deltaDegrees, const QVector3D &headPhysicalPos)
{
    if (qAbs(deltaDegrees) < 1e-6)
        return;
    const QVector3D headWorld = physicalToWorld(headPhysicalPos);
    m_state.yawDeg += deltaDegrees;
    while (m_state.yawDeg > 180.0) m_state.yawDeg -= 360.0;
    while (m_state.yawDeg <= -180.0) m_state.yawDeg += 360.0;
    m_state.originPos = headWorld - rigRotation().rotatedVector(headPhysicalPos);
}

void VrOriginRig::rotatePitch(double deltaDegrees, const QVector3D &headPhysicalPos)
{
    if (qAbs(deltaDegrees) < 1e-6)
        return;
    const double next = qBound(-85.0, m_state.pitchDeg + deltaDegrees, 85.0);
    if (qAbs(next - m_state.pitchDeg) < 1e-6)
        return;
    const QVector3D headWorld = physicalToWorld(headPhysicalPos);
    m_state.pitchDeg = next;
    m_state.originPos = headWorld - rigRotation().rotatedVector(headPhysicalPos);
}

void VrOriginRig::update(const QVector2D &leftStick, const QVector2D &rightStick,
                         double dtSeconds, bool snapTurnEdge,
                         const QVector3D &headPhysicalPos, bool trackingValid,
                         bool verticalModifier, double headYawDegrees, double lift)
{
    dtSeconds = qBound(0.0, dtSeconds, 0.1);
    m_state.tracking = trackingValid;
    if (!trackingValid)
    {
        m_state.moving = false;
        m_state.turning = false;
        m_state.vignette = 0.0;
        m_smoothedMove = QVector2D();
        m_smoothedTurn = QVector2D();
        m_smoothedVertical = 0.0;
        return;
    }
    QVector2D rawLeft = leftStick;
    QVector2D rawRight = rightStick;
    double verticalInput = 0.0;
    if (verticalModifier && qAbs(rawLeft.y()) > 0.15f)
    {
        verticalInput = double(rawLeft.y());
        rawLeft.setY(0.0f);
    }
    if (qAbs(lift) > 0.001)
        verticalInput = qBound(-1.0, lift, 1.0);
    const bool vertical = verticalModifier || qAbs(lift) > 0.001;
    QVector2D moveStick = rawLeft;
    QVector2D turnStick = rawRight;
    if (m_config.leftHanded)
        qSwap(moveStick, turnStick);
    const double dz = 0.15;
    // The speed starts at zero behind the rest zone and grows gently: one can
    // place oneself exactly and is still fast with the stick at its end.
    QVector2D move;
    const double push = qMin(1.0, double(moveStick.length()));
    if (push > dz)
    {
        const double t = (push - dz) / (1.0 - dz);
        move = moveStick / float(moveStick.length()) * float(t * (0.45 + 0.55 * t));
    }
    const bool movingInput = move.lengthSquared() > 0.0001f;
    const bool rawVertical = qAbs(verticalInput) > 0.0001;
    // Small input smoothing makes starts/stops and free-look feel fluid without
    // adding perceptible latency (14/s reaches ~95% in 200 ms).
    const double smoothRate = 14.0;
    m_smoothedMove = QVector2D(float(vrDamp(m_smoothedMove.x(), move.x(), smoothRate, dtSeconds)),
                               float(vrDamp(m_smoothedMove.y(), move.y(), smoothRate, dtSeconds)));
    const QVector2D continuousTurn(qAbs(turnStick.x()) > dz ? turnStick.x() : 0.0f,
                                   qAbs(turnStick.y()) > dz ? turnStick.y() : 0.0f);
    m_smoothedTurn = QVector2D(float(vrDamp(m_smoothedTurn.x(), continuousTurn.x(), 30.0, dtSeconds)),
                               float(vrDamp(m_smoothedTurn.y(), continuousTurn.y(), 30.0, dtSeconds)));
    if (!vertical)
        m_smoothedVertical = 0.0;
    m_smoothedVertical = vrDamp(m_smoothedVertical, verticalInput, 30.0, dtSeconds);
    if (!vertical)
        m_smoothedVertical = 0.0;
    if (qAbs(m_smoothedMove.x()) < 1e-4f && move.x() == 0.0f)
        m_smoothedMove.setX(0.0f);
    if (qAbs(m_smoothedMove.y()) < 1e-4f && move.y() == 0.0f)
        m_smoothedMove.setY(0.0f);
    if (qAbs(m_smoothedTurn.x()) < 1e-4f && continuousTurn.x() == 0.0f)
        m_smoothedTurn.setX(0.0f);
    if (qAbs(m_smoothedTurn.y()) < 1e-4f && continuousTurn.y() == 0.0f)
        m_smoothedTurn.setY(0.0f);
    if (qAbs(m_smoothedVertical) < 1e-4 && !rawVertical)
        m_smoothedVertical = 0.0;

    bool verticalMoved = false;
    if (qAbs(m_smoothedVertical) > 0.0001)
    {
        const float step = float(m_smoothedVertical * m_config.movementSpeed * dtSeconds);
        const float minZ = float(m_room.minZ - 5.0);
        const float maxZ = float(m_room.maxZ + 10.0);
        const float oldZ = m_state.originPos.z();
        const float newZ = qBound(minZ, oldZ + step, maxZ);
        if (qAbs(newZ - oldZ) > 1e-6f)
        {
            m_state.originPos.setZ(newZ);
            verticalMoved = true;
        }
    }

    double turnDelta = 0.0;
    bool turning = false;
    if (m_config.freeLook)
    {
        const double tx = double(m_smoothedTurn.x());
        const double ty = double(m_smoothedTurn.y());
        const double step = m_config.smoothTurnSpeed * dtSeconds;
        if (qAbs(tx) > 0.0)
        {
            rotateYaw(-tx * step, headPhysicalPos);
            turning = true;
        }
        if (qAbs(ty) > 0.0)
        {
            rotatePitch(ty * step, headPhysicalPos);
            turning = true;
        }
    }
    else if (m_config.smoothTurn)
    {
        const double tx = double(m_smoothedTurn.x());
        if (qAbs(tx) > 0.0)
        {
            rotateYaw(-tx * m_config.smoothTurnSpeed * dtSeconds, headPhysicalPos);
            turning = true;
        }
    }
    else if (m_config.snapTurnDegrees > 0)
    {
        const double tx = double(turnStick.x());
        const bool want = snapTurnEdge || (qAbs(tx) > 0.7 && !m_snapLatched);
        if (want && (m_state.vignette < 0.5 || snapTurnEdge))
        {
            turnDelta = (tx < -0.15 ? 1.0 : (tx > 0.15 ? -1.0 : 0.0)) * m_config.snapTurnDegrees;
            if (snapTurnEdge && qAbs(tx) <= 0.15)
                turnDelta = m_config.snapTurnDegrees;
            turning = qAbs(turnDelta) > 0.01;
            m_snapLatched = true;
        }
        if (qAbs(tx) < 0.3)
            m_snapLatched = false;
    }

    const QQuaternion yawRot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1),
                                                              float(m_state.yawDeg + headYawDegrees));
    const QVector3D forward = yawRot.rotatedVector(QVector3D(0, 1, 0));
    const QVector3D right = yawRot.rotatedVector(QVector3D(1, 0, 0));
    QVector3D delta = (right * m_smoothedMove.x() + forward * m_smoothedMove.y()) *
            float(m_config.movementSpeed * dtSeconds);
    const bool moved = movingInput && delta.lengthSquared() > 1e-10f;
    if (delta.lengthSquared() > 1e-10f)
    {
        // D7: no virtual wall collision; movement is unrestricted horizontally.
        m_state.originPos += delta;
        m_floorTarget = floorHeightAt(m_state.originPos.x(), m_state.originPos.y());
    }
    if (qAbs(turnDelta) > 0.0001)
        rotateYaw(turnDelta, headPhysicalPos);

    const double targetZ = m_floorTarget + m_config.originZ +
            (m_config.seatedMode ? m_config.seatedOffset : 0.0);
    if (qAbs(m_floorOriginZ - targetZ) > 0.0005)
    {
        const double step = qBound(0.0, 1.5 * dtSeconds, qAbs(m_floorOriginZ - targetZ));
        const double delta = targetZ > m_floorOriginZ ? step : -step;
        m_floorOriginZ += delta;
        m_state.originPos.setZ(m_state.originPos.z() + float(delta));
    }
    m_state.floorHeight = m_floorOriginZ - m_config.originZ -
            (m_config.seatedMode ? m_config.seatedOffset : 0.0);
    m_state.moving = moved || verticalMoved || movingInput || rawVertical;
    m_state.turning = turning;
    const double targetVignette = (movingInput || rawVertical || turning) &&
            m_config.comfortVignette ? 1.0 : 0.0;
    m_state.vignette = vrDamp(m_state.vignette, targetVignette, 12.0, dtSeconds);
    if (targetVignette == 0.0 && m_state.vignette < 0.002)
        m_state.vignette = 0.0;
}

QVector3D VrOriginRig::physicalToWorld(const QVector3D &physicalPos) const
{
    return m_state.originPos + rigRotation().rotatedVector(physicalPos);
}

QVector3D VrOriginRig::worldToPhysical(const QVector3D &worldPos) const
{
    return rigRotation().conjugated().rotatedVector(worldPos - m_state.originPos);
}

QQuaternion VrOriginRig::physicalToWorld(const QQuaternion &physicalRot) const
{
    return (rigRotation() * physicalRot).normalized();
}

} // namespace vr
} // namespace preview3d
