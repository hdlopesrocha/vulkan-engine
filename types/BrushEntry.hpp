#pragma once

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "SecondarySdfOperation.hpp"

#include "BrushSdfTarget.hpp"
#include "../sdf/composition/CompositeBrush.hpp"

// Represents one SDF brush entry with all parameters needed to populate the scene
struct BrushEntry {
    // SDF primitive: 0=Sphere,1=Box,2=Capsule,3=Octahedron,4=Pyramid,5=Torus,
    // 6=Cone,7=Cylinder,8=TaperedCylinder,9=TaperedCapsule,10=SvgExtrusion,
    // 11=Tetrahedron,12=Prism.
    // SVG extrusion (sdfType 10): profile from an uploaded SVG file,
    // extruded along local Y and clipped to Scale.
    int sdfType = 3;
    // Operation: 0=ADD, 1=REMOVE
    int brushMode = 0;
    // Target layer: 0=OPAQUE, 1=TRANSPARENT
    int targetLayer = 0;
    // Material (texture index for SimpleBrush)
    int materialIndex = 0;
    // Reusable explicit-weight Texture Mixer (index into MaterialMixLibrary).
    // -1 keeps the original single-material / classifier behaviour.
    int textureMixerId = -1;
    // Brush index allocated for the mixer; cached so undo/replay is stable.
    int textureMixerBrush = -1;
    // How much of an incoming mixer is blended with an existing node mixer.
    float textureMixerBlend = 0.5f;
    // Transform
    glm::vec3 scale = glm::vec3(64.0f);
    glm::vec3 translate = glm::vec3(0.0f, 0.0f, 0.0f);
    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
    glm::quat rot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    // Offset accumulated by nunchuk in Aim (snap-to-geometry) mode
    glm::vec3 snapTranslation = glm::vec3(0.0f);
    // Surface normal captured by the Aim raycast. Secondary-SDF primitives can
    // use it as a surface-aligned axis.
    glm::vec3 surfaceNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    // Octree min size
    float minSize = 30.0f;
    // Optional SDF effect
    bool useEffect = false;
    // Effect type: 0=PerlinDistort, 1=PerlinCarve, 2=SineDistort,
    // 3=VoronoiCarve, 4=RidgedNoiseDistort, 5=RidgedNoiseCarve.
    int effectType = 0;
    float effectAmplitude = 48.0f;
    float effectFrequency = 0.003f;
    float effectThreshold = 0.1f;
    float effectCellSize = 64.0f;
    float effectBrightness = 0.0f;
    float effectContrast = 1.0f;
    // Capsule-specific
    glm::vec3 capsuleA = glm::vec3(0.0f, -1.0f, 0.0f);
    glm::vec3 capsuleB = glm::vec3(0.0f, 1.0f, 0.0f);
    float capsuleRadius = 0.5f;
    // Torus-specific
    glm::vec2 torusRadii = glm::vec2(0.5f, 0.25f);
    // Tapered cylinder-specific (r1=bottom, r2=top)
    glm::vec2 taperedCylinderRadii = glm::vec2(0.25f, 0.5f);
    // Tapered capsule-specific (r1=radius at A, r2=radius at B)
    glm::vec2 taperedCapsuleRadii = glm::vec2(0.5f, 0.25f);
    // Prism-specific (sdfType 12): number of sides, circumradius and half
    // depth along local Z.
    int prismSides = 6;
    float prismRadius = 1.0f;
    float prismHalfDepth = 1.0f;
    // Sweep mode: when enabled, the brush sweeps between the previous frame's position
    // (previousTranslate) and the current position (translate), creating a motion trail
    bool sweepMode = false;
    // Brush position from the previous frame (used in sweep mode)
    glm::vec3 previousTranslate = glm::vec3(0.0f, 0.0f, 0.0f);

