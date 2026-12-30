/*
  Q Light Controller Plus
  preview3dsettingsdialog.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTextStream>
#include <QVBoxLayout>

#include "preview3dsettingsdialog.h"
#include "appicons.h"
#include "persistence/preview3dschema.h"

Preview3DSettingsDialog::Preview3DSettingsDialog(const Preview3DRenderSettings &settings,
                                                 bool gpuAvailable,
                                                 const QString &diagnostics,
                                                 const preview3d::vr::VrSettings &vrSettings,
                                                 bool vrBuildAvailable,
                                                 bool passthroughAvailable,
                                                 const QString &passthroughExplanation,
                                                 QWidget *parent)
    : Preview3DSettingsDialog(settings, gpuAvailable, diagnostics, vrSettings,
                              vrBuildAvailable, passthroughAvailable,
                              passthroughExplanation,
                              preview3d::Preview3DSchema::kDefaultAmbient,
                              QString(), parent)
{
}

Preview3DSettingsDialog::Preview3DSettingsDialog(const Preview3DRenderSettings &settings,
                                                 bool gpuAvailable,
                                                 const QString &diagnostics,
                                                 const preview3d::vr::VrSettings &vrSettings,
                                                 bool vrBuildAvailable,
                                                 bool passthroughAvailable,
                                                 const QString &passthroughExplanation,
                                                 double ambientLevel,
                                                 const QString &roomInfo,
                                                 QWidget *parent)
    : QDialog(parent)
    , m_initial(settings)
    , m_rendererCombo(NULL)
    , m_qualityCombo(NULL)
    , m_scaleSpin(NULL)
    , m_ambientSpin(NULL)
    , m_roomInfoLabel(NULL)
    , m_shadowsCheck(NULL)
    , m_hazeCheck(NULL)
    , m_hintsCheck(NULL)
    , m_statusCheck(NULL)
    , m_fpsCheck(NULL)
    , m_diagnostics(NULL)
    , m_vrInitial(vrSettings)
{
    setWindowTitle(tr("3D Preview Settings"));
    setModal(true);
    setMinimumSize(760, 580);
    resize(820, 680);

    QVBoxLayout *layout = new QVBoxLayout(this);
    QTabWidget *tabs = new QTabWidget(this);

    QWidget *renderTab = new QWidget(tabs);
    QVBoxLayout *renderTabLayout = new QVBoxLayout(renderTab);

    QGroupBox *renderBox = new QGroupBox(tr("Renderer and quality"), this);
    QFormLayout *renderForm = new QFormLayout(renderBox);

    m_rendererCombo = new QComboBox(renderBox);
    m_rendererCombo->addItem(tr("Auto"), int(Preview3DRenderer::Auto));
    if (Preview3DRenderBackendFactory::vulkanBackendAvailable())
        m_rendererCombo->addItem(tr("Vulkan"), int(Preview3DRenderer::Vulkan));
    m_rendererCombo->addItem(tr("OpenGL"), int(Preview3DRenderer::Gpu));
    m_rendererCombo->addItem(tr("Software"), int(Preview3DRenderer::Software));
    if (gpuAvailable == false)
    {
        const int index = m_rendererCombo->findData(int(Preview3DRenderer::Gpu));
        QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_rendererCombo->model());
        if (model != NULL && index >= 0)
        {
            model->item(index)->setText(tr("OpenGL (unavailable)"));
            model->item(index)->setEnabled(false);
        }
    }
    int rendererIndex = m_rendererCombo->findData(int(settings.renderer));
    if (rendererIndex < 0)
        rendererIndex = m_rendererCombo->findData(int(Preview3DRenderer::Auto));
    m_rendererCombo->setCurrentIndex(rendererIndex);
    renderForm->addRow(tr("Renderer"), m_rendererCombo);

    m_qualityCombo = new QComboBox(renderBox);
    m_qualityCombo->addItem(tr("Low"), int(Preview3DQuality::Low));
    m_qualityCombo->addItem(tr("Medium"), int(Preview3DQuality::Medium));
    m_qualityCombo->addItem(tr("High"), int(Preview3DQuality::High));
    m_qualityCombo->addItem(tr("Ultra"), int(Preview3DQuality::Ultra));
    const int qualityIndex = m_qualityCombo->findData(int(settings.quality));
    m_qualityCombo->setCurrentIndex(qualityIndex >= 0 ? qualityIndex : 2);
    renderForm->addRow(tr("Quality"), m_qualityCombo);

    m_scaleSpin = new QDoubleSpinBox(renderBox);
    m_scaleSpin->setRange(50.0, 200.0);
    m_scaleSpin->setDecimals(0);
    m_scaleSpin->setSingleStep(5.0);
    m_scaleSpin->setSuffix(QStringLiteral(" %"));
    m_scaleSpin->setValue(qBound(50.0, settings.resolutionScale * 100.0, 200.0));
    m_scaleSpin->setToolTip(tr("Internal GPU render resolution. Adaptive quality may lower it further."));
    renderForm->addRow(tr("Resolution"), m_scaleSpin);

    m_shadowsCheck = new QCheckBox(tr("Shadow map"), renderBox);
    m_shadowsCheck->setChecked(settings.shadows);
    renderForm->addRow(QString(), m_shadowsCheck);

    m_hazeCheck = new QCheckBox(tr("Distance haze"), renderBox);
    m_hazeCheck->setChecked(settings.haze);
    renderForm->addRow(QString(), m_hazeCheck);

    renderTabLayout->addWidget(renderBox);

    QGroupBox *sceneBox = new QGroupBox(tr("Room and lighting"), renderTab);
    QFormLayout *sceneForm = new QFormLayout(sceneBox);
    m_roomInfoLabel = new QLabel(sceneBox);
    m_roomInfoLabel->setObjectName("preview3dRoomInfoLabel");
    m_roomInfoLabel->setTextFormat(Qt::PlainText);
    m_roomInfoLabel->setWordWrap(true);
    m_roomInfoLabel->setText(roomInfo.isEmpty()
            ? tr("Room and stage dimensions are taken from the stage geometry.")
            : roomInfo);
    sceneForm->addRow(tr("Stage geometry"), m_roomInfoLabel);

    m_ambientSpin = new QDoubleSpinBox(sceneBox);
    m_ambientSpin->setObjectName("preview3dAmbientSpin");
    m_ambientSpin->setRange(0.0, 100.0);
    m_ambientSpin->setDecimals(0);
    m_ambientSpin->setSingleStep(5.0);
    m_ambientSpin->setSuffix(QStringLiteral(" %"));
    m_ambientSpin->setToolTip(tr("Ambient light level (0% = fixture/emissive light only)"));
    m_ambientSpin->setValue(qBound(0.0, ambientLevel * 100.0, 100.0));
    sceneForm->addRow(tr("Ambient light"), m_ambientSpin);
    renderTabLayout->addWidget(sceneBox);

    QGroupBox *overlayBox = new QGroupBox(tr("View overlays"), this);
    QVBoxLayout *overlayLayout = new QVBoxLayout(overlayBox);
    m_hintsCheck = new QCheckBox(tr("Interaction hints"), overlayBox);
    m_hintsCheck->setChecked(settings.showHints);
    m_statusCheck = new QCheckBox(tr("Renderer and quality status"), overlayBox);
    m_statusCheck->setChecked(settings.showRenderStatus);
    m_fpsCheck = new QCheckBox(tr("FPS counter"), overlayBox);
    m_fpsCheck->setChecked(settings.showFps);
    overlayLayout->addWidget(m_hintsCheck);
    overlayLayout->addWidget(m_statusCheck);
    overlayLayout->addWidget(m_fpsCheck);
    renderTabLayout->addWidget(overlayBox);

    if (gpuAvailable == false)
    {
        QLabel *warning = new QLabel(
                    tr("OpenGL 3.3 core is not available. The software renderer is the guaranteed "
                       "fallback and will be used if the GPU cannot start."), renderTab);
        warning->setWordWrap(true);
        warning->setStyleSheet(QStringLiteral("color: #e0b060;"));
        renderTabLayout->addWidget(warning);
    }
    renderTabLayout->addStretch();
    tabs->addTab(renderTab, AppIcons::icon("preview-3d", 16), tr("Renderer"));

    QWidget *diagnosticsTab = new QWidget(tabs);
    QVBoxLayout *diagnosticsTabLayout = new QVBoxLayout(diagnosticsTab);
    diagnosticsTabLayout->setContentsMargins(0, 0, 0, 0);
    QGroupBox *diagnosticsBox = new QGroupBox(tr("Active backend and diagnostics"), this);
    QVBoxLayout *diagnosticsLayout = new QVBoxLayout(diagnosticsBox);

    QString activeLine;
    QString fallbackLine;
    for (const QString &line : diagnostics.split(QLatin1Char('\n')))
    {
        if (line.startsWith(tr("Active renderer:")))
            activeLine = line;
        else if (line.startsWith(tr("Fallback reason:")))
            fallbackLine = line;
    }
    QLabel *summary = new QLabel(diagnosticsBox);
    summary->setTextFormat(Qt::PlainText);
    summary->setText(activeLine + QLatin1Char('\n') + fallbackLine);
    summary->setWordWrap(true);
    summary->setStyleSheet(QStringLiteral("font-weight: 600;"));
    diagnosticsLayout->addWidget(summary);

    m_diagnostics = new QPlainTextEdit(diagnosticsBox);
    m_diagnostics->setReadOnly(true);
    m_diagnostics->setPlainText(diagnostics);
    m_diagnostics->setMinimumHeight(130);
    m_diagnostics->setMaximumHeight(190);
    m_diagnostics->setLineWrapMode(QPlainTextEdit::NoWrap);
    diagnosticsLayout->addWidget(m_diagnostics);

    QHBoxLayout *actionLayout = new QHBoxLayout();
    QPushButton *copyButton = new QPushButton(tr("Copy diagnostics"), diagnosticsBox);
    QPushButton *saveButton = new QPushButton(tr("Save diagnostics..."), diagnosticsBox);
    QPushButton *captureButton = new QPushButton(tr("Capture preview..."), diagnosticsBox);
    QPushButton *environmentButton = new QPushButton(tr("Environment..."), diagnosticsBox);
    environmentButton->setObjectName("preview3dEnvironmentButton");
    copyButton->setIcon(AppIcons::icon("copy", 16));
    saveButton->setIcon(AppIcons::icon("save", 16));
    captureButton->setIcon(AppIcons::icon("image", 16));
    environmentButton->setIcon(AppIcons::icon("preview-3d", 16));
    actionLayout->addWidget(copyButton);
    actionLayout->addWidget(saveButton);
    actionLayout->addWidget(captureButton);
    actionLayout->addWidget(environmentButton);
    actionLayout->addStretch();
    diagnosticsLayout->addLayout(actionLayout);
    diagnosticsTabLayout->addWidget(diagnosticsBox);
    tabs->addTab(diagnosticsTab, AppIcons::icon("monitor-cog", 16), tr("Diagnostics"));

    QWidget *vrTab = new QWidget(tabs);
    QVBoxLayout *vrTabLayout = new QVBoxLayout(vrTab);
    QGroupBox *vrBox = new QGroupBox(tr("VR mode"), vrTab);
    QFormLayout *vrForm = new QFormLayout(vrBox);
    QLabel *vrInfo = new QLabel(vrBox);
    vrInfo->setWordWrap(true);
    vrInfo->setText(vrBuildAvailable
                    ? tr("VR is opt-in and runs in an isolated host process. VR is off by default.")
                    : tr("VR mode is not available in this build or on this platform."));
    vrForm->addRow(vrInfo);
    m_vrEnabledCheck = new QCheckBox(tr("Enable VR mode"), vrBox);
    m_vrEnabledCheck->setObjectName("preview3dVrEnabled");
    m_vrEnabledCheck->setChecked(vrSettings.enabled);
    m_vrEnabledCheck->setEnabled(vrBuildAvailable);
    vrForm->addRow(QString(), m_vrEnabledCheck);

    m_vrTierCombo = new QComboBox(vrBox);
    m_vrTierCombo->addItem(tr("Auto"), QStringLiteral("auto"));
    m_vrTierCombo->addItem(tr("RT-HW"), QStringLiteral("rt-hw"));
    m_vrTierCombo->addItem(tr("RT-Reduced"), QStringLiteral("rt-reduced"));
    m_vrTierCombo->addItem(tr("Raster"), QStringLiteral("raster"));
    int vrTierIndex = m_vrTierCombo->findData(vrSettings.qualityTier);
    m_vrTierCombo->setCurrentIndex(vrTierIndex >= 0 ? vrTierIndex : 0);
    vrForm->addRow(tr("VR quality tier"), m_vrTierCombo);

    m_vrScaleSpin = new QDoubleSpinBox(vrBox);
    m_vrScaleSpin->setRange(50.0, 150.0);
    m_vrScaleSpin->setDecimals(0);
    m_vrScaleSpin->setSingleStep(5.0);
    m_vrScaleSpin->setSuffix(QStringLiteral(" %"));
    m_vrScaleSpin->setValue(qBound(50.0, vrSettings.renderScale * 100.0, 150.0));
    vrForm->addRow(tr("VR render scale"), m_vrScaleSpin);

    m_vrFpsTargetCombo = new QComboBox(vrBox);
    m_vrFpsTargetCombo->setObjectName("preview3dVrFpsTarget");
    m_vrFpsTargetCombo->addItem(QStringLiteral("30"), 30);
    m_vrFpsTargetCombo->addItem(QStringLiteral("60"), 60);
    m_vrFpsTargetCombo->addItem(QStringLiteral("90"), 90);
    m_vrFpsTargetCombo->addItem(QStringLiteral("120"), 120);
    m_vrFpsTargetCombo->addItem(tr("Unlimited"), 0);
    const int vrFpsIndex = m_vrFpsTargetCombo->findData(vrSettings.fpsTarget);
    m_vrFpsTargetCombo->setCurrentIndex(vrFpsIndex >= 0 ? vrFpsIndex : 1);
    vrForm->addRow(tr("VR FPS target"), m_vrFpsTargetCombo);

    m_passthroughSpin = new QDoubleSpinBox(vrBox);
    m_passthroughSpin->setObjectName("preview3dVrPassthrough");
    m_passthroughSpin->setRange(0.0, 100.0);
    m_passthroughSpin->setDecimals(0);
    m_passthroughSpin->setSingleStep(5.0);
    m_passthroughSpin->setSuffix(QStringLiteral(" %"));
    m_passthroughSpin->setValue(qBound(0.0, vrSettings.passthroughBlend * 100.0, 100.0));
    m_passthroughSpin->setEnabled(passthroughAvailable);
    vrForm->addRow(tr("Passthrough blend"), m_passthroughSpin);
    QLabel *ptNote = new QLabel(vrBox);
    ptNote->setWordWrap(true);
    ptNote->setText(passthroughExplanation.isEmpty()
                    ? tr("Passthrough is disabled until the active OpenXR runtime reports support.")
                    : passthroughExplanation);
    vrForm->addRow(ptNote);

    m_snapTurnCombo = new QComboBox(vrBox);
    m_snapTurnCombo->addItem(tr("Off"), 0);
    m_snapTurnCombo->addItem(tr("15 degrees"), 15);
    m_snapTurnCombo->addItem(tr("30 degrees"), 30);
    m_snapTurnCombo->addItem(tr("45 degrees"), 45);
    m_snapTurnCombo->setCurrentIndex(qMax(0, m_snapTurnCombo->findData(vrSettings.snapTurnDegrees)));
    m_snapTurnCombo->setEnabled(!vrSettings.freeLook);
    vrForm->addRow(tr("Snap turn"), m_snapTurnCombo);

    m_freeLookCheck = new QCheckBox(tr("Free look (right stick smooth yaw + pitch)"), vrBox);
    m_freeLookCheck->setChecked(vrSettings.freeLook);
    vrForm->addRow(QString(), m_freeLookCheck);
    connect(m_freeLookCheck, &QCheckBox::toggled, this, [this](bool on) {
        m_snapTurnCombo->setEnabled(!on);
    });

    m_leftHandedCheck = new QCheckBox(tr("Left-handed controls"), vrBox);
    m_leftHandedCheck->setChecked(vrSettings.leftHanded);
    vrForm->addRow(QString(), m_leftHandedCheck);
    m_vignetteCheck = new QCheckBox(tr("Comfort vignette during movement"), vrBox);
    m_vignetteCheck->setChecked(vrSettings.comfortVignette);
    vrForm->addRow(QString(), m_vignetteCheck);
    m_seatedCheck = new QCheckBox(tr("Seated mode"), vrBox);
    m_seatedCheck->setChecked(vrSettings.seatedMode);
    vrForm->addRow(QString(), m_seatedCheck);
    m_seatedOffsetSpin = new QDoubleSpinBox(vrBox);
    m_seatedOffsetSpin->setRange(-1.0, 2.0);
    m_seatedOffsetSpin->setDecimals(2);
    m_seatedOffsetSpin->setSingleStep(0.05);
    m_seatedOffsetSpin->setSuffix(QStringLiteral(" m"));
    m_seatedOffsetSpin->setValue(vrSettings.seatedOffset);
    vrForm->addRow(tr("Seated offset"), m_seatedOffsetSpin);
    m_hapticsCheck = new QCheckBox(tr("Controller haptics"), vrBox);
    m_hapticsCheck->setChecked(vrSettings.haptics);
    vrForm->addRow(QString(), m_hapticsCheck);
    m_showBeamsCheck = new QCheckBox(tr("Show beam cones"), vrBox);
    m_showBeamsCheck->setChecked(vrSettings.showBeams);
    vrForm->addRow(QString(), m_showBeamsCheck);

    m_setupCheckButton = new QPushButton(tr("Check my VR setup..."), vrBox);
    m_setupCheckButton->setIcon(AppIcons::icon("vr-headset", 16));
    vrForm->addRow(QString(), m_setupCheckButton);
    connect(m_setupCheckButton, &QPushButton::clicked,
            this, &Preview3DSettingsDialog::setupCheckRequested);
    vrTabLayout->addWidget(vrBox);
    vrTabLayout->addStretch();
    tabs->addTab(vrTab, AppIcons::icon("vr-headset", 16), tr("VR Mode"));
    layout->addWidget(tabs, 1);

    QDialogButtonBox *buttons = new QDialogButtonBox(
                QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, this);
    buttons->button(QDialogButtonBox::Reset)->setText(tr("Reset to software"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked,
            this, &Preview3DSettingsDialog::slotResetToSoftware);
    layout->addWidget(buttons);

    connect(copyButton, &QPushButton::clicked,
            this, &Preview3DSettingsDialog::slotCopyDiagnostics);
    connect(saveButton, &QPushButton::clicked,
            this, &Preview3DSettingsDialog::slotSaveDiagnostics);
    connect(captureButton, &QPushButton::clicked,
            this, &Preview3DSettingsDialog::capturePreviewRequested);
    connect(environmentButton, &QPushButton::clicked,
            this, &Preview3DSettingsDialog::environmentRequested);
}

Preview3DRenderSettings Preview3DSettingsDialog::settings() const
{
    Preview3DRenderSettings out = m_initial;
    out.renderer = Preview3DRenderer(m_rendererCombo->currentData().toInt());
    out.quality = Preview3DQuality(m_qualityCombo->currentData().toInt());
    out.resolutionScale = qBound(0.5, m_scaleSpin->value() / 100.0, 2.0);
    out.shadows = m_shadowsCheck->isChecked();
    out.haze = m_hazeCheck->isChecked();
    out.showHints = m_hintsCheck->isChecked();
    out.showRenderStatus = m_statusCheck->isChecked();
    out.showFps = m_fpsCheck->isChecked();
    return out;
}

double Preview3DSettingsDialog::ambientLevel() const
{
    return (m_ambientSpin != NULL)
            ? qBound(0.0, m_ambientSpin->value() / 100.0, 1.0)
            : preview3d::Preview3DSchema::kDefaultAmbient;
}

preview3d::vr::VrSettings Preview3DSettingsDialog::vrSettings() const
{
    preview3d::vr::VrSettings out = m_vrInitial;
    out.enabled = m_vrEnabledCheck->isChecked();
    out.qualityTier = m_vrTierCombo->currentData().toString();
    out.renderScale = qBound(0.5, m_vrScaleSpin->value() / 100.0, 1.5);
    if (m_vrFpsTargetCombo != NULL)
        out.fpsTarget = m_vrFpsTargetCombo->currentData().toInt();
    out.passthroughBlend = qBound(0.0, m_passthroughSpin->value() / 100.0, 1.0);
    out.snapTurnDegrees = m_snapTurnCombo->currentData().toInt();
    out.freeLook = (m_freeLookCheck != NULL) ? m_freeLookCheck->isChecked() : out.freeLook;
    out.leftHanded = m_leftHandedCheck->isChecked();
    out.comfortVignette = m_vignetteCheck->isChecked();
    out.seatedMode = m_seatedCheck->isChecked();
    out.seatedOffset = m_seatedOffsetSpin->value();
    out.haptics = m_hapticsCheck->isChecked();
    out.showBeams = m_showBeamsCheck->isChecked();
    out.normalize();
    return out;
}

void Preview3DSettingsDialog::slotCopyDiagnostics()
{
    QApplication::clipboard()->setText(m_diagnostics->toPlainText());
}

void Preview3DSettingsDialog::slotSaveDiagnostics()
{
    const QString fileName = QFileDialog::getSaveFileName(
                this, tr("Save 3D Preview diagnostics"),
                QDir::homePath() + QStringLiteral("/qlcplus-preview3d-diagnostics.txt"),
                tr("Text files (*.txt);;All files (*)"));
    if (fileName.isEmpty())
        return;

    QFile file(fileName);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text) == false)
    {
        QMessageBox::warning(this, tr("3D Preview diagnostics"),
                             tr("Cannot write diagnostics to %1").arg(fileName));
        return;
    }
    QTextStream stream(&file);
    stream << m_diagnostics->toPlainText();
    file.close();
}

void Preview3DSettingsDialog::slotResetToSoftware()
{
    const int index = m_rendererCombo->findData(int(Preview3DRenderer::Software));
    if (index >= 0)
        m_rendererCombo->setCurrentIndex(index);
    accept();
}
