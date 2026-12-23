// CPU contract tests for the Animation Graph Editor server bridge
// (AnimationEditorApi) and its integration with the authoritative animation
// project model, command registry/validators and offline render pipeline.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/server/AnimationEditorApi.hpp"
#include "src/server/AgentApi.hpp"
#include "src/server/Value.hpp"
#include "src/commands/animation/AnimationCommandFactory.hpp"
#include "src/core/animation/AnimationCommandLog.hpp"
#include "src/core/animation/AnimationCommandRegistry.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

agentjson::Value parseJson(const std::string& text, const char* what) {
    std::string error;
    agentjson::Value v = agentjson::parse(text, error);
    if (!error.empty()) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: JSON parse (%s): %s\n", what, error.c_str());
        return agentjson::Value::object();
    }
    return v;
}

bool writeFile(const std::filesystem::path& path, const std::string& text) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << text;
    return static_cast<bool>(out);
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    const fs::path root = fs::current_path();
    const fs::path logDir = root / "logs" / "animation-graph" / "editor-api-test";
    std::error_code ec;
    fs::remove_all(logDir, ec);
    fs::create_directories(logDir, ec);

    // ── 1. Registry schema metadata covers the real registry ───────────────
    {
        const agentjson::Value reg = parseJson(AnimationEditorApi::registryJson(), "registry");
        check(reg.isObject(), "registry JSON is an object");
        check(reg.getInt("formatVersion", 0) == 2, "registry formatVersion 2");
        const auto* cmds = reg.find("commands");
        const AnimationCommandRegistry registry = AnimationCommandRegistry::withBuiltins();
        check(cmds && cmds->isArray(), "registry commands is an array");
        check(cmds && cmds->items().size() == registry.entries().size(),
              "registry metadata contains exactly the registered command types (no invented types)");
        std::vector<std::string> registryTypes = registry.types();
        std::vector<std::string> exposedTypes;
        const auto* fieldsRoot = reg.find("commands");
        (void)fieldsRoot;
        for (const agentjson::Value& c : cmds ? cmds->items() : std::vector<agentjson::Value>{}) {
            const std::string type = c.getString("type");
            exposedTypes.push_back(type);
            const AnimationCommandRegistry::Entry* entry = registry.find(type);
            check(entry != nullptr, "exposed command type is registered: " + type);
            if (!entry) continue;
            check(c.getString("displayName") == entry->displayName, "displayName matches registry for " + type);
            check(c.getString("category") == entry->category, "category matches registry for " + type);
            check(c.getInt("schemaVersion", 0) == static_cast<int>(entry->schemaVersion),
                  "schemaVersion matches registry for " + type);
            check(c.getBool("reversible", !entry->reversible) == entry->reversible,
                  "reversible flag matches registry for " + type);
            const auto* fields = c.find("fields");
            check(fields && fields->isArray() && !fields->items().empty(),
                  "every registered command has parameter field metadata: " + type);
            const auto* defaults = c.find("defaults");
            check(defaults && defaults->isObject(), "every registered command has defaults: " + type);
            // Default parameters must pass the real registry validator.
            if (defaults && defaults->isObject()) {
                AnimationCommand cmd;
                cmd.id = "cmd_schema_test";
                cmd.type = type;
                cmd.schemaVersion = entry->schemaVersion;
                cmd.timeSeconds = 0.0;
                cmd.frameIndex = 0;
                cmd.sequence = 1;
                std::string parseError;
                const geojson::Value params = [&]() {
                    geojson::Value out;
                    std::string err;
                    geojson::parse(agentjson::dump(*defaults), out, err);
                    parseError = err;
                    return out;
                }();
                cmd.parameters = params;
                std::string cmdError;
                if (!parseError.empty()) {
                    check(false, "defaults JSON converts for " + type + ": " + parseError);
                } else {
                    check(registry.validateCommand(cmd, &cmdError),
                          "default parameters validate for " + type + (cmdError.empty() ? "" : ": " + cmdError));
                }
            }
        }
        for (const std::string& type : registryTypes) {
            bool found = false;
            for (const std::string& exposed : exposedTypes) if (exposed == type) { found = true; break; }
            check(found, "registered type is exposed by metadata: " + type);
        }

        const auto* cats = reg.find("categories");
        check(cats && cats->isArray() && cats->items().size() == registry.categories().size(),
              "registry categories metadata matches registry");
        const auto* props = reg.find("properties");
        check(props && props->isArray() && props->items().size() >= 60,
              "property registry descriptors are exposed");
        bool hasCameraProp = false;
        for (const auto& p : props ? props->items() : std::vector<agentjson::Value>{}) {
            if (p.getString("id") == "camera.position") hasCameraProp = true;
        }
        check(hasCameraProp, "property metadata includes camera.position");
        const auto* enums = reg.find("enums");
        check(enums && enums->isObject(), "enums metadata exists");
        const auto* renderFields = enums ? enums->find("renderSettingsFields") : nullptr;
        check(renderFields && renderFields->isArray() && renderFields->items().size() >= 35,
              "renderSettingsFields metadata exposed");
        const auto* brushDefaults = reg.find("brushEntryDefaults");
        check(brushDefaults && brushDefaults->isObject(), "brushEntryDefaults exposed");
        check(brushDefaults && brushDefaults->find("sdfType") && brushDefaults->find("brushMode"),
              "brushEntryDefaults contains sdfType/brushMode");
        const auto* brushSchema = reg.find("brushEntrySchema");
        check(brushSchema && brushSchema->isArray() && brushSchema->items().size() >= 30,
              "brushEntrySchema exposed");
    }

    // ── 2. Project new/save/load round-trip and unknown-field preservation ─
    const fs::path newPath = logDir / "roundtrip.vkanim";
    {
        AnimationEditorApi api(root.string());
        const std::string resp = api.handleText("{\"cmd\":\"animation.project.new\",\"id\":1}");
        const agentjson::Value v = parseJson(resp, "project.new");
        check(v.getBool("ok", false), "animation.project.new succeeds");
        check(v.getInt("id", 0) == 1, "response echoes request id");
        const auto* project = v.find("project");
        check(project && project->isObject(), "project.new returns a project object");
        check(project && project->getInt("version", 0) == 2, "project.new uses v2 format");

        // Construct a model with explicit data and inject the unknown field
        // into its raw JSON, keeping the test anchored to the actual .vkanim
        // schema and serializer.
        AnimationProject built;
        built.ensureDefaultSequence();
        built.name = "Editor API Fixture";
        built.setFrameRate(30.0);
        built.durationSeconds = 2.0;
        built.sequences[0].name = "Shot";
        built.sequences[0].durationSeconds = 2.0;
        AnimationTrack& pos = built.sequences[0].ensureTrack("camera.position", InterpolationMode::CatmullRom);
        pos.displayName = "Camera Position";
        pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0, 10, 20)));
        pos.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(10, 10, 20)));
        BrushEntry entry;
        entry.sdfType = 0;
        entry.brushMode = 0;
        entry.scale = glm::vec3(32, 32, 32);
        std::string addErr;
        check(built.commandLog.add(AnimationCommandFactory::createBrush("brush_001", entry, 0.0, 0, 1), &addErr),
              "fixture CreateBrush command added: " + addErr);
        check(built.commandLog.add(AnimationCommandFactory::applyBrush("brush_001", entry, glm::vec3(0), 1.0, 30, 2, 777), &addErr),
              "fixture ApplyBrush command added: " + addErr);
        const std::string builtJson = built.serialize();
        agentjson::Value builtValue = parseJson(builtJson, "fixture project");
        builtValue["editorUnknownTopLevel"] = parseJson("{\"keep\":true,\"n\":7}", "unknown");
        // Add unknown field inside the CreateBrush parameters object.
        if (auto* log = const_cast<agentjson::Value*>(builtValue.find("commandLog"))) {
            agentjson::Value logCopy = *log;
            if (auto* commands = const_cast<agentjson::Value*>(logCopy.find("commands"))) {
                agentjson::Value commandsCopy = *commands;
                if (!commandsCopy.items().empty()) {
                    commandsCopy.items()[0]["parameters"]["editorUnknownParameter"] = agentjson::Value("keep");
                }
                logCopy["commands"] = commandsCopy;
            }
            builtValue["commandLog"] = logCopy;
        }

        const std::string saveCmd = "{\"cmd\":\"animation.project.save\",\"id\":2,\"path\":\"" +
            newPath.generic_string() + "\",\"project\":" + agentjson::dump(builtValue) + "}";
        const agentjson::Value saveResp = parseJson(api.handleText(saveCmd), "project.save");
        check(saveResp.getBool("ok", false), "valid project save succeeds");
        check(fs::is_regular_file(newPath), "saved project file exists");

        const std::string loadCmd = "{\"cmd\":\"animation.project.load\",\"id\":3,\"path\":\"" +
            newPath.generic_string() + "\"}";
        const agentjson::Value loadResp = parseJson(api.handleText(loadCmd), "project.load");
        check(loadResp.getBool("ok", false), "saved project loads back");
        const auto* loaded = loadResp.find("project");
        check(loaded && loaded->isObject(), "load returns project");
        if (loaded) {
            check(loaded->find("editorUnknownTopLevel") != nullptr, "unknown top-level field preserved on save/load");
            check(loaded->getString("name") == "Editor API Fixture", "project name preserved");
            const auto* sequences = loaded->find("sequences");
            check(sequences && sequences->isArray() && sequences->items().size() == 1, "sequence preserved");
            const agentjson::Value* tracks = (sequences && sequences->items().size() > 0)
                ? sequences->items()[0].find("tracks") : nullptr;
            check(tracks && tracks->isArray() && tracks->items().size() == 1, "track preserved");
            const auto* keys = (tracks && tracks->items().size() > 0)
                ? tracks->items()[0].find("keyframes") : nullptr;
            check(keys && keys->isArray() && keys->items().size() == 2, "keyframes preserved");
            const auto* log = loaded->find("commandLog");
            const auto* cmds = log ? log->find("commands") : nullptr;
            check(cmds && cmds->isArray() && cmds->items().size() == 2, "commands preserved");
            if (cmds && cmds->items().size() >= 1) {
                const auto* params = cmds->items()[0].find("parameters");
                check(params && params->find("editorUnknownParameter") != nullptr,
                      "unknown nested command parameter preserved");
                const auto* brushId = params ? params->find("brushId") : nullptr;
                check(brushId && brushId->asString() == "brush_001", "brushId parameter preserved");
                const auto* entry = params ? params->find("entry") : nullptr;
                check(entry && entry->find("sdfType") && entry->find("brushMode"),
                      "complete BrushEntry snapshot preserved");
            }
        }
        // Load an existing sample project from the tracked assets/animations
        // library through the API.
        const fs::path samplePath = root / "assets" / "animations" / "brick_wall_destruction.vkanim";
        check(fs::is_regular_file(samplePath), "tracked assets/animations project exists");
        if (fs::is_regular_file(samplePath)) {
            const std::string sampleCmd = "{\"cmd\":\"animation.project.load\",\"path\":\"" +
                samplePath.generic_string() + "\"}";
            const agentjson::Value sr = parseJson(api.handleText(sampleCmd), "sample.load");
            check(sr.getBool("ok", false), "existing assets/animations project loads");
            const auto* sp = sr.find("project");
            check(sp && sp->getString("format") == "vulkan-animation", "existing project format intact");
            const auto* scene = sp ? sp->find("scene") : nullptr;
            check(scene && scene->getString("path") == "assets/scenes/wall-destruction.vkscene",
                  "project scene.path points at its .vkscene document");
            const auto* recipe = sp ? sp->find("sceneRecipe") : nullptr;
            const auto* config = recipe ? recipe->find("sceneConfiguration") : nullptr;
            const auto* source = config ? config->find("sourceScene") : nullptr;
            check(source && source->getString("path") == "assets/scenes/wall-destruction.vkscene",
                  "project sceneConfiguration.sourceScene mirrors scene.path");
            const auto* wd = sp ? sp->find("sequences") : nullptr;
            const auto* firstSeq = wd && wd->isArray() && !wd->items().empty()
                ? &wd->items().front() : nullptr;
            const auto* wdSettings = firstSeq ? firstSeq->find("wallDestruction") : nullptr;
            check(wdSettings && wdSettings->getBool("enabled", false),
                  "tracked wall project enables Voronoi wall destruction");
        }
        const fs::path realSamplePath = root / "assets" / "animations" /
                                         "real_brick_wall_destruction.vkanim";
        check(fs::is_regular_file(realSamplePath),
              "tracked assets/animations real brick project exists");
        if (fs::is_regular_file(realSamplePath)) {
            const std::string realCmd = "{\"cmd\":\"animation.project.load\",\"path\":\"" +
                realSamplePath.generic_string() + "\"}";
            const agentjson::Value rr = parseJson(api.handleText(realCmd), "real sample.load");
            check(rr.getBool("ok", false), "real brick assets/animations project loads");
            const auto* rp = rr.find("project");
            const auto* rscene = rp ? rp->find("scene") : nullptr;
            check(rscene && rscene->getString("path") ==
                      "assets/scenes/real-brick-wall-destruction.vkscene",
                  "real brick project references its .vkscene document");
            const auto* rseqs = rp ? rp->find("sequences") : nullptr;
            const auto* rseq = rseqs && rseqs->isArray() && !rseqs->items().empty()
                ? &rseqs->items().front() : nullptr;
            const auto* rbd = rseq ? rseq->find("realBrickDestruction") : nullptr;
            const auto* rwd = rseq ? rseq->find("wallDestruction") : nullptr;
            check(rbd && rbd->getBool("enabled", false),
                  "real brick project enables realBrickDestruction");
            check(rwd && !rwd->getBool("enabled", true),
                  "real brick project keeps Voronoi wallDestruction disabled");
            const auto* rovl = rseq ? rseq->find("overlayLayers") : nullptr;
            check(rovl && rovl->isArray() && rovl->items().size() == 1,
                  "real brick project includes the branding banner overlay");
            if (rovl && rovl->isArray() && !rovl->items().empty()) {
                const auto& banner = rovl->items().front();
                check(banner.getString("id") == "branding-banner" &&
                      banner.getString("videoPath") ==
                          "assets/branding/developed-by-banner.mp4" &&
                      banner.getNumber("height", 0.0) == 480.0,
                      "real brick project uses the 480 px green-keyed banner");
            }
            check(rp && rp->getNumber("duration", 0.0) == 12.0,
                  "real brick project has a 12 s timeline");
        }
        const std::string listResp = api.handleText("{\"cmd\":\"animation.projects.list\"}");
        const agentjson::Value lv = parseJson(listResp, "projects.list");
        check(lv.getBool("ok", false), "projects.list succeeds");
        const auto* projects = lv.find("projects");
        check(projects && projects->isArray(), "projects list is array");
        bool listedWall = false, listedBrick = false, listedProcedural = false;
        bool listedRealBrick = false;
        int assetProjectCount = 0;
        if (projects && projects->isArray()) {
            for (const auto& item : projects->items()) {
                const std::string path = item.getString("path");
                if (path.rfind("assets/animations/", 0) != 0) continue;
                ++assetProjectCount;
                if (path == "assets/animations/brick_wall_destruction.vkanim") listedWall = true;
                if (path == "assets/animations/real_brick_wall_destruction.vkanim") listedRealBrick = true;
                if (path == "assets/animations/brick_text_v050.vkanim") listedBrick = true;
                if (path == "assets/animations/procedural_biomes.vkanim") listedProcedural = true;
                const std::string loadCmd = "{\"cmd\":\"animation.project.load\",\"path\":\"" +
                    path + "\"}";
                const agentjson::Value lr = parseJson(api.handleText(loadCmd),
                                                      "library project load");
                check(lr.getBool("ok", false), "listed library project loads: " + path);
                const auto* lp = lr.find("project");
                const auto* lscene = lp ? lp->find("scene") : nullptr;
                const std::string scenePath = lscene ? lscene->getString("path") : std::string();
                check(scenePath.rfind("assets/scenes/", 0) == 0 &&
                      fs::is_regular_file(root / scenePath),
                      "listed library project scene.path exists as .vkscene: " + path);
            }
        }
        check(assetProjectCount >= 3, "projects.list finds assets/animations library");
        check(listedWall && listedRealBrick && listedBrick && listedProcedural,
              "projects.list includes the tracked .vkanim projects");

        // Library/legacy fallback behavior in an isolated fixture root:
        // assets/animations is preferred for save/list/load, while legacy
        // output/animations projects remain listable and loadable.
        const fs::path fixtureRoot = logDir / "library-fixture";
        fs::remove_all(fixtureRoot, ec);
        fs::create_directories(fixtureRoot / "assets" / "animations", ec);
        fs::create_directories(fixtureRoot / "output" / "animations", ec);
        {
            AnimationProject fixture;
            fixture.ensureDefaultSequence();
            fixture.name = "Asset Library Fixture";
            std::string saveError;
            check(fixture.saveToFile(
                      (fixtureRoot / "assets" / "animations" / "asset_only.vkanim").string(),
                      &saveError),
                  "fixture asset project saves: " + saveError);
            fixture.name = "Legacy Output Fixture";
            check(fixture.saveToFile(
                      (fixtureRoot / "output" / "animations" / "legacy_only.vkanim").string(),
                      &saveError),
                  "fixture legacy project saves: " + saveError);
        }
        AnimationEditorApi fixtureApi(fixtureRoot.string());
        const agentjson::Value fixtureList = parseJson(
            fixtureApi.handleText("{\"cmd\":\"animation.projects.list\"}"),
            "fixture projects.list");
        bool fixtureHasAsset = false, fixtureHasLegacy = false;
        if (const auto* fp = fixtureList.find("projects"); fp && fp->isArray()) {
            for (const auto& item : fp->items()) {
                const std::string path = item.getString("path");
                if (path == "assets/animations/asset_only.vkanim") fixtureHasAsset = true;
                if (path == "output/animations/legacy_only.vkanim") fixtureHasLegacy = true;
            }
        }
        check(fixtureHasAsset, "projects.list finds assets/animations project");
        check(fixtureHasLegacy, "projects.list keeps legacy output/animations fallback");
        const agentjson::Value assetLoad = parseJson(fixtureApi.handleText(
            "{\"cmd\":\"animation.project.load\",\"path\":\"asset_only.vkanim\"}"),
            "fixture asset load");
        check(assetLoad.getBool("ok", false) &&
              assetLoad.getString("path") == "assets/animations/asset_only.vkanim",
              "bare project filename resolves to assets/animations first");
        const agentjson::Value legacyLoad = parseJson(fixtureApi.handleText(
            "{\"cmd\":\"animation.project.load\",\"path\":\"legacy_only.vkanim\"}"),
            "fixture legacy load");
        check(legacyLoad.getBool("ok", false) &&
              legacyLoad.getString("path") == "output/animations/legacy_only.vkanim",
              "bare project filename falls back to legacy output/animations");
        const agentjson::Value fixtureNew = parseJson(
            fixtureApi.handleText("{\"cmd\":\"animation.project.new\"}"),
            "fixture project.new");
        const auto* newProject = fixtureNew.find("project");
        check(newProject != nullptr, "fixture project.new returns project");
        if (newProject) {
            const std::string saveCmd =
                "{\"cmd\":\"animation.project.save\",\"path\":\"saved_relative.vkanim\",\"project\":" +
                agentjson::dump(*newProject) + "}";
            const agentjson::Value saveResp = parseJson(
                fixtureApi.handleText(saveCmd), "fixture relative save");
            check(saveResp.getBool("ok", false), "relative project save succeeds");
            check(saveResp.getString("path") ==
                      "assets/animations/saved_relative.vkanim",
                  "relative project save reports assets/animations path");
            check(fs::is_regular_file(fixtureRoot / "assets" / "animations" /
                                      "saved_relative.vkanim"),
                  "relative project save writes into assets/animations");
            check(!fs::exists(fixtureRoot / "output" / "animations" /
                              "saved_relative.vkanim"),
                  "relative project save does not write into legacy directory");
        }
    }

    // ── 3. Validation diagnostics are authoritative and structured ─────────
    {
        AnimationEditorApi api(root.string());
        const agentjson::Value newResp = parseJson(api.handleText("{\"cmd\":\"animation.project.new\"}"), "new");
        agentjson::Value project = newResp.find("project") ? *newResp.find("project") : agentjson::Value::object();
        // Invalid command type + missing dependency + frame mismatch + invalid command parameters.
        agentjson::Value log = agentjson::Value::object();
        log["schemaVersion"] = agentjson::Value(1);
        log["nextSequence"] = agentjson::Value("4");
        agentjson::Value commands = agentjson::Value::array();
        auto makeCmd = [](const std::string& id, const std::string& type, double time, int frame,
                          int seq, const std::string& paramsJson, const std::vector<std::string>& deps) {
            agentjson::Value c = parseJson(
                "{\"id\":\"" + id + "\",\"type\":\"" + type + "\",\"schemaVersion\":1,\"time\":" +
                std::to_string(time) + ",\"frame\":" + std::to_string(frame) + ",\"sequence\":" +
                std::to_string(seq) + ",\"target\":\"\",\"parameters\":" + paramsJson +
                ",\"dependencies\":[],\"randomSeed\":\"0\",\"description\":\"\",\"group\":\"\",\"metadata\":null,\"enabled\":true,\"recorded\":true,\"status\":\"pending\",\"error\":\"\",\"validation\":\"\"}",
                "command");
            agentjson::Value d = agentjson::Value::array();
            for (const std::string& dep : deps) d.push(agentjson::Value(dep));
            c["dependencies"] = d;
            return c;
        };
        commands.push(makeCmd("cmd_ok", "ConfigureClouds", 0.0, 0, 1, "{\"coverage\":0.5}", {}));
        commands.push(makeCmd("cmd_bad_type", "NotARegisteredCommand", 1.0, 30, 2, "{}", {}));
        commands.push(makeCmd("cmd_bad_frame", "ConfigureClouds", 1.0, 99, 3, "{}", {}));
        commands.push(makeCmd("cmd_missing_dep", "ConfigureClouds", 1.0, 30, 4, "{}", {"cmd_does_not_exist"}));
        log["commands"] = commands;
        project["commandLog"] = log;
        const std::string validateCmd = "{\"cmd\":\"animation.project.validate\",\"project\":" +
            agentjson::dump(project) + "}";
        const agentjson::Value vr = parseJson(api.handleText(validateCmd), "validate invalid");
        check(vr.getBool("ok", false), "validate request succeeds for invalid project");
        check(!vr.getBool("valid", true), "invalid project reports valid=false");
        const auto* errors = vr.find("errors");
        check(errors && errors->isArray() && errors->items().size() >= 3, "validation returns multiple structured errors");
        const auto* cmdErrors = vr.find("commandErrors");
        check(cmdErrors && cmdErrors->isObject(), "validation returns per-command error map");
        bool hasBadType = false, hasBadFrame = false, hasMissing = false;
        if (cmdErrors && cmdErrors->isObject()) {
            hasBadType = cmdErrors->find("cmd_bad_type") != nullptr;
            hasBadFrame = cmdErrors->find("cmd_bad_frame") != nullptr;
            hasMissing = cmdErrors->find("cmd_missing_dep") != nullptr;
        }
        check(hasBadType, "unknown command type mapped to command id");
        check(hasBadFrame, "frame/time mismatch mapped to command id");
        check(hasMissing, "missing dependency mapped to command id");
        // Error messages mention command IDs so the UI can navigate.
        bool messageHasId = false;
        for (const auto& e : errors ? errors->items() : std::vector<agentjson::Value>{}) {
            if (e.find("commandId") && e.find("commandId")->asString() == "cmd_bad_type") messageHasId = true;
        }
        check(messageHasId, "structured errors include commandId");

        // Invalid project save must be refused and not create the file.
        const fs::path badPath = logDir / "invalid.vkanim";
        const std::string saveBad = "{\"cmd\":\"animation.project.save\",\"path\":\"" +
            badPath.generic_string() + "\",\"project\":" + agentjson::dump(project) + "}";
        const agentjson::Value sb = parseJson(api.handleText(saveBad), "save invalid");
        check(!sb.getBool("ok", true), "invalid project save is rejected");
        check(!fs::exists(badPath), "rejected save did not write a file");

        // Dependency cycle diagnostics.
        const std::string cycleCmd = "{\"cmd\":\"animation.project.new\"}";
        const agentjson::Value cn = parseJson(api.handleText(cycleCmd), "cycle new");
        agentjson::Value cp = *cn.find("project");
        agentjson::Value cycleLog = agentjson::Value::object();
        cycleLog["schemaVersion"] = agentjson::Value(1);
        cycleLog["nextSequence"] = agentjson::Value("3");
        agentjson::Value cr = agentjson::Value::array();
        cr.push(makeCmd("cmd_a", "ConfigureClouds", 0.0, 0, 1, "{}", {"cmd_b"}));
        cr.push(makeCmd("cmd_b", "ConfigureClouds", 0.0, 0, 2, "{}", {"cmd_a"}));
        cycleLog["commands"] = cr;
        cp["commandLog"] = cycleLog;
        const agentjson::Value cvr = parseJson(api.handleText("{\"cmd\":\"animation.project.validate\",\"project\":" +
            agentjson::dump(cp) + "}"), "cycle validate");
        check(!cvr.getBool("valid", true), "dependency cycle makes project invalid");
        bool cycleMentioned = false;
        for (const auto& e : cvr.find("errors") ? cvr.find("errors")->items() : std::vector<agentjson::Value>{}) {
            if (e.getString("message").find("cycle") != std::string::npos) cycleMentioned = true;
        }
        check(cycleMentioned, "dependency cycle error is reported");
    }

    // ── 4. Render integration: validation gate, existing callback contract,
    //       status snapshot gating and video retrieval only after confirmation ─
    {
        AnimationEditorApi api(root.string());
        const agentjson::Value newResp = parseJson(api.handleText("{\"cmd\":\"animation.project.new\"}"), "new render");
        const agentjson::Value project = newResp.find("project") ? *newResp.find("project") : agentjson::Value::object();

        // No render backend (CPU-only bin/server) must reject clearly.
        const agentjson::Value noBackend = parseJson(api.handleText("{\"cmd\":\"animation.render.start\",\"project\":" +
            agentjson::dump(project) + "}"), "no backend");
        check(!noBackend.getBool("ok", true), "render.start without backend is rejected");
        check(noBackend.getString("error").find("CPU-only") != std::string::npos ||
              noBackend.getString("error").find("Vulkan") != std::string::npos,
              "CPU-only render error explains requirement");

        int startCalls = 0;
        std::string startedProjectPath;
        std::string startedProjectText;
        AnimationEditorApi::RenderCallbacks cb;
        cb.start = [&](const std::string& projectPath, std::string* error) -> bool {
            ++startCalls;
            startedProjectPath = projectPath;
            if (!fs::is_regular_file(projectPath)) {
                if (error) *error = "job project missing";
                return false;
            }
            startedProjectText = readFile(projectPath);
            return !startedProjectText.empty();
        };
        cb.cancel = [&]() {};
        api.setRenderCallbacks(cb);
        check(api.hasRenderBackend(), "hasRenderBackend true after callbacks set");

        // Invalid project must not invoke the render backend callback.
        agentjson::Value invalid = project;
        invalid["format"] = agentjson::Value("not-an-animation");
        const agentjson::Value invalidResp = parseJson(api.handleText(
            "{\"cmd\":\"animation.render.start\",\"project\":" + agentjson::dump(invalid) + "}"), "invalid render");
        check(!invalidResp.getBool("ok", true), "invalid project render.start rejected");
        check(startCalls == 0, "invalid project does not call render backend");

        // Valid project submits through the callback with overridden MP4 output settings.
        const agentjson::Value startResp = parseJson(api.handleText(
            "{\"cmd\":\"animation.render.start\",\"id\":\"r1\",\"project\":" + agentjson::dump(project) + "}"), "render start");
        check(startResp.getBool("ok", false), "valid project render.start succeeds");
        check(startCalls == 1, "render backend callback invoked once");
        check(!startedProjectPath.empty() && !startedProjectText.empty(),
              "job project file exists and was readable by backend when started");
        const agentjson::Value jobProject = parseJson(startedProjectText, "job project");
        const auto* rs = jobProject.find("renderSettings");
        check(rs && rs->getString("outputMode") == "mp4", "job project forces MP4 output mode");
        check(rs && rs->getString("outputDirectory").find("logs/animation-graph/jobs/") != std::string::npos,
              "job output directory is under logs/animation-graph/jobs");
        check(rs && rs->getString("videoPath") == "render.mp4", "job project video path");
        check(!fs::exists(startedProjectPath), "temporary job project copy removed after backend load");
        const auto* job = startResp.find("job");
        check(job && job->getString("state") == "rendering", "start returns rendering job");
        check(job && !job->getBool("videoAvailable", true), "video not available at start");
        const std::string jobId = job ? job->getString("id") : std::string();
        check(!jobId.empty(), "job id returned");
        check(api.isRenderBusy(), "render busy after start");

        // Status polling uses the published thread-safe snapshot and only marks
        // videoAvailable after completion AND the MP4 exists on disk.
        AnimationEditorRenderStatus status;
        status.state = "rendering";
        status.active = true;
        status.currentFrame = 5;
        status.totalFrames = 30;
        status.submittedFrames = 5;
        status.encodedFrames = 4;
        status.statusMessage = "Rendering...";
        api.updateRenderStatus(status);
        {
            const agentjson::Value sr = parseJson(api.handleText(
                "{\"cmd\":\"animation.render.status\",\"jobId\":\"" + jobId + "\"}"), "status rendering");
            check(sr.getBool("ok", false), "render.status succeeds during rendering");
            const auto* sj = sr.find("job");
            check(sj && sj->getString("state") == "rendering", "status reports rendering");
            check(sj && sj->getInt("totalFrames", 0) == 30, "status reports total frames");
            check(sj && !sj->getBool("videoAvailable", true), "videoAvailable false while rendering");
        }
        {
            std::string vpath, vtype, verror;
            int vstatus = 0;
            check(!api.resolveVideo("job=" + jobId, vpath, vtype, verror, vstatus),
                  "video GET handler refuses before completion");
            check(vstatus == 409, "video GET returns conflict before completion");
        }

        // Completed without an actual file must not become available.
        status.state = "completed";
        status.active = false;
        status.currentFrame = 30;
        status.submittedFrames = 30;
        status.encodedFrames = 30;
        status.statusMessage = "Render complete";
        status.videoPath = (root / "logs" / "animation-graph" / "jobs" / jobId / "render.mp4").generic_string();
        api.updateRenderStatus(status);
        {
            const agentjson::Value sr = parseJson(api.handleText(
                "{\"cmd\":\"animation.render.status\",\"jobId\":\"" + jobId + "\"}"), "status missing file");
            const auto* sj = sr.find("job");
            check(sj && !sj->getBool("videoAvailable", true),
                  "completed without an existing video file is not exposed as available");
            check(api.isRenderBusy(), "job waits while video file is missing");
        }

        // Create the rendered MP4 and publish completion again; now the GET
        // handler resolves the file and status exposes the video URL.
        check(writeFile(status.videoPath, "FAKE-MP4-BYTES"), "fake rendered MP4 written");
        api.updateRenderStatus(status);
        check(!api.isRenderBusy(), "job completes once the rendered video exists");
        {
            const agentjson::Value sr = parseJson(api.handleText(
                "{\"cmd\":\"animation.render.status\",\"jobId\":\"" + jobId + "\"}"), "status complete");
            const auto* sj = sr.find("job");
            check(sj && sj->getString("state") == "completed", "status reports completed");
            check(sj && sj->getBool("videoAvailable", false), "videoAvailable true after completion+file");
            check(sj && sj->getString("videoUrl") == "/animation/video?job=" + jobId,
                  "videoUrl points at existing GET route");
        }
        {
            std::string vpath, vtype, verror;
            int vstatus = 0;
            check(api.resolveVideo("job=" + jobId + "&cache=1", vpath, vtype, verror, vstatus),
                  "video GET handler resolves completed MP4");
            check(vstatus == 200, "video GET status 200");
            check(vtype == "video/mp4", "video GET content type video/mp4");
            check(fs::equivalent(vpath, fs::path(status.videoPath)), "video GET path is rendered MP4");
            vstatus = 0;
            check(!api.resolveVideo("job=missing_job", vpath, vtype, verror, vstatus), "unknown job rejected");
            check(vstatus == 404, "unknown job status 404");
            vstatus = 0;
            check(!api.resolveVideo("", vpath, vtype, verror, vstatus), "missing job query rejected");
            check(vstatus == 400, "missing job query status 400");
        }

        // A second start while not busy works; cancel sets the render-thread
        // cancel flag and is consumed by the app render loop.
        const agentjson::Value start2 = parseJson(api.handleText(
            "{\"cmd\":\"animation.render.start\",\"project\":" + agentjson::dump(project) + "}"), "render start 2");
        check(start2.getBool("ok", false), "second render starts after completion");
        const std::string jobId2 = start2.find("job") ? start2.find("job")->getString("id") : std::string();
        const agentjson::Value cancelResp = parseJson(api.handleText(
            "{\"cmd\":\"animation.render.cancel\",\"jobId\":\"" + jobId2 + "\"}"), "cancel");
        check(cancelResp.getBool("ok", false), "render.cancel succeeds");
        check(api.cancelRequested(), "cancel request flag set for render loop");
        check(api.consumeCancelRequest(), "cancel request consumable once");
        check(!api.cancelRequested(), "cancel flag cleared after consume");

        // Clear job state by marking cancelled snapshot.
        AnimationEditorRenderStatus cancelledStatus;
        cancelledStatus.state = "cancelled";
        cancelledStatus.active = false;
        cancelledStatus.statusMessage = "Render cancelled";
        api.updateRenderStatus(cancelledStatus);
        {
            const agentjson::Value sr = parseJson(api.handleText(
                "{\"cmd\":\"animation.render.status\",\"jobId\":\"" + jobId2 + "\"}"), "status cancelled");
            const auto* sj = sr.find("job");
            check(sj && sj->getString("state") == "cancelled", "cancelled status propagated");
            check(sj && !sj->getBool("videoAvailable", true), "cancelled job has no video");
        }
    }

    std::printf("animation_editor_api_test: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
