// Automated CPU tests for the animation data model: values, interpolation,
#include <algorithm>
// modifiers, property registry, camera presets, sequences, audio metadata and
// JSON project serialization. Build/run via scripts/test_animation_studio.sh.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/core/animation/CameraPresetFactory.hpp"
#include "src/core/animation/PlanetaryCameraTrajectory.hpp"
#include "src/core/animation/PlanetaryTrajectoryKey.hpp"
#include "src/core/animation/LunarBodyReference.hpp"
#include "src/core/animation/EarthBodyReference.hpp"
#include "src/core/planetary/PlanetaryFrameSystem.hpp"
#include "src/core/planetary/PlanetaryRenderOrigin.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void checkNear(float actual, float expected, float eps, const char* what) {
    ++gChecks;
    if (!(std::fabs(actual - expected) <= eps)) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (got %.6f, expected %.6f)\n",
                     what, actual, expected);
    }
}

AnimationTrack makeScalarTrack(InterpolationMode mode) {
    AnimationTrack t;
    t.propertyId = "test.scalar";
    t.defaultInterpolation = mode;
    t.addKeyframe(0.0, AnimationValue::fromFloat(0.0f));
    t.addKeyframe(1.0, AnimationValue::fromFloat(10.0f));
    return t;
}

float evalScalar(const AnimationTrack& t, double time) {
    AnimationValue v;
    if (!t.evaluate(time, v)) return -9999.0f;
    return v.component(0);
}

void testInterpolationModes() {
    {
        AnimationTrack c = makeScalarTrack(InterpolationMode::Constant);
        checkNear(evalScalar(c, 0.0), 0.0f, 1e-6f, "constant start");
        checkNear(evalScalar(c, 0.5), 0.0f, 1e-6f, "constant middle holds left value");
        checkNear(evalScalar(c, 1.0), 10.0f, 1e-6f, "constant end key");
    }
    {
        AnimationTrack l = makeScalarTrack(InterpolationMode::Linear);
        checkNear(evalScalar(l, 0.25), 2.5f, 1e-5f, "linear 0.25");
        checkNear(evalScalar(l, 0.5), 5.0f, 1e-5f, "linear 0.5");
        checkNear(evalScalar(l, 0.75), 7.5f, 1e-5f, "linear 0.75");
    }
    {
        AnimationTrack s = makeScalarTrack(InterpolationMode::Smoothstep);
        checkNear(evalScalar(s, 0.5), 5.0f, 1e-5f, "smoothstep midpoint");
        checkNear(evalScalar(s, 0.25), 1.5625f, 1e-4f, "smoothstep 0.25");
        AnimationTrack linearRef = makeScalarTrack(InterpolationMode::Linear);
        check(evalScalar(s, 0.1) < evalScalar(linearRef, 0.1), "smoothstep starts slower than linear");
    }
    {
        AnimationTrack ei = makeScalarTrack(InterpolationMode::EaseIn);
        AnimationTrack eo = makeScalarTrack(InterpolationMode::EaseOut);
        AnimationTrack eio = makeScalarTrack(InterpolationMode::EaseInOut);
        check(evalScalar(ei, 0.25) < 2.5f, "ease in starts slow");
        check(evalScalar(eo, 0.25) > 2.5f, "ease out starts fast");
        checkNear(evalScalar(eio, 0.5), 5.0f, 1e-4f, "ease in/out midpoint");
        check(evalScalar(eio, 0.25) < 2.5f, "ease in/out first half slow");
        check(evalScalar(eio, 0.75) > 7.5f, "ease in/out second half fast");
    }
    {
        AnimationTrack b = makeScalarTrack(InterpolationMode::CubicBezier);
        checkNear(evalScalar(b, 0.0), 0.0f, 1e-4f, "bezier start");
        checkNear(evalScalar(b, 1.0), 10.0f, 1e-4f, "bezier end");
        const float mid = evalScalar(b, 0.5);
        check(mid > 1.0f && mid < 9.0f, "bezier midpoint interior");
    }
    {
        AnimationTrack h = makeScalarTrack(InterpolationMode::Hermite);
        h.keyframes[0].useCustomTangents = true;
        h.keyframes[1].useCustomTangents = true;
        h.keyframes[0].outTangent = AnimationValue::fromFloat(0.0f);
        h.keyframes[1].inTangent = AnimationValue::fromFloat(0.0f);
        checkNear(evalScalar(h, 0.0), 0.0f, 1e-4f, "hermite start");
        checkNear(evalScalar(h, 1.0), 10.0f, 1e-4f, "hermite end");
        checkNear(evalScalar(h, 0.5), 5.0f, 1e-4f, "hermite zero-slope midpoint 5");
        check(evalScalar(h, 0.25) < 2.5f, "hermite zero slope eases in");
    }
    {
        AnimationTrack cr;
        cr.propertyId = "test.cr";
        cr.defaultInterpolation = InterpolationMode::CatmullRom;
        cr.addKeyframe(0.0, AnimationValue::fromFloat(0.0f));
        cr.addKeyframe(1.0, AnimationValue::fromFloat(1.0f));
        cr.addKeyframe(2.0, AnimationValue::fromFloat(4.0f));
        cr.addKeyframe(3.0, AnimationValue::fromFloat(9.0f));
        checkNear(evalScalar(cr, 0.0), 0.0f, 1e-4f, "catmull-rom key 0");
        checkNear(evalScalar(cr, 1.0), 1.0f, 1e-4f, "catmull-rom key 1");
        checkNear(evalScalar(cr, 2.0), 4.0f, 1e-4f, "catmull-rom key 2");
        checkNear(evalScalar(cr, 3.0), 9.0f, 1e-4f, "catmull-rom key 3");
        check(evalScalar(cr, 1.5) > 1.0f && evalScalar(cr, 1.5) < 4.0f,
              "catmull-rom interpolates inside segment");
    }
    {
        // Quaternion linear interpolation uses slerp and stays unit length.
        AnimationTrack q;
        q.propertyId = "test.quat";
        q.defaultInterpolation = InterpolationMode::Linear;
        q.addKeyframe(0.0, AnimationValue::fromQuat(glm::angleAxis(0.0f, glm::vec3(0, 1, 0))));
        q.addKeyframe(1.0, AnimationValue::fromQuat(glm::angleAxis(1.5707963f, glm::vec3(0, 1, 0))));
        AnimationValue v;
        check(q.evaluate(0.5, v), "quat track evaluates");
        checkNear(glm::length(v.quat()), 1.0f, 1e-5f, "quat interpolation normalized");
        const float angle = glm::angle(v.quat());
        checkNear(angle, 0.785398f, 1e-4f, "quat slerp midpoint half angle");
    }
    {
        // Separate interpolation per property on one sequence.
        AnimationSequence seq;
        AnimationTrack pos;
        pos.propertyId = "camera.position";
        pos.defaultInterpolation = InterpolationMode::Smoothstep;
        pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f)));
        pos.addKeyframe(1.0, AnimationValue::fromVec3(glm::vec3(10.0f, 0.0f, 0.0f)));
        AnimationTrack focal;
        focal.propertyId = "camera.focalLength";
        focal.defaultInterpolation = InterpolationMode::Linear;
        focal.addKeyframe(0.0, AnimationValue::fromFloat(35.0f));
        focal.addKeyframe(1.0, AnimationValue::fromFloat(70.0f));
        seq.tracks.push_back(pos);
        seq.tracks.push_back(focal);
        std::unordered_map<std::string, AnimationValue> values;
        seq.evaluate(0.25, values);
        check(values.size() == 2, "two per-property tracks evaluated");
        checkNear(values["camera.position"].component(0), 1.5625f, 1e-4f,
                  "camera position smoothstep");
        checkNear(values["camera.focalLength"].component(0), 43.75f, 1e-4f,
                  "camera focal length linear");
    }
}

void testKeyframeOperations() {
    AnimationTrack track;
    track.propertyId = "test.keys";
    const int a = track.addKeyframe(1.0, AnimationValue::fromFloat(1.0f));
    const int b = track.addKeyframe(0.0, AnimationValue::fromFloat(0.0f));
    const int c = track.addKeyframe(2.0, AnimationValue::fromFloat(2.0f));
    check(track.keyframes.size() == 3, "three keyframes added");
    check(track.keyframes[0].timeSeconds == 0.0 &&
          track.keyframes[1].timeSeconds == 1.0 &&
          track.keyframes[2].timeSeconds == 2.0, "keyframes kept time-sorted");
    (void)a; (void)b; (void)c;
    // Replace existing equal time.
    track.addKeyframe(1.0, AnimationValue::fromFloat(5.0f));
    check(track.keyframes.size() == 3, "equal-time key replaced");
    checkNear(track.keyframes[1].value.component(0), 5.0f, 1e-6f, "replaced value");
    // Move and remove.
    track.moveKeyframe(0, 0.5);
    check(track.keyframes[0].timeSeconds == 0.5, "move keyframe time");
    track.removeKeyframe(1);
    check(track.keyframes.size() == 2, "remove keyframe");
    track.setInterpolation(0, InterpolationMode::EaseIn);
    check(track.keyframes[0].interpolation == InterpolationMode::EaseIn, "set interpolation");
    // Copy/paste/duplicate logic: copying a keyframe and adding at an offset.
    AnimationKeyframe copy = track.keyframes[0];
    copy.timeSeconds += 10.0;
    copy.value = AnimationValue::fromFloat(42.0f);
    track.addKeyframe(copy.timeSeconds, copy.value, copy.interpolation);
    check(track.keyframes.size() == 3, "pasted keyframe added");
}

