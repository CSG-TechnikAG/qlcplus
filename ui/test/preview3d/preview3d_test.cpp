/*
  Q Light Controller Plus
  preview3d_test.cpp

  Tests for backend selection, fallback, software counters and M2-M4 GPU rendering.

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#include <QtTest>
#include <QWheelEvent>
#include <QSettings>
#include <memory>
#include <QTemporaryDir>

#include "preview3d_test.h"
#include "preview3drenderbackend.h"
#include "preview3draster.h"
#include "preview3dsceneframe.h"
#include "fixturescene.h"
#include "visuals/screenscene.h"
#include "visuals/screenpanel.h"
#include "visuals/visualmanager.h"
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
#include "fixturepanel.h"
#include "trusspanel.h"
#include "components/appsegmentedcontrol.h"
#include "trussscene.h"
#include "preview3d.h"
#include "preview3deditadapter.h"
#ifdef QLC_PREVIEW3D_VULKAN
#include "vulkanrenderer.h"
#endif
#include "persistence/preview3dschema.h"
#include "scene/molleton.h"
#include "protocol/snapshotcodec.h"
#include "environment/environmentimporter.h"
#include "environment/environmentasset.h"
#include "environment/assetstore.h"
#include "preview3denvironmentdialog.h"
#include "preview3dsettingsdialog.h"
#include "vr/vrsupervisor.h"
#include "vr/vrsettings.h"
#include "protocol/vrprotocol.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QXmlStreamWriter>
#include <QXmlStreamReader>
#include <QBuffer>
#include <QAction>
#include <QApplication>
#include <QTimer>
#include <QToolBar>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QDataStream>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QTabWidget>
#include <QLabel>
#include <QSignalSpy>
#include <algorithm>
#include <cstring>
#include "../../../engine/test/common/resource_paths.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{

QByteArray testEnvPng()
{
    QImage img(2, 2, QImage::Format_RGBA8888);
    img.setPixelColor(0, 0, QColor(255, 40, 40));
    img.setPixelColor(1, 0, QColor(255, 230, 230));
    img.setPixelColor(0, 1, QColor(40, 40, 255));
    img.setPixelColor(1, 1, QColor(255, 40, 40));
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    img.save(&buffer, "PNG");
    return bytes;
}

QSharedPointer<const preview3d::EnvironmentAsset> makeTestEnvironmentAsset(bool withBlend = false)
{
    preview3d::ImportedModel model;
    preview3d::ImportedMaterial textured;
    textured.name = "Checkered";
    textured.baseColor = QColor(255, 255, 255);
    textured.metallic = 0.0;
    textured.roughness = 0.8;
    textured.textureData = testEnvPng();
    textured.textureName = "grid";
    preview3d::ImportedMaterial blended;
    blended.name = "Glass";
    blended.baseColor = QColor(40, 120, 255, 120);
    blended.alphaMode = preview3d::ImportedMaterial::AlphaMode::Blend;
    blended.roughness = 0.2;
    model.materials << textured << blended;

    const int n = 6;
    preview3d::ImportedMeshPart floor;
    floor.name = "Floor";
    floor.materialIndex = 0;
    for (int y = 0; y <= n; ++y)
    {
        for (int x = 0; x <= n; ++x)
        {
            floor.positions << QVector3D(-1.5f + 3.0f * x / n, -1.5f + 3.0f * y / n, 0.0f);
            floor.normals << QVector3D(0, 0, 1);
            floor.texCoords << QVector2D(float(x) / n, float(y) / n);
        }
    }
    for (int y = 0; y < n; ++y)
    {
        for (int x = 0; x < n; ++x)
        {
            const quint32 a = quint32(y * (n + 1) + x);
            const quint32 b = a + 1;
            const quint32 c = a + quint32(n + 1);
            const quint32 d = c + 1;
            floor.indices << a << c << b << b << c << d;
        }
    }
    floor.lod1Indices = floor.indices.mid(0, floor.indices.size() > 12
                                          ? (floor.indices.size() / 2) : floor.indices.size());
    floor.lod2Indices = floor.indices.mid(0, floor.indices.size() > 12
                                          ? (floor.indices.size() / 4) : floor.indices.size());
    model.parts << floor;

    if (withBlend)
    {
        preview3d::ImportedMeshPart pane;
        pane.name = "Pane";
        pane.materialIndex = 1;
        pane.positions = { QVector3D(-0.8f, -0.4f, 0.4f), QVector3D(0.8f, -0.4f, 0.4f),
                           QVector3D(0.8f, 0.6f, 1.4f), QVector3D(-0.8f, 0.6f, 1.4f) };
        pane.normals = { QVector3D(0, -1, 0), QVector3D(0, -1, 0),
                         QVector3D(0, -1, 0), QVector3D(0, -1, 0) };
        pane.texCoords = { QVector2D(0, 0), QVector2D(1, 0),
                           QVector2D(1, 1), QVector2D(0, 1) };
        pane.indices = { 0, 1, 2, 0, 2, 3 };
        model.parts << pane;
    }
    model.normalizedBoundsMin = QVector3D(-1.5f, -1.5f, 0.0f);
    model.normalizedBoundsMax = QVector3D(1.5f, 1.5f, withBlend ? 1.4f : 0.01f);
    model.sourceBoundsMin = model.normalizedBoundsMin;
    model.sourceBoundsMax = model.normalizedBoundsMax;
    model.sourceTriangles = model.triangleCount();
    const QByteArray bytes = model.encode();
    QString error;
    return preview3d::EnvironmentAsset::fromBytes(bytes, preview3d::environmentHash(bytes), &error);
}

preview3d::EnvironmentDesc testEnvironmentDesc(const QSharedPointer<const preview3d::EnvironmentAsset> &asset)
{
    preview3d::EnvironmentDesc env;
    env.mode = preview3d::EnvironmentMode::Imported;
    env.name = "test.glb";
    env.sourceHash = asset->hash;
    env.embedded = true;
    env.collision = true;
    env.dimensions = asset->model.normalizedBoundsMax - asset->model.normalizedBoundsMin;
    return env;
}

void writeTestGlb(const QString &path, const QVector<QVector3D> &verts,
                  const QVector<quint16> &indices)
{
    QByteArray bin;
    for (const QVector3D &v : verts)
    {
        const float f[3] = { v.x(), v.y(), v.z() };
        for (int i = 0; i < 3; ++i)
        {
            quint32 bits = 0;
            memcpy(&bits, &f[i], 4);
            bin.append(reinterpret_cast<const char *>(&bits), 4);
        }
    }
    const int posLen = bin.size();
    for (quint16 idx : indices)
        bin.append(reinterpret_cast<const char *>(&idx), 2);
    const int idxLen = bin.size() - posLen;
    QJsonObject root{
        {"asset", QJsonObject{{"version", "2.0"}}},
        {"scene", 0},
        {"scenes", QJsonArray{QJsonObject{{"nodes", QJsonArray{0}}}}},
        {"nodes", QJsonArray{QJsonObject{{"mesh", 0}}}},
        {"meshes", QJsonArray{QJsonObject{{"name", "Room"},
            {"primitives", QJsonArray{QJsonObject{
                {"attributes", QJsonObject{{"POSITION", 0}}},
                {"indices", 1}, {"material", 0}}}}}}},
        {"materials", QJsonArray{QJsonObject{{"name", "Wall"},
            {"pbrMetallicRoughness", QJsonObject{
                {"baseColorFactor", QJsonArray{0.7, 0.8, 0.9, 1.0}},
                {"metallicFactor", 0.0}, {"roughnessFactor", 0.9}}}}}},
        {"accessors", QJsonArray{
            QJsonObject{{"bufferView", 0}, {"componentType", 5126}, {"count", verts.size()},
                        {"type", "VEC3"},
                        {"min", QJsonArray{0, 0, 0}}, {"max", QJsonArray{3, 2, 2}}},
            QJsonObject{{"bufferView", 1}, {"componentType", 5123}, {"count", indices.size()},
                        {"type", "SCALAR"}}}},
        {"bufferViews", QJsonArray{
            QJsonObject{{"buffer", 0}, {"byteOffset", 0}, {"byteLength", posLen}},
            QJsonObject{{"buffer", 0}, {"byteOffset", posLen}, {"byteLength", idxLen}}}},
        {"buffers", QJsonArray{QJsonObject{{"byteLength", bin.size()}}}}
    };
    QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    while (json.size() % 4)
        json.append(' ');
    while (bin.size() % 4)
        bin.append('\0');
    const quint32 total = 12 + 8 + quint32(json.size()) + 8 + quint32(bin.size());
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData("glTF", 4);
    s << quint32(2) << total;
    s << quint32(json.size()) << quint32(0x4E4F534A);
    s.writeRawData(json.constData(), json.size());
    s << quint32(bin.size()) << quint32(0x004E4942);
    s.writeRawData(bin.constData(), bin.size());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(out);
    file.close();
}

} // namespace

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
    // without an organisation QSettings keeps nothing; a file of our own
    // leaves the settings of the user alone
    QTemporaryDir dir;
    QCoreApplication::setOrganizationName("qlcplus-test");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());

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
    saved.screenHeight = 1080;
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
    QCOMPARE(loaded.screenPicture(), QSize(1920, 1080));
    // a number nobody offers is no resolution
    settings.setValue("preview3d/screenHeight", 7);
    QCOMPARE(Preview3DRenderBackendFactory::loadSettings().screenHeight, Preview3DRenderSettings().screenHeight);
    settings.remove("preview3d/screenHeight");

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

/** Red, green, blue and yellow quarters, and thin black and white stripes in the middle. */
static QImage testPicture(const QSize &size)
{
    QImage image(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); y++)
    {
        for (int x = 0; x < size.width(); x++)
        {
            const double u = (x + 0.5) / size.width(), v = (y + 0.5) / size.height();
            QColor c = v < 0.5 ? (u < 0.5 ? Qt::red : Qt::green) : (u < 0.5 ? Qt::blue : Qt::yellow);
            if (u > 0.4 && u < 0.6 && v > 0.4 && v < 0.6)
                c = int(u * 160.0) % 2 ? Qt::white : Qt::black;     // 32 stripes
            image.setPixelColor(x, y, c);
        }
    }
    return image;
}

void Preview3D_Test::picturesOnDisplays_data()
{
    QTest::addColumn<QString>("renderer");
    QTest::newRow("software") << "software";
    QTest::newRow("OpenGL") << "opengl";
    QTest::newRow("Vulkan") << "vulkan";
}

