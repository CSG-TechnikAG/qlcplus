/*
  Q Light Controller Plus
  mmpaths.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmpaths.h"

#include <cmath>
#include <QtGlobal>

namespace MusicMode
{

QString pathName(int path)
{
    static const char *names[] = { "NONE", "BALL", "RING", "CROSS", "WAVE", "CURTAIN", "FLOWER",
                                   "BUTTERFLY", "SWAY", "CORNERS", "JUMP" };
    return path >= 0 && path < PathCount ? QString::fromLatin1(names[path]) : QString();
}

bool isStepPath(int path)
{
    return path == PathCorners || path == PathJump;
}

/** The pictures of PathJump; every head has its place in each of them. */
static PathPoint picture(int step, int index, int count)
{
    const double home = count > 1 ? 2.0 * index / (count - 1) - 1.0 : 0.0;
    switch (((step % 6) + 6) % 6)
    {
    case 0: return PathPoint(0.95 * home, 0.80);                // line at the front
    case 1: return PathPoint(-0.80 * home, -0.40);              // crossed
    case 2: return PathPoint(0.95 * home, 0.80 * home);         // diagonal
    case 3: return PathPoint(0.12 * home, 0.10);                // all in the centre
    case 4: return PathPoint(0.95 * home, -0.75);               // line at the back
    default:
    {
        const double angle = 2.0 * M_PI * (index + 0.5) / qMax(1, count);
        return PathPoint(0.85 * std::cos(angle), 0.75 * std::sin(angle));   // circle
    }
    }
}

PathPoint pathPoint(int path, double cycles, int index, int count)
{
    count = qMax(1, count);
    index = qBound(0, index, count - 1);
    const double home = count > 1 ? 2.0 * index / (count - 1) - 1.0 : 0.0;
    const double share = double(index) / count;
    const double phi = 2.0 * M_PI * cycles;
    switch (path)
    {
    case PathBall:
        return PathPoint(0.85 * std::sin(phi) + 0.10 * home, 0.75 * std::sin(2.0 * phi));
    case PathRing:
        return PathPoint(0.90 * std::cos(phi + 2.0 * M_PI * share), 0.85 * std::sin(phi + 2.0 * M_PI * share));
    case PathCross:
        if (qAbs(home) < 0.05)
            return PathPoint(0.0, 0.70 * std::sin(phi));
        return PathPoint(0.95 * home * std::cos(phi), index % 2 ? 0.35 : -0.35);
    case PathWave:
        return PathPoint(0.90 * home, 0.85 * std::sin(phi - M_PI * share));
    case PathCurtain:
        return PathPoint(0.95 * home, 0.90 * std::sin(phi));
    case PathFlower:
    {
        const double r = 0.5 - 0.5 * std::cos(phi);
        const double angle = M_PI * (1.0 - (index + 0.5) / count) + (index % 2 ? M_PI : 0.0);
        return PathPoint(0.95 * r * std::cos(angle), 0.90 * r * std::sin(angle));
    }
    case PathButterfly:
    {
        const double side = home < 0 ? -1.0 : 1.0;
        return PathPoint(side * (0.50 + 0.42 * std::sin(phi)),
                         0.70 * std::sin(2.0 * phi + (index % 2 ? M_PI / 2.0 : 0.0)));
    }
    case PathSway:
        return PathPoint(0.45 * home + 0.50 * std::sin(phi), 0.45 * std::cos(phi * 0.5));
    case PathCorners:
    {
        static const double corner[4][2] = { { -0.9, -0.8 }, { 0.9, -0.8 }, { 0.9, 0.85 }, { -0.9, 0.85 } };
        const int k = ((int(std::floor(cycles)) + index) % 4 + 4) % 4;
        return PathPoint(corner[k][0], corner[k][1]);
    }
    case PathJump:
    {
        const int step = int(std::floor(cycles));
        if (count < 2)
            return picture(step, index, count);
        // the dark half already travels to the picture it will light next
        const bool lit = ((step % 2 + 2) % 2) == index % 2;
        PathPoint p = picture(lit ? step : step + 1, index, count);
        const double in = cycles - std::floor(cycles);
        p.gate = lit ? qBound(0.0, qMin(in, 1.0 - in) / 0.04, 1.0) : 0.0;
        return p;
    }
    default:
        return PathPoint();
    }
}

} // namespace MusicMode
