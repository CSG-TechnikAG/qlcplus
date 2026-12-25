/*
  Q Light Controller Plus
  preview3dcollision_test.h
*/

#ifndef PREVIEW3DCOLLISION_TEST_H
#define PREVIEW3DCOLLISION_TEST_H

#include <QObject>

class Preview3DCollision_Test final : public QObject
{
    Q_OBJECT

private slots:
    void bvhMatchesBruteForceRandomRays();
    void instanceUpdateWithoutMeshRebuild();
    void masksAndSelfOcclusion();
    void materialsAndDoubleSided();
    void roomStageTrussFixtureBlock();
    void degenerateAndInvalidTriangles();
};

#endif
