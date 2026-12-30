/*
  Q Light Controller Plus
  xrsession.cpp
*/

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QtMath>
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "xrsession.h"
#include "vrpassthrough.h"
#include "scene/coordinatesystem.h"
#include "vulkanrenderer.h"

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define XR_USE_PLATFORM_WIN32
#else
#include <time.h>
#define XR_USE_TIMESPEC
#endif
#define XR_USE_GRAPHICS_API_VULKAN
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

namespace preview3d
{
namespace vr
{

namespace
{

QString xrResultName(XrResult result)
{
    switch (result)
    {
    case XR_SUCCESS: return QStringLiteral("XR_SUCCESS");
    case XR_TIMEOUT_EXPIRED: return QStringLiteral("XR_TIMEOUT_EXPIRED");
    case XR_SESSION_LOSS_PENDING: return QStringLiteral("XR_SESSION_LOSS_PENDING");
    case XR_EVENT_UNAVAILABLE: return QStringLiteral("XR_EVENT_UNAVAILABLE");
    case XR_ERROR_RUNTIME_FAILURE: return QStringLiteral("XR_ERROR_RUNTIME_FAILURE");
    case XR_ERROR_RUNTIME_UNAVAILABLE: return QStringLiteral("XR_ERROR_RUNTIME_UNAVAILABLE");
    case XR_ERROR_API_VERSION_UNSUPPORTED: return QStringLiteral("XR_ERROR_API_VERSION_UNSUPPORTED");
    case XR_ERROR_INITIALIZATION_FAILED: return QStringLiteral("XR_ERROR_INITIALIZATION_FAILED");
    case XR_ERROR_EXTENSION_NOT_PRESENT: return QStringLiteral("XR_ERROR_EXTENSION_NOT_PRESENT");
    case XR_ERROR_FORM_FACTOR_UNAVAILABLE: return QStringLiteral("XR_ERROR_FORM_FACTOR_UNAVAILABLE");
    case XR_ERROR_FORM_FACTOR_UNSUPPORTED: return QStringLiteral("XR_ERROR_FORM_FACTOR_UNSUPPORTED");
    case XR_ERROR_SESSION_LOST: return QStringLiteral("XR_ERROR_SESSION_LOST");
    case XR_ERROR_SESSION_NOT_RUNNING: return QStringLiteral("XR_ERROR_SESSION_NOT_RUNNING");
    default: return QStringLiteral("XR result %1").arg(int(result));
    }
}

uint32_t xrToVkApiVersion(XrVersion version)
{
    const uint32_t major = qMin<uint32_t>(XR_VERSION_MAJOR(version), 1023u);
    const uint32_t minor = qMin<uint32_t>(XR_VERSION_MINOR(version), 1023u);
    const uint32_t patch = qMin<uint32_t>(XR_VERSION_PATCH(version), 4095u);
    if (major == 0)
        return 0;
    return VK_MAKE_API_VERSION(0, major, minor, patch);
}

bool setError(QString *code, QString *message, const QString &c, const QString &m)
{
    if (code) *code = c;
    if (message) *message = m;
    return false;
}

QVector3D toQlcPos(const XrVector3f &p)
{
    return CoordinateSystem::toQlc(QVector3D(p.x, p.y, p.z));
}

QQuaternion toQlcOri(const XrQuaternionf &q)
{
    return CoordinateSystem::toQlc(QQuaternion(q.w, q.x, q.y, q.z)).normalized();
}

} // namespace

struct XrHostSession::Impl
{
    bool initialized = false;
    bool sessionCreated = false;
    bool frameLoopRunning = false;
    bool exitRequested = false;
    bool alphaBlendSupported = false;
    bool passthroughFbSupported = false;
    bool passthroughRunning = false;
    bool multiviewSupported = false;
    bool depthLayerSupported = false;
    bool pendingPassthroughEvent = false;
    bool pendingPassthroughEnabled = false;
    QString pendingPassthroughReason;
    bool imagesAcquired = false;
    uint32_t acquiredImageIndex[2] = { 0, 0 };
    bool vkAccelerationStructure = false;
    bool vkRayQuery = false;
    bool vkBufferDeviceAddress = false;
    XrSessionCaps caps;

    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId systemId = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSpace playSpace = XR_NULL_HANDLE;
    XrSpace viewSpace = XR_NULL_HANDLE;
    XrSpace controllerSpaces[2][2] = {};
    XrTime lastControllerRawTime[2] = { 0, 0 }; // [hand][0=grip(p alm),1=aim]
    XrActionSet actionSet = XR_NULL_HANDLE;
    XrAction gripAction = XR_NULL_HANDLE;
    XrAction aimAction = XR_NULL_HANDLE;
    XrAction triggerAction[2] = {};
    XrAction squeezeAction[2] = {};
    XrAction stickAction[2] = {};
    XrAction primaryAction[2] = {};
    XrAction secondaryAction[2] = {};
    XrAction menuAction[2] = {};
    XrAction hapticAction[2] = {};
    XrPath handPaths[2] = {};
#if defined(XR_EXT_hand_tracking)
    XrHandTrackerEXT handTrackers[2] = {};
    PFN_xrCreateHandTrackerEXT pCreateHandTracker = nullptr;
    PFN_xrDestroyHandTrackerEXT pDestroyHandTracker = nullptr;
    PFN_xrLocateHandJointsEXT pLocateHandJoints = nullptr;
    bool handTrackingExtension = false;
    bool handAimExtension = false;
    bool handSourceExtension = false;
#endif

    XrSessionState sessionState = XR_SESSION_STATE_IDLE;
    XrViewConfigurationType viewConfig = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    std::vector<XrViewConfigurationView> viewConfigs;

    struct Swapchain
    {
        XrSwapchain handle = XR_NULL_HANDLE;
        std::vector<VkImage> images;
        int width = 0;
        int height = 0;
    };
    Swapchain swapchains[2];
    VkFormat swapchainFormat = VK_FORMAT_R8G8B8A8_UNORM;

    // OpenXR Vulkan binding and presenter.
    PFN_xrGetVulkanGraphicsRequirements2KHR pGetVulkanRequirements = nullptr;
    PFN_xrGetVulkanGraphicsDevice2KHR pGetVulkanDevice = nullptr;
    PFN_xrCreateVulkanInstanceKHR pCreateVulkanInstance = nullptr;
    PFN_xrCreateVulkanDeviceKHR pCreateVulkanDevice = nullptr;
    PFN_xrGetVulkanInstanceExtensionsKHR pGetVulkanInstanceExts = nullptr;
    PFN_xrCreatePassthroughFB pCreatePassthrough = nullptr;
    PFN_xrDestroyPassthroughFB pDestroyPassthrough = nullptr;
    PFN_xrCreatePassthroughLayerFB pCreatePassthroughLayer = nullptr;
    PFN_xrDestroyPassthroughLayerFB pDestroyPassthroughLayer = nullptr;
    PFN_xrPassthroughStartFB pPassthroughStart = nullptr;
    PFN_xrPassthroughPauseFB pPassthroughPause = nullptr;
#if defined(Q_OS_WIN)
    PFN_xrConvertWin32PerformanceCounterToTimeKHR pConvertWin32ToTime = nullptr;
#else
    PFN_xrConvertTimespecTimeToTimeKHR pConvertTimespecToTime = nullptr;
#endif
    XrPassthroughFB passthrough = XR_NULL_HANDLE;
    XrPassthroughLayerFB passthroughLayer = XR_NULL_HANDLE;

    VkInstance vkInstance = VK_NULL_HANDLE;
    VkPhysicalDevice vkPhysicalDevice = VK_NULL_HANDLE;
    VkDevice vkDevice = VK_NULL_HANDLE;
    VkQueue vkQueue = VK_NULL_HANDLE;
    uint32_t vkQueueFamily = UINT32_MAX;
    VkCommandPool vkCommandPool = VK_NULL_HANDLE;
    VkCommandBuffer vkCmd = VK_NULL_HANDLE;
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    size_t stagingSize = 0;
    void *stagingMapped = nullptr;

    struct FrameState
    {
        XrFrameState state{};
        XrViewState viewState{};
        std::vector<XrView> views;
        std::vector<XrCompositionLayerProjectionView> projectionViews;
        bool begun = false;
        bool shouldRender = false;
    };
    FrameState frame;

    XrInputSnapshot inputState;
    bool actionSyncOk = false;

    ~Impl() { shutdown(); }

