/*
  Q Light Controller Plus
  screenscene.h

  The screens of the room that show the Music Mode visuals: projections, LED
  walls, TVs, mapped objects and the monitor of the DJ. Each one has a place
  in the world of the 3D preview, a display that feeds it and the part of that
  display it uses. They belong to the workspace, not to a preset.

  Licensed under the Apache License, Version 2.0
*/

#ifndef SCREENSCENE_H
#define SCREENSCENE_H

#include <QList>
#include <QObject>
#include <QPolygonF>
#include <QQuaternion>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVector3D>

class QScreen;
class QXmlStreamReader;
class QXmlStreamWriter;

#define KXMLQLCScreens  QStringLiteral("Screens")
#define KXMLQLCScreen   QStringLiteral("Screen")

/** Which physical display feeds a screen. Its number changes when displays are
 *  plugged in again, so it only counts when nothing else is known. */
struct DisplayIdentity
{
    QString name, manufacturer, model, serial;
    int index = -1;

    bool isSet() const { return index >= 0 || hasNames(); }
    bool hasNames() const { return name.isEmpty() == false || model.isEmpty() == false || serial.isEmpty() == false; }
    QString label() const;
    static DisplayIdentity of(const QScreen *screen, int index);
    static QList<DisplayIdentity> connected();
    /** Place of this display in \a displays, -1 = not connected. */
    int find(const QList<DisplayIdentity> &displays) const;
};

struct ScreenSurface
{
    enum Type { Projection = 0, LedWall, Tv, Mapped, DjMonitor, TypeCount };
    enum Role { Main = 0, Extension, Ambient, Accent, Monitor, RoleCount };

    ScreenSurface();

    int id;
    QString name;
    int type, role;
    bool enabled;
    // place in the room (metres, world of Stage Geometry). Not placed = layout level L0.
    bool placed;
    QVector3D pos;              //!< middle
    double width, height;
    double yaw, pitch;          //!< the way it faces, like a fixture: 0 = +y, pitch 90 = up
    // what the audience sees
    double minDistance, maxDistance;
    double pixelPitch;          //!< LED walls, mm (0 = unknown)
    double peakBrightness, blackLevel, ambientLight;    //!< 0..1, estimated in the room
    double latencyMs;
    double maxOutput;           //!< 0..1
    // display
    DisplayIdentity display;
    QRectF region;              //!< part of the display, 0..1
    QPolygonF corners;          //!< four corners inside the region (0..1), clockwise from the top left: keystone
    QList<QPolygonF> faces;     //!< mapped objects: only these parts light up (0..1 of the surface)

    bool isWarped() const;
    QQuaternion rotation() const;
    /** Limit of the panel in a dark room, with the profile of the venue. */
    double outputLimit(double venueMax) const;

    static QString typeId(int type);
    static QString typeName(int type);
    static int typeFromId(const QString &id);
    static QString roleId(int role);
    static QString roleName(int role);
    static int roleFromId(const QString &id);

    bool saveXML(QXmlStreamWriter *doc) const;
    bool loadXML(QXmlStreamReader &root);
};

/** What the user wants from the visuals. Stored in the workspace with the screens. */
struct VisualOptions
{
    quint64 families = ~quint64(0);     //!< mask of MusicMode::SceneFamily: worlds that may be shown
    double master = 1.0;                //!< brightness, 0..1
    bool safeMode = false;              //!< no flashes, calm camera, darker
    bool followBlackout = true;         //!< the blackout of the lights also darkens the screens
    bool stoppedCard = false;           //!< music stopped: idle picture instead of black
    bool idleCard = true;               //!< no music at all: idle picture instead of black
    int night = 0;                      //!< MusicMode::VisualSettings::Night: part of the evening
    int event = 0;                      //!< MusicMode::VisualSettings::Event
    QString logo;                       //!< picture file as in the workspace (Doc::normalizeComponentPath), empty = none

    bool operator==(const VisualOptions &o) const
    {
        return families == o.families && master == o.master && safeMode == o.safeMode && followBlackout == o.followBlackout
                && stoppedCard == o.stoppedCard && idleCard == o.idleCard && night == o.night && event == o.event && logo == o.logo;
    }
};

class ScreenScene final : public QObject
{
    Q_OBJECT

public:
    explicit ScreenScene(QObject *parent = NULL);

    const QList<ScreenSurface> &screens() const { return m_screens; }
    const ScreenSurface *screen(int id) const;
    /** Returns the id of the new screen. */
    int add(ScreenSurface screen);
    void remove(int id);
    void replace(const ScreenSurface &screen);
    void setPosition(int id, const QVector3D &pos);
    void clear();

    /** The switch for all windows. Off by default. */
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool on);

    const VisualOptions &options() const { return m_options; }
    void setOptions(const VisualOptions &options);

    bool saveXML(QXmlStreamWriter *doc) const;
    bool loadXML(QXmlStreamReader &root);

signals:
    void optionsChanged(bool edited);
    /** \a edited: by the user, the workspace has to be saved. */
    void changed(bool edited);

private:
    QList<ScreenSurface> m_screens;
    int m_nextId;
    bool m_enabled;
    VisualOptions m_options;
};

#endif // SCREENSCENE_H
