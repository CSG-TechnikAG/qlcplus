/*
  Q Light Controller Plus
  preview3d_bench

  Headless offscreen stereo/scene benchmark for the Vulkan Preview3D engine.
  Writes CSV rows per frame and optional P50/P95/P99 summaries; compares two
  CSV runs for regressions. The scene SHOW with --save <png> makes a picture to
  look at (--ambient, --no-haze, --no-smoke, --eye x,y,z, --target x,y,z).
*/

#include <QGuiApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTextStream>
#include <QVector>

#include "vulkanrenderer.h"
#include "preview3dsceneframe.h"
#include "environment/importedmodel.h"

namespace
{

Preview3DSceneFrame makeScene(const QString &name, int envTriangles)
{
    Preview3DSceneFrame f;
    const bool m = (name == "M");
    const bool l = (name == "L");
    f.viewport = QSize(1832, 1920); // Quest 3 per-eye resolution
    f.eye = QVector3D(6, -7, 3.5f);
    f.target = QVector3D(0, 0, 1.0f);
    f.up = QVector3D(0, 0, 1);
    f.fovY = qDegreesToRadians(90.0);
    f.nearPlane = 0.05;
    f.roomX0 = -5; f.roomX1 = 5;
    f.roomY0 = -4; f.roomY1 = 4;
    f.zFloor = -0.5; f.zTop = 4.5;
    f.stageX = 6; f.stageY = 4;
    f.showGrid = true;
    f.beamPreview = true;
    f.ambient = 0.15;
    f.hazeColor = QColor(11, 17, 24);

    const int fixtureCount = m ? 100 : (l ? 60 : 20);
    for (int i = 0; i < fixtureCount; ++i)
    {
        FixtureInstance fi;
        fi.id = quint32(i + 1);
        fi.name = QStringLiteral("Fixture %1").arg(i);
        const int col = i % 5;
        const int row = (i / 5) % 4;
        fi.pos = QVector3D(float(-4 + col * 2.0), float(-3 + row * 2.0),
                           2.2f + float((i % 3) * 0.5));
        fi.size = QVector3D(0.3f, 0.35f, 0.3f);
        fi.yaw = float((i * 37) % 360);
        fi.color = QColor::fromHsv((i * 47) % 360, 210, 255);
        fi.model = (i % 3 == 0) ? FixtureModel::MovingHead
                  : (i % 3 == 1) ? FixtureModel::Par : FixtureModel::Bar;
        fi.ledCols = 8;
        fi.ledRows = 1;
        fi.beamDeg = 22.0;
        fi.live = true;
        fi.liveColor = fi.color;
        fi.liveIntensity = 0.8;
        fi.liveDir = QVector3D(0, 1, -0.4f).normalized();
        fi.liveDirValid = fi.model == FixtureModel::MovingHead;
        if (fi.model == FixtureModel::Bar)
        {
            for (int c = 0; c < 8; ++c)
            {
                fi.liveHeads << QColor::fromHsv((i * 13 + c * 40) % 360, 200, 255);
                fi.liveHeadIntensity << 0.8;
            }
        }
        f.fixtures << fi;

        Preview3DBeamSnapshot beam;
        beam.origin = fi.pos + QVector3D(0, 0.2f, 0);
        beam.rotation = QQuaternion::rotationTo(QVector3D(0, 1, 0),
                                                (f.target - beam.origin).normalized());
        beam.beamDeg = fi.beamDeg;
        beam.length = 7.0;
        beam.color = fi.color;
        beam.alpha = 70;
        f.beams << beam;
    }

    const int trusses = l ? 40 : 10;
    for (int i = 0; i < trusses; ++i)
    {
        Preview3DTrussSegmentSnapshot seg;
        seg.a = QVector3D(-3.0f, float((i % 5) * 1.2 - 2.4), 3.0f + float(i / 10));
        seg.b = QVector3D(3.0f, seg.a.y(), seg.a.z());
        seg.radius = 0.03;
        seg.color = QColor(180, 184, 190);
        seg.chord = true;
        f.trussSegments << seg;
    }
    if (l)
    {
        // 250k-triangle-room approximation: 10k truss-like segments (~120k
        // triangles) plus volumetric smoke to stress the raster path.
        for (int i = 0; i < 10000; ++i)
        {
            Preview3DTrussSegmentSnapshot seg;
            const float z = 0.2f + float(i % 20) * 0.2f;
            const float y = -3.5f + float((i / 20) % 35) * 0.2f;
            seg.a = QVector3D(-4.5f, y, z);
            seg.b = QVector3D(4.5f, y, z);
            seg.radius = 0.012;
            seg.color = QColor(120, 128, 140);
            seg.chord = false;
            f.trussSegments << seg;
        }
    }
    for (int i = 0; i < (m ? 60 : 30); ++i)
    {
        Preview3DSmokeSnapshot s;
        s.pos = QVector3D(float((i % 6) * 1.5 - 3.5), float((i / 6) * 1.2 - 2.0), 1.2f);
        s.size = 0.7;
        s.alpha = 0.08;
        s.haze = false;
        f.smoke << s;
    }
    if (envTriangles > 0)
    {
        preview3d::ImportedModel model;
        preview3d::ImportedMaterial mat;
        mat.name = "Benchmark";
        mat.baseColor = QColor(120, 132, 148);
        mat.roughness = 0.85;
        model.materials << mat;
        preview3d::ImportedMeshPart part;
        part.name = "EnvironmentGrid";
        part.materialIndex = 0;
        int cells = qMax(1, int(qSqrt(envTriangles / 2.0)));
        while (2 * cells * cells > envTriangles && cells > 1)
            --cells;
        for (int y = 0; y <= cells; ++y)
            for (int x = 0; x <= cells; ++x)
            {
                part.positions << QVector3D(float(-5.0 + 10.0 * x / cells),
                                             float(-4.0 + 8.0 * y / cells), 0.0f);
                part.normals << QVector3D(0, 0, 1);
                part.texCoords << QVector2D(float(x) / cells, float(y) / cells);
            }
        for (int y = 0; y < cells; ++y)
            for (int x = 0; x < cells; ++x)
            {
                const quint32 a = quint32(y * (cells + 1) + x);
                const quint32 b = a + 1;
                const quint32 c = a + quint32(cells + 1);
                const quint32 d = c + 1;
                part.indices << a << c << b << b << c << d;
            }
        model.parts << part;
        model.normalizedBoundsMin = QVector3D(-5, -4, 0);
        model.normalizedBoundsMax = QVector3D(5, 4, 0.01f);
        model.sourceBoundsMin = model.normalizedBoundsMin;
        model.sourceBoundsMax = model.normalizedBoundsMax;
        model.sourceTriangles = model.triangleCount();
        const QByteArray bytes = model.encode();
        QSharedPointer<preview3d::EnvironmentAsset> asset(new preview3d::EnvironmentAsset);
        asset->model = model;
        asset->bytes = bytes;
        asset->hash = preview3d::environmentHash(bytes);
        asset->model.assetHash = asset->hash;
        f.environment.mode = preview3d::EnvironmentMode::Imported;
        f.environment.name = "benchmark-grid";
        f.environment.sourceHash = asset->hash;
        f.environment.embedded = true;
        f.environment.collision = true;
        f.environment.dimensions = QVector3D(10, 8, 4.0f);
        f.environmentAsset = asset;
    }
    return f;
}

/** A small rig with everything a show has: spots, washes, LED bars, a strobe,
 *  a display, haze and a smoke machine. To look at, not only to measure. */
Preview3DSceneFrame makeShow(bool smoke, bool haze, double ambient)
{
    Preview3DSceneFrame f;
    f.viewport = QSize(1600, 900);
    f.eye = QVector3D(4.0f, -5.2f, 1.75f);
    f.target = QVector3D(4.0f, 3.0f, 1.55f);
    f.up = QVector3D(0, 0, 1);
    f.fovY = qDegreesToRadians(52.0);
    f.roomX0 = -2; f.roomX1 = 10;
    f.roomY0 = -7; f.roomY1 = 7;
    f.zFloor = -0.6; f.zTop = 5.0;
    f.stageX = 8; f.stageY = 5;
    f.showGrid = false;
    f.live = true;
    f.ambient = ambient;
    f.haze = haze;
    f.smokeHaze = haze ? 0.8 : 0.0;
    f.hazeDensity = haze ? 0.05 : 0.0;
    f.hazeColor = QColor(11, 17, 24);

    auto truss = [&f](QVector3D a, QVector3D b)
    {
        const QVector3D dir = (b - a).normalized();
        QVector3D side = QVector3D::crossProduct(dir, qAbs(dir.z()) > 0.9f ? QVector3D(0, 1, 0) : QVector3D(0, 0, 1)).normalized();
        const QVector3D up = QVector3D::crossProduct(side, dir).normalized();
        const float w = 0.145f;
        const QVector3D c[4] = { side * w + up * w, side * -w + up * w, side * -w - up * w, side * w - up * w };
        for (const QVector3D &o : c)
        {
            Preview3DTrussSegmentSnapshot s;
            s.a = a + o; s.b = b + o; s.radius = 0.025; s.color = QColor(196, 199, 204); s.chord = true;
            f.trussSegments << s;
        }
        const int bays = qMax(1, qRound((b - a).length() / 0.5f));
        for (int i = 0; i < bays; ++i)
            for (int k = 0; k < 4; ++k)
            {
                Preview3DTrussSegmentSnapshot s;
                s.a = a + (b - a) * (float(i) / bays) + c[k];
                s.b = a + (b - a) * (float(i + 1) / bays) + c[(k + 1) % 4];
                s.radius = 0.01; s.color = QColor(196, 199, 204);
                f.trussSegments << s;
            }
    };
    truss(QVector3D(0.3f, 4.6f, 0.0f), QVector3D(0.3f, 4.6f, 3.6f));
    truss(QVector3D(7.7f, 4.6f, 0.0f), QVector3D(7.7f, 4.6f, 3.6f));
    truss(QVector3D(0.3f, 4.6f, 3.6f), QVector3D(7.7f, 4.6f, 3.6f));
    truss(QVector3D(0.3f, 0.6f, 3.6f), QVector3D(7.7f, 0.6f, 3.6f));

    auto add = [&f](FixtureModel model, QVector3D pos, QVector3D dir, QColor color, double beam, double watts)
    {
        FixtureInstance fi;
        fi.id = quint32(f.fixtures.size() + 1);
        fi.model = model;
        fi.pos = pos;
        fi.color = fi.liveColor = color;
        fi.beamDeg = beam;
        fi.live = true;
        fi.liveIntensity = 1.0;
        fi.lightPowerScale = watts;
        dir.normalize();
        fi.liveDir = dir;
        fi.liveDirValid = model == FixtureModel::MovingHead;
        fi.yaw = qRadiansToDegrees(qAtan2(-double(dir.x()), double(dir.y())));
        fi.pitch = qRadiansToDegrees(qAsin(double(dir.z())));
        fi.size = model == FixtureModel::MovingHead ? QVector3D(0.3f, 0.3f, 0.42f) : QVector3D(0.24f, 0.28f, 0.24f);
        f.fixtures << fi;
        Preview3DBeamSnapshot b;       // only says that beams are to be seen
        b.origin = pos;
        f.beams << b;
        return int(f.fixtures.size()) - 1;
    };
    const QColor cyan(40, 190, 255), magenta(255, 40, 190), amber(255, 150, 40), white(255, 244, 228);
    add(FixtureModel::MovingHead, QVector3D(1.6f, 4.4f, 3.25f), QVector3D(0.30f, -0.75f, -0.62f), cyan, 9.0, 1.5);
    add(FixtureModel::MovingHead, QVector3D(3.2f, 4.4f, 3.25f), QVector3D(-0.35f, -0.62f, -0.70f), cyan, 9.0, 1.5);
    add(FixtureModel::MovingHead, QVector3D(4.8f, 4.4f, 3.25f), QVector3D(0.35f, -0.62f, -0.70f), cyan, 9.0, 1.5);
    add(FixtureModel::MovingHead, QVector3D(6.4f, 4.4f, 3.25f), QVector3D(-0.30f, -0.75f, -0.62f), cyan, 9.0, 1.5);
    add(FixtureModel::MovingHead, QVector3D(0.6f, 3.6f, 0.45f), QVector3D(0.35f, 0.05f, 0.90f), magenta, 6.0, 1.5);
    add(FixtureModel::MovingHead, QVector3D(7.4f, 3.6f, 0.45f), QVector3D(-0.35f, 0.05f, 0.90f), magenta, 6.0, 1.5);
    for (int i = 0; i < 4; ++i)
        add(FixtureModel::Par, QVector3D(1.3f + i * 1.8f, 0.65f, 3.3f), QVector3D(0, 0.55f, -0.84f), i % 2 ? amber : magenta, 26.0, 1.2);
    for (int i = 0; i < 2; ++i)
    {
        FixtureInstance &bar = f.fixtures[add(FixtureModel::Bar, QVector3D(2.4f + i * 3.2f, 4.2f, 0.09f), QVector3D(0, -0.35f, 0.94f), amber, 30.0, 0.35)];
        bar.size = QVector3D(1.0f, 0.12f, 0.12f);
        bar.ledCols = 8;
        for (int h = 0; h < 8; ++h)
        {
            bar.liveHeads << QColor::fromHsv(20 + h * 5, 230, 255);
            bar.liveHeadIntensity << 0.8;
        }
    }
    Preview3DPropSnapshot table;            // DJ booth and a riser to catch shadows
    table.pos = QVector3D(4.0f, 2.7f, 0.5f);
    table.size = QVector3D(1.8f, 0.6f, 1.0f);
    table.color = QColor(44, 46, 52);
    f.props << table;

    Preview3DScreenSnapshot screen;
    const float y = 4.75f, x0 = 2.0f, x1 = 6.0f, z0 = 1.0f, z1 = 3.25f;
    screen.corners[0] = QVector3D(x0, y, z1);
    screen.corners[1] = QVector3D(x1, y, z1);
    screen.corners[2] = QVector3D(x1, y, z0);
    screen.corners[3] = QVector3D(x0, y, z0);
    f.screens << screen;
    QImage picture(640, 360, QImage::Format_RGB32);
    for (int py = 0; py < picture.height(); ++py)
        for (int px = 0; px < picture.width(); ++px)
        {
            const double u = px / 640.0 - 0.5, v = py / 360.0 - 0.5;
            const double r = qSqrt(u * u * 3.2 + v * v), k = 0.5 + 0.5 * qSin(r * 34.0);
            picture.setPixelColor(px, py, QColor::fromHsv(int(200 + r * 160) % 360, 220, int(230 * k * qBound(0.0, 1.25 - r, 1.0))));
        }
    f.screenPicture = picture;

    if (smoke)
        for (int i = 0; i < 90; ++i)
        {
            // a plume of a fogger from the left and what it has left behind
            const double t = i / 89.0;
            Preview3DSmokeSnapshot s;
            s.pos = QVector3D(float(0.4 + 5.2 * t), float(1.6 + 0.9 * t + 0.35 * t * qSin(i * 2.4)),
                              float(0.35 + 0.8 * t * t + 0.4 * t * qSin(i * 1.7)));
            s.size = 0.16 + 1.0 * t;
            s.alpha = 0.12 * qPow(1.0 - t * 0.85, 1.2);
            f.smoke << s;
        }
    return f;
}

double percentile(QVector<double> values, double p)
{
    if (values.isEmpty())
        return 0.0;
    std::sort(values.begin(), values.end());
    const int idx = qBound(0, int(qRound((values.size() - 1) * p)), values.size() - 1);
    return values.at(idx);
}

bool runCompare(const QString &baselinePath, const QString &newPath, QString *error)
{
    auto load = [](const QString &path, QMap<QString, QVector<double>> &out, QString *err) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        {
            if (err) *err = QStringLiteral("Cannot open %1").arg(path);
            return false;
        }
        QTextStream in(&file);
        QString header = in.readLine();
        if (!header.startsWith("scene,"))
        {
            if (err) *err = QStringLiteral("Invalid benchmark CSV: %1").arg(path);
            return false;
        }
        while (!in.atEnd())
        {
            const QString line = in.readLine().trimmed();
            if (line.isEmpty())
                continue;
            const QStringList cols = line.split(',');
            if (cols.size() < 7)
                continue;
            const QString key = cols.mid(0, 3).join('|');
            out[key] << cols.at(5).toDouble();
        }
        return true;
    };
    QMap<QString, QVector<double>> base, fresh;
    if (!load(baselinePath, base, error) || !load(newPath, fresh, error))
        return false;
    QTextStream out(stdout);
    out << "key,baseline_p95_ms,new_p95_ms,delta_pct\n";
    for (auto it = fresh.constBegin(); it != fresh.constEnd(); ++it)
    {
        const double oldP95 = percentile(base.value(it.key()), 0.95);
        const double newP95 = percentile(it.value(), 0.95);
        const double delta = oldP95 > 0.0 ? (newP95 - oldP95) / oldP95 * 100.0 : 0.0;
        out << it.key() << "," << QString::number(oldP95, 'f', 3) << ","
            << QString::number(newP95, 'f', 3) << ","
            << QString::number(delta, 'f', 1) << "\n";
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QTextStream out(stdout);

    QString sceneName = "S";
    QString tier = "auto";
    double scale = 1.0;
    int frames = 30;
    int envTriangles = 0;
    QString csvPath;
    QString compareBase;
    QString picturePath;
    double ambient = 0.06;
    bool smoke = true, haze = true;
    QStringList eye, target;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i)
    {
        if (args.at(i) == "--scene" && i + 1 < args.size())
            sceneName = args.at(++i).toUpper();
        else if (args.at(i) == "--tier" && i + 1 < args.size())
            tier = args.at(++i).toLower();
        else if (args.at(i) == "--scale" && i + 1 < args.size())
            scale = args.at(++i).toDouble();
        else if (args.at(i) == "--frames" && i + 1 < args.size())
            frames = qMax(1, args.at(++i).toInt());
        else if (args.at(i) == "--env-tris" && i + 1 < args.size())
            envTriangles = qMax(0, args.at(++i).toInt());
        else if (args.at(i) == "--csv" && i + 1 < args.size())
            csvPath = args.at(++i);
        else if (args.at(i) == "--compare" && i + 1 < args.size())
            compareBase = args.at(++i);
        else if (args.at(i) == "--save" && i + 1 < args.size())
            picturePath = args.at(++i);
        else if (args.at(i) == "--ambient" && i + 1 < args.size())
            ambient = args.at(++i).toDouble();
        else if (args.at(i) == "--eye" && i + 1 < args.size())
            eye = args.at(++i).split(QLatin1Char(','));
        else if (args.at(i) == "--target" && i + 1 < args.size())
            target = args.at(++i).split(QLatin1Char(','));
        else if (args.at(i) == "--no-smoke")
            smoke = false;
        else if (args.at(i) == "--no-haze")
            haze = false;
    }
    if (!compareBase.isEmpty() && !csvPath.isEmpty())
    {
        QString error;
        if (!runCompare(compareBase, csvPath, &error))
        {
            out << "error: " << error << "\n";
            return 1;
        }
        return 0;
    }

