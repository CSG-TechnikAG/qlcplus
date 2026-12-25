/*
  Q Light Controller Plus
  mmpackage.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QCryptographicHash>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFileInfo>
#include <QDateTime>
#include <QDir>
#include <QSet>
#include <QVersionNumber>

#include "mmpackage.h"
#include "mmzip.h"

namespace MusicMode
{

static const char *kPackageFormat = "stem-mixer-package";
static const char *kLightshowFormat = "stem-mixer-lightshow";
static const int kMaxFormatVersion = 1;
static const char *kKeyNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

namespace
{

/** Package content, ZIP or folder. */
struct Reader
{
    ZipArchive zip;
    QString folder;     // folder form root
    QString root;       // ZIP prefix

    bool exists(const QString &rel) const
    {
        if (folder.isEmpty() == false)
            return QFileInfo::exists(folder + QLatin1Char('/') + rel);
        return zip.contains(root + rel);
    }

    QByteArray read(const QString &rel, QString *error) const
    {
        if (folder.isEmpty() == false)
        {
            QFile f(folder + QLatin1Char('/') + rel);
            if (f.open(QIODevice::ReadOnly) == false)
            {
                if (error) *error = QStringLiteral("cannot read %1").arg(rel);
                return QByteArray();
            }
            return f.readAll();
        }
        return zip.read(root + rel, error);
    }
};

bool safeRelative(const QString &rel)
{
    return rel.isEmpty() == false && rel.startsWith(QLatin1Char('/')) == false
            && rel.contains(QLatin1String("..")) == false && rel.contains(QLatin1Char(':')) == false;
}

QJsonObject parseJson(const QByteArray &data, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    if (doc.isObject() == false)
    {
        if (error) *error = pe.errorString();
        return QJsonObject();
    }
    return doc.object();
}

/** "Artist A, Artist B - Title" -> (artist, title). */
void splitTitle(const QString &text, QString &artist, QString &title)
{
    const int sep = text.indexOf(QLatin1String(" - "));
    if (sep > 0)
    {
        artist = text.left(sep).trimmed();
        title = text.mid(sep + 3).trimmed();
    }
    else
    {
        artist.clear();
        title = text.trimmed();
    }
}

} // namespace

QString SongPackage::qualityLabel() const
{
    if (valid == false)
        return QStringLiteral("error");
    QString label = hasLightshow ? QStringLiteral("Light show T%1").arg(analysis.tier)
                                 : QStringLiteral("Basic T%1").arg(analysis.tier);
    if (hasMix() == false)
        label += QStringLiteral(", no mixdown");
    return label;
}

