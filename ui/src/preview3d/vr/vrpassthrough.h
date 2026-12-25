/*
  Q Light Controller Plus
  vrpassthrough.h

  Passthrough capability probing result and user-facing explanation mapping.
  Paths: standard OpenXR ALPHA_BLEND first, then Meta XR_FB_passthrough when the
  runtime advertises it and developer mode is active.
*/

#ifndef VRPASSTHROUGH_H
#define VRPASSTHROUGH_H

#include <QString>

namespace preview3d
{
namespace vr
{

enum class PassthroughProvider
{
    None = 0,
    AlphaBlend,
    FbLayer
};

struct PassthroughCapability
{
    PassthroughProvider provider = PassthroughProvider::None;
    QString reasonCode;
    QString runtimeName;

    bool available() const { return provider != PassthroughProvider::None; }
    QString explanation() const;
};

PassthroughCapability passthroughCapabilityFromProbe(
        bool alphaBlend, bool fbLayer, const QString &reasonCode,
        const QString &runtimeName);
QString passthroughReasonExplanation(const QString &reasonCode,
                                    const QString &runtimeName);
float effectivePassthroughBlend(float storedBlend, bool available);

} // namespace vr
} // namespace preview3d

#endif // VRPASSTHROUGH_H
