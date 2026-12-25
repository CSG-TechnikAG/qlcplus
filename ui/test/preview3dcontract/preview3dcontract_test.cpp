/*
  Q Light Controller Plus
  preview3dcontract_test.cpp
*/

#include <QtTest>
#include <QColor>
#include <QFile>
#include <QMetaMethod>
#include <QTemporaryDir>
#include <algorithm>
#include <limits>

#include "preview3dcontract_test.h"
#include "lighting/fixturelightsolver.h"
#include "lighting/smokesimulation.h"
#include "scene/coordinatesystem.h"
#include "collision/collisionmesh.h"
#include "collision/collisionbuilders.h"
#include "collision/collisionworld.h"

using namespace preview3d;

namespace
{

CapabilityDescriptor makeCap(uchar min, uchar max, const QString &name,
                             CapabilityPreset preset, CapabilityType type = CapabilityType::None,
                             const QVariantList &resources = QVariantList())
{
    CapabilityDescriptor c;
    c.min = min;
    c.max = max;
    c.name = name;
    c.preset = preset;
    c.type = type;
    c.resources = resources;
    return c;
}

int addChannel(FixtureDescriptor &d, const QString &name, ChannelGroup group,
               ChannelPreset preset = ChannelPreset::Custom,
               ChannelColour colour = ChannelColour::NoColour)
{
    ChannelDescriptor ch;
    ch.name = name;
    ch.group = group;
    ch.preset = preset;
    ch.colour = colour;
    d.channels << ch;
    return d.channels.size() - 1;
}

FixtureDescriptor makeSpot(quint32 fixtureId = 1)
{
    FixtureDescriptor d;
    d.fixtureId = fixtureId;
    d.name = QStringLiteral("Test Spot");
    d.fixtureType = FixtureType::ColorChanger;
    d.visualType = FixtureVisualType::Par;
    d.headCount = 1;
    d.lensMinDeg = 25.0;
    d.lensMaxDeg = 25.0;
    d.size = QVector3D(0.3f, 0.3f, 0.3f);

    int dim = addChannel(d, QStringLiteral("Dimmer"), ChannelGroup::Intensity,
                         ChannelPreset::IntensityDimmer);
    FixtureHeadDescriptor h;
    h.index = 0;
    h.channels << dim;
    h.intensityMsb = dim;
    d.heads << h;
    return d;
}

FixturePlacement makePlacement(quint32 fixtureId = 1, int head = 0, int linked = 0)
{
    FixturePlacement p;
    p.key.fixtureId = fixtureId;
    p.key.headIndex = head;
    p.key.linkedIndex = linked;
    p.name = QStringLiteral("Fixture");
    p.pos = QVector3D(0.0f, 0.0f, 3.0f);
    p.placed = true;
    p.visible = true;
    p.gelColor = QColor(232, 232, 228);
    p.size = QVector3D(0.3f, 0.3f, 0.3f);
    return p;
}

FixtureLiveState makeLive(const QByteArray &values, LiveSource source = LiveSource::Operate)
{
    FixtureLiveState l;
    l.values = values;
    l.source = source;
    l.sequence = 1;
    return l;
}

bool closeVec(const QVector3D &a, const QVector3D &b, float eps = 0.01f)
{
    return (a - b).length() <= eps;
}

QVector3D expectedLinear(int r, int g, int b)
{
    return FixtureLightSolver::linearFromSrgb(QColor(r, g, b));
}

} // namespace

void Preview3DContract_Test::contract01_intensityNoDimmer()
{
    FixtureDescriptor d;
    d.fixtureId = 1;
    d.fixtureType = FixtureType::ColorChanger;
    d.visualType = FixtureVisualType::Par;
    d.headCount = 1;
    int r = addChannel(d, "Red", ChannelGroup::Colour);
    int g = addChannel(d, "Green", ChannelGroup::Colour);
    int b = addChannel(d, "Blue", ChannelGroup::Colour);
    d.channels[r].colour = ChannelColour::Red;
    d.channels[g].colour = ChannelColour::Green;
    d.channels[b].colour = ChannelColour::Blue;
    FixtureHeadDescriptor h;
    h.index = 0;
    h.rgb = { r, g, b };
    h.channels = { r, g, b };
    d.heads << h;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff0000")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).intensity - 1.0) < 0.01);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 0, 0), 0.02f));

    // Colour presence sets the intensity when no dimmer exists.
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("800000")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).intensity < 0.3);
    QVERIFY(e.at(0).intensity > 0.15);

    e = solver.solve(d, p, makeLive(QByteArray::fromHex("000000")), 0.0);
    QVERIFY(e.isEmpty());

    // Design static preview emits at full intensity.
    e = solver.solve(d, p, makeLive(QByteArray(), LiveSource::None), 0.0);
    QCOMPARE(e.size(), 1);
    QCOMPARE(e.at(0).intensity, 1.0);
}

void Preview3DContract_Test::contract02_dimmerMasterPerHead()
{
    FixtureDescriptor d = makeSpot();
    int master = addChannel(d, "Master", ChannelGroup::Intensity,
                            ChannelPreset::IntensityMasterDimmer);
    d.masterMsb = master;
    d.globalChannels << master;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff80")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).intensity - 128.0 / 255.0) < 0.01);

    // Never double-apply the single-head dimmer.
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).intensity - 1.0) < 0.01);

    // Multi-head: master * each head dimmer.
    FixtureDescriptor m;
    m.fixtureId = 2;
    m.headCount = 2;
    int mstr = addChannel(m, "Master", ChannelGroup::Intensity,
                          ChannelPreset::IntensityMasterDimmer);
    int d0 = addChannel(m, "Head 0 Dimmer", ChannelGroup::Intensity,
                        ChannelPreset::IntensityDimmer);
    int d1 = addChannel(m, "Head 1 Dimmer", ChannelGroup::Intensity,
                        ChannelPreset::IntensityDimmer);
    m.masterMsb = mstr;
    m.globalChannels << mstr;
    FixtureHeadDescriptor h0;
    h0.index = 0; h0.channels << d0; h0.intensityMsb = d0;
    FixtureHeadDescriptor h1;
    h1.index = 1; h1.channels << d1; h1.intensityMsb = d1;
    m.heads << h0 << h1;
    m.size = QVector3D(0.3f, 0.3f, 0.3f);

    e = solver.solve(m, makePlacement(2), makeLive(QByteArray::fromHex("ffff80")), 0.0);
    QCOMPARE(e.size(), 2);
    QCOMPARE(e.at(0).headIndex, 0);
    QCOMPARE(e.at(1).headIndex, 1);
    QVERIFY(qAbs(e.at(0).intensity - 1.0) < 0.01);
    QVERIFY(qAbs(e.at(1).intensity - 128.0 / 255.0) < 0.01);
}

void Preview3DContract_Test::contract03_16bitChannels()
{
    FixtureDescriptor d;
    d.fixtureId = 1;
    d.headCount = 1;
    int msb = addChannel(d, "Dimmer", ChannelGroup::Intensity,
                         ChannelPreset::IntensityDimmer);
    int lsb = addChannel(d, "Dimmer Fine", ChannelGroup::Intensity,
                         ChannelPreset::IntensityDimmerFine);
    d.channels[lsb].controlByte = 1;
    FixtureHeadDescriptor h;
    h.index = 0;
    h.channels << msb << lsb;
    h.intensityMsb = msb;
    h.intensityLsb = lsb;
    d.heads << h;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("8000")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).intensity - 32768.0 / 65535.0) < 0.01);
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QVERIFY(qAbs(e.at(0).intensity - 1.0) < 0.01);
    // LSB-only variation changes the output smoothly.
    const double low = solver.solve(d, p, makeLive(QByteArray::fromHex("8000")), 0.0).value(0).intensity;
    const double high = solver.solve(d, p, makeLive(QByteArray::fromHex("80ff")), 0.0).value(0).intensity;
    QVERIFY(high > low);
    QVERIFY(high - low < 0.01);

    // MSB-only fallback still works.
    h.intensityLsb = -1;
    d.heads[0] = h;
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("8000")), 0.0);
    QVERIFY(qAbs(e.at(0).intensity - 128.0 / 255.0) < 0.01);
}

