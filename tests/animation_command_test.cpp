// Automated CPU tests for the command-driven Animation Lab: serialization,
// validation, lifecycle/order/dependencies, deterministic replay/seek/undo/
// redo, fixed-step simulation, Scene Recipe reconstruction, brush snapshots,
// v2 project/asset export, v1 migration and command-log/no-octree inspection.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <array>
#include <filesystem>
#include <functional>
#include <unordered_map>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include <glm/gtc/quaternion.hpp>

#include "src/commands/animation/AnimationCommandFactory.hpp"
#include "src/commands/animation/SubmitAnimationCommand.hpp"
#include "src/core/animation/AnimationCommandLog.hpp"
#include "src/core/animation/AnimationCommandRegistry.hpp"
#include "src/core/animation/AnimationCommandRuntime.hpp"
#include "src/core/animation/AnimationCpuSceneHost.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationLogicalCheckpoint.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/commands/CommandManager.hpp"
#include "src/core/events/EventManager.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"
#include "src/geometry/sdf/composition/CompositeBrush.hpp"
#include "src/app/commands/CommandRouter.hpp"
#include "src/events/animation/AnimationCommandSubmittedEvent.hpp"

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
void checkNear(double actual, double expected, double eps, const char* what) {
    ++gChecks;
    if (!(std::fabs(actual - expected) <= eps)) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (got %.8f, expected %.8f)\n", what, actual, expected);
    }
}
geojson::Value obj() { geojson::Value v; v.type = geojson::Value::Type::Object; return v; }
geojson::Value arr() { geojson::Value v; v.type = geojson::Value::Type::Array; return v; }
geojson::Value num(double n) { geojson::Value v; v.type = geojson::Value::Type::Number; v.number = n; return v; }
geojson::Value str(const std::string& s) { geojson::Value v; v.type = geojson::Value::Type::String; v.string = s; return v; }
geojson::Value flag(bool b) { geojson::Value v; v.type = geojson::Value::Type::Bool; v.boolean = b; return v; }
geojson::Value vec3(double x, double y, double z) { geojson::Value a = arr(); a.array = {num(x), num(y), num(z)}; return a; }

AnimationSceneRecipe makeRecipe() {
    AnimationSceneRecipe r;
    r.sceneType = "empty";
    r.sceneName = "Deterministic Recipe";
    r.worldSize = 512.0f;
    r.chunkSize = 64.0f;
    r.seed = 4242;
    animationJsonSetMember(r.sceneConfiguration, "description", str("unit test scene"));
    animationJsonSetMember(r.terrainConfiguration, "generator", str("heightfield"));
    animationJsonSetMember(r.terrainConfiguration, "seed", num(4242));
    animationJsonSetMember(r.terrainConfiguration, "octaves", num(4));
    animationJsonSetMember(r.initialEnvironment, "sky", obj());
    geojson::Value* sky = animationJsonMutableMember(r.initialEnvironment, "sky");
    animationJsonSetMember(*sky, "warmth", num(0.25));
    animationJsonSetMember(r.initialEnvironment, "weather", obj());
    geojson::Value* weather = animationJsonMutableMember(r.initialEnvironment, "weather");
    animationJsonSetMember(*weather, "preset", str("PartlyCloudy"));
    animationJsonSetMember(*weather, "season", str("Summer"));
    animationJsonSetMember(*weather, "timeOfDay", str("Afternoon"));
    animationJsonSetMember(r.proceduralSeeds, "terrain", num(4242));
    animationJsonSetMember(r.proceduralSeeds, "forest", num(77));
    animationJsonSetMember(r.materials, "wood", obj());
    animationJsonSetMember(r.materials, "wood", obj());
    geojson::Value wood = obj(); animationJsonSetMember(wood, "roughness", num(0.7));
    animationJsonSetMember(r.materials, "wood", wood);
    geojson::Value layer = obj();
    animationJsonSetMember(layer, "layerId", str("2"));
    animationJsonSetMember(layer, "name", str("Water"));
    animationJsonSetMember(layer, "renderer", str("Water"));
    animationJsonSetMember(layer, "enabled", flag(true));
    r.dynamicLayers.push_back(layer);
    geojson::Value objectDecl = obj();
    animationJsonSetMember(objectDecl, "objectId", str("rock_1"));
    animationJsonSetMember(objectDecl, "kind", str("rock"));
    animationJsonSetMember(objectDecl, "translate", vec3(1, 2, 3));
    r.objects.push_back(objectDecl);
    r.requiredFeatures = {"vulkan1.3", "synchronization2"};
    animationJsonSetMember(r.dependencyVersions, "engine", str("0.1.0"));
    return r;
}

AnimationSimulationConfig makeSim() {
    AnimationSimulationConfig s;
    s.fixedTimeStep = 1.0 / 60.0;
    s.seed = 1234567;
    s.deterministic = true;
    s.checkpointsEnabled = true;
    animationJsonSetMember(s.weather, "preset", str("Rain"));
    animationJsonSetMember(s.weather, "season", str("Summer"));
    animationJsonSetMember(s.weather, "timeOfDay", str("Afternoon"));
    animationJsonSetMember(s.weather, "rain", num(0.8));
    animationJsonSetMember(s.weather, "variation", num(0.05));
    animationJsonSetMember(s.wind, "speed", num(1.2));
    animationJsonSetMember(s.wind, "amplitude", num(22.0));
    animationJsonSetMember(s.water, "waveAmplitude", num(2.5));
    animationJsonSetMember(s.clouds, "coverage", num(0.85));
    animationJsonSetMember(s.fog, "density", num(0.00008));
    animationJsonSetMember(s.snow, "amount", num(0.2));
    animationJsonSetMember(s.dayNight, "enabled", flag(true));
    animationJsonSetMember(s.dayNight, "secondsPerDay", num(600.0));
    animationJsonSetMember(s.dayNight, "startHour", num(8.0));
    return s;
}

BrushEntry makeRichBrush() {
    BrushEntry b;
    b.sdfType = 5;
    b.brushMode = 0;
    b.targetLayer = 0;
    b.materialIndex = 3;
    b.textureMixerId = 2;
    b.textureMixerBrush = 7;
    b.textureMixerBlend = 0.35f;
    b.scale = glm::vec3(12.0f, 34.0f, 56.0f);
    b.translate = glm::vec3(1.5f, -2.5f, 3.5f);
    b.yaw = 12.0f; b.pitch = -8.0f; b.roll = 4.0f;
    b.rot = glm::normalize(glm::angleAxis(0.4f, glm::vec3(0.3f, 1.0f, 0.2f)));
    b.snapTranslation = glm::vec3(0.1f, 0.2f, 0.3f);
    b.surfaceNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    b.minSize = 4.5f;
    b.useEffect = true;
    b.effectType = 2;
    b.effectAmplitude = 19.0f;
    b.effectFrequency = 0.012f;
    b.effectThreshold = 0.2f;
    b.effectCellSize = 32.0f;
    b.effectBrightness = 0.1f;
    b.effectContrast = 1.3f;
    b.capsuleA = glm::vec3(0, -2, 0); b.capsuleB = glm::vec3(0, 2, 0);
    b.capsuleRadius = 1.25f;
    b.torusRadii = glm::vec2(3.0f, 1.5f);
    b.taperedCylinderRadii = glm::vec2(1.0f, 2.0f);
    b.taperedCapsuleRadii = glm::vec2(2.0f, 1.0f);
    b.prismSides = 8; b.prismRadius = 4.0f; b.prismHalfDepth = 2.0f;
    b.sweepMode = true;
    b.previousTranslate = glm::vec3(0.5f, 0.5f, 0.5f);
    b.useSecondarySdf = true;
    b.secondarySdfType = 7;
    b.secondarySdfOperation = SecondarySdfOperation::Union;
    b.secondarySdfDisplacement = 3.2f;
    b.secondarySdfRepeat = 28.0f;
    b.secondarySdfSegmentTime = 1.25f;
    b.secondarySdfVelocity = glm::vec3(1, 2, 3);
    b.secondarySdfIntensity = 0.65f;
    b.secondarySdfRadius = 5.0f;
    b.secondarySdfHeight = 9.0f;
    b.secondarySdfTopRadius = 2.0f;
    b.secondarySdfVariation = 0.4f;
    b.secondarySdfAxis = glm::vec3(0, 0, 1);
    b.secondarySdfAxisMode = 2;
    b.secondarySdfCaps = false;
    b.secondarySdfTargetType = 3;
    b.secondarySdfBlend = 0.42f;
    b.secondarySdfBlendEasing = 1.5f;
    b.secondarySdfBlendRamp = 0.25f;
    b.secondarySdfBlendRampOffset = 0.1f;
    b.secondarySdfBlendRampLength = 0.8f;
    b.secondarySdfTargetRadius = 6.0f;
    b.secondarySdfTargetHeight = 11.0f;
    b.secondarySdfTargetTopRadius = 2.5f;
    b.renderEnabled = false;
    b.opacity = 0.85f;
    b.hsv = glm::vec3(120.0f, 0.6f, 0.8f);
    b.svgPath = "assets/svg/custom_shape.svg";
    b.svgTintFromFill = false;
    b.useInterpolation = true;
    b.interpolationFactor = 0.3f;
    b.interpolationTarget.sdfType = 6;
    b.interpolationTarget.scale = glm::vec3(9.0f, 8.0f, 7.0f);
    b.interpolationTarget.translate = glm::vec3(-3.0f, 2.0f, 1.0f);
    b.interpolationTarget.yaw = 15.0f;
    b.interpolationTarget.minSize = 2.5f;
    b.interpolationTarget.capsuleRadius = 0.75f;
    b.interpolationTarget.torusRadii = glm::vec2(2.0f, 1.0f);
    b.interpolationTarget.prismSides = 5;
    b.interpolationTarget.sweepMode = true;
    b.interpolationTarget.previousTranslate = glm::vec3(1, 1, 1);
    b.interpolationTarget.svgPath = "assets/svg/target.svg";
    b.useComposite = true;
    CompositePrimitive p0;
    p0.sdfType = 3; p0.scale = glm::vec3(10.0f); p0.translate = glm::vec3(-2, 0, 0);
    p0.materialIndex = 1; p0.useEffect = true; p0.effectType = 1;
    p0.effectAmplitude = 2.0f; p0.effectFrequency = 0.02f; p0.hsv = glm::vec3(30, 0.5f, 0.5f);
    CompositePrimitive p1 = p0;
    p1.sdfType = 1; p1.scale = glm::vec3(6.0f); p1.translate = glm::vec3(3, 1, 0);
    p1.prismSides = 7; p1.prismRadius = 1.5f; p1.prismHalfDepth = 0.8f;
    const uint32_t i0 = b.composite.addPrimitive(p0);
    const uint32_t i1 = b.composite.addPrimitive(p1);
    std::array<BrushOperand, 2> operands{BrushOperand::primitive(i0), BrushOperand::primitive(i1)};
    SmoothOperationParameters smooth; smooth.k = 0.75f;
    const uint32_t op = b.composite.addOperation(CompositeOperationType::SmoothUnion,
                                                 operands, smooth);
    b.composite.setRoot(BrushOperand::operation(op));
    return b;
}

