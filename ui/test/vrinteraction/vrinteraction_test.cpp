/*
  Q Light Controller Plus
  vrinteraction_test.cpp
*/

#include <QtTest>
#include <QColor>
#include <QImage>
#include <QtMath>

#include "vrinteraction_test.h"
#include "ui/vrpanel.h"
#include "ui/vrhostui.h"
#include "ui/vroverlay.h"
#include "ui/vrsmooth.h"
#include "interaction/vrorigin.h"
#include "interaction/vrinteraction.h"
#include "commands/editcontroller.h"
#include "host/hostscene.h"
#include "protocol/snapshotcodec.h"
#include "scene/trussgeometry.h"
#include "scene/molleton.h"

using namespace preview3d;
using namespace preview3d::vr;

namespace
{

void uvOfWidget(const VrPanel &panel, const QString &id, double &u, double &v,
                double fracX = 0.5, double fracY = 0.5)
{
    const QRectF r = panel.widgetRect(id);
    u = (r.left() + r.width() * fracX) / panel.width();
    v = (r.top() + r.height() * fracY) / panel.height();
}

Preview3DScene baseScene()
{
    Preview3DScene scene;
    scene.revision = 7;
    scene.room = RoomBounds{ -5, 5, -5, 5, -0.5, 4.0, 4.0, 3.0 };
    TrussPiece t;
    t.id = 1;
    t.type = TrussType::Box;
    t.profile = TrussType::Box;
    t.length = 2.0;
    t.width = 0.3;
    t.height = 0.3;
    t.bayLength = 0.5;
    t.pos = QVector3D(1.0f, 0.5f, 3.0f);
    scene.trusses << t;
    TrussPiece t2 = t;
    t2.id = 2;
    t2.pos = QVector3D(4.0f, 0.5f, 3.0f);
    scene.trusses << t2;
    return scene;
}


Preview3DScene stageScene()
{
    Preview3DScene scene;
    scene.revision = 3;
    scene.room = RoomBounds{ -1, 5, -1, 5, -0.5, 4.0, 4.0, 3.0 };
    auto addTruss = [&](const QVector3D &pos, double length, double yaw) {
        TrussPiece t;
        t.id = scene.trusses.size() + 1;
        t.type = TrussType::Box;
        t.profile = TrussType::Box;
        t.length = length;
        t.width = 0.3;
        t.height = 0.3;
        t.pos = pos;
        t.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
        scene.trusses << t;
    };
    addTruss(QVector3D(2.0f, 0.0f, 2.6f), 4.0, 0.0);
    addTruss(QVector3D(2.0f, 4.0f, 2.6f), 4.0, 0.0);
    addTruss(QVector3D(0.0f, 2.0f, 2.6f), 4.0, 90.0);
    addTruss(QVector3D(4.0f, 2.0f, 2.6f), 4.0, 90.0);
    return scene;
}

TrussPiece findTruss(const Preview3DScene &scene, int id)
{
    for (const TrussPiece &t : scene.trusses)
        if (t.id == id)
            return t;
    return TrussPiece();
}

} // namespace

void VrInteraction_Test::panelInputAndRendering()
{
    VrPanel panel(QStringLiteral("QLC+ Test Panel"), 640);
    panel.addLabel(QStringLiteral("A long translated label: Bewegen Sie den Scheinwerfer vorsichtig"));
    panel.addButton("run", QStringLiteral("Run"));
    panel.addToggle("toggle", QStringLiteral("Enable feature"), false);
    panel.addSlider("slider", QStringLiteral("Level"), 0.0, 0.0, 100.0, 10.0);
    panel.addStepper("step", QStringLiteral("Count"), 2.0, 0.0, 10.0, 1.0);
    panel.addList("list", QStringLiteral("Choice"), { "One", "Two", "Three" }, 0);
    panel.addSelector("select", QStringLiteral("Snap"), { "One", "Two", "Three" }, 0);
    panel.addSwatch("color", QStringLiteral("Swatch"), QColor(200, 40, 30));
    panel.addToggle("disabled", QStringLiteral("Disabled"), false, false,
                    QStringLiteral("Editing is disabled in Operate mode"));
    QVERIFY(panel.width() == 640);
    QVERIFY(panel.height() > 400);
    const QImage image = panel.render(1.0);
    QVERIFY(!image.isNull());
    QCOMPARE(image.size(), panel.size());

    double u = 0, v = 0;
    // Toggle by recorded pointer input.
    uvOfWidget(panel, "toggle", u, v);
    panel.pointerMove(u, v);
    QCOMPARE(panel.hoveredId(), QString("toggle"));
    QVERIFY(panel.pointerPress(u, v));
    VrUiEvent event;
    QVERIFY(panel.pointerRelease(u, v, event));
    QVERIFY(event.changed);
    QCOMPARE(event.widgetId, QString("toggle"));
    QCOMPARE(event.boolValue, true);
    QVERIFY(panel.widget("toggle")->boolValue);

    // Slider at 50%.
    uvOfWidget(panel, "slider", u, v, 0.5, 0.75);
    QVERIFY(panel.pointerPress(u, v));
    panel.pointerMove(u, v);
    QVERIFY(panel.pointerRelease(u, v, event));
    QCOMPARE(event.widgetId, QString("slider"));
    QVERIFY(qAbs(event.value - 50.0) <= 10.0);

    // Stepper plus sign.
    uvOfWidget(panel, "step", u, v, 0.93, 0.5);
    QVERIFY(panel.pointerPress(u, v));
    QVERIFY(panel.pointerRelease(u, v, event));
    QCOMPARE(event.widgetId, QString("step"));
    QCOMPARE(panel.widget("step")->value, 3.0);

    // List row selection.
    const QRectF listRect = panel.widgetRect("list");
    u = (listRect.left() + listRect.width() * 0.5) / panel.width();
    v = (listRect.top() + 26 + 28 * 2 + 14) / panel.height();
    QVERIFY(panel.pointerPress(u, v));
    QVERIFY(panel.pointerRelease(u, v, event));
    QCOMPARE(event.widgetId, QString("list"));
    QCOMPARE(panel.widget("list")->selected, 2);

    // Selector right arrow advances selection on press/release.
    uvOfWidget(panel, "select", u, v, 0.95, 0.5);
    QVERIFY(panel.pointerPress(u, v));
    QVERIFY(panel.pointerRelease(u, v, event));
    QCOMPARE(event.widgetId, QString("select"));
    QCOMPARE(event.selected, 1);
    QCOMPARE(panel.widget("select")->selected, 1);

    // Disabled widget does not consume input or change.
    uvOfWidget(panel, "disabled", u, v);
    QVERIFY(!panel.pointerPress(u, v));
    QVERIFY(!panel.widget("disabled")->boolValue);

    // Button activate helper and scaled rendering.
    QVERIFY(panel.activate("run", event));
    QVERIFY(event.changed);
    const QImage scaled = panel.render(1.5);
    QVERIFY(scaled.width() > image.width());
}

void VrInteraction_Test::panelRayIntersection()
{
    VrPanelTransform transform;
    transform.center = QVector3D(0, 0, 1.5f);
    transform.rotation = QQuaternion();
    transform.widthMeters = 0.6;
    transform.heightMeters = 0.4;
    double u = 0, v = 0, dist = 0;
    // Identity rotation: local x right (QLC +X), local y up (+Y?) but center
    // forward along +Y; use ray along -Y from center + Y.
    QVERIFY(intersectVrPanel(transform, QVector3D(0, 0, 4.0f), QVector3D(0, 0, -1),
                             u, v, dist));
    QVERIFY(qAbs(u - 0.5) < 0.01 && qAbs(v - 0.5) < 0.01);
    QVERIFY(qAbs(dist - 2.5) < 0.01);
    // Hit corner region (local x right, local y up).
    QVERIFY(intersectVrPanel(transform, QVector3D(0.2f, 0.15f, 4.0f), QVector3D(0, 0, -1),
                             u, v, dist));
    QVERIFY(u > 0.5 && v < 0.5);
    // Miss and backwards ray.
    QVERIFY(!intersectVrPanel(transform, QVector3D(0.8f, 0, 4.0f), QVector3D(0, 0, -1),
                              u, v, dist));
    QVERIFY(!intersectVrPanel(transform, QVector3D(0, 0, 0), QVector3D(0, 0, -1),
                              u, v, dist));
}

void VrInteraction_Test::hostUiCommandsAndDisabledStates()
{
    VrSettings settings;
    settings.gridSnap = 0.25;
    settings.angleSnap = 15;
    const Preview3DScene scene = baseScene();
    VrHostUi ui;
    ui.update(settings, false, false, 0.2, VrSelection(), scene,
              { 42 }, { QStringLiteral("Moving Head 1 - a very long fixture name that needs elision") },
              { true },
              false, QStringLiteral("This OpenXR runtime (SteamVR) does not offer passthrough"));
    const VrPanel &wrist = ui.wristPanel();
    QVERIFY(wrist.widget("live_preview") != nullptr);
    QVERIFY(wrist.widget("live_preview")->enabled);
    QVERIFY(wrist.widget("show_beams") != nullptr);
    QVERIFY(wrist.widget("show_beams")->enabled);
    QCOMPARE(wrist.widget("show_beams")->boolValue, true);
    VrUiEvent beamsEvent;
    VrUiCommand beamsCmd;
    beamsEvent.widgetId = "show_beams";
    beamsEvent.boolValue = false;
    QVERIFY(ui.processEvent(beamsEvent, beamsCmd));
    QCOMPARE(beamsCmd.type, VrUiCommandType::BeamsToggled);
    QCOMPARE(beamsCmd.boolValue, false);
    QVERIFY(ui.radialPanel().widget("undo")->enabled);
    QVERIFY(!wrist.widget("passthrough")->enabled);
    QVERIFY(!wrist.widget("passthrough")->disabledReason.isEmpty());
    QVERIFY(wrist.render().size().isValid());
    QVERIFY(wrist.widgetRect("ambient").left() > wrist.widgetRect("live_preview").left());
    QVERIFY(qAbs(wrist.widgetRect("ambient").top() -
                 wrist.widgetRect("live_preview").top()) < 2.0);
    QVERIFY(ui.radialPanel().widget("fixture_list") != nullptr);
    QCOMPARE(ui.radialPanel().widget("fixture_list")->items.size(), 1);
    QCOMPARE(ui.fixtureIdAt(0), quint32(42));
    QVERIFY(ui.fixtureIsPlaced(0));
    const VrPanel &bar = ui.bottomBar();
    QVERIFY(bar.isHorizontal());
    QVERIFY(bar.widget("tool_select") != nullptr);
    QVERIFY(bar.widget("tool_truss")->enabled);
    // Fixtures that are already placed in the scene still keep the tool
    // available (selecting them is handled by the host).
    QVERIFY(bar.widget("tool_fixture")->enabled);
    QVERIFY(bar.widget("toggle_settings") != nullptr);
    QCOMPARE(bar.widget("toggle_settings")->icon, VrIconType::Cog);
    QVERIFY(ui.radialPanel().widget("toggle_settings") != nullptr);
    QVERIFY(ui.radialPanel().widget("toggle_settings")->enabled);
    QVERIFY(!bar.render().isNull());
    VrUiEvent barEvent;
    VrUiCommand barCmd;
    barEvent.widgetId = "toggle_settings";
    QVERIFY(ui.processEvent(barEvent, barCmd));
    QCOMPARE(barCmd.type, VrUiCommandType::SettingsToggled);

    ui.update(settings, true, false, 0.2, VrSelection(), scene,
              { 42 }, { QStringLiteral("Fixture") }, { true }, true, QString("alpha blend"),
              VrTool::Select, true);
    QVERIFY(!ui.radialPanel().widget("undo")->enabled);
    QVERIFY(!ui.radialPanel().widget("redo")->enabled);
    QVERIFY(!ui.bottomBar().widget("tool_truss")->enabled);
    QVERIFY(!ui.bottomBar().widget("tool_link")->enabled);
    QVERIFY(ui.bottomBar().widget("toggle_settings")->boolValue);
    QVERIFY(ui.wristPanel().widget("live_preview")->enabled);
    QVERIFY(ui.modeBadge().contains("OPERATE"));
    QVERIFY(ui.wristPanel().widget("passthrough")->enabled);

    VrUiEvent ev;
    VrUiCommand cmd;
    ev.widgetId = "live_preview"; ev.boolValue = true; ev.type = VrWidgetType::Toggle;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::LivePreviewToggled);
    ev.widgetId = "ambient"; ev.value = 55.0;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::AmbientChanged);
    QCOMPARE(cmd.value, 55.0);
    ev.widgetId = "tool_truss"; ev.boolValue = true;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::ToolSelected);
    QCOMPARE(cmd.intValue, int(VrTool::CreateTruss));

    ui.setTrussParam("type", int(TrussType::Ladder), 0);
    QCOMPARE(ui.currentTrussPrototype().type, TrussType::Ladder);
    ui.setTrussParam("length", 0, 3.5);
    QCOMPARE(ui.currentTrussPrototype().length, 3.5);

    // Property panel for a selected truss has full parity fields.
    // Default passthrough slider is 0; available editor enables it.
    VrSettings defaults;
    Preview3DScene envScene = scene;
    envScene.environment.mode = EnvironmentMode::Imported;
    envScene.environment.name = "room.glb";
    envScene.environment.offset = QVector3D(0.5f, -0.25f, 0.0f);
    envScene.environment.yaw = 15.0;
    ui.update(defaults, false, false, 0.2, VrSelection(), envScene, {}, {}, {}, true, "blend");
    QVERIFY(ui.wristPanel().widget("passthrough")->enabled);
    QVERIFY(qAbs(ui.wristPanel().widget("passthrough")->value) < 1e-6);
    QVERIFY(ui.wristPanel().widget("quality_tier") != nullptr);
    QCOMPARE(ui.wristPanel().widget("quality_tier")->type, VrWidgetType::Selector);
    QCOMPARE(ui.wristPanel().widget("snap_grid")->type, VrWidgetType::Selector);
    QVERIFY(ui.radialPanel().widget("env_offset_x") != nullptr);
    QVERIFY(ui.radialPanel().widget("env_yaw") != nullptr);
    ev.widgetId = "quality_tier"; ev.selected = 2; ev.value = 2;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::QualityTierChanged);
    QCOMPARE(cmd.intValue, 2);
    ev.widgetId = "env_offset_x"; ev.value = 1.25;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::EnvironmentOffsetChanged);
    QCOMPARE(cmd.value, 1.25);
    ev.widgetId = "env_recenter";
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::EnvironmentRecenter);
    ev.widgetId = "align_env";
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::EnvironmentAlignTool);
    ui.update(defaults, true, false, 0.2, VrSelection(), envScene, {}, {}, {}, true, "blend");
    QVERIFY(!ui.radialPanel().widget("env_offset_x")->enabled);

    VrSelection trussSel;
    trussSel.type = VrObjectType::Truss;
    trussSel.id = 1;
    ui.update(settings, false, true, 0.2, trussSel, scene, {}, {}, {}, true, QString("blend"));
    const VrPanel &props = ui.propertyPanel();
    for (const char *id : { "prop_x", "prop_y", "prop_z", "prop_yaw", "prop_length",
                            "prop_width", "prop_height", "prop_bay_length",
                            "prop_visible", "prop_color", "prop_place_floor", "prop_delete" })
        QVERIFY2(props.widget(QString::fromLatin1(id)) != nullptr, id);
    QCOMPARE(props.widget("prop_yaw")->step, 90.0);
    ev.widgetId = "prop_length"; ev.value = 3.0;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::TrussPropertyChanged);
    QVERIFY(!props.render().isNull());
}

