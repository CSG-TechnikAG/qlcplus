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
#include <QSharedPointer>

#include "mmdirector.h"
#include "mmflash.h"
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
    /** Share the list of flashes with the screens (every renderer starts with its own). */
    void setLedger(const QSharedPointer<FlashLedger> &ledger) { m_ledger = ledger; }
    DmxFrame render(const ShowPlan &directed, const MusicalState &state, const Rig &rig);

    QList<FixtureOutput> outputs() const { return m_outputs; }
    /** Large-area flashes in the last second (safety monitor). */
    int flashesLastSecond(qint64 nowMs) const { return m_ledger->lastSecond(nowMs); }
    int suppressedFlashes() const { return m_suppressed; }
    /** A target on the stage whose beam would go on at eye height into the crowd is moved to the floor. */
    Vec3 clearOfCrowd(const RigFixture &rf, const Vec3 &target, const Rig &rig) const;
    /** Direction of the beam at these DMX values (length 1, concept coordinates). */
    static Vec3 beamDirection(const RigFixture &rf, double pan, double tilt, const Rig &rig);
    /** 1 = the beam stays clear of the face of the DJ, 0 = it hits it. */
    static double clearOfFace(const RigFixture &rf, const Vec3 &direction, const Rig &rig);
    /** Throw distance of the head in the focus test, -1 = no test. */
    double focusTestDistance() const { return m_focusTestDistance; }
    /** 0 while the moving heads travel dark to their next animation, 1 = lit. */
    double headLight() const { return m_hopLight; }

