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
#include <cstring>
#include <limits>
#include <vector>

#include <vulkan/vulkan.h>

#include "vulkanrenderer.h"
#include "preview3dsceneframe.h"

#include "p3d_fullscreen_vert.h"
#include "p3d_tonemap_frag.h"
#include "p3d_preview3d_vert.h"
#include "p3d_preview3d_frag.h"
#include "p3d_preview3d_rt_frag.h"
#include "p3d_unlit_vert.h"
#include "p3d_unlit_frag.h"
#include "p3d_screen_frag.h"
#include "p3d_volumetric_frag.h"

#define P3D_CRASH_KEY QStringLiteral("preview3d/vulkanCrashMarker")
#define P3D_SKIP_KEY  QStringLiteral("preview3d/vulkanSkipDriver")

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

} // namespace

namespace
{

const int P3D_MAX_ENV_TEXTURES = 8;
const int P3D_MAX_LIGHTS = 128;
const int P3D_DENSITY_X = 56;
const int P3D_DENSITY_Y = 56;
const int P3D_DENSITY_Z = 28;
const int P3D_NOISE_SIZE = 32;
const float P3D_DENSITY_MAX = 4.0f;

struct P3DVertex
{
    float pos[3];
    float normal[3];
    float color[4];
    float uv[2];
    float material[4];
    float envMask;
};

struct P3DUniforms
{
    float viewProj[16];
    float cameraPos[4];
    float ambient[4];
    float params[4];
};

struct P3DToneUniforms
{
    float params[4];
    float vignette[4];
};

struct P3DLight
{
    float origin[4];
    float direction[4];
    float colorIntensity[4];
    float params[4];
};

struct P3DVolumeUniforms
{
    float invViewProj[16];
    float cameraPos[4];
    float roomMin[4];
    float roomMax[4];
    float params[4];
    float grid[4];
};

struct P3DTriangleQuery
{
    QVector3D a, b, c;
};

void appendVert(std::vector<P3DVertex> &out, const QVector3D &p,
                const QVector3D &n, const QVector4D &color,
                const QVector2D &uv = QVector2D(),
                const QVector4D &material = QVector4D(-1.0f, 0.0f, 0.0f, 0.0f),
                float envMask = 0.0f)
{
    P3DVertex v{};
    v.pos[0] = p.x(); v.pos[1] = p.y(); v.pos[2] = p.z();
    v.normal[0] = n.x(); v.normal[1] = n.y(); v.normal[2] = n.z();
    v.color[0] = color.x(); v.color[1] = color.y(); v.color[2] = color.z(); v.color[3] = color.w();
    v.uv[0] = uv.x(); v.uv[1] = uv.y();
    v.material[0] = material.x(); v.material[1] = material.y();
    v.material[2] = material.z(); v.material[3] = material.w();
    v.envMask = envMask;
    out.push_back(v);
}

void appendTriangle(std::vector<P3DVertex> &out, const QVector3D &a, const QVector3D &b,
                    const QVector3D &c, const QVector3D &n, const QVector4D &color,
                    float envMask = 0.0f)
{
    appendVert(out, a, n, color, QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), envMask);
    appendVert(out, b, n, color, QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), envMask);
    appendVert(out, c, n, color, QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), envMask);
}

void appendQuad(std::vector<P3DVertex> &out, const QVector3D &p0, const QVector3D &p1,
                const QVector3D &p2, const QVector3D &p3, const QVector3D &n,
                const QVector4D &color, float envMask = 0.0f)
{
    appendTriangle(out, p0, p1, p2, n, color, envMask);
    appendTriangle(out, p0, p2, p3, n, color, envMask);
}

void appendBox(std::vector<P3DVertex> &out, const QVector3D &center,
               const QQuaternion &rot, const QVector3D &size,
               const QVector4D &color, bool inward = false)
{
    const QVector3D h = size * 0.5f;
    const QVector3D local[8] = {
        QVector3D(-h.x(), -h.y(), -h.z()), QVector3D(h.x(), -h.y(), -h.z()),
        QVector3D(h.x(), h.y(), -h.z()), QVector3D(-h.x(), h.y(), -h.z()),
        QVector3D(-h.x(), -h.y(), h.z()), QVector3D(h.x(), -h.y(), h.z()),
        QVector3D(h.x(), h.y(), h.z()), QVector3D(-h.x(), h.y(), h.z())
    };
    QVector3D v[8];
    for (int i = 0; i < 8; ++i)
        v[i] = center + rot.rotatedVector(local[i]);

    auto face = [&](int a, int b, int c, int d, const QVector3D &localNormal)
    {
        QVector3D n = rot.rotatedVector(localNormal).normalized();
        if (inward)
            n = -n;
        if (inward)
            appendQuad(out, v[a], v[d], v[c], v[b], n, color);
        else
            appendQuad(out, v[a], v[b], v[c], v[d], n, color);
    };
    face(0, 3, 2, 1, QVector3D(0, 0, -1));
    face(4, 5, 6, 7, QVector3D(0, 0, 1));
    face(0, 1, 5, 4, QVector3D(0, -1, 0));
    face(3, 7, 6, 2, QVector3D(0, 1, 0));
    face(0, 4, 7, 3, QVector3D(-1, 0, 0));
    face(1, 6, 5, 2, QVector3D(1, 0, 0));
}

void appendCylinder(std::vector<P3DVertex> &out, const QVector3D &center,
                    const QQuaternion &rot, double radius, double length,
                    const QVector4D &color, int segs = 12)
{
    const double half = length * 0.5;
    for (int i = 0; i < segs; ++i)
    {
        const double a0 = 2.0 * M_PI * i / segs;
        const double a1 = 2.0 * M_PI * (i + 1) / segs;
        const QVector3D n0(float(qCos(a0)), 0.0f, float(qSin(a0)));
        const QVector3D n1(float(qCos(a1)), 0.0f, float(qSin(a1)));
        const QVector3D p0 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(-half),
                                                         float(qSin(a0) * radius)));
        const QVector3D p1 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(-half),
                                                         float(qSin(a1) * radius)));
        const QVector3D p2 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(half),
                                                         float(qSin(a1) * radius)));
        const QVector3D p3 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(half),
                                                         float(qSin(a0) * radius)));
        const QVector3D wn0 = rot.rotatedVector(n0).normalized();
        const QVector3D wn1 = rot.rotatedVector(n1).normalized();
        appendVert(out, center + p0, wn0, color);
        appendVert(out, center + p1, wn1, color);
        appendVert(out, center + p2, wn1, color);
        appendVert(out, center + p0, wn0, color);
        appendVert(out, center + p2, wn1, color);
        appendVert(out, center + p3, wn0, color);
    }
    const QVector3D up = rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
    const QVector3D down = -up;
    for (int i = 0; i < segs; ++i)
    {
        const double a0 = 2.0 * M_PI * i / segs;
        const double a1 = 2.0 * M_PI * (i + 1) / segs;
        const QVector3D o0 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(half),
                                                         float(qSin(a0) * radius)));
        const QVector3D o1 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(half),
                                                         float(qSin(a1) * radius)));
        appendTriangle(out, center + up * float(half), center + o0, center + o1, up, color);
        const QVector3D d0 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(-half),
                                                         float(qSin(a0) * radius)));
        const QVector3D d1 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(-half),
                                                         float(qSin(a1) * radius)));
        appendTriangle(out, center + down * float(half), center + d1, center + d0, down, color);
    }
}

void appendCone(std::vector<P3DVertex> &out, const QVector3D &origin,
                const QQuaternion &rotation, double beamDeg, double length,
                const QVector4D &color, int segs = 20)
{
    const double halfAngle = qDegreesToRadians(qBound(0.5, beamDeg, 170.0) * 0.5);
    const double radius = qTan(halfAngle) * length;
    const QVector3D dir = rotation.rotatedVector(QVector3D(0, 1, 0)).normalized();
    QVector3D right = QVector3D::crossProduct(dir, QVector3D(0, 0, 1));
    if (right.lengthSquared() < 1e-6f)
        right = QVector3D(1, 0, 0);
    right.normalize();
    const QVector3D up = QVector3D::crossProduct(right, dir).normalized();
    const QVector3D endCenter = origin + dir * float(length);
    for (int i = 0; i < segs; ++i)
    {
        const double a0 = 2.0 * M_PI * i / segs;
        const double a1 = 2.0 * M_PI * (i + 1) / segs;
        const QVector3D n0 = (right * float(qCos(a0)) + up * float(qSin(a0)));
        const QVector3D n1 = (right * float(qCos(a1)) + up * float(qSin(a1)));
        const QVector3D p0 = endCenter + n0 * float(radius);
        const QVector3D p1 = endCenter + n1 * float(radius);
        appendVert(out, origin, n0, color);
        appendVert(out, p0, n0, color);
        appendVert(out, p1, n1, color);
        appendVert(out, origin, n1, color);
        appendVert(out, p1, n1, color);
        appendVert(out, p0, n0, color);
    }
}

void appendBeamFrustum(std::vector<P3DVertex> &out, const QVector3D &origin,
                       const QQuaternion &rotation, double halfW, double halfH,
                       double length, const QVector4D &color)
{
    const QVector3D dir = rotation.rotatedVector(QVector3D(0, 1, 0)).normalized();
    QVector3D right = QVector3D::crossProduct(dir, QVector3D(0, 0, 1));
    if (right.lengthSquared() < 1e-6f)
        right = QVector3D(1, 0, 0);
    right.normalize();
    const QVector3D up = QVector3D::crossProduct(right, dir).normalized();
    const QVector3D end = origin + dir * float(length);
    const QVector3D c[4] = {
        origin + right * float(halfW) + up * float(halfH),
        origin - right * float(halfW) + up * float(halfH),
        origin - right * float(halfW) - up * float(halfH),
        origin + right * float(halfW) - up * float(halfH)
    };
    const double spread = qMin(4.0, length * 0.5);
    const QVector3D e[4] = {
        end + right * float(halfW + spread) + up * float(halfH + spread),
        end - right * float(halfW + spread) + up * float(halfH + spread),
        end - right * float(halfW + spread) - up * float(halfH + spread),
        end + right * float(halfW + spread) - up * float(halfH + spread)
    };
    for (int i = 0; i < 4; ++i)
    {
        const int j = (i + 1) % 4;
        const QVector3D n = QVector3D::crossProduct(c[j] - c[i], e[i] - c[i]).normalized();
        appendQuad(out, c[i], c[j], e[j], e[i], n.isNull() ? up : n, color);
    }
}

QVector4D srgbToLinear(const QColor &c, float alpha = 1.0f);

void appendMolletonCurtain(std::vector<P3DVertex> &out,
                           const Preview3DMolletonSurfaceSnapshot &surface)
{
    if (!surface.enabled || surface.width < 0.05 || surface.height < 0.05)
        return;
    const QVector3D tangent = surface.tangent.normalized();
    QVector3D normal = surface.normal.normalized();
    if (normal.lengthSquared() < 1e-6f)
        normal = QVector3D::crossProduct(QVector3D(0, 0, 1), tangent).normalized();
    const QVector3D base(surface.center.x(), surface.center.y(), 0.0f);
    const float width = float(surface.width);
    const float bottomZ = float(surface.bottomZ);
    const float topZ = float(surface.topZ);
    const int cols = qBound(16, int(qRound(double(width) / 0.11)), 80);
    const int rows = qBound(4, int(qRound(surface.height / 0.35)), 12);
    const double folds = qMax(2.0, double(width) / 0.48);
    const double phase = double(int(surface.side)) * 1.7 + 0.4;
    const float amplitude = 0.016f;

    auto pointAt = [&](double u, double v, QVector3D &pos) {
        const double k = 2.0 * M_PI * folds * (u - 0.5) + phase;
        const float envelope = float(0.55 + 0.45 * (1.0 - v));
        const double wave = 0.68 * qSin(k) + 0.22 * qSin(2.0 * k + 0.7) +
                0.10 * qSin(3.0 * k + 1.6);
        const double sway = 0.06 * qSin(2.0 * M_PI * (u - 0.5) + 0.8 +
                                         1.5 * (1.0 - v));
        const float depth = amplitude * envelope * float(wave + sway);
        const float hem = float(0.004 * qSin(k * 0.5 + phase * 0.7) +
                                0.002 * qSin(k * 1.3 + 2.0));
        const float bottom = bottomZ + hem;
        const float z = bottom + (topZ - bottom) * float(v);
        pos = base + tangent * float((u - 0.5) * double(width)) +
                normal * depth;
        pos.setZ(z);
    };

    const int stride = cols + 1;
    std::vector<QVector3D> pts(size_t(stride * (rows + 1)));
    std::vector<QVector3D> nrm(size_t(stride * (rows + 1)));
    for (int j = 0; j <= rows; ++j)
    {
        const double v = double(j) / double(rows);
        for (int i = 0; i <= cols; ++i)
        {
            const double u = double(i) / double(cols);
            QVector3D p;
            pointAt(u, v, p);
            QVector3D pu0, pu1, pv0, pv1;
            pointAt(u - 0.002, v, pu0);
            pointAt(u + 0.002, v, pu1);
            pointAt(u, v - 0.004, pv0);
            pointAt(u, v + 0.004, pv1);
            QVector3D du = (pu1 - pu0).normalized();
            QVector3D dv = (pv1 - pv0).normalized();
            QVector3D n = QVector3D::crossProduct(du, dv);
            if (n.lengthSquared() < 1e-8f)
                n = normal;
            else
                n.normalize();
            const int index = j * stride + i;
            pts[size_t(index)] = p;
            nrm[size_t(index)] = n;
        }
    }

    const QVector4D cloth = srgbToLinear(QColor(16, 17, 20));
    for (int j = 0; j < rows; ++j)
    {
        for (int i = 0; i < cols; ++i)
        {
            const int a = j * stride + i;
            const int b = a + 1;
            const int c = b + stride;
            const int d = a + stride;
            appendVert(out, pts[size_t(a)], nrm[size_t(a)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(b)], nrm[size_t(b)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(c)], nrm[size_t(c)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(a)], nrm[size_t(a)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(c)], nrm[size_t(c)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(d)], nrm[size_t(d)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.0f, 0.0f), 3.0f);
        }
    }
}

quint64 hashCombine(quint64 h, quint64 v)
{
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}

quint64 hashFloat(quint64 h, float v)
{
    quint32 bits = 0;
    memcpy(&bits, &v, sizeof(bits));
    return hashCombine(h, bits);
}

} // namespace

