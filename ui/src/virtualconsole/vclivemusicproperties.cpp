/*
  Q Light Controller Plus
  vclivemusicproperties.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSlider>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include "vclivemusicproperties.h"
#include "inputselectionwidget.h"
#include "livemusicengine.h"
#include "qlcchannel.h"
#include "channelsgroup.h"
#include "fixturegroup.h"
#include "scenevalue.h"
#include "fixture.h"
#include "doc.h"
#include "vclivemusic.h"
#include "musicmodeengine.h"
#include "mmvisual.h"
#include "visuals/screenpanel.h"
#include "visuals/visualmanager.h"
#include "musicdataserver.h"
#include "musicplaylistplayer.h"
#include "musicplaylistdialog.h"
#include "mmprofiles.h"
#include "mmtypes.h"

#define KColumnName  0
#define KColumnRole  1

// items of the fixture tree: fixture (id) > function > channel (index)
static const int KFunctionRole = Qt::UserRole + 1;  //!< function of a channel or of a line
static const int KGroupKindRole = Qt::UserRole + 2; //!< GroupKind of a line in the group tree

enum GroupKind { GroupFunction = 1, GroupChannels, GroupFixtures };

enum ChannelFunction
{
    FunctionBrightness = 0, FunctionColour, FunctionMovement, FunctionStrobe, FunctionGobo,
    FunctionPrism, FunctionBeam, FunctionOther, FunctionCount
};

static QString functionName(int function)
{
    switch (function)
    {
        case FunctionBrightness: return VCLiveMusicProperties::tr("Brightness");
        case FunctionColour: return VCLiveMusicProperties::tr("Colour");
        case FunctionMovement: return VCLiveMusicProperties::tr("Pan / tilt");
        case FunctionStrobe: return VCLiveMusicProperties::tr("Shutter / strobe");
        case FunctionGobo: return VCLiveMusicProperties::tr("Gobo");
        case FunctionPrism: return VCLiveMusicProperties::tr("Prism");
        case FunctionBeam: return VCLiveMusicProperties::tr("Zoom / focus");
        default: return VCLiveMusicProperties::tr("Other");
    }
}

static int channelFunction(const LiveMusic::ChannelInfo &info)
{
    switch (info.group)
    {
        case QLCChannel::Intensity: return info.colour == QLCChannel::NoColour ? FunctionBrightness : FunctionColour;
        case QLCChannel::Colour: return FunctionColour;
        case QLCChannel::Pan:
        case QLCChannel::Tilt: return FunctionMovement;
        case QLCChannel::Shutter: return FunctionStrobe;
        case QLCChannel::Gobo: return FunctionGobo;
        case QLCChannel::Prism: return FunctionPrism;
        case QLCChannel::Beam: return FunctionBeam;
        default: return FunctionOther;
    }
}

VCLiveMusicProperties::VCLiveMusicProperties(VCLiveMusic *widget, Doc *doc)
    : QDialog(widget)
    , m_widget(widget)
    , m_doc(doc)
    , m_currentIndex(-1)
    , m_updating(false)
    , m_savePending(false)
{
    Q_ASSERT(widget != NULL);
    Q_ASSERT(doc != NULL);

    setWindowTitle(tr("Live Music properties"));
    resize(QSize(900, 620));
    buildUi();
    loadPresets();
}

VCLiveMusicProperties::~VCLiveMusicProperties()
{
    for (VCLiveMusicPreset *preset : m_presets)
        delete preset;
    m_presets.clear();
}

QWidget *VCLiveMusicProperties::addPage(const QString &title)
{
    QScrollArea *area = new QScrollArea(m_tabs);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    QWidget *page = new QWidget(area);
    page->setLayout(new QVBoxLayout());
    area->setWidget(page);
    m_tabs->addTab(area, title);
    return page;
}

void VCLiveMusicProperties::showRow(QWidget *field, bool visible)
{
    field->setVisible(visible);
    QWidget *box = field->parentWidget();
    QFormLayout *form = box != NULL ? qobject_cast<QFormLayout *>(box->layout()) : NULL;
    if (form != NULL && form->labelForField(field) != NULL)
        form->labelForField(field)->setVisible(visible);
}

/** Slider and value next to each other, as one field of a form. */
static QWidget *sliderRow(QWidget *parent, QSlider *&slider, QLabel *&label)
{
    QWidget *row = new QWidget(parent);
    QHBoxLayout *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    slider = new QSlider(Qt::Horizontal, row);
    slider->setRange(0, 100);
    label = new QLabel(row);
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    label->setMinimumWidth(38);
    layout->addWidget(slider, 1);
    layout->addWidget(label);
    return row;
}

void VCLiveMusicProperties::buildPresetList(QWidget *parent)
{
    QVBoxLayout *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->addWidget(new QLabel(tr("Presets"), parent));
    m_presetList = new QListWidget(parent);
    m_presetList->setMinimumWidth(190);
    layout->addWidget(m_presetList, 1);

    m_nameEdit = new QLineEdit(parent);
    m_nameEdit->setPlaceholderText(tr("Name of the preset"));
    m_nameEdit->setToolTip(tr("Name of the selected preset"));
    layout->addWidget(m_nameEdit);
    m_presetWidgets << m_nameEdit;

    QHBoxLayout *buttons = new QHBoxLayout();
    QPushButton *addButton = new QPushButton(tr("Add"), parent);
    QPushButton *dupButton = new QPushButton(tr("Duplicate"), parent);
    QPushButton *removeButton = new QPushButton(tr("Remove"), parent);
    connect(addButton, &QPushButton::clicked, this, &VCLiveMusicProperties::slotAddPreset);
    connect(dupButton, &QPushButton::clicked, this, &VCLiveMusicProperties::slotDuplicatePreset);
    connect(removeButton, &QPushButton::clicked, this, &VCLiveMusicProperties::slotRemovePreset);
    for (QPushButton *b : { addButton, dupButton, removeButton })
        buttons->addWidget(b);
    layout->addLayout(buttons);
    m_presetWidgets << dupButton << removeButton;
}

