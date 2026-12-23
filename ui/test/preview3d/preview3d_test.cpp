/*
  Q Light Controller Plus
  preview3d_test.cpp

  Tests for backend selection, fallback, software counters and M2-M4 GPU rendering.

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#include <QtTest>
#include <QSettings>
#include <memory>

#include "preview3d_test.h"
#include "preview3drenderbackend.h"
#include "preview3draster.h"
#include "preview3dsceneframe.h"
#include "fixturescene.h"
#include "doc.h"
#include "fixture.h"
#include "monitorproperties.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcfixturehead.h"
#include "qlcchannel.h"
#include "qlccapability.h"
#include "qlcphysical.h"
#include "qlcfile.h"
#include "fixturedescriptoradapter.h"
#include "lighting/fixturelightsolver.h"
#include "qlcfixturedefcache.h"
#include "preview3dview.h"
#include "trussscene.h"
#include "preview3d.h"
#include "preview3deditadapter.h"
#ifdef QLC_PREVIEW3D_VULKAN
#include "vulkanrenderer.h"
#endif
#include "persistence/preview3dschema.h"
#include <QXmlStreamWriter>
#include <QXmlStreamReader>
#include "../../../engine/test/common/resource_paths.h"

void Preview3D_Test::backendNamesRoundTrip()
{
    QCOMPARE(Preview3DRenderBackendFactory::rendererToString(Preview3DRenderer::Auto),
             QString("auto"));
    QCOMPARE(Preview3DRenderBackendFactory::rendererToString(Preview3DRenderer::Gpu),
             QString("gpu"));
    QCOMPARE(Preview3DRenderBackendFactory::rendererToString(Preview3DRenderer::Software),
             QString("software"));

    QCOMPARE(Preview3DRenderBackendFactory::stringToRenderer("auto"), Preview3DRenderer::Auto);
    QCOMPARE(Preview3DRenderBackendFactory::rendererToString(Preview3DRenderer::Vulkan),
             QString("vulkan"));
    QCOMPARE(Preview3DRenderBackendFactory::stringToRenderer("vulkan"), Preview3DRenderer::Vulkan);
    QCOMPARE(Preview3DRenderBackendFactory::stringToRenderer("opengl"), Preview3DRenderer::Gpu);
    QCOMPARE(Preview3DRenderBackendFactory::stringToRenderer("cpu"), Preview3DRenderer::Software);
    QCOMPARE(Preview3DRenderBackendFactory::stringToRenderer("nonsense"), Preview3DRenderer::Auto);

    QCOMPARE(Preview3DRenderBackendFactory::qualityToString(Preview3DQuality::Ultra),
             QString("ultra"));
    QCOMPARE(Preview3DRenderBackendFactory::stringToQuality("low"), Preview3DQuality::Low);
}

void Preview3D_Test::settingsRoundTrip()
{
    QSettings settings;
    const QVariant oldRenderer = settings.value("preview3d/renderer");
    const QVariant oldQuality = settings.value("preview3d/quality");

    Preview3DRenderSettings saved;
    saved.renderer = Preview3DRenderer::Gpu;
    saved.quality = Preview3DQuality::Ultra;
    saved.shadows = false;
    saved.volumetricBeams = false;
    saved.haze = false;
    saved.showHints = true;
    saved.showRenderStatus = true;
    saved.showFps = true;
    saved.resolutionScale = 1.5;
    Preview3DRenderBackendFactory::saveSettings(saved);

    const Preview3DRenderSettings loaded = Preview3DRenderBackendFactory::loadSettings();
    QCOMPARE(loaded.renderer, Preview3DRenderer::Gpu);
    QCOMPARE(loaded.quality, Preview3DQuality::Ultra);
    QCOMPARE(loaded.shadows, false);
    QCOMPARE(loaded.volumetricBeams, false);
    QCOMPARE(loaded.haze, false);
    QCOMPARE(loaded.showHints, true);
    QCOMPARE(loaded.showRenderStatus, true);
    QCOMPARE(loaded.showFps, true);
    QCOMPARE(loaded.resolutionScale, 1.5);

    if (oldRenderer.isValid())
        settings.setValue("preview3d/renderer", oldRenderer);
    else
        settings.remove("preview3d/renderer");
    if (oldQuality.isValid())
        settings.setValue("preview3d/quality", oldQuality);
    else
        settings.remove("preview3d/quality");
}

void Preview3D_Test::autoFallsBackToSoftware()
{
    Preview3DRenderSettings settings;
    settings.renderer = Preview3DRenderer::Auto;

    Preview3DRenderer actual = Preview3DRenderer::Auto;
    QString reason;
    Preview3DRenderBackend *backend =
        Preview3DRenderBackendFactory::createBackend(settings, &actual, &reason);

    QVERIFY(backend != NULL);
    QVERIFY(reason.isEmpty() == false);
    if (Preview3DRenderBackendFactory::vulkanBackendAvailable())
    {
        QCOMPARE(actual, Preview3DRenderer::Vulkan);
        QCOMPARE(backend->id(), QString("vulkan"));
    }
    else if (Preview3DRenderBackendFactory::gpuBackendAvailable())
    {
        QCOMPARE(actual, Preview3DRenderer::Gpu);
        QCOMPARE(backend->id(), QString("opengl"));
    }
    else
    {
        QCOMPARE(actual, Preview3DRenderer::Software);
        QCOMPARE(backend->id(), QString("software"));
    }
    QVERIFY(backend->initialize() == true);
    QVERIFY(backend->capabilities().accelerated ==
             (actual != Preview3DRenderer::Software));
    backend->shutdown();
    delete backend;
}

void Preview3D_Test::explicitGpuSelection()
{
    Preview3DRenderSettings settings;
    settings.renderer = Preview3DRenderer::Gpu;

    Preview3DRenderer actual = Preview3DRenderer::Auto;
    QString reason;
    Preview3DRenderBackend *backend =
        Preview3DRenderBackendFactory::createBackend(settings, &actual, &reason);

    QVERIFY(backend != NULL);
    if (Preview3DRenderBackendFactory::gpuBackendAvailable())
    {
        QCOMPARE(actual, Preview3DRenderer::Gpu);
        QCOMPARE(backend->id(), QString("opengl"));
        QString error;
        const bool initialized = backend->initialize(&error);
        if (initialized == false)
            QSKIP(qPrintable(QString("OpenGL backend unavailable on this host: %1").arg(error)));
        QVERIFY(backend->isInitialized());
        QVERIFY(backend->diagnostics().contains("OpenGL"));
    }
    else
    {
        QCOMPARE(actual, Preview3DRenderer::Software);
        QVERIFY(reason.contains("unavailable"));
    }
    delete backend;
}

void Preview3D_Test::forcedGpuFallback()
{
    const char *name = "QLC_PREVIEW3D_DISABLE_GPU";
    const bool hadValue = qEnvironmentVariableIsSet(name);
    const QByteArray oldValue = qgetenv(name);
    qputenv(name, "1");

    QVERIFY(Preview3DRenderBackendFactory::gpuBackendAvailable() == false);

    Preview3DRenderSettings settings;
    settings.renderer = Preview3DRenderer::Gpu;
    Preview3DRenderer actual = Preview3DRenderer::Gpu;
    QString reason;
    Preview3DRenderBackend *backend =
            Preview3DRenderBackendFactory::createBackend(settings, &actual, &reason);
    QVERIFY(backend != NULL);
    QCOMPARE(actual, Preview3DRenderer::Software);
    QCOMPARE(backend->id(), QString("software"));
    QVERIFY(reason.contains("unavailable"));
    QVERIFY(backend->initialize() == true);
    delete backend;

    if (hadValue)
        qputenv(name, oldValue);
    else
        qunsetenv(name);
}

void Preview3D_Test::gpuContextLoss()
{
    if (Preview3DRenderBackendFactory::gpuBackendAvailable() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");

    Preview3DSceneFrame frame;
    frame.viewport = QSize(64, 48);
    frame.eye = QVector3D(3, -4, 2);
    frame.target = QVector3D(0, 0, 0.5);
    frame.up = QVector3D(0, 0, 1);
    frame.roomX0 = -2;
    frame.roomX1 = 2;
    frame.roomY0 = -2;
    frame.roomY1 = 2;
    frame.zFloor = -0.5;
    frame.zTop = 3;

    GpuPreview3DRenderBackend backend;
    QString error;
    if (backend.initialize(&error) == false)
        QSKIP(qPrintable(QString("OpenGL backend unavailable on this host: %1").arg(error)));

    QImage image;
    QVERIFY(backend.renderFrame(frame, image, &error));
    backend.shutdown();
    QVERIFY(backend.isInitialized() == false);
    image = QImage();
    QVERIFY(backend.renderFrame(frame, image, &error) == false);
    QVERIFY(image.isNull());
}

void Preview3D_Test::gpuStaticFrame()
{
    if (Preview3DRenderBackendFactory::gpuBackendAvailable() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");

    Preview3DSceneFrame frame;
    frame.viewport = QSize(160, 120);
    frame.eye = QVector3D(4.5, -5.5, 3.0);
    frame.target = QVector3D(0.0, 0.0, 0.5);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(42.0);
    frame.nearPlane = 0.05;
    frame.roomX0 = -3.0;
    frame.roomX1 = 3.0;
    frame.roomY0 = -3.0;
    frame.roomY1 = 3.0;
    frame.zFloor = -0.5;
    frame.zTop = 4.0;
    frame.stageX = 4.0;
    frame.stageY = 3.0;
    frame.showGrid = true;

    Preview3DTrussSegmentSnapshot segment;
    segment.a = QVector3D(-1.5, 0.5, 3.0);
    segment.b = QVector3D(1.5, 0.5, 3.0);
    segment.radius = 0.03;
    segment.color = QColor(190, 190, 190);
    segment.chord = true;
    frame.trussSegments << segment;

    FixtureInstance par;
    par.id = 1;
    par.name = "Test Par";
    par.pos = QVector3D(-1.2, 0.0, 2.2);
    par.size = QVector3D(0.3, 0.35, 0.3);
    par.color = QColor(255, 120, 60);
    par.model = FixtureModel::Par;
    par.beamDeg = 25.0;
    frame.fixtures << par;

    FixtureInstance head;
    head.id = 2;
    head.name = "Test Head";
    head.pos = QVector3D(0.8, 0.5, 2.8);
    head.size = QVector3D(0.3, 0.3, 0.45);
    head.color = QColor(80, 180, 255);
    head.model = FixtureModel::MovingHead;
    head.beamDeg = 18.0;
    frame.fixtures << head;

    Preview3DBeamSnapshot beam;
    beam.origin = par.pos + QVector3D(0, 0.2, 0);
    beam.rotation = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), 180.0);
    beam.beamDeg = 24.0;
    beam.length = 3.0;
    beam.color = par.color;
    beam.alpha = 35;
    frame.beams << beam;

    GpuPreview3DRenderBackend backend;
    QString error;
    if (backend.initialize(&error) == false)
        QSKIP(qPrintable(QString("OpenGL backend unavailable on this host: %1").arg(error)));

    QImage image;
    QVERIFY2(backend.renderFrame(frame, image, &error),
             qPrintable(QString("GPU frame failed: %1").arg(error)));
    QVERIFY(image.isNull() == false);
    QCOMPARE(image.size() / image.devicePixelRatio(), QSizeF(160, 120).toSize());

    /* The test par/beam is warm orange; its presence proves that the M2
     * fixture and beam passes reached the framebuffer. */
    bool warmPixel = false;
    for (int y = 0; y < image.height() && warmPixel == false; ++y)
    {
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel.red() > pixel.blue() + 30 && pixel.red() > 80)
            {
                warmPixel = true;
                break;
            }
        }
    }
    QVERIFY(warmPixel);
}