void Preview3DContract_Test::contract04_offMissing()
{
    FixtureDescriptor d = makeSpot();
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("00")), 0.0).isEmpty());
    QVERIFY(solver.solve(d, p, makeLive(QByteArray()), 0.0).isEmpty());
    // Design static state still renders.
    QCOMPARE(solver.solve(d, p, makeLive(QByteArray(), LiveSource::None), 0.0).size(), 1);
    // A previously emitting fixture goes fully dark without residual output.
    QCOMPARE(solver.solve(d, p, makeLive(QByteArray::fromHex("ff")), 0.0).size(), 1);
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("00")), 0.1).isEmpty());
}

void Preview3DContract_Test::contract05_grandMaster()
{
    FixtureDescriptor d = makeSpot();
    int master = addChannel(d, "Master", ChannelGroup::Intensity,
                            ChannelPreset::IntensityMasterDimmer);
    d.masterMsb = master;
    d.globalChannels << master;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("ff00")), 0.0).isEmpty());
    // Ambient/background is independent of the DMX master; the solver only
    // reports fixture emitters and keeps static preview independent.
    QCOMPARE(solver.solve(d, p, makeLive(QByteArray(), LiveSource::None), 0.0).size(), 1);
}

void Preview3DContract_Test::contract06_shutter()
{
    FixtureDescriptor d = makeSpot();
    int shutter = addChannel(d, "Shutter", ChannelGroup::Shutter);
    d.channels[shutter].capabilities <<
        makeCap(0, 127, "Open", CapabilityPreset::ShutterOpen) <<
        makeCap(128, 255, "Closed", CapabilityPreset::ShutterClose);
    d.heads[0].shutters << shutter;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QCOMPARE(solver.solve(d, p, makeLive(QByteArray::fromHex("ff00")), 0.0).size(), 1);
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("ff80")), 0.0).isEmpty());

    // Unknown capability falls back to open with a diagnostic.
    FixtureDescriptor unknown = makeSpot();
    int ushutter = addChannel(unknown, "Shutter", ChannelGroup::Shutter);
    unknown.channels[ushutter].capabilities <<
        makeCap(0, 255, "Mode", CapabilityPreset::Custom);
    unknown.heads[0].shutters << ushutter;
    FixtureLightSolver solver2;
    QCOMPARE(solver2.solve(unknown, p, makeLive(QByteArray::fromHex("ffff")), 0.0).size(), 1);
    QVERIFY(solver2.diagnostics().join(' ').contains("unknown shutter"));

    // Name heuristic closes when the name says close.
    unknown.channels[ushutter].name = "Shutter Close";
    QVERIFY(solver2.solve(unknown, p, makeLive(QByteArray::fromHex("ffff")), 0.0).isEmpty());
}

void Preview3DContract_Test::contract07_strobeProfiles()
{
    FixtureDescriptor d = makeSpot();
    int shutter = addChannel(d, "Shutter", ChannelGroup::Shutter);
    d.channels[shutter].capabilities <<
        makeCap(0, 63, "Open", CapabilityPreset::ShutterOpen) <<
        makeCap(64, 255, "Strobe slow-fast", CapabilityPreset::StrobeSlowToFast);
    d.heads[0].shutters << shutter;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> on = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(on.size(), 1);
    QCOMPARE(on.at(0).profile, EmissionProfile::Strobe);
    QVERIFY(qAbs(on.at(0).strobeFrequencyHz - 20.0) < 0.01);
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.03).isEmpty());
    QCOMPARE(solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.06).size(), 1);

    // Random strobe is fixture-stable and deterministic for a fixed time.
    FixtureDescriptor rnd = makeSpot();
    int rshutter = addChannel(rnd, "Strobe", ChannelGroup::Shutter);
    rnd.channels[rshutter].capabilities <<
        makeCap(0, 255, "Random", CapabilityPreset::StrobeRandom);
    rnd.heads[0].shutters << rshutter;
    FixtureLightSolver r1, r2;
    for (double t : { 0.0, 0.1, 0.2, 0.3 })
    {
        QCOMPARE(r1.solve(rnd, p, makeLive(QByteArray::fromHex("ffff")), t).size(),
                 r2.solve(rnd, p, makeLive(QByteArray::fromHex("ffff")), t).size());
    }

    // Pulse and ramp profiles are deterministic.
    FixtureDescriptor pulse = makeSpot();
    int pshutter = addChannel(pulse, "Pulse", ChannelGroup::Shutter);
    pulse.channels[pshutter].capabilities <<
        makeCap(0, 255, "Pulse slow-fast", CapabilityPreset::PulseSlowToFast);
    pulse.heads[0].shutters << pshutter;
    FixtureLightSolver ps;
    QCOMPARE(ps.solve(pulse, p, makeLive(QByteArray::fromHex("ffff")), 0.0).at(0).profile,
             EmissionProfile::Pulse);
    QVERIFY(ps.solve(pulse, p, makeLive(QByteArray::fromHex("ffff")), 0.03).isEmpty());

    FixtureDescriptor ramp = makeSpot();
    int rch = addChannel(ramp, "Ramp", ChannelGroup::Shutter);
    ramp.channels[rch].capabilities <<
        makeCap(0, 255, "Ramp up", CapabilityPreset::RampUpSlowToFast);
    ramp.heads[0].shutters << rch;
    FixtureLightSolver rs;
    QList<LightEmitter> up = rs.solve(ramp, p, makeLive(QByteArray::fromHex("ffff")), 0.0125);
    QCOMPARE(up.size(), 1);
    QVERIFY(qAbs(up.at(0).intensity - 0.25) < 0.03);
    ramp.channels[rch].capabilities.clear();
    ramp.channels[rch].capabilities <<
        makeCap(0, 255, "Ramp down", CapabilityPreset::RampDownSlowToFast);
    rs.reset();
    QList<LightEmitter> down = rs.solve(ramp, p, makeLive(QByteArray::fromHex("ffff")), 0.0125);
    QCOMPARE(down.size(), 1);
    QVERIFY(qAbs(down.at(0).intensity - 0.75) < 0.03);

    // Frequency is clamped to the documented range.
    FixtureDescriptor clamp = makeSpot();
    int cch = addChannel(clamp, "Strobe", ChannelGroup::Shutter);
    clamp.channels[cch].capabilities <<
        makeCap(0, 255, "Range", CapabilityPreset::StrobeFreqRange, CapabilityType::DoubleValue,
                QVariantList() << 200.0 << 300.0);
    clamp.heads[0].shutters << cch;
    FixtureLightSolver cs;
    QList<LightEmitter> ce = cs.solve(clamp, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(ce.size(), 1);
    QVERIFY(ce.at(0).strobeFrequencyHz <= FixtureLightSolver::kMaxStrobeHz + 0.001);
    QVERIFY(ce.at(0).strobeFrequencyHz >= FixtureLightSolver::kMinStrobeHz - 0.001);
}

