/*
  Q Light Controller Plus
  preview3dcontract_test.h

  One test slot per row of the fixture edge-case contract (architecture 5.4).
*/

#ifndef PREVIEW3DCONTRACT_TEST_H
#define PREVIEW3DCONTRACT_TEST_H

#include <QObject>

class Preview3DContract_Test final : public QObject
{
    Q_OBJECT

private slots:
    void contract01_intensityNoDimmer();
    void contract02_dimmerMasterPerHead();
    void contract03_16bitChannels();
    void contract04_offMissing();
    void contract05_grandMaster();
    void contract06_shutter();
    void contract07_strobeProfiles();
    void contract08_strobeTemporal();
    void contract09_colorMixing();
    void contract10_cmyAndGel();
    void contract11_colorWheels();
    void contract12_invalidColorResource();
    void contract13_beamZoom();
    void contract14_focusFrostIris();
    void contract15_gobo();
    void contract16_prism();
    void contract17_framing();
    void contract18_laser();
    void contract19_motion16bit();
    void contract20_calibration();
    void contract21_multiHead();
    void contract22_placementIdentity();
    void contract23_pixelMatrix();
    void contract24_unknownFixture();
    void contract25_invalidPhysical();
    void contract26_outsideHidden();
    void contract27_removedChanged();
    void contract28_selfShadowOrigin();
    void contract29_smokeHaze();
    void contract30_effects();
    void contract31_environmentContract();
    void contract32_performanceCap();
    void fixtureContractRowsCovered();
    void phaseContinuityAcrossSpeedChange();
    void diagnosticsAreRateLimited();
};

#endif