SongPackage SongPackage::load(const QString &path)
{
    SongPackage pkg;
    pkg.path = QDir::cleanPath(path);
    Reader r;
    QString error;

    const QFileInfo fi(path);
    if (fi.isDir())
    {
        pkg.isFolder = true;
        r.folder = fi.absoluteFilePath();
        if (QFileInfo::exists(r.folder + QStringLiteral("/manifest.json")) == false)
        {
            pkg.error = QStringLiteral("folder has no manifest.json");
            return pkg;
        }
    }
    else
    {
        if (r.zip.open(path, &error) == false)
        {
            pkg.error = error;
            return pkg;
        }
        if (r.zip.contains(QStringLiteral("manifest.json")) == false)
            r.root = r.zip.rootOf(QStringLiteral("manifest.json"));
        if (r.zip.contains(r.root + QStringLiteral("manifest.json")) == false)
        {
            pkg.error = QStringLiteral("not a Stem Mixer package (no manifest.json)");
            return pkg;
        }
        pkg.root = r.root;
    }

    const QJsonObject manifest = parseJson(r.read(QStringLiteral("manifest.json"), &error), &error);
    if (manifest.isEmpty())
    {
        pkg.error = QStringLiteral("manifest.json: %1").arg(error);
        return pkg;
    }
    if (manifest.value("format").toString() != QLatin1String(kPackageFormat))
    {
        pkg.error = QStringLiteral("not a Stem Mixer package");
        return pkg;
    }
    if (manifest.value("format_version").toInt(1) > kMaxFormatVersion)
    {
        pkg.error = QStringLiteral("package format version %1 is newer than supported")
                        .arg(manifest.value("format_version").toInt());
        return pkg;
    }

    const QString manifestTitle = manifest.value("title").toString(fi.completeBaseName());
    pkg.durationSec = manifest.value("duration").toDouble(0.0);
    splitTitle(manifestTitle, pkg.artist, pkg.title);

    // ---------------------------------------------------------- light show
    const QJsonObject ls = manifest.value("lightshow").toObject();
    QString lsFile = ls.value("file").toString();
    if (lsFile.isEmpty() && r.exists(QStringLiteral("lightshow.json")))
        lsFile = QStringLiteral("lightshow.json");
    QJsonObject lsDoc;
    if (lsFile.isEmpty() == false)
    {
        if (safeRelative(lsFile) == false)
            pkg.warnings << QStringLiteral("lightshow.json path rejected");
        else
        {
            lsDoc = parseJson(r.read(lsFile, &error), &error);
            if (lsDoc.isEmpty())
                pkg.warnings << QStringLiteral("lightshow.json unreadable: %1").arg(error);
            else if (lsDoc.value("format").toString() != QLatin1String(kLightshowFormat))
            {
                pkg.warnings << QStringLiteral("lightshow.json has an unknown format");
                lsDoc = QJsonObject();
            }
            else if (lsDoc.value("format_version").toInt(1) > kMaxFormatVersion)
            {
                pkg.warnings << QStringLiteral("lightshow.json version is newer than supported");
                lsDoc = QJsonObject();
            }
        }
    }

    // stable fallback id: hash of the stem checksums (identical audio -> same id)
    QString fallbackId;
    {
        const QJsonObject sums = manifest.value("checksums").toObject();
        QStringList keys = sums.keys();
        keys.sort();
        QCryptographicHash h(QCryptographicHash::Sha256);
        for (const QString &k : keys)
            h.addData(sums.value(k).toString().toUtf8());
        if (keys.isEmpty())
            h.addData(manifestTitle.toUtf8());
        fallbackId = QStringLiteral("smpkg:") + QString::fromLatin1(h.result().toHex().left(24));
    }

    if (lsDoc.isEmpty() == false)
    {
        pkg.hasLightshow = true;
        pkg.analyzerVersion = lsDoc.value("analyzer").toObject().value("version").toString();
        const QJsonObject trackObj = lsDoc.value("track").toObject();
        pkg.track = SourceRegistry::parseTrackInfo(trackObj);
        if (pkg.track.id.isEmpty())
            pkg.track.id = fallbackId;
        pkg.ids << pkg.track.id;
        for (const QJsonValue &v : trackObj.value("ids").toArray())
        {
            const QString id = v.toString().trimmed();
            if (id.isEmpty() == false && pkg.ids.contains(id) == false)
                pkg.ids << id;
        }
        if (pkg.ids.contains(fallbackId) == false)
            pkg.ids << fallbackId;

        QJsonObject an = lsDoc.value("analysis").toObject();
        an.insert("trackId", pkg.track.id);
        if (an.contains("tier") == false)
            an.insert("tier", ls.value("tier").toInt(3));
        pkg.analysis = SourceRegistry::parseAnalysis(an);
        pkg.analysis.trackId = pkg.track.id;

        const QJsonObject annObj = lsDoc.value("annotations").toObject();
        if (annObj.isEmpty() == false)
        {
            SourceRegistry::parseAnnotationsInto(pkg.analysis.annotations, annObj);
            pkg.analysis.annotations.hasAny = true;
        }
        if (pkg.track.title.isEmpty() == false)
            pkg.title = pkg.track.title;
        if (pkg.track.artist.isEmpty() == false)
            pkg.artist = pkg.track.artist;
    }
    else
    {
        // basic import from the manifest analysis: grid and key (T2)
        pkg.track.id = fallbackId;
        pkg.ids << fallbackId;
        pkg.analysis.trackId = fallbackId;
        const QJsonObject a = manifest.value("analysis").toObject();
        const double bpm = a.value("bpm").toDouble(0.0);
        if (bpm > 0)
        {
            pkg.analysis.tier = T2;
            pkg.analysis.grid.bpm = bpm;
            pkg.analysis.grid.firstBeatSec = a.value("beat_offset").toDouble(0.0);
            const QJsonArray ts = a.value("time_signature").toArray();
            pkg.analysis.grid.beatsPerBar = ts.isEmpty() ? 4 : qBound(2, ts.at(0).toInt(4), 12);
            pkg.analysis.grid.valid = true;
            const QJsonObject key = a.value("key").toObject();
            if (key.contains("tonic"))
            {
                const int tonic = ((key.value("tonic").toInt() % 12) + 12) % 12;
                const bool minor = key.value("mode").toString() == QLatin1String("minor");
                int mode = -1;
                pkg.analysis.key = SourceRegistry::toCamelot(
                            QString::fromLatin1(kKeyNames[tonic]) + (minor ? QStringLiteral("m") : QString()),
                            &mode);
                pkg.analysis.mode = minor ? 0 : 1;
            }
            if (a.value("edited").toBool() == false)
                pkg.warnings << QStringLiteral("beat grid not checked: downbeat may be off");
        }
        else
            pkg.warnings << QStringLiteral("no tempo analysis");
        pkg.warnings << QStringLiteral("no light show analysis: re-export with the light show analysis");
        pkg.track.title = pkg.title;
        pkg.track.artist = pkg.artist;
        pkg.track.durationSec = pkg.durationSec;
        pkg.track.bpm = bpm;
        pkg.track.key = pkg.analysis.key;
    }

    if (pkg.durationSec <= 0)
        pkg.durationSec = pkg.track.durationSec;
    if (pkg.track.durationSec <= 0)
        pkg.track.durationSec = pkg.durationSec;
    if (pkg.analysis.durationSec <= 0)
        pkg.analysis.durationSec = pkg.durationSec;
    pkg.track.path = pkg.path;
    pkg.track.hasAnalysis = pkg.analysis.tier >= T2;

    // ---------------------------------------------------------- mixdown
    const QJsonObject mix = ls.value("mix").toObject();
    const QString mixFile = mix.value("file").toString();
    if (mixFile.isEmpty() == false)
    {
        if (safeRelative(mixFile) && r.exists(mixFile))
        {
            pkg.mixFile = mixFile;
            pkg.mixCodec = mix.value("codec").toString();
            pkg.mixSampleRate = mix.value("sample_rate").toInt(0);
            if (pkg.isFolder == false)
            {
                const ZipArchive::Entry *e = r.zip.entry(r.root + mixFile);
                if (e != NULL && e->method != 0)
                    pkg.warnings << QStringLiteral("mixdown is compressed in the ZIP: slower to load");
            }
        }
        else
            pkg.warnings << QStringLiteral("mixdown %1 missing").arg(mixFile);
    }

    pkg.valid = true;
    return pkg;
}

