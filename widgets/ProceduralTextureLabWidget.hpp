#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Widget.hpp"
#include "../lab/ProceduralTextureLabState.hpp"

class ProceduralMaterialGenerator;
class TextureArrayManager;
class Settings;

// Full-window workspace for the Procedural Texture Lab built-in scene:
//   * left   — searchable 113-material library, family/subtype filters, GPU
//              thumbnails, loaded-vs-procedural comparison and Add;
//   * centre — large live 3D viewport (drag orbit, wheel zoom, right-drag
//              object rotation) plus shape/transform/mapping/camera toolbar;
//   * right  — composition entry list/sliders, distribution/noise controls,
//              mapping, studio lighting and the complete selected-material
//              parameter editor;
//   * bottom — preset save/load/rename/duplicate/delete/restore/randomize,
//              preview modes, active count/status and real GPU/CPU profiling.
class ProceduralTextureLabWidget : public Widget {
public:
    using EditedCallback = std::function<void(bool geometryRebuild)>;
    using OrbitCallback = std::function<void(float yawDeltaDeg, float pitchDeltaDeg)>;
    using ZoomCallback = std::function<void(float factor)>;
    using ResetCameraCallback = std::function<void()>;

    ProceduralTextureLabWidget(ProceduralTextureLabState* state,
                               ProceduralMaterialGenerator* generator,
                               TextureArrayManager* textures,
                               Settings* settings,
                               EditedCallback onEdited,
                               OrbitCallback onOrbit,
                               ZoomCallback onZoom,
                               ResetCameraCallback onResetCamera);

    void setSceneActive(bool active);
    [[nodiscard]] bool sceneActive() const { return sceneActive_; }

    struct Profile {
        float gpuFrameMs = 0.0f;
        float solidPassMs = 0.0f;
        float traversalMs = 0.0f;
        float shadingMs = 0.0f;
        float cpuUpdateMs = 0.0f;
        float uploadMs = 0.0f;
        float packMs = 0.0f;
        uint32_t activeEntries = 0;
        uint32_t maxActive = 0;
        uint64_t uploadBytes = 0;
        uint64_t lastUploadBytes = 0;
        uint64_t uploads = 0;
        uint64_t lastChangedEntries = 0;
    };
    void setProfile(const Profile& profile) { profile_ = profile; }
    void setStatus(const std::string& status) { status_ = status; }

    void render() override;
    // Re-applies the current preview mode to Settings::debugMode.
    void applyPreviewDebugMode();

private:
    void drawLibrary();
    void drawRightPanel();
    void drawBottomPanel();
    void drawTopToolbar(float x, float y, float w, float h);
    void drawViewportInput(float x, float y, float w, float h);
    void drawCompositionList();
    void drawDistribution();
    void drawMapping();
    void drawStudio();
    void drawSdfGraphStudio();
    void drawSelectedMaterial();
    void drawPresets();
    void drawProfiling();

    void notifyEdited(bool geometryRebuild);

    void refreshUserPresets();
    std::string userPresetPath(const std::string& name) const;
    bool loadBuiltInPreset(int index);
    bool loadUserPreset(const std::string& fileStem);
    bool saveCurrentPreset(const std::string& name);
    bool deleteCurrentUserPreset();
    bool renameCurrentUserPreset(const std::string& newName);
    bool duplicateCurrentPreset();
    void restoreDefaults();
    void randomize();

    ProceduralTextureLabState* state_ = nullptr;
    ProceduralMaterialGenerator* generator_ = nullptr;
    TextureArrayManager* textures_ = nullptr;
    Settings* settings_ = nullptr;
    EditedCallback onEdited_;
    OrbitCallback onOrbit_;
    ZoomCallback onZoom_;
    ResetCameraCallback onResetCamera_;

    bool sceneActive_ = false;
    char searchBuf_[128] = {};
    int familyFilter_ = -1;
    uint32_t selectedLibraryBase_ = 0;

    int builtInPresetIndex_ = 0;
    int userPresetIndex_ = -1;
    char presetName_[96] = "Rock + Moss";
    char renameBuf_[96] = {};
    std::string currentUserFile_;
    std::vector<std::string> userPresetFiles_;
    std::string statusMessage_;
    double lastPresetScan_ = -1.0;

    bool geometryEditPending_ = false;
    bool objectDragging_ = false;
    uint32_t randomizeCounter_ = 1;
    int selectedGraphNode_ = 0;
    int selectedGraphMaterial_ = 0;
    int addGraphNodeOp_ = 5;  // RoundBox default
    int graphLibraryBase_ = 0;
    bool graphStudioOpen_ = true;

    Profile profile_{};
    std::string status_;
};