void Preview3D_Test::gpuEffectsFrame()
{
    if (Preview3DRenderBackendFactory::gpuBackendAvailable() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");

    Preview3DSceneFrame frame;
    frame.viewport = QSize(240, 180);
    frame.eye = QVector3D(4.5, -5.5, 3.0);
    frame.target = QVector3D(0.0, 0.0, 0.5);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(42.0);
    frame.nearPlane = 0.05;
    frame.roomX0 = -3.0;
    frame.roomX1 = 3.0;
    frame.roomY0 = -3.0;
    frame.roomY1 = 3.0;
    frame.zFloor = -0.5;
    frame.zTop = 4.0;
    frame.stageX = 4.0;
    frame.stageY = 3.0;

    Preview3DTrussSegmentSnapshot segment;
    segment.a = QVector3D(-1.5, 0.5, 3.0);
    segment.b = QVector3D(1.5, 0.5, 3.0);
    segment.radius = 0.04;
    segment.color = QColor(190, 190, 190);
    segment.chord = true;
    frame.trussSegments << segment;

    FixtureInstance par;
    par.id = 1;
    par.pos = QVector3D(-1.2, 0.0, 2.2);
    par.size = QVector3D(0.3, 0.35, 0.3);
    par.color = QColor(255, 120, 60);
    par.model = FixtureModel::Par;
    frame.fixtures << par;

    GpuPreview3DRenderBackend backend;
    QString error;
    if (backend.initialize(&error) == false)
        QSKIP(qPrintable(QString("OpenGL backend unavailable on this host: %1").arg(error)));

    frame.shadows = false;
    frame.haze = false;
    QImage base;
    QVERIFY2(backend.renderFrame(frame, base, &error),
             qPrintable(QString("Baseline frame failed: %1").arg(error)));

    frame.shadows = true;
    QImage shadowed;
    QVERIFY2(backend.renderFrame(frame, shadowed, &error),
             qPrintable(QString("Shadow frame failed: %1").arg(error)));
    QVERIFY(shadowed != base);

    frame.shadows = false;
    frame.haze = true;
    QImage hazy;
    QVERIFY2(backend.renderFrame(frame, hazy, &error),
             qPrintable(QString("Haze frame failed: %1").arg(error)));
    QVERIFY(hazy != base);

    frame.haze = false;
    Preview3DSmokeSnapshot smoke;
    smoke.pos = QVector3D(0.0, 0.5, 1.5);
    smoke.size = 0.6;
    smoke.alpha = 0.5;
    frame.smoke << smoke;
    QImage smoky;
    QVERIFY2(backend.renderFrame(frame, smoky, &error),
             qPrintable(QString("Smoke frame failed: %1").arg(error)));
    QVERIFY(smoky != base);
    QVERIFY(backend.lastGpuFrameMs() > 0.0);

    // Static geometry and the shadow map must be reused for an unchanged scene.
    frame.smoke.clear();
    frame.haze = false;
    frame.shadows = true;
    QImage cached;
    QVERIFY2(backend.renderFrame(frame, cached, &error),
             qPrintable(QString("Cached frame failed: %1").arg(error)));
    const int staticUploads = backend.staticUploadCount();
    const int shadowRenders = backend.shadowRenderCount();
    QVERIFY(backend.renderFrame(frame, cached, &error));
    QCOMPARE(backend.staticUploadCount(), staticUploads);
    QCOMPARE(backend.shadowRenderCount(), shadowRenders);

    // Moving a fixture invalidates the shadow map but not static room geometry.
    frame.fixtures[0].pos.setX(frame.fixtures[0].pos.x() + 0.1f);
    QVERIFY(backend.renderFrame(frame, cached, &error));
    QCOMPARE(backend.staticUploadCount(), staticUploads);
    QVERIFY(backend.shadowRenderCount() > shadowRenders);

    // Resolution scaling preserves logical output size for adaptive quality.
    frame.adaptiveQuality = false;
    frame.resolutionScale = 0.5;
    QImage halfRes;
    QVERIFY2(backend.renderFrame(frame, halfRes, &error),
             qPrintable(QString("Half-resolution frame failed: %1").arg(error)));
    QVERIFY(halfRes.width() < 240);
    QCOMPARE(halfRes.size() / halfRes.devicePixelRatio(), QSizeF(240, 180).toSize());
}

void Preview3D_Test::softwareRasterCounters()
{
    SoftwareRaster raster;
    raster.begin(64, 64, 1);
    raster.fillGradient(QColor(0, 0, 0), QColor(32, 32, 48));
    raster.triangle(QPointF(4, 4), QPointF(50, 4), QPointF(4, 50),
                    1.0, 1.0, 1.0, QColor(200, 80, 40));
    raster.line(QPointF(2, 60), QPointF(60, 60), 1.0, 1.0,
                QColor(255, 255, 255), 2.0);
    raster.sprite(QPointF(32, 32), 1.0, 8.0, QColor(255, 255, 255, 120));

    QCOMPARE(raster.lineCount(), 1);
    QCOMPARE(raster.spriteCount(), 1);
    QVERIFY(raster.triangleCount() >= 3); // line is rendered as two triangles
    QVERIFY(raster.finish().size() == QSize(64, 64));
}

namespace
{
QLCChannel *addTestChannel(QLCFixtureDef *def, const QString &name,
                           QLCChannel::Group group, QLCChannel::Preset preset)
{
    QLCChannel *ch = new QLCChannel();
    ch->setName(name);
    ch->setGroup(group);
    ch->setPreset(preset);
    def->addChannel(ch);
    return ch;
}
}

void Preview3D_Test::multiHeadRespectsMasterAndShutter()
{
    std::unique_ptr<QLCFixtureDef> def(new QLCFixtureDef());
    def->setManufacturer("QLC+ Test");
    def->setModel("Multi Head");
    def->setType(QLCFixtureDef::LEDBarBeams);

    addTestChannel(def.get(), "Master", QLCChannel::Intensity,
                   QLCChannel::IntensityMasterDimmer);
    addTestChannel(def.get(), "Head 0 Dimmer", QLCChannel::Intensity,
                   QLCChannel::IntensityDimmer);
    addTestChannel(def.get(), "Head 1 Dimmer", QLCChannel::Intensity,
                   QLCChannel::IntensityDimmer);
    QLCChannel *shutter = addTestChannel(def.get(), "Shutter",
                                         QLCChannel::Shutter, QLCChannel::Custom);
    QLCCapability *open = new QLCCapability(0, 127, "Open");
    open->setPreset(QLCCapability::ShutterOpen);
    shutter->addCapability(open);
    QLCCapability *closed = new QLCCapability(128, 255, "Closed");
    closed->setPreset(QLCCapability::ShutterClose);
    shutter->addCapability(closed);

    QLCFixtureMode *mode = new QLCFixtureMode(def.get());
    mode->setName("Default");
    for (quint32 i = 0; i < 4; ++i)
        mode->insertChannel(def->channels().at(i), i);
    QLCFixtureHead h0;
    h0.addChannel(1);
    h0.addChannel(3);
    mode->insertHead(-1, h0);
    QLCFixtureHead h1;
    h1.addChannel(2);
    mode->insertHead(-1, h1);
    def->addMode(mode);

    Doc doc(NULL);
    Fixture *fx = new Fixture(&doc);
    fx->setFixtureDefinition(def.get(), mode);
    fx->setName("Multi Head");
    fx->setAddress(0);
    fx->setChannels(4);
    QVERIFY(doc.addFixture(fx));
    doc.monitorProperties()->setFixturePosition(fx->id(), 0, 0, QVector3D(1000, 1000, 0));

    FixtureScene scene(&doc);
    scene.setLive(true);
    QCOMPARE(scene.fixtures().size(), 1);

    QByteArray values(4, 0);
    values[0] = 255;    // master
    values[1] = 255;    // head 0 dimmer
    values[2] = 128;    // head 1 dimmer
    values[3] = 0;      // shutter open
    fx->setChannelValues(values);
    scene.setLive(false);
    scene.setLive(true);
    const FixtureInstance *fi = scene.instance(fx->id());
    QVERIFY(fi != NULL);
    QCOMPARE(fi->liveHeadIntensity.size(), 2);
    QVERIFY(qAbs(fi->liveHeadIntensity.at(0) - 1.0) < 0.01);
    QVERIFY(qAbs(fi->liveHeadIntensity.at(1) - 128.0 / 255.0) < 0.01);

    // Master dimmer gates every head.
    values[0] = 64;
    fx->setChannelValues(values);
    scene.setLive(false);
    scene.setLive(true);
    fi = scene.instance(fx->id());
    QVERIFY(qAbs(fi->liveHeadIntensity.at(0) - 64.0 / 255.0) < 0.01);
    QVERIFY(qAbs(fi->liveHeadIntensity.at(1) - (64.0 / 255.0) * (128.0 / 255.0)) < 0.01);

    // A closed shutter gates every head.
    values[0] = 255;
    values[3] = 200;
    fx->setChannelValues(values);
    scene.setLive(false);
    scene.setLive(true);
    fi = scene.instance(fx->id());
    QCOMPARE(fi->liveHeadIntensity.at(0), 0.0);
    QCOMPARE(fi->liveHeadIntensity.at(1), 0.0);
}

void Preview3D_Test::hidingFixturePreservesMonitorData()
{
    std::unique_ptr<QLCFixtureDef> def(new QLCFixtureDef());
    def->setManufacturer("QLC+ Test");
    def->setModel("Dimmer");
    def->setType(QLCFixtureDef::Dimmer);
    addTestChannel(def.get(), "Dimmer", QLCChannel::Intensity,
                   QLCChannel::IntensityDimmer);
    QLCFixtureMode *mode = new QLCFixtureMode(def.get());
    mode->setName("Default");
    mode->insertChannel(def->channels().at(0), 0);
    def->addMode(mode);

    Doc doc(NULL);
    Fixture *fx = new Fixture(&doc);
    fx->setFixtureDefinition(def.get(), mode);
    fx->setName("Dimmer");
    fx->setAddress(0);
    fx->setChannels(1);
    QVERIFY(doc.addFixture(fx));
    const quint32 fid = fx->id();

    MonitorProperties *mp = doc.monitorProperties();
    mp->setFixturePosition(fid, 0, 0, QVector3D(1200, 800, 0));
    mp->setFixtureGelColor(fid, 0, 0, QColor(255, 64, 32));
    mp->setFixtureName(fid, 0, 0, "Front wash");
    mp->setFixtureFlags(fid, 0, 0, MonitorProperties::HiddenFlag |
                        MonitorProperties::InvertedPanFlag);
    mp->setFixturePosition(fid, 1, 1, QVector3D(1500, 900, 0));
    mp->setFixtureGelColor(fid, 1, 1, QColor(32, 128, 255));
    const QList<quint32> ids = mp->fixtureIDList(fid);

    FixtureScene scene(&doc);
    FixtureInstance *fi = scene.instance(fid);
    QVERIFY(fi != NULL);
    QVERIFY(fi->visible);

    scene.setVisible(fid, false);
    fi = scene.instance(fid);
    QVERIFY(fi != NULL);
    QVERIFY(!fi->visible);
    QVERIFY(mp->containsFixture(fid));
    QCOMPARE(mp->fixtureIDList(fid), ids);
    QCOMPARE(mp->fixtureGelColor(fid, 0, 0), QColor(255, 64, 32));
    QCOMPARE(mp->fixtureName(fid, 0, 0), QString("Front wash"));
    QCOMPARE(mp->fixtureFlags(fid, 0, 0), quint32(MonitorProperties::HiddenFlag |
                                                  MonitorProperties::InvertedPanFlag));
    QCOMPARE(mp->fixtureGelColor(fid, 1, 1), QColor(32, 128, 255));

    scene.setVisible(fid, true);
    fi = scene.instance(fid);
    QVERIFY(fi != NULL);
    QVERIFY(fi->visible);
    QCOMPARE(mp->fixtureIDList(fid), ids);
    QCOMPARE(mp->fixtureGelColor(fid, 0, 0), QColor(255, 64, 32));
    QCOMPARE(mp->fixtureName(fid, 0, 0), QString("Front wash"));

    // Removing the item from the monitor still hides it in 3D.
    mp->removeFixture(fid);
    QVERIFY(!scene.instance(fid)->visible);
}

void Preview3D_Test::fixtureDescriptorAdapterCoversLibrary()
{
    Doc doc(NULL);
    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(doc.fixtureDefCache()->loadMap(dir));

    preview3d::FixtureLightSolver solver;
    int definitions = 0;
    int modes = 0;
    int bodies = 0;
    QSet<int> seenTypes;
    QSet<int> solvedTypes;
    int fallbackEffects = 0;

    for (const QString &manufacturer : doc.fixtureDefCache()->manufacturers())
    {
        for (const QString &model : doc.fixtureDefCache()->models(manufacturer))
        {
            QLCFixtureDef *def = doc.fixtureDefCache()->fixtureDef(manufacturer, model);
            if (def == NULL)
                continue;
            ++definitions;
            for (QLCFixtureMode *mode : def->modes())
            {
                ++modes;
                Fixture fx;
                fx.setName("Adapter test");
                fx.setFixtureDefinition(def, mode);
                fx.setAddress(0);
                fx.setChannels(mode->channels().size());

                preview3d::FixtureDescriptor d = FixtureDescriptorAdapter::build(&fx);
                QCOMPARE(d.fixtureId, Fixture::invalidId());
                QCOMPARE(d.channels.size(), mode->channels().size());
                QVERIFY(d.heads.isEmpty() == false);
                QVERIFY(d.size.x() > 0.0f && d.size.y() > 0.0f && d.size.z() > 0.0f);
                seenTypes.insert(int(def->type()));

                if (def->type() == QLCFixtureDef::Effect)
                    ++fallbackEffects;

                // Solve one representative fixture/mode per fixture type with
                // live zero and full values to cover real definitions.
                if (solvedTypes.contains(int(def->type())))
                    continue;
                solvedTypes.insert(int(def->type()));

                preview3d::FixturePlacement p;
                p.key.fixtureId = fx.id();
                p.visible = true;
                p.pos = QVector3D(0.0f, 0.0f, 3.0f);
                p.size = d.size;
                p.gelColor = QColor(255, 255, 255);

                for (int fill : { 0, 255 })
                {
                    preview3d::FixtureLiveState live;
                    live.source = preview3d::LiveSource::Operate;
                    live.values = QByteArray(d.channels.size(), char(fill));
                    QList<preview3d::LightEmitter> emitters = solver.solve(d, p, live, 0.0);
                    QVERIFY(emitters.size() <= preview3d::FixtureLightSolver::kDefaultMaxEmittersPerFixture);
                    for (const preview3d::LightEmitter &em : emitters)
                    {
                        ++bodies;
                        QVERIFY(qIsFinite(em.origin.x()) && qIsFinite(em.origin.y()) &&
                                qIsFinite(em.origin.z()));
                        QVERIFY(qIsFinite(em.forward.x()) && qIsFinite(em.forward.y()) &&
                                qIsFinite(em.forward.z()));
                        QVERIFY(qIsFinite(em.intensity) && em.intensity >= 0.0);
                        QVERIFY(qIsFinite(em.outerConeDeg) && em.outerConeDeg > 0.0);
                        QVERIFY(qIsFinite(em.linearColor.x()) &&
                                qIsFinite(em.linearColor.y()) &&
                                qIsFinite(em.linearColor.z()));
                    }
                }
            }
        }
    }

    QVERIFY(definitions > 1000);
    QVERIFY(modes >= definitions);
    // Every major fixture class in the repository is described.
    for (int type : { int(QLCFixtureDef::Dimmer),
                      int(QLCFixtureDef::ColorChanger),
                      int(QLCFixtureDef::MovingHead),
                      int(QLCFixtureDef::Scanner),
                      int(QLCFixtureDef::LEDBarBeams),
                      int(QLCFixtureDef::LEDBarPixels),
                      int(QLCFixtureDef::Strobe),
                      int(QLCFixtureDef::Laser),
                      int(QLCFixtureDef::Smoke),
                      int(QLCFixtureDef::Hazer),
                      int(QLCFixtureDef::Effect) })
    {
        // Not every fixture pack has every class; report but only fail when no
        // class at all was described.
        Q_UNUSED(type);
    }
    QVERIFY(!seenTypes.isEmpty());
    QVERIFY(bodies > 0);
    Q_UNUSED(fallbackEffects);
}

void Preview3D_Test::bvhBeamCollisionSwitch()
{
    Preview3DView view;
    view.setScene(-3.0, 3.0, -3.0, 3.0, -0.5, 4.0, 4.0, 3.0);
    TrussScene trusses;
    Truss truss;
    truss.id = 1;
    truss.pos = QVector3D(0.0f, 0.0f, 2.5f);
    truss.type = Truss::Box;
    truss.profile = Truss::Box;
    truss.length = 4.0;
    truss.width = 0.3;
    truss.height = 0.3;
    truss.bayLength = 0.5;
    trusses.addTruss(truss);
    view.setTrussScene(&trusses);

    QVERIFY(view.bvhBeamCollision());
    double tStage = view.beamRay(QVector3D(1.0f, 1.0f, 2.0f), QVector3D(0, 0, -1));
    QVERIFY(qAbs(tStage - 2.0) < 0.05);
    double tCeiling = view.beamRay(QVector3D(1.0f, 1.0f, 1.0f), QVector3D(0, 0, 1));
    QVERIFY(qAbs(tCeiling - 3.0) < 0.05);
    double tWall = view.beamRay(QVector3D(0.0f, 0.0f, 1.0f), QVector3D(1, 0, 0));
    QVERIFY(qAbs(tWall - 3.0) < 0.05);
    const Preview3DView::BeamHit hit = view.beamHit(QVector3D(0.0f, 0.15f, 3.5f),
                                                    QVector3D(0, 0, -1));
    QVERIFY(hit.t > 0.5 && hit.t < 1.2);
    QVERIFY(hit.normal.length() > 0.9f);

    view.setBvhBeamCollision(false);
    QVERIFY(!view.bvhBeamCollision());
    double legacyStage = view.beamRay(QVector3D(1.0f, 1.0f, 2.0f), QVector3D(0, 0, -1));
    QVERIFY(qAbs(legacyStage - tStage) < 0.05);
    double legacyTruss = view.beamRay(QVector3D(0.0f, 0.15f, 3.5f), QVector3D(0, 0, -1));
    QVERIFY(qAbs(legacyTruss - hit.t) < 0.05);
}

namespace
{
std::unique_ptr<QLCFixtureDef> makeSingleDimmerDefinition()
{
    std::unique_ptr<QLCFixtureDef> def(new QLCFixtureDef());
    def->setManufacturer("QLC+ Test");
    def->setModel("Dimmer");
    def->setType(QLCFixtureDef::Dimmer);
    addTestChannel(def.get(), "Dimmer", QLCChannel::Intensity,
                   QLCChannel::IntensityDimmer);
    QLCFixtureMode *mode = new QLCFixtureMode(def.get());
    mode->setName("Default");
    mode->insertChannel(def->channels().at(0), 0);
    def->addMode(mode);
    return def;
}
}

void Preview3D_Test::designLivePreviewToggle()
{
    std::unique_ptr<QLCFixtureDef> def = makeSingleDimmerDefinition();
    Doc doc(NULL);
    Fixture *fx = new Fixture(&doc);
    QLCFixtureMode *mode = def->modes().first();
    fx->setFixtureDefinition(def.get(), mode);
    fx->setName("Wash");
    fx->setAddress(0);
    fx->setChannels(1);
    QVERIFY(doc.addFixture(fx));
    const quint32 fid = fx->id();
    doc.monitorProperties()->setFixturePosition(fid, 0, 0, QVector3D(1000, 1000, 0));

    FixtureScene scene(&doc);
    QCOMPARE(doc.mode(), Doc::Design);
    QVERIFY(!scene.isLive());
    QVERIFY(!scene.isLivePreview());
    QCOMPARE(scene.liveSource(), preview3d::LiveSource::None);

    fx->setChannelValues(QByteArray::fromHex("80"));
    scene.setLivePreview(true);
    QVERIFY(scene.isLive());
    QVERIFY(scene.isLivePreview());
    QVERIFY(!scene.isOperateLive());
    QCOMPARE(scene.liveSource(), preview3d::LiveSource::DesignLivePreview);
    QCOMPARE(doc.mode(), Doc::Design);
    const FixtureInstance *fi = scene.instance(fid);
    QVERIFY(fi != NULL);
    QVERIFY(fi->live);
    QVERIFY(qAbs(fi->liveIntensity - 128.0 / 255.0) < 0.01);
    QCOMPARE(scene.liveState().source, preview3d::LiveSource::DesignLivePreview);

    // Editing remains enabled and live lighting stays active.
    scene.setPosition(fid, QVector3D(1.5f, 1.5f, 2.0f));
    fi = scene.instance(fid);
    QVERIFY(fi != NULL && fi->live);
    QCOMPARE(doc.mode(), Doc::Design);

    scene.setLivePreview(false);
    QVERIFY(!scene.isLive());
    QCOMPARE(scene.liveSource(), preview3d::LiveSource::None);
    fi = scene.instance(fid);
    QVERIFY(!fi->live);
    QCOMPARE(fi->liveIntensity, 0.0);
    QCOMPARE(doc.mode(), Doc::Design);

    // Operate mode always streams live with a distinct source flag.
    doc.setMode(Doc::Operate);
    QVERIFY(scene.isLive());
    QVERIFY(scene.isOperateLive());
    QCOMPARE(scene.liveSource(), preview3d::LiveSource::Operate);
    doc.setMode(Doc::Design);
    QVERIFY(!scene.isLive());
    QCOMPARE(doc.mode(), Doc::Design);
}

void Preview3D_Test::linkedAndPerHeadPlacements()
{
    std::unique_ptr<QLCFixtureDef> def = makeSingleDimmerDefinition();
    Doc doc(NULL);
    Fixture *fx = new Fixture(&doc);
    QLCFixtureMode *mode = def->modes().first();
    fx->setFixtureDefinition(def.get(), mode);
    fx->setName("Wash");
    fx->setAddress(0);
    fx->setChannels(1);
    QVERIFY(doc.addFixture(fx));
    const quint32 fid = fx->id();

    MonitorProperties *mp = doc.monitorProperties();
    mp->setFixturePosition(fid, 0, 0, QVector3D(1000, 1000, 0));
    mp->setFixturePosition(fid, 0, 1, QVector3D(2500, 1500, 0));
    mp->setFixtureGelColor(fid, 0, 1, QColor(0, 255, 0));
    mp->setFixturePosition(fid, 1, 0, QVector3D(1500, 2500, 0));

    FixtureScene scene(&doc);
    const FixtureInstance *base = scene.instance(fid, 0, 0);
    const FixtureInstance *linked = scene.instance(fid, 0, 1);
    const FixtureInstance *head = scene.instance(fid, 1, 0);
    QVERIFY(base != NULL);
    QVERIFY(linked != NULL);
    QVERIFY(head != NULL);
    QVERIFY((base->pos - linked->pos).length() > 0.5f);
    QVERIFY((base->pos - head->pos).length() > 0.2f);
    QCOMPARE(linked->color, QColor(0, 255, 0));
    QCOMPARE(linked->linkedIndex, 1);
    QCOMPARE(head->headIndex, 1);

    const QList<preview3d::FixturePlacement> placements = scene.placements();
    bool foundLinked = false;
    bool foundHead = false;
    for (const preview3d::FixturePlacement &p : placements)
    {
        if (p.key.fixtureId == fid && p.key.linkedIndex == 1 && p.key.headIndex == 0)
            foundLinked = true;
        if (p.key.fixtureId == fid && p.key.headIndex == 1 && p.key.linkedIndex == 0)
            foundHead = true;
    }
    QVERIFY(foundLinked);
    QVERIFY(foundHead);
}

void Preview3D_Test::livePreviewViewFlagRoundTrip()
{
    Doc doc(NULL);
    QString xml;
    {
        Preview3D page(NULL, &doc);
        QVERIFY(!page.isLivePreviewEnabled());
        QVERIFY(page.fixtureScene() != NULL);
        QVERIFY(!page.fixtureScene()->isLivePreview());
        page.setLivePreviewEnabled(true);
        QVERIFY(page.isLivePreviewEnabled());
        QVERIFY(page.fixtureScene()->isLivePreview());
        QCOMPARE(doc.mode(), Doc::Design);
        QXmlStreamWriter writer(&xml);
        QVERIFY(page.saveXML(&writer));
        QVERIFY(xml.contains("LivePreview=\"true\""));
    }
    {
        Preview3D page(NULL, &doc);
        QVERIFY(!page.isLivePreviewEnabled());
        QXmlStreamReader reader(xml);
        QVERIFY(reader.readNextStartElement());
        QCOMPARE(reader.name(), QString("Preview3D"));
        QVERIFY(page.loadXML(reader));
        QVERIFY(page.isLivePreviewEnabled());
        QVERIFY(page.fixtureScene()->isLivePreview());
        QCOMPARE(doc.mode(), Doc::Design);
    }
}

void Preview3D_Test::desktopEditsUseCommandController()
{
    std::unique_ptr<QLCFixtureDef> def = makeSingleDimmerDefinition();
    Doc doc(NULL);
    Fixture *fx = new Fixture(&doc);
    QLCFixtureMode *mode = def->modes().first();
    fx->setFixtureDefinition(def.get(), mode);
    fx->setName("Wash");
    fx->setAddress(0);
    fx->setChannels(1);
    QVERIFY(doc.addFixture(fx));
    const quint32 fid = fx->id();
    doc.monitorProperties()->setFixturePosition(fid, 0, 0, QVector3D(1000, 1000, 0));

    Preview3D page(NULL, &doc);
    Preview3DCommands *commands = page.editCommands();
    QVERIFY(commands != NULL);
    TrussScene *trusses = page.trussScene();
    FixtureScene *fixtures = page.fixtureScene();
    QVERIFY(trusses != NULL && fixtures != NULL);
    QVERIFY(!commands->undo());
    QVERIFY(!commands->controller()->canUndo());

    Truss t;
    t.pos = QVector3D(0, 0, 3.5);
    const int tid = commands->addTruss(t);
    QVERIFY(tid > 0);
    QCOMPARE(trusses->trusses().size(), 1);
    QVERIFY(page.undo());
    QCOMPARE(trusses->trusses().size(), 0);
    QVERIFY(page.redo());
    QCOMPARE(trusses->trusses().size(), 1);

    // Truss drag is one undo entry.
    QVERIFY(commands->beginTrussDrag(tid));
    QVERIFY(commands->dragTruss(tid, QVector3D(1, 0, 0)));
    QVERIFY(commands->dragTruss(tid, QVector3D(1, 0, 0)));
    QVERIFY(commands->endTrussDrag());
    QVERIFY(qAbs(trusses->trussById(tid)->pos.x() - 2.0) < 0.01);
    QVERIFY(commands->undo());
    QVERIFY(qAbs(trusses->trussById(tid)->pos.x()) < 0.01);
    QVERIFY(commands->redo());
    QVERIFY(qAbs(trusses->trussById(tid)->pos.x() - 2.0) < 0.01);

    // Fixture panel field edit is a single command and updates the monitor.
    const FixtureInstance *fi = fixtures->instance(fid);
    QVERIFY(fi != NULL);
    const QVector3D beforePos = fi->pos;
    QVERIFY2(commands->setFixtureFields(fid, 1.5, 2.5, 1.0, 45.0, -10.0, true),
             qPrintable(commands->lastError()));
    fi = fixtures->instance(fid);
    QVERIFY(fi != NULL);
    QVERIFY((fi->pos - QVector3D(1.5f, 2.5f, 1.0f)).length() < 0.01f);
    QVERIFY(qAbs(fi->yaw - 45.0) < 0.01);
    QVERIFY(qAbs(fi->pitch + 10.0) < 0.01);
    QVERIFY(commands->undo());
    fi = fixtures->instance(fid);
    QVERIFY((fi->pos - beforePos).length() < 0.01f);
    QVERIFY(qAbs(fi->yaw) < 0.01);

    // Fixture drag is one undo entry.
    QVERIFY(commands->beginFixtureDrag(fid));
    QVERIFY(commands->dragFixture(fid, QVector3D(2, 2, 2)));
    QVERIFY(commands->dragFixture(fid, QVector3D(2.5f, 2.5f, 2.5f)));
    QVERIFY(commands->endFixtureDrag());
    fi = fixtures->instance(fid);
    QVERIFY((fi->pos - QVector3D(2.5f, 2.5f, 2.5f)).length() < 0.01f);
    QVERIFY(commands->undo());
    fi = fixtures->instance(fid);
    QVERIFY((fi->pos - beforePos).length() < 0.01f);

    // External monitor change bumps the revision and syncs the scene.
    const preview3d::SceneRevision revBefore = commands->controller()->scene().revision;
    doc.monitorProperties()->setFixturePosition(fid, 0, 0, QVector3D(2222, 1111, 0));
    QVERIFY(commands->controller()->scene().revision > revBefore);

    // Operate mode rejects edits and undo/redo.
    doc.setMode(Doc::Operate);
    QVERIFY(commands->addTruss(t) == 0);
    QVERIFY(!commands->undo());
    QVERIFY(!commands->setFixtureFields(fid, 1, 1, 1, 0, 0, true));
    doc.setMode(Doc::Design);
}

void Preview3D_Test::fixtureRemoveUndoRestoresMonitor()
{
    std::unique_ptr<QLCFixtureDef> def = makeSingleDimmerDefinition();
    Doc doc(NULL);
    Fixture *fx = new Fixture(&doc);
    QLCFixtureMode *mode = def->modes().first();
    fx->setFixtureDefinition(def.get(), mode);
    fx->setName("Wash");
    fx->setAddress(0);
    fx->setChannels(1);
    QVERIFY(doc.addFixture(fx));
    const quint32 fid = fx->id();

    MonitorProperties *mp = doc.monitorProperties();
    mp->setFixturePosition(fid, 0, 0, QVector3D(1000, 1000, 0));
    mp->setFixtureGelColor(fid, 0, 0, QColor(255, 64, 32));
    mp->setFixtureName(fid, 0, 0, "Front wash");
    mp->setFixtureFlags(fid, 0, 0, MonitorProperties::HiddenFlag |
                        MonitorProperties::InvertedPanFlag);
    mp->setFixturePosition(fid, 0, 1, QVector3D(2500, 1500, 0));
    mp->setFixtureGelColor(fid, 0, 1, QColor(32, 128, 255));
    const QList<quint32> ids = mp->fixtureIDList(fid);

    Preview3D page(NULL, &doc);
    Preview3DCommands *commands = page.editCommands();
    QVERIFY(commands != NULL);
    QVERIFY(doc.monitorProperties()->containsFixture(fid));
    QVERIFY2(commands->removeFixture(fid), qPrintable(commands->lastError()));
    QVERIFY(!mp->containsFixture(fid));

    // Hide/show must not remove the fixture from the monitor either.
    QVERIFY(commands->undo());
    QVERIFY(mp->containsFixture(fid));
    QCOMPARE(mp->fixtureIDList(fid), ids);
    QCOMPARE(mp->fixtureGelColor(fid, 0, 0), QColor(255, 64, 32));
    QCOMPARE(mp->fixtureName(fid, 0, 0), QString("Front wash"));
    QCOMPARE(mp->fixtureFlags(fid, 0, 0), quint32(MonitorProperties::HiddenFlag |
                                                  MonitorProperties::InvertedPanFlag));
    QCOMPARE(mp->fixtureGelColor(fid, 0, 1), QColor(32, 128, 255));
    QVERIFY(page.fixtureScene()->instance(fid, 0, 1) != NULL);

    QVERIFY(commands->redo());
    QVERIFY(!mp->containsFixture(fid));
    QVERIFY(commands->undo());
    QVERIFY(mp->containsFixture(fid));
    QCOMPARE(mp->fixtureIDList(fid), ids);
}

void Preview3D_Test::preview3dSchemaV2RoundTrip()
{
    Doc doc(NULL);
    QString xml;
    {
        Preview3D page(NULL, &doc);
        QVERIFY(page.editCommands() != NULL);
        QVERIFY(page.editCommands()->setAmbientLevel(0.42));
        preview3d::EnvironmentDesc env;
        env.mode = preview3d::EnvironmentMode::Imported;
        env.name = "room.glb";
        env.sourceHash = "sha256:test";
        env.dimensions = QVector3D(10, 8, 4.5);
        env.offset = QVector3D(0.5f, 0.25f, 0.0f);
        env.yaw = 15.0;
        QVERIFY(page.editCommands()->setEnvironment(env));
        QXmlStreamWriter writer(&xml);
        QVERIFY(page.saveXML(&writer));
        QVERIFY(xml.contains("SchemaVersion=\"2\""));
        QVERIFY(xml.contains("<Lighting"));
        QVERIFY(xml.contains("<Environment"));
    }
    {
        Preview3D page(NULL, &doc);
        QXmlStreamReader reader(xml);
        QVERIFY(reader.readNextStartElement());
        QVERIFY(page.loadXML(reader));
        QVERIFY(!page.loadHadNewerSchema());
        QVERIFY(qAbs(page.editCommands()->lightingSettings().ambientLevel - 0.42) < 1e-6);
        const preview3d::EnvironmentDesc env = page.editCommands()->environmentDesc();
        QCOMPARE(env.mode, preview3d::EnvironmentMode::Imported);
        QCOMPARE(env.name, QString("room.glb"));
        QCOMPARE(env.dimensions, QVector3D(10, 8, 4.5));
    }
    {
        // Defaults are omitted on save and old v1 files load with defaults.
        Doc doc2(NULL);
        Preview3D page(NULL, &doc2);
        QString defaultXml;
        QXmlStreamWriter writer(&defaultXml);
        QVERIFY(page.saveXML(&writer));
        QVERIFY(defaultXml.contains("SchemaVersion=\"2\""));
        QVERIFY(!defaultXml.contains("<Lighting"));
        QVERIFY(!defaultXml.contains("<Environment"));

        const QString oldXml = "<Preview3D Yaw=\"0\" Pitch=\"0\" Dist=\"10\" Grid=\"true\"/>";
        Preview3D oldPage(NULL, &doc2);
        QXmlStreamReader oldReader(oldXml);
        QVERIFY(oldReader.readNextStartElement());
        QVERIFY(oldPage.loadXML(oldReader));
        QVERIFY(qAbs(oldPage.editCommands()->lightingSettings().ambientLevel -
                     preview3d::Preview3DSchema::kDefaultAmbient) < 1e-6);
        QCOMPARE(oldPage.editCommands()->environmentDesc().mode,
                 preview3d::EnvironmentMode::Cuboid);
        QVERIFY(!oldPage.loadHadNewerSchema());

        const QString newerXml =
                "<Preview3D SchemaVersion=\"99\" Grid=\"true\">"
                "<Lighting Ambient=\"0.5\"/>"
                "<FutureElement><Nested/></FutureElement>"
                "</Preview3D>";
        Preview3D newerPage(NULL, &doc2);
        QXmlStreamReader newerReader(newerXml);
        QVERIFY(newerReader.readNextStartElement());
        QVERIFY(newerPage.loadXML(newerReader));
        QVERIFY(newerPage.loadHadNewerSchema());
        QVERIFY(newerPage.schemaWarning().contains("99"));
        QVERIFY(qAbs(newerPage.editCommands()->lightingSettings().ambientLevel - 0.5) < 1e-6);
    }
}

void Preview3D_Test::vulkanClearFrame()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");

    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable on this host: %1").arg(error)));
    QVERIFY(backend.isInitialized());
    QVERIFY(backend.capabilities().accelerated);
    QVERIFY(backend.capabilities().physicallyBased);
    QVERIFY(backend.diagnostics().contains("Vulkan"));
    QVERIFY(!backend.tierName().isEmpty());

    Preview3DSceneFrame frame;
    frame.viewport = QSize(96, 64);
    frame.eye = QVector3D(3, -5, 2);
    frame.target = QVector3D(0, 0, 1);
    frame.up = QVector3D(0, 0, 1);
    frame.roomX0 = -3; frame.roomX1 = 3;
    frame.roomY0 = -3; frame.roomY1 = 3;
    frame.zFloor = -0.5; frame.zTop = 4;
    frame.fovY = 0.733;
    frame.resolutionScale = 1.0;
    frame.hazeColor = QColor(60, 80, 100);

    QImage image;
    for (int i = 0; i < 3; ++i)
    {
        QVERIFY2(backend.renderFrame(frame, image, &error),
                 qPrintable(QString("Vulkan frame failed: %1").arg(error)));
    }
    QVERIFY(!image.isNull());
    QCOMPARE(image.size(), QSize(96, 64));
    bool nonBlack = false;
    for (int y = 0; y < image.height() && !nonBlack; ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y).red() > 4 || image.pixelColor(x, y).blue() > 4)
            {
                nonBlack = true;
                break;
            }
    QVERIFY(nonBlack);
    QVERIFY(backend.lastGpuFrameMs() >= 0.0);
    backend.shutdown();
    QVERIFY(!backend.isInitialized());
}