void VrInteraction_Test::originRigMovementTurnAndStageStep()
{
    VrOriginRig rig;
    RoomBounds room;
    room.minX = -5; room.maxX = 5; room.minY = -5; room.maxY = 5;
    room.minZ = -0.5; room.maxZ = 4.0; room.stageX = 4.0; room.stageY = 3.0;
    rig.setRoom(room);
    VrRigConfig config;
    config.originX = -3.0; config.originY = -2.0; config.originZ = 0.0;
    config.snapTurnDegrees = 30;
    config.movementSpeed = 2.0;
    config.comfortVignette = true;
    rig.setConfig(config);
    rig.reset();
    QCOMPARE(rig.state().yawDeg, 0.0);
    QCOMPARE(rig.state().floorHeight, -0.5);
    const QVector3D start = rig.state().originPos;
    QVERIFY((rig.physicalToWorld(QVector3D(0, 0, 0)) - start).length() < 1e-5f);

    // Move forward (+Y) until crossing into stage footprint? x=-3 is outside stage,
    // so first test wall-less horizontal movement beyond the room.
    for (int i = 0; i < 20; ++i)
        rig.update(QVector2D(0, 1), QVector2D(), 0.1, false, QVector3D(), true);
    QVERIFY(rig.state().originPos.y() > start.y() + 3.0f);
    QVERIFY(rig.state().moving);
    QVERIFY(rig.state().vignette > 0.2);
    rig.update(QVector2D(), QVector2D(), 0.1, false, QVector3D(), true);
    QVERIFY(!rig.state().moving);

    // Step onto the stage with x inside the stage footprint.
    config.originX = 1.0; config.originY = -2.0;
    rig.setConfig(config);
    rig.reset();
    QCOMPARE(rig.state().floorHeight, -0.5);
    for (int i = 0; i < 15; ++i)
        rig.update(QVector2D(0, 1), QVector2D(), 0.1, false, QVector3D(), true);
    QVERIFY(rig.state().originPos.y() > 0.0f);
    QVERIFY2(qAbs(rig.state().floorHeight) < 0.02, qPrintable(QString("floor=%1").arg(rig.state().floorHeight)));
    // Walk off the other side: stage y <= 3; continue past it.
    for (int i = 0; i < 60; ++i)
        rig.update(QVector2D(0, 1), QVector2D(), 0.1, false, QVector3D(), true);
    QVERIFY(rig.state().originPos.y() > room.maxY); // D7: no virtual wall collision
    QVERIFY(rig.state().floorHeight < -0.4);

    // Tracking loss stops movement.
    const QVector3D beforeLoss = rig.state().originPos;
    rig.update(QVector2D(1, 1), QVector2D(), 0.1, false, QVector3D(), false);
    QCOMPARE(rig.state().originPos, beforeLoss);

    // Holding the left side/grip trigger and pushing the left stick forward
    // or back moves the rig vertically without horizontal movement.
    config.originZ = 0.0;
    config.leftHanded = false;
    config.seatedMode = false;
    config.originX = 1.0; config.originY = 1.0;
    rig.setConfig(config);
    rig.reset();
    const QVector3D beforeLift = rig.state().originPos;
    for (int i = 0; i < 5; ++i)
        rig.update(QVector2D(0, 1), QVector2D(), 0.1, false, QVector3D(), true, true);
    QVERIFY2(rig.state().originPos.z() > beforeLift.z() + 0.9f,
             qPrintable(QString("z=%1 before=%2").arg(rig.state().originPos.z()).arg(beforeLift.z())));
    QVERIFY(qAbs(rig.state().originPos.y() - beforeLift.y()) < 1e-4f);
    QVERIFY(rig.state().moving);
    const float liftedZ = rig.state().originPos.z();
    rig.update(QVector2D(0, -1), QVector2D(), 0.1, false, QVector3D(), true, true);
    QVERIFY(rig.state().originPos.z() < liftedZ - 0.15f);
    const float verticalZ = rig.state().originPos.z();
    rig.update(QVector2D(0, -1), QVector2D(), 0.1, false, QVector3D(), true, false);
    QVERIFY(qAbs(rig.state().originPos.z() - verticalZ) < 1e-4f);
    QVERIFY(rig.state().originPos.y() < beforeLift.y() - 0.15f);

    // Snap turn and hysteresis; rotated around head position.
    config.originX = 0; config.originY = 0;
    rig.setConfig(config);
    rig.reset();
    const double yaw0 = rig.state().yawDeg;
    rig.update(QVector2D(), QVector2D(0.9f, 0), 0.05, false, QVector3D(0.2f, -0.1f, 1.6f), true);
    QVERIFY(qAbs(qAbs(rig.state().yawDeg - yaw0) - 30.0) < 0.1);
    const double yaw1 = rig.state().yawDeg;
    rig.update(QVector2D(), QVector2D(0.9f, 0), 0.05, false, QVector3D(), true);
    QCOMPARE(rig.state().yawDeg, yaw1); // latched until stick returns
    rig.update(QVector2D(), QVector2D(0, 0), 0.05, false, QVector3D(), true);
    rig.update(QVector2D(), QVector2D(-0.9f, 0), 0.05, false, QVector3D(), true);
    QVERIFY(rig.state().yawDeg != yaw1);

    // Left-handed swap: left stick now turns, right stick moves.
    config.leftHanded = true;
    config.originX = 0; config.originY = 0;
    rig.setConfig(config);
    rig.reset();
    const QVector3D beforeLeft = rig.state().originPos;
    for (int i = 0; i < 10; ++i)
        rig.update(QVector2D(), QVector2D(0, 1), 0.1, false, QVector3D(), true);
    QVERIFY(rig.state().originPos.y() > beforeLeft.y() + 1.5f);
    config.leftHanded = false;
    config.seatedMode = true;
    config.seatedOffset = 0.4;
    config.originX = 1.0; config.originY = 1.0;
    rig.setConfig(config);
    rig.reset();
    QVERIFY(rig.state().originPos.z() >= 0.39f);

    // Default/recenter places the rig at the center of the stage.
    config.originX = 0.0;
    config.originY = 0.0;
    rig.setConfig(config);
    rig.recenter();
    QCOMPARE(rig.state().yawDeg, 0.0);
    QVERIFY(qAbs(rig.state().originPos.x() - 2.0f) < 0.01f);
    QVERIFY(qAbs(rig.state().originPos.y() - 1.5f) < 0.01f);
    QVERIFY(qAbs(rig.state().floorHeight) < 0.01);
    config.seatedMode = false;
    config.comfortVignette = false;
    rig.setConfig(config);
    rig.reset();
    for (int i = 0; i < 5; ++i)
        rig.update(QVector2D(0, 1), QVector2D(), 0.1, false, QVector3D(), true);
    QCOMPARE(rig.state().vignette, 0.0);

    // Free look: smooth yaw and pitch from the right stick, with head pivot kept fixed.
    config.freeLook = true;
    config.snapTurnDegrees = 30;
    config.smoothTurnSpeed = 90.0;
    rig.setConfig(config);
    rig.reset();
    const QVector3D headPhys(0.2f, -0.1f, 1.6f);
    const QVector3D headBefore = rig.physicalToWorld(headPhys);
    rig.update(QVector2D(), QVector2D(0.8f, 0.0f), 0.1, false, headPhys, true);
    QVERIFY(rig.state().yawDeg < -5.0);
    QVERIFY(qAbs(rig.state().pitchDeg) < 0.01);
    rig.update(QVector2D(), QVector2D(0.0f, 0.8f), 0.1, false, headPhys, true);
    QVERIFY(rig.state().pitchDeg > 5.0);
    QVERIFY((rig.physicalToWorld(headPhys) - headBefore).length() < 0.02f);
    QVERIFY(rig.physicalToWorld(QQuaternion()).rotatedVector(QVector3D(0, 1, 0)).z() > 0.1f);
    for (int i = 0; i < 30; ++i)
        rig.update(QVector2D(), QVector2D(0.0f, 1.0f), 0.1, false, headPhys, true);
    QVERIFY(rig.state().pitchDeg <= 85.0);
}

void VrInteraction_Test::interactionSelectionGrabRollbackAndTimeout()
{
    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.1, 15, 0.25, true });
    interaction.setScene(baseScene());
    // Aim directly at truss 1 (center 1,0.5,3) from above/front.
    const QVector3D aimOrigin(1.0f, 0.5f, 4.0f);
    const QVector3D aimDir(0, 0, -1);
    VrSelection picked;
    QVERIFY(interaction.pick(aimOrigin, aimDir, picked, false));
    QCOMPARE(picked.type, VrObjectType::Truss);
    QCOMPARE(picked.id, 1);

    VrInputFrame frame;
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = aimOrigin;
    frame.dominant.aimDirection = aimDir;
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    QCOMPARE(interaction.preview().selected.type, VrObjectType::Truss);
    QCOMPARE(interaction.preview().selected.id, 1);
    VrInputFrame selectRelease = frame;
    selectRelease.dominant.triggerPressed = false;
    selectRelease.dominant.triggerDown = false;
    selectRelease.dominant.triggerReleased = true;
    interaction.processInput(selectRelease);
    QVERIFY(!interaction.preview().dragging);

    // The secondary controller can also select with its aim ray.
    interaction.clearSelection();
    VrInputFrame secondarySelect;
    secondarySelect.trackingValid = true;
    secondarySelect.dominant = VrControllerFrame();
    secondarySelect.secondary.valid = true;
    secondarySelect.secondary.aimOrigin = aimOrigin;
    secondarySelect.secondary.aimDirection = aimDir;
    secondarySelect.secondary.triggerPressed = true;
    secondarySelect.secondary.triggerDown = true;
    interaction.processInput(secondarySelect);
    QCOMPARE(interaction.preview().selected.type, VrObjectType::Truss);
    QCOMPARE(interaction.preview().selected.id, 1);
    secondarySelect.secondary.triggerPressed = false;
    secondarySelect.secondary.triggerDown = false;
    secondarySelect.secondary.triggerReleased = true;
    interaction.processInput(secondarySelect);
    QVERIFY(!interaction.preview().dragging);

    // Grip grab and move with grid snapping.
    VrInputFrame grab;
    grab.trackingValid = true;
    grab.dominant.valid = true;
    grab.dominant.aimOrigin = aimOrigin;
    grab.dominant.aimDirection = aimDir;
    grab.dominant.gripValid = true;
    grab.dominant.gripPos = QVector3D(1.0f, 0.5f, 3.0f);
    grab.dominant.gripDown = true;
    grab.dominant.gripPressed = true;
    interaction.processInput(grab);
    QVERIFY(interaction.preview().dragging);
    QCOMPARE(interaction.preview().drag, VrDragKind::Grab);

    VrInputFrame move = grab;
    move.dominant.gripPressed = false;
    move.dominant.gripPos = QVector3D(1.37f, 0.27f, 3.12f);
    interaction.processInput(move);
    VrInteractionPreview preview = interaction.preview();
    QVERIFY(preview.ghost.active);
    QVERIFY(qAbs(preview.ghost.pos.x() - 1.4f) < 0.001f);
    QVERIFY(qAbs(preview.ghost.pos.y() - 0.3f) < 0.001f);
    QVERIFY(qAbs(preview.ghost.pos.z() - 3.1f) < 0.001f);
    // Scene is never mutated optimistically.
    QVERIFY(qAbs(findTruss(interaction.scene(), 1).pos.x() - 1.0f) < 0.001f);

    VrInputFrame release = move;
    release.dominant.gripDown = false;
    release.dominant.gripReleased = true;
    interaction.processInput(release);
    QVERIFY(!interaction.preview().dragging);
    QVERIFY(interaction.preview().waiting);
    EditRequestMessage request;
    QVERIFY(interaction.takeRequest(request));
    QCOMPARE(request.commandType, QString("MoveTruss"));
    QCOMPARE(request.baseRevision, quint64(7));
    QCOMPARE(request.params.value("id").toInt(), 1);
    QCOMPARE(request.params.value("pos").value<QVector3D>(), preview.ghost.pos);

    // Wrong transaction result leaves wait state intact.
    EditResultMessage wrong;
    wrong.transactionId = request.transactionId + 99;
    wrong.accepted = true;
    interaction.deliverEditResult(wrong);
    QVERIFY(interaction.preview().waiting);

    // Rejection rolls back the ghost and shows a notice.
    EditResultMessage rejected;
    rejected.transactionId = request.transactionId;
    rejected.accepted = false;
    rejected.code = 3;
    rejected.reason = "stale revision";
    rejected.revision = 8;
    interaction.deliverEditResult(rejected);
    QVERIFY(!interaction.preview().waiting);
    QVERIFY(!interaction.preview().ghost.active);
    QVERIFY(interaction.preview().hasNotice);
    QVERIFY(interaction.preview().noticeIsError);
    QVERIFY(interaction.preview().notice.contains("stale revision"));
    QVERIFY(interaction.preview().lastResultValid);
    QVERIFY(!interaction.preview().lastResultAccepted);

    // Slow main application: timeout rolls back waiting state.
    QVERIFY(interaction.requestUndo());
    QVERIFY(interaction.preview().waiting);
    QVERIFY(interaction.takeRequest(request));
    QCOMPARE(request.commandType, QString("Undo"));
    interaction.handleRequestTimeout(request.transactionId, "no answer");
    QVERIFY(!interaction.preview().waiting);
    QVERIFY(interaction.preview().notice.contains("timed out"));

    // Accepted result clears ghost cleanly.
    VrInputFrame again = grab;
    interaction.processInput(again);
    release.dominant.gripReleased = true;
    interaction.processInput(release);
    QVERIFY(interaction.takeRequest(request));
    EditResultMessage accepted;
    accepted.transactionId = request.transactionId;
    accepted.accepted = true;
    accepted.revision = 8;
    interaction.deliverEditResult(accepted);
    QVERIFY(!interaction.preview().waiting);
    QVERIFY(!interaction.preview().ghost.active);
}

void VrInteraction_Test::interactionGizmoSnappingAndTrackingLoss()
{
    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.25, 15, 0.25, true });
    interaction.setScene(baseScene());
    VrSelection sel;
    sel.type = VrObjectType::Truss;
    sel.id = 1;
    QVERIFY(interaction.select(sel));

    // Axis X drag snaps to 0.25 grid.
    interaction.beginGizmoDrag(VrDragKind::AxisX);
    QVERIFY(interaction.isDragging());
    interaction.updateDragRay(QVector3D(1.0f, 0.5f, 4.0f), QVector3D(0.63f, 0, -1));
    interaction.commitDrag();
    EditRequestMessage req;
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveTruss"));
    const QVector3D pos = req.params.value("pos").value<QVector3D>();
    QVERIFY(qAbs(pos.x() - 1.0f) > 0.1f);
    QVERIFY(qAbs(pos.x() / 0.25f - qRound(pos.x() / 0.25f)) < 0.001f);
    QVERIFY(qAbs(pos.y() - 0.5f) < 0.001f);
    QVERIFY(qAbs(pos.z() - 3.0f) < 0.001f);

    // Truss rotation only uses 90-degree increments (independent of angleSnap).
    sel.type = VrObjectType::Truss;
    interaction.select(sel);
    interaction.beginGizmoDrag(VrDragKind::RotateZ);
    interaction.updateDragRay(QVector3D(1.45f, 0.5f, 4.0f), QVector3D(0, 0, -1));
    const float a80 = qDegreesToRadians(80.0f);
    interaction.updateDragRay(QVector3D(1.0f + 0.45f * qCos(a80),
                                        0.5f + 0.45f * qSin(a80), 4.0f),
                              QVector3D(0, 0, -1));
    interaction.commitDrag();
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("RotateTruss"));
    QVERIFY(req.params.contains("yawDeg"));
    QCOMPARE(req.params.value("yawDeg").toDouble(), 90.0);

    QVERIFY(interaction.requestRotateTruss(1, 78.0));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("RotateTruss"));
    QCOMPARE(req.params.value("yawDeg").toDouble(), 90.0);
    QVERIFY(interaction.requestRotateTruss(1, -78.0));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.params.value("yawDeg").toDouble(), -90.0);

    // Tracking loss during drag cancels and never emits a request.
    interaction.select(sel);
    interaction.beginGrab();
    QVERIFY(interaction.isDragging());
    VrInputFrame lost;
    lost.trackingValid = false;
    lost.dominant.valid = false;
    interaction.processInput(lost);
    QVERIFY(!interaction.isDragging());
    QVERIFY(!interaction.preview().ghost.active);
    QVERIFY(interaction.preview().notice.contains("Tracking lost"));
    QVERIFY(!interaction.takeRequest(req));
}

