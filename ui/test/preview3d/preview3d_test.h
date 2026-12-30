/*
  Q Light Controller Plus
  preview3d_test.h

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#ifndef PREVIEW3D_TEST_H
#define PREVIEW3D_TEST_H

#include <QObject>

class Preview3D_Test final : public QObject
{
    Q_OBJECT

private slots:
    void backendNamesRoundTrip();
    void settingsRoundTrip();
    void autoFallsBackToSoftware();
    void explicitGpuSelection();
    void forcedGpuFallback();
    void gpuContextLoss();
    void gpuStaticFrame();
    void gpuEffectsFrame();
    void picturesOnDisplays_data();
    void picturesOnDisplays();
    void softwareRasterCounters();
    void multiHeadRespectsMasterAndShutter();
    void fixtureLayoutAndWhiteBarCalibration();
    void hidingFixturePreservesMonitorData();
    void unplacedSmokeFixtureVisibilityToggle();
    void fixtureDescriptorAdapterCoversLibrary();
    void bvhBeamCollisionSwitch();
    void designLivePreviewToggle();
    void linkedAndPerHeadPlacements();
    void livePreviewViewFlagRoundTrip();
    void desktopEditsUseCommandController();
    void fixtureRemoveUndoRestoresMonitor();
    void preview3dSchemaV2RoundTrip();
    void vulkanClearFrame();
    void vulkanBoothAndStrobePanel();
    void vulkanCrashGuardAndFallback();
    void vulkanSceneFrameAndTiers();
    void vulkanFixtureLightDimmingAndColor();
    void vulkanCuboidWallsWattageAndSoftBorder();
    void vulkanVolumetricSmokeAndHaze();
    void vulkanEnvironmentTexturesAndBlending();
    void openglSimplifiedEnvironmentFrame();
    void softwareEnvironmentCuboidNoticeAndCollision();
    void environmentImportDialogPersistenceFallback();
    void vulkanPassthroughAlphaAndEnvironmentFade();
    void vrSettingsDialogAndDisabledDefault();
    void vrUiEventsSyncSettingsAndDesignLivePreview();
    void vrModeEventSwitchesDocMode();
    void vrEditRequestAppliesOnceAndSchedulesSnapshot();
    void stageMolletonPersistenceAndRender();
    void vrSettingsProjectRoundTrip();
    void vrScreenCommandsSyncVisualsAndSnapshot();
    void trussJointsRenderAcrossViews();
    void cameraGlidesAndZoomsToMouse();
    void toolbarPanelSelectorAndSettings();
};

#endif
