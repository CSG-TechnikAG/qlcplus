/*
  Q Light Controller Plus
  fixturelightsolver.cpp
*/

#include <QFileInfo>
#include <QtMath>
#include <algorithm>
#include <functional>

#include "fixturelightsolver.h"
#include "scene/coordinatesystem.h"

namespace preview3d
{

namespace
{

quint64 makeStableId(quint32 fixtureId, int linkedIndex, int head, int emitter)
{
    quint64 x = (quint64(fixtureId) << 32) ^
                (quint64(quint32(linkedIndex)) << 16) ^
                (quint64(quint32(head)) << 8) ^ quint32(emitter);
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

float safeDimension(float v)
{
    return (qIsFinite(v) && v > 0.05f) ? v : 0.25f;
}

QVector3D clampLinear(const QVector3D &c)
{
    auto fix = [](float v) {
        if (!qIsFinite(v))
            return 0.0f;
        return float(qBound(0.0, double(v), 1.0));
    };
    return QVector3D(fix(c.x()), fix(c.y()), fix(c.z()));
}

float srgbToLinearChannel(float c)
{
    c = qBound(0.0f, c, 1.0f);
    if (c <= 0.04045f)
        return c / 12.92f;
    return qPow((c + 0.055f) / 1.055f, 2.4f);
}

QVector3D colorToLinear(const QColor &color)
{
    if (!color.isValid())
        return QVector3D(0.0f, 0.0f, 0.0f);
    return QVector3D(srgbToLinearChannel(float(color.redF())),
                     srgbToLinearChannel(float(color.greenF())),
                     srgbToLinearChannel(float(color.blueF())));
}

const CapabilityDescriptor *findCapability(const ChannelDescriptor &ch, uchar value)
{
    for (const CapabilityDescriptor &cap : ch.capabilities)
    {
        if (value >= cap.min && value <= cap.max)
            return &cap;
    }
    return nullptr;
}

bool isOpenGoboPath(const QString &path)
{
    if (path.isEmpty())
        return true;
    const QString name = QFileInfo(path).fileName().toLower();
    return name == QStringLiteral("open.svg") || name == QStringLiteral("open.png");
}

double rotationRate(const CapabilityDescriptor *cap, uchar value,
                    double slowRate, double fastRate)
{
    if (cap == nullptr)
        return 0.0;

    double t = 0.5;
    if (cap->max > cap->min)
        t = qBound(0.0, double(value - cap->min) / double(cap->max - cap->min), 1.0);
    const double mid = (slowRate + fastRate) * 0.5;

    switch (cap->preset)
    {
    case CapabilityPreset::RotationClockwise:
        return mid;
    case CapabilityPreset::RotationClockwiseSlowToFast:
        return slowRate + (fastRate - slowRate) * t;
    case CapabilityPreset::RotationClockwiseFastToSlow:
        return fastRate - (fastRate - slowRate) * t;
    case CapabilityPreset::RotationCounterClockwise:
        return -mid;
    case CapabilityPreset::RotationCounterClockwiseSlowToFast:
        return -(slowRate + (fastRate - slowRate) * t);
    case CapabilityPreset::RotationCounterClockwiseFastToSlow:
        return -(fastRate - (fastRate - slowRate) * t);
    default:
        return 0.0;
    }
}

struct ShutterResult
{
    bool closed = false;
    bool strobe = false;
    EmissionProfile profile = EmissionProfile::Steady;
    double frequency = 10.0;
    double duty = 0.5;
    bool unknown = false;
};

void applyPulseOrRamp(ShutterResult &result, CapabilityPreset preset,
                      const CapabilityDescriptor *cap, double t, bool slowFast)
{
    double freq = slowFast ? 1.0 + 19.0 * t : 20.0 - 19.0 * t;
    switch (preset)
    {
    case CapabilityPreset::StrobeRandom:
    case CapabilityPreset::StrobeRandomSlowToFast:
    case CapabilityPreset::StrobeRandomFastToSlow:
        result.profile = EmissionProfile::RandomStrobe;
        result.frequency = (preset == CapabilityPreset::StrobeRandom) ? 8.0 : freq;
        result.duty = 0.5;
        result.strobe = true;
        break;
    case CapabilityPreset::StrobeFrequency:
    {
        freq = cap ? cap->resources.value(0).toDouble() : 10.0;
        if (freq <= 0.0)
            freq = 10.0;
        result.profile = EmissionProfile::Strobe;
        result.frequency = freq;
        result.duty = 0.5;
        result.strobe = true;
        break;
    }
    case CapabilityPreset::StrobeFreqRange:
    {
        const double low = cap->resources.value(0).toDouble();
        const double high = cap->resources.value(1).toDouble();
        freq = low + (high - low) * t;
        if (freq <= 0.0)
            freq = 10.0;
        result.profile = EmissionProfile::Strobe;
        result.frequency = freq;
        result.duty = 0.5;
        result.strobe = true;
        break;
    }
    case CapabilityPreset::StrobeSlowToFast:
        result.profile = EmissionProfile::Strobe;
        result.frequency = 1.0 + 19.0 * t;
        result.duty = 0.5;
        result.strobe = true;
        break;
    case CapabilityPreset::StrobeFastToSlow:
        result.profile = EmissionProfile::Strobe;
        result.frequency = 20.0 - 19.0 * t;
        result.duty = 0.5;
        result.strobe = true;
        break;
    case CapabilityPreset::PulseSlowToFast:
    case CapabilityPreset::PulseFastToSlow:
    case CapabilityPreset::PulseFrequency:
    case CapabilityPreset::PulseFreqRange:
        if (preset == CapabilityPreset::PulseFrequency)
        {
            freq = cap ? cap->resources.value(0).toDouble() : 10.0;
            if (freq <= 0.0) freq = 10.0;
        }
        else if (preset == CapabilityPreset::PulseFreqRange)
        {
            const double low = cap->resources.value(0).toDouble();
            const double high = cap->resources.value(1).toDouble();
            freq = low + (high - low) * t;
            if (freq <= 0.0) freq = 10.0;
        }
        result.profile = EmissionProfile::Pulse;
        result.frequency = freq;
        result.duty = 0.35;
        result.strobe = true;
        break;
    case CapabilityPreset::RampUpSlowToFast:
    case CapabilityPreset::RampUpFastToSlow:
    case CapabilityPreset::RampUpFrequency:
    case CapabilityPreset::RampUpFreqRange:
    case CapabilityPreset::RampDownSlowToFast:
    case CapabilityPreset::RampDownFastToSlow:
    case CapabilityPreset::RampDownFrequency:
    case CapabilityPreset::RampDownFreqRange:
        if (preset == CapabilityPreset::RampUpFrequency ||
            preset == CapabilityPreset::RampDownFrequency)
        {
            freq = cap ? cap->resources.value(0).toDouble() : 10.0;
            if (freq <= 0.0) freq = 10.0;
        }
        else if (preset == CapabilityPreset::RampUpFreqRange ||
                 preset == CapabilityPreset::RampDownFreqRange)
        {
            const double low = cap->resources.value(0).toDouble();
            const double high = cap->resources.value(1).toDouble();
            freq = low + (high - low) * t;
            if (freq <= 0.0) freq = 10.0;
        }
        result.profile = (preset == CapabilityPreset::RampDownSlowToFast ||
                          preset == CapabilityPreset::RampDownFastToSlow ||
                          preset == CapabilityPreset::RampDownFrequency ||
                          preset == CapabilityPreset::RampDownFreqRange)
                ? EmissionProfile::RampDown : EmissionProfile::RampUp;
        result.frequency = freq;
        result.duty = 1.0;
        result.strobe = true;
        break;
    default:
        break;
    }
}

ShutterResult evaluateShutters(const FixtureDescriptor &descriptor,
                               const QVector<int> &shutters,
                               const QByteArray &values)
{
    ShutterResult result;
    for (int index : shutters)
    {
        if (index < 0 || index >= descriptor.channels.size() || index >= values.size())
            continue;
        const ChannelDescriptor &ch = descriptor.channels.at(index);
        const uchar val = uchar(values.at(index));

        if (ch.preset == ChannelPreset::ShutterStrobeSlowFast ||
            ch.preset == ChannelPreset::ShutterStrobeFastSlow)
        {
            if (val == 0)
            {
                continue;
            }
            const double t = val / 255.0;
            result.profile = EmissionProfile::Strobe;
            result.frequency = (ch.preset == ChannelPreset::ShutterStrobeSlowFast)
                    ? 1.0 + 19.0 * t : 20.0 - 19.0 * t;
            result.duty = 0.5;
            result.strobe = true;
            continue;
        }

        const CapabilityDescriptor *cap = findCapability(ch, val);
        if (cap == nullptr)
        {
            const QString name = ch.name.toLower();
            if (name.contains(QStringLiteral("close")))
                return ShutterResult{ true, false, EmissionProfile::Steady, 0.0, 0.5, true };
            if (name.contains(QStringLiteral("open")))
                continue;
            result.unknown = true;
            continue;
        }

        const double span = double(cap->max - cap->min);
        const double t = (span > 0.0)
                ? qBound(0.0, double(val - cap->min) / span, 1.0) : 0.5;

        switch (cap->preset)
        {
        case CapabilityPreset::ShutterOpen:
            break;
        case CapabilityPreset::ShutterClose:
            return ShutterResult{ true, false, EmissionProfile::Steady, 0.0, 0.5, false };
        case CapabilityPreset::StrobeSlowToFast:
        case CapabilityPreset::StrobeFastToSlow:
        case CapabilityPreset::StrobeRandom:
        case CapabilityPreset::StrobeRandomSlowToFast:
        case CapabilityPreset::StrobeRandomFastToSlow:
        case CapabilityPreset::StrobeFrequency:
        case CapabilityPreset::StrobeFreqRange:
        case CapabilityPreset::PulseSlowToFast:
        case CapabilityPreset::PulseFastToSlow:
        case CapabilityPreset::PulseFrequency:
        case CapabilityPreset::PulseFreqRange:
        case CapabilityPreset::RampUpSlowToFast:
        case CapabilityPreset::RampUpFastToSlow:
        case CapabilityPreset::RampUpFrequency:
        case CapabilityPreset::RampUpFreqRange:
        case CapabilityPreset::RampDownSlowToFast:
        case CapabilityPreset::RampDownFastToSlow:
        case CapabilityPreset::RampDownFrequency:
        case CapabilityPreset::RampDownFreqRange:
            applyPulseOrRamp(result, cap->preset, cap, t,
                             cap->preset == CapabilityPreset::StrobeSlowToFast ||
                             cap->preset == CapabilityPreset::PulseSlowToFast ||
                             cap->preset == CapabilityPreset::RampUpSlowToFast ||
                             cap->preset == CapabilityPreset::RampDownSlowToFast);
            break;
        default:
        {
            const QString name = (cap->name + QLatin1Char(' ') + ch.name).toLower();
            if (name.contains(QStringLiteral("close")))
                return ShutterResult{ true, false, EmissionProfile::Steady, 0.0, 0.5, false };
            if (name.contains(QStringLiteral("open")))
                continue;
            result.unknown = true;
            break;
        }
        }
    }
    if (result.strobe)
        result.frequency = qBound(FixtureLightSolver::kMinStrobeHz,
                                  result.frequency,
                                  FixtureLightSolver::kMaxStrobeHz);
    return result;
}

QVector3D quaternionBasisUp(const QVector3D &forward)
{
    const QVector3D ref = (qAbs(forward.z()) > 0.99f) ? QVector3D(0.0f, 1.0f, 0.0f)
                                                      : QVector3D(0.0f, 0.0f, 1.0f);
    const QVector3D up = (ref - forward * QVector3D::dotProduct(ref, forward)).normalized();
    return up.isNull() ? QVector3D(0.0f, 1.0f, 0.0f) : up;
}

void setBasis(LightEmitter &emitter, const QVector3D &forward)
{
    emitter.forward = forward.normalized();
    if (emitter.forward.isNull())
        emitter.forward = QVector3D(0.0f, 1.0f, 0.0f);
    emitter.up = quaternionBasisUp(emitter.forward);
    emitter.right = QVector3D::crossProduct(emitter.forward, emitter.up).normalized();
}

int findChannelMatching(const FixtureDescriptor &descriptor,
                        const QList<int> &indices,
                        const std::function<bool(const ChannelDescriptor &, int)> &match)
{
    for (int index : indices)
    {
        if (index < 0 || index >= descriptor.channels.size())
            continue;
        if (match(descriptor.channels.at(index), index))
            return index;
    }
    return -1;
}

QList<int> allChannelsForHead(const FixtureDescriptor &descriptor,
                              const FixtureHeadDescriptor &head)
{
    QList<int> indices = head.channels;
    for (int global : descriptor.globalChannels)
        if (!indices.contains(global))
            indices << global;
    return indices;
}

} // namespace

FixtureLightSolver::FixtureLightSolver()
{
}

void FixtureLightSolver::setMaxEmittersPerFixture(int maxEmitters)
{
    m_maxEmitters = qMax(1, maxEmitters);
}

void FixtureLightSolver::clearDiagnostics()
{
    m_diagnostics.clear();
    m_seenDiagnostics.clear();
}

void FixtureLightSolver::recordDiagnostic(const QString &key)
{
    if (m_seenDiagnostics.contains(key))
        return;
    m_seenDiagnostics.insert(key);
    m_diagnostics << key;
}

QVector3D FixtureLightSolver::linearFromSrgb(const QColor &color)
{
    return colorToLinear(color);
}

double FixtureLightSolver::normalizedChannel(quint32 msb, quint32 lsb,
                                             const QByteArray &values)
{
    const bool hasMsb = int(msb) >= 0 && int(msb) < values.size();
    const bool hasLsb = int(lsb) >= 0 && int(lsb) < values.size();
    if (hasMsb && hasLsb)
        return ((uchar(values.at(int(msb))) << 8) | uchar(values.at(int(lsb)))) / 65535.0;
    if (hasMsb)
        return uchar(values.at(int(msb))) / 255.0;
    if (hasLsb)
        return uchar(values.at(int(lsb))) / 255.0;
    return 0.0;
}

double FixtureLightSolver::advancePhase(quint32 fixtureId, int head,
                                        const QString &effect, bool active,
                                        double ratePerSecond, double timeSeconds)
{
    PhaseState &state = m_states[fixtureId];
    const QString key = QStringLiteral("%1/%2").arg(head).arg(effect);
    if (!active)
    {
        state.active[key] = false;
        state.phase.remove(key);
        return 0.0;
    }

    double phase;
    if (!state.phase.contains(key))
    {
        // An effect that was explicitly inactive restarts at phase 0 when it
        // begins. A fresh solver aligns with the shared timeline so repeated
        // independent solves at the same time agree.
        if (state.active.contains(key))
            phase = 0.0;
        else
            phase = std::fmod(timeSeconds * ratePerSecond, 1.0);
        if (phase < 0.0)
            phase += 1.0;
    }
    else
    {
        const double prevTime = m_lastTimes.value(fixtureId, timeSeconds);
        const double dt = qBound(-1.0, timeSeconds - prevTime, 1.0);
        phase = state.phase.value(key) + dt * ratePerSecond;
        phase = std::fmod(phase, 1.0);
        if (phase < 0.0)
            phase += 1.0;
    }
    state.active[key] = true;
    state.phase[key] = phase;
    return phase;
}

void FixtureLightSolver::deactivateHead(quint32 fixtureId, int head)
{
    auto it = m_states.find(fixtureId);
    if (it == m_states.end())
        return;
    const QString prefix = QString::number(head) + QLatin1Char('/');
    for (auto ait = it->active.begin(); ait != it->active.end(); ++ait)
    {
        if (ait.key().startsWith(prefix))
        {
            it->active[ait.key()] = false;
            it->phase.remove(ait.key());
        }
    }
}

void FixtureLightSolver::reset(quint32 fixtureId)
{
    if (fixtureId == 0)
    {
        m_states.clear();
        m_lastTimes.clear();
        return;
    }
    m_states.remove(fixtureId);
    m_lastTimes.remove(fixtureId);
}

QList<LightEmitter> FixtureLightSolver::solve(const FixtureDescriptor &descriptor,
                                              const FixturePlacement &placement,
                                              const FixtureLiveState &liveState,
                                              double timeSeconds)
{
    m_lastTruncated = false;
    m_lastEmitterCount = 0;
    QList<LightEmitter> result;
    if (!placement.visible)
        return result;
    if (!qIsFinite(timeSeconds))
        timeSeconds = 0.0;

    if (descriptor.isSmoke && !descriptor.hasLight)
        return result;

    const bool liveMode = liveState.source != LiveSource::None;
    if (!liveMode)
    {
        // Documented static design preview state: one static gel emitter per
        // head at full intensity, no channel-driven effects.
        if (descriptor.isSmoke && !descriptor.hasLight)
            return result;
        const int headCount = qMax(1, qMin(descriptor.headCount,
                                           qMax(1, descriptor.heads.size())));

        for (int h = 0; h < headCount; ++h)
        {
            LightEmitter em;
            em.fixtureId = descriptor.fixtureId ? descriptor.fixtureId : placement.key.fixtureId;
            em.headIndex = h;
            em.emitterIndex = 0;
            em.stableId = makeStableId(em.fixtureId, placement.key.linkedIndex, h, 0);
            const QQuaternion mount = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), placement.yaw)
                                    * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), placement.pitch);
            setBasis(em, mount.rotatedVector(QVector3D(0.0f, 1.0f, 0.0f)));
            const double sy = safeDimension(placement.size.y());
            em.apertureRadius = qMax(0.01, double(safeDimension(placement.size.x())) * 0.18);
            em.origin = placement.pos + em.forward * float(sy * 0.5 + 0.015);
            if (descriptor.visualType == FixtureVisualType::Bar ||
                descriptor.visualType == FixtureVisualType::Strobe ||
                descriptor.visualType == FixtureVisualType::Derby)
                em.kind = EmitterKind::Rectangular;
            else if (descriptor.visualType == FixtureVisualType::Laser)
                em.kind = EmitterKind::Laser;
            else
                em.kind = EmitterKind::Spot;

