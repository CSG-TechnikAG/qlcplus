/*
  Q Light Controller Plus
  qlcplus-vr-probe

  OpenXR runtime capability probe. Writes a JSON report to stdout and never
  requires a headset: missing runtime/headset is reported as a structured
  error so setup checks and CI can parse it.
*/

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

#include <openxr/openxr.h>

#include <cstring>
#include <vector>

namespace
{

QString xrResultString(XrResult result)
{
    switch (result)
    {
    case XR_SUCCESS: return QStringLiteral("XR_SUCCESS");
    case XR_ERROR_RUNTIME_FAILURE: return QStringLiteral("XR_ERROR_RUNTIME_FAILURE");
    case XR_ERROR_RUNTIME_UNAVAILABLE: return QStringLiteral("XR_ERROR_RUNTIME_UNAVAILABLE");
    case XR_ERROR_API_VERSION_UNSUPPORTED: return QStringLiteral("XR_ERROR_API_VERSION_UNSUPPORTED");
    case XR_ERROR_INITIALIZATION_FAILED: return QStringLiteral("XR_ERROR_INITIALIZATION_FAILED");
    case XR_ERROR_EXTENSION_NOT_PRESENT: return QStringLiteral("XR_ERROR_EXTENSION_NOT_PRESENT");
    case XR_ERROR_FORM_FACTOR_UNAVAILABLE: return QStringLiteral("XR_ERROR_FORM_FACTOR_UNAVAILABLE");
    case XR_ERROR_FORM_FACTOR_UNSUPPORTED: return QStringLiteral("XR_ERROR_FORM_FACTOR_UNSUPPORTED");
    default: return QStringLiteral("XR result %1").arg(int(result));
    }
}

QJsonObject makeError(const QString &code, const QString &message)
{
    QJsonObject obj;
    obj["ok"] = false;
    obj["errorCode"] = code;
    obj["error"] = message;
    return obj;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);

    QJsonObject report;
    report["ok"] = false;
    report["probeVersion"] = 1;
    report["platform"] = QSysInfo::prettyProductName();

    // Load the OpenXR runtime through the loader's exported entry point.
    PFN_xrGetInstanceProcAddr getProc = nullptr;
    getProc = &xrGetInstanceProcAddr;
    XrResult result = XR_SUCCESS;

    PFN_xrEnumerateInstanceExtensionProperties enumerateExtensions = nullptr;
    getProc(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties",
            reinterpret_cast<PFN_xrVoidFunction *>(&enumerateExtensions));

    QJsonArray extensionArray;
    if (enumerateExtensions != nullptr)
    {
        uint32_t count = 0;
        if (XR_SUCCEEDED(enumerateExtensions(nullptr, 0, &count, nullptr)) && count > 0)
        {
            std::vector<XrExtensionProperties> props(count);
            for (uint32_t i = 0; i < count; ++i)
                props[i].type = XR_TYPE_EXTENSION_PROPERTIES;
            if (XR_SUCCEEDED(enumerateExtensions(nullptr, count, &count, props.data())))
            {
                for (uint32_t i = 0; i < count; ++i)
                {
                    QJsonObject ext;
                    ext["name"] = QString::fromUtf8(props[i].extensionName);
                    ext["version"] = int(props[i].extensionVersion);
                    extensionArray.append(ext);
                }
            }
        }
    }
    report["extensions"] = extensionArray;

