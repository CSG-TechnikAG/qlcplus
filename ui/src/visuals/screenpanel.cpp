/*
  Q Light Controller Plus
  screenpanel.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "screenpanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include "visualmanager.h"

ScreenPanel::ScreenPanel(VisualManager *manager, QWidget *parent)
    : QWidget(parent)
    , m_manager(manager)
    , m_scene(manager->scene())
    , m_updating(false)
{
    setMinimumWidth(290);
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    QLabel *title = new QLabel(tr("Screens"), this);
    QFont f = title->font();
    f.setBold(true);
    title->setFont(f);
    layout->addWidget(title);

    m_enabled = new QCheckBox(tr("Show the visuals on these screens"), this);
    m_enabled->setObjectName("screensEnabled");
    m_enabled->setToolTip(tr("In Operate mode every screen fills the display you chose for it. Without a display nothing opens. A double click on the visuals closes them"));
    layout->addWidget(m_enabled);
    m_status = new QLabel(this);
    m_status->setObjectName("screensStatus");
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    m_list = new QListWidget(this);
    m_list->setObjectName("screensList");
    m_list->setMaximumHeight(130);
    layout->addWidget(m_list);

    QHBoxLayout *buttons = new QHBoxLayout();
    QPushButton *add = new QPushButton(tr("Add screen"), this);
    add->setObjectName("screensAdd");
    m_remove = new QPushButton(tr("Remove"), this);
    m_remove->setObjectName("screensRemove");
    QPushButton *identify = new QPushButton(tr("Identify displays"), this);
    identify->setToolTip(tr("Shows a number on every display for three seconds"));
    buttons->addWidget(add);
    buttons->addWidget(m_remove);
    buttons->addWidget(identify);
    layout->addLayout(buttons);

    m_popOut = new QPushButton(tr("Preview window"), this);
    m_popOut->setObjectName("screenPopOut");
    m_popOut->setCheckable(true);
    m_popOut->setToolTip(tr("Shows the visuals of the selected screen in a window of its own. No display is filled for it"));
    layout->addWidget(m_popOut);

    QScrollArea *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_form = new QWidget(scroll);
    QFormLayout *form = new QFormLayout(m_form);
    form->setContentsMargins(0, 0, 4, 0);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto spin = [this](const char *name, double low, double high, double step, int decimals, const QString &suffix)
    {
        QDoubleSpinBox *s = new QDoubleSpinBox(m_form);
        s->setObjectName(name);
        s->setRange(low, high);
        s->setSingleStep(step);
        s->setDecimals(decimals);
        s->setSuffix(suffix);
        s->setKeyboardTracking(false);
        connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ScreenPanel::slotFieldChanged);
        return s;
    };
    m_name = new QLineEdit(m_form);
    m_type = new QComboBox(m_form);
    for (int t = 0; t < ScreenSurface::TypeCount; t++)
        m_type->addItem(ScreenSurface::typeName(t));
    m_role = new QComboBox(m_form);
    for (int r = 0; r < ScreenSurface::RoleCount; r++)
        m_role->addItem(ScreenSurface::roleName(r));
    m_display = new QComboBox(m_form);
    m_display->setObjectName("screenDisplay");
    m_display->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_display->setMinimumContentsLength(16);
    m_on = new QCheckBox(tr("Switched on"), m_form);
    m_issue = new QLabel(m_form);
    m_issue->setWordWrap(true);
    m_x = spin("screenX", -100, 100, 0.1, 2, tr(" m"));
    m_y = spin("screenY", -100, 100, 0.1, 2, tr(" m"));
    m_z = spin("screenZ", -100, 100, 0.1, 2, tr(" m"));
    m_width = spin("screenWidth", 0.05, 100, 0.1, 2, tr(" m"));
    m_height = spin("screenHeight", 0.05, 100, 0.1, 2, tr(" m"));
    m_yaw = spin("screenYaw", -180, 180, 5, 0, tr(" \u00b0"));
    m_pitch = spin("screenPitch", -90, 90, 5, 0, tr(" \u00b0"));
    m_distance = spin("screenDistance", 0.5, 500, 1, 1, tr(" m"));
    m_distance->setToolTip(tr("From the screen to the last row: decides how large texts have to be"));
    m_latency = spin("screenLatency", 0, 500, 5, 0, tr(" ms"));
    m_latency->setToolTip(tr("Time a picture takes until it is visible. The show sends it that much earlier. "
                             "Typical: LED wall 20 to 40 ms, projector 30 to 100 ms, TV in game mode 15 ms."));
    m_output = spin("screenOutput", 5, 100, 5, 0, tr(" %"));
    m_output->setToolTip(tr("Brightest white of this screen. LED walls and TVs are also limited by the venue of the preset."));

    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Kind"), m_type);
    form->addRow(tr("Task"), m_role);
    form->addRow(tr("Display"), m_display);
    form->addRow(QString(), m_on);
    form->addRow(QString(), m_issue);
    form->addRow(tr("X"), m_x);
    form->addRow(tr("Y"), m_y);
    form->addRow(tr("Height"), m_z);
    form->addRow(tr("Picture width"), m_width);
    form->addRow(tr("Picture height"), m_height);
    form->addRow(tr("Yaw"), m_yaw);
    form->addRow(tr("Pitch"), m_pitch);
    form->addRow(tr("Farthest viewer"), m_distance);
    form->addRow(tr("Delay"), m_latency);
    form->addRow(tr("Brightness"), m_output);
    // turning the wheel scrolls the list of fields. It must never choose a
    // display (or anything else) in passing
    for (QWidget *field : m_form->findChildren<QWidget *>())
        if (qobject_cast<QComboBox *>(field) != NULL || qobject_cast<QDoubleSpinBox *>(field) != NULL)
            field->installEventFilter(this);
    scroll->setWidget(m_form);
    layout->addWidget(scroll, 1);

    connect(m_enabled, &QCheckBox::toggled, this, [this](bool on) { if (m_updating == false) m_scene->setEnabled(on); });
    connect(m_list, &QListWidget::currentRowChanged, this, [this]()
    {
        if (m_updating)
            return;
        loadFields();
        emit selectionChanged(selectedId());
    });
    connect(add, &QPushButton::clicked, this, &ScreenPanel::slotAdd);
    connect(m_popOut, &QPushButton::clicked, this, [this](bool on)
    {
        m_manager->setPopOut(selectedId(), on);
        slotStatus();
    });
    connect(m_remove, &QPushButton::clicked, this, &ScreenPanel::slotRemove);
    connect(identify, &QPushButton::clicked, m_manager, &VisualManager::identifyDisplays);
    connect(m_name, &QLineEdit::editingFinished, this, &ScreenPanel::slotFieldChanged);
    connect(m_on, &QCheckBox::toggled, this, &ScreenPanel::slotFieldChanged);
    for (QComboBox *box : { m_type, m_role, m_display })
        connect(box, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ScreenPanel::slotFieldChanged);
    connect(m_scene, &ScreenScene::changed, this, &ScreenPanel::slotSceneChanged);
    connect(m_manager, &VisualManager::statusChanged, this, &ScreenPanel::slotStatus);
    slotSceneChanged();
}

bool ScreenPanel::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::Wheel)
    {
        event->ignore();        // goes on to the scroll area
        return true;
    }
    return QWidget::eventFilter(object, event);
}

void ScreenPanel::setPopOutVisible(bool visible)
{
    m_popOut->setVisible(visible);
}

int ScreenPanel::selectedId() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item != NULL ? item->data(Qt::UserRole).toInt() : -1;
}

void ScreenPanel::setSelectedId(int id)
{
    m_updating = true;
    m_list->setCurrentRow(-1);
    for (int i = 0; i < m_list->count(); i++)
        if (m_list->item(i)->data(Qt::UserRole).toInt() == id)
            m_list->setCurrentRow(i);
    m_updating = false;
    loadFields();
}

void ScreenPanel::slotSceneChanged()
{
    const int id = selectedId();
    m_updating = true;
    m_enabled->setChecked(m_scene->isEnabled());
    m_list->clear();
    for (const ScreenSurface &s : m_scene->screens())
    {
        QListWidgetItem *item = new QListWidgetItem(s.name, m_list);
        item->setData(Qt::UserRole, s.id);
        if (s.id == id)
            m_list->setCurrentItem(item);
    }
    if (m_list->currentRow() < 0 && m_list->count() > 0)
        m_list->setCurrentRow(0);
    m_updating = false;
    loadFields();
}

void ScreenPanel::slotStatus()
{
    m_status->setText(m_manager->statusText());
    const ScreenSurface *s = m_scene->screen(selectedId());
    m_popOut->setEnabled(s != NULL && m_manager->isSupported());
    m_popOut->setChecked(s != NULL && m_manager->hasPopOut(s->id));
    const QString issue = s != NULL ? m_manager->screenIssue(*s) : QString();
    m_issue->setText(s == NULL ? QString() : (issue.isEmpty() ? tr("On") : issue));
}

void ScreenPanel::fillDisplays(const DisplayIdentity &chosen)
{
    m_displays = DisplayIdentity::connected();
    int row = chosen.find(m_displays) + 1;
    m_display->clear();
    m_display->addItem(tr("None (no full screen)"));
    for (int i = 0; i < m_displays.size(); i++)
        m_display->addItem(tr("%1: %2").arg(i + 1).arg(m_displays.at(i).label()));
    if (row == 0 && chosen.isSet())
    {
        // keep it: it may come back
        m_displays << chosen;
        m_display->addItem(tr("%1 (not connected)").arg(chosen.label()));
        row = m_displays.size();
    }
    m_display->setCurrentIndex(row);
}

void ScreenPanel::loadFields()
{
    const ScreenSurface *s = m_scene->screen(selectedId());
    m_form->setEnabled(s != NULL);
    m_remove->setEnabled(s != NULL);
    if (s != NULL)
    {
        m_updating = true;
        m_name->setText(s->name);
        m_type->setCurrentIndex(s->type);
        m_role->setCurrentIndex(s->role);
        fillDisplays(s->display);
        m_on->setChecked(s->enabled);
        m_x->setValue(s->pos.x());
        m_y->setValue(s->pos.y());
        m_z->setValue(s->pos.z());
        m_width->setValue(s->width);
        m_height->setValue(s->height);
        m_yaw->setValue(s->yaw);
        m_pitch->setValue(s->pitch);
        m_distance->setValue(s->maxDistance);
        m_latency->setValue(s->latencyMs);
        m_output->setValue(100.0 * s->maxOutput);
        m_updating = false;
    }
    slotStatus();
}

void ScreenPanel::slotAdd()
{
    ScreenSurface s;
    // the first one is the main picture; no display is chosen by itself, it
    // could be the one of the operator
    s.role = m_scene->screens().isEmpty() ? ScreenSurface::Main : ScreenSurface::Extension;
    setSelectedId(m_scene->add(s));
    emit selectionChanged(selectedId());
}

void ScreenPanel::slotRemove()
{
    m_scene->remove(selectedId());
    emit selectionChanged(selectedId());
}

void ScreenPanel::slotFieldChanged()
{
    const ScreenSurface *current = m_scene->screen(selectedId());
    if (m_updating || current == NULL)
        return;
    ScreenSurface s = *current;
    if (m_name->text().trimmed().isEmpty() == false)
        s.name = m_name->text().trimmed();
    s.type = m_type->currentIndex();
    s.role = m_role->currentIndex();
    s.display = m_display->currentIndex() > 0 ? m_displays.value(m_display->currentIndex() - 1) : DisplayIdentity();
    s.enabled = m_on->isChecked();
    s.pos = QVector3D(float(m_x->value()), float(m_y->value()), float(m_z->value()));
    s.width = m_width->value();
    s.height = m_height->value();
    s.yaw = m_yaw->value();
    s.pitch = m_pitch->value();
    s.maxDistance = m_distance->value();
    s.latencyMs = m_latency->value();
    s.maxOutput = m_output->value() / 100.0;
    m_scene->replace(s);
}