void Preview3DContract_Test::contract08_strobeTemporal()
{
    FixtureDescriptor d = makeSpot();
    int shutter = addChannel(d, "Shutter", ChannelGroup::Shutter);
    d.channels[shutter].capabilities <<
        makeCap(0, 255, "Strobe slow-fast", CapabilityPreset::StrobeSlowToFast);
    d.heads[0].shutters << shutter;
    FixtureLiveState live = makeLive(QByteArray::fromHex("ffff"));
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QCOMPARE(solver.solve(d, p, live, 0.0).size(), 1);
    QList<LightEmitter> off = solver.solve(d, p, live, 0.03);
    QVERIFY(off.isEmpty());
    // No stale emitter/history across the discontinuity.
    QCOMPARE(solver.solve(d, p, live, 0.06).size(), 1);
}

void Preview3DContract_Test::contract09_colorMixing()
{
    FixtureDescriptor d;
    d.fixtureId = 1;
    d.headCount = 1;
    int r = addChannel(d, "Red", ChannelGroup::Colour);
    int g = addChannel(d, "Green", ChannelGroup::Colour);
    int b = addChannel(d, "Blue", ChannelGroup::Colour);
    FixtureHeadDescriptor h;
    h.index = 0;
    h.rgb = { r, g, b };
    h.channels = { r, g, b };
    d.heads << h;
    d.size = QVector3D(0.3f, 0.3f, 0.3f);

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff8040")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, expectedLinear(255, 128, 64), 0.01f));

    // White additive is linear, amber/lime/UV/indigo are additive too.
    int w = addChannel(d, "White", ChannelGroup::Intensity);
    int amber = addChannel(d, "Amber", ChannelGroup::Intensity);
    d.channels[w].colour = ChannelColour::White;
    d.channels[amber].colour = ChannelColour::Amber;
    d.heads[0].white = w;
    d.heads[0].amber = amber;
    d.heads[0].channels << w << amber;
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("000000ff00")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 1, 1), 0.01f));

    e = solver.solve(d, p, makeLive(QByteArray::fromHex("00000000ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, expectedLinear(0xFF, 0x7E, 0x00), 0.01f));

    // Out-of-gamut sums stay finite and clamped.
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffffff" "ffff")), 0.0);
    QCOMPARE(e.size(), 1);
    for (int i = 0; i < 3; ++i)
    {
        const float v = i == 0 ? e.at(0).linearColor.x()
                        : i == 1 ? e.at(0).linearColor.y() : e.at(0).linearColor.z();
        QVERIFY(qIsFinite(v));
        QVERIFY(v >= 0.0f && v <= 1.0f);
    }
}

void Preview3DContract_Test::contract10_cmyAndGel()
{
    FixtureDescriptor d;
    d.fixtureId = 1;
    d.headCount = 1;
    int c = addChannel(d, "Cyan", ChannelGroup::Colour);
    int m = addChannel(d, "Magenta", ChannelGroup::Colour);
    int y = addChannel(d, "Yellow", ChannelGroup::Colour);
    FixtureHeadDescriptor h;
    h.index = 0;
    h.cmy = { c, m, y };
    h.channels = { c, m, y };
    d.heads << h;
    d.size = QVector3D(0.3f, 0.3f, 0.3f);

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("000000")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 1, 1), 0.01f));
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("ffffff")), 0.0).isEmpty());

    // CMY priority when RGB is also present (documented existing model).
    d.heads[0].rgb = { c, m, y };
    d.heads[0].cmy = { c, m, y };
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("0000ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).linearColor.x() > 0.9f);
    QVERIFY(e.at(0).linearColor.y() > 0.9f);
    QVERIFY(e.at(0).linearColor.z() < 0.05f);

    // No colour channels -> static gel colour.
    FixtureDescriptor spot = makeSpot();
    FixturePlacement gel = makePlacement(1);
    gel.gelColor = QColor(255, 0, 0);
    e = solver.solve(spot, gel, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 0, 0), 0.01f));
}

void Preview3DContract_Test::contract11_colorWheels()
{
    FixtureDescriptor d = makeSpot();
    int wheel = addChannel(d, "Colour Wheel", ChannelGroup::Colour);
    d.channels[wheel].capabilities <<
        makeCap(0, 127, "Red", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QColor(255, 0, 0)) <<
        makeCap(128, 255, "Split", CapabilityPreset::ColorDoubleMacro, CapabilityType::DoubleColor,
                QVariantList() << QColor(0, 0, 255) << QColor(0, 255, 0));
    d.heads[0].colorWheels << wheel;
    d.heads[0].channels << wheel;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 0, 0), 0.01f));

    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff80")), 0.0);
    QCOMPARE(e.size(), 1);
    QCOMPARE(e.at(0).wheelColors.size(), 2);
    QVERIFY(closeVec(e.at(0).wheelColors.at(0), QVector3D(0, 0, 1), 0.01f));
    QVERIFY(closeVec(e.at(0).wheelColors.at(1), QVector3D(0, 1, 0), 0.01f));

    // Multiple wheels filter in physical order.
    int wheel2 = addChannel(d, "Colour Wheel 2", ChannelGroup::Colour);
    d.channels[wheel2].capabilities <<
        makeCap(0, 255, "Red", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QColor(255, 0, 0));
    d.heads[0].colorWheels << wheel2;
    d.heads[0].channels << wheel2;
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff0000")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 0, 0), 0.01f));

    // Rotating wheel with discrete slots and phase animation.
    FixtureDescriptor rot = makeSpot();
    int rwheel = addChannel(rot, "Colour Wheel", ChannelGroup::Colour);
    rot.channels[rwheel].capabilities <<
        makeCap(0, 200, "Red", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QColor(255, 0, 0)) <<
        makeCap(201, 255, "Spin", CapabilityPreset::ColorMacro, CapabilityType::None) <<
        makeCap(201, 255, "Blue", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QColor(0, 0, 255));
    // Split rotation and slot capabilities onto separate ranges for clarity.
    rot.channels[rwheel].capabilities.clear();
    rot.channels[rwheel].capabilities <<
        makeCap(0, 127, "Red", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QColor(255, 0, 0)) <<
        makeCap(128, 255, "Spin", CapabilityPreset::RotationClockwiseSlowToFast);
    // Add colour slots as non-selectable capabilities for the slot sweep.
    rot.channels[rwheel].capabilities <<
        makeCap(200, 200, "Blue slot", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QColor(0, 0, 255)) <<
        makeCap(201, 201, "Green slot", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QColor(0, 255, 0));
    rot.heads[0].colorWheels << rwheel;
    rot.heads[0].channels << rwheel;
    FixtureLightSolver rs;
    QList<LightEmitter> r0 = rs.solve(rot, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(r0.size(), 1);
    QVERIFY(r0.at(0).wheelColors.size() >= 2);
    QVERIFY(r0.at(0).wheelSpeed != 0.0);
    const double phase0 = r0.at(0).wheelPhase;
    QList<LightEmitter> r1 = rs.solve(rot, p, makeLive(QByteArray::fromHex("ffff")), 0.2);
    QCOMPARE(r1.size(), 1);
    QVERIFY(qAbs(r1.at(0).wheelPhase - phase0) > 0.01);

    // Empty slot list falls back to rainbow slots with a diagnostic.
    FixtureDescriptor empty = makeSpot();
    int ewheel = addChannel(empty, "Colour Wheel", ChannelGroup::Colour);
    empty.channels[ewheel].capabilities <<
        makeCap(0, 255, "Spin", CapabilityPreset::RotationClockwiseSlowToFast);
    empty.heads[0].colorWheels << ewheel;
    empty.heads[0].channels << ewheel;
    FixtureLightSolver es;
    QList<LightEmitter> ee = es.solve(empty, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(ee.size(), 1);
    QCOMPARE(ee.at(0).wheelColors.size(), 6);
    QVERIFY(es.diagnostics().join(' ').contains("rainbow"));
}

void Preview3DContract_Test::contract12_invalidColorResource()
{
    FixtureDescriptor d = makeSpot();
    int wheel = addChannel(d, "Colour Wheel", ChannelGroup::Colour);
    d.channels[wheel].capabilities <<
        makeCap(0, 255, "Broken", CapabilityPreset::ColorMacro, CapabilityType::SingleColor,
                QVariantList() << QVariant());
    d.heads[0].colorWheels << wheel;
    d.heads[0].channels << wheel;
    FixturePlacement p = makePlacement(1);
    p.gelColor = QColor(255, 255, 255);
    FixtureLightSolver solver;
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 1, 1), 0.01f));
    QVERIFY(solver.diagnostics().join(' ').contains("invalid colour wheel"));
}

