/*
  Q Light Controller Plus
  visualrenderer.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualrenderer.h"
#include "preview3d/openglfunctions.h"
#include "visualfinish.h"
#include "visualscenes.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QDebug>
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
uniform sampler2D uNew, uLocal;
uniform float uGain, uExposure;
uniform int uHasLocal;
void main() {
    vec3 c = min(texture(uNew, vUv).rgb * uExposure, vec3(1.0)) * uGain;
    if (uHasLocal == 1) c *= texture(uLocal, vUv).r;
    fragColor = vec4(c, 1.0);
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
    : m_gl(NULL), m_finish(NULL), m_reduce(NULL), m_limit(NULL), m_present(NULL), m_vao(0), m_gridTexture(0), m_gridFbo(0), m_smallTexture(0), m_smallFbo(0), m_frame(0)
{
}

VisualRenderer::~VisualRenderer()
{
    // shutdown() needs the context, so the owner has to call it
}

QOpenGLShaderProgram *VisualRenderer::program(const char *vertex, const QByteArray &fragment, QString *error)
{
    QOpenGLShaderProgram *p = new QOpenGLShaderProgram();
    if (p->addCacheableShaderFromSourceCode(QOpenGLShader::Vertex, vertex)
            && p->addCacheableShaderFromSourceCode(QOpenGLShader::Fragment, fragment)
            && p->link())
        return p;
    if (error != NULL)
        *error = p->log();
    delete p;
    return NULL;
}

bool VisualRenderer::initialize(QString *error, const std::atomic<bool> *cancel)
{
    if (m_gl != NULL)
        return true;
    QOpenGLContext *context = QOpenGLContext::currentContext();
    QOpenGLFunctions_3_3_Core *gl = openGLFunctions(context);
    if (gl == NULL || gl->initializeOpenGLFunctions() == false)
    {
        if (error != NULL)
            *error = QStringLiteral("OpenGL 3.3 core functions are not available");
        return false;
    }
    m_finish = program(kFullVertex, visualFinishSource(), error);
    auto stop = [cancel]() { return cancel != NULL && cancel->load(); };
    m_reduce = m_finish == NULL || stop() ? NULL : program(kFullVertex, kReduceFragment, error);
    m_limit = m_reduce == NULL || stop() ? NULL : program(kFullVertex, kLimitFragment, error);
    m_present = m_limit == NULL || stop() ? NULL : program(kQuadVertex, kPresentFragment, error);
    if (m_present == NULL)
    {
        delete m_finish;
        delete m_reduce;
        delete m_limit;
        m_finish = m_reduce = m_limit = NULL;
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
    auto plain = [this](unsigned int &texture, int internal, int width, int height, unsigned int format, unsigned int type, const void *data, int filter)
    {
        m_gl->glGenTextures(1, &texture);
        m_gl->glBindTexture(GL_TEXTURE_2D, texture);
        m_gl->glTexImage2D(GL_TEXTURE_2D, 0, internal, width, height, 0, format, type, data);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };
    // the numbers of the music: waveform, last seconds, notes, lamps
    plain(m_dataTexture, GL_RGBA32F, 128, 6, GL_RGBA, GL_FLOAT, NULL, GL_LINEAR);
    const unsigned char nothing[4] = { 0, 0, 0, 0 };
    plain(m_localTexture, GL_R32F, kGridWidth, kGridHeight, GL_RED, GL_FLOAT, NULL, GL_LINEAR);
    plain(m_wordsTexture, GL_R8, 1, 1, GL_RED, GL_UNSIGNED_BYTE, nothing, GL_LINEAR);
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
    qDeleteAll(m_scenes);
    m_scenes.clear();
    m_gl->glDeleteTextures(1, &m_dataTexture);
    m_gl->glDeleteTextures(1, &m_localTexture);
    m_gl->glDeleteTextures(1, &m_wordsTexture);
    if (m_underTexture != 0)
    {
        m_gl->glDeleteTextures(1, &m_underTexture);
        m_gl->glDeleteFramebuffers(1, &m_underFbo);
        m_underTexture = m_underFbo = 0;
    }
    if (m_pastTexture != 0)
    {
        m_gl->glDeleteTextures(1, &m_pastTexture);
        m_gl->glDeleteFramebuffers(1, &m_pastFbo);
        m_pastTexture = m_pastFbo = 0;
    }
    delete m_finish;
    delete m_reduce;
    delete m_limit;
    delete m_present;
    m_finish = m_reduce = m_limit = m_present = NULL;
    m_gl = NULL;
}

bool VisualRenderer::createCanvas(Canvas &c, const QSize &size)
{
    auto target = [this, &size](unsigned int &texture, unsigned int &fbo, bool levels, bool mirrored = false)
    {
        m_gl->glGenTextures(1, &texture);
        m_gl->glBindTexture(GL_TEXTURE_2D, texture);
        m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, size.width(), size.height(), 0, GL_RGBA, GL_HALF_FLOAT, NULL);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (mirrored)
        {
            // effects may look over the border
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        }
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
    return target(c.fresh[0], c.freshFbo[0], true) && target(c.fresh[1], c.freshFbo[1], true)
            && target(c.world[0], c.worldFbo[0], true, true) && target(c.world[1], c.worldFbo[1], true, true) && target(c.shown[0], c.shownFbo[0], false)
            && target(c.shown[1], c.shownFbo[1], false);
}

void VisualRenderer::destroyCanvas(Canvas &c)
{
    for (int i = 0; i < 2; i++)
    {
        const unsigned int fbos[3] = { c.freshFbo[i], c.shownFbo[i], c.worldFbo[i] };
        const unsigned int textures[3] = { c.fresh[i], c.shown[i], c.world[i] };
        m_gl->glDeleteFramebuffers(3, fbos);
        m_gl->glDeleteTextures(3, textures);
        c.fresh[i] = c.freshFbo[i] = c.shown[i] = c.shownFbo[i] = c.world[i] = c.worldFbo[i] = 0;
    }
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
    m_gl->glBindTexture(GL_TEXTURE_2D, c.fresh[c.newest]);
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

/** Compiling a world takes a moment: better before it is needed. */
bool VisualRenderer::prepare(int family)
{
    if (m_gl == NULL || m_scenes.contains(family))
        return false;
    QString error;
    QOpenGLShaderProgram *p = program(kFullVertex, visualSceneSource(family), &error);
    if (p == NULL)
        qWarning().noquote() << "[Visuals] scene" << sceneFamilyName(family) << error;
    m_scenes.insert(family, p);
    return true;
}

