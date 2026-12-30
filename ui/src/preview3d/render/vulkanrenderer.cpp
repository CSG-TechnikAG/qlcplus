/*
  Q Light Controller Plus
  vulkanrenderer.cpp
*/

#include <QDebug>
#include <QFile>
#include <QColor>
#include <QImage>
#include <QVector2D>
#include <QVector4D>
#include <QMatrix4x4>
#include <QSettings>
#include <QSize>
#include <QElapsedTimer>
#include <QtMath>
#include <cstring>
#include <limits>
#include <vector>

#include <vulkan/vulkan.h>

#include "vulkanrenderer.h"
#include "preview3dsceneframe.h"
#include "preview3duilayer.h"
#include "gpudevice.h"
#include "scenegeometry.h"
#include "scenepasses.h"
#include "uipass.h"

#include "p3d_fullscreen_vert.h"
#include "p3d_tonemap_frag.h"
#include "p3d_preview3d_vert.h"
#include "p3d_preview3d_frag.h"
#include "p3d_preview3d_rt_frag.h"
#include "p3d_gbuffer_frag.h"
#include "p3d_unlit_vert.h"
#include "p3d_unlit_frag.h"
#include "p3d_screen_frag.h"

#define P3D_CRASH_KEY QStringLiteral("preview3d/vulkanCrashMarker")
#define P3D_SKIP_KEY  QStringLiteral("preview3d/vulkanSkipDriver")

using SceneGeometry::environmentActive;
using SceneGeometry::appendVert;

namespace
{

QString vkResultText(VkResult result)
{
    switch (result)
    {
    case VK_SUCCESS: return QStringLiteral("VK_SUCCESS");
    case VK_ERROR_OUT_OF_HOST_MEMORY: return QStringLiteral("VK_ERROR_OUT_OF_HOST_MEMORY");
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return QStringLiteral("VK_ERROR_OUT_OF_DEVICE_MEMORY");
    case VK_ERROR_INITIALIZATION_FAILED: return QStringLiteral("VK_ERROR_INITIALIZATION_FAILED");
    case VK_ERROR_DEVICE_LOST: return QStringLiteral("VK_ERROR_DEVICE_LOST");
    case VK_ERROR_LAYER_NOT_PRESENT: return QStringLiteral("VK_ERROR_LAYER_NOT_PRESENT");
    case VK_ERROR_EXTENSION_NOT_PRESENT: return QStringLiteral("VK_ERROR_EXTENSION_NOT_PRESENT");
    case VK_ERROR_FEATURE_NOT_PRESENT: return QStringLiteral("VK_ERROR_FEATURE_NOT_PRESENT");
    case VK_ERROR_INCOMPATIBLE_DRIVER: return QStringLiteral("VK_ERROR_INCOMPATIBLE_DRIVER");
    case VK_ERROR_FORMAT_NOT_SUPPORTED: return QStringLiteral("VK_ERROR_FORMAT_NOT_SUPPORTED");
    default: return QStringLiteral("VkResult %1").arg(int(result));
    }
}

struct QueueFamilies
{
    uint32_t graphics = UINT32_MAX;
};

bool checkVk(VkResult result, const char *what, QString *error)
{
    if (result == VK_SUCCESS)
        return true;
    if (error != nullptr)
        *error = QStringLiteral("%1 failed: %2").arg(QString::fromLatin1(what),
                                                     vkResultText(result));
    return false;
}

const int P3D_MAX_ENV_TEXTURES = 8;
const VkPipelineStageFlags ReadStages = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

struct P3DToneUniforms
{
    float params[4];
    float vignette[4];
};

quint64 hashCombine(quint64 h, quint64 v)
{
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}

void buildEnvironmentTextureMap(const preview3d::ImportedModel &model,
                                QVector<int> &materialTexture,
                                QVector<QByteArray> &textures)
{
    materialTexture.fill(-1, model.materials.size());
    textures.clear();
    for (int mi = 0; mi < model.materials.size(); ++mi)
    {
        const QByteArray &data = model.materials.at(mi).textureData;
        if (data.isEmpty())
            continue;
        int index = -1;
        for (int ti = 0; ti < textures.size(); ++ti)
            if (textures.at(ti) == data) { index = ti; break; }
        if (index < 0 && textures.size() < P3D_MAX_ENV_TEXTURES)
        {
            index = textures.size();
            textures << data;
        }
        materialTexture[mi] = index;
    }
}

/** What one sees where the scene ends. In passthrough that is the real room, nothing may tint it. */
QVector3D backgroundColor(const Preview3DSceneFrame &frame)
{
    if (frame.transparentBackground)
        return QVector3D();
    return QVector3D(float(frame.hazeColor.redF()), float(frame.hazeColor.greenF()), float(frame.hazeColor.blueF())) * 0.08f;
}

} // namespace

struct Preview3DVulkanRenderer::Impl
{
    bool initialized = false;
    bool ownsInstance = true;
    bool ownsDevice = true;
    bool deviceLost = false;
    bool rayQuery = false;
    bool accelerationStructure = false;
    bool bufferDeviceAddress = false;
    bool timestamps = false;
    double timestampPeriod = 1.0;
    static const int MaxMarks = 16;
    int markCount = 0;
    double partMs[7] = {};              // see partNames
    int markPart[MaxMarks] = {};
    Tier requestedTier = Tier::Auto;
    Tier activeTier = Tier::Raster;
    int autoSteps = 0;                  //!< how far Auto went down: 0 = RT-HW, 1 = RT-Reduced, 2 = Raster
    int slowFrames = 0;
    QString deviceName;
    QString driverName;
    QString apiVersionText;
    int staticUploads = 0;
    int shadowRenders = 0;
    double lastGpuMs = 0.0;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkQueryPool queryPool = VK_NULL_HANDLE;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
    GpuDevice gpu;
    ScenePasses passes;
    UiPass uiPass;

    // scene pipelines, [1] traces shadows
    VkPipeline surfacePipeline = VK_NULL_HANDLE;
    VkPipeline opaquePipeline[2] = {};
    VkPipeline blendPipeline[2] = {};
    VkPipeline screenPipeline = VK_NULL_HANDLE;
    VkPipeline linePipeline = VK_NULL_HANDLE;
    VkPipeline conePipeline = VK_NULL_HANDLE;

    // geometry
    GpuBuffer staticBuffer, fixtureBuffer, blendBuffer, lineBuffer, coneBuffer, screenBuffer;
    int staticVertexCount = 0, fixtureVertexCount = 0, blendVertexCount = 0;
    int lineVertexCount = 0, coneVertexCount = 0, screenVertexCount = 0;
    int envTriangleCount = 0;
    int envTextureCount = 0;
    int envTextureUploads = 0;
    int lampCount = 0;
    int maxTextureSize = 4096;
    quint64 staticSignature = 0;
    quint64 fixtureShape = 0;
    quint64 fixtureLook = 0;
    bool staticValid = false;
    bool fixtureValid = false;
    bool tracing = false;               //!< this frame uses rays
    std::vector<P3DVertex> scratch;

    PFN_vkCreateAccelerationStructureKHR pCreateAS = nullptr;
    PFN_vkDestroyAccelerationStructureKHR pDestroyAS = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR pGetASBuildSizes = nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR pCmdBuildAS = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR pGetASDeviceAddress = nullptr;

    struct AccelerationData
    {
        VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
        GpuBuffer storage, scratch;
        quint64 signature = 0;
        uint32_t primitives = 0;
        bool build = false;             //!< has to be built in this frame
        VkAccelerationStructureGeometryKHR geometry{};
        VkAccelerationStructureBuildGeometryInfoKHR info{};
    };
    AccelerationData staticBlas, fixtureBlas, tlas;
    GpuBuffer instanceBuffer;
    VkDeviceSize scratchAlignment = 256;

    struct EnvTexture
    {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        bool valid = false;
    };
    struct EnvironmentTextures
    {
        VkSampler sampler = VK_NULL_HANDLE;
        EnvTexture white;
        std::vector<EnvTexture> textures;
        QVector<int> materialTexture;
        quint64 signature = 0;
        bool valid = false;
    };
    EnvironmentTextures envTextures;

    // The displays: all of them show parts of one picture that changes all the time
    VkSampler screenSampler = VK_NULL_HANDLE;
    EnvTexture screenTexture;
    QSize screenSize;
    uint32_t screenLevels = 1;
    qint64 screenKey = 0;               //!< QImage::cacheKey() of what is in the texture
    bool screenDirty = false;           //!< the staging buffer has a new picture
    VkBuffer screenStagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory screenStagingMemory = VK_NULL_HANDLE;
    void *screenStagingMapped = nullptr;

    // tone mapping into the output picture or an OpenXR swapchain image
    VkDescriptorSetLayout toneSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool tonePool = VK_NULL_HANDLE;
    VkDescriptorSet toneSet = VK_NULL_HANDLE;
    VkPipelineLayout toneLayout = VK_NULL_HANDLE;
    GpuBuffer toneUniforms;
    VkRenderPass outputPass = VK_NULL_HANDLE;
    VkPipeline outputPipeline = VK_NULL_HANDLE;
    VkFormat externalFormat = VK_FORMAT_UNDEFINED;
    VkRenderPass externalPass = VK_NULL_HANDLE;
    VkPipeline externalPipeline = VK_NULL_HANDLE;
    GpuImage outputImage;
    GpuBuffer outputRead;
    VkFramebuffer outputFramebuffer = VK_NULL_HANDLE;
    struct TargetView
    {
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        int width = 0;
        int height = 0;
    };
    std::vector<TargetView> targetViews;

    QElapsedTimer clock;
    quint32 frameNumber = 0;
    qint64 lastFrameTime = -1;
    QVector3D lastEye[2];
    QVector3D lastForward[2];

    VkShaderModule createShaderModule(const uint32_t *code, size_t wordCount)
    {
        return gpu.shader(code, wordCount * sizeof(uint32_t));
    }

    uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const
    {
        return gpu.memoryType(typeBits, props);
    }

    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                      VkBuffer &buffer, VkDeviceMemory &memory);
    bool createEnvironmentTexture(const QImage &image, EnvTexture &out, QString *error);
    bool ensureEnvironmentTextures(const Preview3DSceneFrame &frame, QString *error);
    void destroyEnvironmentTextures(bool includeWhite);
    bool createScreenTexture(const QSize &size, QString *error);
    void destroyScreenTexture();
    bool uploadScreens(const Preview3DSceneFrame &frame, QString *error);
    void copyScreenPicture(VkCommandBuffer cmd);

    bool createInstance(QString *error);
    bool createDevice(QString *error);
    bool createCommands(QString *error);
    bool loadExternalDevice(const Preview3DExternalVulkan &context, QString *error);
    bool createResources(QString *error);
    void destroyDeviceObjects();

    VkRenderPass makeTonePass(VkFormat format, VkImageLayout finalLayout) const;
    VkPipeline makeTonePipeline(VkRenderPass pass) const;
    VkPipeline makeScenePipeline(VkShaderModule vert, VkShaderModule frag, VkRenderPass pass,
                                 VkPrimitiveTopology topology, bool depthWrite, bool blend) const;
    bool createScenePipelines(QString *error);
    bool ensureOutput(int width, int height, QString *error);
    bool ensureExternal(VkFormat format, QString *error);
    VkFramebuffer targetFramebuffer(const Preview3DRenderTarget &target, QString *error);

    void chooseTier(const Preview3DSceneFrame &frame);
    void updateAutoTier(double budgetMs);
    bool uploadVertices(GpuBuffer &buffer, const std::vector<P3DVertex> &verts, bool traced);
    bool uploadScene(const Preview3DSceneFrame &frame, QString *error);
    bool prepareBlas(AccelerationData &as, const GpuBuffer &vertices, int count, quint64 signature, bool often);
    bool prepareStructure(AccelerationData &as, VkBuildAccelerationStructureFlagsKHR flags);
    bool prepareAccelerationStructures();
    void buildAccelerationStructures(VkCommandBuffer cmd);
    void destroy(AccelerationData &as);
    void setView(const Preview3DSceneFrame &frame, int slot, bool stereo);
    void setInputs();
    bool beginFrame(QString *error);
    /** Time stamp behind a part of the frame, 0..6 as in diagnostics(). */
    void mark(VkCommandBuffer cmd, int part);
    bool finishFrame(QString *error);
    void recordEye(VkCommandBuffer cmd, const Preview3DSceneFrame &frame, int slot, const Preview3DUiLayer &ui,
                   VkRenderPass outPass, VkPipeline outPipeline, VkFramebuffer framebuffer, int width, int height);
    void setTone(const Preview3DSceneFrame &frame, int width, int height, bool encode);
};

