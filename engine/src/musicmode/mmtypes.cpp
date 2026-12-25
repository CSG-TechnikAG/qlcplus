/*
  Q Light Controller Plus
  mmtypes.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmtypes.h"

#include <cmath>

namespace MusicMode
{

quint32 hashString(const QString &text)
{
    quint32 h = 2166136261u;
    const QByteArray utf8 = text.toUtf8();
    for (int i = 0; i < utf8.size(); i++)
    {
        h ^= quint8(utf8.at(i));
        h *= 16777619u;
    }
    return h;
}

quint32 hashMix(quint32 h, quint32 v)
{
    h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

double hashUnit(quint32 seed)
{
    return double(hashMix(seed, 0x51ed27u) & 0xFFFFFFu) / double(0xFFFFFF);
}

/*****************************************************************************
 * Names
 *****************************************************************************/

static const char *const kSectionNames[] = {
    "SILENCE", "INTRO", "VERSE", "PRE_CHORUS", "BUILD", "DROP", "CHORUS",
    "GROOVE", "BREAKDOWN", "BRIDGE", "SOLO", "OUTRO", "UNKNOWN"
};

QString sectionName(int section)
{
    if (section < 0 || section >= SecCount)
        return QStringLiteral("UNKNOWN");
    return QString::fromLatin1(kSectionNames[section]);
}

int dropRoleFromName(const QString &name)
{
    const QString n = name.trimmed().toUpper();
    if (n == "FAKE" || n == "TEASE")
        return DropFake;
    if (n == "FIRST" || n == "MAIN" || n == "SECOND")
        return DropMain;
    return n == "FINAL" ? int(DropFinal) : -1;
}

int sectionFromLabel(const QString &label)
{
    QString l = label.trimmed().toLower();
    l.replace('-', '_').replace(' ', '_');
    if (l.isEmpty())
        return SecUnknown;
    for (int i = 0; i < SecCount; i++)
    {
        if (l == QString::fromLatin1(kSectionNames[i]).toLower())
            return i;
    }
    // Strip trailing numbers ("verse_2", "chorus1", "up 3")
    while (l.isEmpty() == false && (l.at(l.size() - 1).isDigit() || l.endsWith('_')))
        l.chop(1);

    if (l == "intro") return SecIntro;
    if (l == "verse" || l == "strophe") return SecVerse;
    if (l == "pre_chorus" || l == "prechorus" || l == "middle" || l == "lift") return SecPreChorus;
    if (l == "buildup" || l == "build_up" || l == "build" || l == "riser"
            || l == "riser_section" || l == "up") return SecBuild;
    if (l == "drop") return SecDrop;
    if (l == "chorus" || l == "refrain" || l == "hook" || l == "main_1"
            || l == "main1" || l == "main") return SecChorus;
    if (l == "main_2" || l == "main2" || l == "groove" || l == "body") return SecGroove;
    if (l == "breakdown" || l == "break" || l == "down") return SecBreakdown;
    if (l == "bridge" || l == "interlude") return SecBridge;
    if (l == "solo" || l == "instrumental") return SecSolo;
    if (l == "outro" || l == "ending" || l == "end") return SecOutro;
    if (l == "silence" || l == "gap") return SecSilence;
    return SecUnknown;
}

static const char *const kLookNames[] = {
    "IDLE", "INTRO", "VERSE", "PRE_CHORUS", "BUILD", "PREDROP_SUCK", "DROP_DRIVE",
    "CHORUS", "GROOVE", "BREAKDOWN", "BRIDGE", "SOLO", "OUTRO", "TECHNO_TUNNEL",
    "STROBE_STORM", "LIGHTNING", "SINGALONG", "VOCAL_FOCUS", "RETRO_DISCO",
    "CELEBRATION", "PUNT", "HOUSE_LIGHTS", "CUT_BLACK", "SPEECH", "FIRST_DANCE",
    "CAKE", "COUNTDOWN", "ENTRANCE", "STOPPED", "PAUSED"
};

QString lookName(int look)
{
    if (look < 0 || look >= LookCount)
        return QStringLiteral("IDLE");
    return QString::fromLatin1(kLookNames[look]);
}