struct Preview3DVulkanRenderer::Impl
{
    QSize widthHeight;
    bool initialized = false;
    bool ownsInstance = true;
    bool ownsDevice = true;
    bool deviceLost = false;
    bool rayQuery = false;
    bool accelerationStructure = false;
    bool bufferDeviceAddress = false;
    bool multiview = false;
    bool timestamps = false;
    bool supportsHdrFormat = false;
    Tier requestedTier = Tier::Auto;
    Tier activeTier = Tier::Raster;
    QString deviceName;
    QString driverName;
    QString driverVersionText;
    QString apiVersionText;
    QString lastError;
    int staticUploads = 0;
    int shadowRenders = 0;
    bool autoFallbackToRaster = false;
    int autoSlowFrames = 0;
    double lastGpuMs = 0.0;

    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkQueryPool queryPool = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};

    VkImage hdrImage = VK_NULL_HANDLE;
    VkDeviceMemory hdrMemory = VK_NULL_HANDLE;
    VkImageView hdrView = VK_NULL_HANDLE;
    VkImage outputImage = VK_NULL_HANDLE;
    VkDeviceMemory outputMemory = VK_NULL_HANDLE;
    VkImageView outputView = VK_NULL_HANDLE;
    VkImage depthImage = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
    VkRenderPass hdrRenderPass = VK_NULL_HANDLE;
    VkRenderPass outputRenderPass = VK_NULL_HANDLE;
    VkRenderPass volumeRenderPass = VK_NULL_HANDLE;
    VkFramebuffer hdrFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer outputFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer volumeFramebuffer = VK_NULL_HANDLE;
    VkImage volumeImage = VK_NULL_HANDLE;
    VkDeviceMemory volumeMemory = VK_NULL_HANDLE;
    VkImageView volumeView = VK_NULL_HANDLE;
    int volumeWidth = 0;
    int volumeHeight = 0;
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    VkDeviceSize stagingSize = 0;
    void *stagingMapped = nullptr;

    VkSampler hdrSampler = VK_NULL_HANDLE;
    VkSampler overlaySampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout tonemapSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet tonemapSet = VK_NULL_HANDLE;
    VkPipelineLayout tonemapLayout = VK_NULL_HANDLE;
    VkPipeline tonemapPipeline = VK_NULL_HANDLE;
    VkBuffer toneUniformBuffer = VK_NULL_HANDLE;
    VkDeviceMemory toneUniformMemory = VK_NULL_HANDLE;
    void *toneUniformMapped = nullptr;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;

    int targetWidth = 0;
    int targetHeight = 0;

    VkDescriptorSetLayout sceneSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout sceneRtSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout scenePipelineLayout = VK_NULL_HANDLE;
    VkPipelineLayout sceneRtPipelineLayout = VK_NULL_HANDLE;
    VkDescriptorSet sceneSet = VK_NULL_HANDLE;
    VkDescriptorSet sceneRtSet = VK_NULL_HANDLE;
    VkPipeline opaquePipeline = VK_NULL_HANDLE;
    VkPipeline rtPipeline = VK_NULL_HANDLE;
    VkPipeline envBlendPipeline = VK_NULL_HANDLE;
    VkPipeline rtBlendPipeline = VK_NULL_HANDLE;
    VkPipeline linePipeline = VK_NULL_HANDLE;
    VkPipeline beamPipeline = VK_NULL_HANDLE;
    VkPipeline smokePipeline = VK_NULL_HANDLE;
    VkPipeline volumePipeline = VK_NULL_HANDLE;
    VkBuffer uboBuffer = VK_NULL_HANDLE;
    VkDeviceMemory uboMemory = VK_NULL_HANDLE;
    void *uboMapped = nullptr;
    VkBuffer uboBuffer2 = VK_NULL_HANDLE;
    VkDeviceMemory uboMemory2 = VK_NULL_HANDLE;
    void *uboMapped2 = nullptr;
    VkDescriptorSet sceneSet2 = VK_NULL_HANDLE;
    VkDescriptorSet sceneRtSet2 = VK_NULL_HANDLE;
    VkDescriptorSet screenSet2 = VK_NULL_HANDLE;
    VkBuffer lightsBuffer = VK_NULL_HANDLE;
    VkDeviceMemory lightsMemory = VK_NULL_HANDLE;
    void *lightsMapped = nullptr;
    int sceneLightCount = 0;
    VkDescriptorSetLayout volumeSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout volumePipelineLayout = VK_NULL_HANDLE;
    VkDescriptorSet volumeSet = VK_NULL_HANDLE;
    VkBuffer volumeUniformBuffer = VK_NULL_HANDLE;
    VkDeviceMemory volumeUniformMemory = VK_NULL_HANDLE;
    void *volumeUniformMapped = nullptr;
    VkBuffer volumeUniformBuffer2 = VK_NULL_HANDLE;
    VkDeviceMemory volumeUniformMemory2 = VK_NULL_HANDLE;
    void *volumeUniformMapped2 = nullptr;
    VkDescriptorSet volumeSet2 = VK_NULL_HANDLE;
    VkSampler volumeSampler = VK_NULL_HANDLE;
    VkSampler volumeNoiseSampler = VK_NULL_HANDLE;
    VkSampler volumeDepthSampler = VK_NULL_HANDLE;
    VkImage densityImage = VK_NULL_HANDLE;
    VkDeviceMemory densityMemory = VK_NULL_HANDLE;
    VkImageView densityView = VK_NULL_HANDLE;
    VkBuffer densityStagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory densityStagingMemory = VK_NULL_HANDLE;
    void *densityStagingMapped = nullptr;
    VkImage noiseImage = VK_NULL_HANDLE;
    VkDeviceMemory noiseMemory = VK_NULL_HANDLE;
    VkImageView noiseView = VK_NULL_HANDLE;
    bool densityInitialized = false;
    bool volumeActive = false;
    bool densityDirty = true;
    quint64 densitySignature = 0;
    QElapsedTimer volumeClock;
    std::vector<float> densityScratch;
    VkBuffer staticBuffer = VK_NULL_HANDLE;
    VkDeviceMemory staticMemory = VK_NULL_HANDLE;
    VkDeviceSize staticCapacity = 0;
    VkBuffer fixtureBuffer = VK_NULL_HANDLE;
    VkDeviceMemory fixtureMemory = VK_NULL_HANDLE;
    VkDeviceSize fixtureCapacity = 0;
    VkBuffer lineBuffer = VK_NULL_HANDLE;
    VkDeviceMemory lineMemory = VK_NULL_HANDLE;
    VkDeviceSize lineCapacity = 0;
    VkBuffer beamBuffer = VK_NULL_HANDLE;
    VkDeviceMemory beamMemory = VK_NULL_HANDLE;
    VkDeviceSize beamCapacity = 0;
    VkBuffer smokeBuffer = VK_NULL_HANDLE;
    VkDeviceMemory smokeMemory = VK_NULL_HANDLE;
    VkDeviceSize smokeCapacity = 0;
    VkBuffer envBlendBuffer = VK_NULL_HANDLE;
    VkDeviceMemory envBlendMemory = VK_NULL_HANDLE;
    VkDeviceSize envBlendCapacity = 0;
    mutable int builtEnvTriangles = 0;
    int staticVertexCount = 0;
    int fixtureVertexCount = 0;
    int lineVertexCount = 0;
    int beamVertexCount = 0;
    int smokeVertexCount = 0;
    int envBlendVertexCount = 0;
    int envTriangleCount = 0;
    int envTextureCount = 0;
    int envTextureUploads = 0;
    int maxTextureSize = 4096;
    quint64 staticSignature = 0;
    quint64 fixtureSignature = 0;
    bool staticValid = false;
    bool fixtureValid = false;
    bool useRayQueryPipeline = false;

    PFN_vkCreateAccelerationStructureKHR pCreateAS = nullptr;
    PFN_vkDestroyAccelerationStructureKHR pDestroyAS = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR pGetASBuildSizes = nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR pCmdBuildAS = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR pGetASDeviceAddress = nullptr;

    struct AccelerationData
    {
        VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        quint64 signature = 0;
        bool valid = false;
    };
    AccelerationData staticBlas;
    AccelerationData fixtureBlas;
    VkAccelerationStructureKHR tlas = VK_NULL_HANDLE;
    VkBuffer tlasBuffer = VK_NULL_HANDLE;
    VkDeviceMemory tlasMemory = VK_NULL_HANDLE;
    VkBuffer tlasInstanceBuffer = VK_NULL_HANDLE;
    VkDeviceMemory tlasInstanceMemory = VK_NULL_HANDLE;
    VkDeviceSize tlasInstanceCapacity = 0;
    bool tlasValid = false;
    bool tlasDirty = true;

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
    EnvTexture defaultOverlay;

    // Direct-to-OpenXR target rendering (second eye + external images/overlay).
    VkDescriptorSet directToneSet[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkFormat externalFormat = VK_FORMAT_UNDEFINED;
    VkRenderPass externalRenderPass = VK_NULL_HANDLE;
    VkPipeline externalTonemapPipeline = VK_NULL_HANDLE;
    struct TargetView
    {
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
    };
    std::vector<TargetView> targetViews;
    struct OverlaySlot
    {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkBuffer staging = VK_NULL_HANDLE;
        VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
        void *stagingMapped = nullptr;
        VkDeviceSize stagingCapacity = 0;
        VkFormat format = VK_FORMAT_UNDEFINED;
        int width = 0;
        int height = 0;
    };
    OverlaySlot overlaySlots[2];

    // The displays: all of them show parts of one picture that changes all the time
    VkPipeline screenPipeline = VK_NULL_HANDLE;
    VkDescriptorSet screenSet = VK_NULL_HANDLE;
    VkSampler screenSampler = VK_NULL_HANDLE;
    EnvTexture screenTexture;
    QSize screenSize;
    uint32_t screenLevels = 1;
    qint64 screenKey = 0;               //!< QImage::cacheKey() of what is in the texture
    bool screenDirty = false;           //!< the staging buffer has a new picture
    VkBuffer screenStagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory screenStagingMemory = VK_NULL_HANDLE;
    void *screenStagingMapped = nullptr;
    VkBuffer screenBuffer = VK_NULL_HANDLE;
    VkDeviceMemory screenMemory = VK_NULL_HANDLE;
    VkDeviceSize screenCapacity = 0;
    int screenVertexCount = 0;

    VkShaderModule createShaderModule(const uint32_t *code, size_t wordCount)
    {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = wordCount * sizeof(uint32_t);
        info.pCode = code;
        VkShaderModule mod = VK_NULL_HANDLE;
        if (vkCreateShaderModule(device, &info, nullptr, &mod) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        return mod;
    }

    uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props)
    {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i)
            if ((typeBits & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & props) == props)
                return i;
        return UINT32_MAX;
    }

    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                      VkMemoryPropertyFlags props, VkBuffer &buffer,
                      VkDeviceMemory &memory)
    {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = qMax<VkDeviceSize>(size, 16);
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer(device, &info, nullptr, &buffer) != VK_SUCCESS)
            return false;
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, buffer, &req);
        uint32_t type = UINT32_MAX;
        if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
        {
            // Prefer cached host memory for CPU readback/write staging; the
            // uncached coherent type is dramatically slower for large images.
            type = findMemoryType(req.memoryTypeBits,
                                  props | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        }
        if (type == UINT32_MAX)
            type = findMemoryType(req.memoryTypeBits, props);
        if (type == UINT32_MAX)
            return false;
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = type;
        if (vkAllocateMemory(device, &alloc, nullptr, &memory) != VK_SUCCESS)
            return false;
        if (vkBindBufferMemory(device, buffer, memory, 0) != VK_SUCCESS)
            return false;
        return true;
    }

    bool createImage(uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage,
                     VkImage &image, VkDeviceMemory &memory)
    {
        VkImageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        info.imageType = VK_IMAGE_TYPE_2D;
        info.extent = { w, h, 1 };
        info.mipLevels = 1;
        info.arrayLayers = 1;
        info.format = format;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        info.usage = usage;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(device, &info, nullptr, &image) != VK_SUCCESS)
            return false;
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, image, &req);
        const uint32_t type = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (type == UINT32_MAX)
            return false;
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = type;
        if (vkAllocateMemory(device, &alloc, nullptr, &memory) != VK_SUCCESS)
            return false;
        if (vkBindImageMemory(device, image, memory, 0) != VK_SUCCESS)
            return false;
        return true;
    }

    VkImageView createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspect)
    {
        VkImageViewCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        info.image = image;
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = format;
        info.subresourceRange = { aspect, 0, 1, 0, 1 };
        VkImageView view = VK_NULL_HANDLE;
        if (vkCreateImageView(device, &info, nullptr, &view) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        return view;
    }

    bool createImage3D(uint32_t w, uint32_t h, uint32_t d, VkFormat format,
                       VkImageUsageFlags usage, VkImage &image, VkDeviceMemory &memory)
    {
        VkImageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        info.imageType = VK_IMAGE_TYPE_3D;
        info.extent = { w, h, d };
        info.mipLevels = 1;
        info.arrayLayers = 1;
        info.format = format;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        info.usage = usage;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(device, &info, nullptr, &image) != VK_SUCCESS)
            return false;
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, image, &req);
        const uint32_t type = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (type == UINT32_MAX)
            return false;
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = type;
        if (vkAllocateMemory(device, &alloc, nullptr, &memory) != VK_SUCCESS)
            return false;
        return vkBindImageMemory(device, image, memory, 0) == VK_SUCCESS;
    }

    VkImageView createImageView3D(VkImage image, VkFormat format, VkImageAspectFlags aspect)
    {
        VkImageViewCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        info.image = image;
        info.viewType = VK_IMAGE_VIEW_TYPE_3D;
        info.format = format;
        info.subresourceRange = { aspect, 0, 1, 0, 1 };
        VkImageView view = VK_NULL_HANDLE;
        if (vkCreateImageView(device, &info, nullptr, &view) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        return view;
    }

    bool upload3DImage(VkImage image, uint32_t w, uint32_t h, uint32_t d,
                       const void *data, size_t bytes)
    {
        VkBuffer tempBuffer = VK_NULL_HANDLE;
        VkDeviceMemory tempMemory = VK_NULL_HANDLE;
        if (!createBuffer(VkDeviceSize(bytes), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          tempBuffer, tempMemory))
            return false;
        void *mapped = nullptr;
        if (vkMapMemory(device, tempMemory, 0, bytes, 0, &mapped) != VK_SUCCESS)
        {
            vkDestroyBuffer(device, tempBuffer, nullptr);
            vkFreeMemory(device, tempMemory, nullptr);
            return false;
        }
        memcpy(mapped, data, bytes);
        vkUnmapMemory(device, tempMemory);
        VkCommandBuffer cb = VK_NULL_HANDLE;
        VkCommandBufferAllocateInfo cbai{};
        cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cbai.commandPool = commandPool;
        cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cbai.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &cbai, &cb) != VK_SUCCESS)
        {
            vkDestroyBuffer(device, tempBuffer, nullptr);
            vkFreeMemory(device, tempMemory, nullptr);
            return false;
        }
        VkCommandBufferBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cb, &bi);
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &barrier);
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { w, h, d };
        vkCmdCopyBufferToImage(cb, tempBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               1, &region);
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &barrier);
        vkEndCommandBuffer(cb);
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cb;
        vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);
        vkFreeCommandBuffers(device, commandPool, 1, &cb);
        vkDestroyBuffer(device, tempBuffer, nullptr);
        vkFreeMemory(device, tempMemory, nullptr);
        return true;
    }

    void destroyTarget()
    {
        if (device == VK_NULL_HANDLE)
            return;
        if (hdrFramebuffer) { vkDestroyFramebuffer(device, hdrFramebuffer, nullptr); hdrFramebuffer = VK_NULL_HANDLE; }
        if (outputFramebuffer) { vkDestroyFramebuffer(device, outputFramebuffer, nullptr); outputFramebuffer = VK_NULL_HANDLE; }
        if (volumeFramebuffer) { vkDestroyFramebuffer(device, volumeFramebuffer, nullptr); volumeFramebuffer = VK_NULL_HANDLE; }
        if (hdrView) { vkDestroyImageView(device, hdrView, nullptr); hdrView = VK_NULL_HANDLE; }
        if (outputView) { vkDestroyImageView(device, outputView, nullptr); outputView = VK_NULL_HANDLE; }
        if (depthView) { vkDestroyImageView(device, depthView, nullptr); depthView = VK_NULL_HANDLE; }
        if (volumeView) { vkDestroyImageView(device, volumeView, nullptr); volumeView = VK_NULL_HANDLE; }
        if (hdrImage) { vkDestroyImage(device, hdrImage, nullptr); hdrImage = VK_NULL_HANDLE; }
        if (outputImage) { vkDestroyImage(device, outputImage, nullptr); outputImage = VK_NULL_HANDLE; }
        if (depthImage) { vkDestroyImage(device, depthImage, nullptr); depthImage = VK_NULL_HANDLE; }
        if (volumeImage) { vkDestroyImage(device, volumeImage, nullptr); volumeImage = VK_NULL_HANDLE; }
        if (hdrMemory) { vkFreeMemory(device, hdrMemory, nullptr); hdrMemory = VK_NULL_HANDLE; }
        if (outputMemory) { vkFreeMemory(device, outputMemory, nullptr); outputMemory = VK_NULL_HANDLE; }
        if (depthMemory) { vkFreeMemory(device, depthMemory, nullptr); depthMemory = VK_NULL_HANDLE; }
        if (volumeMemory) { vkFreeMemory(device, volumeMemory, nullptr); volumeMemory = VK_NULL_HANDLE; }
        if (stagingMapped) { vkUnmapMemory(device, stagingMemory); stagingMapped = nullptr; }
        if (stagingBuffer) { vkDestroyBuffer(device, stagingBuffer, nullptr); stagingBuffer = VK_NULL_HANDLE; }
        if (stagingMemory) { vkFreeMemory(device, stagingMemory, nullptr); stagingMemory = VK_NULL_HANDLE; }
        stagingSize = 0;
        targetWidth = 0;
        targetHeight = 0;
        volumeWidth = 0;
        volumeHeight = 0;
    }

    VkFormat chooseDepthFormat()
    {
        const VkFormat candidates[] = { VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT };
        for (VkFormat format : candidates)
        {
            VkFormatProperties props{};
            vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &props);
            if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
                return format;
        }
        return VK_FORMAT_D32_SFLOAT;
    }

    bool createRenderPasses()
    {
        depthFormat = chooseDepthFormat();

        VkAttachmentDescription color{};
        color.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkAttachmentDescription depth{};
        depth.format = depthFormat;
        depth.samples = VK_SAMPLE_COUNT_1_BIT;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depth.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depth.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkAttachmentReference depthRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;
        subpass.pDepthStencilAttachment = &depthRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                           VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                           VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        VkAttachmentDescription attachments[] = { color, depth };
        VkRenderPassCreateInfo rp{};
        rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rp.attachmentCount = 2;
        rp.pAttachments = attachments;
        rp.subpassCount = 1;
        rp.pSubpasses = &subpass;
        rp.dependencyCount = 1;
        rp.pDependencies = &dep;
        if (vkCreateRenderPass(device, &rp, nullptr, &hdrRenderPass) != VK_SUCCESS)
            return false;

        VkAttachmentDescription out{};
        out.format = VK_FORMAT_R8G8B8A8_UNORM;
        out.samples = VK_SAMPLE_COUNT_1_BIT;
        out.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        out.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        out.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        out.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        out.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        out.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        VkAttachmentReference outRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription outSub{};
        outSub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        outSub.colorAttachmentCount = 1;
        outSub.pColorAttachments = &outRef;
        VkSubpassDependency outDep{};
        outDep.srcSubpass = VK_SUBPASS_EXTERNAL;
        outDep.dstSubpass = 0;
        outDep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        outDep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        outDep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo rp2{};
        rp2.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rp2.attachmentCount = 1;
        rp2.pAttachments = &out;
        rp2.subpassCount = 1;
        rp2.pSubpasses = &outSub;
        rp2.dependencyCount = 1;
        rp2.pDependencies = &outDep;
        if (vkCreateRenderPass(device, &rp2, nullptr, &outputRenderPass) != VK_SUCCESS)
            return false;

        VkAttachmentDescription vol{};
        vol.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        vol.samples = VK_SAMPLE_COUNT_1_BIT;
        vol.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        vol.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        vol.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        vol.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        vol.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        vol.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkAttachmentReference volRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription volSub{};
        volSub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        volSub.colorAttachmentCount = 1;
        volSub.pColorAttachments = &volRef;
        VkSubpassDependency volDep{};
        volDep.srcSubpass = VK_SUBPASS_EXTERNAL;
        volDep.dstSubpass = 0;
        volDep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        volDep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        volDep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo rp3{};
        rp3.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rp3.attachmentCount = 1;
        rp3.pAttachments = &vol;
        rp3.subpassCount = 1;
        rp3.pSubpasses = &volSub;
        rp3.dependencyCount = 1;
        rp3.pDependencies = &volDep;
        if (vkCreateRenderPass(device, &rp3, nullptr, &volumeRenderPass) != VK_SUCCESS)
            return false;
        return true;
    }

    VkPipeline createFullscreenPipeline(VkShaderModule vert, VkShaderModule frag,
                                        VkPipelineLayout layout, VkRenderPass renderPass)
    {
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vert;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = frag;
        stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport viewport{ 0, 0, 1, 1, 0, 1 };
        VkRect2D scissor{ { 0, 0 }, { 1, 1 } };
        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.pViewports = &viewport;
        vp.scissorCount = 1;
        vp.pScissors = &scissor;
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                             VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;
        VkPipelineDynamicStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        ds.dynamicStateCount = 2;
        ds.pDynamicStates = dyn;
        VkPipelineDepthStencilStateCreateInfo dss{};
        dss.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        VkGraphicsPipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &vi;
        info.pInputAssemblyState = &ia;
        info.pViewportState = &vp;
        info.pRasterizationState = &rs;
        info.pMultisampleState = &ms;
        info.pDepthStencilState = &dss;
        info.pColorBlendState = &cb;
        info.pDynamicState = &ds;
        info.layout = layout;
        info.renderPass = renderPass;
        info.subpass = 0;
        VkPipeline pipeline = VK_NULL_HANDLE;
        if (vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &pipeline) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        return pipeline;
    }

    bool createTonemapResources()
    {
        VkDescriptorSetLayoutBinding bindings[4]{};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[2].binding = 2;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[2].descriptorCount = 1;
        bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[3].binding = 3;
        bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[3].descriptorCount = 1;
        bindings[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo dsl{};
        dsl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        dsl.bindingCount = 4;
        dsl.pBindings = bindings;
        if (vkCreateDescriptorSetLayout(device, &dsl, nullptr, &tonemapSetLayout) != VK_SUCCESS)
            return false;

        VkPushConstantRange dummy{};
        Q_UNUSED(dummy);
        VkPipelineLayoutCreateInfo pl{};
        pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &tonemapSetLayout;
        if (vkCreatePipelineLayout(device, &pl, nullptr, &tonemapLayout) != VK_SUCCESS)
            return false;

        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = VK_FILTER_LINEAR;
        si.minFilter = VK_FILTER_LINEAR;
        si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.maxLod = 1.0f;
        if (vkCreateSampler(device, &si, nullptr, &hdrSampler) != VK_SUCCESS)
            return false;
        if (vkCreateSampler(device, &si, nullptr, &overlaySampler) != VK_SUCCESS)
            return false;

        if (!createBuffer(sizeof(P3DToneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          toneUniformBuffer, toneUniformMemory))
            return false;
        vkMapMemory(device, toneUniformMemory, 0, sizeof(P3DToneUniforms), 0, &toneUniformMapped);
        memset(toneUniformMapped, 0, sizeof(P3DToneUniforms));

        VkShaderModule vert = createShaderModule(p3d_fullscreen_vert,
                                                  sizeof(p3d_fullscreen_vert) / sizeof(uint32_t));
        VkShaderModule frag = createShaderModule(p3d_tonemap_frag,
                                                  sizeof(p3d_tonemap_frag) / sizeof(uint32_t));
        if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE)
        {
            if (vert) vkDestroyShaderModule(device, vert, nullptr);
            if (frag) vkDestroyShaderModule(device, frag, nullptr);
            return false;
        }
        tonemapPipeline = createFullscreenPipeline(vert, frag, tonemapLayout, outputRenderPass);
        vkDestroyShaderModule(device, vert, nullptr);
        vkDestroyShaderModule(device, frag, nullptr);
        return tonemapPipeline != VK_NULL_HANDLE;
    }

    bool ensureTarget(int width, int height, QString *error)
    {
        if (width <= 0 || height <= 0)
        {
            if (error) *error = QStringLiteral("invalid viewport size");
            return false;
        }
        if (width == targetWidth && height == targetHeight && hdrImage != VK_NULL_HANDLE)
            return true;

        vkDeviceWaitIdle(device);
        destroyTarget();

        if (!createImage(uint32_t(width), uint32_t(height), VK_FORMAT_R16G16B16A16_SFLOAT,
                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         hdrImage, hdrMemory) ||
            !createImage(uint32_t(width), uint32_t(height), VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                         outputImage, outputMemory) ||
            !createImage(uint32_t(width), uint32_t(height), depthFormat,
                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         depthImage, depthMemory))
        {
            if (error) *error = QStringLiteral("failed to create Vulkan render targets");
            return false;
        }
        volumeWidth = qMax(1, width / 3);
        volumeHeight = qMax(1, height / 3);
        if (!createImage(uint32_t(volumeWidth), uint32_t(volumeHeight),
                         VK_FORMAT_R16G16B16A16_SFLOAT,
                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         volumeImage, volumeMemory))
        {
            if (error) *error = QStringLiteral("failed to create Vulkan volume target");
            return false;
        }
        hdrView = createImageView(hdrImage, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT);
        outputView = createImageView(outputImage, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);
        depthView = createImageView(depthImage, depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT);
        volumeView = createImageView(volumeImage, VK_FORMAT_R16G16B16A16_SFLOAT,
                                     VK_IMAGE_ASPECT_COLOR_BIT);

        VkImageView hdrAttachments[] = { hdrView, depthView };
        VkFramebufferCreateInfo fb{};
        fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb.renderPass = hdrRenderPass;
        fb.attachmentCount = 2;
        fb.pAttachments = hdrAttachments;
        fb.width = uint32_t(width);
        fb.height = uint32_t(height);
        fb.layers = 1;
        if (vkCreateFramebuffer(device, &fb, nullptr, &hdrFramebuffer) != VK_SUCCESS)
            return false;

        VkFramebufferCreateInfo fb2{};
        fb2.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb2.renderPass = outputRenderPass;
        fb2.attachmentCount = 1;
        fb2.pAttachments = &outputView;
        fb2.width = uint32_t(width);
        fb2.height = uint32_t(height);
        fb2.layers = 1;
        if (vkCreateFramebuffer(device, &fb2, nullptr, &outputFramebuffer) != VK_SUCCESS)
            return false;

        VkFramebufferCreateInfo fb3{};
        fb3.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb3.renderPass = volumeRenderPass;
        fb3.attachmentCount = 1;
        fb3.pAttachments = &volumeView;
        fb3.width = uint32_t(volumeWidth);
        fb3.height = uint32_t(volumeHeight);
        fb3.layers = 1;
        if (vkCreateFramebuffer(device, &fb3, nullptr, &volumeFramebuffer) != VK_SUCCESS)
            return false;

        if (!createBuffer(VkDeviceSize(width) * VkDeviceSize(height) * 4,
                          VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          stagingBuffer, stagingMemory))
        {
            if (error) *error = QStringLiteral("failed to create Vulkan staging buffer");
            return false;
        }
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, stagingBuffer, &req);
        stagingSize = req.size;
        if (vkMapMemory(device, stagingMemory, 0, stagingSize, 0, &stagingMapped) != VK_SUCCESS)
        {
            if (error) *error = QStringLiteral("failed to map Vulkan staging buffer");
            return false;
        }

        updateTonemapDescriptor();
        updateVolumeDepthDescriptor();
        updateDirectTonemapDescriptor(0);
        updateDirectTonemapDescriptor(1);

        targetWidth = width;
        targetHeight = height;
        return true;
    }

    void destroyDeviceObjects()
    {
        if (device == VK_NULL_HANDLE)
            return;
        vkDeviceWaitIdle(device);
        destroyDirectResources();
        destroyTarget();
        destroyAccelerationStructures();
        if (opaquePipeline) { vkDestroyPipeline(device, opaquePipeline, nullptr); opaquePipeline = VK_NULL_HANDLE; }
        if (rtPipeline) { vkDestroyPipeline(device, rtPipeline, nullptr); rtPipeline = VK_NULL_HANDLE; }
        if (linePipeline) { vkDestroyPipeline(device, linePipeline, nullptr); linePipeline = VK_NULL_HANDLE; }
        if (beamPipeline) { vkDestroyPipeline(device, beamPipeline, nullptr); beamPipeline = VK_NULL_HANDLE; }
        if (smokePipeline) { vkDestroyPipeline(device, smokePipeline, nullptr); smokePipeline = VK_NULL_HANDLE; }
        if (volumePipeline) { vkDestroyPipeline(device, volumePipeline, nullptr); volumePipeline = VK_NULL_HANDLE; }
        if (envBlendPipeline) { vkDestroyPipeline(device, envBlendPipeline, nullptr); envBlendPipeline = VK_NULL_HANDLE; }
        if (rtBlendPipeline) { vkDestroyPipeline(device, rtBlendPipeline, nullptr); rtBlendPipeline = VK_NULL_HANDLE; }
        destroyEnvironmentTextures(true);
        destroyScreenTexture();
        if (screenPipeline) { vkDestroyPipeline(device, screenPipeline, nullptr); screenPipeline = VK_NULL_HANDLE; }
        if (screenSampler) { vkDestroySampler(device, screenSampler, nullptr); screenSampler = VK_NULL_HANDLE; }
        if (screenBuffer) { vkDestroyBuffer(device, screenBuffer, nullptr); screenBuffer = VK_NULL_HANDLE; }
        if (screenMemory) { vkFreeMemory(device, screenMemory, nullptr); screenMemory = VK_NULL_HANDLE; }
        if (envBlendBuffer) { vkDestroyBuffer(device, envBlendBuffer, nullptr); envBlendBuffer = VK_NULL_HANDLE; }
        if (envBlendMemory) { vkFreeMemory(device, envBlendMemory, nullptr); envBlendMemory = VK_NULL_HANDLE; }
        if (scenePipelineLayout) { vkDestroyPipelineLayout(device, scenePipelineLayout, nullptr); scenePipelineLayout = VK_NULL_HANDLE; }
        if (sceneRtPipelineLayout) { vkDestroyPipelineLayout(device, sceneRtPipelineLayout, nullptr); sceneRtPipelineLayout = VK_NULL_HANDLE; }
        if (sceneSetLayout) { vkDestroyDescriptorSetLayout(device, sceneSetLayout, nullptr); sceneSetLayout = VK_NULL_HANDLE; }
        if (sceneRtSetLayout) { vkDestroyDescriptorSetLayout(device, sceneRtSetLayout, nullptr); sceneRtSetLayout = VK_NULL_HANDLE; }
        if (descriptorPool) { vkDestroyDescriptorPool(device, descriptorPool, nullptr); descriptorPool = VK_NULL_HANDLE; }
        if (staticBuffer) { vkDestroyBuffer(device, staticBuffer, nullptr); staticBuffer = VK_NULL_HANDLE; }
        if (staticMemory) { vkFreeMemory(device, staticMemory, nullptr); staticMemory = VK_NULL_HANDLE; }
        if (fixtureBuffer) { vkDestroyBuffer(device, fixtureBuffer, nullptr); fixtureBuffer = VK_NULL_HANDLE; }
        if (fixtureMemory) { vkFreeMemory(device, fixtureMemory, nullptr); fixtureMemory = VK_NULL_HANDLE; }
        if (lineBuffer) { vkDestroyBuffer(device, lineBuffer, nullptr); lineBuffer = VK_NULL_HANDLE; }
        if (lineMemory) { vkFreeMemory(device, lineMemory, nullptr); lineMemory = VK_NULL_HANDLE; }
        if (beamBuffer) { vkDestroyBuffer(device, beamBuffer, nullptr); beamBuffer = VK_NULL_HANDLE; }
        if (beamMemory) { vkFreeMemory(device, beamMemory, nullptr); beamMemory = VK_NULL_HANDLE; }
        if (smokeBuffer) { vkDestroyBuffer(device, smokeBuffer, nullptr); smokeBuffer = VK_NULL_HANDLE; }
        if (smokeMemory) { vkFreeMemory(device, smokeMemory, nullptr); smokeMemory = VK_NULL_HANDLE; }
        if (uboBuffer) { vkDestroyBuffer(device, uboBuffer, nullptr); uboBuffer = VK_NULL_HANDLE; }
        if (uboMemory) { vkFreeMemory(device, uboMemory, nullptr); uboMemory = VK_NULL_HANDLE; }
        if (uboBuffer2) { vkDestroyBuffer(device, uboBuffer2, nullptr); uboBuffer2 = VK_NULL_HANDLE; }
        if (uboMemory2) { vkFreeMemory(device, uboMemory2, nullptr); uboMemory2 = VK_NULL_HANDLE; }
        if (lightsBuffer) { vkDestroyBuffer(device, lightsBuffer, nullptr); lightsBuffer = VK_NULL_HANDLE; }
        if (lightsMemory) { vkFreeMemory(device, lightsMemory, nullptr); lightsMemory = VK_NULL_HANDLE; }
        if (volumeUniformBuffer) { vkDestroyBuffer(device, volumeUniformBuffer, nullptr); volumeUniformBuffer = VK_NULL_HANDLE; }
        if (volumeUniformMemory) { vkFreeMemory(device, volumeUniformMemory, nullptr); volumeUniformMemory = VK_NULL_HANDLE; }
        if (volumeUniformBuffer2) { vkDestroyBuffer(device, volumeUniformBuffer2, nullptr); volumeUniformBuffer2 = VK_NULL_HANDLE; }
        if (volumeUniformMemory2) { vkFreeMemory(device, volumeUniformMemory2, nullptr); volumeUniformMemory2 = VK_NULL_HANDLE; }
        if (densityStagingBuffer) { vkDestroyBuffer(device, densityStagingBuffer, nullptr); densityStagingBuffer = VK_NULL_HANDLE; }
        if (densityStagingMemory) { vkFreeMemory(device, densityStagingMemory, nullptr); densityStagingMemory = VK_NULL_HANDLE; }
        if (densityView) { vkDestroyImageView(device, densityView, nullptr); densityView = VK_NULL_HANDLE; }
        if (densityImage) { vkDestroyImage(device, densityImage, nullptr); densityImage = VK_NULL_HANDLE; }
        if (densityMemory) { vkFreeMemory(device, densityMemory, nullptr); densityMemory = VK_NULL_HANDLE; }
        if (noiseView) { vkDestroyImageView(device, noiseView, nullptr); noiseView = VK_NULL_HANDLE; }
        if (noiseImage) { vkDestroyImage(device, noiseImage, nullptr); noiseImage = VK_NULL_HANDLE; }
        if (noiseMemory) { vkFreeMemory(device, noiseMemory, nullptr); noiseMemory = VK_NULL_HANDLE; }
        if (volumeSampler) { vkDestroySampler(device, volumeSampler, nullptr); volumeSampler = VK_NULL_HANDLE; }
        if (volumeNoiseSampler) { vkDestroySampler(device, volumeNoiseSampler, nullptr); volumeNoiseSampler = VK_NULL_HANDLE; }
        if (volumeDepthSampler) { vkDestroySampler(device, volumeDepthSampler, nullptr); volumeDepthSampler = VK_NULL_HANDLE; }
        if (volumePipelineLayout) { vkDestroyPipelineLayout(device, volumePipelineLayout, nullptr); volumePipelineLayout = VK_NULL_HANDLE; }
        if (volumeSetLayout) { vkDestroyDescriptorSetLayout(device, volumeSetLayout, nullptr); volumeSetLayout = VK_NULL_HANDLE; }
        if (defaultOverlay.view) { vkDestroyImageView(device, defaultOverlay.view, nullptr); defaultOverlay.view = VK_NULL_HANDLE; }
        if (defaultOverlay.image) { vkDestroyImage(device, defaultOverlay.image, nullptr); defaultOverlay.image = VK_NULL_HANDLE; }
        if (defaultOverlay.memory) { vkFreeMemory(device, defaultOverlay.memory, nullptr); defaultOverlay.memory = VK_NULL_HANDLE; }
        defaultOverlay.valid = false;
        if (overlaySampler) { vkDestroySampler(device, overlaySampler, nullptr); overlaySampler = VK_NULL_HANDLE; }
        if (tonemapPipeline) { vkDestroyPipeline(device, tonemapPipeline, nullptr); tonemapPipeline = VK_NULL_HANDLE; }
        if (tonemapLayout) { vkDestroyPipelineLayout(device, tonemapLayout, nullptr); tonemapLayout = VK_NULL_HANDLE; }
        if (tonemapSetLayout) { vkDestroyDescriptorSetLayout(device, tonemapSetLayout, nullptr); tonemapSetLayout = VK_NULL_HANDLE; }
        if (hdrSampler) { vkDestroySampler(device, hdrSampler, nullptr); hdrSampler = VK_NULL_HANDLE; }
        if (toneUniformBuffer) { vkDestroyBuffer(device, toneUniformBuffer, nullptr); toneUniformBuffer = VK_NULL_HANDLE; }
        if (toneUniformMemory) { vkFreeMemory(device, toneUniformMemory, nullptr); toneUniformMemory = VK_NULL_HANDLE; }
        if (hdrRenderPass) { vkDestroyRenderPass(device, hdrRenderPass, nullptr); hdrRenderPass = VK_NULL_HANDLE; }
        if (outputRenderPass) { vkDestroyRenderPass(device, outputRenderPass, nullptr); outputRenderPass = VK_NULL_HANDLE; }
        if (volumeRenderPass) { vkDestroyRenderPass(device, volumeRenderPass, nullptr); volumeRenderPass = VK_NULL_HANDLE; }
        if (pipelineCache) { vkDestroyPipelineCache(device, pipelineCache, nullptr); pipelineCache = VK_NULL_HANDLE; }
        if (queryPool) { vkDestroyQueryPool(device, queryPool, nullptr); queryPool = VK_NULL_HANDLE; }
        if (fence) { vkDestroyFence(device, fence, nullptr); fence = VK_NULL_HANDLE; }
        if (commandPool) { vkDestroyCommandPool(device, commandPool, nullptr); commandPool = VK_NULL_HANDLE; }
        if (ownsDevice)
            vkDestroyDevice(device, nullptr);
        device = VK_NULL_HANDLE;
    }

    bool ensureMappedBuffer(VkBuffer &buf, VkDeviceMemory &mem, VkDeviceSize &capacity,
                            const void *data, size_t bytes,
                            VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    bool buildAccelerationStructures(const Preview3DSceneFrame &frame, QString *error);
    bool buildBlas(AccelerationData &as, VkBuffer vertexBuffer, int vertexCount,
                   quint64 signature, QString *error);
    void destroyAccelerationStructures();
    void updateRayQueryDescriptors();
    VkPipeline makeScenePipeline(VkShaderModule vert, VkShaderModule frag,
                                 VkPipelineLayout layout, VkPrimitiveTopology topology,
                                 bool depthWrite, int blendMode);
    bool createSceneResources(QString *error);
    bool createVolumeResources(QString *error);
    void updateTonemapDescriptor();
    void updateVolumeDepthDescriptor();
    bool prepareVolume(const Preview3DSceneFrame &frame, const QMatrix4x4 &vp,
                       size_t lightCount, int slot = 0, bool updateDensity = true);
    bool uploadGeometry(const Preview3DSceneFrame &frame, int width, int height, QString *error);
    void buildStaticGeometry(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out,
                             std::vector<P3DVertex> *blendOut = nullptr) const;
    bool createEnvironmentTexture(const QImage &image, EnvTexture &out, QString *error);
    bool ensureEnvironmentTextures(const Preview3DSceneFrame &frame, QString *error);
    void destroyEnvironmentTextures(bool includeWhite);
    void updateEnvironmentTextureDescriptors();
    bool createScreenResources(QString *error);
    bool createScreenTexture(const QSize &size, QString *error);
    void destroyScreenTexture();
    bool uploadScreens(const Preview3DSceneFrame &frame, QString *error);
    void copyScreenPicture(VkCommandBuffer cmd);
    void buildFixtureGeometry(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out) const;
    void buildLights(const Preview3DSceneFrame &frame, std::vector<P3DLight> &out) const;
    void buildUnlitGeometry(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &lines,
                            std::vector<P3DVertex> &beams, std::vector<P3DVertex> &smoke) const;
    bool createInstance(QString *error);
    bool createDevice(QString *error);
    bool createCommands(QString *error);
    void updateAutoTier(double gpuMs, bool stereo);
    bool loadExternalDevice(const Preview3DExternalVulkan &context, QString *error);
    bool ensureExternalTargetResources(VkFormat format, QString *error);
    VkFramebuffer targetFramebuffer(const Preview3DRenderTarget &target, QString *error);
    bool ensureOverlaySlot(int slot, int width, int height, VkFormat format, QString *error);
    void updateDirectTonemapDescriptor(int slot);
    void destroyDirectResources();
    bool prepareSceneUniforms(const Preview3DSceneFrame &frame, int width, int height,
                              int slot, QString *error);
    void recordFramePasses(VkCommandBuffer cmd, const Preview3DSceneFrame &frame,
                           int width, int height, int slot,
                           VkRenderPass outPass, VkFramebuffer outFramebuffer,
                           VkPipeline tonePipeline, VkDescriptorSet toneSet,
                           bool copyOutputToStaging, bool uploadDensity, bool uploadScreen);
};

