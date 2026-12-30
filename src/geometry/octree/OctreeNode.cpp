#include "src/core/math/geometry/Vertex.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNodeData.hpp"
#include "src/core/types/BrushMode.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace {
OctreeNodePayload makeDefaultPayload(const Vertex& vert) {
    OctreeNodePayload payload;
    for (int i = 0; i < 8; ++i) payload.sdf[i] = INFINITY;
    payload.brushIndex = DISCARD_BRUSH_INDEX;
    payload.textureType = vert.textureType;
    payload.data = vert.texCoord;
    payload.hsv = vert.hsv;
    return payload;
}
} // namespace

OctreeNode::OctreeNode() {
    init(Vertex());
}

OctreeNode::OctreeNode(OctreeNodePayloadPool* pool) {
    bindPayloadPool(pool);
}

OctreeNode::~OctreeNode() {
    releasePayload();
}

OctreeNode::OctreeNode(const OctreeNode& other)
    : blockId(other.blockId), bits(other.bits), lod(other.lod),
      chunkLod(other.chunkLod), version(other.version),
      payload_(other.payload_), pool_(other.pool_) {
    retainPayload(payload_);
}

OctreeNode& OctreeNode::operator=(const OctreeNode& other) {
    if (this == &other) return *this;
    releasePayload();
    blockId = other.blockId;
    bits = other.bits;
    lod = other.lod;
    chunkLod = other.chunkLod;
    version = other.version;
    payload_ = other.payload_;
    pool_ = other.pool_;
    retainPayload(payload_);
    return *this;
}

OctreeNode::OctreeNode(OctreeNode&& other) noexcept
    : blockId(other.blockId), bits(other.bits), lod(other.lod),
      chunkLod(other.chunkLod), version(other.version),
      payload_(other.payload_), pool_(other.pool_) {
    other.payload_ = nullptr;
}

OctreeNode& OctreeNode::operator=(OctreeNode&& other) noexcept {
    if (this == &other) return *this;
    releasePayload();
    blockId = other.blockId;
    bits = other.bits;
    lod = other.lod;
    chunkLod = other.chunkLod;
    version = other.version;
    payload_ = other.payload_;
    pool_ = other.pool_;
    other.payload_ = nullptr;
    return *this;
}

void OctreeNode::bindPayloadPool(OctreeNodePayloadPool* pool) {
    // Binding a recycled or already-initialized node must release its old
    // payload through the old pool before detaching it.
    if (payload_) releasePayload();
    pool_ = pool;
    payload_ = nullptr;
    blockId = UINT_MAX;
    bits = 0;
    lod = 0;
    chunkLod = 0;
    version = 0;
}

void OctreeNode::releasePayload() {
    if (payload_) releasePayloadValue(payload_);
    payload_ = nullptr;
}

void OctreeNode::retainPayload(const OctreeNodePayload* payload) {
    if (!payload) return;
    if (pool_) pool_->retain(payload);
    else payload->references.fetch_add(1u, std::memory_order_relaxed);
}

void OctreeNode::releasePayloadValue(const OctreeNodePayload* payload) {
    if (!payload) return;
    if (pool_) {
        pool_->release(payload);
        return;
    }
    if (payload->references.fetch_sub(1u, std::memory_order_acq_rel) <= 1u)
        delete payload;
}

void OctreeNode::assignPayload(const OctreeNodePayload& value) {
    const OctreeNodePayload* next = nullptr;
    if (pool_) {
        next = pool_->intern(value);
    } else {
        next = new OctreeNodePayload(value);
        next->references.store(1u, std::memory_order_relaxed);
    }
    if (payload_) releasePayloadValue(payload_);
    payload_ = next;
}

const OctreeNodePayload& OctreeNode::payload() const {
    if (!payload_) {
        // Defensive fallback for a raw node whose init() has not run yet.
        static_assert(sizeof(OctreeNodePayload) > 0, "payload required");
        throw std::runtime_error("OctreeNode payload not initialized");
    }
    return *payload_;
}

OctreeNode * OctreeNode::init(Vertex vert) {
    const OctreeNodePayload next = makeDefaultPayload(vert);
    // Repair control fields before materialization; allocation may hand out
    // uninitialized/recycled memory whose pool/payload pointers are set by
    // bindPayloadPool(). Standalone re-init releases the previous payload.
    if (payload_) releasePayload();
    bits = 0x0;
    lod = 0;
    chunkLod = 0;
    setChunk(false);
    setType(SpaceType::Surface);
    blockId = UINT_MAX;
    version = 0u;
    assignPayload(next);
    return this;
}

ChildBlock * OctreeNode::getBlock(OctreeAllocator &allocator) const {
    return allocator.childAllocator.getFromIndex(this->blockId);
}

