/*
  Q Light Controller Plus - Unit test
  visuals_test.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtTest>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QListWidget>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <QTemporaryDir>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QToolButton>
#include <QTransform>
#include <QSignalSpy>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <functional>

#include "doc.h"
#include "preview3dopenglrenderer.h"
#include "mmvisualcatalog.h"
#include "preview3d/preview3d.h"
#include "screenpanel.h"
#include "screenscene.h"
#include "visualmanager.h"
#include "visualrenderer.h"
#include "visualstage.h"
#include "visualthread.h"
#include "visualwindow.h"
#include "vcframe.h"
#include "virtualconsole.h"
#include "vcvisuals.h"
#include "vcvisualsproperties.h"

#include "visuals_test.h"

using namespace MusicMode;

/*****************************************************************************
 * Storage and displays
 *****************************************************************************/

static QByteArray saved(const ScreenScene &scene)
{
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    QXmlStreamWriter writer(&buffer);
    scene.saveXML(&writer);
    return buffer.data();
}

static bool load(ScreenScene &scene, const QByteArray &xml)
{
    QXmlStreamReader reader(xml);
    return reader.readNextStartElement() && scene.loadXML(reader);
}

/** For looking at the pictures: VISUALS_PICTURES=<folder>. */
static void keep(const QImage &image, const QString &name)
{
    const QString folder = qEnvironmentVariable("VISUALS_PICTURES");
    if (folder.isEmpty() == false)
        image.save(folder + "/" + name + ".png");
}

void Visuals_Test::screensRoundTrip()
{
    ScreenScene scene;
    QVERIFY(saved(scene).isEmpty());        // workspaces without screens stay as they are
    ScreenSurface wall;
    wall.name = "LED \u00dc-Wand";
    wall.type = ScreenSurface::LedWall;
    wall.pos = QVector3D(1.5f, 0.25f, 3.0f);
    wall.width = 4.5;
    wall.height = 2.25;
    wall.yaw = -15;
    wall.pitch = 10;
    wall.latencyMs = 45;
    wall.maxOutput = 0.6;
    wall.pixelPitch = 3.9;
    wall.display.name = "DELL U2720Q";
    wall.display.serial = "ABC123";
    wall.display.index = 1;
    const int first = scene.add(wall);
    ScreenSurface mapped;
    mapped.type = ScreenSurface::Mapped;
    mapped.role = ScreenSurface::Accent;
    mapped.enabled = false;
    mapped.placed = false;
    mapped.region = QRectF(0.5, 0.25, 0.5, 0.5);
    mapped.corners = QPolygonF({ QPointF(0.1, 0), QPointF(0.9, 0.05), QPointF(1, 1), QPointF(0, 0.95) });
    mapped.faces << QPolygonF({ QPointF(0, 0), QPointF(0.5, 0), QPointF(0.5, 1) });
    scene.add(mapped);
    scene.setEnabled(true);

    ScreenScene loaded;
    QSignalSpy spy(&loaded, SIGNAL(changed(bool)));
    QVERIFY(load(loaded, saved(scene)));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().first().toBool(), false);      // loading is no edit
    QCOMPARE(saved(loaded), saved(scene));
    QCOMPARE(loaded.screens().size(), 2);
    QVERIFY(loaded.isEnabled());
    const ScreenSurface *s = loaded.screen(first);
    QCOMPARE(s->name, wall.name);
    QCOMPARE(s->display.serial, wall.display.serial);
    QCOMPARE(s->yaw, -15.0);
    QVERIFY(s->isWarped() == false);
    QVERIFY(loaded.screens().last().isWarped());
    QCOMPARE(loaded.screens().last().faces, mapped.faces);
    // a new screen never gets the number of an old one
    QVERIFY(loaded.add(ScreenSurface()) > 2);
}

void Visuals_Test::brokenScreensGetDefaults()
{
    ScreenScene scene;
    QVERIFY(load(scene, "<Screens Enabled=\"true\"><Screen ID=\"1\" Type=\"HOLOGRAM\"><Place X=\"nan\" Width=\"-3\"/>"
                        "<View MaxOutput=\"7\" LatencyMs=\"x\"/><Display Region=\"5,5 6,6\" Corners=\"1,2\"/><Face>1 2 3</Face>"
                        "<Future/></Screen><Unknown/><Screen ID=\"1\"/></Screens>"));
    QCOMPARE(scene.screens().size(), 2);
    const ScreenSurface &s = scene.screens().first();
    QCOMPARE(s.type, int(ScreenSurface::Projection));
    QCOMPARE(s.pos.x(), ScreenSurface().pos.x());
    QVERIFY(s.width > 0.0);
    QCOMPARE(s.maxOutput, 1.0);
    QCOMPARE(s.latencyMs, ScreenSurface().latencyMs);
    QCOMPARE(s.region, QRectF(0, 0, 1, 1));
    QVERIFY(s.isWarped() == false && s.faces.isEmpty());
    QVERIFY(scene.screens().last().id != s.id);
}

/** V21: the display counts, not the number of its port. */
void Visuals_Test::displaysAreFoundAgain()
{
    auto display = [](int index, const char *name, const char *maker, const char *model, const char *serial)
    {
        DisplayIdentity d;
        d.index = index;
        d.name = name;
        d.manufacturer = maker;
        d.model = model;
        d.serial = serial;
        return d;
    };
    const DisplayIdentity desk = display(0, "Desk", "Dell", "U2720Q", "A1");
    const DisplayIdentity beamer = display(1, "EPSON PJ", "Epson", "EB-X", "");
    const DisplayIdentity wallA = display(2, "NovaStar", "Nova", "MCTRL", "77"), wallB = display(3, "NovaStar", "Nova", "MCTRL", "78");
    QCOMPARE(beamer.find({ desk, beamer, wallA, wallB }), 1);

    // plugged in again on other ports
    DisplayIdentity moved = beamer, movedA = wallA, movedB = wallB;
    moved.index = 0;
    movedB.index = 2;
    movedA.index = 3;
    const QList<DisplayIdentity> now{ moved, desk, movedB, movedA };
    QCOMPARE(beamer.find(now), 0);
    QCOMPARE(wallA.find(now), 3);
    QCOMPARE(wallB.find(now), 2);
    // gone: no picture for the operator's display instead
    QCOMPARE(beamer.find({ desk, wallA }), -1);
    QCOMPARE(wallA.find({ desk, wallB }), -1);
    // another monitor on the port of the projector was never chosen
    DisplayIdentity port1 = display(1, "DISPLAY2", "Epson", "EB-X", ""), port2 = display(1, "DISPLAY2", "Dell", "U2720Q", "");
    QCOMPARE(port1.find({ desk, port2 }), -1);
    // two of a kind without serial numbers: the port decides
    DisplayIdentity tv1 = display(1, "TV", "LG", "C2", ""), tv2 = display(2, "TV", "LG", "C2", "");
    QCOMPARE(tv2.find({ desk, tv1, tv2 }), 2);
    // nothing but a number is known
    DisplayIdentity number;
    QCOMPARE(number.find(now), -1);
    number.index = 3;
    QCOMPARE(number.find(now), 3);
}

/*****************************************************************************
 * Timing
 *****************************************************************************/

static VisualPlan planAt(qint64 ms, int output, double fade = 0.0)
{
    VisualPlan p;
    p.nowMs = ms;
    p.beat = ms / 500.0;
    p.bpm = 120.0;
    p.running = true;
    p.output = output;
    p.fadeSec = fade;
    p.palette = paletteLibrary().first();
    p.aplCap = 0.35;
    p.aplPeak = 0.55;
    p.energyBand = 4;
    p.scene.density = 0.8;
    p.mainMix = 1.0;
    p.pulse = 0.5;
    return p;
}

