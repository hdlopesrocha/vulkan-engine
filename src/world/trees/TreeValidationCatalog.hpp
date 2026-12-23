#pragma once

#include <span>
#include <string>
#include <vector>

#include "src/world/trees/TreeValidationCamera.hpp"
#include "src/world/trees/TreeValidationEntry.hpp"

namespace tree {

// Deterministic validation catalogue for the Tree Lab botanical library:
// every species (including Madeira/tropical) x five development stages plus
// the seven standard comparison cameras. Tools/tests consume the entries and
// the serialized JSON descriptor; the app's validation scene references it.
class TreeValidationCatalog {
public:
    static std::span<const TreeValidationEntry> entries();
    static std::span<const TreeValidationCamera> cameras();
    static bool validate(std::string* error = nullptr);
    static std::string describeJson();
    static bool writeManifest(const std::string& path,
                              std::string* error = nullptr);

    static float validationWorldHeight(TreeSpeciesId species,
                                       TreeAgeStage stage);
    static std::string validationTreeType(TreeSpeciesId species,
                                          TreeAgeStage stage);
    static std::string validationDirectory(TreeSpeciesId species);
};

} // namespace tree