QStringList SongPackage::collect(const QStringList &paths)
{
    QStringList out;
    for (const QString &p : paths)
    {
        const QFileInfo fi(p);
        if (fi.isFile())
        {
            if (fi.suffix().compare(QLatin1String("smpkg"), Qt::CaseInsensitive) == 0
                    || fi.fileName() == QLatin1String("manifest.json"))
                out << (fi.fileName() == QLatin1String("manifest.json") ? fi.absolutePath()
                                                                         : fi.absoluteFilePath());
            continue;
        }
        if (fi.isDir() == false)
            continue;
        QDir dir(fi.absoluteFilePath());
        if (dir.exists(QStringLiteral("manifest.json")))
        {
            out << dir.absolutePath();
            continue;
        }
        QStringList entries;
        const QFileInfoList list = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                                                     QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &e : list)
            entries << e.absoluteFilePath();
        out << collect(entries);
    }
    out.removeDuplicates();
    return out;
}

QString SongPackage::mixPath(const QString &cacheDir, QString *error) const
{
    if (hasMix() == false)
    {
        if (error) *error = QStringLiteral("package has no mixdown");
        return QString();
    }
    if (isFolder)
        return QDir(path).absoluteFilePath(mixFile);

    const QFileInfo fi(path);
    QCryptographicHash h(QCryptographicHash::Sha1);
    h.addData(fi.absoluteFilePath().toUtf8());
    h.addData(QByteArray::number(fi.size()));
    h.addData(QByteArray::number(fi.lastModified().toMSecsSinceEpoch()));
    h.addData(mixFile.toUtf8());
    const QString ext = QFileInfo(mixFile).suffix();
    QDir().mkpath(cacheDir);
    const QString target = QDir(cacheDir).absoluteFilePath(
                QString::fromLatin1(h.result().toHex().left(20)) + QLatin1Char('.') + ext);
    if (QFileInfo::exists(target))
        return target;

    ZipArchive zip;
    if (zip.open(path, error) == false)
        return QString();
    if (zip.extract(root + mixFile, target, error) == false)
        return QString();
    return target;
}

