/*
  Q Light Controller Plus
  mmflash.h

  Music Mode: one list of large-area flashes for the lights and the screens.
  Light and image fill the view together, so the flash limit counts both.

  Rules:
  - The lights come first: they only have to respect what is in the list.
  - A screen never flashes on its own. It may join a flash of the lights that
    happens in the same moment, and both count as one. A screen that needs
    time to show a picture announces its flash shortly before a planned hit
    of the lights; the light flash then takes the announced place.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMFLASH_H
#define MMFLASH_H

#include <QList>
#include <QtGlobal>

namespace MusicMode
{

enum FlashSource { FlashLights = 1, FlashScreens = 2 };

struct Flash
{
    Flash() : ms(0), sources(0), red(false) { }
    Flash(qint64 t, int s, bool r) : ms(t), sources(s), red(r) { }
    qint64 ms;
    int sources;        //!< mask of FlashSource
    bool red;           //!< saturated red: never more than 3 per second
};

class FlashLedger
{
public:
    FlashLedger();

    /** Two flashes this close to each other are seen as one: a frame of the lights. */
    static const int kTogetherMs = 40;
    /** A screen may announce its flash this long before the lights at most. */
    static const int kAnnounceMs = 400;

    void clear();
    /** Forget what the lights did (the rig is set up anew). */
    void clearLights();

    /** The lights want to flash now. False: the limit is reached. */
    bool addLights(qint64 nowMs, bool red, double capHz);
    /** The screens want to flash at \a whenMs. \a lightsPlanned: the lights
     *  have a planned hit in that moment. False: use a form without a flash. */
    bool addScreens(qint64 whenMs, qint64 nowMs, bool red, double capHz, bool lightsPlanned);

    /** Flashes of the last second, the announced ones included. */
    int lastSecond(qint64 nowMs) const;
    /** Flashes of the last seconds, oldest first (for the log and the monitor). */
    const QList<Flash> &recent() const { return m_flashes; }
    /** Requests of the screens that had to do without a flash. */
    int refusedScreens() const { return m_refused; }

    /** Longest run of screen flashes, then a pause of the same length (0 = no limit). */
    void setSequenceLimit(int ms) { m_sequenceMs = ms; }

private:
    void prune(qint64 nowMs);
    static int allowed(double capHz, bool red);
    bool screensPause(qint64 whenMs);
    void noteScreens(qint64 whenMs);

    QList<Flash> m_flashes;
    int m_refused;
    int m_sequenceMs;
    qint64 m_runStartMs, m_runEndMs;    //!< the running or last series on the screens, -1 = none
    qint64 m_pauseUntilMs;
};

} // namespace MusicMode

#endif // MMFLASH_H
