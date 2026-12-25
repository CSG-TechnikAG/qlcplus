/*
  Q Light Controller Plus
  vrlifecycle_test.h
*/

#ifndef VRLIFECYCLE_TEST_H
#define VRLIFECYCLE_TEST_H

#include <QObject>

class VrLifecycle_Test final : public QObject
{
    Q_OBJECT

private slots:
    void settingsDefaultsAndRoundTrip();
    void ipcEndpointPermissions();
    void availabilityAndDisabledDefault();
    void normalStartSyncAndStop();
    void failurePaths();
    void hangAndForcedStop();
    void editRequestRoundTrip();
    void setupProbe();
    void passthroughCapabilityMatrix();
    void passthroughLossAndMockReasons();
    void mockHostSmoke();
    void realHostFailureOrStart();
    void soakThirtyStartStopCycles();
};

#endif
