/*
  Q Light Controller Plus
  assetstore.cpp
*/

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include "assetstore.h"
#include "importedmodel.h"

namespace preview3d
{

QString EnvironmentAssetStore::cacheDirectory()
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QString base = runtime.isEmpty() ? QDir::tempPath() : runtime;
    const QString userPart = runtime.isEmpty()
            ? QStringLiteral("qlcplus-preview3d-%1")
                  .arg(QString::number(qHash(qEnvironmentVariable("USER")), 16))
            : QStringLiteral("qlcplus-preview3d");
    return base + QDir::separator() + userPart;
}

QString EnvironmentAssetStore::ensureCacheDirectory(QString *error)
{
    const QString dirPath = cacheDirectory();
    QDir dir(dirPath);
    if (!dir.exists() && !QDir().mkpath(dirPath))
    {
        if (error) *error = QStringLiteral("Cannot create asset cache directory %1").arg(dirPath);
        return QString();
    }
    QFile::setPermissions(dirPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return dirPath;
}

QString EnvironmentAssetStore::cachePathForHash(const QString &hash)
{
    if (!hash.startsWith(QStringLiteral("sha256:")))
        return QString();
    const QString hex = hash.mid(7);
    if (hex.size() < 16)
        return QString();
    for (QChar c : hex)
    {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return QString();
    }
    const QString dir = ensureCacheDirectory();
    if (dir.isEmpty())
        return QString();
    return dir + QDir::separator() + hex + QStringLiteral(".p3dm");
}

QString EnvironmentAssetStore::store(const QByteArray &asset, QString *error)
{
    if (asset.isEmpty())
    {
        if (error) *error = QStringLiteral("Cannot cache an empty environment asset");
        return QString();
    }
    const QString hash = environmentHash(asset);
    const QString path = cachePathForHash(hash);
    if (path.isEmpty())
    {
        if (error) *error = QStringLiteral("Invalid asset cache path");
        return QString();
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        if (error) *error = QStringLiteral("Cannot write environment cache file %1").arg(path);
        return QString();
    }
    if (file.write(asset) != asset.size())
    {
        if (error) *error = QStringLiteral("Failed writing environment cache file");
        file.close();
        return QString();
    }
    file.close();
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    return hash;
}

bool EnvironmentAssetStore::load(const QString &hash, QByteArray &asset, QString *error)
{
    const QString path = cachePathForHash(hash);
    if (path.isEmpty())
    {
        if (error) *error = QStringLiteral("Invalid environment asset hash");
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error) *error = QStringLiteral("Environment asset is not in the cache");
        return false;
    }
    const QByteArray data = file.readAll();
    file.close();
    if (environmentHash(data) != hash)
    {
        if (error) *error = QStringLiteral("Environment asset hash mismatch");
        return false;
    }
    asset = data;
    return true;
}

bool EnvironmentAssetStore::verifyFileHash(const QString &path, const QString &hash)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = file.readAll();
    return environmentHash(data) == hash;
}

void EnvironmentAssetStore::cleanupStaleCache(int maxAgeDays)
{
    const QString dirPath = ensureCacheDirectory();
    if (dirPath.isEmpty())
        return;
    QDir dir(dirPath);
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-qMax(1, maxAgeDays));
    const QFileInfoList files = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &info : files)
    {
        if (info.suffix() == QStringLiteral("p3dm") &&
            info.lastModified() < cutoff)
            QFile::remove(info.absoluteFilePath());
    }
}

QString EnvironmentAssetStore::encodeXmlPayload(const QByteArray &asset)
{
    const QByteArray compressed = compressEnvironmentAsset(asset);
    return QString::fromLatin1(compressed.toBase64());
}

bool EnvironmentAssetStore::decodeXmlPayload(const QString &base64Zlib, QByteArray &asset,
                                             QString *error)
{
    const QByteArray encoded = base64Zlib.toLatin1();
    if (encoded.isEmpty())
    {
        if (error) *error = QStringLiteral("Empty environment asset payload");
        return false;
    }
    const QByteArray compressed = QByteArray::fromBase64(encoded);
    if (compressed.isEmpty())
    {
        if (error) *error = QStringLiteral("Invalid base64 environment asset payload");
        return false;
    }
    if (!decompressEnvironmentAsset(compressed, asset))
    {
        if (error) *error = QStringLiteral("Invalid compressed environment asset payload");
        return false;
    }
    return true;
}

} // namespace preview3d