void testModifiers() {
    const AnimationValue base = AnimationValue::fromVec3(glm::vec3(1.0f, 2.0f, 3.0f));
    // Sine deterministic at timestamp.
    AnimationModifier sine;
    sine.type = AnimationModifierType::Sine;
    sine.amplitude = glm::vec4(2.0f);
    sine.frequency = 1.0f;
    sine.phase = 0.0f;
    const AnimationValue s0 = sine.apply(base, 0.0);
    const AnimationValue sQuarter = sine.apply(base, 0.25);
    checkNear(s0.component(0), 1.0f, 1e-5f, "sine at t=0 adds 0");
    checkNear(sQuarter.component(0), 3.0f, 1e-4f, "sine quarter period adds amplitude");
    check(sine.apply(base, 0.25).nearlyEquals(sQuarter, 1e-6f), "sine deterministic repeat");

    // All modifier types produce finite deterministic values and same-seed equality.
    for (int ti = 0; ti < 8; ++ti) {
        AnimationModifier m;
        m.type = static_cast<AnimationModifierType>(ti);
        m.amplitude = glm::vec4(1.0f);
        m.frequency = 2.0f;
        m.seed = 1234;
        const AnimationValue a = m.apply(base, 1.234);
        const AnimationValue b = m.apply(base, 1.234);
        check(a.nearlyEquals(b, 1e-6f), "modifier deterministic at same time/seed");
        bool finite = true;
        for (int c = 0; c < 3; ++c)
            if (!std::isfinite(a.component(c))) finite = false;
        check(finite, "modifier output finite");
    }
    // Different seeds produce different random values.
    AnimationModifier r1;
    r1.type = AnimationModifierType::DeterministicRandom;
    r1.seed = 1;
    r1.frequency = 4.0f;
    AnimationModifier r2 = r1;
    r2.seed = 999;
    const bool differs = !r1.apply(base, 0.3).nearlyEquals(r2.apply(base, 0.3), 1e-6f);
    check(differs, "deterministic random differs by seed");
    // Sample-and-hold holds value inside a bucket and changes across buckets.
    r1.type = AnimationModifierType::DeterministicRandom;
    r1.frequency = 1.0f;
    check(r1.apply(base, 0.1).nearlyEquals(r1.apply(base, 0.2), 1e-6f),
          "deterministic random holds within bucket");
    // FBM acts like noise, circular moves XY, spring decays, multiply scales.
    AnimationModifier circ;
    circ.type = AnimationModifierType::Circular;
    circ.amplitude = glm::vec4(2.0f, 2.0f, 0.0f, 0.0f);
    circ.frequency = 1.0f;
    const AnimationValue c0 = circ.apply(AnimationValue::fromVec3(glm::vec3(0.0f)), 0.0);
    const AnimationValue c25 = circ.apply(AnimationValue::fromVec3(glm::vec3(0.0f)), 0.25);
    checkNear(c0.component(0), 2.0f, 1e-4f, "circular starts at +X radius");
    checkNear(c0.component(1), 0.0f, 1e-4f, "circular starts at Y=0");
    checkNear(c25.component(0), 0.0f, 1e-4f, "circular quarter at X=0");
    checkNear(c25.component(1), 2.0f, 1e-4f, "circular quarter at +Y radius");

    AnimationModifier spring;
    spring.type = AnimationModifierType::SpringDamping;
    spring.amplitude = glm::vec4(1.0f);
    spring.frequency = 1.0f;
    spring.damping = 2.0f;
    const float early = std::fabs(spring.apply(base, 0.0).component(0) - 1.0f);
    const float late = std::fabs(spring.apply(base, 2.0).component(0) - 1.0f);
    check(early > late, "spring damping decays over time");

    AnimationModifier mult;
    mult.type = AnimationModifierType::Sine;
    mult.blend = AnimationModifierBlend::Multiply;
    mult.amplitude = glm::vec4(0.0f);
    mult.offset = glm::vec4(0.0f);
    check(mult.apply(base, 0.0).nearlyEquals(base, 1e-4f), "multiply with zero amplitude keeps base");

    // Composable stack on a track.
    AnimationTrack track = makeScalarTrack(InterpolationMode::Linear);
    AnimationModifier add;
    add.type = AnimationModifierType::Sine;
    add.amplitude = glm::vec4(1.0f);
    add.frequency = 0.25f; // sin(pi/2 * t): at t=0 zero, at t=1 one
    track.modifiers.push_back(add);
    checkNear(evalScalar(track, 0.0), 0.0f, 1e-4f, "modifier stack at t=0");
    checkNear(evalScalar(track, 1.0), 11.0f, 1e-4f, "modifier stack adds at t=1");
    track.enabled = false;
    AnimationValue ignored;
    check(!track.evaluate(0.5, ignored), "disabled track does not evaluate");
}

void testPropertyRegistry() {
    AnimationPropertyRegistry reg;
    reg.registerBuiltins();
    check(reg.find("camera.position") != nullptr, "registry has camera.position");
    check(reg.find("camera.focalLength") != nullptr, "registry has camera.focalLength");
    check(reg.find("light.default.direction") != nullptr, "registry has light direction");
    check(reg.find("environment.clouds.coverage") != nullptr, "registry has cloud coverage");
    check(reg.find("settings.raycastPixelSize") != nullptr, "registry has render setting");
    check(reg.find("effects.smoke.enabled") != nullptr, "registry has smoke effect toggle");
    check(reg.find("effects.bullet.enabled") != nullptr, "registry has bullet effect toggle");
    check(reg.find("effects.particles.enabled") != nullptr, "registry has particle effect toggle");
    check(reg.find("effects.particles.ior") != nullptr, "registry has particle physics parameter");
    check(reg.descriptors().size() >= 60, "built-in property catalogue populated");
    const size_t before = reg.descriptors().size();
    AnimationPropertyDescriptor custom;
    custom.id = "custom.foo";
    custom.displayName = "Custom Foo";
    custom.category = "Custom";
    custom.type = AnimationValueType::Float;
    reg.registerProperty(custom);
    check(reg.descriptors().size() == before + 1, "new property registered without redesign");
    check(reg.find("custom.foo") != nullptr, "custom property findable by id");
    // Re-registering replaces in place.
    custom.displayName = "Renamed Foo";
    reg.registerProperty(custom);
    check(reg.descriptors().size() == before + 1, "re-register replaces descriptor");
    check(reg.find("custom.foo")->displayName == "Renamed Foo", "descriptor updated");
    reg.removeProperty("custom.foo");
    check(reg.find("custom.foo") == nullptr, "property removed");
}

void testCameraPresets() {
    for (int i = 0; i < static_cast<int>(CameraPreset::Count); ++i) {
        AnimationSequence seq;
        seq.durationSeconds = 5.0;
        seq.name = cameraPresetName(static_cast<CameraPreset>(i));
        CameraPresetFactory::apply(seq, static_cast<CameraPreset>(i),
                                   glm::vec3(10.0f, 20.0f, 30.0f),
                                   glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 5.0, true);
        const AnimationTrack* pos = seq.findTrack("camera.position");
        check(pos != nullptr, "camera preset creates cable position track");
        if (pos) {
            check(pos->keyframes.size() >= 2, "camera preset creates editable keyframes");
            AnimationValue p;
            check(pos->evaluate(0.0, p), "preset position track evaluates");
        }
        AnimationTrack* target = seq.findTrack("camera.target");
        if (target) {
            AnimationValue tv;
            check(target->evaluate(0.5 * seq.durationSeconds, tv), "preset target evaluates");
        }
    }
    AnimationSequence seq;
    CameraPresetFactory::apply(seq, CameraPreset::Orbit, glm::vec3(100.0f),
                               glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 4.0, true);
    check(seq.durationSeconds == 4.0, "preset applies duration");
    check(seq.camera.lookAtTargetActive, "orbit preset enables look-at target");
    const int firstCount = static_cast<int>(seq.tracks.size());
    CameraPresetFactory::apply(seq, CameraPreset::SlowDolly, glm::vec3(100.0f),
                               glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 4.0, true);
    check(seq.findTrack("camera.target") == nullptr,
          "preset replace prunes tracks not used by the new preset");
    CameraPresetFactory::apply(seq, CameraPreset::CloseUp, glm::vec3(100.0f),
                               glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 4.0, false);
    check(static_cast<int>(seq.tracks.size()) >= firstCount, "append mode does not remove tracks");
}

