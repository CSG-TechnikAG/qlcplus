/*
  Q Light Controller Plus
  mmstyles.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmstyles.h"

#include "mmanim.h"
#include "mmpaths.h"
#include "mmpixels.h"

namespace MusicMode
{

int partOfLook(int look)
{
    switch (look)
    {
    case LookIntro: case LookOutro: return PartIntro;
    case LookVerse: case LookBridge: return PartVerse;
    case LookDrop: case LookCelebration: case LookTechnoTunnel: case LookStrobeStorm: return PartDrop;
    case LookChorus: return PartChorus;
    case LookGroove: case LookRetroDisco: case LookSolo: return PartGroove;
    case LookBreakdown: case LookSingalong: return PartBreak;
    case LookBuild: return PartBuild;
    default: return -1;
    }
}

const StyleTraits &styleTraits(int style)
{
    //                                 pulse  dark   patt   col    speed  leds   soft  strobe white bars
    static const StyleTraits table[StyleCount] = {
        /* club */                    { 1.00,  0.00,  0.05,  0.05,  0.00,  0.00, 0.15, 0.70, 0.6, 4 },
        /* dark */                    { 1.05,  0.14, -0.05, -0.20,  0.00,  0.05, 0.00, 1.00, 1.0, 4 },
        /* melodic */                 { 0.80,  0.02,  0.00,  0.00, -0.05, -0.08, 0.40, 0.70, 0.6, 8 },
        /* festival */                { 1.05,  0.00,  0.12,  0.10,  0.05,  0.10, 0.00, 1.00, 1.0, 4 },
        /* pop */                     { 0.65, -0.10,  0.00,  0.05, -0.05, -0.10, 0.50, 0.35, 0.5, 4 },
        /* concert */                 { 0.42, -0.04, -0.08, -0.05, -0.15, -0.18, 0.70, 0.25, 0.8, 8 },
        /* urban */                   { 0.75,  0.08, -0.05, -0.12, -0.18, -0.10, 0.45, 0.35, 0.3, 4 },
        /* calm */                    { 0.12,  0.02, -0.15, -0.15, -0.30, -0.25, 1.00, 0.00, 0.0, 8 },
    };
    return table[style >= 0 && style < StyleCount ? style : int(StylePop)];
}

quint32 styleMask(int style, int second, double secondShare)
{
    return (1u << style) | (secondShare >= 0.22 ? 1u << second : 0u);
}

/** "HTMFPCUA": house, techno, melodic, festival, pop, concert, urban, calm. */
static quint32 styles(const char *letters)
{
    quint32 mask = 0;
    for (const char *c = letters; *c != 0; c++)
        for (int i = 0; i < StyleCount; i++)
            if ("HTMFPCUA"[i] == *c)
                mask |= 1u << i;
    return mask;
}

/** "IVDCGBR": intro, verse, drop, chorus, groove, breakdown, build ("rise"). */
static quint32 parts(const char *letters)
{
    quint32 mask = 0;
    for (const char *c = letters; *c != 0; c++)
        for (int i = 0; i < PartCount; i++)
            if ("IVDCGBR"[i] == *c)
                mask |= 1u << i;
    return mask;
}

