/*
  Q Light Controller Plus
  preview3dprotocol_test.h
*/

#ifndef PREVIEW3DPROTOCOL_TEST_H
#define PREVIEW3DPROTOCOL_TEST_H

#include <QObject>

class Preview3DProtocol_Test final : public QObject
{
    Q_OBJECT

private slots:
    void typeNamesAndDirection();
    void variantMapRoundTrip();
    void frameRoundTripAndStreaming();
    void frameRejectsMalformedEnvelopes();
    void cborValidationLimits();
    void messagePayloadRoundTrips();
    void payloadRejectsInvalidShapes();
    void handshakeValidation();
    void boundedQueuePolicies();
    void sharedTimeBase();
    void decoderFuzzMutations();
};

#endif
