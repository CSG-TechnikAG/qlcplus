/*
  Q Light Controller Plus
  environmentimporter.cpp
*/

#include <QColor>
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSet>
#include <QVector2D>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "environmentimporter.h"

static double qlcCgltfAtof(const char *text)
{
    return QByteArray(text).toDouble();
}

#define CGLTF_IMPLEMENTATION
#define CGLTF_ATOF(str) qlcCgltfAtof(str)
#include "third_party/cgltf/cgltf.h"

#include "third_party/meshoptimizer/meshoptimizer.h"

#define TINYOBJLOADER_IMPLEMENTATION
#include "third_party/tinyobjloader/tiny_obj_loader.h"

namespace preview3d
{

namespace
{

struct Mat4
{
    double m[4][4];

    Mat4()
    {
        memset(m, 0, sizeof(m));
        m[0][0] = m[1][1] = m[2][2] = m[3][3] = 1.0;
    }

    static Mat4 multiply(const Mat4 &a, const Mat4 &b)
    {
        Mat4 r;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
            {
                double sum = 0.0;
                for (int k = 0; k < 4; ++k)
                    sum += a.m[i][k] * b.m[k][j];
                r.m[i][j] = sum;
            }
        return r;
    }

    QVector3D applyPoint(const QVector3D &p) const
    {
        const double x = m[0][0] * p.x() + m[0][1] * p.y() + m[0][2] * p.z() + m[0][3];
        const double y = m[1][0] * p.x() + m[1][1] * p.y() + m[1][2] * p.z() + m[1][3];
        const double z = m[2][0] * p.x() + m[2][1] * p.y() + m[2][2] * p.z() + m[2][3];
        return QVector3D(float(x), float(y), float(z));
    }

    double determinant3() const
    {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
             - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
             + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    }

