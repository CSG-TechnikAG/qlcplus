/*
  Q Light Controller Plus
  smokesimulation.cpp
*/

#include <QtMath>

#include "smokesimulation.h"

namespace preview3d
{

SmokeSimulator::SmokeSimulator()
{
}

void SmokeSimulator::setBounds(const RoomBounds &bounds)
{
    m_bounds = bounds;
}

void SmokeSimulator::clear(quint32 fixtureId)
{
    if (fixtureId == 0)
    {
        m_states.clear();
        m_hazeLevel = 0.0;
        m_fogLevel = 0.0;
    }
    else
    {
        m_states.remove(fixtureId);
    }
}

void SmokeSimulator::retainFixtures(const QList<quint32> &ids)
{
    for (auto it = m_states.begin(); it != m_states.end(); )
    {
        if (!ids.contains(it.key()))
            it = m_states.erase(it);
        else
            ++it;
    }
}

const QList<SmokeParticle> &SmokeSimulator::particles(quint32 fixtureId) const
{
    auto it = m_states.constFind(fixtureId);
    if (it != m_states.constEnd())
        return it->particles;
    return m_empty;
}

double SmokeSimulator::randomUnit(State &state)
{
    // xorshift64* — deterministic across processes and platforms.
    quint64 x = state.rngState;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    state.rngState = x;
    const quint64 v = x * 2685821657736338717ULL;
    return (v >> 11) * (1.0 / 9007199254740992.0);
}

double SmokeSimulator::randomSigned(State &state)
{
    return randomUnit(state) - 0.5;
}

double SmokeSimulator::smokeOutputFor(const FixtureDescriptor &descriptor,
                                      const FixtureLiveState &liveState)
{
    if (!descriptor.isSmoke || liveState.source == LiveSource::None ||
        liveState.values.isEmpty())
        return 0.0;
    const QByteArray &v = liveState.values;
    double result = 0.0;
    bool found = false;
    if (!descriptor.smokeOutputChannels.isEmpty())
    {
        for (int ch : descriptor.smokeOutputChannels)
        {
            if (ch >= 0 && ch < v.size())
            {
                result = qMax(result, uchar(v.at(ch)) / 255.0);
                found = true;
            }
        }
    }
    else
    {
        for (int i = 0; i < descriptor.channels.size() && i < v.size(); ++i)
        {
            const QString name = descriptor.channels.at(i).name.toLower();
            if (name.contains(QStringLiteral("fog")) ||
                name.contains(QStringLiteral("haze")) ||
                name.contains(QStringLiteral("output")) ||
                name.contains(QStringLiteral("pump")) ||
                name.contains(QStringLiteral("volume")))
            {
                result = qMax(result, uchar(v.at(i)) / 255.0);
                found = true;
            }
        }
    }
    if (!found)
    {
        for (int i = 0; i < descriptor.channels.size() && i < v.size(); ++i)
        {
            if (descriptor.channels.at(i).group == ChannelGroup::Intensity)
            {
                result = qMax(result, uchar(v.at(i)) / 255.0);
                found = true;
            }
        }
    }
    return qBound(0.0, result, 1.0);
}

void SmokeSimulator::setEmission(quint32 fixtureId, bool hazer, double intensity,
                                 const FixturePlacement &placement,
                                 const FixtureDescriptor &descriptor)
{
    State &state = m_states[fixtureId];
    if (state.rngState == 1 && !state.emitting && state.particles.isEmpty())
        state.rngState = (quint64(fixtureId) * 0x9E3779B97F4A7C15ULL) ^ 0xD1B54A32D192ED03ULL;
    if (state.rngState == 0)
        state.rngState = 1;

    const QQuaternion rot = QQuaternion::fromAxisAndAngle(QVector3D(0.0, 0.0, 1.0), placement.yaw)
                          * QQuaternion::fromAxisAndAngle(QVector3D(1.0, 0.0, 0.0), placement.pitch);
    const double sy = qMax(0.05, double(placement.size.y()));
    const double sz = qMax(0.05, double(placement.size.z()));
    state.nozzle = placement.pos + rot.rotatedVector(
                QVector3D(0.0f, float(sy * 0.5 + sy * 0.16), float(sz * 0.26)));
    state.dir = rot.rotatedVector(QVector3D(0.0f, 1.0f, 0.0f)).normalized();
    state.pendingIntensity = qBound(0.0, intensity, 1.0);
    state.pendingHazer = hazer;
    state.emitting = true;
    Q_UNUSED(descriptor);
}

void SmokeSimulator::advance(double dtSeconds)
{
    if (!qIsFinite(dtSeconds) || dtSeconds <= 0.0)
        return;
    dtSeconds = qBound(0.0, dtSeconds, 1.0);
    m_pendingTime += dtSeconds;
    // Consume whole fixed steps so identical total time gives identical puffs.
    while (m_pendingTime + 1e-9 >= kFixedStep)
    {
        m_pendingTime -= kFixedStep;
        stepOnce();
    }
}

void SmokeSimulator::stepOnce()
{
    double targetHaze = 0.0;
    double targetFog = 0.0;

    for (auto it = m_states.begin(); it != m_states.end(); ++it)
    {
        State &state = it.value();
        const double inten = state.emitting ? state.pendingIntensity : 0.0;
        const bool hazer = state.pendingHazer;
        if (hazer)
            targetHaze = qMax(targetHaze, inten);
        else
            targetFog = qMax(targetFog, inten);

        if (inten <= 0.005)
            state.accum = 0.0;
        else
        {
            const double rate = (hazer ? 1.4 : 32.0) * inten;
            const int maxParticles = qMax(1, int((hazer ? 22.0 : 110.0) * inten));
            state.accum += rate * kFixedStep;
            while (state.accum >= 1.0)
            {
                state.accum -= 1.0;
                if (state.particles.size() >= maxParticles)
                {
                    state.accum = 0.0;
                    break;
                }
                SmokeParticle p;
                const double spread = hazer ? 0.10 : 0.72;
                const double thrust = hazer ? (0.10 + 0.20 * inten)
                                            : (0.80 + 4.60 * inten);
                p.pos = state.nozzle + QVector3D(float(randomSigned(state) * 0.045),
                                                 float(randomSigned(state) * 0.045),
                                                 float(randomSigned(state) * 0.045));
                p.seed = randomUnit(state) * 20.0;
                p.haze = hazer;
                if (hazer)
                {
                    p.color = QColor(176, 186, 199);
                    p.size = 0.7 + randomUnit(state) * 0.35;
                    p.life = 10.0 + randomUnit(state) * 6.0;
                    p.vel = state.dir * float(thrust * (0.85 + randomUnit(state) * 0.3))
                          + QVector3D(float(randomSigned(state) * spread),
                                      float(randomSigned(state) * spread),
                                      float(0.025 + randomSigned(state) * 0.03));
                }
                else
                {
                    p.color = QColor(174, 180, 187);
                    p.size = 0.12 + randomUnit(state) * 0.09;
                    p.life = 7.0 + randomUnit(state) * 4.0;
                    p.vel = state.dir * float(thrust * (0.82 + randomUnit(state) * 0.36))
                          + QVector3D(float(randomSigned(state) * spread),
                                      float(randomSigned(state) * spread),
                                      float(-0.08 + randomSigned(state) * 0.10));
                }
                state.particles << p;
            }
        }

        const double floorZ = m_bounds.minZ;
        const double ceilingZ = m_bounds.maxZ;
        auto noise = [](double seed, double age) {
            return QVector3D(float(qSin(seed + age * 1.31)),
                             float(qCos(seed * 1.73 + age * 0.87)),
                             float(qSin(seed * 0.61 + age * 1.17) * 0.35));
        };

        for (int i = state.particles.size() - 1; i >= 0; --i)
        {
            SmokeParticle &p = state.particles[i];
            p.age += kFixedStep;
            if (p.age >= p.life)
            {
                state.particles.removeAt(i);
                continue;
            }
            const double u = qBound(0.0, p.age / p.life, 1.0);
            const QVector3D turbulent = noise(p.seed, p.age);
            if (p.haze)
            {
                p.size = 0.7 + 3.2 * (1.0 - qExp(-2.6 * u));
                p.alpha = 0.042 * qPow(1.0 - u, 0.7);
                p.vel += turbulent * float(0.012 * kFixedStep);
                p.vel.setZ(p.vel.z() + float(0.018 * kFixedStep));
                p.vel *= 0.997f;
            }
            else
            {
                p.size = 0.14 + 1.55 * (1.0 - qExp(-2.2 * u));
                p.alpha = 0.12 * qPow(1.0 - u, 1.05);
                p.vel += turbulent * float(0.72 * kFixedStep);
                p.vel.setZ(p.vel.z() - float(0.12 * kFixedStep));
                p.vel *= 0.965f;
            }
            p.pos += p.vel * float(kFixedStep);

            const double margin = qMax(0.03, p.size * 0.75);
            const bool overStage = m_bounds.stageX > 0.0 && m_bounds.stageY > 0.0 &&
                                   p.pos.x() >= 0.0f && p.pos.x() <= float(m_bounds.stageX) &&
                                   p.pos.y() >= 0.0f && p.pos.y() <= float(m_bounds.stageY);
            const double ground = overStage ? 0.0 : floorZ;
            if (p.pos.z() - margin < ground)
            {
                p.pos.setZ(float(ground + margin));
                if (p.vel.z() < 0.0f)
                    p.vel.setZ(-p.vel.z() * 0.18f);
                p.vel.setX(p.vel.x() * 0.97f);
                p.vel.setY(p.vel.y() * 0.97f);
            }
            if (p.pos.z() + margin > ceilingZ)
            {
                p.pos.setZ(float(ceilingZ - margin));
                if (p.vel.z() > 0.0f)
                    p.vel.setZ(-p.vel.z() * 0.2f);
            }
            if (p.pos.x() - margin < m_bounds.minX)
            {
                p.pos.setX(float(m_bounds.minX + margin));
                p.vel.setX(qAbs(p.vel.x()) * 0.25f);
            }
            else if (p.pos.x() + margin > m_bounds.maxX)
            {
                p.pos.setX(float(m_bounds.maxX - margin));
                p.vel.setX(-qAbs(p.vel.x()) * 0.25f);
            }
            if (p.pos.y() - margin < m_bounds.minY)
            {
                p.pos.setY(float(m_bounds.minY + margin));
                p.vel.setY(qAbs(p.vel.y()) * 0.25f);
            }
            else if (p.pos.y() + margin > m_bounds.maxY)
            {
                p.pos.setY(float(m_bounds.maxY - margin));
                p.vel.setY(-qAbs(p.vel.y()) * 0.25f);
            }
        }
    }

    const double smooth = qMin(1.0, kFixedStep * 0.35);
    m_hazeLevel += (targetHaze - m_hazeLevel) * smooth;
    m_fogLevel += (targetFog - m_fogLevel) * smooth;
}

void SmokeSimulator::emitStep(State &state)
{
    Q_UNUSED(state);
}

} // namespace preview3d
