/*
  Q Light Controller Plus - Unit test
  genericdmxsource_test.cpp

  Copyright (c) Massimo Callegari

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

#include <QtTest>

#define protected public
#define private public
#include "genericdmxsource_test.h"
#include "genericdmxsource.h"
#include "doc.h"
#include "fixture.h"
#include "genericfader.h"
#undef private
#undef protected

void GenericDMXSource_Test::initTestCase()
{
    m_doc = new Doc(this);
}

void GenericDMXSource_Test::cleanupTestCase()
{
    delete m_doc;
}

void GenericDMXSource_Test::init()
{
    m_doc->clearContents();
    Fixture *fxi = new Fixture(m_doc);
    fxi->setChannels(1);
    fxi->setAddress(0);
    m_doc->addFixture(fxi);
    m_fxiId = fxi->id();
}

void GenericDMXSource_Test::cleanup()
{
    m_doc->clearContents();
}

void GenericDMXSource_Test::setUnset()
{
    GenericDMXSource src(m_doc);
    src.setOutputEnabled(true);
    src.set(m_fxiId, 0, 100);
    QCOMPARE(src.channelsCount(), quint32(1));
    QList<SceneValue> list = src.channels();
    QCOMPARE(list.size(), 1);
    QCOMPARE(list.first().fxi, m_fxiId);
    QCOMPARE(list.first().channel, quint32(0));
    QCOMPARE(list.first().value, uchar(100));

    src.unset(m_fxiId, 0);
    QCOMPARE(src.channelsCount(), quint32(0));
}

void GenericDMXSource_Test::unsetAll()
{
    GenericDMXSource src(m_doc);
    src.setOutputEnabled(true);
    src.set(m_fxiId, 0, 50);
    src.writeDMX(nullptr, m_doc->inputOutputMap()->universes());
    QCOMPARE(src.channelsCount(), quint32(1));
    src.unsetAll();
    src.writeDMX(nullptr, m_doc->inputOutputMap()->universes());
    QCOMPARE(src.channelsCount(), quint32(0));
}

void GenericDMXSource_Test::unsetReleasesChannel()
{
    // a released channel belongs to the others again: nothing may go on sending the old value
    Fixture *fxi = new Fixture(m_doc);
    fxi->setChannels(2);
    fxi->setAddress(10);
    m_doc->addFixture(fxi);
    const QList<Universe *> universes = m_doc->inputOutputMap()->universes();
    GenericDMXSource src(m_doc);
    src.setOutputEnabled(true);
    src.set(fxi->id(), 0, 100);
    src.set(fxi->id(), 1, 50);
    src.writeDMX(nullptr, universes);
    QCOMPARE(src.m_fadersMap.size(), 1);
    QCOMPARE(src.m_fadersMap.first()->channelsCount(), 2);

    src.unset(fxi->id(), 0);
    src.writeDMX(nullptr, universes);
    QCOMPARE(src.m_fadersMap.first()->channelsCount(), 1);

    // taken back before the next tick: it stays
    src.unset(fxi->id(), 1);
    src.set(fxi->id(), 1, 60);
    src.writeDMX(nullptr, universes);
    QCOMPARE(src.m_fadersMap.first()->channelsCount(), 1);

    // released while the output pauses: no old value when it goes on
    src.setOutputEnabled(false);
    src.unset(fxi->id(), 1);
    src.writeDMX(nullptr, universes);
    QCOMPARE(src.m_fadersMap.first()->channelsCount(), 0);
}

QTEST_MAIN(GenericDMXSource_Test)