    Mat4 inverse3() const
    {
        Mat4 out;
        const double det = determinant3();
        if (qAbs(det) < 1e-18)
            return out;
        const double invDet = 1.0 / det;
        out.m[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * invDet;
        out.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * invDet;
        out.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * invDet;
        out.m[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) * invDet;
        out.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * invDet;
        out.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * invDet;
        out.m[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) * invDet;
        out.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * invDet;
        out.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * invDet;
        out.m[3][0] = out.m[3][1] = out.m[3][2] = 0.0;
        out.m[0][3] = out.m[1][3] = out.m[2][3] = 0.0;
        out.m[3][3] = 1.0;
        return out;
    }
};

QVector3D transformNormal(const Mat4 &m, const QVector3D &n)
{
    const QVector3D t = m.inverse3().applyPoint(n);
    const float len = t.length();
    return len > 1e-8f ? t / len : QVector3D(0, 0, 1);
}

QVector3D gltfToQlc(const QVector3D &v)
{
    return QVector3D(v.x(), -v.z(), v.y());
}

QColor linearToSrgbColor(float r, float g, float b, float a = 1.0f)
{
    auto conv = [](float v) {
        v = qBound(0.0f, v, 1.0f);
        return (v <= 0.0031308f) ? (12.92f * v)
                                 : (1.055f * qPow(v, 1.0f / 2.4f) - 0.055f);
    };
    return QColor::fromRgbF(conv(r), conv(g), conv(b), qBound(0.0f, a, 1.0f));
}

EnvironmentImportError makeError(EnvironmentImportError::Code code, const QString &message)
{
    EnvironmentImportError e;
    e.code = code;
    e.message = message;
    return e;
}

bool isCancelled(const std::atomic_bool *flag)
{
    return flag != nullptr && flag->load();
}

bool isUnsafeRelativePath(const QString &uri)
{
    if (uri.isEmpty())
        return true;
    if (uri.startsWith('/') || uri.startsWith('\\') || uri.contains("://") ||
        uri.contains(":\\\\") || uri.startsWith("data:"))
        return true;
    const QString cleaned = QDir::cleanPath(uri);
    return cleaned == ".." || cleaned.startsWith("../") || cleaned.contains("/../");
}

bool resolveSafeRelative(const QString &baseDir, const QString &uri, QString &outPath)
{
    if (isUnsafeRelativePath(uri))
        return false;
    const QFileInfo base(baseDir);
    const QString baseAbs = QDir::cleanPath(base.absoluteFilePath());
    const QString joined = QDir::cleanPath(baseAbs + "/" + uri);
    if (!joined.startsWith(baseAbs + "/"))
        return false;
    const QFileInfo joinedInfo(joined);
    if (joinedInfo.exists())
    {
        const QString canonicalBase = base.canonicalFilePath();
        const QString canonicalFile = joinedInfo.canonicalFilePath();
        if (canonicalBase.isEmpty() || canonicalFile.isEmpty() ||
            !canonicalFile.startsWith(canonicalBase + QDir::separator()))
            return false;
        outPath = canonicalFile;
        return true;
    }
    outPath = joined;
    return true;
}

bool readFileLimited(const QString &path, qint64 maxBytes, QByteArray &out, QString &error,
                     EnvironmentImportError::Code &code)
{
    QFileInfo info(path);
    if (!info.exists() || !info.isFile())
    {
        error = QStringLiteral("File not found: %1").arg(path);
        code = EnvironmentImportError::Code::FileNotFound;
        return false;
    }
    if (info.size() > maxBytes)
    {
        error = QStringLiteral("Environment file exceeds the %1 MB limit")
                .arg(maxBytes / (1024 * 1024));
        code = EnvironmentImportError::Code::TooLarge;
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = QStringLiteral("Cannot read %1").arg(path);
        code = EnvironmentImportError::Code::InvalidFile;
        return false;
    }
    out = file.readAll();
    return true;
}

bool decodeTextureCheck(const QByteArray &data, int maxEdge, EnvironmentImportError &error)
{
    QImage image;
    if (!image.loadFromData(data))
    {
        error = makeError(EnvironmentImportError::Code::InvalidFile,
                          QStringLiteral("An embedded texture could not be decoded"));
        return false;
    }
    if (image.width() > maxEdge || image.height() > maxEdge)
    {
        error = makeError(EnvironmentImportError::Code::TextureLimit,
                          QStringLiteral("Texture %1x%2 exceeds the %3 px limit; resize it before import")
                          .arg(image.width()).arg(image.height()).arg(maxEdge));
        return false;
    }
    return true;
}

Mat4 nodeLocalMatrix(const cgltf_node *node)
{
    Mat4 m;
    if (node->has_matrix)
    {
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                m.m[r][c] = node->matrix[c * 4 + r];
        return m;
    }
    const double tx = node->has_translation ? node->translation[0] : 0.0;
    const double ty = node->has_translation ? node->translation[1] : 0.0;
    const double tz = node->has_translation ? node->translation[2] : 0.0;
    double qx = 0, qy = 0, qz = 0, qw = 1;
    if (node->has_rotation)
    {
        qx = node->rotation[0];
        qy = node->rotation[1];
        qz = node->rotation[2];
        qw = node->rotation[3];
    }
    const double sx = node->has_scale ? node->scale[0] : 1.0;
    const double sy = node->has_scale ? node->scale[1] : 1.0;
    const double sz = node->has_scale ? node->scale[2] : 1.0;
    const double xx = qx * qx, yy = qy * qy, zz = qz * qz;
    const double xy = qx * qy, xz = qx * qz, yz = qy * qz;
    const double wx = qw * qx, wy = qw * qy, wz = qw * qz;
    Mat4 rot;
    rot.m[0][0] = 1 - 2 * (yy + zz);
    rot.m[0][1] = 2 * (xy - wz);
    rot.m[0][2] = 2 * (xz + wy);
    rot.m[1][0] = 2 * (xy + wz);
    rot.m[1][1] = 1 - 2 * (xx + zz);
    rot.m[1][2] = 2 * (yz - wx);
    rot.m[2][0] = 2 * (xz - wy);
    rot.m[2][1] = 2 * (yz + wx);
    rot.m[2][2] = 1 - 2 * (xx + yy);
    Mat4 scale;
    scale.m[0][0] = sx;
    scale.m[1][1] = sy;
    scale.m[2][2] = sz;
    Mat4 trans;
    trans.m[0][3] = tx;
    trans.m[1][3] = ty;
    trans.m[2][3] = tz;
    return Mat4::multiply(trans, Mat4::multiply(rot, scale));
}

bool validateGlbExtensions(const cgltf_data *data, QString &error,
                           EnvironmentImportError::Code &code)
{
    for (cgltf_size i = 0; i < data->extensions_required_count; ++i)
    {
        const QString ext = QString::fromUtf8(data->extensions_required[i]);
        if (ext.contains("draco", Qt::CaseInsensitive))
        {
            error = QStringLiteral("This file uses Draco compression. Export it again without compression.");
            code = EnvironmentImportError::Code::CompressedUnsupported;
            return false;
        }
        if (ext.contains("meshopt", Qt::CaseInsensitive))
        {
            error = QStringLiteral("This file uses meshopt compression. Export it again without compression.");
            code = EnvironmentImportError::Code::CompressedUnsupported;
            return false;
        }
        if (ext.contains("basisu", Qt::CaseInsensitive) ||
            ext.contains("ktx", Qt::CaseInsensitive))
        {
            error = QStringLiteral("This file uses KTX2/Basis textures. Convert textures to PNG or JPEG.");
            code = EnvironmentImportError::Code::CompressedUnsupported;
            return false;
        }
    }
    for (cgltf_size i = 0; i < data->meshes_count; ++i)
    {
        for (cgltf_size j = 0; j < data->meshes[i].primitives_count; ++j)
        {
            if (data->meshes[i].primitives[j].has_draco_mesh_compression)
            {
                error = QStringLiteral("This file uses Draco compression. Export it again without compression.");
                code = EnvironmentImportError::Code::CompressedUnsupported;
                return false;
            }
        }
    }
    for (cgltf_size i = 0; i < data->textures_count; ++i)
    {
        if (data->textures[i].has_basisu)
        {
            error = QStringLiteral("This file uses KTX2/Basis textures. Convert textures to PNG or JPEG.");
            code = EnvironmentImportError::Code::CompressedUnsupported;
            return false;
        }
    }
    return true;
}

bool validateGlbExternalRefs(const cgltf_data *data, const QString &baseDir,
                             QString &error, EnvironmentImportError::Code &code)
{
    auto checkUri = [&](const char *uri) -> bool {
        if (uri == nullptr || uri[0] == '\0')
            return true;
        const QString s = QString::fromUtf8(uri);
        if (s.startsWith("data:"))
            return true;
        QString path;
        if (!resolveSafeRelative(baseDir, s, path))
        {
            error = QStringLiteral("External reference \"%1\" must stay inside the model folder").arg(s);
            code = EnvironmentImportError::Code::ExternalReference;
            return false;
        }
        return true;
    };
    for (cgltf_size i = 0; i < data->buffers_count; ++i)
        if (!checkUri(data->buffers[i].uri))
            return false;
    for (cgltf_size i = 0; i < data->images_count; ++i)
        if (!checkUri(data->images[i].uri))
            return false;
    return true;
}

bool loadGltfImageBytes(const cgltf_image *image, const QString &baseDir,
                        const EnvironmentImportOptions &options, QByteArray &bytes,
                        QString &error, EnvironmentImportError::Code &code)
{
    if (image == nullptr)
        return false;
    if (image->buffer_view != nullptr)
    {
        const uint8_t *data = cgltf_buffer_view_data(image->buffer_view);
        if (data == nullptr)
        {
            error = QStringLiteral("Embedded glTF image buffer is missing");
            code = EnvironmentImportError::Code::InvalidFile;
            return false;
        }
        const cgltf_size size = image->buffer_view->size;
        if (size > cgltf_size(options.maxFileBytes))
        {
            error = QStringLiteral("Embedded texture exceeds size limit");
            code = EnvironmentImportError::Code::TooLarge;
            return false;
        }
        bytes = QByteArray(reinterpret_cast<const char *>(data), int(size));
        return true;
    }
    if (image->uri != nullptr)
    {
        const QString uri = QString::fromUtf8(image->uri);
        if (uri.startsWith("data:"))
        {
            const int comma = uri.indexOf(',');
            if (comma < 0)
                return false;
            bytes = QByteArray::fromBase64(uri.mid(comma + 1).toLatin1());
            return true;
        }
        QString path;
        if (!resolveSafeRelative(baseDir, uri, path))
        {
            error = QStringLiteral("External texture \"%1\" must stay inside the model folder").arg(uri);
            code = EnvironmentImportError::Code::ExternalReference;
            return false;
        }
        return readFileLimited(path, options.maxFileBytes, bytes, error, code);
    }
    return false;
}

bool computeBounds(const ImportedModel &model, QVector3D &minB, QVector3D &maxB)
{
    bool has = false;
    for (const ImportedMeshPart &p : model.parts)
    {
        for (const QVector3D &v : p.positions)
        {
            if (!qIsFinite(v.x()) || !qIsFinite(v.y()) || !qIsFinite(v.z()))
                return false;
            if (!has)
            {
                minB = maxB = v;
                has = true;
            }
            else
            {
                minB.setX(qMin(minB.x(), v.x()));
                minB.setY(qMin(minB.y(), v.y()));
                minB.setZ(qMin(minB.z(), v.z()));
                maxB.setX(qMax(maxB.x(), v.x()));
                maxB.setY(qMax(maxB.y(), v.y()));
                maxB.setZ(qMax(maxB.z(), v.z()));
            }
        }
    }
    return has;
}

bool normalizeModel(ImportedModel &model, const EnvironmentImportOptions &options,
                    QString &error, EnvironmentImportError::Code &code,
                    const std::atomic_bool *cancelFlag)
{
    if (model.parts.isEmpty())
    {
        error = QStringLiteral("The model contains no renderable triangles");
        code = EnvironmentImportError::Code::InvalidFile;
        return false;
    }

    // Remove degenerate triangles and out-of-range indices.
    int totalTriangles = 0;
    for (ImportedMeshPart &part : model.parts)
    {
        if (isCancelled(cancelFlag))
        {
            error = QStringLiteral("Environment import cancelled");
            code = EnvironmentImportError::Code::Cancelled;
            return false;
        }
        if (part.indices.size() % 3 != 0)
        {
            error = QStringLiteral("Mesh indices are not a multiple of three");
            code = EnvironmentImportError::Code::InvalidFile;
            return false;
        }
        QVector<quint32> kept;
        kept.reserve(part.indices.size());
        for (int i = 0; i + 2 < part.indices.size(); i += 3)
        {
            const quint32 ia = part.indices.at(i);
            const quint32 ib = part.indices.at(i + 1);
            const quint32 ic = part.indices.at(i + 2);
            if (int(ia) >= part.positions.size() || int(ib) >= part.positions.size() ||
                int(ic) >= part.positions.size())
            {
                error = QStringLiteral("Mesh index out of range");
                code = EnvironmentImportError::Code::InvalidFile;
                return false;
            }
            const QVector3D a = part.positions.at(ia);
            const QVector3D b = part.positions.at(ib);
            const QVector3D c = part.positions.at(ic);
            if (!qIsFinite(a.x()) || !qIsFinite(a.y()) || !qIsFinite(a.z()) ||
                !qIsFinite(b.x()) || !qIsFinite(b.y()) || !qIsFinite(b.z()) ||
                !qIsFinite(c.x()) || !qIsFinite(c.y()) || !qIsFinite(c.z()))
            {
                error = QStringLiteral("Mesh contains NaN or infinite vertices");
                code = EnvironmentImportError::Code::InvalidFile;
                return false;
            }
            const QVector3D n = QVector3D::crossProduct(b - a, c - a);
            if (!qIsFinite(n.x()) || n.lengthSquared() < 1e-18f)
                continue;
            kept << ia << ib << ic;
            ++totalTriangles;
            if (totalTriangles > options.maxTriangles)
            {
                error = QStringLiteral("Model exceeds the %1 triangle limit")
                        .arg(options.maxTriangles);
                code = EnvironmentImportError::Code::TooLarge;
                return false;
            }
        }
        part.indices = kept;
        part.lod1Indices.clear();
        part.lod2Indices.clear();
    }
    model.parts.erase(std::remove_if(model.parts.begin(), model.parts.end(),
                                     [](const ImportedMeshPart &p) { return p.indices.isEmpty(); }),
                      model.parts.end());
    if (model.parts.isEmpty())
    {
        error = QStringLiteral("The model contains no valid triangles");
        code = EnvironmentImportError::Code::InvalidFile;
        return false;
    }
    model.sourceTriangles = totalTriangles;

    // Generate missing normals.
    for (ImportedMeshPart &part : model.parts)
    {
        bool validNormals = part.normals.size() == part.positions.size();
        if (validNormals)
        {
            for (const QVector3D &n : part.normals)
                if (!qIsFinite(n.x()) || !qIsFinite(n.y()) || !qIsFinite(n.z()) ||
                    n.lengthSquared() < 1e-12f)
                {
                    validNormals = false;
                    break;
                }
        }
        if (!validNormals)
        {
            QVector<QVector3D> accum(part.positions.size(), QVector3D(0, 0, 0));
            for (int i = 0; i + 2 < part.indices.size(); i += 3)
            {
                const quint32 ia = part.indices.at(i);
                const quint32 ib = part.indices.at(i + 1);
                const quint32 ic = part.indices.at(i + 2);
                const QVector3D n = QVector3D::crossProduct(part.positions.at(ib) - part.positions.at(ia),
                                                            part.positions.at(ic) - part.positions.at(ia));
                accum[ia] += n;
                accum[ib] += n;
                accum[ic] += n;
            }
            part.normals.resize(part.positions.size());
            for (int i = 0; i < accum.size(); ++i)
            {
                const float len = accum.at(i).length();
                part.normals[i] = len > 1e-9f ? accum.at(i) / len : QVector3D(0, 0, 1);
            }
        }
        else
        {
            for (QVector3D &n : part.normals)
                n = n.normalized();
        }
    }

    QVector3D minB, maxB;
    if (!computeBounds(model, minB, maxB))
    {
        error = QStringLiteral("Model bounds are invalid");
        code = EnvironmentImportError::Code::InvalidFile;
        return false;
    }
    model.sourceBoundsMin = minB;
    model.sourceBoundsMax = maxB;
    const QVector3D sourceSize = maxB - minB;

    QVector3D scale(1, 1, 1);
    const QVector3D target = options.targetDimensions;
    if (!target.isNull())
    {
        if (!qIsFinite(target.x()) || !qIsFinite(target.y()) || !qIsFinite(target.z()) ||
            target.x() <= 0.0f || target.y() <= 0.0f || target.z() <= 0.0f)
        {
            error = QStringLiteral("Environment dimensions must be positive");
            code = EnvironmentImportError::Code::InvalidFile;
            return false;
        }
        if (options.uniformScale)
        {
            double best = 1e30;
            bool any = false;
            const double sx = sourceSize.x() > 1e-9f ? target.x() / sourceSize.x() : 0.0;
            const double sy = sourceSize.y() > 1e-9f ? target.y() / sourceSize.y() : 0.0;
            const double sz = sourceSize.z() > 1e-9f ? target.z() / sourceSize.z() : 0.0;
            if (sx > 0) { best = qMin(best, sx); any = true; }
            if (sy > 0) { best = qMin(best, sy); any = true; }
            if (sz > 0) { best = qMin(best, sz); any = true; }
            if (!any || best >= 1e29)
            {
                error = QStringLiteral("The model has zero size");
                code = EnvironmentImportError::Code::InvalidFile;
                return false;
            }
            scale = QVector3D(float(best), float(best), float(best));
        }
        else
        {
            scale = QVector3D(sourceSize.x() > 1e-9f ? target.x() / sourceSize.x() : 1.0f,
                              sourceSize.y() > 1e-9f ? target.y() / sourceSize.y() : 1.0f,
                              sourceSize.z() > 1e-9f ? target.z() / sourceSize.z() : 1.0f);
        }
    }

    const float centerX = (minB.x() + maxB.x()) * 0.5f * scale.x();
    const float centerY = (minB.y() + maxB.y()) * 0.5f * scale.y();
    const float minZ = minB.z() * scale.z();
    for (ImportedMeshPart &part : model.parts)
    {
        for (QVector3D &p : part.positions)
        {
            p = QVector3D(p.x() * scale.x() - centerX,
                          p.y() * scale.y() - centerY,
                          p.z() * scale.z() - minZ);
        }
        for (QVector3D &n : part.normals)
        {
            n = QVector3D(n.x() / scale.x(), n.y() / scale.y(), n.z() / scale.z()).normalized();
        }
    }
    computeBounds(model, model.normalizedBoundsMin, model.normalizedBoundsMax);

    if (options.generateLods)
    {
        for (ImportedMeshPart &part : model.parts)
        {
            if (isCancelled(cancelFlag))
            {
                error = QStringLiteral("Environment import cancelled");
                code = EnvironmentImportError::Code::Cancelled;
                return false;
            }
            const int indexCount = part.indices.size();
            if (indexCount < 36)
                continue;
            std::vector<unsigned int> destination(static_cast<size_t>(indexCount));
            const float *positions = reinterpret_cast<const float *>(part.positions.constData());
            const size_t target1 = size_t(indexCount) / 2;
            size_t result = meshopt_simplify(destination.data(),
                                             reinterpret_cast<const unsigned int *>(part.indices.constData()),
                                             size_t(indexCount), positions,
                                             size_t(part.positions.size()),
                                             sizeof(QVector3D), target1, 0.01f, 0, nullptr);
            if (result >= 3 && result < size_t(indexCount))
            {
                part.lod1Indices.reserve(int(result));
                for (size_t i = 0; i < result; ++i)
                    part.lod1Indices << quint32(destination[i]);
            }
            if (indexCount >= 72)
            {
                const size_t target2 = size_t(indexCount) / 4;
                result = meshopt_simplify(destination.data(),
                                          reinterpret_cast<const unsigned int *>(part.indices.constData()),
                                          size_t(indexCount), positions,
                                          size_t(part.positions.size()),
                                          sizeof(QVector3D), target2, 0.02f, 0, nullptr);
                if (result >= 3 && result < size_t(indexCount))
                {
                    part.lod2Indices.reserve(int(result));
                    for (size_t i = 0; i < result; ++i)
                        part.lod2Indices << quint32(destination[i]);
                }
            }
        }
    }
    return true;
}

EnvironmentImportResult makeFailure(EnvironmentImportError::Code code, const QString &message)
{
    EnvironmentImportResult result;
    result.ok = false;
    result.error = makeError(code, message);
    return result;
}

EnvironmentImportResult parseGltf(const QString &path, const EnvironmentImportOptions &options,
                                  const std::atomic_bool *cancelFlag,
                                  const EnvironmentImporter::ProgressFn &progress)
{
    QString error;
    EnvironmentImportError::Code code = EnvironmentImportError::Code::InvalidFile;
    QByteArray fileBytes;
    if (!readFileLimited(path, options.maxFileBytes, fileBytes, error, code))
        return makeFailure(code, error);

    cgltf_options copt{};
    cgltf_data *data = nullptr;
    cgltf_result res = cgltf_parse(&copt, fileBytes.constData(), cgltf_size(fileBytes.size()), &data);
    if (res != cgltf_result_success || data == nullptr)
        return makeFailure(EnvironmentImportError::Code::InvalidFile,
                           QStringLiteral("Malformed glTF/GLB file (cgltf error %1)").arg(int(res)));
    QString cleanupError;
    EnvironmentImportError::Code cleanupCode = EnvironmentImportError::Code::InvalidFile;
    if (!validateGlbExtensions(data, cleanupError, cleanupCode))
    {
        cgltf_free(data);
        return makeFailure(cleanupCode, cleanupError);
    }
    const QString baseDir = QFileInfo(path).absolutePath();
    if (!validateGlbExternalRefs(data, baseDir, cleanupError, cleanupCode))
    {
        cgltf_free(data);
        return makeFailure(cleanupCode, cleanupError);
    }
    if (data->nodes_count > cgltf_size(options.maxNodes) ||
        data->materials_count > cgltf_size(options.maxMaterials) ||
        data->textures_count > cgltf_size(options.maxTextures))
    {
        cgltf_free(data);
        return makeFailure(EnvironmentImportError::Code::TooLarge,
                           QStringLiteral("The model exceeds node/material/texture limits"));
    }
    res = cgltf_load_buffers(&copt, data, path.toUtf8().constData());
    if (res != cgltf_result_success)
    {
        cgltf_free(data);
        return makeFailure(EnvironmentImportError::Code::InvalidFile,
                           QStringLiteral("Failed to load glTF buffers (code %1)").arg(int(res)));
    }
    res = cgltf_validate(data);
    if (res != cgltf_result_success)
    {
        cgltf_free(data);
        return makeFailure(EnvironmentImportError::Code::InvalidFile,
                           QStringLiteral("Invalid glTF model (validation code %1)").arg(int(res)));
    }

    EnvironmentImportResult result;
    result.sourceName = QFileInfo(path).fileName();
    QHash<const cgltf_material *, int> materialMap;
    QHash<const cgltf_image *, QByteArray> imageCache;

    auto materialFor = [&](const cgltf_material *mat) -> int {
        if (mat == nullptr)
            return -1;
        auto it = materialMap.constFind(mat);
        if (it != materialMap.constEnd())
            return it.value();
        ImportedMaterial out;
        out.name = mat->name ? QString::fromUtf8(mat->name) : QStringLiteral("Material");
        if (mat->has_pbr_metallic_roughness)
        {
            const cgltf_pbr_metallic_roughness &pbr = mat->pbr_metallic_roughness;
            out.baseColor = linearToSrgbColor(pbr.base_color_factor[0], pbr.base_color_factor[1],
                                              pbr.base_color_factor[2], pbr.base_color_factor[3]);
            out.metallic = pbr.metallic_factor;
            out.roughness = pbr.roughness_factor;
            if (pbr.base_color_texture.texture != nullptr &&
                pbr.base_color_texture.texture->image != nullptr)
            {
                const cgltf_image *image = pbr.base_color_texture.texture->image;
                QByteArray bytes;
                auto ii = imageCache.constFind(image);
                if (ii != imageCache.constEnd())
                    bytes = ii.value();
                else
                {
                    QString imgErr;
                    EnvironmentImportError::Code imgCode = EnvironmentImportError::Code::InvalidFile;
                    if (loadGltfImageBytes(image, baseDir, options, bytes, imgErr, imgCode))
                        imageCache.insert(image, bytes);
                    else
                    {
                        result.ok = false;
                        result.error = makeError(imgCode,
                                                 imgErr.isEmpty()
                                                 ? QStringLiteral("An environment texture could not be loaded")
                                                 : imgErr);
                        return -1;
                    }
                }
                if (bytes.isEmpty())
                {
                    result.ok = false;
                    result.error = makeError(EnvironmentImportError::Code::InvalidFile,
                                             QStringLiteral("An environment texture is empty"));
                    return -1;
                }
                {
                    EnvironmentImportError texErr;
                    if (!decodeTextureCheck(bytes, options.maxTextureEdge, texErr))
                    {
                        result.ok = false;
                        result.error = texErr;
                        return -1;
                    }
                    out.textureData = bytes;
                    if (image->uri != nullptr)
                        out.textureName = QString::fromUtf8(image->uri);
                    else if (image->name != nullptr)
                        out.textureName = QString::fromUtf8(image->name);
                    else
                        out.textureName = out.name + QStringLiteral("_basecolor");
                }
            }
        }
        switch (mat->alpha_mode)
        {
        case cgltf_alpha_mode_mask:
            out.alphaMode = ImportedMaterial::AlphaMode::Mask;
            out.alphaCutoff = mat->alpha_cutoff;
            break;
        case cgltf_alpha_mode_blend:
            out.alphaMode = ImportedMaterial::AlphaMode::Blend;
            break;
        default:
            out.alphaMode = ImportedMaterial::AlphaMode::Opaque;
            break;
        }
        out.doubleSided = mat->double_sided != 0;
        const int index = result.model.materials.size();
        result.model.materials << out;
        materialMap.insert(mat, index);
        return index;
    };

    if (progress) progress(25);
    QSet<const cgltf_node *> recursionPath;
    std::function<bool(const cgltf_node *, const Mat4 &, int)> visitNode;
    bool failed = false;
    size_t visitedNodes = 0;

    visitNode = [&](const cgltf_node *node, const Mat4 &parent, int depth) -> bool {
        if (failed)
            return false;
        if (isCancelled(cancelFlag))
        {
            result.error = makeError(EnvironmentImportError::Code::Cancelled,
                                     QStringLiteral("Environment import cancelled"));
            failed = true;
            return false;
        }
        if (depth > 256 || recursionPath.contains(node))
        {
            result.error = makeError(EnvironmentImportError::Code::InvalidFile,
                                     QStringLiteral("glTF node graph contains a cycle or is too deep"));
            failed = true;
            return false;
        }
        recursionPath.insert(node);
        ++visitedNodes;
        if (progress && data->nodes_count > 0)
            progress(25 + int(qMin<double>(65.0, 65.0 * visitedNodes / double(data->nodes_count))));
        const Mat4 world = Mat4::multiply(parent, nodeLocalMatrix(node));
        const bool mirrored = world.determinant3() < 0.0;

        if (node->mesh != nullptr)
        {
            const cgltf_mesh *mesh = node->mesh;
            for (cgltf_size pi = 0; pi < mesh->primitives_count && !failed; ++pi)
            {
                const cgltf_primitive &prim = mesh->primitives[pi];
                if (prim.type != cgltf_primitive_type_triangles)
                {
                    result.warnings << QStringLiteral("Skipped a non-triangle primitive");
                    continue;
                }
                const cgltf_accessor *posAcc = nullptr;
                const cgltf_accessor *normAcc = nullptr;
                const cgltf_accessor *uvAcc = nullptr;
                for (cgltf_size ai = 0; ai < prim.attributes_count; ++ai)
                {
                    const cgltf_attribute &attr = prim.attributes[ai];
                    if (attr.type == cgltf_attribute_type_position && attr.index == 0)
                        posAcc = attr.data;
                    else if (attr.type == cgltf_attribute_type_normal && attr.index == 0)
                        normAcc = attr.data;
                    else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0)
                        uvAcc = attr.data;
                }
                if (posAcc == nullptr || posAcc->count == 0)
                {
                    result.warnings << QStringLiteral("Skipped a primitive without positions");
                    continue;
                }
                const size_t vcount = size_t(posAcc->count);
                if (vcount > 4000000)
                {
                    result.error = makeError(EnvironmentImportError::Code::TooLarge,
                                             QStringLiteral("Mesh vertex count exceeds the limit"));
                    failed = true;
                    break;
                }
                std::vector<float> posFloats(vcount * 3);
                if (cgltf_accessor_unpack_floats(posAcc, posFloats.data(), vcount * 3) != vcount * 3)
                {
                    result.error = makeError(EnvironmentImportError::Code::InvalidFile,
                                             QStringLiteral("Invalid position accessor"));
                    failed = true;
                    break;
                }
                std::vector<float> normFloats(vcount * 3, 0.0f);
                const bool hasNormals = normAcc != nullptr && normAcc->count == posAcc->count;
                if (hasNormals)
                    cgltf_accessor_unpack_floats(normAcc, normFloats.data(), vcount * 3);
                std::vector<float> uvFloats(vcount * 2, 0.0f);
                const bool hasUvs = uvAcc != nullptr && uvAcc->count == posAcc->count;
                if (hasUvs)
                    cgltf_accessor_unpack_floats(uvAcc, uvFloats.data(), vcount * 2);
                const cgltf_texture_transform *uvTransform = nullptr;
                if (prim.material != nullptr && prim.material->has_pbr_metallic_roughness &&
                    prim.material->pbr_metallic_roughness.base_color_texture.has_transform)
                    uvTransform = &prim.material->pbr_metallic_roughness.base_color_texture.transform;
                if (hasUvs && uvTransform != nullptr)
                {
                    const float cosR = qCos(uvTransform->rotation);
                    const float sinR = qSin(uvTransform->rotation);
                    for (size_t v = 0; v < vcount; ++v)
                    {
                        const float u = uvFloats[v * 2] * uvTransform->scale[0];
                        const float w = uvFloats[v * 2 + 1] * uvTransform->scale[1];
                        uvFloats[v * 2] = cosR * u - sinR * w + uvTransform->offset[0];
                        uvFloats[v * 2 + 1] = sinR * u + cosR * w + uvTransform->offset[1];
                    }
                }

                ImportedMeshPart part;
                part.name = mesh->name ? QString::fromUtf8(mesh->name)
                                       : (node->name ? QString::fromUtf8(node->name) : QString());
                part.materialIndex = materialFor(prim.material);
                if (!result.error.ok())
                {
                    failed = true;
                    break;
                }
                part.positions.resize(int(vcount));
                if (hasNormals)
                    part.normals.resize(int(vcount));
                if (hasUvs)
                    part.texCoords.resize(int(vcount));
                for (size_t v = 0; v < vcount; ++v)
                {
                    QVector3D p(posFloats[v * 3], posFloats[v * 3 + 1], posFloats[v * 3 + 2]);
                    if (!qIsFinite(p.x()) || !qIsFinite(p.y()) || !qIsFinite(p.z()))
                    {
                        result.error = makeError(EnvironmentImportError::Code::InvalidFile,
                                                 QStringLiteral("Vertex position is NaN or infinite"));
                        failed = true;
                        break;
                    }
                    part.positions[int(v)] = gltfToQlc(world.applyPoint(p));
                    if (hasNormals)
                    {
                        QVector3D n = QVector3D(normFloats[v * 3], normFloats[v * 3 + 1],
                                                normFloats[v * 3 + 2]);
                        n = transformNormal(world, n);
                        part.normals[int(v)] = gltfToQlc(n);
                    }
                    if (hasUvs)
                        part.texCoords[int(v)] = QVector2D(uvFloats[v * 2], uvFloats[v * 2 + 1]);
                }
                if (failed)
                    break;

                const size_t icount = prim.indices ? size_t(prim.indices->count) : vcount;
                if (icount % 3 != 0)
                {
                    result.error = makeError(EnvironmentImportError::Code::InvalidFile,
                                             QStringLiteral("Primitive index count is not a multiple of three"));
                    failed = true;
                    break;
                }
                part.indices.reserve(int(icount));
                for (size_t i = 0; i < icount; ++i)
                {
                    const size_t idx = prim.indices ? size_t(cgltf_accessor_read_index(prim.indices, i)) : i;
                    if (idx >= vcount)
                    {
                        result.error = makeError(EnvironmentImportError::Code::InvalidFile,
                                                 QStringLiteral("Primitive index is out of range"));
                        failed = true;
                        break;
                    }
                    part.indices << quint32(idx);
                }
                if (failed)
                    break;
                if (mirrored)
                {
                    for (int i = 0; i + 2 < part.indices.size(); i += 3)
                        std::swap(part.indices[i + 1], part.indices[i + 2]);
                }
                result.model.parts << part;
                if (result.model.triangleCount() > options.maxTriangles)
                {
                    result.error = makeError(EnvironmentImportError::Code::TooLarge,
                                             QStringLiteral("Model exceeds the %1 triangle limit")
                                             .arg(options.maxTriangles));
                    failed = true;
                    break;
                }
            }
        }
        for (cgltf_size ci = 0; ci < node->children_count && !failed; ++ci)
            if (!visitNode(node->children[ci], world, depth + 1))
                break;
        recursionPath.remove(node);
        return !failed;
    };

