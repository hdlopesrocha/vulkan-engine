// CPU contract test for Task 13 species-aware bark/wood generation:
// distinct species models, age/diameter/moisture/damage variation, cork removal,
// exposed wood, serialization, existing material/TreeParameters mapping and
// deterministic bounded evaluation.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalBarkCatalog.hpp"
#include "src/world/botanical/BotanicalBarkMaterial.hpp"
#include "src/world/botanical/BotanicalBarkProfile.hpp"
#include "src/world/botanical/BotanicalWoodProfile.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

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

struct Signature {
    glm::vec3 meanAlbedo{0.0f};
    float meanHeight = 0.0f;
    float meanFissure = 0.0f;
    float meanExposed = 0.0f;
    float meanCork = 0.0f;
    float meanRoughness = 0.0f;
};

bool finiteSample(const BotanicalBarkSample& s) {
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(s.albedo[i]) || !std::isfinite(s.height))
            return false;
    return std::isfinite(s.fissure) && std::isfinite(s.exposedWood) &&
           std::isfinite(s.cork) && std::isfinite(s.moss) &&
           std::isfinite(s.lichen) && std::isfinite(s.roughness) &&
           std::isfinite(s.ao) && std::isfinite(s.moisture);
}

Signature signature(const BotanicalBarkProfile& profile,
                    const BotanicalBarkQuery& query) {
    Signature sig;
    constexpr int kGrid = 12;
    for (int y = 0; y < kGrid; ++y) {
        for (int x = 0; x < kGrid; ++x) {
            const glm::vec2 uv((static_cast<float>(x) + 0.37f) / kGrid,
                               (static_cast<float>(y) + 0.41f) / kGrid);
            const BotanicalBarkSample s = profile.sample(query, uv);
            sig.meanAlbedo += s.albedo;
            sig.meanHeight += s.height;
            sig.meanFissure += s.fissure;
            sig.meanExposed += s.exposedWood;
            sig.meanCork += s.cork;
            sig.meanRoughness += s.roughness;
        }
    }
    const float inv = 1.0f / static_cast<float>(kGrid * kGrid);
    sig.meanAlbedo *= inv;
    sig.meanHeight *= inv;
    sig.meanFissure *= inv;
    sig.meanExposed *= inv;
    sig.meanCork *= inv;
    sig.meanRoughness *= inv;
    return sig;
}

void testCatalogAndSerialization() {
    std::string error;
    check(BotanicalBarkCatalog::validateAll(&error),
          "bark/wood catalog validates: " + error);
    const auto profiles = BotanicalBarkCatalog::profiles();
    check(profiles.size() == 7, "seven species bark profiles");
    for (const BotanicalBarkProfile& p : profiles) {
        check(!p.speciesId.empty(), "bark profile has species id");
        check(p.model != BotanicalBarkModel::Count, "bark model valid");
        check(BotanicalBarkCatalog::find(p.speciesId) != nullptr,
              "bark profile findable: " + p.speciesId);
        check(BotanicalBarkCatalog::wood(p.speciesId) != nullptr,
              "wood profile present: " + p.speciesId);
        const std::string json = p.toJson().object.empty()
                                     ? std::string()
                                     : documentJsonString(p.toJson());
        BotanicalBarkProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "bark profile JSON round-trip: " + error);
        check(loaded.model == p.model && loaded.materialBase == p.materialBase &&
                  loaded.matureColor == p.matureColor &&
                  loaded.fissureDepth == p.fissureDepth &&
                  loaded.corkThickness == p.corkThickness &&
                  loaded.peelAmount == p.peelAmount,
              "bark profile round-trip fields: " + p.speciesId);
        const BotanicalWoodProfile& w = BotanicalBarkCatalog::woodFor(p.speciesId);
        const std::string wjson = documentJsonString(w.toJson());
        BotanicalWoodProfile wloaded;
        check(wloaded.fromJson(documentJsonParseOrNull(wjson), &error),
              "wood profile JSON round-trip: " + error);
        check(wloaded.earlyColor == w.earlyColor &&
                  wloaded.ringContrast == w.ringContrast &&
                  wloaded.knotDensity == w.knotDensity,
              "wood profile round-trip fields: " + p.speciesId);
        BotanicalBarkProfile broken = p;
        broken.roughness = std::nanf("");
        check(!broken.validate(&error), "non-finite bark rejected");
        broken = p;
        broken.fissureDepth = 4.0f;
        check(!broken.validate(&error), "out-of-range bark rejected");
    }
    check(BotanicalBarkCatalog::find("olea-europaea")->model ==
              BotanicalBarkModel::Olive,
          "olive uses twisted olive model");
    check(BotanicalBarkCatalog::find("quercus-suber")->model ==
              BotanicalBarkModel::CorkOak,
          "cork oak uses cork model");
    check(BotanicalBarkCatalog::find("arbutus-unedo")->model ==
              BotanicalBarkModel::StrawberryTree,
          "strawberry tree uses peeling model");
    check(BotanicalBarkCatalog::find("pinus-pinaster")->model ==
              BotanicalBarkModel::MaritimePine,
          "maritime pine model distinct from stone pine");
    check(BotanicalBarkCatalog::find("pinus-pinea")->model ==
              BotanicalBarkModel::StonePine,
          "stone pine uses mosaic plate model");
    check(BotanicalBarkCatalog::find("quercus-ilex")->model ==
              BotanicalBarkModel::HolmOak,
          "holm oak uses dense fissure model");
    check(BotanicalBarkCatalog::find("olea-europaea")->materialBase !=
              BotanicalBarkCatalog::find("quercus-suber")->materialBase,
          "species bark material bases distinct where needed");
}