int lookForSection(int section)
{
    switch (section)
    {
    case SecSilence: return LookIdle;
    case SecIntro: return LookIntro;
    case SecVerse: return LookVerse;
    case SecPreChorus: return LookPreChorus;
    case SecBuild: return LookBuild;
    case SecDrop: return LookDrop;
    case SecChorus: return LookChorus;
    case SecGroove: return LookGroove;
    case SecBreakdown: return LookBreakdown;
    case SecBridge: return LookBridge;
    case SecSolo: return LookSolo;
    case SecOutro: return LookOutro;
    default: return LookGroove;
    }
}

static const char *const kEventNames[] = {
    "BEAT", "DOWNBEAT", "PHRASE_START", "KICK", "SNARE", "HAT", "PERC",
    "BASS_HIT", "IMPACT", "RISER", "DOWNLIFTER", "FILL", "CUT", "CUT_END",
    "DROP_HIT", "CHORUS_HIT", "VOCAL_IN", "VOCAL_OUT", "KEY_CHANGE", "DJ_FX",
    "TRACK_START", "TRACK_END", "SILENCE", "BUILD", "BREAKDOWN", "SOLO"
};

QString eventName(int type)
{
    if (type < 0 || type >= EvCount)
        return QString();
    return QString::fromLatin1(kEventNames[type]);
}

int eventFromName(const QString &name)
{
    const QString n = name.trimmed().toUpper().replace('-', '_').replace(' ', '_');
    for (int i = 0; i < EvCount; i++)
    {
        if (n == QLatin1String(kEventNames[i]))
            return i;
    }
    if (n == "CLAP") return EvSnare;
    if (n == "HIHAT" || n == "HI_HAT") return EvHat;
    if (n == "DROP") return EvDropHit;
    if (n == "CRASH" || n == "HIT") return EvImpact;
    if (n == "BUILDUP" || n == "BUILD_UP") return EvBuild;
    if (n == "BREAK") return EvBreakdown;
    if (n == "STOP" || n == "GAP") return EvCut;
    return -1;
}

int djFxFromName(const QString &name)
{
    const QString n = name.trimmed().toLower().replace('-', '_').replace(' ', '_');
    if (n.isEmpty()) return FxNone;
    if (n == "hpf" || n == "highpass" || n == "high_pass") return FxHighPass;
    if (n == "lpf" || n == "lowpass" || n == "low_pass") return FxLowPass;
    if (n == "echo" || n == "echo_out" || n == "delay") return FxEcho;
    if (n == "roll" || n == "loop_roll" || n == "beat_repeat" || n == "stutter") return FxLoopRoll;
    if (n == "brake" || n == "vinyl_brake") return FxBrake;
    if (n == "spinback" || n == "spin_back" || n == "backspin") return FxSpinBack;
    if (n == "eq_low_kill" || n == "bass_kill") return FxEqLowKill;
    if (n == "eq_low_back" || n == "bass_back") return FxEqLowBack;
    if (n == "reverb" || n == "wash_out") return FxReverb;
    if (n == "scratch") return FxScratch;
    if (n == "gate" || n == "trans" || n == "transform") return FxGate;
    if (n == "flanger" || n == "phaser") return FxFlanger;
    if (n == "pitch") return FxPitch;
    if (n == "noise") return FxNoise;
    if (n == "crush" || n == "bitcrusher" || n == "bit_crush") return FxCrush;
    return FxOther;
}

static const char *const kClassNames[] = {
    "UNKNOWN", "MOVER_BEAM", "MOVER_SPOT", "MOVER_WASH", "MOVER_HYBRID",
    "LED_PAR", "LED_BAR", "LED_BAR_PIXEL", "LED_FLOOD", "SMART_BULB",
    "TUNGSTEN", "BLINDER", "STROBE", "HAZER", "FOGGER", "EFFECT"
};

QString fixtureClassName(int c)
{
    if (c < 0 || c >= ClassCount)
        return QStringLiteral("UNKNOWN");
    return QString::fromLatin1(kClassNames[c]);
}

int fixtureClassFromName(const QString &name)
{
    const QString n = name.trimmed().toUpper();
    for (int i = 0; i < ClassCount; i++)
    {
        if (n == QLatin1String(kClassNames[i]))
            return i;
    }
    return ClassUnknown;
}

static const char *const kRoleNames[] = {
    "AIR", "WASH", "BACK", "PIXEL", "AMBIENT", "WARM", "BLINDER", "STROBE",
    "FOCUS", "ATMOS", "FX"
};

QString roleName(int role)
{
    if (role < 0 || role >= RoleCount)
        return QStringLiteral("AUTO");
    return QString::fromLatin1(kRoleNames[role]);
}

