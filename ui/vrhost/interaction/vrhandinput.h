/*
  Q Light Controller Plus
  vrhandinput.h

  Turns tracked hands and controllers into calm pointers: a filter that removes
  the trembling of a hand without adding a delay to fast moves, and the gestures
  of bare hands.

  Everything here is in the physical space of the headset, before the rig moves
  it into the scene. Moving through the scene therefore never disturbs a pointer.
*/

#ifndef VRHANDINPUT_H
#define VRHANDINPUT_H

#include <QQuaternion>
#include <QVector2D>
#include <QVector3D>

namespace preview3d
{
namespace vr
{

/** "One Euro" filter: strong while something is nearly still, open while it moves fast. */
class VrSteadyVector
{
public:
    explicit VrSteadyVector(double minCutoff = 1.4, double beta = 0.9)
        : m_minCutoff(minCutoff), m_beta(beta) { }

    void reset() { m_valid = false; }
    bool isValid() const { return m_valid; }
    /** steadiness 0..1: more than usual, for the moment in which one clicks */
    QVector3D update(const QVector3D &raw, double dtSeconds, double steadiness = 0.0);
    QVector3D value() const { return m_value; }

private:
    double m_minCutoff;
    double m_beta;
    bool m_valid = false;
    QVector3D m_value;
    QVector3D m_last;
    QVector3D m_speed;
};

/** Pointer of a controller or a hand: steady origin and direction. */
class VrSteadyAim
{
public:
    void reset();
    void update(const QVector3D &origin, const QVector3D &direction, double dtSeconds,
                double steadiness = 0.0);
    QVector3D origin() const { return m_origin.value(); }
    QVector3D direction() const { return m_direction; }

private:
    VrSteadyVector m_origin{ 2.2, 14.0 };
    VrSteadyVector m_dir{ 0.9, 4.5 };
    QVector3D m_direction = QVector3D(0, 1, 0);
};

/** Joints of one hand, order of XR_EXT_hand_tracking. */
struct VrHandPose
{
    bool valid = false;
    QVector3D pos[26];
    float radius[26] = { };
    /** Aim of the headset itself, where the runtime offers one. */
    bool runtimeAimValid = false;
    QVector3D runtimeAimOrigin;
    QVector3D runtimeAimDirection;
    /** The system uses the hand for its own menu: no clicks now. */
    bool systemGesture = false;
    /** The runtime has recognized its own menu gesture. */
    bool runtimeMenu = false;
};

struct VrHandState
{
    bool tracked = false;
    float pinch = 0.0f;             //!< 0 open .. 1 thumb touches index finger
    float grab = 0.0f;              //!< 0 flat .. 1 fist
    bool pinching = false;          //!< click
    bool grabbing = false;          //!< fist: hold something
    bool pointing = false;          //!< index finger stretched, for pressing buttons
    bool palmToFace = false;        //!< one looks into the own palm
    bool menuPressed = false;       //!< palm to the face and pinched, only in the frame it happens
    QVector3D aimOrigin;
    QVector3D aimDirection = QVector3D(0, 1, 0);
    QVector3D palm;
    QVector3D palmNormal;           //!< out of the palm
    QVector3D fingertip;            //!< tip of the index finger
    QQuaternion rotation;           //!< fingers = +Y, back of the hand = +Z
};

class VrHandInput
{
public:
    explicit VrHandInput(bool left) : m_left(left) { }

    void reset();
    const VrHandState &update(const VrHandPose &pose, const QVector3D &headPos,
                              const QQuaternion &headRot, double dtSeconds);
    const VrHandState &state() const { return m_state; }

private:
    bool m_left;
    VrHandState m_state;
    VrSteadyAim m_aim;
    double m_sincePinch = 10.0;
    double m_lost = 10.0;
    bool m_menuLatched = false;
};

/**
 * Moving without a thumbstick: close the fingers in empty air and pull. The hand
 * then works like a stick around the point where it was closed.
 */
class VrAirStick
{
public:
    void begin(const QVector3D &handPos);
    void end();
    void update(const QVector3D &handPos, const QQuaternion &headRot);
    bool isActive() const { return m_active; }
    QVector3D center() const { return m_center; }
    QVector2D stick() const { return m_stick; }     //!< x = right, y = forward, -1..1
    double lift() const { return m_lift; }          //!< up and down, -1..1

private:
    bool m_active = false;
    QVector3D m_center;
    QVector2D m_stick;
    double m_lift = 0.0;
};

/**
 * Place of the panels. They hang still in the room, so that one can look at them
 * and point at them, and only come along when one has turned or walked away.
 */
class VrPanelAnchor
{
public:
    void reset() { m_valid = false; }
    /** Comes in front of the eyes right now, for something that has just opened. */
    void recenter() { m_follow = true; }
    void update(const QVector3D &headPos, const QQuaternion &headRot, double dtSeconds);
    QVector3D position() const { return m_position; }
    /** Upright view direction: +Y forward, +Z up, never rolled. */
    QQuaternion rotation() const;
    bool isFollowing() const { return m_follow; }

private:
    bool m_valid = false;
    bool m_follow = false;
    QVector3D m_position;
    double m_yaw = 0.0;
    double m_pitch = 0.0;
};

} // namespace vr
} // namespace preview3d

#endif // VRHANDINPUT_H