void Visuals_Test::stageFollowsThePlan()
{
    VisualStage stage;
    QCOMPARE(stage.frame(0).weights[OutBlack], 1.0);
    stage.take(planAt(1000, OutShow));
    QCOMPARE(stage.frame(1000).weights[OutShow], 1.0);
    // live switch off: dark within the time of the plan, and not at once
    stage.take(planAt(2000, OutBlack, 0.8));
    const double half = stage.frame(2400).weights[OutShow];
    QVERIFY(half > 0.4 && half < 0.6);
    QCOMPARE(stage.frame(2800).weights[OutBlack], 1.0);
    // blackout: in the very next picture
    stage.take(planAt(3000, OutShow));
    stage.take(planAt(3033, OutBlack));
    QCOMPARE(stage.frame(3033).weights[OutBlack], 1.0);
    // paused: the scene stands still, the picture lives on
    VisualPlan paused = planAt(4000, OutShow);
    paused.timeScale = 0.0;
    stage.take(paused);
    stage.frame(4000);
    for (int ms = 4016; ms < 9000; ms += 16)
        stage.frame(ms);
    const StageFrame a = stage.frame(9000), b = stage.frame(9500);
    QVERIFY(qAbs(b.sceneSec - a.sceneSec) < 1e-3);
    QVERIFY(b.wallSec > a.wallSec + 0.4);
}

void Visuals_Test::stageOpensWithTheHit()
{
    VisualStage stage;
    stage.take(planAt(1000, OutBlack));
    VisualPlan p = planAt(1033, OutBlack);
    VisualAccent a;
    a.hook = HookHit;
    a.ms = 1100;
    a.beat = 2.2;
    a.opens = a.flash = true;
    p.accents << a;
    stage.take(p);
    // black to the last moment, open in the right one, although the plan still says black
    QCOMPARE(stage.frame(1095).weights[OutBlack], 1.0);
    QVERIFY(stage.frame(1095).flashAllowed == false);
    StageFrame f = stage.frame(1100);
    QCOMPARE(f.weights[OutShow], 1.0);
    QVERIFY(f.flashAllowed && f.peak && f.hit > 0.95);
    stage.take(planAt(1133, OutShow));
    f = stage.frame(1300);
    QCOMPARE(f.weights[OutShow], 1.0);
    QVERIFY(f.flashAllowed == false && f.peak && f.hit < 0.95);
    // the DJ has gone back into the build: the show never opened, so neither does the picture
    VisualStage other;
    other.take(planAt(1000, OutBlack));
    other.take(p);
    other.frame(1110);
    for (int ms = 1133; ms < 2200; ms += 33)
    {
        other.take(planAt(ms, OutBlack));
        other.frame(ms);
    }
    QCOMPARE(other.frame(2200).weights[OutBlack], 1.0);
}

/*****************************************************************************
 * Manager and panel
 *****************************************************************************/

void Visuals_Test::managerWithoutScreens()
{
    Doc doc(this);
    VisualManager manager(&doc);
    QCOMPARE(VisualManager::instance(), &manager);
    doc.setMode(Doc::Operate);
    QTest::qWait(250);
    QCOMPARE(manager.screensOnline(), 0);
    QCOMPARE(manager.statusText(), QString("No screens yet"));
    doc.setMode(Doc::Design);
}

/** V24: no OpenGL: a clear message, no window, no crash. */
void Visuals_Test::managerNeedsOpenGL()
{
    if (Preview3DOpenGLRenderer::isSupported())
        QSKIP("this host has OpenGL 3.3");
    Doc doc(this);
    VisualManager manager(&doc);
    ScreenSurface s;
    s.display = DisplayIdentity::connected().value(0);
    manager.scene()->add(s);
    QVERIFY(doc.isModified());
    manager.scene()->setEnabled(true);
    doc.setMode(Doc::Operate);
    QTest::qWait(250);
    QCOMPARE(manager.screensOnline(), 0);
    QVERIFY(manager.statusText().contains("OpenGL 3.3"));
    for (QWindow *w : QGuiApplication::allWindows())
        QVERIFY(qobject_cast<VisualWindow *>(w) == NULL);
    doc.setMode(Doc::Design);
}

void Visuals_Test::panelSetsUpAScreen()
{
    Doc doc(this);
    VisualManager manager(&doc);
    ScreenPanel panel(&manager);
    panel.findChild<QPushButton *>("screensAdd")->click();
    QCOMPARE(manager.scene()->screens().size(), 1);
    const int id = panel.selectedId();
    QCOMPARE(manager.scene()->screen(id)->role, int(ScreenSurface::Main));
    // nothing may open on the display of the operator by itself
    QVERIFY(manager.scene()->screen(id)->display.isSet() == false);
    QVERIFY(manager.scene()->isEnabled() == false);
    QCOMPARE(manager.screenIssue(*manager.scene()->screen(id)), QString("no display chosen"));

    panel.findChild<QDoubleSpinBox *>("screenWidth")->setValue(5.0);
    panel.findChild<QDoubleSpinBox *>("screenOutput")->setValue(50.0);
    panel.findChild<QComboBox *>("screenDisplay")->setCurrentIndex(1);
    QCOMPARE(manager.scene()->screen(id)->width, 5.0);
    QCOMPARE(manager.scene()->screen(id)->maxOutput, 0.5);
    QCOMPARE(manager.scene()->screen(id)->display.index, 0);
    QCOMPARE(manager.screenIssue(*manager.scene()->screen(id)).contains("not connected"), false);

    // a display that is away stays chosen
    ScreenSurface s = *manager.scene()->screen(id);
    s.display.name = s.display.model = "Projector";
    s.display.manufacturer = "Nobody";
    s.display.serial = "42";
    manager.scene()->replace(s);
    QVERIFY(panel.findChild<QComboBox *>("screenDisplay")->currentText().contains("not connected"));
    panel.findChild<QDoubleSpinBox *>("screenWidth")->setValue(6.0);
    QCOMPARE(manager.scene()->screen(id)->display.serial, QString("42"));
    QVERIFY(manager.screenIssue(*manager.scene()->screen(id)).contains("Projector"));

    panel.findChild<QPushButton *>("screensRemove")->click();
    QVERIFY(manager.scene()->screens().isEmpty());
    QCOMPARE(panel.selectedId(), -1);
}

