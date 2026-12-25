/*
  Q Light Controller Plus - Unit test
  musicmode_test.h

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODE_TEST_H
#define MUSICMODE_TEST_H

#include <QObject>
#include <QJsonObject>

class Doc;
class Fixture;

namespace MusicMode
{
class MusicModeEngine;
class SourceRegistry;
}

class MusicMode_Test final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();

    void registryIngest();
    void registryRejectsInvalid();
    void legacyAdapter();
    void rigRoles();
    void silenceIsDark();
    void stopFadesToBlack();
    void pauseKeepsCalmLook();
    void wholeRigFollowsSections();
    void strobeSwitch();
    void sameWashesAreSplit();
    void everyRigPlaysTheSong_data();
    void everyRigPlaysTheSong();
    void focusTakesOneOrTwoHeads();
    void buildMovesSteadily();
    void headSpeedLimit_data();
    void headSpeedLimit();
    void headTest();
    void heroSpotSpeedChannel();
    void animationsUseEveryLamp();
    void animationsFollowTheSong();
    void liveControls_data();
    void liveControls();
    void patternsRepeatTheLight_data();
    void patternsRepeatTheLight();
    void patternParsing();
    void fogSwitch();
    void lockedChannelsStayFree();
    void stylesFollowTheSong_data();
    void stylesFollowTheSong();
    void dropsKeepAReserve();
    void measuredSections();
    void beamsStayOutOfTheFirstRows();
    void hooksPlayOnTheLamps();
    void bulbsAreSlow();
    void beamsThroughTheCrowd();
    void ledBarsFormOneRow();
    void pixelShowsUseEveryLed();
    void ledRowPlaysTheSong();
    void strobePanelsMirror();
    void panelPicturesUseBothLines();
    void boothHasItsOwnPlace();
    void headsSurroundTheDj_data();
    void headsSurroundTheDj();
    void djMomentsNeedTheRightSong();
    void focusCurves();
    void gobosStaySharp();
    void focusTestLightsOneHead();
    void headsTravelInTheDark();
    void sectionColours();
    void audienceBehindTheOrigin();
    void riserStrobe_data();
    void riserStrobe();
    void plannedDropHit();
    void strobeRespectsFlashCap();
    void blackoutKeepsAmbientFloor();
    void showStateJson();
    void genreFallbackIgnoresBreakdowns();
    void duplicateTrackUsesHigherPriority();
    void inflateVectors();
    void packageZipAndFolder();
    void packageBasicFallback();
    void packageRealFile();
    void showReport();
    void libraryMatching();
    void packageDrivesEngine();

private:
    Fixture *addFixture(const QString &manufacturer, const QString &model,
                        const QString &modeName, quint32 address);
    void setupRig(MusicMode::MusicModeEngine &engine);
    QJsonObject analysisMessage() const;

    Doc *m_doc;
};

#endif