/*****************************************************************************
 * Comparing songs
 *****************************************************************************/

QString SongPackage::folded(const QString &text)
{
    static const QRegularExpression accents(QStringLiteral("[\\x{0300}-\\x{036f}]"));
    static const QRegularExpression other(QStringLiteral("[^\\p{L}\\p{N}]+"));
    QString out = text.toLower().normalized(QString::NormalizationForm_D);
    out.remove(accents);
    // apostrophes belong to the word: "don't" is "dont"
    out.remove(QLatin1Char('\''));
    out.remove(QChar(0x2019));
    out.replace(other, QStringLiteral(" "));
    return out.simplified();
}

QString SongPackage::baseTitle(const QString &title)
{
    static const QString words = QStringLiteral("remix|rmx|mix|edit|version|remaster|remastered|live|extended|radio|club|"
            "instrumental|acoustic|unplugged|bootleg|mashup|rework|vip|dub|flip|refix|original|demo|karaoke|cover|"
            "feat|ft|featuring|with|sped up|slowed|mono|stereo|deluxe");
    static const QRegularExpression brackets(QStringLiteral("[\\(\\[][^\\)\\]]*\\b(?:%1)\\b[^\\)\\]]*[\\)\\]]").arg(words),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tail(QStringLiteral("\\s[-\\x{2013}]\\s[^-\\x{2013}]*\\b(?:%1)\\b.*$").arg(QString(words).remove(QStringLiteral("|with"))),
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression guest(QStringLiteral("\\s(?:feat|ft|featuring)\\b.*$"),
                                          QRegularExpression::CaseInsensitiveOption);
    QString out = title;
    out.remove(brackets);
    out.remove(tail);
    out.remove(guest);
    const QString base = folded(out);
    return base.isEmpty() ? folded(title) : base;
}

SongPackage::Relation SongPackage::compare(const SongPackage &a, const SongPackage &b)
{
    for (const QString &id : a.ids)
        if (id.isEmpty() == false && b.ids.contains(id))
            return Same;
    const QString baseA = baseTitle(a.title), baseB = baseTitle(b.title);
    if (baseA.isEmpty() || baseA != baseB)
        return Different;

    const QStringList artistsA = TrackLibrary::nameTokens(a.artist, QString());
    const QStringList artistsB = TrackLibrary::nameTokens(b.artist, QString());
    const QString namesA = QLatin1Char(' ') + folded(a.artist + QLatin1Char(' ') + a.title) + QLatin1Char(' ');
    const QString namesB = QLatin1Char(' ') + folded(b.artist + QLatin1Char(' ') + b.title) + QLatin1Char(' ');
    bool shared = artistsA.isEmpty() || artistsB.isEmpty();
    for (const QString &name : artistsA)
        shared = shared || (name.size() > 2 && namesB.contains(QLatin1Char(' ') + name + QLatin1Char(' ')));
    for (const QString &name : artistsB)
        shared = shared || (name.size() > 2 && namesA.contains(QLatin1Char(' ') + name + QLatin1Char(' ')));
    // "Hello" by two different artists are two songs
    if (shared == false)
        return Different;

    // another file of the same recording: same full title and length
    const QStringList full = TrackLibrary::nameTokens(QString(), a.title), other = TrackLibrary::nameTokens(QString(), b.title);
    const bool lengths = a.durationSec > 0 && b.durationSec > 0 && qAbs(a.durationSec - b.durationSec) <= 2.5;
    const bool artists = QSet<QString>(artistsA.begin(), artistsA.end()) == QSet<QString>(artistsB.begin(), artistsB.end());
    if (lengths && artists && artistsA.isEmpty() == false && folded(a.title) == folded(b.title) && full == other)
        return Same;
    return Similar;
}

int SongPackage::compareAnalysis(const SongPackage &a, const SongPackage &b)
{
    // a song that cannot be played helps nobody, however new its analysis is
    if (a.valid != b.valid)
        return a.valid ? 1 : -1;
    if (a.hasMix() != b.hasMix())
        return a.hasMix() ? 1 : -1;
    if (a.hasLightshow != b.hasLightshow)
        return a.hasLightshow ? 1 : -1;
    // 4.14 is newer than 4.9
    const int version = QVersionNumber::compare(QVersionNumber::fromString(a.analyzerVersion).normalized(),
                                                QVersionNumber::fromString(b.analyzerVersion).normalized());
    if (version != 0)
        return version;
    return a.analysis.tier - b.analysis.tier;
}

/*****************************************************************************
 * TrackLibrary
 *****************************************************************************/

void TrackLibrary::clear()
{
    m_entries.clear();
}

void TrackLibrary::add(const SongPackage &pkg)
{
    if (pkg.valid == false)
        return;
    remove(pkg.path);
    m_entries.append(pkg);
}

void TrackLibrary::remove(const QString &packagePath)
{
    for (int i = m_entries.size() - 1; i >= 0; i--)
    {
        if (m_entries.at(i).path == packagePath)
            m_entries.removeAt(i);
    }
}

QStringList TrackLibrary::nameTokens(const QString &artist, const QString &title)
{
    static const QSet<QString> noise = { QStringLiteral("feat"), QStringLiteral("ft"),
                                         QStringLiteral("featuring"), QStringLiteral("official"),
                                         QStringLiteral("audio"), QStringLiteral("video"),
                                         QStringLiteral("and"), QStringLiteral("x") };
    QString text = (artist + QLatin1Char(' ') + title).toLower();
    // fold accents
    text = text.normalized(QString::NormalizationForm_D);
    text.remove(QRegularExpression(QStringLiteral("[\\x{0300}-\\x{036f}]")));
    text.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral(" "));
    QStringList tokens;
    for (const QString &t : text.split(QLatin1Char(' '), Qt::SkipEmptyParts))
    {
        if (noise.contains(t) == false && tokens.contains(t) == false)
            tokens << t;
    }
    return tokens;
}

const SongPackage *TrackLibrary::match(const QString &trackId, const TrackInfo &info) const
{
    if (trackId.isEmpty() == false)
    {
        for (const SongPackage &p : m_entries)
        {
            if (p.ids.contains(trackId))
                return &p;
        }
    }
    QString artist = info.artist, title = info.title;
    if (artist.isEmpty() && title.contains(QLatin1String(" - ")))
        splitTitle(info.title, artist, title);
    const QStringList live = nameTokens(artist, title);
    if (live.size() < 2)
        return NULL;
    const QSet<QString> liveSet(live.begin(), live.end());

    const SongPackage *best = NULL;
    double bestScore = 0.0;
    for (const SongPackage &p : m_entries)
    {
        const QStringList pt = nameTokens(p.artist, p.title);
        if (pt.isEmpty())
            continue;
        const QSet<QString> ps(pt.begin(), pt.end());
        const double inter = double(QSet<QString>(ps).intersect(liveSet).size());
        const double uni = double(QSet<QString>(ps).unite(liveSet).size());
        const double score = uni > 0 ? inter / uni : 0.0;
        if (score < 0.8)
            continue;
        const double d1 = info.durationSec, d2 = p.durationSec;
        if (d1 > 0 && d2 > 0 && qAbs(d1 - d2) > 2.5)
            continue;   // another version / edit of the song
        if (score > bestScore)
        {
            bestScore = score;
            best = &p;
        }
    }
    return best;
}

} // namespace MusicMode
