/*
  Q Light Controller Plus
  vrhandinput.cpp
*/

#include <QtMath>
#include <cmath>

#include "vrhandinput.h"
#include "ui/vrsmooth.h"

namespace preview3d
{
namespace vr
{

namespace
{

enum Joint { Wrist = 1, ThumbTip = 5, IndexKnuckle = 7, IndexMiddle = 8, IndexTip = 10,
             MiddleKnuckle = 12, MiddleTip = 15, RingKnuckle = 17, RingTip = 20,
             LittleKnuckle = 22, LittleTip = 25 };

double smooth(double from, double to, double x)
{
    const double t = qBound(0.0, (x - from) / (to - from), 1.0);
    return t * t * (3.0 - 2.0 * t);
}

/** 0 = straight finger, 1 = its tip lies in the palm */
double curl(const VrHandPose &pose, int knuckle, int tip)
{
    const double length = qMax(0.02, double((pose.pos[knuckle] - pose.pos[Wrist]).length()));
    const double reach = double((pose.pos[tip] - pose.pos[Wrist]).length()) / length;
    return 1.0 - smooth(0.95, 1.65, reach);
}

/** yaw and pitch of a view direction (+Y forward, +Z up), degrees */
void viewAngles(const QQuaternion &rot, double &yaw, double &pitch)
{
    const QVector3D f = rot.rotatedVector(QVector3D(0, 1, 0));
    pitch = qRadiansToDegrees(qAsin(qBound(-1.0, double(f.z()), 1.0)));
    if (qAbs(pitch) < 80.0)
        yaw = qRadiansToDegrees(qAtan2(-double(f.x()), double(f.y())));
}

double wrapDegrees(double a)
{
    while (a > 180.0) a -= 360.0;
    while (a <= -180.0) a += 360.0;
    return a;
}

} // namespace

QVector3D VrSteadyVector::update(const QVector3D &raw, double dtSeconds, double steadiness)
{
    if (!qIsFinite(raw.x()) || !qIsFinite(raw.y()) || !qIsFinite(raw.z()))
        return m_value;
    const double dt = qBound(0.0005, dtSeconds, 0.1);
    if (!m_valid)
    {
        m_valid = true;
        m_value = m_last = raw;
        m_speed = QVector3D();
        return m_value;
    }
    auto share = [dt](double cutoff) { return float(1.0 - qExp(-2.0 * M_PI * cutoff * dt)); };
    m_speed += ((raw - m_last) / float(dt) - m_speed) * share(1.5);
    m_last = raw;
    const double calm = 1.0 - 0.92 * qBound(0.0, steadiness, 1.0);
    m_value += (raw - m_value) * share((m_minCutoff + m_beta * double(m_speed.length())) * calm);
    return m_value;
}

void VrSteadyAim::reset()
{
    m_origin.reset();
    m_dir.reset();
}

void VrSteadyAim::update(const QVector3D &origin, const QVector3D &direction, double dtSeconds,
                         double steadiness)
{
    if (direction.lengthSquared() < 1e-8f)
        return;
    m_origin.update(origin, dtSeconds, steadiness * 0.5);
    const QVector3D dir = m_dir.update(direction.normalized(), dtSeconds, steadiness);
    m_direction = dir.lengthSquared() > 1e-8f ? dir.normalized() : direction.normalized();
}

void VrHandInput::reset()
{
    m_state = VrHandState();
    m_aim.reset();
    m_sincePinch = m_lost = 10.0;
    m_menuLatched = false;
}

const VrHandState &VrHandInput::update(const VrHandPose &pose, const QVector3D &headPos,
                                       const QQuaternion &headRot, double dtSeconds)
{
    const double dt = qBound(0.0, dtSeconds, 0.1);
    m_state.menuPressed = false;
    if (!pose.valid)
    {
        // Cameras lose a hand for a few frames now and then. What it holds must
        // not fall down because of that.
        m_lost += dt;
        if (m_lost > 0.25)
            reset();
        return m_state;
    }
    m_lost = 0.0;
    m_state.tracked = true;

    // directions of the hand, from where its joints are
    const QVector3D wrist = pose.pos[Wrist];
    const QVector3D toIndex = pose.pos[IndexKnuckle] - wrist, toLittle = pose.pos[LittleKnuckle] - wrist;
    QVector3D normal = QVector3D::crossProduct(toIndex, toLittle).normalized() * (m_left ? -1.0f : 1.0f);
    QVector3D fingers = (pose.pos[MiddleKnuckle] - wrist).normalized();
    if (normal.lengthSquared() < 0.5f || fingers.lengthSquared() < 0.5f)
        return m_state;
    m_state.palmNormal = normal;
    m_state.palm = (wrist + pose.pos[MiddleKnuckle] * 2.0f) / 3.0f + normal * 0.02f;
    m_state.fingertip = pose.pos[IndexTip];
    const QVector3D side = QVector3D::crossProduct(fingers, -normal).normalized();
    m_state.rotation = QQuaternion::fromAxes(side, fingers, QVector3D::crossProduct(side, fingers)).normalized();

    // How big is this hand? All distances are measured with it.
    const double size = qBound(0.7, double(toIndex.length()) / 0.092, 1.35);
    const double fist = (curl(pose, MiddleKnuckle, MiddleTip) + curl(pose, RingKnuckle, RingTip) +
                         curl(pose, LittleKnuckle, LittleTip)) / 3.0;
    const double index = curl(pose, IndexKnuckle, IndexTip);
    m_state.grab = float(fist);
    // A fist needs the index finger, too, otherwise pointing would be one.
    const double all = qMin(fist, 0.35 + index);
    m_state.grabbing = m_state.grabbing ? all > 0.42 : all > 0.74;
    m_state.pointing = index < 0.35 && fist > 0.45;

    // Closing takes a real touch, opening a clear gap: no double clicks between.
    const double gap = double((pose.pos[ThumbTip] - pose.pos[IndexTip]).length()) / size;
    m_state.pinch = float(1.0 - smooth(0.018, 0.070, gap));
    const bool was = m_state.pinching;
    bool pinching = was ? gap < 0.036 : gap < 0.021;
    if ((m_state.grabbing && !was) || pose.systemGesture)
        pinching = false;           // in a fist the two also touch
    m_sincePinch = pinching && !was ? 0.0 : m_sincePinch + dt;

    // palm to the face: the hand is a menu button now, not a pointer
    const QVector3D toFace = (headPos - m_state.palm).normalized();
    const double facing = double(QVector3D::dotProduct(normal, toFace));
    const QVector3D view = headRot.rotatedVector(QVector3D(0, 1, 0));
    const bool seen = QVector3D::dotProduct(view, -toFace) > 0.75f;
    m_state.palmToFace = seen && (m_state.palmToFace ? facing > 0.62 : facing > 0.80) && !m_state.grabbing;
    if (m_state.palmToFace && !was)
    {
        // only the left hand: the right one belongs to the menu of the headset
        const bool pressed = m_left && pinching && !pose.systemGesture;
        m_state.menuPressed = (pressed || pose.runtimeMenu) && !m_menuLatched;
        m_menuLatched = pressed || pose.runtimeMenu;
        pinching = false;
    }
    else
    {
        m_state.menuPressed = pose.runtimeMenu && !m_menuLatched;
        m_menuLatched = pose.runtimeMenu;
    }
    m_state.pinching = pinching;

    // The pointer goes from the shoulder through the knuckle of the index finger,
    // a little bent by the hand itself. The arm trembles much less than the hand.
    QVector3D origin = pose.pos[IndexKnuckle], direction;
    if (pose.runtimeAimValid && pose.runtimeAimDirection.lengthSquared() > 0.5f)
    {
        origin = pose.runtimeAimOrigin;
        direction = pose.runtimeAimDirection.normalized();
    }
    else
    {
        double yaw = 0.0, pitch = 0.0;
        viewAngles(headRot, yaw, pitch);
        const QQuaternion body = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
        const QVector3D shoulder = headPos + body.rotatedVector(QVector3D(m_left ? -0.17f : 0.17f, -0.05f, -0.22f));
        const QVector3D arm = (origin - shoulder).normalized();
        const QVector3D hand = (fingers + normal * 0.25f).normalized();
        direction = (arm * 0.62f + hand * 0.38f).normalized();
    }
    // Fingers that close pull the pointer away from its target: hold it for the click.
    double steady = pinching && m_sincePinch < 0.16 ? 1.0
                  : (pinching ? 0.0 : smooth(0.35, 0.95, m_state.pinch));
    m_aim.update(origin, direction, dt, steady);
    m_state.aimOrigin = m_aim.origin();
    m_state.aimDirection = m_aim.direction();
    return m_state;
}

void VrAirStick::begin(const QVector3D &handPos)
{
    m_active = true;
    m_center = handPos;
    m_stick = QVector2D();
    m_lift = 0.0;
}

void VrAirStick::end()
{
    m_active = false;
    m_stick = QVector2D();
    m_lift = 0.0;
}

void VrAirStick::update(const QVector3D &handPos, const QQuaternion &headRot)
{
    if (!m_active)
        return;
    double yaw = 0.0, pitch = 0.0;
    viewAngles(headRot, yaw, pitch);
    const QVector3D pull = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(-yaw))
            .rotatedVector(handPos - m_center);
    // 2 cm of rest, full speed at 12 cm, fine near the middle
    auto drive = [](double way)
    {
        const double t = qBound(0.0, (qAbs(way) - 0.02) / 0.10, 1.0);
        return (way < 0.0 ? -1.0 : 1.0) * t * (0.35 + 0.65 * t);
    };
    const double way = std::hypot(double(pull.x()), double(pull.y()));
    m_stick = way > 1e-4 ? QVector2D(pull.x(), pull.y()) / float(way) * float(drive(way)) : QVector2D();
    // Up and down takes a clear pull, one drifts there without wanting it.
    m_lift = qAbs(double(pull.z())) > 1.2 * way ? drive(double(pull.z()) - (pull.z() > 0 ? 0.03 : -0.03)) : 0.0;
    if (qAbs(double(pull.z())) <= 0.05)
        m_lift = 0.0;
    // the centre comes along when one pulls further than it goes
    const float length = (handPos - m_center).length();
    if (length > 0.17f)
        m_center = handPos + (m_center - handPos) * (0.17f / length);
}

void VrPanelAnchor::update(const QVector3D &headPos, const QQuaternion &headRot, double dtSeconds)
{
    double yaw = m_yaw, pitch = m_pitch;
    viewAngles(headRot, yaw, pitch);
    pitch = qBound(-32.0, pitch, 30.0);
    if (!m_valid)
    {
        m_valid = true;
        m_follow = false;
        m_position = headPos;
        m_yaw = yaw;
        m_pitch = pitch;
        return;
    }
    const double turn = qAbs(wrapDegrees(yaw - m_yaw)), tilt = qAbs(pitch - m_pitch);
    const double walk = double((headPos - m_position).length());
    if (turn > 34.0 || tilt > 26.0 || walk > 0.40)
        m_follow = true;
    else if (turn < 1.5 && tilt < 1.5 && walk < 0.03)
        m_follow = false;
    if (!m_follow)
        return;
    const double rate = 5.5;
    m_yaw = wrapDegrees(m_yaw + vrDamp(0.0, wrapDegrees(yaw - m_yaw), rate, dtSeconds));
    m_pitch = vrDamp(m_pitch, pitch, rate, dtSeconds);
    m_position = QVector3D(float(vrDamp(m_position.x(), headPos.x(), rate, dtSeconds)),
                           float(vrDamp(m_position.y(), headPos.y(), rate, dtSeconds)),
                           float(vrDamp(m_position.z(), headPos.z(), rate, dtSeconds)));
}

QQuaternion VrPanelAnchor::rotation() const
{
    return (QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(m_yaw)) *
            QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), float(m_pitch))).normalized();
}

} // namespace vr
} // namespace preview3d