/** Scrolling through the fields must not choose a display in passing. */
void Visuals_Test::wheelChoosesNothing()
{
    Doc doc(this);
    VisualManager manager(&doc);
    ScreenPanel panel(&manager);
    panel.resize(320, 500);
    panel.setAttribute(Qt::WA_DontShowOnScreen);
    panel.show();
    panel.findChild<QPushButton *>("screensAdd")->click();
    const int id = panel.selectedId();
    QComboBox *display = panel.findChild<QComboBox *>("screenDisplay");
    QDoubleSpinBox *width = panel.findChild<QDoubleSpinBox *>("screenWidth");
    const double before = width->value();
    display->setFocus();
    for (QWidget *w : QList<QWidget *>{ display, width })
    {
        for (int delta : { -120, 120, -120 })
        {
            const QPointF middle = w->rect().center();
            QWheelEvent wheel(middle, w->mapToGlobal(middle.toPoint()), QPoint(), QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(w, &wheel);
            QCOMPARE(display->currentIndex(), 0);
        }
    }
    QCOMPARE(width->value(), before);
    QVERIFY(manager.scene()->screen(id)->display.isSet() == false);
}

void Visuals_Test::optionsAreSaved()
{
    Doc doc(this);
    VisualManager manager(&doc);
    auto save = [&]()
    {
        QByteArray data;
        QXmlStreamWriter writer(&data);
        manager.saveXML(&writer);
        return data;
    };
    QVERIFY(save().isEmpty());          // nothing changed, nothing to store
    VisualOptions o;
    o.families &= ~sceneBit(SceneGlitch);
    o.master = 0.6;
    o.safeMode = o.stoppedCard = true;
    o.followBlackout = o.idleCard = false;
    o.night = VisualSettings::NightAfterhours;
    o.event = VisualSettings::EventWedding;
    o.logo = "logo.png";
    doc.resetModified();
    manager.scene()->setOptions(o);
    QVERIFY(doc.isModified());
    // all but the worlds counts at once
    QCOMPARE(manager.director().master(), 0.6);
    QVERIFY(manager.director().safeMode() && manager.director().followsBlackout() == false);
    // also without a screen
    const QByteArray data = save();
    manager.clearContents();
    QVERIFY(manager.scene()->options() == VisualOptions());
    QCOMPARE(manager.director().master(), 1.0);
    QXmlStreamReader reader(data);
    QVERIFY(reader.readNextStartElement());
    QVERIFY(manager.loadXML(reader));
    QVERIFY(manager.scene()->options() == o);
    QCOMPARE(manager.director().master(), 0.6);
    QVERIFY(manager.scene()->screens().isEmpty());
}

void Visuals_Test::widgetControlsTheVisuals()
{
    Doc doc(this);
    VisualManager manager(&doc);
    QScopedPointer<VirtualConsole> console(new VirtualConsole(NULL, &doc));
    QWidget parent;
    parent.setAttribute(Qt::WA_DontShowOnScreen);
    parent.resize(500, 500);
    VCVisuals widget(&parent, &doc);
    parent.show();
    QToolButton *screens = widget.findChild<QToolButton *>("visualsScreens"), *black = widget.findChild<QToolButton *>("visualsBlack"),
            *safe = widget.findChild<QToolButton *>("visualsSafe"), *preview = widget.findChild<QToolButton *>("visualsPreview");
    QSlider *brightness = widget.findChild<QSlider *>("visualsBrightness");
    // like all widgets it is locked in Design mode
    QVERIFY(screens->isEnabled() == false && brightness->isEnabled() == false);
    QVERIFY(preview->isEnabled() == false);
    ScreenSurface s;
    s.name = "Wand";
    manager.scene()->add(s);
    QCOMPARE(preview->isEnabled(), manager.isSupported());

    doc.setMode(Doc::Operate);
    screens->click();
    QVERIFY(manager.scene()->isEnabled());
    for (const QWindow *w : QGuiApplication::allWindows())
        QVERIFY(qobject_cast<const VisualWindow *>(w) == NULL);         // no display chosen
    black->click();
    QVERIFY(manager.director().blackout());
    brightness->setValue(40);
    QCOMPARE(manager.director().master(), 0.4);
    QCOMPARE(manager.scene()->options().master, 0.4);
    safe->click();
    QVERIFY(manager.director().safeMode() && manager.scene()->options().safeMode);
    safe->click();
    QVERIFY(manager.director().safeMode() == false);
    // and the other way round: changed elsewhere, shown here
    manager.control("screens_blackout", false);
    manager.control("visuals", false);
    manager.control("visual_master", 0.7);
    QVERIFY(screens->isChecked() == false && black->isChecked() == false);
    QCOMPARE(brightness->value(), 70);

    QTRY_VERIFY_WITH_TIMEOUT(widget.findChild<QLabel *>("visualsMusic")->toolTip().contains("Live Music widget"), 1000);
    if (manager.isSupported())
        QTest::qWait(1500);
    keep(widget.grab().toImage(), "widget");
    // everything has its place, also at the smallest size
    for (const QSize &size : { QSize(340, 340), widget.minimumSize() })
    {
        widget.resize(size);
        QTest::qWait(20);
        for (QWidget *w : widget.findChildren<QWidget *>())
            if (w->isVisible())
                QVERIFY2(QRect(w->mapTo(&widget, QPoint(0, 0)), w->size()).bottom() < widget.height(), qPrintable(w->objectName()));
        if (QGuiApplication::platformName() != QLatin1String("minimal"))      // it has no real fonts
            QVERIFY(widget.findChild<QSlider *>("visualsBrightness")->width() > 40);
    }
    doc.setMode(Doc::Design);
}

void Visuals_Test::widgetIsSavedAndCopied()
{
    Doc doc(this);
    VisualManager manager(&doc);
    QScopedPointer<VirtualConsole> console(new VirtualConsole(NULL, &doc));
    QWidget parent;
    VCFrame frame(&parent, &doc, true);
    VCVisuals *widget = new VCVisuals(&frame, &doc);
    widget->setCaption("Leinwand");
    widget->setGeometry(50, 60, 400, 300);
    QByteArray data;
    QXmlStreamWriter writer(&data);
    QVERIFY(frame.saveXML(&writer));
    QVERIFY(data.contains("<MusicVisuals"));

    VCFrame other(&parent, &doc, true);
    QBuffer file(&data);                // the widgets only read from a device
    QVERIFY(file.open(QIODevice::ReadOnly));
    QXmlStreamReader reader(&file);
    QVERIFY(reader.readNextStartElement());
    QVERIFY(other.loadXML(reader));
    const VCVisuals *loaded = other.findChild<VCVisuals *>();
    QVERIFY(loaded != NULL);
    QCOMPARE(loaded->caption(), QString("Leinwand"));
    QCOMPARE(loaded->geometry(), QRect(50, 60, 400, 300));
    const VCWidget *copy = widget->createCopy(&other);
    QVERIFY(copy != NULL);
    QCOMPARE(copy->type(), int(VCWidget::VisualsWidget));
    QCOMPARE(copy->caption(), QString("Leinwand"));
}

void Visuals_Test::propertiesOfTheWidget()
{
    Doc doc(this);
    VisualManager manager(&doc);
    QScopedPointer<VirtualConsole> console(new VirtualConsole(NULL, &doc));
    manager.scene()->add(ScreenSurface());
    QWidget parent;
    VCVisuals widget(&parent, &doc);
    VCVisualsProperties dialog(&widget);
    dialog.setAttribute(Qt::WA_DontShowOnScreen);
    dialog.show();
    QTabWidget *tabs = dialog.findChild<QTabWidget *>();
    QCOMPARE(tabs->count(), 3);
    for (int t = 0; t < 3; t++)
    {
        tabs->setCurrentIndex(t);
        QCoreApplication::processEvents();
        keep(dialog.grab().toImage(), QString("properties%1").arg(t));
    }
    QVERIFY2(dialog.height() <= 680 && dialog.minimumSizeHint().height() <= 620, qPrintable(QString::number(dialog.minimumSizeHint().height())));
    dialog.findChild<QCheckBox *>("familyGLITCH")->setChecked(false);
    dialog.findChild<QCheckBox *>("followBlackout")->setChecked(false);
    dialog.findChild<QLineEdit *>("visualsName")->setText("Beamer");
    dialog.findChild<QComboBox *>("event")->setCurrentIndex(VisualSettings::EventBirthday);
    QVERIFY(dialog.findChild<QCheckBox *>("familyTYPO_SCENE") == NULL);      // no texts yet
    manager.control("visuals", true);           // meanwhile
    dialog.accept();
    QCOMPARE(manager.scene()->options().families, ~SceneMask(0) & ~sceneBit(SceneGlitch));
    QCOMPARE(manager.scene()->options().followBlackout, false);
    QCOMPARE(manager.scene()->options().event, int(VisualSettings::EventBirthday));
    QCOMPARE(widget.caption(), QString("Beamer"));
    QVERIFY(manager.control("visual_night", "peak"));
    QCOMPARE(manager.stateJson().value("night").toString(), QString("PEAK"));
}

/*****************************************************************************
 * Pictures
 *****************************************************************************/

bool Visuals_Test::makeContext(QOpenGLContext &context, QOffscreenSurface &surface)
{
    if (Preview3DOpenGLRenderer::isSupported() == false)
        return false;
    context.setFormat(Preview3DOpenGLRenderer::surfaceFormat());
    if (context.create() == false)
        return false;
    surface.setFormat(context.format());
    surface.create();
    return context.makeCurrent(&surface);
}

/** The processor or a virtual machine draws: pictures are right but slow. */
static bool softwareDriver(QOpenGLContext &context)
{
    const QString name = QString::fromLatin1(reinterpret_cast<const char *>(context.functions()->glGetString(GL_RENDERER)));
    return name.contains("llvmpipe", Qt::CaseInsensitive) || name.contains("softpipe", Qt::CaseInsensitive)
            || name.contains("software", Qt::CaseInsensitive) || name.startsWith("D3D12") || name.startsWith("virgl");
}

#define NEED_CONTEXT \
    QOpenGLContext context; \
    QOffscreenSurface surface; \
    if (makeContext(context, surface) == false) \
        QSKIP("OpenGL 3.3 core is not available on this host"); \
    VisualRenderer renderer; \
    QString error; \
    QVERIFY2(renderer.initialize(&error), qPrintable(error));

/** Average brightness of a picture in linear light, the way the audience gets it. */
static double brightness(const QImage &image)
{
    double sum = 0.0;
    for (int y = 0; y < image.height(); y++)
    {
        for (int x = 0; x < image.width(); x++)
        {
            const QColor c = image.pixelColor(x, y);
            auto lin = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
            sum += 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
        }
    }
    return sum / qMax(1, image.width() * image.height());
}

/** A moment of a lively song: everything is known. */
static VisualPlan busyPlan(qint64 ms, int family, int variant, quint32 seed = 7)
{
    VisualPlan p = planAt(ms, OutShow);
    const Palette wish = paletteById(qEnvironmentVariable("VISUALS_PALETTE", "SUNSET"));
    p.palette = wish.isValid() ? wish : paletteLibrary().first();
    p.scene.family = family;
    p.scene.variant = variant;
    p.scene.seed = hashMix(seed, quint32(family * 31 + variant));
    p.scene.density = 0.7;
    p.scene.complexity = 0.6;
    p.scene.camera = VisualCatalog::hasDepth(family) ? CamDolly : CamDrift;
    p.scene.cameraBeats = 2;
    p.scene.bindings = (1u << BindKickPump) | (1u << BindBassSwell) | (1u << BindHatShimmer);
    p.scene.beatDepth = 0.4;
    p.sceneChanged = false;
    p.effects[FxGrade] = 1.0;
    p.aplCap = 0.35;
    p.aplPeak = 0.55;
    VisualMods &m = p.mods;
    m.sub = 0.5; m.low = 0.7; m.mid = 0.55; m.high = 0.5; m.loud = 0.7; m.energy = 0.75; m.vocal = 0.4;
    m.stemsKnown = true;
    m.stems[0] = 0.7; m.stems[1] = 0.8; m.stems[2] = 0.4; m.stems[3] = 0.6;
    m.waveBeat = std::floor(p.beat) - 32;
    for (int i = 0; i < 128; i++)
    {
        const bool loud = (i / 32) % 2 == 1;
        for (float v : { loud ? 0.9f : 0.3f, 0.4f + 0.2f * float(i % 4 == 0), loud ? 0.6f : 0.35f, loud ? 0.95f : 0.45f })
            m.wave << v;
    }
    const float tune[8] = { 0.2f, 0.45f, 0.6f, 0.45f, 0.8f, 0.7f, 0.35f, 0.55f };
    for (int i = -4; i < 14; i++)
        m.notes << float(std::floor(p.beat) + 0.5 * i) << 0.45f << tune[(i + 8) % 8] << 0.8f;
    for (int i = 0; i < 10; i++)
    {
        LightRay r;
        r.x = 0.05 + 0.1 * i;
        r.y = 0.3;
        r.z = i < 4 ? 0.95 : 0.35;
        if (i < 4) { r.x = 0.2 + 0.2 * i; r.beam = true; r.dx = 0.4 * (i - 1.5); r.dz = -0.7; r.dy = 0.4; }
        r.r = i % 2 ? 1.0 : 0.1; r.g = 0.2; r.b = i % 2 ? 0.4 : 1.0;
        r.level = 0.8;
        m.rays << r;
    }
    return p;
}

static double s_smoothed = 0.0;     //!< how much light the limiter held back, on average

/** Renders some time and returns the last picture. */
static QImage play(VisualRenderer &renderer, const QString &key, const QSize &size, const std::function<VisualPlan(qint64)> &plan, int frames = 150)
{
    VisualStage stage;
    const VisualSettings settings;
    qint64 ms = 10000;
    s_smoothed = 0.0;
    for (int i = 0; i < frames; i++, ms += 33)
    {
        stage.take(plan(ms));
        renderer.render(key, size, stage.frame(ms + 1.0), double(ms), settings);
        if (qEnvironmentVariableIsSet("VISUALS_TRACE") && i % 5 == 0)
            qInfo().noquote() << i << renderer.limits(key).gain << renderer.limits(key).held << renderer.limits(key).apl;
        if (i >= frames / 2)
            s_smoothed += renderer.limits(key).held / (frames - frames / 2);
    }
    return renderer.grab(key, size);
}

void Visuals_Test::everyWorldDraws_data()
{
    QTest::addColumn<int>("family");
    for (int f = 0; f < SceneFamilyCount; f++)
        QTest::newRow(qPrintable(sceneFamilyName(f))) << f;
}

/** A logo with a transparent background. */
static QImage testLogo()
{
    QImage image(400, 200, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Qt::red, 22));
    p.drawEllipse(QRect(24, 24, 152, 152));
    p.drawLine(200, 170, 260, 30);
    p.drawLine(260, 30, 320, 170);
    p.drawLine(320, 170, 380, 30);
    return image;
}

