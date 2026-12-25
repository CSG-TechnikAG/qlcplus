/*
  Q Light Controller Plus
  visualrenderer.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualrenderer.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVersionFunctionsFactory>
#include <QPainter>
#include <QTransform>
#include <QVector2D>
#include <QVector4D>

#include <cmath>

using namespace MusicMode;

static const int kGridWidth = 32, kGridHeight = 18;

/** One triangle over everything, no vertex data. */
static const char *kFullVertex = R"(#version 330 core
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

/** A quad with any four corners. */
static const char *kQuadVertex = R"(#version 330 core
uniform mat3 uPlace;
out vec2 vUv;
void main() {
    vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vUv = vec2(p.x, 1.0 - p.y);
    vec3 at = uPlace * vec3(p, 1.0);
    gl_Position = vec4(at.xy, 0.0, at.z);
}
)";

/** The calm worlds: idle card, dark space for the show, emergency picture. */
static const char *kSceneFragment = R"(#version 330 core
in vec2 vUv;
out vec4 fragColor;
uniform vec4 uWeights;      // black, idle, show, punt
uniform float uAspect, uScene, uWall, uHit, uShock, uPulse, uDensity, uTension, uUnder, uWarm, uSeed, uSeedBefore, uSeedMix;
uniform vec3 uP1, uP3, uAcc, uFloor, uMain;

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * noise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p + 7.3;
        a *= 0.5;
    }
    return v;
}
/** Soft veils that drift into each other. */
float veil(vec2 p, float t) {
    vec2 q = vec2(fbm(p + vec2(0.0, 0.07 * t)), fbm(p + vec2(5.2, 1.3 - 0.05 * t)));
    return fbm(p + 1.8 * q + vec2(0.04 * t, 0.0));
}
/** Dust in the light: small, slow, every grain breathes on its own. */
float dust(vec2 p, float t, float scale, float share) {
    vec2 g = p * scale + vec2(0.05 * t, 0.03 * t);
    vec2 cell = floor(g), f = fract(g) - 0.5;
    float h = hash(cell + 17.0 * scale);
    if (h > share) return 0.0;
    vec2 at = 0.6 * (vec2(hash(cell + 3.1), hash(cell + 9.7)) - 0.5);
    float r = length(f - at);
    return (1.0 - smoothstep(0.0, 0.09, r)) * (0.55 + 0.45 * sin(0.7 * t + 40.0 * h));
}
/** The dark space of the running show. */
vec3 space(vec2 p, float r, float seed, float vignette) {
    float t = uScene + 0.08 * uWall;    // slows down with the music, but never stands still
    float v = veil((1.6 + 0.5 * uTension) * p + seed, 0.8 * t);
    float body = pow(v, mix(4.0, 2.0, uDensity));
    vec3 c = uFloor * 0.04 + mix(uP1, uMain, smoothstep(0.3, 0.75, v)) * body * (0.35 + 0.9 * uDensity) * vignette;
    c += uMain * 0.6 * uPulse * body * exp(-5.0 * r * r);
    float grains = dust(p + seed, 1.5 * t, 13.0, 0.10 + 0.25 * uDensity) + 0.6 * dust(p + seed + 3.0, 2.2 * t, 23.0, 0.08 + 0.2 * uDensity);
    c += mix(uMain, uAcc, 0.4) * grains * (0.5 + uDensity);
    // a hit opens the middle and sends a wave out
    return c + mix(uMain, uAcc, 0.35) * uHit * (0.25 + 1.1 * exp(-3.5 * r * r)) * (0.5 + 0.8 * v);
}
void main() {
    vec2 p = vec2((vUv.x - 0.5) * uAspect, vUv.y - 0.5);
    float seed = 19.0 * uSeed;
    float r = length(p);
    float vignette = 1.0 - smoothstep(0.15, 1.15, r);
    vec3 idle = vec3(0.0), show = vec3(0.0), punt = vec3(0.0);
    if (uWeights.y > 0.0) {
        float v = veil(1.3 * p + seed, 0.35 * uWall);
        idle = uFloor * 0.05 + mix(uFloor, uP1, v) * pow(v, 3.0) * 0.32 * vignette;
        idle += uP1 * 0.5 * dust(p, 0.5 * uWall, 14.0, 0.10);
    }
    if (uWeights.z > 0.0) {
        show = space(p, r, seed, vignette);
        if (uSeedMix < 1.0) show = mix(space(p, r, 19.0 * uSeedBefore, vignette), show, uSeedMix);
        if (uShock >= 0.0) {
            float d = (r - 1.2 * uShock) / 0.10;
            show += uAcc * 0.7 * exp(-d * d) * (1.0 - uShock);
        }
        show *= 1.0 - 0.45 * uUnder;
        show = mix(show, vec3(dot(show, vec3(0.2126, 0.7152, 0.0722))), 0.35 * uUnder);
        show = mix(show, show * vec3(1.25, 0.95, 0.62), 0.6 * uWarm);
    }
    if (uWeights.w > 0.0) {
        float n = fbm(1.5 * p + 0.03 * uWall);
        punt = mix(uFloor * 0.02, uP1 * 0.10, (1.0 - vUv.y) * (0.8 + 0.4 * n));
    }
    fragColor = vec4(max(vec3(0.0), uWeights.y * idle + uWeights.z * show + uWeights.w * punt), 1.0);
}
)";

