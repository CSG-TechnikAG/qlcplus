/*
  Q Light Controller Plus
  mmrender.h

  Music Mode: renderer (concept Sections 4.3, 9, 12.5, 19, 24.2-24.3).
  Samples the ShowPlan per emitter (fixture head / pixel segment): base
  look, rhythm layer with alternation, pixel effects, spatial fields,
  accents (with shockwave delay by distance), movement in world space,
  then applies the safety limiter (flash cap, red flash cap, beam safety,
  max blackout, grand master, venue limits) and encodes DMX values while
  following the per-fixture channel policy.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMRENDER_H
#define MMRENDER_H

#include <QHash>
#include <QList>
#include <QMap>
#include <QPair>

#include "mmdirector.h"
#include "mmrig.h"
#include "mmstate.h"

namespace MusicMode
{

typedef QMap<QPair<quint32, quint32>, uchar> DmxFrame;

/** Rendered state of one fixture (for the operator panel / tests). */
struct FixtureOutput
{
    FixtureOutput() : fixtureId(0), intensity(0), whiteBar(0), pan(-1), tilt(-1), suppressedFlashes(0) { }
    quint32 fixtureId;
    double intensity;
    QColor color;
    double whiteBar;
    double pan, tilt;   //!< DMX 0..255 (-1 = no pan/tilt)
    int suppressedFlashes;
};

class Renderer
{
public:
    Renderer();

    void reset();
    DmxFrame render(const ShowPlan &plan, const MusicalState &state, const Rig &rig);

    QList<FixtureOutput> outputs() const { return m_outputs; }
    /** Large-area flashes in the last second (safety monitor). */
    int flashesLastSecond(qint64 nowMs) const;
    int suppressedFlashes() const { return m_suppressed; }

private:
    struct EmitterOut
    {
        EmitterOut() : intensity(0) { }
        double intensity;
        LightColor color;
    };

    struct FixtureState
    {
        FixtureState() : out(0), trough(0), peak(0), armed(true), warm(0), pan(-1), tilt(-1),
                         hasTarget(false), wheel(-1), dipUntilMs(-1), gobo1(-1), gobo2(-1),
                         curve(-1), lastOutMs(0) { }
        double out;
        double trough;
        double peak;
        bool armed;
        QList<qint64> flashes;
        double warm;
        double pan, tilt;
        Vec3 target;
        bool hasTarget;
        int wheel;
        qint64 dipUntilMs;
        int gobo1, gobo2;
        int curve;
        qint64 lastOutMs;
        QVector<double> heads;
    };

    EmitterOut baseEmitter(const ShowPlan &p, const RoleCard &c, const RigFixture &rf,
                           const Emitter &e, int head, int heads, const MusicalState &s,
                           const Rig &rig) const;
    double pulseEnvelope(const ShowPlan &p, const RoleCard &c, const Emitter &e, int head,
                         const MusicalState &s, const Rig &rig) const;
    bool alternationMatch(int alt, int index, const Emitter &e, int head, const Rig &rig) const;
    double pixelValue(const ShowPlan &p, const RoleCard &c, double u, int head, quint32 key,
                      const MusicalState &s) const;
    double fieldValue(const ShowPlan &p, const RoleCard &c, const Emitter &e, const MusicalState &s,
                      const Rig &rig) const;
    LightColor slotColor(const ShowPlan &p, const RoleCard &c, const Emitter &e, double u, int head,
                         const MusicalState &s) const;
    void applyAccents(const ShowPlan &p, int role, const RigFixture &rf, const Emitter &e, double u,
                      const MusicalState &s, const Rig &rig, EmitterOut &out) const;
    double accentValue(const Accent &a, double since, const ShowPlan &p, const MusicalState &s) const;
    double spatialMask(const ShowPlan &p, int role, const Emitter &e, const Rig &rig) const;
    double emitterU(const Emitter &e, const Rig &rig, bool reverse) const;

    Vec3 moveTarget(const ShowPlan &p, const MoveCard &m, const RigFixture &rf, const MusicalState &s,
                    const Rig &rig, bool focus) const;
    Vec3 presetPoint(int preset, const RigFixture &rf, const Rig &rig, int formation) const;
    void aim(const RigFixture &rf, const Vec3 &target, const Rig &rig, FixtureState &st) const;
    Vec3 beamSafety(const ShowPlan &p, const RigFixture &rf, const Vec3 &target, const Rig &rig,
                    double &intensityScale) const;

    double beatsSince(double startBeat, qint64 startMs, const MusicalState &s) const;

    ShowPlan m_from;
    ShowPlan m_last;
    bool m_hasLast;
    double m_blendStartBeat;
    qint64 m_blendStartMs;
    double m_blendBeats;
    QList<Accent> m_accents;
    QList<double> m_kicks, m_snares, m_hats;
    double m_stutterAnchor;
    bool m_stutterOn;
    qint64 m_darkSinceMs;
    qint64 m_lastMs;
    QList<qint64> m_globalFlashes;
    int m_suppressed;
    QHash<quint32, FixtureState> m_state;
    QList<FixtureOutput> m_outputs;
};

} // namespace MusicMode

#endif // MMRENDER_H
