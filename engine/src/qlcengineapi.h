/*
  Q Light Controller Plus
  qlcengineapi.h

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.
*/

#ifndef QLCENGINEAPI_H
#define QLCENGINEAPI_H

#include <QtGlobal>

/**
 * Marks an engine class whose signals are used from other libraries with
 * the pointer-to-member connect() syntax.
 *
 * On Windows a signal address taken outside of the engine DLL is otherwise
 * the address of an import thunk. Qt can't match it to the signal, so
 * connect() fails at runtime with "signal not found". The engine itself
 * needs no dllexport, because the MinGW linker exports all symbols.
 */
#if defined(Q_OS_WIN) && !defined(QLCPLUS_ENGINE_BUILD)
#define QLC_ENGINE_API Q_DECL_IMPORT
#else
#define QLC_ENGINE_API
#endif

#endif
