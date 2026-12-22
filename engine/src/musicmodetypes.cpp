/*
  Q Light Controller Plus
  musicmodetypes.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtMath>
#include <QMap>

#include "musicmodetypes.h"

namespace MusicMode
{

/*****************************************************************************
 * Name tables
 *****************************************************************************/

namespace
{

struct SectionName { SectionType type; const char *name; };
static const SectionName kSectionNames[] = {
    { SectionType::Silence, "SILENCE" },
    { SectionType::Intro, "INTRO" },
    { SectionType::Verse, "VERSE" },
    { SectionType::PreChorus, "PRE_CHORUS" },
    { SectionType::Build, "BUILD" },
    { SectionType::Drop, "DROP" },
    { SectionType::Chorus, "CHORUS" },
    { SectionType::Groove, "GROOVE" },
    { SectionType::Breakdown, "BREAKDOWN" },
    { SectionType::Bridge, "BRIDGE" },
    { SectionType::Solo, "SOLO" },
    { SectionType::Outro, "OUTRO" },
    { SectionType::Unknown, "UNKNOWN" }
};

struct EventName { EventType type; const char *name; };
static const EventName kEventNames[] = {
    { EventType::Beat, "BEAT" },
    { EventType::Downbeat, "DOWNBEAT" },
    { EventType::PhraseStart, "PHRASE_START" },
    { EventType::Kick, "KICK" },
    { EventType::Snare, "SNARE" },
    { EventType::Hat, "HAT" },
    { EventType::Perc, "PERC" },
    { EventType::BassHit, "BASS_HIT" },
    { EventType::Impact, "IMPACT" },
    { EventType::Riser, "RISER" },
    { EventType::Downlifter, "DOWNLIFTER" },
    { EventType::Fill, "FILL" },
    { EventType::Cut, "CUT" },
    { EventType::DropHit, "DROP_HIT" },
    { EventType::VocalIn, "VOCAL_IN" },
    { EventType::VocalOut, "VOCAL_OUT" },
    { EventType::KeyChange, "KEY_CHANGE" },
    { EventType::DjFx, "DJ_FX" },
    { EventType::Unknown, "UNKNOWN" }
};

static QString normalised(const QString &text)
{
    QString t = text.trimmed().toUpper();
    t.replace('-', '_');
    t.replace(' ', '_');
    return t;
}

} // namespace

QString sectionTypeName(SectionType type)
{
    for (const SectionName &n : kSectionNames)
        if (n.type == type)
            return QString::fromLatin1(n.name);
    return QStringLiteral("UNKNOWN");
}

SectionType sectionTypeFromString(const QString &text)
{
    const QString t = normalised(text);
    for (const SectionName &n : kSectionNames)
        if (t == QLatin1String(n.name))
            return n.type;

    // Labels of other analysers (Appendix B) and loose spellings.
    const QString l = text.trimmed().toLower();
    if (l.isEmpty())
        return SectionType::Unknown;
    if (l.startsWith("intro")) return SectionType::Intro;
    if (l.startsWith("outro") || l == "end" || l == "ending") return SectionType::Outro;
    if (l.contains("pre-chorus") || l.contains("prechorus") || l.contains("pre chorus")
            || l == "middle" || l == "lift")
        return SectionType::PreChorus;
    if (l.contains("build") || l.contains("riser") || l == "up" || l.startsWith("up "))
        return SectionType::Build;
    if (l.contains("drop")) return SectionType::Drop;
    if (l.contains("chorus") || l.contains("refrain") || l.contains("hook")
            || l == "main 1" || l == "main1")
        return SectionType::Chorus;
    if (l.contains("breakdown") || l == "break" || l == "down")
        return SectionType::Breakdown;
    if (l.contains("bridge") || l.contains("interlude")) return SectionType::Bridge;
    if (l.contains("solo") || l.contains("instrumental")) return SectionType::Solo;
    if (l.contains("verse") || l == "main 2" || l == "main2") return SectionType::Verse;
    if (l.contains("groove") || l == "main" || l.contains("body")) return SectionType::Groove;
    if (l.contains("silence") || l == "gap") return SectionType::Silence;
    return SectionType::Unknown;
}

QString eventTypeName(EventType type)
{
    for (const EventName &n : kEventNames)
        if (n.type == type)
            return QString::fromLatin1(n.name);
    return QStringLiteral("UNKNOWN");
}

EventType eventTypeFromString(const QString &text)
{
    const QString t = normalised(text);
    for (const EventName &n : kEventNames)
        if (t == QLatin1String(n.name))
            return n.type;
    if (t == "CLAP" || t == "RIM") return EventType::Snare;
    if (t == "HIHAT" || t == "HI_HAT" || t == "CYMBAL") return EventType::Hat;
    if (t == "CRASH" || t == "HIT") return EventType::Impact;
    if (t == "DROP") return EventType::DropHit;
    if (t == "BASS") return EventType::BassHit;
    return EventType::Unknown;
}