bool VisualRenderer::isUsable(int family)
{
    prepare(family);
    return m_scenes.value(family) != NULL;
}

/** The numbers the worlds are made from. */
void VisualRenderer::uploadMusic(const StageFrame &f)
{
    QVector<float> d(128 * 6 * 4, 0.0f);
    std::copy(f.wave.constBegin(), f.wave.constBegin() + qMin(int(f.wave.size()), 128 * 4), d.begin());
    std::copy(f.history.constBegin(), f.history.constBegin() + qMin(int(f.history.size()), 128 * 4), d.begin() + 128 * 4);
    m_notes = qMin(int(f.notes.size()) / 4, 64);
    for (int i = 0; i < m_notes; i++)
    {
        float *t = d.data() + 2 * 128 * 4 + 4 * i;
        t[0] = f.notes.at(4 * i) - float(f.beat);
        for (int k = 1; k < 4; k++)
            t[k] = f.notes.at(4 * i + k);
    }
    m_rays = qMin(int(f.rays.size()), 32);
    auto lin = [](double v) { return float(v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4)); };
    for (int i = 0; i < m_rays; i++)
    {
        const LightRay &r = f.rays.at(i);
        const float rows[3][4] = { { float(r.x), float(r.z), float(r.level), r.beam ? 1.0f : 0.0f },
                                   { float(r.dx), float(r.dy), float(r.dz), float(r.y) }, { lin(r.r), lin(r.g), lin(r.b), float(r.level) } };
        for (int k = 0; k < 3; k++)
            std::copy(rows[k], rows[k] + 4, d.begin() + (3 + k) * 128 * 4 + 4 * i);
    }
    m_gl->glBindTexture(GL_TEXTURE_2D, m_dataTexture);
    m_gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    m_gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 128, 6, GL_RGBA, GL_FLOAT, d.constData());
}

