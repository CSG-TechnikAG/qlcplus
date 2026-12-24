/*
  Q Light Controller Plus
  collisionbuilders.h

  Builders for the built-in collision geometry and imported/environment
  material filtering helpers.
*/

#ifndef COLLISIONBUILDERS_H
#define COLLISIONBUILDERS_H

#include <QList>
#include <QString>

#include "collisionmesh.h"
#include "environment/importedmodel.h"
#include "lighting/fixturedescriptor.h"
#include "scene/preview3dscene.h"

namespace preview3d
{

CollisionMesh makeBoxMesh(const QString &name, const QVector3D &min,
                          const QVector3D &max,
                          CollisionMaterial material = CollisionMaterial::Opaque);

CollisionMesh makeRoomMesh(const RoomBounds &bounds);
CollisionMesh makeStageMesh(const RoomBounds &bounds);
CollisionMesh makeTrussMesh(const TrussPiece &truss);
CollisionMesh makeFixtureBodyMesh(const FixtureDescriptor &descriptor);

QString trussPrototypeKey(const TrussPiece &truss);
QString fixturePrototypeKey(const FixtureDescriptor &descriptor);

/**
 * Build a collision mesh from render triangles, excluding alpha-blended
 * geometry by default and dropping degenerate/NaN triangles.
 */
CollisionMesh collisionMeshFromTriangles(const QString &name,
                                         const QList<CollisionTriangle> &source,
                                         bool includeBlended = false);

} // namespace preview3d

#endif // COLLISIONBUILDERS_H
