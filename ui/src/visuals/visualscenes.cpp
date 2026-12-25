/*
  Q Light Controller Plus
  visualscenes.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualscenes.h"

#include "mmvisual.h"

using namespace MusicMode;

static const char *kToolbox = R"(
const float PI = 3.14159265, TAU = 6.2831853;
float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
vec2 hash2(vec2 p) { return vec2(hash(p), hash(p + 71.7)); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * noise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p + 7.3;
        a *= 0.5;
    }
    return v;
}
mat2 rot(float a) { float c = cos(a), s = sin(a); return mat2(c, -s, s, c); }
float sq(float x) { return x * x; }
float segment(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a, ba = b - a;
    return length(pa - ba * clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0));
}
/** A line of light: sharp core, soft glow. */
float glowLine(float d, float w) { return w * w / (d * d + w * w); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
)";

static const char *kSceneHead = R"(#version 330 core
in vec2 vUv;
out vec4 fragColor;
uniform vec4 uView;         // part of the whole canvas: offset, size
uniform float uAspect, uFlip;
uniform float uTime, uWall, uBeat, uBar, uPhrase, uBeats, uSeed, uDensity, uComplex, uGlow, uTension, uFlow, uBuild;
uniform int uVariant, uBpb, uNotes, uRays, uHasWave;
uniform vec4 uBands;        // sub, low, mid, high
uniform vec4 uHits;         // kick, snare, hat, perc
uniform vec4 uStems;        // drums, bass, vocals, other
uniform vec4 uHooks1;       // hit, shock (way, -1), burst, sparkle
uniform vec4 uHooks2;       // pulse, ripple, melody, scatter
uniform vec4 uSong;         // energy, loudness, vocals, playhead in beats
uniform vec4 uMood;         // arousal, valence, aggressive, major
uniform vec4 uCam;          // yaw, pitch, roll, height
uniform vec4 uCam2;         // travel, zoom, pan x, pan y
uniform vec4 uMove;         // pump, swell, rumble, evolve
uniform vec4 uMove2;        // bounce, sway, snap, shimmer
uniform vec4 uHook;         // place, light, vocal glow, dj x
uniform vec3 uP1, uP2, uP3, uAcc, uFloor, uMain;
uniform sampler2D uData, uWords, uUnder;
uniform float uHaze;        // 1 = haze in the room
uniform vec4 uWordArea;     // size of the text texture (aspect, used, -, -)
)";

static const char *kSceneTools = R"(
#define KICK uHits.x
#define SNARE uHits.y
#define HAT uHits.z
#define PERC uHits.w
#define HIT uHooks1.x
#define SHOCK uHooks1.y
#define BURST uHooks1.z
#define SPARK uHooks1.w
#define PULSE uHooks2.x
#define PUMP uMove.x
#define SWELL uMove.y
#define RUMBLE uMove.z
#define EVOLVE uMove.w
#define SHIMMER uMove2.w
#define TRAVEL uCam2.x
#define ENERGY uSong.x
#define VOCAL uHook.z

/** From dark to light in the colours of the show. */
vec3 ramp(float t) {
    t = clamp(t, 0.0, 1.0);
    return t < 0.5 ? mix(uP1 * 0.18, uMain, t * 2.0) : mix(uMain, mix(uAcc, vec3(1.0), 0.12), t * 2.0 - 1.0);
}
/** One of the colours of the show. */
vec3 slot(float t) {
    t = fract(t) * 3.0;
    return t < 1.0 ? uMain : (t < 2.0 ? uAcc : mix(uP1, uP3, 0.5));
}
vec3 hot(vec3 c, float t) { return mix(c, mix(c, vec3(1.0), 0.75), clamp(t, 0.0, 1.0)); }
/** Soft veils that drift into each other. */
float veil(vec2 p, float t) {
    vec2 q = vec2(fbm(p + vec2(0.0, 0.07 * t)), fbm(p + vec2(5.2, 1.3 - 0.05 * t)));
    return fbm(p + 1.8 * q + vec2(0.04 * t, 0.0));
}
/** Dust in the light: small, slow, every grain breathes on its own. */
float dust(vec2 p, float t, float scale, float share) {
    vec2 g = p * scale + vec2(0.05 * t, 0.03 * t), cell = floor(g), f = fract(g) - 0.5;
    float h = hash(cell + 17.0 * scale);
    if (h > share) return 0.0;
    float r = length(f - 0.6 * (hash2(cell + 3.1) - 0.5));
    return (1.0 - smoothstep(0.0, 0.09, r)) * (0.55 + 0.45 * sin(0.7 * t + 40.0 * h));
}
/** Direction of view for worlds with depth. */
vec3 look(vec2 p) {
    vec3 d = normalize(vec3(p, 0.9 * uCam2.y));
    d.yz = rot(-uCam.y) * d.yz;
    d.xz = rot(uCam.x) * d.xz;
    return d;
}
/** Fog that hides the end of the world. */
float fog(float t, float k) { return exp(-k * t); }
/** Lines of a grid that stay calm in the distance. */
float gridLine(vec2 g, float w) {
    vec2 fw = fwidth(g) + 1e-4, a = abs(fract(g - 0.5) - 0.5);
    vec2 l = smoothstep(w + fw, w - fw * 0.2, a) * clamp(1.4 - fw * 3.0, 0.0, 1.0);
    return max(l.x, l.y);
}
vec4 wave(float beats) { return texture(uData, vec2((clamp(uSong.w + beats, 0.0, 127.0) + 0.5) / 128.0, 0.5 / 6.0)); }
vec4 past(float x) { return texture(uData, vec2((clamp(x, 0.0, 1.0) * 127.0 + 0.5) / 128.0, 1.5 / 6.0)); }
vec4 note(int i) { return texelFetch(uData, ivec2(i, 2), 0); }
vec4 rayAt(int i, int row) { return texelFetch(uData, ivec2(i, 3 + row), 0); }
/** Words on the picture, 0..1. p in units of the height of the picture. */
float words(vec2 p, float size) {
    vec2 q = p / size;
    q.x /= max(uWordArea.x, 0.01);
    q += 0.5;
    if (uWordArea.y < 0.5 || any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) return 0.0;
    return texture(uWords, vec2(q.x, 1.0 - q.y)).r;
}
)";

static const char *kSceneMain = R"(
void main() {
    vec2 uv = uView.xy + vUv * uView.zw;
    if (uFlip > 0.5) uv.x = 1.0 - uv.x;
    vec2 p = vec2((uv.x - 0.5) * uAspect, uv.y - 0.5);
    p = rot(uCam.z) * p;
    fragColor = vec4(max(scene(p), vec3(0.0)), 1.0);
}
)";
/** Flat worlds: the camera moves the paper. */
static const char *kFlat = "\n#define FLAT(p) ((p - vec2(uCam2.z + 0.06 * uMove2.y, uCam2.w + 0.05 * uMove2.x)) / (uCam2.y * (1.0 + 0.10 * PUMP)))\n";

/*****************************************************************************
 * 4.1 Calm and atmospheric
 *****************************************************************************/

static const char *kVoid = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float r = length(p), t = uTime + 0.08 * uWall, breath = 0.55 + 0.45 * PULSE + 0.3 * KICK;
    vec3 c = uFloor * 0.025 * (1.0 - smoothstep(0.1, 1.2, r));
    float v = veil(1.4 * p + 19.0 * uSeed, 0.6 * t);
    if (uVariant == 3)          // slow banks of fog
        c += mix(uFloor, uP1, v) * pow(v, 2.6) * (0.35 + 0.8 * uDensity) * (0.6 + 0.8 * smoothstep(0.5, -0.4, p.y));
    else
        c += uP1 * 0.20 * pow(v, 4.0);
    c += mix(uP1, uAcc, 0.3) * (dust(p + 7.0 * uSeed, 1.5 * t, 12.0, 0.08 + 0.3 * uDensity) + 0.6 * dust(p + 3.0, 2.0 * t, 22.0, 0.06 + 0.2 * uDensity));
    if (uVariant == 1) {        // one line
        float y = p.y - 0.02 * sin(5.0 * p.x + 0.7 * t) * (0.4 + SWELL) - 0.03 * (noise(vec2(9.0 * p.x, 3.0 * t)) - 0.5) * (0.3 + 2.0 * uBands.z);
        c += uMain * glowLine(y, 0.0035 + 0.004 * breath) * exp(-1.6 * p.x * p.x) * (0.5 + breath);
    }
    if (uVariant == 2) {        // one point of light
        float d = length(p - vec2(0.02 * sin(0.21 * t), 0.02 * cos(0.17 * t)));
        c += uMain * (glowLine(d, 0.018 + 0.03 * breath) + 0.10 * exp(-7.0 * d)) * (0.5 + breath);
    }
    return c + uMain * HIT * 0.5 * exp(-5.0 * r * r);
}
)";

static const char *kFluid = R"(
vec3 scene(vec2 q) {
    vec2 p = 1.5 * FLAT(q) + 11.0 * uSeed;
    float t = 0.35 * uTime + 0.04 * uWall;
    // every bar a drop of colour falls in
    float drop = floor(uBeat / float(uBpb)), age = uBar;
    vec2 at = 0.7 * (hash2(vec2(drop, uSeed)) - 0.5) * vec2(1.6, 0.8);
    vec2 g = FLAT(q) - at;
    vec2 push = normalize(g + 1e-3) * exp(-9.0 * dot(g, g)) * (0.35 * (1.0 - age) * (0.3 + KICK + PULSE) + 0.5 * HIT);
    p -= push;
    vec2 a = vec2(fbm(p + vec2(0.0, 0.5 * t)), fbm(p + vec2(5.2, 1.3 - 0.4 * t)));
    vec2 b = vec2(fbm(p + 2.6 * a + vec2(1.7, 9.2) + 0.25 * t * uFlow), fbm(p + 2.6 * a + vec2(8.3, 2.8) - 0.2 * t));
    float v = fbm(p + 2.8 * b * (1.0 + 0.3 * SWELL));
    vec3 c;
    if (uVariant == 0) {        // ink in water
        float ink = smoothstep(0.38, 0.75, v), thread = pow(1.0 - abs(2.0 * fract(3.0 * v + b.x) - 1.0), 6.0);
        c = mix(uP1 * 0.05, uMain, ink * b.x * 1.5) + uAcc * thread * ink * 0.35 + uP3 * 0.35 * sq(a.y) * ink;
    } else if (uVariant == 1) { // smoke
        float s = smoothstep(0.30, 0.85, v * (0.9 + 0.5 * uDensity));
        c = mix(uFloor * 0.04, mix(uP1, uMain, a.x), s * s) * (0.5 + 0.9 * b.y);
    } else {                    // marbled oil
        float s = sin(16.0 * v + 5.0 * b.x + 0.5 * t);
        c = mix(uP1 * 0.25, uMain, 0.5 + 0.5 * s) * (0.35 + 0.7 * b.y) + uAcc * 0.5 * pow(max(0.0, s), 14.0);
    }
    c += uMain * 0.5 * exp(-14.0 * dot(g, g)) * (1.0 - age) * (0.2 + PULSE + KICK);
    return c * (0.6 + 0.7 * uDensity) * (1.0 + 0.6 * VOCAL + 0.8 * HIT);
}
)";

static const char *kCosmos = R"(
float stars(vec2 p, float scale, float share) {
    vec2 g = p * scale, cell = floor(g), f = fract(g) - 0.5;
    float h = hash(cell + scale);
    vec2 at = 0.7 * (hash2(cell + 5.5) - 0.5);
    float d = length(f - at);
    return step(h, share) * (0.0016 / (d * d + 0.0016)) * (0.6 + 0.4 * sin(2.0 * uWall + 60.0 * h)) * smoothstep(0.5, 0.2, d);
}
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y + vec2(0.35 * uCam.x, -0.5 * uCam.y - 0.25 * uCam.w);
    float t = uTime + 0.1 * uWall, near = 1.0 + 0.3 * uBuild;
    vec3 c = vec3(0.0);
    // star layers come closer
    for (int i = 0; i < 4; i++) {
        float z = fract(0.25 * float(i) - 0.02 * TRAVEL - 0.004 * t), s = mix(26.0, 3.0, 1.0 - z);
        c += mix(uMain, vec3(1.0), 0.6) * stars(p + 3.7 * float(i), s, 0.10 + 0.14 * uDensity) * sin(PI * z) * (0.5 + SHIMMER);
    }
    float cloud = veil(1.5 * p * near + 13.0 * uSeed, 0.8 * t);
    if (uVariant != 1)
        c += (mix(uP1, uMain, smoothstep(0.35, 0.7, cloud)) * pow(cloud, 2.4) * (0.35 + 0.9 * uDensity)
              + uP3 * 0.7 * pow(fbm(2.6 * p - 0.03 * t + 31.0 * uSeed), 4.0)) * (uVariant == 0 ? 1.15 : 0.55);
    if (uVariant == 2) {        // a planet with a ring
        vec2 o = p - vec2(0.22 * uFlow, -0.02);
        float r = 0.21 * (1.0 + 0.05 * SWELL + 0.03 * PUMP), d = length(o);
        vec2 l = vec2(-0.6 * uFlow, 0.55);
        vec2 e = rot(0.42) * o;
        float ring = length(vec2(e.x, e.y * 4.2)), band = smoothstep(1.35 * r, 1.42 * r, ring) * smoothstep(2.15 * r, 2.0 * r, ring);
        band *= 0.45 + 0.55 * noise(vec2(70.0 * ring, 1.0));
        vec3 ringLight = mix(uAcc, uMain, 0.4) * band * 0.7;
        if (d < r) {
            vec3 n = vec3(o / r, sqrt(max(0.0, 1.0 - d * d / (r * r))));
            float light = max(0.0, dot(n, normalize(vec3(l, 0.35))));
            float stripes = fbm(vec2(1.5 * n.x + 0.03 * t, 9.0 * (n.y + 0.15 * n.x)));
            c = mix(uP1, uMain, stripes) * (light * 1.1 + 0.015) + uAcc * pow(1.0 - n.z, 3.0) * light;
            if (e.y < 0.0) c = mix(c, ringLight, clamp(band, 0.0, 0.8));
        } else {
            c += ringLight + uMain * 0.16 * exp(-9.0 * (d - r)) * max(0.0, 0.4 + dot(normalize(o), l));
        }
    }
    if (uVariant == 3) {        // a galaxy
        vec2 o = p;
        o.y *= 1.9;
        o = rot(0.35) * o;
        float d = length(o), a = atan(o.y, o.x) + 5.0 * d * uFlow - 0.06 * t * uFlow;
        float arms = pow(0.5 + 0.5 * cos(2.0 * a + 9.0 * log(d + 0.03)), 2.0);
        float dusty = 0.4 + 0.9 * fbm(7.0 * o + 3.0);
        c += mix(uAcc, uMain, smoothstep(0.0, 0.3, d)) * (arms * dusty * exp(-5.5 * d) * 1.3 + 0.9 * exp(-22.0 * d)) * (0.8 + 0.4 * PULSE);
    }
    // after a hit stars burst out of the middle
    float a = atan(p.y, p.x), streak = pow(noise(vec2(40.0 * a, 1.0 + floor(uBeats / 4.0))), 14.0);
    c += uAcc * streak * 3.0 * (HIT + 0.6 * BURST) * exp(-2.0 * length(p));
    return c * (1.0 + 0.5 * VOCAL);
}
)";

static const char *kFractal = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = 0.06 * uTime + 0.01 * uWall;
    vec3 c = vec3(0.0);
    if (uVariant == 0) {        // slow flight into a Julia set
        float z = 0.9 * pow(0.62, 2.5 + 2.5 * sin(0.12 * uTime + 6.0 * uSeed));
        vec2 k = 0.7885 * vec2(cos(2.3 + 0.35 * sin(t) + 0.3 * uSeed + 0.2 * EVOLVE), sin(2.3 + 0.35 * sin(t) + 0.3 * uSeed));
        vec2 w = rot(0.4 * t) * p * 2.6 * z + 0.35 * vec2(cos(0.5 * t), sin(0.4 * t));
        float n = 0.0, trap = 1e3;
        for (int i = 0; i < 64; i++) {
            w = vec2(w.x * w.x - w.y * w.y, 2.0 * w.x * w.y) + k;
            trap = min(trap, abs(w.x * w.y));
            if (dot(w, w) > 16.0) break;
            n += 1.0;
        }
        float s = n < 63.0 ? (n - log2(log2(dot(w, w))) + 4.0) / 40.0 : 0.0;
        c = ramp(0.15 + 0.85 * sqrt(clamp(s, 0.0, 1.0))) * smoothstep(0.02, 0.35, s) + uAcc * 0.5 * exp(-60.0 * trap) * step(n, 62.0);
    } else {                    // folded space: mirrors (1) and flames (2)
        vec2 w = rot(0.3 * t * uFlow) * p * (uVariant == 1 ? 1.7 : 1.2) + 0.15 * vec2(sin(t), cos(1.3 * t));
        float sum = 0.0, trap = 1e3;
        vec2 fold = vec2(0.62 + 0.05 * sin(t), 0.45 + 0.06 * cos(0.8 * t) + 0.04 * EVOLVE);
        for (int i = 0; i < 9; i++) {
            w = abs(w) - fold * 0.5;
            w *= rot(0.55 + 0.25 * sin(0.7 * t + float(i) * 0.3));
            float r2 = clamp(dot(w, w), 0.18, 1.0);
            w = w / r2 * 0.72;
            trap = min(trap, abs(w.y));
            sum += exp(-6.0 * abs(length(w) - 0.6));
        }
        float v = sum / 9.0;
        c = uVariant == 1 ? ramp(v * 1.5) * (0.25 + v) + uAcc * 0.8 * exp(-38.0 * trap)
                          : mix(uP1, uMain, v) * pow(v, 1.6) * 1.8 + mix(uAcc, vec3(1.0), 0.2) * 0.5 * exp(-18.0 * trap) * v;
    }
    return c * (0.55 + 0.8 * uDensity) * (1.0 + 0.4 * PULSE + 0.6 * HIT) * (1.0 - 0.5 * smoothstep(0.4, 1.1, length(q)));
}
)";

static const char *kOrganic = R"(
vec3 scene(vec2 q) {
    float t = uTime + 0.15 * uWall, height = 0.5 + 0.8 * uMood.x;
    vec2 p = (q - uCam2.zw - vec2(0.05 * uMove2.y, 0.0)) / uCam2.y;
    p.y += 0.25 * uCam.w;
    vec3 c = vec3(0.0);
    if (uVariant == 0) {        // the sea at night
        float horizon = 0.12;
        c = mix(uP1 * 0.25, uFloor * 0.02, smoothstep(horizon, 0.6, p.y));
        c += uMain * 0.6 * exp(-60.0 * sq(length(p - vec2(0.0, horizon + 0.12)) - 0.03));
        if (p.y < horizon) {
            float z = 0.09 / (horizon - p.y + 0.012), x = p.x * z * 7.0;
            float w = 0.0, a = 0.5;
            vec2 g = vec2(x, 7.0 * z + 0.6 * t);
            for (int i = 0; i < 4; i++) {
                w += a * abs(sin(g.x + 1.3 * noise(g + t * 0.4)) * cos(0.8 * g.y + noise(1.7 * g - 0.3 * t)));
                g = 1.9 * rot(0.6) * g + 3.0;
                a *= 0.5;
            }
            float crest = pow(clamp(w * height * (1.0 + 0.4 * SWELL), 0.0, 1.0), 3.0);
            float path = exp(-sq(p.x * 3.2 / (0.4 + 3.0 * (horizon - p.y))));
            c = mix(uP1 * 0.10, uMain, crest * 0.8) * (0.35 + 0.9 * crest) + mix(uAcc, uMain, 0.4) * crest * path * (1.2 + VOCAL);
            c *= smoothstep(0.0, 0.03, horizon - p.y) * 0.8 + 0.2;
        }
    } else if (uVariant == 1) { // light at the bottom of a pool
        vec2 g = mod(5.2 * p + 9.0 * uSeed, TAU) - 250.0, i = g;
        float s = 1.0;
        for (int n = 0; n < 5; n++) {
            float k = 0.5 * t * (1.0 - 3.5 / float(n + 1));
            i = g + vec2(cos(k - i.x) + sin(k + i.y), sin(k - i.y) + cos(k + i.x));
            s += 1.0 / length(vec2(g.x / (sin(i.x + k) / 0.005), g.y / (cos(i.y + k) / 0.005)));
        }
        float v = pow(abs(1.17 - pow(s / 5.0, 1.4)), 8.0);
        v = clamp(v, 0.0, 1.3) * (0.55 + 0.9 * fbm(1.3 * p + 0.1 * t));
        c = uP1 * 0.10 + uMain * v * (0.5 + 0.7 * height) + uAcc * 0.5 * v * v * (0.3 + SHIMMER);
    } else if (uVariant == 2) { // clouds with light behind them
        float a = fbm(vec2(1.6 * p.x + 0.05 * t * uFlow, 2.6 * p.y) + 7.0 * uSeed + 0.5 * fbm(3.0 * p + 0.04 * t));
        float b = fbm(vec2(1.6 * p.x + 0.05 * t * uFlow, 2.6 * p.y) + 7.0 * uSeed + vec2(0.05, 0.09) + 0.5 * fbm(3.0 * p + 0.04 * t));
        float d = smoothstep(0.35, 0.8, a);
        vec3 sky = mix(uMain * 0.5, uP1 * 0.10, smoothstep(-0.45, 0.4, p.y));
        c = mix(sky, mix(uP1 * 0.2, mix(uMain, uAcc, 0.35), clamp(2.8 * (a - b) + 0.35, 0.0, 1.0)), d);
    } else {                    // northern lights
        float s = 0.0;
        vec3 sum = vec3(0.0);
        for (int i = 0; i < 4; i++) {
            float k = float(i), x = p.x * (1.0 + 0.25 * k) + 3.0 * k + 5.0 * uSeed;
            float line = -0.02 + 0.07 * k + 0.16 * (fbm(vec2(1.4 * x + 0.06 * t * uFlow, 0.13 * t + k)) - 0.4) * (0.7 + height);
            float up = p.y - line;
            float curtain = exp(-max(up, 0.0) * (5.0 - 2.0 * height)) * smoothstep(-0.02, 0.015, up);
            float fold = 0.35 + 0.65 * noise(vec2(16.0 * x + 2.0 * fbm(vec2(3.0 * x, 0.2 * t)), 0.4 * t));
            sum += mix(uMain, uAcc, clamp(2.2 * up + 0.12 * k, 0.0, 1.0)) * curtain * fold * (0.40 + 0.25 * SWELL + 0.4 * VOCAL);
        }
        c = sum + uP1 * 0.05 * (1.0 - vUv.y) + vec3(0.5) * dust(p, 0.3 * uWall, 26.0, 0.10);
        c *= smoothstep(-0.47, -0.30, p.y) * 0.9 + 0.1;
    }
    return c * (0.6 + 0.6 * uDensity) * (1.0 + 0.35 * PULSE + 0.7 * HIT + 0.5 * VOCAL);
}
)";

