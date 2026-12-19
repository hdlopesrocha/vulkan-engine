#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <imgui.h>
#include <vulkan/vulkan.h>

class VulkanApp;
class TextureArrayManager;

// ── Video textures ────────────────────────────────────────────────────────
//
// A video texture is an animated material: a compressed source file is decoded
// on demand for the timestamp its playback clock asks for, converted to RGBA8
// on the GPU (shaders/computation/video/VideoYuvToRgba.comp) and written into
// one ring layer of its logical slot in the engine's dedicated **video texture
// array**, next to a per-frame R8 roughness map. The video layer and the video
// shape shaders read
// only roughness from that map (sampled through a (R,R,R,R) view so `.a`
// returns it); the surface relief is generated from Albedo by the video SDF
// shape shaders (VideoTestShape.frag / VideoTestCube.frag).
// Materials of kind MaterialKind::Video sample those arrays through
// textureIndex (the video slot), so several materials can reference the same
// clip and clips can be loaded/unloaded at runtime without touching the
// material texture arrays.
//
// Every logical clip slot owns kLayerRing physical array layers (an upload
// ring). A clip's `slot` and a material's textureIndex stay logical; frames
// sample the physical layer published by the most recently completed upload
// (sampleLayer()), while the next frame is converted into another ring layer.
// Uploads therefore never overwrite the layer the current frame samples, and a
// frame no longer waits for the upload it does not sample.
//
// Video clips are loaded from the Videos widget (or programmatically with
// loadVideo) into a fixed-capacity array of slots; `assets/videos/base/` holds the 3
// clips MyApp loads at setup, `assets/videos/extra/` is the optional local library.
//
// Decoding backend (runtime detected per clip, best first):
//   1. Vulkan Video  - libavcodec's `vulkan` hwaccel, requires
//                      VK_KHR_video_decode_queue + the codec's decode extension.
//   2. VAAPI         - the DRM render node.
//   3. software      - libavcodec's CPU decoders.
// A device can be created and still be unusable for a codec (Vulkan Video
// advertises AV_PIX_FMT_VULKAN even when the decode extension is missing and
// libavcodec silently falls back to software), so the backend is confirmed per
// clip from the negotiated pixel format and reported in VideoState::backend.
//
// Memory model (see logDiagnostics):
//   * compressed: the source file on disk, never fully loaded.
//   * per clip  : one packed YUV R8 image (~1.5 bytes/pixel), four host-visible
//                 staging buffers of the same size and, while looping, one
//                 packed loop-start frame (the loop-frame cache).
//   * shared    : the video array (slotCount × kLayerRing physical layers of
//                 RGBA8, mip chain capped at 8 levels) and the derived
//                 roughness array (slotCount × kLayerRing R8 layers, base
//                 level), sampled by the video layer renderer. The albedo
//                 chain is regenerated on the same upload command buffer as the
//                 base frame, so minified colour and the ray-marched height
//                 field filter instead of aliasing single texels. Only one of
//                 the kLayerRing layers per slot is sampled at a time, so the
//                 cost is the upload overlap headroom.
// A "decode everything" implementation would hold width*height*4 bytes for
// every frame of every clip; logDiagnostics prints that comparison.
//
// Playback is timestamp driven: the clock advances with the frame delta times
// the playback rate, seeks map to the preceding keyframe plus a bounded decode
// run, and the render loop never blocks on the decoder - until a new frame is
// ready the material keeps sampling the previous one. Only the newest published
// frame is uploaded (older ones are coalesced away) and a looping clip serves a
// loop wrap from its cached first frame while the worker seeks in the
// background.
//
// Visibility: setVisible(false) (no video shape on screen) keeps the clocks
// running but stops all decode/upload work; becoming visible again issues one
// fresh request per clip.
//
// Environment switches:
//   VULKAN_NO_VIDEO=1              do not create the video service/array
//   VULKAN_VIDEO_SLOTS=<n>         logical video-slot capacity (default 8; the
//                                  array allocates n*kLayerRing physical layers)
//   VULKAN_VIDEO_BACKEND=auto|vulkan|vaapi|software
//   (clips always start playing and looping; pause them in the widget)
//   VULKAN_VIDEO_DEBUG=1           diagnostics every 5 s
//   VULKAN_VIDEO_BENCH=1           decode/seek benchmark at startup
class VideoTextureService {
public:
    static constexpr uint32_t kDefaultSlotCount = 8;

