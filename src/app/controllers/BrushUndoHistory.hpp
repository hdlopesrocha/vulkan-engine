#pragma once

#include <cstddef>
#include <vector>

#include "src/world/layers/Layer.hpp"
#include "src/app/controllers/LayerBrushHistory.hpp"

class Octree;

namespace app {

// Owns the per-layer undo snapshots and event lists. The CPU brush composition
// is stored by value in each event, so undo/replay never borrows UI state.
class BrushUndoHistory {
public:
    void ensureBase(Layer::Id layer, Octree& tree);
    void record(Layer::Id layer, const BrushHistoryEvent& event);
    void clear();

    [[nodiscard]] std::size_t size() const { return layers_.size(); }
    [[nodiscard]] bool empty() const { return layers_.empty(); }
    [[nodiscard]] const std::vector<LayerBrushHistory>& layers() const { return layers_; }
    [[nodiscard]] std::vector<LayerBrushHistory>& layers() { return layers_; }

private:
    std::vector<LayerBrushHistory> layers_;
};

} // namespace app