static const char *kBokeh = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = uTime + 0.2 * uWall;
    vec3 c = uFloor * 0.03 + uP1 * 0.04 * (1.0 - vUv.y);
    // discs in four depths, the ones in front are the largest
    for (int k = 0; k < 4; k++) {
        float depth = float(k) / 3.0, size = mix(5.5, 2.4, depth), sharp = mix(0.10, 0.03, 1.0 - abs(depth - 0.35 - 0.3 * VOCAL));
        vec2 g = p * size + vec2(0.03 * t * uFlow * (0.4 + depth), 0.02 * t * (0.3 + depth)) + 17.0 * float(k) + 5.0 * uSeed;
        vec2 cell = floor(g), f = fract(g);
        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
            vec2 o = vec2(x, y), id = cell + o;
            float h = hash(id + 3.0 * float(k));
            if (h > 0.25 + 0.45 * uDensity) continue;
            vec2 at = o + 0.5 + 0.7 * (hash2(id) - 0.5) + 0.08 * vec2(sin(0.3 * t + 20.0 * h), cos(0.23 * t + 31.0 * h));
            float r = (0.16 + 0.22 * hash(id + 9.0)) * (1.0 + 0.15 * SWELL), d = length(f - at);
            float disc = smoothstep(r + sharp, r - sharp, d) * (0.55 + 0.45 * smoothstep(0.5 * r, r, d));
            float twinkle = 0.55 + 0.45 * sin(0.8 * t + 50.0 * h) + 0.6 * SHIMMER * step(0.5, fract(7.0 * h + 0.25 * floor(uBeat)));
            vec3 tone = uVariant == 0 ? mix(uAcc, uMain, h * 2.0) : (uVariant == 1 ? mix(uP1, uAcc, step(0.35, h) * 0.8) : slot(5.0 * h));
            c += tone * disc * twinkle * mix(0.16, 0.42, 1.0 - depth);
        }
    }
    return c * (1.0 + 0.25 * PULSE + 0.5 * HIT);
}
)";

static const char *kEmbers = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float t = uTime * (1.0 + 1.5 * uTension + uBuild) + 0.1 * uWall;
    float up = uVariant == 1 ? -0.35 : 1.0;             // ash falls
    float bed = fbm(vec2(3.0 * p.x + 4.0 * uSeed, 0.4 * t));
    vec3 c = uVariant == 1 ? uP1 * 0.03 : mix(uP1, uMain, bed) * 0.9 * exp(-8.0 * max(0.0, p.y + 0.5 - 0.10 * bed * (1.0 + SWELL))) * (0.5 + 0.6 * SWELL + 0.3 * PULSE);
    for (int k = 0; k < 6; k++) {
        float depth = float(k) / 5.0, size = mix(13.0, 5.0, depth), speed = mix(0.25, 0.75, depth);
        vec2 g = p * size;
        g.y -= up * speed * t * 2.0;
        g.x += 0.6 * sin(0.5 * g.y + 0.7 * t + 9.0 * float(k)) + 23.0 * float(k) + 9.0 * uSeed;
        vec2 cell = floor(g), f = fract(g) - 0.5;
        float h = hash(cell);
        if (h > 0.12 + 0.30 * uDensity + 0.15 * uBands.y) continue;
        vec2 at = vec2(0.44, 0.30) * (hash2(cell + 2.0) - 0.5);
        vec2 e = f - at;
        e.y *= uVariant == 1 ? 1.0 : 0.6;
        float d = length(e), flick = 0.5 + 0.5 * sin(9.0 * t * (0.5 + h) + 90.0 * h) + 0.8 * SHIMMER;
        float life = uVariant == 1 ? 0.8 : smoothstep(0.62, -0.35, p.y);
        vec3 tone = uVariant == 2 ? mix(uAcc, vec3(1.0), 0.25) : mix(uMain, uAcc, 0.5 + 0.5 * sin(60.0 * h));
        c += tone * (0.004 / (d * d + 0.004)) * smoothstep(0.20, 0.05, d) * flick * life * mix(0.45, 1.3, depth);
    }
    return c * (1.0 + 0.8 * HIT);
}
)";

static const char *kRain = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float t = uTime + 0.2 * uWall, much = 0.35 + 0.5 * uDensity + 0.3 * uBands.w + 0.3 * (0.5 - uMood.y);
    vec3 c = vec3(0.0);
    vec3 neon = mix(uMain, uAcc, 0.5 + 0.5 * sin(3.0 * p.x + 4.0 * uSeed));
    if (uVariant == 0) {        // drops run down a window, the city behind it
        for (int i = 0; i < 16; i++) {
            float h = hash(vec2(i, uSeed));
            float d = length(p - vec2((h - 0.5) * 1.9, 0.55 * (hash(vec2(i, 4.0)) - 0.55)));
            c += slot(3.7 * h) * 0.16 * smoothstep(0.16, 0.08, d) * (0.6 + 0.4 * sin(t * 0.4 + 9.0 * h));
        }
        for (int k = 0; k < 3; k++) {
            vec2 g = p * vec2(9.0, 3.0) * (1.0 + 0.5 * float(k)) + 11.0 * float(k);
            float col = floor(g.x), h = hash(vec2(col, k));
            g.y += t * (0.25 + 0.5 * h) + 7.0 * h;
            vec2 cell = vec2(col, floor(g.y)), f = vec2(fract(g.x) - 0.5, fract(g.y) - 0.5);
            if (hash(cell + 3.0) > 0.42 * much) continue;
            float wobble = 0.18 * sin(8.0 * p.y + 20.0 * h);
            vec2 e = vec2(f.x - wobble, (f.y + 0.25) * 0.45);
            float drop = smoothstep(0.13, 0.09, length(e)), tail = smoothstep(0.045, 0.0, abs(f.x - wobble)) * smoothstep(-0.25, 0.0, f.y) * smoothstep(0.5, 0.1, f.y) * 0.30;
            c = mix(c, mix(uP1 * 0.10, neon, smoothstep(0.10, -0.10, e.y)), 0.75 * drop) + neon * 0.25 * tail;
            c += vec3(0.9) * 0.6 * smoothstep(0.03, 0.0, length(e - vec2(-0.03, 0.03)));
        }
    } else {
        // streaks in three depths
        for (int k = 0; k < 3; k++) {
            float s = 14.0 + 14.0 * float(k);
            vec2 g = vec2(p.x + 0.12 * p.y, p.y) * vec2(s, 1.6 + 0.5 * float(k)) + 3.0 * float(k);
            float h = hash(vec2(floor(g.x), k));
            g.y += t * (3.0 + 2.0 * h) + 9.0 * h;
            float on = step(hash(vec2(floor(g.x), floor(g.y))), much);
            float line = smoothstep(0.10, 0.0, abs(fract(g.x) - 0.5)) * smoothstep(0.0, 0.7, fract(g.y)) * smoothstep(1.0, 0.8, fract(g.y));
            c += (uVariant == 2 ? slot(h * 3.0) : mix(uMain, vec3(1.0), 0.35)) * line * on * (0.5 - 0.13 * float(k));
        }
        // rings on the dark water
        float ground = -0.14;
        if (p.y < ground) {
            float z = 0.22 / (ground - p.y + 0.03);
            vec2 w = vec2(p.x * z, z) * 1.3;
            float ring = 0.0;
            for (int i = 0; i < 6; i++) {
                float beat = floor(uBeat - 0.0) - float(i), age = uBeat - beat;
                vec2 at = vec2(3.6 * (hash(vec2(beat, i * 0.0 + 1.0)) - 0.5), 0.9 + 2.6 * hash(vec2(beat, 2.0)));
                float r = length(w - at), k = r - 0.55 * age;
                ring += exp(-60.0 * k * k) * exp(-0.8 * age) * (i == 0 ? 1.0 + 2.0 * KICK : 1.0);
            }
            float shine = pow(noise(vec2(2.0 * w.x, 11.0 * w.y + t)), 3.0);
            c += (uVariant == 2 ? neon : uMain) * (0.20 * shine + 0.5 * ring) * smoothstep(6.5, 1.0, z);
        } else {
            c += mix(uP1, neon, 0.3) * 0.10 * exp(-7.0 * (p.y - ground));
        }
    }
    return c * (1.0 + 0.6 * HIT + 0.3 * PULSE);
}
)";

static const char *kUnderwater = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float t = uTime + 0.2 * uWall, deep = smoothstep(0.6, -0.6, p.y);
    p += 0.012 * vec2(sin(6.0 * p.y + t), cos(5.0 * p.x + 0.8 * t));
    vec3 top = uVariant == 1 ? mix(uMain, uAcc, 0.4) : uMain;
    vec3 c = mix(top * (uVariant == 2 ? 0.05 : 0.32), uP1 * 0.03, deep);
    if (uVariant != 2) {        // shafts of light from above
        float a = (p.x - 0.15 * sin(0.1 * t)) / (1.5 - p.y);
        float s = fbm(vec2(9.0 * a + 0.15 * t * uFlow, 0.12 * t)) * fbm(vec2(21.0 * a - 0.10 * t, 0.2 * t + 5.0));
        c += top * 3.2 * pow(s, 1.6) * (1.0 - 0.75 * deep) * (0.6 + 1.0 * uBands.y + 0.5 * SWELL);
        vec2 g = 7.0 * vec2(p.x / (0.7 - p.y), 1.0 / (0.7 - p.y));
        c += top * 0.35 * pow(1.0 - abs(2.0 * noise(g + 0.5 * t) - 1.0), 8.0) * smoothstep(0.0, 0.5, p.y);
    } else {                    // glowing plankton
        for (int k = 0; k < 3; k++)
            c += mix(uAcc, uMain, 0.3 * float(k)) * dust(p + 5.0 * float(k), 3.0 * t, 9.0 + 7.0 * float(k), 0.15 + 0.35 * uDensity) * (1.2 - 0.25 * float(k)) * (0.7 + SHIMMER);
    }
    // bubbles rise with the middle of the sound
    for (int k = 0; k < 3; k++) {
        vec2 g = p * (6.0 + 4.0 * float(k)) + vec2(0.4 * sin(2.0 * p.y + t + float(k)), -0.5 * t * (1.0 + 0.3 * float(k))) + 9.0 * float(k);
        vec2 cell = floor(g), f = fract(g) - 0.5;
        float h = hash(cell);
        if (h > 0.05 + 0.22 * uBands.z + 0.10 * uDensity) continue;
        float r = 0.08 + 0.16 * hash(cell + 1.0), d = length(f - 0.4 * (hash2(cell) - 0.5));
        c += top * (0.6 * smoothstep(0.035, 0.0, abs(d - r)) + 0.7 * smoothstep(0.06, 0.0, length(f - 0.4 * (hash2(cell) - 0.5) - vec2(-0.4, 0.4) * r)));
    }
    return c * (0.8 + 0.4 * uDensity) * (1.0 + 0.4 * PULSE + 0.5 * HIT);
}
)";

static const char *kHorizon = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    p.y -= -0.10 * uCam.w + 0.6 * uCam.y;
    float line = -0.12, t = uTime + 0.1 * uWall;
    float rise = clamp(0.35 * ENERGY + 0.55 * uBuild + 0.02 * uBeats / 4.0 * 0.3, 0.0, 1.0);
    float r = 0.17 * (1.0 + 0.04 * SWELL + 0.03 * PUMP), sunY = line - 0.06 + 0.30 * rise + 0.05 * HIT;
    vec2 o = p - vec2(0.0, sunY);
    float d = length(o), sky = smoothstep(line, 0.55, p.y);
    vec3 c = mix(mix(uMain, uAcc, 0.25) * 0.42, uP1 * 0.05, pow(sky, 0.6));
    if (uVariant != 0) c = mix(uP1 * 0.22, uFloor * 0.02, pow(sky, 0.7));
    vec3 disc = vec3(0.0);
    if (uVariant == 0)          // sunset
        disc = mix(uAcc, vec3(1.0), 0.25) * smoothstep(r, r - 0.006, d) + mix(uMain, uAcc, 0.5) * 0.45 * exp(-6.0 * max(0.0, d - r));
    else if (uVariant == 1) {   // moonrise
        float crater = 0.65 + 0.5 * fbm(9.0 * o + 4.0 * uSeed);
        disc = mix(uMain, vec3(1.0), 0.6) * crater * smoothstep(r, r - 0.005, d) * 0.9 + uMain * 0.25 * exp(-8.0 * max(0.0, d - r));
    } else {                    // eclipse
        float a = atan(o.y, o.x), flare = 0.6 + 0.8 * fbm(vec2(5.0 * cos(a), 5.0 * sin(a)) + 0.3 * t);
        disc = mix(uAcc, vec3(1.0), 0.3) * (glowLine(d - r, 0.006 + 0.008 * PULSE) * 1.2 + 0.5 * flare * exp(-14.0 * max(0.0, d - r))) * smoothstep(r - 0.012, r, d);
        if (d < r - 0.004) c *= 0.05;
    }
    // haze in layers in front of it
    float band = fbm(vec2(1.2 * p.x + 0.02 * t * uFlow, 14.0 * p.y + 3.0 * uSeed));
    c += disc * (1.0 - 0.55 * smoothstep(0.45, 0.75, band) * smoothstep(0.25, -0.05, p.y - line));
    if (uVariant != 0) c += vec3(0.6) * dust(p, 0.2 * uWall, 24.0, 0.12) * sky;
    if (p.y < line) {           // and its way across the water
        float z = line - p.y, deep = 1.0 / (z + 0.035), w = 0.6 * noise(vec2(3.5 * p.x * deep, 9.0 * deep + 0.9 * t)) + 0.4 * noise(vec2(9.0 * p.x * deep, 23.0 * deep - 1.3 * t));
        float path = exp(-sq(p.x / (0.09 + 0.9 * z))) * smoothstep(0.40, 0.68, w);
        c = mix(uP1 * 0.09, uFloor * 0.01, smoothstep(0.0, 0.4, z)) * (0.6 + 0.8 * w) + (uVariant == 0 ? mix(uAcc, uMain, 0.3) : mix(uMain, vec3(1.0), 0.3)) * path * (0.35 + 0.8 * rise);
    }
    c += uAcc * 0.35 * glowLine(p.y - line, 0.002) * exp(-4.0 * p.x * p.x);
    return c * (0.75 + 0.35 * uDensity) * (1.0 + 0.5 * VOCAL + 0.5 * HIT + 0.2 * PULSE);
}
)";
/*****************************************************************************
 * 4.2 Geometric and architectural
 *****************************************************************************/

static const char *kGeometry = R"(
vec3 turn(vec3 v, float a, float b) { v.xz = rot(a) * v.xz; v.yz = rot(b) * v.yz; return v; }
vec2 onto(vec3 v) { return v.xy * 1.15 / (2.6 - v.z); }
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float t = 0.35 * uTime, a = uCam.x + 0.5 * t * uFlow, b = uCam.y + 0.35 * sin(0.4 * t) + 0.3;
    float jitter = 0.004 * SHIMMER, punch = 0.62 * (1.0 + 0.30 * PUMP + 0.12 * RUMBLE + 0.25 * HIT);
    vec3 c = uFloor * 0.02;
    if (uVariant == 0) {        // wire polyhedron: an icosahedron in a larger one
        const float G = 1.618034;
        vec3 v[12] = vec3[12](vec3(-1, G, 0), vec3(1, G, 0), vec3(-1, -G, 0), vec3(1, -G, 0), vec3(0, -1, G), vec3(0, 1, G),
                              vec3(0, -1, -G), vec3(0, 1, -G), vec3(G, 0, -1), vec3(G, 0, 1), vec3(-G, 0, -1), vec3(-G, 0, 1));
        for (int s = 0; s < 2; s++) {
            float size = s == 0 ? punch : 1.35 + 0.1 * SWELL, turnby = s == 0 ? 1.0 : -0.6;
            vec3 w[12];
            for (int i = 0; i < 12; i++) w[i] = turn(v[i] / 1.902, a * turnby, b * turnby) * size;
            for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) {
                if (distance(v[i], v[j]) > 2.01) continue;
                float d = segment(p, onto(w[i]), onto(w[j])) + jitter * (noise(p * 90.0 + uWall * 5.0) - 0.5);
                float depth = 0.5 + 0.3 * (w[i].z + w[j].z);
                vec3 tone = s == 0 ? mix(uMain, uAcc, clamp(SNARE + HIT, 0.0, 1.0)) : uP1 * 0.55;
                c += tone * (glowLine(d, 0.0022 + 0.002 * PULSE) * 1.1 + 0.05 * glowLine(d, 0.02)) * clamp(depth, 0.12, 1.2);
            }
            if (s == 0) for (int i = 0; i < 12; i++) c += uAcc * glowLine(length(p - onto(w[i])), 0.006 + 0.008 * KICK) * clamp(0.5 + 0.7 * w[i].z, 0.1, 1.2);
        }
    } else if (uVariant == 1) { // planes made of lines cross each other
        for (int k = 0; k < 3; k++) {
            float s = float(k) - 1.0;
            vec2 g = rot(0.9 * s + 0.25 * sin(0.3 * t + s) + uCam.x * 0.3) * p;
            float bend = 0.10 * sin(3.0 * g.x + 1.2 * t * uFlow + 2.0 * s) * (0.6 + SWELL) + 0.05 * RUMBLE * sin(9.0 * g.x);
            float x = (g.y + bend) * (13.0 + 5.0 * float(k)) * (1.0 - 0.12 * PUMP) - TRAVEL * 0.6 * uFlow;
            float fw = fwidth(x) + 0.01, w = 0.045 + 0.05 * PULSE;
            float l = smoothstep(w + fw, w, abs(fract(x) - 0.5)) * smoothstep(0.55, 0.15, abs(g.y + bend));
            c += (k == 1 ? uMain : (k == 0 ? uP1 : uAcc * 0.8)) * l * (0.35 + 0.5 * uDensity) * (0.7 + 0.6 * hash(vec2(floor(x), k)));
        }
    } else {                    // shards of glass
        for (int i = 0; i < 14; i++) {
            float h = hash(vec2(i, uSeed)), z = fract(h + 0.05 * TRAVEL), s = 0.5 / (1.6 - 1.4 * z);
            vec2 at = (hash2(vec2(i, 3.0 + uSeed)) - 0.5) * vec2(1.9, 1.1) * (0.6 + 2.0 * s) * (1.0 + 0.4 * HIT);
            vec2 e = rot(6.0 * h + 0.4 * t * (h - 0.5) + 0.6 * SNARE) * (p - at) / (s * (0.35 + 0.3 * PUMP + 0.2 * h));
            float d = max(max(-e.y - 0.35, dot(e, vec2(0.85, 0.52)) - 0.42), dot(e, vec2(-0.75, 0.66)) - 0.42);
            float aa = 0.008 / s, fade = sin(PI * z);
            float shade = 0.5 + 0.5 * sin(5.0 * e.x + 3.0 * e.y + 9.0 * h + t);
            c += mix(uP1, uMain, shade) * smoothstep(aa, -aa, d) * 0.20 * fade * (0.5 + uDensity);
            c += mix(uMain, uAcc, clamp(shade + SNARE, 0.0, 1.0)) * glowLine(d, 0.012 / s * 0.35) * 0.75 * fade;
        }
    }
    return c * (0.8 + 0.5 * uDensity) * (1.0 + 0.5 * HIT);
}
)";

