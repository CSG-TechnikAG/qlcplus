/*
  Q Light Controller Plus
  scenepasses.cpp
*/

#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <QtMath>
#include <thread>

#include "scenepasses.h"
#include "preview3dsceneframe.h"

#include "p3d_lightgrid_comp.h"
#include "p3d_lightmap_comp.h"
#include "p3d_lightmap_rt_comp.h"
#include "p3d_bounce_comp.h"
#include "p3d_bounce_rt_comp.h"
#include "p3d_probes_comp.h"
#include "p3d_probes_rt_comp.h"
#include "p3d_rtfx_rt_comp.h"
#include "p3d_rtfx_filter_comp.h"
#include "p3d_volume_comp.h"
#include "p3d_volume_filter_comp.h"
#include "p3d_composite_comp.h"
#include "p3d_bloom_comp.h"

namespace
{

const uint32_t LightMapSize = 128;      // scene_common.glsl: LIGHT_MAP_SIZE
const uint32_t GoboSize = 128;
const uint32_t GoboLayers = 48;
const int DensityX = 80, DensityY = 80, DensityZ = 40;
const float DensityMax = 4.0f;
const int NoiseSize = 64;
const uint32_t GridX = 32, GridY = 32, GridZ = 16;     // scene_common.glsl: LIGHT_GRID
const uint32_t ProbesX = 20, ProbesY = 20, ProbesZ = 10;
const int PatchesPerLight = 8;          // bounce.comp: PER_LIGHT
const int PatchesPerScreen = 4;
const int PatchBytes = 48;

const VkFormat HdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
const VkImageLayout General = VK_IMAGE_LAYOUT_GENERAL;
const VkImageLayout DepthRead = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

bool fail(QString *error, const char *what)
{
    if (error) *error = QStringLiteral("Vulkan: %1 failed").arg(QString::fromLatin1(what));
    return false;
}

// --- tileable noise for the fog ------------------------------------------

inline quint32 cellHash(int x, int y, int z, quint32 seed)
{
    quint32 h = quint32(x) * 374761393u + quint32(y) * 668265263u + quint32(z) * 2147483647u + seed * 974711u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline int wrap(int v, int period) { return ((v % period) + period) % period; }

float gradientNoise(float x, float y, float z, int period, quint32 seed)
{
    const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    auto fade = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    auto corner = [&](int dx, int dy, int dz)
    {
        const quint32 h = cellHash(wrap(ix + dx, period), wrap(iy + dy, period), wrap(iz + dz, period), seed);
        const float gx = float(h & 1023u) / 511.5f - 1.0f;
        const float gy = float((h >> 10) & 1023u) / 511.5f - 1.0f;
        const float gz = float((h >> 20) & 1023u) / 511.5f - 1.0f;
        return gx * (fx - dx) + gy * (fy - dy) + gz * (fz - dz);
    };
    auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    const float u = fade(fx), v = fade(fy), w = fade(fz);
    return mix(mix(mix(corner(0, 0, 0), corner(1, 0, 0), u), mix(corner(0, 1, 0), corner(1, 1, 0), u), v),
               mix(mix(corner(0, 0, 1), corner(1, 0, 1), u), mix(corner(0, 1, 1), corner(1, 1, 1), u), v), w);
}

/** 1 in the middle of a cell, 0 far away: round, billowing shapes. */
float cellNoise(float x, float y, float z, int period, quint32 seed)
{
    const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    float best = 9.0f;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const quint32 h = cellHash(wrap(ix + dx, period), wrap(iy + dy, period), wrap(iz + dz, period), seed);
                const float px = ix + dx + float(h & 1023u) / 1023.0f - x;
                const float py = iy + dy + float((h >> 10) & 1023u) / 1023.0f - y;
                const float pz = iz + dz + float((h >> 20) & 1023u) / 1023.0f - z;
                best = qMin(best, px * px + py * py + pz * pz);
            }
    return qBound(0.0f, 1.0f - std::sqrt(best), 1.0f);
}

const std::vector<uchar> &fogNoise()
{
    // the same for every renderer, so it is made only once
    static const std::vector<uchar> data = []()
    {
        std::vector<uchar> out(size_t(NoiseSize) * NoiseSize * NoiseSize * 4);
        auto slices = [&out](int first, int last)
        {
            auto soft = [](float x, float y, float z, int cells, int octaves, quint32 seed)
            {
                float sum = 0.0f, size = 1.0f, total = 0.0f;
                for (int o = 0; o < octaves; ++o)
                {
                    const float s = float(cells << o);
                    sum += gradientNoise(x * s, y * s, z * s, cells << o, seed + quint32(o) * 17u) * size;
                    total += size;
                    size *= 0.5f;
                }
                return qBound(0.0f, 0.5f + sum / total * 0.95f, 1.0f);
            };
            for (int z = first; z < last; ++z)
                for (int y = 0; y < NoiseSize; ++y)
                    for (int x = 0; x < NoiseSize; ++x)
                    {
                        const float u = (x + 0.5f) / NoiseSize, v = (y + 0.5f) / NoiseSize, w = (z + 0.5f) / NoiseSize;
                        const float billow = cellNoise(u * 6, v * 6, w * 6, 6, 5) * 0.65f +
                                             cellNoise(u * 12, v * 12, w * 12, 12, 6) * 0.35f;
                        const float fine = cellNoise(u * 10, v * 10, w * 10, 10, 7) * 0.6f +
                                           cellNoise(u * 20, v * 20, w * 20, 20, 8) * 0.4f;
                        const float banks = soft(u, v, w, 4, 3, 1);
                        const float wisps = qBound(0.0f, soft(u, v, w, 5, 3, 2) * 0.55f + billow * 0.75f - 0.05f, 1.0f);
                        const float shreds = qBound(0.0f, soft(u, v, w, 8, 2, 3) * 0.5f + fine * 0.8f - 0.05f, 1.0f);
                        uchar *p = &out[(size_t(z) * NoiseSize * NoiseSize + size_t(y) * NoiseSize + size_t(x)) * 4];
                        p[0] = uchar(banks * 255.0f + 0.5f);
                        p[1] = uchar(wisps * 255.0f + 0.5f);
                        p[2] = uchar(shreds * 255.0f + 0.5f);
                        p[3] = uchar(soft(u, v, w, 4, 2, 4) * 255.0f + 0.5f);
                    }
        };
        std::vector<std::thread> threads;
        const int parts = 4;
        for (int i = 0; i < parts; ++i)
            threads.emplace_back(slices, NoiseSize * i / parts, NoiseSize * (i + 1) / parts);
        for (std::thread &t : threads)
            t.join();
        return out;
    }();
    return data;
}

/** White lets light through, as in the fixture monitor. */
QImage goboPicture(const QString &path)
{
    QImage image(int(GoboSize), int(GoboSize), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QRectF disc(1, 1, GoboSize - 2, GoboSize - 2);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(disc);
    if (path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive))
    {
        QSvgRenderer svg(path);
        if (!svg.isValid())
            return QImage();
        svg.render(&p, disc);
    }
    else
    {
        const QImage picture(path);
        if (picture.isNull())
            return QImage();
        p.drawImage(disc, picture);
    }
    p.end();
    return image.convertToFormat(QImage::Format_Grayscale8);
}

} // namespace