private:
    struct EmitterOut
    {
        EmitterOut() : intensity(0), picture(1) { }
        double intensity;
        double picture;         //!< level of the picture on LED rows, not in the intensity yet
        LightColor color;
    };

    struct FixtureState
    {
        FixtureState() : out(0), trough(0), peak(0), armed(true), warm(0), pan(-1), tilt(-1),
                         hasTarget(false), whiteOn(false), whiteHeld(false), wheel(-1), dipUntilMs(-1), gobo1(-1), gobo2(-1),
                         curve(-1), lastOutMs(0), wheelMs(-1), focusOn(false), focusMix(0),
                         aimPan(-1), aimTilt(-1), panVel(0), tiltVel(0) { }
        double out;
        double trough;
        double peak;
        bool armed;
        QList<qint64> flashes;
        double warm;
        double pan, tilt;
        Vec3 target;
        bool hasTarget;
        bool whiteOn, whiteHeld;        //!< flash state of the white bar
        QList<qint64> whiteFlashes;
        int wheel;
        qint64 dipUntilMs;
        int gobo1, gobo2;
        int curve;
        qint64 lastOutMs;
        qint64 wheelMs;                 //!< last visible colour wheel change
        bool focusOn;                   //!< takes over the performer
        double focusMix;                //!< 0 = own role, 1 = FOCUS
        double aimPan, aimTilt;         //!< where the head should be (pan / tilt: where it is)
        double panVel, tiltVel;         //!< degrees per second
        Vec3 aimed;
        QVector<double> heads;
        double focus = -1.0;            //!< value of the focus channel now
        bool away = false;              //!< on the way to the performer or back
        double awayLight = 1.0;
        double aimSpeed = 0.0;          //!< degrees per second of the picture itself
        QVector<double> bulbs;          //!< level of every bulb, they follow slowly
        QVector<EmitterOut> row;        //!< pictures of the LED rows, slowed down a little
    };

    EmitterOut baseEmitter(const ShowPlan &p, const RoleCard &c, const RigFixture &rf,
                           const Emitter &e, int head, int heads, const MusicalState &s,
                           const Rig &rig) const;
    double pulseEnvelope(const ShowPlan &p, const RoleCard &c, const Emitter &e, int head,
                         const MusicalState &s, const Rig &rig) const;
    /** The effect of the LED rows on one LED. */
    void applyPixelShow(const ShowPlan &p, const RoleCard &c, const Emitter &e, EmitterOut &out) const;
    /** 0..1: does the hook light this lamp now? */
    double hookLevel(const ShowPlan &p, const MusicalState &s, int lamp, int count) const;
    /** Gobo wheels, prism and a focus that keeps the picture sharp. */
    void renderGobos(const ShowPlan &plan, const MusicalState &s, const RigFixture &rf, const Rig &rig, double light,
                     double dt, FixtureState &st, DmxFrame &frame);
    void renderBulbs(const ShowPlan &p, const MusicalState &s, const RigFixture &rf, const Rig &rig, double dt, DmxFrame &frame);
    bool alternationMatch(int alt, int index, const Emitter &e, int head, const Rig &rig) const;
    double pixelValue(const ShowPlan &p, const RoleCard &c, double u, int count, int head, quint32 key,
                      const MusicalState &s) const;
    double fieldValue(const ShowPlan &p, const RoleCard &c, const Emitter &e, const MusicalState &s,
                      const Rig &rig) const;
    LightColor slotColor(const ShowPlan &p, const RoleCard &c, const Emitter &e, double u, int head,
                         const MusicalState &s) const;
    void applyAccents(const ShowPlan &p, int role, const RigFixture &rf, const Emitter &e, double u,
                      const MusicalState &s, const Rig &rig, EmitterOut &out) const;
    double accentValue(const Accent &a, double since, const ShowPlan &p, const MusicalState &s) const;
    double spatialMask(const ShowPlan &p, int role, const Emitter &e, const Rig &rig) const;
    double effectU(const Emitter &e, bool reverse) const { return reverse ? 1.0 - e.u : e.u; }
    double emitterU(const Emitter &e, const Rig &rig, bool reverse) const;

    Vec3 moveTarget(const ShowPlan &p, const MoveCard &m, const RigFixture &rf, const MusicalState &s,
                    const Rig &rig, bool focus) const;
    Vec3 presetPoint(int preset, const RigFixture &rf, const Rig &rig, int formation) const;
    /** Pan / tilt for a target, never faster than the head can follow in \a dt seconds. */
    void aim(const RigFixture &rf, const Vec3 &target, const Rig &rig, double speed, double dt, FixtureState &st) const;
    /** Pan / tilt DMX values for a target, nearest to the previous ones (-1: none). */
    void solve(const RigFixture &rf, const Vec3 &target, const Rig &rig, double prevPan, double prevTilt,
               double &pan, double &tilt) const;
    /** Turn the head towards pan / tilt with limited speed and acceleration. */
    static void follow(const RigFixture &rf, double pan, double tilt, double speed, double dt, FixtureState &st);
    /** Slow a movement down until every head can follow it (8.5). */
    void fitMovement(ShowPlan &plan, const MusicalState &s, const Rig &rig);
    Vec3 shapeTarget(const ShowPlan &p, const MoveCard &m, const RigFixture &rf, const Rig &rig,
                     double cycles, double steps) const;
    void testHeads(const ShowPlan &plan, const MusicalState &s, const RigFixture &rf, const Rig &rig,
                   double dt, FixtureState &st, double &light);

    Vec3 beamSafety(const ShowPlan &p, const RigFixture &rf, const Vec3 &target, const Rig &rig,
                    double &intensityScale) const;

    double beatsSince(double startBeat, qint64 startMs, const MusicalState &s) const;
    /** Movement cycles done at the current beat. */
    static double moveCycles(const MoveCard &m, const MusicalState &s, double beat);

    ShowPlan m_from;
    ShowPlan m_last;
    bool m_hasLast;
    qint64 m_blendStartMs;
    double m_blendSec;
    bool m_fromFrozen;                              //!< fade from the last picture, not from a running look
    QHash<quint32, QVector<EmitterOut> > m_lastHeads, m_fromHeads;
    QHash<quint32, Vec3> m_fromTargets;
    QList<Accent> m_accents;
    QList<double> m_kicks, m_snares, m_hats;
    PixelMusic m_music;                             //!< the music for the effects of the LED rows
    double m_stutterAnchor;
    bool m_stutterOn;
    qint64 m_darkSinceMs;
    qint64 m_lastMs;
    QHash<QByteArray, double> m_travel;             //!< degrees per cycle / longest step of a movement
    qint64 m_testSinceMs;
    double m_lastCycleRate;                         //!< movement cycles per beat
    QSharedPointer<FlashLedger> m_ledger;           //!< large-area flashes of lights and screens
    int m_suppressed;
    double m_focusTestDistance = -1.0;

    /** Between two animations the moving heads go dark, travel, and light up again together. */
    void updateHop(const ShowPlan &plan, const MusicalState &s, const Rig &rig, double dt);
    /** Degrees the head still has to turn. */
    static double aimError(const RigFixture &rf, const FixtureState &st);
    enum Hop { HopNone, HopFade, HopTravel, HopWait, HopIn };
    int m_hop = HopNone;
    double m_hopLight = 1.0;
    qint64 m_hopMs = 0;             //!< start of the travel
    qint64 m_hopStartMs = 0;        //!< since then the light is off or fading
    double m_hopBeat = 0.0;         //!< light again from this beat on
    bool m_hopDirect = false;       //!< no slow way from the old picture to the new one
    QByteArray m_moveKey;           //!< the animation of the heads
    double m_otherLight = 0.0;      //!< brightest of all other lamps, sinks slowly
    QHash<quint32, FixtureState> m_state;
    QList<FixtureOutput> m_outputs;
};

} // namespace MusicMode

#endif // MMRENDER_H