    bool createInstance(QString *code, QString *message);
    bool createSession(QString *code, QString *message);
    bool createActions(QString *code, QString *message);
    bool createSwapchains(QString *code, QString *message);
    bool createVulkanPresenter(QString *code, QString *message);
    void destroyVulkanPresenter();
    void destroySwapchains();
    void destroySession();
    bool beginSession();
    bool endSession();
    bool createPassthroughFb();
    void destroyPassthroughFb();
    void refreshControllerTracking();
    void syncInput(XrTime predictedDisplayTime);
    bool copyImagesToSwapchains(const QImage &left, const QImage &right,
                                QString *code, QString *message);
    bool composeEndFrame(bool projected, float passthroughBlend,
                         QString *code, QString *message);
    void releaseAcquiredImages();
    bool setPassthroughBlend(float blend);
    bool transitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout,
                         VkImageLayout newLayout, VkPipelineStageFlags srcStage,
                         VkPipelineStageFlags dstStage, VkAccessFlags srcAccess,
                         VkAccessFlags dstAccess);
    qint64 toXrTimeNow() const;
    void shutdown();
};

bool XrHostSession::Impl::createInstance(QString *code, QString *message)
{
    uint32_t extCount = 0;
    XrResult res = xrEnumerateInstanceExtensionProperties(nullptr, 0, &extCount, nullptr);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("runtimeUnavailable"),
                        QStringLiteral("OpenXR extension enumeration failed: %1").arg(xrResultName(res)));
    std::vector<XrExtensionProperties> available(extCount);
    for (XrExtensionProperties &e : available)
        e.type = XR_TYPE_EXTENSION_PROPERTIES;
    if (extCount > 0)
        xrEnumerateInstanceExtensionProperties(nullptr, extCount, &extCount, available.data());
    auto hasExt = [&](const char *name) {
        for (const XrExtensionProperties &e : available)
            if (std::strcmp(e.extensionName, name) == 0)
                return true;
        return false;
    };
    if (!hasExt(XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME))
    {
        /* API 1.1 runtimes may expose the extension implicitly, but without
           enable2 we cannot bind Vulkan. */
        if (!hasExt(XR_KHR_VULKAN_ENABLE_EXTENSION_NAME))
            return setError(code, message, QStringLiteral("vulkanUnsupported"),
                            QStringLiteral("This OpenXR runtime does not provide XR_KHR_vulkan_enable2."));
    }
    std::vector<const char *> enabled;
    auto add = [&](const char *name) {
        if (hasExt(name))
        {
            enabled.push_back(name);
            caps.extensions << QString::fromLatin1(name);
        }
    };
    add(XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME);
    if (enabled.empty())
        add(XR_KHR_VULKAN_ENABLE_EXTENSION_NAME);
    add(XR_KHR_COMPOSITION_LAYER_DEPTH_EXTENSION_NAME);
    add(XR_KHR_VISIBILITY_MASK_EXTENSION_NAME);
    add(XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);
    add(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    add(XR_FB_PASSTHROUGH_EXTENSION_NAME);
    add(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME);
    add(XR_KHR_GENERIC_CONTROLLER_EXTENSION_NAME);
#if defined(XR_EXT_hand_tracking)
    if (hasExt(XR_EXT_HAND_TRACKING_EXTENSION_NAME))
    {
        handTrackingExtension = true;
        add(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        // the pointer and the gestures of the headset itself, and whether the
        // joints are a real hand or only guessed from a controller
        handAimExtension = hasExt(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
        add(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
        handSourceExtension = hasExt(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME);
        add(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME);
    }
#endif
#if defined(Q_OS_WIN)
    add(XR_KHR_WIN32_CONVERT_PERFORMANCE_COUNTER_TIME_EXTENSION_NAME);
#else
    add(XR_KHR_CONVERT_TIMESPEC_TIME_EXTENSION_NAME);
#endif
    auto hasEnabled = [&](const char *name) {
        return std::find_if(enabled.begin(), enabled.end(),
                            [&](const char *n) { return std::strcmp(n, name) == 0; }) != enabled.end();
    };
    depthLayerSupported = false; // optional depth layer is not submitted in v1
    caps.depthLayerSupported = depthLayerSupported;
    if (hasEnabled(XR_KHR_COMPOSITION_LAYER_DEPTH_EXTENSION_NAME))
        caps.warnings << QStringLiteral("Depth composition layer is available but not enabled.");

    const XrVersion apiCandidates[] = { XR_MAKE_VERSION(1, 1, 0), XR_MAKE_VERSION(1, 0, 0) };
    XrResult lastResult = XR_ERROR_RUNTIME_UNAVAILABLE;
    for (XrVersion api : apiCandidates)
    {
        XrApplicationInfo appInfo{};
        std::strncpy(appInfo.applicationName, "QLC+ VR Host", sizeof(appInfo.applicationName) - 1);
        appInfo.applicationVersion = 421;
        std::strncpy(appInfo.engineName, "QLC+", sizeof(appInfo.engineName) - 1);
        appInfo.engineVersion = 421;
        appInfo.apiVersion = api;
        XrInstanceCreateInfo info{};
        info.type = XR_TYPE_INSTANCE_CREATE_INFO;
        info.applicationInfo = appInfo;
        info.enabledExtensionCount = uint32_t(enabled.size());
        info.enabledExtensionNames = enabled.empty() ? nullptr : enabled.data();
        res = xrCreateInstance(&info, &instance);
        if (XR_SUCCEEDED(res))
        {
            caps.apiVersion = QStringLiteral("%1.%2.%3")
                    .arg(XR_VERSION_MAJOR(api)).arg(XR_VERSION_MINOR(api)).arg(XR_VERSION_PATCH(api));
            break;
        }
        lastResult = res;
        if (res != XR_ERROR_API_VERSION_UNSUPPORTED && res != XR_ERROR_INITIALIZATION_FAILED)
            break;
    }
    if (instance == XR_NULL_HANDLE)
    {
        QString runtimeReason = xrResultName(lastResult);
        if (lastResult == XR_ERROR_RUNTIME_UNAVAILABLE ||
            lastResult == XR_ERROR_INITIALIZATION_FAILED)
            return setError(code, message, QStringLiteral("runtimeUnavailable"),
                            QStringLiteral("No active OpenXR runtime was found (%1).").arg(runtimeReason));
        return setError(code, message, QStringLiteral("instanceFailed"),
                        QStringLiteral("OpenXR instance creation failed: %1").arg(runtimeReason));
    }

    XrInstanceProperties props{};
    props.type = XR_TYPE_INSTANCE_PROPERTIES;
    if (XR_SUCCEEDED(xrGetInstanceProperties(instance, &props)))
    {
        caps.runtimeName = QString::fromUtf8(props.runtimeName);
        caps.runtimeVersion = QStringLiteral("%1.%2.%3")
                .arg(XR_VERSION_MAJOR(props.runtimeVersion))
                .arg(XR_VERSION_MINOR(props.runtimeVersion))
                .arg(XR_VERSION_PATCH(props.runtimeVersion));
    }
    XrSystemGetInfo sysInfo{};
    sysInfo.type = XR_TYPE_SYSTEM_GET_INFO;
    sysInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    res = xrGetSystem(instance, &sysInfo, &systemId);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("headsetUnavailable"),
                        QStringLiteral("No OpenXR headset is available (%1).").arg(xrResultName(res)));
    XrSystemProperties sysProps{};
    sysProps.type = XR_TYPE_SYSTEM_PROPERTIES;
    if (XR_SUCCEEDED(xrGetSystemProperties(instance, systemId, &sysProps)))
        caps.systemName = QString::fromUtf8(sysProps.systemName);

    auto getProc = [&](const char *name) -> PFN_xrVoidFunction {
        PFN_xrVoidFunction fn = nullptr;
        xrGetInstanceProcAddr(instance, name, &fn);
        return fn;
    };
    pGetVulkanRequirements = reinterpret_cast<PFN_xrGetVulkanGraphicsRequirements2KHR>(
                getProc("xrGetVulkanGraphicsRequirements2KHR"));
    pGetVulkanDevice = reinterpret_cast<PFN_xrGetVulkanGraphicsDevice2KHR>(
                getProc("xrGetVulkanGraphicsDevice2KHR"));
    pCreateVulkanInstance = reinterpret_cast<PFN_xrCreateVulkanInstanceKHR>(
                getProc("xrCreateVulkanInstanceKHR"));
    pCreateVulkanDevice = reinterpret_cast<PFN_xrCreateVulkanDeviceKHR>(
                getProc("xrCreateVulkanDeviceKHR"));
    pGetVulkanInstanceExts = reinterpret_cast<PFN_xrGetVulkanInstanceExtensionsKHR>(
                getProc("xrGetVulkanInstanceExtensionsKHR"));
    if (!pGetVulkanRequirements || !pGetVulkanDevice || !pCreateVulkanInstance ||
        !pCreateVulkanDevice)
        return setError(code, message, QStringLiteral("vulkanUnsupported"),
                        QStringLiteral("The OpenXR runtime does not expose Vulkan enable2 entry points."));

    if (hasEnabled(XR_FB_PASSTHROUGH_EXTENSION_NAME))
    {
        pCreatePassthrough = reinterpret_cast<PFN_xrCreatePassthroughFB>(
                    getProc("xrCreatePassthroughFB"));
        pDestroyPassthrough = reinterpret_cast<PFN_xrDestroyPassthroughFB>(
                    getProc("xrDestroyPassthroughFB"));
        pCreatePassthroughLayer = reinterpret_cast<PFN_xrCreatePassthroughLayerFB>(
                    getProc("xrCreatePassthroughLayerFB"));
        pDestroyPassthroughLayer = reinterpret_cast<PFN_xrDestroyPassthroughLayerFB>(
                    getProc("xrDestroyPassthroughLayerFB"));
        pPassthroughStart = reinterpret_cast<PFN_xrPassthroughStartFB>(
                    getProc("xrPassthroughStartFB"));
        pPassthroughPause = reinterpret_cast<PFN_xrPassthroughPauseFB>(
                    getProc("xrPassthroughPauseFB"));
        caps.passthroughFbLayer = pCreatePassthrough && pCreatePassthroughLayer &&
                pPassthroughStart && pPassthroughPause;
        if (caps.passthroughFbLayer)
        {
            XrSystemPassthroughProperties2FB ptProps{};
            ptProps.type = XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES2_FB;
            XrSystemProperties props{};
            props.type = XR_TYPE_SYSTEM_PROPERTIES;
            props.next = &ptProps;
            if (XR_SUCCEEDED(xrGetSystemProperties(instance, systemId, &props)))
            {
                if (!(ptProps.capabilities & XR_PASSTHROUGH_CAPABILITY_BIT_FB))
                    caps.passthroughFbLayer = false;
            }
            else
            {
                caps.passthroughFbLayer = false;
            }
        }
    }
#if defined(Q_OS_WIN)
    pConvertWin32ToTime = reinterpret_cast<PFN_xrConvertWin32PerformanceCounterToTimeKHR>(
                getProc("xrConvertWin32PerformanceCounterToTimeKHR"));
#else
    pConvertTimespecToTime = reinterpret_cast<PFN_xrConvertTimespecTimeToTimeKHR>(
                getProc("xrConvertTimespecTimeToTimeKHR"));
#endif

    // Enumerate environment blend modes (effective after system creation).
    uint32_t modeCount = 0;
    if (XR_SUCCEEDED(xrEnumerateEnvironmentBlendModes(instance, systemId, viewConfig, 0,
                                                      &modeCount, nullptr)) && modeCount > 0)
    {
        std::vector<XrEnvironmentBlendMode> modes(modeCount);
        if (XR_SUCCEEDED(xrEnumerateEnvironmentBlendModes(instance, systemId, viewConfig,
                                                          modeCount, &modeCount, modes.data())))
        {
            for (XrEnvironmentBlendMode mode : modes)
                if (mode == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND)
                    alphaBlendSupported = true;
        }
    }
    caps.passthroughAlphaBlend = alphaBlendSupported;
    if (alphaBlendSupported)
        caps.passthroughReason = QStringLiteral("blendMode");
    else if (caps.passthroughFbLayer)
        caps.passthroughReason = QStringLiteral("fbLayer");
    else if (caps.runtimeName.contains(QStringLiteral("Oculus"), Qt::CaseInsensitive) ||
             caps.runtimeName.contains(QStringLiteral("Meta"), Qt::CaseInsensitive))
        caps.passthroughReason = QStringLiteral("metaDeveloperRequired");
    else
        caps.passthroughReason = QStringLiteral("runtimeUnsupported");
#if defined(XR_EXT_hand_tracking)
    if (handTrackingExtension)
    {
        xrGetInstanceProcAddr(instance, "xrCreateHandTrackerEXT",
                              reinterpret_cast<PFN_xrVoidFunction *>(&pCreateHandTracker));
        xrGetInstanceProcAddr(instance, "xrDestroyHandTrackerEXT",
                              reinterpret_cast<PFN_xrVoidFunction *>(&pDestroyHandTracker));
        xrGetInstanceProcAddr(instance, "xrLocateHandJointsEXT",
                              reinterpret_cast<PFN_xrVoidFunction *>(&pLocateHandJoints));
        if (pCreateHandTracker == nullptr || pDestroyHandTracker == nullptr ||
            pLocateHandJoints == nullptr)
        {
            handTrackingExtension = false;
            caps.warnings << QStringLiteral("XR_EXT_hand_tracking could not be loaded.");
        }
    }
#endif
    return true;
}

bool XrHostSession::Impl::createVulkanPresenter(QString *code, QString *message)
{
    XrGraphicsRequirementsVulkanKHR req{};
    req.type = XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR;
    XrResult res = pGetVulkanRequirements(instance, systemId, &req);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("vulkanUnsupported"),
                        QStringLiteral("xrGetVulkanGraphicsRequirements2KHR failed: %1")
                        .arg(xrResultName(res)));

    std::vector<const char *> instanceExtensions;
    std::vector<std::string> extensionStorage;
    if (pGetVulkanInstanceExts != nullptr)
    {
        uint32_t count = 0;
        if (XR_SUCCEEDED(pGetVulkanInstanceExts(instance, systemId, 0, &count, nullptr)) && count > 0)
        {
            std::vector<char> buffer(count + 1, 0);
            if (XR_SUCCEEDED(pGetVulkanInstanceExts(instance, systemId, count + 1, &count, buffer.data())))
            {
                const QByteArray text = QByteArray(buffer.data(), int(qMin<size_t>(size_t(count), size_t(buffer.size()))));
                for (const QByteArray &ext : text.split(' '))
                {
                    if (ext.isEmpty())
                        continue;
                    extensionStorage.emplace_back(ext.constData());
                    instanceExtensions.push_back(extensionStorage.back().c_str());
                }
            }
        }
    }

    const uint32_t minVkVersion = xrToVkApiVersion(req.minApiVersionSupported);
    const uint32_t maxVkVersion = xrToVkApiVersion(req.maxApiVersionSupported);
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "QLC+ VR Host";
    appInfo.applicationVersion = 421;
    appInfo.pEngineName = "QLC+ Preview3D";
    appInfo.engineVersion = 2;
    appInfo.apiVersion = qMax(VK_API_VERSION_1_2, minVkVersion);
    if (maxVkVersion >= VK_API_VERSION_1_0 && appInfo.apiVersion > maxVkVersion)
        appInfo.apiVersion = maxVkVersion;
    if (appInfo.apiVersion < minVkVersion)
        return setError(code, message, QStringLiteral("vulkanUnsupported"),
                        QStringLiteral("The OpenXR runtime requires an unsupported Vulkan API version "
                                       "(min %1.%2.%3, max %4.%5.%6).")
                        .arg(VK_API_VERSION_MAJOR(minVkVersion))
                        .arg(VK_API_VERSION_MINOR(minVkVersion))
                        .arg(VK_API_VERSION_PATCH(minVkVersion))
                        .arg(VK_API_VERSION_MAJOR(maxVkVersion))
                        .arg(VK_API_VERSION_MINOR(maxVkVersion))
                        .arg(VK_API_VERSION_PATCH(maxVkVersion)));

    VkInstanceCreateInfo instanceInfo{};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &appInfo;
    instanceInfo.enabledExtensionCount = uint32_t(instanceExtensions.size());
    instanceInfo.ppEnabledExtensionNames = instanceExtensions.empty() ? nullptr : instanceExtensions.data();
    XrVulkanInstanceCreateInfoKHR xrInstanceInfo{};
    xrInstanceInfo.type = XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR;
    xrInstanceInfo.systemId = systemId;
    xrInstanceInfo.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
    xrInstanceInfo.vulkanCreateInfo = &instanceInfo;
    VkResult vkResult = VK_SUCCESS;
    res = pCreateVulkanInstance(instance, &xrInstanceInfo, &vkInstance, &vkResult);
    if (XR_FAILED(res) || vkResult != VK_SUCCESS || vkInstance == VK_NULL_HANDLE)
        return setError(code, message, QStringLiteral("vulkanInitFailed"),
                        QStringLiteral("Could not create the OpenXR Vulkan instance: %1 / VkResult %2")
                        .arg(xrResultName(res)).arg(int(vkResult)));

    XrVulkanGraphicsDeviceGetInfoKHR deviceInfo{};
    deviceInfo.type = XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR;
    deviceInfo.systemId = systemId;
    deviceInfo.vulkanInstance = vkInstance;
    res = pGetVulkanDevice(instance, &deviceInfo, &vkPhysicalDevice);
    if (XR_FAILED(res) || vkPhysicalDevice == VK_NULL_HANDLE)
        return setError(code, message, QStringLiteral("vulkanInitFailed"),
                        QStringLiteral("OpenXR did not provide a Vulkan physical device: %1")
                        .arg(xrResultName(res)));
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(vkPhysicalDevice, &props);
    caps.gpu = QString::fromUtf8(props.deviceName);

    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &familyCount, families.data());
    for (uint32_t i = 0; i < familyCount; ++i)
    {
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
        {
            vkQueueFamily = i;
            break;
        }
    }
    if (vkQueueFamily == UINT32_MAX)
        return setError(code, message, QStringLiteral("vulkanInitFailed"),
                        QStringLiteral("No Vulkan graphics queue family is available."));

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = vkQueueFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;

    // Enable the same optional ray tracing features the Preview3D renderer can
    // use, so it can render directly on the OpenXR device without readbacks.
    uint32_t devExtCount = 0;
    vkEnumerateDeviceExtensionProperties(vkPhysicalDevice, nullptr, &devExtCount, nullptr);
    std::vector<VkExtensionProperties> devExtensions(devExtCount);
    vkEnumerateDeviceExtensionProperties(vkPhysicalDevice, nullptr, &devExtCount,
                                         devExtensions.data());
    auto hasDevExt = [&](const char *name) {
        for (const VkExtensionProperties &ep : devExtensions)
            if (std::strcmp(ep.extensionName, name) == 0)
                return true;
        return false;
    };
    const bool canRayTrace = hasDevExt(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
            hasDevExt(VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
            hasDevExt(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
    VkPhysicalDeviceVulkan12Features avail12{};
    avail12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR availAs{};
    availAs.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    VkPhysicalDeviceRayQueryFeaturesKHR availRq{};
    availRq.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    VkPhysicalDeviceFeatures2 availFeatures{};
    availFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    availFeatures.pNext = &avail12;
    avail12.pNext = &availAs;
    availAs.pNext = &availRq;
    vkGetPhysicalDeviceFeatures2(vkPhysicalDevice, &availFeatures);

    VkPhysicalDeviceVulkan12Features enable12{};
    enable12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    enable12.bufferDeviceAddress = avail12.bufferDeviceAddress;
    enable12.descriptorIndexing = avail12.descriptorIndexing;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR enableAs{};
    enableAs.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    VkPhysicalDeviceRayQueryFeaturesKHR enableRq{};
    enableRq.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    VkPhysicalDeviceFeatures2 enableFeatures{};
    enableFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    enableFeatures.pNext = &enable12;
    enable12.pNext = &enableAs;
    enableAs.pNext = &enableRq;

    std::vector<const char *> deviceExtensions;
    bool useRayTrace = canRayTrace && availAs.accelerationStructure &&
            availRq.rayQuery && avail12.bufferDeviceAddress;
    if (useRayTrace)
    {
        deviceExtensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
        enableAs.accelerationStructure = VK_TRUE;
        enableRq.rayQuery = VK_TRUE;
    }
    VkDeviceCreateInfo deviceCreateInfo{};
    deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceCreateInfo.pNext = useRayTrace ? &enableFeatures : nullptr;
    deviceCreateInfo.queueCreateInfoCount = 1;
    deviceCreateInfo.pQueueCreateInfos = &queueInfo;
    deviceCreateInfo.enabledExtensionCount = uint32_t(deviceExtensions.size());
    deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions.empty() ? nullptr : deviceExtensions.data();
    XrVulkanDeviceCreateInfoKHR xrDeviceInfo{};
    xrDeviceInfo.type = XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR;
    xrDeviceInfo.systemId = systemId;
    xrDeviceInfo.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
    xrDeviceInfo.vulkanPhysicalDevice = vkPhysicalDevice;
    xrDeviceInfo.vulkanCreateInfo = &deviceCreateInfo;
    res = pCreateVulkanDevice(instance, &xrDeviceInfo, &vkDevice, &vkResult);
    if ((XR_FAILED(res) || vkResult != VK_SUCCESS || vkDevice == VK_NULL_HANDLE) && useRayTrace)
    {
        // Some runtimes reject optional extensions; retry with a plain device.
        vkDevice = VK_NULL_HANDLE;
        useRayTrace = false;
        enableAs.accelerationStructure = VK_FALSE;
        enableRq.rayQuery = VK_FALSE;
        deviceCreateInfo.pNext = nullptr;
        deviceCreateInfo.enabledExtensionCount = 0;
        deviceCreateInfo.ppEnabledExtensionNames = nullptr;
        res = pCreateVulkanDevice(instance, &xrDeviceInfo, &vkDevice, &vkResult);
    }
    if (XR_FAILED(res) || vkResult != VK_SUCCESS || vkDevice == VK_NULL_HANDLE)
        return setError(code, message, QStringLiteral("vulkanInitFailed"),
                        QStringLiteral("Could not create the OpenXR Vulkan device: %1 / VkResult %2")
                        .arg(xrResultName(res)).arg(int(vkResult)));
    vkAccelerationStructure = useRayTrace;
    vkRayQuery = useRayTrace;
    vkBufferDeviceAddress = useRayTrace && enable12.bufferDeviceAddress == VK_TRUE;
    vkGetDeviceQueue(vkDevice, vkQueueFamily, 0, &vkQueue);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = vkQueueFamily;
    if (vkCreateCommandPool(vkDevice, &poolInfo, nullptr, &vkCommandPool) != VK_SUCCESS)
        return setError(code, message, QStringLiteral("vulkanInitFailed"),
                        QStringLiteral("Could not create the OpenXR presenter command pool."));
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = vkCommandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(vkDevice, &allocInfo, &vkCmd) != VK_SUCCESS)
        return setError(code, message, QStringLiteral("vulkanInitFailed"),
                        QStringLiteral("Could not allocate the OpenXR presenter command buffer."));
    imagesAcquired = false;
    return true;
}

bool XrHostSession::Impl::createSession(QString *code, QString *message)
{
    if (!createVulkanPresenter(code, message))
        return false;
    XrGraphicsBindingVulkanKHR binding{};
    binding.type = XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR;
    binding.instance = vkInstance;
    binding.physicalDevice = vkPhysicalDevice;
    binding.device = vkDevice;
    binding.queueFamilyIndex = vkQueueFamily;
    binding.queueIndex = 0;
    XrSessionCreateInfo info{};
    info.type = XR_TYPE_SESSION_CREATE_INFO;
    info.next = &binding;
    info.systemId = systemId;
    XrResult res = xrCreateSession(instance, &info, &session);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("sessionFailed"),
                        QStringLiteral("OpenXR session creation failed: %1").arg(xrResultName(res)));
    sessionCreated = true;

    XrReferenceSpaceCreateInfo ref{};
    ref.type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO;
    ref.poseInReferenceSpace.orientation.w = 1.0f;
    ref.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR;
    res = xrCreateReferenceSpace(session, &ref, &playSpace);
    if (XR_FAILED(res))
    {
        caps.warnings << QStringLiteral("Local-floor reference space unavailable; using LOCAL.");
        ref.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        res = xrCreateReferenceSpace(session, &ref, &playSpace);
        if (XR_FAILED(res))
            return setError(code, message, QStringLiteral("referenceSpaceFailed"),
                            QStringLiteral("Could not create the OpenXR play space: %1")
                            .arg(xrResultName(res)));
    }
    XrReferenceSpaceCreateInfo viewRef{};
    viewRef.type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO;
    viewRef.poseInReferenceSpace.orientation.w = 1.0f;
    viewRef.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    if (XR_FAILED(xrCreateReferenceSpace(session, &viewRef, &viewSpace)))
        viewSpace = XR_NULL_HANDLE;

    uint32_t viewCount = 0;
    res = xrEnumerateViewConfigurationViews(instance, systemId, viewConfig, 0, &viewCount, nullptr);
    if (XR_FAILED(res) || viewCount < 2)
        return setError(code, message, QStringLiteral("viewConfigFailed"),
                        QStringLiteral("The OpenXR runtime does not provide stereo views."));
    viewConfigs.resize(viewCount);
    for (XrViewConfigurationView &v : viewConfigs)
        v.type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
    res = xrEnumerateViewConfigurationViews(instance, systemId, viewConfig, viewCount,
                                            &viewCount, viewConfigs.data());
    if (XR_FAILED(res) || viewConfigs.size() < 2)
        return setError(code, message, QStringLiteral("viewConfigFailed"),
                        QStringLiteral("Could not enumerate OpenXR view configuration: %1")
                        .arg(xrResultName(res)));

    if (!createActions(code, message))
        return false;
    if (!createSwapchains(code, message))
        return false;
#if defined(XR_EXT_hand_tracking)
    if (handTrackingExtension && pCreateHandTracker != nullptr)
    {
        bool anyTracker = false;
        for (int hand = 0; hand < 2; ++hand)
        {
            XrHandTrackerCreateInfoEXT info{};
            info.type = XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT;
            info.hand = hand == 0 ? XR_HAND_LEFT_EXT : XR_HAND_RIGHT_EXT;
            info.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
            XrHandTrackingDataSourceEXT wanted = XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT;
            XrHandTrackingDataSourceInfoEXT source{};
            source.type = XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT;
            source.requestedDataSourceCount = 1;
            source.requestedDataSources = &wanted;
            if (handSourceExtension)
                info.next = &source;
            XrResult handRes = pCreateHandTracker(session, &info, &handTrackers[hand]);
            if (XR_SUCCEEDED(handRes))
                anyTracker = true;
            else
            {
                handTrackers[hand] = XR_NULL_HANDLE;
                caps.warnings << QStringLiteral("Hand tracker creation failed: %1")
                                 .arg(xrResultName(handRes));
            }
        }
        caps.handTracking = anyTracker;
    }
#endif
    return true;
}

bool XrHostSession::Impl::createActions(QString *code, QString *message)
{
    auto getProc = [&](const char *name) -> PFN_xrVoidFunction {
        PFN_xrVoidFunction fn = nullptr;
        xrGetInstanceProcAddr(instance, name, &fn);
        return fn;
    };
    XrActionSetCreateInfo setInfo{};
    setInfo.type = XR_TYPE_ACTION_SET_CREATE_INFO;
    std::strncpy(setInfo.actionSetName, "qlcplus_vr", sizeof(setInfo.actionSetName) - 1);
    std::strncpy(setInfo.localizedActionSetName, "QLC+ VR", sizeof(setInfo.localizedActionSetName) - 1);
    setInfo.priority = 0;
    XrResult res = xrCreateActionSet(instance, &setInfo, &actionSet);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("actionsFailed"),
                        QStringLiteral("Could not create OpenXR action set: %1").arg(xrResultName(res)));

    auto makeAction = [&](const QString &actionName, const QString &localized,
                          XrActionType type, const QList<XrPath> &subPaths = QList<XrPath>()) {
        XrActionCreateInfo info{};
        info.type = XR_TYPE_ACTION_CREATE_INFO;
        const QByteArray nameUtf8 = actionName.toUtf8();
        std::strncpy(info.actionName, nameUtf8.constData(), sizeof(info.actionName) - 1);
        const QByteArray locUtf8 = localized.toUtf8();
        std::strncpy(info.localizedActionName, locUtf8.constData(), sizeof(info.localizedActionName) - 1);
        info.actionType = type;
        info.countSubactionPaths = uint32_t(subPaths.size());
        info.subactionPaths = subPaths.isEmpty() ? nullptr : subPaths.constData();
        XrAction action = XR_NULL_HANDLE;
        XrResult r = xrCreateAction(actionSet, &info, &action);
        if (XR_FAILED(r))
            return XrAction(XR_NULL_HANDLE);
        return action;
    };
    XrPath leftPath = XR_NULL_PATH, rightPath = XR_NULL_PATH;
    if (XR_FAILED(xrStringToPath(instance, "/user/hand/left", &leftPath)) ||
        XR_FAILED(xrStringToPath(instance, "/user/hand/right", &rightPath)))
        return setError(code, message, QStringLiteral("actionsFailed"),
                        QStringLiteral("Could not resolve OpenXR hand subaction paths."));
    handPaths[0] = leftPath;
    handPaths[1] = rightPath;

    gripAction = makeAction(QStringLiteral("grip_pose"), QStringLiteral("Grip pose"),
                            XR_ACTION_TYPE_POSE_INPUT, { leftPath, rightPath });
    aimAction = makeAction(QStringLiteral("aim_pose"), QStringLiteral("Aim pose"),
                           XR_ACTION_TYPE_POSE_INPUT, { leftPath, rightPath });
    for (int hand = 0; hand < 2; ++hand)
    {
        const XrPath sub = handPaths[hand];
        const QString suffix = hand == 0 ? QStringLiteral("left") : QStringLiteral("right");
        const QString handLabel = hand == 0 ? QStringLiteral("Left") : QStringLiteral("Right");
        triggerAction[hand] = makeAction(QStringLiteral("trigger_%1").arg(suffix),
                                         handLabel + QStringLiteral(" trigger"),
                                         XR_ACTION_TYPE_FLOAT_INPUT, { sub });
        squeezeAction[hand] = makeAction(QStringLiteral("squeeze_%1").arg(suffix),
                                         handLabel + QStringLiteral(" squeeze"),
                                         XR_ACTION_TYPE_FLOAT_INPUT, { sub });
        stickAction[hand] = makeAction(QStringLiteral("thumbstick_%1").arg(suffix),
                                       handLabel + QStringLiteral(" thumbstick"),
                                       XR_ACTION_TYPE_VECTOR2F_INPUT, { sub });
        primaryAction[hand] = makeAction(QStringLiteral("primary_%1").arg(suffix),
                                         handLabel + QStringLiteral(" primary"),
                                         XR_ACTION_TYPE_BOOLEAN_INPUT, { sub });
        secondaryAction[hand] = makeAction(QStringLiteral("secondary_%1").arg(suffix),
                                           handLabel + QStringLiteral(" secondary"),
                                           XR_ACTION_TYPE_BOOLEAN_INPUT, { sub });
        menuAction[hand] = makeAction(QStringLiteral("menu_%1").arg(suffix),
                                      handLabel + QStringLiteral(" menu"),
                                      XR_ACTION_TYPE_BOOLEAN_INPUT, { sub });
        hapticAction[hand] = makeAction(QStringLiteral("haptic_%1").arg(suffix),
                                        handLabel + QStringLiteral(" haptic"),
                                        XR_ACTION_TYPE_VIBRATION_OUTPUT, { sub });
    }

    auto suggest = [&](const char *profile, const QList<QPair<XrAction, QByteArray>> &bindings) {
        XrPath profilePath = XR_NULL_PATH;
        if (XR_FAILED(xrStringToPath(instance, profile, &profilePath)))
            return;
        std::vector<XrActionSuggestedBinding> list;
        for (const auto &binding : bindings)
        {
            XrPath path = XR_NULL_PATH;
            if (binding.first == XR_NULL_HANDLE)
                continue;
            if (XR_SUCCEEDED(xrStringToPath(instance, binding.second.constData(), &path)))
                list.push_back(XrActionSuggestedBinding{ binding.first, path });
        }
        if (list.empty())
            return;
        XrInteractionProfileSuggestedBinding suggestion{};
        suggestion.type = XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING;
        suggestion.interactionProfile = profilePath;
        suggestion.countSuggestedBindings = uint32_t(list.size());
        suggestion.suggestedBindings = list.data();
        if (XR_FAILED(xrSuggestInteractionProfileBindings(instance, &suggestion)))
            caps.warnings << QStringLiteral("Bindings rejected for profile %1")
                             .arg(QString::fromLatin1(profile));
    };
    auto handBindings = [&](const char *profile,
                            const char *leftPrimary, const char *leftSecondary,
                            const char *rightPrimary, const char *rightSecondary,
                            const char *leftMenu, const char *rightMenu,
                            bool hasTriggerAndStick) {
        QList<QPair<XrAction, QByteArray>> allBindings;
        for (int hand = 0; hand < 2; ++hand)
        {
            const char *side = hand == 0 ? "/user/hand/left" : "/user/hand/right";
            allBindings << QPair<XrAction, QByteArray>{
                               gripAction, QByteArray(side) + "/input/grip/pose" }
                        << QPair<XrAction, QByteArray>{
                               aimAction, QByteArray(side) + "/input/aim/pose" }
                        << QPair<XrAction, QByteArray>{
                               hapticAction[hand], QByteArray(side) + "/output/haptic" };
            // controllers with a single button: it clicks
            if (!hasTriggerAndStick)
                allBindings << QPair<XrAction, QByteArray>{
                                   triggerAction[hand], QByteArray(side) + "/input/select/click" };
            const char *primary = hand == 0 ? leftPrimary : rightPrimary;
            const char *secondary = hand == 0 ? leftSecondary : rightSecondary;
            const char *menu = hand == 0 ? leftMenu : rightMenu;
            if (hasTriggerAndStick)
            {
                allBindings << QPair<XrAction, QByteArray>{
                                   triggerAction[hand], QByteArray(side) + "/input/trigger/value" }
                            << QPair<XrAction, QByteArray>{
                                   squeezeAction[hand], QByteArray(side) + "/input/squeeze/value" }
                            << QPair<XrAction, QByteArray>{
                                   stickAction[hand], QByteArray(side) + "/input/thumbstick" };
            }
            if (primary)
                allBindings << QPair<XrAction, QByteArray>{
                                   primaryAction[hand], QByteArray(side) + primary };
            if (secondary)
                allBindings << QPair<XrAction, QByteArray>{
                                   secondaryAction[hand], QByteArray(side) + secondary };
            if (menu)
                allBindings << QPair<XrAction, QByteArray>{
                                   menuAction[hand], QByteArray(side) + menu };
        }
        // Submit one suggestion list for the whole profile (both hands); a
        // second call for the same profile can drop the first hand's bindings.
        suggest(profile, allBindings);
    };
    handBindings("/interaction_profiles/oculus/touch_controller",
                 "/input/x/click", "/input/y/click",
                 "/input/a/click", "/input/b/click",
                 "/input/menu/click", nullptr, true);
    if (std::find(caps.extensions.begin(), caps.extensions.end(),
                  QStringLiteral(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME)) != caps.extensions.end())
    {
        handBindings("/interaction_profiles/meta/touch_controller_plus",
                     "/input/x/click", "/input/y/click",
                     "/input/a/click", "/input/b/click",
                     "/input/menu/click", nullptr, true);
        handBindings("/interaction_profiles/meta/touch_plus_controller",
                     "/input/x/click", "/input/y/click",
                     "/input/a/click", "/input/b/click",
                     "/input/menu/click", nullptr, true);
    }
    if (std::find(caps.extensions.begin(), caps.extensions.end(),
                  QStringLiteral(XR_KHR_GENERIC_CONTROLLER_EXTENSION_NAME)) != caps.extensions.end())
        handBindings("/interaction_profiles/khr/generic_controller",
                     "/input/primary/click", "/input/secondary/click",
                     "/input/primary/click", "/input/secondary/click",
                     nullptr, nullptr, true);
    handBindings("/interaction_profiles/khr/simple_controller",
                 nullptr, nullptr, nullptr, nullptr,
                 "/input/menu/click", nullptr, false);

    XrSessionActionSetsAttachInfo attach{};
    attach.type = XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO;
    attach.countActionSets = 1;
    attach.actionSets = &actionSet;
    res = xrAttachSessionActionSets(session, &attach);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("actionsFailed"),
                        QStringLiteral("Could not attach OpenXR actions: %1").arg(xrResultName(res)));