static const char *kLattice = R"(
vec3 scene(vec2 q) {
    vec2 p = q - uCam2.zw;
    vec3 c = vec3(0.0), d = look(p - vec2(0.0, 0.06));
    float run = TRAVEL * 2.0 + 0.05 * uWall;
    if (uVariant == 0) {        // hills of light, made of what is to come
        vec3 o = vec3(0.0, 1.0 + 0.8 * uCam.w, run);
        float s = 0.4, h = 0.0;
        for (int i = 0; i < 60; i++) {
            vec3 w = o + d * s;
            float far = w.z - run;
            vec4 b = uHasWave == 1 ? wave(far * 1.5) : vec4(uBands.yzw, uSong.y) * (0.6 + 0.4 * noise(vec2(far, 2.0)));
            h = (noise(vec2(0.45 * w.x + 9.0 * uSeed, 0.35 * w.z)) * (0.5 + 1.8 * b.x * (0.6 + 0.8 * SWELL)) + 0.4 * b.w) * smoothstep(0.6, 3.4, abs(w.x)) ;
            if (w.y < h || s > 26.0) break;
            s += max(0.06, 0.38 * (w.y - h));
        }
        if (s < 26.0) {         // step back to the surface, else the lines get teeth
            float near = s - 0.38, far1 = s;
            for (int i = 0; i < 7; i++) {
                float mid = 0.5 * (near + far1);
                vec3 w = o + d * mid;
                float far = w.z - run;
                vec4 b = uHasWave == 1 ? wave(far * 1.5) : vec4(uBands.yzw, uSong.y) * (0.6 + 0.4 * noise(vec2(far, 2.0)));
                h = (noise(vec2(0.45 * w.x + 9.0 * uSeed, 0.35 * w.z)) * (0.5 + 1.8 * b.x * (0.6 + 0.8 * SWELL)) + 0.4 * b.w) * smoothstep(0.6, 3.4, abs(w.x));
                if (w.y < h) far1 = mid; else near = mid;
            }
            s = far1;
        }
        vec3 w = o + d * s;
        if (s < 26.0) {
            float l = gridLine(vec2(w.x, w.z), 0.022);
            c = uP1 * 0.05 * (0.3 + h) + mix(uMain, uAcc, clamp(0.55 * h + KICK * 0.4, 0.0, 1.0)) * l * (0.7 + 0.5 * PULSE);
            c *= fog(s, 0.11);
        } else c = mix(uMain * 0.20, uFloor * 0.02, smoothstep(0.0, 0.30, d.y)) + vec3(0.5) * dust(q, 0.2 * uWall, 24.0, 0.10) * step(0.02, d.y);
        c += uMain * 0.25 * exp(-26.0 * abs(d.y));
    } else if (uVariant == 1) { // flight through a truss
        for (int i = 1; i <= 9; i++) {
            float z = float(i) - fract(TRAVEL), id = floor(TRAVEL) + float(i);
            if (z < 0.12) continue;
            vec2 w = rot(0.10 * sin(0.3 * id) + 0.02 * id * uFlow) * (p + vec2(0.05 * sin(uCam.x), uCam.w * 0.1)) * z * 1.25;
            vec2 a = abs(w);
            float frame = min(abs(max(a.x * 0.62, a.y) - 0.55), abs(max(a.x * 0.62, a.y) - 0.66));
            float x = max(a.x * 0.62, a.y) > 0.54 && max(a.x * 0.62, a.y) < 0.67 ? abs(fract((w.x + w.y) * 4.0) - 0.5) * 0.12 : 1.0;
            float d2 = min(frame, x), fw = 0.003 * z;
            float lit = 0.4 + 0.6 * hash(vec2(id, 1.0)) + 0.8 * KICK * step(0.6, hash(vec2(id, floor(uBeat))));
            c += mix(uMain, uAcc, hash(vec2(id, 4.0))) * smoothstep(0.012 + fw, 0.004, d2) * lit * exp(-0.30 * z) * smoothstep(0.12, 0.6, z);
        }
    } else {                    // a floor and a ceiling without end
        float side = d.y < 0.0 ? 1.0 : -1.0, s = (0.8 + 0.5 * uCam.w * side) / max(abs(d.y), 1e-3);
        vec2 w = vec2(d.x, d.z) * s + vec2(0.0, run);
        vec2 cell = floor(w + 0.5);
        float l = gridLine(w, 0.03), r = length(cell - vec2(0.0, floor(run) + 5.0));
        float pulse = exp(-2.0 * abs(r - 9.0 * fract(uBeat))) * (0.3 + KICK) + step(0.90, hash(cell + floor(uBeat * 0.5))) * 0.6;
        c = (mix(uP1, uMain, 0.6) * l * 0.9 + uAcc * pulse * 0.35 * (0.5 + uDensity)) * fog(s, 0.13) * (side < 0.0 ? 0.45 : 1.0);
        c += uMain * 0.35 * exp(-30.0 * abs(d.y));
    }
    return c * (0.8 + 0.5 * uDensity) * (1.0 + 0.6 * HIT);
}
)";

static const char *kKaleido = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float r = length(p), n = uVariant == 1 ? 3.0 : (uVariant == 0 ? 5.0 + floor(uSeed * 3.0) : 6.0);
    float a = atan(p.y, p.x) + 0.10 * uTime * uFlow + 0.5 * uCam.x, w = TAU / (2.0 * n);
    a = abs(mod(a, 2.0 * w) - w);
    vec2 k = r * vec2(cos(a), sin(a));
    float t = 0.30 * uTime, petal = 1.0 + 0.5 * uBands.z + 0.3 * SWELL;
    vec3 c = vec3(0.0);
    if (uVariant == 0) {        // mandala: rings of petals open outwards
        for (int i = 0; i < 9; i++) {
            float R = 0.06 + 0.075 * float(i) + 0.012 * sin(t + float(i)) + 0.02 * PUMP, m = mod(float(i), 2.0) * w;
            vec2 e = rot(-m) * k - vec2(R, 0.0);
            float d = length(e * vec2(1.0, max(0.55, 1.7 - 0.13 * float(i) - 0.4 * uBands.z))) - 0.052 * petal * (0.6 + 0.09 * float(i));
            vec3 tone = i % 3 == 0 ? uMain : (i % 3 == 1 ? uAcc : uP1);
            c += tone * (smoothstep(0.006, -0.02, d) * 0.28 + glowLine(d, 0.004) * 0.8) * (0.6 + 0.5 * sin(0.5 * TAU * uBar + float(i)) + 0.5 * KICK);
            c += uAcc * glowLine(length(e), 0.006) * (0.4 + SHIMMER) + uP1 * 0.25 * glowLine(r - R - 0.035, 0.002);
        }
    } else if (uVariant == 1) { // prism: light in long facets
        vec2 g = k * 3.2 + vec2(0.5 * t, 0.0);
        float f = 0.0, amp = 1.0;
        for (int i = 0; i < 4; i++) {
            g = abs(rot(0.9 + 0.12 * sin(t * 0.6)) * g) - 0.42 * petal;
            f += amp * exp(-9.0 * abs(g.x)) + 0.5 * amp * exp(-14.0 * abs(g.y));
            amp *= 0.75;
        }
        c = ramp(0.30 * f) * 0.75 * f + uP3 * 0.3 * exp(-5.0 * abs(g.y));
    } else {                    // rose window: panes in lead
        float ring = floor(r * 7.5 - 0.15 * t), across = floor((a / w) * (2.0 + mod(ring, 2.0)));
        vec2 f = vec2(fract(r * 7.5 - 0.15 * t), fract((a / w) * (2.0 + mod(ring, 2.0))));
        float lead = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y) * r * 6.0);
        float h = hash(vec2(ring, across) + 5.0 * uSeed), lit = 0.25 + 0.75 * pow(0.5 + 0.5 * sin(0.5 * PI * uBeat + 9.0 * h), 2.0);
        c = slot(3.0 * h) * smoothstep(0.02, 0.10, lead) * lit * (0.35 + 0.5 * uDensity) + uAcc * glowLine(lead - 0.05, 0.01) * 0.25;
    }
    // one light per note of the melody
    c += uAcc * uHook.y * exp(-90.0 * sq(r - 0.10 - 0.35 * uHook.x)) * pow(max(0.0, cos(a * n)), 8.0) * 1.5;
    c *= smoothstep(1.05, 0.35, r);
    return c * (0.75 + 0.5 * uDensity) * (1.0 + 0.4 * PULSE + 0.7 * HIT);
}
)";

static const char *kMonolith = R"(
float body(vec3 w) {
    float open = 0.35 * HIT, wave = 0.02 * sin(18.0 * w.y - 9.0 * uTime) * KICK + 0.05 * RUMBLE * sin(4.0 * w.y);
    w.xz = rot(uCam.x + 0.12 * uTime * (1.0 - uTension) * uFlow) * w.xz;
    if (uVariant == 0) {
        vec3 a = abs(w - vec3(sign(w.x) * open * 0.5, 0.0, 0.0)) - vec3(0.52 - 0.25 * step(0.001, open), 1.15, 0.13);
        return length(max(a, 0.0)) + min(max(a.x, max(a.y, a.z)), 0.0) - 0.01 + wave;
    }
    if (uVariant == 1) return length(w) - 0.82 * (1.0 + 0.05 * PUMP) + wave + 0.03 * sin(7.0 * w.x + uTime) * SWELL;
    return length(vec2(length(w.xy) - 0.9 * (1.0 + 0.10 * open), w.z)) - 0.09 - 0.05 * PUMP + wave;
}
vec3 scene(vec2 q) {
    vec3 d = look(q - uCam2.zw), o = vec3(0.0, 0.10 + 0.8 * uCam.w, -3.4);
    float s = 1.4;
    bool met = false;
    for (int i = 0; i < 64; i++) {
        float e = body(o + d * s);
        if (e < 0.002) { met = true; break; }
        s += e * 0.8;
        if (s > 9.0) break;
    }
    float narrow = 1.0 - 0.6 * uTension;
    vec3 rim = normalize(vec3(-0.8, 0.5, 0.75)), back = normalize(vec3(0.9, 0.15, 0.8));
    // light behind the object
    float halo = length(q - uCam2.zw);
    vec3 c = uMain * 0.32 * exp(-5.5 * halo / narrow) * (0.7 + 0.4 * SWELL + 0.6 * PULSE) + uP1 * 0.05 * fbm(3.0 * q + 0.05 * uTime);
    float floorAt = -1.2;
    if (met) {
        vec3 w = o + d * s;
        vec2 e = vec2(0.002, 0.0);
        vec3 n = normalize(vec3(body(w + e.xyy) - body(w - e.xyy), body(w + e.yxy) - body(w - e.yxy), body(w + e.yyx) - body(w - e.yyx)));
        float edge = pow(1.0 - max(0.0, dot(n, -d)), 3.0);
        c = uFloor * 0.015 + uMain * (0.9 * max(0.0, dot(n, rim)) * narrow + 1.1 * edge) + uAcc * 0.7 * pow(max(0.0, dot(n, back)), 2.0);
        c += uAcc * 0.25 * pow(max(0.0, dot(reflect(d, n), rim)), 18.0);
        c += uAcc * exp(-40.0 * sq(w.y - 2.4 * fract(0.25 * uBeat) + 1.2)) * (0.15 + 0.5 * KICK) * 0.6;
    } else if (d.y < 0.0) {
        float g = (floorAt - o.y) / d.y;
        if (g > 0.0 && g < 14.0) {
            vec3 w = o + d * g;
            float gloss = exp(-0.5 * dot(w.xz, w.xz));
            c += uMain * gloss * (0.16 + 0.3 * KICK) * (0.6 + 0.8 * noise(6.0 * w.xz)) + uAcc * 0.10 * glowLine(length(w.xz) - 5.0 * fract(uBeat * 0.5), 0.12) * fog(g, 0.2);
        }
    }
    if (uVariant == 2) c += uAcc * (0.35 * PULSE + HIT) * exp(-6.0 * halo);
    return c * (0.8 + 0.4 * uDensity) * (1.0 + 0.5 * HIT);
}
)";

static const char *kCubeField = R"(
float tall(vec2 cell) {
    float h = hash(cell + 7.0 * uSeed), from = length(cell - vec2((uHook.w - 0.5) * 10.0, floor(TRAVEL * 1.5) + 7.0));
    float bandOf = fract(h * 4.0), level = bandOf < 0.25 ? uBands.x : (bandOf < 0.5 ? uBands.y : (bandOf < 0.75 ? uBands.z : uBands.w));
    if (uVariant == 2) level = 0.75 * past(0.10 * abs(cell.x) / 1.2 + 0.02).x + 0.5 * level;
    float ahead = uHasWave == 1 ? wave(1.5 * (cell.y - TRAVEL * 1.5)).w : 0.5;
    float ring = exp(-1.2 * abs(from - 11.0 * fract(uBeat))) * (0.4 * KICK + 0.35 * PULSE);
    return 0.10 + 0.9 * h * (0.35 + 0.5 * ahead) + 0.85 * level * (0.4 + 0.6 * h) + 1.3 * ring + 0.5 * HIT * h;
}
vec3 scene(vec2 q) {
    float run = TRAVEL * 1.5;
    vec3 d = look(q - uCam2.zw - vec2(0.0, uVariant == 1 ? 0.0 : 0.16)), o = vec3(0.5, 2.5 + 1.8 * uCam.w, run);
    if (uVariant == 1) o.y = 0.0;
    vec3 c = mix(uMain * 0.07, uFloor * 0.01, smoothstep(-0.02, 0.22, d.y)) * (uVariant == 1 ? 0.5 : 1.0) + uMain * 0.10 * exp(-30.0 * abs(d.y));
    vec2 cell = floor(o.xz), way = sign(d.xz), delta = abs(1.0 / (d.xz + 1e-5)), side = (way * (cell - o.xz) + way * 0.5 + 0.5) * delta;
    float s = 0.0;
    for (int i = 0; i < 44; i++) {
        float h = tall(cell), next = min(side.x, side.y);
        float lo = 0.0, hi = h;
        if (uVariant == 1) { float mid = 3.0 * sin(3.0 * hash(cell) * TAU + 0.5 * uTime); if (hash(cell + 2.0) > 0.35) { lo = 9.0; hi = 9.0; } else { lo = mid - 0.35 * h; hi = mid + 0.35 * h; } }
        // walls at a distance of the border of the cell
        vec2 mid2 = cell + 0.5, half2 = vec2(0.40);
        vec2 t1 = (mid2 - half2 - o.xz) / d.xz, t2 = (mid2 + half2 - o.xz) / d.xz, tn = min(t1, t2), tf = max(t1, t2);
        float y1 = (lo - o.y) / d.y, y2 = (hi - o.y) / d.y;
        float near = max(max(tn.x, tn.y), min(y1, y2)), farr = min(min(tf.x, tf.y), max(y1, y2));
        if (near < farr && near > 0.02) {
            vec3 w = o + d * near;
            bool top = near == min(y1, y2);
            vec2 f = top ? (w.xz - mid2) / half2 : vec2(near == tn.x ? (w.z - mid2.y) / 0.40 : (w.x - mid2.x) / 0.40, (w.y - lo) / max(hi - lo, 0.01) * 2.0 - 1.0);
            float edge = smoothstep(0.86, 0.97, max(abs(f.x), abs(f.y))), tone = hash(cell + 4.0);
            vec3 body = top ? mix(uMain, uAcc, clamp(0.5 * h, 0.0, 1.0)) * (0.20 + 0.30 * h) : mix(uP1, uMain, tone) * (0.05 + 0.10 * clamp(f.y * 0.5 + 0.5, 0.0, 1.0)) * (near == tn.x ? 1.0 : 0.6);
            c = mix(c, body + mix(uMain, uAcc, tone) * edge * (0.45 + 0.5 * KICK * step(0.5, tone)), fog(near, 0.085));
            break;
        }
        if (side.x < side.y) { s = side.x; side.x += delta.x; cell.x += way.x; } else { s = side.y; side.y += delta.y; cell.y += way.y; }
        if (s > 34.0) break;
    }
    return c * (0.8 + 0.5 * uDensity) * (1.0 + 0.4 * PULSE + 0.4 * HIT);
}
)";

static const char *kCrystal = R"(
float gem(vec3 w) {
    float d = 1e3;
    for (int i = 0; i < 6; i++) {
        float h = hash(vec2(i, 3.0 + 9.0 * uSeed)), a = TAU * float(i) / 6.0 + 0.5 * h, grow = (0.55 + 0.6 * h) * (0.75 + 0.35 * uBands.w + 0.15 * uDensity + 0.2 * HIT);
        vec3 e = w - vec3(0.38 * cos(a), -0.55, 0.38 * sin(a)) * (i == 0 ? 0.0 : 1.0);
        e.xy = rot(-0.45 * cos(a) * (i == 0 ? 0.0 : 1.0)) * e.xy;
        e.zy = rot(-0.45 * sin(a) * (i == 0 ? 0.0 : 1.0)) * e.zy;
        if (i == 0) grow *= 1.5;
        vec3 b = abs(e);
        float hex = max(b.x * 0.866 + b.z * 0.5, b.z) - 0.17 * (i == 0 ? 1.25 : 0.9);
        d = min(d, max(max(hex, dot(vec2(max(b.x * 0.866 + b.z * 0.5, b.z), e.y - grow), vec2(0.80, 0.60))), -e.y - 0.6));
    }
    return d;
}
vec3 scene(vec2 q) {
    vec3 d = look((q - uCam2.zw) * (uVariant == 2 ? 1.0 : 1.05)), o = vec3(0.0, 0.05 + 0.6 * uCam.w, -2.9);
    float a = uCam.x + 0.16 * uTime * uFlow, s = 1.2;
    o.xz = rot(a) * o.xz; d.xz = rot(a) * d.xz;
    vec3 c = mix(uP1 * 0.16, uFloor * 0.015, smoothstep(0.0, 0.7, length(q))) + uMain * 0.10 * exp(-4.0 * length(q));
    bool met = false;
    for (int i = 0; i < 60; i++) {
        float e = gem(o + d * s);
        if (e < 0.0015) { met = true; break; }
        s += e * 0.85;
        if (s > 6.0) break;
    }
    if (met) {
        vec3 w = o + d * s;
        vec2 e = vec2(0.0015, 0.0);
        vec3 n = normalize(vec3(gem(w + e.xyy) - gem(w - e.xyy), gem(w + e.yxy) - gem(w - e.yxy), gem(w + e.yyx) - gem(w - e.yyx)));
        float rim = pow(1.0 - max(0.0, dot(n, -d)), 2.5);
        vec3 bent = refract(d, n, 0.68), back = reflect(d, n);
        // the light inside runs in facets
        float inside = 0.5 + 0.5 * sin(9.0 * dot(bent, vec3(0.8, 0.4, 0.3)) + 5.0 * w.y + 0.5 * uTime), smoky = (uVariant == 2 ? 0.35 : 1.0) * (uMood.w < -0.5 ? 0.45 : 1.0);     // minor is smoky
        vec3 tone = uVariant == 1 ? slot(2.0 * inside + 0.3 * n.y) : mix(uP1, uMain, inside);
        c = tone * (0.20 + 0.75 * inside * inside) * smoky + mix(uAcc, vec3(1.0), 0.4) * (0.75 * rim + 1.3 * pow(max(0.0, dot(back, normalize(vec3(0.4, 0.9, -0.3)))), 22.0));
        c += vec3(1.0) * 0.9 * SHIMMER * step(0.93, hash(floor(w.xy * 14.0) + floor(uBeat * 2.0)));
    }
    c += mix(uAcc, vec3(1.0), 0.4) * dust(q, uTime, 16.0, 0.10 + 0.2 * uDensity) * 0.6;
    return c * (0.85 + 0.3 * uDensity) * (1.0 + 0.4 * PULSE + 0.6 * HIT + 0.4 * VOCAL);
}
)";

