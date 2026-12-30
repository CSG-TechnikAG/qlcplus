/*
  Q Light Controller Plus
  preview3d.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QVBoxLayout>
#include <QSplitter>
#include <QToolBar>
#include <QLabel>
#include <QComboBox>
#include <QAction>
#include <QSignalBlocker>
#include <QToolButton>
#include <QIcon>
#include <QSize>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QMessageBox>
#include <QSysInfo>
#include <QTextStream>
#include <QPointer>
#include <QFileInfo>
#include <QTimer>
#include <QPointer>

#include "preview3d.h"
#include "qlcconfig.h"
#include "appicons.h"
#include "components/appsegmentedcontrol.h"
#include "theme.h"
#include "preview3dview.h"
#include "vclivemusic.h"
#include "preview3drenderbackend.h"
#include "preview3dsettingsdialog.h"
#include "trusspanel.h"
#include "trussscene.h"
#include "fixturepanel.h"
#include "fixturescene.h"
#include "visuals/screenpanel.h"
#include "visuals/visualmanager.h"
#include "preview3deditadapter.h"
#include "persistence/preview3dschema.h"
#include <QMessageBox>
#include "stagegeometry.h"
#include "doc.h"
#include "mastertimer.h"
#include "app.h"
#include "preview3denvironmentdialog.h"
#include "environment/environmentimportjob.h"
#include "environment/environmentimporter.h"
#include "environment/environmentasset.h"
#include "environment/assetstore.h"
#include "protocol/snapshotcodec.h"
#include "environment/environmentimportjob.h"
#include "persistence/preview3dschema.h"

Preview3D *Preview3D::s_instance = NULL;

namespace
{

enum PreviewPanel
{
    PanelNone = 0,
    PanelTruss,
    PanelFixtures,
    PanelBooth,
    PanelScreens
};

} // namespace

Preview3D::Preview3D(QWidget *parent, Doc *doc)
    : QWidget(parent)
    , m_doc(doc)
    , m_loading(false)
    , m_view(NULL)
    , m_trussPanel(NULL)
    , m_trussScene(NULL)
    , m_fixturePanel(NULL)
    , m_fixtureScene(NULL)
    , m_screenPanel(NULL)
    , m_screenSizeCombo(NULL)
    , m_splitter(NULL)
    , m_renderStatusLabel(NULL)
    , m_toolbar(NULL)
    , m_livePreviewAction(NULL)
    , m_screenAction(NULL)
    , m_settingsAction(NULL)
    , m_rendererCombo(NULL)
    , m_renderBackend(NULL)
    , m_activeRenderer(Preview3DRenderer::Software)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 10);
    layout->setSpacing(10);

    QFrame *actionBar = new QFrame(this);
    actionBar->setObjectName("pageActionBar");
    actionBar->setFixedHeight(48);
    QHBoxLayout *barLayout = new QHBoxLayout(actionBar);
    barLayout->setContentsMargins(6, 4, 6, 4);
    barLayout->setSpacing(6);

    m_toolbar = new QToolBar(actionBar);
    m_toolbar->setObjectName("pageToolBar");
    m_toolbar->setIconSize(QSize(24, 24));
    m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    barLayout->addWidget(m_toolbar);

    m_panelSelector = new AppSegmentedControl(actionBar);
    m_panelSelector->setObjectName("preview3dPanelSelector");
    Theme *theme = Theme::instance();
    m_panelSelector->addSegment(tr("None"), QString(), theme->color(Theme::TextDim));
    m_panelSelector->addSegment(tr("Truss"), "frame");
    m_panelSelector->addSegment(tr("Fixtures"), "fixtures");
    m_panelSelector->addSegment(tr("DJ booth"), "music");
    if (VisualManager::instance() != NULL)
        m_panelSelector->addSegment(tr("Screens"), "monitor");
    m_panelSelector->setFixedHeight(34);
    m_panelSelector->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_panelSelector->setToolTip(tr("Show a panel or tool. None hides all panels."));
    barLayout->addWidget(m_panelSelector);
    connect(m_panelSelector, &AppSegmentedControl::currentChanged,
            this, &Preview3D::slotPanelSelectorChanged);
    connect(theme, &Theme::changed, this, [this]() {
        if (m_panelSelector != NULL)
            m_panelSelector->setSegmentColor(0, Theme::instance()->color(Theme::TextDim));
    });
    layout->addWidget(actionBar);

    m_renderStatusLabel = new QLabel(this);
    m_renderStatusLabel->setObjectName("preview3dRenderStatus");
    m_renderStatusLabel->setTextFormat(Qt::PlainText);
    m_renderStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_renderStatusLabel->setContentsMargins(6, 0, 6, 0);
    m_renderStatusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QPalette statusPalette = m_renderStatusLabel->palette();
    statusPalette.setColor(QPalette::WindowText, statusPalette.color(QPalette::Link));
    m_renderStatusLabel->setPalette(statusPalette);
    layout->addWidget(m_renderStatusLabel);

    m_fitAction = m_toolbar->addAction(AppIcons::icon("maximize", 24), tr("Fit to room"));
    m_fitAction->setToolTip(tr("Frame the whole room"));
    connect(m_fitAction, &QAction::triggered, this, &Preview3D::slotFit);

    m_resetAction = m_toolbar->addAction(AppIcons::icon("refresh-cw", 24), tr("Reset view"));
    m_resetAction->setToolTip(tr("Restore the default camera"));
    connect(m_resetAction, &QAction::triggered, this, &Preview3D::slotReset);

    m_gridAction = m_toolbar->addAction(AppIcons::icon("grid-3x3", 24), tr("Grid"));
    m_gridAction->setCheckable(true);
    m_gridAction->setChecked(true);
    m_gridAction->setToolTip(tr("Show or hide the floor grid"));
    connect(m_gridAction, &QAction::toggled, this, &Preview3D::slotGridToggled);

    m_beamPreviewAction = m_toolbar->addAction(AppIcons::icon("fixtures", 24), tr("Beam preview"));
    m_beamPreviewAction->setCheckable(true);
    m_beamPreviewAction->setChecked(false);
    m_beamPreviewAction->setToolTip(tr("Show static beams in design mode"));
    connect(m_beamPreviewAction, &QAction::toggled, this, &Preview3D::slotBeamPreviewToggled);

    m_livePreviewAction = m_toolbar->addAction(AppIcons::icon("lightbulb", 24), tr("Live preview"));
    m_livePreviewAction->setCheckable(true);
    m_livePreviewAction->setChecked(false);
    m_livePreviewAction->setToolTip(tr("Render live DMX / Simple Desk values while editing in Design mode"));
    connect(m_livePreviewAction, &QAction::toggled, this, &Preview3D::slotLivePreviewToggled);

    m_toolbar->addSeparator();

    m_trussAction = new QAction(AppIcons::icon("frame", 24), tr("Truss"), this);
    m_trussAction->setObjectName("preview3dTrussAction");
    m_trussAction->setCheckable(true);
    m_trussAction->setToolTip(tr("Show or hide the truss configuration panel"));
    connect(m_trussAction, &QAction::toggled, this, &Preview3D::slotTrussToggled);

    m_fixtureAction = new QAction(AppIcons::icon("fixtures", 24), tr("Fixtures"), this);
    m_fixtureAction->setObjectName("preview3dFixtureAction");
    m_fixtureAction->setCheckable(true);
    m_fixtureAction->setToolTip(tr("Show or hide the fixture placement panel"));
    connect(m_fixtureAction, &QAction::toggled, this, &Preview3D::slotFixtureToggled);

    m_boothAction = new QAction(AppIcons::icon("music", 24), tr("DJ booth"), this);
    m_boothAction->setObjectName("preview3dBoothAction");
    m_boothAction->setCheckable(true);
    m_boothAction->setToolTip(tr("Show or hide the DJ booth of the current Live Music preset. Drag it to where it stands today."));
    connect(m_boothAction, &QAction::toggled, this, [this](bool on) {
        if (on)
            setActivePanel(PanelBooth);
        else if (m_activePanel == PanelBooth)
            setActivePanel(PanelNone);
    });

    if (VisualManager::instance() != NULL)
    {
        m_screenAction = new QAction(AppIcons::icon("monitor", 24), tr("Screens"), this);
        m_screenAction->setObjectName("preview3dScreenAction");
        m_screenAction->setCheckable(true);
        m_screenAction->setToolTip(tr("Set up the screens that show the visuals of the Live Music widget"));
        connect(m_screenAction, &QAction::toggled, this, &Preview3D::slotScreensToggled);
    }

    m_rendererCombo = new QComboBox(m_toolbar);
    m_rendererCombo->setObjectName("preview3dRendererCombo");
    m_rendererCombo->addItem(tr("Renderer: Auto"), int(Preview3DRenderer::Auto));
    if (Preview3DRenderBackendFactory::vulkanBackendAvailable())
        m_rendererCombo->addItem(tr("Renderer: Vulkan"), int(Preview3DRenderer::Vulkan));
    if (Preview3DRenderBackendFactory::gpuBackendAvailable())
        m_rendererCombo->addItem(tr("Renderer: OpenGL"), int(Preview3DRenderer::Gpu));
    m_rendererCombo->addItem(tr("Renderer: Software"), int(Preview3DRenderer::Software));
    m_rendererCombo->setToolTip(tr("Select the 3D Preview renderer. The software renderer is always available."));
    m_toolbar->addWidget(m_rendererCombo);
    connect(m_rendererCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &Preview3D::slotRendererChanged);

    m_renderSettings = Preview3DRenderBackendFactory::loadSettings();
    if (VisualManager::instance() != NULL)
    {
        m_screenSizeCombo = new QComboBox(m_toolbar);
        m_screenSizeCombo->setObjectName("preview3dScreenSizeCombo");
        for (int lines : Preview3DRenderSettings::screenHeights())
            m_screenSizeCombo->addItem(tr("Displays: %1 \u00d7 %2").arg(lines * 16 / 9).arg(lines), lines);
        m_screenSizeCombo->setCurrentIndex(m_screenSizeCombo->findData(m_renderSettings.screenHeight));
        m_screenSizeCombo->setToolTip(tr("Resolution of the visuals on the displays in this preview. "
                                         "The real screens always get their full resolution."));
        m_toolbar->addWidget(m_screenSizeCombo);
        connect(m_screenSizeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Preview3D::slotScreenSizeChanged);
    }

    m_settingsAction = m_toolbar->addAction(AppIcons::icon("settings-2", 24), QString());
    m_settingsAction->setObjectName("preview3dSettingsAction");
    m_settingsAction->setToolTip(tr("3D Preview settings and diagnostics"));
    connect(m_settingsAction, &QAction::triggered, this, &Preview3D::slotSettings);

    m_environmentAction = m_toolbar->addAction(AppIcons::icon("preview-3d", 24), tr("Environment"));
    m_environmentAction->setToolTip(tr("Import and align a 3D environment model"));
    connect(m_environmentAction, &QAction::triggered, this, &Preview3D::slotEnvironment);

    m_vrAction = m_toolbar->addAction(AppIcons::icon("vr-headset", 24), tr("Start VR"));
    m_vrAction->setVisible(false);
    m_vrAction->setToolTip(tr("Start the isolated OpenXR VR host"));
    connect(m_vrAction, &QAction::triggered, this, &Preview3D::slotVrToggled);

    QWidget *spacer = new QWidget(m_toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_toolbar->addWidget(spacer);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName("pagePanel");
    layout->addWidget(m_splitter);
    m_view = new Preview3DView(m_splitter);
    m_splitter->addWidget(m_view);
    connect(m_view, &Preview3DView::boothMoved, this, &Preview3D::slotBoothMoved);

    m_trussScene = new TrussScene(this);
    m_view->setTrussScene(m_trussScene);
    connect(m_trussScene, &TrussScene::changed, this, &Preview3D::slotTrussSceneChanged);

    m_trussPanel = new TrussPanel(m_trussScene, m_splitter);
    m_trussPanel->setVisible(false);
    m_splitter->addWidget(m_trussPanel);

    m_fixtureScene = new FixtureScene(m_doc, this);
    m_view->setFixtureScene(m_fixtureScene);
    connect(m_fixtureScene, &FixtureScene::changed, this, &Preview3D::slotFixtureSceneChanged);

    m_fixturePanel = new FixturePanel(m_fixtureScene, m_splitter);
    m_fixturePanel->setVisible(false);
    m_splitter->addWidget(m_fixturePanel);

    if (VisualManager *visuals = VisualManager::instance())
    {
        m_screenPanel = new ScreenPanel(visuals, m_splitter);
        m_screenPanel->setVisible(false);
        m_splitter->addWidget(m_screenPanel);
        m_view->setScreenScene(visuals->scene());
        connect(m_screenPanel, &ScreenPanel::selectionChanged, m_view, &Preview3DView::setSelectedScreen);
        connect(m_view, &Preview3DView::screenSelected, m_screenPanel, &ScreenPanel::setSelectedId);
        connect(visuals, &VisualManager::previewChanged, this, [this](const QImage &image) {
            const QImage rgb = image.isNull() ? QImage()
                                              : image.convertToFormat(QImage::Format_RGB32);
            if (m_view != NULL)
                m_view->setScreenPicture(rgb);
            if (m_editCommands != NULL)
                m_editCommands->setScreenPicture(rgb);
        });
        connect(visuals->scene(), &ScreenScene::changed, this, &Preview3D::slotScreenSceneChanged);
    }

    m_editCommands = new Preview3DCommands(m_doc, m_trussScene, m_fixtureScene, this);
    if (VisualManager *visuals = VisualManager::instance())
        m_editCommands->setScreenScene(visuals->scene());
    m_view->setEditCommands(m_editCommands);
    m_trussPanel->setEditCommands(m_editCommands);
    m_fixturePanel->setEditCommands(m_editCommands);
    connect(m_editCommands, &Preview3DCommands::historyStateChanged,
            this, &Preview3D::updateUndoActions);
    if (m_doc != NULL)
        connect(m_doc, &Doc::modeChanged, this, [this](Doc::Mode mode) {
            if (m_editCommands != NULL)
                m_editCommands->updateOperateMode();
            if (m_vrSupervisor != NULL &&
                m_vrSupervisor->state() == preview3d::vr::VrState::Running)
                m_vrSupervisor->sendSettings(m_vrSettings,
                                             mode == Doc::Operate ? 1 : 0, false);
            updateUndoActions();
            updateRenderStatus();
        });

    connect(m_editCommands, &Preview3DCommands::environmentOrLightingChanged,
            this, &Preview3D::updateSceneExtensions);

    m_vrSettings = preview3d::vr::VrSettings::load();
    m_vrSupervisor = new preview3d::vr::VrSupervisor(this);
    m_vrSupervisor->setSettings(m_vrSettings);
    m_vrSnapshotTimer = new QTimer(this);
    m_vrSnapshotTimer->setSingleShot(true);
    m_vrSnapshotTimer->setInterval(50);
    connect(m_vrSnapshotTimer, &QTimer::timeout, this, &Preview3D::slotVrSnapshotFlush);
    connect(m_vrSupervisor, &preview3d::vr::VrSupervisor::stateChanged, this,
            [this](preview3d::vr::VrState, const QString &) { updateVrUi(); });
    connect(m_vrSupervisor, &preview3d::vr::VrSupervisor::hostInfoChanged,
            this, &Preview3D::updateVrUi);
    connect(m_vrSupervisor, &preview3d::vr::VrSupervisor::hostStateChanged, this,
            [this](const QString &) { updateRenderStatus(); });
    connect(m_vrSupervisor, &preview3d::vr::VrSupervisor::hostReady, this,
            [this]() { slotVrLiveChanged(); });
    connect(m_vrSupervisor, &preview3d::vr::VrSupervisor::uiEventReceived, this,
            [this](const preview3d::vr::UiEventMessage &event) {
        if (event.name == QStringLiteral("livePreview"))
        {
            setLivePreviewEnabled(event.data.value("enabled").toBool());
        }
        else if (event.name == QStringLiteral("ambient"))
        {
            const bool ok = event.data.contains("value");
            const double value = qBound(0.0, event.data.value("value").toDouble(), 1.0);
            if (ok && m_editCommands != NULL)
                m_editCommands->setAmbientLevel(value);
        }
        else if (event.name == QStringLiteral("passthrough"))
        {
            preview3d::vr::VrSettings updated = m_vrSettings;
            updated.passthroughBlend = qBound(0.0, event.data.value("value").toDouble(), 1.0);
            applyVrSettings(updated);
        }
        else if (event.name == QStringLiteral("mode"))
        {
            const bool operate = event.data.value("operate").toBool();
            if (m_doc != NULL && !m_doc->isKiosk() &&
                ((m_doc->mode() == Doc::Operate) != operate))
            {
                if (!operate && m_doc->masterTimer() != NULL &&
                    m_doc->masterTimer()->runningFunctions() > 0)
                    m_doc->masterTimer()->stopAllFunctions();
                m_doc->setMode(operate ? Doc::Operate : Doc::Design);
            }
        }
        else if (event.name == QStringLiteral("settings"))
        {
            preview3d::vr::VrSettings updated = m_vrSettings;
            if (event.data.contains("leftHanded"))
                updated.leftHanded = event.data.value("leftHanded").toBool();
            if (event.data.contains("comfortVignette"))
                updated.comfortVignette = event.data.value("comfortVignette").toBool();
            if (event.data.contains("seatedMode"))
                updated.seatedMode = event.data.value("seatedMode").toBool();
            if (event.data.contains("haptics"))
                updated.haptics = event.data.value("haptics").toBool();
            if (event.data.contains("showBeams"))
                updated.showBeams = event.data.value("showBeams").toBool();
            if (event.data.contains("gridSnap"))
                updated.gridSnap = event.data.value("gridSnap").toDouble();
            if (event.data.contains("angleSnap"))
                updated.angleSnap = event.data.value("angleSnap").toInt();
            if (event.data.contains("freeLook"))
                updated.freeLook = event.data.value("freeLook").toBool();
            if (event.data.contains("qualityTier"))
                updated.qualityTier = event.data.value("qualityTier").toString();
            if (event.data.contains("renderScale"))
                updated.renderScale = event.data.value("renderScale").toDouble();
            if (event.data.contains("fpsTarget"))
                updated.fpsTarget = event.data.value("fpsTarget").toInt();
            applyVrSettings(updated);
        }
    });
    connect(m_vrSupervisor, &preview3d::vr::VrSupervisor::editRequestReceived,
            this, &Preview3D::slotVrEditRequest);
    connect(m_vrSupervisor, &preview3d::vr::VrSupervisor::probeFinished, this,
            [this](bool, const QString &summary) {
        QMessageBox::information(this, tr("VR Setup Check"), summary);
    });
    connect(m_editCommands->controller(), &preview3d::Preview3DEditController::sceneChanged,
            this, &Preview3D::slotVrSceneChanged);
    connect(m_fixtureScene, &FixtureScene::liveChanged, this, &Preview3D::slotVrLiveChanged);
    updateSceneExtensions();
    updateVrUi();

    m_undoAction = m_toolbar->addAction(AppIcons::icon("undo-2", 24), tr("Undo"));
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setToolTip(tr("Undo the last 3D edit"));
    connect(m_undoAction, &QAction::triggered, this, &Preview3D::slotUndo);
    if (QToolButton *undoButton = qobject_cast<QToolButton *>(
                m_toolbar->widgetForAction(m_undoAction)))
        undoButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_redoAction = m_toolbar->addAction(AppIcons::icon("redo-2", 24), tr("Redo"));
    m_redoAction->setShortcut(QKeySequence::Redo);
    m_redoAction->setToolTip(tr("Redo the last undone 3D edit"));
    connect(m_redoAction, &QAction::triggered, this, &Preview3D::slotRedo);
    if (QToolButton *redoButton = qobject_cast<QToolButton *>(
                m_toolbar->widgetForAction(m_redoAction)))
        redoButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    updateUndoActions();

    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 0);
    m_splitter->setCollapsible(0, false);
    m_splitter->setCollapsible(1, false);
    layout->addWidget(m_splitter, 1);

    connect(m_trussPanel, &TrussPanel::selectionChanged, m_view, &Preview3DView::setSelectedTruss);
    connect(m_view, &Preview3DView::trussSelected, m_trussPanel, &TrussPanel::setSelectedId);
    connect(m_fixturePanel, &FixturePanel::selectionChanged, m_view, &Preview3DView::setSelectedFixture);
    connect(m_view, &Preview3DView::fixtureSelected, m_fixturePanel, &FixturePanel::setSelectedId);

    StageGeometry *sg = StageGeometry::instance();
    if (sg != NULL)
        connect(sg, &StageGeometry::stageChanged, this, &Preview3D::slotGeometryChanged);

    preview3d::EnvironmentAssetStore::cleanupStaleCache();
    setActivePanel(PanelNone);
    rebuildRenderBackend();

    refresh();
    s_instance = this;
}

Preview3D::~Preview3D()
{
    if (m_vrSupervisor != NULL)
        m_vrSupervisor->stopAndWait(800);
    cancelEnvironmentJob();
    if (m_view != NULL)
        m_view->setRenderBackend(NULL);

    if (m_renderBackend != NULL)
    {
        m_renderBackend->shutdown();
        delete m_renderBackend;
        m_renderBackend = NULL;
    }

    if (s_instance == this)
        s_instance = NULL;
}

Preview3D *Preview3D::instance()
{
    return s_instance;
}

void Preview3D::clearContents()
{
    if (m_vrSupervisor != NULL)
    {
        m_vrSupervisor->stopAndWait();
        m_vrEditResults.clear();
        m_vrEditOrder.clear();
    }
    if (m_vrSnapshotTimer != NULL)
        m_vrSnapshotTimer->stop();
    m_loading = true;
    if (m_trussScene != NULL)
        m_trussScene->clear();
    if (m_fixtureScene != NULL)
        m_fixtureScene->clear();
    if (m_gridAction != NULL)
        m_gridAction->setChecked(true);
    if (m_beamPreviewAction != NULL)
        m_beamPreviewAction->setChecked(false);
    if (m_livePreviewAction != NULL)
        m_livePreviewAction->setChecked(false);
    setActivePanel(PanelNone);
    if (m_view != NULL)
        m_view->resetView();
    m_loading = false;
    cancelEnvironmentJob();
    m_environmentAsset.clear();
    m_environmentFallbackNotice.clear();
    m_loadedEnvironmentHash.clear();
    m_loadedEnvironmentNotice.clear();
    m_vrSettings = preview3d::vr::VrSettings::load();
    if (m_vrSupervisor != NULL)
        m_vrSupervisor->setSettings(m_vrSettings);
    if (m_editCommands != NULL)
    {
        m_editCommands->rebuildSceneFromUi(true);
        preview3d::LightingSettings lighting;
        lighting.ambientLevel = preview3d::Preview3DSchema::kDefaultAmbient;
        m_editCommands->loadSceneExtensions(lighting, preview3d::EnvironmentDesc());
    }
    m_newerSchema = false;
    m_schemaWarning.clear();
    m_allowNewerSchemaSave = false;
    updateUndoActions();
    updateSceneExtensions();
    updateVrUi();
}

void Preview3D::slotRendererChanged(int index)
{
    if (m_rendererCombo == NULL || index < 0)
        return;

    const Preview3DRenderer requested =
            Preview3DRenderer(m_rendererCombo->itemData(index).toInt());
    if (requested == m_renderSettings.renderer)
    {
        updateRenderStatus();
        return;
    }

    m_renderSettings.renderer = requested;
    Preview3DRenderBackendFactory::saveSettings(m_renderSettings);
    rebuildRenderBackend();
}

void Preview3D::slotScreenSizeChanged(int index)
{
    m_renderSettings.screenHeight = m_screenSizeCombo->itemData(index).toInt();
    Preview3DRenderBackendFactory::saveSettings(m_renderSettings);
    updateScreenPictures();
}

void Preview3D::slotSettings()
{
    const double ambient = m_editCommands != NULL
            ? m_editCommands->lightingSettings().ambientLevel
            : preview3d::Preview3DSchema::kDefaultAmbient;
    Preview3DSettingsDialog dialog(m_renderSettings,
                                   Preview3DRenderBackendFactory::gpuBackendAvailable(),
                                   diagnosticsText(),
                                   m_vrSettings,
                                   preview3d::vr::VrSupervisor::buildSupportsVr(),
                                   m_vrSupervisor != NULL &&
                                       m_vrSupervisor->passthroughCurrentlyAvailable(),
                                   m_vrSupervisor != NULL
                                       ? m_vrSupervisor->passthroughExplanation()
                                       : QString(),
                                   ambient,
                                   sceneInfoText(),
                                   this);
    connect(&dialog, &Preview3DSettingsDialog::capturePreviewRequested,
            this, &Preview3D::slotCapturePreview);
    connect(&dialog, &Preview3DSettingsDialog::setupCheckRequested, this,
            [this]() { if (m_vrSupervisor != NULL) m_vrSupervisor->checkSetup(); });
    bool openEnvironment = false;
    connect(&dialog, &Preview3DSettingsDialog::environmentRequested, this,
            [&dialog, &openEnvironment]() {
        openEnvironment = true;
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted)
        return;

    applyRenderSettings(dialog.settings());
    applyVrSettings(dialog.vrSettings());
    if (m_editCommands != NULL &&
        qAbs(dialog.ambientLevel() - ambient) > 1e-6)
        m_editCommands->setAmbientLevel(dialog.ambientLevel());
    if (openEnvironment)
        showEnvironmentDialog();
}

void Preview3D::slotCapturePreview()
{
    const QString fileName = QFileDialog::getSaveFileName(
                this, tr("Capture 3D Preview"),
                QDir::homePath() + QStringLiteral("/qlcplus-preview3d.png"),
                tr("PNG image (*.png);;All files (*)"));
    if (fileName.isEmpty())
        return;

    if (m_view == NULL || m_view->grab().save(fileName, "PNG") == false)
        QMessageBox::warning(this, tr("Capture 3D Preview"),
                             tr("Could not save the preview image to %1").arg(fileName));
}

void Preview3D::applyRenderSettings(const Preview3DRenderSettings &settings)
{
    const bool rendererChanged = (settings.renderer != m_renderSettings.renderer);
    m_renderSettings = settings;
    Preview3DRenderBackendFactory::saveSettings(m_renderSettings);

    if (rendererChanged || m_renderBackend == NULL)
    {
        rebuildRenderBackend();
        return;
    }

    if (m_view != NULL)
    {
        m_view->setRenderSettings(m_renderSettings);
        m_view->update();
    }
    updateRenderStatus();
}

void Preview3D::rebuildRenderBackend()
{
    if (m_renderBackend != NULL)
    {
        m_renderBackend->shutdown();
        delete m_renderBackend;
        m_renderBackend = NULL;
    }

    m_renderDiagnostic.clear();
    m_renderBackend = Preview3DRenderBackendFactory::createBackend(
                m_renderSettings, &m_activeRenderer, &m_renderDiagnostic);

    if (m_renderBackend != NULL)
    {
        QString error;
        if (m_renderBackend->initialize(&error) == false)
        {
            if (error.isEmpty() == false)
                m_renderDiagnostic = error;

            /* A requested GPU backend must never leave the Preview blank. */
            if (m_activeRenderer == Preview3DRenderer::Gpu)
            {
                const QString gpuFailure = m_renderDiagnostic;
                delete m_renderBackend;
                Preview3DRenderSettings fallbackSettings = m_renderSettings;
                fallbackSettings.renderer = Preview3DRenderer::Software;
                m_renderBackend = Preview3DRenderBackendFactory::createBackend(
                            fallbackSettings, &m_activeRenderer, &m_renderDiagnostic);
                if (m_renderBackend != NULL)
                    m_renderBackend->initialize(&error);
                m_renderDiagnostic = gpuFailure;
            }
        }
    }

    if (m_view != NULL)
    {
        m_view->setRenderBackend(m_renderBackend);
        m_view->setRenderSettings(m_renderSettings);
        m_view->update();
    }

    if (m_rendererCombo != NULL)
    {
        /* Auto stays Auto even though it currently resolves to software. */
        const Preview3DRenderer visibleRenderer =
                (m_renderSettings.renderer == Preview3DRenderer::Auto)
                ? Preview3DRenderer::Auto : m_activeRenderer;
        int index = m_rendererCombo->findData(int(visibleRenderer));
        if (index < 0)
            index = m_rendererCombo->findData(int(Preview3DRenderer::Software));
        if (index >= 0)
        {
            QSignalBlocker blocker(m_rendererCombo);
            m_rendererCombo->setCurrentIndex(index);
        }
    }

    updateRenderStatus();
}