    XrActionSpaceCreateInfo spaceInfo{};
    spaceInfo.type = XR_TYPE_ACTION_SPACE_CREATE_INFO;
    spaceInfo.poseInActionSpace.orientation.w = 1.0f;
    for (int hand = 0; hand < 2; ++hand)
    {
        spaceInfo.subactionPath = handPaths[hand];
        spaceInfo.action = gripAction;
        if (XR_FAILED(xrCreateActionSpace(session, &spaceInfo, &controllerSpaces[hand][0])))
            controllerSpaces[hand][0] = XR_NULL_HANDLE;
        spaceInfo.action = aimAction;
        if (XR_FAILED(xrCreateActionSpace(session, &spaceInfo, &controllerSpaces[hand][1])))
            controllerSpaces[hand][1] = XR_NULL_HANDLE;
    }
    Q_UNUSED(getProc);
    // Controller action bindings are ready; the live interaction profile is
    // refreshed once the session begins and on profile-change events.
    caps.controllerTracking = true;
    return true;
}

bool XrHostSession::Impl::createSwapchains(QString *code, QString *message)
{
    uint32_t formatCount = 0;
    XrResult res = xrEnumerateSwapchainFormats(session, 0, &formatCount, nullptr);
    if (XR_FAILED(res) || formatCount == 0)
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("Could not enumerate OpenXR swapchain formats."));
    std::vector<int64_t> formats(formatCount);
    xrEnumerateSwapchainFormats(session, formatCount, &formatCount, formats.data());
    const int64_t preferred[] = {
        int64_t(VK_FORMAT_R8G8B8A8_SRGB), int64_t(VK_FORMAT_R8G8B8A8_UNORM),
        int64_t(VK_FORMAT_B8G8R8A8_SRGB), int64_t(VK_FORMAT_B8G8R8A8_UNORM)
    };
    bool found = false;
    for (int64_t want : preferred)
    {
        if (std::find(formats.begin(), formats.end(), want) != formats.end())
        {
            swapchainFormat = VkFormat(want);
            found = true;
            break;
        }
    }
    if (!found)
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("No supported RGBA8 swapchain format was offered by OpenXR."));
    for (int eye = 0; eye < 2; ++eye)
    {
        XrSwapchainCreateInfo info{};
        info.type = XR_TYPE_SWAPCHAIN_CREATE_INFO;
        info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT |
                XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        info.format = int64_t(swapchainFormat);
        info.sampleCount = 1;
        info.width = viewConfigs[eye].recommendedImageRectWidth;
        info.height = viewConfigs[eye].recommendedImageRectHeight;
        info.faceCount = 1;
        info.arraySize = 1;
        info.mipCount = 1;
        res = xrCreateSwapchain(session, &info, &swapchains[eye].handle);
        if (XR_FAILED(res))
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("Could not create the OpenXR swapchain: %1")
                            .arg(xrResultName(res)));
        swapchains[eye].width = int(info.width);
        swapchains[eye].height = int(info.height);
        uint32_t imageCount = 0;
        xrEnumerateSwapchainImages(swapchains[eye].handle, 0, &imageCount, nullptr);
        std::vector<XrSwapchainImageVulkanKHR> images(imageCount);
        for (XrSwapchainImageVulkanKHR &img : images)
            img.type = XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR;
        res = xrEnumerateSwapchainImages(swapchains[eye].handle, imageCount, &imageCount,
                                         reinterpret_cast<XrSwapchainImageBaseHeader *>(images.data()));
        if (XR_FAILED(res) || imageCount == 0)
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("Could not enumerate OpenXR swapchain images: %1")
                            .arg(xrResultName(res)));
        swapchains[eye].images.resize(imageCount);
        for (uint32_t i = 0; i < imageCount; ++i)
            swapchains[eye].images[i] = images[i].image;
    }
    return true;
}

