/*
  Q Light Controller Plus
  screenscene.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "screenscene.h"
#include "mmvisual.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QStringList>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

/*****************************************************************************
 * Displays
 *****************************************************************************/

DisplayIdentity DisplayIdentity::of(const QScreen *screen, int index)
{
    DisplayIdentity d;
    d.index = index;
    if (screen != NULL)
    {
        d.name = screen->name();
        d.manufacturer = screen->manufacturer();
        d.model = screen->model();
        d.serial = screen->serialNumber();
    }
    return d;
}

QList<DisplayIdentity> DisplayIdentity::connected()
{
    QList<DisplayIdentity> list;
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); i++)
        list << of(screens.at(i), i);
    return list;
}

QString DisplayIdentity::label() const
{
    QString text = model.isEmpty() ? name : (manufacturer.isEmpty() ? model : manufacturer + QLatin1Char(' ') + model);
    if (text.isEmpty() && index >= 0)
        text = QCoreApplication::translate("ScreenScene", "Display %1").arg(index + 1);
    return text;
}

int DisplayIdentity::find(const QList<DisplayIdentity> &displays) const
{
    if (isSet() == false)
        return -1;
    if (hasNames() == false)
    {
        for (int i = 0; i < displays.size(); i++)
            if (displays.at(i).index == index)
                return i;
        return -1;
    }
    int best = -1, bestScore = 0;
    for (int i = 0; i < displays.size(); i++)
    {
        const DisplayIdentity &d = displays.at(i);
        // another serial number is another display, even of the same model
        if (serial.isEmpty() == false && d.serial.isEmpty() == false && serial != d.serial)
            continue;
        // a port name alone (DISPLAY2) does not make another monitor the chosen one
        if (model.isEmpty() == false && d.model.isEmpty() == false && (model != d.model || manufacturer != d.manufacturer))
            continue;
        int score = 0;
        if (serial.isEmpty() == false && serial == d.serial)
            score += 100;
        if (model.isEmpty() == false && model == d.model && manufacturer == d.manufacturer)
            score += 40;
        if (name.isEmpty() == false && name == d.name)
            score += 20;
        // the same port only decides between two that look alike
        if (score > 0 && index == d.index)
            score += 1;
        if (score > bestScore)
        {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

/*****************************************************************************
 * One screen
 *****************************************************************************/

struct NameRow { const char *id; const char *text; };
static const NameRow kTypes[ScreenSurface::TypeCount] = {
    { "PROJECTION", QT_TRANSLATE_NOOP("ScreenScene", "Projection") },
    { "LED_WALL", QT_TRANSLATE_NOOP("ScreenScene", "LED wall") },
    { "TV", QT_TRANSLATE_NOOP("ScreenScene", "TV") },
    { "MAPPED", QT_TRANSLATE_NOOP("ScreenScene", "Mapped object") },
    { "DJ_MONITOR", QT_TRANSLATE_NOOP("ScreenScene", "DJ monitor") } };
static const NameRow kRoles[ScreenSurface::RoleCount] = {
    { "MAIN", QT_TRANSLATE_NOOP("ScreenScene", "Main picture") },
    { "EXTENSION", QT_TRANSLATE_NOOP("ScreenScene", "Side screen") },
    { "AMBIENT", QT_TRANSLATE_NOOP("ScreenScene", "Calm background") },
    { "ACCENT", QT_TRANSLATE_NOOP("ScreenScene", "Accents") },
    { "DJ_MONITOR", QT_TRANSLATE_NOOP("ScreenScene", "DJ monitor") } };

static int fromId(const NameRow *rows, int count, const QString &id)
{
    for (int i = 0; i < count; i++)
        if (id == QLatin1String(rows[i].id))
            return i;
    return 0;
}

QString ScreenSurface::typeId(int type) { return QLatin1String(kTypes[qBound(0, type, TypeCount - 1)].id); }
QString ScreenSurface::roleId(int role) { return QLatin1String(kRoles[qBound(0, role, RoleCount - 1)].id); }
int ScreenSurface::typeFromId(const QString &id) { return fromId(kTypes, TypeCount, id); }
int ScreenSurface::roleFromId(const QString &id) { return fromId(kRoles, RoleCount, id); }
QString ScreenSurface::typeName(int type)
{
    return QCoreApplication::translate("ScreenScene", kTypes[qBound(0, type, TypeCount - 1)].text);
}
QString ScreenSurface::roleName(int role)
{
    return QCoreApplication::translate("ScreenScene", kRoles[qBound(0, role, RoleCount - 1)].text);
}

static QPolygonF wholeSurface()
{
    return QPolygonF({ QPointF(0, 0), QPointF(1, 0), QPointF(1, 1), QPointF(0, 1) });
}

ScreenSurface::ScreenSurface()
    : id(0), type(Projection), role(Main), enabled(true), placed(true), pos(2.0f, 0.0f, 2.5f), width(3.2), height(1.8)
    , yaw(0), pitch(0), minDistance(2), maxDistance(12), pixelPitch(0), peakBrightness(1), blackLevel(0), ambientLight(0)
    , latencyMs(30), maxOutput(1), region(0, 0, 1, 1), corners(wholeSurface())
{
}

bool ScreenSurface::isWarped() const
{
    return corners.size() == 4 && corners != wholeSurface();
}

QQuaternion ScreenSurface::rotation() const
{
    return QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw))
            * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), float(pitch));
}