void VCLiveMusicProperties::buildShowPage()
{
    QWidget *page = addPage(tr("Show"));
    QVBoxLayout *layout = static_cast<QVBoxLayout *>(page->layout());
    m_presetWidgets << page;

    QWidget *engineBox = new QWidget(page);
    QFormLayout *engineForm = new QFormLayout(engineBox);
    engineForm->setContentsMargins(0, 0, 0, 0);
    m_engineCombo = new QComboBox(engineBox);
    m_engineCombo->addItem(tr("Music Mode"), int(LiveMusicConceptSettings::EngineConcept));
    m_engineCombo->addItem(tr("Classic"), int(LiveMusicConceptSettings::EngineClassic));
    m_engineCombo->setToolTip(tr("Music Mode builds the show from the structure of the song, the roles of the fixtures "
                                 "and their positions in the 3D view. Classic is the earlier engine."));
    engineForm->addRow(tr("Engine"), m_engineCombo);
    layout->addWidget(engineBox);

    // Music Mode
    QGroupBox *conceptBox = new QGroupBox(tr("Style"), page);
    m_conceptBox = conceptBox;
    QFormLayout *form = new QFormLayout(conceptBox);
    m_venueCombo = new QComboBox(conceptBox);
    m_venueCombo->addItem(tr("Home (gentle, no blinders, no fog)"), int(MusicMode::VenueHome));
    m_venueCombo->addItem(tr("Event / wedding (moderate)"), int(MusicMode::VenueEvent));
    m_venueCombo->addItem(tr("Club (full dynamics)"), int(MusicMode::VenueClub));
    m_venueCombo->addItem(tr("Stage (maximum)"), int(MusicMode::VenueStage));
    form->addRow(tr("Venue"), m_venueCombo);
    m_genreCombo = new QComboBox(conceptBox);
    m_genreCombo->addItem(tr("Auto (from track data)"), -1);
    for (int g = 0; g < MusicMode::GenreCount; g++)
        m_genreCombo->addItem(MusicMode::genreName(g), g);
    form->addRow(tr("Genre"), m_genreCombo);
    m_paletteCombo = new QComboBox(conceptBox);
    m_paletteCombo->addItem(tr("Auto (mood, genre, key)"), QString());
    for (const MusicMode::Palette &pal : MusicMode::paletteLibrary())
        m_paletteCombo->addItem(pal.id, pal.id);
    m_paletteCombo->setToolTip(tr("Auto: every part of a song (verse, build, drop, ...) gets its own colours, all of them "
                                  "match the song. A fixed palette is used for the whole song."));
    form->addRow(tr("Colours"), m_paletteCombo);
    m_harmonicCheck = new QCheckBox(tr("Prefer colours that match the musical key"), conceptBox);
    m_harmonicCheck->setToolTip(tr("The mood and the genre still decide which colours are possible"));
    form->addRow(QString(), m_harmonicCheck);
    m_varietyCheck = new QCheckBox(tr("A different show every time a song is played"), conceptBox);
    form->addRow(QString(), m_varietyCheck);
    m_showControlsCheck = new QCheckBox(tr("Show the live sliders in the widget"), conceptBox);
    m_showControlsCheck->setToolTip(tr("Pattern and colour variance, energy, flash limit, pulse, darkness, speed and LED bars"));
    form->addRow(QString(), m_showControlsCheck);
    layout->addWidget(conceptBox);

    // both engines
    QGroupBox *powerBox = new QGroupBox(tr("Power and movement"), page);
    QFormLayout *powerForm = new QFormLayout(powerBox);
    QWidget *energyRow = sliderRow(powerBox, m_energySlider, m_energyLabel);
    energyRow->setToolTip(tr("The basic mood: calm on the left, wild on the right. For changes during the show use the "
                             "live sliders of the widget."));
    powerForm->addRow(tr("Excitement"), energyRow);
    m_energyBiasSpin = new QSpinBox(powerBox);
    m_energyBiasSpin->setRange(-2, 2);
    m_energyBiasSpin->setToolTip(tr("Shifts the energy band up or down"));
    powerForm->addRow(tr("Energy bias"), m_energyBiasSpin);
    powerForm->addRow(tr("Maximum brightness"), sliderRow(powerBox, m_intensitySlider, m_intensityLabel));
    m_allowMovement = new QCheckBox(tr("Move the heads (pan / tilt)"), powerBox);
    powerForm->addRow(tr("Movement"), m_allowMovement);
    powerForm->addRow(tr("Movement range"), sliderRow(powerBox, m_movementRangeSlider, m_movementRangeLabel));
    m_movementCombo = new QComboBox(powerBox);
    for (int style : { LiveMusic::MoveAuto, LiveMusic::MoveSweep, LiveMusic::MoveCircle, LiveMusic::MoveFan,
                       LiveMusic::MoveFigure8, LiveMusic::MoveBallyhoo, LiveMusic::MoveStatic, LiveMusic::MovePath })
        m_movementCombo->addItem(LiveMusic::movementStyleName(style), style);
    powerForm->addRow(tr("Movement pattern"), m_movementCombo);
    layout->addWidget(powerBox);

    // Classic
    QGroupBox *classicBox = new QGroupBox(tr("Classic engine"), page);
    m_classicBox = classicBox;
    QFormLayout *classicForm = new QFormLayout(classicBox);
    m_styleCombo = new QComboBox(classicBox);
    for (int style : { LiveMusic::StyleAuto, LiveMusic::StyleParty, LiveMusic::StyleEDM, LiveMusic::StyleRock,
                       LiveMusic::StylePop, LiveMusic::StyleHipHop, LiveMusic::StyleMetal, LiveMusic::StyleJazz,
                       LiveMusic::StyleReggae, LiveMusic::StyleAcoustic })
        m_styleCombo->addItem(LiveMusic::styleName(style), style);
    classicForm->addRow(tr("Music style"), m_styleCombo);
    m_changeBarsCombo = new QComboBox(classicBox);
    m_changeBarsCombo->addItem(tr("Every bar"), 1);
    for (int bars : { 2, 4, 8, 16 })
        m_changeBarsCombo->addItem(tr("Every %1 bars").arg(bars), bars);
    classicForm->addRow(tr("Change look"), m_changeBarsCombo);
    m_colorModeCombo = new QComboBox(classicBox);
    for (int mode = LiveMusic::ColorAuto; mode <= LiveMusic::ColorOcean; mode++)
        m_colorModeCombo->addItem(LiveMusic::colorModeName(mode), mode);
    classicForm->addRow(tr("Colour scheme"), m_colorModeCombo);

    QWidget *colorRow = new QWidget(classicBox);
    QHBoxLayout *colorLayout = new QHBoxLayout(colorRow);
    colorLayout->setContentsMargins(0, 0, 0, 0);
    m_primaryButton = new QPushButton(colorRow);
    m_secondaryButton = new QPushButton(colorRow);
    QPushButton *primaryAuto = new QPushButton(tr("Reset"), colorRow);
    QPushButton *secondaryAuto = new QPushButton(tr("Reset"), colorRow);
    connect(primaryAuto, &QPushButton::clicked, this, &VCLiveMusicProperties::slotPrimaryClearClicked);
    connect(secondaryAuto, &QPushButton::clicked, this, &VCLiveMusicProperties::slotSecondaryClearClicked);
    for (QPushButton *b : { m_primaryButton, primaryAuto, m_secondaryButton, secondaryAuto })
        colorLayout->addWidget(b);
    colorLayout->addStretch(1);
    classicForm->addRow(tr("Duotone colours"), colorRow);

    QWidget *useRow = new QWidget(classicBox);
    QGridLayout *useLayout = new QGridLayout(useRow);
    useLayout->setContentsMargins(0, 0, 0, 0);
    m_allowColor = new QCheckBox(tr("Colours / colour wheels"), useRow);
    m_allowGobo = new QCheckBox(tr("Gobos"), useRow);
    m_allowPrism = new QCheckBox(tr("Prism"), useRow);
    m_allowBeam = new QCheckBox(tr("Beam / zoom / focus"), useRow);
    useLayout->addWidget(m_allowColor, 0, 0);
    useLayout->addWidget(m_allowBeam, 0, 1);
    useLayout->addWidget(m_allowGobo, 1, 0);
    useLayout->addWidget(m_allowPrism, 1, 1);
    classicForm->addRow(tr("Use"), useRow);
    layout->addWidget(classicBox);
    layout->addStretch(1);
}

void VCLiveMusicProperties::buildEffectsPage()
{
    QWidget *page = addPage(tr("Effects && safety"));
    QVBoxLayout *layout = static_cast<QVBoxLayout *>(page->layout());
    m_presetWidgets << page;

    QGroupBox *strobeBox = new QGroupBox(tr("Strobe and flashes"), page);
    QFormLayout *strobeForm = new QFormLayout(strobeBox);
    m_allowStrobe = new QCheckBox(tr("Use strobe in builds and drops"), strobeBox);
    strobeForm->addRow(QString(), m_allowStrobe);
    m_maxStrobeSpin = new QDoubleSpinBox(strobeBox);
    m_maxStrobeSpin->setRange(0.0, 30.0);
    m_maxStrobeSpin->setDecimals(1);
    m_maxStrobeSpin->setSingleStep(0.5);
    m_maxStrobeSpin->setSuffix(" s");
    m_maxStrobeSpin->setValue(3.0);
    m_maxStrobeSpin->setToolTip(tr("Longest strobe in one go (0 disables strobe)"));
    strobeForm->addRow(tr("Longest strobe"), m_maxStrobeSpin);
    m_flashRow = new QWidget(strobeBox);
    QHBoxLayout *flashLayout = new QHBoxLayout(m_flashRow);
    flashLayout->setContentsMargins(0, 0, 0, 0);
    m_expertFlashCheck = new QCheckBox(tr("More than 3 flashes per second (club / stage only)"), m_flashRow);
    m_expertFlashSpin = new QDoubleSpinBox(m_flashRow);
    m_expertFlashSpin->setRange(3.0, 10.0);
    m_expertFlashSpin->setDecimals(1);
    m_expertFlashSpin->setSingleStep(0.5);
    m_expertFlashSpin->setSuffix(" Hz");
    flashLayout->addWidget(m_expertFlashCheck);
    flashLayout->addWidget(m_expertFlashSpin);
    flashLayout->addStretch(1);
    m_flashRow->setToolTip(tr("Top end of the flash limit slider. Large red areas always stay at 3 flashes per second. More "
                              "than 3 can trigger seizures in people with photosensitive epilepsy: warn the audience."));
    strobeForm->addRow(tr("Expert"), m_flashRow);
    m_riserLimitCheck = new QCheckBox(tr("Same limit for the strobe that rises into a drop"), strobeBox);
    m_riserLimitCheck->setObjectName("riserLimitCheck");
    m_riserLimitCheck->setToolTip(tr("On: the strobe gets faster up to the flash limit. Off: it follows the kicks of the "
                                     "riser, up to 10 flashes per second (club/stage only). More than 3 flashes per "
                                     "second can trigger seizures in people with photosensitive epilepsy: warn the audience."));
    strobeForm->addRow(QString(), m_riserLimitCheck);
    layout->addWidget(strobeBox);

    QGroupBox *fogBox = new QGroupBox(tr("Fog and haze"), page);
    QFormLayout *fogForm = new QFormLayout(fogBox);
    m_allowSmoke = new QCheckBox(tr("Use the fog machine automatically"), fogBox);
    fogForm->addRow(QString(), m_allowSmoke);
    m_fogCheck = new QCheckBox(tr("Also in the home and event venues"), fogBox);
    fogForm->addRow(QString(), m_fogCheck);
    m_maxFogSpin = new QDoubleSpinBox(fogBox);
    m_maxFogSpin->setRange(0.0, 30.0);
    m_maxFogSpin->setDecimals(1);
    m_maxFogSpin->setSingleStep(0.5);
    m_maxFogSpin->setSuffix(" s");
    m_maxFogSpin->setValue(3.0);
    m_maxFogSpin->setToolTip(tr("Hard limit for total fog/haze output per song (0 disables fog)"));
    fogForm->addRow(tr("Most fog per song"), m_maxFogSpin);
    m_atmosphereCheck = new QCheckBox(tr("There is haze in the air (beam looks)"), fogBox);
    fogForm->addRow(QString(), m_atmosphereCheck);
    layout->addWidget(fogBox);

    m_fullBlackoutCheck = new QCheckBox(tr("The BO button switches really everything off (no dim rest light)"), page);
    layout->addWidget(m_fullBlackoutCheck);
    layout->addStretch(1);
}

