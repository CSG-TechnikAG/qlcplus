/*
  Q Light Controller Plus
  fakehost - deterministic test double for the VR host process
*/

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QVector3D>
#include <csignal>

#include "protocol/vrprotocol.h"
#include "vriipc.h"

using namespace preview3d::vr;

namespace
{

struct Report
{
    bool welcome = false;
    int snapshotCount = 0;
    quint64 lastRevision = 0;
    int liveCount = 0;
    int lastLiveSource = -1;
    int settingsCount = 0;
    bool stopRequested = false;
    bool editResultSeen = false;
    bool editAccepted = false;
    QString mode;
    double lastPassthroughBlend = -1.0;
    bool lastLeftHanded = false;
    bool lastComfortVignette = true;
    bool lastShowBeams = true;
    QString lastQualityTier;
    QJsonArray modeHistory;
};

void writeReport(const QString &path, const Report &report, int exitCode)
{
    if (path.isEmpty())
        return;
    QJsonObject obj;
    obj["mode"] = report.mode;
    obj["welcome"] = report.welcome;
    obj["snapshotCount"] = report.snapshotCount;
    obj["lastRevision"] = QString::number(report.lastRevision);
    obj["liveCount"] = report.liveCount;
    obj["lastLiveSource"] = report.lastLiveSource;
    obj["settingsCount"] = report.settingsCount;
    obj["stopRequested"] = report.stopRequested;
    obj["editResultSeen"] = report.editResultSeen;
    obj["editAccepted"] = report.editAccepted;
    obj["lastPassthroughBlend"] = report.lastPassthroughBlend;
    obj["lastLeftHanded"] = report.lastLeftHanded;
    obj["lastComfortVignette"] = report.lastComfortVignette;
    obj["lastShowBeams"] = report.lastShowBeams;
    obj["lastQualityTier"] = report.lastQualityTier;
    obj["modeHistory"] = report.modeHistory;
    obj["exitCode"] = exitCode;
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        file.close();
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (qEnvironmentVariable("QLC_VR_FAKE_PROBE") == "1")
    {
        const char *json =
                "{\"ok\":true,\"probeVersion\":1,\"platform\":\"Fake\","
                "\"runtimeName\":\"FakeXR\",\"runtimeVersion\":\"2.0.0\","
                "\"headsetDetected\":true,"
                "\"handTracking\":true,"
                "\"passthroughExtensions\":{\"XR_FB_passthrough\":false}}\n";
        fputs(json, stdout);
        fflush(stdout);
        return 0;
    }

    QString endpoint, token, reportPath;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i)
    {
        if (args.at(i) == "--endpoint" && i + 1 < args.size()) endpoint = args.at(++i);
        else if (args.at(i) == "--token" && i + 1 < args.size()) token = args.at(++i);
        else if (args.at(i) == "--cache-dir" && i + 1 < args.size()) ++i;
    }
    const QString mode = qEnvironmentVariable("QLC_VR_FAKE_MODE", "normal");
    reportPath = qEnvironmentVariable("QLC_VR_FAKE_REPORT");
    if (mode == "ignore-stop")
    {
#if defined(Q_OS_UNIX)
        std::signal(SIGTERM, SIG_IGN);
#endif
    }

    Report report;
    report.mode = mode;
    VrIpcConnection ipc;
    QTimer heartbeat;
    heartbeat.setInterval(40);
    QTimer initTimer;

    auto finish = [&](int code) {
        writeReport(reportPath, report, code);
        QTimer::singleShot(10, &app, [&app, code]() { QCoreApplication::exit(code); });
    };

    QObject::connect(&heartbeat, &QTimer::timeout, [&]() {
        static quint64 frame = 0;
        if (mode != "hang-render")
            ++frame;
        HeartbeatMessage hb;
        hb.frameNumber = (mode == "hang-render") ? 0 : frame;
        hb.frameMs = 4.0;
        hb.gpuMs = 2.0;
        hb.steadyNs = steadyNowNs();
        ipc.send(MessageType::Heartbeat, encodeHeartbeat(hb));
    });

    QObject::connect(&ipc, &VrIpcConnection::connected, [&]() {
        if (mode == "hang-startup")
            return;
        if (mode == "crash-before-hello")
        {
            finish(3);
            return;
        }
        Hello hello;
        hello.protocolVersion = kProtocolVersion;
        hello.token = (mode == "bad-token") ? QStringLiteral("wrong-token") : token;
        if (mode == "bad-version")
            hello.protocolVersion = kProtocolVersion + 7;
        hello.hostBuild = "4.21-fake";
        hello.platform = "FakeOS";
        hello.runtimeName = "FakeXR";
        hello.runtimeVersion = "2.0.0";
        hello.apiVersion = "1.1.0";
        hello.extensions << "XR_KHR_vulkan_enable2";
        hello.passthroughAlphaBlend = true;
        hello.passthroughReason = "blendMode";
        hello.tier = "Raster";
        hello.gpu = "FakeGPU";
        hello.hostPid = int(QCoreApplication::applicationPid());
        ipc.send(MessageType::Hello, encodeHello(hello));
    });