static const char *kVoronoi = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q) * (uVariant == 2 ? 5.5 : 4.2) + 20.0 * uSeed;
    float t = 0.35 * uTime + 0.05 * uWall;
    vec2 cell = floor(p), f = fract(p), nearAt = vec2(0.0), id = vec2(0.0);
    float d1 = 9.0, edge = 9.0;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec2 o = vec2(x, y), h = hash2(cell + o), at = o + 0.5 + 0.40 * sin(t + TAU * h) * (0.8 + 0.4 * SWELL) - f;
        float d = dot(at, at);
        if (d < d1) { d1 = d; nearAt = at; id = cell + o; }
    }
    for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {
        vec2 o = floor(id - cell) + vec2(x, y), h = hash2(cell + o), at = o + 0.5 + 0.40 * sin(t + TAU * h) * (0.8 + 0.4 * SWELL) - f;
        if (dot(nearAt - at, nearAt - at) > 1e-4) edge = min(edge, dot(0.5 * (nearAt + at), normalize(at - nearAt)));
    }
    float h = hash(id + 4.0), inside = smoothstep(0.0, 0.35, edge), lit = 0.5 + 0.5 * sin(TAU * (0.125 * uBeat + h));
    vec3 c;
    if (uVariant == 0)          // cells that breathe
        c = mix(uP1, uMain, h) * (0.10 + 0.55 * inside * (0.4 + 0.6 * lit) * (0.6 + 0.8 * uBands.y)) + uAcc * 0.8 * exp(-9.0 * sqrt(d1)) * (0.4 + PULSE);
    else if (uVariant == 1) {   // ground cracks open, light below
        float crack = exp(-(24.0 - 13.0 * (SNARE + 0.6 * KICK + HIT)) * edge);
        float stone = fbm(p * 2.0);
        c = uP1 * 0.12 * stone * inside + mix(uMain, uAcc, crack) * crack * 1.3 * (0.5 + 0.5 * uDensity);
    } else                      // stained glass
        c = slot(3.0 * h) * smoothstep(0.02, 0.07, edge) * (0.18 + 0.7 * lit) * (0.6 + 0.6 * fbm(p * 3.0));
    return c * (0.8 + 0.5 * uDensity) * (1.0 + 0.3 * PULSE + 0.6 * HIT + 0.3 * VOCAL);
}
)";

static const char *kCircuit = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q) * 9.0 + vec2(0.25 * TRAVEL * uFlow, 0.0) + 30.0 * uSeed;
    vec3 c = uVariant == 0 ? mix(uP1, uFloor, 0.5) * 0.035 : vec3(0.0);
    for (int k = 0; k < 2; k++) {
        vec2 g = p * (0.75 + 0.75 * float(k)) + 17.0 * float(k), cell = floor(g), f = fract(g) - 0.5;
        float h = hash(cell), kind = floor(4.0 * h);
        // every cell carries a piece of a trace: straight, bent at 45 degrees, or a pad
        float d = kind < 1.0 ? abs(f.y) : (kind < 2.0 ? abs(f.x) : (kind < 3.0 ? abs(f.x + f.y) * 0.7071 : abs(f.x - f.y) * 0.7071));
        float along = kind < 1.0 ? g.x : (kind < 2.0 ? g.y : (g.x - g.y) * 0.5);
        float w = 0.05, fw = fwidth(g.x) * 0.8, line = smoothstep(w + fw, w, d) * step(0.30, hash(cell + 21.0));
        float ring = smoothstep(0.03 + fw, 0.02, abs(length(f) - 0.16)) * step(0.80, hash(cell + 5.0));
        // signals travel: bass on one set of traces, drums on another
        float set = hash(vec2(floor(kind < 1.0 ? g.y : g.x), k)), drive = set < 0.5 ? uStems.y : uStems.x;
        float at = fract(0.13 * along * (set < 0.5 ? 1.0 : -1.0) - uBeat * (set < 0.5 ? 0.25 : 0.5) + set * 7.0);
        float packet = pow(at, 14.0) * (0.35 + 1.6 * drive + 0.6 * KICK);
        vec3 tone = uVariant == 2 ? slot(3.0 * set) : mix(uMain, uAcc, set);
        c += tone * line * (0.10 + 1.6 * packet) * (1.0 - 0.45 * float(k)) + uAcc * ring * (0.25 + 0.9 * SHIMMER * step(0.5, hash(cell + floor(uBeat * 2.0))));
        if (uVariant == 2) c += uMain * 0.10 * step(0.72, hash(cell + 8.0)) * step(max(abs(f.x), abs(f.y)), 0.42) * (0.4 + uBands.z);
    }
    // the notes of the melody run along the board, higher ones higher up
    for (int i = 0; i < uNotes; i++) {
        vec4 n = note(i);
        if (abs(n.x) > 2.5) continue;
        float row = floor(0.72 * (n.z - 0.5) * 14.0 + 0.5) / 14.0, x = -0.36 * n.x * uFlow;
        float line = smoothstep(0.004, 0.002, abs(q.y - row)) * step(0.0, (x - q.x) * uFlow) * exp(-7.0 * abs(x - q.x));
        c += mix(uMain, mix(uAcc, vec3(1.0), 0.4), n.z) * n.w * (1.3 * glowLine(length(q - vec2(x, row)), 0.010) + 0.7 * line);
    }
    return c * (0.75 + 0.6 * uDensity) * (1.0 + 0.3 * PULSE + 0.6 * HIT);
}
)";

static const char *kOrbitals = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / (uCam2.y * (1.0 + 0.05 * PUMP));
    float t = 0.4 * uTime + 0.05 * uWall, tilt = 0.42 + 0.3 * sin(0.13 * t) + 0.5 * uCam.w;
    vec3 c = uP1 * 0.05 * exp(-2.5 * length(p));
    if (uVariant == 2) {        // pendulums drift out of step and back
        for (int i = 0; i < 15; i++) {
            float k = float(i), a = 0.95 * sin(TAU * uBeat / 64.0 * (20.0 + k)), len = 0.36 + 0.033 * k;
            vec2 at = vec2(sin(0.62 * a) * len * 1.5, 0.42 - cos(0.62 * a) * len);
            float d = length(p - at);
            c += mix(uMain, uAcc, k / 14.0) * (smoothstep(0.018, 0.012, d) + 0.35 * glowLine(d, 0.014)) * (0.7 + 0.6 * PULSE);
            c += uP1 * 0.14 * smoothstep(0.0022, 0.0008, segment(p, vec2(0.0, 0.46), at));
        }
        return c * (0.9 + 0.4 * uDensity) * (1.0 + 0.6 * HIT);
    }
    float core = length(p);
    c += mix(uAcc, vec3(1.0), 0.3) * (smoothstep(0.052 + 0.02 * PUMP, 0.04, core) * 0.9 + 0.35 * exp(-13.0 * core) * (1.0 + 1.4 * KICK + PULSE));
    for (int i = 0; i < 4; i++) {
        float k = float(i), level = i == 0 ? uStems.x : (i == 1 ? uStems.y : (i == 2 ? uStems.z : uStems.w));
        float R = 0.14 + 0.085 * k + (i == 3 ? 0.08 * (uHook.x - 0.5) * uHook.y : 0.0), turn = uVariant == 0 ? k * 1.05 + 0.4 * uCam.x : 0.15 * k;
        vec2 o = rot(turn) * p;
        o.y /= uVariant == 0 ? 0.38 : tilt;
        float r = length(o), ring = abs(r - R) * (uVariant == 0 ? 0.55 : 0.6);
        c += mix(uP1, uMain, 0.6) * glowLine(ring, 0.0018) * (0.30 + 0.5 * level);
        float a = t * uFlow * (2.2 / (1.0 + 0.7 * k)) + 2.1 * k + 6.0 * uSeed;
        vec2 at = R * vec2(cos(a), sin(a) * (uVariant == 0 ? 0.38 : tilt));
        at = rot(-turn) * at;
        float size = (0.016 + 0.006 * k) * (1.0 + 1.0 * level), d = length(p - at);
        vec3 tone = i == 0 ? uAcc : (i == 1 ? uMain : (i == 2 ? mix(uAcc, vec3(1.0), 0.5) : mix(uP1, uP3, 0.4)));
        vec2 n = (p - at) / size;
        float light = clamp(0.35 - 0.8 * dot(n, normalize(at + 1e-3)), 0.08, 1.2);
        c += tone * (smoothstep(size, size * 0.85, d) * light + 0.30 * glowLine(d, size * 1.2) * (0.4 + level));
        // the way it came
        float back = mod(uFlow * (a - atan(o.y, o.x)), TAU) / TAU;
        c += tone * glowLine(ring, 0.004) * pow(1.0 - back, 7.0) * 0.6;
    }
    c += vec3(0.5) * dust(p, 0.3 * uWall, 24.0, 0.10);
    return c * (0.9 + 0.4 * uDensity) * (1.0 + 0.5 * HIT);
}
)";

static const char *kSpiral = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float r = length(p) + 1e-3, a = atan(p.y, p.x), t = 0.25 * uTime * uFlow, tight = 3.0 + 5.0 * uBuild + 2.0 * uComplex;
    vec3 c;
    if (uVariant == 0) {        // arms of a galaxy
        float s = 0.5 + 0.5 * cos(3.0 * (a - t) + tight * log(r));
        float dusty = fbm(vec2(6.0 * log(r) - t, 3.0 * a / PI) * 2.0 + 5.0 * uSeed);
        c = mix(uP1, uMain, s) * pow(s, 3.0) * (0.3 + dusty) * exp(-1.4 * r) + uAcc * 0.8 * exp(-9.0 * r) * (0.6 + KICK);
    } else if (uVariant == 1) { // a whirl
        float s = fbm(vec2(3.0 * cos(a + tight * 0.5 * log(r) - t) + 5.0, 3.0 * sin(a + tight * 0.5 * log(r) - t)) + vec2(0.0, 2.0 * log(r) + 0.6 * t));
        c = ramp(1.5 * s - 0.35) * smoothstep(0.02, 0.3, r) * (0.4 + s) + uAcc * 0.4 * glowLine(r - 0.05, 0.02);
    } else {                    // weak contrast, uneven bands: the guard for regular patterns (VC 20.2)
        float s = 0.5 + 0.5 * cos(2.0 * (a - 0.5 * t) + 5.0 * log(r) + 1.4 * fbm(3.0 * p));
        c = mix(uP1 * 0.3, uMain * 0.55, smoothstep(0.25, 0.75, s)) * exp(-0.9 * r);
    }
    return c * (0.7 + 0.6 * uDensity) * (1.0 + 0.3 * PULSE + 0.6 * HIT);
}
)";

/*****************************************************************************
 * 4.3 Motion and speed
 *****************************************************************************/

static const char *kTunnel = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    p -= vec2(0.09 * sin(0.33 * TRAVEL + uCam.x), 0.06 * cos(0.27 * TRAVEL));
    float a = atan(p.y, p.x), r = length(p) + 1e-3;
    if (uVariant == 1) { vec2 e = abs(rot(0.12 * sin(0.2 * TRAVEL)) * p); r = max(e.x * 0.72, e.y) + 1e-3; }
    if (uVariant == 2) r *= 1.0 + 0.32 * (fbm(vec2(1.6 * cos(a), 1.6 * sin(a)) + 0.25 / r + 0.6 * TRAVEL) - 0.5) * (1.0 + SWELL);
    float z = 0.30 / r, at = z + TRAVEL, id = floor(at), f = fract(at), fw = clamp(fwidth(z) * 1.5, 0.004, 0.5);
    float deep = exp(-0.20 * z) * smoothstep(0.0, 0.06, r), h = hash(vec2(id, 9.0 * uSeed));
    vec3 c = vec3(0.0);
    if (uVariant == 3) {        // tubes of light along the way
        float n = 18.0, col = floor((a / TAU + 0.5) * n), ha = hash(vec2(col, 3.0 + 9.0 * uSeed)), fa = fract((a / TAU + 0.5) * n);
        float run = fract(0.23 * z + 0.40 * TRAVEL + 7.0 * ha), len = pow(run, 5.0);
        c = mix(uMain, uAcc, step(0.6, ha)) * smoothstep(0.5, 0.15, abs(fa - 0.5)) * len * (0.7 + 0.9 * KICK) * deep * 1.8;
        c += uMain * smoothstep(0.10 + fw, 0.05, abs(f - 0.5)) * step(0.55, h) * deep * (0.5 + 0.8 * PULSE);
    } else {
        // rings of different widths, so that they never make an even pattern
        float w = 0.05 + 0.12 * h + 0.05 * KICK, ring = smoothstep(w + fw, w - 0.02, abs(f - 0.5));
        float lit = 0.25 + 0.75 * step(0.45, h) + 1.1 * KICK * step(0.5, hash(vec2(id, floor(uBeat))));
        c = mix(uMain, uAcc, step(0.78, hash(vec2(id, 5.0)))) * ring * lit * deep;
        float wall = fbm(vec2(3.0 * cos(a) + 2.0 * at, 3.0 * sin(a)) * (uVariant == 2 ? 1.5 : 1.0));
        c += uP1 * 0.40 * pow(wall, 2.0) * deep * (uVariant == 2 ? 2.6 : 1.0);
        if (uVariant == 1) {
            vec2 e = abs(rot(0.12 * sin(0.2 * TRAVEL)) * p);
            c += uAcc * 0.7 * smoothstep(0.03, 0.0, abs(e.x * 0.72 - e.y) / r) * deep;
        } else if (uVariant == 0) {
            float spoke = abs(fract(a / TAU * 8.0 + 0.10 * id * uFlow) - 0.5);
            c += uMain * 0.5 * smoothstep(0.05, 0.0, spoke) * deep * (0.4 + uComplex);
        }
    }
    c += uAcc * SHIMMER * 0.8 * step(0.965, hash(vec2(floor(a * 14.0), id * 3.0 + floor(f * 3.0)))) * deep;
    c += mix(uMain, vec3(1.0), 0.3) * (0.30 + 0.6 * uBuild + 0.8 * PULSE) * exp(-22.0 * r);
    return c * (0.75 + 0.6 * uDensity) * (1.0 + 0.9 * HIT);
}
)";

static const char *kWarp = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float r = length(p) + 1e-3, a = atan(p.y, p.x), jump = clamp(uBuild + 0.6 * HIT + 0.25 * ENERGY, 0.0, 1.4);
    vec3 c = vec3(0.0);
    for (int k = 0; k < 5; k++) {
        float n = 34.0 + 26.0 * float(k), g = (a / TAU + 0.5) * n + 0.37 * float(k), col = floor(g), h = hash(vec2(col, float(k) + 9.0 * uSeed));
        if (h > 0.45 + 0.45 * uDensity) continue;
        float z = fract(h * 7.3 - (0.22 + 0.25 * h) * TRAVEL - 0.05 * uWall), R = 0.06 / (z + 0.02) ;
        float len = (0.05 + 0.55 * jump) * R, body = smoothstep(R - len, R, r) * smoothstep(R + 0.01 + 0.02 * R, R, r);
        float wide = smoothstep(0.5, 0.0, abs(fract(g) - 0.5) * (1.0 + 3.5 * r * n * 0.02));
        vec3 tone = uVariant == 2 ? slot(3.0 * h) : mix(uMain, mix(uAcc, vec3(1.0), 0.6), h);
        c += tone * body * pow(wide, 3.0) * smoothstep(1.0, 0.6, z) * (0.8 + 0.6 * SHIMMER) * (1.3 - 0.12 * float(k));
    }
    if (uVariant == 1) {        // the jump: a corona around the exit
        float n = fbm(vec2(6.0 * cos(a), 6.0 * sin(a)) + vec2(0.0, 1.5 * TRAVEL));
        c += mix(uMain, uAcc, n) * exp(-7.0 * r) * (0.35 + 1.4 * jump) * (0.5 + n);
        c += uP1 * 0.5 * pow(noise(vec2(30.0 * a, 2.5 * log(r) - 1.2 * TRAVEL)), 5.0) * jump * 2.0;
    }
    if (uVariant == 2) {        // a storm of particles
        for (int k = 0; k < 3; k++) {
            float z = fract(0.33 * float(k) - 0.35 * TRAVEL);
            vec2 g = rot(float(k)) * p * (2.0 + 9.0 * z) ;
            c += slot(0.4 * float(k)) * dust(g + 7.0 * float(k), 1.0, 3.0, 0.5) * sin(PI * z) * 1.1;
        }
    }
    c += mix(uMain, vec3(1.0), 0.5) * exp(-26.0 * r) * (0.25 + 0.7 * jump + 0.6 * PULSE) + uP1 * 0.10 * exp(-3.0 * r);
    return c * (0.8 + 0.5 * uDensity) * (1.0 + 0.8 * HIT);
}
)";

static const char *kCityFly = R"(
float house(vec2 cell) {
    float h = hash(cell + 5.0 * uSeed), street = min(abs(cell.x + 0.5), 9.0);
    float ahead = uHasWave == 1 ? wave(1.2 * (cell.y - 2.0 * TRAVEL)).w : 0.6;
    if (street < 1.0) return 0.0;
    return (0.35 + 2.3 * h * h * (0.45 + 0.9 * ahead)) * (0.6 + 0.12 * street);
}
vec3 scene(vec2 q) {
    float run = 2.0 * TRAVEL;
    vec3 d = look(q - uCam2.zw - vec2(0.0, 0.05)), o = vec3(0.0, 1.15 + 1.4 * uCam.w, run);
    vec3 c = mix(uMain * (uVariant == 2 && d.y < 0.0 ? 0.04 : 0.20), uFloor * 0.012, smoothstep(-0.02, 0.30, d.y)) + uMain * 0.12 * exp(-24.0 * abs(d.y)) + vec3(0.5) * dust(q, 0.1 * uWall, 26.0, 0.12) * step(0.05, d.y);
    vec2 cell = floor(o.xz), way = sign(d.xz), delta = abs(1.0 / (d.xz + 1e-5)), side = (way * (cell - o.xz) + way * 0.5 + 0.5) * delta;
    float s = 0.0;
    bool met = false;
    for (int i = 0; i < 60; i++) {
        float h = house(cell);
        if (h > 0.0) {
            vec2 mid = cell + 0.5, half2 = vec2(0.36 + 0.10 * hash(cell + 9.0));
            vec2 t1 = (mid - half2 - o.xz) / d.xz, t2 = (mid + half2 - o.xz) / d.xz, tn = min(t1, t2), tf = max(t1, t2);
            float low = uVariant == 2 ? h * 0.55 + 0.4 * sin(TAU * hash(cell) + 0.3 * uTime) : 0.0;
            float y1 = (low - o.y) / d.y, y2 = (h + (uVariant == 2 ? low : 0.0) - o.y) / d.y;
            float near = max(max(tn.x, tn.y), min(y1, y2)), farr = min(min(tf.x, tf.y), max(y1, y2));
            if (near < farr && near > 0.02) {
                vec3 w = o + d * near;
                bool top = near == min(y1, y2);
                vec2 f = top ? w.xz * 4.0 : vec2((near == tn.x ? w.z : w.x) * 7.0, w.y * 9.0), win = floor(f), g = fract(f) - 0.5;
                float on = step(hash(win + cell * 13.0 + (KICK > 0.5 ? floor(uBeat) : 0.0)), 0.25 + 0.35 * uDensity), fade = fog(near, 0.075);
                float pane = smoothstep(0.38, 0.28, max(abs(g.x), abs(g.y))) * clamp(1.6 - 0.10 * near, 0.0, 1.0);
                vec3 tone = mix(uMain, uAcc, step(0.6, hash(win + 3.0)));
                vec3 body;
                if (uVariant == 1) body = mix(uMain, uAcc, hash(cell)) * gridLine(f * 0.5, 0.03) * 0.9;
                else body = top ? uP1 * 0.05 : uP1 * 0.05 + tone * pane * on * (0.55 + 0.9 * KICK * step(0.6, hash(win)));
                float roof = top ? 0.0 : glowLine(w.y - (h + (uVariant == 2 ? low : 0.0)), 0.012);
                c = mix(uMain * 0.10, body + uAcc * roof * 0.8, fade);
                met = true;
                break;
            }
        }
        if (side.x < side.y) { s = side.x; side.x += delta.x; cell.x += way.x; } else { s = side.y; side.y += delta.y; cell.y += way.y; }
        if (s > 42.0) break;
    }
    if (met == false && d.y < 0.0 && uVariant != 2) {    // the street with its lamps
        float g = -o.y / d.y;
        vec2 w = (o + d * g).xz;
        float lane = smoothstep(0.03, 0.0, abs(w.x)) * step(0.5, fract(w.y)), lamp = exp(-9.0 * sq(abs(w.x) - 0.85)) * exp(-14.0 * sq(fract(w.y * 0.5) - 0.5));
        c = mix(uMain * 0.10, uP1 * 0.03 + uAcc * (0.8 * lane + 0.9 * lamp * (0.6 + KICK)), fog(g, 0.075));
    }
    return c * (0.85 + 0.4 * uDensity) * (1.0 + 0.3 * PULSE + 0.6 * HIT);
}
)";

