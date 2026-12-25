/*
  Q Light Controller Plus
  environmentasset.h

  Validated normalized environment asset: decoded model, encoded bytes, hash
  and summary statistics shared by the desktop UI and the VR host.
*/

#ifndef ENVIRONMENTASSET_H
#define ENVIRONMENTASSET_H

#include <QByteArray>
#include <QSharedPointer>
#include <QString>
#include <QStringList>

#include "importedmodel.h"

namespace preview3d
{

class EnvironmentAsset
{
public:
    ImportedModel model;
    QByteArray bytes;
    QString hash;

    bool isValid() const { return !bytes.isEmpty() && model.isValid(); }
    int triangleCount() const { return model.triangleCount(); }
    int materialCount() const { return model.materials.size(); }
    int partCount() const { return model.parts.size(); }
    int textureCount() const;
    QStringList warnings() const { return model.warnings; }

    static QSharedPointer<const EnvironmentAsset> fromBytes(
            const QByteArray &bytes, const QString &expectedHash,
            QString *error = nullptr);
    static QSharedPointer<const EnvironmentAsset> fromStore(
            const QString &hash, QString *error = nullptr);
    static bool store(const QByteArray &bytes, QSharedPointer<const EnvironmentAsset> &asset,
                      QString *error = nullptr);
    static QString fileHash(const QString &path);
};

} // namespace preview3d

#endif // ENVIRONMENTASSET_H