/** Every scene family of the catalog with all its variants. */
void Visuals_Test::everyWorldDraws()
{
    NEED_CONTEXT
    QFETCH(int, family);
    if (family == SceneLogo)
        renderer.setLogo(testLogo());
    QElapsedTimer compile;
    compile.start();
    QVERIFY2(renderer.isUsable(family), "the shader does not compile");
    const qint64 took = compile.elapsed();
    const int variants = VisualCatalog::instance().option(CatScene, family).variants;
    const QSize size(480, 270);
    QImage sheet(size.width() * variants, size.height(), QImage::Format_RGB32);
    QPainter painter(&sheet);
    QList<QImage> pictures;
    double held = 0.0;
    for (int v = 0; v < variants; v++)
    {
        const QImage image = play(renderer, QString("v%1").arg(v), size, [&](qint64 ms) { return busyPlan(ms, family, v); });
        QVERIFY(image.isNull() == false);
        const bool text = family == SceneTypo || family == ScenePoster;
        QVERIFY2(text || brightness(image) > 0.0015, qPrintable(QString("variant %1: %2").arg(v).arg(brightness(image))));
        for (const QImage &other : pictures)
            QVERIFY2(text || image != other, "two variants look the same");
        pictures << image;
        held = qMax(held, s_smoothed);
        painter.drawImage(v * size.width(), 0, image);
    }
    painter.end();
    keep(sheet, QString("world_%1_%2").arg(family, 2, 10, QChar('0')).arg(sceneFamilyName(family)));
    // time on the graphics card at full size
    QElapsedTimer t;
    context.functions()->glFinish();
    t.start();
    play(renderer, "big", QSize(1920, 1080), [&](qint64 ms) { return busyPlan(ms, family, 0); }, 20);
    context.functions()->glFinish();
    const double each = t.nsecsElapsed() / 1e6 / 20.0;
    qInfo().noquote() << sceneFamilyName(family) << "compiled in" << took << "ms, 1080p" << QString::number(each, 'f', 2) << "ms"
                          << QStringLiteral("held back %1").arg(held, 0, 'f', 2);
    if (softwareDriver(context) == false)
        QVERIFY2(each < 9.0, qPrintable(QString::number(each)));
}

/** Pictures in rows of six with their names. */
struct Sheet
{
    explicit Sheet(int count) : image(6 * 320, (count + 5) / 6 * 180, QImage::Format_RGB32) { image.fill(Qt::black); }
    void add(const QImage &picture, const QString &name)
    {
        QPainter p(&image);
        const QPoint at(n % 6 * 320, n / 6 * 180);
        p.drawImage(QRect(at, QSize(318, 178)), picture);
        p.setPen(Qt::white);
        p.drawText(at + QPoint(5, 14), name);
        n++;
    }
    QImage image;
    int n = 0;
};

static double difference(const QImage &a, const QImage &b)
{
    double sum = 0.0;
    for (int y = 0; y < a.height(); y += 3)
        for (int x = 0; x < a.width(); x += 3)
            sum += qAbs(qGray(a.pixel(x, y)) - qGray(b.pixel(x, y))) + qAbs(qRed(a.pixel(x, y)) - qRed(b.pixel(x, y)));
    return sum / (a.width() / 3.0 * (a.height() / 3.0)) / 255.0;
}

