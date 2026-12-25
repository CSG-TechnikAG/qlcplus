/*
  Q Light Controller Plus
  mmvisualcatalog.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmvisualcatalog.h"

#include <QStringList>
#include <cmath>

namespace MusicMode
{

static const char *const kPartNames[CatalogPartCount] = {
    "SIL", "INT", "VER", "PRE", "BLDA", "BLDB", "BLDC", "DRP", "CHO", "GRV", "BRK", "BRG", "SOL", "OUT", "UNK" };
static const char *const kInfoNames[InfoCodeCount] = {
    "CLK", "PHR", "BND", "ONS", "NRG", "SEC", "EVT", "WAV", "CUE", "KEY", "STM", "SON", "HKS", "PAT", "ROL", "CHR", "VOC", "GEN",
    "MET", "ART", "LYR", "WRD", "ANN", "MIX", "DFX", "XFD", "LFB", "PIX", "PAL", "POS", "ATM", "OPS", "REQ", "ARC", "VEN" };

QString catalogPartName(int part)
{
    return part >= 0 && part < CatalogPartCount ? QString::fromLatin1(kPartNames[part]) : QString();
}

QString infoNames(InfoMask mask)
{
    QStringList names;
    for (int i = 0; i < InfoCodeCount; i++)
        if (mask & infoBit(i))
            names << QLatin1String(kInfoNames[i]);
    return names.join(' ');
}

/*****************************************************************************
 * The options (4 to 14)
 *****************************************************************************/

/** One row. needs: all of the names, "|A |B": at least one of them. flags: PG MC FL APL BUD.
 *  BLD stands for all three phases of a build, ALL for every part. */
struct Row
{
    const char *id;
    int priority;
    const char *parts;
    int from, to;
    const char *character;
    const char *needs, *likes, *flags, *genres;
    int variants;
    int yearFrom, yearTo;
};

static const Row kScenes[] = {
    // 4.1 calm and atmospheric
    { "VOID", 1, "SIL INT BRK BLDC OUT", 0, 2, "calm cold dark", "", "CLK EVT", "", "TECHNO AMBIENT", 4, 0, 0 },
    { "FLUID", 1, "INT VER BRK OUT", 0, 3, "calm organic round", "", "KEY STM ONS", "", "TRANCE BALLAD AMBIENT RNB_SOUL", 3, 0, 0 },
    { "COSMOS", 1, "INT BRK BRG OUT DRP", 0, 4, "calm cold", "", "CHR SEC", "MC", "TRANCE AMBIENT ORCHESTRAL TECHNO", 4, 0, 0 },
    { "FRACTAL", 1, "BRK INT OUT", 0, 3, "calm", "", "PHR CHR", "PG MC", "AMBIENT TRANCE", 3, 0, 0 },
    { "ORGANIC", 1, "INT VER BRK OUT", 0, 3, "calm warm organic", "", "VOC CHR", "", "BALLAD LATIN_AFRO RNB_SOUL AMBIENT", 4, 0, 0 },
    { "BOKEH", 1, "VER BRK OUT SIL", 0, 2, "calm warm round", "", "ONS VOC KEY", "", "BALLAD RNB_SOUL POP", 3, 0, 0 },
    { "EMBERS", 1, "INT BLDA BRK OUT", 0, 3, "calm warm organic", "", "EVT BND", "", "ROCK BALLAD ORCHESTRAL HARD", 3, 0, 0 },
    { "RAIN", 2, "VER BRK OUT", 1, 3, "calm cold", "", "ONS CHR", "", "HIPHOP RNB_SOUL BALLAD DNB", 3, 0, 0 },
    { "UNDERWATER", 2, "BRK INT", 0, 2, "calm organic cold", "", "BND DFX", "", "AMBIENT TRANCE HOUSE", 3, 0, 0 },
    { "HORIZON", 1, "INT BLD CHO OUT", 0, 3, "calm warm", "", "SEC CHR", "", "BALLAD POP TRANCE", 3, 0, 0 },
    // 4.2 geometric and architectural
    { "GEOMETRY", 1, "GRV DRP BLD", 2, 5, "driving angular cold digital", "", "SON", "PG", "TECHNO HARD ROCK", 3, 0, 0 },
    { "LATTICE", 1, "GRV VER CHO", 2, 4, "angular digital", "", "WAV BND", "PG", "HOUSE POP", 3, 0, 0 },
    { "KALEIDO", 1, "CHO DRP GRV", 2, 5, "driving round", "", "HKS", "PG MC", "PARTY TRANCE POP", 3, 0, 0 },
    { "MONOLITH", 1, "INT BLD BRK DRP", 1, 5, "angular dark", "", "LFB EVT", "", "TECHNO ORCHESTRAL", 3, 0, 0 },
    { "CUBE_FIELD", 1, "GRV DRP CHO", 2, 5, "driving angular digital", "", "BND POS WAV", "PG", "HOUSE EDM TECHNO", 3, 0, 0 },
    { "CRYSTAL", 2, "BRK PRE CHO INT", 1, 4, "cold angular bright", "", "KEY", "", "TRANCE POP ORCHESTRAL", 3, 0, 0 },
    { "VORONOI", 2, "VER GRV BRK", 1, 4, "organic", "", "PAT BND", "", "UNIVERSAL RNB_SOUL LATIN_AFRO", 3, 0, 0 },
    { "CIRCUIT", 2, "GRV VER BLD", 2, 4, "digital angular", "", "STM HKS", "", "TECHNO DNB", 3, 0, 0 },
    { "ORBITALS", 2, "VER GRV BRK", 1, 4, "round", "", "STM HKS BND", "", "HOUSE POP TECHNO", 3, 0, 0 },
    { "SPIRAL", 3, "BLD DRP", 3, 5, "driving", "", "SEC", "PG MC", "TRANCE HARD", 3, 0, 0 },
    // 4.3 motion and speed
    { "TUNNEL", 1, "BLD DRP GRV", 2, 5, "driving cold", "", "SEC LFB", "MC PG", "EDM TECHNO DNB HARD TRANCE", 4, 0, 0 },
    { "WARP", 1, "BLD DRP", 3, 5, "driving cold bright", "", "SEC EVT", "MC", "EDM TRANCE DNB", 3, 0, 0 },
    { "CITY_FLY", 2, "GRV DRP CHO", 2, 5, "driving digital", "", "WAV", "MC", "DNB HOUSE HIPHOP POP", 3, 0, 0 },
    { "CANYON", 3, "BLD DRP OUT", 2, 5, "driving organic", "", "EVT", "MC", "TRANCE TECHNO ROCK", 3, 0, 0 },
    // 4.4 energy and celebration
    { "PARTICLES", 1, "DRP CHO GRV VER PRE BLD INT OUT BRG", 1, 5, "driving organic", "", "STM", "", "UNIVERSAL", 4, 0, 0 },
    { "LIQUID", 1, "VER CHO GRV", 1, 4, "round warm", "", "VOC CHR BND", "", "POP HOUSE RNB_SOUL HIPHOP", 3, 0, 0 },
    { "FIREWORKS", 1, "DRP CHO", 3, 5, "driving warm bright", "", "EVT", "FL BUD", "PARTY POP EDM", 3, 0, 0 },
    { "LIGHTNING_ARC", 2, "BLD DRP", 3, 5, "driving angular cold", "", "LFB SON", "FL", "HARD BASS ROCK", 3, 0, 0 },
    { "PLASMA", 1, "GRV CHO", 1, 4, "round warm bright", "", "BND", "APL", "PARTY TRANCE", 3, 0, 0 },
    { "FIRE", 2, "DRP CHO BLD", 3, 5, "driving warm", "", "BND CHR", "APL FL", "ROCK HARD HIPHOP LATIN_AFRO", 3, 0, 0 },
    { "DISCO_BALL", 1, "GRV CHO", 2, 4, "warm round", "", "LFB", "PG", "HOUSE PARTY POP", 3, 0, 0 },
    { "LASER_SIM", 2, "BLD DRP GRV", 3, 5, "driving angular cold", "", "ATM SEC", "PG MC", "EDM TRANCE TECHNO HARD", 3, 0, 0 },
    // 4.5 digital and raw
    { "GLITCH", 1, "DRP GRV", 3, 5, "driving angular digital", "", "CHR SON", "FL", "BASS HIPHOP HARD DNB", 3, 0, 0 },
    { "ASCII", 2, "GRV VER", 1, 4, "digital", "", "MET LYR", "PG", "TECHNO HIPHOP", 3, 0, 0 },
    { "DATA_STREAM", 3, "GRV BLD", 2, 4, "digital cold", "", "BND GEN MET", "PG", "TECHNO", 3, 0, 0 },
    // 4.6 retro and era
    { "SYNTHWAVE", 1, "GRV CHO VER", 2, 4, "warm digital", "", "MET", "PG", "POP HOUSE", 3, 1980, 1989 },
    { "DANCE_FLOOR", 2, "GRV CHO", 2, 4, "warm driving", "", "PIX POS", "PG", "HOUSE PARTY POP", 3, 0, 0 },
    { "OIL_LIGHTS", 2, "VER CHO SOL", 1, 4, "organic warm", "", "MET", "APL", "ROCK PARTY", 3, 1, 1979 },
    // 4.7 music made visible
    { "SPECTRUM", 1, "DRP CHO GRV VER", 1, 4, "digital", "|BND |MIX", "", "PG BUD", "PARTY", 3, 0, 0 },
    { "WAVEFORM", 1, "GRV BLD SIL", 1, 4, "digital", "WAV", "CLK", "", "UNIVERSAL", 3, 0, 0 },
    { "RIDGELINE", 2, "BRK VER INT", 1, 3, "calm cold", "|BND |WAV", "WAV", "PG", "TECHNO AMBIENT", 3, 0, 0 },
    { "PAD_GRID", 2, "GRV DRP", 2, 4, "digital driving", "|ONS |SON", "SON", "PG", "HOUSE HIPHOP TECHNO", 3, 0, 0 },
    { "PIANO_ROLL", 2, "CHO DRP SOL", 2, 4, "round", "HKS", "HKS", "", "TRANCE POP HOUSE", 3, 0, 0 },
    { "STEM_ORBS", 2, "VER GRV BRK", 1, 4, "round", "STM", "SON", "", "UNIVERSAL", 3, 0, 0 },
    { "OSCILLOSCOPE", 3, "BRK VER INT", 1, 3, "digital cold", "", "PHR BND", "PG", "TECHNO AMBIENT", 3, 0, 0 },
    // 4.8 room and rig
    { "RIG_ECHO", 1, "DRP CHO GRV SOL", 2, 5, "driving", "LFB", "LFB", "", "TECHNO EDM HARD ROCK", 3, 0, 0 },
    { "BEAM_CATHEDRAL", 2, "BRK BLDA INT", 1, 3, "calm cold", "", "LFB ATM", "", "TRANCE ORCHESTRAL TECHNO", 3, 0, 0 },
    // 4.9 typography and graphics
    { "TYPO_SCENE", 1, "ALL", 1, 4, "", "|LYR |MET |OPS", "WRD", "", "POP PARTY", 3, 0, 0 },
    { "LOGO_SCENE", 2, "SIL INT DRP OUT", 0, 4, "", "OPS", "", "", "", 3, 0, 0 },
    { "POSTER", 2, "INT OUT SIL", 0, 3, "", "MET", "", "", "POP ROCK HIPHOP", 3, 0, 0 },
};