bool Preview3DVulkanRenderer::Impl::ensureMappedBuffer(VkBuffer &buf, VkDeviceMemory &mem,
                                                      VkDeviceSize &capacity,
                                                      const void *data, size_t bytes,
                                                      VkBufferUsageFlags usage)
{
    if (bytes == 0)
        return true;
    if (capacity < bytes || buf == VK_NULL_HANDLE)
    {
        if (buf != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(device, buf, nullptr);
            buf = VK_NULL_HANDLE;
        }
        if (mem != VK_NULL_HANDLE)
        {
            vkFreeMemory(device, mem, nullptr);
            mem = VK_NULL_HANDLE;
        }
        if (!createBuffer(VkDeviceSize(bytes), usage,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          buf, mem))
            return false;
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, buf, &req);
        capacity = req.size;
    }
    void *mapped = nullptr;
    if (vkMapMemory(device, mem, 0, bytes, 0, &mapped) != VK_SUCCESS)
        return false;
    memcpy(mapped, data, bytes);
    vkUnmapMemory(device, mem);
    return true;
}

VkPipeline Preview3DVulkanRenderer::Impl::makeScenePipeline(
        VkShaderModule vert, VkShaderModule frag, VkPipelineLayout layout,
        VkPrimitiveTopology topology, bool depthWrite, int blendMode)
{
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = sizeof(P3DVertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attrs[6]{};
    attrs[0].location = 0;
    attrs[0].binding = 0;
    attrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attrs[0].offset = offsetof(P3DVertex, pos);
    attrs[1].location = 1;
    attrs[1].binding = 0;
    attrs[1].format = VK_FORMAT_R32G32B32_SFLOAT;
    attrs[1].offset = offsetof(P3DVertex, normal);
    attrs[2].location = 2;
    attrs[2].binding = 0;
    attrs[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attrs[2].offset = offsetof(P3DVertex, color);
    attrs[3].location = 3;
    attrs[3].binding = 0;
    attrs[3].format = VK_FORMAT_R32G32_SFLOAT;
    attrs[3].offset = offsetof(P3DVertex, uv);
    attrs[4].location = 4;
    attrs[4].binding = 0;
    attrs[4].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attrs[4].offset = offsetof(P3DVertex, material);
    attrs[5].location = 5;
    attrs[5].binding = 0;
    attrs[5].format = VK_FORMAT_R32_SFLOAT;
    attrs[5].offset = offsetof(P3DVertex, envMask);
    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &binding;
    vi.vertexAttributeDescriptionCount = 6;
    vi.pVertexAttributeDescriptions = attrs;
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = topology;
    VkViewport viewport{ 0, 0, 1, 1, 0, 1 };
    VkRect2D scissor{ { 0, 0 }, { 1, 1 } };
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.pViewports = &viewport;
    vp.scissorCount = 1;
    vp.pScissors = &scissor;
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo dss{};
    dss.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    dss.depthTestEnable = VK_TRUE;
    dss.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
    dss.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState cba{};
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (blendMode == 1)
    {
        cba.blendEnable = VK_TRUE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    else if (blendMode == 2)
    {
        cba.blendEnable = VK_TRUE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &cba;
    VkPipelineDynamicStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    ds.dynamicStateCount = 2;
    ds.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &vi;
    info.pInputAssemblyState = &ia;
    info.pViewportState = &vp;
    info.pRasterizationState = &rs;
    info.pMultisampleState = &ms;
    info.pDepthStencilState = &dss;
    info.pColorBlendState = &cb;
    info.pDynamicState = &ds;
    info.layout = layout;
    info.renderPass = hdrRenderPass;
    info.subpass = 0;
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &pipeline) != VK_SUCCESS)
        return VK_NULL_HANDLE;
    return pipeline;
}

bool Preview3DVulkanRenderer::Impl::createSceneResources(QString *error)
{
    // Descriptor set layouts (raster and ray query variants).
    VkDescriptorSetLayoutBinding bindings[3]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[2].binding = 3;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[2].descriptorCount = P3D_MAX_ENV_TEXTURES;
    bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dsl{};
    dsl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl.bindingCount = 3;
    dsl.pBindings = bindings;
    if (!checkVk(vkCreateDescriptorSetLayout(device, &dsl, nullptr, &sceneSetLayout),
                 "vkCreateDescriptorSetLayout", error))
        return false;

    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &sceneSetLayout;
    if (!checkVk(vkCreatePipelineLayout(device, &pl, nullptr, &scenePipelineLayout),
                 "vkCreatePipelineLayout", error))
        return false;

    if (rayQuery && accelerationStructure)
    {
        VkDescriptorSetLayoutBinding rtBindings[4]{};
        rtBindings[0] = bindings[0];
        rtBindings[1] = bindings[1];
        rtBindings[2].binding = 2;
        rtBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        rtBindings[2].descriptorCount = 1;
        rtBindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        rtBindings[3] = bindings[2];
        VkDescriptorSetLayoutCreateInfo rtl{};
        rtl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        rtl.bindingCount = 4;
        rtl.pBindings = rtBindings;
        if (!checkVk(vkCreateDescriptorSetLayout(device, &rtl, nullptr, &sceneRtSetLayout),
                     "vkCreateDescriptorSetLayout(rt)", error))
            return false;
        VkPipelineLayoutCreateInfo rpl = pl;
        rpl.pSetLayouts = &sceneRtSetLayout;
        if (!checkVk(vkCreatePipelineLayout(device, &rpl, nullptr, &sceneRtPipelineLayout),
                     "vkCreatePipelineLayout(rt)", error))
            return false;
    }

    if (!createBuffer(sizeof(P3DUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      uboBuffer, uboMemory) ||
        !createBuffer(sizeof(P3DUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      uboBuffer2, uboMemory2) ||
        !createBuffer(P3D_MAX_LIGHTS * sizeof(P3DLight), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      lightsBuffer, lightsMemory))
    {
        if (error) *error = QStringLiteral("failed to allocate Vulkan scene buffers");
        return false;
    }
    vkMapMemory(device, uboMemory, 0, sizeof(P3DUniforms), 0, &uboMapped);
    vkMapMemory(device, uboMemory2, 0, sizeof(P3DUniforms), 0, &uboMapped2);
    vkMapMemory(device, lightsMemory, 0, P3D_MAX_LIGHTS * sizeof(P3DLight), 0, &lightsMapped);

    VkDescriptorPoolSize poolSizes[4]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[0].descriptorCount = 128;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[1].descriptorCount = 32;
    poolSizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[2].descriptorCount = 16;
    poolSizes[3].type = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    poolSizes[3].descriptorCount = 8;
    VkDescriptorPoolCreateInfo dpi{};
    dpi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpi.maxSets = 20;
    dpi.poolSizeCount = 4;
    dpi.pPoolSizes = poolSizes;
    if (!checkVk(vkCreateDescriptorPool(device, &dpi, nullptr, &descriptorPool),
                 "vkCreateDescriptorPool", error))
        return false;

    auto allocateSet = [&](VkDescriptorSetLayout layout, VkDescriptorSet &set) {
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = descriptorPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        return checkVk(vkAllocateDescriptorSets(device, &ai, &set),
                       "vkAllocateDescriptorSets", error);
    };
    if (!allocateSet(sceneSetLayout, sceneSet) ||
        !allocateSet(sceneSetLayout, sceneSet2))
        return false;
    if (sceneRtSetLayout != VK_NULL_HANDLE &&
        (!allocateSet(sceneRtSetLayout, sceneRtSet) ||
         !allocateSet(sceneRtSetLayout, sceneRtSet2)))
        return false;
    if (!allocateSet(tonemapSetLayout, tonemapSet) ||
        !allocateSet(tonemapSetLayout, directToneSet[0]) ||
        !allocateSet(tonemapSetLayout, directToneSet[1]))
        return false;

    VkDescriptorBufferInfo uboInfo{ uboBuffer, 0, sizeof(P3DUniforms) };
    VkDescriptorBufferInfo uboInfo2{ uboBuffer2, 0, sizeof(P3DUniforms) };
    VkDescriptorBufferInfo lightInfo{ lightsBuffer, 0, P3D_MAX_LIGHTS * sizeof(P3DLight) };
    auto writeSceneDescriptors = [&](VkDescriptorSet set, VkDescriptorBufferInfo &ubo) {
        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = set;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &ubo;
        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = set;
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[1].pBufferInfo = &lightInfo;
        vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
    };
    writeSceneDescriptors(sceneSet, uboInfo);
    writeSceneDescriptors(sceneSet2, uboInfo2);
    if (sceneRtSet != VK_NULL_HANDLE)
    {
        writeSceneDescriptors(sceneRtSet, uboInfo);
        writeSceneDescriptors(sceneRtSet2, uboInfo2);
    }

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.maxLod = 16.0f;
    if (!checkVk(vkCreateSampler(device, &samplerInfo, nullptr, &envTextures.sampler),
                 "vkCreateSampler(env)", error))
        return false;
    QImage white(1, 1, QImage::Format_RGBA8888);
    white.fill(Qt::white);
    if (!createEnvironmentTexture(white, envTextures.white, error))
        return false;
    QImage transparent(1, 1, QImage::Format_ARGB32_Premultiplied);
    transparent.fill(Qt::transparent);
    if (!createEnvironmentTexture(transparent, defaultOverlay, error))
        return false;
    updateEnvironmentTextureDescriptors();

    VkShaderModule vert = createShaderModule(p3d_preview3d_vert,
                                              sizeof(p3d_preview3d_vert) / sizeof(uint32_t));
    VkShaderModule frag = createShaderModule(p3d_preview3d_frag,
                                              sizeof(p3d_preview3d_frag) / sizeof(uint32_t));
    if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("failed to create preview3d shader modules");
        return false;
    }
    opaquePipeline = makeScenePipeline(vert, frag, scenePipelineLayout,
                                       VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true, 0);
    envBlendPipeline = makeScenePipeline(vert, frag, scenePipelineLayout,
                                         VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, false, 2);
    vkDestroyShaderModule(device, frag, nullptr);
    if (opaquePipeline == VK_NULL_HANDLE || envBlendPipeline == VK_NULL_HANDLE)
    {
        vkDestroyShaderModule(device, vert, nullptr);
        if (error) *error = QStringLiteral("failed to create opaque pipeline");
        return false;
    }
    if (sceneRtPipelineLayout != VK_NULL_HANDLE)
    {
        VkShaderModule rtFrag = createShaderModule(p3d_preview3d_rt_frag,
                                                    sizeof(p3d_preview3d_rt_frag) / sizeof(uint32_t));
        if (rtFrag != VK_NULL_HANDLE)
        {
            rtPipeline = makeScenePipeline(vert, rtFrag, sceneRtPipelineLayout,
                                           VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true, 0);
            rtBlendPipeline = makeScenePipeline(vert, rtFrag, sceneRtPipelineLayout,
                                                VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, false, 2);
            vkDestroyShaderModule(device, rtFrag, nullptr);
        }
    }
    vkDestroyShaderModule(device, vert, nullptr);

    VkShaderModule uvert = createShaderModule(p3d_unlit_vert,
                                               sizeof(p3d_unlit_vert) / sizeof(uint32_t));
    VkShaderModule ufrag = createShaderModule(p3d_unlit_frag,
                                               sizeof(p3d_unlit_frag) / sizeof(uint32_t));
    if (uvert == VK_NULL_HANDLE || ufrag == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("failed to create unlit shader modules");
        return false;
    }
    linePipeline = makeScenePipeline(uvert, ufrag, scenePipelineLayout,
                                     VK_PRIMITIVE_TOPOLOGY_LINE_LIST, false, 0);
    beamPipeline = makeScenePipeline(uvert, ufrag, scenePipelineLayout,
                                     VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, false, 1);
    smokePipeline = makeScenePipeline(uvert, ufrag, scenePipelineLayout,
                                      VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, false, 2);
    vkDestroyShaderModule(device, uvert, nullptr);
    vkDestroyShaderModule(device, ufrag, nullptr);
    if (linePipeline == VK_NULL_HANDLE || beamPipeline == VK_NULL_HANDLE ||
        smokePipeline == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("failed to create unlit pipelines");
        return false;
    }
    return createScreenResources(error);
}

bool Preview3DVulkanRenderer::Impl::createScreenResources(QString *error)
{
    for (int slot = 0; slot < 2; ++slot)
    {
        VkDescriptorSet &set = slot == 0 ? screenSet : screenSet2;
        VkDescriptorSetAllocateInfo dsai{};
        dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool = descriptorPool;
        dsai.descriptorSetCount = 1;
        dsai.pSetLayouts = &sceneSetLayout;
        if (!checkVk(vkAllocateDescriptorSets(device, &dsai, &set),
                     "vkAllocateDescriptorSets(screens)", error))
            return false;
        VkDescriptorBufferInfo uboInfo{ slot == 0 ? uboBuffer : uboBuffer2, 0, sizeof(P3DUniforms) };
        VkDescriptorBufferInfo lightInfo{ lightsBuffer, 0, P3D_MAX_LIGHTS * sizeof(P3DLight) };
        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = set;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &uboInfo;
        writes[1] = writes[0];
        writes[1].dstBinding = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[1].pBufferInfo = &lightInfo;
        vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
    }

    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.maxLod = 16.0f;
    if (!checkVk(vkCreateSampler(device, &info, nullptr, &screenSampler),
                 "vkCreateSampler(screens)", error))
        return false;

    VkShaderModule vert = createShaderModule(p3d_preview3d_vert,
                                              sizeof(p3d_preview3d_vert) / sizeof(uint32_t));
    VkShaderModule frag = createShaderModule(p3d_screen_frag,
                                              sizeof(p3d_screen_frag) / sizeof(uint32_t));
    if (vert != VK_NULL_HANDLE && frag != VK_NULL_HANDLE)
        screenPipeline = makeScenePipeline(vert, frag, scenePipelineLayout,
                                           VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true, 0);
    if (vert) vkDestroyShaderModule(device, vert, nullptr);
    if (frag) vkDestroyShaderModule(device, frag, nullptr);
    if (screenPipeline == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("failed to create the pipeline of the screens");
        return false;
    }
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

    VkDescriptorImageInfo infos[P3D_MAX_ENV_TEXTURES]{};
    for (VkDescriptorImageInfo &info : infos)
    {
        info.sampler = screenSampler;
        info.imageView = screenTexture.view;
        info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkDescriptorSet screenSets[2] = { screenSet, screenSet2 };
    VkWriteDescriptorSet writes[2]{};
    int count = 0;
    for (VkDescriptorSet set : screenSets)
    {
        if (set == VK_NULL_HANDLE)
            continue;
        writes[count] = VkWriteDescriptorSet{};
        writes[count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[count].dstSet = set;
        writes[count].dstBinding = 3;
        writes[count].descriptorCount = P3D_MAX_ENV_TEXTURES;
        writes[count].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[count].pImageInfo = infos;
        ++count;
    }
    if (count > 0)
        vkUpdateDescriptorSets(device, uint32_t(count), writes, 0, nullptr);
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
    if (!ensureMappedBuffer(screenBuffer, screenMemory, screenCapacity, verts.data(),
                            verts.size() * sizeof(P3DVertex)))
    {
        if (error) *error = QStringLiteral("failed to upload the screens");
        return false;
    }
    screenVertexCount = int(verts.size());
    return true;
}

/** From the staging buffer into the texture, with its smaller copies. Outside of a render pass. */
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
           VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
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
               VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    change(screenLevels - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
           VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
           VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    screenDirty = false;
}

bool Preview3DVulkanRenderer::Impl::createVolumeResources(QString *error)
{
    VkDescriptorSetLayoutBinding bindings[5]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[3].binding = 3;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[4].binding = 4;
    bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[4].descriptorCount = 1;
    bindings[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dsl{};
    dsl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl.bindingCount = 5;
    dsl.pBindings = bindings;
    if (!checkVk(vkCreateDescriptorSetLayout(device, &dsl, nullptr, &volumeSetLayout),
                 "vkCreateDescriptorSetLayout(volume)", error))
        return false;
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &volumeSetLayout;
    if (!checkVk(vkCreatePipelineLayout(device, &pl, nullptr, &volumePipelineLayout),
                 "vkCreatePipelineLayout(volume)", error))
        return false;

    auto makeSampler = [&](VkFilter filter, VkSamplerAddressMode address,
                           VkSampler &out) {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = filter;
        si.minFilter = filter;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = address;
        si.addressModeV = address;
        si.addressModeW = address;
        si.maxLod = 0.0f;
        return checkVk(vkCreateSampler(device, &si, nullptr, &out),
                       "vkCreateSampler(volume)", error);
    };
    if (!makeSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, volumeSampler) ||
        !makeSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, volumeNoiseSampler) ||
        !makeSampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, volumeDepthSampler))
        return false;

    if (!createBuffer(sizeof(P3DVolumeUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      volumeUniformBuffer, volumeUniformMemory) ||
        !createBuffer(sizeof(P3DVolumeUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      volumeUniformBuffer2, volumeUniformMemory2))
    {
        if (error) *error = QStringLiteral("failed to allocate volume uniform buffer");
        return false;
    }
    vkMapMemory(device, volumeUniformMemory, 0, sizeof(P3DVolumeUniforms), 0, &volumeUniformMapped);
    vkMapMemory(device, volumeUniformMemory2, 0, sizeof(P3DVolumeUniforms), 0, &volumeUniformMapped2);
    memset(volumeUniformMapped, 0, sizeof(P3DVolumeUniforms));
    memset(volumeUniformMapped2, 0, sizeof(P3DVolumeUniforms));

    const size_t densityBytes = size_t(P3D_DENSITY_X) * P3D_DENSITY_Y * P3D_DENSITY_Z * 2;
    if (!createImage3D(P3D_DENSITY_X, P3D_DENSITY_Y, P3D_DENSITY_Z, VK_FORMAT_R16_UNORM,
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                       densityImage, densityMemory))
    {
        if (error) *error = QStringLiteral("failed to create volume density texture");
        return false;
    }
    densityView = createImageView3D(densityImage, VK_FORMAT_R16_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);
    if (densityView == VK_NULL_HANDLE ||
        !createBuffer(VkDeviceSize(densityBytes), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                      VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      densityStagingBuffer, densityStagingMemory))
    {
        if (error) *error = QStringLiteral("failed to allocate volume density staging");
        return false;
    }
    vkMapMemory(device, densityStagingMemory, 0, densityBytes, 0, &densityStagingMapped);
    memset(densityStagingMapped, 0, densityBytes);
    densityScratch.assign(size_t(P3D_DENSITY_X) * P3D_DENSITY_Y * P3D_DENSITY_Z, 0.0f);
    densityInitialized = false;
    densityDirty = true;
    densitySignature = 0;

    if (!createImage3D(P3D_NOISE_SIZE, P3D_NOISE_SIZE, P3D_NOISE_SIZE, VK_FORMAT_R8_UNORM,
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                       noiseImage, noiseMemory))
    {
        if (error) *error = QStringLiteral("failed to create volume noise texture");
        return false;
    }
    noiseView = createImageView3D(noiseImage, VK_FORMAT_R8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);
    std::vector<uint8_t> noiseData(size_t(P3D_NOISE_SIZE) * P3D_NOISE_SIZE * P3D_NOISE_SIZE);
    quint64 rng = 0x9E3779B97F4A7C15ULL;
    for (uint8_t &v : noiseData)
    {
        rng ^= rng >> 12;
        rng ^= rng << 25;
        rng ^= rng >> 27;
        v = uint8_t((rng * 2685821657736338717ULL) >> 56);
    }
    if (noiseView == VK_NULL_HANDLE ||
        !upload3DImage(noiseImage, P3D_NOISE_SIZE, P3D_NOISE_SIZE, P3D_NOISE_SIZE,
                       noiseData.data(), noiseData.size()))
    {
        if (error) *error = QStringLiteral("failed to upload volume noise texture");
        return false;
    }

    for (int slot = 0; slot < 2; ++slot)
    {
        VkDescriptorSet &set = slot == 0 ? volumeSet : volumeSet2;
        VkDescriptorSetAllocateInfo dsai{};
        dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool = descriptorPool;
        dsai.descriptorSetCount = 1;
        dsai.pSetLayouts = &volumeSetLayout;
        if (!checkVk(vkAllocateDescriptorSets(device, &dsai, &set),
                     "vkAllocateDescriptorSets(volume)", error))
            return false;
    }

    VkDescriptorBufferInfo lightInfo{ lightsBuffer, 0, P3D_MAX_LIGHTS * sizeof(P3DLight) };
    VkDescriptorBufferInfo volumeInfo[2] = {
        { volumeUniformBuffer, 0, sizeof(P3DVolumeUniforms) },
        { volumeUniformBuffer2, 0, sizeof(P3DVolumeUniforms) }
    };
    VkDescriptorImageInfo densityInfo{};
    densityInfo.sampler = volumeSampler;
    densityInfo.imageView = densityView;
    densityInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo noiseInfo{};
    noiseInfo.sampler = volumeNoiseSampler;
    noiseInfo.imageView = noiseView;
    noiseInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorSet sets[2] = { volumeSet, volumeSet2 };
    for (int slot = 0; slot < 2; ++slot)
    {
        VkWriteDescriptorSet writes[4]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = sets[slot];
        writes[0].dstBinding = 1;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[0].pBufferInfo = &lightInfo;
        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = sets[slot];
        writes[1].dstBinding = 2;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[1].pBufferInfo = &volumeInfo[slot];
        writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[2].dstSet = sets[slot];
        writes[2].dstBinding = 3;
        writes[2].descriptorCount = 1;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[2].pImageInfo = &densityInfo;
        writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[3].dstSet = sets[slot];
        writes[3].dstBinding = 4;
        writes[3].descriptorCount = 1;
        writes[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[3].pImageInfo = &noiseInfo;
        vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
    }

    VkShaderModule vert = createShaderModule(p3d_fullscreen_vert,
                                              sizeof(p3d_fullscreen_vert) / sizeof(uint32_t));
    VkShaderModule frag = createShaderModule(p3d_volumetric_frag,
                                              sizeof(p3d_volumetric_frag) / sizeof(uint32_t));
    if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE)
    {
        if (vert) vkDestroyShaderModule(device, vert, nullptr);
        if (frag) vkDestroyShaderModule(device, frag, nullptr);
        if (error) *error = QStringLiteral("failed to create volumetric shader modules");
        return false;
    }
    volumePipeline = createFullscreenPipeline(vert, frag, volumePipelineLayout,
                                              volumeRenderPass);
    vkDestroyShaderModule(device, vert, nullptr);
    vkDestroyShaderModule(device, frag, nullptr);
    if (volumePipeline == VK_NULL_HANDLE)
    {
        if (error) *error = QStringLiteral("failed to create volumetric pipeline");
        return false;
    }
    volumeClock.start();
    return true;
}

void Preview3DVulkanRenderer::Impl::updateVolumeDepthDescriptor()
{
    if (volumeSet == VK_NULL_HANDLE || depthView == VK_NULL_HANDLE ||
        volumeDepthSampler == VK_NULL_HANDLE)
        return;
    VkDescriptorImageInfo depthInfo{};
    depthInfo.sampler = volumeDepthSampler;
    depthInfo.imageView = depthView;
    depthInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    VkDescriptorSet sets[2] = { volumeSet, volumeSet2 };
    VkWriteDescriptorSet writes[2]{};
    int count = 0;
    for (VkDescriptorSet set : sets)
    {
        if (set == VK_NULL_HANDLE)
            continue;
        writes[count] = VkWriteDescriptorSet{};
        writes[count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[count].dstSet = set;
        writes[count].dstBinding = 0;
        writes[count].descriptorCount = 1;
        writes[count].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[count].pImageInfo = &depthInfo;
        ++count;
    }
    if (count > 0)
        vkUpdateDescriptorSets(device, uint32_t(count), writes, 0, nullptr);
}

void Preview3DVulkanRenderer::Impl::updateTonemapDescriptor()
{
    if (tonemapSet == VK_NULL_HANDLE || hdrView == VK_NULL_HANDLE ||
        volumeView == VK_NULL_HANDLE)
        return;
    VkDescriptorImageInfo imageInfo{};
    imageInfo.sampler = hdrSampler;
    imageInfo.imageView = hdrView;
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo volumeInfo{};
    volumeInfo.sampler = hdrSampler;
    volumeInfo.imageView = volumeView;
    volumeInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo overlayInfo{};
    overlayInfo.sampler = overlaySampler;
    overlayInfo.imageView = defaultOverlay.view;
    overlayInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorBufferInfo bufferInfo{ toneUniformBuffer, 0, sizeof(P3DToneUniforms) };
    VkWriteDescriptorSet writes[4]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = tonemapSet;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[0].pImageInfo = &imageInfo;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = tonemapSet;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[1].pBufferInfo = &bufferInfo;
    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = tonemapSet;
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].pImageInfo = &volumeInfo;
    writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[3].dstSet = tonemapSet;
    writes[3].dstBinding = 3;
    writes[3].descriptorCount = 1;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[3].pImageInfo = &overlayInfo;
    vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
}

namespace
{

QVector4D srgbToLinear(const QColor &c, float alpha)
{
    auto lin = [](float v) {
        v = qBound(0.0f, v, 1.0f);
        return (v <= 0.04045f) ? (v / 12.92f) : qPow((v + 0.055f) / 1.055f, 2.4f);
    };
    const QColor color = c.isValid() ? c : QColor(220, 220, 220);
    return QVector4D(lin(float(color.redF())), lin(float(color.greenF())),
                     lin(float(color.blueF())), alpha);
}

QQuaternion fixtureRot(const FixtureInstance &fi)
{
    return QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), fi.yaw)
         * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), fi.pitch);
}

QColor fixtureColor(const FixtureInstance &fi)
{
    if (fi.live)
        return fi.liveColor;
    return fi.color;
}

preview3d::RoomBounds roomFromFrame(const Preview3DSceneFrame &frame)
{
    preview3d::RoomBounds room;
    room.minX = frame.roomX0;
    room.maxX = frame.roomX1;
    room.minY = frame.roomY0;
    room.maxY = frame.roomY1;
    room.minZ = frame.zFloor;
    room.maxZ = frame.zTop;
    room.stageX = frame.stageX;
    room.stageY = frame.stageY;
    return room;
}

bool environmentActive(const Preview3DSceneFrame &frame)
{
    return frame.environment.mode == preview3d::EnvironmentMode::Imported &&
           !frame.environmentAsset.isNull() && frame.environmentAsset->isValid();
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

} // namespace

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
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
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

void Preview3DVulkanRenderer::Impl::updateEnvironmentTextureDescriptors()
{
    if (sceneSet == VK_NULL_HANDLE || envTextures.sampler == VK_NULL_HANDLE)
        return;
    VkDescriptorImageInfo infos[P3D_MAX_ENV_TEXTURES]{};
    for (int i = 0; i < P3D_MAX_ENV_TEXTURES; ++i)
    {
        const EnvTexture *tex = &envTextures.white;
        if (i < int(envTextures.textures.size()) && envTextures.textures[i].valid)
            tex = &envTextures.textures[i];
        infos[i].sampler = envTextures.sampler;
        infos[i].imageView = tex->view;
        infos[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkDescriptorSet sets[4] = { sceneSet, sceneSet2, sceneRtSet, sceneRtSet2 };
    VkWriteDescriptorSet writes[4]{};
    int count = 0;
    for (VkDescriptorSet set : sets)
    {
        if (set == VK_NULL_HANDLE)
            continue;
        writes[count] = VkWriteDescriptorSet{};
        writes[count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[count].dstSet = set;
        writes[count].dstBinding = 3;
        writes[count].descriptorCount = P3D_MAX_ENV_TEXTURES;
        writes[count].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[count].pImageInfo = infos;
        ++count;
    }
    if (count > 0)
        vkUpdateDescriptorSets(device, uint32_t(count), writes, 0, nullptr);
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
    updateEnvironmentTextureDescriptors();
    return true;
}

void Preview3DVulkanRenderer::Impl::buildStaticGeometry(
        const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out,
        std::vector<P3DVertex> *blendOut) const
{
    out.clear();
    if (blendOut != nullptr)
        blendOut->clear();
    const bool envActive = environmentActive(frame);
    const bool fadeEnvironment = frame.environmentOpacity < 0.9995;
    const bool envInBlend = fadeEnvironment && (envActive || (frame.roomX1 > frame.roomX0 &&
            frame.roomY1 > frame.roomY0 && frame.zTop > frame.zFloor));
    std::vector<P3DVertex> *envTarget = (envInBlend && blendOut != nullptr) ? blendOut : &out;
    if (!envActive && frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0 &&
        frame.zTop > frame.zFloor)
    {
        const float z = float(frame.zFloor);
        appendQuad(*envTarget, QVector3D(float(frame.roomX0), float(frame.roomY0), z),
                   QVector3D(float(frame.roomX1), float(frame.roomY0), z),
                   QVector3D(float(frame.roomX1), float(frame.roomY1), z),
                   QVector3D(float(frame.roomX0), float(frame.roomY1), z),
                   QVector3D(0, 0, 1), srgbToLinear(QColor(40, 49, 61)), 1.0f);
        // Invisible cuboid walls/ceiling: black/transparent unless hit by
        // fixture light (marked with envMask 2 so ambient/sky is skipped).
        const float x0 = float(frame.roomX0), x1 = float(frame.roomX1);
        const float y0 = float(frame.roomY0), y1 = float(frame.roomY1);
        const float z0 = float(frame.zFloor), z1 = float(frame.zTop);
        const QVector4D wall = srgbToLinear(QColor(172, 176, 182));
        appendQuad(*envTarget, QVector3D(x0, y1, z0), QVector3D(x1, y1, z0),
                   QVector3D(x1, y1, z1), QVector3D(x0, y1, z1),
                   QVector3D(0, -1, 0), wall, 2.0f);
        appendQuad(*envTarget, QVector3D(x0, y0, z0), QVector3D(x1, y0, z0),
                   QVector3D(x1, y0, z1), QVector3D(x0, y0, z1),
                   QVector3D(0, 1, 0), wall, 2.0f);
        appendQuad(*envTarget, QVector3D(x0, y0, z0), QVector3D(x0, y1, z0),
                   QVector3D(x0, y1, z1), QVector3D(x0, y0, z1),
                   QVector3D(1, 0, 0), wall, 2.0f);
        appendQuad(*envTarget, QVector3D(x1, y0, z0), QVector3D(x1, y1, z0),
                   QVector3D(x1, y1, z1), QVector3D(x1, y0, z1),
                   QVector3D(-1, 0, 0), wall, 2.0f);
        appendQuad(*envTarget, QVector3D(x0, y0, z1), QVector3D(x1, y0, z1),
                   QVector3D(x1, y1, z1), QVector3D(x0, y1, z1),
                   QVector3D(0, 0, -1), wall, 2.0f);
    }
    if (frame.stageX > 0.0 && frame.stageY > 0.0)
    {
        const double bottom = qMin(frame.zFloor, -0.05);
        const QVector3D c(float(frame.stageX * 0.5), float(frame.stageY * 0.5),
                          float((bottom + 0.0) * 0.5));
        const QVector3D size(float(frame.stageX), float(frame.stageY),
                             float(-bottom));
        appendBox(out, c, QQuaternion(), size, srgbToLinear(QColor(64, 48, 36)));
    }
    for (const Preview3DTrussSegmentSnapshot &seg : frame.trussSegments)
    {
        const QVector3D delta = seg.b - seg.a;
        const float len = delta.length();
        if (len < 1e-4f)
            continue;
        const QVector3D dir = delta / len;
        QQuaternion rot = QQuaternion::rotationTo(QVector3D(0, 1, 0), dir);
        const QVector4D color = srgbToLinear(seg.color.darker(seg.chord ? 100 : 130));
        appendCylinder(out, (seg.a + seg.b) * 0.5f, rot, qMax(0.008, seg.radius),
                       len, color, 6);
    }
    for (const Preview3DTrussConnectorSnapshot &connector : frame.trussConnectors)
    {
        const QVector3D dir = connector.direction.normalized();
        const QVector4D color = srgbToLinear(connector.color);
        if (connector.width > 0.001 && connector.height > 0.001)
        {
            QQuaternion rot = connector.rotation;
            if (QVector3D::dotProduct(rot.rotatedVector(QVector3D(1, 0, 0)), dir) < 0.95f)
                rot = QQuaternion::rotationTo(QVector3D(1, 0, 0), dir);
            appendBox(out, connector.pos, rot,
                      QVector3D(float(connector.length), float(connector.width),
                                float(connector.height)), color);
        }
        else
        {
            const QQuaternion rot = QQuaternion::rotationTo(QVector3D(0, 1, 0), dir);
            appendCylinder(out, connector.pos, rot, connector.radius,
                           connector.length, color, 12);
        }
    }
    for (const Preview3DMolletonSurfaceSnapshot &surface : frame.molletonSurfaces)
        appendMolletonCurtain(out, surface);
    for (const Preview3DPropSnapshot &prop : frame.props)
    {
        if (prop.cylinder)
            appendCylinder(out, prop.pos, prop.rotation, prop.size.x() * 0.5, prop.size.y(),
                           srgbToLinear(prop.color), 14);
        else
            appendBox(out, prop.pos, prop.rotation, prop.size, srgbToLinear(prop.color));
    }

    builtEnvTriangles = 0;
    if (!envActive)
        return;
    const preview3d::ImportedModel &model = frame.environmentAsset->model;
    const preview3d::RoomBounds room = roomFromFrame(frame);
    const QVector<int> matTexture = envTextures.materialTexture;
    for (const preview3d::ImportedMeshPart &part : model.parts)
    {
        preview3d::ImportedMaterial mat;
        if (part.materialIndex >= 0 && part.materialIndex < model.materials.size())
            mat = model.materials.at(part.materialIndex);
        const bool blended = (mat.alphaMode == preview3d::ImportedMaterial::AlphaMode::Blend);
        std::vector<P3DVertex> &target = ((blended || envInBlend) && blendOut != nullptr)
                ? *blendOut : out;
        if (blended && blendOut == nullptr)
            continue;
        const QVector<quint32> *indices = &part.indices;
        if (frame.environmentLod >= 2 && !part.lod2Indices.isEmpty())
            indices = &part.lod2Indices;
        else if (frame.environmentLod >= 1 && !part.lod1Indices.isEmpty())
            indices = &part.lod1Indices;
        const int texIndex = (part.materialIndex >= 0 && part.materialIndex < matTexture.size())
                ? matTexture.at(part.materialIndex) : -1;
        double alphaCode = 0.0;
        if (blended)
            alphaCode = -1.0;
        else if (mat.alphaMode == preview3d::ImportedMaterial::AlphaMode::Mask)
            alphaCode = qBound(0.001, mat.alphaCutoff > 0.0 ? mat.alphaCutoff : 0.5, 1.0);
        const QVector4D materialVec(float(texIndex), float(mat.metallic),
                                    float(mat.roughness), float(alphaCode));
        const QVector4D color = srgbToLinear(mat.baseColor, float(mat.baseColor.alphaF()));
        const bool hasNormals = part.normals.size() == part.positions.size();
        const bool hasUvs = part.texCoords.size() == part.positions.size();
        for (int i = 0; i + 2 < indices->size(); i += 3)
        {
            const int ia = int(indices->at(i));
            const int ib = int(indices->at(i + 1));
            const int ic = int(indices->at(i + 2));
            if (ia >= part.positions.size() || ib >= part.positions.size() ||
                ic >= part.positions.size())
                continue;
            const QVector3D la = part.positions.at(ia);
            const QVector3D lb = part.positions.at(ib);
            const QVector3D lc = part.positions.at(ic);
            const QVector3D faceNormal = QVector3D::crossProduct(lb - la, lc - la);
            if (!qIsFinite(faceNormal.x()) || faceNormal.lengthSquared() < 1e-12f)
                continue;
            const QVector3D worldA = model.worldPoint(frame.environment, room, la);
            const QVector3D worldB = model.worldPoint(frame.environment, room, lb);
            const QVector3D worldC = model.worldPoint(frame.environment, room, lc);
            const int idx[3] = { ia, ib, ic };
            const QVector3D worldPos[3] = { worldA, worldB, worldC };
            for (int k = 0; k < 3; ++k)
            {
                const int vi = idx[k];
                const QVector3D localNormal = hasNormals
                        ? part.normals.at(vi) : faceNormal.normalized();
                const QVector3D worldNormal = hasNormals
                        ? model.worldNormal(frame.environment, localNormal)
                        : [&]() {
                            QVector3D n = QVector3D::crossProduct(worldB - worldA, worldC - worldA);
                            return n.lengthSquared() > 1e-12f
                                    ? n.normalized() : QVector3D(0, 0, 1);
                          }();
                const QVector2D uv = hasUvs ? part.texCoords.at(vi) : QVector2D();
                appendVert(target, worldPos[k], worldNormal, color, uv, materialVec, 1.0f);
            }
            if (blended)
                builtEnvTriangles += 1;
            else
                builtEnvTriangles += 1;
        }
    }
}

void Preview3DVulkanRenderer::Impl::buildFixtureGeometry(
        const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out) const
{
    out.clear();
    const QVector4D shell = srgbToLinear(QColor(58, 60, 66));
    const QVector4D metal = srgbToLinear(QColor(78, 82, 89));
    for (const FixtureInstance &fi : frame.fixtures)
    {
        if (!fi.visible)
            continue;
        const QVector3D pos = fi.pos;
        const QVector3D size(qMax(0.05f, fi.size.x()), qMax(0.05f, fi.size.y()),
                             qMax(0.05f, fi.size.z()));
        const QQuaternion rot = fixtureRot(fi);
        const bool live = fi.live;
        const double inten = live ? fi.liveIntensity : 1.0;
        const QColor baseColor = fixtureColor(fi);
        // Emissive lenses only when actually emitting: live output in operate
        // or Design live preview, or the explicit static beam preview.
        const bool lensLit = live
                ? (fi.model == FixtureModel::Smoke
                   ? fi.lightIntensity > 0.02 : inten > 0.02)
                : frame.beamPreview;
        const QVector4D lens = lensLit
                ? srgbToLinear(baseColor, 0.2f)
                : srgbToLinear(QColor(10, 10, 12));
        const double yHalf = size.y() * 0.5;

        switch (fi.model)
        {
        case FixtureModel::Dimmer:
            appendBox(out, pos, rot, size, shell);
            appendBox(out, pos + rot.rotatedVector(QVector3D(0, yHalf + 0.004f, 0)),
                      rot, QVector3D(size.x() * 0.8f, 0.01f, size.z() * 0.65f),
                      srgbToLinear(QColor(25, 26, 30)));
            break;
        case FixtureModel::Lamp:
        {
            const double radius = qMax(0.05, qMax(size.x(), size.z()) * 0.5);
            const double len = qMax(double(size.y()), radius * 1.3);
            appendCylinder(out, pos, rot, radius, len, shell, 14);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, float(len * 0.5 + 0.02), 0)),
                           rot, radius * 0.8, 0.02, lens, 14);
            break;
        }
        case FixtureModel::Bar:
        {
            appendBox(out, pos, rot, size, shell);
            const int cols = qMax(1, fi.ledCols);
            const int rows = qMax(1, fi.ledRows);
            const double dx = size.x() / cols;
            const double dz = size.z() / rows;
            int drawn = 0;
            for (int r = 0; r < rows && drawn < 32; ++r)
            {
                for (int c = 0; c < cols && drawn < 32; ++c, ++drawn)
                {
                    const QVector3D local(-size.x() * 0.5f + float(dx * (c + 0.5)),
                                          float(yHalf + 0.006),
                                          -size.z() * 0.5f + float(dz * (r + 0.5)));
                    QColor pc = baseColor;
                    double headInten = inten;
                    const int idx = r * cols + c;
                    if (live && !fi.liveHeads.isEmpty())
                    {
                        pc = fi.liveHeads.at(idx % fi.liveHeads.size());
                        if (idx < fi.liveHeadIntensity.size())
                            headInten = fi.liveHeadIntensity.at(idx);
                    }
                    const bool headLit = live ? (headInten > 0.02) : frame.beamPreview;
                    const QVector4D lc = headLit
                            ? srgbToLinear(pc, 0.2f) : srgbToLinear(QColor(10, 10, 12));
                    appendBox(out, pos + rot.rotatedVector(local), rot,
                              QVector3D(qMax(0.012f, float(qMin(dx, dz) * 0.7)),
                                        0.008f,
                                        qMax(0.012f, float(qMin(dx, dz) * 0.7))), lc);
                }
            }
            if (fi.hasWhiteBar)
            {
                const bool barLit = live ? (fi.whiteBarIntensity > 0.02)
                                         : frame.beamPreview;
                const QVector4D barColor = barLit
                        ? srgbToLinear(fi.whiteBarColor, 0.2f)
                        : srgbToLinear(QColor(10, 10, 12));
                appendBox(out, pos + rot.rotatedVector(QVector3D(0.0f, yHalf + 0.01f, 0.0f)),
                          rot, QVector3D(size.x() * 0.9f, 0.012f,
                                         qMax(0.012f, size.z() * 0.12f)), barColor);
            }
            break;
        }
        case FixtureModel::Derby:
        {
            const double radius = qMax(0.05, qMax(size.x(), size.y()) * 0.42);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, 0, -size.z() * 0.3f)),
                           rot, radius, qMax(0.04, size.z() * 0.35), shell, 14);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, 0, size.z() * 0.15f)),
                           rot, radius * 0.8, qMax(0.04, size.z() * 0.3), lens, 14);
            break;
        }
        case FixtureModel::MovingHead:
        {
            appendBox(out, pos + QVector3D(0, 0, size.z() * 0.42f), QQuaternion(),
                      QVector3D(size.x() * 0.85f, size.y() * 0.7f, size.z() * 0.16f), shell);
            appendBox(out, pos + QVector3D(0, 0, size.z() * 0.28f), QQuaternion(),
                      QVector3D(size.x() * 0.3f, size.y() * 0.4f, size.z() * 0.25f), metal);
            QQuaternion head = rot;
            if (live && fi.liveDirValid)
                head = QQuaternion::rotationTo(QVector3D(0, 1, 0), fi.liveDir.normalized());
            appendCylinder(out, pos + head.rotatedVector(QVector3D(0, 0.05f, 0)), head,
                           qMax(0.05, size.x() * 0.32), size.x() * 0.7, shell, 12);
            appendCylinder(out, pos + head.rotatedVector(QVector3D(0, float(size.x() * 0.36 + 0.05), 0)),
                           head, qMax(0.04, size.x() * 0.24), 0.02, lens, 12);
            break;
        }
        case FixtureModel::Scanner:
        {
            appendBox(out, pos + QVector3D(0, 0, -size.z() * 0.22f), rot,
                      QVector3D(size.x(), size.y(), size.z() * 0.55f), shell);
            QQuaternion head = rot;
            if (live && fi.liveDirValid)
                head = QQuaternion::rotationTo(QVector3D(0, 1, 0), fi.liveDir.normalized());
            appendBox(out, pos + QVector3D(0, 0, size.z() * 0.22f), head,
                      QVector3D(size.x() * 0.6f, size.y() * 0.55f, size.z() * 0.4f), metal);
            appendCylinder(out, pos + QVector3D(0, 0, size.z() * 0.24f)
                           + head.rotatedVector(QVector3D(0, size.y() * 0.3f, 0)),
                           head, qMin(size.x(), size.y()) * 0.16, 0.02, lens, 10);
            break;
        }
        case FixtureModel::Strobe:
        {
            appendBox(out, pos, rot, size, shell);
            const QList<Preview3DPropSnapshot> segments = strobeSegments(fi, rot);
            for (const Preview3DPropSnapshot &segment : segments)
                appendBox(out, segment.pos, segment.rotation, segment.size,
                          srgbToLinear(segment.color, segment.color.value() > 60 ? 0.2f : 1.0f));
            if (!segments.isEmpty())
                break;
            appendBox(out, pos + rot.rotatedVector(QVector3D(0, yHalf + 0.006f, 0)),
                      rot, QVector3D(size.x() * 0.85f, 0.01f, size.z() * 0.62f), lens);
            break;
        }
        case FixtureModel::Laser:
            appendBox(out, pos, rot, size, shell);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, yHalf + 0.008f, 0)),
                           rot, qMin(size.x(), size.z()) * 0.16, 0.015, lens, 10);
            break;
        case FixtureModel::Smoke:
            appendBox(out, pos, rot, size, shell);
            appendCylinder(out, pos + rot.rotatedVector(
                               QVector3D(0, yHalf * 0.96f, size.z() * 0.26f)),
                           rot, qMax(0.015, qMin(size.x(), size.z()) * 0.12),
                           size.y() * 0.32, metal, 10);
            if (fi.hasLight)
            {
                const double li = live ? fi.lightIntensity : 1.0;
                const bool lightLit = live ? (li > 0.02) : frame.beamPreview;
                const QVector4D lc = lightLit
                        ? srgbToLinear(live ? fi.lightColor : fi.color, 0.2f)
                        : srgbToLinear(QColor(10, 10, 12));
                appendCylinder(out, pos + rot.rotatedVector(
                                   QVector3D(0, yHalf + 0.01f, size.z() * 0.18f)),
                               rot, qMax(0.015, qMin(size.x(), size.z()) * 0.13), 0.02, lc, 10);
            }
            break;
        default: // Par
        {
            const double radius = qMax(0.05, qMax(size.x(), size.z()) * 0.5);
            const double len = qMax(double(size.y()), radius * 1.1);
            appendCylinder(out, pos, rot, radius, len, shell, 14);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, float(len * 0.5 + 0.02), 0)),
                           rot, radius * 0.82, 0.02, lens, 14);
            appendBox(out, pos - rot.rotatedVector(QVector3D(0, float(len * 0.12), float(radius + 0.022))),
                      rot, QVector3D(size.x() * 0.6f, size.y() * 0.6f, 0.03f), metal);
            break;
        }
        }
    }
}

