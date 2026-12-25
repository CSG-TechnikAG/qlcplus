/*
  Q Light Controller Plus
  preview3draster.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QtMath>
#include <algorithm>

#include "preview3draster.h"

SoftwareRaster::SoftwareRaster()
    : m_ss(1)
    , m_w(0)
    , m_h(0)
    , m_depthWrite(true)
    , m_additive(false)
{
}

void SoftwareRaster::begin(int width, int height, int supersample)
{
    m_ss = qMax(1, supersample);
    m_w = qMax(1, width) * m_ss;
    m_h = qMax(1, height) * m_ss;

    if (m_img.width() != m_w || m_img.height() != m_h)
    {
        /* Non-premultiplied storage keeps the software blend below exact and
         * avoids the washed-out alpha seen when writing qRgb() into a
         * premultiplied image. */
        m_img = QImage(m_w, m_h, QImage::Format_ARGB32);
        m_depth.resize(m_w * m_h);
    }
    if (m_img.isNull())
    {
        // Allocation failed (huge viewport): render nothing rather than crash.
        m_w = 0;
        m_h = 0;
        return;
    }
    /* The gradient always covers the full image, so no separate clear is
     * needed here. */
    m_depth.fill(0.0f);   // 0 = infinitely far (invW)
    m_triangles = 0;
    m_lines = 0;
    m_sprites = 0;
}

void SoftwareRaster::fillGradient(const QColor &top, const QColor &bottom)
{
    if (m_w <= 0 || m_h <= 0)
        return;

    /* Vertical-only gradient: one solid scanline at a time is much cheaper
     * than running QPainter/QLinearGradient over every supersampled pixel. */
    const double invH = (m_h > 1) ? 1.0 / double(m_h - 1) : 0.0;
    for (int y = 0; y < m_h; ++y)
    {
        const double t = y * invH;
        const QRgb c = qRgba(qRound(top.red() + (bottom.red() - top.red()) * t),
                             qRound(top.green() + (bottom.green() - top.green()) * t),
                             qRound(top.blue() + (bottom.blue() - top.blue()) * t),
                             qRound(top.alpha() + (bottom.alpha() - top.alpha()) * t));
        QRgb *row = reinterpret_cast<QRgb *>(m_img.scanLine(y));
        std::fill(row, row + m_w, c);
    }
}

void SoftwareRaster::triangle(const QPointF &p0, const QPointF &p1, const QPointF &p2,
                              double iw0, double iw1, double iw2, const QColor &color)
{
    if (m_w <= 0 || m_h <= 0 || color.alpha() <= 0)
        return;

    ++m_triangles;
    const double x0 = p0.x() * m_ss, y0 = p0.y() * m_ss;
    const double x1 = p1.x() * m_ss, y1 = p1.y() * m_ss;
    const double x2 = p2.x() * m_ss, y2 = p2.y() * m_ss;

    const double area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (qAbs(area) < 1e-9)
        return;
    const double invArea = 1.0 / area;

    int minX = int(qFloor(qMin(x0, qMin(x1, x2))));
    int maxX = int(qCeil(qMax(x0, qMax(x1, x2))));
    int minY = int(qFloor(qMin(y0, qMin(y1, y2))));
    int maxY = int(qCeil(qMax(y0, qMax(y1, y2))));
    minX = qMax(0, minX);
    maxX = qMin(m_w - 1, maxX);
    minY = qMax(0, minY);
    maxY = qMin(m_h - 1, maxY);
    if (minX > maxX || minY > maxY)
        return;

    // Incremental barycentric coordinates (edge-function gradients).
    const double A0 = y1 - y2, B0 = x2 - x1, C0 = x1 * y2 - x2 * y1;
    const double A1 = y2 - y0, B1 = x0 - x2, C1 = x2 * y0 - x0 * y2;
    const double dw0dx = A0 * invArea;
    const double dw1dx = A1 * invArea;
    const double startX = minX + 0.5;

    const int alpha = color.alpha();
    const int invAlpha = 255 - alpha;
    const QRgb rgb = color.rgb();
    const int red = color.red();
    const int green = color.green();
    const int blue = color.blue();
    const int addRed = red * alpha / 255;
    const int addGreen = green * alpha / 255;
    const int addBlue = blue * alpha / 255;
    const bool additive = m_additive;
    const bool writeDepth = m_depthWrite;
    float *depth = m_depth.data();

    for (int y = minY; y <= maxY; ++y)
    {
        const double py = y + 0.5;
        double w0 = (A0 * startX + B0 * py + C0) * invArea;
        double w1 = (A1 * startX + B1 * py + C1) * invArea;
        QRgb *row = reinterpret_cast<QRgb *>(m_img.scanLine(y));
        float *depthRow = depth + y * m_w;
        for (int x = minX; x <= maxX; ++x)
        {
            if (w0 >= 0.0 && w1 >= 0.0 && (w0 + w1) <= 1.0)
            {
                const float iw = float(w0 * iw0 + w1 * iw1 + (1.0 - w0 - w1) * iw2);
                if (iw >= depthRow[x])
                {
                    if (writeDepth)
                        depthRow[x] = iw;

                    const QRgb old = row[x];
                    if (additive)
                    {
                        row[x] = qRgb(qMin(255, qRed(old) + addRed),
                                      qMin(255, qGreen(old) + addGreen),
                                      qMin(255, qBlue(old) + addBlue));
                    }
                    else if (alpha == 255)
                    {
                        row[x] = rgb;
                    }
                    else
                    {
                        row[x] = qRgb((qRed(old) * invAlpha + red * alpha) / 255,
                                      (qGreen(old) * invAlpha + green * alpha) / 255,
                                      (qBlue(old) * invAlpha + blue * alpha) / 255);
                    }
                }
            }
            w0 += dw0dx;
            w1 += dw1dx;
        }
    }
}

