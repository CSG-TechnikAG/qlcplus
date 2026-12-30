/*
  Q Light Controller Plus
  vrruntime_test.cpp

  VR_PICTURES=<folder> keeps what the lenses showed.
*/

#include <QtTest>
#include <QGuiApplication>
#include <QImage>
#include <QLibrary>
#include <QTemporaryDir>
#include <QtMath>

#include "vrruntime_test.h"
#include "fakexr.h"
#include "testhand.h"
#include "host/hostrenderthread.h"
#include "protocol/snapshotcodec.h"
#include "scene/preview3dscene.h"
#include "vulkanrenderer.h"

using namespace preview3d;
using namespace preview3d::vr;

namespace
{

FakeXrState *headset = nullptr;

/** from the axes of QLC+ (x right, y forward, z up) to those of OpenXR */
void place(float out[3], const QVector3D &p)
{
    out[0] = p.x();
    out[1] = p.z();
    out[2] = -p.y();
}

FakeXrPose pose(const QVector3D &pos, const QQuaternion &rot = QQuaternion())
{
    FakeXrPose p;
    place(p.pos, pos);
    p.rot[0] = rot.x();
    p.rot[1] = rot.z();
    p.rot[2] = -rot.y();
    p.rot[3] = rot.scalar();
    return p;
}

QQuaternion lookingAt(const QVector3D &direction)
{
    return QQuaternion::fromDirection(-direction.normalized(), QVector3D(0, 0, 1)) *
           QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), -90.0f);
}

FixtureDescriptor descriptor(quint32 id, bool hazer)
{
    FixtureDescriptor d;
    d.fixtureId = id;
    d.fixtureType = hazer ? FixtureType::Hazer : FixtureType::MovingHead;
    d.visualType = hazer ? FixtureVisualType::Smoke : FixtureVisualType::MovingHead;
    d.isHazer = d.isSmoke = hazer;
    d.lensMinDeg = d.lensMaxDeg = 14.0;
    d.headCount = 1;
    d.powerWatts = 250.0;
    ChannelDescriptor c;
    c.name = "Dimmer";
    c.group = ChannelGroup::Intensity;
    c.preset = ChannelPreset::IntensityMasterDimmer;
    d.channels << c;
    c = ChannelDescriptor();
    c.group = ChannelGroup::Colour;
    for (ChannelColour colour : { ChannelColour::Red, ChannelColour::Green, ChannelColour::Blue })
    {
        c.colour = colour;
        d.channels << c;
    }
    FixtureHeadDescriptor head;
    head.channels = { 0, 1, 2, 3 };
    head.intensityMsb = 0;
    head.rgb = { 1, 2, 3 };
    d.heads << head;
    return d;
}