void XrHostSession::Impl::destroyVulkanPresenter()
{
    if (vkDevice != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(vkDevice);
        if (stagingMapped != nullptr)
        {
            vkUnmapMemory(vkDevice, stagingMemory);
            stagingMapped = nullptr;
        }
        if (stagingBuffer != VK_NULL_HANDLE)
            vkDestroyBuffer(vkDevice, stagingBuffer, nullptr);
        if (stagingMemory != VK_NULL_HANDLE)
            vkFreeMemory(vkDevice, stagingMemory, nullptr);
        if (vkCommandPool != VK_NULL_HANDLE)
            vkDestroyCommandPool(vkDevice, vkCommandPool, nullptr);
        vkDestroyDevice(vkDevice, nullptr);
    }
    if (vkInstance != VK_NULL_HANDLE)
        vkDestroyInstance(vkInstance, nullptr);
    stagingBuffer = VK_NULL_HANDLE;
    stagingMemory = VK_NULL_HANDLE;
    stagingSize = 0;
    vkDevice = VK_NULL_HANDLE;
    vkCommandPool = VK_NULL_HANDLE;
    vkCmd = VK_NULL_HANDLE;
    vkQueue = VK_NULL_HANDLE;
    vkInstance = VK_NULL_HANDLE;
    vkPhysicalDevice = VK_NULL_HANDLE;
}

