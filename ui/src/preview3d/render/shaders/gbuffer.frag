#version 460
#extension GL_GOOGLE_include_directive : require
// Before the picture itself: depth, direction and gloss of every surface. The
// ray traced reflections and the ambient occlusion start from here.
#include "scene_common.glsl"

layout(location = 0) centroid in vec3 vWorldPos;
layout(location = 1) centroid in vec3 vNormal;
layout(location = 4) in vec4 vMaterial;
layout(location = 5) in float vEnvMask;
layout(location = 0) out vec4 outNormal;

void main()
{
    vec3 n = normalize(vNormal);
    if (dot(n, u.cameraPos.xyz - vWorldPos) < 0.0)
        n = -n;
    int kind = int(vEnvMask + 0.5);
    float roughness = vMaterial.z;
    if (kind == KIND_STAGE)
        roughness = stageRoughness(vWorldPos);
    else if (kind == KIND_MOLLETON || kind == KIND_LIGHT_WALL)
        roughness = 1.0;
    outNormal = vec4(n, roughness);
}