void Preview3DVulkanRenderer::Impl::buildLights(
        const Preview3DSceneFrame &frame, std::vector<P3DLight> &out) const
{
    out.clear();
    std::vector<std::pair<size_t, size_t>> fixtureRanges;
    const double diag = qMax(8.0, 2.0 * qMax(frame.roomX1 - frame.roomX0,
                                             frame.roomY1 - frame.roomY0));
    const double range = qBound(6.0, diag, 80.0);
    const bool castShadows = (activeTier != Tier::Raster);
    auto appendLight = [&](const QVector3D &origin, const QVector3D &forward,
                           const QVector3D &linearColor, double intensity,
                           double beamDeg, bool hardEdge) {
        if (intensity <= 0.001 || linearColor.lengthSquared() <= 1e-12f ||
            out.size() >= P3D_MAX_LIGHTS)
            return;
        const double halfDeg = qBound(1.0, beamDeg * 0.5, 85.0);
        double outerDeg, innerDeg;
        if (hardEdge)
        {
            outerDeg = qMin(89.0, halfDeg * 1.05);
            innerDeg = halfDeg * 0.75;
        }
        else
        {
            // Washes/PARs/bars/strobes fade out gradually; only spot moving
            // heads and lasers keep a tight beam border.
            innerDeg = qMax(0.5, halfDeg * 0.20);
            outerDeg = qMin(88.0, halfDeg * 1.7 + 5.0);
        }
        outerDeg = qMax(outerDeg, innerDeg + 0.25);
        P3DLight light{};
        light.origin[0] = origin.x(); light.origin[1] = origin.y();
        light.origin[2] = origin.z(); light.origin[3] = 0.0f; // spot
        light.direction[0] = forward.x(); light.direction[1] = forward.y();
        light.direction[2] = forward.z();
        light.direction[3] = float(range);
        light.colorIntensity[0] = linearColor.x();
        light.colorIntensity[1] = linearColor.y();
        light.colorIntensity[2] = linearColor.z();
        light.colorIntensity[3] = float(intensity);
        light.params[0] = float(qCos(qDegreesToRadians(outerDeg)));
        light.params[1] = float(qCos(qDegreesToRadians(innerDeg)));
        light.params[2] = 0.05f;
        light.params[3] = castShadows ? 1.0f : 0.0f;
        out.push_back(light);
    };

    for (const FixtureInstance &fi : frame.fixtures)
    {
        if (out.size() >= P3D_MAX_LIGHTS)
            break;
        if (!fi.visible)
            continue;
        if (fi.model == FixtureModel::Smoke && !fi.hasLight)
            continue;
        const size_t rangeStart = out.size();

        const QQuaternion rot = fixtureRot(fi);
        QVector3D forward = rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
        if (fi.live && fi.liveDirValid)
            forward = fi.liveDir.normalized();
        const double forwardOffset = qMax(0.05f, fi.size.y()) * 0.5 + 0.02;
        const bool hardEdge = (fi.model == FixtureModel::MovingHead ||
                               fi.model == FixtureModel::Scanner ||
                               fi.model == FixtureModel::Laser);
        const double powerScale = qBound(0.05, double(fi.lightPowerScale), 4.0);

        if (fi.live)
        {
            if (fi.whiteBarIntensity > 0.005)
            {
                // Dedicated white bar/blinder emitter between the two RGBW
                // rows, kept slightly dimmer than before.
                const double whiteBarScale = qBound(0.15, powerScale * 10.0, 1.5);
                appendLight(fi.pos + forward * float(forwardOffset), forward,
                            srgbToLinear(fi.whiteBarColor).toVector3D(),
                            fi.whiteBarIntensity * whiteBarScale,
                            fi.beamDeg, false);
            }
            if (fi.model == FixtureModel::Smoke)
            {
                appendLight(fi.pos + forward * float(forwardOffset), forward,
                            srgbToLinear(fi.lightColor).toVector3D(),
                            fi.lightIntensity * powerScale, fi.beamDeg, hardEdge);
            }
            else if (!fi.liveHeads.isEmpty())
            {
                // Emit one surface light per head so LED bars/matrices and
                // multi-segment strobes light the scene head by head.
                const double washBeamDeg = fi.hasWhiteBar
                        ? qMin(fi.beamDeg, 22.0) : fi.beamDeg;
                const int count = fi.liveHeads.size();
                int cols = qMax(1, fi.ledCols);
                int rows = qMax(1, fi.ledRows);
                if (cols * rows != count)
                {
                    if (cols > 1 && cols <= count)
                        rows = qMax(1, (count + cols - 1) / cols);
                    else if (rows > 1 && rows <= count)
                        cols = qMax(1, (count + rows - 1) / rows);
                    else
                    {
                        cols = count;
                        rows = 1;
                    }
                }
                for (int i = 0; i < count && out.size() < P3D_MAX_LIGHTS; ++i)
                {
                    const double headIntensity = (i < fi.liveHeadIntensity.size())
                            ? qBound(0.0, fi.liveHeadIntensity.at(i), 1.0)
                            : qBound(0.0, fi.liveIntensity, 1.0);
                    if (headIntensity <= 0.005)
                        continue;
                    const QVector3D linear = srgbToLinear(fi.liveHeads.at(i)).toVector3D();
                    if (linear.lengthSquared() <= 1e-12f)
                        continue;
                    const int col = i % cols;
                    // the first row of a strobe panel is on top
                    const int row = fi.model == FixtureModel::Strobe
                            ? qMax(0, rows - 1 - i / cols) : qMin(rows - 1, i / cols);
                    const float lx = (cols > 1)
                            ? float(-fi.size.x() * 0.5 + fi.size.x() * (col + 0.5) / cols)
                            : 0.0f;
                    const float lz = (rows > 1)
                            ? float(-fi.size.z() * 0.5 + fi.size.z() * (row + 0.5) / rows)
                            : 0.0f;
                    const QVector3D origin = fi.pos + rot.rotatedVector(QVector3D(lx, 0.0f, lz))
                            + forward * float(forwardOffset);
                    appendLight(origin, forward, linear, headIntensity * powerScale,
                                washBeamDeg, hardEdge);
                }
            }
            else
            {
                appendLight(fi.pos + forward * float(forwardOffset), forward,
                            srgbToLinear(fi.liveColor).toVector3D(),
                            fi.liveIntensity * powerScale, fi.beamDeg, hardEdge);
            }
        }
        else if (frame.beamPreview)
        {
            appendLight(fi.pos + forward * float(forwardOffset), forward,
                        srgbToLinear(fi.color).toVector3D(),
                            powerScale, fi.beamDeg, hardEdge);
        }
        if (out.size() > rangeStart)
            fixtureRanges.push_back(std::make_pair(rangeStart, out.size()));
    }

    // The volumetric pass consumes the first 32 lights; spread them across
    // fixtures so multiple heads of one bar cannot hide the other fixtures.
    if (fixtureRanges.size() > 1)
    {
        std::vector<P3DLight> ordered;
        ordered.reserve(out.size());
        size_t maxCount = 0;
        for (const auto &range : fixtureRanges)
            maxCount = qMax(maxCount, range.second - range.first);
        for (size_t offset = 0; offset < maxCount; ++offset)
        {
            for (const auto &range : fixtureRanges)
            {
                if (range.first + offset < range.second)
                    ordered.push_back(out[range.first + offset]);
            }
        }
        if (ordered.size() == out.size())
            out.swap(ordered);
    }
}