/** The average of a part of the picture. */
static const char *kReduceFragment = R"(#version 330 core
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uNew;
uniform float uLevel;
void main() { fragColor = textureLod(uNew, vUv, uLevel); }
)";

static const char *kLimitFragment = R"(#version 330 core
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uNew, uOld;
uniform float uGain, uBlend, uFinal;
void main() {
    vec3 fresh = min(texture(uNew, vUv).rgb, vec3(1.0)) * uGain;
    fragColor = vec4(uFinal * mix(texture(uOld, vUv).rgb, fresh, uBlend), 1.0);
}
)";

static const char *kPresentFragment = R"(#version 330 core
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uPicture, uMask;
uniform float uOutput, uFrame;
uniform int uHasMask;
float grain(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}
void main() {
    vec3 c = clamp(texture(uPicture, vUv).rgb * uOutput, 0.0, 1.0);
    if (uHasMask == 1) c *= texture(uMask, vec2(vUv.x, 1.0 - vUv.y)).r;
    c = mix(12.92 * c, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
    // dark gradients would show steps with 256 levels; black stays black
    vec2 at = gl_FragCoord.xy + 5.588238 * uFrame;
    vec3 n = vec3(grain(at), grain(at + 17.0), grain(at + 43.0)) - 0.5;
    c += n / 255.0 * smoothstep(0.0, 2.0 / 255.0, c);
    fragColor = vec4(c, 1.0);
}
)";

VisualRenderer::VisualRenderer()
    : m_gl(NULL), m_scene(NULL), m_reduce(NULL), m_limit(NULL), m_present(NULL), m_vao(0), m_gridTexture(0), m_gridFbo(0), m_smallTexture(0), m_smallFbo(0), m_frame(0)
{
}

VisualRenderer::~VisualRenderer()
{
    // shutdown() needs the context, so the owner has to call it
}

QOpenGLShaderProgram *VisualRenderer::program(const char *vertex, const char *fragment, QString *error)
{
    QOpenGLShaderProgram *p = new QOpenGLShaderProgram();
    if (p->addShaderFromSourceCode(QOpenGLShader::Vertex, vertex) && p->addShaderFromSourceCode(QOpenGLShader::Fragment, fragment)
            && p->link())
        return p;
    if (error != NULL)
        *error = p->log();
    delete p;
    return NULL;
}

