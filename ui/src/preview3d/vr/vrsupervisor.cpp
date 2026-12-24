/*
  Q Light Controller Plus
  vrsupervisor.cpp
*/

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTimer>

#include "vrsupervisor.h"
#include "environment/assetstore.h"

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

} // namespace

QString vrStateName(VrState state)
{
    switch (state)
    {
    case VrState::Unavailable: return QStringLiteral("Unavailable");
    case VrState::Disabled: return QStringLiteral("Disabled");
    case VrState::Available: return QStringLiteral("Available");
    case VrState::Starting: return QStringLiteral("Starting");
    case VrState::Running: return QStringLiteral("Running");
    case VrState::Stopping: return QStringLiteral("Stopping");
    case VrState::Failed: return QStringLiteral("Failed");
    }
    return QStringLiteral("Unknown");
}

VrSupervisor::VrSupervisor(QObject *parent)
    : QObject(parent)
    , m_hostExecutable(defaultHostExecutable())
    , m_probeExecutable(defaultProbeExecutable())
{
    m_startupTimer = new QTimer(this);
    m_startupTimer->setSingleShot(true);
    connect(m_startupTimer, &QTimer::timeout, this, &VrSupervisor::slotStartupTimeout);

    m_stopTimer = new QTimer(this);
    m_stopTimer->setSingleShot(true);
    connect(m_stopTimer, &QTimer::timeout, this, &VrSupervisor::slotStopTimeout);

    m_watchdogTimer = new QTimer(this);
    m_watchdogTimer->setInterval(100);
    connect(m_watchdogTimer, &QTimer::timeout, this, &VrSupervisor::slotWatchdog);

    m_liveTimer = new QTimer(this);
    m_liveTimer->setSingleShot(true);
    connect(m_liveTimer, &QTimer::timeout, this, &VrSupervisor::slotLiveFlush);

    m_probeTimer = new QTimer(this);
    m_probeTimer->setSingleShot(true);

    refreshAvailability();
}

VrSupervisor::~VrSupervisor()
{
    m_startupTimer->stop();
    m_stopTimer->stop();
    m_watchdogTimer->stop();
    m_liveTimer->stop();
    if (m_probeProcess != nullptr)
    {
        m_probeProcess->disconnect(this);
        if (m_probeProcess->state() != QProcess::NotRunning)
        {
            m_probeProcess->terminate();
            if (!m_probeProcess->waitForFinished(300))
            {
                m_probeProcess->kill();
                m_probeProcess->waitForFinished(500);
            }
        }
        delete m_probeProcess;
        m_probeProcess = nullptr;
    }
    killProcessNow();
    cleanupSession();
}

bool VrSupervisor::buildSupportsVr()
{
#if defined(QLC_VR_BUILD_ENABLED)
    return true;
#else
    return false;
#endif
}

QString VrSupervisor::defaultHostExecutable()
{
    const QString env = qEnvironmentVariable("QLC_VR_HOST_PATH");
    if (!env.isEmpty())
        return env;
#if defined(Q_OS_WIN)
    return QCoreApplication::applicationDirPath() + QStringLiteral("/qlcplus-vr-host.exe");
#else
    return QCoreApplication::applicationDirPath() + QStringLiteral("/qlcplus-vr-host");
#endif
}

QString VrSupervisor::defaultProbeExecutable()
{
    const QString env = qEnvironmentVariable("QLC_VR_PROBE_PATH");
    if (!env.isEmpty())
        return env;
#if defined(Q_OS_WIN)
    return QCoreApplication::applicationDirPath() + QStringLiteral("/qlcplus-vr-probe.exe");
#else
    return QCoreApplication::applicationDirPath() + QStringLiteral("/qlcplus-vr-probe");
#endif
}

void VrSupervisor::setHostExecutable(const QString &path)
{
    if (!path.isEmpty())
        m_hostExecutable = path;
}

void VrSupervisor::setProbeExecutable(const QString &path)
{
    if (!path.isEmpty())
        m_probeExecutable = path;
}

void VrSupervisor::setMockHost(bool on)
{
    m_mockHost = on;
}

void VrSupervisor::setSettings(const VrSettings &settings)
{
    VrSettings normalized = settings;
    normalized.normalize();
    const bool wasEnabled = m_settings.enabled;
    const VrSettings previous = m_settings;
    m_settings = normalized;

    if (!m_settings.enabled)
    {
        if (m_state == VrState::Starting || m_state == VrState::Running)
        {
            m_disableAfterStop = true;
            stop();
            return;
        }
    }
    refreshAvailability();
    if (m_settings.enabled && m_state == VrState::Running &&
        previous != m_settings && wasEnabled)
        sendSettings(m_settings, m_context.mode, false);
}

