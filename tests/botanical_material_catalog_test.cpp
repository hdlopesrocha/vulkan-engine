// CPU contract test for Step 1 of the botanical semantic material catalog:
// canonical semantic identity grammar, default six-slot bindings for all 30
// tree species, deterministic CPU resolution over separate procedural-base and
// loaded-image-layer domains, explicit verified fallbacks, known-but-
// unavailable profiles with no invented indices, brush MSB encoding and
// catalog-wide validation. No Vulkan device, window or GPU is required.
#include <array>
#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/world/botanical/BotanicalBarkCatalog.hpp"
#include "src/world/botanical/BotanicalLegacyImageLayer.hpp"
#include "src/world/botanical/BotanicalMaterialBinding.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/botanical/BotanicalMaterialMode.hpp"
#include "src/world/botanical/BotanicalMaterialResolution.hpp"
#include "src/world/botanical/BotanicalProceduralBase.hpp"

static_assert(!std::is_convertible_v<BotanicalProceduralBase,
                                     BotanicalLegacyImageLayer>);
static_assert(!std::is_convertible_v<BotanicalLegacyImageLayer,
                                     BotanicalProceduralBase>);
static_assert(!std::is_constructible_v<BotanicalLegacyImageLayer,
                                       BotanicalProceduralBase>);
static_assert(!std::is_assignable_v<BotanicalProceduralBase&,
                                    BotanicalLegacyImageLayer>);
static_assert(!std::is_assignable_v<BotanicalLegacyImageLayer&,
                                    BotanicalProceduralBase>);
static_assert(!std::is_convertible_v<BotanicalProceduralBase,
                                     BotanicalMaterialDomain>);
static_assert(!std::is_convertible_v<BotanicalLegacyImageLayer,
                                     BotanicalMaterialDomain>);
static_assert(!std::is_convertible_v<BotanicalMaterialDomain, int>);
static_assert(!std::is_convertible_v<BotanicalMaterialResolution, int>);

template <typename T>
concept HasRawBaseField = requires(T value) { value.base; };
template <typename T>
concept HasRawBrushField = requires(T value) { value.brush; };
template <typename T>
concept HasAvailableField = requires(T value) { value.available; };
static_assert(!HasRawBaseField<BotanicalMaterialResolution>);
static_assert(!HasRawBrushField<BotanicalMaterialResolution>);
static_assert(!HasAvailableField<BotanicalMaterialResolution>);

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

struct ExpectedSpecies {
    tree::TreeSpeciesId id;
    const char* slug;
};

constexpr std::array<ExpectedSpecies, tree::kTreeSpeciesCount>
    kExpectedSpecies = {{
        {tree::TreeSpeciesId::CorkOak, "quercus-suber"},
        {tree::TreeSpeciesId::HolmOak, "quercus-ilex"},
        {tree::TreeSpeciesId::PedunculateOak, "quercus-robur"},
        {tree::TreeSpeciesId::MaritimePine, "pinus-pinaster"},
        {tree::TreeSpeciesId::StonePine, "pinus-pinea"},
        {tree::TreeSpeciesId::Cypress, "cupressus-sempervirens"},
        {tree::TreeSpeciesId::Willow, "salix-alba"},
        {tree::TreeSpeciesId::Birch, "betula-pendula"},
        {tree::TreeSpeciesId::Poplar, "populus-nigra"},
        {tree::TreeSpeciesId::Olive, "olea-europaea"},
        {tree::TreeSpeciesId::GenericBroadleaf, "generic-broadleaf"},
        {tree::TreeSpeciesId::GenericConifer, "generic-conifer"},
        {tree::TreeSpeciesId::GenericShrub, "generic-shrub"},
        {tree::TreeSpeciesId::StrawberryTree, "arbutus-unedo"},
        {tree::TreeSpeciesId::PortugueseOak, "quercus-faginea"},
        {tree::TreeSpeciesId::Chestnut, "castanea-sativa"},
        {tree::TreeSpeciesId::Carob, "ceratonia-siliqua"},
        {tree::TreeSpeciesId::Almond, "prunus-dulcis"},
        {tree::TreeSpeciesId::Fig, "ficus-carica"},
        {tree::TreeSpeciesId::Eucalyptus, "eucalyptus-globulus"},
        {tree::TreeSpeciesId::Beech, "fagus-sylvatica"},
        {tree::TreeSpeciesId::Ash, "fraxinus-excelsior"},
        {tree::TreeSpeciesId::Sycamore, "acer-pseudoplatanus"},
        {tree::TreeSpeciesId::Linden, "tilia-europaea"},
        {tree::TreeSpeciesId::Banana, "musa-acuminata"},
        {tree::TreeSpeciesId::CanaryLaurel, "laurus-novocanariensis"},
        {tree::TreeSpeciesId::MadeiraMahogany, "persea-indica"},
        {tree::TreeSpeciesId::MadeiraTil, "ocotea-foetens"},
        {tree::TreeSpeciesId::MadeiraHeather, "erica-arborea"},
        {tree::TreeSpeciesId::MadeiraJuniper, "juniperus-cedrus"},
    }};

std::string key(std::string_view organ, std::string_view slug) {
    return std::string(organ) + "." + std::string(slug);
}

BotanicalMaterialResolution mustResolve(const std::string& id) {
    BotanicalMaterialResolution out;
    std::string error;
    const bool ok = BotanicalMaterialCatalog::resolve(id, out, &error);
    check(ok, "resolve succeeds: " + id + " (" + error + ")");
    if (ok) {
        check(BotanicalMaterialCatalog::validateResolution(out, &error),
              "resolution validates: " + id + " (" + error + ")");
        check(out.semanticId == id, "resolution keeps semantic id: " + id);
    }
    return out;
}

