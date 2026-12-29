// CPU contract test for Task 23 species-aware leaf translucency, canopy light
// distribution and seasonal/wetness/LOD response.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalCanopyLight.hpp"
#include "src/world/botanical/BotanicalLeafOpticsCatalog.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;
void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void testOpticsCatalogAndResponse() {
    std::string error;
    check(BotanicalLeafOpticsCatalog::validateAll(&error),
          "leaf optics catalogue validates: " + error);
    const auto profiles = BotanicalLeafOpticsCatalog::profiles();
    check(profiles.size() == 15, "optics profiles cover 15 leaf species");
    std::set<std::string> ids;
    for (const auto& o : profiles) {
        check(ids.insert(o.speciesId).second, "optics id unique");
        check(o.validate(&error), "optics profile valid: " + o.speciesId);
        const std::string json = documentJsonString(o.toJson());
        BotanicalLeafOptics loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "optics JSON round-trip: " + error);
        check(loaded.speciesId == o.speciesId &&
                  loaded.thickness == o.thickness &&
                  loaded.translucency == o.translucency &&
                  loaded.needleOrScale == o.needleOrScale &&
                  loaded.transmissionColor == o.transmissionColor,
              "optics round-trip fields: " + o.speciesId);
        BotanicalLeafOptics broken = o;
        broken.translucency = 2.0f;
        check(!broken.validate(&error), "out-of-range translucency rejected");
    }
    const auto& birch = BotanicalLeafOpticsCatalog::profileFor("betula-pendula");
    const auto& cork = BotanicalLeafOpticsCatalog::profileFor("quercus-suber");
    const auto& olive = BotanicalLeafOpticsCatalog::profileFor("olea-europaea");
    const auto& pine = BotanicalLeafOpticsCatalog::profileFor("pinus-pinaster");
    const auto& cypress =
        BotanicalLeafOpticsCatalog::profileFor("cupressus-sempervirens");
    check(birch.thickness < cork.thickness &&
              birch.translucency > cork.translucency &&
              birch.translucency > pine.translucency,
          "thin deciduous birch transmits more than leathery cork/needle pine");
    check(cork.thickness > olive.thickness ||
              cork.translucency < olive.translucency,
          "leathery cork and olive optics differ from thin/needle species");
    check(pine.needleOrScale && cypress.needleOrScale &&
              !birch.needleOrScale,
          "needle/scale species marked for distinct optical behaviour");
    check(olive.backColor.r > olive.frontColor.r &&
              olive.backColor.r > 0.42f,
          "pale olive underside reflected in back colour");

    const glm::vec3 light(0.0f, 0.5f, -0.866f);
    const glm::vec3 view(0.0f, 0.3f, 0.954f);
    const glm::vec3 white(1.0f);
    const auto birchSample = BotanicalLeafOpticsCatalog::evaluate(
        birch, light, view, white, 0.7f, 0.0f, 0.4f);
    const auto corkSample = BotanicalLeafOpticsCatalog::evaluate(
        cork, light, view, white, 0.7f, 0.0f, 0.4f);
    const auto pineSample = BotanicalLeafOpticsCatalog::evaluate(
        pine, light, view, white, 0.7f, 0.0f, 0.4f);
    check(birchSample.transmittance > corkSample.transmittance &&
              birchSample.transmittance > pineSample.transmittance,
          "optics evaluation reflects thin vs thick transmission");
    check(birchSample.transmittedRadiance.x + birchSample.transmittedRadiance.y +
                  birchSample.transmittedRadiance.z >
              corkSample.transmittedRadiance.x + corkSample.transmittedRadiance.y +
                  corkSample.transmittedRadiance.z,
          "thin leaves produce stronger transmitted radiance");
    check(birchSample.backlight > 0.0f && birchSample.specular >= 0.0f,
          "backlighting/specular finite and positive");
    for (int i = 0; i < 50; ++i) {
        for (float wet : {0.0f, 0.5f, 1.0f}) {
            for (float y = 0.05f; y < 1.0f; y += 0.15f) {
                const auto s = BotanicalLeafOpticsCatalog::evaluate(
                    birch, light, view, white, 0.6f, wet, y);
                check(std::isfinite(s.transmittance) &&
                          s.transmittance >= 0.0f && s.transmittance <= 1.0f &&
                          std::isfinite(s.backlight) &&
                          std::isfinite(s.transmittedRadiance.x) &&
                          std::isfinite(s.frontRadiance.x) &&
                          std::isfinite(s.specular) &&
                          std::isfinite(s.seasonalDrop),
                      "optics sample finite/bounded");
            }
        }
        break;
    }
    const auto dry = BotanicalLeafOpticsCatalog::evaluate(
        birch, light, view, white, 0.7f, 0.0f, 0.4f);
    const auto wet = BotanicalLeafOpticsCatalog::evaluate(
        birch, light, view, white, 0.7f, 1.0f, 0.4f);
    check(wet.transmittance < dry.transmittance &&
              wet.frontRadiance.x < dry.frontRadiance.x &&
              wet.wetFactor > dry.wetFactor,
          "wet leaf darkens and loses transmission");
    const auto summer = BotanicalLeafOpticsCatalog::evaluate(
        birch, light, view, white, 0.7f, 0.0f, 0.4f);
    const auto autumn = BotanicalLeafOpticsCatalog::evaluate(
        birch, light, view, white, 0.7f, 0.0f, 0.85f);
    check(autumn.transmittance < summer.transmittance &&
              autumn.seasonalDrop > summer.seasonalDrop,
          "deciduous senescence reduces transmission");
    const auto evergreenAutumn = BotanicalLeafOpticsCatalog::evaluate(
        cork, light, view, white, 0.7f, 0.0f, 0.85f);
    check(evergreenAutumn.seasonalDrop < 0.05f &&
              evergreenAutumn.transmittance > 0.0f,
          "evergreen optics remain active in autumn");
}

