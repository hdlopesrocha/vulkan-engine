#include "src/world/trees/TreeMaterialStampPlan.hpp"

#include <algorithm>
#include <string>

#include "src/core/types/BrushIndex.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"

namespace tree {

bool TreeMaterialStampPlan::build(const BotanicalMaterialBinding& binding,
                                  TreeMaterialStampPlan& out,
                                  std::string* error) {
    out = {};
    out.binding_ = binding;
    out.brushes_.fill(DISCARD_BRUSH_INDEX);
    std::string resolveError;
    if (!TreeHandler::resolveMaterialBinding(binding, out.resolutions_,
                                             &resolveError)) {
        out.valid_ = false;
        out.error_ = resolveError.empty()
                         ? "tree material stamp plan: invalid binding"
                         : resolveError;
        if (error) *error = out.error_;
        return false;
    }

    for (std::size_t i = 0; i < kTreeMaterialSlotCount; ++i) {
        int brush = DISCARD_BRUSH_INDEX;
        std::string brushError;
        if (!BotanicalMaterialCatalog::toOctreeBrush(
                out.resolutions_[i], brush, &brushError)) {
            out.valid_ = false;
            out.brushes_.fill(DISCARD_BRUSH_INDEX);
            out.error_ = "tree material stamp plan: " +
                         std::string(treeMaterialSlotName(
                             static_cast<TreeMaterialSlot>(i))) +
                         ": " + brushError;
            if (error) *error = out.error_;
            return false;
        }
        out.brushes_[i] = brush;
    }
    out.valid_ = true;
    out.error_.clear();
    if (error) error->clear();
    return true;
}

bool TreeMaterialStampPlan::hasProceduralBrushes() const {
    if (!valid_) return false;
    return std::any_of(brushes_.begin(), brushes_.end(),
                       [](int brush) { return isProceduralBrush(brush); });
}

} // namespace tree
