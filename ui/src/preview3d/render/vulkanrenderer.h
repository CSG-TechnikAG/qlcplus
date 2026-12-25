/*
  Q Light Controller Plus
  vulkanrenderer.h

  Offscreen Vulkan renderer for the 3D Preview: PBR lighting, cached/instanced
  geometry, volumetric beams, HDR/tone mapping and hybrid ray-query tiers.
*/

#ifndef VULKANRENDERER_H
#define VULKANRENDERER_H

#include <QImage>
#include <QString>

struct Preview3DSceneFrame;

class Preview3DVulkanRenderer
{
public:
    enum class Tier
    {
        Raster = 0,
        RtReduced,
        RtHw,
        Auto
    };

    Preview3DVulkanRenderer();
    ~Preview3DVulkanRenderer();

    /** True when a usable Vulkan device is present. Does not initialize. */
    static bool isSupported();

    bool initialize(QString *error = NULL);
    void shutdown();
    bool isInitialized() const;

    bool render(const Preview3DSceneFrame &frame, QImage &image, QString *error = NULL);

    double lastGpuTimeMs() const;
    int staticUploadCount() const;
    int shadowRenderCount() const;
    QString diagnostics() const;
    QString tierName() const;
    void setQualityTier(Tier tier);
    Tier qualityTier() const;

    /** Crash guard helpers used by the backend factory and tests. */
    static bool isCrashMarkerSet();
    static void setCrashMarker(bool on);
    static bool consumeCrashSkip(QString *reason = nullptr);

private:
    struct Impl;
    Impl *m_impl;
};

#endif // VULKANRENDERER_H