QString djFxName(DjFxType type)
{
    switch (type)
    {
    case DjFxType::HighPass: return QStringLiteral("HPF");
    case DjFxType::LowPass: return QStringLiteral("LPF");
    case DjFxType::Echo: return QStringLiteral("ECHO");
    case DjFxType::LoopRoll: return QStringLiteral("LOOP_ROLL");
    case DjFxType::Loop: return QStringLiteral("LOOP");
    case DjFxType::Brake: return QStringLiteral("BRAKE");
    case DjFxType::EqLowKill: return QStringLiteral("EQ_LOW_KILL");
    case DjFxType::Reverb: return QStringLiteral("REVERB");
    case DjFxType::Scratch: return QStringLiteral("SCRATCH");
    case DjFxType::None:
    default: return QStringLiteral("NONE");
    }
}

DjFxType djFxFromString(const QString &text)
{
    const QString t = normalised(text);
    if (t == "HPF" || t == "HIGH_PASS" || t == "HIGHPASS") return DjFxType::HighPass;
    if (t == "LPF" || t == "LOW_PASS" || t == "LOWPASS") return DjFxType::LowPass;
    if (t == "ECHO" || t == "DELAY" || t == "ECHO_OUT") return DjFxType::Echo;
    if (t == "LOOP_ROLL" || t == "BEAT_REPEAT" || t == "ROLL") return DjFxType::LoopRoll;
    if (t == "LOOP") return DjFxType::Loop;
    if (t == "BRAKE" || t == "SPIN_BACK" || t == "SPINBACK") return DjFxType::Brake;
    if (t == "EQ_LOW_KILL" || t == "LOW_KILL" || t == "BASS_KILL") return DjFxType::EqLowKill;
    if (t == "REVERB" || t == "WASH_OUT") return DjFxType::Reverb;
    if (t == "SCRATCH") return DjFxType::Scratch;
    return DjFxType::None;
}

QString genreName(GenreFamily family)
{
    switch (family)
    {
    case GenreFamily::House: return QStringLiteral("HOUSE");
    case GenreFamily::Techno: return QStringLiteral("TECHNO");
    case GenreFamily::Trance: return QStringLiteral("TRANCE");
    case GenreFamily::Edm: return QStringLiteral("EDM");
    case GenreFamily::Bass: return QStringLiteral("BASS");
    case GenreFamily::Dnb: return QStringLiteral("DNB");
    case GenreFamily::Hard: return QStringLiteral("HARD");
    case GenreFamily::HipHop: return QStringLiteral("HIPHOP");
    case GenreFamily::RnbSoul: return QStringLiteral("RNB_SOUL");
    case GenreFamily::Pop: return QStringLiteral("POP");
    case GenreFamily::Rock: return QStringLiteral("ROCK");
    case GenreFamily::LatinAfro: return QStringLiteral("LATIN_AFRO");
    case GenreFamily::Party: return QStringLiteral("PARTY");
    case GenreFamily::Ballad: return QStringLiteral("BALLAD");
    case GenreFamily::Ambient: return QStringLiteral("AMBIENT");
    case GenreFamily::Orchestral: return QStringLiteral("ORCHESTRAL");
    case GenreFamily::Universal:
    default: return QStringLiteral("UNIVERSAL");
    }
}

GenreFamily genreFromString(const QString &text)
{
    const QString t = normalised(text);
    for (int i = 0; i < int(GenreFamily::Count); i++)
        if (genreName(GenreFamily(i)) == t)
            return GenreFamily(i);
    if (t == "RNB" || t == "SOUL") return GenreFamily::RnbSoul;
    if (t == "HIP_HOP") return GenreFamily::HipHop;
    if (t == "LATIN" || t == "AFRO") return GenreFamily::LatinAfro;
    if (t == "DRUM_AND_BASS" || t == "DNB" || t == "D&B") return GenreFamily::Dnb;
    return genreFromText(text);
}