void expectProcedural(const std::string& id, int base,
                      const std::string& profile) {
    const BotanicalMaterialResolution r = mustResolve(id);
    check(r.available() && r.resolved(), "procedural resolution available: " + id);
    check(r.mode() == BotanicalMaterialMode::Procedural,
          "procedural mode: " + id);
    check(r.domain.hasValue() && r.domain.procedural() != nullptr &&
              r.domain.legacy() == nullptr,
          "procedural typed domain populated: " + id);
    const int gotBase =
        r.domain.procedural() ? r.domain.procedural()->index() : -1;
    check(gotBase == base, "procedural base " + std::to_string(base) +
                               " for " + id + ", got " +
                               std::to_string(gotBase));
    int brush = 0;
    std::string error;
    check(BotanicalMaterialCatalog::toOctreeBrush(r, brush, &error),
          "toOctreeBrush converts procedural resolution: " + id + " (" +
              error + ")");
    check(brush == makeProceduralBrush(base),
          "procedural brush sets MSB: " + id);
    check(isProceduralBrush(brush) && brushBaseIndex(brush) == base,
          "procedural brush decodes to base: " + id +
              " got brush " + std::to_string(brush) + " base " +
              std::to_string(brushBaseIndex(brush)));
    check(r.profileSpeciesId == profile,
          "procedural profile " + profile + " for " + id);
    check(r.fallbackReason.empty() && r.unavailableReason.empty(),
          "procedural resolution has no fallback/unavailable reason: " + id);
}

void expectLegacy(const std::string& id, int base,
                  const std::string& reason) {
    const BotanicalMaterialResolution r = mustResolve(id);
    check(r.available() && r.resolved(), "legacy resolution available: " + id);
    check(r.mode() == BotanicalMaterialMode::LegacyImage,
          "legacy mode: " + id);
    check(r.domain.hasValue() && r.domain.legacy() != nullptr &&
              r.domain.procedural() == nullptr,
          "legacy typed domain populated: " + id);
    const int gotBase =
        r.domain.legacy() ? r.domain.legacy()->index() : -1;
    check(gotBase == base, "legacy base " + std::to_string(base) + " for " +
                               id + ", got " + std::to_string(gotBase));
    int brush = 0;
    std::string error;
    check(BotanicalMaterialCatalog::toOctreeBrush(r, brush, &error),
          "toOctreeBrush converts legacy resolution: " + id + " (" +
              error + ")");
    check(brush == base, "legacy brush is raw base: " + id);
    check(!isProceduralBrush(brush) &&
              brushBaseIndex(brush) == base &&
              (static_cast<uint32_t>(brush) & kProceduralBrushBit) == 0u,
          "legacy brush has MSB clear: " + id);
    check(r.profileSpeciesId.empty(),
          "legacy resolution has no procedural profile id: " + id);
    check(r.fallbackReason == reason,
          "legacy fallback reason '" + reason + "' for " + id + ", got '" +
              r.fallbackReason + "'");
    check(r.unavailableReason.empty(),
          "legacy resolution has no unavailable reason: " + id);
}

void expectUnavailableBark(const std::string& id) {
    BotanicalMaterialResolution out;
    std::string error;
    const bool ok = BotanicalMaterialCatalog::resolve(id, out, &error);
    check(ok, "known-but-unavailable key is recognized: " + id + " (" +
                  error + ")");
    check(!out.available() && !out.resolved(),
          "known-but-unavailable resolution is not resolved: " + id);
    check(out.mode() == BotanicalMaterialMode::Count,
          "unavailable resolution selects no mode: " + id);
    check(!out.domain.hasValue() && out.domain.procedural() == nullptr &&
              out.domain.legacy() == nullptr,
          "unavailable resolution has an empty typed domain: " + id);
    check(out.profileSpeciesId.empty() && out.fallbackReason.empty(),
          "unavailable resolution claims no profile/fallback: " + id);
    check(out.unavailableReason ==
              "missing-botanical-profile; no-verified-legacy-bark-fallback",
          "unavailable reason explicit: " + id + " got '" +
              out.unavailableReason + "'");
    check(BotanicalMaterialCatalog::validateResolution(out, &error),
          "unavailable resolution validates: " + id + " (" + error + ")");
    int brush = 12345;
    error.clear();
    check(!BotanicalMaterialCatalog::toOctreeBrush(out, brush, &error) &&
              !error.empty() && brush == 12345,
          "unavailable resolution has no octree brush conversion: " + id);
    BotanicalLegacyImageLayer layer30;
    if (BotanicalLegacyImageLayer::fromIndex(30, layer30)) {
        BotanicalMaterialResolution tampered = out;
        tampered.domain = BotanicalMaterialDomain(layer30);
        error.clear();
        check(!BotanicalMaterialCatalog::validateResolution(tampered, &error),
              "unavailable resolution with invented domain rejected: " + id);
        brush = 12345;
        check(!BotanicalMaterialCatalog::toOctreeBrush(tampered, brush, &error) &&
                  brush == 12345,
              "tampered unavailable resolution emits no brush: " + id);
    }
}

void testSemanticGrammarAndSpeciesTable() {
    std::vector<std::string> slugs;
    for (const ExpectedSpecies& expected : kExpectedSpecies) {
        const char* slug =
            BotanicalMaterialCatalog::speciesSlug(expected.id);
        check(slug != nullptr && std::string_view(slug) == expected.slug,
              "stable Latin slug for species id " +
                  std::to_string(static_cast<int>(expected.id)) + ": got " +
                  (slug ? slug : "<null>"));
        check(!std::string_view(expected.slug).empty(),
              "slug non-empty: " + std::string(expected.slug));
        slugs.emplace_back(slug ? slug : "");
        tree::TreeSpeciesId parsed = tree::TreeSpeciesId::GenericBroadleaf;
        check(BotanicalMaterialCatalog::speciesForSlug(expected.slug, parsed) &&
                  parsed == expected.id,
              "slug maps back to explicit species id: " +
                  std::string(expected.slug));
    }
    for (std::size_t i = 0; i < slugs.size(); ++i) {
        for (std::size_t j = i + 1; j < slugs.size(); ++j) {
            check(slugs[i] != slugs[j],
                  "species slugs unique: " + slugs[i] + " vs " + slugs[j]);
        }
    }
    check(BotanicalMaterialCatalog::speciesSlug(tree::TreeSpeciesId::Count) ==
              nullptr,
          "invalid species id has no slug");
    tree::TreeSpeciesId parsed = tree::TreeSpeciesId::CorkOak;
    check(!BotanicalMaterialCatalog::speciesForSlug("Quercus suber", parsed) &&
              parsed == tree::TreeSpeciesId::CorkOak,
          "species slug lookup rejects scientific name/uppercase");

}