void Preview3D::updateRenderStatus()
{
    if (m_renderStatusLabel == NULL)
        return;

    m_renderStatusLabel->setVisible(m_renderSettings.showRenderStatus);

    QString quality = Preview3DRenderBackendFactory::qualityToString(m_renderSettings.quality);
    if (quality.isEmpty() == false)
        quality[0] = quality[0].toUpper();
    QString text;
    if (m_renderBackend == NULL)
    {
        text = tr("Renderer unavailable - software fallback is used");
    }
    else
    {
        text = tr("%1  \u00b7  %2  \u00b7  %3%")
                .arg(m_renderBackend->displayName(), quality)
                .arg(qRound(m_renderSettings.resolutionScale * 100.0));
        if (m_renderSettings.renderer == Preview3DRenderer::Auto)
            text += tr("  \u00b7  Auto");
        else if (m_renderSettings.renderer == Preview3DRenderer::Gpu &&
                 m_activeRenderer != Preview3DRenderer::Gpu)
            text += tr("  \u00b7  GPU fallback");
        if (m_renderDiagnostic.isEmpty() == false)
            text += tr("  \u00b7  %1").arg(m_renderDiagnostic);
        if (m_doc != NULL && m_doc->mode() == Doc::Design &&
            m_fixtureScene != NULL && m_fixtureScene->isLivePreview())
            text += tr("  \u00b7  Live preview (Design)");
        if (m_newerSchema)
            text += tr("  \u00b7  Newer schema loaded");
        if (!m_environmentFallbackNotice.isEmpty())
            text += tr("  \u00b7  Environment fallback: cuboid");
        if (m_vrSettings.enabled && m_vrSupervisor != NULL)
            text += tr("  \u00b7  %1").arg(m_vrSupervisor->stateText());
    }
    m_renderStatusLabel->setText(text);
    m_renderStatusLabel->setToolTip(diagnosticsText());
}

