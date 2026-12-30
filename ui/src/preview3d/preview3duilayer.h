/*
  Q Light Controller Plus
  preview3duilayer.h

  What VR shows on top of the scene: panels, hands, controllers, pointer rays
  and markers. Everything is in world space and is described once per frame;
  the renderer draws it for each eye with the right depth between the parts.
*/

#ifndef PREVIEW3DUILAYER_H
#define PREVIEW3DUILAYER_H

#include <QImage>
#include <QList>
#include <QVector3D>
#include <QVector4D>
#include <vector>

struct Preview3DUiPanel
{
    int id = 0;                 // 0..11: which texture it uses, stays the same from frame to frame
    QImage image;               // premultiplied, uploaded again when its cacheKey() changes
    QVector3D center;
    QVector3D right;            // from the middle to the right edge
    QVector3D up;               // from the middle to the upper edge
    float opacity = 1.0f;
};

struct Preview3DUiVertex
{
    float pos[3];
    float normal[3];
    float color[4];             // linear, not premultiplied. Controllers: position in the model
    float kind;                 // Preview3DUiLayer::Kind
    float gloss;
};

/** A tracked hand. The renderer makes one smooth surface out of the joints. */
struct Preview3DUiHand
{
    bool visible = false;
    bool left = false;
    QVector4D joints[26];       // position, radius; order of XR_EXT_hand_tracking
    float pinch = 0.0f;         // 0..1, lights up thumb and index finger
    float grab = 0.0f;          // 0..1
    float opacity = 1.0f;       // low in passthrough: the real hand is visible there
};

struct Preview3DUiController
{
    bool visible = false;
    float trigger = 0.0f;
    float squeeze = 0.0f;
    bool primary = false;
    bool secondary = false;
    bool menu = false;
};

struct Preview3DUiLayer
{
    enum Kind { Flat = 0, Lit = 1, LeftController = 2, RightController = 3 };

    std::vector<Preview3DUiVertex> solid;   // triangles that cover what is behind them
    std::vector<Preview3DUiVertex> glow;    // triangles with transparency: rays, outlines, ghosts
    QList<Preview3DUiPanel> panels;         // from far to near
    Preview3DUiHand hands[2];
    Preview3DUiController controllers[2];

    bool isEmpty() const
    {
        return solid.empty() && glow.empty() && panels.isEmpty() && !hands[0].visible && !hands[1].visible;
    }
};

#endif // PREVIEW3DUILAYER_H