void VCLiveMusicProperties::buildFixturePage()
{
    // the tree scrolls by itself
    QWidget *page = new QWidget(m_tabs);
    QVBoxLayout *layout = new QVBoxLayout(page);
    m_tabs->addTab(page, tr("Fixtures"));
    m_presetWidgets << page;

    QLabel *hint = new QLabel(tr("The light show only uses what is ticked. Everything else is never touched and "
                                 "stays with your scenes, faders and chasers."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    QSplitter *lists = new QSplitter(Qt::Horizontal, page);
    lists->setChildrenCollapsible(false);
    m_groupTree = new QTreeWidget(lists);
    m_groupTree->setObjectName("groupTree");
    m_groupTree->setHeaderLabels(QStringList() << tr("Groups"));
    m_groupTree->setUniformRowHeights(true);
    m_groupTree->setMinimumWidth(170);
    m_groupTree->setToolTip(tr("Lock or allow many channels at once: a function on the whole stage, or a channel group or "
                               "fixture group of this project"));
    lists->addWidget(m_groupTree);
    m_fixtureTree = new QTreeWidget(lists);
    m_fixtureTree->setObjectName("fixtureTree");
    m_fixtureTree->setColumnCount(2);
    m_fixtureTree->setHeaderLabels(QStringList() << tr("Fixture / channel") << tr("Role"));
    m_fixtureTree->header()->setSectionResizeMode(KColumnName, QHeaderView::Stretch);
    m_fixtureTree->header()->setSectionResizeMode(KColumnRole, QHeaderView::ResizeToContents);
    m_fixtureTree->setUniformRowHeights(true);
    lists->addWidget(m_fixtureTree);
    lists->setStretchFactor(0, 0);
    lists->setStretchFactor(1, 1);
    lists->setSizes(QList<int>() << 190 << 430);
    layout->addWidget(lists, 1);

    QGroupBox *box = new QGroupBox(tr("Selected fixture"), page);
    QVBoxLayout *boxLayout = new QVBoxLayout(box);
    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->addWidget(new QLabel(tr("Channels:"), box));
    QPushButton *showChannels = new QPushButton(tr("Light only"), box);
    showChannels->setToolTip(tr("Only the channels the light show knows how to use"));
    QPushButton *allChannels = new QPushButton(tr("All"), box);
    QPushButton *clearChannels = new QPushButton(tr("None"), box);
    connect(showChannels, &QPushButton::clicked, this, &VCLiveMusicProperties::slotSelectShowChannels);
    connect(allChannels, &QPushButton::clicked, this, &VCLiveMusicProperties::slotSelectAllChannels);
    connect(clearChannels, &QPushButton::clicked, this, &VCLiveMusicProperties::slotClearChannels);
    for (QPushButton *b : { showChannels, allChannels, clearChannels })
        buttons->addWidget(b);
    buttons->addStretch(1);
    boxLayout->addLayout(buttons);

    QHBoxLayout *columns = new QHBoxLayout();
    QWidget *leftBox = new QWidget(box);
    QFormLayout *leftForm = new QFormLayout(leftBox);
    leftForm->setContentsMargins(0, 0, 0, 0);
    m_fixtureIntensity = new QSpinBox(leftBox);
    m_fixtureIntensity->setRange(0, 100);
    m_fixtureIntensity->setSuffix(" %");
    leftForm->addRow(tr("Maximum brightness"), m_fixtureIntensity);
    m_fixtureRoleCombo = new QComboBox(leftBox);
    m_fixtureRoleCombo->addItem(tr("Auto"), int(MusicMode::RoleAuto));
    m_fixtureRoleCombo->setToolTip(tr("What the fixture does in the show. Auto: from its type and position"));
    for (int r = 0; r < MusicMode::RoleCount; r++)
        m_fixtureRoleCombo->addItem(MusicMode::roleName(r), r);
    leftForm->addRow(tr("Role"), m_fixtureRoleCombo);
    m_fixtureClassCombo = new QComboBox(leftBox);
    m_fixtureClassCombo->addItem(tr("Auto"), -1);
    m_fixtureClassCombo->setToolTip(tr("What kind of light it is. Auto: from the fixture definition"));
    for (int c = 1; c < MusicMode::ClassCount; c++)
        m_fixtureClassCombo->addItem(MusicMode::fixtureClassName(c), c);
    leftForm->addRow(tr("Type"), m_fixtureClassCombo);
    columns->addWidget(leftBox, 1);

    QWidget *rightBox = new QWidget(box);
    QFormLayout *rightForm = new QFormLayout(rightBox);
    rightForm->setContentsMargins(8, 0, 0, 0);
    m_fixtureMovement = new QSpinBox(rightBox);
    m_fixtureMovement->setRange(0, 100);
    m_fixtureMovement->setSuffix(" %");
    rightForm->addRow(tr("Movement range"), m_fixtureMovement);
    m_invertPan = new QCheckBox(tr("Invert pan"), rightBox);
    m_invertTilt = new QCheckBox(tr("Invert tilt"), rightBox);
    rightForm->addRow(QString(), m_invertPan);
    rightForm->addRow(QString(), m_invertTilt);
    columns->addWidget(rightBox, 1);
    boxLayout->addLayout(columns);
    layout->addWidget(box);

    connect(m_fixtureRoleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &VCLiveMusicProperties::slotFixtureControlsChanged);
    connect(m_fixtureClassCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &VCLiveMusicProperties::slotFixtureControlsChanged);
}

void VCLiveMusicProperties::buildRoomPage()
{
    QWidget *page = addPage(tr("Room"));
    QVBoxLayout *layout = static_cast<QVBoxLayout *>(page->layout());
    m_presetWidgets << page;
    m_roomNote = new QLabel(tr("The Classic engine does not use the room."), page);
    layout->addWidget(m_roomNote);

    m_roomPage = new QWidget(page);
    QVBoxLayout *roomLayout = new QVBoxLayout(m_roomPage);
    roomLayout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_roomPage);
    layout->addStretch(1);
    QLabel *note = new QLabel(tr("Positions are metres in the 3D view (Stage Geometry).\n"
                                 "The DJ booth can also be dragged in the 3D Preview."), m_roomPage);
    note->setWordWrap(true);
    roomLayout->addWidget(note);

    auto metres = [](QWidget *parent, double low, double high, double step)
    {
        QDoubleSpinBox *spin = new QDoubleSpinBox(parent);
        spin->setRange(low, high);
        spin->setDecimals(2);
        spin->setSingleStep(step);
        spin->setSuffix(" m");
        return spin;
    };
    QGroupBox *djBox = new QGroupBox(tr("DJ booth"), m_roomPage);
    QFormLayout *djForm = new QFormLayout(djBox);
    m_customDjCheck = new QCheckBox(tr("Not in the middle of the front edge of the stage"), djBox);
    djForm->addRow(QString(), m_customDjCheck);
    m_djXSpin = metres(djBox, -100.0, 100.0, 0.1);
    m_djYSpin = metres(djBox, -100.0, 100.0, 0.1);
    djForm->addRow(tr("Position X"), m_djXSpin);
    djForm->addRow(tr("Position Y"), m_djYSpin);
    roomLayout->addWidget(djBox);

    QGroupBox *audienceBox = new QGroupBox(tr("Audience"), m_roomPage);
    QFormLayout *audienceForm = new QFormLayout(audienceBox);
    m_audienceCombo = new QComboBox(audienceBox);
    m_audienceCombo->addItem(tr("In front of the stage (+Y)"), 1);
    m_audienceCombo->addItem(tr("Behind the stage origin (-Y)"), -1);
    audienceForm->addRow(tr("Where"), m_audienceCombo);
    QWidget *eyeRow = new QWidget(audienceBox);
    QHBoxLayout *eyeLayout = new QHBoxLayout(eyeRow);
    eyeLayout->setContentsMargins(0, 0, 0, 0);
    m_eyeLowSpin = metres(eyeRow, 0.5, 3.0, 0.05);
    m_eyeHighSpin = metres(eyeRow, 0.5, 3.0, 0.05);
    eyeLayout->addWidget(m_eyeLowSpin);
    eyeLayout->addWidget(new QLabel(tr("to"), eyeRow));
    eyeLayout->addWidget(m_eyeHighSpin);
    eyeLayout->addStretch(1);
    eyeRow->setToolTip(tr("No narrow beams at this height above the audience"));
    audienceForm->addRow(tr("Eye level"), eyeRow);
    roomLayout->addWidget(audienceBox);
}

void VCLiveMusicProperties::buildMusicPage()
{
    QWidget *page = addPage(tr("Music sources"));
    QVBoxLayout *layout = static_cast<QVBoxLayout *>(page->layout());

    QGroupBox *playlistBox = new QGroupBox(tr("Planned show"), page);
    QVBoxLayout *playlistLayout = new QVBoxLayout(playlistBox);
    QLabel *info = new QLabel(tr("Play fully analysed songs exported by Stem Mixer (.smpkg) from a playlist. "
                                 "Imported songs are also recognised when DJ software plays them."), playlistBox);
    info->setWordWrap(true);
    playlistLayout->addWidget(info);
    QPushButton *playlistButton = new QPushButton(tr("Playlist (%1 songs)...")
                                                  .arg(MusicPlaylistPlayer::instance()->count()), playlistBox);
    connect(playlistButton, &QPushButton::clicked, this, [this]() { MusicPlaylistDialog::showPlaylist(this); });
    playlistLayout->addWidget(playlistButton, 0, Qt::AlignLeft);
    layout->addWidget(playlistBox);

    MusicDataServer *server = MusicDataServer::instance();
    QGroupBox *serverBox = new QGroupBox(tr("Live data (for all Live Music widgets)"), page);
    QFormLayout *form = new QFormLayout(serverBox);
    m_serverEnabled = new QCheckBox(tr("Accept data from DJ software, SongRequest and others"), serverBox);
    m_serverEnabled->setChecked(server->enabled());
    form->addRow(QString(), m_serverEnabled);
    m_serverBind = new QLineEdit(server->bindAddress(), serverBox);
    m_serverBind->setToolTip(tr("127.0.0.1 = this computer only, 0.0.0.0 = whole network (set a token!)"));
    form->addRow(tr("Address"), m_serverBind);
    m_serverPort = new QSpinBox(serverBox);
    m_serverPort->setRange(1, 65535);
    m_serverPort->setValue(server->port());
    form->addRow(tr("Port"), m_serverPort);
    m_serverToken = new QLineEdit(server->token(), serverBox);
    m_serverToken->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    m_serverToken->setPlaceholderText(tr("empty = no authentication"));
    form->addRow(tr("Token"), m_serverToken);
    for (QWidget *w : std::initializer_list<QWidget *>{ m_serverBind, m_serverPort, m_serverToken })
    {
        w->setEnabled(server->enabled());
        connect(m_serverEnabled, &QCheckBox::toggled, w, &QWidget::setEnabled);
    }
    QStringList names;
    for (const MusicMode::SourceInfo &si : server->registry().sources())
        names << QString("%1 (%2)").arg(si.name, si.kind);
    m_serverStatus = new QLabel(server->isListening()
            ? tr("Listening on %1:%2, %3 connected. Sources: %4")
              .arg(server->bindAddress()).arg(server->port()).arg(server->clientCount())
              .arg(names.isEmpty() ? tr("none") : names.join(", "))
            : tr("Not listening. %1").arg(server->errorString()), serverBox);
    m_serverStatus->setWordWrap(true);
    m_serverStatus->setToolTip(QString("ws://%1:%2/api/music/v1/ws").arg(server->bindAddress()).arg(server->port()));
    form->addRow(tr("Status"), m_serverStatus);
    layout->addWidget(serverBox);

    m_localAudioCheck = new QCheckBox(tr("Listen to the QLC+ audio input when there is no other music data"), page);
    layout->addWidget(m_localAudioCheck);
    m_presetWidgets << m_localAudioCheck;
    layout->addStretch(1);
}

void VCLiveMusicProperties::buildInputPage()
{
    QWidget *page = addPage(tr("External input"));
    QVBoxLayout *layout = static_cast<QVBoxLayout *>(page->layout());

    m_enableInput = new InputSelectionWidget(m_doc, page);
    m_enableInput->setTitle(tr("Live show on/off"));
    m_enableInput->setCustomFeedbackVisibility(true);
    m_enableInput->setInputSource(m_widget->enableInputSource());
    m_enableInput->setKeySequence(m_widget->enableKeySequence());
    m_enableInput->setWidgetPage(m_widget->page());
    layout->addWidget(m_enableInput);

    m_presetInput = new InputSelectionWidget(m_doc, page);
    m_presetInput->setTitle(tr("Selected preset"));
    m_presetInput->setCustomFeedbackVisibility(true);
    m_presetInput->setWidgetPage(m_widget->page());
    layout->addWidget(m_presetInput);
    m_presetWidgets << m_presetInput;
    layout->addStretch(1);
}

/** What a world looks like, in the words of the user. */
static QString familyText(int family)
{
    static const char *texts[MusicMode::SceneFamilyCount] = {
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Dark space"), QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Tunnel"),
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Lines and solids"), QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Grids"),
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Particles"), QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Ink and smoke"),
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Nebula and stars"), QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Kaleidoscope"),
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Fractals"), QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Liquid chrome"),
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Aurora and waves"), QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Glitches"),
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Level bars"), QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Mirror of the lights"),
        QT_TRANSLATE_NOOP("VCLiveMusicProperties", "Big words") };
    return QCoreApplication::translate("VCLiveMusicProperties", texts[family]);
}

