/*
  Q Light Controller Plus
  openglfunctions.h

  Licensed under the Apache License, Version 2.0 (the "License");
*/

#ifndef OPENGLFUNCTIONS_H
#define OPENGLFUNCTIONS_H

#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QOpenGLVersionFunctionsFactory>
#endif

/** The OpenGL 3.3 core functions of a context, NULL if it has none. They belong to the context. */
inline QOpenGLFunctions_3_3_Core *openGLFunctions(QOpenGLContext *context)
{
    if (context == NULL)
        return NULL;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(context);
#else
    return context->versionFunctions<QOpenGLFunctions_3_3_Core>();
#endif
}

#endif
