/*
  Q Light Controller Plus
  assetstore.h

  Session cache for normalized environment assets keyed by SHA-256 hash and
  base64-zlib encoding helpers for embedded project assets.
*/

#ifndef ASSETSTORE_H
#define ASSETSTORE_H

#include <QByteArray>
#include <QString>

namespace preview3d
{

class EnvironmentAssetStore
{
public:
    static QString cacheDirectory();
    static QString ensureCacheDirectory(QString *error = nullptr);
    static QString cachePathForHash(const QString &hash);
    static QString store(const QByteArray &asset, QString *error = nullptr);
    static bool load(const QString &hash, QByteArray &asset, QString *error = nullptr);
    static bool verifyFileHash(const QString &path, const QString &hash);
    static void cleanupStaleCache(int maxAgeDays = 7);

    static QString encodeXmlPayload(const QByteArray &asset);
    static bool decodeXmlPayload(const QString &base64Zlib, QByteArray &asset,
                                 QString *error = nullptr);
};

} // namespace preview3d

#endif // ASSETSTORE_H
