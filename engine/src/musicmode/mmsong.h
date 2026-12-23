/*
  Q Light Controller Plus
  mmsong.h

  Music Mode: what the analysis of a whole song means for its light. The kind
  of show (club, concert, ballad...), how warm it looks, how much every drop
  and chorus may spend, and the melodies that come back.

  Values the analyzer does not deliver are estimated from the curves.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMSONG_H
#define MMSONG_H

#include <QString>
#include <QVector>

#include "mmsources.h"
#include "mmtypes.h"

namespace MusicMode
{

/** The kind of light show a song gets. */
enum LightStyle
{
    StyleClub = 0,      //!< house: groove, warm and playful
    StyleDark,          //!< techno: few colours, hard lines, darkness
    StyleMelodic,       //!< trance, melodic techno: wide beams, long waves
    StyleFestival,      //!< EDM, hard, bass, drum and bass: big and fast
    StylePop,           //!< the chorus counts, friendly colours
    StyleConcert,       //!< rock and classics: stage light that follows the song
    StyleUrban,         //!< hip-hop, R&B: deep colours, slow, accents on the snare
    StyleCalm,          //!< ballads, ambient, classical: warm and slow
    StyleCount
};
QString lightStyleName(int style);
/** Styles of electronic dance music. */
inline bool isClubStyle(int style) { return style >= StyleClub && style <= StyleFestival; }

/** The style of a single genre family. */
int styleOfGenre(int genre);

/** A melody or a vocal line that repeats and stands out. */
struct HookSpan
{
    HookSpan() : start(0), end(0), vocals(false), analysed(false), prominence(0) { }
    double start, end;          //!< beats
    bool vocals;
    bool analysed;              //!< real notes from the analyzer, not an estimate
    double prominence;          //!< 0..1
    struct Note
    {
        Note() : beat(0), length(0.25), strength(1), place(-1) { }
        double beat;            //!< start in beats
        double length;          //!< beats
        double strength;        //!< 0..1
        double place;           //!< 0 low .. 1 high note, or the place in the motif
    };
    QVector<Note> notes;
};

struct SongProfile
{
    SongProfile();

    bool valid;
    double families[GenreCount];    //!< shares, together 1
    int style;
    int second;                 //!< style that flavours the first one
    double secondShare;         //!< 0..1
    double valence, arousal;    //!< spread over the whole range, unlike the raw values
    double warmth;              //!< 0 cold .. 1 warm
    double bulbs;               //!< 0..1: how well real bulbs fit

    /** How much of the show a section may use: 1 = everything. */
    struct Power
    {
        Power() : start(0), end(0), power(1), role(DropMain) { }
        double start, end;      //!< seconds
        double power;
        int role;               //!< DropRole
    };
    QVector<Power> powers;      //!< drops and choruses only
    QVector<Power> strengths;   //!< size of every section as the analyzer rates it, may be empty
    QVector<double> barStart;   //!< seconds
    QVector<float> barLevel;    //!< how full a bar is, 1 = like the best of its section
    QVector<HookSpan> hooks;

    double powerAt(double sec, int *role = NULL) const;
    double levelAt(double sec) const;
    double strengthAt(double sec) const;    //!< -1 unknown
    /** The hook that plays at this beat, or NULL. */
    const HookSpan *hookAt(double beat) const;
};

/** \a genre: family chosen by a person, -1 = from the analysis. */
SongProfile profileSong(const TrackAnalysis &a, int genre = -1);
/** Without an analysis: from the genre alone. */
SongProfile profileGenre(int genre, double bpm);

} // namespace MusicMode

#endif // MMSONG_H
