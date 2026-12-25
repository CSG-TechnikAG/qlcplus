/*
  Q Light Controller Plus - Unit test
  musicmodevisuals_test.h

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODEVISUALS_TEST_H
#define MUSICMODEVISUALS_TEST_H

#include <QObject>

class Doc;
class Fixture;

namespace MusicMode
{
class MusicModeEngine;
}

class MusicModeVisuals_Test final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();

    void ledgerCountsLights();
    void screensNeverFlashAlone();
    void announcedFlashIsShared();
    void screensTakeABreak();
    void ledgerNeverExceedsTheLimit_data();
    void ledgerNeverExceedsTheLimit();
    void clockNeverRunsBack();
    void clockJumps();
    void settingsByName();
    void streamRoundTrip();

    void limiterKeepsTheAverage();
    void limiterStopsFlashes_data();
    void limiterStopsFlashes();
    void limiterLetsGrantedHitsThrough();
    void patternsGetWeaker();
    void cameraIsComfortable_data();
    void cameraIsComfortable();
    void qualitySteps();

    void lightsStayTheSame();
    void dropWithAnalysis();
    void dropWithoutAnalysis();
    void outputFollowsTheShow();
    void counterpoint();
    void brightnessLimits();
    void settingsWaitForThePhrase();
    void partsKeepTheirWorld();
    void catalogIsComplete();
    void choicesFollowTheCatalog();
    void songsKeepTheRules_data();
    void songsKeepTheRules();
    void looksForTheMusic_data();
    void looksForTheMusic();
    void answersToTheMixer();
    void longFilterGoesUnderWater();
    void rareMomentsStayRare_data();
    void rareMomentsStayRare();
    void logoAndCoverNeedAPlace();
    void operatorControls();
    void variationsFollowTheSlider();
    void sameStreamSamePlan();
    void referenceSongs_data();
    void referenceSongs();

private:
    Fixture *addFixture(const QString &manufacturer, const QString &model, const QString &mode, quint32 address);
    void setupRig(MusicMode::MusicModeEngine &engine);

    Doc *m_doc;
};

#endif