void Preview3DVulkanRenderer::Impl::buildUnlitGeometry(
        const Preview3DSceneFrame &frame, std::vector<P3DVertex> &lines,
        std::vector<P3DVertex> &beams, std::vector<P3DVertex> &smoke) const
{
    lines.clear();
    beams.clear();
    smoke.clear();
    const bool envActive = environmentActive(frame);
    if (!envActive && frame.showGrid && frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0)
    {
        const QVector4D gridColor = srgbToLinear(QColor(70, 92, 116), 0.65f);
        const float z = float(frame.zFloor + 0.003);
        const double minX = qCeil(frame.roomX0);
        const double maxX = qFloor(frame.roomX1);
        const double minY = qCeil(frame.roomY0);
        const double maxY = qFloor(frame.roomY1);
        auto line = [&](const QVector3D &a, const QVector3D &b) {
            appendVert(lines, a, QVector3D(0, 0, 1), gridColor);
            appendVert(lines, b, QVector3D(0, 0, 1), gridColor);
        };
        int guard = 0;
        for (double x = minX; x <= maxX && guard < 256; x += 1.0, ++guard)
            line(QVector3D(float(x), float(frame.roomY0), z),
                 QVector3D(float(x), float(frame.roomY1), z));
        guard = 0;
        for (double y = minY; y <= maxY && guard < 256; y += 1.0, ++guard)
            line(QVector3D(float(frame.roomX0), float(y), z),
                 QVector3D(float(frame.roomX1), float(y), z));
    }
    if (!envActive && frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0 &&
        frame.zTop > frame.zFloor)
    {
        const QVector4D edgeColor = srgbToLinear(QColor(84, 108, 136), 0.85f);
        const QVector3D c[8] = {
            QVector3D(float(frame.roomX0), float(frame.roomY0), float(frame.zFloor)),
            QVector3D(float(frame.roomX1), float(frame.roomY0), float(frame.zFloor)),
            QVector3D(float(frame.roomX1), float(frame.roomY1), float(frame.zFloor)),
            QVector3D(float(frame.roomX0), float(frame.roomY1), float(frame.zFloor)),
            QVector3D(float(frame.roomX0), float(frame.roomY0), float(frame.zTop)),
            QVector3D(float(frame.roomX1), float(frame.roomY0), float(frame.zTop)),
            QVector3D(float(frame.roomX1), float(frame.roomY1), float(frame.zTop)),
            QVector3D(float(frame.roomX0), float(frame.roomY1), float(frame.zTop))
        };
        static const int edges[12][2] = {
            {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}
        };
        for (const auto &e : edges)
        {
            appendVert(lines, c[e[0]], QVector3D(0, 0, 1), edgeColor);
            appendVert(lines, c[e[1]], QVector3D(0, 0, 1), edgeColor);
        }
    }
    const bool smokeMedium = frame.smokeFog > 0.02 || frame.smokeHaze > 0.02 ||
            !frame.smoke.isEmpty();
    const float beamScale = smokeMedium ? 0.15f : 1.0f;
    for (const Preview3DBeamSnapshot &beam : frame.beams)
    {
        QVector4D color = srgbToLinear(beam.color,
                qBound(0.0f, float(beam.alpha) / 255.0f * 1.1f, 1.0f));
        color.setW(color.w() * beamScale);
        if (beam.rectangular)
            appendBeamFrustum(beams, beam.origin, beam.rotation, beam.halfWidth,
                              beam.halfHeight, qMax(0.1, beam.length), color);
        else
            appendCone(beams, beam.origin, beam.rotation, beam.beamDeg,
                       qMax(0.1, beam.length), color, 18);
    }
    // Smoke/haze is rendered in the low-resolution volumetric scattering pass
    // (not as flat billboards) when a medium is present.
    Q_UNUSED(smoke);
}

