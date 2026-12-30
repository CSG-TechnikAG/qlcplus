/*
  Q Light Controller Plus
  vrsmooth.h

  Small time-based smoothing helpers shared by the VR panels, overlay and
  locomotion code. Kept header-only so the host and UI tests use the exact same
  critically-damped behaviour.
*/

#ifndef VRSMOOTH_H
#define VRSMOOTH_H

#include <QtGlobal>
#include <QtMath>

namespace preview3d
{
namespace vr
{

/** Frame-rate independent exponential approach. */
inline double vrDamp(double current, double target, double rate, double dtSeconds)
{
    if (!qIsFinite(current) || !qIsFinite(target))
        return target;
    const double dt = qBound(0.0, dtSeconds, 0.1);
    if (rate <= 0.0 || dt <= 0.0)
        return current;
    const double alpha = 1.0 - qExp(-rate * dt);
    return current + (target - current) * alpha;
}

inline double vrEaseOutCubic(double t)
{
    t = qBound(0.0, qIsFinite(t) ? t : 0.0, 1.0);
    const double u = 1.0 - t;
    return 1.0 - u * u * u;
}

inline double vrEaseInOutCubic(double t)
{
    t = qBound(0.0, qIsFinite(t) ? t : 0.0, 1.0);
    return t < 0.5 ? 4.0 * t * t * t : 1.0 - qPow(-2.0 * t + 2.0, 3.0) * 0.5;
}

/** Critically damped spring with an explicit target (SmoothDamp step). */
struct VrSmoothValue
{
    double value = 0.0;
    double target = 0.0;
    double velocity = 0.0;

    void snap(double v)
    {
        value = target = v;
        velocity = 0.0;
    }

    void setTarget(double t)
    {
        target = t;
    }

    bool settled() const
    {
        return qAbs(value - target) < 1e-4 && qAbs(velocity) < 1e-3;
    }

    /** Advances the spring. Returns true while a visual update is still needed. */
    bool update(double dtSeconds, double smoothTime = 0.12)
    {
        if (settled())
        {
            value = target;
            velocity = 0.0;
            return false;
        }
        const double dt = qBound(0.0, dtSeconds, 0.1);
        if (dt <= 0.0)
            return true;
        const double omega = 2.0 / qMax(0.001, smoothTime);
        const double x = omega * dt;
        const double expFactor = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x);
        const double change = value - target;
        const double temp = (velocity + omega * change) * dt;
        velocity = (velocity - omega * temp) * expFactor;
        value = target + (change + temp) * expFactor;
        if (qAbs(value - target) < 1e-4 && qAbs(velocity) < 1e-3)
        {
            value = target;
            velocity = 0.0;
        }
        return true;
    }
};

} // namespace vr
} // namespace preview3d

#endif // VRSMOOTH_H
