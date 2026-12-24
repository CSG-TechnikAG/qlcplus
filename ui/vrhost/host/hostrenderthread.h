/*
  Q Light Controller Plus
  hostrenderthread.h

  Dedicated host render/interaction thread. IPC messages update a bounded
  scene store; the render thread evaluates the shared solver at the frame time,
  renders stereo eye images and owns OpenXR/presenter resources. In mock mode
  it runs without OpenXR/Vulkan and is used by CI.
*/

#ifndef HOSTRENDERTHREAD_H
#define HOSTRENDERTHREAD_H

#include <QByteArray>
#include <QMutex>
#include <QWaitCondition>
#include <QString>
#include <QStringList>
#include <QThread>
#include <atomic>

#include "vrsettings.h"

namespace preview3d
{
namespace vr
{

struct RenderCaps
{
    QString tier;
    QString gpu;
    QString runtimeName;
    QString runtimeVersion;
    QString apiVersion;
    QStringList extensions;
    QStringList warnings;
    bool passthroughAlphaBlend = false;
    bool passthroughFbLayer = false;
    QString passthroughReason;
};

class HostRenderThread final : public QThread
{
    Q_OBJECT

public:
    HostRenderThread(bool mockMode, const QString &mockFailure,
                     const QString &mockPassthrough, const QString &cacheDir,
                     QObject *parent = nullptr);
    ~HostRenderThread() override;

    void setSnapshot(const QByteArray &sceneBytes);
    void setLiveState(const QByteArray &liveBytes);
    void setSettings(const VrSettings &settings, int mode);
    void startSession();
    void requestStop();

signals:
    void initialized(const preview3d::vr::RenderCaps &caps);
    void failed(const QString &code, const QString &message);
    void heartbeat(quint64 frameNumber, double frameMs, double gpuMs, qint64 steadyNs);
    void stateChanged(const QString &state, const QStringList &warnings,
                      const QStringList &errors);
    void passthroughStateChanged(bool enabled, const QString &reason);
    void diagnosticsText(const QString &text);

protected:
    void run() override;

private:
    void runMock();
    void runOpenXr();

    bool m_mockMode = false;
    QString m_mockFailure;
    QString m_mockPassthrough;
    QString m_cacheDir;
    QMutex m_mutex;
    QByteArray m_sceneBytes;
    QByteArray m_liveBytes;
    bool m_sceneDirty = false;
    bool m_liveDirty = false;
    VrSettings m_settings;
    int m_mode = 0;
    std::atomic_bool m_stop{false};
    bool m_sessionStartRequested = false;
    QWaitCondition m_sessionWait;
};

} // namespace vr
} // namespace preview3d

Q_DECLARE_METATYPE(preview3d::vr::RenderCaps)

#endif // HOSTRENDERTHREAD_H