void XrHostSession::Impl::destroySwapchains()
{
    for (Swapchain &sc : swapchains)
    {
        if (sc.handle != XR_NULL_HANDLE)
            xrDestroySwapchain(sc.handle);
        sc.handle = XR_NULL_HANDLE;
        sc.images.clear();
    }
}

bool XrHostSession::Impl::createPassthroughFb()
{
    if (!pCreatePassthrough || !pCreatePassthroughLayer || !pPassthroughStart ||
        passthrough != XR_NULL_HANDLE)
        return passthrough != XR_NULL_HANDLE;
    XrPassthroughCreateInfoFB info{};
    info.type = XR_TYPE_PASSTHROUGH_CREATE_INFO_FB;
    info.flags = XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB;
    if (XR_FAILED(pCreatePassthrough(session, &info, &passthrough)))
    {
        passthrough = XR_NULL_HANDLE;
        caps.passthroughFbLayer = false;
        return false;
    }
    XrPassthroughLayerCreateInfoFB layerInfo{};
    layerInfo.type = XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB;
    layerInfo.passthrough = passthrough;
    layerInfo.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB;
    if (XR_FAILED(pCreatePassthroughLayer(session, &layerInfo, &passthroughLayer)))
    {
        pDestroyPassthrough(passthrough);
        passthrough = XR_NULL_HANDLE;
        caps.passthroughFbLayer = false;
        return false;
    }
    passthroughRunning = true;      // it runs from its creation on
    return true;
}

void XrHostSession::Impl::destroyPassthroughFb()
{
    if (pDestroyPassthroughLayer && passthroughLayer != XR_NULL_HANDLE)
        pDestroyPassthroughLayer(passthroughLayer);
    if (pDestroyPassthrough && passthrough != XR_NULL_HANDLE)
        pDestroyPassthrough(passthrough);
    passthroughLayer = XR_NULL_HANDLE;
    passthrough = XR_NULL_HANDLE;
    passthroughRunning = false;
}

bool XrHostSession::Impl::beginSession()
{
    if (!sessionCreated || session == XR_NULL_HANDLE)
        return false;
    XrSessionBeginInfo beginInfo{};
    beginInfo.type = XR_TYPE_SESSION_BEGIN_INFO;
    beginInfo.primaryViewConfigurationType = viewConfig;
    XrResult res = xrBeginSession(session, &beginInfo);
    if (XR_FAILED(res))
    {
        caps.warnings << QStringLiteral("xrBeginSession failed: %1").arg(xrResultName(res));
        return false;
    }
    lastControllerRawTime[0] = 0;
    lastControllerRawTime[1] = 0;
    refreshControllerTracking();
    return true;
}

bool XrHostSession::Impl::endSession()
{
    if (session == XR_NULL_HANDLE || !sessionCreated)
        return false;
    xrEndSession(session);
    frameLoopRunning = false;
    return true;
}

bool XrHostSession::Impl::transitionImage(VkCommandBuffer cmd, VkImage image,
                                      VkImageLayout oldLayout, VkImageLayout newLayout,
                                      VkPipelineStageFlags srcStage,
                                      VkPipelineStageFlags dstStage,
                                      VkAccessFlags srcAccess, VkAccessFlags dstAccess)
{
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    return true;
}

