#include "src/world/botanical/BotanicalMaterialCatalog.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/world/botanical/BotanicalBarkCatalog.hpp"
#include "src/world/botanical/BotanicalBarkProfile.hpp"
#include "src/world/botanical/BotanicalWoodProfile.hpp"

namespace {

struct SpeciesEntry {
    tree::TreeSpeciesId id = tree::TreeSpeciesId::GenericBroadleaf;
    const char* slug = "";
};

constexpr std::array<SpeciesEntry, tree::kTreeSpeciesCount> kSpeciesTable = {{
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

constexpr const char* kOrganBark = "bark";
constexpr const char* kOrganRootBark = "root-bark";
constexpr const char* kOrganWood = "wood";
constexpr const char* kFallbackMissingBark = "missing-botanical-profile";
constexpr const char* kFallbackMissingWood = "missing-wood-profile";
constexpr const char* kUnavailableBark =
    "missing-botanical-profile; no-verified-legacy-bark-fallback";
constexpr const char* kUnavailableWood =
    "missing-wood-profile; no-verified-legacy-wood-fallback";

const SpeciesEntry* findSpeciesEntry(tree::TreeSpeciesId species) {
    for (const SpeciesEntry& entry : kSpeciesTable) {
        if (entry.id == species) return &entry;
    }
    return nullptr;
}

const SpeciesEntry* findSlugEntry(std::string_view slug) {
    for (const SpeciesEntry& entry : kSpeciesTable) {
        if (slug == entry.slug) return &entry;
    }
    return nullptr;
}

bool isOrganName(std::string_view organ) {
    return organ == kOrganBark || organ == kOrganRootBark ||
           organ == kOrganWood;
}

bool isBarkOrgan(std::string_view organ) {
    return organ == kOrganBark || organ == kOrganRootBark;
}

bool canonicalGrammar(std::string_view semanticId, std::string* error) {
    if (semanticId.empty()) {
        if (error) *error = "semantic id is empty";
        return false;
    }
    const std::size_t dot = semanticId.find('.');
    if (dot == std::string_view::npos || dot == 0 ||
        dot + 1 >= semanticId.size() ||
        semanticId.find('.', dot + 1) != std::string_view::npos) {
        if (error) {
            *error = "semantic id must be organ.species-slug: " +
                     std::string(semanticId);
        }
        return false;
    }
    for (char c : semanticId) {
        if (c == '.') continue;
        if (!((c >= 'a' && c <= 'z') || c == '-')) {
            if (error) {
                *error = "semantic id contains invalid character: " +
                         std::string(semanticId);
            }
            return false;
        }
    }
    const std::string_view organ = semanticId.substr(0, dot);
    if (!isOrganName(organ)) {
        if (error) {
            *error = "unknown botanical material organ: " + std::string(organ);
        }
        return false;
    }
    const std::string_view slug = semanticId.substr(dot + 1);
    if (slug.empty() || slug.front() == '-' || slug.back() == '-' ||
        slug.find("--") != std::string_view::npos) {
        if (error) {
            *error = "malformed species slug: " + std::string(slug);
        }
        return false;
    }
    return true;
}

bool parseSemanticId(std::string_view semanticId, std::string_view& organ,
                     const SpeciesEntry*& species, std::string* error) {
    if (!canonicalGrammar(semanticId, error)) return false;
    const std::size_t dot = semanticId.find('.');
    organ = semanticId.substr(0, dot);
    const std::string_view slug = semanticId.substr(dot + 1);
    species = findSlugEntry(slug);
    if (!species) {
        if (error) {
            *error = "unknown botanical species slug: " + std::string(slug);
        }
        return false;
    }
    return true;
}

bool validateProceduralBaseFamily(const BotanicalProceduralBase& base,
                                  std::string_view organ,
                                  std::string* error) {
    if (!isOrganName(organ)) {
        if (error) *error = "unknown botanical material organ: " + std::string(organ);
        return false;
    }
    if (!base.valid()) {
        if (error) *error = "procedural base is not validated";
        return false;
    }
    const ProceduralTextureInfo* info =
        proceduralTextureInfo(static_cast<uint32_t>(base.index()));
    if (!info) {
        if (error) *error = "procedural base missing from catalogue";
        return false;
    }
    const ProceduralTextureFamily expected =
        isBarkOrgan(organ) ? ProceduralTextureFamily::Bark
                           : ProceduralTextureFamily::Wood;
    if (info->family != expected) {
        if (error) {
            *error = "procedural base " + std::to_string(base.index()) +
                     " (" + info->name + ") is not in expected " +
                     (isBarkOrgan(organ) ? "Bark" : "Wood") +
                     " family for organ " + std::string(organ);
        }
        return false;
    }
    return true;
}

bool validateLegacyLayerFamily(const BotanicalLegacyImageLayer& layer,
                               std::string_view organ,
                               std::string* error) {
    if (!isOrganName(organ)) {
        if (error) *error = "unknown botanical material organ: " + std::string(organ);
        return false;
    }
    if (!layer.valid()) {
        if (error) *error = "legacy image layer is not validated";
        return false;
    }
    const std::string pack = BotanicalLegacyImageLayer::packName(layer.index());
    if (pack.empty()) {
        if (error) *error = "legacy image layer has no loaded image entry";
        return false;
    }
    const bool barkPack = pack.rfind("Bark", 0) == 0;
    const bool woodPack = pack.rfind("Wood", 0) == 0;
    const bool matches = isBarkOrgan(organ) ? barkPack : woodPack;
    if (!matches) {
        if (error) {
            *error = "legacy image layer " + std::to_string(layer.index()) +
                     " (" + pack + ") is not a " +
                     (isBarkOrgan(organ) ? "bark" : "wood") +
                     " pack for organ " + std::string(organ);
        }
        return false;
    }
    return true;
}

struct VerifiedLegacyFallback {
    const char* pack = nullptr;
    int base = -1;
};

// Only species-identity or generic-material legacy layers explicitly verified
// against assets/materials/scene.vktextures and the texture pack READMEs.
// Layer 30 (Bark_006_Grey) is grey cork-oak bark, not a generic fallback.
bool verifiedLegacyFallback(const SpeciesEntry& species, std::string_view organ,
                            VerifiedLegacyFallback& out) {
    if (isBarkOrgan(organ)) {
        if (std::string_view(species.slug) == "eucalyptus-globulus") {
            out = {"Bark_005", 28};  // Red peeling eucalyptus bark.
            return true;
        }
        return false;
    }
    if (organ == kOrganWood) {
        // Wood_015 is generic weathered grey-brown wood, not species-specific.
        out = {"Wood_015", 32};
        return true;
    }
    return false;
}

bool validateSlotId(std::string_view slot, const std::string& id,
                    std::string_view expectedOrgan, std::string* error) {
    if (id.empty()) {
        if (error) *error = std::string(slot) + " is empty";
        return false;
    }
    std::string localError;
    if (!BotanicalMaterialCatalog::isCanonicalId(id, &localError)) {
        if (error) {
            *error = std::string(slot) + ": " + localError;
        }
        return false;
    }
    const std::size_t dot = id.find('.');
    const std::string_view organ(id.data(), dot);
    if (organ != expectedOrgan) {
        if (error) {
            *error = std::string(slot) + " must use organ '" +
                     std::string(expectedOrgan) + "', got '" +
                     std::string(organ) + "'";
        }
        return false;
    }
    return true;
}

bool resolveBark(const SpeciesEntry& species, std::string_view organ,
                 const std::string& semanticId,
                 BotanicalMaterialResolution& out, std::string* error) {
    const BotanicalBarkProfile* profile =
        BotanicalBarkCatalog::find(species.slug);
    if (profile) {
        BotanicalProceduralBase base;
        if (!BotanicalProceduralBase::fromIndex(profile->materialBase, base,
                                                error)) {
            return false;
        }
        if (!validateProceduralBaseFamily(base, organ, error)) return false;
        out = {};
        out.semanticId = semanticId;
        out.domain = BotanicalMaterialDomain(base);
        out.profileSpeciesId = species.slug;
        return true;
    }

    VerifiedLegacyFallback fallback;
    if (verifiedLegacyFallback(species, organ, fallback)) {
        BotanicalLegacyImageLayer layer;
        std::string localError;
        if (BotanicalLegacyImageLayer::fromIndex(fallback.base, layer,
                                                 &localError)) {
            if (BotanicalLegacyImageLayer::packName(layer.index()) ==
                fallback.pack) {
                if (!validateLegacyLayerFamily(layer, organ, error)) return false;
                out = {};
                out.semanticId = semanticId;
                out.domain = BotanicalMaterialDomain(layer);
                out.fallbackReason = kFallbackMissingBark;
                return true;
            }
        }
        // A previously verified fallback no longer matches the loaded
        // catalogue: report known-but-unavailable instead of guessing.
        out = {};
        out.semanticId = semanticId;
        out.unavailableReason = std::string(kUnavailableBark) +
                                "; verified-legacy-catalogue-mismatch";
        return true;
    }

    out = {};
    out.semanticId = semanticId;
    out.unavailableReason = kUnavailableBark;
    return true;
}

bool resolveWood(const SpeciesEntry& species, const std::string& semanticId,
                 BotanicalMaterialResolution& out, std::string* error) {
    const BotanicalWoodProfile* wood =
        BotanicalBarkCatalog::wood(species.slug);
    if (wood) {
        constexpr int kWoodBase = 32;  // Wood_015, the existing wood profile base.
        BotanicalProceduralBase base;
        if (!BotanicalProceduralBase::fromIndex(kWoodBase, base, error)) {
            return false;
        }
        if (!validateProceduralBaseFamily(base, kOrganWood, error)) return false;
        out = {};
        out.semanticId = semanticId;
        out.domain = BotanicalMaterialDomain(base);
        out.profileSpeciesId = species.slug;
        return true;
    }

    VerifiedLegacyFallback fallback;
    if (verifiedLegacyFallback(species, kOrganWood, fallback)) {
        BotanicalLegacyImageLayer layer;
        std::string localError;
        if (BotanicalLegacyImageLayer::fromIndex(fallback.base, layer,
                                                 &localError)) {
            if (BotanicalLegacyImageLayer::packName(layer.index()) ==
                fallback.pack) {
                if (!validateLegacyLayerFamily(layer, kOrganWood, error)) {
                    return false;
                }
                out = {};
                out.semanticId = semanticId;
                out.domain = BotanicalMaterialDomain(layer);
                out.fallbackReason = kFallbackMissingWood;
                return true;
            }
        }
        out = {};
        out.semanticId = semanticId;
        out.unavailableReason = std::string(kUnavailableWood) +
                                "; verified-legacy-catalogue-mismatch";
        return true;
    }

    out = {};
    out.semanticId = semanticId;
    out.unavailableReason = kUnavailableWood;
    return true;
}

}  // namespace

const char* BotanicalMaterialCatalog::speciesSlug(tree::TreeSpeciesId species) {
    const SpeciesEntry* entry = findSpeciesEntry(species);
    return entry ? entry->slug : nullptr;
}

bool BotanicalMaterialCatalog::speciesForSlug(std::string_view slug,
                                              tree::TreeSpeciesId& out) {
    const SpeciesEntry* entry = findSlugEntry(slug);
    if (!entry) return false;
    out = entry->id;
    return true;
}

bool BotanicalMaterialCatalog::canonicalOrganKey(std::string_view organ,
                                                 tree::TreeSpeciesId species,
                                                 std::string& out) {
    if (!isOrganName(organ)) return false;
    const SpeciesEntry* entry = findSpeciesEntry(species);
    if (!entry) return false;
    out.assign(organ);
    out.push_back('.');
    out.append(entry->slug);
    return true;
}

bool BotanicalMaterialCatalog::isCanonicalId(std::string_view semanticId,
                                             std::string* error) {
    std::string_view organ;
    const SpeciesEntry* species = nullptr;
    return parseSemanticId(semanticId, organ, species, error);
}

BotanicalMaterialBinding BotanicalMaterialCatalog::defaultBinding(
    tree::TreeSpeciesId species) {
    BotanicalMaterialBinding binding;
    defaultBinding(species, binding, nullptr);
    return binding;
}

bool BotanicalMaterialCatalog::defaultBinding(tree::TreeSpeciesId species,
                                              BotanicalMaterialBinding& out,
                                              std::string* error) {
    const SpeciesEntry* entry = findSpeciesEntry(species);
    if (!entry) {
        if (error) {
            *error = "unknown tree species id " +
                     std::to_string(static_cast<int>(species));
        }
        out = {};
        return false;
    }
    out = {};
    if (!canonicalOrganKey(kOrganBark, species, out.trunkBark) ||
        !canonicalOrganKey(kOrganBark, species, out.branchBark) ||
        !canonicalOrganKey(kOrganRootBark, species, out.rootBark) ||
        !canonicalOrganKey(kOrganWood, species, out.exposedRoot) ||
        !canonicalOrganKey(kOrganWood, species, out.deadwood) ||
        !canonicalOrganKey(kOrganWood, species, out.detailWood)) {
        if (error) *error = "cannot build default binding for " +
                            std::string(entry->slug);
        out = {};
        return false;
    }
    return true;
}

bool BotanicalMaterialCatalog::resolve(std::string_view semanticId,
                                       BotanicalMaterialResolution& out,
                                       std::string* error) {
    out = {};
    std::string_view organ;
    const SpeciesEntry* species = nullptr;
    if (!parseSemanticId(semanticId, organ, species, error)) return false;

    const std::string key(semanticId);
    if (isBarkOrgan(organ)) {
        return resolveBark(*species, organ, key, out, error);
    }
    return resolveWood(*species, key, out, error);
}

bool BotanicalMaterialCatalog::validateResolution(
    const BotanicalMaterialResolution& resolution, std::string* error) {
    std::string_view organ;
    const SpeciesEntry* species = nullptr;
    if (!parseSemanticId(resolution.semanticId, organ, species, error)) {
        return false;
    }
    BotanicalMaterialResolution expected;
    std::string resolveError;
    if (!resolve(resolution.semanticId, expected, &resolveError)) {
        if (error) *error = resolveError;
        return false;
    }
    if (!(resolution == expected)) {
        if (error) {
            *error = "resolution does not match deterministic catalog result for " +
                     resolution.semanticId;
        }
        return false;
    }
    if (!resolution.available()) {
        if (resolution.domain.hasValue() ||
            resolution.mode() != BotanicalMaterialMode::Count ||
            !resolution.profileSpeciesId.empty() ||
            !resolution.fallbackReason.empty()) {
            if (error) {
                *error = "unavailable resolution must carry an empty domain and no profile/fallback";
            }
            return false;
        }
        if (resolution.unavailableReason.empty()) {
            if (error) *error = "unavailable resolution needs a reason";
            return false;
        }
        return true;
    }
    if (!resolution.unavailableReason.empty()) {
        if (error) *error = "available resolution has unavailable reason";
        return false;
    }
    if (const BotanicalProceduralBase* base = resolution.domain.procedural()) {
        if (resolution.mode() != BotanicalMaterialMode::Procedural ||
            resolution.domain.legacy() != nullptr) {
            if (error) *error = "procedural domain/mode mismatch";
            return false;
        }
        if (!resolution.fallbackReason.empty()) {
            if (error) *error = "procedural resolution cannot carry fallback reason";
            return false;
        }
        if (!validateProceduralBaseFamily(*base, organ, error)) return false;
        if (resolution.profileSpeciesId != species->slug) {
            if (error) *error = "procedural resolution profile id mismatch";
            return false;
        }
        if (isBarkOrgan(organ)) {
            const BotanicalBarkProfile* profile =
                BotanicalBarkCatalog::find(species->slug);
            if (!profile || profile->materialBase != base->index()) {
                if (error) *error = "procedural bark base does not match profile";
                return false;
            }
        } else if (!BotanicalBarkCatalog::wood(species->slug) ||
                   base->index() != 32) {
            if (error) *error = "procedural wood base does not match profile";
            return false;
        }
        return true;
    }
    if (const BotanicalLegacyImageLayer* layer = resolution.domain.legacy()) {
        if (resolution.mode() != BotanicalMaterialMode::LegacyImage ||
            resolution.domain.procedural() != nullptr) {
            if (error) *error = "legacy domain/mode mismatch";
            return false;
        }
        if (resolution.fallbackReason.empty()) {
            if (error) *error = "legacy image resolution needs fallback reason";
            return false;
        }
        if (!resolution.profileSpeciesId.empty()) {
            if (error) *error = "legacy image resolution cannot claim profile id";
            return false;
        }
        if (!validateLegacyLayerFamily(*layer, organ, error)) return false;
        return true;
    }
    if (error) *error = "available resolution has no typed domain";
    return false;
}

bool BotanicalMaterialCatalog::validateBinding(
    const BotanicalMaterialBinding& binding, std::string* error) {
    if (binding.empty()) return true;
    if (binding.trunkBark.empty() || binding.branchBark.empty() ||
        binding.rootBark.empty() || binding.exposedRoot.empty() ||
        binding.deadwood.empty() || binding.detailWood.empty()) {
        if (error) {
            *error = "binding must populate all six slots or be entirely empty";
        }
        return false;
    }
    std::string localError;
    if (!validateSlotId("trunkBark", binding.trunkBark, kOrganBark,
                        &localError) ||
        !validateSlotId("branchBark", binding.branchBark, kOrganBark,
                        &localError) ||
        !validateSlotId("rootBark", binding.rootBark, kOrganRootBark,
                        &localError) ||
        !validateSlotId("exposedRoot", binding.exposedRoot, kOrganWood,
                        &localError) ||
        !validateSlotId("deadwood", binding.deadwood, kOrganWood,
                        &localError) ||
        !validateSlotId("detailWood", binding.detailWood, kOrganWood,
                        &localError)) {
        if (error) *error = localError;
        return false;
    }
    return true;
}

bool BotanicalMaterialCatalog::validateAll(std::string* error) {
    std::string localError;
    if (!BotanicalBarkCatalog::validateAll(&localError)) {
        if (error) *error = "botanical bark catalog: " + localError;
        return false;
    }

    std::array<bool, tree::kTreeSpeciesCount> seenIds{};
    for (const SpeciesEntry& entry : kSpeciesTable) {
        const std::size_t index = static_cast<std::size_t>(entry.id);
        if (index >= seenIds.size() || seenIds[index]) {
            if (error) *error = "species table has invalid or duplicate id";
            return false;
        }
        seenIds[index] = true;
        if (!entry.slug || !*entry.slug) {
            if (error) *error = "species table has empty slug";
            return false;
        }
        std::size_t matches = 0;
        for (const SpeciesEntry& other : kSpeciesTable) {
            if (std::string_view(other.slug) == entry.slug) ++matches;
        }
        if (matches != 1) {
            if (error) {
                *error = "duplicate species slug: " + std::string(entry.slug);
            }
            return false;
        }
        BotanicalMaterialBinding binding;
        if (!defaultBinding(entry.id, binding, &localError)) {
            if (error) *error = localError;
            return false;
        }
        if (!validateBinding(binding, &localError)) {
            if (error) *error = "default binding " + std::string(entry.slug) +
                                ": " + localError;
            return false;
        }
    }
    for (bool seen : seenIds) {
        if (!seen) {
            if (error) *error = "species table is missing a TreeSpeciesId";
            return false;
        }
    }

    for (const SpeciesEntry& entry : kSpeciesTable) {
        for (const char* organ : {kOrganBark, kOrganRootBark, kOrganWood}) {
            std::string key;
            if (!canonicalOrganKey(organ, entry.id, key)) {
                if (error) *error = "cannot build key for " + std::string(entry.slug);
                return false;
            }
            BotanicalMaterialResolution resolution;
            if (!resolve(key, resolution, &localError)) {
                if (error) *error = key + ": " + localError;
                return false;
            }
            if (!validateResolution(resolution, &localError)) {
                if (error) *error = key + ": " + localError;
                return false;
            }
            BotanicalMaterialResolution repeat;
            if (!resolve(key, repeat, &localError) || repeat != resolution) {
                if (error) *error = key + ": resolution is not deterministic";
                return false;
            }
            int brush = -1;
            if (resolution.available()) {
                if (!toOctreeBrush(resolution, brush, &localError)) {
                    if (error) *error = key + ": " + localError;
                    return false;
                }
            } else if (toOctreeBrush(resolution, brush, &localError)) {
                if (error) *error = key + ": unavailable resolution converted";
                return false;
            }
        }
    }

    // The seven existing botanical profiles must keep resolving procedurally
    // to their authored bases and their wood profiles to base 32.
    for (const BotanicalBarkProfile& profile : BotanicalBarkCatalog::profiles()) {
        BotanicalMaterialResolution bark;
        if (!resolve(std::string("bark.") + profile.speciesId, bark,
                     &localError) ||
            bark.mode() != BotanicalMaterialMode::Procedural ||
            !bark.domain.procedural() ||
            bark.domain.procedural()->index() != profile.materialBase ||
            !bark.resolved()) {
            if (error) {
                *error = "botanical profile bark resolution mismatch: " +
                         profile.speciesId;
            }
            return false;
        }
        BotanicalMaterialResolution wood;
        if (!resolve(std::string("wood.") + profile.speciesId, wood,
                     &localError) ||
            wood.mode() != BotanicalMaterialMode::Procedural ||
            !wood.domain.procedural() ||
            wood.domain.procedural()->index() != 32 || !wood.resolved()) {
            if (error) {
                *error = "botanical profile wood resolution mismatch: " +
                         profile.speciesId;
            }
            return false;
        }
    }
    return true;
}

bool BotanicalMaterialCatalog::validateProceduralBaseForOrgan(
    const BotanicalProceduralBase& base, std::string_view organ,
    std::string* error) {
    return validateProceduralBaseFamily(base, organ, error);
}

bool BotanicalMaterialCatalog::validateLegacyImageLayerForOrgan(
    const BotanicalLegacyImageLayer& layer, std::string_view organ,
    std::string* error) {
    return validateLegacyLayerFamily(layer, organ, error);
}

std::optional<BotanicalLegacyImageLayer>
BotanicalMaterialCatalog::verifiedLegacyFallbackLayer(
    tree::TreeSpeciesId species, std::string_view organ) {
    const SpeciesEntry* entry = findSpeciesEntry(species);
    if (!entry || !isOrganName(organ)) return std::nullopt;
    if (isBarkOrgan(organ)) {
        if (BotanicalBarkCatalog::find(entry->slug)) return std::nullopt;
    } else if (BotanicalBarkCatalog::wood(entry->slug)) {
        return std::nullopt;
    }
    VerifiedLegacyFallback fallback;
    if (!verifiedLegacyFallback(*entry, organ, fallback)) return std::nullopt;
    BotanicalLegacyImageLayer layer;
    if (!BotanicalLegacyImageLayer::fromIndex(fallback.base, layer)) {
        return std::nullopt;
    }
    if (BotanicalLegacyImageLayer::packName(layer.index()) != fallback.pack) {
        return std::nullopt;
    }
    return layer;
}

bool BotanicalMaterialCatalog::toOctreeBrush(
    const BotanicalMaterialResolution& resolution, int& outBrush,
    std::string* error) {
    if (!resolution.resolved()) {
        if (error) {
            std::string reason = resolution.unavailableReason;
            if (reason.empty()) reason = "resolution has no typed material domain";
            *error = "cannot convert resolution '" + resolution.semanticId +
                     "' to octree brush: unavailable: " + reason;
        }
        return false;
    }
    std::string localError;
    if (!validateResolution(resolution, &localError)) {
        if (error) {
            *error = "cannot convert resolution '" + resolution.semanticId +
                     "' to octree brush: " + localError;
        }
        return false;
    }
    const BotanicalProceduralBase* procedural = resolution.domain.procedural();
    if (procedural) {
        if (!procedural->valid()) {
            if (error) {
                *error = "cannot convert resolution '" + resolution.semanticId +
                         "': invalid procedural base";
            }
            return false;
        }
        outBrush = makeProceduralBrush(procedural->index());
        return true;
    }
    const BotanicalLegacyImageLayer* legacy = resolution.domain.legacy();
    if (!legacy || !legacy->valid()) {
        if (error) {
            *error = "cannot convert resolution '" + resolution.semanticId +
                     "': invalid legacy image layer";
        }
        return false;
    }
    outBrush = legacy->index();
    return true;
}
