/*
  Q Light Controller Plus
  mmpixels.h

  Music Mode: effects for rows and matrices of LEDs. Bars that hang next to
  each other are one long row (Rig::pixelFields), so a wipe, a gradient or a
  comet runs through all of them without stopping at the end of a bar.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMPIXELS_H
#define MMPIXELS_H

#include <QString>
#include <QVector>
#include <QtGlobal>

namespace MusicMode
{

enum PixelShow
{
    ShowNone = 0,
    // calm
    ShowAurora,         //!< soft waves of light and colour drift through each other
    ShowGradient,       //!< one gradient over the whole width moves slowly
    ShowBreath,         //!< the light opens from the middle and closes again
    ShowTwinkle,        //!< single LEDs come and go like stars
    ShowSwell,          //!< ocean waves with bright crests
    ShowWeave,          //!< three spots of light cross each other
    // groove
    ShowWipe,           //!< a new colour pushes the old one out from one side
    ShowCurtain,        //!< a new colour opens from the middle, then closes from the ends
    ShowComet,          //!< a bright head with a long tail
    ShowCrossing,       //!< two comets meet in the middle with a flash
    ShowScanner,        //!< a beam swings from end to end
    ShowBlocks,         //!< blocks in two colours swap on every step
    ShowTheatre,        //!< running lights
    ShowRipple,         //!< every kick throws a ring, every snare one back from the ends
    ShowMeter,          //!< level meter from the middle to both ends
    ShowStems,          //!< kick, bass, melody and hats have a zone each
    ShowStack,          //!< blocks fly in and pile up until the row is full
    ShowPiston,         //!< the light is pushed out and pulled back in the beat
    ShowSteps,          //!< one more quarter lights up on every beat
    // peaks
    ShowBurst,          //!< every kick explodes from the middle
    ShowMeteors,        //!< a shower of comets
    ShowWarp,           //!< streaks accelerate from the middle to the ends
    ShowGlitch,         //!< chopped blocks in a rhythmic pattern
    ShowDissolve,       //!< full light that crumbles LED by LED
    ShowFire,           //!< flames that jump with the kick
    ShowRainbow,        //!< all colours
    ShowNotes,          //!< every note of a hook lights its own place and rings out
    ShowCandles,        //!< warm spots that flicker gently
    ShowDuet,           //!< the two halves answer each other in two colours
    ShowTide,           //!< the bass pushes the light in from both ends
    // builds
    ShowRise,           //!< fills up with the progress of the build
    ShowSwarm,          //!< more and more sparks with the progress of the build
    // small matrices, like the 2 x 6 segments of a strobe
    PanelFade,          //!< the lines breathe in turns
    PanelSine,          //!< a wave rolls through, its crest jumps between the lines
    PanelOrbit,         //!< light runs around the edge, one or two of them
    PanelSeesaw,        //!< top and bottom swap on every step
    PanelChecker,       //!< a chessboard that flips
    PanelTurn,          //!< a quarter of the panel turns like a propeller
    PanelZigzag,        //!< up and down from column to column
    PanelDiagonal,      //!< slanted stripes run through
    PanelRain,          //!< drops fall from the top line
    PanelHeart,         //!< every kick beats in the middle and runs outwards
    PanelDrums,         //!< kick, snare and hats have segments of their own
    PanelColumns,       //!< a small equalizer
    PanelPinch,         //!< the light closes from both ends and bursts in the middle
    ShowCount
};
QString pixelShowName(int show);

struct PixelCard
{
    PixelCard() : type(ShowNone), beats(4), density(0.5), depth(1), mirror(false), reverse(false),
                  slotA(0), slotB(1), slotC(2), origin(0), progress(0), black(0), seed(0) { }
    int type;
    double beats;       //!< length of one run or cycle
    double density;     //!< 0..1: how many comets, sparks, blocks
    double depth;       //!< 0 = no effect .. 1 = LEDs that are off get dark
    bool mirror;        //!< both halves show the same picture
    bool reverse;
    int slotA, slotB, slotC;
    double origin;      //!< beat of the downbeat the cycles start on
    double progress;    //!< of a build, 0..1
    double black;       //!< 0..1: everything below this level goes out
    quint32 seed;
};

/** The music as the effects see it. */
struct PixelMusic
{
    PixelMusic() : beat(0), beatSec(0.5), energy(0.5), level(0.5), bass(0), melody(0), kick(99), snare(99), hat(99) { }
    double beat;
    double beatSec;
    double energy;
    double level;       //!< fast energy
    double bass, melody;
    double kick, snare, hat;    //!< beats since the last one
    QVector<double> kicks, snares;  //!< beats of the last ones, newest first
    struct Note { double since, place, strength, length; };
    QVector<Note> notes;            //!< of the hook that plays, newest first
};

/** One LED: place in its line and in the matrix. */
struct PixelPlace
{
    PixelPlace() : x(0.5), y(0.5), cells(1), line(0), lines(1) { }
    PixelPlace(double px, int n) : x(px), y(0.5), cells(n), line(0), lines(1) { }
    double x, y;
    int cells;
    int line, lines;
};

struct PixelLight
{
    PixelLight() : level(1), colour(0), white(0), hue(-1) { }
    double level;       //!< 0..1
    double colour;      //!< 0 = slotA, 1 = slotB, 2 = slotC and everything between
    double white;       //!< 0..1 towards the accent colour
    double hue;         //!< rainbow: degrees, -1 = colours of the palette
};

PixelLight pixelShow(const PixelCard &card, const PixelPlace &place, const PixelMusic &music);

/** Shortest cycle in seconds that still looks like a movement. */
double pixelShowMinSec(int show);

} // namespace MusicMode

#endif // MMPIXELS_H