int roleFromName(const QString &name)
{
    const QString n = name.trimmed().toUpper();
    for (int i = 0; i < RoleCount; i++)
    {
        if (n == QLatin1String(kRoleNames[i]))
            return i;
    }
    return RoleAuto;
}

static const char *const kGenreNames[] = {
    "UNIVERSAL", "HOUSE", "TECHNO", "TRANCE", "EDM", "BASS", "DNB", "HARD",
    "HIPHOP", "RNB_SOUL", "POP", "ROCK", "LATIN_AFRO", "PARTY", "BALLAD",
    "AMBIENT", "ORCHESTRAL"
};

QString genreName(int genre)
{
    if (genre < 0 || genre >= GenreCount)
        return QStringLiteral("UNIVERSAL");
    return QString::fromLatin1(kGenreNames[genre]);
}

int genreFromText(const QString &text, bool *metal)
{
    if (metal != NULL)
        *metal = false;
    const QString raw = text.trimmed();
    if (raw.isEmpty())
        return -1;
    const QString up = raw.toUpper().replace(' ', '_').replace('-', '_').replace('&', '_');
    for (int i = 0; i < GenreCount; i++)
    {
        if (up == QLatin1String(kGenreNames[i]))
            return i;
    }
    if (up == "METAL")
    {
        if (metal != NULL)
            *metal = true;
        return GenreRock;
    }

    const QString t = raw.toLower();
    auto has = [&t](const char *kw) { return t.contains(QLatin1String(kw)); };

    if (has("metal") || has("metalcore") || has("thrash") || has("djent"))
    {
        if (metal != NULL)
            *metal = true;
        return GenreRock;
    }
    if (has("drum and bass") || has("drum & bass") || has("drum'n'bass") || has("dnb")
            || has("d&b") || has("jungle") || has("neurofunk") || has("liquid funk")
            || has("breakbeat"))
        return GenreDnb;
    if (has("hardstyle") || has("hardcore") || has("gabber") || has("hard dance")
            || has("rawstyle") || has("frenchcore") || has("uptempo") || has("hands up") || has("jumpstyle")
            || has("hard trance"))
        return GenreHard;
    if (has("dubstep") || has("riddim") || has("bass house") || has("trap edm")
            || has("future bass") || has("brostep") || has("bass music"))
        return GenreBass;
    if (has("techno") || has("minimal") || has("industrial"))
        return GenreTechno;
    if (has("trance") || has("progressive") || has("melodic house") || has("psy"))
        return GenreTrance;
    if (has("big room") || has("electro house") || has("future house") || has("edm")
            || has("festival") || has("electro") || has("dance"))
        return t.contains("dance pop") || t.contains("dance-pop") ? GenrePop : GenreEdm;
    if (has("house") || has("disco") || has("garage") || has("nu disco") || has("funky"))
        return GenreHouse;
    if (has("hip hop") || has("hip-hop") || has("hiphop") || has("rap") || has("trap")
            || has("drill") || has("grime"))
        return GenreHipHop;
    if (has("r&b") || has("rnb") || has("soul") || has("funk") || has("neo soul"))
        return GenreRnbSoul;
    if (has("reggaeton") || has("latin") || has("salsa") || has("bachata")
            || has("dancehall") || has("afro") || has("amapiano") || has("reggae")
            || has("cumbia") || has("merengue") || has("kizomba"))
        return GenreLatinAfro;
    if (has("schlager") || has("oldie") || has("discofox") || has("disco fox")
            || has("apres") || has("après") || has("party") || has("ballermann")
            || has("volksmusik") || has("karneval") || has("fasching"))
        return GenreParty;
    if (has("ballad") || has("ballade") || has("acoustic") || has("singer")
            || has("songwriter") || has("slow"))
        return GenreBallad;
    if (has("ambient") || has("chill") || has("lounge") || has("downtempo")
            || has("lo-fi") || has("lofi") || has("new age"))
        return GenreAmbient;
    if (has("classical") || has("orchestra") || has("soundtrack") || has("score")
            || has("film") || has("opera") || has("klassik"))
        return GenreOrchestral;
    if (has("rock") || has("punk") || has("indie") || has("grunge") || has("alternative"))
        return GenreRock;
    if (has("pop") || has("k-pop") || has("kpop") || has("synthpop") || has("schlagerpop"))
        return GenrePop;
    if (has("jazz") || has("blues") || has("swing"))
        return GenreRnbSoul;
    return -1;
}

