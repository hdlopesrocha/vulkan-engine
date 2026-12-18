#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/Math.hpp"

BoundingBox::BoundingBox(glm::vec3 min_, glm::vec3 max_) : AbstractBoundingBox(min_) {
	this->max = max_;
}

BoundingBox::BoundingBox() : AbstractBoundingBox(glm::vec3(0.0)){
    this->max = glm::vec3(0,0,0);
}

BoundingBox::BoundingBox(const BoundingSphere &sphere)
    : AbstractBoundingBox(sphere.center - glm::vec3(sphere.radius)) {
    this->max = sphere.center + glm::vec3(sphere.radius);
}

glm::vec3 BoundingBox::getMax() const {
    return max;
}

glm::vec3 BoundingBox::getLength() const {
    return getMax() - getMin();
}

float BoundingBox::getMaxX() const {
    return max[0];
}

float BoundingBox::getMaxY() const {
    return max[1];
}

float BoundingBox::getMaxZ() const {
    return max[2];
}

float BoundingBox::getLengthX() const {
    return max[0] - getMinX();
}

float BoundingBox::getLengthY() const {
    return max[1] - getMinY();
}

float BoundingBox::getLengthZ() const {
    return max[2] - getMinZ();
}

void BoundingBox::setMax(glm::vec3 v) {
    this->max = v;
}

void BoundingBox::setMaxY(float v){
    this->max.y = v;
}

void BoundingBox::setMinY(float v){
    this->min.y = v;
}