GenreFamily genreFromText(const QString &rawText, double *confidence)
{
    struct Keyword { const char *needle; GenreFamily family; };
    // Order matters: more specific needles first.
    static const Keyword kKeywords[] = {
        { "drum and bass", GenreFamily::Dnb }, { "drum & bass", GenreFamily::Dnb },
        { "drum'n'bass", GenreFamily::Dnb }, { "dnb", GenreFamily::Dnb },
        { "jungle", GenreFamily::Dnb }, { "breakbeat", GenreFamily::Dnb },
        { "hardstyle", GenreFamily::Hard }, { "hardcore", GenreFamily::Hard },
        { "gabber", GenreFamily::Hard }, { "hard dance", GenreFamily::Hard },
        { "dubstep", GenreFamily::Bass }, { "riddim", GenreFamily::Bass },
        { "bass house", GenreFamily::Bass }, { "trap edm", GenreFamily::Bass },
        { "techno", GenreFamily::Techno }, { "minimal", GenreFamily::Techno },
        { "industrial", GenreFamily::Techno },
        { "trance", GenreFamily::Trance }, { "progressive", GenreFamily::Trance },
        { "melodic", GenreFamily::Trance },
        { "big room", GenreFamily::Edm }, { "electro house", GenreFamily::Edm },
        { "future house", GenreFamily::Edm }, { "edm", GenreFamily::Edm },
        { "electro", GenreFamily::Edm }, { "dance", GenreFamily::Edm },
        { "deep house", GenreFamily::House }, { "tech house", GenreFamily::House },
        { "nu disco", GenreFamily::House }, { "nu-disco", GenreFamily::House },
        { "house", GenreFamily::House }, { "disco", GenreFamily::House },
        { "hip hop", GenreFamily::HipHop }, { "hip-hop", GenreFamily::HipHop },
        { "hiphop", GenreFamily::HipHop }, { "rap", GenreFamily::HipHop },
        { "trap", GenreFamily::HipHop }, { "drill", GenreFamily::HipHop },
        { "r&b", GenreFamily::RnbSoul }, { "rnb", GenreFamily::RnbSoul },
        { "soul", GenreFamily::RnbSoul }, { "funk", GenreFamily::RnbSoul },
        { "reggaeton", GenreFamily::LatinAfro }, { "latin", GenreFamily::LatinAfro },
        { "dancehall", GenreFamily::LatinAfro }, { "afro", GenreFamily::LatinAfro },
        { "amapiano", GenreFamily::LatinAfro }, { "reggae", GenreFamily::LatinAfro },
        { "salsa", GenreFamily::LatinAfro }, { "bachata", GenreFamily::LatinAfro },
        { "schlager", GenreFamily::Party }, { "apres", GenreFamily::Party },
        { "après", GenreFamily::Party }, { "oldies", GenreFamily::Party },
        { "party", GenreFamily::Party }, { "discofox", GenreFamily::Party },
        { "disco-fox", GenreFamily::Party }, { "karneval", GenreFamily::Party },
        { "metal", GenreFamily::Rock }, { "punk", GenreFamily::Rock },
        { "rock", GenreFamily::Rock }, { "indie", GenreFamily::Rock },
        { "grunge", GenreFamily::Rock },
        { "ballad", GenreFamily::Ballad }, { "acoustic", GenreFamily::Ballad },
        { "singer-songwriter", GenreFamily::Ballad }, { "folk", GenreFamily::Ballad },
        { "slow", GenreFamily::Ballad }, { "love song", GenreFamily::Ballad },
        { "ambient", GenreFamily::Ambient }, { "chill", GenreFamily::Ambient },
        { "lounge", GenreFamily::Ambient }, { "downtempo", GenreFamily::Ambient },
        { "lo-fi", GenreFamily::Ambient }, { "lofi", GenreFamily::Ambient },
        { "jazz", GenreFamily::Ambient },
        { "classical", GenreFamily::Orchestral }, { "orchestral", GenreFamily::Orchestral },
        { "soundtrack", GenreFamily::Orchestral }, { "film score", GenreFamily::Orchestral },
        { "k-pop", GenreFamily::Pop }, { "kpop", GenreFamily::Pop },
        { "pop", GenreFamily::Pop }
    };

    const QString text = rawText.toLower();
    if (confidence != NULL)
        *confidence = 0.0;
    if (text.trimmed().isEmpty())
        return GenreFamily::Universal;
    for (const Keyword &k : kKeywords)
    {
        if (text.contains(QString::fromUtf8(k.needle)))
        {
            if (confidence != NULL)
                *confidence = 0.7;
            return k.family;
        }
    }
    return GenreFamily::Universal;
}

QString fixtureClassName(FixtureClass cls)
{
    switch (cls)
    {
    case FixtureClass::MoverBeam: return QStringLiteral("MOVER_BEAM");
    case FixtureClass::MoverSpot: return QStringLiteral("MOVER_SPOT");
    case FixtureClass::MoverWash: return QStringLiteral("MOVER_WASH");
    case FixtureClass::MoverHybrid: return QStringLiteral("MOVER_HYBRID");
    case FixtureClass::LedPar: return QStringLiteral("LED_PAR");
    case FixtureClass::LedBar: return QStringLiteral("LED_BAR");
    case FixtureClass::LedBarPixel: return QStringLiteral("LED_BAR_PIXEL");
    case FixtureClass::LedFlood: return QStringLiteral("LED_FLOOD");
    case FixtureClass::SmartBulb: return QStringLiteral("SMART_BULB");
    case FixtureClass::Tungsten: return QStringLiteral("TUNGSTEN");
    case FixtureClass::Blinder: return QStringLiteral("BLINDER");
    case FixtureClass::Strobe: return QStringLiteral("STROBE");
    case FixtureClass::Hazer: return QStringLiteral("HAZER");
    case FixtureClass::Fogger: return QStringLiteral("FOGGER");
    case FixtureClass::Effect: return QStringLiteral("EFFECT");
    case FixtureClass::Unknown:
    default: return QStringLiteral("UNKNOWN");
    }
}

