/*
  Q Light Controller Plus
  vrruntime_test.h
*/

#ifndef VRRUNTIME_TEST_H
#define VRRUNTIME_TEST_H

#include <QObject>

/** Runs the real VR host against a headset that only exists in memory. */
class VrRuntime_Test : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void sceneControllersAndPanels();
    void handsPointPressAndMove();
    void passthroughByBlendMode();
    void passthroughByLayer();
    void withoutRayTracing_data();
    void withoutRayTracing();
};

#endif
