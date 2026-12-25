/*
  Q Light Controller Plus
  mmvisualsafety.h

  Music Mode visuals: the last word on every picture (section 20). Works on
  numbers only, so all of it can be tested without a GPU:
  - VisualLimiter: average brightness and flashes of large areas
  - guardPattern: stripes, grids and rings
  - ComfortCamera: turns, tilts, flights and shakes nobody gets sick of
  - QualityControl: less detail instead of fewer pictures per second

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMVISUALSAFETY_H
#define MMVISUALSAFETY_H

#include <QList>
#include <QVector>

#include "mmvisual.h"

namespace MusicMode
{

/*****************************************************************************
 * Brightness and flashes (7.7, 20.1)
 *****************************************************************************/

/** A picture reduced to a few cells, linear light, 1 = peak white of the surface. */
struct LightGrid
{
    QVector<float> luma;
    QVector<float> red;         //!< saturated red: max(0, red - green - blue)
    bool isValid() const { return luma.isEmpty() == false && luma.size() == red.size(); }
    double average() const;
};

/** What the renderer has to do: out = gain x local x new. */
struct LimiterResult
{
    LimiterResult() : gain(1), held(0), apl(0), slowed(false) { }
    double gain;                //!< 0 = nobody could measure the picture: show nothing
    QVector<float> local;       //!< per cell of the grid, 0..1; empty = nothing is held back
    double held;                //!< share of the light that is held back
    double apl;                 //!< average brightness that is shown
    bool slowed;                //!< a jump in brightness was turned into a fade
};

class VisualLimiter
{
public:
    VisualLimiter();
    void reset();

    /** \a flashAllowed: the ledger has a place for a flash in this moment.
     *  \a peak: a hit is running, the higher limit counts. */
    LimiterResult update(const LightGrid &picture, double ms, double aplCap, double aplPeak, bool flashAllowed, bool peak,
                         const VisualSettings &settings);

    const LightGrid &shown() const { return m_out; }

private:
    /** Share of the cells that got brighter by a flash since the darkest moment of the window. */
    double rising(const QVector<float> &now, const QVector<float> &low, double threshold) const;

    LightGrid m_out;
    struct Past { double ms; LightGrid grid; };
    QList<Past> m_past;
    double m_gain;
    double m_ms;
};

/*****************************************************************************
 * Regular patterns (20.2)
 *****************************************************************************/

struct PatternInfo
{
    PatternInfo(double a = 0, double c = 0, bool m = false) : area(a), contrast(c), moving(m) { }
    double area;                //!< part of the surface with stripes, rings or a grid
    double contrast;            //!< between its bright and dark lines, 0..1
    bool moving;                //!< also turning, pulsing or changing sides
};
struct PatternGuard
{
    PatternGuard() : contrast(1), irregular(0), area(1) { }
    double contrast;            //!< factor, not below 0.5
    double irregular;           //!< 0..1: noise, uneven widths, perspective
    double area;                //!< factor
    bool active() const { return contrast < 0.999 || irregular > 0.001 || area < 0.999; }
};
/** First less contrast, then less order, and only then a smaller area. */
PatternGuard guardPattern(const PatternInfo &pattern, const VisualSettings &settings);

/*****************************************************************************
 * Camera (20.4)
 *****************************************************************************/

struct CameraWish
{
    CameraWish() : yawRate(0), roll(0), speed(0), shake(0) { }
    double yawRate;             //!< degrees per second
    double roll;                //!< degrees
    double speed;               //!< of the flight, segments per second
    double shake;               //!< > 0 starts a shake of this strength
};

class ComfortCamera
{
public:
    ComfortCamera();
    void reset();
    void step(double dt, const CameraWish &wish, double beat, double beatSec, int beatsPerBar, bool strict,
              const VisualSettings &settings);

    double yaw() const { return m_yaw; }            //!< degrees
    double yawRate() const { return m_yawRate; }
    double roll() const { return m_roll; }
    double travel() const { return m_travel; }      //!< segments flown
    double speed() const { return m_speed; }
    double shake() const { return m_shake; }        //!< offset, part of the picture height

private:
    double m_yaw, m_yawRate, m_roll, m_travel, m_speed, m_shake;
    double m_turnBars;          //!< bars in one direction
    int m_turn;                 //!< +1 / -1: the wish is mirrored after a long turn
    double m_tiltBars;
    bool m_levelling;
    double m_speedFrom, m_speedTo, m_speedSince;
    double m_shakeBeat, m_shakeStrength;
};

/*****************************************************************************
 * Quality (6.7)
 *****************************************************************************/

class QualityControl
{
public:
    enum Level { Low = 0, Medium, High };
    QualityControl();
    void reset(int highest = High);

    /** One picture took \a frameMs of the \a budgetMs it may take. */
    int update(double frameMs, double budgetMs, double bars, bool phraseStart, const VisualSettings &settings);
    int level() const { return m_level; }
    /** Free part of the frame time, 0..1. */
    double headroom() const { return m_headroom; }

private:
    int m_level, m_highest;
    double m_average, m_headroom;
    double m_goodSinceBar;      //!< -1 = not enough headroom
    int m_frames;               //!< since the last change
};

} // namespace MusicMode

#endif // MMVISUALSAFETY_H
