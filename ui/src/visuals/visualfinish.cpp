/*
  Q Light Controller Plus
  visualfinish.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualfinish.h"

#include "mmvisual.h"
#include "visualscenes.h"

using namespace MusicMode;

/** The numbers of the enums in mmvisual.h, for the shader. */
static QByteArray names()
{
    QByteArray s;
    auto define = [&s](const QByteArray &prefix, const QString &name, int value)
    {
        s += "#define " + prefix + name.toLatin1() + " " + QByteArray::number(value) + "\n";
    };
    for (int i = 0; i < VisualEffectCount; i++)
        define("FX_", visualEffectName(i), i);
    for (int i = 0; i < VisualTransitionCount; i++)
        define("T_", visualTransitionName(i), i);
    for (int i = 0; i < AccentHookCount; i++)
        define("H_", accentHookName(i), i);
    for (int i = 0; i < CompositionCount; i++)
        define("C_", compositionName(i), i);
    return s;
}

static const char *kHead = R"(#version 330 core
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uA, uB, uTrail, uLogo;
uniform float uLogoAspect;  // 0 = none
uniform vec3 uBack;         // tone of the cover behind everything
uniform sampler2DArray uPast;
uniform vec4 uWeights;      // black, idle, show, punt
uniform int uTransition, uFromBlack, uComposition, uPastAt, uBpb, uStrict;
uniform float uMix, uAspect, uTime, uWall, uBeat, uBar, uSeed, uShock, uShake, uWarm, uUnder, uSnap, uShimmer, uScatter, uMelody, uHookPlace,
              uFocus, uFlow, uLow, uVocal, uSpeed, uSide, uScale, uHit, uStripes, uStripeArea, uWaveWay, uLevel;
uniform vec2 uDj, uPixel;
uniform float uFx[40];
uniform float uHook[15];
uniform vec3 uP1, uP2, uP3, uAcc, uFloor, uMain, uIdle1, uIdle2;
)";

static const char *kBody = R"(
/** The old and the new world, before anything else happens to them. */
vec3 oldOne(vec2 uv, float lod) { return uFromBlack == 1 ? vec3(0.0) : textureLod(uA, uv, lod).rgb; }
vec3 newOne(vec2 uv, float lod) {
    vec3 c = textureLod(uB, uv, lod).rgb;
    if (uStripes >= 1.0) return c;
    // the pattern guard (20.2): regular lines lose contrast against their surroundings, first at the border
    vec2 p = (uv - 0.5) * vec2(uAspect, 1.0);
    return mix(textureLod(uB, uv, max(lod, 5.0)).rgb, c, uStripes * mix(1.0, smoothstep(1.15, 0.35, length(p)), 1.0 - uStripeArea));
}

vec2 toMiddle(vec2 uv) { return (uv - 0.5) * vec2(uAspect, 1.0); }
vec2 fromMiddle(vec2 p) { return p / vec2(uAspect, 1.0) + 0.5; }

