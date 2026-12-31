#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"

#include <cstdio>
#include <string>
#include <vector>

#include "src/geometry/procedural/ProceduralTextureDocument.hpp"

namespace {

struct LoadedProfiles {
    bool valid = false;
    std::vector<ProceduralTextureEntry> entries;
};

const LoadedProfiles& loadedProfiles() {
    static const LoadedProfiles loaded = [] {
        LoadedProfiles out;
        const std::string path = ProceduralTextureDocument::resolvePath(
            "assets/materials/stadium.vkprocedural");
        ProceduralTextureDocument document;
        std::string error;
        if (!document.loadFromFile(path, &error)) {
            std::fprintf(stderr,
                         "[StadiumMaterialProfiles] cannot load %s: %s\n",
                         path.c_str(), error.c_str());
            return out;
        }
        out.entries = document.entries;
        out.valid = out.entries.size() ==
                    StadiumMaterialProfiles::kProfileCount;
        if (!out.valid) {
            std::fprintf(stderr,
                         "[StadiumMaterialProfiles] expected %u profiles, got %zu\n",
                         StadiumMaterialProfiles::kProfileCount,
                         out.entries.size());
            out.entries.clear();
            out.valid = false;
        }
        return out;
    }();
    return loaded;
}

}  // namespace

const ProceduralTextureEntry* StadiumMaterialProfiles::entry(uint32_t slot) {
    if (!validSlot(slot)) return nullptr;
    const LoadedProfiles& loaded = loadedProfiles();
    const uint32_t index = slot - kBaseSlot;
    if (!loaded.valid || index >= loaded.entries.size()) return nullptr;
    return &loaded.entries[index];
}

const ProceduralTextureEntry* StadiumMaterialProfiles::entryForMaterialBase(
    uint32_t base) {
    return entry(profileSlotForMaterialBase(base));
}

bool StadiumMaterialProfiles::findSlot(std::string_view name, uint32_t& slot) {
    const LoadedProfiles& loaded = loadedProfiles();
    if (!loaded.valid) return false;
    for (uint32_t i = 0; i < loaded.entries.size(); ++i) {
        if (loaded.entries[i].name == name) {
            slot = kBaseSlot + i;
            return true;
        }
    }
    return false;
}

bool StadiumMaterialProfiles::findMaterialBase(std::string_view name,
                                               uint32_t& base) {
    uint32_t slot = 0;
    if (!findSlot(name, slot)) return false;
    base = materialBaseForProfileSlot(slot);
    return validMaterialBase(base);
}

const char* StadiumMaterialProfiles::profileName(uint32_t slot) {
    const ProceduralTextureEntry* e = entry(slot);
    return e ? e->name.c_str() : "";
}

const char* StadiumMaterialProfiles::profileNameForMaterialBase(uint32_t base) {
    const ProceduralTextureEntry* e = entryForMaterialBase(base);
    return e ? e->name.c_str() : "";
}

bool StadiumMaterialProfiles::available() {
    return loadedProfiles().valid;
}