void VrInteraction_Test::interactionTrussTools()
{
    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.25, 15, 0.25, true });
    Preview3DScene scene = baseScene();
    interaction.setScene(scene);

    // Quick trigger click creates the default-length truss on release.
    interaction.setTool(VrTool::CreateTruss);
    TrussPiece prototype;
    prototype.type = TrussType::Box;
    prototype.profile = TrussType::Box;
    prototype.length = 2.0;
    prototype.width = 0.3;
    prototype.height = 0.3;
    prototype.bayLength = 0.5;
    prototype.visible = true;
    interaction.setCreateTrussParams(prototype);
    VrInputFrame frame;
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(1.0f, 1.0f, 3.0f);
    frame.dominant.aimDirection = QVector3D(0, 0, -1);
    interaction.processInput(frame);
    QVERIFY(interaction.preview().ghost.active);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    EditRequestMessage req;
    QVERIFY(!interaction.takeRequest(req)); // wait for release to decide length
    frame.dominant.triggerPressed = false;
    frame.dominant.triggerDown = false;
    frame.dominant.triggerReleased = true;
    interaction.processInput(frame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("AddTruss"));
    QVERIFY(req.params.contains("truss"));
    const QVariantMap trussMap = req.params.value("truss").toMap();
    QVERIFY(qAbs(trussMap.value("pos").value<QVector3D>().z()) < 0.01f);
    QVERIFY(qAbs(trussMap.value("length").toDouble() - 2.0) < 0.01);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Hold trigger and draw the truss by length: from (1,1) to (1,2) on the stage.
    frame = VrInputFrame();
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(1.0f, 1.0f, 3.0f);
    frame.dominant.aimDirection = QVector3D(0, 0, -1);
    interaction.processInput(frame);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    frame.dominant.triggerPressed = false;
    frame.dominant.aimOrigin = QVector3D(1.0f, 2.0f, 3.0f);
    interaction.processInput(frame);
    const VrGhostPreview drawnGhost = interaction.preview().ghost;
    QVERIFY(drawnGhost.active);
    QVERIFY(qAbs(drawnGhost.length - 1.0) < 0.01);
    QVERIFY(qAbs(drawnGhost.pos.x() - 1.0f) < 0.01f);
    QVERIFY(qAbs(drawnGhost.pos.y() - 1.5f) < 0.01f);
    QVERIFY(!interaction.takeRequest(req)); // still drawing
    frame.dominant.triggerDown = false;
    frame.dominant.triggerReleased = true;
    interaction.processInput(frame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("AddTruss"));
    const QVariantMap drawnMap = req.params.value("truss").toMap();
    QVERIFY(qAbs(drawnMap.value("length").toDouble() - 1.0) < 0.01);
    const QVector3D drawnPos = drawnMap.value("pos").value<QVector3D>();
    QVERIFY(qAbs(drawnPos.x() - 1.0f) < 0.01f);
    QVERIFY(qAbs(drawnPos.y() - 1.5f) < 0.01f);
    const QVector3D drawnAxis = drawnMap.value("rot").value<QQuaternion>()
            .rotatedVector(QVector3D(1, 0, 0));
    QVERIFY(qAbs(drawnAxis.x()) < 0.01f);
    QVERIFY(qAbs(drawnAxis.y() - 1.0f) < 0.01f);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Freehand floor drawing snaps to 90-degree horizontal axes.
    frame = VrInputFrame();
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(1.0f, 1.0f, 3.0f);
    frame.dominant.aimDirection = QVector3D(0, 0, -1);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    frame.dominant.triggerPressed = false;
    frame.dominant.aimOrigin = QVector3D(2.3f, 1.9f, 3.0f);
    interaction.processInput(frame);
    VrGhostPreview snappedGhost = interaction.preview().ghost;
    QVERIFY(snappedGhost.active);
    QVERIFY(qAbs(snappedGhost.length - 1.25) < 0.01);
    QVERIFY(qAbs(snappedGhost.pos.x() - 1.625f) < 0.01f);
    QVERIFY(qAbs(snappedGhost.pos.y() - 1.0f) < 0.01f);
    const QVector3D snappedAxis = snappedGhost.rot.rotatedVector(QVector3D(1, 0, 0));
    QVERIFY(qAbs(snappedAxis.x() - 1.0f) < 0.01f && qAbs(snappedAxis.y()) < 0.01f);
    QVERIFY(!interaction.takeRequest(req));
    frame.dominant.triggerDown = false;
    frame.dominant.triggerReleased = true;
    interaction.processInput(frame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("AddTruss"));
    const QVariantMap snappedMap = req.params.value("truss").toMap();
    QVERIFY(qAbs(snappedMap.value("length").toDouble() - 1.25) < 0.01);
    const QVector3D snappedStoredAxis = snappedMap.value("rot").value<QQuaternion>()
            .rotatedVector(QVector3D(1, 0, 0));
    QVERIFY(qAbs(snappedStoredAxis.x() - 1.0f) < 0.01f);
    QVERIFY(qAbs(snappedStoredAxis.y()) < 0.01f);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Dragging upward draws a vertical truss.
    frame = VrInputFrame();
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(1.0f, 1.0f, 3.0f);
    frame.dominant.aimDirection = QVector3D(0, 0, -1);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    frame.dominant.triggerPressed = false;
    frame.dominant.aimOrigin = QVector3D(1.0f, 1.0f, 1.5f);
    frame.dominant.aimDirection = QVector3D(0, 0, 1);
    interaction.processInput(frame);
    const VrGhostPreview verticalGhost = interaction.preview().ghost;
    QVERIFY(verticalGhost.active);
    QVERIFY(qAbs(verticalGhost.length - 1.5) < 0.01);
    QVERIFY(qAbs(verticalGhost.pos.z() - 0.75f) < 0.01f);
    const QVector3D verticalAxis = verticalGhost.rot.rotatedVector(QVector3D(1, 0, 0));
    QVERIFY(qAbs(verticalAxis.z() - 1.0f) < 0.01f);
    frame.dominant.triggerDown = false;
    frame.dominant.triggerReleased = true;
    interaction.processInput(frame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("AddTruss"));
    const QVariantMap verticalMap = req.params.value("truss").toMap();
    QVERIFY(qAbs(verticalMap.value("pos").value<QVector3D>().z() - 0.75f) < 0.01f);
    const QVector3D verticalStoredAxis = verticalMap.value("rot").value<QQuaternion>()
            .rotatedVector(QVector3D(1, 0, 0));
    QVERIFY(qAbs(verticalStoredAxis.z() - 1.0f) < 0.01f);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Hold trigger on a free port and draw a linked truss by length.
    interaction.setTool(VrTool::CreateTruss);
    const QList<TrussPortData> ports = trussLocalPorts(TrussType::Box, 2.0, 0.3, 0.3);
    const QVector3D portWorld = scene.trusses.first().pos + ports.last().localPos;
    VrInputFrame portFrame;
    portFrame.trackingValid = true;
    portFrame.dominant.valid = true;
    portFrame.dominant.aimOrigin = portWorld + QVector3D(0, 0, 1.0f);
    portFrame.dominant.aimDirection = QVector3D(0, 0, -1);
    interaction.processInput(portFrame);
    QVERIFY(interaction.preview().ghost.active);
    QVERIFY(interaction.preview().ghost.trussId < 0);
    portFrame.dominant.triggerPressed = true;
    portFrame.dominant.triggerDown = true;
    interaction.processInput(portFrame);
    portFrame.dominant.triggerPressed = false;
    portFrame.dominant.aimDirection = QVector3D(1.5f, 0.0f, -1.0f).normalized();
    interaction.processInput(portFrame);
    portFrame.dominant.triggerDown = false;
    portFrame.dominant.triggerReleased = true;
    interaction.processInput(portFrame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("AddTruss"));
    QVERIFY(req.params.contains("links"));
    const QVariantMap linkedMap = req.params.value("truss").toMap();
    QVERIFY(qAbs(linkedMap.value("length").toDouble() - 1.5) < 0.05);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Creating on a free port produces truss + link in one AddTruss command.
    QVERIFY(!ports.isEmpty());
    QVERIFY(interaction.requestCreateTruss(prototype, QVector3D(), 0.0, 1, 0));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("AddTruss"));
    QVERIFY(req.params.contains("links"));
    const QVariantList links = req.params.value("links").toList();
    QCOMPARE(links.size(), 1);
    const QVariantMap link = links.first().toMap();
    QCOMPARE(link.value("a").toInt(), 1);
    QCOMPARE(link.value("b").toInt(), 3);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Link tool picks two free ports and sends one LinkTrussPorts command.
    interaction.setTool(VrTool::Link);
    {
        const VrInteractionPreview markers = interaction.preview();
        QVERIFY(!markers.linkPorts.isEmpty());
        for (const VrLinkPortPreview &marker : markers.linkPorts)
            QVERIFY(!marker.linked);
    }
    TrussXformData xf{ scene.trusses.first().rot, scene.trusses.first().pos };
    const QVector3D pA = xf.apply(ports.first().localPos);
    const QVector3D pB = QVector3D(4.0f - 1.0f, 0.5f, 3.0f); // truss 2 left port approx
    const QList<TrussPortData> ports2 = trussLocalPorts(TrussType::Box, 2.0, 0.3, 0.3);
    const QVector3D pB2 = QVector3D(4.0f, 0.5f, 3.0f) +
            QQuaternion().rotatedVector(ports2.last().localPos);
    VrInputFrame linkFrame;
    linkFrame.trackingValid = true;
    linkFrame.dominant.valid = true;
    linkFrame.dominant.aimOrigin = pA + QVector3D(0, 0, 1.0f);
    linkFrame.dominant.aimDirection = QVector3D(0, 0, -1);
    linkFrame.dominant.triggerPressed = true;
    linkFrame.dominant.triggerDown = true;
    interaction.processInput(linkFrame);
    QCOMPARE(interaction.preview().hover.type, VrObjectType::TrussPort);
    {
        const VrInteractionPreview markers = interaction.preview();
        bool sawSource = false, sawHover = false;
        for (const VrLinkPortPreview &marker : markers.linkPorts)
        {
            if (marker.source) sawSource = true;
            if (marker.hovered) sawHover = true;
        }
        QVERIFY(sawSource);
        QVERIFY(sawHover);
    }
    linkFrame.dominant.aimOrigin = pB2 + QVector3D(0, 0, 1.0f);
    linkFrame.dominant.triggerPressed = true;
    interaction.processInput(linkFrame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("LinkTrussPorts"));
    QCOMPARE(req.params.value("a").toInt(), 1);
    QCOMPARE(req.params.value("b").toInt(), 2);
    Q_UNUSED(pB);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Unlink, place-on-floor and property parity requests.
    Preview3DScene linked = scene;
    TrussLinkData linkData;
    linkData.a = 1; linkData.aPort = 0; linkData.b = 2; linkData.bPort = 0;
    linked.links << linkData;
    interaction.setScene(linked);
    interaction.setTool(VrTool::Link);
    {
        VrInputFrame linkedFrame;
        linkedFrame.trackingValid = true;
        linkedFrame.dominant.valid = true;
        linkedFrame.dominant.aimOrigin = pA + QVector3D(0, 0, 1.0f);
        linkedFrame.dominant.aimDirection = QVector3D(0, 0, -1);
        linkedFrame.dominant.triggerPressed = true;
        linkedFrame.dominant.triggerDown = true;
        interaction.processInput(linkedFrame);
        QCOMPARE(interaction.preview().hover.type, VrObjectType::TrussPort);
        bool sawLinkedHover = false;
        for (const VrLinkPortPreview &marker : interaction.preview().linkPorts)
            if (marker.hovered && marker.linked)
                sawLinkedHover = true;
        QVERIFY(sawLinkedHover);
        QVERIFY(interaction.preview().notice.contains("already linked"));
        QVERIFY(!interaction.takeRequest(req));
    }
    QVERIFY(interaction.requestUnlinkTruss(1, 0));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("UnlinkTruss"));
    QVERIFY(req.params.value("links").toList().size() == 1);
    QVERIFY(interaction.requestPlaceOnFloor(1));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveTruss"));
    QVERIFY(req.params.contains("delta"));
    QVERIFY(interaction.requestSetTrussProperties(1, QVariantMap{{"length", 3.0},
                                                                 {"color", QColor(255, 0, 0)}}));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetTrussProperties"));
    QCOMPARE(req.params.value("id").toInt(), 1);
}

