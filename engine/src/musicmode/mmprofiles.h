/*
  Q Light Controller Plus
  mmprofiles.h

  Music Mode: palette library and automatic palette selection (concept 9.2),
  genre profiles (15) and venue profiles (16).

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMPROFILES_H
#define MMPROFILES_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

#include "mmtypes.h"

namespace MusicMode
{

struct Palette
{
    Palette() : valence(0.5), arousal(0.5), rainbow(false), uvAccent(false) { }
    QString id;
    LightColor p1, p2, p3, acc;
    double valence;
    double arousal;
    QList<int> genres;
    bool rainbow;       //!< RAINBOW_PARTY: rotating hue set
    bool uvAccent;

    /** Colour of a slot (FLOOR = P1 desaturated, WARM_WHITE = 3200 K). */
    LightColor slot(int slot, int rainbowStep = 0) const;
    bool isValid() const { return id.isEmpty() == false; }
};

const QList<Palette> &paletteLibrary();
int paletteIndex(const QString &id);
Palette paletteById(const QString &id);

/** Harmonic Color mode (9.2.4): hues from the Camelot key. */
Palette harmonicPalette(const QString &camelot, double valence, double arousal);

/** Lighting bank hint (Appendix A.3): palette ids, empty for none. */
QStringList bankPaletteHint(int bank);

/** Automatic palette selection (9.2.3). `recent` = palette ids of the last
 *  tracks (most recent first). Returns the library index. */
int choosePalette(double valence, double arousal, int genre, double genreConfidence,
                  const QStringList &recent, quint32 seed, int rbBank);

/** The colour schemes of a song, one for every Section. All of them belong
 *  together: they come from the palette of the song, `song`. */
QVector<Palette> sectionPalettes(const Palette &song, double valence, double arousal, int genre,
                                 double genreConfidence, quint32 seed);

struct GenreProfile
{
    GenreProfile() : moveSpeed(0.8), moveSize(0.8), pulseDepth(0.8), accentDensity(0.8),
                     strobe(0.4), maxHues(2), white(0.4), cadence(1.0), haze(0.5), warm(0.4) { }
    double moveSpeed;
    double moveSize;
    double pulseDepth;
    double accentDensity;
    double strobe;
    int maxHues;
    double white;
    double cadence;
    double haze;
    double warm;
};

/** Raw family profile (15.2). */
GenreProfile genreProfile(int genre, bool metal);
/** Profile blending: universal + confidence x (family - universal). */
GenreProfile blendedGenreProfile(int genre, double confidence, bool metal);
/** Preferred palettes of a family (15.3). */
QStringList genrePalettes(int genre);

struct VenueProfile
{
    VenueProfile();
    double maxIntensity;
    double flashCap;            //!< Hz (fixed 3 Hz; expert unlock up to 10 Hz)
    bool expertAllowed;
    double maxContinuousStrobe; //!< seconds
    double strobePerMinute;     //!< seconds
    bool blinders;
    double blinderMax;
    int blinderHitsPerMinute;
    double audienceSweepMax;    //!< AIR intensity when sweeping the audience
    bool audienceSweepNarrow;   //!< narrow beams allowed above heads
    double hazeBase;            //!< 0 off .. 1
    bool fogBursts;
    double ambientFloor;
    double maxBlackout;
    double moveSizeLimit;
    double budgetFactor;
};

VenueProfile venueProfile(int venue);

} // namespace MusicMode

#endif // MMPROFILES_H
