/*
  Q Light Controller Plus
  mmanim.h

  Music Mode: animations that run through all lamps of the rig in the beat,
  like even/odd, chases, fills or theatre lights.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMANIM_H
#define MMANIM_H

#include <QString>
#include <QtGlobal>

namespace MusicMode
{

enum LampAnim
{
    AnimNone = 0,
    AnimEvenOdd,        //!< even lamps, odd lamps
    AnimPairs,          //!< two on, two off, moving on by two
    AnimHalves,         //!< one half answers the other
    AnimInOut,          //!< inner and outer lamps in turn
    AnimChase,          //!< one lamp after the other
    AnimDoubleChase,    //!< two lamps opposite each other
    AnimTheatre,        //!< every third lamp, moving on by one
    AnimBounce,         //!< a chase that turns round at the ends
    AnimFill,           //!< lamp by lamp until all are on, then off again
    AnimCenterOut,      //!< from the middle to both ends
    AnimOutCenter,      //!< from both ends to the middle
    AnimSnake,          //!< a third of the lamps in a row runs through the rig
    AnimRandom,         //!< another random picture on every step
    AnimWave,           //!< a soft wave
    AnimGap,            //!< all but one lamp: the dark one runs through the rig
    AnimBuildUp,        //!< the lamps come in one after the other, then all go out together
    // soft ones
    AnimBreathe,        //!< all lamps breathe, slightly after each other
    AnimRipple,         //!< soft rings from the middle to the ends
    AnimTwinkle,        //!< single lamps glow up and fade at different times
    AnimBalance,        //!< the light swings from one side to the other
    AnimCrossfade,      //!< even and odd lamps fade into each other
    AnimComet,          //!< a bright lamp with a tail
    AnimCollapse,       //!< two comets from the ends meet in the middle
    // rhythmic ones
    AnimTresillo,       //!< even and odd lamps in the rhythm 3-3-2
    AnimHeartbeat,      //!< two beats of the heart, then a rest
    AnimQuarters,       //!< another quarter of the lamps on every step
    AnimZigzag,         //!< first lamp, last lamp, second, last but one...
    AnimSpot,           //!< one lamp stands out, the others keep a glow
    AnimCount
};
QString animName(int anim);

struct AnimCard
{
    AnimCard() : type(AnimNone), stepBeats(1), depth(0), mirror(false), duotone(false), off(false), soft(0), cut(0.5), slotOn(1), slotOff(0), seed(0) { }
    int type;
    double stepBeats;   //!< length of one step
    double depth;       //!< 0 = no effect .. 1 = lamps that are off get dark
    bool mirror;        //!< both sides run the same picture
    bool duotone;       //!< lamps that are off show the second colour
    bool off;           //!< those lamps are really dark
    double soft;        //!< 0 hard steps .. 1 slow fades
    double cut;         //!< how much darker those lamps are at full depth
    int slotOn, slotOff;
    quint32 seed;
};

/** Level 0..1 of lamp \a index of \a count at \a steps (steps since the start). */
double animLevel(const AnimCard &card, int index, int count, double steps, bool reverse);

/** Largest part of the lamps that lights up in one step: decides how fast an
 *  animation may run under the flash cap. */
double animShare(int type, int count);

/** Mean part of the lamps that is on. */
double animLit(int type, int count);

} // namespace MusicMode

#endif // MMANIM_H