void testSpeciesParsingAndCanonicalIds() {
    for (const ExpectedSpecies& expected : kExpectedSpecies) {
        for (const char* organ : {"bark", "root-bark", "wood"}) {
            const std::string id = key(organ, expected.slug);
            std::string built;
            check(BotanicalMaterialCatalog::canonicalOrganKey(
                      organ, expected.id, built) &&
                      built == id,
                  "canonical organ key builds: " + id);
            check(BotanicalMaterialCatalog::isCanonicalId(id),
                  "canonical id accepted: " + id);
            BotanicalMaterialResolution resolution = mustResolve(id);
            check(resolution.semanticId == id,
                  "resolved semantic id echoes key: " + id);
        }
    }
    std::string built;
    check(!BotanicalMaterialCatalog::canonicalOrganKey(
              "trunk", tree::TreeSpeciesId::CorkOak, built) &&
              built.empty(),
          "unknown organ cannot build key");
    check(!BotanicalMaterialCatalog::canonicalOrganKey(
              "bark", tree::TreeSpeciesId::Count, built),
          "invalid species cannot build key");
    check(!BotanicalMaterialCatalog::isCanonicalId("bark.quercus-suber.var"),
          "reserved variant suffix rejected");

    const std::vector<std::string> invalidIds = {
        "", "bark", "bark.", ".quercus-suber", "trunk.quercus-suber",
        "leaves.quercus-suber", "BARK.quercus-suber",
        "bark.Quercus-suber", "bark.quercus_suber", "bark.quercus-unknown",
        "bark..quercus-suber", "bark.quercus--suber", "bark.-quercus",
        "bark.quercus-", "bark.quercus-suber ", " bark.quercus-suber",
        "bark.quercus-suber\t", "bark.123", "bark.generic species",
        " wood.olea-europaea", "wood.olea-europaea."};
    for (const std::string& invalid : invalidIds) {
        std::string error;
        check(!BotanicalMaterialCatalog::isCanonicalId(invalid, &error),
              "invalid id rejected: '" + invalid + "'");
        check(!error.empty(),
              "invalid id gives error: '" + invalid + "'");
        BotanicalMaterialResolution resolution;
        error.clear();
        check(!BotanicalMaterialCatalog::resolve(invalid, resolution, &error),
              "resolve rejects invalid/unknown id: '" + invalid + "'");
        check(!error.empty() && !resolution.available() &&
                  !resolution.resolved(),
              "invalid id returns error and no resolution: '" + invalid + "'");
    }
    BotanicalMaterialResolution resolution;
    std::string error;
    check(!BotanicalMaterialCatalog::resolve("bark.unknown-species",
                                             resolution, &error) &&
              error.find("unknown botanical species slug") != std::string::npos,
          "unknown species distinguished as invalid input");
}

void testDefaultBindings() {
    std::vector<std::string> trunks;
    for (const ExpectedSpecies& expected : kExpectedSpecies) {
        const BotanicalMaterialBinding binding =
            BotanicalMaterialCatalog::defaultBinding(expected.id);
        const std::string bark = key("bark", expected.slug);
        const std::string root = key("root-bark", expected.slug);
        const std::string wood = key("wood", expected.slug);
        check(!binding.empty(), "default binding non-empty: " +
                                    std::string(expected.slug));
        check(binding.trunkBark == bark,
              "trunkBark default bark.<slug>: " + std::string(expected.slug));
        check(binding.branchBark == bark,
              "branchBark default bark.<slug>: " + std::string(expected.slug));
        check(binding.rootBark == root,
              "rootBark default root-bark.<slug>: " +
                  std::string(expected.slug));
        check(binding.exposedRoot == wood,
              "exposedRoot default wood.<slug>: " + std::string(expected.slug));
        check(binding.deadwood == wood,
              "deadwood default wood.<slug>: " + std::string(expected.slug));
        check(binding.detailWood == wood,
              "detailWood default wood.<slug>: " + std::string(expected.slug));
        std::string error;
        check(binding.validate(&error),
              "default binding validates: " + std::string(expected.slug) +
                  " (" + error + ")");
        check(BotanicalMaterialCatalog::validateBinding(binding, &error),
              "catalog validates default binding: " +
                  std::string(expected.slug) + " (" + error + ")");
        BotanicalMaterialBinding second;
        check(BotanicalMaterialCatalog::defaultBinding(expected.id, second,
                                                       &error) &&
                  second == binding,
              "default binding deterministic: " + std::string(expected.slug));
        trunks.push_back(binding.trunkBark);
    }
    for (std::size_t i = 0; i < trunks.size(); ++i) {
        for (std::size_t j = i + 1; j < trunks.size(); ++j) {
            check(trunks[i] != trunks[j],
                  "default trunk bindings distinct per species");
        }
    }
    BotanicalMaterialBinding invalid;
    std::string error;
    check(!BotanicalMaterialCatalog::defaultBinding(
              tree::TreeSpeciesId::Count, invalid, &error) &&
              invalid.empty() && !error.empty(),
          "default binding rejects invalid species id");
    check(BotanicalMaterialCatalog::defaultBinding(
              static_cast<tree::TreeSpeciesId>(99)).empty(),
          "invalid species id returns empty binding");
}

