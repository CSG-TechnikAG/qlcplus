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

constexpr int kXrHandJointCount = 26;

/** Joint indices of XR_EXT_hand_tracking (XR_HAND_JOINT_*_EXT). */
enum class XrHandJoint : int
{
    Palm = 0,
    Wrist = 1,
    ThumbMetacarpal = 2,
    ThumbProximal = 3,
    ThumbDistal = 4,
    ThumbTip = 5,
    IndexMetacarpal = 6,
    IndexProximal = 7,
    IndexIntermediate = 8,
    IndexDistal = 9,
    IndexTip = 10,
    MiddleMetacarpal = 11,
    MiddleProximal = 12,
    MiddleIntermediate = 13,
    MiddleDistal = 14,
    MiddleTip = 15,
    RingMetacarpal = 16,
    RingProximal = 17,
    RingIntermediate = 18,
    RingDistal = 19,
    RingTip = 20,
    LittleMetacarpal = 21,
    LittleProximal = 22,
    LittleIntermediate = 23,
    LittleDistal = 24,
    LittleTip = 25
};

struct XrHandJointState
{
    bool valid = false;
    QVector3D pos;
    QQuaternion rot;
    float radius = 0.01f;
};

struct XrHandState
{
    bool valid = false;
    bool active = false;       //!< runtime reports the hand as tracked/active
    bool fromController = false;   //!< joints are only guessed from a controller in the hand
    bool systemGesture = false;    //!< the headset uses the hand for its own menu
    bool menuGesture = false;      //!< the headset has recognized its menu gesture
    bool aimValid = false;         //!< pointer worked out by the headset
    QVector3D aimPos;
    QQuaternion aimRot;
    QList<XrHandJointState> joints;   //!< 26 joints when active
};

struct XrControllerState
{
    bool poseValid = false;
    bool aimValid = false;
    bool tracked = false;      //!< pose reported by the runtime this frame (no fallback)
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
    XrHandState hands[2];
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
    bool handTracking = false;     //!< XR_EXT_hand_tracking detected and tracker created
    bool controllerTracking = false; //!< interaction profile bound for at least one hand
};

/** Vulkan objects and capabilities of the active OpenXR presenter device. */
struct XrVulkanContext
{
    void *instance = nullptr;
    void *physicalDevice = nullptr;
    void *device = nullptr;
    void *queue = nullptr;
    unsigned int queueFamily = 0;
    bool accelerationStructure = false;
    bool rayQuery = false;
    bool bufferDeviceAddress = false;
    int swapchainFormat = 0;
    int swapchainWidth[2] = { 0, 0 };
    int swapchainHeight[2] = { 0, 0 };
};

/** Swapchain image acquired for direct rendering into the OpenXR target. */
struct XrFrameTarget
{
    void *image = nullptr;
    int width = 0;
    int height = 0;
    int format = 0;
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

    /** Direct-to-swapchain path: acquire both eye images, render into them with
     *  the shared Vulkan device, then submit with endFrameRendered(). */
    const XrVulkanContext &vulkanContext() const;
    bool acquireFrameTargets(XrFrameTarget &left, XrFrameTarget &right,
                             QString *errorCode = nullptr,
                             QString *errorMessage = nullptr);
    bool endFrameRendered(const XrFrameInfo &frame, float passthroughBlend,
                          QString *errorCode = nullptr,
                          QString *errorMessage = nullptr);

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
