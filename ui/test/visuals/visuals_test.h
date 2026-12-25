/*
  Q Light Controller Plus - Unit test
  visuals_test.h

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALS_TEST_H
#define VISUALS_TEST_H

#include <QObject>

class QOffscreenSurface;
class QOpenGLContext;

class Visuals_Test final : public QObject
{
    Q_OBJECT

private slots:
    void screensRoundTrip();
    void brokenScreensGetDefaults();
    void displaysAreFoundAgain();
    void stageFollowsThePlan();
    void stageOpensWithTheHit();
    void managerWithoutScreens();
    void managerNeedsOpenGL();
    void panelSetsUpAScreen();
    void wheelChoosesNothing();
    void optionsAreSaved();
    void widgetControlsTheVisuals();
    void widgetIsSavedAndCopied();
    void propertiesOfTheWidget();

    // these need a graphics card and are skipped without one
    void everyWorldDraws_data();
    void everyWorldDraws();
    void logoAndCover();
    void everyEffectShows();
    void everyTransitionShows();
    void everyLayoutShows();
    void worldsSpreadOverScreens();
    void picturesKeepTheirLimits_data();
    void picturesKeepTheirLimits();
    void blackIsBlack();
    void hitsNeedTheLights();
    void sizeChangesUnnoticed();
    void keystoneAndMask();
    void bigPicturesAreFast();
    void windowsKeepTheirPace();
    void doubleClickCloses();
    void previewWindow();
    void previewsHaveTheWantedSize();
    void previewPageKeepsTheResolution();
    void stalledShowGetsDark();

private:
    /** An OpenGL context, or NULL (then the test has to be skipped). */
    bool makeContext(QOpenGLContext &context, QOffscreenSurface &surface);
};

#endif
