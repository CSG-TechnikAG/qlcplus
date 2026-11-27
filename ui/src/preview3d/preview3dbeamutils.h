/*
  Q Light Controller Plus
  preview3dbeamutils.h

  Shared helpers for the software and OpenGL 3D Preview beam rendering:
  colour-wheel sectors, gobo projection images and prism fan directions.

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#ifndef PREVIEW3DBEAMUTILS_H
#define PREVIEW3DBEAMUTILS_H

#include <QColor>
#include <QImage>
#include <QList>
#include <QQuaternion>
#include <QString>
#include <QVector3D>

namespace Preview3DBeamUtils
{

/**
 * Load and cache a gobo image. SVG gobos are rasterised with the same
 * convention as the fixture monitor: a white disc is the light aperture and
 * the black artwork blocks the beam.
 */
QImage goboImage(const QString &path);

/** Light transmission (0..1) at a normalised beam position. */
double goboTransmission(const QImage &image, double x, double y,
                        double rotationRadians = 0.0);

/** Pick the colour for an angular beam sector. */
QColor sectorColor(const QList<QColor> &colors, const QColor &fallback,
                   int sector, int sectors, double wheelPhase = 0.0);

/**
 * Rotate a head orientation into the individual beams of a prism fan.
 * With one face the original orientation is returned unchanged.
 */
QList<QQuaternion> prismRotations(const QQuaternion &head, int faces,
                                  double phaseRadians, double spreadDegrees);

} // namespace Preview3DBeamUtils

#endif // PREVIEW3DBEAMUTILS_H
