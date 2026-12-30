/*
  Q Light Controller Plus
  vrlifecycle_test.cpp
*/

#include <QtTest>
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QFileInfo>

#include "vrlifecycle_test.h"
#include "vrsupervisor.h"
#include "vriipc.h"
#include "vrsettings.h"
#include "vrpassthrough.h"
#include "protocol/snapshotcodec.h"

using namespace preview3d;
using namespace preview3d::vr;

namespace
{

QString fakeHostPath()
{
#ifdef Q_OS_WIN
    return QCoreApplication::applicationDirPath() + QStringLiteral("/fakehost.exe");
#else
    return QCoreApplication::applicationDirPath() + QStringLiteral("/fakehost");
#endif
}

void setFakeEnv(const QString &mode, const QString &reportPath)
{
    qputenv("QLC_VR_FAKE_MODE", mode.toUtf8());
    if (!reportPath.isEmpty())
        qputenv("QLC_VR_FAKE_REPORT", reportPath.toUtf8());
    else
        qunsetenv("QLC_VR_FAKE_REPORT");
}

QJsonObject readReport(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(file.readAll()).object();
}

QByteArray testSceneBytes()
{
    Preview3DScene scene;
    scene.revision = 5;
    scene.room = RoomBounds{ -4, 4, -3, 3, -0.5, 4, 3, 2 };
    scene.lighting.ambientLevel = 0.2;
    return SceneSnapshotCodec::encode(scene);
}

QByteArray testLiveBytes()
{
    SceneLiveState live;
    live.sequence = 9;
    live.source = LiveSource::Operate;
    live.timeSeconds = 1.25;
    FixtureLiveState state;
    state.values = QByteArray(4, char(200));
    state.sequence = 9;
    state.source = LiveSource::Operate;
    live.fixtures.insert(12, state);
    return SceneSnapshotCodec::encodeLiveState(live);
}

} // namespace

void VrLifecycle_Test::settingsDefaultsAndRoundTrip()
{
    // without a name Windows has no place for the settings
    if (QCoreApplication::organizationName().isEmpty())
        QCoreApplication::setOrganizationName(QStringLiteral("qlcplus-test"));
    QSettings settings;
    const bool hadGroup = settings.childGroups().contains("preview3d");
    settings.remove("preview3d/vr");
    settings.sync();

    VrSettings s = VrSettings::load();
    QCOMPARE(s.enabled, false);
    QCOMPARE(s.passthroughBlend, 0.0);
    QCOMPARE(s.snapTurnDegrees, 30);
    QCOMPARE(s.comfortVignette, true);
    QCOMPARE(s.showBeams, true);
    QCOMPARE(s.renderScale, 1.0);
    QCOMPARE(s.qualityTier, QString("auto"));
    QCOMPARE(s.fpsTarget, 60);
    QVERIFY(s.panelDistance >= 1.0);

    s.enabled = true;
    s.passthroughBlend = 0.65;
    s.qualityTier = "rt-hw";
    s.renderScale = 0.85;
    s.snapTurnDegrees = 45;
    s.leftHanded = true;
    s.seatedMode = true;
    s.seatedOffset = 0.35;
    s.gridSnap = 0.5;
    s.angleSnap = 5;
    s.originX = 1.5;
    s.originY = -0.5;
    s.originYaw = 45.0;
    s.showBeams = false;
    s.fpsTarget = 120;
    s.save();
    const VrSettings loaded = VrSettings::load();
    QCOMPARE(loaded, s);
    QCOMPARE(loaded.passthroughBlend, 0.65);
    QCOMPARE(loaded.fpsTarget, 120);

    VrSettings bad;
    bad.passthroughBlend = 5.0;
    bad.renderScale = 99.0;
    bad.snapTurnDegrees = 17;
    bad.movementSpeed = -1.0;
    bad.gridSnap = 0.33;
    bad.angleSnap = 12;
    bad.fpsTarget = 55;
    bad.normalize();
    QCOMPARE(bad.passthroughBlend, 1.0);
    QCOMPARE(bad.renderScale, 2.0);
    QCOMPARE(bad.snapTurnDegrees, 30);
    QCOMPARE(bad.movementSpeed, 0.5);
    QCOMPARE(bad.gridSnap, 0.25);
    QCOMPARE(bad.angleSnap, 15);
    QCOMPARE(bad.fpsTarget, 60);
    VrSettings unlimited;
    unlimited.fpsTarget = 0;
    unlimited.normalize();
    QCOMPARE(unlimited.fpsTarget, 0);

    const VrSettings mapped = VrSettings::fromVariantMap(loaded.toVariantMap());
    QCOMPARE(mapped, loaded);

    settings.remove("preview3d/vr");
    settings.sync();
    Q_UNUSED(hadGroup);
}

