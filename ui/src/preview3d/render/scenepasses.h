/*
  Q Light Controller Plus
  scenepasses.h

  The light of the 3D Preview (desktop and VR). It owns what all scene shaders
  share and runs the compute passes:

    once per frame    fog density, light maps, bounced light
    for each eye      occlusion + reflections, fog, glare

  The light maps, the bounced light and the fog density do not depend on the
  view, so the second eye gets them for free.
*/

#ifndef SCENEPASSES_H
#define SCENEPASSES_H

#include <QHash>
#include <QMatrix4x4>
#include <QString>
#include <vector>

#include "gpudevice.h"

struct Preview3DSceneFrame;

/** One lamp as the shaders see it (scene_common.glsl: Light). */
struct SceneLight
{
    float origin[4];
    float direction[4];
    float color[4];
    float cone[4];
    float right[4];
    float second[4];
};

struct SceneScreenRect
{
    float topLeft[4];
    float right[4];
    float down[4];
    float normal[4];
};

/** scene_common.glsl: FrameUniforms */
struct SceneUniforms
{
    float viewProj[16];
    float invViewProj[16];
    float prevViewProj[16];
    float cameraPos[4];
    float look[4];
    float counts[4];
    float roomMin[4];
    float roomMax[4];
    float stage[4];
    float fog[4];
    float viewport[4];
    float quality[4];
    float background[4];
    SceneScreenRect screens[8];
};

/** Objects of the renderer that the shaders read. */
struct SceneInputs
{
    VkBuffer staticVertices = VK_NULL_HANDLE;
    VkBuffer fixtureVertices = VK_NULL_HANDLE;
    VkAccelerationStructureKHR tlas = VK_NULL_HANDLE;
    VkSampler textureSampler = VK_NULL_HANDLE;
    VkImageView textures[8] = {};
    VkImageView screenPicture = VK_NULL_HANDLE;
    VkSampler screenSampler = VK_NULL_HANDLE;
};

class ScenePasses
{
public:
    static const int MaxLights = 128;
    static const int MaxScreens = 8;
    static const VkSampleCountFlagBits Samples = VK_SAMPLE_COUNT_4_BIT;

    bool create(const GpuDevice &gpu, VkFormat depthFormat, QString *error);
    void destroy();

    bool resize(int width, int height, QString *error);
    int width() const { return m_width; }
    int height() const { return m_height; }

    VkDescriptorSetLayout sceneLayout() const { return m_sceneLayout; }
    VkDescriptorSet sceneSet(int slot) const { return m_sceneSet[slot]; }
    VkPipelineLayout pipelineLayout() const { return m_pipelineLayout; }
    VkRenderPass surfacePass() const { return m_surfacePass; }
    VkRenderPass scenePass() const { return m_scenePass; }
    VkImageView depthView() const { return m_depth.view; }
    VkImageView sceneView() const { return m_scene.view; }
    VkImageView bloomView() const { return m_bloomUp[0].view; }
    VkSampler linearSampler() const { return m_linear; }

    /** Layer of a gobo in the shaders, -1 for an open one. */
    int goboLayer(const QString &path);
    void setLights(const std::vector<SceneLight> &lights);
    /** Smoke puffs into the density grid. */
    void setSmoke(const Preview3DSceneFrame &frame);
    /** Uniforms of an eye. Fills in the matrices of its last frame. */
    void setView(int slot, SceneUniforms uniforms, const QMatrix4x4 &viewProj);
    void setInputs(const SceneInputs &inputs);

    void recordShared(VkCommandBuffer cmd, bool rayTracing, int screens);
    void beginSurfacePass(VkCommandBuffer cmd, int slot) const;
    void recordTracedLight(VkCommandBuffer cmd, int slot, bool rayTracing);
    void beginScenePass(VkCommandBuffer cmd, int slot, const float clear[4]) const;
    void recordFog(VkCommandBuffer cmd, int slot);

    /** The next frame does not belong to the one before (another view, tests). */
    void forgetHistory();

private:
    enum Pass { LightGrid, LightMap, Bounce, Probes, TracedLight, TracedFilter, Fog, FogFilter, Composite, Bloom, PassCount };

    struct PassImages
    {
        VkImageView storage[4] = {};
        VkImageView sampled[4] = {};
        VkImageLayout layout[4] = {};
    };

    bool createLayouts(QString *error);
    bool createPipelines(QString *error);
    bool createVolumes(QString *error);
    bool createRenderPasses(VkFormat depthFormat);
    void destroyTargets();
    void writePassSet(VkDescriptorSet set, const PassImages &images) const;
    void bindScene(VkCommandBuffer cmd, VkPipelineBindPoint point, int slot) const;
    void dispatch(VkCommandBuffer cmd, Pass pass, bool rayTracing, VkDescriptorSet set,
                  uint32_t x, uint32_t y, uint32_t z, int push = 0) const;
    void beginPass(VkCommandBuffer cmd, VkRenderPass pass, VkFramebuffer framebuffer,
                   const VkClearValue *clear, uint32_t count) const;

    GpuDevice m_gpu;
    VkFormat m_depthFormat = VK_FORMAT_UNDEFINED;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_sceneLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_passLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_pipelines[PassCount][2] = {};
    VkRenderPass m_surfacePass = VK_NULL_HANDLE;
    VkRenderPass m_scenePass = VK_NULL_HANDLE;
    VkSampler m_linear = VK_NULL_HANDLE;
    VkSampler m_nearest = VK_NULL_HANDLE;
    VkSampler m_repeat = VK_NULL_HANDLE;

    VkDescriptorSet m_sceneSet[2] = {};
    VkDescriptorSet m_sharedSet[3] = {};          // light maps, bounce, probes
    VkDescriptorSet m_tracedSet[2] = {};
    VkDescriptorSet m_tracedFilterSet[2][2] = {}; // eye, which history is the new one
    VkDescriptorSet m_fogSet[2] = {};
    VkDescriptorSet m_fogFilterSet[2][2] = {};
    VkDescriptorSet m_compositeSet[2][2] = {};
    VkDescriptorSet m_bloomSet[9] = {};

    GpuBuffer m_uniforms[2];
    GpuBuffer m_lights;
    GpuBuffer m_patches;
    GpuBuffer m_lightGrid;              // lamps per cell of the room
    int m_lightCount = 0;

    GpuImage m_lightMaps;
    GpuImage m_gobos;
    GpuImage m_density;
    GpuImage m_noise;
    GpuImage m_probes[3];
    GpuBuffer m_densityUpload;
    std::vector<float> m_densityGrid;
    quint64 m_densityKey = 0;
    bool m_densityDirty = true;
    bool m_volumesReady = false;
    QHash<QString, int> m_goboLayers;
    int m_nextGobo = 0;

    int m_width = 0;
    int m_height = 0;
    GpuImage m_normal, m_depth, m_colorMs, m_color;
    GpuImage m_tracedRaw, m_tracedGuide, m_traced[2][2];
    GpuImage m_fogRaw, m_fogGuide, m_fog[2][2];
    GpuImage m_scene;
    GpuImage m_bloom[5], m_bloomUp[4];
    VkFramebuffer m_surfaceFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer m_sceneFramebuffer = VK_NULL_HANDLE;
    bool m_targetsReady = false;

    int m_current[2] = { 0, 0 };        // history image an eye writes to in this frame
    bool m_history[2] = { false, false };
    QMatrix4x4 m_lastViewProj[2];
};

#endif // SCENEPASSES_H