    if (data->scene != nullptr)
    {
        for (cgltf_size i = 0; i < data->scene->nodes_count && !failed; ++i)
            visitNode(data->scene->nodes[i], Mat4(), 0);
    }
    else
    {
        for (cgltf_size i = 0; i < data->nodes_count && !failed; ++i)
            if (data->nodes[i].parent == nullptr)
                visitNode(&data->nodes[i], Mat4(), 0);
    }
    cgltf_free(data);
    if (failed || !result.error.ok())
    {
        result.ok = false;
        if (progress) progress(100);
        return result;
    }
    if (!normalizeModel(result.model, options, error, code, cancelFlag))
    {
        result.ok = false;
        result.error = makeError(code, error);
        return result;
    }
    result.ok = true;
    result.warnings = result.model.warnings;
    if (progress) progress(100);
    return result;
}

EnvironmentImportResult parseObj(const QString &path, const EnvironmentImportOptions &options,
                                 const std::atomic_bool *cancelFlag,
                                 const EnvironmentImporter::ProgressFn &progress)
{
    QString error;
    EnvironmentImportError::Code code = EnvironmentImportError::Code::InvalidFile;
    QByteArray fileBytes;
    if (!readFileLimited(path, options.maxFileBytes, fileBytes, error, code))
        return makeFailure(code, error);

    const QString baseDir = QFileInfo(path).absolutePath();
    // Validate external references before tinyobjloader opens anything.
    {
        const QString text = QString::fromUtf8(fileBytes);
        const QStringList lines = text.split('\n');
        for (const QString &raw : lines)
        {
            const QString line = raw.trimmed();
            if (!line.startsWith(QStringLiteral("mtllib ")))
                continue;
            const QString rest = line.mid(7).trimmed();
            for (const QString &name : rest.split(' ', Qt::SkipEmptyParts))
            {
                QString resolved;
                if (!resolveSafeRelative(baseDir, name, resolved))
                    return makeFailure(EnvironmentImportError::Code::ExternalReference,
                                       QStringLiteral("External material \"%1\" must stay inside the model folder").arg(name));
            }
        }
    }

    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;
    const bool loaded = tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err,
                                        path.toUtf8().constData(),
                                        (baseDir + "/").toUtf8().constData(),
                                        true);
    if (!loaded)
        return makeFailure(EnvironmentImportError::Code::InvalidFile,
                           QStringLiteral("OBJ import failed: %1").arg(QString::fromStdString(err)));
    if (shapes.empty() || attrib.vertices.empty())
        return makeFailure(EnvironmentImportError::Code::InvalidFile,
                           QStringLiteral("The OBJ contains no geometry"));

