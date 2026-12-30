/*
  Q Light Controller Plus
  vroverlay.cpp
*/

#include <QFontMetrics>
#include <QPainter>
#include <QtMath>
#include <algorithm>
#include <cmath>

#include "vroverlay.h"
#include "quest3_controllermesh.h"

namespace preview3d
{
namespace vr
{

namespace
{

float toLinear(int channel)
{
    const float v = channel / 255.0f;
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

/**
 * Lines, dots and areas made of triangles. Widths are angles (radians): a line
 * looks equally thin near the hand and at the far end of the stage. All edges
 * are soft, so nothing flickers in the headset.
 */
class Ink
{
public:
    Ink(std::vector<Preview3DUiVertex> &out, const QVector3D &eye, double time)
        : m_out(out), m_eye(eye), m_time(time) { }

    struct Tint
    {
        float r, g, b, a;
        Tint(const QColor &c, double alpha = 1.0)
            : r(toLinear(c.red())), g(toLinear(c.green())), b(toLinear(c.blue()))
            , a(float(c.alphaF() * alpha)) { }
    };

    void line(const QVector3D &a, const QVector3D &b, double width, const QColor &color,
              double alphaA = 1.0, double alphaB = 1.0)
    {
        const QVector3D way = b - a;
        const float length = way.length();
        if (length < 1e-4f)
            return;
        // a line that passes close to the eye bends as seen from there
        const int parts = qBound(1, int(std::ceil(length / qMax(0.25f, distance(a) * 0.5f))), 12);
        QVector3D p = a;
        for (int i = 1; i <= parts; ++i)
        {
            const float t0 = float(i - 1) / parts, t1 = float(i) / parts;
            const QVector3D q = a + way * t1;
            piece(p, q, way / length, width,
                  Tint(color, alphaA + (alphaB - alphaA) * t0), Tint(color, alphaA + (alphaB - alphaA) * t1));
            p = q;
        }
    }

    void dashes(const QVector3D &a, const QVector3D &b, double width, const QColor &color, double speed = 0.12)
    {
        const QVector3D way = b - a;
        const double length = double(way.length());
        if (length < 1e-4)
            return;
        const QVector3D dir = way / float(length);
        const double step = qMax(0.10, length / 40.0), dash = step * 0.6;
        for (double s = std::fmod(m_time * speed, step) - step; s < length; s += step)
        {
            const double from = qMax(0.0, s), to = qMin(length, s + dash);
            if (to > from)
                line(a + dir * float(from), a + dir * float(to), width, color);
        }
    }

    /** ring or filled dot that faces the eye */
    void dot(const QVector3D &center, double radius, const QColor &color, double inner = 0.0)
    {
        const QVector3D n = (m_eye - center).normalized();
        const float size = distance(center);
        circle(center, n, float(radius) * size, float(inner) * size, 0.0012f * size, color);
    }

    void circle(const QVector3D &center, const QVector3D &normal, float radius, float inner, float soft,
                const QColor &color)
    {
        const QVector3D n = normal.normalized();
        const QVector3D u = QVector3D::crossProduct(n, qAbs(n.z()) < 0.9f ? QVector3D(0, 0, 1) : QVector3D(1, 0, 0)).normalized();
        const QVector3D v = QVector3D::crossProduct(n, u);
        const Tint full(color), none(color, 0.0);
        const int Segments = 28;
        QVector3D last = u;
        for (int i = 1; i <= Segments; ++i)
        {
            const float w = float(2.0 * M_PI * i / Segments);
            const QVector3D dir = u * std::cos(w) + v * std::sin(w);
            quad(center + last * inner, center + dir * inner, center + dir * radius, center + last * radius,
                 full, full, full, full);
            quad(center + last * radius, center + dir * radius, center + dir * (radius + soft),
                 center + last * (radius + soft), full, full, none, none);
            if (inner > soft)
                quad(center + last * (inner - soft), center + dir * (inner - soft), center + dir * inner,
                     center + last * inner, none, none, full, full);
            last = dir;
        }
    }

    void area(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &d, const QColor &color)
    {
        const Tint t(color);
        quad(a, b, c, d, t, t, t, t);
    }

    void box(const QVector3D &center, const QVector3D &half, const QQuaternion &rot, double width,
             const QColor &edge, const QColor &side, bool dashed)
    {
        QVector3D c[8];
        for (int i = 0; i < 8; ++i)
            c[i] = center + rot.rotatedVector(QVector3D(i & 1 ? half.x() : -half.x(), i & 2 ? half.y() : -half.y(),
                                                        i & 4 ? half.z() : -half.z()));
        static const int sides[6][4] = { {0,1,3,2}, {4,5,7,6}, {0,1,5,4}, {2,3,7,6}, {0,2,6,4}, {1,3,7,5} };
        static const int edges[12][2] = { {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7} };
        if (side.alpha() > 0)
            for (const auto &s : sides)
                area(c[s[0]], c[s[1]], c[s[2]], c[s[3]], side);
        for (const auto &e : edges)
        {
            if (dashed)
                dashes(c[e[0]], c[e[1]], width, edge);
            else
                line(c[e[0]], c[e[1]], width, edge);
        }
    }

    float distance(const QVector3D &p) const { return qMax(0.05f, (p - m_eye).length()); }
    double time() const { return m_time; }

private:
    void piece(const QVector3D &a, const QVector3D &b, const QVector3D &dir, double width, const Tint &ca, const Tint &cb)
    {
        const QVector3D sa = side(a, dir, width), sb = side(b, dir, width);
        Tint na = ca, nb = cb;
        na.a = nb.a = 0.0f;
        quad(a - sa * 0.5f, b - sb * 0.5f, b + sb * 0.5f, a + sa * 0.5f, ca, cb, cb, ca);
        quad(a - sa * 1.3f, b - sb * 1.3f, b - sb * 0.5f, a - sa * 0.5f, na, nb, cb, ca);
        quad(a + sa * 0.5f, b + sb * 0.5f, b + sb * 1.3f, a + sa * 1.3f, ca, cb, nb, na);
    }

    QVector3D side(const QVector3D &p, const QVector3D &dir, double width) const
    {
        QVector3D s = QVector3D::crossProduct(dir, m_eye - p);
        if (s.lengthSquared() < 1e-10f)
            s = QVector3D::crossProduct(dir, QVector3D(0.3f, 0.1f, 1.0f));
        return s.normalized() * float(width) * distance(p);
    }

    void vertex(const QVector3D &p, const Tint &c)
    {
        m_out.push_back({ { p.x(), p.y(), p.z() }, { 0.0f, 0.0f, 1.0f }, { c.r, c.g, c.b, c.a },
                          float(Preview3DUiLayer::Flat), 0.0f });
    }

    void quad(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &d,
              const Tint &ca, const Tint &cb, const Tint &cc, const Tint &cd)
    {
        vertex(a, ca); vertex(b, cb); vertex(c, cc);
        vertex(a, ca); vertex(c, cc); vertex(d, cd);
    }

    std::vector<Preview3DUiVertex> &m_out;
    QVector3D m_eye;
    double m_time;
};

double pulse(double time, double speed)
{
    return 0.5 + 0.5 * qSin(time * speed);
}

/** The scan is a left controller, the right one is its mirror image. */
void addController(const VrOverlayController &c, bool left, std::vector<Preview3DUiVertex> &out)
{
    using namespace quest3mesh;
    const float side = left ? 1.0f : -1.0f;
    static thread_local std::vector<Preview3DUiVertex> points;
    points.resize(kVertexCount);
    for (int i = 0; i < kVertexCount; ++i)
    {
        const QVector3D model(kPositions[i * 3] * kPositionUnitMeters, kPositions[i * 3 + 1] * kPositionUnitMeters,
                              kPositions[i * 3 + 2] * kPositionUnitMeters);
        const QVector3D p = c.pos + c.rot.rotatedVector(QVector3D(model.x() * side, model.y(), model.z()));
        const QVector3D n = c.rot.rotatedVector(QVector3D(kNormals[i * 3] * side, kNormals[i * 3 + 1], kNormals[i * 3 + 2])).normalized();
        points[size_t(i)] = { { p.x(), p.y(), p.z() }, { n.x(), n.y(), n.z() },
                              { model.x(), model.y(), model.z(), 1.0f },
                              float(left ? Preview3DUiLayer::LeftController : Preview3DUiLayer::RightController), 0.35f };
    }
    out.reserve(out.size() + kIndexCount);
    for (int i = 0; i < kIndexCount; ++i)
        out.push_back(points[kIndices[i]]);
}

void addPointer(Ink &ink, const VrOverlayPointer &p)
{
    if (!p.visible)
        return;
    const QVector3D dir = p.direction.normalized();
    const QVector3D end = p.hasEnd ? p.end : p.origin + dir * 3.0f;
    const double press = qBound(0.0, p.pressed, 1.0);
    const bool on = p.hit && p.clickable;
    // Strong at the target, only a hint in the empty air, and nothing at the hand itself.
    const QColor color = on ? QColor(150, 226, 255) : QColor(150, 190, 215);
    const float length = QVector3D::dotProduct(end - p.origin, dir);
    if (length > 0.06f)
    {
        const QVector3D start = p.origin + dir * 0.03f;
        const QVector3D full = p.origin + dir * qMin(0.35f, length * 0.5f);
        const double strength = on ? 0.62 + 0.3 * press : (p.hit ? 0.34 : 0.26);
        ink.line(start, full, 0.0011, color, 0.0, strength);
        ink.line(full, end, 0.0011, color, strength, p.hit ? strength : 0.0);
    }
    if (p.hit)
    {
        // The dot closes with the finger: one sees how far the click is.
        const double radius = (on ? 0.0088 : 0.0052) * (1.0 - 0.42 * press);
        ink.dot(end, radius + 0.0016, QColor(6, 12, 18, 120));
        ink.dot(end, radius, on ? QColor(210, 244, 255, 245) : QColor(170, 190, 205, 170),
                on ? radius * (0.62 - 0.62 * press) : 0.0);
    }
}

void addHandHints(Ink &ink, const VrOverlayHand &hand)
{
    if (hand.palmMenu)
    {
        // three bars, as on every menu button, with a ring that fills up
        const QVector3D at = hand.palm;
        ink.dot(at, 0.036, QColor(10, 16, 24, 190));
        ink.dot(at, 0.036, QColor(120, 215, 255, int(90 + 165 * hand.pinch)), 0.033);
        const float s = ink.distance(at);
        const QVector3D right = (hand.joints[7] - hand.joints[22]).normalized();
        const QVector3D up = (hand.joints[12] - hand.joints[1]).normalized();
        for (int i = -1; i <= 1; ++i)
            ink.line(at + up * (i * 0.0105f * s) - right * (0.015f * s), at + up * (i * 0.0105f * s) + right * (0.015f * s),
                     0.0030, QColor(225, 245, 255, 235));
    }
    if (hand.airStick)
    {
        const QColor color(130, 220, 255, 215);
        ink.circle(hand.airCenter, QVector3D(0, 0, 1), 0.120f, 0.1175f, 0.0015f, QColor(130, 220, 255, 95));
        ink.circle(hand.airCenter, QVector3D(0, 0, 1), 0.020f, 0.0f, 0.0015f, QColor(130, 220, 255, 110));
        ink.line(hand.airCenter, hand.airHand, 0.0022, color, 0.4, 1.0);
        ink.dot(hand.airHand, 0.012, color);
    }
}

void addLinkPorts(Ink &ink, const VrInteractionPreview &preview)
{
    const VrLinkPortPreview *source = nullptr, *hovered = nullptr;
    for (const VrLinkPortPreview &port : preview.linkPorts)
    {
        if (port.source) source = &port;
        if (port.hovered) hovered = &port;
        const QColor color = port.source ? QColor(255, 196, 64)
                : (port.hovered ? (port.linked ? QColor(255, 120, 90) : QColor(140, 255, 190))
                                : (port.linked ? QColor(110, 125, 140, 185) : QColor(120, 220, 255, 235)));
        const double beat = port.hovered || port.source ? pulse(ink.time(), 6.0) : 0.0;
        const double radius = port.source || port.hovered ? 0.010 + 0.002 * beat : (port.linked ? 0.0045 : 0.0075);
        if (!port.linked && port.direction.lengthSquared() > 1e-6f)
            ink.line(port.pos, port.pos + port.direction.normalized() * 0.14f, port.hovered ? 0.0026 : 0.0017, color, 1.0, 0.1);
        ink.dot(port.pos, radius + 0.0018, QColor(12, 18, 26, 200));
        ink.dot(port.pos, radius, color);
        if (port.source || (port.hovered && !port.linked))
            ink.dot(port.pos, radius + 0.0065, QColor(255, 255, 255, 200), radius + 0.0045);
    }
    if (source != nullptr && hovered != nullptr && source != hovered)
        ink.dashes(source->pos, hovered->pos, 0.0024, QColor(255, 210, 110, 220));
}

void addFrame(Ink &ink, const QVector3D corners[4], const QColor &color, bool strong, bool dashed)
{
    if (strong)
    {
        QColor fill = color;
        fill.setAlpha(int(24 + 14 * pulse(ink.time(), 6.0)));
        ink.area(corners[0], corners[1], corners[2], corners[3], fill);
    }
    for (int i = 0; i < 4; ++i)
    {
        const double width = strong ? 0.0034 : 0.0021;
        if (dashed)
            ink.dashes(corners[i], corners[(i + 1) % 4], width, color);
        else
            ink.line(corners[i], corners[(i + 1) % 4], width, color);
    }
}

void addGhost(Ink &ink, const VrGhostPreview &ghost, double floorZ)
{
    const double beat = pulse(ink.time(), 5.0);
    QColor edge = ghost.color, side = ghost.color;
    edge.setAlpha(int(205 + 40 * beat));
    side.setAlpha(int(26 + 12 * beat));
    QVector3D half = ghost.size * 0.5f;
    if (ghost.isTruss)
        half = QVector3D(float(qMax(0.2, ghost.length * 0.5)), qMax(0.05f, half.y()), qMax(0.05f, half.z()));
    else if (ghost.isScreen)
        half = QVector3D(qMax(0.1f, half.x()), 0.01f, qMax(0.1f, half.z()));
    else
        half = QVector3D(qMax(0.06f, half.x()), qMax(0.06f, half.y()), qMax(0.06f, half.z()));
    ink.box(ghost.pos, half, ghost.rot, 0.0026, edge, side, true);
    if (!ghost.isTruss)
    {
        // where it looks
        const QVector3D forward = ghost.rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
        const QVector3D tip = ghost.pos + forward * (half.y() + 0.35f);
        ink.line(ghost.pos + forward * half.y(), tip, 0.0026, edge, 1.0, 0.7);
        ink.dot(tip, 0.008, edge);
    }
    // A plumb line tells how far away something in the air really is.
    const float height = ghost.pos.z() - half.z() - float(floorZ);
    if (height > 0.05f)
    {
        const QVector3D foot(ghost.pos.x(), ghost.pos.y(), float(floorZ) + 0.01f);
        ink.line(ghost.pos - QVector3D(0, 0, half.z()), foot, 0.0013, edge, 0.5, 0.5);
        ink.circle(foot, QVector3D(0, 0, 1), 0.11f, 0.095f, 0.01f, QColor(edge.red(), edge.green(), edge.blue(), 150));
    }
}

} // namespace

void buildVrOverlay(const VrOverlayFrame &frame, Preview3DUiLayer &out)
{
    out.solid.clear();
    out.glow.clear();
    out.panels.clear();
    for (int i = 0; i < 2; ++i)
    {
        out.hands[i] = Preview3DUiHand();
        out.controllers[i] = Preview3DUiController();
    }
    Ink ink(out.glow, frame.eye, frame.timeSeconds);

    for (const VrOverlayPanel &panel : frame.panels)
    {
        const double opacity = qBound(0.0, panel.opacity, 1.0);
        if (panel.image.isNull() || opacity <= 0.001)
            continue;
        Preview3DUiPanel p;
        p.id = panel.id;
        p.image = panel.image;
        p.center = panel.transform.center;
        p.right = panel.transform.rotation.rotatedVector(QVector3D(float(panel.transform.widthMeters * 0.5), 0, 0));
        p.up = panel.transform.rotation.rotatedVector(QVector3D(0, float(panel.transform.heightMeters * 0.5), 0));
        p.opacity = float(opacity);
        out.panels << p;
    }
    std::stable_sort(out.panels.begin(), out.panels.end(), [&](const Preview3DUiPanel &a, const Preview3DUiPanel &b) {
        return (a.center - frame.eye).lengthSquared() > (b.center - frame.eye).lengthSquared();
    });

    if (frame.preview.tool == VrTool::Link)
        addLinkPorts(ink, frame.preview);
    if (frame.preview.tool == VrTool::Molleton)
        for (const VrOverlayMolleton &wall : frame.molletons)
        {
            const QVector3D right = wall.tangent.normalized() * float(wall.width * 0.5);
            const QVector3D up(0, 0, float(wall.height * 0.5));
            const QVector3D corners[4] = { wall.center - right + up, wall.center + right + up,
                                           wall.center + right - up, wall.center - right - up };
            const QColor color = wall.enabled ? (wall.hovered ? QColor(255, 224, 120) : QColor(255, 178, 64, 215))
                                              : (wall.hovered ? QColor(170, 250, 255) : QColor(112, 200, 255, 175));
            addFrame(ink, corners, color, wall.hovered, !wall.enabled);
        }
    if (frame.preview.tool == VrTool::Screen || frame.preview.selected.type == VrObjectType::Screen ||
        frame.preview.hover.type == VrObjectType::Screen)
        for (const VrOverlayScreen &screen : frame.screens)
        {
            if (!screen.selected && !screen.hovered && frame.preview.tool != VrTool::Screen)
                continue;
            const QColor color = screen.selected ? QColor(255, 196, 64, 245)
                    : (screen.hovered ? QColor(160, 250, 255, 245)
                                      : (screen.enabled ? QColor(120, 220, 255, 205) : QColor(120, 134, 150, 175)));
            addFrame(ink, screen.corners, color, screen.selected || screen.hovered, !screen.enabled);
        }
    if (frame.hasSelectionBounds && frame.preview.selected.isValid())
    {
        const double beat = pulse(frame.timeSeconds, 4.5);
        const QVector3D half = frame.selectionHalfExtents + QVector3D(0.015f, 0.015f, 0.015f);
        ink.box(frame.selectionCenter, half, frame.selectionOrientation, 0.0075,
                QColor(255, 180, 50, int(34 + 26 * beat)), QColor(255, 196, 64, int(8 + 8 * beat)), false);
        ink.box(frame.selectionCenter, half, frame.selectionOrientation, 0.0021,
                QColor(255, 200, 80, 240), QColor(0, 0, 0, 0), false);
    }
    if (frame.preview.ghost.active)
        addGhost(ink, frame.preview.ghost, frame.floorZ);

    for (int i = 0; i < 2; ++i)
    {
        const VrOverlayHand &hand = frame.hands[i];
        const VrOverlayController &controller = frame.controllers[i];
        if (hand.valid)
        {
            Preview3DUiHand &h = out.hands[i];
            h.visible = true;
            h.left = i == 0;
            for (int j = 0; j < 26; ++j)
                h.joints[j] = QVector4D(hand.joints[j], qBound(0.003f, hand.radius[j], 0.045f));
            h.pinch = qBound(0.0f, hand.pinch, 1.0f);
            h.grab = qBound(0.0f, hand.grab, 1.0f);
            h.opacity = float(1.0 - 0.9 * qBound(0.0, frame.passthrough * 1.6, 1.0));
            addHandHints(ink, hand);
        }
        else if (controller.valid)
        {
            Preview3DUiController &c = out.controllers[i];
            c.visible = true;
            c.trigger = controller.trigger;
            c.squeeze = controller.squeeze;
            c.primary = controller.primary;
            c.secondary = controller.secondary;
            c.menu = controller.menu;
            addController(controller, i == 0, out.solid);
        }
        addPointer(ink, frame.pointers[i]);
    }
}

QImage renderVrNotice(const QString &text, bool error)
{
    if (text.isEmpty())
        return QImage();
    QFont font;
    font.setPixelSize(26);
    font.setWeight(QFont::DemiBold);
    const QFontMetrics metrics(font);
    const QRect needed = metrics.boundingRect(QRect(0, 0, 760, 400), Qt::AlignCenter | Qt::TextWordWrap, text);
    const QSize size(needed.width() + 72, needed.height() + 36);
    QImage image(size, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(QPointF(0, 0), QSizeF(size)).adjusted(1.5, 1.5, -1.5, -1.5);
    p.setPen(QPen(error ? QColor(255, 128, 112, 235) : QColor(120, 200, 255, 150), 2.0));
    p.setBrush(error ? QColor(74, 20, 22, 238) : QColor(16, 22, 32, 232));
    p.drawRoundedRect(box, 16, 16);
    p.setFont(font);
    p.setPen(QColor(244, 247, 251));
    p.drawText(box.adjusted(30, 10, -30, -10), Qt::AlignCenter | Qt::TextWordWrap, text);
    return image;
}

} // namespace vr
} // namespace preview3d
