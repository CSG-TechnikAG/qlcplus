/*
  Q Light Controller Plus
  preview3dedit_test.h
*/

#ifndef PREVIEW3DEDIT_TEST_H
#define PREVIEW3DEDIT_TEST_H

#include <QObject>

class Preview3DEdit_Test final : public QObject
{
    Q_OBJECT

private slots:
    void trussCommandsAndUndoRedo();
    void fixtureCommandsAndMonitorCapture();
    void operateModeRejectsEdits();
    void staleRevisionAndOutsideChanges();
    void gesturesAreOneUndoEntry();
    void randomCommandsUndoRedo();
    void molletonCommandsUndoRedo();
};

#endif