void VCLiveMusicProperties::buildVisualsPage()
{
    QWidget *page = addPage(tr("Visuals"));
    QVBoxLayout *layout = static_cast<QVBoxLayout *>(page->layout());
    m_presetWidgets << page;
    m_visualsNote = new QLabel(tr("The visuals follow the show of the Music Mode engine. The Classic engine has none."), page);
    m_visualsNote->setWordWrap(true);
    layout->addWidget(m_visualsNote);

    m_visualsPage = new QWidget(page);
    QVBoxLayout *inner = new QVBoxLayout(m_visualsPage);
    inner->setContentsMargins(0, 0, 0, 0);
    QGroupBox *worlds = new QGroupBox(tr("Worlds this preset may show"), m_visualsPage);
    QGridLayout *grid = new QGridLayout(worlds);
    for (int f = 0; f < MusicMode::SceneFamilyCount; f++)
    {
        QCheckBox *check = new QCheckBox(familyText(f), worlds);
        check->setObjectName("family" + MusicMode::sceneFamilyName(f));
        grid->addWidget(check, f / 3 + 1, f % 3);
        m_familyChecks << check;
    }
    QLabel *hint = new QLabel(tr("The show picks what suits the song. For now all of them are drawn as the same dark space."), worlds);
    hint->setWordWrap(true);
    grid->addWidget(hint, 0, 0, 1, 3);
    inner->addWidget(worlds);

    QGroupBox *light = new QGroupBox(tr("Brightness and safety"), m_visualsPage);
    QFormLayout *form = new QFormLayout(light);
    form->addRow(tr("Brightness"), sliderRow(light, m_visualMasterSlider, m_visualMasterLabel));
    m_visualMasterSlider->setObjectName("visualMaster");
    connect(m_visualMasterSlider, &QSlider::valueChanged, this, [this](int v) { m_visualMasterLabel->setText(tr("%1 %").arg(v)); });
    m_visualSafeCheck = new QCheckBox(tr("Safe screens: no flashes, calm camera, darker"), light);
    m_visualSafeCheck->setToolTip(tr("Without this, screens only flash together with the lamps, within the same flash limit"));
    form->addRow(QString(), m_visualSafeCheck);
    m_visualFollowCheck = new QCheckBox(tr("The BO button darkens the screens as well"), light);
    form->addRow(QString(), m_visualFollowCheck);
    inner->addWidget(light);

    QGroupBox *calm = new QGroupBox(tr("When nothing plays"), m_visualsPage);
    QVBoxLayout *calmLayout = new QVBoxLayout(calm);
    m_visualStoppedCheck = new QCheckBox(tr("Music stopped: show the calm idle picture instead of black"), calm);
    m_visualIdleCheck = new QCheckBox(tr("No planned show: show the calm idle picture instead of black"), calm);
    calmLayout->addWidget(m_visualStoppedCheck);
    calmLayout->addWidget(m_visualIdleCheck);
    inner->addWidget(calm);
    m_visualPreviewCheck = new QCheckBox(tr("Show a small picture of the screens in the widget"), m_visualsPage);
    m_visualPreviewCheck->setObjectName("visualPreviewCheck");
    inner->addWidget(m_visualPreviewCheck);
    layout->addWidget(m_visualsPage);
    layout->addStretch(1);
}

