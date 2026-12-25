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
    bool passthroughActive = false;
    bool passthroughEnabled = false;
    bool multiviewSupported = false;
    bool depthLayerSupported = false;
    bool pendingPassthroughEvent = false;
    bool pendingPassthroughEnabled = false;
    QString pendingPassthroughReason;
    XrSessionCaps caps;

    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId systemId = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSpace playSpace = XR_NULL_HANDLE;
    XrSpace viewSpace = XR_NULL_HANDLE;
    XrSpace controllerSpaces[2][2] = {}; // [hand][0=grip(p alm),1=aim]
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

    XrSessionState sessionState = XR_SESSION_STATE_IDLE;
    XrViewConfigurationType viewConfig = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    std::vector<XrViewConfigurationView> viewConfigs;
    XrEnvironmentBlendMode blendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    XrEnvironmentBlendMode activeBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    float passthroughBlend = 0.0f;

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
    void syncInput(XrTime predictedDisplayTime);
    bool copyImageToSwapchain(int eye, const QImage &image, QString *code, QString *message);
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
    VkDeviceCreateInfo deviceCreateInfo{};
    deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceCreateInfo.queueCreateInfoCount = 1;
    deviceCreateInfo.pQueueCreateInfos = &queueInfo;
    XrVulkanDeviceCreateInfoKHR xrDeviceInfo{};
    xrDeviceInfo.type = XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR;
    xrDeviceInfo.systemId = systemId;
    xrDeviceInfo.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
    xrDeviceInfo.vulkanPhysicalDevice = vkPhysicalDevice;
    xrDeviceInfo.vulkanCreateInfo = &deviceCreateInfo;
    res = pCreateVulkanDevice(instance, &xrDeviceInfo, &vkDevice, &vkResult);
    if (XR_FAILED(res) || vkResult != VK_SUCCESS || vkDevice == VK_NULL_HANDLE)
        return setError(code, message, QStringLiteral("vulkanInitFailed"),
                        QStringLiteral("Could not create the OpenXR Vulkan device: %1 / VkResult %2")
                        .arg(xrResultName(res)).arg(int(vkResult)));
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
                 "/input/select/click", nullptr,
                 "/input/select/click", nullptr,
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
    pPassthroughStart(passthrough);
    passthroughActive = true;
    return true;
}