void VrLifecycle_Test::ipcEndpointPermissions()
{
#if !defined(Q_OS_WIN)
    VrIpcConnection connection;
    const QString endpoint = QStringLiteral("qlcplus-vr-permtest-%1").arg(QCoreApplication::applicationPid());
    QString error;
    QVERIFY2(connection.listen(endpoint, &error), qPrintable(error));
    const QString path = connection.fullServerName();
    QVERIFY(!path.isEmpty());
    const QFileInfo info(path);
    QVERIFY(info.exists());
    const QFile::Permissions perms = info.permissions();
    QVERIFY(perms.testFlag(QFile::ReadOwner));
    QVERIFY(perms.testFlag(QFile::WriteOwner));
    QVERIFY(!perms.testFlag(QFile::ReadGroup));
    QVERIFY(!perms.testFlag(QFile::WriteGroup));
    QVERIFY(!perms.testFlag(QFile::ReadOther));
    QVERIFY(!perms.testFlag(QFile::WriteOther));
    connection.close();
    QFile::remove(path);
#else
    QSKIP("POSIX permissions are not applicable on Windows");
#endif
}

void VrLifecycle_Test::availabilityAndDisabledDefault()
{
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    VrSupervisor supervisor;
    QCOMPARE(supervisor.state(), VrState::Disabled);
    QVERIFY(!supervisor.hostInfo().passthroughAlphaBlend);
    QCOMPARE(supervisor.passthroughCurrentlyAvailable(), false);

    // Disabled means no process/host start at all.
    supervisor.setHostExecutable(QStringLiteral("/nonexistent/host"));
    supervisor.start();
    QCOMPARE(supervisor.state(), VrState::Disabled);

    VrSettings s;
    s.enabled = true;
    supervisor.setSettings(s);
    QCOMPARE(supervisor.state(), VrState::Available);

    s.enabled = false;
    supervisor.setSettings(s);
    QCOMPARE(supervisor.state(), VrState::Disabled);

    supervisor.setHostExecutable(fakeHostPath());
    supervisor.setSettings(s);
    QCOMPARE(supervisor.state(), VrState::Disabled);
}

void VrLifecycle_Test::normalStartSyncAndStop()
{
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString reportPath = dir.filePath("report.json");
    setFakeEnv("normal", reportPath);

    VrSupervisor supervisor;
    supervisor.setHostExecutable(fakeHostPath());
    VrSettings s;
    s.enabled = true;
    s.passthroughBlend = 0.4;
    supervisor.setSettings(s);

    VrSessionContext context;
    context.revision = 5;
    context.mode = 0;
    context.sceneSnapshot = testSceneBytes();
    context.cacheDir = dir.filePath("cache");
    supervisor.setSessionContext(context);

    QSignalSpy failedSpy(&supervisor, &VrSupervisor::failed);
    QSignalSpy readySpy(&supervisor, &VrSupervisor::hostReady);
    supervisor.start();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
    QCOMPARE(readySpy.count(), 1);
    QCOMPARE(supervisor.hostInfo().runtimeName, QString("FakeXR"));
    QCOMPARE(supervisor.hostInfo().tier, QString("Raster"));
    QVERIFY(supervisor.passthroughCurrentlyAvailable());
    QVERIFY(supervisor.passthroughExplanation().contains("alpha-blend"));

    supervisor.sendSceneSnapshot(6, testSceneBytes());
    supervisor.sendLiveState(9, int(LiveSource::Operate), testLiveBytes());
    QTest::qWait(120);
    supervisor.requestRecenter();

    supervisor.stop();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Available, 5000);
    QTest::qWait(100);
    QCOMPARE(failedSpy.count(), 0);

    const QJsonObject report = readReport(reportPath);
    QVERIFY(report.value("welcome").toBool());
    QVERIFY(report.value("snapshotCount").toInt() >= 2);
    QCOMPARE(report.value("lastRevision").toString().toULongLong(), quint64(6));
    QVERIFY(report.value("liveCount").toInt() >= 1);
    QCOMPARE(report.value("lastLiveSource").toInt(), int(LiveSource::Operate));
    QVERIFY(report.value("stopRequested").toBool());

    supervisor.setSettings(s);
    supervisor.start();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
    supervisor.stopAndWait(1000);
    QCOMPARE(supervisor.state(), VrState::Available);

    // Project/new/disabled setting stops an active host synchronously.
    supervisor.start();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
    s.enabled = false;
    supervisor.setSettings(s);
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Disabled, 5000);
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
}