void testProjectSerializationAndSequences() {
    AnimationProject project;
    project.name = "Test Film";
    project.scenePath = "scenes/main.scene";
    project.sceneTitle = "Main";
    project.sceneContentVersion = 7;
    project.setFrameRate(30.0);
    project.durationSeconds = 6.0;
    project.looping = true;
    project.renderSettings.width = 1920;
    project.renderSettings.height = 1080;
    project.renderSettings.outputMode = OutputMode::Mp4;
    project.renderSettings.videoCodec = VideoCodec::H265;
    project.renderSettings.temporalSamples = 4;
    project.renderSettings.motionBlur = true;
    project.renderSettings.shutterAngleDeg = 172.8f;
    project.renderSettings.qualityPreset = RenderQualityPreset::HighQuality;
    project.renderSettings.crf = 16;
    project.renderSettings.bitrateKbps = 12000;
    project.renderSettings.resume = true;
    project.renderSettings.cacheEnabled = true;

    AnimationSequence& s1 = project.addSequence("Establishing");
    s1.durationSeconds = 2.0;
    s1.renderSettings = project.renderSettings;
    s1.camera.lookAtTargetActive = true;
    AnimationTrack& pos = s1.ensureTrack("camera.position", InterpolationMode::CatmullRom);
    pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(1.0f, 2.0f, 3.0f)));
    pos.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(4.0f, 5.0f, 6.0f)),
                    InterpolationMode::Hermite);
    AnimationModifier mod;
    mod.type = AnimationModifierType::Fbm;
    mod.seed = 42;
    mod.amplitude = glm::vec4(0.5f);
    pos.modifiers.push_back(mod);

    AnimationSequence& s2 = project.addSequence("Close-up");
    s2.durationSeconds = 4.0;
    s2.wallDestruction.enabled = true;
    s2.wallDestruction.wall.width = 4.5f;
    s2.wallDestruction.wall.seed = 77u;
    s2.wallDestruction.sphere.radius = 0.17f;
    s2.wallDestruction.fracture.seedCount = 19;
    s2.wallDestruction.fracture.randomSeed = 1234u;
    s2.wallDestruction.physics.solverIterations = 11;
    s2.wallDestruction.visual.dustIntensity = 0.65f;
    s2.realBrickDestruction.enabled = true;
    s2.realBrickDestruction.wall.seed = 919u;
    s2.realBrickDestruction.sphere.radius = 0.53f;
    s2.realBrickDestruction.structure.supportDelay = 0.61f;
    s2.realBrickDestruction.structure.crackSpeed = 0.72f;
    s2.realBrickDestruction.physics.solverIterations = 13;
    s2.realBrickDestruction.visual.dustIntensity = 0.58f;
    s2.transition.type = SequenceTransition::Type::CrossFade;
    s2.transition.durationSeconds = 0.75;
    AnimationTrack& fov = s2.ensureTrack("camera.fov");
    fov.addKeyframe(0.0, AnimationValue::fromFloat(60.0f));
    fov.addKeyframe(4.0, AnimationValue::fromFloat(35.0f));
    AnimationTrack& quat = s2.ensureTrack("camera.rotation");
    quat.addKeyframe(0.0, AnimationValue::fromQuat(glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
    quat.addKeyframe(1.0, AnimationValue::fromQuat(glm::angleAxis(0.5f, glm::vec3(0, 1, 0))));

    AudioTrack& at = project.audioTracks.emplace_back();
    at.name = "Music";
    at.gain = 0.8f;
    AudioClip clip;
    clip.name = "Theme";
    clip.path = "assets/audio/theme.wav";
    clip.startTime = 0.5;
    clip.trimStart = 0.25;
    clip.trimEnd = 4.0;
    clip.volume = 0.7f;
    clip.fadeIn = 0.3f;
    clip.fadeOut = 0.5f;
    clip.duration = 5.0;
    at.clips.push_back(clip);

    project.activeSequenceIndex = 1;
    project.renderSettings.width = 1920;
    project.renderSettings.height = 1080;

    check(std::fabs(project.combinedDuration() - 6.0) < 1e-9, "combined duration sums sequences");
    check(std::fabs(project.sequenceStartTime(1) - 2.0) < 1e-9, "second sequence starts at 2 s");
    double local = 0.0;
    check(project.sequenceAtGlobalTime(1.0, &local) == 0 && std::fabs(local - 1.0) < 1e-9,
          "global time maps into first sequence");
    check(project.sequenceAtGlobalTime(3.5, &local) == 1 && std::fabs(local - 1.5) < 1e-9,
          "global time maps into second sequence");
    std::unordered_map<std::string, AnimationValue> values;
    project.evaluateAtTime(3.5, values);
    check(values.find("camera.fov") != values.end(), "evaluateAtTime selects sequence tracks");
    checkNear(values["camera.fov"].component(0), 60.0f + (35.0f - 60.0f) * (1.5f / 4.0f),
              1e-3f, "sequence evaluation local time linear");

    AnimationClock clock;
    project.configureClock(clock);
    check(clock.frameRateNumerator() == 30 && clock.frameRateDenominator() == 1,
          "project configures clock rational rate");
    check(clock.frameCount() == 180, "6 s project = 180 frames at 30 fps");
    check(clock.looping(), "project loop flag applied");

    const uint64_t hashBefore = project.contentHash();
    const std::string json = project.serialize();
    check(json.find("vulkan-engine-animation-project") != std::string::npos,
          "serialized format identifier present");

    AnimationProject loaded;
    std::string error;
    check(loaded.deserialize(json, &error), "project deserialize succeeds");
    if (!error.empty()) std::fprintf(stderr, "deserialize error: %s\n", error.c_str());
    check(loaded.name == project.name, "project name round-trip");
    check(loaded.scenePath == project.scenePath, "scene path round-trip");
    check(loaded.sceneContentVersion == 7, "scene content version round-trip");
    check(loaded.frameRateNumerator == 30 && loaded.frameRateDenominator == 1,
          "frame rate round-trip");
    check(loaded.looping, "loop flag round-trip");
    check(loaded.renderSettings.width == 1920 && loaded.renderSettings.height == 1080,
          "resolution round-trip");
    check(loaded.renderSettings.outputMode == OutputMode::Mp4, "output mode round-trip");
    check(loaded.renderSettings.videoCodec == VideoCodec::H265, "codec round-trip");
    check(loaded.renderSettings.temporalSamples == 4, "temporal samples round-trip");
    check(loaded.renderSettings.motionBlur, "motion blur round-trip");
    checkNear(loaded.renderSettings.shutterAngleDeg, 172.8f, 1e-3f, "shutter angle round-trip");
    check(loaded.renderSettings.qualityPreset == RenderQualityPreset::HighQuality,
          "quality preset round-trip");
    check(loaded.renderSettings.crf == 16 && loaded.renderSettings.bitrateKbps == 12000,
          "encoder settings round-trip");
    check(loaded.renderSettings.cacheEnabled, "cache flag round-trip");
    check(loaded.sequences.size() == 2, "sequence count round-trip");
    check(!loaded.sequences[0].wallDestruction.enabled,
          "per-sequence wall destruction defaults disabled");
    check(!loaded.sequences[0].realBrickDestruction.enabled,
          "per-sequence real brick destruction defaults disabled");
    check(loaded.sequences[1].realBrickDestruction.enabled &&
              loaded.sequences[1].realBrickDestruction.wall.seed == 919u &&
              std::fabs(loaded.sequences[1].realBrickDestruction.sphere.radius - 0.53f) < 1e-5f &&
              std::fabs(loaded.sequences[1].realBrickDestruction.structure.supportDelay - 0.61f) < 1e-5f &&
              std::fabs(loaded.sequences[1].realBrickDestruction.structure.crackSpeed - 0.72f) < 1e-5f &&
              loaded.sequences[1].realBrickDestruction.physics.solverIterations == 13 &&
              std::fabs(loaded.sequences[1].realBrickDestruction.visual.dustIntensity - 0.58f) < 1e-5f,
          "per-sequence real brick masonry settings round-trip");
    check(loaded.sequences[1].wallDestruction.enabled,
          "per-sequence wall destruction enabled flag round-trip");
    checkNear(loaded.sequences[1].wallDestruction.wall.width, 4.5f, 1e-4f,
              "per-sequence wall width round-trip");
    check(loaded.sequences[1].wallDestruction.wall.seed == 77u,
          "per-sequence wall brick seed round-trip");
    checkNear(loaded.sequences[1].wallDestruction.sphere.radius, 0.17f, 1e-5f,
              "per-sequence sphere radius round-trip");
    check(loaded.sequences[1].wallDestruction.fracture.seedCount == 19 &&
          loaded.sequences[1].wallDestruction.fracture.randomSeed == 1234u,
          "per-sequence Voronoi fracture controls round-trip");
    check(loaded.sequences[1].wallDestruction.physics.solverIterations == 11 &&
          std::fabs(loaded.sequences[1].wallDestruction.visual.dustIntensity - 0.65f) < 1e-4f,
          "per-sequence physics/visual destruction controls round-trip");
    check(loaded.activeSequenceIndex == 1, "active sequence round-trip");
    if (loaded.sequences.size() == 2) {
        const AnimationSequence& l1 = loaded.sequences[0];
        check(l1.name == "Establishing", "sequence name round-trip");
        check(l1.camera.lookAtTargetActive, "camera config round-trip");
        const AnimationTrack* lp = l1.findTrack("camera.position");
        check(lp != nullptr && lp->keyframes.size() == 2, "track/keyframe count round-trip");
        if (lp) {
            check(lp->defaultInterpolation == InterpolationMode::CatmullRom,
                  "track interpolation round-trip");
            check(lp->keyframes[1].interpolation == InterpolationMode::Hermite,
                  "keyframe interpolation round-trip");
            check(lp->modifiers.size() == 1 && lp->modifiers[0].type == AnimationModifierType::Fbm &&
                  lp->modifiers[0].seed == 42, "modifier round-trip");
            checkNear(lp->keyframes[1].value.component(2), 6.0f, 1e-4f, "keyframe value round-trip");
        }
        const AnimationSequence& l2 = loaded.sequences[1];
        check(l2.transition.type == SequenceTransition::Type::CrossFade &&
              std::fabs(l2.transition.durationSeconds - 0.75) < 1e-6,
              "transition round-trip");
        const AnimationTrack* lq = l2.findTrack("camera.rotation");
        check(lq != nullptr && lq->keyframes.size() == 2, "quaternion track round-trip");
        if (lq) {
            AnimationValue qv;
            lq->evaluate(1.0, qv);
            checkNear(glm::length(qv.quat()), 1.0f, 1e-4f, "quaternion value round-trip normalized");
        }
    }
    check(loaded.audioTracks.size() == 1 && loaded.audioTracks[0].clips.size() == 1,
          "audio metadata round-trip");
    if (!loaded.audioTracks.empty() && !loaded.audioTracks[0].clips.empty()) {
        const AudioClip& c = loaded.audioTracks[0].clips[0];
        check(c.path == "assets/audio/theme.wav", "audio clip path round-trip");
        checkNear(static_cast<float>(c.startTime), 0.5f, 1e-5f, "audio clip start round-trip");
        checkNear(static_cast<float>(c.trimStart), 0.25f, 1e-5f, "audio trim start round-trip");
        checkNear(static_cast<float>(c.trimEnd), 4.0f, 1e-5f, "audio trim end round-trip");
        checkNear(c.volume, 0.7f, 1e-5f, "audio volume round-trip");
        checkNear(c.fadeIn, 0.3f, 1e-5f, "audio fade in round-trip");
        checkNear(c.fadeOut, 0.5f, 1e-5f, "audio fade out round-trip");
        checkNear(static_cast<float>(c.clipDuration()), 3.75f, 1e-4f, "clip duration calculation");
    }
    check(loaded.contentHash() == hashBefore, "content hash stable across round-trip");

    // Sequence operations.
    const size_t n = project.sequences.size();
    project.duplicateSequence(0);
    check(project.sequences.size() == n + 1, "duplicate sequence adds copy");
    project.moveSequence(0, 1);
    check(project.sequences[1].name == "Establishing", "move sequence reorders");
    check(project.removeSequence(0) && project.sequences.size() == n, "remove sequence");

    // Malformed / unsupported inputs fail cleanly.
    AnimationProject bad;
    std::string badError;
    check(!bad.deserialize("{not json", &badError), "malformed JSON rejected");
    check(!badError.empty(), "malformed JSON reports error");
    check(!bad.deserialize("{\"format\":\"vulkan-engine-animation-project\",\"version\":999}",
                           &badError), "future version rejected");
    check(!bad.deserialize("{\"format\":\"other\"}", &badError), "unknown format rejected");

    // Save/load file round-trip.
    const std::string path = "logs/animation-studio/test_project_roundtrip.anim.json";
    std::string fileError;
    check(project.saveToFile(path, &fileError), "save project file");
    AnimationProject fromFile;
    check(fromFile.loadFromFile(path, &fileError), "load project file");
    check(fromFile.name == project.name, "file round-trip name");

    // Content hash changes with edits.
    fromFile.name = "Changed";
    check(fromFile.contentHash() != loaded.contentHash(), "content hash changes on edit");
}

void testCrossfadeTimelineAndEvaluation() {
    // Overlap clamping must never create a triple overlap: the outgoing tail
    // of seq0 overlaps seq1 by 0.4 s, leaving seq1 with zero tail overlap for
    // the seq1->seq2 transition (clamped to max(0, dur1 - incomingOverlap)).
    {
        AnimationProject project;
        while (!project.sequences.empty()) project.sequences.pop_back();
        AnimationSequence& a = project.addSequence("A");
        a.durationSeconds = 1.0;
        a.transition.type = SequenceTransition::Type::CrossFade;
        a.transition.durationSeconds = 0.6;
        AnimationSequence& b = project.addSequence("B");
        b.durationSeconds = 0.4;
        b.transition.type = SequenceTransition::Type::CrossFade;
        b.transition.durationSeconds = 0.5;
        AnimationSequence& c = project.addSequence("C");
        c.durationSeconds = 0.5;
        checkNear(static_cast<float>(project.sequenceOverlap(0)), 0.4f, 1e-6f,
                  "crossfade overlap clamped by shorter incoming duration");
        checkNear(static_cast<float>(project.sequenceOverlap(1)), 0.0f, 1e-6f,
                  "crossfade overlap clamped to avoid triple overlap");
        checkNear(static_cast<float>(project.combinedDuration()), 1.5f, 1e-6f,
                  "combined duration shrinks by effective overlap only");
        checkNear(static_cast<float>(project.sequenceStartTime(1)), 0.6f, 1e-6f,
                  "incoming start time accounts for overlap");
        checkNear(static_cast<float>(project.sequenceStartTime(2)), 1.0f, 1e-6f,
                  "third sequence starts after clamped zero overlap");
        check(project.sequenceSampleCountAtTime(0.8) == 2,
              "only outgoing+incoming active inside overlap");
        check(project.sequenceSampleCountAtTime(1.0) == 1,
              "boundary after overlap has no triple sample");
    }

    // Two-sequence crossfade: sample count, local times, weights and value
    // evaluation inside and at the edges of the overlap.
    {
        AnimationProject project;
        while (!project.sequences.empty()) project.sequences.pop_back();
        AnimationSequence& a = project.addSequence("Outgoing");
        a.durationSeconds = 2.0;
        a.transition.type = SequenceTransition::Type::CrossFade;
        a.transition.durationSeconds = 0.5;
        AnimationTrack& af = a.ensureTrack("camera.fov", InterpolationMode::Linear);
        af.addKeyframe(0.0, AnimationValue::fromFloat(60.0f));
        af.addKeyframe(2.0, AnimationValue::fromFloat(60.0f));
        AnimationTrack& ap = a.ensureTrack("camera.position", InterpolationMode::Linear);
        ap.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.0f, 0.0f)));
        ap.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.0f, 0.0f)));
        AnimationSequence& b = project.addSequence("Incoming");
        b.durationSeconds = 1.0;
        b.transition.type = SequenceTransition::Type::Cut;
        AnimationTrack& bf = b.ensureTrack("camera.fov", InterpolationMode::Linear);
        bf.addKeyframe(0.0, AnimationValue::fromFloat(30.0f));
        bf.addKeyframe(1.0, AnimationValue::fromFloat(30.0f));
        AnimationTrack& bp = b.ensureTrack("camera.position", InterpolationMode::Linear);
        bp.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(10.0f, 0.0f, 0.0f)));
        bp.addKeyframe(1.0, AnimationValue::fromVec3(glm::vec3(10.0f, 0.0f, 0.0f)));

        checkNear(static_cast<float>(project.sequenceOverlap(0)), 0.5f, 1e-6f,
                  "two-sequence crossfade overlap");
        checkNear(static_cast<float>(project.combinedDuration()), 2.5f, 1e-6f,
                  "two-sequence crossfade combined duration");
        checkNear(static_cast<float>(project.sequenceStartTime(1)), 1.5f, 1e-6f,
                  "incoming starts at outgoing end minus overlap");
        check(project.sequenceSampleCountAtTime(1.25) == 1,
              "before overlap only outgoing active");
        check(project.sequenceSampleCountAtTime(1.5) == 2,
              "overlap start has two active samples");
        check(project.sequenceSampleCountAtTime(1.75) == 2,
              "overlap middle has two active samples");
        check(project.sequenceSampleCountAtTime(2.0) == 1,
              "after overlap only incoming active");

        int seq = -1;
        double local = 0.0, weight = 0.0;
        check(project.sequenceSampleAtTime(1.5, 0, seq, local, weight) &&
              seq == 0 && std::fabs(local - 1.5) < 1e-9 &&
              std::fabs(weight - 1.0) < 1e-9,
              "overlap start outgoing weight 1");
        check(project.sequenceSampleAtTime(1.5, 1, seq, local, weight) &&
              seq == 1 && std::fabs(local) < 1e-9 &&
              std::fabs(weight) < 1e-9,
              "overlap start incoming weight 0");
        check(project.sequenceSampleAtTime(1.75, 0, seq, local, weight) &&
              seq == 0 && std::fabs(local - 1.75) < 1e-9 &&
              std::fabs(weight - 0.5) < 1e-9,
              "overlap middle outgoing local time and half weight");
        check(project.sequenceSampleAtTime(1.75, 1, seq, local, weight) &&
              seq == 1 && std::fabs(local - 0.25) < 1e-9 &&
              std::fabs(weight - 0.5) < 1e-9,
              "overlap middle incoming local time and half weight");
        check(!project.sequenceSampleAtTime(1.75, 2, seq, local, weight) &&
              !project.sequenceSampleAtTime(1.75, -1, seq, local, weight),
              "out-of-range sample indices rejected");
        check(project.sequenceSampleAtTime(2.0, 0, seq, local, weight) &&
              seq == 1 && std::fabs(local - 0.5) < 1e-9 &&
              std::fabs(weight - 1.0) < 1e-9,
              "after overlap incoming only with full weight");
        check(project.sequenceSampleAtTime(2.75, 0, seq, local, weight) &&
              seq == 1 && std::fabs(local - 1.0) < 1e-9 &&
              std::fabs(weight - 1.0) < 1e-9,
              "past end clamps to last sequence and duration");

        std::unordered_map<std::string, AnimationValue> values;
        int evalSeq = -1;
        double evalLocal = 0.0;
        project.evaluateAtTime(1.75, values, &evalSeq, &evalLocal);
        check(evalSeq == 0 && std::fabs(evalLocal - 1.75) < 1e-9,
              "evaluateAtTime reports outgoing sequence/local time inside overlap");
        check(values.find("camera.fov") != values.end(),
              "evaluateAtTime outputs blended track");
        if (values.find("camera.fov") != values.end()) {
            checkNear(values["camera.fov"].component(0), 45.0f, 1e-3f,
                      "crossfade fov blends linearly at 50%");
        }
        if (values.find("camera.position") != values.end()) {
            checkNear(values["camera.position"].component(0), 5.0f, 1e-3f,
                      "crossfade vec3 position blends linearly at 50%");
        }
        project.evaluateAtTime(1.625, values);
        check(values.find("camera.fov") != values.end(),
              "evaluateAtTime outputs track at quarter weight");
        if (values.find("camera.fov") != values.end()) {
            checkNear(values["camera.fov"].component(0), 52.5f, 1e-3f,
                      "crossfade fov blends at 25% incoming weight");
        }
        project.evaluateAtTime(0.25, values);
        if (values.find("camera.fov") != values.end()) {
            checkNear(values["camera.fov"].component(0), 60.0f, 1e-3f,
                      "before overlap evaluates outgoing only");
        }
        project.evaluateAtTime(2.25, values);
        if (values.find("camera.fov") != values.end()) {
            checkNear(values["camera.fov"].component(0), 30.0f, 1e-3f,
                      "after overlap evaluates incoming only");
        }
    }
}