BotanicalCanopyLightResult evaluateCanopy(float cover, float density,
                                          float thickness, float sunElev,
                                          float cloud, float season,
                                          float windTime) {
    return BotanicalCanopyLight::evaluate(
        cover, density, thickness, 0.35f, sunElev, cloud, season, windTime,
        0.4f);
}

void testCanopyLighting() {
    // Dense holm-oak-like canopy vs open cork-oak woodland.
    const auto dense = evaluateCanopy(0.85f, 0.90f, 0.58f, 55.0f, 0.1f, 1.0f,
                                      1.2f);
    const auto open = evaluateCanopy(0.35f, 0.55f, 0.52f, 55.0f, 0.1f, 1.0f,
                                     1.2f);
    check(dense.interception > open.interception &&
              dense.understoryLight < open.understoryLight &&
              dense.groundLight < open.groundLight &&
              dense.shadowFactor > open.shadowFactor,
          "dense canopy intercepts more and shades understory/ground more");
    for (float v : {dense.interception, dense.understoryLight,
                    dense.groundLight, dense.shadowFactor,
                    dense.directFraction, dense.diffuseFraction,
                    dense.gapVariation}) {
        check(std::isfinite(v) && v >= 0.0f, "canopy light values finite/positive");
    }
    check(dense.interception <= 1.0f && dense.shadowFactor <= 1.0f &&
              dense.directFraction + dense.diffuseFraction <= 1.0001f,
          "canopy light factors bounded");
    // Sun elevation and cloud cover response.
    const auto lowSun = evaluateCanopy(0.6f, 0.7f, 0.4f, 5.0f, 0.1f, 1.0f, 0.0f);
    const auto highSun = evaluateCanopy(0.6f, 0.7f, 0.4f, 75.0f, 0.1f, 1.0f, 0.0f);
    check(highSun.directFraction >= lowSun.directFraction &&
              highSun.groundLight >= lowSun.groundLight,
          "higher sun increases direct ground illumination");
    const auto overcast = evaluateCanopy(0.6f, 0.7f, 0.4f, 60.0f, 0.95f, 1.0f,
                                         0.0f);
    const auto clear = evaluateCanopy(0.6f, 0.7f, 0.4f, 60.0f, 0.0f, 1.0f, 0.0f);
    check(overcast.directFraction < clear.directFraction &&
              overcast.shadowFactor < clear.shadowFactor,
          "cloud cover reduces direct lighting and shadow contrast");
    // Wind moves light flecks/gaps over time deterministically.
    const auto windA = evaluateCanopy(0.7f, 0.8f, 0.4f, 55.0f, 0.1f, 1.0f, 1.0f);
    const auto windB = evaluateCanopy(0.7f, 0.8f, 0.4f, 55.0f, 0.1f, 1.0f, 2.4f);
    check(std::fabs(windA.gapVariation - windB.gapVariation) > 1e-5f ||
              std::fabs(windA.groundLight - windB.groundLight) > 1e-6f,
          "wind shifts under-canopy light pattern over time");
    // Seasonal canopy density changes interception/ground light.
    const auto summer = evaluateCanopy(0.75f, 0.85f, 0.30f, 60.0f, 0.1f, 1.0f,
                                       0.0f);
    const auto winter = evaluateCanopy(0.75f, 0.85f, 0.30f, 60.0f, 0.1f, 0.25f,
                                       0.0f);
    check(winter.interception < summer.interception &&
              winter.groundLight > summer.groundLight,
          "deciduous winter canopy lets more ground light through");
    // LOD density scales preserve relative interception ordering.
    const auto near = evaluateCanopy(0.55f, 0.90f, 0.45f, 55.0f, 0.1f, 1.0f, 0.0f);
    const auto far = evaluateCanopy(0.55f, 0.45f, 0.45f, 55.0f, 0.1f, 1.0f, 0.0f);
    check(near.interception >= far.interception &&
              near.groundLight <= far.groundLight,
          "density-conserving LOD keeps canopy radiation ordering coherent");
    // Leaf transmission helper behaves consistently with optics.
    check(BotanicalCanopyLight::leafTransmissionFactor(0.2f, 0.5f, 0.0f) >
              BotanicalCanopyLight::leafTransmissionFactor(0.9f, 0.5f, 0.0f) &&
              BotanicalCanopyLight::leafTransmissionFactor(0.3f, 0.4f, 1.0f) <
                  BotanicalCanopyLight::leafTransmissionFactor(0.3f, 0.4f, 0.0f),
          "leaf transmission helper obeys thickness/wetness response");
}

void testPerformance() {
    const auto start = std::chrono::steady_clock::now();
    double checksum = 0.0;
    constexpr int kIterations = 200000;
    for (int i = 0; i < kIterations; ++i) {
        const float t = static_cast<float>(i) * 0.001f;
        const auto r = BotanicalCanopyLight::evaluate(
            0.65f, 0.8f, 0.4f, 0.35f, 45.0f + 10.0f * std::sin(t),
            0.2f, 1.0f, t, 0.5f);
        checksum += r.groundLight + r.interception;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "canopy light benchmark output");
    std::printf("BENCH canopy light: %d evals in %.3f ms (%.1f ns/eval)\n",
                kIterations, ms, ms * 1.0e6 / kIterations);
}

} // namespace

int main() {
    testOpticsCatalogAndResponse();
    testCanopyLighting();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