void VrInteraction_Test::interactionLinkedOutlineTriggerDragAndDrawing()
{
    // Linked trusses rotated 90 degrees: the selection box follows the
    // connected structure and its orientation.
    VrInteraction outlineInteraction;
    Preview3DScene linked = baseScene();
    linked.trusses.clear();
    const QQuaternion rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), 90.0f);
    TrussPiece t1;
    t1.id = 1;
    t1.length = 2.0; t1.width = 0.3; t1.height = 0.3; t1.bayLength = 0.5;
    t1.pos = QVector3D(0.0f, 0.0f, 3.0f);
    t1.rot = rot;
    TrussPiece t2 = t1;
    t2.id = 2;
    t2.pos = QVector3D(0.0f, 2.0f, 3.0f);
    linked.trusses << t1 << t2;
    TrussLinkData link;
    link.a = 1; link.aPort = 1; link.b = 2; link.bPort = 0;
    linked.links << link;
    outlineInteraction.setScene(linked);
    VrSelection sel;
    sel.type = VrObjectType::Truss;
    sel.id = 1;
    QVector3D center, half;
    QQuaternion orientation;
    outlineInteraction.selectionOutline(sel, center, half, orientation);
    QVERIFY(qAbs(center.x()) < 0.01f);
    QVERIFY(qAbs(center.y() - 1.0f) < 0.01f);
    QVERIFY(qAbs(center.z() - 3.0f) < 0.01f);
    QVERIFY(qAbs(half.x() - 2.0f) < 0.01f);
    QVERIFY(qAbs(half.y() - 0.15f) < 0.01f);
    QVERIFY(qAbs(half.z() - 0.15f) < 0.01f);
    const QVector3D localX = orientation.rotatedVector(QVector3D(1, 0, 0));
    QVERIFY(qAbs(localX.x()) < 0.01f);
    QVERIFY(qAbs(localX.y() - 1.0f) < 0.01f);
    // Both truss ends lie inside the oriented outline.
    const QVector3D localA = orientation.conjugated().rotatedVector(
                QVector3D(0, -1, 3) - center);
    const QVector3D localB = orientation.conjugated().rotatedVector(
                QVector3D(0, 3, 3) - center);
    QVERIFY(qAbs(localA.x()) <= half.x() + 0.01f);
    QVERIFY(qAbs(localB.x()) <= half.x() + 0.01f);

    // Trigger-held free movement drags a selected/targeted truss in all axes.
    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.25, 15, 0.25, true });
    interaction.setScene(baseScene());
    VrInputFrame frame;
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(1.0f, 0.5f, 4.0f);
    frame.dominant.aimDirection = QVector3D(0, 0, -1);
    frame.dominant.gripValid = true;
    frame.dominant.gripPos = QVector3D(1.0f, 0.5f, 3.5f);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    QCOMPARE(interaction.preview().selected.type, VrObjectType::Truss);
    QCOMPARE(interaction.preview().selected.id, 1);
    QVERIFY(interaction.preview().dragging);
    QCOMPARE(interaction.preview().drag, VrDragKind::Grab);
    frame.dominant.triggerPressed = false;
    frame.dominant.gripPos = QVector3D(1.5f, 0.75f, 3.75f);
    interaction.processInput(frame);
    const VrGhostPreview moveGhost = interaction.preview().ghost;
    QVERIFY(moveGhost.active);
    QVERIFY(qAbs(moveGhost.pos.x() - 1.5f) < 0.01f);
    QVERIFY(qAbs(moveGhost.pos.y() - 0.75f) < 0.01f);
    QVERIFY(qAbs(moveGhost.pos.z() - 3.25f) < 0.01f);
    QVERIFY(qAbs(findTruss(interaction.scene(), 1).pos.x() - 1.0f) < 0.01f);
    frame.dominant.gripPos = QVector3D(1.5f, 0.75f, 3.75f);
    frame.dominant.triggerDown = false;
    frame.dominant.triggerReleased = true;
    interaction.processInput(frame);
    QVERIFY(!interaction.preview().dragging);
    EditRequestMessage req;
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveTruss"));
    QCOMPARE(req.params.value("id").toInt(), 1);
    QCOMPARE(req.params.value("pos").value<QVector3D>(), moveGhost.pos);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // The secondary controller can also trigger-drag a truss.
    VrInputFrame secondary;
    secondary.trackingValid = true;
    secondary.dominant.valid = true;
    secondary.dominant.aimOrigin = QVector3D(10.0f, 10.0f, 10.0f);
    secondary.dominant.aimDirection = QVector3D(1, 0, 0);
    secondary.secondary.valid = true;
    secondary.secondary.aimOrigin = QVector3D(1.0f, 0.5f, 4.0f);
    secondary.secondary.aimDirection = QVector3D(0, 0, -1);
    secondary.secondary.gripValid = true;
    secondary.secondary.gripPos = QVector3D(1.0f, 0.5f, 3.5f);
    secondary.secondary.triggerPressed = true;
    secondary.secondary.triggerDown = true;
    interaction.processInput(secondary);
    QVERIFY(interaction.preview().dragging);
    secondary.secondary.triggerPressed = false;
    secondary.secondary.gripPos = QVector3D(1.5f, 0.75f, 3.75f);
    interaction.processInput(secondary);
    const QVector3D secondaryGhost = interaction.preview().ghost.pos;
    QVERIFY(qAbs(secondaryGhost.x() - 1.5f) < 0.01f);
    secondary.secondary.triggerDown = false;
    secondary.secondary.triggerReleased = true;
    interaction.processInput(secondary);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveTruss"));
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // A quick trigger click selects without moving and emits no edit request.
    VrInputFrame click;
    click.trackingValid = true;
    click.dominant.valid = true;
    click.dominant.aimOrigin = QVector3D(1.0f, 0.5f, 4.0f);
    click.dominant.aimDirection = QVector3D(0, 0, -1);
    click.dominant.gripValid = true;
    click.dominant.gripPos = QVector3D(1.0f, 0.5f, 3.5f);
    click.dominant.triggerPressed = true;
    click.dominant.triggerDown = true;
    interaction.processInput(click);
    click.dominant.triggerPressed = false;
    click.dominant.triggerReleased = true;
    click.dominant.triggerDown = false;
    interaction.processInput(click);
    QVERIFY(!interaction.takeRequest(req));
    QCOMPARE(interaction.preview().selected.id, 1);
}

void VrInteraction_Test::interactionFixtureToolsAndModeLock()
{
    Preview3DScene scene = baseScene();
    FixturePlacement unplaced;
    unplaced.key = FixturePlacementKey{ 12, 0, 0 };
    unplaced.name = "Test Par";
    unplaced.typeName = "Par";
    unplaced.modelName = "Model";
    unplaced.placed = false;
    unplaced.visible = false;
    unplaced.pos = QVector3D(0, 0, 0);
    unplaced.size = QVector3D(0.3f, 0.35f, 0.3f);
    scene.placements << unplaced;
    FixtureDescriptor desc;
    desc.fixtureId = 12;
    desc.visualType = FixtureVisualType::Par;
    desc.size = unplaced.size;
    QHash<quint32, FixtureDescriptor> descs;
    descs.insert(12, desc);

    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.25, 15, 0.25, true });
    interaction.setScene(scene, descs);
    interaction.setTool(VrTool::PlaceFixture);
    interaction.setPlaceFixtureId(12);
    VrInputFrame frame;
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(1.0f, 1.0f, 3.0f);
    frame.dominant.aimDirection = QVector3D(0, 0, -1);
    interaction.processInput(frame);
    QVERIFY(interaction.preview().ghost.active);
    QVERIFY(!interaction.preview().ghost.isTruss);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    EditRequestMessage req;
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("PlaceFixture"));
    const QVariantMap placement = req.params.value("placement").toMap();
    QCOMPARE(placement.value("key").toMap().value("fixtureId").toUInt(), quint32(12));
    QVERIFY(placement.value("placed").toBool());
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    FixturePlacement placed = unplaced;
    placed.placed = true;
    placed.visible = true;
    placed.pos = placement.value("pos").value<QVector3D>();
    scene.placements[0] = placed;
    interaction.setScene(scene, descs);
    FixturePlacementKey key = placed.key;
    QVERIFY(interaction.requestSetFixtureProperties(key, QVariantMap{{"yaw", 90.0}}));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetFixture3DProperties"));
    QVERIFY(interaction.requestRemoveFixture(key));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("RemoveFixture"));
    QVERIFY(interaction.requestDeleteSelection() == false);

    // Selection through trigger in Operating mode is allowed but edits are locked.
    VrSelection sel;
    sel.type = VrObjectType::Fixture;
    sel.id = 12;
    // subPart 0 -> head 0 linked 0
    QVERIFY(interaction.select(sel));
    interaction.setOperateMode(true);
    QVERIFY(interaction.preview().operateMode);
    QVERIFY(interaction.preview().notice.contains("Operate mode"));
    QVERIFY(!interaction.requestDeleteSelection());
    QVERIFY(!interaction.requestUndo());
    QVERIFY(!interaction.requestRedo());
    QVERIFY(!interaction.requestSetTrussProperties(1, QVariantMap{{"length", 3.0}}));
    QVERIFY(!interaction.requestSetFixtureProperties(key, QVariantMap{{"yaw", 45.0}}));
    interaction.setTool(VrTool::CreateTruss);
    QCOMPARE(interaction.tool(), VrTool::Select);
    frame.dominant.triggerPressed = true;
    QVector3D center = interaction.selectionCenter(sel);
    Q_UNUSED(center);
    VrInputFrame lose;
    lose.trackingValid = false;
    interaction.processInput(lose);
    QVERIFY(interaction.preview().notice.contains("Tracking lost"));
    QVERIFY(!interaction.requestUndo());

    // Back in Design mode undo/redo produce protocol edit requests.
    interaction.setOperateMode(false);
    QVERIFY(interaction.requestUndo());
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("Undo"));
    QVERIFY(interaction.requestRedo());
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("Redo"));
}

void VrInteraction_Test::environmentAlignmentCoarseDragAndTwoPoint()
{
    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.25, 15, 0.25, true });
    Preview3DScene scene = baseScene();
    scene.environment.mode = EnvironmentMode::Imported;
    scene.environment.name = "room.glb";
    scene.environment.dimensions = QVector3D(4, 4, 3);
    scene.environment.offset = QVector3D(0, 0, 0);
    scene.environment.yaw = 0.0;
    interaction.setScene(scene);
    interaction.setTool(VrTool::AlignEnvironment);
    QCOMPARE(interaction.tool(), VrTool::AlignEnvironment);
    QVERIFY(interaction.preview().notice.contains("Align environment"));

    auto floorRay = [](float x, float y) {
        VrControllerFrame c;
        c.valid = true;
        c.aimOrigin = QVector3D(x, y, 3.0f);
        c.aimDirection = QVector3D(0, 0, -1);
        return c;
    };

    // Coarse floor drag: X/Y move with grid snap; Z and yaw stay locked.
    VrInputFrame frame;
    frame.trackingValid = true;
    frame.dominant = floorRay(1.0f, 1.0f);
    frame.dominant.gripPressed = true;
    frame.dominant.gripDown = true;
    interaction.processInput(frame);
    frame.dominant = floorRay(1.6f, 1.3f);
    frame.dominant.gripPressed = false;
    frame.dominant.gripDown = true;
    interaction.processInput(frame);
    VrInteractionPreview preview = interaction.preview();
    QVERIFY(preview.hasEnvironmentPreview);
    QVERIFY(qAbs(preview.environmentPreview.offset.x() - 0.5f) < 1e-4f);
    QVERIFY(qAbs(preview.environmentPreview.offset.y() - 0.25f) < 1e-4f);
    QVERIFY(qAbs(preview.environmentPreview.offset.z()) < 1e-4f);
    QVERIFY(qAbs(preview.environmentPreview.yaw) < 1e-4);
    // Authoritative scene is not mutated before the request.
    QVERIFY(qAbs(interaction.scene().environment.offset.x()) < 1e-4f);

    frame.dominant.gripDown = false;
    frame.dominant.gripReleased = true;
    interaction.processInput(frame);
    EditRequestMessage req;
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetEnvironment"));
    const QVariantMap envMap = req.params.value("environment").toMap();
    QVERIFY(qAbs(envMap.value("offset").value<QVector3D>().x() - 0.5f) < 1e-4f);
    QVERIFY(qAbs(envMap.value("offset").value<QVector3D>().y() - 0.25f) < 1e-4f);
    QVERIFY(qAbs(envMap.value("yaw").toDouble()) < 1e-4);
    // Preview remains across non-matching snapshots and clears once the
    // authoritative snapshot carries the aligned environment.
    interaction.setScene(scene);
    QVERIFY(interaction.preview().hasEnvironmentPreview);
    Preview3DScene moved = scene;
    moved.environment.offset = preview.environmentPreview.offset;
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });
    interaction.setScene(moved);
    QVERIFY(!interaction.preview().hasEnvironmentPreview);

    // Rejection clears the preview and reports the error.
    interaction.setScene(scene);
    interaction.setTool(VrTool::AlignEnvironment);
    frame = VrInputFrame();
    frame.trackingValid = true;
    frame.dominant = floorRay(0.0f, 0.0f);
    frame.dominant.gripPressed = true;
    frame.dominant.gripDown = true;
    interaction.processInput(frame);
    frame.dominant = floorRay(0.5f, 0.0f);
    frame.dominant.gripDown = true;
    interaction.processInput(frame);
    frame.dominant.gripDown = false;
    frame.dominant.gripReleased = true;
    interaction.processInput(frame);
    QVERIFY(interaction.takeRequest(req));
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, false, 3, QString("stale"), 8, QVariantMap() });
    QVERIFY(!interaction.preview().hasEnvironmentPreview);
    QVERIFY(interaction.preview().noticeIsError);

    // Two-point solution: model (0,0)-(2,0), real (1,2)-(1,4).
    double yaw = 0.0;
    QVector2D offset;
    QVERIFY(VrInteraction::solveEnvironmentAlignment(
                QVector2D(0, 0), QVector2D(2, 0),
                QVector2D(1, 2), QVector2D(1, 4), yaw, offset));
    QVERIFY(qAbs(yaw - 90.0) < 1e-4);
    QVERIFY(qAbs(offset.x() - 1.0f) < 1e-4f);
    QVERIFY(qAbs(offset.y() - 2.0f) < 1e-4f);
    QVERIFY(!VrInteraction::solveEnvironmentAlignment(
                QVector2D(0, 0), QVector2D(0, 0),
                QVector2D(1, 2), QVector2D(1, 4), yaw, offset));

    interaction.setScene(scene);
    interaction.setTool(VrTool::AlignEnvironment);
    interaction.setEnvironmentRaycastCallback(
                [](const QVector3D &origin, const QVector3D &dir,
                   QVector3D &worldHit, QVector2D &local) {
        const float floorZ = -0.5f;
        if (qAbs(dir.z()) < 1e-5f)
            return false;
        const float t = (floorZ - origin.z()) / dir.z();
        if (t <= 0.0f)
            return false;
        worldHit = origin + dir * t;
        local = QVector2D(worldHit.x(), worldHit.y());
        return true;
    });
    // First pair: model (0,0), real room-relative (1,2).
    frame = VrInputFrame();
    frame.trackingValid = true;
    frame.dominant = floorRay(0.0f, 0.0f);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    QCOMPARE(interaction.environmentAlignPointCount(), 0);
    frame.dominant.triggerPressed = false;
    frame.dominant.triggerDown = false;
    frame.secondary.valid = true;
    frame.secondary.aimOrigin = QVector3D(1.0f, 2.0f, 1.6f);
    frame.secondary.triggerPressed = true;
    frame.secondary.triggerDown = true;
    interaction.processInput(frame);
    QCOMPARE(interaction.environmentAlignPointCount(), 1);
    // Second pair: model (2,0), real room-relative (1,4).
    frame = VrInputFrame();
    frame.trackingValid = true;
    frame.dominant = floorRay(2.0f, 0.0f);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    frame.dominant.triggerPressed = false;
    frame.dominant.triggerDown = false;
    frame.secondary.valid = true;
    frame.secondary.aimOrigin = QVector3D(1.0f, 4.0f, 1.6f);
    frame.secondary.triggerPressed = true;
    frame.secondary.triggerDown = true;
    interaction.processInput(frame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetEnvironment"));
    const QVariantMap aligned = req.params.value("environment").toMap();
    QVERIFY(qAbs(aligned.value("yaw").toDouble() - 90.0) < 1e-3);
    const QVector3D alignedOffset = aligned.value("offset").value<QVector3D>();
    QVERIFY(qAbs(alignedOffset.x() - 1.0f) < 1e-3f);
    QVERIFY(qAbs(alignedOffset.y() - 2.0f) < 1e-3f);

    // Operate lock rejects environment edits and cancels alignment.
    interaction.setOperateMode(true);
    QVERIFY(!interaction.requestSetEnvironment(scene.environment));
    interaction.setTool(VrTool::AlignEnvironment);
    QCOMPARE(interaction.tool(), VrTool::Select);
}

