/*
  Q Light Controller Plus
  mmpackage.h

  Stem Mixer packages (.smpkg, file or folder form) as Music Mode song
  sources: the light show analysis (lightshow.json, docs/music-mode/
  LIGHTSHOW-PACKAGE.md), the mixdown for playback, and a library that matches
  imported songs to tracks played live by other sources.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MMPACKAGE_H
#define MMPACKAGE_H

#include <QString>
#include <QStringList>
#include <QHash>
#include <QList>

#include "mmsources.h"

namespace MusicMode
{

/** One imported song. */
struct SongPackage
{
    SongPackage() : isFolder(false), valid(false), hasLightshow(false), durationSec(0),
                    mixSampleRate(0) { }

    QString path;           //!< .smpkg file or package folder
    bool isFolder;
    QString root;           //!< folder prefix inside the ZIP ("" or "Song/")
    bool valid;
    QString error;          //!< why the package is not valid
    QStringList warnings;   //!< usable, but with limits

    bool hasLightshow;      //!< lightshow.json present and parsed
    QString title;
    QString artist;
    double durationSec;
    TrackInfo track;
    TrackAnalysis analysis;
    QStringList ids;        //!< every id this song may be known by (track.id first)
    QString analyzerVersion;    //!< of the program that made the light show analysis, e.g. "4.14"

    QString mixFile;        //!< path of the mixdown inside the package ("" = none)
    QString mixCodec;
    int mixSampleRate;

    /** Stable id the song uses in the registry. */
    QString trackId() const { return track.id; }
    bool hasMix() const { return mixFile.isEmpty() == false; }
    /** Short status for the UI ("Light show T3", "Basic T2", "no mixdown"). */
    QString qualityLabel() const;

    enum Relation
    {
        Different = 0,
        Similar,            //!< a remix or another version of the same song
        Same                //!< the same recording, maybe with another analysis
    };
    static Relation compare(const SongPackage &a, const SongPackage &b);
    /** < 0: the analysis of \a a is worse than the one of \a b, 0: as good, > 0: better. */
    static int compareAnalysis(const SongPackage &a, const SongPackage &b);
    /** Title without "(Club Mix)", "[Radio Edit]", "- Remastered 2012", "(feat. ...)" as comparable words. */
    static QString baseTitle(const QString &title);
    /** Lower case without accents and punctuation: for searching. */
    static QString folded(const QString &text);

    /** Read a package. Never throws; check `valid` and `error`. */
    static SongPackage load(const QString &path);

    /** Collect packages from files and folders (folders recursively:
     *  *.smpkg files and package folders), sorted by file name per folder. */
    static QStringList collect(const QStringList &paths);

    /** Make the mixdown playable as a plain file. For the folder form this is
     *  the file itself; ZIP entries are copied into `cacheDir` (reused while
     *  the package is unchanged). Returns "" and sets `error` on failure. */
    QString mixPath(const QString &cacheDir, QString *error = NULL) const;
};

/** Imported analyses, matched against tracks of live sources. */
class TrackLibrary
{
public:
    void clear();
    void add(const SongPackage &pkg);
    void remove(const QString &packagePath);
    int count() const { return m_entries.size(); }

    /** Best package for a live track: exact id, then any alternative id,
     *  then normalized artist + title with a duration check (±2.5 s).
     *  NULL if nothing matches safely. */
    const SongPackage *match(const QString &trackId, const TrackInfo &info) const;

    /** "artist title" folded to comparable tokens. */
    static QStringList nameTokens(const QString &artist, const QString &title);

private:
    QList<SongPackage> m_entries;
};

} // namespace MusicMode

#endif
