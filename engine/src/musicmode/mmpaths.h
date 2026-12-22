/*
  Q Light Controller Plus
  mmpaths.h

  Music Mode: movements of moving heads as pictures on the stage. The paths
  are drawn in a normalised area (across, depth) and laid onto the real stage
  or over the audience, so every head aims at the same picture from its own
  place (Stage Geometry / 3D view positions).

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMPATHS_H
#define MMPATHS_H

#include <QString>

namespace MusicMode
{

enum StagePath
{
    PathNone = 0,
    PathBall,           //!< all heads follow one spot that travels over the stage
    PathRing,           //!< the spots run round a circle, evenly spaced
    PathCross,          //!< the beams of both sides cross and open like scissors
    PathWave,           //!< a wave runs from head to head
    PathCurtain,        //!< a straight line of spots sweeps from back to front
    PathFlower,         //!< all spots start in the centre and open to a star
    PathButterfly,      //!< mirrored figures of eight, left and right
    PathSway,           //!< parallel beams swing from side to side
    PathCorners,        //!< the spots walk from corner to corner
    PathJump,           //!< half of the heads light a picture, the others move on in the dark
    PathCount
};
QString pathName(int path);

enum StageZone
{
    ZoneStage = 0,      //!< spots on the stage floor
    ZoneAudience        //!< beams above the heads of the audience
};

struct PathPoint
{
    PathPoint(double across = 0, double depth = 0, double light = 1) : a(across), b(depth), gate(light) { }
    double a;           //!< -1 left .. 1 right
    double b;           //!< -1 back / low .. 1 front / high
    double gate;        //!< 0 dark (the head is on its way) .. 1 lit
};

/** True if the path goes from position to position instead of moving all the time. */
bool isStepPath(int path);

/** Where head \a index of \a count (left to right) points to after \a cycles.
 *  One cycle of a step path is one step. */
PathPoint pathPoint(int path, double cycles, int index, int count);

} // namespace MusicMode

#endif // MMPATHS_H