void testCommandDataAndRegistry() {
    AnimationCommand cmd;
    cmd.id = "cmd_000007";
    cmd.type = "ConfigureSky";
    cmd.schemaVersion = 1;
    cmd.timeSeconds = 1.25;
    cmd.frameIndex = 37;
    cmd.sequence = 7;
    cmd.target = "sky";
    cmd.parameters = obj();
    animationJsonSetMember(cmd.parameters, "warmth", num(0.75));
    cmd.dependencies = {"cmd_b", "cmd_a", "cmd_a"};
    cmd.sortDependencies();
    cmd.randomSeed = 9876543210ull;
    cmd.description = "Warm sunset";
    cmd.group = "Environment";
    cmd.metadata = obj();
    animationJsonSetMember(cmd.metadata, "author", str("unit-test"));
    cmd.enabled = true;
    cmd.recorded = true;
    cmd.status = AnimationCommandStatus::Completed;
    cmd.validationInfo = "validated";

    JsonWriter w;
    cmd.writeJson(w);
    geojson::Value node = animationJsonParseOrNull(w.str());
    check(node.isObject(), "command serializes to JSON object");
    AnimationCommand read;
    std::string error;
    check(AnimationCommand::readJson(node, read, &error), "command deserializes");
    check(read.id == cmd.id && read.type == cmd.type && read.sequence == 7, "command identity round-trip");
    checkNear(read.timeSeconds, 1.25, 1e-12, "command time round-trip");
    check(read.frameIndex == 37 && read.target == "sky", "command frame/target round-trip");
    check(read.randomSeed == 9876543210ull, "command uint64 seed preserved");
    check(read.dependencies.size() == 2 && read.dependencies[0] == "cmd_a", "command dependency sort/dedupe");
    check(read.description == "Warm sunset" && read.group == "Environment", "command metadata strings round-trip");
    check(read.status == AnimationCommandStatus::Completed, "command status round-trip");
    check(read.contentHash() == cmd.contentHash(), "command content hash stable");

    AnimationCommand bad = cmd;
    bad.id.clear();
    check(!bad.validBasic(&error), "empty command id rejected");
    bad = cmd; bad.timeSeconds = -1.0;
    check(!bad.validBasic(&error), "negative command time rejected");

    AnimationCommandRegistry registry;
    AnimationCommandRegistry::Entry future;
    future.type = "FutureCommand";
    future.schemaVersion = 2;
    future.validate = [](const AnimationCommand&, std::string*) { return true; };
    future.execute = [](AnimationSceneHost&, const AnimationCommand&, std::string*) { return true; };
    future.migrate = [](AnimationCommand& c, std::string*) {
        c.description += " migrated";
        return true;
    };
    registry.registerCommand(future);
    check(registry.isRegistered("FutureCommand"), "custom registry registration");
    AnimationCommand old;
    old.type = "FutureCommand"; old.schemaVersion = 1; old.id = "f1";
    check(registry.migrateCommand(old, &error) && old.schemaVersion == 2 &&
          old.description.find("migrated") != std::string::npos, "command schema migration hook");
    old.schemaVersion = 3;
    check(!registry.validateCommand(old, &error) && error.find("schema version") != std::string::npos,
          "unsupported command schema version explicit error");
    AnimationCommand unknown = cmd; unknown.type = "UnknownMoonCommand";
    check(!registry.validateCommand(unknown, &error) &&
          error.find("unsupported command type") != std::string::npos,
          "unsupported command type explicit error");

    AnimationCommandRegistry builtins = AnimationCommandRegistry::withBuiltins();
    for (const char* type : {"CreateScene", "ConfigureScene", "GenerateTerrain", "AddLayer",
                             "CreateObject", "CreateBrush", "EditBrush", "MoveBrush",
                             "RotateBrush", "ScaleBrush", "SetBrushOperation", "SetBrushFalloff",
                             "SetBrushMaterial", "ApplyBrush", "RemoveBrush", "ConfigureSky",
                             "ConfigureAtmosphere", "ConfigureClouds", "ConfigureWind",
                             "ConfigureWeather", "ConfigureWater", "SetWeatherPreset",
                             "SetTimeOfDay", "SetSeason", "ConfigureRenderSettings", "SetCameraPose"}) {
        check(builtins.isRegistered(type), type);
    }
}

void testCommandLogOrderingAndDependencies() {
    AnimationCommandLog log;
    AnimationCommand a = AnimationCommandFactory::make(
        "ConfigureSky", "sky", obj(), 2.0, 60, 5, "b first", "Env");
    a.id = "cmd_b";
    AnimationCommand b = AnimationCommandFactory::make(
        "ConfigureSky", "sky", obj(), 2.0, 60, 2, "a second", "Env");
    b.id = "cmd_a";
    check(log.add(a), "add same-time command b");
    check(log.add(b), "add same-time command a");
    check(log.idsInOrder().size() == 2 && log.idsInOrder()[0] == "cmd_a",
          "same-time commands ordered by sequence");
    check(!log.add(a), "duplicate command id rejected");

    std::string dupId;
    check(log.duplicate("cmd_a", &dupId) && log.contains(dupId), "duplicate command creates stable id");
    check(log.indexOf(dupId) > log.indexOf("cmd_a"), "duplicate keeps chronological order");

    AnimationCommand edit = *log.find(dupId);
    edit.group = "Copied";
    edit.dependencies = {"cmd_a"};
    check(log.edit(dupId, edit), "edit command record");
    check(log.groupOf("Copied").size() == 1, "command group query");

    const int indexA = log.indexOf("cmd_a");
    check(log.moveToIndex(dupId, indexA), "reorder same-time command");
    check(log.idsInOrder()[0] == dupId, "reorder applied within timestamp group");
    check(log.setEnabled("cmd_b", false), "disable command");
    check(log.find("cmd_b")->status == AnimationCommandStatus::Pending, "status independent until reset");

    std::vector<const AnimationCommand*> order;
    std::string error;
    check(log.executionOrder(order, &error) && order.size() == 2, "execution order skips disabled");
    check(order[0]->id == "cmd_a" && order[1]->id == dupId, "execution order respects dependency");
    (void)order;

    // Missing dependency / cycle / timeline validation.
    AnimationCommandLog badLog;
    AnimationCommand c = AnimationCommandFactory::make("ConfigureSky", "sky", obj(), 0.0, 0);
    c.id = "c1"; c.sequence = 1; c.dependencies = {"missing"};
    check(badLog.add(c), "add command with missing dep");
    check(!badLog.executionOrder(order, &error) && error.find("missing command") != std::string::npos,
          "missing dependency detected");

    AnimationCommandLog cycleLog;
    AnimationCommand c1 = AnimationCommandFactory::make("ConfigureSky", "sky", obj(), 0.0, 0);
    c1.id = "c1"; c1.sequence = 1; c1.dependencies = {"c2"};
    AnimationCommand c2 = AnimationCommandFactory::make("ConfigureSky", "sky", obj(), 0.0, 1);
    c2.id = "c2"; c2.sequence = 2; c2.dependencies = {"c1"};
    check(cycleLog.add(c1) && cycleLog.add(c2), "add cycle commands");
    check(!cycleLog.executionOrder(order, &error) && error.find("cycle") != std::string::npos,
          "dependency cycle detected");

    // Timeline/frame consistency validation through registry.
    AnimationCommandLog timeLog;
    AnimationCommand off = AnimationCommandFactory::make("ConfigureSky", "sky", obj(), 1.0, 100);
    off.sequence = 1;
    check(timeLog.add(off), "add frame-mismatched command");
    const AnimationCommandRegistry reg = AnimationCommandRegistry::withBuiltins();
    check(!timeLog.validate(reg, 30.0, 5.0, &error) &&
          error.find("frame/time mismatch") != std::string::npos,
          "command frame/time consistency validated");
}