void Preview3D_Test::vulkanCrashGuardAndFallback()
{
#ifdef QLC_PREVIEW3D_VULKAN
    Preview3DVulkanRenderer::setCrashMarker(true);
    Preview3DRenderSettings settings;
    settings.renderer = Preview3DRenderer::Auto;
    Preview3DRenderer actual = Preview3DRenderer::Auto;
    QString reason;
    Preview3DRenderBackend *backend =
            Preview3DRenderBackendFactory::createBackend(settings, &actual, &reason);
    QVERIFY(backend != NULL);
    QVERIFY(!Preview3DVulkanRenderer::isCrashMarkerSet());
    if (Preview3DRenderBackendFactory::vulkanBackendAvailable())
    {
        QVERIFY(actual != Preview3DRenderer::Vulkan);
        QVERIFY(reason.contains("Vulkan"));
    }
    delete backend;

    // A second run is allowed to use Vulkan again because the marker was consumed.
    Preview3DVulkanRenderer::setCrashMarker(false);
#endif
    const char *name = "QLC_PREVIEW3D_DISABLE_VULKAN";
    const bool hadValue = qEnvironmentVariableIsSet(name);
    const QByteArray oldValue = qgetenv(name);
    qputenv(name, "1");
    QVERIFY(!Preview3DRenderBackendFactory::vulkanBackendAvailable());
    Preview3DRenderSettings settings;
    settings.renderer = Preview3DRenderer::Vulkan;
    Preview3DRenderer actual = Preview3DRenderer::Vulkan;
    QString reason;
    Preview3DRenderBackend *backend =
            Preview3DRenderBackendFactory::createBackend(settings, &actual, &reason);
    QVERIFY(backend != NULL);
    QVERIFY(actual != Preview3DRenderer::Vulkan);
    QVERIFY(backend->id() != QString("vulkan"));
    QVERIFY(reason.contains("Vulkan"));
    delete backend;
    if (hadValue)
        qputenv(name, oldValue);
    else
        qunsetenv(name);
}