void VrInteraction_Test::overlayPaintsPanelsControllersAndGhost()
{
    VrPanel panel(QStringLiteral("Panel"), 320);
    panel.addButton("ok", QStringLiteral("OK"));
    VrOverlayFrame frame;
    frame.eye = QVector3D(0, 0, 1.6f);
    frame.forward = QVector3D(0, 1, 0);
    frame.right = QVector3D(-1, 0, 0);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(90.0);
    frame.width = 640;
    frame.height = 480;
    frame.modeBadge = "DESIGN - Live preview";
    frame.notice = "Edit rejected: stale revision";
    frame.noticeError = true;
    frame.vignette = 0.4;
    VrOverlayPanel op;
    op.image = panel.render(1.0);
    op.transform.center = QVector3D(0, 2.0f, 1.6f);
    op.transform.widthMeters = 0.6;
    op.transform.heightMeters = 0.5;
    frame.panels << op;
    frame.controllers[1].valid = true;
    frame.controllers[1].pos = QVector3D(0.2f, 0.4f, 1.3f);
    frame.controllers[1].rot = QQuaternion();
    frame.controllers[1].aimValid = true;
    frame.controllers[1].aimOrigin = QVector3D(0.2f, 0.4f, 1.3f);
    frame.controllers[1].aimDirection = QVector3D(0, 1, 0);
    frame.controllers[1].triggerDown = true;
    frame.preview.selected.type = VrObjectType::Truss;
    frame.preview.selected.id = 1;
    frame.hasSelectionBounds = true;
    frame.selectionCenter = QVector3D(0, 1.5f, 1.0f);
    frame.selectionHalfExtents = QVector3D(0.5f, 0.2f, 0.2f);
    frame.preview.ghost.active = true;
    frame.preview.ghost.isTruss = true;
    frame.preview.ghost.pos = QVector3D(-0.5f, 1.5f, 0.8f);
    frame.preview.ghost.length = 1.0f;

    QImage image(640, 480, QImage::Format_RGBA8888);
    image.fill(QColor(8, 10, 14));
    const QRgb background = image.pixel(10, 470);
    paintVrOverlay(image, frame);
    int changed = 0;
    for (int y = 0; y < image.height(); y += 8)
        for (int x = 0; x < image.width(); x += 8)
            if (image.pixel(x, y) != background)
                ++changed;
    QVERIFY2(changed > 100, qPrintable(QString("changed=%1").arg(changed)));

    // Panels are only painted when in front of the eye.
    QImage empty(640, 480, QImage::Format_RGBA8888);
    empty.fill(QColor(0, 0, 0));
    VrOverlayFrame behind = frame;
    behind.panels[0].transform.center = QVector3D(0, -2.0f, 1.6f);
    behind.controllers[1].valid = false;
    behind.preview.selected = VrSelection();
    behind.preview.ghost.active = false;
    behind.modeBadge.clear();
    behind.notice.clear();
    behind.vignette = 0.0;
    paintVrOverlay(empty, behind);
    QCOMPARE(QColor(empty.pixel(320, 240)), QColor(0, 0, 0));

    // Link tool port markers (free, linked, source, hover).
    VrOverlayFrame linkFrame;
    linkFrame.eye = QVector3D(0, 0, 1.6f);
    linkFrame.forward = QVector3D(0, 1, 0);
    linkFrame.right = QVector3D(-1, 0, 0);
    linkFrame.up = QVector3D(0, 0, 1);
    linkFrame.fovY = qDegreesToRadians(90.0);
    linkFrame.width = 640;
    linkFrame.height = 480;
    linkFrame.preview.tool = VrTool::Link;
    VrLinkPortPreview freePort;
    freePort.pos = QVector3D(-0.5f, 2.0f, 1.6f);
    freePort.direction = QVector3D(1, 0, 0);
    freePort.source = true;
    VrLinkPortPreview linkedPort;
    linkedPort.pos = QVector3D(0.5f, 2.0f, 1.6f);
    linkedPort.direction = QVector3D(-1, 0, 0);
    linkedPort.linked = true;
    linkedPort.hovered = true;
    linkFrame.preview.linkPorts << freePort << linkedPort;
    QImage portsImage(640, 480, QImage::Format_RGBA8888);
    portsImage.fill(QColor(8, 10, 14));
    paintVrOverlay(portsImage, linkFrame);
    int portPixels = 0;
    for (int y = 0; y < portsImage.height(); ++y)
        for (int x = 0; x < portsImage.width(); ++x)
        {
            const QColor c = portsImage.pixelColor(x, y);
            if (c.red() > 100 || c.green() > 100 || c.blue() > 100)
                ++portPixels;
        }
    QVERIFY2(portPixels > 40, qPrintable(QString("portPixels=%1").arg(portPixels)));
}
void VrInteraction_Test::hostSceneZeroDmxStaysDarkAndBeamToggle()
{
    Preview3DScene scene;
    scene.revision = 1;
    scene.room = RoomBounds{ -2, 2, -2, 2, 0.0, 3.0, 0.0, 0.0 };
    FixturePlacement placement;
    placement.key = FixturePlacementKey{ 1, 0, 0 };
    placement.name = "Moving Head";
    placement.typeName = "Moving Head";
    placement.pos = QVector3D(0.0f, 0.0f, 2.4f);
    placement.placed = true;
    placement.visible = true;
    placement.gelColor = QColor(255, 255, 255);
    placement.size = QVector3D(0.3f, 0.3f, 0.3f);
    placement.beamDeg = 25.0;
    placement.visualType = FixtureVisualType::MovingHead;
    scene.placements << placement;

    FixtureDescriptor desc;
    desc.fixtureId = 1;
    desc.name = "Moving Head";
    desc.fixtureType = FixtureType::MovingHead;
    desc.visualType = FixtureVisualType::MovingHead;
    desc.size = placement.size;
    desc.lensMinDeg = desc.lensMaxDeg = 25.0;
    desc.headCount = 1;
    desc.powerWatts = 250.0;
    ChannelDescriptor dim;
    dim.name = "Dimmer";
    dim.group = ChannelGroup::Intensity;
    dim.preset = ChannelPreset::IntensityMasterDimmer;
    ChannelDescriptor red;
    red.name = "Red";
    red.group = ChannelGroup::Colour;
    red.colour = ChannelColour::Red;
    ChannelDescriptor green = red;
    green.name = "Green";
    green.colour = ChannelColour::Green;
    ChannelDescriptor blue = red;
    blue.name = "Blue";
    blue.colour = ChannelColour::Blue;
    desc.channels << dim << red << green << blue;
    FixtureHeadDescriptor head;
    head.index = 0;
    head.channels = { 0, 1, 2, 3 };
    head.intensityMsb = 0;
    head.rgb = { 1, 2, 3 };
    desc.heads << head;
    scene.descriptors << desc;

    HostSceneTranslator translator;
    QString error;
    QVERIFY2(translator.updateSnapshot(SceneSnapshotCodec::encode(scene), &error),
             qPrintable(error));

    SceneLiveState live;
    live.sequence = 1;
    live.source = LiveSource::Operate;
    live.timeSeconds = 0.0;
    FixtureLiveState fixtureLive;
    fixtureLive.values = QByteArray(4, 0);
    fixtureLive.source = LiveSource::Operate;
    live.fixtures.insert(1, fixtureLive);
    QVERIFY2(translator.updateLiveState(SceneSnapshotCodec::encodeLiveState(live), &error),
             qPrintable(error));

    VrSettings settings;
    settings.showBeams = true;
    Preview3DSceneFrame frame = translator.buildFrame(
                QVector3D(0, -3, 2), QVector3D(0, 0, 1), QVector3D(0, 0, 1),
                1.0, QSize(160, 120), 1.0, settings, 0.0);
    QCOMPARE(frame.fixtures.size(), 1);
    QVERIFY(frame.fixtures[0].live);
    QCOMPARE(frame.fixtures[0].liveIntensity, 0.0);
    QCOMPARE(frame.fixtures[0].liveColor, frame.fixtures[0].color);
    QCOMPARE(frame.fixtures[0].lightPowerScale, 2.5);
    QVERIFY(frame.beams.isEmpty());

    // Lit fixture renders beams normally, and the VR Show beams toggle only
    // removes the beam cones while leaving surface lighting active.
    fixtureLive.values[0] = char(255);
    fixtureLive.values[1] = char(255);
    live.sequence = 2;
    live.fixtures.insert(1, fixtureLive);
    QVERIFY2(translator.updateLiveState(SceneSnapshotCodec::encodeLiveState(live), &error),
             qPrintable(error));
    frame = translator.buildFrame(
                QVector3D(0, -3, 2), QVector3D(0, 0, 1), QVector3D(0, 0, 1),
                1.0, QSize(160, 120), 1.0, settings, 0.0);
    QVERIFY(frame.fixtures[0].liveIntensity > 0.9);
    QVERIFY(!frame.beams.isEmpty());
    settings.showBeams = false;
    frame = translator.buildFrame(
                QVector3D(0, -3, 2), QVector3D(0, 0, 1), QVector3D(0, 0, 1),
                1.0, QSize(160, 120), 1.0, settings, 0.0);
    QVERIFY(frame.fixtures[0].liveIntensity > 0.9);
    QVERIFY(frame.beams.isEmpty());
}


void VrInteraction_Test::stageMolletonToolOverlayAndHostFrame()
{
    Preview3DScene scene = stageScene();
    VrSettings settings;
    VrHostUi ui;
    ui.update(settings, false, false, 0.2, VrSelection(), scene,
              {}, {}, {}, true, QStringLiteral("blend"), VrTool::Select, false);
    QVERIFY(ui.bottomBar().widget("tool_molleton") != nullptr);
    QVERIFY(ui.bottomBar().widget("tool_molleton")->enabled);
    QCOMPARE(ui.bottomBar().widget("tool_molleton")->icon, VrIconType::Molleton);
    QVERIFY(ui.radialPanel().widget("tool_molleton") != nullptr);
    QVERIFY(ui.radialPanel().widget("tool_molleton")->enabled);
    VrUiEvent ev;
    VrUiCommand cmd;
    ev.widgetId = "tool_molleton";
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::ToolSelected);
    QCOMPARE(cmd.intValue, int(VrTool::Molleton));

    // Without a stage-shaped truss footprint the tool stays disabled.
    VrHostUi noStageUi;
    noStageUi.update(settings, false, false, 0.2, VrSelection(), baseScene(),
                     {}, {}, {}, true, QStringLiteral("blend"), VrTool::Select, false);
    QVERIFY(!noStageUi.bottomBar().widget("tool_molleton")->enabled);

    VrInteraction interaction;
    interaction.setScene(scene);
    interaction.setTool(VrTool::Molleton);
    VrInputFrame frame;
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(2.0f, 3.0f, 1.2f);
    frame.dominant.aimDirection = QVector3D(0, 1, 0);
    interaction.processInput(frame);
    QCOMPARE(interaction.preview().hoverMolleton, int(MolletonSide::Front));
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    EditRequestMessage req;
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetMolleton"));
    QCOMPARE(req.params.value("side").toInt(), int(MolletonSide::Front));
    QCOMPARE(req.params.value("enabled").toBool(), true);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 4, QVariantMap() });

    scene.molletonSides = quint8(1u << int(MolletonSide::Front));
    scene.revision = 4;
    interaction.setScene(scene);
    frame = VrInputFrame();
    frame.trackingValid = true;
    frame.dominant.valid = true;
    frame.dominant.aimOrigin = QVector3D(2.0f, 3.0f, 1.2f);
    frame.dominant.aimDirection = QVector3D(0, 1, 0);
    frame.dominant.triggerPressed = true;
    frame.dominant.triggerDown = true;
    interaction.processInput(frame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetMolleton"));
    QCOMPARE(req.params.value("enabled").toBool(), false);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 5, QVariantMap() });

    // Host frame exposes all detected walls with per-side enable state; the
    // active curtain also participates in CPU collision for beams/placement.
    HostSceneTranslator translator;
    QString error;
    QVERIFY2(translator.updateSnapshot(SceneSnapshotCodec::encode(scene), &error),
             qPrintable(error));
    Preview3DSceneFrame sceneFrame = translator.buildFrame(
                QVector3D(2.0f, 1.0f, 1.3f), QVector3D(2.0f, 4.0f, 1.3f),
                QVector3D(0, 0, 1), qDegreesToRadians(70.0), QSize(160, 120), 1.0,
                settings, 0.0);
    QCOMPARE(sceneFrame.molletonSurfaces.size(), 4);
    int enabledCount = 0;
    for (const Preview3DMolletonSurfaceSnapshot &wall : sceneFrame.molletonSurfaces)
    {
        QVERIFY(qAbs(wall.topZ - 2.6) < 1e-3);
        QVERIFY(wall.bottomZ < 0.0);
        if (wall.enabled)
        {
            ++enabledCount;
            QCOMPARE(int(wall.side), int(MolletonSide::Front));
        }
    }
    QCOMPARE(enabledCount, 1);
    int side = -1;
    double wallT = 0.0;
    QVERIFY(translator.raycastMolleton(QVector3D(2, 3, 1.2f), QVector3D(0, 1, 0),
                                       side, wallT));
    QCOMPARE(side, int(MolletonSide::Front));
    QVERIFY(qAbs(wallT - 1.0) < 1e-4);
    CollisionHit hit;
    QVERIFY(translator.raycastScene(QVector3D(2, 3, 1.2f), QVector3D(0, 1, 0),
                                    hit, 10.0));
    QCOMPARE(hit.object.type, CollisionObjectType::Molleton);
    QCOMPARE(hit.object.id, int(MolletonSide::Front));

    // Overlay shows wall outlines only while the molleton tool is active.
    VrOverlayFrame overlay;
    overlay.eye = QVector3D(2.0f, 3.0f, 1.26f);
    overlay.forward = QVector3D(0, 1, 0);
    overlay.right = QVector3D(-1, 0, 0);
    overlay.up = QVector3D(0, 0, 1);
    overlay.fovY = qDegreesToRadians(90.0);
    overlay.width = 320;
    overlay.height = 240;
    overlay.preview.tool = VrTool::Molleton;
    VrOverlayMolleton wall;
    wall.center = QVector3D(2.0f, 4.0f, 1.26f);
    wall.tangent = QVector3D(1, 0, 0);
    wall.normal = QVector3D(0, 1, 0);
    wall.width = 1.4;
    wall.height = 1.6;
    wall.hovered = true;
    overlay.molletons << wall;
    QImage outline(320, 240, QImage::Format_RGBA8888);
    outline.fill(Qt::black);
    paintVrOverlay(outline, overlay);
    int outlinePixels = 0;
    for (int y = 0; y < outline.height(); ++y)
        for (int x = 0; x < outline.width(); ++x)
            if (outline.pixelColor(x, y).red() > 40)
                ++outlinePixels;
    QVERIFY2(outlinePixels > 20, qPrintable(QString("outlinePixels=%1").arg(outlinePixels)));
    overlay.preview.tool = VrTool::Select;
    QImage hidden(320, 240, QImage::Format_RGBA8888);
    hidden.fill(Qt::black);
    paintVrOverlay(hidden, overlay);
    int hiddenPixels = 0;
    for (int y = 0; y < hidden.height(); ++y)
        for (int x = 0; x < hidden.width(); ++x)
            if (hidden.pixelColor(x, y).red() > 40)
                ++hiddenPixels;
    QCOMPARE(hiddenPixels, 0);
}