void testRuntimeReplaySeekUndoRedoAndSimulation() {
    AnimationSceneRecipe recipe = makeRecipe();
    AnimationSimulationConfig sim = makeSim();
    AnimationCpuSceneHost host;
    AnimationCommandLog log;

    auto addSimple = [&](const char* type, const std::string& target, geojson::Value params,
                         double time, int64_t frame, uint64_t seq,
                         const std::string& group = "") {
        AnimationCommand c = AnimationCommandFactory::make(type, target, std::move(params),
                                                           time, frame, seq, type, group);
        return c;
    };
    AnimationCommand addLayer = addSimple("AddLayer", "layer_10",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "layerId", str("layer_10"));
             animationJsonSetMember(p, "name", str("Details")); animationJsonSetMember(p, "renderer", str("Solid")); return p; }(),
        0.0, 0, 1, "Scene");
    AnimationCommand sky1 = addSimple("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(0.1)); return p; }(),
        0.0, 0, 2, "Env");
    AnimationCommand disabledSky = addSimple("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(9.9)); return p; }(),
        0.0, 0, 3, "Env");
    disabledSky.enabled = false;
    AnimationCommand terrain = addSimple("GenerateTerrain", "terrain",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "generator", str("noise"));
             animationJsonSetMember(p, "seed", num(42)); return p; }(),
        0.25, 8, 4, "Scene");
    AnimationCommand sky2 = addSimple("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(0.9)); return p; }(),
        0.5, 15, 5, "Env");
    AnimationCommand object = addSimple("CreateObject", "rock_2",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "objectId", str("rock_2"));
             animationJsonSetMember(p, "kind", str("boulder"));
             animationJsonSetMember(p, "translate", vec3(4, 5, 6)); return p; }(),
        0.5, 15, 6, "Objects");
    AnimationCommand weather = addSimple("SetWeatherPreset", "weather",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "preset", str("Rain")); return p; }(),
        1.0, 30, 7, "Env");
    AnimationCommand fail = addSimple("MoveBrush", "brush_missing",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "brushId", str("brush_missing"));
             animationJsonSetMember(p, "position", vec3(1, 2, 3)); return p; }(),
        3.0, 90, 8, "Brush");
    addLayer.id = "t_add_layer"; sky1.id = "t_sky1"; disabledSky.id = "t_sky_disabled";
    terrain.id = "t_terrain"; sky2.id = "t_sky2"; object.id = "t_object";
    weather.id = "t_weather"; fail.id = "t_fail_move";
    check(log.add(addLayer) && log.add(sky1) && log.add(disabledSky) &&
          log.add(terrain) && log.add(sky2) && log.add(object) &&
          log.add(weather) && log.add(fail), "add runtime command sequence");

    AnimationCommandRuntime runtime;
    runtime.configure(&host, recipe, &log, sim, 30.0, 5.0);
    std::string error;
    check(runtime.reset(&error), "runtime reset from Scene Recipe");
    check(host.hasLayer("0") && host.hasLayer("2"), "recipe dynamic/default layers reconstructed");
    check(host.hasObject("rock_1"), "recipe object declaration reconstructed");
    check(log.find(disabledSky.id)->status == AnimationCommandStatus::Skipped,
          "disabled command marked skipped on reset");
    check(runtime.executedCommandCount() == 2, "time-zero enabled commands execute on reset");

    check(runtime.advanceTo(0.0, 0, &error), "advance at time zero is idempotent");
    check(runtime.executedCommandCount() == 2, "two enabled time-zero commands executed once");
    check(log.find(addLayer.id)->status == AnimationCommandStatus::Completed, "command completed status");
    check(host.hasLayer("layer_10"), "layer command executed on host");
    geojson::Value skyAfter1;
    const auto* env = animationJsonMember(host.document(), "environment");
    const auto* skyObj = env ? animationJsonMember(*env, "sky") : nullptr;
    double warmth = 0.0;
    check(skyObj && animationJsonReadNumber(*skyObj, "warmth", warmth) && std::fabs(warmth - 0.1) < 1e-9,
          "first same-time command applied; disabled ignored");
    // Re-advance same timestamp must not re-execute.
    const uint64_t hash0 = host.hostLogicalStateHash();
    check(runtime.advanceTo(0.0, 0, &error) && runtime.executedCommandCount() == 2 &&
          host.hostLogicalStateHash() == hash0, "same timestamp does not re-execute commands");

    check(runtime.advanceTo(2.0, 60, &error), "advance through 2 seconds");
    check(runtime.executedCommandCount() == 6, "each enabled command executed exactly once");
    check(log.find(weather.id)->status == AnimationCommandStatus::Completed, "weather command completed");
    check(runtime.simulation().stepCount() == 120, "fixed-step simulation reached 120 steps at 2s");
    checkNear(runtime.simulation().simulationTime(), 2.0, 1e-9, "simulation time exact 2s");
    geojson::Value* skyMutable = nullptr;
    if (const auto* envNow = animationJsonMember(host.document(), "environment")) {
        skyMutable = const_cast<geojson::Value*>(animationJsonMember(*envNow, "sky"));
    }
    check(skyMutable && animationJsonReadNumber(*skyMutable, "warmth", warmth) &&
          std::fabs(warmth - 0.9) < 1e-9, "second same-time command applied in sequence order");
    check(host.hasObject("rock_2"), "object command applied");
    check(host.brushApplicationCount() == 0, "no bogus brush application");
    const std::string stateAt2 = host.serializeState();
    const uint64_t simHash2 = runtime.simulation().state().contentHash();
    AnimationLogicalCheckpoint checkpoint2 = runtime.captureCheckpoint();
    check(!checkpoint2.containsForbiddenState(), "checkpoint contains no octree/GPU keys");
    check(checkpoint2.executedCommandIds.size() == 6, "checkpoint records logical command cursor");
    JsonWriter cpw;
    checkpoint2.writeJson(cpw);
    const std::string cpJson = cpw.str();
    check(cpJson.find("octree") == std::string::npos && cpJson.find("topology") == std::string::npos &&
          cpJson.find("nodes") == std::string::npos, "checkpoint JSON has no octree/topology/nodes");
    AnimationLogicalCheckpoint cpRead;
    check(AnimationLogicalCheckpoint::readJson(animationJsonParseOrNull(cpJson), cpRead, &error) &&
          cpRead.contentHash() == checkpoint2.contentHash(), "checkpoint JSON round-trip");

    // Backward seek must reset/replay deterministically without duplicate effects.
    check(runtime.seekTo(0.5, 15, &error), "backward seek to 0.5s");
    check(runtime.executedCommandCount() == 5, "backward seek reports prefix command count");
    check(log.find(weather.id)->status == AnimationCommandStatus::Pending,
          "future command reset to pending after backward seek");
    const std::string stateAt05 = host.serializeState();
    const uint64_t simHash05 = runtime.simulation().state().contentHash();

    // Fresh runtime stopping at 0.5 must produce the identical logical state.
    {
        AnimationCpuSceneHost freshHost;
        AnimationCommandLog freshLog = log;
        AnimationCommandRuntime fresh;
        fresh.configure(&freshHost, recipe, &freshLog, sim, 30.0, 5.0);
        check(fresh.reset(&error) && fresh.advanceTo(0.5, 15, &error), "fresh runtime 0.5 run");
        check(freshHost.serializeState() == stateAt05, "backward seek equals fresh deterministic replay");
        check(fresh.simulation().state().contentHash() == simHash05, "backward seek simulation equals fresh run");
    }
    check(runtime.seekTo(2.0, 60, &error), "forward seek from 0.5 to 2.0");
    check(host.serializeState() == stateAt2, "forward seek restores exact 2s state");
    check(runtime.simulation().state().contentHash() == simHash2, "forward seek simulation exact");
    check(runtime.restoreCheckpoint(checkpoint2, &error), "logical checkpoint restore verifies hashes");
    check(host.serializeState() == stateAt2 && runtime.simulation().stepCount() == 120,
          "checkpoint restore reproduces exact state");

    // Undo/redo rebuild logical state.
    const std::string beforeUndo = host.serializeState();
    check(runtime.undo(&error), "undo last executed command");
    check(log.find(weather.id)->status == AnimationCommandStatus::Cancelled, "undone command marked cancelled");
    check(host.serializeState() != beforeUndo, "undo changes logical scene state");
    check(runtime.redo(&error), "redo undone command");
    check(host.serializeState() == beforeUndo && log.find(weather.id)->status == AnimationCommandStatus::Completed,
          "redo restores exact logical state and status");

    // Failure path stops with command/time/frame context.
    AnimationCommandRuntime failing;
    failing.configure(&host, recipe, &log, sim, 30.0, 5.0);
    check(failing.reset(&error), "failing runtime reset");
    check(!failing.advanceTo(3.5, 105, &error), "failing command stops replay");
    check(log.find(fail.id)->status == AnimationCommandStatus::Failed &&
          !log.find(fail.id)->error.empty(), "failed command records diagnostic error");
    check(failing.lastFailureCommandId() == fail.id && failing.lastError().find("brush_missing") != std::string::npos,
          "failure context identifies command type/id");
    check(failing.lastError().find("3.000000") != std::string::npos, "failure context includes timestamp");

    // Recording boundary and idempotent external recording.
    AnimationCommandLog recLog;
    AnimationCpuSceneHost recHost;
    AnimationCommandRuntime recorder;
    recorder.configure(&recHost, recipe, &recLog, sim, 30.0, 5.0);
    check(recorder.reset(&error), "recorder reset");
    recorder.setRecordingMode(AnimationRecordingMode::Disabled);
    AnimationCommand unrecorded = addSimple("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(0.3)); return p; }(),
        0.0, 0, 0);
    unrecorded.id = "cmd_unrecorded";
    check(recorder.submit(unrecorded, &error) && recLog.commands.empty(),
          "recording disabled does not record");
    {
        const auto* envRec = animationJsonMember(recHost.document(), "environment");
        const auto* skyRec = envRec ? animationJsonMember(*envRec, "sky") : nullptr;
        double warmthRec = 0.0;
        check(skyRec && animationJsonReadNumber(*skyRec, "warmth", warmthRec) &&
              std::fabs(warmthRec - 0.3) < 1e-9,
              "recording disabled still executes submitted command");
    }
    recorder.setRecordingMode(AnimationRecordingMode::UserOperations);
    AnimationCommand future = addSimple("SetSeason", "season",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "season", str("Winter")); return p; }(),
        1.0, 30, 0);
    future.id = "cmd_future_season";
    future.randomSeed = 555;
    check(recorder.submit(future, &error), "record future command");
    check(recLog.commands.size() == 1 && recLog.commands[0].id == future.id &&
          recLog.commands[0].status == AnimationCommandStatus::Pending,
          "future recorded command waits for boundary");
    check(recorder.advanceTo(1.0, 30, &error) &&
          recLog.commands[0].status == AnimationCommandStatus::Completed, "recorded future command executes once");
    const size_t logSize = recLog.commands.size();
    AnimationCommand duplicateExternal = *recLog.find(future.id);
    check(recorder.recordExternal(duplicateExternal, true, &error) &&
          recLog.commands.size() == logSize, "duplicate bridge recording is idempotent");
    AnimationCommand external = addSimple("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(0.55)); return p; }(),
        1.0, 30, 0);
    external.id = "cmd_external";
    check(recorder.recordExternal(external, true, &error) &&
          recLog.contains("cmd_external") &&
          recLog.find("cmd_external")->status == AnimationCommandStatus::Completed &&
          recLog.find("cmd_external")->recorded, "external bridge command recorded once as completed");
    check(recorder.recordExternal(external, true, &error) && recLog.commands.size() == logSize + 1,
          "external bridge record repeated does not duplicate");
    check(!recorder.submit(AnimationCommandFactory::make("NoSuchCommand", "", obj()), &error),
          "runtime rejects unsupported command submission");

    AnimationCommand disabledDep = addSimple("ConfigureSky", "sky", obj(), 0.0, 0, 1);
    disabledDep.enabled = false;
    AnimationCommand disabledDepTimed = addSimple("ConfigureSky", "sky", obj(), 0.0, 0, 1);
    disabledDepTimed.id = "cmd_disabled_dep";
    disabledDepTimed.enabled = false;
    AnimationCommand dependent = addSimple("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(0.4)); return p; }(),
        1.0, 30, 2);
    dependent.id = "cmd_dependent";
    dependent.dependencies = {disabledDepTimed.id};
    AnimationCommandLog depLog;
    AnimationCommandRuntime depRuntime;
    AnimationCpuSceneHost depHost;
    check(depLog.add(disabledDepTimed) && depLog.add(dependent), "setup disabled dependency log");
    depRuntime.configure(&depHost, recipe, &depLog, sim, 30.0, 5.0);
    check(depRuntime.reset(&error), "disabled dependency reset");
    check(!depRuntime.advanceTo(1.0, 30, &error) &&
          depLog.find(dependent.id)->status == AnimationCommandStatus::Failed &&
          depLog.find(dependent.id)->error.find("dependency") != std::string::npos,
          "dependent of disabled/skipped command fails explicitly");
    (void)disabledDep;
}

