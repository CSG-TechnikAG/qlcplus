/*
  Q Light Controller Plus
  preview3dprotocol_fuzz.cpp
*/

#include <QCoreApplication>
#include <QFile>
#include <QRandomGenerator>
#include <cstdio>

#include "protocol/vrprotocol.h"

using namespace preview3d::vr;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QByteArray seed;
    if (argc > 1)
    {
        QFile file(QString::fromLocal8Bit(argv[1]));
        if (file.open(QIODevice::ReadOnly))
            seed = file.readAll();
    }
    if (seed.isEmpty())
    {
        Frame f;
        f.type = MessageType::EditRequest;
        f.payload = encodeEditRequest(EditRequestMessage{
            1, 1, "MoveTruss", QVariantMap{{"id", 1}}});
        encodeFrame(f, seed);
    }
    QRandomGenerator rng(0x51c0ffeeu);
    int accepted = 0;
    for (int i = 0; i < 20000; ++i)
    {
        QByteArray data = seed;
        const int mode = i % 4;
        if (mode == 0 && !data.isEmpty())
            data[rng.bounded(data.size())] = char(rng.bounded(256));
        else if (mode == 1)
            data.truncate(rng.bounded(data.size() + 1));
        else if (mode == 2)
            data.append(QByteArray(rng.bounded(1, 32), Qt::Uninitialized).fill(char(rng.bounded(256))));
        else
        {
            data.resize(rng.bounded(1, 256));
            for (char &b : data)
                b = char(rng.bounded(256));
        }
        Frame frame;
        QString error;
        if (decodeFrame(data, frame, &error))
            ++accepted;
    }
    std::printf("decoder fuzz finished (%d valid mutated frames)\n", accepted);
    return 0;
}
