/*
  Q Light Controller Plus
  vclivemusicpreset.h

  A reusable boundary preset for the Live Music virtual console widget.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VCLIVEMUSICPRESET_H
#define VCLIVEMUSICPRESET_H

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QSharedPointer>
#include <QString>

#include "qlcinputsource.h"
#include "livemusicengine.h"
#include "mmtypes.h"
#include "mmcontrols.h"

class QXmlStreamReader;
class QXmlStreamWriter;

/** @addtogroup ui_vc_widgets
 * @{
 */

#define KXMLQLCVCLiveMusicPreset          QStringLiteral("Preset")
#define KXMLQLCVCLiveMusicPresetID        QStringLiteral("ID")
#define KXMLQLCVCLiveMusicPresetName      QStringLiteral("Name")
#define KXMLQLCVCLiveMusicFixture         QStringLiteral("Fixture")
#define KXMLQLCVCLiveMusicFixtureID       QStringLiteral("ID")
#define KXMLQLCVCLiveMusicAllChannels     QStringLiteral("AllChannels")
#define KXMLQLCVCLiveMusicChannel         QStringLiteral("Channel")
#define KXMLQLCVCLiveMusicIntensityLimit  QStringLiteral("IntensityLimit")
#define KXMLQLCVCLiveMusicMovementRange   QStringLiteral("MovementRange")
#define KXMLQLCVCLiveMusicInvertPan       QStringLiteral("InvertPan")
#define KXMLQLCVCLiveMusicInvertTilt      QStringLiteral("InvertTilt")
#define KXMLQLCVCLiveMusicSettings        QStringLiteral("Settings")
#define KXMLQLCVCLiveMusicStyle           QStringLiteral("Style")
#define KXMLQLCVCLiveMusicColorMode       QStringLiteral("ColorMode")
#define KXMLQLCVCLiveMusicMovementStyle   QStringLiteral("MovementStyle")
#define KXMLQLCVCLiveMusicEnergy          QStringLiteral("Energy")
#define KXMLQLCVCLiveMusicGlobalIntensity QStringLiteral("GlobalIntensity")
#define KXMLQLCVCLiveMusicGlobalMovement  QStringLiteral("GlobalMovement")
#define KXMLQLCVCLiveMusicAllowColor      QStringLiteral("AllowColor")
#define KXMLQLCVCLiveMusicAllowMovement   QStringLiteral("AllowMovement")
#define KXMLQLCVCLiveMusicAllowStrobe     QStringLiteral("AllowStrobe")
#define KXMLQLCVCLiveMusicAllowGobo       QStringLiteral("AllowGobo")
#define KXMLQLCVCLiveMusicAllowPrism      QStringLiteral("AllowPrism")
#define KXMLQLCVCLiveMusicAllowBeam       QStringLiteral("AllowBeam")
#define KXMLQLCVCLiveMusicAllowSmoke      QStringLiteral("AllowSmoke")
#define KXMLQLCVCLiveMusicChangeBars      QStringLiteral("ChangeBars")
#define KXMLQLCVCLiveMusicPrimaryColor    QStringLiteral("PrimaryColor")
#define KXMLQLCVCLiveMusicSecondaryColor  QStringLiteral("SecondaryColor")
#define KXMLQLCVCLiveMusicMaxStrobe       QStringLiteral("MaxStrobeSeconds")
#define KXMLQLCVCLiveMusicMaxFog          QStringLiteral("MaxFogSeconds")
#define KXMLQLCVCLiveMusicModel           QStringLiteral("Model")
#define KXMLQLCVCLiveMusicExcluded        QStringLiteral("Excluded")
#define KXMLQLCVCLiveMusicConcept         QStringLiteral("Concept")
#define KXMLQLCVCLiveMusicConceptRole     QStringLiteral("Role")

/** Settings of the screens (per preset). The screens themselves belong to the workspace. */
struct LiveMusicVisualSettings
{
    quint32 families = 0xffffffffu;     //!< mask of MusicMode::SceneFamily: worlds that may be shown
    double master = 1.0;                //!< 0..1
    bool safeMode = false;              //!< no flashes, calm camera, darker
    bool followBlackout = true;         //!< the BO button also darkens the screens
    bool stoppedCard = false;           //!< nothing plays: idle card instead of black
    bool idleCard = true;               //!< no planned show: idle card instead of black
    bool preview = false;               //!< small picture in the widget