bool OctreeNode::setChildren(OctreeAllocator &allocator, OctreeNode * childrenPtr[8]) {
    uint localBlockId = this->blockId;
    ChildBlock * block = NULL;
    if(localBlockId == UINT_MAX) {
        ChildBlock * allocated = allocator.childAllocator.allocate();
        if (allocated == NULL) return false;
        block = allocated->init();
        this->blockId = allocator.childAllocator.getIndex(block);
    } else {
        block = allocator.childAllocator.getFromIndex(localBlockId);
    }

    uint childNodes[8] = {UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX};
    for(int i=0; i < 8; ++i) {
        if(childrenPtr[i] != NULL) {
            childNodes[i] = allocator.getIndex(childrenPtr[i]);
        }
    }
    memcpy(block->children, childNodes, sizeof(uint)*8);
    return true;
}

void OctreeNode::getChildren(OctreeAllocator &allocator, OctreeNode * childNodes[8]) const {
    ChildBlock * block = getBlock(allocator);
    if(block != NULL) {
        allocator.get(childNodes, block->children);
    } else {
        for (int i = 0; i < 8; ++i) childNodes[i] = NULL;
    }
}

ChildBlock * OctreeNode::allocate(OctreeAllocator &allocator) {
    ChildBlock * block = NULL;
    if(this->blockId == UINT_MAX) {
        block = allocator.childAllocator.allocate();
        this->blockId = allocator.childAllocator.getIndex(block);
    }
    if(block == NULL) {
        block = allocator.childAllocator.getFromIndex(this->blockId);
    }
    return block;
}

ChildBlock * OctreeNode::clear(OctreeAllocator &allocator, ChildBlock * block) {
    if(this->blockId != UINT_MAX) {
        if(block == NULL) {
            block = getBlock(allocator);
        }
        if(block!=NULL) {
            block->clear(allocator);
            allocator.childAllocator.deallocate(block);
            this->blockId = UINT_MAX;
            block = NULL;
        }
    }
    return block;
}

void OctreeNode::setSDF(float value[8]) {
    OctreeNodePayload next(payload());
    for (int i = 0; i < 8; ++i) next.sdf[i] = value[i];
    assignPayload(next);
}

void OctreeNode::setType(SpaceType type) {
    uint8_t mask = (0x1 << 0) | (0x1 << 1);
    uint8_t value = (type == SpaceType::Solid ? 0x1 : 0x0) |
                    (type == SpaceType::Empty ? 0x1 : 0x0) << 1;
    this->bits = (this->bits & (mask ^ 0xff)) | value;
}

bool OctreeNode::isChunk() const {
    return this->bits & (0x1 << 7);
}
void OctreeNode::setChunk(bool value) {
    uint8_t mask = (0x1 << 7);
    this->bits = (this->bits & ~mask) | (value ? mask : 0x0);
}

bool OctreeNode::isLeaf() const {
    return this->blockId == UINT_MAX;
}

SpaceType OctreeNode::getType() const {
    if(this->bits & (0x1 << 0)) {
        return SpaceType::Solid;
    } else if(this->bits & (0x1 << 1)) {
        return SpaceType::Empty;
    } else {
        return SpaceType::Surface;
    }
}

void OctreeNode::setBrush(int index) {
    if (payload_ && payload_->brushIndex == index) return;
    OctreeNodePayload next(payload());
    next.brushIndex = index;
    assignPayload(next);
}

int OctreeNode::getBrush() const {
    return payload().brushIndex;
}

void OctreeNode::setHSV(glm::vec3 value) {
    OctreeNodePayload next(payload());
    next.hsv = value;
    assignPayload(next);
}

glm::vec3 OctreeNode::getHSV() const {
    return payload().hsv;
}

void OctreeNode::setTextureType(int value) {
    if (payload_->textureType == value) return;
    OctreeNodePayload next(payload());
    next.textureType = value;
    assignPayload(next);
}

int OctreeNode::getTextureType() const {
    return payload().textureType;
}

void OctreeNode::setData(glm::vec2 value) {
    OctreeNodePayload next(payload());
    next.data = value;
    assignPayload(next);
}

glm::vec2 OctreeNode::getData() const {
    return payload().data;
}

const float* OctreeNode::sdfData() const {
    return payload().sdf;
}

void OctreeNode::copySdf(float out[8]) const {
    memcpy(out, payload().sdf, sizeof(float) * 8);
}

void OctreeNode::setState(SpaceType type, const float value[8], bool chunk,
                          uint8_t lodValue, uint8_t chunkLodValue, int brush,
                          glm::vec3 hsvValue, int textureValue,
                          glm::vec2 dataValue) {
    setType(type);
    setChunk(chunk);
    lod = lodValue;
    chunkLod = chunkLodValue;
    OctreeNodePayload next; // references intentionally ignored by copy ctor
    next.brushIndex = brush;
    next.textureType = textureValue;
    next.data = dataValue;
    next.hsv = hsvValue;
    if (value) {
        for (int i = 0; i < 8; ++i) next.sdf[i] = value[i];
    } else if (payload_) {
        for (int i = 0; i < 8; ++i) next.sdf[i] = payload_->sdf[i];
    } else {
        for (int i = 0; i < 8; ++i) next.sdf[i] = INFINITY;
    }
    assignPayload(next);
}
