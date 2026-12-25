/*
  Q Light Controller Plus
  visualstage.h

  What a picture has to look like at a certain moment: takes the plans of the
  Visual Director, about 30 per second, and gives the values for any time in
  between. One stage per latency: a slow projector is ahead of a fast TV.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALSTAGE_H
#define VISUALSTAGE_H

#include <QList>
#include <QVector3D>

#include "mmvisual.h"

/** Everything the shaders need for one picture. Colours are linear light. */
struct StageFrame
{
    double weights[4] = { 1, 0, 0, 0 };     //!< by MusicMode::VisualOutput, together 1
    double beat = 0.0, beatPulse = 0.0;
    double sceneSec = 0.0;                  //!< runs with the speed of the scene
    double wallSec = 0.0;                   //!< always runs: nothing ever looks frozen
    double hit = 0.0;                       //!< 0..1, decays
    double shock = -1.0;                    //!< 0..1: way of the wave of a hit, -1 = none
    double warm = 0.0, density = 0.2, tension = 0.0, underwater = 0.0, level = 1.0;
    double seed = 0.0, seedBefore = 0.0;    //!< two worlds while one turns into the other
    double seedMix = 1.0;
    QVector3D p1, p2, p3, acc, floor;
    QVector3D main;                         //!< colour of the main subject now
    double aplCap = 0.03, aplPeak = 0.05;
    bool flashAllowed = false;
    bool peak = false;
};

class VisualStage
{
public:
    VisualStage();

    void take(const MusicMode::VisualPlan &plan);
    /** \a ms on the clock of the engine. Has to be called in the order of time. */
    StageFrame frame(double ms);
    const MusicMode::VisualPlan &plan() const { return m_plan; }

    /** Linear light from a colour of the show. */
    static QVector3D linear(const MusicMode::LightColor &colour);

private:
    MusicMode::VisualPlan m_plan;
    MusicMode::VisualClock m_clock;
    bool m_hasPlan;
    QList<MusicMode::VisualAccent> m_accents;

    int m_target;               //!< output it goes to
    double m_from[4], m_now[4];
    double m_fadeStart, m_fadeMs;
    double m_openUntil;         //!< a planned hit has opened the picture before its plan arrived

    void turnInto(quint32 seed, double ms, double lengthMs);
    quint32 m_seed, m_seedBefore;
    double m_seedStart, m_seedMs;
    bool m_hasSeed;

    MusicMode::LightColor m_colours[5], m_colourFrom[5], m_colourTo[5];
    double m_colourMs, m_colourLength;
    double m_ms, m_sceneSec, m_timeScale, m_density, m_mainMix;
};

#endif // VISUALSTAGE_H