bool XrHostSession::Impl::copyImagesToSwapchains(const QImage &left, const QImage &right,
                                                 QString *code, QString *message)
{
    if (vkDevice == VK_NULL_HANDLE || vkQueue == VK_NULL_HANDLE ||
        swapchains[0].handle == XR_NULL_HANDLE || swapchains[1].handle == XR_NULL_HANDLE)
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("Swapchain is not initialized."));

    uint32_t imageIndex[2] = { 0, 0 };
    XrSwapchainImageAcquireInfo acquire{};
    acquire.type = XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO;
    XrSwapchainImageWaitInfo waitInfo{};
    waitInfo.type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO;
    waitInfo.timeout = XR_INFINITE_DURATION;
    for (int eye = 0; eye < 2; ++eye)
    {
        XrResult res = xrAcquireSwapchainImage(swapchains[eye].handle, &acquire, &imageIndex[eye]);
        if (XR_FAILED(res))
        {
            for (int released = 0; released < eye; ++released)
            {
                XrSwapchainImageReleaseInfo rel{};
                rel.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
                xrReleaseSwapchainImage(swapchains[released].handle, &rel);
            }
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("xrAcquireSwapchainImage failed: %1")
                            .arg(xrResultName(res)));
        }
        res = xrWaitSwapchainImage(swapchains[eye].handle, &waitInfo);
        if (XR_FAILED(res))
        {
            XrSwapchainImageReleaseInfo rel{};
            rel.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
            xrReleaseSwapchainImage(swapchains[eye].handle, &rel);
            for (int released = 0; released < eye; ++released)
                xrReleaseSwapchainImage(swapchains[released].handle, &rel);
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("xrWaitSwapchainImage failed: %1")
                            .arg(xrResultName(res)));
        }
    }

    const bool bgra = (swapchainFormat == VK_FORMAT_B8G8R8A8_UNORM ||
                       swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB);
    const size_t eyeBytes[2] = {
        size_t(swapchains[0].width) * size_t(swapchains[0].height) * 4,
        size_t(swapchains[1].width) * size_t(swapchains[1].height) * 4
    };
    const size_t offset[2] = { 0, (eyeBytes[0] + 63) & ~size_t(63) };
    const size_t totalBytes = offset[1] + eyeBytes[1];

    if (totalBytes > stagingSize || stagingBuffer == VK_NULL_HANDLE)
    {
        if (stagingMapped != nullptr)
        {
            vkUnmapMemory(vkDevice, stagingMemory);
            stagingMapped = nullptr;
        }
        if (stagingBuffer != VK_NULL_HANDLE)
            vkDestroyBuffer(vkDevice, stagingBuffer, nullptr);
        if (stagingMemory != VK_NULL_HANDLE)
            vkFreeMemory(vkDevice, stagingMemory, nullptr);
        stagingBuffer = VK_NULL_HANDLE;
        stagingMemory = VK_NULL_HANDLE;
        stagingSize = 0;
        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = totalBytes;
        bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer(vkDevice, &bufInfo, nullptr, &stagingBuffer) != VK_SUCCESS)
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("Could not allocate swapchain staging buffer."));
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(vkDevice, stagingBuffer, &req);
        VkPhysicalDeviceMemoryProperties memProps{};
        vkGetPhysicalDeviceMemoryProperties(vkPhysicalDevice, &memProps);
        uint32_t typeIndex = UINT32_MAX;
        const VkMemoryPropertyFlags preferred =
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
        const VkMemoryPropertyFlags fallback =
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (int pass = 0; pass < 2 && typeIndex == UINT32_MAX; ++pass)
        {
            const VkMemoryPropertyFlags want = pass == 0 ? preferred : fallback;
            for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i)
            {
                if ((req.memoryTypeBits & (1u << i)) &&
                    (memProps.memoryTypes[i].propertyFlags & want) == want)
                {
                    typeIndex = i;
                    break;
                }
            }
        }
        if (typeIndex == UINT32_MAX)
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("No host-visible memory for swapchain staging."));
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = typeIndex;
        if (vkAllocateMemory(vkDevice, &alloc, nullptr, &stagingMemory) != VK_SUCCESS ||
            vkBindBufferMemory(vkDevice, stagingBuffer, stagingMemory, 0) != VK_SUCCESS)
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("Could not allocate swapchain staging memory."));
        stagingSize = req.size;
        if (vkMapMemory(vkDevice, stagingMemory, 0, stagingSize, 0, &stagingMapped) != VK_SUCCESS ||
            stagingMapped == nullptr)
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("Could not map swapchain staging memory."));
    }

    const QImage *sources[2] = { &left, &right };
    for (int eye = 0; eye < 2; ++eye)
    {
        const Swapchain &sc = swapchains[eye];
        QImage rgba = *sources[eye];
        if (rgba.format() != QImage::Format_RGBA8888)
            rgba = rgba.convertToFormat(QImage::Format_RGBA8888);
        if (rgba.width() != sc.width || rgba.height() != sc.height)
            rgba = rgba.scaled(sc.width, sc.height, Qt::IgnoreAspectRatio,
                               Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
        if (rgba.isNull())
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("Empty eye image."));
        uchar *dstBase = static_cast<uchar *>(stagingMapped) + offset[eye];
        const int rowBytes = sc.width * 4;
        if (!bgra)
        {
            if (rgba.bytesPerLine() == rowBytes)
            {
                memcpy(dstBase, rgba.constBits(), size_t(rowBytes) * size_t(sc.height));
            }
            else
            {
                for (int y = 0; y < sc.height; ++y)
                    memcpy(dstBase + size_t(y) * size_t(rowBytes), rgba.constScanLine(y), rowBytes);
            }
        }
        else
        {
            for (int y = 0; y < sc.height; ++y)
            {
                const uchar *src = rgba.constScanLine(y);
                uchar *dst = dstBase + size_t(y) * size_t(rowBytes);
                for (int x = 0; x < sc.width; ++x)
                {
                    dst[0] = src[2];
                    dst[1] = src[1];
                    dst[2] = src[0];
                    dst[3] = src[3];
                    src += 4;
                    dst += 4;
                }
            }
        }
    }

    VkCommandBuffer cmd = vkCmd;
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS)
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("Could not begin swapchain copy command buffer."));
    for (int eye = 0; eye < 2; ++eye)
    {
        Swapchain &sc = swapchains[eye];
        VkImage image = sc.images[imageIndex[eye]];
        transitionImage(cmd, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy copy{};
        copy.bufferOffset = VkDeviceSize(offset[eye]);
        copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copy.imageExtent = { uint32_t(sc.width), uint32_t(sc.height), 1 };
        vkCmdCopyBufferToImage(cmd, stagingBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               1, &copy);
        transitionImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    }
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit(vkQueue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(vkQueue);

    for (int eye = 0; eye < 2; ++eye)
    {
        XrSwapchainImageReleaseInfo release{};
        release.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
        XrResult res = xrReleaseSwapchainImage(swapchains[eye].handle, &release);
        if (XR_FAILED(res))
            return setError(code, message, QStringLiteral("swapchainFailed"),
                            QStringLiteral("xrReleaseSwapchainImage failed: %1")
                            .arg(xrResultName(res)));
    }
    return true;
}

qint64 XrHostSession::Impl::toXrTimeNow() const
{
    if (instance == XR_NULL_HANDLE)
        return 0;
#if defined(Q_OS_WIN)
    if (pConvertWin32ToTime != nullptr)
    {
        LARGE_INTEGER counter;
        QueryPerformanceCounter(&counter);
        XrTime t = 0;
        if (XR_SUCCEEDED(pConvertWin32ToTime(instance, &counter, &t)))
            return t;
    }
#else
    if (pConvertTimespecToTime != nullptr)
    {
        timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        XrTime t = 0;
        if (XR_SUCCEEDED(pConvertTimespecToTime(instance, &ts, &t)))
            return t;
    }
#endif
    return 0;
}

void XrHostSession::Impl::refreshControllerTracking()
{
    bool anyProfile = false;
    if (session != XR_NULL_HANDLE && instance != XR_NULL_HANDLE)
    {
        for (int hand = 0; hand < 2 && !anyProfile; ++hand)
        {
            if (handPaths[hand] == XR_NULL_PATH)
                continue;
            XrInteractionProfileState state{};
            state.type = XR_TYPE_INTERACTION_PROFILE_STATE;
            if (XR_FAILED(xrGetCurrentInteractionProfile(session, handPaths[hand], &state)) ||
                state.interactionProfile == XR_NULL_PATH)
                continue;
            char buffer[XR_MAX_PATH_LENGTH + 1] = {};
            uint32_t length = 0;
            if (XR_FAILED(xrPathToString(instance, state.interactionProfile,
                                         uint32_t(sizeof(buffer)), &length, buffer)))
                continue;
            const QString profile = QString::fromUtf8(buffer).trimmed();
            if (!profile.isEmpty() && profile != QStringLiteral("/none"))
                anyProfile = true;
        }
    }
    caps.controllerTracking = anyProfile;
}

void XrHostSession::Impl::syncInput(XrTime predictedDisplayTime)
{
    const XrInputSnapshot previous = inputState;
    inputState = XrInputSnapshot();
    if (session == XR_NULL_HANDLE || actionSet == XR_NULL_HANDLE)
        return;
    XrActiveActionSet active{};
    active.actionSet = actionSet;
    active.subactionPath = XR_NULL_PATH;
    XrActionsSyncInfo sync{};
    sync.type = XR_TYPE_ACTIONS_SYNC_INFO;
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    const XrResult syncResult = xrSyncActions(session, &sync);
    actionSyncOk = XR_SUCCEEDED(syncResult);
    if (!actionSyncOk)
    {
        inputState = previous;
        return;
    }
    inputState.focused = (sessionState == XR_SESSION_STATE_FOCUSED);
    inputState.inputActive = (sessionState == XR_SESSION_STATE_FOCUSED);
    auto readPoseSpace = [&](XrSpace space, XrTime time, QVector3D &pos,
                             QQuaternion &rot, bool &posValid, bool &oriValid) {
        posValid = false;
        oriValid = false;
        if (space == XR_NULL_HANDLE || playSpace == XR_NULL_HANDLE)
            return;
        XrSpaceLocation loc{};
        loc.type = XR_TYPE_SPACE_LOCATION;
        if (XR_FAILED(xrLocateSpace(space, playSpace, time, &loc)))
            return;
        if (loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)
        {
            pos = toQlcPos(loc.pose.position);
            posValid = true;
        }
        if (loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)
        {
            rot = toQlcOri(loc.pose.orientation);
            oriValid = true;
        }
    };
    if (viewSpace != XR_NULL_HANDLE && playSpace != XR_NULL_HANDLE)
    {
        XrSpaceLocation loc{};
        loc.type = XR_TYPE_SPACE_LOCATION;
        if (XR_SUCCEEDED(xrLocateSpace(viewSpace, playSpace, predictedDisplayTime, &loc)))
        {
            const XrSpaceLocationFlags valid = XR_SPACE_LOCATION_POSITION_VALID_BIT |
                    XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            if ((loc.locationFlags & valid) == valid)
            {
                inputState.headValid = true;
                inputState.headPos = toQlcPos(loc.pose.position);
                inputState.headRot = toQlcOri(loc.pose.orientation);
            }
        }
    }
    for (int hand = 0; hand < 2; ++hand)
    {
        XrControllerState &c = inputState.controllers[hand];
        const XrControllerState &prev = previous.controllers[hand];
        bool posePosValid = false, poseOriValid = false;
        bool aimPosValid = false, aimOriValid = false;
        readPoseSpace(controllerSpaces[hand][0], predictedDisplayTime,
                      c.posePos, c.poseRot, posePosValid, poseOriValid);
        const bool rawPoseValid = posePosValid && poseOriValid;
        readPoseSpace(controllerSpaces[hand][1], predictedDisplayTime,
                      c.aimPos, c.aimRot, aimPosValid, aimOriValid);
        const bool rawAimValid = aimPosValid && aimOriValid;
        // A controller that was put down keeps its last pose for a long time.
        // Whether somebody uses it only shows in the state of the action.
        auto isActive = [&](XrAction action) {
            XrActionStateGetInfo info{};
            info.type = XR_TYPE_ACTION_STATE_GET_INFO;
            info.action = action;
            info.subactionPath = handPaths[hand];
            XrActionStatePose state{};
            state.type = XR_TYPE_ACTION_STATE_POSE;
            return action != XR_NULL_HANDLE &&
                    XR_SUCCEEDED(xrGetActionStatePose(session, &info, &state)) && state.isActive;
        };
        const bool rawTracked = (rawPoseValid && isActive(gripAction)) || (rawAimValid && isActive(aimAction));
        if (rawTracked)
        {
            lastControllerRawTime[hand] = predictedDisplayTime;
        }
        // Keep the last valid pose for a short grace period to bridge single
        // dropped frames; after that, report tracking as lost so hand tracking
        // can take over automatically and stale controllers are hidden.
        const qint64 graceNs = 300000000LL;
        const bool withinGrace = rawTracked ||
                (lastControllerRawTime[hand] != 0 &&
                 predictedDisplayTime >= lastControllerRawTime[hand] &&
                 predictedDisplayTime - lastControllerRawTime[hand] <= graceNs);
        if (withinGrace)
        {
            if (!posePosValid && prev.poseValid)
            {
                c.posePos = prev.posePos;
                posePosValid = true;
            }
            if (!poseOriValid && prev.poseValid)
            {
                c.poseRot = prev.poseRot;
                poseOriValid = true;
            }
            if (!aimPosValid && prev.aimValid)
            {
                c.aimPos = prev.aimPos;
                aimPosValid = true;
            }
            if (!aimOriValid && prev.aimValid)
            {
                c.aimRot = prev.aimRot;
                aimOriValid = true;
            }
        }
        else
            posePosValid = poseOriValid = aimPosValid = aimOriValid = false;
        c.tracked = rawTracked;
        c.poseValid = posePosValid && poseOriValid;
        c.aimValid = aimPosValid && aimOriValid;
        if (!c.aimValid && c.poseValid)
        {
            c.aimValid = true;
            c.aimPos = c.posePos;
            c.aimRot = c.poseRot;
        }
        else if (!c.poseValid && c.aimValid)
        {
            c.poseValid = true;
            c.posePos = c.aimPos;
            c.poseRot = c.aimRot;
        }
        auto readFloat = [&](XrAction action) {
            if (action == XR_NULL_HANDLE)
                return 0.0f;
            XrActionStateGetInfo info{};
            info.type = XR_TYPE_ACTION_STATE_GET_INFO;
            info.action = action;
            info.subactionPath = handPaths[hand];
            XrActionStateFloat state{};
            state.type = XR_TYPE_ACTION_STATE_FLOAT;
            if (XR_FAILED(xrGetActionStateFloat(session, &info, &state)) || !state.isActive)
                return 0.0f;
            return state.currentState;
        };
        auto readBool = [&](XrAction action) {
            if (action == XR_NULL_HANDLE)
                return false;
            XrActionStateGetInfo info{};
            info.type = XR_TYPE_ACTION_STATE_GET_INFO;
            info.action = action;
            info.subactionPath = handPaths[hand];
            XrActionStateBoolean state{};
            state.type = XR_TYPE_ACTION_STATE_BOOLEAN;
            if (XR_FAILED(xrGetActionStateBoolean(session, &info, &state)) || !state.isActive)
                return false;
            return state.currentState == XR_TRUE;
        };
        auto readVec2 = [&](XrAction action) {
            if (action == XR_NULL_HANDLE)
                return QVector2D();
            XrActionStateGetInfo info{};
            info.type = XR_TYPE_ACTION_STATE_GET_INFO;
            info.action = action;
            info.subactionPath = handPaths[hand];
            XrActionStateVector2f state{};
            state.type = XR_TYPE_ACTION_STATE_VECTOR2F;
            if (XR_FAILED(xrGetActionStateVector2f(session, &info, &state)) || !state.isActive)
                return QVector2D();
            return QVector2D(state.currentState.x, state.currentState.y);
        };
        c.trigger = readFloat(triggerAction[hand]);
        c.squeeze = readFloat(squeezeAction[hand]);
        c.thumbstick = readVec2(stickAction[hand]);
        c.primary = readBool(primaryAction[hand]);
        c.secondary = readBool(secondaryAction[hand]);
        c.menu = readBool(menuAction[hand]);
    }
#if defined(XR_EXT_hand_tracking)
    if (playSpace != XR_NULL_HANDLE && pLocateHandJoints != nullptr)
    {
        for (int hand = 0; hand < 2; ++hand)
        {
            XrHandState &out = inputState.hands[hand];
            if (handTrackers[hand] == XR_NULL_HANDLE)
                continue;
            XrHandJointLocationEXT locations[XR_HAND_JOINT_COUNT_EXT];
            for (int j = 0; j < XR_HAND_JOINT_COUNT_EXT; ++j)
            {
                locations[j].locationFlags = 0;
                locations[j].pose.position = { 0.0f, 0.0f, 0.0f };
                locations[j].pose.orientation = { 0.0f, 0.0f, 0.0f, 1.0f };
                locations[j].radius = 0.0f;
            }
            XrHandJointsLocateInfoEXT locate{};
            locate.type = XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT;
            locate.baseSpace = playSpace;
            locate.time = predictedDisplayTime;
            XrHandJointLocationsEXT located{};
            located.type = XR_TYPE_HAND_JOINT_LOCATIONS_EXT;
            located.jointCount = XR_HAND_JOINT_COUNT_EXT;
            located.jointLocations = locations;
            XrHandTrackingAimStateFB aim{};
            aim.type = XR_TYPE_HAND_TRACKING_AIM_STATE_FB;
            XrHandTrackingDataSourceStateEXT source{};
            source.type = XR_TYPE_HAND_TRACKING_DATA_SOURCE_STATE_EXT;
            if (handAimExtension)
                located.next = &aim;
            if (handSourceExtension)
            {
                source.next = located.next;
                located.next = &source;
            }
            const XrResult handRes = pLocateHandJoints(handTrackers[hand], &locate, &located);
            if (XR_FAILED(handRes) || !located.isActive)
                continue;
            out.active = true;
            out.fromController = handSourceExtension && source.isActive &&
                    source.dataSource == XR_HAND_TRACKING_DATA_SOURCE_CONTROLLER_EXT;
            if (handAimExtension && (aim.status & XR_HAND_TRACKING_AIM_COMPUTED_BIT_FB))
            {
                out.systemGesture = (aim.status & XR_HAND_TRACKING_AIM_SYSTEM_GESTURE_BIT_FB) != 0;
                out.menuGesture = (aim.status & XR_HAND_TRACKING_AIM_MENU_PRESSED_BIT_FB) != 0;
                if (aim.status & XR_HAND_TRACKING_AIM_VALID_BIT_FB)
                {
                    out.aimValid = true;
                    out.aimPos = toQlcPos(aim.aimPose.position);
                    out.aimRot = toQlcOri(aim.aimPose.orientation);
                }
            }
            out.joints.resize(XR_HAND_JOINT_COUNT_EXT);
            const XrHandState &prev = previous.hands[hand];
            int validJoints = 0;
            const XrSpaceLocationFlags validFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT |
                    XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            for (int j = 0; j < XR_HAND_JOINT_COUNT_EXT; ++j)
            {
                XrHandJointState &joint = out.joints[j];
                const bool valid = (locations[j].locationFlags & validFlags) == validFlags;
                if (valid)
                {
                    joint.valid = true;
                    joint.pos = toQlcPos(locations[j].pose.position);
                    joint.rot = toQlcOri(locations[j].pose.orientation);
                    joint.radius = qMax(0.002f, locations[j].radius);
                    ++validJoints;
                }
                else if (prev.joints.size() == XR_HAND_JOINT_COUNT_EXT &&
                         prev.joints.at(j).valid)
                {
                    joint = prev.joints.at(j);
                    ++validJoints;
                }
            }
            // half a hand cannot be drawn and points anywhere
            out.valid = validJoints == XR_HAND_JOINT_COUNT_EXT;
        }
    }
#endif
    if (!caps.controllerTracking)
        refreshControllerTracking();
}

void XrHostSession::Impl::shutdown()
{
    if (frameLoopRunning)
        endSession();
    destroyPassthroughFb();
    destroySwapchains();
    if (playSpace != XR_NULL_HANDLE && session != XR_NULL_HANDLE)
        xrDestroySpace(playSpace);
    if (viewSpace != XR_NULL_HANDLE && session != XR_NULL_HANDLE)
        xrDestroySpace(viewSpace);
    playSpace = XR_NULL_HANDLE;
    viewSpace = XR_NULL_HANDLE;
    for (int h = 0; h < 2; ++h)
        for (int s = 0; s < 2; ++s)
        {
            if (controllerSpaces[h][s] != XR_NULL_HANDLE && session != XR_NULL_HANDLE)
                xrDestroySpace(controllerSpaces[h][s]);
            controllerSpaces[h][s] = XR_NULL_HANDLE;
        }
#if defined(XR_EXT_hand_tracking)
    for (int hand = 0; hand < 2; ++hand)
    {
        if (handTrackers[hand] != XR_NULL_HANDLE && pDestroyHandTracker != nullptr)
            pDestroyHandTracker(handTrackers[hand]);
        handTrackers[hand] = XR_NULL_HANDLE;
    }
#endif
    if (actionSet != XR_NULL_HANDLE)
    {
        xrDestroyActionSet(actionSet);
        actionSet = XR_NULL_HANDLE;
    }
    if (session != XR_NULL_HANDLE)
    {
        xrDestroySession(session);
        session = XR_NULL_HANDLE;
    }
    imagesAcquired = false;
    sessionCreated = false;
    destroyVulkanPresenter();
    if (instance != XR_NULL_HANDLE)
    {
        xrDestroyInstance(instance);
        instance = XR_NULL_HANDLE;
    }
    initialized = false;
}

XrHostSession::XrHostSession()
    : m_impl(new Impl)
{
}

XrHostSession::~XrHostSession()
{
    shutdown();
}

bool XrHostSession::initialize(QString *errorCode, QString *errorMessage)
{
    if (m_impl->initialized)
        return true;
    if (!m_impl->createInstance(errorCode, errorMessage))
    {
        m_impl->shutdown();
        return false;
    }
    if (!m_impl->createSession(errorCode, errorMessage))
    {
        m_impl->shutdown();
        return false;
    }
    m_impl->initialized = true;
    return true;
}

void XrHostSession::shutdown()
{
    m_impl->shutdown();
}

const XrSessionCaps &XrHostSession::capabilities() const
{
    return m_impl->caps;
}

bool XrHostSession::isFrameLoopRunning() const
{
    return m_impl->frameLoopRunning;
}

bool XrHostSession::startSession(QString *errorCode, QString *errorMessage)
{
    if (!m_impl->initialized || !m_impl->sessionCreated)
    {
        if (errorCode) *errorCode = QStringLiteral("sessionNotCreated");
        if (errorMessage) *errorMessage = QStringLiteral("OpenXR session has not been initialized.");
        return false;
    }
    m_impl->exitRequested = false;
    return true;
}

bool XrHostSession::pollEvents(QString *errorCode, QString *errorMessage, bool &shouldExit)
{
    shouldExit = false;
    if (!m_impl->initialized || m_impl->instance == XR_NULL_HANDLE)
        return true;
    XrEventDataBuffer buffer{};
    buffer.type = XR_TYPE_EVENT_DATA_BUFFER;
    while (true)
    {
        XrResult res = xrPollEvent(m_impl->instance, &buffer);
        if (res == XR_EVENT_UNAVAILABLE)
            break;
        if (XR_FAILED(res))
        {
            return setError(errorCode, errorMessage, QStringLiteral("eventPollFailed"),
                            QStringLiteral("xrPollEvent failed: %1").arg(xrResultName(res)));
        }
        switch (buffer.type)
        {
        case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED:
        {
            const auto *ev = reinterpret_cast<const XrEventDataSessionStateChanged *>(&buffer);
            m_impl->sessionState = ev->state;
            switch (ev->state)
            {
            case XR_SESSION_STATE_READY:
                m_impl->beginSession();
                m_impl->frameLoopRunning = true;
                break;
            case XR_SESSION_STATE_STOPPING:
                m_impl->endSession();
                break;
            case XR_SESSION_STATE_LOSS_PENDING:
                return setError(errorCode, errorMessage, QStringLiteral("sessionLost"),
                                QStringLiteral("The OpenXR session was lost."));
            case XR_SESSION_STATE_EXITING:
                shouldExit = true;
                break;
            case XR_SESSION_STATE_FOCUSED:
            case XR_SESSION_STATE_VISIBLE:
            case XR_SESSION_STATE_SYNCHRONIZED:
            case XR_SESSION_STATE_IDLE:
                break;
            default:
                break;
            }
            break;
        }
        case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING:
            return setError(errorCode, errorMessage, QStringLiteral("instanceLost"),
                            QStringLiteral("The OpenXR instance was lost."));
        case XR_TYPE_EVENT_DATA_PASSTHROUGH_STATE_CHANGED_FB:
        {
            const auto *ev = reinterpret_cast<const XrEventDataPassthroughStateChangedFB *>(&buffer);
            // Whoever does not use the layer does not care about its state.
            if (m_impl->alphaBlendSupported)
                break;
            if (ev->flags & XR_PASSTHROUGH_STATE_CHANGED_NON_RECOVERABLE_ERROR_BIT_FB)
            {
                m_impl->destroyPassthroughFb();
                m_impl->caps.passthroughFbLayer = false;
                m_impl->pendingPassthroughEvent = true;
                m_impl->pendingPassthroughEnabled = false;
                m_impl->pendingPassthroughReason = QStringLiteral("sessionStateChanged");
            }
            else if (ev->flags & XR_PASSTHROUGH_STATE_CHANGED_REINIT_REQUIRED_BIT_FB)
            {
                // The next frame that needs it creates it again.
                m_impl->destroyPassthroughFb();
            }
            // A recoverable error ends by itself: the layer just stays.
            break;
        }
        case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED:
            m_impl->refreshControllerTracking();
            break;
        case XR_TYPE_EVENT_DATA_VISIBILITY_MASK_CHANGED_KHR:
        case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING:
        default:
            break;
        }
        buffer.type = XR_TYPE_EVENT_DATA_BUFFER;
    }
    return true;
}

bool XrHostSession::beginFrame(XrFrameInfo &info, QString *errorCode, QString *errorMessage)
{
    info = XrFrameInfo();
    if (!m_impl->frameLoopRunning || m_impl->session == XR_NULL_HANDLE)
        return true;
    XrFrameWaitInfo waitInfo{};
    waitInfo.type = XR_TYPE_FRAME_WAIT_INFO;
    XrFrameState state{};
    state.type = XR_TYPE_FRAME_STATE;
    XrResult res = xrWaitFrame(m_impl->session, &waitInfo, &state);
    if (XR_FAILED(res))
        return setError(errorCode, errorMessage, QStringLiteral("frameFailed"),
                        QStringLiteral("xrWaitFrame failed: %1").arg(xrResultName(res)));
    XrFrameBeginInfo beginInfo{};
    beginInfo.type = XR_TYPE_FRAME_BEGIN_INFO;
    res = xrBeginFrame(m_impl->session, &beginInfo);
    if (XR_FAILED(res))
        return setError(errorCode, errorMessage, QStringLiteral("frameFailed"),
                        QStringLiteral("xrBeginFrame failed: %1").arg(xrResultName(res)));
    m_impl->frame.state = state;
    m_impl->frame.begun = true;
    m_impl->frame.shouldRender = state.shouldRender == XR_TRUE;
    m_impl->frame.views.resize(m_impl->viewConfigs.size());
    for (XrView &v : m_impl->frame.views)
        v.type = XR_TYPE_VIEW;
    XrViewLocateInfo locate{};
    locate.type = XR_TYPE_VIEW_LOCATE_INFO;
    locate.viewConfigurationType = m_impl->viewConfig;
    locate.displayTime = state.predictedDisplayTime;
    locate.space = m_impl->playSpace;
    XrViewState viewState{};
    viewState.type = XR_TYPE_VIEW_STATE;
    uint32_t viewCount = 0;
    res = xrLocateViews(m_impl->session, &locate, &viewState,
                        uint32_t(m_impl->frame.views.size()), &viewCount,
                        m_impl->frame.views.data());
    if (XR_FAILED(res))
        return setError(errorCode, errorMessage, QStringLiteral("viewLocateFailed"),
                        QStringLiteral("xrLocateViews failed: %1").arg(xrResultName(res)));
    if (viewCount < 2)
        m_impl->frame.shouldRender = false;
    m_impl->frame.views.resize(viewCount);
    const bool positionValid = (viewState.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) != 0;
    const bool orientationValid = (viewState.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) != 0;
    info.shouldRender = m_impl->frame.shouldRender && positionValid && orientationValid;
    info.predictedTimeSeconds = double(state.predictedDisplayTime) / 1e9;
    for (int i = 0; i < int(m_impl->frame.views.size()) && i < 2; ++i)
    {
        const XrView &v = m_impl->frame.views[size_t(i)];
        XrEyeView eye;
        eye.position = toQlcPos(v.pose.position);
        eye.orientation = toQlcOri(v.pose.orientation);
        eye.angleLeft = double(v.fov.angleLeft);
        eye.angleRight = double(v.fov.angleRight);
        eye.angleUp = double(v.fov.angleUp);
        eye.angleDown = double(v.fov.angleDown);
        eye.fovY = eye.angleUp - eye.angleDown;
        const bool fovValid = qIsFinite(eye.angleLeft) && qIsFinite(eye.angleRight) &&
                qIsFinite(eye.angleUp) && qIsFinite(eye.angleDown) &&
                eye.angleRight > eye.angleLeft && eye.angleUp > eye.angleDown &&
                eye.angleLeft > -1.5 && eye.angleRight < 1.5 &&
                eye.angleDown > -1.5 && eye.angleUp < 1.5;
        if (!fovValid || eye.fovY <= 0.01)
        {
            eye.fovY = qDegreesToRadians(90.0);
            eye.angleLeft = -eye.fovY * 0.5;
            eye.angleRight = eye.fovY * 0.5;
            eye.angleUp = eye.fovY * 0.5;
            eye.angleDown = -eye.fovY * 0.5;
            eye.asymmetricFov = false;
        }
        else
        {
            eye.asymmetricFov = true;
        }
        eye.width = m_impl->swapchains[i].width;
        eye.height = m_impl->swapchains[i].height;
        info.eyes << eye;
    }
    m_impl->syncInput(state.predictedDisplayTime);
    return true;
}

void XrHostSession::Impl::releaseAcquiredImages()
{
    if (!imagesAcquired)
        return;
    for (int eye = 0; eye < 2; ++eye)
    {
        XrSwapchainImageReleaseInfo release{};
        release.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
        xrReleaseSwapchainImage(swapchains[eye].handle, &release);
    }
    imagesAcquired = false;
}

bool XrHostSession::Impl::composeEndFrame(bool projected, float passthroughBlend,
                                         QString *code, QString *message)
{
    setPassthroughBlend(passthroughBlend);
    const PassthroughComposition plan = passthroughComposition(
                alphaBlendSupported, passthrough != XR_NULL_HANDLE && passthroughRunning, passthroughBlend);
    XrCompositionLayerProjection projection{};
    projection.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION;
    std::vector<XrCompositionLayerProjectionView> layerViews;
    // Our pictures are premultiplied with their alpha. Without this flag the
    // headset takes them as opaque and nothing of the real room gets through.
    if (plan.sceneHasAlpha)
        projection.layerFlags |= XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    if (projected)
    {
        layerViews.resize(2);
        for (int eye = 0; eye < 2; ++eye)
        {
            XrCompositionLayerProjectionView &lv = layerViews[size_t(eye)];
            lv.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
            lv.pose = frame.views[size_t(eye)].pose;
            lv.fov = frame.views[size_t(eye)].fov;
            lv.subImage.swapchain = swapchains[eye].handle;
            lv.subImage.imageRect.offset = { 0, 0 };
            lv.subImage.imageRect.extent = { swapchains[eye].width,
                                             swapchains[eye].height };
            lv.subImage.imageArrayIndex = 0;
        }
        projection.space = playSpace;
        projection.viewCount = 2;
        projection.views = layerViews.data();
    }
    XrCompositionLayerPassthroughFB ptLayer{};
    std::vector<const XrCompositionLayerBaseHeader *> layers;
    if (plan.passthroughLayer)
    {
        ptLayer.type = XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB;
        ptLayer.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        ptLayer.space = XR_NULL_HANDLE;    // the layer fills the whole view
        ptLayer.layerHandle = passthroughLayer;
        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&ptLayer));
    }
    if (projected)
        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&projection));
    XrFrameEndInfo endInfo{};
    endInfo.type = XR_TYPE_FRAME_END_INFO;
    endInfo.displayTime = frame.state.predictedDisplayTime;
    endInfo.environmentBlendMode = plan.blendMode ? XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND
                                                  : XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    endInfo.layerCount = uint32_t(layers.size());
    endInfo.layers = layers.empty() ? nullptr : layers.data();
    XrResult res = xrEndFrame(session, &endInfo);
    if (XR_FAILED(res) && res != XR_ERROR_SESSION_NOT_RUNNING)
        return setError(code, message, QStringLiteral("frameFailed"),
                        QStringLiteral("xrEndFrame failed: %1").arg(xrResultName(res)));
    return true;
}

