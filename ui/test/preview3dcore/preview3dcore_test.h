/*
  Q Light Controller Plus
  preview3dcore_test.h
*/

#ifndef PREVIEW3DCORE_TEST_H
#define PREVIEW3DCORE_TEST_H

#include <QObject>

class Preview3DCore_Test final : public QObject
{
    Q_OBJECT

private slots:
    void coordinateAxesAndRoundTrip();
    void coordinateQuaternionRoundTrip();
    void trussGeometryPortsAndSegments();
    void sceneSnapshotRoundTrip();
    void sceneSnapshotRejectsBadInput();
    void liveStateRoundTrip();
    void preview3dSchemaV2Extensions();
    void molletonSurfacesFromTruss();
};

#endif
