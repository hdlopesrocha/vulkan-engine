#pragma once

#include <cstdint>

#include <string>
#include <vector>

#include "src/ui/widgets/Widget.hpp"

class ProceduralMaterialGenerator;
class MaterialMixLibrary;
class TextureArrayManager;
class Brush3dManager;
class Settings;

// Interactive editor for the GPU procedural material generator. Every source
// material in the 113-entry catalogue has its own profile (family, subtype,
// colours, 3D SDF component percentages/organic mix/relief depth, geometry and
// junction controls, imperfections, roughness/shininess) plus a generated
// texture-array counterpart addressed by the brushIndex MSB. Title is exactly
// "Procedural Materials".
class ProceduralMaterialsWidget : public Widget {
public:
    ProceduralMaterialsWidget(ProceduralMaterialGenerator* generator,
                              TextureArrayManager* textures,
                              Settings* settings,
                              Brush3dManager* brushManager,
                              const MaterialMixLibrary* mixLibrary = nullptr);

    void render() override;

private:
    void drawMaterialSelector(bool& changed);
    void drawRecipes(bool& changed);
    void drawMaterialInfo(bool& changed);
    void drawCoordinates(bool& changed);
    void drawColours(bool& changed);
    void drawComponents(bool& changed);
    void drawDisplacement(bool& changed);
    void drawStructure(bool& changed);
    void drawImperfections(bool& changed);
    void drawSurface(bool& changed);
    void drawDiagnostics(bool& changed);
    void drawPreview();
    void drawResolutionAndProfiling();

    ProceduralMaterialGenerator* generator = nullptr;
    TextureArrayManager* textures = nullptr;
    Settings* settings = nullptr;
    Brush3dManager* brushManager = nullptr;
    const MaterialMixLibrary* mixLibrary = nullptr;

    uint32_t selectedBase = 0;
    int selectedRecipeIndex = 0;
    bool recipeAppliesNewSubtype = true;
    int selectedPreviewTab = 0;
    int previewSlot = -1;
    std::string statusMessage;
    std::vector<float> sectionHeights_;
};