QString Preview3D::diagnosticsText() const
{
    QStringList lines;
    lines << QStringLiteral("%1 %2").arg(QStringLiteral(APPNAME), QStringLiteral(APPVERSION));
    lines << QStringLiteral("Qt %1 on %2").arg(QString::fromLatin1(qVersion()),
                                                 QSysInfo::prettyProductName());
    lines << tr("Requested renderer: %1")
             .arg(Preview3DRenderBackendFactory::rendererToString(m_renderSettings.renderer));
    lines << tr("Active renderer: %1")
             .arg(m_renderBackend != NULL ? m_renderBackend->displayName()
                                          : tr("unavailable"));
    lines << tr("Fallback reason: %1")
             .arg(m_renderDiagnostic.isEmpty() ? tr("none") : m_renderDiagnostic);
    lines << tr("OpenGL available: %1")
             .arg(Preview3DRenderBackendFactory::gpuBackendAvailable() ? tr("yes") : tr("no"));
    lines << tr("Quality: %1, resolution %2%, shadows %3, haze %4")
             .arg(Preview3DRenderBackendFactory::qualityToString(m_renderSettings.quality))
             .arg(qRound(m_renderSettings.resolutionScale * 100.0))
             .arg(m_renderSettings.shadows ? tr("on") : tr("off"))
             .arg(m_renderSettings.haze ? tr("on") : tr("off"));

    if (m_renderBackend != NULL)
    {
        const Preview3DRenderCapabilities caps = m_renderBackend->capabilities();
        lines << tr("Capabilities: accelerated=%1 shadows=%2 haze=%3 volumetricBeams=%4 msaa=%5")
                 .arg(caps.accelerated ? tr("yes") : tr("no"))
                 .arg(caps.shadows ? tr("yes") : tr("no"))
                 .arg(caps.haze ? tr("yes") : tr("no"))
                 .arg(caps.volumetricBeams ? tr("yes") : tr("no"))
                 .arg(caps.maxSupersample);
        lines << tr("GPU frame time: %1 ms").arg(m_renderBackend->lastGpuFrameMs(), 0, 'f', 2);
        lines << tr("Static uploads: %1, shadow-map renders: %2")
                 .arg(m_renderBackend->staticUploadCount())
                 .arg(m_renderBackend->shadowRenderCount());
        if (m_renderBackend->diagnostics().isEmpty() == false)
            lines << m_renderBackend->diagnostics();
    }

    if (m_view != NULL)
    {
        const Preview3DRenderStats stats = m_view->lastRenderStats();
        lines << tr("Viewport: %1x%2; frame %3 ms; GPU=%4; triangles %5, lines %6, sprites %7")
                 .arg(stats.viewport.width())
                 .arg(stats.viewport.height())
                 .arg(stats.frameMs, 0, 'f', 2)
                 .arg(stats.gpu ? tr("yes") : tr("no"))
                 .arg(stats.triangles)
                 .arg(stats.lines)
                 .arg(stats.sprites);
        lines << tr("Fixtures: %1; truss segments: %2")
                 .arg(stats.fixtures).arg(stats.trussSegments);
    }

    if (m_editCommands != NULL)
    {
        const preview3d::EnvironmentDesc env = m_editCommands->environmentDesc();
        lines << tr("Environment: mode=%1, source=%2, name=%3")
                 .arg(env.mode == preview3d::EnvironmentMode::Imported ? tr("imported") : tr("cuboid"))
                 .arg(env.mode == preview3d::EnvironmentMode::Cuboid ? tr("n/a")
                      : (env.embedded ? tr("embedded") : tr("linked")))
                 .arg(env.name.isEmpty() ? tr("none") : env.name);
        if (env.mode == preview3d::EnvironmentMode::Imported)
        {
            lines << tr("Environment size: %1 x %2 x %3 m; offset (%4, %5, %6); yaw %7; collision %8")
                     .arg(env.dimensions.x(), 0, 'f', 2).arg(env.dimensions.y(), 0, 'f', 2)
                     .arg(env.dimensions.z(), 0, 'f', 2)
                     .arg(env.offset.x(), 0, 'f', 2).arg(env.offset.y(), 0, 'f', 2)
                     .arg(env.offset.z(), 0, 'f', 2).arg(env.yaw, 0, 'f', 1)
                     .arg(env.collision ? tr("on") : tr("off"));
            if (m_environmentAsset != NULL && m_environmentAsset->isValid())
                lines << tr("Environment asset: %1 triangles, %2 parts, %3 materials, %4 textures, hash %5")
                         .arg(m_environmentAsset->triangleCount())
                         .arg(m_environmentAsset->partCount())
                         .arg(m_environmentAsset->materialCount())
                         .arg(m_environmentAsset->textureCount())
                         .arg(m_environmentAsset->hash);
            else
                lines << tr("Environment asset: unavailable");
        }
        lines << tr("Environment fallback: %1")
                 .arg(m_environmentFallbackNotice.isEmpty() ? tr("none") : m_environmentFallbackNotice);
    }

    if (m_vrSupervisor != NULL)
        lines << m_vrSupervisor->diagnosticsText();

    return lines.join(QStringLiteral("\n"));
}

