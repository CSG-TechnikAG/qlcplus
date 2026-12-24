/*
  Q Light Controller Plus
  preview3dschema.h

  Preview3D XML schema v2 extension elements: Lighting and Environment.
  Old projects load with defaults; newer schema versions load known data and
  report a warning.

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#ifndef PREVIEW3DSCHEMA_H
#define PREVIEW3DSCHEMA_H

#include <QString>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include "scene/preview3dscene.h"
#include "scene/molleton.h"

#define KXMLQLCPreview3DLighting    QStringLiteral("Lighting")
#define KXMLQLCPreview3DEnvironment QStringLiteral("Environment")
#define KXMLQLCPreview3DMolleton    QStringLiteral("Molleton")

namespace preview3d
{

class Preview3DSchema
{
public:
    static const int kCurrentVersion = 2;
    static constexpr double kDefaultAmbient = 0.15;

    static int readSchemaVersion(const QXmlStreamAttributes &attributes);
    static QString newerVersionWarning(int loadedVersion);
    static void writeSchemaVersion(QXmlStreamWriter *writer,
                                   int version = kCurrentVersion);

    static void writeLighting(QXmlStreamWriter *writer,
                              const LightingSettings &lighting);
    static bool readLighting(QXmlStreamReader &reader, LightingSettings &lighting);

    static void writeEnvironment(QXmlStreamWriter *writer,
                                 const EnvironmentDesc &environment,
                                 const QByteArray &normalizedAsset = QByteArray());
    static bool readEnvironment(QXmlStreamReader &reader,
                                EnvironmentDesc &environment,
                                QByteArray *normalizedAsset = nullptr,
                                QString *error = nullptr);

    static void writeMolleton(QXmlStreamWriter *writer, quint8 sides);
    static bool readMolleton(QXmlStreamReader &reader, quint8 &sides);

    static bool isDefaultLighting(const LightingSettings &lighting);
    static bool isDefaultEnvironment(const EnvironmentDesc &environment);
    static bool isDefaultMolleton(quint8 sides) { return (sides & kMolletonAllSides) == 0; }
};

} // namespace preview3d

#endif // PREVIEW3DSCHEMA_H