void VrLifecycle_Test::failurePaths()
{
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VrSettings s;
    s.enabled = true;

    struct Case { QString mode; QString expect; };
    const QList<Case> cases = {
        { "crash-before-hello", "handshake" },
        { "crash-after-ready", "exited" },
        { "fatal-runtime", "runtimeUnavailable" },
        { "bad-token", "token" },
        { "bad-version", "version" }
    };
    for (const Case &c : cases)
    {
        setFakeEnv(c.mode, dir.filePath(c.mode + ".json"));
        VrSupervisor supervisor;
        supervisor.setHostExecutable(fakeHostPath());
        supervisor.setSettings(s);
        supervisor.setStartupTimeout(1500);
        QSignalSpy failedSpy(&supervisor, &VrSupervisor::failed);
        supervisor.start();
        QTRY_VERIFY_WITH_TIMEOUT(supervisor.state() == VrState::Failed, 3000);
        QVERIFY2(supervisor.lastError().contains(c.expect, Qt::CaseInsensitive),
                 qPrintable(QString("%1: %2").arg(c.mode, supervisor.lastError())));
        QVERIFY(failedSpy.count() >= 1);
        QVERIFY(supervisor.diagnosticsText().contains("State: Failed"));

        // Manual retry after fixing the failure mode works.
        setFakeEnv("normal", dir.filePath("retry.json"));
        supervisor.start();
        QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
        supervisor.stopAndWait(1000);
        QCOMPARE(supervisor.state(), VrState::Available);
    }
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
}

void VrLifecycle_Test::hangAndForcedStop()
{
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VrSettings s;
    s.enabled = true;

    {
        setFakeEnv("hang-startup", dir.filePath("hang-startup.json"));
        VrSupervisor supervisor;
        supervisor.setHostExecutable(fakeHostPath());
        supervisor.setSettings(s);
        supervisor.setStartupTimeout(150);
        supervisor.start();
        QTRY_VERIFY_WITH_TIMEOUT(supervisor.state() == VrState::Failed, 2000);
        QVERIFY2(supervisor.lastError().contains("handshake"),
                 qPrintable(supervisor.lastError()));
    }
    {
        setFakeEnv("hang-heartbeat", dir.filePath("hang-heartbeat.json"));
        VrSupervisor supervisor;
        supervisor.setHostExecutable(fakeHostPath());
        supervisor.setSettings(s);
        supervisor.setHeartbeatInterval(50);
        supervisor.setHeartbeatMissLimit(3);
        supervisor.start();
        QTRY_VERIFY_WITH_TIMEOUT(supervisor.state() == VrState::Failed, 3000);
        QVERIFY2(supervisor.lastError().contains("heartbeat"),
                 qPrintable(supervisor.lastError()));
    }
    {
        setFakeEnv("hang-render", dir.filePath("hang-render.json"));
        VrSupervisor supervisor;
        supervisor.setHostExecutable(fakeHostPath());
        supervisor.setSettings(s);
        supervisor.setHeartbeatInterval(50);
        supervisor.setHeartbeatMissLimit(10);
        supervisor.setRenderStallTimeout(250);
        supervisor.start();
        QTRY_VERIFY_WITH_TIMEOUT(supervisor.state() == VrState::Failed, 3000);
        QVERIFY2(supervisor.lastError().contains("frames"),
                 qPrintable(supervisor.lastError()));
    }
    {
        setFakeEnv("ignore-stop", dir.filePath("ignore-stop.json"));
        VrSupervisor supervisor;
        supervisor.setHostExecutable(fakeHostPath());
        supervisor.setSettings(s);
        supervisor.setStopTimeout(150);
        supervisor.start();
        QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
        QElapsedTimer timer;
        timer.start();
        supervisor.stop();
        QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Available, 3000);
        QVERIFY(timer.elapsed() >= 100);
        QVERIFY2(supervisor.stateReason().contains("terminated"),
                 qPrintable(supervisor.stateReason()));
    }
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
}

