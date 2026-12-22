/*
  Q Light Controller Plus
  musicmoderenderer.h

  Stages [C], [D] and [E] of the Music Mode pipeline: the Look and Layer
  engine (layers L5 ambient floor, L4 base look, L3 rhythm, L2 accents),
  spatial fields and mover formations, the Fixture Renderer (colour
  engines, wheels, tungsten emulation, latency compensation, move in dark)
  and the Safety limiter (flash governor, red cap, strobe duration limits,
  maximum blackout, beam/eye-level clamp, grand master and venue limit).

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODERENDERER_H
#define MUSICMODERENDERER_H

#include <QColor>
#include <QList>
#include <QPair>
#include <QVector>
#include <QVector3D>

#include "musicmodedirector.h"
#include "musicmoderig.h"

/** @addtogroup engine Engine
 * @{
 */

namespace MusicMode
{

/** Colour request of one emitter before it is mapped to channels. */
struct ColorSpec
{
    ColorSpec() : hue(0), sat(0), cct(0), uv(false) { }
    static ColorSpec fromSlot(const SlotColor &c);
    static ColorSpec white(double kelvin);
    bool isWhite() const { return cct > 0.0; }
    bool isSaturatedRed() const;
    QColor preview() const;

    double hue;
    double sat;
    double cct;     //!< >0: white of this temperature
    bool uv;
};

struct EmitterOutput
{
    EmitterOutput() : intensity(0), flash(false), strobe(false) { }
    double intensity;
    ColorSpec color;
    bool flash;     //!< an accent/strobe flash is visible in this frame
    bool strobe;    //!< strobe flash frame
};

struct RenderStats
{
    RenderStats() : flashesLastSecond(0), maxFlashesPerSecond(0), admittedLastSecond(0),
        maxAdmittedPerSecond(0), strobeActive(false), strobeContinuousSec(0),
        maxStrobeContinuousSec(0), darkSec(0), maxDarkSec(0), maxOutput(0),
        suppressedFlashes(0), beamClamps(0), strobeFlashes(0) { }
    int flashesLastSecond;       //!< measured large-area flashes (opposing changes)
    int maxFlashesPerSecond;
    int admittedLastSecond;      //!< flash events admitted by the governor
    int maxAdmittedPerSecond;
    bool strobeActive;
    double strobeContinuousSec;
    double maxStrobeContinuousSec;
    double darkSec;              //!< current total darkness duration
    double maxDarkSec;           //!< longest total darkness (outside overrides)
    double maxOutput;            //!< weighted rig output 0..1 of the last frame
    int suppressedFlashes;
    int beamClamps;
    int strobeFlashes;
};

class Renderer
{
public:
    Renderer();

    void setRig(const Rig *rig);
    void setParameters(const Parameters &p) { m_params = p; }
    void reset();

    DmxFrame render(const ShowIntent &intent, const MusicState &state, double nowMs);

    const QVector<EmitterOutput> &outputs() const { return m_out; }
    const RenderStats &stats() const { return m_stats; }
    /** Current pan/tilt (DMX 0..255, fractional) of a fixture index, -1 if none. */
    QPair<double, double> moverPosition(int fixtureIndex) const;
    /** Current aim target of a mover (concept frame). */
    QVector3D moverTarget(int fixtureIndex) const;
    /** Measured large-area flash timestamps (ms) of the last seconds. */
    const QVector<double> &flashLog() const { return m_flashTimes; }

    /** Pure helpers, exposed for tests. */
    static double fieldValue(const FieldSpec &field, const Emitter &e, double beats,
                             double extentMax, const QVector3D &sample);
    static int nearestWheelSlot(const QVector<WheelSlot> &slots, const ColorSpec &c,
                                bool allowCombined = false);
    static ColorSpec mix(const ColorSpec &a, const ColorSpec &b, double t);
    /** Pan/tilt DMX (0..255) for a world direction model; false if unreachable. */
    static bool solveAim(double panK, double panT, double tiltK, double tiltT, bool standing,
                         const QVector3D &fixtureWorld, const QVector3D &targetWorld,
                         double prevPan, double prevTilt, double &pan, double &tilt);

private:
    struct ActiveAccent
    {
        ActiveAccent() : registered(false), admitted(false) { }
        Accent accent;
        bool registered;
        bool admitted;
        ColorSpec color;
    };

    struct FixtureState
    {
        FixtureState() : pan(-1), tilt(-1), basePan(-1), baseTilt(-1), travelUntilMs(0),
            wheel(-1), dipUntilMs(0), lastChangeMs(-1e12), gobo1(-1), gobo2(-1), curve(-1),
            lastIntensity(0), darkFactor(1.0), aimed(false) { }
        double pan;
        double tilt;
        double basePan;
        double baseTilt;
        double travelUntilMs;
        int wheel;
        double dipUntilMs;
        double lastChangeMs;
        int gobo1;
        int gobo2;
        int curve;
        double lastIntensity;
        double darkFactor;
        bool aimed;
        QVector3D target;
    };