/** Catalog 8: from the old world to the new one. */
vec3 worlds(vec2 uv, float lod) {
    float t = uMix;
    if (t >= 1.0) return newOne(uv, lod);
    vec2 p = toMiddle(uv);
    float s = smoothstep(0.0, 1.0, t);
    // while two songs overlap the screens on one side keep the old world (DECK_SPLIT)
    if (uSide != 0.0) return mix(oldOne(uv, lod), newOne(uv, lod), smoothstep(0.35, 0.65, t + 0.35 * uSide));
    // two halves: the old world on the left, the new one on the right, the border moves with the blend
    if (uComposition == C_DIPTYCH)
        return uv.x > 1.0 - s ? newOne(uv, lod) : oldOne(uv, lod) * (1.0 - 0.7 * smoothstep(0.004, 0.0, abs(uv.x - 1.0 + s)));
    switch (uTransition) {
    case T_CUT: return newOne(uv, lod);
    case T_BLACK_DIP: return t < 0.5 ? oldOne(uv, lod) * (1.0 - smoothstep(0.0, 0.42, t)) : newOne(uv, lod) * smoothstep(0.58, 1.0, t);
    case T_FLASH_CUT: return mix(mix(uAcc, vec3(1.0), 0.7) * 1.4, newOne(uv, lod), smoothstep(0.0, 1.0, t));
    case T_WIPE_FIELD: {
        float d = length((uv - uDj) * vec2(uAspect, 1.0)) / 1.5, e = t * 1.25;
        return mix(newOne(uv, lod), oldOne(uv, lod), smoothstep(e - 0.12, e, d)) + mix(uMain, uAcc, 0.6) * 0.5 * exp(-220.0 * sq(d - e + 0.06)) * (1.0 - t);
    }
    case T_ZOOM_THROUGH: {
        vec3 a = oldOne(fromMiddle(p / (1.0 + 7.0 * t * t)), lod + 2.5 * t), b = newOne(fromMiddle(p * (1.0 + 0.9 * (1.0 - s) * (1.0 - s))), lod + 2.0 * (1.0 - s));
        float hole = smoothstep(0.75 * t * 1.9 + 0.02, 0.75 * t * 1.9 - 0.30, length(p));
        return mix(a, b, max(hole * smoothstep(0.15, 0.6, t), smoothstep(0.7, 1.0, t)));
    }
    case T_GLITCH_CUT: {
        float tick = floor(t * 6.0);
        vec2 cell = floor(uv * vec2(9.0, 26.0));
        float h = hash(cell + tick);
        vec2 off = vec2((hash(vec2(cell.y, tick)) - 0.5) * 0.35, 0.0);
        vec3 a = oldOne(uv + off, lod), b = newOne(uv - off, lod);
        vec3 c = h < t ? b : a;
        return vec3(h < t ? newOne(uv - off + vec2(0.02, 0.0), lod).r : c.r, c.g, c.b);
    }
    case T_LUMA_WIPE: {
        vec3 b = newOne(uv, lod);
        float v = 0.75 * sqrt(clamp(luma(newOne(uv, lod + 2.0)), 0.0, 1.0)) + 0.25 * noise(uv * 5.0);
        return mix(oldOne(uv, lod), b, smoothstep(v - 0.12, v + 0.12, t * 1.24 - 0.12));
    }
    case T_IRIS_WIPE: {
        float d = length(p), e = 1.15 * s;
        return mix(newOne(uv, lod), oldOne(uv, lod), smoothstep(e - 0.03, e, d)) + uAcc * 0.35 * exp(-2500.0 * sq(d - e)) * (1.0 - t);
    }
    case T_PUSH: {
        float x = uv.x + uFlow * s;
        return (uFlow > 0.0 ? x > 1.0 : x < 0.0) ? newOne(vec2(x - uFlow, uv.y), lod) : oldOne(vec2(x, uv.y), lod);
    }
    case T_DISINTEGRATE: {
        vec2 cell = floor(uv * vec2(110.0, 62.0));
        float h = hash(cell), gone = smoothstep(h * 0.75, h * 0.75 + 0.25, t);
        vec2 off = gone * vec2(0.10 * (hash(cell + 3.0) - 0.5) + 0.06 * uFlow * t, 0.16 * (hash(cell + 7.0) - 0.2));
        vec2 f = fract(uv * vec2(110.0, 62.0)) - 0.5;
        float piece = mix(1.0, smoothstep(0.5 * (1.0 - gone) + 0.05, 0.5 * (1.0 - gone) - 0.05, max(abs(f.x), abs(f.y))), step(0.001, gone));
        return newOne(uv, lod) * smoothstep(0.1, 0.9, t) + oldOne(uv - off, lod) * piece * (1.0 - smoothstep(0.8, 1.0, t)) * (1.0 - 0.5 * gone);
    }
    case T_INK_REVEAL: {
        float n = fbm(3.0 * p + 7.0 * uSeed + 0.6 * fbm(6.0 * p + t)), d = 0.55 * length(p) + 0.75 * n;
        return mix(oldOne(uv, lod), newOne(uv, lod), smoothstep(d - 0.10, d + 0.06, 1.35 * t - 0.05));
    }
    case T_LIGHT_SWEEP: {
        float x = (uFlow > 0.0 ? uv.x : 1.0 - uv.x) + 0.18 * (uv.y - 0.5), e = 1.3 * s - 0.15;
        return mix(newOne(uv, lod), oldOne(uv, lod), smoothstep(e - 0.02, e + 0.02, x)) + mix(uAcc, vec3(1.0), 0.4) * 0.9 * exp(-160.0 * sq(x - e));
    }
    case T_ECHO_FADE: return max(oldOne(uv, lod) * (1.0 - smoothstep(0.0, 0.4, t)), textureLod(uTrail, fromMiddle(p * 0.988), 0.0).rgb * 0.965 * (1.0 - t)) + newOne(uv, lod) * smoothstep(0.35, 1.0, t);
    case T_SLIDE: {
        float y = uv.y - (1.0 - s);
        return y > 0.0 ? newOne(vec2(uv.x, y), lod) : oldOne(uv, lod) * (0.45 + 0.55 * smoothstep(0.0, -0.10, y) * (1.0 - t));
    }
    case T_SHATTER: {
        vec2 g = p * 5.0 + 3.0 * uSeed, cell = floor(g), id = cell;
        float best = 9.0;
        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
            vec2 o = cell + vec2(x, y);
            float d = length(o + hash2(o) - g);
            if (d < best) { best = d; id = o; }
        }
        float h = hash(id + 5.0), start = 0.35 * clamp(length((id + 0.5 - 3.0 * uSeed) / 5.0), 0.0, 1.0) + 0.2 * h, k = clamp((t - start) / 0.45, 0.0, 1.0);
        vec2 off = k * k * vec2(0.5 * (h - 0.5), 0.9) + 0.04 * k * normalize(p + 1e-3);
        return mix(newOne(uv, lod), oldOne(uv + vec2(off.x, off.y) * 0.6, lod) * (1.0 + 0.8 * k * h), step(k, 0.98) * (1.0 - k * k));
    }
    case T_PIXEL_DISSOLVE: return hash(floor(uv * vec2(32.0, 18.0)) + 3.0 * uSeed) < t ? newOne(uv, lod) : oldOne(uv, lod);
    case T_MATCH_CUT: return mix(oldOne(fromMiddle(p * (1.0 - 0.10 * t)), lod), newOne(fromMiddle(p * (1.10 - 0.10 * t)), lod), smoothstep(0.35, 0.65, t));
    case T_FREEZE_CUT: return oldOne(uv, lod) * (1.0 - 0.25 * t);
    case T_BEAT_SWAP: return mod(floor(uBeat), 2.0) < 0.5 ? newOne(uv, lod) : oldOne(uv, lod);
    case T_WHIP: {
        vec3 c = vec3(0.0);
        for (int i = 0; i < 9; i++) {
            float x = uv.x + uFlow * (2.0 * s + (float(i) / 8.0 - 0.5) * 0.45 * sin(PI * t));
            c += abs(x - uv.x) < 1.0 ? oldOne(vec2(fract(x), uv.y), lod) : newOne(vec2(fract(x), uv.y), lod);
        }
        return c / 9.0;
    }
    case T_BLINDS: return fract(uv.x * 9.0) < s ? newOne(uv, lod) : oldOne(uv, lod);
    case T_SPIN: {
        vec2 a = rot(1.6 * t * t * uFlow) * p, b = rot(-1.6 * (1.0 - t) * (1.0 - t) * uFlow) * p;
        return mix(oldOne(fromMiddle(a), lod + 3.0 * t), newOne(fromMiddle(b), lod + 3.0 * (1.0 - t)), smoothstep(0.35, 0.65, t));
    }
    case T_FADE_WHITE: return t < 0.4 ? mix(oldOne(uv, lod), vec3(1.0), smoothstep(0.0, 0.4, t)) : mix(vec3(1.0), newOne(uv, lod), smoothstep(0.45, 1.0, t));
    default: return mix(oldOne(uv, lod), newOne(uv, lod), s);       // DISSOLVE, MORPH
    }
}