void Preview3D::slotTrussSceneChanged()
{
    if (m_view != NULL)
        m_view->invalidateOccluders();

    // Only real user edits mark the project dirty; loading/clearing does not.
    if (m_loading)
        return;
    if (m_editCommands != NULL && m_editCommands->isApplying())
        return;
    if (m_editCommands != NULL)
        m_editCommands->notifyExternalFromUi();
    if (m_doc != NULL)
        m_doc->setModified();
    updateUndoActions();
}

void Preview3D::slotFixtureSceneChanged()
{
    // Height and pitch live only in the 3D Preview, so a change here must dirty
    // the project just like a truss edit does. Loading/clearing does not.
    if (m_loading)
        return;
    if (m_editCommands != NULL && m_editCommands->isApplying())
        return;
    if (m_editCommands != NULL)
        m_editCommands->notifyExternalFromUi(false, true);
    if (m_doc != NULL)
        m_doc->setModified();
    updateUndoActions();
}

void Preview3D::slotScreenSceneChanged()
{
    if (m_editCommands != NULL && !m_editCommands->isApplying() && !m_loading)
    {
        m_editCommands->notifyExternalFromUi();
        if (m_doc != NULL)
            m_doc->setModified();
        updateUndoActions();
    }
    updateScreenPictures();
}

