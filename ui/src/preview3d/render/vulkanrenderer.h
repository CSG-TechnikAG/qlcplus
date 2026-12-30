/*
  Q Light Controller Plus
  vulkanrenderer.h

  Vulkan renderer for the 3D Preview, on the desktop and in VR. What it does in
  a frame:

    scenegeometry   triangles with materials and the lamps out of the frame
    ray structures  of the stage and of the fixtures
    scenepasses     light maps, bounced light, occlusion + reflections, fog, glare
    uipass          panels, hands, controllers and rays (VR)
    tone mapping    into a QImage or into the images of the headset

  Tiers: RT-HW and RT-Reduced trace rays (shadows, occlusion, reflections, light
  maps, bounced light). Raster runs on every card: the same light model, but only
  the room and the stage stop the light.
*/

#ifndef VULKANRENDERER_H
#define VULKANRENDERER_H

#include <QImage>
#include <QString>

struct Preview3DSceneFrame;
struct Preview3DUiLayer;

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

    /** ui is only used by VR when it cannot render into the images of the headset. */
    bool render(const Preview3DSceneFrame &frame, QImage &image, QString *error = NULL,
                const Preview3DUiLayer *ui = nullptr);

    /** Render both VR eyes directly into host-provided images. The scene itself
     *  is drawn with resolutionScale of the frame, the UI always with all pixels. */
    bool renderDirectStereo(const Preview3DSceneFrame &leftFrame,
                            const Preview3DSceneFrame &rightFrame,
                            const Preview3DUiLayer &ui,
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
