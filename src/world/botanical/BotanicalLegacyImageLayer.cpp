#include "src/world/botanical/BotanicalLegacyImageLayer.hpp"

#include <filesystem>
#include <string>
#include <vector>

#include "src/geometry/materials/TextureSetDocument.hpp"

namespace {

struct LoadedImageCatalogue {
    std::vector<SceneTextureTriple> textures;
    std::string error;
};

std::string packNameFromTriple(const SceneTextureTriple& triple) {
    std::filesystem::path path(triple.albedo);
    const std::filesystem::path parent = path.parent_path();
    return parent.filename().generic_string();
}

const LoadedImageCatalogue& loadedImageCatalogue() {
    static const LoadedImageCatalogue catalogue = [] {
        LoadedImageCatalogue out;
        const std::string path =
            TextureSetDocument::resolvePath("assets/materials/scene.vktextures");
        TextureSetDocument document;
        if (!document.loadFromFile(path, &out.error)) {
            out.error = "cannot load loaded-image catalogue '" + path + "': " +
                        out.error;
            return out;
        }
        out.textures = std::move(document.textures);
        return out;
    }();
    return catalogue;
}

}  // namespace

bool BotanicalLegacyImageLayer::fromIndex(int index,
                                          BotanicalLegacyImageLayer& out,
                                          std::string* error) {
    const LoadedImageCatalogue& catalogue = loadedImageCatalogue();
    if (!catalogue.error.empty()) {
        if (error) *error = catalogue.error;
        return false;
    }
    if (index < 0 || index >= static_cast<int>(catalogue.textures.size())) {
        if (error) {
            *error = "legacy image layer " + std::to_string(index) +
                     " outside loaded-image catalogue [0," +
                     std::to_string(catalogue.textures.size()) + ")";
        }
        return false;
    }
    out = BotanicalLegacyImageLayer(index);
    return true;
}

int BotanicalLegacyImageLayer::catalogueSize() {
    const LoadedImageCatalogue& catalogue = loadedImageCatalogue();
    return catalogue.error.empty()
               ? static_cast<int>(catalogue.textures.size())
               : 0;
}

std::string BotanicalLegacyImageLayer::packName(int index) {
    const LoadedImageCatalogue& catalogue = loadedImageCatalogue();
    if (!catalogue.error.empty() || index < 0 ||
        index >= static_cast<int>(catalogue.textures.size())) {
        return {};
    }
    return packNameFromTriple(catalogue.textures[static_cast<std::size_t>(index)]);
}
