/*
  Q Light Controller Plus
  hostrenderthread.cpp
*/

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMap>
#include <QSharedPointer>

#include "hostrenderthread.h"
#include "hostscene.h"
#include "xrsession.h"
#include "ui/vrpanel.h"
#include "ui/vrhostui.h"
#include "ui/vroverlay.h"
#include "ui/vrsmooth.h"
#include "interaction/vrorigin.h"
#include "interaction/vrinteraction.h"
#include "interaction/vrhandinput.h"
#include "scene/trussgeometry.h"
#include "vrpassthrough.h"
#include "protocol/vrprotocol.h"

#if defined(QLC_PREVIEW3D_VULKAN)
#include <vulkan/vulkan.h>
#include "vulkanrenderer.h"
#include "preview3duilayer.h"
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

void HostRenderThread::deliverEditResult(const EditResultMessage &result)
{
    QMutexLocker locker(&m_mutex);
    m_editResults << result;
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
    caps.controllerTracking = true;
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
    else if (m_mockPassthrough == QStringLiteral("meta"))
    {
        caps.passthroughReason = QStringLiteral("metaDeveloperRequired");
    }
    else if (m_mockPassthrough == QStringLiteral("runtime"))
    {
        caps.passthroughReason = QStringLiteral("runtimeUnavailable");
    }
    else if (m_mockPassthrough == QStringLiteral("vulkan"))
    {
        caps.passthroughReason = QStringLiteral("vulkanUnavailable");
    }
    else if (m_mockPassthrough == QStringLiteral("session"))
    {
        caps.passthroughReason = QStringLiteral("sessionNotRunning");
    }
    else if (m_mockPassthrough == QStringLiteral("lost"))
    {
        caps.passthroughAlphaBlend = true;
        caps.passthroughReason = QStringLiteral("blendMode");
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
        if (m_mockPassthrough == QStringLiteral("lost") && frameNumber == 12)
            emit passthroughStateChanged(false, QStringLiteral("sessionStateChanged"));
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
        const int targetFps = settings.fpsTarget;
        const int targetSleep = targetFps > 0 ? qMax(1, 1000 / targetFps) : 1;
        msleep(targetSleep);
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
    bool ptAvailableEffective = xc.passthroughAlphaBlend || xc.passthroughFbLayer;
    QString ptExplanation = passthroughReasonExplanation(xc.passthroughReason, xc.runtimeName);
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
    caps.handTracking = xc.handTracking;
    caps.controllerTracking = xc.controllerTracking;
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
    int currentMode = 0;
    {
        QMutexLocker locker(&m_mutex);
        settings = m_settings;
        currentMode = m_mode;
    }
    bool directRenderSupported = false;
    const XrVulkanContext xvc = xr.vulkanContext();
    const VkFormat xrFormat = VkFormat(xvc.swapchainFormat);
    const bool xrFormatSupported = (xrFormat == VK_FORMAT_R8G8B8A8_UNORM ||
                                    xrFormat == VK_FORMAT_B8G8R8A8_UNORM ||
                                    xrFormat == VK_FORMAT_R8G8B8A8_SRGB ||
                                    xrFormat == VK_FORMAT_B8G8R8A8_SRGB);
    const bool sameEyeExtent = xvc.swapchainWidth[0] > 0 &&
            xvc.swapchainWidth[0] == xvc.swapchainWidth[1] &&
            xvc.swapchainHeight[0] > 0 &&
            xvc.swapchainHeight[0] == xvc.swapchainHeight[1];
    if (xvc.device != nullptr && xrFormatSupported && sameEyeExtent)
    {
        Preview3DExternalVulkan ext;
        ext.instance = xvc.instance;
        ext.physicalDevice = xvc.physicalDevice;
        ext.device = xvc.device;
        ext.queue = xvc.queue;
        ext.queueFamily = xvc.queueFamily;
        ext.accelerationStructure = xvc.accelerationStructure;
        ext.rayQuery = xvc.rayQuery;
        ext.bufferDeviceAddress = xvc.bufferDeviceAddress;
        if (renderer.initializeWithExternalDevice(ext, &errorMessage))
        {
            applyTier(settings.qualityTier);
            const bool wantsRayTracing = settings.qualityTier == QStringLiteral("rt-hw") ||
                    settings.qualityTier == QStringLiteral("rt-reduced");
            if (wantsRayTracing && !renderer.isRayTracingReady())
            {
                // The OpenXR device could not enable ray tracing. Keep the
                // requested visual quality by using the renderer's own device
                // and the swapchain copy path instead of silently degrading
                // the direct path to raster shading.
                renderer.shutdown();
                errorMessage.clear();
            }
            else
            {
                directRenderSupported = true;
            }
        }
        else
        {
            renderer.shutdown();
            errorMessage.clear();
        }
    }
    if (!directRenderSupported && !renderer.initialize(&errorMessage))
    {
        emit failed(QStringLiteral("vulkanInitFailed"),
                    QStringLiteral("Vulkan renderer initialization failed: %1").arg(errorMessage));
        xr.shutdown();
        return;
    }
    applyTier(settings.qualityTier);

    HostSceneTranslator translator;
    VrInteraction interaction;
    VrHostUi hostUi;
    VrOriginRig rig;
    rig.setConfig(VrRigConfig::fromSettings(settings));
    interaction.setConfig(VrInteractionConfig{ settings.gridSnap, settings.angleSnap, 0.25, settings.haptics });
    interaction.setOperateMode(currentMode == 1);
    interaction.setEnvironmentRaycastCallback([&translator](const QVector3D &origin,
                                                            const QVector3D &dir,
                                                            QVector3D &worldHit,
                                                            QVector2D &local) {
        QVector3D hit;
        if (!translator.raycastEnvironment(origin, dir, hit))
            return false;
        const Preview3DScene &s = translator.scene();
        const EnvironmentDesc &env = s.environment;
        const float floorZ = float(s.room.minZ + env.offset.z());
        if (qAbs(hit.z() - floorZ) > 0.25f)
            return false;
        const QVector3D anchor(float(s.room.centerX() + env.offset.x()),
                               float(s.room.centerY() + env.offset.y()),
                               floorZ);
        const QQuaternion rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1),
                                                               float(env.yaw));
        const QVector3D rel = rot.conjugated().rotatedVector(hit - anchor);
        local = QVector2D(rel.x(), rel.y());
        worldHit = hit;
        return true;
    });
    QImage wristImage, radialImage, propertyImage;
    VrPanelTransform wristTransform, radialTransform, propertyTransform, bottomBarTransform, modeSwitchTransform;
    QImage bottomBarImage, modeSwitchImage;
    QImage floatingImage;
    VrPanelTransform floatingTransform;
    VrPanelTransform floatingBaseTransform;
    bool radialVisible = false;
    bool settingsVisible = false;
    bool propertyMenuOpen = false;
    VrSelection lastPropertySelection;
    bool panelsDirty = true;
    bool panelsRenderDirty = true;
    bool panelRenderDirty[6] = { true, true, true, true, true, true };
    bool prevTriggerDown[2] = { false, false };
    bool prevGripDown[2] = { false, false };
    bool prevSecondaryDown[2] = { false, false };
    bool prevMenuDown[2] = { false, false };
    bool panelHeld[2] = { false, false };
    int activePanel[2] = { -1, -1 };
    int hoveredPanel[2] = { -1, -1 };
    QString lastHoverWidget[2];
    double panelSizeW[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    double panelSizeH[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    bool panelSizeInit[6] = { false, false, false, false, false, false };
    VrSmoothValue settingsShowAnim;
    VrSmoothValue radialShowAnim;
    VrSmoothValue propertyShowAnim;
    VrSmoothValue floatingShowAnim;
    VrSmoothValue bottomBarShowAnim;
    VrSmoothValue modeSwitchShowAnim;
    VrSmoothValue noticeAnim;
    VrSmoothValue passthroughAnim;
    QString lastNoticeText;
    QString displayedNotice;
    QImage noticeImage;
    double noticeShownAt = -1.0;
    bool noticeShownError = false;
    QElapsedTimer uiClock;
    uiClock.start();
    float smoothedTrigger[2] = { 0.0f, 0.0f };
    float smoothedSqueeze[2] = { 0.0f, 0.0f };
    QVector2D smoothedStick[2];
    modeSwitchShowAnim.snap(0.0);
    modeSwitchShowAnim.setTarget(1.0);
    bottomBarShowAnim.snap(0.0);
    bottomBarShowAnim.setTarget(1.0);
    noticeAnim.snap(0.0);

    // pointers: hands and controllers in the space of the headset
    VrHandInput handInput[2] = { VrHandInput(true), VrHandInput(false) };
    VrHandPose handPose[2];
    VrSteadyAim controllerAim[2];
    VrAirStick airStick[2];
    VrPanelAnchor panelAnchor;
    bool handUsed[2] = { false, false };
    bool poking[2] = { false, false };
    bool pokeDown[2] = { false, false };
    bool pokeArmed[2] = { false, false };
    double panelReach = 1.0;            // panels come closer for bare hands
    double passthroughDragged = -1.0;   // value while the slider is still held
    double passthroughOwnUntil = 0.0;   // until then our value counts, not an older one of the main window
    VrOverlayFrame overlay;
    Preview3DUiLayer uiLayer;
    quint64 lastUiSceneRevision = 0;
    VrSelection lastUiSelection;
    bool lastUiOperate = false;
    bool lastUiLivePreview = false;
    double lastUiAmbient = -1.0;
    VrTool lastUiTool = VrTool::Select;
    bool lastUiSettingsOpen = false;
    VrSettings lastUiSettings;
    lastUiSettings.enabled = !settings.enabled;
    QHash<quint32, FixtureDescriptor> descriptorMap;
    QElapsedTimer frameDeltaTimer;
    frameDeltaTimer.start();
    QByteArray sceneBytes, liveBytes;
    bool sceneDirty = false, liveDirty = false;
    bool settingsDirty = false;
    int appliedMode = currentMode;
    bool modeDirty = false;
    QElapsedTimer heartbeatTimer;
    heartbeatTimer.start();
    QElapsedTimer frameTimer;
    QImage leftImage, rightImage;
    quint64 frameNumber = 0;
    double lastFrameMs = 0.0;
    double lastGpuMs = 0.0;
    QString lastSessionState;
    VrSelection lastEmittedSelection;
    QString noticeForHaptics;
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
            // The main window sends its settings back after each change. While the
            // slider moves these are old values, they would make it jump.
            if (uiClock.nsecsElapsed() / 1e9 < passthroughOwnUntil)
                m_settings.passthroughBlend = settings.passthroughBlend;
            if (settings != m_settings)
            {
                settings = m_settings;
                settingsDirty = true;
            }
            if (currentMode != m_mode)
            {
                currentMode = m_mode;
                modeDirty = true;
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
            const Preview3DScene &scene = translator.scene();
            descriptorMap.clear();
            for (const FixtureDescriptor &d : scene.descriptors)
                descriptorMap.insert(d.fixtureId, d);
            interaction.setScene(scene, descriptorMap);
            rig.setRoom(scene.room);
            rig.setConfig(VrRigConfig::fromSettings(settings));
            panelsDirty = true;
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
            interaction.setConfig(VrInteractionConfig{ settings.gridSnap, settings.angleSnap,
                                                      0.25, settings.haptics });
            rig.setConfig(VrRigConfig::fromSettings(settings));
            panelsDirty = true;
            settingsDirty = false;
        }
        if (modeDirty || appliedMode != currentMode)
        {
            appliedMode = currentMode;
            modeDirty = false;
            interaction.setOperateMode(currentMode == 1);
            if (currentMode == 1)
            {
                interaction.setTool(VrTool::Select);
                radialVisible = false;
                settingsVisible = false;
                propertyMenuOpen = false;
                for (int hand = 0; hand < 2; ++hand)
                {
                    if (panelHeld[hand] && activePanel[hand] >= 0 &&
                        activePanel[hand] < hostUi.panels().size())
                        hostUi.panels().at(activePanel[hand])->pointerCancel();
                    panelHeld[hand] = false;
                    activePanel[hand] = -1;
                }
            }
            panelsDirty = true;
            panelsRenderDirty = true;
        }
        {
            QList<EditResultMessage> results;
            {
                QMutexLocker locker(&m_mutex);
                results.swap(m_editResults);
            }
            for (const EditResultMessage &result : results)
            {
                interaction.deliverEditResult(result);
                panelsDirty = true;
                if (settings.haptics && !result.accepted &&
                    (xr.input().controllers[0].aimValid || xr.input().controllers[1].aimValid))
                    xr.applyHaptics(settings.leftHanded ? 0 : 1, 0.12f, 0.7f);
            }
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
        {
            if (!ptEnabled)
            {
                ptAvailableEffective = false;
                ptExplanation = passthroughReasonExplanation(
                            ptReason.isEmpty() ? QStringLiteral("sessionStateChanged") : ptReason,
                            xc.runtimeName);
            }
            else
            {
                ptAvailableEffective = xc.passthroughAlphaBlend || xc.passthroughFbLayer;
            }
            panelsDirty = true;
            emit passthroughStateChanged(ptEnabled, ptReason);
        }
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
        frameTimer.restart();
        const XrInputSnapshot xi = xr.input();
        const double frameDt = qBound(0.0, frameDeltaTimer.elapsed() / 1000.0, 0.1);
        frameDeltaTimer.restart();
        const QVector3D headPhysical = xi.headValid ? xi.headPos : QVector3D(0, 0, 1.6f);
        const QQuaternion headPhysicalRot = xi.headValid ? xi.headRot : QQuaternion();
        for (int hand = 0; hand < 2; ++hand)
        {
            // A controller in the hand comes first. Without one the hand itself
            // takes over, the user does not have to switch anything.
            const XrHandState &seen = xi.hands[hand];
            VrHandPose pose;
            pose.valid = seen.valid && !seen.fromController && !xi.controllers[hand].tracked &&
                    seen.joints.size() == kXrHandJointCount;
            if (pose.valid)
            {
                for (int j = 0; j < kXrHandJointCount; ++j)
                {
                    pose.pos[j] = seen.joints.at(j).pos;
                    pose.radius[j] = seen.joints.at(j).radius;
                }
                pose.runtimeAimValid = seen.aimValid;
                pose.runtimeAimOrigin = seen.aimPos;
                pose.runtimeAimDirection = seen.aimRot.rotatedVector(QVector3D(0, 1, 0));
                pose.systemGesture = seen.systemGesture;
                pose.runtimeMenu = seen.menuGesture;
                handPose[hand] = pose;
            }
            if (xi.controllers[hand].tracked)
                handInput[hand].reset();
            else
                handInput[hand].update(pose, headPhysical, headPhysicalRot, frameDt);
            const bool was = handUsed[hand];
            handUsed[hand] = handInput[hand].state().tracked;
            if (was != handUsed[hand])
            {
                controllerAim[hand].reset();
                airStick[hand].end();
                poking[hand] = pokeDown[hand] = pokeArmed[hand] = false;
            }
        }
        int dominantHand = settings.leftHanded ? 0 : 1;
        int secondaryHand = 1 - dominantHand;
        if (!xi.controllers[dominantHand].aimValid && !handUsed[dominantHand] &&
            (xi.controllers[secondaryHand].aimValid || handUsed[secondaryHand]))
            qSwap(dominantHand, secondaryHand);
        const bool verticalModifier = !handUsed[0] && (xi.controllers[0].squeeze > 0.5f ||
                xi.controllers[0].secondary);
        auto setEdges = [&](int hand, VrControllerFrame &out) {
            out.triggerPressed = out.triggerDown && !prevTriggerDown[hand];
            out.triggerReleased = !out.triggerDown && prevTriggerDown[hand];
            out.gripPressed = out.gripDown && !prevGripDown[hand];
            out.gripReleased = !out.gripDown && prevGripDown[hand];
        };
        auto makeControllerFrame = [&](int hand, VrControllerFrame &out) {
            const XrControllerState &src = xi.controllers[hand];
            out = VrControllerFrame();
            out.valid = src.aimValid || src.poseValid;
            if (!out.valid)
                controllerAim[hand].reset();
            else
                // Pulling the trigger moves the controller a bit: hold the pointer
                // still just before the click.
                controllerAim[hand].update(src.aimPos, src.aimRot.rotatedVector(QVector3D(0, 1, 0)), frameDt,
                                           prevTriggerDown[hand] ? 0.0 : qBound(0.0, (double(src.trigger) - 0.12) * 3.0, 0.9));
            out.aimOrigin = rig.physicalToWorld(controllerAim[hand].origin());
            out.aimDirection = rig.rigRotation().rotatedVector(controllerAim[hand].direction()).normalized();
            out.gripValid = src.poseValid;
            out.gripPos = rig.physicalToWorld(src.posePos);
            out.gripRot = rig.physicalToWorld(src.poseRot);
            // closing and opening at different points: no flutter in between
            out.triggerDown = src.trigger > (prevTriggerDown[hand] ? 0.35f : 0.55f);
            out.gripDown = src.squeeze > (prevGripDown[hand] ? 0.35f : 0.55f) && !(verticalModifier && hand == 0);
            out.cancelPressed = src.secondary && !prevSecondaryDown[hand];
            out.menuPressed = src.menu && !prevMenuDown[hand];
            setEdges(hand, out);
        };
        auto makeHandFrame = [&](int hand, VrControllerFrame &out) {
            const VrHandState &src = handInput[hand].state();
            out = VrControllerFrame();
            out.valid = src.tracked && !src.palmToFace;
            out.aimOrigin = rig.physicalToWorld(src.aimOrigin);
            out.aimDirection = rig.rigRotation().rotatedVector(src.aimDirection).normalized();
            out.gripValid = src.tracked;
            out.gripPos = rig.physicalToWorld(src.palm);
            out.gripRot = rig.physicalToWorld(src.rotation);
            out.triggerDown = src.pinching;
            out.gripDown = src.grabbing;
            out.menuPressed = src.menuPressed;
            setEdges(hand, out);
        };

        if (fi.shouldRender && fi.eyes.size() >= 2)
        {
            const Preview3DScene &scene = translator.scene();
            const QVector3D originPos(
                        float(scene.room.centerX() + settings.originX),
                        float(scene.room.centerY() + settings.originY),
                        float(scene.room.minZ + settings.originZ));
            Q_UNUSED(originPos);
            // UI update (cheap change detection).
            const VrSelection currentSelection = interaction.preview().selected;
            if (currentSelection != lastPropertySelection)
            {
                lastPropertySelection = currentSelection;
                propertyMenuOpen = false;
                panelsDirty = true;
            }
            // Building a panel anew forgets what is pressed on it: wait for the release.
            const bool panelInUse = panelHeld[0] || panelHeld[1];
            if (!panelInUse && (panelsDirty || currentSelection != lastUiSelection ||
                scene.revision != lastUiSceneRevision || ((currentMode == 1) != lastUiOperate) ||
                scene.livePreview != lastUiLivePreview ||
                !qFuzzyCompare(scene.lighting.ambientLevel + 1.0, lastUiAmbient + 1.0) ||
                interaction.tool() != lastUiTool ||
                settingsVisible != lastUiSettingsOpen ||
                settings != lastUiSettings))
            {
                QMap<quint32, const FixturePlacement *> fixtureById;
                for (const FixturePlacement &p : scene.placements)
                {
                    auto it = fixtureById.find(p.key.fixtureId);
                    if (it == fixtureById.end())
                        fixtureById.insert(p.key.fixtureId, &p);
                    else if (p.key.headIndex == 0 && p.key.linkedIndex == 0)
                        it.value() = &p;
                }
                QList<quint32> fixtureIds;
                QStringList fixtureNames;
                QList<bool> fixturePlaced;
                for (auto it = fixtureById.constBegin(); it != fixtureById.constEnd(); ++it)
                {
                    const FixturePlacement *p = it.value();
                    fixtureIds << it.key();
                    fixtureNames << (p->name.isEmpty() ? QString::number(it.key()) : p->name);
                    fixturePlaced << p->placed;
                }
                hostUi.update(settings, currentMode == 1, scene.livePreview,
                              scene.lighting.ambientLevel, currentSelection, scene,
                              fixtureIds, fixtureNames, fixturePlaced,
                              ptAvailableEffective, ptExplanation,
                              interaction.tool(), settingsVisible);
                panelsDirty = false;
                panelsRenderDirty = true;
                lastUiSelection = currentSelection;
                lastUiSceneRevision = scene.revision;
                lastUiOperate = (currentMode == 1);
                lastUiLivePreview = scene.livePreview;
                lastUiAmbient = scene.lighting.ambientLevel;
                lastUiTool = interaction.tool();
                lastUiSettingsOpen = settingsVisible;
                lastUiSettings = settings;
            }

            // Smooth UI show/hide springs. Panels animate in/out instead of
            // popping, and keep drawing while fading out.
            const double uiDt = qBound(0.0, frameDt, 0.1);
            settingsShowAnim.setTarget(settingsVisible ? 1.0 : 0.0);
            radialShowAnim.setTarget(radialVisible ? 1.0 : 0.0);
            propertyShowAnim.setTarget((currentSelection.isValid() && propertyMenuOpen) ? 1.0 : 0.0);
            floatingShowAnim.setTarget((currentSelection.isValid() && !propertyMenuOpen) ? 1.0 : 0.0);
            modeSwitchShowAnim.setTarget(1.0);
            bottomBarShowAnim.setTarget(currentMode == 1 ? 0.0 : 1.0);
            settingsShowAnim.update(uiDt, 0.13);
            radialShowAnim.update(uiDt, 0.11);
            propertyShowAnim.update(uiDt, 0.12);
            floatingShowAnim.update(uiDt, 0.10);
            bottomBarShowAnim.update(uiDt, 0.12);
            modeSwitchShowAnim.update(uiDt, 0.14);

            // World head pose and panel transforms. The panels hang in front of the
            // user, but not at the head: they stay where they are while one looks
            // around on them and follow when one has turned away.
            const QVector3D headWorld = rig.physicalToWorld(headPhysical);
            panelAnchor.update(headPhysical, headPhysicalRot, frameDt);
            const QVector3D anchorWorld = rig.physicalToWorld(panelAnchor.position());
            const QQuaternion anchorRot = rig.physicalToWorld(panelAnchor.rotation());
            const QVector3D headForward = anchorRot.rotatedVector(QVector3D(0, 1, 0)).normalized();
            const QVector3D headRight = anchorRot.rotatedVector(QVector3D(1, 0, 0)).normalized();
            const QVector3D headUp = anchorRot.rotatedVector(QVector3D(0, 0, 1)).normalized();

            struct PanelEye
            {
                QVector3D pos, right, up, forward;
                double tanL = -1.0, tanR = 1.0, tanUp = 1.0, tanDown = -1.0;
            };
            QList<PanelEye> panelEyes;
            QVector3D centerRaySum;
            QVector3D eyeUpSum;
            for (const XrEyeView &ev : fi.eyes)
            {
                PanelEye pe;
                // the eyes as they would stand at the anchor: the size of a panel
                // does not depend on where one looks right now
                const QQuaternion toHead = headPhysicalRot.conjugated();
                pe.pos = anchorWorld + anchorRot.rotatedVector(toHead.rotatedVector(ev.position - headPhysical));
                const QQuaternion er = (anchorRot * toHead * ev.orientation).normalized();
                pe.right = er.rotatedVector(QVector3D(1, 0, 0)).normalized();
                pe.up = er.rotatedVector(QVector3D(0, 0, 1)).normalized();
                pe.forward = er.rotatedVector(QVector3D(0, 1, 0)).normalized();
                double l, r, u, d;
                if (ev.asymmetricFov)
                {
                    l = ev.angleLeft; r = ev.angleRight;
                    u = ev.angleUp; d = ev.angleDown;
                }
                else
                {
                    const double halfV = qBound(0.05, ev.fovY * 0.5, 1.4);
                    const double halfH = qAtan(qTan(halfV) *
                                               double(qMax(1, ev.width)) /
                                               double(qMax(1, ev.height)));
                    l = -halfH; r = halfH; u = halfV; d = -halfV;
                }
                pe.tanL = qTan(qBound(-1.45, l, 1.45));
                pe.tanR = qTan(qBound(-1.45, r, 1.45));
                pe.tanUp = qTan(qBound(-1.45, u, 1.45));
                pe.tanDown = qTan(qBound(-1.45, d, 1.45));
                if (pe.tanR <= pe.tanL + 1e-4 || pe.tanUp <= pe.tanDown + 1e-4)
                {
                    pe.tanL = -1.0; pe.tanR = 1.0;
                    pe.tanUp = 1.0; pe.tanDown = -1.0;
                }
                panelEyes << pe;
                const QVector3D centerDir = (pe.forward +
                        pe.right * float((pe.tanL + pe.tanR) * 0.5) +
                        pe.up * float((pe.tanUp + pe.tanDown) * 0.5)).normalized();
                centerRaySum += centerDir;
                eyeUpSum += pe.up;
            }
            if (eyeUpSum.lengthSquared() < 1e-4f)
                eyeUpSum = headUp;
            const QVector3D viewForward = centerRaySum.lengthSquared() > 1e-5f
                    ? centerRaySum.normalized() : headForward;
            QVector3D headUpForView = eyeUpSum.lengthSquared() > 1e-5f
                    ? eyeUpSum.normalized() : headUp;
            QVector3D viewRight = QVector3D::crossProduct(viewForward, headUpForView).normalized();
            if (viewRight.lengthSquared() < 1e-5f)
                viewRight = headRight;
            QVector3D viewUp = QVector3D::crossProduct(viewRight, viewForward).normalized();
            // every panel looks at the user and stands upright
            auto facingRotation = [&](const QVector3D &center) {
                const QVector3D away = (center - anchorWorld).normalized();
                QVector3D right = QVector3D::crossProduct(away, headUp);
                right = right.lengthSquared() > 1e-4f ? right.normalized() : viewRight;
                return QQuaternion::fromAxes(right, QVector3D::crossProduct(right, away), -away);
            };
            // Bare hands can touch the panels, for that they have to be in reach.
            panelReach = vrDamp(panelReach, handUsed[0] || handUsed[1] ? 0.72 : 1.0, 4.0, uiDt);
            const double panelScale = settings.panelScale;
            const double panelDist = qMax(0.9, settings.panelDistance);
            auto fitsAllEyes = [&](const VrPanelTransform &transform, double marginNdc) {
                const double hw = transform.widthMeters * 0.5;
                const double hh = transform.heightMeters * 0.5;
                const QVector3D corners[4] = {
                    QVector3D(-float(hw), float(hh), 0), QVector3D(float(hw), float(hh), 0),
                    QVector3D(float(hw), -float(hh), 0), QVector3D(-float(hw), -float(hh), 0)
                };
                for (const PanelEye &eye : panelEyes)
                {
                    for (const QVector3D &c : corners)
                    {
                        const QVector3D world = transform.center +
                                transform.rotation.rotatedVector(c);
                        const QVector3D delta = world - eye.pos;
                        const double x = QVector3D::dotProduct(delta, eye.right);
                        const double y = QVector3D::dotProduct(delta, eye.up);
                        const double z = QVector3D::dotProduct(delta, eye.forward);
                        if (z <= 0.05)
                            return false;
                        const double tx = x / z;
                        const double ty = y / z;
                        const double ndcX = (2.0 * tx - (eye.tanR + eye.tanL)) /
                                (eye.tanR - eye.tanL);
                        const double ndcY = (2.0 * ty - (eye.tanUp + eye.tanDown)) /
                                (eye.tanUp - eye.tanDown);
                        if (qAbs(ndcX) > marginNdc || qAbs(ndcY) > marginNdc)
                            return false;
                    }
                }
                return true;
            };
            auto panelTransformFor = [&](const VrPanel &panel, double distance,
                                         double widthMeters, double rightFactor,
                                         double upFactor, double marginNdc) {
                const double dist = qMax(0.4, distance * panelReach);
                const double aspect = double(qMax(1, panel.height())) /
                        double(qMax(1, panel.width()));
                const double desiredWidth = widthMeters * panelScale * panelReach;
                double width = qMax(0.12, desiredWidth);
                double height = width * aspect;
                VrPanelTransform t;
                for (int iter = 0; iter < 16; ++iter)
                {
                    t.widthMeters = qMax(0.05, width);
                    t.heightMeters = qMax(0.05, height);
                    t.center = anchorWorld + viewForward * float(dist) +
                            viewRight * float(rightFactor * dist) +
                            viewUp * float(upFactor * dist);
                    t.rotation = facingRotation(t.center);
                    if (panelEyes.isEmpty() || fitsAllEyes(t, marginNdc))
                        break;
                    width *= 0.86;
                    height = width * aspect;
                    if (width < 0.12)
                        break;
                }
                return t;
            };
            VrPanelTransform baseWrist = panelTransformFor(hostUi.wristPanel(),
                                               qMax(0.75, panelDist * 0.82),
                                               0.78, 0.0, 0.06, 0.86);
            VrPanelTransform baseProperty = panelTransformFor(hostUi.propertyPanel(),
                                                  qMax(0.75, panelDist * 0.85),
                                                  0.82, 0.0, 0.02, 0.86);
            VrPanelTransform baseRadial = panelTransformFor(hostUi.radialPanel(),
                                                qMax(0.45, panelDist - 0.04),
                                                0.80, 0.0, 0.16, 0.86);
            VrPanelTransform baseBottomBar = panelTransformFor(hostUi.bottomBar(),
                                                    qMax(0.75, panelDist * 0.8),
                                                    0.78, 0.0, -0.34, 0.86);
            VrPanelTransform baseModeSwitch = panelTransformFor(hostUi.modeSwitchPanel(),
                                                     qMax(0.75, panelDist * 0.85),
                                                     0.46, 0.52, 0.50, 0.82);
            if (currentSelection.isValid())
            {
                QVector3D menuCenter, menuHalf;
                QQuaternion menuOri;
                interaction.selectionOutline(currentSelection, menuCenter, menuHalf, menuOri);
                const double aspect = double(qMax(1, hostUi.floatingSettingsPanel().height())) /
                        double(qMax(1, hostUi.floatingSettingsPanel().width()));
                const double width = 0.20 * panelScale;
                floatingBaseTransform.widthMeters = width;
                floatingBaseTransform.heightMeters = qMax(0.05, width * aspect);
                floatingBaseTransform.center = menuCenter +
                        QVector3D(0.0f, 0.0f, menuHalf.z() + 0.22f);
                floatingBaseTransform.rotation = facingRotation(floatingBaseTransform.center);
            }

            auto smoothPanelSize = [&](int slot, VrPanelTransform &t) {
                if (t.widthMeters <= 0.001 || t.heightMeters <= 0.001)
                    return;
                if (!panelSizeInit[slot])
                {
                    panelSizeW[slot] = t.widthMeters;
                    panelSizeH[slot] = t.heightMeters;
                    panelSizeInit[slot] = true;
                }
                else
                {
                    const double rate = 22.0;
                    panelSizeW[slot] = vrDamp(panelSizeW[slot], t.widthMeters, rate, uiDt);
                    panelSizeH[slot] = vrDamp(panelSizeH[slot], t.heightMeters, rate, uiDt);
                }
                t.widthMeters = panelSizeW[slot];
                t.heightMeters = panelSizeH[slot];
            };
            smoothPanelSize(0, baseWrist);
            smoothPanelSize(1, baseRadial);
            smoothPanelSize(2, baseProperty);
            smoothPanelSize(3, baseBottomBar);
            smoothPanelSize(4, baseModeSwitch);
            smoothPanelSize(5, floatingBaseTransform);

            auto applyShowMotion = [&](const VrPanelTransform &base,
                                       const VrSmoothValue &anim,
                                       double slideY, double scaleFrom) {
                VrPanelTransform out = base;
                const double eased = vrEaseOutCubic(qBound(0.0, anim.value, 1.0));
                const double scale = scaleFrom + (1.0 - scaleFrom) * eased;
                out.widthMeters *= scale;
                out.heightMeters *= scale;
                out.center += out.rotation.rotatedVector(
                            QVector3D(0.0f, float(-slideY * (1.0 - eased)), 0.0f));
                return out;
            };
            wristTransform = applyShowMotion(baseWrist, settingsShowAnim, 0.16, 0.88);
            radialTransform = applyShowMotion(baseRadial, radialShowAnim, 0.10, 0.72);
            propertyTransform = applyShowMotion(baseProperty, propertyShowAnim, 0.14, 0.88);
            bottomBarTransform = applyShowMotion(baseBottomBar, bottomBarShowAnim, 0.08, 0.94);
            modeSwitchTransform = applyShowMotion(baseModeSwitch, modeSwitchShowAnim, 0.05, 0.94);
            floatingTransform = applyShowMotion(floatingBaseTransform, floatingShowAnim, 0.05, 0.62);

            // Raw controller UI interaction and aim rays.
            bool triggerPressed[2] = { false, false };
            bool triggerReleased[2] = { false, false };
            VrControllerFrame controllerFrames[2];
            for (int hand = 0; hand < 2; ++hand)
            {
                if (handUsed[hand])
                    makeHandFrame(hand, controllerFrames[hand]);
                else
                    makeControllerFrame(hand, controllerFrames[hand]);
            }
            bool uiConsumed[2] = { false, false };
            struct VisiblePanel { int index; VrPanel *panel; const VrPanelTransform *transform; };
            QList<VisiblePanel> visiblePanels;
            if (currentMode != 1)
                visiblePanels << VisiblePanel{ 3, &hostUi.bottomBar(), &bottomBarTransform };
            visiblePanels << VisiblePanel{ 4, &hostUi.modeSwitchPanel(), &modeSwitchTransform };
            if (settingsVisible)
                visiblePanels << VisiblePanel{ 0, &hostUi.wristPanel(), &wristTransform };
            if (currentSelection.isValid() && propertyMenuOpen)
                visiblePanels << VisiblePanel{ 2, &hostUi.propertyPanel(), &propertyTransform };
            if (currentSelection.isValid() && !propertyMenuOpen)
                visiblePanels << VisiblePanel{ 5, &hostUi.floatingSettingsPanel(), &floatingTransform };
            if (radialVisible)
                visiblePanels << VisiblePanel{ 1, &hostUi.radialPanel(), &radialTransform };

            // A finger that touches a panel presses it like a real one.
            for (int hand = 0; hand < 2; ++hand)
            {
                poking[hand] = false;
                VrControllerFrame &cf = controllerFrames[hand];
                if (!handUsed[hand] || !cf.valid)
                {
                    pokeDown[hand] = pokeArmed[hand] = false;
                    continue;
                }
                const QVector3D tip = rig.physicalToWorld(handInput[hand].state().fingertip);
                for (const VisiblePanel &vp : visiblePanels)
                {
                    const QVector3D at = vp.transform->rotation.conjugated().rotatedVector(tip - vp.transform->center);
                    if (qAbs(double(at.x())) > vp.transform->widthMeters * 0.5 + 0.015 ||
                        qAbs(double(at.y())) > vp.transform->heightMeters * 0.5 + 0.015 ||
                        at.z() > 0.075f || at.z() < -0.07f)
                        continue;
                    poking[hand] = true;
                    if (at.z() > 0.012f)
                        pokeArmed[hand] = true;     // it comes from the front
                    pokeDown[hand] = pokeArmed[hand] && at.z() < (pokeDown[hand] ? 0.014f : 0.003f);
                    const QVector3D normal = vp.transform->rotation.rotatedVector(QVector3D(0, 0, 1));
                    cf.aimOrigin = tip + normal * 0.12f;
                    cf.aimDirection = -normal;
                    cf.triggerDown = pokeDown[hand];
                    cf.gripDown = false;
                    setEdges(hand, cf);
                    break;
                }
                if (!poking[hand])
                    pokeDown[hand] = pokeArmed[hand] = false;
            }

            struct ControllerRayInfo
            {
                bool panel = false;
                bool hasEnd = false;
                QVector3D end;
                bool hit = false;
                bool clickable = false;
            };
            ControllerRayInfo rayInfo[2];
            for (int hand = 0; hand < 2; ++hand)
            {
                const VrControllerFrame &cf = controllerFrames[hand];
                if (!cf.valid)
                    continue;
                const QVector3D origin = cf.aimOrigin;
                const QVector3D dir = cf.aimDirection.normalized();
                const bool portTool = (interaction.tool() == VrTool::Link ||
                                       interaction.tool() == VrTool::CreateTruss);
                const double maxRay = portTool ? 12.0 : 5.0;
                double bestT = maxRay;
                bool hit = false;
                bool clickable = false;
                bool onPanel = false;
                for (const VisiblePanel &vp : visiblePanels)
                {
                    double u = 0.0, v = 0.0, dist = 0.0;
                    if (!intersectVrPanel(*vp.transform, origin, dir, u, v, dist))
                        continue;
                    if (dist <= 0.02 || dist >= bestT)
                        continue;
                    bestT = dist;
                    hit = onPanel = true;
                    int index = vp.panel->hitTest(u, v);
                    clickable = false;
                    if (index >= 0 && index < vp.panel->widgets().size())
                        clickable = vp.panel->widgets().at(index).enabled;
                }
                CollisionHit sceneHit;
                if (translator.raycastScene(origin, dir, sceneHit, bestT) &&
                    sceneHit.hit && sceneHit.t < bestT)
                {
                    bestT = sceneHit.t;
                    hit = true;
                    onPanel = false;
                    const VrTool tool = interaction.tool();
                    if (tool == VrTool::Select)
                        clickable = (sceneHit.object.type == CollisionObjectType::Truss ||
                                     sceneHit.object.type == CollisionObjectType::Fixture);
                    else
                        clickable = true;
                }
                {
                    const Preview3DScene &rayScene = translator.scene();
                    const QVector3D rayDir = dir.normalized();
                    for (const ScreenDesc &screen : rayScene.screens)
                    {
                        if (!screen.placed || screen.width <= 0.0 || screen.height <= 0.0)
                            continue;
                        const QQuaternion rot = screen.rotation();
                        const QVector3D normal = rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
                        const double denom = QVector3D::dotProduct(rayDir, normal);
                        if (qAbs(denom) < 1e-6)
                            continue;
                        const double t = QVector3D::dotProduct(screen.pos - origin, normal) / denom;
                        if (t <= 0.01 || t >= bestT)
                            continue;
                        const QVector3D hitPoint = origin + rayDir * float(t);
                        const QVector3D local = rot.conjugated().rotatedVector(hitPoint - screen.pos);
                        if (qAbs(double(local.x())) > screen.width * 0.5 ||
                            qAbs(double(local.z())) > screen.height * 0.5)
                            continue;
                        bestT = t;
                        hit = true;
                        onPanel = false;
                        clickable = (interaction.tool() == VrTool::Select ||
                                     interaction.tool() == VrTool::Screen);
                    }
                }
                if (interaction.tool() == VrTool::Molleton)
                {
                    int side = -1;
                    double wallT = 0.0;
                    if (translator.raycastMolleton(origin, dir, side, wallT) &&
                        wallT < bestT)
                    {
                        bestT = wallT;
                        hit = true;
                        clickable = true;
                    }
                }
                if (portTool)
                {
                    const Preview3DScene &portScene = translator.scene();
                    const double radius = (interaction.tool() == VrTool::Link)
                            ? 0.17 : 0.12;
                    const QVector3D u = dir.normalized();
                    for (const TrussPiece &truss : portScene.trusses)
                    {
                        if (!truss.visible)
                            continue;
                        const QList<TrussPortData> ports = trussLocalPorts(
                                    truss.type, truss.length, truss.width, truss.height);
                        const TrussXformData xf{ truss.rot, truss.pos };
                        for (const TrussPortData &port : ports)
                        {
                            const QVector3D world = xf.apply(port.localPos);
                            const QVector3D oc = origin - world;
                            const double b = QVector3D::dotProduct(oc, u);
                            const double c = QVector3D::dotProduct(oc, oc) -
                                    radius * radius;
                            const double disc = b * b - c;
                            if (disc < 0.0)
                                continue;
                            double tHit = -b - qSqrt(disc);
                            if (tHit < 0.0)
                                tHit = -b + qSqrt(disc);
                            if (tHit >= 0.0 && tHit < bestT)
                            {
                                bestT = tHit;
                                hit = true;
                                clickable = true;
                            }
                        }
                    }
                }
                rayInfo[hand].panel = onPanel;
                rayInfo[hand].hasEnd = true;
                rayInfo[hand].end = origin + dir * float(bestT);
                rayInfo[hand].hit = hit;
                rayInfo[hand].clickable = clickable;
            }

            // Moving with bare hands: a pinch of the free hand into empty air pulls
            // one through the scene, a fist of the pointing hand turns the view.
            for (int hand = 0; hand < 2; ++hand)
            {
                VrControllerFrame &cf = controllerFrames[hand];
                const VrHandState &hs = handInput[hand].state();
                const bool moves = hand == secondaryHand;
                const bool closed = moves ? hs.pinching : hs.grabbing;
                if (!handUsed[hand] || !hs.tracked || !closed)
                    airStick[hand].end();
                else if (!airStick[hand].isActive() && (moves ? cf.triggerPressed : cf.gripPressed) &&
                         !poking[hand] && !panelHeld[hand] && !rayInfo[hand].panel)
                {
                    const bool free = moves
                            ? !(interaction.tool() == VrTool::Select && currentMode != 1 && rayInfo[hand].clickable)
                            : (!currentSelection.isValid() || currentMode == 1);
                    if (free && !interaction.preview().dragging)
                        airStick[hand].begin(hs.palm);
                }
                if (airStick[hand].isActive())
                {
                    airStick[hand].update(hs.palm, headPhysicalRot);
                    // this hand steers now, it does not click
                    cf.triggerDown = cf.gripDown = false;
                    cf.triggerPressed = cf.triggerReleased = cf.gripPressed = cf.gripReleased = false;
                }
                triggerPressed[hand] = cf.triggerPressed;
                triggerReleased[hand] = cf.triggerReleased;
            }

            auto handleUiCommand = [&](const VrUiCommand &cmd) {
                const Preview3DScene &s = translator.scene();
                switch (cmd.type)
                {
                case VrUiCommandType::LivePreviewToggled:
                    emit uiEvent(QStringLiteral("livePreview"),
                                 QVariantMap{{"enabled", cmd.boolValue}});
                    panelsDirty = true;
                    break;
                case VrUiCommandType::AmbientChanged:
                    emit uiEvent(QStringLiteral("ambient"),
                                 QVariantMap{{"value", cmd.value / 100.0}});
                    break;
                case VrUiCommandType::PassthroughChanged:
                {
                    VrSettings updated = settings;
                    updated.passthroughBlend = cmd.value / 100.0;
                    {
                        QMutexLocker locker(&m_mutex);
                        m_settings.passthroughBlend = updated.passthroughBlend;
                        settings.passthroughBlend = updated.passthroughBlend;
                    }
                    passthroughDragged = -1.0;
                    passthroughOwnUntil = uiClock.nsecsElapsed() / 1e9 + 1.5;
                    emit uiEvent(QStringLiteral("passthrough"),
                                 QVariantMap{{"value", updated.passthroughBlend}});
                    panelsDirty = true;
                    break;
                }
                case VrUiCommandType::Undo:
                    interaction.requestUndo();
                    break;
                case VrUiCommandType::Redo:
                    interaction.requestRedo();
                    break;
                case VrUiCommandType::Recenter:
                    rig.recenter();
                    emit uiEvent(QStringLiteral("recenter"), QVariantMap());
                    break;
                case VrUiCommandType::DeleteSelection:
                    interaction.requestDeleteSelection();
                    break;
                case VrUiCommandType::SettingsToggled:
                    settingsVisible = !settingsVisible;
                    if (settingsVisible)
                        panelAnchor.recenter();
                    panelsDirty = true;
                    break;
                case VrUiCommandType::PropertiesToggled:
                    propertyMenuOpen = cmd.boolValue ? true : !propertyMenuOpen;
                    if (propertyMenuOpen)
                        panelAnchor.recenter();
                    panelsDirty = true;
                    panelsRenderDirty = true;
                    break;
                case VrUiCommandType::PropertiesClosed:
                    propertyMenuOpen = false;
                    panelsDirty = true;
                    panelsRenderDirty = true;
                    break;
                case VrUiCommandType::ScreensEnabledChanged:
                    interaction.requestSetScreensEnabled(cmd.boolValue);
                    panelsDirty = true;
                    break;
                case VrUiCommandType::ScreenSelected:
                {
                    const int screenId = hostUi.screenIdAt(cmd.intValue);
                    if (screenId != 0)
                    {
                        VrSelection screenSel;
                        screenSel.type = VrObjectType::Screen;
                        screenSel.id = screenId;
                        if (interaction.select(screenSel))
                        {
                            interaction.setTool(VrTool::Select);
                            radialVisible = false;
                            panelsDirty = true;
                        }
                    }
                    break;
                }
                case VrUiCommandType::ScreenAddRequested:
                    interaction.setTool(VrTool::Screen);
                    radialVisible = false;
                    panelsDirty = true;
                    break;
                case VrUiCommandType::ModeSelected:
                    emit uiEvent(QStringLiteral("mode"),
                                 QVariantMap{{"operate", cmd.boolValue}});
                    break;
                case VrUiCommandType::ToolSelected:
                {
                    VrTool tool = VrTool(qBound(int(VrTool::Select), cmd.intValue,
                                                int(VrTool::Screen)));
                    if (tool == VrTool::PlaceFixture)
                    {
                        const int idx = hostUi.radialPanel().widget("fixture_list") != nullptr
                                ? hostUi.radialPanel().widget("fixture_list")->selected : 0;
                        const quint32 fid = hostUi.fixtureIdAt(idx);
                        if (fid != 0 && hostUi.fixtureIsPlaced(idx))
                        {
                            VrSelection fixtureSel;
                            fixtureSel.type = VrObjectType::Fixture;
                            fixtureSel.id = int(fid);
                            interaction.select(fixtureSel);
                            interaction.setTool(VrTool::Select);
                            radialVisible = false;
                            panelsDirty = true;
                            break;
                        }
                        interaction.setPlaceFixtureId(fid);
                    }
                    if (tool == VrTool::CreateTruss)
                    {
                        const int t = hostUi.radialPanel().widget("truss_type") != nullptr
                                ? hostUi.radialPanel().widget("truss_type")->selected : 0;
                        const int p = hostUi.radialPanel().widget("truss_profile") != nullptr
                                ? hostUi.radialPanel().widget("truss_profile")->selected : 0;
                        hostUi.setTrussParam("type", t, 0.0);
                        hostUi.setTrussParam("profile", p, 0.0);
                        interaction.setCreateTrussParams(hostUi.currentTrussPrototype());
                    }
                    interaction.setTool(tool);
                    radialVisible = false;
                    panelsDirty = true;
                    break;
                }
                case VrUiCommandType::TrussParamsChanged:
                    if (cmd.widgetId == "truss_type")
                        hostUi.setTrussParam("type", cmd.intValue, 0.0);
                    else if (cmd.widgetId == "truss_profile")
                        hostUi.setTrussParam("profile", cmd.intValue, 0.0);
                    else if (cmd.widgetId == "truss_length")
                        hostUi.setTrussParam("length", 0, cmd.value);
                    interaction.setCreateTrussParams(hostUi.currentTrussPrototype());
                    panelsDirty = true;
                    break;
                case VrUiCommandType::FixtureSelected:
                    interaction.setPlaceFixtureId(
                                hostUi.fixtureIsPlaced(cmd.intValue)
                                ? 0 : hostUi.fixtureIdAt(cmd.intValue));
                    panelsDirty = true;
                    break;
                case VrUiCommandType::TrussPlaceOnFloor:
                    if (interaction.preview().selected.isValid())
                        interaction.requestPlaceOnFloor(interaction.preview().selected.id);
                    break;
                case VrUiCommandType::TrussUnlink:
                    if (interaction.preview().selected.isValid())
                        interaction.requestUnlinkTruss(interaction.preview().selected.id,
                                                       interaction.preview().selected.subPart);
                    break;
                case VrUiCommandType::TrussPropertyChanged:
                {
                    const VrSelection sel = interaction.preview().selected;
                    const TrussPiece *t = nullptr;
                    for (const TrussPiece &candidate : s.trusses)
                        if (candidate.id == sel.id) { t = &candidate; break; }
                    if (t == nullptr)
                        break;
                    if (cmd.widgetId == "prop_x" || cmd.widgetId == "prop_y" || cmd.widgetId == "prop_z")
                    {
                        QVector3D pos = t->pos;
                        if (cmd.widgetId == "prop_x") pos.setX(float(cmd.value));
                        else if (cmd.widgetId == "prop_y") pos.setY(float(cmd.value));
                        else pos.setZ(float(cmd.value));
                        interaction.requestMoveTruss(t->id, pos);
                    }
                    else if (cmd.widgetId == "prop_yaw")
                    {
                        interaction.requestRotateTruss(t->id, cmd.value);
                    }
                    else
                    {
                        QVariantMap props;
                        if (cmd.widgetId == "prop_type") props["type"] = cmd.intValue;
                        else if (cmd.widgetId == "prop_profile") props["profile"] = cmd.intValue;
                        else if (cmd.widgetId == "prop_length") props["length"] = cmd.value;
                        else if (cmd.widgetId == "prop_width") props["width"] = cmd.value;
                        else if (cmd.widgetId == "prop_height") props["height"] = cmd.value;
                        else if (cmd.widgetId == "prop_bay_length") props["bayLength"] = cmd.value;
                        else if (cmd.widgetId == "prop_visible") props["visible"] = cmd.boolValue;
                        else if (cmd.widgetId == "prop_color")
                            props["color"] = QColor::fromRgba(quint32(cmd.value));
                        if (!props.isEmpty())
                            interaction.requestSetTrussProperties(t->id, props);
                    }
                    break;
                }
                case VrUiCommandType::FixturePropertyChanged:
                {
                    const VrSelection sel = interaction.preview().selected;
                    if (sel.type != VrObjectType::Fixture)
                        break;
                    const int linked = (sel.subPart >> 16) & 0xffff;
                    const int headIndex = sel.subPart & 0xffff;
                    FixturePlacementKey key{ quint32(sel.id), headIndex, linked };
                    const FixturePlacement *p = nullptr;
                    for (const FixturePlacement &candidate : s.placements)
                        if (candidate.key == key) { p = &candidate; break; }
                    if (p == nullptr)
                        break;
                    QVariantMap props;
                    if (cmd.widgetId == "prop_x" || cmd.widgetId == "prop_y" || cmd.widgetId == "prop_z")
                    {
                        QVector3D pos = p->pos;
                        if (cmd.widgetId == "prop_x") pos.setX(float(cmd.value));
                        else if (cmd.widgetId == "prop_y") pos.setY(float(cmd.value));
                        else pos.setZ(float(cmd.value));
                        props["pos"] = pos;
                    }
                    else if (cmd.widgetId == "prop_yaw") props["yaw"] = cmd.value;
                    else if (cmd.widgetId == "prop_pitch") props["pitch"] = cmd.value;
                    else if (cmd.widgetId == "prop_visible") props["visible"] = cmd.boolValue;
                    else if (cmd.widgetId == "prop_color")
                        props["gelColor"] = QColor::fromRgba(quint32(cmd.value));
                    if (!props.isEmpty())
                        interaction.requestSetFixtureProperties(key, props);
                    break;
                }
                case VrUiCommandType::ScreenPropertyChanged:
                {
                    const VrSelection sel = interaction.preview().selected;
                    if (sel.type != VrObjectType::Screen)
                        break;
                    const ScreenDesc *screen = nullptr;
                    for (const ScreenDesc &candidate : s.screens)
                        if (candidate.id == sel.id) { screen = &candidate; break; }
                    if (screen == nullptr)
                        break;
                    QVariantMap props;
                    if (cmd.widgetId == "prop_x" || cmd.widgetId == "prop_y" ||
                        cmd.widgetId == "prop_z")
                    {
                        QVector3D pos = screen->pos;
                        if (cmd.widgetId == "prop_x") pos.setX(float(cmd.value));
                        else if (cmd.widgetId == "prop_y") pos.setY(float(cmd.value));
                        else pos.setZ(float(cmd.value));
                        props["pos"] = pos;
                    }
                    else if (cmd.widgetId == "prop_yaw") props["yaw"] = cmd.value;
                    else if (cmd.widgetId == "prop_pitch") props["pitch"] = cmd.value;
                    else if (cmd.widgetId == "prop_width") props["width"] = cmd.value;
                    else if (cmd.widgetId == "prop_height") props["height"] = cmd.value;
                    else if (cmd.widgetId == "prop_type") props["type"] = cmd.intValue;
                    else if (cmd.widgetId == "prop_role") props["role"] = cmd.intValue;
                    else if (cmd.widgetId == "prop_enabled" || cmd.widgetId == "prop_visible")
                        props["enabled"] = cmd.boolValue;
                    else if (cmd.widgetId == "prop_distance") props["maxDistance"] = cmd.value;
                    else if (cmd.widgetId == "prop_latency") props["latencyMs"] = cmd.value;
                    else if (cmd.widgetId == "prop_output") props["maxOutput"] = cmd.value / 100.0;
                    if (!props.isEmpty())
                        interaction.requestSetScreenProperties(screen->id, props);
                    break;
                }
                case VrUiCommandType::EnvironmentOffsetChanged:
                case VrUiCommandType::EnvironmentYawChanged:
                case VrUiCommandType::EnvironmentRecenter:
                {
                    EnvironmentDesc env = translator.scene().environment;
                    if (cmd.type == VrUiCommandType::EnvironmentOffsetChanged)
                    {
                        if (cmd.widgetId == "env_offset_x") env.offset.setX(float(cmd.value));
                        else if (cmd.widgetId == "env_offset_y") env.offset.setY(float(cmd.value));
                        else if (cmd.widgetId == "env_offset_z") env.offset.setZ(float(cmd.value));
                    }
                    else if (cmd.type == VrUiCommandType::EnvironmentYawChanged)
                        env.yaw = cmd.value;
                    else
                    {
                        env.offset = QVector3D();
                        env.yaw = 0.0;
                    }
                    interaction.requestSetEnvironment(env);
                    panelsDirty = true;
                    break;
                }
                case VrUiCommandType::EnvironmentAlignTool:
                    interaction.setTool(VrTool::AlignEnvironment);
                    radialVisible = false;
                    panelsDirty = true;
                    break;
                case VrUiCommandType::QualityTierChanged:
                {
                    VrSettings updated = settings;
                    updated.qualityTier = cmd.intValue == 1 ? QStringLiteral("rt-hw") :
                            (cmd.intValue == 2 ? QStringLiteral("rt-reduced") :
                             (cmd.intValue == 3 ? QStringLiteral("raster") :
                                                  QStringLiteral("auto")));
                    updated.normalize();
                    applyTier(updated.qualityTier);
                    {
                        QMutexLocker locker(&m_mutex);
                        m_settings = updated;
                        settings = updated;
                    }
                    emit uiEvent(QStringLiteral("settings"),
                                 QVariantMap{{"qualityTier", updated.qualityTier}});
                    panelsDirty = true;
                    panelsRenderDirty = true;
                    break;
                }
                case VrUiCommandType::FpsTargetChanged:
                {
                    const int target = cmd.intValue == 0 ? 30 :
                                       (cmd.intValue == 1 ? 60 :
                                        (cmd.intValue == 2 ? 90 :
                                         (cmd.intValue == 3 ? 120 : 0)));
                    VrSettings updated = settings;
                    updated.fpsTarget = target;
                    updated.normalize();
                    {
                        QMutexLocker locker(&m_mutex);
                        m_settings = updated;
                        settings = updated;
                    }
                    emit uiEvent(QStringLiteral("settings"),
                                 QVariantMap{{"fpsTarget", updated.fpsTarget}});
                    panelsDirty = true;
                    panelsRenderDirty = true;
                    break;
                }
                case VrUiCommandType::SettingsTabChanged:
                    // VrPanel already switched and animates its own tab content;
                    // rebuilding now would cut the transition short.
                    panelRenderDirty[0] = true;
                    panelsRenderDirty = true;
                    break;
                case VrUiCommandType::LeftHandedToggled:
                case VrUiCommandType::ComfortToggled:
                case VrUiCommandType::SnapChanged:
                case VrUiCommandType::HapticsToggled:
                case VrUiCommandType::BeamsToggled:
                case VrUiCommandType::FreeLookToggled:
                {
                    VrSettings updated = settings;
                    QVariantMap data;
                    if (cmd.widgetId == "free_look")
                    {
                        updated.freeLook = cmd.boolValue;
                        data["freeLook"] = updated.freeLook;
                    }
                    else if (cmd.widgetId == "left_handed")
                    {
                        updated.leftHanded = cmd.boolValue;
                        data["leftHanded"] = updated.leftHanded;
                    }
                    else if (cmd.widgetId == "vignette")
                    {
                        updated.comfortVignette = cmd.boolValue;
                        data["comfortVignette"] = updated.comfortVignette;
                    }
                    else if (cmd.widgetId == "seated")
                    {
                        updated.seatedMode = cmd.boolValue;
                        data["seatedMode"] = updated.seatedMode;
                    }
                    else if (cmd.widgetId == "haptics")
                    {
                        updated.haptics = cmd.boolValue;
                        data["haptics"] = updated.haptics;
                    }
                    else if (cmd.widgetId == "show_beams")
                    {
                        updated.showBeams = cmd.boolValue;
                        data["showBeams"] = updated.showBeams;
                    }
                    else if (cmd.widgetId == "snap_grid")
                    {
                        updated.gridSnap = cmd.intValue == 0 ? 0.1 : (cmd.intValue == 1 ? 0.25 : 0.5);
                        data["gridSnap"] = updated.gridSnap;
                    }
                    else if (cmd.widgetId == "snap_angle")
                    {
                        updated.angleSnap = cmd.intValue == 0 ? 5 : (cmd.intValue == 1 ? 15 : 45);
                        data["angleSnap"] = updated.angleSnap;
                    }
                    updated.normalize();
                    interaction.setConfig(VrInteractionConfig{ updated.gridSnap, updated.angleSnap,
                                                              0.25, updated.haptics });
                    rig.setConfig(VrRigConfig::fromSettings(updated));
                    {
                        QMutexLocker locker(&m_mutex);
                        m_settings = updated;
                        settings = updated;
                    }
                    emit uiEvent(QStringLiteral("settings"), data);
                    panelsDirty = true;
                    break;
                }
                default:
                    break;
                }
                panelsRenderDirty = true;
            };
            for (int hand = 0; hand < 2; ++hand)
            {
                const bool anyPanels = !visiblePanels.isEmpty();
                if (hand == secondaryHand && !controllerFrames[secondaryHand].valid)
                    continue;
                VrControllerFrame &cf = controllerFrames[hand];
                if (panelHeld[hand])
                {
                    uiConsumed[hand] = true;
                    if (activePanel[hand] >= 0 && activePanel[hand] < hostUi.panels().size())
                    {
                        VrPanel *panel = hostUi.panels().at(activePanel[hand]);
                        double u = 0.0, v = 0.0, dist = 0.0;
                        const VrPanelTransform *pt = &wristTransform;
                        if (activePanel[hand] == 1) pt = &radialTransform;
                        else if (activePanel[hand] == 2) pt = &propertyTransform;
                        else if (activePanel[hand] == 3) pt = &bottomBarTransform;
                        else if (activePanel[hand] == 4) pt = &modeSwitchTransform;
                        else if (activePanel[hand] == 5) pt = &floatingTransform;
                        const bool hitActive = intersectVrPanel(*pt, cf.aimOrigin, cf.aimDirection,
                                                                u, v, dist);
                        if (hitActive)
                        {
                            panel->pointerMove(u, v);
                            // One sees the real room while one still moves the slider.
                            const VrWidget *held = panel->widget(panel->pressedId());
                            if (held != nullptr && held->type == VrWidgetType::Slider)
                            {
                                VrUiEvent moved;
                                moved.changed = true;
                                moved.widgetId = held->id;
                                moved.type = held->type;
                                moved.value = held->value;
                                VrUiCommand command;
                                if (hostUi.processEvent(moved, command) &&
                                    command.type == VrUiCommandType::PassthroughChanged)
                                    passthroughDragged = command.value / 100.0;
                            }
                        }
                        else if (panel->hoveredId() != QString() || panel->pressedId() != QString())
                        {
                            panel->pointerMove(-1.0, -1.0);
                        }
                        if (activePanel[hand] >= 0 && activePanel[hand] < 6)
                            panelRenderDirty[activePanel[hand]] = true;
                        if (triggerReleased[hand] || !cf.triggerDown)
                        {
                            if (intersectVrPanel(*pt, cf.aimOrigin, cf.aimDirection, u, v, dist))
                            {
                                VrUiEvent uiEvent;
                                if (panel->pointerRelease(u, v, uiEvent))
                                {
                                    VrUiCommand command;
                                    if (hostUi.processEvent(uiEvent, command))
                                        handleUiCommand(command);
                                    if (settings.haptics)
                                        xr.applyHaptics(hand, 0.03f, 0.35f);
                                }
                            }
                            else
                            {
                                panel->pointerCancel();
                            }
                            panelHeld[hand] = false;
                            activePanel[hand] = -1;
                            hoveredPanel[hand] = -1;
                        }
                    }
                    else
                    {
                        panelHeld[hand] = false;
                        activePanel[hand] = -1;
                    }
                }
                else if (anyPanels && cf.valid)
                {
                    double bestDist = 1e9, bestU = 0.0, bestV = 0.0;
                    int bestIndex = -1;
                    int bestSlot = -1;
                    for (const VisiblePanel &vp : visiblePanels)
                    {
                        double u = 0.0, v = 0.0, dist = 0.0;
                        if (intersectVrPanel(*vp.transform, cf.aimOrigin, cf.aimDirection,
                                             u, v, dist) && dist < bestDist)
                        {
                            bestDist = dist; bestU = u; bestV = v;
                            bestIndex = vp.index;
                            bestSlot = hostUi.panels().indexOf(vp.panel);
                        }
                    }
                    if (bestIndex >= 0 && triggerPressed[hand])
                    {
                        VrPanel *panel = hostUi.panels().at(bestSlot);
                        if (hoveredPanel[hand] >= 0 && hoveredPanel[hand] < hostUi.panels().size())
                            hostUi.panels().at(hoveredPanel[hand])->pointerMove(-1.0, -1.0);
                        hoveredPanel[hand] = -1;
                        panel->pointerMove(bestU, bestV);
                        const bool pressed = panel->pointerPress(bestU, bestV);
                        panelHeld[hand] = true;
                        activePanel[hand] = bestIndex;
                        uiConsumed[hand] = true;
                        if (bestSlot >= 0 && bestSlot < 6)
                            panelRenderDirty[bestSlot] = true;
                        else
                            panelsRenderDirty = true;
                        if (settings.haptics && pressed)
                            xr.applyHaptics(hand, 0.008f, 0.15f);
                    }
                    else if (bestSlot >= 0)
                    {
                        VrPanel *panel = hostUi.panels().at(bestSlot);
                        Q_UNUSED(panel);
                    }
                }
                if (!panelHeld[hand] && cf.valid)
                {
                    // Highlight hovered panel widgets and clear the previous
                    // panel when the ray leaves it. Track the hovered widget per
                    // hand so a second controller, or a panel rebuild, cannot
                    // make the same widget look like a fresh hover every frame.
                    int hitSlot = -1;
                    bool blockedByOther = false;
                    const int otherHand = 1 - hand;
                    for (const VisiblePanel &vp : visiblePanels)
                    {
                        double u = 0.0, v = 0.0, dist = 0.0;
                        if (intersectVrPanel(*vp.transform, cf.aimOrigin, cf.aimDirection,
                                             u, v, dist))
                        {
                            hitSlot = hostUi.panels().indexOf(vp.panel);
                            // Do not fight the other controller for a panel it
                            // is holding or hovering with a nearer ray.
                            if (panelHeld[otherHand] &&
                                activePanel[otherHand] == vp.index)
                            {
                                blockedByOther = true;
                                break;
                            }
                            if (hoveredPanel[otherHand] == hitSlot &&
                                !panelHeld[otherHand] &&
                                controllerFrames[otherHand].valid)
                            {
                                double ou = 0.0, ov = 0.0, odist = 0.0;
                                if (intersectVrPanel(*vp.transform,
                                                     controllerFrames[otherHand].aimOrigin,
                                                     controllerFrames[otherHand].aimDirection,
                                                     ou, ov, odist) &&
                                    odist < dist)
                                {
                                    blockedByOther = true;
                                    break;
                                }
                            }
                            if (hoveredPanel[hand] >= 0 && hoveredPanel[hand] != hitSlot &&
                                hoveredPanel[hand] < hostUi.panels().size())
                            {
                                hostUi.panels().at(hoveredPanel[hand])->pointerMove(-1.0, -1.0);
                                if (hoveredPanel[hand] < 6)
                                    panelRenderDirty[hoveredPanel[hand]] = true;
                            }
                            if (hoveredPanel[hand] != hitSlot)
                                lastHoverWidget[hand].clear();
                            hoveredPanel[hand] = hitSlot;
                            const int oldHover = vp.panel->hoveredIndex();
                            const int hitIndex = vp.panel->hitTest(u, v);
                            QString hitId;
                            if (hitIndex >= 0 && hitIndex < vp.panel->widgets().size())
                                hitId = vp.panel->widgets().at(hitIndex).id;
                            vp.panel->pointerMove(u, v);
                            if (vp.panel->hoveredIndex() != oldHover)
                            {
                                if (hitSlot >= 0 && hitSlot < 6)
                                    panelRenderDirty[hitSlot] = true;
                                else
                                    panelsRenderDirty = true;
                            }
                            if (hitId != lastHoverWidget[hand])
                            {
                                lastHoverWidget[hand] = hitId;
                                if (!hitId.isEmpty() && settings.haptics &&
                                    !triggerPressed[hand] && !triggerReleased[hand])
                                    xr.applyHaptics(hand, 0.008f, 0.15f);
                            }
                            break;
                        }
                    }
                    if (blockedByOther)
                    {
                        // Another hand owns this panel; leave its hover state
                        // alone, but release any stale panel of our own.
                        if (hoveredPanel[hand] >= 0 && hoveredPanel[hand] != hitSlot)
                        {
                            const int oldSlot = hoveredPanel[hand];
                            if (oldSlot < hostUi.panels().size())
                                hostUi.panels().at(oldSlot)->pointerMove(-1.0, -1.0);
                            if (oldSlot < 6)
                                panelRenderDirty[oldSlot] = true;
                            hoveredPanel[hand] = -1;
                            lastHoverWidget[hand].clear();
                        }
                    }
                    else if (hitSlot < 0 && hoveredPanel[hand] >= 0)
                    {
                        const int oldSlot = hoveredPanel[hand];
                        if (oldSlot < hostUi.panels().size())
                            hostUi.panels().at(oldSlot)->pointerMove(-1.0, -1.0);
                        if (oldSlot < 6)
                            panelRenderDirty[oldSlot] = true;
                        hoveredPanel[hand] = -1;
                        lastHoverWidget[hand].clear();
                    }
                }
                else if (!panelHeld[hand] && hoveredPanel[hand] >= 0)
                {
                    const int oldSlot = hoveredPanel[hand];
                    if (oldSlot < hostUi.panels().size())
                        hostUi.panels().at(oldSlot)->pointerMove(-1.0, -1.0);
                    if (oldSlot < 6)
                        panelRenderDirty[oldSlot] = true;
                    hoveredPanel[hand] = -1;
                    lastHoverWidget[hand].clear();
                }
            }
            // Interaction input from the dominant controller (unless UI consumed it).
            VrInputFrame inputFrame;
            inputFrame.trackingValid = xi.headValid &&
                    (controllerFrames[dominantHand].valid || controllerFrames[dominantHand].gripValid);
            inputFrame.dominant = controllerFrames[dominantHand];
            inputFrame.secondary = controllerFrames[secondaryHand];
            inputFrame.uiRayConsumed = uiConsumed[dominantHand] || uiConsumed[secondaryHand];
            inputFrame.timeSeconds = fi.predictedTimeSeconds;
            interaction.processInput(inputFrame);
            if (controllerFrames[secondaryHand].menuPressed ||
                controllerFrames[dominantHand].menuPressed)
            {
                radialVisible = !radialVisible;
                if (radialVisible)
                    panelAnchor.recenter();
                panelsDirty = true;
            }
            // Locomotion: thumbsticks, or the pull of a closed hand.
            QVector2D sticks[2] = { xi.controllers[0].thumbstick, xi.controllers[1].thumbstick };
            for (int hand = 0; hand < 2; ++hand)
                if (airStick[hand].isActive())
                {
                    const bool moves = hand == secondaryHand;
                    const int slot = moves == settings.leftHanded ? 1 : 0;
                    sticks[slot] = moves ? airStick[hand].stick() : QVector2D(airStick[hand].stick().x(), 0.0f);
                }
            const QVector3D look = headPhysicalRot.rotatedVector(QVector3D(0, 1, 0));
            const double lookYaw = qRadiansToDegrees(qAtan2(-double(look.x()), double(look.y())));
            rig.update(sticks[0], sticks[1], frameDt, false, headPhysical, xi.headValid,
                       verticalModifier, lookYaw, airStick[secondaryHand].lift());
            // Drain committed requests and selection sync.
            EditRequestMessage request;
            while (interaction.takeRequest(request))
                emit editRequested(request);
            if (!(interaction.preview().selected == lastEmittedSelection))
            {
                lastEmittedSelection = interaction.preview().selected;
                emit selectionChanged(int(lastEmittedSelection.type), lastEmittedSelection.id,
                                      lastEmittedSelection.subPart);
                propertyMenuOpen = false;
                panelsDirty = true;
            }
            if (!interaction.preview().notice.isEmpty() &&
                interaction.preview().notice != noticeForHaptics)
            {
                noticeForHaptics = interaction.preview().notice;
                if (settings.haptics && (interaction.preview().notice.contains("rejected") ||
                                         interaction.preview().notice.contains("timed out")))
                    xr.applyHaptics(dominantHand, 0.12f, 0.6f);
                panelsDirty = true;
            }
            // Advance smooth panel animations and re-render only textures that
            // changed or are currently animating.
            VrPanel *uiPanels[6] = {
                &hostUi.wristPanel(), &hostUi.radialPanel(), &hostUi.propertyPanel(),
                &hostUi.bottomBar(), &hostUi.modeSwitchPanel(), &hostUi.floatingSettingsPanel()
            };
            QImage *uiImages[6] = {
                &wristImage, &radialImage, &propertyImage,
                &bottomBarImage, &modeSwitchImage, &floatingImage
            };
            for (int i = 0; i < 6; ++i)
            {
                const bool animating = uiPanels[i]->advanceAnimations(frameDt);
                if (panelsRenderDirty || panelRenderDirty[i] || animating)
                {
                    *uiImages[i] = uiPanels[i]->render(0.80);
                    panelRenderDirty[i] = false;
                }
            }
            panelsRenderDirty = false;
            const VrInteractionPreview preview = interaction.preview();
            QVector3D selCenter, selHalf;
            QQuaternion selOrientation;
            if (preview.selected.isValid())
                interaction.selectionOutline(preview.selected, selCenter, selHalf,
                                             selOrientation);
            const double uiTime = uiClock.nsecsElapsed() / 1e9;
            if (preview.notice != lastNoticeText)
            {
                lastNoticeText = preview.notice;
                if (!preview.notice.isEmpty())
                {
                    displayedNotice = preview.notice;
                    noticeShownError = preview.noticeIsError;
                    noticeShownAt = uiTime;
                    noticeAnim.snap(0.0);
                    noticeImage = renderVrNotice(displayedNotice, noticeShownError);
                }
            }
            if (preview.notice.isEmpty())
            {
                noticeAnim.setTarget(0.0);
            }
            else if (!noticeShownError && uiTime - noticeShownAt > 4.5)
            {
                noticeAnim.setTarget(0.0);
            }
            else
            {
                noticeAnim.setTarget(1.0);
            }
            noticeAnim.update(frameDt, 0.10);
            for (int hand = 0; hand < 2; ++hand)
            {
                const XrControllerState &src = xi.controllers[hand];
                smoothedTrigger[hand] = float(vrDamp(smoothedTrigger[hand],
                                                     double(src.trigger), 26.0, frameDt));
                smoothedSqueeze[hand] = float(vrDamp(smoothedSqueeze[hand],
                                                     double(src.squeeze), 26.0, frameDt));
                smoothedStick[hand].setX(float(vrDamp(smoothedStick[hand].x(),
                                                      double(src.thumbstick.x()), 26.0, frameDt)));
                smoothedStick[hand].setY(float(vrDamp(smoothedStick[hand].y(),
                                                      double(src.thumbstick.y()), 26.0, frameDt)));
            }
            // Update previous input edges.
            for (int hand = 0; hand < 2; ++hand)
            {
                prevTriggerDown[hand] = controllerFrames[hand].triggerDown;
                prevGripDown[hand] = controllerFrames[hand].gripDown;
                prevSecondaryDown[hand] = xi.controllers[hand].secondary;
                prevMenuDown[hand] = xi.controllers[hand].menu;
            }

            passthroughAnim.setTarget(double(effectivePassthroughBlend(
                        float(passthroughDragged >= 0.0 ? passthroughDragged : settings.passthroughBlend),
                        ptAvailableEffective)));
            passthroughAnim.update(frameDt, 0.09);
            const double timeSeconds = fi.predictedTimeSeconds;
            QVector3D eyeWorldPos[2], eyeForward[2], eyeUp[2];
            Preview3DSceneFrame eyeFrames[2];
            const float effectiveBlend = float(passthroughAnim.value);
            for (int eye = 0; eye < 2; ++eye)
            {
                const XrEyeView &ev = fi.eyes.at(eye);
                const QQuaternion worldRot = rig.physicalToWorld(ev.orientation);
                eyeWorldPos[eye] = rig.physicalToWorld(ev.position);
                eyeForward[eye] = worldRot.rotatedVector(QVector3D(0, 1, 0)).normalized();
                eyeUp[eye] = worldRot.rotatedVector(QVector3D(0, 0, 1)).normalized();
                if (eye == 0)
                {
                    eyeFrames[0] = translator.buildFrame(
                                eyeWorldPos[0], eyeWorldPos[0] + eyeForward[0] * 10.0f,
                                eyeUp[0], ev.fovY, QSize(ev.width, ev.height),
                                1.0, settings, timeSeconds);
                }
                else
                {
                    // Reuse the view-independent scene build for the second eye.
                    eyeFrames[1] = eyeFrames[0];
                    translator.setFrameView(eyeFrames[1], eyeWorldPos[1],
                                            eyeWorldPos[1] + eyeForward[1] * 10.0f,
                                            eyeUp[1], ev.fovY,
                                            QSize(ev.width, ev.height), 1.0,
                                            settings.renderScale);
                }
                Preview3DSceneFrame &frame = eyeFrames[eye];
                frame.asymmetricFov = ev.asymmetricFov;
                frame.fovLeft = ev.angleLeft;
                frame.fovRight = ev.angleRight;
                frame.fovUp = ev.angleUp;
                frame.fovDown = ev.angleDown;
                if (preview.hasEnvironmentPreview)
                    frame.environment = preview.environmentPreview;
                frame.environmentOpacity = 1.0 - double(effectiveBlend);
                frame.transparentBackground = effectiveBlend > 0.001f;
                frame.vignette = rig.state().vignette;
            }
            // What lies on top of the scene is built once, both eyes see the same.
            overlay.eye = headWorld;
            overlay.floorZ = rig.floorHeightAt(double(headWorld.x()), double(headWorld.y()));
            overlay.passthrough = double(effectiveBlend);
            overlay.timeSeconds = uiTime;
            overlay.panels.clear();
            auto addPanel = [&](int id, const QImage &image, const VrPanelTransform &transform, double shown) {
                if (!image.isNull() && shown > 0.001)
                    overlay.panels << VrOverlayPanel{ id, image, transform, vrEaseOutCubic(qBound(0.0, shown, 1.0)) };
            };
            addPanel(3, bottomBarImage, bottomBarTransform, bottomBarShowAnim.value);
            addPanel(4, modeSwitchImage, modeSwitchTransform, modeSwitchShowAnim.value);
            addPanel(0, wristImage, wristTransform, settingsShowAnim.value);
            addPanel(2, propertyImage, propertyTransform, propertyShowAnim.value);
            addPanel(5, floatingImage, floatingTransform, floatingShowAnim.value);
            addPanel(1, radialImage, radialTransform, radialShowAnim.value);
            if (!noticeImage.isNull() && noticeAnim.value > 0.002)
            {
                VrPanelTransform t;
                const float dist = float(qMax(0.5, panelDist * 0.62));
                const double shown = vrEaseOutCubic(qBound(0.0, noticeAnim.value, 1.0));
                t.center = anchorWorld + viewForward * dist + viewUp * (dist * float(-0.20 - 0.03 * (1.0 - shown)));
                t.rotation = facingRotation(t.center);
                t.widthMeters = noticeImage.width() * kVrNoticeMetersPerPixel * 0.6 * double(dist);
                t.heightMeters = noticeImage.height() * kVrNoticeMetersPerPixel * 0.6 * double(dist);
                addPanel(6, noticeImage, t, noticeAnim.value);
            }
            for (int hand = 0; hand < 2; ++hand)
            {
                const VrControllerFrame &cf = controllerFrames[hand];
                VrOverlayHand &oh = overlay.hands[hand];
                VrOverlayController &oc = overlay.controllers[hand];
                oh = VrOverlayHand();
                oc = VrOverlayController();
                const VrHandState &hs = handInput[hand].state();
                if (handUsed[hand])
                {
                    oh.valid = handPose[hand].valid;
                    for (int j = 0; j < kXrHandJointCount; ++j)
                    {
                        oh.joints[j] = rig.physicalToWorld(handPose[hand].pos[j]);
                        oh.radius[j] = handPose[hand].radius[j];
                    }
                    oh.pinch = hs.pinch;
                    oh.grab = hs.grab;
                    oh.palm = rig.physicalToWorld(hs.palm + hs.palmNormal * 0.045f);
                    oh.palmMenu = hs.palmToFace && hand == 0;
                    oh.airStick = airStick[hand].isActive();
                    oh.airCenter = rig.physicalToWorld(airStick[hand].center());
                    oh.airHand = rig.physicalToWorld(hs.palm);
                }
                else
                {
                    const XrControllerState &src = xi.controllers[hand];
                    oc.valid = src.poseValid || src.aimValid;
                    oc.pos = rig.physicalToWorld(src.posePos);
                    oc.rot = rig.physicalToWorld(src.poseRot);
                    oc.trigger = smoothedTrigger[hand];
                    oc.squeeze = smoothedSqueeze[hand];
                    oc.thumbstick = smoothedStick[hand];
                    oc.primary = src.primary;
                    oc.secondary = src.secondary;
                    oc.menu = src.menu;
                }
                VrOverlayPointer &op = overlay.pointers[hand];
                op = VrOverlayPointer();
                op.visible = cf.valid && !airStick[hand].isActive() && !(handUsed[hand] && hs.grabbing);
                op.origin = cf.aimOrigin;
                op.direction = cf.aimDirection;
                op.hasEnd = rayInfo[hand].hasEnd;
                op.end = rayInfo[hand].end;
                op.hit = rayInfo[hand].hit;
                op.clickable = rayInfo[hand].clickable;
                op.pressed = handUsed[hand] ? double(hs.pinch) : double(smoothedTrigger[hand]);
                if (poking[hand])
                {
                    // only the dot under the finger
                    op.origin = op.end + (op.origin - op.end).normalized() * 0.02f;
                    op.pressed = pokeDown[hand] ? 1.0 : 0.3;
                }
            }
            overlay.preview = preview;
            overlay.hasSelectionBounds = preview.selected.isValid();
            overlay.selectionCenter = selCenter;
            overlay.selectionHalfExtents = selHalf;
            overlay.selectionOrientation = selOrientation;
            overlay.molletons.clear();
            for (const Preview3DMolletonSurfaceSnapshot &surface : eyeFrames[0].molletonSurfaces)
            {
                VrOverlayMolleton wall;
                wall.center = surface.center;
                wall.tangent = surface.tangent;
                wall.normal = surface.normal;
                wall.width = surface.width;
                wall.height = surface.height;
                wall.enabled = surface.enabled;
                wall.hovered = (preview.hoverMolleton == int(surface.side));
                overlay.molletons << wall;
            }
            overlay.screens.clear();
            for (const ScreenDesc &screen : translator.scene().screens)
            {
                if (!screen.placed || screen.width <= 0.0 || screen.height <= 0.0)
                    continue;
                VrOverlayScreen os;
                const QQuaternion rot = screen.rotation();
                for (int i = 0; i < 4; ++i)
                    os.corners[i] = screen.pos + rot.rotatedVector(
                                QVector3D(float((i == 0 || i == 3 ? 0.5 : -0.5) * screen.width), 0.012f,
                                          float((i < 2 ? 0.5 : -0.5) * screen.height)));
                os.enabled = screen.enabled;
                os.selected = (preview.selected.type == VrObjectType::Screen && preview.selected.id == screen.id);
                os.hovered = (preview.hover.type == VrObjectType::Screen && preview.hover.id == screen.id);
                overlay.screens << os;
            }
            buildVrOverlay(overlay, uiLayer);

            QString renderError;
            bool rendered = false;
            if (directRenderSupported)
            {
                XrFrameTarget eyeTargets[2];
                if (!xr.acquireFrameTargets(eyeTargets[0], eyeTargets[1], &errorCode, &errorMessage))
                {
                    emit failed(errorCode.isEmpty() ? QStringLiteral("swapchainFailed") : errorCode,
                                errorMessage);
                    renderer.shutdown();
                    xr.shutdown();
                    return;
                }
                Preview3DRenderTarget targets[2];
                for (int eye = 0; eye < 2; ++eye)
                {
                    targets[eye].image = eyeTargets[eye].image;
                    targets[eye].width = eyeTargets[eye].width;
                    targets[eye].height = eyeTargets[eye].height;
                    targets[eye].format = eyeTargets[eye].format;
                }
                rendered = renderer.renderDirectStereo(eyeFrames[0], eyeFrames[1], uiLayer,
                                                       targets[0], targets[1], &renderError);
            }
            else
                rendered = renderer.render(eyeFrames[0], leftImage, &renderError, &uiLayer) &&
                        renderer.render(eyeFrames[1], rightImage, &renderError, &uiLayer);
            if (!rendered)
            {
                emit failed(QStringLiteral("vulkanRenderFailed"), renderError);
                renderer.shutdown();
                xr.shutdown();
                return;
            }
            lastFrameMs = frameTimer.elapsed();
            lastGpuMs = renderer.lastGpuTimeMs();
        }
        ++frameNumber;
        const float shownBlend = float(passthroughAnim.value);
        const bool frameOk = directRenderSupported
                ? xr.endFrameRendered(fi, shownBlend, &errorCode, &errorMessage)
                : xr.endFrame(fi, leftImage, rightImage, shownBlend, &errorCode, &errorMessage);
        if (!frameOk)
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
