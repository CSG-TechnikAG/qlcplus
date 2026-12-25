/*
  Q Light Controller Plus
  fixturedescriptoradapter.cpp
*/

#include <QColor>
#include <QSet>
#include <QSize>

#include "fixturedescriptoradapter.h"
#include "fixture.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcfixturehead.h"
#include "qlcchannel.h"
#include "qlccapability.h"
#include "qlcphysical.h"
#include "monitorproperties.h"
#include "stagegeometry.h"

static_assert(int(QLCFixtureDef::MovingHead) == int(preview3d::FixtureType::MovingHead),
              "FixtureType enum values must match the engine");
static_assert(int(QLCChannel::Gobo) == int(preview3d::ChannelGroup::Gobo),
              "ChannelGroup enum values must match the engine");
static_assert(int(QLCChannel::Red) == int(preview3d::ChannelColour::Red) &&
              int(QLCChannel::Amber) == int(preview3d::ChannelColour::Amber) &&
              int(QLCChannel::White) == int(preview3d::ChannelColour::White),
              "ChannelColour enum values must match the engine");
static_assert(int(QLCChannel::BeamZoomSmallBig) == int(preview3d::ChannelPreset::BeamZoomSmallBig) &&
              int(QLCChannel::PrismRotationFastSlow) == int(preview3d::ChannelPreset::PrismRotationFastSlow) &&
              int(QLCChannel::LastPreset) == int(preview3d::ChannelPreset::LastPreset),
              "ChannelPreset enum values must match the engine");
static_assert(int(QLCCapability::ShutterClose) == int(preview3d::CapabilityPreset::ShutterClose) &&
              int(QLCCapability::PrismEffectOn) == int(preview3d::CapabilityPreset::PrismEffectOn) &&
              int(QLCCapability::Alias) == int(preview3d::CapabilityPreset::Alias),
              "CapabilityPreset enum values must match the engine");
static_assert(int(QLCCapability::DoubleColor) == int(preview3d::CapabilityType::DoubleColor),
              "CapabilityType enum values must match the engine");

namespace
{

preview3d::FixtureVisualType visualTypeFor(Fixture *fx)
{
    switch (fx->type())
    {
    case QLCFixtureDef::Dimmer:
        return (fx->channels() <= 1) ? preview3d::FixtureVisualType::Lamp
                                     : preview3d::FixtureVisualType::Dimmer;
    case QLCFixtureDef::LEDBarBeams:
    case QLCFixtureDef::LEDBarPixels:
        return preview3d::FixtureVisualType::Bar;
    case QLCFixtureDef::Flower:
        return preview3d::FixtureVisualType::Derby;
    case QLCFixtureDef::Effect:
    {
        const QString label = fx->name() + (fx->fixtureDef() ? fx->fixtureDef()->model() : QString());
        return label.contains(QStringLiteral("derby"), Qt::CaseInsensitive)
                ? preview3d::FixtureVisualType::Derby : preview3d::FixtureVisualType::Par;
    }
    case QLCFixtureDef::MovingHead:
        return preview3d::FixtureVisualType::MovingHead;
    case QLCFixtureDef::Scanner:
        return preview3d::FixtureVisualType::Scanner;
    case QLCFixtureDef::Strobe:
        return preview3d::FixtureVisualType::Strobe;
    case QLCFixtureDef::Laser:
        return preview3d::FixtureVisualType::Laser;
    case QLCFixtureDef::Smoke:
    case QLCFixtureDef::Hazer:
        return preview3d::FixtureVisualType::Smoke;
    default:
        return preview3d::FixtureVisualType::Par;
    }
}

bool smokeHasLightSource(Fixture *fx)
{
    if (fx == nullptr)
        return false;
    QLCPhysical ph;
    if (fx->fixtureMode() != nullptr)
        ph = fx->fixtureMode()->physical();
    if (ph.isEmpty() && fx->fixtureDef() != nullptr)
        ph = fx->fixtureDef()->physical();
    const QString bulb = ph.bulbType().trimmed().toLower();
    if (bulb.contains(QStringLiteral("led")) || bulb.contains(QStringLiteral("laser")) ||
        bulb.contains(QStringLiteral("halogen")) || bulb.contains(QStringLiteral("discharge")))
        return true;
    for (quint32 i = 0; i < fx->channels(); ++i)
    {
        const QLCChannel *channel = fx->channel(i);
        if (channel == nullptr)
            continue;
        const QString name = channel->name().toLower();
        if (channel->group() == QLCChannel::Colour ||
            channel->colour() != QLCChannel::NoColour)
            return true;
        if (name.contains(QStringLiteral("led")) ||
            name.contains(QStringLiteral("light")) ||
            name.contains(QStringLiteral("lamp")) ||
            name.contains(QStringLiteral("strobe")))
            return true;
        if (channel->group() == QLCChannel::Intensity &&
            (name.contains(QStringLiteral("dimmer")) ||
             name.contains(QStringLiteral("master"))))
            return true;
    }
    return false;
}

} // namespace

