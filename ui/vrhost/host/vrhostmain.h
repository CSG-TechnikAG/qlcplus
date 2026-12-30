/*
  Q Light Controller Plus
  vrhostmain.h

  Isolated VR host process: connects to the main app's local IPC endpoint,
  validates the session handshake, loads cached assets by hash, owns the
  render thread/backend and drives OpenXR/passthrough/Ui.
*/

#ifndef VRHOSTMAIN_H
#define VRHOSTMAIN_H

#include <QObject>
#include <QString>
#include <QVariantMap>

#include "vrsettings.h"
#include "vriipc.h"

class QTimer;
#include "hostrenderthread.h"

namespace preview3d
{
namespace vr
{

class HostMain final : public QObject
{
    Q_OBJECT

public:
    HostMain(const QString &endpoint, const QString &token,
             const QString &cacheDir, bool mockMode,
             const QString &mockFailure, const QString &mockPassthrough,
             QObject *parent = nullptr);
    ~HostMain() override;

    int run();

private slots:
    void slotConnected();
    void slotDisconnected();
    void slotFrameReceived(const preview3d::vr::Frame &frame);
    void slotProtocolError(const QString &message);
    void slotMainWatchdog();

private:
    void sendHello();
    void handleWelcome(const QByteArray &payload);
    void handleSceneSnapshot(const QByteArray &payload);
    void handleLiveState(const QByteArray &payload);
    void handleSettings(const QByteArray &payload);
    void handlePong(const QByteArray &payload);
    void startRenderThread();
    void sendState(const QString &state, const QStringList &errors = QStringList());
    void sendStateUpdate(const QString &state, const QStringList &warnings,
                         const QStringList &errors);
    void sendHeartbeat();
    void sendFatal(const QString &code, const QString &message, bool quit = true);
    void sendBye(const QString &reason);
    void loadAssetManifest(const QStringList &hashes);
    void quitSoon(int code, int delayMs = 0);

    VrIpcConnection *m_ipc = nullptr;
    HostRenderThread *m_renderThread = nullptr;
    QTimer *m_mainWatchdogTimer = nullptr;
    QString m_endpoint;
    QString m_token;
    QString m_cacheDir;
    bool m_mockMode = false;
    QString m_mockFailure;
    QString m_mockPassthrough;
    bool m_welcomeReceived = false;
    bool m_helloSent = false;
    bool m_renderRunning = false;
    QString m_sessionState = QStringLiteral("starting");
    QString m_tier = QStringLiteral("Raster");
    QString m_runtimeName;
    QString m_runtimeVersion;
    QString m_apiVersion;
    QString m_gpuName;
    QStringList m_extensions;
    QStringList m_warnings;
    bool m_passthroughAlphaBlend = false;
    bool m_passthroughFbLayer = false;
    QString m_passthroughReason;
    bool m_handTracking = false;
    bool m_controllerTracking = false;
    quint64 m_sceneRevision = 0;
    QByteArray m_sceneSnapshot;
    QVariantMap m_hostSettings;
    LiveStateMessage m_lastLive;
    quint64 m_frameNumber = 0;
    qint64 m_animationEpochNs = 0;
    qint64 m_lastPongMs = 0;
    bool m_pongSeen = false;
    int m_exitCode = 0;
    int m_sessionMode = 0;
};

} // namespace vr
} // namespace preview3d

#endif // VRHOSTMAIN_H
