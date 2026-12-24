/*
  Q Light Controller Plus
  hostrenderthread.cpp
*/

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSharedPointer>

#include "hostrenderthread.h"
#include "hostscene.h"
#include "xrsession.h"
#include "protocol/vrprotocol.h"

#if defined(QLC_PREVIEW3D_VULKAN)
#include "vulkanrenderer.h"
#endif

namespace preview3d
{
namespace vr
{

HostRenderThread::HostRenderThread(bool mockMode, const QString &mockFailure,
                                   const QString &mockPassthrough, const QString &cacheDir,
                                   QObject *parent)
    : QThread(parent)
    , m_mockMode(mockMode)
    , m_mockFailure(mockFailure)
    , m_mockPassthrough(mockPassthrough)
    , m_cacheDir(cacheDir)
{
    qRegisterMetaType<preview3d::vr::RenderCaps>("preview3d::vr::RenderCaps");
}

HostRenderThread::~HostRenderThread()
{
    requestStop();
    wait();
}

void HostRenderThread::setSnapshot(const QByteArray &sceneBytes)
{
    QMutexLocker locker(&m_mutex);
    m_sceneBytes = sceneBytes;
    m_sceneDirty = true;
}

void HostRenderThread::setLiveState(const QByteArray &liveBytes)
{
    QMutexLocker locker(&m_mutex);
    m_liveBytes = liveBytes;
    m_liveDirty = true;
}

void HostRenderThread::setSettings(const VrSettings &settings, int mode)
{
    QMutexLocker locker(&m_mutex);
    m_settings = settings;
    m_mode = mode;
}

void HostRenderThread::startSession()
{
    QMutexLocker locker(&m_mutex);
    m_sessionStartRequested = true;
    m_sessionWait.wakeAll();
}

void HostRenderThread::requestStop()
{
    m_stop.store(true);
    QMutexLocker locker(&m_mutex);
    m_sessionWait.wakeAll();
}

void HostRenderThread::run()
{
    if (m_mockMode)
        runMock();
    else
        runOpenXr();
}

void HostRenderThread::runMock()
{
    RenderCaps caps;
    caps.runtimeName = QStringLiteral("Mock OpenXR");
    caps.runtimeVersion = QStringLiteral("1.0");
    caps.apiVersion = QStringLiteral("1.1.0");
    caps.gpu = QStringLiteral("Mock GPU");
    caps.tier = QStringLiteral("Raster");
    caps.extensions << QStringLiteral("XR_KHR_vulkan_enable2")
                    << QStringLiteral("XR_EXT_local_floor");
    if (m_mockFailure == QStringLiteral("runtime"))
    {
        caps.runtimeName.clear();
        caps.runtimeVersion.clear();
        caps.apiVersion.clear();
        caps.passthroughReason = QStringLiteral("runtimeUnavailable");
    }
    else if (m_mockFailure == QStringLiteral("vulkan"))
    {
        caps.passthroughReason = QStringLiteral("vulkanUnavailable");
    }
    else if (m_mockPassthrough == QStringLiteral("blend"))
    {
        caps.passthroughAlphaBlend = true;
        caps.passthroughReason = QStringLiteral("blendMode");
    }
    else if (m_mockPassthrough == QStringLiteral("fb"))
    {
        caps.passthroughFbLayer = true;
        caps.passthroughReason = QStringLiteral("fbLayer");
    }
    else
    {
        caps.passthroughReason = QStringLiteral("runtimeUnsupported");
    }
    emit initialized(caps);

    HostSceneTranslator translator;
    QByteArray sceneBytes, liveBytes;
    bool sceneDirty = false, liveDirty = false;
    VrSettings settings;
    {
        QMutexLocker locker(&m_mutex);
        settings = m_settings;
    }

#if defined(QLC_PREVIEW3D_VULKAN)
    QScopedPointer<Preview3DVulkanRenderer> renderer;
    if (m_mockFailure.isEmpty() && Preview3DVulkanRenderer::isSupported())
    {
        renderer.reset(new Preview3DVulkanRenderer);
        QString renderError;
        if (!renderer->initialize(&renderError))
        {
            caps.warnings << QStringLiteral("Mock renderer unavailable: %1").arg(renderError);
            renderer.reset();
        }
    }
#endif
    QElapsedTimer timer;
    timer.start();
    QElapsedTimer heartbeatTimer;
    heartbeatTimer.start();
    quint64 frameNumber = 0;
    double lastRenderMs = 0.0;
    bool rendererChecked = false;
    while (!m_stop.load())
    {
        {
            QMutexLocker locker(&m_mutex);
            if (m_sceneDirty)
            {
                sceneBytes = m_sceneBytes;
                sceneDirty = true;
                m_sceneDirty = false;
            }
            if (m_liveDirty)
            {
                liveBytes = m_liveBytes;
                liveDirty = true;
                m_liveDirty = false;
            }
            settings = m_settings;
        }
        if (sceneDirty)
        {
            QString error;
            if (!sceneBytes.isEmpty() && !translator.updateSnapshot(sceneBytes, &error))
            {
                emit failed(QStringLiteral("invalidSceneSnapshot"), error);
                return;
            }
            sceneDirty = false;
        }
        if (liveDirty)
        {
            QString error;
            if (!liveBytes.isEmpty() && !translator.updateLiveState(liveBytes, &error))
            {
                emit failed(QStringLiteral("invalidLiveState"), error);
                return;
            }
            liveDirty = false;
        }
        ++frameNumber;
        const double timeSeconds = timer.elapsed() / 1000.0;
#if defined(QLC_PREVIEW3D_VULKAN)
        if (renderer.data() != nullptr && !translator.scene().placements.isEmpty() &&
            (frameNumber % 6 == 0))
        {
            QElapsedTimer renderTimer;
            renderTimer.start();
            Preview3DSceneFrame frame = translator.buildFrame(
                        QVector3D(4.5f, -5.5f, 3.0f), QVector3D(0, 0, 0.8f),
                        QVector3D(0, 0, 1), qDegreesToRadians(80.0),
                        QSize(320, 240), 1.0, settings, timeSeconds);
            QImage image;
            QString renderError;
            if (renderer->render(frame, image, &renderError))
                lastRenderMs = renderer->lastGpuTimeMs();
            rendererChecked = true;
        }
        Q_UNUSED(rendererChecked)
#endif
        if (heartbeatTimer.elapsed() >= 250)
        {
            heartbeatTimer.restart();
            emit heartbeat(m_mockFailure == QStringLiteral("hang-render") ? 0 : frameNumber,
                           lastRenderMs, lastRenderMs, steadyNowNs());
        }
        msleep(16);
    }
}

void HostRenderThread::runOpenXr()
{
#if defined(QLC_PREVIEW3D_VULKAN)
    XrHostSession xr;
    QString errorCode, errorMessage;
    if (!xr.initialize(&errorCode, &errorMessage))
    {
        emit failed(errorCode, errorMessage);
        return;
    }
    RenderCaps caps;
    const XrSessionCaps &xc = xr.capabilities();
    caps.runtimeName = xc.runtimeName;
    caps.runtimeVersion = xc.runtimeVersion;
    caps.apiVersion = xc.apiVersion;
    caps.gpu = xc.gpu;
    caps.tier = m_settings.qualityTier == QStringLiteral("auto") ||
            m_settings.qualityTier.isEmpty()
            ? QStringLiteral("RT-HW") : m_settings.qualityTier;
    caps.extensions = xc.extensions;
    caps.warnings = xc.warnings;
    caps.passthroughAlphaBlend = xc.passthroughAlphaBlend;
    caps.passthroughFbLayer = xc.passthroughFbLayer;
    caps.passthroughReason = xc.passthroughReason;
    emit initialized(caps);

    {
        QMutexLocker locker(&m_mutex);
        while (!m_sessionStartRequested && !m_stop.load())
            m_sessionWait.wait(&m_mutex, 50);
    }
    if (m_stop.load())
        return;
    if (!xr.startSession(&errorCode, &errorMessage))
    {
        emit failed(errorCode, errorMessage);
        xr.shutdown();
        return;
    }

    Preview3DVulkanRenderer renderer;
    if (!renderer.initialize(&errorMessage))
    {
        emit failed(QStringLiteral("vulkanInitFailed"),
                    QStringLiteral("Vulkan renderer initialization failed: %1").arg(errorMessage));
        xr.shutdown();
        return;
    }
    auto applyTier = [&](const QString &tier) {
        if (tier == QStringLiteral("raster"))
            renderer.setQualityTier(Preview3DVulkanRenderer::Tier::Raster);
        else if (tier == QStringLiteral("rt-reduced"))
            renderer.setQualityTier(Preview3DVulkanRenderer::Tier::RtReduced);
        else if (tier == QStringLiteral("rt-hw"))
            renderer.setQualityTier(Preview3DVulkanRenderer::Tier::RtHw);
        else
            renderer.setQualityTier(Preview3DVulkanRenderer::Tier::Auto);
    };
    VrSettings settings;
    {
        QMutexLocker locker(&m_mutex);
        settings = m_settings;
    }
    applyTier(settings.qualityTier);
    xr.setPassthroughBlend(settings.passthroughBlend);

    HostSceneTranslator translator;
    QByteArray sceneBytes, liveBytes;
    bool sceneDirty = false, liveDirty = false;
    bool settingsDirty = false;
    QElapsedTimer heartbeatTimer;
    heartbeatTimer.start();
    QElapsedTimer frameTimer;
    quint64 frameNumber = 0;
    double lastFrameMs = 0.0;
    double lastGpuMs = 0.0;
    QString lastSessionState;
    while (!m_stop.load())
    {
        {
            QMutexLocker locker(&m_mutex);
            if (m_sceneDirty)
            {
                sceneBytes = m_sceneBytes;
                sceneDirty = true;
                m_sceneDirty = false;
            }
            if (m_liveDirty)
            {
                liveBytes = m_liveBytes;
                liveDirty = true;
                m_liveDirty = false;
            }
            if (settings != m_settings)
            {
                settings = m_settings;
                settingsDirty = true;
            }
        }
        if (sceneDirty)
        {
            QString error;
            if (!sceneBytes.isEmpty() && !translator.updateSnapshot(sceneBytes, &error))
            {
                emit failed(QStringLiteral("invalidSceneSnapshot"), error);
                renderer.shutdown();
                xr.shutdown();
                return;
            }
            sceneDirty = false;
            if (!translator.warnings().isEmpty())
                emit stateChanged(lastSessionState.isEmpty() ? QStringLiteral("running") : lastSessionState,
                                  translator.warnings(), QStringList());
        }
        if (liveDirty)
        {
            QString error;
            if (!liveBytes.isEmpty() && !translator.updateLiveState(liveBytes, &error))
            {
                emit failed(QStringLiteral("invalidLiveState"), error);
                renderer.shutdown();
                xr.shutdown();
                return;
            }
            liveDirty = false;
        }
        if (settingsDirty)
        {
            applyTier(settings.qualityTier);
            xr.setPassthroughBlend(settings.passthroughBlend);
            settingsDirty = false;
        }
        bool shouldExit = false;
        if (!xr.pollEvents(&errorCode, &errorMessage, shouldExit))
        {
            emit failed(errorCode, errorMessage);
            renderer.shutdown();
            xr.shutdown();
            return;
        }
        bool ptEnabled = false;
        QString ptReason;
        while (xr.takePassthroughEvent(ptEnabled, ptReason))
            emit passthroughStateChanged(ptEnabled, ptReason);
        if (shouldExit)
        {
            emit stateChanged(QStringLiteral("exiting"), QStringList(), QStringList());
            break;
        }
        const QString sessionState = xr.sessionStateName();
        if (sessionState != lastSessionState)
        {
            lastSessionState = sessionState;
            emit stateChanged(sessionState, QStringList(), QStringList());
        }
        if (!xr.isFrameLoopRunning())
        {
            msleep(5);
            ++frameNumber;
            if (heartbeatTimer.elapsed() >= 250)
            {
                heartbeatTimer.restart();
                emit heartbeat(frameNumber, lastFrameMs, lastGpuMs, steadyNowNs());
            }
            continue;
        }
        XrFrameInfo fi;
        if (!xr.beginFrame(fi, &errorCode, &errorMessage))
        {
            emit failed(errorCode, errorMessage);
            renderer.shutdown();
            xr.shutdown();
            return;
        }
        QImage leftImage, rightImage;
        frameTimer.restart();
        if (fi.shouldRender && fi.eyes.size() >= 2)
        {
            const Preview3DScene &scene = translator.scene();
            const QVector3D originPos(
                        float(scene.room.centerX() + settings.originX),
                        float(scene.room.centerY() + settings.originY),
                        float(scene.room.minZ + settings.originZ));
            const QQuaternion originRot =
                    QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(settings.originYaw));
            const double timeSeconds = fi.predictedTimeSeconds;
            for (int eye = 0; eye < 2; ++eye)
            {
                const XrEyeView &ev = fi.eyes.at(eye);
                const QVector3D worldPos = originPos + originRot.rotatedVector(ev.position);
                const QQuaternion worldRot = originRot * ev.orientation;
                const QVector3D forward = worldRot.rotatedVector(QVector3D(0, 1, 0)).normalized();
                const QVector3D up = worldRot.rotatedVector(QVector3D(0, 0, 1)).normalized();
                Preview3DSceneFrame frame = translator.buildFrame(
                            worldPos, worldPos + forward * 10.0f, up, ev.fovY,
                            QSize(ev.width, ev.height), 1.0, settings, timeSeconds);
                QImage eyeImage;
                QString renderError;
                if (!renderer.render(frame, eyeImage, &renderError))
                {
                    emit failed(QStringLiteral("vulkanRenderFailed"), renderError);
                    renderer.shutdown();
                    xr.shutdown();
                    return;
                }
                if (eye == 0)
                    leftImage = eyeImage;
                else
                    rightImage = eyeImage;
            }
            lastFrameMs = frameTimer.elapsed();
            lastGpuMs = renderer.lastGpuTimeMs();
        }
        ++frameNumber;
        if (!xr.endFrame(fi, leftImage, rightImage, settings.passthroughBlend,
                         &errorCode, &errorMessage))
        {
            emit failed(errorCode, errorMessage);
            renderer.shutdown();
            xr.shutdown();
            return;
        }
        if (heartbeatTimer.elapsed() >= 250)
        {
            heartbeatTimer.restart();
            emit heartbeat(frameNumber, lastFrameMs, lastGpuMs, steadyNowNs());
        }
    }
    renderer.shutdown();
    xr.shutdown();
    emit stateChanged(QStringLiteral("stopped"), QStringList(), QStringList());
#else
    emit failed(QStringLiteral("vulkanUnsupported"),
                QStringLiteral("VR host was built without the Vulkan renderer."));
#endif
}

} // namespace vr
} // namespace preview3d