/** Decks of 6 x 4 m, two trusses, eight heads, a hazer and a display at the back. */
Preview3DScene stage(SceneLiveState &live)
{
    Preview3DScene scene;
    scene.revision = 1;
    scene.room = RoomBounds{ -3, 9, -2, 10, -0.6, 5.0, 6.0, 4.0 };
    scene.lighting.ambientLevel = 0.04;
    scene.gridVisible = false;
    for (int i = 0; i < 2; ++i)
    {
        TrussPiece t;
        t.id = i + 1;
        t.type = t.profile = TrussType::Box;
        t.length = 6.0;
        t.width = t.height = 0.3;
        t.bayLength = 0.5;
        t.pos = QVector3D(3.0f, i == 0 ? 0.6f : 3.6f, 3.6f);
        scene.trusses << t;
    }
    live.sequence = 1;
    live.source = LiveSource::Operate;
    const int colours[4][3] = { { 20, 150, 255 }, { 255, 30, 120 }, { 255, 130, 10 }, { 120, 40, 255 } };
    for (int i = 0; i < 9; ++i)
    {
        const bool hazer = i == 8;
        FixturePlacement p;
        p.key = FixturePlacementKey{ quint32(i + 1), 0, 0 };
        p.name = hazer ? QString("Hazer") : QString("Head %1").arg(i + 1);
        p.placed = p.visible = true;
        p.pos = hazer ? QVector3D(5.6f, 0.4f, 0.15f)
                      : QVector3D(0.75f + 1.5f * (i % 4), i < 4 ? 0.6f : 3.6f, 3.25f);
        p.pitch = i < 4 ? -55.0 : -100.0;
        p.yaw = (i % 4 - 1.5) * (i < 4 ? 16.0 : -14.0);
        p.size = QVector3D(0.3f, 0.3f, 0.35f);
        p.beamDeg = 14.0;
        p.visualType = hazer ? FixtureVisualType::Smoke : FixtureVisualType::MovingHead;
        p.hazer = hazer;
        p.hasLight = !hazer;
        scene.placements << p;
        scene.descriptors << descriptor(p.key.fixtureId, hazer);
        FixtureLiveState values;
        values.source = LiveSource::Operate;
        values.values = QByteArray(4, char(255));
        for (int c = 0; c < 3; ++c)
            values.values[c + 1] = char(colours[i % 4][c]);
        live.fixtures.insert(p.key.fixtureId, values);
    }
    ScreenDesc screen;
    screen.id = 1;
    screen.pos = QVector3D(3.0f, 0.1f, 1.9f);
    scene.screens << screen;
    scene.screensEnabled = true;
    scene.screenPicture = QImage(320, 180, QImage::Format_RGB32);
    for (int y = 0; y < 180; ++y)
        for (int x = 0; x < 320; ++x)
        {
            const double r = std::hypot(x - 160.0, y - 90.0);
            scene.screenPicture.setPixelColor(x, y, QColor::fromHsv(int(r * 2) % 360, 230, int(120 + 120 * qSin(r * 0.16))));
        }
    return scene;
}

/** The host with everything it sends, from its start to its end. */
struct Host
{
    explicit Host(double passthrough = 0.0, const QString &tier = QStringLiteral("auto")) : thread(false, QString(), QString(), cache.path())
    {
        settings.originY = 5.4;             // in front of the stage, looking at it
        settings.originYaw = 180.0;
        settings.passthroughBlend = passthrough;
        settings.qualityTier = tier;
        settings.comfortVignette = false;
        settings.smoothTurn = true;
        QObject::connect(&thread, &HostRenderThread::failed, &thread, [this](const QString &code, const QString &text) {
            QMutexLocker locker(&mutex);
            error = code + ": " + text; }, Qt::DirectConnection);
        QObject::connect(&thread, &HostRenderThread::uiEvent, &thread, [this](const QString &name, const QVariantMap &data) {
            QMutexLocker locker(&mutex);
            events << name + (data.isEmpty() ? QString() : "=" + data.first().toString()); }, Qt::DirectConnection);
        QObject::connect(&thread, &HostRenderThread::heartbeat, &thread, [this](quint64, double frame, double gpu) {
            QMutexLocker locker(&mutex);
            frameMs = frame;
            gpuMs = gpu; }, Qt::DirectConnection);
        QObject::connect(&thread, &HostRenderThread::passthroughStateChanged, &thread, [this](bool on) {
            QMutexLocker locker(&mutex);
            events << (on ? "passthrough on" : "passthrough off"); }, Qt::DirectConnection);
        QObject::connect(&thread, &HostRenderThread::selectionChanged, &thread, [this](int type, int id) {
            QMutexLocker locker(&mutex);
            events << QString("selected %1 %2").arg(type).arg(id); }, Qt::DirectConnection);
        SceneLiveState live;
        thread.setSnapshot(SceneSnapshotCodec::encode(stage(live)));
        thread.setLiveState(SceneSnapshotCodec::encodeLiveState(live));
        thread.setSettings(settings, 0);
        thread.start();
        thread.startSession();
    }
    ~Host()
    {
        qInfo() << "frame" << frameMs << "ms, graphics card" << gpuMs << "ms";
        thread.requestStop();
        thread.wait(20000);
    }
    QString problem()
    {
        QMutexLocker locker(&mutex);
        return error;
    }
    bool happened(const QString &event)
    {
        QMutexLocker locker(&mutex);
        return events.contains(event);
    }
    QString all()
    {
        QMutexLocker locker(&mutex);
        return events.join(", ");
    }
    void blend(double value)
    {
        settings.passthroughBlend = value;
        thread.setSettings(settings, 0);
    }