static const Row kHooks[] = {
    { "PULSE", 1, "ALL", 1, 5, "", "", "SON", "", "", 1, 0, 0 },
    { "HIT", 1, "ALL", 3, 5, "", "", "EVT", "FL", "", 1, 0, 0 },
    { "SHOCKWAVE", 1, "ALL", 3, 5, "", "", "POS", "", "", 1, 0, 0 },
    { "SPARKLE", 1, "ALL", 1, 5, "", "", "SON", "", "", 1, 0, 0 },
    { "FREEZE", 1, "ALL", 2, 5, "", "", "", "", "HIPHOP", 1, 0, 0 },
    { "BURST", 1, "ALL", 3, 5, "", "", "", "", "BASS", 1, 0, 0 },
    { "ZOOM_PUNCH", 1, "ALL", 4, 5, "", "", "", "MC", "HIPHOP HARD", 1, 0, 0 },
    { "BOUNCE", 1, "VER CHO GRV", 2, 4, "", "", "CHR", "", "", 1, 0, 0 },
    { "COLOR_POP", 1, "ALL", 2, 5, "", "", "", "FL", "", 1, 0, 0 },
    { "SLICE", 1, "ALL", 3, 5, "", "", "SON", "", "BASS HIPHOP HARD", 1, 0, 0 },
    { "EDGE_FLASH", 1, "ALL", 3, 5, "", "", "LFB", "FL", "", 1, 0, 0 },
    { "RIPPLE", 2, "ALL", 1, 4, "", "", "SON", "", "", 1, 0, 0 },
    { "SPLIT", 2, "ALL", 4, 5, "", "", "XFD", "", "", 1, 0, 0 },
    { "GAP", 2, "ALL", 3, 5, "", "", "EVT", "FL", "", 1, 0, 0 },
    { "STAMP", 2, "ALL", 2, 5, "", "", "HKS", "", "", 1, 0, 0 },
};

static const Row kCameras[] = {
    { "STATIC", 1, "ALL", 0, 5, "calm", "", "", "", "", 1, 0, 0 },
    { "DRIFT", 1, "SIL INT BRK VER UNK", 0, 2, "calm", "", "", "", "", 1, 0, 0 },
    { "DOLLY", 1, "BLD DRP GRV", 2, 5, "driving", "CLK", "", "MC", "", 1, 0, 0 },
    { "ORBIT", 1, "CHO GRV", 2, 5, "driving", "CLK", "", "MC", "", 1, 0, 0 },
    { "CRANE", 1, "PRE OUT CHO", 1, 5, "", "", "EVT", "", "", 1, 0, 0 },
    { "PUSH_IN", 1, "BLD PRE INT", 0, 5, "", "", "SEC", "", "", 1, 0, 0 },
    { "PULL_BACK", 1, "BRK OUT", 0, 5, "calm", "", "", "", "", 1, 0, 0 },
    { "SNAP", 1, "DRP", 3, 5, "driving angular", "CLK", "", "", "", 1, 0, 0 },
    { "SHAKE", 1, "DRP", 5, 5, "driving", "", "EVT", "MC", "", 1, 0, 0 },
    { "TRACK", 1, "VER GRV UNK", 1, 5, "", "", "PHR", "MC", "", 1, 0, 0 },
    { "ARC", 1, "CHO GRV VER BRG", 1, 5, "", "PHR", "", "MC", "", 1, 0, 0 },
    { "TILT", 1, "INT OUT BRG", 0, 3, "calm", "", "EVT", "", "", 1, 0, 0 },
    { "ZOOM_2D", 1, "ALL", 1, 5, "", "", "SEC", "MC", "", 1, 0, 0 },
    { "BREATHE", 1, "BRK SIL INT VER OUT", 0, 3, "calm round", "", "PHR CHR", "", "BALLAD AMBIENT", 1, 0, 0 },
    { "BEAT_STEP", 1, "GRV DRP UNK", 2, 5, "driving angular", "CLK", "", "", "TECHNO HOUSE", 1, 0, 0 },
    { "HANDHELD", 2, "VER SOL CHO", 1, 5, "organic", "", "CHR", "", "ROCK BALLAD", 1, 0, 0 },
    { "FOLLOW", 2, "SOL CHO", 2, 5, "", "|HKS |STM", "HKS", "MC", "", 1, 0, 0 },
    { "FLY_THROUGH", 2, "GRV DRP", 2, 5, "driving", "CLK", "", "MC", "", 1, 0, 0 },
    { "REVEAL_RISE", 2, "PRE INT", 0, 4, "", "", "EVT", "", "", 1, 0, 0 },
    { "DOLLY_ZOOM", 2, "BLDC BLDB", 3, 5, "driving", "EVT", "", "MC BUD", "", 1, 0, 0 },
    { "RACK_FOCUS", 2, "VER BRK", 1, 3, "calm", "VOC", "STM", "", "", 1, 0, 0 },
    { "TOP_DOWN", 2, "GRV", 2, 5, "", "", "", "", "", 1, 0, 0 },
    { "SPIRAL_IN", 3, "BLDB", 3, 4, "driving", "SEC", "", "MC", "", 1, 0, 0 },
    { "ROLL", 3, "DRP GRV", 3, 4, "", "", "", "MC", "TRANCE", 1, 0, 0 },
    { "WHIP_PAN", 3, "GRV DRP", 4, 4, "driving", "PHR", "", "MC", "", 1, 0, 0 },
};

