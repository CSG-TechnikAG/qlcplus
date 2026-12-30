/*
  Q Light Controller Plus
  vrpanel.cpp
*/

#include <QCoreApplication>
#include <QFile>
#include <QFontMetrics>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QSvgRenderer>
#include <QtMath>

#include "vrpanel.h"
#include "vrsmooth.h"

namespace preview3d
{
namespace vr
{

namespace
{
const int kMargin = 26;
const int kSpacing = 12;
const int kRowHeight = 62;
const int kLabelHeight = 40;
const int kSliderHeight = 108;
const int kListHeight = 156;
const int kSelectorHeight = 82;
const int kTabHeight = 44;
const int kTabGap = 10;
const int kTabSpacing = 12;

QRectF stepperMinusRect(const QRectF &r)
{
    return QRectF(r.right() - 202, r.top() + 6, 58, r.height() - 12);
}

QRectF stepperPlusRect(const QRectF &r)
{
    return QRectF(r.right() - 60, r.top() + 6, 58, r.height() - 12);
}

QRectF sliderTrackRect(const QRectF &r)
{
    return QRectF(r.left(), r.top() + 62, qMax(60.0, r.width() - 108), 22);
}

QRectF selectorPillRect(const QRectF &r)
{
    return QRectF(r.right() - 288, r.top() + 8, 288, r.height() - 16);
}

QRectF selectorLeftRect(const QRectF &r)
{
    const QRectF pill = selectorPillRect(r);
    return QRectF(pill.left(), pill.top(), 54, pill.height());
}

QRectF selectorRightRect(const QRectF &r)
{
    const QRectF pill = selectorPillRect(r);
    return QRectF(pill.right() - 54, pill.top(), 54, pill.height());
}
}

QString VrPanel::tr(const char *text)
{
    return QCoreApplication::translate("VrPanel", text);
}

VrPanel::VrPanel(const QString &title, int width)
    : m_title(title)
    , m_width(qMax(240, width))
{
    m_cursorY = m_title.isEmpty() ? kMargin : 62;
}

void VrPanel::clear()
{
    if (m_currentTab >= 0 && m_currentTab < m_tabs.size())
        m_preferredTabId = m_tabs.at(m_currentTab).id;
    QHash<QString, WidgetAnim> preserved;
    for (const VrWidget &w : m_widgets)
    {
        if (w.id.isEmpty())
            continue;
        WidgetAnim anim;
        anim.hoverAnim = w.hoverAnim;
        anim.pressAnim = w.pressAnim;
        anim.toggleAnim = w.toggleAnim;
        anim.valueAnim = w.valueAnim;
        anim.selectedAnim = w.selectedAnim;
        anim.rippleAnim = w.rippleAnim;
        preserved.insert(w.id, anim);
    }
    m_animCache = preserved;
    m_widgets.clear();
    m_tabs.clear();
    m_tabWidgets.clear();
    m_tabBottom.clear();
    m_currentTab = -1;
    m_buildTab = -1;
    m_tabTop = 0;
    m_tabContentTop = 0;
    m_hover = -1;
    m_pressed = -1;
    m_columnsActive = false;
    m_columnCount = 1;
    m_currentColumn = 0;
    m_lastColumn = 0;
    m_columnY.clear();
    m_tabContentAnim = 1.0;
    m_tabIndicatorPos = 0.0;
    if (m_horizontal)
    {
        m_width = 2 * m_horizontalPad;
        m_height = 2 * m_horizontalPad;
        m_cursorY = m_horizontalPad;
        return;
    }
    m_cursorY = m_title.isEmpty() ? kMargin : 62;
    m_height = m_cursorY + kMargin;
}

void VrPanel::setHorizontal(bool horizontal)
{
    m_horizontal = horizontal;
    clear();
}

void VrPanel::setHorizontalLayout(int cellWidth, int cellHeight, int pad, int gap)
{
    m_cellWidth = qMax(32, cellWidth);
    m_cellHeight = qMax(24, cellHeight);
    m_horizontalPad = qMax(0, pad);
    m_horizontalGap = qMax(0, gap);
    if (m_horizontal)
        clear();
}

void VrPanel::setFontScale(double scale)
{
    m_fontScale = qBound(0.75, scale, 2.0);
}

void VrPanel::beginColumns(int count, int gap)
{
    if (m_horizontal)
        return;
    m_columnCount = qBound(1, count, 4);
    m_columnGap = qMax(0, gap);
    m_columnsActive = m_columnCount > 1;
    m_currentColumn = 0;
    m_lastColumn = 0;
    m_columnY.clear();
    for (int i = 0; i < m_columnCount; ++i)
        m_columnY << m_cursorY;
    m_height = m_cursorY + kMargin;
    if (m_buildTab >= 0 && m_buildTab < m_tabBottom.size())
        m_tabBottom[m_buildTab] = m_cursorY;
}

void VrPanel::setColumn(int column)
{
    if (m_columnsActive)
        m_currentColumn = qBound(0, column, m_columnCount - 1);
}

void VrPanel::endColumns()
{
    if (!m_columnsActive)
        return;
    int maxY = m_cursorY;
    for (int y : m_columnY)
        maxY = qMax(maxY, y);
    m_cursorY = maxY;
    m_height = m_cursorY + kMargin;
    if (m_buildTab >= 0 && m_buildTab < m_tabBottom.size())
        m_tabBottom[m_buildTab] = m_cursorY;
    if (!m_tabs.isEmpty() && m_buildTab != m_currentTab)
        updateActiveHeight();
    m_columnsActive = false;
    m_columnCount = 1;
    m_columnY.clear();
}

int VrPanel::addIconButton(const QString &id, const QString &label, VrIconType icon,
                           bool enabled, bool active, const QString &disabledReason)
{
    VrWidget w;
    w.type = VrWidgetType::IconButton;
    w.id = id;
    w.label = label;
    w.icon = icon;
    w.enabled = enabled;
    w.boolValue = active;
    w.disabledReason = disabledReason;
    if (!m_horizontal)
    {
        w.rect = QRectF(kMargin, m_cursorY, m_width - 2 * kMargin, 112);
        m_widgets << w;
        m_cursorY += 112 + kSpacing;
        m_height = m_cursorY + kMargin;
        return m_widgets.size() - 1;
    }
    const int idx = m_widgets.size();
    w.rect = QRectF(m_horizontalPad + idx * (m_cellWidth + m_horizontalGap),
                    m_horizontalPad, m_cellWidth, m_cellHeight);
    m_widgets << w;
    m_width = m_horizontalPad * 2 + m_widgets.size() * m_cellWidth +
            qMax(0, m_widgets.size() - 1) * m_horizontalGap;
    m_height = m_horizontalPad * 2 + m_cellHeight;
    return idx;
}

int VrPanel::addModeButton(const QString &id, const QString &label, VrIconType icon,
                           bool active)
{
    VrWidget w;
    w.type = VrWidgetType::ModeButton;
    w.id = id;
    w.label = label;
    w.icon = icon;
    w.enabled = true;
    w.boolValue = active;
    if (!m_horizontal)
        return addIconButton(id, label, icon, true, active);
    const int idx = m_widgets.size();
    w.rect = QRectF(m_horizontalPad + idx * (m_cellWidth + m_horizontalGap),
                    m_horizontalPad, m_cellWidth, m_cellHeight);
    m_widgets << w;
    m_width = m_horizontalPad * 2 + m_widgets.size() * m_cellWidth +
            qMax(0, m_widgets.size() - 1) * m_horizontalGap;
    m_height = m_horizontalPad * 2 + m_cellHeight;
    return idx;
}

QRectF VrPanel::layoutRect()
{
    return QRectF(kMargin, m_cursorY, m_width - 2 * kMargin, kRowHeight);
}

QSize VrPanel::size() const
{
    return QSize(m_width, m_height);
}

void VrPanel::prepareWidgetAnimations(VrWidget &w) const
{
    if (!w.id.isEmpty())
    {
        const auto it = m_animCache.constFind(w.id);
        if (it != m_animCache.constEnd())
        {
            const WidgetAnim &a = it.value();
            w.hoverAnim = qBound(0.0, a.hoverAnim, 1.0);
            w.pressAnim = qBound(0.0, a.pressAnim, 1.0);
            w.toggleAnim = qBound(0.0, a.toggleAnim, 1.0);
            w.valueAnim = qBound(0.0, a.valueAnim, 1.0);
            w.selectedAnim = a.selectedAnim;
            w.rippleAnim = qBound(0.0, a.rippleAnim, 1.0);
            return;
        }
    }
    w.hoverAnim = w.hovered ? 1.0 : 0.0;
    w.pressAnim = w.pressed ? 1.0 : 0.0;
    w.toggleAnim = w.boolValue ? 1.0 : 0.0;
    if (w.type == VrWidgetType::Slider)
    {
        const double range = qMax(1e-9, w.maximum - w.minimum);
        w.valueAnim = qBound(0.0, (w.value - w.minimum) / range, 1.0);
    }
    else
    {
        w.valueAnim = 0.0;
    }
    w.selectedAnim = double(w.selected);
    w.rippleAnim = 0.0;
}

int VrPanel::addWidget(const VrWidget &widget)
{
    VrWidget w = widget;
    if (!m_tabs.isEmpty() && m_buildTab >= 0)
        w.tab = m_buildTab;
    else
        w.tab = -1;
    int column = 0;
    if (!m_horizontal && m_columnsActive && m_columnCount > 1)
    {
        column = qBound(0, m_currentColumn, m_columnCount - 1);
        const int totalGap = m_columnGap * (m_columnCount - 1);
        const int columnWidth = qMax(120, (m_width - 2 * kMargin - totalGap) / m_columnCount);
        const int x = kMargin + column * (columnWidth + m_columnGap);
        const int y = m_columnY.value(column, m_cursorY);
        w.rect = QRectF(x, y, columnWidth, kRowHeight);
        m_columnY[column] = y + kRowHeight + kSpacing;
        int maxY = 0;
        for (int v : m_columnY)
            maxY = qMax(maxY, v);
        m_cursorY = maxY;
        m_height = maxY + kMargin;
    }
    else
    {
        w.rect = QRectF(kMargin, m_cursorY, m_width - 2 * kMargin, kRowHeight);
        m_cursorY += int(w.rect.height()) + kSpacing;
        m_height = m_cursorY + kMargin;
    }
    if (w.tab >= 0 && w.tab < m_tabBottom.size())
        m_tabBottom[w.tab] = m_cursorY;
    if (!m_tabs.isEmpty() && m_buildTab != m_currentTab)
        updateActiveHeight();
    prepareWidgetAnimations(w);
    m_lastColumn = column;
    m_widgets << w;
    return m_widgets.size() - 1;
}

void VrPanel::setLastWidgetHeight(int index, int height)
{
    if (index < 0 || index >= m_widgets.size())
        return;
    VrWidget &w = m_widgets[index];
    const int delta = height - int(w.rect.height());
    w.rect.setHeight(height);
    if (!m_horizontal && m_columnsActive && m_lastColumn >= 0 &&
        m_lastColumn < m_columnY.size())
    {
        m_columnY[m_lastColumn] += delta;
        int maxY = 0;
        for (int v : m_columnY)
            maxY = qMax(maxY, v);
        m_cursorY = maxY;
        m_height = maxY + kMargin;
    }
    else
    {
        m_cursorY += delta;
        m_height = m_cursorY + kMargin;
    }
    if (m_buildTab >= 0 && m_buildTab < m_tabBottom.size())
        m_tabBottom[m_buildTab] = m_cursorY;
    if (!m_tabs.isEmpty() && m_buildTab != m_currentTab)
        updateActiveHeight();
}

int VrPanel::addLabel(const QString &text)
{
    VrWidget w;
    w.type = VrWidgetType::Label;
    w.label = text;
    int index = addWidget(w);
    setLastWidgetHeight(index, kLabelHeight);
    return index;
}

int VrPanel::addButton(const QString &id, const QString &label, bool enabled,
                       const QString &disabledReason)
{
    VrWidget w;
    w.type = VrWidgetType::Button;
    w.id = id;
    w.label = label;
    w.enabled = enabled;
    w.disabledReason = disabledReason;
    return addWidget(w);
}

int VrPanel::addToggle(const QString &id, const QString &label, bool value,
                       bool enabled, const QString &disabledReason)
{
    VrWidget w;
    w.type = VrWidgetType::Toggle;
    w.id = id;
    w.label = label;
    w.boolValue = value;
    w.enabled = enabled;
    w.disabledReason = disabledReason;
    return addWidget(w);
}

int VrPanel::addSlider(const QString &id, const QString &label, double value,
                       double minimum, double maximum, double step,
                       bool enabled, const QString &disabledReason)
{
    VrWidget w;
    w.type = VrWidgetType::Slider;
    w.id = id;
    w.label = label;
    w.value = value;
    w.minimum = minimum;
    w.maximum = maximum;
    w.step = step;
    w.enabled = enabled;
    w.disabledReason = disabledReason;
    int index = addWidget(w);
    setLastWidgetHeight(index, kSliderHeight);
    return index;
}

int VrPanel::addStepper(const QString &id, const QString &label, double value,
                        double minimum, double maximum, double step,
                        bool enabled, const QString &disabledReason)
{
    VrWidget w;
    w.type = VrWidgetType::Stepper;
    w.id = id;
    w.label = label;
    w.value = value;
    w.minimum = minimum;
    w.maximum = maximum;
    w.step = step;
    w.enabled = enabled;
    w.disabledReason = disabledReason;
    return addWidget(w);
}

int VrPanel::addList(const QString &id, const QString &label, const QStringList &items,
                     int selected, bool enabled, const QString &disabledReason)
{
    VrWidget w;
    w.type = VrWidgetType::List;
    w.id = id;
    w.label = label;
    w.items = items;
    w.selected = selected;
    w.enabled = enabled;
    w.disabledReason = disabledReason;
    int index = addWidget(w);
    setLastWidgetHeight(index, qMax<int>(72, 28 + items.size() * 28));
    return index;
}

int VrPanel::addSwatch(const QString &id, const QString &label, const QColor &color,
                       bool enabled)
{
    VrWidget w;
    w.type = VrWidgetType::ColorSwatch;
    w.id = id;
    w.label = label;
    w.value = color.rgba();
    w.enabled = enabled;
    return addWidget(w);
}

int VrPanel::addSelector(const QString &id, const QString &label,
                        const QStringList &items, int selected, bool enabled,
                        const QString &disabledReason)
{
    VrWidget w;
    w.type = VrWidgetType::Selector;
    w.id = id;
    w.label = label;
    w.items = items;
    w.selected = qBound(0, selected, qMax(0, items.size() - 1));
    w.enabled = enabled;
    w.disabledReason = disabledReason;
    const int index = addWidget(w);
    setLastWidgetHeight(index, kSelectorHeight);
    return index;
}

namespace
{
QStringList widgetIdAliases(const QString &id)
{
    if (id == QStringLiteral("selection_settings") || id == QStringLiteral("open_properties") ||
        id == QStringLiteral("prop_open") || id == QStringLiteral("prop_settings") ||
        id == QStringLiteral("toggle_properties"))
        return { QStringLiteral("selection_settings"), QStringLiteral("open_properties"),
                 QStringLiteral("prop_open"), QStringLiteral("prop_settings"),
                 QStringLiteral("toggle_properties") };
    if (id == QStringLiteral("prop_close") || id == QStringLiteral("close_properties") ||
        id == QStringLiteral("properties_close"))
        return { QStringLiteral("prop_close"), QStringLiteral("close_properties"),
                 QStringLiteral("properties_close") };
    if (id == QStringLiteral("prop_enabled") || id == QStringLiteral("prop_visible"))
        return { QStringLiteral("prop_enabled"), QStringLiteral("prop_visible") };
    if (id == QStringLiteral("tool_screen") || id == QStringLiteral("tool_screens"))
        return { QStringLiteral("tool_screen"), QStringLiteral("tool_screens") };
    if (id == QStringLiteral("tab_general") || id == QStringLiteral("tab_view") ||
        id == QStringLiteral("tab_visuals"))
        return { id, QStringLiteral("tab_display") };
    if (id == QStringLiteral("tab_editing") || id == QStringLiteral("tab_advanced"))
        return { id, QStringLiteral("tab_controls") };
    return { id };
}
}

int VrPanel::addTab(const QString &rawId, const QString &label)
{
    if (m_horizontal)
        return -1;
    const QString id = rawId.isEmpty()
            ? QStringLiteral("tab_%1").arg(m_tabs.size()) : rawId;
    if (m_tabs.isEmpty())
    {
        m_tabTop = m_title.isEmpty() ? kMargin : 62;
        m_tabContentTop = m_tabTop + kTabHeight + kTabSpacing;
    }
    VrTab tab;
    tab.id = id;
    tab.label = label;
    m_tabs << tab;
    const int idx = m_tabs.size() - 1;
    m_tabBottom << m_tabContentTop;
    m_buildTab = idx;
    if (m_currentTab < 0 || (!m_preferredTabId.isEmpty() && id == m_preferredTabId))
    {
        m_currentTab = idx;
        m_tabIndicatorPos = double(idx);
        m_tabContentAnim = 1.0;
    }
    m_cursorY = m_tabContentTop;
    m_columnsActive = false;
    m_columnCount = 1;
    m_currentColumn = 0;
    m_lastColumn = 0;
    m_columnY.clear();

    VrWidget button;
    button.type = VrWidgetType::TabButton;
    button.id = id;
    button.label = label;
    button.enabled = true;
    button.tab = -1;
    button.boolValue = (idx == m_currentTab);
    prepareWidgetAnimations(button);
    m_widgets << button;
    m_tabWidgets << m_widgets.size() - 1;
    recomputeTabRects();
    if (m_buildTab == m_currentTab)
        m_height = m_tabBottom.value(m_currentTab, m_tabContentTop) + kMargin;
    return idx;
}

void VrPanel::recomputeTabRects()
{
    if (m_tabs.isEmpty())
        return;
    const int count = m_tabs.size();
    const double width = qMax(40.0, double(m_width - 2 * kMargin - kTabGap * (count - 1)) /
                              double(count));
    for (int i = 0; i < count && i < m_tabWidgets.size(); ++i)
    {
        const int widgetIndex = m_tabWidgets.at(i);
        if (widgetIndex < 0 || widgetIndex >= m_widgets.size())
            continue;
        VrWidget &w = m_widgets[widgetIndex];
        w.rect = QRectF(kMargin + i * (width + kTabGap), m_tabTop, width, kTabHeight);
        w.boolValue = (i == m_currentTab);
    }
}

void VrPanel::updateActiveHeight()
{
    if (m_tabs.isEmpty() || m_currentTab < 0 || m_currentTab >= m_tabBottom.size())
        return;
    m_height = m_tabBottom.at(m_currentTab) + kMargin;
}

void VrPanel::setCurrentTab(int index)
{
    if (index < 0 || index >= m_tabs.size() || index == m_currentTab)
        return;
    m_tabContentAnim = 0.0;
    m_currentTab = index;
    m_preferredTabId = m_tabs.at(index).id;
    for (int i = 0; i < m_tabWidgets.size() && i < m_tabs.size(); ++i)
    {
        const int wi = m_tabWidgets.at(i);
        if (wi >= 0 && wi < m_widgets.size())
            m_widgets[wi].boolValue = (i == m_currentTab);
    }
    m_hover = -1;
    m_pressed = -1;
    for (VrWidget &w : m_widgets)
    {
        w.hovered = false;
        w.pressed = false;
    }
    updateActiveHeight();
}

void VrPanel::setCurrentTabById(const QString &rawId)
{
    QString id = rawId;
    if (id == QStringLiteral("tab_general") || id == QStringLiteral("tab_view") ||
        id == QStringLiteral("tab_visuals"))
        id = QStringLiteral("tab_display");
    else if (id == QStringLiteral("tab_editing") || id == QStringLiteral("tab_advanced"))
        id = QStringLiteral("tab_controls");
    for (int i = 0; i < m_tabs.size(); ++i)
    {
        if (m_tabs.at(i).id == id)
        {
            setCurrentTab(i);
            return;
        }
    }
}

QString VrPanel::currentTabId() const
{
    if (m_currentTab < 0 || m_currentTab >= m_tabs.size())
        return QString();
    return m_tabs.at(m_currentTab).id;
}

QStringList VrPanel::tabIds() const
{
    QStringList ids;
    for (const VrTab &tab : m_tabs)
        ids << tab.id;
    return ids;
}

const VrWidget *VrPanel::widget(const QString &id) const
{
    if (id.isEmpty())
        return nullptr;
    const QStringList aliases = widgetIdAliases(id);
    for (const QString &candidate : aliases)
        for (const VrWidget &w : m_widgets)
            if (w.id == candidate)
                return &w;
    return nullptr;
}

VrWidget *VrPanel::widget(const QString &id)
{
    if (id.isEmpty())
        return nullptr;
    const QStringList aliases = widgetIdAliases(id);
    for (const QString &candidate : aliases)
        for (VrWidget &w : m_widgets)
            if (w.id == candidate)
                return &w;
    return nullptr;
}

QRectF VrPanel::widgetRect(const QString &id) const
{
    const VrWidget *w = widget(id);
    return w != nullptr ? w->rect : QRectF();
}

void VrPanel::setEnabled(const QString &id, bool enabled, const QString &reason)
{
    if (VrWidget *w = widget(id))
    {
        w->enabled = enabled;
        w->disabledReason = reason;
    }
}

void VrPanel::setValue(const QString &id, double value)
{
    if (VrWidget *w = widget(id))
    {
        if (w->type == VrWidgetType::Slider || w->type == VrWidgetType::Stepper)
        {
            w->value = qBound(w->minimum, value, w->maximum);
            if (w->type == VrWidgetType::Slider)
            {
                const double range = qMax(1e-9, w->maximum - w->minimum);
                w->valueAnim = qBound(0.0, (w->value - w->minimum) / range, 1.0);
            }
        }
        else if (w->type == VrWidgetType::ColorSwatch)
        {
            w->value = value;
        }
    }
}

void VrPanel::setBool(const QString &id, bool value)
{
    if (VrWidget *w = widget(id))
    {
        w->boolValue = value;
        w->toggleAnim = value ? 1.0 : 0.0;
    }
}

void VrPanel::setItems(const QString &id, const QStringList &items, int selected)
{
    if (VrWidget *w = widget(id))
    {
        w->items = items;
        w->selected = qBound(0, selected, qMax(0, items.size() - 1));
        w->selectedAnim = double(w->selected);
    }
}

void VrPanel::setLabel(const QString &id, const QString &label)
{
    if (VrWidget *w = widget(id))
        w->label = label;
}

void VrPanel::setSwatch(const QString &id, const QColor &color)
{
    if (VrWidget *w = widget(id))
        w->value = color.rgba();
}

int VrPanel::hitTestPixels(double x, double y) const
{
    for (int i = m_widgets.size() - 1; i >= 0; --i)
    {
        const VrWidget &w = m_widgets.at(i);
        if (w.type == VrWidgetType::Label)
            continue;
        if (w.tab >= 0 && w.tab != m_currentTab)
            continue;
        if (w.rect.contains(QPointF(x, y)))
            return i;
    }
    return -1;
}

int VrPanel::hitTest(double u, double v) const
{
    if (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0 || m_width <= 0 || m_height <= 0)
        return -1;
    return hitTestPixels(u * m_width, v * m_height);
}

void VrPanel::pointerMove(double u, double v)
{
    const int index = hitTest(u, v);
    m_hover = index;
    for (int i = 0; i < m_widgets.size(); ++i)
        m_widgets[i].hovered = (i == index);
    if (m_pressed >= 0 && m_pressed < m_widgets.size())
    {
        VrWidget &w = m_widgets[m_pressed];
        if (w.type == VrWidgetType::Slider && w.enabled)
        {
            const double px = qBound(u, 0.0, 1.0) * m_width;
            const QRectF track = sliderTrackRect(w.rect);
            const double frac = qBound(0.0, (px - track.left()) / qMax(1.0, track.width()), 1.0);
            double value = w.minimum + frac * (w.maximum - w.minimum);
            if (w.step > 0.0)
                value = w.minimum + qRound((value - w.minimum) / w.step) * w.step;
            value = qBound(w.minimum, value, w.maximum);
            if (!qFuzzyCompare(value + 1.0, w.value + 1.0))
            {
                w.value = value;
                m_pressChanged = true;
            }
        }
    }
}

bool VrPanel::pointerPress(double u, double v)
{
    const int index = hitTest(u, v);
    m_hover = index;
    for (int i = 0; i < m_widgets.size(); ++i)
        m_widgets[i].hovered = (i == index);
    if (index < 0)
    {
        m_pressed = -1;
        return false;
    }
    VrWidget &w = m_widgets[index];
    if (!w.enabled)
    {
        m_pressed = -1;
        return false;
    }
    m_pressed = index;
    for (int i = 0; i < m_widgets.size(); ++i)
        m_widgets[i].pressed = (i == index);
    w.rippleAnim = 1.0;
    m_pressOriginalValue = w.value;
    m_pressOriginalBool = w.boolValue;
    m_pressOriginalSelected = w.selected;
    m_pressChanged = false;
    const double px = qBound(u, 0.0, 1.0) * m_width;
    const double py = qBound(v, 0.0, 1.0) * m_height;
    switch (w.type)
    {
    case VrWidgetType::Slider:
    {
        const QRectF track = sliderTrackRect(w.rect);
        const double frac = qBound(0.0, (px - track.left()) / qMax(1.0, track.width()), 1.0);
        double value = w.minimum + frac * (w.maximum - w.minimum);
        if (w.step > 0.0)
            value = w.minimum + qRound((value - w.minimum) / w.step) * w.step;
        value = qBound(w.minimum, value, w.maximum);
        if (!qFuzzyCompare(value + 1.0, w.value + 1.0))
        {
            w.value = value;
            m_pressChanged = true;
        }
        break;
    }
    case VrWidgetType::Stepper:
    {
        double delta = 0.0;
        if (stepperMinusRect(w.rect).contains(px, py))
            delta = -w.step;
        else if (stepperPlusRect(w.rect).contains(px, py))
            delta = w.step;
        if (delta != 0.0)
        {
            w.value = qBound(w.minimum, w.value + delta, w.maximum);
            m_pressChanged = true;
        }
        break;
    }
    case VrWidgetType::List:
    {
        const double rowY = py - (w.rect.top() + 26);
        if (rowY >= 0.0 && !w.items.isEmpty())
        {
            const int row = qBound(0, int(rowY / 28.0), w.items.size() - 1);
            if (row != w.selected)
            {
                w.selected = row;
                m_pressChanged = true;
            }
        }
        break;
    }
    case VrWidgetType::Selector:
    {
        if (!w.items.isEmpty())
        {
            int next = w.selected;
            if (selectorLeftRect(w.rect).contains(px, py))
                next = (w.selected - 1 + w.items.size()) % w.items.size();
            else if (selectorRightRect(w.rect).contains(px, py))
                next = (w.selected + 1) % w.items.size();
            if (next != w.selected)
            {
                w.selected = next;
                m_pressChanged = true;
            }
        }
        break;
    }
    default:
        break;
    }
    return true;
}

bool VrPanel::pointerRelease(double u, double v, VrUiEvent &event)
{
    event = VrUiEvent();
    if (m_pressed < 0 || m_pressed >= m_widgets.size())
    {
        pointerCancel();
        return false;
    }
    const int index = m_pressed;
    VrWidget &w = m_widgets[index];
    const int hover = hitTest(u, v);
    const bool inside = (hover == index);
    switch (w.type)
    {
    case VrWidgetType::Button:
    case VrWidgetType::IconButton:
    case VrWidgetType::ModeButton:
        if (inside)
        {
            event.changed = true;
            event.widgetId = w.id;
            event.type = w.type;
            event.boolValue = true;
        }
        break;
    case VrWidgetType::TabButton:
        if (inside)
        {
            const QString id = w.id;
            for (int i = 0; i < m_tabs.size(); ++i)
            {
                if (m_tabs.at(i).id == id)
                {
                    setCurrentTab(i);
                    event.changed = true;
                    event.widgetId = id;
                    event.type = VrWidgetType::TabButton;
                    event.boolValue = true;
                    break;
                }
            }
        }
        break;
    case VrWidgetType::Toggle:
        if (inside)
        {
            w.boolValue = !w.boolValue;
            event.changed = (w.boolValue != m_pressOriginalBool);
            event.widgetId = w.id;
            event.type = w.type;
            event.boolValue = w.boolValue;
        }
        break;
    case VrWidgetType::Slider:
    case VrWidgetType::Stepper:
        if (m_pressChanged || !qFuzzyCompare(w.value + 1.0, m_pressOriginalValue + 1.0))
        {
            event.changed = true;
            event.widgetId = w.id;
            event.type = w.type;
            event.value = w.value;
        }
        break;
    case VrWidgetType::List:
    case VrWidgetType::Selector:
        if (w.selected != m_pressOriginalSelected)
        {
            event.changed = true;
            event.widgetId = w.id;
            event.type = w.type;
            event.selected = w.selected;
            event.value = w.selected;
        }
        break;
    default:
        break;
    }
    if (event.changed)
        w.rippleAnim = 1.0;
    pointerCancel();
    return event.changed;
}

bool VrPanel::pointerCancel()
{
    for (VrWidget &w : m_widgets)
        w.pressed = false;
    m_pressed = -1;
    m_pressChanged = false;
    return true;
}

bool VrPanel::activate(const QString &id, VrUiEvent &event, double delta)
{
    event = VrUiEvent();
    VrWidget *w = widget(id);
    if (w == nullptr || !w->enabled)
        return false;
    switch (w->type)
    {
    case VrWidgetType::Button:
    case VrWidgetType::IconButton:
    case VrWidgetType::ModeButton:
        event.changed = true;
        event.boolValue = true;
        break;
    case VrWidgetType::TabButton:
    {
        const QString id = w->id;
        for (int i = 0; i < m_tabs.size(); ++i)
        {
            if (m_tabs.at(i).id == id)
            {
                if (i != m_currentTab)
                {
                    setCurrentTab(i);
                    event.changed = true;
                }
                break;
            }
        }
        break;
    }
    case VrWidgetType::Toggle:
        w->boolValue = !w->boolValue;
        event.changed = true;
        event.boolValue = w->boolValue;
        break;
    case VrWidgetType::Slider:
    case VrWidgetType::Stepper:
    {
        const double d = (delta != 0.0) ? delta : w->step;
        const double old = w->value;
        w->value = qBound(w->minimum, w->value + d, w->maximum);
        event.changed = !qFuzzyCompare(w->value + 1.0, old + 1.0);
        event.value = w->value;
        break;
    }
    case VrWidgetType::List:
    case VrWidgetType::Selector:
    {
        if (w->items.isEmpty())
            return false;
        const int old = w->selected;
        const int next = (delta >= 0.0) ? 1 : -1;
        w->selected = (w->selected + next + w->items.size()) % w->items.size();
        event.changed = (w->selected != old);
        event.selected = w->selected;
        event.value = w->selected;
        break;
    }
    default:
        return false;
    }
    if (event.changed)
        w->rippleAnim = 1.0;
    event.widgetId = w->id;
    event.type = w->type;
    return event.changed;
}

bool VrPanel::advanceAnimations(double dtSeconds)
{
    const double dt = qBound(0.0, dtSeconds, 0.1);
    if (dt <= 0.0)
        return false;
    bool changed = false;
    for (VrWidget &w : m_widgets)
    {
        const double oldHover = w.hoverAnim;
        const double oldPress = w.pressAnim;
        const double oldToggle = w.toggleAnim;
        const double oldValue = w.valueAnim;
        const double oldSelected = w.selectedAnim;
        const double oldRipple = w.rippleAnim;

        const double hoverTarget = (w.hovered && w.enabled) ? 1.0 : 0.0;
        w.hoverAnim = vrDamp(w.hoverAnim, hoverTarget, 18.0, dt);
        if (qAbs(w.hoverAnim - hoverTarget) < 0.002)
            w.hoverAnim = hoverTarget;

        const double pressTarget = (w.pressed && w.enabled) ? 1.0 : 0.0;
        w.pressAnim = vrDamp(w.pressAnim, pressTarget, 32.0, dt);
        if (qAbs(w.pressAnim - pressTarget) < 0.004)
            w.pressAnim = pressTarget;

        const double toggleTarget = w.boolValue ? 1.0 : 0.0;
        w.toggleAnim = vrDamp(w.toggleAnim, toggleTarget, 20.0, dt);
        if (qAbs(w.toggleAnim - toggleTarget) < 0.003)
            w.toggleAnim = toggleTarget;

        double valueTarget = 0.0;
        if (w.type == VrWidgetType::Slider)
        {
            const double range = qMax(1e-9, w.maximum - w.minimum);
            valueTarget = qBound(0.0, (w.value - w.minimum) / range, 1.0);
        }
        w.valueAnim = vrDamp(w.valueAnim, valueTarget, 24.0, dt);
        if (qAbs(w.valueAnim - valueTarget) < 0.0015)
            w.valueAnim = valueTarget;

        const double selectedTarget = double(w.selected);
        w.selectedAnim = vrDamp(w.selectedAnim, selectedTarget, 20.0, dt);
        if (qAbs(w.selectedAnim - selectedTarget) < 0.004)
            w.selectedAnim = selectedTarget;

        if (w.rippleAnim > 0.0)
        {
            w.rippleAnim = qMax(0.0, w.rippleAnim - dt / 0.36);
            if (w.rippleAnim < 0.004)
                w.rippleAnim = 0.0;
        }

        if (w.hoverAnim != oldHover || w.pressAnim != oldPress ||
            w.toggleAnim != oldToggle || w.valueAnim != oldValue ||
            w.selectedAnim != oldSelected || w.rippleAnim != oldRipple)
            changed = true;
    }

    if (m_tabContentAnim < 1.0)
    {
        m_tabContentAnim = qMin(1.0, m_tabContentAnim + dt / 0.20);
        changed = true;
    }
    if (!m_tabs.isEmpty())
    {
        const double target = double(qBound(0, m_currentTab, m_tabs.size() - 1));
        const double old = m_tabIndicatorPos;
        m_tabIndicatorPos = vrDamp(m_tabIndicatorPos, target, 24.0, dt);
        if (qAbs(m_tabIndicatorPos - target) < 0.002)
            m_tabIndicatorPos = target;
        if (m_tabIndicatorPos != old)
            changed = true;
    }
    return changed;
}

bool VrPanel::hasActiveAnimations() const
{
    if (m_tabContentAnim < 0.999)
        return true;
    if (!m_tabs.isEmpty() &&
        qAbs(m_tabIndicatorPos - double(qBound(0, m_currentTab, m_tabs.size() - 1))) > 0.002)
        return true;
    for (const VrWidget &w : m_widgets)
    {
        if ((w.hovered && w.enabled ? 1.0 : 0.0) != w.hoverAnim ||
            (w.pressed && w.enabled ? 1.0 : 0.0) != w.pressAnim ||
            (w.boolValue ? 1.0 : 0.0) != w.toggleAnim)
            return true;
        if (w.type == VrWidgetType::Slider)
        {
            const double range = qMax(1e-9, w.maximum - w.minimum);
            const double target = qBound(0.0, (w.value - w.minimum) / range, 1.0);
            if (qAbs(target - w.valueAnim) > 0.0015)
                return true;
        }
        if (qAbs(double(w.selected) - w.selectedAnim) > 0.004)
            return true;
        if (w.rippleAnim > 0.0)
            return true;
    }
    return false;
}

QString VrPanel::hoveredId() const
{
    if (m_hover < 0 || m_hover >= m_widgets.size())
        return QString();
    return m_widgets.at(m_hover).id;
}

QString VrPanel::pressedId() const
{
    if (m_pressed < 0 || m_pressed >= m_widgets.size())
        return QString();
    return m_widgets.at(m_pressed).id;
}

namespace
{
QString vrIconName(VrIconType icon)
{
    switch (icon)
    {
    case VrIconType::Select:  return QStringLiteral("crosshair");
    case VrIconType::Truss:   return QStringLiteral("frame");
    case VrIconType::Link:    return QStringLiteral("vr-link");
    case VrIconType::Fixture: return QStringLiteral("fixtures");
    case VrIconType::Molleton: return QStringLiteral("vr-molleton");
    case VrIconType::Screen:  return QStringLiteral("monitor");
    case VrIconType::Align:   return QStringLiteral("vr-align");
    case VrIconType::Cog:     return QStringLiteral("settings-2");
    case VrIconType::Design:  return QStringLiteral("pencil-ruler");
    case VrIconType::Operate: return QStringLiteral("play");
    case VrIconType::Close:   return QStringLiteral("x");
    default: return QString();
    }
}

QPixmap renderVrIcon(VrIconType icon, bool enabled, bool active, bool darkActive = false)
{
    const QString name = vrIconName(icon);
    if (name.isEmpty())
        return QPixmap();
    const QString key = QStringLiteral("%1:%2:%3:%4")
            .arg(name).arg(enabled ? 1 : 0).arg(active ? 1 : 0).arg(darkActive ? 1 : 0);
    static QHash<QString, QPixmap> cache;
    if (cache.contains(key))
        return cache.value(key);
    const QString customPath = QStringLiteral(":/icons/custom/%1.svg").arg(name);
    const QString lucidePath = QStringLiteral(":/icons/lucide/%1.svg").arg(name);
    const bool custom = QFile::exists(customPath);
    QFile file(custom ? customPath : lucidePath);
    if (!file.open(QIODevice::ReadOnly))
        return QPixmap();
    QByteArray data = file.readAll();
    file.close();

    const QColor primary = !enabled ? QColor(104, 112, 122)
                                    : (active ? (darkActive ? QColor(10, 10, 12)
                                                            : QColor(245, 250, 255))
                                              : QColor(202, 224, 246));
    const QColor secondary = !enabled ? QColor(92, 100, 110)
                                      : (active ? QColor(214, 238, 255) : QColor(146, 176, 202));
    const QColor accent = !enabled ? QColor(88, 96, 106)
                                   : (active ? QColor(178, 232, 255) : QColor(74, 154, 230));
    QImage image(72, 72, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (custom)
    {
        data.replace("%PRIMARY%", primary.name().toLatin1());
        data.replace("%SECONDARY%", secondary.name().toLatin1());
        data.replace("%ACCENT%", accent.name().toLatin1());
        data.replace("%FILL%", accent.name().toLatin1());
        QSvgRenderer renderer(data);
        QPainter painter(&image);
        renderer.render(&painter);
    }
    else
    {
        QSvgRenderer renderer(data);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(image.rect(), primary);
    }
    QPixmap pm = QPixmap::fromImage(image);
    cache.insert(key, pm);
    return pm;
}
}

QImage VrPanel::render(double scale) const
{
    scale = qBound(0.5, scale, 4.0);
    const int pxWidth = qMax(1, int(qRound(m_width * scale)));
    const int pxHeight = qMax(1, int(qRound(m_height * scale)));
    QImage image(pxWidth, pxHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale, scale);

    auto mixColor = [](const QColor &a, const QColor &b, double t) {
        t = qBound(0.0, t, 1.0);
        return QColor(int(a.red() + (b.red() - a.red()) * t),
                      int(a.green() + (b.green() - a.green()) * t),
                      int(a.blue() + (b.blue() - a.blue()) * t),
                      int(a.alpha() + (b.alpha() - a.alpha()) * t));
    };

    QPainterPath bg;
    const double bgRadius = m_pillBackground ? (m_height - 2) * 0.5 : 18.0;
    bg.addRoundedRect(QRectF(1, 1, m_width - 2, m_height - 2), bgRadius, bgRadius);
    p.fillPath(bg, QColor(18, 24, 34, 232));
    p.setPen(QPen(QColor(88, 120, 156, 230), 2));
    p.drawPath(bg);

    QFont titleFont;
    titleFont.setPixelSize(qMax(20, qRound(28 * m_fontScale)));
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.setPen(QColor(234, 242, 250));
    if (!m_title.isEmpty())
        p.drawText(QRectF(kMargin, 8, m_width - 2 * kMargin, 44),
                   Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetrics(titleFont).elidedText(m_title, Qt::ElideRight, m_width - 2 * kMargin));

    QFont labelFont;
    labelFont.setPixelSize(qMax(13, qRound(21 * m_fontScale)));

    const double tabEase = vrEaseOutCubic(m_tabContentAnim);
    auto drawRipple = [&](const VrWidget &w, const QRectF &r, double radius)
    {
        if (w.rippleAnim <= 0.002)
            return;
        const double life = qBound(0.0, w.rippleAnim, 1.0);
        const double progress = 1.0 - life;
        const double maxR = qMax(r.width(), r.height()) * 0.72;
        const double rr = maxR * (0.18 + 0.82 * vrEaseOutCubic(progress));
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(r, radius, radius);
        p.setClipPath(clip);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, int(86.0 * life * life)));
        p.drawEllipse(r.center(), rr, rr);
        p.restore();
    };