bool Preview3DVulkanRenderer::Impl::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                                 VkMemoryPropertyFlags props, VkBuffer &buffer,
                                                 VkDeviceMemory &memory)
{
    GpuBuffer b;
    if (!gpu.create(b, size, usage, (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0))
    {
        gpu.destroy(b);
        return false;
    }
    // the callers map it themselves
    if (b.mapped) vkUnmapMemory(device, b.memory);
    buffer = b.buffer;
    memory = b.memory;
    return true;
}
bool Preview3DVulkanRenderer::Impl::createEnvironmentTexture(
        const QImage &source, EnvTexture &out, QString *error)
{
    if (source.isNull())
        return false;
    QImage image = source.convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull())
        return false;
    if (qMax(image.width(), image.height()) > maxTextureSize)
    {
        const double scale = double(maxTextureSize) /
                double(qMax(image.width(), image.height()));
        image = image.scaled(qMax(1, int(image.width() * scale)),
                             qMax(1, int(image.height() * scale)),
                             Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_RGBA8888);
    }

    struct LevelData
    {
        int width = 0;
        int height = 0;
        QByteArray bytes;
    };
    std::vector<LevelData> levels;
    QImage level = image;
    while (true)
    {
        LevelData ld;
        ld.width = level.width();
        ld.height = level.height();
        ld.bytes.resize(ld.width * ld.height * 4);
        for (int y = 0; y < ld.height; ++y)
            memcpy(ld.bytes.data() + size_t(y) * size_t(ld.width) * 4,
                   level.constScanLine(y), size_t(ld.width) * 4);
        levels.push_back(ld);
        if ((level.width() <= 1 && level.height() <= 1) || levels.size() >= 16)
            break;
        level = level.scaled(qMax(1, level.width() / 2), qMax(1, level.height() / 2),
                             Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    size_t totalBytes = 0;
    for (const LevelData &ld : levels)
        totalBytes += size_t(ld.bytes.size());
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    if (!createBuffer(VkDeviceSize(totalBytes), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging, stagingMem))
    {
        if (error) *error = QStringLiteral("failed to allocate environment texture staging");
        return false;
    }
    void *mapped = nullptr;
    if (vkMapMemory(device, stagingMem, 0, totalBytes, 0, &mapped) != VK_SUCCESS)
    {
        vkDestroyBuffer(device, staging, nullptr);
        vkFreeMemory(device, stagingMem, nullptr);
        return false;
    }
    size_t offset = 0;
    for (const LevelData &ld : levels)
    {
        memcpy(static_cast<char *>(mapped) + offset, ld.bytes.constData(), size_t(ld.bytes.size()));
        offset += size_t(ld.bytes.size());
    }
    vkUnmapMemory(device, stagingMem);

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_SRGB;
    ii.extent = { uint32_t(image.width()), uint32_t(image.height()), 1 };
    ii.mipLevels = uint32_t(levels.size());
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImage imageHandle = VK_NULL_HANDLE;
    if (vkCreateImage(device, &ii, nullptr, &imageHandle) != VK_SUCCESS)
    {
        vkDestroyBuffer(device, staging, nullptr);
        vkFreeMemory(device, stagingMem, nullptr);
        if (error) *error = QStringLiteral("failed to create environment texture image");
        return false;
    }
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, imageHandle, &req);
    const uint32_t memType = findMemoryType(req.memoryTypeBits,
                                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkDeviceMemory imageMemory = VK_NULL_HANDLE;
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = memType;
    if (memType == UINT32_MAX ||
        vkAllocateMemory(device, &alloc, nullptr, &imageMemory) != VK_SUCCESS ||
        vkBindImageMemory(device, imageHandle, imageMemory, 0) != VK_SUCCESS)
    {
        if (imageMemory) vkFreeMemory(device, imageMemory, nullptr);
        vkDestroyImage(device, imageHandle, nullptr);
        vkDestroyBuffer(device, staging, nullptr);
        vkFreeMemory(device, stagingMem, nullptr);
        if (error) *error = QStringLiteral("failed to allocate environment texture memory");
        return false;
    }

    VkCommandBuffer tmp = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai{};
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = commandPool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    vkAllocateCommandBuffers(device, &cbai, &tmp);
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(tmp, &beginInfo);
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = imageHandle;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(levels.size()), 0, 1 };
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(tmp, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    size_t copyOffset = 0;
    for (size_t li = 0; li < levels.size(); ++li)
    {
        VkBufferImageCopy copy{};
        copy.bufferOffset = VkDeviceSize(copyOffset);
        copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(li), 0, 1 };
        copy.imageExtent = { uint32_t(levels[li].width), uint32_t(levels[li].height), 1 };
        vkCmdCopyBufferToImage(tmp, staging, imageHandle,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        copyOffset += size_t(levels[li].bytes.size());
    }
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(tmp, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
                         1, &barrier);
    vkEndCommandBuffer(tmp);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &tmp;
    vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);
    vkFreeCommandBuffers(device, commandPool, 1, &tmp);
    vkDestroyBuffer(device, staging, nullptr);
    vkFreeMemory(device, stagingMem, nullptr);

    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = imageHandle;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_SRGB;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(levels.size()), 0, 1 };
    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(device, &vi, nullptr, &view) != VK_SUCCESS)
    {
        vkDestroyImage(device, imageHandle, nullptr);
        vkFreeMemory(device, imageMemory, nullptr);
        if (error) *error = QStringLiteral("failed to create environment texture view");
        return false;
    }
    out.image = imageHandle;
    out.memory = imageMemory;
    out.view = view;
    out.valid = true;
    return true;
}

void Preview3DVulkanRenderer::Impl::destroyEnvironmentTextures(bool includeWhite)
{
    if (device == VK_NULL_HANDLE)
        return;
    for (EnvTexture &tex : envTextures.textures)
    {
        if (tex.view) vkDestroyImageView(device, tex.view, nullptr);
        if (tex.image) vkDestroyImage(device, tex.image, nullptr);
        if (tex.memory) vkFreeMemory(device, tex.memory, nullptr);
    }
    envTextures.textures.clear();
    envTextures.materialTexture.clear();
    envTextures.valid = false;
    envTextures.signature = 0;
    envTextureCount = 0;
    if (includeWhite)
    {
        EnvTexture &white = envTextures.white;
        if (white.view) vkDestroyImageView(device, white.view, nullptr);
        if (white.image) vkDestroyImage(device, white.image, nullptr);
        if (white.memory) vkFreeMemory(device, white.memory, nullptr);
        white = EnvTexture();
        if (envTextures.sampler)
            vkDestroySampler(device, envTextures.sampler, nullptr);
        envTextures.sampler = VK_NULL_HANDLE;
    }
}

bool Preview3DVulkanRenderer::Impl::ensureEnvironmentTextures(
        const Preview3DSceneFrame &frame, QString *error)
{
    quint64 sig = 0x51a7c3d9e1f2046bULL;
    sig = hashCombine(sig, quint64(reinterpret_cast<quintptr>(frame.environmentAsset.data())));
    for (QChar ch : frame.environment.sourceHash)
        sig = hashCombine(sig, ch.unicode());
    const preview3d::ImportedModel &model = frame.environmentAsset->model;
    for (const preview3d::ImportedMaterial &mat : model.materials)
    {
        sig = hashCombine(sig, quint64(mat.textureData.size()));
        if (!mat.textureData.isEmpty())
        {
            sig = hashCombine(sig, quint64(quint8(mat.textureData.at(0))));
            sig = hashCombine(sig, quint64(quint8(mat.textureData.at(mat.textureData.size() - 1))));
        }
    }
    if (envTextures.valid && envTextures.signature == sig)
        return true;
    destroyEnvironmentTextures(false);
    QVector<QByteArray> datas;
    buildEnvironmentTextureMap(model, envTextures.materialTexture, datas);
    envTextures.textures.resize(size_t(datas.size()));
    int validCount = 0;
    for (int i = 0; i < datas.size(); ++i)
    {
        QImage image;
        if (!image.loadFromData(datas[i]))
            continue;
        QString textureError;
        if (!createEnvironmentTexture(image, envTextures.textures[size_t(i)], &textureError))
        {
            if (error) *error = textureError;
            continue;
        }
        ++validCount;
    }
    envTextureCount = validCount;
    ++envTextureUploads;
    envTextures.signature = sig;
    envTextures.valid = true;
    return true;
}

void Preview3DVulkanRenderer::Impl::destroyScreenTexture()
{
    if (device == VK_NULL_HANDLE)
        return;
    if (screenTexture.view) vkDestroyImageView(device, screenTexture.view, nullptr);
    if (screenTexture.image) vkDestroyImage(device, screenTexture.image, nullptr);
    if (screenTexture.memory) vkFreeMemory(device, screenTexture.memory, nullptr);
    screenTexture = EnvTexture();
    if (screenStagingBuffer) vkDestroyBuffer(device, screenStagingBuffer, nullptr);
    if (screenStagingMemory) vkFreeMemory(device, screenStagingMemory, nullptr);
    screenStagingBuffer = VK_NULL_HANDLE;
    screenStagingMemory = VK_NULL_HANDLE;
    screenStagingMapped = nullptr;
    screenSize = QSize();
    screenKey = 0;
    screenDirty = false;
}

bool Preview3DVulkanRenderer::Impl::createScreenTexture(const QSize &size, QString *error)
{
    destroyScreenTexture();
    const VkFormat format = VK_FORMAT_B8G8R8A8_SRGB;    // how RGB32 lies in memory
    const VkDeviceSize bytes = VkDeviceSize(size.width()) * VkDeviceSize(size.height()) * 4;

    // smaller copies of the picture are made on the GPU
    VkFormatProperties support{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &support);
    const VkFormatFeatureFlags blit = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    screenLevels = 1;
    if ((support.optimalTilingFeatures & blit) == blit)
        for (int edge = qMax(size.width(), size.height()); edge > 1; edge /= 2)
            ++screenLevels;

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = { uint32_t(size.width()), uint32_t(size.height()), 1 };
    ii.mipLevels = screenLevels;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    bool ok = vkCreateImage(device, &ii, nullptr, &screenTexture.image) == VK_SUCCESS;
    if (ok)
    {
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, screenTexture.image, &req);
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ok = alloc.memoryTypeIndex != UINT32_MAX &&
                vkAllocateMemory(device, &alloc, nullptr, &screenTexture.memory) == VK_SUCCESS &&
                vkBindImageMemory(device, screenTexture.image, screenTexture.memory, 0) == VK_SUCCESS;
    }
    if (ok)
    {
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = screenTexture.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, screenLevels, 0, 1 };
        ok = vkCreateImageView(device, &vi, nullptr, &screenTexture.view) == VK_SUCCESS;
    }
    ok = ok && createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            screenStagingBuffer, screenStagingMemory) &&
            vkMapMemory(device, screenStagingMemory, 0, bytes, 0, &screenStagingMapped) == VK_SUCCESS;
    if (!ok)
    {
        destroyScreenTexture();
        if (error) *error = QStringLiteral("failed to create the texture of the screens");
        return false;
    }
    screenSize = size;
    return true;
}