    Preview3DVulkanRenderer renderer;
    if (tier == "raster")
        renderer.setQualityTier(Preview3DVulkanRenderer::Tier::Raster);
    else if (tier == "rt-reduced")
        renderer.setQualityTier(Preview3DVulkanRenderer::Tier::RtReduced);
    else if (tier == "rt-hw")
        renderer.setQualityTier(Preview3DVulkanRenderer::Tier::RtHw);
    else
        renderer.setQualityTier(Preview3DVulkanRenderer::Tier::Auto);

    QString error;
    if (!renderer.initialize(&error))
    {
        out << "error: " << error << "\n";
        return 2;
    }
    Preview3DSceneFrame frame = sceneName == "SHOW" ? makeShow(smoke, haze, ambient)
                                                    : makeScene(sceneName, envTriangles);
    frame.resolutionScale = scale;
    if (eye.size() == 3)
        frame.eye = QVector3D(eye.at(0).toFloat(), eye.at(1).toFloat(), eye.at(2).toFloat());
    if (target.size() == 3)
        frame.target = QVector3D(target.at(0).toFloat(), target.at(1).toFloat(), target.at(2).toFloat());

    QFile csvFile;
    QTextStream csv;
    if (!csvPath.isEmpty())
    {
        csvFile.setFileName(csvPath);
        if (!csvFile.open(QIODevice::WriteOnly | QIODevice::Text))
        {
            out << "error: cannot write " << csvPath << "\n";
            return 3;
        }
        csv.setDevice(&csvFile);
    }
    csv << "scene,tier,scale,frame,cpu_ms,gpu_ms,viewport_w,viewport_h\n";
    out << "scene,tier,scale,frame,cpu_ms,gpu_ms\n";

