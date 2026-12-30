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

/** Existing Vulkan objects owned by the VR host (OpenXR presenter). */
struct Preview3DExternalVulkan
{
    void *instance = nullptr;
    void *physicalDevice = nullptr;
    void *device = nullptr;
    void *queue = nullptr;
    unsigned int queueFamily = 0;
    bool accelerationStructure = false;
    bool rayQuery = false;
    bool bufferDeviceAddress = false;
};

/** Image rendered directly by the VR host's OpenXR swapchain. */
struct Preview3DRenderTarget
{
    void *image = nullptr;
    int width = 0;
    int height = 0;
    int format = 0; // VkFormat
};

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
    /** Initialize on an existing Vulkan device instead of creating one. */
    bool initializeWithExternalDevice(const Preview3DExternalVulkan &context,
                                      QString *error = NULL);
    void shutdown();
    bool isInitialized() const;

    bool render(const Preview3DSceneFrame &frame, QImage &image, QString *error = NULL);

    /** Render both VR eyes directly into host-provided images. The overlay
     *  images are premultiplied ARGB32 and composited in the tone map pass. */
    bool renderDirectStereo(const Preview3DSceneFrame &leftFrame,
                            const Preview3DSceneFrame &rightFrame,
                            const QImage &leftOverlay,
                            const QImage &rightOverlay,
                            const Preview3DRenderTarget &leftTarget,
                            const Preview3DRenderTarget &rightTarget,
                            QString *error = NULL);

    double lastGpuTimeMs() const;
    int staticUploadCount() const;
    int shadowRenderCount() const;
    QString diagnostics() const;
    QString tierName() const;
    void setQualityTier(Tier tier);
    Tier qualityTier() const;
    /** True when the initialized device can actually run the ray-query pipeline. */
    bool isRayTracingReady() const;

    /** Crash guard helpers used by the backend factory and tests. */
    static bool isCrashMarkerSet();
    static void setCrashMarker(bool on);
    static bool consumeCrashSkip(QString *reason = nullptr);

private:
    struct Impl;
    Impl *m_impl;
};

#endif // VULKANRENDERER_H
