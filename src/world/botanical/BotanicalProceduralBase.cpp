#include "src/world/botanical/BotanicalProceduralBase.hpp"

#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"

bool BotanicalProceduralBase::fromIndex(int index, BotanicalProceduralBase& out,
                                        std::string* error) {
    if (index < 0 || index >= static_cast<int>(kProceduralTextureBaseCount)) {
        if (error) {
            *error = "procedural base index " + std::to_string(index) +
                     " outside [0," +
                     std::to_string(kProceduralTextureBaseCount) + ")";
        }
        return false;
    }
    if (proceduralTextureInfo(static_cast<uint32_t>(index)) == nullptr) {
        if (error) {
            *error = "procedural base " + std::to_string(index) +
                     " missing from procedural catalogue";
        }
        return false;
    }
    out = BotanicalProceduralBase(index);
    return true;
}
