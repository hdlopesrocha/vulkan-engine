#pragma once

#include <array>
#include <string>

#include "src/world/botanical/BotanicalMaterialBinding.hpp"
#include "src/world/botanical/BotanicalMaterialResolution.hpp"
#include "src/world/trees/TreeMaterialSlot.hpp"

namespace tree {

// Immutable CPU-side plan for stamping one tree with one complete validated
// six-slot semantic material binding. Construction resolves every slot through
// the existing botanical material catalogue and converts each resolution to
// its octree brush once, so repeated instances of the same authored model can
// reuse the validated plan without re-parsing or re-resolving the binding.
//
// A plan is either valid and complete, or invalid with a diagnostic. Empty
// bindings are rejected by semantic stamping and must use the explicit legacy
// raw-integer overload instead. The plan never owns GPU resources.
class TreeMaterialStampPlan {
public:
    static bool build(const BotanicalMaterialBinding& binding,
                      TreeMaterialStampPlan& out,
                      std::string* error = nullptr);

    bool valid() const { return valid_; }
    const std::string& error() const { return error_; }
    const BotanicalMaterialBinding& binding() const { return binding_; }
    const std::array<BotanicalMaterialResolution, kTreeMaterialSlotCount>&
    resolutions() const {
        return resolutions_;
    }
    const std::array<int, kTreeMaterialSlotCount>& brushes() const {
        return brushes_;
    }
    bool hasProceduralBrushes() const;

private:
    bool valid_ = false;
    BotanicalMaterialBinding binding_;
    std::array<BotanicalMaterialResolution, kTreeMaterialSlotCount>
        resolutions_{};
    std::array<int, kTreeMaterialSlotCount> brushes_{};
    std::string error_;
};

} // namespace tree