void VCLiveMusicProperties::buildScreensPage()
{
    VisualManager *visuals = VisualManager::instance();
    if (visuals == NULL)
        return;
    // the panel scrolls by itself
    QWidget *page = new QWidget(m_tabs);
    QVBoxLayout *layout = new QVBoxLayout(page);
    QLabel *hint = new QLabel(tr("The screens belong to the room, not to a preset. Changes here count at once. "
                                 "In the 3D Preview you can also drag them into place."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    ScreenPanel *panel = new ScreenPanel(visuals, page);
    panel->setPopOutVisible(false);     // this dialog would block the window; the widget has a button
    layout->addWidget(panel, 1);
    m_tabs->addTab(page, tr("Screens"));
}

void VCLiveMusicProperties::buildUi()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    QWidget *left = new QWidget(splitter);
    buildPresetList(left);
    splitter->addWidget(left);

    m_tabs = new QTabWidget(splitter);
    buildShowPage();
    buildEffectsPage();
    buildFixturePage();
    buildRoomPage();
    buildVisualsPage();
    buildScreensPage();
    buildMusicPage();
    buildInputPage();
    splitter->addWidget(m_tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes(QList<int>() << 220 << 660);
    mainLayout->addWidget(splitter, 1);

    QDialogButtonBox *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &VCLiveMusicProperties::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &VCLiveMusicProperties::reject);
    mainLayout->addWidget(buttonBox);

    for (QComboBox *c : { m_engineCombo, m_venueCombo, m_genreCombo, m_paletteCombo, m_audienceCombo })
        connect(c, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &VCLiveMusicProperties::slotConceptChanged);
    for (QCheckBox *c : { m_harmonicCheck, m_atmosphereCheck, m_fogCheck, m_localAudioCheck, m_varietyCheck,
                          m_fullBlackoutCheck, m_expertFlashCheck, m_riserLimitCheck, m_customDjCheck,
                          m_allowStrobe, m_allowSmoke, m_allowMovement })
        connect(c, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotConceptChanged);

    connect(m_presetList, &QListWidget::currentRowChanged,
            this, &VCLiveMusicProperties::slotPresetSelected);
    connect(m_nameEdit, &QLineEdit::textEdited, this, &VCLiveMusicProperties::slotNameEdited);

    connect(m_styleCombo, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_colorModeCombo, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_movementCombo, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_changeBarsCombo, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_energySlider, &QSlider::valueChanged, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_intensitySlider, &QSlider::valueChanged, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_movementRangeSlider, &QSlider::valueChanged, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_allowColor, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_allowMovement, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_allowStrobe, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_allowGobo, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_allowPrism, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_allowBeam, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_allowSmoke, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_maxStrobeSpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
            this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_maxFogSpin, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
            this, &VCLiveMusicProperties::slotGeneralChanged);
    connect(m_primaryButton, &QPushButton::clicked, this, &VCLiveMusicProperties::slotPrimaryColorClicked);
    connect(m_secondaryButton, &QPushButton::clicked, this, &VCLiveMusicProperties::slotSecondaryColorClicked);

    connect(m_fixtureTree, &QTreeWidget::itemChanged,
            this, &VCLiveMusicProperties::slotFixtureItemChanged);
    connect(m_groupTree, &QTreeWidget::itemChanged,
            this, &VCLiveMusicProperties::slotGroupItemChanged);
    connect(m_fixtureTree, &QTreeWidget::itemSelectionChanged,
            this, &VCLiveMusicProperties::slotFixtureSelectionChanged);
    connect(m_fixtureIntensity, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &VCLiveMusicProperties::slotFixtureControlsChanged);
    connect(m_fixtureMovement, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &VCLiveMusicProperties::slotFixtureControlsChanged);
    connect(m_invertPan, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotFixtureControlsChanged);
    connect(m_invertTilt, &QCheckBox::toggled, this, &VCLiveMusicProperties::slotFixtureControlsChanged);

    updateColorButtons();
}

void VCLiveMusicProperties::loadPresets()
{
    for (VCLiveMusicPreset *preset : m_presets)
        delete preset;
    m_presets.clear();

    for (VCLiveMusicPreset *preset : m_widget->presets())
        m_presets.append(new VCLiveMusicPreset(*preset));

    if (m_presets.isEmpty() && m_doc->fixtures().isEmpty() == false)
    {
        VCLiveMusicPreset *preset = defaultPreset();
        preset->m_name = tr("Full stage");
        m_presets.append(preset);
    }

    m_currentIndex = m_widget->currentPresetIndex();
    if (m_currentIndex < 0 || m_currentIndex >= m_presets.size())
        m_currentIndex = m_presets.isEmpty() ? -1 : 0;

    updatePresetList();
    loadPresetEditor();
}

VCLiveMusicPreset *VCLiveMusicProperties::currentPreset() const
{
    if (m_currentIndex < 0 || m_currentIndex >= m_presets.size())
        return NULL;
    return m_presets.at(m_currentIndex);
}

VCLiveMusicPreset *VCLiveMusicProperties::defaultPreset()
{
    VCLiveMusicPreset *preset = new VCLiveMusicPreset(nextPresetId());
    preset->m_name = tr("Preset %1").arg(m_presets.size() + 1);
    preset->addShowFixtures(m_doc);
    return preset;
}

quint8 VCLiveMusicProperties::nextPresetId() const
{
    quint8 id = VCLiveMusic::presetInputBaseId;
    QSet<quint8> used;
    for (VCLiveMusicPreset *preset : m_presets)
        used.insert(preset->m_id);
    while (used.contains(id) && id < 254)
        id++;
    return id;
}

void VCLiveMusicProperties::updatePresetList()
{
    m_updating = true;
    m_presetList->clear();
    for (VCLiveMusicPreset *preset : m_presets)
    {
        QListWidgetItem *item = new QListWidgetItem(preset->m_name, m_presetList);
        item->setToolTip(tr("Preset ID %1").arg(preset->m_id));
    }
    if (m_currentIndex >= 0 && m_currentIndex < m_presetList->count())
        m_presetList->setCurrentRow(m_currentIndex);
    m_updating = false;
}

void VCLiveMusicProperties::loadPresetEditor()
{
    VCLiveMusicPreset *preset = currentPreset();
    const bool enabled = (preset != NULL);
    for (QWidget *w : m_presetWidgets)
        w->setEnabled(enabled);
    if (preset == NULL)
        return;

    m_updating = true;
    m_nameEdit->setText(preset->m_name);
    m_styleCombo->setCurrentIndex(m_styleCombo->findData(preset->m_settings.style));
    m_colorModeCombo->setCurrentIndex(m_colorModeCombo->findData(preset->m_settings.colorMode));
    m_movementCombo->setCurrentIndex(m_movementCombo->findData(preset->m_settings.movementStyle));
    int changeIndex = m_changeBarsCombo->findData(preset->m_settings.changeBars);
    if (changeIndex < 0)
        changeIndex = m_changeBarsCombo->findData(4);
    m_changeBarsCombo->setCurrentIndex(changeIndex);
    m_energySlider->setValue(preset->m_settings.energy);
    m_intensitySlider->setValue(preset->m_settings.intensityLimit);
    m_movementRangeSlider->setValue(preset->m_settings.movementRange);
    m_allowColor->setChecked(preset->m_settings.allowColor);
    m_allowMovement->setChecked(preset->m_settings.allowMovement);
    m_allowStrobe->setChecked(preset->m_settings.allowStrobe);
    m_allowGobo->setChecked(preset->m_settings.allowGobo);
    m_allowPrism->setChecked(preset->m_settings.allowPrism);
    m_allowBeam->setChecked(preset->m_settings.allowBeam);
    m_allowSmoke->setChecked(preset->m_settings.allowSmoke);
    m_maxStrobeSpin->setValue(preset->m_settings.maxStrobeSeconds);
    m_maxFogSpin->setValue(preset->m_settings.maxFogSeconds);
    m_energyLabel->setText(QString::number(preset->m_settings.energy) + "%");
    m_intensityLabel->setText(QString::number(preset->m_settings.intensityLimit) + "%");
    m_movementRangeLabel->setText(QString::number(preset->m_settings.movementRange) + "%");

    m_presetInput->setInputSource(preset->m_inputSource);
    m_presetInput->setKeySequence(preset->m_keySequence);
    loadConcept(preset);
    m_updating = false;

    updateColorButtons();
    fillFixtureTree();
    updateFixtureControls();
}

void VCLiveMusicProperties::savePresetEditor()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;

    preset->m_name = m_nameEdit->text().trimmed();
    if (preset->m_name.isEmpty())
        preset->m_name = tr("Preset %1").arg(m_currentIndex + 1);
    preset->m_settings.style = m_styleCombo->currentData().toInt();
    preset->m_settings.colorMode = m_colorModeCombo->currentData().toInt();
    preset->m_settings.movementStyle = m_movementCombo->currentData().toInt();
    preset->m_settings.changeBars = m_changeBarsCombo->currentData().toInt();
    preset->m_settings.energy = m_energySlider->value();
    preset->m_settings.intensityLimit = m_intensitySlider->value();
    preset->m_settings.movementRange = m_movementRangeSlider->value();
    preset->m_settings.allowColor = m_allowColor->isChecked();
    preset->m_settings.allowMovement = m_allowMovement->isChecked();
    preset->m_settings.allowStrobe = m_allowStrobe->isChecked();
    preset->m_settings.allowGobo = m_allowGobo->isChecked();
    preset->m_settings.allowPrism = m_allowPrism->isChecked();
    preset->m_settings.allowBeam = m_allowBeam->isChecked();
    preset->m_settings.allowSmoke = m_allowSmoke->isChecked();
    preset->m_settings.maxStrobeSeconds = m_maxStrobeSpin->value();
    preset->m_settings.maxFogSeconds = m_maxFogSpin->value();
    preset->m_inputSource = m_presetInput->inputSource();
    preset->m_keySequence = m_presetInput->keySequence();
    saveConcept(preset);

    saveFixtureTree();
}

void VCLiveMusicProperties::slotPresetSelected(int row)
{
    if (m_updating || row == m_currentIndex)
        return;
    savePresetEditor();
    if (row >= 0 && row < m_presets.size())
        m_currentIndex = row;
    loadPresetEditor();
}

void VCLiveMusicProperties::slotAddPreset()
{
    savePresetEditor();
    VCLiveMusicPreset *preset = defaultPreset();
    if (currentPreset() != NULL)
        preset->m_settings = currentPreset()->m_settings;
    m_presets.append(preset);
    m_currentIndex = m_presets.size() - 1;
    updatePresetList();
    loadPresetEditor();
}

void VCLiveMusicProperties::slotDuplicatePreset()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;
    savePresetEditor();
    VCLiveMusicPreset *copy = new VCLiveMusicPreset(*preset);
    copy->m_id = nextPresetId();
    copy->m_name = tr("%1 copy").arg(preset->m_name);
    copy->m_inputSource.clear();
    copy->m_keySequence = QKeySequence();
    m_presets.append(copy);
    m_currentIndex = m_presets.size() - 1;
    updatePresetList();
    loadPresetEditor();
}

void VCLiveMusicProperties::slotRemovePreset()
{
    if (currentPreset() == NULL)
        return;
    delete m_presets.takeAt(m_currentIndex);
    if (m_presets.isEmpty())
        m_currentIndex = -1;
    else if (m_currentIndex >= m_presets.size())
        m_currentIndex = m_presets.size() - 1;
    updatePresetList();
    loadPresetEditor();
}

void VCLiveMusicProperties::slotNameEdited(const QString &text)
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL || m_updating)
        return;
    preset->m_name = text;
    if (m_currentIndex >= 0 && m_currentIndex < m_presetList->count())
    {
        m_updating = true;
        m_presetList->item(m_currentIndex)->setText(text);
        m_updating = false;
    }
}