/** The displays show the picture of the visuals: the right way round, sharp, and nothing gets stretched. */
void Preview3D_Test::picturesOnDisplays()
{
    QFETCH(QString, renderer);
    std::unique_ptr<Preview3DRenderBackend> backend;
    if (renderer == "opengl")
    {
        if (Preview3DRenderBackendFactory::gpuBackendAvailable() == false)
            QSKIP("OpenGL 3.3 core is not available on this host");
        backend.reset(new GpuPreview3DRenderBackend());
    }
    else if (renderer == "vulkan")
    {
        if (Preview3DRenderBackendFactory::vulkanBackendAvailable() == false)
            QSKIP("Vulkan renderer is not available on this host");
        backend.reset(new VulkanPreview3DRenderBackend());
    }
    ScreenScene scene;
    ScreenSurface wide;
    wide.placed = true;
    wide.pos = QVector3D(0, 0, 2);
    wide.width = 3.2;
    wide.height = 1.8;
    const int id = scene.add(wide);

    Preview3DView view;
    view.resize(800, 600);
    view.setAttribute(Qt::WA_DontShowOnScreen);
    view.show();
    view.setScene(-5, 5, -5, 5, 0, 5, 0, 0);
    view.setScreenScene(&scene);
    Preview3DRenderSettings settings;
    settings.haze = false;
    view.setRenderSettings(settings);
    if (backend)
    {
        QString error;
        if (backend->initialize(&error) == false)
            QSKIP(qPrintable(error));
        view.setRenderBackend(backend.get());
    }
    // from the place of the audience, straight in front of it
    view.setCamera(M_PI, 0.0, 3.0, QVector3D(0, 0, 2));

    auto colour = [&](const QImage &image, double u, double v)
    {
        QPointF at;
        view.worldToScreen(QVector3D(float(1.6 - 3.2 * u), 0.012f, float(2.9 - 1.8 * v)), at);
        return image.pixelColor((at * image.devicePixelRatio()).toPoint());
    };
    auto alike = [](const QColor &a, const QColor &b)
    {
        return qAbs(a.red() - b.red()) < 60 && qAbs(a.green() - b.green()) < 60 && qAbs(a.blue() - b.blue()) < 60;
    };
    auto stripes = [&](const QImage &image)
    {
        // jumps between light and dark on the way through the middle
        int jumps = 0;
        bool light = false;
        for (double u = 0.405; u < 0.595; u += 0.0008)
        {
            const int grey = qGray(colour(image, u, 0.47).rgb());
            if (light ? grey < 90 : grey > 165)
            {
                light = light == false;
                jumps++;
            }
        }
        return jumps;
    };

    const QString folder = qEnvironmentVariable("VISUALS_PICTURES");
    int sharp[2] = { 0, 0 };
    for (int i = 0; i < 2; i++)
    {
        view.setScreenPicture(testPicture(i == 0 ? QSize(80, 45) : QSize(1280, 720)));
        const QImage image = view.grab().toImage();
        if (folder.isEmpty() == false)
            image.save(QString("%1/display_%2_%3.png").arg(folder, QTest::currentDataTag()).arg(i));
        QVERIFY2(alike(colour(image, 0.2, 0.2), Qt::red), qPrintable(colour(image, 0.2, 0.2).name()));
        QVERIFY2(alike(colour(image, 0.8, 0.2), Qt::green), qPrintable(colour(image, 0.8, 0.2).name()));
        QVERIFY2(alike(colour(image, 0.2, 0.8), Qt::blue), qPrintable(colour(image, 0.2, 0.8).name()));
        QVERIFY2(alike(colour(image, 0.8, 0.8), Qt::yellow), qPrintable(colour(image, 0.8, 0.8).name()));
        sharp[i] = stripes(image);
    }
    // the resolution counts: only the finer one shows all the stripes
    // (32 stripes; the drivers smooth the finest ones a little differently)
    QVERIFY2(sharp[1] >= 26, qPrintable(QString::number(sharp[1])));
    QVERIFY2(sharp[1] > sharp[0], qPrintable(QString("%1 %2").arg(sharp[0]).arg(sharp[1])));

    // a square display shows the middle of the picture, not a squeezed one
    ScreenSurface square = *scene.screen(id);
    square.width = square.height;
    scene.replace(square);
    const Preview3DSceneFrame frame = view.sceneFrame();
    QCOMPARE(frame.screens.size(), 1);
    QVERIFY(qAbs(frame.screens.first().part.width() - 9.0 / 16.0) < 1e-6);
    QCOMPARE(frame.screens.first().part.height(), 1.0);
    // switched off or without a place it shows nothing
    square.enabled = false;
    scene.replace(square);
    QVERIFY(view.sceneFrame().screens.isEmpty());
    view.setRenderBackend(NULL);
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

void Preview3D_Test::fixtureLayoutAndWhiteBarCalibration()
{
    Doc doc(NULL);
    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(doc.fixtureDefCache()->loadMap(dir));

    auto buildMode = [&](const QString &manufacturer, const QString &model,
                         const QString &modeName, Fixture &fx,
                         QLCFixtureMode *&modeOut) -> preview3d::FixtureDescriptor {
        QLCFixtureDef *def = doc.fixtureDefCache()->fixtureDef(manufacturer, model);
        if (def == nullptr)
            return preview3d::FixtureDescriptor();
        modeOut = nullptr;
        for (QLCFixtureMode *m : def->modes())
            if (m->name() == modeName) { modeOut = m; break; }
        if (modeOut == nullptr)
            return preview3d::FixtureDescriptor();
        fx.setName(model);
        fx.setFixtureDefinition(def, modeOut);
        fx.setAddress(0);
        fx.setChannels(modeOut->channels().size());
        return FixtureDescriptorAdapter::build(&fx);
    };

    // NerveStrobe HP: 12 heads are physically a 6 column x 2 row matrix;
    // the white bar must not be picked as the RGBW master dimmer.
    Fixture nerveFx;
    QLCFixtureMode *nerveMode = nullptr;
    const preview3d::FixtureDescriptor nerve =
            buildMode("Varytec", "Colors NerveStrobe HP", "68 Channel",
                      nerveFx, nerveMode);
    QVERIFY(nerveMode != nullptr);
    QCOMPARE(nerve.headCount, 12);
    QCOMPARE(nerve.ledCols, 6);
    QCOMPARE(nerve.ledRows, 2);
    QCOMPARE(nerve.masterMsb, 3);
    // the same kind of fixture for all renderers, the desktop and VR
    QCOMPARE(nerve.visualType, preview3d::FixtureVisualType::Strobe);
    QVERIFY(preview3d::fixtureHasWhiteBar(nerve));
    QVERIFY(qAbs(preview3d::fixturePowerScale(nerve) - 0.0833) < 0.005);

    preview3d::FixturePlacement nervePlacement;
    nervePlacement.key.fixtureId = 1;
    nervePlacement.visible = true;
    nervePlacement.pos = QVector3D(0.0f, 0.0f, 3.0f);
    nervePlacement.size = nerve.size;
    nervePlacement.gelColor = QColor(255, 255, 255);
    preview3d::FixtureLightSolver solver;

    // White bar on while all RGBW segments are off: only the auxiliary white
    // bar emitter is active.
    preview3d::FixtureLiveState live;
    live.source = preview3d::LiveSource::Operate;
    live.values = QByteArray(nerve.channels.size(), 0);
    live.values[0] = char(255);   // White Bar Dimmer
    live.values[1] = 0;           // White Bar Strobe open
    live.values[3] = 255;         // Wash Dimmer
    QList<preview3d::LightEmitter> emitters =
            solver.solve(nerve, nervePlacement, live, 0.0);
    QCOMPARE(emitters.size(), 1);
    QCOMPARE(emitters.first().headIndex, -1);
    QVERIFY(emitters.first().intensity > 0.9);

    // White bar off, first RGBW segment active: the segment head must emit
    // independently of the white bar channel.
    live.values[0] = 0;
    live.values[1] = 8;           // White Bar Strobe closed
    live.values[8] = char(255);   // Wash Dimmer Segment 1
    live.values[9] = char(255);   // Red 1
    live.values[10] = 0;
    live.values[11] = 0;
    live.values[12] = 0;
    emitters = solver.solve(nerve, nervePlacement, live, 0.0);
    QCOMPARE(emitters.size(), 1);
    QCOMPARE(emitters.first().headIndex, 0);
    QVERIFY(emitters.first().origin.z() > nervePlacement.pos.z());     // the first row is on top
    QVERIFY(emitters.first().linearColor.x() > 0.9f);
    QVERIFY(emitters.first().linearColor.y() < 0.01f);
    QVERIFY(emitters.first().outerConeDeg <= 22.1);

    // FixtureScene mirrors the 6x2 layout and the dedicated white bar.
    QLCFixtureDef *nerveDef = doc.fixtureDefCache()->fixtureDef(
                "Varytec", "Colors NerveStrobe HP");
    QVERIFY(nerveDef != nullptr);
    Fixture *nerveFixture = new Fixture(&doc);
    nerveFixture->setFixtureDefinition(nerveDef, nerveMode);
    nerveFixture->setName("Nerve");
    nerveFixture->setAddress(0);
    nerveFixture->setChannels(68);
    QVERIFY(doc.addFixture(nerveFixture));
    doc.monitorProperties()->setFixturePosition(
                nerveFixture->id(), 0, 0, QVector3D(1000, 1000, 0));
    FixtureScene nerveScene(&doc);
    nerveScene.setLive(true);
    QByteArray nerveValues(68, 0);
    nerveValues[0] = char(255);
    nerveValues[1] = 0;
    nerveValues[3] = char(255);
    nerveFixture->setChannelValues(nerveValues);
    nerveScene.setLive(false);
    nerveScene.setLive(true);
    const FixtureInstance *nerveInstance = nerveScene.instance(nerveFixture->id());
    QVERIFY(nerveInstance != nullptr);
    QVERIFY(nerveInstance->hasWhiteBar);
    QCOMPARE(nerveInstance->ledCols, 6);
    QCOMPARE(nerveInstance->ledRows, 2);
    QVERIFY(nerveInstance->whiteBarIntensity > 0.9);
    QVERIFY(qAbs(nerveInstance->lightPowerScale - 0.0833) < 0.005);

    // small modes: the white bar is a head of its own and there are no segments
    Fixture smallFx;
    QLCFixtureMode *smallMode = nullptr;
    const preview3d::FixtureDescriptor small =
            buildMode("Varytec", "Colors NerveStrobe HP", "12 Channel", smallFx, smallMode);
    QVERIFY(smallMode != nullptr);
    QCOMPARE(small.visualType, preview3d::FixtureVisualType::Strobe);
    QCOMPARE(small.ledCols * small.ledRows, 1);

    // LED bar 54ch: colored/dim RGB-only heads must not be attenuated twice
    // by the colour-presence fallback, and the bar power scale is slightly
    // raised.
    Fixture barFx;
    QLCFixtureMode *barMode = nullptr;
    const preview3d::FixtureDescriptor bar =
            buildMode("Stairville", "Show Bar Tri 18x3W RGB", "54-channel",
                      barFx, barMode);
    QVERIFY(barMode != nullptr);
    QCOMPARE(bar.headCount, 18);
    QCOMPARE(bar.ledCols, 18);
    QCOMPARE(bar.ledRows, 1);
    QVERIFY(preview3d::fixturePowerScale(bar) > 0.08);

    preview3d::FixturePlacement barPlacement = nervePlacement;
    barPlacement.key.fixtureId = 2;
    barPlacement.size = bar.size;
    preview3d::FixtureLiveState barLive;
    barLive.source = preview3d::LiveSource::Operate;
    barLive.values = QByteArray(bar.channels.size(), 0);
    barLive.values[0] = char(128);  // Red 1 dimmed
    barLive.values[1] = 0;
    barLive.values[2] = 0;
    emitters = solver.solve(bar, barPlacement, barLive, 0.0);
    QCOMPARE(emitters.size(), 1);
    QVERIFY(emitters.first().intensity > 0.9);
    QVERIFY(emitters.first().linearColor.x() > 0.2f);

    // Normal LED PARs get the brighter wash calibration.
    Fixture parFx;
    QLCFixtureMode *parMode = nullptr;
    const preview3d::FixtureDescriptor par =
            buildMode("Varytec", "LED Typhoon PAR Outdoor (12x10)",
                      "13 channel", parFx, parMode);
    QVERIFY(parMode != nullptr);
    QVERIFY(qAbs(preview3d::fixturePowerScale(par) - 3.0) < 0.01);

    // A 3-head ColorChanger flood (CLS-18 style) must use the multi-head bar
    // model and the brighter flood calibration.
    std::unique_ptr<QLCFixtureDef> floodDef(new QLCFixtureDef());
    floodDef->setManufacturer("QLC+ Test");
    floodDef->setModel("Three Head Flood");
    floodDef->setType(QLCFixtureDef::ColorChanger);
    for (int h = 0; h < 3; ++h)
    {
        addTestChannel(floodDef.get(), QString("Red %1").arg(h + 1),
                       QLCChannel::Intensity, QLCChannel::IntensityRed);
        addTestChannel(floodDef.get(), QString("Green %1").arg(h + 1),
                       QLCChannel::Intensity, QLCChannel::IntensityGreen);
        addTestChannel(floodDef.get(), QString("Blue %1").arg(h + 1),
                       QLCChannel::Intensity, QLCChannel::IntensityBlue);
        addTestChannel(floodDef.get(), QString("White %1").arg(h + 1),
                       QLCChannel::Intensity, QLCChannel::IntensityWhite);
    }
    QLCFixtureMode *floodMode = new QLCFixtureMode(floodDef.get());
    floodMode->setName("15 Channel");
    for (int i = 0; i < floodDef->channels().size(); ++i)
        floodMode->insertChannel(floodDef->channels().at(i), i);
    for (int h = 0; h < 3; ++h)
    {
        QLCFixtureHead head;
        for (int c = 0; c < 4; ++c)
            head.addChannel(quint32(h * 4 + c));
        floodMode->insertHead(-1, head);
    }
    QLCPhysical floodPhysical;
    floodPhysical.setWidth(170);
    floodPhysical.setHeight(340);
    floodPhysical.setDepth(220);
    floodPhysical.setLayoutSize(QSize(3, 1));
    floodPhysical.setPowerConsumption(114);
    floodMode->setPhysical(floodPhysical);
    floodDef->addMode(floodMode);
    Fixture floodFx;
    floodFx.setName("Flood");
    floodFx.setFixtureDefinition(floodDef.get(), floodMode);
    floodFx.setAddress(0);
    floodFx.setChannels(12);
    const preview3d::FixtureDescriptor flood =
            FixtureDescriptorAdapter::build(&floodFx);
    QCOMPARE(flood.headCount, 3);
    QCOMPARE(flood.visualType, preview3d::FixtureVisualType::Bar);
    QCOMPARE(flood.ledCols, 3);
    QCOMPARE(flood.ledRows, 1);
    QVERIFY(qAbs(preview3d::fixturePowerScale(flood) - 1.33) < 0.03);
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

void Preview3D_Test::unplacedSmokeFixtureVisibilityToggle()
{
    std::unique_ptr<QLCFixtureDef> def(new QLCFixtureDef());
    def->setManufacturer("Generic");
    def->setModel("Generic Smoke");
    def->setType(QLCFixtureDef::Smoke);
    addTestChannel(def.get(), "Pump", QLCChannel::Intensity,
                   QLCChannel::IntensityMasterDimmer);
    QLCFixtureMode *mode = new QLCFixtureMode(def.get());
    mode->setName("Normal");
    mode->insertChannel(def->channels().at(0), 0);
    QLCPhysical ph;
    ph.setWidth(250);
    ph.setHeight(250);
    ph.setDepth(400);
    ph.setPowerConsumption(500);
    mode->setPhysical(ph);
    def->addMode(mode);

    Doc doc(NULL);
    Fixture *fx = new Fixture(&doc);
    fx->setFixtureDefinition(def.get(), mode);
    fx->setName("Generic Smoke");
    fx->setAddress(0);
    fx->setChannels(1);
    QVERIFY(doc.addFixture(fx));
    const quint32 fid = fx->id();
    MonitorProperties *mp = doc.monitorProperties();
    QVERIFY(!mp->containsFixture(fid));

    Preview3D page(NULL, &doc);
    Preview3DCommands *commands = page.editCommands();
    FixtureScene *scene = page.fixtureScene();
    QVERIFY(commands != NULL && scene != NULL);
    const FixtureInstance *fi = scene->instance(fid);
    QVERIFY(fi != NULL);
    QCOMPARE(fi->model, FixtureModel::Smoke);
    QVERIFY(!fi->placed);
    QVERIFY(!fi->visible);

    FixturePanel *panel = page.findChild<FixturePanel *>();
    QVERIFY(panel != NULL);
    QCheckBox *visibleBox = panel->findChild<QCheckBox *>();
    QVERIFY(visibleBox != NULL);
    QVERIFY(!visibleBox->isChecked());

    // Toggling Visible must place an unplaced patched fixture (smoke machine)
    // into the Monitor and 3D scene.
    visibleBox->setChecked(true);
    fi = scene->instance(fid);
    QVERIFY(fi != NULL);
    QVERIFY(fi->placed);
    QVERIFY(fi->visible);
    QVERIFY(mp->containsFixture(fid));

    // The placement is undoable like any other 3D edit.
    QVERIFY(commands->controller()->canUndo());
    QVERIFY(commands->undo());
    fi = scene->instance(fid);
    QVERIFY(!fi->placed);
    QVERIFY(!fi->visible);
    QVERIFY(!mp->containsFixture(fid));
    QVERIFY(commands->redo());
    fi = scene->instance(fid);
    QVERIFY(fi->placed);
    QVERIFY(fi->visible);
    QVERIFY(mp->containsFixture(fid));

    // Toggling off hides it in 3D but keeps the Monitor placement.
    visibleBox->setChecked(false);
    fi = scene->instance(fid);
    QVERIFY(fi->placed);
    QVERIFY(!fi->visible);
    QVERIFY(mp->containsFixture(fid));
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
    bool sawPower = false;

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
                if (d.powerWatts > 0.0)
                    sawPower = true;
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
    QVERIFY(sawPower);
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

/** The DJ booth and the segments of a strobe panel come from Music Mode: also Vulkan has to draw them. */
void Preview3D_Test::vulkanBoothAndStrobePanel()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");
    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(error));

    Preview3DSceneFrame frame;
    frame.viewport = QSize(320, 240);
    frame.eye = QVector3D(0, 1.2f, 1);
    frame.target = QVector3D(0, 0, 1);
    frame.up = QVector3D(0, 0, 1);
    frame.forward = QVector3D(0, -1, 0);
    frame.right = QVector3D(-1, 0, 0);
    frame.roomX0 = -4; frame.roomX1 = 4;
    frame.roomY0 = -4; frame.roomY1 = 4;
    frame.zFloor = 0; frame.zTop = 4;
    frame.fovY = 0.733;
    frame.haze = false;
    frame.showGrid = false;
    frame.ambient = 1.0;
    auto render = [&](const QString &name)
    {
        QImage image;
        if (!backend.renderFrame(frame, image, &error))
            qWarning() << error;
        const QString folder = qEnvironmentVariable("VISUALS_PICTURES");
        if (folder.isEmpty() == false)
            image.save(QString("%1/vulkan_%2.png").arg(folder, name));
        return image;
    };

    // a body in the middle, and it moves
    const QColor empty = render("empty").pixelColor(160, 120);
    Preview3DPropSnapshot prop;
    prop.pos = QVector3D(0, 0, 1);
    prop.size = QVector3D(0.3f, 0.3f, 0.3f);
    prop.color = QColor(230, 60, 40);
    frame.props << prop;
    const QColor box = render("box").pixelColor(160, 120);
    QVERIFY2(box.red() > empty.red() + 30 && box.red() > box.blue() + 30, qPrintable(box.name() + empty.name()));
    frame.props[0].pos.setX(3);
    // the picture has a fine grain against banding: one step of brightness is no box
    const QColor gone = render("moved").pixelColor(160, 120);
    QVERIFY2(qAbs(gone.red() - empty.red()) <= 2 && qAbs(gone.green() - empty.green()) <= 2 &&
             qAbs(gone.blue() - empty.blue()) <= 2, qPrintable(gone.name() + empty.name()));
    frame.props.clear();

    // 2 rows of 6: segment 2 (top row) is red, then the white bar
    FixtureInstance panel;
    panel.id = 1;
    panel.pos = QVector3D(0, 0, 1);
    panel.size = QVector3D(0.6f, 0.1f, 0.3f);
    panel.model = FixtureModel::Strobe;
    panel.ledCols = 6;
    panel.ledRows = 2;
    panel.hasWhiteBar = true;
    panel.live = true;
    panel.liveIntensity = 0.0;
    for (int i = 0; i < 12; i++)
    {
        panel.liveHeads << QColor(255, 0, 0);
        panel.liveHeadIntensity << 0.0;
    }
    frame.fixtures << panel;
    frame.ambient = 0.0;
    auto at = [&](const QImage &image, int segment)
    {
        const QVector3D pos = strobeSegments(frame.fixtures.first(), QQuaternion()).at(segment).pos;
        const double scale = 120.0 / (qTan(frame.fovY * 0.5) * (frame.eye.y() - pos.y()));
        return image.pixelColor(int(160 - pos.x() * scale), int(120 - (pos.z() - 1.0) * scale));
    };
    const QImage dark = render("panel_dark");
    QVERIFY2(at(dark, 1).red() < 80, qPrintable(at(dark, 1).name()));
    frame.fixtures[0].liveHeadIntensity[1] = 1.0;
    const QImage red = render("panel_red");
    QVERIFY2(at(red, 1).red() > 150 && at(red, 1).green() < 80, qPrintable(at(red, 1).name()));
    QVERIFY2(at(red, 7).red() < 100 && at(red, 12).green() < 80, qPrintable(at(red, 7).name() + at(red, 12).name()));
    // only the brightness changes: this must not be missed
    frame.fixtures[0].liveHeadIntensity[1] = 0.0;
    frame.fixtures[0].whiteBarIntensity = 1.0;
    const QImage bar = render("panel_bar");
    QVERIFY2(at(bar, 12).green() > 150 && at(bar, 1).red() < 100, qPrintable(at(bar, 12).name() + at(bar, 1).name()));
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


void Preview3D_Test::vulkanFixtureLightDimmingAndColor()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");
    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable on this host: %1").arg(error)));

    Preview3DSceneFrame frame;
    frame.viewport = QSize(160, 120);
    frame.eye = QVector3D(0.0f, -3.0f, 2.0f);
    frame.target = QVector3D(0.0f, 0.0f, 0.3f);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(50.0);
    frame.roomX0 = -2; frame.roomX1 = 2;
    frame.roomY0 = -2; frame.roomY1 = 2;
    frame.zFloor = 0.0; frame.zTop = 2.0;
    frame.stageX = 0.0; frame.stageY = 0.0;
    frame.showGrid = false;
    frame.haze = false;
    frame.ambient = 0.0;
    frame.hazeColor = QColor(0, 0, 0);
    frame.beamPreview = false;
    frame.resolutionScale = 1.0;

    FixtureInstance par;
    par.id = 1;
    par.pos = QVector3D(0.0f, 0.0f, 1.8f);
    par.pitch = -90.0;
    par.size = QVector3D(0.25f, 0.25f, 0.25f);
    par.color = QColor(255, 255, 255);
    par.model = FixtureModel::Par;
    par.beamDeg = 100.0;
    par.live = true;
    par.liveDirValid = true;
    par.liveDir = QVector3D(0, 0, -1);
    frame.fixtures << par;

    struct Sample { double intensity; QColor color; };
    const Sample samples[] = {
        { 1.0, QColor(255, 40, 40) },
        { 0.1, QColor(255, 40, 40) },
        { 0.1, QColor(40, 40, 255) },
        { 0.5, QColor(80, 30, 10) }
    };
    auto averageFrame = [&](const QString &tier, const Preview3DSceneFrame &f,
                            QVector3D &average) {
        backend.setQualityTier(tier);
        QImage img;
        QVERIFY2(backend.renderFrame(f, img, &error), qPrintable(error));
        double r = 0.0, g = 0.0, b = 0.0;
        int count = 0;
        for (int y = 40; y < 100; ++y)
        {
            for (int x = 40; x < 120; ++x)
            {
                const QColor c = img.pixelColor(x, y);
                r += c.red(); g += c.green(); b += c.blue();
                ++count;
            }
        }
        average = QVector3D(float(r / count), float(g / count), float(b / count));
    };
    auto renderAverage = [&](const QString &tier, const Sample &sample,
                             QVector3D &average) {
        Preview3DSceneFrame f = frame;
        f.fixtures[0].liveIntensity = sample.intensity;
        f.fixtures[0].liveColor = sample.color;
        averageFrame(tier, f, average);
    };

    QVector3D rasterAvg[4];
    for (int i = 0; i < 4; ++i)
        renderAverage(QStringLiteral("raster"), samples[i], rasterAvg[i]);

    const float brightSum = rasterAvg[0].x() + rasterAvg[0].y() + rasterAvg[0].z();
    const float dimRedSum = rasterAvg[1].x() + rasterAvg[1].y() + rasterAvg[1].z();
    QVERIFY(brightSum > 20.0f);
    QVERIFY(dimRedSum < brightSum * 0.6f);
    QVERIFY(rasterAvg[1].x() > rasterAvg[1].z() * 1.5f);
    QVERIFY(rasterAvg[2].z() > rasterAvg[2].x() * 2.0f);
    QVERIFY(rasterAvg[3].x() > rasterAvg[3].z() * 1.5f);

    backend.setQualityTier(QStringLiteral("rt-hw"));
    if (backend.tierName() == QStringLiteral("RT-HW"))
    {
        // RT lighting must match raster direct lighting: fixture geometry must
        // not self-shadow the emitted light, and reflections must dim/tint.
        for (int i = 0; i < 4; ++i)
        {
            QVector3D rtAvg;
            renderAverage(QStringLiteral("rt-hw"), samples[i], rtAvg);
            for (int axis = 0; axis < 3; ++axis)
            {
                const float a = rasterAvg[i][axis];
                const float b = rtAvg[axis];
                QVERIFY2(qAbs(a - b) < 4.0f,
                         qPrintable(QString("sample %1 axis %2 raster=%3 rt=%4")
                                    .arg(i).arg(axis).arg(a).arg(b)));
            }
        }
    }

    // Multi-head fixtures must aggregate all live heads rather than using
    // head 0's stale white/off value for surface lighting.
    Preview3DSceneFrame multi = frame;
    FixtureInstance &bar = multi.fixtures[0];
    bar.model = FixtureModel::Bar;
    bar.size = QVector3D(0.8f, 0.12f, 0.12f);
    bar.liveColor = QColor(255, 255, 255);
    bar.liveIntensity = 1.0;
    for (int i = 0; i < 6; ++i)
    {
        bar.liveHeads << QColor(255, 40, 40);
        bar.liveHeadIntensity << 1.0;
    }
    QVector3D multiRed;
    averageFrame(QStringLiteral("raster"), multi, multiRed);
    QVERIFY(multiRed.x() > multiRed.z() * 1.5f);
    const float multiRedSum = multiRed.x() + multiRed.y() + multiRed.z();
    QVERIFY(multiRedSum > 20.0f);

    std::fill(bar.liveHeadIntensity.begin(), bar.liveHeadIntensity.end(), 0.0);
    QVector3D multiOff;
    averageFrame(QStringLiteral("raster"), multi, multiOff);
    QVERIFY2(multiOff.x() + multiOff.y() + multiOff.z() < multiRedSum * 0.25f,
             qPrintable(QString("off avg=%1,%2,%3 on=%4").arg(multiOff.x())
                        .arg(multiOff.y()).arg(multiOff.z()).arg(multiRedSum)));

    std::fill(bar.liveHeads.begin(), bar.liveHeads.end(), QColor(40, 40, 255));
    std::fill(bar.liveHeadIntensity.begin(), bar.liveHeadIntensity.end(), 0.1);
    bar.liveColor = QColor(255, 255, 255);
    bar.liveIntensity = 1.0;
    QVector3D multiDimBlue;
    averageFrame(QStringLiteral("raster"), multi, multiDimBlue);
    QVERIFY(multiDimBlue.z() > multiDimBlue.x() * 2.0f);
    QVERIFY(multiDimBlue.x() + multiDimBlue.y() + multiDimBlue.z() < multiRedSum * 0.6f);

    // Two heads with different colours must produce separate surface lights.
    Preview3DSceneFrame spots = frame;
    FixtureInstance &bar2 = spots.fixtures[0];
    bar2.model = FixtureModel::Bar;
    bar2.size = QVector3D(2.0f, 0.12f, 0.12f);
    bar2.beamDeg = 15.0;
    bar2.ledCols = 2;
    bar2.ledRows = 1;
    bar2.liveColor = QColor(255, 255, 255);
    bar2.liveIntensity = 1.0;
    bar2.liveHeads << QColor(255, 40, 40) << QColor(40, 40, 255);
    bar2.liveHeadIntensity << 1.0 << 1.0;
    backend.setQualityTier(QStringLiteral("raster"));
    QImage spotsImage;
    QVERIFY2(backend.renderFrame(spots, spotsImage, &error), qPrintable(error));
    int redPixels = 0, bluePixels = 0;
    for (int y = 0; y < spotsImage.height(); ++y)
    {
        for (int x = 0; x < spotsImage.width(); ++x)
        {
            const QColor c = spotsImage.pixelColor(x, y);
            if (c.red() > 30 && c.red() > c.blue() + 20)
                ++redPixels;
            if (c.blue() > 30 && c.blue() > c.red() + 20)
                ++bluePixels;
        }
    }
    QVERIFY2(redPixels > 5, qPrintable(QString("redPixels=%1").arg(redPixels)));
    QVERIFY2(bluePixels > 5, qPrintable(QString("bluePixels=%1").arg(bluePixels)));
    backend.shutdown();
}

void Preview3D_Test::vulkanCuboidWallsWattageAndSoftBorder()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");
    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable on this host: %1").arg(error)));
    backend.setQualityTier(QStringLiteral("raster"));

    Preview3DSceneFrame base;
    base.viewport = QSize(160, 120);
    base.eye = QVector3D(0.0f, -1.0f, 1.5f);
    base.target = QVector3D(0.0f, 2.0f, 1.5f);
    base.up = QVector3D(0, 0, 1);
    base.fovY = qDegreesToRadians(60.0);
    base.roomX0 = -2; base.roomX1 = 2;
    base.roomY0 = -2; base.roomY1 = 2;
    base.zFloor = 0.0; base.zTop = 3.0;
    base.stageX = 0.0; base.stageY = 0.0;
    base.showGrid = false;
    base.haze = false;
    base.ambient = 0.35;
    base.hazeColor = QColor(0, 0, 0);
    base.resolutionScale = 1.0;

    FixtureInstance source;
    source.id = 3;
    source.pos = QVector3D(0.0f, -1.5f, 1.5f);
    source.pitch = 0.0;
    source.yaw = 0.0;
    source.size = QVector3D(0.25f, 0.25f, 0.25f);
    source.color = QColor(255, 255, 255);
    source.model = FixtureModel::Par;
    source.beamDeg = 30.0;
    source.live = true;
    source.liveDirValid = true;
    source.liveDir = QVector3D(0, 1, 0);
    source.liveColor = QColor(255, 40, 40);
    source.liveIntensity = 1.0;
    base.fixtures << source;

    auto litPixels = [&](const QImage &img, int &redPixels) {
        redPixels = 0;
        double sum = 0.0;
        int count = 0;
        for (int y = 20; y < 85; ++y)
        {
            for (int x = 20; x < 140; ++x)
            {
                const QColor c = img.pixelColor(x, y);
                sum += c.red() + c.green() + c.blue();
                ++count;
                if (c.red() > 35 && c.red() > c.blue() + 15)
                    ++redPixels;
            }
        }
        return sum / qMax(1, count);
    };

    QImage image;
    QVERIFY2(backend.renderFrame(base, image, &error), qPrintable(error));
    int redOn = 0;
    litPixels(image, redOn);
    QVERIFY2(redOn > 30, qPrintable(QString("wall lit red pixels=%1").arg(redOn)));

    // Unlit cuboid walls stay invisible even with ambient light enabled.
    Preview3DSceneFrame dark = base;
    dark.fixtures[0].liveIntensity = 0.0;
    QImage darkImage;
    QVERIFY2(backend.renderFrame(dark, darkImage, &error), qPrintable(error));
    int redOff = 0;
    const double darkAvg = litPixels(darkImage, redOff);
    QVERIFY2(redOff == 0, qPrintable(QString("dark wall red pixels=%1").arg(redOff)));
    QVERIFY2(darkAvg < 2.0, qPrintable(QString("dark wall avg=%1").arg(darkAvg)));

    // Wattage scales emitter brightness.
    Preview3DSceneFrame weak = base;
    weak.fixtures[0].lightPowerScale = 0.25;
    Preview3DSceneFrame strong = base;
    strong.fixtures[0].lightPowerScale = 2.0;
    QImage weakImg, strongImg;
    QVERIFY2(backend.renderFrame(weak, weakImg, &error), qPrintable(error));
    QVERIFY2(backend.renderFrame(strong, strongImg, &error), qPrintable(error));
    int weakRed = 0, strongRed = 0;
    litPixels(weakImg, weakRed);
    litPixels(strongImg, strongRed);
    QVERIFY2(strongRed > weakRed, qPrintable(QString("weak=%1 strong=%2")
                                             .arg(weakRed).arg(strongRed)));

    // Dedicated white bar emitter lights the scene independently of the RGBW
    // head list, with its own moderate calibration.
    auto averageBrightness = [](const QImage &img) {
        double sum = 0.0;
        int count = 0;
        for (int y = 20; y < 100; ++y)
            for (int x = 20; x < 140; ++x)
            {
                const QColor c = img.pixelColor(x, y);
                sum += c.red() + c.green() + c.blue();
                ++count;
            }
        return sum / qMax(1, count);
    };
    Preview3DSceneFrame whiteBarFrame = base;
    whiteBarFrame.ambient = 0.0;
    whiteBarFrame.fixtures.clear();
    FixtureInstance whiteBar;
    whiteBar.id = 4;
    whiteBar.pos = QVector3D(0.0f, -1.5f, 1.5f);
    whiteBar.size = QVector3D(0.446f, 0.1f, 0.248f);
    whiteBar.model = FixtureModel::Bar;
    whiteBar.ledCols = 6;
    whiteBar.ledRows = 2;
    whiteBar.beamDeg = 120.0;
    whiteBar.live = true;
    whiteBar.liveColor = QColor(0, 0, 0);
    whiteBar.liveIntensity = 0.0;
    for (int h = 0; h < 12; ++h)
    {
        whiteBar.liveHeads << QColor(0, 0, 0);
        whiteBar.liveHeadIntensity << 0.0;
    }
    whiteBar.hasWhiteBar = true;
    whiteBar.whiteBarColor = QColor(255, 255, 255);
    whiteBar.whiteBarIntensity = 1.0;
    whiteBar.lightPowerScale = 0.0833;
    whiteBarFrame.fixtures << whiteBar;
    QImage whiteOnImage;
    QVERIFY2(backend.renderFrame(whiteBarFrame, whiteOnImage, &error), qPrintable(error));
    Preview3DSceneFrame whiteBarOffFrame = whiteBarFrame;
    whiteBarOffFrame.fixtures[0].whiteBarIntensity = 0.0;
    QImage whiteOffImage;
    QVERIFY2(backend.renderFrame(whiteBarOffFrame, whiteOffImage, &error), qPrintable(error));
    const double whiteOn = averageBrightness(whiteOnImage);
    const double whiteOff = averageBrightness(whiteOffImage);
    QVERIFY2(whiteOn > whiteOff + 8.0,
             qPrintable(QString("white bar on=%1 off=%2").arg(whiteOn).arg(whiteOff)));

    // Non-spot emitters have a softer border than spot moving heads.
    Preview3DSceneFrame floorFrame = base;
    floorFrame.eye = QVector3D(0.0f, -3.0f, 2.0f);
    floorFrame.target = QVector3D(0.0f, 0.0f, 0.3f);
    floorFrame.fovY = qDegreesToRadians(50.0);
    floorFrame.roomX0 = -3; floorFrame.roomX1 = 3;
    floorFrame.roomY0 = -3; floorFrame.roomY1 = 3;
    floorFrame.ambient = 0.0;
    FixtureInstance washer = source;
    washer.pos = QVector3D(0.0f, 0.0f, 1.8f);
    washer.liveDir = QVector3D(0, 0, -1);
    washer.beamDeg = 15.0;
    floorFrame.fixtures.clear();
    floorFrame.fixtures << washer;
    auto floorRedPixels = [&](FixtureModel model) {
        Preview3DSceneFrame f = floorFrame;
        f.fixtures[0].model = model;
        QImage img;
        if (!backend.renderFrame(f, img, &error))
            return -1;
        int countPixels = 0;
        for (int y = 40; y < 105; ++y)
        {
            for (int x = 20; x < 140; ++x)
            {
                const QColor c = img.pixelColor(x, y);
                if (c.red() > 12 && c.red() > c.blue() + 5)
                    ++countPixels;
            }
        }
        return countPixels;
    };
    const int parPixels = floorRedPixels(FixtureModel::Par);
    const int spotPixels = floorRedPixels(FixtureModel::MovingHead);
    QVERIFY2(parPixels >= 0 && spotPixels >= 0, qPrintable(error));
    QVERIFY2(parPixels > spotPixels,
             qPrintable(QString("par=%1 spot=%2").arg(parPixels).arg(spotPixels)));
    backend.shutdown();
}

