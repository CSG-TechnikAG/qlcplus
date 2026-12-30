/*
  Q Light Controller Plus
  vrpassthrough.cpp
*/

#include <QCoreApplication>

#include "vrpassthrough.h"

namespace preview3d
{
namespace vr
{

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("VrPassthrough", text);
}
}

QString passthroughReasonExplanation(const QString &reasonCode,
                                     const QString &runtimeName)
{
    const QString runtime = runtimeName.isEmpty() ? tr("The active OpenXR runtime")
                                                  : runtimeName;
    if (reasonCode == QStringLiteral("blendMode"))
        return tr("Passthrough is available through the standard OpenXR alpha-blend layer.");
    if (reasonCode == QStringLiteral("fbLayer"))
        return tr("Passthrough is available through the Meta XR_FB_passthrough layer "
                  "(developer mode on Windows/Meta Horizon Link; acceptance pending).");
    if (reasonCode == QStringLiteral("metaDeveloperRequired"))
        return tr("Meta Horizon Link offers passthrough to developer accounts only; see the setup guide.");
    if (reasonCode == QStringLiteral("runtimeUnavailable"))
        return tr("This OpenXR runtime (%1) is not available, so passthrough is disabled.").arg(runtime);
    if (reasonCode == QStringLiteral("vulkanUnavailable"))
        return tr("Vulkan is unavailable, so VR passthrough cannot be used.");
    if (reasonCode == QStringLiteral("sessionNotRunning"))
        return tr("Passthrough cannot be probed until the OpenXR session is running.");
    if (reasonCode == QStringLiteral("sessionStateChanged") ||
        reasonCode == QStringLiteral("lost") || reasonCode == QStringLiteral("reinitRequired"))
        return tr("Passthrough was lost during the session; VR continues opaque. "
                  "The saved slider value is kept for the next session.");
    if (reasonCode == QStringLiteral("runtimeUnsupported"))
        return tr("This OpenXR runtime (%1) does not offer passthrough.").arg(runtime);
    return tr("Passthrough is reset to opaque; VR continues normally.");
}

PassthroughCapability passthroughCapabilityFromProbe(
        bool alphaBlend, bool fbLayer, const QString &reasonCode,
        const QString &runtimeName)
{
    PassthroughCapability cap;
    cap.runtimeName = runtimeName;
    if (alphaBlend)
    {
        cap.provider = PassthroughProvider::AlphaBlend;
        cap.reasonCode = QStringLiteral("blendMode");
    }
    else if (fbLayer)
    {
        cap.provider = PassthroughProvider::FbLayer;
        cap.reasonCode = QStringLiteral("fbLayer");
    }
    else
    {
        cap.provider = PassthroughProvider::None;
        cap.reasonCode = reasonCode.isEmpty() ? QStringLiteral("runtimeUnsupported") : reasonCode;
    }
    return cap;
}

QString PassthroughCapability::explanation() const
{
    return passthroughReasonExplanation(reasonCode, runtimeName);
}

float effectivePassthroughBlend(float storedBlend, bool available)
{
    if (!available)
        return 0.0f;
    return qBound(0.0f, storedBlend, 1.0f);
}

PassthroughComposition passthroughComposition(bool alphaBlend, bool layerRunning, float blend)
{
    PassthroughComposition out;
    if (!(blend > PassthroughMinimum))
        return out;
    out.blendMode = alphaBlend;
    out.passthroughLayer = !alphaBlend && layerRunning;
    out.sceneHasAlpha = out.blendMode || out.passthroughLayer;
    return out;
}

} // namespace vr
} // namespace preview3d
