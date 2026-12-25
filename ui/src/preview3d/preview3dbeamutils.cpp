/*
  Q Light Controller Plus
  preview3dbeamutils.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#include <QtMath>
#include <QDir>
#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QPainter>
#include <QSvgRenderer>

#include "preview3dbeamutils.h"
#include "qlcfile.h"
#include "qlcconfig.h"

namespace Preview3DBeamUtils
{

static QHash<QString, QImage> s_goboCache;

QImage goboImage(const QString &path)
{
    if (path.isEmpty())
        return QImage();

    QString resolved = path;
    if (QFileInfo(resolved).isRelative())
        resolved = QLCFile::systemDirectory(GOBODIR).filePath(resolved);

    const QFileInfo info(resolved);
    if (info.exists() == false || info.isFile() == false)
        return QImage();

    const QString key = info.absoluteFilePath() + QString("|%1").arg(info.lastModified().toMSecsSinceEpoch());
    auto it = s_goboCache.constFind(key);
    if (it != s_goboCache.constEnd())
        return it.value();

    const int size = 160;
    QImage image(size, size, QImage::Format_ARGB32);
    image.fill(Qt::black);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawEllipse(1, 1, size - 2, size - 2);

    if (resolved.endsWith(".svg", Qt::CaseInsensitive))
    {
        QSvgRenderer renderer(resolved);
        if (renderer.isValid())
            renderer.render(&painter, QRectF(1, 1, size - 2, size - 2));
    }
    else
    {
        const QIcon icon(resolved);
        const QPixmap pixmap = icon.pixmap(QSize(size - 2, size - 2));
        if (pixmap.isNull() == false)
            painter.drawPixmap(1, 1, pixmap);
    }
    painter.end();

    /* A very large cache is unnecessary; gobo wheels only carry a handful of
     * images per show. Keep it bounded to avoid pathological fixture files. */
    if (s_goboCache.size() > 256)
        s_goboCache.clear();
    s_goboCache.insert(key, image);
    return image;
}

double goboTransmission(const QImage &image, double x, double y,
                        double rotationRadians)
{
    if (image.isNull())
        return 1.0;

    const double c = qCos(rotationRadians);
    const double s = qSin(rotationRadians);
    const double rx = x * c - y * s;
    const double ry = x * s + y * c;

    const double tx = (rx * 0.5 + 0.5) * (image.width() - 1);
    const double ty = (ry * 0.5 + 0.5) * (image.height() - 1);
    const int x0 = qBound(0, int(qFloor(tx)), image.width() - 1);
    const int y0 = qBound(0, int(qFloor(ty)), image.height() - 1);
    const int x1 = qMin(x0 + 1, image.width() - 1);
    const int y1 = qMin(y0 + 1, image.height() - 1);
    const double fx = qBound(0.0, tx - x0, 1.0);
    const double fy = qBound(0.0, ty - y0, 1.0);
    const double v00 = qGray(image.pixel(x0, y0)) / 255.0;
    const double v10 = qGray(image.pixel(x1, y0)) / 255.0;
    const double v01 = qGray(image.pixel(x0, y1)) / 255.0;
    const double v11 = qGray(image.pixel(x1, y1)) / 255.0;
    const double top = v00 * (1.0 - fx) + v10 * fx;
    const double bottom = v01 * (1.0 - fx) + v11 * fx;
    return top * (1.0 - fy) + bottom * fy;
}

QColor sectorColor(const QList<QColor> &colors, const QColor &fallback,
                   int sector, int sectors, double wheelPhase)
{
    if (colors.isEmpty() || sectors <= 0)
        return fallback;

    double position = double(sector) / double(sectors) + wheelPhase;
    position -= qFloor(position);
    int index = int(position * colors.size());
    index = qBound(0, index, colors.size() - 1);
    return colors.at(index);
}

QList<QQuaternion> prismRotations(const QQuaternion &head, int faces,
                                  double phaseRadians, double spreadDegrees)
{
    QList<QQuaternion> rotations;
    if (faces <= 1 || spreadDegrees <= 0.0)
    {
        rotations << head;
        return rotations;
    }

    const QVector3D dir = head.rotatedVector(QVector3D(0.0, 1.0, 0.0)).normalized();
    QVector3D reference = qAbs(dir.z()) < 0.9 ? QVector3D(0.0, 0.0, 1.0)
                                              : QVector3D(1.0, 0.0, 0.0);
    QVector3D u = QVector3D::crossProduct(dir, reference).normalized();
    QVector3D v = QVector3D::crossProduct(dir, u).normalized();

    const double spread = qDegreesToRadians(spreadDegrees);
    const double cs = qCos(spread);
    const double sn = qSin(spread);
    for (int i = 0; i < faces; ++i)
    {
        const double a = phaseRadians + 2.0 * M_PI * i / faces;
        const QVector3D offset = u * (qCos(a) * sn) + v * (qSin(a) * sn);
        const QVector3D newDir = (dir * cs + offset).normalized();
        rotations << QQuaternion::rotationTo(dir, newDir) * head;
    }
    return rotations;
}

} // namespace Preview3DBeamUtils