void testOverlayLayers() {
    const auto defaults = OverlayLayer::brandingDefaults();
    check(defaults.size() == 1, "branding overlay has one animated video banner layer");
    if (defaults.size() == 1) {
        const OverlayLayer& banner = defaults[0];
        check(banner.type == OverlayLayerType::Video && banner.enabled &&
              banner.videoPath == "assets/branding/developed-by-banner.webm",
              "branding banner is an enabled transparent video overlay");
        checkNear(banner.x, 0.0f, 1e-5f, "branding banner x 0");
        checkNear(banner.y, 0.0f, 1e-5f, "branding banner y 0");
        checkNear(banner.width, 0.0f, 1e-5f, "branding banner proportional width sentinel");
        checkNear(banner.height, 480.0f, 1e-5f, "branding banner 480 px height");
        check(banner.videoLoop && banner.videoStartSeconds == 0.0f,
              "branding banner loops from timeline zero");
        check(banner.blendMode == MaterialBlendMode::Screen,
              "branding banner defaults to Screen blend mode");
        check(!banner.chromaKey &&
              banner.chromaKeyColor == glm::vec3(0.0f, 1.0f, 0.0f),
              "branding banner is alpha-transparent with green key fields retained");
        checkNear(banner.chromaKeySimilarity, 0.60f, 1e-5f, "banner key similarity 0.60");
        checkNear(banner.chromaKeySmoothness, 0.20f, 1e-5f, "banner key smoothness 0.20");
        check(banner.validate(nullptr), "branding banner layer validates");
    }
    AnimationSequence seq;
    check(seq.overlayLayers.size() == 1, "new sequence receives branding overlay");
    OverlayLayer bad = defaults.empty() ? OverlayLayer{} : defaults[0];
    bad.opacity = 1.5f;
    std::string err;
    check(!bad.validate(&err), "overlay opacity > 1 rejected");
    bad = defaults.empty() ? OverlayLayer{} : defaults[0];
    bad.videoPath.clear();
    check(!bad.validate(&err), "video overlay without path rejected");
    bad = defaults.empty() ? OverlayLayer{} : defaults[0];
    bad.chromaKeySmoothness = 2.0f;
    check(!bad.validate(&err), "overlay chroma key smoothness > 1 rejected");
    bad = defaults.empty() ? OverlayLayer{} : defaults[0];
    bad.blendMode = static_cast<MaterialBlendMode>(99);
    check(!bad.validate(&err) && err.find("blendMode") != std::string::npos,
          "invalid overlay blend mode rejected");
    OverlayLayer badText;
    badText.type = OverlayLayerType::Text;
    badText.text = "bad";
    badText.fontSize = 0.0f;
    check(!badText.validate(&err), "text overlay zero font size rejected");
    OverlayLayer badWindow;
    badWindow.type = OverlayLayerType::Text;
    badWindow.text = "bad window";
    badWindow.startTimeSeconds = 3.0;
    badWindow.endTimeSeconds = 2.0;
    check(!badWindow.validate(&err), "overlay end before start rejected");
    badWindow.endTimeSeconds = 4.0;
    badWindow.fadeInSeconds = -1.0f;
    check(!badWindow.validate(&err), "overlay negative fade rejected");

    AnimationProject project;
    project.addSequence("Overlay Test");
    AnimationSequence& active = project.activeSequence();
    active.overlayLayers = defaults;
    active.overlayLayers[0].opacity = 0.5f;
    active.overlayLayers[0].chromaKeySimilarity = 0.42f;
    active.overlayLayers[0].videoLoop = false;
    OverlayLayer caption;
    caption.id = "caption";
    caption.name = "Caption";
    caption.type = OverlayLayerType::Text;
    caption.text = "line one\nline two";
    caption.fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
    caption.fontSize = 32.0f;
    caption.lineHeight = 32.0f;
    caption.x = 32.0f;
    caption.y = 32.0f;
    caption.blendMode = MaterialBlendMode::Multiply;
    caption.startTimeSeconds = 1.5;
    caption.endTimeSeconds = 4.5;
    caption.fadeInSeconds = 0.25f;
    caption.fadeOutSeconds = 0.40f;
    active.overlayLayers.push_back(caption);

    const std::string json = project.serialize();
    check(json.find("\"overlayLayers\"") != std::string::npos,
          "overlayLayers serialized into project JSON");
    check(json.find("\"type\": \"video\"") != std::string::npos,
          "video overlay type serialized");
    check(json.find("\"blendMode\": \"screen\"") != std::string::npos,
          "branding banner Screen blend mode serialized");
    check(json.find("\"blendMode\": \"multiply\"") != std::string::npos,
          "custom overlay blend mode serialized");
    check(json.find("\"videoPath\": \"assets/branding/developed-by-banner.webm\"") != std::string::npos,
          "video overlay path serialized");
    check(json.find("\"chromaKey\": false") != std::string::npos,
          "transparent video overlay chroma key setting serialized");
    AnimationProject round;
    check(round.deserialize(json, &err), "overlay project deserializes");
    check(round.activeSequence().overlayLayers.size() == 2,
          "overlay layers round-trip count");
    if (round.activeSequence().overlayLayers.size() == 2) {
        const OverlayLayer& banner = round.activeSequence().overlayLayers[0];
        const OverlayLayer& text = round.activeSequence().overlayLayers[1];
        check(banner.type == OverlayLayerType::Video &&
              banner.videoPath == "assets/branding/developed-by-banner.webm",
              "video overlay path round-trips");
        checkNear(banner.opacity, 0.5f, 1e-5f, "overlay opacity round-trips");
        check(!banner.videoLoop, "video loop setting round-trips");
        checkNear(banner.chromaKeySimilarity, 0.42f, 1e-5f,
                  "chroma key similarity round-trips");
        check(!banner.chromaKey &&
              banner.chromaKeyColor == glm::vec3(0.0f, 1.0f, 0.0f),
              "chroma key fields round-trip without enabling keying");
        check(banner.blendMode == MaterialBlendMode::Screen,
              "branding banner Screen blend mode round-trips");
        check(text.blendMode == MaterialBlendMode::Multiply,
              "custom overlay blend mode round-trips");
        check(text.text == "line one\nline two", "overlay text round-trips");
        checkNear(text.lineHeight, 32.0f, 1e-5f, "overlay font metrics round-trip");
        check(std::abs(text.startTimeSeconds - 1.5) < 1e-9 &&
                  std::abs(text.endTimeSeconds - 4.5) < 1e-9,
              "timed overlay start/end round-trip");
        checkNear(text.fadeInSeconds, 0.25f, 1e-5f,
                  "timed overlay fade-in round-trips");
        checkNear(text.fadeOutSeconds, 0.40f, 1e-5f,
                  "timed overlay fade-out round-trips");
    }
    const uint64_t hashBefore = project.contentHash();
    project.activeSequence().overlayLayers[0].opacity = 0.25f;
    check(project.contentHash() != hashBefore,
          "overlay edits change project content hash");

    // Older documents without overlayLayers keep the branding defaults; an
    // explicit empty array stays empty (editable/deletable per sequence).
    geojson::Value doc = animationJsonParseOrNull(json);
    geojson::Value legacyDoc = doc;
    geojson::Value* seqs = animationJsonMutableMember(legacyDoc, "sequences");
    check(seqs && seqs->isArray() && !seqs->array.empty(), "sequences present in JSON");
    if (seqs && seqs->isArray() && !seqs->array.empty()) {
        auto& obj = seqs->array[0].object;
        obj.erase(std::remove_if(obj.begin(), obj.end(),
                                 [](const auto& kv) { return kv.first == "overlayLayers"; }),
                  obj.end());
        AnimationProject legacy;
        check(legacy.deserialize(animationJsonString(legacyDoc), &err),
              "legacy project without overlayLayers loads");
        check(legacy.activeSequence().overlayLayers.size() == 1 &&
              legacy.activeSequence().overlayLayers[0].type == OverlayLayerType::Video,
              "legacy project receives default video banner overlay");
        geojson::Value clearedDoc = doc;
        geojson::Value* cseqs = animationJsonMutableMember(clearedDoc, "sequences");
        if (cseqs && cseqs->isArray() && !cseqs->array.empty()) {
            auto& cobj = cseqs->array[0].object;
            for (auto& kv : cobj) {
                if (kv.first == "overlayLayers") {
                    kv.second.type = geojson::Value::Type::Array;
                    kv.second.array.clear();
                }
            }
        }
        AnimationProject cleared;
        check(cleared.deserialize(animationJsonString(clearedDoc), &err),
              "project with empty overlayLayers loads");
        check(cleared.activeSequence().overlayLayers.empty(),
              "explicit empty overlayLayers array is preserved");
    }

    // Older documents without a blendMode field default the branding banner
    // video layer to Screen (brightening without darkening) and every other
    // overlay layer to Normal.
    auto eraseJsonMember = [](geojson::Value& object, const char* key) {
        object.object.erase(
            std::remove_if(object.object.begin(), object.object.end(),
                           [key](const auto& kv) { return kv.first == key; }),
            object.object.end());
    };
    {
        geojson::Value missingBlendDoc = doc;
        geojson::Value* mseqs =
            animationJsonMutableMember(missingBlendDoc, "sequences");
        if (mseqs && mseqs->isArray() && !mseqs->array.empty()) {
            geojson::Value* layers =
                animationJsonMutableMember(mseqs->array[0], "overlayLayers");
            if (layers && layers->isArray() && layers->array.size() == 2) {
                for (geojson::Value& layer : layers->array)
                    eraseJsonMember(layer, "blendMode");
                AnimationProject missingBlend;
                check(missingBlend.deserialize(animationJsonString(missingBlendDoc),
                                               &err),
                      "legacy overlay layers without blendMode load");
                const auto& mlayers =
                    missingBlend.activeSequence().overlayLayers;
                check(mlayers.size() == 2 &&
                          mlayers[0].blendMode == MaterialBlendMode::Screen &&
                          mlayers[1].blendMode == MaterialBlendMode::Normal,
                      "missing blendMode defaults branding-banner to Screen and others to Normal");
            } else {
                check(false, "legacy missing blendMode fixture layers present");
            }
        } else {
            check(false, "legacy missing blendMode fixture sequences present");
        }
    }
    {
        std::string badBlendJson = json;
        const std::string screenField = "\"blendMode\": \"screen\"";
        const size_t blendPos = badBlendJson.find(screenField);
        if (blendPos != std::string::npos) {
            badBlendJson.replace(blendPos, screenField.size(),
                                 "\"blendMode\": \"bogus\"");
            AnimationProject badBlend;
            std::string blendError;
            check(!badBlend.deserialize(badBlendJson, &blendError) &&
                      blendError.find("blendMode") != std::string::npos,
                  "invalid overlay blendMode string rejected");
        } else {
            check(false, "overlay blendMode fixture present in JSON");
        }
    }

    // Legacy default green-keyed MP4 branding overlays migrate on load to the
    // transparent VP9-alpha WebM banner; customized layers stay untouched.
    auto overlayLayerObject = [](geojson::Value& document) -> geojson::Value* {
        geojson::Value* seqs = animationJsonMutableMember(document, "sequences");
        if (!seqs || !seqs->isArray() || seqs->array.empty()) return nullptr;
        geojson::Value* layers =
            animationJsonMutableMember(seqs->array[0], "overlayLayers");
        if (!layers || !layers->isArray() || layers->array.empty()) return nullptr;
        return &layers->array[0];
    };
    auto setJsonString = [](geojson::Value& object, const char* key,
                            const std::string& value) {
        geojson::Value valueNode;
        valueNode.type = geojson::Value::Type::String;
        valueNode.string = value;
        animationJsonSetMember(object, key, std::move(valueNode));
    };
    auto setJsonBool = [](geojson::Value& object, const char* key, bool value) {
        geojson::Value valueNode;
        valueNode.type = geojson::Value::Type::Bool;
        valueNode.boolean = value;
        animationJsonSetMember(object, key, std::move(valueNode));
    };
    auto setJsonNumber = [](geojson::Value& object, const char* key,
                            double value) {
        geojson::Value valueNode;
        valueNode.type = geojson::Value::Type::Number;
        valueNode.number = value;
        animationJsonSetMember(object, key, std::move(valueNode));
    };
    geojson::Value legacyBannerDoc = doc;
    if (geojson::Value* layer = overlayLayerObject(legacyBannerDoc)) {
        setJsonString(*layer, "videoPath",
                      "assets/branding/developed-by-banner.mp4");
        setJsonBool(*layer, "chromaKey", true);
        animationJsonSetMember(*layer, "chromaKeyColor",
                               animationJsonVec3(glm::vec3(0.0f, 1.0f, 0.0f)));
        setJsonNumber(*layer, "chromaKeySimilarity", 0.60f);
        setJsonNumber(*layer, "chromaKeySmoothness", 0.20f);
        eraseJsonMember(*layer, "blendMode");
        AnimationProject migrated;
        check(migrated.deserialize(animationJsonString(legacyBannerDoc), &err),
              "legacy branding overlay project loads");
        check(migrated.activeSequence().overlayLayers.size() == 2,
              "legacy branding overlay layer count preserved");
        if (!migrated.activeSequence().overlayLayers.empty()) {
            const OverlayLayer& banner =
                migrated.activeSequence().overlayLayers[0];
            check(banner.videoPath ==
                      "assets/branding/developed-by-banner.webm" &&
                      !banner.chromaKey,
                  "legacy default branding overlay migrates to transparent WebM");
            check(banner.blendMode == MaterialBlendMode::Screen,
                  "legacy default branding overlay defaults to Screen blend mode");
            check(banner.chromaKeyColor == glm::vec3(0.0f, 1.0f, 0.0f),
                  "legacy branding migration keeps chroma fields for manual use");
        }
    } else {
        check(false, "legacy branding overlay fixture layer present");
    }
    {
        geojson::Value customBlendDoc = legacyBannerDoc;
        if (geojson::Value* layer = overlayLayerObject(customBlendDoc)) {
            setJsonString(*layer, "blendMode", "multiply");
            AnimationProject customProject;
            std::string customError;
            check(customProject.deserialize(animationJsonString(customBlendDoc),
                                            &customError),
                  "legacy branding overlay with custom blend mode loads");
            const auto& customLayers =
                customProject.activeSequence().overlayLayers;
            check(!customLayers.empty() &&
                      customLayers[0].videoPath ==
                          "assets/branding/developed-by-banner.webm" &&
                      !customLayers[0].chromaKey &&
                      customLayers[0].blendMode == MaterialBlendMode::Multiply,
                  "legacy branding migration preserves explicit custom blend mode");
        }
    }
    auto checkNotMigrated = [&](const char* what, auto&& mutate) {
        geojson::Value customDoc = legacyBannerDoc;
        geojson::Value* layer = overlayLayerObject(customDoc);
        check(layer != nullptr,
              "customized branding overlay fixture layer present");
        if (!layer) return;
        mutate(*layer);
        AnimationProject customProject;
        std::string customError;
        check(customProject.deserialize(animationJsonString(customDoc),
                                        &customError),
              "customized branding overlay project loads");
        const auto& customLayers = customProject.activeSequence().overlayLayers;
        check(!customLayers.empty() &&
                  customLayers[0].videoPath ==
                      "assets/branding/developed-by-banner.mp4" &&
                  customLayers[0].chromaKey,
              what);
    };
    checkNotMigrated("custom chroma similarity is not migrated",
                     [&](geojson::Value& layer) {
                         setJsonNumber(layer, "chromaKeySimilarity", 0.42f);
                     });
    checkNotMigrated("custom chroma smoothness is not migrated",
                     [&](geojson::Value& layer) {
                         setJsonNumber(layer, "chromaKeySmoothness", 0.35f);
                     });
    checkNotMigrated("custom chroma key colour is not migrated",
                     [&](geojson::Value& layer) {
                         animationJsonSetMember(
                             layer, "chromaKeyColor",
                             animationJsonVec3(glm::vec3(0.0f, 0.0f, 1.0f)));
                     });
    checkNotMigrated("custom layer id is not migrated",
                     [&](geojson::Value& layer) {
                         setJsonString(layer, "id", "custom-banner");
                     });
    {
        geojson::Value disabledKeyDoc = legacyBannerDoc;
        if (geojson::Value* layer = overlayLayerObject(disabledKeyDoc)) {
            setJsonBool(*layer, "chromaKey", false);
            AnimationProject customProject;
            std::string customError;
            check(customProject.deserialize(animationJsonString(disabledKeyDoc),
                                            &customError),
                  "disabled-key branding overlay project loads");
            const auto& customLayers =
                customProject.activeSequence().overlayLayers;
            check(!customLayers.empty() &&
                      customLayers[0].videoPath ==
                          "assets/branding/developed-by-banner.mp4" &&
                      !customLayers[0].chromaKey,
                  "layer with chroma key already off is not migrated");
        }
    }
    std::string badJson = json;
    const size_t typePos = badJson.find("\"type\": \"video\"");
    if (typePos != std::string::npos) {
        badJson.replace(typePos, std::string("\"type\": \"video\"").size(),
                        "\"type\": \"bogus\"");
        AnimationProject badDoc;
        check(!badDoc.deserialize(badJson, &err),
              "invalid overlay layer type rejected");
    }
}