void XrHostSession::Impl::destroyPassthroughFb()
{
    if (pPassthroughPause && passthrough != XR_NULL_HANDLE)
        pPassthroughPause(passthrough);
    if (pDestroyPassthroughLayer && passthroughLayer != XR_NULL_HANDLE)
        pDestroyPassthroughLayer(passthroughLayer);
    if (pDestroyPassthrough && passthrough != XR_NULL_HANDLE)
        pDestroyPassthrough(passthrough);
    passthroughLayer = XR_NULL_HANDLE;
    passthrough = XR_NULL_HANDLE;
    passthroughActive = false;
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

bool XrHostSession::Impl::copyImageToSwapchain(int eye, const QImage &source, QString *code,
                                           QString *message)
{
    Swapchain &sc = swapchains[eye];
    if (sc.handle == XR_NULL_HANDLE || vkDevice == VK_NULL_HANDLE)
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("Swapchain is not initialized."));
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquire{};
    acquire.type = XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO;
    XrResult res = xrAcquireSwapchainImage(sc.handle, &acquire, &imageIndex);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("xrAcquireSwapchainImage failed: %1").arg(xrResultName(res)));
    XrSwapchainImageWaitInfo waitInfo{};
    waitInfo.type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO;
    waitInfo.timeout = XR_INFINITE_DURATION;
    res = xrWaitSwapchainImage(sc.handle, &waitInfo);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("xrWaitSwapchainImage failed: %1").arg(xrResultName(res)));
    QImage rgba = source.convertToFormat(QImage::Format_RGBA8888);
    if (rgba.width() != sc.width || rgba.height() != sc.height)
        rgba = rgba.scaled(sc.width, sc.height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                .convertToFormat(QImage::Format_RGBA8888);
    const bool bgra = (swapchainFormat == VK_FORMAT_B8G8R8A8_UNORM ||
                       swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB);
    if (bgra)
        rgba = rgba.rgbSwapped();
    const size_t bytes = size_t(sc.width) * size_t(sc.height) * 4;
    if (bytes > stagingSize || stagingBuffer == VK_NULL_HANDLE)
    {
        if (stagingBuffer != VK_NULL_HANDLE)
            vkDestroyBuffer(vkDevice, stagingBuffer, nullptr);
        if (stagingMemory != VK_NULL_HANDLE)
            vkFreeMemory(vkDevice, stagingMemory, nullptr);
        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = bytes;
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
        stagingSize = bytes;
    }
    void *mapped = nullptr;
    if (vkMapMemory(vkDevice, stagingMemory, 0, bytes, 0, &mapped) != VK_SUCCESS)
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("Could not map swapchain staging memory."));
    for (int y = 0; y < rgba.height(); ++y)
        std::memcpy(static_cast<uchar *>(mapped) + size_t(y) * size_t(sc.width) * 4,
                    rgba.constScanLine(y), size_t(sc.width) * 4);
    vkUnmapMemory(vkDevice, stagingMemory);

    VkCommandBuffer cmd = vkCmd;
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS)
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("Could not begin swapchain copy command buffer."));
    VkImage image = sc.images[imageIndex];
    transitionImage(cmd, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    0, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkBufferImageCopy copy{};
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
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit(vkQueue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(vkQueue);
    XrSwapchainImageReleaseInfo release{};
    release.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
    res = xrReleaseSwapchainImage(sc.handle, &release);
    if (XR_FAILED(res))
        return setError(code, message, QStringLiteral("swapchainFailed"),
                        QStringLiteral("xrReleaseSwapchainImage failed: %1").arg(xrResultName(res)));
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
        readPoseSpace(controllerSpaces[hand][1], predictedDisplayTime,
                      c.aimPos, c.aimRot, aimPosValid, aimOriValid);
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
                m_impl->activeBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
                if (m_impl->caps.passthroughFbLayer)
                    m_impl->createPassthroughFb();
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
            if (ev->flags & (XR_PASSTHROUGH_STATE_CHANGED_REINIT_REQUIRED_BIT_FB |
                             XR_PASSTHROUGH_STATE_CHANGED_NON_RECOVERABLE_ERROR_BIT_FB |
                             XR_PASSTHROUGH_STATE_CHANGED_RECOVERABLE_ERROR_BIT_FB))
            {
                m_impl->destroyPassthroughFb();
                m_impl->caps.passthroughFbLayer = false;
                m_impl->pendingPassthroughEvent = true;
                m_impl->pendingPassthroughEnabled = false;
                m_impl->pendingPassthroughReason = QStringLiteral("sessionStateChanged");
            }
            break;
        }
        case XR_TYPE_EVENT_DATA_VISIBILITY_MASK_CHANGED_KHR:
        case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED:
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
        if (!m_impl->copyImageToSwapchain(0, left, errorCode, errorMessage) ||
            !m_impl->copyImageToSwapchain(1, right, errorCode, errorMessage))
        {
            xrEndFrame(m_impl->session, nullptr);
            return false;
        }
        projected = true;
    }
    m_impl->setPassthroughBlend(passthroughBlend);
    XrCompositionLayerProjection projection{};
    projection.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION;
    std::vector<XrCompositionLayerProjectionView> layerViews;
    const bool alphaBlendLayer = m_impl->alphaBlendSupported && m_impl->passthroughBlend > 0.0001f &&
            !m_impl->passthroughActive;
    if (alphaBlendLayer)
        projection.layerFlags |= XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    if (projected)
    {
        layerViews.resize(2);
        for (int eye = 0; eye < 2; ++eye)
        {
            XrCompositionLayerProjectionView &lv = layerViews[size_t(eye)];
            lv.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
            lv.pose = m_impl->frame.views[size_t(eye)].pose;
            lv.fov = m_impl->frame.views[size_t(eye)].fov;
            lv.subImage.swapchain = m_impl->swapchains[eye].handle;
            lv.subImage.imageRect.offset = { 0, 0 };
            lv.subImage.imageRect.extent = { m_impl->swapchains[eye].width,
                                             m_impl->swapchains[eye].height };
            lv.subImage.imageArrayIndex = 0;
        }
        projection.space = m_impl->playSpace;
        projection.viewCount = 2;
        projection.views = layerViews.data();
    }
    XrCompositionLayerPassthroughFB ptLayer{};
    std::vector<const XrCompositionLayerBaseHeader *> layers;
    if (m_impl->passthroughActive && m_impl->passthroughBlend > 0.0001f)
    {
        ptLayer.type = XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB;
        ptLayer.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        ptLayer.space = m_impl->playSpace;
        ptLayer.layerHandle = m_impl->passthroughLayer;
        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&ptLayer));
    }
    if (projected)
        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&projection));
    XrFrameEndInfo endInfo{};
    endInfo.type = XR_TYPE_FRAME_END_INFO;
    endInfo.displayTime = m_impl->frame.state.predictedDisplayTime;
    endInfo.environmentBlendMode = m_impl->activeBlendMode;
    endInfo.layerCount = uint32_t(layers.size());
    endInfo.layers = layers.empty() ? nullptr : layers.data();
    XrResult res = xrEndFrame(m_impl->session, &endInfo);
    if (XR_FAILED(res) && res != XR_ERROR_SESSION_NOT_RUNNING)
        return setError(errorCode, errorMessage, QStringLiteral("frameFailed"),
                        QStringLiteral("xrEndFrame failed: %1").arg(xrResultName(res)));
    return true;
}

bool XrHostSession::Impl::setPassthroughBlend(float blend)
{
    passthroughBlend = qBound(0.0f, blend, 1.0f);
    // Path A (standard ALPHA_BLEND) is committed first and preferred whenever
    // the runtime advertises it (WiVRn and other standards-based runtimes).
    if (alphaBlendSupported)
    {
        activeBlendMode = passthroughBlend > 0.0001f
                ? XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND
                : XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        return true;
    }
    if (passthroughBlend <= 0.0001f)
    {
        activeBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        if (passthroughActive && pPassthroughPause != nullptr)
            pPassthroughPause(passthrough);
        return true;
    }
    if (caps.passthroughFbLayer && createPassthroughFb())
    {
        activeBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        if (!passthroughEnabled && pPassthroughStart != nullptr)
            pPassthroughStart(passthrough);
        passthroughEnabled = true;
        return true;
    }
    activeBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    return false;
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