static const char *kCanyon = R"(
float ground(vec2 w) {
    float mid = 1.1 * sin(0.21 * w.y) + 0.5 * sin(0.47 * w.y), wall = smoothstep(0.5, 2.6, abs(w.x - mid));
    return wall * (1.4 + 1.9 * noise(0.5 * w + 7.0 * uSeed)) + 0.35 * fbm(1.4 * w) - 0.2;
}
vec3 scene(vec2 q) {
    float run = 2.4 * TRAVEL, mid = 1.1 * sin(0.21 * (run + 1.0)) + 0.5 * sin(0.47 * (run + 1.0));
    vec3 d = look(q - uCam2.zw), o = vec3(mid, 1.05 + 0.9 * uCam.w + 0.25 * uMood.x, run);
    float s = 0.2;
    bool met = false;
    for (int i = 0; i < 80; i++) {
        vec3 w = o + d * s;
        float e = w.y - ground(w.xz);
        if (e < 0.004 * s) { met = true; break; }
        s += max(0.03, 0.42 * e);
        if (s > 24.0) break;
    }
    vec3 sky = mix(mix(uMain, uAcc, 0.3) * 0.26, uP1 * 0.05, smoothstep(0.0, 0.5, d.y)), c = sky;
    c += uAcc * 0.5 * exp(-60.0 * dot(d.xy - vec2(0.0, 0.12), d.xy - vec2(0.0, 0.12))) * (0.7 + 0.5 * PULSE);
    if (met) {
        float near = max(0.0, s - 0.4), far = s;
        for (int i = 0; i < 6; i++) { float m = 0.5 * (near + far); vec3 w = o + d * m; if (w.y < ground(w.xz)) far = m; else near = m; }
        s = far;
        vec3 w = o + d * s;
        vec2 e = vec2(0.03, 0.0);
        vec3 n = normalize(vec3(ground(w.xz - e.xy) - ground(w.xz + e.xy), 0.06, ground(w.xz - e.yx) - ground(w.xz + e.yx)));
        float light = pow(max(0.0, dot(n, normalize(vec3(0.35, 0.35, 0.85)))), 1.4), layer = 0.65 + 0.35 * sin(9.0 * w.y + 1.2 * fbm(0.8 * w.xz));
        vec3 body = uVariant == 2 ? mix(uMain, uAcc, clamp(0.4 * w.y, 0.0, 1.0)) * gridLine(w.xz * 2.0, 0.03) * 0.9 + uP1 * 0.03
                  : (uVariant == 1 ? mix(uP1, mix(uMain, vec3(1.0), 0.4), light) * (0.12 + 0.75 * light) : mix(uP1 * 0.5, uMain, layer * light) * (0.10 + 0.8 * light));
        c = mix(sky, body, fog(s, 0.10));
    }
    return c * (0.85 + 0.3 * uDensity) * (1.0 + 0.3 * PULSE + 0.6 * HIT);
}
)";
/*****************************************************************************
 * 4.4 Energy and celebration
 *****************************************************************************/

static const char *kParticles = R"(
vec3 grain(vec2 g, float k, float share, float size, float t) {
    vec2 cell = floor(g), f = fract(g) - 0.5;
    float h = hash(cell + 13.0 * k);
    if (h > share) return vec3(0.0);
    vec2 at = 0.55 * (hash2(cell + 2.0 + k) - 0.5);
    float d = length(f - at), glow = 0.0035 / (d * d + 0.0035) * smoothstep(0.5, 0.2, d);
    float part = fract(h * 91.0), level = part < 0.25 ? uStems.x : (part < 0.5 ? uStems.y : (part < 0.75 ? uStems.z : uStems.w));
    return slot(part) * glow * size * (0.45 + 0.9 * level + SHIMMER * step(0.7, fract(h * 37.0 + 0.25 * floor(uBeat))));
}
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / (uCam2.y * (1.0 + 0.10 * PUMP));
    float t = uTime + 0.15 * uWall, share = 0.18 + 0.42 * uDensity, burst = max(HIT, BURST);
    vec3 c = uP1 * 0.05 * fbm(2.0 * p + 0.05 * t);
    if (uVariant == 0) {        // a swarm in a flow
        for (int k = 0; k < 6; k++) {
            float z = fract(0.166 * float(k) + 0.05 * TRAVEL), s = mix(12.0, 3.0, z);
            vec2 flow = vec2(fbm(1.7 * p + 0.10 * t + float(k)), fbm(1.7 * p + 9.0 - 0.09 * t)) - 0.47;
            vec2 g = rot(0.25 * uCam.x) * (p + 0.55 * flow * (1.0 + 0.6 * uBands.z) + 0.25 * burst * normalize(p + 1e-3)) * s + 9.0 * float(k) + vec2(0.35 * t * uFlow, 0.0);
            c += grain(g, float(k), share, 1.2 * sin(PI * z), t);
        }
    } else if (uVariant == 1) { // fountains
        for (int j = 0; j < 3; j++) for (int i = 0; i < 44; i++) {
            float h = hash(vec2(i, j) + 7.0 * uSeed), age = fract(0.42 * t + h), a = (hash(vec2(i, j + 5)) - 0.5) * 0.9;
            float power = (1.25 + 0.55 * hash(vec2(j, i))) * (0.8 + 0.35 * SWELL + 0.3 * KICK);
            vec2 at = vec2((float(j) - 1.0) * 0.55, -0.52) + vec2(sin(a) * 0.6, cos(a)) * power * age - vec2(0.0, 0.95 * age * age);
            if (h > 0.5 + 0.5 * uDensity) continue;
            // every spark draws a short line behind it
            vec2 way = vec2(sin(a) * 0.6, cos(a)) * power - vec2(0.0, 1.9 * age);
            float d = segment(p, at, at - 0.035 * way);
            c += slot(h * 3.0) * glowLine(d, 0.0040) * (1.0 - age * age) * 1.3 * smoothstep(0.0, 0.05, age);
        }
    } else if (uVariant == 2) { // confetti
        for (int k = 0; k < 6; k++) {
            float s = 4.5 + 1.7 * float(k);
            vec2 g = p * s + vec2(0.5 * sin(0.8 * t + p.y * 2.0 + float(k)), (0.55 + 0.08 * float(k)) * t - 0.9 * burst) + 11.0 * float(k);
            vec2 cell = floor(g), f = fract(g) - 0.5;
            float h = hash(cell + float(k));
            if (h > share) continue;
            vec2 e = rot(TAU * h + 1.7 * t * (h - 0.3)) * (f - 0.35 * (hash2(cell) - 0.5));
            float flip = cos(2.6 * t * (0.5 + h) + 40.0 * h);
            float d = max(abs(e.x) - 0.11, abs(e.y) - 0.17 * abs(flip) - 0.01);
            c = mix(c, slot(7.0 * h) * (0.55 + 0.45 * flip) * mix(1.1, 0.55, float(k) / 5.0), smoothstep(0.02, 0.0, d));
        }
    } else {                    // bursts from the middle, one per beat
        for (int b = 0; b < 3; b++) {
            float beat = floor(uBeat) - float(b), age = uBeat - beat;
            vec2 from = 0.30 * (hash2(vec2(beat, uSeed)) - 0.5) * vec2(1.6, 1.0) * step(0.5, hash(vec2(beat, 3.0)));
            vec2 o = p - from;
            float a = atan(o.y, o.x), r = length(o), n = 46.0, col = floor((a / TAU + 0.5) * n), h = hash(vec2(col, beat));
            float R = (0.15 + 0.75 * h) * (1.0 - exp(-1.7 * age)), wide = smoothstep(0.5, 0.05, abs(fract((a / TAU + 0.5) * n) - 0.5));
            float d = r - R;
            c += slot(5.0 * h) * wide * (exp(-900.0 * d * d) * 1.5 + 0.5 * exp(-9.0 * abs(d)) * step(d, 0.0)) * exp(-1.3 * age) * (0.45 + 0.8 * uDensity + burst);
        }
        c += grain(p * 7.0 + 0.3 * t, 1.0, share * 0.6, 0.8, t);
    }
    return c * (0.85 + 0.4 * uDensity) * (1.0 + 0.3 * PULSE + 0.5 * HIT);
}
)";

static const char *kLiquid = R"(
float blobs(vec2 p, float t) {
    float s = 0.0;
    for (int i = 0; i < 8; i++) {
        float k = float(i), h = hash(vec2(k, 9.0 * uSeed));
        vec2 at = vec2(0.62 * sin(0.37 * t * (0.6 + h) + 7.0 * h), 0.30 * sin(0.53 * t * (0.5 + 0.7 * h) + 11.0 * h + k)) * (uVariant == 2 ? 1.1 : 0.9);
        at.y += 0.05 * uMove2.x * sin(k);
        float r = (0.055 + 0.075 * hash(vec2(k, 2.0))) * (0.85 + 0.45 * SWELL + 0.25 * PUMP + 0.35 * HIT) * (uVariant == 2 ? 0.75 : 1.0);
        s += r * r / (dot(p - at, p - at) + 0.0008);
    }
    // the surface trembles with the bass
    s += 0.18 * sin(11.0 * p.x + 2.0 * t) * sin(9.0 * p.y - 1.5 * t) * (0.4 * uMood.x + abs(RUMBLE));
    return s;
}
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = uTime + 0.1 * uWall, s = blobs(p, t), e = 0.004;
    vec2 g = vec2(blobs(p + vec2(e, 0.0), t) - s, blobs(p + vec2(0.0, e), t) - s) / e;
    float inside = smoothstep(0.95, 1.05, s), high = clamp(1.0 - 1.0 / max(s, 1.0), 0.0, 1.0);
    vec3 n = normalize(vec3(-g * 0.085, 0.35 + 2.4 * high));
    vec3 c = mix(uP1 * 0.10, uFloor * 0.02, length(q)) * (0.7 + 0.6 * fbm(2.0 * p + 0.05 * t));
    vec3 body;
    if (uVariant == 1) {        // neon goo: light at the skin
        body = uMain * (0.18 + 0.35 * high) + mix(uAcc, uMain, n.y * 0.5 + 0.5) * pow(1.0 - n.z, 1.3) * 1.5;
        c += uMain * 0.5 * smoothstep(0.45, 1.0, s) * (1.0 - inside);
    } else {                    // chrome (0) and mercury (2): a studio of light around it
        vec3 r = reflect(vec3(0.0, 0.0, -1.0), n);
        float sky = r.y + 0.35 * sin(2.5 * r.x + 0.3 * t), strip = smoothstep(0.25, 0.32, sky) * smoothstep(0.62, 0.50, sky) + 0.6 * smoothstep(-0.45, -0.38, sky) * smoothstep(-0.18, -0.26, sky);
        float tone = 0.5 + 0.5 * sky;
        body = mix(uP1 * 0.10, uMain * 0.75, smoothstep(0.1, 0.9, tone)) + mix(uAcc, vec3(1.0), uVariant == 2 ? 0.7 : 0.45) * strip * 1.1 + uP3 * 0.25 * smoothstep(0.6, 1.0, abs(r.x));
        body *= 0.8 + 0.5 * VOCAL + 0.4 * SHIMMER;
    }
    c = mix(c, body, inside);
    return c * (0.8 + 0.4 * uDensity) * (1.0 + 0.25 * PULSE + 0.6 * HIT + 0.4 * VOCAL);
}
)";

static const char *kFireworks = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    vec3 c = mix(uP1 * 0.10, uFloor * 0.01, smoothstep(-0.5, 0.4, p.y));
    float gold = uVariant == 2 ? 1.0 : 0.0;
    for (int b = 0; b < 6; b++) {
        // one rocket per beat, a big one on the first beat of a bar
        float beat = floor(uBeat) - float(b), age = uBeat - beat, h = hash(vec2(beat, 5.0 * uSeed));
        bool big = mod(beat, float(uBpb)) < 0.5;
        if (big == false && h > 0.35 + 0.5 * uDensity) continue;
        vec2 at = vec2(1.5 * (hash(vec2(beat, 2.0)) - 0.5), 0.05 + 0.30 * hash(vec2(beat, 3.0)));
        float up = 0.7;         // the rocket climbs before it opens
        if (age < up) {
            float k = age / up, y = mix(-0.55, at.y, 1.0 - sq(1.0 - k));
            c += uAcc * glowLine(length((p - vec2(at.x + 0.01 * sin(20.0 * k), y)) * vec2(1.0, 0.35)), 0.0035) * 0.8;
            continue;
        }
        float s = age - up;
        vec2 o = p - at + vec2(0.0, 0.05 * s * s * (0.5 + gold));
        float a = atan(o.y, o.x), r = length(o), n = big ? 64.0 : 40.0, g = (a / TAU + 0.5) * n, col = floor(g), k = hash(vec2(col, beat));
        float size = (big ? 0.40 + 0.15 * HIT : 0.24) * (uVariant == 1 ? 1.0 : 0.55 + 0.45 * k), R = size * (1.0 - exp(-2.3 * s)), d = r - R;
        float wide = smoothstep(0.5, 0.08, abs(fract(g) - 0.5)), life = exp(-(uVariant == 2 ? 0.75 : 1.25) * s);
        vec3 tone = uVariant == 2 ? mix(uAcc, vec3(1.0), 0.25) : slot(h * 5.0 + (uVariant == 1 ? 0.0 : 0.4 * step(0.5, k)));
        float tail = exp(-(uVariant == 2 ? 5.0 : 11.0) * abs(d)) * step(d, 0.0) * step(0.15 * R, r);
        float crackle = s > 1.0 ? step(0.90 - 0.2 * SHIMMER, hash(vec2(col, floor(r * 60.0) + floor(uBeat * 8.0)))) * 2.0 : 0.0;
        c += tone * wide * life * (1.6 * exp(-1400.0 * d * d) + 0.55 * tail * (1.0 + crackle));
        if (uVariant == 1) c += mix(tone, vec3(1.0), 0.3) * life * 0.8 * exp(-1200.0 * sq(r - 0.55 * R));
        c += tone * 0.55 * exp(-7.0 * r) * exp(-5.0 * s) * (big ? 1.0 : 0.5);
    }
    // a skyline below
    float roof = -0.40 + 0.09 * hash(vec2(floor(p.x * 11.0), 1.0 + uSeed)) + 0.04 * hash(vec2(floor(p.x * 29.0), 2.0));
    if (p.y < roof) c = c * 0.06 + uP1 * 0.015;
    return c * (0.9 + 0.4 * uDensity) * (1.0 + 0.5 * HIT);
}
)";

static const char *kLightningArc = R"(
float bolt(vec2 p, vec2 a, vec2 b, float seed) {
    vec2 ab = b - a, n = normalize(vec2(-ab.y, ab.x));
    float len = length(ab), x = clamp(dot(p - a, ab) / (len * len), 0.0, 1.0), y = dot(p - a, n), off = 0.0, amp = 0.16 * len, f = 3.0;
    for (int i = 0; i < 6; i++) {
        off += amp * (noise(vec2(f * x * len * 2.2, seed + 7.0 * float(i))) - 0.5);
        f *= 2.1;
        amp *= 0.52;
    }
    off *= smoothstep(0.0, 0.12, x) * smoothstep(1.0, 0.88, x);
    float ends = max(0.0, max(-dot(p - a, ab), dot(p - b, ab))) / len;
    return length(vec2(y - off, ends));
}
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float t = uTime + 0.2 * uWall, strike = max(max(SNARE, HIT), 0.55 * KICK), tick = floor(uBeat * 2.0);
    vec3 c = vec3(0.0);
    if (uVariant == 0) {        // a storm over the land
        float cloud = fbm(vec2(1.7 * p.x + 0.08 * t, 3.5 * p.y - 0.03 * t) + 9.0 * uSeed);
        c = mix(uP1 * 0.01, uP1 * 0.30, pow(cloud, 2.0) * smoothstep(-0.25, 0.5, p.y));
        vec2 a = vec2(0.9 * (hash(vec2(tick, 1.0)) - 0.5), 0.45), b = vec2(a.x + 0.7 * (hash(vec2(tick, 2.0)) - 0.5), -0.42);
        float d = bolt(p, a, b, tick);
        vec2 m = mix(a, b, 0.45);
        d = min(d, 0.6 * bolt(p, m, m + vec2(0.35 * sign(hash(vec2(tick, 4.0)) - 0.5), -0.28), tick + 5.0) + 0.004);
        c += mix(uAcc, vec3(1.0), 0.6) * (glowLine(d, 0.0028) * 1.6 + 0.10 * glowLine(d, 0.05)) * (0.15 + strike);
        c += uMain * 0.45 * strike * cloud * cloud * smoothstep(-0.1, 0.5, p.y);
        c += uP1 * 0.10 * exp(-30.0 * abs(p.y + 0.42));
    } else if (uVariant == 1) { // coils
        for (int i = 0; i < 3; i++) {
            float x = (float(i) - 1.0) * 0.52;
            float coil = smoothstep(0.035, 0.03, abs(p.x - x)) * step(p.y, -0.12) * (0.4 + 0.6 * step(0.5, fract(p.y * 34.0)));
            c += uP1 * 0.4 * coil + uMain * smoothstep(0.06, 0.055, length(p - vec2(x, -0.09))) * 0.7;
            float seed = floor(uWall * 14.0) + 31.0 * float(i), next = i < 2 ? x + 0.52 : x - 0.4;
            vec2 b = i < 2 && hash(vec2(tick, i)) < 0.6 ? vec2(next, -0.09) : vec2(x + 0.5 * (hash(vec2(tick, i + 7)) - 0.5), 0.35);
            float d = bolt(p, vec2(x, -0.06), b, seed);
            c += mix(uMain, vec3(1.0), 0.55) * (glowLine(d, 0.0022) * 1.2 + 0.08 * glowLine(d, 0.04)) * (0.30 + 0.9 * strike);
        }
    } else {                    // the globe
        float r = length(p), R = 0.36 * (1.0 + 0.03 * PUMP);
        for (int i = 0; i < 6; i++) {
            float a = TAU * hash(vec2(i, 3.0 + uSeed)) + 0.5 * sin(0.4 * t + 5.0 * float(i)) + 0.3 * t * uFlow;
            float d = bolt(p, vec2(0.0), R * vec2(cos(a), sin(a)), 3.0 * t + 11.0 * float(i));
            c += mix(uMain, uAcc, float(i) / 5.0) * (glowLine(d, 0.0024) * 0.9 + 0.09 * glowLine(d, 0.035)) * (0.45 + 0.7 * strike + 0.4 * uBands.z) * step(r, R);
        }
        c += uAcc * smoothstep(0.045, 0.02, r) + uMain * 0.35 * glowLine(r - R, 0.006) + uP1 * 0.10 * smoothstep(R, 0.0, r);
    }
    return c * (0.85 + 0.4 * uDensity);
}
)";

static const char *kPlasma = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q) * (uVariant == 1 ? 1.7 : 3.4);
    float t = 0.5 * uTime + 0.06 * uWall;
    vec3 c;
    if (uVariant == 1) {        // lava lamp: slow lumps rise and sink
        float s = 0.0;
        for (int i = 0; i < 9; i++) {
            float h = hash(vec2(i, 7.0 * uSeed));
            vec2 at = vec2(1.5 * (h - 0.5) + 0.12 * sin(t + 9.0 * h), 1.25 * sin(0.30 * t * (0.4 + h) + 20.0 * h));
            vec2 o = (p - at) * vec2(1.0, 0.8 + 0.2 * sin(t + h * 9.0));
            s += (0.05 + 0.07 * hash(vec2(i, 2.0))) * (1.0 + 0.4 * SWELL) / (dot(o, o) + 0.02);
        }
        float v = smoothstep(0.8, 1.5, s);
        c = mix(uP1 * (0.18 + 0.12 * vUv.y), mix(uMain, uAcc, smoothstep(1.4, 3.5, s)), v) * (0.6 + 0.5 * vUv.y);
    } else {
        float v = sin(2.1 * p.x + t) + sin(2.4 * (p.y + 0.6 * sin(0.4 * t))) + sin(1.7 * (p.x + p.y) + 0.8 * t);
        v += sin(2.8 * length(p - 0.7 * vec2(sin(0.33 * t), cos(0.41 * t))) - 1.3 * t);
        if (uVariant == 2) {    // electric: thin edges between the fields
            float e = pow(1.0 - abs(sin(1.6 * v + 2.5 * fbm(2.0 * p + 0.3 * t))), 9.0);
            c = uP1 * 0.16 * (0.5 + 0.25 * v) + mix(uMain, uAcc, 0.5 + 0.5 * sin(v)) * e * (0.8 + 0.7 * uBands.z);
        } else {
            float a = 0.5 + 0.5 * sin(1.1 * v), b = 0.5 + 0.5 * sin(1.1 * v + 2.1 + 0.8 * EVOLVE), contrast = 0.7 + 0.8 * uBands.z;
            c = mix(uP1, uMain, a) * (0.25 + 0.6 * pow(a, contrast)) + uAcc * 0.55 * pow(b, 3.0 * contrast) + uP3 * 0.25 * pow(1.0 - a, 3.0);
        }
    }
    return c * (0.6 + 0.4 * uDensity) * (1.0 + 0.30 * PULSE + 0.5 * HIT);
}
)";

