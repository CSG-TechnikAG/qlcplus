/*
  Q Light Controller Plus
  fixturedescriptor.h

  Renderer-neutral fixture optics/channel description and solver output.
  Enums mirror the QLC+ engine values so the UI adapter can convert them
  without the core linking the engine.
*/

#ifndef FIXTUREDESCRIPTOR_H
#define FIXTUREDESCRIPTOR_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVariantList>
#include <QVector3D>
#include <QtGlobal>

#include "scene/fixturetypes.h"

namespace preview3d
{

enum class FixtureType : quint8
{
    ColorChanger = 0,
    Dimmer,
    Effect,
    Fan,
    Flower,
    Hazer,
    Laser,
    LEDBarBeams,
    LEDBarPixels,
    MovingHead,
    Other,
    Scanner,
    Smoke,
    Strobe
};

enum class ChannelGroup : quint8
{
    Intensity = 0,
    Colour,
    Gobo,
    Speed,
    Pan,
    Tilt,
    Shutter,
    Prism,
    Beam,
    Effect,
    Maintenance,
    Nothing
};

enum class ChannelColour : quint32
{
    NoColour = 0,
    Red = 0xFF0000,
    Green = 0x00FF00,
    Blue = 0x0000FF,
    Cyan = 0x00FFFF,
    Magenta = 0xFF00FF,
    Yellow = 0xFFFF00,
    Amber = 0xFF7E00,
    White = 0xFFFFFF,
    UV = 0x9400D3,
    Lime = 0xADFF2F,
    Indigo = 0x4B0082
};

enum class ChannelPreset : quint16
{
    Custom = 0,
    IntensityMasterDimmer,
    IntensityMasterDimmerFine,
    IntensityDimmer,
    IntensityDimmerFine,
    IntensityRed,
    IntensityRedFine,
    IntensityGreen,
    IntensityGreenFine,
    IntensityBlue,
    IntensityBlueFine,
    IntensityCyan,
    IntensityCyanFine,
    IntensityMagenta,
    IntensityMagentaFine,
    IntensityYellow,
    IntensityYellowFine,
    IntensityAmber,
    IntensityAmberFine,
    IntensityWhite,
    IntensityWhiteFine,
    IntensityUV,
    IntensityUVFine,
    IntensityIndigo,
    IntensityIndigoFine,
    IntensityLime,
    IntensityLimeFine,
    IntensityHue,
    IntensityHueFine,
    IntensitySaturation,
    IntensitySaturationFine,
    IntensityLightness,
    IntensityLightnessFine,
    IntensityValue,
    IntensityValueFine,
    PositionPan,
    PositionPanFine,
    PositionTilt,
    PositionTiltFine,
    PositionXAxis,
    PositionYAxis,
    SpeedPanSlowFast,
    SpeedPanFastSlow,
    SpeedTiltSlowFast,
    SpeedTiltFastSlow,
    SpeedPanTiltSlowFast,
    SpeedPanTiltFastSlow,
    ColorMacro,
    ColorWheel,
    ColorWheelFine,
    ColorRGBMixer,
    ColorCTOMixer,
    ColorCTCMixer,
    ColorCTBMixer,
    GoboWheel,
    GoboWheelFine,
    GoboIndex,
    GoboIndexFine,
    ShutterStrobeSlowFast,
    ShutterStrobeFastSlow,
    ShutterIrisMinToMax,
    ShutterIrisMaxToMin,
    ShutterIrisFine,
    BeamFocusNearFar,
    BeamFocusFarNear,
    BeamFocusFine,
    BeamZoomSmallBig,
    BeamZoomBigSmall,
    BeamZoomFine,
    PrismRotationSlowFast,
    PrismRotationFastSlow,
    NoFunction,
    LastPreset
};

enum class CapabilityPreset : quint16
{
    Custom = 0,
    SlowToFast,
    FastToSlow,
    NearToFar,
    FarToNear,
    BigToSmall,
    SmallToBig,
    ShutterOpen,
    ShutterClose,
    StrobeSlowToFast,
    StrobeFastToSlow,
    StrobeRandom,
    StrobeRandomSlowToFast,
    StrobeRandomFastToSlow,
    StrobeFrequency,
    StrobeFreqRange,
    PulseSlowToFast,
    PulseFastToSlow,
    PulseFrequency,
    PulseFreqRange,
    RampUpSlowToFast,
    RampUpFastToSlow,
    RampDownSlowToFast,
    RampDownFastToSlow,
    RampUpFrequency,
    RampUpFreqRange,
    RampDownFrequency,
    RampDownFreqRange,
    RotationStop,
    RotationIndexed,
    RotationClockwise,
    RotationClockwiseSlowToFast,
    RotationClockwiseFastToSlow,
    RotationCounterClockwise,
    RotationCounterClockwiseSlowToFast,
    RotationCounterClockwiseFastToSlow,
    ColorMacro,
    ColorDoubleMacro,
    ColorWheelIndex,
    GoboMacro,
    GoboShakeMacro,
    GenericPicture,
    PrismEffectOn,
    PrismEffectOff,
    LampOn,
    LampOff,
    ResetAll,
    ResetPanTilt,
    ResetPan,
    ResetTilt,
    ResetMotors,
    ResetGobo,
    ResetColor,
    ResetCMY,
    ResetCTO,
    ResetEffects,
    ResetPrism,
    ResetBlades,
    ResetIris,
    ResetFrost,
    ResetZoom,
    SilentModeOn,
    SilentModeOff,
    SilentModeAutomatic,
    Alias,
    LastPreset
};

enum class CapabilityType : quint8
{
    None = 0,
    SingleColor,
    DoubleColor,
    SingleValue,
    DoubleValue,
    Picture
};

struct CapabilityDescriptor
{
    uchar min = 0;
    uchar max = 255;
    QString name;
    CapabilityPreset preset = CapabilityPreset::Custom;
    CapabilityType type = CapabilityType::None;
    QVariantList resources;
};

struct ChannelDescriptor
{
    QString name;
    ChannelGroup group = ChannelGroup::Intensity;
    ChannelColour colour = ChannelColour::NoColour;
    int controlByte = 0;   // 0 = MSB, 1 = LSB
    ChannelPreset preset = ChannelPreset::Custom;
    QList<CapabilityDescriptor> capabilities;
};

struct FixtureHeadDescriptor
{
    int index = 0;
    QList<int> channels;
    int intensityMsb = -1;
    int intensityLsb = -1;
    int panMsb = -1;
    int panLsb = -1;
    int tiltMsb = -1;
    int tiltLsb = -1;
    QVector<int> rgb;
    QVector<int> cmy;
    int white = -1;
    int amber = -1;
    int uv = -1;
    int lime = -1;
    int indigo = -1;
    QVector<int> colorWheels;
    QVector<int> shutters;
};

struct FixtureDescriptor
{
    quint32 fixtureId = 0;
    QString name;
    QString manufacturer;
    QString model;
    QString modeName;
    QString typeName;
    FixtureType fixtureType = FixtureType::Dimmer;
    FixtureVisualType visualType = FixtureVisualType::Lamp;
    QVector3D size = QVector3D(0.25, 0.25, 0.25);
    bool hasPhysical = false;
    int ledCols = 1;
    int ledRows = 1;
    double lensMinDeg = 0.0;
    double lensMaxDeg = 0.0;
    bool hasLight = true;
    bool isSmoke = false;
    bool isHazer = false;
    int headCount = 1;
    QVector<FixtureHeadDescriptor> heads;
    QList<int> globalChannels;
    QList<ChannelDescriptor> channels;
    int masterMsb = -1;
    int masterLsb = -1;
    double panMaxDeg = 360.0;
    double tiltMaxDeg = 270.0;
    bool panInvert = false;
    bool tiltInvert = false;
    bool panSwap = false;
    bool tiltSwap = false;
    double powerWatts = 0.0;           // fixture/mode power consumption, 0 = unknown
    QVector<int> smokeOutputChannels;
    FixtureCalibration calibration;
};

inline bool fixtureHasWhiteBar(const FixtureDescriptor &descriptor)
{
    for (const ChannelDescriptor &ch : descriptor.channels)
    {
        const QString name = ch.name.toLower();
        if (name.contains(QStringLiteral("white bar")) ||
            name.contains(QStringLiteral("whitebar")))
            return true;
    }
    return false;
}

inline double fixturePowerScale(const FixtureDescriptor &descriptor)
{
    if (!(descriptor.powerWatts > 0.0) || !qIsFinite(descriptor.powerWatts))
        return 1.0;
    const double perHead = descriptor.powerWatts / double(qMax(1, descriptor.headCount));
    double scale = perHead / 100.0;
    // Perceptual calibration for the preview's surface lighting: regular LED
    // washes/PARs need more punch, multi-head LED bars slightly more, multi-head
    // LED floods a lot more, and hybrid pixel bars (NerveStrobe HP) have much
    // dimmer RGBW wash segments.
    if (descriptor.fixtureType == FixtureType::LEDBarBeams)
        scale *= 1.35;
    else if (descriptor.fixtureType == FixtureType::LEDBarPixels &&
             fixtureHasWhiteBar(descriptor))
        scale *= 0.4;
    else if (descriptor.fixtureType == FixtureType::ColorChanger &&
             descriptor.visualType == FixtureVisualType::Bar)
        scale *= 3.5;
    else if (descriptor.visualType == FixtureVisualType::Par)
        scale *= 2.0;
    return qBound(0.05, scale, 4.0);
}

enum class EmitterKind : quint8
{
    Spot = 0,
    Point,
    Rectangular,
    LedPixel,
    Laser,
    Effect
};

enum class EmissionProfile : quint8
{
    Steady = 0,
    Strobe,
    Pulse,
    RampUp,
    RampDown,
    RandomStrobe
};

struct FramingCuts
{
    double left = 0.0;
    double right = 0.0;
    double top = 0.0;
    double bottom = 0.0;

