/*
  Q Light Controller Plus
  smokesimulation.h

  Deterministic fixed-step haze/fog simulation shared by the UI and VR host.
*/

#ifndef SMOKESIMULATION_H
#define SMOKESIMULATION_H

#include <QHash>
#include <QList>
#include <QMap>

#include "scene/preview3dscene.h"
#include "fixturedescriptor.h"

namespace preview3d
{

struct SmokeParticle
{
    QVector3D pos;
    QVector3D vel;
    double age = 0.0;
    double life = 1.0;
    double size = 0.2;
    double alpha = 0.0;
    double seed = 0.0;
    bool haze = false;
    QColor color = QColor(205, 210, 217);
};

class SmokeSimulator
{
public:
    static constexpr double kFixedStep = 1.0 / 30.0;

    SmokeSimulator();

    void setBounds(const RoomBounds &bounds);
    void clear(quint32 fixtureId = 0);

    /** Advance the simulation by dt seconds using fixed substeps. */
    void advance(double dtSeconds);

    /** Provide the current live input for a smoke machine (as smoke 0..1). */
    void setEmission(quint32 fixtureId, bool hazer, double intensity,
                     const FixturePlacement &placement, const FixtureDescriptor &descriptor);

    /** Remove fixtures no longer present. */
    void retainFixtures(const QList<quint32> &ids);

    const QList<SmokeParticle> &particles(quint32 fixtureId) const;
    double hazeLevel() const { return m_hazeLevel; }
    double fogLevel() const { return m_fogLevel; }

    static double smokeOutputFor(const FixtureDescriptor &descriptor,
                                 const FixtureLiveState &liveState);

private:
    struct State
    {
        QList<SmokeParticle> particles;
        double accum = 0.0;
        double pendingIntensity = 0.0;
        bool pendingHazer = false;
        bool emitting = false;
        QVector3D nozzle;
        QVector3D dir;
        quint64 rngState = 1;
    };

    double randomUnit(State &state);
    double randomSigned(State &state);
    void stepOnce();
    void emitStep(State &state);

    RoomBounds m_bounds;
    QMap<quint32, State> m_states;
    QList<SmokeParticle> m_empty;
    double m_hazeLevel = 0.0;
    double m_fogLevel = 0.0;
    double m_pendingTime = 0.0;
};

} // namespace preview3d

#endif // SMOKESIMULATION_H