    // ── Secondary SDF displacement ─────────────────────────────────────────
    // The primary SDF above defines the brush volume. These fields define a
    // GPU-only secondary SDF pattern that displaces the painted material's
    // surface. The secondary SDF is never stored in the octree: it is
    // evaluated in the raymarcher (and its shadow/AO traces) from the packed
    // material state.
    // 0 = texture, 1 = triangles, 2 = hexagons, 3 = Perlin, 4 = Voronoi,
    // 5..9 = platonic solids, 10..12 = sphere/cone/cylinder primitives,
    // 13 = stellated icosahedron, 14 = ridged noise.
    bool useSecondarySdf = false;
    int secondarySdfType = 1;
    // Displace folds the pattern into the surface; Union/Intersection/
    // Subtraction combine it with the primary SDF as a CSG field.
    SecondarySdfOperation secondarySdfOperation =
        SecondarySdfOperation::Displace;
    // World-unit peak displacement and world-unit pattern cell/repeat size.
    float secondarySdfDisplacement = 8.0f;
    float secondarySdfRepeat = 64.0f;
    // Segment state, refreshed while a controller drags the brush. `time` is
    // the application clock at the stamp, `velocity` is the world-space brush
    // velocity (m/s) and `intensity` is the dragging controller's magnitude.
    float secondarySdfSegmentTime = 0.0f;
    glm::vec3 secondarySdfVelocity = glm::vec3(0.0f, 1.0f, 0.0f);
    float secondarySdfIntensity = 1.0f;

    // Shared geometry for the sphere/cone/cylinder patterns. Radii and height
    // are world units; `axisMode` is 0 = stroke velocity, 1 = fixed axis,
    // 2 = Aim surface normal. The CPU resolves mode 2 when syncing the
    // material.
    float secondarySdfRadius = 8.0f;
    float secondarySdfHeight = 16.0f;
    float secondarySdfTopRadius = 0.0f;
    float secondarySdfVariation = 0.0f;
    glm::vec3 secondarySdfAxis = glm::vec3(0.0f, 1.0f, 0.0f);
    int secondarySdfAxisMode = 0;
    bool secondarySdfCaps = true;

    // Smooth solid-to-solid blend. `secondarySdfType` is the source; the
    // target is another solid shape id (0 = disabled). Blend 0 = source,
    // 1 = target. Target dimensions follow the same world-unit convention as
    // the source primitive controls; Platonic/stellated targets use the
    // target radius as their circumradius.
    int secondarySdfTargetType = 0;
    float secondarySdfBlend = 0.0f;
    float secondarySdfBlendEasing = 1.0f;
    float secondarySdfBlendRamp = 0.0f;
    float secondarySdfBlendRampOffset = 0.0f;
    float secondarySdfBlendRampLength = 0.0f;
    float secondarySdfTargetRadius = 8.0f;
    float secondarySdfTargetHeight = 16.0f;
    float secondarySdfTargetTopRadius = 0.0f;

    // Rendering opacity (0 = fully transparent, 1 = fully opaque)
    float opacity = 0.5f;
    // Per-vertex HSV tint (H=0..360, S=0..1, V=0..1)
    glm::vec3 hsv = glm::vec3(0.0f, 0.5f, 0.5f);
    // SVG extrusion (sdfType 10): uploaded SVG file and whether each vertex
    // takes the fill colour of the SVG contour containing it.
    std::string svgPath = "assets/svg/test_logo.svg";
    bool svgTintFromFill = true;

    // ── Two-SDF interpolation ──────────────────────────────────────────────
    // When enabled, this entry's SDF is the source and `interpolationTarget`
    // is the target: distance = mix(source, target, interpolationFactor).
    // The source effect is applied after the mix; the target's SDF-only
    // description is edited in the "Brush Target SDF" window.
    bool useInterpolation = false;
    float interpolationFactor = 0.5f;
    BrushSdfTarget interpolationTarget{};

    // ── Recursive composite SDF ─────────────────────────────────────────────
    // When enabled and validated, the editable recursive composition replaces
    // this entry's single primitive on both the CPU apply path and the GPU
    // preview. The flattened program is compiled from this value and cached;
    // it is never stored here.
    bool useComposite = false;
    CompositeBrush composite{};