void Preview3DContract_Test::contract13_beamZoom()
{
    FixtureDescriptor d = makeSpot();
    d.lensMinDeg = 10.0;
    d.lensMaxDeg = 40.0;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).outerConeDeg - 40.0) < 0.01);

    int zoom = addChannel(d, "Zoom", ChannelGroup::Beam, ChannelPreset::BeamZoomSmallBig);
    d.heads[0].channels << zoom;
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00")), 0.0);
    QVERIFY(qAbs(e.at(0).outerConeDeg - 10.0) < 0.01);
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QVERIFY(qAbs(e.at(0).outerConeDeg - 40.0) < 0.01);

    // Big-to-small direction reverses the mapping.
    d.channels[zoom].preset = ChannelPreset::BeamZoomBigSmall;
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00")), 0.0);
    QVERIFY(qAbs(e.at(0).outerConeDeg - 40.0) < 0.01);

    // Missing physical lens data falls back to 25 degrees; NaN is safe.
    FixtureDescriptor missing = makeSpot();
    missing.lensMinDeg = 0.0;
    missing.lensMaxDeg = 0.0;
    e = solver.solve(missing, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).outerConeDeg - 25.0) < 0.01);
    missing.lensMinDeg = std::numeric_limits<double>::quiet_NaN();
    missing.lensMaxDeg = -5.0;
    e = solver.solve(missing, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qIsFinite(e.at(0).outerConeDeg));
    QVERIFY(e.at(0).outerConeDeg >= FixtureLightSolver::kMinBeamDeg);
}