static const char *const kVenueNames[] = { "HOME", "EVENT", "CLUB", "STAGE" };

QString venueName(int venue)
{
    if (venue < 0 || venue >= VenueCount)
        return QStringLiteral("EVENT");
    return QString::fromLatin1(kVenueNames[venue]);
}

int venueFromName(const QString &name)
{
    const QString n = name.trimmed().toUpper();
    for (int i = 0; i < VenueCount; i++)
    {
        if (n == QLatin1String(kVenueNames[i]))
            return i;
    }
    if (n == "BAR") return VenueClub;
    if (n == "FESTIVAL") return VenueStage;
    if (n == "PARTY_ROOM" || n == "PRIVATE") return VenueHome;
    return -1;
}

static const char *const kMomentNames[] = {
    "NONE", "SPEECH", "FIRST_DANCE", "ENTRANCE", "CAKE", "COUNTDOWN",
    "LAST_SONG", "SLOW_SONG"
};

QString momentName(int moment)
{
    if (moment < 0 || moment >= MomentCount)
        return QStringLiteral("NONE");
    return QString::fromLatin1(kMomentNames[moment]);
}

int momentFromName(const QString &name)
{
    const QString n = name.trimmed().toUpper().replace(' ', '_').replace('-', '_');
    for (int i = 0; i < MomentCount; i++)
    {
        if (n == QLatin1String(kMomentNames[i]))
            return i;
    }
    if (n == "SURPRISE") return MomentCake;
    if (n == "ANNOUNCEMENT") return MomentSpeech;
    if (n == "RELEASE" || n == "OFF") return MomentNone;
    return -1;
}

QString shapeName(int shape)
{
    static const char *const names[] = { "STATIC", "PAN_SWEEP", "TILT_SWEEP", "CIRCLE",
        "FIGURE_8", "BALLYHOO", "LISSAJOUS", "STEP", "FAN_BREATH" };
    return (shape >= 0 && shape < ShapeCount) ? QString::fromLatin1(names[shape]) : QString();
}

QString formationName(int f)
{
    static const char *const names[] = { "NONE", "CONVERGE", "CROSSFIRE", "PARALLEL",
        "FAN", "SHARED_SHAPE", "FOLLOW_TARGET", "ZONE_SWEEP" };
    return (f >= 0 && f < FormCount) ? QString::fromLatin1(names[f]) : QString();
}

QString positionName(int p)
{
    static const char *const names[] = { "HOME", "SKY", "CROWD_CENTER", "CROWD_LEFT",
        "CROWD_RIGHT", "FAN_OUT", "FAN_IN", "DJ", "FLOOR", "WALLS", "AUDIENCE_SWEEP_ZONE",
        "CEILING" };
    return (p >= 0 && p < PosCount) ? QString::fromLatin1(names[p]) : QString();
}

QString pixelEffectName(int e)
{
    static const char *const names[] = { "NONE", "STATIC", "GRADIENT_ROLL", "BREATH",
        "CHASE", "COMET", "BOUNCE", "WAVE", "CENTER_OUT", "OUT_CENTER", "SPARKLE",
        "VU_METER", "FILL_PROGRESS", "SEGMENT_STROBE", "ALTERNATE", "SPLIT_COLOR", "STUTTER" };
    return (e >= 0 && e < PixCount) ? QString::fromLatin1(names[e]) : QString();
}

QString alternationName(int a)
{
    static const char *const names[] = { "UNISON", "ODD_EVEN", "LEFT_RIGHT",
        "SEQUENTIAL", "CENTER_OUT", "RANDOM_NR" };
    return (a >= 0 && a < AltCount) ? QString::fromLatin1(names[a]) : QString();
}

QString fieldName(int f)
{
    static const char *const names[] = { "NONE", "PLANE_WAVE", "RADIAL_WAVE_OUT",
        "RADIAL_WAVE_IN", "ROTARY_SWEEP", "HEIGHT_RISE", "GRADIENT", "SPLIT",
        "ZONE_HIGHLIGHT", "NOISE", "SCATTER", "PATH_CHASE" };
    return (f >= 0 && f < FieldCount) ? QString::fromLatin1(names[f]) : QString();
}

/*****************************************************************************
 * Envelopes (Section 4.4)
 *****************************************************************************/