void testSpeciesDistinctnessAndResponse() {
    BotanicalBarkQuery query;
    query.seed = 17;
    query.age01 = 0.8f;
    query.diameterMeters = 0.55f;
    query.moisture = 0.35f;
    query.sunExposure = 0.7f;
    query.moss = 0.25f;
    query.lichen = 0.25f;

    const BotanicalBarkProfile& cork =
        BotanicalBarkCatalog::profileFor("quercus-suber");
    const BotanicalBarkProfile& holm =
        BotanicalBarkCatalog::profileFor("quercus-ilex");
    const BotanicalBarkProfile& olive =
        BotanicalBarkCatalog::profileFor("olea-europaea");
    const BotanicalBarkProfile& strawberry =
        BotanicalBarkCatalog::profileFor("arbutus-unedo");

    const Signature corkSig = signature(cork, query);
    const Signature holmSig = signature(holm, query);
    const Signature oliveSig = signature(olive, query);
    const Signature strawberrySig = signature(strawberry, query);

    check(corkSig.meanCork > 0.5f && corkSig.meanCork > holmSig.meanCork,
          "cork oak has thick cork coverage");
    check(corkSig.meanFissure > 0.1f && holmSig.meanFissure > 0.1f,
          "cork and holm produce real fissures");
    check(strawberrySig.meanExposed > 0.1f &&
              strawberrySig.meanExposed > holmSig.meanExposed,
          "strawberry tree peeling exposes contrasting surface");
    check(corkSig.meanHeight != holmSig.meanHeight ||
              glm::length(corkSig.meanAlbedo - holmSig.meanAlbedo) > 0.02f,
          "cork and holm bark differ structurally");
    check(glm::length(oliveSig.meanAlbedo - corkSig.meanAlbedo) > 0.015f ||
              std::fabs(oliveSig.meanHeight - corkSig.meanHeight) > 0.02f,
          "olive bark distinct from cork");
    check(glm::length(strawberrySig.meanAlbedo - oliveSig.meanAlbedo) > 0.02f ||
              std::fabs(strawberrySig.meanExposed - oliveSig.meanExposed) > 0.1f,
          "strawberry bark distinct from olive");

    // Age young vs mature cork.
    BotanicalBarkQuery young = query;
    young.age01 = 0.12f;
    young.diameterMeters = 0.09f;
    const Signature youngCork = signature(cork, young);
    check(corkSig.meanFissure > youngCork.meanFissure ||
              std::fabs(corkSig.meanHeight - youngCork.meanHeight) > 0.05f,
          "cork bark changes from young to mature");

    // Cork removal exposes under-bark and reduces intact cork.
    BotanicalBarkQuery removed = query;
    removed.corkRemoved = 0.9f;
    const BotanicalBarkSample before = cork.sample(query, {0.31f, 0.67f});
    const BotanicalBarkSample after = cork.sample(removed, {0.31f, 0.67f});
    check(after.exposedWood >= before.exposedWood,
          "cork removal increases exposed wood mask");
    check(after.cork <= before.cork + 1e-4f,
          "cork removal does not increase intact cork");

    // Moisture darkens albedo and reduces roughness.
    BotanicalBarkQuery wet = query;
    wet.moisture = 0.95f;
    BotanicalBarkQuery dry = query;
    dry.moisture = 0.05f;
    const BotanicalBarkSample wetS = cork.sample(wet, {0.22f, 0.55f});
    const BotanicalBarkSample dryS = cork.sample(dry, {0.22f, 0.55f});
    const float wetL = wetS.albedo.x + wetS.albedo.y + wetS.albedo.z;
    const float dryL = dryS.albedo.x + dryS.albedo.y + dryS.albedo.z;
    check(wetL <= dryL + 1e-4f, "moisture darkens bark albedo");
    check(wetS.roughness <= dryS.roughness + 1e-4f,
          "moisture reduces bark roughness");

    // Pine plate models.
    const BotanicalBarkProfile& maritime =
        BotanicalBarkCatalog::profileFor("pinus-pinaster");
    const BotanicalBarkProfile& stone =
        BotanicalBarkCatalog::profileFor("pinus-pinea");
    BotanicalBarkQuery pine = query;
    pine.age01 = 0.3f;
    pine.diameterMeters = 0.15f;
    const Signature pineYoung = signature(maritime, pine);
    pine.age01 = 0.9f;
    pine.diameterMeters = 0.65f;
    const Signature pineOld = signature(maritime, pine);
    check(std::fabs(pineOld.meanHeight - pineYoung.meanHeight) > 0.005f ||
              std::fabs(pineOld.meanFissure - pineYoung.meanFissure) > 0.02f,
          "maritime pine bark changes with age/diameter");
    const Signature stoneSig = signature(stone, pine);
    check(glm::length(stoneSig.meanAlbedo - pineOld.meanAlbedo) > 0.01f ||
              std::fabs(stoneSig.meanHeight - pineOld.meanHeight) > 0.01f,
          "stone and maritime pine models differ");

    // All sample bounds finite across grid and extreme queries.
    for (const BotanicalBarkProfile& profile : BotanicalBarkCatalog::profiles()) {
        for (float age : {0.0f, 0.5f, 1.0f}) {
            for (float moisture : {0.0f, 1.0f}) {
                for (float removal : {0.0f, 1.0f}) {
                    BotanicalBarkQuery q = query;
                    q.age01 = age;
                    q.moisture = moisture;
                    q.corkRemoved = removal;
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 4; ++x) {
                            const BotanicalBarkSample s = profile.sample(
                                q, {x * 0.23f + 0.11f, y * 0.19f + 0.07f});
                            check(finiteSample(s),
                                  "bark sample finite: " + profile.speciesId);
                            check(s.roughness >= 0.0f && s.roughness <= 1.0f &&
                                      s.ao >= 0.0f && s.ao <= 1.0f &&
                                      s.fissure >= 0.0f && s.fissure <= 1.0f &&
                                      s.exposedWood >= 0.0f &&
                                      s.exposedWood <= 1.0f &&
                                      s.cork >= 0.0f && s.cork <= 1.0f,
                                  "bark sample in bounds: " + profile.speciesId);
                        }
                }
            }
        }
    }
}