QString VrSupervisor::stateText() const
{
    switch (m_state)
    {
    case VrState::Unavailable:
        return tr("VR unavailable: %1").arg(m_stateReason);
    case VrState::Disabled:
        return tr("VR disabled");
    case VrState::Available:
        return tr("VR ready");
    case VrState::Starting:
        return tr("VR starting...");
    case VrState::Running:
        return tr("VR running (%1, %2)")
                .arg(m_hostInfo.runtimeName.isEmpty() ? tr("OpenXR") : m_hostInfo.runtimeName,
                     m_hostInfo.tier.isEmpty() ? tr("auto tier") : m_hostInfo.tier);
    case VrState::Stopping:
        return tr("VR stopping...");
    case VrState::Failed:
        return tr("VR failed: %1").arg(m_stateReason);
    }
    return QStringLiteral("VR");
}

void VrSupervisor::refreshAvailability()
{
    if (m_state == VrState::Starting || m_state == VrState::Running ||
        m_state == VrState::Stopping)
        return;
    if (!buildSupportsVr())
    {
        setState(VrState::Unavailable,
                 tr("VR mode is not built for this platform/Qt version."));
    }
    else if (!m_settings.enabled)
    {
        setState(VrState::Disabled, tr("VR mode is disabled in settings."));
    }
    else
    {
        setState(VrState::Available, tr("Ready to start VR."));
    }
}

void VrSupervisor::setState(VrState state, const QString &reason)
{
    const bool changed = (m_state != state) || (m_stateReason != reason);
    m_state = state;
    m_stateReason = reason;
    if (state == VrState::Failed)
        m_lastError = reason;
    if (changed)
        emit stateChanged(state, reason);
}

QString VrSupervisor::generateNonce() const
{
    const quint32 a = QRandomGenerator::global()->generate();
    const quint32 b = QRandomGenerator::global()->generate();
    return QStringLiteral("%1%2").arg(quint64(a), 8, 16, QLatin1Char('0'))
            .arg(quint64(b), 8, 16, QLatin1Char('0'));
}

QString VrSupervisor::generateToken() const
{
    QByteArray bytes(32, Qt::Uninitialized);
    for (int i = 0; i < bytes.size(); ++i)
        bytes[i] = char(QRandomGenerator::global()->bounded(256));
    return QString::fromLatin1(bytes.toHex());
}

bool VrSupervisor::passthroughCurrentlyAvailable() const
{
    return m_passthroughEffective &&
           (m_hostInfo.passthroughAlphaBlend || m_hostInfo.passthroughFbLayer);
}

QString VrSupervisor::passthroughExplanation() const
{
    if (m_state == VrState::Running && m_passthroughEffective &&
        (m_hostInfo.passthroughAlphaBlend || m_hostInfo.passthroughFbLayer))
        return m_hostInfo.passthroughReasonText;
    if (m_state == VrState::Running && !m_hostInfo.passthroughReasonText.isEmpty())
        return m_hostInfo.passthroughReasonText;
    if (m_state == VrState::Running && m_passthroughEffective)
        return tr("Passthrough is available through the active OpenXR runtime.");
    if (!m_hostInfo.passthroughReasonText.isEmpty())
        return m_hostInfo.passthroughReasonText;
    return tr("Start VR to probe passthrough support for the active OpenXR runtime.");
}

void VrSupervisor::setSessionContext(const VrSessionContext &context)
{
    m_context = context;
    if (m_context.cacheDir.isEmpty())
        m_context.cacheDir = EnvironmentAssetStore::cacheDirectory();
}