void VrLifecycle_Test::editRequestRoundTrip()
{
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString reportPath = dir.filePath("edit.json");
    setFakeEnv("edit-request", reportPath);
    VrSupervisor supervisor;
    supervisor.setHostExecutable(fakeHostPath());
    VrSettings s;
    s.enabled = true;
    supervisor.setSettings(s);
    QList<EditRequestMessage> requests;
    QObject::connect(&supervisor, &VrSupervisor::editRequestReceived,
                     [&](const EditRequestMessage &req) {
        requests << req;
        EditResultMessage result;
        result.transactionId = req.transactionId;
        result.accepted = true;
        result.code = 0;
        result.revision = req.baseRevision + 1;
        supervisor.sendEditResult(result);
    });
    supervisor.start();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(requests.size() >= 2, 3000);
    QCOMPARE(requests.first().transactionId, quint64(7));
    QCOMPARE(requests.first().commandType, QString("MoveTruss"));
    QCOMPARE(requests.first().params.value("id").toInt(), 3);
    QVERIFY(requests.first().params.value("delta").value<QVector3D>().x() > 0.99f);
    supervisor.stopAndWait(1000);
    QTest::qWait(50);
    const QJsonObject report = readReport(reportPath);
    QVERIFY(report.value("editResultSeen").toBool());
    QVERIFY(report.value("editAccepted").toBool());
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
}

void VrLifecycle_Test::setupProbe()
{
    qputenv("QLC_VR_FAKE_PROBE", "1");
    VrSupervisor supervisor;
    supervisor.setProbeExecutable(fakeHostPath());
    QSignalSpy spy(&supervisor, &VrSupervisor::probeFinished);
    supervisor.checkSetup();
    QVERIFY(spy.wait(3000));
    QVERIFY(spy.first().at(0).toBool());
    const QString summary = spy.first().at(1).toString();
    QVERIFY2(summary.contains("FakeXR"), qPrintable(summary));
    QVERIFY(summary.contains("Headset detected: yes"));
    QVERIFY(summary.contains("Hand tracking extension: present"));
    qunsetenv("QLC_VR_FAKE_PROBE");
}
void VrLifecycle_Test::passthroughCapabilityMatrix()
{
    QCOMPARE(effectivePassthroughBlend(0.65f, false), 0.0f);
    QCOMPARE(effectivePassthroughBlend(0.65f, true), 0.65f);
    QCOMPARE(effectivePassthroughBlend(5.0f, true), 1.0f);
    QCOMPARE(effectivePassthroughBlend(-1.0f, true), 0.0f);

    // Never both ways at once, and with each of them the headset has to look at
    // the alpha of our picture. Off means: a normal opaque picture.
    for (int i = 0; i < 4; ++i)
    {
        const bool alpha = i & 1, layer = i & 2;
        const PassthroughComposition off = passthroughComposition(alpha, layer, 0.0f);
        QVERIFY(!off.blendMode && !off.passthroughLayer && !off.sceneHasAlpha);
        const PassthroughComposition on = passthroughComposition(alpha, layer, 0.4f);
        QVERIFY(!(on.blendMode && on.passthroughLayer));
        QCOMPARE(on.blendMode, alpha);
        QCOMPARE(on.passthroughLayer, layer && !alpha);
        QCOMPARE(on.sceneHasAlpha, alpha || layer);
    }

    PassthroughCapability cap = passthroughCapabilityFromProbe(
                true, true, QStringLiteral("blendMode"), QStringLiteral("WiVRn"));
    QCOMPARE(cap.provider, PassthroughProvider::AlphaBlend);
    QVERIFY(cap.available());
    QVERIFY(cap.explanation().contains("alpha-blend"));

    cap = passthroughCapabilityFromProbe(false, true, QStringLiteral("fbLayer"),
                                         QStringLiteral("Meta"));
    QCOMPARE(cap.provider, PassthroughProvider::FbLayer);
    QVERIFY(cap.explanation().contains("developer mode"));

    const QStringList reasons{ "metaDeveloperRequired", "runtimeUnavailable",
                               "vulkanUnavailable", "sessionNotRunning",
                               "runtimeUnsupported", "sessionStateChanged" };
    for (const QString &reason : reasons)
    {
        cap = passthroughCapabilityFromProbe(false, false, reason, QStringLiteral("TestXR"));
        QVERIFY(!cap.available());
        QVERIFY2(!cap.explanation().isEmpty(), qPrintable(reason));
    }
    cap = passthroughCapabilityFromProbe(false, false, "metaDeveloperRequired", "Meta");
    QVERIFY(cap.explanation().contains("developer accounts"));
    cap = passthroughCapabilityFromProbe(false, false, "runtimeUnsupported", "SteamVR");
    QVERIFY(cap.explanation().contains("SteamVR"));
    cap = passthroughCapabilityFromProbe(false, false, "sessionStateChanged", "TestXR");
    QVERIFY(cap.explanation().contains("opaque"));
}