bool Preview3D::saveXML(QXmlStreamWriter *doc) const
{
    if (m_newerSchema && !m_allowNewerSchemaSave)
    {
        const QMessageBox::StandardButton answer = QMessageBox::question(
                    const_cast<Preview3D *>(this),
                    tr("Newer 3D Preview schema"),
                    tr("%1\n\nSave anyway?").arg(m_schemaWarning),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return false;
        m_allowNewerSchemaSave = true;
    }

    doc->writeStartElement(KXMLQLCPreview3D);
    preview3d::Preview3DSchema::writeSchemaVersion(doc);

    double yaw = 0.0, pitch = 0.0, dist = 0.0;
    QVector3D target;
    if (m_view != NULL)
        m_view->camera(yaw, pitch, dist, target);

    doc->writeAttribute("Yaw", QString::number(yaw, 'g', 8));
    doc->writeAttribute("Pitch", QString::number(pitch, 'g', 8));
    doc->writeAttribute("Dist", QString::number(dist, 'g', 8));
    doc->writeAttribute("TargetX", QString::number(target.x(), 'g', 8));
    doc->writeAttribute("TargetY", QString::number(target.y(), 'g', 8));
    doc->writeAttribute("TargetZ", QString::number(target.z(), 'g', 8));
    doc->writeAttribute("Grid", (m_gridAction != NULL && m_gridAction->isChecked()) ? "true" : "false");
    doc->writeAttribute("BeamPreview", (m_beamPreviewAction != NULL && m_beamPreviewAction->isChecked()) ? "true" : "false");
    doc->writeAttribute("LivePreview", (m_livePreviewAction != NULL && m_livePreviewAction->isChecked()) ? "true" : "false");
    doc->writeAttribute("Panel", (m_trussAction != NULL && m_trussAction->isChecked()) ? "true" : "false");

    if (m_trussScene != NULL)
        m_trussScene->saveXML(doc);

    if (m_fixtureScene != NULL)
        m_fixtureScene->saveXML(doc);

    if (m_editCommands != NULL)
    {
        const preview3d::LightingSettings lighting = m_editCommands->lightingSettings();
        if (!preview3d::Preview3DSchema::isDefaultLighting(lighting))
            preview3d::Preview3DSchema::writeLighting(doc, lighting);
        const preview3d::EnvironmentDesc environment = m_editCommands->environmentDesc();
        if (!preview3d::Preview3DSchema::isDefaultEnvironment(environment))
        {
            QByteArray assetBytes;
            if (environment.mode == preview3d::EnvironmentMode::Imported &&
                environment.embedded && !environment.sourceHash.isEmpty())
            {
                if (m_environmentAsset != NULL && m_environmentAsset->isValid() &&
                    m_environmentAsset->hash == environment.sourceHash)
                    assetBytes = m_environmentAsset->bytes;
                else
                {
                    const QSharedPointer<const preview3d::EnvironmentAsset> cached =
                            preview3d::EnvironmentAsset::fromStore(environment.sourceHash);
                    if (cached != NULL)
                        assetBytes = cached->bytes;
                }
            }
            preview3d::Preview3DSchema::writeEnvironment(doc, environment, assetBytes);
        }
        if (!preview3d::Preview3DSchema::isDefaultMolleton(m_editCommands->molletonSides()))
            preview3d::Preview3DSchema::writeMolleton(doc, m_editCommands->molletonSides());
    }

    m_vrSettings.writeXml(doc);

    doc->writeEndElement(); // Preview3D
    return true;
}

bool Preview3D::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCPreview3D)
    {
        root.skipCurrentElement();
        return false;
    }

    const QXmlStreamAttributes a = root.attributes();
    const bool grid = (a.value("Grid") != "false");
    const bool beamPreview = (a.value("BeamPreview") == "true");
    const bool livePreview = (a.value("LivePreview") == "true");
    const bool panel = (a.value("Panel") == "true");
    const int schemaVersion = preview3d::Preview3DSchema::readSchemaVersion(a);
    m_newerSchema = schemaVersion > preview3d::Preview3DSchema::kCurrentVersion;
    m_schemaWarning = m_newerSchema
            ? preview3d::Preview3DSchema::newerVersionWarning(schemaVersion) : QString();
    m_allowNewerSchemaSave = false;
    preview3d::LightingSettings lighting;
    preview3d::EnvironmentDesc environment;
    QByteArray environmentAssetBytes;
    QString environmentError;
    bool environmentReadOk = true;
    quint8 molletonSides = 0;
    preview3d::vr::VrSettings projectVrSettings = m_vrSettings;
    bool projectVrPresent = false;

    m_loading = true;

    // Reads (and consumes) the <Trusses>/<Links>/<Fixtures> children.
    if (m_trussScene != NULL)
        m_trussScene->beginLoad();
    if (m_fixtureScene != NULL)
        m_fixtureScene->beginLoad();

    while (root.readNextStartElement())
    {
        if (root.name() == KXMLQLCPreview3DTrusses || root.name() == KXMLQLCPreview3DLinks)
        {
            if (m_trussScene != NULL)
                m_trussScene->loadXML(root);
            else
                root.skipCurrentElement();
        }
        else if (root.name() == KXMLQLCPreview3DFixtures)
        {
            if (m_fixtureScene != NULL)
                m_fixtureScene->loadXML(root);
            else
                root.skipCurrentElement();
        }
        else if (root.name() == KXMLQLCPreview3DLighting)
        {
            preview3d::Preview3DSchema::readLighting(root, lighting);
        }
        else if (root.name() == KXMLQLCPreview3DEnvironment)
        {
            environmentReadOk = preview3d::Preview3DSchema::readEnvironment(
                        root, environment, &environmentAssetBytes, &environmentError);
        }
        else if (root.name() == KXMLQLCPreview3DMolleton)
        {
            preview3d::Preview3DSchema::readMolleton(root, molletonSides);
        }
        else if (root.name() == KXMLQLCPreview3DVR)
        {
            preview3d::vr::VrSettings::readXml(root, projectVrSettings,
                                               &projectVrPresent);
        }
        else
        {
            root.skipCurrentElement();
        }
    }

    if (m_trussScene != NULL)
        m_trussScene->endLoad();

    if (m_gridAction != NULL)
        m_gridAction->setChecked(grid);
    if (m_beamPreviewAction != NULL)
        m_beamPreviewAction->setChecked(beamPreview);
    if (m_livePreviewAction != NULL)
        m_livePreviewAction->setChecked(livePreview);
    if (m_trussAction != NULL)
        m_trussAction->setChecked(panel);

    if (m_view != NULL && a.hasAttribute("Dist"))
    {
        m_view->setCamera(a.value("Yaw").toDouble(),
                          a.value("Pitch").toDouble(),
                          a.value("Dist").toDouble(),
                          QVector3D(a.value("TargetX").toDouble(),
                                    a.value("TargetY").toDouble(),
                                    a.value("TargetZ").toDouble()));
    }
    else if (m_view != NULL)
    {
        m_view->resetView();
    }

    m_loading = false;
    cancelEnvironmentJob();
    m_environmentAsset.clear();
    m_loadedEnvironmentHash = environment.sourceHash;
    m_loadedEnvironmentNotice.clear();
    if (!environmentAssetBytes.isEmpty())
    {
        if (environment.sourceHash.isEmpty())
            environment.sourceHash = preview3d::environmentHash(environmentAssetBytes);
        QSharedPointer<const preview3d::EnvironmentAsset> asset;
        QString assetError;
        if (!preview3d::EnvironmentAsset::store(environmentAssetBytes, asset, &assetError) ||
            asset == NULL || asset->hash != environment.sourceHash)
        {
            m_loadedEnvironmentNotice = tr("Embedded environment asset is corrupt or has a hash mismatch; using the room cuboid.");
        }
    }
    if (!environmentReadOk && m_loadedEnvironmentNotice.isEmpty())
    {
        m_loadedEnvironmentNotice = environmentError.isEmpty()
                ? tr("Environment asset is corrupt; using the room cuboid.")
                : tr("Environment asset is corrupt (%1); using the room cuboid.").arg(environmentError);
    }
    if (environment.mode == preview3d::EnvironmentMode::Imported && environment.embedded &&
        environmentAssetBytes.isEmpty() && m_loadedEnvironmentNotice.isEmpty())
    {
        m_loadedEnvironmentNotice = tr("Embedded environment asset is missing; using the room cuboid.");
    }
    if (m_editCommands != NULL)
    {
        m_editCommands->rebuildSceneFromUi(true);
        m_editCommands->loadSceneExtensions(lighting, environment, molletonSides);
    }
    if (projectVrPresent)
        applyVrSettings(projectVrSettings, false, false);
    updateUndoActions();
    updateSceneExtensions();
    updateRenderStatus();
    return true;
}

void Preview3D::slotGeometryChanged()
{
    refresh();
}

