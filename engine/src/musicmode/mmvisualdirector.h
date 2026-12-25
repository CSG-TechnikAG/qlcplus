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

    /** What the operator does to the screens alone (19.1), through the widget
     *  or the API. False: not a control of the screens. */
    bool applyControl(const QString &action, const QJsonValue &value);
    bool blackout() const { return m_blackout; }
    bool cameraHold() const { return m_cameraHold; }
    bool safeMode() const { return m_safeMode || m_settings.safeMode; }
    bool followsBlackout() const { return m_follow < 0 ? m_settings.followLightBlackout : m_follow > 0; }
    double master() const { return m_master < 0.0 ? m_settings.master : m_master; }
    int sceneLock() const { return m_sceneLock; }       //!< SceneFamily, -1 = none
    /** A new preset takes back what the operator had changed in its settings. */
    void dropAdjustments();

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
    /** Another variant of the same world every few bars (12.2). */
    void vary(const VisualSnapshot &v);
    double variationBars(const VisualSnapshot &v) const;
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
    int m_lastVariationBar;
    int m_forcedVariations;
    bool m_newWorld;                        //!< the worlds to choose from have changed

    // operator
    bool m_blackout, m_cameraHold, m_safeMode;
    int m_follow;                           //!< -1 = as in the settings
    double m_master;                        //!< -1 = as in the settings
    int m_sceneLock;

    double m_room;                          //!< light in the room, follows the lamps slowly
};

} // namespace MusicMode

#endif // MMVISUALDIRECTOR_H