void testAllThirtySpeciesDefaultBindingsAndResolutionCounts() {
    int proceduralBark = 0;
    int legacyBark = 0;
    int unavailableBark = 0;
    int proceduralWood = 0;
    int legacyWood = 0;
    for (const ExpectedSpecies& expected : kExpectedSpecies) {
        const BotanicalMaterialBinding binding =
            BotanicalMaterialCatalog::defaultBinding(expected.id);
        struct Slot {
            const char* name;
            const std::string& id;
        };
        const std::array<Slot, 6> slots = {{
            {"trunkBark", binding.trunkBark},
            {"branchBark", binding.branchBark},
            {"rootBark", binding.rootBark},
            {"exposedRoot", binding.exposedRoot},
            {"deadwood", binding.deadwood},
            {"detailWood", binding.detailWood},
        }};
        for (const Slot& slot : slots) {
            const BotanicalMaterialResolution r = mustResolve(slot.id);
            if (!r.available()) {
                check(!r.unavailableReason.empty(),
                      "every known slot is populated or explicitly unavailable: " +
                          slot.id);
            } else {
                check(r.mode() == BotanicalMaterialMode::Procedural ||
                          r.mode() == BotanicalMaterialMode::LegacyImage,
                      "populated slot has explicit mode: " + slot.id);
                check(!r.fallbackReason.empty() ||
                          r.mode() == BotanicalMaterialMode::Procedural,
                      "legacy slot records fallback reason: " + slot.id);
            }
        }
        for (const char* organ : {"bark", "root-bark"}) {
            const BotanicalMaterialResolution r =
                mustResolve(key(organ, expected.slug));
            if (!r.available()) {
                ++unavailableBark;
                check(!r.unavailableReason.empty(),
                      "unavailable bark slot has reason: " +
                          key(organ, expected.slug));
            } else if (r.mode() == BotanicalMaterialMode::Procedural) {
                ++proceduralBark;
            } else {
                ++legacyBark;
                check(r.mode() == BotanicalMaterialMode::LegacyImage,
                      "bark fallback is legacy image: " +
                          key(organ, expected.slug));
            }
        }
        const BotanicalMaterialResolution wood =
            mustResolve(key("wood", expected.slug));
        check(wood.available(),
              "wood slot always has verified resolution: " +
                  key("wood", expected.slug));
        if (wood.mode() == BotanicalMaterialMode::Procedural) {
            ++proceduralWood;
        } else {
            ++legacyWood;
            check(wood.mode() == BotanicalMaterialMode::LegacyImage,
                  "wood fallback is legacy image: " +
                      key("wood", expected.slug));
        }
        check(BotanicalMaterialCatalog::validateBinding(binding),
              "all 30 default bindings validate: " +
                  std::string(expected.slug));
    }
    check(proceduralBark == 14,
          "seven botanical profiles resolve bark/root-bark procedurally (14)");
    check(legacyBark == 2,
          "only verified Eucalyptus bark/root-bark resolve via legacy image (2)");
    check(unavailableBark == 44,
          "remaining 22 species bark/root-bark are explicitly unavailable (44)");
    check(proceduralWood == 7,
          "seven botanical wood profiles resolve procedurally (7)");
    check(legacyWood == 23,
          "remaining 23 species wood resolves through verified generic wood (23)");
    check(proceduralBark + legacyBark + unavailableBark == 60,
          "all 60 bark/root-bark keys accounted for");
    check(proceduralWood + legacyWood == 30,
          "all 30 wood keys accounted for");
}

void testEightSpeciesMappings() {
    // Quercus suber: existing profile base 30, wood profile 32.
    expectProcedural("bark.quercus-suber", 30, "quercus-suber");
    expectProcedural("root-bark.quercus-suber", 30, "quercus-suber");
    expectProcedural("wood.quercus-suber", 32, "quercus-suber");

    // Quercus ilex: botanical base 29 overrides registry raw base 30.
    expectProcedural("bark.quercus-ilex", 29, "quercus-ilex");
    expectProcedural("root-bark.quercus-ilex", 29, "quercus-ilex");
    expectProcedural("wood.quercus-ilex", 32, "quercus-ilex");

    // Olea europaea: botanical base 27 overrides registry raw base 30.
    expectProcedural("bark.olea-europaea", 27, "olea-europaea");
    expectProcedural("root-bark.olea-europaea", 27, "olea-europaea");
    expectProcedural("wood.olea-europaea", 32, "olea-europaea");

    // Pinus pinaster: botanical base 31.
    expectProcedural("bark.pinus-pinaster", 31, "pinus-pinaster");
    expectProcedural("root-bark.pinus-pinaster", 31, "pinus-pinaster");
    expectProcedural("wood.pinus-pinaster", 32, "pinus-pinaster");

    // Pinus pinea: botanical base 33 overrides registry raw base 31.
    expectProcedural("bark.pinus-pinea", 33, "pinus-pinea");
    expectProcedural("root-bark.pinus-pinea", 33, "pinus-pinea");
    expectProcedural("wood.pinus-pinea", 32, "pinus-pinea");

    // Eucalyptus globulus: no botanical profile; verified legacy image 28 is
    // Bark_005 (red peeling eucalyptus bark), NOT procedural base 28 (which is
    // the Arbutus procedural profile and must not receive the MSB).
    expectLegacy("bark.eucalyptus-globulus", 28,
                 "missing-botanical-profile");
    expectLegacy("root-bark.eucalyptus-globulus", 28,
                 "missing-botanical-profile");
    expectLegacy("wood.eucalyptus-globulus", 32, "missing-wood-profile");
    check(BotanicalLegacyImageLayer::packName(28) == "Bark_005",
          "Eucalyptus legacy layer 28 is the eucalyptus Bark_005 pack");
    const auto eucalyptusBarkFallback =
        BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
            tree::TreeSpeciesId::Eucalyptus, "bark");
    const auto eucalyptusRootFallback =
        BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
            tree::TreeSpeciesId::Eucalyptus, "root-bark");
    const auto eucalyptusWoodFallback =
        BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
            tree::TreeSpeciesId::Eucalyptus, "wood");
    check(eucalyptusBarkFallback && eucalyptusBarkFallback->index() == 28 &&
              BotanicalLegacyImageLayer::packName(
                  eucalyptusBarkFallback->index()) == "Bark_005",
          "Eucalyptus verified typed bark fallback layer 28");
    check(eucalyptusRootFallback && eucalyptusRootFallback->index() == 28,
          "Eucalyptus verified typed root-bark fallback layer 28");
    check(eucalyptusWoodFallback && eucalyptusWoodFallback->index() == 32,
          "Eucalyptus verified typed wood fallback layer 32");

    // Fagus sylvatica and Salix alba: raw registry base 30 is the species-
    // specific grey cork-oak pack, so no suitable verified legacy bark
    // fallback exists; bark and root-bark are known-but-unavailable.
    expectUnavailableBark("bark.fagus-sylvatica");
    expectUnavailableBark("root-bark.fagus-sylvatica");
    expectLegacy("wood.fagus-sylvatica", 32, "missing-wood-profile");
    expectUnavailableBark("bark.salix-alba");
    expectUnavailableBark("root-bark.salix-alba");
    expectLegacy("wood.salix-alba", 32, "missing-wood-profile");
    for (const char* slug : {"fagus-sylvatica", "salix-alba"}) {
        const tree::TreeSpeciesId species =
            slug == std::string("fagus-sylvatica") ? tree::TreeSpeciesId::Beech
                                                   : tree::TreeSpeciesId::Willow;
        check(!BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
                  species, "bark"),
              "no fake generic bark fallback for " + std::string(slug));
        check(!BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
                  species, "root-bark"),
              "no fake generic root-bark fallback for " +
                  std::string(slug));
        const auto woodFallback =
            BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(species,
                                                                  "wood");
        check(woodFallback && woodFallback->index() == 32,
              "typed generic weathered wood fallback for " +
                  std::string(slug));
    }
    // Existing profile-backed species are not treated as legacy fallbacks.
    check(!BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
              tree::TreeSpeciesId::CorkOak, "bark"),
          "profile-backed cork bark is not a legacy fallback");
    check(!BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
              tree::TreeSpeciesId::CorkOak, "wood"),
          "profile-backed cork wood is not a legacy fallback");
    check(!BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
              tree::TreeSpeciesId::Count, "wood"),
          "invalid species has no verified legacy fallback");
    check(!BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
              tree::TreeSpeciesId::Beech, "leaf"),
          "invalid organ has no verified legacy fallback");
}