void Preview3D::slotFit()
{
    if (m_view != NULL)
        m_view->fitToRoom();
}

void Preview3D::slotReset()
{
    if (m_view != NULL)
        m_view->resetView();
}

bool Preview3D::undo()
{
    return (m_editCommands != NULL) && m_editCommands->undo();
}

bool Preview3D::redo()
{
    return (m_editCommands != NULL) && m_editCommands->redo();
}

void Preview3D::slotUndo()
{
    undo();
}

void Preview3D::slotRedo()
{
    redo();
}

void Preview3D::updateUndoActions()
{
    const bool operate = (m_doc != NULL && m_doc->mode() == Doc::Operate);
    if (m_undoAction != NULL)
        m_undoAction->setEnabled(!operate && m_editCommands != NULL &&
                                 m_editCommands->controller()->canUndo());
    if (m_redoAction != NULL)
        m_redoAction->setEnabled(!operate && m_editCommands != NULL &&
                                 m_editCommands->controller()->canRedo());
}

void Preview3D::updateSceneExtensions()
{
    if (m_editCommands == NULL)
        return;
    const double ambient = m_editCommands->lightingSettings().ambientLevel;
    if (m_view != NULL)
        m_view->setAmbientLevel(ambient);
    refreshEnvironment();
}

preview3d::EnvironmentDesc Preview3D::environmentDescriptor() const
{
    return (m_editCommands != NULL) ? m_editCommands->environmentDesc()
                                    : preview3d::EnvironmentDesc();
}

QString Preview3D::projectDirectory() const
{
    if (m_doc == NULL)
        return QString();
    App *app = qobject_cast<App *>(m_doc->parent());
    if (app != NULL && !app->fileName().isEmpty())
        return QFileInfo(app->fileName()).absolutePath();
    return QString();
}

QString Preview3D::resolveLinkedPath(const QString &path) const
{
    if (path.isEmpty())
        return QString();
    const QFileInfo info(path);
    if (info.isAbsolute())
        return info.absoluteFilePath();
    QString base = projectDirectory();
    if (base.isEmpty())
        base = QDir::currentPath();
    return QDir(base).absoluteFilePath(path);
}

void Preview3D::cancelEnvironmentJob()
{
    ++m_environmentGeneration;
    if (m_environmentJob != NULL)
    {
        preview3d::EnvironmentImportJob *job = m_environmentJob;
        m_environmentJob = NULL;
        job->cancel();
        job->wait();
        job->disconnect(this);
        delete job;
    }
    m_environmentJobPath.clear();
    m_environmentJobHash.clear();
    m_environmentJobExpectedHash.clear();
}

void Preview3D::startLinkedEnvironmentImport(const preview3d::EnvironmentDesc &environment,
                                             const QString &resolvedPath,
                                             const QString &rawHash)
{
    cancelEnvironmentJob();
    preview3d::EnvironmentImportOptions options;
    options.uniformScale = false;
    if (environment.dimensions.x() > 0.01f && environment.dimensions.y() > 0.01f &&
        environment.dimensions.z() > 0.01f)
        options.targetDimensions = environment.dimensions;
    m_environmentJob = new preview3d::EnvironmentImportJob(resolvedPath, options, this);
    m_environmentJobPath = resolvedPath;
    m_environmentJobHash = rawHash;
    m_environmentJobExpectedHash = environment.sourceHash;
    const quint64 generation = ++m_environmentGeneration;
    QPointer<preview3d::EnvironmentImportJob> guard(m_environmentJob);
    const QString expectedHash = environment.sourceHash;
    connect(m_environmentJob, &preview3d::EnvironmentImportJob::importFinished,
            this, [this, guard, generation, expectedHash](const preview3d::EnvironmentImportResult &result) {
        if (guard.isNull())
            return;
        preview3d::EnvironmentImportJob *job = guard.data();
        job->wait();
        if (m_environmentJob == job)
            m_environmentJob = NULL;
        job->disconnect(this);
        job->deleteLater();
        if (generation != m_environmentGeneration)
            return;
        m_environmentJobPath.clear();
        m_environmentJobHash.clear();
        m_environmentJobExpectedHash.clear();
        if (!result.ok)
        {
            m_loadedEnvironmentHash = expectedHash;
            m_loadedEnvironmentNotice = tr("Linked environment import failed (%1); using the room cuboid.")
                    .arg(result.error.message);
            refreshEnvironment();
            return;
        }
        if (!expectedHash.isEmpty() && result.hash != expectedHash)
        {
            m_loadedEnvironmentHash = expectedHash;
            m_loadedEnvironmentNotice = tr("Linked environment file changed or normalizes differently than the saved asset; using the room cuboid.");
            refreshEnvironment();
            return;
        }
        QSharedPointer<const preview3d::EnvironmentAsset> asset;
        QString storeError;
        if (!preview3d::EnvironmentAsset::store(result.asset, asset, &storeError))
        {
            m_loadedEnvironmentHash = expectedHash;
            m_loadedEnvironmentNotice = tr("Linked environment asset could not be cached (%1); using the room cuboid.")
                    .arg(storeError);
            refreshEnvironment();
            return;
        }
        if (m_loadedEnvironmentHash == expectedHash)
            m_loadedEnvironmentNotice.clear();
        refreshEnvironment();
    });
    m_environmentJob->start();
}

void Preview3D::refreshEnvironment()
{
    if (m_environmentRefreshing || m_editCommands == NULL || m_view == NULL)
        return;
    m_environmentRefreshing = true;
    const preview3d::EnvironmentDesc env = m_editCommands->environmentDesc();
    QSharedPointer<const preview3d::EnvironmentAsset> asset;
    QString notice;

    if (env.mode == preview3d::EnvironmentMode::Cuboid)
    {
        cancelEnvironmentJob();
        notice.clear();
    }
    else if (env.embedded)
    {
        cancelEnvironmentJob();
        if (!env.sourceHash.isEmpty())
            asset = preview3d::EnvironmentAsset::fromStore(env.sourceHash);
        if (asset == NULL)
        {
            if (m_loadedEnvironmentHash == env.sourceHash &&
                !m_loadedEnvironmentNotice.isEmpty())
                notice = m_loadedEnvironmentNotice;
            else
                notice = tr("Embedded environment asset is missing or corrupt; using the room cuboid.");
        }
    }
    else
    {
        const QString resolved = resolveLinkedPath(env.linkedPath);
        if (resolved.isEmpty() || !QFileInfo::exists(resolved))
        {
            cancelEnvironmentJob();
            notice = tr("Linked environment file is missing (%1); using the room cuboid.")
                    .arg(env.linkedPath.isEmpty() ? tr("no path") : env.linkedPath);
        }
        else
        {
            const QString rawHash = preview3d::EnvironmentAsset::fileHash(resolved);
            if (!env.linkedHash.isEmpty() && rawHash != env.linkedHash)
            {
                cancelEnvironmentJob();
                notice = tr("Linked environment file changed (hash mismatch): %1. Using the room cuboid.")
                        .arg(env.linkedPath);
            }
            else if (!env.sourceHash.isEmpty())
            {
                asset = preview3d::EnvironmentAsset::fromStore(env.sourceHash);
            }
            if (asset != NULL)
            {
                cancelEnvironmentJob();
            }
            else if (notice.isEmpty() &&
                     m_loadedEnvironmentHash == env.sourceHash &&
                     !m_loadedEnvironmentNotice.isEmpty())
            {
                cancelEnvironmentJob();
                notice = m_loadedEnvironmentNotice;
            }
            else if (notice.isEmpty())
            {
                if (m_environmentJob != NULL &&
                    m_environmentJobPath == QFileInfo(resolved).absoluteFilePath() &&
                    m_environmentJobHash == rawHash)
                {
                    notice = tr("Loading linked environment: %1...")
                            .arg(env.name.isEmpty() ? env.linkedPath : env.name);
                }
                else
                {
                    startLinkedEnvironmentImport(env, resolved, rawHash);
                    notice = tr("Loading linked environment: %1...")
                            .arg(env.name.isEmpty() ? env.linkedPath : env.name);
                }
            }
        }
    }

    m_environmentAsset = asset;
    m_environmentApplied = env;
    m_environmentFallbackNotice = notice;
    QSharedPointer<const preview3d::EnvironmentAsset> viewAsset;
    if (asset != NULL && asset->isValid() &&
        env.mode == preview3d::EnvironmentMode::Imported)
        viewAsset = asset;
    m_view->setEnvironment(env, viewAsset, notice);
    refreshEnvironmentDialogState();
    updateRenderStatus();
    m_environmentRefreshing = false;
}

void Preview3D::refreshEnvironmentDialogState()
{
    if (m_environmentDialog == NULL)
        return;
    preview3d::RoomBounds room;
    StageGeometry *sg = StageGeometry::instance();
    if (sg != NULL)
    {
        const StageGeom::Room r = sg->room();
        const StageGeom::Stage st = sg->stage();
        room.minX = r.minX(); room.maxX = r.maxX();
        room.minY = r.minY(); room.maxY = r.maxY();
        room.minZ = r.minZ(); room.maxZ = r.maxZ();
        room.stageX = st.sx(); room.stageY = st.sy();
    }
    m_environmentDialog->setCurrentState(m_editCommands ? m_editCommands->environmentDesc()
                                                       : preview3d::EnvironmentDesc(),
                                         m_environmentAsset,
                                         m_environmentFallbackNotice,
                                         room, projectDirectory());
}