    QTemporaryDir cache;
    HostRenderThread thread;
    VrSettings settings;
    QMutex mutex;
    QString error;
    QStringList events;
    double frameMs = 0.0, gpuMs = 0.0;
};

bool waitFrames(Host &host, int count)
{
    quint64 from = 0;
    {
        std::lock_guard<std::mutex> guard(headset->lock);
        from = headset->frames;
    }
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 30000 && host.problem().isEmpty())
    {
        QThread::msleep(5);
        std::lock_guard<std::mutex> guard(headset->lock);
        if (headset->frames >= from + quint64(count))
            return true;
    }
    return false;
}

QImage look(Host &host, const QString &name, int eye = 0)
{
    {
        std::lock_guard<std::mutex> guard(headset->lock);
        headset->capture = true;
    }
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 30000 && host.problem().isEmpty())
    {
        QThread::msleep(5);
        std::lock_guard<std::mutex> guard(headset->lock);
        if (headset->capture)
            continue;
        const QImage image = QImage(headset->eyes[eye].data(), headset->width, headset->height, headset->width * 4,
                                    QImage::Format_RGBA8888).copy();
        const QString folder = qEnvironmentVariable("VR_PICTURES");
        if (!folder.isEmpty())
            image.save(QString("%1/xr_%2.png").arg(folder, name));
        return image;
    }
    return QImage();
}

/** Share of the points that clearly differ, percent. */
double difference(const QImage &a, const QImage &b, int limit = 40)
{
    if (a.size() != b.size() || a.isNull())
        return 100.0;
    int changed = 0, all = 0;
    for (int y = 0; y < a.height(); y += 2)
        for (int x = 0; x < a.width(); x += 2, ++all)
        {
            const QColor p = a.pixelColor(x, y), q = b.pixelColor(x, y);
            if (qAbs(p.red() - q.red()) + qAbs(p.green() - q.green()) + qAbs(p.blue() - q.blue()) > limit)
                ++changed;
        }
    return changed * 100.0 / qMax(1, all);
}

double brightness(const QImage &image, const QRect &part)
{
    double sum = 0.0;
    for (int y = part.top(); y <= part.bottom(); ++y)
        for (int x = part.left(); x <= part.right(); ++x)
            sum += qGray(image.pixel(x, y));
    return sum / (part.width() * part.height());
}

void setHead(const QVector3D &pos, double yaw = 0.0, double pitch = 0.0)
{
    std::lock_guard<std::mutex> guard(headset->lock);
    headset->head = pose(pos, QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw)) *
                              QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), float(pitch)));
}

void setController(int hand, const QVector3D &pos, const QVector3D &target)
{
    std::lock_guard<std::mutex> guard(headset->lock);
    FakeXrController &c = headset->controllers[hand];
    c.active = true;
    const QQuaternion aim = lookingAt(target - pos);
    c.aim = pose(pos, aim);
    c.grip = pose(pos - aim.rotatedVector(QVector3D(0, 0.04f, 0.02f)),
                  aim * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), 40.0f));
}

void setHand(int hand, const TestHand &h)
{
    std::lock_guard<std::mutex> guard(headset->lock);
    FakeXrHand &out = headset->hands[hand];
    out.active = true;
    for (int i = 0; i < 26; ++i)
    {
        place(out.joints[i], h.pos[i]);
        out.joints[i][3] = h.radius[i];
    }
}