void testSevenExistingProfilesPreserved() {
    const auto profiles = BotanicalBarkCatalog::profiles();
    check(profiles.size() == 7, "existing seven botanical bark profiles preserved");
    std::string error;
    check(BotanicalBarkCatalog::validateAll(&error),
          "existing botanical bark/wood catalog validates: " + error);
    struct ProfileExpectation {
        const char* slug;
        int base;
    };
    const std::array<ProfileExpectation, 7> expected = {{
        {"quercus-suber", 30}, {"quercus-ilex", 29},
        {"olea-europaea", 27}, {"pinus-pinaster", 31},
        {"pinus-pinea", 33}, {"arbutus-unedo", 28},
        {"erica-arborea", 26},
    }};
    for (const ProfileExpectation& p : expected) {
        const BotanicalBarkProfile* profile =
            BotanicalBarkCatalog::find(p.slug);
        check(profile && profile->materialBase == p.base,
              "existing profile base preserved: " + std::string(p.slug));
        check(BotanicalBarkCatalog::wood(p.slug) != nullptr,
              "existing wood profile preserved: " + std::string(p.slug));
    }
}

void testIndependentIndexDomains() {
    check(kProceduralTextureBaseCount == 113,
          "procedural catalogue still has 113 bases");
    for (int base : {11, 26, 27, 28, 29, 30, 31, 32, 33, 34}) {
        BotanicalProceduralBase p;
        std::string error;
        check(BotanicalProceduralBase::fromIndex(base, p, &error),
              "procedural base validates: " + std::to_string(base));
        check(p.valid() && p.index() == base,
              "procedural base keeps index");
    }
    BotanicalProceduralBase p;
    std::string error;
    check(!BotanicalProceduralBase::fromIndex(-1, p, &error) && p.valid() == false,
          "negative procedural base rejected");
    error.clear();
    check(!BotanicalProceduralBase::fromIndex(
              static_cast<int>(kProceduralTextureBaseCount), p, &error) &&
              !error.empty(),
          "procedural base at count rejected");
    check(!BotanicalProceduralBase::fromIndex(1000, p, &error),
          "large procedural base rejected");

    check(BotanicalLegacyImageLayer::catalogueSize() == 113,
          "loaded-image catalogue size read from scene.vktextures");
    BotanicalLegacyImageLayer layer;
    for (int index : {11, 26, 27, 28, 29, 30, 31, 32, 33, 34, 112}) {
        error.clear();
        check(BotanicalLegacyImageLayer::fromIndex(index, layer, &error),
              "legacy image layer validates: " + std::to_string(index));
        check(layer.valid() && layer.index() == index,
              "legacy layer keeps index");
    }
    check(BotanicalLegacyImageLayer::packName(28) == "Bark_005",
          "legacy layer 28 pack read from scene.vktextures");
    check(BotanicalLegacyImageLayer::packName(29) == "Bark_006",
          "legacy layer 29 pack Bark_006");
    check(BotanicalLegacyImageLayer::packName(30) == "Bark_006_Grey",
          "legacy layer 30 pack Bark_006_Grey");
    check(BotanicalLegacyImageLayer::packName(31) == "Bark_Pine_003",
          "legacy layer 31 pack Bark_Pine_003");
    check(BotanicalLegacyImageLayer::packName(32) == "Wood_015",
          "legacy layer 32 pack Wood_015");
    check(BotanicalLegacyImageLayer::packName(26) == "Bark_003",
          "legacy layer 26 pack Bark_003");
    error.clear();
    check(!BotanicalLegacyImageLayer::fromIndex(-1, layer, &error) &&
              !error.empty(),
          "negative legacy layer rejected");
    error.clear();
    check(!BotanicalLegacyImageLayer::fromIndex(113, layer, &error) &&
              !error.empty(),
          "legacy layer at loaded-catalogue size rejected");
    check(!BotanicalLegacyImageLayer::fromIndex(999, layer, &error),
          "large legacy layer rejected");
    check(BotanicalLegacyImageLayer::packName(-1).empty() &&
              BotanicalLegacyImageLayer::packName(113).empty(),
          "invalid legacy layer has no pack name");

    BotanicalProceduralBase p28;
    BotanicalLegacyImageLayer l28;
    check(BotanicalProceduralBase::fromIndex(28, p28) &&
              BotanicalLegacyImageLayer::fromIndex(28, l28),
          "both domains independently accept integer 28");
    check(p28.index() == l28.index(),
          "equal integer values can occur in both domains");
    check(BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
              p28, "bark") &&
              BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
                  p28, "root-bark"),
          "procedural base 28 is Bark family for bark/root-bark");
    check(!BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
              p28, "wood"),
          "procedural Bark base 28 rejected for wood organ");
    check(BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
              l28, "bark"),
          "legacy layer 28 is Bark family");
    check(!BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
              l28, "wood"),
          "legacy Bark layer 28 rejected for wood organ");

    BotanicalProceduralBase p30;
    BotanicalProceduralBase p32;
    BotanicalLegacyImageLayer l30;
    BotanicalLegacyImageLayer l32;
    check(BotanicalProceduralBase::fromIndex(30, p30) &&
              BotanicalProceduralBase::fromIndex(32, p32) &&
              BotanicalLegacyImageLayer::fromIndex(30, l30) &&
              BotanicalLegacyImageLayer::fromIndex(32, l32),
          "domain witnesses validate");
    check(!BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
              p32, "bark"),
          "procedural Wood base 32 rejected for bark organ");
    check(BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
              p32, "wood"),
          "procedural Wood base 32 accepted for wood organ");
    check(!BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
              p30, "wood"),
          "procedural Bark base 30 rejected for wood organ");
    check(BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
              l32, "wood"),
          "legacy Wood layer 32 accepted for wood organ");
    check(!BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
              l32, "bark"),
          "legacy Wood layer 32 rejected for bark organ");
    check(!BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
              l30, "wood"),
          "legacy Bark layer 30 rejected for wood organ");
    BotanicalLegacyImageLayer wallLayer;
    check(BotanicalLegacyImageLayer::fromIndex(0, wallLayer) &&
              !BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
                  wallLayer, "bark") &&
              !BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
                  wallLayer, "wood"),
          "legacy non-bark/wood pack rejected for both organs");
    check(!BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
              BotanicalProceduralBase{}, "bark"),
          "unvalidated procedural base rejected");
    check(!BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
              BotanicalLegacyImageLayer{}, "bark"),
          "unvalidated legacy layer rejected");
    std::string invalidError;
    check(!BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
              p28, "leaf", &invalidError) && !invalidError.empty(),
          "invalid organ rejected for procedural base");
    invalidError.clear();
    check(!BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
              l28, "leaf", &invalidError) && !invalidError.empty(),
          "invalid organ rejected for legacy layer");

    // Equal numeric value does not mean equal material: procedural 28 is the
    // Arbutus profile, legacy 28 is the eucalyptus Bark_005 image pack.
    const BotanicalMaterialResolution arbutus =
        mustResolve("bark.arbutus-unedo");
    const BotanicalMaterialResolution eucalyptus =
        mustResolve("bark.eucalyptus-globulus");
    check(arbutus.domain.procedural() &&
              eucalyptus.domain.legacy(),
          "equal integer 28 lives in distinct typed domains");
    check(arbutus.domain.procedural() &&
              arbutus.domain.procedural()->index() == 28 &&
              eucalyptus.domain.legacy() &&
              eucalyptus.domain.legacy()->index() == 28,
          "procedural Arbutus 28 and legacy Eucalyptus 28 share integer only");
    check(arbutus.mode() == BotanicalMaterialMode::Procedural &&
              eucalyptus.mode() == BotanicalMaterialMode::LegacyImage,
          "same-only-integer materials keep distinct modes");
    check(arbutus.mode() != eucalyptus.mode() &&
              arbutus.semanticId != eucalyptus.semanticId,
          "same integer values in different domains are not interchangeable");
    check(arbutus.profileSpeciesId == "arbutus-unedo" &&
              eucalyptus.profileSpeciesId.empty(),
          "procedural profile and legacy image identity stay distinct");
    int arbutusBrush = 0;
    int eucalyptusBrush = 0;
    std::string brushError;
    check(BotanicalMaterialCatalog::toOctreeBrush(arbutus, arbutusBrush,
                                                  &brushError) &&
              BotanicalMaterialCatalog::toOctreeBrush(
                  eucalyptus, eucalyptusBrush, &brushError),
          "typed resolutions convert at the single boundary: " + brushError);
    check(isProceduralBrush(arbutusBrush) &&
              !isProceduralBrush(eucalyptusBrush),
          "equal base 28 yields different brush MSB by domain");
    check(arbutusBrush != eucalyptusBrush,
          "procedural 28 and legacy 28 brush encodings differ");

    // Procedural wood 32 for oak vs legacy wood 32 for beech.
    const BotanicalMaterialResolution oakWood =
        mustResolve("wood.quercus-suber");
    const BotanicalMaterialResolution beechWood =
        mustResolve("wood.fagus-sylvatica");
    check(oakWood.domain.procedural() &&
              oakWood.domain.procedural()->index() == 32 &&
              beechWood.domain.legacy() &&
              beechWood.domain.legacy()->index() == 32,
          "procedural and legacy wood share base 32 only across domains");
    check(oakWood.mode() == BotanicalMaterialMode::Procedural &&
              beechWood.mode() == BotanicalMaterialMode::LegacyImage &&
              oakWood.mode() != beechWood.mode(),
          "procedural wood vs legacy wood keep separate modes");
    int oakBrush = 0;
    int beechBrush = 0;
    check(BotanicalMaterialCatalog::toOctreeBrush(oakWood, oakBrush,
                                                  &brushError) &&
              BotanicalMaterialCatalog::toOctreeBrush(beechWood, beechBrush,
                                                      &brushError),
          "wood typed resolutions convert at boundary: " + brushError);
    check(oakBrush == makeProceduralBrush(32) &&
              beechBrush == 32 &&
              arbutusBrush != eucalyptusBrush,
          "procedural and legacy wood brush encodings differ");
}