const QVector<AnimEffect> &lampEffects()
{
    static QVector<AnimEffect> list;
    if (list.isEmpty() == false)
        return list;
    auto add = [](int type, double step, bool mirror, bool duotone, double soft, const char *part, const char *style)
    {
        list << AnimEffect{ type, step, mirror, duotone, soft, parts(part), styles(style) };
    };
    // calm parts of every kind of music
    add(AnimWave,        1.0,  false, true,  0.5, "IB",  "HMPCUA");
    add(AnimWave,        2.0,  true,  true,  0.5, "IB",  "HTMFPCUA");
    add(AnimBreathe,     1.0,  false, true,  1.0, "IVB", "HMFPCUA");
    add(AnimBreathe,     2.0,  true,  false, 1.0, "IVBC","CUA");
    add(AnimRipple,      1.0,  false, true,  0.8, "IB",  "HTMFPCA");
    add(AnimTwinkle,     2.0,  false, false, 1.0, "IB",  "HMFPCA");
    add(AnimBalance,     1.0,  false, true,  0.9, "IVB", "HTMPCUA");
    add(AnimSpot,        4.0,  false, false, 0.8, "IVB", "TCUA");
    add(AnimCrossfade,   4.0,  false, true,  1.0, "IVB", "HMPCUA");
    add(AnimSnake,       2.0,  true,  true,  0.4, "I",   "HTFM");
    add(AnimInOut,       8.0,  false, true,  0.8, "B",   "HTMFPCA");
    add(AnimZigzag,      2.0,  false, true,  0.5, "IB",  "TMU");
    // verses and bridges
    add(AnimChase,       1.0,  true,  true,  0.2, "V",   "HTMFP");
    add(AnimTheatre,     1.0,  false, true,  0.1, "V",   "HTF");
    add(AnimBounce,      0.5,  false, true,  0.1, "V",   "HF");
    add(AnimPairs,       2.0,  false, true,  0.3, "V",   "HTMFPU");
    add(AnimCenterOut,   1.0,  false, true,  0.3, "V",   "HMFP");
    add(AnimHalves,      2.0,  false, true,  0.4, "V",   "HTMFPCU");
    add(AnimBuildUp,     1.0,  false, true,  0.2, "V",   "HTF");
    add(AnimWave,        0.5,  false, true,  0.5, "V",   "HMP");
    add(AnimCrossfade,   2.0,  false, true,  1.0, "VC",  "PCUA");
    add(AnimQuarters,    2.0,  false, true,  0.4, "V",   "PCU");
    add(AnimHeartbeat,   1.0,  false, false, 0.4, "V",   "UP");
    add(AnimComet,       1.0,  false, true,  0.5, "V",   "HTMP");
    // grooves and solos
    add(AnimChase,       0.5,  false, true,  0.0, "G",   "HTF");
    add(AnimEvenOdd,     1.0,  false, true,  0.0, "G",   "HTFP");
    add(AnimBounce,      0.5,  false, true,  0.0, "G",   "HF");
    add(AnimDoubleChase, 0.5,  false, false, 0.0, "G",   "HTF");
    add(AnimPairs,       1.0,  false, true,  0.0, "G",   "HTFP");
    add(AnimTheatre,     1.0,  false, false, 0.0, "G",   "TF");
    add(AnimInOut,       1.0,  false, true,  0.0, "G",   "HTMU");
    add(AnimSnake,       0.5,  false, true,  0.1, "G",   "HTMF");
    add(AnimBuildUp,     0.5,  false, true,  0.0, "G",   "HF");
    add(AnimGap,         0.5,  false, false, 0.0, "G",   "HT");
    add(AnimTresillo,    1.0,  false, true,  0.0, "GC",  "HUPF");
    add(AnimTresillo,    1.0,  true,  true,  0.0, "GV",  "HU");
    add(AnimQuarters,    1.0,  false, true,  0.1, "GC",  "HTMPCU");
    add(AnimComet,       0.5,  false, true,  0.4, "GC",  "HTMFP");
    add(AnimCollapse,    0.5,  false, true,  0.3, "G",   "TMF");
    add(AnimHeartbeat,   1.0,  false, true,  0.3, "G",   "U");
    add(AnimBalance,     0.5,  false, true,  0.6, "GC",  "HMPCUA");
    add(AnimZigzag,      0.5,  false, true,  0.1, "G",   "HT");
    add(AnimHalves,      2.0,  false, true,  0.2, "G",   "HTPCU");
    add(AnimCrossfade,   1.0,  false, true,  0.8, "G",   "MPCUA");
    add(AnimRipple,      0.5,  false, true,  0.5, "GC",  "MPC");
    add(AnimBreathe,     0.5,  false, true,  0.9, "G",   "CUA");
    // choruses
    add(AnimSnake,       0.5,  false, true,  0.1, "C",   "HFPM");
    add(AnimTheatre,     1.0,  false, true,  0.0, "C",   "F");
    add(AnimCenterOut,   0.5,  false, true,  0.1, "C",   "HFPM");
    add(AnimEvenOdd,     1.0,  false, true,  0.1, "C",   "HFPT");
    add(AnimFill,        0.5,  true,  true,  0.1, "C",   "HFP");
    add(AnimBounce,      0.25, true,  true,  0.0, "C",   "F");
    add(AnimDoubleChase, 0.5,  false, true,  0.1, "C",   "HFM");
    add(AnimPairs,       1.0,  false, true,  0.2, "C",   "HFPCU");
    add(AnimHalves,      4.0,  false, true,  0.6, "C",   "PCU");
    add(AnimWave,        0.5,  false, true,  0.6, "C",   "PCAM");
    // drops
    add(AnimEvenOdd,     1.0,  false, true,  0.0, "D",   "HTMFPU");
    add(AnimSnake,       0.25, false, false, 0.0, "D",   "HTF");
    add(AnimTheatre,     0.5,  false, true,  0.0, "D",   "TF");
    add(AnimCenterOut,   0.25, false, false, 0.0, "D",   "HMF");
    add(AnimHalves,      1.0,  false, true,  0.0, "D",   "HTMFPCU");
    add(AnimDoubleChase, 0.25, false, true,  0.0, "D",   "TMF");
    add(AnimRandom,      0.5,  false, true,  0.0, "D",   "TF");
    add(AnimFill,        0.25, true,  true,  0.0, "D",   "HMF");
    add(AnimOutCenter,   0.25, false, true,  0.0, "D",   "TMF");
    add(AnimPairs,       1.0,  false, true,  0.0, "D",   "HTFPU");
    add(AnimGap,         0.25, false, false, 0.0, "D",   "HT");
    add(AnimTresillo,    1.0,  false, true,  0.0, "D",   "HFU");
    add(AnimCollapse,    0.5,  false, true,  0.1, "D",   "TMF");
    add(AnimComet,       0.25, false, true,  0.2, "D",   "HTMF");
    add(AnimQuarters,    1.0,  false, true,  0.0, "D",   "HTMFPC");
    add(AnimRipple,      0.25, false, true,  0.4, "D",   "MPCA");
    add(AnimBreathe,     0.5,  false, true,  0.9, "D",   "A");
    add(AnimZigzag,      0.25, false, true,  0.0, "D",   "TF");
    add(AnimBalance,     0.5,  false, true,  0.5, "D",   "HMPCUA");
    add(AnimHeartbeat,   1.0,  false, true,  0.1, "D",   "U");
    return list;
}