    EnvironmentImportResult result;
    result.sourceName = QFileInfo(path).fileName();
    if (!warn.empty())
        result.warnings << QString::fromStdString(warn);

    QHash<int, int> materialMap;
    for (size_t mi = 0; mi < materials.size(); ++mi)
    {
        if (int(result.model.materials.size()) >= options.maxMaterials)
        {
            result.ok = false;
            result.error = makeError(EnvironmentImportError::Code::TooLarge,
                                     QStringLiteral("OBJ material count exceeds the limit"));
            return result;
        }
        ImportedMaterial m;
        const tinyobj::material_t &src = materials[mi];
        m.name = QString::fromStdString(src.name);
        m.baseColor = QColor(int(qBound(0.0f, src.diffuse[0], 1.0f) * 255),
                             int(qBound(0.0f, src.diffuse[1], 1.0f) * 255),
                             int(qBound(0.0f, src.diffuse[2], 1.0f) * 255));
        m.roughness = 0.75;
        m.baseColor.setAlphaF(qBound(0.0f, src.dissolve, 1.0f));
        m.alphaMode = src.dissolve < 0.999f
                ? ImportedMaterial::AlphaMode::Blend : ImportedMaterial::AlphaMode::Opaque;
        if (!src.diffuse_texname.empty())
        {
            const QString texName = QString::fromStdString(src.diffuse_texname);
            QString resolved;
            if (resolveSafeRelative(baseDir, texName, resolved))
            {
                QString readErr;
                EnvironmentImportError::Code readCode = EnvironmentImportError::Code::InvalidFile;
                QByteArray bytes;
                if (readFileLimited(resolved, options.maxFileBytes, bytes, readErr, readCode))
                {
                    EnvironmentImportError texErr;
                    if (!decodeTextureCheck(bytes, options.maxTextureEdge, texErr))
                    {
                        result.ok = false;
                        result.error = texErr;
                        return result;
                    }
                    m.textureData = bytes;
                    m.textureName = texName;
                }
                else
                {
                    result.warnings << QStringLiteral("Missing OBJ texture: %1").arg(texName);
                }
            }
            else
            {
                result.ok = false;
                result.error = makeError(EnvironmentImportError::Code::ExternalReference,
                                         QStringLiteral("External texture \"%1\" must stay inside the model folder").arg(texName));
                return result;
            }
        }
        materialMap.insert(int(mi), result.model.materials.size());
        result.model.materials << m;
    }