/** Everything back to a user who just stands there with empty hands. */
void newUser(bool alphaBlend, bool layer)
{
    std::lock_guard<std::mutex> guard(headset->lock);
    headset->alphaBlend = alphaBlend;
    headset->passthroughLayer = layer;
    headset->head = pose(QVector3D(0, 0, 1.65f));
    for (int i = 0; i < 2; ++i)
    {
        headset->controllers[i] = FakeXrController();
        headset->hands[i] = FakeXrHand();
    }
    headset->plainDevice = false;
    headset->mistakes.clear();
}

QString mistakes()
{
    std::lock_guard<std::mutex> guard(headset->lock);
    QStringList list;
    for (const std::string &text : headset->mistakes)
        list << QString::fromStdString(text);
    return list.join("; ");
}

/** Where the button "Operate" hangs: upper right of the view. */
QVector3D operateButton(const Host &host, double reach = 1.0)
{
    const QVector3D ahead = QVector3D(0, 1, float(qTan(0.80) - qTan(0.86)) * 0.5f).normalized();
    const QVector3D right(1, 0, 0), up = QVector3D::crossProduct(right, ahead);
    const float dist = float(qMax(0.75, qMax(0.9, host.settings.panelDistance) * 0.85) * reach);
    const QVector3D panel = ahead * dist + right * (0.52f * dist) + up * (0.50f * dist);
    // the panel is turned to the user
    return QVector3D(0, 0, 1.65f) + panel +
           QVector3D::crossProduct(panel.normalized(), QVector3D(0, 0, 1)).normalized() * (0.09f * float(reach));
}

} // namespace

void VrRuntime_Test::initTestCase()
{
    if (!Preview3DVulkanRenderer::isSupported())
        QSKIP("Vulkan is not available on this host");
    static QTemporaryDir folder;
    QFile manifest(folder.filePath("fakexr.json"));
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    manifest.write(QString("{\"file_format_version\":\"1.0.0\",\"runtime\":{\"name\":\"test\",\"library_path\":\"%1\"}}")
                   .arg(QDir::fromNativeSeparators(QStringLiteral(FAKEXR_LIBRARY))).toUtf8());
    manifest.close();
    qputenv("XR_RUNTIME_JSON", QDir::toNativeSeparators(manifest.fileName()).toLocal8Bit());
    QLibrary library(QStringLiteral(FAKEXR_LIBRARY));
    QVERIFY2(library.load(), qPrintable(library.errorString()));
    const auto function = reinterpret_cast<FakeXrStateFunction>(library.resolve("fakeXrState"));
    QVERIFY(function != nullptr);
    headset = function();
}