void VCLiveMusicProperties::slotGeneralChanged()
{
    if (m_updating || currentPreset() == NULL)
        return;

    m_energyLabel->setText(QString::number(m_energySlider->value()) + "%");
    m_intensityLabel->setText(QString::number(m_intensitySlider->value()) + "%");
    m_movementRangeLabel->setText(QString::number(m_movementRangeSlider->value()) + "%");
    savePresetEditor();
}

void VCLiveMusicProperties::updateColorButtons()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;

    const QColor primary = preset->m_settings.primaryColor;
    const QColor secondary = preset->m_settings.secondaryColor;
    m_primaryButton->setText(primary.isValid() ? primary.name() : tr("Auto"));
    m_secondaryButton->setText(secondary.isValid() ? secondary.name() : tr("Auto"));
    m_primaryButton->setStyleSheet(primary.isValid()
            ? QString("background-color: %1; color: %2;").arg(primary.name(),
                    (primary.lightness() > 140 ? "#000000" : "#ffffff")) : QString());
    m_secondaryButton->setStyleSheet(secondary.isValid()
            ? QString("background-color: %1; color: %2;").arg(secondary.name(),
                    (secondary.lightness() > 140 ? "#000000" : "#ffffff")) : QString());
}

void VCLiveMusicProperties::slotPrimaryColorClicked()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;
    QColor color = QColorDialog::getColor(preset->m_settings.primaryColor.isValid()
                                          ? preset->m_settings.primaryColor : QColor(Qt::white),
                                          this, tr("Primary colour"));
    if (color.isValid())
    {
        preset->m_settings.primaryColor = color;
        updateColorButtons();
    }
}

void VCLiveMusicProperties::slotSecondaryColorClicked()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;
    QColor color = QColorDialog::getColor(preset->m_settings.secondaryColor.isValid()
                                          ? preset->m_settings.secondaryColor : QColor(Qt::cyan),
                                          this, tr("Secondary colour"));
    if (color.isValid())
    {
        preset->m_settings.secondaryColor = color;
        updateColorButtons();
    }
}

void VCLiveMusicProperties::slotPrimaryClearClicked()
{
    if (currentPreset() == NULL)
        return;
    currentPreset()->m_settings.primaryColor = QColor();
    updateColorButtons();
}

void VCLiveMusicProperties::slotSecondaryClearClicked()
{
    if (currentPreset() == NULL)
        return;
    currentPreset()->m_settings.secondaryColor = QColor();
    updateColorButtons();
}

QString VCLiveMusicProperties::channelRole(const LiveMusic::ChannelInfo &info)
{
    QString role = QLCChannel::groupToString(info.group);
    if (info.colour != QLCChannel::NoColour)
        role += " · " + QLCChannel::colourToString(info.colour);
    if (info.preset != QLCChannel::Custom)
        role += " · " + QLCChannel::presetToString(info.preset);
    return role;
}

void VCLiveMusicProperties::fillFixtureTree()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;

    m_updating = true;
    m_fixtureTree->clear();

    LiveMusic::LiveMusicEngine engine(m_doc);

    for (Fixture *fixture : m_doc->fixtures())
    {
        QTreeWidgetItem *fixtureItem = new QTreeWidgetItem(m_fixtureTree);
        fixtureItem->setText(KColumnName, fixture->name());
        fixtureItem->setData(KColumnName, Qt::UserRole, fixture->id());
        fixtureItem->setFlags(fixtureItem->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);

        const LiveMusic::FixtureConfig *config = preset->fixtureConfig(fixture->id());
        fixtureItem->setCheckState(KColumnName,
                                   config != NULL ? Qt::Checked : Qt::Unchecked);
        QString roleText = tr("%1 channels").arg(fixture->channels());
        if (config != NULL)
        {
            int role = preset->m_concept.roles.value(fixture->id(), MusicMode::RoleAuto);
            for (const MusicMode::RigFixture &rf : m_widget->conceptEngine()->rig().fixtures())
            {
                if (role < 0 && rf.id == fixture->id())
                    role = rf.role;
            }
            if (role >= 0)
                roleText = QString("%1 · %2").arg(MusicMode::roleName(role), roleText);
        }
        else if (VCLiveMusicPreset::isShowFixture(fixture) == false)
            roleText = fixture->type() == QLCFixtureDef::Dimmer ? tr("%1 · tick it if real bulbs are connected").arg(roleText)
                                                                : tr("%1 (no definition: only by hand)").arg(roleText);
        fixtureItem->setText(KColumnRole, roleText);

        const QList<LiveMusic::ChannelInfo> infos = engine.channelInfos(fixture->id());
        QMap<int, QTreeWidgetItem *> functions;
        for (const LiveMusic::ChannelInfo &info : infos)
            functions.insert(channelFunction(info), NULL);
        for (int function : functions.keys())
        {
            QTreeWidgetItem *functionItem = new QTreeWidgetItem(fixtureItem);
            functionItem->setText(KColumnName, functionName(function));
            functionItem->setFlags(functionItem->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
            functions[function] = functionItem;
        }
        for (const LiveMusic::ChannelInfo &info : infos)
        {
            QTreeWidgetItem *channelItem = new QTreeWidgetItem(functions.value(channelFunction(info)));
            channelItem->setData(KColumnName, KFunctionRole, channelFunction(info));
            channelItem->setText(KColumnName, tr("%1: %2").arg(info.index).arg(info.name));
            channelItem->setData(KColumnName, Qt::UserRole, info.index);
            channelItem->setText(KColumnRole, channelRole(info));
            channelItem->setFlags(channelItem->flags() | Qt::ItemIsUserCheckable);
            bool checked = false;
            if (config != NULL)
            {
                checked = config->allChannels
                        || config->allowedChannels.contains(info.index);
            }
            channelItem->setCheckState(KColumnName, checked ? Qt::Checked : Qt::Unchecked);
        }
        // open only where the choice differs from "everything"
        fixtureItem->setExpanded(fixtureItem->checkState(KColumnName) == Qt::PartiallyChecked);
        for (QTreeWidgetItem *functionItem : functions)
            functionItem->setExpanded(functionItem->checkState(KColumnName) == Qt::PartiallyChecked);
    }
    if (m_fixtureTree->topLevelItemCount() > 0)
        m_fixtureTree->setCurrentItem(m_fixtureTree->topLevelItem(0));
    m_lockedByFunction.clear();
    fillGroupTree();

    m_updating = false;
}

void VCLiveMusicProperties::saveFixtureTree()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;

    QList<LiveMusic::FixtureConfig> newConfigs;
    preset->m_models.clear();
    preset->m_excluded.clear();
    preset->m_synced = true;
    for (int i = 0; i < m_fixtureTree->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *fixtureItem = m_fixtureTree->topLevelItem(i);
        const quint32 fixtureId = fixtureItem->data(KColumnName, Qt::UserRole).toUInt();
        const Fixture *fixture = m_doc->fixture(fixtureId);
        if (fixtureItem->checkState(KColumnName) == Qt::Unchecked)
        {
            // remember the choice, or the fixture would come back on its own
            if (VCLiveMusicPreset::isShowFixture(fixture))
                preset->m_excluded.insert(fixtureId, VCLiveMusicPreset::fixtureSignature(fixture));
            continue;
        }
        preset->m_models.insert(fixtureId, VCLiveMusicPreset::fixtureSignature(fixture));

        LiveMusic::FixtureConfig config;
        const LiveMusic::FixtureConfig *old = preset->fixtureConfig(fixtureId);
        if (old != NULL)
            config = *old;
        else
            config.fixtureId = fixtureId;

        QSet<quint32> allowed;
        bool allChecked = true;
        int childCount = 0;
        for (const QTreeWidgetItem *channelItem : channelItems(fixtureItem))
        {
            childCount++;
            if (channelItem->checkState(KColumnName) == Qt::Checked)
                allowed.insert(channelItem->data(KColumnName, Qt::UserRole).toUInt());
            else
                allChecked = false;
        }
        config.allChannels = (childCount > 0 && allChecked);
        config.allowedChannels = config.allChannels ? QSet<quint32>() : allowed;
        newConfigs.append(config);
    }

    preset->m_fixtures = newConfigs;
}

QTreeWidgetItem *VCLiveMusicProperties::fixtureItemOf(QTreeWidgetItem *item)
{
    while (item != NULL && item->parent() != NULL)
        item = item->parent();
    return item;
}

QList<QTreeWidgetItem *> VCLiveMusicProperties::channelItems(QTreeWidgetItem *fixtureItem)
{
    QList<QTreeWidgetItem *> items;
    for (int f = 0; f < fixtureItem->childCount(); f++)
        for (int c = 0; c < fixtureItem->child(f)->childCount(); c++)
            items << fixtureItem->child(f)->child(c);
    return items;
}

void VCLiveMusicProperties::slotFixtureItemChanged(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(item);
    if (m_updating || column != KColumnName || currentPreset() == NULL || m_savePending)
        return;

    // one click can change many items: they all report, saved once
    m_savePending = true;
    QTimer::singleShot(0, this, [this]()
    {
        m_savePending = false;
        saveFixtureTree();
        updateFixtureControls();
        updateGroupTree();
    });
}

