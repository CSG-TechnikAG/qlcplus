/*
  Q Light Controller Plus
  vcvisualsproperties.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "vcvisualsproperties.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

#include "doc.h"
#include "mmvisual.h"
#include "vcvisuals.h"
#include "visuals/screenpanel.h"
#include "visuals/visualmanager.h"

/** What a world looks like, in the words of the user. */
static QString familyText(int family)
{
    static const char *texts[MusicMode::SceneFamilyCount] = {
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Dark space"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Tunnel"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Lines and solids"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Grids"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Particles"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Ink and smoke"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Nebula and stars"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Kaleidoscope"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Fractals"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Liquid chrome"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Aurora and waves"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Glitches"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Level bars"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Mirror of the lights"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Big words"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Out-of-focus lights"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Embers"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Rain"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Under water"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Horizon with sun or moon"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Large object"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Field of cubes"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Crystals"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Cells"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Circuit board"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Orbits"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Spiral"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Star streaks"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "City flight"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Canyon flight"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Fireworks"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Lightning"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Plasma"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Fire"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Mirror ball"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Laser fans"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Text characters"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Data streams"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "80s sunset"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Dance floor"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Oil light show"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Waveform"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Ridges"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Drum pads"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Piano roll"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "One light per stem"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Oscilloscope"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Arches of light"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Logo"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Poster") };
    return QCoreApplication::translate("VCVisualsProperties", texts[family]);
}

VCVisualsProperties::VCVisualsProperties(VCVisuals *widget)
    : QDialog(widget)
    , m_widget(widget)
{
    setWindowTitle(tr("Visuals properties"));
    resize(QSize(620, 600));
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);
    layout->addWidget(m_tabs, 1);
    buildScreensPage();
    buildVisualsPage();
    buildWorldsPage();
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &VCVisualsProperties::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &VCVisualsProperties::reject);
    layout->addWidget(buttons);
}

