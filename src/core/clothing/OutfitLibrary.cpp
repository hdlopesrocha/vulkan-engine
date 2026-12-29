#include "src/core/clothing/OutfitLibrary.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace {

GarmentInstanceConfig makeInstance(const std::string& garmentId,
                                   const std::string& instanceId = {}) {
    GarmentInstanceConfig config;
    config.garmentId = garmentId;
    config.instanceId = instanceId.empty() ? garmentId : instanceId;
    return config;
}

OutfitDefinition makeOutfit(const std::string& id, const std::string& name,
                            const std::string& description,
                            std::vector<GarmentInstanceConfig> instances) {
    OutfitDefinition outfit;
    outfit.id = id;
    outfit.name = name;
    outfit.description = description;
    outfit.createdUtc = "2026-12-29T00:00:00Z";
    outfit.instances = std::move(instances);
    outfit.tags = {"builtin"};
    outfit.sanitize();
    return outfit;
}

}  // namespace

OutfitLibrary OutfitLibrary::createBuiltin() {
    OutfitLibrary library;

    // A Casual: T-shirt, regular jeans, low-top sneakers, belt.
    library.add(makeOutfit(
        "outfit.casual", "Everyday Casual",
        "T-shirt, regular jeans, low-top sneakers and leather belt.",
        {makeInstance("garment.top.tshirt.crew"),
         makeInstance("garment.bottom.jeans.regular"),
         makeInstance("garment.foot.sneaker.low"),
         makeInstance("garment.acc.belt.classic")}));

    // B Winter: shirt, wool sweater, winter coat, trousers, boots, scarf.
    library.add(makeOutfit(
        "outfit.winter", "Winter Layer",
        "Classic shirt under a wool sweater, long winter coat, straight trousers, ankle boots and wool scarf.",
        {makeInstance("garment.top.shirt.classic"),
         makeInstance("garment.top.sweater.crew"),
         makeInstance("garment.top.coat.winter"),
         makeInstance("garment.bottom.trousers.straight"),
         makeInstance("garment.foot.boot.ankle"),
         makeInstance("garment.acc.scarf.wrap")}));

    // C Sport: polyester sports shirt (short-sleeve shirt with polyester
    // override), athletic shorts and running shoes.
    {
        GarmentInstanceConfig sportShirt =
            makeInstance("garment.top.shirt.shortsleeve");
        GarmentMaterialOverride override;
        override.slot = "body";
        override.profile = "polyester";
        override.hasBaseColor = true;
        override.baseColor = glm::vec3(0.10f, 0.42f, 0.55f);
        sportShirt.materialOverrides.push_back(override);
        GarmentInstanceConfig sportShorts =
            makeInstance("garment.bottom.shorts.athletic");
        GarmentInstanceConfig running = makeInstance("garment.foot.shoe.running");
        library.add(makeOutfit(
            "outfit.sport", "Sportswear",
            "Polyester sports shirt, loose athletic shorts and running shoes.",
            {sportShirt, sportShorts, running}));
    }

    // D Urban: oversized T-shirt, pullover hoodie, cargo trousers, high-top
    // sneakers and baseball cap.
    library.add(makeOutfit(
        "outfit.urban", "Urban Streetwear",
        "Oversized T-shirt under pullover hoodie, cargo trousers, high-top sneakers and baseball cap.",
        {makeInstance("garment.top.tshirt.oversized"),
         makeInstance("garment.top.hoodie.pullover"),
         makeInstance("garment.bottom.trousers.cargo"),
         makeInstance("garment.foot.sneaker.high"),
         makeInstance("garment.acc.cap.baseball")}));

    // E Formal: formal dress shirt, formal trousers, formal oxford shoes, belt.
    library.add(makeOutfit(
        "outfit.formal", "Formal Tailored",
        "Formal dress shirt, tailored formal trousers, oxford shoes and leather belt.",
        {makeInstance("garment.top.shirt.dress"),
         makeInstance("garment.bottom.trousers.formal"),
         makeInstance("garment.foot.shoe.formal"),
         makeInstance("garment.acc.belt.classic")}));
    return library;
}