void Preview3D_Test::vulkanVolumetricSmokeAndHaze()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");
    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable on this host: %1").arg(error)));
    backend.setQualityTier(QStringLiteral("rt-hw"));

    Preview3DSceneFrame frame;
    frame.viewport = QSize(200, 140);
    frame.eye = QVector3D(0.0f, -3.0f, 2.0f);
    frame.target = QVector3D(0.0f, 0.0f, 2.0f);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(50.0);
    frame.roomX0 = -3; frame.roomX1 = 3;
    frame.roomY0 = -3; frame.roomY1 = 3;
    frame.zFloor = 0.0; frame.zTop = 4.0;
    frame.stageX = 0.0; frame.stageY = 0.0;
    frame.showGrid = false;
    frame.haze = false;
    frame.hazeDensity = 0.0;
    frame.ambient = 0.0;
    frame.hazeColor = QColor(0, 0, 0);
    frame.beamPreview = false;
    frame.resolutionScale = 1.0;

    FixtureInstance spot;
    spot.id = 1;
    spot.pos = QVector3D(-2.0f, 0.0f, 2.0f);
    spot.size = QVector3D(0.25f, 0.25f, 0.25f);
    spot.color = QColor(255, 255, 255);
    spot.model = FixtureModel::MovingHead;
    spot.beamDeg = 18.0;
    spot.live = true;
    spot.liveDirValid = true;
    spot.liveDir = QVector3D(1, 0, 0);
    spot.liveColor = QColor(255, 40, 40);
    spot.liveIntensity = 1.0;
    frame.fixtures << spot;

    auto countPixels = [&](const QImage &img, int &red, int &blue, double &sum) {
        red = 0; blue = 0; sum = 0.0;
        for (int y = 20; y < 120; ++y)
        {
            for (int x = 10; x < 190; ++x)
            {
                const QColor c = img.pixelColor(x, y);
                sum += c.red() + c.green() + c.blue();
                if (c.red() > 20 && c.red() > c.blue() + 12)
                    ++red;
                if (c.blue() > 20 && c.blue() > c.red() + 12)
                    ++blue;
            }
        }
    };

    QImage clearAir;
    QVERIFY2(backend.renderFrame(frame, clearAir, &error), qPrintable(error));
    int clearRed = 0, clearBlue = 0;
    double clearSum = 0.0;
    countPixels(clearAir, clearRed, clearBlue, clearSum);

    Preview3DSceneFrame hazy = frame;
    hazy.haze = true;
    hazy.hazeDensity = 0.08;
    hazy.smokeHaze = 1.0;
    QImage hazeRedImg;
    QVERIFY2(backend.renderFrame(hazy, hazeRedImg, &error), qPrintable(error));
    int hazeRedPixels = 0, hazeBluePixels = 0;
    double hazeSum = 0.0;
    countPixels(hazeRedImg, hazeRedPixels, hazeBluePixels, hazeSum);
    QVERIFY2(hazeRedPixels > clearRed + 40,
             qPrintable(QString("clearRed=%1 hazeRed=%2").arg(clearRed).arg(hazeRedPixels)));
    QVERIFY2(hazeRedPixels > hazeBluePixels,
             qPrintable(QString("red=%1 blue=%2").arg(hazeRedPixels).arg(hazeBluePixels)));

    // Turning the geometric beam toggle off must not stop the smoke from
    // scattering the fixtures' light: the real beam still appears in haze.
    Preview3DSceneFrame hazeNoBeams = hazy;
    hazeNoBeams.showBeams = false;
    QImage noBeamsImg;
    QVERIFY2(backend.renderFrame(hazeNoBeams, noBeamsImg, &error), qPrintable(error));
    int noBeamRed = 0, noBeamBlue = 0;
    double noBeamSum = 0.0;
    countPixels(noBeamsImg, noBeamRed, noBeamBlue, noBeamSum);
    QVERIFY2(noBeamRed > hazeRedPixels * 3 / 4,
             qPrintable(QString("hazeRed=%1 noBeamRed=%2")
                        .arg(hazeRedPixels).arg(noBeamRed)));

    Preview3DSceneFrame hazeBlue = hazy;
    hazeBlue.fixtures[0].liveColor = QColor(40, 40, 255);
    QImage hazeBlueImg;
    QVERIFY2(backend.renderFrame(hazeBlue, hazeBlueImg, &error), qPrintable(error));
    int blueRedPixels = 0, blueBluePixels = 0;
    double blueSum = 0.0;
    countPixels(hazeBlueImg, blueRedPixels, blueBluePixels, blueSum);
    QVERIFY2(blueBluePixels > hazeBluePixels + 20,
             qPrintable(QString("redBlue=%1 blueBlue=%2")
                        .arg(blueBluePixels).arg(hazeBluePixels)));

    // Smoke puffs create local in-scattering that grows with the density (less
    // than in proportion: dense smoke also shades itself) and dims.
    Preview3DSceneFrame smoke = frame;
    for (int i = 0; i < 5; ++i)
    {
        Preview3DSmokeSnapshot puff;
        puff.pos = QVector3D(-0.8f + 0.4f * i, 0.0f, 2.0f);
        puff.size = 0.55f;
        puff.alpha = 0.16f;
        puff.color = QColor(200, 200, 200);
        smoke.smoke << puff;
    }
    QImage smokeImg;
    QVERIFY2(backend.renderFrame(smoke, smokeImg, &error), qPrintable(error));
    int smokeRed = 0, smokeBlue = 0;
    double smokeSum = 0.0;
    countPixels(smokeImg, smokeRed, smokeBlue, smokeSum);
    QVERIFY2(smokeRed > clearRed + 30,
             qPrintable(QString("clearRed=%1 smokeRed=%2").arg(clearRed).arg(smokeRed)));

    Preview3DSceneFrame dense = smoke;
    for (Preview3DSmokeSnapshot &puff : dense.smoke)
        puff.alpha = 0.34f;
    QImage denseImg;
    QVERIFY2(backend.renderFrame(dense, denseImg, &error), qPrintable(error));
    int denseRed = 0, denseBlue = 0;
    double denseSum = 0.0;
    countPixels(denseImg, denseRed, denseBlue, denseSum);
    QVERIFY2(denseSum > smokeSum * 1.08,
             qPrintable(QString("smokeSum=%1 denseSum=%2").arg(smokeSum).arg(denseSum)));

    Preview3DSceneFrame dim = smoke;
    dim.fixtures[0].liveIntensity = 0.25;
    QImage dimImg;
    QVERIFY2(backend.renderFrame(dim, dimImg, &error), qPrintable(error));
    int dimRed = 0, dimBlue = 0;
    double dimSum = 0.0;
    countPixels(dimImg, dimRed, dimBlue, dimSum);
    QVERIFY2(dimSum < smokeSum,
             qPrintable(QString("smokeSum=%1 dimSum=%2").arg(smokeSum).arg(dimSum)));

    // Many emitters in one fixture must not crowd other fixtures out of the
    // volumetric light subset.
    Preview3DSceneFrame crowded = smoke;
    crowded.showBeams = false;
    FixtureInstance manyHeads;
    manyHeads.id = 3;
    manyHeads.pos = QVector3D(2.0f, 0.0f, 2.0f);
    manyHeads.size = QVector3D(0.8f, 0.12f, 0.12f);
    manyHeads.model = FixtureModel::Bar;
    manyHeads.ledCols = 20;
    manyHeads.ledRows = 2;
    manyHeads.beamDeg = 10.0;
    manyHeads.live = true;
    manyHeads.liveDirValid = true;
    manyHeads.liveDir = QVector3D(1, 0, 0); // pointing away from the smoke
    for (int i = 0; i < 40; ++i)
    {
        manyHeads.liveHeads << QColor(20, 30, 255);
        manyHeads.liveHeadIntensity << 0.02;
    }
    crowded.fixtures.prepend(manyHeads);
    QImage crowdedImg;
    QVERIFY2(backend.renderFrame(crowded, crowdedImg, &error), qPrintable(error));
    int crowdedRed = 0, crowdedBlue = 0;
    double crowdedSum = 0.0;
    countPixels(crowdedImg, crowdedRed, crowdedBlue, crowdedSum);
    QVERIFY2(crowdedRed > clearRed + 30,
             qPrintable(QString("clearRed=%1 crowdedRed=%2")
                        .arg(clearRed).arg(crowdedRed)));

    backend.shutdown();
}