void Preview3D::showEnvironmentDialog()
{
    if (m_environmentDialog == NULL)
    {
        m_environmentDialog = new Preview3DEnvironmentDialog(this);
        m_environmentDialog->setAttribute(Qt::WA_DeleteOnClose, false);
        connect(m_environmentDialog, &Preview3DEnvironmentDialog::environmentEdited,
                this, &Preview3D::slotEnvironmentEdited);
        connect(m_environmentDialog, &Preview3DEnvironmentDialog::environmentApplyRequested,
                this, &Preview3D::slotEnvironmentApplyRequested);
        connect(m_environmentDialog, &QObject::destroyed, this, [this]() {
            m_environmentDialog = NULL;
        });
    }
    refreshEnvironmentDialogState();
    m_environmentDialog->show();
    m_environmentDialog->raise();
    m_environmentDialog->activateWindow();
}

void Preview3D::slotEnvironment()
{
    showEnvironmentDialog();
}

void Preview3D::slotEnvironmentEdited(const preview3d::EnvironmentDesc &environment)
{
    if (m_editCommands == NULL || m_loading)
        return;
    if (!m_editCommands->setEnvironment(environment))
        refreshEnvironmentDialogState();
}

void Preview3D::slotEnvironmentApplyRequested(const preview3d::EnvironmentDesc &environment,
                                              const QByteArray &assetBytes,
                                              const QString &linkedPath,
                                              const QString &linkedHash)
{
    preview3d::EnvironmentDesc env = environment;
    env.mode = preview3d::EnvironmentMode::Imported;
    QSharedPointer<const preview3d::EnvironmentAsset> asset;
    QString notice;
    if (env.embedded)
    {
        env.linkedPath.clear();
        env.linkedHash.clear();
        if (assetBytes.isEmpty())
        {
            notice = tr("Imported environment asset is empty; using the room cuboid.");
        }
        else
        {
            QString err;
            if (!preview3d::EnvironmentAsset::store(assetBytes, asset, &err))
            {
                notice = tr("Imported environment asset is invalid (%1); using the room cuboid.")
                        .arg(err);
            }
            else
            {
                env.sourceHash = asset->hash;
                m_loadedEnvironmentHash = env.sourceHash;
                m_loadedEnvironmentNotice.clear();
            }
        }
    }
    else
    {
        env.embedded = false;
        env.linkedPath = linkedPath;
        env.linkedHash = linkedHash;
        const QString resolved = resolveLinkedPath(linkedPath);
        if (resolved.isEmpty() || !QFileInfo::exists(resolved) ||
            preview3d::EnvironmentAsset::fileHash(resolved) != linkedHash)
        {
            notice = tr("Linked environment file is missing or changed; using the room cuboid.");
        }
        else if (!assetBytes.isEmpty())
        {
            QString err;
            if (!preview3d::EnvironmentAsset::store(assetBytes, asset, &err) ||
                asset == NULL)
            {
                notice = tr("Imported environment asset is invalid (%1); using the room cuboid.")
                        .arg(err);
            }
            else if (!env.sourceHash.isEmpty() && asset->hash != env.sourceHash)
            {
                notice = tr("Imported environment asset hash mismatch; using the room cuboid.");
            }
            else
            {
                env.sourceHash = asset->hash;
                m_loadedEnvironmentHash = env.sourceHash;
                m_loadedEnvironmentNotice.clear();
            }
        }
    }
    if (!notice.isEmpty())
    {
        m_loadedEnvironmentHash = env.sourceHash;
        m_loadedEnvironmentNotice = notice;
    }
    if (m_editCommands != NULL)
    {
        if (!m_editCommands->setEnvironment(env))
            refreshEnvironmentDialogState();
    }
    else
    {
        refreshEnvironment();
    }
}

void Preview3D::applyVrSettings(const preview3d::vr::VrSettings &settings,
                                bool persistGlobal, bool markDocument)
{
    preview3d::vr::VrSettings normalized = settings;
    normalized.normalize();
    const bool changed = (normalized != m_vrSettings);
    m_vrSettings = normalized;
    if (changed && persistGlobal)
        m_vrSettings.save();
    if (changed && markDocument && m_doc != NULL)
        m_doc->setModified();
    if (m_vrSupervisor != NULL)
        m_vrSupervisor->setSettings(m_vrSettings);
    updateVrUi();
}

void Preview3D::updateVrUi()
{
    if (m_vrAction != NULL)
    {
        const bool show = preview3d::vr::VrSupervisor::buildSupportsVr() &&
                m_vrSettings.enabled;
        m_vrAction->setVisible(show);
        if (m_vrSupervisor != NULL)
        {
            const preview3d::vr::VrState state = m_vrSupervisor->state();
            const bool stopping = state == preview3d::vr::VrState::Stopping;
            const bool active = state == preview3d::vr::VrState::Starting ||
                    state == preview3d::vr::VrState::Running || stopping;
            m_vrAction->setText(active ? tr("Stop VR") : tr("Start VR"));
            m_vrAction->setIcon(AppIcons::icon(active ? "power-off" : "vr-headset", 24));
            m_vrAction->setEnabled(stopping ? false :
                                   (state == preview3d::vr::VrState::Available ||
                                    state == preview3d::vr::VrState::Failed ||
                                    state == preview3d::vr::VrState::Starting ||
                                    state == preview3d::vr::VrState::Running));
            m_vrAction->setToolTip(m_vrSupervisor->stateText());
        }
    }
    updateRenderStatus();
    updateScreenPictures();
}

QByteArray Preview3D::buildVrSceneSnapshot() const
{
    if (m_editCommands == NULL)
        return QByteArray();
    preview3d::Preview3DScene scene = m_editCommands->controller()->scene();
    if (m_gridAction != NULL)
        scene.gridVisible = m_gridAction->isChecked();
    if (m_beamPreviewAction != NULL)
        scene.beamPreview = m_beamPreviewAction->isChecked();
    if (m_livePreviewAction != NULL)
        scene.livePreview = m_livePreviewAction->isChecked();
    scene.environment = m_editCommands->environmentDesc();
    scene.lighting = m_editCommands->lightingSettings();
    scene.assetHashes.clear();
    if (scene.environment.mode == preview3d::EnvironmentMode::Imported &&
        !scene.environment.sourceHash.isEmpty())
        scene.assetHashes << scene.environment.sourceHash;
    return preview3d::SceneSnapshotCodec::encode(scene);
}

void Preview3D::slotVrToggled()
{
    if (m_vrSupervisor == NULL)
        return;
    const preview3d::vr::VrState state = m_vrSupervisor->state();
    if (state == preview3d::vr::VrState::Starting ||
        state == preview3d::vr::VrState::Running ||
        state == preview3d::vr::VrState::Stopping)
    {
        m_vrSupervisor->stop();
        updateVrUi();
        return;
    }
    if (!m_vrSettings.enabled)
        return;
    const preview3d::Preview3DScene scene =
            m_editCommands != NULL ? m_editCommands->controller()->scene()
                                   : preview3d::Preview3DScene();
    preview3d::vr::VrSessionContext context;
    context.revision = scene.revision;
    context.mode = (m_doc != NULL && m_doc->mode() == Doc::Operate) ? 1 : 0;
    context.sceneSnapshot = buildVrSceneSnapshot();
    context.assetHashes = scene.assetHashes;
    if (context.assetHashes.isEmpty() &&
        scene.environment.mode == preview3d::EnvironmentMode::Imported &&
        !scene.environment.sourceHash.isEmpty())
        context.assetHashes << scene.environment.sourceHash;
    context.cacheDir = preview3d::EnvironmentAssetStore::cacheDirectory();
    m_vrSupervisor->setSessionContext(context);
    m_vrSupervisor->setSettings(m_vrSettings);
    m_vrSupervisor->start();
    updateVrUi();
}

void Preview3D::slotVrSceneChanged()
{
    if (m_view != NULL)
    {
        m_view->invalidateOccluders();
        m_view->update();
    }
    if (m_vrSupervisor == NULL || m_vrSnapshotTimer == NULL)
        return;
    const preview3d::vr::VrState state = m_vrSupervisor->state();
    if (state != preview3d::vr::VrState::Starting &&
        state != preview3d::vr::VrState::Running)
        return;
    if (!m_vrSnapshotTimer->isActive())
        m_vrSnapshotTimer->start();
}

void Preview3D::slotVrSnapshotFlush()
{
    if (m_vrSupervisor == NULL || m_editCommands == NULL)
        return;
    const preview3d::vr::VrState state = m_vrSupervisor->state();
    if (state != preview3d::vr::VrState::Starting &&
        state != preview3d::vr::VrState::Running)
        return;
    const QByteArray snapshot = buildVrSceneSnapshot();
    m_vrSupervisor->sendSceneSnapshot(m_editCommands->controller()->scene().revision,
                                      snapshot);
}