bool VisualRenderer::initialize(QString *error)
{
    if (m_gl != NULL)
        return true;
    QOpenGLContext *context = QOpenGLContext::currentContext();
    QOpenGLFunctions_3_3_Core *gl = context == NULL ? NULL
            : QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(context);
    if (gl == NULL || gl->initializeOpenGLFunctions() == false)
    {
        if (error != NULL)
            *error = QStringLiteral("OpenGL 3.3 core functions are not available");
        return false;
    }
    m_scene = program(kFullVertex, kSceneFragment, error);
    m_reduce = m_scene == NULL ? NULL : program(kFullVertex, kReduceFragment, error);
    m_limit = m_reduce == NULL ? NULL : program(kFullVertex, kLimitFragment, error);
    m_present = m_limit == NULL ? NULL : program(kQuadVertex, kPresentFragment, error);
    if (m_present == NULL)
    {
        delete m_scene;
        delete m_reduce;
        delete m_limit;
        m_scene = m_reduce = m_limit = NULL;
        return false;
    }
    m_gl = gl;
    m_gl->glGenVertexArrays(1, &m_vao);
    m_gl->glDisable(GL_DEPTH_TEST);
    m_gl->glDisable(GL_BLEND);
    m_gl->glGenTextures(1, &m_gridTexture);
    m_gl->glBindTexture(GL_TEXTURE_2D, m_gridTexture);
    m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, kGridWidth, kGridHeight, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    m_gl->glGenFramebuffers(1, &m_gridFbo);
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, m_gridFbo);
    m_gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_gridTexture, 0);
    return true;
}

void VisualRenderer::shutdown()
{
    if (m_gl == NULL)
        return;
    keepOnly(QSet<QString>());
    for (unsigned int texture : m_masks)
        m_gl->glDeleteTextures(1, &texture);
    m_masks.clear();
    if (m_smallTexture != 0)
    {
        m_gl->glDeleteFramebuffers(1, &m_smallFbo);
        m_gl->glDeleteTextures(1, &m_smallTexture);
        m_smallTexture = m_smallFbo = 0;
        m_smallSize = QSize();
    }
    m_gl->glDeleteFramebuffers(1, &m_gridFbo);
    m_gl->glDeleteTextures(1, &m_gridTexture);
    m_gl->glDeleteVertexArrays(1, &m_vao);
    delete m_scene;
    delete m_reduce;
    delete m_limit;
    delete m_present;
    m_scene = m_reduce = m_limit = m_present = NULL;
    m_gl = NULL;
}

bool VisualRenderer::createCanvas(Canvas &c, const QSize &size)
{
    auto target = [this, &size](unsigned int &texture, unsigned int &fbo, bool levels)
    {
        m_gl->glGenTextures(1, &texture);
        m_gl->glBindTexture(GL_TEXTURE_2D, texture);
        m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, size.width(), size.height(), 0, GL_RGBA, GL_HALF_FLOAT, NULL);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (levels)
            m_gl->glGenerateMipmap(GL_TEXTURE_2D);
        m_gl->glGenFramebuffers(1, &fbo);
        m_gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        m_gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        const bool ok = m_gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        m_gl->glClearColor(0, 0, 0, 1);
        m_gl->glClear(GL_COLOR_BUFFER_BIT);
        return ok;
    };
    c.size = size;
    c.current = 0;
    return target(c.fresh, c.freshFbo, true) && target(c.shown[0], c.shownFbo[0], false)
            && target(c.shown[1], c.shownFbo[1], false);
}

void VisualRenderer::destroyCanvas(Canvas &c)
{
    const unsigned int fbos[3] = { c.freshFbo, c.shownFbo[0], c.shownFbo[1] };
    const unsigned int textures[3] = { c.fresh, c.shown[0], c.shown[1] };
    m_gl->glDeleteFramebuffers(3, fbos);
    m_gl->glDeleteTextures(3, textures);
    c.fresh = c.freshFbo = c.shown[0] = c.shown[1] = c.shownFbo[0] = c.shownFbo[1] = 0;
}