    QVector<double> cpuTimes, gpuTimes;
    QImage image;
    for (int i = 0; i < frames; ++i)
    {
        if (picturePath.isEmpty())
            frame.fixtures[0].pos.setX(frame.fixtures[0].pos.x() + 0.002f);
        QElapsedTimer timer;
        timer.start();
        if (!renderer.render(frame, image, &error))
        {
            out << "error: frame " << i << ": " << error << "\n";
            return 4;
        }
        const double cpuMs = timer.nsecsElapsed() / 1e6;
        const double gpuMs = renderer.lastGpuTimeMs();
        cpuTimes << cpuMs;
        gpuTimes << gpuMs;
        const QString tierNow = renderer.tierName();
        const QString row = QString("%1,%2,%3,%4,%5,%6")
                .arg(sceneName, tierNow).arg(scale, 0, 'f', 2).arg(i)
                .arg(cpuMs, 0, 'f', 3).arg(gpuMs, 0, 'f', 3);
        out << row << "\n";
        csv << row << "," << frame.viewport.width() << "," << frame.viewport.height() << "\n";
    }
    if (!picturePath.isEmpty() && !image.save(picturePath))
        out << "error: cannot write " << picturePath << "\n";
    out << "# " << renderer.diagnostics() << "\n";
    out << "# summary cpu p50=" << QString::number(percentile(cpuTimes, 0.5), 'f', 3)
        << " p95=" << QString::number(percentile(cpuTimes, 0.95), 'f', 3)
        << " p99=" << QString::number(percentile(cpuTimes, 0.99), 'f', 3) << "\n";
    out << "# summary gpu p50=" << QString::number(percentile(gpuTimes, 0.5), 'f', 3)
        << " p95=" << QString::number(percentile(gpuTimes, 0.95), 'f', 3)
        << " p99=" << QString::number(percentile(gpuTimes, 0.99), 'f', 3) << "\n";
    renderer.shutdown();
    return 0;
}