double ScreenSurface::outputLimit(double venueMax) const
{
    // panels light up the room themselves; a projector is limited by its picture
    const bool panel = type == LedWall || type == Tv;
    return qBound(0.0, panel ? qMin(maxOutput, venueMax) : maxOutput, 1.0);
}

static QString number(double v)
{
    return QString::number(v, 'g', 8);
}

static QString polygonText(const QPolygonF &polygon)
{
    QStringList parts;
    for (const QPointF &p : polygon)
        parts << number(p.x()) + QLatin1Char(',') + number(p.y());
    return parts.join(QLatin1Char(' '));
}

static QPolygonF polygonFrom(const QString &text)
{
    QPolygonF polygon;
    for (const QString &part : text.split(QLatin1Char(' '), Qt::SkipEmptyParts))
    {
        const QStringList xy = part.split(QLatin1Char(','));
        bool okX = false, okY = false;
        const QPointF p(xy.value(0).toDouble(&okX), xy.value(1).toDouble(&okY));
        if (xy.size() != 2 || okX == false || okY == false)
            return QPolygonF();
        polygon << QPointF(qBound(-1.0, p.x(), 2.0), qBound(-1.0, p.y(), 2.0));
    }
    return polygon;
}

bool ScreenSurface::saveXML(QXmlStreamWriter *doc) const
{
    doc->writeStartElement(KXMLQLCScreen);
    doc->writeAttribute("ID", QString::number(id));
    doc->writeAttribute("Name", name);
    doc->writeAttribute("Type", typeId(type));
    doc->writeAttribute("Role", roleId(role));
    doc->writeAttribute("Enabled", enabled ? "true" : "false");

    doc->writeStartElement("Place");
    doc->writeAttribute("Placed", placed ? "true" : "false");
    doc->writeAttribute("X", number(pos.x()));
    doc->writeAttribute("Y", number(pos.y()));
    doc->writeAttribute("Z", number(pos.z()));
    doc->writeAttribute("Width", number(width));
    doc->writeAttribute("Height", number(height));
    doc->writeAttribute("Yaw", number(yaw));
    doc->writeAttribute("Pitch", number(pitch));
    doc->writeEndElement();

    doc->writeStartElement("View");
    doc->writeAttribute("MinDistance", number(minDistance));
    doc->writeAttribute("MaxDistance", number(maxDistance));
    doc->writeAttribute("PixelPitch", number(pixelPitch));
    doc->writeAttribute("PeakBrightness", number(peakBrightness));
    doc->writeAttribute("BlackLevel", number(blackLevel));
    doc->writeAttribute("AmbientLight", number(ambientLight));
    doc->writeAttribute("LatencyMs", number(latencyMs));
    doc->writeAttribute("MaxOutput", number(maxOutput));
    doc->writeEndElement();

    doc->writeStartElement("Display");
    doc->writeAttribute("Index", QString::number(display.index));
    doc->writeAttribute("Name", display.name);
    doc->writeAttribute("Manufacturer", display.manufacturer);
    doc->writeAttribute("Model", display.model);
    doc->writeAttribute("Serial", display.serial);
    doc->writeAttribute("Region", polygonText(QPolygonF(QVector<QPointF>{ region.topLeft(), region.bottomRight() })));
    if (isWarped())
        doc->writeAttribute("Corners", polygonText(corners));
    doc->writeEndElement();

    for (const QPolygonF &face : faces)
        doc->writeTextElement("Face", polygonText(face));
    doc->writeEndElement();
    return true;
}

