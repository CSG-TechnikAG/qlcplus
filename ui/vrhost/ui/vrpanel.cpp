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

QRectF stepperMinusRect(const QRectF &r)
{
    return QRectF(r.right() - 140, r.top() + 6, 58, r.height() - 12);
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
    m_widgets.clear();
    m_hover = -1;
    m_pressed = -1;
    m_columnsActive = false;
    m_columnCount = 1;
    m_currentColumn = 0;
    m_lastColumn = 0;
    m_columnY.clear();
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

int VrPanel::addWidget(const VrWidget &widget)
{
    VrWidget w = widget;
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

const VrWidget *VrPanel::widget(const QString &id) const
{
    for (const VrWidget &w : m_widgets)
        if (!id.isEmpty() && w.id == id)
            return &w;
    return nullptr;
}

VrWidget *VrPanel::widget(const QString &id)
{
    for (VrWidget &w : m_widgets)
        if (!id.isEmpty() && w.id == id)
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
            w->value = qBound(w->minimum, value, w->maximum);
        else if (w->type == VrWidgetType::ColorSwatch)
            w->value = value;
    }
}

void VrPanel::setBool(const QString &id, bool value)
{
    if (VrWidget *w = widget(id))
        w->boolValue = value;
}

void VrPanel::setItems(const QString &id, const QStringList &items, int selected)
{
    if (VrWidget *w = widget(id))
    {
        w->items = items;
        w->selected = qBound(0, selected, qMax(0, items.size() - 1));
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
        if (w.type != VrWidgetType::Label && w.rect.contains(QPointF(x, y)))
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
    event.widgetId = w->id;
    event.type = w->type;
    return event.changed;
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
    case VrIconType::Align:   return QStringLiteral("vr-align");
    case VrIconType::Cog:     return QStringLiteral("settings-2");
    case VrIconType::Design:  return QStringLiteral("pencil-ruler");
    case VrIconType::Operate: return QStringLiteral("play");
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
    for (const VrWidget &w : m_widgets)
    {
        const QColor textColor = w.enabled ? QColor(226, 234, 243) : QColor(120, 128, 138);
        const QColor accent = w.enabled ? QColor(74, 154, 230) : QColor(80, 86, 96);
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
            const QColor fill = !w.enabled ? QColor(48, 54, 62)
                    : (w.pressed ? QColor(42, 96, 150)
                                 : (w.hovered ? QColor(66, 136, 205) : QColor(50, 104, 164)));
            p.setPen(QPen(accent, 1.5));
            p.setBrush(fill);
            p.drawRoundedRect(r.adjusted(0, 4, 0, -4), 10, 10);
            p.setPen(textColor);
            p.drawText(r, Qt::AlignCenter,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 24)));
            break;
        }
        case VrWidgetType::Toggle:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 112, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 118)));
            const QRectF track(r.right() - 96, r.center().y() - 20, 96, 42);
            p.setPen(QPen(QColor(110, 126, 144), 1.8));
            p.setBrush(w.boolValue && w.enabled ? QColor(52, 158, 112)
                                                 : QColor(54, 62, 72));
            p.drawRoundedRect(track, 21, 21);
            p.setBrush(QColor(240, 246, 252));
            const double knobX = w.boolValue ? track.right() - 21 : track.left() + 21;
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(knobX, track.center().y()), 16, 16);
            if (w.hovered && w.enabled)
            {
                p.setPen(QPen(QColor(150, 220, 255), 2.2));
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
            const double range = qMax(1e-9, w.maximum - w.minimum);
            const double frac = qBound(0.0, (w.value - w.minimum) / range, 1.0);
            const QRectF track = sliderTrackRect(r);
            p.setPen(QPen(QColor(90, 114, 142), 1.5));
            p.setBrush(QColor(46, 56, 70));
            p.drawRoundedRect(track, 11, 11);
            p.setPen(Qt::NoPen);
            p.setBrush(w.enabled ? QColor(70, 156, 235) : QColor(90, 96, 104));
            p.drawRoundedRect(QRectF(track.left(), track.top(),
                                     qMax(22.0, track.width() * frac), track.height()), 11, 11);
            const double knobX = track.left() + track.width() * frac;
            p.setBrush(QColor(240, 246, 252));
            p.setPen(QPen(QColor(20, 30, 40), 1.5));
            p.drawEllipse(QPointF(knobX, track.center().y()), 17, 17);
            if (w.hovered && w.enabled)
            {
                p.setPen(QPen(QColor(150, 220, 255), 2));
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
            p.drawText(QRectF(r.left(), r.top(), r.width() - 150, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 154)));
            const QRectF minus = stepperMinusRect(r);
            const QRectF plus = stepperPlusRect(r);
            p.setBrush(w.enabled ? QColor(48, 80, 112) : QColor(48, 54, 62));
            p.setPen(QPen(accent, 1.2));
            p.drawRoundedRect(minus, 8, 8);
            p.drawRoundedRect(plus, 8, 8);
            p.setPen(textColor);
            p.drawText(minus, Qt::AlignCenter, QStringLiteral("-"));
            p.drawText(plus, Qt::AlignCenter, QStringLiteral("+"));
            p.drawText(QRectF(r.right() - 80, r.top(), 70, r.height()), Qt::AlignCenter,
                       QString::number(w.value, 'f', 2));
            break;
        }
        case VrWidgetType::List:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width(), 24), Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width())));
            p.setPen(QPen(accent, 1.2));
            p.setBrush(QColor(28, 36, 48));
            p.drawRoundedRect(QRectF(r.left(), r.top() + 26, r.width(), r.height() - 26), 8, 8);
            for (int i = 0; i < w.items.size(); ++i)
            {
                const QRectF row(r.left() + 8, r.top() + 32 + i * 28, r.width() - 16, 26);
                if (row.bottom() > r.bottom())
                    break;
                if (i == w.selected)
                {
                    p.setPen(Qt::NoPen);
                    p.setBrush(w.enabled ? QColor(58, 118, 180) : QColor(70, 76, 84));
                    p.drawRoundedRect(row, 5, 5);
                }
                p.setPen(textColor);
                p.drawText(row.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           QFontMetrics(labelFont).elidedText(w.items.at(i), Qt::ElideRight,
                                                              int(row.width() - 16)));
            }
            break;
        }
        case VrWidgetType::ColorSwatch:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 80, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 84)));
            p.setPen(QPen(QColor(210, 220, 230), 1.5));
            p.setBrush(QColor::fromRgba(quint32(w.value)));
            p.drawRoundedRect(QRectF(r.right() - 64, r.top() + 8, 64, r.height() - 16), 8, 8);
            break;
        }
        case VrWidgetType::Selector:
        {
            p.drawText(QRectF(r.left(), r.top(), r.width() - 304, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(labelFont).elidedText(w.label, Qt::ElideRight, int(r.width() - 308)));
            const QRectF pill = selectorPillRect(r);
            p.setPen(QPen(w.enabled ? QColor(86, 126, 170) : QColor(70, 76, 84), 1.8));
            p.setBrush(QColor(30, 40, 54));
            p.drawRoundedRect(pill, 16, 16);
            const QRectF leftRect = selectorLeftRect(r);
            const QRectF rightRect = selectorRightRect(r);
            p.setPen(QPen(w.enabled ? QColor(205, 228, 250) : QColor(110, 118, 128), 3.0,
                          Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const double cy = leftRect.center().y();
            const double lx = leftRect.center().x();
            p.drawLine(QPointF(lx + 7, cy - 11), QPointF(lx - 6, cy));
            p.drawLine(QPointF(lx - 6, cy), QPointF(lx + 7, cy + 11));
            const double rx = rightRect.center().x();
            p.drawLine(QPointF(rx - 7, cy - 11), QPointF(rx + 6, cy));
            p.drawLine(QPointF(rx + 6, cy), QPointF(rx - 7, cy + 11));
            const QString valueText = w.items.isEmpty() ? QString()
                    : w.items.value(qBound(0, w.selected, w.items.size() - 1));
            QFont selectorFont;
            selectorFont.setPixelSize(qMax(12, qRound(18 * m_fontScale)));
            p.setFont(selectorFont);
            p.setPen(textColor);
            p.drawText(QRectF(leftRect.right() + 4, pill.top(),
                             rightRect.left() - leftRect.right() - 8, pill.height()),
                       Qt::AlignCenter,
                       QFontMetrics(selectorFont).elidedText(valueText, Qt::ElideRight,
                                                             int(rightRect.left() - leftRect.right() - 12)));
            if (w.hovered && w.enabled)
            {
                p.setPen(QPen(QColor(150, 220, 255), 2));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(0, 1, 0, -1), 12, 12);
            }
            break;
        }
        case VrWidgetType::ModeButton:
        {
            const QColor pillColor = (w.icon == VrIconType::Design)
                    ? QColor(45, 140, 255) : QColor(61, 214, 140);
            if (w.boolValue)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(pillColor);
                p.drawRoundedRect(r.adjusted(1, 1, -1, -1),
                                  (r.height() - 2) * 0.5, (r.height() - 2) * 0.5);
            }
            else if (w.hovered)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255, 26));
                p.drawRoundedRect(r.adjusted(1, 1, -1, -1),
                                  (r.height() - 2) * 0.5, (r.height() - 2) * 0.5);
            }
            const bool darkActive = w.boolValue && w.icon == VrIconType::Operate;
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
            const QColor textColor = w.boolValue
                    ? (darkActive ? QColor(10, 10, 12) : QColor(255, 255, 255))
                    : QColor(190, 202, 216);
            if (!iconPixmap.isNull())
                p.drawPixmap(QRect(startX, int(r.center().y() - 17), 34, 34), iconPixmap);
            p.setPen(textColor);
            p.drawText(QRect(startX + iconWidth + gap, r.top(),
                             textWidth + 4, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft, w.label);
            break;
        }
        case VrWidgetType::IconButton:
        {
            const QColor fill = !w.enabled ? QColor(34, 40, 48)
                    : (w.pressed ? QColor(40, 92, 146)
                                 : (w.boolValue ? QColor(42, 104, 166)
                                                : (w.hovered ? QColor(48, 78, 112)
                                                             : QColor(26, 36, 50))));
            const QColor border = w.boolValue && w.enabled ? QColor(150, 220, 255)
                    : (w.hovered && w.enabled ? QColor(110, 178, 238)
                                              : QColor(68, 92, 120));
            p.setPen(QPen(border, w.boolValue ? 2.4 : 1.5));
            p.setBrush(fill);
            p.drawRoundedRect(r.adjusted(2, 2, -2, -2), 14, 14);
            const QPixmap iconPixmap = renderVrIcon(w.icon, w.enabled, w.boolValue);
            const QRectF iconBox(r.center().x() - 31, r.top() + 11, 62, 62);
            if (!iconPixmap.isNull())
                p.drawPixmap(iconBox.toRect(), iconPixmap);
            QFont iconTextFont;
            iconTextFont.setPixelSize(qMax(12, qRound(18 * m_fontScale)));
            p.setFont(iconTextFont);
            p.setPen(w.enabled ? QColor(228, 236, 246) : QColor(112, 120, 130));
            const QRectF textRect(r.left() + 6, r.top() + 80, r.width() - 12, r.height() - 86);
            p.drawText(textRect, Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(iconTextFont).elidedText(w.label, Qt::ElideRight, int(textRect.width())));
            break;
        }
        }
    }
    p.end();
    return image;
}

} // namespace vr
} // namespace preview3d