QString roleName(Role role)
{
    switch (role)
    {
    case Role::Air: return QStringLiteral("AIR");
    case Role::Wash: return QStringLiteral("WASH");
    case Role::Back: return QStringLiteral("BACK");
    case Role::Pixel: return QStringLiteral("PIXEL");
    case Role::Ambient: return QStringLiteral("AMBIENT");
    case Role::Warm: return QStringLiteral("WARM");
    case Role::Blinder: return QStringLiteral("BLINDER");
    case Role::Strobe: return QStringLiteral("STROBE");
    case Role::Focus: return QStringLiteral("FOCUS");
    case Role::Atmos: return QStringLiteral("ATMOS");
    case Role::Fx: return QStringLiteral("FX");
    case Role::Auto: return QStringLiteral("AUTO");
    case Role::None: return QStringLiteral("NONE");
    case Role::Count:
    default: return QStringLiteral("NONE");
    }
}

Role roleFromString(const QString &text)
{
    const QString t = normalised(text);
    if (t.isEmpty() || t == "AUTO") return Role::Auto;
    for (int i = 0; i < RoleCount; i++)
        if (roleName(Role(i)) == t)
            return Role(i);
    if (t == "NONE" || t == "OFF") return Role::None;
    return Role::Auto;
}

QString lookName(Look look)
{
    static const char *kNames[] = {
        "IDLE", "INTRO", "VERSE", "PRE_CHORUS", "BUILD", "PREDROP_SUCK",
        "DROP_DRIVE", "CHORUS", "GROOVE", "BREAKDOWN", "BRIDGE", "SOLO", "OUTRO",
        "CUT_BLACK", "PUNT", "HOUSE_LIGHTS", "SPEECH", "FIRST_DANCE", "ENTRANCE",
        "CAKE", "COUNTDOWN", "CELEBRATION", "SINGALONG", "VOCAL_FOCUS",
        "TECHNO_TUNNEL", "STROBE_STORM", "LIGHTNING", "RETRO_DISCO"
    };
    const int i = int(look);
    if (i < 0 || i >= int(Look::Count))
        return QStringLiteral("IDLE");
    return QString::fromLatin1(kNames[i]);
}

QString venueName(VenueProfile venue)
{
    switch (venue)
    {
    case VenueProfile::Home: return QStringLiteral("HOME");
    case VenueProfile::Event: return QStringLiteral("EVENT");
    case VenueProfile::Stage: return QStringLiteral("STAGE");
    case VenueProfile::Club:
    default: return QStringLiteral("CLUB");
    }
}

VenueProfile venueFromString(const QString &text)
{
    const QString t = normalised(text);
    if (t == "HOME" || t == "PARTY_ROOM") return VenueProfile::Home;
    if (t == "EVENT" || t == "MOBILE") return VenueProfile::Event;
    if (t == "STAGE" || t == "FESTIVAL") return VenueProfile::Stage;
    return VenueProfile::Club;
}

QString momentName(Moment moment)
{
    switch (moment)
    {
    case Moment::Speech: return QStringLiteral("SPEECH");
    case Moment::FirstDance: return QStringLiteral("FIRST_DANCE");
    case Moment::Entrance: return QStringLiteral("ENTRANCE");
    case Moment::Cake: return QStringLiteral("CAKE");
    case Moment::Countdown: return QStringLiteral("COUNTDOWN");
    case Moment::LastSong: return QStringLiteral("LAST_SONG");
    case Moment::SlowSong: return QStringLiteral("SLOW_SONG");
    case Moment::None:
    default: return QStringLiteral("NONE");
    }
}

Moment momentFromString(const QString &text)
{
    const QString t = normalised(text);
    if (t == "SPEECH") return Moment::Speech;
    if (t == "FIRST_DANCE") return Moment::FirstDance;
    if (t == "ENTRANCE") return Moment::Entrance;
    if (t == "CAKE" || t == "SURPRISE") return Moment::Cake;
    if (t == "COUNTDOWN") return Moment::Countdown;
    if (t == "LAST_SONG") return Moment::LastSong;
    if (t == "SLOW_SONG") return Moment::SlowSong;
    return Moment::None;
}

QString layoutLevelName(LayoutLevel level)
{
    switch (level)
    {
    case LayoutLevel::L1: return QStringLiteral("L1 (2D)");
    case LayoutLevel::L2: return QStringLiteral("L2 (3D)");
    case LayoutLevel::L3: return QStringLiteral("L3 (calibrated)");
    case LayoutLevel::L0:
    default: return QStringLiteral("L0 (no positions)");
    }
}

/*****************************************************************************
 * Colours
 *****************************************************************************/

