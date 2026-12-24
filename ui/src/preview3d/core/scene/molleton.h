/*
  Q Light Controller Plus
  molleton.h

  Stage molleton surfaces detected from the truss structure. Each surface is a
  vertical curtain plane centred in the thickness of the surrounding trusses;
  the scene keeps a bitmask of the individually toggled curtains.
*/

#ifndef PREVIEW3DMOLETON_H
#define PREVIEW3DMOLETON_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector3D>

#include "scene/preview3dscene.h"

namespace preview3d
{

enum class MolletonSide : quint8
{
    Front = 0,
    Back = 1,
    Left = 2,
    Right = 3
};

constexpr int kMolletonSideCount = 4;
constexpr quint8 kMolletonAllSides = 0x0F;

QString molletonSideName(MolletonSide side);
QString molletonSidesToString(quint8 sides);
quint8 molletonSidesFromString(const QString &text);
bool molletonSideEnabled(quint8 sides, int side);
quint8 molletonSideBit(int side);

struct MolletonSurface
{
    MolletonSide side = MolletonSide::Front;
    QVector3D center;          // wall centre at mid height
    QVector3D normal;          // outward horizontal unit normal
    QVector3D tangent;         // horizontal unit vector along the width
    double width = 0.0;
    double height = 0.0;
    double topZ = 0.0;
    double bottomZ = 0.0;
    bool valid = false;
};

/** Detect the vertical stage walls from the visible truss footprint/height. */
QList<MolletonSurface> detectMolletonSurfaces(const Preview3DScene &scene);

/** Ray intersection against a detected surface rectangle. Returns the nearest side. */
bool molletonSurfaceHit(const QList<MolletonSurface> &surfaces,
                        const QVector3D &origin, const QVector3D &direction,
                        int &side, double &t);

} // namespace preview3d

#endif // PREVIEW3DMOLETON_H