namespace FixtureDescriptorAdapter
{

preview3d::FixtureDescriptor build(Fixture *fx, quint32 monitorFlags)
{
    using namespace preview3d;
    FixtureDescriptor d;
    if (fx == nullptr)
        return d;

    d.fixtureId = fx->id();
    d.name = fx->name();
    if (fx->fixtureDef() != nullptr)
    {
        d.manufacturer = fx->fixtureDef()->manufacturer();
        d.model = fx->fixtureDef()->model();
        d.typeName = QLCFixtureDef::typeToString(fx->fixtureDef()->type());
    }
    if (fx->fixtureMode() != nullptr)
        d.modeName = fx->fixtureMode()->name();
    d.fixtureType = static_cast<FixtureType>(int(fx->type()));
    d.visualType = visualTypeFor(fx);

    d.panInvert = (monitorFlags & MonitorProperties::InvertedPanFlag) != 0;
    d.tiltInvert = (monitorFlags & MonitorProperties::InvertedTiltFlag) != 0;
    // Stage Geometry calibration may store the physical mounting orientation.
    d.isSmoke = (d.visualType == FixtureVisualType::Smoke);
    d.isHazer = (fx->type() == QLCFixtureDef::Hazer);
    {
        QString label = fx->name().toLower();
        if (fx->fixtureDef() != nullptr)
            label += QLatin1Char(' ') + fx->fixtureDef()->model().toLower();
        if (label.contains(QStringLiteral("haze")))
            d.isHazer = true;
    }
    d.hasLight = d.isSmoke ? smokeHasLightSource(fx) : true;

    QLCPhysical ph;
    if (fx->fixtureMode() != nullptr)
        ph = fx->fixtureMode()->physical();
    if (ph.isEmpty() && fx->fixtureDef() != nullptr)
        ph = fx->fixtureDef()->physical();

    const bool genericDimmer = (fx->fixtureDef() != nullptr &&
        fx->fixtureDef()->manufacturer() == KXMLFixtureGeneric &&
        fx->fixtureDef()->model() == KXMLFixtureGeneric);
    if (genericDimmer)
        ph = QLCPhysical();
    d.powerWatts = double(qMax(0, ph.powerConsumption()));

    d.hasPhysical = !ph.isEmpty() && ph.width() > 0 && ph.height() > 0 && ph.depth() > 0;
    if (d.hasPhysical)
    {
        d.size = QVector3D(qMax(0.05, ph.width() / 1000.0),
                           qMax(0.05, ph.depth() / 1000.0),
                           qMax(0.05, ph.height() / 1000.0));
    }
    else
    {
        switch (d.visualType)
        {
        case FixtureVisualType::Dimmer: d.size = QVector3D(0.42, 0.20, 0.09); break;
        case FixtureVisualType::Lamp: d.size = QVector3D(0.30, 0.34, 0.30); break;
        case FixtureVisualType::Bar: d.size = QVector3D(1.0, 0.12, 0.12); break;
        case FixtureVisualType::Derby: d.size = QVector3D(0.30, 0.30, 0.20); break;
        case FixtureVisualType::MovingHead: d.size = QVector3D(0.30, 0.30, 0.45); break;
        case FixtureVisualType::Scanner: d.size = QVector3D(0.38, 0.30, 0.24); break;
        case FixtureVisualType::Strobe: d.size = QVector3D(0.42, 0.18, 0.20); break;
        case FixtureVisualType::Laser: d.size = QVector3D(0.28, 0.18, 0.16); break;
        case FixtureVisualType::Smoke: d.size = QVector3D(0.45, 0.30, 0.30); break;
        default: d.size = QVector3D(0.28, 0.30, 0.28); break;
        }
    }
    d.lensMinDeg = ph.lensDegreesMin();
    d.lensMaxDeg = ph.lensDegreesMax();
    d.panMaxDeg = ph.focusPanMax() > 0 ? ph.focusPanMax() : 360.0;
    d.tiltMaxDeg = ph.focusTiltMax() > 0 ? ph.focusTiltMax() : 270.0;
    d.ledCols = 1;
    d.ledRows = 1;
    if (d.visualType == FixtureVisualType::Bar)
    {
        const QSize layout = ph.layoutSize();
        d.ledCols = qMax(1, layout.width());
        d.ledRows = qMax(1, layout.height());
        if (d.ledCols <= 1 && d.ledRows <= 1)
        {
            d.ledCols = 8;
            d.ledRows = 1;
        }
    }

    QLCFixtureMode *mode = fx->fixtureMode();
    const quint32 channelCount = fx->channels();
    d.channels.reserve(int(channelCount));
    for (quint32 i = 0; i < channelCount; ++i)
    {
        ChannelDescriptor cd;
        const QLCChannel *ch = (mode != nullptr) ? mode->channel(i) : fx->channel(i);
        if (ch != nullptr)
        {
            cd.name = ch->name();
            const int group = int(ch->group());
            cd.group = (group >= 0 && group <= int(ChannelGroup::Nothing))
                    ? static_cast<ChannelGroup>(group) : ChannelGroup::Nothing;
            cd.colour = static_cast<ChannelColour>(int(ch->colour()));
            cd.controlByte = int(ch->controlByte());
            cd.preset = static_cast<ChannelPreset>(int(ch->preset()));
            for (QLCCapability *cap : ch->capabilities())
            {
                if (cap == nullptr)
                    continue;
                CapabilityDescriptor c;
                c.min = cap->min();
                c.max = cap->max();
                c.name = cap->name();
                c.preset = static_cast<CapabilityPreset>(int(cap->preset()));
                c.type = static_cast<CapabilityType>(int(cap->presetType()));
                c.resources = cap->resources();
                cd.capabilities << c;
            }
        }
        d.channels << cd;
    }

    // Heads: synthesize one containing all channels when the mode has none.
    QVector<QLCFixtureHead> heads;
    if (mode != nullptr)
        heads = mode->heads();
    if (heads.isEmpty())
    {
        QLCFixtureHead head;
        for (quint32 i = 0; i < channelCount; ++i)
            head.addChannel(i);
        if (mode != nullptr)
        {
            head.cacheChannels(mode);
            mode->cacheHeads();
        }
        heads.append(head);
    }

    QSet<int> inHead;
    d.headCount = heads.size();
    for (int h = 0; h < heads.size(); ++h)
    {
        const QLCFixtureHead &head = heads.at(h);
        FixtureHeadDescriptor hd;
        hd.index = h;
        for (quint32 ch : head.channels())
            hd.channels << int(ch);
        for (int ch : hd.channels)
            inHead.insert(ch);

        auto idxOrInvalid = [](quint32 v) { return v == QLCChannel::invalid() ? -1 : int(v); };
        hd.intensityMsb = idxOrInvalid(head.channelNumber(QLCChannel::Intensity, QLCChannel::MSB));
        hd.intensityLsb = idxOrInvalid(head.channelNumber(QLCChannel::Intensity, QLCChannel::LSB));
        hd.panMsb = idxOrInvalid(head.channelNumber(QLCChannel::Pan, QLCChannel::MSB));
        hd.panLsb = idxOrInvalid(head.channelNumber(QLCChannel::Pan, QLCChannel::LSB));
        hd.tiltMsb = idxOrInvalid(head.channelNumber(QLCChannel::Tilt, QLCChannel::MSB));
        hd.tiltLsb = idxOrInvalid(head.channelNumber(QLCChannel::Tilt, QLCChannel::LSB));
        for (quint32 ch : head.rgbChannels())
            hd.rgb << int(ch);
        for (quint32 ch : head.cmyChannels())
            hd.cmy << int(ch);
        auto headColour = [&head](ChannelColour colour) {
            const quint32 ch = head.channelNumber(int(colour), QLCChannel::MSB);
            return ch == QLCChannel::invalid() ? -1 : int(ch);
        };
        hd.white = headColour(ChannelColour::White);
        hd.amber = headColour(ChannelColour::Amber);
        hd.uv = headColour(ChannelColour::UV);
        hd.lime = headColour(ChannelColour::Lime);
        hd.indigo = headColour(ChannelColour::Indigo);
        for (quint32 ch : head.colorWheels())
            hd.colorWheels << int(ch);
        for (quint32 ch : head.shutterChannels())
            hd.shutters << int(ch);
        d.heads << hd;
    }

    // Multi-head LED floods (e.g. Eurolite CLS-18) use the LED bar model
    // even though their fixture type is ColorChanger/Par.
    if (d.visualType == FixtureVisualType::Par && d.headCount > 1)
    {
        const QSize layout = ph.layoutSize();
        d.ledCols = qMax(1, layout.width());
        d.ledRows = qMax(1, layout.height());
        if (d.ledCols <= 1 && d.ledRows <= 1)
        {
            d.ledCols = d.headCount;
            d.ledRows = 1;
        }
        d.visualType = FixtureVisualType::Bar;
    }

    // Reconcile the physical layout with the actual head count: some
    // definitions store only the column count (e.g. 6x1 for a 6x2 matrix).
    if (d.visualType == FixtureVisualType::Bar && d.headCount > 1)
    {
        if (d.ledCols > 1 && d.ledRows == 1 && d.ledCols < d.headCount)
            d.ledRows = (d.headCount + d.ledCols - 1) / d.ledCols;
        else if (d.ledCols * d.ledRows < d.headCount && d.ledCols > 1)
            d.ledRows = (d.headCount + d.ledCols - 1) / d.ledCols;
        else if (d.ledCols * d.ledRows > d.headCount && d.ledRows > 1 &&
                 d.ledCols <= d.headCount)
            d.ledRows = (d.headCount + d.ledCols - 1) / d.ledCols;
    }

    // A strobe panel with segments, e.g. 2 rows of 6. It is often filed as an
    // LED bar: the white bar between its two rows tells.
    if (d.visualType == FixtureVisualType::Strobe && d.headCount > 1)
    {
        const QSize layout = ph.layoutSize();
        if (layout.width() * layout.height() == d.headCount)
        {
            d.ledCols = layout.width();
            d.ledRows = layout.height();
        }
    }
    else if (d.visualType == FixtureVisualType::Bar && d.ledRows == 2 &&
             preview3d::fixtureHasWhiteBar(d))
    {
        d.visualType = FixtureVisualType::Strobe;
        // small modes have no channels for the single segments
        if (d.ledCols * d.ledRows != d.headCount)
            d.ledCols = d.ledRows = 1;
    }

    for (quint32 i = 0; i < channelCount; ++i)
    {
        if (!inHead.contains(int(i)))
            d.globalChannels << int(i);
        const QLCChannel *ch = (mode != nullptr) ? mode->channel(i) : fx->channel(i);
        if (ch == nullptr)
            continue;
        const QString name = ch->name().toLower();
        if (name.contains(QStringLiteral("fog")) ||
            name.contains(QStringLiteral("haze")) ||
            name.contains(QStringLiteral("output")) ||
            name.contains(QStringLiteral("pump")) ||
            name.contains(QStringLiteral("volume")))
        {
            d.smokeOutputChannels << int(i);
        }
    }

    // Pick the fixture master dimmer from global channels. Prefer an explicit
    // master/wash dimmer and never let a dedicated white-bar channel gate the
    // RGBW heads.
    d.masterMsb = -1;
    int masterFallback = -1;
    for (quint32 i = 0; i < channelCount; ++i)
    {
        if (inHead.contains(int(i)))
            continue;
        const QLCChannel *ch = (mode != nullptr) ? mode->channel(i) : fx->channel(i);
        if (ch == nullptr || ch->group() != QLCChannel::Intensity ||
            ch->colour() != QLCChannel::NoColour ||
            ch->controlByte() != QLCChannel::MSB)
            continue;
        const QString name = ch->name().toLower();
        if (name.contains(QStringLiteral("white bar")) ||
            name.contains(QStringLiteral("whitebar")))
            continue;
        if (masterFallback < 0)
            masterFallback = int(i);
        if (ch->preset() == QLCChannel::IntensityMasterDimmer)
        {
            d.masterMsb = int(i);
            break;
        }
    }
    if (d.masterMsb < 0)
        d.masterMsb = masterFallback;
    d.masterLsb = -1;
    if (mode != nullptr && d.masterMsb >= 0)
    {
        for (quint32 i = 0; i < channelCount; ++i)
        {
            QLCChannel *ch = mode->channel(i);
            if (ch != nullptr && ch->group() == QLCChannel::Intensity &&
                ch->colour() == QLCChannel::NoColour &&
                ch->controlByte() == QLCChannel::LSB &&
                !inHead.contains(int(i)))
            {
                d.masterLsb = int(i);
                break;
            }
        }
    }

    // Copy Stage Geometry calibration into the descriptor.
    StageGeometry *sg = StageGeometry::instance();
    if (sg != nullptr)
    {
        double x, y, z, panK, panT, tiltK, tiltT;
        int panCh, tiltCh, dimCh;
        if (sg->fixtureAimData(fx->id(), x, y, z, panK, panT, tiltK, tiltT,
                               panCh, tiltCh, dimCh))
        {
            d.calibration.valid = true;
            d.calibration.panK = panK;
            d.calibration.panT = panT;
            d.calibration.tiltK = tiltK;
            d.calibration.tiltT = tiltT;
            d.calibration.panChannel = panCh;
            d.calibration.tiltChannel = tiltCh;
            d.calibration.dimmerChannel = dimCh;
            d.calibration.position = QVector3D(float(x), float(y), float(z));
        }
    }

    return d;
}

} // namespace FixtureDescriptorAdapter