bool ScreenSurface::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCScreen)
        return false;
    *this = ScreenSurface();
    const QXmlStreamAttributes a = root.attributes();
    id = a.value("ID").toInt();
    name = a.value("Name").toString();
    type = typeFromId(a.value("Type").toString());
    role = roleFromId(a.value("Role").toString());
    enabled = a.value("Enabled") != QLatin1String("false");
    while (root.readNextStartElement())
    {
        const QXmlStreamAttributes b = root.attributes();
        // what is missing or makes no sense keeps its default
        auto value = [&b](const char *key, double fallback, double low, double high)
        {
            bool ok = false;
            const double v = b.value(QLatin1String(key)).toDouble(&ok);
            return ok && qIsFinite(v) ? qBound(low, v, high) : fallback;
        };
        if (root.name() == QLatin1String("Place"))
        {
            placed = b.value("Placed") != QLatin1String("false");
            pos = QVector3D(float(value("X", pos.x(), -100, 100)), float(value("Y", pos.y(), -100, 100)),
                            float(value("Z", pos.z(), -100, 100)));
            width = value("Width", width, 0.05, 100);
            height = value("Height", height, 0.05, 100);
            yaw = value("Yaw", yaw, -360, 360);
            pitch = value("Pitch", pitch, -90, 90);
        }
        else if (root.name() == QLatin1String("View"))
        {
            minDistance = value("MinDistance", minDistance, 0, 500);
            maxDistance = value("MaxDistance", maxDistance, 0.5, 500);
            pixelPitch = value("PixelPitch", pixelPitch, 0, 100);
            peakBrightness = value("PeakBrightness", peakBrightness, 0, 1);
            blackLevel = value("BlackLevel", blackLevel, 0, 1);
            ambientLight = value("AmbientLight", ambientLight, 0, 1);
            latencyMs = value("LatencyMs", latencyMs, 0, 500);
            maxOutput = value("MaxOutput", maxOutput, 0, 1);
        }
        else if (root.name() == QLatin1String("Display"))
        {
            display.index = int(value("Index", -1, -1, 63));
            display.name = b.value("Name").toString();
            display.manufacturer = b.value("Manufacturer").toString();
            display.model = b.value("Model").toString();
            display.serial = b.value("Serial").toString();
            const QPolygonF r = polygonFrom(b.value("Region").toString());
            const QRectF part = r.size() == 2 ? QRectF(r.at(0), r.at(1)) & QRectF(0, 0, 1, 1) : QRectF();
            if (part.width() > 0.001 && part.height() > 0.001)
                region = part;
            const QPolygonF c = polygonFrom(b.value("Corners").toString());
            if (c.size() == 4)
                corners = c;
        }
        else if (root.name() == QLatin1String("Face"))
        {
            const QPolygonF face = polygonFrom(root.readElementText());
            if (face.size() >= 3)
                faces << face;
            continue;
        }
        root.skipCurrentElement();
    }
    return true;
}

/*****************************************************************************
 * All screens of the workspace
 *****************************************************************************/

ScreenScene::ScreenScene(QObject *parent)
    : QObject(parent)
    , m_nextId(1)
    , m_enabled(false)
{
}

const ScreenSurface *ScreenScene::screen(int id) const
{
    for (const ScreenSurface &s : m_screens)
        if (s.id == id)
            return &s;
    return NULL;
}

int ScreenScene::add(ScreenSurface screen)
{
    if (screen.id > 0 && this->screen(screen.id) == NULL)
    {
        m_nextId = qMax(m_nextId, screen.id + 1);
    }
    else
    {
        screen.id = m_nextId++;
    }
    if (screen.name.isEmpty())
        screen.name = tr("Screen %1").arg(screen.id);
    m_screens << screen;
    emit changed(true);
    return screen.id;
}

void ScreenScene::remove(int id)
{
    for (int i = 0; i < m_screens.size(); i++)
    {
        if (m_screens.at(i).id != id)
            continue;
        m_screens.removeAt(i);
        emit changed(true);
        return;
    }
}

void ScreenScene::replace(const ScreenSurface &screen)
{
    for (ScreenSurface &s : m_screens)
    {
        if (s.id != screen.id)
            continue;
        s = screen;
        emit changed(true);
        return;
    }
}

void ScreenScene::setPosition(int id, const QVector3D &pos)
{
    const ScreenSurface *s = screen(id);
    if (s == NULL)
        return;
    ScreenSurface moved = *s;
    moved.pos = pos;
    moved.placed = true;
    replace(moved);
}

