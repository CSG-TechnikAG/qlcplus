/*
  Q Light Controller Plus
  musicfocusdialog.h

  Measures the focus of the moving heads: one head throws a gobo at places in
  different distances, somebody turns the slider until it is sharp. From then on
  the show follows the distance on its own, for all heads of the same type.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MUSICFOCUSDIALOG_H
#define MUSICFOCUSDIALOG_H

#include <QDialog>
#include <QVector>

#include "mmfocus.h"

class QPushButton;
class VCLiveMusic;
class QComboBox;
class QSpinBox;
class QSlider;
class QLabel;
class QTimer;

class MusicFocusDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY(MusicFocusDialog)

public:
    explicit MusicFocusDialog(VCLiveMusic *widget);
    ~MusicFocusDialog();

    /** Pictures to measure with the chosen head: gobo wheels x places. */
    int steps() const { return m_steps.size(); }
    int step() const { return m_step; }

public slots:
    void accept() override;

private slots:
    void slotLampChanged();
    void slotSharp();
    void slotRefresh();

private:
    struct Step
    {
        int wheel;
        int spot;
    };

    void showStep(int step);
    void send();

    VCLiveMusic *m_widget;
    QVector<Step> m_steps;
    int m_step;                     //!< steps() = everything is measured
    MusicMode::FocusCurve m_curve;
    bool m_changed;

    QComboBox *m_lampCombo;
    QLabel *m_stepLabel;
    QSlider *m_slider;
    QSpinBox *m_spin;
    QPushButton *m_backButton;
    QPushButton *m_skipButton;
    QPushButton *m_sharpButton;
    QPushButton *m_saveButton;
    QLabel *m_curveLabel;
    QTimer *m_timer;
};

#endif