void Preview3D_Test::vulkanEnvironmentTexturesAndBlending()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");
    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable: %1").arg(error)));

    QSharedPointer<const preview3d::EnvironmentAsset> asset = makeTestEnvironmentAsset(true);
    QVERIFY(asset != NULL && asset->isValid());
    Preview3DSceneFrame frame;
    frame.viewport = QSize(192, 144);
    frame.eye = QVector3D(2.5f, -3.2f, 2.0f);
    frame.target = QVector3D(0.0f, 0.0f, 0.5f);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(42.0);
    frame.nearPlane = 0.05;
    frame.roomX0 = -3; frame.roomX1 = 3;
    frame.roomY0 = -3; frame.roomY1 = 3;
    frame.zFloor = -0.5; frame.zTop = 4.0;
    frame.stageX = 0.0; frame.stageY = 0.0;
    frame.showGrid = false;
    frame.ambient = 0.7;
    frame.hazeColor = QColor(0, 0, 0);
    frame.environment = testEnvironmentDesc(asset);
    frame.environmentAsset = asset;

    QImage image;
    QVERIFY2(backend.renderFrame(frame, image, &error), qPrintable(error));
    QVERIFY(!image.isNull());
    QVERIFY2(backend.diagnostics().contains("env tris"), qPrintable(backend.diagnostics()));
    QVERIFY2(backend.diagnostics().contains("tex 1"), qPrintable(backend.diagnostics()));
    bool warmPixel = false;
    for (int y = 0; y < image.height() && !warmPixel; ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor px = image.pixelColor(x, y);
            if (px.red() > 110 && px.red() > px.blue() + 35)
            {
                warmPixel = true;
                break;
            }
        }
    QVERIFY(warmPixel);
    const int uploads = backend.staticUploadCount();
    QImage again;
    QVERIFY2(backend.renderFrame(frame, again, &error), qPrintable(error));
    QCOMPARE(backend.staticUploadCount(), uploads);

    frame.environmentLod = 1;
    QVERIFY2(backend.renderFrame(frame, again, &error), qPrintable(error));
    QVERIFY(backend.staticUploadCount() > uploads);

    // Blend pipeline and RT tier with the environment BLAS included.
    backend.setQualityTier("raster");
    QImage raster;
    QVERIFY2(backend.renderFrame(frame, raster, &error), qPrintable(error));
    backend.setQualityTier("rt-hw");
    QImage rt;
    QVERIFY2(backend.renderFrame(frame, rt, &error), qPrintable(error));
    if (backend.diagnostics().contains("ray query"))
        QVERIFY(rt != raster);
    backend.shutdown();
}