void testSceneReferenceAndProjectPaths() {
    namespace fs = std::filesystem;
    const fs::path root = fs::current_path();
    AnimationProject project;
    project.ensureDefaultSequence();
    project.name = "Scene Reference Fixture";
    {
        geojson::Value keep;
        keep.type = geojson::Value::Type::String;
        keep.string = "preserved";
        animationJsonSetMember(project.sceneRecipe.sceneConfiguration, "keep", keep);
    }
    project.setSceneReference("assets/scenes/wall-destruction.vkscene",
                              "Wall Destruction", 7, "referenced");
    check(project.scenePath == "assets/scenes/wall-destruction.vkscene",
          "setSceneReference stores canonical .vkscene path");
    check(project.sceneTitle == "Wall Destruction",
          "setSceneReference stores scene title");
    check(project.sceneContentVersion == 7,
          "setSceneReference stores content version");
    check(project.sceneRecipe.sceneType == "referenced",
          "setSceneReference keeps referenced recipe type");
    check(project.sceneRecipe.sceneName == "Wall Destruction",
          "setSceneReference names referenced recipe");
    check(project.sceneReferencePath() == "assets/scenes/wall-destruction.vkscene",
          "sceneReferencePath reads scene.path");
    check(animationJsonMember(project.sceneRecipe.sceneConfiguration, "keep") != nullptr,
          "sourceScene metadata preserves unrelated sceneConfiguration keys");
    const auto* source = animationJsonMember(
        project.sceneRecipe.sceneConfiguration, "sourceScene");
    check(source && source->isObject(), "sourceScene object is created");
    check(source && animationJsonMember(*source, "path") &&
          animationJsonMember(*source, "path")->string ==
              "assets/scenes/wall-destruction.vkscene",
          "sourceScene.path mirrors scene.path");
    check(source && animationJsonMember(*source, "title") &&
          animationJsonMember(*source, "title")->string == "Wall Destruction",
          "sourceScene.title mirrors scene.title");
    check(source && animationJsonMember(*source, "contentVersion") &&
          animationJsonMember(*source, "contentVersion")->string == "7",
          "sourceScene.contentVersion mirrors scene.contentVersion");
    std::string serialized = project.serialize();
    check(serialized.find("\"sourceScene\"") != std::string::npos &&
          serialized.find("assets/scenes/wall-destruction.vkscene") != std::string::npos,
          "serialized project contains scene reference metadata");
    AnimationProject reloaded;
    std::string error;
    check(reloaded.deserialize(serialized, &error),
          "scene reference project round-trips");
    check(reloaded.sceneReferencePath() == "assets/scenes/wall-destruction.vkscene",
          "deserialized project keeps canonical scene reference");
    if (const auto* rsource = animationJsonMember(
            reloaded.sceneRecipe.sceneConfiguration, "sourceScene");
        rsource && rsource->isObject()) {
        check(animationJsonMember(*rsource, "path") &&
              animationJsonMember(*rsource, "path")->string ==
                  "assets/scenes/wall-destruction.vkscene",
              "deserialized sourceScene survives round-trip");
    } else {
        check(false, "deserialized sourceScene exists");
    }

    check(AnimationProject::canonicalSceneReferencePath(
              "brick-text-cinematic", root.string()) ==
              "assets/scenes/brick-text-cinematic.vkscene",
          "legacy bare scene type maps to assets/scenes .vkscene");
    check(AnimationProject::canonicalSceneReferencePath(
              "assets/scenes/wall-destruction.vkscene", root.string()) ==
              "assets/scenes/wall-destruction.vkscene",
          "canonical scene reference path is stable");
    check(AnimationProject::canonicalSceneReferencePath(
              "active_scene", root.string()) == "active_scene",
          "unknown bare scene id is not rewritten");
    check(AnimationProject::resolveSceneReferencePath(
              "wall-destruction", root.string()) ==
              "assets/scenes/wall-destruction.vkscene",
          "legacy scene type resolves to existing .vkscene");
    check(project.resolvedSceneReferencePath(root.string()) ==
              "assets/scenes/wall-destruction.vkscene",
          "project resolvedSceneReferencePath finds the .vkscene document");

    const fs::path tempRoot = root / "logs" / "animation-command-lab" /
        "project-path-fixture";
    std::error_code ec;
    fs::create_directories(tempRoot, ec);
    check(AnimationProject::animationProjectDirectory(tempRoot.string()) ==
              (tempRoot / "assets" / "animations").generic_string(),
          "default animation project directory is assets/animations");
    check(AnimationProject::animationProjectPath("demo.vkanim", tempRoot.string()) ==
              (tempRoot / "assets" / "animations" / "demo.vkanim").generic_string(),
          "animation project path joins assets/animations");
    const fs::path overrideDir = root / "logs" / "animation-command-lab" /
        "project-path-override";
    check(AnimationProject::animationProjectPath(
              "demo.vkanim", tempRoot.string(), overrideDir.string()) ==
              (overrideDir / "demo.vkanim").generic_string(),
          "VULKAN_ANIMATION_PROJECT_OUTPUT-style override redirects saved projects");
    check(AnimationProject::animationProjectPath(
              "demo.vkanim", tempRoot.string(), "custom-output") ==
              (tempRoot / "custom-output" / "demo.vkanim").generic_string(),
          "relative project output override resolves against repository root");

    const char* trackedProjects[] = {
        "brick_text_v050.vkanim",
        "procedural_biomes.vkanim",
        "matrix_sphere.vkanim",
        "brick_wall_destruction.vkanim",
        "real_brick_wall_destruction.vkanim",
    };
    for (const char* name : trackedProjects) {
        const fs::path path = root / "assets" / "animations" / name;
        check(fs::is_regular_file(path), "tracked .vkanim exists in assets/animations");
        AnimationProject tracked;
        if (tracked.loadFromFile(path.string(), &error)) {
            const std::string ref = tracked.sceneReferencePath();
            check(ref.rfind("assets/scenes/", 0) == 0,
                  "tracked .vkanim scene reference points into assets/scenes");
            check(!ref.empty() && fs::is_regular_file(root / ref),
                  "tracked .vkanim scene reference points to existing .vkscene");
            const auto* src = animationJsonMember(
                tracked.sceneRecipe.sceneConfiguration, "sourceScene");
            check(src && src->isObject() && animationJsonMember(*src, "path") &&
                  animationJsonMember(*src, "path")->string == ref,
                  "tracked .vkanim sourceScene matches scene.path");
            check(tracked.sequences.front().planetaryTrajectory.empty() &&
                      tracked.serialize().find("\"planetaryTrajectory\"") ==
                          std::string::npos,
                  "legacy tracked .vkanim has empty planetary trajectory and gains no field");
            if (std::string(name) != "brick_text_v050.vkanim") {
                // Legacy v0.5.0 brick project remains preserved as-is; every
                // other tracked animation uses the single 480 px transparent
                // VP9-alpha branding banner overlay (migrated from the legacy
                // green-keyed MP4 on load).
                const AnimationSequence& first = tracked.sequences.front();
                check(first.overlayLayers.size() == 1 &&
                      first.overlayLayers[0].id == "branding-banner" &&
                      first.overlayLayers[0].type == OverlayLayerType::Video &&
                      first.overlayLayers[0].x == 0.0f &&
                      first.overlayLayers[0].y == 0.0f &&
                      first.overlayLayers[0].width == 0.0f &&
                      std::abs(first.overlayLayers[0].height - 480.0f) < 1.0e-5f &&
                      !first.overlayLayers[0].chromaKey &&
                      first.overlayLayers[0].blendMode ==
                          MaterialBlendMode::Screen &&
                      first.overlayLayers[0].videoPath ==
                          "assets/branding/developed-by-banner.webm",
                      "tracked .vkanim carries the migrated transparent 480 px branding banner overlay with Screen blend");
            }
        } else {
            check(false, "tracked .vkanim loads");
        }
    }
}

