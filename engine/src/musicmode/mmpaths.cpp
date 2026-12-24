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
                                   "BUTTERFLY", "SWAY", "CORNERS", "JUMP", "FAN", "SEARCH", "SPIRAL", "POSES", "TWIST",
                                   "PENDULUM", "LIFT", "SCISSOR", "CIRCLES", "DRIFT" };
    return path >= 0 && path < PathCount ? QString::fromLatin1(names[path]) : QString();
}

QString zoneName(int zone)
{
    static const char *names[] = { "STAGE", "AUDIENCE", "SKY", "ROOM", "SIDES", "SPLIT", "CROWD", "DJ", "CROWN" };
    return zone >= 0 && zone < ZoneCount ? QString::fromLatin1(names[zone]) : QString();
}

bool isStepPath(int path)
{
    return path == PathCorners || path == PathJump || path == PathPoses;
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
    case PathFan:
    {
        const double open = 0.18 + 0.80 * (0.5 - 0.5 * std::cos(phi));
        return PathPoint(home * open, 0.45 - 0.75 * qAbs(home) * open + (0.45 - 0.2 * qAbs(home)) * std::sin(phi));
    }
    case PathSearch:
    {
        static const double speeds[5][2] = { { 1.0, 1.5 }, { 1.5, 1.0 }, { 0.75, 1.25 }, { 1.25, 0.75 }, { 1.0, 0.5 } };
        const double *v = speeds[index % 5];
        return PathPoint(0.90 * std::sin(phi * v[0] + 2.4 * index), 0.80 * std::sin(phi * v[1] + 1.1 * index + 0.7));
    }
    case PathSpiral:
    {
        const double r = 0.30 + 0.60 * (0.5 + 0.5 * std::cos(phi / 4.0));
        return PathPoint(r * std::cos(phi + 2.0 * M_PI * share), r * std::sin(phi + 2.0 * M_PI * share));
    }
    case PathPoses:
        return picture(int(std::floor(cycles)), index, count);
    case PathTwist:
    {
        // heads near the middle take part as well
        const double reach = home < 0 ? qMin(home, -0.35) : qMax(home, 0.35);
        return PathPoint(0.95 * reach * std::cos(phi), 0.90 * reach * std::sin(phi));
    }
    case PathPendulum:
        return PathPoint(0.55 * home + (index % 2 ? -0.42 : 0.42) * std::sin(phi), 0.30 - 0.35 * std::cos(2.0 * phi));
    case PathLift:
    {
        const double at = cycles - std::floor(cycles);
        const double up = qBound(0.0, (at - 0.45 * share) / 0.30, 1.0), down = qBound(0.0, (at - 0.82) / 0.18, 1.0);
        const double h = up * up * (3.0 - 2.0 * up) * (1.0 - down * down * (3.0 - 2.0 * down));
        return PathPoint(0.90 * home, -0.85 + 1.70 * h);
    }
    case PathScissor:
        return PathPoint(0.90 * home, (index % 2 ? -0.80 : 0.80) * std::sin(phi));
    case PathCircles:
        return PathPoint(0.75 * home + 0.22 * std::cos(phi + (home < 0 ? M_PI : 0.0)), 0.55 * std::sin(phi));
    case PathDrift:
        return PathPoint(0.85 * home + 0.12 * std::sin(phi), 0.35 * std::sin(phi + M_PI * share) + (index % 2 ? 0.25 : -0.15));
    default:
        return PathPoint();
    }
}

} // namespace MusicMode