void SoftwareRaster::picture(const QPointF (&p)[3], const double (&iw)[3], const QPointF (&uv)[3], const QImage &image)
{
    if (m_w <= 0 || m_h <= 0 || image.isNull())
        return;
    ++m_triangles;
    double x[3], y[3];
    for (int i = 0; i < 3; i++)
    {
        x[i] = p[i].x() * m_ss;
        y[i] = p[i].y() * m_ss;
    }
    const double area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
    if (qAbs(area) < 1e-9)
        return;
    const int minX = qMax(0, int(qFloor(qMin(x[0], qMin(x[1], x[2])))));
    const int maxX = qMin(m_w - 1, int(qCeil(qMax(x[0], qMax(x[1], x[2])))));
    const int minY = qMax(0, int(qFloor(qMin(y[0], qMin(y[1], y[2])))));
    const int maxY = qMin(m_h - 1, int(qCeil(qMax(y[0], qMax(y[1], y[2])))));
    for (int py = minY; py <= maxY; ++py)
    {
        QRgb *row = reinterpret_cast<QRgb *>(m_img.scanLine(py));
        float *depthRow = m_depth.data() + py * m_w;
        for (int px = minX; px <= maxX; ++px)
        {
            const double cx = px + 0.5, cy = py + 0.5;
            const double w0 = ((x[1] - cx) * (y[2] - cy) - (y[1] - cy) * (x[2] - cx)) / area;
            const double w1 = ((x[2] - cx) * (y[0] - cy) - (y[2] - cy) * (x[0] - cx)) / area;
            const double w2 = 1.0 - w0 - w1;
            if (w0 < 0.0 || w1 < 0.0 || w2 < 0.0)
                continue;
            const double depth = w0 * iw[0] + w1 * iw[1] + w2 * iw[2];
            if (float(depth) < depthRow[px])
                continue;
            if (m_depthWrite)
                depthRow[px] = float(depth);
            // the picture stays straight in perspective
            const double u = (w0 * iw[0] * uv[0].x() + w1 * iw[1] * uv[1].x() + w2 * iw[2] * uv[2].x()) / depth;
            const double v = (w0 * iw[0] * uv[0].y() + w1 * iw[1] * uv[1].y() + w2 * iw[2] * uv[2].y()) / depth;
            const int column = qBound(0, int(u * image.width()), image.width() - 1), line = qBound(0, int(v * image.height()), image.height() - 1);
            row[px] = reinterpret_cast<const QRgb *>(image.constScanLine(line))[column] | 0xff000000u;
        }
    }
}