void testBrushEncodingAllResolved() {
    int resolved = 0;
    int procedural = 0;
    int legacy = 0;
    for (const ExpectedSpecies& species : kExpectedSpecies) {
        for (const char* organ : {"bark", "root-bark", "wood"}) {
            const BotanicalMaterialResolution r =
                mustResolve(key(organ, species.slug));
            if (!r.available()) continue;
            ++resolved;
            int brush = 0;
            std::string conversionError;
            check(BotanicalMaterialCatalog::toOctreeBrush(r, brush,
                                                          &conversionError),
                  "single boundary converts resolved key: " + r.semanticId +
                      " (" + conversionError + ")");
            if (r.mode() == BotanicalMaterialMode::Procedural) {
                ++procedural;
                const BotanicalProceduralBase* base =
                    r.domain.procedural();
                check(base != nullptr && r.domain.legacy() == nullptr,
                      "procedural resolution holds only procedural domain: " +
                          r.semanticId);
                BotanicalProceduralBase reloadedBase;
                check(base && BotanicalProceduralBase::fromIndex(
                                  base->index(), reloadedBase),
                      "procedural domain validated against procedural catalogue: " +
                          r.semanticId);
                check(base && proceduralTextureInfo(
                                   static_cast<uint32_t>(base->index())) !=
                                   nullptr,
                      "procedural base in procedural catalogue: " +
                          r.semanticId);
                check(base && brush == makeProceduralBrush(base->index()) &&
                          isProceduralBrush(brush) &&
                          brushBaseIndex(brush) == base->index(),
                      "procedural MSB encoding exact: " + r.semanticId);
                check((static_cast<uint32_t>(brush) & kProceduralBrushBit) !=
                          0u,
                      "procedural bit set: " + r.semanticId);
            } else if (r.mode() == BotanicalMaterialMode::LegacyImage) {
                ++legacy;
                const BotanicalLegacyImageLayer* layer =
                    r.domain.legacy();
                check(layer != nullptr && r.domain.procedural() == nullptr,
                      "legacy resolution holds only legacy domain: " +
                          r.semanticId);
                BotanicalLegacyImageLayer reloaded;
                check(layer &&
                          BotanicalLegacyImageLayer::fromIndex(
                              layer->index(), reloaded) &&
                          layer->index() <
                              BotanicalLegacyImageLayer::catalogueSize(),
                      "legacy layer validated against loaded-image catalogue: " +
                          r.semanticId);
                check(layer && brush == layer->index() &&
                          !isProceduralBrush(brush) &&
                          (static_cast<uint32_t>(brush) &
                           kProceduralBrushBit) == 0u,
                      "legacy image MSB clear: " + r.semanticId);
                check(layer &&
                          brush != makeProceduralBrush(layer->index()),
                      "legacy image never sets procedural bit: " +
                          r.semanticId);
            } else {
                check(false, "resolved key has invalid mode: " + r.semanticId);
            }
        }
    }
    check(resolved == 46, "46 semantic ids resolution-available");
    check(procedural == 21, "21 procedural resolutions (14 bark + 7 wood)");
    check(legacy == 25, "25 verified legacy resolutions (2 bark + 23 wood)");
    check(resolved + 44 == 90, "available + unavailable covers all 90 keys");
}