/** The logo of the operator and the cover of the song (4.9, 10). */
void Visuals_Test::logoAndCover()
{
    // a file that is a logo, one that is none, and what stays in the workspace
    QTemporaryDir dir;
    const QString path = dir.filePath("logo.png"), text = dir.filePath("text.png");
    QVERIFY(testLogo().save(path));
    QFile broken(text);
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("no picture");
    broken.close();
    QVERIFY(VisualManager::loadLogo(path).isNull() == false);
    QVERIFY(VisualManager::loadLogo(text).isNull());
    QVERIFY(VisualManager::loadLogo(dir.filePath("missing.png")).isNull());

    // the colour of a cover; black and white has none
    QImage cover(200, 200, QImage::Format_RGB32);
    cover.fill(QColor(20, 20, 24));
    {
        QPainter p(&cover);
        p.fillRect(0, 0, 200, 90, QColor(220, 60, 20));
        p.fillRect(0, 150, 60, 50, QColor(20, 60, 220));
    }
    const QColor main = VisualManager::mainColour(cover);
    QVERIFY(main.isValid());
    QVERIFY2(qAbs(main.hsvHue() - 12) < 8, qPrintable(QString::number(main.hsvHue())));
    cover.fill(QColor(128, 128, 128));
    QVERIFY(VisualManager::mainColour(cover).isValid() == false);
    QVERIFY(VisualManager::mainColour(QImage()).isValid() == false);

    NEED_CONTEXT
    const QSize size(480, 270);
    // the picture builds up over the first phrase
    double early = 0.0, late = 0.0;
    renderer.setLogo(testLogo());
    for (int frames : { 12, 420 })
        (frames < 100 ? early : late) = brightness(play(renderer, QString("logo%1").arg(frames), size,
                                                        [&](qint64 ms) { return busyPlan(ms, SceneLogo, 0); }, frames));
    QVERIFY2(late > 1.1 * early, qPrintable(QString("%1 %2").arg(early).arg(late)));
    // a stamp shows the logo instead of a ring
    auto stamp = [&](const QString &key)
    {
        return play(renderer, key, size, [&](qint64 ms)
        {
            VisualPlan p = busyPlan(ms, SceneCubeField, 0);
            VisualAccent a;
            a.hook = HookStamp;
            a.beat = p.beat;
            a.ms = ms;
            p.accents << a;
            return p;
        }, 60);
    };
    const QImage with = stamp("st1");
    renderer.setLogo(QImage());
    const QImage without = stamp("st2");
    QVERIFY(difference(with, without) > 0.005);
    keep(with, "stamp");
    // the cover tints what is dark
    auto tinted = [&](const QString &key, double sat)
    {
        return play(renderer, key, size, [=](qint64 ms)
        {
            VisualPlan p = busyPlan(ms, SceneOrbitals, 1);
            p.scene.treatment = TreatArtwork;
            p.mods.coverHue = 200.0;
            p.mods.coverSat = sat;
            return p;
        }, 60);
    };
    const QImage blue = tinted("co1", 0.9);
    keep(blue, "cover");
    const QColor corner = blue.scaled(8, 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).pixelColor(0, 4);
    QVERIFY2(corner.blue() > corner.red(), qPrintable(corner.name()));
}

/** Every effect of the catalog (7) changes the picture. */
void Visuals_Test::everyEffectShows()
{
    NEED_CONTEXT
    const QSize size(480, 270);
    auto with = [&](int effect, int family)
    {
        return play(renderer, QString("fx%1").arg(effect), size, [=](qint64 ms)
        {
            VisualPlan p = busyPlan(ms, family, 0);
            if (effect >= 0)
                p.effects[effect] = 1.0;
            return p;
        }, 100);
    };
    Sheet sheet(VisualEffectCount + 1);
    const QImage plain = with(-1, SceneSynthwave);
    sheet.add(plain, "none");
    QStringList same;
    for (int e = 0; e < VisualEffectCount; e++)
    {
        const QImage image = with(e, SceneSynthwave);
        const double d = difference(plain, image);
        sheet.add(image, QString("%1 %2").arg(visualEffectName(e)).arg(d, 0, 'f', 3));
        // GRADE, STUTTER and TIME_STRETCH are about time, not about the look of one picture
        if (d < 0.002 && e != FxGrade && e != FxStutter && e != FxTimeStretch)
            same << visualEffectName(e);
    }
    keep(sheet.image, "effects");
    QVERIFY2(same.isEmpty(), qPrintable(same.join(' ')));
}

/** Every way from one world to the next (8), a third of the way and two thirds. */
void Visuals_Test::everyTransitionShows()
{
    NEED_CONTEXT
    const QSize size(480, 270);
    Sheet sheet(2 * VisualTransitionCount);
    QStringList wrong;
    for (int t = 0; t < VisualTransitionCount; t++)
    {
        for (int half = 0; half < 2; half++)
        {
            VisualStage stage;
            const VisualSettings settings;
            const QString key = QString("tr%1").arg(t);
            qint64 ms = 10000;
            const qint64 change = 13000;
            const double length = 8.0;      // beats
            QImage image;
            for (; ms < change + (half ? 2300 : 1150); ms += 40)
            {
                const bool second = ms >= change;
                VisualPlan p = busyPlan(ms, second ? SceneCosmos : SceneVoronoi, second ? 2 : 0);
                if (second && ms < change + 40)
                {
                    p.sceneChanged = true;
                    p.transition = t;
                    p.transitionBeats = length;
                }
                stage.take(p);
                renderer.render(key, size, stage.frame(ms + 1.0), double(ms), settings);
            }
            image = renderer.grab(key, size);
            if (brightness(image) < 0.0005 && t != TransitionBlackDip)
                wrong << visualTransitionName(t);
            sheet.add(image, visualTransitionName(t));
        }
    }
    keep(sheet.image, "transitions");
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(' ')));
}

/** How the frame is arranged (9), the colour treatments (10) and the accents (5). */
void Visuals_Test::everyLayoutShows()
{
    NEED_CONTEXT
    const QSize size(480, 270);
    Sheet sheet(CompositionCount + ColorTreatmentCount + AccentHookCount);
    for (int c = 0; c < CompositionCount; c++)
        sheet.add(play(renderer, QString("co%1").arg(c), size, [=](qint64 ms)
        {
            VisualPlan p = busyPlan(ms, SceneOrbitals, 1);
            p.scene.composition = c;
            return p;
        }, 80), compositionName(c));
    for (int c = 0; c < ColorTreatmentCount; c++)
        sheet.add(play(renderer, QString("ct%1").arg(c), size, [=](qint64 ms)
        {
            VisualPlan p = busyPlan(ms, SceneFluid, 2);
            p.scene.treatment = c;
            return p;
        }, 80), colorTreatmentName(c));
    for (int h = 0; h < AccentHookCount; h++)
    {
        // the moment shortly after the accent
        sheet.add(play(renderer, QString("ho%1").arg(h), size, [=](qint64 ms)
        {
            VisualPlan p = busyPlan(ms, SceneCubeField, 0);
            if (ms > 12000)
            {
                VisualAccent a;
                a.hook = h;
                a.beat = p.beat + 0.05;
                a.strength = 1.0;
                a.ms = ms + 20;
                p.accents << a;
            }
            return p;
        }, 70), accentHookName(h));
    }
    keep(sheet.image, "layouts");
}