/** Everything that bends the picture: camera shake, accents, frame, effects. */
vec2 bend(vec2 uv) {
    vec2 p = toMiddle(uv);
    p += uShake * vec2(sin(uWall * 71.0), cos(uWall * 83.0));
    p /= uScale * (1.0 + 0.10 * uHook[H_ZOOM_PUNCH] * (uStrict == 1 ? 0.5 : 1.0));
    // bands jump sideways with the snare
    float slice = max(uHook[H_SLICE], 0.6 * uSnap);
    if (slice > 0.01) {
        float row = floor(uv.y * 13.0), h = hash(vec2(row, floor(uBeat * 2.0)));
        if (h > 0.45) p.x += (h - 0.72) * 0.55 * slice;
    }
    if (uHook[H_SPLIT] > 0.01) p.x += (p.y > 0.0 ? 1.0 : -1.0) * 0.10 * uHook[H_SPLIT];
    if (uHook[H_RIPPLE] > 0.01) {
        float d = length(p), w = d - 0.9 * (1.0 - uHook[H_RIPPLE]);
        p += normalize(p + 1e-4) * 0.025 * uHook[H_RIPPLE] * sin(38.0 * w) * exp(-22.0 * w * w);
    }
    if (uShock >= 0.0) {
        vec2 o = (uv - uDj) * vec2(uAspect, 1.0);
        float w = length(o) - uWaveWay * uShock;
        p -= normalize(o + 1e-4) * 0.045 * (1.0 - uShock) * exp(-70.0 * w * w);
    }
    // effects
    float fish = uFx[FX_FISHEYE];
    if (fish > 0.01) p *= 1.0 - 0.45 * fish * (0.35 - dot(p, p));
    if (uFx[FX_CRT] > 0.01) p *= 1.0 + 0.10 * uFx[FX_CRT] * dot(p, p);
    float wave = uFx[FX_WAVE_WARP];
    if (wave > 0.01) p += wave * 0.035 * vec2(sin(7.0 * p.y + 1.3 * uTime) * (0.6 + 0.8 * uLow), sin(6.0 * p.x - 1.1 * uTime));
    if (uFx[FX_HEAT_HAZE] > 0.01) p += uFx[FX_HEAT_HAZE] * 0.014 * (vec2(noise(vec2(14.0 * p.x, 9.0 * p.y - 3.0 * uWall)), noise(vec2(11.0 * p.x + 5.0, 9.0 * p.y - 2.6 * uWall))) - 0.5) * smoothstep(0.6, -0.5, p.y);
    float polar = uFx[FX_POLAR_WARP];
    if (polar > 0.01) {
        vec2 q = vec2((abs(atan(p.x, p.y)) / PI - 0.5) * uAspect,     // folded: without a seam
                       0.5 - 0.42 * log(1.0 + 3.0 * length(p)) / log(2.6));
        p = mix(p, q, 0.55 * polar);
    }
    float kal = uFx[FX_KALEIDO_FX];
    if (kal > 0.01 || uComposition == C_SYMMETRY_N) {
        float n = 6.0, a = atan(p.y, p.x) + 0.10 * uTime * uFlow, r = length(p), w = TAU / (2.0 * n);
        a = abs(mod(a, 2.0 * w) - w);
        vec2 q = r * vec2(cos(a), sin(a));
        // a crossfade of two pictures reads better than half a fold
        p = max(kal, uComposition == C_SYMMETRY_N ? 1.0 : 0.0) > 0.35 ? q : p;
    }
    if (uFx[FX_MIRROR] > 0.35) p = abs(p) - vec2(0.18 * uAspect, 0.08);
    if (uComposition == C_SYMMETRY_2) p.x = -abs(p.x);
    if (uFx[FX_TILE] > 0.3) {
        float n = 2.0 + mod(floor(uBeat / float(uBpb)), 2.0);
        vec2 g = fromMiddle(p) * n;
        p = toMiddle(abs(mod(g, 2.0) - 1.0));
    }
    if (uComposition == C_TRIPTYCH) {
        float k = floor(fromMiddle(p).x * 3.0);
        p.x = p.x * 1.0 + (1.0 - k) * 0.16 * uAspect * 0.5;
        p /= k == 1.0 ? 1.12 : 0.92;
    }
    vec2 q = fromMiddle(p);
    float pix = uFx[FX_PIXELATE];
    if (pix > 0.05) {
        vec2 n = vec2(uAspect, 1.0) * mix(120.0, 26.0, pix);
        q = (floor(q * n) + 0.5) / n;
    }
    if (uFx[FX_VHS] > 0.01) {
        float tear = smoothstep(0.96, 1.0, noise(vec2(3.0 * uv.y + 1.7 * uWall, floor(uWall * 9.0))));
        q.x += uFx[FX_VHS] * (0.0035 * (noise(vec2(uv.y * 220.0, uWall * 40.0)) - 0.5) + 0.05 * tear + 0.012 * smoothstep(0.05, 0.0, uv.y) * sin(uWall * 50.0));
    }
    return q;
}