QTEST_MAIN(VrInteraction_Test)
void VrInteraction_Test::screensSnapshotToolHostFrameAndMenus()
{
    Preview3DScene scene = baseScene();
    ScreenDesc screen;
    screen.id = 5;
    screen.name = QStringLiteral("Main LED");
    screen.type = 1;
    screen.role = 0;
    screen.enabled = true;
    screen.placed = true;
    screen.pos = QVector3D(0.0f, 2.0f, 1.5f);
    screen.width = 3.2;
    screen.height = 1.8;
    screen.yaw = 0.0;
    screen.pitch = 0.0;
    scene.screens << screen;
    scene.screensEnabled = true;
    QImage picture(32, 32, QImage::Format_RGB32);
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixelColor(x, y, QColor((x * 7) % 255, (y * 11) % 255, 80));
    scene.screenPicture = picture;

    // Snapshot round-trip keeps screens and the visuals picture.
    const QByteArray encoded = SceneSnapshotCodec::encode(scene);
    Preview3DScene decoded;
    QString error;
    QVERIFY2(SceneSnapshotCodec::decode(encoded, decoded, &error), qPrintable(error));
    QCOMPARE(decoded.screens.size(), 1);
    QCOMPARE(decoded.screens.at(0).id, 5);
    QCOMPARE(decoded.screens.at(0).name, QStringLiteral("Main LED"));
    QCOMPARE(decoded.screens.at(0).pos, screen.pos);
    QCOMPARE(decoded.screens.at(0).width, screen.width);
    QCOMPARE(decoded.screensEnabled, true);
    QVERIFY(!decoded.screenPicture.isNull());
    QCOMPARE(decoded.screenPicture.size(), QSize(32, 32));
    QCOMPARE(decoded.screenPicture.pixelColor(4, 3), picture.pixelColor(4, 3));
    QCOMPARE(SceneSnapshotCodec::encode(decoded), encoded);

    // Native frame carries screen bodies, the lit display and its picture.
    HostSceneTranslator translator;
    QVERIFY2(translator.updateSnapshot(encoded, &error), qPrintable(error));
    VrSettings settings;
    Preview3DSceneFrame frame = translator.buildFrame(
                QVector3D(0.0f, 0.0f, 1.6f), QVector3D(0.0f, 2.0f, 1.6f),
                QVector3D(0, 0, 1), qDegreesToRadians(70.0), QSize(160, 120), 1.0,
                settings, 0.0);
    QCOMPARE(frame.screens.size(), 1);
    QVERIFY(!frame.screenPicture.isNull());
    QVERIFY(!frame.props.isEmpty());
    QVERIFY(qAbs(frame.screens.first().part.width() - 1.0) < 1e-6);
    QVERIFY(frame.screens.first().part.height() < 1.0);

    // Picking and outline work for screens.
    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.25, 15, 0.25, true });
    interaction.setScene(scene);
    VrSelection picked;
    QVERIFY(interaction.pick(QVector3D(0.0f, 0.0f, 1.5f), QVector3D(0, 1, 0),
                             picked, false));
    QCOMPARE(picked.type, VrObjectType::Screen);
    QCOMPARE(picked.id, 5);
    QVector3D center, half;
    QQuaternion orientation;
    interaction.selectionOutline(picked, center, half, orientation);
    QVERIFY((center - screen.pos).length() < 1e-4f);
    QVERIFY(qAbs(half.x() - 1.6f) < 1e-4f);
    QVERIFY(qAbs(half.z() - 0.9f) < 1e-4f);

    // Screen property requests use the shared command vocabulary.
    EditRequestMessage req;
    QVERIFY(interaction.select(picked));
    QVERIFY(interaction.requestMoveScreen(5, QVector3D(1.0f, 2.0f, 1.5f)));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveScreen"));
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });
    QVERIFY(interaction.requestRotateScreen(5, 45.0));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("RotateScreen"));
    QCOMPARE(req.params.value("yawDeg").toDouble(), 45.0);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 9, QVariantMap() });
    QVERIFY(interaction.requestSetScreenProperties(5, QVariantMap{{"width", 4.0}}));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetScreenProperties"));
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 10, QVariantMap() });
    QVERIFY(interaction.requestSetScreensEnabled(false));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetScreensEnabled"));
    QCOMPARE(req.params.value("enabled").toBool(), false);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 11, QVariantMap() });

    // The screen tool previews a placement on the aimed surface and adds it.
    interaction.setScene(scene);
    interaction.setTool(VrTool::Screen);
    VrInputFrame toolFrame;
    toolFrame.trackingValid = true;
    toolFrame.dominant.valid = true;
    toolFrame.dominant.aimOrigin = QVector3D(1.0f, 1.0f, 3.0f);
    toolFrame.dominant.aimDirection = QVector3D(0, 0, -1);
    interaction.processInput(toolFrame);
    QVERIFY(interaction.preview().ghost.active);
    QVERIFY(interaction.preview().ghost.isScreen);
    toolFrame.dominant.triggerPressed = true;
    toolFrame.dominant.triggerDown = true;
    interaction.processInput(toolFrame);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("AddScreen"));
    const QVariantMap screenMap = req.params.value("screen").toMap();
    QVERIFY(screenMap.value("width").toDouble() > 0.0);
    QVERIFY(qAbs(screenMap.value("pos").value<QVector3D>().z() - 0.9f) < 0.01f);

    // Core commands are validated and undoable.
    Preview3DEditController controller;
    EditCommand cmd;
    cmd.type = CommandType::AddScreen;
    cmd.params["screen"] = screenMap;
    EditResult result = controller.apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QCOMPARE(controller.scene().screens.size(), 1);
    cmd = EditCommand();
    cmd.type = CommandType::MoveScreen;
    cmd.params = QVariantMap{{"id", controller.scene().screens.first().id},
                             {"pos", QVector3D(2, 3, 2)}};
    result = controller.apply(cmd);
    QVERIFY2(result.accepted, qPrintable(result.reason));
    QCOMPARE(controller.scene().screens.first().pos, QVector3D(2, 3, 2));
    QVERIFY(controller.undo().accepted);
    QVERIFY(controller.undo().accepted);
    QVERIFY(controller.scene().screens.isEmpty());

    // VR UI: screen tool + full screen menu with close button and floating button.
    VrHostUi ui;
    VrSelection screenSel;
    screenSel.type = VrObjectType::Screen;
    screenSel.id = 5;
    ui.update(settings, false, false, 0.2, screenSel, scene,
              {}, {}, {}, true, QStringLiteral("blend"), VrTool::Select, false);
    QVERIFY(ui.bottomBar().widget("tool_screen") != nullptr);
    QVERIFY(ui.bottomBar().widget("tool_screen")->enabled);
    QCOMPARE(ui.bottomBar().widget("tool_screen")->icon, VrIconType::Screen);
    QVERIFY(ui.floatingSettingsPanel().widget("selection_settings") != nullptr);
    QCOMPARE(ui.floatingSettingsPanel().widget("selection_settings")->icon, VrIconType::Cog);
    QVERIFY(ui.propertyPanel().widget("prop_close") != nullptr);
    QVERIFY(ui.propertyPanel().widget("prop_width") != nullptr);
    QVERIFY(ui.propertyPanel().widget("prop_height") != nullptr);
    QVERIFY(ui.propertyPanel().widget("prop_enabled") != nullptr);
    QVERIFY(ui.propertyPanel().widget("prop_yaw") != nullptr);
    QVERIFY(ui.propertyPanel().widget("prop_pitch") != nullptr);
    QVERIFY(!ui.propertyPanel().render().isNull());

    VrUiEvent ev;
    VrUiCommand cmdOut;
    ev.widgetId = "tool_screen";
    QVERIFY(ui.processEvent(ev, cmdOut));
    QCOMPARE(cmdOut.type, VrUiCommandType::ToolSelected);
    QCOMPARE(cmdOut.intValue, int(VrTool::Screen));
    ev.widgetId = "screens_enabled"; ev.boolValue = false;
    QVERIFY(ui.processEvent(ev, cmdOut));
    QCOMPARE(cmdOut.type, VrUiCommandType::ScreensEnabledChanged);
    ev.widgetId = "prop_width"; ev.value = 4.5;
    QVERIFY(ui.processEvent(ev, cmdOut));
    QCOMPARE(cmdOut.type, VrUiCommandType::ScreenPropertyChanged);
    ev.widgetId = "prop_close";
    QVERIFY(ui.processEvent(ev, cmdOut));
    QCOMPARE(cmdOut.type, VrUiCommandType::PropertiesClosed);
    ev.widgetId = "selection_settings"; ev.boolValue = true;
    QVERIFY(ui.processEvent(ev, cmdOut));
    QCOMPARE(cmdOut.type, VrUiCommandType::PropertiesToggled);
    QCOMPARE(ui.radialPanel().widget("screen_list")->items.size(), 1);
    QCOMPARE(ui.screenIdAt(0), 5);
}

void VrInteraction_Test::aimingDragAndGripRotationAllObjects()
{
    Preview3DScene scene = baseScene();
    FixturePlacement fixture;
    fixture.key = FixturePlacementKey{ 42, 0, 0 };
    fixture.name = "Par";
    fixture.typeName = "Par";
    fixture.modelName = "Model";
    fixture.placed = true;
    fixture.visible = true;
    fixture.pos = QVector3D(3.0f, 1.0f, 3.0f);
    fixture.size = QVector3D(0.3f, 0.3f, 0.3f);
    fixture.gelColor = QColor(255, 255, 255);
    scene.placements << fixture;
    ScreenDesc screen;
    screen.id = 5;
    screen.name = "Wall";
    screen.placed = true;
    screen.pos = QVector3D(0.0f, 3.0f, 1.5f);
    screen.width = 2.0;
    screen.height = 1.5;
    screen.yaw = 0.0;
    scene.screens << screen;

    VrInteraction interaction;
    interaction.setConfig(VrInteractionConfig{ 0.25, 15, 0.25, true });
    interaction.setScene(scene);
    EditRequestMessage req;

    auto pressTrigger = [&](const QVector3D &origin, const QVector3D &dir) {
        VrInputFrame f;
        f.trackingValid = true;
        f.dominant.valid = true;
        f.dominant.aimOrigin = origin;
        f.dominant.aimDirection = dir;
        f.dominant.triggerPressed = true;
        f.dominant.triggerDown = true;
        interaction.processInput(f);
        return f;
    };
    auto moveAim = [&](VrInputFrame f, const QVector3D &origin, const QVector3D &dir) {
        f.dominant.triggerPressed = false;
        f.dominant.triggerDown = true;
        f.dominant.aimOrigin = origin;
        f.dominant.aimDirection = dir;
        interaction.processInput(f);
    };
    auto releaseTrigger = [&](VrInputFrame f, const QVector3D &origin, const QVector3D &dir) {
        f.dominant.aimOrigin = origin;
        f.dominant.aimDirection = dir;
        f.dominant.triggerDown = false;
        f.dominant.triggerReleased = true;
        interaction.processInput(f);
    };

    // Truss: trigger + aiming moves with live preview.
    VrInputFrame f = pressTrigger(QVector3D(1.0f, 0.5f, 4.0f), QVector3D(0, 0, -1));
    QCOMPARE(interaction.preview().selected.type, VrObjectType::Truss);
    QVERIFY(interaction.preview().dragging);
    moveAim(f, QVector3D(2.0f, 0.75f, 4.0f), QVector3D(0, 0, -1));
    QVERIFY(interaction.preview().ghost.active);
    QVERIFY(qAbs(interaction.preview().ghost.pos.x() - 2.0f) < 0.01f);
    QVERIFY(qAbs(interaction.preview().ghost.pos.y() - 0.75f) < 0.01f);
    QVERIFY(qAbs(findTruss(interaction.scene(), 1).pos.x() - 1.0f) < 0.001f);
    releaseTrigger(f, QVector3D(2.0f, 0.75f, 4.0f), QVector3D(0, 0, -1));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveTruss"));
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 8, QVariantMap() });

    // Fixture: trigger + aiming moves with live preview.
    f = pressTrigger(QVector3D(3.0f, 1.0f, 4.0f), QVector3D(0, 0, -1));
    QCOMPARE(interaction.preview().selected.type, VrObjectType::Fixture);
    moveAim(f, QVector3D(3.5f, 1.25f, 4.0f), QVector3D(0, 0, -1));
    QVERIFY(interaction.preview().ghost.active);
    QVERIFY(qAbs(interaction.preview().ghost.pos.x() - 3.5f) < 0.01f);
    QVERIFY(qAbs(interaction.preview().ghost.pos.y() - 1.25f) < 0.01f);
    releaseTrigger(f, QVector3D(3.5f, 1.25f, 4.0f), QVector3D(0, 0, -1));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveFixture"));
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 9, QVariantMap() });

    // Screen: trigger + aiming moves with live preview.
    f = pressTrigger(QVector3D(0.0f, 2.0f, 1.5f), QVector3D(0, 1, 0));
    QCOMPARE(interaction.preview().selected.type, VrObjectType::Screen);
    moveAim(f, QVector3D(0.5f, 2.0f, 1.75f), QVector3D(0, 1, 0));
    QVERIFY(interaction.preview().ghost.active);
    QVERIFY(interaction.preview().ghost.isScreen);
    QVERIFY(qAbs(interaction.preview().ghost.pos.x() - 0.5f) < 0.01f);
    QVERIFY(qAbs(interaction.preview().ghost.pos.z() - 1.75f) < 0.01f);
    releaseTrigger(f, QVector3D(0.5f, 2.0f, 1.75f), QVector3D(0, 1, 0));
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("MoveScreen"));
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 10, QVariantMap() });

    // Truss: side trigger + aiming rotates with live preview (90 degree snaps).
    VrSelection trussSel;
    trussSel.type = VrObjectType::Truss;
    trussSel.id = 1;
    QVERIFY(interaction.select(trussSel));
    VrInputFrame grip;
    grip.trackingValid = true;
    grip.dominant.valid = true;
    grip.dominant.aimOrigin = QVector3D(1.0f, 0.0f, 3.0f);
    grip.dominant.aimDirection = QVector3D(0, 1, 0);
    grip.dominant.gripValid = true;
    grip.dominant.gripPos = QVector3D(1.0f, 0.5f, 3.5f);
    grip.dominant.gripPressed = true;
    grip.dominant.gripDown = true;
    interaction.processInput(grip);
    QVERIFY(interaction.preview().dragging);
    grip.dominant.gripPressed = false;
    grip.dominant.aimDirection = QVector3D(-1, 0, 0);
    interaction.processInput(grip);
    QCOMPARE(interaction.preview().drag, VrDragKind::RotateZ);
    QVERIFY(qAbs(interaction.preview().ghost.yaw - 90.0) < 0.01);
    grip.dominant.gripDown = false;
    grip.dominant.gripReleased = true;
    interaction.processInput(grip);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("RotateTruss"));
    QCOMPARE(req.params.value("yawDeg").toDouble(), 90.0);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 11, QVariantMap() });

    // Fixture: side trigger + aiming rotates and snaps to angleSnap.
    VrSelection fixtureSel;
    fixtureSel.type = VrObjectType::Fixture;
    fixtureSel.id = 42;
    QVERIFY(interaction.select(fixtureSel));
    grip = VrInputFrame();
    grip.trackingValid = true;
    grip.dominant.valid = true;
    grip.dominant.aimOrigin = QVector3D(3.0f, 0.0f, 3.0f);
    grip.dominant.aimDirection = QVector3D(0, 1, 0);
    grip.dominant.gripValid = true;
    grip.dominant.gripPos = QVector3D(3.0f, 1.0f, 3.5f);
    grip.dominant.gripPressed = true;
    grip.dominant.gripDown = true;
    interaction.processInput(grip);
    grip.dominant.gripPressed = false;
    grip.dominant.aimDirection = QVector3D(1, 1, 0).normalized();
    interaction.processInput(grip);
    const double fixtureYaw = interaction.preview().ghost.yaw;
    QVERIFY(qAbs(fixtureYaw + 45.0) < 0.01);
    grip.dominant.gripDown = false;
    grip.dominant.gripReleased = true;
    interaction.processInput(grip);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("SetFixture3DProperties"));
    QVERIFY(qAbs(req.params.value("properties").toMap().value("yaw").toDouble() + 45.0) < 0.01);
    interaction.deliverEditResult(EditResultMessage{ req.transactionId, true, 0, QString(), 12, QVariantMap() });

    // Screen: side trigger + aiming rotates.
    VrSelection screenSel;
    screenSel.type = VrObjectType::Screen;
    screenSel.id = 5;
    QVERIFY(interaction.select(screenSel));
    grip = VrInputFrame();
    grip.trackingValid = true;
    grip.dominant.valid = true;
    grip.dominant.aimOrigin = QVector3D(0.0f, 2.0f, 1.5f);
    grip.dominant.aimDirection = QVector3D(0, 1, 0);
    grip.dominant.gripValid = true;
    grip.dominant.gripPos = QVector3D(0.0f, 3.0f, 2.0f);
    grip.dominant.gripPressed = true;
    grip.dominant.gripDown = true;
    interaction.processInput(grip);
    grip.dominant.gripPressed = false;
    grip.dominant.aimDirection = QVector3D(1, 1, 0).normalized();
    interaction.processInput(grip);
    QVERIFY(qAbs(interaction.preview().ghost.yaw + 45.0) < 0.01);
    grip.dominant.gripDown = false;
    grip.dominant.gripReleased = true;
    interaction.processInput(grip);
    QVERIFY(interaction.takeRequest(req));
    QCOMPARE(req.commandType, QString("RotateScreen"));
    QCOMPARE(req.params.value("yawDeg").toDouble(), -45.0);
}