    const XrVersion apiCandidates[] = {
        XR_MAKE_VERSION(1, 1, 0),
        XR_MAKE_VERSION(1, 0, 0)
    };
    XrInstance instance = XR_NULL_HANDLE;
    XrVersion activeVersion = 0;
    for (XrVersion apiVersion : apiCandidates)
    {
        XrApplicationInfo appInfo{};
        strncpy(appInfo.applicationName, "QLC+ VR Probe",
                sizeof(appInfo.applicationName) - 1);
        appInfo.applicationVersion = 1;
        strncpy(appInfo.engineName, "QLC+",
                sizeof(appInfo.engineName) - 1);
        appInfo.engineVersion = 420;
        appInfo.apiVersion = apiVersion;

        XrInstanceCreateInfo createInfo{};
        createInfo.type = XR_TYPE_INSTANCE_CREATE_INFO;
        createInfo.applicationInfo = appInfo;
        createInfo.enabledExtensionCount = 0;
        createInfo.enabledExtensionNames = nullptr;
        result = xrCreateInstance(&createInfo, &instance);
        if (XR_SUCCEEDED(result))
        {
            activeVersion = apiVersion;
            break;
        }
        if (result != XR_ERROR_API_VERSION_UNSUPPORTED &&
            result != XR_ERROR_INITIALIZATION_FAILED)
            break;
    }
    if (instance == XR_NULL_HANDLE)
    {
        QJsonObject err = makeError(xrResultString(result),
                QStringLiteral("No active OpenXR runtime or a headset is not connected. "
                               "On Linux with WiVRn, connect the headset/start the runtime first."));
        err["extensions"] = extensionArray;
        out << QJsonDocument(err).toJson(QJsonDocument::Indented);
        return 0;
    }
    report["activeApiVersion"] = QStringLiteral("%1.%2.%3")
            .arg(XR_VERSION_MAJOR(activeVersion))
            .arg(XR_VERSION_MINOR(activeVersion))
            .arg(XR_VERSION_PATCH(activeVersion));

    XrInstanceProperties instanceProps{};
    instanceProps.type = XR_TYPE_INSTANCE_PROPERTIES;
    result = xrGetInstanceProperties(instance, &instanceProps);
    if (XR_SUCCEEDED(result))
    {
        report["runtimeName"] = QString::fromUtf8(instanceProps.runtimeName);
        report["runtimeVersion"] = QStringLiteral("%1.%2.%3")
                .arg(XR_VERSION_MAJOR(instanceProps.runtimeVersion))
                .arg(XR_VERSION_MINOR(instanceProps.runtimeVersion))
                .arg(XR_VERSION_PATCH(instanceProps.runtimeVersion));
    }

    PFN_xrGetSystem getSystem = nullptr;
    getProc(instance, "xrGetSystem",
            reinterpret_cast<PFN_xrVoidFunction *>(&getSystem));
    XrSystemId systemId = XR_NULL_SYSTEM_ID;
    if (getSystem != nullptr)
    {
        XrSystemGetInfo systemInfo{};
        systemInfo.type = XR_TYPE_SYSTEM_GET_INFO;
        systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        result = getSystem(instance, &systemInfo, &systemId);
        if (XR_SUCCEEDED(result))
        {
            report["headsetDetected"] = true;
            PFN_xrGetSystemProperties getProps = nullptr;
            getProc(instance, "xrGetSystemProperties",
                    reinterpret_cast<PFN_xrVoidFunction *>(&getProps));
            if (getProps != nullptr)
            {
                XrSystemProperties props{};
                props.type = XR_TYPE_SYSTEM_PROPERTIES;
                if (XR_SUCCEEDED(getProps(instance, systemId, &props)))
                {
                    report["systemName"] = QString::fromUtf8(props.systemName);
                    report["vendorId"] = int(props.vendorId);
                    report["maxSwapchainWidth"] = int(props.graphicsProperties.maxSwapchainImageWidth);
                    report["maxSwapchainHeight"] = int(props.graphicsProperties.maxSwapchainImageHeight);
                    report["maxLayerCount"] = int(props.graphicsProperties.maxLayerCount);
                    report["orientationTracking"] = bool(props.trackingProperties.orientationTracking);
                    report["positionTracking"] = bool(props.trackingProperties.positionTracking);
                }
            }

            // Enumerate available environment blend modes is only possible with
            // an active session. Record the extension-level passthrough signals
            // here; the host performs the session-backed probe at startup.
            bool hasFbPassthrough = false;
            bool hasHandTracking = false;
            for (const QJsonValue &value : extensionArray)
            {
                const QString name = value.toObject().value("name").toString();
                if (name == "XR_FB_passthrough")
                    hasFbPassthrough = true;
                else if (name == "XR_EXT_hand_tracking")
                    hasHandTracking = true;
            }
            report["passthroughExtensions"] = QJsonObject{
                { "XR_FB_passthrough", hasFbPassthrough }
            };
            report["handTracking"] = hasHandTracking;
        }
        else
        {
            report["headsetDetected"] = false;
            report["systemError"] = xrResultString(result);
        }
    }
    report["ok"] = true;
    xrDestroyInstance(instance);
    out << QJsonDocument(report).toJson(QJsonDocument::Indented);
    return 0;
}
