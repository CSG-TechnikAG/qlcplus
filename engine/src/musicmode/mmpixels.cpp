/*
  Q Light Controller Plus
  mmpixels.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmpixels.h"

#include <cmath>

#include "mmtypes.h"

namespace MusicMode
{

QString pixelShowName(int show)
{
    static const char *names[] = { "NONE", "AURORA", "GRADIENT", "BREATH", "TWINKLE", "SWELL", "WEAVE", "WIPE", "CURTAIN",
                                   "COMET", "CROSSING", "SCANNER", "BLOCKS", "THEATRE", "RIPPLE", "METER", "STEMS", "STACK",
                                   "PISTON", "STEPS", "BURST", "METEORS", "WARP", "GLITCH", "DISSOLVE", "FIRE", "RAINBOW",
                                   "NOTES", "CANDLES", "DUET", "TIDE",
                                   "RISE", "SWARM", "P_FADE", "P_SINE", "P_ORBIT", "P_SEESAW", "P_CHECKER", "P_TURN", "P_ZIGZAG",
                                   "P_DIAGONAL", "P_RAIN", "P_HEART", "P_DRUMS", "P_COLUMNS", "P_PINCH" };
    return show >= 0 && show < ShowCount ? QString::fromLatin1(names[show]) : QString();
}

double pixelShowMinSec(int show)
{
    switch (show)
    {
    case ShowBlocks: return 0.22;
    case ShowTheatre: return 0.09;
    case ShowGlitch: return 0.20;
    case ShowComet: case ShowCrossing: case ShowPiston: case ShowWarp: case ShowMeteors: return 0.45;
    case ShowWipe: case ShowCurtain: case ShowDissolve: return 0.7;
    case ShowSteps: case ShowStack: return 1.4;
    case PanelSeesaw: case PanelChecker: case PanelTurn: return 0.22;
    case PanelOrbit: case PanelZigzag: case PanelDiagonal: case PanelRain: return 0.6;
    case PanelPinch: return 0.9;
    default: return 0.35;
    }
}

namespace
{

double noise(quint32 seed, int a, int b = 0)
{
    return hashUnit(hashMix(hashMix(seed, quint32(a + 4096)), quint32(b + 4096)));
}

/** Smooth noise along v. */
double flow(quint32 seed, double v, int row)
{
    const int k = int(std::floor(v));
    return lerp(noise(seed, k, row), noise(seed, k + 1, row), smooth01(v - k));
}

double bump(double distance, double width)
{
    return std::exp(-distance * distance / (width * width));
}

/** 1 inside, 0 outside, soft over \a px. */
double inside(double depth, double px)
{
    return clamp01(0.5 + depth / px);
}

/** Head of a comet at 0, its tail behind it up to \a length. */
double comet(double behind, double length, double px)
{
    if (behind < 0.0)
        return clamp01(1.0 + behind / px);
    return behind < length ? (1.0 - behind / length) * (1.0 - behind / length) : 0.0;
}

double easeOut(double t)
{
    t = 1.0 - clamp01(t);
    return 1.0 - t * t * t;
}

void add(PixelLight &light, double level, double colour, double white)
{
    if (level <= light.level)
        return;
    light.level = level;
    light.colour = colour;
    light.white = white;
}

/** Place on the way around the edge, clockwise from the top left: 0..1. */
double around(double x, double y, int cells, int lines)
{
    const int column = qBound(0, int(x * cells), cells - 1);
    if (lines == 2)
        return (y > 0.5 ? column : 2 * cells - 1 - column) / (2.0 * cells);
    return frac(0.5 + std::atan2(0.5 - y, 0.5 - x) / (2.0 * M_PI));
}

} // namespace