/** Part of the picture that regular lines, bars or rings fill (20.2). Those whose
 *  lines differ in width and distance count less. */
double VisualRenderer::stripes(const StageFrame &f, const RenderView &view)
{
    const SceneFrame &w = f.now;
    if (f.weights[OutShow] <= 0.0 || view.layer == RenderView::Ambient || view.layer == RenderView::Particles)
        return 0.0;
    static const QHash<int, QVector<double> > areas = {
        { SceneTunnel, { 0.32, 0.30, 0.22, 0.24 } }, { SceneGeometry, { 0.10, 0.45, 0.10 } }, { SceneLattice, { 0.28, 0.24, 0.40 } },
        { SceneKaleido, { 0.22, 0.10, 0.32 } }, { SceneSpectrum, { 0.36, 0.24, 0.42 } }, { SceneSpiral, { 0.30, 0.32, 0.45 } },
        { SceneLaserSim, { 0.30, 0.30, 0.0 } }, { SceneDataStream, { 0.24, 0.05, 0.50 } }, { SceneSynthwave, { 0.30, 0.28, 0.30 } },
        { SceneDanceFloor, { 0.24, 0.30, 0.45 } }, { SceneRidgeline, { 0.32, 0.32, 0.30 } }, { SceneCubeField, { 0.24, 0.12, 0.28 } },
        { ScenePadGrid, { 0.15, 0.20, 0.22 } }, { SceneWaveform, { 0.28, 0.28, 0.24 } }, { SceneCityFly, { 0.10, 0.30, 0.10 } },
        { SceneCanyon, { 0.0, 0.0, 0.26 } }, { SceneRain, { 0.15, 0.26, 0.26 } } };
    const QVector<double> list = areas.value(w.family);
    double area = list.isEmpty() ? 0.0 : list.at(qBound(0, w.variant, int(list.size()) - 1));
    // the same lines once more
    area *= 1.0 + 0.5 * qMax(f.effects[FxTile], qMax(f.effects[FxMirror], f.effects[FxKaleido]));
    return qMin(1.0, area);
}

/** The world behind the letters of ASCII. */
static int worldBehind(double seed)
{
    static const int worlds[] = { SceneCityFly, SceneMonolith, SceneTunnel, SceneCosmos, SceneSynthwave, SceneFire, SceneHorizon, SceneLiquid,
                                  SceneGeometry, SceneDiscoBall };
    return worlds[int(seed * 9973.0) % int(sizeof(worlds) / sizeof(int))];
}

void VisualRenderer::setLogo(const QImage &logo)
{
    if (m_gl == NULL)
        return;
    m_wordsAspect = 0.0;
    if (logo.isNull())
        return;
    // the shape counts, not its colours: transparency if there is some, otherwise brightness, dark on white too
    QImage image = logo.convertToFormat(QImage::Format_ARGB32);
    if (image.width() > 1024 || image.height() > 1024)
        image = image.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const int w = image.width(), h = image.height();
    bool clear = false;
    double border = 0.0;
    for (int x = 0; x < w; x++)
        for (int y : { 0, h - 1 })
        {
            clear = clear || qAlpha(image.pixel(x, y)) < 128;
            border += qGray(image.pixel(x, y)) / (2.0 * w * 255.0);
        }
    QByteArray shape(w * h, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            const QRgb c = image.pixel(x, y);
            shape[y * w + x] = char(clear ? qAlpha(c) : (border > 0.5 ? 255 - qGray(c) : qGray(c)));
        }
    m_gl->glBindTexture(GL_TEXTURE_2D, m_wordsTexture);
    m_gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, shape.constData());
    m_gl->glGenerateMipmap(GL_TEXTURE_2D);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    m_gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    m_wordsAspect = double(w) / h;
}