void testBrushCommandReplayAndSnapshots() {
    BrushEntry original = makeRichBrush();
    geojson::Value json = brushEntryToJson(original);
    const std::string jsonText = animationJsonString(json);
    check(jsonText.find("secondarySdf") != std::string::npos &&
          jsonText.find("interpolationTarget") != std::string::npos &&
          jsonText.find("composite") != std::string::npos &&
          jsonText.find("primitives") != std::string::npos,
          "complete BrushEntry JSON includes extended configuration");
    BrushEntry parsed;
    std::string error;
    check(brushEntryFromJson(json, parsed, &error), "complete BrushEntry deserializes");
    check(animationJsonEqual(brushEntryToJson(parsed), json), "complete BrushEntry JSON round-trip exact");
    check(parsed.sdfType == 5 && parsed.materialIndex == 3 &&
          std::fabs(parsed.minSize - 4.5f) < 1e-6f &&
          parsed.useSecondarySdf && parsed.secondarySdfTargetType == 3 &&
          parsed.useInterpolation && parsed.interpolationTarget.prismSides == 5 &&
          parsed.useComposite && parsed.composite.primitiveCount() == 2 &&
          parsed.composite.operationCount() == 1 && parsed.composite.hasRoot(),
          "extended BrushEntry fields preserved");
    check(!brushEntryFromJson(str("not object"), parsed, &error), "invalid brush JSON rejected");

    AnimationSceneRecipe recipe = makeRecipe();
    AnimationSimulationConfig sim = makeSim();
    AnimationCpuSceneHost host;
    AnimationCommandLog log;
    const std::string id = "brush_001";
    AnimationCommand create = AnimationCommandFactory::createBrush(id, original, 0.0, 0, 1);
    create.id = "brush_create_001";
    AnimationCommand apply1 = AnimationCommandFactory::applyBrush(
        id, original, glm::vec3(0.25f, 0.5f, 0.75f), 0.1, 3, 2, 111);
    apply1.dependencies = {create.id};
    BrushEntry edited = original;
    edited.translate = glm::vec3(20.0f, 0.0f, -5.0f);
    edited.scale = glm::vec3(40.0f, 40.0f, 40.0f);
    edited.minSize = 2.0f;
    edited.effectAmplitude = 99.0f;
    edited.useEffect = false;
    edited.opacity = 0.25f;
    edited.secondarySdfDisplacement = 7.5f;
    edited.composite.clear();
    CompositePrimitive p; p.sdfType = 0; p.scale = glm::vec3(20.0f);
    const uint32_t pi = edited.composite.addPrimitive(p);
    edited.composite.setRoot(BrushOperand::primitive(pi));
    AnimationCommand edit = AnimationCommandFactory::editBrush(id, edited, 0.2, 6, 3);
    AnimationCommand move = AnimationCommandFactory::moveBrush(id, glm::vec3(22.0f, 1.0f, -4.0f), 0.22, 7, 4);
    AnimationCommand moveBy = AnimationCommandFactory::moveBrushBy(id, glm::vec3(1.0f, 2.0f, 3.0f), 0.23, 7, 5);
    AnimationCommand rotate = AnimationCommandFactory::rotateBrush(id, 45.0f, 10.0f, -5.0f, 0.24, 7, 6);
    AnimationCommand scale = AnimationCommandFactory::scaleBrush(id, glm::vec3(50.0f, 60.0f, 70.0f), 0.25, 8, 7);
    AnimationCommand setOp = AnimationCommandFactory::setBrushOperation(id, 1, 1, 0.26, 8, 8);
    AnimationCommand setFalloff = AnimationCommandFactory::setBrushFalloff(id, 1.5f, true, 3, 11.0f, 0.04f, 0.27, 8, 9);
    AnimationCommand setMat = AnimationCommandFactory::setBrushMaterial(id, 9, glm::vec3(200.0f, 0.8f, 0.4f), 0.6f, 0.28, 8, 10);
    BrushEntry appliedEdited = edited;
    appliedEdited.brushMode = 1;
    appliedEdited.targetLayer = 1;
    appliedEdited.translate = glm::vec3(23.0f, 3.0f, -1.0f);
    appliedEdited.scale = glm::vec3(50.0f, 60.0f, 70.0f);
    appliedEdited.minSize = 1.5f;
    appliedEdited.effectType = 3;
    appliedEdited.effectAmplitude = 11.0f;
    appliedEdited.effectFrequency = 0.04f;
    appliedEdited.materialIndex = 9;
    appliedEdited.hsv = glm::vec3(200.0f, 0.8f, 0.4f);
    appliedEdited.opacity = 0.6f;
    appliedEdited.secondarySdfDisplacement = 7.5f;
    AnimationCommand apply2 = AnimationCommandFactory::applyBrush(
        id, appliedEdited, glm::vec3(23.0f, 3.0f, -1.0f), 0.3, 9, 11, 222);
    AnimationCommand remove = AnimationCommandFactory::removeBrush(id, 0.4, 12, 12);
    check(log.add(create) && log.add(apply1) && log.add(edit) && log.add(move) &&
          log.add(moveBy) && log.add(rotate) && log.add(scale) && log.add(setOp) &&
          log.add(setFalloff) && log.add(setMat) && log.add(apply2) && log.add(remove),
          "add complete brush command log");

    AnimationCommandRuntime runtime;
    runtime.configure(&host, recipe, &log, sim, 30.0, 5.0);
    check(runtime.reset(&error) && runtime.advanceTo(0.15, 4, &error), "brush create+apply replay");
    check(host.hasBrush(id) && host.brushApplicationCount() == 1, "apply recorded exactly one application");
    if (const geojson::Value* app = host.brushApplication(0)) {
        const auto* entry = animationJsonMember(*app, "entry");
        check(entry && animationJsonEqual(*entry, json), "ApplyBrush snapshot preserves complete pre-edit config");
        check(animationJsonMember(*app, "targetLayer") != nullptr &&
              animationJsonMember(*app, "seed") != nullptr, "apply application records target/seed");
    } else check(false, "brush application exists");
    // Editing brush records must never reapply an earlier snapshot.
    const std::string stateBeforeEdit = host.serializeState();
    check(runtime.advanceTo(0.29, 8, &error), "brush edit/move/rotate/scale property commands replay");
    check(host.brushApplicationCount() == 1, "editing brush never reapplies geometry");
    check(host.serializeState() != stateBeforeEdit, "brush edits change brush record");
    geojson::Value live; check(host.readBrushEntry(id, live), "read live brush record");
    BrushEntry liveEntry; check(brushEntryFromJson(live, liveEntry, &error), "parse live brush record");
    check(liveEntry.sdfType == 5 && liveEntry.minSize == 1.5f &&
          liveEntry.useEffect && liveEntry.effectType == 3 &&
          liveEntry.brushMode == 1 && liveEntry.targetLayer == 1 &&
          liveEntry.materialIndex == 9 && std::fabs(liveEntry.opacity - 0.6f) < 1e-6f &&
          liveEntry.svgPath == "assets/svg/custom_shape.svg" &&
          liveEntry.useInterpolation && liveEntry.useComposite &&
          liveEntry.composite.primitiveCount() == 1 &&
          std::fabs(liveEntry.effectAmplitude - 11.0f) < 1e-5f &&
          std::fabs(liveEntry.secondarySdfDisplacement - 7.5f) < 1e-5f,
          "Edit/Move/Rotate/Scale/Set* mutates complete brush record");
    checkNear(liveEntry.yaw, 45.0, 1e-4, "RotateBrush updates yaw");

    check(runtime.advanceTo(0.35, 10, &error), "second ApplyBrush snapshot replay");
    check(host.brushApplicationCount() == 2, "two ApplyBrush commands produce two applications");
    if (const geojson::Value* first = host.brushApplication(0)) {
        const auto* entry = animationJsonMember(*first, "entry");
        check(entry && animationJsonEqual(*entry, json), "first snapshot immutable after brush edit");
    }
    if (const geojson::Value* second = host.brushApplication(1)) {
        const auto* entry = animationJsonMember(*second, "entry");
        check(entry && animationJsonEqual(*entry, brushEntryToJson(appliedEdited)),
              "second snapshot is complete effective edited config");
    }
    check(runtime.advanceTo(0.5, 15, &error), "RemoveBrush replay");
    check(!host.hasBrush(id), "RemoveBrush removes named brush record");
    check(host.brushApplicationCount() == 2, "RemoveBrush does not undo earlier applications");
    const std::string finalState = host.serializeState();

    // Backward seek rebuilds without duplicate octree/CPU stamp applications.
    check(runtime.seekTo(0.15, 4, &error), "brush seek backward to first apply");
    check(host.brushApplicationCount() == 1 && host.hasBrush(id), "brush backward seek has exactly one apply");
    check(runtime.seekTo(0.5, 15, &error), "brush seek forward to end");
    check(host.serializeState() == finalState && host.brushApplicationCount() == 2,
          "brush forward seek matches deterministic full replay");

    // Undo/redo across brush commands.
    check(runtime.seekTo(0.35, 10, &error), "seek before remove");
    const std::string stateAt35 = host.serializeState();
    check(runtime.undo(&error), "undo second ApplyBrush");
    check(host.brushApplicationCount() == 1 && host.serializeState() != stateAt35,
          "undo removes later brush application");
    check(runtime.redo(&error) && host.serializeState() == stateAt35 &&
          host.brushApplicationCount() == 2, "redo restores exact brush state");

    // Missing brush Apply/Edit fails cleanly.
    AnimationCommandLog missingLog;
    AnimationCommand badApply = AnimationCommandFactory::applyBrush(
        "brush_missing", original, glm::vec3(0.0f), 1.0, 30, 1, 1);
    badApply.id = "bad_apply_missing";
    check(missingLog.add(badApply), "add apply for missing brush");
    AnimationCommandRuntime missingRuntime;
    AnimationCpuSceneHost missingHost;
    missingRuntime.configure(&missingHost, recipe, &missingLog, sim, 30.0, 5.0);
    check(missingRuntime.reset(&error), "missing brush runtime reset");
    check(!missingRuntime.advanceTo(1.0, 30, &error) &&
          missingLog.find(badApply.id)->status == AnimationCommandStatus::Failed,
          "apply missing brush fails with diagnostic");
}

