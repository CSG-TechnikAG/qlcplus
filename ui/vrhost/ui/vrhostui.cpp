/*
  Q Light Controller Plus
  vrhostui.cpp
*/

#include <QtMath>

#include "vrhostui.h"
#include "scene/trussgeometry.h"
#include "scene/molleton.h"

namespace preview3d
{
namespace vr
{

bool intersectVrPanel(const VrPanelTransform &transform,
                      const QVector3D &rayOrigin, const QVector3D &rayDirection,
                      double &u, double &v, double &distance)
{
    const QVector3D normal = transform.rotation.rotatedVector(QVector3D(0, 0, 1)).normalized();
    const double denom = QVector3D::dotProduct(rayDirection, normal);
    if (qAbs(denom) < 1e-6f)
        return false;
    const double t = QVector3D::dotProduct(transform.center - rayOrigin, normal) / denom;
    if (t <= 0.01)
        return false;
    const QVector3D hit = rayOrigin + rayDirection.normalized() * float(t);
    const QVector3D local = transform.rotation.conjugated().rotatedVector(hit - transform.center);
    if (qAbs(double(local.x())) > transform.widthMeters * 0.5 ||
        qAbs(double(local.y())) > transform.heightMeters * 0.5)
        return false;
    u = double(local.x()) / transform.widthMeters + 0.5;
    v = 0.5 - double(local.y()) / transform.heightMeters;
    distance = t;
    return u >= 0.0 && u <= 1.0 && v >= 0.0 && v <= 1.0;
}

VrHostUi::VrHostUi()
    : m_wrist(VrPanel::tr("Settings"), 1100)
    , m_radial(VrPanel::tr("Tools"), 980)
    , m_property(VrPanel::tr("Properties"), 900)
    , m_bottomBar(QString(), 100)
    , m_modeSwitch(QString(), 310)
    , m_floatingSettings(QString(), 148)
{
    m_wrist.setFontScale(1.33);
    m_property.setFontScale(1.33);
    m_radial.setFontScale(1.12);
    m_bottomBar.setHorizontal(true);
    m_bottomBar.setHorizontalLayout(132, 124, 14, 8);
    m_modeSwitch.setHorizontal(true);
    m_modeSwitch.setPillBackground(true);
    m_modeSwitch.setHorizontalLayout(150, 54, 4, 2);
    m_floatingSettings.setHorizontal(true);
    m_floatingSettings.setHorizontalLayout(132, 124, 8, 8);
}

QList<VrPanel *> VrHostUi::panels()
{
    return QList<VrPanel *>{ &m_wrist, &m_radial, &m_property, &m_bottomBar,
                             &m_modeSwitch, &m_floatingSettings };
}

QList<const VrPanel *> VrHostUi::panels() const
{
    return QList<const VrPanel *>{ &m_wrist, &m_radial, &m_property, &m_bottomBar,
                                   &m_modeSwitch, &m_floatingSettings };
}

TrussPiece VrHostUi::currentTrussPrototype() const
{
    TrussPiece p;
    p.id = 0;
    p.type = m_trussType;
    p.profile = m_trussProfile;
    p.length = m_trussLength;
    p.width = 0.3;
    p.height = 0.3;
    p.bayLength = 0.5;
    p.pos = QVector3D(0, 0, 3.5);
    p.rot = QQuaternion();
    p.visible = true;
    p.color = QColor::fromHsv((int(m_trussType) * 37 + 200) % 360, 80, 200);
    return p;
}

void VrHostUi::buildPropertyPanel(const VrInteractionPreview &preview,
                                  const Preview3DScene &scene, bool operateMode)
{
    m_property.clear();
    const VrSelection &sel = preview.selected;
    if (!sel.isValid())
    {
        m_property.setTitle(VrPanel::tr("Properties"));
        m_property.addLabel(VrPanel::tr("Select a truss, fixture or screen to edit its properties."));
        return;
    }
    const bool isTruss = (sel.type == VrObjectType::Truss ||
                          sel.type == VrObjectType::TrussPort);
    const QString disabledReason = VrPanel::tr("Editing is disabled in Operate mode");
    if (isTruss)
    {
        const TrussPiece *t = nullptr;
        for (const TrussPiece &candidate : scene.trusses)
            if (candidate.id == sel.id) { t = &candidate; break; }
        if (t == nullptr)
        {
            m_property.setTitle(VrPanel::tr("Truss properties"));
            m_property.addLabel(VrPanel::tr("Truss no longer exists."));
            m_property.addButton("prop_close", VrPanel::tr("Close"));
            return;
        }
        m_property.setTitle(VrPanel::tr("Truss properties"));
        m_property.addLabel(VrPanel::tr("Truss %1 - %2 / %3")
                            .arg(t->id)
                            .arg(trussTypeName(t->type), trussTypeName(t->profile)));
        const QVector3D fwd = t->rot.rotatedVector(QVector3D(0, 1, 0));
        const double yaw = qRadiansToDegrees(qAtan2(-double(fwd.x()), double(fwd.y())));
        QStringList typeItems;
        for (TrussType type : trussTypes())
            typeItems << trussTypeName(type);
        const int typeIndex = typeItems.indexOf(trussTypeName(t->type));
        const QStringList profileItems{ trussTypeName(TrussType::Box),
                                        trussTypeName(TrussType::Triangle),
                                        trussTypeName(TrussType::Ladder) };
        const int profileIndex = t->profile == TrussType::Triangle ? 1 :
                                 (t->profile == TrussType::Ladder ? 2 : 0);
        m_property.beginColumns(2, 28);
        m_property.setColumn(0);
        m_property.addStepper("prop_x", VrPanel::tr("X"), t->pos.x(), -50, 50, 0.25, !operateMode, disabledReason);
        m_property.addStepper("prop_y", VrPanel::tr("Y"), t->pos.y(), -50, 50, 0.25, !operateMode, disabledReason);
        m_property.addStepper("prop_z", VrPanel::tr("Z"), t->pos.z(), -5, 30, 0.25, !operateMode, disabledReason);
        m_property.addStepper("prop_yaw", VrPanel::tr("Yaw"), yaw, -180, 180, 90, !operateMode, disabledReason);
        m_property.addStepper("prop_length", VrPanel::tr("Length"), t->length, 0.5, 20, 0.5, !operateMode, disabledReason);
        m_property.addStepper("prop_width", VrPanel::tr("Width"), t->width, 0.1, 2.0, 0.05, !operateMode, disabledReason);
        m_property.addStepper("prop_height", VrPanel::tr("Height"), t->height, 0.1, 2.0, 0.05, !operateMode, disabledReason);
        m_property.addStepper("prop_bay_length", VrPanel::tr("Bay length"), t->bayLength, 0.1, 2.0, 0.05, !operateMode, disabledReason);
        m_property.setColumn(1);
        m_property.addSelector("prop_type", VrPanel::tr("Type"), typeItems,
                               qMax(0, typeIndex), !operateMode, disabledReason);
        m_property.addSelector("prop_profile", VrPanel::tr("Profile"), profileItems,
                               profileIndex, !operateMode, disabledReason);
        m_property.addToggle("prop_visible", VrPanel::tr("Visible"), t->visible, !operateMode, disabledReason);
        m_property.addSwatch("prop_color", VrPanel::tr("Color"), t->color, !operateMode);
        m_property.addButton("prop_place_floor", VrPanel::tr("Place on floor"), !operateMode, disabledReason);
        if (sel.type == VrObjectType::TrussPort)
            m_property.addButton("prop_unlink", VrPanel::tr("Unlink port"), !operateMode, disabledReason);
        m_property.addButton("prop_delete", VrPanel::tr("Delete truss"), !operateMode, disabledReason);
        m_property.addButton("prop_close", VrPanel::tr("Close"));
        m_property.endColumns();
        return;
    }
    if (sel.type == VrObjectType::Fixture)
    {
        const FixturePlacement *p = nullptr;
        const int linked = (sel.subPart >> 16) & 0xffff;
        const int head = sel.subPart & 0xffff;
        for (const FixturePlacement &candidate : scene.placements)
            if (candidate.key.fixtureId == quint32(sel.id) &&
                candidate.key.headIndex == head && candidate.key.linkedIndex == linked)
            { p = &candidate; break; }
        if (p == nullptr)
        {
            for (const FixturePlacement &candidate : scene.placements)
                if (candidate.key.fixtureId == quint32(sel.id)) { p = &candidate; break; }
        }
        if (p == nullptr)
        {
            m_property.setTitle(VrPanel::tr("Fixture properties"));
            m_property.addLabel(VrPanel::tr("Fixture no longer exists."));
            m_property.addButton("prop_close", VrPanel::tr("Close"));
            return;
        }
        m_property.setTitle(VrPanel::tr("Fixture properties"));
        m_property.addLabel(VrPanel::tr("Fixture: %1").arg(p->name.isEmpty()
                                                            ? QString::number(p->key.fixtureId)
                                                            : p->name));
        m_property.addLabel(VrPanel::tr("Type: %1   Model: %2   Patch: fixture #%3 (read-only)")
                            .arg(p->typeName, p->modelName).arg(p->key.fixtureId));
        m_property.beginColumns(2, 28);
        m_property.setColumn(0);
        m_property.addStepper("prop_x", VrPanel::tr("X"), p->pos.x(), -50, 50, 0.1, !operateMode, disabledReason);
        m_property.addStepper("prop_y", VrPanel::tr("Y"), p->pos.y(), -50, 50, 0.1, !operateMode, disabledReason);
        m_property.addStepper("prop_z", VrPanel::tr("Z"), p->pos.z(), -5, 30, 0.1, !operateMode, disabledReason);
        m_property.addStepper("prop_yaw", VrPanel::tr("Yaw"), p->yaw, -180, 180, 15, !operateMode, disabledReason);
        m_property.addStepper("prop_pitch", VrPanel::tr("Pitch"), p->pitch, -90, 90, 5, !operateMode, disabledReason);
        m_property.setColumn(1);
        m_property.addToggle("prop_visible", VrPanel::tr("Visible"), p->visible, !operateMode, disabledReason);
        m_property.addSwatch("prop_color", VrPanel::tr("Gel color"), p->gelColor, !operateMode);
        m_property.addButton("prop_delete", VrPanel::tr("Remove from 3D/Monitor (patch is kept)"),
                             !operateMode, disabledReason);
        m_property.addButton("prop_close", VrPanel::tr("Close"));
        m_property.endColumns();
        return;
    }
    if (sel.type == VrObjectType::Screen)
    {
        const ScreenDesc *screen = nullptr;
        for (const ScreenDesc &candidate : scene.screens)
            if (candidate.id == sel.id) { screen = &candidate; break; }
        if (screen == nullptr)
        {
            m_property.setTitle(VrPanel::tr("Screen properties"));
            m_property.addLabel(VrPanel::tr("Screen no longer exists."));
            m_property.addButton("prop_close", VrPanel::tr("Close"));
            return;
        }
        m_property.setTitle(VrPanel::tr("Screen properties"));
        m_property.addLabel(VrPanel::tr("Screen: %1").arg(screen->name.isEmpty()
                                                           ? QString::number(screen->id)
                                                           : screen->name));
        const QStringList typeItems{ VrPanel::tr("Projection"), VrPanel::tr("LED wall"),
                                     VrPanel::tr("TV"), VrPanel::tr("Mapped object"),
                                     VrPanel::tr("DJ monitor") };
        const QStringList roleItems{ VrPanel::tr("Main picture"), VrPanel::tr("Side screen"),
                                     VrPanel::tr("Calm background"), VrPanel::tr("Accents"),
                                     VrPanel::tr("DJ monitor") };
        m_property.beginColumns(2, 28);
        m_property.setColumn(0);
        m_property.addStepper("prop_x", VrPanel::tr("X"), screen->pos.x(), -100, 100, 0.1, !operateMode, disabledReason);
        m_property.addStepper("prop_y", VrPanel::tr("Y"), screen->pos.y(), -100, 100, 0.1, !operateMode, disabledReason);
        m_property.addStepper("prop_z", VrPanel::tr("Height"), screen->pos.z(), -100, 100, 0.1, !operateMode, disabledReason);
        m_property.addStepper("prop_yaw", VrPanel::tr("Yaw"), screen->yaw, -180, 180, 5, !operateMode, disabledReason);
        m_property.addStepper("prop_pitch", VrPanel::tr("Pitch"), screen->pitch, -90, 90, 5, !operateMode, disabledReason);
        m_property.addStepper("prop_width", VrPanel::tr("Width"), screen->width, 0.05, 100, 0.1, !operateMode, disabledReason);
        m_property.addStepper("prop_height", VrPanel::tr("Height size"), screen->height, 0.05, 100, 0.1, !operateMode, disabledReason);
        m_property.setColumn(1);
        m_property.addSelector("prop_type", VrPanel::tr("Kind"), typeItems,
                               qBound(0, screen->type, typeItems.size() - 1),
                               !operateMode, disabledReason);
        m_property.addSelector("prop_role", VrPanel::tr("Task"), roleItems,
                               qBound(0, screen->role, roleItems.size() - 1),
                               !operateMode, disabledReason);
        m_property.addToggle("prop_enabled", VrPanel::tr("Switched on"), screen->enabled,
                             !operateMode, disabledReason);
        m_property.addStepper("prop_distance", VrPanel::tr("Farthest viewer"), screen->maxDistance,
                              0.5, 500, 1.0, !operateMode, disabledReason);
        m_property.addStepper("prop_latency", VrPanel::tr("Delay"), screen->latencyMs,
                              0, 500, 5.0, !operateMode, disabledReason);
        m_property.addStepper("prop_output", VrPanel::tr("Brightness %"), screen->maxOutput * 100.0,
                              5, 100, 5.0, !operateMode, disabledReason);
        m_property.addButton("prop_delete", VrPanel::tr("Delete screen"), !operateMode, disabledReason);
        m_property.addButton("prop_close", VrPanel::tr("Close"));
        m_property.endColumns();
        return;
    }
    m_property.setTitle(VrPanel::tr("Properties"));
    m_property.addLabel(VrPanel::tr("Unsupported selection."));
    m_property.addButton("prop_close", VrPanel::tr("Close"));
}

void VrHostUi::setTrussParam(const QString &param, int index, double value)
{
    if (param == "type")
    {
        const QList<TrussType> types = trussTypes();
        if (index >= 0 && index < types.size())
            m_trussType = types.at(index);
    }
    else if (param == "profile")
    {
        if (index == 1) m_trussProfile = TrussType::Triangle;
        else if (index == 2) m_trussProfile = TrussType::Ladder;
        else m_trussProfile = TrussType::Box;
    }
    else if (param == "length")
    {
        m_trussLength = qBound(0.5, value, 12.0);
    }
}

quint32 VrHostUi::fixtureIdAt(int index) const
{
    return (index >= 0 && index < m_fixtureIds.size()) ? m_fixtureIds.at(index) : 0;
}

bool VrHostUi::fixtureIsPlaced(int index) const
{
    return (index >= 0 && index < m_fixturePlaced.size()) ? m_fixturePlaced.at(index) : false;
}

int VrHostUi::screenIdAt(int index) const
{
    return (index >= 0 && index < m_screenIds.size()) ? m_screenIds.at(index) : 0;
}

bool VrHostUi::screenIsPlaced(int index) const
{
    return (index >= 0 && index < m_screenPlaced.size()) ? m_screenPlaced.at(index) : false;
}

void VrHostUi::update(const VrSettings &settings, bool operateMode, bool livePreview,
                      double ambient, const VrSelection &selection,
                      const Preview3DScene &scene,
                      const QList<quint32> &fixtureIds,
                      const QStringList &fixtureNames,
                      const QList<bool> &fixturePlaced,
                      bool passthroughAvailable, const QString &passthroughExplanation,
                      VrTool currentTool, bool settingsOpen)
{
    m_settings = settings;
    m_fixtureIds = fixtureIds;
    m_fixturePlaced = fixturePlaced;
    m_screenIds.clear();
    m_screenPlaced.clear();
    for (const ScreenDesc &screen : scene.screens)
    {
        m_screenIds << screen.id;
        m_screenPlaced << screen.placed;
    }
    m_scene = scene;
    m_operate = operateMode;
    m_selection = selection;
    m_modeBadge = operateMode ? VrPanel::tr("OPERATE - view only")
                              : (livePreview ? VrPanel::tr("DESIGN - Live preview")
                                             : VrPanel::tr("DESIGN"));
    m_wrist.clear();
    m_wrist.addTab(QStringLiteral("tab_display"), VrPanel::tr("Display"));
    m_wrist.addLabel(VrPanel::tr("Mode: %1").arg(m_modeBadge));
    if (operateMode)
        m_wrist.addLabel(VrPanel::tr("Operate mode - editing disabled; switch to Design to edit."));
    m_wrist.beginColumns(2, 28);
    m_wrist.setColumn(0);
    m_wrist.addToggle("live_preview", VrPanel::tr("Live preview (Design)"), livePreview, true);
    m_wrist.addToggle("show_beams", VrPanel::tr("Show beams"), settings.showBeams);
    m_wrist.setColumn(1);
    m_wrist.addSlider("ambient", VrPanel::tr("Ambient light"), ambient * 100.0,
                      0.0, 100.0, 5.0, true);
    m_wrist.addSlider("passthrough", VrPanel::tr("Passthrough blend"),
                      settings.passthroughBlend * 100.0, 0.0, 100.0, 5.0,
                      passthroughAvailable, passthroughExplanation);
    if (!passthroughAvailable)
        m_wrist.addLabel(passthroughExplanation);
    QStringList fpsItems{ QStringLiteral("30"), QStringLiteral("60"),
                          QStringLiteral("90"), QStringLiteral("120"),
                          VrPanel::tr("Unlimited") };
    const int fpsSel = settings.fpsTarget == 30 ? 0 :
                       (settings.fpsTarget == 90 ? 2 :
                        (settings.fpsTarget == 120 ? 3 :
                         (settings.fpsTarget == 0 ? 4 : 1)));
    m_wrist.addSelector("fps_target", VrPanel::tr("FPS target"), fpsItems, fpsSel);
    QStringList tierItems{ VrPanel::tr("Auto"), QStringLiteral("RT-HW"),
                           QStringLiteral("RT-Reduced"), QStringLiteral("Raster") };
    int tierSel = settings.qualityTier == QStringLiteral("rt-hw") ? 1 :
                  (settings.qualityTier == QStringLiteral("rt-reduced") ? 2 :
                   (settings.qualityTier == QStringLiteral("raster") ? 3 : 0));
    m_wrist.addSelector("quality_tier", VrPanel::tr("Quality tier"), tierItems, tierSel);
    m_wrist.endColumns();

    m_wrist.addTab(QStringLiteral("tab_comfort"), VrPanel::tr("Comfort"));
    m_wrist.beginColumns(2, 28);
    m_wrist.setColumn(0);
    m_wrist.addToggle("left_handed", VrPanel::tr("Left-handed controls"), settings.leftHanded);
    m_wrist.addToggle("vignette", VrPanel::tr("Comfort vignette"), settings.comfortVignette);
    m_wrist.addToggle("seated", VrPanel::tr("Seated mode"), settings.seatedMode);
    m_wrist.setColumn(1);
    m_wrist.addToggle("haptics", VrPanel::tr("Controller haptics"), settings.haptics);
    m_wrist.addToggle("free_look", VrPanel::tr("Free look (yaw + pitch)"), settings.freeLook);
    m_wrist.endColumns();

    m_wrist.addTab(QStringLiteral("tab_controls"), VrPanel::tr("Controls"));
    m_wrist.beginColumns(2, 28);
    m_wrist.setColumn(0);
    QStringList gridItems{ VrPanel::tr("0.1 m"), VrPanel::tr("0.25 m"), VrPanel::tr("0.5 m") };
    int gridSel = settings.gridSnap < 0.2 ? 0 : (settings.gridSnap < 0.4 ? 1 : 2);
    m_wrist.addSelector("snap_grid", VrPanel::tr("Grid snap"), gridItems, gridSel);
    m_wrist.setColumn(1);
    QStringList angleItems{ VrPanel::tr("5°"), VrPanel::tr("15°"), VrPanel::tr("45°") };
    int angleSel = settings.angleSnap <= 5 ? 0 : (settings.angleSnap <= 15 ? 1 : 2);
    m_wrist.addSelector("snap_angle", VrPanel::tr("Angle snap"), angleItems, angleSel);
    m_wrist.endColumns();

    int fixtureSelection = 0;
    if (const VrWidget *oldFixtureList = m_radial.widget("fixture_list"))
        fixtureSelection = oldFixtureList->selected;
    if (fixtureSelection < 0 || fixtureSelection >= fixtureIds.size() ||
        fixtureSelection >= fixtureNames.size())
        fixtureSelection = 0;
    int screenSelection = 0;
    if (const VrWidget *oldScreenList = m_radial.widget("screen_list"))
        screenSelection = oldScreenList->selected;
    if (screenSelection < 0 || screenSelection >= scene.screens.size())
        screenSelection = 0;

    m_radial.clear();
    m_radial.addLabel(VrPanel::tr("Mode: %1").arg(m_modeBadge));
    // Left what one builds with trusses, right fixtures and displays.
    m_radial.beginColumns(2, 28);
    m_radial.setColumn(0);
    QStringList typeItems;
    for (TrussType type : trussTypes())
        typeItems << trussTypeName(type);
    m_radial.addList("truss_type", VrPanel::tr("Truss type"), typeItems, int(m_trussType));
    m_radial.addList("truss_profile", VrPanel::tr("Truss profile"),
                     QStringList{ trussTypeName(TrussType::Box),
                                  trussTypeName(TrussType::Triangle),
                                  trussTypeName(TrussType::Ladder) },
                     m_trussProfile == TrussType::Triangle ? 1 :
                     (m_trussProfile == TrussType::Ladder ? 2 : 0));
    m_radial.addStepper("truss_length", VrPanel::tr("Length"), m_trussLength,
                        0.5, 12.0, 0.5, !operateMode,
                        VrPanel::tr("Editing is disabled in Operate mode"));
    m_radial.addButton("tool_truss", VrPanel::tr("Create truss"), !operateMode,
                       VrPanel::tr("Editing is disabled in Operate mode"));
    const bool hasFixtures = !fixtureIds.isEmpty() && !fixtureNames.isEmpty();
    m_radial.addButton("undo", VrPanel::tr("Undo"), !operateMode);
    m_radial.addButton("redo", VrPanel::tr("Redo"), !operateMode);
    m_radial.setColumn(1);
    m_radial.addButton("toggle_settings", VrPanel::tr("VR settings"));
    // A long list would make the whole panel so high that it has to shrink until
    // nobody can read it: many entries are paged through with arrows instead.
    auto addChoice = [this](const QString &id, const QString &label, const QStringList &items,
                            int selected, bool enabled, const QString &reason) {
        if (items.size() > 6)
            m_radial.addSelector(id, QStringLiteral("%1 (%2)").arg(label).arg(items.size()), items, selected, enabled, reason);
        else
            m_radial.addList(id, label, items, selected, enabled, reason);
    };
    addChoice("fixture_list", VrPanel::tr("Fixtures"),
              fixtureNames, fixtureSelection, !operateMode && hasFixtures,
              operateMode ? VrPanel::tr("Editing is disabled in Operate mode")
                          : VrPanel::tr("No fixtures in project"));
    m_radial.addButton("tool_fixture", VrPanel::tr("Place / select fixture"),
                       !operateMode && hasFixtures,
                       operateMode ? VrPanel::tr("Editing is disabled in Operate mode")
                                   : VrPanel::tr("No fixtures in project"));
    const QStringList screenNames = [&scene]() {
        QStringList names;
        for (const ScreenDesc &screen : scene.screens)
            names << (screen.name.isEmpty() ? VrPanel::tr("Screen %1").arg(screen.id)
                                            : screen.name);
        return names;
    }();
    m_radial.addToggle("screens_enabled", VrPanel::tr("Show visuals on screens"),
                       scene.screensEnabled, !operateMode,
                       VrPanel::tr("Editing is disabled in Operate mode"));
    addChoice("screen_list", VrPanel::tr("Screens"), screenNames,
              screenSelection, !operateMode && !screenNames.isEmpty(),
              operateMode ? VrPanel::tr("Editing is disabled in Operate mode")
                          : VrPanel::tr("No screens yet"));
    m_radial.addButton("tool_screen", VrPanel::tr("Add / place screen"), !operateMode,
                       VrPanel::tr("Editing is disabled in Operate mode"));
    const bool hasMolleton = !detectMolletonSurfaces(scene).isEmpty();
    m_radial.addButton("tool_molleton", VrPanel::tr("Molleton walls"),
                       !operateMode && hasMolleton,
                       operateMode ? VrPanel::tr("Editing is disabled in Operate mode")
                                   : VrPanel::tr("No truss stage surfaces detected"));
    m_radial.addButton("recenter", VrPanel::tr("Recenter VR"));
    m_radial.endColumns();
    if (scene.environment.mode == EnvironmentMode::Imported)
    {
        m_radial.addLabel(VrPanel::tr("Environment: %1").arg(scene.environment.name));
        m_radial.addStepper("env_offset_x", VrPanel::tr("Offset X"),
                            scene.environment.offset.x(), -250.0, 250.0, 0.1,
                            !operateMode, VrPanel::tr("Editing is disabled in Operate mode"));
        m_radial.addStepper("env_offset_y", VrPanel::tr("Offset Y"),
                            scene.environment.offset.y(), -250.0, 250.0, 0.1,
                            !operateMode, VrPanel::tr("Editing is disabled in Operate mode"));
        m_radial.addStepper("env_offset_z", VrPanel::tr("Offset Z"),
                            scene.environment.offset.z(), -50.0, 100.0, 0.1,
                            !operateMode, VrPanel::tr("Editing is disabled in Operate mode"));
        m_radial.addStepper("env_yaw", VrPanel::tr("Yaw"),
                            scene.environment.yaw, -180.0, 180.0, 5.0,
                            !operateMode, VrPanel::tr("Editing is disabled in Operate mode"));
        m_radial.addButton("env_recenter", VrPanel::tr("Reset environment alignment"),
                           !operateMode, VrPanel::tr("Editing is disabled in Operate mode"));
        m_radial.addButton("align_env", VrPanel::tr("Align environment (two corners)"),
                           !operateMode, VrPanel::tr("Editing is disabled in Operate mode"));
    }

    // Persistent bottom toolbar: tool modes plus a cog to toggle settings.
    m_bottomBar.clear();
    const QString editReason = VrPanel::tr("Editing is disabled in Operate mode");
    m_bottomBar.addIconButton("tool_select", VrPanel::tr("Select"), VrIconType::Select,
                              true, currentTool == VrTool::Select);
    m_bottomBar.addIconButton("tool_truss", VrPanel::tr("Truss"), VrIconType::Truss,
                              !operateMode, currentTool == VrTool::CreateTruss, editReason);
    m_bottomBar.addIconButton("tool_link", VrPanel::tr("Link"), VrIconType::Link,
                              !operateMode, currentTool == VrTool::Link, editReason);
    const bool fixturesAvailable = !operateMode && hasFixtures;
    m_bottomBar.addIconButton("tool_fixture", VrPanel::tr("Fixture"), VrIconType::Fixture,
                              fixturesAvailable, currentTool == VrTool::PlaceFixture,
                              operateMode ? editReason : VrPanel::tr("No fixtures in project"));
    m_bottomBar.addIconButton("tool_screen", VrPanel::tr("Screens"), VrIconType::Screen,
                              !operateMode, currentTool == VrTool::Screen, editReason);
    m_bottomBar.addIconButton("tool_molleton", VrPanel::tr("Molleton"), VrIconType::Molleton,
                              !operateMode && hasMolleton,
                              currentTool == VrTool::Molleton,
                              operateMode ? editReason
                                          : VrPanel::tr("No truss stage surfaces detected"));
    if (scene.environment.mode == EnvironmentMode::Imported)
        m_bottomBar.addIconButton("tool_align", VrPanel::tr("Align"), VrIconType::Align,
                                  !operateMode, currentTool == VrTool::AlignEnvironment, editReason);
    m_bottomBar.addIconButton("toggle_settings", VrPanel::tr("Settings"), VrIconType::Cog,
                              true, settingsOpen);

    m_floatingSettings.clear();
    m_floatingSettings.addIconButton("selection_settings", VrPanel::tr("Settings"),
                                     VrIconType::Cog, selection.isValid());

    m_modeSwitch.clear();
    m_modeSwitch.addModeButton("mode_design", VrPanel::tr("Design"),
                               VrIconType::Design, !operateMode);
    m_modeSwitch.addModeButton("mode_operate", VrPanel::tr("Operate"),
                               VrIconType::Operate, operateMode);

    VrInteractionPreview preview;
    preview.selected = selection;
    preview.operateMode = operateMode;
    buildPropertyPanel(preview, m_scene, operateMode);
}

bool VrHostUi::processEvent(const VrUiEvent &event, VrUiCommand &command) const
{
    command = VrUiCommand();
    command.widgetId = event.widgetId;
    command.boolValue = event.boolValue;
    command.value = event.value;
    command.intValue = event.selected;
    if (event.widgetId == "live_preview")
        command.type = VrUiCommandType::LivePreviewToggled;
    else if (event.widgetId == "ambient")
        command.type = VrUiCommandType::AmbientChanged;
    else if (event.widgetId == "passthrough")
        command.type = VrUiCommandType::PassthroughChanged;
    else if (event.widgetId == "undo")
        command.type = VrUiCommandType::Undo;
    else if (event.widgetId == "redo")
        command.type = VrUiCommandType::Redo;
    else if (event.widgetId == "recenter")
        command.type = VrUiCommandType::Recenter;
    else if (event.widgetId == "delete" || event.widgetId == "prop_delete")
        command.type = VrUiCommandType::DeleteSelection;
    else if (event.widgetId == "tool_select")
    {
        command.type = VrUiCommandType::ToolSelected;
        command.intValue = int(VrTool::Select);
    }
    else if (event.widgetId == "tool_truss")
    {
        command.type = VrUiCommandType::ToolSelected;
        command.intValue = int(VrTool::CreateTruss);
    }
    else if (event.widgetId == "tool_link")
    {
        command.type = VrUiCommandType::ToolSelected;
        command.intValue = int(VrTool::Link);
    }
    else if (event.widgetId == "tool_fixture")
    {
        command.type = VrUiCommandType::ToolSelected;
        command.intValue = int(VrTool::PlaceFixture);
    }
    else if (event.widgetId == "tool_molleton")
    {
        command.type = VrUiCommandType::ToolSelected;
        command.intValue = int(VrTool::Molleton);
    }
    else if (event.widgetId == "tool_screen" || event.widgetId == "tool_screens")
    {
        command.type = VrUiCommandType::ToolSelected;
        command.intValue = int(VrTool::Screen);
    }
    else if (event.widgetId == "tool_align")
    {
        command.type = VrUiCommandType::ToolSelected;
        command.intValue = int(VrTool::AlignEnvironment);
    }
    else if (event.widgetId == "toggle_settings")
        command.type = VrUiCommandType::SettingsToggled;
    else if (event.widgetId == "mode_design" || event.widgetId == "mode_operate")
    {
        command.type = VrUiCommandType::ModeSelected;
        command.boolValue = (event.widgetId == "mode_operate");
    }
    else if (event.widgetId == "truss_type")
    {
        command.type = VrUiCommandType::TrussParamsChanged;
        command.stringValue = "type";
    }
    else if (event.widgetId == "truss_profile")
    {
        command.type = VrUiCommandType::TrussParamsChanged;
        command.stringValue = "profile";
    }
    else if (event.widgetId == "truss_length")
    {
        command.type = VrUiCommandType::TrussParamsChanged;
        command.stringValue = "length";
    }
    else if (event.widgetId == "fixture_list")
        command.type = VrUiCommandType::FixtureSelected;
    else if (event.widgetId == "screen_list")
        command.type = VrUiCommandType::ScreenSelected;
    else if (event.widgetId == "screens_enabled")
        command.type = VrUiCommandType::ScreensEnabledChanged;
    else if (event.widgetId == "screen_add")
        command.type = VrUiCommandType::ScreenAddRequested;
    else if (event.widgetId == "prop_close" || event.widgetId == "close_properties" ||
             event.widgetId == "properties_close")
        command.type = VrUiCommandType::PropertiesClosed;
    else if (event.widgetId == "selection_settings" ||
             event.widgetId == "open_properties" ||
             event.widgetId == "open_property_menu" ||
             event.widgetId == "prop_open" ||
             event.widgetId == "prop_settings" ||
             event.widgetId == "toggle_properties")
    {
        command.type = VrUiCommandType::PropertiesToggled;
        command.boolValue = true;
    }
    else if (event.widgetId == "prop_place_floor")
        command.type = VrUiCommandType::TrussPlaceOnFloor;
    else if (event.widgetId == "prop_unlink")
        command.type = VrUiCommandType::TrussUnlink;
    else if (event.widgetId.startsWith("prop_"))
    {
        if (m_selection.type == VrObjectType::Fixture)
            command.type = VrUiCommandType::FixturePropertyChanged;
        else if (m_selection.type == VrObjectType::Screen)
            command.type = VrUiCommandType::ScreenPropertyChanged;
        else
            command.type = VrUiCommandType::TrussPropertyChanged;
    }
    else if (event.widgetId == "left_handed")
        command.type = VrUiCommandType::LeftHandedToggled;
    else if (event.widgetId == "vignette" || event.widgetId == "seated" || event.widgetId == "haptics")
        command.type = VrUiCommandType::ComfortToggled;
    else if (event.widgetId == "show_beams")
        command.type = VrUiCommandType::BeamsToggled;
    else if (event.widgetId == "snap_grid" || event.widgetId == "snap_angle")
        command.type = VrUiCommandType::SnapChanged;
    else if (event.widgetId == "quality_tier")
        command.type = VrUiCommandType::QualityTierChanged;
    else if (event.widgetId == "fps_target")
        command.type = VrUiCommandType::FpsTargetChanged;
    else if (event.type == VrWidgetType::TabButton ||
             event.widgetId.startsWith("tab_"))
        command.type = VrUiCommandType::SettingsTabChanged;
    else if (event.widgetId == "free_look")
        command.type = VrUiCommandType::FreeLookToggled;
    else if (event.widgetId == "env_offset_x" ||
             event.widgetId == "env_offset_y" ||
             event.widgetId == "env_offset_z")
        command.type = VrUiCommandType::EnvironmentOffsetChanged;
    else if (event.widgetId == "env_yaw")
        command.type = VrUiCommandType::EnvironmentYawChanged;
    else if (event.widgetId == "env_recenter")
        command.type = VrUiCommandType::EnvironmentRecenter;
    else if (event.widgetId == "align_env")
        command.type = VrUiCommandType::EnvironmentAlignTool;
    else
        return false;
    return true;
}

} // namespace vr
} // namespace preview3d