// --- creation ------------------------------------------------------------

bool ScenePasses::create(const GpuDevice &gpu, VkFormat depthFormat, QString *error)
{
    m_gpu = gpu;
    m_depthFormat = depthFormat;
    return createLayouts(error) && createRenderPasses(depthFormat) &&
           createPipelines(error) && createVolumes(error);
}

bool ScenePasses::createLayouts(QString *error)
{
    const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT |
            VK_SHADER_STAGE_COMPUTE_BIT;
    std::vector<VkDescriptorSetLayoutBinding> b;
    auto add = [&b, stages](uint32_t binding, VkDescriptorType type, uint32_t count = 1)
    {
        b.push_back(VkDescriptorSetLayoutBinding{ binding, type, count, stages, nullptr });
    };
    const VkDescriptorType sampled = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkDescriptorType storage = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    add(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    add(1, storage);
    if (m_gpu.rayTracing)
        add(2, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR);
    add(3, sampled, 8);
    add(4, storage);
    add(5, storage);
    for (uint32_t i = 6; i <= 15; ++i)
        add(i, sampled);
    add(16, storage);
    auto makeLayout = [&](VkDescriptorSetLayout &out)
    {
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = uint32_t(b.size());
        info.pBindings = b.data();
        return vkCreateDescriptorSetLayout(m_gpu.device, &info, nullptr, &out) == VK_SUCCESS;
    };
    if (!makeLayout(m_sceneLayout))
        return fail(error, "scene descriptor layout");
    b.clear();
    for (uint32_t i = 0; i < 4; ++i)
        add(i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
    for (uint32_t i = 4; i < 8; ++i)
        add(i, sampled);
    add(8, storage);
    if (!makeLayout(m_passLayout))
        return fail(error, "pass descriptor layout");

    const VkDescriptorSetLayout sets[2] = { m_sceneLayout, m_passLayout };
    const VkPushConstantRange push{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 16 };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 2;
    pl.pSetLayouts = sets;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(m_gpu.device, &pl, nullptr, &m_pipelineLayout) != VK_SUCCESS)
        return fail(error, "pipeline layout");

    const uint32_t passSets = 3 + 2 + 4 + 2 + 4 + 4 + 9;
    std::vector<VkDescriptorPoolSize> sizes = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * 4 + passSets },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * 18 + passSets * 4 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, passSets * 4 }
    };
    if (m_gpu.rayTracing)
        sizes.push_back({ VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 2 });
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = 2 + passSets;
    pool.poolSizeCount = uint32_t(sizes.size());
    pool.pPoolSizes = sizes.data();
    if (vkCreateDescriptorPool(m_gpu.device, &pool, nullptr, &m_pool) != VK_SUCCESS)
        return fail(error, "descriptor pool");
    auto allocate = [this](VkDescriptorSetLayout layout, VkDescriptorSet *first, uint32_t count)
    {
        const std::vector<VkDescriptorSetLayout> layouts(count, layout);
        VkDescriptorSetAllocateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        info.descriptorPool = m_pool;
        info.descriptorSetCount = count;
        info.pSetLayouts = layouts.data();
        return vkAllocateDescriptorSets(m_gpu.device, &info, first) == VK_SUCCESS;
    };
    if (!allocate(m_sceneLayout, m_sceneSet, 2) || !allocate(m_passLayout, m_sharedSet, 3) ||
        !allocate(m_passLayout, m_tracedSet, 2) || !allocate(m_passLayout, &m_tracedFilterSet[0][0], 4) ||
        !allocate(m_passLayout, m_fogSet, 2) || !allocate(m_passLayout, &m_fogFilterSet[0][0], 4) ||
        !allocate(m_passLayout, &m_compositeSet[0][0], 4) || !allocate(m_passLayout, m_bloomSet, 9))
        return fail(error, "descriptor sets");

    auto sampler = [this](VkSampler &out, VkFilter filter, VkSamplerAddressMode mode)
    {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = filter;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = mode;
        return vkCreateSampler(m_gpu.device, &si, nullptr, &out) == VK_SUCCESS;
    };
    if (!sampler(m_linear, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE) ||
        !sampler(m_nearest, VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE) ||
        !sampler(m_repeat, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT))
        return fail(error, "samplers");
    return true;
}

