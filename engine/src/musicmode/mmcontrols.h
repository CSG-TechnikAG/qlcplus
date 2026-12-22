/*
  Q Light Controller Plus
  mmcontrols.h

  Music Mode: live controls. Every one of them has a value the software
  chooses for the current part of the song and an optional value of the
  operator that stays until the control goes back to automatic.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMCONTROLS_H
#define MMCONTROLS_H

#include <QString>

namespace MusicMode
{

enum LiveControl
{
    CtlPatternVariance = 0, //!< how often and how much the effects change
    CtlColourVariance,      //!< one colour family .. changing colours
    CtlEnergy,              //!< power of the whole show, the song still moves around it
    CtlFlashLimit,          //!< flashes per second (the only one that is not 0..1)
    CtlPulse,               //!< how deep the lamps pulse with the beat
    CtlDarkness,            //!< how many lamps rest, and how dark they get
    CtlSpeed,               //!< half time, normal, double time
    CtlLedBars,             //!< calm .. wild pictures on the LED bars
    CtlCount
};

/** Name in the API and in the workspace, e.g. "pattern_variance". */
QString liveControlName(int control);
int liveControlFromName(const QString &name);

/** The effects follow the beat: 0.5 (double time), 1 or 2 (half time) beats per step. */
double speedStep(double speed);

/** Kinds of lights that can rest while the others play. */
enum LightGroup { GroupLamps = 0, GroupHeads, GroupRows, LightGroupCount };

} // namespace MusicMode

#endif // MMCONTROLS_H