static QColor kelvinToColor(double kelvin)
{
    // Tanner Helland approximation, good enough for previews and RGB mixing.
    const double t = qBound(1000.0, kelvin, 40000.0) / 100.0;
    double r, g, b;
    if (t <= 66.0)
    {
        r = 255.0;
        g = 99.4708025861 * std::log(t) - 161.1195681661;
        b = (t <= 19.0) ? 0.0 : 138.5177312231 * std::log(t - 10.0) - 305.0447927307;
    }
    else
    {
        r = 329.698727446 * std::pow(t - 60.0, -0.1332047592);
        g = 288.1221695283 * std::pow(t - 60.0, -0.0755148492);
        b = 255.0;
    }
    return QColor(int(qBound(0.0, r, 255.0)), int(qBound(0.0, g, 255.0)),
                  int(qBound(0.0, b, 255.0)));
}

QColor SlotColor::toColor() const
{
    if (isWhite())
        return kelvinToColor(cct);
    QColor c;
    c.setHsvF(qBound(0.0, std::fmod(hue + 360.0, 360.0) / 360.0, 0.9999),
              qBound(0.0, sat, 1.0), 1.0);
    return c;
}

SlotColor Palette::slot(Slot s) const
{
    switch (s)
    {
    case Slot::P1: return p1;
    case Slot::P2: return p2;
    case Slot::P3: return p3;
    case Slot::Acc: return acc;
    case Slot::Floor:
    {
        SlotColor f = p1;
        if (f.isWhite() == false)
            f.sat = qMax(0.0, f.sat - 0.4);
        return f;
    }
    case Slot::WarmWhite: return SlotColor::white(3200);
    case Slot::NeutralWhite:
    default: return SlotColor::white(4000);
    }
}

const QList<Palette> &paletteLibrary()
{
    static QList<Palette> lib;
    if (lib.isEmpty() == false)
        return lib;

    auto make = [](const char *id, SlotColor p1, SlotColor p2, SlotColor p3,
                   SlotColor acc, double v, double a,
                   QList<GenreFamily> affinity, bool rotating = false)
    {
        Palette p;
        p.id = QString::fromLatin1(id);
        p.p1 = p1; p.p2 = p2; p.p3 = p3; p.acc = acc;
        p.valence = v; p.arousal = a;
        p.affinity = affinity;
        p.rotating = rotating;
        return p;
    };
    typedef GenreFamily G;
    lib << make("ICE_BLUE", SlotColor(210, 0.8), SlotColor(185, 0.9), SlotColor(260, 0.7),
                SlotColor::white(6500), 0.40, 0.55, { G::Techno, G::Trance, G::Dnb });
    lib << make("DEEP_OCEAN", SlotColor(225, 1.0), SlotColor(175, 0.8), SlotColor(280, 0.8),
                SlotColor::white(5600), 0.35, 0.35, { G::Ambient, G::Trance, G::Ballad });
    lib << make("SUNSET", SlotColor(30, 1.0), SlotColor(330, 0.9), SlotColor(270, 0.7),
                SlotColor::white(3200), 0.75, 0.60, { G::House, G::Pop, G::Trance });
    lib << make("GOLDEN_HOUR", SlotColor(38, 0.7), SlotColor(20, 0.9), SlotColor(0, 0.6),
                SlotColor::white(2700), 0.80, 0.30, { G::RnbSoul, G::Ballad });
    lib << make("INFERNO", SlotColor(0, 1.0), SlotColor(20, 1.0), SlotColor(40, 1.0),
                SlotColor::white(5600), 0.30, 0.90, { G::Rock, G::Hard, G::HipHop });
    lib << make("RED_MONO", SlotColor(0, 1.0), SlotColor(0, 1.0), SlotColor(350, 1.0),
                SlotColor::white(6500), 0.20, 0.80, { G::Techno });
    lib << make("PURE_WHITE", SlotColor::white(5600), SlotColor::white(6500), SlotColor::white(3200),
                SlotColor::white(6500), 0.50, 0.70, { G::Techno, G::Rock });
    lib << make("ACID", SlotColor(95, 1.0), SlotColor(280, 1.0), SlotColor(180, 1.0),
                SlotColor::white(6500), 0.60, 0.85, { G::Bass, G::Edm });
    lib << make("ROYAL", SlotColor(275, 0.9), SlotColor(45, 0.9), SlotColor(220, 0.8),
                SlotColor::white(3200), 0.60, 0.60, { G::HipHop, G::RnbSoul });
    lib << make("CANDY", SlotColor(320, 0.7), SlotColor(185, 0.7), SlotColor(50, 0.6),
                SlotColor::white(5600), 0.90, 0.70, { G::Pop, G::Party });
    lib << make("TROPICAL", SlotColor(160, 0.9), SlotColor(35, 1.0), SlotColor(320, 0.9),
                SlotColor::white(3200), 0.85, 0.70, { G::LatinAfro });
    lib << make("FOREST", SlotColor(130, 0.8), SlotColor(60, 0.7), SlotColor(30, 0.9),
                SlotColor::white(4000), 0.60, 0.40, { G::LatinAfro, G::Ambient });
    lib << make("UV_NIGHT", SlotColor::ultraViolet(), SlotColor(300, 1.0), SlotColor(200, 0.9),
                SlotColor::ultraViolet(), 0.40, 0.60, { G::House });
    lib << make("NEON_CLASH", SlotColor(300, 1.0), SlotColor(120, 1.0), SlotColor(200, 1.0),
                SlotColor::white(6500), 0.70, 0.90, { G::Edm, G::Bass, G::Hard });
    lib << make("RAINBOW_PARTY", SlotColor(0, 1.0), SlotColor(180, 1.0), SlotColor(120, 1.0),
                SlotColor::white(5600), 0.95, 0.80, { G::Party }, true);
    lib << make("MIDNIGHT_ROSE", SlotColor(345, 0.8), SlotColor(260, 0.7), SlotColor(220, 0.7),
                SlotColor::white(3200), 0.35, 0.30, { G::Ballad, G::RnbSoul });
    return lib;
}