double envelopeLengthBeats(int env, double beatSeconds)
{
    const double b = qMax(0.05, beatSeconds);
    switch (env)
    {
    case EnvSnap: return qMax(b / 8.0, 0.05) / b;
    case EnvPulse: return qBound(0.08, b / 4.0, 0.30) / b;
    case EnvPunch: return 1.0 / 16.0 + 0.5 * 2.0;
    case EnvAfterglow: return 5.0;
    case EnvSwell: return 2.0;
    case EnvBreath: return 1e9;
    case EnvRamp: return 1.0;
    default: return 1.0;
    }
}

double envelopeValue(int env, double beatsSince, double beatSeconds)
{
    if (beatsSince < 0.0)
        return 0.0;
    const double b = qMax(0.05, beatSeconds);
    switch (env)
    {
    case EnvSnap:
    {
        const double len = qMax(b / 8.0, 0.05) / b;
        return beatsSince >= len ? 0.0 : 1.0 - beatsSince / len;
    }
    case EnvPulse:
    {
        // long enough to be seen at 30 frames per second: a pulse has to cover
        // 5 frames or more, otherwise a kick is just one bright frame
        const double len = qBound(0.18, b * 0.6, 0.40) / b;
        if (beatsSince >= len)
            return 0.0;
        const double x = beatsSince / len;
        return std::exp(-2.5 * x) * (1.0 - x * x);
    }
    case EnvPunch:
    {
        const double hold = 1.0 / 16.0;
        if (beatsSince <= hold)
            return 1.0;
        const double t = beatsSince - hold;
        // decay 1/2 beat time constant, cut at ~1 beat
        if (t > 1.0)
            return 0.0;
        return std::exp(-t / 0.25) * (1.0 - t);
    }
    case EnvAfterglow:
    {
        if (beatsSince > 5.0)
            return 0.0;
        return std::exp(-beatsSince / 1.0);
    }
    case EnvSwell:
        if (beatsSince < 1.0)
            return std::sin(M_PI_2 * beatsSince);
        if (beatsSince < 2.0)
            return std::cos(M_PI_2 * (beatsSince - 1.0));
        return 0.0;
    case EnvBreath:
        return 0.5 - 0.5 * std::cos(2.0 * M_PI * beatsSince / 4.0);
    case EnvRamp:
        return clamp01(beatsSince);
    default:
        return 0.0;
    }
}

/*****************************************************************************
 * Colour
 *****************************************************************************/

QColor kelvinToRgb(int kelvin)
{
    const double t = qBound(1000, kelvin, 40000) / 100.0;
    double r, g, b;
    if (t <= 66.0)
    {
        r = 255.0;
        g = 99.4708025861 * std::log(t) - 161.1195681661;
        b = t <= 19.0 ? 0.0 : 138.5177312231 * std::log(t - 10.0) - 305.0447927307;
    }
    else
    {
        r = 329.698727446 * std::pow(t - 60.0, -0.1332047592);
        g = 288.1221695283 * std::pow(t - 60.0, -0.0755148492);
        b = 255.0;
    }
    return QColor(qBound(0, int(r), 255), qBound(0, int(g), 255), qBound(0, int(b), 255));
}

QColor LightColor::toRgb() const
{
    if (uv)
        return QColor(110, 0, 255);
    if (sat < 0.08)
        return kelvinToRgb(cct);
    QColor c;
    c.setHsvF(wrapHue(hue) / 360.0, clamp01(sat), 1.0);
    return c;
}

LightColor LightColor::mix(const LightColor &a, const LightColor &b, double t)
{
    t = clamp01(t);
    if (t <= 0.0001)
        return a;
    if (t >= 0.9999)
        return b;
    LightColor out;
    out.uv = t < 0.5 ? a.uv : b.uv;
    out.cct = int(lerp(a.cct, b.cct, t));
    if (a.isWhite() && b.isWhite() == false)
    {
        out.hue = b.hue;
        out.sat = lerp(a.sat, b.sat, t);
        return out;
    }
    if (b.isWhite() && a.isWhite() == false)
    {
        out.hue = a.hue;
        out.sat = lerp(a.sat, b.sat, t);
        return out;
    }
    const double d = hueDelta(a.hue, b.hue);
    out.hue = wrapHue(a.hue + d * t);
    double s = lerp(a.sat, b.sat, t);
    if (qAbs(d) > 150.0)
    {
        // desaturated midpoint for complementary pairs
        const double dip = 1.0 - std::sin(M_PI * t) * 0.85;
        s *= dip;
    }
    out.sat = s;
    return out;
}

} // namespace MusicMode