    bool active() const
    {
        return left > 0.0 || right > 0.0 || top > 0.0 || bottom > 0.0;
    }
};

struct LightEmitter
{
    quint32 fixtureId = 0;
    int headIndex = 0;
    int emitterIndex = 0;
    quint64 stableId = 0;
    QVector3D origin;
    QVector3D forward = QVector3D(0.0f, 1.0f, 0.0f);
    QVector3D up = QVector3D(0.0f, 0.0f, 1.0f);
    QVector3D right = QVector3D(1.0f, 0.0f, 0.0f);
    EmitterKind kind = EmitterKind::Spot;
    QVector3D linearColor = QVector3D(1.0f, 1.0f, 1.0f);
    double intensity = 1.0;
    QVector<QVector3D> wheelColors;
    double wheelPhase = 0.0;
    double wheelSpeed = 0.0;
    double innerConeDeg = 0.0;
    double outerConeDeg = 25.0;
    double rectWidth = 0.0;
    double rectHeight = 0.0;
    double apertureRadius = 0.05;
    double focusSpreadDeg = 0.0;
    double frostSpreadDeg = 0.0;
    double iris = 1.0;
    double zoom = 1.0;
    QString goboPath;
    double goboRotationRad = 0.0;
    double goboScale = 1.0;
    bool goboShake = false;
    FramingCuts framing;
    EmissionProfile profile = EmissionProfile::Steady;
    double strobeFrequencyHz = 0.0;
    double strobeDuty = 0.5;
    double profilePhase = 0.0;
    quint32 profileSeed = 0;
    int prismFaces = 1;
    int prismFaceIndex = 0;
    double prismSpreadDeg = 0.0;
    double prismRotationRad = 0.0;
    bool visible = true;
    bool fallbackVisual = false;
    bool animated = false;
};

} // namespace preview3d

#endif // FIXTUREDESCRIPTOR_H
