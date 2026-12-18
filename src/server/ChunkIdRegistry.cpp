#include "src/server/ChunkIdRegistry.hpp"

uint64_t ChunkIdRegistry::getOrAssign(OctreeNode* node) {
    if (!node) return kInvalid;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = nodeToId_.find(node);
    if (it != nodeToId_.end()) return it->second;
    const uint64_t id = nextId_++;
    nodeToId_[node] = id;
    idToNode_[id] = node;
    return id;
}

uint64_t ChunkIdRegistry::remove(OctreeNode* node) {
    if (!node) return kInvalid;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = nodeToId_.find(node);
    if (it == nodeToId_.end()) return kInvalid;
    const uint64_t id = it->second;
    nodeToId_.erase(it);
    idToNode_.erase(id);
    return id;
}

void ChunkIdRegistry::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    nodeToId_.clear();
    idToNode_.clear();
}

OctreeNode* ChunkIdRegistry::lookup(uint64_t id) {
    if (id == kInvalid) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = idToNode_.find(id);
    return it != idToNode_.end() ? it->second : nullptr;
}

bool ChunkIdRegistry::verify(uint64_t id, OctreeNode* ptr) {
    if (id == kInvalid || !ptr) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = idToNode_.find(id);
    if (it == idToNode_.end() || it->second != ptr) return false;
    auto jt = nodeToId_.find(ptr);
    return jt != nodeToId_.end() && jt->second == id;
}