void VrSupervisor::start()
{
    if (m_state == VrState::Starting || m_state == VrState::Running ||
        m_state == VrState::Stopping)
        return;
    if (!buildSupportsVr())
    {
        refreshAvailability();
        return;
    }
    if (!m_settings.enabled)
    {
        refreshAvailability();
        return;
    }
    if (m_hostExecutable.isEmpty() || !QFileInfo::exists(m_hostExecutable))
    {
        m_lastError = tr("VR host executable was not found: %1").arg(m_hostExecutable);
        setState(VrState::Failed, m_lastError);
        emit failed(m_lastError);
        return;
    }
    if (m_context.cacheDir.isEmpty())
        m_context.cacheDir = EnvironmentAssetStore::cacheDirectory();

    m_lastError.clear();
    m_lastDiagnostics.clear();
    m_lastStdErr.clear();
    m_hostInfo = VrHostInfo();
    m_hostState.clear();
    m_passthroughEffective = false;
    m_gotHeartbeat = false;
    m_lastHeartbeatMs = 0;
    m_lastFrameNumber = 0;
    m_lastFrameChangeMs = nowMs();
    m_disableAfterStop = false;

    const qint64 pid = QCoreApplication::applicationPid();
    m_endpoint = QStringLiteral("qlcplus-vr-%1-%2").arg(pid).arg(generateNonce());
    m_token = generateToken();
    m_clientIdentity = QStringLiteral("qlcplus-pid-%1").arg(pid);
    m_animationEpochNs = steadyNowNs();

    m_connection = new VrIpcConnection(this);
    connect(m_connection, &VrIpcConnection::connected, this, &VrSupervisor::slotConnected);
    connect(m_connection, &VrIpcConnection::disconnected, this, &VrSupervisor::slotDisconnected);
    connect(m_connection, &VrIpcConnection::frameReceived, this, &VrSupervisor::slotFrameReceived);
    connect(m_connection, &VrIpcConnection::protocolError, this, &VrSupervisor::slotProtocolError);
    QString listenError;
    if (!m_connection->listen(m_endpoint, &listenError))
    {
        cleanupSession();
        m_lastError = listenError;
        setState(VrState::Failed, m_lastError);
        emit failed(m_lastError);
        return;
    }

    m_process = new QProcess(this);
    m_process->setProgram(m_hostExecutable);
    QStringList args;
    args << QStringLiteral("--endpoint") << m_endpoint
         << QStringLiteral("--token") << m_token
         << QStringLiteral("--cache-dir") << m_context.cacheDir;
    if (m_mockHost || qEnvironmentVariableIntValue("QLC_VR_HOST_MOCK") == 1)
        args << QStringLiteral("--mock");
    m_process->setArguments(args);
    connect(m_process, &QProcess::errorOccurred, this, &VrSupervisor::slotProcessError);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &VrSupervisor::slotProcessFinished);
    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        if (m_process == nullptr)
            return;
        const QByteArray data = m_process->readAllStandardError();
        m_lastStdErr += QString::fromLocal8Bit(data);
        if (m_lastStdErr.size() > 32 * 1024)
            m_lastStdErr = m_lastStdErr.right(32 * 1024);
    });
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_process != nullptr)
            m_process->readAllStandardOutput();
    });

    setState(VrState::Starting, tr("Launching VR host..."));
    m_startupTimer->start(m_startupTimeoutMs);
    m_watchdogTimer->start(qMax(20, qMin(250, m_heartbeatIntervalMs / 2)));
    m_process->start();
}

void VrSupervisor::stop()
{
    if (m_state == VrState::Starting || m_state == VrState::Running)
    {
        setState(VrState::Stopping, tr("Stopping VR host..."));
        m_startupTimer->stop();
        if (m_connection != nullptr && m_connection->isConnected())
        {
            SettingsMessage sm;
            sm.stop = true;
            sm.mode = m_context.mode;
            m_connection->send(MessageType::Settings, encodeSettings(sm));
            m_connection->send(MessageType::Stop, encodeVariantMap(QVariantMap()));
        }
        if (m_process == nullptr || m_process->state() == QProcess::NotRunning)
        {
            finishStop(tr("VR host stopped."));
            return;
        }
        m_stopTimer->start(m_stopTimeoutMs);
        return;
    }
    if (m_state == VrState::Failed)
    {
        cleanupSession();
        refreshAvailability();
    }
}

void VrSupervisor::stopAndWait(int timeoutMs)
{
    if (m_state == VrState::Starting || m_state == VrState::Running)
    {
        setState(VrState::Stopping, tr("Stopping VR host..."));
        m_startupTimer->stop();
        if (m_connection != nullptr && m_connection->isConnected())
        {
            SettingsMessage sm;
            sm.stop = true;
            sm.mode = m_context.mode;
            m_connection->send(MessageType::Settings, encodeSettings(sm));
            m_connection->send(MessageType::Stop, encodeVariantMap(QVariantMap()));
        }
        if (m_process != nullptr && m_process->state() != QProcess::NotRunning)
        {
            if (!m_process->waitForFinished(qMax(100, timeoutMs)))
            {
                m_process->terminate();
                if (!m_process->waitForFinished(250))
                {
                    m_process->kill();
                    m_process->waitForFinished(1000);
                }
            }
        }
        finishStop(tr("VR host stopped."));
        return;
    }
    if (m_state == VrState::Stopping)
    {
        killProcessNow();
        finishStop(tr("VR host stopped."));
    }
    else if (m_state == VrState::Failed)
    {
        cleanupSession();
        refreshAvailability();
    }
}