PixelLight pixelShow(const PixelCard &card, const PixelPlace &place, const PixelMusic &music)
{
    PixelLight out;
    const int cells = card.mirror ? qMax(1, place.cells / 2) : qMax(1, place.cells);
    double x = clamp01(place.x);
    const double middle = qAbs(2.0 * x - 1.0);     // 0 in the middle, 1 at the ends
    if (card.mirror)
        x = middle;
    if (card.reverse)
        x = 1.0 - x;
    const double px = 1.5 / cells;                  // soft edge
    const double pxm = 3.0 / qMax(2, place.cells);  // the same in units of `middle`
    const int cell = qMin(cells - 1, int(x * cells));
    const int row = place.line;
    const bool odd = (row & 1) == 1;                // lines of a matrix answer each other

    const double beat = music.beat - card.origin;
    const double run = beat / qMax(0.05, card.beats);
    const int cycle = int(std::floor(run));
    const double ph = run - cycle;
    const double kick = std::exp(-2.5 * qMax(0.0, music.kick));
    const quint32 seed = card.seed;

    out.level = 0.0;
    switch (card.type)
    {
    case ShowAurora:
    {
        const double a = std::sin(2.0 * M_PI * (1.3 * x + run + 0.15 * row) + 6.0 * noise(seed, 1));
        const double b = std::sin(2.0 * M_PI * (2.1 * x - 0.7 * run - 0.1 * row) + 6.0 * noise(seed, 2));
        out.level = 0.30 + 0.70 * smooth01(0.5 + 0.27 * (a + b));
        out.colour = 1.0 + std::sin(2.0 * M_PI * (0.8 * x - 0.37 * run) + 6.0 * noise(seed, 3));
        break;
    }
    case ShowGradient:
        out.colour = 2.0 * qAbs(2.0 * frac(0.5 * x + 0.5 * run + 0.1 * place.y) - 1.0);
        out.level = 0.80 + 0.20 * std::sin(2.0 * M_PI * (x - run));
        break;
    case ShowBreath:
    {
        const double open = 0.5 - 0.5 * std::cos(2.0 * M_PI * run);
        const double edge = 0.12 + 1.0 * open;
        out.level = 0.15 + 0.85 * smooth01((edge - middle) / 0.35 + 0.4) * (0.55 + 0.45 * open);
        out.colour = clamp01(middle / qMax(0.2, edge)) * (odd ? 2.0 : 1.0);
        break;
    }
    case ShowTwinkle:
    {
        out.level = 0.14;
        const double length = 0.6 + 0.8 * noise(seed, cell, row);
        const double own = run / length + noise(seed, cell + 1000, row);
        const int k = int(std::floor(own));
        if (noise(seed + 7, cell * 131 + k, row) < 0.25 + 0.45 * card.density)
        {
            const double glow = std::sin(M_PI * (own - k));
            out.level += 0.86 * glow * glow * glow;
            out.white = 0.6 * clamp01(glow - 0.8) / 0.2;
        }
        out.colour = 2.0 * noise(seed + 9, cell * 17 + k, row);
        break;
    }
    case ShowSwell:
    {
        const double w = 0.5 + 0.5 * std::sin(2.0 * M_PI * (1.5 * x - run + 0.12 * row));
        const double far = 0.5 + 0.5 * std::sin(2.0 * M_PI * (0.6 * x - 0.4 * run));
        out.level = 0.22 + 0.78 * w * w * (0.6 + 0.4 * far);
        out.colour = 2.0 * far * (1.0 - 0.5 * w);
        out.white = 0.5 * smooth01((w * far - 0.85) / 0.15);
        break;
    }
    case ShowWeave:
        out.level = 0.10;
        for (int k = 0; k < 3; k++)
        {
            const double at = 0.5 + 0.46 * std::sin(2.0 * M_PI * (run * (k == 2 ? 0.5 : 1.0) + k / 3.0 + 0.08 * row));
            const double v = bump(x - at, 0.10 + 0.04 * card.density);
            add(out, 0.10 + 0.90 * v, k, 0.0);
        }
        break;
    case ShowWipe:
    case ShowCurtain:
    {
        // the edge runs during three quarters of the cycle, then the colour stands
        double at = x;
        if (card.type == ShowCurtain)
            at = (cycle & 1) ? 1.0 - middle : middle;
        else if ((cycle & 1) != 0 && card.density < 0.5)
            at = 1.0 - x;                           // back from the other side
        const double soft = card.type == ShowCurtain ? pxm : px;
        const double edge = smooth01(ph / 0.75) * (1.0 + 4.0 * soft) - 2.0 * soft;
        const int now = ((cycle % 3) + 3) % 3, old = (now + 2) % 3;
        const double lit = inside(edge - at, soft);
        // with real darkness every third colour is black: the light opens and closes
        const double on = card.black > 0.15 && now == 2 ? 0.0 : 0.92, before = card.black > 0.15 && old == 2 ? 0.0 : 0.55;
        out.level = lerp(before, on, lit);
        out.colour = lit > 0.5 ? now : old;
        const double tip = ph < 0.75 ? bump(edge - at, 2.0 * soft) : 0.0;
        out.level = qMax(out.level, tip);
        out.white = tip;
        break;
    }
    case ShowComet:
    {
        const int count = card.density > 0.6 ? 3 : (card.density > 0.3 ? 2 : 1);
        const double at = odd ? 1.0 - x : x;
        const double length = count == 1 ? 0.45 : 0.75 / count;
        out.level = 0.07;
        for (int k = 0; k < count; k++)
        {
            const double head = frac(run + double(k) / count) * (1.0 + length);
            const double behind = head - at;
            add(out, 0.07 + 0.93 * comet(behind, length, px), 1.4 * clamp01(behind / length) + (count > 1 ? 0.6 * (k % 2) : 0.0),
                bump(behind, 1.5 * px));
        }
        break;
    }
    case ShowCrossing:
    {
        const double length = 0.35;
        const double head = ph * (1.0 + length);
        out.level = 0.07;
        add(out, comet(head - x, length, px), 0.0, 0.8 * bump(head - x, 1.5 * px));
        add(out, comet(head - (1.0 - x), length, px), 1.0, 0.8 * bump(head - (1.0 - x), 1.5 * px));
        // the meeting in the middle
        const double since = (head - 0.5) / (1.0 + length) * card.beats;
        if (since >= 0.0 && since < 1.0)
        {
            const double flash = std::exp(-4.0 * since) * bump(middle, 0.08 + 0.9 * since);
            add(out, flash, 2.0, flash);
        }
        break;
    }
    case ShowScanner:
    {
        out.level = 0.10;
        out.colour = 1.0;
        for (int k = 0; k < 7; k++)
        {
            const double at = 0.5 - 0.5 * std::cos(M_PI * (run - 0.035 * k)) ;
            const double v = bump((odd ? 1.0 - x : x) - at, qMax(0.07, 0.8 / cells)) * std::pow(0.72, k);
            add(out, 0.10 + 0.90 * v, 0.15 * k, k == 0 ? 0.7 * v * v : 0.0);
        }
        break;
    }
    case ShowBlocks:
    {
        const int blocks = cells >= 48 ? (card.density > 0.5 ? 12 : 8) : (cells >= 12 ? 4 : 2);
        const bool on = ((int(x * blocks) + cycle + row) & 1) == 0;
        out.level = on ? 1.0 - 0.25 * ph : (card.black > 0.15 ? 0.0 : 0.42);
        out.colour = on ? 0.0 : 1.0;
        out.white = on ? 0.45 * std::exp(-8.0 * ph) : 0.0;
        break;
    }
    case ShowTheatre:
    {
        const int size = qMax(1, cells / 24);
        const int at = ((cell / size - cycle + row) % 4 + 4) % 4;
        out.level = at == 0 ? 1.0 : (at == 3 ? 0.35 * std::exp(-3.0 * ph) + 0.12 : 0.12);
        out.colour = at == 0 ? 0.0 : 1.0;
        out.white = at == 0 ? 0.35 : 0.0;
        break;
    }
    case ShowRipple:
    {
        out.level = 0.10 + 0.10 * kick;
        out.colour = 2.0;
        for (int k = 0; k < music.kicks.size() && k < 4; k++)
        {
            const double t = music.beat - music.kicks.at(k);
            if (t < 0.0 || t > 1.5 * card.beats)
                continue;
            // from the middle, or from another place every time
            const double from = card.density > 0.5 ? 0.1 + 0.8 * noise(seed, int(std::lround(music.kicks.at(k) * 4.0)), row) : 0.5;
            const double ring = t / card.beats * (card.density > 0.5 ? 1.0 : 0.8);
            const double v = bump(qAbs(x - from) - ring, qMax(0.035, 0.8 / cells) + 0.04 * t) * std::exp(-0.6 * t);
            add(out, 0.10 + 0.90 * v, 0.0, 0.8 * std::exp(-4.0 * t));
        }
        for (int k = 0; k < music.snares.size() && k < 2; k++)
        {
            const double t = music.beat - music.snares.at(k);
            if (t < 0.0 || t > card.beats)
                continue;
            const double v = bump((1.0 - middle) - 1.2 * t / card.beats, 0.08 + 0.06 * t) * std::exp(-1.2 * t);
            add(out, 0.10 + 0.90 * v, 1.0, 0.0);
        }
        break;
    }
    case ShowMeter:
    {
        const double height = clamp01(0.08 + 0.36 * music.level + 0.74 * kick * (0.4 + 0.6 * music.energy));
        if (place.lines >= 4)
        {
            // a matrix has room for real columns
            const double band = flow(seed, 9.0 * x + 0.5 * beat, 0);
            const double up = clamp01(height * (0.45 + 0.75 * band));
            out.level = place.y <= up ? 1.0 : 0.06;
            out.colour = 2.0 * place.y;
            break;
        }
        out.level = 0.06 + 0.94 * inside(height - middle, pxm) * (0.60 + 0.40 * kick);
        out.colour = 2.0 * middle;
        // the peak hangs on for a moment
        const double peak = clamp01(0.98 - 0.30 * qMax(0.0, music.kick - 0.25));
        const double v = music.kick < 2.0 && place.cells >= 16 ? bump(middle - qMax(height, peak * (0.55 + 0.45 * music.energy)), pxm) : 0.0;
        if (v > out.level || v > 0.5)
        {
            out.level = qMax(out.level, v);
            out.white = v;
        }
        break;
    }
    case ShowStems:
    {
        // kick | bass | melody | hats, mirrored on wide rows
        const bool wide = place.cells >= 48;
        const double at = wide ? 1.0 - middle : x;
        const int zone = qMin(3, int(at * 4.0));
        const double local = qAbs(2.0 * frac(at * 4.0) - 1.0);
        const double snare = std::exp(-3.0 * qMax(0.0, music.snare)), hat = std::exp(-6.0 * qMax(0.0, music.hat));
        const double levels[] = { qMax(0.7 * hat, snare), qMax(0.0, music.melody), music.bass, kick };
        const double v = clamp01(0.12 + 0.95 * levels[zone]);
        out.level = 0.08 + 0.92 * inside(v - local, 8.0 / qMax(8, place.cells)) * (0.55 + 0.45 * v);
        const double colours[] = { 1.0, 2.0, 1.0, 0.0 };
        out.colour = colours[zone];
        out.white = zone == 0 ? 0.7 * hat : 0.5 * smooth01((v - 0.85) / 0.15) * (1.0 - local);
        break;
    }
    case ShowStack:
    {
        const int blocks = cells >= 24 ? 8 : 4;
        const double steps = ph * blocks;
        const int done = int(steps);
        const int own = int(x * blocks);
        out.level = 0.06;
        if (own < done)
        {
            out.level = 0.85;
            out.colour = own & 1;
            if (own == done - 1)
                out.white = 0.6 * std::exp(-6.0 * (steps - done));
        }
        else
        {
            // the next block falls from the far end into its place
            const double fall = steps - done;
            const double at = lerp(1.0 + 1.0 / blocks, double(done) / blocks, fall * fall);
            const double v = inside(x - at, px) * inside(at + 1.0 / blocks - x, px);
            add(out, v, done & 1, 0.3 * v);
            // what was there before breaks away
            if (done == 0)
                add(out, 0.85 * inside(noise(seed, cell, cycle) - 1.3 * fall, 0.3), own & 1, 0.0);
        }
        break;
    }
    case ShowPiston:
    {
        const double out01 = easeOut(1.3 * ph);
        const double width = -0.10 + 1.15 * ((cycle & 1) ? 1.0 - out01 : out01);
        const double at = odd ? 1.0 - middle : middle;
        const double lit = inside(width - at, pxm);
        out.level = lerp(card.black > 0.15 ? 0.0 : 0.28, 0.95, lit);
        out.colour = lit > 0.5 ? 0.0 : 1.0;
        const double tip = bump(width - at, 2.0 * pxm) * (1.0 - ph);
        out.level = qMax(out.level, tip);
        out.white = tip;
        break;
    }
    case ShowSteps:
    {
        const double steps = ph * 4.0;
        const int now = int(steps), own = qMin(3, int(x * 4.0));
        out.level = 0.08;
        if (own <= now)
        {
            const double since = steps - own;
            out.level = 0.62 + 0.38 * std::exp(-2.5 * since);
            out.colour = own & 1;
            out.white = 0.9 * std::exp(-5.0 * since);
            if (now == 3)
                out.level = qMax(out.level, 1.0 - 0.3 * (steps - 3.0));
        }
        break;
    }
    case ShowBurst:
    {
        out.level = 0.07;
        out.colour = 1.0;
        for (int k = 0; k < music.kicks.size() && k < 2; k++)
        {
            const double t = music.beat - music.kicks.at(k);
            if (t < 0.0 || t > 2.0)
                continue;
            const double front = 1.15 * easeOut(1.4 * t);
            if (middle > front + pxm)
                continue;
            const double v = inside(front - middle, pxm) * std::exp(-1.35 * t) * (1.0 - 0.35 * clamp01(front - middle));
            const int beatNo = int(std::lround(music.kicks.at(k) - card.origin));
            add(out, v, (beatNo & 1) ? 1.0 : 0.0, qMax(std::exp(-7.0 * t), bump(front - middle, 2.0 * pxm) * std::exp(-2.0 * t)));
        }
        break;
    }
    case ShowMeteors:
    {
        const int count = 4 + int(5.0 * card.density);
        out.level = 0.06;
        for (int k = 0; k < count; k++)
        {
            if (place.lines > 1 && k % place.lines != row)
                continue;
            const double own = run * (0.6 + 0.8 * noise(seed, k, 1)) + noise(seed, k, 2);
            const int turn = int(std::floor(own));
            const double length = 0.10 + 0.16 * noise(seed, k, turn);
            const double head = (own - turn) * (1.0 + length);
            const bool back = card.density > 0.6 && (k & 1);
            const double behind = head - (back ? 1.0 - x : x);
            add(out, comet(behind, length, px) * (0.7 + 0.3 * noise(seed, k, turn + 50)), k % 3, bump(behind, 1.3 * px));
        }
        break;
    }
    case ShowWarp:
    {
        const int streaks = 6 + int(8.0 * card.density);
        const int side = place.x < 0.5 ? 0 : 1;
        out.level = 0.05 + 0.5 * bump(middle, 0.06) * (0.4 + 0.6 * kick);
        for (int k = 0; k < streaks; k++)
        {
            if ((k & 1) != side)
                continue;
            const double own = run + noise(seed, k, row);
            const double t = own - std::floor(own);
            const double head = 1.25 * t * t;           // faster and longer towards the ends
            const double length = 0.04 + 0.30 * t;
            add(out, comet(head - middle, length, pxm) * clamp01(0.35 + 1.2 * t), k % 3, 0.8 * bump(head - middle, 1.5 * pxm));
        }
        break;
    }
    case ShowGlitch:
    {
        // the pattern repeats every eight steps: it grooves instead of flickering
        const int blocks = cells >= 48 ? 12 : (cells >= 12 ? 6 : 3);
        const int step = ((cycle % 8) + 8) % 8;
        const int bar = int(std::floor(run / 16.0));
        const double h = noise(seed + quint32(bar & 0xff), int(x * blocks) + 64 * row, step);
        const bool on = h < 0.30 + 0.25 * card.density;
        out.level = on ? 1.0 - 0.3 * ph : 0.06;
        out.colour = int(97.0 * h) % 3;
        out.white = on && h < 0.07 ? 1.0 : 0.0;
        break;
    }
    case ShowDissolve:
    {
        const double order = 0.12 + 0.88 * noise(seed, cell + 128 * row, cycle);
        const double left = order - ph;
        out.level = 0.06 + 0.94 * inside(left, 0.10);
        out.colour = cycle & 1;
        // an LED sparkles before it goes out
        out.white = left > -0.05 && left < 0.10 ? 0.8 : 0.6 * std::exp(-10.0 * ph);
        break;
    }
    case ShowFire:
    {
        const double t = 1.7 * run;
        double heat = 0.55 * flow(seed, 9.0 * x + 0.8 * t, int(std::floor(t)) & 1)
                + 0.45 * flow(seed + 3, 21.0 * x - 2.1 * t, 0);
        heat = clamp01(heat * (0.75 + 0.35 * music.energy) + 0.35 * kick);
        if (place.lines > 1)
            heat *= clamp01(1.35 - place.y * (1.1 - 0.5 * kick));
        out.level = 0.10 + 0.90 * heat * heat;
        out.colour = 2.0 * clamp01(1.25 * heat - 0.15);
        out.white = 0.6 * smooth01((heat - 0.88) / 0.12);
        break;
    }
    case ShowNotes:
    {
        out.level = 0.10;
        const double width = place.cells >= 48 ? 0.085 : 0.13;
        QVector<PixelMusic::Note> notes = music.notes;
        if (notes.isEmpty())
        {
            // no melody known: one note per beat
            for (int k = 0; k < 3; k++)
                notes << PixelMusic::Note{ frac(beat) + k, noise(seed, int(std::floor(beat)) - k), 1.0, 0.6 };
        }
        for (const PixelMusic::Note &note : notes)
        {
            const double ring = std::exp(-note.since / qMax(0.35, 1.1 * note.length));
            if (ring < 0.03)
                continue;
            // wide rows show every note twice, mirrored
            const double at = place.cells >= 48 ? 0.5 + 0.47 * note.place : 0.08 + 0.84 * note.place;
            const double reach = width * (1.0 + 0.6 * (1.0 - ring));
            double v = bump(x - at, reach);
            if (place.cells >= 48)
                v = qMax(v, bump(x - (1.0 - at), reach));
            add(out, (0.10 + 0.90 * v) * (0.15 + 0.85 * ring * (0.6 + 0.4 * note.strength)), 2.0 * note.place, 0.5 * v * smooth01((ring - 0.7) / 0.3));
        }
        break;
    }
    case ShowCandles:
    {
        const double spots = qMax(3.0, place.cells / 9.0);
        const double at = x * spots + 0.10 * run;      // they wander very slowly
        const int k = int(std::floor(at));
        const double local = qAbs(2.0 * frac(at) - 1.0);
        const double flicker = 0.62 + 0.38 * flow(seed + quint32(k) * 13u, 2.2 * run + 5.0 * k, row);
        out.level = 0.06 + 0.86 * flicker * (1.0 - smooth01((local - 0.25) / 0.65));
        out.colour = (k % 3 == 0 ? 1.0 : 0.0) + 0.3 * (1.0 - flicker);
        break;
    }
    case ShowDuet:
    {
        const bool left = x < 0.5;
        const double v = 0.5 + (left ? 0.5 : -0.5) * std::sin(2.0 * M_PI * run);
        const double inner = 1.0 - 2.0 * middle * (1.0 - v) * 0.5;
        out.level = (0.10 + 0.90 * smooth01(v)) * clamp01(inner);
        out.colour = left ? 0.0 : 1.0;
        break;
    }
    case ShowTide:
    {
        const double high = 0.12 + 0.85 * clamp01(music.bass * 0.7 + 0.45 * kick);
        const double edge = middle - (1.0 - 1.1 * high);
        out.level = 0.08 + 0.92 * smooth01(edge / 0.16 + 0.5) * (0.55 + 0.45 * high);
        out.colour = clamp01(1.0 - middle);
        out.white = 0.35 * (1.0 - smooth01(qAbs(edge) / 0.06));
        break;
    }
    case ShowRainbow:
        out.hue = 360.0 * frac(x + run + 0.1 * row);
        out.level = 0.72 + 0.28 * std::sin(2.0 * M_PI * (2.0 * x - 2.0 * run));
        break;
    case ShowRise:
    {
        // both ends grow towards the middle, the front jumps with the beat
        const double hop = 0.06 * std::exp(-3.0 * frac(beat));
        const double full = clamp01(0.18 + 0.82 * card.progress + hop);
        const double at = 1.0 - middle;
        const double lit = inside(full - at, pxm);
        out.level = lerp(0.16, 0.65 + 0.35 * kick, lit);
        // light runs towards the front, faster and faster
        const double ray = frac(3.0 * at - run);
        out.level = qMax(out.level, lit * (0.6 + 0.4 * comet(1.0 - ray, 0.6, 0.1)));
        out.colour = lit > 0.5 ? clamp01(1.4 * card.progress - 0.2 + 0.4 * at) : 0.0;
        const double tip = bump(full - at, 2.0 * pxm);
        out.level = qMax(out.level, tip);
        out.white = tip;
        break;
    }
    case ShowSwarm:
    {
        // every LED has its own time: the row never flashes as a whole
        const double own = run + noise(seed, cell, row);
        const int k = int(std::floor(own));
        const double h = noise(seed + 5, cell * 131 + k, row), glow = std::exp(-2.0 * (own - k));
        const double share = 0.25 + 0.65 * card.progress;
        out.level = h < share ? 0.15 + 0.85 * glow : 0.15;
        out.colour = h < share * card.progress ? 1.0 : 0.0;
        out.white = h < 0.10 + 0.25 * card.progress ? glow : 0.0;
        break;
    }
    case PanelFade:
    {
        const double wave = 0.5 + 0.5 * std::sin(2.0 * M_PI * (run + 0.5 * place.y + 0.12 * x));
        out.level = 0.18 + 0.82 * smooth01(wave);
        out.colour = 2.0 * place.y * (0.5 + 0.5 * std::sin(2.0 * M_PI * 0.37 * run));
        break;
    }
    case PanelSine:
    {
        const double crest = 0.5 + 0.5 * std::sin(2.0 * M_PI * (x - run));
        out.level = 0.10 + 0.90 * smooth01(1.15 - 1.3 * qAbs(place.y - crest));
        out.colour = crest;
        break;
    }
    case PanelOrbit:
    {
        const double at = around(x, place.y, cells, place.lines);
        const int count = card.density > 0.5 ? 2 : 1;
        const double length = count == 2 ? 0.34 : 0.55;
        out.level = 0.06;
        for (int k = 0; k < count; k++)
        {
            const double behind = frac(run + double(k) / count - at);
            add(out, 0.06 + 0.94 * comet(behind, length, 0.04), k, 0.7 * bump(behind, 0.07));
        }
        break;
    }
    case PanelSeesaw:
    {
        const bool on = ((cycle + row) & 1) == 0;
        out.level = on ? 1.0 - 0.35 * ph : 0.10;
        out.colour = row & 1;
        out.white = on ? 0.5 * std::exp(-8.0 * ph) : 0.0;
        break;
    }
    case PanelChecker:
    {
        // two columns wide on long panels, or nobody sees a pattern
        const int size = cells >= 10 ? 2 : 1;
        const bool on = ((cell / size + row + cycle) & 1) == 0;
        out.level = on ? 1.0 - 0.30 * ph : 0.08;
        out.colour = on ? cycle & 1 : 1;
        out.white = on ? 0.4 * std::exp(-9.0 * ph) : 0.0;
        break;
    }
    case PanelTurn:
    {
        const int quarter = place.y > 0.5 ? (x < 0.5 ? 0 : 1) : (x < 0.5 ? 3 : 2);
        const int behind = ((cycle - quarter) % 4 + 4) % 4;
        out.level = behind == 0 ? 1.0 : (behind == 1 ? 0.10 + 0.45 * (1.0 - ph) : 0.08);
        out.colour = quarter & 1;
        out.white = behind == 0 ? 0.6 * std::exp(-7.0 * ph) : 0.0;
        break;
    }
    case PanelZigzag:
    {
        const double length = 0.55;
        const double behind = ph * (1.0 + length) - x;
        const bool own = ((cell + cycle) & 1) == (row & 1);
        out.level = 0.06;
        if (own)
            add(out, 0.06 + 0.94 * comet(behind, length, px), 1.3 * clamp01(behind / length), 0.7 * bump(behind, px));
        break;
    }
    case PanelDiagonal:
    {
        const double stripe = frac(1.5 * x + 0.35 * place.y - run);
        const double lit = clamp01(0.5 + (0.25 - qAbs(stripe - 0.5)) / 0.12);
        out.level = lerp(card.black > 0.15 ? 0.05 : 0.30, 1.0, lit);
        out.colour = lit > 0.5 ? 0.0 : 1.0;
        break;
    }
    case PanelRain:
    {
        const double own = run * (0.75 + 0.5 * noise(seed, cell, 1)) + noise(seed, cell, 2);
        const int drop = int(std::floor(own));
        out.level = 0.06;
        if (noise(seed + 11, cell, drop) < 0.35 + 0.55 * card.density)
        {
            const double high = 1.25 - 1.6 * (own - drop);
            add(out, bump(place.y - high, 0.32), noise(seed + 12, cell, drop) < 0.5 ? 0.0 : 1.0,
                place.y > 0.5 ? 0.0 : 0.5 * bump(place.y - high, 0.18));
        }
        break;
    }
    case PanelHeart:
    {
        const double since = qMax(0.0, music.kick) - 0.30 * middle;
        out.level = 0.08 + 0.92 * (since >= 0.0 ? std::exp(-2.4 * since) : 0.0);
        out.colour = middle > 0.45 ? 1.0 : 0.0;
        out.white = since >= 0.0 ? 0.7 * std::exp(-8.0 * since) * (1.0 - middle) : 0.0;
        break;
    }
    case PanelDrums:
    {
        // kick in the lower middle, hats above it, the snare at both ends
        const bool outer = middle > 0.6;
        const double since = qMax(0.0, outer ? music.snare : (place.y > 0.5 ? music.hat : music.kick));
        out.level = 0.08 + 0.92 * std::exp(-(outer ? 2.2 : (place.y > 0.5 ? 4.5 : 2.2)) * since);
        out.colour = outer ? 1.0 : (place.y > 0.5 ? 2.0 : 0.0);
        out.white = outer ? 0.5 * std::exp(-6.0 * since) : 0.0;
        break;
    }
    case PanelColumns:
    {
        const double snare = std::exp(-2.5 * qMax(0.0, music.snare)), hat = std::exp(-5.0 * qMax(0.0, music.hat));
        const double bands[] = { kick, music.bass, 0.5 * (music.bass + qMax(0.0, music.melody)), qMax(0.0, music.melody), snare, hat };
        const double at = 6.0 * x - 0.5;
        const int k = qBound(0, int(std::floor(at)), 4);
        const double height = clamp01(1.1 * lerp(bands[k], bands[k + 1], clamp01(at - k)));
        out.level = 0.06 + 0.94 * clamp01((height - (place.y - 0.5 / place.lines)) * place.lines);
        out.colour = 1.5 * place.y;
        break;
    }
    case PanelPinch:
    {
        const double closing = smooth01(ph / 0.7);
        const double edge = 1.0 - closing;
        out.level = 0.07 + 0.85 * inside(middle - edge, pxm) * (ph < 0.7 ? 1.0 : 0.0);
        out.colour = 0.0;
        if (ph >= 0.7)
        {
            const double t = (ph - 0.7) / 0.3;
            const double burst = inside(1.2 * easeOut(t) - middle, pxm) * std::exp(-1.6 * t);
            add(out, burst, 1.0, 0.8 * std::exp(-5.0 * t));
        }
        break;
    }
    default:
        out.level = 1.0;
        break;
    }
    if (card.black > 0.0)
        out.level = (out.level - card.black * (1.0 - out.level)) ;
    out.level = clamp01(out.level);
    out.white = clamp01(out.white);
    return out;
}

} // namespace MusicMode