void Preview3DContract_Test::contract14_focusFrostIris()
{
    FixtureDescriptor focus = makeSpot();
    int fch = addChannel(focus, "Focus", ChannelGroup::Beam, ChannelPreset::BeamFocusNearFar);
    focus.heads[0].channels << fch;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(focus, p, makeLive(QByteArray::fromHex("ff80")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).focusSpreadDeg > 4.0);
    QVERIFY(e.at(0).outerConeDeg > 25.0);

    FixtureDescriptor frost = makeSpot();
    int frch = addChannel(frost, "Frost", ChannelGroup::Beam);
    frost.heads[0].channels << frch;
    e = solver.solve(frost, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).frostSpreadDeg - 20.0) < 0.01);
    QVERIFY(e.at(0).outerConeDeg >= 44.9);
    QVERIFY(e.at(0).intensity < 0.8);

    FixtureDescriptor iris = makeSpot();
    int ich = addChannel(iris, "Iris", ChannelGroup::Beam, ChannelPreset::ShutterIrisMinToMax);
    iris.heads[0].channels << ich;
    QList<LightEmitter> open = solver.solve(iris, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QList<LightEmitter> closed = solver.solve(iris, p, makeLive(QByteArray::fromHex("ff00")), 0.0);
    QCOMPARE(open.size(), 1);
    QCOMPARE(closed.size(), 1);
    QVERIFY(closed.at(0).iris < open.at(0).iris);
    QVERIFY(closed.at(0).intensity < open.at(0).intensity);
    QVERIFY(closed.at(0).apertureRadius < open.at(0).apertureRadius);

    // Unsupported optics channels are ignored with a diagnostic.
    FixtureDescriptor unknown = makeSpot();
    int uch = addChannel(unknown, "Beam Shape", ChannelGroup::Beam);
    unknown.heads[0].channels << uch;
    FixtureLightSolver us;
    e = us.solve(unknown, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(closeVec(e.at(0).linearColor, expectedLinear(232, 232, 228), 0.01f));
    QVERIFY(us.diagnostics().join(' ').contains("unsupported optics"));
}

void Preview3DContract_Test::contract15_gobo()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString goboFile = dir.filePath("gobo.svg");
    QFile f(goboFile);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("<svg/>");
    f.close();

    FixtureDescriptor d = makeSpot();
    int gobo = addChannel(d, "Gobo", ChannelGroup::Gobo);
    d.channels[gobo].capabilities <<
        makeCap(0, 127, "Gobo 1", CapabilityPreset::GoboMacro, CapabilityType::Picture,
                QVariantList() << goboFile) <<
        makeCap(128, 255, "Shake", CapabilityPreset::GoboShakeMacro, CapabilityType::Picture,
                QVariantList() << goboFile);
    int rot = addChannel(d, "Gobo Rotation", ChannelGroup::Gobo, ChannelPreset::GoboIndex);
    d.channels[rot].capabilities <<
        makeCap(0, 255, "Rotate", CapabilityPreset::RotationClockwiseSlowToFast);
    d.heads[0].channels << gobo << rot;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QCOMPARE(e.at(0).goboPath, goboFile);
    QVERIFY(!e.at(0).goboShake);
    const double r0 = e.at(0).goboRotationRad;
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00ff")), 0.1);
    QCOMPARE(e.size(), 1);
    QVERIFY(qAbs(e.at(0).goboRotationRad - r0) > 0.01);

    // Shake oscillates deterministically.
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff80ff")), 0.1);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).goboShake);

    // Open gobo projects no cookie.
    d.channels[gobo].capabilities[0].resources = QVariantList() << QStringLiteral("open.svg");
    d.heads[0].channels.removeAll(gobo);
    int openGobo = gobo;
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00ff")), 0.1);
    // Rotation-only value still keeps the open path (no cookie).
    QVERIFY(e.isEmpty() || e.at(0).goboPath.isEmpty());
    Q_UNUSED(openGobo);

    // Missing image falls back to no cookie with a diagnostic.
    d.channels[gobo].capabilities[0].resources = QVariantList() << dir.filePath("missing.svg");
    d.heads[0].channels << gobo;
    FixtureLightSolver missing;
    e = missing.solve(d, p, makeLive(QByteArray::fromHex("ff00ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).goboPath.isEmpty());
    QVERIFY(missing.diagnostics().join(' ').contains("gobo image not found"));
}

void Preview3DContract_Test::contract16_prism()
{
    FixtureDescriptor d = makeSpot();
    int prism = addChannel(d, "Prism", ChannelGroup::Prism);
    d.channels[prism].capabilities <<
        makeCap(0, 127, "On", CapabilityPreset::PrismEffectOn, CapabilityType::SingleValue,
                QVariantList() << 5) <<
        makeCap(128, 255, "Off", CapabilityPreset::PrismEffectOff);
    int rot = addChannel(d, "Prism Rotation", ChannelGroup::Prism,
                         ChannelPreset::PrismRotationSlowFast);
    d.heads[0].channels << prism << rot;
    d.lensMaxDeg = 20.0;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00ff")), 0.0);
    QCOMPARE(e.size(), 5);
    QCOMPARE(e.at(0).prismFaces, 5);
    QVERIFY(e.at(0).prismSpreadDeg >= 2.5);
    QVERIFY(e.at(0).prismSpreadDeg <= 8.0);
    const QVector3D d0 = e.at(0).forward;
    QList<LightEmitter> e2 = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00ff")), 0.1);
    QCOMPARE(e2.size(), 5);
    QVERIFY(qAbs(e2.at(0).prismRotationRad - e.at(0).prismRotationRad) > 0.01);
    QVERIFY(!closeVec(e2.at(0).forward, d0, 1e-4f));

    // Face count is clamped and an invalid face count defaults safely.
    d.channels[prism].capabilities[0].resources = QVariantList() << 99;
    QList<LightEmitter> clamped = solver.solve(d, p, makeLive(QByteArray::fromHex("ff0000")), 0.0);
    QCOMPARE(clamped.size(), 8);
    QCOMPARE(clamped.at(0).prismFaces, 8);

    // Prism off emits the base beam only.
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff8000")), 0.0);
    QCOMPARE(e.size(), 1);
    QCOMPARE(e.at(0).prismFaces, 1);
}

void Preview3DContract_Test::contract17_framing()
{
    FixtureDescriptor d = makeSpot();
    for (const char *name : { "Framing Left", "Framing Right", "Framing Top", "Framing Bottom" })
    {
        int ch = addChannel(d, name, ChannelGroup::Beam);
        d.heads[0].channels << ch;
    }
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff40800000")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).framing.active());
    QVERIFY(qAbs(e.at(0).framing.left - 64.0 / 255.0) < 0.01);
    QVERIFY(qAbs(e.at(0).framing.right - 128.0 / 255.0) < 0.01);

    // Impossible aperture clamps to zero emission.
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("ffffffff")), 0.0).isEmpty());

    // Absent channels mean open.
    FixtureDescriptor open = makeSpot();
    e = solver.solve(open, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(!e.at(0).framing.active());
}

void Preview3DContract_Test::contract18_laser()
{
    FixtureDescriptor d = makeSpot();
    d.fixtureType = FixtureType::Laser;
    d.visualType = FixtureVisualType::Laser;
    d.lensMinDeg = 25.0;
    d.lensMaxDeg = 25.0;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QCOMPARE(e.at(0).kind, EmitterKind::Laser);
    QVERIFY(e.at(0).outerConeDeg >= 0.05);
    QVERIFY(e.at(0).outerConeDeg <= 1.5);
    QVERIFY(e.at(0).intensity <= 0.8);
}

void Preview3DContract_Test::contract19_motion16bit()
{
    FixtureDescriptor d = makeSpot();
    d.fixtureType = FixtureType::MovingHead;
    d.visualType = FixtureVisualType::MovingHead;
    int panMsb = addChannel(d, "Pan", ChannelGroup::Pan, ChannelPreset::PositionPan);
    int panLsb = addChannel(d, "Pan Fine", ChannelGroup::Pan, ChannelPreset::PositionPanFine);
    int tiltMsb = addChannel(d, "Tilt", ChannelGroup::Tilt, ChannelPreset::PositionTilt);
    int tiltLsb = addChannel(d, "Tilt Fine", ChannelGroup::Tilt, ChannelPreset::PositionTiltFine);
    d.channels[panLsb].controlByte = 1;
    d.channels[tiltLsb].controlByte = 1;
    d.heads[0].panMsb = panMsb;
    d.heads[0].panLsb = panLsb;
    d.heads[0].tiltMsb = tiltMsb;
    d.heads[0].tiltLsb = tiltLsb;
    d.heads[0].channels << panMsb << panLsb << tiltMsb << tiltLsb;
    d.panMaxDeg = 540.0;
    d.tiltMaxDeg = 270.0;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> a = solver.solve(d, p, makeLive(QByteArray::fromHex("ff80008000")), 0.0);
    QList<LightEmitter> b = solver.solve(d, p, makeLive(QByteArray::fromHex("ff80ff8000")), 0.0);
    QCOMPARE(a.size(), 1);
    QCOMPARE(b.size(), 1);
    QVERIFY(!closeVec(a.at(0).forward, b.at(0).forward, 1e-4f));
    QVERIFY(qAbs(a.at(0).forward.length() - 1.0f) < 0.01f);

    d.panInvert = true;
    QList<LightEmitter> inv = solver.solve(d, p, makeLive(QByteArray::fromHex("ff80008000")), 0.0);
    QList<LightEmitter> inv2 = solver.solve(d, p, makeLive(QByteArray::fromHex("ff00008000")), 0.0);
    QVERIFY(!closeVec(inv.at(0).forward, inv2.at(0).forward, 1e-4f));
    d.panInvert = false;

    d.panSwap = true;
    QList<LightEmitter> sw = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff000000")), 0.0);
    d.panSwap = false;
    QVERIFY(qIsFinite(sw.at(0).forward.x()));

    // Extreme values clamp to the mechanical range and remain finite.
    QList<LightEmitter> extreme = solver.solve(d, p, makeLive(QByteArray::fromHex("ffffffff")), 0.0);
    QCOMPARE(extreme.size(), 1);
    QVERIFY(qIsFinite(extreme.at(0).forward.x()) &&
            qIsFinite(extreme.at(0).forward.y()) &&
            qIsFinite(extreme.at(0).forward.z()));
}

void Preview3DContract_Test::contract20_calibration()
{
    FixtureDescriptor d = makeSpot();
    d.fixtureType = FixtureType::MovingHead;
    d.visualType = FixtureVisualType::MovingHead;
    int pan = addChannel(d, "Pan", ChannelGroup::Pan, ChannelPreset::PositionPan);
    int tilt = addChannel(d, "Tilt", ChannelGroup::Tilt, ChannelPreset::PositionTilt);
    d.heads[0].panMsb = pan;
    d.heads[0].tiltMsb = tilt;
    d.heads[0].channels << pan << tilt;
    d.calibration.valid = true;
    d.calibration.panK = (2.0 * M_PI) / 255.0;
    d.calibration.panT = 0.0;
    d.calibration.tiltK = M_PI / 255.0;
    d.calibration.tiltT = 0.0;
    d.calibration.panChannel = pan;
    d.calibration.tiltChannel = tilt;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    p.yaw = 90.0;
    p.pitch = 30.0;
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff4080")), 0.0);
    QCOMPARE(e.size(), 1);
    const QVector3D expected = CoordinateSystem::beamDirection(
                d.calibration.panK * 64, d.calibration.tiltK * 128);
    QVERIFY(closeVec(e.at(0).forward, expected, 0.01f));

    // Changing the placement mounting must not compose calibration twice.
    p.yaw = -45.0;
    p.pitch = -10.0;
    QList<LightEmitter> e2 = solver.solve(d, p, makeLive(QByteArray::fromHex("ff4080")), 0.0);
    QCOMPARE(e2.size(), 1);
    QVERIFY(closeVec(e2.at(0).forward, expected, 0.01f));

    // Without calibration, mounting yaw/pitch drives the beam once.
    FixtureDescriptor plain = d;
    plain.calibration = FixtureCalibration();
    p.yaw = 90.0;
    p.pitch = 0.0;
    QList<LightEmitter> e3 = solver.solve(plain, p, makeLive(QByteArray::fromHex("ff8080")), 0.0);
    QCOMPARE(e3.size(), 1);
    QVERIFY(closeVec(e3.at(0).forward, QVector3D(-1.0f, 0.0f, 0.0f), 0.05f));
}

void Preview3DContract_Test::contract21_multiHead()
{
    FixtureDescriptor d;
    d.fixtureId = 1;
    d.fixtureType = FixtureType::LEDBarBeams;
    d.visualType = FixtureVisualType::Bar;
    d.headCount = 2;
    d.ledCols = 2;
    int master = addChannel(d, "Master", ChannelGroup::Intensity,
                            ChannelPreset::IntensityMasterDimmer);
    int d0 = addChannel(d, "Head 0 Dimmer", ChannelGroup::Intensity);
    int d1 = addChannel(d, "Head 1 Dimmer", ChannelGroup::Intensity);
    d.masterMsb = master;
    d.globalChannels << master;
    FixtureHeadDescriptor h0;
    h0.index = 0; h0.channels << d0; h0.intensityMsb = d0;
    FixtureHeadDescriptor h1;
    h1.index = 1; h1.channels << d1; h1.intensityMsb = d1;
    d.heads << h0 << h1;

    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff80")), 0.0);
    QCOMPARE(e.size(), 2);
    QCOMPARE(e.at(0).headIndex, 0);
    QCOMPARE(e.at(1).headIndex, 1);
    QVERIFY(qAbs(e.at(0).intensity - 1.0) < 0.01);
    QVERIFY(qAbs(e.at(1).intensity - 128.0 / 255.0) < 0.01);

    // Missing per-head data falls back to the fixture-level master value.
    FixtureLightSolver fallback;
    e = fallback.solve(d, p, makeLive(QByteArray::fromHex("80ff")), 0.0);
    QCOMPARE(e.size(), 2);
    QVERIFY(qAbs(e.at(0).intensity - 128.0 / 255.0) < 0.01);
    QVERIFY(qAbs(e.at(1).intensity - 128.0 / 255.0) < 0.01);

    // Per-head colour: head 0 red, head 1 blue.
    FixtureDescriptor c = d;
    int r = addChannel(c, "R", ChannelGroup::Colour);
    int g = addChannel(c, "G", ChannelGroup::Colour);
    int b = addChannel(c, "B", ChannelGroup::Colour);
    c.channels[r].colour = ChannelColour::Red;
    c.channels[g].colour = ChannelColour::Green;
    c.channels[b].colour = ChannelColour::Blue;
    c.heads[0].channels << r << g << b;
    c.heads[0].rgb = { r, g, b };
    FixtureLightSolver cs;
    e = cs.solve(c, p, makeLive(QByteArray::fromHex("ffffff" "ff0000")), 0.0);
    QCOMPARE(e.size(), 2);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(1, 0, 0), 0.02f));
    QVERIFY(closeVec(e.at(1).linearColor, expectedLinear(232, 232, 228), 0.02f));
}

