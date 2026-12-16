/*
  Q Light Controller Plus - Unit test
  livemusicengine_test.h

  Licensed under the Apache License, Version 2.0
*/

#ifndef LIVEMUSICENGINE_TEST_H
#define LIVEMUSICENGINE_TEST_H

#include <QObject>

#include "livemusicengine.h"

class Doc;
class Fixture;

class LiveMusicEngine_Test final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void styleDetection();
    void channelAllowance();
    void beatAndDrop();
    void stageRoles();
    void sectionAndScene();
    void segmentedFixtures();
    void effectLibrary();
    void safetyLimits();
    void calmAndConsistency();
    void movementAndGating();
    void calibratedMovingHeadPaths();
    void segmentedBpm();
    void shutterAndLayers();
    void energyBalance();
    void structureAndTempoStability();
    void sceneStability();
    void riserAndSegmentedBpm();
    void wholeStageCoverageAndBeat();
    void effectDurationsAndSpecialEvents();
    void riserBuildSurge();
    void confidenceWeighting();
    void saturatedColorsAndRiserVariants();
    void nerveWhiteBarAccents();
    void calmBalladAndQuietParts();
    void strongBeatLeftRightVariation();
    void detailedCalmPartsAndDimmerFade();
    void nerveWhiteBarCalmFade();

private:
    Fixture *addFixture(const QString &manufacturer, const QString &model,
                        const QString &modeName, quint32 address);
    LiveMusic::Song makeSong();
    LiveMusic::Playback makePlayback();

    Doc *m_doc;
};

#endif // LIVEMUSICENGINE_TEST_H