bool Preview3DVulkanRenderer::Impl::uploadGeometry(
        const Preview3DSceneFrame &frame, int width, int height, QString *error)
{
    Q_UNUSED(width);
    Q_UNUSED(height);
    const bool envActive = environmentActive(frame);
    if (envActive)
    {
        if (!ensureEnvironmentTextures(frame, error))
            return false;
    }
    else if (envTextures.valid)
    {
        destroyEnvironmentTextures(false);
        updateEnvironmentTextureDescriptors();
    }

    quint64 ssig = 0x123456789abcdef0ULL;
    ssig = hashFloat(ssig, float(frame.roomX0));
    ssig = hashFloat(ssig, float(frame.roomX1));
    ssig = hashFloat(ssig, float(frame.roomY0));
    ssig = hashFloat(ssig, float(frame.roomY1));
    ssig = hashFloat(ssig, float(frame.zFloor));
    ssig = hashFloat(ssig, float(frame.zTop));
    ssig = hashFloat(ssig, float(frame.stageX));
    ssig = hashFloat(ssig, float(frame.stageY));
    ssig = hashCombine(ssig, envActive ? 1 : 0);
    ssig = hashCombine(ssig, frame.environmentOpacity < 0.9995 ? 1 : 0);
    if (envActive)
    {
        ssig = hashFloat(ssig, frame.environment.dimensions.x());
        ssig = hashFloat(ssig, frame.environment.dimensions.y());
        ssig = hashFloat(ssig, frame.environment.dimensions.z());
        ssig = hashFloat(ssig, frame.environment.offset.x());
        ssig = hashFloat(ssig, frame.environment.offset.y());
        ssig = hashFloat(ssig, frame.environment.offset.z());
        ssig = hashFloat(ssig, float(frame.environment.yaw));
        ssig = hashCombine(ssig, quint64(frame.environmentLod));
        for (QChar ch : frame.environment.sourceHash)
            ssig = hashCombine(ssig, ch.unicode());
        ssig = hashCombine(ssig, quint64(reinterpret_cast<quintptr>(frame.environmentAsset.data())));
        for (QChar ch : frame.environmentAsset->hash)
            ssig = hashCombine(ssig, ch.unicode());
    }
    ssig = hashCombine(ssig, quint64(frame.trussSegments.size()));
    for (const Preview3DTrussSegmentSnapshot &seg : frame.trussSegments)
    {
        ssig = hashFloat(ssig, seg.a.x()); ssig = hashFloat(ssig, seg.a.y());
        ssig = hashFloat(ssig, seg.a.z()); ssig = hashFloat(ssig, seg.b.x());
        ssig = hashFloat(ssig, seg.b.y()); ssig = hashFloat(ssig, seg.b.z());
        ssig = hashFloat(ssig, float(seg.radius));
        ssig = hashCombine(ssig, quint64(seg.color.rgba()));
        ssig = hashCombine(ssig, seg.chord ? 1 : 0);
    }
    ssig = hashCombine(ssig, quint64(frame.trussConnectors.size()));
    for (const Preview3DTrussConnectorSnapshot &connector : frame.trussConnectors)
    {
        ssig = hashFloat(ssig, connector.pos.x());
        ssig = hashFloat(ssig, connector.pos.y());
        ssig = hashFloat(ssig, connector.pos.z());
        ssig = hashFloat(ssig, connector.direction.x());
        ssig = hashFloat(ssig, connector.direction.y());
        ssig = hashFloat(ssig, connector.direction.z());
        ssig = hashFloat(ssig, connector.rotation.scalar());
        ssig = hashFloat(ssig, connector.rotation.x());
        ssig = hashFloat(ssig, connector.rotation.y());
        ssig = hashFloat(ssig, connector.rotation.z());
        ssig = hashFloat(ssig, connector.radius);
        ssig = hashFloat(ssig, connector.length);
        ssig = hashFloat(ssig, connector.width);
        ssig = hashFloat(ssig, connector.height);
        ssig = hashCombine(ssig, quint64(connector.color.rgba()));
    }
    ssig = hashCombine(ssig, quint64(frame.molletonSurfaces.size()));
    for (const Preview3DMolletonSurfaceSnapshot &surface : frame.molletonSurfaces)
    {
        ssig = hashCombine(ssig, quint64(int(surface.side)));
        ssig = hashFloat(ssig, surface.center.x());
        ssig = hashFloat(ssig, surface.center.y());
        ssig = hashFloat(ssig, surface.center.z());
        ssig = hashFloat(ssig, surface.normal.x());
        ssig = hashFloat(ssig, surface.normal.y());
        ssig = hashFloat(ssig, surface.normal.z());
        ssig = hashFloat(ssig, surface.tangent.x());
        ssig = hashFloat(ssig, surface.tangent.y());
        ssig = hashFloat(ssig, surface.tangent.z());
        ssig = hashFloat(ssig, float(surface.width));
        ssig = hashFloat(ssig, float(surface.height));
        ssig = hashFloat(ssig, float(surface.topZ));
        ssig = hashFloat(ssig, float(surface.bottomZ));
        ssig = hashCombine(ssig, surface.enabled ? 1 : 0);
    }
    ssig = hashCombine(ssig, quint64(frame.props.size()));
    for (const Preview3DPropSnapshot &prop : frame.props)
    {
        ssig = hashFloat(ssig, prop.pos.x()); ssig = hashFloat(ssig, prop.pos.y());
        ssig = hashFloat(ssig, prop.pos.z());
        ssig = hashFloat(ssig, prop.size.x()); ssig = hashFloat(ssig, prop.size.y());
        ssig = hashFloat(ssig, prop.size.z());
        ssig = hashFloat(ssig, prop.rotation.scalar()); ssig = hashFloat(ssig, prop.rotation.x());
        ssig = hashFloat(ssig, prop.rotation.y()); ssig = hashFloat(ssig, prop.rotation.z());
        ssig = hashCombine(ssig, quint64(prop.color.rgba()));
    }

    quint64 fsig = 0xfedcba9876543210ULL;
    fsig = hashCombine(fsig, quint64(frame.fixtures.size()));
    for (const FixtureInstance &fi : frame.fixtures)
    {
        fsig = hashCombine(fsig, fi.id);
        fsig = hashCombine(fsig, fi.visible ? 1 : 0);
        fsig = hashCombine(fsig, int(fi.model));
        fsig = hashFloat(fsig, fi.pos.x()); fsig = hashFloat(fsig, fi.pos.y());
        fsig = hashFloat(fsig, fi.pos.z());
        fsig = hashFloat(fsig, fi.size.x()); fsig = hashFloat(fsig, fi.size.y());
        fsig = hashFloat(fsig, fi.size.z());
        fsig = hashFloat(fsig, float(fi.yaw)); fsig = hashFloat(fsig, float(fi.pitch));
        fsig = hashCombine(fsig, fi.color.rgba());
        fsig = hashCombine(fsig, fi.live ? 1 : 0);
        fsig = hashFloat(fsig, float(fi.liveIntensity));
        fsig = hashCombine(fsig, fi.liveColor.rgba());
        fsig = hashFloat(fsig, fi.liveDir.x()); fsig = hashFloat(fsig, fi.liveDir.y());
        fsig = hashFloat(fsig, fi.liveDir.z());
        fsig = hashCombine(fsig, fi.liveDirValid ? 1 : 0);
        fsig = hashCombine(fsig, fi.ledCols * 1000 + fi.ledRows);
        fsig = hashCombine(fsig, fi.liveHeads.size());
        for (const QColor &c : fi.liveHeads)
            fsig = hashCombine(fsig, c.rgba());
        for (double level : fi.liveHeadIntensity)
            fsig = hashFloat(fsig, float(level));
        fsig = hashFloat(fsig, float(fi.whiteBarIntensity));
        fsig = hashCombine(fsig, fi.whiteBarColor.rgba());
    }

    if (!staticValid || ssig != staticSignature)
    {
        autoFallbackToRaster = false;
        autoSlowFrames = 0;
        std::vector<P3DVertex> verts, blendVerts;
        buildStaticGeometry(frame, verts, &blendVerts);
        VkBufferUsageFlags rtUsage = accelerationStructure
                ? (VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                   VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) : 0;
        if (!ensureMappedBuffer(staticBuffer, staticMemory, staticCapacity,
                                verts.empty() ? nullptr : verts.data(),
                                verts.size() * sizeof(P3DVertex),
                                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | rtUsage))
        {
            if (error) *error = QStringLiteral("failed to upload static Vulkan geometry");
            return false;
        }
        if (!ensureMappedBuffer(envBlendBuffer, envBlendMemory, envBlendCapacity,
                                blendVerts.empty() ? nullptr : blendVerts.data(),
                                blendVerts.size() * sizeof(P3DVertex),
                                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT))
        {
            if (error) *error = QStringLiteral("failed to upload blended environment geometry");
            return false;
        }
        staticVertexCount = int(verts.size());
        envBlendVertexCount = int(blendVerts.size());
        envTriangleCount = builtEnvTriangles;
        staticSignature = ssig;
        staticValid = true;
        ++staticUploads;
    }
    if (!fixtureValid || fsig != fixtureSignature)
    {
        std::vector<P3DVertex> verts;
        buildFixtureGeometry(frame, verts);
        VkBufferUsageFlags rtUsage = accelerationStructure
                ? (VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                   VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) : 0;
        if (!ensureMappedBuffer(fixtureBuffer, fixtureMemory, fixtureCapacity,
                                verts.empty() ? nullptr : verts.data(),
                                verts.size() * sizeof(P3DVertex),
                                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | rtUsage))
        {
            if (error) *error = QStringLiteral("failed to upload fixture Vulkan geometry");
            return false;
        }
        fixtureVertexCount = int(verts.size());
        fixtureSignature = fsig;
        fixtureValid = true;
    }

    if (!uploadScreens(frame, error))
        return false;

    std::vector<P3DVertex> lines, beams, smoke;
    buildUnlitGeometry(frame, lines, beams, smoke);
    if (!ensureMappedBuffer(lineBuffer, lineMemory, lineCapacity,
                            lines.empty() ? nullptr : lines.data(),
                            lines.size() * sizeof(P3DVertex)) ||
        !ensureMappedBuffer(beamBuffer, beamMemory, beamCapacity,
                            beams.empty() ? nullptr : beams.data(),
                            beams.size() * sizeof(P3DVertex)) ||
        !ensureMappedBuffer(smokeBuffer, smokeMemory, smokeCapacity,
                            smoke.empty() ? nullptr : smoke.data(),
                            smoke.size() * sizeof(P3DVertex)))
    {
        if (error) *error = QStringLiteral("failed to upload Vulkan effect geometry");
        return false;
    }
    lineVertexCount = int(lines.size());
    beamVertexCount = int(beams.size());
    smokeVertexCount = int(smoke.size());

    if (requestedTier == Tier::Auto)
    {
        // Ray traced shadows/AO are great for normal scenes, but full ray query
        // over huge overlapping truss geometry can miss the VR frame budget.
        // Auto keeps RT whenever it is fast enough and falls back to the high
        // quality raster lighting path for extreme scenes.
        const qint64 totalVerts = qint64(staticVertexCount) + qint64(fixtureVertexCount);
        const bool heavyGeometry = totalVerts > 400000 ||
                frame.trussSegments.size() > 600;
        const bool canRayTrace = rayQuery && accelerationStructure &&
                rtPipeline != VK_NULL_HANDLE;
        activeTier = (canRayTrace && !heavyGeometry && !autoFallbackToRaster)
                ? Tier::RtHw : Tier::Raster;
    }

    std::vector<P3DLight> lights;
    buildLights(frame, lights);
    sceneLightCount = int(lights.size());
    if (!lights.empty())
        memcpy(lightsMapped, lights.data(), lights.size() * sizeof(P3DLight));
    return true;
}

bool Preview3DVulkanRenderer::Impl::prepareSceneUniforms(
        const Preview3DSceneFrame &frame, int width, int height, int slot,
        QString *error)
{
    Q_UNUSED(error);
    const QMatrix4x4 view = [&]() {
        QMatrix4x4 m;
        m.lookAt(frame.eye, frame.target, frame.up.normalized());
        return m;
    }();
    const double aspect = (height > 0) ? double(width) / double(height) : 1.0;
    const double fov = qBound(0.1, double(frame.fovY), 3.0);
    const double f = 1.0 / qTan(fov * 0.5);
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
        proj(0, 0) = float(f / aspect);
        proj(1, 1) = float(-f);
    }
    proj(2, 2) = float(-farP / (farP - nearP));
    proj(2, 3) = float(-farP * nearP / (farP - nearP));
    proj(3, 2) = -1.0f;
    proj(3, 3) = 0.0f;
    const QMatrix4x4 vp = proj * view;

    P3DUniforms uniforms{};
    memcpy(uniforms.viewProj, vp.constData(), 16 * sizeof(float));
    uniforms.cameraPos[0] = frame.eye.x();
    uniforms.cameraPos[1] = frame.eye.y();
    uniforms.cameraPos[2] = frame.eye.z();
    uniforms.cameraPos[3] = 1.0f;
    uniforms.ambient[0] = float(qBound(0.0, double(frame.ambient), 1.0));
    uniforms.params[0] = 1.1f;
    uniforms.params[1] = float(sceneLightCount);
    uniforms.params[2] = float(qBound(0.0, double(frame.environmentOpacity), 1.0));
    uniforms.params[3] = useRayQueryPipeline ? 1.0f : 0.0f;
    void *mapped = slot == 0 ? uboMapped : uboMapped2;
    if (mapped != nullptr)
        memcpy(mapped, &uniforms, sizeof(uniforms));
    prepareVolume(frame, vp, size_t(sceneLightCount), slot, slot == 0);
    return true;
}

bool Preview3DVulkanRenderer::Impl::prepareVolume(
        const Preview3DSceneFrame &frame, const QMatrix4x4 &vp, size_t lightCount,
        int slot, bool updateDensity)
{
    volumeActive = false;
    void *volumeMapped = slot == 0 ? volumeUniformMapped : volumeUniformMapped2;
    if (volumeMapped == nullptr || densityStagingMapped == nullptr ||
        volumeSet == VK_NULL_HANDLE)
        return false;
    P3DVolumeUniforms u{};
    bool invertible = false;
    const QMatrix4x4 invVp = vp.inverted(&invertible);
    if (invertible)
        memcpy(u.invViewProj, invVp.constData(), 16 * sizeof(float));
    const double timeSeconds = volumeClock.isValid()
            ? volumeClock.elapsed() / 1000.0 : 0.0;
    u.cameraPos[0] = frame.eye.x();
    u.cameraPos[1] = frame.eye.y();
    u.cameraPos[2] = frame.eye.z();
    u.cameraPos[3] = float(timeSeconds);
    const bool roomValid = frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0 &&
            frame.zTop > frame.zFloor;
    const bool hasMedium = !frame.smoke.isEmpty() || frame.smokeFog > 0.01 ||
            frame.smokeHaze > 0.01;
    const bool active = invertible && roomValid && hasMedium;
    u.roomMin[0] = float(frame.roomX0);
    u.roomMin[1] = float(frame.roomY0);
    u.roomMin[2] = float(frame.zFloor);
    u.roomMin[3] = active ? 1.0f : 0.0f;
    u.roomMax[0] = float(frame.roomX1);
    u.roomMax[1] = float(frame.roomY1);
    u.roomMax[2] = float(frame.zTop);
    u.roomMax[3] = P3D_DENSITY_MAX;
    const int steps = (activeTier == Tier::RtHw) ? 28 :
                      (activeTier == Tier::RtReduced ? 18 : 12);
    u.params[0] = float(steps);
    u.params[1] = float(qBound(0.0, double(frame.ambient), 1.0));
    u.params[2] = 0.58f;
    // Smoke/haze always scatters the active lights; Show beams only controls
    // the geometric beam cones, not the physical volumetric beams in smoke.
    u.params[3] = float(qMin<size_t>(32, lightCount));
    u.grid[0] = float(P3D_DENSITY_X);
    u.grid[1] = float(P3D_DENSITY_Y);
    u.grid[2] = float(P3D_DENSITY_Z);
    u.grid[3] = 0.42f;
    volumeActive = active;
    memcpy(volumeMapped, &u, sizeof(u));
    if (!active || !updateDensity)
        return true;

    const float roomW = float(frame.roomX1 - frame.roomX0);
    const float roomH = float(frame.roomY1 - frame.roomY0);
    const float roomD = float(frame.zTop - frame.zFloor);
    const float cellX = roomW / float(P3D_DENSITY_X);
    const float cellY = roomH / float(P3D_DENSITY_Y);
    const float cellZ = roomD / float(P3D_DENSITY_Z);
    const float baseDensity = frame.haze
            ? qBound(0.0f, float(frame.hazeDensity), 0.12f) : 0.0f;

    quint64 signature = 1469598103934665603ULL;
    auto mixSig = [&](quint64 v) {
        signature ^= v;
        signature *= 1099511628211ULL;
    };
    auto mixFloatSig = [&](float v) {
        quint32 bits = 0;
        memcpy(&bits, &v, sizeof(bits));
        mixSig(bits);
    };
    mixFloatSig(roomW); mixFloatSig(roomH); mixFloatSig(roomD); mixFloatSig(baseDensity);
    mixFloatSig(float(frame.roomX0)); mixFloatSig(float(frame.roomY0));
    mixFloatSig(float(frame.zFloor));
    mixSig(quint64(frame.smoke.size()));
    for (const Preview3DSmokeSnapshot &puff : frame.smoke)
    {
        if (puff.alpha <= 0.002 || !qIsFinite(puff.pos.x()) ||
            !qIsFinite(puff.pos.y()) || !qIsFinite(puff.pos.z()))
            continue;
        mixFloatSig(puff.pos.x()); mixFloatSig(puff.pos.y()); mixFloatSig(puff.pos.z());
        mixFloatSig(float(puff.size)); mixFloatSig(float(puff.alpha));
        mixSig(puff.haze ? 1u : 0u);
    }
    if (densityInitialized && !densityDirty && signature == densitySignature)
        return true;

    std::fill(densityScratch.begin(), densityScratch.end(), baseDensity);
    float wx[P3D_DENSITY_X];
    float wy[P3D_DENSITY_Y];
    float wz[P3D_DENSITY_Z];
    for (const Preview3DSmokeSnapshot &puff : frame.smoke)
    {
        if (puff.alpha <= 0.002 || !qIsFinite(puff.pos.x()) ||
            !qIsFinite(puff.pos.y()) || !qIsFinite(puff.pos.z()))
            continue;
        const float radius = qMax(0.08f, float(puff.size));
        const float sigma = radius * 0.5f;
        const float peak = float(puff.alpha) * (puff.haze ? 2.8f : 4.2f) /
                qMax(0.12f, radius);
        const float cutoff = radius * 1.7f;
        const float inv2s2 = 1.0f / (2.0f * sigma * sigma);
        const int x0 = qMax(0, int(qFloor((puff.pos.x() - cutoff - frame.roomX0) / cellX)));
        const int x1 = qMin(P3D_DENSITY_X - 1,
                            int(qFloor((puff.pos.x() + cutoff - frame.roomX0) / cellX)));
        const int y0 = qMax(0, int(qFloor((puff.pos.y() - cutoff - frame.roomY0) / cellY)));
        const int y1 = qMin(P3D_DENSITY_Y - 1,
                            int(qFloor((puff.pos.y() + cutoff - frame.roomY0) / cellY)));
        const int z0 = qMax(0, int(qFloor((puff.pos.z() - cutoff - frame.zFloor) / cellZ)));
        const int z1 = qMin(P3D_DENSITY_Z - 1,
                            int(qFloor((puff.pos.z() + cutoff - frame.zFloor) / cellZ)));
        if (x1 < x0 || y1 < y0 || z1 < z0)
            continue;
        for (int ix = x0; ix <= x1; ++ix)
        {
            const float dx = float(frame.roomX0) + (float(ix) + 0.5f) * cellX - puff.pos.x();
            wx[ix - x0] = qExp(-dx * dx * inv2s2);
        }
        for (int iy = y0; iy <= y1; ++iy)
        {
            const float dy = float(frame.roomY0) + (float(iy) + 0.5f) * cellY - puff.pos.y();
            wy[iy - y0] = qExp(-dy * dy * inv2s2);
        }
        for (int iz = z0; iz <= z1; ++iz)
        {
            const float dz = float(frame.zFloor) + (float(iz) + 0.5f) * cellZ - puff.pos.z();
            wz[iz - z0] = qExp(-dz * dz * inv2s2);
        }
        for (int iz = z0; iz <= z1; ++iz)
        {
            const float wzv = peak * wz[iz - z0];
            for (int iy = y0; iy <= y1; ++iy)
            {
                const float rowBase = wzv * wy[iy - y0];
                const size_t row = (size_t(iz) * P3D_DENSITY_Y + size_t(iy)) * P3D_DENSITY_X;
                for (int ix = x0; ix <= x1; ++ix)
                    densityScratch[row + size_t(ix)] += rowBase * wx[ix - x0];
            }
        }
    }
    uint16_t *dst = static_cast<uint16_t *>(densityStagingMapped);
    const size_t count = densityScratch.size();
    for (size_t i = 0; i < count; ++i)
    {
        const float v = qBound(0.0f, densityScratch[i] / P3D_DENSITY_MAX, 1.0f);
        dst[i] = uint16_t(v * 65535.0f + 0.5f);
    }
    densitySignature = signature;
    densityDirty = true;
    return true;
}

void Preview3DVulkanRenderer::Impl::destroyAccelerationStructures()
{
    if (device == VK_NULL_HANDLE)
        return;
    auto destroyOne = [&](AccelerationData &as) {
        if (as.handle != VK_NULL_HANDLE && pDestroyAS != nullptr)
            pDestroyAS(device, as.handle, nullptr);
        as.handle = VK_NULL_HANDLE;
        if (as.buffer != VK_NULL_HANDLE) { vkDestroyBuffer(device, as.buffer, nullptr); as.buffer = VK_NULL_HANDLE; }
        if (as.memory != VK_NULL_HANDLE) { vkFreeMemory(device, as.memory, nullptr); as.memory = VK_NULL_HANDLE; }
        as.valid = false;
        as.signature = 0;
    };
    destroyOne(staticBlas);
    destroyOne(fixtureBlas);
    if (tlas != VK_NULL_HANDLE && pDestroyAS != nullptr)
        pDestroyAS(device, tlas, nullptr);
    tlas = VK_NULL_HANDLE;
    if (tlasBuffer != VK_NULL_HANDLE) { vkDestroyBuffer(device, tlasBuffer, nullptr); tlasBuffer = VK_NULL_HANDLE; }
    if (tlasMemory != VK_NULL_HANDLE) { vkFreeMemory(device, tlasMemory, nullptr); tlasMemory = VK_NULL_HANDLE; }
    if (tlasInstanceBuffer != VK_NULL_HANDLE) { vkDestroyBuffer(device, tlasInstanceBuffer, nullptr); tlasInstanceBuffer = VK_NULL_HANDLE; }
    if (tlasInstanceMemory != VK_NULL_HANDLE) { vkFreeMemory(device, tlasInstanceMemory, nullptr); tlasInstanceMemory = VK_NULL_HANDLE; }
    tlasInstanceCapacity = 0;
    tlasValid = false;
    tlasDirty = true;
}