const QVector<AnimEffect> &headEffects()
{
    static QVector<AnimEffect> list;
    if (list.isEmpty() == false)
        return list;
    auto add = [](int type, double step, double soft, const char *part, const char *style)
    {
        list << AnimEffect{ type, step, false, false, soft, parts(part), styles(style) };
    };
    add(AnimNone,      1.0, 0.0, "VCDGB", "HTMFPCUA");
    add(AnimHalves,    4.0, 0.6, "V",     "HTMFPCU");
    add(AnimInOut,     4.0, 0.6, "V",     "HTMFPCU");
    add(AnimCrossfade, 4.0, 1.0, "VB",    "MPCUA");
    add(AnimSpot,      4.0, 0.8, "VB",    "TCUA");
    add(AnimEvenOdd,   2.0, 0.1, "RCG",   "HTMFP");
    add(AnimHalves,    2.0, 0.2, "C",     "HMFPC");
    add(AnimWave,      1.0, 0.6, "CGB",   "MPCUA");
    add(AnimChase,     1.0, 0.1, "G",     "HTF");
    add(AnimInOut,     2.0, 0.2, "G",     "HTMFU");
    add(AnimQuarters,  1.0, 0.1, "GD",    "HTFU");
    add(AnimEvenOdd,   1.0, 0.0, "D",     "HTF");
    add(AnimHalves,    1.0, 0.0, "D",     "HTFMP");
    add(AnimInOut,     1.0, 0.0, "D",     "HTF");
    add(AnimBounce,    0.5, 0.1, "D",     "FTM");
    return list;
}