bool Preview3DVulkanRenderer::Impl::uploadScreens(const Preview3DSceneFrame &frame, QString *error)
{
    screenVertexCount = 0;
    if (frame.screens.isEmpty() || frame.screenPicture.isNull())
        return true;
    if (frame.screenPicture.cacheKey() != screenKey || screenTexture.image == VK_NULL_HANDLE)
    {
        QImage picture = frame.screenPicture;
        if (qMax(picture.width(), picture.height()) > maxTextureSize)
            picture = picture.scaled(maxTextureSize, maxTextureSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (picture.format() != QImage::Format_RGB32)
            picture = picture.convertToFormat(QImage::Format_RGB32);
        if (picture.size() != screenSize && !createScreenTexture(picture.size(), error))
            return false;
        const size_t line = size_t(picture.width()) * 4;
        for (int y = 0; y < picture.height(); ++y)
            memcpy(static_cast<char *>(screenStagingMapped) + size_t(y) * line, picture.constScanLine(y), line);
        screenKey = frame.screenPicture.cacheKey();
        screenDirty = true;
    }

    std::vector<P3DVertex> verts;
    for (const Preview3DScreenSnapshot &screen : frame.screens)
    {
        const QVector3D *c = screen.corners;
        const QVector3D normal = QVector3D::crossProduct(c[3] - c[0], c[1] - c[0]).normalized();
        for (int i : { 0, 3, 2, 0, 2, 1 })
            appendVert(verts, c[i], normal, QVector4D(1, 1, 1, 1),
                       QVector2D(float(i == 1 || i == 2 ? screen.part.right() : screen.part.left()),
                                 float(i >= 2 ? screen.part.bottom() : screen.part.top())));
    }
    if (!uploadVertices(screenBuffer, verts, false))
    {
        if (error) *error = QStringLiteral("failed to upload the screens");
        return false;
    }
    screenVertexCount = int(verts.size());
    return true;
}

void Preview3DVulkanRenderer::Impl::copyScreenPicture(VkCommandBuffer cmd)
{
    auto change = [&](uint32_t level, uint32_t count, VkImageLayout from, VkImageLayout to,
                      VkAccessFlags before, VkAccessFlags after,
                      VkPipelineStageFlags first, VkPipelineStageFlags second)
    {
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.srcAccessMask = before;
        barrier.dstAccessMask = after;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = screenTexture.image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, level, count, 0, 1 };
        vkCmdPipelineBarrier(cmd, first, second, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    };
    // the old picture is not needed any more, so its layout does not matter
    change(0, screenLevels, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
           0, VK_ACCESS_TRANSFER_WRITE_BIT,
           ReadStages, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    copy.imageExtent = { uint32_t(screenSize.width()), uint32_t(screenSize.height()), 1 };
    vkCmdCopyBufferToImage(cmd, screenStagingBuffer, screenTexture.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    int w = screenSize.width(), h = screenSize.height();
    for (uint32_t level = 1; level < screenLevels; ++level)
    {
        change(level - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
               VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit blit{};
        blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1 };
        blit.srcOffsets[1] = { w, h, 1 };
        w = qMax(1, w / 2);
        h = qMax(1, h / 2);
        blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
        blit.dstOffsets[1] = { w, h, 1 };
        vkCmdBlitImage(cmd, screenTexture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       screenTexture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    }
    if (screenLevels > 1)
        change(0, screenLevels - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
               VK_PIPELINE_STAGE_TRANSFER_BIT, ReadStages);
    change(screenLevels - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
           VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
           VK_PIPELINE_STAGE_TRANSFER_BIT, ReadStages);
    screenDirty = false;
}

bool Preview3DVulkanRenderer::Impl::createInstance(QString *error)
{
    uint32_t loaderVersion = VK_API_VERSION_1_0;
    vkEnumerateInstanceVersion(&loaderVersion);
    if (loaderVersion < VK_API_VERSION_1_2)
    {
        if (error) *error = QStringLiteral("Vulkan 1.2 or newer is required (loader %1.%2)")
                .arg(VK_VERSION_MAJOR(loaderVersion)).arg(VK_VERSION_MINOR(loaderVersion));
        return false;
    }

    QFile marker(QSettings().fileName());
    Q_UNUSED(marker);

    std::vector<const char *> layers;
    std::vector<const char *> extensions;
    const bool wantValidation = qEnvironmentVariableIsSet("QLC_PREVIEW3D_VULKAN_VALIDATION");
    if (wantValidation)
    {
        uint32_t layerCount = 0;
        vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
        std::vector<VkLayerProperties> available(layerCount);
        vkEnumerateInstanceLayerProperties(&layerCount, available.data());
        for (const VkLayerProperties &lp : available)
        {
            if (strcmp(lp.layerName, "VK_LAYER_KHRONOS_validation") == 0)
            {
                layers.push_back("VK_LAYER_KHRONOS_validation");
                break;
            }
        }
    }

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "QLC+ 3D Preview";
    app.applicationVersion = 421;
    app.pEngineName = "QLC+ Preview3D Vulkan";
    app.engineVersion = 2;
    app.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    info.enabledLayerCount = uint32_t(layers.size());
    info.ppEnabledLayerNames = layers.empty() ? nullptr : layers.data();
    info.enabledExtensionCount = 0;
    VkResult res = vkCreateInstance(&info, nullptr, &instance);
    if (res != VK_SUCCESS)
        return checkVk(res, "vkCreateInstance", error);
    return true;
}

bool Preview3DVulkanRenderer::Impl::createDevice(QString *error)
{
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (count == 0)
    {
        if (error) *error = QStringLiteral("No Vulkan physical devices found");
        return false;
    }
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance, &count, devices.data());

    int bestScore = -1;
    VkPhysicalDevice best = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties bestProps{};
    for (VkPhysicalDevice dev : devices)
    {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(dev, &props);
        if (props.apiVersion < VK_API_VERSION_1_2)
            continue;
        int score = 0;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            score += 1000;
        else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
            score += 100;
        score += int(props.limits.maxImageDimension2D / 1000);
        if (score > bestScore)
        {
            bestScore = score;
            best = dev;
            bestProps = props;
        }
    }
    if (best == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("No Vulkan 1.2 capable physical device found");
        return false;
    }
    physicalDevice = best;
    deviceName = QString::fromUtf8(bestProps.deviceName);
    maxTextureSize = int(qMin(bestProps.limits.maxImageDimension2D, 16384u));
    apiVersionText = QStringLiteral("%1.%2.%3")
            .arg(VK_VERSION_MAJOR(bestProps.apiVersion))
            .arg(VK_VERSION_MINOR(bestProps.apiVersion))
            .arg(VK_VERSION_PATCH(bestProps.apiVersion));
    quint32 driverVersion = 0;
    if (bestProps.vendorID == 0x10DE) // NVIDIA
    {
        driverVersion = (bestProps.driverVersion >> 22) & 0x3ff;
        driverName = QStringLiteral("NVIDIA %1.%2").arg(driverVersion)
                .arg((bestProps.driverVersion >> 14) & 0xff);
    }
    else if (bestProps.vendorID == 0x1002 || bestProps.vendorID == 0x1022)
    {
        driverName = QStringLiteral("AMD RADV %1.%2.%3")
                .arg((bestProps.driverVersion >> 22) & 0x3ff)
                .arg((bestProps.driverVersion >> 12) & 0x3ff)
                .arg(bestProps.driverVersion & 0xfff);
    }
    else
    {
        driverName = QStringLiteral("driver %1").arg(bestProps.driverVersion);
    }

    uint32_t extCount = 0;
    vkEnumerateDeviceExtensionProperties(best, nullptr, &extCount, nullptr);
    std::vector<VkExtensionProperties> extProps(extCount);
    vkEnumerateDeviceExtensionProperties(best, nullptr, &extCount, extProps.data());
    auto hasExt = [&extProps](const char *name) {
        for (const VkExtensionProperties &ep : extProps)
            if (strcmp(ep.extensionName, name) == 0)
                return true;
        return false;
    };

    std::vector<const char *> deviceExtensions;
    if (hasExt(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
        hasExt(VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
        hasExt(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME))
    {
        deviceExtensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
        deviceExtensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
        accelerationStructure = true;
        rayQuery = true;
    }
    if (hasExt(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME))
        deviceExtensions.push_back(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME);

    VkPhysicalDeviceFeatures2 features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    VkPhysicalDeviceVulkan12Features vk12{};
    vk12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    VkPhysicalDeviceRayQueryFeaturesKHR rqFeatures{};
    rqFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR asFeatures{};
    asFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    features.pNext = &vk12;
    vk12.pNext = &asFeatures;
    asFeatures.pNext = &rqFeatures;
    vkGetPhysicalDeviceFeatures2(best, &features);

    bufferDeviceAddress = vk12.bufferDeviceAddress != VK_FALSE;
    rayQuery = rayQuery && rqFeatures.rayQuery != VK_FALSE;
    accelerationStructure = accelerationStructure && asFeatures.accelerationStructure != VK_FALSE &&
                            vk12.bufferDeviceAddress != VK_FALSE;
    if (!accelerationStructure)
        rayQuery = false;

    VkPhysicalDeviceFeatures2 enable{};
    enable.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    VkPhysicalDeviceVulkan12Features enable12{};
    enable12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    enable12.bufferDeviceAddress = bufferDeviceAddress ? VK_TRUE : VK_FALSE;
    enable12.descriptorIndexing = VK_TRUE;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR enableAs{};
    enableAs.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    enableAs.accelerationStructure = accelerationStructure ? VK_TRUE : VK_FALSE;
    VkPhysicalDeviceRayQueryFeaturesKHR enableRq{};
    enableRq.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    enableRq.rayQuery = rayQuery ? VK_TRUE : VK_FALSE;
    enable.pNext = &enable12;
    enable12.pNext = &enableAs;
    enableAs.pNext = &enableRq;

    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(best, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(best, &familyCount, families.data());
    for (uint32_t i = 0; i < familyCount; ++i)
    {
        if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
            (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT))
        {
            queueFamily = i;
            break;
        }
    }
    if (queueFamily == UINT32_MAX && familyCount > 0)
        queueFamily = 0;

    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.pNext = &enable;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = uint32_t(deviceExtensions.size());
    dci.ppEnabledExtensionNames = deviceExtensions.empty() ? nullptr : deviceExtensions.data();
    VkResult res = vkCreateDevice(best, &dci, nullptr, &device);
    if (!checkVk(res, "vkCreateDevice", error))
        return false;
    vkGetDeviceQueue(device, queueFamily, 0, &queue);
    vkGetPhysicalDeviceMemoryProperties(best, &memProps);
    if (accelerationStructure)
    {
        pCreateAS = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(
                    vkGetDeviceProcAddr(device, "vkCreateAccelerationStructureKHR"));
        pDestroyAS = reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(
                    vkGetDeviceProcAddr(device, "vkDestroyAccelerationStructureKHR"));
        pGetASBuildSizes = reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(
                    vkGetDeviceProcAddr(device, "vkGetAccelerationStructureBuildSizesKHR"));
        pCmdBuildAS = reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(
                    vkGetDeviceProcAddr(device, "vkCmdBuildAccelerationStructuresKHR"));
        pGetASDeviceAddress = reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(
                    vkGetDeviceProcAddr(device, "vkGetAccelerationStructureDeviceAddressKHR"));
        if (!pCreateAS || !pDestroyAS || !pGetASBuildSizes || !pCmdBuildAS || !pGetASDeviceAddress)
            accelerationStructure = false;
    }
    return true;
}

bool Preview3DVulkanRenderer::Impl::createCommands(QString *error)
{
    VkCommandPoolCreateInfo cpi{};
    cpi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpi.queueFamilyIndex = queueFamily;
    if (!checkVk(vkCreateCommandPool(device, &cpi, nullptr, &commandPool),
                 "vkCreateCommandPool", error))
        return false;
    VkCommandBufferAllocateInfo cbai{};
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = commandPool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    if (!checkVk(vkAllocateCommandBuffers(device, &cbai, &commandBuffer),
                 "vkAllocateCommandBuffers", error))
        return false;
    VkFenceCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    if (!checkVk(vkCreateFence(device, &fci, nullptr, &fence), "vkCreateFence", error))
        return false;
    VkQueryPoolCreateInfo qpci{};
    qpci.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    qpci.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qpci.queryCount = uint32_t(MaxMarks);
    if (vkCreateQueryPool(device, &qpci, nullptr, &queryPool) == VK_SUCCESS)
        timestamps = true;
    VkPipelineCacheCreateInfo pcci{};
    pcci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    vkCreatePipelineCache(device, &pcci, nullptr, &pipelineCache);
    return true;
}

bool Preview3DVulkanRenderer::Impl::loadExternalDevice(
        const Preview3DExternalVulkan &context, QString *error)
{
    if (context.instance == nullptr || context.physicalDevice == nullptr ||
        context.device == nullptr || context.queue == nullptr)
    {
        if (error) *error = QStringLiteral("invalid external Vulkan context");
        return false;
    }
    if (initialized)
        return true;
    instance = static_cast<VkInstance>(context.instance);
    physicalDevice = static_cast<VkPhysicalDevice>(context.physicalDevice);
    device = static_cast<VkDevice>(context.device);
    queue = static_cast<VkQueue>(context.queue);
    queueFamily = context.queueFamily;
    ownsInstance = false;
    ownsDevice = false;
    initialized = false;
    deviceLost = false;

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    deviceName = QString::fromUtf8(props.deviceName);
    maxTextureSize = int(qMin(props.limits.maxImageDimension2D, 16384u));
    apiVersionText = QStringLiteral("%1.%2.%3")
            .arg(VK_VERSION_MAJOR(props.apiVersion))
            .arg(VK_VERSION_MINOR(props.apiVersion))
            .arg(VK_VERSION_PATCH(props.apiVersion));
    if (props.vendorID == 0x10DE)
    {
        driverName = QStringLiteral("NVIDIA %1.%2")
                .arg((props.driverVersion >> 22) & 0x3ff)
                .arg((props.driverVersion >> 14) & 0xff);
    }
    else if (props.vendorID == 0x1002 || props.vendorID == 0x1022)
    {
        driverName = QStringLiteral("AMD RADV %1.%2.%3")
                .arg((props.driverVersion >> 22) & 0x3ff)
                .arg((props.driverVersion >> 12) & 0x3ff)
                .arg(props.driverVersion & 0xfff);
    }
    else
    {
        driverName = QStringLiteral("driver %1").arg(props.driverVersion);
    }
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);

    accelerationStructure = context.accelerationStructure;
    rayQuery = context.rayQuery;
    bufferDeviceAddress = context.bufferDeviceAddress;
    if (accelerationStructure)
    {
        pCreateAS = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(
                    vkGetDeviceProcAddr(device, "vkCreateAccelerationStructureKHR"));
        pDestroyAS = reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(
                    vkGetDeviceProcAddr(device, "vkDestroyAccelerationStructureKHR"));
        pGetASBuildSizes = reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(
                    vkGetDeviceProcAddr(device, "vkGetAccelerationStructureBuildSizesKHR"));
        pCmdBuildAS = reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(
                    vkGetDeviceProcAddr(device, "vkCmdBuildAccelerationStructuresKHR"));
        pGetASDeviceAddress = reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(
                    vkGetDeviceProcAddr(device, "vkGetAccelerationStructureDeviceAddressKHR"));
        if (!pCreateAS || !pDestroyAS || !pGetASBuildSizes || !pCmdBuildAS || !pGetASDeviceAddress)
        {
            accelerationStructure = false;
            rayQuery = false;
        }
    }
    if (!createCommands(error))
        return false;
    return true;
}// --- creation ------------------------------------------------------------

VkRenderPass Preview3DVulkanRenderer::Impl::makeTonePass(VkFormat format, VkImageLayout finalLayout) const
{
    VkAttachmentDescription color{};
    color.format = format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.finalLayout = finalLayout;
    const VkAttachmentReference ref{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].srcStageMask = deps[0].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    deps[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    deps[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    deps[1] = deps[0];
    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &color;
    info.subpassCount = 1;
    info.pSubpasses = &sub;
    info.dependencyCount = 2;
    info.pDependencies = deps;
    VkRenderPass pass = VK_NULL_HANDLE;
    vkCreateRenderPass(device, &info, nullptr, &pass);
    return pass;
}

namespace
{

/** What all pipelines of the renderer have in common. */
struct PipelineState
{
    VkPipelineShaderStageCreateInfo stages[2]{};
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    VkPipelineViewportStateCreateInfo viewport{};
    VkPipelineRasterizationStateCreateInfo raster{};
    VkPipelineMultisampleStateCreateInfo samples{};
    VkPipelineDepthStencilStateCreateInfo depth{};
    VkPipelineColorBlendAttachmentState blend{};
    VkPipelineColorBlendStateCreateInfo blending{};
    VkDynamicState dynamic[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamics{};
    VkPipelineVertexInputStateCreateInfo input{};
    VkGraphicsPipelineCreateInfo info{};

    PipelineState(VkShaderModule vert, VkShaderModule frag, VkPipelineLayout layout, VkRenderPass pass)
    {
        for (int i = 0; i < 2; ++i)
        {
            stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[i].module = i == 0 ? vert : frag;
            stages[i].pName = "main";
        }
        input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewport.viewportCount = viewport.scissorCount = 1;
        raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.0f;
        samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        blend.colorWriteMask = 0xF;
        // colours are premultiplied everywhere
        blend.srcColorBlendFactor = blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        blending.attachmentCount = 1;
        blending.pAttachments = &blend;
        dynamics.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamics.dynamicStateCount = 2;
        dynamics.pDynamicStates = dynamic;
        info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &blending;
        info.pDynamicState = &dynamics;
        info.layout = layout;
        info.renderPass = pass;
    }
    PipelineState(const PipelineState &) = delete;

    VkPipeline create(VkDevice device, VkPipelineCache cache) const
    {
        VkPipeline pipeline = VK_NULL_HANDLE;
        if (stages[0].module == VK_NULL_HANDLE || stages[1].module == VK_NULL_HANDLE ||
            vkCreateGraphicsPipelines(device, cache, 1, &info, nullptr, &pipeline) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        return pipeline;
    }
};

} // namespace

VkPipeline Preview3DVulkanRenderer::Impl::makeTonePipeline(VkRenderPass pass) const
{
    const VkShaderModule vert = gpu.shader(p3d_fullscreen_vert, sizeof(p3d_fullscreen_vert));
    const VkShaderModule frag = gpu.shader(p3d_tonemap_frag, sizeof(p3d_tonemap_frag));
    const VkPipeline pipeline = PipelineState(vert, frag, toneLayout, pass).create(device, pipelineCache);
    if (vert) vkDestroyShaderModule(device, vert, nullptr);
    if (frag) vkDestroyShaderModule(device, frag, nullptr);
    return pipeline;
}

VkPipeline Preview3DVulkanRenderer::Impl::makeScenePipeline(
        VkShaderModule vert, VkShaderModule frag, VkRenderPass pass,
        VkPrimitiveTopology topology, bool depthWrite, bool blend) const
{
    const VkVertexInputBindingDescription binding{ 0, sizeof(P3DVertex), VK_VERTEX_INPUT_RATE_VERTEX };
    const VkVertexInputAttributeDescription attributes[6] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(P3DVertex, pos) },
        { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(P3DVertex, normal) },
        { 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(P3DVertex, color) },
        { 3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(P3DVertex, uv) },
        { 4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(P3DVertex, material) },
        { 5, 0, VK_FORMAT_R32_SFLOAT, offsetof(P3DVertex, envMask) }
    };
    PipelineState state(vert, frag, passes.pipelineLayout(), pass);
    state.input.vertexBindingDescriptionCount = 1;
    state.input.pVertexBindingDescriptions = &binding;
    state.input.vertexAttributeDescriptionCount = 6;
    state.input.pVertexAttributeDescriptions = attributes;
    state.assembly.topology = topology;
    state.samples.rasterizationSamples = ScenePasses::Samples;
    state.depth.depthTestEnable = VK_TRUE;
    state.depth.depthWriteEnable = depthWrite;
    state.blend.blendEnable = blend;
    return state.create(device, pipelineCache);
}

bool Preview3DVulkanRenderer::Impl::createScenePipelines(QString *error)
{
    const VkShaderModule vert = gpu.shader(p3d_preview3d_vert, sizeof(p3d_preview3d_vert));
    const VkShaderModule surface = gpu.shader(p3d_gbuffer_frag, sizeof(p3d_gbuffer_frag));
    const VkShaderModule frag = gpu.shader(p3d_preview3d_frag, sizeof(p3d_preview3d_frag));
    const VkShaderModule traced = rayQuery
            ? gpu.shader(p3d_preview3d_rt_frag, sizeof(p3d_preview3d_rt_frag)) : VK_NULL_HANDLE;
    const VkShaderModule screen = gpu.shader(p3d_screen_frag, sizeof(p3d_screen_frag));
    const VkShaderModule plainVert = gpu.shader(p3d_unlit_vert, sizeof(p3d_unlit_vert));
    const VkShaderModule plainFrag = gpu.shader(p3d_unlit_frag, sizeof(p3d_unlit_frag));
    const VkPrimitiveTopology triangles = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkRenderPass scene = passes.scenePass();
    surfacePipeline = makeScenePipeline(vert, surface, passes.surfacePass(), triangles, true, false);
    opaquePipeline[0] = makeScenePipeline(vert, frag, scene, triangles, true, false);
    blendPipeline[0] = makeScenePipeline(vert, frag, scene, triangles, false, true);
    if (traced != VK_NULL_HANDLE)
    {
        opaquePipeline[1] = makeScenePipeline(vert, traced, scene, triangles, true, false);
        blendPipeline[1] = makeScenePipeline(vert, traced, scene, triangles, false, true);
    }
    screenPipeline = makeScenePipeline(vert, screen, scene, triangles, true, false);
    linePipeline = makeScenePipeline(plainVert, plainFrag, scene, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, false, true);
    conePipeline = makeScenePipeline(plainVert, plainFrag, scene, triangles, false, true);
    for (VkShaderModule module : { vert, surface, frag, traced, screen, plainVert, plainFrag })
        if (module) vkDestroyShaderModule(device, module, nullptr);
    if (!surfacePipeline || !opaquePipeline[0] || !blendPipeline[0] || !screenPipeline ||
        !linePipeline || !conePipeline || (rayQuery && (!opaquePipeline[1] || !blendPipeline[1])))
    {
        if (error) *error = QStringLiteral("failed to create the scene pipelines");
        return false;
    }
    return true;
}

bool Preview3DVulkanRenderer::Impl::createResources(QString *error)
{
    rayQuery = rayQuery && accelerationStructure;
    accelerationStructure = rayQuery;
    for (VkFormat format : { VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT })
    {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &props);
        depthFormat = format;
        if ((props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) &&
            (props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT))
            break;
    }
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    timestampPeriod = double(props.limits.timestampPeriod);
    if (rayQuery)
    {
        VkPhysicalDeviceAccelerationStructurePropertiesKHR as{};
        as.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR;
        VkPhysicalDeviceProperties2 all{};
        all.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        all.pNext = &as;
        vkGetPhysicalDeviceProperties2(physicalDevice, &all);
        scratchAlignment = qMax<VkDeviceSize>(1, as.minAccelerationStructureScratchOffsetAlignment);
    }

    gpu.device = device;
    gpu.queue = queue;
    gpu.commandPool = commandPool;
    gpu.pipelineCache = pipelineCache;
    gpu.memory = memProps;
    gpu.rayTracing = rayQuery;
    if (!passes.create(gpu, depthFormat, error) ||
        !uiPass.create(gpu, depthFormat, passes.sceneLayout(), error) || !createScenePipelines(error))
        return false;

    auto sampler = [this](VkSampler &out, VkSamplerAddressMode mode)
    {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        si.addressModeU = si.addressModeV = si.addressModeW = mode;
        si.maxLod = VK_LOD_CLAMP_NONE;
        return vkCreateSampler(device, &si, nullptr, &out) == VK_SUCCESS;
    };
    QImage white(1, 1, QImage::Format_RGBA8888);
    white.fill(Qt::white);
    if (!sampler(envTextures.sampler, VK_SAMPLER_ADDRESS_MODE_REPEAT) ||
        !sampler(screenSampler, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE) ||
        !createEnvironmentTexture(white, envTextures.white, error))
        return false;

    // tone mapping
    VkDescriptorSetLayoutBinding bindings[4]{};
    for (uint32_t i = 0; i < 4; ++i)
        bindings[i] = { i, i == 1 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                        1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo dsl{};
    dsl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl.bindingCount = 4;
    dsl.pBindings = bindings;
    if (!checkVk(vkCreateDescriptorSetLayout(device, &dsl, nullptr, &toneSetLayout), "vkCreateDescriptorSetLayout", error))
        return false;
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &toneSetLayout;
    if (!checkVk(vkCreatePipelineLayout(device, &pl, nullptr, &toneLayout), "vkCreatePipelineLayout", error))
        return false;
    const VkDescriptorPoolSize sizes[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 },
                                            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 } };
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = 1;
    pool.poolSizeCount = 2;
    pool.pPoolSizes = sizes;
    if (!checkVk(vkCreateDescriptorPool(device, &pool, nullptr, &tonePool), "vkCreateDescriptorPool", error))
        return false;
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = tonePool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &toneSetLayout;
    if (!checkVk(vkAllocateDescriptorSets(device, &ai, &toneSet), "vkAllocateDescriptorSets", error))
        return false;
    outputPass = makeTonePass(VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    if (outputPass != VK_NULL_HANDLE)
        outputPipeline = makeTonePipeline(outputPass);
    if (!gpu.create(toneUniforms, sizeof(P3DToneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true) ||
        outputPipeline == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("failed to create the tone mapping");
        return false;
    }
    clock.start();
    return true;
}

void Preview3DVulkanRenderer::Impl::destroyDeviceObjects()
{
    if (device == VK_NULL_HANDLE)
        return;
    vkDeviceWaitIdle(device);
    if (gpu.device != VK_NULL_HANDLE)
    {
        destroy(staticBlas);
        destroy(fixtureBlas);
        destroy(tlas);
        for (GpuBuffer *b : { &staticBuffer, &fixtureBuffer, &blendBuffer, &lineBuffer, &coneBuffer,
                              &screenBuffer, &instanceBuffer, &toneUniforms, &outputRead })
            gpu.destroy(*b);
        gpu.destroy(outputImage);
    }
    for (TargetView &tv : targetViews)
    {
        if (tv.framebuffer) vkDestroyFramebuffer(device, tv.framebuffer, nullptr);
        if (tv.view) vkDestroyImageView(device, tv.view, nullptr);
    }
    targetViews.clear();
    destroyEnvironmentTextures(true);
    destroyScreenTexture();
    if (screenSampler) vkDestroySampler(device, screenSampler, nullptr);
    screenSampler = VK_NULL_HANDLE;
    if (outputFramebuffer) vkDestroyFramebuffer(device, outputFramebuffer, nullptr);
    outputFramebuffer = VK_NULL_HANDLE;
    for (VkPipeline *p : { &surfacePipeline, &opaquePipeline[0], &opaquePipeline[1], &blendPipeline[0],
                           &blendPipeline[1], &screenPipeline, &linePipeline, &conePipeline,
                           &outputPipeline, &externalPipeline })
    {
        if (*p) vkDestroyPipeline(device, *p, nullptr);
        *p = VK_NULL_HANDLE;
    }
    for (VkRenderPass *p : { &outputPass, &externalPass })
    {
        if (*p) vkDestroyRenderPass(device, *p, nullptr);
        *p = VK_NULL_HANDLE;
    }
    externalFormat = VK_FORMAT_UNDEFINED;
    if (toneLayout) vkDestroyPipelineLayout(device, toneLayout, nullptr);
    if (tonePool) vkDestroyDescriptorPool(device, tonePool, nullptr);
    if (toneSetLayout) vkDestroyDescriptorSetLayout(device, toneSetLayout, nullptr);
    toneLayout = VK_NULL_HANDLE;
    tonePool = VK_NULL_HANDLE;
    toneSetLayout = VK_NULL_HANDLE;
    uiPass.destroy();
    passes.destroy();
    gpu = GpuDevice();
    if (pipelineCache) vkDestroyPipelineCache(device, pipelineCache, nullptr);
    if (queryPool) vkDestroyQueryPool(device, queryPool, nullptr);
    if (fence) vkDestroyFence(device, fence, nullptr);
    if (commandPool) vkDestroyCommandPool(device, commandPool, nullptr);
    pipelineCache = VK_NULL_HANDLE;
    queryPool = VK_NULL_HANDLE;
    fence = VK_NULL_HANDLE;
    commandPool = VK_NULL_HANDLE;
    if (ownsDevice)
        vkDestroyDevice(device, nullptr);
    device = VK_NULL_HANDLE;
    staticValid = fixtureValid = false;
    rayQuery = accelerationStructure = false;
    timestamps = false;
}

// --- targets -------------------------------------------------------------

bool Preview3DVulkanRenderer::Impl::ensureOutput(int width, int height, QString *error)
{
    if (outputFramebuffer != VK_NULL_HANDLE && int(outputImage.extent.width) == width &&
        int(outputImage.extent.height) == height)
        return true;
    if (outputFramebuffer) vkDestroyFramebuffer(device, outputFramebuffer, nullptr);
    outputFramebuffer = VK_NULL_HANDLE;
    bool ok = gpu.create(outputImage, uint32_t(width), uint32_t(height), VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    gpu.destroy(outputRead);
    if (ok)
    {
        // read by the CPU: cached memory is many times faster here
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = VkDeviceSize(width) * VkDeviceSize(height) * 4;
        info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        ok = vkCreateBuffer(device, &info, nullptr, &outputRead.buffer) == VK_SUCCESS;
        VkMemoryRequirements req{};
        if (ok)
            vkGetBufferMemoryRequirements(device, outputRead.buffer, &req);
        const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = gpu.memoryType(req.memoryTypeBits, host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (alloc.memoryTypeIndex == UINT32_MAX)
            alloc.memoryTypeIndex = gpu.memoryType(req.memoryTypeBits, host);
        ok = ok && alloc.memoryTypeIndex != UINT32_MAX &&
             vkAllocateMemory(device, &alloc, nullptr, &outputRead.memory) == VK_SUCCESS &&
             vkBindBufferMemory(device, outputRead.buffer, outputRead.memory, 0) == VK_SUCCESS &&
             vkMapMemory(device, outputRead.memory, 0, VK_WHOLE_SIZE, 0, &outputRead.mapped) == VK_SUCCESS;
        outputRead.size = info.size;
    }
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = outputPass;
    fb.attachmentCount = 1;
    fb.pAttachments = &outputImage.view;
    fb.width = uint32_t(width);
    fb.height = uint32_t(height);
    fb.layers = 1;
    if (!ok || vkCreateFramebuffer(device, &fb, nullptr, &outputFramebuffer) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("failed to create the output picture");
        return false;
    }
    return true;
}

bool Preview3DVulkanRenderer::Impl::ensureExternal(VkFormat format, QString *error)
{
    if (externalPipeline != VK_NULL_HANDLE && externalFormat == format)
        return true;
    if (externalPipeline) vkDestroyPipeline(device, externalPipeline, nullptr);
    if (externalPass) vkDestroyRenderPass(device, externalPass, nullptr);
    externalPipeline = VK_NULL_HANDLE;
    for (TargetView &tv : targetViews)
    {
        if (tv.framebuffer) vkDestroyFramebuffer(device, tv.framebuffer, nullptr);
        if (tv.view) vkDestroyImageView(device, tv.view, nullptr);
    }
    targetViews.clear();
    externalPass = makeTonePass(format, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (externalPass != VK_NULL_HANDLE)
        externalPipeline = makeTonePipeline(externalPass);
    if (externalPipeline == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("failed to create OpenXR target tone map pipeline");
        return false;
    }
    externalFormat = format;
    return true;
}

VkFramebuffer Preview3DVulkanRenderer::Impl::targetFramebuffer(
        const Preview3DRenderTarget &target, QString *error)
{
    const VkImage image = static_cast<VkImage>(target.image);
    for (const TargetView &tv : targetViews)
        if (tv.image == image && tv.width == target.width && tv.height == target.height)
            return tv.framebuffer;
    TargetView tv;
    tv.image = image;
    tv.width = target.width;
    tv.height = target.height;
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VkFormat(target.format);
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = externalPass;
    fb.attachmentCount = 1;
    fb.width = uint32_t(target.width);
    fb.height = uint32_t(target.height);
    fb.layers = 1;
    if (vkCreateImageView(device, &vi, nullptr, &tv.view) == VK_SUCCESS)
    {
        fb.pAttachments = &tv.view;
        if (vkCreateFramebuffer(device, &fb, nullptr, &tv.framebuffer) == VK_SUCCESS)
        {
            targetViews.push_back(tv);
            return tv.framebuffer;
        }
        vkDestroyImageView(device, tv.view, nullptr);
    }
    if (error) *error = QStringLiteral("failed to create OpenXR target framebuffer");
    return VK_NULL_HANDLE;
}

// --- quality -------------------------------------------------------------

void Preview3DVulkanRenderer::Impl::chooseTier(const Preview3DSceneFrame &frame)
{
    Q_UNUSED(frame);
    if (requestedTier != Tier::Auto)
        return;
    if (!rayQuery || autoSteps >= 2)
        activeTier = Tier::Raster;
    else
        activeTier = autoSteps == 1 ? Tier::RtReduced : Tier::RtHw;
}

void Preview3DVulkanRenderer::Impl::updateAutoTier(double budgetMs)
{
    if (requestedTier != Tier::Auto || lastGpuMs <= 0.0)
        return;
    // Single slow frames happen (another program, a new song). Only a card that
    // stays behind gets less work, one step at a time.
    slowFrames = lastGpuMs > budgetMs ? slowFrames + 1 : qMax(0, slowFrames - 2);
    if (slowFrames >= 45 && autoSteps < 2)
    {
        ++autoSteps;
        slowFrames = 0;
    }
}

// --- scene data ----------------------------------------------------------

bool Preview3DVulkanRenderer::Impl::uploadVertices(GpuBuffer &buffer, const std::vector<P3DVertex> &verts, bool traced)
{
    if (verts.empty())
        return true;
    VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (traced)
        usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (traced && rayQuery)
        usage |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    const size_t bytes = verts.size() * sizeof(P3DVertex);
    if (!gpu.reserve(buffer, bytes, usage, true))
        return false;
    memcpy(buffer.mapped, verts.data(), bytes);
    return true;
}

bool Preview3DVulkanRenderer::Impl::uploadScene(const Preview3DSceneFrame &frame, QString *error)
{
    if (environmentActive(frame))
    {
        if (!ensureEnvironmentTextures(frame, error))
            return false;
    }
    else if (envTextures.valid)
        destroyEnvironmentTextures(false);

    bool ok = true;
    const quint64 staticKey = SceneGeometry::staticSignature(frame);
    if (!staticValid || staticKey != staticSignature)
    {
        std::vector<P3DVertex> blended;
        SceneGeometry::buildStatic(frame, envTextures.materialTexture, scratch, blended, envTriangleCount);
        ok = uploadVertices(staticBuffer, scratch, true) && uploadVertices(blendBuffer, blended, false);
        staticVertexCount = int(scratch.size());
        blendVertexCount = int(blended.size());
        staticSignature = staticKey;
        staticValid = ok;
        ++staticUploads;
        // another scene may be easier or harder for the card
        slowFrames = 0;
    }
    quint64 shape = 0, look = 0;
    SceneGeometry::fixtureSignatures(frame, shape, look);
    if (!fixtureValid || look != fixtureLook)
    {
        SceneGeometry::buildFixtures(frame, scratch);
        ok = ok && uploadVertices(fixtureBuffer, scratch, true);
        fixtureVertexCount = int(scratch.size());
        fixtureLook = look;
        fixtureShape = shape;
        fixtureValid = ok;
    }
    if (!ok)
    {
        if (error) *error = QStringLiteral("failed to upload the scene geometry");
        return false;
    }
    if (!uploadScreens(frame, error))
        return false;

    const std::vector<SceneLight> lights = SceneGeometry::buildLights(
                frame, [this](const QString &path) { return passes.goboLayer(path); });
    lampCount = int(lights.size());
    passes.setLights(lights);
    passes.setSmoke(frame);

    SceneGeometry::buildLines(frame, scratch);
    lineVertexCount = int(scratch.size());
    ok = uploadVertices(lineBuffer, scratch, false);
    // Beams come from the lamps, as light in the fog. Only a beam without any
    // lamp in the scene is still drawn as a cone.
    coneVertexCount = 0;
    if (lights.empty() && !frame.beams.isEmpty() && frame.showBeams)
    {
        SceneGeometry::buildCones(frame, scratch);
        coneVertexCount = int(scratch.size());
        ok = ok && uploadVertices(coneBuffer, scratch, false);
    }
    if (!ok && error) *error = QStringLiteral("failed to upload lines and cones");
    return ok;
}

void Preview3DVulkanRenderer::Impl::setView(const Preview3DSceneFrame &frame, int slot, bool stereo)
{
    QMatrix4x4 view;
    view.lookAt(frame.eye, frame.target, frame.up.normalized());
    const int width = passes.width(), height = passes.height();
    const double aspect = height > 0 ? double(width) / double(height) : 1.0;
    const double nearP = qMax(0.01, double(frame.nearPlane));
    const double farP = 1000.0;
    QMatrix4x4 proj;
    const double tanL = qTan(qBound(-1.5, double(frame.fovLeft), 1.5));
    const double tanR = qTan(qBound(-1.5, double(frame.fovRight), 1.5));
    const double tanU = qTan(qBound(-1.5, double(frame.fovUp), 1.5));
    const double tanD = qTan(qBound(-1.5, double(frame.fovDown), 1.5));
    if (frame.asymmetricFov && tanR > tanL + 1e-4 && tanU > tanD + 1e-4)
    {
        proj(0, 0) = float(2.0 / (tanR - tanL));
        proj(0, 2) = float((tanR + tanL) / (tanR - tanL));
        proj(1, 1) = float(-2.0 / (tanU - tanD));
        proj(1, 2) = float(-(tanU + tanD) / (tanU - tanD));
    }
    else
    {
        const double f = 1.0 / qTan(qBound(0.1, double(frame.fovY), 3.0) * 0.5);
        proj(0, 0) = float(f / aspect);
        proj(1, 1) = float(-f);
    }
    proj(2, 2) = float(-farP / (farP - nearP));
    proj(2, 3) = float(-farP * nearP / (farP - nearP));
    proj(3, 2) = -1.0f;
    proj(3, 3) = 0.0f;

    SceneUniforms u{};
    const bool room = SceneGeometry::hasRoom(frame);
    const bool medium = room && (!frame.smoke.isEmpty() || frame.smokeFog > 0.01 || frame.smokeHaze > 0.01);
    auto put = [](float *out, double x, double y, double z, double w)
    {
        out[0] = float(x);
        out[1] = float(y);
        out[2] = float(z);
        out[3] = float(w);
    };
    // Without any haze beams would be invisible, as in reality. "Show beams"
    // adds a trace of it that only scatters the light of the lamps.
    const double beamHaze = frame.showBeams && !frame.beams.isEmpty() ? (medium ? 0.018 : 0.055) : 0.0;
    const int screenCount = screenVertexCount > 0 ? qMin(int(frame.screens.size()), ScenePasses::MaxScreens) : 0;
    put(u.cameraPos, frame.eye.x(), frame.eye.y(), frame.eye.z(), std::fmod(clock.elapsed() / 1000.0, 3600.0));
    put(u.look, qBound(0.0, double(frame.ambient), 1.0), qBound(0.0, double(frame.environmentOpacity), 1.0),
        frame.transparentBackground ? 1.0 : 0.0, 1.8);
    put(u.counts, lampCount, screenCount, tracing ? 1.0 : 0.0, double(frameNumber & 1023u));
    if (room)
    {
        put(u.roomMin, frame.roomX0, frame.roomY0, frame.zFloor, medium ? 1.0 : 0.0);
        put(u.roomMax, frame.roomX1, frame.roomY1, frame.zTop, 0.0);
    }
    else
    {
        // beams still need a space to show in
        const QVector3D c = frame.target;
        put(u.roomMin, c.x() - 20.0, c.y() - 20.0, c.z() - 20.0, 0.0);
        put(u.roomMax, c.x() + 20.0, c.y() + 20.0, c.z() + 20.0, 0.0);
    }
    const bool stage = frame.stageX > 0.0 && frame.stageY > 0.0;
    put(u.stage, frame.stageX, frame.stageY, qMin(frame.zFloor, -0.05), stage ? 1.0 : 0.0);
    put(u.fog, 0.16, beamHaze, medium && frame.haze ? qBound(0.0, frame.hazeDensity, 0.12) : 0.0, room ? 1.0 : 0.0);
    put(u.viewport, width, height, 1.0 / width, 1.0 / height);

    // shadow rays, occlusion rays, fog samples per lamp, fog steps
    static const int desktop[4][4] = { { 2, 2, 2, 12 }, { 4, 3, 3, 16 }, { 6, 4, 4, 20 }, { 8, 8, 6, 28 } };
    const int *q = desktop[qBound(0, frame.lightQuality, 3)];
    if (activeTier == Tier::Raster)
        put(u.quality, 0, 0, qMin(q[2], 3), qMin(q[3], 14));
    else if (activeTier == Tier::RtReduced)
        put(u.quality, 2, 2, 2, 12);
    else if (stereo)
        put(u.quality, 4, 3, 3, 16);
    else
        put(u.quality, frame.shadows ? q[0] : 0, q[1], q[2], q[3]);

    const QVector3D behind = backgroundColor(frame);
    put(u.background, behind.x(), behind.y(), behind.z(), 0.0);

    for (int i = 0; i < screenCount; ++i)
    {
        const Preview3DScreenSnapshot &s = frame.screens.at(i);
        const QVector3D right = s.corners[1] - s.corners[0], down = s.corners[3] - s.corners[0];
        const QVector3D n = QVector3D::crossProduct(down, right).normalized();
        put(u.screens[i].topLeft, s.corners[0].x(), s.corners[0].y(), s.corners[0].z(), s.part.left());
        put(u.screens[i].right, right.x(), right.y(), right.z(), s.part.right());
        put(u.screens[i].down, down.x(), down.y(), down.z(), s.part.top());
        put(u.screens[i].normal, n.x(), n.y(), n.z(), s.part.bottom());
    }

    // old values are of no use after a jump of the camera
    const QVector3D forward = (frame.target - frame.eye).normalized();
    if ((frame.eye - lastEye[slot]).lengthSquared() > 0.6f ||
        QVector3D::dotProduct(forward, lastForward[slot]) < 0.9f)
        passes.forgetHistory();
    lastEye[slot] = frame.eye;
    lastForward[slot] = forward;
    passes.setView(slot, u, proj * view);
}

void Preview3DVulkanRenderer::Impl::setInputs()
{
    SceneInputs in;
    in.staticVertices = staticBuffer.buffer;
    in.fixtureVertices = fixtureBuffer.buffer;
    in.tlas = tracing ? tlas.handle : VK_NULL_HANDLE;
    in.textureSampler = envTextures.sampler;
    for (int i = 0; i < P3D_MAX_ENV_TEXTURES; ++i)
    {
        const bool own = envTextures.valid && size_t(i) < envTextures.textures.size() && envTextures.textures[size_t(i)].valid;
        in.textures[i] = own ? envTextures.textures[size_t(i)].view : envTextures.white.view;
    }
    in.screenPicture = screenTexture.view != VK_NULL_HANDLE && screenVertexCount > 0
            ? screenTexture.view : envTextures.white.view;
    in.screenSampler = screenSampler;
    passes.setInputs(in);
}

// --- ray tracing structures ----------------------------------------------

void Preview3DVulkanRenderer::Impl::destroy(AccelerationData &as)
{
    if (as.handle != VK_NULL_HANDLE && pDestroyAS != nullptr)
        pDestroyAS(device, as.handle, nullptr);
    gpu.destroy(as.storage);
    gpu.destroy(as.scratch);
    as = AccelerationData();
}

/** Storage and handle for as.geometry; the build itself is recorded later. */
bool Preview3DVulkanRenderer::Impl::prepareStructure(AccelerationData &as, VkBuildAccelerationStructureFlagsKHR flags)
{
    as.info = VkAccelerationStructureBuildGeometryInfoKHR{};
    as.info.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    as.info.type = &as == &tlas ? VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR
                                : VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    as.info.flags = flags;
    as.info.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    as.info.geometryCount = 1;
    as.info.pGeometries = &as.geometry;
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    pGetASBuildSizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &as.info, &as.primitives, &sizes);
    if (as.handle != VK_NULL_HANDLE)
        pDestroyAS(device, as.handle, nullptr);
    as.handle = VK_NULL_HANDLE;
    if (!gpu.reserve(as.storage, sizes.accelerationStructureSize,
                     VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, false) ||
        !gpu.reserve(as.scratch, sizes.buildScratchSize + scratchAlignment,
                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, false))
        return false;
    VkAccelerationStructureCreateInfoKHR create{};
    create.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    create.type = as.info.type;
    create.buffer = as.storage.buffer;
    create.size = sizes.accelerationStructureSize;
    if (pCreateAS(device, &create, nullptr, &as.handle) != VK_SUCCESS)
        return false;
    as.info.dstAccelerationStructure = as.handle;
    const VkDeviceAddress scratchAddress = gpu.address(as.scratch);
    as.info.scratchData.deviceAddress = (scratchAddress + scratchAlignment - 1) / scratchAlignment * scratchAlignment;
    as.build = true;
    return true;
}

bool Preview3DVulkanRenderer::Impl::prepareBlas(AccelerationData &as, const GpuBuffer &vertices, int count,
                                                quint64 signature, bool often)
{
    if (count < 3)
    {
        if (as.handle != VK_NULL_HANDLE)
        {
            destroy(as);
            tlas.signature = 0;
        }
        return true;
    }
    if (as.handle != VK_NULL_HANDLE && as.signature == signature)
        return true;
    VkAccelerationStructureGeometryTrianglesDataKHR triangles{};
    triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    triangles.vertexData.deviceAddress = gpu.address(vertices);
    triangles.vertexStride = sizeof(P3DVertex);
    triangles.maxVertex = uint32_t(count - 1);
    triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
    as.geometry = VkAccelerationStructureGeometryKHR{};
    as.geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    as.geometry.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    as.geometry.geometry.triangles = triangles;
    as.geometry.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    as.primitives = uint32_t(count / 3);
    as.signature = signature;
    tlas.signature = 0;
    // moving heads change every frame, the stage almost never
    return prepareStructure(as, often ? VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR
                                      : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR);
}

bool Preview3DVulkanRenderer::Impl::prepareAccelerationStructures()
{
    if (!rayQuery || pCreateAS == nullptr)
        return false;
    if (!prepareBlas(staticBlas, staticBuffer, staticVertexCount, staticSignature, false) ||
        !prepareBlas(fixtureBlas, fixtureBuffer, fixtureVertexCount, fixtureShape, true))
        return false;
    if (tlas.handle != VK_NULL_HANDLE && tlas.signature == 1)
        return true;
    VkAccelerationStructureInstanceKHR instances[2]{};
    uint32_t count = 0;
    // Mask 1 = the stage, 2 = fixtures: a lamp is not shaded by its own housing.
    const AccelerationData *parts[2] = { &staticBlas, &fixtureBlas };
    for (uint32_t i = 0; i < 2; ++i)
    {
        if (parts[i]->handle == VK_NULL_HANDLE)
            continue;
        VkAccelerationStructureDeviceAddressInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
        info.accelerationStructure = parts[i]->handle;
        VkAccelerationStructureInstanceKHR &inst = instances[count++];
        for (int k = 0; k < 3; ++k)
            inst.transform.matrix[k][k] = 1.0f;
        inst.mask = uint8_t(1u << i);
        inst.instanceCustomIndex = i;
        inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        inst.accelerationStructureReference = pGetASDeviceAddress(device, &info);
    }
    if (count == 0 ||
        !gpu.reserve(instanceBuffer, sizeof(instances),
                     VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true))
        return false;
    memcpy(instanceBuffer.mapped, instances, sizeof(instances));
    tlas.geometry = VkAccelerationStructureGeometryKHR{};
    tlas.geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    tlas.geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    tlas.geometry.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    tlas.geometry.geometry.instances.data.deviceAddress = gpu.address(instanceBuffer);
    tlas.primitives = count;
    tlas.signature = 1;
    return prepareStructure(tlas, VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR);
}

void Preview3DVulkanRenderer::Impl::buildAccelerationStructures(VkCommandBuffer cmd)
{
    for (AccelerationData *as : { &staticBlas, &fixtureBlas, &tlas })
    {
        if (!as->build)
            continue;
        as->build = false;
        as->info.pGeometries = &as->geometry;
        VkAccelerationStructureBuildRangeInfoKHR range{};
        range.primitiveCount = as->primitives;
        const VkAccelerationStructureBuildRangeInfoKHR *ranges = &range;
        pCmdBuildAS(cmd, 1, &as->info, &ranges);
        GpuDevice::barrier(cmd);
    }
}

// --- a frame -------------------------------------------------------------

bool Preview3DVulkanRenderer::Impl::beginFrame(QString *error)
{
    ++frameNumber;
    const qint64 now = clock.elapsed();
    if (lastFrameTime < 0 || now - lastFrameTime > 700)
        passes.forgetHistory();
    lastFrameTime = now;
    vkResetFences(device, 1, &fence);
    vkResetCommandBuffer(commandBuffer, 0);
    VkCommandBufferBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (!checkVk(vkBeginCommandBuffer(commandBuffer, &info), "vkBeginCommandBuffer", error))
        return false;
    if (timestamps)
    {
        vkCmdResetQueryPool(commandBuffer, queryPool, 0, MaxMarks);
        vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, queryPool, 0);
        markCount = 1;
    }
    if (screenVertexCount > 0 && screenDirty)
        copyScreenPicture(commandBuffer);
    if (tracing)
        buildAccelerationStructures(commandBuffer);
    return true;
}

void Preview3DVulkanRenderer::Impl::mark(VkCommandBuffer cmd, int part)
{
    if (!timestamps || markCount >= MaxMarks)
        return;
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queryPool, uint32_t(markCount));
    markPart[markCount++] = part;
}

bool Preview3DVulkanRenderer::Impl::finishFrame(QString *error)
{
    mark(commandBuffer, 6);
    if (!checkVk(vkEndCommandBuffer(commandBuffer), "vkEndCommandBuffer", error))
        return false;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commandBuffer;
    VkResult result = vkQueueSubmit(queue, 1, &submit, fence);
    if (result == VK_SUCCESS)
        result = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (result == VK_ERROR_DEVICE_LOST)
    {
        deviceLost = true;
        if (error) *error = QStringLiteral("Vulkan device lost");
        return false;
    }
    if (!checkVk(result, "vkQueueSubmit", error))
        return false;
    uint64_t stamps[MaxMarks] = {};
    if (timestamps && markCount > 1 &&
        vkGetQueryPoolResults(device, queryPool, 0, uint32_t(markCount), sizeof(stamps), stamps, sizeof(uint64_t),
                              VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) == VK_SUCCESS)
    {
        const double ms = timestampPeriod / 1e6;
        lastGpuMs = double(stamps[markCount - 1] - stamps[0]) * ms;
        std::fill(partMs, partMs + 7, 0.0);
        for (int i = 1; i < markCount; ++i)
            partMs[markPart[i]] += double(stamps[i] - stamps[i - 1]) * ms;
    }
    return true;
}

void Preview3DVulkanRenderer::Impl::setTone(const Preview3DSceneFrame &frame, int width, int height, bool encode)
{
    P3DToneUniforms tone{};
    tone.params[0] = 1.1f;      // screen.frag: EXPOSURE
    tone.params[1] = encode ? 1.0f : 0.0f;
    tone.params[2] = float(qBound(0.0, double(frame.vignette), 1.0));
    tone.params[3] = 0.055f;
    const float longest = float(qMax(width, height));
    tone.vignette[0] = float(width) / longest;
    tone.vignette[1] = float(height) / longest;
    tone.vignette[3] = float(frameNumber & 1023u);
    memcpy(toneUniforms.mapped, &tone, sizeof(tone));

    const VkDescriptorImageInfo images[3] = {
        { passes.linearSampler(), passes.sceneView(), VK_IMAGE_LAYOUT_GENERAL },
        { passes.linearSampler(), passes.bloomView(), VK_IMAGE_LAYOUT_GENERAL },
        { passes.linearSampler(), uiPass.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
    };
    const VkDescriptorBufferInfo buffer{ toneUniforms.buffer, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet writes[4]{};
    for (uint32_t i = 0; i < 4; ++i)
    {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = toneSet;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = i == 1 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        if (i == 1)
            writes[i].pBufferInfo = &buffer;
        else
            writes[i].pImageInfo = &images[i == 0 ? 0 : i - 1];
    }
    vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
}

void Preview3DVulkanRenderer::Impl::recordEye(
        VkCommandBuffer cmd, const Preview3DSceneFrame &frame, int slot, const Preview3DUiLayer &ui,
        VkRenderPass outPass, VkPipeline outPipeline, VkFramebuffer framebuffer, int width, int height)
{
    const VkDeviceSize offset = 0;
    auto draw = [&](VkPipeline pipeline, const GpuBuffer &buffer, int count)
    {
        if (count <= 0)
            return;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindVertexBuffers(cmd, 0, 1, &buffer.buffer, &offset);
        vkCmdDraw(cmd, uint32_t(count), 1, 0, 0);
    };

    // depth and direction of what can be seen; cut-out textures come in the main pass
    passes.beginSurfacePass(cmd, slot);
    if (envTriangleCount == 0)
        draw(surfacePipeline, staticBuffer, staticVertexCount);
    draw(surfacePipeline, fixtureBuffer, fixtureVertexCount);
    draw(surfacePipeline, screenBuffer, screenVertexCount);
    vkCmdEndRenderPass(cmd);
    mark(cmd, 1);
    passes.recordTracedLight(cmd, slot, tracing);
    mark(cmd, 2);

    // An empty background must not tint the real room in passthrough.
    const QVector3D behind = backgroundColor(frame);
    const float clear[4] = { behind.x(), behind.y(), behind.z(), frame.transparentBackground ? 0.0f : 1.0f };
    passes.beginScenePass(cmd, slot, clear);
    const int traced = tracing ? 1 : 0;
    draw(opaquePipeline[traced], staticBuffer, staticVertexCount);
    draw(opaquePipeline[traced], fixtureBuffer, fixtureVertexCount);
    draw(screenPipeline, screenBuffer, screenVertexCount);
    draw(blendPipeline[traced], blendBuffer, blendVertexCount);
    draw(linePipeline, lineBuffer, lineVertexCount);
    draw(conePipeline, coneBuffer, coneVertexCount);
    vkCmdEndRenderPass(cmd);
    mark(cmd, 3);
    passes.recordFog(cmd, slot);
    mark(cmd, 4);
    uiPass.record(cmd, ui, passes.sceneSet(slot));
    mark(cmd, 5);

    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = outPass;
    info.framebuffer = framebuffer;
    info.renderArea = { { 0, 0 }, { uint32_t(width), uint32_t(height) } };
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{ 0, 0, float(width), float(height), 0, 1 };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &info.renderArea);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, outPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 0, 1, &toneSet, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRenderPass(cmd);
    GpuDevice::barrier(cmd);
}

Preview3DVulkanRenderer::Preview3DVulkanRenderer()
    : m_impl(new Impl())
{
}

Preview3DVulkanRenderer::~Preview3DVulkanRenderer()
{
    shutdown();
    delete m_impl;
}

bool Preview3DVulkanRenderer::isSupported()
{
    uint32_t version = VK_API_VERSION_1_0;
    vkEnumerateInstanceVersion(&version);
    if (version < VK_API_VERSION_1_2)
        return false;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion = VK_API_VERSION_1_2;
    info.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    if (vkCreateInstance(&info, nullptr, &instance) != VK_SUCCESS)
        return false;
    uint32_t count = 0;
    VkResult res = vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (res != VK_SUCCESS)
        count = 0;
    vkDestroyInstance(instance, nullptr);
    return count > 0;
}

bool Preview3DVulkanRenderer::initialize(QString *error)
{
    if (m_impl->initialized)
        return true;
    m_impl->deviceLost = false;
    m_impl->ownsInstance = true;
    m_impl->ownsDevice = true;
    if (!m_impl->createInstance(error) || !m_impl->createDevice(error) ||
        !m_impl->createCommands(error) || !m_impl->createResources(error))
    {
        if (error != nullptr && error->isEmpty())
            *error = QStringLiteral("Vulkan renderer initialization failed");
        shutdown();
        return false;
    }
    m_impl->initialized = true;
    setQualityTier(m_impl->requestedTier);
    return true;
}

bool Preview3DVulkanRenderer::initializeWithExternalDevice(
        const Preview3DExternalVulkan &context, QString *error)
{
    if (m_impl->initialized)
        return true;
    if (!m_impl->loadExternalDevice(context, error) || !m_impl->createResources(error))
    {
        if (error != nullptr && error->isEmpty())
            *error = QStringLiteral("Vulkan renderer initialization failed");
        shutdown();
        return false;
    }
    m_impl->initialized = true;
    setQualityTier(m_impl->requestedTier);
    return true;
}

void Preview3DVulkanRenderer::shutdown()
{
    if (m_impl == nullptr)
        return;
    m_impl->destroyDeviceObjects();
    if (m_impl->instance != VK_NULL_HANDLE && m_impl->ownsInstance)
        vkDestroyInstance(m_impl->instance, nullptr);
    m_impl->instance = VK_NULL_HANDLE;
    m_impl->initialized = false;
}

bool Preview3DVulkanRenderer::isInitialized() const
{
    return m_impl != nullptr && m_impl->initialized;
}

bool Preview3DVulkanRenderer::render(const Preview3DSceneFrame &frame, QImage &image,
                                     QString *error, const Preview3DUiLayer *ui)
{
    Impl &d = *m_impl;
    if (!d.initialized)
    {
        if (error) *error = QStringLiteral("Vulkan renderer is not initialized");
        return false;
    }
    // the picture has the pixels of the display, the scene inside can have more or fewer
    const double dpr = qMax(1.0, frame.devicePixelRatio);
    const double scale = qBound(0.25, frame.resolutionScale, 2.0);
    const int width = qMax(1, qRound(frame.viewport.width() * dpr));
    const int height = qMax(1, qRound(frame.viewport.height() * dpr));
    const Preview3DUiLayer nothing;
    const Preview3DUiLayer &layer = ui != nullptr ? *ui : nothing;
    if (!d.ensureOutput(width, height, error) ||
        !d.passes.resize(qMax(1, qRound(width * scale)), qMax(1, qRound(height * scale)), error) ||
        !d.uiPass.resize(width, height, error) || !d.uploadScene(frame, error))
        return false;
    d.chooseTier(frame);
    d.tracing = d.activeTier != Tier::Raster && d.prepareAccelerationStructures();
    if (d.tracing)
        ++d.shadowRenders;
    d.setInputs();
    if (!d.uiPass.prepare(layer, d.passes.depthView(), error) || !d.beginFrame(error))
        return false;
    d.setView(frame, 0, false);
    d.setTone(frame, width, height, true);
    VkCommandBuffer cmd = d.commandBuffer;
    d.passes.recordShared(cmd, d.tracing, d.screenVertexCount > 0 ? qMin(int(frame.screens.size()), ScenePasses::MaxScreens) : 0);
    d.mark(cmd, 0);
    d.recordEye(cmd, frame, 0, layer, d.outputPass, d.outputPipeline, d.outputFramebuffer, width, height);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { uint32_t(width), uint32_t(height), 1 };
    vkCmdCopyImageToBuffer(cmd, d.outputImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           d.outputRead.buffer, 1, &region);
    GpuDevice::barrier(cmd);
    if (!d.finishFrame(error))
        return false;
    d.updateAutoTier(13.0);

    if (image.size() != QSize(width, height) || image.format() != QImage::Format_RGBA8888)
        image = QImage(width, height, QImage::Format_RGBA8888);
    const uchar *src = static_cast<const uchar *>(d.outputRead.mapped);
    for (int y = 0; y < height; ++y)
        memcpy(image.scanLine(y), src + size_t(y) * size_t(width) * 4, size_t(width) * 4);
    image.setDevicePixelRatio(dpr);
    return true;
}

bool Preview3DVulkanRenderer::renderDirectStereo(
        const Preview3DSceneFrame &leftFrame, const Preview3DSceneFrame &rightFrame,
        const Preview3DUiLayer &ui,
        const Preview3DRenderTarget &leftTarget, const Preview3DRenderTarget &rightTarget,
        QString *error)
{
    Impl &d = *m_impl;
    if (!d.initialized)
    {
        if (error) *error = QStringLiteral("Vulkan renderer is not initialized");
        return false;
    }
    const VkFormat format = VkFormat(leftTarget.format);
    const bool srgb = format == VK_FORMAT_R8G8B8A8_SRGB || format == VK_FORMAT_B8G8R8A8_SRGB;
    if (leftTarget.image == nullptr || rightTarget.image == nullptr ||
        leftTarget.width <= 0 || leftTarget.height <= 0 ||
        rightTarget.width != leftTarget.width || rightTarget.height != leftTarget.height ||
        leftTarget.format != rightTarget.format ||
        (!srgb && format != VK_FORMAT_R8G8B8A8_UNORM && format != VK_FORMAT_B8G8R8A8_UNORM))
    {
        if (error) *error = QStringLiteral("unsupported OpenXR render targets");
        return false;
    }
    const int width = leftTarget.width, height = leftTarget.height;
    const double scale = qBound(0.4, leftFrame.resolutionScale, 2.0);
    if (!d.ensureExternal(format, error) ||
        !d.passes.resize(qMax(1, qRound(width * scale)), qMax(1, qRound(height * scale)), error) ||
        !d.uiPass.resize(width, height, error))
        return false;
    const VkFramebuffer framebuffers[2] = { d.targetFramebuffer(leftTarget, error),
                                            d.targetFramebuffer(rightTarget, error) };
    if (framebuffers[0] == VK_NULL_HANDLE || framebuffers[1] == VK_NULL_HANDLE || !d.uploadScene(leftFrame, error))
        return false;
    d.chooseTier(leftFrame);
    d.tracing = d.activeTier != Tier::Raster && d.prepareAccelerationStructures();
    if (d.tracing)
        ++d.shadowRenders;
    d.setInputs();
    if (!d.uiPass.prepare(ui, d.passes.depthView(), error) || !d.beginFrame(error))
        return false;
    d.setView(leftFrame, 0, true);
    d.setView(rightFrame, 1, true);
    d.setTone(leftFrame, width, height, !srgb);
    VkCommandBuffer cmd = d.commandBuffer;
    d.passes.recordShared(cmd, d.tracing, d.screenVertexCount > 0 ? qMin(int(leftFrame.screens.size()), ScenePasses::MaxScreens) : 0);
    d.mark(cmd, 0);
    d.recordEye(cmd, leftFrame, 0, ui, d.externalPass, d.externalPipeline, framebuffers[0], width, height);
    d.recordEye(cmd, rightFrame, 1, ui, d.externalPass, d.externalPipeline, framebuffers[1], width, height);
    if (!d.finishFrame(error))
        return false;
    // leave time for the compositor of the headset
    d.updateAutoTier(9.0);
    return true;
}

double Preview3DVulkanRenderer::lastGpuTimeMs() const { return m_impl->lastGpuMs; }
int Preview3DVulkanRenderer::staticUploadCount() const { return m_impl->staticUploads; }
int Preview3DVulkanRenderer::shadowRenderCount() const { return m_impl->shadowRenders; }

QString Preview3DVulkanRenderer::diagnostics() const
{
    const Impl &d = *m_impl;
    static const char *const partNames[7] = { "lamps", "depth", "reflections", "surfaces", "fog", "panels", "output" };
    QString parts;
    for (int i = 0; i < 7; ++i)
        parts += QStringLiteral(" %1 %2").arg(QLatin1String(partNames[i])).arg(d.partMs[i], 0, 'f', 2);
    return QStringLiteral("Vulkan: %1 | %2 | API %3 | tier %4%5 | verts %6/%7/%8/%9 | lamps %10 | env tris %11 tex %12 | traced %13 | ms:")
            .arg(d.deviceName, d.driverName, d.apiVersionText, tierName(),
                 d.rayQuery ? QStringLiteral(" (ray query)") : QString())
            .arg(d.staticVertexCount).arg(d.fixtureVertexCount)
            .arg(d.lineVertexCount).arg(d.blendVertexCount).arg(d.lampCount)
            .arg(d.envTriangleCount).arg(d.envTextureCount).arg(d.tracing ? 1 : 0) + parts;
}

QString Preview3DVulkanRenderer::tierName() const
{
    switch (m_impl->activeTier)
    {
    case Tier::RtHw: return QStringLiteral("RT-HW");
    case Tier::RtReduced: return QStringLiteral("RT-Reduced");
    default: return QStringLiteral("Raster");
    }
}

void Preview3DVulkanRenderer::setQualityTier(Tier tier)
{
    Impl &d = *m_impl;
    if (tier != d.requestedTier)
    {
        d.autoSteps = 0;
        d.slowFrames = 0;
    }
    d.requestedTier = tier;
    if (!d.initialized)
        return;
    if (tier == Tier::Raster || !d.rayQuery || (tier == Tier::Auto && d.autoSteps >= 2))
        d.activeTier = Tier::Raster;
    else if (tier == Tier::Auto)
        d.activeTier = d.autoSteps == 1 ? Tier::RtReduced : Tier::RtHw;
    else
        d.activeTier = tier;
}

Preview3DVulkanRenderer::Tier Preview3DVulkanRenderer::qualityTier() const
{
    return m_impl->activeTier;
}

bool Preview3DVulkanRenderer::isRayTracingReady() const
{
    return m_impl != nullptr && m_impl->initialized && m_impl->rayQuery;
}

bool Preview3DVulkanRenderer::isCrashMarkerSet()
{
    return QSettings().value(P3D_CRASH_KEY).toBool();
}

void Preview3DVulkanRenderer::setCrashMarker(bool on)
{
    QSettings settings;
    if (on)
        settings.setValue(P3D_CRASH_KEY, true);
    else
        settings.remove(P3D_CRASH_KEY);
    settings.sync();
}

bool Preview3DVulkanRenderer::consumeCrashSkip(QString *reason)
{
    QSettings settings;
    if (!settings.value(P3D_CRASH_KEY).toBool())
        return false;
    settings.remove(P3D_CRASH_KEY);
    settings.sync();
    if (reason != nullptr)
        *reason = QStringLiteral("Vulkan was skipped once because the previous launch stopped "
                                 "during Vulkan initialization. The normal 3D fallback is used; "
                                 "select Vulkan manually to retry.");
    return true;
}