void VCVisualsProperties::buildScreensPage()
{
    QWidget *page = new QWidget(m_tabs);
    QVBoxLayout *layout = new QVBoxLayout(page);
    QLabel *hint = new QLabel(tr("The screens belong to the room and are saved with the project. Changes here count at once. "
                                 "In the 3D Preview you can also drag them into place."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    ScreenPanel *panel = new ScreenPanel(VisualManager::instance(), page);
    panel->setPopOutVisible(false);     // this dialog would block the window; the widget has a button
    layout->addWidget(panel, 1);
    m_tabs->addTab(page, tr("Screens"));
}

void VCVisualsProperties::buildVisualsPage()
{
    const VisualOptions &o = VisualManager::instance()->scene()->options();
    QWidget *page = new QWidget(m_tabs);
    QVBoxLayout *layout = new QVBoxLayout(page);
    QFormLayout *form = new QFormLayout();
    m_name = new QLineEdit(m_widget->caption(), page);
    m_name->setObjectName("visualsName");
    form->addRow(tr("Name of the widget"), m_name);
    layout->addLayout(form);

    m_event = new QComboBox(page);
    m_event->setObjectName("event");
    m_event->addItems(QStringList() << tr("None") << tr("Birthday") << tr("Wedding") << tr("New Year"));
    m_event->setCurrentIndex(o.event);
    form->addRow(tr("Occasion"), m_event);
    m_night = new QComboBox(page);
    m_night->setObjectName("night");
    m_night->addItems(QStringList() << tr("Not set: only the songs count") << tr("Warm-up: calm pictures") << tr("Peak time: everything open")
                                    << tr("After hours: dark and slow") << tr("Closing"));
    m_night->setCurrentIndex(o.night);
    form->addRow(tr("Part of the evening"), m_night);
    QHBoxLayout *logoRow = new QHBoxLayout();
    m_logo = new QLineEdit(o.logo.isEmpty() ? QString() : VisualManager::instance()->doc()->denormalizeComponentPath(o.logo), page);
    m_logo->setObjectName("logo");
    m_logo->setPlaceholderText(tr("None"));
    m_logo->setToolTip(tr("Your logo now and then opens or closes a song. Light on dark, dark on light or with a transparent background."));
    m_logo->setClearButtonEnabled(true);
    logoRow->addWidget(m_logo, 1);
    QPushButton *browse = new QPushButton(tr("Choose..."), page);
    browse->setAutoDefault(false);
    connect(browse, &QPushButton::clicked, this, [this]()
    {
        const QString path = QFileDialog::getOpenFileName(this, tr("Logo"), m_logo->text(), tr("Pictures (*.png *.svg *.jpg *.jpeg *.webp *.bmp)"));
        if (path.isEmpty() == false)
            m_logo->setText(path);
    });
    logoRow->addWidget(browse);
    form->addRow(tr("Logo"), logoRow);

    auto box = [&](const char *name, const QString &text, bool on)
    {
        QCheckBox *check = new QCheckBox(text, page);
        check->setObjectName(name);
        check->setChecked(on);
        layout->addWidget(check);
        return check;
    };
    m_followBlackout = box("followBlackout", tr("The blackout of the lights darkens the screens as well"), o.followBlackout);
    m_stoppedCard = box("stoppedCard", tr("Music stopped: show the calm idle picture instead of black"), o.stoppedCard);
    m_idleCard = box("idleCard", tr("No music at all: show the calm idle picture instead of black"), o.idleCard);
    layout->addStretch(1);
    m_tabs->addTab(page, tr("Visuals"));
}

/** 47 worlds need a page of their own, in the groups of the catalog. */
void VCVisualsProperties::buildWorldsPage()
{
    using namespace MusicMode;
    const VisualOptions &o = VisualManager::instance()->scene()->options();
    static const struct { const char *name; QVector<int> families; } groups[] = {
        { QT_TR_NOOP("Calm"), { SceneVoid, SceneFluid, SceneCosmos, SceneFractal, SceneOrganic, SceneBokeh, SceneEmbers, SceneRain,
                                SceneUnderwater, SceneHorizon } },
        { QT_TR_NOOP("Shapes"), { SceneGeometry, SceneLattice, SceneKaleido, SceneMonolith, SceneCubeField, SceneCrystal, SceneVoronoi,
                                  SceneCircuit, SceneOrbitals, SceneSpiral } },
        { QT_TR_NOOP("Speed"), { SceneTunnel, SceneWarp, SceneCityFly, SceneCanyon } },
        { QT_TR_NOOP("Party"), { SceneParticles, SceneLiquid, SceneFireworks, SceneLightningArc, ScenePlasma, SceneFire, SceneDiscoBall,
                                 SceneLaserSim } },
        { QT_TR_NOOP("Digital"), { SceneGlitch, SceneAscii, SceneDataStream } },
        { QT_TR_NOOP("Retro"), { SceneSynthwave, SceneDanceFloor, SceneOilLights } },
        { QT_TR_NOOP("The music itself"), { SceneSpectrum, SceneWaveform, SceneRidgeline, ScenePadGrid, ScenePianoRoll, SceneStemOrbs,
                                            SceneOscilloscope } },
        { QT_TR_NOOP("Light show"), { SceneRigEcho, SceneBeamCathedral } } };

    QWidget *page = new QWidget(m_tabs);
    QVBoxLayout *layout = new QVBoxLayout(page);
    QHBoxLayout *top = new QHBoxLayout();
    QLabel *hint = new QLabel(tr("The show picks what suits the song, from the worlds that are ticked."), page);
    hint->setWordWrap(true);
    top->addWidget(hint, 1);
    for (bool on : { true, false })
    {
        QPushButton *button = new QPushButton(on ? tr("All") : tr("None"), page);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, [this, on]()
        {
            for (QCheckBox *check : m_families)
                check->setChecked(on);
        });
        top->addWidget(button);
    }
    layout->addLayout(top);
    QScrollArea *area = new QScrollArea(page);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    QWidget *list = new QWidget(area);
    QVBoxLayout *column = new QVBoxLayout(list);
    for (const auto &g : groups)
    {
        QGroupBox *box = new QGroupBox(tr(g.name), list);
        QGridLayout *grid = new QGridLayout(box);
        for (int i = 0; i < 3; i++)
            grid->setColumnStretch(i, 1);
        for (int i = 0; i < g.families.size(); i++)
        {
            const int f = g.families.at(i);
            QCheckBox *check = new QCheckBox(familyText(f), box);
            check->setObjectName("family" + sceneFamilyName(f));
            check->setChecked(o.families & sceneBit(f));
            grid->addWidget(check, i / 3, i % 3);
            m_families.insert(f, check);
        }
        column->addWidget(box);
    }
    column->addStretch(1);
    area->setWidget(list);
    layout->addWidget(area, 1);
    m_tabs->addTab(page, tr("Worlds"));
}

void VCVisualsProperties::accept()
{
    ScreenScene *scene = VisualManager::instance()->scene();
    // brightness and safe mode may have moved in the meantime
    VisualOptions o = scene->options();
    for (QMap<int, QCheckBox *>::const_iterator it = m_families.constBegin(); it != m_families.constEnd(); ++it)
        o.families = it.value()->isChecked() ? o.families | MusicMode::sceneBit(it.key()) : o.families & ~MusicMode::sceneBit(it.key());
    const QString logo = m_logo->text().trimmed();
    if (logo.isEmpty() == false && VisualManager::loadLogo(logo).isNull())
    {
        QMessageBox::warning(this, windowTitle(), tr("This file is no picture that can be used as a logo:\n%1").arg(logo));
        return;
    }
    o.logo = logo.isEmpty() ? QString() : VisualManager::instance()->doc()->normalizeComponentPath(logo);
    o.event = m_event->currentIndex();
    o.night = m_night->currentIndex();
    o.followBlackout = m_followBlackout->isChecked();
    o.stoppedCard = m_stoppedCard->isChecked();
    o.idleCard = m_idleCard->isChecked();
    scene->setOptions(o);
    if (m_name->text().trimmed().isEmpty() == false)
        m_widget->setCaption(m_name->text().trimmed());
    QDialog::accept();
}
