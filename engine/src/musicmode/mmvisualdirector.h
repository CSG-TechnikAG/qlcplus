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
#include "mmvisualcatalog.h"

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
    /** CatalogPart of a look of the lights. */
    static int partOf(const VisualSnapshot &v, int look);
    static double transitionLength(int transition, int beatsPerBar, bool calm);

private:
    int steadyLook(const VisualSnapshot &v);
    int chooseOutput(const VisualSnapshot &v) const;
    int chooseCoupling(const VisualSnapshot &v) const;
    /** InfoMask: what is known in this moment (catalog 1). */
    quint64 known(const VisualSnapshot &v) const;
    ChoiceContext context(const VisualSnapshot &v, int part, int band) const;
    int chooseLook(const VisualSnapshot &v, int part) const;
    int chooseScene(const VisualSnapshot &v, int part, int look, int band, quint32 seed) const;
    /** Frame, colours, bindings, effects and camera for a world. */
    void furnish(const VisualSnapshot &v, int part, int look, int band, SceneCard &card) const;
    void chooseCamera(const VisualSnapshot &v, int part, int look, int band, SceneCard &card, int turn) const;
    int chooseTransition(const VisualSnapshot &v, int part, int look, int band, const SceneCard &from, const SceneCard &to, bool opens) const;
    int chooseDistribution(const VisualSnapshot &v) const;
    void updateEffects(const VisualSnapshot &v);
    void updateMods(const VisualSnapshot &v);
    /** Small answers to drums, voices and phrases (catalog 5). */
    void updateHooks(const VisualSnapshot &v);
    /** Rare moments that belong to a place in the song: fills, ends of builds, long filters. */
    void updateMoments(const VisualSnapshot &v);
    /** The lights play a melody in the next beats. */
    static bool melodyAhead(const MusicalState &s, double beats);
    /** INVERT and SOLARIZE: each once per song, only together with a flash of the lamps. -1 = not now. */
    int rareFlash(const VisualSnapshot &v, bool drop);
    void dressHit(const VisualSnapshot &v, VisualAccent &a);
    /** The world for a part of the song: the same one whenever it comes back. */
    SceneCard world(const VisualSnapshot &v, int part, int look, int section, const QString &pattern, int band);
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
    QList<int> m_recentPeaks;               //!< big worlds of the last songs
    QList<int> m_peaks;                     //!< and of this one
    QList<int> m_recentScenes, m_songScenes;
    int m_part, m_vlook;
    int m_partBar, m_lastAngleBar, m_variations;
    bool m_shortOver;
    // budgets (14.2)
    int m_lastGlitchBar, m_lastFlashCutBar, m_lastShakeBar;
    bool m_whiteUsed;                       //!< once per night
    bool m_dollyZoomUsed, m_invertUsed;
    bool m_solarizeUsed = false;
    bool m_lampsFlash = false;              //!< in this song a hit already had a flash of the lamps
    double m_zoomSection = -1e9;            //!< start of the build that has the vertigo zoom
    double m_fillBeat = -1e9;               //!< last beat inside of a fill
    double m_stopBeat = -1e9;               //!< last gap or freeze at the end of a fill
    double m_moshUntilBeat = -1e9;          //!< the old picture smears into the new one until then
    double m_lowPassBeat = -1e9;            //!< the DJ has closed the filter here
    bool m_dive = false;                    //!< ... for so long that the show is under water
    double m_liftUntilBeat, m_doubleUntilBeat, m_openedBeat;
    QString m_nextKey;
    double m_blendFrom;                     //!< crossfader when the worlds began to change, -1 = no blend
    bool m_blendWipe;
    int m_hookBar, m_hooksUsed;
    QString m_curvesOf;
    double m_curveMax[9];
    QVector<float> m_waveMax;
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
