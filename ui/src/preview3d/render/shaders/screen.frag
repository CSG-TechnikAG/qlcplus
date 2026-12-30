#version 460
#extension GL_GOOGLE_include_directive : require
// A display with the picture of the visuals. It is a light of its own: the
// lamps do not change it.
#include "scene_common.glsl"
layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 3) in vec2 vUv;
layout(location = 0) out vec4 outColor;

// Opposite of aces() in tonemap.frag: the picture keeps its colours. White stops
// a little below the top, so a display does not glare like a lamp.
vec3 beforeToneMapping(vec3 y)
{
    y = clamp(y, 0.0, 0.93);
    vec3 a = 2.51 - 2.43 * y;
    vec3 b = 0.59 * y - 0.03;
    return (b + sqrt(b * b + 0.56 * a * y)) / (2.0 * a);
}

const float EXPOSURE = 1.1;

void main()
{
    // its back is dark
    bool front = dot(vNormal, u.cameraPos.xyz - vWorldPos) > 0.0;
    vec3 color = front ? texture(screenPicture, vUv).rgb : vec3(0.004, 0.005, 0.008);
    outColor = vec4(max(beforeToneMapping(color) / EXPOSURE, vec3(0.0)), 1.0);
}