void testPlanetaryTrajectoryProject() {
    PlanetaryFrameSystem frames;
    frames.setEarth(CelestialBodyState::earth(glm::dvec3(0.0)));
    frames.setMoon(CelestialBodyState::moon(glm::dvec3(0.0, 0.0, 384400000.0)));
    const PlanetaryTangentAnchor earthAnchor(
        PlanetaryBodyId::Earth,
        PlanetaryGeodeticCoordinate(38.7, -9.1, 120.0,
                                    kEarthPhysicalRadiusMeters));
    frames.setLocalTangentAnchor(earthAnchor);

    AnimationProject project;
    project.name = "Planetary trajectory project";
    project.setFrameRate(30.0);
    project.durationSeconds = 6.0;
    AnimationSequence& sequence = project.addSequence("Moon to Earth");
    sequence.durationSeconds = 6.0;
    const uint64_t emptyHash = project.contentHash();
    const std::string emptySerialized = project.serialize();
    check(emptySerialized.find("\"planetaryTrajectory\"") == std::string::npos,
          "empty planetary trajectory is omitted from .vkanim JSON");
    check(sequence.planetaryTrajectory.enabled &&
              sequence.planetaryTrajectory.empty(),
          "sequence default planetary trajectory is enabled and empty");
    PlanetaryCameraPose unusedPose;
    check(!sequence.evaluatePlanetaryTrajectory(0.0, frames, unusedPose),
          "empty sequence trajectory does not evaluate");

    PlanetaryTrajectoryKey keyA = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::MoonFixed,
        glm::dvec3(0.0, 0.0, -kMoonPhysicalRadiusMeters),
        glm::dvec3(0.0, 0.0, -10.0), glm::dvec3(0.0, 1.0, 0.0),
        55.0, 0.0);
    keyA.interpolation = InterpolationMode::EaseInOut;
    PlanetaryTrajectoryKey keyC = PlanetaryTrajectoryKey::fromLookAt(
        2.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0, 0.0, 192200000.0), glm::dvec3(0.0, 0.0, 0.0),
        glm::dvec3(0.0, 1.0, 0.0), 50.0, 1200.0);
    keyC.interpolation = InterpolationMode::EaseInOut;
    PlanetaryTrajectoryKey keyD = PlanetaryTrajectoryKey::fromLookAt(
        4.0, PlanetaryReferenceFrame::EarthFixed,
        earthAnchor.coordinate.toPlanetFixed() +
            earthAnchor.coordinate.tangentBasis() * glm::dvec3(0.0, 400000.0, 0.0),
        earthAnchor.coordinate.toPlanetFixed(), glm::dvec3(0.0, 1.0, 0.0),
        50.0, 500.0, &earthAnchor);
    keyD.interpolation = InterpolationMode::EaseInOut;
    PlanetaryTrajectoryKey keyE = PlanetaryTrajectoryKey::fromLookAt(
        6.0, PlanetaryReferenceFrame::LocalTangent,
        glm::dvec3(0.0, 10000.0, 0.0), glm::dvec3(0.0),
        glm::dvec3(0.0, 0.0, 1.0), 55.0, 20.0, &earthAnchor);
    keyE.interpolation = InterpolationMode::EaseInOut;
    sequence.planetaryTrajectory.addKey(keyA);
    sequence.planetaryTrajectory.addKey(keyC);
    sequence.planetaryTrajectory.addKey(keyD);
    sequence.planetaryTrajectory.addKey(keyE);

    std::string error;
    check(project.validate(&error), "project with planetary trajectory validates");
    check(project.contentHash() != emptyHash,
          "planetary trajectory participates in project content hash");
    const std::string serialized = project.serialize();
    check(serialized.find("\"planetaryTrajectory\"") != std::string::npos &&
              serialized.find("\"moon-fixed\"") != std::string::npos &&
              serialized.find("\"astronomical-inertial\"") != std::string::npos &&
              serialized.find("\"earth-fixed\"") != std::string::npos &&
              serialized.find("\"local-tangent\"") != std::string::npos &&
              serialized.find("\"planetRadiusMeters\"") != std::string::npos,
          ".vkanim JSON stores explicit trajectory frame and anchor data");
    check(serialized.find("\"octree\"") == std::string::npos &&
              serialized.find("\"gpuBuffer\"") == std::string::npos &&
              serialized.find("\"terrainCache\"") == std::string::npos,
          "planetary trajectory does not introduce octree/GPU/terrain payloads");

    PlanetaryRenderOrigin renderOrigin;
    PlanetaryCameraPose physical;
    check(sequence.evaluatePlanetaryTrajectory(3.0, frames, physical),
          "sequence planetary trajectory evaluates");
    check(renderOrigin.updateForCamera(physical.astronomicalPosition, frames),
          "render origin configures for planetary trajectory");
    PlanetaryCameraPose pose;
    check(sequence.evaluatePlanetaryTrajectory(3.0, frames, pose,
                                               &renderOrigin),
          "sequence planetary trajectory evaluates with render origin");
    PlanetaryCameraPose direct;
    check(sequence.planetaryTrajectory.evaluate(3.0, frames, direct,
                                                &renderOrigin),
          "direct trajectory evaluation succeeds");
    check(pose.valid && pose.astronomicalPosition == direct.astronomicalPosition &&
              pose.astronomicalOrientation == direct.astronomicalOrientation &&
              pose.hasRenderRelativePosition &&
              pose.renderRelativePosition == direct.renderRelativePosition,
          "AnimationSequence trajectory evaluation delegates exactly");

    AnimationProject loaded;
    check(loaded.deserialize(serialized, &error),
          "project with planetary trajectory deserializes");
    check(loaded.validate(&error),
          "deserialized planetary trajectory project validates");
    const AnimationSequence& loadedSequence = loaded.sequences.front();
    check(loadedSequence.planetaryTrajectory.keys.size() == 4 &&
              loadedSequence.planetaryTrajectory.keys[0].frame ==
                  PlanetaryReferenceFrame::MoonFixed &&
              loadedSequence.planetaryTrajectory.keys[1].frame ==
                  PlanetaryReferenceFrame::AstronomicalInertial &&
              loadedSequence.planetaryTrajectory.keys[2].frame ==
                  PlanetaryReferenceFrame::EarthFixed &&
              loadedSequence.planetaryTrajectory.keys[3].frame ==
                  PlanetaryReferenceFrame::LocalTangent &&
              loadedSequence.planetaryTrajectory.keys[3].hasAnchor,
          "deserialized project preserves trajectory frames and anchor");
    for (double time : {0.0, 0.75, 2.0, 3.0, 4.0, 5.5, 6.0}) {
        PlanetaryCameraPose originalPose;
        PlanetaryCameraPose loadedPose;
        check(sequence.planetaryTrajectory.evaluate(time, frames, originalPose) &&
                  loadedSequence.planetaryTrajectory.evaluate(time, frames,
                                                              loadedPose) &&
                  originalPose.astronomicalPosition ==
                      loadedPose.astronomicalPosition &&
                  originalPose.astronomicalOrientation ==
                      loadedPose.astronomicalOrientation &&
                  originalPose.frame == loadedPose.frame &&
                  originalPose.framePosition == loadedPose.framePosition,
              "deserialized trajectory evaluates identically at arbitrary times");
    }
    check(loaded.contentHash() == project.contentHash(),
          "planetary trajectory project content hash survives JSON round-trip");
    const std::string reserialized = loaded.serialize();
    check(reserialized.find("\"planetaryTrajectory\"") != std::string::npos,
          "reserialized project keeps planetary trajectory field");
    loaded.sequences.front().planetaryTrajectory.keys[1].position.x += 1.0;
    check(loaded.contentHash() != project.contentHash(),
          "trajectory key edits change project content hash");

    // Validation failures surface through AnimationProject::validate.
    AnimationProject invalidProject = project;
    invalidProject.sequences.front().planetaryTrajectory.keys[1].timeSeconds =
        invalidProject.sequences.front().planetaryTrajectory.keys[0].timeSeconds;
    std::string validationError;
    check(!invalidProject.validate(&validationError) &&
              validationError.find("planetary trajectory") != std::string::npos,
          "project validation rejects duplicate trajectory key times");
    invalidProject = project;
    invalidProject.sequences.front().planetaryTrajectory.keys[3].hasAnchor = false;
    validationError.clear();
    check(!invalidProject.validate(&validationError) &&
              validationError.find("planetary trajectory") != std::string::npos,
          "project validation rejects local-tangent key without anchor");

    // Disabled empty trajectory state is preserved explicitly for round-trip.
    AnimationProject disabledProject;
    disabledProject.addSequence("Disabled trajectory");
    disabledProject.sequences.front().planetaryTrajectory.enabled = false;
    const std::string disabledJson = disabledProject.serialize();
    check(disabledJson.find("\"planetaryTrajectory\"") != std::string::npos &&
              disabledJson.find("\"enabled\": false") != std::string::npos,
          "disabled empty trajectory serializes explicit disabled state");
    AnimationProject disabledLoaded;
    check(disabledLoaded.deserialize(disabledJson, &error) &&
              !disabledLoaded.sequences.front().planetaryTrajectory.enabled &&
              disabledLoaded.sequences.front().planetaryTrajectory.empty(),
          "disabled trajectory state round-trips");
}

