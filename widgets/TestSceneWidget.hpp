#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Widget.hpp"
#include "types/TestTextConfig.hpp"
#include "utils/TestShape.hpp"

// Dropdown for the active TestScene tab plus the single-glyph inputs shown for
// TestShape::Text. Callbacks only record the request (MyApp consumes it after
// present, never during frame recording).
class TestSceneWidget : public Widget {
public:
    using ShapeCallback = std::function<void(TestShape)>;
    using TextConfigCallback = std::function<void(const TestTextConfig&)>;

    TestSceneWidget(ShapeCallback onShapeSelected,
                    TextConfigCallback onTextConfigChanged = {});

    void render() override;

    void setSelected(TestShape shape) { selected_ = shape; }
    void setSceneActive(bool active) { sceneActive_ = active; }
    void setTextConfig(const TestTextConfig& config);
    const TestTextConfig& textConfig() const { return textConfig_; }

private:
    void refreshFontList();

    ShapeCallback onShapeSelected_;
    TextConfigCallback onTextConfigChanged_;
    TestShape selected_ = TestShape::Octrahedron;
    bool sceneActive_ = false;
    TestTextConfig textConfig_;
    char characterBuffer_[32] = {};
    char fontPathBuffer_[512] = {};
    std::vector<std::string> fonts_;
    std::vector<const char*> fontLabels_;
    bool fontsLoaded_ = false;
    bool textPending_ = false;
};
