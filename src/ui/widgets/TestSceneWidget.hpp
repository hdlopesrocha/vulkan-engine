#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "src/ui/widgets/Widget.hpp"
#include "src/core/types/TestTextConfig.hpp"
#include "src/core/types/TestShape.hpp"
#include "src/world/scenes/TestShapeMaterials.hpp"

class ProceduralMaterialGenerator;
class TextureArrayManager;

// Dropdown for the active TestScene tab, the per-role thumbnail material
// pickers (loaded albedo layers + shader-generated procedural samples sorted by
// base brushIndex ignoring the procedural MSB) and the single-glyph inputs
// shown for TestShape::Text. Callbacks only record the request (MyApp consumes
// it after present, never during frame recording).
class TestSceneWidget : public Widget {
public:
    using ShapeCallback = std::function<void(TestShape)>;
    using TextConfigCallback = std::function<void(const TestTextConfig&)>;
    using MaterialBrushCallback =
        std::function<void(const std::array<int, 2>&)>;

    TestSceneWidget(ShapeCallback onShapeSelected,
                    TextConfigCallback onTextConfigChanged = {},
                    MaterialBrushCallback onMaterialBrushesChanged = {},
                    ProceduralMaterialGenerator* proceduralMaterials = nullptr,
                    TextureArrayManager* textures = nullptr);

    void render() override;

    void setSelected(TestShape shape) { selected_ = shape; }
    void setSceneActive(bool active) { sceneActive_ = active; }
    void setTextConfig(const TestTextConfig& config);
    const TestTextConfig& textConfig() const { return textConfig_; }
    void setMaterialBrushes(const std::array<int, 2>& brushes) {
        materialBrushes_ = brushes;
    }
    const std::array<int, 2>& materialBrushes() const { return materialBrushes_; }

private:
    void refreshFontList();
    void drawMaterialPickers();
    int currentBrushForRole(int role) const;

    ShapeCallback onShapeSelected_;
    TextConfigCallback onTextConfigChanged_;
    MaterialBrushCallback onMaterialBrushesChanged_;
    ProceduralMaterialGenerator* proceduralMaterials_ = nullptr;
    TextureArrayManager* textures_ = nullptr;
    TestShape selected_ = TestShape::Cube;
    bool sceneActive_ = false;
    TestTextConfig textConfig_;
    std::array<int, 2> materialBrushes_{
        kNoTestMaterialOverride, kNoTestMaterialOverride};
    std::array<int, 2> materialPickerPages_{0, 0};
    std::array<bool, 2> materialPickerPageInit_{false, false};
    char characterBuffer_[32] = {};
    char fontPathBuffer_[512] = {};
    std::vector<std::string> fonts_;
    std::vector<const char*> fontLabels_;
    bool fontsLoaded_ = false;
    bool textPending_ = false;
};
