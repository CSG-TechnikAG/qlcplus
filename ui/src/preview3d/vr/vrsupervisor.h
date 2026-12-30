/*
  Q Light Controller Plus
  vrsupervisor.h

  Main-application VR client state machine and host process supervisor.
  No Widgets types; all host interaction is asynchronous through QProcess and
  a local IPC endpoint.
*/

#ifndef VRSUPERVISOR_H
#define VRSUPERVISOR_H

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "vrsettings.h"
#include "vriipc.h"

class QTimer;

namespace preview3d
{
namespace vr
{

enum class VrState
{
    Unavailable = 0,
    Disabled,
    Available,
    Starting,
    Running,
    Stopping,
    Failed
};

QString vrStateName(VrState state);

struct VrHostInfo
{
    QString hostBuild;
    QString platform;
    QString runtimeName;
    QString runtimeVersion;
    QString apiVersion;
    QString gpu;
    QString tier;
    QStringList extensions;
    bool passthroughAlphaBlend = false;
    bool passthroughFbLayer = false;
    QString passthroughReason;
    QString passthroughReasonText;
    bool handTracking = false;
    bool controllerTracking = false;
    int hostPid = 0;
    QStringList warnings;
};

struct VrSessionContext
{
    quint64 revision = 0;
    int mode = 0;
    QByteArray sceneSnapshot;
    QStringList assetHashes;
    QString cacheDir;
    QString sessionNonce;
};

class VrSupervisor final : public QObject
{
    Q_OBJECT

public:
    explicit VrSupervisor(QObject *parent = nullptr);
    ~VrSupervisor() override;

    static bool buildSupportsVr();
    static QString defaultHostExecutable();
    static QString defaultProbeExecutable();

    void setHostExecutable(const QString &path);
    void setProbeExecutable(const QString &path);
    void setMockHost(bool on);
    void setSettings(const VrSettings &settings);
    VrSettings settings() const { return m_settings; }

    VrState state() const { return m_state; }
    QString stateReason() const { return m_stateReason; }
    QString stateText() const;
    QString lastError() const { return m_lastError; }
    const VrHostInfo &hostInfo() const { return m_hostInfo; }
    QString hostState() const { return m_hostState; }
    QString diagnosticsText() const;
    QString lastDiagnostics() const { return m_lastDiagnostics; }
    bool passthroughCurrentlyAvailable() const;
    void setPassthroughLost(bool lost) { m_passthroughEffective = !lost && (m_hostInfo.passthroughAlphaBlend || m_hostInfo.passthroughFbLayer); }
    QString passthroughExplanation() const;
    QString probeSummary() const { return m_probeSummary; }

    void setStartupTimeout(int ms) { m_startupTimeoutMs = qMax(50, ms); }
    void setHeartbeatInterval(int ms) { m_heartbeatIntervalMs = qMax(20, ms); }
    void setHeartbeatMissLimit(int limit) { m_heartbeatMissLimit = qMax(1, limit); }
    void setStopTimeout(int ms) { m_stopTimeoutMs = qMax(50, ms); }
    void setRenderStallTimeout(int ms) { m_renderStallTimeoutMs = qMax(100, ms); }

    void setSessionContext(const VrSessionContext &context);
    VrSessionContext sessionContext() const { return m_context; }
    void start();
    void stop();
    void stopAndWait(int timeoutMs = 2500);
    void sendSceneSnapshot(quint64 revision, const QByteArray &sceneBytes);
    void sendLiveState(quint64 sequence, int source, const QByteArray &liveBytes);
    void sendSettings(const VrSettings &settings, int mode, bool recenter = false);
    void sendEditResult(const EditResultMessage &result);
    void sendSelection(const SelectionMessage &selection);
    void requestRecenter();
    void checkSetup();

signals:
    void stateChanged(preview3d::vr::VrState state, const QString &reason);
    void hostInfoChanged();
    void hostStateChanged(const QString &state);
    void hostReady();
    void hostFrameReceived(const preview3d::vr::Frame &frame);
    void editRequestReceived(const preview3d::vr::EditRequestMessage &request);
    void selectionReceived(const preview3d::vr::SelectionMessage &selection);
    void uiEventReceived(const preview3d::vr::UiEventMessage &event);
    void diagnosticsReceived(const preview3d::vr::DiagnosticsMessage &message);
    void failed(const QString &reason);
    void stopped();
    void probeFinished(bool ok, const QString &summary);

private slots:
    void slotConnected();
    void slotDisconnected();
    void slotFrameReceived(const preview3d::vr::Frame &frame);
    void slotProtocolError(const QString &message);
    void slotProcessError(QProcess::ProcessError error);
    void slotProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void slotStartupTimeout();
    void slotStopTimeout();
    void slotWatchdog();
    void slotLiveFlush();
    void slotProbeFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void slotProbeError(QProcess::ProcessError error);

private:
    void refreshAvailability();
    void setState(VrState state, const QString &reason);
    void failSession(const QString &reason);
    void finishStop(const QString &reason = QString());
    void cleanupSession();
    void killProcessNow();
    void sendWelcome();
    void handleFrame(const Frame &frame);
    void updatePassivePassthrough(const VrHostInfo &info);
    QString generateNonce() const;
    QString generateToken() const;

    VrSettings m_settings;
    VrState m_state = VrState::Unavailable;
    QString m_stateReason;
    QString m_lastError;
    QString m_hostExecutable;
    QString m_probeExecutable;
    bool m_mockHost = false;
    VrSessionContext m_context;

    VrIpcConnection *m_connection = nullptr;
    QProcess *m_process = nullptr;
    QTimer *m_startupTimer = nullptr;
    QTimer *m_stopTimer = nullptr;
    QTimer *m_watchdogTimer = nullptr;
    QTimer *m_liveTimer = nullptr;
    QByteArray m_pendingLiveBytes;
    quint64 m_pendingLiveSequence = 0;
    int m_pendingLiveSource = 0;
    bool m_livePending = false;

    QString m_endpoint;
    QString m_token;
    QString m_clientIdentity;
    qint64 m_animationEpochNs = 0;
    QString m_hostState;
    VrHostInfo m_hostInfo;
    QString m_lastDiagnostics;
    QString m_lastStdErr;
    int m_startupTimeoutMs = 10000;
    int m_heartbeatIntervalMs = 1000;
    int m_heartbeatMissLimit = 3;
    int m_stopTimeoutMs = 2000;
    int m_renderStallTimeoutMs = 5000;
    qint64 m_lastHeartbeatMs = 0;
    qint64 m_lastFrameChangeMs = 0;
    quint64 m_lastFrameNumber = 0;
    bool m_gotHeartbeat = false;
    bool m_disableAfterStop = false;
    bool m_passthroughEffective = false;

    QProcess *m_probeProcess = nullptr;
    QTimer *m_probeTimer = nullptr;
    QString m_probeSummary;
};

} // namespace vr
} // namespace preview3d

#endif // VRSUPERVISOR_H