void testTrackExtrapolationAndConstraints() {
    AnimationTrack track;
    track.propertyId = "test.extrap";
    track.targetId = "scene.object.extrap";
    track.defaultInterpolation = InterpolationMode::Linear;
    track.valueType = AnimationValueType::Float;
    track.addKeyframe(0.0, AnimationValue::fromFloat(0.0f));
    track.addKeyframe(1.0, AnimationValue::fromFloat(10.0f));
    AnimationValue v;
    track.extrapolation = AnimationExtrapolationMode::Hold;
    check(track.evaluate(2.0, v) && std::fabs(v.component(0) - 10.0f) < 1e-5f, "extrapolation hold");
    track.extrapolation = AnimationExtrapolationMode::Linear;
    check(track.evaluate(2.0, v) && std::fabs(v.component(0) - 20.0f) < 1e-4f, "extrapolation linear future");
    check(track.evaluate(-1.0, v) && std::fabs(v.component(0) + 10.0f) < 1e-4f, "extrapolation linear past");
    track.extrapolation = AnimationExtrapolationMode::Loop;
    check(track.evaluate(1.25, v) && std::fabs(v.component(0) - 2.5f) < 1e-4f, "extrapolation loop wrap");
    track.extrapolation = AnimationExtrapolationMode::PingPong;
    check(track.evaluate(1.25, v) && std::fabs(v.component(0) - 7.5f) < 1e-4f, "extrapolation ping-pong reverse");
    check(track.evaluate(1.75, v) && std::fabs(v.component(0) - 2.5f) < 1e-4f, "extrapolation ping-pong forward");
    track.extrapolation = AnimationExtrapolationMode::Hold;

    AnimationTrackConstraint clamp;
    clamp.type = "clamp";
    animationJsonSetMember(clamp.parameters, "min", num(-1.0));
    animationJsonSetMember(clamp.parameters, "max", num(5.0));
    track.constraints.push_back(clamp);
    check(track.evaluate(0.75, v) && std::fabs(v.component(0) - 5.0f) < 1e-5f, "clamp constraint");
    track.constraints.clear();
    AnimationTrackConstraint quantize; quantize.type = "quantize";
    animationJsonSetMember(quantize.parameters, "step", num(5.0));
    track.constraints.push_back(quantize);
    check(track.evaluate(0.25, v) && std::fabs(v.component(0) - 5.0f) < 1e-5f, "quantize constraint");
    track.constraints.clear();
    AnimationTrackConstraint wrap; wrap.type = "wrap";
    animationJsonSetMember(wrap.parameters, "min", num(0.0));
    animationJsonSetMember(wrap.parameters, "period", num(10.0));
    track.extrapolation = AnimationExtrapolationMode::Linear;
    track.constraints.push_back(wrap);
    check(track.evaluate(2.0, v) && std::fabs(v.component(0)) < 1e-4f, "wrap constraint");
    track.extrapolation = AnimationExtrapolationMode::Hold;
    track.constraints.clear();
    check(track.effectiveTarget() == "scene.object.extrap", "track stable target id");
    std::string error;
    check(track.validate(&error), "valid track passes validation");

    // Round-trip through v2 project.
    AnimationProject p;
    p.sceneRecipe = makeRecipe();
    AnimationTrack& seqTrack = p.activeSequence().ensureTrack(track.propertyId, InterpolationMode::Linear);
    seqTrack.targetId = track.targetId;
    seqTrack.valueType = AnimationValueType::Float;
    seqTrack.extrapolation = AnimationExtrapolationMode::PingPong;
    AnimationTrackConstraint c; c.type = "clamp";
    animationJsonSetMember(c.parameters, "min", num(0.0));
    animationJsonSetMember(c.parameters, "max", num(8.0));
    seqTrack.constraints.push_back(c);
    seqTrack.addKeyframe(0.0, AnimationValue::fromFloat(0.0f));
    seqTrack.addKeyframe(1.0, AnimationValue::fromFloat(10.0f));
    const std::string json = p.serialize();
    AnimationProject loaded;
    check(loaded.deserialize(json, &error), "track extras project deserialize");
    const AnimationTrack* lt = loaded.sequences[0].findTrack(track.propertyId);
    check(lt && lt->targetId == track.targetId && lt->valueType == AnimationValueType::Float &&
          lt->extrapolation == AnimationExtrapolationMode::PingPong &&
          lt->constraints.size() == 1 && lt->constraints[0].type == "clamp",
          "track target/type/extrapolation/constraints JSON round-trip");
    if (lt) {
        AnimationValue out;
        check(lt->evaluate(1.25, out) && std::fabs(out.component(0) - 7.5f) < 1e-4f,
              "loaded track extrapolation/constraints evaluate");
    }
}