    // Physical array layers per logical clip slot (R8 upload ring). A logical
    // slot n owns array layers [n*kLayerRing, (n+1)*kLayerRing); uploads rotate
    // through them so the layer a frame samples is never the layer the next
    // upload writes. Three layers cover the three frames in flight: one is
    // sampled, at most two uploads are in flight (uploadsInFlight < 2).
    static constexpr uint32_t kLayerRing = 3;

    // Runtime state of one clip; a snapshot for the widget and diagnostics.
    struct VideoState {
        std::string name;
        std::string path;
        std::string backend;        // "vulkan-video" | "vaapi" | "software"
        std::string codec;          // "h264", "hevc", ...
        int width = 0;              // decoded (luma) size
        int height = 0;
        double duration = 0.0;      // seconds
        double fps = 0.0;           // guessed frame rate
        int64_t frameCount = 0;     // from the container index when known
        int64_t keyframeCount = 0;
        int64_t compressedBytes = 0;
        uint32_t slot = 0;          // logical video slot (material textureIndex)
        uint32_t layer = 0;         // physical array layer currently sampled

        // Playback
        bool playing = false;
        bool looping = true;
        float rate = 1.0f;
        double clock = 0.0;         // playback position, seconds
        double frameTime = 0.0;     // timestamp of the frame the material sees
        bool decodePending = false;

        // Instrumentation (R1/R10). Upload counters are split at the submit
        // boundary: `framesSubmitted` increments when the upload is handed to
        // the queue, `framesUploaded` when its fence retires (the point at
        // which the material can actually sample the frame). Coalescing and
        // visibility counters count work the service refused to do.
        bool visible = false;          // a video shape is currently on screen
        uint64_t framesDecoded = 0;
        uint64_t framesSubmitted = 0;  // uploads handed to the GPU
        uint64_t framesUploaded = 0;   // uploads observed complete at their fence
        uint64_t uploadsCoalesced = 0; // queued frames dropped for a newer one
        uint64_t uploadsSkippedInvisible = 0; // work skipped while off-screen
        uint64_t uploadsSkippedPaused = 0;    // clock requests suppressed by a pause
        uint64_t seeks = 0;            // seeks that actually executed
        uint64_t requestsServed = 0;
        uint64_t requestsSuperseded = 0;
        uint64_t cacheHits = 0;        // request covered by the materialized frame
        uint64_t loopCacheHits = 0;    // loop-start frame served from the cache
        uint64_t loopCacheBytes = 0;   // packed loop-frame cache (0 while empty)
        double avgDecodeMs = 0.0;      // per request served by decoding forward
        double avgSeekMs = 0.0;        // per request served by seeking first
        double avgConvertMs = 0.0;     // CPU record time of the YUV conversion
        double avgMipMs = 0.0;         // CPU record time of the mip chain
        double avgSubmitMs = 0.0;      // CPU time of the upload submit
        double avgUploadLatencyMs = 0.0; // submit -> deferred fence callback
        double lastUploadMs = 0.0;     // CPU time to record one frame upload
        double uploadsPerSecond = 0.0; // framesSubmitted over the clip's lifetime
        uint64_t gpuYuvBytes = 0;      // packed YUV image
        uint64_t stagingBytes = 0;     // host-visible staging slots
    };

    // One clip discovered on disk. `category` is "base" (comes from
    // assets/videos/base/, loaded by MyApp at setup) or "extra" (assets/videos/extra/, local
    // library). `path` is the converted asset when one exists, else the source.
    struct AvailableVideo {
        std::string path;
        std::string name;
        std::string category;
    };

    VideoTextureService();
    ~VideoTextureService();
    VideoTextureService(const VideoTextureService&) = delete;
    VideoTextureService& operator=(const VideoTextureService&) = delete;

    // Whether name ends in a supported video container extension.
    static bool isVideoFile(const std::string& path);

    // Sorted list of video files in `directory` (empty when missing).
    static std::vector<std::string> listVideoFiles(const std::string& directory);

    // Discover loadable clips from assets/videos/base and assets/videos/extra; with the app
    // started from bin/ the same relative paths resolve to the converted clips
    // (preferred), and ../assets/videos/... to the sources.
    static std::vector<AvailableVideo> listAvailableVideos();

    // Create the compute pipeline, the video texture array (slotCount layers,
    // same size as the material arrays) and the per-slot resources. Returns
    // false when video textures are unavailable (no FFmpeg, no device).
    bool initialize(VulkanApp* app, TextureArrayManager* arrays,
                    uint32_t slotCount = kDefaultSlotCount);

    // Stop the workers and release the video-array GPU objects. Safe to call
    // twice; also called from the destructor.
    void shutdown();

