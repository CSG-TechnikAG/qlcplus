/*
  Q Light Controller Plus
  vrhostui.h

  VR wrist/radial/property panel set and event-to-command mapping. Panels are
  QPainter textures with both-hand ray hit testing; host interaction code maps
  widget commands onto interaction requests and view/settings actions.
*/

#ifndef VRHOSTUI_H
#define VRHOSTUI_H

#include <QList>
#include <QString>
#include <QStringList>

#include "vrpanel.h"
#include "interaction/vrinteraction.h"
#include "vrsettings.h"

namespace preview3d
{
namespace vr
{

struct VrPanelTransform
{
    QVector3D center;
    QQuaternion rotation;
    double widthMeters = 0.52;
    double heightMeters = 0.42;
};

bool intersectVrPanel(const VrPanelTransform &transform,
                      const QVector3D &rayOrigin, const QVector3D &rayDirection,
                      double &u, double &v, double &distance);

enum class VrUiCommandType
{
    None = 0,
    LivePreviewToggled,
    AmbientChanged,
    PassthroughChanged,
    Undo,
    Redo,
    Recenter,
    DeleteSelection,
    ToolSelected,
    TrussParamsChanged,
    FixtureSelected,
    TrussPropertyChanged,
    TrussPlaceOnFloor,
    TrussUnlink,
    FixturePropertyChanged,
    LeftHandedToggled,
    ComfortToggled,
    SnapChanged,
    HapticsToggled,
    BeamsToggled,
    FreeLookToggled,
    QualityTierChanged,
    EnvironmentOffsetChanged,
    EnvironmentYawChanged,
    EnvironmentRecenter,
    EnvironmentAlignTool,
    SettingsToggled,
    ModeSelected,
    PropertiesToggled,
    PropertyMenuToggled = PropertiesToggled,
    PropertyMenuOpened = PropertiesToggled,
    OpenProperties = PropertiesToggled,
    PropertiesClosed,
    CloseProperties = PropertiesClosed,
    PropertyMenuClosed = PropertiesClosed,
    ClosePropertyMenu = PropertiesClosed,
    ScreenPropertyChanged,
    ScreenSelected,
    ScreenAddRequested,
    ScreensEnabledChanged,
    FpsTargetChanged,
    FpsTargetSelected = FpsTargetChanged,
    FpsChanged = FpsTargetChanged,
    SettingsTabChanged,
    TabChanged = SettingsTabChanged,
    TabSelected = SettingsTabChanged
};

struct VrUiCommand
{
    VrUiCommandType type = VrUiCommandType::None;
    QString widgetId;
    bool boolValue = false;
    double value = 0.0;
    int intValue = 0;
    QString stringValue;
};

class VrHostUi
{
public:
    VrHostUi();

    VrPanel &wristPanel() { return m_wrist; }
    VrPanel &radialPanel() { return m_radial; }
    VrPanel &propertyPanel() { return m_property; }
    VrPanel &bottomBar() { return m_bottomBar; }
    VrPanel &modeSwitchPanel() { return m_modeSwitch; }
    VrPanel &floatingSettingsPanel() { return m_floatingSettings; }
    const VrPanel &wristPanel() const { return m_wrist; }
    const VrPanel &radialPanel() const { return m_radial; }
    const VrPanel &propertyPanel() const { return m_property; }
    const VrPanel &bottomBar() const { return m_bottomBar; }
    const VrPanel &modeSwitchPanel() const { return m_modeSwitch; }
    const VrPanel &floatingSettingsPanel() const { return m_floatingSettings; }
    QList<VrPanel *> panels();
    QList<const VrPanel *> panels() const;

    void update(const VrSettings &settings, bool operateMode, bool livePreview,
                double ambient, const VrSelection &selection,
                const Preview3DScene &scene,
                const QList<quint32> &fixtureIds,
                const QStringList &fixtureNames,
                const QList<bool> &fixturePlaced,
                bool passthroughAvailable, const QString &passthroughExplanation,
                VrTool currentTool = VrTool::Select, bool settingsOpen = false);
    bool processEvent(const VrUiEvent &event, VrUiCommand &command) const;

    TrussPiece currentTrussPrototype() const;
    quint32 fixtureIdAt(int index) const;
    bool fixtureIsPlaced(int index) const;
    int screenIdAt(int index) const;
    bool screenIsPlaced(int index) const;
    void setTrussParam(const QString &param, int index, double value);
    QString modeBadge() const { return m_modeBadge; }
    QString lastNotice() const { return m_lastNotice; }

private:
    void buildPropertyPanel(const VrInteractionPreview &preview,
                            const Preview3DScene &scene, bool operateMode);

    VrPanel m_wrist;
    VrPanel m_radial;
    VrPanel m_property;
    VrPanel m_bottomBar;
    VrPanel m_modeSwitch;
    VrPanel m_floatingSettings;
    VrSettings m_settings;
    VrSelection m_selection;
    Preview3DScene m_scene;
    TrussType m_trussType = TrussType::Box;
    TrussType m_trussProfile = TrussType::Box;
    double m_trussLength = 2.0;
    QString m_modeBadge;
    QString m_lastNotice;
    bool m_operate = false;
    bool m_hasFixtureSelection = false;
    QList<quint32> m_fixtureIds;
    QList<bool> m_fixturePlaced;
    QList<int> m_screenIds;
    QList<bool> m_screenPlaced;
};

} // namespace vr
} // namespace preview3d

#endif // VRHOSTUI_H