void VCLiveMusicProperties::fillGroupTree()
{
    const bool updating = m_updating;
    m_updating = true;
    m_groupTree->clear();
    auto heading = [this](const QString &text)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(m_groupTree);
        item->setText(KColumnName, text);
        item->setFlags(Qt::ItemIsEnabled);
        item->setExpanded(true);
        return item;
    };
    auto line = [](QTreeWidgetItem *parent, const QString &text, int kind, quint32 id)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(parent);
        item->setText(KColumnName, text);
        item->setData(KColumnName, KGroupKindRole, kind);
        item->setData(KColumnName, Qt::UserRole, id);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(KColumnName, Qt::Unchecked);
    };

    QSet<int> functions;
    for (int i = 0; i < m_fixtureTree->topLevelItemCount(); i++)
        for (const QTreeWidgetItem *channel : channelItems(m_fixtureTree->topLevelItem(i)))
            functions.insert(channel->data(KColumnName, KFunctionRole).toInt());
    QTreeWidgetItem *stage = heading(tr("Whole stage"));
    for (int f = 0; f < FunctionCount; f++)
        if (functions.contains(f))
            line(stage, functionName(f), GroupFunction, quint32(f));

    if (m_doc->channelsGroups().isEmpty() == false)
    {
        QTreeWidgetItem *parent = heading(tr("Channel groups"));
        for (const ChannelsGroup *group : m_doc->channelsGroups())
            line(parent, group->name(), GroupChannels, group->id());
    }
    if (m_doc->fixtureGroups().isEmpty() == false)
    {
        QTreeWidgetItem *parent = heading(tr("Fixture groups"));
        for (const FixtureGroup *group : m_doc->fixtureGroups())
            line(parent, group->name(), GroupFixtures, group->id());
    }
    m_updating = updating;
    updateGroupTree();
}

QList<QTreeWidgetItem *> VCLiveMusicProperties::groupMembers(const QTreeWidgetItem *group) const
{
    const int kind = group->data(KColumnName, KGroupKindRole).toInt();
    const quint32 id = group->data(KColumnName, Qt::UserRole).toUInt();
    QSet<QPair<quint32, quint32> > channels;
    QList<quint32> fixtures;
    if (kind == GroupChannels && m_doc->channelsGroup(id) != NULL)
    {
        for (const SceneValue &value : m_doc->channelsGroup(id)->getChannels())
            channels.insert(qMakePair(value.fxi, value.channel));
    }
    else if (kind == GroupFixtures && m_doc->fixtureGroup(id) != NULL)
        fixtures = m_doc->fixtureGroup(id)->fixtureList();

    QList<QTreeWidgetItem *> members;
    for (int i = 0; i < m_fixtureTree->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *fixtureItem = m_fixtureTree->topLevelItem(i);
        const quint32 fixture = fixtureItem->data(KColumnName, Qt::UserRole).toUInt();
        // fixtures that are left out completely do not count for a function
        if (kind == GroupFunction && fixtureItem->checkState(KColumnName) == Qt::Unchecked)
            continue;
        for (QTreeWidgetItem *channel : channelItems(fixtureItem))
        {
            if ((kind == GroupFunction && channel->data(KColumnName, KFunctionRole).toUInt() == id)
                    || (kind == GroupFixtures && fixtures.contains(fixture))
                    || (kind == GroupChannels && channels.contains(
                            qMakePair(fixture, channel->data(KColumnName, Qt::UserRole).toUInt()))))
                members << channel;
        }
    }
    return members;
}

void VCLiveMusicProperties::updateGroupTree()
{
    const bool updating = m_updating;
    m_updating = true;
    for (int h = 0; h < m_groupTree->topLevelItemCount(); h++)
    {
        for (int i = 0; i < m_groupTree->topLevelItem(h)->childCount(); i++)
        {
            QTreeWidgetItem *group = m_groupTree->topLevelItem(h)->child(i);
            const QList<QTreeWidgetItem *> members = groupMembers(group);
            int on = 0;
            for (const QTreeWidgetItem *channel : members)
                on += channel->checkState(KColumnName) == Qt::Checked ? 1 : 0;
            group->setCheckState(KColumnName, on == 0 ? Qt::Unchecked
                                                      : (on == members.size() ? Qt::Checked : Qt::PartiallyChecked));
        }
    }
    m_updating = updating;
}

void VCLiveMusicProperties::slotGroupItemChanged(QTreeWidgetItem *item, int column)
{
    if (m_updating || column != KColumnName || currentPreset() == NULL
            || item->data(KColumnName, KGroupKindRole).toInt() == 0)
        return;
    const bool on = item->checkState(KColumnName) == Qt::Checked;
    const bool function = item->data(KColumnName, KGroupKindRole).toInt() == GroupFunction;
    const int id = item->data(KColumnName, Qt::UserRole).toInt();
    auto key = [](QTreeWidgetItem *channel)
    {
        return qMakePair(fixtureItemOf(channel)->data(KColumnName, Qt::UserRole).toUInt(),
                         channel->data(KColumnName, Qt::UserRole).toUInt());
    };

    m_updating = true;
    const QList<QTreeWidgetItem *> members = groupMembers(item);
    if (function && on == false)
    {
        for (QTreeWidgetItem *channel : members)
            if (channel->checkState(KColumnName) == Qt::Checked)
                m_lockedByFunction[id].insert(key(channel));
    }
    for (QTreeWidgetItem *channel : members)
        channel->setCheckState(KColumnName, on ? Qt::Checked : Qt::Unchecked);
    if (function && on)
    {
        // lamps that had nothing else left come back as well
        const QSet<QPair<quint32, quint32> > locked = m_lockedByFunction.take(id);
        for (int i = 0; i < m_fixtureTree->topLevelItemCount(); i++)
            for (QTreeWidgetItem *channel : channelItems(m_fixtureTree->topLevelItem(i)))
                if (locked.contains(key(channel)))
                    channel->setCheckState(KColumnName, Qt::Checked);
    }
    m_updating = false;
    saveFixtureTree();
    updateFixtureControls();
    updateGroupTree();
}

void VCLiveMusicProperties::setChannels(QTreeWidgetItem *fixtureItem, const QSet<quint32> &channels)
{
    m_updating = true;
    for (QTreeWidgetItem *item : channelItems(fixtureItem))
        item->setCheckState(KColumnName, channels.contains(item->data(KColumnName, Qt::UserRole).toUInt())
                            ? Qt::Checked : Qt::Unchecked);
    m_updating = false;
    saveFixtureTree();
    updateFixtureControls();
    updateGroupTree();
}

void VCLiveMusicProperties::slotFixtureSelectionChanged()
{
    updateFixtureControls();
}

LiveMusic::FixtureConfig *VCLiveMusicProperties::selectedFixtureConfig()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return NULL;
    QTreeWidgetItem *item = m_fixtureTree->currentItem();
    if (item == NULL)
        return NULL;
    QTreeWidgetItem *top = fixtureItemOf(item);
    if (top->checkState(KColumnName) == Qt::Unchecked)
        return NULL;
    const quint32 fixtureId = top->data(KColumnName, Qt::UserRole).toUInt();
    return preset->fixtureConfig(fixtureId);
}

void VCLiveMusicProperties::updateFixtureControls()
{
    LiveMusic::FixtureConfig *config = selectedFixtureConfig();
    m_updating = true;
    m_fixtureIntensity->setEnabled(config != NULL);
    m_fixtureMovement->setEnabled(config != NULL);
    m_invertPan->setEnabled(config != NULL);
    m_invertTilt->setEnabled(config != NULL);
    m_fixtureRoleCombo->setEnabled(config != NULL);
    m_fixtureClassCombo->setEnabled(config != NULL);
    if (config != NULL && currentPreset() != NULL)
    {
        const LiveMusicConceptSettings &cs = currentPreset()->m_concept;
        const int role = cs.roles.value(config->fixtureId, MusicMode::RoleAuto);
        const int cls = cs.classes.value(config->fixtureId, -1);
        m_fixtureRoleCombo->setCurrentIndex(qMax(0, m_fixtureRoleCombo->findData(role)));
        m_fixtureClassCombo->setCurrentIndex(qMax(0, m_fixtureClassCombo->findData(cls)));
    }
    if (config != NULL)
    {
        m_fixtureIntensity->setValue(config->intensityLimit);
        m_fixtureMovement->setValue(config->movementRange);
        m_invertPan->setChecked(config->invertPan);
        m_invertTilt->setChecked(config->invertTilt);
    }
    m_updating = false;
}

void VCLiveMusicProperties::slotFixtureControlsChanged()
{
    if (m_updating)
        return;
    LiveMusic::FixtureConfig *config = selectedFixtureConfig();
    if (config == NULL)
        return;
    config->intensityLimit = m_fixtureIntensity->value();
    config->movementRange = m_fixtureMovement->value();
    config->invertPan = m_invertPan->isChecked();
    config->invertTilt = m_invertTilt->isChecked();

    LiveMusicConceptSettings &cs = currentPreset()->m_concept;
    const int role = m_fixtureRoleCombo->currentData().toInt();
    const int cls = m_fixtureClassCombo->currentData().toInt();
    if (role >= 0)
        cs.roles.insert(config->fixtureId, role);
    else
        cs.roles.remove(config->fixtureId);
    if (cls > 0)
        cs.classes.insert(config->fixtureId, cls);
    else
        cs.classes.remove(config->fixtureId);
}