void testSimulationDeterminismAndCheckpoint() {
    AnimationSimulationConfig config = makeSim();
    AnimationSimulationRuntime a;
    a.configure(config, 1.0 / 30.0, 0);
    a.seekTo(2.0);
    check(a.stepCount() == 120, "simulation fixed 1/60 step gives 120 steps at 2s");
    const uint64_t hashA = a.state().contentHash();
    check(a.state().rain > 0.0 && a.state().cloudCoverage > 0.0 &&
          a.state().windAmplitude > 0.0 && a.state().fogDensity > 0.0 &&
          a.state().waterWaveAmplitude > 0.0, "weather/wind/cloud/fog/water channels populated");
    check(a.state().daylight >= 0.0 && a.state().daylight <= 1.0, "day/night daylight channel valid");

    AnimationSimulationRuntime b;
    b.configure(config, 1.0 / 30.0, 0);
    for (int i = 0; i < 120; ++i) b.stepOnce();
    check(b.stepCount() == 120 && b.state().contentHash() == hashA,
          "fixed-step sequence equals direct seek deterministically");

    AnimationSimulationRuntime c;
    c.configure(config, 1.0 / 24.0, 0); // different render frame rate, same fixed step
    c.seekTo(2.0);
    check(c.stepCount() == 120 && c.state().contentHash() == hashA,
          "simulation independent of render frame rate");

    AnimationSimulationRuntime d;
    d.configure(config, 1.0 / 30.0, 0);
    d.seekTo(0.7);
    d.seekTo(2.0);
    check(d.state().contentHash() == hashA, "simulation seek reset/step deterministic");

    AnimationSimulationRuntime seeded;
    AnimationSimulationConfig different = config;
    different.seed = config.seed + 1;
    seeded.configure(different, 1.0 / 30.0, 0);
    seeded.seekTo(2.0);
    check(seeded.state().contentHash() != hashA, "simulation seed changes deterministic state");

    d.setWeatherPreset("Snow");
    check(d.state().weatherPreset == "Snow" && d.state().snow > 0.0, "weather preset override deterministic");
    d.setSeason("Winter");
    d.setTimeOfDay("Night");
    check(d.state().season == "Winter" && d.state().timeOfDay == "Night" &&
          d.state().daylight >= 0.0 && d.state().daylight <= 1.0,
          "season/time-of-day deterministic");
    d.applyWeatherOverride(false);
    check(d.state().rain == 0.0 && d.state().snow == 0.0, "weather disabled zeroes precipitation");
    AnimationSimulationConfig noDayNight = config;
    animationJsonSetMember(noDayNight.dayNight, "enabled", flag(false));
    animationJsonSetMember(noDayNight.dayNight, "secondsPerDay", num(0.0));
    AnimationSimulationRuntime fixedTime;
    fixedTime.configure(noDayNight, 1.0 / 30.0, 0);
    fixedTime.setTimeOfDay("Night");
    check(fixedTime.state().daylight < 0.2, "time-of-day night lowers daylight without day-night cycle");

    JsonWriter w;
    a.state().writeJson(w);
    AnimationSimulationState parsed;
    std::string error;
    check(AnimationSimulationState::readJson(animationJsonParseOrNull(w.str()), parsed, &error) &&
          parsed.contentHash() == hashA, "simulation state JSON round-trip");
    checkNear(parsed.simulationTime, 2.0, 1e-9, "simulation state time round-trip");

    AnimationSimulationConfig simParsed;
    JsonWriter cw;
    config.writeJson(cw);
    check(AnimationSimulationConfig::readJson(animationJsonParseOrNull(cw.str()), simParsed, &error) &&
          simParsed.contentHash() == config.contentHash(), "simulation config JSON round-trip");
    check(AnimationSimulationConfig{}.validate(&error), "default simulation config valid");
    AnimationSimulationConfig invalid = config;
    invalid.fixedTimeStep = -1.0;
    check(!invalid.validate(&error), "invalid simulation timestep rejected");
}

