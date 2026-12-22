/*
  Q Light Controller Plus
  mmlegacy.h

  Music Mode: adapter from the classic Live Music data structures
  (SongRequest pull client) to the Music Data API model, so the existing
  SongRequest integration keeps working as one source among others.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMLEGACY_H
#define MMLEGACY_H

#include "livemusicengine.h"
#include "mmsources.h"

namespace MusicMode
{

/** Source id used for the built-in SongRequest pull client. */
inline QString legacySongRequestSourceId() { return QStringLiteral("songrequest-pull"); }

/** Convert a SongRequest analysis (parsed into LiveMusic::Song) into a
 *  TrackAnalysis (tier T2, T3 when beat/riser/drop detail is present). */
TrackAnalysis analysisFromSong(const QString &trackId, const LiveMusic::Song &song);

/** Track metadata of a SongRequest playback/song. */
TrackInfo trackInfoFromLegacy(const QString &trackId, const LiveMusic::Playback &playback,
                              const LiveMusic::Song &song);

/** Deck state (deck 1, player kind) of a SongRequest playback. `bpm` is the
 *  analysed tempo if known (0 otherwise). */
DeckState deckStateFromPlayback(const QString &trackId, const LiveMusic::Playback &playback,
                                double bpm);

} // namespace MusicMode

#endif // MMLEGACY_H