void VisualRenderer::keepOnly(const QSet<QString> &used)
{
    if (m_gl == NULL)
        return;
    for (QHash<QString, Canvas *>::iterator it = m_canvases.begin(); it != m_canvases.end();)
    {
        if (used.contains(it.key()))
        {
            ++it;
            continue;
        }
        destroyCanvas(*it.value());
        delete it.value();
        it = m_canvases.erase(it);
    }
}

void VisualRenderer::quad()
{
    m_gl->glBindVertexArray(m_vao);
    m_gl->glDrawArrays(GL_TRIANGLES, 0, 3);
}

/** The new picture as a few cells. Waits for the GPU: nothing may be shown before
 *  its brightness is known. The grid is the same for every size of the picture. */
LightGrid VisualRenderer::measure(const Canvas &c)
{
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D, c.fresh);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    m_gl->glGenerateMipmap(GL_TEXTURE_2D);
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, m_gridFbo);
    m_gl->glViewport(0, 0, kGridWidth, kGridHeight);
    m_reduce->bind();
    m_reduce->setUniformValue("uNew", 0);
    m_reduce->setUniformValue("uLevel", float(qMax(0.0, std::log2(qMax(double(c.size.width()) / kGridWidth,
                                                                       double(c.size.height()) / kGridHeight)))));
    quad();
    m_reduce->release();
    QVector<float> pixels(kGridWidth * kGridHeight * 4, -1.0f);
    m_gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    m_gl->glReadPixels(0, 0, kGridWidth, kGridHeight, GL_RGBA, GL_FLOAT, pixels.data());
    LightGrid grid;
    for (int i = 0; i < kGridWidth * kGridHeight; i++)
    {
        const float r = pixels.at(4 * i), g = pixels.at(4 * i + 1), b = pixels.at(4 * i + 2);
        if (std::isfinite(r + g + b) == false || r < 0.0f)
            return LightGrid();     // lost context or a broken shader: show nothing
        grid.luma << qMin(1.0f, 0.2126f * r + 0.7152f * g + 0.0722f * b);
        grid.red << qMax(0.0f, qMin(1.0f, r) - g - b);
    }
    return grid;
}