    bool operator==(const LiveMusicVisualSettings &o) const
    {
        return families == o.families && master == o.master && safeMode == o.safeMode && followBlackout == o.followBlackout
                && stoppedCard == o.stoppedCard && idleCard == o.idleCard && preview == o.preview;
    }
};

/** Settings of the Music Mode concept engine (per preset). */
struct LiveMusicConceptSettings
{
    enum EngineMode { EngineConcept = 0, EngineClassic = 1 };

    LiveMusicConceptSettings()
        : engine(EngineConcept), venue(MusicMode::VenueClub), genreOverride(-1)
        , harmonic(false), expertFlash(false), expertFlashHz(3.0), atmosphere(true)
        , fogEnabled(false), localAudio(true), variety(false), fullBlackout(false)
        , energyBias(0), customDj(false), djX(0), djY(0)
        , audienceSign(1.0), eyeLow(1.2), eyeHigh(2.0), riserFlashLimit(true), headSpeed(80), showControls(true)
    {
        for (double &c : controls)
            c = -1.0;
    }

    int engine;
    int venue;
    int genreOverride;      //!< MusicMode::Genre or -1 = auto
    bool harmonic;          //!< palette from the musical key (9.2.3)
    bool expertFlash;       //!< flash cap above 3 Hz (CLUB/STAGE only)
    double expertFlashHz;
    bool atmosphere;        //!< haze/fog present: beam looks allowed
    bool fogEnabled;        //!< fog bursts also outside CLUB/STAGE
    bool localAudio;        //!< use the QLC+ audio input as T0 source
    bool variety;           //!< non-deterministic variation per play
    bool fullBlackout;      //!< blackout without the ambient floor
    int energyBias;         //!< -2..+2
    QString paletteLock;    //!< palette id or empty
    bool customDj;          //!< DJ booth position given explicitly
    double djX, djY;        //!< world metres (Stage Geometry)
    double audienceSign;    //!< +1 audience at +y, -1 at -y
    double eyeLow, eyeHigh;
    bool riserFlashLimit;   //!< off: riser strobes follow the kicks, up to 10 Hz
    double headSpeed;       //!< fastest movement of the moving heads, degrees per second
    double controls[MusicMode::CtlCount];   //!< live sliders set by hand, -1 = automatic
    bool showControls;      //!< the widget shows the live sliders
    LiveMusicVisualSettings visuals;
    QHash<quint32, int> roles;      //!< fixture -> MusicMode::Role (absent = auto)
    QHash<quint32, int> classes;    //!< fixture -> MusicMode::FixtureClass (absent = auto)
};

class Doc;
class Fixture;

class VCLiveMusicPreset final
{
public:
    explicit VCLiveMusicPreset(quint8 id = 1);
    VCLiveMusicPreset(const VCLiveMusicPreset &preset);
    ~VCLiveMusicPreset();

    VCLiveMusicPreset &operator=(const VCLiveMusicPreset &preset);
    bool operator<(const VCLiveMusicPreset &right) const;
    static bool compare(const VCLiveMusicPreset *left, const VCLiveMusicPreset *right);

    bool loadXML(QXmlStreamReader &root);
    bool saveXML(QXmlStreamWriter *doc) const;

    /** Manufacturer, model and mode: tells whether a fixture was patched anew. */
    static QString fixtureSignature(const Fixture *fixture);
    /** True for fixtures the show may take over on its own. Dimmers and
     *  fixtures without a definition are only used when ticked by hand. */
    static bool isShowFixture(const Fixture *fixture);
    /** Add all fixtures of the workspace the show may take over. */
    void addShowFixtures(const Doc *doc);
    /** Follow the workspace: drop fixtures that are gone, take in new ones,
     *  start over with fixtures patched to another model. Fixtures unticked
     *  by the user stay out. Returns true if anything changed. */
    bool syncFixtures(const Doc *doc);

    LiveMusic::FixtureConfig *fixtureConfig(quint32 fixtureId);
    const LiveMusic::FixtureConfig *fixtureConfig(quint32 fixtureId) const;

public:
    quint8 m_id;
    QString m_name;
    QList<LiveMusic::FixtureConfig> m_fixtures;
    QHash<quint32, QString> m_models;       //!< used fixtures: signature when they were set up
    QHash<quint32, QString> m_excluded;     //!< show fixtures the user does not want
    bool m_synced;                          //!< the two lists above are known
    LiveMusic::ShowSettings m_settings;
    LiveMusicConceptSettings m_concept;
    QSharedPointer<QLCInputSource> m_inputSource;
    QKeySequence m_keySequence;
};

/** @} */

#endif // VCLIVEMUSICPRESET_H
