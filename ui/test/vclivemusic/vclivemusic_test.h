/*
  Q Light Controller Plus - Test Unit
  vclivemusic_test.h

  Licensed under the Apache License, Version 2.0
*/

#ifndef VCLIVEMUSIC_TEST_H
#define VCLIVEMUSIC_TEST_H

#include <QObject>

#include "vclivemusicpreset.h"

class Doc;

class Fixture;

class VCLiveMusic_Test final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase() { }
    void init();
    void cleanup();

    void initial();
    void presets();
    void saveLoad();
    void externalInput();
    void uiPolish();
    void uiLayoutAndToggle();
    void analysisParsing();
    void legacyWhiteBarPresetMigration();
    void stageCalibrationWiring();
    void engineSignalsReachUi();
    void playlistFromEmptyWidget();
    void conceptPresetXml();
    void playlistPlayback();
    void playlistTransport();
    void fixtureSync();
    void widgetBeforeFixtures();
    void strobeMigration();
    void headSpeedSlider();
    void liveSliders();
    void propertiesLayout();
    void lockedChannels();
    void lockedChannelsInDialog();
    void sameAndSimilarSongs();
    void doubleSongs();
    void doubleSongsOnLoad();
    void playNext();
    void showList();
    void showListDrag();
    void djBooth();
    void focusAssistant();
    void strobeSegmentsIn3D();
    void screensFollowTheWidget();
    void screensIn3D();
    void visualBar();
    void visualPages();
    void screenControlsInTheApi();
    void videoTakesTheDisplay();
    void realProject();

private:
    Fixture *addFixture(const QString &model, int type, int channels);
    VCLiveMusicPreset makePreset(quint8 id, const QString &name);

    Doc *m_doc;
};

#endif // VCLIVEMUSIC_TEST_H
