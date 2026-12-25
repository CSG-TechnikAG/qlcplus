/*
  Q Light Controller Plus
  xrsession.h

  OpenXR session, local-floor spaces, input actions, stereo Vulkan swapchains,
  environment blend modes and passthrough (path A ALPHA_BLEND, path B
  XR_FB_passthrough). All calls report structured errors; no runtime means a
  clean failure without crashing the host.
*/

#ifndef XRSESSION_H
#define XRSESSION_H

#include <QImage>
#include <QList>
#include <QQuaternion>
#include <QString>
#include <QStringList>
#include <QVector2D>
#include <QVector3D>
#include <memory>

namespace preview3d
{
namespace vr
{

struct XrEyeView
{
    QVector3D position;       // QLC local physical space (before VrOrigin)
    QQuaternion orientation;  // QLC orientation
    double fovY = 1.0;
    double angleLeft = -0.5;
    double angleRight = 0.5;
    double angleUp = 0.5;
    double angleDown = -0.5;
    bool asymmetricFov = false;
    int width = 0;
    int height = 0;
};

struct XrFrameInfo
{
    bool shouldRender = false;
    double predictedTimeSeconds = 0.0;
    QList<XrEyeView> eyes;
};

struct XrControllerState
{
    bool poseValid = false;
    bool aimValid = false;
    QVector3D posePos;
    QQuaternion poseRot;
    QVector3D aimPos;
    QQuaternion aimRot;
    float trigger = 0.0f;
    float squeeze = 0.0f;
    QVector2D thumbstick;
    bool primary = false;
    bool secondary = false;
    bool menu = false;
};

struct XrInputSnapshot
{
    bool headValid = false;
    QVector3D headPos;
    QQuaternion headRot;
    XrControllerState controllers[2];
    bool focused = false;
    bool inputActive = false;
};

struct XrSessionCaps
{
    QString runtimeName;
    QString runtimeVersion;
    QString apiVersion;
    QString systemName;
    QString gpu;
    QStringList extensions;
    QStringList warnings;
    bool passthroughAlphaBlend = false;
    bool passthroughFbLayer = false;
    QString passthroughReason;
    bool depthLayerSupported = false;
    bool multiview = false;
};

class XrHostSession
{
public:
    XrHostSession();
    ~XrHostSession();

    bool initialize(QString *errorCode = nullptr, QString *errorMessage = nullptr);
    void shutdown();

    const XrSessionCaps &capabilities() const;
    bool isFrameLoopRunning() const;
    bool startSession(QString *errorCode = nullptr, QString *errorMessage = nullptr);

    bool pollEvents(QString *errorCode, QString *errorMessage, bool &shouldExit);
    bool beginFrame(XrFrameInfo &info, QString *errorCode, QString *errorMessage);
    bool endFrame(const XrFrameInfo &frame, const QImage &left, const QImage &right,
                  float passthroughBlend, QString *errorCode, QString *errorMessage);

    bool setPassthroughBlend(float blend);
    bool applyHaptics(int hand, float durationSeconds, float amplitude);
    bool recenter();

    XrInputSnapshot input() const;
    bool takePassthroughEvent(bool &enabled, QString &reason);
    bool renderingStateActive() const;
    QString sessionStateName() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace vr
} // namespace preview3d

#endif // XRSESSION_H
