#pragma once
#include "src/geometry/octree/ChildBlock.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/types/SpaceType.hpp"
#include <glm/glm.hpp>
#include <cstdint>

class OctreeAllocator;
class OctreeNodePayloadPool;
struct OctreeNodePayload;

class OctreeNode {

public:
    // Persistent shared-payload control block: SDF corners, brush/texture,
    // HSV and UV data live in an immutable OctreeNodePayload interned in the
    // owning allocator's OctreeNodePayloadPool (see OctreeNodePayloadPool.hpp).
    uint blockId = UINT_MAX;
    uint8_t bits = 0;
    // Stored LoD levels are +1 shifted: getLod() returns the ladder level
    // incremented by one, so uint8_t squeezes levels 0..254 without a -1
    // sentinel — 0 declares "no LoD assigned" (unset/disable). Every
    // propagator (min(child)+1), walker comparison and store uses this
    // representation consistently.
    uint8_t lod = 0;
    uint8_t chunkLod = 0;
    uint version = 0;

    OctreeNode();
    explicit OctreeNode(OctreeNodePayloadPool* pool);
    ~OctreeNode();
    OctreeNode(const OctreeNode& other);
    OctreeNode& operator=(const OctreeNode& other);
    OctreeNode(OctreeNode&& other) noexcept;
    OctreeNode& operator=(OctreeNode&& other) noexcept;

    // Binds the owning allocator pool before init() on raw/recycled storage.
    void bindPayloadPool(OctreeNodePayloadPool* pool);
    void releasePayload();

    OctreeNode * init(Vertex vert);
    ChildBlock * clear(OctreeAllocator &allocator, ChildBlock * block);
    ChildBlock * getBlock(OctreeAllocator &allocator) const;
    ChildBlock * allocate(OctreeAllocator &allocator);
    void getChildren(OctreeAllocator &allocator, OctreeNode * childNodes[8]) const;
    // Returns false when the child-block allocator denies the allocation; the
    // node's existing block/children remain unchanged in that case.
    bool setChildren(OctreeAllocator &allocator, OctreeNode * children[8]);

    void setType(SpaceType type);

    uint8_t getLod() const { return lod; }
    void setLod(uint8_t value) { lod = value; }

    uint8_t getChunkLod() const { return chunkLod; }
    void setChunkLod(uint8_t value) { chunkLod = value; }

    bool isChunk() const ;
    void setChunk(bool value);

    bool isLeaf() const ;

    void setBrush(int brushIndex);
    int getBrush() const;

    int getTextureType() const;
    void setTextureType(int value);

    glm::vec2 getData() const;
    void setData(glm::vec2 value);

    glm::vec3 getHSV() const;
    void setHSV(glm::vec3 value);

    SpaceType getType() const ;

    const float* sdfData() const;
    void copySdf(float out[8]) const;
    void setSDF(float value[8]);

    // One-shot materialization update used by Octree::shape to intern the
    // complete node state once instead of once per setter.
    void setState(SpaceType type, const float value[8], bool chunk,
                  uint8_t lodValue, uint8_t chunkLodValue, int brush,
                  glm::vec3 hsvValue, int textureValue, glm::vec2 dataValue);

private:
    const OctreeNodePayload* payload_ = nullptr;
    OctreeNodePayloadPool* pool_ = nullptr;

    const OctreeNodePayload& payload() const;
    void assignPayload(const OctreeNodePayload& value);
    void retainPayload(const OctreeNodePayload* payload);
    void releasePayloadValue(const OctreeNodePayload* payload);
};