bool XrHostSession::endFrame(const XrFrameInfo &frame, const QImage &left, const QImage &right,
                         float passthroughBlend, QString *errorCode, QString *errorMessage)
{
    Q_UNUSED(frame);
    if (!m_impl->frame.begun || m_impl->session == XR_NULL_HANDLE)
        return true;
    m_impl->frame.begun = false;
    bool projected = false;
    if (m_impl->frame.shouldRender && m_impl->frame.views.size() >= 2 &&
        !left.isNull() && !right.isNull())
    {
        if (!m_impl->copyImagesToSwapchains(left, right, errorCode, errorMessage))
        {
            // a frame that was begun has to be ended, even without a picture
            QString ignored;
            m_impl->composeEndFrame(false, 0.0f, &ignored, &ignored);
            return false;
        }
        projected = true;
    }
    return m_impl->composeEndFrame(projected, passthroughBlend, errorCode, errorMessage);
}

const XrVulkanContext &XrHostSession::vulkanContext() const
{
    static XrVulkanContext context;
    context = XrVulkanContext();
    context.instance = m_impl->vkInstance;
    context.physicalDevice = m_impl->vkPhysicalDevice;
    context.device = m_impl->vkDevice;
    context.queue = m_impl->vkQueue;
    context.queueFamily = m_impl->vkQueueFamily;
    context.accelerationStructure = m_impl->vkAccelerationStructure;
    context.rayQuery = m_impl->vkRayQuery;
    context.bufferDeviceAddress = m_impl->vkBufferDeviceAddress;
    context.swapchainFormat = int(m_impl->swapchainFormat);
    for (int eye = 0; eye < 2; ++eye)
    {
        context.swapchainWidth[eye] = m_impl->swapchains[eye].width;
        context.swapchainHeight[eye] = m_impl->swapchains[eye].height;
    }
    return context;
}