void testProjectV2AssetsMigrationAndNoOctree() {
    std::filesystem::create_directories("logs/animation-command-lab/assets");
    const std::string assetPath = "logs/animation-command-lab/assets/demo_texture.bin";
    {
        std::ofstream out(assetPath, std::ios::binary);
        const char payload[] = "deterministic-asset-payload-1234567890";
        out.write(payload, sizeof(payload) - 1);
    }
    AnimationProject project;
    project.name = "V2 Acceptance Film";
    project.description = "deterministic reconstruction test";
    project.createdUtc = "2026-12-20T00:00:00Z";
    project.scenePath = "";
    project.sceneTitle = "Recipe Scene";
    project.setFrameRate(30.0);
    project.durationSeconds = 2.0;
    project.sceneRecipe = makeRecipe();
    project.sceneRecipe.assets.ensure("demo_texture", "texture", assetPath);
    AnimationAsset optional;
    optional.key = "optional_audio";
    optional.type = "audio";
    optional.path = "logs/animation-command-lab/assets/missing_optional.wav";
    optional.required = false;
    project.sceneRecipe.assets.assets.push_back(optional);
    project.sceneRecipe.assets.normalize();
    project.simulation = makeSim();
    project.commandLog.add(AnimationCommandFactory::createBrush("brush_001", makeRichBrush(), 0.0, 0));
    AnimationCommand setSky = AnimationCommandFactory::make("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(0.42)); return p; }(),
        0.5, 15, 2, "Warm sky", "Env");
    setSky.randomSeed = 77;
    project.commandLog.add(setSky);
    project.commandLog.add(AnimationCommandFactory::make("SetWeatherPreset", "weather",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "preset", str("Overcast")); return p; }(),
        1.0, 30, 3, "Overcast", "Env"));
    AnimationSequence& seq = project.activeSequence();
    seq.durationSeconds = 2.0;
    AnimationTrack& cam = seq.ensureTrack("camera.position", InterpolationMode::Linear);
    cam.targetId = "camera.position";
    cam.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0, 1, 2)));
    cam.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(4, 5, 6)));
    project.renderSettings.width = 320;
    project.renderSettings.height = 180;
    project.renderSettings.frameRangeAll = true;

    std::string error;
    std::vector<std::string> warnings;
    check(project.validate(&error, &warnings), "v2 project validates");
    check(project.validateAssetAvailability("", &error, &warnings),
          "asset manifest validates referenced mode with optional missing warning");
    check(!warnings.empty() && warnings[0].find("optional_audio") != std::string::npos,
          "optional missing asset produces warning");

    const std::string json = project.serialize();
    check(json.find("\"format\": \"vulkan-animation\"") != std::string::npos, "v2 format identifier");
    check(json.find("\"compatibilityFormat\": \"vulkan-engine-animation-project\"") != std::string::npos,
          "legacy compatibility identifier recorded");
    check(json.find("\"version\": 2") != std::string::npos, "v2 version number");
    check(json.find("\"sceneRecipe\"") != std::string::npos &&
          json.find("\"commandLog\"") != std::string::npos &&
          json.find("\"simulation\"") != std::string::npos &&
          json.find("\"requiredFeatures\"") != std::string::npos &&
          json.find("\"assets\"") != std::string::npos,
          "v2 layers present in JSON");
    // Explicit no-octree/no-GPU payload inspection of the full exported document.
    geojson::Value doc = animationJsonParseOrNull(json);
    const std::set<std::string> forbidden = {
        "octree", "octrees", "octreeNodes", "nodes", "children", "topology",
        "sdfTopology", "sdf_nodes", "sdfArray", "sdf", "gpuBuffer", "gpuBuffers",
        "buffers", "allocations", "cachedGeometry", "octree_state"
    };
    std::function<bool(const geojson::Value&)> scan = [&](const geojson::Value& v) -> bool {
        if (v.isObject()) {
            for (const auto& [key, child] : v.object) {
                if (forbidden.count(key)) return true;
                if (scan(child)) return true;
            }
        } else if (v.isArray()) {
            for (const auto& child : v.array) if (scan(child)) return true;
        }
        return false;
    };
    check(doc.isObject() && !scan(doc), "exported v2 JSON contains no octree/topology/GPU payload");

    // Content hash covers all five layers.
    const uint64_t hash0 = project.contentHash();
    {
        AnimationProject copy = project;
        check(copy.deserialize(json, &error), "v2 project round-trip deserialize");
        check(copy.contentHash() == hash0, "v2 content hash stable across round-trip");
        check(copy.sceneRecipe.sceneType == "empty" && copy.sceneRecipe.seed == 4242 &&
              copy.sceneRecipe.requiredFeatures.size() == 2 &&
              copy.commandLog.commands.size() == 3 &&
              copy.simulation.seed == 1234567,
              "v2 recipe/log/simulation round-trip values");
        check(copy.assetManifest().find("demo_texture") != nullptr, "asset manifest round-trip");

        AnimationProject a = project; a.sceneRecipe.seed += 1;
        check(a.contentHash() != hash0, "content hash changes with recipe seed");
        AnimationProject b = project; b.commandLog.commands[0].randomSeed += 1;
        check(b.contentHash() != hash0, "content hash changes with command seed/log");
        AnimationProject c = project; c.simulation.seed += 1;
        check(c.contentHash() != hash0, "content hash changes with simulation config");
        AnimationProject d = project; d.renderSettings.width += 2;
        check(d.contentHash() != hash0, "content hash changes with render config");
    }
    // Unknown fields preservation.
    {
        geojson::Value modified = doc;
        geojson::Value ext = obj();
        animationJsonSetMember(ext, "futureFeature", str("preserve-me"));
        animationJsonSetMember(modified, "customExtension", ext);
        AnimationProject loaded;
        check(loaded.deserialize(animationJsonString(modified), &error), "v2 unknown field load");
        check(loaded.extraFields.isObject() &&
              loaded.serialize().find("preserve-me") != std::string::npos,
              "v2 unknown field preserved on re-export");
    }
    // Forbidden recipe payload rejection.
    {
        AnimationProject bad = project;
        animationJsonSetMember(bad.sceneRecipe.sceneConfiguration, "octree", obj());
        check(bad.sceneRecipe.containsForbiddenState(), "recipe forbidden state detector");
        check(!bad.validate(&error) && error.find("forbidden") != std::string::npos,
              "recipe with octree rejected");
        AnimationProject loaded;
        check(!loaded.deserialize(bad.serialize(), &error) && !error.empty(),
              "deserializing octree recipe rejected");
        AnimationProject badNodes = project;
        animationJsonSetMember(badNodes.sceneRecipe.terrainConfiguration, "nodes", arr());
        check(!badNodes.validate(&error), "recipe with nodes array rejected");
    }
    // Unsupported commands/versions/errors.
    {
        AnimationProject badType = project;
        AnimationProject modified = project;
        check(modified.deserialize(json, &error), "load for mutation");
        modified.commandLog.commands[0].type = "TeleportMoon";
        check(!modified.deserialize(modified.serialize(), &error) &&
              error.find("unsupported command type") != std::string::npos,
              "unsupported command type rejected on import");
        AnimationProject badSchema = project;
        check(badSchema.deserialize(json, &error), "load schema mutation base");
        badSchema.commandLog.commands[0].schemaVersion = 99;
        check(!badSchema.deserialize(badSchema.serialize(), &error) &&
              error.find("schema version") != std::string::npos,
              "unsupported command schema version rejected on import");
        AnimationProject future = project;
        std::string futureJson = json;
        const size_t pos = futureJson.find("\"version\": 2");
        if (pos != std::string::npos) futureJson.replace(pos, 12, "\"version\": 99");
        check(!future.deserialize(futureJson, &error) && error.find("newer") != std::string::npos,
              "future project version explicit error");
        AnimationProject badLogSchema = project;
        check(badLogSchema.deserialize(json, &error), "load log schema mutation base");
        badLogSchema.commandLog.schemaVersion = 9;
        check(!badLogSchema.deserialize(badLogSchema.serialize(), &error) &&
              error.find("commandLog schema version") != std::string::npos,
              "unsupported command log schema version rejected on import");
        AnimationProject malformed;
        check(!malformed.deserialize("{not json", &error), "malformed project rejected");
        AnimationProject unknownFormat;
        check(!unknownFormat.deserialize("{\"format\":\"other\",\"version\":2}", &error),
              "unknown project format rejected");
        (void)badType;
    }
    // Missing required asset validation/export.
    {
        AnimationProject missing = project;
        AnimationAsset& req = *missing.assetManifest().find("demo_texture");
        req.path = "logs/animation-command-lab/assets/does_not_exist.bin";
        check(!missing.validateAssetAvailability("", &error) &&
              error.find("asset missing") != std::string::npos, "missing required asset reported");
        std::error_code removeEc;
        std::filesystem::remove("logs/animation-command-lab/ref_fail.vkanim", removeEc);
        check(!missing.exportReferenced("logs/animation-command-lab/ref_fail.vkanim", "", &error),
              "referenced export fails on missing required asset");
        const std::string missingProjectPath = "logs/animation-command-lab/missing_asset.vkanim";
        check(missing.saveToFile(missingProjectPath, &error), "raw save of missing-asset project");
        AnimationProject missingLoad;
        check(!missingLoad.loadFromFile(missingProjectPath, &error) &&
              error.find("asset validation failed") != std::string::npos,
              "project file import rejects missing required asset");
        AnimationAsset forbiddenAsset;
        forbiddenAsset.key = "octree_blob"; forbiddenAsset.type = "octree"; forbiddenAsset.path = "x.bin";
        std::string assetError;
        check(!forbiddenAsset.validateBasic(&assetError) &&
              assetError.find("octree") != std::string::npos,
              "octree payload rejected as portable asset");
    }
    // Portable export copies assets, rewrites paths, revalidates and rebuilds.
    const std::string packageDir = "logs/animation-command-lab/portable_package";
    std::error_code ec;
    std::filesystem::remove_all(packageDir, ec);
    std::string portableProjectPath;
    check(project.exportPortable(packageDir, "", &portableProjectPath, &error),
          "portable export succeeds");
    check(std::filesystem::exists(portableProjectPath) &&
          std::filesystem::exists(packageDir + "/assets/demo_texture/demo_texture.bin"),
          "portable package contains project and copied asset");
    AnimationProject portable;
    check(portable.loadFromFile(portableProjectPath, &error), "portable project loads");
    const AnimationAsset* portableAsset = portable.assetManifest().find("demo_texture");
    check(portableAsset && portableAsset->path.rfind("assets/", 0) == 0,
          "portable manifest path rewritten relative");
    check(portable.validateAssetAvailability(packageDir, &error, nullptr),
          "portable assets validate in package directory");

    // v1 legacy migration compatibility.
    const std::string legacyJson = R"({
      "format": "vulkan-engine-animation-project",
      "version": 1,
      "name": "Legacy Film",
      "scene": {"path": "scenes/legacy.scene", "title": "Legacy", "contentVersion": "9"},
      "frameRate": {"numerator": 30, "denominator": 1, "value": 30.0},
      "duration": 3.0,
      "looping": true,
      "resolution": {"width": 1280, "height": 720},
      "renderSettings": {"outputMode": "image_sequence", "imageFormat": "png", "videoCodec": "h264",
        "width": 1280, "height": 720, "qualityPreset": "standard", "temporalSamples": 1,
        "motionBlur": false, "shutterAngleDeg": 180.0, "frameRangeAll": true,
        "frameStart": -1, "frameEnd": -1, "outputDirectory": "animation_output",
        "videoPath": "animation.mp4", "manifestPath": "manifest.json",
        "encoderQueueCapacity": 2, "readbackRingSize": 3, "resume": true,
        "overwriteExisting": false, "cacheEnabled": false, "crf": 18, "bitrateKbps": 0,
        "preset": "medium", "audioEnabled": true, "audioBitrateKbps": 192, "debugPass": 0,
        "overrideRaycastPixelSize": -1, "overrideSdfMaxSteps": -1, "overrideSdfSmokeSamples": -1,
        "overrideShadowMaxSteps": -1, "overrideVegetationRenderScalePercent": -1,
        "overrideCloudRaymarchSteps": -1, "overrideCloudLightSteps": -1,
        "overrideReflections": -1, "overrideRefractions": -1, "overrideShadows": -1,
        "overrideClouds": -1, "overrideVegetation": -1, "overrideRayMarching": -1},
      "activeSequence": 0,
      "sequences": [{"name": "Legacy Shot", "duration": 3.0,
        "renderSettings": {"width": 1280, "height": 720},
        "tracks": [{"propertyId": "camera.fov", "defaultInterpolation": "linear",
          "keyframes": [{"time": 0.0, "value": {"type": "float", "raw": [60,0,0,0]}},
                        {"time": 3.0, "value": {"type": "float", "raw": [45,0,0,0]}}]}]}],
      "audioTracks": []
    })";
    AnimationProject legacy;
    check(legacy.deserialize(legacyJson, &error), "v1 legacy project loads via migration");
    check(legacy.formatVersion == 2 && legacy.sceneRecipe.sceneType == "referenced" &&
          legacy.scenePath == "scenes/legacy.scene" && legacy.sceneTitle == "Legacy" &&
          legacy.sceneContentVersion == 9 && legacy.commandLog.commands.empty() &&
          legacy.simulation.seed == 9 && legacy.sequences.size() == 1,
          "v1 migration initializes recipe/log/simulation and preserves scene identity");
    const AnimationTrack* legacyTrack = legacy.sequences[0].findTrack("camera.fov");
    check(legacyTrack && legacyTrack->valueType == AnimationValueType::Float &&
          legacyTrack->extrapolation == AnimationExtrapolationMode::Hold &&
          legacyTrack->effectiveTarget() == "camera.fov", "legacy track values migrated");
    const std::string migratedJson = legacy.serialize();
    check(migratedJson.find("\"format\": \"vulkan-animation\"") != std::string::npos &&
          migratedJson.find("scenes/legacy.scene") != std::string::npos,
          "migrated legacy project re-exports as v2 with identity");
    AnimationProject migratedReload;
    check(migratedReload.loadFromFile("logs/animation-command-lab/ref_fail.vkanim", &error) == false,
          "failed referenced export did not leave a valid project file");

    // Full end-to-end CPU acceptance: export -> reset -> import -> rebuild equivalence.
    AnimationSceneRecipe recipe = project.sceneRecipe;
    AnimationSimulationConfig sim = project.simulation;
    AnimationCpuSceneHost hostA;
    AnimationCommandLog logA = project.commandLog;
    AnimationCommandRuntime runtimeA;
    runtimeA.configure(&hostA, recipe, &logA, sim, project.frameRate(), project.durationSeconds);
    check(runtimeA.reset(&error) && runtimeA.seekTo(1.5, 45, &error), "acceptance A replay");
    const std::string stateA = hostA.serializeState();
    const uint64_t simA = runtimeA.simulation().state().contentHash();
    // Save/load round-trip project, then fresh host/runtime.
    const std::string acceptPath = "logs/animation-command-lab/acceptance.vkanim";
    check(project.saveToFile(acceptPath, &error), "acceptance project saves .vkanim");
    AnimationProject imported;
    check(imported.loadFromFile(acceptPath, &error), "acceptance project imports .vkanim");
    AnimationCpuSceneHost hostB;
    AnimationCommandLog logB = imported.commandLog;
    AnimationCommandRuntime runtimeB;
    runtimeB.configure(&hostB, imported.sceneRecipe, &logB, imported.simulation,
                       imported.frameRate(), imported.durationSeconds);
    check(runtimeB.reset(&error) && runtimeB.seekTo(1.5, 45, &error), "acceptance B replay");
    check(hostB.serializeState() == stateA && runtimeB.simulation().state().contentHash() == simA,
          "export/reset/import/rebuild logical state equivalent");
    // Portable package import/rebuild equivalence too.
    {
        AnimationCpuSceneHost hostP;
        AnimationCommandRuntime runtimeP;
        AnimationCommandLog logP = portable.commandLog;
        runtimeP.configure(&hostP, portable.sceneRecipe, &logP, portable.simulation,
                           portable.frameRate(), portable.durationSeconds);
        check(runtimeP.reset(&error) && runtimeP.seekTo(1.5, 45, &error) &&
              hostP.serializeState() == stateA && runtimeP.simulation().state().contentHash() == simA,
              "portable package reset/import/rebuild equivalent");
    }
    // Deterministic repeated playback/render frame sampling (two independent runs).
    std::vector<std::string> samplesA, samplesB;
    std::vector<uint64_t> simHashesA, simHashesB;
    for (int run = 0; run < 2; ++run) {
        AnimationCpuSceneHost h;
        AnimationCommandRuntime rt;
        AnimationCommandLog l = imported.commandLog;
        rt.configure(&h, imported.sceneRecipe, &l, imported.simulation,
                     imported.frameRate(), imported.durationSeconds);
        check(rt.reset(&error), "sampling run reset");
        for (int frame = 0; frame <= 60; ++frame) {
            const double t = static_cast<double>(frame) / imported.frameRate();
            check(rt.advanceTo(t, frame, &error), "sampling frame advance");
            std::unordered_map<std::string, AnimationValue> values;
            imported.evaluateAtTime(t, values);
            JsonWriter vw;
            vw.beginObject();
            for (const auto& [key, value] : values) {
                vw.key(key);
                vw.beginArray();
                for (int c = 0; c < value.componentCount(); ++c) vw.number(value.component(c));
                vw.endArray();
            }
            vw.endObject();
            const std::string record = std::to_string(frame) + ":" + h.serializeState() +
                                       "|" + vw.str() + "|" + std::to_string(rt.simulation().state().contentHash());
            if (run == 0) { samplesA.push_back(record); simHashesA.push_back(rt.simulation().state().contentHash()); }
            else { samplesB.push_back(record); simHashesB.push_back(rt.simulation().state().contentHash()); }
        }
    }
    check(samplesA.size() == 61 && samplesA == samplesB && simHashesA == simHashesB,
          "repeated deterministic playback samples identical (state/tracks/simulation)");
    // Jump backward/forward within sampling runtime.
    {
        AnimationCpuSceneHost h;
        AnimationCommandRuntime rt;
        AnimationCommandLog l = imported.commandLog;
        rt.configure(&h, imported.sceneRecipe, &l, imported.simulation,
                     imported.frameRate(), imported.durationSeconds);
        check(rt.reset(&error) && rt.seekTo(1.5, 45, &error) && h.serializeState() == stateA,
              "acceptance seek target exact");
        check(rt.seekTo(0.5, 15, &error) && rt.seekTo(1.5, 45, &error) &&
              h.serializeState() == stateA, "acceptance backward/forward seek deterministic");
    }
}