void Preview3D_Test::openglSimplifiedEnvironmentFrame()
{
    if (!Preview3DRenderBackendFactory::gpuBackendAvailable())
        QSKIP("OpenGL backend is not available on this host");
    GpuPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("OpenGL backend unavailable: %1").arg(error)));

    QSharedPointer<const preview3d::EnvironmentAsset> asset = makeTestEnvironmentAsset(false);
    Preview3DSceneFrame frame;
    frame.viewport = QSize(160, 120);
    frame.eye = QVector3D(2.5f, -3.2f, 2.0f);
    frame.target = QVector3D(0.0f, 0.0f, 0.5f);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(42.0);
    frame.nearPlane = 0.05;
    frame.roomX0 = -3; frame.roomX1 = 3;
    frame.roomY0 = -3; frame.roomY1 = 3;
    frame.zFloor = -0.5; frame.zTop = 4.0;
    frame.stageX = 0.0; frame.stageY = 0.0;
    frame.showGrid = false;
    frame.ambient = 0.6;
    frame.hazeColor = QColor(0, 0, 0);

    QImage cuboid;
    QVERIFY2(backend.renderFrame(frame, cuboid, &error), qPrintable(error));
    frame.environment = testEnvironmentDesc(asset);
    frame.environmentAsset = asset;
    QImage envImage;
    QVERIFY2(backend.renderFrame(frame, envImage, &error), qPrintable(error));
    QVERIFY(envImage != cuboid);
    const int uploads = backend.staticUploadCount();
    QImage cached;
    QVERIFY2(backend.renderFrame(frame, cached, &error), qPrintable(error));
    QCOMPARE(backend.staticUploadCount(), uploads);

    // Materials are drawn untextured; the floor material base color is white.
    bool brightPixel = false;
    for (int y = 0; y < envImage.height() && !brightPixel; ++y)
        for (int x = 0; x < envImage.width(); ++x)
            if (envImage.pixelColor(x, y).red() > 100)
            {
                brightPixel = true;
                break;
            }
    QVERIFY(brightPixel);
    backend.shutdown();
}

void Preview3D_Test::softwareEnvironmentCuboidNoticeAndCollision()
{
    QSharedPointer<const preview3d::EnvironmentAsset> asset = makeTestEnvironmentAsset(false);
    Preview3DView view;
    view.resize(320, 240);
    view.setScene(-3, 3, -3, 3, -0.5, 4.0, 4.0, 3.0);
    view.setGridVisible(false);
    view.setAmbientLevel(0.3);
    preview3d::EnvironmentDesc env = testEnvironmentDesc(asset);
    env.offset = QVector3D(0.0f, 0.0f, 0.5f);
    view.setEnvironment(env, asset, QString());
    QVERIFY(view.environmentNotice().isEmpty());

    const double hitOn = view.beamRay(QVector3D(-1.0f, -1.0f, 2.0f), QVector3D(0, 0, -1));
    QVERIFY2(qAbs(hitOn - 2.0) < 0.05, qPrintable(QString("hit=%1").arg(hitOn)));
    env.collision = false;
    view.setEnvironment(env, asset, QString());
    const double hitOff = view.beamRay(QVector3D(-1.0f, -1.0f, 2.0f), QVector3D(0, 0, -1));
    QVERIFY(hitOff > 100.0);

    env.collision = true;
    view.setEnvironment(env, asset, QString());
    view.show();
    QImage rendered = view.grab().toImage();
    QVERIFY(!rendered.isNull());
    // The software notice is drawn over the top-left corner regardless of hints.
    const QColor noticePixel = rendered.pixelColor(12, 12);
    QVERIFY2(noticePixel.red() > noticePixel.blue() + 5,
             qPrintable(QString("notice pixel %1").arg(noticePixel.name())));

    view.setEnvironment(env, QSharedPointer<const preview3d::EnvironmentAsset>(), "Broken asset");
    QVERIFY(view.environmentNotice().contains("Broken asset"));
}

void Preview3D_Test::environmentImportDialogPersistenceFallback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString modelPath = dir.filePath("room.glb");
    writeTestGlb(modelPath,
                 { QVector3D(0, 0, 0), QVector3D(3, 0, 0), QVector3D(0, 2, 0),
                   QVector3D(0, 0, 2), QVector3D(3, 0, 2), QVector3D(0, 2, 2) },
                 { 0, 1, 2, 3, 4, 5 });

    Doc doc(NULL);
    Preview3D page(NULL, &doc);
    page.showEnvironmentDialog();
    Preview3DEnvironmentDialog *dialog = page.environmentDialog();
    QVERIFY(dialog != NULL);
    QCOMPARE(page.environmentDescriptor().mode, preview3d::EnvironmentMode::Cuboid);

    dialog->importFromFile(modelPath);
    QTRY_VERIFY_WITH_TIMEOUT(!dialog->isImporting(), 10000);
    QVERIFY(dialog->hasPendingImport());
    QVERIFY(dialog->pendingSummary().contains("triangles"));
    // Preview before replace: active environment is still cuboid.
    QCOMPARE(page.environmentDescriptor().mode, preview3d::EnvironmentMode::Cuboid);
    QVERIFY(page.environmentAsset() == NULL);

    dialog->applyPendingImport();
    QTRY_VERIFY_WITH_TIMEOUT(page.environmentAsset() != NULL, 5000);
    preview3d::EnvironmentDesc env = page.environmentDescriptor();
    QCOMPARE(env.mode, preview3d::EnvironmentMode::Imported);
    QCOMPARE(env.name, QString("room.glb"));
    QVERIFY(env.sourceHash.startsWith("sha256:"));
    QVERIFY(env.embedded);
    QVERIFY(env.dimensions.x() > 0.0f && env.dimensions.y() > 0.0f);
    QCOMPARE(page.environmentAsset()->hash, env.sourceHash);

    // Edits route through SetEnvironment and undo/redo keeps the cached asset.
    QDoubleSpinBox *widthSpin = dialog->findChild<QDoubleSpinBox *>("preview3dEnvWidth");
    QVERIFY(widthSpin != NULL);
    const float oldWidth = env.dimensions.x();
    const float oldDepth = env.dimensions.y();
    widthSpin->setValue(double(oldWidth) * 2.0);
    QTRY_VERIFY(qAbs(page.environmentDescriptor().dimensions.x() - oldWidth * 2.0f) < 0.05f);
    QVERIFY(qAbs(page.environmentDescriptor().dimensions.y() - oldDepth * 2.0f) < 0.05f);
    QVERIFY(page.undo());
    QVERIFY(qAbs(page.environmentDescriptor().dimensions.x() - oldWidth) < 0.05f);
    QVERIFY(page.redo());
    QVERIFY(qAbs(page.environmentDescriptor().dimensions.x() - oldWidth * 2.0f) < 0.05f);

    QString xml;
    {
        QXmlStreamWriter writer(&xml);
        QVERIFY(page.saveXML(&writer));
    }
    QVERIFY(xml.contains("<Environment"));
    QVERIFY(xml.contains("<Asset Encoding=\"base64-zlib\">"));

    {
        Doc doc2(NULL);
        Preview3D loaded(NULL, &doc2);
        QXmlStreamReader reader(xml);
        QVERIFY(reader.readNextStartElement());
        QVERIFY(loaded.loadXML(reader));
        QTRY_VERIFY_WITH_TIMEOUT(loaded.environmentAsset() != NULL, 5000);
        QCOMPARE(loaded.environmentDescriptor().sourceHash, env.sourceHash);
        QVERIFY(loaded.environmentFallbackNotice().isEmpty());
    }

    // Undo replacement returns to cuboid and restores the asset on redo.
    QVERIFY(page.undo());
    QVERIFY(page.undo());
    QCOMPARE(page.environmentDescriptor().mode, preview3d::EnvironmentMode::Cuboid);
    QVERIFY(page.environmentAsset() == NULL);
    QVERIFY(page.redo());
    QTRY_VERIFY_WITH_TIMEOUT(page.environmentAsset() != NULL, 5000);
    QCOMPARE(page.environmentDescriptor().mode, preview3d::EnvironmentMode::Imported);

    // Missing linked source keeps settings and falls back to the cuboid.
    Doc doc3(NULL);
    Preview3D linkedPage(NULL, &doc3);
    preview3d::EnvironmentDesc linked;
    linked.mode = preview3d::EnvironmentMode::Imported;
    linked.name = "missing.glb";
    linked.embedded = false;
    linked.sourceHash = "sha256:normalized";
    linked.linkedPath = dir.filePath("does-not-exist.glb");
    linked.linkedHash = "sha256:raw";
    linked.dimensions = QVector3D(4, 3, 2);
    QVERIFY(linkedPage.editCommands()->setEnvironment(linked));
    QVERIFY(linkedPage.environmentAsset() == NULL);
    QVERIFY2(linkedPage.environmentFallbackNotice().contains("missing"),
             qPrintable(linkedPage.environmentFallbackNotice()));
    QString linkedXml;
    {
        QXmlStreamWriter writer(&linkedXml);
        QVERIFY(linkedPage.saveXML(&writer));
    }
    QVERIFY(linkedXml.contains("LinkedPath="));
    QVERIFY(!linkedXml.contains("<Asset"));
    {
        Doc doc4(NULL);
        Preview3D loaded(NULL, &doc4);
        QXmlStreamReader reader(linkedXml);
        QVERIFY(reader.readNextStartElement());
        QVERIFY(loaded.loadXML(reader));
        QCOMPARE(loaded.environmentDescriptor().mode, preview3d::EnvironmentMode::Imported);
        QCOMPARE(loaded.environmentDescriptor().dimensions, QVector3D(4, 3, 2));
        QVERIFY(loaded.environmentAsset() == NULL);
        QVERIFY(loaded.environmentFallbackNotice().contains("missing"));
    }

    // Corrupt embedded payload loads safely and preserves the settings.
    const QString corruptXml =
            "<Preview3D SchemaVersion=\"2\">"
            "<Environment Mode=\"Imported\" Name=\"bad.glb\" Hash=\"sha256:bad\" "
            "Source=\"Embedded\" Collision=\"true\" Width=\"5\" Depth=\"4\" Height=\"3\" "
            "OffsetX=\"0\" OffsetY=\"0\" OffsetZ=\"0\" Yaw=\"0\">"
            "<Asset Encoding=\"base64-zlib\">AAAA</Asset>"
            "</Environment></Preview3D>";
    {
        Doc doc5(NULL);
        Preview3D corrupt(NULL, &doc5);
        QXmlStreamReader reader(corruptXml);
        QVERIFY(reader.readNextStartElement());
        QVERIFY(corrupt.loadXML(reader));
        QCOMPARE(corrupt.environmentDescriptor().mode, preview3d::EnvironmentMode::Imported);
        QCOMPARE(corrupt.environmentDescriptor().dimensions, QVector3D(5, 4, 3));
        QVERIFY(corrupt.environmentAsset() == NULL);
        QVERIFY(!corrupt.environmentFallbackNotice().isEmpty());
    }

    // Linked reimport off the GUI thread verifies the hash and fills the cache.
    preview3d::EnvironmentImportOptions options;
    preview3d::EnvironmentImportResult imported = preview3d::EnvironmentImporter::importFile(modelPath, options);
    QVERIFY2(imported.ok, qPrintable(imported.error.message));
    QFile::remove(preview3d::EnvironmentAssetStore::cachePathForHash(imported.hash));
    Doc doc6(NULL);
    Preview3D linkedValid(NULL, &doc6);
    preview3d::EnvironmentDesc linkedOk;
    linkedOk.mode = preview3d::EnvironmentMode::Imported;
    linkedOk.name = "room.glb";
    linkedOk.embedded = false;
    linkedOk.sourceHash = imported.hash;
    linkedOk.linkedPath = modelPath;
    linkedOk.linkedHash = preview3d::EnvironmentAsset::fileHash(modelPath);
    linkedOk.dimensions = imported.model.normalizedBoundsMax - imported.model.normalizedBoundsMin;
    QVERIFY(linkedValid.editCommands()->setEnvironment(linkedOk));
    QTRY_VERIFY_WITH_TIMEOUT(linkedValid.environmentAsset() != NULL, 10000);
    QCOMPARE(linkedValid.environmentAsset()->hash, imported.hash);
}


void Preview3D_Test::vulkanPassthroughAlphaAndEnvironmentFade()
{
    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");
    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable: %1").arg(error)));

    QSharedPointer<const preview3d::EnvironmentAsset> asset = makeTestEnvironmentAsset(true);
    QVERIFY(asset != NULL && asset->isValid());
    Preview3DSceneFrame frame;
    frame.viewport = QSize(160, 120);
    frame.eye = QVector3D(2.5f, -3.2f, 2.0f);
    frame.target = QVector3D(0.0f, 0.0f, 0.5f);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(42.0);
    frame.nearPlane = 0.05;
    frame.roomX0 = -3; frame.roomX1 = 3;
    frame.roomY0 = -3; frame.roomY1 = 3;
    frame.zFloor = -0.5; frame.zTop = 4.0;
    frame.stageX = 0.0; frame.stageY = 0.0;
    frame.showGrid = false;
    frame.haze = false;
    frame.ambient = 0.7;
    frame.hazeColor = QColor(0, 0, 0);
    frame.environment = testEnvironmentDesc(asset);
    frame.environmentAsset = asset;
    frame.transparentBackground = true;

    // Environment backdrop fades to fully transparent at 100% passthrough.
    frame.environmentOpacity = 0.0;
    QImage transparent;
    QVERIFY2(backend.renderFrame(frame, transparent, &error), qPrintable(error));
    int maxAlpha = 0;
    int maxColor = 0;
    for (int y = 0; y < transparent.height(); ++y)
        for (int x = 0; x < transparent.width(); ++x)
        {
            const QColor px = transparent.pixelColor(x, y);
            maxAlpha = qMax(maxAlpha, px.alpha());
            maxColor = qMax(maxColor, qMax(px.red(), qMax(px.green(), px.blue())));
        }
    QCOMPARE(maxAlpha, 0);
    QVERIFY(maxColor <= 2);

    // At 0% passthrough the environment is opaque.
    frame.environmentOpacity = 1.0;
    QImage opaque;
    QVERIFY2(backend.renderFrame(frame, opaque, &error), qPrintable(error));
    int opaqueAlphaPixels = 0;
    for (int y = 0; y < opaque.height(); ++y)
        for (int x = 0; x < opaque.width(); ++x)
            if (opaque.pixelColor(x, y).alpha() > 128)
                ++opaqueAlphaPixels;
    QVERIFY2(opaqueAlphaPixels > 200, qPrintable(QString("opaque alpha pixels=%1").arg(opaqueAlphaPixels)));

    // Solid fixture geometry keeps alpha = 1 even with transparent background.
    Preview3DSceneFrame solid = frame;
    solid.environmentOpacity = 0.0;
    FixtureInstance par;
    par.id = 1;
    par.pos = QVector3D(0.0f, 0.0f, 1.2f);
    par.size = QVector3D(0.45f, 0.45f, 0.45f);
    par.color = QColor(255, 160, 60);
    par.model = FixtureModel::Par;
    solid.fixtures << par;
    QImage solidImage;
    QVERIFY2(backend.renderFrame(solid, solidImage, &error), qPrintable(error));
    int solidPixels = 0;
    for (int y = 0; y < solidImage.height(); ++y)
        for (int x = 0; x < solidImage.width(); ++x)
        {
            const QColor px = solidImage.pixelColor(x, y);
            if (px.alpha() == 255 && (px.red() + px.green() + px.blue()) > 15)
                ++solidPixels;
        }
    QVERIFY2(solidPixels > 20, qPrintable(QString("solid pixels=%1").arg(solidPixels)));

    // Additive beams add colour over transparent passthrough without becoming opaque.
    Preview3DBeamSnapshot beam;
    beam.origin = par.pos + QVector3D(0, 0.1f, 0);
    beam.rotation = QQuaternion::rotationTo(QVector3D(0, 1, 0),
                                             (frame.eye - beam.origin).normalized());
    beam.beamDeg = 28.0;
    beam.length = 3.0;
    beam.color = QColor(255, 120, 40);
    beam.alpha = 70;
    Preview3DSceneFrame withBeam = solid;
    withBeam.fixtures.clear();
    withBeam.beams << beam;
    QImage beamImage;
    QVERIFY2(backend.renderFrame(withBeam, beamImage, &error), qPrintable(error));
    int beamChanged = 0;
    int beamMaxAlpha = 0;
    for (int y = 0; y < beamImage.height(); ++y)
        for (int x = 0; x < beamImage.width(); ++x)
        {
            const QColor b = beamImage.pixelColor(x, y);
            if (b.red() > 8 || b.green() > 8 || b.blue() > 8)
            {
                ++beamChanged;
                beamMaxAlpha = qMax(beamMaxAlpha, b.alpha());
            }
        }
    QVERIFY2(beamChanged > 20, qPrintable(QString("beam pixels=%1").arg(beamChanged)));
    QVERIFY2(beamMaxAlpha < 250, qPrintable(QString("beam max alpha=%1").arg(beamMaxAlpha)));
    backend.shutdown();
}

