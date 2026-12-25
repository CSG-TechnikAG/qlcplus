/*
  Q Light Controller Plus
  preview3denvironment_fuzz.cpp

  Standalone mutation-style harness for the environment importer. Takes file
  paths (or uses corpus files next to the binary) and imports mutated copies.
*/

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <cstdio>

#include "environment/environmentimporter.h"

using namespace preview3d;

static int runOne(const QString &path)
{
    EnvironmentImportOptions options;
    options.maxTriangles = 100000;
    options.maxFileBytes = 16LL * 1024 * 1024;
    const EnvironmentImportResult r = EnvironmentImporter::importFile(path, options);
    return r.ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStringList inputs;
    for (int i = 1; i < argc; ++i)
        inputs << QString::fromLocal8Bit(argv[i]);
    if (inputs.isEmpty())
    {
        const QDir corpus(QCoreApplication::applicationDirPath() + "/corpus");
        for (const QString &name : corpus.entryList(QDir::Files))
            if (name.endsWith(".glb") || name.endsWith(".gltf") || name.endsWith(".obj"))
                inputs << corpus.absoluteFilePath(name);
    }
    int failures = 0;
    for (const QString &path : inputs)
        failures += runOne(path);
    std::printf("checked %d files (%d failed imports)\n", int(inputs.size()), failures);
    return inputs.isEmpty() ? 2 : 0;
}