void Preview3D::slotVrLiveChanged()
{
    if (m_vrSupervisor == NULL || m_fixtureScene == NULL)
        return;
    const preview3d::vr::VrState state = m_vrSupervisor->state();
    if (state != preview3d::vr::VrState::Starting &&
        state != preview3d::vr::VrState::Running)
        return;
    const preview3d::SceneLiveState live = m_fixtureScene->liveState();
    const QByteArray bytes = preview3d::SceneSnapshotCodec::encodeLiveState(live);
    m_vrSupervisor->sendLiveState(live.sequence, int(live.source), bytes);
}

void Preview3D::slotVrEditRequest(const preview3d::vr::EditRequestMessage &request)
{
    if (m_vrSupervisor == NULL || m_editCommands == NULL)
        return;
    auto it = m_vrEditResults.constFind(request.transactionId);
    if (it != m_vrEditResults.constEnd())
    {
        m_vrSupervisor->sendEditResult(it.value());
        return;
    }
    preview3d::EditCommand command;
    preview3d::EditResult result;
    if (request.commandType == QStringLiteral("Undo") ||
        request.commandType == QStringLiteral("Redo"))
    {
        const bool ok = request.commandType == QStringLiteral("Undo")
                ? m_editCommands->undo() : m_editCommands->redo();
        result.accepted = ok;
        result.code = ok ? preview3d::EditResult::Ok : preview3d::EditResult::NotFound;
        result.reason = ok ? QString() : (request.commandType == QStringLiteral("Undo")
                                          ? tr("nothing to undo") : tr("nothing to redo"));
        result.revision = m_editCommands->controller()->scene().revision;
    }
    else if (!preview3d::commandTypeFromName(request.commandType, command.type))
    {
        result.code = preview3d::EditResult::InvalidCommand;
        result.reason = tr("Unknown VR edit command: %1").arg(request.commandType);
        result.accepted = false;
        result.revision = m_editCommands->controller()->scene().revision;
    }
    else
    {
        command.params = request.params;
        command.baseRevision = request.baseRevision;
        result = m_editCommands->controller()->apply(command);
    }
    preview3d::vr::EditResultMessage message;
    message.transactionId = request.transactionId;
    message.accepted = result.accepted;
    message.code = int(result.code);
    message.reason = result.reason;
    message.revision = result.revision;
    if (result.accepted && m_doc != NULL)
        m_doc->setModified();
    m_vrSupervisor->sendEditResult(message);
    m_vrEditResults.insert(request.transactionId, message);
    m_vrEditOrder << request.transactionId;
    while (m_vrEditOrder.size() > 128)
        m_vrEditResults.remove(m_vrEditOrder.takeFirst());
    updateUndoActions();
}

bool Preview3D::isLivePreviewEnabled() const
{
    return (m_livePreviewAction != NULL) && m_livePreviewAction->isChecked();
}

void Preview3D::setLivePreviewEnabled(bool on)
{
    if (m_livePreviewAction != NULL)
        m_livePreviewAction->setChecked(on);
    else if (m_fixtureScene != NULL)
        m_fixtureScene->setLivePreview(on);
}

void Preview3D::slotLivePreviewToggled(bool on)
{
    if (m_fixtureScene != NULL)
        m_fixtureScene->setLivePreview(on);
    slotVrSceneChanged();
    updateRenderStatus();
}

void Preview3D::slotGridToggled(bool on)
{
    if (m_view != NULL)
        m_view->setGridVisible(on);
    slotVrSceneChanged();
}

void Preview3D::slotBeamPreviewToggled(bool on)
{
    if (m_view != NULL)
        m_view->setBeamPreview(on);
    slotVrSceneChanged();
}

void Preview3D::slotPanelSelectorChanged(int index)
{
    if (index == PanelScreens && m_screenPanel == NULL)
        index = PanelNone;
    setActivePanel(index);
}

void Preview3D::setActivePanel(int panel)
{
    if (panel < PanelNone || panel > PanelScreens)
        panel = PanelNone;
    if (panel == PanelScreens && m_screenPanel == NULL)
        panel = PanelNone;
    const int previousPanel = m_activePanel;
    m_activePanel = panel;

    auto syncChecked = [](QAction *action, bool checked) {
        if (action == NULL)
            return;
        QSignalBlocker blocker(action);
        action->setChecked(checked);
    };
    syncChecked(m_trussAction, panel == PanelTruss);
    syncChecked(m_fixtureAction, panel == PanelFixtures);
    syncChecked(m_boothAction, panel == PanelBooth);
    syncChecked(m_screenAction, panel == PanelScreens);
    if (m_panelSelector != NULL)
        m_panelSelector->setCurrentIndex(panel, false);

    const bool truss = (panel == PanelTruss);
    const bool fixtures = (panel == PanelFixtures);
    const bool screens = (panel == PanelScreens);

    if (m_trussPanel != NULL)
    {
        m_trussPanel->setVisible(truss);
        if (!truss && previousPanel == PanelTruss)
            m_trussPanel->setSelectedId(-1);
    }
    if (m_fixturePanel != NULL)
    {
        m_fixturePanel->setVisible(fixtures);
        if (!fixtures && previousPanel == PanelFixtures)
            m_fixturePanel->setSelectedId(-1);
    }
    if (m_screenPanel != NULL)
    {
        m_screenPanel->setVisible(screens);
        m_view->setScreenInteractive(screens);
        if (!screens && previousPanel == PanelScreens)
            m_view->setSelectedScreen(-1);
        else if (screens)
            m_view->setSelectedScreen(m_screenPanel->selectedId());
    }
    if (m_view != NULL)
    {
        m_view->setTrussInteractive(truss);
        if (!truss && previousPanel == PanelTruss)
            m_view->setSelectedTruss(-1);
        m_view->setFixtureInteractive(fixtures);
        if (!fixtures && previousPanel == PanelFixtures)
            m_view->setSelectedFixture(-1);
    }
    refreshBooth();
}

void Preview3D::slotTrussToggled(bool on)
{
    if (on)
        setActivePanel(PanelTruss);
    else if (m_activePanel == PanelTruss)
        setActivePanel(PanelNone);
}

void Preview3D::slotFixtureToggled(bool on)
{
    if (on)
        setActivePanel(PanelFixtures);
    else if (m_activePanel == PanelFixtures)
        setActivePanel(PanelNone);
}

void Preview3D::slotScreensToggled(bool on)
{
    if (m_screenPanel == NULL)
        return;
    if (on)
        setActivePanel(PanelScreens);
    else if (m_activePanel == PanelScreens)
        setActivePanel(PanelNone);
}

void Preview3D::updateScreenPictures()
{
    VisualManager *visuals = VisualManager::instance();
    if (visuals == NULL || m_view == NULL)
        return;
    const preview3d::vr::VrState vrState = m_vrSupervisor != NULL
            ? m_vrSupervisor->state() : preview3d::vr::VrState::Disabled;
    const bool vrActive = vrState == preview3d::vr::VrState::Starting ||
            vrState == preview3d::vr::VrState::Running;
    const bool wanted = (isVisible() || vrActive) && visuals->scene()->isEnabled() &&
            visuals->scene()->screens().isEmpty() == false;
    visuals->setPreviewWanted(this, wanted, m_renderSettings.screenPicture());
    if (wanted == false)
    {
        m_view->setScreenPicture(QImage());
        if (m_editCommands != NULL)
            m_editCommands->setScreenPicture(QImage());
    }
}

void Preview3D::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    updateScreenPictures();
}

void Preview3D::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    updateScreenPictures();
}

void Preview3D::refreshBooth()
{
    const VCLiveMusic *widget = VCLiveMusic::showWidget();
    QPointF front;
    double audience = 1.0;
    QString preset;
    if (m_activePanel == PanelBooth && widget != NULL && widget->booth(front, audience, preset))
        m_view->setBooth(front, audience, preset);
    else
        m_view->hideBooth();
}

void Preview3D::slotBoothMoved(double x, double y)
{
    if (VCLiveMusic *widget = VCLiveMusic::showWidget())
        widget->setBooth(QPointF(x, y));
}

void Preview3D::refresh()
{
    StageGeometry *sg = StageGeometry::instance();
    if (sg == NULL || m_view == NULL)
        return;

    const StageGeom::Room r = sg->room();
    const StageGeom::Stage st = sg->stage();

    m_view->setScene(r.minX(), r.maxX(), r.minY(), r.maxY(),
                     r.minZ(), r.maxZ(), st.sx(), st.sy());

    if (m_trussPanel != NULL)
        m_trussPanel->setFloorZ(r.minZ());
    if (m_fixturePanel != NULL)
        m_fixturePanel->setFloorZ(r.minZ());

    refreshBooth();

}

QString Preview3D::sceneInfoText() const
{
    StageGeometry *sg = StageGeometry::instance();
    if (sg == NULL)
        return QString();
    const StageGeom::Room r = sg->room();
    const StageGeom::Stage st = sg->stage();
    return tr("Room %1 \u00d7 %2 m   \u00b7   Stage %3 \u00d7 %4 m   \u00b7   Stage height %5 m")
        .arg(r.maxX() - r.minX(), 0, 'f', 2)
        .arg(r.maxY() - r.minY(), 0, 'f', 2)
        .arg(st.sx(), 0, 'f', 2)
        .arg(st.sy(), 0, 'f', 2)
        .arg(sg->stageHeight(), 0, 'f', 2);
}
