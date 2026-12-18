#include "src/app/controllers/BrushUndoHistory.hpp"

#include <iostream>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <zlib.h>

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeFile.hpp"

namespace app {

void BrushUndoHistory::ensureBase(Layer::Id layer, Octree& tree) {
    if (layer < 0) return;
    if (layers_.size() <= static_cast<size_t>(layer))
        layers_.resize(static_cast<size_t>(layer) + 1);
    LayerBrushHistory& history = layers_[static_cast<size_t>(layer)];
    if (history.hasBase) return;

    std::ostringstream stream(std::ios::binary);
    {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        OctreeFile file(&tree, "brush-undo-base");
        file.writeToStream(stream);
    }
    const std::string raw = stream.str();
    if (raw.empty()) return;

    uLongf compressedSize = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> compressed(compressedSize);
    if (compress2(compressed.data(), &compressedSize,
                  reinterpret_cast<const Bytef*>(raw.data()), static_cast<uLong>(raw.size()),
                  Z_BEST_SPEED) != Z_OK) {
        std::cerr << "[BrushUndo] failed to compress the base snapshot for layer "
                  << layer << "\n";
        return;
    }
    compressed.resize(compressedSize);
    history.baseSnapshot = std::move(compressed);
    history.baseRawBytes = raw.size();
    history.hasBase = true;
    std::cout << "[BrushUndo] layer " << layer << " base snapshot: "
              << history.baseSnapshot.size() / 1048576.0 << " MiB compressed ("
              << history.baseRawBytes / 1048576.0 << " MiB raw)\n";
}

void BrushUndoHistory::record(Layer::Id layer, const BrushHistoryEvent& event) {
    if (layer < 0) return;
    if (layers_.size() <= static_cast<size_t>(layer))
        layers_.resize(static_cast<size_t>(layer) + 1);
    layers_[static_cast<size_t>(layer)].events.push_back(event);
}

void BrushUndoHistory::clear() {
    layers_.clear();
}

} // namespace app
