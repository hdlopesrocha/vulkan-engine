#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/ui/widgets/components/FilePicker.hpp"
#include "src/core/types/BrushMode.hpp"
#include "src/world/scenes/Scene.hpp"
#include <glm/glm.hpp>
#include <vector>
#include <functional>

#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/core/types/BrushMap.hpp"
#include "src/ui/input/Brush3dManager.hpp"

class TextureArrayManager;
class CommandManager;


class Brush3dWidget : public Widget {
public:

    // Construct with a reference to a shared Brush3dManager (owned by caller)
    Brush3dWidget(TextureArrayManager* texMgr, uint32_t loadedLayers, Brush3dManager& mgr, CommandManager* commandMgr);

    void render() override;

    // Dynamic scene layers for the target-layer combo (set by MyApp after the
    // world exists; may be null, in which case the static fallback names are
    // used). Not owned.
    void setScene(Scene* scene) { scene_ = scene; }
    std::string layerDisplayName(int targetLayer) const;

    // Brush mapper: the per-brush image source table (Image / Video). MyApp
    // passes the table and image count; the widget edits an entry and calls the
    // change callback so the app re-uploads it.
    void setBrushMap(BrushMap* map, uint32_t imageCount) {
        brushMap_ = map;
        imageCount_ = imageCount;
    }
    void setOnBrushMapChanged(std::function<void(size_t)> cb) { onBrushMapChanged_ = std::move(cb); }

    // Shared primitive labels for the main brush editor and the interpolation
    // target window. Index = BrushEntry::sdfType.
    static constexpr int kSdfTypeCount = 13;
    static const char* sdfTypeNames[];

private:
    void renderEntry(int index);
    void renderMaterialPicker(BrushEntry& entry);
    void renderBrushMapper();

    // Reference to caller-owned manager object
    Brush3dManager& manager;
    TextureArrayManager* textureArrayManager;
    uint32_t loadedTextureLayers;
    bool dirty = false;
    CommandManager* commandManager = nullptr;
    Scene* scene_ = nullptr;
    BrushMap* brushMap_ = nullptr;
    uint32_t imageCount_ = 0;
    int mapperBrush_ = 0;
    std::function<void(size_t)> onBrushMapChanged_;
    // "Upload SVG..." file dialog for the SVG extrusion brush (sdfType 10).
    FilePicker svgPicker_{"Select SVG File", ".svg"};
    std::string svgStatus_;
    // selected index is owned by the manager

    static const char* brushModeNames[];
    static const char* layerNames[];
    static const char* effectTypeNames[];
};