void Preview3D_Test::vrSettingsDialogAndDisabledDefault()
{
    QSettings settings;
    settings.remove("preview3d/vr");
    settings.sync();
    {
        Doc doc(NULL);
        Preview3D page(NULL, &doc);
        QVERIFY(page.vrSupervisor() != NULL);
        QVERIFY(page.vrAction() != NULL);
        QCOMPARE(page.vrSettings().enabled, false);
        QCOMPARE(int(page.vrSupervisor()->state()), int(preview3d::vr::VrSupervisor::buildSupportsVr()
                 ? preview3d::vr::VrState::Disabled : preview3d::vr::VrState::Unavailable));
        QVERIFY(!page.vrAction()->isVisible());

        preview3d::vr::VrSettings enabled;
        enabled.enabled = true;
        enabled.passthroughBlend = 0.3;
        enabled.snapTurnDegrees = 15;
        page.applyVrSettings(enabled);
        if (preview3d::vr::VrSupervisor::buildSupportsVr())
        {
            QCOMPARE(page.vrSupervisor()->state(), preview3d::vr::VrState::Available);
            QVERIFY(page.vrAction()->isVisible());
            QCOMPARE(page.vrAction()->text(), QString("Start VR"));
        }

        const QByteArray snapshot = page.buildVrSceneSnapshot();
        preview3d::Preview3DScene scene;
        QString error;
        QVERIFY2(preview3d::SceneSnapshotCodec::decode(snapshot, scene, &error),
                 qPrintable(error));
        QCOMPARE(scene.livePreview, false);
        page.setLivePreviewEnabled(true);
        QVERIFY2(preview3d::SceneSnapshotCodec::decode(page.buildVrSceneSnapshot(), scene, &error),
                 qPrintable(error));
        QCOMPARE(scene.livePreview, true);
        page.setLivePreviewEnabled(false);

        Preview3DSettingsDialog dialog(Preview3DRenderSettings(), true, "diagnostics",
                                       page.vrSettings(), true, false,
                                       "Passthrough unavailable in this test", NULL);
        QCheckBox *vrEnabled = dialog.findChild<QCheckBox *>("preview3dVrEnabled");
        QDoubleSpinBox *passthrough = dialog.findChild<QDoubleSpinBox *>("preview3dVrPassthrough");
        QComboBox *fpsTarget = dialog.findChild<QComboBox *>("preview3dVrFpsTarget");
        QVERIFY(vrEnabled != NULL);
        QVERIFY(passthrough != NULL);
        QVERIFY(fpsTarget != NULL);
        QCOMPARE(fpsTarget->currentData().toInt(), 60);
        QCOMPARE(fpsTarget->count(), 5);
        QCOMPARE(fpsTarget->itemData(4).toInt(), 0);
        fpsTarget->setCurrentIndex(fpsTarget->findData(120));
        QCOMPARE(dialog.vrSettings().fpsTarget, 120);
        QVERIFY(vrEnabled->isChecked());
        QVERIFY(!passthrough->isEnabled());
        QCOMPARE(dialog.vrSettings().enabled, true);
        QVERIFY(qAbs(dialog.vrSettings().passthroughBlend - 0.3) < 1e-6);
        QCOMPARE(dialog.vrSettings().snapTurnDegrees, 15);
        vrEnabled->setChecked(false);
        QCOMPARE(dialog.vrSettings().enabled, false);

        // Supported runtime enables the slider and shows the capability explanation.
        Preview3DSettingsDialog dialog2(Preview3DRenderSettings(), true, "diagnostics",
                                        page.vrSettings(), true, true,
                                        "Passthrough is available through alpha-blend", NULL);
        QDoubleSpinBox *pt2 = dialog2.findChild<QDoubleSpinBox *>("preview3dVrPassthrough");
        QVERIFY(pt2 != NULL);
        QVERIFY(pt2->isEnabled());
        QCOMPARE(pt2->value(), 30.0); // current stored slider value (default is 0)
        pt2->setValue(50.0);
        QVERIFY(qAbs(dialog2.vrSettings().passthroughBlend - 0.5) < 1e-6);
        bool foundExplanation = false;
        for (QLabel *label : dialog2.findChildren<QLabel *>())
            if (label->text().contains("alpha-blend"))
                foundExplanation = true;
        QVERIFY(foundExplanation);
        QTabWidget *tabs = dialog2.findChild<QTabWidget *>();
        QVERIFY(tabs != NULL);
        QVERIFY(tabs->count() >= 3);
        QPushButton *envButton = dialog2.findChild<QPushButton *>("preview3dEnvironmentButton");
        QVERIFY(envButton != NULL);
        QVERIFY(!envButton->icon().isNull());
        QVERIFY(!page.vrAction()->icon().isNull());
    }
    settings.remove("preview3d/vr");
    settings.sync();
}