void ScreenScene::clear()
{
    m_screens.clear();
    m_nextId = 1;
    m_enabled = false;
    m_options = VisualOptions();
    emit changed(false);
    emit optionsChanged(false);
}

void ScreenScene::setEnabled(bool on)
{
    if (m_enabled == on)
        return;
    m_enabled = on;
    emit changed(true);
}

void ScreenScene::setOptions(const VisualOptions &options)
{
    if (options == m_options)
        return;
    m_options = options;
    emit optionsChanged(true);
}

static void saveOptions(QXmlStreamWriter *doc, const VisualOptions &o)
{
    auto flag = [](bool on) { return on ? QStringLiteral("true") : QStringLiteral("false"); };
    doc->writeStartElement("Visuals");
    doc->writeAttribute("Master", QString::number(o.master, 'f', 2));
    doc->writeAttribute("SafeMode", flag(o.safeMode));
    doc->writeAttribute("FollowBlackout", flag(o.followBlackout));
    doc->writeAttribute("StoppedCard", flag(o.stoppedCard));
    doc->writeAttribute("IdleCard", flag(o.idleCard));
    doc->writeAttribute("Night", MusicMode::visualNightName(o.night));
    doc->writeAttribute("Event", MusicMode::visualEventName(o.event));
    if (o.logo.isEmpty() == false)
        doc->writeAttribute("Logo", o.logo);
    // the unwanted ones: worlds of a later version are allowed
    QStringList without;
    for (int f = 0; f < MusicMode::SceneFamilyCount; f++)
        if ((o.families & MusicMode::sceneBit(f)) == 0)
            without << MusicMode::sceneFamilyName(f);
    if (without.isEmpty() == false)
        doc->writeAttribute("Without", without.join(' '));
    doc->writeEndElement();
}

static VisualOptions loadOptions(const QXmlStreamAttributes &a)
{
    VisualOptions o;
    auto flag = [&a](const char *name, bool def)
    {
        return a.hasAttribute(QLatin1String(name)) ? a.value(QLatin1String(name)) == QLatin1String("true") : def;
    };
    bool ok = false;
    const double master = a.value("Master").toDouble(&ok);
    if (ok)
        o.master = qBound(0.0, master, 1.0);
    o.safeMode = flag("SafeMode", o.safeMode);
    o.followBlackout = flag("FollowBlackout", o.followBlackout);
    o.stoppedCard = flag("StoppedCard", o.stoppedCard);
    o.idleCard = flag("IdleCard", o.idleCard);
    o.night = qMax(0, MusicMode::visualNightFromName(a.value("Night").toString()));
    o.event = qMax(0, MusicMode::visualEventFromName(a.value("Event").toString()));
    o.logo = a.value("Logo").toString();
    for (const QString &name : a.value("Without").toString().split(' ', Qt::SkipEmptyParts))
    {
        const int family = MusicMode::sceneFamilyFromName(name);
        if (family >= 0)
            o.families &= ~MusicMode::sceneBit(family);
    }
    return o;
}

bool ScreenScene::saveXML(QXmlStreamWriter *doc) const
{
    const bool plain = m_options == VisualOptions();
    if (m_screens.isEmpty() && plain)
        return true;
    doc->writeStartElement(KXMLQLCScreens);
    doc->writeAttribute("Enabled", m_enabled ? "true" : "false");
    for (const ScreenSurface &s : m_screens)
        s.saveXML(doc);
    if (plain == false)
        saveOptions(doc, m_options);
    doc->writeEndElement();
    return true;
}

bool ScreenScene::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCScreens)
    {
        root.skipCurrentElement();
        return false;
    }
    m_screens.clear();
    m_nextId = 1;
    m_enabled = root.attributes().value("Enabled") == QLatin1String("true");
    m_options = VisualOptions();
    while (root.readNextStartElement())
    {
        if (root.name() == QLatin1String("Visuals"))
        {
            m_options = loadOptions(root.attributes());
            root.skipCurrentElement();
            continue;
        }
        ScreenSurface s;
        if (s.loadXML(root) == false)
        {
            root.skipCurrentElement();
            continue;
        }
        if (s.id <= 0 || screen(s.id) != NULL)
            s.id = m_nextId;
        m_nextId = qMax(m_nextId, s.id + 1);
        m_screens << s;
    }
    emit optionsChanged(false);
    emit changed(false);
    return true;
}