class BridgeEventHandler : public IEventHandler {
public:
    explicit BridgeEventHandler(AnimationCommandRuntime& runtime, AnimationCommandLog& log)
        : runtime_(runtime), log_(log) {}
    void onEvent(const EventPtr& event) override {
        if (auto e = std::dynamic_pointer_cast<AnimationCommandSubmittedEvent>(event)) {
            received++;
            const AnimationCommand copy = e->command;
            std::string error;
            if (!runtime_.recordExternal(copy, true, &error)) failures++;
        }
    }
    AnimationCommandRuntime& runtime_;
    AnimationCommandLog& log_;
    int received = 0;
    int failures = 0;
};

void testCommandManagerBridgeSingleRecord() {
    AnimationSceneRecipe recipe = makeRecipe();
    AnimationSimulationConfig sim = makeSim();
    AnimationCpuSceneHost host;
    AnimationCommandLog log;
    AnimationCommandRuntime runtime;
    runtime.configure(&host, recipe, &log, sim, 30.0, 5.0);
    std::string error;
    check(runtime.reset(&error), "bridge runtime reset");

    EventManager events;
    CommandRouter router(&events);
    CommandManager commands;
    commands.subscribe(&router);
    BridgeEventHandler handler(runtime, log);
    events.subscribe(&handler);
    AnimationCommand cmd = AnimationCommandFactory::make("ConfigureSky", "sky",
        [] { geojson::Value p = obj(); animationJsonSetMember(p, "warmth", num(0.33)); return p; }(),
        0.0, 0, 0, "Bridge sky", "Env");
    cmd.id = "bridge_cmd_1";
    cmd.timeSeconds = 0.0;
    commands.publish(std::make_shared<SubmitAnimationCommand>(cmd));
    events.processQueued();
    check(handler.received == 1 && handler.failures == 0 && log.commands.size() == 1 &&
          log.contains("bridge_cmd_1") && log.find("bridge_cmd_1")->status == AnimationCommandStatus::Completed,
          "CommandManager -> CommandRouter -> event bridge records one completed command");
    // Publishing/processing the same command again must not double-record.
    commands.publish(std::make_shared<SubmitAnimationCommand>(cmd));
    events.processQueued();
    check(handler.received == 2 && log.commands.size() == 1,
          "CommandManager bridge repeated delivery does not double-record");
}

} // namespace

int main() {
    testCommandDataAndRegistry();
    testCommandLogOrderingAndDependencies();
    testRuntimeReplaySeekUndoRedoAndSimulation();
    testBrushCommandReplayAndSnapshots();
    testTrackExtrapolationAndConstraints();
    testSimulationDeterminismAndCheckpoint();
    testProjectV2AssetsMigrationAndNoOctree();
    testCommandManagerBridgeSingleRecord();
    std::printf("animation command test: %d checks, %d failure(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