bool Preview3DVulkanRenderer::Impl::buildBlas(AccelerationData &as, VkBuffer vertexBuffer,
                                              int vertexCount, quint64 signature,
                                              QString *error)
{
    if (!accelerationStructure || vertexCount < 3 || vertexBuffer == VK_NULL_HANDLE)
        return false;
    if (as.valid && as.signature == signature)
        return true;

    vkDeviceWaitIdle(device);
    if (as.handle != VK_NULL_HANDLE && pDestroyAS != nullptr)
        pDestroyAS(device, as.handle, nullptr);
    as.handle = VK_NULL_HANDLE;
    if (as.buffer != VK_NULL_HANDLE) { vkDestroyBuffer(device, as.buffer, nullptr); as.buffer = VK_NULL_HANDLE; }
    if (as.memory != VK_NULL_HANDLE) { vkFreeMemory(device, as.memory, nullptr); as.memory = VK_NULL_HANDLE; }
    as.valid = false;

    VkBufferDeviceAddressInfo addressInfo{};
    addressInfo.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    addressInfo.buffer = vertexBuffer;
    const VkDeviceAddress vertexAddress = vkGetBufferDeviceAddress(device, &addressInfo);
    if (vertexAddress == 0)
    {
        if (error) *error = QStringLiteral("Vulkan buffer device address unavailable");
        return false;
    }

    const uint32_t primitiveCount = uint32_t(vertexCount / 3);
    VkAccelerationStructureGeometryTrianglesDataKHR triangles{};
    triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    triangles.vertexData.deviceAddress = vertexAddress;
    triangles.vertexStride = sizeof(P3DVertex);
    triangles.maxVertex = uint32_t(vertexCount - 1);
    triangles.indexType = VK_INDEX_TYPE_NONE_KHR;

    VkAccelerationStructureGeometryKHR geometry{};
    geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    geometry.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    geometry.geometry.triangles = triangles;
    geometry.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;

    VkAccelerationStructureBuildGeometryInfoKHR buildInfo{};
    buildInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    buildInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    buildInfo.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    buildInfo.geometryCount = 1;
    buildInfo.pGeometries = &geometry;

    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    pGetASBuildSizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                     &buildInfo, &primitiveCount, &sizes);
    if (!createBuffer(sizes.accelerationStructureSize,
                      VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                      VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, as.buffer, as.memory))
    {
        if (error) *error = QStringLiteral("failed to allocate BLAS storage");
        return false;
    }
    VkAccelerationStructureCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    createInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    createInfo.buffer = as.buffer;
    createInfo.offset = 0;
    createInfo.size = sizes.accelerationStructureSize;
    if (pCreateAS(device, &createInfo, nullptr, &as.handle) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("vkCreateAccelerationStructureKHR failed");
        return false;
    }

    VkBuffer scratchBuffer = VK_NULL_HANDLE;
    VkDeviceMemory scratchMemory = VK_NULL_HANDLE;
    if (!createBuffer(sizes.buildScratchSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, scratchBuffer, scratchMemory))
    {
        if (error) *error = QStringLiteral("failed to allocate BLAS scratch");
        return false;
    }
    VkBufferDeviceAddressInfo scratchAddrInfo{};
    scratchAddrInfo.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    scratchAddrInfo.buffer = scratchBuffer;
    const VkDeviceAddress scratchAddress = vkGetBufferDeviceAddress(device, &scratchAddrInfo);

    buildInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    buildInfo.dstAccelerationStructure = as.handle;
    buildInfo.scratchData.deviceAddress = scratchAddress;

    VkAccelerationStructureBuildRangeInfoKHR range{};
    range.primitiveCount = primitiveCount;
    range.primitiveOffset = 0;
    range.firstVertex = 0;
    range.transformOffset = 0;
    const VkAccelerationStructureBuildRangeInfoKHR *rangePtr = &range;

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
    pCmdBuildAS(tmp, 1, &buildInfo, &rangePtr);
    vkEndCommandBuffer(tmp);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &tmp;
    vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);
    vkFreeCommandBuffers(device, commandPool, 1, &tmp);
    vkDestroyBuffer(device, scratchBuffer, nullptr);
    vkFreeMemory(device, scratchMemory, nullptr);

    as.signature = signature;
    as.valid = true;
    tlasDirty = true;
    return true;
}

void Preview3DVulkanRenderer::Impl::updateRayQueryDescriptors()
{
    if (sceneRtSet == VK_NULL_HANDLE || tlas == VK_NULL_HANDLE ||
        descriptorPool == VK_NULL_HANDLE)
        return;
    VkWriteDescriptorSetAccelerationStructureKHR asInfo{};
    asInfo.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
    asInfo.accelerationStructureCount = 1;
    asInfo.pAccelerationStructures = &tlas;
    VkDescriptorSet sets[2] = { sceneRtSet, sceneRtSet2 };
    VkWriteDescriptorSet writes[2]{};
    int count = 0;
    for (VkDescriptorSet set : sets)
    {
        if (set == VK_NULL_HANDLE)
            continue;
        VkWriteDescriptorSet &write = writes[count++];
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.pNext = &asInfo;
        write.dstSet = set;
        write.dstBinding = 2;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    }
    vkUpdateDescriptorSets(device, uint32_t(count), writes, 0, nullptr);
}

bool Preview3DVulkanRenderer::Impl::buildAccelerationStructures(
        const Preview3DSceneFrame &frame, QString *error)
{
    Q_UNUSED(frame);
    if (!accelerationStructure || pCreateAS == nullptr)
        return false;

    bool ok = true;
    if (staticVertexCount >= 3)
        ok = buildBlas(staticBlas, staticBuffer, staticVertexCount, staticSignature, error) && ok;
    else if (staticBlas.valid)
    {
        vkDeviceWaitIdle(device);
        if (staticBlas.handle) pDestroyAS(device, staticBlas.handle, nullptr);
        if (staticBlas.buffer) vkDestroyBuffer(device, staticBlas.buffer, nullptr);
        if (staticBlas.memory) vkFreeMemory(device, staticBlas.memory, nullptr);
        staticBlas = AccelerationData();
        tlasDirty = true;
    }
    if (fixtureVertexCount >= 3)
        ok = buildBlas(fixtureBlas, fixtureBuffer, fixtureVertexCount, fixtureSignature, error) && ok;
    else if (fixtureBlas.valid)
    {
        vkDeviceWaitIdle(device);
        if (fixtureBlas.handle) pDestroyAS(device, fixtureBlas.handle, nullptr);
        if (fixtureBlas.buffer) vkDestroyBuffer(device, fixtureBlas.buffer, nullptr);
        if (fixtureBlas.memory) vkFreeMemory(device, fixtureBlas.memory, nullptr);
        fixtureBlas = AccelerationData();
        tlasDirty = true;
    }
    if (!ok)
        return false;

    QList<VkAccelerationStructureInstanceKHR> instances;
    auto addInstance = [&](AccelerationData &blas, quint32 mask, quint32 customIndex) {
        if (!blas.valid || blas.handle == VK_NULL_HANDLE)
            return;
        VkAccelerationStructureDeviceAddressInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
        info.accelerationStructure = blas.handle;
        const VkDeviceAddress addr = pGetASDeviceAddress(device, &info);
        VkAccelerationStructureInstanceKHR inst{};
        inst.transform.matrix[0][0] = 1.0f;
        inst.transform.matrix[1][1] = 1.0f;
        inst.transform.matrix[2][2] = 1.0f;
        inst.mask = uint8_t(mask);
        inst.instanceCustomIndex = customIndex;
        inst.instanceShaderBindingTableRecordOffset = 0;
        inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        inst.accelerationStructureReference = addr;
        instances << inst;
    };
    // Shadow rays use mask 0x01 (static geometry only); fixture geometry is
    // mask 0x02 so emitters cannot occlude their own light.
    addInstance(staticBlas, 0x01, 0);
    addInstance(fixtureBlas, 0x02, 1);
    if (instances.isEmpty())
    {
        tlasValid = false;
        return false;
    }

    if (tlasValid && !tlasDirty)
        return true;

    vkDeviceWaitIdle(device);
    if (tlas != VK_NULL_HANDLE && pDestroyAS != nullptr)
        pDestroyAS(device, tlas, nullptr);
    tlas = VK_NULL_HANDLE;
    if (tlasBuffer != VK_NULL_HANDLE) { vkDestroyBuffer(device, tlasBuffer, nullptr); tlasBuffer = VK_NULL_HANDLE; }
    if (tlasMemory != VK_NULL_HANDLE) { vkFreeMemory(device, tlasMemory, nullptr); tlasMemory = VK_NULL_HANDLE; }

    const size_t instBytes = size_t(instances.size()) * sizeof(VkAccelerationStructureInstanceKHR);
    if (tlasInstanceCapacity < instBytes || tlasInstanceBuffer == VK_NULL_HANDLE)
    {
        if (tlasInstanceBuffer != VK_NULL_HANDLE) { vkDestroyBuffer(device, tlasInstanceBuffer, nullptr); tlasInstanceBuffer = VK_NULL_HANDLE; }
        if (tlasInstanceMemory != VK_NULL_HANDLE) { vkFreeMemory(device, tlasInstanceMemory, nullptr); tlasInstanceMemory = VK_NULL_HANDLE; }
        if (!createBuffer(instBytes,
                          VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                          VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          tlasInstanceBuffer, tlasInstanceMemory))
        {
            if (error) *error = QStringLiteral("failed to allocate TLAS instance buffer");
            return false;
        }
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, tlasInstanceBuffer, &req);
        tlasInstanceCapacity = req.size;
    }
    void *mapped = nullptr;
    if (vkMapMemory(device, tlasInstanceMemory, 0, instBytes, 0, &mapped) != VK_SUCCESS)
        return false;
    memcpy(mapped, instances.constData(), instBytes);
    vkUnmapMemory(device, tlasInstanceMemory);

    VkBufferDeviceAddressInfo instAddrInfo{};
    instAddrInfo.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    instAddrInfo.buffer = tlasInstanceBuffer;
    const VkDeviceAddress instAddress = vkGetBufferDeviceAddress(device, &instAddrInfo);

    VkAccelerationStructureGeometryInstancesDataKHR instancesData{};
    instancesData.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    instancesData.arrayOfPointers = VK_FALSE;
    instancesData.data.deviceAddress = instAddress;

    VkAccelerationStructureGeometryKHR geometry{};
    geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    geometry.geometry.instances = instancesData;

    VkAccelerationStructureBuildGeometryInfoKHR buildInfo{};
    buildInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    buildInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    buildInfo.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    buildInfo.geometryCount = 1;
    buildInfo.pGeometries = &geometry;

    const uint32_t instanceCount = uint32_t(instances.size());
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    pGetASBuildSizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                     &buildInfo, &instanceCount, &sizes);
    if (!createBuffer(sizes.accelerationStructureSize,
                      VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                      VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, tlasBuffer, tlasMemory))
    {
        if (error) *error = QStringLiteral("failed to allocate TLAS storage");
        return false;
    }
    VkAccelerationStructureCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    createInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    createInfo.buffer = tlasBuffer;
    createInfo.size = sizes.accelerationStructureSize;
    if (pCreateAS(device, &createInfo, nullptr, &tlas) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("vkCreateAccelerationStructureKHR(TLAS) failed");
        return false;
    }

    VkBuffer scratchBuffer = VK_NULL_HANDLE;
    VkDeviceMemory scratchMemory = VK_NULL_HANDLE;
    if (!createBuffer(sizes.buildScratchSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, scratchBuffer, scratchMemory))
    {
        if (error) *error = QStringLiteral("failed to allocate TLAS scratch");
        return false;
    }
    VkBufferDeviceAddressInfo scratchAddrInfo{};
    scratchAddrInfo.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    scratchAddrInfo.buffer = scratchBuffer;
    const VkDeviceAddress scratchAddress = vkGetBufferDeviceAddress(device, &scratchAddrInfo);

    buildInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    buildInfo.dstAccelerationStructure = tlas;
    buildInfo.scratchData.deviceAddress = scratchAddress;
    VkAccelerationStructureBuildRangeInfoKHR range{};
    range.primitiveCount = instanceCount;
    const VkAccelerationStructureBuildRangeInfoKHR *rangePtr = &range;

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
    VkMemoryBarrier crashBarrier{};
    crashBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    crashBarrier.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    crashBarrier.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    vkCmdPipelineBarrier(tmp, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                         VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                         0, 1, &crashBarrier, 0, nullptr, 0, nullptr);
    pCmdBuildAS(tmp, 1, &buildInfo, &rangePtr);
    vkEndCommandBuffer(tmp);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &tmp;
    vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);
    vkFreeCommandBuffers(device, commandPool, 1, &tmp);
    vkDestroyBuffer(device, scratchBuffer, nullptr);
    vkFreeMemory(device, scratchMemory, nullptr);

    tlasValid = true;
    tlasDirty = false;
    updateRayQueryDescriptors();
    return true;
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
    qpci.queryCount = 2;
    if (vkCreateQueryPool(device, &qpci, nullptr, &queryPool) == VK_SUCCESS)
        timestamps = true;
    VkPipelineCacheCreateInfo pcci{};
    pcci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    vkCreatePipelineCache(device, &pcci, nullptr, &pipelineCache);
    return true;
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
    m_impl->lastError.clear();
    m_impl->ownsInstance = true;
    m_impl->ownsDevice = true;

    if (!m_impl->createInstance(error) ||
        !m_impl->createDevice(error) ||
        !m_impl->createCommands(error) ||
        !m_impl->createRenderPasses() ||
        !m_impl->createTonemapResources() ||
        !m_impl->createSceneResources(error) ||
        !m_impl->createVolumeResources(error))
    {
        if (error != nullptr && error->isEmpty())
            *error = QStringLiteral("Vulkan renderer initialization failed");
        shutdown();
        return false;
    }

    if (m_impl->requestedTier == Tier::Auto)
    {
        if (m_impl->rayQuery && m_impl->accelerationStructure)
            m_impl->activeTier = Tier::RtHw;
        else
            m_impl->activeTier = Tier::Raster;
    }
    else
    {
        if (m_impl->requestedTier == Tier::RtHw || m_impl->requestedTier == Tier::RtReduced)
            m_impl->activeTier = (m_impl->rayQuery && m_impl->accelerationStructure)
                    ? m_impl->requestedTier : Tier::Raster;
        else
            m_impl->activeTier = Tier::Raster;
    }
    m_impl->initialized = true;
    return true;
}

bool Preview3DVulkanRenderer::initializeWithExternalDevice(
        const Preview3DExternalVulkan &context, QString *error)
{
    if (m_impl->initialized)
        return true;
    m_impl->lastError.clear();
    if (!m_impl->loadExternalDevice(context, error) ||
        !m_impl->createRenderPasses() ||
        !m_impl->createTonemapResources() ||
        !m_impl->createSceneResources(error) ||
        !m_impl->createVolumeResources(error))
    {
        if (error != nullptr && error->isEmpty())
            *error = QStringLiteral("Vulkan renderer initialization failed");
        shutdown();
        return false;
    }
    if (m_impl->requestedTier == Tier::Auto)
    {
        if (m_impl->rayQuery && m_impl->accelerationStructure)
            m_impl->activeTier = Tier::RtHw;
        else
            m_impl->activeTier = Tier::Raster;
    }
    else
    {
        if (m_impl->requestedTier == Tier::RtHw || m_impl->requestedTier == Tier::RtReduced)
            m_impl->activeTier = (m_impl->rayQuery && m_impl->accelerationStructure)
                    ? m_impl->requestedTier : Tier::Raster;
        else
            m_impl->activeTier = Tier::Raster;
    }
    m_impl->initialized = true;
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

void Preview3DVulkanRenderer::Impl::recordFramePasses(
        VkCommandBuffer cmd, const Preview3DSceneFrame &frame, int width, int height,
        int slot, VkRenderPass outPass, VkFramebuffer outFramebuffer,
        VkPipeline tonePipeline, VkDescriptorSet toneSet,
        bool copyOutputToStaging, bool uploadDensity, bool uploadScreen)
{
    const VkDescriptorSet baseSet = slot == 0 ? sceneSet : sceneSet2;
    const VkDescriptorSet rtSet = slot == 0 ? sceneRtSet : sceneRtSet2;
    const VkDescriptorSet screenBaseSet = slot == 0 ? screenSet : screenSet2;
    const VkDescriptorSet volumeBaseSet = slot == 0 ? volumeSet : volumeSet2;
    if (uploadDensity && volumeActive && densityDirty)
    {
        VkImageMemoryBarrier densityBarrier{};
        densityBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        densityBarrier.oldLayout = densityInitialized
                ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                : VK_IMAGE_LAYOUT_UNDEFINED;
        densityBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        densityBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        densityBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        densityBarrier.image = densityImage;
        densityBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        densityBarrier.srcAccessMask = densityInitialized
                ? VK_ACCESS_SHADER_READ_BIT : 0;
        densityBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,
                             densityInitialized ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
                                                        : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                             &densityBarrier);
        VkBufferImageCopy densityCopy{};
        densityCopy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        densityCopy.imageExtent = { uint32_t(P3D_DENSITY_X), uint32_t(P3D_DENSITY_Y),
                                    uint32_t(P3D_DENSITY_Z) };
        vkCmdCopyBufferToImage(cmd, densityStagingBuffer, densityImage,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &densityCopy);
        densityBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        densityBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        densityBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        densityBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                             &densityBarrier);
        densityInitialized = true;
        densityDirty = false;
    }

    if (uploadScreen && screenVertexCount > 0 && screenDirty)
        copyScreenPicture(cmd);

    VkClearValue clearValues[2]{};
    clearValues[0].color.float32[0] = frame.hazeColor.redF() * 0.3f;
    clearValues[0].color.float32[1] = frame.hazeColor.greenF() * 0.3f;
    clearValues[0].color.float32[2] = frame.hazeColor.blueF() * 0.3f;
    clearValues[0].color.float32[3] = frame.transparentBackground ? 0.0f : 1.0f;
    clearValues[1].depthStencil.depth = 1.0f;
    clearValues[1].depthStencil.stencil = 0;

    VkRenderPassBeginInfo rpbi{};
    rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpbi.renderPass = hdrRenderPass;
    rpbi.framebuffer = hdrFramebuffer;
    rpbi.renderArea = { { 0, 0 }, { uint32_t(width), uint32_t(height) } };
    rpbi.clearValueCount = 2;
    rpbi.pClearValues = clearValues;
    vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport sceneViewport{ 0, 0, float(width), float(height), 0, 1 };
    VkRect2D sceneScissor{ { 0, 0 }, { uint32_t(width), uint32_t(height) } };
    vkCmdSetViewport(cmd, 0, 1, &sceneViewport);
    vkCmdSetScissor(cmd, 0, 1, &sceneScissor);
    {
        const bool useRt = useRayQueryPipeline && rtPipeline != VK_NULL_HANDLE;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          useRt ? rtPipeline : opaquePipeline);
        const VkPipelineLayout layout = useRt ? sceneRtPipelineLayout
                                              : scenePipelineLayout;
        const VkDescriptorSet set = useRt ? rtSet : baseSet;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
        VkDeviceSize offset = 0;
        if (staticVertexCount > 0)
        {
            vkCmdBindVertexBuffers(cmd, 0, 1, &staticBuffer, &offset);
            vkCmdDraw(cmd, uint32_t(staticVertexCount), 1, 0, 0);
        }
        if (fixtureVertexCount > 0)
        {
            vkCmdBindVertexBuffers(cmd, 0, 1, &fixtureBuffer, &offset);
            vkCmdDraw(cmd, uint32_t(fixtureVertexCount), 1, 0, 0);
        }
        if (screenVertexCount > 0)
        {
            // before the beams: they go over the pictures
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, screenPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    scenePipelineLayout, 0, 1, &screenBaseSet, 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &screenBuffer, &offset);
            vkCmdDraw(cmd, uint32_t(screenVertexCount), 1, 0, 0);
        }
        if (envBlendVertexCount > 0)
        {
            VkPipeline blendPipe = useRt ? rtBlendPipeline : envBlendPipeline;
            if (blendPipe != VK_NULL_HANDLE)
            {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, blendPipe);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
                vkCmdBindVertexBuffers(cmd, 0, 1, &envBlendBuffer, &offset);
                vkCmdDraw(cmd, uint32_t(envBlendVertexCount), 1, 0, 0);
            }
        }
        if (lineVertexCount > 0)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, linePipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    scenePipelineLayout, 0, 1, &baseSet, 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &lineBuffer, &offset);
            vkCmdDraw(cmd, uint32_t(lineVertexCount), 1, 0, 0);
        }
        if (beamVertexCount > 0)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, beamPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    scenePipelineLayout, 0, 1, &baseSet, 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &beamBuffer, &offset);
            vkCmdDraw(cmd, uint32_t(beamVertexCount), 1, 0, 0);
        }
        if (smokeVertexCount > 0)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, smokePipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    scenePipelineLayout, 0, 1, &baseSet, 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &smokeBuffer, &offset);
            vkCmdDraw(cmd, uint32_t(smokeVertexCount), 1, 0, 0);
        }
    }
    vkCmdEndRenderPass(cmd);

    VkImageMemoryBarrier depthBarrier{};
    depthBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    depthBarrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depthBarrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depthBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depthBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depthBarrier.image = depthImage;
    depthBarrier.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
    depthBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depthBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &depthBarrier);

    if (volumeFramebuffer != VK_NULL_HANDLE &&
        volumePipeline != VK_NULL_HANDLE)
    {
        VkClearValue volumeClear{};
        volumeClear.color.float32[0] = 0.0f;
        volumeClear.color.float32[1] = 0.0f;
        volumeClear.color.float32[2] = 0.0f;
        volumeClear.color.float32[3] = 1.0f;
        VkRenderPassBeginInfo volumeRp{};
        volumeRp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        volumeRp.renderPass = volumeRenderPass;
        volumeRp.framebuffer = volumeFramebuffer;
        volumeRp.renderArea = { { 0, 0 }, { uint32_t(volumeWidth),
                                            uint32_t(volumeHeight) } };
        volumeRp.clearValueCount = 1;
        volumeRp.pClearValues = &volumeClear;
        vkCmdBeginRenderPass(cmd, &volumeRp, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport volumeViewport{ 0, 0, float(volumeWidth),
                                   float(volumeHeight), 0, 1 };
        VkRect2D volumeScissor{ { 0, 0 }, { uint32_t(volumeWidth),
                                            uint32_t(volumeHeight) } };
        vkCmdSetViewport(cmd, 0, 1, &volumeViewport);
        vkCmdSetScissor(cmd, 0, 1, &volumeScissor);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, volumePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                volumePipelineLayout, 0, 1, &volumeBaseSet,
                                0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    VkImageMemoryBarrier volumeBarrier{};
    volumeBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    volumeBarrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    volumeBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    volumeBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    volumeBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    volumeBarrier.image = volumeImage;
    volumeBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    volumeBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    volumeBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &volumeBarrier);

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = hdrImage;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);

    VkClearValue outClear{};
    outClear.color.float32[0] = 0.0f;
    outClear.color.float32[1] = 0.0f;
    outClear.color.float32[2] = 0.0f;
    outClear.color.float32[3] = 1.0f;
    VkRenderPassBeginInfo outRp{};
    outRp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    outRp.renderPass = outPass;
    outRp.framebuffer = outFramebuffer;
    outRp.renderArea = { { 0, 0 }, { uint32_t(width), uint32_t(height) } };
    outRp.clearValueCount = 1;
    outRp.pClearValues = &outClear;
    vkCmdBeginRenderPass(cmd, &outRp, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport viewport{ 0, 0, float(width), float(height), 0, 1 };
    VkRect2D scissor{ { 0, 0 }, { uint32_t(width), uint32_t(height) } };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tonePipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            tonemapLayout, 0, 1, &toneSet, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRenderPass(cmd);

    if (copyOutputToStaging)
    {
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { uint32_t(width), uint32_t(height), 1 };
        vkCmdCopyImageToBuffer(cmd, outputImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               stagingBuffer, 1, &region);
    }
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
}

void Preview3DVulkanRenderer::Impl::destroyDirectResources()
{
    if (device == VK_NULL_HANDLE)
        return;
    if (externalTonemapPipeline)
    {
        vkDestroyPipeline(device, externalTonemapPipeline, nullptr);
        externalTonemapPipeline = VK_NULL_HANDLE;
    }
    if (externalRenderPass)
    {
        vkDestroyRenderPass(device, externalRenderPass, nullptr);
        externalRenderPass = VK_NULL_HANDLE;
    }
    externalFormat = VK_FORMAT_UNDEFINED;
    for (TargetView &tv : targetViews)
    {
        if (tv.framebuffer) vkDestroyFramebuffer(device, tv.framebuffer, nullptr);
        if (tv.view) vkDestroyImageView(device, tv.view, nullptr);
    }
    targetViews.clear();
    for (OverlaySlot &slot : overlaySlots)
    {
        if (slot.stagingMapped != nullptr)
        {
            vkUnmapMemory(device, slot.stagingMemory);
            slot.stagingMapped = nullptr;
        }
        if (slot.view) vkDestroyImageView(device, slot.view, nullptr);
        if (slot.image) vkDestroyImage(device, slot.image, nullptr);
        if (slot.memory) vkFreeMemory(device, slot.memory, nullptr);
        if (slot.staging) vkDestroyBuffer(device, slot.staging, nullptr);
        if (slot.stagingMemory) vkFreeMemory(device, slot.stagingMemory, nullptr);
        slot = OverlaySlot();
    }
}