const Palette *paletteById(const QString &id)
{
    const QString t = normalised(id);
    for (const Palette &p : paletteLibrary())
        if (p.id == t)
            return &p;
    return NULL;
}

QStringList paletteIdsForBank(int bank)
{
    switch (bank)
    {
    case 1: return { "ICE_BLUE", "DEEP_OCEAN" };
    case 2: return { "FOREST", "GOLDEN_HOUR" };
    case 3: return { "INFERNO", "SUNSET" };
    case 5: return { "GOLDEN_HOUR", "SUNSET" };
    case 6: return { "NEON_CLASH", "CANDY" };
    case 7: return { "UV_NIGHT" };
    case 8: return { "RED_MONO", "PURE_WHITE" };
    default: return QStringList();
    }
}

Palette harmonicPalette(const QString &camelot, const Palette &moodPalette)
{
    Palette p = moodPalette;
    const QString c = camelot.trimmed().toUpper();
    bool ok = false;
    const int number = c.left(c.size() - 1).toInt(&ok);
    if (ok == false || number < 1 || number > 12)
        return p;
    const bool minor = c.endsWith('A');
    const double hue1 = (number - 1) * 30.0;
    const double sat = qBound(0.5, (moodPalette.p1.isWhite() ? 0.9 : moodPalette.p1.sat)
                              - (minor ? 0.1 : 0.0), 1.0);
    p.id = QStringLiteral("HARMONIC_") + c;
    p.p1 = SlotColor(hue1, sat);
    p.p2 = SlotColor(std::fmod(hue1 + 150.0, 360.0), sat);
    p.p3 = SlotColor(std::fmod(hue1 + 60.0, 360.0), sat);
    p.acc = SlotColor::white(minor ? 3200 : 6500);
    p.rotating = false;
    return p;
}

/*****************************************************************************
 * Genre profiles
 *****************************************************************************/

