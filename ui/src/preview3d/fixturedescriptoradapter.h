/*
  Q Light Controller Plus
  fixturedescriptoradapter.h

  UI adapter that builds the renderer-neutral FixtureDescriptor from a QLC+
  Fixture, mode, heads, channels and capabilities.
*/

#ifndef FIXTUREDESCRIPTORADAPTER_H
#define FIXTUREDESCRIPTORADAPTER_H

#include "lighting/fixturedescriptor.h"

class Fixture;

namespace FixtureDescriptorAdapter
{

preview3d::FixtureDescriptor build(Fixture *fixture, quint32 monitorFlags = 0);

} // namespace FixtureDescriptorAdapter

#endif // FIXTUREDESCRIPTORADAPTER_H