bool ScenePasses::createRenderPasses(VkFormat depthFormat)
{
    auto attachment = [](VkFormat format, VkSampleCountFlagBits samples, bool clear, bool store,
                         VkImageLayout from, VkImageLayout to)
    {
        VkAttachmentDescription a{};
        a.format = format;
        a.samples = samples;
        a.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR
                 : (from == VK_IMAGE_LAYOUT_UNDEFINED ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD);
        a.storeOp = store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a.initialLayout = from;
        a.finalLayout = to;
        return a;
    };
    // Whatever ran before is finished, whatever comes next may read the result.
    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].srcStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    deps[0].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    deps[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    deps[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    deps[1] = deps[0];
    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;

    const VkAttachmentReference color{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    const VkAttachmentReference depth{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    const VkAttachmentReference resolve{ 2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &color;
    sub.pDepthStencilAttachment = &depth;
    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.subpassCount = 1;
    info.pSubpasses = &sub;
    info.dependencyCount = 2;
    info.pDependencies = deps;

    const VkAttachmentDescription surface[2] = {
        attachment(HdrFormat, Samples, true, true, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
        attachment(depthFormat, Samples, true, true, VK_IMAGE_LAYOUT_UNDEFINED, DepthRead)
    };
    info.attachmentCount = 2;
    info.pAttachments = surface;
    if (vkCreateRenderPass(m_gpu.device, &info, nullptr, &m_surfacePass) != VK_SUCCESS)
        return false;
    const VkAttachmentDescription scene[3] = {
        attachment(HdrFormat, Samples, true, false, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL),
        attachment(depthFormat, Samples, false, true, DepthRead, DepthRead),
        attachment(HdrFormat, VK_SAMPLE_COUNT_1_BIT, false, true, VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
    };
    sub.pResolveAttachments = &resolve;
    info.attachmentCount = 3;
    info.pAttachments = scene;
    return vkCreateRenderPass(m_gpu.device, &info, nullptr, &m_scenePass) == VK_SUCCESS;
}

bool ScenePasses::createPipelines(QString *error)
{
    struct Code { const uint32_t *code; size_t bytes; };
#define P3D_CODE(name) Code{ name, sizeof(name) }
    const Code codes[PassCount][2] = {
        { P3D_CODE(p3d_lightgrid_comp), Code{ nullptr, 0 } },
        { P3D_CODE(p3d_lightmap_comp), P3D_CODE(p3d_lightmap_rt_comp) },
        { P3D_CODE(p3d_bounce_comp), P3D_CODE(p3d_bounce_rt_comp) },
        { P3D_CODE(p3d_probes_comp), P3D_CODE(p3d_probes_rt_comp) },
        { Code{ nullptr, 0 }, P3D_CODE(p3d_rtfx_rt_comp) },
        { P3D_CODE(p3d_rtfx_filter_comp), Code{ nullptr, 0 } },
        { P3D_CODE(p3d_volume_comp), Code{ nullptr, 0 } },
        { P3D_CODE(p3d_volume_filter_comp), Code{ nullptr, 0 } },
        { P3D_CODE(p3d_composite_comp), Code{ nullptr, 0 } },
        { P3D_CODE(p3d_bloom_comp), Code{ nullptr, 0 } }
    };
#undef P3D_CODE
    for (int pass = 0; pass < PassCount; ++pass)
        for (int traced = 0; traced < 2; ++traced)
        {
            const Code &code = codes[pass][traced];
            if (code.code == nullptr || (traced == 1 && !m_gpu.rayTracing))
                continue;
            const VkShaderModule module = m_gpu.shader(code.code, code.bytes);
            if (module == VK_NULL_HANDLE)
                return fail(error, "compute shader");
            VkComputePipelineCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            info.stage.module = module;
            info.stage.pName = "main";
            info.layout = m_pipelineLayout;
            const VkResult result = vkCreateComputePipelines(m_gpu.device, m_gpu.pipelineCache, 1, &info,
                                                             nullptr, &m_pipelines[pass][traced]);
            vkDestroyShaderModule(m_gpu.device, module, nullptr);
            if (result != VK_SUCCESS)
                return fail(error, "compute pipeline");
        }
    return true;
}

bool ScenePasses::createVolumes(QString *error)
{
    const VkImageUsageFlags read = VK_IMAGE_USAGE_SAMPLED_BIT;
    const VkImageUsageFlags copy = read | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const VkImageUsageFlags compute = read | VK_IMAGE_USAGE_STORAGE_BIT;
    bool ok = m_gpu.create(m_uniforms[0], sizeof(SceneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true) &&
              m_gpu.create(m_uniforms[1], sizeof(SceneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true) &&
              m_gpu.create(m_lights, MaxLights * sizeof(SceneLight), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true) &&
              m_gpu.create(m_patches, VkDeviceSize(MaxLights * PatchesPerLight + MaxScreens * PatchesPerScreen + 8) * PatchBytes,
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false) &&
              m_gpu.create(m_lightGrid, VkDeviceSize(GridX) * GridY * GridZ * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false) &&
              m_gpu.create(m_lightMaps, LightMapSize, LightMapSize, HdrFormat, compute, 1, MaxLights) &&
              m_gpu.create(m_gobos, GoboSize, GoboSize, VK_FORMAT_R8_UNORM, copy, 1, GoboLayers) &&
              m_gpu.create(m_density, DensityX, DensityY, VK_FORMAT_R16_UNORM, copy, DensityZ) &&
              m_gpu.create(m_noise, NoiseSize, NoiseSize, VK_FORMAT_R8G8B8A8_UNORM, copy, NoiseSize) &&
              m_gpu.create(m_densityUpload, VkDeviceSize(DensityX) * DensityY * DensityZ * 2,
                           VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    for (GpuImage &probe : m_probes)
        ok = ok && m_gpu.create(probe, ProbesX, ProbesY, HdrFormat, compute, ProbesZ);
    if (!ok)
        return fail(error, "scene images");
    m_densityGrid.assign(size_t(DensityX) * DensityY * DensityZ, 0.0f);

    const std::vector<uchar> &noise = fogNoise();
    GpuBuffer upload;
    if (!m_gpu.create(upload, noise.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true))
        return fail(error, "noise upload");
    memcpy(upload.mapped, noise.data(), noise.size());
    ok = m_gpu.submit([&](VkCommandBuffer cmd)
    {
        for (const GpuImage *image : { &m_lightMaps, &m_gobos, &m_density, &m_noise, &m_probes[0], &m_probes[1], &m_probes[2] })
            GpuDevice::imageLayout(cmd, image->image, VK_IMAGE_LAYOUT_UNDEFINED, General);
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = m_noise.extent;
        vkCmdCopyBufferToImage(cmd, upload.buffer, m_noise.image, General, 1, &region);
        const VkClearColorValue none{};
        const VkImageSubresourceRange all{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS };
        vkCmdClearColorImage(cmd, m_density.image, General, &none, 1, &all);
        GpuDevice::barrier(cmd);
    });
    m_gpu.destroy(upload);
    m_volumesReady = ok;
    m_densityDirty = true;
    m_densityKey = 0;
    m_goboLayers.clear();
    m_nextGobo = 0;
    if (!ok)
        return fail(error, "scene upload");

    PassImages maps;
    maps.storage[0] = m_lightMaps.view;
    writePassSet(m_sharedSet[0], maps);
    writePassSet(m_sharedSet[1], PassImages());
    PassImages probes;
    for (int i = 0; i < 3; ++i)
        probes.storage[i] = m_probes[i].view;
    writePassSet(m_sharedSet[2], probes);
    return true;
}

void ScenePasses::destroyTargets()
{
    for (GpuImage *image : { &m_normal, &m_depth, &m_colorMs, &m_color, &m_tracedRaw, &m_tracedGuide,
                             &m_fogRaw, &m_fogGuide, &m_scene })
        m_gpu.destroy(*image);
    for (int eye = 0; eye < 2; ++eye)
        for (int i = 0; i < 2; ++i)
        {
            m_gpu.destroy(m_traced[eye][i]);
            m_gpu.destroy(m_fog[eye][i]);
        }
    for (GpuImage &image : m_bloom)
        m_gpu.destroy(image);
    for (GpuImage &image : m_bloomUp)
        m_gpu.destroy(image);
    if (m_surfaceFramebuffer) vkDestroyFramebuffer(m_gpu.device, m_surfaceFramebuffer, nullptr);
    if (m_sceneFramebuffer) vkDestroyFramebuffer(m_gpu.device, m_sceneFramebuffer, nullptr);
    m_surfaceFramebuffer = m_sceneFramebuffer = VK_NULL_HANDLE;
    m_width = m_height = 0;
    m_targetsReady = false;
}

void ScenePasses::destroy()
{
    if (m_gpu.device == VK_NULL_HANDLE)
        return;
    destroyTargets();
    for (GpuImage *image : { &m_lightMaps, &m_gobos, &m_density, &m_noise, &m_probes[0], &m_probes[1], &m_probes[2] })
        m_gpu.destroy(*image);
    for (GpuBuffer *buffer : { &m_uniforms[0], &m_uniforms[1], &m_lights, &m_patches, &m_lightGrid, &m_densityUpload })
        m_gpu.destroy(*buffer);
    for (auto &pair : m_pipelines)
        for (VkPipeline &pipeline : pair)
        {
            if (pipeline) vkDestroyPipeline(m_gpu.device, pipeline, nullptr);
            pipeline = VK_NULL_HANDLE;
        }
    if (m_surfacePass) vkDestroyRenderPass(m_gpu.device, m_surfacePass, nullptr);
    if (m_scenePass) vkDestroyRenderPass(m_gpu.device, m_scenePass, nullptr);
    if (m_pipelineLayout) vkDestroyPipelineLayout(m_gpu.device, m_pipelineLayout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(m_gpu.device, m_pool, nullptr);
    if (m_sceneLayout) vkDestroyDescriptorSetLayout(m_gpu.device, m_sceneLayout, nullptr);
    if (m_passLayout) vkDestroyDescriptorSetLayout(m_gpu.device, m_passLayout, nullptr);
    for (VkSampler *sampler : { &m_linear, &m_nearest, &m_repeat })
    {
        if (*sampler) vkDestroySampler(m_gpu.device, *sampler, nullptr);
        *sampler = VK_NULL_HANDLE;
    }
    m_surfacePass = m_scenePass = VK_NULL_HANDLE;
    m_pipelineLayout = VK_NULL_HANDLE;
    m_pool = VK_NULL_HANDLE;
    m_sceneLayout = m_passLayout = VK_NULL_HANDLE;
    m_volumesReady = false;
    m_gpu = GpuDevice();
}

bool ScenePasses::resize(int width, int height, QString *error)
{
    if (width == m_width && height == m_height && m_targetsReady)
        return true;
    destroyTargets();
    const uint32_t w = uint32_t(width), h = uint32_t(height);
    const uint32_t hw = (w + 1) / 2, hh = (h + 1) / 2;
    const VkImageUsageFlags compute = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
    const VkImageUsageFlags target = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    bool ok = m_gpu.create(m_normal, w, h, HdrFormat, target, 1, 0, Samples) &&
              m_gpu.create(m_depth, w, h, m_depthFormat,
                           VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                           1, 0, Samples, VK_IMAGE_ASPECT_DEPTH_BIT) &&
              m_gpu.create(m_colorMs, w, h, HdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 1, 0, Samples) &&
              m_gpu.create(m_color, w, h, HdrFormat, target) &&
              m_gpu.create(m_tracedRaw, hw, hh, HdrFormat, compute) &&
              m_gpu.create(m_tracedGuide, hw, hh, HdrFormat, compute) &&
              m_gpu.create(m_fogRaw, hw, hh, HdrFormat, compute) &&
              m_gpu.create(m_fogGuide, hw, hh, HdrFormat, compute) &&
              m_gpu.create(m_scene, w, h, HdrFormat, compute);
    for (int eye = 0; eye < 2; ++eye)
        for (int i = 0; i < 2; ++i)
            ok = ok && m_gpu.create(m_traced[eye][i], hw, hh, HdrFormat, compute) &&
                 m_gpu.create(m_fog[eye][i], hw, hh, HdrFormat, compute);
    for (int i = 0; i < 5; ++i)
        ok = ok && m_gpu.create(m_bloom[i], qMax(1u, w >> (i + 1)), qMax(1u, h >> (i + 1)), HdrFormat, compute);
    for (int i = 0; i < 4; ++i)
        ok = ok && m_gpu.create(m_bloomUp[i], qMax(1u, w >> (i + 1)), qMax(1u, h >> (i + 1)), HdrFormat, compute);
    if (!ok)
    {
        destroyTargets();
        return fail(error, "render targets");
    }

    VkImageView views[3] = { m_normal.view, m_depth.view, VK_NULL_HANDLE };
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = m_surfacePass;
    fb.attachmentCount = 2;
    fb.pAttachments = views;
    fb.width = w;
    fb.height = h;
    fb.layers = 1;
    if (vkCreateFramebuffer(m_gpu.device, &fb, nullptr, &m_surfaceFramebuffer) != VK_SUCCESS)
        return fail(error, "surface framebuffer");
    views[0] = m_colorMs.view;
    views[2] = m_color.view;
    fb.renderPass = m_scenePass;
    fb.attachmentCount = 3;
    if (vkCreateFramebuffer(m_gpu.device, &fb, nullptr, &m_sceneFramebuffer) != VK_SUCCESS)
        return fail(error, "scene framebuffer");

    if (!m_gpu.submit([this](VkCommandBuffer cmd)
    {
        std::vector<VkImage> images = { m_tracedRaw.image, m_tracedGuide.image, m_fogRaw.image,
                                        m_fogGuide.image, m_scene.image };
        for (int eye = 0; eye < 2; ++eye)
            for (int i = 0; i < 2; ++i)
            {
                images.push_back(m_traced[eye][i].image);
                images.push_back(m_fog[eye][i].image);
            }
        for (const GpuImage &image : m_bloom) images.push_back(image.image);
        for (const GpuImage &image : m_bloomUp) images.push_back(image.image);
        for (VkImage image : images)
            GpuDevice::imageLayout(cmd, image, VK_IMAGE_LAYOUT_UNDEFINED, General);
    }))
        return fail(error, "target layouts");

    const VkImageLayout shaderRead = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    auto sampled = [](PassImages &p, int i, VkImageView view, VkImageLayout layout)
    {
        p.sampled[i] = view;
        p.layout[i] = layout;
    };
    for (int eye = 0; eye < 2; ++eye)
    {
        PassImages traced;
        traced.storage[0] = m_tracedRaw.view;
        traced.storage[1] = m_tracedGuide.view;
        sampled(traced, 0, m_depth.view, DepthRead);
        sampled(traced, 1, m_normal.view, shaderRead);
        writePassSet(m_tracedSet[eye], traced);
        PassImages fog;
        fog.storage[0] = m_fogRaw.view;
        fog.storage[1] = m_fogGuide.view;
        sampled(fog, 0, m_depth.view, DepthRead);
        writePassSet(m_fogSet[eye], fog);
        for (int now = 0; now < 2; ++now)
        {
            PassImages filter;
            filter.storage[0] = m_traced[eye][now].view;
            sampled(filter, 0, m_tracedRaw.view, General);
            sampled(filter, 1, m_tracedGuide.view, General);
            sampled(filter, 2, m_traced[eye][1 - now].view, General);
            writePassSet(m_tracedFilterSet[eye][now], filter);
            PassImages fogFilter;
            fogFilter.storage[0] = m_fog[eye][now].view;
            sampled(fogFilter, 0, m_fogRaw.view, General);
            sampled(fogFilter, 1, m_fogGuide.view, General);
            sampled(fogFilter, 2, m_fog[eye][1 - now].view, General);
            writePassSet(m_fogFilterSet[eye][now], fogFilter);
            PassImages composite;
            composite.storage[0] = m_scene.view;
            sampled(composite, 0, m_color.view, shaderRead);
            sampled(composite, 1, m_fog[eye][now].view, General);
            sampled(composite, 2, m_fogGuide.view, General);
            sampled(composite, 3, m_depth.view, DepthRead);
            writePassSet(m_compositeSet[eye][now], composite);
        }
    }
    for (int i = 0; i < 5; ++i)
    {
        PassImages down;
        down.storage[0] = m_bloom[i].view;
        sampled(down, 0, i == 0 ? m_scene.view : m_bloom[i - 1].view, General);
        sampled(down, 1, m_scene.view, General);
        writePassSet(m_bloomSet[i], down);
    }
    for (int i = 0; i < 4; ++i)
    {
        // set 5 works on the smallest one
        const int level = 3 - i;
        PassImages up;
        up.storage[0] = m_bloomUp[level].view;
        sampled(up, 0, m_bloom[level].view, General);
        sampled(up, 1, level == 3 ? m_bloom[4].view : m_bloomUp[level + 1].view, General);
        writePassSet(m_bloomSet[5 + i], up);
    }
    m_width = width;
    m_height = height;
    m_targetsReady = true;
    forgetHistory();
    return true;
}

void ScenePasses::writePassSet(VkDescriptorSet set, const PassImages &images) const
{
    VkDescriptorImageInfo info[8]{};
    VkWriteDescriptorSet writes[9]{};
    uint32_t count = 0;
    for (uint32_t i = 0; i < 8; ++i)
    {
        const bool storage = i < 4;
        const VkImageView view = storage ? images.storage[i] : images.sampled[i - 4];
        if (view == VK_NULL_HANDLE)
            continue;
        info[i].imageView = view;
        info[i].sampler = storage ? VK_NULL_HANDLE : m_linear;
        info[i].imageLayout = storage ? General : images.layout[i - 4];
        if (!storage && images.layout[i - 4] == DepthRead)
            info[i].sampler = m_nearest;
        writes[count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[count].dstSet = set;
        writes[count].dstBinding = i;
        writes[count].descriptorCount = 1;
        writes[count].descriptorType = storage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                               : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[count].pImageInfo = &info[i];
        ++count;
    }
    const VkDescriptorBufferInfo patches{ m_patches.buffer, 0, VK_WHOLE_SIZE };
    writes[count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[count].dstSet = set;
    writes[count].dstBinding = 8;
    writes[count].descriptorCount = 1;
    writes[count].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[count].pBufferInfo = &patches;
    ++count;
    vkUpdateDescriptorSets(m_gpu.device, count, writes, 0, nullptr);
}

// --- data of a frame -----------------------------------------------------

int ScenePasses::goboLayer(const QString &path)
{
    if (path.isEmpty())
        return -1;
    const auto known = m_goboLayers.constFind(path);
    if (known != m_goboLayers.constEnd())
        return known.value();
    const QImage picture = goboPicture(path);
    GpuBuffer upload;
    if (picture.isNull() ||
        !m_gpu.create(upload, VkDeviceSize(GoboSize) * GoboSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true))
    {
        m_goboLayers.insert(path, -1);
        return -1;
    }
    for (uint32_t y = 0; y < GoboSize; ++y)
        memcpy(static_cast<char *>(upload.mapped) + y * GoboSize, picture.constScanLine(int(y)), GoboSize);
    const int layer = m_nextGobo;
    m_nextGobo = (m_nextGobo + 1) % int(GoboLayers);
    for (auto it = m_goboLayers.begin(); it != m_goboLayers.end(); )
        it = it.value() == layer ? m_goboLayers.erase(it) : ++it;
    m_gpu.submit([&](VkCommandBuffer cmd)
    {
        GpuDevice::barrier(cmd);
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(layer), 1 };
        region.imageExtent = { GoboSize, GoboSize, 1 };
        vkCmdCopyBufferToImage(cmd, upload.buffer, m_gobos.image, General, 1, &region);
        GpuDevice::barrier(cmd);
    });
    m_gpu.destroy(upload);
    m_goboLayers.insert(path, layer);
    return layer;
}

void ScenePasses::setLights(const std::vector<SceneLight> &lights)
{
    m_lightCount = int(qMin<size_t>(lights.size(), size_t(MaxLights)));
    if (m_lightCount > 0)
        memcpy(m_lights.mapped, lights.data(), size_t(m_lightCount) * sizeof(SceneLight));
}

void ScenePasses::setSmoke(const Preview3DSceneFrame &frame)
{
    const float size[3] = { float(frame.roomX1 - frame.roomX0), float(frame.roomY1 - frame.roomY0),
                            float(frame.zTop - frame.zFloor) };
    if (size[0] <= 0.0f || size[1] <= 0.0f || size[2] <= 0.0f)
        return;
    quint64 key = 1469598103934665603ULL;
    auto mix = [&key](float v)
    {
        quint32 bits = 0;
        memcpy(&bits, &v, sizeof(bits));
        key = (key ^ bits) * 1099511628211ULL;
    };
    for (float v : { size[0], size[1], size[2], float(frame.roomX0), float(frame.roomY0), float(frame.zFloor) })
        mix(v);
    auto usable = [](const Preview3DSmokeSnapshot &puff)
    {
        return puff.alpha > 0.002 && qIsFinite(puff.pos.x()) && qIsFinite(puff.pos.y()) && qIsFinite(puff.pos.z());
    };
    for (const Preview3DSmokeSnapshot &puff : frame.smoke)
    {
        if (!usable(puff))
            continue;
        for (float v : { puff.pos.x(), puff.pos.y(), puff.pos.z(), float(puff.size), float(puff.alpha),
                         puff.haze ? 1.0f : 0.0f })
            mix(v);
    }
    if (key == m_densityKey)
        return;
    m_densityKey = key;
    m_densityDirty = true;

    std::fill(m_densityGrid.begin(), m_densityGrid.end(), 0.0f);
    const int cells[3] = { DensityX, DensityY, DensityZ };
    const float low[3] = { float(frame.roomX0), float(frame.roomY0), float(frame.zFloor) };
    float weight[3][DensityX];
    for (const Preview3DSmokeSnapshot &puff : frame.smoke)
    {
        if (!usable(puff))
            continue;
        const float pos[3] = { puff.pos.x(), puff.pos.y(), puff.pos.z() };
        // a young puff can be smaller than a cell: it must not fall through the grid
        const float cell = qMax(size[0] / DensityX, qMax(size[1] / DensityY, size[2] / DensityZ));
        const float real = qMax(0.08f, float(puff.size));
        const float radius = qMax(real, cell * 1.3f);
        const float peak = float(puff.alpha) * (puff.haze ? 1.5f : 1.9f) / qMax(0.12f, real) *
                (real * real) / (radius * radius);
        const float reach = radius * 1.7f, k = 2.0f / (radius * radius);
        int from[3], to[3];
        bool outside = false;
        for (int a = 0; a < 3; ++a)
        {
            const float step = size[a] / cells[a];
            from[a] = qMax(0, int(std::floor((pos[a] - reach - low[a]) / step)));
            to[a] = qMin(cells[a] - 1, int(std::floor((pos[a] + reach - low[a]) / step)));
            outside = outside || to[a] < from[a];
            for (int i = from[a]; i <= to[a]; ++i)
            {
                const float d = low[a] + (i + 0.5f) * step - pos[a];
                weight[a][i] = std::exp(-d * d * k);
            }
        }
        if (outside)
            continue;
        for (int z = from[2]; z <= to[2]; ++z)
            for (int y = from[1]; y <= to[1]; ++y)
            {
                const float w = peak * weight[2][z] * weight[1][y];
                float *row = &m_densityGrid[(size_t(z) * DensityY + size_t(y)) * DensityX];
                for (int x = from[0]; x <= to[0]; ++x)
                    row[x] += w * weight[0][x];
            }
    }
    quint16 *out = static_cast<quint16 *>(m_densityUpload.mapped);
    for (size_t i = 0; i < m_densityGrid.size(); ++i)
        out[i] = quint16(qBound(0.0f, m_densityGrid[i] / DensityMax, 1.0f) * 65535.0f + 0.5f);
}

void ScenePasses::setView(int slot, SceneUniforms uniforms, const QMatrix4x4 &viewProj)
{
    memcpy(uniforms.viewProj, viewProj.constData(), sizeof(uniforms.viewProj));
    memcpy(uniforms.invViewProj, viewProj.inverted().constData(), sizeof(uniforms.invViewProj));
    memcpy(uniforms.prevViewProj, m_lastViewProj[slot].constData(), sizeof(uniforms.prevViewProj));
    uniforms.roomMax[3] = DensityMax;
    memcpy(m_uniforms[slot].mapped, &uniforms, sizeof(uniforms));
    m_lastViewProj[slot] = viewProj;
}

void ScenePasses::setInputs(const SceneInputs &inputs)
{
    for (int slot = 0; slot < 2; ++slot)
    {
        std::vector<VkWriteDescriptorSet> writes;
        writes.reserve(20);
        VkDescriptorBufferInfo buffers[5] = {
            { m_uniforms[slot].buffer, 0, VK_WHOLE_SIZE },
            { m_lights.buffer, 0, VK_WHOLE_SIZE },
            { inputs.staticVertices ? inputs.staticVertices : m_lights.buffer, 0, VK_WHOLE_SIZE },
            { inputs.fixtureVertices ? inputs.fixtureVertices : m_lights.buffer, 0, VK_WHOLE_SIZE },
            { m_lightGrid.buffer, 0, VK_WHOLE_SIZE }
        };
        VkDescriptorImageInfo textures[8];
        for (int i = 0; i < 8; ++i)
            textures[i] = { inputs.textureSampler, inputs.textures[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        const int now = m_current[slot];
        VkDescriptorImageInfo images[10] = {
            { m_linear, m_lightMaps.view, General },
            { m_linear, m_gobos.view, General },
            { m_linear, m_density.view, General },
            { m_repeat, m_noise.view, General },
            { m_linear, m_probes[0].view, General },
            { m_linear, m_probes[1].view, General },
            { m_linear, m_probes[2].view, General },
            { inputs.screenSampler, inputs.screenPicture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { m_linear, m_traced[slot][now].view, General },
            { m_nearest, m_tracedGuide.view, General }
        };
        auto write = [&](uint32_t binding, VkDescriptorType type, uint32_t count,
                         const VkDescriptorBufferInfo *buffer, const VkDescriptorImageInfo *image)
        {
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = m_sceneSet[slot];
            w.dstBinding = binding;
            w.descriptorCount = count;
            w.descriptorType = type;
            w.pBufferInfo = buffer;
            w.pImageInfo = image;
            writes.push_back(w);
        };
        write(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, &buffers[0], nullptr);
        write(1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, &buffers[1], nullptr);
        write(3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8, nullptr, textures);
        write(4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, &buffers[2], nullptr);
        write(5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, &buffers[3], nullptr);
        write(16, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, &buffers[4], nullptr);
        for (uint32_t i = 0; i < 10; ++i)
            write(6 + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, nullptr, &images[i]);
        VkWriteDescriptorSetAccelerationStructureKHR as{};
        as.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
        as.accelerationStructureCount = 1;
        as.pAccelerationStructures = &inputs.tlas;
        if (m_gpu.rayTracing && inputs.tlas != VK_NULL_HANDLE)
        {
            write(2, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, nullptr, nullptr);
            writes.back().pNext = &as;
        }
        vkUpdateDescriptorSets(m_gpu.device, uint32_t(writes.size()), writes.data(), 0, nullptr);
    }
}

void ScenePasses::forgetHistory()
{
    m_history[0] = m_history[1] = false;
}

// --- recording -----------------------------------------------------------

void ScenePasses::bindScene(VkCommandBuffer cmd, VkPipelineBindPoint point, int slot) const
{
    vkCmdBindDescriptorSets(cmd, point, m_pipelineLayout, 0, 1, &m_sceneSet[slot], 0, nullptr);
}

void ScenePasses::dispatch(VkCommandBuffer cmd, Pass pass, bool rayTracing, VkDescriptorSet set,
                           uint32_t x, uint32_t y, uint32_t z, int push) const
{
    VkPipeline pipeline = m_pipelines[pass][rayTracing ? 1 : 0];
    if (pipeline == VK_NULL_HANDLE)
        pipeline = m_pipelines[pass][0];
    if (pipeline == VK_NULL_HANDLE)
        return;
    const int values[4] = { push, 0, 0, 0 };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelineLayout, 1, 1, &set, 0, nullptr);
    vkCmdPushConstants(cmd, m_pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(values), values);
    vkCmdDispatch(cmd, qMax(1u, x), qMax(1u, y), qMax(1u, z));
    GpuDevice::barrier(cmd);
}

void ScenePasses::recordShared(VkCommandBuffer cmd, bool rayTracing, int screens)
{
    if (m_densityDirty)
    {
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = m_density.extent;
        vkCmdCopyBufferToImage(cmd, m_densityUpload.buffer, m_density.image, General, 1, &region);
        m_densityDirty = false;
    }
    GpuDevice::barrier(cmd);
    bindScene(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, 0);
    dispatch(cmd, LightGrid, false, m_sharedSet[0], GridX / 4, GridY / 4, GridZ / 4);
    if (m_lightCount > 0)
        dispatch(cmd, LightMap, rayTracing, m_sharedSet[0], LightMapSize / 8, LightMapSize / 8, uint32_t(m_lightCount));
    const int patches = m_lightCount * PatchesPerLight + screens * PatchesPerScreen;
    if (patches > 0)
        dispatch(cmd, Bounce, rayTracing, m_sharedSet[1], uint32_t(patches + 7) / 8, 1, 1);
    dispatch(cmd, Probes, rayTracing, m_sharedSet[2], (ProbesX + 3) / 4, (ProbesY + 3) / 4, (ProbesZ + 3) / 4, patches);
}

void ScenePasses::beginPass(VkCommandBuffer cmd, VkRenderPass pass, VkFramebuffer framebuffer,
                            const VkClearValue *clear, uint32_t count) const
{
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = pass;
    info.framebuffer = framebuffer;
    info.renderArea = { { 0, 0 }, { uint32_t(m_width), uint32_t(m_height) } };
    info.clearValueCount = count;
    info.pClearValues = clear;
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{ 0, 0, float(m_width), float(m_height), 0, 1 };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &info.renderArea);
}

void ScenePasses::beginSurfacePass(VkCommandBuffer cmd, int slot) const
{
    VkClearValue clear[2]{};
    clear[1].depthStencil.depth = 1.0f;
    beginPass(cmd, m_surfacePass, m_surfaceFramebuffer, clear, 2);
    bindScene(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, slot);
}

void ScenePasses::recordTracedLight(VkCommandBuffer cmd, int slot, bool rayTracing)
{
    if (!rayTracing)
        return;
    const uint32_t x = (uint32_t(m_width) + 15) / 16, y = (uint32_t(m_height) + 15) / 16;
    bindScene(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, slot);
    dispatch(cmd, TracedLight, true, m_tracedSet[slot], x, y, 1);
    dispatch(cmd, TracedFilter, false, m_tracedFilterSet[slot][m_current[slot]], x, y, 1, m_history[slot] ? 1 : 0);
}

void ScenePasses::beginScenePass(VkCommandBuffer cmd, int slot, const float clear[4]) const
{
    VkClearValue values[3]{};
    memcpy(values[0].color.float32, clear, sizeof(float) * 4);
    beginPass(cmd, m_scenePass, m_sceneFramebuffer, values, 3);
    bindScene(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, slot);
}

void ScenePasses::recordFog(VkCommandBuffer cmd, int slot)
{
    const uint32_t w = uint32_t(m_width), h = uint32_t(m_height);
    const uint32_t x = (w + 15) / 16, y = (h + 15) / 16;
    const int now = m_current[slot];
    GpuDevice::barrier(cmd);
    bindScene(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, slot);
    dispatch(cmd, Fog, false, m_fogSet[slot], x, y, 1);
    dispatch(cmd, FogFilter, false, m_fogFilterSet[slot][now], x, y, 1, m_history[slot] ? 1 : 0);
    dispatch(cmd, Composite, false, m_compositeSet[slot][now], (w + 7) / 8, (h + 7) / 8, 1);
    for (int i = 0; i < 5; ++i)
        dispatch(cmd, Bloom, false, m_bloomSet[i], (m_bloom[i].extent.width + 7) / 8,
                 (m_bloom[i].extent.height + 7) / 8, 1, i == 0 ? 0 : 1);
    for (int i = 0; i < 4; ++i)
        dispatch(cmd, Bloom, false, m_bloomSet[5 + i], (m_bloomUp[3 - i].extent.width + 7) / 8,
                 (m_bloomUp[3 - i].extent.height + 7) / 8, 1, 2);
    m_current[slot] = 1 - now;
    m_history[slot] = true;
}
