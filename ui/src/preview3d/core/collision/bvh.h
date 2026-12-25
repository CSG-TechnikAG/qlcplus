/*
  Q Light Controller Plus
  bvh.h

  Small CPU Bounding Volume Hierarchy used by meshes and the collision world.
*/

#ifndef BVH_H
#define BVH_H

#include <QList>
#include <QVector3D>
#include <QtGlobal>
#include <limits>

namespace preview3d
{

struct Aabb
{
    QVector3D min = QVector3D(std::numeric_limits<float>::max(),
                              std::numeric_limits<float>::max(),
                              std::numeric_limits<float>::max());
    QVector3D max = QVector3D(-std::numeric_limits<float>::max(),
                              -std::numeric_limits<float>::max(),
                              -std::numeric_limits<float>::max());

    bool valid() const { return min.x() <= max.x() && min.y() <= max.y() && min.z() <= max.z(); }
    void expand(const QVector3D &p);
    void expand(const Aabb &other);
    QVector3D center() const { return (min + max) * 0.5f; }
    float surfaceArea() const;
};

class Bvh
{
public:
    struct Node
    {
        Aabb bounds;
        int left = -1;
        int right = -1;
        int start = 0;
        int count = 0;
        bool leaf = true;
    };

    Bvh();

    void build(const QList<Aabb> &bounds);
    void clear();
    bool isEmpty() const { return m_nodes.isEmpty(); }
    int primitiveCount() const { return m_bounds.size(); }
    const QList<Node> &nodes() const { return m_nodes; }

    /**
     * Traverse the tree. leafFn(index, maxDistance) may update maxDistance and
     * returns true to stop early (any-hit). The ray direction need not be
     * normalized; maxDistance is expressed in units of direction length.
     */
    template <typename LeafFn>
    bool intersect(const QVector3D &origin, const QVector3D &direction,
                   double maxDistance, LeafFn &&leafFn) const
    {
        if (m_nodes.isEmpty())
            return false;
        const QVector3D invDir = safeInv(direction);
        int stack[64];
        int sp = 0;
        stack[sp++] = 0;
        while (sp > 0)
        {
            const Node &node = m_nodes.at(stack[--sp]);
            if (!rayAabb(origin, invDir, node.bounds, maxDistance))
                continue;
            if (node.leaf)
            {
                for (int i = 0; i < node.count; ++i)
                {
                    const int index = m_order.at(node.start + i);
                    if (leafFn(index, maxDistance))
                        return true;
                }
            }
            else
            {
                if (node.left >= 0 && sp < 64)
                    stack[sp++] = node.left;
                if (node.right >= 0 && sp < 64)
                    stack[sp++] = node.right;
            }
        }
        return false;
    }

    static bool rayAabb(const QVector3D &origin, const QVector3D &invDir,
                        const Aabb &bounds, double maxDistance);
    static QVector3D safeInv(const QVector3D &v);

private:
    int buildNode(const QList<Aabb> &bounds, int start, int count);
    static Aabb boundsOf(const QList<Aabb> &bounds, const QList<int> &order,
                         int start, int count);

    QList<Aabb> m_bounds;
    QList<int> m_order;
    QList<Node> m_nodes;
};

} // namespace preview3d

#endif // BVH_H
