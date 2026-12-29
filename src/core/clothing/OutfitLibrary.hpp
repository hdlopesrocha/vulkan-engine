#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/OutfitDefinition.hpp"

// Saved outfit definitions and built-in demonstration presets. Outfits are
// reusable data referencing stable garment IDs; they can be saved, loaded,
// duplicated, renamed, deleted and reset to built-in defaults. No generated
// geometry or transient runtime state is stored.
class OutfitLibrary {
public:
    static OutfitLibrary createBuiltin();

    bool add(const OutfitDefinition& outfit, bool overwrite = false,
             std::string* error = nullptr);
    const OutfitDefinition* find(const std::string& id) const;
    OutfitDefinition* find(const std::string& id);
    bool remove(const std::string& id);
    bool rename(const std::string& id, const std::string& newName,
                std::string* error = nullptr);
    bool duplicate(const std::string& sourceId, const std::string& newId,
                   const std::string& newName = {},
                   std::string* error = nullptr);
    bool saveDirectory(const std::string& directory,
                       std::string* error = nullptr) const;
    bool loadDirectory(const std::string& directory,
                       std::string* error = nullptr);
    void resetDefaults();
    std::vector<const OutfitDefinition*> outfits() const;
    std::vector<std::string> ids() const;
    size_t size() const { return outfits_.size(); }
    void clear() { outfits_.clear(); }

private:
    std::map<std::string, OutfitDefinition> outfits_;
};