    struct FixtureInfo
    {
        FixtureInfo() : goboRotSlow(-1), curveStandard(-1), curveAfterglow(-1), wheelOff(-1),
            rgbOnly(false)
        { motor[0] = motor[1] = motor[2] = motor[3] = -1; }
        int goboRotSlow;
        int motor[4];
        int curveStandard;
        int curveAfterglow;
        int wheelOff;
        bool rgbOnly;
    };

    struct EmitterState
    {
        EmitterState() : thermal(0), holdPhrase(-1), hasHold(false) { }
        double thermal;
        qint64 holdPhrase;
        bool hasHold;
        ColorSpec hold;
    };

    struct Base
    {
        Base() : intensity(0) { }
        double intensity;
        ColorSpec color;
    };

    struct Detector
    {
        Detector() : lo(0), hi(0), up(false) { }
        bool feed(double v, double threshold);
        double lo;
        double hi;
        bool up;
    };

    RoleLook lookFor(const ShowIntent &in, const Emitter &e, int index) const;
    Base computeBase(const ShowIntent &in, const Emitter &e, int index, const MusicState &s,
                     double beats, const QVector3D &sample) const;
    void applyPixel(const RoleLook &l, const ShowIntent &in, const Emitter &e,
                    const MusicState &s, double beats, double &intensity, ColorSpec &color,
                    const ColorSpec &color2) const;
    ColorSpec slotColor(const ShowIntent &in, Slot slot) const;
    double rhythm(const ShowIntent &in, const RoleLook &l, const Emitter &e, const RigFixture &f,
                  const MusicState &s, double nowMs) const;
    bool accentHits(const Accent &a, const Emitter &e, const RigFixture &f) const;
    double accentShare(const Accent &a) const;
    double strobeLevel(const ShowIntent &in, const MusicState &s, double nowMs);
    bool admitFlash(double nowMs, bool red);
    void renderMovers(DmxFrame &frame, const ShowIntent &in, const MusicState &s, double nowMs,
                      bool lookChanged);
    double renderBeam(DmxFrame &frame, const RigFixture &f, int fi, const ShowIntent &in,
                      const MusicState &s, double nowMs, double intensity, const ColorSpec &color);
    void renderColorChannels(DmxFrame &frame, const RigFixture &f, const Emitter &e,
                             double intensity, const ColorSpec &c, double scale,
                             bool dimToWarm) const;
    void moverModel(const RigFixture &f, double &panK, double &panT, double &tiltK,
                    double &tiltT, bool &standing, QVector3D &world) const;
    bool aim(const RigFixture &f, const QVector3D &targetConcept, double prevPan, double prevTilt,
             double &pan, double &tilt) const;
    QVector3D presetTarget(const RigFixture &f, PositionPreset preset, const ShowIntent &in,
                           int ordinal, int count) const;
    QVector3D formationTarget(const RigFixture &f, const RoleLook &l, const ShowIntent &in,
                              int ordinal, int count, double beats) const;
    QVector3D clampBeam(const RigFixture &f, const QVector3D &target, const ShowIntent &in,
                        bool &clamped) const;
    bool narrowBeam(const RigFixture &f) const;
    void measure(double nowMs, const ShowIntent &in);
    void putDynamicDefaults(DmxFrame &frame) const;

    const Rig *m_rig;
    Parameters m_params;
    ShowIntent m_cur;
    ShowIntent m_prev;
    quint32 m_serial;
    bool m_hasIntent;
    double m_fadeStartMs;
    double m_fadeSec;
    double m_lastMs;
    double m_dtSec;
    QList<ActiveAccent> m_accents;
    QVector<EmitterOutput> m_out;
    QVector<EmitterState> m_emState;
    QVector<FixtureState> m_fxState;
    QVector<FixtureInfo> m_fxInfo;
    QVector<int> m_focusFallback;
    bool m_blinderSecondary;
    double m_strobeGroupWeight;

    // musical time
    double m_beats;            //!< beat position used for effects
    double m_freeBeats;        //!< free running beat counter (no clock)
    double m_moveBeats;        //!< accumulated feel-tempo beats for movement
    double m_lastBeatPos;
    bool m_clockOk;
    qint64 m_lastBeatIndex;
    bool m_beatEdge;
    bool m_kickAllowed;
    qint64 m_phrase;
    int m_bpb;

    // rhythm sources (live onsets)
    double m_lastLiveKickMs;
    double m_liveKickSeenMs;
    qint64 m_liveKickCount;
    double m_lastHatMs;
    double m_hatSeenMs;
    qint64 m_hatCount;

    // strobe state
    StrobeIntent m_strobe;
    double m_lastStrobeIndex;
    double m_nextLightningMs;
    double m_strobeRunStartMs;
    double m_strobeForcedPauseUntilMs;

    // fog
    double m_fogUntilMs;

    // safety
    QVector<double> m_admitTimes;
    QVector<double> m_redAdmitTimes;
    double m_lastAdmitMs;
    QVector<double> m_flashTimes;
    double m_lastMeasuredFlashMs;
    Detector m_detTotal;
    Detector m_detGroup;
    double m_darkSinceMs;
    RenderStats m_stats;
    quint32 m_rand;
};

} // namespace MusicMode

/** @} */

#endif // MUSICMODERENDERER_H
