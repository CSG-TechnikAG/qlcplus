/*
  Q Light Controller Plus
  visualstage.h

  What a picture has to look like at a certain moment: takes the plans of the
  Visual Director, about 30 per second, and gives the values for any time in
  between. One stage per latency: a slow projector is ahead of a fast TV.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALSTAGE_H
#define VISUALSTAGE_H

#include <QList>
#include <QVector3D>
#include <QVector>

#include "mmvisual.h"
#include "mmvisualsafety.h"

/** One world as the shaders need it. */
struct SceneFrame
{
    int family = MusicMode::SceneVoid, variant = 0;
    double seed = 0.0, density = 0.2, complexity = 0.3, glow = 0.3;
    // camera
    double yaw = 0, pitch = 0, roll = 0, height = 0;    //!< radians; height in rooms
    double travel = 0;                      //!< segments flown
    double zoom = 1, panX = 0, panY = 0;
    double focus = 0;                       //!< 0 = sharp in front .. 1 = sharp behind
    double flow = 1;
    int composition = MusicMode::CompCenter;
    QVector3D back;                         //!< tint of the background (ARTWORK_TINT), black = none
    QVector3D p1, p2, p3, acc, floor, main; //!< linear light, after the colour treatment
    double beats = 0;                       //!< since the world appeared
};

/** Everything the shaders need for one picture. Colours are linear light. */
struct StageFrame
{
    double weights[4] = { 1, 0, 0, 0 };     //!< by MusicMode::VisualOutput, together 1
    SceneFrame before, now;                 //!< two worlds while one turns into the other
    int transition = MusicMode::TransitionCut;
    double mix = 1.0;                       //!< 0 = only the old one .. 1 = only the new one
    bool fromBlack = false;                 //!< there was no picture before
    double beat = 0.0, bar = 0.0, phrase = 0.0;     //!< beat counter, 0..1 in the bar and in the phrase
    int beatsPerBar = 4;
    double beatPulse = 0.0;
    double sceneSec = 0.0;                  //!< runs with the speed of the scene
    double wallSec = 0.0;                   //!< always runs: nothing ever looks frozen
    double hooks[MusicMode::AccentHookCount] = { };     //!< 0..1, decay
    double shock = -1.0;                    //!< 0..1: way of the wave of a hit, -1 = none
    double hit = 0.0;                       //!< the strongest accent
    // the music (5.2)
    double kick = 0, snare = 0, hat = 0, perc = 0;
    double sub = 0, low = 0, mid = 0, high = 0, loud = 0;
    double stems[4] = { 0, 0, 0, 0 };
    double energy = 0, build = 0, vocal = 0;
    double arousal = 0.5, valence = 0.5, aggressive = 0.3, major = 0;
    double hookPlace = 0.5, hookLight = 0;
    // what moves with it (catalog 11)
    double pump = 0, swell = 0, rumble = 0, evolve = 0, bounce = 0, sway = 0, snap = 0, shimmer = 0, vocalGlow = 0, scatter = 0,
           melody = 0, scale = 1;
    double effects[MusicMode::VisualEffectCount] = { };
    double shake = 0;
    double haze = 0;                        //!< 1 = there is haze in the room
    double djX = 0.5;
    double waveAt = 32;                     //!< place of the playhead in the waveform, in beats
    QVector<float> wave, history, notes;
    QVector<MusicMode::LightRay> rays;
    double warm = 0.0, density = 0.2, tension = 0.0, underwater = 0.0, level = 1.0;
    QVector3D p1, floor;                    //!< of the show, for idle card and emergency picture
    double aplCap = 0.03, aplPeak = 0.05;
    bool flashAllowed = false;
    bool peak = false;
    int distribution = MusicMode::DistClone;
};

class VisualStage
{
public:
    VisualStage();

    void take(const MusicMode::VisualPlan &plan);
    /** \a ms on the clock of the engine. Has to be called in the order of time. */
    StageFrame frame(double ms);
    const MusicMode::VisualPlan &plan() const { return m_plan; }

    /** Linear light from a colour of the show. */
    static QVector3D linear(const MusicMode::LightColor &colour);

private:
    /** A world with its own camera. */
    struct Player
    {
        MusicMode::SceneCard card;
        MusicMode::ComfortCamera camera;
        double startMs = 0, startBeat = 0;
        double zoom = 1, panX = 0, panY = 0, pitch = 0, height = 0, density = 0.2;
        bool valid = false;
    };
    void show(const MusicMode::SceneCard &card, int transition, double beats, double ms, bool cut);
    void move(Player &player, double ms, double dt, double beat, double beatSec);
    SceneFrame picture(const Player &player, double beat, double beatSec) const;
    void colours(const MusicMode::SceneCard &card, SceneFrame &frame) const;

    MusicMode::VisualPlan m_plan;
    MusicMode::VisualClock m_clock;
    bool m_hasPlan;
    QList<MusicMode::VisualAccent> m_accents;

    int m_target;               //!< output it goes to
    double m_from[4], m_now[4];
    double m_fadeStart, m_fadeMs;
    double m_openUntil;         //!< a planned hit has opened the picture before its plan arrived

    Player m_before, m_player;
    int m_transition;
    double m_changeMs, m_changeLength;
    bool m_fromBlack;

    MusicMode::LightColor m_colours[5], m_colourFrom[5], m_colourTo[5];
    double m_colourMs, m_colourLength;
    double m_ms, m_sceneSec, m_timeScale, m_mainMix;
    double m_level[9];          //!< smoothed bands and stems
    double m_vocal, m_energy;
    double m_fx[MusicMode::VisualEffectCount];
    double m_loopBeat, m_loopSec;   //!< start of a stutter, -1 = none
    double m_historyMs;
    QVector<float> m_history;
};

#endif // VISUALSTAGE_H
