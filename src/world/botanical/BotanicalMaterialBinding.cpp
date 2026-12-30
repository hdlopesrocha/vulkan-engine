#include "src/world/botanical/BotanicalMaterialBinding.hpp"

#include "src/world/botanical/BotanicalMaterialCatalog.hpp"

bool BotanicalMaterialBinding::empty() const {
    return trunkBark.empty() && branchBark.empty() && rootBark.empty() &&
           exposedRoot.empty() && deadwood.empty() && detailWood.empty();
}

bool BotanicalMaterialBinding::validate(std::string* error) const {
    return BotanicalMaterialCatalog::validateBinding(*this, error);
}