bool XrHostSession::acquireFrameTargets(XrFrameTarget &left, XrFrameTarget &right,
                                        QString *errorCode, QString *errorMessage)
{
    if (!m_impl->frame.begun || !m_impl->frame.shouldRender ||
        m_impl->frame.views.size() < 2 || m_impl->session == XR_NULL_HANDLE ||
        m_impl->imagesAcquired)
        return false;
    XrSwapchainImageAcquireInfo acquire{};
    acquire.type = XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO;
    XrSwapchainImageWaitInfo waitInfo{};
    waitInfo.type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO;
    waitInfo.timeout = XR_INFINITE_DURATION;
    int acquiredCount = 0;
    auto releasePartial = [&]() {
        XrSwapchainImageReleaseInfo rel{};
        rel.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
        for (int eye = 0; eye < acquiredCount; ++eye)
            xrReleaseSwapchainImage(m_impl->swapchains[eye].handle, &rel);
    };
    for (int eye = 0; eye < 2; ++eye)
    {
        XrResult res = xrAcquireSwapchainImage(m_impl->swapchains[eye].handle, &acquire,
                                               &m_impl->acquiredImageIndex[eye]);
        if (XR_FAILED(res))
        {
            releasePartial();
            setError(errorCode, errorMessage, QStringLiteral("swapchainFailed"),
                     QStringLiteral("xrAcquireSwapchainImage failed: %1").arg(xrResultName(res)));
            return false;
        }
        ++acquiredCount;
        res = xrWaitSwapchainImage(m_impl->swapchains[eye].handle, &waitInfo);
        if (XR_FAILED(res))
        {
            releasePartial();
            setError(errorCode, errorMessage, QStringLiteral("swapchainFailed"),
                     QStringLiteral("xrWaitSwapchainImage failed: %1").arg(xrResultName(res)));
            return false;
        }
    }
    m_impl->imagesAcquired = true;
    XrFrameTarget *targets[2] = { &left, &right };
    for (int eye = 0; eye < 2; ++eye)
    {
        targets[eye]->image = m_impl->swapchains[eye].images[m_impl->acquiredImageIndex[eye]];
        targets[eye]->width = m_impl->swapchains[eye].width;
        targets[eye]->height = m_impl->swapchains[eye].height;
        targets[eye]->format = int(m_impl->swapchainFormat);
    }
    return true;
}

bool XrHostSession::endFrameRendered(const XrFrameInfo &frame, float passthroughBlend,
                                     QString *errorCode, QString *errorMessage)
{
    Q_UNUSED(frame);
    if (!m_impl->frame.begun || m_impl->session == XR_NULL_HANDLE)
        return true;
    m_impl->frame.begun = false;
    const bool projected = m_impl->imagesAcquired;
    m_impl->releaseAcquiredImages();
    return m_impl->composeEndFrame(projected, passthroughBlend, errorCode, errorMessage);
}

bool XrHostSession::Impl::setPassthroughBlend(float blend)
{
    // The headset either mixes our picture with the room by itself (alpha blend,
    // preferred) or it shows the room as a layer of its own behind our picture.
    // Only one of the two may ever run, together they cancel each other out.
    if (alphaBlendSupported)
        return true;
    if (blend <= PassthroughMinimum)
    {
        if (passthroughRunning && passthrough != XR_NULL_HANDLE && pPassthroughPause != nullptr)
            pPassthroughPause(passthrough);
        passthroughRunning = false;
        return true;
    }
    if (!caps.passthroughFbLayer || !createPassthroughFb())
        return false;
    if (!passthroughRunning)
        passthroughRunning = XR_SUCCEEDED(pPassthroughStart(passthrough));
    return passthroughRunning;
}

bool XrHostSession::setPassthroughBlend(float blend)
{
    return m_impl->setPassthroughBlend(blend);
}

bool XrHostSession::applyHaptics(int hand, float durationSeconds, float amplitude)
{
    if (!m_impl->initialized || m_impl->session == XR_NULL_HANDLE ||
        hand < 0 || hand > 1)
        return false;
    XrHapticActionInfo info{};
    info.type = XR_TYPE_HAPTIC_ACTION_INFO;
    info.action = m_impl->hapticAction[hand];
    info.subactionPath = m_impl->handPaths[hand];
    XrHapticVibration vibration{};
    vibration.type = XR_TYPE_HAPTIC_VIBRATION;
    vibration.duration = XrDuration(qBound(0.01, double(durationSeconds), 2.0) * 1e9);
    vibration.frequency = XR_FREQUENCY_UNSPECIFIED;
    vibration.amplitude = qBound(0.0f, amplitude, 1.0f);
    XrResult res = xrApplyHapticFeedback(m_impl->session, &info,
                                         reinterpret_cast<const XrHapticBaseHeader *>(&vibration));
    return XR_SUCCEEDED(res);
}

bool XrHostSession::recenter()
{
    // OpenXR recenter is runtime-driven; the host also resets VrOrigin on this
    // request through settings.
    return true;
}

XrInputSnapshot XrHostSession::input() const
{
    return m_impl->inputState;
}

bool XrHostSession::takePassthroughEvent(bool &enabled, QString &reason)
{
    if (!m_impl->pendingPassthroughEvent)
        return false;
    enabled = m_impl->pendingPassthroughEnabled;
    reason = m_impl->pendingPassthroughReason;
    m_impl->pendingPassthroughEvent = false;
    return true;
}

bool XrHostSession::renderingStateActive() const
{
    return m_impl->sessionState == XR_SESSION_STATE_SYNCHRONIZED ||
           m_impl->sessionState == XR_SESSION_STATE_VISIBLE ||
           m_impl->sessionState == XR_SESSION_STATE_FOCUSED;
}

QString XrHostSession::sessionStateName() const
{
    switch (m_impl->sessionState)
    {
    case XR_SESSION_STATE_IDLE: return QStringLiteral("idle");
    case XR_SESSION_STATE_READY: return QStringLiteral("ready");
    case XR_SESSION_STATE_SYNCHRONIZED: return QStringLiteral("synchronized");
    case XR_SESSION_STATE_VISIBLE: return QStringLiteral("visible");
    case XR_SESSION_STATE_FOCUSED: return QStringLiteral("focused");
    case XR_SESSION_STATE_STOPPING: return QStringLiteral("stopping");
    case XR_SESSION_STATE_LOSS_PENDING: return QStringLiteral("lossPending");
    case XR_SESSION_STATE_EXITING: return QStringLiteral("exiting");
    default: return QStringLiteral("unknown");
    }
}

} // namespace vr
} // namespace preview3d
