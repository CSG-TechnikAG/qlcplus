/*
  Q Light Controller Plus
  preview3dsettingsdialog.h

  M5 settings, fallback diagnostics and capture actions for the 3D Preview.

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#ifndef PREVIEW3DSETTINGSDIALOG_H
#define PREVIEW3DSETTINGSDIALOG_H

#include <QDialog>

#include "preview3drenderbackend.h"
#include "vr/vrsettings.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;

class Preview3DSettingsDialog final : public QDialog
{
    Q_OBJECT

public:
    Preview3DSettingsDialog(const Preview3DRenderSettings &settings,
                            bool gpuAvailable, const QString &diagnostics,
                            const preview3d::vr::VrSettings &vrSettings = preview3d::vr::VrSettings(),
                            bool vrBuildAvailable = false,
                            bool passthroughAvailable = false,
                            const QString &passthroughExplanation = QString(),
                            QWidget *parent = NULL);

    Preview3DSettingsDialog(const Preview3DRenderSettings &settings,
                            bool gpuAvailable, const QString &diagnostics,
                            const preview3d::vr::VrSettings &vrSettings,
                            bool vrBuildAvailable,
                            bool passthroughAvailable,
                            const QString &passthroughExplanation,
                            double ambientLevel,
                            const QString &roomInfo,
                            QWidget *parent);

    /** Settings selected by the user. */
    Preview3DRenderSettings settings() const;
    preview3d::vr::VrSettings vrSettings() const;
    double ambientLevel() const;

signals:
    /** Ask Preview3D to capture the current preview image. */
    void capturePreviewRequested();
    /** Ask Preview3D to open the environment dialog. */
    void environmentRequested();
    /** Ask Preview3D to run the setup probe in a separate process. */
    void setupCheckRequested();

private slots:
    void slotCopyDiagnostics();
    void slotSaveDiagnostics();
    void slotResetToSoftware();

private:
    Preview3DRenderSettings m_initial;
    QComboBox *m_rendererCombo;
    QComboBox *m_qualityCombo;
    QDoubleSpinBox *m_scaleSpin;
    QDoubleSpinBox *m_ambientSpin = NULL;
    QLabel *m_roomInfoLabel = NULL;
    QCheckBox *m_shadowsCheck;
    QCheckBox *m_hazeCheck;
    QCheckBox *m_hintsCheck;
    QCheckBox *m_statusCheck;
    QCheckBox *m_fpsCheck;
    QPlainTextEdit *m_diagnostics;
    preview3d::vr::VrSettings m_vrInitial;
    QCheckBox *m_vrEnabledCheck = NULL;
    QComboBox *m_vrTierCombo = NULL;
    QDoubleSpinBox *m_vrScaleSpin = NULL;
    QComboBox *m_vrFpsTargetCombo = NULL;
    QDoubleSpinBox *m_passthroughSpin = NULL;
    QComboBox *m_snapTurnCombo = NULL;
    QCheckBox *m_freeLookCheck = NULL;
    QCheckBox *m_leftHandedCheck = NULL;
    QCheckBox *m_vignetteCheck = NULL;
    QCheckBox *m_seatedCheck = NULL;
    QDoubleSpinBox *m_seatedOffsetSpin = NULL;
    QCheckBox *m_hapticsCheck = NULL;
    QCheckBox *m_showBeamsCheck = NULL;
    QPushButton *m_setupCheckButton = NULL;
};

#endif // PREVIEW3DSETTINGSDIALOG_H