void VrLifecycle_Test::passthroughLossAndMockReasons()
{
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString reportPath = dir.filePath("lost.json");
    setFakeEnv("passthrough-lost", reportPath);
    VrSupervisor supervisor;
    supervisor.setHostExecutable(fakeHostPath());
    VrSettings s;
    s.enabled = true;
    s.passthroughBlend = 0.7;
    supervisor.setSettings(s);
    supervisor.setSessionContext(VrSessionContext{ 1, 0, testSceneBytes(), {}, dir.filePath("cache"), QString() });
    supervisor.start();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
    QVERIFY(supervisor.passthroughCurrentlyAvailable());
    QTRY_VERIFY_WITH_TIMEOUT(!supervisor.passthroughCurrentlyAvailable(), 3000);
    QVERIFY2(supervisor.passthroughExplanation().contains("opaque"),
             qPrintable(supervisor.passthroughExplanation()));
    QCOMPARE(supervisor.settings().passthroughBlend, 0.7);
    supervisor.stopAndWait(2000);
    QCOMPARE(supervisor.state(), VrState::Available);
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");

#if defined(QLC_VR_TEST_HOST_PATH)
    const QString hostPath = QString::fromUtf8(QLC_VR_TEST_HOST_PATH);
    if (!QFile::exists(hostPath))
        return;
    // Mock host reports every passthrough reason with the matching explanation.
    for (const QString &reason : { QStringLiteral("meta"), QStringLiteral("runtime"),
                                   QStringLiteral("vulkan"), QStringLiteral("session"),
                                   QStringLiteral("unsupported") })
    {
        qputenv("QLC_VR_MOCK_PASSTHROUGH", reason.toUtf8());
        VrSupervisor mock;
        mock.setHostExecutable(hostPath);
        mock.setMockHost(true);
        VrSettings ms;
        ms.enabled = true;
        ms.passthroughBlend = 0.25;
        mock.setSettings(ms);
        mock.setSessionContext(VrSessionContext{ 1, 0, testSceneBytes(), {}, dir.filePath("cache"), QString() });
        mock.start();
        QTRY_COMPARE_WITH_TIMEOUT(mock.state(), VrState::Running, 5000);
        QVERIFY2(!mock.passthroughCurrentlyAvailable(), qPrintable(reason));
        QVERIFY2(!mock.passthroughExplanation().isEmpty(), qPrintable(reason));
        if (reason == "meta")
            QVERIFY(mock.passthroughExplanation().contains("developer accounts"));
        if (reason == "unsupported")
            QVERIFY(mock.passthroughExplanation().contains("does not offer passthrough"));
        mock.stopAndWait(2000);
    }
    qputenv("QLC_VR_MOCK_PASSTHROUGH", "blend");
    {
        VrSupervisor mock;
        mock.setHostExecutable(hostPath);
        mock.setMockHost(true);
        VrSettings ms;
        ms.enabled = true;
        ms.passthroughBlend = 0.25;
        mock.setSettings(ms);
        mock.setSessionContext(VrSessionContext{ 1, 0, testSceneBytes(), {}, dir.filePath("cache"), QString() });
        mock.start();
        QTRY_COMPARE_WITH_TIMEOUT(mock.state(), VrState::Running, 5000);
        QVERIFY(mock.passthroughCurrentlyAvailable());
        QVERIFY(mock.passthroughExplanation().contains("alpha-blend"));
        mock.stopAndWait(2000);
    }
    qunsetenv("QLC_VR_MOCK_PASSTHROUGH");
#endif
}