static const Row kEffects[] = {
    { "GRADE", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "BLOOM", 1, "ALL", 1, 5, "", "", "", "APL", "", 1, 0, 0 },
    { "FEEDBACK", 1, "SIL BRK OUT INT", 0, 4, "calm", "", "DFX", "", "TRANCE AMBIENT", 1, 0, 0 },
    { "CHROMA", 1, "DRP CHO GRV BLDB", 4, 5, "driving digital", "", "EVT SON", "", "", 1, 0, 0 },
    { "MIRROR", 1, "CHO DRP GRV", 3, 5, "", "", "POS", "PG", "PARTY", 1, 0, 0 },
    { "PIXELATE", 1, "GRV DRP", 1, 5, "digital angular", "", "DFX", "", "BASS", 1, 1980, 1989 },
    { "GRAIN", 1, "INT VER SOL GRV BRK CHO", 1, 5, "organic warm", "", "MET", "", "ROCK", 1, 1, 1979 },
    { "VIGNETTE", 1, "PRE BLD OUT VER", 0, 5, "dark", "", "SEC", "", "", 1, 0, 0 },
    { "ZOOM_BLUR", 1, "DRP BLDB", 4, 5, "driving", "", "EVT", "MC", "", 1, 0, 0 },
    { "EDGE", 1, "GRV DRP BLDA", 3, 5, "angular digital", "", "DFX", "", "TECHNO", 1, 0, 0 },
    { "DEFOCUS", 1, "BRK SIL", 0, 3, "calm round", "", "DFX", "", "BALLAD AMBIENT", 1, 0, 0 },
    { "THIN", 1, "", 0, 5, "", "DFX", "", "", "", 1, 0, 0 },
    { "STUTTER", 1, "", 0, 5, "", "DFX", "", "", "", 1, 0, 0 },
    { "TIME_STRETCH", 1, "", 0, 5, "", "DFX", "", "", "", 1, 0, 0 },
    { "INVERT", 1, "DRP", 5, 5, "driving", "", "", "FL BUD", "HARD", 1, 0, 0 },
    { "POSTERIZE", 1, "GRV VER", 1, 5, "dark angular digital", "", "CHR", "", "HIPHOP", 1, 0, 0 },
    { "DUOTONE", 1, "VER GRV BRG", 1, 5, "cold dark", "", "CHR", "", "TECHNO", 1, 0, 0 },
    { "KALEIDO_FX", 1, "CHO DRP", 3, 5, "round driving", "CLK", "", "PG MC", "PARTY EDM", 1, 0, 0 },
    { "POLAR_WARP", 1, "BLDA BLDB", 2, 5, "", "", "SEC", "MC", "TRANCE", 1, 0, 0 },
    { "WAVE_WARP", 1, "GRV BRK", 1, 4, "round organic", "", "DFX BND", "", "HOUSE LATIN_AFRO", 1, 0, 0 },
    { "LIGHT_LEAK", 1, "CHO SOL VER OUT", 1, 4, "warm bright", "", "CHR MET", "APL", "BALLAD POP ROCK", 1, 1, 1999 },
    { "GOD_RAYS", 1, "BRK BLDA PRE CHO", 1, 4, "calm bright", "", "ATM", "", "TRANCE ORCHESTRAL", 1, 0, 0 },
    { "MOTION_BLUR", 1, "DRP GRV", 3, 5, "driving", "", "", "", "DNB", 1, 0, 0 },
    { "COLOR_CYCLE", 1, "CHO GRV", 2, 5, "", "", "EVT", "", "PARTY POP", 1, 0, 0 },
    { "LETTERBOX", 1, "INT BRG OUT BRK", 0, 3, "calm", "", "", "", "ORCHESTRAL BALLAD", 1, 0, 0 },
    { "IRIS", 1, "BLDB BLDC", 2, 5, "", "SEC", "EVT", "", "", 1, 0, 0 },
    { "HALFTONE", 2, "GRV CHO VER", 1, 4, "digital", "", "MET", "PG", "POP", 1, 1, 1999 },
    { "DITHER", 2, "GRV VER", 1, 4, "digital", "", "DFX", "PG", "", 1, 0, 0 },
    { "SCANLINES", 2, "GRV VER CHO", 1, 4, "digital", "|MET |DFX", "MET", "PG", "", 1, 1980, 1999 },
    { "CRT", 2, "GRV VER CHO", 1, 4, "digital", "MET", "MET", "PG", "", 1, 1980, 1999 },
    { "VHS", 2, "GRV VER CHO", 1, 4, "digital", "MET", "MET", "", "HIPHOP ROCK", 1, 1980, 1999 },
    { "SLIT_SCAN", 2, "BRK", 0, 3, "calm", "", "", "", "AMBIENT TECHNO", 1, 0, 0 },
    { "DATAMOSH", 2, "", 3, 5, "digital", "", "XFD", "", "BASS HIPHOP", 1, 0, 0 },
    { "PIXEL_SORT", 2, "DRP", 4, 5, "digital angular driving", "", "SON CHR", "", "BASS HARD", 1, 0, 0 },
    { "FISHEYE", 2, "DRP GRV VER", 2, 5, "round", "", "SON", "MC", "HIPHOP BASS", 1, 0, 0 },
    { "HEAT_HAZE", 2, "DRP CHO GRV VER", 1, 5, "warm organic", "", "MET", "", "LATIN_AFRO", 1, 0, 0 },
    { "LENS_FLARE", 2, "CHO", 2, 5, "bright", "", "LFB", "APL", "TRANCE", 1, 0, 0 },
    { "DEPTH_BLUR", 2, "VER", 1, 3, "calm", "", "VOC", "", "BALLAD RNB_SOUL", 1, 0, 0 },
    { "TILE", 2, "GRV", 2, 5, "digital", "CLK", "", "PG", "PARTY", 1, 0, 0 },
    { "SOLARIZE", 3, "DRP", 5, 5, "driving", "", "", "FL BUD", "", 1, 0, 0 },
};

static const Row kTransitions[] = {
    { "CUT", 1, "ALL", 1, 5, "driving angular", "CLK", "XFD", "", "", 1, 0, 0 },
    { "DISSOLVE", 1, "ALL", 0, 5, "calm", "", "XFD", "", "BALLAD AMBIENT", 1, 0, 0 },
    { "BLACK_DIP", 1, "BLDC DRP SIL INT", 0, 5, "dark", "", "LFB", "", "TECHNO", 1, 0, 0 },
    { "FLASH_CUT", 1, "DRP", 5, 5, "driving bright", "EVT", "", "FL BUD", "EDM HARD", 1, 0, 0 },
    { "WIPE_FIELD", 1, "DRP CHO", 2, 5, "", "", "POS LFB", "", "", 1, 0, 0 },
    { "ZOOM_THROUGH", 1, "DRP CHO", 2, 5, "driving", "", "XFD", "MC", "TRANCE EDM", 1, 0, 0 },
    { "MORPH", 1, "ALL", 0, 5, "", "", "PAT", "", "", 1, 0, 0 },
    { "GLITCH_CUT", 1, "GRV DRP VER CHO", 3, 5, "digital angular", "", "XFD", "BUD", "BASS HIPHOP HARD", 1, 0, 0 },
    { "LUMA_WIPE", 1, "PRE GRV VER CHO UNK", 0, 4, "", "", "MIX XFD", "", "HOUSE", 1, 0, 0 },
    { "IRIS_WIPE", 1, "DRP INT", 0, 5, "round", "", "SEC", "", "TRANCE ORCHESTRAL", 1, 0, 0 },
    { "PUSH", 1, "GRV", 2, 5, "", "", "XFD MIX", "MC", "HOUSE LATIN_AFRO DNB", 1, 0, 0 },
    { "DISINTEGRATE", 1, "BRK OUT", 0, 5, "organic", "", "", "", "", 1, 0, 0 },
    { "INK_REVEAL", 1, "BRK VER INT OUT", 0, 3, "calm organic round", "", "", "", "BALLAD RNB_SOUL", 1, 0, 0 },
    { "LIGHT_SWEEP", 1, "CHO", 2, 5, "bright", "LFB", "", "FL", "POP PARTY", 1, 0, 0 },
    { "ECHO_FADE", 1, "BRK OUT SIL", 0, 5, "calm", "", "XFD DFX", "", "", 1, 0, 0 },
    { "SLIDE", 2, "PRE VER BRG", 1, 4, "", "", "", "MC", "", 1, 0, 0 },
    { "SHATTER", 2, "DRP", 3, 5, "driving angular", "", "EVT XFD", "", "HARD ROCK EDM BASS", 1, 0, 0 },
    { "PIXEL_DISSOLVE", 2, "GRV", 1, 5, "digital", "", "", "", "", 1, 1980, 1999 },
    { "MATCH_CUT", 2, "CHO VER GRV", 1, 5, "", "PHR", "", "", "POP", 1, 0, 0 },
    { "FREEZE_CUT", 2, "GRV VER DRP CHO", 2, 5, "", "", "EVT DFX", "", "HIPHOP", 1, 0, 0 },
    { "BEAT_SWAP", 2, "CHO DRP", 4, 5, "driving", "EVT", "", "FL", "PARTY", 1, 0, 0 },
    { "WHIP", 2, "GRV", 4, 4, "driving", "", "", "MC", "DNB", 1, 0, 0 },
    { "BLINDS", 2, "GRV CHO VER", 1, 4, "digital", "MET", "", "PG", "", 1, 1, 1999 },
    { "SPIN", 3, "DRP GRV", 4, 4, "round driving", "", "", "MC", "TRANCE", 1, 0, 0 },
    { "FADE_WHITE", 3, "DRP", 4, 5, "bright", "OPS", "", "FL BUD", "", 1, 0, 0 },
};

static const Row kCompositions[] = {
    { "CENTER_SUBJECT", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "FULL_BLEED", 1, "GRV DRP", 1, 5, "", "", "VEN", "", "", 1, 0, 0 },
    { "HORIZON_SPLIT", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "SYMMETRY_2", 1, "CHO GRV DRP", 1, 5, "", "", "POS", "", "", 1, 0, 0 },
    { "SYMMETRY_N", 1, "CHO DRP", 2, 5, "", "", "", "", "PARTY", 1, 0, 0 },
    { "RULE_OF_THIRDS", 1, "VER BRK", 0, 3, "calm", "", "", "", "BALLAD", 1, 0, 0 },
    { "LOWER_FIELD", 1, "ALL", 0, 5, "", "|LYR |OPS", "", "", "", 1, 0, 0 },
    { "DIPTYCH", 1, "ALL", 0, 5, "", "XFD", "MIX", "", "", 1, 0, 0 },
    { "TRIPTYCH", 2, "CHO", 2, 5, "", "", "VEN", "", "", 1, 0, 0 },
    { "FRAME_IN_FRAME", 2, "INT OUT SIL", 0, 3, "", "|MET |REQ |OPS", "", "", "", 1, 0, 0 },
};

static const Row kTreatments[] = {
    { "FULL_PALETTE", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "MONO_P1", 1, "ALL", 0, 5, "dark cold", "", "CHR", "", "TECHNO", 1, 0, 0 },
    { "DUO", 1, "ALL", 0, 5, "driving angular", "", "CHR", "", "HARD BASS", 1, 0, 0 },
    { "ACCENT_ON_BLACK", 1, "DRP GRV", 4, 5, "driving dark angular", "", "", "", "TECHNO HARD", 1, 0, 0 },
    { "WARM_SHIFT", 1, "ALL", 0, 5, "warm", "", "CHR", "", "BALLAD RNB_SOUL LATIN_AFRO", 1, 0, 0 },
    { "COLD_SHIFT", 1, "ALL", 0, 5, "cold", "", "CHR", "", "TECHNO TRANCE", 1, 0, 0 },
    { "LIGHT_MATCH_STRICT", 1, "ALL", 0, 5, "", "LFB", "LFB", "", "", 1, 0, 0 },
    { "HARMONIC_KEY", 1, "ALL", 0, 5, "", "KEY", "", "", "", 1, 0, 0 },
    { "RAINBOW_CYCLE", 1, "CHO DRP GRV", 2, 5, "bright", "", "", "", "PARTY", 1, 0, 0 },
    { "BLACK_WHITE", 2, "BRG BRK INT", 0, 3, "calm", "", "", "", "ORCHESTRAL ROCK", 1, 0, 0 },
    { "PASTEL", 2, "ALL", 1, 4, "bright", "MET", "", "", "POP", 1, 1980, 1989 },
    { "ARTWORK_TINT", 2, "ALL", 0, 5, "", "ART", "ART", "", "", 1, 0, 0 },
};

