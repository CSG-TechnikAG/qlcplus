/*
  Q Light Controller Plus
  vrpanel.h

  Host-side VR panel framework: layout, QPainter texture rendering, ray/UV hit
  testing and deterministic pointer input for buttons, toggles, sliders,
  steppers, lists and color swatches. No Widgets dependency.
*/

#ifndef VRPANEL_H
#define VRPANEL_H

#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>

namespace preview3d
{
namespace vr
{

enum class VrWidgetType
{
    Label = 0,
    Button,
    Toggle,
    Slider,
    Stepper,
    List,
    ColorSwatch,
    IconButton,
    ModeButton,
    Selector,
    TabButton
};

enum class VrIconType
{
    None = 0,
    Select,
    Truss,
    Link,
    Fixture,
    Molleton,
    Screen,
    Align,
    Cog,
    Design,
    Operate,
    Close
};

struct VrWidget
{
    QString id;
    VrWidgetType type = VrWidgetType::Label;
    QString label;
    QRectF rect;
    bool enabled = true;
    QString disabledReason;
    bool boolValue = false;
    double value = 0.0;
    double minimum = 0.0;
    double maximum = 1.0;
    double step = 0.1;
    QStringList items;
    int selected = 0;
    bool hovered = false;
    bool pressed = false;
    VrIconType icon = VrIconType::None;
    int tab = -1;                 // panel tab page, -1 = always visible (tab bar)

    // Smoothed presentation state advanced by VrPanel::advanceAnimations().
    double hoverAnim = 0.0;
    double pressAnim = 0.0;
    double toggleAnim = 0.0;
    double valueAnim = 0.0;
    double selectedAnim = 0.0;
    double rippleAnim = 0.0;
};

struct VrUiEvent
{
    bool changed = false;
    QString widgetId;
    VrWidgetType type = VrWidgetType::Label;
    bool boolValue = false;
    double value = 0.0;
    int selected = 0;
};

class VrPanel
{
public:
    explicit VrPanel(const QString &title = QString(), int width = 620);

    static QString tr(const char *text);

    QString title() const { return m_title; }
    void setTitle(const QString &title) { m_title = title; }
    QSize size() const;
    int width() const { return m_width; }
    int height() const { return m_height; }
    const QList<VrWidget> &widgets() const { return m_widgets; }
    const VrWidget *widget(const QString &id) const;
    VrWidget *widget(const QString &id);
    QRectF widgetRect(const QString &id) const;

    int addLabel(const QString &text);
    int addButton(const QString &id, const QString &label, bool enabled = true,
                  const QString &disabledReason = QString());
    int addToggle(const QString &id, const QString &label, bool value,
                  bool enabled = true, const QString &disabledReason = QString());
    int addSlider(const QString &id, const QString &label, double value,
                  double minimum, double maximum, double step,
                  bool enabled = true, const QString &disabledReason = QString());
    int addStepper(const QString &id, const QString &label, double value,
                   double minimum, double maximum, double step,
                   bool enabled = true, const QString &disabledReason = QString());
    int addList(const QString &id, const QString &label, const QStringList &items,
                int selected, bool enabled = true, const QString &disabledReason = QString());
    int addSwatch(const QString &id, const QString &label, const QColor &color,
                  bool enabled = true);
    int addIconButton(const QString &id, const QString &label, VrIconType icon,
                      bool enabled = true, bool active = false,
                      const QString &disabledReason = QString());
    int addModeButton(const QString &id, const QString &label, VrIconType icon,
                      bool active);
    int addSelector(const QString &id, const QString &label, const QStringList &items,
                    int selected, bool enabled = true,
                    const QString &disabledReason = QString());

    int addTab(const QString &id, const QString &label);
    int tabCount() const { return m_tabs.size(); }
    int currentTab() const { return m_currentTab; }
    void setCurrentTab(int index);
    void setCurrentTabById(const QString &id);
    QString currentTabId() const;
    QStringList tabIds() const;

    void setHorizontal(bool horizontal);
    void setHorizontalLayout(int cellWidth, int cellHeight, int pad, int gap);
    void setFontScale(double scale);
    void beginColumns(int count, int gap = 24);
    void setColumn(int column);
    void endColumns();
    void setPillBackground(bool pill) { m_pillBackground = pill; }
    bool isHorizontal() const { return m_horizontal; }
    void clear();
    void setEnabled(const QString &id, bool enabled, const QString &reason = QString());
    void setValue(const QString &id, double value);
    void setBool(const QString &id, bool value);
    void setItems(const QString &id, const QStringList &items, int selected);
    void setLabel(const QString &id, const QString &label);
    void setSwatch(const QString &id, const QColor &color);

    int hitTest(double u, double v) const;
    int hitTestPixels(double x, double y) const;
    void pointerMove(double u, double v);
    bool pointerPress(double u, double v);
    bool pointerRelease(double u, double v, VrUiEvent &event);
    bool pointerCancel();
    bool activate(const QString &id, VrUiEvent &event, double delta = 0.0);
    int hoveredIndex() const { return m_hover; }
    int pressedIndex() const { return m_pressed; }
    QString hoveredId() const;
    QString pressedId() const;

    QImage render(double scale = 1.0) const;

    /** Advance widget, tab and panel smooth animations by dt seconds.
     *  Returns true when another frame should be rendered. */
    bool advanceAnimations(double dtSeconds);
    bool hasActiveAnimations() const;
    /** Current tab content fade progress (1.0 = fully settled). */
    double tabTransitionProgress() const { return m_tabContentAnim; }

private:
    int addWidget(const VrWidget &widget);
    void setLastWidgetHeight(int index, int height);
    QRectF layoutRect();
    void recomputeTabRects();
    void updateActiveHeight();
    void prepareWidgetAnimations(VrWidget &widget) const;
    struct WidgetAnim
    {
        double hoverAnim = 0.0;
        double pressAnim = 0.0;
        double toggleAnim = 0.0;
        double valueAnim = 0.0;
        double selectedAnim = 0.0;
        double rippleAnim = 0.0;
    };

    struct VrTab
    {
        QString id;
        QString label;
    };
    QList<VrTab> m_tabs;
    QList<int> m_tabWidgets;
    QList<int> m_tabBottom;
    int m_currentTab = -1;
    int m_buildTab = -1;
    int m_tabTop = 0;
    int m_tabContentTop = 0;
    QString m_preferredTabId;

    QString m_title;
    int m_width = 620;
    int m_height = 120;
    int m_cursorY = 24;
    QList<VrWidget> m_widgets;
    int m_hover = -1;
    int m_pressed = -1;
    double m_pressOriginalValue = 0.0;
    bool m_pressChanged = false;
    bool m_pressOriginalBool = false;
    int m_pressOriginalSelected = 0;
    bool m_horizontal = false;
    bool m_pillBackground = false;
    int m_cellWidth = 132;
    int m_cellHeight = 124;
    int m_horizontalPad = 14;
    int m_horizontalGap = 8;
    double m_fontScale = 1.0;
    bool m_columnsActive = false;
    int m_columnCount = 1;
    int m_columnGap = 24;
    int m_currentColumn = 0;
    int m_lastColumn = 0;
    QList<int> m_columnY;
    QHash<QString, WidgetAnim> m_animCache;
    double m_tabContentAnim = 1.0;
    double m_tabIndicatorPos = 0.0;
};

} // namespace vr
} // namespace preview3d

#endif // VRPANEL_H