void VrRuntime_Test::sceneControllersAndPanels()
{
    newUser(true, false);
    Host host;
    QVERIFY2(waitFrames(host, 90), qPrintable(host.problem()));      // the haze needs a moment
    const QImage left = look(host, "stage"), right = look(host, "stage_right", 1);
    QVERIFY2(!left.isNull(), qPrintable(host.problem()));
    // both eyes see a lit stage, from slightly different places
    const QRect middle(240, 240, 480, 480);
    QVERIFY2(brightness(left, middle) > 12.0, qPrintable(QString::number(brightness(left, middle))));
    QVERIFY(qAbs(brightness(left, middle) - brightness(right, middle)) < brightness(left, middle) * 0.35);
    QVERIFY(difference(left, right) > 1.0);

    // controllers appear, and pointing with the trigger works
    const QVector3D at(0.22f, 0.30f, 1.25f);
    setController(1, at, QVector3D(0.3f, 4.0f, 1.4f));
    setController(0, QVector3D(-0.22f, 0.30f, 1.25f), QVector3D(-0.6f, 4.0f, 0.4f));
    QVERIFY(waitFrames(host, 20));
    const QImage withControllers = look(host, "controllers");
    QVERIFY2(difference(withControllers, left) > 0.4, qPrintable(QString::number(difference(withControllers, left))));
    setController(1, at, operateButton(host));
    QVERIFY(waitFrames(host, 40));
    look(host, "controllers_button");
    headset->controllers[1].trigger = 1.0f;
    QVERIFY(waitFrames(host, 12));
    headset->controllers[1].trigger = 0.0f;
    QVERIFY(waitFrames(host, 12));
    QVERIFY2(host.happened("mode=true"), qPrintable(host.all()));

    // The panels hang still while one looks around, and follow a real turn.
    headset->controllers[0].menu = true;
    QVERIFY(waitFrames(host, 5));
    headset->controllers[0].menu = false;
    QVERIFY(waitFrames(host, 60));
    const QImage menu = look(host, "menu");
    setHead(QVector3D(0, 0, 1.65f), 16.0);
    QVERIFY(waitFrames(host, 30));
    // a panel that sticks to the head would be at the same place in both pictures
    const QImage aside = look(host, "menu_aside");
    const QRect panel(380, 200, 200, 300);
    QVERIFY(difference(menu.copy(panel), aside.copy(panel)) > 15.0);
    setHead(QVector3D(0, 0, 1.65f));
    // the thumbstick moves one towards the stage
    headset->controllers[0].stick[1] = 1.0f;
    QVERIFY(waitFrames(host, 60));
    headset->controllers[0].stick[1] = 0.0f;
    QVERIFY(waitFrames(host, 20));
    look(host, "closer");
    QVERIFY2(host.problem().isEmpty(), qPrintable(host.problem()));
    QCOMPARE(mistakes(), QString());
    QCOMPARE(headset->blendMode, 1);        // opaque
    QVERIFY(!headset->sceneUsesAlpha);
}