void testWood() {
    const BotanicalWoodProfile& oak =
        BotanicalBarkCatalog::woodFor("quercus-suber");
    const BotanicalWoodProfile& pine =
        BotanicalBarkCatalog::woodFor("pinus-pinaster");
    const BotanicalWoodProfile& olive =
        BotanicalBarkCatalog::woodFor("olea-europaea");
    BotanicalBarkQuery q;
    q.seed = 33;
    q.age01 = 0.7f;
    q.moisture = 0.4f;
    q.damage = 0.4f;
    auto checkFinite = [&](const BotanicalWoodSample& s) {
        for (int i = 0; i < 3; ++i)
            check(std::isfinite(s.albedo[i]) && s.albedo[i] >= 0.0f &&
                      s.albedo[i] <= 1.0f,
                  "wood albedo bounded");
        check(std::isfinite(s.height) && std::isfinite(s.ring) &&
                  std::isfinite(s.grain) && std::isfinite(s.knot) &&
                  std::isfinite(s.scar) && std::isfinite(s.decay) &&
                  std::isfinite(s.roughness) && std::isfinite(s.ao),
              "wood sample finite");
        check(s.ring >= 0.0f && s.ring <= 1.0f &&
                  s.grain >= 0.0f && s.grain <= 1.0f &&
                  s.knot >= 0.0f && s.knot <= 1.0f &&
                  s.scar >= 0.0f && s.scar <= 1.0f &&
                  s.decay >= 0.0f && s.decay <= 1.0f,
              "wood masks in [0,1]");
    };
    for (int i = 0; i < 20; ++i) {
        const glm::vec3 p(0.11f * i, 0.07f * i, 0.19f - 0.03f * i);
        const BotanicalWoodSample a = oak.sample(q, p);
        const BotanicalWoodSample b = oak.sample(q, p);
        check(a.albedo == b.albedo && a.height == b.height &&
                  a.ring == b.ring && a.knot == b.knot && a.grain == b.grain,
              "wood sample deterministic");
        checkFinite(a);
        const BotanicalWoodSample cut = oak.sample(q, p, true);
        checkFinite(cut);
        checkFinite(pine.sample(q, p));
        checkFinite(olive.sample(q, p));
    }
    const BotanicalWoodSample oakS = oak.sample(q, {0.31f, 0.72f, 0.13f});
    const BotanicalWoodSample pineS = pine.sample(q, {0.31f, 0.72f, 0.13f});
    check(glm::length(oakS.albedo - pineS.albedo) > 1e-3f ||
              std::fabs(oakS.ring - pineS.ring) > 1e-3f,
          "wood species differ");
    BotanicalBarkQuery damaged = q;
    damaged.damage = 1.0f;
    damaged.moisture = 1.0f;
    const BotanicalWoodSample decayDmg = oak.sample(damaged, {0.31f, 0.72f, 0.13f});
    check(decayDmg.decay >= -1e-5f, "wood decay finite response");
}