    QSet<int> seenMaterials;
    QHash<int, ImportedMeshPart> partsByMaterial;
    const float unit = float(options.objUnitScale > 0.0 ? options.objUnitScale : 1.0);
    const bool haveNormals = !attrib.normals.empty();
    const bool haveUvs = !attrib.texcoords.empty();
    int triangleCount = 0;
    if (progress) progress(25);
    int shapeIndex = 0;

    for (const tinyobj::shape_t &shape : shapes)
    {
        if (progress && !shapes.empty())
            progress(25 + int(65.0 * shapeIndex / double(shapes.size())));
        ++shapeIndex;
        if (isCancelled(cancelFlag))
        {
            result.ok = false;
            result.error = makeError(EnvironmentImportError::Code::Cancelled,
                                     QStringLiteral("Environment import cancelled"));
            return result;
        }
        size_t indexOffset = 0;
        for (size_t fi = 0; fi < shape.mesh.num_face_vertices.size(); ++fi)
        {
            const int fv = int(shape.mesh.num_face_vertices[fi]);
            if (fv != 3)
            {
                indexOffset += size_t(fv);
                continue;
            }
            const int matId = (fi < shape.mesh.material_ids.size()) ? shape.mesh.material_ids[fi] : -1;
            seenMaterials.insert(matId);
            ImportedMeshPart &part = partsByMaterial[matId];
            if (part.materialIndex == 0 && part.positions.isEmpty())
            {
                part.materialIndex = materialMap.value(matId, -1);
                part.name = QString::fromStdString(shape.name);
            }
            if (indexOffset + 2 >= shape.mesh.indices.size())
                break;
            const tinyobj::index_t idx[3] = {
                shape.mesh.indices[indexOffset],
                shape.mesh.indices[indexOffset + 1],
                shape.mesh.indices[indexOffset + 2]
            };
            const quint32 baseIndex = quint32(part.positions.size());
            bool valid = true;
            for (int vi = 0; vi < 3; ++vi)
            {
                if (idx[vi].vertex_index < 0 ||
                    size_t(idx[vi].vertex_index) * 3 + 2 >= attrib.vertices.size())
                {
                    valid = false;
                    break;
                }
                const int vi3 = idx[vi].vertex_index * 3;
                const QVector3D p(float(attrib.vertices[vi3] * unit),
                                  float(attrib.vertices[vi3 + 1] * unit),
                                  float(attrib.vertices[vi3 + 2] * unit));
                part.positions << gltfToQlc(p);
                if (haveNormals && idx[vi].normal_index >= 0 &&
                    size_t(idx[vi].normal_index) * 3 + 2 < attrib.normals.size())
                {
                    const int ni = idx[vi].normal_index * 3;
                    part.normals << gltfToQlc(QVector3D(attrib.normals[ni], attrib.normals[ni + 1],
                                                        attrib.normals[ni + 2]).normalized());
                }
                if (haveUvs && idx[vi].texcoord_index >= 0 &&
                    size_t(idx[vi].texcoord_index) * 2 + 1 < attrib.texcoords.size())
                {
                    const int ti = idx[vi].texcoord_index * 2;
                    part.texCoords << QVector2D(attrib.texcoords[ti],
                                                1.0f - attrib.texcoords[ti + 1]);
                }
                else
                {
                    part.texCoords << QVector2D(0, 0);
                }
            }
            indexOffset += 3;
            if (!valid)
                continue;
            part.indices << baseIndex << baseIndex + 1 << baseIndex + 2;
            ++triangleCount;
            if (triangleCount > options.maxTriangles)
            {
                result.ok = false;
                result.error = makeError(EnvironmentImportError::Code::TooLarge,
                                         QStringLiteral("Model exceeds the %1 triangle limit")
                                         .arg(options.maxTriangles));
                return result;
            }
        }
    }
    for (auto it = partsByMaterial.constBegin(); it != partsByMaterial.constEnd(); ++it)
        if (!it.value().indices.isEmpty())
            result.model.parts << it.value();
    if (result.model.parts.isEmpty())
    {
        result.ok = false;
        result.error = makeError(EnvironmentImportError::Code::InvalidFile,
                                 QStringLiteral("The OBJ contains no triangle faces"));
        return result;
    }
    if (!normalizeModel(result.model, options, error, code, cancelFlag))
    {
        result.ok = false;
        result.error = makeError(code, error);
        return result;
    }
    result.ok = true;
    result.warnings << result.model.warnings;
    if (progress) progress(100);
    return result;
}

} // namespace