void testLunarBodyReferenceProject() {
    PlanetaryFrameSystem frames;
    PlanetaryTangentAnchor anchor(PlanetaryBodyId::Moon,
                                  PlanetaryGeodeticCoordinate(
                                      0.0, 0.0, 0.0, kMoonPhysicalRadiusMeters));
    frames.setMoon(CelestialBodyState::moon(glm::dvec3(0.0),
                                            glm::dquat(1.0, 0.0, 0.0, 0.0)));

    AnimationProject project;
    project.name = "Lunar surface to orbit reference";
    project.addSequence("Lunar journey");
    AnimationSequence& sequence = project.activeSequence();
    sequence.durationSeconds = 200.0;
    sequence.planetaryTrajectory.enabled = true;
    sequence.planetaryTrajectory.addKey(PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::MoonFixed,
        glm::dvec3(1737400.0, 0.0, 0.0), glm::dvec3(0.0, 0.0, 0.0),
        glm::dvec3(0.0, 1.0, 0.0), 50.0, 0.0, &anchor));
    sequence.planetaryTrajectory.addKey(PlanetaryTrajectoryKey::fromLookAt(
        200.0, PlanetaryReferenceFrame::MoonFixed,
        glm::dvec3(8000000.0, 0.0, 0.0), glm::dvec3(0.0, 0.0, 0.0),
        glm::dvec3(0.0, 1.0, 0.0), 55.0, 1000.0, &anchor));

    // Disabled lunar block adds no .vkanim field.
    std::string error;
    const std::string withoutLunar = project.serialize();
    check(withoutLunar.find("\"lunarBody\"") == std::string::npos,
          "disabled lunar body reference is omitted from .vkanim");

    project.lunarBody.enabled = true;
    project.lunarBody.persistentBodyId = "moon";
    project.lunarBody.body = PlanetaryBodyId::Moon;
    project.lunarBody.radiusMeters = kMoonPhysicalRadiusMeters;
    project.lunarBody.terrainSeed = 1;
    project.lunarBody.startCoordinate = PlanetaryGeodeticCoordinate(
        0.0, 0.0, 0.0, kMoonPhysicalRadiusMeters);
    check(project.lunarBody.isValid(&error),
          "Animation Lab lunar body reference validates");
    check(project.validate(&error),
          "project with lunar body reference and trajectory validates");
    const std::string json = project.serialize();
    check(json.find("\"lunarBody\"") != std::string::npos &&
              json.find("\"body\": \"moon\"") != std::string::npos &&
              json.find("\"persistentBodyId\": \"moon\"") != std::string::npos &&
              json.find("\"terrainSeed\"") != std::string::npos &&
              json.find("\"maximumCellSizeMeters\"") != std::string::npos &&
              json.find("\"startCoordinate\"") != std::string::npos,
          "lunar body identity, physical/terrain parameters and start coordinate serialize");
    check(json.find("octree") == std::string::npos &&
              json.find("octreeNode") == std::string::npos &&
              json.find("gpuBuffers") == std::string::npos &&
              json.find("sdfCorners") == std::string::npos &&
              json.find("chunks") == std::string::npos &&
              json.find("triangles") == std::string::npos,
          ".vkanim never serializes generated lunar octree/GPU/terrain geometry");

    AnimationProject loaded;
    check(loaded.deserialize(json, &error),
          "project with lunar body reference deserializes");
    check(loaded.lunarBody.enabled &&
              loaded.lunarBody.persistentBodyId == "moon" &&
              loaded.lunarBody.body == PlanetaryBodyId::Moon &&
              loaded.lunarBody.terrainSeed == project.lunarBody.terrainSeed &&
              loaded.lunarBody.maximumCellSizeMeters ==
                  project.lunarBody.maximumCellSizeMeters &&
              std::fabs(loaded.lunarBody.startCoordinate.planetRadiusMeters -
                        kMoonPhysicalRadiusMeters) < 1e-6,
          "lunar body reference survives JSON round-trip");
    check(loaded.contentHash() == project.contentHash(),
          "lunar body reference participates in project content hash");

    // Deterministic seeking: direct frame evaluation equals sequential playback.
    PlanetaryRenderOrigin renderOrigin;
    PlanetaryCameraPose poseDirect;
    check(sequence.planetaryTrajectory.evaluateAtFrame(
              15, 30, 1, frames, poseDirect, &renderOrigin),
          "lunar reference trajectory evaluates at frame 15");
    PlanetaryCameraPose poseSequential;
    for (int frame = 0; frame <= 15; ++frame) {
        check(sequence.planetaryTrajectory.evaluateAtFrame(
                  frame, 30, 1, frames, poseSequential, &renderOrigin),
              "sequential frame trajectory evaluation succeeds");
    }
    check(poseSequential.astronomicalPosition ==
              poseDirect.astronomicalPosition &&
              poseSequential.astronomicalOrientation ==
                  poseDirect.astronomicalOrientation &&
              poseSequential.renderRelativePosition ==
                  poseDirect.renderRelativePosition,
          "direct frame seek equals sequential lunar playback bit-for-bit");

    AnimationProject invalid = project;
    invalid.lunarBody.body = PlanetaryBodyId::Earth;
    check(!invalid.validate(&error) &&
              error.find("lunarBody") != std::string::npos,
          "project validation rejects non-lunar body identity");
    invalid = project;
    invalid.lunarBody.maximumCellSizeMeters = 0.0f;
    error.clear();
    check(!invalid.validate(&error) &&
              error.find("lunarBody") != std::string::npos,
          "project validation rejects invalid lunar LOD parameters");
    check(json.find("\"lunarBody\"") != std::string::npos,
          "lunarBody block present for tamper test");
    geojson::Value root;
    std::string parseError;
    check(geojson::parse(json, root, parseError),
          "lunar project JSON parses for forbidden state rejection");
    geojson::Value badLunar;
    const geojson::Value* lunarNode = root.find("lunarBody");
    check(lunarNode != nullptr, "lunarBody node present");
    badLunar = *lunarNode;
    geojson::Value dummy;
    dummy.type = geojson::Value::Type::Array;
    badLunar.object.emplace_back("gpuBuffers", dummy);
    LunarBodyReference rejected;
    check(!LunarBodyReference::readJson(badLunar, rejected, &error),
          "lunar body reference rejects serialized GPU buffers");
}