static const char *kFire = R"(
vec3 heat(float v) {
    if (uVariant == 2) return mix(uP1 * 0.3, mix(uMain, vec3(1.0), smoothstep(0.7, 1.2, v)), clamp(v, 0.0, 1.0)) * smoothstep(0.05, 0.6, v);
    return (mix(uMain, uAcc, smoothstep(0.35, 0.85, v)) + vec3(1.0) * 0.6 * smoothstep(0.9, 1.4, v)) * smoothstep(0.08, 0.7, v);
}
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float t = 1.3 * uTime + 0.3 * uWall, height = 0.42 + 0.45 * SWELL + 0.30 * max(KICK, HIT) + 0.2 * uDensity, rough = 1.0 + 1.2 * uMood.z;
    vec3 c = uP1 * 0.03;
    float v;
    if (uVariant == 1) {        // a ring of fire
        float r = length(p), a = atan(p.y, p.x);
        vec2 g = vec2(3.0 * cos(a), 3.0 * sin(a));
        float n = fbm(g * rough + vec2(0.0, 0.0) + 3.0 * (r - 0.9 * t * 0.35) * vec2(cos(a), sin(a)));
        float o = r - 0.25 * (1.0 + 0.06 * PUMP);
        v = (1.15 - abs(o) * (o > 0.0 ? 4.8 / height * 0.7 : 13.0)) * (0.35 + 1.25 * n);
    } else {
        vec2 g = vec2(p.x * 3.2, p.y * 1.7 - 1.5 * t);
        float n = fbm(g * rough * 0.8 + vec2(0.5 * fbm(1.6 * g + 0.4 * t), 0.0)), up = (p.y + 0.5) / height;
        float tongue = 0.75 + 0.55 * noise(vec2(3.0 * p.x + 4.0 * uSeed, 0.7 * t));
        v = (1.35 - up / tongue) * (0.25 + 1.5 * n);
    }
    c += heat(clamp(v - 0.35, 0.0, 1.6));
    // sparks fly up
    for (int k = 0; k < 3; k++) {
        vec2 g = p * (9.0 + 4.0 * float(k)) + vec2(0.8 * sin(3.0 * p.y + t + float(k)), -2.6 * t) + 7.0 * float(k), cell = floor(g), f = fract(g) - 0.5;
        float h = hash(cell);
        if (h < 0.06 + 0.10 * uDensity) c += uAcc * glowLine(length(f - 0.4 * (hash2(cell) - 0.5)), 0.035) * smoothstep(0.30, 0.06, length(f - 0.4 * (hash2(cell) - 0.5))) * smoothstep(0.55, -0.2, p.y) * 1.2;
    }
    return c * (0.8 + 0.3 * uDensity) * (1.0 + 0.4 * HIT);
}
)";

static const char *kDiscoBall = R"(
vec3 spotColour(float h) {
    if (uRays > 0) {
        vec4 r = rayAt(int(h * 997.0) % uRays, 2);
        if (r.w > 0.05) return mix(slot(3.0 * h), r.rgb, 0.7);
    }
    return slot(3.0 * h);
}
vec3 scene(vec2 q) {
    vec2 p = q - uCam2.zw;
    float turn = 0.25 * TAU * uBeat / (8.0 * float(uBpb)) * uFlow + uCam.x;
    vec3 c = mix(uP1 * 0.07, uFloor * 0.015, length(p));
    vec2 ball = vec2(0.0, 0.14);
    float R = 0.19 * uCam2.y * (1.0 + 0.03 * PUMP);
    // spots of light move over the walls, in rows like the mirrors
    vec2 w = p - (uVariant == 1 ? vec2(0.0, 0.3) : ball);
    float r = length(w), dist = uVariant == 1 ? 1.0 : smoothstep(R * 0.9, R * 1.6, r);
    for (int k = 0; k < 2; k++) {
        vec2 g = vec2((atan(w.x, 0.55 + 0.2 * float(k)) + turn) * 11.0, (w.y + 0.12 * w.x * w.x) * 12.0) + 5.0 * float(k);
        g.x += 0.5 * mod(floor(g.y), 2.0);
        vec2 cell = floor(g), f = fract(g) - 0.5;
        float h = hash(cell + 3.0 * float(k));
        if (h > 0.30 + 0.45 * uDensity) continue;
        float d = length((f - 0.3 * (hash2(cell) - 0.5)) * vec2(1.0, 1.0 + 0.5 * r));
        float lit = 0.55 + 0.45 * sin(TAU * h + 0.5 * PI * uBeat) + 0.5 * PULSE + 0.9 * SHIMMER * step(0.7, fract(9.0 * h + 0.25 * floor(uBeat * 2.0)));
        c += spotColour(h) * smoothstep(0.24, 0.13, d) * lit * dist * 0.42 * (0.55 + 0.45 * smoothstep(1.2, 0.2, r));
    }
    if (uVariant != 1) {
        vec2 o = p - ball;
        float d = length(o);
        c += uAcc * 0.18 * exp(-9.0 * max(0.0, d - R));
        c += uP1 * 0.5 * smoothstep(0.0022, 0.0, abs(o.x)) * step(R, o.y);
        if (d < R) {
            vec3 n = vec3(o / R, sqrt(max(0.0, 1.0 - d * d / (R * R))));
            float lat = asin(clamp(n.y, -1.0, 1.0)), rows = 17.0, row = floor(lat / PI * rows + 0.5), wide = max(3.0, floor(34.0 * cos(row * PI / rows)));
            float lon = (atan(n.x, n.z) + turn) / TAU * wide, col = floor(lon);
            vec2 f = vec2(fract(lon), fract(lat / PI * rows + 0.5)) - 0.5;
            float h = hash(vec2(col, row)), tile = smoothstep(0.47, 0.40, max(abs(f.x), abs(f.y)));
            vec3 m = normalize(n + 0.16 * vec3(h - 0.5, hash(vec2(row, col)) - 0.5, 0.0));
            float shine = pow(max(0.0, dot(reflect(vec3(0.0, 0.0, -1.0), m), normalize(vec3(-0.4, 0.7, 0.6)))), 7.0);
            vec3 tone = uVariant == 2 ? mix(uAcc, vec3(1.0, 0.75, 0.35), 0.5) : mix(uMain, vec3(1.0), 0.45);
            c = tone * tile * (0.06 + 0.30 * h * max(0.0, 0.3 + m.y) + 1.5 * shine) + spotColour(h) * tile * 0.35 * step(0.86, hash(vec2(col, row + floor(uBeat)))) * (0.6 + SHIMMER);
            c *= 0.35 + 0.65 * n.z;
        }
    }
    return c * (0.9 + 0.4 * uDensity) * (1.0 + 0.6 * HIT);
}
)";

static const char *kLaserSim = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    float t = uTime + 0.1 * uWall, haze = (0.5 + 0.9 * fbm(vec2(2.2 * p.x + 0.10 * t, 3.0 * p.y - 0.05 * t) + 5.0 * uSeed)) * (1.0 + 0.45 * uHaze);
    vec3 c = uP1 * 0.03 * haze;
    if (uVariant == 0) {        // fans from below open with the kick
        for (int f = 0; f < 3; f++) {
            vec2 o = p - vec2((float(f) - 1.0) * 0.62, -0.56);
            float a = atan(o.x, o.y), r = length(o), open = (0.35 + 0.45 * PULSE + 0.35 * KICK + 0.3 * HIT) * (1.0 - 0.75 * uBuild);
            float lean = 0.30 * sin(0.5 * PI * uBeat / float(uBpb) + 2.1 * float(f)) * uFlow;
            for (int i = 0; i < 9; i++) {
                float at = lean + (float(i) - 4.0) / 4.0 * open, d = abs(a - at) * r, on = 0.45 + 0.55 * step(0.35, hash(vec2(i + 9 * f, floor(uBeat))));
                c += (f == 1 ? uAcc : uMain) * (glowLine(d, 0.0020) + 0.07 * glowLine(d, 0.018)) * on * haze * (1.1 - 0.7 * r) * step(0.0, o.y);
            }
        }
    } else if (uVariant == 1) { // a tunnel of beams
        float r = length(p) + 1e-3, a = atan(p.y, p.x) + 0.15 * t * uFlow, n = 16.0, g = fract(a / TAU * n) - 0.5, id = floor(a / TAU * n);
        float d = abs(g) * TAU / n * r, on = 0.35 + 0.65 * step(0.4, hash(vec2(id, floor(uBeat * 2.0))));
        c += mix(uMain, uAcc, step(0.5, hash(vec2(id, 2.0)))) * (glowLine(d, 0.0022) + 0.06 * glowLine(d, 0.02)) * on * haze * smoothstep(0.05, 0.3, r) * 1.2;
        c += uAcc * glowLine(r - 0.10 - 0.55 * fract(0.5 * uBeat), 0.004) * haze * (1.0 - fract(0.5 * uBeat));
    } else {                    // a sheet of light over our heads
        float y = 0.5 - p.y, z = 0.30 / (y + 0.05);
        vec2 w = vec2(p.x * z * 2.0, z * 2.0 + 0.5 * t);
        float flow = fbm(w + 0.8 * fbm(1.5 * w - 0.2 * t));
        c += mix(uMain, uAcc, flow) * pow(flow, 1.8) * 1.9 * smoothstep(1.0, 0.1, y) * (0.7 + 0.5 * PULSE);
        c += uAcc * 0.7 * pow(1.0 - abs(2.0 * fract(2.5 * flow) - 1.0), 12.0) * smoothstep(0.9, 0.1, y);
    }
    return c * (0.8 + 0.5 * uDensity) * (1.0 + 0.6 * HIT);
}
)";

/*****************************************************************************
 * 4.5 Digital and raw
 *****************************************************************************/

static const char *kGlitch = R"(
vec3 plate(vec2 p, float t) {
    if (uVariant == 2) {        // broken geometry
        vec2 e = rot(0.3 * t) * p;
        float d = 1.0;
        for (int i = 0; i < 4; i++) { e = abs(e) - 0.16 - 0.03 * float(i); e = rot(0.7 + 0.2 * float(i)) * e; d = min(d, abs(max(abs(e.x), abs(e.y)) - 0.10)); }
        return mix(uMain, uAcc, step(0.0, e.x)) * smoothstep(0.012, 0.004, d) + uP1 * 0.10 * step(d, 0.05);
    }
    float bar = hash(vec2(floor(p.y * 14.0), floor(t))), v = fbm(vec2(3.0 * p.x + 2.0 * bar, floor(p.y * 14.0) * 0.37 + 0.6 * t));
    return mix(uP1 * 0.3, uMain, smoothstep(0.35, 0.7, v)) * (0.25 + 0.6 * bar) + uAcc * step(0.80, v + 0.15 * bar);
}
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float amount = clamp(0.25 + 0.5 * uMood.z + 0.7 * max(SNARE, HIT) + 0.4 * abs(RUMBLE) + 0.4 * uBands.y, 0.0, 1.6), tick = floor(uBeat * 4.0), t = uTime;
    // blocks jump sideways
    for (int k = 0; k < 3; k++) {
        vec2 s = vec2(3.0 + 3.0 * float(k), 9.0 + 9.0 * float(k)), cell = floor(p * s);
        float h = hash(cell + vec2(tick, 7.0 * float(k)));
        if (h > 1.0 - 0.17 * amount) p.x += (hash(cell + tick + 3.0) - 0.5) * 0.35 * amount;
    }
    float split = 0.006 + 0.018 * amount;
    vec3 a = plate(p + vec2(split, 0.0), t), b = plate(p, t), d = plate(p - vec2(split, 0.0), t);
    vec3 c = vec3(a.r, b.g, d.b) * 0.6 + b * 0.4;
    if (uVariant == 1) {        // noise of a scanner
        float line = hash(vec2(floor(p.y * 130.0), floor(uWall * 20.0)));
        c = uP1 * 0.10 + mix(uMain, uAcc, line) * smoothstep(0.75 - 0.2 * amount, 1.0, line * (0.6 + 0.6 * noise(vec2(p.y * 5.0, 2.0 * t)))) * (0.5 + 0.7 * hash(vec2(floor(p.x * 24.0), tick)));
        c += uMain * 0.6 * exp(-60.0 * abs(p.y - 0.5 + 1.0 * fract(0.25 * uBeat)));
    }
    vec2 cell = floor(q * vec2(16.0, 24.0));
    c += uAcc * step(0.985 - 0.02 * SHIMMER, hash(cell + tick)) * 0.7;
    return c * (0.75 + 0.5 * uDensity) * (1.0 + 0.2 * PULSE + 0.4 * HIT);
}
)";

static const char *kAscii = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float n = uVariant == 1 ? 34.0 : 24.0;
    vec2 g = p * vec2(n * 1.25, n), cell = floor(g), f = fract(g), c0 = (cell + 0.5) / vec2(n * 1.25, n);
    float t = 0.4 * uTime + 0.05 * uWall, r = length(c0);
    // the picture behind the letters
    // another world, seen through the letters
    vec3 under = textureLod(uUnder, vec2(c0.x / uAspect, c0.y) + 0.5, 1.5).rgb;
    float v = clamp(1.25 * sqrt(max(luma(under), 0.0)) * (0.8 + 0.4 * uDensity) + 0.10 * noise(9.0 * c0 + t) - 0.03 + 0.3 * HIT * exp(-3.0 * r), 0.0, 1.0);
    float text = words(c0, 0.30);
    v = max(v * (1.0 - 0.75 * text), text);
    // a letter is a grid of 4 x 5 points; the brighter, the more of them
    vec2 s = floor(f * vec2(5.0, 6.0));
    float roll = floor(6.0 * hash(cell) + uBeat * 0.5 * step(0.93, hash(cell + 1.0)));
    float bit = step(hash(vec2(s.x > 2.0 ? 4.0 - s.x : s.x, s.y) + 11.0 * roll + 3.0 * floor(v * 6.0)), 0.15 + 0.70 * v);
    bit *= step(s.x, 3.5) * step(s.y, 4.5);
    vec3 tone = uVariant == 0 ? mix(uP1, uMain, v) : (uVariant == 1 ? mix(uMain, vec3(1.0), 0.5) : under / max(max(under.r, max(under.g, under.b)), 0.02));
    return tone * bit * (0.08 + 0.95 * v) * (1.0 + 0.3 * PULSE) + uAcc * text * bit * 0.6;
}
)";

static const char *kDataStream = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = uTime + 0.1 * uWall;
    vec3 c = uP1 * 0.02;
    if (uVariant == 0) {        // columns of data fall
        for (int k = 0; k < 2; k++) {
            vec2 g = p * vec2(38.0, 26.0) * (1.0 + 0.5 * float(k)) + 9.0 * float(k);
            float col = floor(g.x), h = hash(vec2(col, k)), head = fract(0.10 * t * (0.6 + h) + 7.0 * h), y = fract((g.y / 26.0 + 0.5) * 0.8 + head);
            float bit = step(0.35, hash(vec2(col, floor(g.y) + floor(3.0 * t * step(0.9, hash(vec2(col, floor(g.y)))))))) * step(abs(fract(g.x) - 0.5), 0.33) * step(abs(fract(g.y) - 0.5), 0.32);
            c += (y > 0.97 ? mix(uAcc, vec3(1.0), 0.5) : uMain) * bit * pow(y, 4.0) * step(h, 0.35 + 0.5 * uDensity) * (1.0 - 0.4 * float(k));
        }
    } else if (uVariant == 1) { // instruments: what the show knows, drawn live
        vec2 g = p * vec2(1.0, 1.0);
        for (int i = 0; i < 4; i++) {
            float y0 = 0.33 - 0.22 * float(i), x = clamp((g.x + 0.8) / 1.6, 0.0, 1.0);
            vec4 b = past(1.0 - x);
            float v = i == 0 ? b.x : (i == 1 ? b.y : (i == 2 ? b.z : b.w)), d = g.y - y0 + 0.08 - 0.16 * v;
            c += (i == 3 ? uAcc : mix(uMain, uP1, 0.2 * float(i))) * (glowLine(d, 0.003) + 0.16 * step(d, 0.0) * step(y0 - 0.09, g.y)) * step(abs(g.x), 0.8);
            c += uP1 * 0.25 * smoothstep(0.0015, 0.0, abs(g.y - y0 + 0.09)) * step(abs(g.x), 0.8);
        }
        c += uAcc * 0.8 * smoothstep(0.003, 0.0, abs(g.x - 0.8)) * step(abs(g.y), 0.42) * (0.4 + KICK);
    } else {                    // bar codes run by
        for (int k = 0; k < 5; k++) {
            float y = 0.40 - 0.20 * float(k), w = floor((p.x + 0.08 * t * (mod(float(k), 2.0) * 2.0 - 1.0) * (1.0 + 0.3 * float(k))) * 70.0);
            float on = step(0.55, hash(vec2(floor(w * hash(vec2(k, 2.0)) * 0.9 + w * 0.3), k)));
            c += (k == 2 ? uAcc : uMain) * on * smoothstep(0.085, 0.08, abs(p.y - y)) * (0.12 + 0.6 * (k == 0 ? uBands.x : (k == 1 ? uBands.y : (k == 2 ? uSong.x : (k == 3 ? uBands.z : uBands.w)))));
        }
    }
    return c * (0.85 + 0.5 * uDensity) * (1.0 + 0.4 * PULSE + 0.5 * HIT);
}
)";

/*****************************************************************************
 * 4.6 Retro and era
 *****************************************************************************/

static const char *kSynthwave = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    p.y += 0.12 * uCam.w;
    float line = -0.08, t = uTime;
    vec3 sun1 = mix(uAcc, vec3(1.0), 0.15), sun2 = uMain, soft = uVariant == 2 ? vec3(0.45) : vec3(0.0);
    if (uVariant == 1) { sun1 = vec3(0.85); sun2 = mix(uP1, vec3(0.35), 0.5); }
    if (uVariant == 2) { sun1 = mix(sun1, vec3(1.0), 0.5); sun2 = mix(sun2, vec3(1.0), 0.45); }
    vec3 c = uVariant == 2 ? mix(mix(uAcc, vec3(1.0), 0.4) * 0.40, mix(uP1, vec3(1.0), 0.25) * 0.30, smoothstep(line, 0.45, p.y))
                          : mix(mix(uMain, uP1, 0.4) * (uVariant == 1 ? 0.07 : 0.42), uP1 * (uVariant == 1 ? 0.01 : 0.05), smoothstep(line, 0.5, p.y));
    c += vec3(0.8) * dust(p, 0.2 * uWall, 26.0, 0.16) * smoothstep(0.05, 0.3, p.y);
    vec2 o = p - vec2(0.0, 0.13 + 0.015 * PUMP);
    float r = length(o), R = 0.215 * (1.0 + 0.04 * PUMP);
    float gaps = o.y < 0.06 ? step(0.0, sin((o.y - 0.06) * 118.0 * (1.0 - 0.9 * o.y) - 1.2 * t) + 0.35 + 6.0 * o.y + 0.7 * KICK) : 1.0;
    vec3 sun = mix(sun2, sun1, smoothstep(-R, R, o.y));
    c = mix(c, sun * (uVariant == 1 ? 0.45 + 0.45 * smoothstep(0.35, 0.5, abs(fract(3.0 * o.y / R + 0.2) - 0.5)) : 0.95), smoothstep(R + 0.002, R - 0.002, r) * gaps);
    c += sun2 * 0.30 * exp(-7.0 * max(0.0, r - R));
    // mountains of wire on both sides
    float m = abs(p.x), ridge = line + smoothstep(0.16, 0.75, m) * (0.10 + 0.20 * noise(vec2(8.0 * p.x + 5.0 * uSeed, 1.0)) + 0.06 * noise(vec2(23.0 * p.x, 2.0)));
    if (p.y < ridge && p.y > line) {
        float wire = max(smoothstep(0.07, 0.0, abs(fract(18.0 * p.x + 9.0 * (p.y - line)) - 0.5) - 0.43 + 0.5 - 0.07), smoothstep(0.09, 0.0, abs(fract(26.0 * (p.y - line)) - 0.5)));
        c = uP1 * 0.04 + mix(uMain, uAcc, 0.4) * 0.35 * smoothstep(0.42, 0.5, abs(fract(16.0 * p.x + 6.0 * p.y) - 0.5)) + 0.25 * uMain * smoothstep(0.44, 0.5, abs(fract(22.0 * p.y) - 0.5));
        c += uAcc * 0.0 * wire;
    }
    c += uAcc * glowLine(p.y - ridge, 0.0022) * step(line, p.y) * step(0.17, m) * 0.7;
    if (p.y < line) {           // the road
        float z = 0.16 / (line - p.y + 0.004);
        vec2 w = vec2(p.x * z * 5.5, z * 3.0 + 2.0 * TRAVEL + 0.5 * uBeat);
        float g = gridLine(w, 0.035);
        c = uP1 * 0.045 + 0.12 * soft * uP1 + mix(mix(uMain, uAcc, 0.25), vec3(1.0), 0.8 * soft) * g * (0.75 + 0.6 * PULSE) * exp(-0.10 * z);
        c += sun2 * 0.22 * exp(-sq(p.x / 0.16)) * exp(-3.0 * (line - p.y)) * (0.6 + 0.4 * sin(90.0 * (line - p.y) + 3.0 * t));
    }
    c += uAcc * 0.6 * glowLine(p.y - line, 0.0025);
    return c * (0.85 + 0.4 * uDensity) * (1.0 + 0.6 * HIT);
}
)";

