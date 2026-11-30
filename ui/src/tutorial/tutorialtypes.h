/*
  Q Light Controller Plus
  tutorialtypes.h

  Data model for the interactive tutorial engine.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALTYPES_H
#define TUTORIALTYPES_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QVariantMap>

namespace Tutorial
{

/** A short piece of text available in the two languages shipped with the
 *  tutorial. The goal documentation explicitly asks for English and German,
 *  chosen from the program language. Keeping the text in the data model (and
 *  not only in .ts files) makes the tutorial independent from translation
 *  catalogs and easy to extend or unit test. */
struct Text
{
    QString en;
    QString de;

    Text() {}
    Text(const QString &english, const QString &german)
        : en(english), de(german) {}

    QString get(bool german) const
    {
        return german ? de : en;
    }

    bool isEmpty() const
    {
        return en.isEmpty() && de.isEmpty();
    }
};

/** What a tutorial step waits for before it can continue. */
enum class Validator
{
    None = 0,           //!< Informational step, continue with Next
    ModeOperate,
    ModeDesign,
    ModeOperateThenDesign,
    FixtureAdded,       //!< A fixture of a given kind has been added
    SimpleDeskAbove,    //!< A fixture channel is above a threshold
    SimpleDeskChanged,  //!< A fixture channel changed from the step start
    SimpleDeskEquals,   //!< A fixture channel has an exact value
    SimpleDeskReset,    //!< A fixture channel has been reset
    GroupedView,        //!< Simple Desk is showing grouped fixture consoles
    LedColours,         //!< N distinct LED colour states have been tried
    MovingHeadMoves,    //!< N distinct pan/tilt states have been tried
    AllChannelsReset,   //!< Every tutorial lamp is back to zero
    FixtureCount,       //!< The workspace contains at least N fixtures
    CameraMoved,        //!< The user moved the 3D tutorial camera
    ProjectSaved,       //!< The project was saved with Save (not Save As)
    ManualAction,       //!< A custom action button has been pressed

    SceneLedsBlue,      //!< A scene sets all base LEDs to blue
    SceneSideColour,    //!< A scene sets one LED side to a colour
    SceneDimmersOn,     //!< A scene switches all dimmers on
    SceneLedVariation,  //!< A scene gives all LEDs different colours
    SceneHeadPosition,  //!< A scene stores pan/tilt for all moving heads
    VCButtonForScene,   //!< Buttons exist for the requested scene keys
    VCPlayback,         //!< Requested scenes ran together and were stopped
    VCControlButtons,   //!< Blackout and Stop All buttons exist
    VCControlTested,    //!< Blackout and Stop All were used
    ComboFixturesAdded, //!< Six combination practice lamps were added
    ComboSceneButtons,  //!< Buttons exist for the combination scenes
    ComboPlayback       //!< The combination scenes were played and stopped
};

/** Optional action performed automatically when a step starts. */
enum class EnterAction
{
    None = 0,
    SwitchPage,
    Open3D,
    Close3D,
    ResetSimpleDesk,
    AddExampleFixtures,
    AddCombinationFixtures
};

struct Step
{
    QString id;
    Text title;
    Text body;
    QString target;             //!< symbolic target key, resolved by TutorialManager
    Validator validator = Validator::None;
    QVariantMap params;         //!< validator parameters
    EnterAction enter = EnterAction::None;
    QVariantMap enterParams;    //!< e.g. page class name

    bool skippable = true;
    bool progress = true;       //!< show progress data in the panel
    bool completion = false;    //!< final celebration step of a chapter

    /** Optional custom action button (e.g. "Add four lamps for me"). */
    Text actionText;
    EnterAction action = EnterAction::None;
    QVariantMap actionParams;
};

struct Chapter
{
    QString id;
    Text title;
    Text subtitle;
    QList<Step> steps;
    bool implemented = true;    //!< false -> shown as "coming soon"
};

} // namespace Tutorial

#endif // TUTORIALTYPES_H