void testEarthBodyReferenceProject() {
    PlanetaryFrameSystem frames;
    frames.setEarth(CelestialBodyState::earth(
        glm::dvec3(1.49e11, 0.0, 0.0),
        glm::dquat(1.0, 0.0, 0.0, 0.0)));
    frames.setMoon(CelestialBodyState::moon(
        glm::dvec3(1.49e11 + 3.844e8, 0.0, 0.0)));

    AnimationProject project;
    project.name = "Earth global approach reference";
    project.addSequence("Earth journey");
    AnimationSequence& sequence = project.activeSequence();
    sequence.durationSeconds = 120.0;
    sequence.planetaryTrajectory.enabled = true;
    const PlanetaryTangentAnchor earthAnchor(
        PlanetaryBodyId::Earth,
        PlanetaryGeodeticCoordinate(38.7, -9.1, 0.0,
                                    kEarthPhysicalRadiusMeters));
    sequence.planetaryTrajectory.addKey(PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::EarthFixed,
        glm::dvec3(400000.0, 0.0, 6800000.0), glm::dvec3(0.0, 0.0, 6371000.0),
        glm::dvec3(0.0, 1.0, 0.0), 55.0, 100.0, &earthAnchor));
    sequence.planetaryTrajectory.addKey(PlanetaryTrajectoryKey::fromLookAt(
        120.0, PlanetaryReferenceFrame::EarthFixed,
        glm::dvec3(480.0, 0.0, 6371500.0), glm::dvec3(0.0, 0.0, 6371000.0),
        glm::dvec3(0.0, 1.0, 0.0), 55.0, 0.0, &earthAnchor));

    std::string error;
    const std::string withoutEarth = project.serialize();
    check(withoutEarth.find("\"earthBody\"") == std::string::npos,
          "disabled Earth body reference is omitted from .vkanim");

    project.earthBody.enabled = true;
    project.earthBody.persistentBodyId = "earth";
    project.earthBody.body = PlanetaryBodyId::Earth;
    project.earthBody.radiusMeters = kEarthPhysicalRadiusMeters;
    project.earthBody.terrainSeed = 3;
    project.earthBody.mountainReliefScale = 1.2f;
    project.earthBody.baseOrientation = glm::dquat(0.92, 0.08, 0.37, -0.05);
    project.earthBody.rotationAngleRad = 0.5;
    project.earthBody.rotationRateRadPerSec = 1.5e-4;
    project.earthBody.destinationCoordinate = PlanetaryGeodeticCoordinate(
        38.7, -9.1, 25.0, kEarthPhysicalRadiusMeters);
    project.earthBody.startCoordinate = PlanetaryGeodeticCoordinate(
        48.0, -100.0, 0.0, kEarthPhysicalRadiusMeters);
    check(project.earthBody.isValid(&error),
          "Animation Lab Earth body reference validates");
    check(project.validate(&error),
          "project with Earth body reference and trajectory validates");
    const std::string json = project.serialize();
    check(json.find("\"earthBody\"") != std::string::npos &&
              json.find("\"body\": \"earth\"") != std::string::npos &&
              json.find("\"persistentBodyId\": \"earth\"") != std::string::npos &&
              json.find("\"destinationCoordinate\"") != std::string::npos &&
              json.find("\"baseOrientation\"") != std::string::npos &&
              json.find("\"rotationRateRadPerSec\"") != std::string::npos &&
              json.find("\"requireCameraVicinityRefinement\"") != std::string::npos &&
              json.find("\"maximumCellSizeMeters\"") != std::string::npos,
          "Earth body identity, radius, orientation/rotation, destination and refinement requirements serialize");
    check(json.find("octree") == std::string::npos &&
              json.find("gpuBuffers") == std::string::npos &&
              json.find("chunkPayloads") == std::string::npos &&
              json.find("globalMap") == std::string::npos &&
              json.find("triangles") == std::string::npos,
          ".vkanim never serializes generated Earth terrain/global map/GPU data");

    AnimationProject loaded;
    check(loaded.deserialize(json, &error),
          "project with Earth body reference deserializes");
    check(loaded.earthBody.enabled &&
              loaded.earthBody.persistentBodyId == "earth" &&
              loaded.earthBody.body == PlanetaryBodyId::Earth &&
              loaded.earthBody.terrainSeed == project.earthBody.terrainSeed &&
              std::fabs(loaded.earthBody.mountainReliefScale - 1.2f) < 1e-6f &&
              loaded.earthBody.requireCameraVicinityRefinement &&
              std::fabs(loaded.earthBody.rotationRateRadPerSec - 1.5e-4) < 1e-12 &&
              std::fabs(loaded.earthBody.destinationCoordinate.latitudeDeg -
                        38.7) < 1e-9,
          "Earth body reference survives JSON round-trip");
    check(loaded.contentHash() == project.contentHash(),
          "Earth body reference participates in project content hash");
    check(std::fabs(glm::dot(project.earthBody.orientationAtTime(0.0),
                             project.earthBody.orientationAtTime(20.0))) <
              0.999999999999,
          "Earth reference rotation state advances deterministically");
    check(project.earthBody.bodyStateAtTime(glm::dvec3(1.49e11, 0.0, 0.0), 10.0)
                  .isValid(),
          "Earth reference evaluates a valid body state at a frame time");

    // Direct frame seek equals sequential playback for the approach trajectory.
    PlanetaryCameraPose directPose;
    check(sequence.planetaryTrajectory.evaluateAtFrame(60, 30, 1, frames,
                                                       directPose),
          "Earth reference trajectory evaluates at frame 60");
    PlanetaryCameraPose sequentialPose;
    for (int frame = 0; frame <= 60; ++frame) {
        check(sequence.planetaryTrajectory.evaluateAtFrame(
                  frame, 30, 1, frames, sequentialPose),
              "sequential Earth trajectory evaluation succeeds");
    }
    check(sequentialPose.astronomicalPosition ==
              directPose.astronomicalPosition &&
              sequentialPose.astronomicalOrientation ==
                  directPose.astronomicalOrientation,
          "direct seek equals sequential Earth approach playback bit-for-bit");

    AnimationProject invalid = project;
    invalid.earthBody.body = PlanetaryBodyId::Moon;
    check(!invalid.validate(&error) &&
              error.find("earthBody") != std::string::npos,
          "project validation rejects non-Earth body identity");
    invalid = project;
    invalid.earthBody.maximumCellSizeMeters = 0.0f;
    error.clear();
    check(!invalid.validate(&error) &&
              error.find("earthBody") != std::string::npos,
          "project validation rejects invalid Earth refinement requirements");
    invalid = project;
    invalid.earthBody.radiusMeters = 1737400.0;
    error.clear();
    check(!invalid.validate(&error) &&
              error.find("earthBody") != std::string::npos,
          "project validation rejects non-6371km Earth radius");
    geojson::Value root;
    std::string parseError;
    check(geojson::parse(json, root, parseError),
          "Earth project JSON parses for forbidden state rejection");
    const geojson::Value* earthNode = root.find("earthBody");
    check(earthNode != nullptr, "earthBody node present");
    if (earthNode != nullptr) {
        geojson::Value badEarth = *earthNode;
        geojson::Value dummy;
        dummy.type = geojson::Value::Type::Array;
        badEarth.object.emplace_back("globalMap", dummy);
        EarthBodyReference rejected;
        check(!EarthBodyReference::readJson(badEarth, rejected, &error),
              "Earth body reference rejects serialized terrain/GPU state");
    }
}
}  // namespace

int main() {
    testInterpolationModes();
    testKeyframeOperations();
    testModifiers();
    testPropertyRegistry();
    testCameraPresets();
    testProjectSerializationAndSequences();
    testCrossfadeTimelineAndEvaluation();
    testOverlayLayers();
    testSceneReferenceAndProjectPaths();
    testPlanetaryTrajectoryProject();
    testLunarBodyReferenceProject();
    testEarthBodyReferenceProject();
    std::printf("animation project test: %d checks, %d failure(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