void VrRuntime_Test::handsPointPressAndMove()
{
    newUser(true, false);
    // The controllers lie on a table: their last pose is still valid.
    setController(1, QVector3D(0.8f, 0.5f, 0.8f), QVector3D(0.8f, 3, 0.8f));
    setController(0, QVector3D(-0.8f, 0.5f, 0.8f), QVector3D(-0.8f, 3, 0.8f));
    headset->controllers[0].active = headset->controllers[1].active = false;
    Host host;
    const QVector3D ahead(0, 1, 0.25f), down(0, 0.25f, -1);
    const QVector3D leftWrist(-0.20f, 0.26f, 1.30f), rightWrist(0.20f, 0.26f, 1.30f);
    QVERIFY2(waitFrames(host, 90), qPrintable(host.problem()));
    const QImage without = look(host, "hands_none");
    setHand(0, makeTestHand(true, leftWrist, ahead, down));
    setHand(1, makeTestHand(false, rightWrist, ahead, down));
    QVERIFY(waitFrames(host, 60));
    const QImage open = look(host, "hands");
    QVERIFY2(difference(open, without) > 2.0, qPrintable(QString::number(difference(open, without))));

    // A finger presses a button by touching it.
    const QVector3D button = operateButton(host, 0.72);
    const QVector3D poke = QVector3D(0.30f, 1.0f, 0.24f).normalized();
    auto finger = [&](float distance) {
        TestHand h = makeTestHand(false, QVector3D(), poke, down, 0.9f, 0.0f, 0.02f);
        return makeTestHand(false, button - poke * distance - h.pos[10], poke, down, 0.9f, 0.0f, 0.02f);
    };
    for (float d = 0.10f; d > -0.02f; d -= 0.01f)
    {
        setHand(1, finger(d));
        QVERIFY(waitFrames(host, 2));
        if (d > 0.015f && d < 0.025f)
            look(host, "hands_poke");
    }
    QVERIFY(!host.happened("mode=true"));       // it counts when the finger leaves again
    for (float d = -0.02f; d < 0.10f; d += 0.01f)
    {
        setHand(1, finger(d));
        QVERIFY(waitFrames(host, 2));
    }
    QVERIFY2(host.happened("mode=true"), qPrintable(host.all()));

    // The left hand closes in empty air and pulls: one moves.
    setHand(1, makeTestHand(false, rightWrist, ahead, down));
    QVERIFY(waitFrames(host, 30));
    const QImage before = look(host, "hands_before");
    const QVector3D low(0, 1, -0.6f), lowPalm(0, -0.6f, -1);
    for (int i = 0; i <= 10; ++i)
    {
        setHand(0, makeTestHand(true, leftWrist, low, lowPalm, 0.2f, i / 10.0f));
        QVERIFY(waitFrames(host, 3));
    }
    for (int i = 0; i <= 10; ++i)
    {
        setHand(0, makeTestHand(true, leftWrist + QVector3D(0, 0.013f * i, 0), low, lowPalm, 0.2f, 1.0f));
        QVERIFY(waitFrames(host, 3));
    }
    QVERIFY(waitFrames(host, 40));
    look(host, "hands_pull");
    setHand(0, makeTestHand(true, leftWrist, ahead, down));
    QVERIFY(waitFrames(host, 40));
    const QImage after = look(host, "hands_moved");
    QVERIFY2(difference(after, before) > 12.0, qPrintable(QString::number(difference(after, before))));

    // ... and once the hand is open everything stands still again
    QVERIFY(waitFrames(host, 30));
    QVERIFY2(difference(look(host, "hands_still"), after) < 6.0, "still moving");

    // Left palm to the face and a pinch opens the menu.
    const QVector3D raised(-0.13f, 0.34f, 1.44f), up(0.1f, 0, 1), back(0.25f, -1, 0.2f);
    setHand(0, makeTestHand(true, raised, up, back));
    QVERIFY(waitFrames(host, 30));
    const QImage palm = look(host, "hands_palm");
    for (int i = 0; i <= 10; ++i)
    {
        setHand(0, makeTestHand(true, raised, up, back, 0.12f, i / 10.0f));
        QVERIFY(waitFrames(host, 2));
    }
    setHand(0, makeTestHand(true, leftWrist, ahead, down));
    QVERIFY(waitFrames(host, 60));
    QVERIFY2(difference(look(host, "hands_menu"), palm) > 6.0, "no menu");
    QVERIFY2(host.problem().isEmpty(), qPrintable(host.problem()));
    QCOMPARE(mistakes(), QString());
}

void VrRuntime_Test::passthroughByBlendMode()
{
    // a headset that offers both ways: only the first one may be used
    newUser(true, true);
    Host host;
    QVERIFY2(waitFrames(host, 60), qPrintable(host.problem()));
    const QImage closed = look(host, "pt_off");
    QCOMPARE(headset->blendMode, 1);
    QVERIFY(!headset->sceneUsesAlpha && !headset->passthroughRunning);
    const QRect corner(100, 60, 200, 100);
    host.blend(1.0);
    QVERIFY(waitFrames(host, 80));
    const QImage open = look(host, "pt_full");
    QCOMPARE(headset->blendMode, 3);        // alpha blend
    QVERIFY(headset->sceneUsesAlpha);
    QCOMPARE(headset->passthroughLayers, 0);
    QVERIFY(!headset->passthroughRunning);
    // where our scene has nothing one sees the real room
    QVERIFY2(brightness(open, corner) > 80.0 && brightness(closed, corner) < 40.0,
             qPrintable(QString("%1 %2").arg(brightness(open, corner)).arg(brightness(closed, corner))));
    host.blend(0.5);
    QVERIFY(waitFrames(host, 80));
    const double half = brightness(look(host, "pt_half"), corner);
    QVERIFY2(half > brightness(closed, corner) + 10.0 && half <= brightness(open, corner) + 3.0, qPrintable(QString::number(half)));
    host.blend(0.0);
    QVERIFY(waitFrames(host, 80));
    look(host, "pt_off_again");
    QCOMPARE(headset->blendMode, 1);
    QVERIFY(!headset->sceneUsesAlpha);
    QVERIFY2(host.problem().isEmpty(), qPrintable(host.problem()));
    QCOMPARE(mistakes(), QString());
}