static const char *kDanceFloor = R"(
vec3 scene(vec2 q) {
    vec3 d = look((q - uCam2.zw) - vec2(0.0, 0.10)), o = vec3(0.0, 2.1 + 1.2 * uCam.w, -3.0);
    d.yz = rot(-0.62) * d.yz;
    vec3 c = uP1 * 0.015;
    if (d.y < -0.02) {
        float s = -o.y / d.y;
        vec2 w = (o + d * s).xz * 1.55;
        w = rot(uCam.x) * w;
        vec2 cell = floor(w), f = fract(w) - 0.5;
        vec2 dj = vec2((uHook.w - 0.5) * 9.0, 3.0);
        float far = length(cell - dj), h = hash(cell + 3.0 * uSeed), beat = floor(uBeat);
        float ring = exp(-1.1 * abs(far - 10.0 * fract(uBeat))) * (0.35 + 0.9 * KICK);
        float on = uVariant == 2 ? step(0.5, fract(0.5 * (cell.x + cell.y + beat))) : step(hash(cell + 0.37 * beat), 0.28 + 0.35 * uDensity);
        float lit = on * (0.35 + 0.65 * exp(-1.6 * fract(uBeat))) + 1.1 * ring;
        float bandLevel = h < 0.33 ? uBands.y : (h < 0.66 ? uBands.z : uBands.w);
        vec3 tone = uVariant == 1 ? ramp(0.25 + 0.6 * bandLevel + 0.2 * ring) : slot(fract(h * 3.0 + 0.125 * beat));
        if (uVariant == 1 && uRays > 0) {       // the LED floor shows what the lamps above it show
            vec4 lamp = vec4(0.0);
            float away = 9.0;
            for (int i = 0; i < uRays; i++) {
                vec4 at = rayAt(i, 0);
                float x = abs(at.x - 0.5 - cell.x / 16.0) + 0.05 * hash(vec2(i, cell.y));
                if (at.w < 0.5 && x < away) { away = x; lamp = vec4(rayAt(i, 2).rgb, at.z); }
            }
            tone = mix(tone, lamp.rgb * (0.25 + 1.2 * lamp.a), 0.75 * step(away, 0.5));
        }
        float pane = smoothstep(0.47, 0.42, max(abs(f.x), abs(f.y))), glow = 0.55 + 0.45 * exp(-4.0 * dot(f, f));
        float dots = uVariant == 1 ? smoothstep(0.32, 0.18, length(fract(w * 5.0) - 0.5)) : 1.0;
        c = (uP1 * 0.05 + tone * lit * glow * dots * (0.6 + 0.7 * (uVariant == 1 ? bandLevel : 0.5))) * pane * fog(s, 0.075) * 0.95;
        c += uAcc * 0.05 * (1.0 - pane) * fog(s, 0.1);
    } else c += uMain * 0.12 * exp(-7.0 * d.y);
    return c * (0.85 + 0.4 * uDensity) * (1.0 + 0.5 * HIT);
}
)";

static const char *kOilLights = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = 0.30 * uTime + 0.04 * uWall, press = 0.10 * (KICK + PULSE + 1.5 * HIT);
    // two glass plates with oil and coloured water between them
    vec2 g = p * (2.0 - press);
    g += 0.35 * vec2(fbm(1.3 * g + t), fbm(1.3 * g + vec2(4.0, -t))) - 0.17;
    float a = fbm(1.7 * g + 5.0 * uSeed + vec2(0.0, 0.3 * t)), b = fbm(2.3 * g - 0.2 * t + 9.0), bubbles = 1.0, rim = 0.0;
    for (int k = 0; k < 3; k++) {
        vec2 w = g * (2.2 + 1.6 * float(k)) + 0.25 * t * vec2(1.0, -0.6) + 7.0 * float(k), cell = floor(w), f = fract(w) - 0.5;
        float h = hash(cell), r = (0.14 + 0.28 * h) * (1.0 + 1.2 * press), d = length(f - 0.35 * (hash2(cell + 1.0) - 0.5) - 0.08 * vec2(sin(t * 3.0 + 9.0 * h), cos(t * 2.0 + 7.0 * h)));
        if (h < 0.35 + 0.4 * uDensity) { rim += smoothstep(0.05, 0.0, abs(d - r)) * 0.55; bubbles *= mix(0.45, 1.0, smoothstep(r - 0.03, r + 0.02, d)); }
    }
    vec3 one = uVariant == 1 ? mix(uMain, vec3(1.0), 0.35) : uMain, two = uVariant == 2 ? mix(uP1, uMain, 0.3) * 0.25 : uAcc;
    if (uVariant == 2) one *= 0.5;
    if (uVariant == 1) two = mix(two, vec3(1.0), 0.25);
    vec3 c = mix(one, two, smoothstep(0.42, 0.56, a)) * (0.35 + 0.75 * b);
    c = mix(c, mix(uP1, uP3, 0.5) * 0.8, smoothstep(0.55, 0.62, b) * 0.8) * mix(1.0, bubbles, 0.8);
    c += mix(one, vec3(1.0), 0.4) * rim * 0.5;
    c *= smoothstep(0.72, 0.42, length(q * vec2(0.62, 1.0)));   // round light of the projector
    return c * (0.6 + 0.35 * uDensity) * (1.0 + 0.4 * HIT + 0.3 * VOCAL);
}
)";

/*****************************************************************************
 * 4.7 Music made visible
 *****************************************************************************/

static const char *kSpectrum = R"(
float level(float x) {          // four bands become a smooth curve
    float v = x < 0.33 ? mix(uBands.x, uBands.y, x / 0.33) : (x < 0.66 ? mix(uBands.y, uBands.z, (x - 0.33) / 0.33) : mix(uBands.z, uBands.w, (x - 0.66) / 0.34));
    float drums = x < 0.2 ? 0.4 * KICK : (x > 0.8 ? 0.35 * HAT : (x > 0.4 && x < 0.6 ? 0.3 * SNARE : 0.0));
    return clamp((0.12 + v) * (0.55 + 0.75 * noise(vec2(23.0 * x, 3.5 * uWall))) + drums, 0.0, 1.0);
}
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    vec3 c = uP1 * 0.03;
    if (uVariant == 1) {
        float a = atan(p.x, p.y) / PI, n = 40.0, r = length(p), col = floor(abs(a) * n), v = level((col + 0.5) / n), R = 0.17 + 0.02 * PULSE;
        float bar = smoothstep(0.40, 0.32, abs(fract(abs(a) * n) - 0.5)) * step(R, r) * smoothstep(R + 0.24 * v + 0.004, R + 0.24 * v, r);
        c += mix(uMain, uAcc, v) * bar * 0.9 + uAcc * 0.5 * glowLine(r - R + 0.012, 0.003);
    } else {
        float n = 32.0, x = (p.x + 0.8) / 1.6, col = floor(x * n), at = (col + 0.5) / n, v = level(uVariant == 2 ? abs(2.0 * at - 1.0) : at);
        float y = uVariant == 2 ? abs(p.y) * 1.5 : p.y + 0.36, top = 0.68 * v, block = step(0.22, fract(y * 34.0));
        float bar = smoothstep(0.42, 0.36, abs(fract(x * n) - 0.5)) * step(0.0, x) * step(x, 1.0);
        c += mix(uMain, uAcc, smoothstep(0.2, 0.65, y)) * bar * step(0.0, y) * smoothstep(top + 0.004, top, y) * block * 0.9;
        c += uAcc * bar * glowLine(y - top - 0.02, 0.004) * step(0.0, y);
    }
    return c * (0.9 + 0.3 * uDensity) * (1.0 + 0.4 * HIT);
}
)";

static const char *kWaveform = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    vec3 c = uP1 * 0.025;
    if (uVariant == 2) {        // the song as a ring: now is at the top
        float a = atan(p.x, p.y) / TAU, r = length(p);
        vec4 v = wave((a < 0.0 ? a * 32.0 : a * 64.0));
        float R = 0.24, kick = exp(-5.0 * fract(uSong.w + (a < 0.0 ? a * 32.0 : a * 64.0))), h = (0.02 + 0.15 * v.w) * (0.35 + 0.65 * kick), d = abs(r - R);
        c += mix(uMain, uAcc, v.z) * smoothstep(h + 0.003, h - 0.003, d) * (0.35 + 0.5 * v.x) * (a < 0.0 ? 0.35 : 1.0);
        c += uAcc * glowLine(p.x, 0.003) * step(0.0, p.y) * step(abs(r - R), 0.19) * (0.7 + KICK);
        c += mix(uMain, vec3(1.0), 0.3) * 0.5 * exp(-30.0 * r) * (0.5 + 2.0 * KICK);
        return c * (1.0 + 0.4 * HIT);
    }
    // the playhead stands a little left of the middle, the song runs through it
    float x = p.x + 0.28, beats = x * 26.0;
    vec4 v = wave(beats);
    float fine = 0.75 + 0.35 * noise(vec2(9.0 * (beats + uSong.w), 3.0)), kick = exp(-5.0 * fract(uSong.w + beats));
    float y = abs(p.y), done = beats < 0.0 ? 0.32 : 1.0;
    float low = 0.34 * v.x * (0.45 + 0.55 * kick) * fine, mid = 0.25 * v.y * fine, high = 0.13 * v.z * fine, all = 0.36 * v.w * (0.55 + 0.45 * kick) * fine;
    if (uVariant == 1) {        // three bands on top of each other, like a player
        c += uP1 * 0.9 * smoothstep(low + 0.003, low - 0.003, y) * done;
        c = mix(c, uMain * done, smoothstep(mid + 0.003, mid - 0.003, y) * 0.85);
        c = mix(c, mix(uAcc, vec3(1.0), 0.4) * done, smoothstep(high + 0.003, high - 0.003, y) * 0.9);
    } else {
        c += mix(uMain, uAcc, smoothstep(0.1, 0.36, all)) * smoothstep(all + 0.004, all - 0.02, y) * done * (0.30 + 0.6 * smoothstep(0.0, all, y));
        c += uAcc * glowLine(y - all, 0.0028) * done * 0.8;
    }
    // bars as thin marks
    float bar = fract((uSong.w + beats) / float(uBpb));
    c += uP1 * 0.35 * smoothstep(0.012, 0.0, min(bar, 1.0 - bar)) * step(0.36, y) * step(y, 0.40);
    c += mix(uAcc, vec3(1.0), 0.5) * (glowLine(x, 0.0022) + 0.12 * glowLine(x, 0.03)) * step(y, 0.42) * (0.75 + 0.8 * KICK);
    return c * (0.9 + 0.3 * uDensity) * (1.0 + 0.4 * HIT);
}
)";

static const char *kRidgeline = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    vec3 c = vec3(0.0);
    float cover = -9.0, rows = 26.0, roll = uHasWave == 1 ? fract(uSong.w) : 0.0;
    // from the front to the back: a ridge hides what is behind it
    for (int i = 0; i < 26; i++) {
        float k = float(i) - roll, depth = clamp(k / rows, 0.0, 1.0), wide = uVariant == 2 ? mix(1.15, 0.45, depth) : 1.0;
        float x = p.x / (0.62 * wide), base = -0.36 + (uVariant == 2 ? 0.62 * pow(depth, 0.72) : 0.70 * depth);
        vec4 b = uHasWave == 1 ? wave(14.0 - k - roll * 0.0) : past(0.030 * k);
        float id = uHasWave == 1 ? floor(uSong.w) - float(i) : float(i) * 3.7;
        float shape = b.x * exp(-9.0 * sq(x + 0.18)) + b.y * exp(-26.0 * sq(x - 0.12 - 0.1 * sin(id))) + 0.8 * b.z * exp(-40.0 * sq(x - 0.42));
        float rough = fbm(vec2(9.0 * x, 1.7 * id + 5.0 * uSeed));
        float y = base + wide * (0.20 * shape * (0.35 + 1.1 * rough) + 0.012 * rough) * smoothstep(1.0, 0.55, abs(x)) * (1.0 + 0.4 * PULSE * step(k, 2.0));
        if (abs(x) < 1.0 && p.y > cover) {
            float d = p.y - y;
            vec3 tone = uVariant == 1 ? mix(uMain, uAcc, depth) : mix(uMain, vec3(1.0), 0.65);
            c += tone * glowLine(d, 0.0022) * (1.0 - 0.6 * depth) * smoothstep(1.0, 0.85, abs(x)) * step(cover, p.y);
        }
        cover = max(cover, abs(x) < 1.0 ? y : -9.0);
    }
    return c * (0.75 + 0.4 * uDensity) * (1.0 + 0.6 * HIT + 0.4 * VOCAL);
}
)";

static const char *kPadGrid = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    vec3 c = uP1 * 0.02;
    if (uVariant == 1) {        // a sequencer: 16 steps, four drums
        vec2 g = (p + vec2(0.76, 0.30)) * vec2(16.0 / 1.52, 4.0 / 0.60), cell = floor(g), f = fract(g) - 0.5;
        if (cell.x < 0.0 || cell.x > 15.0 || cell.y < 0.0 || cell.y > 3.0) return c;
        float step16 = floor(mod(uBeat, 4.0) * 4.0), row = cell.y;
        float hits = row < 0.5 ? step(mod(cell.x, 4.0), 0.5) : (row < 1.5 ? step(mod(cell.x + 4.0, 8.0), 0.5) : (row < 2.5 ? step(0.5, mod(cell.x, 2.0)) : step(0.75, hash(vec2(cell.x, 3.0 + uSeed)))));
        float level = row < 0.5 ? KICK : (row < 1.5 ? SNARE : (row < 2.5 ? HAT : PERC));
        float now = step(abs(cell.x - step16), 0.5), pad = smoothstep(0.44, 0.38, max(abs(f.x), abs(f.y)));
        vec3 tone = row < 0.5 ? uMain : (row < 1.5 ? uAcc : (row < 2.5 ? mix(uP1, uP3, 0.4) : mix(uAcc, vec3(1.0), 0.5)));
        return c + tone * pad * (0.07 + 0.30 * hits + now * (0.25 + 1.1 * level * hits));
    }
    vec2 n = vec2(4.0), g = (p + 0.44) / 0.88 * n, cell = floor(g), f = fract(g) - 0.5;
    if (uVariant == 2) { n = vec2(7.0, 4.0); g = (p + vec2(0.80, 0.45)) / vec2(1.60, 0.90) * n; cell = floor(g); f = fract(g) - 0.5; }
    if (any(lessThan(cell, vec2(0.0))) || any(greaterThanEqual(cell, n))) return c;
    float h = hash(cell + 5.0 * uSeed), part = h * 4.0;
    float level = part < 1.2 ? KICK : (part < 2.2 ? SNARE : (part < 3.3 ? HAT : PERC)), bandLevel = part < 1.2 ? uBands.y : (part < 2.2 ? uBands.z : uBands.w);
    vec3 tone = part < 1.2 ? uMain : (part < 2.2 ? uAcc : (part < 3.3 ? mix(uP1, uMain, 0.5) : mix(uAcc, vec3(1.0), 0.5)));
    float d = uVariant == 2 ? length(f) - 0.36 : length(max(abs(f) - 0.31, 0.0)) - 0.08, lit = 0.07 + 0.15 * bandLevel + 1.0 * level * step(0.35, hash(cell + floor(uBeat))) + 0.25 * step(abs(cell.x - floor(mod(uBeat, n.x))), 0.1) * exp(-3.0 * fract(uBeat));
    c += tone * (smoothstep(0.02, -0.02, d) * lit * (0.7 + 0.5 * exp(-6.0 * dot(f, f))) + 0.35 * glowLine(d, 0.02) * (0.3 + lit));
    return c * (0.95 + 0.3 * uDensity) * (1.0 + 0.4 * HIT);
}
)";

static const char *kPianoRoll = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    vec3 c = uP1 * 0.03 * (0.7 + 0.6 * fbm(3.0 * p));
    // lines of the keys
    float key = fract((uVariant == 0 ? p.y : p.x) * 22.0);
    c += uP1 * 0.06 * smoothstep(0.06, 0.0, min(key, 1.0 - key));
    for (int i = 0; i < uNotes; i++) {
        vec4 n = note(i);       // start in beats from now, length, height, strength
        float across = uVariant == 0 ? 0.72 * (n.z - 0.5) : 1.35 * (n.z - 0.5), a, b;
        vec2 o;
        if (uVariant == 0) { a = n.x * 0.16 - 0.30; b = (n.x + max(n.y, 0.2)) * 0.16 - 0.30; o = vec2(p.x, p.y - across); }
        else { float s = uVariant == 1 ? 1.0 : -1.0; a = n.x * 0.12 * s - 0.24 * s; b = (n.x + max(n.y, 0.2)) * 0.12 * s - 0.24 * s; o = vec2(p.y, p.x - across); }
        float lo = min(a, b) + 0.004, hi = max(a, b) - 0.004, d = max(max(lo - o.x, o.x - hi), abs(o.y) - 0.013), sounding = step(n.x, 0.0) * step(0.0, n.x + max(n.y, 0.2));
        vec3 tone = mix(uMain, mix(uAcc, vec3(1.0), 0.35), n.z);
        float past1 = n.x + n.y < 0.0 ? 0.30 : 1.0;
        c += tone * (smoothstep(0.003, -0.002, d) * (0.35 + 0.35 * n.w + 0.9 * sounding) + 0.30 * glowLine(max(d, 0.0), 0.012) * (0.25 + 1.6 * sounding)) * past1;
    }
    float x = uVariant == 0 ? p.x + 0.30 : (uVariant == 1 ? p.y + 0.24 : p.y - 0.24);
    c += uAcc * 0.5 * glowLine(x, 0.002) * (0.6 + 0.7 * PULSE);
    return c * (0.95 + 0.3 * uDensity) * (1.0 + 0.5 * HIT);
}
)";

static const char *kStemOrbs = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = uTime + 0.1 * uWall;
    vec3 c = uP1 * 0.03;
    for (int i = 0; i < 4; i++) {
        float k = float(i), level = i == 0 ? uStems.x : (i == 1 ? uStems.y : (i == 2 ? uStems.z : uStems.w));
        float pulse = i == 0 ? 0.6 * KICK + 0.4 * SNARE : (i == 2 ? VOCAL : 0.0);
        vec3 tone = i == 0 ? uAcc : (i == 1 ? uMain : (i == 2 ? mix(uAcc, vec3(1.0), 0.55) : mix(uP1, uP3, 0.4)));
        if (uVariant == 1) {    // four rings in one another
            float r = length(p), a = atan(p.y, p.x), R = 0.10 + 0.088 * k + 0.03 * level;
            float wobble = 0.018 * level * sin((4.0 + 3.0 * k) * a + t * (1.0 + 0.5 * k)) + 0.012 * pulse;
            c += tone * (glowLine(r - R - wobble, 0.004 + 0.010 * level) * (0.35 + 0.9 * level) + 0.10 * glowLine(r - R - wobble, 0.04) * level);
        } else if (uVariant == 2) { // four fields of colour
            vec2 at = vec2(i % 2 == 0 ? -0.42 : 0.42, i < 2 ? 0.22 : -0.22) + 0.05 * vec2(sin(0.4 * t + k), cos(0.3 * t + 2.0 * k));
            float d = length((p - at) * vec2(0.75, 1.1)) + 0.10 * (fbm(3.0 * p + k + 0.1 * t) - 0.5);
            c += tone * smoothstep(0.42 * (0.55 + 0.7 * level + 0.3 * pulse), 0.0, d) * (0.15 + 0.75 * level);
        } else {                // four spheres that breathe
            vec2 at = vec2((k - 1.5) * 0.36, 0.04 * sin(0.7 * t + 1.7 * k) + (i == 3 ? 0.12 * (uHook.x - 0.5) * uHook.y : 0.0));
            float R = 0.075 + 0.075 * level + 0.03 * pulse, d = length(p - at);
            vec3 n = vec3((p - at) / R, sqrt(max(0.0, 1.0 - d * d / (R * R))));
            float light = 0.18 + 0.75 * max(0.0, dot(n, normalize(vec3(-0.4, 0.6, 0.7)))) + 0.7 * pow(1.0 - n.z, 3.0);
            c += tone * (smoothstep(R, R - 0.004, d) * light * (0.45 + 0.8 * level) + 0.35 * exp(-10.0 * max(0.0, d - R)) * (0.25 + level + pulse));
            c += tone * 0.16 * exp(-60.0 * sq(p.y + 0.27)) * exp(-22.0 * sq(p.x - at.x)) * (0.4 + level);
        }
    }
    return c * (0.9 + 0.3 * uDensity) * (1.0 + 0.4 * HIT);
}
)";