/** One world on three screens in all ways of the catalog (12). */
void Visuals_Test::worldsSpreadOverScreens()
{
    NEED_CONTEXT
    const QSize size(320, 180);
    QList<SpreadScreen> room;
    for (int i = 0; i < 3; i++)
    {
        SpreadScreen s;
        s.id = i + 1;
        s.role = i == 1 ? ScreenSurface::Main : ScreenSurface::Extension;
        s.placed = true;
        s.x = -4.0 + 4.0 * i;
        s.z = 3.0;
        s.width = 3.6;
        s.height = 3.6 * 9 / 16;
        room << s;
    }
    QImage sheet(3 * 322, DistributionCount * 182, QImage::Format_RGB32);
    sheet.fill(Qt::darkGray);
    QPainter painter(&sheet);
    painter.setPen(Qt::white);
    const VisualSettings settings;
    for (int d = 0; d < DistributionCount; d++)
    {
        QList<QImage> images;
        for (int i = 0; i < 3; i++)
        {
            VisualStage stage;
            const QString key = QString("sp%1/%2").arg(d).arg(i);
            for (qint64 ms = 10000; ms < 13400; ms += 40)
            {
                VisualPlan p = busyPlan(ms, SceneCityFly, 0);
                p.distribution = d;
                stage.take(p);
                const RenderView view = spreadView(d, room, i, p.beat, 0.5, false, 0.5);
                renderer.render(key, size, stage.frame(ms - view.delayMs), double(ms), settings, view);
            }
            images << renderer.grab(key, size);
            painter.drawImage(i * 322, d * 182, images.last());
        }
        painter.drawText(QPoint(6, d * 182 + 14), distributionName(d));
        switch (d)
        {
        case DistClone: QVERIFY(difference(images.at(0), images.at(2)) < 0.01); break;
        case DistMirror:
        {
            const double same = difference(images.at(0), images.at(2).transformed(QTransform::fromScale(-1.0, 1.0))), other = difference(images.at(0), images.at(2));
            QVERIFY2(same < 0.2 * other, qPrintable(QString("%1 %2").arg(same).arg(other)));
            break;
        }
        case DistHero: QVERIFY(brightness(images.at(1)) > 1.5 * brightness(images.at(0))); break;
    
        default: break;
        }
    }
    painter.end();
    keep(sheet, "spread");
    // the wave of a hit starts at the DJ: on the left screen it comes from the right
    QVERIFY(spreadView(DistSpatial, room, 0, 0, 0.5, false, 0.5).djShift > 0.5);
    QVERIFY(spreadView(DistSpatial, room, 2, 0, 0.5, false, 0.5).djShift < -0.5);
    QCOMPARE(spreadView(DistDistanceDelay, room, 1, 0, 0.5, false, 0.5).delayMs, 0.0);
    QVERIFY(spreadView(DistDistanceDelay, room, 0, 0, 0.5, false, 0.5).delayMs > 50.0);
    // every screen gets its turn, and a ceiling never shows the subject
    QSet<int> turns;
    for (int beat = 0; beat < 8; beat++)
        for (int i = 0; i < 3; i++)
            if (spreadView(DistChase, room, i, beat, 0.5, false, 0.5).level == 1.0)
                turns << i;
    QCOMPARE(turns.size(), 3);
    room[2].role = ScreenSurface::Ambient;
    for (int d = 0; d < DistributionCount; d++)
        QCOMPARE(spreadView(d, room, 2, 0, 0.5, false, 0.5).layer, int(RenderView::Ambient));
}

void Visuals_Test::picturesKeepTheirLimits_data()
{
    QTest::addColumn<int>("output");
    QTest::addColumn<int>("band");
    QTest::addColumn<QString>("palette");
    QTest::newRow("idle") << int(OutIdle) << 0 << "UV_NIGHT";
    QTest::newRow("punt") << int(OutPunt) << 0 << "SUNSET";
    QTest::newRow("calm") << int(OutShow) << 1 << "DEEP_OCEAN";
    QTest::newRow("groove") << int(OutShow) << 3 << "ACID";
    QTest::newRow("peak") << int(OutShow) << 5 << "PURE_WHITE";
}

void Visuals_Test::picturesKeepTheirLimits()
{
    NEED_CONTEXT
    QFETCH(int, output);
    QFETCH(int, band);
    QFETCH(QString, palette);
    const VisualSettings settings;
    VisualStage stage;
    double most = 0.0;
    QImage last;
    for (int ms = 0; ms < 4000; ms += 33)
    {
        VisualPlan p = planAt(ms, output);
        p.palette = paletteById(palette);
        p.energyBand = band;
        p.aplCap = settings.aplCaps[band];
        p.aplPeak = settings.aplPeakCaps[band];
        p.scene.beatDepth = 0.5;
        p.scene.density = 0.2 * band;
        stage.take(p);
        QVERIFY(renderer.render("a", QSize(640, 360), stage.frame(ms), ms, settings));
        last = renderer.grab("a", QSize(160, 90));
        const double b = brightness(last);
        most = qMax(most, b);
        QVERIFY2(b <= p.aplCap * 1.05 + 0.002, qPrintable(QString("%1 ms: %2").arg(ms).arg(b)));
    }
    QVERIFY2(most > 0.0005, "nothing to see");
    keep(renderer.grab("a", QSize(640, 360)), QString("picture-") + QTest::currentDataTag());
    renderer.shutdown();
}

void Visuals_Test::blackIsBlack()
{
    NEED_CONTEXT
    const VisualSettings settings;
    VisualStage stage;
    stage.take(planAt(0, OutShow));
    for (int ms = 0; ms < 1000; ms += 16)
        renderer.render("a", QSize(320, 180), stage.frame(ms), ms, settings);
    QVERIFY(brightness(renderer.grab("a", QSize(64, 36))) > 0.001);
    // the gap before a drop: in one picture, without a rest of the old one
    stage.take(planAt(1000, OutBlack));
    renderer.render("a", QSize(320, 180), stage.frame(1000), 1000, settings);
    const QImage image = renderer.grab("a", QSize(64, 36));
    for (int y = 0; y < image.height(); y++)
        for (int x = 0; x < image.width(); x++)
            QCOMPARE(image.pixel(x, y) & 0xffffff, 0u);
    renderer.shutdown();
}

/** The same hit twice: with a flash of the lamps it jumps, without it swells. */
void Visuals_Test::hitsNeedTheLights()
{
    NEED_CONTEXT
    const VisualSettings settings;
    double after[2] = { 0, 0 };
    for (bool lights : { false, true })
    {
        const QString key = lights ? "with" : "without";
        VisualStage stage;
        stage.take(planAt(0, OutBlack));
        for (int ms = 0; ms < 200; ms += 16)
            renderer.render(key, QSize(320, 180), stage.frame(ms), ms, settings);
        VisualPlan p = planAt(200, OutShow);
        p.palette = paletteById("PURE_WHITE");
        VisualAccent a;
        a.hook = HookHit;
        a.ms = 210;
        a.flash = lights;
        a.opens = true;
        p.accents << a;
        stage.take(p);
        for (int ms = 200; ms <= 250; ms += 16)
            renderer.render(key, QSize(320, 180), stage.frame(ms), ms, settings);
        after[lights] = brightness(renderer.grab(key, QSize(64, 36)));
        keep(renderer.grab(key, QSize(320, 180)), "hit-" + key);
    }
    QVERIFY2(after[1] > 0.2, qPrintable(QString::number(after[1])));
    QVERIFY2(after[0] < 0.11 && after[0] > 0.0, qPrintable(QString::number(after[0])));
    renderer.shutdown();
}

void Visuals_Test::sizeChangesUnnoticed()
{
    NEED_CONTEXT
    const VisualSettings settings;
    VisualStage stage;
    double before = 0.0;
    for (int i = 0; i < 120; i++)
    {
        const int ms = i * 16;
        VisualPlan p = planAt(ms, OutShow);
        p.running = false;
        stage.take(p);
        const QSize size = i < 60 ? QSize(1280, 720) : (i < 90 ? QSize(960, 540) : QSize(1280, 720));
        QVERIFY(renderer.render("a", size, stage.frame(ms), ms, settings));
        const double now = brightness(renderer.grab("a", QSize(160, 90)));
        if (i > 55)
            QVERIFY2(qAbs(now - before) < 0.1 * before + 0.002, qPrintable(QString("%1: %2 -> %3").arg(i).arg(before).arg(now)));
        before = now;
    }
    renderer.shutdown();
}