void Preview3DContract_Test::contract22_placementIdentity()
{
    FixtureDescriptor d = makeSpot(5);
    FixturePlacement a = makePlacement(5, 0, 0);
    FixturePlacement b = makePlacement(5, 0, 1);
    b.pos = QVector3D(1.0f, 2.0f, 3.0f);
    FixtureLightSolver solver;
    FixtureLiveState live = makeLive(QByteArray::fromHex("ff"));
    QList<LightEmitter> ea = solver.solve(d, a, live, 0.0);
    QList<LightEmitter> eb = solver.solve(d, b, live, 0.0);
    QCOMPARE(ea.size(), 1);
    QCOMPARE(eb.size(), 1);
    QVERIFY(ea.at(0).stableId != eb.at(0).stableId);
    QVERIFY(!closeVec(ea.at(0).origin, eb.at(0).origin, 0.01f));
}

void Preview3DContract_Test::contract23_pixelMatrix()
{
    FixtureDescriptor d;
    d.fixtureId = 1;
    d.fixtureType = FixtureType::LEDBarPixels;
    d.visualType = FixtureVisualType::Bar;
    d.headCount = 4;
    d.ledCols = 4;
    d.ledRows = 1;
    for (int h = 0; h < 4; ++h)
    {
        int dim = addChannel(d, QStringLiteral("Pixel %1").arg(h), ChannelGroup::Intensity);
        FixtureHeadDescriptor hd;
        hd.index = h;
        hd.channels << dim;
        hd.intensityMsb = dim;
        d.heads << hd;
    }
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.0);
    QCOMPARE(e.size(), 2);
    QCOMPARE(e.at(0).headIndex, 0);
    QCOMPARE(e.at(1).headIndex, 1);

    solver.setMaxEmittersPerFixture(2);
    e = solver.solve(d, p, makeLive(QByteArray::fromHex("ffffffff")), 0.0);
    QCOMPARE(e.size(), 2);
    QVERIFY(solver.lastSolveTruncated());
    QVERIFY(solver.diagnostics().join(' ').contains("emitter cap"));
}

void Preview3DContract_Test::contract24_unknownFixture()
{
    FixtureDescriptor d;
    d.fixtureId = 9;
    d.name = "Unknown";
    d.fixtureType = FixtureType::Other;
    d.headCount = 1;
    d.size = QVector3D(0.3f, 0.3f, 0.3f);
    FixturePlacement p = makePlacement(9);
    p.gelColor = QColor(0, 255, 0);
    FixtureLightSolver solver;
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).fallbackVisual);
    QVERIFY(qAbs(e.at(0).intensity - 1.0) < 0.01);
    QVERIFY(closeVec(e.at(0).linearColor, QVector3D(0, 1, 0), 0.02f));
    QVERIFY(solver.diagnostics().join(' ').contains("unknown fixture type"));
}

void Preview3DContract_Test::contract25_invalidPhysical()
{
    FixtureDescriptor d = makeSpot();
    d.size = QVector3D(std::numeric_limits<float>::quiet_NaN(), -1.0f, 0.0f);
    d.lensMinDeg = std::numeric_limits<double>::quiet_NaN();
    d.lensMaxDeg = std::numeric_limits<double>::infinity();
    FixturePlacement p = makePlacement(1);
    p.size = QVector3D(std::numeric_limits<float>::quiet_NaN(), -2.0f, 0.0f);
    FixtureLightSolver solver;
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    const LightEmitter &em = e.at(0);
    QVERIFY(qIsFinite(em.origin.x()) && qIsFinite(em.origin.y()) && qIsFinite(em.origin.z()));
    QVERIFY(qIsFinite(em.outerConeDeg));
    QVERIFY(em.outerConeDeg > 0.0);
    QVERIFY(qIsFinite(em.apertureRadius) && em.apertureRadius > 0.0);

    // Default/null descriptor must never crash.
    FixtureDescriptor empty;
    FixtureLightSolver solver2;
    e = solver2.solve(empty, p, makeLive(QByteArray(), LiveSource::None), 0.0);
    QCOMPARE(e.size(), 1);
}

void Preview3DContract_Test::contract26_outsideHidden()
{
    FixtureDescriptor d = makeSpot();
    FixturePlacement p = makePlacement(1);
    p.pos = QVector3D(100.0f, -80.0f, 40.0f);
    FixtureLightSolver solver;
    FixtureLiveState live = makeLive(QByteArray::fromHex("ff"));
    QCOMPARE(solver.solve(d, p, live, 0.0).size(), 1);
    p.visible = false;
    QVERIFY(solver.solve(d, p, live, 0.0).isEmpty());
}

void Preview3DContract_Test::contract27_removedChanged()
{
    FixtureDescriptor d1 = makeSpot(1);
    FixtureDescriptor d2 = makeSpot(2);
    d2.lensMaxDeg = 50.0;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    FixtureLiveState live = makeLive(QByteArray::fromHex("ff"));
    QList<LightEmitter> e1 = solver.solve(d1, p, live, 0.0);
    QList<LightEmitter> e2 = solver.solve(d2, makePlacement(2), live, 0.0);
    QCOMPARE(e1.size(), 1);
    QCOMPARE(e2.size(), 1);
    QCOMPARE(e1.at(0).fixtureId, quint32(1));
    QCOMPARE(e2.at(0).fixtureId, quint32(2));
    QVERIFY(e1.at(0).stableId != e2.at(0).stableId);
    QVERIFY(qAbs(e2.at(0).outerConeDeg - 50.0) < 0.01);
    // Reset drops per-fixture phase state cleanly.
    solver.reset(1);
    QCOMPARE(solver.solve(d1, p, live, 0.0).size(), 1);
}

