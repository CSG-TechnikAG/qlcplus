#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene_common.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 5) in float inEnvMask;
layout(location = 0) out vec4 vColor;
layout(location = 1) flat out float vCover;   // 0 for light: it only adds colour
void main()
{
    // grid and room edges belong to the room: they fade with it in passthrough
    vColor = inColor;
    vCover = int(inEnvMask + 0.5) == KIND_ROOM_FLOOR ? 1.0 : 0.0;
    if (vCover > 0.5)
        vColor.a *= u.look.y * mix(0.22, 1.0, saturate(u.look.x * 3.0)); // and do not glow in the dark
    // lines lie on the floor and in the corners of the room: a bit closer to the
    // eye they are not half hidden by it
    gl_Position = u.viewProj * vec4(mix(inPos, u.cameraPos.xyz, 0.004), 1.0);
}