void VrSupervisor::slotConnected()
{
    if (m_state == VrState::Starting)
        setState(VrState::Starting, tr("Connected; waiting for host handshake..."));
}

void VrSupervisor::slotDisconnected()
{
    if (m_state == VrState::Stopping)
    {
        if (m_process == nullptr || m_process->state() == QProcess::NotRunning)
            finishStop(tr("VR host stopped."));
        return;
    }
    if (m_state == VrState::Starting)
        failSession(tr("VR host disconnected before completing the handshake."));
    else if (m_state == VrState::Running)
        failSession(tr("VR host connection closed unexpectedly."));
}

void VrSupervisor::slotProtocolError(const QString &message)
{
    if (m_state == VrState::Starting || m_state == VrState::Running)
        failSession(tr("VR IPC error: %1").arg(message));
}

void VrSupervisor::slotFrameReceived(const Frame &frame)
{
    emit hostFrameReceived(frame);
    handleFrame(frame);
}

void VrSupervisor::sendWelcome()
{
    if (m_connection == nullptr)
        return;
    Welcome welcome;
    welcome.protocolVersion = kProtocolVersion;
    welcome.token = m_token;
    welcome.revision = m_context.revision;
    welcome.mode = m_context.mode;
    welcome.settings = m_settings.toVariantMap();
    welcome.cacheDir = m_context.cacheDir;
    welcome.assetHashes = m_context.assetHashes;
    welcome.animationEpochNs = m_animationEpochNs;
    welcome.mainIdentity = m_clientIdentity;
    m_connection->send(MessageType::Welcome, encodeWelcome(welcome));
    if (!m_context.sceneSnapshot.isEmpty())
        m_connection->send(MessageType::SceneSnapshot,
                           encodeSceneSnapshot(SceneSnapshotMessage{
                               m_context.revision, m_context.sceneSnapshot }));
}

void VrSupervisor::updatePassivePassthrough(const VrHostInfo &info)
{
    if (info.passthroughAlphaBlend)
    {
        m_hostInfo.passthroughReasonText = tr(
                    "Passthrough is available through the standard OpenXR alpha-blend layer.");
        m_passthroughEffective = true;
    }
    else if (info.passthroughFbLayer)
    {
        m_hostInfo.passthroughReasonText = tr(
                    "Passthrough is available through the Meta XR_FB_passthrough layer "
                    "(requires Meta developer mode on Windows Link; acceptance pending).");
        m_passthroughEffective = true;
    }
    else
    {
        m_passthroughEffective = false;
        const QString runtime = info.runtimeName.isEmpty() ? tr("the active OpenXR runtime")
                                                            : info.runtimeName;
        if (info.passthroughReason == QStringLiteral("runtimeUnavailable"))
            m_hostInfo.passthroughReasonText = tr(
                    "This OpenXR runtime (%1) is not available, so passthrough is disabled.").arg(runtime);
        else if (info.passthroughReason == QStringLiteral("sessionNotRunning"))
            m_hostInfo.passthroughReasonText = tr(
                    "Passthrough cannot be probed until the OpenXR session is running.");
        else if (info.passthroughReason == QStringLiteral("metaDeveloperRequired"))
            m_hostInfo.passthroughReasonText = tr(
                    "Meta Horizon Link offers passthrough to developer accounts only; see the setup guide.");
        else
            m_hostInfo.passthroughReasonText = tr(
                    "This OpenXR runtime (%1) does not offer passthrough.").arg(runtime);
    }
}