void Preview3DContract_Test::contract28_selfShadowOrigin()
{
    FixtureDescriptor d = makeSpot();
    FixturePlacement p = makePlacement(1);
    p.pos = QVector3D(1.0f, 2.0f, 3.0f);
    p.size = QVector3D(0.3f, 0.4f, 0.3f);
    FixtureLightSolver solver;
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    const QVector3D offset = e.at(0).origin - p.pos;
    QVERIFY(QVector3D::dotProduct(offset, e.at(0).forward) > 0.2f);
    QVERIFY(offset.length() > 0.2f);
    QCOMPARE(e.at(0).fixtureId, quint32(1));
}

void Preview3DContract_Test::contract29_smokeHaze()
{
    FixtureDescriptor smoke;
    smoke.fixtureId = 1;
    smoke.fixtureType = FixtureType::Smoke;
    smoke.visualType = FixtureVisualType::Smoke;
    smoke.isSmoke = true;
    smoke.hasLight = false;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    QVERIFY(solver.solve(smoke, p, makeLive(QByteArray::fromHex("ff")), 0.0).isEmpty());

    // Light-bearing smoke machine contributes its own emitter.
    FixtureDescriptor lightSmoke = smoke;
    lightSmoke.hasLight = true;
    lightSmoke.headCount = 1;
    int dim = addChannel(lightSmoke, "Light Dimmer", ChannelGroup::Intensity);
    FixtureHeadDescriptor h;
    h.index = 0;
    h.channels << dim;
    h.intensityMsb = dim;
    lightSmoke.heads << h;
    QCOMPARE(solver.solve(lightSmoke, p, makeLive(QByteArray::fromHex("ff")), 0.0).size(), 1);

    // Smoke simulation is deterministic and bounded.
    SmokeSimulator sim1, sim2;
    RoomBounds bounds;
    bounds.minX = -3; bounds.maxX = 3; bounds.minY = -3; bounds.maxY = 3;
    bounds.minZ = -0.5; bounds.maxZ = 3.0; bounds.stageX = 4; bounds.stageY = 3;
    sim1.setBounds(bounds);
    sim2.setBounds(bounds);
    FixturePlacement fp = p;
    fp.yaw = 25.0;
    FixtureDescriptor fog;
    fog.fixtureId = 7;
    fog.isSmoke = true;
    fog.isHazer = false;
    sim1.setEmission(7, false, 1.0, fp, fog);
    sim2.setEmission(7, false, 1.0, fp, fog);
    for (int i = 0; i < 30; ++i)
    {
        sim1.advance(1.0 / 30.0);
        sim2.advance(1.0 / 30.0);
    }
    QVERIFY(!sim1.particles(7).isEmpty());
    QCOMPARE(sim1.particles(7).size(), sim2.particles(7).size());
    for (int i = 0; i < sim1.particles(7).size(); ++i)
    {
        const SmokeParticle &a = sim1.particles(7).at(i);
        const SmokeParticle &b = sim2.particles(7).at(i);
        QVERIFY((a.pos - b.pos).length() < 1e-5f);
        QVERIFY(qIsFinite(a.pos.x()) && qIsFinite(a.pos.y()) && qIsFinite(a.pos.z()));
        QVERIFY(a.alpha >= 0.0 && qIsFinite(a.alpha));
    }
    QVERIFY(sim1.fogLevel() >= 0.0 && qIsFinite(sim1.fogLevel()));
    QVERIFY(sim1.hazeLevel() >= 0.0 && qIsFinite(sim1.hazeLevel()));

    // Different fixtures get different deterministic seeds.
    SmokeSimulator sim3;
    sim3.setBounds(bounds);
    fog.fixtureId = 8;
    sim3.setEmission(8, false, 1.0, fp, fog);
    for (int i = 0; i < 30; ++i)
        sim3.advance(1.0 / 30.0);
    QCOMPARE(sim3.particles(8).size(), sim1.particles(7).size());
    QVERIFY((sim3.particles(8).first().pos - sim1.particles(7).first().pos).length() > 1e-5f);

    // Smoke must diffuse far into the room and linger long after the machine
    // stops pumping.
    SmokeSimulator sim4;
    sim4.setBounds(bounds);
    fog.fixtureId = 9;
    sim4.setEmission(9, false, 1.0, fp, fog);
    for (int i = 0; i < 60; ++i)   // 2 s of pumping
        sim4.advance(1.0 / 30.0);
    sim4.setEmission(9, false, 0.0, fp, fog);
    for (int i = 0; i < 600; ++i)  // 20 s after release
        sim4.advance(1.0 / 30.0);
    QVERIFY(!sim4.particles(9).isEmpty());
    QVERIFY2(sim4.fogLevel() > 0.15, qPrintable(QString("fog=%1").arg(sim4.fogLevel())));
    double maxSize = 0.0;
    QVector3D lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    for (const SmokeParticle &p : sim4.particles(9))
    {
        maxSize = qMax(maxSize, p.size);
        lo.setX(qMin(lo.x(), p.pos.x())); hi.setX(qMax(hi.x(), p.pos.x()));
        lo.setY(qMin(lo.y(), p.pos.y())); hi.setY(qMax(hi.y(), p.pos.y()));
        lo.setZ(qMin(lo.z(), p.pos.z())); hi.setZ(qMax(hi.z(), p.pos.z()));
    }
    QVERIFY2(maxSize > 2.0, qPrintable(QString("maxSize=%1").arg(maxSize)));
    QVERIFY2((hi - lo).length() > 2.0,
             qPrintable(QString("spread=%1").arg((hi - lo).length())));
    const double lingering = sim4.fogLevel();
    for (int i = 0; i < 2400; ++i) // another 80 s
        sim4.advance(1.0 / 30.0);
    QVERIFY(sim4.particles(9).isEmpty());
    QVERIFY(sim4.fogLevel() < lingering);
    QVERIFY2(sim4.fogLevel() > 0.01,
             qPrintable(QString("late fog=%1").arg(sim4.fogLevel())));
}