            double lensMin = descriptor.lensMinDeg;
            double lensMax = descriptor.lensMaxDeg;
            if (!qIsFinite(lensMin) || lensMin <= 0.0)
                lensMin = 0.0;
            if (!qIsFinite(lensMax) || lensMax <= 0.0)
                lensMax = 0.0;
            if (lensMin <= 0.0 && lensMax <= 0.0)
                lensMin = lensMax = kDefaultBeamDeg;
            else if (lensMin <= 0.0)
                lensMin = lensMax;
            else if (lensMax <= 0.0)
                lensMax = lensMin;
            if (lensMax < lensMin)
                std::swap(lensMin, lensMax);
            em.outerConeDeg = qBound(kMinBeamDeg, lensMax, kMaxBeamDeg);
            em.innerConeDeg = em.outerConeDeg * 0.85;
            em.rectWidth = double(safeDimension(placement.size.x()));
            em.rectHeight = double(safeDimension(placement.size.z()));
            em.linearColor = colorToLinear(placement.gelColor.isValid()
                                           ? placement.gelColor : QColor(255, 255, 255));
            if (descriptor.visualType == FixtureVisualType::Derby)
            {
                // Derby static preview uses the generic gel colour.
                em.profile = EmissionProfile::Steady;
            }
            em.intensity = 1.0;
            result << em;
        }
        m_lastEmitterCount = result.size();
        return result;
    }

    if (liveState.values.isEmpty())
        return result;  // DMX missing -> dark, no residual beam

    if (descriptor.channels.isEmpty())
    {
        // Unknown/no-channel fixture: deterministic generic preview that still
        // renders and illuminates instead of returning null.
        FixtureLiveState staticState;
        QList<LightEmitter> fallback = solve(descriptor, placement, staticState, timeSeconds);
        if (descriptor.fixtureType == FixtureType::Other)
        {
            recordDiagnostic(QStringLiteral("fixture %1: unknown fixture type, using generic fallback")
                             .arg(descriptor.fixtureId ? descriptor.fixtureId
                                                       : placement.key.fixtureId));
            for (LightEmitter &em : fallback)
                em.fallbackVisual = true;
        }
        m_lastEmitterCount = fallback.size();
        return fallback;
    }

    const QByteArray &values = liveState.values;
    const bool hasChannels = !descriptor.channels.isEmpty();
    const int effectiveHeadCount = hasChannels
            ? qMax(1, descriptor.headCount > 0 ? descriptor.headCount
                                               : descriptor.heads.size())
            : qMax(1, descriptor.headCount);

    // Fixture-level master gate (16-bit aware).
    double masterGate = 1.0;
    if (descriptor.masterMsb >= 0 || descriptor.masterLsb >= 0)
        masterGate *= normalizedChannel(descriptor.masterMsb, descriptor.masterLsb, values);

    // Fixture dimmer for single-head fixtures is the head dimmer; multi-head
    // fixtures apply each head's own dimmer below.
    QList<QList<LightEmitter>> perHead;
    QList<double> headPriorities;

    auto &lastTime = m_lastTimes[descriptor.fixtureId ? descriptor.fixtureId
                                                      : placement.key.fixtureId];

    for (int h = 0; h < effectiveHeadCount; ++h)
    {
        FixtureHeadDescriptor fallbackHead;
        fallbackHead.index = 0;
        for (int i = 0; i < descriptor.channels.size(); ++i)
            fallbackHead.channels << i;
        const FixtureHeadDescriptor *headPtr = nullptr;
        if (hasChannels)
        {
            if (h < descriptor.heads.size())
                headPtr = &descriptor.heads.at(h);
            else
                headPtr = &fallbackHead;
        }
        else
        {
            headPtr = &fallbackHead;
        }
        const FixtureHeadDescriptor &head = *headPtr;
        const QList<int> headChannels = allChannelsForHead(descriptor, head);
        const quint32 fixtureId = descriptor.fixtureId ? descriptor.fixtureId
                                                       : placement.key.fixtureId;

        double headGate = masterGate;
        bool hasDimmerGate = descriptor.masterMsb >= 0 || descriptor.masterLsb >= 0;
        const bool hasHeadIntensityChannel =
                hasChannels && (head.intensityMsb >= 0 || head.intensityLsb >= 0);
        const bool hasHeadIntensityData =
                (head.intensityMsb >= 0 && head.intensityMsb < values.size()) ||
                (head.intensityLsb >= 0 && head.intensityLsb < values.size());
        if (hasHeadIntensityChannel && hasHeadIntensityData)
        {
            headGate *= normalizedChannel(head.intensityMsb, head.intensityLsb, values);
            hasDimmerGate = true;
        }
        else if (hasHeadIntensityChannel && !hasHeadIntensityData)
        {
            // Missing per-head data: fall back to the fixture-level value when
            // one exists, otherwise the pixel/head is dark.
            if (hasDimmerGate)
                headGate = masterGate;
            else
                headGate = 0.0;
            hasDimmerGate = true;
        }

        // Shutter / strobe gates every head. Shared fixture-level shutters and
        // a shared head-0 shutter apply to every head; per-head shutters win
        // when present.
        QVector<int> effectiveShutters = hasChannels ? head.shutters : QVector<int>();
        if (hasChannels)
        {
            for (int global : descriptor.globalChannels)
            {
                if (global < 0 || global >= descriptor.channels.size() ||
                    descriptor.channels.at(global).group != ChannelGroup::Shutter ||
                    effectiveShutters.contains(global))
                    continue;
                const QString name = descriptor.channels.at(global).name.toLower();
                if (name.contains(QStringLiteral("white bar")) ||
                    name.contains(QStringLiteral("whitebar")))
                    continue;
                effectiveShutters << global;
            }
            if (effectiveShutters.isEmpty())
            {
                for (const FixtureHeadDescriptor &other : descriptor.heads)
                {
                    if (!other.shutters.isEmpty())
                    {
                        effectiveShutters = other.shutters;
                        break;
                    }
                }
            }
        }
        const ShutterResult shutter = hasChannels
                ? evaluateShutters(descriptor, effectiveShutters, values)
                : ShutterResult();
        if (shutter.closed)
        {
            deactivateHead(fixtureId, h);
            continue;
        }
        if (shutter.unknown)
            recordDiagnostic(QStringLiteral("fixture %1: unknown shutter capability, assuming open")
                             .arg(fixtureId));

        double temporalFactor = 1.0;
        EmissionProfile profile = EmissionProfile::Steady;
        double profilePhase = 0.0;
        double profileFreq = 0.0;
        double profileDuty = 0.5;
        if (!shutter.strobe)
            advancePhase(fixtureId, h, QStringLiteral("shutter"), false, 0.0, timeSeconds);
        if (shutter.strobe)
        {
            profile = shutter.profile;
            profileFreq = qBound(kMinStrobeHz, shutter.frequency, kMaxStrobeHz);
            profileDuty = qBound(0.05, shutter.duty, 0.95);
            double rate = profileFreq;
            const double phase = advancePhase(fixtureId, h, QStringLiteral("shutter"),
                                              true, rate, timeSeconds);
            profilePhase = phase;
            switch (profile)
            {
            case EmissionProfile::Strobe:
                temporalFactor = (phase < 0.5) ? 1.0 : 0.0;
                break;
            case EmissionProfile::Pulse:
                temporalFactor = (phase < profileDuty) ? 1.0 : 0.0;
                break;
            case EmissionProfile::RampUp:
                temporalFactor = phase;
                break;
            case EmissionProfile::RampDown:
                temporalFactor = 1.0 - phase;
                break;
            case EmissionProfile::RandomStrobe:
            {
                const quint32 cycle = quint32(qFloor(timeSeconds * profileFreq));
                quint32 hash = fixtureId * 2654435761u ^ (cycle * 2246822519u) ^
                               (quint32(h + 1) * 3266489917u);
                hash ^= hash >> 16;
                temporalFactor = ((hash & 1u) == 0u) ? 1.0 : 0.0;
                break;
            }
            default:
                break;
            }
        }

        // Color computation in linear RGB.
        QVector3D baseColor(0.0f, 0.0f, 0.0f);
        bool foundMixer = false;

        if (hasChannels)
        {
            if (head.rgb.size() == 3 && int(head.rgb.at(2)) < values.size())
            {
                const QVector3D r = colorToLinear(QColor(uchar(values.at(head.rgb.at(0))), 0, 0));
                const QVector3D g = colorToLinear(QColor(0, uchar(values.at(head.rgb.at(1))), 0));
                const QVector3D b = colorToLinear(QColor(0, 0, uchar(values.at(head.rgb.at(2)))));
                baseColor = QVector3D(r.x(), g.y(), b.z());
                foundMixer = true;
            }
            if (head.cmy.size() == 3 && int(head.cmy.at(2)) < values.size())
            {
                // Subtractive CMY filters over white; existing model lets CMY
                // take priority when both RGB and CMY channels exist.
                const double c = 1.0 - uchar(values.at(head.cmy.at(0))) / 255.0;
                const double m = 1.0 - uchar(values.at(head.cmy.at(1))) / 255.0;
                const double y = 1.0 - uchar(values.at(head.cmy.at(2))) / 255.0;
                const QColor cmyColor = QColor::fromRgbF(float(c), float(m), float(y));
                baseColor = colorToLinear(cmyColor);
                foundMixer = true;
            }

            struct ExtraChannel { int index; QColor colour; };
            const ExtraChannel extras[] = {
                { head.white, QColor(Qt::white) },
                { head.amber, QColor(0xFF7E00) },
                { head.uv, QColor(0x9400D3) },
                { head.lime, QColor(0xADFF2F) },
                { head.indigo, QColor(0x4B0082) }
            };
            for (const ExtraChannel &e : extras)
            {
                if (e.index < 0 || e.index >= values.size())
                    continue;
                if (e.index >= descriptor.channels.size())
                    continue;
                const double t = uchar(values.at(e.index)) / 255.0;
                if (t <= 0.0)
                    continue;
                const QVector3D add = colorToLinear(e.colour) * float(t);
                if (!foundMixer)
                    baseColor = QVector3D(0.0f, 0.0f, 0.0f);
                baseColor += add;
                foundMixer = true;
            }
        }

        // Colour wheels.
        QVector<QVector3D> wheelColors;
        double wheelSpeed = 0.0;
        QVector3D splitColor(0.0f, 0.0f, 0.0f);
        bool hasSplit = false;
        QVector3D filterBase = foundMixer ? baseColor : QVector3D(1.0f, 1.0f, 1.0f);
        bool hasWheelColor = false;
        double wheelPhase = 0.0;

        if (hasChannels)
        {
            for (int wheel : head.colorWheels)
            {
                if (wheel < 0 || wheel >= descriptor.channels.size() || wheel >= values.size())
                    continue;
                const ChannelDescriptor &ch = descriptor.channels.at(wheel);
                const uchar val = uchar(values.at(wheel));
                const CapabilityDescriptor *cap = findCapability(ch, val);
                if (cap == nullptr)
                    continue;

                if (cap->type == CapabilityType::SingleColor)
                {
                    const QColor wc = cap->resources.value(0).value<QColor>();
                    if (wc.isValid())
                    {
                        filterBase *= colorToLinear(wc);
                        hasWheelColor = true;
                    }
                    else
                    {
                        recordDiagnostic(QStringLiteral("fixture %1: invalid colour wheel resource")
                                         .arg(fixtureId));
                    }
                }
                else if (cap->type == CapabilityType::DoubleColor)
                {
                    const QColor c1 = cap->resources.value(0).value<QColor>();
                    const QColor c2 = cap->resources.value(1).value<QColor>();
                    if (c1.isValid())
                    {
                        const QVector3D first = filterBase * colorToLinear(c1);
                        if (c2.isValid())
                        {
                            splitColor = filterBase * colorToLinear(c2);
                            hasSplit = true;
                        }
                        filterBase = first;
                        hasWheelColor = true;
                    }
                    else
                    {
                        recordDiagnostic(QStringLiteral("fixture %1: invalid colour wheel resource")
                                         .arg(fixtureId));
                    }
                }
                else
                {
                    const double rate = rotationRate(cap, val, 0.15, 1.2);
                    if (rate != 0.0)
                    {
                        wheelSpeed = rate;
                        QList<QColor> slotColors;
                        for (const CapabilityDescriptor &slot : ch.capabilities)
                        {
                            if (slot.type == CapabilityType::SingleColor)
                            {
                                const QColor sc = slot.resources.value(0).value<QColor>();
                                if (sc.isValid() && (slotColors.isEmpty() || slotColors.last() != sc))
                                    slotColors << sc;
                            }
                            else if (slot.type == CapabilityType::DoubleColor)
                            {
                                const QColor c1 = slot.resources.value(0).value<QColor>();
                                const QColor c2 = slot.resources.value(1).value<QColor>();
                                if (c1.isValid() && (slotColors.isEmpty() || slotColors.last() != c1))
                                    slotColors << c1;
                                if (c2.isValid() && (slotColors.isEmpty() || slotColors.last() != c2))
                                    slotColors << c2;
                            }
                        }
                        wheelColors.clear();
                        for (const QColor &slot : slotColors)
                            wheelColors << filterBase * colorToLinear(slot);
                        if (wheelColors.isEmpty())
                        {
                            recordDiagnostic(QStringLiteral("fixture %1: colour wheel has no slots, using rainbow")
                                             .arg(fixtureId));
                            for (int i = 0; i < 6; ++i)
                            {
                                const QColor rainbow = QColor::fromHsvF(i / 6.0, 0.9, 1.0);
                                wheelColors << filterBase * colorToLinear(rainbow);
                            }
                        }
                        const QString key = QStringLiteral("wheel:%1").arg(wheel);
                        wheelPhase = advancePhase(fixtureId, h, key, true, rate, timeSeconds);
                    }
                }
            }
        }

        if (wheelSpeed == 0.0 && hasChannels)
        {
            for (int wheel : head.colorWheels)
                advancePhase(fixtureId, h, QStringLiteral("wheel:%1").arg(wheel),
                             false, 0.0, timeSeconds);
        }
        QVector3D colorLinear(0.0f, 0.0f, 0.0f);
        if (wheelSpeed != 0.0 && !wheelColors.isEmpty())
        {
            const int idx = qBound(0, int(wheelPhase * wheelColors.size()), wheelColors.size() - 1);
            colorLinear = wheelColors.at(idx);
            baseColor = colorLinear;
            filterBase = colorLinear;
        }
        else if (hasSplit)
        {
            colorLinear = filterBase;
            wheelColors << filterBase << splitColor;
        }
        else if (hasWheelColor)
        {
            colorLinear = filterBase;
        }
        else if (foundMixer)
        {
            colorLinear = baseColor;
        }
        else
        {
            // No colour channels -> static gel/default colour.
            colorLinear = colorToLinear(placement.gelColor.isValid()
                                        ? placement.gelColor : QColor(232, 232, 228));
        }
        colorLinear = clampLinear(colorLinear);

        // Single-head fixtures without a dimmer use colour presence as
        // intensity (contract01). Multi-head RGB bars carry per-head levels in
        // their colour channels and must not be attenuated twice.
        if (hasChannels && !hasDimmerGate && descriptor.headCount <= 1)
        {
            if (!head.rgb.isEmpty())
            {
                headGate *= qMax(double(colorLinear.x()),
                                 qMax(double(colorLinear.y()), double(colorLinear.z())));
            }
            else if (!head.cmy.isEmpty())
            {
                headGate *= qMax(double(colorLinear.x()),
                                 qMax(double(colorLinear.y()), double(colorLinear.z())));
            }
        }

        if (qMax(double(colorLinear.x()), qMax(double(colorLinear.y()),
                                               double(colorLinear.z()))) <= 1e-6)
        {
            deactivateHead(fixtureId, h);
            continue;
        }

        double intensity = headGate * temporalFactor;
        if (!qIsFinite(intensity))
            intensity = 0.0;
        intensity = qBound(0.0, intensity, 2.0);
        if (headGate <= 1e-6 || temporalFactor <= 1e-6)
        {
            deactivateHead(fixtureId, h);
            continue;
        }
        if (qMax(double(colorLinear.x()), qMax(double(colorLinear.y()),
                                               double(colorLinear.z()))) <= 1e-6 && !hasChannels)
            continue;

        // Optics: beam angle, zoom, focus, frost, iris, framing.
        double lensMin = descriptor.lensMinDeg;
        double lensMax = descriptor.lensMaxDeg;
        if (!qIsFinite(lensMin) || lensMin <= 0.0)
            lensMin = 0.0;
        if (!qIsFinite(lensMax) || lensMax <= 0.0)
            lensMax = 0.0;
        if (lensMin <= 0.0 && lensMax <= 0.0)
            lensMin = lensMax = kDefaultBeamDeg;
        else if (lensMin <= 0.0)
            lensMin = lensMax;
        else if (lensMax <= 0.0)
            lensMax = lensMin;
        if (lensMax < lensMin)
            std::swap(lensMin, lensMax);
        lensMin = qBound(kMinBeamDeg, lensMin, kMaxBeamDeg);
        lensMax = qBound(kMinBeamDeg, lensMax, kMaxBeamDeg);
        double beamDeg = lensMax;
        double zoom = 1.0;

        if (hasChannels)
        {
            const int zoomCh = findChannelMatching(descriptor, headChannels,
                [](const ChannelDescriptor &ch, int) {
                    return ch.preset == ChannelPreset::BeamZoomSmallBig ||
                           ch.preset == ChannelPreset::BeamZoomBigSmall ||
                           ch.preset == ChannelPreset::BeamZoomFine ||
                           ch.name.toLower().contains(QStringLiteral("zoom"));
                });
            if (zoomCh >= 0 && zoomCh < values.size())
            {
                const double t = uchar(values.at(zoomCh)) / 255.0;
                const ChannelDescriptor &ch = descriptor.channels.at(zoomCh);
                const double dirT = (ch.preset == ChannelPreset::BeamZoomBigSmall) ? (1.0 - t) : t;
                if (lensMax > lensMin)
                {
                    beamDeg = lensMin + (lensMax - lensMin) * dirT;
                    zoom = dirT;
                }
            }

            double focusSpread = 0.0;
            const int focusCh = findChannelMatching(descriptor, headChannels,
                [](const ChannelDescriptor &ch, int) {
                    return ch.preset == ChannelPreset::BeamFocusNearFar ||
                           ch.preset == ChannelPreset::BeamFocusFarNear ||
                           ch.preset == ChannelPreset::BeamFocusFine ||
                           ch.name.toLower().contains(QStringLiteral("focus"));
                });
            if (focusCh >= 0 && focusCh < values.size())
            {
                double t = uchar(values.at(focusCh)) / 255.0;
                if (descriptor.channels.at(focusCh).preset == ChannelPreset::BeamFocusFarNear)
                    t = 1.0 - t;
                focusSpread = t * 10.0;
            }

            double frostSpread = 0.0;
            const int frostCh = findChannelMatching(descriptor, headChannels,
                [](const ChannelDescriptor &ch, int) {
                    return ch.name.toLower().contains(QStringLiteral("frost"));
                });
            double frostFactor = 0.0;
            if (frostCh >= 0 && frostCh < values.size())
            {
                frostFactor = uchar(values.at(frostCh)) / 255.0;
                frostSpread = frostFactor * 20.0;
                intensity *= (1.0 - 0.25 * frostFactor);
            }

            double iris = 1.0;
            const int irisCh = findChannelMatching(descriptor, headChannels,
                [](const ChannelDescriptor &ch, int) {
                    return ch.preset == ChannelPreset::ShutterIrisMinToMax ||
                           ch.preset == ChannelPreset::ShutterIrisMaxToMin ||
                           ch.preset == ChannelPreset::ShutterIrisFine ||
                           ch.name.toLower().contains(QStringLiteral("iris"));
                });
            if (irisCh >= 0 && irisCh < values.size())
            {
                double t = uchar(values.at(irisCh)) / 255.0;
                if (descriptor.channels.at(irisCh).preset == ChannelPreset::ShutterIrisMaxToMin)
                    t = 1.0 - t;
                iris = 0.05 + 0.95 * t;
                intensity *= (0.25 + 0.75 * iris);
            }

            FramingCuts cuts;
            QList<int> framingChannels;
            for (int idx : headChannels)
            {
                if (idx < 0 || idx >= descriptor.channels.size())
                    continue;
                const QString name = descriptor.channels.at(idx).name.toLower();
                if (name.contains(QStringLiteral("framing")) ||
                    name.contains(QStringLiteral("blade")) ||
                    name.contains(QStringLiteral("barn")))
                    framingChannels << idx;
            }
            if (framingChannels.size() >= 4)
            {
                // Assign sides by name, otherwise in left/right/top/bottom order.
                int left = -1, right = -1, top = -1, bottom = -1;
                for (int idx : framingChannels)
                {
                    const QString n = descriptor.channels.at(idx).name.toLower();
                    if (n.contains(QStringLiteral("left"))) left = idx;
                    else if (n.contains(QStringLiteral("right"))) right = idx;
                    else if (n.contains(QStringLiteral("top")) || n.contains(QStringLiteral("upper"))) top = idx;
                    else if (n.contains(QStringLiteral("bottom")) || n.contains(QStringLiteral("lower"))) bottom = idx;
                }
                if (left < 0) left = framingChannels.at(0);
                if (right < 0) right = framingChannels.at(1);
                if (top < 0) top = framingChannels.at(2);
                if (bottom < 0) bottom = framingChannels.at(3);
                auto cutFor = [&](int idx) {
                    return (idx >= 0 && idx < values.size()) ? uchar(values.at(idx)) / 255.0 : 0.0;
                };
                cuts.left = cutFor(left);
                cuts.right = cutFor(right);
                cuts.top = cutFor(top);
                cuts.bottom = cutFor(bottom);
                if (cuts.left + cuts.right >= 0.999 || cuts.top + cuts.bottom >= 0.999)
                {
                    deactivateHead(fixtureId, h);
                    continue;   // impossible aperture clamps to zero emission
                }
            }

            QSet<int> opticalChannels;
            if (zoomCh >= 0) opticalChannels.insert(zoomCh);
            if (focusCh >= 0) opticalChannels.insert(focusCh);
            if (frostCh >= 0) opticalChannels.insert(frostCh);
            if (irisCh >= 0) opticalChannels.insert(irisCh);
            for (int idx : framingChannels) opticalChannels.insert(idx);
            for (int idx : headChannels)
            {
                if (idx < 0 || idx >= descriptor.channels.size())
                    continue;
                const ChannelDescriptor &ch = descriptor.channels.at(idx);
                if (ch.group == ChannelGroup::Beam && !opticalChannels.contains(idx))
                {
                    recordDiagnostic(QStringLiteral("fixture %1: unsupported optics channel \"%2\" ignored")
                                     .arg(fixtureId).arg(ch.name));
                }
            }

            beamDeg = qBound(kMinBeamDeg, beamDeg + focusSpread + frostSpread, kMaxBeamDeg);
            if (fixtureHasWhiteBar(descriptor))
                beamDeg = qMin(beamDeg, 22.0);

            // Gobo cookie and prism fan.
            QString goboPath;
            bool goboShake = false;
            double goboRate = 0.0;
            bool prismOn = false;
            int prismFaces = 1;
            double prismRate = 0.0;
            auto scanForGoboPrism = [&](int idx)
            {
                if (idx < 0 || idx >= descriptor.channels.size() || idx >= values.size())
                    return;
                const ChannelDescriptor &ch = descriptor.channels.at(idx);
                const uchar val = uchar(values.at(idx));
                if (ch.group == ChannelGroup::Gobo)
                {
                    const CapabilityDescriptor *cap = findCapability(ch, val);
                    if (cap == nullptr)
                        return;
                    if (cap->preset == CapabilityPreset::GoboMacro ||
                        cap->preset == CapabilityPreset::GoboShakeMacro)
                    {
                        const QString path = cap->resources.value(0).toString();
                        if (goboPath.isEmpty() && !isOpenGoboPath(path))
                        {
                            if (QFileInfo::exists(path))
                            {
                                goboPath = path;
                                goboShake = (cap->preset == CapabilityPreset::GoboShakeMacro);
                            }
                            else
                            {
                                recordDiagnostic(QStringLiteral("fixture %1: gobo image not found: %2")
                                                 .arg(fixtureId).arg(path));
                            }
                        }
                    }
                    else
                    {
                        const double rate = rotationRate(cap, val, 0.8, 12.0);
                        if (rate != 0.0)
                            goboRate = rate;
                    }
                }
                else if (ch.group == ChannelGroup::Prism)
                {
                    if (ch.preset == ChannelPreset::PrismRotationSlowFast ||
                        ch.preset == ChannelPreset::PrismRotationFastSlow)
                    {
                        if (val > 0)
                        {
                            prismOn = true;
                            if (prismFaces < 2)
                                prismFaces = 3;
                            const double t = val / 255.0;
                            prismRate = (ch.preset == ChannelPreset::PrismRotationSlowFast)
                                    ? 1.2 + 8.8 * t : 10.0 - 8.8 * t;
                        }
                        return;
                    }
                    const CapabilityDescriptor *cap = findCapability(ch, val);
                    if (cap == nullptr)
                        return;
                    if (cap->preset == CapabilityPreset::PrismEffectOn)
                    {
                        int faces = cap->resources.value(0).toInt();
                        if (faces < 2)
                            faces = 3;
                        prismFaces = qBound(2, faces, 8);
                        prismOn = true;
                    }
                    else if (cap->preset == CapabilityPreset::PrismEffectOff)
                    {
                        // keep another prism channel's state
                    }
                    else
                    {
                        const double rate = rotationRate(cap, val, 1.2, 10.0);
                        if (rate != 0.0)
                        {
                            prismOn = true;
                            if (prismFaces < 2)
                                prismFaces = 3;
                            prismRate = rate;
                        }
                    }
                }
            };
            for (int idx : headChannels)
                scanForGoboPrism(idx);

            double goboPhase = 0.0;
            if (goboRate != 0.0 || goboShake)
                goboPhase = advancePhase(fixtureId, h, QStringLiteral("gobo"),
                                         true, goboRate / (2.0 * M_PI), timeSeconds);
            else
                advancePhase(fixtureId, h, QStringLiteral("gobo"), false, 0.0, timeSeconds);
            if (goboShake)
                goboPhase = 0.5 + 0.5 * qSin(timeSeconds * 2.0 * M_PI * 2.2) * 0.35;

            double prismPhase = 0.0;
            if (prismOn && prismRate != 0.0)
                prismPhase = advancePhase(fixtureId, h, QStringLiteral("prism"),
                                          true, prismRate / (2.0 * M_PI), timeSeconds);
            else if (!prismOn)
                advancePhase(fixtureId, h, QStringLiteral("prism"), false, 0.0, timeSeconds);

            // Build one base emitter, then expand prism/effect fans.
            const quint32 fid = fixtureId;
            const quint32 seed = fid * 2654435761u ^ quint32(h + 1) * 40503u;
            QList<LightEmitter> headEmitters;

            auto makeEmitter = [&](int emitterIndex)
            {
                LightEmitter em;
                em.fixtureId = fid;
                em.headIndex = h;
                em.emitterIndex = emitterIndex;
                em.stableId = makeStableId(fid, placement.key.linkedIndex, h, emitterIndex);

                const QQuaternion mount = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), placement.yaw)
                                        * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), placement.pitch);
                QVector3D forward = mount.rotatedVector(QVector3D(0.0f, 1.0f, 0.0f));
                QVector3D origin = placement.pos;
                const double sy = safeDimension(placement.size.y());
                const double sx = safeDimension(placement.size.x());
                const double sz = safeDimension(placement.size.z());

                if (descriptor.visualType == FixtureVisualType::MovingHead ||
                    descriptor.visualType == FixtureVisualType::Scanner)
                {
                    const FixtureCalibration &cal = placement.calibration.valid
                            ? placement.calibration : descriptor.calibration;
                    bool haveCalibrated = false;
                    if (cal.valid && cal.panChannel >= 0 && cal.tiltChannel >= 0 &&
                        cal.panChannel < values.size() && cal.tiltChannel < values.size())
                    {
                        const double panAngle = cal.panK * uchar(values.at(cal.panChannel)) + cal.panT;
                        const double tiltAngle = cal.tiltK * uchar(values.at(cal.tiltChannel)) + cal.tiltT;
                        forward = CoordinateSystem::beamDirection(panAngle, tiltAngle);
                        haveCalibrated = true;
                    }
                    if (!haveCalibrated)
                    {
                        double panNorm = normalizedChannel(head.panMsb, head.panLsb, values);
                        double tiltNorm = normalizedChannel(head.tiltMsb, head.tiltLsb, values);
                        if (descriptor.panSwap)
                            std::swap(panNorm, tiltNorm);
                        if (descriptor.panInvert)
                            panNorm = 1.0 - panNorm;
                        if (descriptor.tiltInvert)
                            tiltNorm = 1.0 - tiltNorm;
                        const double panDeg = (panNorm - 0.5) * descriptor.panMaxDeg;
                        const double tiltDeg = (tiltNorm - 0.5) * descriptor.tiltMaxDeg;
                        const double yaw = placement.yaw + panDeg;
                        const double pitch = qBound(-90.0, placement.pitch + tiltDeg, 90.0);
                        const QQuaternion headRot =
                                QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), yaw)
                                * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), pitch);
                        forward = headRot.rotatedVector(QVector3D(0.0f, 1.0f, 0.0f));
                    }
                    origin = placement.pos + forward * float(sy * 0.5 + 0.02);
                }
                else
                {
                    const QQuaternion rot = mount;
                    if (descriptor.ledCols * descriptor.ledRows > 1)
                    {
                        const int cols = qMax(1, descriptor.ledCols);
                        const int rows = qMax(1, descriptor.ledRows);
                        const int col = h % cols;
                        // the first row of a strobe panel is on top
                        const int row = descriptor.visualType == FixtureVisualType::Strobe
                                ? rows - 1 - (h / cols) % rows : (h / cols) % rows;
                        const double dx = sx / cols;
                        const double dz = sz / rows;
                        const QVector3D local(-sx * 0.5 + dx * (col + 0.5),
                                              sy * 0.5 + 0.01,
                                              -sz * 0.5 + dz * (row + 0.5));
                        origin = placement.pos + rot.rotatedVector(local);
                    }
                    else
                    {
                        origin = placement.pos + rot.rotatedVector(
                                    QVector3D(0.0f, float(sy * 0.5 + 0.015), 0.0f));
                    }
                }

                setBasis(em, forward);
                em.origin = origin;
                em.kind = EmitterKind::Spot;
                if (descriptor.visualType == FixtureVisualType::Bar ||
                    descriptor.visualType == FixtureVisualType::Strobe)
                    em.kind = EmitterKind::Rectangular;
                else if (descriptor.visualType == FixtureVisualType::Laser)
                    em.kind = EmitterKind::Laser;
                else if (descriptor.visualType == FixtureVisualType::Dimmer &&
                         descriptor.fixtureType == FixtureType::Dimmer)
                    em.kind = EmitterKind::Point;
                else if (descriptor.visualType == FixtureVisualType::Scanner)
                    em.kind = EmitterKind::Effect;

                em.linearColor = colorLinear;
                em.wheelColors = wheelColors;
                em.wheelPhase = wheelPhase;
                em.wheelSpeed = wheelSpeed;
                em.intensity = intensity;
                em.outerConeDeg = qBound(kMinBeamDeg, beamDeg, kMaxBeamDeg);
                em.innerConeDeg = em.outerConeDeg * 0.85;
                em.rectWidth = sx;
                em.rectHeight = sz;
                em.apertureRadius = qMax(0.01, sx * 0.18 * iris);
                em.focusSpreadDeg = focusSpread;
                em.frostSpreadDeg = frostSpread;
                em.iris = iris;
                em.zoom = zoom;
                em.goboPath = goboPath;
                em.goboRotationRad = goboPhase * 2.0 * M_PI;
                em.goboShake = goboShake;
                em.framing = cuts;
                em.profile = profile;
                em.strobeFrequencyHz = profileFreq;
                em.strobeDuty = profileDuty;
                em.profilePhase = profilePhase;
                em.profileSeed = seed;
                em.prismFaces = prismFaces;
                em.prismSpreadDeg = prismOn ? qBound(2.5, 2.0 + 0.8 * prismFaces, 8.0) : 0.0;
                em.prismRotationRad = prismPhase * 2.0 * M_PI;
                em.visible = true;
                em.animated = (profile != EmissionProfile::Steady) ||
                        (wheelSpeed != 0.0) || goboShake || (goboRate != 0.0) ||
                        (prismOn && prismRate != 0.0) ||
                        (descriptor.visualType == FixtureVisualType::Derby);
                return em;
            };

            if (descriptor.visualType == FixtureVisualType::Laser ||
                descriptor.fixtureType == FixtureType::Laser)
            {
                LightEmitter em = makeEmitter(0);
                em.kind = EmitterKind::Laser;
                em.outerConeDeg = qBound(0.05, em.outerConeDeg, 1.5);
                em.innerConeDeg = em.outerConeDeg * 0.9;
                em.intensity = qMin(em.intensity, 0.8);  // safety visualization clamp
                const int patternCount = 1;
                for (int i = 0; i < patternCount; ++i)
                {
                    if (i > 0)
                    {
                        em.emitterIndex = i;
                        em.stableId = (quint64(fid) << 32) | (quint64(h) << 16) | quint64(i);
                    }
                    headEmitters << em;
                }
            }
            else if (descriptor.visualType == FixtureVisualType::Derby)
            {
                const int beams = 6;
                const double tilt = 0.9;
                const double ct = qCos(tilt);
                const double st = qSin(tilt);
                const QQuaternion mount = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), placement.yaw)
                                        * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), placement.pitch);
                double effectPhase = advancePhase(fixtureId, h, QStringLiteral("effect"),
                                                  true, 0.35, timeSeconds);
                for (int i = 0; i < beams; ++i)
                {
                    LightEmitter em = makeEmitter(i);
                    const double a = 2.0 * M_PI * i / beams + effectPhase * 2.0 * M_PI;
                    const QVector3D localDir(qCos(a) * st, qSin(a) * st, -ct);
                    const QVector3D dir = mount.rotatedVector(localDir).normalized();
                    setBasis(em, dir);
                    em.kind = EmitterKind::Effect;
                    em.outerConeDeg = qBound(6.0, em.outerConeDeg, 18.0);
                    em.innerConeDeg = em.outerConeDeg * 0.8;
                    headEmitters << em;
                }
            }
            else if (prismOn && prismFaces > 1)
            {
                const LightEmitter base = makeEmitter(0);
                const double spreadRad = qDegreesToRadians(base.prismSpreadDeg);
                for (int face = 0; face < prismFaces; ++face)
                {
                    LightEmitter em = base;
                    em.emitterIndex = face;
                    em.prismFaceIndex = face;
                    em.stableId = makeStableId(fid, placement.key.linkedIndex, h, face);
                    const double angle = 2.0 * M_PI * face / prismFaces + prismPhase * 2.0 * M_PI;
                    const QVector3D fanDir = (base.forward * float(qCos(spreadRad)) +
                                              (base.right * float(qCos(angle)) +
                                               base.up * float(qSin(angle))) * float(qSin(spreadRad)));
                    setBasis(em, fanDir);
                    headEmitters << em;
                }
            }
            else
            {
                headEmitters << makeEmitter(0);
            }

            // Unsupported exotic effect falls back to a generic beam with diagnostic.
            if (descriptor.fixtureType == FixtureType::Effect &&
                descriptor.visualType != FixtureVisualType::Derby)
            {
                recordDiagnostic(QStringLiteral("fixture %1: unsupported effect, using generic beam")
                                 .arg(fixtureId));
                for (LightEmitter &em : headEmitters)
                    em.fallbackVisual = true;
            }

            // Keep per-head priority for the global cap.
            double headPriority = 0.0;
            for (const LightEmitter &em : headEmitters)
                headPriority = qMax(headPriority, em.intensity);
            perHead << headEmitters;
            headPriorities << headPriority;
        }
    }

    // Preserve deterministic emitter order but cap huge matrices, prioritizing
    // contributing heads first.
    QList<int> order;
    for (int i = 0; i < perHead.size(); ++i)
        order << i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return headPriorities.at(a) > headPriorities.at(b);
    });
    int total = 0;
    QSet<int> kept;
    for (int idx : order)
    {
        const int count = perHead.at(idx).size();
        if (total + count <= m_maxEmitters)
        {
            kept.insert(idx);
            total += count;
        }
        else
        {
            m_lastTruncated = true;
            recordDiagnostic(QStringLiteral("fixture %1: emitter cap %2 reached")
                             .arg(descriptor.fixtureId ? descriptor.fixtureId
                                                       : placement.key.fixtureId)
                             .arg(m_maxEmitters));
        }
    }
    for (int i = 0; i < perHead.size(); ++i)
    {
        if (kept.contains(i))
            result << perHead.at(i);
    }

    // Dedicated white-bar channels (e.g. Varytec Colors NerveStrobe HP) are
    // emitted as their own auxiliary white emitter instead of gating the RGBW
    // heads.
    if (hasChannels && result.size() < m_maxEmitters)
    {
        int whiteBarDimmer = -1;
        QVector<int> whiteBarShutters;
        for (int idx : descriptor.globalChannels)
        {
            if (idx < 0 || idx >= descriptor.channels.size())
                continue;
            const ChannelDescriptor &ch = descriptor.channels.at(idx);
            const QString name = ch.name.toLower();
            if (!name.contains(QStringLiteral("white bar")) &&
                !name.contains(QStringLiteral("whitebar")))
                continue;
            if (ch.group == ChannelGroup::Shutter)
            {
                if (!name.contains(QStringLiteral("pulse")) &&
                    !name.contains(QStringLiteral("constant")))
                    whiteBarShutters << idx;
            }
            else if (ch.group == ChannelGroup::Intensity &&
                     ch.colour == ChannelColour::NoColour &&
                     !name.contains(QStringLiteral("strobe")) &&
                     !name.contains(QStringLiteral("pulse")))
            {
                whiteBarDimmer = idx;
            }
        }
        if (whiteBarDimmer >= 0 && whiteBarDimmer < values.size())
        {
            const double level = uchar(values.at(whiteBarDimmer)) / 255.0;
            const ShutterResult shutter = evaluateShutters(
                        descriptor, whiteBarShutters, values);
            double temporalFactor = 1.0;
            EmissionProfile profile = EmissionProfile::Steady;
            double profilePhase = 0.0;
            double profileFreq = 0.0;
            double profileDuty = 0.5;
            const int auxHead = 0x7FFF;
            if (shutter.closed || level <= 1e-4)
            {
                advancePhase(descriptor.fixtureId ? descriptor.fixtureId
                                                  : placement.key.fixtureId,
                             auxHead, QStringLiteral("shutter"), false, 0.0, timeSeconds);
            }
            else if (shutter.strobe)
            {
                profile = shutter.profile;
                profileFreq = qBound(kMinStrobeHz, shutter.frequency, kMaxStrobeHz);
                profileDuty = qBound(0.05, shutter.duty, 0.95);
                profilePhase = advancePhase(
                            descriptor.fixtureId ? descriptor.fixtureId
                                                 : placement.key.fixtureId,
                            auxHead, QStringLiteral("shutter"), true, profileFreq,
                            timeSeconds);
                switch (profile)
                {
                case EmissionProfile::Strobe:
                    temporalFactor = (profilePhase < 0.5) ? 1.0 : 0.0;
                    break;
                case EmissionProfile::Pulse:
                    temporalFactor = (profilePhase < profileDuty) ? 1.0 : 0.0;
                    break;
                case EmissionProfile::RampUp:
                    temporalFactor = profilePhase;
                    break;
                case EmissionProfile::RampDown:
                    temporalFactor = 1.0 - profilePhase;
                    break;
                case EmissionProfile::RandomStrobe:
                {
                    const quint32 fixtureKey = descriptor.fixtureId
                            ? descriptor.fixtureId : placement.key.fixtureId;
                    const quint32 cycle = quint32(qFloor(timeSeconds * profileFreq));
                    quint32 hash = fixtureKey * 2654435761u ^
                            (cycle * 2246822519u) ^ (quint32(auxHead) * 3266489917u);
                    hash ^= hash >> 16;
                    temporalFactor = ((hash & 1u) == 0u) ? 1.0 : 0.0;
                    break;
                }
                default:
                    break;
                }
            }
            else
            {
                advancePhase(descriptor.fixtureId ? descriptor.fixtureId
                                                  : placement.key.fixtureId,
                             auxHead, QStringLiteral("shutter"), false, 0.0, timeSeconds);
            }
            if (level > 1e-4 && temporalFactor > 1e-4)
            {
                const QQuaternion mount =
                        QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), placement.yaw) *
                        QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), placement.pitch);
                const QVector3D forward = mount.rotatedVector(
                            QVector3D(0.0f, 1.0f, 0.0f));
                const double sx = safeDimension(placement.size.x());
                const double sy = safeDimension(placement.size.y());
                const double sz = safeDimension(placement.size.z());
                LightEmitter em;
                em.fixtureId = descriptor.fixtureId ? descriptor.fixtureId
                                                    : placement.key.fixtureId;
                em.headIndex = -1;
                em.emitterIndex = 0;
                em.stableId = makeStableId(em.fixtureId, placement.key.linkedIndex,
                                           auxHead, 0);
                setBasis(em, forward);
                em.origin = placement.pos +
                        forward * float(sy * 0.5 + 0.012);
                em.kind = EmitterKind::Rectangular;
                em.linearColor = QVector3D(1.0f, 1.0f, 1.0f);
                em.intensity = qBound(0.0, level * temporalFactor, 1.0);
                double beamDeg = descriptor.lensMaxDeg;
                if (!qIsFinite(beamDeg) || beamDeg <= 0.0)
                    beamDeg = kDefaultBeamDeg;
                em.outerConeDeg = qBound(kMinBeamDeg, beamDeg, kMaxBeamDeg);
                em.innerConeDeg = em.outerConeDeg * 0.85;
                em.rectWidth = sx * 0.85;
                em.rectHeight = qMax(0.04, sz * 0.18);
                em.apertureRadius = qMax(0.01, sx * 0.18);
                em.profile = profile;
                em.strobeFrequencyHz = profileFreq;
                em.strobeDuty = profileDuty;
                em.profilePhase = profilePhase;
                em.profileSeed = em.fixtureId * 2654435761u ^ quint32(auxHead);
                em.visible = true;
                em.animated = (profile != EmissionProfile::Steady);
                result << em;
            }
        }
    }

    if (descriptor.fixtureType == FixtureType::Other)
    {
        recordDiagnostic(QStringLiteral("fixture %1: unknown fixture type, using generic fallback")
                         .arg(descriptor.fixtureId ? descriptor.fixtureId
                                                   : placement.key.fixtureId));
        for (LightEmitter &em : result)
            em.fallbackVisual = true;
    }

    lastTime = timeSeconds;
    m_lastEmitterCount = result.size();
    return result;
}

} // namespace preview3d