void VrSupervisor::handleFrame(const Frame &frame)
{
    if (!isHostToMain(frame.type))
    {
        slotProtocolError(tr("Received unexpected main-to-host message type %1 from host.")
                          .arg(QString::fromLatin1(messageTypeName(frame.type))));
        return;
    }
    QString error;
    switch (frame.type)
    {
    case MessageType::Hello:
    {
        Hello hello;
        if (!decodeHello(frame.payload, hello, &error))
        {
            slotProtocolError(error);
            return;
        }
        QString code, message;
        if (!validateHandshake(hello.protocolVersion, hello.token, m_token,
                               kProtocolVersion, &code, &message))
        {
            if (m_connection != nullptr)
            {
                FatalMessage fatal;
                fatal.code = code;
                fatal.message = message;
                m_connection->send(MessageType::Fatal, encodeFatal(fatal));
            }
            failSession(message);
            return;
        }
        VrHostInfo info;
        info.hostBuild = hello.hostBuild;
        info.platform = hello.platform;
        info.runtimeName = hello.runtimeName;
        info.runtimeVersion = hello.runtimeVersion;
        info.apiVersion = hello.apiVersion;
        info.gpu = hello.gpu;
        info.tier = hello.tier;
        info.extensions = hello.extensions;
        info.passthroughAlphaBlend = hello.passthroughAlphaBlend;
        info.passthroughFbLayer = hello.passthroughFbLayer;
        info.passthroughReason = hello.passthroughReason;
        info.hostPid = hello.hostPid;
        info.warnings = hello.warnings;
        m_hostInfo = info;
        updatePassivePassthrough(info);
        emit hostInfoChanged();
        sendWelcome();
        break;
    }
    case MessageType::Ready:
    case MessageType::State:
    {
        StateMessage state;
        if (!decodeState(frame.payload, state, &error))
        {
            slotProtocolError(error);
            return;
        }
        if (state.state == QStringLiteral("failed") || !state.errors.isEmpty())
        {
            QString reason = state.errors.isEmpty() ? tr("VR host reported a failure.")
                                                    : state.errors.join(QStringLiteral("; "));
            failSession(reason);
            return;
        }
        if (m_state == VrState::Stopping && state.state == QStringLiteral("stopping"))
            return;
        m_hostState = state.state;
        if (!state.tier.isEmpty())
            m_hostInfo.tier = state.tier;
        emit hostStateChanged(m_hostState);
        if (m_state == VrState::Starting &&
            (state.state == QStringLiteral("ready") || state.state == QStringLiteral("running")))
        {
            m_lastHeartbeatMs = nowMs();
            m_lastFrameChangeMs = m_lastHeartbeatMs;
            m_gotHeartbeat = false;
            setState(VrState::Running, tr("VR host ready."));
            emit hostReady();
        }
        break;
    }
    case MessageType::Heartbeat:
    {
        HeartbeatMessage hb;
        if (!decodeHeartbeat(frame.payload, hb, &error))
        {
            slotProtocolError(error);
            return;
        }
        const qint64 now = nowMs();
        m_lastHeartbeatMs = now;
        if (!m_gotHeartbeat)
        {
            m_gotHeartbeat = true;
            m_lastFrameChangeMs = now;
        }
        if (hb.frameNumber != m_lastFrameNumber)
        {
            m_lastFrameNumber = hb.frameNumber;
            m_lastFrameChangeMs = now;
        }
        if (m_connection != nullptr)
            m_connection->send(MessageType::Pong, encodePong(hb.frameNumber));
        break;
    }
    case MessageType::EditRequest:
    {
        EditRequestMessage request;
        if (!decodeEditRequest(frame.payload, request, &error))
        {
            slotProtocolError(error);
            return;
        }
        emit editRequestReceived(request);
        break;
    }
    case MessageType::Selection:
    {
        SelectionMessage selection;
        if (!decodeSelection(frame.payload, selection, &error))
        {
            slotProtocolError(error);
            return;
        }
        emit selectionReceived(selection);
        break;
    }
    case MessageType::UiEvent:
    {
        UiEventMessage event;
        if (!decodeUiEvent(frame.payload, event, &error))
        {
            slotProtocolError(error);
            return;
        }
        if (event.name == QStringLiteral("passthroughState"))
        {
            const bool enabled = event.data.value("enabled", false).toBool();
            if (!enabled)
            {
                m_passthroughEffective = false;
                const QString why = event.data.value("reason").toString();
                m_hostInfo.passthroughReasonText = why.isEmpty()
                        ? tr("Passthrough was lost during the session; VR continues opaque.")
                        : tr("Passthrough stopped (%1); VR continues opaque.").arg(why);
            }
            else
            {
                m_passthroughEffective = m_hostInfo.passthroughAlphaBlend ||
                        m_hostInfo.passthroughFbLayer;
            }
            emit hostInfoChanged();
        }
        emit uiEventReceived(event);
        break;
    }
    case MessageType::Diagnostics:
    {
        DiagnosticsMessage message;
        if (!decodeDiagnostics(frame.payload, message, &error))
        {
            slotProtocolError(error);
            return;
        }
        m_lastDiagnostics = message.text;
        emit diagnosticsReceived(message);
        break;
    }
    case MessageType::Fatal:
    {
        FatalMessage fatal;
        if (!decodeFatal(frame.payload, fatal, &error))
        {
            slotProtocolError(error);
            return;
        }
        failSession(tr("VR host failed (%1): %2").arg(fatal.code, fatal.message));
        break;
    }
    case MessageType::Bye:
    {
        ByeMessage bye;
        if (!decodeBye(frame.payload, bye, &error))
        {
            slotProtocolError(error);
            return;
        }
        if (m_state == VrState::Stopping || bye.reason == QStringLiteral("normal") ||
            bye.reason == QStringLiteral("user"))
            finishStop(bye.reason.isEmpty() ? tr("VR host stopped.") : bye.reason);
        else
            failSession(tr("VR host ended the session: %1").arg(bye.reason));
        break;
    }
    default:
        slotProtocolError(tr("Unhandled message type from host."));
        break;
    }
}