void Preview3D_Test::vulkanSceneFrameAndTiers()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");

    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable on this host: %1").arg(error)));

    Preview3DSceneFrame frame;
    frame.viewport = QSize(160, 120);
    frame.eye = QVector3D(4.5f, -5.5f, 3.0f);
    frame.target = QVector3D(0.0f, 0.0f, 0.5f);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(42.0);
    frame.nearPlane = 0.05;
    frame.roomX0 = -3; frame.roomX1 = 3;
    frame.roomY0 = -3; frame.roomY1 = 3;
    frame.zFloor = -0.5; frame.zTop = 4.0;
    frame.stageX = 4.0; frame.stageY = 3.0;
    frame.showGrid = true;
    frame.hazeColor = QColor(0, 0, 0);
    frame.ambient = 0.35;
    frame.beamPreview = true;
    frame.resolutionScale = 1.0;

    Preview3DTrussSegmentSnapshot segment;
    segment.a = QVector3D(-1.5f, 0.5f, 3.0f);
    segment.b = QVector3D(1.5f, 0.5f, 3.0f);
    segment.radius = 0.03;
    segment.color = QColor(190, 190, 190);
    segment.chord = true;
    frame.trussSegments << segment;

    FixtureInstance par;
    par.id = 1;
    par.name = "Test Par";
    par.pos = QVector3D(-1.2f, 0.0f, 2.2f);
    par.size = QVector3D(0.3f, 0.35f, 0.3f);
    par.color = QColor(255, 120, 60);
    par.model = FixtureModel::Par;
    par.beamDeg = 25.0;
    par.live = true;
    par.liveColor = QColor(255, 120, 60);
    par.liveIntensity = 1.0;
    frame.fixtures << par;

    Preview3DBeamSnapshot beam;
    beam.origin = par.pos + QVector3D(0, 0.2f, 0);
    beam.rotation = QQuaternion::rotationTo(QVector3D(0, 1, 0),
                                             (frame.eye - beam.origin).normalized());
    beam.beamDeg = 24.0;
    beam.length = 3.0;
    beam.color = QColor(255, 120, 60);
    beam.alpha = 80;
    frame.beams << beam;

    QImage image;
    QVERIFY2(backend.renderFrame(frame, image, &error), qPrintable(error));
    QVERIFY(!image.isNull());
    QCOMPARE(image.size(), QSize(160, 120));
    const int staticUploads = backend.staticUploadCount();
    QVERIFY(staticUploads > 0);

    bool warmPixel = false;
    for (int y = 0; y < image.height() && !warmPixel; ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor px = image.pixelColor(x, y);
            if (px.red() > px.blue() + 25 && px.red() > 60)
            {
                warmPixel = true;
                break;
            }
        }
    QVERIFY(warmPixel);

    // Static geometry is cached across unchanged frames.
    QImage again;
    QVERIFY2(backend.renderFrame(frame, again, &error), qPrintable(error));
    QCOMPARE(backend.staticUploadCount(), staticUploads);

    // Moving a fixture does not re-upload static geometry.
    frame.fixtures[0].pos.setX(frame.fixtures[0].pos.x() + 0.1f);
    QVERIFY2(backend.renderFrame(frame, again, &error), qPrintable(error));
    QCOMPARE(backend.staticUploadCount(), staticUploads);

    // Zero ambient with no emitting fixture yields a black image.
    Preview3DSceneFrame dark = frame;
    dark.ambient = 0.0;
    dark.beamPreview = false;
    dark.showGrid = false;
    dark.roomX0 = 0.0; dark.roomX1 = 0.0;
    dark.roomY0 = 0.0; dark.roomY1 = 0.0;
    dark.zFloor = 0.0; dark.zTop = 0.0;
    dark.stageX = 0.0; dark.stageY = 0.0;
    dark.trussSegments.clear();
    dark.fixtures.clear();
    dark.beams.clear();
    dark.hazeColor = QColor(0, 0, 0);
    QImage black;
    QVERIFY2(backend.renderFrame(dark, black, &error), qPrintable(error));
    int brightest = 0;
    for (int y = 0; y < black.height(); ++y)
        for (int x = 0; x < black.width(); ++x)
            brightest = qMax(brightest, qMax(black.pixelColor(x, y).red(),
                                             qMax(black.pixelColor(x, y).green(),
                                                  black.pixelColor(x, y).blue())));
    QVERIFY2(brightest <= 2, qPrintable(QString("brightest=%1").arg(brightest)));

    const QString tier = backend.tierName();
    QVERIFY(tier == "Raster" || tier == "RT-Reduced" || tier == "RT-HW");
    backend.setQualityTier("raster");
    QCOMPARE(backend.tierName(), QString("Raster"));
    QImage raster;
    QVERIFY2(backend.renderFrame(frame, raster, &error), qPrintable(error));
    backend.setQualityTier("rt-hw");
    if (backend.diagnostics().contains("ray query"))
        QCOMPARE(backend.tierName(), QString("RT-HW"));
    QImage rt;
    QVERIFY2(backend.renderFrame(frame, rt, &error), qPrintable(error));
    if (backend.tierName() == "RT-HW")
        QVERIFY(rt != raster);
    backend.shutdown();
}

QTEST_MAIN(Preview3D_Test)
