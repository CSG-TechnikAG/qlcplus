/*
  Q Light Controller Plus
  environmentimporter.h

  glTF 2.0/GLB and OBJ/MTL environment importer with safety limits,
  normalization (axes, dimensions, anchor), LOD generation and collision mesh.
*/

#ifndef ENVIRONMENTIMPORTER_H
#define ENVIRONMENTIMPORTER_H

#include <QByteArray>
#include <QString>
#include <QVector3D>
#include <atomic>
#include <functional>

#include "importedmodel.h"

namespace preview3d
{

struct EnvironmentImportOptions
{
    double objUnitScale = 1.0;
    int maxTriangles = 2000000;
    qint64 maxFileBytes = 512LL * 1024 * 1024;
    int maxTextureEdge = 4096;
    int maxNodes = 10000;
    int maxMaterials = 1024;
    int maxTextures = 512;
    bool generateLods = true;
    QVector3D targetDimensions;   // zero = keep source scale
    bool uniformScale = true;
};

struct EnvironmentImportError
{
    enum class Code
    {
        None = 0,
        FileNotFound,
        UnsupportedFormat,
        CompressedUnsupported,
        InvalidFile,
        TooLarge,
        ExternalReference,
        TextureLimit,
        Cancelled,
        OutOfMemory
    };
    Code code = Code::None;
    QString message;

    bool ok() const { return code == Code::None; }
};

struct EnvironmentImportResult
{
    bool ok = false;
    ImportedModel model;
    QString sourceName;
    QByteArray asset;
    QString hash;
    EnvironmentImportError error;
    QStringList warnings;
};

class EnvironmentImporter
{
public:
    using ProgressFn = std::function<void(int percent)>;

    static EnvironmentImportResult importFile(
            const QString &path, const EnvironmentImportOptions &options = {},
            const std::atomic_bool *cancelFlag = nullptr,
            const ProgressFn &progress = ProgressFn());
};

} // namespace preview3d

#endif // ENVIRONMENTIMPORTER_H