EnvironmentImportResult EnvironmentImporter::importFile(
        const QString &path, const EnvironmentImportOptions &options,
        const std::atomic_bool *cancelFlag, const ProgressFn &progress)
{
    if (isCancelled(cancelFlag))
        return makeFailure(EnvironmentImportError::Code::Cancelled,
                           QStringLiteral("Environment import cancelled"));
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile())
        return makeFailure(EnvironmentImportError::Code::FileNotFound,
                           QStringLiteral("Environment file not found: %1").arg(path));
    if (progress) progress(5);
    const QString ext = info.suffix().toLower();
    EnvironmentImportResult result;
    if (ext == "glb" || ext == "gltf")
        result = parseGltf(path, options, cancelFlag, progress);
    else if (ext == "obj")
        result = parseObj(path, options, cancelFlag, progress);
    else
        return makeFailure(EnvironmentImportError::Code::UnsupportedFormat,
                           QStringLiteral("Unsupported model format \".%1\". Use GLB/glTF or OBJ.").arg(ext));
    if (!result.ok)
        return result;
    if (isCancelled(cancelFlag))
        return makeFailure(EnvironmentImportError::Code::Cancelled,
                           QStringLiteral("Environment import cancelled"));
    result.model.assetHash = QString();
    if (progress) progress(92);
    result.asset = result.model.encode();
    result.hash = environmentHash(result.asset);
    result.model.assetHash = result.hash;
    if (progress) progress(100);
    return result;
}

} // namespace preview3d
