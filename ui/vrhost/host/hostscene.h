/*
  Q Light Controller Plus
  hostscene.h

  Host-side scene store: decodes immutable snapshots/live state, resolves
  environment assets from the session cache, builds core collision geometry and
  converts the scene to the shared render frame for each eye.
*/

#ifndef HOSTSCENE_H
#define HOSTSCENE_H

#include <QHash>
#include <QSharedPointer>
#include <QString>
#include <QStringList>

#include "environment/environmentasset.h"
#include "lighting/fixturelightsolver.h"
#include "lighting/smokesimulation.h"
#include "collision/collisionworld.h"
#include "scene/preview3dscene.h"
#include "preview3dsceneframe.h"
#include "vrsettings.h"

namespace preview3d
{
namespace vr
{

struct HostSceneStats
{
    int fixtures = 0;
    int trusses = 0;
    int beams = 0;
    int smokeParticles = 0;
    int triangles = 0;
    QStringList warnings;
};

class HostSceneTranslator
{
public:
    HostSceneTranslator();

    bool updateSnapshot(const QByteArray &sceneBytes, QString *error = nullptr);
    bool updateLiveState(const QByteArray &liveBytes, QString *error = nullptr);
    void clear();

    const Preview3DScene &scene() const { return m_scene; }
    const QSharedPointer<const EnvironmentAsset> &environmentAsset() const { return m_environmentAsset; }
    const QStringList &warnings() const { return m_warnings; }
    const HostSceneStats &stats() const { return m_stats; }
    bool raycastEnvironment(const QVector3D &origin, const QVector3D &direction,
                            QVector3D &worldHit) const;
    bool raycastScene(const QVector3D &origin, const QVector3D &direction,
                      CollisionHit &hit, double maxDistance) const;
    bool raycastMolleton(const QVector3D &origin, const QVector3D &direction,
                         int &side, double &t) const;

    Preview3DSceneFrame buildFrame(const QVector3D &eye, const QVector3D &target,
                                   const QVector3D &up, double fovY,
                                   const QSize &viewport, double devicePixelRatio,
                                   const VrSettings &settings, double timeSeconds,
                                   const QVector3D &eyeOffset = QVector3D());

    /** Update only the camera-dependent fields of an already built frame.
     *  Used to render the second VR eye without rebuilding the whole scene. */
    void setFrameView(Preview3DSceneFrame &frame, const QVector3D &eye,
                      const QVector3D &target, const QVector3D &up, double fovY,
                      const QSize &viewport, double devicePixelRatio,
                      double resolutionScale) const;

    double lastLiveTimeSeconds() const { return m_lastLiveTime; }
    LiveSource liveSource() const { return m_live.source; }

private:
    void rebuildCollisionWorld();
    double beamLength(const QVector3D &origin, const QVector3D &direction,
                      quint32 fixtureId) const;
    void updateSmokeForFrame(double timeSeconds);

    Preview3DScene m_scene;
    QHash<quint32, FixtureDescriptor> m_descriptors;
    QSharedPointer<const EnvironmentAsset> m_environmentAsset;
    SceneLiveState m_live;
    double m_lastLiveTime = 0.0;
    FixtureLightSolver m_solver;
    SmokeSimulator m_smoke;
    double m_smokeTime = 0.0;
    QHash<quint32, double> m_smokeLastTime;
    CollisionWorld m_collision;
    QList<Preview3DMolletonSurfaceSnapshot> m_molletonSurfaces;
    bool m_collisionValid = false;
    QStringList m_warnings;
    HostSceneStats m_stats;
};

} // namespace vr
} // namespace preview3d

#endif // HOSTSCENE_H
