/*
  Q Light Controller Plus
  musicfocusdialog.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QDialogButtonBox>
#include <QSignalBlocker>
#include <QPushButton>
#include <QJsonObject>
#include <QComboBox>
#include <QSpinBox>
#include <QSlider>
#include <QLayout>
#include <QLabel>
#include <QTimer>

#include "musicfocusdialog.h"
#include "vclivemusic.h"
#include "musicmodeengine.h"
#include "fixture.h"

MusicFocusDialog::MusicFocusDialog(VCLiveMusic *widget)
    : QDialog(widget->window(), Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint)
    , m_widget(widget)
    , m_step(0)
    , m_changed(false)
    , m_timer(new QTimer(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Focus of the gobos"));
    setMinimumWidth(420);

    QVBoxLayout *layout = new QVBoxLayout(this);
    QLabel *intro = new QLabel(tr("One moving head shows a gobo at several distances. Move the slider until the picture "
                                  "is sharp. One head is enough for all lamps of the same type. "
                                  "The other lights of the show stay dark meanwhile."), this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_lampCombo = new QComboBox(this);
    m_lampCombo->setObjectName("focusLampCombo");
    layout->addWidget(m_lampCombo);

    m_stepLabel = new QLabel(this);
    m_stepLabel->setObjectName("focusStepLabel");
    m_stepLabel->setWordWrap(true);
    QFont bold = m_stepLabel->font();
    bold.setBold(true);
    m_stepLabel->setFont(bold);
    layout->addWidget(m_stepLabel);

    QHBoxLayout *row = new QHBoxLayout;
    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setObjectName("focusSlider");
    m_slider->setRange(0, 255);
    m_slider->setPageStep(8);
    row->addWidget(m_slider, 1);
    m_spin = new QSpinBox(this);
    m_spin->setRange(0, 255);
    row->addWidget(m_spin);
    layout->addLayout(row);

    QHBoxLayout *buttons = new QHBoxLayout;
    m_backButton = new QPushButton(tr("Back"), this);
    m_backButton->setObjectName("focusBackButton");
    m_skipButton = new QPushButton(tr("Skip"), this);
    m_skipButton->setObjectName("focusSkipButton");
    m_skipButton->setToolTip(tr("The picture cannot be seen here, or never gets sharp"));
    m_sharpButton = new QPushButton(tr("Sharp, next"), this);
    m_sharpButton->setObjectName("focusSharpButton");
    m_sharpButton->setDefault(true);
    buttons->addWidget(m_backButton);
    buttons->addWidget(m_skipButton);
    buttons->addStretch(1);
    buttons->addWidget(m_sharpButton);
    layout->addLayout(buttons);

    m_curveLabel = new QLabel(this);
    m_curveLabel->setObjectName("focusCurveLabel");
    m_curveLabel->setWordWrap(true);
    layout->addWidget(m_curveLabel);
    layout->addStretch(1);

    QDialogButtonBox *box = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    m_saveButton = box->button(QDialogButtonBox::Save);
    m_saveButton->setAutoDefault(false);
    box->button(QDialogButtonBox::Cancel)->setAutoDefault(false);
    layout->addWidget(box);
    connect(box, &QDialogButtonBox::accepted, this, &MusicFocusDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &MusicFocusDialog::reject);

    for (const MusicMode::RigFixture &rf : widget->conceptEngine()->rig().fixtures())
    {
        if (VCLiveMusic::canFocusGobos(rf))
            m_lampCombo->addItem(rf.name, rf.id);
    }

    m_slider->setValue(127);
    m_spin->setValue(127);
    connect(m_lampCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MusicFocusDialog::slotLampChanged);
    connect(m_slider, &QSlider::valueChanged, m_spin, &QSpinBox::setValue);
    connect(m_spin, QOverload<int>::of(&QSpinBox::valueChanged), m_slider, &QSlider::setValue);
    connect(m_slider, &QSlider::valueChanged, this, &MusicFocusDialog::send);
    connect(m_backButton, &QPushButton::clicked, this, [this]() { showStep(m_step - 1); });
    connect(m_skipButton, &QPushButton::clicked, this, [this]() { showStep(m_step + 1); });
    connect(m_sharpButton, &QPushButton::clicked, this, &MusicFocusDialog::slotSharp);
    m_timer->setInterval(150);
    connect(m_timer, &QTimer::timeout, this, &MusicFocusDialog::slotRefresh);
    m_timer->start();
    slotLampChanged();
}

MusicFocusDialog::~MusicFocusDialog()
{
    m_widget->conceptEngine()->control(QStringLiteral("focus_test"), false);
}

void MusicFocusDialog::slotLampChanged()
{
    m_steps.clear();
    m_curve.clear();
    m_changed = false;
    const MusicMode::Rig &rig = m_widget->conceptEngine()->rig();
    for (const MusicMode::RigFixture &rf : rig.fixtures())
    {
        if (rf.id != m_lampCombo->currentData().toUInt() || m_lampCombo->currentIndex() < 0)
            continue;
        m_curve = m_widget->focusCurve(VCLiveMusic::lampType(rf.fixture));
        const int spots = rig.focusSpots(rf).size();
        for (int wheel = 1; wheel <= 2; wheel++)
        {
            if ((wheel == 1 ? rf.gobo1Slots : rf.gobo2Slots).isEmpty())
                continue;
            for (int spot = 0; spot < spots; spot++)
                m_steps << Step{ wheel, spot };
        }
    }
    showStep(0);
}

void MusicFocusDialog::showStep(int step)
{
    m_step = qBound(0, step, int(m_steps.size()));
    send();
    slotRefresh();
}

void MusicFocusDialog::send()
{
    if (m_step >= m_steps.size())
    {
        m_widget->conceptEngine()->control(QStringLiteral("focus_test"), false);
        return;
    }
    QJsonObject test;
    test.insert("fixture", double(m_lampCombo->currentData().toUInt()));
    test.insert("wheel", m_steps.at(m_step).wheel);
    test.insert("spot", m_steps.at(m_step).spot);
    test.insert("value", m_slider->value());
    m_widget->conceptEngine()->control(QStringLiteral("focus_test"), test);
}

void MusicFocusDialog::slotSharp()
{
    const double distance = m_widget->conceptEngine()->renderer().focusTestDistance();
    if (m_step >= m_steps.size() || distance <= 0.0)
        return;
    MusicMode::addFocusPoint(m_curve, MusicMode::FocusPoint(m_steps.at(m_step).wheel, distance, m_slider->value()));
    m_changed = true;
    showStep(m_step + 1);
}

void MusicFocusDialog::slotRefresh()
{
    const bool done = m_step >= m_steps.size();
    const double distance = done ? -1.0 : m_widget->conceptEngine()->renderer().focusTestDistance();
    QString text;
    if (m_steps.isEmpty())
        text = tr("No moving head with gobos and a focus channel in this preset.");
    else if (done)
        text = m_changed ? tr("Done. Save to use these values in the show.") : tr("Nothing measured.");
    else
    {
        text = m_steps.at(m_step).wheel == 1 ? tr("Picture %1 of %2: fixed gobo") : tr("Picture %1 of %2: rotating gobo");
        text = text.arg(m_step + 1).arg(m_steps.size());
        text += distance > 0.0 ? tr(", %1 m away").arg(distance, 0, 'f', 1) : tr(", the head is moving ...");
    }
    if (m_stepLabel->text() != text)
        m_stepLabel->setText(text);

    m_slider->setEnabled(done == false);
    m_spin->setEnabled(done == false);
    m_backButton->setEnabled(m_step > 0);
    m_skipButton->setEnabled(done == false);
    m_sharpButton->setEnabled(done == false && distance > 0.0);
    m_saveButton->setEnabled(m_changed);

    QStringList lines;
    for (int wheel = 1; wheel <= 2; wheel++)
    {
        QStringList points;
        for (const MusicMode::FocusPoint &p : m_curve)
        {
            if (p.wheel == wheel)
                points << tr("%1 m: %2").arg(p.distance, 0, 'f', 1).arg(p.value);
        }
        if (points.isEmpty() == false)
            lines << (wheel == 1 ? tr("Fixed gobos") : tr("Rotating gobos")) + QStringLiteral(": ") + points.join(QStringLiteral(", "));
    }
    const QString curve = lines.isEmpty() ? tr("Not measured yet: the gobos use a medium focus.") : lines.join(QLatin1Char('\n'));
    if (m_curveLabel->text() != curve)
        m_curveLabel->setText(curve);
}

void MusicFocusDialog::accept()
{
    for (const MusicMode::RigFixture &rf : m_widget->conceptEngine()->rig().fixtures())
    {
        if (m_changed && rf.id == m_lampCombo->currentData().toUInt())
        {
            m_widget->setFocusCurve(VCLiveMusic::lampType(rf.fixture), m_curve);
            break;
        }
    }
    QDialog::accept();
}