void VrLifecycle_Test::mockHostSmoke()
{
#if defined(QLC_VR_TEST_HOST_PATH)
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    const QString hostPath = QString::fromUtf8(QLC_VR_TEST_HOST_PATH);
    if (!QFile::exists(hostPath))
        QSKIP("qlcplus-vr-host was not built");
    VrSupervisor supervisor;
    supervisor.setHostExecutable(hostPath);
    supervisor.setMockHost(true);
    VrSettings s;
    s.enabled = true;
    supervisor.setSettings(s);
    supervisor.setSessionContext(VrSessionContext{ 1, 0, testSceneBytes(), {}, QString(), QString() });
    supervisor.start();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 5000);
    QCOMPARE(supervisor.hostInfo().runtimeName, QString("Mock OpenXR"));
    supervisor.sendSceneSnapshot(2, testSceneBytes());
    supervisor.sendLiveState(1, int(LiveSource::DesignLivePreview), testLiveBytes());
    QTest::qWait(120);
    supervisor.stop();
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Available, 5000);
#else
    QSKIP("qlcplus-vr-host is not available in this build");
#endif
}
void VrLifecycle_Test::realHostFailureOrStart()
{
#if defined(QLC_VR_TEST_HOST_PATH)
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    const QString hostPath = QString::fromUtf8(QLC_VR_TEST_HOST_PATH);
    if (!QFile::exists(hostPath))
        QSKIP("qlcplus-vr-host was not built");
    VrSupervisor supervisor;
    supervisor.setHostExecutable(hostPath);
    supervisor.setMockHost(false);
    VrSettings s;
    s.enabled = true;
    supervisor.setSettings(s);
    supervisor.setStartupTimeout(5000);
    supervisor.setSessionContext(VrSessionContext{ 1, 0, testSceneBytes(), {}, QString(), QString() });
    supervisor.start();
    QTRY_VERIFY_WITH_TIMEOUT(supervisor.state() == VrState::Failed ||
                             supervisor.state() == VrState::Running, 7000);
    if (supervisor.state() == VrState::Running)
    {
        supervisor.stopAndWait(2000);
        QCOMPARE(supervisor.state(), VrState::Available);
    }
    else
    {
        // Without an active OpenXR runtime/headset the failure must be
        // structured and descriptive, never a crash or hang.
        QVERIFY2(!supervisor.lastError().isEmpty(), qPrintable(supervisor.diagnosticsText()));
        QVERIFY2(supervisor.diagnosticsText().contains("State: Failed"),
                 qPrintable(supervisor.diagnosticsText()));
    }
#else
    QSKIP("qlcplus-vr-host is not available in this build");
#endif
}
void VrLifecycle_Test::soakThirtyStartStopCycles()
{
    if (!VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    setFakeEnv("normal", dir.filePath("soak.json"));
    VrSupervisor supervisor;
    supervisor.setHostExecutable(fakeHostPath());
    VrSettings s;
    s.enabled = true;
    supervisor.setSettings(s);
    supervisor.setSessionContext(VrSessionContext{ 5, 0, testSceneBytes(), {}, dir.filePath("cache"), QString() });
    for (int i = 0; i < 30; ++i)
    {
        supervisor.start();
        QTRY_COMPARE_WITH_TIMEOUT(supervisor.state(), VrState::Running, 4000);
        supervisor.sendSceneSnapshot(quint64(6 + i), testSceneBytes());
        supervisor.sendLiveState(quint64(10 + i), i % 2 ? int(LiveSource::Operate)
                                                       : int(LiveSource::DesignLivePreview),
                                 testLiveBytes());
        supervisor.stopAndWait(800);
        QVERIFY2(supervisor.state() == VrState::Available,
                 qPrintable(QString("cycle %1: %2").arg(i).arg(supervisor.diagnosticsText())));
    }
    QVERIFY(QFile::exists(dir.filePath("soak.json")));
    const QJsonObject report = readReport(dir.filePath("soak.json"));
    QVERIFY(report.value("welcome").toBool());
    QVERIFY(report.value("stopRequested").toBool());
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
}
QTEST_MAIN(VrLifecycle_Test)
