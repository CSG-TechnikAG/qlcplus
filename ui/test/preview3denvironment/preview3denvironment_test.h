/*
  Q Light Controller Plus
  preview3denvironment_test.h
*/

#ifndef PREVIEW3DENVIRONMENT_TEST_H
#define PREVIEW3DENVIRONMENT_TEST_H

#include <QObject>

class Preview3DEnvironment_Test final : public QObject
{
    Q_OBJECT

private slots:
    void glbImportNormalizesDimensionsAndAxes();
    void glbMaterialsTexturesAndLimits();
    void glbRejectsMalformedCompressedAndExternal();
    void objImportAndExternalReferenceSafety();
    void lodGenerationKeepsCollisionComplete();
    void assetStoreCacheAndPayload();
    void schemaEmbeddedEnvironmentRoundTrip();
    void collisionMeshAndWorldTransform();
    void importJobRunsAndCancels();
    void normalizationNormalsScalingAndWarnings();
    void environmentAssetDecodeAndStore();
    void linkedPersistenceAndHash();
    void corpusAndMutationFuzz();
    void hardLimitTwoMillionTriangles();
};

#endif