void VrInteraction_Test::trussJunctionAndJointGeometry()
{
    // A box junction is a clean connector cube whose faces are the truss
    // cross-section, with no criss-crossing braces converging on a tiny hub.
    const double ns = 0.15;
    QSet<int> allPorts;
    allPorts << 0 << 1 << 2;
    const QList<TrussSegmentData> junction = trussSegments(
                TrussType::Tee, TrussType::Box, 1.0, 0.3, 0.3, 0.5,
                QQuaternion(), QVector3D(0, 0, 3), allPorts, true);
    QCOMPARE(junction.size(), 12);
    for (const TrussSegmentData &seg : junction)
    {
        QVERIFY(seg.chord);
        auto isCorner = [ns](const QVector3D &p) {
            return qAbs(qAbs(p.x()) - ns) < 1e-4f &&
                   qAbs(qAbs(p.y()) - ns) < 1e-4f &&
                   qAbs(qAbs(p.z() - 3.0f) - ns) < 1e-4f;
        };
        QVERIFY(isCorner(seg.a));
        QVERIFY(isCorner(seg.b));
        QVERIFY(qAbs((seg.b - seg.a).length() - 2.0 * ns) < 1e-4);
    }

    // Linked straight truss ends no longer draw a duplicate end frame; the
    // coupler sleeve covers the meeting plane instead.
    QSet<int> bothEnds;
    bothEnds << 0 << 1;
    const QList<TrussSegmentData> straight = trussSegments(
                TrussType::Box, TrussType::Box, 4.0, 0.3, 0.3, 0.5,
                QQuaternion(), QVector3D(), bothEnds, true);
    QVERIFY(straight.size() < 44);
    for (const TrussSegmentData &seg : straight)
    {
        const bool startFrame = qAbs(seg.a.x() + 2.0f) < 1e-4f &&
                                qAbs(seg.b.x() + 2.0f) < 1e-4f;
        const bool endFrame = qAbs(seg.a.x() - 2.0f) < 1e-4f &&
                              qAbs(seg.b.x() - 2.0f) < 1e-4f;
        QVERIFY(!startFrame && !endFrame);
    }

    // The VR host builds the same connected pipe/coupler geometry as desktop.
    Preview3DScene scene;
    scene.room = RoomBounds{ -3, 3, -3, 3, -0.5, 4.0, 0, 0 };
    TrussPiece tee;
    tee.id = 1;
    tee.type = TrussType::Tee;
    tee.profile = TrussType::Box;
    tee.length = 1.0;
    tee.width = 0.3;
    tee.height = 0.3;
    tee.pos = QVector3D(0, 0, 3);
    scene.trusses << tee;
    TrussPiece left;
    left.id = 2;
    left.length = 2.0;
    left.width = 0.3;
    left.height = 0.3;
    left.pos = QVector3D(-1.15f, 0, 3);
    scene.trusses << left;
    TrussPiece right;
    right.id = 3;
    right.length = 2.0;
    right.width = 0.3;
    right.height = 0.3;
    right.pos = QVector3D(1.15f, 0, 3);
    scene.trusses << right;
    TrussLinkData l1;
    l1.a = 1; l1.aPort = 0; l1.b = 2; l1.bPort = 1;
    TrussLinkData l2;
    l2.a = 1; l2.aPort = 1; l2.b = 3; l2.bPort = 0;
    scene.links << l1 << l2;

    HostSceneTranslator translator;
    QString error;
    QVERIFY2(translator.updateSnapshot(SceneSnapshotCodec::encode(scene), &error),
             qPrintable(error));
    const Preview3DSceneFrame frame = translator.buildFrame(
                QVector3D(0, -4, 2), QVector3D(0, 0, 3), QVector3D(0, 0, 1),
                1.0, QSize(160, 120), 1.0, VrSettings(), 0.0);
    QCOMPARE(frame.trussConnectors.size(), 2);
    const Preview3DTrussConnectorSnapshot &c0 = frame.trussConnectors.at(0);
    QVERIFY((c0.pos - QVector3D(-0.15f, 0.0f, 3.0f)).length() < 1e-4f);
    QVERIFY((c0.direction - QVector3D(-1, 0, 0)).length() < 1e-4f);
    QVERIFY(c0.width > 0.3);
    QVERIFY(c0.height > 0.3);
    QVERIFY(c0.rotation.rotatedVector(QVector3D(1, 0, 0)).x() < -0.99f);
    const Preview3DTrussConnectorSnapshot &c1 = frame.trussConnectors.at(1);
    QVERIFY((c1.pos - QVector3D(0.15f, 0.0f, 3.0f)).length() < 1e-4f);
    QVERIFY((c1.direction - QVector3D(1, 0, 0)).length() < 1e-4f);

    // The junction itself contributes only its 12 cube edges; linked truss
    // ends contribute their remaining 24 segments each.
    QCOMPARE(frame.trussSegments.size(), 12 + 24 + 24);
}

void VrInteraction_Test::settingsTabsAndFpsTarget()
{
    // Generic VrPanel tabs switch pages, hide inactive widgets from hit
    // testing/rendering and preserve their selection across rebuilds.
    VrPanel panel(QStringLiteral("Tabbed"), 360);
    QCOMPARE(panel.addTab("tab_a", QStringLiteral("A")), 0);
    panel.addLabel(QStringLiteral("Page A"));
    panel.addButton("btn_a", QStringLiteral("Button A"));
    QCOMPARE(panel.addTab("tab_b", QStringLiteral("B")), 1);
    panel.addLabel(QStringLiteral("Page B"));
    panel.addButton("btn_b", QStringLiteral("Button B"));
    QCOMPARE(panel.tabCount(), 2);
    QCOMPARE(panel.currentTab(), 0);
    QCOMPARE(panel.currentTabId(), QStringLiteral("tab_a"));
    QCOMPARE(panel.widget("tab_a")->type, VrWidgetType::TabButton);
    QVERIFY(panel.widget("tab_a")->boolValue);
    QVERIFY(!panel.widget("tab_b")->boolValue);

    auto centerOf = [](const VrPanel &p, const QString &id, double &u, double &v) {
        const QRectF r = p.widgetRect(id);
        u = (r.left() + r.width() * 0.5) / p.width();
        v = (r.top() + r.height() * 0.5) / p.height();
    };
    double u = 0.0, v = 0.0;
    centerOf(panel, "tab_b", u, v);
    QVERIFY(panel.pointerPress(u, v));
    VrUiEvent tabEvent;
    QVERIFY(panel.pointerRelease(u, v, tabEvent));
    QVERIFY(tabEvent.changed);
    QCOMPARE(tabEvent.widgetId, QString("tab_b"));
    QCOMPARE(tabEvent.type, VrWidgetType::TabButton);
    QCOMPARE(panel.currentTab(), 1);
    QCOMPARE(panel.currentTabId(), QStringLiteral("tab_b"));

    VrPanel rebuilt(QStringLiteral("Tabbed"), 360);
    QVERIFY(!rebuilt.render().isNull());
    // Direct activate works too.
    tabEvent = VrUiEvent();
    QVERIFY(panel.activate("tab_a", tabEvent));
    QCOMPARE(panel.currentTab(), 0);

    // VR settings menu is tabbed and includes the FPS target selector.
    VrSettings settings;
    QCOMPARE(settings.fpsTarget, 60);
    VrHostUi ui;
    const Preview3DScene scene = baseScene();
    ui.update(settings, false, false, 0.2, VrSelection(), scene,
              { 42 }, { QStringLiteral("Fixture") }, { true },
              true, QStringLiteral("blend"));
    VrPanel &wrist = ui.wristPanel();
    QVERIFY(wrist.tabCount() >= 2);
    QCOMPARE(wrist.currentTabId(), QStringLiteral("tab_display"));
    QVERIFY(wrist.widget("tab_display") != nullptr);
    QVERIFY(wrist.widget("tab_comfort") != nullptr);
    QVERIFY(wrist.widget("tab_controls") != nullptr);
    QCOMPARE(wrist.widget("tab_comfort")->type, VrWidgetType::TabButton);
    QVERIFY(wrist.widget("fps_target") != nullptr);
    QCOMPARE(wrist.widget("fps_target")->type, VrWidgetType::Selector);
    QCOMPARE(wrist.widget("fps_target")->items,
             QStringList({ QStringLiteral("30"), QStringLiteral("60"),
                           QStringLiteral("90"), QStringLiteral("120"),
                           QStringLiteral("Unlimited") }));
    QCOMPARE(wrist.widget("fps_target")->selected, 1);
    QVERIFY(!wrist.render().isNull());

    VrUiEvent ev;
    VrUiCommand cmd;
    ev.widgetId = "fps_target";
    ev.type = VrWidgetType::Selector;
    ev.selected = 3;
    ev.value = 3;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::FpsTargetChanged);
    QCOMPARE(cmd.intValue, 3);

    ev = VrUiEvent();
    ev.widgetId = "tab_comfort";
    ev.type = VrWidgetType::TabButton;
    QVERIFY(ui.processEvent(ev, cmd));
    QCOMPARE(cmd.type, VrUiCommandType::SettingsTabChanged);

    // A rebuilt UI keeps the selected settings tab.
    wrist.setCurrentTabById("tab_controls");
    QCOMPARE(wrist.currentTabId(), QStringLiteral("tab_controls"));
    ui.update(settings, false, false, 0.2, VrSelection(), scene,
              { 42 }, { QStringLiteral("Fixture") }, { true },
              true, QStringLiteral("blend"));
    QCOMPARE(ui.wristPanel().currentTabId(), QStringLiteral("tab_controls"));

    // All five FPS target options map to the stored setting.
    VrSettings unlimited = settings;
    unlimited.fpsTarget = 0;
    ui.update(unlimited, false, false, 0.2, VrSelection(), scene,
              {}, {}, {}, true, QStringLiteral("blend"));
    QCOMPARE(ui.wristPanel().widget("fps_target")->selected, 4);
    VrSettings fps120 = settings;
    fps120.fpsTarget = 120;
    ui.update(fps120, false, false, 0.2, VrSelection(), scene,
              {}, {}, {}, true, QStringLiteral("blend"));
    QCOMPARE(ui.wristPanel().widget("fps_target")->selected, 3);
}

void VrInteraction_Test::handsAndControllerModelsRender()
{
    auto makeFrame = []() {
        VrOverlayFrame frame;
        // Look down at the hand/controller from above its palm plane so its
        // silhouette fills the frame deterministically.
        frame.eye = QVector3D(0, 0.52f, 1.9f);
        frame.forward = QVector3D(0, 0, -1);
        frame.right = QVector3D(1, 0, 0);
        frame.up = QVector3D(0, 1, 0);
        frame.fovY = qDegreesToRadians(90.0);
        frame.width = 400;
        frame.height = 300;
        return frame;
    };

    QImage background(400, 300, QImage::Format_RGBA8888);
    background.fill(QColor(8, 10, 14));

    // Synthetic tracked hand: all 26 OpenXR hand joints with a plausible pose.
    VrOverlayHand hand;
    hand.valid = true;
    hand.active = true;
    const QVector3D palm(0.0f, 0.52f, 1.6f);
    const QVector3D wrist(0.0f, 0.40f, 1.6f);
    const float fingerX[4] = { -0.024f, -0.008f, 0.008f, 0.024f };
    const float fingerLen[4] = { 0.095f, 0.105f, 0.098f, 0.082f };
    hand.joints.resize(26);
    for (int i = 0; i < 26; ++i)
    {
        hand.joints[i].valid = true;
        hand.joints[i].rot = QQuaternion();
        hand.joints[i].radius = 0.010f;
    }
    hand.joints[0].pos = palm;
    hand.joints[0].radius = 0.021f;
    hand.joints[1].pos = wrist;
    hand.joints[1].radius = 0.020f;
    hand.joints[2].pos = palm + QVector3D(-0.030f, 0.005f, -0.012f);
    hand.joints[3].pos = palm + QVector3D(-0.050f, 0.030f, -0.018f);
    hand.joints[4].pos = palm + QVector3D(-0.064f, 0.060f, -0.018f);
    hand.joints[5].pos = palm + QVector3D(-0.072f, 0.088f, -0.014f);
    for (int f = 0; f < 4; ++f)
    {
        const int base = 6 + f * 5;
        const float x = fingerX[f];
        const float len = fingerLen[f];
        hand.joints[base].pos = palm + QVector3D(x, 0.0f, 0.0f);
        hand.joints[base + 1].pos = palm + QVector3D(x, len * 0.45f, 0.0f);
        hand.joints[base + 2].pos = palm + QVector3D(x, len * 0.75f, -0.012f);
        hand.joints[base + 3].pos = palm + QVector3D(x, len * 0.93f, -0.025f);
        hand.joints[base + 4].pos = palm + QVector3D(x, len, -0.035f);
    }

    VrOverlayFrame handFrame = makeFrame();
    handFrame.hands[1] = hand;
    QImage handImage = background;
    paintVrOverlay(handImage, handFrame);
    int skinPixels = 0, nonBg = 0;
    for (int y = 0; y < handImage.height(); ++y)
        for (int x = 0; x < handImage.width(); ++x)
        {
            const QColor c = handImage.pixelColor(x, y);
            if (c != QColor(8, 10, 14)) ++nonBg;
            if (c.red() > 95 && c.red() > c.green() + 12 &&
                c.green() > c.blue() + 8)
                ++skinPixels;
        }
    QVERIFY2(skinPixels > 800, qPrintable(QString("skinPixels=%1 nonBg=%2").arg(skinPixels).arg(nonBg)));

    // A tracked hand also renders its pointing ray from the index fingertip.
    VrOverlayFrame handRayFrame = handFrame;
    VrOverlayHand &rh = handRayFrame.hands[1];
    rh.aimValid = true;
    rh.aimOrigin = palm + QVector3D(0.0f, 0.129f, 0.0f);
    rh.aimDirection = QVector3D(0, 1, 0);
    rh.hasRayEnd = true;
    rh.rayEnd = rh.aimOrigin + QVector3D(0.0f, 0.18f, 0.0f);
    rh.rayHit = true;
    rh.rayClickable = true;
    QImage handRayImage = background;
    paintVrOverlay(handRayImage, handRayFrame);
    int rayDiff = 0;
    for (int y = 0; y < handRayImage.height(); ++y)
        for (int x = 0; x < handRayImage.width(); ++x)
            if (handRayImage.pixel(x, y) != handImage.pixel(x, y))
                ++rayDiff;
    QVERIFY2(rayDiff > 60, qPrintable(QString("handRayDiff=%1").arg(rayDiff)));

    // Automatic selection: a tracked hand is displayed instead of the
    // controller model, and the controller is hidden while the hand is valid.
    VrOverlayFrame bothFrame = handFrame;
    VrOverlayController ctrl;
    ctrl.valid = true;
    ctrl.pos = palm;
    ctrl.rot = QQuaternion();
    ctrl.aimValid = true;
    ctrl.aimOrigin = palm;
    ctrl.aimDirection = QVector3D(0, 1, 0);
    bothFrame.controllers[1] = ctrl;
    QImage bothImage = background;
    paintVrOverlay(bothImage, bothFrame);
    QCOMPARE(bothImage, handImage);

    // The improved controller model draws a detailed solid model with
    // buttons/accents instead of the old blob.
    VrOverlayFrame controllerFrame = makeFrame();
    controllerFrame.controllers[1] = ctrl;
    controllerFrame.controllers[1].triggerDown = true;
    QImage controllerImage = background;
    paintVrOverlay(controllerImage, controllerFrame);
    int modelPixels = 0;
    int accentPixels = 0;
    int shellPixels = 0;
    int faceplatePixels = 0;
    for (int y = 0; y < controllerImage.height(); ++y)
        for (int x = 0; x < controllerImage.width(); ++x)
        {
            const QColor c = controllerImage.pixelColor(x, y);
            if (c != QColor(8, 10, 14))
                ++modelPixels;
            if (c.blue() > c.red() + 25 && c.blue() > 95)
                ++accentPixels;
            if (c.red() > 125 && c.green() > 130 && c.blue() > 135)
                ++shellPixels;
            if (c.red() > 16 && c.red() < 65 && c.green() < 70 && c.blue() < 80)
                ++faceplatePixels;
        }
    QVERIFY2(modelPixels > 1200, qPrintable(QString("modelPixels=%1").arg(modelPixels)));
    QVERIFY2(accentPixels > 20, qPrintable(QString("accentPixels=%1").arg(accentPixels)));
    QVERIFY2(shellPixels > 80, qPrintable(QString("shellPixels=%1").arg(shellPixels)));
    QVERIFY2(faceplatePixels > 80,
             qPrintable(QString("faceplatePixels=%1").arg(faceplatePixels)));

    // The left controller reuses the same scanned mesh mirrored on X, with
    // X/Y glyphs and the Menu icon instead of the right-hand labels.
    VrOverlayFrame leftFrame = makeFrame();
    leftFrame.controllers[0] = ctrl;
    QImage leftImage = background;
    paintVrOverlay(leftImage, leftFrame);
    int leftPixels = 0;
    int leftShellPixels = 0;
    int leftFaceplatePixels = 0;
    for (int y = 0; y < leftImage.height(); ++y)
        for (int x = 0; x < leftImage.width(); ++x)
        {
            const QColor c = leftImage.pixelColor(x, y);
            if (c != QColor(8, 10, 14))
                ++leftPixels;
            if (c.red() > 125 && c.green() > 130 && c.blue() > 135)
                ++leftShellPixels;
            if (c.red() > 16 && c.red() < 65 && c.green() < 70 && c.blue() < 80)
                ++leftFaceplatePixels;
        }
    QVERIFY2(leftPixels > 1200, qPrintable(QString("leftPixels=%1").arg(leftPixels)));
    QVERIFY2(leftShellPixels > 80,
             qPrintable(QString("leftShellPixels=%1").arg(leftShellPixels)));
    QVERIFY2(leftFaceplatePixels > 80,
             qPrintable(QString("leftFaceplatePixels=%1").arg(leftFaceplatePixels)));
    QVERIFY(leftImage != controllerImage);

    // Controller aim ray is still painted when no hand is tracked.
    controllerFrame.controllers[1].aimValid = true;
    QImage rayImage = background;
    paintVrOverlay(rayImage, controllerFrame);
    int rayPixels = 0;
    for (int y = 0; y < rayImage.height(); ++y)
        for (int x = 0; x < rayImage.width(); ++x)
        {
            const QColor c = rayImage.pixelColor(x, y);
            if (c.green() > c.red() + 35 && c.green() > 130)
                ++rayPixels;
        }
    QVERIFY2(rayPixels > 100, qPrintable(QString("rayPixels=%1").arg(rayPixels)));

    // From the back the white trigger lever and grip button dominate; only
    // the front faceplate and its controls are dark on a Touch Plus.
    VrOverlayFrame backFrame = makeFrame();
    VrOverlayController backCtrl = ctrl;
    backCtrl.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 1, 0), 180.0f);
    backCtrl.triggerDown = false;
    backFrame.controllers[1] = backCtrl;
    QImage backImage = background;
    paintVrOverlay(backImage, backFrame);
    int backWhitePixels = 0;
    int backDarkPixels = 0;
    for (int y = 0; y < backImage.height(); ++y)
        for (int x = 0; x < backImage.width(); ++x)
        {
            const QColor c = backImage.pixelColor(x, y);
            if (c == QColor(8, 10, 14))
                continue;
            if (c.red() > 120 && c.green() > 120 && c.blue() > 120)
                ++backWhitePixels;
            else if (c.red() < 80 && c.green() < 80 && c.blue() < 85)
                ++backDarkPixels;
        }
    QVERIFY2(backWhitePixels > 200,
             qPrintable(QString("backWhitePixels=%1").arg(backWhitePixels)));
    QVERIFY2(backDarkPixels < backWhitePixels / 4,
             qPrintable(QString("backDarkPixels=%1").arg(backDarkPixels)));
}

