#pragma once

// Bullet defaults stamped into SSBO slots on fire (slot 0 = auto-loop
// template rebuilt live from these every loop).
//
// ABI matches src/geometry/sdf/types/Bullet.hpp (GLSL twin:
// shaders/types/Bullet.glsl): one Bullet slot carries
//   a = (path start xyz, radiusStart)
//   b = (velocity xyz m/s, path length)
//   c = (radiusEnd, loopDuration s, intensity 0=empty, phase s)
// so the carved volume is a tapered capsule from radiusStart (launch) to
// radiusEnd (at the head), restarted every loopDuration seconds.
//
// Also owns all bullet-movement/FX tuning streamed through the smoke SSBO
// (widget sections Bullet/Pressure/Wake/Turbulence) and the gold tracer
// shading (widget "Gold" section, smoke SSBO gold0/1/2).
#include <glm/glm.hpp>

struct SdfBulletConfig {
    // Uniform bore (capped capsule): the bullet is a sphere, so launch and
    // head share one radius. The taper machinery (mix over the path) stays
    // generic in case a cone is wanted later; equal ends = uniform capsule.
    float radius = 16.0f;      // initial (launch) radius (m)
    float finalRadius = 16.0f;  // radius at the head (m)
    float loopDuration = 10.0f; // per-bullet cycle (s)
    float speed = 512.0f;         // flight speed (m/s)
    // Movement window is loopDuration - growthDuration (the round is parked
    // during the expansion): 9.5 s * 256 m/s = 2432 m at defaults, so 2560 m
    // covers the full window without the round stalling at the path end.
    float length = 2560.0f;      // path length (m)
    float angleDeg = 0.0f;      // XZ plane, 0 = +X
    // Animation Studio bullet animations set this on; the Main scene leaves
    // the automatic round disabled by default.
    bool autoFire = false;      // re-fire from defaults every smoke loop

    // ── Bullet carve / wake / pressure / turbulence ──
    float tunnelStrength = 0.9f;
    float tunnelFalloff = 12.0f;  // m
    float wakeStrength = 0.8f;
    float wakeRadius = 12.0f;     // m (widget range 0.5-100; 256 m swallowed the ball)
    float wakeExpansion = 0.15f; // wake entrainment coeff: radial outflow = coeff * bullet speed
    float wakeLength = 120.0f;    // m (widget range 1-500; 1024 m churned the whole sky)
    float wakeDissipation = 1.5f; // 1/s, doubles as tunnel refill rate
    float pressureRadius = 64.0f; // m (forward push gaussian width)
    float pressureStrength = 6.0f; // /4 = reference shock push (default 1.5)
    // Compression turbulence (reference ripple/"wave"): loop-locked Perlin
    // ripple on the tunnel wall, in units of the local bore radius.
    float rippleAmp = 0.05f;
    float rippleFreq = 9.0f;
    float turbScale = 0.08f;         // 1/m
    float turbStrength = 2.5f;
    float turbSpeed = 1.5f;          // 1/s

    // ── Gold tracer shading (Defaults match the old shader constants) ──
    glm::vec3 goldDeep{0.45f, 0.22f, 0.05f};
    glm::vec3 goldBright{1.0f, 0.85f, 0.55f};
    float goldSpecPower = 64.0f;
    float goldSpecStrength = 2.0f;
    float goldFresnelBoost = 0.6f;
    float goldWarmFloor = 0.35f;
    float goldPatternScale = 0.8f;
    float goldNormalDistort = 0.6f;
};
