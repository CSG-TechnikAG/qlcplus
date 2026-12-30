/*
  Q Light Controller Plus
  fakexr.h

  An OpenXR runtime for tests: a headset that only exists in memory. The test
  moves its head, controllers and hands and gets the pictures that the lenses
  would show, including the room behind them in passthrough.
*/

#ifndef FAKEXR_H
#define FAKEXR_H

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct FakeXrPose
{
    float pos[3] = { 0, 0, 0 };         // OpenXR: x right, y up, -z forward
    float rot[4] = { 0, 0, 0, 1 };      // x y z w
};

struct FakeXrController
{
    bool active = false;
    FakeXrPose grip, aim;
    float trigger = 0, squeeze = 0;
    float stick[2] = { 0, 0 };
    bool primary = false, secondary = false, menu = false;
};

struct FakeXrHand
{
    bool active = false;
    float joints[26][4] = { };          // position, radius
};

struct FakeXrState
{
    std::mutex lock;

    // what kind of headset this is, set before the host starts
    bool alphaBlend = true;             // the headset can mix the picture with the room
    bool passthroughLayer = false;      // XR_FB_passthrough
    bool plainDevice = false;           // refuses optional parts of Vulkan such as ray tracing
    int width = 960;
    int height = 960;

    // the user
    FakeXrPose head;
    FakeXrController controllers[2];
    FakeXrHand hands[2];
    int refuseFrames = 0;               // so many xrWaitSwapchainImage calls fail
    int passthroughEvent = 0;           // flags of the next passthrough state event

    // what the headset got
    bool capture = false;               // set by the test, taken back when done
    std::vector<uint8_t> eyes[2];       // RGBA, as seen through the lenses
    uint64_t frames = 0;
    uint64_t haptics = 0;
    int blendMode = 0;
    bool sceneUsesAlpha = false;
    int passthroughLayers = 0;
    bool passthroughRunning = false;
    std::vector<std::string> mistakes;  // calls that a strict runtime would refuse
};

#if defined(_WIN32)
#define FAKEXR_EXPORT extern "C" __declspec(dllexport)
#else
#define FAKEXR_EXPORT extern "C" __attribute__((visibility("default")))
#endif

typedef FakeXrState *(*FakeXrStateFunction)();

#endif