void SoftwareRaster::line(const QPointF &p0, const QPointF &p1, double iw0, double iw1,
                          const QColor &color, double width)
{
    ++m_lines;
    QPointF d = p1 - p0;
    const double len = qSqrt(d.x() * d.x() + d.y() * d.y());
    const double h = qMax(0.5, width) * 0.5;

    if (len < 1e-6)
    {
        triangle(QPointF(p0.x() - h, p0.y() - h), QPointF(p0.x() + h, p0.y() - h),
                 QPointF(p0.x() + h, p0.y() + h), iw0, iw0, iw0, color);
        triangle(QPointF(p0.x() - h, p0.y() - h), QPointF(p0.x() + h, p0.y() + h),
                 QPointF(p0.x() - h, p0.y() + h), iw0, iw0, iw0, color);
        return;
    }

    const QPointF n(-d.y() / len, d.x() / len);
    const QPointF a = p0 + n * h;
    const QPointF b = p0 - n * h;
    const QPointF c = p1 - n * h;
    const QPointF e = p1 + n * h;

    triangle(a, b, c, iw0, iw0, iw1, color);
    triangle(a, c, e, iw0, iw1, iw1, color);
}

void SoftwareRaster::dashedLine(const QPointF &p0, const QPointF &p1, double iw0, double iw1,
                                const QColor &color, double width, double dash, double gap)
{
    QPointF d = p1 - p0;
    const double len = qSqrt(d.x() * d.x() + d.y() * d.y());
    if (len < 1e-6)
        return;

    const QPointF dir(d.x() / len, d.y() / len);
    double t = 0.0;
    while (t < len)
    {
        const double t0 = t;
        const double t1 = qMin(t + dash, len);
        const QPointF a = p0 + dir * t0;
        const QPointF b = p0 + dir * t1;
        const double f0 = t0 / len;
        const double f1 = t1 / len;
        line(a, b, iw0 + (iw1 - iw0) * f0, iw0 + (iw1 - iw0) * f1, color, width);
        t = t1 + gap;
    }
}

void SoftwareRaster::sprite(const QPointF &center, double iw, double radius, const QColor &color)
{
    if (m_w <= 0 || m_h <= 0 || radius < 0.5 || color.alpha() <= 0)
        return;

    ++m_sprites;
    const double cx = center.x() * m_ss;
    const double cy = center.y() * m_ss;
    const double r = radius * m_ss;
    const int minX = qMax(0, int(cx - r));
    const int maxX = qMin(m_w - 1, int(cx + r));
    const int minY = qMax(0, int(cy - r));
    const int maxY = qMin(m_h - 1, int(cy + r));
    if (minX > maxX || minY > maxY)
        return;

    const double r2 = r * r;
    const int cr = color.red();
    const int cg = color.green();
    const int cb = color.blue();
    const int baseA = color.alpha();
    float *depth = m_depth.data();

    for (int y = minY; y <= maxY; ++y)
    {
        const double dy = y + 0.5 - cy;
        const double dy2 = dy * dy;
        QRgb *row = reinterpret_cast<QRgb *>(m_img.scanLine(y));
        const float *depthRow = depth + y * m_w;
        for (int x = minX; x <= maxX; ++x)
        {
            const double dx = x + 0.5 - cx;
            const double d2 = dx * dx + dy2;
            if (d2 > r2 || iw < depthRow[x])
                continue;
            const double f = 1.0 - qSqrt(d2) / r;
            const int a = int(baseA * f * f);
            if (a <= 0)
                continue;
            const QRgb old = row[x];
            const int ia = 255 - a;
            row[x] = qRgb((qRed(old) * ia + cr * a) / 255,
                          (qGreen(old) * ia + cg * a) / 255,
                          (qBlue(old) * ia + cb * a) / 255);
        }
    }
}

QImage SoftwareRaster::finish()
{
    if (m_ss == 1)
        return m_img;
    return m_img.scaled(m_w / m_ss, m_h / m_ss,
                        Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