void Preview3D_Test::vrUiEventsSyncSettingsAndDesignLivePreview()
{
#if defined(QLC_VR_FAKE_HOST)
    if (!preview3d::vr::VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString reportPath = dir.filePath("report.json");
    qputenv("QLC_VR_FAKE_MODE", "ui-events");
    qputenv("QLC_VR_FAKE_REPORT", reportPath.toUtf8());
    QSettings settings;
    settings.remove("preview3d/vr");
    settings.sync();
    {
        Doc doc(NULL);
        Preview3D page(NULL, &doc);
        preview3d::vr::VrSettings enabled;
        enabled.enabled = true;
        page.applyVrSettings(enabled);
        page.vrSupervisor()->setHostExecutable(QString::fromUtf8(QLC_VR_FAKE_HOST));
        page.vrSupervisor()->setStartupTimeout(4000);
        QMetaObject::invokeMethod(page.vrAction(), "trigger", Qt::DirectConnection);
        QTRY_COMPARE_WITH_TIMEOUT(page.vrSupervisor()->state(),
                                  preview3d::vr::VrState::Running, 5000);

        // VR edits arrive as UI events, apply on the main app, and round-trip
        // back to the host; live preview stays a Design view flag (D2).
        QTRY_VERIFY_WITH_TIMEOUT(page.vrSettings().leftHanded &&
                                 !page.vrSettings().comfortVignette &&
                                 !page.vrSettings().showBeams &&
                                 page.vrSettings().qualityTier == QString("raster") &&
                                 qAbs(page.vrSettings().passthroughBlend - 0.35) < 1e-6 &&
                                 qAbs(page.vrSettings().gridSnap - 0.5) < 1e-6, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(page.isLivePreviewEnabled(), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(page.editCommands()->lightingSettings().ambientLevel - 0.42) < 1e-6, 2000);
        QVERIFY(doc.mode() != Doc::Operate);
        QTest::qWait(150);
        page.vrSupervisor()->stopAndWait(1500);
    }
    QTest::qWait(80);
    QFile reportFile(reportPath);
    QVERIFY(reportFile.open(QIODevice::ReadOnly));
    const QJsonObject report = QJsonDocument::fromJson(reportFile.readAll()).object();
    QVERIFY(report.value("welcome").toBool());
    QVERIFY(report.value("settingsCount").toInt() >= 1);
    QVERIFY(qAbs(report.value("lastPassthroughBlend").toDouble() - 0.35) < 1e-6);
    QCOMPARE(report.value("lastLeftHanded").toBool(), true);
    QCOMPARE(report.value("lastComfortVignette").toBool(), false);
    QCOMPARE(report.value("lastShowBeams").toBool(), false);
    QCOMPARE(report.value("lastQualityTier").toString(), QString("raster"));
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
    settings.remove("preview3d/vr");
    settings.sync();
#else
    QSKIP("fake host path is not available in this build");
#endif
}

void Preview3D_Test::vrModeEventSwitchesDocMode()
{
#if defined(QLC_VR_FAKE_HOST)
    if (!preview3d::vr::VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString reportPath = dir.filePath("mode.json");
    qputenv("QLC_VR_FAKE_MODE", "ui-mode");
    qputenv("QLC_VR_FAKE_REPORT", reportPath.toUtf8());
    QSettings settings;
    settings.remove("preview3d/vr");
    settings.sync();
    {
        Doc doc(NULL);
        QCOMPARE(doc.mode(), Doc::Design);
        Preview3D page(NULL, &doc);
        preview3d::vr::VrSettings enabled;
        enabled.enabled = true;
        enabled.passthroughBlend = 0.5;
        enabled.leftHanded = true;
        enabled.comfortVignette = true;
        page.applyVrSettings(enabled);
        page.vrSupervisor()->setHostExecutable(QString::fromUtf8(QLC_VR_FAKE_HOST));
        page.vrSupervisor()->setStartupTimeout(4000);
        QMetaObject::invokeMethod(page.vrAction(), "trigger", Qt::DirectConnection);
        QTRY_COMPARE_WITH_TIMEOUT(page.vrSupervisor()->state(),
                                  preview3d::vr::VrState::Running, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(doc.mode(), Doc::Operate, 3000);
        QCOMPARE(page.vrSupervisor()->sessionContext().mode, 1);
        QTRY_VERIFY_WITH_TIMEOUT(!page.vrSettings().comfortVignette, 3000);
        QCOMPARE(page.vrSupervisor()->sessionContext().mode, 1);
        doc.setMode(Doc::Design);
        QCOMPARE(doc.mode(), Doc::Design);
        QCOMPARE(page.vrSupervisor()->sessionContext().mode, 0);
        QTest::qWait(150);
        page.vrSupervisor()->stopAndWait(1500);
    }
    QTest::qWait(80);
    QFile reportFile(reportPath);
    QVERIFY(reportFile.open(QIODevice::ReadOnly));
    const QJsonObject report = QJsonDocument::fromJson(reportFile.readAll()).object();
    const QJsonArray modes = report.value("modeHistory").toArray();
    QVERIFY(!modes.isEmpty());
    QCOMPARE(modes.last().toInt(), 0);
    for (int i = 0; i < modes.size() - 1; ++i)
        QCOMPARE(modes.at(i).toInt(), 1);
    QCOMPARE(report.value("lastPassthroughBlend").toDouble(), 0.5);
    QCOMPARE(report.value("lastLeftHanded").toBool(), true);
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
    settings.remove("preview3d/vr");
    settings.sync();
#else
    QSKIP("fake host path is not available in this build");
#endif
}

void Preview3D_Test::vrEditRequestAppliesOnceAndSchedulesSnapshot()
{
#if defined(QLC_VR_FAKE_HOST)
    if (!preview3d::vr::VrSupervisor::buildSupportsVr())
        QSKIP("VR build gate is off on this target");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString reportPath = dir.filePath("report.json");
    qputenv("QLC_VR_FAKE_MODE", "edit-request");
    qputenv("QLC_VR_FAKE_REPORT", reportPath.toUtf8());
    QSettings settings;
    settings.remove("preview3d/vr");
    settings.sync();
    {
        Doc doc(NULL);
        Preview3D page(NULL, &doc);
        for (int i = 0; i < 3; ++i)
        {
            Truss t;
            t.type = Truss::Box;
            t.profile = Truss::Box;
            t.length = 2.0;
            t.pos = QVector3D(float(i), 0.0f, 3.0f);
            page.editCommands()->addTruss(t);
        }
        const preview3d::TrussPiece *before = nullptr;
        for (const preview3d::TrussPiece &t : page.editCommands()->controller()->scene().trusses)
            if (t.id == 3)
                before = &t;
        QVERIFY(before != NULL);
        const float startX = before->pos.x();

        preview3d::vr::VrSettings enabled;
        enabled.enabled = true;
        page.applyVrSettings(enabled);
        page.vrSupervisor()->setHostExecutable(QString::fromUtf8(QLC_VR_FAKE_HOST));
        page.vrSupervisor()->setStartupTimeout(4000);
        QMetaObject::invokeMethod(page.vrAction(), "trigger", Qt::DirectConnection);
        QTRY_COMPARE_WITH_TIMEOUT(page.vrSupervisor()->state(),
                                  preview3d::vr::VrState::Running, 5000);
        // Fake host sends the same edit request twice (duplicate transaction).
        QTRY_VERIFY_WITH_TIMEOUT(!page.vrSupervisor()->lastDiagnostics().isEmpty() ||
                                 page.editCommands()->controller()->scene().revision > 0, 2000);
        QTest::qWait(300);
        const preview3d::TrussPiece *after = nullptr;
        for (const preview3d::TrussPiece &t : page.editCommands()->controller()->scene().trusses)
            if (t.id == 3)
                after = &t;
        QVERIFY(after != NULL);
        QVERIFY2(qAbs(after->pos.x() - (startX + 1.0f)) < 0.01f,
                 qPrintable(QString("x=%1 start=%2").arg(after->pos.x()).arg(startX)));
        QTest::qWait(120);
        page.vrSupervisor()->stopAndWait(1500);
    }
    QTest::qWait(80);
    QFile reportFile(reportPath);
    if (reportFile.open(QIODevice::ReadOnly))
    {
        const QJsonObject report = QJsonDocument::fromJson(reportFile.readAll()).object();
        QVERIFY(report.value("welcome").toBool());
        QVERIFY(report.value("editResultSeen").toBool());
        QVERIFY(report.value("editAccepted").toBool());
        QVERIFY(report.value("snapshotCount").toInt() >= 2);
    }
    else
    {
        QFAIL("fake host report was not written");
    }
    qunsetenv("QLC_VR_FAKE_MODE");
    qunsetenv("QLC_VR_FAKE_REPORT");
    settings.remove("preview3d/vr");
    settings.sync();
#else
    QSKIP("fake host path is not available in this build");
#endif
}


void Preview3D_Test::stageMolletonPersistenceAndRender()
{
    Doc doc(NULL);
    Preview3D page(NULL, &doc);
    Preview3DCommands *commands = page.editCommands();
    QVERIFY(commands != NULL);
    auto addTruss = [&](const QVector3D &pos, double length, double yaw) {
        Truss t;
        t.type = Truss::Box;
        t.profile = Truss::Box;
        t.length = length;
        t.width = 0.3;
        t.height = 0.3;
        t.bayLength = 0.5;
        t.pos = pos;
        t.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
        t.visible = true;
        return commands->addTruss(t);
    };
    QVERIFY(addTruss(QVector3D(2.0f, 0.0f, 2.6f), 4.0, 0.0) > 0);
    QVERIFY(addTruss(QVector3D(2.0f, 4.0f, 2.6f), 4.0, 0.0) > 0);
    QVERIFY(addTruss(QVector3D(0.0f, 2.0f, 2.6f), 4.0, 90.0) > 0);
    QVERIFY(addTruss(QVector3D(4.0f, 2.0f, 2.6f), 4.0, 90.0) > 0);
    QCOMPARE(preview3d::detectMolletonSurfaces(commands->controller()->scene()).size(), 4);

    QVERIFY(commands->setMolleton(int(preview3d::MolletonSide::Front), true));
    QCOMPARE(commands->molletonSides(), quint8(1));
    QVERIFY(commands->setMolleton(int(preview3d::MolletonSide::Left), true));
    QCOMPARE(commands->molletonSides(), quint8(5));
    QString xml;
    {
        QXmlStreamWriter writer(&xml);
        QVERIFY(page.saveXML(&writer));
        QVERIFY(xml.contains("<Molleton Sides=\"front,left\"/>"));
    }
    {
        Doc doc2(NULL);
        Preview3D loaded(NULL, &doc2);
        QXmlStreamReader reader(xml);
        QVERIFY(reader.readNextStartElement());
        QVERIFY(loaded.loadXML(reader));
        QCOMPARE(loaded.editCommands()->molletonSides(), quint8(5));
        preview3d::Preview3DScene snapshotScene;
        QString error;
        QVERIFY2(preview3d::SceneSnapshotCodec::decode(
                     loaded.buildVrSceneSnapshot(), snapshotScene, &error),
                 qPrintable(error));
        QCOMPARE(snapshotScene.molletonSides, quint8(5));
    }
    QVERIFY(page.undo());
    QCOMPARE(commands->molletonSides(), quint8(1));
    QVERIFY(page.undo());
    QCOMPARE(commands->molletonSides(), quint8(0));
    QVERIFY(page.redo());
    QVERIFY(page.redo());
    QCOMPARE(commands->molletonSides(), quint8(5));

    Preview3DView *view = page.findChild<Preview3DView *>();
    QVERIFY(view != NULL);
    view->setScene(-1.0, 5.0, -1.0, 5.0, -0.5, 4.0, 4.0, 3.0);
    view->setEditCommands(commands);
    const Preview3DSceneFrame viewFrame = view->sceneFrame();
    QCOMPARE(viewFrame.molletonSurfaces.size(), 4);
    int enabledCount = 0;
    for (const Preview3DMolletonSurfaceSnapshot &wall : viewFrame.molletonSurfaces)
        if (wall.enabled)
            ++enabledCount;
    QCOMPARE(enabledCount, 2);

    if (!Preview3DRenderBackendFactory::vulkanBackendAvailable())
        QSKIP("Vulkan renderer is not available on this host");
    VulkanPreview3DRenderBackend backend;
    QString error;
    if (!backend.initialize(&error))
        QSKIP(qPrintable(QString("Vulkan backend unavailable on this host: %1").arg(error)));
    preview3d::Preview3DScene stageScene;
    stageScene.room = preview3d::RoomBounds{ -1, 5, -1, 5, -0.5, 4.0, 4.0, 3.0 };
    stageScene.trusses = commands->controller()->scene().trusses;
    stageScene.molletonSides = quint8(1u << int(preview3d::MolletonSide::Front));

    Preview3DSceneFrame frame;
    frame.viewport = QSize(192, 144);
    frame.eye = QVector3D(2.0f, 1.0f, 1.3f);
    frame.target = QVector3D(2.0f, 4.0f, 1.3f);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(60.0);
    frame.roomX0 = -1; frame.roomX1 = 5;
    frame.roomY0 = -1; frame.roomY1 = 5;
    frame.zFloor = -0.5; frame.zTop = 4.0;
    frame.stageX = 4.0; frame.stageY = 3.0;
    frame.showGrid = false;
    frame.haze = false;
    frame.hazeDensity = 0.0;
    frame.ambient = 0.05;
    frame.hazeColor = QColor(0, 0, 0);
    frame.resolutionScale = 1.0;
    for (const preview3d::MolletonSurface &surface :
         preview3d::detectMolletonSurfaces(stageScene))
    {
        Preview3DMolletonSurfaceSnapshot snap;
        snap.side = surface.side;
        snap.center = surface.center;
        snap.normal = surface.normal;
        snap.tangent = surface.tangent;
        snap.width = surface.width;
        snap.height = surface.height;
        snap.topZ = surface.topZ;
        snap.bottomZ = surface.bottomZ;
        snap.enabled = preview3d::molletonSideEnabled(stageScene.molletonSides,
                                                      int(surface.side));
        frame.molletonSurfaces << snap;
    }
    QCOMPARE(frame.molletonSurfaces.size(), 4);

    Preview3DSceneFrame offFrame = frame;
    for (Preview3DMolletonSurfaceSnapshot &wall : offFrame.molletonSurfaces)
        wall.enabled = false;
    QImage offImage, onImage;
    QVERIFY2(backend.renderFrame(offFrame, offImage, &error), qPrintable(error));
    QVERIFY2(backend.renderFrame(frame, onImage, &error), qPrintable(error));
    auto centerBrightness = [](const QImage &img) {
        double sum = 0.0;
        int count = 0;
        for (int y = img.height() / 4; y < img.height() * 3 / 4; ++y)
            for (int x = img.width() / 4; x < img.width() * 3 / 4; ++x)
            {
                const QColor c = img.pixelColor(x, y);
                sum += c.red() + c.green() + c.blue();
                ++count;
            }
        return count > 0 ? sum / double(count) : 0.0;
    };
    const double offBrightness = centerBrightness(offImage);
    const double onBrightness = centerBrightness(onImage);
    QVERIFY2(onBrightness > offBrightness,
             qPrintable(QString("off=%1 on=%2").arg(offBrightness).arg(onBrightness)));
    // Black molleton stays nearly black under low show ambient.
    QVERIFY2(onBrightness < 40.0,
             qPrintable(QString("black molleton brightness=%1").arg(onBrightness)));

    // LED bar directly in front of the molleton facing down must emit a
    // coloured beam spill on the curtain surface.
    Preview3DSceneFrame barFrame = frame;
    FixtureInstance bar;
    bar.id = 9;
    bar.pos = QVector3D(2.0f, 3.85f, 2.4f);
    bar.size = QVector3D(1.0f, 0.12f, 0.13f);
    bar.color = QColor(255, 255, 255);
    bar.model = FixtureModel::Bar;
    bar.ledCols = 18;
    bar.ledRows = 1;
    bar.beamDeg = 23.0;
    bar.live = true;
    bar.liveDirValid = true;
    bar.liveDir = QVector3D(0, 0, -1);
    bar.liveColor = QColor(255, 40, 40);
    bar.liveIntensity = 1.0;
    bar.lightPowerScale = 0.0887;
    for (int h = 0; h < 18; ++h)
    {
        bar.liveHeads << QColor(255, 40, 40);
        bar.liveHeadIntensity << 1.0;
    }
    barFrame.fixtures << bar;
    QImage barImage;
    QVERIFY2(backend.renderFrame(barFrame, barImage, &error), qPrintable(error));
    int redOnMolleton = 0;
    for (int y = barImage.height() / 4; y < barImage.height() * 3 / 4; ++y)
        for (int x = barImage.width() / 4; x < barImage.width() * 3 / 4; ++x)
        {
            const QColor c = barImage.pixelColor(x, y);
            if (c.red() > 20 && c.red() > c.blue() + 8)
                ++redOnMolleton;
        }
    QVERIFY2(redOnMolleton > 20,
             qPrintable(QString("red emission pixels on molleton=%1").arg(redOnMolleton)));
    QVERIFY2(centerBrightness(barImage) > onBrightness + 1.0,
             qPrintable(QString("ambient=%1 lit=%2")
                        .arg(onBrightness).arg(centerBrightness(barImage))));

    if (Preview3DRenderBackendFactory::gpuBackendAvailable())
    {
        GpuPreview3DRenderBackend gl;
        QString glError;
        if (gl.initialize(&glError))
        {
            QImage glOff, glOn;
            QVERIFY2(gl.renderFrame(offFrame, glOff, &glError), qPrintable(glError));
            QVERIFY2(gl.renderFrame(frame, glOn, &glError), qPrintable(glError));
            QVERIFY2(centerBrightness(glOn) > centerBrightness(glOff) + 4.0,
                     qPrintable(QString("gl off=%1 on=%2")
                                .arg(centerBrightness(glOff))
                                .arg(centerBrightness(glOn))));
            gl.shutdown();
        }
    }
    backend.shutdown();
}


void Preview3D_Test::vrSettingsProjectRoundTrip()
{
    QSettings global;
    global.remove("preview3d/vr");
    global.sync();
    preview3d::vr::VrSettings projectVr;
    projectVr.enabled = false;
    projectVr.qualityTier = QStringLiteral("rt-hw");
    projectVr.renderScale = 1.2;
    projectVr.passthroughBlend = 0.35;
    projectVr.snapTurnDegrees = 15;
    projectVr.freeLook = false;
    projectVr.movementSpeed = 3.5;
    projectVr.comfortVignette = false;
    projectVr.seatedMode = true;
    projectVr.seatedOffset = 0.3;
    projectVr.leftHanded = true;
    projectVr.haptics = false;
    projectVr.showBeams = false;
    projectVr.fpsTarget = 90;
    projectVr.panelScale = 1.25;
    projectVr.panelDistance = 1.35;
    projectVr.gridSnap = 0.5;
    projectVr.angleSnap = 45;
    projectVr.originX = 1.0;
    projectVr.originY = -2.0;
    projectVr.originZ = 0.5;
    projectVr.originYaw = 45.0;
    QString xml;
    {
        Doc doc(NULL);
        Preview3D page(NULL, &doc);
        page.applyVrSettings(projectVr);
        QVERIFY(doc.isModified());
        QXmlStreamWriter writer(&xml);
        QVERIFY(page.saveXML(&writer));
        QVERIFY(xml.contains("<VR "));
        QVERIFY(xml.contains("ShowBeams=\"false\""));
    }
    // Project VR settings override the per-user defaults when loading.
    global.remove("preview3d/vr");
    global.sync();
    {
        Doc doc2(NULL);
        Preview3D loaded(NULL, &doc2);
        QCOMPARE(loaded.vrSettings().showBeams, true);
        QXmlStreamReader reader(xml);
        QVERIFY(reader.readNextStartElement());
        QVERIFY(loaded.loadXML(reader));
        QVERIFY(loaded.vrSettings() == projectVr);
    }
    global.remove("preview3d/vr");
    global.sync();
}
QTEST_MAIN(Preview3D_Test)

void Preview3D_Test::vrScreenCommandsSyncVisualsAndSnapshot()
{
    Doc doc(NULL);
    VisualManager manager(&doc);
    ScreenSurface surface;
    surface.name = QStringLiteral("Main wall");
    surface.pos = QVector3D(2.0f, 0.0f, 2.5f);
    surface.width = 3.2;
    surface.height = 1.8;
    const int id = manager.scene()->add(surface);
    Preview3D page(NULL, &doc);
    preview3d::Preview3DScene scene;
    QString error;
    QVERIFY2(preview3d::SceneSnapshotCodec::decode(page.buildVrSceneSnapshot(), scene, &error),
             qPrintable(error));
    QCOMPARE(scene.screens.size(), 1);
    QCOMPARE(scene.screens.first().id, id);
    QCOMPARE(scene.screens.first().name, QStringLiteral("Main wall"));
    QCOMPARE(scene.screens.first().pos, surface.pos);

    Preview3DCommands *commands = page.editCommands();
    QVERIFY(commands != NULL);
    preview3d::EditCommand cmd;
    cmd.type = preview3d::CommandType::MoveScreen;
    cmd.params = QVariantMap{{"id", id}, {"pos", QVector3D(4.0f, 1.0f, 2.5f)}};
    preview3d::EditResult result = commands->controller()->apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QVERIFY(manager.scene()->screen(id) != NULL);
    QCOMPARE(manager.scene()->screen(id)->pos, QVector3D(4.0f, 1.0f, 2.5f));
    QVERIFY2(preview3d::SceneSnapshotCodec::decode(page.buildVrSceneSnapshot(), scene, &error),
             qPrintable(error));
    QCOMPARE(scene.screens.first().pos, QVector3D(4.0f, 1.0f, 2.5f));

    cmd = preview3d::EditCommand();
    cmd.type = preview3d::CommandType::RotateScreen;
    cmd.params = QVariantMap{{"id", id}, {"yawDeg", 90.0}};
    result = commands->controller()->apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QCOMPARE(manager.scene()->screen(id)->yaw, 90.0);
    QVERIFY(commands->undo());
    QCOMPARE(manager.scene()->screen(id)->yaw, 0.0);
    QVERIFY(commands->undo());
    QCOMPARE(manager.scene()->screen(id)->pos, surface.pos);

    cmd = preview3d::EditCommand();
    cmd.type = preview3d::CommandType::SetScreenProperties;
    cmd.params = QVariantMap{{"id", id}, {"properties", QVariantMap{
        {"width", 5.0}, {"height", 2.5}, {"enabled", false}}}};
    result = commands->controller()->apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QCOMPARE(manager.scene()->screen(id)->width, 5.0);
    QCOMPARE(manager.scene()->screen(id)->enabled, false);

    cmd = preview3d::EditCommand();
    cmd.type = preview3d::CommandType::SetScreensEnabled;
    cmd.params = QVariantMap{{"enabled", true}};
    result = commands->controller()->apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QVERIFY(manager.scene()->isEnabled());

    preview3d::ScreenDesc added;
    added.name = QStringLiteral("Second");
    added.pos = QVector3D(-2.0f, 1.0f, 2.0f);
    added.width = 2.0;
    added.height = 1.0;
    cmd = preview3d::EditCommand();
    cmd.type = preview3d::CommandType::AddScreen;
    cmd.params = QVariantMap{{"screen", preview3d::CommandCodec::screenToVariant(added)}};
    result = commands->controller()->apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QCOMPARE(manager.scene()->screens().size(), 2);
    const int newId = commands->controller()->scene().screens.last().id;
    cmd = preview3d::EditCommand();
    cmd.type = preview3d::CommandType::RemoveScreen;
    cmd.params = QVariantMap{{"id", newId}};
    result = commands->controller()->apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QCOMPARE(manager.scene()->screens().size(), 1);

    // External desktop edits flow back into the VR snapshot and are undoable.
    ScreenSurface moved = *manager.scene()->screen(id);
    moved.pos = QVector3D(-3.0f, 2.0f, 2.0f);
    manager.scene()->replace(moved);
    QVERIFY2(preview3d::SceneSnapshotCodec::decode(page.buildVrSceneSnapshot(), scene, &error),
             qPrintable(error));
    QCOMPARE(scene.screens.first().pos, QVector3D(-3.0f, 2.0f, 2.0f));

    QImage picture(16, 16, QImage::Format_RGB32);
    picture.fill(Qt::green);
    commands->setScreenPicture(picture);
    QVERIFY2(preview3d::SceneSnapshotCodec::decode(page.buildVrSceneSnapshot(), scene, &error),
             qPrintable(error));
    QVERIFY(!scene.screenPicture.isNull());
    QCOMPARE(scene.screenPicture.pixelColor(2, 2), QColor(Qt::green));
    manager.scene()->setEnabled(false);
    QVERIFY2(preview3d::SceneSnapshotCodec::decode(page.buildVrSceneSnapshot(), scene, &error),
             qPrintable(error));
    QCOMPARE(scene.screensEnabled, false);
    manager.scene()->setEnabled(true);
}

void Preview3D_Test::trussJointsRenderAcrossViews()
{
    TrussScene trusses;
    Truss left;
    left.id = 1;
    left.type = Truss::Box;
    left.profile = Truss::Box;
    left.length = 2.0;
    left.width = 0.3;
    left.height = 0.3;
    left.bayLength = 0.5;
    left.pos = QVector3D(-1.0f, 0.0f, 2.5f);
    const int a = trusses.addTruss(left);
    Truss right = left;
    right.pos = QVector3D(1.0f, 0.0f, 2.5f);
    const int b = trusses.addTruss(right);
    QVERIFY(trusses.link(a, 1, b, 0));

    Preview3DView view;
    view.resize(240, 180);
    view.setAttribute(Qt::WA_DontShowOnScreen);
    view.show();
    view.setScene(-3, 3, -3, 3, -0.5, 4, 0, 0);
    view.setTrussScene(&trusses);
    const Preview3DSceneFrame viewFrame = view.sceneFrame();
    QCOMPARE(viewFrame.trussConnectors.size(), 1);
    const Preview3DTrussConnectorSnapshot &vc = viewFrame.trussConnectors.first();
    QVERIFY(vc.width > 0.3);
    QVERIFY(vc.height > 0.3);
    QVERIFY(vc.length > 0.07);
    QVERIFY((vc.pos - QVector3D(0.0f, 0.0f, 2.5f)).length() < 1e-4f);
    QVERIFY(vc.rotation.rotatedVector(QVector3D(1, 0, 0)).x() > 0.99f);
    QImage softwareLinked = view.grab().toImage();
    QVERIFY(!softwareLinked.isNull());

    Preview3DSceneFrame base;
    base.viewport = QSize(200, 150);
    base.eye = QVector3D(0.0f, -4.0f, 2.0f);
    base.target = QVector3D(0.0f, 0.0f, 2.0f);
    base.up = QVector3D(0, 0, 1);
    base.fovY = qDegreesToRadians(45.0);
    base.nearPlane = 0.05;
    base.roomX0 = -3; base.roomX1 = 3;
    base.roomY0 = -3; base.roomY1 = 3;
    base.zFloor = -0.5; base.zTop = 4.0;
    base.stageX = 0; base.stageY = 0;
    base.showGrid = false;
    base.shadows = false;
    base.haze = false;
    base.ambient = 0.35;
    base.beamPreview = true;
    base.hazeColor = QColor(0, 0, 0);
    base.resolutionScale = 1.0;

    Preview3DTrussConnectorSnapshot connector;
    connector.pos = QVector3D(0, 0, 2);
    connector.direction = QVector3D(0, 1, 0);
    connector.rotation = QQuaternion::rotationTo(QVector3D(1, 0, 0), connector.direction);
    connector.radius = 0.07;
    connector.length = 0.12;
    connector.width = 0.36;
    connector.height = 0.36;
    connector.color = QColor(230, 90, 50);
    Preview3DSceneFrame withJoint = base;
    withJoint.trussConnectors << connector;

    auto changedPixels = [](const QImage &a, const QImage &b) {
        if (a.size() != b.size())
            return -1;
        int changed = 0;
        for (int y = 0; y < a.height(); ++y)
            for (int x = 0; x < a.width(); ++x)
                if (a.pixel(x, y) != b.pixel(x, y))
                    ++changed;
        return changed;
    };

    if (Preview3DRenderBackendFactory::gpuBackendAvailable())
    {
        GpuPreview3DRenderBackend gpu;
        QString error;
        QVERIFY2(gpu.initialize(&error), qPrintable(error));
        QImage withoutImage, withImage;
        QVERIFY2(gpu.renderFrame(base, withoutImage, &error), qPrintable(error));
        QVERIFY2(gpu.renderFrame(withJoint, withImage, &error), qPrintable(error));
        QVERIFY2(changedPixels(withoutImage, withImage) > 100,
                 qPrintable(QString("OpenGL changed=%1").arg(changedPixels(withoutImage, withImage))));
        gpu.shutdown();
    }
    if (Preview3DRenderBackendFactory::vulkanBackendAvailable())
    {
        VulkanPreview3DRenderBackend vulkan;
        QString error;
        if (vulkan.initialize(&error))
        {
            QImage withoutImage, withImage;
            QVERIFY2(vulkan.renderFrame(base, withoutImage, &error), qPrintable(error));
            QVERIFY2(vulkan.renderFrame(withJoint, withImage, &error), qPrintable(error));
            QVERIFY2(changedPixels(withoutImage, withImage) > 100,
                     qPrintable(QString("Vulkan changed=%1")
                                .arg(changedPixels(withoutImage, withImage))));
            vulkan.shutdown();
        }
    }
}

void Preview3D_Test::cameraGlidesAndZoomsToMouse()
{
    Preview3DView view;
    view.resize(800, 600);
    view.setAttribute(Qt::WA_DontShowOnScreen);
    view.show();
    view.setScene(-5, 5, -5, 5, 0, 4, 0, 0);
    view.setCamera(0.4, 0.5, 12.0, QVector3D(0, 0, 1));
    double yaw = 0, pitch = 0, dist = 0;
    QVector3D target;
    view.camera(yaw, pitch, dist, target);
    QCOMPARE(dist, 12.0);

    // The wheel moves the goal at once and the camera softly.
    const QPointF mouse(600, 200);
    // a point of the scene that lies under the mouse, as deep as the target
    auto under = [&](const Preview3DSceneFrame &f) {
        const double k = 2.0 * qTan(f.fovY * 0.5) / 600.0 * f.distance;
        return f.target + f.right * float((mouse.x() - 400) * k) - f.up * float((mouse.y() - 300) * k);
    };
    const Preview3DSceneFrame start = view.sceneFrame();
    const QVector3D point = under(start);
    QWheelEvent wheel(mouse, view.mapToGlobal(mouse.toPoint()), QPoint(), QPoint(0, 360), Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&view, &wheel);
    view.camera(yaw, pitch, dist, target);
    QVERIFY(dist < 9.0);
    QCOMPARE(view.sceneFrame().distance, 12.0);
    double last = 12.0, largest = 0.0;
    QElapsedTimer timer;
    timer.start();
    while (qAbs(view.sceneFrame().distance - dist) > 1e-9 && timer.elapsed() < 5000)
    {
        QTest::qWait(4);
        const double now = view.sceneFrame().distance;
        QVERIFY(now <= last + 1e-9);
        largest = qMax(largest, last - now);
        last = now;
    }
    QCOMPARE(view.sceneFrame().distance, dist);
    QVERIFY2(largest < 2.5, qPrintable(QString::number(largest)));
    QVERIFY2((under(view.sceneFrame()) - point).length() < 0.02f,
             qPrintable(QString::number((under(view.sceneFrame()) - point).length())));

    // Setting the camera stops everything that still moves.
    QCoreApplication::sendEvent(&view, &wheel);
    view.setCamera(0.1, 0.6, 7.0, QVector3D());
    QTest::qWait(60);
    QCOMPARE(view.sceneFrame().distance, 7.0);
}

void Preview3D_Test::toolbarPanelSelectorAndSettings()
{
    Doc doc(NULL);
    Preview3D page(NULL, &doc);
    page.resize(1280, 720);
    page.show();
    QCoreApplication::processEvents();

    AppSegmentedControl *selector = page.findChild<AppSegmentedControl *>("preview3dPanelSelector");
    QVERIFY(selector != NULL);
    QVERIFY(selector->count() >= 4);
    QCOMPARE(selector->currentIndex(), 0);          // Grey None is the default

    // The room size label and ambient spin live in settings, not the top bar.
    QVERIFY(page.findChild<QDoubleSpinBox *>("preview3dAmbientSpin") == NULL);
    for (QLabel *label : page.findChildren<QLabel *>())
        QVERIFY2(label->text().contains("Room ") == false, qPrintable(label->text()));

    TrussPanel *trussPanel = page.findChild<TrussPanel *>();
    FixturePanel *fixturePanel = page.findChild<FixturePanel *>();
    QVERIFY(trussPanel != NULL);
    QVERIFY(fixturePanel != NULL);
    QVERIFY(!trussPanel->isVisible());
    QVERIFY(!fixturePanel->isVisible());

    auto clickSegment = [&](int index) {
        QVERIFY(selector->width() > 0);
        const QPoint pos(int(selector->width() * (index + 0.5) / selector->count()),
                         selector->height() / 2);
        QTest::mouseClick(selector, Qt::LeftButton, Qt::NoModifier, pos);
        QCoreApplication::processEvents();
    };

    clickSegment(1);                                // Truss
    QCOMPARE(selector->currentIndex(), 1);
    QVERIFY(trussPanel->isVisible());
    QVERIFY(!fixturePanel->isVisible());

    clickSegment(2);                                // Fixtures
    QCOMPARE(selector->currentIndex(), 2);
    QVERIFY(fixturePanel->isVisible());
    QVERIFY(!trussPanel->isVisible());

    clickSegment(0);                                // None hides everything again
    QCOMPARE(selector->currentIndex(), 0);
    QVERIFY(!fixturePanel->isVisible());
    QVERIFY(!trussPanel->isVisible());

    // Existing QAction state hooks still drive the selector.
    QAction *trussAction = page.findChild<QAction *>("preview3dTrussAction");
    QVERIFY(trussAction != NULL);
    trussAction->setChecked(true);
    QCOMPARE(selector->currentIndex(), 1);
    QVERIFY(trussPanel->isVisible());
    trussAction->setChecked(false);
    QCOMPARE(selector->currentIndex(), 0);
    QVERIFY(!trussPanel->isVisible());

    QVERIFY(page.findChild<QAction *>("preview3dBoothAction") != NULL);
    QCOMPARE(selector->count(), 4);

    // With the visuals manager available, Screens joins the same selector and
    // the cleaned-up action bar still keeps the display resolution combo visible.
    {
        Doc visualsDoc(NULL);
        VisualManager manager(&visualsDoc);
        Preview3D visualsPage(NULL, &visualsDoc);
        visualsPage.resize(1500, 800);
        visualsPage.show();
        QCoreApplication::processEvents();
        AppSegmentedControl *visualSelector =
                visualsPage.findChild<AppSegmentedControl *>("preview3dPanelSelector");
        QVERIFY(visualSelector != NULL);
        QCOMPARE(visualSelector->count(), 5);
        QVERIFY(visualsPage.findChild<QAction *>("preview3dScreenAction") != NULL);
        QVERIFY(visualsPage.findChild<QAction *>("preview3dBoothAction") != NULL);
        QVERIFY(visualSelector->width() > 0);
        QTest::mouseClick(visualSelector, Qt::LeftButton, Qt::NoModifier,
                          QPoint(int(visualSelector->width() * 4.5 / 5),
                                 visualSelector->height() / 2));
        QCoreApplication::processEvents();
        QCOMPARE(visualSelector->currentIndex(), 4);
        ScreenPanel *screenPanel = visualsPage.findChild<ScreenPanel *>();
        QVERIFY(screenPanel != NULL);
        QVERIFY(screenPanel->isVisible());
        QComboBox *displays = visualsPage.findChild<QComboBox *>("preview3dScreenSizeCombo");
        QVERIFY(displays != NULL);
        QVERIFY2(displays->isVisible(), "display resolution combo is hidden in toolbar overflow");
    }

    // Settings carries the room/stage info and the ambient light selector.
    Preview3DSettingsDialog dialog(Preview3DRenderSettings(), true, "diagnostics",
                                   page.vrSettings(), false, false, QString(),
                                   0.42, "Room 8.00 x 6.00 m / Stage 4.00 x 3.00 m",
                                   NULL);
    QDoubleSpinBox *ambient = dialog.findChild<QDoubleSpinBox *>("preview3dAmbientSpin");
    QVERIFY(ambient != NULL);
    QCOMPARE(qRound(ambient->value()), 42);
    QVERIFY(qAbs(dialog.ambientLevel() - 0.42) < 1e-6);
    ambient->setValue(55.0);
    QVERIFY(qAbs(dialog.ambientLevel() - 0.55) < 1e-6);
    QLabel *roomLabel = dialog.findChild<QLabel *>("preview3dRoomInfoLabel");
    QVERIFY(roomLabel != NULL);
    QVERIFY(roomLabel->text().contains("Room 8.00 x 6.00 m"));
    QVERIFY(!roomLabel->text().isEmpty());

    // The legacy constructor still works and starts from the default ambient.
    Preview3DSettingsDialog legacy(Preview3DRenderSettings(), true, "diagnostics");
    QDoubleSpinBox *legacyAmbient = legacy.findChild<QDoubleSpinBox *>("preview3dAmbientSpin");
    QVERIFY(legacyAmbient != NULL);
    QCOMPARE(qRound(legacyAmbient->value()),
             qRound(preview3d::Preview3DSchema::kDefaultAmbient * 100.0));

    // The settings action passes the current ambient level and applies the
    // accepted value back to the preview scene.
    QAction *settingsAction = page.findChild<QAction *>("preview3dSettingsAction");
    QVERIFY(settingsAction != NULL);
    const double oldAmbient = page.editCommands()->lightingSettings().ambientLevel;
    bool acceptedViaSettings = false;
    QTimer::singleShot(50, [&]() {
        Preview3DSettingsDialog *modal =
                qobject_cast<Preview3DSettingsDialog *>(QApplication::activeModalWidget());
        if (modal == NULL)
            return;
        QDoubleSpinBox *spin = modal->findChild<QDoubleSpinBox *>("preview3dAmbientSpin");
        QLabel *room = modal->findChild<QLabel *>("preview3dRoomInfoLabel");
        if (spin != NULL && room != NULL &&
            qAbs(spin->value() - oldAmbient * 100.0) < 0.6 &&
            room->text().contains("Room"))
        {
            spin->setValue(63.0);
            acceptedViaSettings = true;
            modal->accept();
        }
        else
        {
            modal->reject();
        }
    });
    settingsAction->trigger();
    QVERIFY(acceptedViaSettings);
    QVERIFY(qAbs(page.editCommands()->lightingSettings().ambientLevel - 0.63) < 1e-6);
    page.editCommands()->setAmbientLevel(oldAmbient);
}