void VrRuntime_Test::passthroughByLayer()
{
    newUser(false, true);
    Host host(0.8);
    QVERIFY2(waitFrames(host, 80), qPrintable(host.problem()));
    const QRect corner(100, 60, 200, 100);
    // off and on again: the room has to come back each time
    for (int round = 0; round < 3; ++round)
    {
        const QImage open = look(host, QString("layer_%1").arg(round));
        QCOMPARE(headset->blendMode, 1);
        QCOMPARE(headset->passthroughLayers, 1);
        QVERIFY(headset->sceneUsesAlpha && headset->passthroughRunning);
        QVERIFY2(brightness(open, corner) > 60.0, qPrintable(QString::number(brightness(open, corner))));
        if (round == 2)
            break;
        host.blend(0.0);
        QVERIFY(waitFrames(host, 60));
        QCOMPARE(headset->passthroughLayers, 0);
        QVERIFY(!headset->sceneUsesAlpha && !headset->passthroughRunning);
        host.blend(0.8);
        QVERIFY(waitFrames(host, 60));
    }
    // The headset wants it to be created anew: that must not end passthrough.
    headset->passthroughEvent = 1;
    QVERIFY(waitFrames(host, 20));
    QVERIFY(headset->passthroughRunning && headset->passthroughLayers == 1);
    QVERIFY(!host.happened("passthrough off"));
    // Only an error that cannot be repaired does, and VR goes on.
    headset->passthroughEvent = 2;
    QVERIFY(waitFrames(host, 40));
    QVERIFY(host.happened("passthrough off"));
    QVERIFY(!headset->sceneUsesAlpha && headset->passthroughLayers == 0);
    QVERIFY2(host.problem().isEmpty(), qPrintable(host.problem()));
    QCOMPARE(mistakes(), QString());
}

void VrRuntime_Test::withoutRayTracing_data()
{
    QTest::addColumn<QString>("tier");
    // the renderer works on the device of the headset, only without tracing ...
    QTest::newRow("raster") << "auto";
    // ... or on its own one, and each picture is copied over
    QTest::newRow("copy") << "rt-hw";
}

void VrRuntime_Test::withoutRayTracing()
{
    QFETCH(QString, tier);
    newUser(true, false);
    headset->plainDevice = true;
    Host host(0.0, tier);
    setHand(0, makeTestHand(true, QVector3D(-0.20f, 0.26f, 1.30f), QVector3D(0, 1, 0.25f), QVector3D(0, 0.25f, -1)));
    QVERIFY2(waitFrames(host, 70), qPrintable(host.problem()));
    const QImage closed = look(host, QString("plain_%1").arg(tier));
    QVERIFY2(!closed.isNull(), qPrintable(host.problem()));
    const QRect middle(240, 240, 480, 480), corner(100, 60, 200, 100);
    QVERIFY2(brightness(closed, middle) > 12.0, qPrintable(QString::number(brightness(closed, middle))));
    // passthrough also works that way
    host.blend(1.0);
    QVERIFY(waitFrames(host, 60));
    const QImage open = look(host, QString("plain_%1_open").arg(tier));
    QVERIFY2(brightness(open, corner) > 80.0 && brightness(closed, corner) < 40.0,
             qPrintable(QString("%1 %2").arg(brightness(open, corner)).arg(brightness(closed, corner))));
    QVERIFY2(host.problem().isEmpty(), qPrintable(host.problem()));
    QCOMPARE(mistakes(), QString());
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    VrRuntime_Test test;
    return QTest::qExec(&test, argc, argv);
}