/** The picture with everything that needs its neighbours: blur, colour split, trails. */
vec3 picture(vec2 uv) {
    vec2 q = bend(uv), p = toMiddle(q);
    float lod = 0.0, soft = uFx[FX_DEFOCUS] * 4.2;
    if (uFx[FX_DEPTH_BLUR] > 0.01) soft = max(soft, uFx[FX_DEPTH_BLUR] * 3.6 * smoothstep(0.18, 0.62, length(p * vec2(0.75, 1.0))) * (1.2 - 0.4 * uVocal));
    soft = max(soft, 3.0 * uFocus * smoothstep(0.55, 0.05, length(p)) + 0.0);
    lod = soft;
    vec3 c = worlds(q, lod);
    if (soft > 0.6) {           // hide the squares of the small levels
        float r = 0.0022 * exp2(soft);
        c = 0.28 * c + 0.18 * (worlds(q + vec2(r, 0.3 * r), lod) + worlds(q - vec2(r, 0.3 * r), lod) + worlds(q + vec2(-0.3 * r, r), lod) + worlds(q + vec2(0.3 * r, -r), lod));
    }
    float split = max(uFx[FX_CHROMA] * 0.020, uFx[FX_VHS] * 0.006);
    if (split > 0.0005) {
        vec2 d = uFx[FX_VHS] > uFx[FX_CHROMA] ? vec2(split, 0.0) : split * (0.35 + 2.0 * length(p)) * normalize(p + 1e-4) / vec2(uAspect, 1.0);
        c.r = worlds(q + d, lod).r;
        c.b = worlds(q - d, lod).b;
    }
    float zoom = uFx[FX_ZOOM_BLUR], way = 0.55 * uFx[FX_MOTION_BLUR];
    if (zoom > 0.02 || way > 0.02) {
        vec3 sum = c;
        float jitter = hash(uv * 913.0 + fract(uWall));
        for (int i = 1; i < 10; i++) {
            float k = (float(i) + jitter) / 10.0;
            vec2 r = fromMiddle(p * (1.0 - k * (0.32 * zoom + 0.10 * way * min(1.5, uSpeed))));
            sum += worlds(r, lod + 1.0);
        }
        c = mix(c, sum / 10.0, clamp(max(zoom, way) * 1.4, 0.0, 0.9)) * (1.0 + 0.35 * zoom);
    }
    if (uFx[FX_PIXEL_SORT] > 0.03) {
        float best = luma(c), len = 0.16 * uFx[FX_PIXEL_SORT] * hash(vec2(floor(uv.x * 260.0), floor(uBeat * 2.0)));
        for (int i = 1; i < 9; i++) {
            vec3 e = worlds(q + vec2(0.0, len * float(i) / 8.0), lod);
            float l = luma(e);
            if (l > best * 1.05) { best = l; c = e; }
        }
    }
    if (uFx[FX_SLIT_SCAN] > 0.02) {
        float back = (0.5 + 0.5 * sin(3.0 * uv.y + 0.4 * uTime)) * 30.0, a = floor(back);
        vec3 e = mix(texture(uPast, vec3(uv, mod(float(uPastAt) - a + 64.0, 32.0))).rgb, texture(uPast, vec3(uv, mod(float(uPastAt) - a - 1.0 + 64.0, 32.0))).rgb, back - a);
        c = mix(c, e, 0.85 * uFx[FX_SLIT_SCAN]);
    }
    return c;
}