void Preview3DContract_Test::contract30_effects()
{
    FixturePlacement p = makePlacement(1);

    FixtureDescriptor derby = makeSpot();
    derby.fixtureType = FixtureType::Flower;
    derby.visualType = FixtureVisualType::Derby;
    FixtureLightSolver solver;
    QList<LightEmitter> e = solver.solve(derby, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 6);
    for (const LightEmitter &em : e)
    {
        QCOMPARE(em.kind, EmitterKind::Effect);
        QVERIFY(qAbs(em.forward.length() - 1.0f) < 0.02f);
    }

    // Unsupported exotic effect -> generic beam fallback with diagnostic.
    FixtureDescriptor exotic = makeSpot();
    exotic.fixtureType = FixtureType::Effect;
    exotic.visualType = FixtureVisualType::Par;
    FixtureLightSolver es;
    QList<LightEmitter> ee = es.solve(exotic, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(ee.size(), 1);
    QVERIFY(ee.at(0).fallbackVisual);
    QVERIFY(es.diagnostics().join(' ').contains("unsupported effect"));

    // Scanner emits a mirror-direction emitter (not a moving-head body).
    FixtureDescriptor scanner = makeSpot();
    scanner.fixtureType = FixtureType::Scanner;
    scanner.visualType = FixtureVisualType::Scanner;
    int pan = addChannel(scanner, "Pan", ChannelGroup::Pan, ChannelPreset::PositionPan);
    int tilt = addChannel(scanner, "Tilt", ChannelGroup::Tilt, ChannelPreset::PositionTilt);
    scanner.heads[0].panMsb = pan;
    scanner.heads[0].tiltMsb = tilt;
    scanner.heads[0].channels << pan << tilt;
    FixtureLightSolver ss;
    QList<LightEmitter> s1 = ss.solve(scanner, p, makeLive(QByteArray::fromHex("ff8080")), 0.0);
    QList<LightEmitter> s2 = ss.solve(scanner, p, makeLive(QByteArray::fromHex("ffff80")), 0.0);
    QCOMPARE(s1.size(), 1);
    QCOMPARE(s1.at(0).kind, EmitterKind::Effect);
    QVERIFY(!closeVec(s1.at(0).forward, s2.at(0).forward, 1e-3f));
}

void Preview3DContract_Test::contract31_environmentContract()
{
    EnvironmentDesc env;
    QVERIFY(env.collision);
    QCOMPARE(env.mode, EnvironmentMode::Cuboid);
    env.mode = EnvironmentMode::Imported;
    env.name = "room.glb";
    env.collision = true;

    // Imported environment materials: opaque/masked block rays, blended do
    // not; double-sided walls block from both sides.
    QList<CollisionTriangle> triangles;
    CollisionTriangle opaque;
    opaque.a = QVector3D(0, 0, 0); opaque.b = QVector3D(1, 0, 0); opaque.c = QVector3D(0, 1, 0);
    opaque.material = CollisionMaterial::Opaque;
    CollisionTriangle masked = opaque;
    masked.material = CollisionMaterial::Masked;
    masked.a = QVector3D(2, 0, 0); masked.b = QVector3D(3, 0, 0); masked.c = QVector3D(2, 1, 0);
    CollisionTriangle blended = opaque;
    blended.material = CollisionMaterial::Blended;
    blended.a = QVector3D(4, 0, 0); blended.b = QVector3D(5, 0, 0); blended.c = QVector3D(4, 1, 0);
    triangles << opaque << masked << blended;
    CollisionMesh mesh = collisionMeshFromTriangles("env", triangles);
    QCOMPARE(mesh.triangles.size(), 2);
    CollisionWorld world;
    QVERIFY(world.addPrototype("env", mesh));
    world.addInstance(CollisionObjectKey{ CollisionObjectType::Environment, 0, 0 },
                      "env", QQuaternion(), QVector3D());
    QVERIFY(world.anyHit(QVector3D(0.2f, 0.2f, 1), QVector3D(0, 0, -1)));
    QVERIFY(world.anyHit(QVector3D(0.2f, 0.2f, -1), QVector3D(0, 0, 1)));
    QVERIFY(world.anyHit(QVector3D(2.2f, 0.2f, 1), QVector3D(0, 0, -1)));
    QVERIFY(!world.anyHit(QVector3D(4.2f, 0.2f, 1), QVector3D(0, 0, -1)));

    FixtureDescriptor d = makeSpot();
    FixturePlacement p = makePlacement(1);
    FixtureLightSolver solver;
    QList<LightEmitter> e = solver.solve(d, p, makeLive(QByteArray::fromHex("ff")), 0.0);
    QCOMPARE(e.size(), 1);
    QVERIFY(e.at(0).intensity > 0.99);
}

void Preview3DContract_Test::contract32_performanceCap()
{
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    FixtureLiveState live = makeLive(QByteArray::fromHex("ff"));
    int total = 0;
    for (int i = 0; i < 300; ++i)
    {
        FixtureDescriptor d = makeSpot(quint32(i + 1));
        total += solver.solve(d, p, live, 0.0).size();
    }
    QCOMPARE(total, 300);

    FixtureDescriptor matrix;
    matrix.fixtureId = 50;
    matrix.headCount = 200;
    matrix.fixtureType = FixtureType::LEDBarPixels;
    matrix.visualType = FixtureVisualType::Bar;
    matrix.ledCols = 20;
    matrix.ledRows = 10;
    for (int h = 0; h < 200; ++h)
    {
        int dim = addChannel(matrix, QStringLiteral("Pixel %1").arg(h), ChannelGroup::Intensity);
        FixtureHeadDescriptor hd;
        hd.index = h;
        hd.channels << dim;
        hd.intensityMsb = dim;
        matrix.heads << hd;
    }
    QByteArray values(200, char(255));
    FixtureLightSolver ms;
    QList<LightEmitter> e = ms.solve(matrix, p, makeLive(values), 0.0);
    QCOMPARE(e.size(), FixtureLightSolver::kDefaultMaxEmittersPerFixture);
    QVERIFY(ms.lastSolveTruncated());
    QVERIFY(ms.lastSolveEmitterCount() <= FixtureLightSolver::kDefaultMaxEmittersPerFixture);
}

void Preview3DContract_Test::fixtureContractRowsCovered()
{
    const QMetaObject *mo = metaObject();
    QStringList methods;
    for (int i = 0; i < mo->methodCount(); ++i)
        methods << QString::fromLatin1(mo->method(i).name());
    for (int row = 1; row <= 32; ++row)
    {
        const QString prefix = QStringLiteral("contract%1_").arg(row, 2, 10, QLatin1Char('0'));
        const bool found = std::any_of(methods.cbegin(), methods.cend(),
                                       [&prefix](const QString &m) { return m.startsWith(prefix); });
        QVERIFY2(found, qPrintable(QStringLiteral("Missing contract test for row %1").arg(row)));
    }
}

void Preview3DContract_Test::phaseContinuityAcrossSpeedChange()
{
    FixtureDescriptor d = makeSpot();
    int shutter = addChannel(d, "Shutter", ChannelGroup::Shutter);
    d.channels[shutter].capabilities <<
        makeCap(64, 255, "Strobe slow-fast", CapabilityPreset::StrobeSlowToFast);
    d.heads[0].shutters << shutter;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    // Value 64 -> 1 Hz. At t=0.2 phase is 0.2 (on).
    QCOMPARE(solver.solve(d, p, makeLive(QByteArray::fromHex("ff40")), 0.0).size(), 1);
    QCOMPARE(solver.solve(d, p, makeLive(QByteArray::fromHex("ff40")), 0.2).size(), 1);
    // Speed jumps to 20 Hz; phase continues from 0.2 to 0.6 (off) instead of
    // jumping to 0.4 (time * frequency).
    QVERIFY(solver.solve(d, p, makeLive(QByteArray::fromHex("ffff")), 0.22).isEmpty());
}

void Preview3DContract_Test::diagnosticsAreRateLimited()
{
    FixtureDescriptor d = makeSpot();
    int gobo = addChannel(d, "Gobo", ChannelGroup::Gobo);
    d.channels[gobo].capabilities <<
        makeCap(0, 255, "Missing", CapabilityPreset::GoboMacro, CapabilityType::Picture,
                QVariantList() << QStringLiteral("/nonexistent/gobo.svg"));
    d.heads[0].channels << gobo;
    FixtureLightSolver solver;
    FixturePlacement p = makePlacement(1);
    FixtureLiveState live = makeLive(QByteArray::fromHex("ffff"));
    solver.solve(d, p, live, 0.0);
    solver.solve(d, p, live, 0.1);
    solver.solve(d, p, live, 0.2);
    int matching = 0;
    for (const QString &diag : solver.diagnostics())
        if (diag.contains("gobo image not found"))
            ++matching;
    QCOMPARE(matching, 1);
}

QTEST_MAIN(Preview3DContract_Test)
