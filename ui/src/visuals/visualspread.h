/*
  Q Light Controller Plus
  visualspread.h

  How one picture spreads over several screens (concept 6.3, Visual Options
  Catalog 12): what every screen shows of the world, from where and when.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALSPREAD_H
#define VISUALSPREAD_H

#include <QList>
#include <QRectF>
#include <QString>

/** What one screen shows of the whole canvas. */
struct RenderView
{
    enum Layer
    {
        Full = 0,
        Ambient,        //!< soft light without details: ceilings, walls, screens that make room for another one
        Outlines,       //!< mapped objects and small surfaces: behave like a lamp
        Particles       //!< the side screens carry the air of the world, not the world itself
    };
    QRectF part = QRectF(0, 0, 1, 1);   //!< of the canvas that reaches over all screens
    bool flip = false;                  //!< mirrored
    double yaw = 0.0;                   //!< another camera, radians
    double side = 0.0;                  //!< while two songs overlap: -1 keeps the old world longer, +1 has the new one earlier
    double level = 1.0;                 //!< brightness, before the limiter
    int layer = Full;
    double djShift = 0.0;               //!< middle of the screen, in widths of the screen from the DJ's place in the picture
    double djScale = 1.0;
    double delayMs = 0.0;               //!< the accent arrives later

    /** Two screens with the same key show the same picture. */
    QString key() const;
};

/** A screen as the spreading sees it. */
struct SpreadScreen
{
    int id = 0;
    int role = 0;                       //!< ScreenSurface::Role
    bool placed = false;
    double x = 0, y = 0, z = 0;         //!< metres, middle
    double width = 3, height = 2;
};

/** \a distribution MusicMode::Distribution, \a blending: two songs overlap. */
RenderView spreadView(int distribution, const QList<SpreadScreen> &screens, int index, double beat, double beatSec, bool blending, double djX);

#endif // VISUALSPREAD_H