    // Load a clip into the first free video-array slot and start its decoder.
    // Returns the slot index (>= 0) or -1 when the clip cannot be opened or the
    // array is full. The slot is primed to black first and then driven by the
    // decoded frames. `name` defaults to the file name.
    int loadVideo(const std::string& path, const std::string& name = std::string());

    // Stop the clip in `slot`, clear the slot to black and free it. Safe on an
    // empty slot.
    void unloadVideo(uint32_t slot);

    uint32_t slotCapacity() const;

    // Video array accessors for the video layer renderer (sampler2DArray).
    VkImageView videoArrayView() const;
    VkSampler videoArraySampler() const;
    uint32_t videoArrayWidth() const;

    // Physical array layer to sample for a logical clip slot: the layer written
    // by the most recently completed upload (the base layer of the slot before
    // the first upload). The material's textureIndex and VideoState::slot stay
    // logical; MyApp forwards this value as the video shape push constant while
    // the video-array view still spans every physical layer. The returned layer
    // only changes after its upload completed, and the cross-submission
    // dependency that makes its contents visible was registered with the
    // frame submission; callers cannot observe a layer mid-upload.
    uint32_t sampleLayer(uint32_t logicalSlot) const;

    // Derived per-frame roughness (same logical slots and physical layers): one
    // R8_UNORM channel, no mips. The video layer reads it through the
    // (R,R,R,R) sampled view; the Textures panel previews the same channel.
    VkImageView videoDerivedArrayView() const;
    VkSampler videoDerivedArraySampler() const;

    // ImGui preview of one video slot: samples the slot's current physical
    // layer live. The descriptor is created on first use and cached per
    // physical layer, so a ring wrap shows the newly published frame. Returns 0
    // when the slot or the video array is unavailable. Call
    // invalidatePreviews() when the ImGui descriptor pool is recreated
    // (swapchain rebuild/shutdown).
    ImTextureID previewTexture(uint32_t slot);
    // Live preview of a slot's derived roughness. The array stores roughness
    // only, so every map id returns the same channel; kept for the preview-tab
    // call sites.
    ImTextureID derivedPreviewTexture(uint32_t slot, uint32_t map);
    void invalidatePreviews();

    size_t count() const;
    bool empty() const;

    // Snapshot of one loaded clip (thread-safe).
    VideoState state(size_t index) const;
    std::vector<VideoState> states() const;

    // Per-frame pump: advances the clocks, issues/cancels decode requests,
    // submits finished frames. Never blocks on decoding.
    void update(float dt);

    // Deterministic offline playback mode. Stops async decoder requests,
    // saves playback state, resets every clip clock to 0, and switches
    // update(dt) to a synchronous path: each visible clip decodes the exact
    // frame for its deterministic clock in software, uploads it, waits for the
    // GPU upload to finish and publishes the new ring layer before the caller
    // records the frame. endDeterministicPlayback() restores the saved clocks
    // and wakes the async workers. No-op without FFmpeg/video service.
    void beginDeterministicPlayback();
    void endDeterministicPlayback();

    // Main-thread visibility gate (R7): MyApp calls this every frame with
    // whether a video shape is active. While invisible the clocks keep
    // advancing but no clip requests, decodes or uploads; queued frames are
    // dropped and their staging slots released. Becoming visible again issues
    // one fresh request for each clip's current clock. Pausing is independent:
    // a paused clip also stops issuing clock requests but keeps settling the
    // frame it already requested, so visibility changes never strand playback.
    void setVisible(bool visible);

    // The material arrays were recreated (resolution change): the video array
    // keeps its own size, so this only refreshes the conversion push constants
    // and re-primes slots whose target layout was invalidated.
    void onArraysRecreated();

    // ── playback control ──
    void setPlaying(size_t index, bool playing);
    void setPlayingAll(bool playing);
    void setLooping(size_t index, bool looping);
    void setRate(size_t index, float rate);
    void seek(size_t index, double seconds);
    void seekAll(double seconds);

    // ── diagnostics ──
    // One line per clip plus a total: backend, decode/seek latency, cache,
    // GPU bytes and the comparison against a fully decoded copy.
    void logDiagnostics() const;
    // Measure decode throughput and seek latency per clip and print the
    // memory/throughput comparison against the naive "keep every RGBA frame"
    // strategy. Called at startup when VULKAN_VIDEO_BENCH=1 is set.
    void runBenchmark(size_t videos = 2, size_t seeksPerVideo = 6);

private:
    struct Impl;
    // shared_ptr so deferred GPU callbacks can hold a weak reference: a callback
    // that fires after shutdown() (or after the service was destroyed) must not
    // touch the video list.
    std::shared_ptr<Impl> impl_;
};