/** Draw one world into \a fbo. */
void VisualRenderer::drawWorld(const SceneFrame &w, const StageFrame &f, const QSize &size, unsigned int fbo, unsigned int texture,
                               const RenderView &view)
{
    static const QSize kUnder(384, 216);
    if (w.family == SceneAscii)
    {
        if (m_underTexture == 0)
        {
            m_gl->glGenTextures(1, &m_underTexture);
            m_gl->glGenFramebuffers(1, &m_underFbo);
            m_gl->glBindTexture(GL_TEXTURE_2D, m_underTexture);
            m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, kUnder.width(), kUnder.height(), 0, GL_RGBA, GL_HALF_FLOAT, NULL);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            m_gl->glBindFramebuffer(GL_FRAMEBUFFER, m_underFbo);
            m_gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_underTexture, 0);
        }
        SceneFrame behind = w;
        behind.family = worldBehind(w.seed);
        behind.variant = 0;
        behind.density = 0.8;
        m_gl->glActiveTexture(GL_TEXTURE0);
        drawWorld(behind, f, kUnder, m_underFbo, m_underTexture, view);
        m_gl->glActiveTexture(GL_TEXTURE2);
        m_gl->glBindTexture(GL_TEXTURE_2D, m_underTexture);
    }
    QOpenGLShaderProgram *p = isUsable(w.family) ? m_scenes.value(w.family) : (isUsable(SceneVoid) ? m_scenes.value(SceneVoid) : NULL);
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    m_gl->glViewport(0, 0, size.width(), size.height());
    if (p == NULL)
    {
        m_gl->glClearColor(0, 0, 0, 1);
        m_gl->glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    m_gl->glActiveTexture(GL_TEXTURE1);
    m_gl->glBindTexture(GL_TEXTURE_2D, m_wordsTexture);
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D, m_dataTexture);
    p->bind();
    auto four = [p](const char *name, double a, double b, double c, double d) { p->setUniformValue(name, float(a), float(b), float(c), float(d)); };
    const double aspect = double(size.width()) / size.height();
    // a subject beside the middle, or one that fills the frame (catalog 9)
    const double lower = w.composition == CompHorizon ? -0.07 : 0.0;     // the horizon at one third
    const double side = w.composition == CompThirds ? (w.flow > 0 ? 0.16 : -0.16) * aspect : 0.0, fill = w.composition == CompFullBleed ? 1.15 : 1.0;
    four("uView", view.part.x(), view.part.y(), view.part.width(), view.part.height());
    p->setUniformValue("uAspect", float(aspect * view.part.height() > 0.0 ? aspect * view.part.height() / view.part.width() : aspect));
    p->setUniformValue("uFlip", view.flip ? 1.0f : 0.0f);
    p->setUniformValue("uData", 0);
    p->setUniformValue("uWords", 1);
    p->setUniformValue("uUnder", 2);
    p->setUniformValue("uHaze", float(f.haze));
    const bool logo = w.family == SceneLogo && m_wordsAspect > 0.0;
    four("uWordArea", m_wordsAspect, logo ? 1.0 : 0.0, 0, 0);
    p->setUniformValue("uTime", float(std::fmod(f.sceneSec, 3600.0)));
    p->setUniformValue("uWall", float(std::fmod(f.wallSec, 3600.0)));
    p->setUniformValue("uBeat", float(std::fmod(f.beat, 4096.0)));
    p->setUniformValue("uBar", float(f.bar));
    p->setUniformValue("uPhrase", float(f.phrase));
    p->setUniformValue("uBeats", float(w.beats));
    p->setUniformValue("uSeed", float(w.seed));
    p->setUniformValue("uDensity", float(w.density));
    p->setUniformValue("uComplex", float(w.complexity));
    p->setUniformValue("uGlow", float(w.glow));
    p->setUniformValue("uTension", float(f.tension));
    p->setUniformValue("uFlow", float(w.flow));
    p->setUniformValue("uBuild", float(f.build));
    p->setUniformValue("uVariant", w.variant);
    p->setUniformValue("uBpb", f.beatsPerBar);
    p->setUniformValue("uNotes", m_notes);
    p->setUniformValue("uRays", m_rays);
    p->setUniformValue("uHasWave", f.wave.isEmpty() ? 0 : 1);
    four("uBands", f.sub, f.low, f.mid, f.high);
    four("uHits", f.kick, f.snare, f.hat, f.perc);
    four("uStems", f.stems[0], f.stems[1], f.stems[2], f.stems[3]);
    four("uHooks1", f.hit, f.shock, f.hooks[HookBurst], qMax(f.hooks[HookSparkle], f.shimmer));
    four("uHooks2", f.beatPulse, f.hooks[HookRipple], f.melody, f.scatter);
    four("uSong", f.energy, f.loud, f.vocal, f.waveAt);
    four("uMood", f.arousal, f.valence, f.aggressive, f.major);
    four("uCam", w.yaw + view.yaw, w.pitch, w.roll, w.height);
    four("uCam2", w.travel, w.zoom * fill, w.panX + side, w.panY + lower);
    four("uMove", f.pump, f.swell, f.rumble, f.evolve);
    four("uMove2", f.bounce, f.sway, f.snap, f.shimmer);
    four("uHook", f.hookPlace, f.hookLight, f.vocalGlow, f.djX);
    p->setUniformValue("uP1", w.p1);
    p->setUniformValue("uP2", w.p2);
    p->setUniformValue("uP3", w.p3);
    p->setUniformValue("uAcc", w.acc);
    p->setUniformValue("uFloor", w.floor);
    p->setUniformValue("uMain", w.main);
    quad();
    p->release();
    m_gl->glBindTexture(GL_TEXTURE_2D, texture);
    m_gl->glGenerateMipmap(GL_TEXTURE_2D);
}

