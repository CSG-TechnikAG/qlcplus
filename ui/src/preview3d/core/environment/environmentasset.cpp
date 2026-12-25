/*
  Q Light Controller Plus
  environmentasset.cpp
*/

#include <QFile>

#include "environmentasset.h"
#include "assetstore.h"

namespace preview3d
{

int EnvironmentAsset::textureCount() const
{
    int count = 0;
    for (const ImportedMaterial &m : model.materials)
        if (!m.textureData.isEmpty())
            ++count;
    return count;
}

QSharedPointer<const EnvironmentAsset> EnvironmentAsset::fromBytes(
        const QByteArray &bytes, const QString &expectedHash, QString *error)
{
    if (bytes.isEmpty())
    {
        if (error) *error = QStringLiteral("Environment asset is empty");
        return QSharedPointer<const EnvironmentAsset>();
    }
    const QString actual = environmentHash(bytes);
    if (!expectedHash.isEmpty() && actual != expectedHash)
    {
        if (error)
            *error = QStringLiteral("Environment asset hash mismatch (expected %1, got %2)")
                    .arg(expectedHash, actual);
        return QSharedPointer<const EnvironmentAsset>();
    }
    QSharedPointer<EnvironmentAsset> asset(new EnvironmentAsset);
    QString decodeError;
    if (!ImportedModel::decode(bytes, asset->model, &decodeError))
    {
        if (error) *error = decodeError;
        return QSharedPointer<const EnvironmentAsset>();
    }
    asset->bytes = bytes;
    asset->hash = actual;
    asset->model.assetHash = actual;
    return asset;
}

QSharedPointer<const EnvironmentAsset> EnvironmentAsset::fromStore(
        const QString &hash, QString *error)
{
    QByteArray bytes;
    QString loadError;
    if (!EnvironmentAssetStore::load(hash, bytes, &loadError))
    {
        if (error) *error = loadError;
        return QSharedPointer<const EnvironmentAsset>();
    }
    return fromBytes(bytes, hash, error);
}

bool EnvironmentAsset::store(const QByteArray &bytes,
                             QSharedPointer<const EnvironmentAsset> &asset,
                             QString *error)
{
    const QString hash = environmentHash(bytes);
    QString cacheError;
    /* Verify the encoded payload before adding it to the session cache. */
    QSharedPointer<const EnvironmentAsset> loaded =
            fromBytes(bytes, hash, &cacheError);
    if (loaded.isNull())
    {
        if (error) *error = cacheError;
        return false;
    }
    cacheError.clear();
    if (EnvironmentAssetStore::store(bytes, &cacheError) != hash)
    {
        if (error) *error = cacheError.isEmpty()
                ? QStringLiteral("Cannot cache environment asset") : cacheError;
        return false;
    }
    asset = loaded;
    return true;
}

QString EnvironmentAsset::fileHash(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return environmentHash(file.readAll());
}

} // namespace preview3d
