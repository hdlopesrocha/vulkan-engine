#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "src/world/botanical/BotanicalLegacyImageLayer.hpp"
#include "src/world/botanical/BotanicalMaterialBinding.hpp"
#include "src/world/botanical/BotanicalMaterialResolution.hpp"
#include "src/world/botanical/BotanicalProceduralBase.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Immutable, Vulkan-free semantic botanical material vocabulary, default
// bindings and deterministic CPU resolver over the existing tree species,
// botanical bark/wood profiles, procedural catalogue and loaded-image
// catalogue. It owns no material parameters and performs no runtime stamping.
class BotanicalMaterialCatalog {
public:
    static const char* speciesSlug(tree::TreeSpeciesId species);
    static bool speciesForSlug(std::string_view slug,
                               tree::TreeSpeciesId& out);
    static bool canonicalOrganKey(std::string_view organ,
                                  tree::TreeSpeciesId species,
                                  std::string& out);
    static bool isCanonicalId(std::string_view semanticId,
                              std::string* error = nullptr);

    static BotanicalMaterialBinding defaultBinding(tree::TreeSpeciesId species);
    static bool defaultBinding(tree::TreeSpeciesId species,
                               BotanicalMaterialBinding& out,
                               std::string* error = nullptr);

    static bool resolve(std::string_view semanticId,
                        BotanicalMaterialResolution& out,
                        std::string* error = nullptr);
    static bool validateResolution(const BotanicalMaterialResolution& resolution,
                                   std::string* error = nullptr);
    static bool validateBinding(const BotanicalMaterialBinding& binding,
                                std::string* error = nullptr);
    static bool validateAll(std::string* error = nullptr);

    static bool validateProceduralBaseForOrgan(
        const BotanicalProceduralBase& base, std::string_view organ,
        std::string* error = nullptr);
    static bool validateLegacyImageLayerForOrgan(
        const BotanicalLegacyImageLayer& layer, std::string_view organ,
        std::string* error = nullptr);

    // Verified legacy fallback layer for a known species without a botanical
    // profile. Returns nullopt when no suitable verified fallback exists (or
    // the profile is implemented procedurally). Never derives an index
    // arithmetically from the registry or another profile.
    static std::optional<BotanicalLegacyImageLayer> verifiedLegacyFallbackLayer(
        tree::TreeSpeciesId species, std::string_view organ);

    // The single validated resolution-to-octree-brush conversion boundary.
    // Requires a resolved, valid resolution; procedural bases get the MSB set
    // via makeProceduralBrush(), legacy layers stay raw with MSB clear.
    // Unavailable or invalid records fail without writing a guessed brush.
    static bool toOctreeBrush(const BotanicalMaterialResolution& resolution,
                              int& outBrush, std::string* error = nullptr);
};