/** Small copies of the last second, for SLIT_SCAN. */
void VisualRenderer::remember(const Canvas &c, double ms)
{
    static const int kLayers = 32, kWidth = 320, kHeight = 180;
    if (m_pastTexture == 0)
    {
        m_gl->glGenTextures(1, &m_pastTexture);
        m_gl->glBindTexture(GL_TEXTURE_2D_ARRAY, m_pastTexture);
        m_gl->glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA16F, kWidth, kHeight, kLayers, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
        m_gl->glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        m_gl->glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_gl->glGenFramebuffers(1, &m_pastFbo);
        m_pastMs = -1e9;
    }
    if (ms - m_pastMs < 45.0 && ms >= m_pastMs)
        return;
    // the first time all of them show the same
    const int count = ms - m_pastMs > 1000.0 ? kLayers : 1;
    m_pastMs = ms;
    m_gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, c.worldFbo[c.worldNow]);
    for (int i = 0; i < count; i++)
    {
        m_pastAt = (m_pastAt + 1) % kLayers;
        m_gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_pastFbo);
        m_gl->glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, m_pastTexture, 0, m_pastAt);
        m_gl->glBlitFramebuffer(0, 0, c.size.width(), c.size.height(), 0, 0, kWidth, kHeight, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
}