    BrushEntry() = default;
};

// Apply a controller-driven translation and refresh the directional segment
// metadata used by the secondary SDF. The caller owns any sweep-start logic.
inline void brushApplyTranslation(BrushEntry& e, const glm::vec3& delta,
                                 float deltaTime, float timeSeconds, float intensity) {
    if (glm::dot(delta, delta) <= 1.0e-12f) return;
    e.secondarySdfSegmentTime = timeSeconds;
    e.secondarySdfVelocity = (deltaTime > 1.0e-5f) ? (delta / deltaTime) : delta;
    e.secondarySdfIntensity = glm::clamp(intensity, 0.0f, 1.0f);
    e.translate += delta;
}

// Copy SDF-relevant fields from a brush entry into an interpolation target.
inline BrushSdfTarget brushTargetFromEntry(const BrushEntry& e) {
    BrushSdfTarget t;
    t.sdfType = e.sdfType;
    t.scale = e.scale;
    t.translate = e.translate;
    t.yaw = e.yaw;
    t.pitch = e.pitch;
    t.roll = e.roll;
    t.rot = e.rot;
    t.minSize = e.minSize;
    t.capsuleA = e.capsuleA;
    t.capsuleB = e.capsuleB;
    t.capsuleRadius = e.capsuleRadius;
    t.torusRadii = e.torusRadii;
    t.taperedCylinderRadii = e.taperedCylinderRadii;
    t.taperedCapsuleRadii = e.taperedCapsuleRadii;
    t.prismSides = e.prismSides;
    t.prismRadius = e.prismRadius;
    t.prismHalfDepth = e.prismHalfDepth;
    t.sweepMode = e.sweepMode;
    t.previousTranslate = e.previousTranslate;
    t.svgPath = e.svgPath;
    t.svgTintFromFill = e.svgTintFromFill;
    return t;
}

// Build a transient BrushEntry for the existing primitive factory. Only the
// SDF-relevant fields are populated; brush mode/layer/material are unused by
// forEachBrushSDF and are deliberately left at their defaults.
inline BrushEntry brushEntryFromTarget(const BrushSdfTarget& t) {
    BrushEntry e;
    e.sdfType = t.sdfType;
    e.scale = t.scale;
    e.translate = t.translate;
    e.yaw = t.yaw;
    e.pitch = t.pitch;
    e.roll = t.roll;
    e.rot = t.rot;
    e.minSize = t.minSize;
    e.capsuleA = t.capsuleA;
    e.capsuleB = t.capsuleB;
    e.capsuleRadius = t.capsuleRadius;
    e.torusRadii = t.torusRadii;
    e.taperedCylinderRadii = t.taperedCylinderRadii;
    e.taperedCapsuleRadii = t.taperedCapsuleRadii;
    e.prismSides = t.prismSides;
    e.prismRadius = t.prismRadius;
    e.prismHalfDepth = t.prismHalfDepth;
    e.sweepMode = t.sweepMode;
    e.previousTranslate = t.previousTranslate;
    e.svgPath = t.svgPath;
    e.svgTintFromFill = t.svgTintFromFill;
    return e;
}

// Octree sampling size for one brush application. Most primitives can use the
// entry's Min Size as-is, but the tetrahedron stores a sharp face-plane field
// with only a small edge bevel: at the default 30-unit Min Size a 512-unit
// tetrahedron has ~17 cells across and the beveled edges reconstruct as visible
// facets. Keep at least ~64 cells across its smallest extent so the sampled
// field resolves the silhouette; the user's Min Size still wins when it is
// already finer.
inline float brushSdfSampleMinSize(int sdfType, const glm::vec3& scale, float minSize) {
    if (sdfType != 11) return minSize;
    const glm::vec3 a = glm::abs(scale);
    const float minScale = glm::min(glm::min(a.x, a.y), a.z);
    return glm::min(minSize, glm::max(minScale * (1.0f / 64.0f), 0.5f));
}
