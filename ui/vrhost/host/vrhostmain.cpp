/*
  Q Light Controller Plus
  vrhostmain.cpp
*/

#include <QCoreApplication>
#include <QDateTime>
#include <QTimer>

#include "vrhostmain.h"
#include "environment/environmentasset.h"
#include "environment/environmentimportjob.h"
#include "protocol/snapshotcodec.h"

namespace preview3d
{
namespace vr
{

namespace
{
qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}
}

HostMain::HostMain(const QString &endpoint, const QString &token,
                   const QString &cacheDir, bool mockMode,
                   const QString &mockFailure, const QString &mockPassthrough,
                   QObject *parent)
    : QObject(parent)
    , m_endpoint(endpoint)
    , m_token(token)
    , m_cacheDir(cacheDir)
    , m_mockMode(mockMode)
    , m_mockFailure(mockFailure)
    , m_mockPassthrough(mockPassthrough)
{
    m_ipc = new VrIpcConnection(this);
    connect(m_ipc, &VrIpcConnection::connected, this, &HostMain::slotConnected);
    connect(m_ipc, &VrIpcConnection::disconnected, this, &HostMain::slotDisconnected);
    connect(m_ipc, &VrIpcConnection::frameReceived, this, &HostMain::slotFrameReceived);
    connect(m_ipc, &VrIpcConnection::protocolError, this, &HostMain::slotProtocolError);

    m_mainWatchdogTimer = new QTimer(this);
    m_mainWatchdogTimer->setInterval(250);
    connect(m_mainWatchdogTimer, &QTimer::timeout, this, &HostMain::slotMainWatchdog);

    if (m_mockMode || m_mockFailure == QStringLiteral("hang-startup"))
    {
        m_runtimeName = QStringLiteral("Mock OpenXR");
        m_runtimeVersion = QStringLiteral("1.0");
        m_apiVersion = QStringLiteral("1.1.0");
        m_gpuName = QStringLiteral("Mock GPU");
        m_tier = QStringLiteral("Raster");
        m_extensions << QStringLiteral("XR_KHR_vulkan_enable2")
                     << QStringLiteral("XR_EXT_local_floor");
        m_controllerTracking = true;
    }
    else
    {
        m_runtimeName.clear();
    }
}

HostMain::~HostMain()
{
    if (m_renderThread != nullptr)
    {
        m_renderThread->disconnect(this);
        m_renderThread->requestStop();
        m_renderThread->wait(2000);
        delete m_renderThread;
        m_renderThread = nullptr;
    }
    if (m_ipc != nullptr)
    {
        m_ipc->disconnect(this);
        m_ipc->close();
    }
}

int HostMain::run()
{
    m_ipc->connectToServer(m_endpoint);
    if (!m_ipc->waitForConnected(3000))
    {
        sendFatal(QStringLiteral("ipcConnectFailed"),
                  QStringLiteral("VR host could not connect to endpoint %1").arg(m_endpoint));
        return 2;
    }
    return 0;
}

void HostMain::sendFatal(const QString &code, const QString &message, bool quit)
{
    if (m_ipc != nullptr && m_ipc->isConnected())
    {
        FatalMessage fatal;
        fatal.code = code;
        fatal.message = message;
        m_ipc->send(MessageType::Fatal, encodeFatal(fatal));
    }
    if (quit)
        quitSoon(1, 30);
}

void HostMain::quitSoon(int code, int delayMs)
{
    m_exitCode = code;
    QTimer::singleShot(delayMs, qApp, [code]() { QCoreApplication::exit(code); });
}

void HostMain::slotConnected()
{
    if (m_mockFailure == QStringLiteral("hang-startup"))
        return;
    if (m_mockMode)
    {
        sendHello();
        m_helloSent = true;
        return;
    }
    // Real host: initialize OpenXR/Vulkan first so hello carries the
    // runtime/GPU/passthrough probe results.
    startRenderThread();
}

void HostMain::slotDisconnected()
{
    QCoreApplication::exit(m_exitCode);
}

void HostMain::slotProtocolError(const QString &message)
{
    if (!m_mockMode || m_mockFailure.isEmpty())
        qWarning("VR host IPC error: %s", qPrintable(message));
}

void HostMain::sendHello()
{
    Hello hello;
    hello.protocolVersion = kProtocolVersion;
    hello.token = m_token;
    hello.hostBuild = QStringLiteral("4.21");
    hello.platform = QSysInfo::prettyProductName();
    hello.runtimeName = m_runtimeName;
    hello.runtimeVersion = m_runtimeVersion;
    hello.apiVersion = m_apiVersion;
    hello.extensions = m_extensions;
    hello.gpu = m_gpuName;
    hello.tier = m_tier;
    hello.hostPid = int(QCoreApplication::applicationPid());
    hello.handTracking = m_handTracking;
    hello.controllerTracking = m_controllerTracking;
    if (m_mockMode)
    {
        if (m_mockFailure == QStringLiteral("runtime"))
        {
            hello.runtimeName.clear();
            hello.runtimeVersion.clear();
            hello.apiVersion.clear();
            hello.passthroughReason = QStringLiteral("runtimeUnavailable");
            hello.warnings << QStringLiteral("No active OpenXR runtime (mock failure)");
        }
        else if (m_mockFailure == QStringLiteral("vulkan"))
        {
            hello.passthroughReason = QStringLiteral("vulkanUnavailable");
            hello.warnings << QStringLiteral("Vulkan initialization failed (mock failure)");
        }
        else if (m_mockPassthrough == QStringLiteral("blend"))
        {
            hello.passthroughAlphaBlend = true;
            hello.passthroughReason = QStringLiteral("blendMode");
        }
        else if (m_mockPassthrough == QStringLiteral("fb"))
        {
            hello.passthroughFbLayer = true;
            hello.passthroughReason = QStringLiteral("fbLayer");
        }
        else if (m_mockPassthrough == QStringLiteral("meta"))
        {
            hello.passthroughReason = QStringLiteral("metaDeveloperRequired");
        }
        else if (m_mockPassthrough == QStringLiteral("runtime"))
        {
            hello.passthroughReason = QStringLiteral("runtimeUnavailable");
        }
        else if (m_mockPassthrough == QStringLiteral("vulkan"))
        {
            hello.passthroughReason = QStringLiteral("vulkanUnavailable");
        }
        else if (m_mockPassthrough == QStringLiteral("session"))
        {
            hello.passthroughReason = QStringLiteral("sessionNotRunning");
        }
        else if (m_mockPassthrough == QStringLiteral("lost"))
        {
            hello.passthroughAlphaBlend = true;
            hello.passthroughReason = QStringLiteral("blendMode");
        }
        else
        {
            hello.passthroughReason = QStringLiteral("runtimeUnsupported");
        }
    }
    else
    {
        hello.passthroughAlphaBlend = m_passthroughAlphaBlend;
        hello.passthroughFbLayer = m_passthroughFbLayer;
        hello.passthroughReason = m_passthroughReason;
        hello.handTracking = m_handTracking;
        hello.controllerTracking = m_controllerTracking;
        hello.warnings = m_warnings;
    }
    m_ipc->send(MessageType::Hello, encodeHello(hello));
    m_helloSent = true;

    if (m_mockMode && m_mockFailure == QStringLiteral("crash"))
        quitSoon(3, 80);
}

void HostMain::handleWelcome(const QByteArray &payload)
{
    Welcome welcome;
    QString error;
    if (!decodeWelcome(payload, welcome, &error))
    {
        sendFatal(QStringLiteral("invalidWelcome"), error);
        return;
    }
    QString code, message;
    if (!validateHandshake(welcome.protocolVersion, welcome.token, m_token,
                           kProtocolVersion, &code, &message))
    {
        sendFatal(code, message);
        return;
    }
    m_welcomeReceived = true;
    m_sceneRevision = welcome.revision;
    m_hostSettings = welcome.settings;
    m_sessionMode = welcome.mode;
    m_animationEpochNs = welcome.animationEpochNs;
    if (m_cacheDir.isEmpty())
        m_cacheDir = welcome.cacheDir;
    loadAssetManifest(welcome.assetHashes);

    if (m_mockMode && m_mockFailure == QStringLiteral("runtime"))
    {
        sendFatal(QStringLiteral("runtimeUnavailable"),
                  QStringLiteral("No active OpenXR runtime or headset was found (mock)."));
        return;
    }
    if (m_mockMode && m_mockFailure == QStringLiteral("vulkan"))
    {
        sendFatal(QStringLiteral("vulkanInitFailed"),
                  QStringLiteral("Vulkan renderer initialization failed (mock)."));
        return;
    }
    if (m_mockMode && m_mockFailure == QStringLiteral("crash"))
        return;

    m_lastPongMs = nowMs();
    m_pongSeen = false;
    m_mainWatchdogTimer->start();
    if (m_renderThread != nullptr)
        m_renderThread->setSettings(VrSettings::fromVariantMap(m_hostSettings), m_sessionMode);
    if (m_mockMode || m_mockFailure == QStringLiteral("hang-startup"))
    {
        startRenderThread();
        if (m_mockMode && m_mockFailure == QStringLiteral("crash-after-ready"))
            quitSoon(4, 100);
    }
    else
    {
        if (m_renderThread != nullptr)
            m_renderThread->startSession();
        m_renderRunning = true;
        sendState(QStringLiteral("running"));
    }
}


void HostMain::startRenderThread()
{
    if (m_renderThread != nullptr)
        return;
    const bool mock = m_mockMode || m_mockFailure == QStringLiteral("hang-startup");
    m_renderThread = new HostRenderThread(mock, m_mockFailure, m_mockPassthrough,
                                          m_cacheDir, this);
    connect(m_renderThread, &HostRenderThread::initialized, this,
            [this, mock](const RenderCaps &caps) {
        if (!caps.runtimeName.isEmpty())
            m_runtimeName = caps.runtimeName;
        if (!caps.runtimeVersion.isEmpty())
            m_runtimeVersion = caps.runtimeVersion;
        if (!caps.apiVersion.isEmpty())
            m_apiVersion = caps.apiVersion;
        if (!caps.tier.isEmpty())
            m_tier = caps.tier;
        if (!caps.gpu.isEmpty())
            m_gpuName = caps.gpu;
        m_extensions = caps.extensions;
        m_warnings = caps.warnings;
        m_passthroughAlphaBlend = caps.passthroughAlphaBlend;
        m_passthroughFbLayer = caps.passthroughFbLayer;
        m_passthroughReason = caps.passthroughReason;
        m_handTracking = caps.handTracking;
        m_controllerTracking = caps.controllerTracking;
        if (!m_helloSent && !m_mockMode)
            sendHello();
        if (m_welcomeReceived && mock)
        {
            m_renderRunning = true;
            sendState(QStringLiteral("running"));
        }
    });
    connect(m_renderThread, &HostRenderThread::failed, this,
            [this](const QString &code, const QString &message) {
        m_renderRunning = false;
        m_mainWatchdogTimer->stop();
        sendFatal(code, message);
    });
    connect(m_renderThread, &HostRenderThread::heartbeat, this,
            [this](quint64 frameNumber, double frameMs, double gpuMs, qint64 steadyNs) {
        if (!m_renderRunning || !m_welcomeReceived)
            return;
        HeartbeatMessage hb;
        hb.frameNumber = (m_mockMode && m_mockFailure == QStringLiteral("hang-render"))
                ? 0 : frameNumber;
        hb.frameMs = frameMs;
        hb.gpuMs = gpuMs;
        hb.steadyNs = steadyNs;
        m_frameNumber = frameNumber;
        m_ipc->send(MessageType::Heartbeat, encodeHeartbeat(hb));
    });
    connect(m_renderThread, &HostRenderThread::stateChanged, this,
            [this](const QString &state, const QStringList &warnings,
                   const QStringList &errors) {
        if (!m_welcomeReceived || !m_renderRunning)
            return;
        if (state == QStringLiteral("stopped") || state == QStringLiteral("exiting"))
        {
            sendStateUpdate(state, warnings, errors);
            sendBye(QStringLiteral("normal"));
            return;
        }
        sendStateUpdate(state, warnings, errors);
    });
    connect(m_renderThread, &HostRenderThread::passthroughStateChanged, this,
            [this](bool enabled, const QString &reason) {
        UiEventMessage event;
        event.name = QStringLiteral("passthroughState");
        event.data = QVariantMap{{"enabled", enabled}, {"reason", reason}};
        if (m_ipc != nullptr)
            m_ipc->send(MessageType::UiEvent, encodeUiEvent(event));
    });
    connect(m_renderThread, &HostRenderThread::uiEvent, this,
            [this](const QString &name, const QVariantMap &data) {
        UiEventMessage event;
        event.name = name;
        event.data = data;
        if (m_ipc != nullptr)
            m_ipc->send(MessageType::UiEvent, encodeUiEvent(event));
    });
    connect(m_renderThread, &HostRenderThread::editRequested, this,
            [this](const EditRequestMessage &request) {
        if (m_ipc != nullptr)
            m_ipc->send(MessageType::EditRequest, encodeEditRequest(request));
    });
    connect(m_renderThread, &HostRenderThread::selectionChanged, this,
            [this](int objectType, int id, int subPart) {
        SelectionMessage sel;
        sel.objectType = objectType;
        sel.id = id;
        sel.subPart = subPart;
        if (m_ipc != nullptr)
            m_ipc->send(MessageType::Selection, encodeSelection(sel));
    });
    VrSettings settings = VrSettings::fromVariantMap(m_hostSettings);
    m_renderThread->setSettings(settings, m_sessionMode);
    if (!m_sceneSnapshot.isEmpty())
        m_renderThread->setSnapshot(m_sceneSnapshot);
    m_renderThread->start();
}

void HostMain::loadAssetManifest(const QStringList &hashes)
{
    for (const QString &hash : hashes)
    {
        if (hash.isEmpty())
            continue;
        QString error;
        const QSharedPointer<const EnvironmentAsset> asset =
                EnvironmentAsset::fromStore(hash, &error);
        if (asset == nullptr)
        {
            sendFatal(QStringLiteral("assetCacheError"),
                      QStringLiteral("Environment asset %1 could not be loaded from the cache: %2")
                      .arg(hash, error));
            return;
        }
    }
}

void HostMain::sendState(const QString &state, const QStringList &errors)
{
    StateMessage msg;
    msg.state = state;
    msg.tier = m_tier;
    msg.renderScale = m_hostSettings.value("renderScale", 1.0).toDouble();
    msg.frameMs = m_mockMode ? 11.1 : 0.0;
    msg.gpuMs = m_mockMode ? 5.5 : 0.0;
    msg.tracking = m_mockMode ? QStringLiteral("valid") : QStringLiteral("unknown");
    msg.errors = errors;
    m_sessionState = state;
    m_ipc->send(MessageType::Ready, encodeState(msg));
}

void HostMain::slotMainWatchdog()
{
    if (!m_welcomeReceived || m_mockMode)
        return;
    if (nowMs() - m_lastPongMs > 5000)
    {
        sendFatal(QStringLiteral("mainAppUnresponsive"),
                  QStringLiteral("The main QLC+ application stopped answering pings."));
    }
}

void HostMain::sendStateUpdate(const QString &state, const QStringList &warnings,
                               const QStringList &errors)
{
    StateMessage msg;
    msg.state = state;
    msg.tier = m_tier;
    msg.renderScale = m_hostSettings.value("renderScale", 1.0).toDouble();
    msg.frameMs = 0.0;
    msg.gpuMs = 0.0;
    msg.tracking = m_mockMode ? QStringLiteral("valid") : QStringLiteral("unknown");
    msg.warnings = warnings;
    msg.errors = errors;
    m_sessionState = state;
    if (m_ipc != nullptr)
        m_ipc->send(MessageType::State, encodeState(msg));
}

void HostMain::handlePong(const QByteArray &payload)
{
    quint64 sequence = 0;
    QString error;
    if (!decodePong(payload, sequence, &error))
    {
        slotProtocolError(error);
        return;
    }
    m_lastPongMs = nowMs();
    m_pongSeen = true;
}

void HostMain::handleSceneSnapshot(const QByteArray &payload)
{
    SceneSnapshotMessage msg;
    QString error;
    if (!decodeSceneSnapshot(payload, msg, &error))
    {
        slotProtocolError(error);
        return;
    }
    Preview3DScene scene;
    if (!SceneSnapshotCodec::decode(msg.sceneBytes, scene, &error))
    {
        slotProtocolError(error);
        return;
    }
    m_sceneRevision = msg.revision;
    m_sceneSnapshot = msg.sceneBytes;
    if (m_renderThread != nullptr)
        m_renderThread->setSnapshot(msg.sceneBytes);
}

void HostMain::handleLiveState(const QByteArray &payload)
{
    LiveStateMessage msg;
    QString error;
    if (!decodeLiveState(payload, msg, &error))
    {
        slotProtocolError(error);
        return;
    }
    SceneLiveState live;
    if (!SceneSnapshotCodec::decodeLiveState(msg.liveBytes, live, &error))
    {
        slotProtocolError(error);
        return;
    }
    m_lastLive = msg;
    if (m_renderThread != nullptr)
        m_renderThread->setLiveState(msg.liveBytes);
}

void HostMain::handleSettings(const QByteArray &payload)
{
    SettingsMessage msg;
    QString error;
    if (!decodeSettings(payload, msg, &error))
    {
        slotProtocolError(error);
        return;
    }
    if (msg.stop)
    {
        if (m_mockMode && m_mockFailure == QStringLiteral("ignore-stop"))
            return;
        m_renderRunning = false;
        m_mainWatchdogTimer->stop();
        if (m_renderThread != nullptr)
        {
            m_renderThread->requestStop();
            m_renderThread->wait(1000);
        }
        sendBye(QStringLiteral("normal"));
        return;
    }
    m_hostSettings = msg.values;
    if (msg.mode >= 0)
        m_sessionMode = msg.mode;
    if (m_renderThread != nullptr)
        m_renderThread->setSettings(VrSettings::fromVariantMap(msg.values), m_sessionMode);
    if (msg.recenter)
    {
        UiEventMessage event;
        event.name = QStringLiteral("recentered");
        event.data = QVariantMap();
        m_ipc->send(MessageType::UiEvent, encodeUiEvent(event));
    }
}

void HostMain::sendBye(const QString &reason)
{
    ByeMessage bye;
    bye.reason = reason;
    m_ipc->send(MessageType::Bye, encodeBye(bye));
    quitSoon(0, 80);
}

void HostMain::slotFrameReceived(const Frame &frame)
{
    QString error;
    switch (frame.type)
    {
    case MessageType::Welcome:
        if (!m_welcomeReceived)
            handleWelcome(frame.payload);
        break;
    case MessageType::SceneSnapshot:
        if (m_welcomeReceived)
            handleSceneSnapshot(frame.payload);
        break;
    case MessageType::LiveState:
        if (m_welcomeReceived)
            handleLiveState(frame.payload);
        break;
    case MessageType::Settings:
        if (m_welcomeReceived)
            handleSettings(frame.payload);
        break;
    case MessageType::Stop:
        if (m_welcomeReceived)
        {
            if (m_mockMode && m_mockFailure == QStringLiteral("ignore-stop"))
                break;
            m_renderRunning = false;
            m_mainWatchdogTimer->stop();
            if (m_renderThread != nullptr)
            {
                m_renderThread->requestStop();
                m_renderThread->wait(1000);
            }
            sendBye(QStringLiteral("normal"));
        }
        break;
    case MessageType::Pong:
        handlePong(frame.payload);
        break;
    case MessageType::EditResult:
    {
        EditResultMessage result;
        if (decodeEditResult(frame.payload, result, &error))
        {
            if (m_renderThread != nullptr)
                m_renderThread->deliverEditResult(result);
        }
        break;
    }
    case MessageType::Fatal:
    {
        FatalMessage fatal;
        if (decodeFatal(frame.payload, fatal, &error))
            qWarning("VR host received fatal from main: %s: %s",
                     qPrintable(fatal.code), qPrintable(fatal.message));
        quitSoon(5, 30);
        break;
    }
    default:
        break;
    }
}

} // namespace vr
} // namespace preview3d