void VrSupervisor::slotStartupTimeout()
{
    if (m_state == VrState::Starting)
        failSession(tr("VR host did not complete the handshake within %1 ms.")
                    .arg(m_startupTimeoutMs));
}

void VrSupervisor::slotStopTimeout()
{
    if (m_state != VrState::Stopping)
        return;
    killProcessNow();
    finishStop(tr("VR host did not stop gracefully and was terminated."));
}

void VrSupervisor::slotWatchdog()
{
    if (m_state != VrState::Running)
        return;
    const qint64 now = nowMs();
    if (m_lastHeartbeatMs > 0 &&
        now - m_lastHeartbeatMs > qint64(m_heartbeatIntervalMs) * m_heartbeatMissLimit)
    {
        failSession(tr("VR host heartbeat timeout (no heartbeat for %1 ms).")
                    .arg(now - m_lastHeartbeatMs));
        return;
    }
    const bool renderingState = m_hostState.isEmpty() ||
            m_hostState == QStringLiteral("ready") ||
            m_hostState == QStringLiteral("running") ||
            m_hostState == QStringLiteral("synchronized") ||
            m_hostState == QStringLiteral("visible") ||
            m_hostState == QStringLiteral("focused");
    if (m_gotHeartbeat && renderingState &&
        now - m_lastFrameChangeMs > m_renderStallTimeoutMs)
    {
        failSession(tr("VR host render thread stopped producing frames for %1 ms.")
                    .arg(now - m_lastFrameChangeMs));
    }
}

void VrSupervisor::slotProcessError(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart)
        failSession(tr("Cannot start VR host executable %1.").arg(m_hostExecutable));
    else if (error == QProcess::Crashed && m_state == VrState::Running)
        failSession(tr("VR host crashed."));
}

void VrSupervisor::slotProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (m_process == nullptr)
        return;
    if (m_state == VrState::Starting)
    {
        failSession(tr("VR host exited before handshake (code %1, %2).")
                    .arg(exitCode)
                    .arg(exitStatus == QProcess::CrashExit ? tr("crashed") : tr("normal")));
    }
    else if (m_state == VrState::Running)
    {
        failSession(tr("VR host exited unexpectedly (code %1, %2).")
                    .arg(exitCode)
                    .arg(exitStatus == QProcess::CrashExit ? tr("crashed") : tr("normal")));
    }
    else if (m_state == VrState::Stopping)
    {
        finishStop(tr("VR host stopped."));
    }
}

void VrSupervisor::failSession(const QString &reason)
{
    m_lastError = reason;
    m_startupTimer->stop();
    m_stopTimer->stop();
    m_watchdogTimer->stop();
    killProcessNow();
    cleanupSession();
    setState(VrState::Failed, reason);
    emit failed(reason);
}