bool VisualRenderer::render(const QString &key, const QSize &size, const StageFrame &f, double ms,
                            const VisualSettings &settings)
{
    if (m_gl == NULL || size.isEmpty())
        return false;
    Canvas *c = m_canvases.value(key);
    if (c == NULL)
    {
        c = new Canvas();
        if (createCanvas(*c, size) == false)
        {
            destroyCanvas(*c);
            delete c;
            return false;
        }
        m_canvases.insert(key, c);
    }
    else if (c->size != size)
    {
        // another quality: carry the old picture over, so that nobody sees the change
        Canvas next;
        if (createCanvas(next, size) == false)
        {
            destroyCanvas(next);
            return false;
        }
        m_gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, c->shownFbo[c->current]);
        m_gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, next.shownFbo[0]);
        m_gl->glBlitFramebuffer(0, 0, c->size.width(), c->size.height(), 0, 0, size.width(), size.height(),
                                GL_COLOR_BUFFER_BIT, GL_LINEAR);
        destroyCanvas(*c);
        next.result = c->result;
        next.limiter = c->limiter;
        *c = next;
    }

    m_gl->glDisable(GL_BLEND);
    m_gl->glDisable(GL_DEPTH_TEST);
    m_gl->glViewport(0, 0, size.width(), size.height());
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, c->freshFbo);
    m_scene->bind();
    m_scene->setUniformValue("uWeights", QVector4D(float(f.weights[0]), float(f.weights[1]), float(f.weights[2]), float(f.weights[3])));
    m_scene->setUniformValue("uAspect", float(size.width()) / float(size.height()));
    m_scene->setUniformValue("uScene", float(std::fmod(f.sceneSec, 7200.0)));
    m_scene->setUniformValue("uWall", float(std::fmod(f.wallSec, 7200.0)));
    m_scene->setUniformValue("uHit", float(f.hit));
    m_scene->setUniformValue("uShock", float(f.shock));
    m_scene->setUniformValue("uPulse", float(f.beatPulse));
    m_scene->setUniformValue("uDensity", float(f.density));
    m_scene->setUniformValue("uTension", float(f.tension));
    m_scene->setUniformValue("uUnder", float(f.underwater));
    m_scene->setUniformValue("uWarm", float(f.warm));
    m_scene->setUniformValue("uSeed", float(f.seed));
    m_scene->setUniformValue("uSeedBefore", float(f.seedBefore));
    m_scene->setUniformValue("uSeedMix", float(f.seedMix));
    m_scene->setUniformValue("uP1", f.p1);
    m_scene->setUniformValue("uP3", f.p3);
    m_scene->setUniformValue("uAcc", f.acc);
    m_scene->setUniformValue("uFloor", f.floor);
    m_scene->setUniformValue("uMain", f.main);
    quad();
    m_scene->release();

    c->result = c->limiter.update(measure(*c), ms, f.aplCap, f.aplPeak, f.flashAllowed, f.peak, settings);

    const int next = 1 - c->current;
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, c->shownFbo[next]);
    m_gl->glViewport(0, 0, size.width(), size.height());
    m_gl->glActiveTexture(GL_TEXTURE1);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->shown[c->current]);
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->fresh);
    m_limit->bind();
    m_limit->setUniformValue("uNew", 0);
    m_limit->setUniformValue("uOld", 1);
    m_limit->setUniformValue("uGain", float(c->result.gain * f.level));
    m_limit->setUniformValue("uBlend", float(c->result.blend));
    m_limit->setUniformValue("uFinal", float(c->result.finalGain));
    quad();
    m_limit->release();
    c->current = next;
    m_frame++;
    return true;
}

LimiterResult VisualRenderer::limits(const QString &key) const
{
    const Canvas *c = m_canvases.value(key);
    return c != NULL ? c->result : LimiterResult();
}

unsigned int VisualRenderer::mask(const QList<QPolygonF> &faces)
{
    QByteArray key;
    for (const QPolygonF &face : faces)
    {
        for (const QPointF &p : face)
            key += QByteArray::number(p.x(), 'g', 6) + ',' + QByteArray::number(p.y(), 'g', 6) + ' ';
        key += ';';
    }
    if (m_masks.contains(key))
        return m_masks.value(key);
    if (m_masks.size() > 32)
    {
        // somebody drags a corner around
        for (unsigned int texture : m_masks)
            m_gl->glDeleteTextures(1, &texture);
        m_masks.clear();
    }
    QImage image(1024, 1024, QImage::Format_Grayscale8);
    image.fill(Qt::black);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.scale(image.width(), image.height());
    for (const QPolygonF &face : faces)
        painter.drawPolygon(face);
    painter.end();
    unsigned int texture = 0;
    m_gl->glGenTextures(1, &texture);
    m_gl->glBindTexture(GL_TEXTURE_2D, texture);
    m_gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, image.width(), image.height(), 0, GL_RED, GL_UNSIGNED_BYTE, image.constBits());
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    m_masks.insert(key, texture);
    return texture;
}

void VisualRenderer::clearWindow(const QSize &window)
{
    if (m_gl == NULL)
        return;
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, m_target != 0 ? m_target : QOpenGLContext::currentContext()->defaultFramebufferObject());
    m_gl->glViewport(0, 0, window.width(), window.height());
    m_gl->glClearColor(0, 0, 0, 1);
    m_gl->glClear(GL_COLOR_BUFFER_BIT);
}

