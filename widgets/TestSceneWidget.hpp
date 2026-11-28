#pragma once

#include <functional>

#include "Widget.hpp"
#include "utils/TestShape.hpp"

// Dropdown for the active TestScene tab. The callback only records the request
// (MyApp consumes it after present, never during frame recording).
class TestSceneWidget : public Widget {
public:
    using ShapeCallback = std::function<void(TestShape)>;

    explicit TestSceneWidget(ShapeCallback onShapeSelected);

    void render() override;

    void setSelected(TestShape shape) { selected_ = shape; }
    void setSceneActive(bool active) { sceneActive_ = active; }

private:
    ShapeCallback onShapeSelected_;
    TestShape selected_ = TestShape::Octrahedron;
    bool sceneActive_ = false;
};