static const Row kBindings[] = {
    { "KICK_PUMP", 1, "DRP GRV CHO BLDB", 1, 5, "driving", "|ONS |CLK |SON", "SON", "", "HOUSE TECHNO EDM TRANCE HARD PARTY", 1, 0, 0 },
    { "SNARE_SNAP", 1, "DRP GRV CHO VER", 2, 5, "angular", "|ONS |SON", "SON", "", "HIPHOP BASS ROCK DNB", 1, 0, 0 },
    { "HAT_SHIMMER", 1, "ALL", 1, 5, "", "|ONS |SON", "SON", "", "HOUSE TECHNO", 1, 0, 0 },
    { "OFFBEAT_BOUNCE", 1, "GRV CHO DRP VER", 1, 4, "", "CLK", "CHR", "", "HOUSE LATIN_AFRO", 1, 0, 0 },
    { "BASS_SWELL", 1, "ALL", 1, 5, "", "|BND |STM", "STM", "", "", 1, 0, 0 },
    { "SUB_RUMBLE", 1, "DRP GRV", 3, 5, "driving", "|BND |STM", "STM", "", "BASS HARD", 1, 0, 0 },
    { "VOCAL_GLOW", 1, "VER CHO PRE BRK BRG", 0, 4, "", "VOC", "STM", "", "", 1, 0, 0 },
    { "MELODY_TRACE", 2, "CHO SOL DRP", 1, 4, "", "HKS", "HKS", "", "TRANCE", 1, 0, 0 },
    { "GROOVE_SWAY", 1, "VER CHO GRV", 1, 4, "round", "CLK", "CHR", "", "LATIN_AFRO RNB_SOUL POP", 1, 0, 0 },
    { "HALF_TIME_FLOAT", 1, "ALL", 0, 5, "calm", "CLK", "CHR", "", "HIPHOP BASS BALLAD", 1, 0, 0 },
    { "DOUBLE_TIME_RUSH", 1, "DRP", 4, 5, "driving", "CLK", "", "", "DNB HARD", 1, 0, 0 },
    { "PHRASE_EVOLVE", 1, "GRV VER DRP BRK", 0, 5, "", "PHR", "PAT", "", "TECHNO", 1, 0, 0 },
    { "BUILD_ACCEL", 1, "BLD PRE", 0, 5, "driving", "|SEC |NRG", "EVT", "", "", 1, 0, 0 },
    { "AROUSAL_BREATH", 2, "ALL", 0, 5, "", "CHR", "", "", "", 1, 0, 0 },
    { "LOUDNESS_SCALE", 1, "ALL", 0, 5, "", "|BND |NRG", "", "", "", 1, 0, 0 },
    { "STEM_ZONES", 2, "ALL", 1, 5, "", "STM", "SON", "", "", 1, 0, 0 },
    { "PERC_SCATTER", 2, "GRV CHO DRP VER", 1, 4, "", "SON", "", "", "LATIN_AFRO HOUSE", 1, 0, 0 },
};

static const Row kDistributions[] = {
    { "CLONE", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "SPAN", 1, "ALL", 0, 5, "", "POS", "", "", "", 1, 0, 0 },
    { "ROLE_SPLIT", 1, "ALL", 0, 5, "", "VEN", "", "", "", 1, 0, 0 },
    { "MIRROR", 1, "ALL", 0, 5, "", "POS", "", "", "", 1, 0, 0 },
    { "SPATIAL", 1, "ALL", 0, 5, "", "POS", "", "", "", 1, 0, 0 },
    { "DECK_SPLIT", 1, "ALL", 0, 5, "", "XFD MIX", "", "", "", 1, 0, 0 },
    { "HERO_SURFACE", 1, "ALL", 1, 2, "calm", "", "", "", "", 1, 0, 0 },
    { "CHASE", 2, "ALL", 3, 5, "driving", "CLK", "", "", "", 1, 0, 0 },
    { "DISTANCE_DELAY", 2, "ALL", 2, 5, "", "POS", "", "", "", 1, 0, 0 },
    { "MULTI_CAMERA", 2, "ALL", 2, 5, "", "", "", "", "", 1, 0, 0 },
};

static const Row kTexts[] = {
    { "LINE", 1, "VER PRE BRK BRG CHO INT OUT UNK", 0, 4, "calm", "LYR", "", "", "BALLAD TRANCE ROCK RNB_SOUL", 1, 0, 0 },
    { "KINETIC", 1, "VER PRE CHO", 1, 4, "driving", "LYR", "WRD", "", "POP HIPHOP LATIN_AFRO DNB", 1, 0, 0 },
    { "HOOK", 1, "CHO DRP", 2, 5, "driving", "LYR |HKS |PAT |ANN", "", "", "EDM POP PARTY", 1, 0, 0 },
    { "SUBTLE", 1, "ALL", 0, 5, "calm", "LYR", "", "", "HOUSE TECHNO TRANCE", 1, 0, 0 },
    { "KARAOKE", 1, "VER PRE CHO BRG", 1, 4, "", "LYR WRD", "WRD", "", "PARTY POP", 1, 0, 0 },
    { "BIG_WORD", 1, "CHO DRP", 3, 4, "driving", "LYR WRD", "WRD", "", "POP PARTY HIPHOP", 1, 0, 0 },
    { "STACK", 1, "VER", 0, 3, "calm", "LYR", "", "", "BALLAD RNB_SOUL", 1, 0, 0 },
    { "SCATTER", 2, "BRK BRG", 0, 3, "calm organic", "LYR", "", "", "", 1, 0, 0 },
    { "TYPEWRITER", 2, "VER", 1, 3, "digital", "LYR", "", "", "HIPHOP", 1, 0, 0 },
    { "WAVE_TEXT", 2, "CHO GRV", 1, 4, "round", "LYR CLK", "", "", "PARTY LATIN_AFRO POP", 1, 0, 0 },
    { "OUTLINE", 2, "ALL", 1, 2, "", "LYR", "", "", "", 1, 0, 0 },
    { "SPATIAL_TEXT", 2, "CHO", 1, 5, "", "LYR POS", "", "", "", 1, 0, 0 },
    { "CALL_RESPONSE", 2, "VER CHO", 1, 4, "", "LYR", "", "", "POP RNB_SOUL HIPHOP", 1, 0, 0 },
    { "ECHO_WORDS", 3, "BRK OUT", 0, 4, "", "LYR DFX", "", "", "", 1, 0, 0 },
    { "MINIMAL_LOWER", 1, "ALL", 0, 3, "digital", "MET", "", "", "TECHNO HOUSE", 1, 0, 0 },
    { "CENTER_CARD", 1, "ALL", 0, 3, "", "MET", "", "", "POP ROCK", 1, 0, 0 },
    { "BOLD_STAMP", 1, "ALL", 0, 3, "driving angular", "MET", "", "", "HIPHOP HARD EDM BASS", 1, 0, 0 },
    { "SPLIT_FLAP", 2, "ALL", 0, 3, "", "MET", "", "", "ROCK", 1, 1, 1999 },
    { "NEON_SIGN", 2, "ALL", 0, 3, "warm", "MET", "", "", "HOUSE PARTY", 1, 1980, 1989 },
    { "VINYL_LABEL", 2, "ALL", 0, 3, "warm round", "MET", "", "", "RNB_SOUL HOUSE", 1, 1, 1999 },
    { "NAME_CARD", 1, "ALL", 0, 5, "", "OPS", "", "", "", 1, 0, 0 },
    { "MESSAGE_CARD", 1, "ALL", 0, 3, "", "OPS", "", "", "", 1, 0, 0 },
    { "MESSAGE_TICKER", 1, "ALL", 0, 2, "", "OPS", "", "", "", 1, 0, 0 },
    { "COUNTDOWN_NUMERALS", 1, "ALL", 0, 5, "", "OPS", "", "", "", 1, 0, 0 },
    { "CLOCK", 2, "ALL", 0, 2, "calm", "ARC", "", "", "", 1, 0, 0 },
    { "SCHEDULE_CARD", 1, "ALL", 0, 3, "", "OPS", "", "", "", 1, 0, 0 },
    { "REQUEST_CARD", 2, "ALL", 0, 3, "", "REQ", "", "", "", 1, 0, 0 },
    { "REQUEST_INVITE", 2, "ALL", 0, 2, "", "OPS", "", "", "", 1, 0, 0 },
    { "LOGO_IDLE", 1, "SIL", 0, 2, "", "OPS", "", "", "", 1, 0, 0 },
    { "LOGO_BUG", 1, "ALL", 0, 5, "", "OPS", "", "", "", 1, 0, 0 },
    { "LOGO_STING", 1, "DRP", 3, 5, "", "OPS", "", "BUD", "", 1, 0, 0 },
    { "LOGO_BUILD", 2, "INT BLDA", 0, 3, "", "OPS", "", "", "", 1, 0, 0 },
    { "LOGO_PARTICLES", 2, "DRP OUT", 0, 5, "", "OPS", "", "", "", 1, 0, 0 },
};

