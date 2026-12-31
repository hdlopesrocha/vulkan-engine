// CPU contract test for the four Civilization lab recipe controllers and
// their scene-configuration sync (Vulkan-free).
#include <iostream>
#include <string>

#include "src/app/controllers/CivilizationLabController.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"
#include "src/world/civilizations/AgricultureLabRecipe.hpp"
#include "src/world/civilizations/ArchitectureLabRecipe.hpp"
#include "src/world/civilizations/GardenLabRecipe.hpp"
#include "src/world/civilizations/ReligiousLabRecipe.hpp"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; \
    std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static bool loadSceneConfiguration(const char* path, geojson::Value& config) {
    geojson::Value root;
    std::string error;
    if (!geojson::parseFile(path, root, error)) {
        std::cerr << "parse failed: " << path << ": " << error << "\n";
        return false;
    }
    const geojson::Value* sceneConfig = root.find("sceneConfiguration");
    if (!sceneConfig || !sceneConfig->isObject()) return false;
    config = *sceneConfig;
    return true;
}

int main() {
    const struct {
        const char* path;
        CivilizationLabController::Kind kind;
        size_t entries;
    } scenes[] = {
        {"assets/scenes/architecture-lab.vkscene",
         CivilizationLabController::Kind::Architecture, 5},
        {"assets/scenes/religious-architecture-lab.vkscene",
         CivilizationLabController::Kind::Religious, 4},
        {"assets/scenes/garden-lab.vkscene",
         CivilizationLabController::Kind::Gardens, 9},
        {"assets/scenes/agriculture-lab.vkscene",
         CivilizationLabController::Kind::Agriculture, 9},
    };
    for (const auto& scene : scenes) {
        geojson::Value config;
        CHECK(loadSceneConfiguration(scene.path, config));
        CivilizationLabController controller;
        CHECK(controller.configure(config));
        CHECK(controller.kind() == scene.kind);
        CHECK(controller.entryCount() == scene.entries);
        CHECK(controller.diagnosticCount() == scene.entries);
        CHECK(controller.hasDatabase());
        for (size_t i = 0; i < controller.diagnosticCount(); ++i) {
            const auto* diag = controller.diagnostic(i);
            CHECK(diag != nullptr);
            if (diag) {
                CHECK(diag->primitives > 0);
                CHECK(diag->valid);
            }
        }
        glm::vec3 lo(0.0f), hi(0.0f);
        CHECK(controller.combinedBounds(lo, hi));
        CHECK(hi.x > lo.x);
        CHECK(controller.selectedBounds(lo, hi));
        // Recipe synchronization into an unrelated-key-preserving object.
        geojson::Value output = config;
        documentJsonSetMember(output, "unrelated", geojson::Value{});
        controller.writeConfiguration(output);
        CivilizationLabController reread;
        CHECK(reread.configure(output));
        CHECK(reread.kind() == scene.kind);
        CHECK(reread.entryCount() == scene.entries);
        // Comparison add/remove preserves entries and determinism.
        CHECK(controller.addComparisonEntry());
        CHECK(controller.entryCount() == scene.entries + 1);
        CHECK(controller.hasPendingEdits());
        CHECK(controller.removeSelectedEntry());
        CHECK(controller.entryCount() == scene.entries);
        CHECK(controller.resetToInitial());
        CHECK(controller.entryCount() == scene.entries);
        // Deterministic diagnostics for identical configuration.
        CivilizationLabController again;
        CHECK(again.configure(config));
        CHECK(again.diagnosticCount() == controller.diagnosticCount());
        for (size_t i = 0; i < controller.diagnosticCount(); ++i) {
            CHECK(controller.diagnostic(i)->primitives ==
                  again.diagnostic(i)->primitives);
            CHECK(controller.diagnostic(i)->sceneMin ==
                  again.diagnostic(i)->sceneMin);
            CHECK(controller.diagnostic(i)->sceneMax ==
                  again.diagnostic(i)->sceneMax);
        }
    }
    // Non-lab configuration leaves the controller unconfigured.
    geojson::Value empty;
    empty.type = geojson::Value::Type::Object;
    CivilizationLabController none;
    CHECK(!none.configure(empty));
    CHECK(!none.configured());

    // Agricultural orchard/vineyard toggles round-trip and are honored.
    AgriculturalLandscapeConfig agricultural;
    agricultural.tradition = "douro";
    agricultural.regionId = "portugal-douro";
    agricultural.periodId = "portuguese-baroque";
    agricultural.year = 1800;
    agricultural.seed = 601;
    agricultural.vineyardEnabled = false;
    agricultural.orchardEnabled = false;
    agricultural.preferredTrees = {"olive"};
    geojson::Value agriJson = agricultural.toJson();
    AgriculturalLandscapeConfig roundTrip;
    CHECK(roundTrip.fromJson(agriJson));
    CHECK(!roundTrip.vineyardEnabled);
    CHECK(!roundTrip.orchardEnabled);
    CHECK(roundTrip.preferredTrees.size() == 1 &&
          roundTrip.preferredTrees[0] == "olive");

    std::cout << "civilization_lab_controller_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
