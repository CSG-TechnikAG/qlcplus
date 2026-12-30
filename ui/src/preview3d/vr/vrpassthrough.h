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

/** Below this the slider counts as "off". */
constexpr float PassthroughMinimum = 0.001f;

/** What a frame hands over to the headset. */
struct PassthroughComposition
{
    bool blendMode = false;         //!< the headset mixes our picture with the room (ALPHA_BLEND)
    bool passthroughLayer = false;  //!< the room is a layer of its own behind our picture (Meta)
    bool sceneHasAlpha = false;     //!< the headset has to use the alpha of our picture
};

/** Exactly one way is used, and with both the headset has to look at our alpha. */
PassthroughComposition passthroughComposition(bool alphaBlend, bool layerRunning, float blend);

} // namespace vr
} // namespace preview3d

#endif // VRPASSTHROUGH_H