static const Row kLooks[] = {
    { "TECHNO_TUNNEL", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 }, { "STROBE_STORM", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "TEASE", 1, "ALL", 0, 5, "", "ROL", "", "", "", 1, 0, 0 }, { "CELEBRATION", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "SINGALONG", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 }, { "VOCAL_FOCUS", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "PUNT", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 }, { "IDLE_CARD", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "LIGHTNING", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 }, { "RETRO_DISCO", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "HOUSE_LIGHTS", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 }, { "CUT_BLACK", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "STOPPED", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 }, { "PAUSED", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "GATHER", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 }, { "ENTRY", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    { "CROWN", 1, "ALL", 0, 5, "", "", "", "", "", 1, 0, 0 },
    // 14.2
    { "WARMUP", 1, "ALL", 0, 2, "calm", "|ARC |MET", "", "", "", 1, 0, 0 },
    { "PEAK_TIME", 1, "ALL", 4, 5, "driving", "|ARC |MET", "", "", "", 1, 0, 0 },
    { "AFTERHOURS", 1, "ALL", 0, 5, "calm dark", "|ARC |MET", "", "", "TECHNO HOUSE", 1, 0, 0 },
    { "SUNRISE", 1, "ALL", 0, 4, "calm warm", "|ARC |OPS", "", "", "", 1, 0, 0 },
    { "CLOSING", 1, "SIL OUT", 0, 2, "calm", "|OPS |ARC", "", "", "", 1, 0, 0 },
    { "KEY_CHANGE_LIFT", 1, "ALL", 2, 5, "", "EVT", "", "", "", 1, 0, 0 },
    { "DOUBLE_DROP", 1, "DRP", 4, 5, "", "XFD", "", "", "EDM", 1, 0, 0 },
    { "SOLO_SPOT", 1, "SOL", 1, 5, "", "|EVT |SEC", "HKS STM", "", "ROCK", 1, 0, 0 },
    { "RAP_VERSE", 1, "VER", 1, 5, "", "GEN SEC VOC", "", "", "HIPHOP", 1, 0, 0 },
    { "BASS_WOBBLE", 1, "DRP", 3, 5, "", "GEN", "", "", "BASS", 1, 0, 0 },
    { "HARD_KICK_WALL", 1, "DRP GRV", 4, 5, "", "GEN", "", "", "HARD", 1, 0, 0 },
    { "BREAKDOWN_CATHEDRAL", 2, "BRK", 1, 2, "calm", "SEC", "", "", "TRANCE TECHNO ORCHESTRAL", 1, 0, 0 },
    { "ACID_LINES", 2, "GRV DRP CHO VER", 2, 5, "", "MET", "", "", "HOUSE TECHNO PARTY", 1, 1987, 1999 },
    { "LATIN_SWAY", 1, "ALL", 0, 5, "warm", "GEN", "", "", "LATIN_AFRO", 1, 0, 0 },
    { "KARAOKE_NIGHT", 1, "ALL", 0, 5, "", "LYR WRD", "", "", "PARTY POP", 1, 0, 0 },
    { "SLOW_DANCE", 1, "ALL", 0, 3, "calm warm", "", "", "", "BALLAD", 1, 0, 0 },
    { "ROCK_STAGE", 2, "CHO SOL", 2, 5, "", "GEN SEC", "", "", "ROCK", 1, 0, 0 },
    { "LOUNGE", 1, "ALL", 0, 2, "calm warm", "VEN", "MET", "", "AMBIENT", 1, 0, 0 },
    { "VINTAGE_FILM", 2, "VER CHO BRG SOL INT OUT GRV", 0, 4, "warm", "MET", "", "", "POP ROCK RNB_SOUL PARTY", 1, 1, 1979 },
    { "EIGHTIES", 2, "VER CHO GRV PRE", 1, 4, "", "MET", "", "", "POP PARTY ROCK", 1, 1980, 1989 },
    { "Y2K_POP", 2, "VER CHO GRV PRE", 1, 4, "", "MET", "", "", "POP RNB_SOUL HIPHOP PARTY", 1, 2000, 2009 },
    { "BIRTHDAY", 1, "ALL", 0, 5, "warm", "OPS", "", "", "", 1, 0, 0 },
    { "WEDDING", 1, "ALL", 0, 5, "warm calm", "OPS", "", "", "", 1, 0, 0 },
    { "NEW_YEAR", 1, "ALL", 0, 5, "", "OPS", "", "", "", 1, 0, 0 },
};

/*****************************************************************************
 * Pools per section (16), P1 first
 *****************************************************************************/

struct Pool { const char *scenes, *cameras, *hooks, *effects, *transitions, *texts; };
static const Pool kParts[CatalogPartCount] = {
    /* SIL */ { "VOID LOGO_SCENE POSTER BOKEH", "STATIC DRIFT", "", "GRADE FEEDBACK", "DISSOLVE ECHO_FADE",
                "LOGO_IDLE SCHEDULE_CARD REQUEST_INVITE CLOCK" },
    /* INT */ { "VOID HORIZON EMBERS COSMOS ORGANIC MONOLITH FLUID POSTER BEAM_CATHEDRAL", "DRIFT TILT REVEAL_RISE PUSH_IN",
                "PULSE SPARKLE", "BLOOM LETTERBOX GRAIN", "DISSOLVE IRIS_WIPE", "MINIMAL_LOWER CENTER_CARD BOLD_STAMP" },
    /* VER */ { "ORGANIC LIQUID LATTICE BOKEH VORONOI ORBITALS RAIN CIRCUIT STEM_ORBS", "TRACK ARC DRIFT RACK_FOCUS HANDHELD",
                "PULSE SPARKLE BOUNCE", "DUOTONE POSTERIZE VIGNETTE DEPTH_BLUR", "DISSOLVE MORPH SLIDE",
                "LINE STACK KINETIC TYPEWRITER" },
    /* PRE */ { "LATTICE PARTICLES HORIZON CRYSTAL", "CRANE PUSH_IN REVEAL_RISE", "PULSE COLOR_POP", "VIGNETTE GOD_RAYS",
                "MORPH LUMA_WIPE", "KINETIC LINE" },
    /* BLDA */ { "EMBERS TUNNEL BEAM_CATHEDRAL", "PUSH_IN DOLLY", "PULSE", "VIGNETTE POLAR_WARP", "MORPH", "" },
    /* BLDB */ { "TUNNEL WARP CUBE_FIELD LASER_SIM SPIRAL", "DOLLY SPIRAL_IN", "PULSE", "ZOOM_BLUR IRIS", "MORPH", "" },
    /* BLDC */ { "VOID MONOLITH", "STATIC DOLLY_ZOOM", "FREEZE GAP", "IRIS", "BLACK_DIP", "" },
    /* DRP */ { "TUNNEL WARP GEOMETRY CUBE_FIELD PARTICLES KALEIDO FIREWORKS GLITCH RIG_ECHO LASER_SIM FIRE CITY_FLY PAD_GRID",
                "DOLLY SNAP BEAT_STEP FLY_THROUGH WHIP_PAN",
                "HIT SHOCKWAVE BURST ZOOM_PUNCH SLICE EDGE_FLASH SPLIT",
                "CHROMA ZOOM_BLUR KALEIDO_FX MOTION_BLUR PIXEL_SORT INVERT",
                "FLASH_CUT ZOOM_THROUGH IRIS_WIPE CUT WIPE_FIELD SHATTER", "HOOK BIG_WORD LOGO_STING" },
    /* CHO */ { "PARTICLES LIQUID KALEIDO TYPO_SCENE DISCO_BALL PLASMA SYNTHWAVE PIANO_ROLL CRYSTAL", "ORBIT ARC CRANE",
                "HIT COLOR_POP BOUNCE SPARKLE", "BLOOM LIGHT_LEAK COLOR_CYCLE LENS_FLARE", "CUT LIGHT_SWEEP MATCH_CUT",
                "HOOK KARAOKE BIG_WORD WAVE_TEXT" },
    /* GRV */ { "LATTICE CUBE_FIELD GEOMETRY DISCO_BALL PLASMA SYNTHWAVE WAVEFORM DANCE_FLOOR CIRCUIT ASCII CITY_FLY PAD_GRID",
                "BEAT_STEP TRACK ORBIT TOP_DOWN FLY_THROUGH", "PULSE BOUNCE SPARKLE SLICE",
                "WAVE_WARP POSTERIZE MOTION_BLUR TILE SCANLINES", "CUT PUSH GLITCH_CUT PIXEL_DISSOLVE WHIP",
                "SUBTLE MINIMAL_LOWER" },
    /* BRK */ { "COSMOS FLUID ORGANIC FRACTAL BOKEH UNDERWATER BEAM_CATHEDRAL RIDGELINE OSCILLOSCOPE", "PULL_BACK DRIFT BREATHE",
                "SPARKLE RIPPLE", "FEEDBACK DEFOCUS GOD_RAYS LETTERBOX SLIT_SCAN",
                "DISINTEGRATE DISSOLVE ECHO_FADE INK_REVEAL", "LINE SCATTER SUBTLE" },
    /* BRG */ { "COSMOS CRYSTAL VORONOI OIL_LIGHTS", "ARC TILT", "PULSE", "DUOTONE", "MORPH SLIDE", "LINE" },
    /* SOL */ { "RIG_ECHO OIL_LIGHTS PIANO_ROLL FIRE", "FOLLOW HANDHELD", "PULSE EDGE_FLASH", "GRAIN LIGHT_LEAK", "CUT", "" },
    /* OUT */ { "HORIZON VOID EMBERS", "PULL_BACK CRANE TILT", "PULSE", "FEEDBACK VIGNETTE", "DISSOLVE ECHO_FADE DISINTEGRATE", "" },
    /* UNK */ { "PARTICLES ORGANIC TUNNEL LIQUID LATTICE", "DRIFT TRACK BEAT_STEP", "PULSE SPARKLE", "BLOOM FEEDBACK",
                "DISSOLVE CUT", "MINIMAL_LOWER CENTER_CARD" },
};

/*****************************************************************************
 * Pools per genre (17)
 *****************************************************************************/

struct GenrePool { const char *scenes, *effects, *transitions, *texts, *looks, *avoidScenes, *avoidOther; };
static const GenrePool kGenres[GenreCount] = {
    /* UNIVERSAL */ { "PARTICLES TUNNEL LIQUID ORGANIC LATTICE PLASMA BOKEH", "BLOOM", "CUT DISSOLVE", "MINIMAL_LOWER CENTER_CARD LINE", "", "", "" },
    /* HOUSE */ { "LIQUID PARTICLES LATTICE RIG_ECHO DISCO_BALL DANCE_FLOOR CUBE_FIELD PLASMA ORBITALS PAD_GRID",
                  "BLOOM GRAIN WAVE_WARP LIGHT_LEAK", "CUT PUSH LUMA_WIPE", "MINIMAL_LOWER NEON_SIGN VINYL_LABEL", "RETRO_DISCO",
                  "SPIRAL LIGHTNING_ARC", "" },
    /* TECHNO */ { "GEOMETRY TUNNEL RIG_ECHO VOID MONOLITH RIDGELINE CIRCUIT OSCILLOSCOPE DATA_STREAM ASCII",
                   "EDGE FEEDBACK DUOTONE SLIT_SCAN", "CUT BLACK_DIP MORPH", "MINIMAL_LOWER", "TECHNO_TUNNEL AFTERHOURS",
                   "FIREWORKS BOKEH KALEIDO TYPO_SCENE", "" },
    /* TRANCE */ { "COSMOS FLUID TUNNEL KALEIDO WARP LASER_SIM BEAM_CATHEDRAL CRYSTAL HORIZON PIANO_ROLL",
                   "BLOOM FEEDBACK GOD_RAYS LENS_FLARE", "ZOOM_THROUGH IRIS_WIPE DISSOLVE", "LINE", "BREAKDOWN_CATHEDRAL", "GLITCH", "" },
    /* EDM */ { "PARTICLES TUNNEL GEOMETRY KALEIDO GLITCH WARP FIREWORKS LASER_SIM CUBE_FIELD",
                "CHROMA ZOOM_BLUR BLOOM KALEIDO_FX", "FLASH_CUT ZOOM_THROUGH SHATTER", "HOOK BOLD_STAMP", "PEAK_TIME DOUBLE_DROP",
                "OIL_LIGHTS", "VINTAGE_FILM" },
    /* BASS */ { "GLITCH GEOMETRY PARTICLES LIQUID LIGHTNING_ARC PAD_GRID", "CHROMA PIXELATE PIXEL_SORT DATAMOSH FISHEYE",
                 "GLITCH_CUT SHATTER", "BOLD_STAMP", "BASS_WOBBLE", "BOKEH HORIZON", "" },
    /* DNB */ { "TUNNEL PARTICLES GLITCH CITY_FLY WARP RAIN CIRCUIT", "ZOOM_BLUR CHROMA MOTION_BLUR", "CUT WHIP PUSH", "KINETIC", "",
                "KALEIDO OIL_LIGHTS", "" },
    /* HARD */ { "RIG_ECHO GEOMETRY TUNNEL FIRE LIGHTNING_ARC LASER_SIM SPIRAL", "EDGE CHROMA INVERT", "CUT SHATTER FLASH_CUT",
                 "BOLD_STAMP", "HARD_KICK_WALL", "BOKEH PLASMA", "" },
    /* HIPHOP */ { "LIQUID GLITCH TYPO_SCENE RAIN CITY_FLY POSTER PAD_GRID FIRE", "GRAIN CHROMA VHS POSTERIZE FISHEYE",
                   "CUT FREEZE_CUT GLITCH_CUT", "KINETIC TYPEWRITER BIG_WORD BOLD_STAMP", "RAP_VERSE Y2K_POP", "KALEIDO SPIRAL", "" },
    /* RNB_SOUL */ { "LIQUID ORGANIC BOKEH RAIN FLUID VORONOI", "BLOOM DEPTH_BLUR LIGHT_LEAK", "DISSOLVE INK_REVEAL",
                     "LINE STACK CALL_RESPONSE", "SLOW_DANCE VINTAGE_FILM Y2K_POP", "GLITCH FIREWORKS LIGHTNING_ARC FIRE", "FL" },
    /* POP */ { "LIQUID PARTICLES KALEIDO TYPO_SCENE CRYSTAL HORIZON SYNTHWAVE FIREWORKS PLASMA POSTER", "BLOOM LIGHT_LEAK COLOR_CYCLE",
                "CUT MATCH_CUT LIGHT_SWEEP", "HOOK KARAOKE BIG_WORD CENTER_CARD", "KEY_CHANGE_LIFT EIGHTIES Y2K_POP KARAOKE_NIGHT",
                "DATA_STREAM OSCILLOSCOPE", "" },
    /* ROCK */ { "GEOMETRY FLUID RIG_ECHO FIRE OIL_LIGHTS EMBERS LIGHTNING_ARC CANYON", "GRAIN EDGE LIGHT_LEAK VHS", "CUT SHATTER",
                 "LINE CENTER_CARD SPLIT_FLAP", "ROCK_STAGE SOLO_SPOT VINTAGE_FILM", "KALEIDO DISCO_BALL", "" },
    /* LATIN_AFRO */ { "ORGANIC LIQUID PARTICLES PLASMA FIRE VORONOI", "BLOOM HEAT_HAZE WAVE_WARP", "CUT PUSH", "KINETIC WAVE_TEXT",
                       "LATIN_SWAY", "DATA_STREAM ASCII", "" },
    /* PARTY */ { "TYPO_SCENE PARTICLES KALEIDO DISCO_BALL DANCE_FLOOR FIREWORKS PLASMA SYNTHWAVE", "BLOOM COLOR_CYCLE TILE MIRROR",
                  "CUT LIGHT_SWEEP BEAT_SWAP", "HOOK KARAOKE WAVE_TEXT", "KARAOKE_NIGHT BIRTHDAY NEW_YEAR CELEBRATION", "MONOLITH VOID", "" },
    /* BALLAD */ { "ORGANIC FLUID COSMOS BOKEH HORIZON EMBERS", "DEFOCUS BLOOM LIGHT_LEAK LETTERBOX", "DISSOLVE INK_REVEAL", "LINE STACK",
                   "SLOW_DANCE WEDDING", "GLITCH FIREWORKS LIGHTNING_ARC FIRE", "FL ONLYPOOL" },
    /* AMBIENT */ { "ORGANIC FLUID VOID RIDGELINE UNDERWATER COSMOS FRACTAL", "DEFOCUS FEEDBACK SLIT_SCAN", "DISSOLVE", "", "LOUNGE",
                    "GLITCH FIREWORKS LIGHTNING_ARC FIRE", "FL ONLYPOOL" },
    /* ORCHESTRAL */ { "FLUID COSMOS BEAM_CATHEDRAL MONOLITH EMBERS CRYSTAL", "BLOOM GOD_RAYS LETTERBOX", "DISSOLVE IRIS_WIPE", "",
                       "BREAKDOWN_CATHEDRAL", "GLITCH PAD_GRID", "ONLYPOOL" },
};

/*****************************************************************************
 * Recipes of the looks (14, 22)
 *****************************************************************************/

struct Recipe
{
    int look;
    const char *scenes, *cameras, *effects, *treatments, *compositions, *bindings, *distributions, *transitions;
    double apl;
    bool calm;
};
static const Recipe kRecipes[] = {
    { VLookTechnoTunnel, "RIG_ECHO", "DOLLY", "FEEDBACK", "MONO_P1", "", "KICK_PUMP", "", "", 1.0, false },
    { VLookCelebration, "PARTICLES FIREWORKS KALEIDO", "ORBIT", "BLOOM", "RAINBOW_CYCLE FULL_PALETTE", "", "KICK_PUMP", "", "", 1.0, false },
    { VLookRetroDisco, "DISCO_BALL DANCE_FLOOR LATTICE", "ORBIT TOP_DOWN", "BLOOM LIGHT_LEAK", "WARM_SHIFT", "", "OFFBEAT_BOUNCE HAT_SHIMMER", "", "", 1.0, false },
    { VLookVocalFocus, "", "DRIFT", "DEPTH_BLUR DEFOCUS", "", "LOWER_FIELD", "VOCAL_GLOW", "HERO_SURFACE", "", 0.6, true },
    { VLookSingalong, "TYPO_SCENE BOKEH ORGANIC", "", "BLOOM", "WARM_SHIFT", "", "VOCAL_GLOW", "", "", 1.0, false },
    { VLookLightning, "LIGHTNING_ARC", "STATIC", "", "", "", "", "SPATIAL", "", 0.5, false },
    { VLookGather, "", "PUSH_IN", "VIGNETTE", "", "CENTER_SUBJECT", "", "", "", 1.0, false },
    { VLookWarmup, "BOKEH ORGANIC HORIZON RIDGELINE", "DRIFT", "", "", "", "", "", "DISSOLVE", 0.8, true },
    { VLookPeakTime, "", "", "", "", "", "", "SPAN CHASE", "", 1.0, false },
    { VLookAfterhours, "VOID MONOLITH RIDGELINE", "DRIFT", "FEEDBACK", "MONO_P1", "", "PHRASE_EVOLVE", "", "DISSOLVE MORPH", 0.7, true },
    { VLookSunrise, "HORIZON", "PULL_BACK TILT", "LIGHT_LEAK", "WARM_SHIFT", "HORIZON_SPLIT", "", "", "DISSOLVE", 1.0, true },
    { VLookClosing, "", "PULL_BACK", "", "WARM_SHIFT", "", "", "", "DISSOLVE", 0.8, true },
    { VLookDoubleDrop, "", "SNAP", "CHROMA", "", "", "KICK_PUMP", "DECK_SPLIT", "SHATTER", 1.0, false },
    { VLookSoloSpot, "RIG_ECHO PIANO_ROLL OIL_LIGHTS EMBERS", "FOLLOW HANDHELD", "GRAIN", "", "RULE_OF_THIRDS", "MELODY_TRACE", "HERO_SURFACE", "", 0.7, false },
    { VLookRapVerse, "LIQUID CITY_FLY RAIN TYPO_SCENE GLITCH", "TRACK", "POSTERIZE VHS", "", "", "SNARE_SNAP HALF_TIME_FLOAT", "", "CUT", 1.0, false },
    { VLookBassWobble, "GEOMETRY LIQUID", "BEAT_STEP", "CHROMA", "DUO", "", "SUB_RUMBLE SNARE_SNAP", "", "GLITCH_CUT", 1.0, false },
    { VLookHardKick, "GEOMETRY TUNNEL", "DOLLY SNAP", "EDGE", "ACCENT_ON_BLACK", "", "KICK_PUMP DOUBLE_TIME_RUSH", "", "CUT SHATTER", 1.0, false },
    { VLookCathedral, "BEAM_CATHEDRAL COSMOS", "PULL_BACK", "GOD_RAYS LETTERBOX", "", "", "PHRASE_EVOLVE", "", "DISSOLVE", 1.0, true },
    { VLookAcidLines, "OSCILLOSCOPE GEOMETRY PLASMA", "BEAT_STEP", "POSTERIZE", "DUO", "", "SUB_RUMBLE HAT_SHIMMER", "", "", 1.0, false },
    { VLookLatinSway, "ORGANIC PLASMA LIQUID PARTICLES FIRE", "", "WAVE_WARP HEAT_HAZE", "WARM_SHIFT", "", "GROOVE_SWAY PERC_SCATTER", "", "", 1.0, false },
    { VLookKaraoke, "BOKEH PLASMA", "DRIFT", "DEPTH_BLUR", "", "LOWER_FIELD", "VOCAL_GLOW", "", "DISSOLVE", 0.8, true },
    { VLookSlowDance, "BOKEH ORGANIC", "DRIFT BREATHE", "DEPTH_BLUR LIGHT_LEAK", "WARM_SHIFT", "RULE_OF_THIRDS", "VOCAL_GLOW GROOVE_SWAY", "HERO_SURFACE", "DISSOLVE INK_REVEAL", 1.0, true },
    { VLookRockStage, "RIG_ECHO", "HANDHELD", "GRAIN", "", "", "SNARE_SNAP", "", "CUT", 1.0, false },
    { VLookLounge, "PLASMA BOKEH OIL_LIGHTS", "DRIFT", "", "WARM_SHIFT", "", "", "", "DISSOLVE", 0.6, true },
    { VLookVintageFilm, "OIL_LIGHTS ORGANIC", "DRIFT HANDHELD", "GRAIN LIGHT_LEAK", "WARM_SHIFT", "", "GROOVE_SWAY", "", "DISSOLVE", 1.0, false },
    { VLookEighties, "SYNTHWAVE LATTICE", "DOLLY TRACK", "SCANLINES BLOOM", "PASTEL FULL_PALETTE", "HORIZON_SPLIT", "KICK_PUMP", "", "CUT BLINDS", 1.0, false },
    { VLookY2k, "LIQUID BOKEH", "ARC", "BLOOM", "", "", "BASS_SWELL", "", "", 1.0, false },
    { VLookBirthday, "PARTICLES FIREWORKS BOKEH", "", "BLOOM", "WARM_SHIFT", "", "", "", "", 1.0, false },
    { VLookWedding, "BOKEH ORGANIC HORIZON FLUID", "DRIFT", "LIGHT_LEAK BLOOM", "WARM_SHIFT", "RULE_OF_THIRDS", "VOCAL_GLOW", "", "DISSOLVE INK_REVEAL", 1.0, true },
    { VLookNewYear, "FIREWORKS PARTICLES", "", "BLOOM", "RAINBOW_CYCLE", "", "KICK_PUMP", "", "FADE_WHITE FLASH_CUT", 1.0, false },
};

/*****************************************************************************
 * Reading the tables
 *****************************************************************************/

static quint32 partMask(const char *names, QStringList &unknown)
{
    quint32 mask = 0;
    for (const QString &name : QString::fromLatin1(names).split(' ', Qt::SkipEmptyParts))
    {
        if (name == QLatin1String("ALL"))
            return (1u << CatalogPartCount) - 1;
        if (name == QLatin1String("BLD"))
        {
            mask |= (1u << CPartBuildA) | (1u << CPartBuildB) | (1u << CPartBuildC);
            continue;
        }
        int part = -1;
        for (int i = 0; i < CatalogPartCount; i++)
            if (name == QLatin1String(kPartNames[i]))
                part = i;
        if (part < 0)
            unknown << name;
        else
            mask |= 1u << part;
    }
    return mask;
}

template <int N> static void read(const Row (&rows)[N], QVector<VisualOption> &out, QStringList &unknown)
{
    // the rows stand in the order of the catalog, the options in the order of the enum
    Q_UNUSED(unknown)
    for (const Row &r : rows)
    {
        VisualOption o;
        o.id = QLatin1String(r.id);
        o.priority = r.priority;
        o.parts = partMask(r.parts, unknown);
        o.from = r.from;
        o.to = r.to;
        for (const QString &t : QString::fromLatin1(r.character).split(' ', Qt::SkipEmptyParts))
        {
            if (t == "driving") o.driving = 1; else if (t == "calm") o.driving = -1;
            else if (t == "warm") o.warm = 1; else if (t == "cold") o.warm = -1;
            else if (t == "angular") o.angular = 1; else if (t == "round") o.angular = -1;
            else if (t == "digital") o.digital = 1; else if (t == "organic") o.digital = -1;
            else if (t == "bright") o.bright = 1; else if (t == "dark") o.bright = -1;
            else unknown << t;
        }
        auto info = [&unknown](const QString &name) -> InfoMask
        {
            for (int i = 0; i < InfoCodeCount; i++)
                if (name == QLatin1String(kInfoNames[i]))
                    return infoBit(i);
            unknown << name;
            return 0;
        };
        for (const QString &n : QString::fromLatin1(r.needs).split(' ', Qt::SkipEmptyParts))
            (n.startsWith('|') ? o.needsAny : o.needs) |= info(n.startsWith('|') ? n.mid(1) : n);
        for (const QString &n : QString::fromLatin1(r.likes).split(' ', Qt::SkipEmptyParts))
            o.likes |= info(n);
        for (const QString &f : QString::fromLatin1(r.flags).split(' ', Qt::SkipEmptyParts))
        {
            if (f == "PG") o.flags |= FlagPattern; else if (f == "MC") o.flags |= FlagMotion;
            else if (f == "FL") o.flags |= FlagFlash; else if (f == "APL") o.flags |= FlagBright;
            else if (f == "BUD") o.flags |= FlagBudget; else unknown << f;
        }
        for (const QString &g : QString::fromLatin1(r.genres).split(' ', Qt::SkipEmptyParts))
        {
            int genre = -1;
            for (int i = 0; i < GenreCount; i++)
                if (g == genreName(i))
                    genre = i;
            if (genre < 0)
                unknown << g;
            else
                o.genres |= 1u << genre;
        }
        o.variants = r.variants;
        o.yearFrom = r.yearFrom;
        o.yearTo = r.yearTo;
        out << o;
    }
}

static QString optionName(int category, int index)
{
    switch (category)
    {
    case CatScene: return sceneFamilyName(index);
    case CatHook: return accentHookName(index);
    case CatCamera: return cameraModeName(index);
    case CatEffect: return visualEffectName(index);
    case CatTransition: return visualTransitionName(index);
    case CatComposition: return compositionName(index);
    case CatTreatment: return colorTreatmentName(index);
    case CatBinding: return motionBindingName(index);
    case CatDistribution: return distributionName(index);
    case CatText: return textStyleName(index);
    default: return visualLookName(index);
    }
}

const VisualCatalog &VisualCatalog::instance()
{
    static const VisualCatalog catalog;
    return catalog;
}

VisualCatalog::VisualCatalog()
{
    static const int counts[OptionCategoryCount] = { SceneFamilyCount, AccentHookCount, CameraModeCount, VisualEffectCount,
        VisualTransitionCount, CompositionCount, ColorTreatmentCount, MotionBindingCount, DistributionCount, TextStyleCount, VisualLookCount };
    QVector<VisualOption> rows[OptionCategoryCount];
    read(kScenes, rows[CatScene], m_unknown);
    read(kHooks, rows[CatHook], m_unknown);
    read(kCameras, rows[CatCamera], m_unknown);
    read(kEffects, rows[CatEffect], m_unknown);
    read(kTransitions, rows[CatTransition], m_unknown);
    read(kCompositions, rows[CatComposition], m_unknown);
    read(kTreatments, rows[CatTreatment], m_unknown);
    read(kBindings, rows[CatBinding], m_unknown);
    read(kDistributions, rows[CatDistribution], m_unknown);
    read(kTexts, rows[CatText], m_unknown);
    read(kLooks, rows[CatLook], m_unknown);
    for (int c = 0; c < OptionCategoryCount; c++)
    {
        m_options[c].resize(counts[c]);
        for (int i = 0; i < counts[c]; i++)
        {
            const QString name = optionName(c, i);
            for (const VisualOption &o : rows[c])
                if (o.id == name)
                    m_options[c][i] = o;
            m_options[c][i].index = i;
            if (m_options[c].at(i).id.isEmpty())
                m_unknown << "no row: " + name;
        }
        if (rows[c].size() != counts[c])
            m_unknown << QString("category %1: %2 rows for %3 options").arg(c).arg(rows[c].size()).arg(counts[c]);
    }

    for (int p = 0; p < CatalogPartCount; p++)
    {
        const Pool &pool = kParts[p];
        m_parts[p][CatScene] = parse(CatScene, pool.scenes);
        m_parts[p][CatCamera] = parse(CatCamera, pool.cameras);
        m_parts[p][CatHook] = parse(CatHook, pool.hooks);
        m_parts[p][CatEffect] = parse(CatEffect, pool.effects);
        m_parts[p][CatTransition] = parse(CatTransition, pool.transitions);
        m_parts[p][CatText] = parse(CatText, pool.texts);
        // what a pool names may be used there as well (16)
        for (int c = 0; c < OptionCategoryCount; c++)
            for (int i : m_parts[p][c])
                m_options[c][i].parts |= 1u << p;
    }
    for (int g = 0; g < GenreCount; g++)
    {
        const GenrePool &pool = kGenres[g];
        m_genres[g][CatScene] = parse(CatScene, pool.scenes);
        m_genres[g][CatEffect] = parse(CatEffect, pool.effects);
        m_genres[g][CatTransition] = parse(CatTransition, pool.transitions);
        m_genres[g][CatText] = parse(CatText, pool.texts);
        m_genres[g][CatLook] = parse(CatLook, pool.looks);
        m_avoid[g][CatScene] = parse(CatScene, pool.avoidScenes);
        const QStringList other = QString::fromLatin1(pool.avoidOther).split(' ', Qt::SkipEmptyParts);
        if (other.contains("VINTAGE_FILM"))
            m_avoid[g][CatLook] << VLookVintageFilm;
        for (int c : { int(CatEffect), int(CatTransition) })
        {
            for (const VisualOption &o : m_options[c])
            {
                // "options flagged FL", "hard cuts": only the pool of the genre is left
                const bool flash = other.contains("FL") && (o.flags & FlagFlash);
                const bool strange = other.contains("ONLYPOOL") && c == CatTransition && o.index != TransitionMorph
                        && m_genres[g][c].contains(o.index) == false;
                if (flash || strange)
                    m_avoid[g][c] << o.index;
            }
        }
    }
    for (const Recipe &r : kRecipes)
    {
        LookRecipe &out = m_recipes[r.look];
        out.scenes = parse(CatScene, r.scenes);
        out.cameras = parse(CatCamera, r.cameras);
        out.effects = parse(CatEffect, r.effects);
        out.treatments = parse(CatTreatment, r.treatments);
        out.compositions = parse(CatComposition, r.compositions);
        out.bindings = parse(CatBinding, r.bindings);
        out.distributions = parse(CatDistribution, r.distributions);
        out.transitions = parse(CatTransition, r.transitions);
        out.aplFactor = r.apl;
        out.calm = r.calm;
    }
}

QVector<int> VisualCatalog::parse(int category, const char *names)
{
    QVector<int> list;
    for (const QString &name : QString::fromLatin1(names).split(' ', Qt::SkipEmptyParts))
    {
        const int index = find(category, name);
        if (index < 0)
            m_unknown << name;
        else
            list << index;
    }
    return list;
}

int VisualCatalog::find(int category, const QString &id) const
{
    for (const VisualOption &o : m_options[category])
        if (o.id.compare(id, Qt::CaseInsensitive) == 0)
            return o.index;
    return -1;
}

const VisualOption &VisualCatalog::option(int category, int index) const
{
    static const VisualOption none;
    return index >= 0 && index < m_options[category].size() ? m_options[category].at(index) : none;
}

bool VisualCatalog::hasDepth(int family)
{
    switch (family)
    {
    case SceneTunnel: case SceneGeometry: case SceneLattice: case SceneCosmos: case SceneMonolith: case SceneCubeField:
    case SceneWarp: case SceneCityFly: case SceneCanyon: case SceneParticles: case SceneSynthwave: case SceneDanceFloor:
    case SceneRigEcho: case SceneBeamCathedral: case SceneOrbitals: case SceneHorizon: case SceneLaserSim: case SceneDiscoBall:
    case SceneOrganic: case SceneCrystal:
        return true;
    default:
        return false;
    }
}

/*****************************************************************************
 * Choosing (2)
 *****************************************************************************/

double ChoiceContext::digital() const
{
    static const double values[GenreCount] = { 0, 0.2, 0.8, 0.1, 0.5, 0.9, 0.7, 0.8, 0.3, -0.5, 0, -0.4, -0.7, 0, -0.8, -0.7, -0.9 };
    return values[qBound(0, genre, int(GenreCount) - 1)];
}

bool VisualCatalog::fits(int category, int index, const ChoiceContext &c) const
{
    const VisualOption &o = option(category, index);
    if (o.index < 0)
        return false;
    // 1. what it needs is known
    if ((o.needs & c.known) != o.needs || (o.needsAny != 0 && (o.needsAny & c.known) == 0))
        return false;
    // 2. the part of the song and its energy
    if ((c.anyPart == false && (o.parts & (1u << c.part)) == 0) || c.band < o.from || c.band > o.to)
        return false;
    // 4. safe mode has no flashes
    if (c.safe && (o.flags & FlagFlash))
        return false;
    // the user took it out, or the genre does not go with it (17)
    if (category == CatScene && (c.allowed & sceneBit(index)) == 0)
        return false;
    return avoided(c.genre, category, index) == false;
}

double VisualCatalog::score(int category, int index, const ChoiceContext &c) const
{
    const VisualOption &o = option(category, index);
    double points = 0.0;
    // the pool of the part comes first, its P1 options before the others (16)
    const int place = m_parts[c.part][category].indexOf(index);
    if (place >= 0)
        points += 4.0;
    points += 0.5 * (3 - o.priority);
    // 4. genre
    if (m_genres[c.genre][category].contains(index))
        points += 6.0;
    else if (o.genres & (1u << c.genre))
        points += 3.0;
    else if (o.genres == 0 && category == CatScene)
        points += 3.0;          // made for all of them
    // 5. character
    const double drive = 2.0 * c.arousal - 1.0, heat = clamp01(0.5 * (c.valence + c.warmth)) * 2.0 - 1.0,
            edge = 2.0 * c.aggressiveness - 1.0;
    points += 1.6 * o.driving * drive + 1.2 * o.warm * heat + 1.2 * o.angular * edge + 1.0 * o.digital * c.digital();
    if (o.bright < 0.0)
        points += 0.6 * (0.5 - c.valence) * 2.0;
    // 6. shows more of what is known
    for (int i = 0; i < InfoCodeCount; i++)
        if (o.likes & c.known & infoBit(i))
            points += 0.8;
    // 7. the lights
    if (c.coupling == CoupleCounterpoint)
        points -= o.driving;
    // 8. the time the song comes from
    const bool era = c.genre == GenrePop || c.genre == GenreRock || c.genre == GenreParty || c.genre == GenreRnbSoul || c.genre == GenreHipHop;
    if (o.yearTo > 0 && c.year > 0)
        points += era && c.year >= o.yearFrom && c.year <= o.yearTo ? 2.5 : -1.5;
    // 9. fresh
    const int used = c.recent.indexOf(index);
    if (used >= 0)
        points -= category == CatScene ? 5.0 - 1.0 * used : 1.0;
    return points;
}

int VisualCatalog::choose(int category, const ChoiceContext &c, const QVector<int> &from) const
{
    struct Entry { int index; double points; };
    QVector<Entry> fit;
    double best = -1e9;
    const int count = from.isEmpty() ? m_options[category].size() : from.size();
    for (int i = 0; i < count; i++)
    {
        const int index = from.isEmpty() ? i : from.at(i);
        if (fits(category, index, c) == false)
            continue;
        const double points = score(category, index, c);
        fit << Entry{ index, points };
        best = qMax(best, points);
    }
    if (fit.isEmpty())
        return -1;
    // nearly as good is as good: the seed of the song decides, better ones more often
    double sum = 0.0;
    for (Entry &e : fit)
    {
        e.points = std::exp((e.points - best) / 2.2);
        if (e.points < 0.05)
            e.points = 0.0;
        sum += e.points;
    }
    double at = hashUnit(hashMix(c.seed, quint32(category * 977 + 13))) * sum;
    for (const Entry &e : fit)
    {
        at -= e.points;
        if (e.points > 0.0 && at <= 0.0)
            return e.index;
    }
    return fit.last().index;
}

} // namespace MusicMode