GenreParams genreParams(GenreFamily family)
{
    GenreParams g;
    auto set = [&g](double ms, double msz, double pd, double ad, double st,
                    int hues, double wh, double cad, double hz, double wm,
                    QStringList palettes)
    {
        g.moveSpeed = ms; g.moveSize = msz; g.pulseDepth = pd;
        g.accentDensity = ad; g.strobe = st; g.maxHues = hues; g.white = wh;
        g.cadence = cad; g.haze = hz; g.warm = wm; g.palettes = palettes;
    };
    switch (family)
    {
    case GenreFamily::House:
        set(1.0, 0.9, 0.9, 1.0, 0.4, 2, 0.3, 1.0, 0.5, 0.5,
            { "SUNSET", "UV_NIGHT", "CANDY", "GOLDEN_HOUR", "RAINBOW_PARTY" });
        break;
    case GenreFamily::Techno:
        set(0.8, 1.0, 1.0, 0.8, 0.9, 1, 0.7, 2.0, 0.8, 0.1,
            { "RED_MONO", "PURE_WHITE", "ICE_BLUE", "UV_NIGHT" });
        break;
    case GenreFamily::Trance:
        set(0.9, 1.0, 0.7, 0.7, 0.6, 2, 0.4, 2.0, 0.8, 0.2,
            { "ICE_BLUE", "DEEP_OCEAN", "SUNSET", "MIDNIGHT_ROSE" });
        break;
    case GenreFamily::Edm:
        set(1.2, 1.0, 1.0, 1.2, 0.8, 3, 0.5, 0.5, 0.7, 0.2,
            { "NEON_CLASH", "ACID", "CANDY", "INFERNO" });
        break;
    case GenreFamily::Bass:
        set(0.7, 1.0, 1.0, 1.3, 0.9, 2, 0.5, 0.5, 0.7, 0.1,
            { "ACID", "INFERNO", "NEON_CLASH", "UV_NIGHT" });
        g.halfTime = true;
        break;
    case GenreFamily::Dnb:
        set(1.0, 1.0, 0.9, 1.1, 0.7, 2, 0.4, 1.0, 0.7, 0.1,
            { "ACID", "ICE_BLUE", "INFERNO", "NEON_CLASH" });
        break;
    case GenreFamily::Hard:
        set(1.2, 1.0, 1.2, 1.2, 0.9, 2, 0.6, 0.5, 0.8, 0.1,
            { "INFERNO", "RED_MONO", "NEON_CLASH" });
        break;
    case GenreFamily::HipHop:
        set(0.6, 0.8, 1.0, 1.0, 0.5, 2, 0.3, 1.0, 0.4, 0.6,
            { "ROYAL", "GOLDEN_HOUR", "UV_NIGHT", "INFERNO", "MIDNIGHT_ROSE" });
        break;
    case GenreFamily::RnbSoul:
        set(0.6, 0.7, 0.6, 0.6, 0.1, 2, 0.2, 1.0, 0.3, 0.8,
            { "GOLDEN_HOUR", "ROYAL", "MIDNIGHT_ROSE", "SUNSET" });
        break;
    case GenreFamily::Pop:
        set(1.0, 0.9, 0.9, 1.0, 0.5, 3, 0.4, 1.0, 0.5, 0.4,
            { "CANDY", "SUNSET", "NEON_CLASH", "TROPICAL" });
        break;
    case GenreFamily::Rock:
        set(0.9, 1.0, 1.0, 1.2, 0.6, 2, 0.7, 1.0, 0.6, 0.8,
            { "INFERNO", "PURE_WHITE", "ICE_BLUE", "GOLDEN_HOUR" });
        break;
    case GenreFamily::LatinAfro:
        set(1.0, 0.9, 0.9, 0.9, 0.3, 3, 0.3, 1.0, 0.4, 0.6,
            { "TROPICAL", "SUNSET", "FOREST", "CANDY" });
        break;
    case GenreFamily::Party:
        set(1.0, 1.0, 1.0, 0.8, 0.3, 4, 0.3, 1.0, 0.3, 0.6,
            { "RAINBOW_PARTY", "CANDY", "SUNSET", "GOLDEN_HOUR" });
        break;
    case GenreFamily::Ballad:
        set(0.3, 0.6, 0.1, 0.2, 0.0, 2, 0.2, 2.0, 0.4, 0.9,
            { "GOLDEN_HOUR", "MIDNIGHT_ROSE", "DEEP_OCEAN", "SUNSET" });
        break;
    case GenreFamily::Ambient:
        set(0.3, 0.7, 0.2, 0.2, 0.0, 2, 0.1, 2.0, 0.5, 0.5,
            { "DEEP_OCEAN", "FOREST", "GOLDEN_HOUR", "ICE_BLUE" });
        break;
    case GenreFamily::Orchestral:
        set(0.4, 0.8, 0.0, 0.3, 0.0, 2, 0.3, 2.0, 0.5, 0.6, QStringList());
        break;
    case GenreFamily::Universal:
    case GenreFamily::Count:
    default:
        set(0.8, 0.8, 0.8, 0.8, 0.4, 2, 0.4, 1.0, 0.5, 0.4, QStringList());
        break;
    }
    return g;
}

GenreParams blendGenre(GenreFamily family, double confidence)
{
    const GenreParams u = genreParams(GenreFamily::Universal);
    const GenreParams f = genreParams(family);
    const double c = qBound(0.0, confidence, 1.0);
    auto mix = [c](double a, double b) { return a + c * (b - a); };
    GenreParams g;
    g.moveSpeed = mix(u.moveSpeed, f.moveSpeed);
    g.moveSize = mix(u.moveSize, f.moveSize);
    g.pulseDepth = mix(u.pulseDepth, f.pulseDepth);
    g.accentDensity = mix(u.accentDensity, f.accentDensity);
    g.strobe = mix(u.strobe, f.strobe);
    g.maxHues = c >= 0.5 ? f.maxHues : u.maxHues;
    g.white = mix(u.white, f.white);
    g.cadence = mix(u.cadence, f.cadence);
    g.haze = mix(u.haze, f.haze);
    g.warm = mix(u.warm, f.warm);
    g.halfTime = c >= 0.5 ? f.halfTime : false;
    g.palettes = c >= 0.3 ? f.palettes : QStringList();
    return g;
}

/*****************************************************************************
 * Venue profiles
 *****************************************************************************/

