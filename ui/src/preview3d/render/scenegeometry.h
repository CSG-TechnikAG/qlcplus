/*
  Q Light Controller Plus
  scenegeometry.h

  Turns a Preview3DSceneFrame into what the Vulkan renderer draws and traces:
  triangles with their materials, and the lamps. No Vulkan in here.
*/

#ifndef SCENEGEOMETRY_H
#define SCENEGEOMETRY_H

#include <QColor>
#include <QVector>
#include <QVector4D>
#include <functional>
#include <vector>

#include "scenepasses.h"
#include "environment/importedmodel.h"

struct Preview3DSceneFrame;

/** The shaders read it as 17 floats (scene_common.glsl: VERTEX_FLOATS). */
struct P3DVertex
{
    float pos[3];
    float normal[3];
    float color[4];             // a < 0.5: shines by itself, uv[0] = how bright
    float uv[2];
    float material[4];          // texture or -1, metallic, roughness, alpha (cutoff, -1 = blended)
    float envMask;              // SurfaceKind
};
static_assert(sizeof(P3DVertex) == 17 * sizeof(float), "the shaders count on 17 floats");

namespace SceneGeometry
{

enum SurfaceKind { Object = 0, Environment = 1, LightWall = 2, Molleton = 3, Stage = 4, RoomFloor = 5 };

QVector4D srgbToLinear(const QColor &c, float alpha = 1.0f);
void appendVert(std::vector<P3DVertex> &out, const QVector3D &p, const QVector3D &n,
                const QVector4D &color, const QVector2D &uv = QVector2D(),
                const QVector4D &material = QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), float kind = 0.0f);

bool environmentActive(const Preview3DSceneFrame &frame);
bool hasRoom(const Preview3DSceneFrame &frame);

/** Room, stage, trusses, cloth, booth. What has to be blended goes to blended. */
void buildStatic(const Preview3DSceneFrame &frame, const QVector<int> &materialTexture,
                 std::vector<P3DVertex> &out, std::vector<P3DVertex> &blended, int &environmentTriangles);
void buildFixtures(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out);
/** Grid and edges of the room (lines). */
void buildLines(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out);
/** Plain cones for beams that have no lamp in the scene. */
void buildCones(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out);

/** goboLayer gives the layer of a gobo picture in the shaders. */
std::vector<SceneLight> buildLights(const Preview3DSceneFrame &frame,
                                    const std::function<int(const QString &)> &goboLayer);

quint64 staticSignature(const Preview3DSceneFrame &frame);
/** shape only changes when something moves, look also with the light. */
void fixtureSignatures(const Preview3DSceneFrame &frame, quint64 &shape, quint64 &look);

} // namespace SceneGeometry

#endif // SCENEGEOMETRY_H
