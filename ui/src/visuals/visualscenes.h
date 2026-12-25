/*
  Q Light Controller Plus
  visualscenes.h

  The scene families of the Visual Options Catalog (section 4) as shader
  programs. Every one draws a picture in the colours of the show, linear light.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALSCENES_H
#define VISUALSCENES_H

#include <QByteArray>

/** Complete fragment shader of a MusicMode::SceneFamily. */
QByteArray visualSceneSource(int family);
/** Helpers for all shaders: noise, shapes. */
const char *visualToolbox();

#endif // VISUALSCENES_H
