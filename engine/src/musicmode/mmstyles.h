/*
  Q Light Controller Plus
  mmstyles.h

  Music Mode: the vocabulary of every light style. Which animations, movements
  and LED pictures fit to a club, a concert or a ballad, how soft they are and
  how much rhythm, darkness and flashing the style wants.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMSTYLES_H
#define MMSTYLES_H

#include <QVector>

#include "mmsong.h"

namespace MusicMode
{

/** Parts of a song that share their effects. */
enum StylePart { PartIntro = 0, PartVerse, PartDrop, PartChorus, PartGroove, PartBreak, PartBuild, PartCount };
/** The part a look belongs to, -1 = the look has effects of its own. */
int partOfLook(int look);

struct StyleTraits
{
    double pulse;           //!< factor for the pulse with the beat
    double darkness;        //!< added to the darkness of the part
    double patterns;        //!< added to the variety
    double colours;
    double speed;
    double leds;
    double softness;        //!< 0 hard steps .. 1 slow fades
    double strobe;          //!< 0 never .. 1
    double white;           //!< white hits instead of coloured ones
    int bars;               //!< bars an effect stays at least
};
const StyleTraits &styleTraits(int style);

struct AnimEffect
{
    int type;               //!< LampAnim
    double step;            //!< beats
    bool mirror, duotone;
    double soft;            //!< 0..1, at least
    quint32 parts, styles;  //!< bit masks
};
struct MoveEffect
{
    int path, zone;
    double beats, size;
    quint32 parts, styles;
};

const QVector<AnimEffect> &lampEffects();
const QVector<AnimEffect> &headEffects();
const QVector<MoveEffect> &moveEffects();

/** Do the LED picture and the style go together? */
bool pixelShowFits(int show, int style);

/** Mask of the styles a song takes its effects from. */
quint32 styleMask(int style, int second, double secondShare);

} // namespace MusicMode

#endif // MMSTYLES_H
