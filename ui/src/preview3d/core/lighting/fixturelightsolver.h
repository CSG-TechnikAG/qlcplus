/*
  Q Light Controller Plus
  fixturelightsolver.h

  Deterministic fixture light solver implementing the fixture edge-case
  contract. Output is plain LightEmitter data; no renderer or Qt Widgets types.
*/

#ifndef FIXTURELIGHTSOLVER_H
#define FIXTURELIGHTSOLVER_H

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include "scene/preview3dscene.h"
#include "fixturedescriptor.h"

namespace preview3d
{

class FixtureLightSolver
{
public:
    static const int kDefaultMaxEmittersPerFixture = 128;
    static constexpr double kDefaultBeamDeg = 25.0;
    static constexpr double kMinBeamDeg = 0.05;
    static constexpr double kMaxBeamDeg = 179.0;
    static constexpr double kMinStrobeHz = 1.0;
    static constexpr double kMaxStrobeHz = 30.0;

    FixtureLightSolver();

    void setMaxEmittersPerFixture(int maxEmitters);
    int maxEmittersPerFixture() const { return m_maxEmitters; }

    QList<LightEmitter> solve(const FixtureDescriptor &descriptor,
                              const FixturePlacement &placement,
                              const FixtureLiveState &liveState,
                              double timeSeconds);

    /** Drop accumulated effect phases for one fixture, or all (0). */
    void reset(quint32 fixtureId = 0);

    /** Rate-limited diagnostics collected since the last clear. */
    const QStringList &diagnostics() const { return m_diagnostics; }
    void clearDiagnostics();

    bool lastSolveTruncated() const { return m_lastTruncated; }
    int lastSolveEmitterCount() const { return m_lastEmitterCount; }

    /** Helpers shared with the UI adapter and tests. */
    static QVector3D linearFromSrgb(const QColor &color);
    static double normalizedChannel(quint32 msb, quint32 lsb,
                                    const QByteArray &values);

private:
    struct PhaseState
    {
        QHash<QString, double> phase;   // normalized 0..1
        QHash<QString, bool> active;
    };

    double advancePhase(quint32 fixtureId, int head, const QString &effect,
                        bool active, double ratePerSecond, double timeSeconds);
    void deactivateHead(quint32 fixtureId, int head);
    void recordDiagnostic(const QString &key);

    int m_maxEmitters = kDefaultMaxEmittersPerFixture;
    QHash<quint32, double> m_lastTimes;
    QHash<quint32, PhaseState> m_states;
    QSet<QString> m_seenDiagnostics;
    QStringList m_diagnostics;
    bool m_lastTruncated = false;
    int m_lastEmitterCount = 0;
};

} // namespace preview3d

#endif // FIXTURELIGHTSOLVER_H