float edges(vec2 uv, vec3 c) {
    vec2 q = bend(uv), d = 1.6 * uPixel;
    float a = luma(worlds(q + vec2(d.x, 0.0), 0.5)), b = luma(worlds(q - vec2(d.x, 0.0), 0.5)), e = luma(worlds(q + vec2(0.0, d.y), 0.5)), f = luma(worlds(q - vec2(0.0, d.y), 0.5));
    return clamp(5.0 * length(vec2(a - b, e - f)) / (0.12 + 0.6 * (a + b + e + f) * 0.25), 0.0, 1.0);
}

vec3 toInk(float v) { return v < 0.5 ? mix(uP1 * 0.12, uMain, v * 2.0) : mix(uMain, mix(uAcc, vec3(1.0), 0.25), v * 2.0 - 1.0); }

vec3 show(vec2 uv) {
    vec2 p = toMiddle(uv);
    // black bars, a round mask that closes before a drop, and the smaller frame inside the frame
    vec3 c = picture(uv);
    if (uComposition == C_FRAME_IN_FRAME) {
        vec2 a = abs(p) / vec2(uAspect, 1.0);
        float in1 = smoothstep(0.334, 0.330, max(a.x, a.y));
        c = mix(worlds(uv, 5.0) * 0.30, worlds(fromMiddle(p / 0.66), 0.0), in1) + uAcc * 0.5 * smoothstep(0.004, 0.001, abs(max(a.x, a.y) - 0.332));
    }
    if (uComposition == C_TRIPTYCH) c *= smoothstep(0.004, 0.006, min(abs(uv.x - 1.0 / 3.0), abs(uv.x - 2.0 / 3.0)));

    // --- light and dark ---
    vec2 q = bend(uv);
    float bloom = max(uFx[FX_BLOOM], 0.25);
    vec3 glow = 0.55 * worlds(q, 3.0) + 0.35 * worlds(q, 4.5) + 0.12 * worlds(q, 6.0);
    // deep black stays black: a dark room shows every haze
    c *= smoothstep(-0.004, 0.045, luma(c));
    c += glow * bloom * 0.55;
    if (uFx[FX_GOD_RAYS] > 0.02) {
        vec2 from = vec2(0.5 + 0.12 * sin(0.1 * uTime), 0.86);
        vec3 sum = vec3(0.0);
        float jitter = hash(uv * 717.0 + fract(uWall));
        for (int i = 0; i < 16; i++) sum += worlds(mix(q, from, (float(i) + jitter) / 17.0), 2.5) * (1.0 - float(i) / 18.0);
        c += sum / 16.0 * uFx[FX_GOD_RAYS] * 1.5 * (0.6 + 0.7 * fbm(vec2(9.0 * atan(p.x, 1.0 - uv.y + 0.2), 0.15 * uWall)));
    }
    if (uFx[FX_LENS_FLARE] > 0.02) {
        for (int i = 1; i < 5; i++) c += worlds(fromMiddle(-p * (0.35 + 0.42 * float(i))), 5.0) * mix(uAcc, uMain, float(i) / 4.0) * uFx[FX_LENS_FLARE] * 0.10;
        c += uAcc * uFx[FX_LENS_FLARE] * 0.25 * luma(worlds(vec2(0.5, q.y), 6.0)) * exp(-900.0 * sq(p.y)) ;
    }
    float edge = max(uFx[FX_EDGE], uHook[H_EDGE_FLASH]);
    if (edge > 0.02) {
        float e = edges(uv, c);
        c = mix(c, c * (1.0 - 0.75 * uFx[FX_EDGE]) + mix(uMain, uAcc, 0.5) * e * 0.75, clamp(uFx[FX_EDGE] * 1.2, 0.0, 1.0));
        c += mix(uAcc, vec3(1.0), 0.35) * e * 0.8 * uHook[H_EDGE_FLASH];
    }
    if (uFx[FX_THIN] > 0.02) c = mix(c, max(c - 0.9 * worlds(q, 4.0), vec3(0.0)) * 1.9 + 0.04 * c, uFx[FX_THIN] * 0.9);
    // what was there before
    float trail = uFx[FX_FEEDBACK];
    if (trail > 0.02) {
        vec3 e = textureLod(uTrail, fromMiddle(rot(0.0035 * uFlow) * p * 0.988), 0.0).rgb;
        c = max(c, e * (0.80 + 0.165 * min(1.0, trail)));
    }
    if (uFx[FX_DATAMOSH] > 0.02) {
        vec2 v = vec2(luma(worlds(q + vec2(0.02, 0.0), 4.0)) - luma(worlds(q - vec2(0.02, 0.0), 4.0)), luma(worlds(q + vec2(0.0, 0.03), 4.0)) - luma(worlds(q - vec2(0.0, 0.03), 4.0)));
        vec2 block = floor(uv * vec2(40.0, 22.0));
        c = mix(c, textureLod(uTrail, uv + 0.05 * v, 0.0).rgb, step(hash(block + floor(uBeat)), uFx[FX_DATAMOSH]) * 0.92);
    }

    // --- colour ---
    float l = luma(c), lit = sqrt(clamp(l, 0.0, 1.0));
    if (uFx[FX_POSTERIZE] > 0.02) {
        float n = mix(9.0, 4.0, uFx[FX_POSTERIZE]), v = (floor(lit * n) + 0.5 * step(1.0, lit * n)) / n;
        c = mix(c, c / max(l, 1e-3) * v * v, clamp(uFx[FX_POSTERIZE] * 1.3, 0.0, 1.0));
    }
    if (uFx[FX_DUOTONE] > 0.02) c = mix(c, mix(uP1 * 0.10, mix(uAcc, vec3(1.0), 0.1), smoothstep(0.05, 0.85, lit)) * (0.25 + lit), clamp(1.3 * uFx[FX_DUOTONE], 0.0, 1.0));
    if (uFx[FX_COLOR_CYCLE] > 0.02) {
        float k = fract(uBeat / (4.0 * float(uBpb)) + 0.6 * lit) * 3.0;
        vec3 tone = k < 1.0 ? mix(uMain, uAcc, k) : (k < 2.0 ? mix(uAcc, uP1, k - 1.0) : mix(uP1, uMain, k - 2.0));
        c = mix(c, tone * l / max(luma(tone), 0.05), 0.75 * uFx[FX_COLOR_CYCLE]);
    }
    if (uHook[H_COLOR_POP] > 0.01) c = mix(c, uAcc * luma(c) / max(luma(uAcc), 0.08), 0.8 * uHook[H_COLOR_POP] * smoothstep(0.02, 0.25, luma(c)));
    if (uFx[FX_INVERT] > 0.02) c = mix(c, toInk(1.0 - smoothstep(0.0, 0.7, lit)) * 0.9, uFx[FX_INVERT]);
    if (uFx[FX_SOLARIZE] > 0.02) c = mix(c, c / max(l, 1e-3) * sq(1.0 - abs(2.0 * lit - 1.0)), uFx[FX_SOLARIZE]);
    if (uFx[FX_LIGHT_LEAK] > 0.02) {
        float a = 0.45 + 0.8 * fbm(vec2(1.2 * p.x + 0.05 * uWall, 1.1 * p.y - 0.04 * uWall) + 9.0 * uSeed), side = 0.0;
        // round lights that creep in over the edge
        for (int i = 0; i < 3; i++) {
            float h = hash(vec2(i, 7.0 + uSeed)), way = 0.09 * uWall * (0.6 + h) + 6.0 * h;
            vec2 at = vec2((i == 1 ? -0.56 : 0.56) * uAspect + 0.10 * sin(way), 0.42 * sin(0.7 * way + 2.0 * float(i)));
            side += exp(-5.0 * dot(p - at, p - at)) * (0.6 + 0.4 * sin(way * 1.7));
        }
        c += mix(uMain, vec3(1.0, 0.50, 0.16), 0.55) * side * pow(a, 2.0) * uFx[FX_LIGHT_LEAK] * 0.75;
    }

    // --- paper, tube and tape ---
    if (uFx[FX_HALFTONE] > 0.02) {
        vec2 g = rot(0.5) * p * 74.0;
        float d = length(fract(g) - 0.5), r = 0.62 * sqrt(clamp(lit * 1.15, 0.0, 1.0));
        c = mix(c, c * 1.6 * smoothstep(r + 0.10, r - 0.06, d) + c * 0.12, clamp(1.2 * uFx[FX_HALFTONE], 0.0, 1.0));
    }
    if (uFx[FX_DITHER] > 0.02) {
        ivec2 i = ivec2(uv / uPixel / max(2.0, floor(1.0 / uPixel.y / 270.0))) & 3;
        int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
        float v = lit * 4.0 + (float(m[i.x + 4 * i.y]) + 0.5) / 16.0;
        c = mix(c, c / max(l, 1e-3) * sq(floor(v) / 4.0), clamp(uFx[FX_DITHER], 0.0, 1.0));
    }
    float lines = max(max(0.8 * uFx[FX_SCANLINES], uFx[FX_CRT]), 0.35 * uFx[FX_VHS]);
    if (lines > 0.02) c *= 1.0 - 0.38 * lines * (0.5 + 0.5 * sin(uv.y * 1.6 * 540.0));
    if (uFx[FX_CRT] > 0.02) {
        vec2 a = abs(p) / vec2(0.5 * uAspect, 0.5) * (1.0 + 0.10 * uFx[FX_CRT] * dot(p, p));
        c *= mix(1.0, smoothstep(1.0, 0.94, max(a.x, a.y)) * (0.96 + 0.04 * sin(uWall * 9.0)), uFx[FX_CRT]);
    }
    if (uFx[FX_GRAIN] > 0.01) c *= 1.0 + uFx[FX_GRAIN] * 0.75 * (hash(uv / uPixel * 0.7 + fract(uWall * 17.0) * 91.0) - 0.5);
    if (uFx[FX_VHS] > 0.02) c += uP1 * 0.10 * uFx[FX_VHS] * step(0.993, hash(vec2(floor(uv.y * 240.0), floor(uWall * 24.0)))) * hash(floor(uv * vec2(90.0, 240.0)));

    // --- accents on top (5) ---
    if (uShock >= 0.0) {
        float d = length((uv - uDj) * vec2(uAspect, 1.0)) - uWaveWay * uShock;
        c += uAcc * 0.30 * exp(-420.0 * d * d) * (1.0 - uShock);
    }
    if (uHook[H_BURST] > 0.02) {
        float a = atan(p.y, p.x), h = hash(vec2(floor(a * 13.0), floor(uBeat))), d = length(p) - (0.12 + 0.75 * h) * (1.0 - uHook[H_BURST]);
        c += mix(uAcc, uMain, h) * exp(-1400.0 * d * d) * smoothstep(0.5, 0.1, abs(fract(a * 13.0) - 0.5)) * uHook[H_BURST] * 1.3;
    }
    if (uHook[H_STAMP] > 0.02) {
        if (uLogoAspect > 0.0) {
            float size = min(0.34, 0.9 / uLogoAspect) * (1.0 + 0.10 * (1.0 - uHook[H_STAMP]));
            vec2 q = p / vec2(size * uLogoAspect, size) + 0.5;
            float v = any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0))) ? 0.0 : texture(uLogo, vec2(q.x, 1.0 - q.y)).r;
            c = mix(c, mix(uAcc, vec3(1.0), 0.3) * 0.7, v * uHook[H_STAMP]);
        } else {
            float d = abs(length(p) - 0.30 - 0.03 * (1.0 - uHook[H_STAMP]));
            c += uAcc * 0.55 * smoothstep(0.016, 0.010, d) * uHook[H_STAMP];
        }
    }
    if (uScatter > 0.02) {
        vec2 g = p * 11.0, cell = floor(g);
        float h = hash(cell + floor(uBeat * 4.0));
        c += uAcc * step(0.90, h) * 0.010 / (sq(length(fract(g) - 0.5)) + 0.010) * smoothstep(0.5, 0.2, length(fract(g) - 0.5)) * uScatter;
    }
    if (uMelody > 0.02) {       // the melody: higher notes higher up and lighter
        vec2 at = vec2(0.42 * sin(0.5 * TAU * uBar) * uAspect * 0.8, 0.62 * (uHookPlace - 0.5));
        c += mix(uAcc, vec3(1.0), uHookPlace) * uMelody * (0.0022 / (dot(p - at, p - at) + 0.0022)) * 0.8;
    }

    // a hit fills the frame: allowed at once with a flash of the lamps, otherwise the limiter makes it swell
    c += (c * 0.7 + mix(uMain, uAcc, 0.4) * 0.42 * exp(-1.6 * dot(p, p))) * uHit;

    c += uBack * 0.055 * (0.5 + 0.9 * fbm(1.6 * p + 0.04 * uWall)) * (1.0 - smoothstep(0.05, 0.35, luma(c)));

    // --- frame ---
    float dark = max(uFx[FX_VIGNETTE], 0.25);
    c *= 1.0 - dark * smoothstep(mix(0.55, 0.22, uFx[FX_VIGNETTE]), 1.05, length(p * vec2(0.85, 1.0)));
    if (uFx[FX_IRIS] > 0.01) { float e = mix(1.15, 0.13, uFx[FX_IRIS]); c *= smoothstep(e + 0.10, e - 0.05, length(p)); }
    if (uFx[FX_LETTERBOX] > 0.01) c *= smoothstep(0.0, 0.003, 0.5 - 0.125 * clamp(1.6 * uFx[FX_LETTERBOX], 0.0, 1.0) - abs(p.y));
    if (uComposition == C_LOWER_FIELD) c *= mix(0.22, 1.0, smoothstep(0.24, 0.42, uv.y));
    c *= 1.0 - uHook[H_GAP];
    // under water it gets darker and paler, bulbs make it warmer
    c *= 1.0 - 0.45 * uUnder;
    c = mix(c, vec3(luma(c)), 0.35 * uUnder + 0.20 * uFx[FX_THIN]);
    c = mix(c, c * vec3(1.25, 0.95, 0.62), 0.6 * uWarm);
    // bright parts lose their colour like real light does, without a hard edge
    return c / (1.0 + 0.25 * max(0.0, luma(c) - 0.7));
}