void testMaterialBridge() {
    const BotanicalBarkProfile& cork =
        BotanicalBarkCatalog::profileFor("quercus-suber");
    const BotanicalWoodProfile& wood =
        BotanicalBarkCatalog::woodFor("quercus-suber");
    ProceduralTextureSettings settings;
    BotanicalBarkMaterial::applyToSettings(cork, settings);
    check(std::isfinite(settings.roughness) &&
              std::isfinite(settings.patternScale) &&
              std::isfinite(settings.relief) &&
              settings.roughness >= 0.02f && settings.roughness <= 1.0f,
          "bark material settings finite");
    check(settings.technique == ProceduralCompositionTechnique::SurfaceShift,
          "bark material uses surface-shift composition");

    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    tree::TreeParameters withBark = base;
    BotanicalBarkMaterial::applyToTreeParameters(cork, wood, withBark);
    check(withBark.barkMaterialBase == cork.materialBase,
          "bark bridge maps material base");
    check(withBark.barkRoughness == cork.roughness &&
              withBark.barkFissureDepth == cork.fissureDepth &&
              withBark.barkCorkThickness == cork.corkThickness,
          "bark bridge maps parameters");
    check(withBark.rootRadius == base.rootRadius &&
              withBark.crownRadiusXZ == base.crownRadiusXZ &&
              withBark.branching == base.branching &&
              withBark.rootsEnabled == base.rootsEnabled &&
              withBark.foliage == base.foliage &&
              withBark.flowersEnabled == base.flowersEnabled &&
              withBark.fruitsEnabled == base.fruitsEnabled,
          "bark material bridge leaves topology/roots/foliage/reproductive unchanged");
    check(withBark.trunkTwist == base.trunkTwist &&
              withBark.trunkKnotTendency == base.trunkKnotTendency,
          "bark appearance bridge preserves trunk twist and knot inputs");
    check(withBark.sameGeometry(base) && !withBark.sameMaterial(base),
          "bark appearance bridge is geometry-neutral material change");

    tree::TreeParameters morph = base;
    morph.trunkTwist = 0.02f;
    morph.trunkKnotTendency = 0.02f;
    BotanicalBarkMaterial::applyMorphologyToTreeParameters(cork, morph);
    check(morph.trunkTwist == std::clamp(std::max(0.02f, cork.twist * 0.5f), 0.0f, 1.5f) &&
              morph.trunkKnotTendency ==
                  std::clamp(std::max(0.02f, cork.knotTendency), 0.0f, 1.0f),
          "explicit bark morphology applies max twist/knot geometry");
    const float authoredTwist = morph.trunkTwist;
    const float authoredKnot = morph.trunkKnotTendency;
    BotanicalBarkMaterial::applyMorphologyToTreeParameters(cork, morph);
    check(morph.trunkTwist == authoredTwist &&
              morph.trunkKnotTendency == authoredKnot,
          "explicit bark morphology does not lower authored geometry");
}

void testPerformance() {
    const BotanicalBarkProfile& cork =
        BotanicalBarkCatalog::profileFor("quercus-suber");
    BotanicalBarkQuery q;
    const auto start = std::chrono::steady_clock::now();
    float checksum = 0.0f;
    constexpr int kSamples = 4000;
    for (int i = 0; i < kSamples; ++i) {
        const glm::vec2 uv(static_cast<float>(i) * 0.013f,
                           static_cast<float>(i) * 0.007f);
        checksum += cork.sample(q, uv).height;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "bark benchmark output finite");
    std::printf("BENCH bark CPU sample: %d samples in %.3f ms\n", kSamples, ms);
}

} // namespace

int main() {
    testCatalogAndSerialization();
    testSpeciesDistinctnessAndResponse();
    testWood();
    testMaterialBridge();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