void VrSupervisor::killProcessNow()
{
    if (m_process == nullptr)
        return;
    m_process->disconnect(this);
    if (m_process->state() != QProcess::NotRunning)
    {
        m_process->terminate();
        if (!m_process->waitForFinished(400))
        {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
    }
    m_process->deleteLater();
    m_process = nullptr;
}

void VrSupervisor::cleanupSession()
{
    m_startupTimer->stop();
    m_stopTimer->stop();
    m_watchdogTimer->stop();
    m_liveTimer->stop();
    m_livePending = false;
    if (m_connection != nullptr)
    {
        m_connection->disconnect(this);
        m_connection->close();
        m_connection->deleteLater();
        m_connection = nullptr;
    }
    killProcessNow();
    m_gotHeartbeat = false;
    m_lastHeartbeatMs = 0;
    m_hostState.clear();
    m_pendingLiveBytes.clear();
}

void VrSupervisor::finishStop(const QString &reason)
{
    m_startupTimer->stop();
    m_stopTimer->stop();
    m_watchdogTimer->stop();
    if (m_process != nullptr)
    {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning)
        {
            if (!m_process->waitForFinished(250))
            {
                m_process->terminate();
                if (!m_process->waitForFinished(250))
                {
                    m_process->kill();
                    m_process->waitForFinished(500);
                }
            }
        }
        m_process->deleteLater();
        m_process = nullptr;
    }
    cleanupSession();
    const bool disable = m_disableAfterStop || !m_settings.enabled;
    m_disableAfterStop = false;
    m_passthroughEffective = false;
    if (disable)
        setState(VrState::Disabled, reason.isEmpty() ? tr("VR mode is disabled.") : reason);
    else
        setState(VrState::Available, reason);
    emit stopped();
}

void VrSupervisor::sendSceneSnapshot(quint64 revision, const QByteArray &sceneBytes)
{
    m_context.revision = revision;
    m_context.sceneSnapshot = sceneBytes;
    if (m_connection == nullptr || sceneBytes.size() > 64 * 1024 * 1024)
        return;
    if (m_state != VrState::Starting && m_state != VrState::Running)
        return;
    SceneSnapshotMessage message;
    message.revision = revision;
    message.sceneBytes = sceneBytes;
    m_connection->send(MessageType::SceneSnapshot, encodeSceneSnapshot(message));
}

void VrSupervisor::sendLiveState(quint64 sequence, int source, const QByteArray &liveBytes)
{
    m_pendingLiveSequence = sequence;
    m_pendingLiveSource = qBound(0, source, 2);
    m_pendingLiveBytes = liveBytes;
    m_livePending = true;
    if (!m_liveTimer->isActive())
        m_liveTimer->start(16);
}

void VrSupervisor::slotLiveFlush()
{
    if (!m_livePending || m_connection == nullptr)
        return;
    m_livePending = false;
    if (m_state != VrState::Starting && m_state != VrState::Running)
        return;
    LiveStateMessage message;
    message.sequence = m_pendingLiveSequence;
    message.source = m_pendingLiveSource;
    message.liveBytes = m_pendingLiveBytes;
    m_connection->send(MessageType::LiveState, encodeLiveState(message));
}

void VrSupervisor::sendSettings(const VrSettings &settings, int mode, bool recenter)
{
    if (m_connection == nullptr)
        return;
    SettingsMessage message;
    message.values = settings.toVariantMap();
    message.mode = mode;
    message.recenter = recenter;
    m_connection->send(MessageType::Settings, encodeSettings(message));
}

void VrSupervisor::sendEditResult(const EditResultMessage &result)
{
    if (m_connection != nullptr)
        m_connection->send(MessageType::EditResult, encodeEditResult(result));
}

void VrSupervisor::sendSelection(const SelectionMessage &selection)
{
    if (m_connection != nullptr)
        m_connection->send(MessageType::Selection, encodeSelection(selection));
}

void VrSupervisor::requestRecenter()
{
    if (m_state == VrState::Running)
        sendSettings(m_settings, m_context.mode, true);
}

void VrSupervisor::checkSetup()
{
    if (m_probeProcess != nullptr)
        return;
    if (m_probeExecutable.isEmpty() || !QFileInfo::exists(m_probeExecutable))
    {
        m_probeSummary = tr("VR setup check unavailable: qlcplus-vr-probe was not found.");
        emit probeFinished(false, m_probeSummary);
        return;
    }
    m_probeProcess = new QProcess(this);
    m_probeProcess->setProgram(m_probeExecutable);
    connect(m_probeProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &VrSupervisor::slotProbeFinished);
    connect(m_probeProcess, &QProcess::errorOccurred,
            this, &VrSupervisor::slotProbeError);
    m_probeTimer->disconnect();
    connect(m_probeTimer, &QTimer::timeout, this, [this]() {
        if (m_probeProcess != nullptr)
        {
            m_probeProcess->disconnect(this);
            m_probeProcess->kill();
            m_probeProcess->waitForFinished(500);
            m_probeProcess->deleteLater();
            m_probeProcess = nullptr;
        }
        m_probeSummary = tr("VR setup check timed out.");
        emit probeFinished(false, m_probeSummary);
    });
    m_probeTimer->start(8000);
    m_probeProcess->start();
}

