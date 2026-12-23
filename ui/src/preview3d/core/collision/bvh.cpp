/*
  Q Light Controller Plus
  bvh.cpp
*/

#include <QtMath>
#include <algorithm>

#include "bvh.h"

namespace preview3d
{

void Aabb::expand(const QVector3D &p)
{
    if (!qIsFinite(p.x()) || !qIsFinite(p.y()) || !qIsFinite(p.z()))
        return;
    min.setX(qMin(min.x(), p.x()));
    min.setY(qMin(min.y(), p.y()));
    min.setZ(qMin(min.z(), p.z()));
    max.setX(qMax(max.x(), p.x()));
    max.setY(qMax(max.y(), p.y()));
    max.setZ(qMax(max.z(), p.z()));
}

void Aabb::expand(const Aabb &other)
{
    if (!other.valid())
        return;
    expand(other.min);
    expand(other.max);
}

float Aabb::surfaceArea() const
{
    if (!valid())
        return 0.0f;
    const QVector3D e = max - min;
    return 2.0f * (e.x() * e.y() + e.y() * e.z() + e.z() * e.x());
}

QVector3D Bvh::safeInv(const QVector3D &v)
{
    auto inv = [](float c) {
        if (qAbs(c) < 1e-20f)
            return c < 0.0f ? -1e30f : 1e30f;
        return 1.0f / c;
    };
    return QVector3D(inv(v.x()), inv(v.y()), inv(v.z()));
}

bool Bvh::rayAabb(const QVector3D &origin, const QVector3D &invDir,
                  const Aabb &bounds, double maxDistance)
{
    double tmin = 0.0;
    double tmax = maxDistance;
    const double ox = origin.x(), oy = origin.y(), oz = origin.z();
    const double ix = invDir.x(), iy = invDir.y(), iz = invDir.z();
    const double bmin[3] = { bounds.min.x(), bounds.min.y(), bounds.min.z() };
    const double bmax[3] = { bounds.max.x(), bounds.max.y(), bounds.max.z() };
    const double o[3] = { ox, oy, oz };
    const double inv[3] = { ix, iy, iz };
    for (int axis = 0; axis < 3; ++axis)
    {
        double t1 = (bmin[axis] - o[axis]) * inv[axis];
        double t2 = (bmax[axis] - o[axis]) * inv[axis];
        if (t1 > t2)
            std::swap(t1, t2);
        tmin = qMax(tmin, t1);
        tmax = qMin(tmax, t2);
        if (tmin > tmax)
            return false;
    }
    return tmax >= 0.0;
}

Bvh::Bvh()
{
}

void Bvh::clear()
{
    m_bounds.clear();
    m_order.clear();
    m_nodes.clear();
}

Aabb Bvh::boundsOf(const QList<Aabb> &bounds, const QList<int> &order,
                   int start, int count)
{
    Aabb result;
    for (int i = 0; i < count; ++i)
        result.expand(bounds.at(order.at(start + i)));
    return result;
}

void Bvh::build(const QList<Aabb> &bounds)
{
    clear();
    m_bounds = bounds;
    const int total = m_bounds.size();
    if (total == 0)
        return;
    m_order.reserve(total);
    for (int i = 0; i < total; ++i)
        m_order << i;
    m_nodes.reserve(qMin(total * 2, 64));
    buildNode(m_bounds, 0, total);
}

int Bvh::buildNode(const QList<Aabb> &bounds, int start, int count)
{
    const int nodeIndex = m_nodes.size();
    m_nodes.append(Node());
    m_nodes[nodeIndex].bounds = boundsOf(bounds, m_order, start, count);
    if (count <= 4)
    {
        m_nodes[nodeIndex].leaf = true;
        m_nodes[nodeIndex].start = start;
        m_nodes[nodeIndex].count = count;
        return nodeIndex;
    }

    Aabb centroidBounds;
    for (int i = 0; i < count; ++i)
        centroidBounds.expand(bounds.at(m_order.at(start + i)).center());
    const QVector3D extent = centroidBounds.max - centroidBounds.min;
    int axis = 0;
    if (extent.y() > extent.x())
        axis = 1;
    if (extent.z() > (axis == 0 ? extent.x() : extent.y()))
        axis = 2;

    if (extent.x() <= 1e-9f && extent.y() <= 1e-9f && extent.z() <= 1e-9f)
    {
        m_nodes[nodeIndex].leaf = true;
        m_nodes[nodeIndex].start = start;
        m_nodes[nodeIndex].count = count;
        return nodeIndex;
    }

    const int mid = start + count / 2;
    auto begin = m_order.begin() + start;
    auto middle = m_order.begin() + mid;
    auto end = m_order.begin() + start + count;
    std::nth_element(begin, middle, end, [&bounds, axis](int a, int b) {
        const QVector3D ca = bounds.at(a).center();
        const QVector3D cb = bounds.at(b).center();
        return (axis == 0 ? ca.x() : axis == 1 ? ca.y() : ca.z()) <
               (axis == 0 ? cb.x() : axis == 1 ? cb.y() : cb.z());
    });

    m_nodes[nodeIndex].leaf = false;
    m_nodes[nodeIndex].start = 0;
    m_nodes[nodeIndex].count = 0;
    const int left = buildNode(bounds, start, mid - start);
    const int right = buildNode(bounds, mid, start + count - mid);
    m_nodes[nodeIndex].left = left;
    m_nodes[nodeIndex].right = right;
    return nodeIndex;
}

} // namespace preview3d