bool Preview3DVulkanRenderer::Impl::ensureExternalTargetResources(
        VkFormat format, QString *error)
{
    if (externalRenderPass != VK_NULL_HANDLE && externalTonemapPipeline != VK_NULL_HANDLE &&
        externalFormat == format)
        return true;
    if (externalTonemapPipeline) { vkDestroyPipeline(device, externalTonemapPipeline, nullptr); externalTonemapPipeline = VK_NULL_HANDLE; }
    if (externalRenderPass) { vkDestroyRenderPass(device, externalRenderPass, nullptr); externalRenderPass = VK_NULL_HANDLE; }
    for (TargetView &tv : targetViews)
    {
        if (tv.framebuffer) vkDestroyFramebuffer(device, tv.framebuffer, nullptr);
        if (tv.view) vkDestroyImageView(device, tv.view, nullptr);
    }
    targetViews.clear();

    VkAttachmentDescription color{};
    color.format = format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo rpci{};
    rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpci.attachmentCount = 1;
    rpci.pAttachments = &color;
    rpci.subpassCount = 1;
    rpci.pSubpasses = &subpass;
    rpci.dependencyCount = 1;
    rpci.pDependencies = &dep;
    if (vkCreateRenderPass(device, &rpci, nullptr, &externalRenderPass) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("failed to create OpenXR target render pass");
        return false;
    }
    VkShaderModule vert = createShaderModule(p3d_fullscreen_vert,
                                             sizeof(p3d_fullscreen_vert) / sizeof(uint32_t));
    VkShaderModule frag = createShaderModule(p3d_tonemap_frag,
                                             sizeof(p3d_tonemap_frag) / sizeof(uint32_t));
    if (vert != VK_NULL_HANDLE && frag != VK_NULL_HANDLE)
        externalTonemapPipeline = createFullscreenPipeline(vert, frag, tonemapLayout,
                                                           externalRenderPass);
    if (vert) vkDestroyShaderModule(device, vert, nullptr);
    if (frag) vkDestroyShaderModule(device, frag, nullptr);
    if (externalTonemapPipeline == VK_NULL_HANDLE)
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
    if (image == VK_NULL_HANDLE || target.width <= 0 || target.height <= 0)
    {
        if (error) *error = QStringLiteral("invalid OpenXR render target");
        return VK_NULL_HANDLE;
    }
    for (const TargetView &tv : targetViews)
        if (tv.image == image)
            return tv.framebuffer;
    TargetView tv;
    tv.image = image;
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VkFormat(target.format);
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if (vkCreateImageView(device, &vi, nullptr, &tv.view) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("failed to create OpenXR target view");
        return VK_NULL_HANDLE;
    }
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = externalRenderPass;
    fb.attachmentCount = 1;
    fb.pAttachments = &tv.view;
    fb.width = uint32_t(target.width);
    fb.height = uint32_t(target.height);
    fb.layers = 1;
    if (vkCreateFramebuffer(device, &fb, nullptr, &tv.framebuffer) != VK_SUCCESS)
    {
        vkDestroyImageView(device, tv.view, nullptr);
        if (error) *error = QStringLiteral("failed to create OpenXR target framebuffer");
        return VK_NULL_HANDLE;
    }
    targetViews.push_back(tv);
    return tv.framebuffer;
}

bool Preview3DVulkanRenderer::Impl::ensureOverlaySlot(
        int slot, int width, int height, VkFormat format, QString *error)
{
    if (slot < 0 || slot > 1 || width <= 0 || height <= 0)
        return false;
    OverlaySlot &ov = overlaySlots[slot];
    if (ov.image != VK_NULL_HANDLE && ov.width == width && ov.height == height &&
        ov.format == format && ov.view != VK_NULL_HANDLE)
        return true;
    if (ov.stagingMapped != nullptr)
    {
        vkUnmapMemory(device, ov.stagingMemory);
        ov.stagingMapped = nullptr;
    }
    if (ov.view) { vkDestroyImageView(device, ov.view, nullptr); ov.view = VK_NULL_HANDLE; }
    if (ov.image) { vkDestroyImage(device, ov.image, nullptr); ov.image = VK_NULL_HANDLE; }
    if (ov.memory) { vkFreeMemory(device, ov.memory, nullptr); ov.memory = VK_NULL_HANDLE; }
    if (ov.staging) { vkDestroyBuffer(device, ov.staging, nullptr); ov.staging = VK_NULL_HANDLE; }
    if (ov.stagingMemory) { vkFreeMemory(device, ov.stagingMemory, nullptr); ov.stagingMemory = VK_NULL_HANDLE; }
    ov.stagingCapacity = 0;
    ov.width = ov.height = 0;
    ov.format = VK_FORMAT_UNDEFINED;

    if (!createImage(uint32_t(width), uint32_t(height), format,
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                     ov.image, ov.memory))
    {
        if (error) *error = QStringLiteral("failed to create overlay image");
        return false;
    }
    ov.view = createImageView(ov.image, format, VK_IMAGE_ASPECT_COLOR_BIT);
    const VkDeviceSize bytes = VkDeviceSize(width) * VkDeviceSize(height) * 4;
    if (ov.view == VK_NULL_HANDLE ||
        !createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                      VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      ov.staging, ov.stagingMemory) ||
        vkMapMemory(device, ov.stagingMemory, 0, bytes, 0, &ov.stagingMapped) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("failed to create overlay staging buffer");
        return false;
    }
    ov.stagingCapacity = bytes;
    ov.width = width;
    ov.height = height;
    ov.format = format;
    return true;
}

void Preview3DVulkanRenderer::Impl::updateDirectTonemapDescriptor(int slot)
{
    if (slot < 0 || slot > 1 || directToneSet[slot] == VK_NULL_HANDLE ||
        hdrView == VK_NULL_HANDLE || volumeView == VK_NULL_HANDLE)
        return;
    const OverlaySlot &ov = overlaySlots[slot];
    VkDescriptorImageInfo imageInfo{ hdrSampler, hdrView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorBufferInfo bufferInfo{ toneUniformBuffer, 0, sizeof(P3DToneUniforms) };
    VkDescriptorImageInfo volumeInfo{ hdrSampler, volumeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo overlayInfo{ overlaySampler,
                ov.view != VK_NULL_HANDLE ? ov.view : defaultOverlay.view,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet writes[4]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = directToneSet[slot];
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[0].pImageInfo = &imageInfo;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = directToneSet[slot];
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[1].pBufferInfo = &bufferInfo;
    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = directToneSet[slot];
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].pImageInfo = &volumeInfo;
    writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[3].dstSet = directToneSet[slot];
    writes[3].dstBinding = 3;
    writes[3].descriptorCount = 1;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[3].pImageInfo = &overlayInfo;
    vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
}

void Preview3DVulkanRenderer::Impl::updateAutoTier(double gpuMs, bool stereo)
{
    if (requestedTier != Tier::Auto || gpuMs <= 0.0)
        return;
    // Keep enough GPU headroom for overlay upload, OpenXR composition and
    // runtime reprojection. Auto falls back to raster only after a sustained
    // overrun so a single spike does not drop RT quality.
    const double budgetMs = stereo ? 7.2 : 4.2;
    if (autoFallbackToRaster)
    {
        activeTier = Tier::Raster;
        return;
    }
    if (gpuMs > budgetMs)
    {
        ++autoSlowFrames;
        if (autoSlowFrames >= 5)
        {
            autoFallbackToRaster = true;
            activeTier = Tier::Raster;
        }
    }
    else if (autoSlowFrames > 0)
    {
        --autoSlowFrames;
    }
}

bool Preview3DVulkanRenderer::render(const Preview3DSceneFrame &frame, QImage &image,
                                     QString *error)
{
    if (!m_impl->initialized)
    {
        if (error) *error = QStringLiteral("Vulkan renderer is not initialized");
        return false;
    }
    const int width = qMax(1, int(frame.viewport.width() * qMax(0.25, frame.resolutionScale)));
    const int height = qMax(1, int(frame.viewport.height() * qMax(0.25, frame.resolutionScale)));
    if (!m_impl->ensureTarget(width, height, error))
        return false;
    m_impl->useRayQueryPipeline = false;
    if (!m_impl->uploadGeometry(frame, width, height, error))
        return false;
    if (m_impl->activeTier != Tier::Raster && m_impl->rtPipeline != VK_NULL_HANDLE &&
        m_impl->rayQuery && m_impl->accelerationStructure)
    {
        QString asError;
        if (m_impl->buildAccelerationStructures(frame, &asError) && m_impl->tlasValid)
            m_impl->useRayQueryPipeline = true;
        else
            m_impl->useRayQueryPipeline = false;
    }
    if (m_impl->useRayQueryPipeline)
        ++m_impl->shadowRenders;
    if (!m_impl->prepareSceneUniforms(frame, width, height, 0, error))
        return false;

    if (vkWaitForFences(m_impl->device, 1, &m_impl->fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("Vulkan fence wait failed");
        return false;
    }
    vkResetFences(m_impl->device, 1, &m_impl->fence);

    P3DToneUniforms tone{};
    tone.params[0] = 1.1f;
    tone.params[1] = 1.0f; // internal output image stores gamma-encoded RGB
    tone.params[2] = float(qBound(0.0, double(frame.vignette), 1.0));
    const float maxDim = float(qMax(width, height));
    tone.vignette[0] = float(width) / maxDim;
    tone.vignette[1] = float(height) / maxDim;
    memcpy(m_impl->toneUniformMapped, &tone, sizeof(tone));

    VkCommandBuffer cmd = m_impl->commandBuffer;
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo cbi{};
    cbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &cbi) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("vkBeginCommandBuffer failed");
        return false;
    }

    if (m_impl->timestamps)
        vkCmdResetQueryPool(cmd, m_impl->queryPool, 0, 2);
    if (m_impl->timestamps)
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, m_impl->queryPool, 0);

    m_impl->recordFramePasses(cmd, frame, width, height, 0,
                              m_impl->outputRenderPass, m_impl->outputFramebuffer,
                              m_impl->tonemapPipeline, m_impl->tonemapSet,
                              true, true, true);

    if (m_impl->timestamps)
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, m_impl->queryPool, 1);

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("vkEndCommandBuffer failed");
        return false;
    }

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    VkResult res = vkQueueSubmit(m_impl->queue, 1, &submit, m_impl->fence);
    if (res == VK_ERROR_DEVICE_LOST)
    {
        m_impl->deviceLost = true;
        if (error) *error = QStringLiteral("Vulkan device lost");
        return false;
    }
    if (!checkVk(res, "vkQueueSubmit", error))
        return false;
    res = vkWaitForFences(m_impl->device, 1, &m_impl->fence, VK_TRUE, UINT64_MAX);
    if (res == VK_ERROR_DEVICE_LOST)
    {
        m_impl->deviceLost = true;
        if (error) *error = QStringLiteral("Vulkan device lost");
        return false;
    }
    if (!checkVk(res, "vkWaitForFences", error))
        return false;

    if (m_impl->timestamps)
    {
        uint64_t stamps[2] = { 0, 0 };
        if (vkGetQueryPoolResults(m_impl->device, m_impl->queryPool, 0, 2,
                                  sizeof(stamps), stamps, sizeof(uint64_t),
                                  VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) == VK_SUCCESS)
        {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(m_impl->physicalDevice, &props);
            const double ns = double(stamps[1] - stamps[0]) *
                    double(props.limits.timestampPeriod);
            m_impl->lastGpuMs = ns / 1e6;
        }
    }
    m_impl->updateAutoTier(m_impl->lastGpuMs, false);

    if (m_impl->stagingMapped == nullptr)
    {
        if (error) *error = QStringLiteral("Vulkan staging buffer is not mapped");
        return false;
    }
    if (image.size() != QSize(width, height) ||
        image.format() != QImage::Format_RGBA8888)
    {
        image = QImage(width, height, QImage::Format_RGBA8888);
    }
    const int bytesPerLine = width * 4;
    const uchar *src = static_cast<const uchar *>(m_impl->stagingMapped);
    if (image.bytesPerLine() == bytesPerLine)
    {
        memcpy(image.bits(), src, size_t(bytesPerLine) * size_t(height));
    }
    else
    {
        for (int y = 0; y < height; ++y)
            memcpy(image.scanLine(y), src + size_t(y) * size_t(bytesPerLine), bytesPerLine);
    }
    if (qAbs(frame.resolutionScale - 1.0) > 0.001 && !frame.viewport.isEmpty())
        image = image.scaled(frame.viewport, Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);
    image.setDevicePixelRatio(frame.devicePixelRatio);
    return true;
}

bool Preview3DVulkanRenderer::renderDirectStereo(
        const Preview3DSceneFrame &leftFrame, const Preview3DSceneFrame &rightFrame,
        const QImage &leftOverlay, const QImage &rightOverlay,
        const Preview3DRenderTarget &leftTarget, const Preview3DRenderTarget &rightTarget,
        QString *error)
{
    if (!m_impl->initialized)
    {
        if (error) *error = QStringLiteral("Vulkan renderer is not initialized");
        return false;
    }
    if (leftTarget.image == nullptr || rightTarget.image == nullptr ||
        leftTarget.width <= 0 || leftTarget.height <= 0 ||
        rightTarget.width != leftTarget.width ||
        rightTarget.height != leftTarget.height ||
        leftTarget.format != rightTarget.format)
    {
        if (error) *error = QStringLiteral("unsupported OpenXR render targets");
        return false;
    }
    const VkFormat targetFormat = VkFormat(leftTarget.format);
    const bool srgbTarget = targetFormat == VK_FORMAT_R8G8B8A8_SRGB ||
            targetFormat == VK_FORMAT_B8G8R8A8_SRGB;
    const bool bgraTarget = targetFormat == VK_FORMAT_B8G8R8A8_SRGB ||
            targetFormat == VK_FORMAT_B8G8R8A8_UNORM;
    if (!srgbTarget && !bgraTarget &&
        targetFormat != VK_FORMAT_R8G8B8A8_UNORM)
    {
        if (error) *error = QStringLiteral("unsupported OpenXR swapchain format");
        return false;
    }
    const int width = leftTarget.width;
    const int height = leftTarget.height;
    if (!m_impl->ensureTarget(width, height, error) ||
        !m_impl->ensureExternalTargetResources(targetFormat, error))
        return false;
    const VkFramebuffer leftFb = m_impl->targetFramebuffer(leftTarget, error);
    const VkFramebuffer rightFb = m_impl->targetFramebuffer(rightTarget, error);
    if (leftFb == VK_NULL_HANDLE || rightFb == VK_NULL_HANDLE)
        return false;
    if (qAbs(leftFrame.resolutionScale - 1.0) > 0.001 ||
        qAbs(rightFrame.resolutionScale - 1.0) > 0.001)
    {
        if (error) *error = QStringLiteral("direct rendering requires render scale 1.0");
        return false;
    }

    m_impl->useRayQueryPipeline = false;
    if (!m_impl->uploadGeometry(leftFrame, width, height, error))
        return false;
    if (m_impl->activeTier != Tier::Raster && m_impl->rtPipeline != VK_NULL_HANDLE &&
        m_impl->rayQuery && m_impl->accelerationStructure)
    {
        QString asError;
        if (m_impl->buildAccelerationStructures(leftFrame, &asError) && m_impl->tlasValid)
            m_impl->useRayQueryPipeline = true;
    }
    if (m_impl->useRayQueryPipeline)
        ++m_impl->shadowRenders;
    if (!m_impl->prepareSceneUniforms(leftFrame, width, height, 0, error) ||
        !m_impl->prepareSceneUniforms(rightFrame, width, height, 1, error))
        return false;

    const VkFormat overlayFormat = srgbTarget ? VK_FORMAT_B8G8R8A8_SRGB
                                              : VK_FORMAT_B8G8R8A8_UNORM;
    const QImage *overlays[2] = { &leftOverlay, &rightOverlay };
    for (int slot = 0; slot < 2; ++slot)
    {
        if (!m_impl->ensureOverlaySlot(slot, width, height, overlayFormat, error))
            return false;
        QImage src = *overlays[slot];
        if (src.isNull() || src.width() <= 0 || src.height() <= 0)
        {
            memset(m_impl->overlaySlots[slot].stagingMapped, 0, width * height * 4);
        }
        else
        {
            if (src.format() != QImage::Format_ARGB32_Premultiplied)
                src = src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (src.width() != width || src.height() != height)
                src = src.scaled(width, height, Qt::IgnoreAspectRatio,
                                 Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_ARGB32_Premultiplied);
            uchar *dst = static_cast<uchar *>(m_impl->overlaySlots[slot].stagingMapped);
            const int rowBytes = width * 4;
            for (int y = 0; y < height; ++y)
                memcpy(dst + size_t(y) * size_t(rowBytes), src.constScanLine(y), rowBytes);
        }
        m_impl->updateDirectTonemapDescriptor(slot);
    }

    if (vkWaitForFences(m_impl->device, 1, &m_impl->fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("Vulkan fence wait failed");
        return false;
    }
    vkResetFences(m_impl->device, 1, &m_impl->fence);

    P3DToneUniforms tone{};
    tone.params[0] = 1.1f;
    tone.params[1] = srgbTarget ? 0.0f : 1.0f;
    tone.params[2] = float(qBound(0.0, double(leftFrame.vignette), 1.0));
    const float maxDim = float(qMax(width, height));
    tone.vignette[0] = float(width) / maxDim;
    tone.vignette[1] = float(height) / maxDim;
    memcpy(m_impl->toneUniformMapped, &tone, sizeof(tone));

    VkCommandBuffer cmd = m_impl->commandBuffer;
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo cbi{};
    cbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &cbi) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("vkBeginCommandBuffer failed");
        return false;
    }
    if (m_impl->timestamps)
        vkCmdResetQueryPool(cmd, m_impl->queryPool, 0, 2);
    if (m_impl->timestamps)
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, m_impl->queryPool, 0);

    const Preview3DSceneFrame *frames[2] = { &leftFrame, &rightFrame };
    const VkFramebuffer framebuffers[2] = { leftFb, rightFb };
    for (int slot = 0; slot < 2; ++slot)
    {
        auto &ov = m_impl->overlaySlots[slot];
        VkImageMemoryBarrier ovBarrier{};
        ovBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        ovBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ovBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        ovBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        ovBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        ovBarrier.image = ov.image;
        ovBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        ovBarrier.srcAccessMask = 0;
        ovBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &ovBarrier);
        VkBufferImageCopy ovCopy{};
        ovCopy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        ovCopy.imageExtent = { uint32_t(width), uint32_t(height), 1 };
        vkCmdCopyBufferToImage(cmd, ov.staging, ov.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ovCopy);
        ovBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        ovBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ovBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        ovBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                             nullptr, 1, &ovBarrier);
        if (slot == 1)
        {
            VkMemoryBarrier between{};
            between.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            between.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
            between.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                 VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &between,
                                 0, nullptr, 0, nullptr);
        }
        m_impl->recordFramePasses(cmd, *frames[slot], width, height, slot,
                                  m_impl->externalRenderPass, framebuffers[slot],
                                  m_impl->externalTonemapPipeline,
                                  m_impl->directToneSet[slot],
                                  false, slot == 0, slot == 0);
    }
    if (m_impl->timestamps)
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, m_impl->queryPool, 1);
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS)
    {
        if (error) *error = QStringLiteral("vkEndCommandBuffer failed");
        return false;
    }
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    VkResult res = vkQueueSubmit(m_impl->queue, 1, &submit, m_impl->fence);
    if (res == VK_ERROR_DEVICE_LOST)
    {
        m_impl->deviceLost = true;
        if (error) *error = QStringLiteral("Vulkan device lost");
        return false;
    }
    if (!checkVk(res, "vkQueueSubmit", error))
        return false;
    res = vkWaitForFences(m_impl->device, 1, &m_impl->fence, VK_TRUE, UINT64_MAX);
    if (res == VK_ERROR_DEVICE_LOST)
    {
        m_impl->deviceLost = true;
        if (error) *error = QStringLiteral("Vulkan device lost");
        return false;
    }
    if (!checkVk(res, "vkWaitForFences", error))
        return false;
    if (m_impl->timestamps)
    {
        uint64_t stamps[2] = { 0, 0 };
        if (vkGetQueryPoolResults(m_impl->device, m_impl->queryPool, 0, 2,
                                  sizeof(stamps), stamps, sizeof(uint64_t),
                                  VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) == VK_SUCCESS)
        {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(m_impl->physicalDevice, &props);
            const double ns = double(stamps[1] - stamps[0]) *
                    double(props.limits.timestampPeriod);
            m_impl->lastGpuMs = ns / 1e6;
        }
    }
    m_impl->updateAutoTier(m_impl->lastGpuMs, true);
    return true;
}

double Preview3DVulkanRenderer::lastGpuTimeMs() const { return m_impl->lastGpuMs; }
int Preview3DVulkanRenderer::staticUploadCount() const { return m_impl->staticUploads; }
int Preview3DVulkanRenderer::shadowRenderCount() const { return m_impl->shadowRenders; }

QString Preview3DVulkanRenderer::diagnostics() const
{
    QString tier = tierName();
    return QStringLiteral("Vulkan: %1 | %2 | API %3 | tier %4%5 | verts %6/%7/%8/%9/%10/%11 | env tris %12 tex %13 | tlas %14")
            .arg(m_impl->deviceName, m_impl->driverName, m_impl->apiVersionText, tier,
                 m_impl->rayQuery ? QStringLiteral(" (ray query)") : QString())
            .arg(m_impl->staticVertexCount).arg(m_impl->fixtureVertexCount)
            .arg(m_impl->lineVertexCount).arg(m_impl->beamVertexCount)
            .arg(m_impl->smokeVertexCount).arg(m_impl->envBlendVertexCount)
            .arg(m_impl->envTriangleCount).arg(m_impl->envTextureCount)
            .arg(m_impl->tlasValid ? 1 : 0);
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
    m_impl->requestedTier = tier;
    m_impl->autoFallbackToRaster = false;
    m_impl->autoSlowFrames = 0;
    if (m_impl->initialized)
    {
        if (tier == Tier::Raster || !m_impl->rayQuery || !m_impl->accelerationStructure)
            m_impl->activeTier = Tier::Raster;
        else if (tier == Tier::Auto)
            m_impl->activeTier = Tier::RtHw;
        else
            m_impl->activeTier = tier;
    }
}

Preview3DVulkanRenderer::Tier Preview3DVulkanRenderer::qualityTier() const
{
    return m_impl->activeTier;
}

bool Preview3DVulkanRenderer::isRayTracingReady() const
{
    return m_impl != nullptr && m_impl->initialized &&
            m_impl->rayQuery && m_impl->accelerationStructure &&
            m_impl->rtPipeline != VK_NULL_HANDLE;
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
