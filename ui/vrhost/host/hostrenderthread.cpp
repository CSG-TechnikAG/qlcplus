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
#include "interaction/vrorigin.h"
#include "interaction/vrinteraction.h"
#include "scene/trussgeometry.h"
#include "vrpassthrough.h"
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
    int currentMode = 0;
    {
        QMutexLocker locker(&m_mutex);
        settings = m_settings;
        currentMode = m_mode;
    }
    applyTier(settings.qualityTier);
    xr.setPassthroughBlend(settings.passthroughBlend);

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
    bool radialVisible = false;
    bool settingsVisible = false;
    bool panelsDirty = true;
    bool panelsRenderDirty = true;
    bool prevTriggerDown[2] = { false, false };
    bool prevGripDown[2] = { false, false };
    bool prevSecondaryDown[2] = { false, false };
    bool prevMenuDown[2] = { false, false };
    bool panelHeld[2] = { false, false };
    int activePanel[2] = { -1, -1 };
    QString lastPanelHover[2];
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
            xr.setPassthroughBlend(effectivePassthroughBlend(
                                       float(settings.passthroughBlend), ptAvailableEffective));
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
        QImage leftImage, rightImage;
        frameTimer.restart();
        const XrInputSnapshot xi = xr.input();
        const double frameDt = qBound(0.0, frameDeltaTimer.elapsed() / 1000.0, 0.1);
        frameDeltaTimer.restart();
        int dominantHand = settings.leftHanded ? 0 : 1;
        int secondaryHand = 1 - dominantHand;
        if (!xi.controllers[dominantHand].aimValid &&
            xi.controllers[secondaryHand].aimValid)
            qSwap(dominantHand, secondaryHand);
        const bool verticalModifier = xi.controllers[0].squeeze > 0.5f ||
                xi.controllers[0].secondary;
        auto makeControllerFrame = [&](int hand, VrControllerFrame &out,
                                       bool &triggerPressedOut, bool &triggerReleasedOut,
                                       bool &gripPressedOut, bool &gripReleasedOut) {
            const XrControllerState &src = xi.controllers[hand];
            out = VrControllerFrame();
            out.valid = src.aimValid || src.poseValid;
            const QQuaternion aimRot = rig.physicalToWorld(src.aimRot);
            out.aimOrigin = rig.physicalToWorld(src.aimPos);
            out.aimDirection = aimRot.rotatedVector(QVector3D(0, 1, 0)).normalized();
            out.gripValid = src.poseValid;
            out.gripPos = rig.physicalToWorld(src.posePos);
            out.gripRot = rig.physicalToWorld(src.poseRot);
            const bool trigDown = src.trigger > 0.5f;
            const bool gripDown = src.squeeze > 0.5f;
            out.triggerDown = trigDown;
            const bool grabGrip = gripDown && !(verticalModifier && hand == 0);
            out.gripDown = grabGrip;
            triggerPressedOut = trigDown && !prevTriggerDown[hand];
            triggerReleasedOut = !trigDown && prevTriggerDown[hand];
            gripPressedOut = grabGrip && !prevGripDown[hand];
            gripReleasedOut = prevGripDown[hand] && !gripDown;
            out.triggerPressed = triggerPressedOut;
            out.triggerReleased = triggerReleasedOut;
            out.gripPressed = gripPressedOut;
            out.gripReleased = gripReleasedOut;
            out.cancelPressed = src.secondary && !prevSecondaryDown[hand];
            out.menuPressed = src.menu && !prevMenuDown[hand];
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
            if (panelsDirty || currentSelection != lastUiSelection ||
                scene.revision != lastUiSceneRevision || ((currentMode == 1) != lastUiOperate) ||
                scene.livePreview != lastUiLivePreview ||
                !qFuzzyCompare(scene.lighting.ambientLevel + 1.0, lastUiAmbient + 1.0) ||
                interaction.tool() != lastUiTool ||
                settingsVisible != lastUiSettingsOpen ||
                settings != lastUiSettings)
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

            // World head pose and panel transforms. Panels are centered on
            // the true optical center of the combined eye frusta (not the
            // raw pose forward, which may be asymmetric) and verified against
            // every eye frustum corner so menus remain fully visible.
            const QVector3D headLocal = xi.headValid ? xi.headPos : QVector3D(0, 0, 1.6f);
            const QQuaternion headLocalRot = xi.headValid ? xi.headRot : QQuaternion();
            QVector3D headWorld = rig.physicalToWorld(headLocal);
            const QQuaternion headWorldRot = rig.physicalToWorld(headLocalRot);
            const QVector3D headForward = headWorldRot.rotatedVector(QVector3D(0, 1, 0)).normalized();
            const QVector3D headRight = headWorldRot.rotatedVector(QVector3D(1, 0, 0)).normalized();
            const QVector3D headUp = headWorldRot.rotatedVector(QVector3D(0, 0, 1)).normalized();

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
                pe.pos = rig.physicalToWorld(ev.position);
                const QQuaternion er = rig.physicalToWorld(ev.orientation);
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
            if (!panelEyes.isEmpty())
            {
                // Anchor around the eye midpoint when head pose is unavailable.
                if (!xi.headValid)
                {
                    QVector3D mid;
                    for (const PanelEye &e : panelEyes)
                        mid += e.pos;
                    headWorld = mid / float(panelEyes.size());
                }
                if (eyeUpSum.lengthSquared() < 1e-4f)
                    eyeUpSum = headUp;
            }
            const QVector3D viewForward = centerRaySum.lengthSquared() > 1e-5f
                    ? centerRaySum.normalized() : headForward;
            QVector3D headUpForView = eyeUpSum.lengthSquared() > 1e-5f
                    ? eyeUpSum.normalized() : headUp;
            QVector3D viewRight = QVector3D::crossProduct(viewForward, headUpForView).normalized();
            if (viewRight.lengthSquared() < 1e-5f)
                viewRight = headRight;
            QVector3D viewUp = QVector3D::crossProduct(viewRight, viewForward).normalized();
            const QQuaternion panelRot = QQuaternion::fromAxes(viewRight, viewUp, -viewForward);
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
                const double dist = qMax(0.4, distance);
                const double aspect = double(qMax(1, panel.height())) /
                        double(qMax(1, panel.width()));
                const double desiredWidth = widthMeters * panelScale;
                double width = qMax(0.12, desiredWidth);
                double height = width * aspect;
                VrPanelTransform t;
                t.rotation = panelRot;
                for (int iter = 0; iter < 16; ++iter)
                {
                    t.widthMeters = qMax(0.05, width);
                    t.heightMeters = qMax(0.05, height);
                    t.center = headWorld + viewForward * float(dist) +
                            viewRight * float(rightFactor * dist) +
                            viewUp * float(upFactor * dist);
                    if (panelEyes.isEmpty() || fitsAllEyes(t, marginNdc))
                        break;
                    width *= 0.86;
                    height = width * aspect;
                    if (width < 0.12)
                        break;
                }
                return t;
            };
            wristTransform = panelTransformFor(hostUi.wristPanel(),
                                               qMax(0.75, panelDist * 0.82),
                                               0.78, 0.0, 0.06, 0.86);
            propertyTransform = panelTransformFor(hostUi.propertyPanel(), panelDist,
                                                  0.52, 0.40, 0.16, 0.82);
            radialTransform = panelTransformFor(hostUi.radialPanel(),
                                                qMax(0.45, panelDist - 0.04),
                                                0.52, 0.0, 0.26, 0.86);
            bottomBarTransform = panelTransformFor(hostUi.bottomBar(),
                                                    qMax(0.75, panelDist * 0.8),
                                                    0.78, 0.0, -0.34, 0.86);
            modeSwitchTransform = panelTransformFor(hostUi.modeSwitchPanel(),
                                                     qMax(0.75, panelDist * 0.85),
                                                     0.46, 0.52, 0.50, 0.82);

            // Raw controller UI interaction and aim rays.
            bool triggerPressed[2] = { false, false };
            bool triggerReleased[2] = { false, false };
            bool gripPressed[2] = { false, false };
            bool gripReleased[2] = { false, false };
            VrControllerFrame controllerFrames[2];
            for (int hand = 0; hand < 2; ++hand)
            {
                makeControllerFrame(hand, controllerFrames[hand], triggerPressed[hand],
                                    triggerReleased[hand], gripPressed[hand], gripReleased[hand]);
            }
            bool uiConsumed[2] = { false, false };
            struct VisiblePanel { int index; VrPanel *panel; const VrPanelTransform *transform; };
            QList<VisiblePanel> visiblePanels;
            if (currentMode != 1)
                visiblePanels << VisiblePanel{ 3, &hostUi.bottomBar(), &bottomBarTransform };
            visiblePanels << VisiblePanel{ 4, &hostUi.modeSwitchPanel(), &modeSwitchTransform };
            if (settingsVisible)
                visiblePanels << VisiblePanel{ 0, &hostUi.wristPanel(), &wristTransform };
            if (interaction.preview().selected.isValid())
                visiblePanels << VisiblePanel{ 2, &hostUi.propertyPanel(), &propertyTransform };
            if (radialVisible)
                visiblePanels << VisiblePanel{ 1, &hostUi.radialPanel(), &radialTransform };

            struct ControllerRayInfo
            {
                bool hasEnd = false;
                QVector3D end;
                bool hit = false;
                bool clickable = false;
            };
            ControllerRayInfo rayInfo[2];
            for (int hand = 0; hand < 2; ++hand)
            {
                const XrControllerState &src = xi.controllers[hand];
                if (!src.aimValid)
                    continue;
                const QVector3D origin = rig.physicalToWorld(src.aimPos);
                const QVector3D dir = rig.physicalToWorld(src.aimRot)
                        .rotatedVector(QVector3D(0, 1, 0)).normalized();
                const bool portTool = (interaction.tool() == VrTool::Link ||
                                       interaction.tool() == VrTool::CreateTruss);
                const double maxRay = portTool ? 12.0 : 5.0;
                double bestT = maxRay;
                bool hit = false;
                bool clickable = false;
                for (const VisiblePanel &vp : visiblePanels)
                {
                    double u = 0.0, v = 0.0, dist = 0.0;
                    if (!intersectVrPanel(*vp.transform, origin, dir, u, v, dist))
                        continue;
                    if (dist <= 0.02 || dist >= bestT)
                        continue;
                    bestT = dist;
                    hit = true;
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
                    const VrTool tool = interaction.tool();
                    if (tool == VrTool::Select)
                        clickable = (sceneHit.object.type == CollisionObjectType::Truss ||
                                     sceneHit.object.type == CollisionObjectType::Fixture);
                    else
                        clickable = true;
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
                rayInfo[hand].hasEnd = true;
                rayInfo[hand].end = origin + dir * float(bestT);
                rayInfo[hand].hit = hit;
                rayInfo[hand].clickable = clickable;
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
                    xr.setPassthroughBlend(updated.passthroughBlend);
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
                    panelsDirty = true;
                    break;
                case VrUiCommandType::ModeSelected:
                    emit uiEvent(QStringLiteral("mode"),
                                 QVariantMap{{"operate", cmd.boolValue}});
                    break;
                case VrUiCommandType::ToolSelected:
                {
                    VrTool tool = VrTool(qBound(int(VrTool::Select), cmd.intValue,
                                                int(VrTool::Molleton)));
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
                        if (cmd.widgetId == "prop_length") props["length"] = cmd.value;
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
                    if (!props.isEmpty())
                        interaction.requestSetFixtureProperties(key, props);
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
                if (hand == secondaryHand && !xi.controllers[secondaryHand].aimValid)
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
                        if (intersectVrPanel(*pt, cf.aimOrigin, cf.aimDirection, u, v, dist))
                            panel->pointerMove(u, v);
                        if (triggerReleased[hand] || xi.controllers[hand].trigger <= 0.5f)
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
                        panel->pointerPress(bestU, bestV);
                        panelHeld[hand] = true;
                        activePanel[hand] = bestIndex;
                        uiConsumed[hand] = true;
                        panelsRenderDirty = true;
                    }
                    else if (bestSlot >= 0)
                    {
                        VrPanel *panel = hostUi.panels().at(bestSlot);
                        Q_UNUSED(panel);
                    }
                }
                if (!panelHeld[hand] && cf.valid)
                {
                    // Highlight hovered panel widgets.
                    for (const VisiblePanel &vp : visiblePanels)
                    {
                        double u = 0.0, v = 0.0, dist = 0.0;
                        if (intersectVrPanel(*vp.transform, cf.aimOrigin, cf.aimDirection, u, v, dist))
                        {
                            const QString before = vp.panel->hoveredId();
                            vp.panel->pointerMove(u, v);
                            if (vp.panel->hoveredId() != before)
                                panelsRenderDirty = true;
                            if (triggerPressed[hand])
                            {
                                vp.panel->pointerPress(u, v);
                                panelHeld[hand] = true;
                                activePanel[hand] = vp.index;
                                uiConsumed[hand] = true;
                                panelsRenderDirty = true;
                            }
                            break;
                        }
                    }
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
                panelsDirty = true;
            }
            // Locomotion from sticks.
            const QVector2D leftStick(xi.controllers[0].thumbstick.x(),
                                      xi.controllers[0].thumbstick.y());
            const QVector2D rightStick(xi.controllers[1].thumbstick.x(),
                                       xi.controllers[1].thumbstick.y());
            rig.update(leftStick, rightStick, frameDt, false,
                       xi.headValid ? xi.headPos : QVector3D(), xi.headValid,
                       verticalModifier);
            // Drain committed requests and selection sync.
            EditRequestMessage request;
            while (interaction.takeRequest(request))
                emit editRequested(request);
            if (!(interaction.preview().selected == lastEmittedSelection))
            {
                lastEmittedSelection = interaction.preview().selected;
                emit selectionChanged(int(lastEmittedSelection.type), lastEmittedSelection.id,
                                      lastEmittedSelection.subPart);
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
            // Render panel textures after input handling so hover/press
            // feedback is visible in the same frame.
            if (panelsRenderDirty)
            {
                wristImage = hostUi.wristPanel().render(0.75);
                radialImage = hostUi.radialPanel().render(0.75);
                propertyImage = hostUi.propertyPanel().render(0.75);
                bottomBarImage = hostUi.bottomBar().render(0.75);
                modeSwitchImage = hostUi.modeSwitchPanel().render(0.75);
                panelsRenderDirty = false;
            }
            const VrInteractionPreview preview = interaction.preview();
            QVector3D selCenter, selHalf;
            QQuaternion selOrientation;
            if (preview.selected.isValid())
                interaction.selectionOutline(preview.selected, selCenter, selHalf,
                                             selOrientation);
            // Update previous input edges.
            for (int hand = 0; hand < 2; ++hand)
            {
                prevTriggerDown[hand] = xi.controllers[hand].trigger > 0.5f;
                prevGripDown[hand] = xi.controllers[hand].squeeze > 0.5f;
                prevSecondaryDown[hand] = xi.controllers[hand].secondary;
                prevMenuDown[hand] = xi.controllers[hand].menu;
            }

            const double timeSeconds = fi.predictedTimeSeconds;
            for (int eye = 0; eye < 2; ++eye)
            {
                const XrEyeView &ev = fi.eyes.at(eye);
                const QVector3D worldPos = rig.physicalToWorld(ev.position);
                const QQuaternion worldRot = rig.physicalToWorld(ev.orientation);
                const QVector3D forward = worldRot.rotatedVector(QVector3D(0, 1, 0)).normalized();
                const QVector3D up = worldRot.rotatedVector(QVector3D(0, 0, 1)).normalized();
                Preview3DSceneFrame frame = translator.buildFrame(
                            worldPos, worldPos + forward * 10.0f, up, ev.fovY,
                            QSize(ev.width, ev.height), 1.0, settings, timeSeconds);
                frame.asymmetricFov = ev.asymmetricFov;
                frame.fovLeft = ev.angleLeft;
                frame.fovRight = ev.angleRight;
                frame.fovUp = ev.angleUp;
                frame.fovDown = ev.angleDown;
                if (preview.hasEnvironmentPreview)
                    frame.environment = preview.environmentPreview;
                const float effectiveBlend = effectivePassthroughBlend(
                            float(settings.passthroughBlend), ptAvailableEffective);
                frame.environmentOpacity = 1.0 - double(effectiveBlend);
                frame.transparentBackground = effectiveBlend > 0.001f;
                QImage eyeImage;
                QString renderError;
                if (!renderer.render(frame, eyeImage, &renderError))
                {
                    emit failed(QStringLiteral("vulkanRenderFailed"), renderError);
                    renderer.shutdown();
                    xr.shutdown();
                    return;
                }
                VrOverlayFrame overlay;
                overlay.eye = worldPos;
                overlay.forward = forward;
                overlay.right = QVector3D::crossProduct(forward, up).normalized();
                overlay.up = QVector3D::crossProduct(overlay.right, forward).normalized();
                overlay.fovY = ev.fovY;
                overlay.asymmetricFov = ev.asymmetricFov;
                overlay.fovLeft = ev.angleLeft;
                overlay.fovRight = ev.angleRight;
                overlay.fovUp = ev.angleUp;
                overlay.fovDown = ev.angleDown;
                overlay.width = ev.width;
                overlay.height = ev.height;
                if (headWorldRot.length() > 0.0f)
                {
                    // Panels are anchored in world space around the player head.
                    auto addPanel = [&](const QImage &img, const VrPanelTransform &tr) {
                        if (img.isNull()) return;
                        VrOverlayPanel op;
                        op.image = img;
                        op.transform = tr;
                        overlay.panels << op;
                    };
                    if (currentMode != 1)
                        addPanel(bottomBarImage, bottomBarTransform);
                    addPanel(modeSwitchImage, modeSwitchTransform);
                    if (settingsVisible)
                        addPanel(wristImage, wristTransform);
                    if (preview.selected.isValid())
                        addPanel(propertyImage, propertyTransform);
                    if (radialVisible)
                        addPanel(radialImage, radialTransform);
                }
                for (int hand = 0; hand < 2; ++hand)
                {
                    const XrControllerState &src = xi.controllers[hand];
                    VrOverlayController &oc = overlay.controllers[hand];
                    oc.valid = src.poseValid || src.aimValid;
                    oc.pos = rig.physicalToWorld(src.posePos);
                    oc.rot = rig.physicalToWorld(src.poseRot);
                    oc.aimValid = src.aimValid;
                    oc.aimOrigin = rig.physicalToWorld(src.aimPos);
                    oc.aimDirection = rig.physicalToWorld(src.aimRot)
                            .rotatedVector(QVector3D(0, 1, 0)).normalized();
                    oc.hasRayEnd = rayInfo[hand].hasEnd;
                    oc.rayEnd = rayInfo[hand].end;
                    oc.rayHit = rayInfo[hand].hit;
                    oc.rayClickable = rayInfo[hand].clickable;
                    oc.triggerDown = src.trigger > 0.5f;
                }
                overlay.preview = preview;
                overlay.hasSelectionBounds = preview.selected.isValid();
                overlay.selectionCenter = selCenter;
                overlay.selectionHalfExtents = selHalf;
                overlay.selectionOrientation = selOrientation;
                overlay.molletons.clear();
                for (const Preview3DMolletonSurfaceSnapshot &surface : frame.molletonSurfaces)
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
                overlay.modeBadge = hostUi.modeBadge();
                overlay.notice = preview.notice;
                overlay.noticeError = preview.noticeIsError;
                overlay.trackingValid = inputFrame.trackingValid;
                overlay.vignette = rig.state().vignette;
                paintVrOverlay(eyeImage, overlay);
                if (eye == 0)
                    leftImage = eyeImage;
                else
                    rightImage = eyeImage;
            }
            lastFrameMs = frameTimer.elapsed();
            lastGpuMs = renderer.lastGpuTimeMs();
        }
        ++frameNumber;
        const float effectiveBlend = effectivePassthroughBlend(
                    float(settings.passthroughBlend), ptAvailableEffective);
        xr.setPassthroughBlend(effectiveBlend);
        if (!xr.endFrame(fi, leftImage, rightImage, effectiveBlend,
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
