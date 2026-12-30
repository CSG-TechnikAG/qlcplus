/*
  Q Light Controller Plus
  preview3dsceneframe.h

  Backend-neutral snapshot of the 3D Preview scene. The software renderer can
  continue using its live QObject models; GPU backends consume this immutable
  frame description. The snapshot now carries static geometry, fixtures,
  beams, smoke and shadow/haze options.

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#ifndef PREVIEW3DSCENEFRAME_H
#define PREVIEW3DSCENEFRAME_H

#include <QColor>
#include <QImage>
#include <QRectF>
#include <QList>
#include <QSize>
#include <QVector3D>
#include <cmath>
#include <QQuaternion>

#include <QSharedPointer>

#include "fixturescene.h"
#include "environment/environmentasset.h"
#include "scene/molleton.h"

class TrussScene;

/** One renderable truss segment, already transformed to world space. */
struct Preview3DTrussSegmentSnapshot
{
    QVector3D a;
    QVector3D b;
    double radius = 0.02;
    QColor color = QColor(180, 180, 180);
    bool chord = false;
};

/** Snapshot of everything a render backend needs for one frame. */
/** One volumetric smoke puff, already sorted by the backend. */
struct Preview3DSmokeSnapshot
{
    QVector3D pos;
    double size = 0.2;
    QColor color = QColor(206, 211, 221);
    double alpha = 0.0;
    bool haze = false;
};

/** A coupler/collar where two truss ports meet. When width/height are set the
 *  coupler is rendered as a rectangular sleeve around the truss cross-section
 *  (rotation maps local X to direction); otherwise as a round collar. */
struct Preview3DTrussConnectorSnapshot
{
    QVector3D pos;
    QVector3D direction = QVector3D(1, 0, 0);
    QQuaternion rotation;
    double radius = 0.05;
    double length = 0.09;
    double width = 0.0;
    double height = 0.0;
    QColor color = QColor(110, 120, 132);
};

/** A plain solid body, e.g. a part of the DJ booth. */
struct Preview3DPropSnapshot
{
    QVector3D pos;                      // middle
    QQuaternion rotation = QQuaternion();
    QVector3D size;                     // box: x, y, z. Cylinder: diameter, length, -
    QColor color = QColor(60, 64, 72);
    bool cylinder = false;              // axis = rotated local +Y
};

/** A display that shows the picture of the visuals (Preview3DSceneFrame::screenPicture). */
struct Preview3DScreenSnapshot
{
    QVector3D corners[4];               // as the audience sees it: top left, top right, bottom right, bottom left
    QRectF part = QRectF(0, 0, 1, 1);   // of the picture: the shape of the display need not be the one of the picture
};

/** The segments of a strobe panel, the first row on top, and its white bar. */
inline QList<Preview3DPropSnapshot> strobeSegments(const FixtureInstance &fi, const QQuaternion &rot)
{
    QList<Preview3DPropSnapshot> out;
    if (fi.model != FixtureModel::Strobe || fi.ledCols * fi.ledRows <= 1)
        return out;
    auto add = [&](double x, double z, double w, double h, const QColor &color, double level)
    {
        // also a dark segment can be seen, and little light looks brighter than its value
        const double k = std::sqrt(qBound(0.0, level, 1.0));
        Preview3DPropSnapshot prop;
        prop.pos = fi.pos + rot.rotatedVector(QVector3D(x, fi.size.y() * 0.5 + 0.006, z));
        prop.rotation = rot;
        prop.size = QVector3D(w, 0.012, h);
        prop.color = QColor(int(26 + (color.red() - 26) * k), int(27 + (color.green() - 27) * k), int(31 + (color.blue() - 31) * k));
        out << prop;
    };
    const double gap = fi.hasWhiteBar ? fi.size.z() * 0.14 : 0.0;
    const double dx = fi.size.x() * 0.94 / fi.ledCols, dz = (fi.size.z() * 0.92 - gap) / fi.ledRows;
    for (int row = 0; row < fi.ledRows; ++row)
    {
        for (int col = 0; col < fi.ledCols; ++col)
        {
            const int i = row * fi.ledCols + col;
            const bool lit = fi.live && i < fi.liveHeads.size() && i < fi.liveHeadIntensity.size();
            const double z = (fi.ledRows * 0.5 - row - 0.5) * dz + (row < (fi.ledRows + 1) / 2 ? 0.5 : -0.5) * gap;
            add((col + 0.5 - fi.ledCols * 0.5) * dx, z, dx * 0.88, dz * 0.88, lit ? fi.liveHeads.at(i) : QColor(26, 27, 31),
                lit ? fi.liveHeadIntensity.at(i) : 0.0);
        }
    }
    if (fi.hasWhiteBar)
        add(0.0, 0.0, fi.size.x() * 0.93, gap * 0.6, fi.whiteBarColor, fi.live ? fi.whiteBarIntensity : 0.0);
    return out;
}

/** The light of one segment of a strobe panel, or of its white bar. */
struct StrobePanelBeam
{
    QVector3D origin;
    double beamDeg = 22.0;
    double halfWidth = 0.05;
    double halfHeight = 0.05;
    QColor color;
    int alpha = 0;
};

/** Narrow beams of the lit segments and the wide one of the white bar, as the
 *  light solver gives them to VR. Empty for a strobe without segments. */
