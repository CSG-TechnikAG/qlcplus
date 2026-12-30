/*
  Q Light Controller Plus
  testhand.h

  A made-up tracked hand for the tests: 26 joints in the order of
  XR_EXT_hand_tracking, open, pointing, pinching or closed.
*/

#ifndef TESTHAND_H
#define TESTHAND_H

#include <QVector3D>
#include <cmath>

struct TestHand
{
    QVector3D pos[26];
    float radius[26];
};

/** fingers and palm: directions. curl: 0 straight, 1 fist. pinch: 0 open, 1 thumb touches index finger */
inline TestHand makeTestHand(bool left, const QVector3D &wrist, QVector3D fingers, QVector3D palm,
                             float curl = 0.12f, float pinch = 0.0f, float indexCurl = -1.0f)
{
    TestHand h;
    fingers.normalize();
    palm = (palm - fingers * QVector3D::dotProduct(palm, fingers)).normalized();
    const QVector3D thumbSide = QVector3D::crossProduct(fingers, palm) * (left ? -1.0f : 1.0f);
    auto at = [&](float along, float side, float out) { return wrist + fingers * along + thumbSide * side + palm * out; };
    h.pos[1] = wrist;                       h.radius[1] = 0.026f;
    h.pos[0] = at(0.062f, 0.0f, 0.0f);      h.radius[0] = 0.021f;
    const float side[4] = { 0.026f, 0.006f, -0.014f, -0.032f };
    const float reach[4] = { 0.092f, 0.095f, 0.088f, 0.080f };
    const float length[4][3] = { { 0.040f, 0.025f, 0.022f }, { 0.045f, 0.028f, 0.023f },
                                 { 0.041f, 0.027f, 0.023f }, { 0.032f, 0.019f, 0.021f } };
    for (int f = 0; f < 4; ++f)
    {
        const int first = 6 + f * 5;
        const float c = f == 0 ? (pinch > 0.0f ? 0.12f + 0.42f * pinch : (indexCurl >= 0.0f ? indexCurl : curl)) : curl;
        h.pos[first] = at(0.030f, side[f] * 0.6f, 0.0f);
        h.pos[first + 1] = at(reach[f], side[f], 0.0f);
        float bend = 0.0f;
        const float share[3] = { 1.35f, 1.75f, 0.85f };
        for (int j = 0; j < 3; ++j)
        {
            bend += share[j] * c;
            h.pos[first + 2 + j] = h.pos[first + 1 + j] +
                    (fingers * std::cos(bend) + palm * std::sin(bend)) * length[f][j];
        }
        h.radius[first] = 0.012f;
        h.radius[first + 1] = 0.0105f;
        h.radius[first + 2] = 0.0090f;
        h.radius[first + 3] = 0.0080f;
        h.radius[first + 4] = 0.0070f;
    }
    h.pos[2] = at(0.026f, 0.024f, 0.008f);  h.radius[2] = 0.015f;
    h.pos[3] = at(0.058f, 0.046f, 0.018f);  h.radius[3] = 0.0125f;
    h.pos[4] = at(0.082f, 0.056f, 0.026f);  h.radius[4] = 0.0105f;
    h.pos[5] = at(0.108f, 0.058f, 0.032f);  h.radius[5] = 0.0090f;
    if (curl > 0.6f && pinch <= 0.0f)
        h.pos[5] = at(0.095f, 0.018f, 0.045f);      // the thumb lies over the fist
    const QVector3D meet = h.pos[10] - fingers * 0.004f + palm * 0.012f;
    h.pos[5] = h.pos[5] * (1.0f - pinch) + meet * pinch;
    h.pos[4] = h.pos[4] * (1.0f - pinch * 0.4f) + (h.pos[5] + h.pos[3]) * 0.5f * pinch * 0.4f;
    return h;
}

#endif