const QVector<MoveEffect> &moveEffects()
{
    static QVector<MoveEffect> list;
    if (list.isEmpty() == false)
        return list;
    auto add = [](int path, int zone, double beats, double size, const char *part, const char *style)
    {
        list << MoveEffect{ path, zone, beats, size, parts(part), styles(style) };
    };
    // intro and outro: slow and high, or a quiet picture on the stage
    add(PathCurtain,   ZoneStage,    32, 0.7, "I", "HMFPC");
    add(PathWave,      ZoneSky,      32, 0.8, "I", "HTMFU");
    add(PathFlower,    ZoneStage,    32, 0.7, "I", "HMPCA");
    add(PathFan,       ZoneSky,      32, 0.8, "I", "TMFPC");
    add(PathDrift,     ZoneAudience, 64, 0.8, "I", "TMUA");
    add(PathSearch,    ZoneRoom,     32, 0.8, "I", "TFU");
    add(PathLift,      ZoneSky,      32, 0.9, "I", "HTMC");
    add(PathSway,      ZoneAudience, 32, 0.7, "I", "PCUA");
    // verses and bridges
    add(PathWave,      ZoneStage,    16, 0.8, "V", "HFP");
    add(PathSway,      ZoneStage,    16, 0.8, "V", "HPUC");
    add(PathButterfly, ZoneStage,    16, 0.8, "V", "HMPC");
    add(PathCurtain,   ZoneAudience, 16, 0.8, "V", "HTMFP");
    add(PathDrift,     ZoneStage,    32, 0.9, "V", "CUAP");
    add(PathFan,       ZoneAudience, 32, 0.9, "V", "MCPU");
    add(PathPendulum,  ZoneRoom,     16, 0.8, "V", "HTMU");
    add(PathCircles,   ZoneSides,    16, 0.8, "V", "HMPU");
    add(PathPoses,     ZoneSplit,    16, 1.0, "V", "CUTA");
    add(PathSearch,    ZoneRoom,     32, 0.8, "V", "TCF");
    add(PathSway,      ZoneAudience, 32, 0.7, "V", "PCA");
    add(PathRing,      ZoneStage,    32, 0.8, "V", "CA");
    // grooves
    add(PathJump,      ZoneStage,     4, 1.0, "G", "HTF");
    add(PathSway,      ZoneAudience,  8, 0.9, "G", "HMPUA");
    add(PathFan,       ZoneAudience, 16, 0.9, "G", "MPCA");
    add(PathCorners,   ZoneStage,     8, 1.0, "G", "HF");
    add(PathCross,     ZoneAudience,  8, 0.9, "G", "HTMFP");
    add(PathRing,      ZoneStage,     8, 0.9, "G", "HMFP");
    add(PathScissor,   ZoneAudience,  8, 0.9, "G", "HTMFC");
    add(PathPendulum,  ZoneAudience,  8, 0.9, "G", "HTU");
    add(PathTwist,     ZoneRoom,     16, 0.9, "G", "TMF");
    add(PathPoses,     ZoneAudience,  8, 1.0, "G", "HTCU");
    add(PathCircles,   ZoneSplit,     8, 0.9, "G", "HMPU");
    add(PathCurtain,   ZoneSky,       8, 0.8, "G", "HTM");
    add(PathLift,      ZoneAudience, 16, 0.9, "G", "HMPC");
    add(PathWave,      ZoneSides,     8, 0.9, "G", "HMPU");
    add(PathDrift,     ZoneSplit,    32, 0.9, "G", "CUA");
    // choruses
    add(PathCross,     ZoneAudience,  8, 1.0, "C", "HTMFP");
    add(PathWave,      ZoneAudience,  8, 1.0, "C", "HMFPC");
    add(PathRing,      ZoneStage,     8, 1.0, "C", "HFP");
    add(PathButterfly, ZoneAudience,  8, 1.0, "C", "HMPC");
    add(PathFlower,    ZoneStage,     8, 1.0, "C", "HMP");
    add(PathFan,       ZoneAudience, 16, 1.0, "C", "MFPCUA");
    add(PathScissor,   ZoneSplit,     8, 1.0, "C", "HFPC");
    add(PathPoses,     ZoneAudience,  8, 1.0, "C", "CFUP");
    add(PathSway,      ZoneAudience, 16, 0.9, "C", "PCUA");
    add(PathSpiral,    ZoneRoom,      8, 1.0, "C", "HMFP");
    add(PathLift,      ZoneSky,       8, 1.0, "C", "CMP");
    add(PathTwist,     ZoneRoom,      8, 1.0, "C", "TMF");
    add(PathCurtain,   ZoneAudience,  8, 1.0, "C", "TPA");
    // drops
    add(PathJump,      ZoneStage,     2, 1.0, "D", "HTFU");
    add(PathCross,     ZoneStage,     4, 1.0, "D", "HF");
    add(PathWave,      ZoneAudience,  4, 1.0, "D", "HMFPCA");
    add(PathBall,      ZoneStage,     8, 1.0, "D", "HF");
    add(PathFlower,    ZoneAudience,  4, 1.0, "D", "HMFP");
    add(PathCross,     ZoneAudience,  4, 1.0, "D", "HTMFP");
    add(PathRing,      ZoneRoom,      4, 1.0, "D", "MF");
    add(PathScissor,   ZoneAudience,  4, 1.0, "D", "HTMFPC");
    add(PathTwist,     ZoneAudience,  8, 1.0, "D", "TMF");
    add(PathPoses,     ZoneAudience,  4, 1.0, "D", "TFCU");
    add(PathFan,       ZoneAudience,  8, 1.0, "D", "HTMFPCA");
    add(PathSpiral,    ZoneRoom,      8, 1.0, "D", "MF");
    add(PathSearch,    ZoneAudience,  8, 1.0, "D", "TF");
    add(PathCurtain,   ZoneAudience,  4, 1.0, "D", "HTMFUA");
    add(PathPendulum,  ZoneSides,     4, 1.0, "D", "HTU");
    add(PathCircles,   ZoneSplit,     4, 1.0, "D", "HMFP");
    // breakdowns: wide and slow, away from the stage as often as on it
    add(PathBall,      ZoneStage,    32, 0.9, "B", "HFPC");
    add(PathRing,      ZoneStage,    32, 1.0, "B", "HMPA");
    add(PathFlower,    ZoneSky,      32, 1.0, "B", "HMFP");
    add(PathFan,       ZoneAudience, 32, 1.0, "B", "HTMFPCA");
    add(PathDrift,     ZoneRoom,     64, 1.0, "B", "TMUCA");
    add(PathSearch,    ZoneRoom,     48, 0.9, "B", "TMFA");
    add(PathLift,      ZoneSky,      32, 1.0, "B", "HMFPC");
    add(PathSway,      ZoneAudience, 32, 0.9, "B", "PCUA");
    add(PathSpiral,    ZoneSides,    32, 0.9, "B", "HMU");
    return list;
}

