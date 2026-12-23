/*
  Q Light Controller Plus
  preview3dschema.cpp
*/

#include <QtMath>

#include "preview3dschema.h"

namespace preview3d
{

int Preview3DSchema::readSchemaVersion(const QXmlStreamAttributes &attributes)
{
    if (!attributes.hasAttribute("SchemaVersion"))
        return 1;
    bool ok = false;
    const int version = attributes.value("SchemaVersion").toInt(&ok);
    if (!ok || version < 1)
        return 1;
    return version;
}

QString Preview3DSchema::newerVersionWarning(int loadedVersion)
{
    return QStringLiteral("This project was saved with 3D Preview schema version %1 "
                          "but this version supports %2. Known data was loaded; "
                          "saving requires confirmation and keeps the newer version marker.")
            .arg(loadedVersion).arg(kCurrentVersion);
}

void Preview3DSchema::writeSchemaVersion(QXmlStreamWriter *writer, int version)
{
    if (writer != nullptr)
        writer->writeAttribute("SchemaVersion", QString::number(version));
}

bool Preview3DSchema::isDefaultLighting(const LightingSettings &lighting)
{
    return qFuzzyCompare(lighting.ambientLevel + 1.0, kDefaultAmbient + 1.0);
}

bool Preview3DSchema::isDefaultEnvironment(const EnvironmentDesc &environment)
{
    return environment.mode == EnvironmentMode::Cuboid &&
           environment.name.isEmpty() && environment.sourceHash.isEmpty() &&
           environment.linkedPath.isEmpty() && environment.embedded &&
           environment.collision && environment.dimensions.isNull() &&
           environment.offset.isNull() &&
           qFuzzyCompare(environment.yaw + 1.0, 1.0);
}

void Preview3DSchema::writeLighting(QXmlStreamWriter *writer,
                                    const LightingSettings &lighting)
{
    if (writer == nullptr)
        return;
    writer->writeStartElement(KXMLQLCPreview3DLighting);
    writer->writeAttribute("Ambient", QString::number(lighting.ambientLevel, 'g', 8));
    writer->writeEndElement();
}

bool Preview3DSchema::readLighting(QXmlStreamReader &reader, LightingSettings &lighting)
{
    if (reader.name() != KXMLQLCPreview3DLighting)
    {
        reader.skipCurrentElement();
        return false;
    }
    const QXmlStreamAttributes a = reader.attributes();
    if (a.hasAttribute("Ambient"))
    {
        bool ok = false;
        const double ambient = a.value("Ambient").toDouble(&ok);
        if (ok && qIsFinite(ambient))
            lighting.ambientLevel = qBound(0.0, ambient, 1.0);
    }
    reader.skipCurrentElement();
    return true;
}

void Preview3DSchema::writeEnvironment(QXmlStreamWriter *writer,
                                       const EnvironmentDesc &environment)
{
    if (writer == nullptr)
        return;
    writer->writeStartElement(KXMLQLCPreview3DEnvironment);
    writer->writeAttribute("Mode", environment.mode == EnvironmentMode::Imported
                           ? "Imported" : "Cuboid");
    if (!environment.name.isEmpty())
        writer->writeAttribute("Name", environment.name);
    if (!environment.sourceHash.isEmpty())
        writer->writeAttribute("Hash", environment.sourceHash);
    if (!environment.linkedPath.isEmpty())
        writer->writeAttribute("LinkedPath", environment.linkedPath);
    writer->writeAttribute("Source", environment.embedded ? "Embedded" : "Linked");
    writer->writeAttribute("Collision", environment.collision ? "true" : "false");
    writer->writeAttribute("Width", QString::number(environment.dimensions.x(), 'g', 8));
    writer->writeAttribute("Depth", QString::number(environment.dimensions.y(), 'g', 8));
    writer->writeAttribute("Height", QString::number(environment.dimensions.z(), 'g', 8));
    writer->writeAttribute("OffsetX", QString::number(environment.offset.x(), 'g', 8));
    writer->writeAttribute("OffsetY", QString::number(environment.offset.y(), 'g', 8));
    writer->writeAttribute("OffsetZ", QString::number(environment.offset.z(), 'g', 8));
    writer->writeAttribute("Yaw", QString::number(environment.yaw, 'g', 8));
    writer->writeEndElement();
}

bool Preview3DSchema::readEnvironment(QXmlStreamReader &reader,
                                      EnvironmentDesc &environment)
{
    if (reader.name() != KXMLQLCPreview3DEnvironment)
    {
        reader.skipCurrentElement();
        return false;
    }
    const QXmlStreamAttributes a = reader.attributes();
    EnvironmentDesc out = environment;
    const QString mode = a.value("Mode").toString();
    if (mode.compare(QStringLiteral("Imported"), Qt::CaseInsensitive) == 0)
        out.mode = EnvironmentMode::Imported;
    else
        out.mode = EnvironmentMode::Cuboid;
    out.name = a.value("Name").toString();
    out.sourceHash = a.value("Hash").toString();
    out.linkedPath = a.value("LinkedPath").toString();
    out.embedded = (a.value("Source").compare(QStringLiteral("Linked"),
                                             Qt::CaseInsensitive) != 0);
    out.collision = (a.value("Collision") != "false");

    auto readDouble = [&a](const char *name, double fallback) {
        bool ok = false;
        const double v = a.value(QLatin1String(name)).toDouble(&ok);
        return (ok && qIsFinite(v)) ? v : fallback;
    };
    out.dimensions = QVector3D(float(qMax(0.0, readDouble("Width", 0.0))),
                               float(qMax(0.0, readDouble("Depth", 0.0))),
                               float(qMax(0.0, readDouble("Height", 0.0))));
    out.offset = QVector3D(float(readDouble("OffsetX", 0.0)),
                           float(readDouble("OffsetY", 0.0)),
                           float(readDouble("OffsetZ", 0.0)));
    out.yaw = readDouble("Yaw", 0.0);
    environment = out;

    // Unknown child elements (asset payload etc.) are skipped safely.
    reader.skipCurrentElement();
    return true;
}

} // namespace preview3d