void Visuals_Test::keystoneAndMask()
{
    NEED_CONTEXT
    const VisualSettings settings;
    VisualStage stage;
    for (int ms = 0; ms < 2000; ms += 33)
    {
        VisualPlan p = planAt(ms, OutShow);
        p.palette = paletteById("PURE_WHITE");
        stage.take(p);
        renderer.render("a", QSize(320, 180), stage.frame(ms), ms, settings);
    }
    // a window of 400 x 200, the surface has its right half
    QOpenGLFramebufferObject window(400, 200);
    renderer.setTarget(window.handle());
    auto light = [&](const QPolygonF &corners, const QList<QPolygonF> &faces, const QPoint &at, double limit = 1.0)
    {
        renderer.clearWindow(QSize(400, 200));
        renderer.present("a", QSize(400, 200), QRect(200, 0, 200, 200), corners, faces, limit);
        const QImage image = window.toImage();
        // a small area: the picture itself has dark places
        return brightness(image.copy(QRect(at - QPoint(8, 8), QSize(16, 16))));
    };
    const QPoint left(100, 100), middle(300, 100), upperLeft(230, 25), lowerRight(370, 175);
    QCOMPARE(light(QPolygonF(), {}, left), 0.0);
    const double full = light(QPolygonF(), {}, middle);
    QVERIFY(full > 0.01);
    QVERIFY(light(QPolygonF(), {}, lowerRight) > 0.0);
    // keystone: the picture is only in the middle of its area
    const QPolygonF small({ QPointF(0.3, 0.3), QPointF(0.7, 0.3), QPointF(0.7, 0.7), QPointF(0.3, 0.7) });
    QCOMPARE(light(small, {}, upperLeft), 0.0);
    QVERIFY(light(small, {}, middle) > 0.01);
    // only one face of an object lights up
    const QList<QPolygonF> face{ QPolygonF({ QPointF(0, 0), QPointF(1, 0), QPointF(0, 1) }) };
    QVERIFY(light(QPolygonF(), face, upperLeft) > 0.0);
    QCOMPARE(light(QPolygonF(), face, lowerRight), 0.0);
    // a panel at half of its light
    const double half = light(QPolygonF(), {}, middle, 0.5);
    QVERIFY2(half > 0.4 * full && half < 0.6 * full, qPrintable(QString("%1 %2").arg(full).arg(half)));
    renderer.setTarget(0);
    renderer.shutdown();
}

/** V22 in numbers: one 4K and two 1080p pictures for every frame. */
void Visuals_Test::bigPicturesAreFast()
{
    NEED_CONTEXT
    const VisualSettings settings;
    VisualStage stage;
    double sum = 0.0, worst = 0.0;
    for (int i = 0; i < 90; i++)
    {
        const int ms = i * 16;
        stage.take(planAt(ms, OutShow));
        const StageFrame frame = stage.frame(ms);
        QElapsedTimer timer;
        timer.start();
        renderer.render("4k", QSize(3840, 2160), frame, ms, settings);
        renderer.render("a", QSize(1920, 1080), frame, ms, settings);
        renderer.render("b", QSize(1920, 1080), frame, ms, settings);
        context.functions()->glFinish();
        const double took = timer.nsecsElapsed() / 1e6;
        if (i >= 30)
        {
            sum += took;
            worst = qMax(worst, took);
        }
    }
    qInfo() << "4K + 2 x 1080p:" << sum / 60.0 << "ms per frame, worst" << worst << "ms";
    renderer.shutdown();
}

/*****************************************************************************
 * Windows and thread
 *****************************************************************************/