void VisualRenderer::present(const QString &key, const QSize &window, const QRect &area, const QPolygonF &corners,
                             const QList<QPolygonF> &faces, double maxOutput)
{
    const Canvas *c = m_canvases.value(key);
    if (m_gl == NULL || c == NULL || window.isEmpty())
        return;
    // corners of the picture -> pixels of the window -> -1..1
    QPolygonF to;
    for (int i = 0; i < 4; i++)
    {
        const QPointF p = corners.size() == 4 ? corners.at(i) : QPointF(i == 1 || i == 2 ? 1 : 0, i >= 2 ? 1 : 0);
        to << QPointF(2.0 * (area.x() + p.x() * area.width()) / window.width() - 1.0,
                      1.0 - 2.0 * (area.y() + p.y() * area.height()) / window.height());
    }
    QTransform t;
    if (QTransform::squareToQuad(to, t) == false)
        return;
    QMatrix3x3 place;
    const double m[9] = { t.m11(), t.m21(), t.m31(), t.m12(), t.m22(), t.m32(), t.m13(), t.m23(), t.m33() };
    for (int i = 0; i < 9; i++)
        place(i / 3, i % 3) = float(m[i]);

    const unsigned int maskTexture = faces.isEmpty() ? 0 : mask(faces);
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, m_target != 0 ? m_target : QOpenGLContext::currentContext()->defaultFramebufferObject());
    m_gl->glViewport(0, 0, window.width(), window.height());
    m_gl->glDisable(GL_DEPTH_TEST);
    m_gl->glDisable(GL_CULL_FACE);
    m_gl->glActiveTexture(GL_TEXTURE1);
    m_gl->glBindTexture(GL_TEXTURE_2D, maskTexture);
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->shown[c->current]);
    m_present->bind();
    m_present->setUniformValue("uPlace", place);
    m_present->setUniformValue("uPicture", 0);
    m_present->setUniformValue("uMask", 1);
    m_present->setUniformValue("uHasMask", maskTexture != 0 ? 1 : 0);
    m_present->setUniformValue("uOutput", float(clamp01(maxOutput)));
    m_present->setUniformValue("uFrame", float(m_frame % 64));
    m_gl->glBindVertexArray(m_vao);
    m_gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    m_present->release();
}

QImage VisualRenderer::grab(const QString &key, const QSize &size)
{
    const Canvas *c = m_canvases.value(key);
    if (m_gl == NULL || c == NULL || size.isEmpty())
        return QImage();
    if (m_smallSize != size)
    {
        if (m_smallTexture != 0)
        {
            m_gl->glDeleteFramebuffers(1, &m_smallFbo);
            m_gl->glDeleteTextures(1, &m_smallTexture);
        }
        m_gl->glGenTextures(1, &m_smallTexture);
        m_gl->glBindTexture(GL_TEXTURE_2D, m_smallTexture);
        m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        m_gl->glGenFramebuffers(1, &m_smallFbo);
        m_gl->glBindFramebuffer(GL_FRAMEBUFFER, m_smallFbo);
        m_gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_smallTexture, 0);
        m_smallSize = size;
    }
    QMatrix3x3 place;       // 0..1 -> -1..1, first row at the bottom
    place.setToIdentity();
    place(0, 0) = 2.0f;
    place(0, 2) = -1.0f;
    place(1, 1) = 2.0f;
    place(1, 2) = -1.0f;
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, m_smallFbo);
    m_gl->glViewport(0, 0, size.width(), size.height());
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->shown[c->current]);
    m_present->bind();
    m_present->setUniformValue("uPlace", place);
    m_present->setUniformValue("uPicture", 0);
    m_present->setUniformValue("uHasMask", 0);
    m_present->setUniformValue("uOutput", 1.0f);
    m_present->setUniformValue("uFrame", 0.0f);
    m_gl->glBindVertexArray(m_vao);
    m_gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    m_present->release();
    QImage image(size, QImage::Format_RGBA8888);
    m_gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    m_gl->glReadPixels(0, 0, size.width(), size.height(), GL_RGBA, GL_UNSIGNED_BYTE, image.bits());
    return image;
}
