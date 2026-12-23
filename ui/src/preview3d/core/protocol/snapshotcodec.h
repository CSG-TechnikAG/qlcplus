/*
  Q Light Controller Plus
  snapshotcodec.h

  Versioned binary encoding for immutable scene snapshots and live DMX state.
*/

#ifndef SNAPSHOTCODEC_H
#define SNAPSHOTCODEC_H

#include <QByteArray>
#include <QString>

#include "scene/preview3dscene.h"

namespace preview3d
{

class SceneSnapshotCodec
{
public:
    static const quint32 kFormatVersion = 1;
    static const int kMaxSnapshotBytes = 64 * 1024 * 1024;
    static const int kMaxLiveStateBytes = 4 * 1024 * 1024;
    static const int kMaxItems = 100000;
    static const int kMaxStringBytes = 1024 * 1024;
    static const int kMaxChannelsPerFixture = 4096;

    static QByteArray encode(const Preview3DScene &scene);
    static bool decode(const QByteArray &data, Preview3DScene &scene,
                       QString *error = nullptr);

    static QByteArray encodeLiveState(const SceneLiveState &live);
    static bool decodeLiveState(const QByteArray &data, SceneLiveState &live,
                                QString *error = nullptr);
};

} // namespace preview3d

#endif // SNAPSHOTCODEC_H