void testValidationAndDeterminism() {
    std::string error;
    check(BotanicalMaterialCatalog::validateAll(&error),
          "catalog validateAll: " + error);
    check(BotanicalMaterialCatalog::validateAll(&error),
          "catalog validateAll repeatable: " + error);

    // Mode helpers.
    BotanicalMaterialMode mode = BotanicalMaterialMode::Count;
    check(botanicalMaterialModeFromKey("procedural", mode) &&
              mode == BotanicalMaterialMode::Procedural,
          "mode key procedural round-trip");
    check(botanicalMaterialModeFromKey("legacy-image", mode) &&
              mode == BotanicalMaterialMode::LegacyImage,
          "mode key legacy-image round-trip");
    check(!botanicalMaterialModeFromKey("count", mode) &&
              !botanicalMaterialModeFromKey("unknown", mode) &&
              !botanicalMaterialModeFromKey(nullptr, mode),
          "invalid mode keys rejected");
    check(std::string_view(botanicalMaterialModeKey(
              BotanicalMaterialMode::Procedural)) == "procedural" &&
              std::string_view(botanicalMaterialModeKey(
                  BotanicalMaterialMode::LegacyImage)) == "legacy-image" &&
              std::string_view(botanicalMaterialModeKey(
                  BotanicalMaterialMode::Count)) == "unknown",
          "mode keys stable");

    // Binding validation.
    BotanicalMaterialBinding empty;
    check(empty.empty() && BotanicalMaterialCatalog::validateBinding(empty),
          "empty binding is valid legacy-compatible identity");
    BotanicalMaterialBinding partial =
        BotanicalMaterialCatalog::defaultBinding(
            tree::TreeSpeciesId::CorkOak);
    partial.deadwood.clear();
    error.clear();
    check(!BotanicalMaterialCatalog::validateBinding(partial, &error) &&
              !error.empty(),
          "partial binding rejected");
    BotanicalMaterialBinding wrongSlot =
        BotanicalMaterialCatalog::defaultBinding(
            tree::TreeSpeciesId::CorkOak);
    wrongSlot.trunkBark = "wood.quercus-suber";
    error.clear();
    check(!BotanicalMaterialCatalog::validateBinding(wrongSlot, &error) &&
              !error.empty(),
          "binding slot organ mismatch rejected");
    BotanicalMaterialBinding unknown =
        BotanicalMaterialCatalog::defaultBinding(
            tree::TreeSpeciesId::CorkOak);
    unknown.detailWood = "wood.unknown-species";
    error.clear();
    check(!BotanicalMaterialCatalog::validateBinding(unknown, &error) &&
              !error.empty(),
          "binding unknown semantic key rejected");
    BotanicalMaterialBinding malformed =
        BotanicalMaterialCatalog::defaultBinding(
            tree::TreeSpeciesId::CorkOak);
    malformed.branchBark = "bark.Quercus-suber";
    check(!BotanicalMaterialCatalog::validateBinding(malformed),
          "binding malformed key rejected");

    // Typed domain tampering / conversion-boundary rejection.
    BotanicalProceduralBase baseOne;
    BotanicalProceduralBase base28;
    BotanicalProceduralBase base32;
    BotanicalLegacyImageLayer layer30;
    BotanicalLegacyImageLayer layer32;
    check(BotanicalProceduralBase::fromIndex(1, baseOne) &&
              BotanicalProceduralBase::fromIndex(28, base28) &&
              BotanicalProceduralBase::fromIndex(32, base32) &&
              BotanicalLegacyImageLayer::fromIndex(30, layer30) &&
              BotanicalLegacyImageLayer::fromIndex(32, layer32),
          "tamper fixtures validate in their domains");

    BotanicalMaterialResolution proc =
        mustResolve("bark.quercus-suber");
    BotanicalMaterialResolution bad = proc;
    bad.domain = BotanicalMaterialDomain();
    error.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad, &error) &&
              !error.empty(),
          "procedural resolution emptied to unavailable rejected");
    int brush = 12345;
    error.clear();
    check(!BotanicalMaterialCatalog::toOctreeBrush(bad, brush, &error) &&
              !error.empty() && brush == 12345,
          "unavailable/tampered conversion emits no brush");

    BotanicalMaterialResolution leg =
        mustResolve("bark.eucalyptus-globulus");
    bad = leg;
    bad.domain = BotanicalMaterialDomain();
    error.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad, &error) &&
              !error.empty(),
          "legacy resolution emptied to unavailable rejected");
    bad = leg;
    bad.domain = BotanicalMaterialDomain(layer32);
    error.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad, &error) &&
              !error.empty(),
          "legacy resolution with wrong loaded layer rejected");
    bad = leg;
    bad.domain = BotanicalMaterialDomain(base28);
    error.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad, &error) &&
              !error.empty(),
          "legacy resolution mislabeled with procedural domain rejected");
    bad = leg;
    bad.fallbackReason.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "legacy resolution without fallback reason rejected");
    bad = leg;
    bad.profileSpeciesId = "eucalyptus-globulus";
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "legacy resolution claiming profile id rejected");
    bad = leg;
    bad.unavailableReason = "invented";
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "available resolution with unavailable reason rejected");

    bad = proc;
    bad.fallbackReason = "missing-botanical-profile";
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "procedural resolution with fallback reason rejected");
    bad = proc;
    bad.profileSpeciesId.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "procedural resolution without profile id rejected");
    bad = proc;
    bad.domain = BotanicalMaterialDomain(baseOne);
    error.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad, &error) &&
              !error.empty(),
          "procedural base not matching profile/family rejected");
    bad = proc;
    bad.domain = BotanicalMaterialDomain(base32);
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "procedural base with wrong catalogue family rejected");
    bad = proc;
    bad.domain = BotanicalMaterialDomain(layer30);
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "procedural base mislabeled as legacy image rejected");

    BotanicalMaterialResolution unavailable =
        mustResolve("bark.fagus-sylvatica");
    bad = unavailable;
    bad.domain = BotanicalMaterialDomain(layer30);
    error.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad, &error) &&
              !error.empty(),
          "unavailable resolution with invented legacy domain rejected");
    bad = unavailable;
    bad.unavailableReason.clear();
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "unavailable resolution without reason rejected");
    bad = unavailable;
    bad.profileSpeciesId = "fagus-sylvatica";
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "unavailable resolution claiming profile rejected");
    bad = proc;
    bad.semanticId = "bark.unknown-species";
    check(!BotanicalMaterialCatalog::validateResolution(bad),
          "resolution with unknown semantic id rejected");
    check(!BotanicalMaterialCatalog::toOctreeBrush(
              BotanicalMaterialResolution{
                  "bark.unknowable", BotanicalMaterialDomain(), "", "", "x"},
              brush, &error) &&
              brush == 12345,
          "unknown unavailable resolution conversion rejected");
    check(!BotanicalMaterialCatalog::toOctreeBrush(
              BotanicalMaterialResolution{
                  "bark.quercus-ilex",
                  BotanicalMaterialDomain(layer30), "", "missing", ""},
              brush, &error) &&
              brush == 12345,
          "tampered available resolution conversion rejected");

    // Determinism across repeated calls for all keys.
    for (const ExpectedSpecies& species : kExpectedSpecies) {
        for (const char* organ : {"bark", "root-bark", "wood"}) {
            const std::string id = key(organ, species.slug);
            BotanicalMaterialResolution first;
            BotanicalMaterialResolution second;
            BotanicalMaterialResolution third;
            check(BotanicalMaterialCatalog::resolve(id, first) &&
                      BotanicalMaterialCatalog::resolve(id, second) &&
                      BotanicalMaterialCatalog::resolve(id, third),
                  "repeat resolve succeeds: " + id);
            check(first == second && second == third,
                  "resolution deterministic across repeats: " + id);
            check(BotanicalMaterialCatalog::validateResolution(first),
                  "repeat resolution validates: " + id);
        }
    }
}

}  // namespace

int main() {
    testSemanticGrammarAndSpeciesTable();
    testSpeciesParsingAndCanonicalIds();
    testDefaultBindings();
    testAllThirtySpeciesDefaultBindingsAndResolutionCounts();
    testEightSpeciesMappings();
    testSevenExistingProfilesPreserved();
    testIndependentIndexDomains();
    testBrushEncodingAllResolved();
    testValidationAndDeterminism();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