    QObject::connect(&ipc, &VrIpcConnection::frameReceived, [&](const Frame &frame) {
        QString error;
        switch (frame.type)
        {
        case MessageType::Welcome:
        {
            Welcome welcome;
            if (!decodeWelcome(frame.payload, welcome, &error))
                break;
            report.welcome = true;
            if (mode == "fatal-runtime")
            {
                FatalMessage fatal;
                fatal.code = "runtimeUnavailable";
                fatal.message = "Fake runtime is not available";
                ipc.send(MessageType::Fatal, encodeFatal(fatal));
                QTimer::singleShot(100, [&]() { finish(6); });
                break;
            }
            StateMessage state;
            state.state = "running";
            state.tier = "Raster";
            state.renderScale = 1.0;
            state.frameMs = 4.0;
            state.gpuMs = 2.0;
            state.tracking = "valid";
            ipc.send(MessageType::Ready, encodeState(state));
            if (mode != "hang-heartbeat")
                heartbeat.start();
            if (mode == "crash-after-ready")
                QTimer::singleShot(80, [&]() { finish(4); });
            if (mode == "ui-mode")
            {
                QTimer::singleShot(40, [&]() {
                    UiEventMessage modeEvent;
                    modeEvent.name = "mode";
                    modeEvent.data = QVariantMap{{"operate", true}};
                    ipc.send(MessageType::UiEvent, encodeUiEvent(modeEvent));
                });
                QTimer::singleShot(140, [&]() {
                    UiEventMessage settingsEvent;
                    settingsEvent.name = "settings";
                    settingsEvent.data = QVariantMap{{"comfortVignette", false}};
                    ipc.send(MessageType::UiEvent, encodeUiEvent(settingsEvent));
                });
            }
            if (mode == "ui-events")
            {
                QTimer::singleShot(40, [&]() {
                    UiEventMessage ambient;
                    ambient.name = "ambient";
                    ambient.data = QVariantMap{{"value", 0.42}};
                    ipc.send(MessageType::UiEvent, encodeUiEvent(ambient));
                    UiEventMessage preview;
                    preview.name = "livePreview";
                    preview.data = QVariantMap{{"enabled", true}};
                    ipc.send(MessageType::UiEvent, encodeUiEvent(preview));
                    UiEventMessage passthrough;
                    passthrough.name = "passthrough";
                    passthrough.data = QVariantMap{{"value", 0.35}};
                    ipc.send(MessageType::UiEvent, encodeUiEvent(passthrough));
                    UiEventMessage settingsEvent;
                    settingsEvent.name = "settings";
                    settingsEvent.data = QVariantMap{{"leftHanded", true},
                                                     {"comfortVignette", false},
                                                     {"showBeams", false},
                                                     {"qualityTier", "raster"},
                                                     {"gridSnap", 0.5}};
                    ipc.send(MessageType::UiEvent, encodeUiEvent(settingsEvent));
                });
            }
            if (mode == "passthrough-lost")
            {
                // late enough for the test to see it running before
                QTimer::singleShot(500, [&]() {
                    UiEventMessage event;
                    event.name = "passthroughState";
                    event.data = QVariantMap{{"enabled", false},
                                             {"reason", "sessionStateChanged"}};
                    ipc.send(MessageType::UiEvent, encodeUiEvent(event));
                });
            }
            if (mode == "edit-request")
            {
                EditRequestMessage req;
                req.transactionId = 7;
                req.baseRevision = welcome.revision;
                req.commandType = "MoveTruss";
                req.params = QVariantMap{{"id", 3}, {"delta", QVector3D(1, 0, 0)}};
                ipc.send(MessageType::EditRequest, encodeEditRequest(req));
                QTimer::singleShot(80, [&, req]() {
                    ipc.send(MessageType::EditRequest, encodeEditRequest(req));
                });
            }
            break;
        }
        case MessageType::SceneSnapshot:
        {
            SceneSnapshotMessage msg;
            if (decodeSceneSnapshot(frame.payload, msg, &error))
            {
                ++report.snapshotCount;
                report.lastRevision = msg.revision;
            }
            break;
        }
        case MessageType::LiveState:
        {
            LiveStateMessage msg;
            if (decodeLiveState(frame.payload, msg, &error))
            {
                ++report.liveCount;
                report.lastLiveSource = msg.source;
            }
            break;
        }
        case MessageType::EditResult:
        {
            EditResultMessage result;
            if (decodeEditResult(frame.payload, result, &error))
            {
                report.editResultSeen = true;
                report.editAccepted = result.accepted;
            }
            break;
        }
        case MessageType::Settings:
        {
            SettingsMessage msg;
            if (decodeSettings(frame.payload, msg, &error))
            {
                if (!msg.stop)
                {
                    ++report.settingsCount;
                    report.lastPassthroughBlend = msg.values.value("passthroughBlend", -1.0).toDouble();
                    report.lastLeftHanded = msg.values.value("leftHanded", false).toBool();
                    report.lastComfortVignette = msg.values.value("comfortVignette", true).toBool();
                    report.lastShowBeams = msg.values.value("showBeams", true).toBool();
                    report.lastQualityTier = msg.values.value("qualityTier").toString();
                    if (msg.mode >= 0)
                        report.modeHistory.append(msg.mode);
                }
                if (msg.stop)
                {
                    report.stopRequested = true;
                    if (mode == "ignore-stop")
                        break;
                    ByeMessage bye;
                    bye.reason = "normal";
                    ipc.send(MessageType::Bye, encodeBye(bye));
                    finish(0);
                }
            }
            break;
        }
        case MessageType::Stop:
        {
            report.stopRequested = true;
            if (mode == "ignore-stop")
                break;
            ByeMessage bye;
            bye.reason = "normal";
            ipc.send(MessageType::Bye, encodeBye(bye));
            finish(0);
            break;
        }
        case MessageType::Pong:
        {
            quint64 seq = 0;
            decodePong(frame.payload, seq, &error);
            break;
        }
        default:
            break;
        }
    });

    QObject::connect(&ipc, &VrIpcConnection::protocolError, [&](const QString &) {});
    QObject::connect(&ipc, &VrIpcConnection::disconnected, [&]() { finish(0); });

    ipc.connectToServer(endpoint);
    const int rc = app.exec();
    writeReport(reportPath, report, rc);
    return rc;
}