float veil(vec2 p, float t) {
    vec2 q = vec2(fbm(p + vec2(0.0, 0.07 * t)), fbm(p + vec2(5.2, 1.3 - 0.05 * t)));
    return fbm(p + 1.8 * q + vec2(0.04 * t, 0.0));
}
void main() {
    vec2 p = toMiddle(vUv);
    vec3 idle = vec3(0.0), run = vec3(0.0), punt = vec3(0.0);
    if (uWeights.y > 0.0) {
        float v = veil(1.3 * p + 19.0 * uSeed, 0.35 * uWall), edge = 1.0 - smoothstep(0.15, 1.15, length(p));
        idle = uIdle2 * 0.05 + mix(uIdle2, uIdle1, v) * pow(v, 3.0) * 0.32 * edge;
        vec2 g = p * 14.0 + 0.02 * uWall, cell = floor(g);
        idle += uIdle1 * 0.5 * step(hash(cell), 0.10) * smoothstep(0.09, 0.0, length(fract(g) - 0.5)) * (0.55 + 0.45 * sin(0.5 * uWall + 40.0 * hash(cell)));
    }
    if (uWeights.z > 0.0) run = show(vUv);
    if (uWeights.w > 0.0) punt = mix(uIdle2 * 0.02, uIdle1 * 0.10, (1.0 - vUv.y) * (0.8 + 0.4 * fbm(1.5 * p + 0.03 * uWall)));
    vec3 c = uLevel * (uWeights.y * idle + uWeights.z * run) + uWeights.w * punt;
    fragColor = vec4(any(isnan(c)) || any(isinf(c)) ? vec3(0.0) : clamp(c, vec3(0.0), vec3(60.0)), 1.0);
}
)";

QByteArray visualFinishSource()
{
    return QByteArray(kHead) + names() + visualToolbox() + kBody;
}