void VrInteraction_Test::vrSmoothAnimationPass()
{
    // Critically damped spring: converges, does not overshoot and settles.
    VrSmoothValue smooth;
    smooth.snap(0.0);
    smooth.setTarget(1.0);
    QVERIFY(!smooth.settled());
    double previous = smooth.value;
    int frames = 0;
    while (smooth.update(1.0 / 90.0, 0.12) && frames < 300)
    {
        QVERIFY(qIsFinite(smooth.value));
        QVERIFY(smooth.value >= previous - 1e-6);
        previous = smooth.value;
        ++frames;
    }
    QVERIFY2(frames > 5 && frames < 150, qPrintable(QString("frames=%1").arg(frames)));
    QVERIFY(qAbs(smooth.value - 1.0) < 1e-3);
    QVERIFY(smooth.settled());
    QVERIFY(!smooth.update(1.0 / 90.0, 0.12));
    smooth.setTarget(0.25);
    QVERIFY(smooth.update(1.0 / 90.0, 0.12));
    QVERIFY(smooth.value < 1.0 && smooth.value > 0.25);
    QCOMPARE(vrEaseOutCubic(0.0), 0.0);
    QCOMPARE(vrEaseOutCubic(1.0), 1.0);
    QVERIFY(vrEaseOutCubic(0.5) > 0.5);
    QCOMPARE(vrEaseInOutCubic(0.0), 0.0);
    QCOMPARE(vrEaseInOutCubic(1.0), 1.0);

    // Widget hover, press, toggle, slider and tab animations.
    VrPanel panel(QStringLiteral("Animated panel"), 420);
    panel.addToggle("toggle", QStringLiteral("Toggle"), false);
    panel.addSlider("slider", QStringLiteral("Slider"), 0.0, 0.0, 100.0, 10.0);
    panel.addTab("tab_a", QStringLiteral("A"));
    panel.addButton("a_button", QStringLiteral("A button"));
    panel.addTab("tab_b", QStringLiteral("B"));
    panel.addButton("b_button", QStringLiteral("B button"));
    QVERIFY(!panel.advanceAnimations(1.0 / 60.0));

    double u = 0.0, v = 0.0;
    uvOfWidget(panel, "toggle", u, v);
    panel.pointerMove(u, v);
    QVERIFY(panel.advanceAnimations(1.0 / 60.0));
    const double hoverEarly = panel.widget("toggle")->hoverAnim;
    QVERIFY2(hoverEarly > 0.0 && hoverEarly < 1.0,
             qPrintable(QString("hoverEarly=%1").arg(hoverEarly)));
    for (int i = 0; i < 60; ++i)
        panel.advanceAnimations(1.0 / 60.0);
    QVERIFY(panel.widget("toggle")->hoverAnim > 0.97);

    QVERIFY(panel.pointerPress(u, v));
    for (int i = 0; i < 3; ++i)
        panel.advanceAnimations(1.0 / 60.0);
    QVERIFY(panel.widget("toggle")->pressAnim > 0.1);
    VrUiEvent event;
    QVERIFY(panel.pointerRelease(u, v, event));
    QVERIFY(event.changed);
    QVERIFY(panel.widget("toggle")->boolValue);
    panel.advanceAnimations(1.0 / 60.0);
    const double toggleEarly = panel.widget("toggle")->toggleAnim;
    QVERIFY2(toggleEarly > 0.0 && toggleEarly < 1.0,
             qPrintable(QString("toggleEarly=%1").arg(toggleEarly)));
    for (int i = 0; i < 60; ++i)
        panel.advanceAnimations(1.0 / 60.0);
    QVERIFY(panel.widget("toggle")->toggleAnim > 0.97);
    QVERIFY(panel.widget("toggle")->pressAnim < 0.01);

    uvOfWidget(panel, "slider", u, v, 0.5, 0.75);
    QVERIFY(panel.pointerPress(u, v));
    panel.pointerMove(u, v);
    panel.advanceAnimations(1.0 / 60.0);
    const double valueEarly = panel.widget("slider")->valueAnim;
    QVERIFY2(valueEarly > 0.0 && valueEarly < 1.0,
             qPrintable(QString("valueEarly=%1").arg(valueEarly)));
    QVERIFY(panel.pointerRelease(u, v, event));
    panel.pointerMove(-1.0, -1.0);

    // Tab switching fades/slides the new content and glides the indicator.
    panel.setCurrentTab(1);
    QCOMPARE(panel.tabTransitionProgress(), 0.0);
    QVERIFY(panel.advanceAnimations(0.04));
    const double progress = panel.tabTransitionProgress();
    QVERIFY2(progress > 0.0 && progress < 1.0,
             qPrintable(QString("tabProgress=%1").arg(progress)));
    const QImage midTransition = panel.render(1.0);
    QVERIFY(!midTransition.isNull());
    int settleFrames = 0;
    while (panel.hasActiveAnimations() && settleFrames < 240)
    {
        panel.advanceAnimations(1.0 / 60.0);
        ++settleFrames;
    }
    QVERIFY2(settleFrames < 240, qPrintable(QString("settleFrames=%1").arg(settleFrames)));
    QCOMPARE(panel.tabTransitionProgress(), 1.0);
    QVERIFY(!panel.advanceAnimations(1.0 / 60.0));

    // Animation state survives a rebuild so hover/tool glows do not pop.
    VrPanel rebuild(QStringLiteral("Rebuild"), 320);
    rebuild.addButton("run", QStringLiteral("Run"));
    uvOfWidget(rebuild, "run", u, v);
    rebuild.pointerMove(u, v);
    for (int i = 0; i < 30; ++i)
        rebuild.advanceAnimations(1.0 / 60.0);
    QVERIFY(rebuild.widget("run")->hoverAnim > 0.9);
    rebuild.clear();
    rebuild.addButton("run", QStringLiteral("Run"));
    QVERIFY(rebuild.widget("run")->hoverAnim > 0.85);

    // Overlay: panel opacity blends smoothly and time drives animated accents.
    VrPanel panelForOverlay(QStringLiteral("Overlay"), 260);
    panelForOverlay.addButton("ok", QStringLiteral("OK"));
    VrOverlayFrame frame;
    frame.eye = QVector3D(0, 0, 1.6f);
    frame.forward = QVector3D(0, 1, 0);
    frame.right = QVector3D(-1, 0, 0);
    frame.up = QVector3D(0, 0, 1);
    frame.fovY = qDegreesToRadians(90.0);
    frame.width = 400;
    frame.height = 300;
    frame.modeBadge = QStringLiteral("DESIGN");
    frame.notice = QStringLiteral("Saved");
    VrOverlayPanel overlayPanel;
    overlayPanel.image = panelForOverlay.render(1.0);
    overlayPanel.transform.center = QVector3D(0, 2.0f, 1.6f);
    overlayPanel.transform.rotation = QQuaternion::fromAxes(
                QVector3D(1, 0, 0), QVector3D(0, 0, 1), QVector3D(0, -1, 0));
    overlayPanel.transform.widthMeters = 0.8;
    overlayPanel.transform.heightMeters = 0.5;
    overlayPanel.opacity = 1.0;
    frame.panels << overlayPanel;

    QImage opaque(400, 300, QImage::Format_RGB32);
    opaque.fill(Qt::black);
    paintVrOverlay(opaque, frame);
    frame.panels[0].opacity = 0.45;
    QImage faded(400, 300, QImage::Format_RGB32);
    faded.fill(Qt::black);
    paintVrOverlay(faded, frame);
    const QColor opaqueCenter = opaque.pixelColor(200, 150);
    const QColor fadedCenter = faded.pixelColor(200, 150);
    QVERIFY2(opaqueCenter != QColor(Qt::black), qPrintable(opaqueCenter.name()));
    QVERIFY2(fadedCenter.red() < opaqueCenter.red() &&
             fadedCenter.green() < opaqueCenter.green() &&
             fadedCenter.blue() < opaqueCenter.blue(),
             qPrintable(QString("opaque=%1 faded=%2")
                        .arg(opaqueCenter.name(), fadedCenter.name())));
    int opacityDiff = 0;
    for (int y = 0; y < opaque.height(); ++y)
        for (int x = 0; x < opaque.width(); ++x)
            if (opaque.pixel(x, y) != faded.pixel(x, y))
                ++opacityDiff;
    QVERIFY2(opacityDiff > 500, qPrintable(QString("opacityDiff=%1").arg(opacityDiff)));

    // Notice slide/fade and time-based selection/ghost pulse repaint.
    VrOverlayFrame noticeFrame = frame;
    noticeFrame.panels.clear();
    noticeFrame.noticeOpacity = 1.0;
    noticeFrame.noticeOffset = 0.0;
    QImage noticeFull(400, 300, QImage::Format_RGB32);
    noticeFull.fill(Qt::black);
    paintVrOverlay(noticeFull, noticeFrame);
    noticeFrame.noticeOpacity = 0.3;
    noticeFrame.noticeOffset = 14.0;
    QImage noticeFaded(400, 300, QImage::Format_RGB32);
    noticeFaded.fill(Qt::black);
    paintVrOverlay(noticeFaded, noticeFrame);
    int noticeDiff = 0;
    for (int y = 0; y < noticeFull.height(); ++y)
        for (int x = 0; x < noticeFull.width(); ++x)
            if (noticeFull.pixel(x, y) != noticeFaded.pixel(x, y))
                ++noticeDiff;
    QVERIFY2(noticeDiff > 30, qPrintable(QString("noticeDiff=%1").arg(noticeDiff)));

    VrOverlayFrame pulseFrame = noticeFrame;
    pulseFrame.notice.clear();
    pulseFrame.preview.ghost.active = true;
    pulseFrame.preview.ghost.isTruss = true;
    pulseFrame.preview.ghost.pos = QVector3D(0, 2.0f, 1.6f);
    pulseFrame.preview.ghost.length = 0.6f;
    pulseFrame.hasSelectionBounds = true;
    pulseFrame.selectionCenter = QVector3D(0, 2.0f, 1.6f);
    pulseFrame.selectionHalfExtents = QVector3D(0.2f, 0.2f, 0.2f);
    pulseFrame.preview.selected.type = VrObjectType::Truss;
    pulseFrame.preview.selected.id = 1;
    pulseFrame.timeSeconds = 0.0;
    QImage pulseA(400, 300, QImage::Format_RGB32);
    pulseA.fill(Qt::black);
    paintVrOverlay(pulseA, pulseFrame);
    pulseFrame.timeSeconds = 0.35;
    QImage pulseB(400, 300, QImage::Format_RGB32);
    pulseB.fill(Qt::black);
    paintVrOverlay(pulseB, pulseFrame);
    int pulseDiff = 0;
    for (int y = 0; y < pulseA.height(); ++y)
        for (int x = 0; x < pulseA.width(); ++x)
            if (pulseA.pixel(x, y) != pulseB.pixel(x, y))
                ++pulseDiff;
    QVERIFY2(pulseDiff > 40, qPrintable(QString("pulseDiff=%1").arg(pulseDiff)));
}
