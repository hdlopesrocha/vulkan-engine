#pragma once
#include "src/core/math/geometry/AbstractBoundingBox.hpp"

class BoundingCube : public AbstractBoundingBox {
public:
    using AbstractBoundingBox::AbstractBoundingBox;
    using AbstractBoundingBox::intersects;
protected:
    float length;
public:
    BoundingCube();
    BoundingCube(glm::vec3 min_, float length_);
    BoundingCube(const BoundingCube &other);
    BoundingCube &operator=(const BoundingCube &other) = default;
    void setLength(float l);

    glm::vec3 getLength() const override;
    float getLengthX() const override;
    float getLengthY() const override;
    float getLengthZ() const override;
    float getMaxX() const override;
    float getMaxY() const override;
    float getMaxZ() const override;
    glm::vec3 getMax() const override;

    BoundingCube getChild(int i) const;

    // Non-virtual child-index lookup (avoids 4 virtual getMin*/getLengthX calls).
    // Value-preserving wrt the free getNodeIndex(): BoundingCube stores min/length
    // directly and getLengthX()/getMin*() merely return them.
    inline int getChildIndex(const glm::vec3 &vec) const {
        const float half = length * 0.5f;
        return (vec.x >= min.x + half ? 4 : 0)
             + (vec.y >= min.y + half ? 2 : 0)
             + (vec.z >= min.z + half ? 1 : 0);
    }
};



 