/** The way back to QLC+ when the visuals cover the only display. */
void Visuals_Test::doubleClickCloses()
{
    if (Preview3DOpenGLRenderer::isSupported() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");
    if (qEnvironmentVariableIsSet("VISUALS_WINDOWS") == false)
        QSKIP("set VISUALS_WINDOWS to fill the display for a moment");
    Doc doc(this);
    VisualManager manager(&doc);
    ScreenSurface s;
    s.display = DisplayIdentity::connected().value(0);
    manager.scene()->add(s);
    manager.scene()->setEnabled(true);
    doc.setMode(Doc::Operate);
    auto window = []() -> VisualWindow *
    {
        for (QWindow *w : QGuiApplication::allWindows())
            if (qobject_cast<VisualWindow *>(w) != NULL)
                return qobject_cast<VisualWindow *>(w);
        return NULL;
    };
    QTRY_VERIFY_WITH_TIMEOUT(window() != NULL && window()->ready(), 3000);
    QTest::mouseDClick(window(), Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
    QTRY_VERIFY_WITH_TIMEOUT(window() == NULL, 3000);
    QCOMPARE(manager.scene()->isEnabled(), false);
    doc.setMode(Doc::Design);
}

/** The window of the operator needs neither a display nor open screens. */
void Visuals_Test::previewWindow()
{
    RenderSurface shape;
    shape.previewAspect = 2.0;
    QCOMPARE(shape.area(QSize(400, 400)), QRect(0, 100, 400, 200));
    QCOMPARE(shape.area(QSize(800, 200)), QRect(200, 0, 400, 200));
    if (Preview3DOpenGLRenderer::isSupported() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");
    if (qEnvironmentVariableIsSet("VISUALS_WINDOWS") == false)
        QSKIP("set VISUALS_WINDOWS to open a small window");
    Doc doc(this);
    QWidget main;
    main.setWindowTitle("QLC+ test");
    main.setGeometry(60, 60, 200, 100);
    main.show();
    VisualManager *manager = new VisualManager(&doc, &main);
    ScreenSurface s;
    s.name = "Wand";
    s.width = 4.0;
    s.height = 2.0;
    const int id = manager->scene()->add(s), other = manager->scene()->add(s);
    auto windows = []()
    {
        QList<VisualWindow *> list;
        for (QWindow *w : QGuiApplication::allWindows())
            if (qobject_cast<VisualWindow *>(w) != NULL && w->isVisible())
                list << static_cast<VisualWindow *>(w);
        return list;
    };
    manager->setPopOut(id, true);
    QCOMPARE(windows().size(), 1);
    VisualWindow *window = windows().first();
    QVERIFY(window->transientParent() == main.windowHandle());      // closes with QLC+
    QVERIFY(window->title().startsWith("Wand"));
    QTRY_VERIFY_WITH_TIMEOUT(window->ready() && manager->stats().fps > 0.0, 4000);
    doc.setMode(Doc::Operate);
    QCOMPARE(windows().size(), 1);          // nothing is filled: no display was chosen
    QCOMPARE(manager->scene()->isEnabled(), false);
    QCOMPARE(manager->screensOnline(), 0);
    QTest::qWait(1500);                     // no show: the idle card fades in
    const QImage picture = window->screen()->grabWindow(0, window->x(), window->y(), window->width(), window->height()).toImage();
    QVERIFY2(brightness(picture) > 0.0005, qPrintable(QString::number(brightness(picture))));
    keep(picture, "previewWindow");
    manager->setPopOut(other, true);
    QCOMPARE(windows().size(), 2);
    // the X of the window
    window->close();
    QTRY_VERIFY_WITH_TIMEOUT(manager->hasPopOut(id) == false, 1000);
    QCOMPARE(windows().size(), 1);
    QTest::qWait(200);
    manager->scene()->remove(other);
    QVERIFY(manager->hasPopOut(other) == false && windows().isEmpty());
    // open while the program ends
    manager->setPopOut(id, true);
    QTest::qWait(200);
    delete manager;
    QVERIFY(windows().isEmpty());
    doc.setMode(Doc::Design);
}

void Visuals_Test::windowsKeepTheirPace()
{
    if (Preview3DOpenGLRenderer::isSupported() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");
    if (qEnvironmentVariableIsSet("VISUALS_WINDOWS") == false)
        QSKIP("set VISUALS_WINDOWS to open three small windows for some seconds");
    // three outputs as in V22, but all on one display
    QList<VisualWindow *> windows;
    for (int i = 0; i < 3; i++)
    {
        windows << new VisualWindow(DisplayIdentity());
        windows.last()->openAt(QRect(40 + 340 * i, 40, 320, 180));
    }
    VisualThread thread;
    QString error;
    QVERIFY2(thread.begin(&error), qPrintable(error));
    RenderConfig config;
    config.serial = 1;
    for (int i = 0; i < 3; i++)
    {
        RenderSurface s;
        s.id = i;
        s.window = windows.at(i);
        s.latencyMs = 20 * i;       // three different pictures
        config.surfaces << s;
    }
    // and the operator watches one of them
    VisualWindow preview{DisplayIdentity()};
    preview.openPreview(QSize(480, 270), NULL);
    RenderSurface watched;
    watched.id = -1;
    watched.window = &preview;
    watched.previewAspect = 16.0 / 9.0;
    config.surfaces << watched;
    // the 3D preview with the largest pictures for its displays at the same time
    config.preview = QSize(1920, 1080);
    thread.configure(config);
    QSignalSpy stats(&thread, SIGNAL(statsChanged(RenderStats)));
    double worstTick = 0.0;
    QElapsedTimer clock, tick;
    clock.start();
    while (clock.elapsed() < 4200)
    {
        tick.restart();
        thread.post(planAt(clock.elapsed(), OutShow), clock.elapsed());
        worstTick = qMax(worstTick, tick.nsecsElapsed() / 1e6);     // what the lights would wait
        QTest::qWait(33);
    }
    QVERIFY(stats.count() >= 3);
    const RenderStats last = stats.last().first().value<RenderStats>();
    qInfo() << "fps" << last.fps << "of" << last.target << "windows" << last.windowFps << "work" << last.frameMs << "ms, late" << last.late
            << "worst post" << worstTick << "ms";
    QCOMPARE(last.windowFps.size(), 4);
    for (double fps : last.windowFps)
        QVERIFY2(fps > 0.95 * last.target, qPrintable(QString::number(fps)));
    QVERIFY2(worstTick < 2.0, qPrintable(QString::number(worstTick)));

    // a window goes away only after the thread has let go of it
    QSignalSpy configured(&thread, SIGNAL(configured(quint32)));
    config.serial = 2;
    config.surfaces.removeLast();       // the preview
    config.surfaces.removeLast();
    thread.configure(config);
    QTRY_COMPARE(configured.count(), 1);
    delete windows.takeLast();
    QTest::qWait(300);
    QVERIFY(thread.silentMs() < 200.0);

    // a hanging driver: the manager would cover the displays now
    thread.stall(600);
    QTRY_VERIFY_WITH_TIMEOUT(thread.silentMs() > 250.0, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(thread.silentMs() < 100.0, 2000);
    QVERIFY(thread.end());
    qDeleteAll(windows);
}

/** Everybody who looks at the picture gets it as large as wanted, the largest wish counts. */
void Visuals_Test::previewsHaveTheWantedSize()
{
    if (Preview3DOpenGLRenderer::isSupported() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");
    Doc doc(this);
    VisualManager manager(&doc);
    QSignalSpy pictures(&manager, SIGNAL(previewChanged(QImage)));
    QObject small, large;
    auto size = [&]() { return pictures.isEmpty() ? QSize() : pictures.last().first().value<QImage>().size(); };
    manager.setPreviewWanted(&small, true);
    QTRY_COMPARE_WITH_TIMEOUT(size(), QSize(480, 270), 15000);     // the first time the driver compiles all worlds
    manager.setPreviewWanted(&large, true, QSize(1920, 1080));
    QTRY_COMPARE_WITH_TIMEOUT(size(), QSize(1920, 1080), 3000);
    manager.setPreviewWanted(&large, true, QSize(960, 540));
    QTRY_COMPARE_WITH_TIMEOUT(size(), QSize(960, 540), 3000);
    manager.setPreviewWanted(&large, false);
    QTRY_COMPARE_WITH_TIMEOUT(size(), QSize(480, 270), 3000);
    manager.setPreviewWanted(&small, false);
}

/** The choice in the 3D preview counts at once and is kept. */
void Visuals_Test::previewPageKeepsTheResolution()
{
    QTemporaryDir dir;          // leaves the settings of the user alone
    QCoreApplication::setOrganizationName("qlcplus-test");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    Doc doc(this);
    VisualManager manager(&doc);
    ScreenSurface screen;
    screen.placed = true;
    screen.pos = QVector3D(0, 0, 2);
    screen.yaw = 180.0;         // towards the camera
    manager.scene()->add(screen);
    QSignalSpy pictures(&manager, SIGNAL(previewChanged(QImage)));
    if (QGuiApplication::platformName() == QLatin1String("minimal"))
        QSKIP("this platform has no real fonts: the tool bar gets too wide");
    Preview3D page(NULL, &doc);
    page.setAttribute(Qt::WA_DontShowOnScreen);
    page.resize(1500, 800);
    page.show();
    manager.scene()->setEnabled(true);
    QComboBox *combo = page.findChild<QComboBox *>("preview3dScreenSizeCombo");
    QVERIFY(combo != NULL);
    QVERIFY(combo->isVisible());
    QCOMPARE(combo->currentData().toInt(), Preview3DRenderSettings().screenHeight);
    const int full = combo->findData(1080);
    QVERIFY(full >= 0);
    combo->setCurrentIndex(full);
    QCOMPARE(Preview3DRenderBackendFactory::loadSettings().screenHeight, 1080);
    if (Preview3DOpenGLRenderer::isSupported())
    {
        QTRY_VERIFY_WITH_TIMEOUT(pictures.isEmpty() == false && pictures.last().first().value<QImage>().height() == 1080, 15000);
        QTest::qWait(300);
        keep(page.grab().toImage(), "preview3d");
    }
    manager.scene()->setEnabled(false);
}

/** Nobody sends plans any more: dark, then the emergency picture. */
void Visuals_Test::stalledShowGetsDark()
{
    if (Preview3DOpenGLRenderer::isSupported() == false)
        QSKIP("OpenGL 3.3 core is not available on this host");
    VisualThread thread;
    QString error;
    QVERIFY2(thread.begin(&error), qPrintable(error));
    RenderConfig config;
    config.preview = QSize(160, 90);
    config.previewFps = 30.0;
    thread.configure(config);
    QElapsedTimer clock;
    clock.start();
    // signals across libraries need the old way with MinGW
    QList<QPair<qint64, double> > seen;
    QSignalSpy pictures(&thread, SIGNAL(preview(QImage)));
    auto wait = [&](int ms)
    {
        for (QElapsedTimer t = QElapsedTimer(); t.isValid() == false || t.elapsed() < ms;)
        {
            if (t.isValid() == false)
                t.start();
            QTest::qWait(10);
            while (pictures.isEmpty() == false)
                seen << qMakePair(clock.elapsed(), brightness(pictures.takeFirst().first().value<QImage>()));
        }
    };
    // the first time a computer sees the worlds, the driver has to compile them all
    while (clock.elapsed() < 1500 || (seen.isEmpty() && clock.elapsed() < 15000))
    {
        VisualPlan p = planAt(clock.elapsed(), OutShow);
        p.scene.family = SceneFluid;
        p.scene.density = 0.7;
        thread.post(p, clock.elapsed());
        wait(33);
    }
    const qint64 stopped = clock.elapsed();
    QVERIFY(seen.isEmpty() == false);
    const double show = seen.last().second;
    QVERIFY(show > 0.01);
    wait(3000);
    double darkest = 1.0, end = seen.last().second;
    for (const QPair<qint64, double> &s : seen)
    {
        if (s.first > stopped + 1450)
            darkest = qMin(darkest, s.second);
        if (s.first > stopped + 1600)
            QVERIFY2(s.second < 0.03, qPrintable(QString("%1 %2").arg(s.first - stopped).arg(s.second)));
    }
    QVERIFY2(darkest < 0.003, qPrintable(QString::number(darkest)));
    QVERIFY2(end > 0.0003, qPrintable(QString::number(end)));     // not just black: somebody has to see that it lives
    QVERIFY(thread.end());
}

QTEST_MAIN(Visuals_Test)
