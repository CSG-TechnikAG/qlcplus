/*
  Q Light Controller Plus
  visualrenderer.h

  Draws the Music Mode visuals with OpenGL 3.3. Every picture is measured
  before anybody sees it, and the limiter has the last word: what goes to a
  screen is never brighter, and never jumps more, than it allows.

  All functions need a current context. The same context may be used with
  several windows.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALRENDERER_H
#define VISUALRENDERER_H

#include <QHash>
#include <QImage>
#include <QPolygonF>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QString>

#include "mmvisualsafety.h"
#include "visualstage.h"

class QOpenGLFunctions_3_3_Core;
class QOpenGLShaderProgram;

class VisualRenderer
{
public:
    VisualRenderer();
    ~VisualRenderer();

    bool initialize(QString *error = NULL);
    void shutdown();
    bool isInitialized() const { return m_gl != NULL; }

    /** Draw the picture \a key. It remembers its last picture: a key always has to
     *  be used for the same screens. */
    bool render(const QString &key, const QSize &size, const StageFrame &frame, double ms,
                const MusicMode::VisualSettings &settings);
    /** What the limiter did with the last picture. */
    MusicMode::LimiterResult limits(const QString &key) const;

    /** Put a picture on the current window. \a area in pixels, from the top left
     *  of a window of the size \a window. \a corners: keystone, 0..1 of the area.
     *  \a faces: only these parts light up. */
    void present(const QString &key, const QSize &window, const QRect &area, const QPolygonF &corners,
                 const QList<QPolygonF> &faces, double maxOutput);
    void clearWindow(const QSize &window);
    /** Draw into this framebuffer instead of a window (tests). 0 = the window. */
    void setTarget(unsigned int framebuffer) { m_target = framebuffer; }

    /** A small copy for previews. */
    QImage grab(const QString &key, const QSize &size);
    /** Forget the pictures that are not in \a used. */
    void keepOnly(const QSet<QString> &used);

private:
    struct Canvas
    {
        QSize size;
        unsigned int fresh = 0, freshFbo = 0;       //!< the new picture, with mip levels
        unsigned int shown[2] = { 0, 0 }, shownFbo[2] = { 0, 0 };
        int current = 0;
        MusicMode::VisualLimiter limiter;
        MusicMode::LimiterResult result;
    };
    bool createCanvas(Canvas &canvas, const QSize &size);
    void destroyCanvas(Canvas &canvas);
    MusicMode::LightGrid measure(const Canvas &canvas);
    unsigned int mask(const QList<QPolygonF> &faces);
    void quad();
    static QOpenGLShaderProgram *program(const char *vertex, const char *fragment, QString *error);

    QOpenGLFunctions_3_3_Core *m_gl;
    QOpenGLShaderProgram *m_scene, *m_reduce, *m_limit, *m_present;
    unsigned int m_vao, m_gridTexture, m_gridFbo, m_smallTexture, m_smallFbo;
    QSize m_smallSize;
    QHash<QString, Canvas *> m_canvases;
    QHash<QByteArray, unsigned int> m_masks;
    int m_frame;
    unsigned int m_target = 0;
};

#endif // VISUALRENDERER_H