    for (const VrWidget &w : m_widgets)
    {
        if (w.tab >= 0 && w.tab != m_currentTab)
            continue;
        const bool fadingTab = (w.tab >= 0 && w.tab == m_currentTab &&
                                m_tabContentAnim < 0.999);
        if (fadingTab)
        {
            p.save();
            p.setOpacity(p.opacity() * tabEase);
            p.translate(0.0, (1.0 - tabEase) * 14.0);
        }
        const double hover = qBound(0.0, w.hoverAnim, 1.0);
        const double press = qBound(0.0, w.pressAnim, 1.0);
        const double toggle = qBound(0.0, w.toggleAnim, 1.0);
        const QColor textColor = w.enabled ? QColor(226, 234, 243) : QColor(120, 128, 138);
        const QColor accentBase = w.enabled ? QColor(74, 154, 230) : QColor(80, 86, 96);
        const QColor accent = mixColor(accentBase, w.enabled ? QColor(154, 224, 255) : accentBase, hover);
        p.setFont(labelFont);
        p.setPen(textColor);
        const QRectF r = w.rect;
        switch (w.type)
        {
        case VrWidgetType::Label:
            p.drawText(r, Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width())));
            break;
        case VrWidgetType::Button:
        {
            QColor fill = !w.enabled ? QColor(48, 54, 62) : QColor(50, 104, 164);
            if (w.enabled)
            {
                fill = mixColor(fill, QColor(68, 140, 210), hover);
                fill = mixColor(fill, QColor(42, 96, 150), press);
            }
            const QRectF body = r.adjusted(0, 4 + press * 1.4, 0, -4 + press * 1.4);
            p.setPen(QPen(accent, 1.5 + 1.0 * hover));
            p.setBrush(fill);
            p.drawRoundedRect(body, 10, 10);
            drawRipple(w, body, 10);
            p.setPen(textColor);
            p.drawText(body, Qt::AlignCenter,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(body.width() - 24)));
            break;
        }
        case VrWidgetType::Toggle:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 112, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 118)));
            const QRectF track(r.right() - 96, r.center().y() - 20 - press * 1.0, 96, 42);
            QColor trackFill = mixColor(QColor(54, 62, 72), QColor(52, 158, 112), toggle);
            if (!w.enabled)
                trackFill = QColor(48, 54, 62);
            const QColor trackBorder = w.enabled
                    ? mixColor(QColor(110, 126, 144), QColor(168, 238, 212), hover * 0.75)
                    : QColor(80, 86, 96);
            p.setPen(QPen(trackBorder, 1.8 + 0.6 * hover));
            p.setBrush(trackFill);
            p.drawRoundedRect(track, 21, 21);
            const double knobX = track.left() + 21.0 + (track.width() - 42.0) * toggle;
            const double knobR = 16.0 - press * 1.2;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(240, 246, 252));
            p.drawEllipse(QPointF(knobX, track.center().y()), knobR, knobR);
            if (hover > 0.01 && w.enabled)
            {
                QColor highlight(150, 220, 255);
                highlight.setAlpha(int(215.0 * hover));
                p.setPen(QPen(highlight, 2.2));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(0, 1, 0, -1), 12, 12);
            }
            break;
        }
        case VrWidgetType::Slider:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 108, 40),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 112)));
            const double frac = qBound(0.0, w.valueAnim, 1.0);
            const QRectF track = sliderTrackRect(r);
            p.setPen(QPen(QColor(90, 114, 142), 1.5));
            p.setBrush(QColor(46, 56, 70));
            p.drawRoundedRect(track, 11, 11);
            p.setPen(Qt::NoPen);
            p.setBrush(w.enabled ? mixColor(QColor(70, 156, 235), QColor(110, 190, 255), hover * 0.5)
                                 : QColor(90, 96, 104));
            p.drawRoundedRect(QRectF(track.left(), track.top(),
                                     qMax(22.0, track.width() * frac), track.height()), 11, 11);
            const double knobX = track.left() + track.width() * frac;
            if (hover > 0.01 && w.enabled)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(130, 214, 255, int(58.0 * hover)));
                p.drawEllipse(QPointF(knobX, track.center().y()), 23.0 + 2.0 * hover,
                              23.0 + 2.0 * hover);
            }
            const double knobR = 17.0 + 1.3 * hover - 2.2 * press;
            p.setBrush(QColor(240, 246, 252));
            p.setPen(QPen(QColor(20, 30, 40), 1.5));
            p.drawEllipse(QPointF(knobX, track.center().y()), knobR, knobR);
            if (hover > 0.01 && w.enabled)
            {
                QColor highlight(150, 220, 255);
                highlight.setAlpha(int(210.0 * hover));
                p.setPen(QPen(highlight, 2));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(0, 1, 0, -1), 12, 12);
            }
            p.setFont(labelFont);
            p.setPen(textColor);
            const QString valueText = (w.step >= 1.0 && qAbs(w.maximum - w.minimum) >= 10.0)
                    ? QString::number(w.value, 'f', 0)
                    : QString::number(w.value, 'f', 2);
            p.drawText(QRectF(r.right() - 98, r.top() + 48, 98, 38),
                       Qt::AlignVCenter | Qt::AlignRight, valueText);
            break;
        }
        case VrWidgetType::Stepper:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 212, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 216)));
            const QRectF minus = stepperMinusRect(r);
            const QRectF plus = stepperPlusRect(r);
            QColor boxFill = w.enabled ? QColor(48, 80, 112) : QColor(48, 54, 62);
            if (w.enabled)
            {
                boxFill = mixColor(boxFill, QColor(62, 118, 170), hover);
                boxFill = mixColor(boxFill, QColor(38, 92, 148), press);
            }
            p.setBrush(boxFill);
            p.setPen(QPen(accent, 1.2 + 0.7 * hover));
            p.drawRoundedRect(minus, 8, 8);
            p.drawRoundedRect(plus, 8, 8);
            drawRipple(w, QRectF(minus.topLeft(), plus.bottomRight()), 8);
            p.setPen(textColor);
            p.drawText(minus, Qt::AlignCenter, QStringLiteral("-"));
            p.drawText(plus, Qt::AlignCenter, QStringLiteral("+"));
            p.drawText(QRectF(minus.right(), r.top(), plus.left() - minus.right(), r.height()), Qt::AlignCenter,
                       QString::number(w.value, 'f', 2));
            if (hover > 0.01 && w.enabled)
            {
                QColor highlight(150, 220, 255);
                highlight.setAlpha(int(160.0 * hover));
                p.setPen(QPen(highlight, 1.6));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(0, 1, 0, -1), 10, 10);
            }
            break;
        }
        case VrWidgetType::List:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width(), 24), Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width())));
            p.setPen(QPen(accent, 1.2 + 0.5 * hover));
            p.setBrush(QColor(28, 36, 48));
            p.drawRoundedRect(QRectF(r.left(), r.top() + 26, r.width(), r.height() - 26), 8, 8);
            const QRectF listBox(r.left(), r.top() + 26, r.width(), r.height() - 26);
            if (!w.items.isEmpty())
            {
                const double selRow = qBound(0.0, w.selectedAnim, double(w.items.size() - 1));
                const QRectF highlight(r.left() + 8, r.top() + 32 + selRow * 28,
                                       r.width() - 16, 26);
                p.save();
                QPainterPath clip;
                clip.addRoundedRect(listBox, 8, 8);
                p.setClipPath(clip);
                p.setPen(Qt::NoPen);
                p.setBrush(w.enabled ? QColor(58, 118, 180) : QColor(70, 76, 84));
                p.drawRoundedRect(highlight, 5, 5);
                drawRipple(w, listBox, 8);
                p.restore();
            }
            for (int i = 0; i < w.items.size(); ++i)
            {
                const QRectF row(r.left() + 8, r.top() + 32 + i * 28, r.width() - 16, 26);
                if (row.bottom() > r.bottom())
                    break;
                p.setPen(textColor);
                p.drawText(row.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           QFontMetrics(labelFont).elidedText(w.items.at(i), Qt::ElideRight,
                                                              int(row.width() - 16)));
            }
            if (hover > 0.01 && w.enabled)
            {
                QColor highlight(150, 220, 255);
                highlight.setAlpha(int(165.0 * hover));
                p.setPen(QPen(highlight, 1.6));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(0, 1, 0, -1), 10, 10);
            }
            break;
        }
        case VrWidgetType::ColorSwatch:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 80, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 84)));
            const QRectF swatch(r.right() - 64 + press * 1.5, r.top() + 8 + press * 1.5,
                                64 - press * 3.0, r.height() - 16 - press * 3.0);
            p.setPen(QPen(mixColor(QColor(210, 220, 230), QColor(165, 230, 255), hover),
                          1.5 + 0.8 * hover));
            p.setBrush(QColor::fromRgba(quint32(w.value)));
            p.drawRoundedRect(swatch, 8, 8);
            if (hover > 0.01 && w.enabled)
            {
                QColor highlight(150, 220, 255);
                highlight.setAlpha(int(150.0 * hover));
                p.setPen(QPen(highlight, 1.6));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(0, 1, 0, -1), 10, 10);
            }
            break;
        }
        case VrWidgetType::Selector:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 304, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 308)));
            const QRectF pill = selectorPillRect(r);
            p.setPen(QPen(w.enabled
                          ? mixColor(QColor(86, 126, 170), QColor(150, 215, 255), hover)
                          : QColor(70, 76, 84), 1.8 + 0.5 * hover));
            p.setBrush(QColor(30, 40, 54));
            p.drawRoundedRect(pill, 16, 16);
            const QRectF leftRect = selectorLeftRect(r);
            const QRectF rightRect = selectorRightRect(r);
            const QColor arrowColor = w.enabled
                    ? mixColor(QColor(205, 228, 250), QColor(255, 255, 255), hover)
                    : QColor(110, 118, 128);
            p.setPen(QPen(arrowColor, 3.0 + 0.4 * press, Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
            const double cy = leftRect.center().y();
            const double lx = leftRect.center().x() + press * 2.0;
            p.drawLine(QPointF(lx + 7, cy - 11), QPointF(lx - 6, cy));
            p.drawLine(QPointF(lx - 6, cy), QPointF(lx + 7, cy + 11));
            const double rx = rightRect.center().x() - press * 2.0;
            p.drawLine(QPointF(rx - 7, cy - 11), QPointF(rx + 6, cy));
            p.drawLine(QPointF(rx + 6, cy), QPointF(rx - 7, cy + 11));
            drawRipple(w, pill, 16);
            const QString valueText = w.items.isEmpty() ? QString()
                    : w.items.value(qBound(0, w.selected, w.items.size() - 1));
            const double delta = qBound(-1.0, w.selectedAnim - double(w.selected), 1.0);
            p.save();
            p.setOpacity(p.opacity() * qBound(0.2, 1.0 - qAbs(delta) * 0.55, 1.0));
            p.translate(delta * 14.0, 0.0);
            QFont selectorFont;
            selectorFont.setPixelSize(qMax(12, qRound(18 * m_fontScale)));
            p.setFont(selectorFont);
            p.setPen(textColor);
            p.drawText(QRectF(leftRect.right() + 4, pill.top(),
                             rightRect.left() - leftRect.right() - 8, pill.height()),
                       Qt::AlignCenter,
                       QFontMetrics(selectorFont).elidedText(valueText, Qt::ElideRight,
                                                             int(rightRect.left() - leftRect.right() - 12)));
            p.restore();
            if (hover > 0.01 && w.enabled)
            {
                QColor highlight(150, 220, 255);
                highlight.setAlpha(int(185.0 * hover));
                p.setPen(QPen(highlight, 2));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(0, 1, 0, -1), 12, 12);
            }
            break;
        }
        case VrWidgetType::TabButton:
        {
            QColor fill = mixColor(QColor(24, 34, 48), QColor(42, 104, 166), toggle);
            if (!w.enabled)
                fill = QColor(34, 40, 48);
            else
            {
                fill = mixColor(fill, QColor(46, 74, 104), hover * (1.0 - toggle));
                fill = mixColor(fill, QColor(42, 96, 150), press);
            }
            const QColor border = mixColor(QColor(70, 98, 130), QColor(150, 220, 255), toggle);
            p.setPen(QPen(mixColor(border, QColor(127, 200, 255), hover * (1.0 - toggle)),
                          1.2 + 0.8 * toggle + 0.5 * hover));
            p.setBrush(fill);
            p.drawRoundedRect(r, 10, 10);
            drawRipple(w, r, 10);
            p.setPen(mixColor(QColor(190, 204, 220), QColor(245, 250, 255), toggle));
            p.drawText(r.adjusted(6, 0, -6, 0), Qt::AlignCenter,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight,
                                                          int(r.width() - 12)));
            break;
        }
        case VrWidgetType::ModeButton:
        {
            const QColor pillColor = (w.icon == VrIconType::Design)
                    ? QColor(45, 140, 255) : QColor(61, 214, 140);
            if (toggle > 0.001)
            {
                p.save();
                p.setOpacity(p.opacity() * toggle);
                p.setPen(Qt::NoPen);
                p.setBrush(pillColor);
                p.drawRoundedRect(r.adjusted(1, 1, -1, -1),
                                  (r.height() - 2) * 0.5, (r.height() - 2) * 0.5);
                p.restore();
            }
            if (hover > 0.01 && toggle < 0.999)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255, int(30.0 * hover * (1.0 - toggle))));
                p.drawRoundedRect(r.adjusted(1, 1, -1, -1),
                                  (r.height() - 2) * 0.5, (r.height() - 2) * 0.5);
            }
            drawRipple(w, r.adjusted(1, 1, -1, -1), (r.height() - 2) * 0.5);
            const bool darkActive = w.icon == VrIconType::Operate && w.boolValue;
            const QPixmap iconPixmap = renderVrIcon(w.icon, true, w.boolValue, darkActive);
            QFont modeFont;
            modeFont.setPixelSize(qMax(13, qRound(21 * m_fontScale)));
            modeFont.setWeight(QFont::Medium);
            p.setFont(modeFont);
            const QFontMetrics fm(modeFont);
            const int textWidth = fm.horizontalAdvance(w.label);
            const int iconWidth = iconPixmap.isNull() ? 0 : 34;
            const int gap = iconPixmap.isNull() ? 0 : 8;
            const int total = textWidth + iconWidth + gap;
            const int startX = int(r.center().x() - total * 0.5);
            const QColor textColorBlend = mixColor(QColor(190, 202, 216),
                    darkActive ? QColor(10, 10, 12) : QColor(255, 255, 255), toggle);
            if (!iconPixmap.isNull())
                p.drawPixmap(QRect(startX, int(r.center().y() - 17 + press * 1.5), 34, 34),
                             iconPixmap);
            p.setPen(textColorBlend);
            p.drawText(QRect(startX + iconWidth + gap, r.top(),
                             textWidth + 4, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft, w.label);
            break;
        }
        case VrWidgetType::IconButton:
        {
            QColor fill = !w.enabled ? QColor(34, 40, 48)
                    : mixColor(QColor(26, 36, 50), QColor(42, 104, 166), toggle);
            if (w.enabled)
            {
                fill = mixColor(fill, QColor(48, 78, 112), hover);
                fill = mixColor(fill, QColor(40, 92, 146), press);
            }
            const QColor borderBase = mixColor(w.enabled ? QColor(68, 92, 120) : QColor(50, 58, 68),
                                               QColor(150, 220, 255), toggle);
            const QColor border = mixColor(borderBase,
                                           w.enabled ? QColor(132, 204, 255) : borderBase, hover);
            const double inset = 2.0 + press * 1.2;
            const QRectF body = r.adjusted(inset, inset, -inset, -inset);
            p.setPen(QPen(border, 1.5 + 0.9 * toggle + 0.5 * hover));
            p.setBrush(fill);
            p.drawRoundedRect(body, 14, 14);
            drawRipple(w, body, 14);
            const QPixmap iconPixmap = renderVrIcon(w.icon, w.enabled, w.boolValue);
            const QRectF iconBox(body.center().x() - 31, body.top() + 11 - press * 1.5, 62, 62);
            if (!iconPixmap.isNull())
                p.drawPixmap(iconBox.toRect(), iconPixmap);
            QFont iconTextFont;
            iconTextFont.setPixelSize(qMax(12, qRound(18 * m_fontScale)));
            p.setFont(iconTextFont);
            p.setPen(w.enabled ? QColor(228, 236, 246) : QColor(112, 120, 130));
            const QRectF textRect(r.left() + 6, body.top() + 80, r.width() - 12,
                                  body.height() - 86);
            p.drawText(textRect, Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(iconTextFont).elidedText(w.label, Qt::ElideRight,
                                                             int(textRect.width())));
            break;
        }
        }
        if (fadingTab)
            p.restore();
    }

    if (!m_tabs.isEmpty() && !m_tabWidgets.isEmpty())
    {
        const int count = m_tabWidgets.size();
        const double pos = qBound(0.0, m_tabIndicatorPos, double(count - 1));
        const int i0 = qBound(0, int(qFloor(pos)), count - 1);
        const int i1 = qBound(0, i0 + 1, count - 1);
        const double frac = pos - double(i0);
        auto tabRect = [&](int i) -> QRectF {
            const int idx = m_tabWidgets.value(i, -1);
            return (idx >= 0 && idx < m_widgets.size()) ? m_widgets.at(idx).rect : QRectF();
        };
        const QRectF r0 = tabRect(i0);
        const QRectF r1 = tabRect(i1);
        if (r0.isValid() && r1.isValid())
        {
            const double cx = r0.center().x() + (r1.center().x() - r0.center().x()) * frac;
            const double width = qMax(18.0, (r0.width() + (r1.width() - r0.width()) * frac) * 0.42);
            const QRectF line(cx - width * 0.5, m_tabTop + kTabHeight - 4.0, width, 4.0);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(120, 205, 255, 220));
            p.drawRoundedRect(line, 2, 2);
        }
    }
    p.end();
    return image;
}
} // namespace vr
} // namespace preview3d