void VrSupervisor::slotProbeFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    Q_UNUSED(exitCode)
    m_probeTimer->stop();
    if (m_probeProcess == nullptr)
        return;
    const QByteArray output = m_probeProcess->readAllStandardOutput();
    const QJsonDocument doc = QJsonDocument::fromJson(output);
    bool ok = false;
    if (exitStatus == QProcess::NormalExit && doc.isObject())
    {
        const QJsonObject obj = doc.object();
        const bool probeOk = obj.value("ok").toBool(false);
        if (!probeOk)
        {
            const QString error = obj.value("error").toString(tr("unknown error"));
            m_probeSummary = tr("VR setup is not ready: %1").arg(error);
        }
        else
        {
            const QString runtime = obj.value("runtimeName").toString(tr("OpenXR runtime"));
            const QString version = obj.value("runtimeVersion").toString();
            const bool headset = obj.value("headsetDetected").toBool(false);
            const QJsonObject pt = obj.value("passthroughExtensions").toObject();
            const bool fb = pt.value("XR_FB_passthrough").toBool(false);
            m_probeSummary = tr("OpenXR runtime: %1 %2\nHeadset detected: %3\nMeta passthrough extension: %4")
                    .arg(runtime, version, headset ? tr("yes") : tr("no"),
                         fb ? tr("present") : tr("not available"));
            ok = true;
        }
    }
    else
    {
        m_probeSummary = tr("VR setup check failed to run the probe tool.");
    }
    m_probeProcess->deleteLater();
    m_probeProcess = nullptr;
    emit probeFinished(ok, m_probeSummary);
}

void VrSupervisor::slotProbeError(QProcess::ProcessError error)
{
    if (error != QProcess::FailedToStart)
        return;
    m_probeTimer->stop();
    if (m_probeProcess != nullptr)
    {
        m_probeProcess->deleteLater();
        m_probeProcess = nullptr;
    }
    m_probeSummary = tr("VR setup check failed to start qlcplus-vr-probe.");
    emit probeFinished(false, m_probeSummary);
}

QString VrSupervisor::diagnosticsText() const
{
    QStringList lines;
    lines << QStringLiteral("QLC+ VR supervisor");
    lines << tr("State: %1 (%2)").arg(vrStateName(m_state), m_stateReason);
    lines << tr("Last error: %1").arg(m_lastError.isEmpty() ? tr("none") : m_lastError);
    lines << tr("Host executable: %1").arg(m_hostExecutable);
    lines << tr("Endpoint: %1").arg(m_endpoint.isEmpty() ? tr("not started") : m_endpoint);
    lines << tr("Host state: %1").arg(m_hostState.isEmpty() ? tr("n/a") : m_hostState);
    lines << tr("Host build: %1; platform: %2; PID: %3")
             .arg(m_hostInfo.hostBuild.isEmpty() ? tr("n/a") : m_hostInfo.hostBuild,
                  m_hostInfo.platform.isEmpty() ? tr("n/a") : m_hostInfo.platform)
             .arg(m_hostInfo.hostPid);
    lines << tr("OpenXR runtime: %1 %2 (API %3)")
             .arg(m_hostInfo.runtimeName.isEmpty() ? tr("unknown") : m_hostInfo.runtimeName,
                  m_hostInfo.runtimeVersion,
                  m_hostInfo.apiVersion);
    lines << tr("GPU: %1; proposed tier: %2")
             .arg(m_hostInfo.gpu.isEmpty() ? tr("unknown") : m_hostInfo.gpu,
                  m_hostInfo.tier.isEmpty() ? tr("auto") : m_hostInfo.tier);
    lines << tr("Passthrough: alphaBlend=%1 fbLayer=%2 reason=%3")
             .arg(m_hostInfo.passthroughAlphaBlend ? tr("yes") : tr("no"))
             .arg(m_hostInfo.passthroughFbLayer ? tr("yes") : tr("no"))
             .arg(m_hostInfo.passthroughReason.isEmpty() ? tr("none") : m_hostInfo.passthroughReason);
    if (!m_hostInfo.warnings.isEmpty())
        lines << tr("Host warnings: %1").arg(m_hostInfo.warnings.join(QStringLiteral("; ")));
    if (!m_lastDiagnostics.isEmpty())
        lines << m_lastDiagnostics;
    if (!m_lastStdErr.trimmed().isEmpty())
        lines << tr("Host stderr:\n%1").arg(m_lastStdErr.trimmed());
    return lines.join(QStringLiteral("\n"));
}

} // namespace vr
} // namespace preview3d