bool pixelShowFits(int show, int style)
{
    switch (show)
    {
    case ShowGlitch: case ShowDissolve: return style == StyleDark || style == StyleFestival;
    case ShowTheatre: case ShowWarp: return isClubStyle(style);
    case ShowMeteors: return isClubStyle(style) || style == StylePop;
    case ShowBlocks: return style != StyleCalm && style != StyleConcert && style != StyleMelodic;
    case ShowBurst: return style != StyleCalm && style != StyleUrban;
    case ShowPiston: case ShowSteps: case ShowStack: return style != StyleCalm;
    case ShowFire: case ShowCandles: return style == StyleConcert || style == StyleUrban || style == StyleCalm || style == StylePop
                || (show == ShowFire && style == StyleFestival);
    case ShowCrossing: case ShowScanner: return style != StyleCalm && style != StyleConcert;
    case ShowRipple: case ShowMeter: case ShowStems: return style != StyleCalm;
    case PanelChecker: case PanelSeesaw: return style != StyleCalm && style != StyleConcert;
    case PanelTurn: case PanelRain: return isClubStyle(style) || style == StylePop;
    case PanelHeart: case PanelDrums: case PanelColumns: case PanelPinch: return style != StyleCalm;
    default: return true;
    }
}

} // namespace MusicMode
