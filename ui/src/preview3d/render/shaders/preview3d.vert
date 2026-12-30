#version 460
#extension GL_GOOGLE_include_directive : require
#include "scene_common.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec2 inUv;
layout(location = 4) in vec4 inMaterial;
layout(location = 5) in float inEnvMask;

// centroid: at the rim of a thin tube the values come from a point it covers
layout(location = 0) centroid out vec3 vWorldPos;
layout(location = 1) centroid out vec3 vNormal;
layout(location = 2) out vec4 vColor;
layout(location = 3) out vec2 vUv;
layout(location = 4) out vec4 vMaterial;
layout(location = 5) out float vEnvMask;

// the depth of the first pass has to match exactly
invariant gl_Position;

void main()
{
    vWorldPos = inPos;
    vNormal = inNormal;
    vColor = inColor;
    vUv = inUv;
    vMaterial = inMaterial;
    vEnvMask = inEnvMask;
    gl_Position = u.viewProj * vec4(inPos, 1.0);
    // The room walls only exist from inside. Someone who looks into the room
    // from outside must not have one in front of him.
    if (int(inEnvMask + 0.5) == KIND_LIGHT_WALL && dot(inNormal, u.cameraPos.xyz - inPos) <= 0.0)
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}
