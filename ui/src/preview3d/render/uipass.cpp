/*
  Q Light Controller Plus
  uipass.cpp
*/

#include <algorithm>
#include <cstddef>

#include "uipass.h"
#include "scenepasses.h"
#include "preview3duilayer.h"

#include "p3d_ui_mesh_vert.h"
#include "p3d_ui_mesh_frag.h"
#include "p3d_ui_panel_vert.h"
#include "p3d_ui_panel_frag.h"
#include "p3d_ui_hand_vert.h"
#include "p3d_ui_hand_frag.h"

namespace
{

const VkFormat ColorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
const VkImageLayout ShaderRead = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

/** ui_common.glsl: UiData */
struct UiData
{
    struct Hand { float joints[26][4]; float low[4]; float high[4]; float look[4]; } hands[2];
    struct Controller { float a[4]; float b[4]; } controllers[2];
    float target[4];
};

struct PanelPush { float center[4]; float right[4]; float up[4]; };

bool fail(QString *error, const char *what)
{
    if (error) *error = QStringLiteral("Vulkan UI: %1 failed").arg(QString::fromLatin1(what));
    return false;
}

} // namespace

bool UiPass::create(const GpuDevice &gpu, VkFormat depthFormat, VkDescriptorSetLayout sceneLayout, QString *error)
{
    m_gpu = gpu;
    m_depthFormat = depthFormat;
    const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    const VkDescriptorSetLayoutBinding bindings[3] = {
        { 4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, stages, nullptr },
        { 5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, stages, nullptr },
        { 8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages, nullptr }
    };
    VkDescriptorSetLayoutCreateInfo dsl{};
    dsl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl.bindingCount = 3;
    dsl.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(m_gpu.device, &dsl, nullptr, &m_setLayout) != VK_SUCCESS)
        return fail(error, "descriptor layout");
    const VkDescriptorSetLayout layouts[2] = { sceneLayout, m_setLayout };
    const VkPushConstantRange push{ stages, 0, sizeof(PanelPush) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 2;
    pl.pSetLayouts = layouts;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(m_gpu.device, &pl, nullptr, &m_layout) != VK_SUCCESS)
        return fail(error, "pipeline layout");
    const VkDescriptorPoolSize sizes[2] = {
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * (MaxPanels + 1) },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, MaxPanels + 1 }
    };
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = MaxPanels + 1;
    pool.poolSizeCount = 2;
    pool.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(m_gpu.device, &pool, nullptr, &m_pool) != VK_SUCCESS)
        return fail(error, "descriptor pool");
    VkDescriptorSet sets[MaxPanels + 1];
    std::vector<VkDescriptorSetLayout> same(MaxPanels + 1, m_setLayout);
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_pool;
    ai.descriptorSetCount = MaxPanels + 1;
    ai.pSetLayouts = same.data();
    if (vkAllocateDescriptorSets(m_gpu.device, &ai, sets) != VK_SUCCESS)
        return fail(error, "descriptor sets");
    for (int i = 0; i < MaxPanels; ++i)
        m_panels[i].set = sets[i];
    m_meshSet = sets[MaxPanels];

    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(m_gpu.device, &si, nullptr, &m_sampler) != VK_SUCCESS)
        return fail(error, "sampler");
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    if (vkCreateSampler(m_gpu.device, &si, nullptr, &m_depthSampler) != VK_SUCCESS)
        return fail(error, "sampler");
    if (!m_gpu.create(m_data, sizeof(UiData), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true) ||
        !m_gpu.create(m_noPanel, 1, 1, VK_FORMAT_B8G8R8A8_SRGB,
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        return fail(error, "buffers");
    m_gpu.submit([this](VkCommandBuffer cmd)
    {
        GpuDevice::imageLayout(cmd, m_noPanel.image, VK_IMAGE_LAYOUT_UNDEFINED, ShaderRead);
    });

    VkAttachmentDescription a[3]{};
    a[0].format = ColorFormat;
    a[0].samples = ScenePasses::Samples;
    a[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    a[0].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    a[1] = a[0];
    a[1].format = depthFormat;
    a[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    a[2] = a[0];
    a[2].samples = VK_SAMPLE_COUNT_1_BIT;
    a[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a[2].finalLayout = ShaderRead;
    const VkAttachmentReference color{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    const VkAttachmentReference depth{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    const VkAttachmentReference resolve{ 2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &color;
    sub.pDepthStencilAttachment = &depth;
    sub.pResolveAttachments = &resolve;
    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].srcStageMask = deps[0].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    deps[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    deps[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    deps[1] = deps[0];
    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    VkRenderPassCreateInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp.attachmentCount = 3;
    rp.pAttachments = a;
    rp.subpassCount = 1;
    rp.pSubpasses = &sub;
    rp.dependencyCount = 2;
    rp.pDependencies = deps;
    if (vkCreateRenderPass(m_gpu.device, &rp, nullptr, &m_pass) != VK_SUCCESS)
        return fail(error, "render pass");

    const VkShaderModule meshVert = m_gpu.shader(p3d_ui_mesh_vert, sizeof(p3d_ui_mesh_vert));
    const VkShaderModule meshFrag = m_gpu.shader(p3d_ui_mesh_frag, sizeof(p3d_ui_mesh_frag));
    const VkShaderModule panelVert = m_gpu.shader(p3d_ui_panel_vert, sizeof(p3d_ui_panel_vert));
    const VkShaderModule panelFrag = m_gpu.shader(p3d_ui_panel_frag, sizeof(p3d_ui_panel_frag));
    const VkShaderModule handVert = m_gpu.shader(p3d_ui_hand_vert, sizeof(p3d_ui_hand_vert));
    const VkShaderModule handFrag = m_gpu.shader(p3d_ui_hand_frag, sizeof(p3d_ui_hand_frag));
    m_solidPipeline = pipeline(meshVert, meshFrag, true, true, true);
    m_glowPipeline = pipeline(meshVert, meshFrag, true, false, true);
    m_panelPipeline = pipeline(panelVert, panelFrag, false, true, true);
    m_handPipeline = pipeline(handVert, handFrag, false, true, true);
    for (VkShaderModule module : { meshVert, meshFrag, panelVert, panelFrag, handVert, handFrag })
        if (module) vkDestroyShaderModule(m_gpu.device, module, nullptr);
    if (!m_solidPipeline || !m_glowPipeline || !m_panelPipeline || !m_handPipeline)
        return fail(error, "pipelines");
    return true;
}

VkPipeline UiPass::pipeline(VkShaderModule vert, VkShaderModule frag, bool vertices,
                            bool depthWrite, bool depthTest) const
{
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i)
    {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[i].module = i == 0 ? vert : frag;
        stages[i].pName = "main";
    }
    const VkVertexInputBindingDescription binding{ 0, sizeof(Preview3DUiVertex), VK_VERTEX_INPUT_RATE_VERTEX };
    const VkVertexInputAttributeDescription attributes[4] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Preview3DUiVertex, pos) },
        { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Preview3DUiVertex, normal) },
        { 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Preview3DUiVertex, color) },
        { 3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Preview3DUiVertex, kind) }
    };
    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    if (vertices)
    {
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = 4;
        vi.pVertexAttributeDescriptions = attributes;
    }
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = ScenePasses::Samples;
    VkPipelineDepthStencilStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds.depthTestEnable = depthTest;
    ds.depthWriteEnable = depthWrite;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;
    const VkDynamicState dynamic[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dy{};
    dy.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dynamic;
    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &vi;
    info.pInputAssemblyState = &ia;
    info.pViewportState = &vp;
    info.pRasterizationState = &rs;
    info.pMultisampleState = &ms;
    info.pDepthStencilState = &ds;
    info.pColorBlendState = &cb;
    info.pDynamicState = &dy;
    info.layout = m_layout;
    info.renderPass = m_pass;
    VkPipeline out = VK_NULL_HANDLE;
    if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE ||
        vkCreateGraphicsPipelines(m_gpu.device, m_gpu.pipelineCache, 1, &info, nullptr, &out) != VK_SUCCESS)
        return VK_NULL_HANDLE;
    return out;
}

void UiPass::destroy()
{
    if (m_gpu.device == VK_NULL_HANDLE)
        return;
    if (m_framebuffer) vkDestroyFramebuffer(m_gpu.device, m_framebuffer, nullptr);
    m_framebuffer = VK_NULL_HANDLE;
    for (GpuImage *image : { &m_colorMs, &m_depth, &m_color, &m_noPanel })
        m_gpu.destroy(*image);
    for (GpuBuffer *buffer : { &m_data, &m_solid, &m_glow })
        m_gpu.destroy(*buffer);
    for (Panel &panel : m_panels)
    {
        m_gpu.destroy(panel.image);
        m_gpu.destroy(panel.upload);
        panel = Panel();
    }
    for (VkPipeline *p : { &m_solidPipeline, &m_glowPipeline, &m_panelPipeline, &m_handPipeline })
    {
        if (*p) vkDestroyPipeline(m_gpu.device, *p, nullptr);
        *p = VK_NULL_HANDLE;
    }
    if (m_pass) vkDestroyRenderPass(m_gpu.device, m_pass, nullptr);
    if (m_layout) vkDestroyPipelineLayout(m_gpu.device, m_layout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(m_gpu.device, m_pool, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(m_gpu.device, m_setLayout, nullptr);
    if (m_sampler) vkDestroySampler(m_gpu.device, m_sampler, nullptr);
    if (m_depthSampler) vkDestroySampler(m_gpu.device, m_depthSampler, nullptr);
    m_pass = VK_NULL_HANDLE;
    m_layout = VK_NULL_HANDLE;
    m_pool = VK_NULL_HANDLE;
    m_setLayout = VK_NULL_HANDLE;
    m_sampler = m_depthSampler = VK_NULL_HANDLE;
    m_width = m_height = 0;
    m_gpu = GpuDevice();
}

bool UiPass::resize(int width, int height, QString *error)
{
    if (width == m_width && height == m_height && m_framebuffer != VK_NULL_HANDLE)
        return true;
    if (m_framebuffer) vkDestroyFramebuffer(m_gpu.device, m_framebuffer, nullptr);
    m_framebuffer = VK_NULL_HANDLE;
    const uint32_t w = uint32_t(width), h = uint32_t(height);
    if (!m_gpu.create(m_colorMs, w, h, ColorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 1, 0, ScenePasses::Samples) ||
        !m_gpu.create(m_depth, w, h, m_depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 1, 0,
                      ScenePasses::Samples, VK_IMAGE_ASPECT_DEPTH_BIT) ||
        !m_gpu.create(m_color, w, h, ColorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT))
        return fail(error, "render target");
    const VkImageView views[3] = { m_colorMs.view, m_depth.view, m_color.view };
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = m_pass;
    fb.attachmentCount = 3;
    fb.pAttachments = views;
    fb.width = w;
    fb.height = h;
    fb.layers = 1;
    if (vkCreateFramebuffer(m_gpu.device, &fb, nullptr, &m_framebuffer) != VK_SUCCESS)
        return fail(error, "framebuffer");
    m_width = width;
    m_height = height;
    return true;
}

bool UiPass::prepare(const Preview3DUiLayer &layer, VkImageView sceneDepth, QString *error)
{
    UiData data{};
    for (int i = 0; i < 2; ++i)
    {
        const Preview3DUiHand &hand = layer.hands[i];
        QVector3D low(1e6f, 1e6f, 1e6f), high(-1e6f, -1e6f, -1e6f);
        for (int j = 0; j < 26; ++j)
        {
            const QVector4D &joint = hand.joints[j];
            for (int k = 0; k < 4; ++k)
                data.hands[i].joints[j][k] = joint[k];
            const float r = joint.w() * 1.3f + 0.012f + (j == 1 ? 0.10f : 0.0f);   // with the forearm
            for (int k = 0; k < 3; ++k)
            {
                low[k] = qMin(low[k], joint[k] - r);
                high[k] = qMax(high[k], joint[k] + r);
            }
        }
        for (int k = 0; k < 3; ++k)
        {
            data.hands[i].low[k] = low[k];
            data.hands[i].high[k] = high[k];
        }
        data.hands[i].low[3] = hand.pinch;
        data.hands[i].high[3] = hand.grab;
        data.hands[i].look[0] = hand.opacity;
        data.hands[i].look[1] = hand.left ? 1.0f : 0.0f;
        const Preview3DUiController &c = layer.controllers[i];
        data.controllers[i].a[0] = c.trigger;
        data.controllers[i].a[1] = c.squeeze;
        data.controllers[i].a[2] = c.primary ? 1.0f : 0.0f;
        data.controllers[i].a[3] = c.secondary ? 1.0f : 0.0f;
        data.controllers[i].b[0] = c.menu ? 1.0f : 0.0f;
    }
    data.target[0] = float(m_width);
    data.target[1] = float(m_height);
    data.target[2] = 1.0f / float(qMax(1, m_width));
    data.target[3] = 1.0f / float(qMax(1, m_height));
    memcpy(m_data.mapped, &data, sizeof(data));

    auto upload = [this](GpuBuffer &buffer, const std::vector<Preview3DUiVertex> &verts)
    {
        const size_t bytes = verts.size() * sizeof(Preview3DUiVertex);
        if (bytes == 0)
            return true;
        if (!m_gpu.reserve(buffer, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true))
            return false;
        memcpy(buffer.mapped, verts.data(), bytes);
        return true;
    };
    if (!upload(m_solid, layer.solid) || !upload(m_glow, layer.glow))
        return fail(error, "vertex upload");

    auto writeSet = [this, sceneDepth](VkDescriptorSet set, VkImageView picture)
    {
        const VkDescriptorImageInfo depth{ m_depthSampler, sceneDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
        const VkDescriptorImageInfo image{ m_sampler, picture, ShaderRead };
        const VkDescriptorBufferInfo buffer{ m_data.buffer, 0, VK_WHOLE_SIZE };
        VkWriteDescriptorSet w[3]{};
        for (int i = 0; i < 3; ++i)
        {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = set;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        }
        w[0].dstBinding = 4;
        w[0].pImageInfo = &depth;
        w[1].dstBinding = 5;
        w[1].pImageInfo = &image;
        w[2].dstBinding = 8;
        w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[2].pBufferInfo = &buffer;
        vkUpdateDescriptorSets(m_gpu.device, 3, w, 0, nullptr);
    };
    writeSet(m_meshSet, m_noPanel.view);
    const int count = qMin(int(layer.panels.size()), int(MaxPanels));
    for (int i = 0; i < count; ++i)
    {
        Panel &panel = m_panels[qBound(0, layer.panels.at(i).id, MaxPanels - 1)];
        QImage picture = layer.panels.at(i).image;
        if (picture.isNull())
        {
            writeSet(panel.set, m_noPanel.view);
            continue;
        }
        const qint64 key = picture.cacheKey();
        if (key != panel.key || panel.image.image == VK_NULL_HANDLE)
        {
            if (picture.format() != QImage::Format_ARGB32_Premultiplied)
                picture = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            const uint32_t w = uint32_t(picture.width()), h = uint32_t(picture.height());
            if (panel.image.extent.width != w || panel.image.extent.height != h)
            {
                if (!m_gpu.create(panel.image, w, h, VK_FORMAT_B8G8R8A8_SRGB,
                                  VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT) ||
                    !m_gpu.create(panel.upload, VkDeviceSize(w) * h * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true))
                    return fail(error, "panel texture");
            }
            for (uint32_t y = 0; y < h; ++y)
                memcpy(static_cast<char *>(panel.upload.mapped) + size_t(y) * w * 4,
                       picture.constScanLine(int(y)), size_t(w) * 4);
            panel.key = key;
            panel.dirty = true;
        }
        writeSet(panel.set, panel.image.view);
    }
    return true;
}

void UiPass::record(VkCommandBuffer cmd, const Preview3DUiLayer &layer, VkDescriptorSet sceneSet)
{
    const int count = qMin(int(layer.panels.size()), int(MaxPanels));
    for (Panel &panel : m_panels)
    {
        if (!panel.dirty)
            continue;
        panel.dirty = false;
        GpuDevice::imageLayout(cmd, panel.image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = panel.image.extent;
        vkCmdCopyBufferToImage(cmd, panel.upload.buffer, panel.image.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        GpuDevice::imageLayout(cmd, panel.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, ShaderRead);
    }

    VkClearValue clear[3]{};
    clear[1].depthStencil.depth = 1.0f;
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = m_pass;
    info.framebuffer = m_framebuffer;
    info.renderArea = { { 0, 0 }, { uint32_t(m_width), uint32_t(m_height) } };
    info.clearValueCount = 3;
    info.pClearValues = clear;
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{ 0, 0, float(m_width), float(m_height), 0, 1 };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &info.renderArea);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 0, 1, &sceneSet, 0, nullptr);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 1, 1, &m_meshSet, 0, nullptr);
    const VkDeviceSize offset = 0;
    if (!layer.solid.empty())
    {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_solidPipeline);
        vkCmdBindVertexBuffers(cmd, 0, 1, &m_solid.buffer, &offset);
        vkCmdDraw(cmd, uint32_t(layer.solid.size()), 1, 0, 0);
    }
    for (int i = 0; i < 2; ++i)
    {
        if (!layer.hands[i].visible)
            continue;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_handPipeline);
        vkCmdDraw(cmd, 36, 1, 0, uint32_t(i));
    }
    // the caller sorts the panels from far to near
    if (count > 0)
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_panelPipeline);
    for (int i = 0; i < count; ++i)
    {
        const Preview3DUiPanel &panel = layer.panels.at(i);
        PanelPush push{};
        for (int k = 0; k < 3; ++k)
        {
            push.center[k] = panel.center[k];
            push.right[k] = panel.right[k];
            push.up[k] = panel.up[k];
        }
        push.center[3] = panel.opacity;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 1, 1, &m_panels[qBound(0, panel.id, MaxPanels - 1)].set, 0, nullptr);
        vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(push), &push);
        vkCmdDraw(cmd, 6, 1, 0, 0);
    }
    if (!layer.glow.empty())
    {
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 1, 1, &m_meshSet, 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_glowPipeline);
        vkCmdBindVertexBuffers(cmd, 0, 1, &m_glow.buffer, &offset);
        vkCmdDraw(cmd, uint32_t(layer.glow.size()), 1, 0, 0);
    }
    vkCmdEndRenderPass(cmd);
}
