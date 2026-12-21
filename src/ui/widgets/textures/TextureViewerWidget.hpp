#pragma once

#include <imgui.h>
#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/render/gpu/resources/MaterialManager.hpp"
#include "src/core/types/MaterialProperties.hpp"
#include "src/ui/widgets/Widget.hpp"

class MaterialMixLibrary;
class VideoTextureService;
struct SurfaceEffectStore;

// Texture & Material Editor window shell: submenu-selectable sections for
// standard/video/water/foliage materials and material groups.
class TextureViewerWidget : public Widget {
public:
    TextureViewerWidget();
    void init(TextureArrayManager* arrayManager_, std::vector<MaterialProperties>* materials_);
    // Base image layer count: the Textures panel lists only base images (the
    // TextureMixer outputs and videos have their own widgets).
    void setImageCount(uint32_t count) { imageCount = count; }
    void render() override;
    void setOnMaterialChanged(std::function<void(size_t)> cb) { onMaterialChanged = cb; }
    // Surface-effect stacks borrowed from the app store; edits invoke the
    // callback after the stack was marked dirty by the editor.
    void setSurfaceEffects(SurfaceEffectStore* store) { surfaceEffectStore = store; }
    void setOnSurfaceEffectsChanged(std::function<void(size_t)> cb) { onSurfaceEffectsChanged = cb; }
    void setVideoSlotNamesProvider(std::function<std::vector<std::string>()> fn) { videoSlotNamesProvider = std::move(fn); }
    // Live preview for Video materials: (slot, map index) -> ImGui texture.
    // map index matches the PreviewTab order (0 albedo, 1 normal, 2 height,
    // 3 roughness, 4 AO); video materials store roughness only, so the derived
    // ids all map to the same derived roughness channel.
    void setVideoPreviewProvider(std::function<ImTextureID(uint32_t, int)> fn) { videoPreviewProvider = std::move(fn); }
    // Full video service: lets this panel list clips, assign one to the
    // current material, and expose play/pause/loop so playback is verifiable
    // from the same place the blend mode is edited.
    void setVideoService(VideoTextureService* service) { videoService = service; }
    // Material painted on the video-layer demo cube (blend modes composite
    // there); lets the panel jump straight to it.
    void setVideoMaterialIndex(int index) { videoMaterialIndex = index; }
    // Optional camera jump to the video-layer demo cube, so blend-mode edits
    // can be checked on geometry that actually composites the video.
    void setOnFocusVideoCube(std::function<void()> cb) { onFocusVideoCube = std::move(cb); }
    // Material groups are browsed/edited in the Groups tab; borrowed.
    void setMaterialMixLibrary(MaterialMixLibrary* library) { materialMixLibrary = library; }

private:
    TextureArrayManager* arrayManager = nullptr;
    std::vector<MaterialProperties>* materials = nullptr;
    MaterialMixLibrary* materialMixLibrary = nullptr;
    size_t currentIndex = 0;
    uint32_t imageCount = 0;
    std::array<int, 5> pickerPages_{};
    int groupIndex = -1;
    int section_ = 0;
    int previewMap_ = 0;
    std::function<void(size_t)> onMaterialChanged;
    SurfaceEffectStore* surfaceEffectStore = nullptr;
    std::function<void(size_t)> onSurfaceEffectsChanged;
    std::function<std::vector<std::string>()> videoSlotNamesProvider;
    std::function<ImTextureID(uint32_t, int)> videoPreviewProvider;
    VideoTextureService* videoService = nullptr;
    int videoMaterialIndex = -1;
    std::function<void()> onFocusVideoCube;
};
