/*
  Q Light Controller Plus
  mmvisualdirector.h

  Music Mode visuals: decides what the screens show. It never listens to the
  music itself: section, energy, colours and events come from the plan of the
  lights, so light and image can not disagree. It runs once per snapshot,
  needs no GPU and gives the same plan for the same stream and seed.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMVISUALDIRECTOR_H
#define MMVISUALDIRECTOR_H

#include <QHash>

#include "mmvisual.h"

namespace MusicMode
{

/** Parts of a song that share one world (12.3). */
enum WorldGroup { WorldIdle = 0, WorldMain, WorldBuild, WorldPeak, WorldGroove, WorldBreak, WorldGroupCount };

class VisualDirector
{
public:
    VisualDirector();

    void reset();
    /** While a song plays, new settings count from the next phrase on. */
    void setSettings(const VisualSettings &settings);
    const VisualSettings &settings() const { return m_settings; }

    const VisualPlan &update(const VisualSnapshot &snapshot, FlashLedger &ledger);
    const VisualPlan &plan() const { return m_plan; }

    static int worldOfLook(int look);

private:
    int steadyLook(const VisualSnapshot &v);
    int chooseOutput(const VisualSnapshot &v) const;
    int chooseCoupling(const VisualSnapshot &v) const;
    /** The world for a part of the song: the same one whenever it comes back. */
    SceneCard world(const VisualSnapshot &v, int group, int section, const QString &pattern);
    void dress(const VisualSnapshot &v, int look, SceneCard &card) const;
    void updateScene(const VisualSnapshot &v);
    void updateNext(const VisualSnapshot &v);
    void updateLight(const VisualSnapshot &v);
    void updateAccents(const VisualSnapshot &v, FlashLedger &ledger);
    bool flash(const VisualSnapshot &v, FlashLedger &ledger, qint64 whenMs, bool planned) const;
    /** Saturated red has a stricter limit. */
    static bool isRed(const LightColor &c);
    void onTrack(const VisualSnapshot &v);

    VisualSettings m_settings, m_pending;
    bool m_hasPending;
    VisualPlan m_plan;
    VisualClock m_clock;

    QString m_trackId;
    quint32 m_seed;
    int m_group;
    int m_look;
    int m_steady;                           //!< look of the lights without short interruptions
    double m_voiceSinceBeat;
    int m_output;
    QString m_pattern;
    int m_occurrence;
    QHash<QString, SceneCard> m_worlds;     //!< by pattern or part of the song
    QList<int> m_recentPeaks;               //!< families of the last songs
    int m_peakFamily;
    double m_announcedBeat;                 //!< a hit that is already on its way to the screens
    bool m_announcedFlash;                  //!< it has a place in the list of flashes
    double m_lastHitBeat;
    double m_room;                          //!< light in the room, follows the lamps slowly
};

} // namespace MusicMode

#endif // MMVISUALDIRECTOR_H