VenueParams venueParams(VenueProfile venue)
{
    VenueParams v;
    switch (venue)
    {
    case VenueProfile::Home:
        v = { 0.70, 3.0, 0.0, 2.0, 4.0, false, 0.5, 1, false, 0.35, 0.10, false,
              0.03, 4.0, 0.60, 0, 0.5 };
        break;
    case VenueProfile::Event:
        v = { 0.90, 3.0, 0.0, 2.0, 6.0, true, 0.5, 2, false, 0.50, 0.20, false,
              0.05, 2.0, 0.80, 1, 0.7 };
        break;
    case VenueProfile::Stage:
        v = { 1.00, 3.0, 10.0, 6.0, 15.0, true, 1.0, 6, true, 1.00, 0.60, true,
              0.05, 4.0, 1.00, 2, 1.2 };
        break;
    case VenueProfile::Club:
    default:
        v = { 1.00, 3.0, 10.0, 4.0, 10.0, true, 1.0, 4, false, 1.00, 0.40, true,
              0.05, 4.0, 1.00, 2, 1.0 };
        break;
    }
    return v;
}

/*****************************************************************************
 * Envelopes
 *****************************************************************************/

double envelopeLength(Envelope env, double beatSec)
{
    const double b = qMax(0.05, beatSec);
    switch (env)
    {
    case Envelope::Snap: return qMax(0.05, b / 8.0);
    case Envelope::Pulse: return qBound(0.08, b / 4.0, 0.30);
    case Envelope::Punch: return b / 16.0 + b * 0.5 * 2.0;
    case Envelope::Afterglow: return b * 4.0;
    case Envelope::Swell: return b * 2.0;
    case Envelope::Breath:
    case Envelope::Ramp:
    default: return b;
    }
}

double envelopeValue(Envelope env, double dt, double beatSec)
{
    if (dt < 0.0)
        return 0.0;
    const double b = qMax(0.05, beatSec);
    switch (env)
    {
    case Envelope::Snap:
    {
        const double len = qMax(0.05, b / 8.0);
        return dt >= len ? 0.0 : 1.0 - dt / len;
    }
    case Envelope::Pulse:
    {
        const double len = qBound(0.08, b / 4.0, 0.30);
        if (dt >= len)
            return 0.0;
        // exponential to ~0 at the end of the window
        return std::exp(-4.0 * dt / len) * (1.0 - dt / len * 0.02);
    }
    case Envelope::Punch:
    {
        const double hold = b / 16.0;
        if (dt <= hold)
            return 1.0;
        const double t = dt - hold;
        const double len = b * 0.5;
        if (t >= len * 2.0)
            return 0.0;
        return std::exp(-3.0 * t / len);
    }
    case Envelope::Afterglow:
    {
        if (dt >= b * 4.0)
            return 0.0;
        return std::exp(-dt / b);
    }
    case Envelope::Swell:
    {
        if (dt >= 2.0 * b)
            return 0.0;
        return std::sin(M_PI * dt / (2.0 * b));
    }
    case Envelope::Breath:
        return 0.5 - 0.5 * std::cos(2.0 * M_PI * dt / (b * 4.0));
    case Envelope::Ramp:
    default:
        return qBound(0.0, dt / b, 1.0);
    }
}

/*****************************************************************************
 * Parameters
 *****************************************************************************/

Parameters::Parameters()
    : beatsPerBar(4)
    , phraseBars(8)
    , sectionMinBars(4)
    , feelFoldHigh(150.0)
    , feelFoldLow(80.0)
    , energyAttackBeats(1.0)
    , energyReleaseBeats(4.0)
    , energyNormWindow(60.0)
    , bandUpHoldBeats(2.0)
    , bandDownHoldBars(1.0)
    , silenceThresholdTime(1.5)
    , cutMinBeats(0.5)
    , confidenceR1(0.3)
    , confidenceR2(0.6)
    , confidenceR3(0.85)
    , lateHitToleranceBeats(0.25)
    , tungstenPreheat(0.07)
    , tungstenBumpMaxBpm(110.0)
    , tungstenLatency(0.2)
    , fogLatency(1.0)
    , fogCooldown(60.0)
    , fogMaxBurst(3.0)
    , blinderCooldownBars(8.0)
    , fullWhiteBudget(0.10)
    , flashCapHz(3.0)
    , redFlashCapHz(3.0)
    , largeAreaThreshold(0.25)
    , masterSwitchMargin(0.15)
    , masterSwitchHoldBeats(1.0)
    , freshnessMemory(3)
    , t0BudgetReserve(0.30)
    , strobeOverrideMax(4.0)
    , blinderOverrideMax(2.0)
    , fogOverrideMax(3.0)
    , mirrorTolerance(0.5)
    , clusterRadius(1.0)
    , heightLow(1.0)
    , heightHigh(2.5)
    , eyeLevelLow(1.2)
    , eyeLevelHigh(2.0)
    , waveTraverseMinBeats(0.25)
    , shockwaveTraverseBeats(0.25)
    , extentSoftEdge(1.0)
    , hazeEmulationBurst(1.5)
    , hazeEmulationInterval(180.0)
    , fogHeatup(480.0)
    , minDimmerlessLevel(0.08)
    , signalLossSeconds(2.0)
{
}

} // namespace MusicMode