bool VisualRenderer::render(const QString &key, const QSize &size, const StageFrame &f, double ms, const VisualSettings &settings,
                            const RenderView &view, const QString &heir)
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
        if (const Canvas *before = m_canvases.value(heir))
        {
            c->limiter = before->limiter;
            c->exposure = before->exposure;
            c->exposedMs = before->exposedMs;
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
        next.exposure = c->exposure;
        next.exposedMs = c->exposedMs;
        *c = next;
    }

    m_gl->glDisable(GL_BLEND);
    m_gl->glDisable(GL_DEPTH_TEST);
    m_gl->glViewport(0, 0, size.width(), size.height());
    const bool show = f.weights[OutShow] > 0.0;
    if (show)
    {
        m_gl->glActiveTexture(GL_TEXTURE0);
        uploadMusic(f);
        SceneFrame now = f.now, before = f.before;
        if (view.layer == RenderView::Particles)
        {
            // the same colours and the same air, without the subject
            for (SceneFrame *w : { &now, &before })
            {
                w->family = SceneParticles;
                w->variant = 0;
                w->density *= 0.7;
            }
        }
        drawWorld(now, f, size, c->worldFbo[1], c->world[1], view);
        c->worldNow = 1;
        if (f.mix < 1.0 && f.fromBlack == false)
            drawWorld(before, f, size, c->worldFbo[0], c->world[0], view);
        if (f.effects[FxSlitScan] > 0.02)
            remember(*c, ms);
    }

    const int newest = 1 - c->newest;
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, c->freshFbo[newest]);
    m_gl->glViewport(0, 0, size.width(), size.height());
    m_gl->glActiveTexture(GL_TEXTURE4);
    m_gl->glBindTexture(GL_TEXTURE_2D, m_wordsTexture);
    m_gl->glActiveTexture(GL_TEXTURE3);
    m_gl->glBindTexture(GL_TEXTURE_2D_ARRAY, m_pastTexture);
    m_gl->glActiveTexture(GL_TEXTURE2);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->fresh[c->newest]);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    m_gl->glActiveTexture(GL_TEXTURE1);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->world[1]);
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->world[0]);
    QOpenGLShaderProgram *p = m_finish;
    p->bind();
    auto one = [p](const char *name, double v) { p->setUniformValue(name, float(v)); };
    p->setUniformValue("uA", 0);
    p->setUniformValue("uB", 1);
    p->setUniformValue("uTrail", 2);
    p->setUniformValue("uPast", 3);
    p->setUniformValue("uLogo", 4);
    p->setUniformValue("uLogoAspect", float(m_wordsAspect));
    p->setUniformValue("uBack", f.now.back);
    p->setUniformValue("uPastAt", m_pastAt);
    p->setUniformValue("uWeights", QVector4D(float(f.weights[0]), float(f.weights[1]), float(f.weights[2]), float(f.weights[3])));
    p->setUniformValue("uTransition", f.transition);
    p->setUniformValue("uFromBlack", f.fromBlack ? 1 : 0);
    p->setUniformValue("uComposition", f.now.family == SceneKaleido && f.now.composition == CompSymmetryN ? int(CompCenter) : f.now.composition);
    p->setUniformValue("uBpb", f.beatsPerBar);
    p->setUniformValue("uStrict", settings.safeMode ? 1 : 0);
    one("uMix", f.mix);
    one("uAspect", double(size.width()) / size.height());
    one("uTime", std::fmod(f.sceneSec, 3600.0));
    one("uWall", std::fmod(f.wallSec, 3600.0));
    one("uBeat", std::fmod(f.beat, 4096.0));
    one("uBar", f.bar);
    one("uSeed", f.now.seed);
    const PatternGuard guard = guardPattern(PatternInfo(stripes(f, view), 1.0, true), settings);
    one("uStripes", guard.contrast);
    one("uStripeArea", guard.area);
    one("uHit", f.hit);
    one("uShock", f.shock);
    one("uShake", f.shake);
    one("uWarm", f.warm);
    one("uUnder", f.underwater);
    one("uSnap", f.snap);
    one("uShimmer", f.shimmer);
    one("uScatter", f.scatter);
    one("uMelody", f.melody);
    one("uHookPlace", f.hookPlace);
    one("uFocus", f.now.focus);
    one("uFlow", f.now.flow);
    one("uLow", f.low);
    one("uVocal", f.vocal);
    one("uSpeed", 1.0);
    one("uSide", view.side);
    one("uScale", f.scale);
    // the DJ in this part of the room
    const double dj = view.djShift != 0.0 || view.djScale != 1.0 ? 0.5 + view.djShift : (f.djX - view.part.x()) / qMax(0.01, view.part.width());
    p->setUniformValue("uDj", QVector2D(float(view.flip ? 1.0 - dj : dj), 0.15f));
    one("uWaveWay", 1.7 * qMax(1.0, view.djScale));
    one("uLevel", view.level);
    p->setUniformValue("uPixel", QVector2D(1.0f / size.width(), 1.0f / size.height()));
    float fx[VisualEffectCount], hooks[AccentHookCount];
    for (int i = 0; i < VisualEffectCount; i++)
        fx[i] = float(f.effects[i]);
    if (view.layer == RenderView::Ambient)
    {
        fx[FxDefocus] = 1.0f;
        fx[FxGrain] = 0.0f;
    }
    else if (view.layer == RenderView::Outlines)
        fx[FxEdge] = 1.0f;
    for (int i = 0; i < AccentHookCount; i++)
        hooks[i] = float(f.hooks[i]);
    p->setUniformValueArray("uFx", fx, VisualEffectCount, 1);
    p->setUniformValueArray("uHook", hooks, AccentHookCount, 1);
    p->setUniformValue("uP1", f.now.p1);
    p->setUniformValue("uP2", f.now.p2);
    p->setUniformValue("uP3", f.now.p3);
    p->setUniformValue("uAcc", f.now.acc);
    p->setUniformValue("uFloor", f.now.floor);
    p->setUniformValue("uMain", f.now.main);
    p->setUniformValue("uIdle1", f.p1);
    p->setUniformValue("uIdle2", f.floor);
    quad();
    p->release();
    c->newest = newest;

    // Deep blue and violet give the eye little light, and some worlds are mostly black: the exposure
    // follows slowly, like a camera, towards half of what this part of the song may be.
    LightGrid grid = measure(*c);
    const double sec = c->exposedMs < 0.0 ? 0.0 : qBound(0.0, (ms - c->exposedMs) / 1000.0, 0.2);
    c->exposedMs = ms;
    if (grid.isValid())
    {
        const double wanted = 0.5 * f.aplCap * clamp01(f.level), average = grid.average();
        const double target = show && average > 1e-4 ? qBound(1.0, std::sqrt(wanted / average), 2.8) : 1.0;
        c->exposure += (target - c->exposure) * (1.0 - std::exp(-sec / 1.2));
        for (int i = 0; i < grid.luma.size(); i++)
        {
            grid.luma[i] = float(clamp01(grid.luma.at(i) * c->exposure));
            grid.red[i] = float(clamp01(grid.red.at(i) * c->exposure));
        }
    }
    c->result = c->limiter.update(grid, ms, f.aplCap, f.aplPeak, f.flashAllowed, f.peak, settings);

    const int next = 1 - c->current;
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, c->shownFbo[next]);
    m_gl->glViewport(0, 0, size.width(), size.height());
    m_gl->glActiveTexture(GL_TEXTURE1);
    m_gl->glBindTexture(GL_TEXTURE_2D, m_localTexture);
    const bool local = c->result.local.size() == kGridWidth * kGridHeight;
    if (local)
    {
        m_gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        m_gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kGridWidth, kGridHeight, GL_RED, GL_FLOAT, c->result.local.constData());
    }
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D, c->fresh[c->newest]);
    m_limit->bind();
    m_limit->setUniformValue("uNew", 0);
    m_limit->setUniformValue("uLocal", 1);
    m_limit->setUniformValue("uHasLocal", local ? 1 : 0);
    m_limit->setUniformValue("uExposure", float(c->exposure));
    m_limit->setUniformValue("uGain", float(c->result.gain * f.level));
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
