/*
  Q Light Controller Plus
  uipass.h

  Draws the VR panels, hands, controllers and rays (Preview3DUiLayer) into a
  picture of their own, which the tone mapping pass puts on top of the scene.
*/

#ifndef UIPASS_H
#define UIPASS_H

#include <QString>
#include <vector>

#include "gpudevice.h"

struct Preview3DUiLayer;
class ScenePasses;

class UiPass
{
public:
    bool create(const GpuDevice &gpu, VkFormat depthFormat, VkDescriptorSetLayout sceneLayout, QString *error);
    void destroy();
    bool resize(int width, int height, QString *error);

    /** Uploads what changed. sceneDepth decides what the scene hides. */
    bool prepare(const Preview3DUiLayer &layer, VkImageView sceneDepth, QString *error);
    /** Leaves an empty picture when there is nothing to show. */
    void record(VkCommandBuffer cmd, const Preview3DUiLayer &layer, VkDescriptorSet sceneSet);
    VkImageView view() const { return m_color.view; }

private:
    static const int MaxPanels = 12;

    struct Panel
    {
        GpuImage image;
        GpuBuffer upload;
        qint64 key = 0;
        bool dirty = false;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    VkPipeline pipeline(VkShaderModule vert, VkShaderModule frag, bool vertices, bool depthWrite, bool depthTest) const;

    GpuDevice m_gpu;
    VkFormat m_depthFormat = VK_FORMAT_UNDEFINED;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
    VkSampler m_depthSampler = VK_NULL_HANDLE;
    VkRenderPass m_pass = VK_NULL_HANDLE;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE;
    VkPipeline m_solidPipeline = VK_NULL_HANDLE;
    VkPipeline m_glowPipeline = VK_NULL_HANDLE;
    VkPipeline m_panelPipeline = VK_NULL_HANDLE;
    VkPipeline m_handPipeline = VK_NULL_HANDLE;
    GpuImage m_colorMs, m_depth, m_color;
    GpuBuffer m_data, m_solid, m_glow;
    GpuImage m_noPanel;
    VkDescriptorSet m_meshSet = VK_NULL_HANDLE;
    Panel m_panels[MaxPanels];
    int m_width = 0;
    int m_height = 0;
};

#endif // UIPASS_H