inline QList<StrobePanelBeam> strobePanelBeams(const FixtureInstance &fi, const QQuaternion &rot, const QColor &gel)
{
    QList<StrobePanelBeam> out;
    const QList<Preview3DPropSnapshot> segments = strobeSegments(fi, rot);
    const int cells = fi.ledCols * fi.ledRows;
    for (int i = 0; i < segments.size(); ++i)
    {
        const bool bar = i >= cells;
        double level = fi.live ? 0.0 : (bar ? 0.0 : 1.0);
        QColor color = gel;
        if (fi.live && bar)
        {
            level = fi.whiteBarIntensity;
            color = fi.whiteBarColor;
        }
        else if (fi.live && i < fi.liveHeads.size() && i < fi.liveHeadIntensity.size())
        {
            level = fi.liveHeadIntensity.at(i);
            color = fi.liveHeads.at(i);
        }
        StrobePanelBeam beam;
        beam.alpha = qBound(0, int(55.0 * level), 70);
        if (beam.alpha <= 0)
            continue;
        beam.origin = segments.at(i).pos + rot.rotatedVector(QVector3D(0.0, 0.007, 0.0));
        beam.beamDeg = bar ? qBound(24.0, fi.beamDeg, 90.0)
                           : qBound(6.0, fi.hasWhiteBar ? qMin(fi.beamDeg, 22.0) : fi.beamDeg, 45.0);
        beam.halfWidth = segments.at(i).size.x() * 0.5;
        beam.halfHeight = segments.at(i).size.z() * 0.5;
        beam.color = color;
        out << beam;
    }
    return out;
}

struct Preview3DBeamSnapshot
{
    QVector3D origin;
    QQuaternion rotation = QQuaternion();
    double beamDeg = 25.0;
    double length = 4.0;
    QColor color = QColor(255, 255, 255);
    QList<QColor> colors;               // colour-wheel sectors / slots
    double colorWheelPhase = 0.0;       // turns, animates wheel rotation
    QString gobo;                       // gobo image projected at the beam end
    double goboRotation = 0.0;          // radians
    int alpha = 60;
    bool rectangular = false;
    double halfWidth = 0.15;
    double halfHeight = 0.15;
    double spread = 0.3;
};

/** One toggleable stage molleton wall detected from the truss structure. */
struct Preview3DMolletonSurfaceSnapshot
{
    preview3d::MolletonSide side = preview3d::MolletonSide::Front;
    QVector3D center;                   // wall centre at mid height
    QVector3D normal;                   // outward horizontal normal
    QVector3D tangent;                  // horizontal along the width
    double width = 0.0;
    double height = 0.0;
    double topZ = 0.0;
    double bottomZ = 0.0;
    bool enabled = false;
};

struct Preview3DSceneFrame
{
    QSize viewport;
    double devicePixelRatio = 1.0;

    // Camera basis and projection
    QVector3D eye;
    QVector3D right;
    QVector3D up;
    QVector3D forward;
    QVector3D target;
    QVector3D lightDirection = QVector3D(-0.35, -0.45, 0.82);
    double yaw = 0.0;
    double pitch = 0.0;
    double distance = 10.0;
    double fovY = 0.733;
    bool asymmetricFov = false;
    double fovLeft = -0.5;
    double fovRight = 0.5;
    double fovUp = 0.5;
    double fovDown = -0.5;
    double nearPlane = 0.05;

    // Room and stage (metres)
    double roomX0 = 0.0;
    double roomX1 = 0.0;
    double roomY0 = 0.0;
    double roomY1 = 0.0;
    double zFloor = 0.0;
    double zTop = 0.0;
    double stageX = 0.0;
    double stageY = 0.0;

    bool showGrid = true;
    bool beamPreview = false;
    bool showBeams = true;         // virtual beam cones; smoke/haze always scatters lights
    bool live = false;
    bool fixtureInteractive = false;
    bool shadows = true;
    bool haze = true;
    bool adaptiveQuality = false;
    double resolutionScale = 1.0;
    int msaaSamples = 0;
    int lightQuality = 2;          // 0 = low ... 3 = ultra: rays, fog samples (Vulkan)
    double ambient = 0.15;
    double environmentOpacity = 1.0;   // passthrough fades environment surfaces only
    double vignette = 0.0;             // comfort vignette applied in the tone map pass
    bool transparentBackground = false;
    double hazeDensity = 0.018;
    preview3d::EnvironmentDesc environment;
    QSharedPointer<const preview3d::EnvironmentAsset> environmentAsset;
    int environmentLod = 0;      // 0 = full, 1 = LOD1, 2 = LOD2
    double smokeHaze = 0.0;
    double smokeFog = 0.0;
    QColor hazeColor = QColor(11, 17, 24);
    quint32 selectedFixture = 0;

    QList<FixtureInstance> fixtures;
    QList<Preview3DTrussSegmentSnapshot> trussSegments;
    QList<Preview3DBeamSnapshot> beams;
    QList<Preview3DSmokeSnapshot> smoke;
    QList<Preview3DTrussConnectorSnapshot> trussConnectors;
    QList<Preview3DPropSnapshot> props;
    QList<Preview3DScreenSnapshot> screens;
    QImage screenPicture;               // Format_RGB32, null = the displays are dark
    QList<Preview3DMolletonSurfaceSnapshot> molletonSurfaces;
};

#endif // PREVIEW3DSCENEFRAME_H