bool OutfitLibrary::add(const OutfitDefinition& outfit, bool overwrite,
                        std::string* error) {
    std::string validationError;
    if (!outfit.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    auto it = outfits_.find(outfit.id);
    if (it != outfits_.end() && !overwrite) {
        if (error) *error = "duplicate outfit id: " + outfit.id;
        return false;
    }
    outfits_[outfit.id] = outfit;
    return true;
}

const OutfitDefinition* OutfitLibrary::find(const std::string& id) const {
    const auto it = outfits_.find(id);
    return it != outfits_.end() ? &it->second : nullptr;
}

OutfitDefinition* OutfitLibrary::find(const std::string& id) {
    const auto it = outfits_.find(id);
    return it != outfits_.end() ? &it->second : nullptr;
}

bool OutfitLibrary::remove(const std::string& id) {
    return outfits_.erase(id) > 0u;
}

bool OutfitLibrary::rename(const std::string& id, const std::string& newName,
                           std::string* error) {
    OutfitDefinition* outfit = find(id);
    if (!outfit) {
        if (error) *error = "outfit not found: " + id;
        return false;
    }
    if (newName.empty()) {
        if (error) *error = "outfit name must not be empty";
        return false;
    }
    outfit->name = newName;
    return true;
}

bool OutfitLibrary::duplicate(const std::string& sourceId,
                              const std::string& newId,
                              const std::string& newName,
                              std::string* error) {
    const OutfitDefinition* source = find(sourceId);
    if (!source) {
        if (error) *error = "outfit not found: " + sourceId;
        return false;
    }
    if (newId.empty()) {
        if (error) *error = "duplicate outfit needs a new id";
        return false;
    }
    if (find(newId)) {
        if (error) *error = "outfit id already exists: " + newId;
        return false;
    }
    OutfitDefinition copy = *source;
    copy.id = newId;
    copy.name = newName.empty() ? source->name + " Copy" : newName;
    return add(copy, false, error);
}

bool OutfitLibrary::saveDirectory(const std::string& directory,
                                  std::string* error) const {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(directory, ec);
    if (ec) {
        if (error) *error = "cannot create outfit directory: " + ec.message();
        return false;
    }
    for (const auto& [id, outfit] : outfits_) {
        (void)id;
        std::string safeName = outfit.id;
        for (char& c : safeName)
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
                  c == '-' || c == '_'))
                c = '_';
        const fs::path path =
            fs::path(directory) / (safeName + OutfitDefinition::kExtension);
        if (!outfit.saveToFile(path.string(), error)) return false;
    }
    return true;
}

bool OutfitLibrary::loadDirectory(const std::string& directory,
                                  std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "outfit directory not found: " + directory;
        return false;
    }
    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec) || ec) continue;
        if (entry.path().extension() !=
            std::string(OutfitDefinition::kExtension))
            continue;
        paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());
    OutfitLibrary loaded;
    loaded.outfits_ = outfits_;
    for (const fs::path& path : paths) {
        OutfitDefinition outfit;
        std::string loadError;
        if (!outfit.loadFromFile(path.string(), &loadError)) {
            if (error) *error = path.string() + ": " + loadError;
            return false;
        }
        std::string addError;
        if (!loaded.add(outfit, false, &addError)) {
            if (error) *error = path.string() + ": " + addError;
            return false;
        }
    }
    outfits_ = std::move(loaded.outfits_);
    return true;
}

void OutfitLibrary::resetDefaults() {
    outfits_.clear();
    *this = createBuiltin();
}

std::vector<const OutfitDefinition*> OutfitLibrary::outfits() const {
    std::vector<const OutfitDefinition*> out;
    out.reserve(outfits_.size());
    for (const auto& [id, outfit] : outfits_) {
        (void)id;
        out.push_back(&outfit);
    }
    return out;
}

std::vector<std::string> OutfitLibrary::ids() const {
    std::vector<std::string> out;
    out.reserve(outfits_.size());
    for (const auto& [id, outfit] : outfits_) {
        (void)outfit;
        out.push_back(id);
    }
    return out;
}