void VCLiveMusicProperties::slotSelectShowChannels()
{
    QTreeWidgetItem *top = fixtureItemOf(m_fixtureTree->currentItem());
    if (top == NULL)
        return;
    LiveMusic::LiveMusicEngine engine(m_doc);
    QSet<quint32> channels;
    for (const QList<quint32> &list : engine.defaultRoles(top->data(KColumnName, Qt::UserRole).toUInt()))
        for (quint32 channel : list)
            channels.insert(channel);
    setChannels(top, channels);
}

void VCLiveMusicProperties::slotSelectAllChannels()
{
    QTreeWidgetItem *top = fixtureItemOf(m_fixtureTree->currentItem());
    if (top == NULL)
        return;
    QSet<quint32> channels;
    for (const QTreeWidgetItem *item : channelItems(top))
        channels.insert(item->data(KColumnName, Qt::UserRole).toUInt());
    setChannels(top, channels);
}

void VCLiveMusicProperties::slotClearChannels()
{
    QTreeWidgetItem *top = fixtureItemOf(m_fixtureTree->currentItem());
    if (top != NULL)
        setChannels(top, QSet<quint32>());
}

void VCLiveMusicProperties::accept()
{
    savePresetEditor();
    if (m_savePending)
        saveFixtureTree();

    // the sliders go on moving while the dialog is open: theirs is the newer state
    for (VCLiveMusicPreset *preset : m_presets)
    {
        for (const VCLiveMusicPreset *live : m_widget->presets())
        {
            if (live->m_id == preset->m_id)
                std::copy(std::begin(live->m_concept.controls), std::end(live->m_concept.controls),
                          std::begin(preset->m_concept.controls));
        }
    }

    MusicDataServer *server = MusicDataServer::instance();
    if (m_serverEnabled->isChecked() != server->enabled()
            || m_serverBind->text().trimmed() != server->bindAddress()
            || quint16(m_serverPort->value()) != server->port()
            || m_serverToken->text().trimmed() != server->token())
    {
        server->configure(m_serverEnabled->isChecked(), m_serverBind->text().trimmed(),
                          quint16(m_serverPort->value()), m_serverToken->text().trimmed());
    }

    m_widget->resetPresets();
    for (VCLiveMusicPreset *preset : m_presets)
        m_widget->addPreset(*preset);
    m_widget->setCurrentPresetIndex(m_currentIndex);

    m_widget->setInputSource(m_enableInput->inputSource(),
                             VCLiveMusic::enableInputSourceId);
    m_widget->setEnableKeySequence(m_enableInput->keySequence());

    QDialog::accept();
}

/*********************************************************************
 * Music Mode concept engine
 *********************************************************************/

void VCLiveMusicProperties::loadConcept(const VCLiveMusicPreset *preset)
{
    const LiveMusicConceptSettings &cs = preset->m_concept;
    m_engineCombo->setCurrentIndex(qMax(0, m_engineCombo->findData(cs.engine)));
    m_venueCombo->setCurrentIndex(qMax(0, m_venueCombo->findData(cs.venue)));
    m_genreCombo->setCurrentIndex(qMax(0, m_genreCombo->findData(cs.genreOverride)));
    m_paletteCombo->setCurrentIndex(qMax(0, m_paletteCombo->findData(cs.paletteLock.toUpper())));
    m_harmonicCheck->setChecked(cs.harmonic);
    m_energyBiasSpin->setValue(cs.energyBias);
    m_varietyCheck->setChecked(cs.variety);
    m_showControlsCheck->setChecked(cs.showControls);
    for (int f = 0; f < m_familyChecks.size(); f++)
        m_familyChecks.at(f)->setChecked(cs.visuals.families & MusicMode::sceneBit(f));
    m_visualMasterSlider->setValue(qRound(100.0 * cs.visuals.master));
    m_visualMasterLabel->setText(tr("%1 %").arg(m_visualMasterSlider->value()));
    m_visualSafeCheck->setChecked(cs.visuals.safeMode);
    m_visualFollowCheck->setChecked(cs.visuals.followBlackout);
    m_visualStoppedCheck->setChecked(cs.visuals.stoppedCard);
    m_visualIdleCheck->setChecked(cs.visuals.idleCard);
    m_visualPreviewCheck->setChecked(cs.visuals.preview);
    m_localAudioCheck->setChecked(cs.localAudio);
    m_atmosphereCheck->setChecked(cs.atmosphere);
    m_fogCheck->setChecked(cs.fogEnabled);
    m_fullBlackoutCheck->setChecked(cs.fullBlackout);
    m_expertFlashCheck->setChecked(cs.expertFlash);
    m_expertFlashSpin->setValue(cs.expertFlashHz);
    m_riserLimitCheck->setChecked(cs.riserFlashLimit);
    m_customDjCheck->setChecked(cs.customDj);
    m_djXSpin->setValue(cs.djX);
    m_djYSpin->setValue(cs.djY);
    m_audienceCombo->setCurrentIndex(cs.audienceSign < 0 ? 1 : 0);
    m_eyeLowSpin->setValue(cs.eyeLow);
    m_eyeHighSpin->setValue(cs.eyeHigh);
    slotConceptChanged();
}

void VCLiveMusicProperties::saveConcept(VCLiveMusicPreset *preset)
{
    LiveMusicConceptSettings &cs = preset->m_concept;
    cs.engine = m_engineCombo->currentData().toInt();
    cs.venue = m_venueCombo->currentData().toInt();
    cs.genreOverride = m_genreCombo->currentData().toInt();
    cs.paletteLock = m_paletteCombo->currentData().toString();
    cs.harmonic = m_harmonicCheck->isChecked();
    cs.energyBias = m_energyBiasSpin->value();
    cs.variety = m_varietyCheck->isChecked();
    cs.showControls = m_showControlsCheck->isChecked();
    for (int f = 0; f < m_familyChecks.size(); f++)
        cs.visuals.families = m_familyChecks.at(f)->isChecked() ? cs.visuals.families | MusicMode::sceneBit(f)
                                                                : cs.visuals.families & ~MusicMode::sceneBit(f);
    cs.visuals.master = m_visualMasterSlider->value() / 100.0;
    cs.visuals.safeMode = m_visualSafeCheck->isChecked();
    cs.visuals.followBlackout = m_visualFollowCheck->isChecked();
    cs.visuals.stoppedCard = m_visualStoppedCheck->isChecked();
    cs.visuals.idleCard = m_visualIdleCheck->isChecked();
    cs.visuals.preview = m_visualPreviewCheck->isChecked();
    cs.localAudio = m_localAudioCheck->isChecked();
    cs.atmosphere = m_atmosphereCheck->isChecked();
    cs.fogEnabled = m_fogCheck->isChecked();
    cs.fullBlackout = m_fullBlackoutCheck->isChecked();
    cs.expertFlash = m_expertFlashCheck->isChecked();
    cs.expertFlashHz = m_expertFlashSpin->value();
    cs.riserFlashLimit = m_riserLimitCheck->isChecked();
    cs.customDj = m_customDjCheck->isChecked();
    cs.djX = m_djXSpin->value();
    cs.djY = m_djYSpin->value();
    cs.audienceSign = m_audienceCombo->currentData().toInt() < 0 ? -1.0 : 1.0;
    cs.eyeLow = qMin(m_eyeLowSpin->value(), m_eyeHighSpin->value());
    cs.eyeHigh = qMax(m_eyeLowSpin->value(), m_eyeHighSpin->value());
}

void VCLiveMusicProperties::slotConceptChanged()
{
    const bool conceptOn = m_engineCombo->currentData().toInt() == LiveMusicConceptSettings::EngineConcept;
    m_conceptBox->setVisible(conceptOn);
    m_classicBox->setVisible(conceptOn == false);
    m_roomPage->setVisible(conceptOn);
    m_roomNote->setVisible(conceptOn == false);
    m_visualsPage->setVisible(conceptOn);
    m_visualsNote->setVisible(conceptOn == false);
    showRow(m_movementCombo, conceptOn == false);
    showRow(m_maxFogSpin, conceptOn == false);
    showRow(m_atmosphereCheck, conceptOn);
    showRow(m_fogCheck, conceptOn);
    showRow(m_fullBlackoutCheck, conceptOn);
    showRow(m_riserLimitCheck, conceptOn);
    showRow(m_flashRow, conceptOn);
    showRow(m_fixtureRoleCombo, conceptOn);
    showRow(m_fixtureClassCombo, conceptOn);
    showRow(m_localAudioCheck, conceptOn);
    // replaced by the energy settings above; only shown to projects that use it
    showRow(m_energyBiasSpin, m_energyBiasSpin->value() != 0);

    m_harmonicCheck->setEnabled(m_paletteCombo->currentData().toString().isEmpty());
    m_maxStrobeSpin->setEnabled(m_allowStrobe->isChecked());
    m_maxFogSpin->setEnabled(m_allowSmoke->isChecked());
    m_movementRangeSlider->setEnabled(m_allowMovement->isChecked());
    m_movementCombo->setEnabled(m_allowMovement->isChecked());
    const int venue = m_venueCombo->currentData().toInt();
    const bool loud = venue == MusicMode::VenueClub || venue == MusicMode::VenueStage;
    m_fogCheck->setEnabled(m_allowSmoke->isChecked() && loud == false);
    m_expertFlashCheck->setEnabled(loud);
    m_riserLimitCheck->setEnabled(loud && m_allowStrobe->isChecked());
    m_expertFlashSpin->setEnabled(loud && m_expertFlashCheck->isChecked());
    m_djXSpin->setEnabled(m_customDjCheck->isChecked());
    m_djYSpin->setEnabled(m_customDjCheck->isChecked());
}