static const char *kOscilloscope = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = 0.35 * uTime + 0.05 * uWall, size = (0.24 + 0.12 * uSong.y) * (1.0 + 0.12 * PULSE + 0.2 * HIT);
    float pick = floor(uBeats / (8.0 * float(uBpb))) + floor(9.0 * uSeed), fa = 1.0 + mod(pick, 3.0), fb = 2.0 + mod(pick + 1.0, 3.0);
    if (abs(fa - fb) < 0.5) fb += 1.0;
    float d = 1e3, along = 0.0;
    vec2 before = vec2(0.0);
    for (int i = 0; i <= 150; i++) {
        float a = TAU * float(i) / 150.0, wob = 0.06 * uBands.w * sin(13.0 * a + 9.0 * t) + 0.12 * uBands.z * sin(5.0 * a - 5.0 * t) + 0.10 * RUMBLE;
        vec3 v = vec3(1.5 * sin(fa * a + t), sin(fb * a + 0.7 * t), cos((fa + fb) * 0.5 * a)) * (1.0 + wob);
        if (uVariant == 2) { v.xz = rot(0.5 * t) * v.xz; v.xy *= 1.4 / (2.4 - 0.7 * v.z); }
        vec2 at = size * v.xy;
        if (i > 0) { float e = segment(p, before, at); if (e < d) { d = e; along = float(i) / 150.0; } }
        before = at;
    }
    float beam = 0.55 + 0.45 * pow(fract(along - 0.5 * uBeat), 2.0);
    vec3 tone = uVariant == 1 ? slot(along) : mix(uMain, vec3(1.0), 0.2);
    vec3 c = tone * (glowLine(d, 0.0028) * 1.2 + 0.12 * glowLine(d, 0.025)) * beam;
    c += uP1 * 0.05 * max(gridLine(p * 8.0, 0.012), 0.0);
    return c * (0.85 + 0.4 * uDensity);
}
)";

/*****************************************************************************
 * 4.8 Room and rig
 *****************************************************************************/

static const char *kRigEcho = R"(
/** A place in the room as the audience sees it: xy on the picture, z = size at that distance. */
vec3 seen(vec3 r) {             // x left to right, y audience to back, z floor to ceiling
    float k = 1.0 / (0.95 + 0.40 * max(r.y, -0.6));
    if (uVariant == 1) k = 1.0 / (0.95 + 0.16 * max(r.y, -0.9));
    return vec3((r.x - 0.5) * 1.55 * k, (r.z - 0.42) * 0.72 * k, k);
}
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / (1.0 + 0.35 * (uCam2.y - 1.0)) - vec2(0.10 * sin(uCam.x), -0.05);
    float t = uTime + 0.1 * uWall, haze = 0.45 + 0.9 * fbm(vec2(2.5 * p.x + 0.10 * t, 3.0 * p.y - 0.04 * t));
    vec3 c = uFloor * 0.012;
    vec2 back0 = seen(vec3(0.0, 1.0, 0.0)).xy, back1 = seen(vec3(1.0, 1.0, 1.0)).xy;
    float line = back0.y;
    if (uVariant != 2) {        // back wall, floor and the edges between them
        vec2 e = max(back0 - p, p - back1);
        float wall = max(e.x, e.y);
        c += uP1 * (0.006 * smoothstep(0.01, 0.0, wall) * (0.6 + 0.6 * haze) + 0.16 * glowLine(wall, 0.0022));
        for (int i = 0; i < 4; i++) {
            vec2 corner = vec2(i % 2, i / 2);
            c += uP1 * 0.10 * glowLine(segment(p, seen(vec3(corner.x, 1.0, corner.y)).xy, seen(vec3(corner.x, -0.5, corner.y)).xy), 0.0022);
        }
        if (p.y < line) {
            float k = -p.y / (0.42 * 0.72), y = (1.0 / max(k, 0.01) - 0.95) / 0.40;
            c += uP1 * 0.07 * gridLine(vec2(p.x / k * 6.0, y * 7.0 + 0.25 * TRAVEL), 0.02) * smoothstep(0.0, 0.06, line - p.y);
        }
    }
    float any = 0.0;
    for (int i = 0; i < uRays; i++) {
        vec4 at = rayAt(i, 0), dir = rayAt(i, 1), col = rayAt(i, 2);
        if (at.z < 0.015) continue;
        vec3 from = vec3(at.x, dir.w, at.y), lamp = seen(from);
        float level = at.z, d = length(p - lamp.xy);
        any += level;
        if (at.w > 0.5) {       // a moving head: its real beam through the room
            float len = 1.5;
            if (dir.y < -0.01) len = min(len, (from.y + 0.45) / -dir.y);     // it ends before our eyes
            if (dir.y > 0.01) len = min(len, (1.0 - from.y) / dir.y + 0.02);  // or at the back wall
            if (dir.z < -0.01) len = min(len, from.z / -dir.z);
            vec3 end = seen(from + dir.xyz * max(len, 0.05));
            vec2 ab = end.xy - lamp.xy;
            float x = clamp(dot(p - lamp.xy, ab) / max(dot(ab, ab), 1e-5), 0.0, 1.0), side = length(p - lamp.xy - ab * x);
            float wide = mix(0.005 * lamp.z, (0.012 + 0.055 * len) * end.z, x) * 0.75, toUs = max(-dir.y, 0.0);
            c += col.rgb * level * (exp(-sq(side / wide)) * mix(1.0, 0.30, x) * haze * 1.3 + (0.7 + 1.6 * toUs * toUs) * glowLine(d, 0.010 + 0.022 * toUs));
            // where it lands
            if (uVariant != 2 && toUs < 0.3) c += col.rgb * level * 0.55 * exp(-sq(length((p - end.xy) * vec2(1.0, 2.2)) / (0.075 * end.z)));
        } else {                // all other lamps glow and wash down
            vec2 o = p - lamp.xy;
            float down = max(-o.y, 0.0), cone = exp(-sq(o.x / (0.02 + 0.36 * down))) * smoothstep(0.0, 0.03, down) * exp(-3.4 * down);
            c += col.rgb * level * (0.75 * glowLine(d, 0.011 * lamp.z) + 0.10 * exp(-8.0 * d) * haze + (from.z > 0.45 ? 0.16 * cone * haze : 0.0));
        }
    }
    // hardly any lamp on: the room keeps the colours of the show
    c += (uMain * 0.16 * exp(-3.0 * length(p - vec2(0.0, 0.25))) + uAcc * 0.05 * exp(-7.0 * abs(p.y - line))) * haze * exp(-1.2 * any) * (1.0 + PULSE);
    c += uAcc * 0.25 * HIT * exp(-5.0 * length(p));
    return c * (1.0 + 0.3 * uDensity);
}
)";

static const char *kBeamCathedral = R"(
vec3 scene(vec2 q) {
    vec2 p = (q - uCam2.zw) / uCam2.y;
    p.y -= 0.20 * uCam.w;
    float t = uTime + 0.1 * uWall, haze = (0.35 + 1.0 * fbm(vec2(2.0 * p.x + 0.06 * t, 2.4 * p.y - 0.05 * t) + 4.0 * uSeed)) * (1.0 + 0.45 * uHaze), close = 1.0 - 0.6 * uTension + 0.5 * HIT;
    vec3 c = uP1 * 0.035 * haze;
    if (uVariant == 0) {        // arches one behind the other
        for (int k = 0; k < 6; k++) {
            float z = fract((float(k) + fract(0.25 * TRAVEL)) / 6.0), s = 0.30 + 1.5 * z * z;
            vec2 e = p - vec2(0.0, -0.10);
            e /= s;
            float ax = abs(e.x), arch;
            if (e.y < 0.05) arch = abs(ax - 0.42); else arch = abs(length(vec2(ax + 0.30, e.y - 0.05)) - 0.72);
            float lit = 0.55 + 0.45 * sin(0.25 * TAU * uBeat / float(uBpb) + float(k));
            c += mix(uMain, uAcc, z) * (glowLine(arch, 0.006) * 0.8 + 0.18 * glowLine(arch, 0.05) * haze) * sin(PI * z) * lit * step(e.y, 0.70);
        }
    } else {
        int n = uVariant == 1 ? 13 : 7;
        for (int i = 0; i < n; i++) {
            float k = float(i) - float(n - 1) * 0.5, h = hash(vec2(i, 3.0 + uSeed));
            vec2 o = uVariant == 1 ? vec2(0.0, -0.62) : vec2(k * 0.26, -0.55);
            float a = uVariant == 1 ? k * 0.15 * close + 0.04 * sin(0.2 * t) : 0.45 * sin(0.17 * t * uFlow + 2.4 * k) * close;
            vec2 d = vec2(sin(a), cos(a)), e = p - o;
            float along = dot(e, d), side = abs(dot(e, vec2(d.y, -d.x))), wide = 0.010 + 0.035 * along;
            vec3 tone = uRays > 0 ? mix(mix(uMain, uAcc, h), rayAt(i % uRays, 2).rgb * (0.3 + rayAt(i % uRays, 0).z), 0.5) : mix(uMain, uAcc, h);
            c += tone * exp(-sq(side / wide)) * step(0.0, along) * exp(-0.9 * along) * haze * (0.55 + 0.35 * PULSE + 0.4 * VOCAL);
        }
    }
    c += uAcc * 0.20 * exp(-8.0 * length(p - vec2(0.0, -0.1))) * (0.5 + SWELL) + vec3(0.5) * dust(p, t, 20.0, 0.15) * haze;
    return c * (0.9 + 0.4 * uDensity) * (1.0 + 0.4 * HIT);
}
)";

/*****************************************************************************
 * 4.9 Typography and graphics
 *****************************************************************************/

static const char *kTypo = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = uTime + 0.1 * uWall;
    vec3 c = mix(uP1 * 0.16, uFloor * 0.02, length(q)) * (0.6 + 0.7 * fbm(2.0 * p + 0.06 * t));
    if (uVariant == 0) {        // a wall of the line, row under row
        float rowH = 0.17, row = floor(p.y / rowH + 0.5);
        vec2 e = vec2(p.x + (mod(row, 2.0) * 2.0 - 1.0) * (0.05 * t + 0.04 * PUMP), p.y - row * rowH);
        float w = max(uWordArea.x * 0.12, 0.2) + 0.12;
        e.x = mod(e.x + 0.5 * w + 0.37 * row, w) - 0.5 * w;
        float v = words(e, 0.12);
        c += (abs(row) < 0.5 ? mix(uAcc, vec3(1.0), 0.3) * (0.8 + 0.5 * PULSE) : uMain * (0.16 + 0.10 * hash(vec2(row, floor(uBeat))))) * v;
    } else if (uVariant == 1) { // clouds of the word in depth
        for (int k = 0; k < 7; k++) {
            float z = fract(float(k) / 7.0 + 0.03 * TRAVEL + 0.01 * t), s = 0.05 + 0.34 * z * z, h = hash(vec2(k, 2.0 + uSeed));
            vec2 at = vec2(1.2 * (h - 0.5), 0.75 * (hash(vec2(k, 5.0)) - 0.5)) * (0.5 + z);
            c += mix(uMain, uAcc, h) * words(p - at, s) * sin(PI * z) * 0.75;
        }
    } else {                    // one big line
        vec2 e = p;
        e.y += 0.012 * sin(9.0 * e.x + 3.0 * t) * SWELL;
        float fit = min(0.42, 1.45 / max(uWordArea.x, 0.1)), v = words(e, fit * (1.0 + 0.08 * PUMP)), shade = words(e - vec2(0.012, -0.012), fit * (1.0 + 0.08 * PUMP));
        c += uP3 * 0.5 * shade * (1.0 - v) + mix(uMain, mix(uAcc, vec3(1.0), 0.4), 0.5 + 0.5 * PULSE) * v;
    }
    return c * (1.0 + 0.3 * HIT);
}
)";

static const char *kLogo = R"(
vec3 scene(vec2 q) {
    vec2 p = FLAT(q);
    float t = uTime + 0.15 * uWall, fit = min(0.40, 1.1 / max(uWordArea.x, 0.1)) * (1.0 + 0.05 * PUMP);
    vec3 c = mix(uP1 * 0.10, uFloor * 0.015, length(q)) * (0.7 + 0.6 * fbm(2.0 * p + 0.05 * t));
    float v = words(p, fit), e = 0.004, dx = words(p + vec2(e, 0.0), fit) - words(p - vec2(e, 0.0), fit), dy = words(p + vec2(0.0, e), fit) - words(p - vec2(0.0, e), fit);
    float edge = clamp(length(vec2(dx, dy)), 0.0, 1.0), pass = exp(-24.0 * sq(p.x - 1.8 * fract(0.05 * t) + 0.9));
    if (uVariant == 0) {        // draws itself line by line over a phrase, then the light passes over it
        float drawn = 1.15 * uBeats / (8.0 * float(uBpb)), order = 0.7 * (p.x / (fit * max(uWordArea.x, 0.1)) + 0.5) + 0.3 * noise(7.0 * p);
        float there = smoothstep(order - 0.01, order + 0.01, drawn), pen = exp(-900.0 * sq(order - drawn)) * step(drawn, 1.1);
        c += uMain * edge * there * (0.9 + 0.6 * PULSE) + mix(uAcc, vec3(1.0), 0.5) * pen * (1.6 * edge + 0.15 * v);
        c += mix(uP1, uAcc, 0.5) * v * smoothstep(1.0, 1.6, drawn) * (0.16 + 0.8 * pass);
    }
    else if (uVariant == 1) {
        vec2 g = p * 90.0, cell = floor(g);
        // comes together out of particles, and hits blow it apart for a moment
        float apart = 0.55 * sq(1.0 - clamp(uBeats / (2.0 * float(uBpb)), 0.0, 1.0)) + 0.14 * HIT + 0.02 * PULSE;
        vec2 way = hash2(cell) - 0.5;
        float lit = words((cell + 0.5) / 90.0 + apart * (way + 0.4 * vec2(sin(t + 9.0 * way.x), cos(t + 9.0 * way.y))), fit);
        c += mix(uMain, uAcc, hash(cell)) * lit * smoothstep(0.42, 0.20, length(fract(g) - 0.5)) * (0.6 + 0.5 * sin(2.0 * t + 40.0 * hash(cell)) + SHIMMER);
    } else {
        vec3 n = normalize(vec3(-dx, -dy, 0.6));
        float sky = 0.5 + 0.5 * sin(6.0 * (p.y + 0.4 * n.y) + 2.0 * n.x + 0.6 * t);
        c = mix(c, mix(uP1 * 0.3, mix(uMain, vec3(1.0), 0.5), sky) + uAcc * pass + uAcc * edge * 0.5, v);
    }
    return c * (1.0 + 0.5 * HIT);
}
)";

static const char *kPoster = R"(
vec3 scene(vec2 q) {
    vec2 p = q / uCam2.y;
    float t = uTime, push = 0.02 * PUMP;
    vec3 c;
    if (uVariant == 0) {        // Swiss grid
        c = uP1 * 0.10;
        vec2 o = p - vec2(0.38 + push, 0.12);
        c = mix(c, uMain * 0.75, smoothstep(0.302, 0.298, length(o)));
        c = mix(c, uAcc * 0.8, step(abs(p.x + 0.72), 0.02 + push) * step(-0.38, p.y));
        c = mix(c, uP1 * 0.4, step(abs(p.y + 0.38), 0.004));
    } else if (uVariant == 1) { // heavy blocks
        c = uMain * 0.10;
        c = mix(c, uMain * 0.60, step(p.x, -0.12 + 0.05 * sin(0.25 * TAU * floor(uBeat) / 4.0) + push) * step(-0.12, p.y));
        c = mix(c, uAcc * 0.75, step(0.42 - push, p.x) * step(p.y, 0.02));
        c = mix(c, uP1 * 0.05, step(abs(p.y - 0.30), 0.02));
    } else {                    // rays of an old print
        float a = atan(p.y + 0.35, p.x) + 0.02 * t, ray = smoothstep(-0.2, 0.2, sin(9.0 * a));
        c = mix(uP1 * 0.35, uMain * 0.50, ray) * (0.7 + 0.4 * vUv.y);
        c = mix(c, uAcc * 0.8, smoothstep(0.205, 0.20, length(p - vec2(0.0, 0.10)) - push));
        c *= 0.88 + 0.24 * noise(q * 300.0);
    }
    float fit = min(0.20, 1.25 / max(uWordArea.x, 0.1)), v = words(p - vec2(0.0, -0.24), fit);
    c = mix(c, uFloor * 0.02, 0.55 * uWordArea.y * smoothstep(0.02, 0.0, abs(p.y + 0.24) - 0.6 * fit));
    return mix(c, mix(vec3(1.0), uAcc, 0.15) * 0.9, v) * (1.0 + 0.3 * HIT);
}
)";

QByteArray visualSceneSource(int family)
{
    const char *body = kVoid;
    switch (family)
    {
    case SceneVoid: body = kVoid; break;
    case SceneTunnel: body = kTunnel; break;
    case SceneGeometry: body = kGeometry; break;
    case SceneLattice: body = kLattice; break;
    case SceneParticles: body = kParticles; break;
    case SceneFluid: body = kFluid; break;
    case SceneCosmos: body = kCosmos; break;
    case SceneKaleido: body = kKaleido; break;
    case SceneFractal: body = kFractal; break;
    case SceneLiquid: body = kLiquid; break;
    case SceneOrganic: body = kOrganic; break;
    case SceneGlitch: body = kGlitch; break;
    case SceneSpectrum: body = kSpectrum; break;
    case SceneRigEcho: body = kRigEcho; break;
    case SceneTypo: body = kTypo; break;
    case SceneBokeh: body = kBokeh; break;
    case SceneEmbers: body = kEmbers; break;
    case SceneRain: body = kRain; break;
    case SceneUnderwater: body = kUnderwater; break;
    case SceneHorizon: body = kHorizon; break;
    case SceneMonolith: body = kMonolith; break;
    case SceneCubeField: body = kCubeField; break;
    case SceneCrystal: body = kCrystal; break;
    case SceneVoronoi: body = kVoronoi; break;
    case SceneCircuit: body = kCircuit; break;
    case SceneOrbitals: body = kOrbitals; break;
    case SceneSpiral: body = kSpiral; break;
    case SceneWarp: body = kWarp; break;
    case SceneCityFly: body = kCityFly; break;
    case SceneCanyon: body = kCanyon; break;
    case SceneFireworks: body = kFireworks; break;
    case SceneLightningArc: body = kLightningArc; break;
    case ScenePlasma: body = kPlasma; break;
    case SceneFire: body = kFire; break;
    case SceneDiscoBall: body = kDiscoBall; break;
    case SceneLaserSim: body = kLaserSim; break;
    case SceneAscii: body = kAscii; break;
    case SceneDataStream: body = kDataStream; break;
    case SceneSynthwave: body = kSynthwave; break;
    case SceneDanceFloor: body = kDanceFloor; break;
    case SceneOilLights: body = kOilLights; break;
    case SceneWaveform: body = kWaveform; break;
    case SceneRidgeline: body = kRidgeline; break;
    case ScenePadGrid: body = kPadGrid; break;
    case ScenePianoRoll: body = kPianoRoll; break;
    case SceneStemOrbs: body = kStemOrbs; break;
    case SceneOscilloscope: body = kOscilloscope; break;
    case SceneBeamCathedral: body = kBeamCathedral; break;
    case SceneLogo: body = kLogo; break;
    case ScenePoster: body = kPoster; break;
    default: break;
    }
    return QByteArray(kSceneHead) + kToolbox + kSceneTools + kFlat + body + kSceneMain;
}

const char *visualToolbox()
{
    return kToolbox;
}
